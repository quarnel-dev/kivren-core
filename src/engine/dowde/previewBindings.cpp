#include "engine/dowde/uiBindings.hpp"
#include <windows.h>
#include <shellapi.h>
#include <cwchar>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include "engine/dowde/previewBindings.hpp"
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
    constexpr std::uintptr_t points[]{0xC79BA4, 0xC7D683, 0xC41BBE};
    constexpr std::uintptr_t targets[]{0xC41BF0, 0xC41BF0, 0xC409C0};
    constexpr BYTE jump[]{0xff, 0x25, 0, 0, 0, 0};

    std::int32_t old[3]{}, replacement[3]{};
    for (unsigned i = 0; i < 3; ++i) {
        auto* at = game + points[i];
        if (*at != 0xe8)
            return false;

        std::memcpy(&old[i], at + 1, 4);
        if (static_cast<std::int64_t>(points[i]) + 5 + old[i] !=
            static_cast<std::int64_t>(targets[i]))
            return false;
    }

    auto base = reinterpret_cast<std::uintptr_t>(game);
    BYTE* relay = nullptr;
    for (std::uintptr_t distance = 0x2000000; distance < 0xa000000; distance += 0x10000) {
        relay = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(base + distance), 4096,
                                                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (relay)
            break;
    }

    if (!relay)
        return false;

    const auto callback = reinterpret_cast<std::uintptr_t>(&QueueApply);
    std::memcpy(relay, jump, 6);
    std::memcpy(relay + 6, &callback, 8);

    const auto paintCallback = reinterpret_cast<std::uintptr_t>(&SplitPaint);
    std::memcpy(relay + 32, jump, 6);
    std::memcpy(relay + 38, &paintCallback, 8);

    DWORD previous{};
    if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &previous) ||
        !FlushInstructionCache(GetCurrentProcess(), relay, 46)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }

    DWORD protections[3]{}, restore{};
    for (unsigned i = 0; i < 3; ++i) {
        if (!VirtualProtect(game + points[i], 5, PAGE_EXECUTE_READWRITE, &protections[i])) {
            for (unsigned j = 0; j < i; ++j)
                VirtualProtect(game + points[j], 5, protections[j], &restore);
            VirtualFree(relay, 0, MEM_RELEASE);
            return false;
        }
        replacement[i] = static_cast<std::int32_t>(
            reinterpret_cast<std::uintptr_t>(relay + (i == 2 ? 32 : 0)) - (base + points[i] + 5));
    }

    originalApply = reinterpret_cast<ApplyFn>(game + targets[0]);
    stockPaint = reinterpret_cast<PaintFn>(game + targets[2]);
    for (unsigned i = 0; i < 3; ++i)
        std::memcpy(game + points[i] + 1, &replacement[i], 4);

    bool ok = true;
    for (unsigned i = 0; i < 3; ++i)
        if (!FlushInstructionCache(GetCurrentProcess(), game + points[i], 5))
            ok = false;
    if (!ok) {
        for (unsigned i = 0; i < 3; ++i) {
            std::memcpy(game + points[i] + 1, &old[i], 4);
            FlushInstructionCache(GetCurrentProcess(), game + points[i], 5);
        }
        originalApply = nullptr;
        stockPaint = nullptr;
    }

    for (unsigned i = 0; i < 3; ++i)
        VirtualProtect(game + points[i], 5, protections[i], &restore);
    if (!ok)
        VirtualFree(relay, 0, MEM_RELEASE);
    return ok;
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

    wchar_t file[1024]{};
    const auto n = GetEnvironmentVariableW(L"KIVREN_COMBINED_PREVIEW_LOG", file, 1024);
    if (installed || !n || n >= 1024)
        return;

    logFile = CreateFileW(file, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                          OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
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
    // Keep callbacks mapped for the lifetime of the selected offline process.
    HMODULE retained{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                            reinterpret_cast<LPCWSTR>(&Draw), &retained)) {
        Log("Could not retain spinner module; static fallback\r\n");
        return;
    }
    Log("Spinner module retained\r\n");
    // Exclusive to the test process. Forward normally unless both slots match.
    owner = GetCurrentThreadId();
    auto patch = [](void* volatile* slot, void* expected, void* replacement) {
        DWORD old{};
        if (!VirtualProtect(const_cast<void**>(slot), sizeof(void*), PAGE_READWRITE, &old))
            return false;

        auto* prior = InterlockedCompareExchangePointer(slot, replacement, expected);
        DWORD restore{};
        VirtualProtect(const_cast<void**>(slot), sizeof(void*), old, &restore);
        return prior == expected;
    };
    if (!patch(activateSlot, reinterpret_cast<void*>(activateStock),
               reinterpret_cast<void*>(&Activate))) {
        Log("Activate slot unavailable; static fallback\r\n");
        return;
    }

    installed = patch(drawSlot, reinterpret_cast<void*>(drawStock), reinterpret_cast<void*>(&Draw));
    if (!installed)
        patch(activateSlot, reinterpret_cast<void*>(&Activate),
              reinterpret_cast<void*>(activateStock));
    Log(installed && ConnectPreview(game) ? "Selection preview experiment armed\r\n"
                                          : "Stock preview fallback\r\n");
}
} // namespace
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
