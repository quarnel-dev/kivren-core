// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstddef>
#include <string>

namespace kivren::vfs::kmc2 {

// KMC2 stores a 4-byte signature, two hex digests and the 4-byte index length.
// Every payload block has a 4-byte stored length and a hex digest in the index.
inline constexpr std::size_t blockSize = 1 << 20;
inline constexpr std::size_t digestSize = 64;
inline constexpr std::size_t indexDigestOffset = 4 + digestSize;
inline constexpr std::size_t indexSizeOffset = indexDigestOffset + digestSize;
inline constexpr std::size_t headerSize = indexSizeOffset + 4;
inline constexpr std::size_t blockRecordSize = 4 + digestSize;
inline constexpr std::size_t maxIndexSize = 1 << 24;

#ifdef K_VFS_WITH_KMC2
std::string sha256Hex(const void* data, std::size_t size);
#endif

} // namespace kivren::vfs::kmc2
