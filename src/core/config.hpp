// SPDX-License-Identifier: MPL-2.0

#pragma once

namespace kivren::core {

struct ModOptions {
    bool prewarmMaps = true;
    bool painterAssets;
    wchar_t overlay[1024];
    wchar_t index[1024];
};

bool IsNativeCatalogueTest(const char* moduleName);
ModOptions ReadModOptions(const char* moduleName);

} // namespace kivren::core
