#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cwchar>
#include "modules/activation/options.hpp"

namespace kivren::activation {
namespace {

constexpr wchar_t settings[] = L"kivren";
constexpr unsigned maxDataKeys = 32;

bool Fits(int length) {
    return length > 0 && static_cast<unsigned>(length) < pathCapacity;
}

bool SafeComponent(const wchar_t* name) {
    if (!name || !*name || *name == L' ' || *name == L'.') {
        return false;
    }

    auto* end = name;
    for (; *end; ++end) {
        if (*end < 32 || std::wcschr(L"\\/:*?\"<>|", *end)) {
            return false;
        }
    }

    return end[-1] != L'.' && end[-1] != L' ';
}

bool IsPlainPath(const wchar_t* path, bool directory) {
    const auto flags = GetFileAttributesW(path);
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT) &&
           static_cast<bool>(flags & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

// Check every declared component without allowing rooted paths, dot segments
// or directory junctions. Only loose files below these roots are eligible.
bool AppendDirectories(wchar_t (&path)[pathCapacity], const wchar_t* relative) {
    const auto size = std::wcslen(relative);
    if (!size || size >= pathCapacity) {
        return false;
    }

    wchar_t parts[pathCapacity]{};
    std::wcscpy(parts, relative);
    for (auto* part = parts;;) {
        auto* next = std::wcspbrk(part, L"\\/");
        if (next) {
            *next = L'\0';
        }

        const auto prefix = std::wcslen(path);
        if (!SafeComponent(part) || prefix + std::wcslen(part) + 2 > pathCapacity) {
            return false;
        }

        path[prefix] = L'\\';
        std::wcscpy(path + prefix + 1, part);
        if (!IsPlainPath(path, true)) {
            return false;
        }

        if (!next) {
            return true;
        }

        part = next + 1;
    }
}

bool IsEnabled(const wchar_t* module) {
    wchar_t enabled[8]{};
    GetPrivateProfileStringW(settings, L"RgdReadAhead", L"0", enabled, 8, module);
    return std::wcscmp(enabled, L"1") == 0;
}

void AddRoot(DataRoots& roots, const wchar_t* base, const wchar_t* dataPath) {
    wchar_t path[pathCapacity]{};
    std::wcscpy(path, base);
    if (!AppendDirectories(path, dataPath) || !AppendDirectories(path, L"Attrib")) {
        return;
    }

    const auto size = std::wcslen(path);
    if (size + 2 > pathCapacity) {
        return;
    }

    path[size] = L'\\';
    path[size + 1] = L'\0';
    for (unsigned i = 0; i < roots.count; ++i) {
        if (_wcsicmp(roots.paths[i], path) == 0) {
            return;
        }
    }

    std::wcscpy(roots.paths[roots.count++], path);
}

} // namespace

DataRoots ReadDataRoots(const char* moduleName) {
    DataRoots roots{};
    wchar_t name[128]{};
    if (!moduleName || !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, moduleName, -1,
                                           name, 128) || !SafeComponent(name)) {
        return roots;
    }

    wchar_t game[pathCapacity]{}, appData[pathCapacity]{};
    wchar_t gameModule[pathCapacity]{}, userModule[pathCapacity]{}, userBase[pathCapacity]{};
    const auto length = GetModuleFileNameW(nullptr, game, pathCapacity);
    if (!length || length >= pathCapacity) {
        return roots;
    }

    auto* separator = std::wcsrchr(game, L'\\');
    if (!separator) {
        return roots;
    }

    *separator = L'\0';
    const bool gameFile = Fits(std::swprintf(gameModule, pathCapacity, L"%ls\\%ls.module",
                                            game, name)) && IsPlainPath(gameModule, false);
    const auto appDataLength = GetEnvironmentVariableW(L"APPDATA", appData, pathCapacity);
    const bool userFile = appDataLength && appDataLength < pathCapacity &&
        Fits(std::swprintf(userBase, pathCapacity,
                           L"%ls\\Relic Entertainment\\Dawn of War\\Mods\\%ls", appData, name)) &&
        Fits(std::swprintf(userModule, pathCapacity, L"%ls\\%ls.module", userBase, name)) &&
        IsPlainPath(userBase, true) && IsPlainPath(userModule, false);

    // If both files exist, the module name alone doesn't say which was mounted.
    if (gameFile == userFile) {
        return roots;
    }

    const auto* module = gameFile ? gameModule : userModule;
    if (!IsEnabled(module)) {
        return roots;
    }

    wchar_t base[pathCapacity]{}, folder[pathCapacity]{};
    const auto folderLength = GetPrivateProfileStringW(L"global", L"ModFolder", L"",
                                                       folder, pathCapacity, module);
    if (!folderLength || folderLength >= pathCapacity - 1) {
        return roots;
    }

    std::wcscpy(base, gameFile ? game : userBase);
    if (!AppendDirectories(base, folder)) {
        return roots;
    }

    for (unsigned i = 1; i <= maxDataKeys && roots.count < maxDataRoots; ++i) {
        wchar_t key[32]{}, path[pathCapacity]{};
        std::swprintf(key, 32, L"DataFolder.%u", i);
        const auto dataLength = GetPrivateProfileStringW(L"global", key, L"", path,
                                                        pathCapacity, module);
        if (dataLength && dataLength < pathCapacity - 1) {
            AddRoot(roots, base, path);
        }
    }

    return roots;
}

} // namespace kivren::activation
