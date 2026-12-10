#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::engine::dowde {

using CatalogueLog = void (*)(const char*, size_t, unsigned long long);

bool ConnectCatalogueCall(BYTE* image, uintptr_t callRva, uintptr_t originalRva,
                          uintptr_t destination, CatalogueLog log);
} // namespace kivren::engine::dowde