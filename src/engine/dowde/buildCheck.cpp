// SPDX-License-Identifier: MPL-2.0

#include "engine/dowde/buildCheck.hpp"

namespace kivren::engine::dowde {

bool Matches(BYTE* image, DWORD stamp, DWORD size) {
    if (!image)
        return false;

    auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(image);

    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 || dos->e_lfanew > 4096)
        return false;

    auto* hdr = reinterpret_cast<const IMAGE_NT_HEADERS64*>(image + dos->e_lfanew);
    return hdr->Signature == IMAGE_NT_SIGNATURE &&
           hdr->FileHeader.Machine == IMAGE_FILE_MACHINE_AMD64 &&
           hdr->FileHeader.TimeDateStamp == stamp && hdr->OptionalHeader.SizeOfImage == size;
}

} // namespace kivren::engine::dowde
