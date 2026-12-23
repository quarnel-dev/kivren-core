// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cwchar>
#include "core/config.hpp"
#include "modules/loadingIndicator/spinner.hpp"

namespace kivren::core {

namespace {

constexpr char testModule[] = "KivrenCatalogueTest";

bool IsModuleName(const char* name) {
    std::size_t length = 0;

    for (; length < 128 && name[length]; ++length) {
        const char c = name[length];
        const bool alphanumeric = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                  (c >= '0' && c <= '9');
        if (!alphanumeric && !(length && (c == '_' || c == '-' || c == '.'))) {
            return false;
        }
    }

    return length > 0 && length < 128 && name[length - 1] != '.';
}

bool IsFile(const wchar_t* path) {
    const auto attributes = GetFileAttributesW(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool FitsPath(int length) {
    return length > 0 && length < 1024;
}

bool HasSpinnerAssets(const wchar_t* overlay) {
    for (unsigned frame = 0; frame < kivren::loadingIndicator::kFrames; ++frame) {
        wchar_t texture[1024]{};

        if (!FitsPath(std::swprintf(texture, 1024, L"%ls\\art\\ui\\textures\\kivren_spinner_%02u.tga",
                                    overlay, frame)) || !IsFile(texture)) {
            return false;
        }
    }

    return true;
}

void ReadPrewarmOption(const wchar_t* module, ModOptions& options) {
    wchar_t prewarm[8]{};
    GetPrivateProfileStringW(L"kivren", L"PrewarmMaps", L"1", prewarm, 8, module);
    options.prewarmMaps = std::wcscmp(prewarm, L"0") != 0;
}

void ReadGameDirectoryOptions(const char* moduleName, ModOptions& options) {
    wchar_t exe[1024]{};
    const auto length = GetModuleFileNameW(nullptr, exe, 1024);

    if (!length || length >= 1024) {
        return;
    }

    auto* separator = std::wcsrchr(exe, L'\\');

    if (!separator) {
        return;
    }

    *separator = L'\0';

    wchar_t module[1024]{};

    if (FitsPath(std::swprintf(module, 1024, L"%ls\\%hs.module", exe, moduleName)) &&
        IsFile(module)) {
        ReadPrewarmOption(module, options);
    }
}

} // namespace

bool IsNativeCatalogueTest(const char* moduleName) {
    if (_stricmp(moduleName, testModule) != 0) {
        return false;
    }

    int argc = 0;
    auto* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    if (!argv) {
        return false;
    }

    bool found = false;

    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"-modname") != 0) {
            continue;
        }

        if (found || i + 1 == argc || _wcsicmp(argv[++i], L"KivrenCatalogueTest") != 0) {
            found = false;
            break;
        }

        found = true;
    }

    LocalFree(argv);

    return found;
}

ModOptions ReadModOptions(const char* moduleName) {
    ModOptions options{};

    if (!IsModuleName(moduleName)) {
        return options;
    }

    wchar_t appData[768]{};
    const auto len = GetEnvironmentVariableW(L"APPDATA", appData, 768);

    if (!len || len >= 768) {
        ReadGameDirectoryOptions(moduleName, options);
        return options;
    }

    // Only the active module is resolved; never use options from the launch argument.
    wchar_t root[1024]{}, module[1024]{};

    if (!FitsPath(std::swprintf(root, 1024, L"%ls\\Relic Entertainment\\Dawn of War\\Mods\\%hs",
                                appData, moduleName)) ||
        !FitsPath(std::swprintf(module, 1024, L"%ls\\%hs.module", root, moduleName)) ||
        !IsFile(module)) {
        ReadGameDirectoryOptions(moduleName, options);

        return options;
    }

    ReadPrewarmOption(module, options);

    if (!FitsPath(std::swprintf(options.overlay, 1024, L"%ls\\Mod\\Data", root)) ||
        !FitsPath(std::swprintf(options.index, 1024, L"%ls\\PainterAssets.tsv", root))) {
        return options;
    }

    const auto overlayAttributes = GetFileAttributesW(options.overlay);
    options.painterAssets = overlayAttributes != INVALID_FILE_ATTRIBUTES &&
                            (overlayAttributes & FILE_ATTRIBUTE_DIRECTORY) &&
                            (HasSpinnerAssets(options.overlay) || IsFile(options.index));
    return options;
}

} // namespace kivren::core
