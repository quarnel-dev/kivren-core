#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::loadingIndicator {

// The Rewired ring ships 12 numbered texture frames. The 72 ms cadence controls
// only spinner animation; it is not the time budget for model loading.
constexpr unsigned kFrames = 12;
constexpr ULONGLONG kFrameMs = 72;

bool ApplyFrame(void* screen, unsigned next);
bool SetLoading(void* screen, bool visible, bool showModel = false);
} // namespace kivren::loadingIndicator
