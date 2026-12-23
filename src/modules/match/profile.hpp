// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "source.hpp"

namespace kivren::match::detail {

struct Profile {
    std::string tag;
    std::vector<std::string> mounts;
};

Profile resolve(fs::path data, fs::path module);

} // namespace kivren::match::detail
