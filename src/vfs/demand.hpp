// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "vfs.hpp"

namespace kivren::vfs {

// One synchronous reader per match. The caller owns the thread and the returned stream.
class DemandVolume {
    struct Impl;
    std::unique_ptr<Impl> impl;

  public:
    explicit DemandVolume(const std::filesystem::path&);
    ~DemandVolume();

    // File ID, size, change time and last write time, in cache key order.
    Status stamp(const std::string& key, Size (&out)[4]) noexcept;
    bool valid() const noexcept;
    Status read(const char* relative, Blob& out, Size maxBytes = (64ull << 20)) noexcept;
};

} // namespace kivren::vfs
