#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <cwchar>
#include "core/config.hpp"

namespace kivren::core {

namespace {

bool IsModuleName(const wchar_t* name) {
    constexpr size_t maxLength = 128;
    size_t length = 0;

    // Accept a single module name, not a path or a second launch option.
    for (; length < maxLength && name[length]; ++length) {
        const wchar_t c = name[length];
        const bool alphanumeric = (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') ||
                                  (c >= L'0' && c <= L'9');
        if (!alphanumeric && !(length && (c == L'_' || c == L'-' || c == L'.')))
            return false;
    }

    return length > 0 && length < maxLength && name[length - 1] != L'.';
}
} // namespace

LaunchProfile ReadLaunchProfile() {
    int argc = 0;
    auto* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return LaunchProfile::none;

    LaunchProfile profile = LaunchProfile::none;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], L"-modname"))
            continue;

        if (profile != LaunchProfile::none || i + 1 == argc || !IsModuleName(argv[i + 1])) {
            profile = LaunchProfile::none;
            break;
        }

        const auto* name = argv[++i];
        if (!_wcsicmp(name, L"DoWRewired")) {
            profile = LaunchProfile::rewired;
        } else if (!_wcsicmp(name, L"KivrenCatalogueTest")) {
            profile = LaunchProfile::catalogueTest;
        } else {
            profile = LaunchProfile::otherMod;
        }
    }

    LocalFree(argv);
    return profile;
}

// Only the bundled Rewired painter uses these asset and log paths.
bool ConfigureRewired() {

    // Sizes are buffer capacities in wchar_t, including the terminator. The larger
    // buffers leave room to append mod-relative paths; oversized values leave stock behavior.
    wchar_t appData[768]{};
    const auto len = GetEnvironmentVariableW(L"APPDATA", appData, 768);
    if (!len || len >= 768)
        return false;

    wchar_t root[1024]{}, overlay[1024]{}, index[1024]{}, sceneLog[1024]{}, previewLog[1024]{};
    const auto good = [](int length) { return length > 0 && length < 1024; };
    if (!good(std::swprintf(root, 1024, L"%ls\\Relic Entertainment\\Dawn of War\\Mods\\DoWRewired",
                            appData)) ||
        !good(std::swprintf(overlay, 1024, L"%ls\\Mod\\Data", root)) ||
        !good(std::swprintf(index, 1024, L"%ls\\PainterAssets.tsv", root)) ||
        !good(std::swprintf(sceneLog, 1024, L"%ls\\PainterScene.log", root)) ||
        !good(std::swprintf(previewLog, 1024, L"%ls\\PainterPreview.log", root)))
        return false;

    const auto attrs = GetFileAttributesW(index);
    if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_DIRECTORY))
        return false;

    return SetEnvironmentVariableW(L"KIVREN_COMBINED_PREVIEW_ROOT", overlay) &&
           SetEnvironmentVariableW(L"KIVREN_COMBINED_PREVIEW_INDEX", index) &&
           SetEnvironmentVariableW(L"KIVREN_COMBINED_PREVIEW_LOG", previewLog) &&
           SetEnvironmentVariableW(L"KIVREN_PAINTER_TRACE_LOG", sceneLog) &&
           SetEnvironmentVariableW(L"KIVREN_PAINTER_REUSE", L"1") &&
           SetEnvironmentVariableW(L"KIVREN_PAINTER_ALL", L"1");
}
} // namespace kivren::core
