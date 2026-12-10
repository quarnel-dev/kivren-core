#define WIN32_LEAN_AND_MEAN
#include "core/logFiles.hpp"

#include <cwchar>

namespace kivren::core {

namespace {

constexpr DWORD kPathCapacity = 1024;

HANDLE OpenInDirectory(const wchar_t* base, const wchar_t* folder, const wchar_t* name) {
    wchar_t directory[kPathCapacity]{};
    const auto length = std::swprintf(directory, kPathCapacity, L"%ls\\%ls", base, folder);

    if (length <= 0 || length >= static_cast<int>(kPathCapacity)) {
        return INVALID_HANDLE_VALUE;
    }

    if (!CreateDirectoryW(directory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return INVALID_HANDLE_VALUE;
    }

    const auto attributes = GetFileAttributesW(directory);

    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
        return INVALID_HANDLE_VALUE;
    }

    wchar_t path[kPathCapacity]{};
    const auto pathLength = std::swprintf(path, kPathCapacity, L"%ls\\%ls", directory, name);

    if (pathLength <= 0 || pathLength >= static_cast<int>(kPathCapacity)) {
        return INVALID_HANDLE_VALUE;
    }

    return CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                       OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
}

} // namespace

HANDLE OpenDiagnosticLog(const wchar_t* name) {
    // Use the executable's directory even when the launcher sets a different working directory.
    wchar_t root[kPathCapacity]{};
    const auto length = GetModuleFileNameW(nullptr, root, kPathCapacity);

    if (length && length < kPathCapacity) {
        if (auto* separator = std::wcsrchr(root, L'\\')) {
            *separator = L'\0';
            auto log = OpenInDirectory(root, L".kivren", name);

            if (log != INVALID_HANDLE_VALUE) {
                return log;
            }
        }
    }

    // Some installs are read-only for standard users. Logs must not gate features.
    const auto localLength = GetEnvironmentVariableW(L"LOCALAPPDATA", root, kPathCapacity);

    if (!localLength || localLength >= kPathCapacity) {
        return INVALID_HANDLE_VALUE;
    }

    return OpenInDirectory(root, L"Kivren", name);
}

} // namespace kivren::core
