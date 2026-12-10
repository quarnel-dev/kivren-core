#include "engine/dowde/catalogueBindings.hpp"
#include <cstring>

namespace kivren::engine::dowde {

// Redirect a verified call only, not the global CRC routine or map loader.
// The thunk is allocated as RW and then made RX; the original page protection
// is restored immediately. No stock executable or DLL is written to disk.
bool ConnectCatalogueCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t originalRva,
                          std::uintptr_t destination, CatalogueLog log) {
    const BYTE jump[6] = {0xff, 0x25, 0, 0, 0, 0};

    BYTE* call = image + callRva;
    std::int32_t oldDisplacement;
    std::memcpy(&oldDisplacement, call + 1, sizeof(oldDisplacement));

    if (call[0] != 0xe8 || callRva + 5 + oldDisplacement != originalRva)
        return false;

    SYSTEM_INFO si{};
    GetSystemInfo(&si);

    const std::uintptr_t step = si.dwAllocationGranularity;
    const auto origin = reinterpret_cast<std::uintptr_t>(call) & ~(step - 1);

    BYTE* thunk = nullptr;
    for (std::uintptr_t delta = step; delta < 0x10000000 && !thunk; delta += step)
        thunk = static_cast<BYTE*>(VirtualAlloc(reinterpret_cast<void*>(origin + delta), 4096,
                                                MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));

    if (!thunk)
        return false;

    std::memcpy(thunk, jump, sizeof(jump));
    std::memcpy(thunk + sizeof(jump), &destination, sizeof(destination));

    DWORD previous;
    if (!VirtualProtect(thunk, 4096, PAGE_EXECUTE_READ, &previous) ||
        !FlushInstructionCache(GetCurrentProcess(), thunk, 14)) {
        VirtualFree(thunk, 0, MEM_RELEASE);
        return false;
    }

    const auto diff = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(thunk)) -
                      static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(call + 5));

    if (diff < INT32_MIN || diff > INT32_MAX ||
        !VirtualProtect(call, 5, PAGE_EXECUTE_READWRITE, &previous)) {
        VirtualFree(thunk, 0, MEM_RELEASE);
        return false;
    }

    const auto relative = static_cast<std::int32_t>(diff);
    std::memcpy(call + 1, &relative, sizeof(relative));

    const bool flushed = !!FlushInstructionCache(GetCurrentProcess(), call, 5);
    if (!flushed)
        std::memcpy(call + 1, &oldDisplacement, sizeof(oldDisplacement));

    DWORD ignore;
    const bool restored = !!VirtualProtect(call, 5, previous, &ignore);

    if (!restored)
        log("protection_restore_failed", 0, 0);

    return flushed;
}
} // namespace kivren::engine::dowde
