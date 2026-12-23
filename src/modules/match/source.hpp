// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "vfs/demand.hpp"
#include "vfs/sgaArchive.hpp"
#include "links.hpp"
#include <array>
#include <chrono>
#include <map>
#include <set>
#include <atomic>
#include <thread>
#include <mutex>

namespace kivren::match::detail {

namespace fs = std::filesystem;
using vfs::ByteBuffer;
using vfs::requireValid;
using vfs::SgaArchive;
using vfs::SgaEntry;
using Digest = std::array<BYTE, 32>;
using SteadyClock = std::chrono::steady_clock;

// Group extra reads only after repeated high-latency requests.
inline constexpr unsigned slowReadThreshold = 3;
inline constexpr uint64_t slowReadMicros = 2000;

inline double elapsedMs(SteadyClock::time_point start) {
    return std::chrono::duration<double, std::milli>(SteadyClock::now() - start).count();
}

Digest sha256(const void* data, std::size_t size);

inline Digest sha256(const ByteBuffer& payload) {
    return sha256(payload.data(), payload.size());
}

inline bool isSupportedResource(const std::string& key) {
    if (key.size() > 245 || key.find("..") != std::string::npos ||
        key.find_first_of(":/") != std::string::npos || plan::key(key) != key) {
        return false;
    }

    if (key.rfind("art\\", 0) && key.rfind("sound\\", 0)) {
        return false;
    }

    if (key.find("\\scenarios\\") != key.npos || key.find("\\maps\\") != key.npos) {
        return false;
    }

    for (auto extension : {".lua", ".whm", ".whe", ".rsh", ".wtp", ".dds", ".tga", ".rtx", ".fda",
                           ".rat", ".events"}) {
        if (plan::suffix(key, extension)) {
            return true;
        }
    }

    return false;
}

struct ResourceSource {
    std::vector<std::unique_ptr<vfs::DemandVolume>> loose;
    std::vector<std::unique_ptr<SgaArchive>> archives;
    std::unordered_map<std::string, SgaEntry> archiveIndex;

    // Local conflicts are a subset of all duplicates. Only dependency overlaps
    // can be resolved by checking which source the engine selected.
    std::set<std::string> duplicates;
    std::set<std::string> localConflicts;
    static constexpr std::size_t probeCount = 3;
    using ArchiveProbes = std::array<std::string, probeCount>;
    std::vector<ArchiveProbes> exclusivePaths;
    unsigned diskHits = 0;
    unsigned archiveHits = 0;

    explicit ResourceSource(const std::vector<std::string>& mounts,
                            std::function<bool()> proceed = {});
    bool valid() const;
    bool hasLooseOverride(const std::string& key, std::size_t firstVolume = 0) const;
    ByteBuffer read(const std::string& key, std::size_t maxBytes = 64ull << 20);

  private:
    void collectArchiveProbes();
};

} // namespace kivren::match::detail
