// SPDX-License-Identifier: MPL-2.0

#include "engine/dowde/catalogueBindings.hpp"
#include <cstring>

namespace kivren::engine::dowde {

// Redirect a verified call only, not the global CRC routine or map loader.
// The thunk is allocated as RW and then made RX; the original page protection
// is restored immediately. No stock executable or DLL is written to disk.
static bool ConnectCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t originalRva,
                          std::uintptr_t destination, CatalogueLog log,
                          CatalogueCallPatch& patch, bool indirect) {
    if (patch.call)
        return false;
    const BYTE jump[6] = {0xff, 0x25, 0, 0, 0, 0};

    BYTE* call = image + callRva;
    const auto offset = indirect ? 2 : 1;
    const auto length = offset + sizeof(std::int32_t);
    std::int32_t oldDisplacement;
    std::memcpy(&oldDisplacement, call + offset, sizeof(oldDisplacement));

    if ((indirect ? call[0] != 0xff || call[1] != 0x15 : call[0] != 0xe8) ||
        callRva + length + oldDisplacement != originalRva) {
        return false;
    }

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

    const auto diff = static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(thunk + (indirect ? sizeof(jump) : 0))) -
                      static_cast<std::int64_t>(reinterpret_cast<std::uintptr_t>(call + length));

    if (diff < INT32_MIN || diff > INT32_MAX ||
        !VirtualProtect(call, length, PAGE_EXECUTE_READWRITE, &previous)) {
        VirtualFree(thunk, 0, MEM_RELEASE);

        return false;
    }

    const auto relative = static_cast<std::int32_t>(diff);
    std::memcpy(call + offset, &relative, sizeof(relative));

    const bool flushed = !!FlushInstructionCache(GetCurrentProcess(), call, length);
    bool reverted = false;

    if (!flushed) {
        std::memcpy(call + offset, &oldDisplacement, sizeof(oldDisplacement));
        reverted = !!FlushInstructionCache(GetCurrentProcess(), call, length);
    }

    DWORD ignore;
    const bool restored = !!VirtualProtect(call, length, previous, &ignore);

    if (!restored)
        log("protection_restore_failed", 0, 0);

    if (reverted) {
        VirtualFree(thunk, 0, MEM_RELEASE);
        return false;
    }

    // If both flushes failed, keep the relay alive and record the uncertain site.
    // Unloading must not proceed until this site is proven to be stock.
    patch = {call, thunk, oldDisplacement, relative, indirect};

    if (!flushed)
        log("call_flush_uncertain", 0, 0);

    return flushed;
}

bool ConnectCatalogueCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t originalRva,
                          std::uintptr_t destination, CatalogueLog log, CatalogueCallPatch& patch) {
    return ConnectCall(image, callRva, originalRva, destination, log, patch, false);
}

bool ConnectCatalogueIndirectCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t slotRva,
                                  std::uintptr_t destination, CatalogueLog log,
                                  CatalogueCallPatch& patch) {
    return ConnectCall(image, callRva, slotRva, destination, log, patch, true);
}

bool OwnsCatalogueCall(const CatalogueCallPatch& patch) {
    if (!patch.call ||
        (patch.indirect ? patch.call[0] != 0xff || patch.call[1] != 0x15 : patch.call[0] != 0xe8))
        return false;

    std::int32_t displacement{};
    std::memcpy(&displacement, patch.call + (patch.indirect ? 2 : 1), sizeof(displacement));

    return displacement == patch.installed;
}

bool DisconnectCatalogueCall(CatalogueCallPatch& patch, CatalogueLog log) {
    if (!patch.call)
        return true;

    if (!OwnsCatalogueCall(patch)) {
        log("call_ownership_lost", 0, 0);
        return false;
    }

    DWORD previous;

    if (!VirtualProtect(patch.call, (patch.indirect ? 6 : 5), PAGE_EXECUTE_READWRITE, &previous))
        return false;

    std::memcpy(patch.call + (patch.indirect ? 2 : 1), &patch.stock, sizeof(patch.stock));
    const bool flushed = !!FlushInstructionCache(GetCurrentProcess(), patch.call, (patch.indirect ? 6 : 5));

    if (!flushed) {
        std::memcpy(patch.call + (patch.indirect ? 2 : 1), &patch.installed, sizeof(patch.installed));

        if (!FlushInstructionCache(GetCurrentProcess(), patch.call, (patch.indirect ? 6 : 5)))
            log("call_rollback_uncertain", 0, 0);
    }

    DWORD ignore;

    if (!VirtualProtect(patch.call, (patch.indirect ? 6 : 5), previous, &ignore))
        log("protection_restore_failed", 0, 0);

    if (!flushed)
        return false;

    if (!VirtualFree(patch.thunk, 0, MEM_RELEASE))
        log("call_relay_release_failed", 0, 0);

    patch = {};
    return true;
}

} // namespace kivren::engine::dowde
