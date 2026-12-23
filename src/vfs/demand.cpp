// SPDX-License-Identifier: MPL-2.0

#define NOMINMAX
#include <windows.h>
#include "demand.hpp"
#include "inventory.hpp"
#include <cstring>
#include <unordered_map>
#include <map>
#include <algorithm>

namespace kivren::vfs {

using namespace std;
namespace fs = std::filesystem;

namespace {

struct File {
    HANDLE value;

    ~File() {
        if (value != INVALID_HANDLE_VALUE) {
            CloseHandle(value);
        }
    }
};

struct Item {
    DWORD flags;
    Size size, id, change, write;
};

struct NameOrder {
    bool operator()(const wstring& left, const wstring& right) const noexcept {
        return CompareStringOrdinal(left.data(), int(left.size()), right.data(), int(right.size()),
                                    TRUE) == CSTR_LESS_THAN;
    }
};

using Directory = map<wstring, Item, NameOrder>;

bool simple(const string& path) {
    if (path.empty() || path.size() >= MAX_PATH ||
        path.find_first_of("*?:\"<>|~") != string::npos) {
        return false;
    }

    for (unsigned char character : path) {
        if (character < 32 || character > 126) {
            return false;
        }
    }

    for (size_t segmentStart = 0;;) {
        size_t end = path.find('\\', segmentStart);

        if (end == string::npos) {
            end = path.size();
        }

        if (segmentStart == end || path[segmentStart] == ' ' || path[end - 1] == '.' ||
            path[end - 1] == ' ') {
            return false;
        }

        if (end == path.size()) {
            return true;
        }

        segmentStart = end + 1;
    }
}

} // namespace

struct DemandVolume::Impl {
    fs::path root;
    HANDLE watch;

    unordered_map<string, Directory> folders;
    size_t entries = 0;

    explicit Impl(const fs::path& path) : root(fs::canonical(path)) {
        watch = FindFirstChangeNotificationW(
            root.c_str(), TRUE,
            FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
                FILE_NOTIFY_CHANGE_ATTRIBUTES | FILE_NOTIFY_CHANGE_LAST_WRITE |
                FILE_NOTIFY_CHANGE_SIZE | FILE_NOTIFY_CHANGE_CREATION);
    }

    ~Impl() {
        if (watch != INVALID_HANDLE_VALUE) {
            FindCloseChangeNotification(watch);
        }
    }

    bool valid() const {
        return watch != INVALID_HANDLE_VALUE && WaitForSingleObject(watch, 0) == WAIT_TIMEOUT;
    }

