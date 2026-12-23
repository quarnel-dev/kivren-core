// SPDX-License-Identifier: MPL-2.0

#include <windows.h>
#include <cstddef>
#include <cwchar>
#include "modules/search/filter.hpp"

namespace kivren::search {

bool Matches(const wchar_t* title, const wchar_t* query) {
    const int n = static_cast<int>(std::wcslen(query));

    if (!n)
        return true;

    const size_t len = std::wcslen(title);

    for (size_t i = 0; i + static_cast<size_t>(n) <= len; ++i)
        if (CompareStringOrdinal(title + i, n, query, n, TRUE) == CSTR_EQUAL)
            return true;
    return false;
}

} // namespace kivren::search
