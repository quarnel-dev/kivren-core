// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::loadingIndicator {

// The UI integration uses 12 numbered texture frames. The 72 ms cadence controls
// only spinner animation; it is not the time budget for model loading.
constexpr unsigned kFrames = 12;
constexpr ULONGLONG kFrameMs = 72;

bool ApplyFrame(void* screen, unsigned next);
bool SetLoading(void* screen, bool visible, bool showModel = false);

} // namespace kivren::loadingIndicator
