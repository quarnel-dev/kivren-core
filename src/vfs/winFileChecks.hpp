// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <stdexcept>
#include <string>

#define ensure(x)                                                                                  \
    do {                                                                                           \
        if (!(x))                                                                                  \
            throw std::runtime_error(std::string(#x) + " line " + std::to_string(__LINE__) +       \
                                     " win32 " + std::to_string(GetLastError()));                  \
    } while (0)
