// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "vfs/vfs.hpp"

namespace kivren::activation {

struct VolumeStats {
    vfs::Size lists{}, typeQueries{}, fastQueries{}, delegatedLists{}, liveVolumes{},
        diskFallbacks{};
    vfs::Stats cache;
};

VolumeStats ReadVolumeStats() noexcept;

} // namespace kivren::activation

extern "C" void* WrapVolume(void*, const wchar_t*, const wchar_t*, bool) noexcept;
void* WrapModuleVolume(void*, const wchar_t*, const wchar_t*, bool, const wchar_t*) noexcept;
