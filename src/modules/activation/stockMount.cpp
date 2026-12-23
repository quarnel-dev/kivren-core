// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN
#include "modules/activation/stockMount.hpp"

#include <cstring>

#include "core/logFiles.hpp"
#include "engine/dowde/buildCheck.hpp"
#include "engine/dowde/catalogueBindings.hpp"
#include "engine/dowde/filesystemBindings.hpp"
#include "modules/activation/volume.hpp"

namespace kivren::activation {

namespace {

namespace fsBindings = engine::dowde::filesystem;
using engine::dowde::CatalogueCallPatch;
using engine::dowde::ConnectCatalogueIndirectCall;
using engine::dowde::DisconnectCatalogueCall;

CatalogueCallPatch createPatch;
ActivationConfig activeConfig;
CreateDiskSource stockCreate;
DWORD activationThread;
bool wrapped;

void Trace(const char* line, std::size_t = 0, unsigned long long = 0) {
    if (std::strstr(line, "failed") || std::strstr(line, "uncertain") ||
        std::strstr(line, "lost") || !std::strcmp(line, "vfs.stock-fallback") ||
        !std::strcmp(line, "vfs.stock-not-armed")) {
        core::LogError("Activation", line);
    }

    auto log = core::OpenDiagnosticLog(L"Activation.log");

    if (log == INVALID_HANDLE_VALUE) {
        return;
    }

    DWORD ignored{};
    WriteFile(log, line, static_cast<DWORD>(std::strlen(line)), &ignored, nullptr);
    WriteFile(log, "\r\n", 2, &ignored, nullptr);
    CloseHandle(log);
}

void* TryWrap(void* source, const wchar_t* path) noexcept try {
    auto actual = std::filesystem::absolute(path).lexically_normal();
    actual.make_preferred();

    if (!actual.has_filename()) {
        actual = actual.parent_path();
    }

    for (const auto& root : activeConfig.stockRoots) {
        if (_wcsicmp(actual.c_str(), root.c_str()) != 0) {
            continue;
        }

        // Hand the wrapper to the engine instead of mounting another alias.
        // The engine assigns its own source ID, priority and teardown order.
        if (auto* volume =
                WrapModuleVolume(source, root.c_str(), activeConfig.gameDirectory.c_str(), true,
                                 activeConfig.moduleFile.c_str())) {
            wrapped = true;
            Trace("vfs.stock-wrapped");

            return volume;
        }

        Trace("vfs.stock-fallback");
        break;
    }

    return source;
} catch (...) {
    return source;
}

void* CreateMountedSource(const wchar_t* path, int mode, bool bind, bool extra) {
    auto* source = stockCreate(path, mode, bind, extra);

    if (GetCurrentThreadId() != activationThread || !source || !path || mode != 1 || !bind ||
        extra || wrapped) {
        return source;
    }

    return TryWrap(source, path);
}

} // namespace

bool StartStockMount(ActivationConfig&& config, CreateDiskSource stock) {
    if (!config.vfsEnabled || config.stockRoots.empty() || !stock || createPatch.call) {
        return false;
    }

    auto* image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));

    if (!engine::dowde::Matches(image, fsBindings::hostTimestamp, fsBindings::hostImageSize)) {
        Trace("vfs.stock-unsupported-build");
        core::LogError("Activation", "Stock-mount binding skipped: unsupported game build");
        return false;
    }

    auto imported = *reinterpret_cast<CreateDiskSource*>(image + fsBindings::stockDataSourceImport);

    if (imported != stock) {
        Trace("vfs.stock-import-mismatch");
        core::LogError("Activation", "Stock-mount binding skipped: import mismatch");
        return false;
    }

    activeConfig = std::move(config);
    stockCreate = stock;
    activationThread = GetCurrentThreadId();
    wrapped = false;

    const bool armed = ConnectCatalogueIndirectCall(
        image, fsBindings::stockDataSourceCall, fsBindings::stockDataSourceImport,
        reinterpret_cast<std::uintptr_t>(&CreateMountedSource), &Trace, createPatch);
    Trace(armed ? "vfs.stock-armed" : "vfs.stock-not-armed");

    return armed;
}

bool StopStockMount() {
    if (!createPatch.call) {
        return true;
    }

    if (!DisconnectCatalogueCall(createPatch, &Trace)) {
        return false;
    }

    // HD Folders shuts down before the engine unloads its module DLL. Do not
    // remove or free a stock-owned source here; both would change that order.
    Trace(wrapped ? "vfs.stock-restore-matched" : "vfs.stock-restore-no-match");
    activeConfig = {};
    wrapped = false;
    return true;
}

} // namespace kivren::activation
