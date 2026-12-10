#pragma once

#include <windows.h>

namespace kivren::engine::dowde {

// Returns the mounted module record only when it names this Kivren DLL.
const void* SelectedModule(BYTE* image, HMODULE self);

// Compare the internal name of a record returned by SelectedModule.
bool ModuleNameEquals(const void* module, const char* expected);
}
