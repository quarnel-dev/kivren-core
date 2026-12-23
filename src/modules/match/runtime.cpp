// SPDX-License-Identifier: MPL-2.0

#include "runtime.hpp"
#include "profile.hpp"
#include "engine/dowde/filesystemBindings.hpp"

namespace kivren::match::detail {

// Activation already verified the supported Filesystem.dll build. Its SourceID
// is returned through a hidden result pointer. FileAccess does not open a stream.
SourceSelector SourceSelector::fromEngine() noexcept {
    namespace bindings = engine::dowde::filesystem;
    auto library = GetModuleHandleW(bindings::moduleName);

    if (!library) {
        return {};
    }

    auto query = reinterpret_cast<Query>(GetProcAddress(library, bindings::streamSourceId));
    auto invalid =
        reinterpret_cast<const uint32_t*>(GetProcAddress(library, bindings::invalidSourceId));
    if (!query || !invalid) {
        return {};
    }

    return {query, *invalid};
}

uint32_t SourceSelector::lookup(const std::string& key, PriorityStats& stats) const {
    constexpr int readMode = 1;
    const auto alias = "data:" + key;
    uint32_t sourceId = invalidId;
    const auto started = timestampMicros();
    const auto result = query(&sourceId, alias.c_str(), readMode);
    stats.queryMicros += timestampMicros() - started;
    ++stats.queries;

    return result == &sourceId ? sourceId : invalidId;
}

bool SourceSelector::matchesArchive(const ResourceSource& source, const std::string& key,
                                    std::size_t archiveIndex, PriorityStats& stats) const {
    if (!query || source.localConflicts.count(key) ||
        archiveIndex >= source.exclusivePaths.size()) {
        return false;
    }

    // Recheck the winner on every request. Mount order can change between reads.
    const auto winner = lookup(key, stats);

    if (winner == invalidId) {
        return false;
    }

    for (const auto& probe : source.exclusivePaths[archiveIndex]) {
        if (probe.empty() || source.hasLooseOverride(probe) || lookup(probe, stats) != winner) {
            return false;
        }
    }

    return true;
}

bool SourceSelector::selects(const ResourceSource& source, const std::string& key,
                             std::size_t archiveIndex, PriorityStats& stats) const {
    const auto started = timestampMicros();
    const bool selected = matchesArchive(source, key, archiveIndex, stats);
    const uint64_t elapsed = timestampMicros() - started;
    stats.totalMicros += elapsed;
    stats.peakMicros = std::max(stats.peakMicros, elapsed);

    if (selected) {
        ++stats.matches;
    } else {
        ++stats.fallbacks;
    }

    return selected;
}

void MatchRuntime::launch() {
    lobby.signal(1, 1);
    service = std::thread(&MatchRuntime::runService, this);
}

void MatchRuntime::pollLobby() noexcept {
    LASTINPUTINFO lastInput{sizeof(lastInput)};
    DWORD foregroundProcess = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcess);
    bool busy = foregroundProcess != GetCurrentProcessId() || !GetLastInputInfo(&lastInput) ||
                DWORD(GetTickCount() - lastInput.dwTime) < 700;
    lobby.pulse(busy, false);
}

void MatchRuntime::runService() noexcept {
    try {
        requireValid(SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN));
        auto profile = resolve(dataRoot, module);
        lobby.profile = profile.tag;
        lobby.mounts = profile.mounts;
        MatchSession session(lobby.profile, lobby.mounts, file, sharedCacheLimit, &lobby,
                             [&] { return !ending; });
        metrics("index", session);

        if (!lobby.stop && !ending && !lobby.seeds.empty()) {
            for (const auto& record : session.cache.catalog) {
                lobby.cached.insert(record.first);
            }

            lobby.launch();
        }

        note("ready", 0, session.cache.catalog.size(), 0, 0, lobby.seeds.size());

        // Publish only after all indices are built. The owner stops issuing reads before end().
        visible = &session;
        bool scheduled = false;

        while (!ending) {
            if (!scheduled && session.ahead.frozen) {
                scheduled = true;
                session.ahead.prepare(session.source);
            }

            if (!lobby.stop) {
                pollLobby();
            }

            Sleep(lobby.stop ? 50 : 20);
        }

        visible = nullptr;
        lobby.finish();
        metrics("summary", session, lobby.published);

        if (save && session.source.valid()) {
            bool written = session.cache.commit();
            metrics(written ? "cache-ok" : "cache-failed", session);
        } else {
            note("cancelled");
        }
    } catch (...) {
        error = true;
        visible = nullptr;
        lobby.cancel();
        lobby.finish();
        note("worker-error");
    }

    done = true;
}

