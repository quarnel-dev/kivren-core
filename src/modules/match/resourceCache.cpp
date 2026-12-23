// SPDX-License-Identifier: MPL-2.0

#include "resourceCache.hpp"
#include <zstd.h>

namespace kivren::match::detail {

namespace {

constexpr uint32_t maxEntries = 100000;
constexpr uint32_t maxKeyBytes = 512;
constexpr uint32_t maxPayloadBytes = 16u << 20;
constexpr uint32_t maxCompressedBytes = 17u << 20;
constexpr uint64_t maxSegmentBytes = 64ull << 20;
constexpr uint64_t freeDiskReserve = 128ull << 20;
constexpr int compressionLevel = 3;
constexpr std::size_t headerBytes = 2 * sizeof(uint32_t);
constexpr std::size_t entryBytes = 5 * sizeof(uint32_t) + sizeof(Digest);

bool isRegularFile(const fs::path& path) {
    auto attributes = GetFileAttributesW(path.c_str());

    return attributes != INVALID_FILE_ATTRIBUTES &&
           !(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
}

// Count nested legacy packs but never load or evict them. Do not follow junctions.
uint64_t nestedUsage(const fs::path& root) {
    uint64_t bytes = 0;

    for (fs::recursive_directory_iterator iterator(root), end; iterator != end; ++iterator) {
        auto flags = GetFileAttributesW(iterator->path().c_str());
        requireValid(flags != INVALID_FILE_ATTRIBUTES);

        if (flags & FILE_ATTRIBUTE_REPARSE_POINT) {
            iterator.disable_recursion_pending();
            continue;
        }

        if (iterator.depth() && !(flags & FILE_ATTRIBUTE_DIRECTORY)) {
            bytes += iterator->file_size();
        }
    }

    return bytes;
}

} // namespace

std::string resourceIdentity(ResourceSource& source, const std::string& profile,
                             const std::string& resourceKey) {
    if (!isSupportedResource(resourceKey)) {
        return {};
    }

    for (std::size_t index = 0; index < source.loose.size(); ++index) {
        vfs::Size stamp[4]{};
        auto status = source.loose[index]->stamp(resourceKey, stamp);

        if (status == vfs::Status::missing) {
            continue;
        }

        if (status != vfs::Status::ok) {
            return {};
        }

        std::string composite = profile + "|" + std::to_string(index) + "|" + resourceKey;

        for (auto field : stamp) {
            composite += "|" + std::to_string(field);
        }

        return composite;
    }

    auto found = source.archiveIndex.find(resourceKey);

    if (found == source.archiveIndex.end() || source.duplicates.count(resourceKey)) {
        return {};
    }

    auto& archive = *source.archives[found->second.archive];

    if (!archive.valid()) {
        return {};
    }

    return "@" + archive.location.u8string() + "|" +
           std::to_string(archive.modified.time_since_epoch().count()) + "|" +
           std::to_string(archive.length); // RAM only
}

Digest ResourceCache::digest(const std::string& key, const ByteBuffer& payload) {
    auto data = sha256(payload);
    auto text = key + std::string((char*)data.data(), data.size());

    return sha256(text.data(), text.size());
}

bool ResourceCache::owned(const fs::path& path) {
    auto name = path.filename().wstring();

    return name.size() == 40 && name.substr(0, 4) == L"K81-" && name.substr(36) == L".krc" &&
           name.find_first_not_of(L"0123456789abcdef", 4) == 36;
}

std::string ResourceCache::segmentName(const ByteBuffer& data) {
    auto hash = sha256(data);
    std::string name = "K81-";

    for (int index = 0; index < 16; index++) {
        char hex[3];
        sprintf_s(hex, "%02x", hash[index]);
        name += hex;
    }

    return name + ".krc";
}

bool ResourceCache::matchesSegmentName(const fs::path& path) {
    if (!isRegularFile(path) || !owned(path) || fs::file_size(path) > maxSegmentBytes) {
        return false;
    }

    ByteBuffer all(std::size_t(fs::file_size(path)));
    std::ifstream in(path, std::ios::binary);

    return in.read((char*)all.data(), all.size()) && segmentName(all) == path.filename().string();
}

bool ResourceCache::hasSegmentHeader(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    uint32_t signature = 0;
    uint32_t entryCount = 0;

    return input.read((char*)&signature, 4) && input.read((char*)&entryCount, 4) &&
           signature == magic && entryCount > 0 && entryCount <= maxEntries;
}

void ResourceCache::load(fs::path path) {
    std::ifstream in(path, std::ios::binary);
    auto size = fs::file_size(path);
    std::vector<std::pair<std::string, Item>> entries;
    auto read = [&](auto& field) { requireValid(in.read((char*)&field, sizeof field)); };
    uint32_t signature;
    uint32_t entryCount;
    read(signature);
    read(entryCount);
    requireValid(signature == magic && entryCount <= maxEntries && size <= limit);

    for (unsigned index = 0; index < entryCount; ++index) {
        uint32_t keyLength;
        read(keyLength);
        requireValid(keyLength && keyLength <= maxKeyBytes);
        std::string key(keyLength, ' ');
        requireValid(in.read(key.data(), keyLength));
        Item record{};
        uint32_t reserved;
        read(record.compressedSize);
        read(record.rawSize);
        read(reserved);
        read(reserved);
        read(record.checksum);
        record.offset = uint64_t(in.tellg());
        record.part = parts.size();
        requireValid(record.compressedSize && record.compressedSize <= maxCompressedBytes &&
                     record.rawSize && record.rawSize <= maxPayloadBytes &&
                     record.offset + record.compressedSize <= size);
        if (key.rfind(profile + "|", 0) == 0) {
            entries.emplace_back(std::move(key), record);
        }

        in.seekg(record.compressedSize, std::ios::cur);
    }

    requireValid(uint64_t(in.tellg()) == size);

    if (entries.empty()) {
        return;
    }

    parts.push_back({path, std::move(in)});

    for (auto& entry : entries) {
        catalog.emplace(std::move(entry));
    }
}

ResourceCache::ResourceCache(fs::path directory, uint64_t cap, std::string tag)
    : cacheDirectory(std::move(directory)), profile(std::move(tag)), limit(cap) {
    MEMORYSTATUSEX memory{sizeof(memory)};

    if (GlobalMemoryStatusEx(&memory)) {
        auto available = std::min(memory.ullAvailPhys, memory.ullAvailPageFile);

        if (available > 1024ull << 20) {
            ramLimit = std::min<uint64_t>(1024ull << 20, (available - (1024ull << 20)) / 2);
        }
    }

    if (!fs::is_directory(cacheDirectory) ||
        GetFileAttributesW(cacheDirectory.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) {
        return;
    }

    occupied = nestedUsage(cacheDirectory);

    for (auto& file : fs::directory_iterator(cacheDirectory)) {
        auto path = file.path();

        if (!isRegularFile(path)) {
            continue;
        }

        occupied += file.file_size();

        if (!owned(path) && !(profile == "UA8" && path.filename() == L"KivrenMatch8-UA.krc")) {
            continue;
        }

        try {
            load(path);
        } catch (...) {
            corrupt++;
        }
    }
}

ByteBuffer ResourceCache::get(const std::string& resourceKey) {
    auto stagedEntry = pending.find(resourceKey);

    if (stagedEntry != pending.end()) {
        return stagedEntry->second;
    }

    auto found = catalog.find(resourceKey);

    if (found == catalog.end()) {
        return {};
    }

    auto record = found->second;
    auto& part = parts.at(record.part);
    auto& in = part.in;
    in.clear();
    in.seekg(record.offset);
    ByteBuffer compressed(record.compressedSize);
    ByteBuffer decoded(record.rawSize);

    if (!in.read((char*)compressed.data(), record.compressedSize) ||
        ZSTD_decompress(decoded.data(), decoded.size(), compressed.data(), record.compressedSize) !=
            record.rawSize ||
        digest(resourceKey, decoded) != record.checksum) {
        corrupt++;
        catalog.erase(found);

        return {};
    }

    ++part.hits;
    ++hits;

    return decoded;
}

void ResourceCache::observe(const std::string& resourceKey, const ByteBuffer& payload) {
    if (resourceKey.empty() || resourceKey[0] == '@' || resourceKey.size() > maxKeyBytes ||
        payload.empty() || payload.size() > maxPayloadBytes || staged + payload.size() > ramLimit ||
        catalog.count(resourceKey) || pending.count(resourceKey)) {
        return;
    }

    MEMORYSTATUSEX memory{sizeof(memory)};

    if (!GlobalMemoryStatusEx(&memory) || memory.ullAvailPhys < (768ull << 20) + payload.size() ||
        memory.ullAvailPageFile < (512ull << 20) + payload.size()) {
        return;
    }

    pending.emplace(resourceKey, payload);
    order.push_back(resourceKey);
    staged += payload.size();
}

struct ResourceCache::EvictionQueue {
    std::vector<std::pair<fs::file_time_type, fs::path>> candidates;
    std::size_t next = 0;
};

void ResourceCache::collectCandidates(EvictionQueue& queue) {
    std::set<fs::path> recentlyUsed;

    for (auto& part : parts) {
        part.in.close();

        if (part.hits && owned(part.path) && isRegularFile(part.path)) {
            recentlyUsed.insert(part.path);
            fs::last_write_time(part.path, fs::file_time_type::clock::now());
        }
    }

    auto& victims = queue.candidates;
    occupied = nestedUsage(cacheDirectory);

    for (auto& file : fs::directory_iterator(cacheDirectory)) {
        auto path = file.path();

        if (!isRegularFile(path)) {
            continue;
        }

        occupied += file.file_size();

        if (owned(path) && !recentlyUsed.count(path) && hasSegmentHeader(path)) {
            victims.emplace_back(file.last_write_time(), path);
        }
    }

    std::sort(victims.begin(), victims.end());
}

bool ResourceCache::reserveSpace(EvictionQueue& queue, const fs::path& destination,
                                 uint64_t sizeRequired) {
    // Keep room for the original until the replacement has been flushed.
    auto& victims = queue.candidates;
    auto& victim = queue.next;

    if (sizeRequired > limit ||
        fs::space(cacheDirectory).available < sizeRequired + freeDiskReserve) {
        return false;
    }

    while (occupied > limit - sizeRequired && victim < victims.size()) {
        auto candidate = victims[victim++].second;

        if (candidate == destination || !matchesSegmentName(candidate)) {
            continue;
        }

        auto bytes = fs::file_size(candidate);

        if (DeleteFileW(candidate.c_str())) {
            occupied -= bytes;
            ++evicted;
        }
    }

    return occupied <= limit - sizeRequired;
}

bool ResourceCache::storeSegment(EvictionQueue& queue, const ByteBuffer& block) {
    auto path = cacheDirectory / segmentName(block);
    auto temporary = path;
    temporary += L".next";

    if (fs::exists(temporary)) {
        return false;
    }

    bool replace = fs::exists(path);

    if (replace) {
        // The destination name comes from the block digest. A damaged header must not
        // prevent repairing this exact segment. Never replace a directory or link.
        if (!isRegularFile(path) || !owned(path)) {
            return false;
        }

        if (matchesSegmentName(path)) {
            return true;
        }
    }

    auto oldSize = replace ? fs::file_size(path) : 0;

    if (!reserveSpace(queue, path, block.size())) {
        return false;
    }

    HANDLE output = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) {
        return false;
    }

    DWORD written = 0;
    bool ok = WriteFile(output, block.data(), DWORD(block.size()), &written, nullptr) &&
              written == block.size() && FlushFileBuffers(output);
    CloseHandle(output);

    if (!ok || !MoveFileExW(temporary.c_str(), path.c_str(),
                            MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0))) {
        DeleteFileW(temporary.c_str());

        return false;
    }

