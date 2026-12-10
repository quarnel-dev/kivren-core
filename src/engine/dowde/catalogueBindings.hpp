#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::engine::dowde {

using CatalogueLog = void (*)(const char*, std::size_t, unsigned long long);

bool ConnectCatalogueCall(BYTE* image, std::uintptr_t callRva, std::uintptr_t originalRva,
                          std::uintptr_t destination, CatalogueLog log);
} // namespace kivren::engine::dowde