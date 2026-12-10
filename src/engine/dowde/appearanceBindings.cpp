#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include "core/logFiles.hpp"
#include "engine/dowde/catalogueBindings.hpp"
#include "modules/appearance/internal.hpp"
std::uintptr_t SpinnerDrawHook();
std::uintptr_t SpinnerActivateHook();

namespace kivren::appearance {

HANDLE logFile = INVALID_HANDLE_VALUE;
LARGE_INTEGER epoch, frequency;
LONG armed;
BYTE* verifiedImage;
ApplyFn applyAppearance;
ManagerFn schemeManager;
LoadSchemeFn loadScheme;
bool reuseEnabled;
bool nativeAssetsTest;
bool nativeRetainTest;
DWORD appearanceThread;
bool lifecycleVerified;
void Log(const char* event, const void* ptr, const char* model, long long elapsed) {
    if (logFile == INVALID_HANDLE_VALUE)
        return;

    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    const auto micros = frequency.QuadPart > 0
                            ? (tick.QuadPart - epoch.QuadPart) * 1000000 / frequency.QuadPart
                            : 0;
    char line[384];
    const int n =
        std::snprintf(line, sizeof line, "%lld us tid=%lu %s object=%p elapsed=%lld us %.150s\r\n",
                      static_cast<long long>(micros), GetCurrentThreadId(), event, ptr, elapsed,
                      model ? model : "");
    DWORD written = 0;
    if (n > 0 && n < static_cast<int>(sizeof line))
        WriteFile(logFile, line, static_cast<DWORD>(n), &written, nullptr);
}
volatile LONG modelRevision;
namespace {

// PE build fingerprint and image-relative build/drop addresses. These values
// belong to this verified executable, not to the assets or the selected faction.
constexpr DWORD kTimestamp = 0x6B112A2B;
constexpr DWORD kImageSize = 0x18ED000;
constexpr std::uintptr_t kBuild = 0xC33E70, kDrop = 0xDEC3C0;
constexpr std::uintptr_t kApplyAppearance = 0xC33650;
using BuildFn = void* (*)(const char*);
using DropFn = void (*)(void*);
using InterfaceFn = void* (*)();
BuildFn buildModel;
DropFn destroyModel;
void* TraceBuild(const char* label, const char* model) {
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    InterlockedIncrement(&modelRevision);
    void* obj = buildModel(model);
    QueryPerformanceCounter(&b);
    Log(label, obj, model, (b.QuadPart - a.QuadPart) * 1000000 / frequency.QuadPart);
    return obj;
}

void* BuildBackground(const char* model) {
    return TraceBuild("background.create", model);
}

void* BuildCommander(const char* model) {
    return TraceBuild("commander.create", model);
}

void DropCommander(void* model) {
    Log("commander.destroy", model);
    InterlockedIncrement(&modelRevision);
    destroyModel(model);
    InvalidateCommander(model);
}

void DropBackground(void* model) {
    Log("background.destroy", model);
    ForgetSeed();
    ClearLooks("front-end scene teardown");
    InterlockedIncrement(&modelRevision);
    destroyModel(model);
}

bool IsLabLaunch() {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return false;

    bool ok = false;
    for (int i = 1; i + 1 < argc; ++i) {
        if (!_wcsicmp(argv[i], L"-modname")) {
            if (ok || _wcsicmp(argv[i + 1], L"DoWRewired")) {
                ok = false;
                break;
            }
            ok = true;
        }
    }
    LocalFree(argv);
    return ok;
}

bool InitTiming(bool nativeTest) {
    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 ||
        !QueryPerformanceCounter(&epoch)) {
        return false;
    }

