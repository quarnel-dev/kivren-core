// SPDX-License-Identifier: MPL-2.0

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <cstdlib>
#include <initializer_list>
#include "modules/preview/readAhead.hpp"

namespace kivren::preview {

namespace {

HANDLE wake, worker;
SRWLOCK jobLock = SRWLOCK_INIT;
Selection newest{};
bool stopRequested;
std::uint64_t finished{};
unsigned finishedFiles{};
wchar_t overlayRoot[1024], catalogue[1024];
// 32 MiB bounds a single read-ahead range; oversized or missing data gets
// no warmup and the stock loader can still load it normally.
constexpr unsigned kReadLimit = 32u * 1024u * 1024u;

bool IsLatest(std::uint64_t id) {
    AcquireSRWLockShared(&jobLock);
    const bool current = !stopRequested && id == newest.id;
    ReleaseSRWLockShared(&jobLock);

    return current;
}

bool WarmRange(const wchar_t* file, std::uint64_t offset, unsigned length, std::uint64_t id) {
    HANDLE h =
        CreateFileW(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    LARGE_INTEGER size{}, start{};
    start.QuadPart = static_cast<LONGLONG>(offset);
    bool ok = offset <= 0x7fffffffffffffffULL && GetFileSizeEx(h, &size) && size.QuadPart > 0 &&
              offset < static_cast<std::uint64_t>(size.QuadPart);
    if (ok && !length && size.QuadPart <= kReadLimit)
        length = static_cast<unsigned>(size.QuadPart);
    ok = ok && length && length <= kReadLimit &&
         length <= static_cast<std::uint64_t>(size.QuadPart) - offset &&
         SetFilePointerEx(h, start, nullptr, FILE_BEGIN);

    char bytes[65536];

    while (ok && length) {
        if (!IsLatest(id)) {
            ok = false;
            break;
        }

        const DWORD count = length > sizeof bytes ? sizeof bytes : length;
        DWORD got{};
        ok = ReadFile(h, bytes, count, &got, nullptr) && got == count;

        if (ok)
            length -= got;
    }

    CloseHandle(h);

    return ok;
}

// Touch the loose model/animation files first, otherwise use their archive ranges.
// This warms the OS file cache; it does not construct an actor or issue render calls.
unsigned WarmSelection(const Selection& p) {
    auto* index = _wfopen(catalogue, L"rb");

    unsigned hits = 0;

    for (const char* ext : {".whm", ".whe"}) {
        if (!IsLatest(p.id))
            break;
        char key[280]{};
        std::snprintf(key, sizeof key, "art\\ebps\\%s%s", p.asset, ext);
        wchar_t relative[280]{};
        wchar_t loose[1320]{};

        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, key, -1, relative, 280) > 0 &&
            std::swprintf(loose, 1320, L"%ls\\%ls", overlayRoot, relative) > 0 &&
            WarmRange(loose, 0, 0, p.id)) {
            ++hits;
            continue;
        }

        if (!index)
            continue;
        std::rewind(index);
        char row[4096]{};

        while (IsLatest(p.id) && std::fgets(row, sizeof row, index)) {
            char* name = std::strtok(row, "\t");

            if (!name || std::strcmp(key, name) != 0)
                continue;
            const char* file = std::strtok(nullptr, "\t");
            const char* offset = std::strtok(nullptr, "\t");
            const char* len = std::strtok(nullptr, "\r\n");
            wchar_t archive[1024]{};

            if (file && offset && len &&
                MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, file, -1, archive, 1024) > 0 &&
                WarmRange(archive, std::strtoull(offset, nullptr, 10),
                          std::strtoul(len, nullptr, 10), p.id))
                ++hits;
            break;
        }
    }

    if (index)
        std::fclose(index);
    return hits;
}

DWORD WINAPI WarmWorker(void*) {
    std::uint64_t previous{};

    while (WaitForSingleObject(wake, INFINITE) == WAIT_OBJECT_0) {
        AcquireSRWLockShared(&jobLock);
        const auto job = newest;
        const bool stop = stopRequested;
        ReleaseSRWLockShared(&jobLock);

        if (stop)
            break;

        if (!job.id || job.id == previous || !job.asset[0])
            continue;
        previous = job.id;
        const unsigned hits = WarmSelection(job);
        AcquireSRWLockExclusive(&jobLock);

        if (newest.id == job.id) {
            finished = job.id;
            finishedFiles = hits;
        }

        ReleaseSRWLockExclusive(&jobLock);
    }

    return 0;
}

} // namespace

bool EnsureWorker() {
    if (stopRequested)
        return false;

    if (worker)
        return true;

    wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);

    if (!wake)
        return false;

    worker = CreateThread(nullptr, 0, &WarmWorker, nullptr, 0, nullptr);

    if (!worker) {
        CloseHandle(wake);
        wake = nullptr;
        return false;
    }

    return true;
}

void Submit(const Selection& request) {
    AcquireSRWLockExclusive(&jobLock);
    newest = request;
    ReleaseSRWLockExclusive(&jobLock);

    SetEvent(wake);
}

void CancelReadAhead() {
    AcquireSRWLockExclusive(&jobLock);
    newest = {};
    ReleaseSRWLockExclusive(&jobLock);
}

bool StopReadAhead() {
    if (!worker)
        return true;

    AcquireSRWLockExclusive(&jobLock);
    stopRequested = true;
    newest = {};
    ReleaseSRWLockExclusive(&jobLock);

    // Cancel is best-effort; wait outside the lock and outside DllMain.
    // A worker still inside file I/O must keep the DLL mapped.
    SetEvent(wake);
    CancelSynchronousIo(worker);
    constexpr DWORD waitMs = 2000;

    if (WaitForSingleObject(worker, waitMs) != WAIT_OBJECT_0)
        return false;

    CloseHandle(worker);
    CloseHandle(wake);
    worker = nullptr;
    wake = nullptr;
    finished = 0;
    finishedFiles = 0;
    stopRequested = false;
    return true;
}

bool ReadAheadComplete(std::uint64_t id, unsigned& files) {
    AcquireSRWLockShared(&jobLock);
    const bool done = finished == id;
    files = done ? finishedFiles : 0;
    ReleaseSRWLockShared(&jobLock);

    return done;
}

bool ConfigureReadAhead(const wchar_t* overlay, const wchar_t* index) {
    const auto rootLen = std::wcslen(overlay);
    const auto indexLen = std::wcslen(index);

    if (!rootLen || rootLen >= 1024 || !indexLen || indexLen >= 1024) {
        return false;
    }

    std::wmemcpy(overlayRoot, overlay, rootLen + 1);
    std::wmemcpy(catalogue, index, indexLen + 1);

    return true;
}

} // namespace kivren::preview
