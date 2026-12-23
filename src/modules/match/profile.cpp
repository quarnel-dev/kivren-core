// SPDX-License-Identifier: MPL-2.0

#include "profile.hpp"
#include "modules/activation/moduleConfig.hpp"

namespace kivren::match::detail {

namespace {

using namespace kivren::activation::configDetail;

std::wstring readSetting(const fs::path& descriptor, const std::wstring& key) {
    wchar_t buffer[1024]{};
    const auto length =
        GetPrivateProfileStringW(L"global", key.c_str(), L"", buffer, 1024, descriptor.c_str());
    requireValid(length < 1023);

    return {buffer, length};
}

// Enumerate names rather than stopping at a gap in the numbered dependency entries.
std::vector<std::wstring> readSettings(const fs::path& descriptor, std::wstring_view prefix) {
    wchar_t names[32768]{};
    const auto length =
        GetPrivateProfileStringW(L"global", nullptr, L"", names, 32768, descriptor.c_str());
    requireValid(length < 32766);

    std::vector<std::wstring> values;

    for (auto* name = names; *name; name += std::wcslen(name) + 1) {
        if (_wcsnicmp(name, prefix.data(), prefix.size()) == 0) {
            auto value = readSetting(descriptor, name);

            if (!value.empty()) {
                values.push_back(std::move(value));
            }
        }
    }

    return values;
}

void addDependencySource(const fs::path& root, const fs::path& relative, bool archive,
                         std::set<std::string>& guards) {
    requireValid(!relative.empty() && !relative.has_root_path());
    auto resolved = root;

    for (auto component = relative.begin(); component != relative.end(); ++component) {
        requireValid(safeComponent(component->c_str()) &&
                     component->native().find(L'%') == std::wstring::npos);

        const bool archiveFile = archive && std::next(component) == relative.end();
        resolved /= *component;

        if (archiveFile) {
            resolved += L".sga";
        }

        const auto flags = GetFileAttributesW(resolved.c_str());

        if (flags == INVALID_FILE_ATTRIBUTES) {
            const auto error = GetLastError();
            requireValid(error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND);

            return;
        }

        requireValid(!(flags & FILE_ATTRIBUTE_REPARSE_POINT));
        requireValid(bool(flags & FILE_ATTRIBUTE_DIRECTORY) != archiveFile);
    }

    guards.insert(std::string(archive ? "G " : "D ") + resolved.u8string());
}

void addDependencySources(const fs::path& directory, const std::wstring& value, bool archive,
                          std::set<std::string>& guards) {
    const fs::path relative(value);

    if (relative.begin() == relative.end() || _wcsicmp(relative.begin()->c_str(), L"%LOCALE%")) {
        addDependencySource(directory, relative, archive, guards);

        return;
    }

    // We do not know which locale the engine selected; all installed locales act as guards.
    const auto locales = directory / L"Locale";

    if (!fs::exists(locales)) {
        return;
    }

    requireValid(plainPath(locales, true));
    fs::path suffix;

    for (auto component = std::next(relative.begin()); component != relative.end(); ++component) {
        suffix /= *component;
    }

    for (const auto& entry : fs::directory_iterator(locales)) {
        if (entry.is_directory()) {
            requireValid(plainPath(entry.path(), true));
            addDependencySource(entry.path(), suffix, archive, guards);
        }
    }
}

void collectDependency(const fs::path& base, const std::wstring& name, std::set<fs::path>& visited,
                       std::set<std::string>& guards) {
    requireValid(safeComponent(name.c_str()) && name.find(L'%') == std::wstring::npos);
    const auto descriptor = base / (name + L".module");

    if (!visited.insert(descriptor).second) {
        return;
    }

    requireValid(visited.size() <= 64 && plainPath(descriptor, false));

    auto directory = base;
    requireValid(appendDirectories(directory, readSetting(descriptor, L"ModFolder").c_str()));

    for (const auto& value : readSettings(descriptor, L"DataFolder.")) {
        addDependencySources(directory, value, false, guards);
    }

    for (const auto& value : readSettings(descriptor, L"ArchiveFile.")) {
        addDependencySources(directory, value, true, guards);
    }

    for (const auto& dependency : readSettings(descriptor, L"RequiredMod.")) {
        collectDependency(base, dependency, visited, guards);
    }
}

// Keep the legacy UA tag so existing loose-file segments remain readable.
std::string profileTag(const fs::path& folder, const fs::path& data) {
    std::string name = folder.filename().u8string();
    auto digest = sha256(name.data(), name.size());
    std::string tag = "M81-";

    for (int index = 0; index < 12; index++) {
        char hex[3];
        sprintf_s(hex, "%02x", digest[index]);
        tag += hex;
    }

    if (!_wcsicmp(folder.filename().c_str(), L"UltimateApocalypse_THB_test") &&
        !_wcsicmp(data.filename().c_str(), L"Data")) {
        tag = "UA8";
    }

    return tag;
}

} // namespace

Profile resolve(fs::path data, fs::path module) {
    using namespace kivren::activation::configDetail;
    data.make_preferred();
    const auto folder = data.parent_path();
    const auto base = folder.parent_path();
    const auto tag = profileTag(folder, data);
    Profile result{tag, {"D " + data.u8string()}};

    if (module.empty() || !plainPath(module, false) || !SgaArchive::decoderAvailable()) {
        return result;
    }

    auto configuredFolder = module.parent_path();

    if (!appendDirectories(configuredFolder, readSetting(module, L"ModFolder").c_str()) ||
        _wcsicmp(configuredFolder.c_str(), folder.c_str()) ||
        _wcsicmp(readSetting(module, L"DataFolder.1").c_str(), L"Data") ||
        !readSetting(module, L"DataFolder.2").empty()) {
        return result;
    }

    std::vector<std::string> archiveMounts;

    for (int index = 1; index <= 256; index++) {
        auto value = readSetting(module, L"ArchiveFile." + std::to_wstring(index));

        if (value.empty()) {
            break;
        }

        if (!safeComponent(value.c_str()) || value.find(L'%') != std::wstring::npos) {
            return result;
        }

        auto file = folder / (value + L".sga");

        if (!plainPath(file, false)) {
            return result;
        }

        archiveMounts.push_back("A " + file.u8string());
    }

    if (archiveMounts.empty()) {
        return result;
    }

    std::set<fs::path> visited;
    std::set<std::string> guards;

    try {
        for (const auto& dependency : readSettings(module, L"RequiredMod.")) {
            collectDependency(base, dependency, visited, guards);
        }
    } catch (const std::runtime_error&) {
        // An unknown dependency layout makes archive resolution ambiguous.
        return result;
    }

    result.mounts.insert(result.mounts.end(), guards.begin(), guards.end());
    result.mounts.insert(result.mounts.end(), archiveMounts.begin(), archiveMounts.end());

    return result;
}

} // namespace kivren::match::detail
