// SPDX-License-Identifier: MPL-2.0

#include "volumeState.hpp"

#include <cstdlib>

namespace kivren::vfs {

using namespace std;

void Handle::close() {
    if (handle != INVALID_HANDLE_VALUE) {
        CloseHandle(handle);
        handle = INVALID_HANDLE_VALUE;
    }
}

Handle::~Handle() {
    close();
}

bool Volume::Impl::readExact(HANDLE f, void* data, size_t n, atomic<UInt64>& counter) {
    DWORD got{};
    ++counter;

    return n <= MAXDWORD && ReadFile(f, data, DWORD(n), &got, nullptr) && got == n;
}

Volume::Volume(Options cfg) : p(make_unique<Impl>(move(cfg))) {
    p->worker = thread(&Impl::runWorker, p.get());
}

Volume::~Volume() = default;

Status Volume::stat(const char* path, Metadata& out) const noexcept try {
    out = {};
    string key;

    if (!p->normalizeScopedPath(path, key)) {
        return Status::outside;
    }

    if (!p->waitUntilReady()) {
        return Status::unavailable;
    }

    const auto& catalog = p->fileMetadata;
    auto it = catalog.find(key);

    if (it == catalog.end()) {
        return Status::missing;
    }

    auto m = it->second;
    out = {Kind(m.kind), m.modified, m.size};
    return Status::ok;
} catch (...) {
    return Status::unavailable;
}

Status Volume::list(const char* path, vector<string>& out) const noexcept try {
    out.clear();
    string key;

    if (!p->normalizeScopedPath(path, key)) {
        return Status::outside;
    }

    if (!p->waitUntilReady()) {
        return Status::unavailable;
    }

    const auto& dirs = p->directoryListings;
    auto it = dirs.find(key + "\\");

    if (it == dirs.end()) {
        return Status::missing;
    }

    out = it->second;
    return Status::ok;
} catch (...) {
    return Status::unavailable;
}

Status Volume::read(const char* path, Blob& out) const noexcept try {
    out = {};
    string key;

    if (!p->normalizeScopedPath(path, key)) {
        return Status::outside;
    }

    if (!p->waitUntilReady()) {
        return Status::unavailable;
    }

    const auto& catalog = p->fileMetadata;
    auto it = catalog.find(key);

    if (it == catalog.end() || it->second.kind != 1) {
        return Status::missing;
    }

    const auto n = it->second.size;

    if (n == 0) {
        return Status::ok;
    }

#ifdef K_VFS_WITH_KMC2
    if (p->isPackedFile(key)) {
        return p->readPackedFile(key, out);
    }
#endif

    if (n > maxPackSize) {
        return Status::unavailable;
    }

    Handle f;
    f.handle =
        CreateFileW((p->root / key).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                    FILE_FLAG_SEQUENTIAL_SCAN | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    LARGE_INTEGER size{};

    if (f.handle == INVALID_HANDLE_VALUE || !GetFileSizeEx(f.handle, &size) ||
        UInt64(size.QuadPart) != n) {
        return Status::unavailable;
    }

    Blob bytes;
    bytes.data.reset(malloc(n));
    bytes.size = n;

    if (!bytes.data || !Impl::readExact(f.handle, bytes.data.get(), n, p->sourceReads) ||
        !p->checkVolume()) {
        return Status::unavailable;
    }

    out = move(bytes);
    return Status::ok;
} catch (...) {
    return Status::unavailable;
}

Stats Volume::stats() const noexcept {
    return {p->invalid ? -1 : p->workerStage.load(),
            p->publishedBytes,
            p->hits,
            p->lateHits,
            p->firstBlockTimeMs,
            p->scanTimeMs,
            p->readTimeMs,
            p->learnedFiles,
            p->waitMs,
            p->sourceReads,
            p->packReads};
}

} // namespace kivren::vfs
