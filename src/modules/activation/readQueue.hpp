#pragma once

#include "modules/activation/options.hpp"

namespace kivren::activation::queue {

bool Start(const DataRoots& roots);
bool IsActive();
void Observe(const wchar_t* resolvedPath);
bool Stop();

} // namespace kivren::activation::queue
