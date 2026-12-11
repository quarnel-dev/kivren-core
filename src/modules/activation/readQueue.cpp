#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <cstddef>
#include <cwchar>
#include <cstdio>
#include "modules/activation/readQueue.hpp"
#include "core/logFiles.hpp"

namespace kivren::activation::queue {
namespace {

// Bound speculative work to one folder, two active reads and a short queue.
constexpr unsigned windowSize = 24;
constexpr unsigned workerCount = 2;
constexpr unsigned maxEntries = 4096;
constexpr ULONGLONG activationMs = 90000;
constexpr DWORD bufferSize = 64 * 1024;
constexpr ULONGLONG maxFileSize = 32ull * 1024 * 1024;
constexpr DWORD shutdownWaitMs = 2000;

struct Name { wchar_t value[MAX_PATH]; };
struct Path { wchar_t value[pathCapacity]; };

SRWLOCK lock = SRWLOCK_INIT;
CONDITION_VARIABLE work = CONDITION_VARIABLE_INIT;
HANDLE workers[workerCount]{};
Path queue[windowSize]{};
Name entries[maxEntries]{};
DataRoots dataRoots{};
wchar_t folder[pathCapacity]{};
unsigned entryCount{}, highWater{}, head{}, count{};
unsigned reads{}, failures{}, discarded{}, demands{}, folders{};
ULONGLONG bytes{}, deadline{};
bool stopping{true};
bool started{};

bool IsRgd(const wchar_t* name) {
    const auto length = std::wcslen(name);
    return length > 4 && _wcsicmp(name + length - 4, L".rgd") == 0;
}

bool Less(const wchar_t* left, const wchar_t* right) {
    return CompareStringOrdinal(left, -1, right, -1, TRUE) == CSTR_LESS_THAN;
}

bool Running() {
    return !stopping && GetTickCount64() < deadline;
}

DWORD WINAPI Worker(void*) {
    BYTE buffer[bufferSize];
    for (;;) {
        Path path{};
        AcquireSRWLockExclusive(&lock);
        while (Running() && !count) {
            SleepConditionVariableSRW(&work, &lock, 1000, 0);
        }
        if (!Running()) {
            ReleaseSRWLockExclusive(&lock);
            return 0;
        }
        path = queue[head];
        head = (head + 1) % windowSize;
        --count;
        ReleaseSRWLockExclusive(&lock);

        // Reading into a small scratch buffer warms Windows' file cache. The
        // engine always opens the original file and never receives our bytes.
        const auto file = CreateFileW(path.value, GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        ULONGLONG readBytes = 0;
        bool ok = false;
        if (file != INVALID_HANDLE_VALUE) {
            LARGE_INTEGER size{};
            BY_HANDLE_FILE_INFORMATION info{};
            if (GetFileInformationByHandle(file, &info) &&
                !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
                GetFileSizeEx(file, &size) && size.QuadPart >= 0 &&
                static_cast<ULONGLONG>(size.QuadPart) <= maxFileSize) {
                const auto expected = static_cast<ULONGLONG>(size.QuadPart);
                while (readBytes < expected) {
                    AcquireSRWLockShared(&lock);
                    const bool running = Running();
                    ReleaseSRWLockShared(&lock);
                    if (!running) {
                        break;
                    }
                    const auto tail = expected - readBytes;
                    const auto request = static_cast<DWORD>(std::min<ULONGLONG>(bufferSize, tail));
                    DWORD got{};
                    if (!ReadFile(file, buffer, request, &got, nullptr) || !got) {
                        break;
                    }
                    readBytes += got;
                }
                ok = readBytes == expected;
            }
            CloseHandle(file);
        }
        AcquireSRWLockExclusive(&lock);
        if (ok) ++reads; else ++failures;
        bytes += readBytes;
        ReleaseSRWLockExclusive(&lock);
    }
}

bool IsPlainFolder(wchar_t* path, unsigned rootLength) {
    // When the demand is directly under Attrib, its parent is the checked root.
    if (std::wcslen(path) < rootLength) {
        return true;
    }

    for (auto* part = path + rootLength;;) {
        auto* separator = std::wcschr(part, L'\\');
        if (separator) {
            *separator = L'\0';
        }

        const DWORD flags = GetFileAttributesW(path);
        if (separator) {
            *separator = L'\\';
        }

        if (flags == INVALID_FILE_ATTRIBUTES || !(flags & FILE_ATTRIBUTE_DIRECTORY) ||
            (flags & FILE_ATTRIBUTE_REPARSE_POINT)) {
            return false;
        }

        if (!separator) {
            return true;
        }

        part = separator + 1;
    }
}

void LoadFolder() {
    entryCount = highWater = 0;
    wchar_t search[pathCapacity]{};
    if (std::swprintf(search, pathCapacity, L"%ls\\*", folder) < 0) {
        return;
    }

    WIN32_FIND_DATAW data{};
    const auto find = FindFirstFileExW(search, FindExInfoBasic, &data,
        FindExSearchNameMatch, nullptr, 0);
    if (find == INVALID_HANDLE_VALUE) {
        return;
    }

    do {
        if (data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT) ||
            !IsRgd(data.cFileName)) continue;
        if (entryCount == maxEntries) {
            // An incomplete listing can predict the wrong window. Skip it.
            entryCount = 0;
            break;
        }
        std::wcscpy(entries[entryCount++].value, data.cFileName);
    } while (FindNextFileW(find, &data));
    const auto error = GetLastError();
    FindClose(find);
    if (error != ERROR_NO_MORE_FILES) {
        entryCount = 0;
    }
    std::sort(entries, entries + entryCount,
        [](const Name& a, const Name& b) { return Less(a.value, b.value); });
}

} // namespace

bool Start(const DataRoots& roots) {
    if (!roots.count || roots.count > maxDataRoots || started || workers[0] || workers[1]) {
        return false;
    }

    dataRoots = roots;
    folder[0] = L'\0';
    reads = failures = discarded = demands = folders = head = count = 0;
    bytes = 0;
    deadline = GetTickCount64() + activationMs;
    stopping = false;
    for (auto& worker : workers) {
        worker = CreateThread(nullptr, 0, &Worker, nullptr, 0, nullptr);
        if (!worker) {
            Stop();
            return false;
        }
    }
    started = true;
    return true;
}

bool IsActive() {
    return started && GetTickCount64() < deadline;
}

void Observe(const wchar_t* resolvedPath) {
    if (!resolvedPath || GetTickCount64() >= deadline) {
        return;
    }
    wchar_t full[pathCapacity]{};
    wchar_t* basename{};
    const auto length = GetFullPathNameW(resolvedPath, pathCapacity, full, &basename);
    if (!length || length >= pathCapacity || !basename || basename == full || !IsRgd(basename)) {
        return;
    }

    unsigned rootLength = 0;
    for (unsigned i = 0; i < dataRoots.count; ++i) {
        const auto* root = dataRoots.paths[i];
        const auto size = static_cast<unsigned>(std::wcslen(root));
        if (length > size && CompareStringOrdinal(full, static_cast<int>(size), root,
                static_cast<int>(size), TRUE) == CSTR_EQUAL) {
            rootLength = size;
            break;
        }
    }

    if (!rootLength) {
        return;
    }

    ++demands;
    basename[-1] = L'\0';
    if (_wcsicmp(folder, full) != 0) {
        AcquireSRWLockExclusive(&lock);
        discarded += count;
        head = count = 0;
        ReleaseSRWLockExclusive(&lock);

        std::wcscpy(folder, full);
        ++folders;
        entryCount = highWater = 0;
        // The configured roots were checked at activation; additionally skip
        // directory junctions inside a data root when entering a new folder.
        if (IsPlainFolder(folder, rootLength)) {
            LoadFolder();
        }
    }

    const auto first = static_cast<unsigned>(std::upper_bound(entries, entries + entryCount,
        basename, [](const wchar_t* key, const Name& value) {
            return Less(key, value.value);
        }) - entries);
    const auto limit = std::min(entryCount, first + windowSize);

    AcquireSRWLockExclusive(&lock);
    // Drop queued reads for entries the engine has already reached. Active
    // reads are left alone; the engine does not wait on our worker handles.
    while (count && !Less(basename, std::wcsrchr(queue[head].value, L'\\') + 1)) {
        head = (head + 1) % windowSize;
        --count;
        ++discarded;
    }
    highWater = std::max(highWater, first);
    while (Running() && highWater < limit && count < windowSize) {
        auto& next = queue[(head + count) % windowSize];
        if (std::swprintf(next.value, pathCapacity, L"%ls\\%ls", folder,
                entries[highWater++].value) > 0) ++count;
    }
    WakeAllConditionVariable(&work);
    ReleaseSRWLockExclusive(&lock);
}

bool Stop() {
    if (!started && !workers[0] && !workers[1]) {
        return true;
    }

    started = false;
    AcquireSRWLockExclusive(&lock);
    stopping = true;
    discarded += count;
    count = 0;
    WakeAllConditionVariable(&work);
    ReleaseSRWLockExclusive(&lock);
    for (const auto worker : workers) {
        if (worker) {
            CancelSynchronousIo(worker);
        }
    }

    const auto stopAt = GetTickCount64() + shutdownWaitMs;
    for (auto& worker : workers) {
        if (!worker) {
            continue;
        }

        const auto now = GetTickCount64();
        const auto wait = now < stopAt ? static_cast<DWORD>(stopAt - now) : 0;
        // The runtime retains the DLL if a worker hasn't returned.
        if (WaitForSingleObject(worker, wait) != WAIT_OBJECT_0) {
            return false;
        }

        CloseHandle(worker);
        worker = nullptr;
    }
    if (!demands && !reads && !failures) {
        return true;
    }
    const auto file = kivren::core::OpenDiagnosticLog(L"RgdLiveAhead.log");
    if (file != INVALID_HANDLE_VALUE) {
        char line[256]{};
        const auto length = std::snprintf(line, sizeof line,
            "live.summary demands=%u folders=%u read=%u skipped=%u dropped=%u bytes=%llu\r\n",
            demands, folders, reads, failures, discarded, static_cast<unsigned long long>(bytes));
        if (length > 0 && length < static_cast<int>(sizeof line)) {
            DWORD written{};
            WriteFile(file, line, static_cast<DWORD>(length), &written, nullptr);
        }
        CloseHandle(file);
    }
    demands = reads = failures = 0;
    return true;
}

} // namespace kivren::activation::queue
