// SPDX-License-Identifier: MPL-2.0

#include "volumeState.hpp"
#include "inventory.hpp"
#include "kmc2Format.hpp"
#include "winFileChecks.hpp"

#include <winioctl.h>
#include <array>
#include <map>
#include <unordered_set>

namespace kivren::vfs {

using namespace std;
namespace fs = std::filesystem;

namespace {

using Id = unsigned long long;

struct DirectoryHandle {
    HANDLE handle;

    explicit DirectoryHandle(const fs::path& path, DWORD access = FILE_READ_ATTRIBUTES) {
        handle = CreateFileW(
            path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
            OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        ensure(handle != INVALID_HANDLE_VALUE);
    }

    DirectoryHandle(const DirectoryHandle&) = delete;

    ~DirectoryHandle() {
        CloseHandle(handle);
    }

    Id fileId() const {
        BY_HANDLE_FILE_INFORMATION info{};
        ensure(GetFileInformationByHandle(handle, &info));
        ensure(!(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT));

        return Id(info.nFileIndexHigh) << 32 | info.nFileIndexLow;
    }
};
inline thread_local size_t directoryScans = 0, directoryQueries = 0, directoryBufferSize = 262144;
// Keep this layout stable: each record is hashed as part of the KMC2 inventory.
using InventoryRecord = array<long long, 5>;
enum InventoryField { fileIdentity, changeTime, lastWriteTime, fileSize, attributes };

struct DirectorySnapshot {

    unordered_set<Id> dirs;
    map<wstring, InventoryRecord> entries;
    vector<wstring> order;

