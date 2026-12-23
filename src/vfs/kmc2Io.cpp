// SPDX-License-Identifier: MPL-2.0

#include "volumeState.hpp"
#include "kmc2Format.hpp"
#include "winFileChecks.hpp"

#ifdef K_VFS_WITH_KMC2
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <sstream>

#pragma comment(lib, "bcrypt.lib")

namespace kivren::vfs {

using namespace std;

namespace kmc2 {

string sha256Hex(const void* data, size_t size) {
    unsigned char digest[32];
    ensure(size <= MAXDWORD);
    ensure(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (PUCHAR)data, ULONG(size), digest,
                      32) == 0);
    string hex;

    for (auto byte : digest) {
        hex += "0123456789abcdef"[byte >> 4];
        hex += "0123456789abcdef"[byte & 15];
    }

    return hex;
}

namespace {

DWORD storedBlockSize(const string& records, size_t blockIndex) {
    DWORD size;
    memcpy(&size, records.data() + blockIndex * blockRecordSize, 4);

    return size;
}

} // namespace

} // namespace kmc2

namespace {

using kmc2::blockSize;
}

bool Volume::Impl::readAndVerifyBlock(Handle& in, const string& records, size_t off, size_t n,
                                      vector<char>& buffer) {
    auto i = off / blockSize;
    size_t bytes = kmc2::storedBlockSize(records, i);

    if (bytes == n) {
        if (!readExact(in.handle, data + off, n, packReads)) {
            return false;
        }
    } else {
        if (!readExact(in.handle, buffer.data(), bytes, packReads)) {
            return false;
        }

        size_t used = bytes, out = n;

        if (expand(data + off, &out, buffer.data(), &used) != 0 || out != n || used != bytes) {
            return false;
        }
    }

    return kmc2::sha256Hex(data + off, n) ==
           records.substr(i * kmc2::blockRecordSize + 4, kmc2::digestSize);
}

