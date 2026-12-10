#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <new>
#include <initializer_list>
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

bool OpenLog(bool nativeTest) {
    wchar_t path[1024]{};
    if (nativeTest) {
        constexpr wchar_t leaf[] = L"Kivren-test-painter.log";
        const auto length = GetTempPathW(1024, path);
        if (!length || length >= 1024 || length + sizeof leaf / sizeof(wchar_t) > 1024) {
            return false;
        }
        std::wmemcpy(path + length, leaf, sizeof leaf / sizeof(wchar_t));
    } else {
        const auto length = GetEnvironmentVariableW(L"KIVREN_PAINTER_TRACE_LOG", path, 1024);
        if (!length || length >= 1024) {
            return false;
        }
    }

    if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 ||
        !QueryPerformanceCounter(&epoch)) {
        return false;
    }

    logFile = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                          OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return logFile != INVALID_HANDLE_VALUE;
}
struct Point {
    std::uintptr_t at, original, observer;
    std::int32_t oldDelta{}, newDelta{};
};
bool RedirectCalls(BYTE* image, Point* points, size_t count) {
    constexpr BYTE jump[] = {0xFF, 0x25, 0, 0, 0, 0};

    for (size_t i = 0; i < count; ++i) {
        auto& p = points[i];
        if (image[p.at] != 0xE8)
            return false;

        std::memcpy(&p.oldDelta, image + p.at + 1, 4);
        if (static_cast<std::int64_t>(p.at) + 5 + p.oldDelta !=
            static_cast<std::int64_t>(p.original))
            return false;
    }

    const auto base = reinterpret_cast<std::uintptr_t>(image);
    BYTE* relay = nullptr;
    for (std::uintptr_t delta = 0x2000000; delta < 0xC000000; delta += 0x10000) {
        relay = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(base + delta), 4096,
                                                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (relay)
            break;
    }

    if (!relay)
        return false;

    for (size_t i = 0; i < count; ++i) {
        auto& p = points[i];
        auto* stub = relay + i * 16;
        std::memcpy(stub, jump, 6);
        std::memcpy(stub + 6, &p.observer, 8);
        p.newDelta =
            static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(stub) - (base + p.at + 5));
    }
    DWORD oldRelay, ignore;
    if (!VirtualProtect(relay, 4096, PAGE_EXECUTE_READ, &oldRelay) ||
        !FlushInstructionCache(GetCurrentProcess(), relay, count * 16)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }
    HMODULE retained = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                            reinterpret_cast<LPCWSTR>(&BuildBackground), &retained)) {
        VirtualFree(relay, 0, MEM_RELEASE);
        return false;
    }
    // A CALL can cross a page boundary. Track protections per unique page.
    struct Page {
        BYTE* base;
        DWORD saved;
    } pages[16]{};
    size_t opened = 0;

    for (size_t i = 0; i < count; ++i) {
        for (auto rva : {points[i].at & ~0xFFFull, (points[i].at + 4) & ~0xFFFull}) {
            auto* page = image + rva;
            bool exists = false;
            for (size_t j = 0; j < opened; ++j)
                exists |= pages[j].base == page;
            if (exists)
                continue;
            DWORD old{};
            if (opened == 16 || !VirtualProtect(page, 4096, PAGE_EXECUTE_READWRITE, &old)) {
                while (opened) {
                    auto& restore = pages[--opened];
                    VirtualProtect(restore.base, 4096, restore.saved, &ignore);
                }
                VirtualFree(relay, 0, MEM_RELEASE);
                return false;
            }
            pages[opened++] = {page, old};
        }
    }

    for (size_t i = 0; i < count; ++i) {
        const auto& p = points[i];
        std::memcpy(image + p.at + 1, &p.newDelta, 4);
    }
    bool flushed = true;
    for (size_t j = 0; j < opened; ++j)
        flushed &= FlushInstructionCache(GetCurrentProcess(), pages[j].base, 4096) != 0;
    if (!flushed) {
        for (size_t i = 0; i < count; ++i) {
            const auto& p = points[i];
            std::memcpy(image + p.at + 1, &p.oldDelta, 4);
        }

        for (size_t j = 0; j < opened; ++j)
            FlushInstructionCache(GetCurrentProcess(), pages[j].base, 4096);
    }

    for (size_t j = 0; j < opened; ++j)
        if (!VirtualProtect(pages[j].base, 4096, pages[j].saved, &ignore))
            Log("protect_restore_failed");
    return flushed;
}

bool Connect(BYTE* image) {
    Point points[] = {
        {0xC3210A, kBuild, reinterpret_cast<std::uintptr_t>(&BuildBackground)},
        {0xC33943, kBuild, reinterpret_cast<std::uintptr_t>(&BuildCommander)},
        {0xC31D1D, kDrop, reinterpret_cast<std::uintptr_t>(&DropCommander)},
        {0xC31CBE, kDrop, reinterpret_cast<std::uintptr_t>(&DropBackground)},
    };
    return RedirectCalls(image, points, sizeof points / sizeof points[0]);
}

bool ConnectAppearance(BYTE* image) {
    constexpr BYTE prologue[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30};
    if (std::memcmp(image + kApplyAppearance, prologue, sizeof prologue))
        return false;

    Point calls[] = {
        {0xC343CC, kApplyAppearance, reinterpret_cast<std::uintptr_t>(&OnAppearanceSeed)},
        {0xC69FFE, kApplyAppearance, reinterpret_cast<std::uintptr_t>(&OnAppearanceBack)},
    };
    return RedirectCalls(image, calls, sizeof calls / sizeof calls[0]);
}

void Arm(bool nativeTest) {
    constexpr BYTE build[] = {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x56,
                              0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xF9};
    constexpr BYTE dropCaller[] = {0x48, 0x8B, 0xCB, 0xE8, 0x9E, 0xA6, 0x1B,
                                   0x00, 0xBA, 0xF0, 0x00, 0x00, 0x00};

    if ((!nativeTest && !IsLabLaunch()) || InterlockedCompareExchange(&armed, 1, 0) ||
        !OpenLog(nativeTest)) {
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
} // namespace kivren::appearance

void InstallPainterSceneCache(bool nativeAssetsTest) {
    kivren::appearance::Arm(nativeAssetsTest);
}
