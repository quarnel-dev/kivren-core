// SPDX-License-Identifier: MPL-2.0

#include "volumeState.hpp"
#include "inventory.hpp"
#include "winFileChecks.hpp"

#include <algorithm>
#include <chrono>

namespace kivren::vfs {

using namespace std;
namespace fs = std::filesystem;

Volume::Impl::Impl(Options config) : options(std::move(config)), root(fs::canonical(options.root)) {
    options.subtree = normalizePath(options.subtree);

    options.extension = normalizePath(options.extension);
    string key;

    ensure(options.subtree.find_first_of("\\/") == string::npos &&
           normalizeScopedPath(options.subtree.c_str(), key));

#ifdef K_VFS_WITH_KMC2
    if (!options.extension.empty()) {
        configureCache();
    }
#else
    ensure(options.extension.empty());
#endif

    watch = FindFirstChangeNotificationW(
        (root / options.subtree).c_str(), TRUE,
        FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
            FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_ATTRIBUTES | FILE_NOTIFY_CHANGE_CREATION);
    ensure(watch != INVALID_HANDLE_VALUE);
}

bool Volume::Impl::sourceUnchanged() {
    return !invalid && WaitForSingleObject(watch, 0) == WAIT_TIMEOUT;
}

bool Volume::Impl::checkVolume() {
    if (cancel || invalid) {
        return false;
    }

    if (!sourceUnchanged()) {
        invalid = true;
        notifyReaders();

        return false;
    }

    return true;
}

Volume::Impl::~Impl() {
    {
        lock_guard<mutex> l(idleLock);
        cancel = true;
    }

    idle.notify_all();

    if (worker.joinable()) {
        if (workerStage != dataReady) {
            CancelSynchronousIo(worker.native_handle());
        }

        worker.join();
    }

#ifdef K_VFS_WITH_KMC2
    if (dirty && workerStage == dataReady && sourceUnchanged()) {
        saveCache();
    }
#endif

    FindCloseChangeNotification(watch);

    if (data) {
        VirtualFree(data, 0, MEM_RELEASE);
    }
}

void Volume::Impl::notifyReaders() {
    lock_guard<mutex> l(readerMutex);
    readerWake.notify_all();
}

void Volume::Impl::runWorker() noexcept try {
    auto begin = GetTickCount64();
    workerStage = scanning;

    // Only retry before publishing. A live volume is never reindexed under readers.
    for (int attempt = 0;; ++attempt) {
        try {
            scan();
            break;
        } catch (...) {
            if (cancel || attempt >= 2 || WaitForSingleObject(watch, 0) != WAIT_OBJECT_0) {
                throw;
            }

            ensure(FindNextChangeNotification(watch));
            fileMetadata.clear();
            directoryListings.clear();
            capacity = 0;
            invalid = false;
        }
    }

    scanTimeMs = GetTickCount64() - begin;
#ifdef K_VFS_WITH_KMC2
    if (publishCachedBlocks(begin)) {
        waitAndSaveLearnedFiles();
    }
#else
    ensure(checkVolume());
    readTimeMs = scanTimeMs.load();
    workerStage = dataReady;
    notifyReaders();

    unique_lock<mutex> lock(idleLock);
    idle.wait(lock, [&] { return cancel.load(); });
#endif
} catch (...) {
    workerStage = failed;
    invalid = true;
    notifyReaders();
}

bool Volume::Impl::waitUntilReady(size_t limit) {
    if (cancel || invalid) {
        return false;
    }

    auto done = [&] {
        return invalid || cancel || (workerStage >= indexReady && publishedBytes >= limit);
    };

    if (!done()) {
        auto start = GetTickCount64();
        unique_lock<mutex> lock(readerMutex);

        if (!readerWake.wait_for(lock, chrono::seconds(60), done)) {
            invalid = true;
            readerWake.notify_all();
        }

        waitMs += GetTickCount64() - start;
    }

    return checkVolume();
}

#ifdef K_VFS_WITH_KMC2
void Volume::Impl::waitAndSaveLearnedFiles() {
    // Wait for permission to save, then give recent cache additions time to settle.
    UInt64 allowedAt = 0;
    unique_lock<mutex> lock(idleLock);

    if (!capacity) {
        idle.wait(lock, [&] { return cancel.load(); });
        return;
    }

    while (!cancel && sourceUnchanged()) {
        if (!allowedAt && dirty && (!options.allowSave || options.allowSave(options.context))) {
            allowedAt = GetTickCount64();
        }

        if (allowedAt && GetTickCount64() - max<UInt64>(allowedAt, lastChange.load()) >= 1500) {
            lock.unlock();
            saveCache();
            lock.lock();
            idle.wait(lock, [&] { return cancel.load(); });

            return;
        }

        idle.wait_for(lock, chrono::seconds(1));
    }
}
#endif

} // namespace kivren::vfs
