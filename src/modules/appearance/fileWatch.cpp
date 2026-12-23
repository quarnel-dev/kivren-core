// SPDX-License-Identifier: MPL-2.0

#include <windows.h>
#include <cwchar>
#include "modules/appearance/internal.hpp"

namespace kivren::appearance {

namespace {

HANDLE assetWatch[2] = {INVALID_HANDLE_VALUE, INVALID_HANDLE_VALUE};
}

bool watchingAssets;

void StopWatchingCustomFiles() {
    watchingAssets = false;

    for (auto& handle : assetWatch) {
        if (handle != INVALID_HANDLE_VALUE) {
            FindCloseChangeNotification(handle);
            handle = INVALID_HANDLE_VALUE;
        }
    }
}

bool WatchCustomFiles() {
    const wchar_t* dirs[] = {L"BADGES", L"BANNERS"};

    wchar_t base[768]{};

    const auto n = GetEnvironmentVariableW(L"APPDATA", base, 768);

    if (n == 0 || n >= 768)
        return false;

    for (unsigned i = 0; i < 2; ++i) {
        wchar_t path[1024]{};
        const auto written =
            std::swprintf(path, 1024, L"%ls\\Relic Entertainment\\Dawn of War\\%ls", base, dirs[i]);

        if (written > 0)
            assetWatch[i] = FindFirstChangeNotificationW(
                path, TRUE,
                FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                    FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE);

        if (assetWatch[i] == INVALID_HANDLE_VALUE) {
            StopWatchingCustomFiles();
            return false;
        }
    }

    return true;
}

bool AssetCheck() {
    if (!watchingAssets)
        return false;

    for (auto& watcher : assetWatch) {
        const auto status = WaitForSingleObject(watcher, 0);

        if (status == WAIT_TIMEOUT)
            continue;
        ForgetSeed();
        ClearLooks("custom badges or banners changed");

        if (status != WAIT_OBJECT_0 || !FindNextChangeNotification(watcher)) {
            watchingAssets = false;

            for (auto& handle : assetWatch) {
                if (handle != INVALID_HANDLE_VALUE)
                    FindCloseChangeNotification(handle);
                handle = INVALID_HANDLE_VALUE;
            }

            return false;
        }
    }

    return true;
}

} // namespace kivren::appearance
