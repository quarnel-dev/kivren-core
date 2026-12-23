// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "source.hpp"

namespace kivren::match::detail {

constexpr uint64_t sharedCacheLimit = 4ull << 30;

struct ResourceCache {
    struct Item {
        std::size_t part;
        uint64_t offset;
        uint32_t compressedSize;
        uint32_t rawSize;
        Digest checksum;
    };

    struct Part {
        fs::path path;
        std::ifstream in;
        unsigned hits = 0;
    };

    fs::path cacheDirectory;
    std::string profile;
    uint64_t limit;
    uint64_t staged = 0;
    uint64_t ramLimit = 0;
    uint64_t occupied = 0;
    std::vector<Part> parts;
    std::unordered_map<std::string, Item> catalog;
    std::map<std::string, ByteBuffer> pending;
    std::vector<std::string> order;
    unsigned hits = 0;
    unsigned corrupt = 0;
    unsigned evicted = 0;
    static constexpr uint32_t magic = 0x3152384b;
    static Digest digest(const std::string& key, const ByteBuffer& payload);
    static bool owned(const fs::path& path);
    static std::string segmentName(const ByteBuffer& data);
    static bool matchesSegmentName(const fs::path& path);
    static bool hasSegmentHeader(const fs::path& path);
    void load(fs::path path);
    explicit ResourceCache(fs::path directory, uint64_t cap, std::string tag);
    ByteBuffer get(const std::string& resourceKey);
    void observe(const std::string& resourceKey, const ByteBuffer& payload);

    // Immutable segments. Reserve space before writing. Never replace V8 or unrelated files.
    bool commit();

  private:
    struct EvictionQueue;
    void collectCandidates(EvictionQueue& queue);
    bool reserveSpace(EvictionQueue& queue, const fs::path& destination, uint64_t size);
    bool storeSegment(EvictionQueue& queue, const ByteBuffer& block);
    bool writePending(EvictionQueue& queue);
};

// Archive identities are for RAM only. Loose keys include the file stamp.
std::string resourceIdentity(ResourceSource& source, const std::string& profile,
                             const std::string& resourceKey);

} // namespace kivren::match::detail