    void collect(const fs::path& path, wstring prefix = L"",
                 const atomic<bool>* cancelled = nullptr) {
        if (cancelled && cancelled->load()) {
            throw runtime_error("cancelled");
        }

        DirectoryHandle directory(path, FILE_LIST_DIRECTORY | FILE_READ_ATTRIBUTES);
        ensure(dirs.insert(directory.fileId()).second);

        static thread_local vector<char> buffer;
        buffer.resize(directoryBufferSize);
        ++directoryScans;

        for (;;) {
            ++directoryQueries;

            if (!GetFileInformationByHandleEx(directory.handle, FileIdBothDirectoryInfo,
                                              buffer.data(), DWORD(buffer.size()))) {
                ensure(GetLastError() == ERROR_NO_MORE_FILES);
                break;
            }

            for (size_t offset = 0;;) {
                auto record = reinterpret_cast<FILE_ID_BOTH_DIR_INFO*>(buffer.data() + offset);
                wstring name(record->FileName, record->FileNameLength / 2);

                if (name != L"." && name != L"..") {
                    ensure(!(record->FileAttributes & FILE_ATTRIBUTE_REPARSE_POINT));
                    order.push_back(name);
                    auto path = prefix + name;
                    entries[path] = {record->FileId.QuadPart, record->ChangeTime.QuadPart,
                                     record->LastWriteTime.QuadPart, record->EndOfFile.QuadPart,
                                     record->FileAttributes};
                    // Only immediate children. The caller validates ancestors before descendants.
                }

                if (!record->NextEntryOffset) {
                    break;
                }

                offset += record->NextEntryOffset;
                ensure(offset < buffer.size());
            }
        }
    }
};

} // namespace

string normalizePath(string s) {
    for (auto& c : s) {
        if (c >= 'A' && c <= 'Z') {
            c += 'a' - 'A';
        } else if (c == '/') {
            c = '\\';
        }
    }

    return s;
}

bool Volume::Impl::normalizeScopedPath(const char* path, string& key) const {
    if (!path || !*path) {
        return false;
    }

    key = normalizePath(path);

    if (key.size() >= MAX_PATH || key.find_first_of(":?*") != string::npos) {
        return false;
    }

    for (unsigned char c : key) {
        if (c < 32 || c > 126) {
            return false;
        }
    }

    if (key.find("\\\\") != string::npos) {
        return false;
    }

    if (key.back() == '\\') {
        key.pop_back();
    }

    for (size_t i = 0; i < key.size();) {
        size_t end = key.find('\\', i);

        if (end == string::npos) {
            end = key.size();
        }

        if (end == i || key[end - 1] == '.' || key[end - 1] == ' ') {
            return false;
        }

        i = end + 1;
    }

    return key == options.subtree || key.rfind(options.subtree + "\\", 0) == 0;
}

void Volume::Impl::scan() {
    auto directory = root / options.subtree;
    WIN32_FILE_ATTRIBUTE_DATA rootAttributes{};
    ensure(GetFileAttributesExW(directory.c_str(), GetFileExInfoStandard, &rootAttributes));

    auto rootModified = rootAttributes.ftLastWriteTime;
    fileMetadata.emplace(
        options.subtree,
        FileMetadata{2,
                     ((UInt64(rootModified.dwHighDateTime) << 32) | rootModified.dwLowDateTime) /
                             10000000 -
                         11644473600ULL,
                     0});

    FILETIME clockTime{};
    GetSystemTimePreciseAsFileTime(&clockTime);
    const UInt64 now = (UInt64(clockTime.dwHighDateTime) << 32) | clockTime.dwLowDateTime;
    bool recent = false;

    vector<wstring> pendingDirectories{L""};
#ifdef K_VFS_WITH_KMC2
    string inventory;
    auto append = [&](const void* p, size_t n) { inventory.append((const char*)p, n); };
#endif

    for (size_t i = 0; i < pendingDirectories.size(); ++i) {
        ensure(sourceUnchanged() && !cancel);
        auto prefix = pendingDirectories[i];
        DirectorySnapshot snapshot;
        snapshot.collect(directory / prefix, prefix, &cancel);

        string key = options.subtree + "\\";

        for (auto c : prefix) {
            key += char(c);
        }

        key = normalizePath(key);
        auto& children = directoryListings[key];

        for (auto& child : snapshot.order) {
            string leaf;

            for (auto c : child) {
                ensure(c >= 32 && c < 127);
                leaf += char(c);
            }

            auto path = prefix + child;
            auto& record = snapshot.entries.at(path);
            auto fullKey = key + normalizePath(leaf);

            if (UInt64(record[changeTime]) + 10000000ULL > now &&
                UInt64(record[changeTime]) < now + 10000000ULL) {
                recent = true;
            }

            ensure(root.native().size() + fullKey.size() + 2 < MAX_PATH);
            auto kind = (record[attributes] & FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1;
            ensure(fileMetadata
                       .emplace(fullKey,
                                FileMetadata{
                                    kind, UInt64(record[lastWriteTime] / 10000000 - 11644473600LL),
                                    UInt64(record[fileSize])})
                       .second);

            if (kind == 2) {
                pendingDirectories.push_back(path + L"\\");
            }
            #ifdef K_VFS_WITH_KMC2
            else if (isPackedFile(fullKey)) {
                ensure(UInt64(record[fileSize]) <= maxPackSize - capacity);
                capacity += size_t(record[fileSize]);
            }
            #endif

            children.push_back(leaf);
            #ifdef K_VFS_WITH_KMC2
            DWORD len = DWORD(path.size());
            append(&len, 4);
            append(path.data(), len * 2);
            append(record.data(), sizeof record);
            #endif
        }
    }

    // Only watch for deferred notifications on newly modified trees.
    if (recent) {
        ensure(WaitForSingleObject(watch, 40) == WAIT_TIMEOUT);
    }

#ifdef K_VFS_WITH_KMC2
    ensure(sourceUnchanged() && !cancel);

    if (!capacity) {
        return;
    }

    fingerprint = kmc2::sha256Hex(inventory.data(), inventory.size());
    data = (char*)VirtualAlloc(nullptr, capacity, MEM_RESERVE, PAGE_READWRITE);
    ensure(data);
#else
    ensure(sourceUnchanged() && !cancel);
#endif
}

} // namespace kivren::vfs
