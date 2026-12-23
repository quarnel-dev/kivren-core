// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::engine::dowde {

using CatalogueLog = void (*)(const char*, std::size_t, unsigned long long);

struct CatalogueCallPatch {
    BYTE* call = nullptr;
    BYTE* thunk = nullptr;
    std::int32_t stock = 0;
    std::int32_t installed = 0;
    bool indirect = false;
};

// Install and remove only at a host boundary where no thread can execute
// the call site or still be entering the relay.
bool ConnectCatalogueCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t originalRva,
                          std::uintptr_t destination, CatalogueLog log,
                          CatalogueCallPatch& patch);
bool ConnectCatalogueIndirectCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t slotRva,
                                  std::uintptr_t destination, CatalogueLog log,
                                  CatalogueCallPatch& patch);
bool OwnsCatalogueCall(const CatalogueCallPatch& patch);
bool DisconnectCatalogueCall(CatalogueCallPatch& patch, CatalogueLog log);

} // namespace kivren::engine::dowde
