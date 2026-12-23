// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>

namespace kivren::search {

bool ResolveSearchUi(BYTE* gameImage, DWORD ownerThread);
void AttachSearch(void* state);
void SetSearchArmed(bool enabled);
bool HasSearchBindings();
bool ReleaseSearchWidgets();

} // namespace kivren::search