void MatchRuntime::start() noexcept {
    lobby.start();
}

void MatchRuntime::pause() noexcept {
    lobby.quiet = timestampMicros() + 300000;
}

void MatchRuntime::snapshot(const char* stage) noexcept {
    if (auto session = visible.load(); session && !ending) {
        if (!strcmp(stage, "colours")) {
            session->ahead.frozen = true;
        }

        if (!strcmp(stage, "colours") || !strcmp(stage, "events")) {
            session->models.finish();
        }

        if (!strcmp(stage, "events")) {
            session->events = true;
            session->ahead.stop = true;
        }

        metrics(stage, *session, lobby.published);
    }
}

vfs::Status MatchRuntime::read(const std::string& path, vfs::Blob& out) noexcept try {
    auto session = visible.load();

    if (!session || !lobby.stop || ending || !session->source.valid()) {
        return vfs::Status::outside;
    }

    auto resourceKey = plan::key(path);

    if (!isSupportedResource(resourceKey)) {
        return vfs::Status::outside;
    }

    vfs::Size stamp[4]{};
    auto status = session->source.loose[0]->stamp(resourceKey, stamp);
    ByteBuffer payload;

    if (status == vfs::Status::missing) {
        auto begin = timestampMicros();

        if (!SgaArchive::decoderAvailable()) {
            return status;
        }

        const auto& source = session->source;
        const auto found = source.archiveIndex.find(resourceKey);

        // The primary volume already returned missing above.
        if (found == source.archiveIndex.end() || source.hasLooseOverride(resourceKey, 1)) {
            return status;
        }

        const auto& entry = found->second;

        // Validate the winner before consuming any speculative event or icon bytes.
        if (source.duplicates.count(resourceKey) &&
            !selector.selects(source, resourceKey, entry.archive, session->priority)) {
            return status;
        }

        auto& archive = *session->source.archives.at(entry.archive);

        if (!archive.valid()) {
            return vfs::Status::unavailable;
        }

        payload = session->ahead.take(resourceKey);

        if (payload.empty() && session->events && IconBlocks::icon(resourceKey)) {
            payload =
                session->ui.demand(resourceKey, entry, [&](uint64_t offset, std::size_t size) {
                    return archive.get(offset, size);
                });
        }

        if (payload.empty() && !session->models.done) {
            payload =
                session->models.demand(resourceKey, entry, [&](uint64_t offset, std::size_t size) {
                    return archive.get(offset, size);
                });
        }

        if (payload.empty()) {
            payload = archive.read(entry);
        }

        if (!session->source.valid()) {
            return vfs::Status::unavailable;
        }

        ++session->source.archiveHits;
        session->archiveMicros += timestampMicros() - begin;
    } else if (status != vfs::Status::ok) {
        return status;
    } else {
        payload = session->demand(resourceKey);
    }

    if (!session->source.archives.empty() && !payload.empty()) {
        session->ahead.observe(resourceKey, payload);
    }

    if (payload.empty()) {
        return vfs::Status::unavailable;
    }

    auto allocation = malloc(payload.size());

    if (!allocation) {
        return vfs::Status::unavailable;
    }

    std::memcpy(allocation, payload.data(), payload.size());
    out.data.reset(allocation);
    out.size = payload.size();

    return vfs::Status::ok;
} catch (...) {
    return vfs::Status::unavailable;
}

void MatchRuntime::end(bool complete) noexcept {
    lobby.start();

    if (auto session = visible.load(); session && !ending) {
        session->ahead.stop = true;
    }

    save = complete;
    ending = true;
}

void MatchRuntime::join() {
    if (service.joinable()) {
        service.join();
    }
}

MatchRuntime::~MatchRuntime() {
    if (!ending) {
        end(false);
    }

    join();
}

} // namespace kivren::match::detail
