// SPDX-License-Identifier: MPL-2.0

#include "demandLoader.hpp"
#include "runtime.hpp"
#include "core/logFiles.hpp"
#include "vfs/inventory.hpp"

#include <cstdio>

namespace kivren::match {

namespace {

constexpr ULONGLONG pollIntervalMs = 32;
constexpr ULONGLONG matchTimeoutMs = 5 * 60 * 1000;
constexpr int maxBlocksPerPoll = 8;
constexpr std::size_t maxPendingLine = 64 * 1024;

} // namespace

void Loader::prepare(bool idle) {
    if (job || log == INVALID_HANDLE_VALUE) {
        return;
    }

    std::vector<std::pair<unsigned, std::string>> jobs;

    if (idle) {
        for (auto& stem : icons.stems) {
            for (auto directory : {"art\\ui\\ingame\\", "art\\ui\\ingame_disabled\\"}) {
                auto resourceKey = std::string(directory) + stem;

                for (auto extension : {".rtx", ".dds", ".tga"}) {
                    jobs.emplace_back(0, resourceKey + extension);
                }
            }
        }
    }

    auto directory = (gameDir.empty() ? root.parent_path().parent_path() : gameDir) /
                     L".kivren/Cache/Resources/v1";
    auto runtime = std::make_unique<detail::MatchRuntime>(
        root, std::move(jobs), directory, moduleFile, detail::SourceSelector::fromEngine());
    if (!idle) {
        runtime->start();
    }

    runtime->launch();
    job = std::move(runtime);
}

void Loader::end(bool success) noexcept {
    if (job && !closing) {
        job->end(success);
        closing = true;
    }

    live = false;
}

void Loader::recordMilestone(detail::LoadingMarker marker, const std::string& line) {
    using detail::LoadingMarker;

    if (marker == LoadingMarker::profile && !activationReported) {
        activationReported = true;

        char summary[160]{};
        std::snprintf(summary, sizeof(summary),
                      "Resource mount to player-profile marker observed: %llu ms",
                      GetTickCount64() - activationStartedAt);
        core::LogPerformance("Activation", summary);
    }

    if (marker > LoadingMarker::ready) {
        return;
    }

    const auto index = static_cast<std::size_t>(marker);

    if (marker == LoadingMarker::shutdownPlay) {
        for (auto& milestone : milestones) {
            milestone = 0;
        }
    }

    unsigned hours;
    unsigned minutes;
    unsigned seconds;
    unsigned milliseconds;

    if (sscanf_s(line.c_str(), "%*s %u:%u:%u.%u", &hours, &minutes, &seconds, &milliseconds) == 4 &&
        hours < 24 && minutes < 60 && seconds < 60 && milliseconds < 1000) {
        milestones[index] = ((hours * 60 + minutes) * 60 + seconds) * 1000 + milliseconds;
    }

    if (marker == LoadingMarker::ready && milestones[0] && milestones[index]) {
        constexpr unsigned dayMilliseconds = 24 * 60 * 60 * 1000;
        const auto elapsed = [&](LoadingMarker phase) {
            const auto time = milestones[static_cast<std::size_t>(phase)];

            return time ? (dayMilliseconds + time - milestones[0]) % dayMilliseconds : 0;
        };

        detail::note("phase-ms-models-colours-events-simvis-finished",
                     elapsed(LoadingMarker::models), elapsed(LoadingMarker::colours),
                     elapsed(LoadingMarker::events), elapsed(LoadingMarker::simVis),
                     elapsed(LoadingMarker::ready));
        // The performance report uses durations between the game log markers.
        const auto models = elapsed(LoadingMarker::models);
        const auto colours = elapsed(LoadingMarker::colours);
        const auto events = elapsed(LoadingMarker::events);
        const auto simVis = elapsed(LoadingMarker::simVis);
        const auto ready = elapsed(LoadingMarker::ready);

        if (line.find("Local player") != line.npos) {
            char summary[256]{};

            if (milestones[2] && milestones[3] && milestones[4] && milestones[5] &&
                models <= colours && colours <= events && events <= simVis && simVis <= ready) {
                std::snprintf(summary, sizeof(summary),
                              "Loaded in %u ms; preparation=%u ms, models=%u ms, colours=%u ms, "
                              "events=%u ms, sim-vis=%u ms",
                              ready, models, colours - models, events - colours,
                              simVis - events, ready - simVis);
            } else {
                std::snprintf(summary, sizeof(summary),
                              "Loaded in %u ms; incomplete phase markers", ready);
            }

            core::LogPerformance("Match", summary);
        }

        milestones[0] = 0;
    }
}

void Loader::marker(const std::string& line) {
    using detail::LoadingAction;
    const auto marker = detail::classifyMarker(line);
    recordMilestone(marker, line);

    switch (detail::loadingAction(marker, live)) {
    case LoadingAction::leaveMenu:
        menu = false;

        if (job && !closing) {
            job->start();
        }

        break;

    case LoadingAction::returnToMenu:
        if (live) {
            end(false);
        }

        menu = true;
        break;

    case LoadingAction::start:
        menu = false;

        if (!job) {
            prepare(false);
        }

        if (job && !closing && !live) {
            job->start();
            live = true;
            startedAt = GetTickCount64();
            job->snapshot("models");
        }

        break;

    case LoadingAction::colours:
        job->snapshot("colours");
        break;

    case LoadingAction::events:
        job->snapshot("events");
        break;

    case LoadingAction::complete:
        job->snapshot("complete");
        end(true);
        break;

    case LoadingAction::cancel:
        menu = false;
        end(false);
        break;

    case LoadingAction::none:
        break;
    }
}

Loader::Loader(const wchar_t* path, const wchar_t* gameDirectory, const wchar_t* descriptor)
    : root(path), gameDir(gameDirectory), moduleFile(descriptor ? descriptor : L"") {
    if (!root.has_filename()) {
        root = root.parent_path();
    }

    wchar_t appData[2048];
    auto length = GetEnvironmentVariableW(L"APPDATA", appData, 2048);

    if (!length || length >= 2048) {
        return;
    }

    auto file = std::filesystem::path(appData) / L"Relic Entertainment/Dawn of War/warnings.log";
    log = CreateFileW(file.c_str(), GENERIC_READ,
                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (log != INVALID_HANDLE_VALUE && !SetFilePointerEx(log, {}, nullptr, FILE_END)) {
        CloseHandle(log);
        log = INVALID_HANDLE_VALUE;
    }

    detail::note(log == INVALID_HANDLE_VALUE ? "no-log" : "mounted");
}

Loader::~Loader() {
    end(false);
    job.reset();

    if (log != INVALID_HANDLE_VALUE) {
        CloseHandle(log);
    }
}

void Loader::observe(const char* path, const vfs::Blob& payload) noexcept try {
    if (log != INVALID_HANDLE_VALUE && GetCurrentThreadId() == owner && !job && path &&
        payload.data) {
        icons.ingest(vfs::normalizePath(path),
                     {(const char*)payload.data.get(), std::size_t(payload.size)});
    }
} catch (...) {
}

bool Loader::running() const noexcept {
    return owner == GetCurrentThreadId() && live;
}

void Loader::tick(bool force) noexcept try {
    if (log == INVALID_HANDLE_VALUE || owner != GetCurrentThreadId()) {
        return;
    }

    auto currentTick = GetTickCount64();

    if (!force && currentTick < nextPoll) {
        return;
    }

    nextPoll = currentTick + pollIntervalMs;

    if (live && currentTick - startedAt > matchTimeoutMs) {
        end(false);
    }

    if (closing && job && job->done) {
        job.reset();
        closing = false;
    }

    for (int blockIndex = 0; blockIndex < maxBlocksPerPoll; ++blockIndex) {
        char buffer[8192];
        DWORD length = 0;

        if (!ReadFile(log, buffer, sizeof buffer, &length, nullptr)) {
            end(false);

            return;
        }

        tail.append(buffer, length);
        std::size_t lineEnd;

        while ((lineEnd = tail.find('\n')) != std::string::npos) {
            marker(tail.substr(0, lineEnd));
            tail.erase(0, lineEnd + 1);
        }

        if (tail.size() > maxPendingLine) {
            tail.clear();
        }

        if (length < sizeof buffer) {
            if (menu && !job) {
                prepare(true);
            }

            if (menu && job) {
                job->pause();
            }

            return;
        }
    }

    end(false);
} catch (...) {
    end(false);
}

vfs::Status Loader::read(const char* path, const char* extension, vfs::Blob& out) noexcept try {
    if (!running() || !extension || !path || !_stricmp(extension, ".wtp")) {
        return vfs::Status::outside;
    }

    return job->read(path, out);
} catch (...) {
    return vfs::Status::unavailable;
}

} // namespace kivren::match
