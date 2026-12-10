#pragma once

#include <windows.h>
#include <cstddef>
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
bool ReadAheadComplete(std::uint64_t id, unsigned& files);
bool ConfigureReadAhead();
} // namespace kivren::preview
