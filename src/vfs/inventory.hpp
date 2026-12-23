// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <string>

namespace kivren::vfs {

// Convert a relative asset path to the engine lookup key.
std::string normalizePath(std::string path);

} // namespace kivren::vfs
