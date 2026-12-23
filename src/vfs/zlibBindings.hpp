// SPDX-License-Identifier: MPL-2.0

#pragma once

namespace kivren::vfs::zlibBindings {

inline constexpr wchar_t moduleName[] = L"zlib-ng2.dll";
inline constexpr char compressAtLevel[] = "zng_compress2";
inline constexpr char expandWithSize[] = "zng_uncompress2";
inline constexpr char expand[] = "zng_uncompress";
inline constexpr char checksum[] = "zng_crc32";

} // namespace kivren::vfs::zlibBindings
