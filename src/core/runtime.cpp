// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstring>
#include "core/runtime.hpp"
#include "core/config.hpp"
#include "core/logFiles.hpp"
#include "engine/dowde/buildCheck.hpp"
#include "engine/dowde/catalogueBindings.hpp"
#include "engine/dowde/selectedModule.hpp"
#include "engine/dowde/slotBindings.hpp"
#include "modules/catalogue/mapList.hpp"
#include "modules/activation/loader.hpp"
#include "modules/appearance/internal.hpp"
#include "modules/preview/reveal.hpp"
#include "engine/dowde/previewBindings.hpp"
#include "modules/search/widget.hpp"

void InstallMapSearchAndCache(bool prewarm);
void InstallPainterPreview(const wchar_t* overlay, const wchar_t* index);
void InstallPainterSceneCache(bool nativeAssetsTest);

namespace {

using namespace kivren::engine::dowde;
// This wrapper and its six direct call sites were verified on DoW DE 2.11.1.1.
// They run the game module shutdown, not the frontend transition into a match.
constexpr std::uintptr_t stockShutdownRva = 0xbe78f0;
constexpr std::uintptr_t callers[] = {0xbd6409, 0xbd73f0, 0xbd81e3, 0xbdd3fe, 0xbdd70a, 0xbdd801};
CatalogueCallPatch shutdownPatches[sizeof(callers) / sizeof(*callers)];
using ShutdownFn = void (*)(void*);
ShutdownFn stockShutdown;
BYTE* image;
HMODULE self;
HMODULE safetyReference;
const void* attachedModule;
DWORD owner;
bool needsFrontendCleanup;
bool frontendPrepared;

// The frontend first fetches SoundManagerInterface::Instance() after
// recording Shutdown quit/play. Widget and scene teardown follows this call.
constexpr std::uintptr_t frontendCleanupCall = 0xcbc12b;
constexpr std::uintptr_t soundManagerGetter = 0x1202df0;
CatalogueCallPatch frontendPatch;
using SoundManagerFn = void* (*)();
SoundManagerFn getSoundManager;

void Trace(const char* line, std::size_t = 0, unsigned long long = 0) {
    if (std::strstr(line, "failed") || std::strstr(line, "refused") ||
        std::strstr(line, "uncertain") || std::strstr(line, "lost") ||
        std::strstr(line, "unavailable")) {
        kivren::core::LogError("Core", line);
    }

    const auto file = kivren::core::OpenDiagnosticLog(L"ModuleLifetime.log");

    if (file == INVALID_HANDLE_VALUE)
        return;

    DWORD ignored{};
    WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &ignored, nullptr);
    WriteFile(file, "\r\n", 2, &ignored, nullptr);
    CloseHandle(file);
}

void* BeforeFrontendCleanup() {
    if (GetCurrentThreadId() == owner && SelectedModule(image, self) == attachedModule) {
        const bool search = kivren::search::ReleaseSearchWidgets();
        const bool preview = !needsFrontendCleanup || kivren::preview::ResetFrontendPreview();
        const bool appearance = !needsFrontendCleanup || kivren::appearance::PrepareAppearanceShutdown();
        frontendPrepared = search && preview && appearance;
        Trace(frontendPrepared ? "frontend.prepared" : "frontend.cleanup_failed");
    }

    return getSoundManager();
}

bool RestoreShutdown() {
    if (frontendPatch.call && !OwnsCatalogueCall(frontendPatch))
        return false;
    for (const auto& patch : shutdownPatches) {
        if (patch.call && !OwnsCatalogueCall(patch))
            return false;
    }

    for (auto& patch : shutdownPatches) {
        if (!DisconnectCatalogueCall(patch, &Trace))
            return false;
    }

    return DisconnectCatalogueCall(frontendPatch, &Trace);
}

bool StopFeatures() {
    if (!kivren::engine::dowde::skirmish::StopSlotMenu()) {
        return false;
    }

    // The engine must release the activation source before this DLL can unload.
    if (!kivren::activation::StopActivation()) {
        return false;
    }

    if (!needsFrontendCleanup)
        return kivren::catalogue::StopMapCatalogue();

    return frontendPrepared && kivren::appearance::StopAppearanceBindings() &&
           kivren::preview::StopPreviewBindings() && kivren::catalogue::StopMapCatalogue();
}

void BeforeModuleShutdown(void* context) {
    if (GetCurrentThreadId() == owner && SelectedModule(image, self) == attachedModule) {
        Trace("shutdown.seen");

        if (StopFeatures() && RestoreShutdown()) {
            Trace("shutdown.detached");
            attachedModule = nullptr;
            const auto reference = safetyReference;
            safetyReference = nullptr;
            // Keep the host's reference. Transfer to stock without returning
            // through this DLL if the stock path drops its own reference.
            FreeLibrary(reference);
        } else {
            Trace("shutdown.refused");
        }
    }

    [[clang::musttail]] return stockShutdown(context);
}

bool AttachShutdown() {
    for (std::size_t i = 0; i < sizeof(callers) / sizeof(*callers); ++i) {
        if (!ConnectCatalogueCall(image, callers[i], stockShutdownRva,
                                  reinterpret_cast<std::uintptr_t>(&BeforeModuleShutdown),
                                  &Trace, shutdownPatches[i]))
            return false;
    }

    return true;
}
}

namespace kivren::core {

void InstallFeatures() {
    image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));

    if (attachedModule)
        return;

    if (!Matches(image, 0x6b112a2b, 0x18ed000)) {
        LogError("Core", "Unsupported game build; Kivren features skipped");
        return;
    }
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&InstallFeatures), &self))
        return;

    const auto* selected = SelectedModule(image, self);
    Trace(selected ? "interface.active" : "interface.not_selected");

    if (!selected)
        return;

    stockShutdown = reinterpret_cast<ShutdownFn>(image + stockShutdownRva);

    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&InstallFeatures), &safetyReference))
        return;

    attachedModule = selected;
    owner = GetCurrentThreadId();
    char moduleName[moduleNameCapacity]{};
    ReadModuleName(selected, moduleName);
    const auto options = ReadModOptions(moduleName);
    const bool nativeTest = IsNativeCatalogueTest(moduleName);
    needsFrontendCleanup = false;
    frontendPrepared = false;
    getSoundManager = reinterpret_cast<SoundManagerFn>(image + soundManagerGetter);

    if (!AttachShutdown() ||
        !ConnectCatalogueCall(image, frontendCleanupCall, soundManagerGetter,
                              reinterpret_cast<std::uintptr_t>(&BeforeFrontendCleanup),
                              &Trace, frontendPatch)) {
        Trace("shutdown.install_failed");

        if (RestoreShutdown()) {
            attachedModule = nullptr;
            FreeLibrary(safetyReference);
            safetyReference = nullptr;
        }

        return;
    }

    kivren::activation::StartActivation(moduleName);
    // The native Painter test needs the lazy catalogue path to verify its mount.
    InstallMapSearchAndCache(!nativeTest && options.prewarmMaps);

    if (options.painterAssets && !nativeTest) {
        needsFrontendCleanup = true;
        InstallPainterPreview(options.overlay, options.index);
        InstallPainterSceneCache(false);
    } else if (nativeTest) {
        needsFrontendCleanup = true;
        InstallPainterSceneCache(true);
    }

    if (!kivren::engine::dowde::skirmish::InstallSlotMenu(image, &Trace)) {
        Trace("skirmish.slot_menu_unavailable");
    }

    Trace("lifecycle.installed");
}
}