// KMC2, inventory digest, index digest, byte length, newline-separated paths,
// empty line, stored lengths and SHA-256 per MiB, then independent zlib blocks.
bool Volume::Impl::loadCacheIndex(Handle& cacheFile, string& hashes) try {
    cacheFile.handle = CreateFileW(cache.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                   OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (cacheFile.handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    LARGE_INTEGER size{};
    ensure(GetFileSizeEx(cacheFile.handle, &size));
    auto length = size.QuadPart;
    ensure(length > kmc2::headerSize &&
           length <= maxPackSize + (kmc2::maxIndexSize + kmc2::headerSize));

    char header[kmc2::headerSize];
    DWORD indexSize;
    ensure(readExact(cacheFile.handle, header, sizeof header, packReads));
    memcpy(&indexSize, header + kmc2::indexSizeOffset, 4);
    ensure(!memcmp(header, "KMC2", 4) &&
           !memcmp(header + 4, fingerprint.data(), kmc2::digestSize) && indexSize &&
           indexSize <= kmc2::maxIndexSize);

    string index(indexSize, 0);
    ensure(readExact(cacheFile.handle, index.data(), indexSize, packReads) &&
           kmc2::sha256Hex(index.data(), indexSize) ==
               string(header + kmc2::indexDigestOffset, kmc2::digestSize));

    auto separator = index.find("\n\n");
    ensure(separator != string::npos);
    order = index.substr(0, separator + 1);
    hashes = index.substr(separator + 2);

    istringstream lines(order);
    string key;

    while (getline(lines, key)) {
        auto metadata = fileMetadata.at(key);
        ensure(metadata.kind == 1 && isPackedFile(key) && metadata.size &&
               metadata.size <= capacity - total);
        ensure(cachedFiles.emplace(key, CachedFile{total, metadata.size}).second);
        total += metadata.size;
    }

    ensure(total && hashes.size() == kmc2::blockRecordSize * ((total + blockSize - 1) / blockSize));
    UInt64 stored = 0;

    for (size_t offset = 0; offset < total; offset += blockSize) {
        auto count = kmc2::storedBlockSize(hashes, offset / blockSize);
        ensure(count && count <= min(blockSize, total - offset));
        stored += count;
    }

    ensure(UInt64(length) == kmc2::headerSize + indexSize + stored);

    return true;
} catch (...) {
    cachedFiles.clear();
    total = 0;
    order.clear();

    return false;
}

bool Volume::Impl::writeCacheAtCurrentPath() noexcept try {
    string prefix;
    size_t bytes;
    {
        lock_guard<mutex> l(cacheMutex);
        prefix = order;
        bytes = total;
    }

    auto temp = cache;
    temp +=
        L"." + to_wstring(GetCurrentProcessId()) + L"." + to_wstring(GetTickCount64()) + L".tmp";

    string index = prefix + "\n";
    const size_t records = index.size();
    index.resize(records + kmc2::blockRecordSize * ((bytes + blockSize - 1) / blockSize));
    ensure(bytes && index.size() <= kmc2::maxIndexSize);
    DWORD n = DWORD(index.size());
    vector<char> buffer(blockSize);

    Handle handle;
    handle.handle = CreateFileW(temp.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    ensure(handle.handle != INVALID_HANDLE_VALUE);

    try {
        // Keep an incomplete generation disposable if the process exits during compression.
        FILE_DISPOSITION_INFO dispose{TRUE};
        ensure(SetFileInformationByHandle(handle.handle, FileDispositionInfo, &dispose,
                                          sizeof dispose));

        auto write = [&](const void* p, DWORD bytes) {
            DWORD got;
            ensure(WriteFile(handle.handle, p, bytes, &got, nullptr) && got == bytes);
        };

        LARGE_INTEGER pos{};
        pos.QuadPart = kmc2::headerSize + n;
        ensure(SetFilePointerEx(handle.handle, pos, nullptr, FILE_BEGIN));

        for (size_t off = 0; off < bytes; off += blockSize) {
            if (!sourceUnchanged()) {
                throw runtime_error("changed");
            }

            size_t input = min(blockSize, bytes - off), out = input;
            auto rc = compress(buffer.data(), &out, data + off, input, 1);
            ensure(rc == 0 || rc == -5);

            bool compressed = rc == 0 && out < input;
            DWORD stored = DWORD(compressed ? out : input);
            auto record = index.data() + records + kmc2::blockRecordSize * (off / blockSize);
            memcpy(record, &stored, 4);
            memcpy(record + 4, kmc2::sha256Hex(data + off, input).data(), kmc2::digestSize);
            write(compressed ? buffer.data() : data + off, stored);
        }

        auto digest = kmc2::sha256Hex(index.data(), n);
        pos.QuadPart = 0;
        ensure(SetFilePointerEx(handle.handle, pos, nullptr, FILE_BEGIN));
        write("KMC2", 4);
        write(fingerprint.data(), kmc2::digestSize);
        write(digest.data(), kmc2::digestSize);
        write(&n, 4);
        write(index.data(), n);

        ensure(sourceUnchanged());
        dispose.DeleteFile = FALSE;
        ensure(SetFileInformationByHandle(handle.handle, FileDispositionInfo, &dispose,
                                          sizeof dispose));
        ensure(CloseHandle(handle.handle));
        handle.handle = INVALID_HANDLE_VALUE;

        ensure(sourceUnchanged() &&
               MoveFileExW(temp.c_str(), cache.c_str(), MOVEFILE_REPLACE_EXISTING));

        {
            lock_guard<mutex> l(cacheMutex);

            if (total == bytes) {
                dirty = false;
            }
        }
    } catch (...) {
        if (handle.handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle.handle);
            handle.handle = INVALID_HANDLE_VALUE;
        }

        DeleteFileW(temp.c_str());
        throw;
    }

    return true;
} catch (...) {
    return false;
}

} // namespace kivren::vfs
#endif
