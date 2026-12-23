// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>
#include "modules/activation/moduleConfig.hpp"

namespace kivren::activation {

using CreateDiskSource = void* (*)(const wchar_t*, int, bool, bool);

bool StartStockMount(ActivationConfig&& config, CreateDiskSource stock);
bool StopStockMount();

} // namespace kivren::activation
