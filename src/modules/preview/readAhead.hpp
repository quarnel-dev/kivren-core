// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstdint>

namespace kivren::preview {

// The worker gets only an asset path and generation, never a game/UI pointer.
struct Selection {
    std::uint64_t id;
    char asset[241];
};

bool EnsureWorker();
void Submit(const Selection& request);
void CancelReadAhead();
bool StopReadAhead();
bool ReadAheadComplete(std::uint64_t id, unsigned& files);
bool ConfigureReadAhead(const wchar_t* overlay, const wchar_t* index);

} // namespace kivren::preview