    // Publish only complete, unambiguous listings. Never treat enumeration errors as misses.
    const Directory* directory(const string& path) {
        auto found = folders.find(path);

        if (found != folders.end()) {
            return &found->second;
        }

        if (folders.size() >= 4096 || entries >= 250000) {
            return nullptr;
        }

        File dir{CreateFileW((path.empty() ? root : root / path).c_str(), FILE_LIST_DIRECTORY,
                             FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                             OPEN_EXISTING,
                             FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
        if (dir.value == INVALID_HANDLE_VALUE) {
            return nullptr;
        }

        BY_HANDLE_FILE_INFORMATION attrs{};

        if (!GetFileInformationByHandle(dir.value, &attrs) ||
            (attrs.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
            return nullptr;
        }

        Directory table;
        vector<BYTE> storage(65536);

        while (GetFileInformationByHandleEx(dir.value, FileIdBothDirectoryInfo, storage.data(),
                                            DWORD(storage.size()))) {
            size_t offset = 0;

            for (;;) {
                if (offset + offsetof(FILE_ID_BOTH_DIR_INFO, FileName) > storage.size()) {
                    return nullptr;
                }

                auto& entry = *reinterpret_cast<FILE_ID_BOTH_DIR_INFO*>(storage.data() + offset);

                if (entry.FileNameLength % 2 ||
                    offset + offsetof(FILE_ID_BOTH_DIR_INFO, FileName) + entry.FileNameLength >
                        storage.size()) {
                    return nullptr;
                }

                wstring name(entry.FileName, entry.FileNameLength / 2);

                if (name != L"." && name != L"..") {
                    Item item{entry.FileAttributes, Size(entry.EndOfFile.QuadPart),
                              Size(entry.FileId.QuadPart), Size(entry.ChangeTime.QuadPart),
                              Size(entry.LastWriteTime.QuadPart)};
                    if (!table.emplace(name, item).second || table.size() + entries > 250000) {
                        return nullptr;
                    }
                }

                if (!entry.NextEntryOffset) {
                    break;
                }

                offset += entry.NextEntryOffset;
            }
        }

        if (GetLastError() != ERROR_NO_MORE_FILES || !valid()) {
            return nullptr;
        }

        entries += table.size();

        return &folders.emplace(path, move(table)).first->second;
    }

    Status lookup(const string& key, Size& size, bool folder = false, Item* meta = nullptr) {
        string parent;

        for (size_t segmentStart = 0;;) {
            auto table = directory(parent);

            if (!table) {
                return Status::unavailable;
            }

            auto separator = key.find('\\', segmentStart);
            auto leaf = key.substr(segmentStart, separator - segmentStart);
            auto found = table->find(wstring(leaf.begin(), leaf.end()));

            if (found == table->end()) {
                if (!valid()) {
                    return Status::unavailable;
                }

                return Status::missing;
            }

            const auto& item = found->second;

            if (item.flags & FILE_ATTRIBUTE_REPARSE_POINT) {
                return Status::unavailable;
            }

            if (separator == string::npos) {
                if (bool(item.flags & FILE_ATTRIBUTE_DIRECTORY) != folder) {
                    return Status::unavailable;
                }

                if (meta) {
                    *meta = item;
                }

                size = item.size;

                return Status::ok;
            }

            if (!(item.flags & FILE_ATTRIBUTE_DIRECTORY)) {
                return Status::unavailable;
            }

            parent = key.substr(0, separator);
            segmentStart = separator + 1;
        }
    }

    Status load(const string& key, Blob& out, Size maxBytes) {
        if (!valid()) {
            return Status::unavailable;
        }

        Size size = 0;
        const auto status = lookup(key, size);

        if (status != Status::ok) {
            return status;
        }

        if (!size || size > maxBytes || size > (64ull << 20) || !valid()) {
            return Status::unavailable;
        }

        const auto absolute = root / key;
        File file{CreateFileW(absolute.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING,
                              FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_SEQUENTIAL_SCAN, nullptr)};
        BY_HANDLE_FILE_INFORMATION info{};

        if (file.value == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(file.value, &info) ||
            info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT || info.nFileSizeHigh ||
            info.nFileSizeLow != size) {
            return Status::unavailable;
        }

        out.data.reset(malloc(size));

        if (!out.data) {
            return Status::unavailable;
        }

        DWORD bytesRead = 0;

        if (!ReadFile(file.value, out.data.get(), DWORD(size), &bytesRead, nullptr) ||
            bytesRead != size || !valid()) {
            return Status::unavailable;
        }

        out.size = size;

        return Status::ok;
    }
};

DemandVolume::DemandVolume(const fs::path& root) : impl(make_unique<Impl>(root)) {}
Status DemandVolume::stamp(const string& key, Size (&out)[4]) noexcept try {
    if (!valid() || !simple(key)) {
        return Status::unavailable;
    }

    Item meta{};
    Size size = 0;
    auto status = impl->lookup(key, size, false, &meta);
    out[0] = meta.id;
    out[1] = size;
    out[2] = meta.change;
    out[3] = meta.write;

    return valid() ? status : Status::unavailable;
} catch (...) {
    return Status::unavailable;
}

DemandVolume::~DemandVolume() = default;

bool DemandVolume::valid() const noexcept {
    return impl->valid();
}

Status DemandVolume::read(const char* relative, Blob& out, Size maxBytes) noexcept {
    out = {};

    try {
        if (!relative) {
            return Status::outside;
        }

        const auto key = normalizePath(relative);

        if (!simple(key)) {
            return Status::outside;
        }

        const auto status = impl->load(key, out, maxBytes);

        if (status != Status::unavailable) {
            return status;
        }
    } catch (...) {
        // Loss of an optional fast path must not stop the stock reader.
    }

    out = {};

    return Status::unavailable;
}

} // namespace kivren::vfs
