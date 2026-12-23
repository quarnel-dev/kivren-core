// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "source.hpp"

namespace kivren::match::detail {

struct IconBlocks {
    struct Span {
        uint64_t begin;
        uint64_t end;
        ByteBuffer packed;
        unsigned touched = 0;
    };

    std::vector<Span> spans;
    std::unordered_map<std::string, std::size_t> index;
    uint64_t retainedBytes = 0, budgetBytes = 384ull << 20, readMicros = 0;
    unsigned slowReads = 0;
    unsigned individualReads = 0;
    static constexpr uint64_t MiB = 1ull << 20;
    uint64_t peakBytes = 0;
    uint64_t minimumPhysical = 0;
    uint64_t minimumCommit = 0;
    uint64_t initialPhysical = 0;
    uint64_t initialCommit = 0;
    unsigned samples = 0, memoryQueryFailures = 0, physicalMemorySkips = 0, commitLimitSkips = 0,
             capacitySkips = 0, singleEntrySkips = 0, indexMisses = 0, evicted = 0,
             expiredSpans = 0, requestNumber = 0;
    using Query = BOOL(WINAPI*)(LPMEMORYSTATUSEX);
    Query query = GlobalMemoryStatusEx;
    void trim(uint64_t target);

    // Estimate free memory without our retained blocks. Keep a physical and
    // commit reserve and leave a quarter of remaining headroom unclaimed.
    bool budget(uint64_t size, uint64_t rawSize);
    uint64_t totalMicros = 0;

    // Gate extra reads on observed latency, excluding decode time.
    ByteBuffer demand(const std::string& resourceKey, SgaEntry entry,
                      const std::function<ByteBuffer(uint64_t, std::size_t)>& fetch);
    unsigned hits = 0;
    unsigned loads = 0;
    unsigned skips = 0;
    unsigned errors = 0;
    static bool icon(const std::string& resourceKey);
    void build(const ResourceSource& source, std::size_t cap = 4ull << 20) noexcept;

    // Only on demand. No work on the menu, no requests for future races.
    ByteBuffer get(const std::string& resourceKey, SgaEntry entry,
                   const std::function<ByteBuffer(uint64_t, std::size_t)>& fetch) noexcept;
};

} // namespace kivren::match::detail
