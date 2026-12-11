#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>

#if defined(_MSC_VER)
#include <intrin.h>
#endif
#include "engine/dowde/buildCheck.hpp"
#include "core/logFiles.hpp"
#include "modules/activation/readQueue.hpp"
#include "modules/activation/readAhead.hpp"

namespace kivren::activation {
namespace {

using OpenFn = void** (*)(void**, const char*, int);
using ResolveFn = bool (*)(const char*, int, wchar_t*);

constexpr DWORD utilStamp = 0x6b112a76;
constexpr DWORD utilSize = 0x607000;
constexpr DWORD filesystemStamp = 0x6b112a75;
constexpr DWORD filesystemSize = 0x63000;
// The verified Util import and return address belong to the stock RGD loader.
constexpr std::uintptr_t openSlot = 0x5ef3d0;
constexpr std::uintptr_t loaderReturn = 0x15687e;
constexpr int readMode = 1;

void** slot{};
OpenFn stock{};
ResolveFn resolve{};
BYTE* util{};
DWORD owner{};

void Log(const char* line) {
    const auto file = kivren::core::OpenDiagnosticLog(L"RgdLiveAhead.log");
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    DWORD ignored{};
    WriteFile(file, line, static_cast<DWORD>(std::strlen(line)), &ignored, nullptr);
    CloseHandle(file);
}

bool Replace(void* from, void* to) {
    DWORD protection{};
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &protection)) {
        return false;
    }
    const auto previous = InterlockedCompareExchangePointer(slot, to, from);
    DWORD ignored{};
    VirtualProtect(slot, sizeof(*slot), protection, &ignored);
    return previous == from;
}

bool IsRgd(const char* path) {
    if (!path) {
        return false;
    }
    const auto length = std::strlen(path);
    return length > 4 && _stricmp(path + length - 4, ".rgd") == 0;
}

void** OpenWithReadAhead(void** result, const char* path, int mode) {
    // Read the caller here: moving the intrinsic into a helper changes the address.
#if defined(_MSC_VER)
    const auto caller = _ReturnAddress();
#else
    const auto caller = __builtin_return_address(0);
#endif

    if (GetCurrentThreadId() == owner && caller == util + loaderReturn &&
        mode == readMode && queue::IsActive() && IsRgd(path)) {
        const auto incoming = GetLastError();
        wchar_t resolved[pathCapacity]{};
        if (resolve(path, mode, resolved)) {
            queue::Observe(resolved);
        }
        SetLastError(incoming);
    }
    return stock(result, path, mode);
}

} // namespace

void StartReadAhead(const char* moduleName) {
    if (slot) {
        return;
    }

    const auto roots = ReadDataRoots(moduleName);
    if (!roots.count) {
        return;
    }

    util = reinterpret_cast<BYTE*>(GetModuleHandleW(L"Util.dll"));
    const auto filesystem = GetModuleHandleW(L"Filesystem.dll");
    if (!kivren::engine::dowde::Matches(util, utilStamp, utilSize) ||
        !kivren::engine::dowde::Matches(reinterpret_cast<BYTE*>(filesystem),
            filesystemStamp, filesystemSize)) {
        Log("live.unsupported-image\r\n");
        return;
    }

    stock = reinterpret_cast<OpenFn>(GetProcAddress(filesystem,
        "?OpenStream@FilePath@@SA?AVByteStreamProxy@@PEBDW4StreamMode@@@Z"));
    resolve = reinterpret_cast<ResolveFn>(GetProcAddress(filesystem,
        "?ConvertFromAlias@FilePath@@SA_NPEBDW4StreamMode@@PEA_W@Z"));
    auto** candidate = reinterpret_cast<void**>(util + openSlot);
    if (!stock || !resolve || *candidate != reinterpret_cast<void*>(stock)) {
        Log("live.no-binding\r\n");
        return;
    }
    if (!queue::Start(roots)) {
        Log("live.no-workers\r\n");
        return;
    }

    owner = GetCurrentThreadId();
    slot = candidate;
    if (!Replace(reinterpret_cast<void*>(stock), reinterpret_cast<void*>(&OpenWithReadAhead))) {
        slot = nullptr;
        queue::Stop();
        Log("live.install-failed\r\n");
        return;
    }
    Log("live.armed workers=2 window=24\r\n");
}

bool StopReadAhead() {
    bool detached = true;
    if (slot) {
        detached = Replace(reinterpret_cast<void*>(&OpenWithReadAhead),
            reinterpret_cast<void*>(stock));
        if (detached) {
            slot = nullptr;
        }
    }
    const bool stopped = queue::Stop();
    if (!detached || !stopped) {
        Log("live.cleanup-refused\r\n");
    }
    return detached && stopped;
}

} // namespace kivren::ramProbe
