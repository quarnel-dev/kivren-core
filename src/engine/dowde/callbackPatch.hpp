// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::engine::dowde {

struct CallbackPatch {
    void* volatile* slot = nullptr;
    void* stock = nullptr;
    void* installed = nullptr;

    bool Owns() const {
        return !slot || *slot == installed;
    }

    static bool Replace(void* volatile* at, void* expected, void* value) {
        DWORD previous{};
        auto* page = const_cast<void**>(at);

        if (!VirtualProtect(page, sizeof(void*), PAGE_READWRITE, &previous))
            return false;

        const auto* old = InterlockedCompareExchangePointer(at, value, expected);
        DWORD ignored{};
        VirtualProtect(page, sizeof(void*), previous, &ignored);

        return old == expected;
    }

    bool Connect(void* volatile* at, void* expected, void* value) {
        if (slot || !Replace(at, expected, value))
            return false;

        slot = at;
        stock = expected;
        installed = value;
        return true;
    }

    bool Disconnect() {
        if (!slot)
            return true;

        if (!Replace(slot, installed, stock))
            return false;

        *this = {};
        return true;
    }
};

} // namespace kivren::engine::dowde