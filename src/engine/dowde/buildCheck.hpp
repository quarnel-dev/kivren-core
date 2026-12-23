// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::engine::dowde {

bool Matches(BYTE* image, DWORD stamp, DWORD size);
}
