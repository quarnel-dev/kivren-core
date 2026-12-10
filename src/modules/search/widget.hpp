#pragma once

#include <windows.h>
#include <cstddef>
#include <cstdint>

namespace kivren::search {

bool ResolveSearchUi(BYTE* gameImage, DWORD ownerThread);
void AttachSearch(void* state);
void SetSearchArmed(bool enabled);
} // namespace kivren::search
