// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "source.hpp"

namespace kivren::match::detail {

struct ModelBlocks {
    static constexpr std::size_t MiB = 1ull << 20;

    struct Entry {
        SgaEntry entry;
        std::size_t group;
        bool used = false;
        ByteBuffer packed;
    };

    struct Group {
        std::size_t directory;
        bool texture;
        bool issued = false;
        std::vector<Entry*> members;
        uint64_t begin;
        uint64_t end;
    };

    std::vector<Group> groups;
    std::vector<unsigned> directoryRequests;
    std::unordered_map<std::string, Entry> files;
    uint64_t retainedBytes = 0;
    uint64_t peakBytes = 0;
    uint64_t bytes = 0;
    uint64_t totalReadMicros = 0;
    unsigned slowReads = 0;
    unsigned hits = 0;
    unsigned loads = 0;
    unsigned errors = 0;
    unsigned skips = 0;
    unsigned modelHits = 0;
    unsigned textureHits = 0;
    unsigned companionHits = 0;
    bool done = false;
    void finish() noexcept;
    void build(const ResourceSource& source, std::size_t modelLimit = 2 * MiB,
               std::size_t textureLimit = 512 * 1024, std::size_t textureGap = 16384) noexcept;
    ByteBuffer demand(const std::string& resourceKey, SgaEntry entry,
                      const std::function<ByteBuffer(uint64_t, std::size_t)>& fetch) noexcept;
};

} // namespace kivren::match::detail
