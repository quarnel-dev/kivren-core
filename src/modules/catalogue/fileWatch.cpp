// SPDX-License-Identifier: MPL-2.0

#include <windows.h>
#include <cstddef>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include "modules/catalogue/fileWatch.hpp"

namespace kivren::catalogue {

namespace {

// Watch both physical roots that supply this lab and its stock map archives.
// On any relevant event or loss of watcher coverage, do not use the snapshot.
struct Watch {
    HANDLE directory = INVALID_HANDLE_VALUE;
    HANDLE event = nullptr;
    OVERLAPPED operation{};
    alignas(DWORD) BYTE buffer[32768]{};
    bool pending = false;
};
Watch gameWatch, dataWatch;

bool StopWatch(Watch& w) {
    if (w.pending) {
        // Cancellation is only a request. The kernel may still write to OVERLAPPED
        // and its buffer until completion, so keep both alive until it finishes.
        if (!CancelIoEx(w.directory, &w.operation) && GetLastError() != ERROR_NOT_FOUND)
            return false;

        DWORD ignored = 0;

        if (!GetOverlappedResult(w.directory, &w.operation, &ignored, TRUE) &&
            GetLastError() != ERROR_OPERATION_ABORTED)
            return false;

        w.pending = false;
    }

    if (w.directory != INVALID_HANDLE_VALUE) {
        if (!CloseHandle(w.directory))
            return false;

        w.directory = INVALID_HANDLE_VALUE;
    }

    if (w.event) {
        if (!CloseHandle(w.event))
            return false;

        w.event = nullptr;
    }

    return true;
}

bool ArmWatch(Watch& w) {
    w.operation = {};
    w.operation.hEvent = w.event;

    if (!ResetEvent(w.event))
        return false;

    w.pending = !!ReadDirectoryChangesW(
        w.directory, w.buffer, sizeof(w.buffer), TRUE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_SIZE |
            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_CREATION,
        nullptr, &w.operation, nullptr);
    return w.pending;
}

bool OpenWatch(Watch& w, const wchar_t* directory) {
    if (GetDriveTypeW(directory) == DRIVE_REMOTE)
        return false;

    w.directory = CreateFileW(
        directory, FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    if (w.directory == INVALID_HANDLE_VALUE)
        return false;

    w.event = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    return w.event && ArmWatch(w);
}

bool EndsIn(const wchar_t* name, size_t len, const wchar_t* suffix) {
    const size_t n = std::wcslen(suffix);
    return len >= n && _wcsnicmp(name + len - n, suffix, n) == 0;
}

bool IsNewModProfile(const wchar_t* name, size_t length) {
    constexpr wchar_t prefix[] = L"Profiles\\Profile";
    constexpr size_t prefixLength = sizeof(prefix) / sizeof(*prefix) - 1;

    if (length <= prefixLength || _wcsnicmp(name, prefix, prefixLength) != 0) {
        return false;
    }

    auto index = prefixLength;

    while (index < length && name[index] >= L'0' && name[index] <= L'9') {
        ++index;
    }

    if (index == prefixLength || index + 1 >= length || name[index] != L'\\') {
        return false;
    }

    for (++index; index < length; ++index) {
        if (name[index] == L'\\') {
            return false;
        }
    }

    return true;
}

enum class WatchRoot { game, appData };

bool MapChange(const FILE_NOTIFY_INFORMATION& notification, WatchRoot root) {
    const auto len = notification.FileNameLength / sizeof(wchar_t);
    const auto* name = notification.FileName;

    for (const wchar_t* suffix : {L".sga", L".sgb", L".sgm", L".scar", L".tga", L".dds", L".png",
                                  L".rtx", L".module", L".ucs", L".zip"})
        if (EndsIn(name, len, suffix))
            return true;

    // The front end creates an empty profile folder after mod activation.
    // It isn't a resource folder and must not discard the prewarmed map list.
    if (root == WatchRoot::appData && notification.Action == FILE_ACTION_ADDED &&
        IsNewModProfile(name, len)) {
        return false;
    }

    // Directory add/delete/rename can expose or hide whole trees. In particular
    // this catches cache-invalidating mod and Scenarios directory moves.
    if (notification.Action != FILE_ACTION_MODIFIED) {
        size_t leaf = len;

        while (leaf && name[leaf - 1] != L'\\')
            --leaf;
        for (size_t i = leaf; i < len; ++i)
            if (name[i] == L'.')
                return false;
        return true;
    }

    return false;
}

// File notifications invalidate cached records. A failed watcher is not evidence
// that the map files stayed the same.
enum class Change { none, changed, failed };

Change Poll(Watch& w, WatchRoot root) {
    constexpr size_t header = offsetof(FILE_NOTIFY_INFORMATION, FileName);

    bool changed = false;

    for (unsigned batch = 0; batch < 16; ++batch) {
        if (!w.pending)
            return Change::failed;

        const DWORD wait = WaitForSingleObject(w.event, 0);

        if (wait == WAIT_TIMEOUT)
            return changed ? Change::changed : Change::none;

        if (wait != WAIT_OBJECT_0)
            return Change::failed;

        DWORD used = 0;
        const bool completed = !!GetOverlappedResult(w.directory, &w.operation, &used, FALSE);

        if (!completed && GetLastError() == ERROR_IO_INCOMPLETE)
            return Change::failed;

        w.pending = false;

        if (!completed || !used || used > sizeof(w.buffer))
            return Change::failed;

        size_t offset = 0;

        for (;;) {
            if (used - offset < header)
                return Change::failed;

            const auto* item = reinterpret_cast<const FILE_NOTIFY_INFORMATION*>(w.buffer + offset);
            const size_t span = item->NextEntryOffset ? item->NextEntryOffset : used - offset;

            if (span < header || span > used - offset || item->FileNameLength % sizeof(wchar_t) ||
                item->FileNameLength > span - header)
                return Change::failed;

            changed |= MapChange(*item, root);

            if (!item->NextEntryOffset)
                break;
            if (span % alignof(DWORD) || span == used - offset)
                return Change::failed;

            offset += span;
        }

        if (!ArmWatch(w))
            return Change::failed;
    }

    return Change::failed;
}

} // namespace

bool EnsureWatches() {
    constexpr wchar_t relative[] = L"\\Relic Entertainment\\Dawn of War";

    wchar_t game[MAX_PATH]{}, data[MAX_PATH]{};
    const DWORD g = GetModuleFileNameW(nullptr, game, MAX_PATH);
    const DWORD d = GetEnvironmentVariableW(L"APPDATA", data, MAX_PATH);

    if (!g || g >= MAX_PATH || !d || d + sizeof(relative) / sizeof(*relative) > MAX_PATH)
        return false;

    wchar_t* slash = std::wcsrchr(game, L'\\');

    if (!slash)
        return false;
    *slash = 0;
    std::memcpy(data + d, relative, sizeof(relative));

    return OpenWatch(gameWatch, game) && OpenWatch(dataWatch, data);
}

bool StopWatches() {
    const bool gameStopped = StopWatch(gameWatch);
    const bool dataStopped = StopWatch(dataWatch);
    return gameStopped && dataStopped;
}

bool PollChanges(bool& changed) {
    const Change a = Poll(gameWatch, WatchRoot::game);
    const Change b = Poll(dataWatch, WatchRoot::appData);
    changed = a == Change::changed || b == Change::changed;
    return a != Change::failed && b != Change::failed;
}

} // namespace kivren::catalogue
