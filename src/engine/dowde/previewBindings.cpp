#include "engine/dowde/uiBindings.hpp"
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstring>
#include "core/logFiles.hpp"
#include "engine/dowde/previewBindings.hpp"
#include "engine/dowde/callbackPatch.hpp"
#include "engine/dowde/catalogueBindings.hpp"
#include "engine/dowde/buildCheck.hpp"
#include "modules/preview/reveal.hpp"
#include "modules/preview/readAhead.hpp"

namespace kivren::preview {

// Image-relative import slots for the stock draw and activate functions.
// The installer checks the executable and UI versions and the current slot targets.
constexpr uintptr_t kDrawSlot = 0x1325BB8;
constexpr uintptr_t kActivateSlot = 0x1325948;
constexpr char kScreen[] = "UnitCustomization";
ActivateFn activateStock;
Unary drawStock, constructLabel, destroyLabel, unbind;
PtrFn currentScreen, getRoot, getWidget;
TextFn screenName, widgetName;
BindRaw bindRaw;
BindChild bindChild;
TextureFn setTexture;
DWORD owner;
SetVisibleFn setVisible;
Unary constructProxy, destroyProxy;
ApplyFn originalApply;
PaintFn stockPaint;
namespace {

bool installed;
engine::dowde::CallbackPatch drawPatch, activatePatch;
engine::dowde::CatalogueCallPatch previewPatches[3];

void PatchLog(const char* line, std::size_t, unsigned long long) {
    Log(line);
    Log("\r\n");
}
HANDLE logFile = INVALID_HANDLE_VALUE;

template <class T> T Get(HMODULE mod, const char* name) {
    return reinterpret_cast<T>(GetProcAddress(mod, name));
}
} // namespace

void Log(const char* line) {
    if (logFile == INVALID_HANDLE_VALUE)
        return;

    DWORD count{};
    WriteFile(logFile, line, static_cast<DWORD>(std::strlen(line)), &count, nullptr);
}

bool IsPainter(const char* name) {
    if (!name)
        return false;

    if (const auto* p = std::strrchr(name, '/'))
        name = p + 1;
    if (const auto* p = std::strrchr(name, '\\'))
        name = p + 1;
    return !_stricmp(name, kScreen) || !_stricmp(name, "UnitCustomization.screen");
}

namespace {

bool ConnectPreview(BYTE* game) {
    // Two selection call sites and the paint call inside stock preview application.
    constexpr std::uintptr_t points[]{0xC79BA4, 0xC7D683, 0xC41BBE};
    constexpr std::uintptr_t targets[]{0xC41BF0, 0xC41BF0, 0xC409C0};
    const std::uintptr_t hooks[]{reinterpret_cast<std::uintptr_t>(&QueueApply),
                                 reinterpret_cast<std::uintptr_t>(&QueueApply),
                                 reinterpret_cast<std::uintptr_t>(&SplitPaint)};

    originalApply = reinterpret_cast<ApplyFn>(game + targets[0]);
    stockPaint = reinterpret_cast<PaintFn>(game + targets[2]);
    for (unsigned i = 0; i < 3; ++i) {
        if (!engine::dowde::ConnectCatalogueCall(game, points[i], targets[i], hooks[i],
                                                &PatchLog, previewPatches[i])) {
            for (auto& patch : previewPatches)
                engine::dowde::DisconnectCatalogueCall(patch, &PatchLog);

            return false;
        }
    }

    return true;
}

bool IsThisLaunch() {
    constexpr wchar_t profile[] = L"DoWRewired";
    int argc{};
    auto* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return false;

    bool matched{};
    for (int i = 1; i + 1 < argc; ++i) {
        if (!_wcsicmp(argv[i], L"-modname")) {
            matched = !_wcsicmp(argv[i + 1], profile);
            ++i;
        }
    }
    LocalFree(argv);
    return matched;
}

void Arm() {
    if (!IsThisLaunch())
        return;

    if (installed)
        return;

    logFile = kivren::core::OpenDiagnosticLog(L"PainterPreview.log");
    auto* game = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    auto ui = GetModuleHandleW(L"UserInterface.dll");
    if (!engine::dowde::Matches(game, 0x6B112A2B, 0x18ED000) ||
        !engine::dowde::Matches(reinterpret_cast<BYTE*>(ui), 0x6B112A76, 0x230000)) {
        Log("Unexpected game or UI build; static fallback\r\n");
        return;
    }

    activateStock = Get<ActivateFn>(ui, kivren::engine::dowde::exports::activateScreenByName);
    drawStock = Get<Unary>(ui, kivren::engine::dowde::exports::drawScreenManager);
    currentScreen = Get<PtrFn>(ui, kivren::engine::dowde::exports::getCurrentScreenScreenManager);
    screenName = Get<TextFn>(ui, kivren::engine::dowde::exports::getNameScreen);
    widgetName = Get<TextFn>(ui, kivren::engine::dowde::exports::getNameWidget);
    getRoot = Get<PtrFn>(ui, kivren::engine::dowde::exports::getRootWidgetScreen);
    getWidget = Get<PtrFn>(ui, kivren::engine::dowde::exports::getWidgetWidgetProxy);

    constructLabel = Get<Unary>(ui, kivren::engine::dowde::exports::constructArtLabel);
    destroyLabel = Get<Unary>(ui, kivren::engine::dowde::exports::destroyArtLabel);
    unbind = Get<Unary>(ui, kivren::engine::dowde::exports::unbindWidgetProxy);
    bindRaw = Get<BindRaw>(ui, kivren::engine::dowde::exports::bindRawWidget);
    bindChild = Get<BindChild>(ui, kivren::engine::dowde::exports::bindChildWidget);

    setTexture = Get<TextureFn>(ui, kivren::engine::dowde::exports::setTextureWidgetProxy);
    setVisible = Get<SetVisibleFn>(ui, kivren::engine::dowde::exports::setVisibleWidgetProxy);
    constructProxy = Get<Unary>(ui, kivren::engine::dowde::exports::constructWidgetProxy);
    destroyProxy = Get<Unary>(ui, kivren::engine::dowde::exports::destroyWidgetProxy);

    const bool readAheadConfigured = ConfigureReadAhead();
    if (!setVisible || !constructProxy || !destroyProxy || !readAheadConfigured) {
        Log("Preview UI or catalog unavailable; stock fallback\r\n");
        return;
    }

    if (!activateStock || !drawStock || !currentScreen || !screenName || !widgetName || !getRoot ||
        !getWidget || !constructLabel || !destroyLabel || !unbind || !bindRaw || !bindChild ||
        !setTexture) {
        Log("Missing UI API; static fallback\r\n");
        return;
    }

    auto* drawSlot = reinterpret_cast<void* volatile*>(game + kDrawSlot);
    auto* activateSlot = reinterpret_cast<void* volatile*>(game + kActivateSlot);
    if (*drawSlot != reinterpret_cast<void*>(drawStock) ||
        *activateSlot != reinterpret_cast<void*>(activateStock)) {
        Log("Unexpected draw or activate target; static fallback\r\n");
        return;
    }
    // A mod scan releases its temporary handle even when this test is selected.
    // Exclusive to the test process. Forward normally unless both slots match.
    owner = GetCurrentThreadId();
    if (!activatePatch.Connect(activateSlot, reinterpret_cast<void*>(activateStock),
                               reinterpret_cast<void*>(&Activate))) {
        Log("Activate slot unavailable; static fallback\r\n");
        return;
    }

    installed = drawPatch.Connect(drawSlot, reinterpret_cast<void*>(drawStock),
                                  reinterpret_cast<void*>(&Draw));
    if (!installed)
        activatePatch.Disconnect();

    Log(installed && ConnectPreview(game) ? "Selection preview experiment armed\r\n"
                                          : "Stock preview fallback\r\n");
}
} // namespace

bool StopPreviewBindings() {
    if ((owner && GetCurrentThreadId() != owner) || !drawPatch.Owns() || !activatePatch.Owns())
        return false;

    for (const auto& patch : previewPatches) {
        if (patch.call && !engine::dowde::OwnsCatalogueCall(patch))
            return false;
    }

    if (!ResetFrontendPreview())
        return false;

    for (auto& patch : previewPatches) {
        if (!engine::dowde::DisconnectCatalogueCall(patch, &PatchLog))
            return false;
    }

    if (!drawPatch.Disconnect() || !activatePatch.Disconnect())
        return false;

    Log("preview.stopped\r\n");
    installed = false;
    owner = 0;
    if (logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(logFile);
        logFile = INVALID_HANDLE_VALUE;
    }

    return true;
}
} // namespace kivren::preview

void InstallPainterPreview() {
    kivren::preview::Arm();
}

std::uintptr_t SpinnerDrawHook() {
    return kivren::preview::installed ? reinterpret_cast<std::uintptr_t>(&kivren::preview::Draw)
                                      : 0;
}

std::uintptr_t SpinnerActivateHook() {
    return kivren::preview::installed ? reinterpret_cast<std::uintptr_t>(&kivren::preview::Activate)
                                      : 0;
}
