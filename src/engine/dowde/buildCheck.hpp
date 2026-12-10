#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::engine::dowde {

bool Matches(BYTE* image, DWORD stamp, DWORD size);
}
