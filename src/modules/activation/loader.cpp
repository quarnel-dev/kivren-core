// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include "core/logFiles.hpp"
#include "engine/dowde/buildCheck.hpp"
#include "engine/dowde/filesystemBindings.hpp"

#include "modules/activation/loader.hpp"
#include "modules/activation/volume.hpp"
#include "modules/activation/stockMount.hpp"

namespace kivren::activation {

namespace {

namespace fsBindings = engine::dowde::filesystem;

using AddSourceAlias = bool (*)(const char*, const char*, long, void*);
using RemoveSourceAlias = bool (*)(const char*, const char*);

RemoveSourceAlias removeAlias{};
bool aliasInstalled{};
bool wrapperCreated{};
constexpr char alias[] = "KivrenCore03Data";

void logActivation(const char* event) {
    const auto stats = ReadVolumeStats();
    const auto& cache = stats.cache;

    char line[512]{};
    int n = std::snprintf(
        line, sizeof line,
        "%s lists=%llu types=%llu fast=%llu delegated=%llu live=%llu stage=%d available=%llu "
        "hits=%llu late=%llu first=%llu tree=%llu read=%llu fallback=%llu learned=%llu waitMs=%llu "
        "sourceReads=%llu packReads=%llu\r\n",
        event, stats.lists, stats.typeQueries, stats.fastQueries, stats.delegatedLists,
        stats.liveVolumes, cache.stage, cache.published, cache.hits, cache.late, cache.firstMs,
        cache.scanMs, cache.readyMs, stats.diskFallbacks, cache.learned, cache.waitMs,
        cache.sourceReads, cache.packReads);

    if (!std::strcmp(event, "unsupported") || !std::strcmp(event, "missing-api") ||
        !std::strcmp(event, "missing-root") || !std::strcmp(event, "failed") ||
        !std::strcmp(event, "retained")) {
        core::LogError("Activation", event);
    }

    auto log = core::OpenDiagnosticLog(L"Activation.log");

    if (log == INVALID_HANDLE_VALUE) {
        return;
    }

    DWORD written{};

    if (n > 0 && n < int(sizeof line)) {
        WriteFile(log, line, DWORD(n), &written, nullptr);
    }

    CloseHandle(log);
}

} // namespace

void StartActivation(const char* name) {
    if (wrapperCreated || aliasInstalled || !name || !*name) {
        return;
    }

    auto filesystem = GetModuleHandleW(fsBindings::moduleName);

    if (!engine::dowde::Matches(reinterpret_cast<BYTE*>(filesystem), fsBindings::imageTimestamp,
                                fsBindings::imageSize)) {
        logActivation("unsupported");

        return;
    }

    auto createDiskSource = reinterpret_cast<CreateDiskSource>(
        GetProcAddress(filesystem, fsBindings::createFilePathHD));
    auto addSourceAlias =
        reinterpret_cast<AddSourceAlias>(GetProcAddress(filesystem, fsBindings::addSourceAlias));
    removeAlias = reinterpret_cast<RemoveSourceAlias>(
        GetProcAddress(filesystem, fsBindings::removeSourceAlias));

    if (!createDiskSource || !addSourceAlias || !removeAlias) {
        logActivation("missing-api");
        return;
    }

    auto config = ReadActivationConfig(name);

    if (!config) {
        logActivation("config-unavailable");
        return;
    }

    if (!config->vfsEnabled) {
        logActivation("vfs-disabled");
    }

    if (config->stockProfile) {
        StartStockMount(std::move(*config), createDiskSource);
        return;
    }

    void* disk = createDiskSource(config->dataRoot.c_str(), 1, true, false);

    if (!disk) {
        logActivation("missing-root");
        return;
    }

    // A legacy lab profile has no stock DataFolder entry. Even with VFS off, it
    // needs a plain disk alias or its loose data disappears from the search path.
    auto* wrapped = config->vfsEnabled ? WrapModuleVolume(disk, config->dataRoot.c_str(),
                                                          config->gameDirectory.c_str(), true,
                                                          config->moduleFile.c_str())
                                       : nullptr;

    wrapperCreated = wrapped != nullptr;
    aliasInstalled = addSourceAlias("data", alias, 501, wrapped ? wrapped : disk);
    logActivation(!aliasInstalled ? "failed" : wrapped ? "registered" : "stock");

    if (!aliasInstalled && !ReadVolumeStats().liveVolumes) {
        wrapperCreated = false;
    }
}

bool StopActivation() {
    if (!StopStockMount()) {
        return false;
    }

    if (aliasInstalled) {
        logActivation("stopping");

        if (!removeAlias("data", alias)) {
            logActivation("retained");
            return false;
        }

        aliasInstalled = false;
        logActivation("removed");
    }

    if (wrapperCreated && ReadVolumeStats().liveVolumes) {
        return false;
    }

    wrapperCreated = false;
    return true;
}

} // namespace kivren::activation
