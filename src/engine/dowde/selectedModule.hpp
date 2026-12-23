// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::engine::dowde {

// Returns the mounted module record only when it names this Kivren DLL.
const void* SelectedModule(BYTE* image, HMODULE self);

// The name is used only to resolve this mount's assets and settings.
inline constexpr unsigned moduleNameCapacity = 128;
bool ReadModuleName(const void* module, char (&name)[moduleNameCapacity]);
}
