// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstddef>
#include <cstdint>

namespace kivren::engine::dowde::filesystem {

// W40k.exe's single source-creation call inside HD Folders registration.
inline constexpr std::uint32_t hostTimestamp = 0x6b112a2b;
inline constexpr std::uint32_t hostImageSize = 0x18ed000;
inline constexpr std::uintptr_t stockDataSourceCall = 0x11c3219;
inline constexpr std::uintptr_t stockDataSourceImport = 0x13232a0;

inline constexpr wchar_t moduleName[] = L"Filesystem.dll";

// Filesystem.dll build supported by the activation adapter.
inline constexpr std::uint32_t imageTimestamp = 0x6b112a75;
inline constexpr std::uint32_t imageSize = 0x63000;

inline constexpr char createFilePathHD[] = "?Create@FilePathHD@@SAPEAV1@PEB_WW4StreamMode@@_N2@Z";
inline constexpr char addSourceAlias[] = "?AddAlias@FilePath@@SA_NPEBD0JPEAVSource@1@@Z";
inline constexpr char streamSourceId[] =
    "?GetStreamSourceID@FilePath@@SA?AVSourceID@1@PEBDW4StreamMode@@@Z";
inline constexpr char invalidSourceId[] = "?InvalidID@SourceID@FilePath@@2V12@B";
inline constexpr char removeSourceAlias[] = "?RemoveAlias@FilePath@@SA_NPEBD0@Z";

inline constexpr char constructRamStream[] = "??0RamStream@@QEAA@XZ";
inline constexpr char destroyRamStream[] = "??1RamStream@@UEAA@XZ";
inline constexpr char attachRamStream[] = "?Attach@RamStream@@QEAA_NPEAX_K_NW4StreamMode@@@Z";
inline constexpr char openWithExtensionList[] =
    "?FileOpenExtList@Source@FilePath@@UEAAPEAVByteStream@@PEBDW4StreamMode@@PEAPEBD_KAEA_K@Z";

inline constexpr std::size_t ramStreamSize = 0x140;

namespace sourceSlot {

inline constexpr int destroy = 0;
inline constexpr int fromPhysicalPath = 1;
inline constexpr int toPhysicalPath = 2;
inline constexpr int open = 3;
inline constexpr int remove = 5;
inline constexpr int access = 6;
inline constexpr int type = 7;
inline constexpr int modifiedTime = 8;
inline constexpr int list = 9;
inline constexpr int isModified = 10;

} // namespace sourceSlot

inline constexpr int listCallbackAddSlot = 1;

} // namespace kivren::engine::dowde::filesystem
