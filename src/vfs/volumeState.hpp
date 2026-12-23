// SPDX-License-Identifier: MPL-2.0

#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "vfs.hpp"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace kivren::vfs {

using UInt64 = unsigned long long;
inline constexpr std::size_t maxPackSize = 1024ull << 20;

struct CachedFile {
    std::size_t offset;
    std::size_t size;
};

struct FileMetadata {
    int kind;
    UInt64 modified;
    UInt64 size;
};

enum WorkerStage : int {
    failed = -1,
    notStarted = 0,
    scanning = 1,
    indexReady = 3,
    dataReady = 4,
};

struct Handle {
    HANDLE handle = INVALID_HANDLE_VALUE;
    void close();
    ~Handle();
};

struct Volume::Impl {
    explicit Impl(Options config);
    ~Impl();

    bool normalizeScopedPath(const char* path, std::string& key) const;
    void scan();

    bool sourceUnchanged();
    bool checkVolume();
    void notifyReaders();
    void runWorker() noexcept;
    bool waitUntilReady(std::size_t limit = 0);
    static bool readExact(HANDLE file, void* data, std::size_t size, std::atomic<UInt64>& counter);

#ifdef K_VFS_WITH_KMC2
    void configureCache();
    bool isPackedFile(const std::string& path) const;
    bool selectWritableCache(const std::filesystem::path& base) noexcept;
    bool selectLocalCache() noexcept;
    void commit(std::size_t start, std::size_t size);
    bool loadCacheIndex(Handle& file, std::string& hashes);
    bool readAndVerifyBlock(Handle& file, const std::string& records, std::size_t offset,
                            std::size_t size, std::vector<char>& buffer);
    bool publishCachedBlocks(UInt64 startedAt);
    Status readPackedFile(const std::string& key, Blob& result) noexcept;
    void waitAndSaveLearnedFiles();
    void saveCache() noexcept;
    bool writeCacheAtCurrentPath() noexcept;
#endif

    Options options;
    std::filesystem::path root;

    // The scan builds these once, before the worker makes the index visible to readers.
    std::unordered_map<std::string, FileMetadata> fileMetadata;
    std::unordered_map<std::string, std::vector<std::string>> directoryListings;

    HANDLE watch = INVALID_HANDLE_VALUE;
    std::atomic<bool> cancel{false};
    std::atomic<bool> invalid{false};
    std::atomic<WorkerStage> workerStage{notStarted};
    std::thread worker;
    std::mutex readerMutex;
    std::condition_variable readerWake;
    std::condition_variable idle;
    std::mutex idleLock;

    std::size_t capacity = 0;
    char* data = nullptr;

#ifdef K_VFS_WITH_KMC2
    using Compress = int (*)(void*, std::size_t*, const void*, std::size_t, int);
    using Expand = int (*)(void*, std::size_t*, const void*, std::size_t*);
    Compress compress{};
    Expand expand{};
    std::filesystem::path cache;
    Handle writer;
    std::wstring stem;
    bool localOnly = false;
    std::string fingerprint;

    // Writers and on-demand readers share the ordered cache index under this lock.
    std::mutex cacheMutex;
    std::unordered_map<std::string, CachedFile> cachedFiles;
    std::string order;
    std::size_t total = 0;
    std::size_t loadedBytes = 0;
    std::atomic<bool> dirty{false};
    std::atomic<UInt64> lastChange{0};
#endif

    std::atomic<UInt64> sourceReads{}, packReads{};
    std::atomic<UInt64> hits{}, lateHits{}, learnedFiles{}, waitMs{}, publishedBytes{};
    std::atomic<UInt64> firstBlockTimeMs{}, scanTimeMs{}, readTimeMs{};
};

} // namespace kivren::vfs
