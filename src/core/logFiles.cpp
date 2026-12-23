// SPDX-License-Identifier: MPL-2.0

#define WIN32_LEAN_AND_MEAN
#include "core/logFiles.hpp"

#include <cstdio>
#include <cwchar>

namespace kivren::core {

namespace {

constexpr DWORD kPathCapacity = 1024;

bool EnsureDirectory(const wchar_t* directory) {
    if (!CreateDirectoryW(directory, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return false;
    }

    const auto attributes = GetFileAttributesW(directory);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) &&
           !(attributes & FILE_ATTRIBUTE_REPARSE_POINT);
}

HANDLE OpenInDirectory(const wchar_t* base, const wchar_t* folder, const wchar_t* name) {
    wchar_t root[kPathCapacity]{};
    const auto rootLength = std::swprintf(root, kPathCapacity, L"%ls\\%ls", base, folder);

    if (rootLength <= 0 || rootLength >= static_cast<int>(kPathCapacity) ||
        !EnsureDirectory(root)) {
        return INVALID_HANDLE_VALUE;
    }

    wchar_t directory[kPathCapacity]{};
    const auto length = std::swprintf(directory, kPathCapacity, L"%ls\\Logs", root);

    if (length <= 0 || length >= static_cast<int>(kPathCapacity) ||
        !EnsureDirectory(directory)) {
        return INVALID_HANDLE_VALUE;
    }

    wchar_t path[kPathCapacity]{};
    const auto pathLength = std::swprintf(path, kPathCapacity, L"%ls\\%ls", directory, name);

    if (pathLength <= 0 || pathLength >= static_cast<int>(kPathCapacity)) {
        return INVALID_HANDLE_VALUE;
    }

    auto file = CreateFileW(path, FILE_APPEND_DATA | FILE_READ_ATTRIBUTES,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                            OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT,
                            nullptr);

    if (file != INVALID_HANDLE_VALUE) {
        BY_HANDLE_FILE_INFORMATION info{};

        if (!GetFileInformationByHandle(file, &info) ||
            (info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
            CloseHandle(file);
            return INVALID_HANDLE_VALUE;
        }
    }

    return file;
}

void WriteEvent(const wchar_t* filename, const char* component, const char* message) noexcept {
    const auto file = OpenDiagnosticLog(filename);

    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    SYSTEMTIME time{};
    GetLocalTime(&time);

    char line[1024]{};
    const auto length = std::snprintf(
        line, sizeof(line), "%04u-%02u-%02u %02u:%02u:%02u.%03u [pid=%lu] [%s] %s\r\n",
        unsigned(time.wYear), unsigned(time.wMonth), unsigned(time.wDay), unsigned(time.wHour),
        unsigned(time.wMinute), unsigned(time.wSecond), unsigned(time.wMilliseconds),
        GetCurrentProcessId(), component, message);

    if (length > 0 && length < int(sizeof(line))) {
        DWORD written{};
        WriteFile(file, line, DWORD(length), &written, nullptr);
    }

    CloseHandle(file);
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

void LogPerformance(const char* component, const char* message) noexcept {
    WriteEvent(L"Performance.log", component, message);
}

void LogError(const char* component, const char* message) noexcept {
    WriteEvent(L"Errors.log", component, message);
}

} // namespace kivren::core
