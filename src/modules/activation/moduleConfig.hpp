// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>
#include <cwchar>
#include <filesystem>
#include <optional>
#include <iterator>
#include <utility>
#include <vector>

namespace kivren::activation {

struct ActivationConfig {
    std::filesystem::path gameDirectory;
    std::filesystem::path dataRoot;
    bool vfsEnabled;
    bool stockProfile = false;
    std::vector<std::filesystem::path> stockRoots;
    std::filesystem::path moduleFile;
};

namespace configDetail {

inline bool plainPath(const std::filesystem::path& path, bool directory) {
    const auto flags = GetFileAttributesW(path.c_str());
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_REPARSE_POINT) &&
           static_cast<bool>(flags & FILE_ATTRIBUTE_DIRECTORY) == directory;
}

inline bool safeComponent(const wchar_t* name) {
    if (!*name || *name == L' ' || *name == L'.') {
        return false;
    }

    auto* p = name;

    for (; *p; ++p) {
        if (*p < 32 || std::wcschr(L"\\/:*?\"<>|", *p)) {
            return false;
        }
    }

    return p[-1] != L'.' && p[-1] != L' ';
}

inline bool appendDirectories(std::filesystem::path& out, const wchar_t* relative) {
    std::filesystem::path path(relative);

    if (path.empty() || path.has_root_path()) {
        return false;
    }

    for (const auto& component : path) {
        if (!safeComponent(component.c_str())) {
            return false;
        }

        out /= component;

        if (!plainPath(out, true)) {
            return false;
        }
    }

    out.make_preferred();

    return true;
}

inline bool hasStockDataFolder(const std::filesystem::path& module) {
    wchar_t keys[32768]{};
    const auto size =
        GetPrivateProfileStringW(L"global", nullptr, L"", keys, 32768, module.c_str());

    if (size >= 32766) {
        return true;
    }

    constexpr wchar_t prefix[] = L"DataFolder.";

    for (auto* key = keys; *key; key += std::wcslen(key) + 1) {
        if (_wcsnicmp(key, prefix, std::size(prefix) - 1) == 0) {
            return true;
        }
    }

    return false;
}

} // namespace configDetail

inline std::optional<ActivationConfig> ReadActivationConfig(const char* name) noexcept try {
    namespace fs = std::filesystem;
    using configDetail::plainPath;
    using configDetail::safeComponent;

    wchar_t id[260];

    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, -1, id, 260) ||
        !safeComponent(id)) {
        return std::nullopt;
    }

    wchar_t path[32768];
    const auto exeLength = GetModuleFileNameW(nullptr, path, 32768);

    if (!exeLength || exeLength >= 32768) {
        return std::nullopt;
    }

    auto game = fs::path(path).parent_path();
    const auto filename = fs::path(id).concat(L".module");
    auto module = game / filename;
    const auto gameModule = plainPath(module, false);
    auto base = game;

    const auto appDataLength = GetEnvironmentVariableW(L"APPDATA", path, 32768);

    if (appDataLength && appDataLength < 32768) {
        auto userBase = fs::path(path) / L"Relic Entertainment/Dawn of War/Mods" / id;
        auto userModule = userBase / filename;

        if (plainPath(userBase, true) && plainPath(userModule, false)) {
            if (gameModule) {
                return std::nullopt;
            }

            base = std::move(userBase);
            module = std::move(userModule);
        } else if (!gameModule) {
            return std::nullopt;
        }
    } else if (!gameModule) {
        return std::nullopt;
    }

    // Keep the old lab switch readable; the new name wins when both are set.
    const auto legacyDefault = GetPrivateProfileIntW(L"kivren", L"KMC2", 1, module.c_str());
    const bool vfsEnabled =
        GetPrivateProfileIntW(L"kivren", L"VFS", legacyDefault == 1, module.c_str()) == 1;

    wchar_t folder[1024]{};
    const auto size =
        GetPrivateProfileStringW(L"global", L"ModFolder", L"", folder, 1024, module.c_str());
    if (!size || size >= 1023 || !configDetail::appendDirectories(base, folder)) {
        return std::nullopt;
    }

    ActivationConfig result{std::move(game), {}, vfsEnabled};
    result.moduleFile = module;
    result.stockProfile = configDetail::hasStockDataFolder(module);

    if (result.stockProfile) {
        if (!vfsEnabled) {
            return result;
        }

        constexpr unsigned maxDataFolders = 32;
        for (unsigned index = 1; index <= maxDataFolders; ++index) {
            wchar_t key[32]{}, relative[1024]{};
            std::swprintf(key, std::size(key), L"DataFolder.%u", index);
            const auto length =
                GetPrivateProfileStringW(L"global", key, L"", relative, 1024, module.c_str());
            auto root = base;

            if (length && length < 1023 && configDetail::appendDirectories(root, relative) &&
                (plainPath(root / L"attrib", true) || !_wcsicmp(relative, L"Data"))) {
                result.stockRoots.push_back(std::move(root));
            }
        }

        return result;
    }

    wchar_t activationFolder[1024]{};
    const auto length = GetPrivateProfileStringW(L"kivren", L"ActivationFolder", L"",
                                                 activationFolder, 1024, module.c_str());
    if (!length || length >= 1023 || !configDetail::appendDirectories(base, activationFolder)) {
        return std::nullopt;
    }

    result.dataRoot = std::move(base);
    return result;
} catch (...) {
    return std::nullopt;
}

} // namespace kivren::activation
