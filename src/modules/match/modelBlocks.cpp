// SPDX-License-Identifier: MPL-2.0

#include "modelBlocks.hpp"

namespace kivren::match::detail {

namespace {

constexpr uint64_t modelGap = 64ull << 10;
constexpr uint64_t companionGap = 512;
constexpr unsigned texturesBeforeGrouping = 15;
constexpr unsigned modelsBeforeGrouping = 2;
constexpr uint64_t maxRetained = 160ull << 20;
constexpr uint64_t memoryReserve = 512ull << 20;

} // namespace

void ModelBlocks::finish() noexcept {
    done = true;
    files.clear();
    groups.clear();
    retainedBytes = 0;
}

void ModelBlocks::build(const ResourceSource& source, std::size_t modelLimit,
                        std::size_t textureLimit, std::size_t textureGap) noexcept try {
    std::vector<std::pair<SgaEntry, const std::string*>> list;

    for (auto& [resourceKey, entry] : source.archiveIndex) {
        if (!source.duplicates.count(resourceKey) && entry.rawSize && entry.storedSize &&
            (plan::suffix(resourceKey, ".whm") || plan::suffix(resourceKey, ".rsh"))) {
            list.push_back({entry, &resourceKey});
        }
    }

    std::sort(list.begin(), list.end(), [](auto& related, auto& right) {
        return std::tie(related.first.archive, related.first.at) <
               std::tie(right.first.archive, right.first.at);
    });
    std::map<std::pair<std::size_t, std::string>, std::size_t> directories;

    for (auto& [entry, key] : list) {
        auto& resourceKey = *key;
        bool texture = plan::suffix(resourceKey, ".rsh");
        std::size_t blockLimit = texture ? textureLimit : modelLimit;

        if (entry.storedSize + 4ull > blockLimit) {
            continue;
        }

        auto directory =
            directories
                .emplace(
                    std::make_pair(entry.archive, resourceKey.substr(0, resourceKey.rfind('\\')) +
                                                      (texture ? "|r" : "|m")),
                    directories.size())
                .first->second;
        auto start = entry.at - 4, end = entry.at + entry.storedSize;
        std::vector<std::pair<std::string, SgaEntry>> extras;

        if (!texture) {
            for (auto extension : {".whe", ".lua"}) {
                auto name = resourceKey.substr(0, resourceKey.size() - 4) + extension;
                auto found = source.archiveIndex.find(name);

                if (found == source.archiveIndex.end() || source.duplicates.count(name)) {
                    continue;
                }

                auto related = found->second;

                if (related.archive != entry.archive || !related.storedSize || !related.rawSize ||
                    related.at + related.storedSize > start ||
                    start - related.at - related.storedSize > companionGap ||
                    end - (related.at - 4) > blockLimit) {
                    continue;
                }

                start = related.at - 4;
                extras.push_back({name, related});
            }
        }

        if (groups.empty() || groups.back().directory != directory || start < groups.back().end ||
            start - groups.back().end > (texture ? textureGap : modelGap) ||
            end - groups.back().begin > blockLimit) {
            groups.push_back({directory, texture, false, {}, start, end});
        }

        auto& group = groups.back();
        group.end = end;
        auto add = [&](const std::string& name, SgaEntry related) {
            auto neighbor = files.emplace(name, Entry{related, groups.size() - 1});

            if (neighbor.second) {
                group.members.push_back(&neighbor.first->second);
            }
        };

        for (auto& member : extras) {
            add(member.first, member.second);
        }

        add(resourceKey, entry);
    }

    directoryRequests.resize(directories.size());
} catch (...) {
    ++errors;
    finish();
}

ByteBuffer
ModelBlocks::demand(const std::string& resourceKey, SgaEntry entry,
                    const std::function<ByteBuffer(uint64_t, std::size_t)>& fetch) noexcept try {
    if (done) {
        return {};
    }

    auto found = files.find(resourceKey);

    if (found == files.end()) {
        return {};
    }

    auto& member = found->second;
    auto& group = groups[member.group];
    bool primary = group.texture || plan::suffix(resourceKey, ".whm");
    requireValid(entry.rawSize && entry.rawSize <= 64u << 20 && entry.storedSize &&
                 entry.storedSize <= 65u << 20);
    if (primary && !member.used) {
        ++directoryRequests[group.directory];
    }

    member.used = true;

    if (!member.packed.empty()) {
        ++hits;

        if (group.texture) {
            ++textureHits;
        } else if (primary) {
            ++modelHits;
        } else {
            ++companionHits;
        }

        if (!primary) {
            return SgaArchive::decode(entry, member.packed.data());
        }

        ByteBuffer packed;
        packed.swap(member.packed);
        retainedBytes -= packed.size();

        return SgaArchive::decode(entry, packed.data());
    }

    if (!primary) {
        return {};
    }

    uint64_t beginOffset = entry.at - 4, endOffset = entry.at + entry.storedSize;

    if (!group.issued && slowReads >= slowReadThreshold) {
        bool includeNeighbors = directoryRequests[group.directory] >=
                                (group.texture ? texturesBeforeGrouping : modelsBeforeGrouping);
        for (auto neighbor : group.members) {
            if (!neighbor->used &&
                (includeNeighbors || (!group.texture && neighbor->entry.at < entry.at &&
                                      entry.at - neighbor->entry.at <= modelGap))) {
                beginOffset = std::min(beginOffset, neighbor->entry.at - 4);
                endOffset = std::max(endOffset, neighbor->entry.at + neighbor->entry.storedSize);
            }
        }

        if (includeNeighbors) {
            group.issued = true;
        }
    }

    auto readSize = endOffset - beginOffset;

    if (readSize != std::size_t(entry.storedSize) + 4) {
        MEMORYSTATUSEX memory{sizeof(memory)};

        if (retainedBytes + readSize > maxRetained || !GlobalMemoryStatusEx(&memory) ||
            std::min(memory.ullAvailPhys, memory.ullAvailPageFile) <
                memoryReserve + 2 * readSize + entry.rawSize) {
            ++skips;
            beginOffset = entry.at - 4;
            readSize = std::size_t(entry.storedSize) + 4;
        }
    }

    auto readStart = SteadyClock::now();
    auto packed = fetch(beginOffset, std::size_t(readSize));
    auto readMicros = uint64_t(elapsedMs(readStart) * 1000);
    requireValid(packed.size() == readSize);
    totalReadMicros += readMicros;
    bytes += readSize;

    if (readMicros >= slowReadMicros) {
        ++slowReads;
    }

    auto result =
        SgaArchive::decode(entry, packed.data() + std::size_t(entry.at - 4 - beginOffset));
    if (readSize != std::size_t(entry.storedSize) + 4) {
        ++loads;

        for (auto neighbor : group.members) {
            if (!neighbor->used && neighbor->packed.empty() &&
                neighbor->entry.at - 4 >= beginOffset &&
                neighbor->entry.at + neighbor->entry.storedSize <= beginOffset + readSize) {
                auto firstByte = packed.data() + std::size_t(neighbor->entry.at - 4 - beginOffset);
                neighbor->packed.assign(firstByte, firstByte + 4 + neighbor->entry.storedSize);
                retainedBytes += neighbor->packed.size();
                peakBytes = std::max(peakBytes, retainedBytes);
            }
        }
    }

    return result;
} catch (...) {
    ++errors;

    return {};
}

} // namespace kivren::match::detail