    occupied += block.size();
    occupied -= oldSize;

    return true;
}

bool ResourceCache::writePending(EvictionQueue& queue) {
    ByteBuffer block(headerBytes);
    uint32_t entryCount = 0;
    auto put = [&](const void* data, std::size_t bytes) {
        auto begin = static_cast<const BYTE*>(data);
        block.insert(block.end(), begin, begin + bytes);
    };

    auto flush = [&]() {
        if (!entryCount) {
            return true;
        }

        std::memcpy(block.data(), &magic, 4);
        std::memcpy(block.data() + 4, &entryCount, 4);

        if (!storeSegment(queue, block)) {
            return false;
        }

        block.resize(headerBytes);
        entryCount = 0;

        return true;
    };

    for (auto& resourceKey : order) {
        auto& payload = pending.at(resourceKey);
        auto checksum = digest(resourceKey, payload);
        ByteBuffer compressed(ZSTD_compressBound(payload.size()));
        auto size = ZSTD_compress(compressed.data(), compressed.size(), payload.data(),
                                  payload.size(), compressionLevel);
        if (ZSTD_isError(size)) {
            return false;
        }

        if (entryCount &&
            (block.size() + entryBytes + resourceKey.size() + size >
                 std::min<uint64_t>(maxSegmentBytes, limit / 4) ||
             entryCount >= maxEntries) &&
            !flush()) {
            return false;
        }

        uint32_t keyLength = uint32_t(resourceKey.size());
        const uint32_t meta[] = {uint32_t(size), uint32_t(payload.size()), 1, 1};
        put(&keyLength, 4);
        put(resourceKey.data(), keyLength);
        put(meta, sizeof meta);
        put(checksum.data(), 32);
        put(compressed.data(), size);
        entryCount++;
    }

    return flush();
}

bool ResourceCache::commit() {
    if (parts.empty() && pending.empty()) {
        return true;
    }

    fs::create_directories(cacheDirectory);

    if (GetFileAttributesW(cacheDirectory.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) {
        return false;
    }

    struct Lock {
        HANDLE handle;

        ~Lock() {
            if (handle != INVALID_HANDLE_VALUE) {
                CloseHandle(handle);
            }
        }
    } lock{CreateFileW((cacheDirectory / L"K81.lock").c_str(), GENERIC_WRITE, 0, nullptr,
                       OPEN_ALWAYS, FILE_FLAG_OPEN_REPARSE_POINT, nullptr)};
    if (lock.handle == INVALID_HANDLE_VALUE) {
        return false;
    }

    EvictionQueue queue;
    collectCandidates(queue);

    return writePending(queue);
}

} // namespace kivren::match::detail
