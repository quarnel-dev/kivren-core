// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <windows.h>
#include <filesystem>
#include <string>

namespace kivren::activation {

struct MenuReadiness {
    HANDLE log = INVALID_HANDLE_VALUE;
    std::string logTail;

    void closeLog() noexcept {
        if (log != INVALID_HANDLE_VALUE) {
            CloseHandle(log);
            log = INVALID_HANDLE_VALUE;
        }
    }

    void followWarningLog() noexcept try {
        wchar_t app[32768];
        auto n = GetEnvironmentVariableW(L"APPDATA", app, 32768);

        if (!n || n >= 32768) {
            return;
        }

        auto path = std::filesystem::path(app) / L"Relic Entertainment/Dawn of War/warnings.log";
        log = CreateFileW(path.c_str(), GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

        LARGE_INTEGER zero{};

        if (log != INVALID_HANDLE_VALUE &&
            !SetFilePointerEx(log, zero, nullptr, FILE_END)) {
            closeLog();
        }
    } catch (...) {
        closeLog();
    }

    bool hasReachedMenu() noexcept try {
        if (log == INVALID_HANDLE_VALUE) {
            return false;
        }

        constexpr char marker[] = "GAME -- Using player profile";
        char buf[8192];

        for (int index = 0; index < 16; ++index) {
            DWORD got{};

            if (!ReadFile(log, buf, sizeof buf, &got, nullptr)) {
                closeLog();
                return false;
            }

            if (!got) {
                break;
            }

            logTail.append(buf, got);

            if (logTail.find(marker) != std::string::npos) {
                closeLog();
                return true;
            }

            if (logTail.size() > sizeof marker) {
                logTail.erase(0, logTail.size() - sizeof marker);
            }
        }

        return false;
    } catch (...) {
        closeLog();

        return false;
    }

    explicit MenuReadiness(bool cached) {
        if (cached) {
            followWarningLog();
        }
    }

    ~MenuReadiness() {
        closeLog();
    }

    MenuReadiness(const MenuReadiness&) = delete;
    MenuReadiness& operator=(const MenuReadiness&) = delete;

    static bool ready(void* p) noexcept {
        return static_cast<MenuReadiness*>(p)->hasReachedMenu();
    }
};

} // namespace kivren::activation
