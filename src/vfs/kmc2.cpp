// SPDX-License-Identifier: MPL-2.0

#include "volumeState.hpp"
#include "kmc2Format.hpp"
#include "winFileChecks.hpp"
#include "zlibBindings.hpp"

#ifdef K_VFS_WITH_KMC2
#include <algorithm>
#include <cstring>
#endif

namespace kivren::vfs {

using namespace std;
namespace fs = std::filesystem;

#ifdef K_VFS_WITH_KMC2
namespace kmc2 {

namespace {

template <class Function> Function loadCodec(const char* exportName) {
    const auto library = GetModuleHandleW(zlibBindings::moduleName);
    ensure(library);

    const auto address = GetProcAddress(library, exportName);
    ensure(address);

    return reinterpret_cast<Function>(address);
}

} // namespace
} // namespace kmc2

namespace {

using kmc2::blockSize;
}

void Volume::Impl::configureCache() {
    ensure(options.extension.front() == '.' && options.extension.size() > 1);

    compress = kmc2::loadCodec<Compress>(zlibBindings::compressAtLevel);
    expand = kmc2::loadCodec<Expand>(zlibBindings::expandWithSize);
    auto modLabel = options.root.parent_path().filename().wstring();
    constexpr size_t maxLabelLength = 64;

    if (modLabel.size() > maxLabelLength) {
        modLabel.resize(maxLabelLength);
    }

    if (!modLabel.empty() && modLabel.back() >= 0xd800 && modLabel.back() <= 0xdbff) {
        modLabel.pop_back();
    }

    auto id = root.wstring();

    if (!options.legacyRootKey) {
        id += L"|" + fs::path(options.subtree).wstring() + L"|" +
              fs::path(options.extension).wstring();
    }

    auto hash = kmc2::sha256Hex(id.data(), id.size() * 2);
    stem = modLabel + L"_" + wstring(hash.begin(), hash.begin() + 12);
    ensure(selectWritableCache(options.cacheDir) || selectLocalCache());
}

bool Volume::Impl::isPackedFile(const string& s) const {
    return !options.extension.empty() && s.size() > options.extension.size() &&
           s.compare(s.size() - options.extension.size(), options.extension.size(),
                     options.extension) == 0;
}

bool Volume::Impl::selectWritableCache(const fs::path& base) noexcept try {
    ensure(base.is_absolute());
    fs::create_directories(base);

    auto target = base / (stem + L".kmc");
    auto attr = GetFileAttributesW(target.c_str());

    if (attr != INVALID_FILE_ATTRIBUTES &&
        (attr &
         (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        return false;
    }

    Handle next;
    next.handle = CreateFileW((base / (stem + L".lock")).c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (next.handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    cache = target;

    if (writer.handle != INVALID_HANDLE_VALUE) {
        CloseHandle(writer.handle);
    }

    writer.handle = next.handle;
    next.handle = INVALID_HANDLE_VALUE;

    return true;
} catch (...) {
    return false;
}

bool Volume::Impl::selectLocalCache() noexcept {
    localOnly = true;
    return !options.fallbackDir.empty() && selectWritableCache(options.fallbackDir);
}

void Volume::Impl::commit(size_t start, size_t n) {
    ensure(n && start <= capacity && n <= capacity - start &&
           VirtualAlloc(data + start, n, MEM_COMMIT, PAGE_READWRITE));
}

void Volume::Impl::saveCache() noexcept {
    if (!writeCacheAtCurrentPath() && !localOnly && sourceUnchanged() && selectLocalCache()) {
        writeCacheAtCurrentPath();
    }
}

bool Volume::Impl::publishCachedBlocks(UInt64 begin) {
    Handle in;
    string hashes;
    bool cached = capacity && loadCacheIndex(in, hashes);
    ensure(checkVolume());

    const auto bytes = total;
    loadedBytes = bytes;
    workerStage = indexReady;
    notifyReaders();

    vector<char> buffer(blockSize);

    if (cached) {
        for (size_t off = 0; off < bytes; off += blockSize) {
            if (!checkVolume()) {
                return false;
            }

            size_t n = min(blockSize, bytes - off);
            commit(off, n);

            if (!readAndVerifyBlock(in, hashes, off, n, buffer)) {
                in.close();

                if (!cancel) {
                    DeleteFileW(cache.c_str());
                }

                invalid = true;
                notifyReaders();

                return false;
            }

            if (!off) {
                firstBlockTimeMs = GetTickCount64() - begin;
            }

            publishedBytes = off + n;
            notifyReaders();
        }
    }

    readTimeMs = GetTickCount64() - begin;
    workerStage = dataReady;
    notifyReaders();
    in.close();

    return true;
}

Status Volume::Impl::readPackedFile(const string& key, Blob& result) noexcept try {
    lock_guard<mutex> lock(cacheMutex);
    auto cached = cachedFiles.find(key);
    bool learned = cached == cachedFiles.end();
    CachedFile entry{};

    if (learned) {
        auto byteCount = fileMetadata.at(key).size;

        if (!byteCount) {
            return Status::ok;
        }

        entry = {total, byteCount};
        commit(total, byteCount);

        Handle source;
        source.handle = CreateFileW((root / key).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
        LARGE_INTEGER fileSize{};
        ensure(source.handle != INVALID_HANDLE_VALUE && GetFileSizeEx(source.handle, &fileSize) &&
               UInt64(fileSize.QuadPart) == byteCount);
        ensure(readExact(source.handle, data + total, byteCount, sourceReads) && checkVolume());

        cachedFiles.emplace(key, entry);
        order += key + "\n";
        total += byteCount;
        lastChange = GetTickCount64();
        dirty = true;
    } else {
        entry = cached->second;

        if (entry.offset + entry.size > publishedBytes && entry.offset < loadedBytes) {
            ++lateHits;

            if (!waitUntilReady(entry.offset + entry.size)) {
                return Status::unavailable;
            }
        }
    }

    unique_ptr<void, decltype(&free)> bytes(malloc(entry.size), free);
    ensure(bytes);
    memcpy(bytes.get(), data + entry.offset, entry.size);

    if (!checkVolume()) {
        return Status::unavailable;
    }

    result.data = move(bytes);
    result.size = entry.size;

    if (learned) {
        ++learnedFiles;
    } else {
        ++hits;
    }

    return Status::ok;
} catch (...) {
    invalid = true;
    notifyReaders();

    return Status::unavailable;
}
#endif

} // namespace kivren::vfs