    const auto* name = nativeTest ? L"Kivren-test-painter.log" : L"PainterScene.log";
    logFile = core::OpenDiagnosticLog(name);
    return true;
}
struct Point {
    std::uintptr_t at, original, observer;
};

engine::dowde::CatalogueCallPatch scenePatches[4], appearancePatches[2];

void PatchLog(const char* line, std::size_t, unsigned long long) {
    Log(line);
}

template <std::size_t count>
bool RedirectCalls(BYTE* image, const Point (&points)[count],
                   engine::dowde::CatalogueCallPatch (&patches)[count]) {

    for (std::size_t i = 0; i < count; ++i) {
        const auto& point = points[i];
        if (!engine::dowde::ConnectCatalogueCall(image, point.at, point.original, point.observer,
                                                 &PatchLog, patches[i])) {
            for (auto& patch : patches)
                engine::dowde::DisconnectCatalogueCall(patch, &PatchLog);

            return false;
        }
    }

    return true;
}

template <std::size_t count>
bool RestoreCalls(engine::dowde::CatalogueCallPatch (&patches)[count]) {
    for (const auto& patch : patches) {
        if (patch.call && !engine::dowde::OwnsCatalogueCall(patch))
            return false;
    }

    for (auto& patch : patches) {
        if (!engine::dowde::DisconnectCatalogueCall(patch, &PatchLog))
            return false;
    }

    return true;
}

bool Connect(BYTE* image) {
    Point points[] = {
        {0xC3210A, kBuild, reinterpret_cast<std::uintptr_t>(&BuildBackground)},
        {0xC33943, kBuild, reinterpret_cast<std::uintptr_t>(&BuildCommander)},
        {0xC31D1D, kDrop, reinterpret_cast<std::uintptr_t>(&DropCommander)},
        {0xC31CBE, kDrop, reinterpret_cast<std::uintptr_t>(&DropBackground)},
    };
    return RedirectCalls(image, points, scenePatches);
}

bool ConnectAppearance(BYTE* image) {
    constexpr BYTE prologue[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30};
    if (std::memcmp(image + kApplyAppearance, prologue, sizeof prologue))
        return false;

    Point calls[] = {
        {0xC343CC, kApplyAppearance, reinterpret_cast<std::uintptr_t>(&OnAppearanceSeed)},
        {0xC69FFE, kApplyAppearance, reinterpret_cast<std::uintptr_t>(&OnAppearanceBack)},
    };
    return RedirectCalls(image, calls, appearancePatches);
}

void Arm(bool nativeTest) {
    constexpr BYTE build[] = {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56,
                              0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF9};
    constexpr BYTE dropCaller[] = {0x48, 0x8B, 0xCB, 0xE8, 0x9E, 0xA6, 0x1B,
                                   0x00, 0xBA, 0xF0, 0x00, 0x00, 0x00};

    if ((!nativeTest && !IsLabLaunch()) || InterlockedCompareExchange(&armed, 1, 0) ||
        !InitTiming(nativeTest)) {
        return;
    }

    nativeAssetsTest = nativeTest;
    // Keep ownership-changing experiments opt-in and confined to the separate test profile.
    wchar_t retainTest[4]{};
    nativeRetainTest = nativeTest &&
        GetEnvironmentVariableW(L"KIVREN_TEST_RETAIN_LOOKS", retainTest, 4) == 1 &&
        retainTest[0] == L'1';
    Log(nativeRetainTest ? "session.native_retain" : nativeTest ? "session.native" : "session");

    auto* image = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    if (!image)
        return;

    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 4096)
        return;

    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 ||
        pe->FileHeader.TimeDateStamp != kTimestamp ||
        pe->OptionalHeader.SizeOfImage != kImageSize ||
        std::memcmp(image + kBuild, build, sizeof build) ||
        std::memcmp(image + 0xC31D1A, dropCaller, sizeof dropCaller)) {
        Log("unknown_build");
        return;
    }

    buildModel = reinterpret_cast<BuildFn>(image + kBuild);
    destroyModel = reinterpret_cast<DropFn>(image + kDrop);
    if (!Connect(image)) {
        Log("not_armed");
        return;
    }
    Log("armed");

    lifecycleVerified = ConnectTiming(image);
    Log(lifecycleVerified ? "timing.armed" : "timing.not_armed");
    if (lifecycleVerified && SpinnerDrawHook() && SpinnerActivateHook())
        Log("timing.spinner_chained");

    verifiedImage = image;
    applyAppearance = reinterpret_cast<ApplyFn>(image + kApplyAppearance);
    schemeManager = reinterpret_cast<ManagerFn>(image + 0xC03A80);
    loadScheme = reinterpret_cast<LoadSchemeFn>(image + 0xC03AA0);
    appearanceThread = GetCurrentThreadId();

    wchar_t mode[4]{};
    reuseEnabled =
        nativeTest || (GetEnvironmentVariableW(L"KIVREN_PAINTER_REUSE", mode, 4) == 1 &&
                       mode[0] == L'1');

    wchar_t allMode[4]{};
    const bool allRequested =
        nativeTest || (GetEnvironmentVariableW(L"KIVREN_PAINTER_ALL", allMode, 4) == 1 &&
                       allMode[0] == L'1');

    if (allRequested && lifecycleVerified && reuseEnabled) {
        watchingAssets = WatchCustomFiles();
        Log(ConnectAppearance(image) ? "cache.armed" : "cache.not_armed", nullptr,
            !watchingAssets ? "asset watch unavailable; stock only"
            : nativeTest    ? "live look only; no custom UI or asset index"
                            : "all races; custom assets watched");
    }
}
} // namespace

bool PrepareAppearanceShutdown() {
    if (appearanceThread && GetCurrentThreadId() != appearanceThread)
        return false;

    ForgetSeed();
    ClearLooks("frontend shutdown");
    return true;
}

bool StopAppearanceBindings() {
    if (appearanceThread && GetCurrentThreadId() != appearanceThread)
        return false;

    // Unwind the timing hooks first: they may point to the spinner underneath.
    if (!StopTiming() || !RestoreCalls(appearancePatches) || !RestoreCalls(scenePatches))
        return false;

    StopWatchingCustomFiles();
    reuseEnabled = false;
    lifecycleVerified = false;
    verifiedImage = nullptr;
    appearanceThread = 0;
    Log("appearance.stopped");
    if (logFile != INVALID_HANDLE_VALUE) {
        CloseHandle(logFile);
        logFile = INVALID_HANDLE_VALUE;
    }

    InterlockedExchange(&armed, 0);
    return true;
}
} // namespace kivren::appearance

void InstallPainterSceneCache(bool nativeAssetsTest) {
    kivren::appearance::Arm(nativeAssetsTest);
}
