// SPDX-License-Identifier: MPL-2.0

#include "iconBlocks.hpp"

namespace kivren::match::detail {

namespace {

constexpr uint64_t physicalReserve = 384ull << 20;
constexpr uint64_t commitReserve = 512ull << 20;
constexpr uint64_t maxGap = 16ull << 10;
constexpr unsigned budgetCheckInterval = 64;

} // namespace

void IconBlocks::trim(uint64_t target) {
    while (retainedBytes > target) {
        Span* oldest = nullptr;

        for (auto& candidate : spans) {
            if (!candidate.packed.empty() && (!oldest || candidate.touched < oldest->touched)) {
                oldest = &candidate;
            }
        }

        if (!oldest) {
            break;
        }

        retainedBytes -= oldest->packed.size();
        ByteBuffer().swap(oldest->packed);
        ++evicted;
    }
}

bool IconBlocks::budget(uint64_t size, uint64_t rawSize) {
    MEMORYSTATUSEX memory{sizeof(memory)};

    if (!query(&memory)) {
        ++memoryQueryFailures;

        return false;
    }

    uint64_t physical = memory.ullAvailPhys, commit = memory.ullAvailPageFile;

    if (!samples) {
        initialPhysical = minimumPhysical = physical;
        initialCommit = minimumCommit = commit;
    }

    ++samples;
    minimumPhysical = std::min(minimumPhysical, physical);
    minimumCommit = std::min(minimumCommit, commit);
    auto spare = [&](uint64_t available, uint64_t reserve) {
        return available + retainedBytes > reserve + rawSize
                   ? available + retainedBytes - reserve - rawSize
                   : uint64_t(0);
    };

    auto physicalHeadroom = spare(physical, physicalReserve),
         commitHeadroom = spare(commit, commitReserve);
    budgetBytes = std::min<uint64_t>(384 * MiB, std::min(physicalHeadroom, commitHeadroom) * 3 / 4);

    if (retainedBytes > budgetBytes) {
        trim(budgetBytes);
    }

    if (!size) {
        return true;
    }

    if (budgetBytes < size) {
        if (physicalHeadroom * 3 / 4 < size) {
            ++physicalMemorySkips;
        } else if (commitHeadroom * 3 / 4 < size) {
            ++commitLimitSkips;
        } else {
            ++capacitySkips;
        }

        return false;
    }

    trim(budgetBytes - size);

    return true;
}

ByteBuffer IconBlocks::demand(const std::string& resourceKey, SgaEntry entry,
                              const std::function<ByteBuffer(uint64_t, std::size_t)>& fetch) {
    requireValid(entry.rawSize && entry.rawSize <= 64u << 20 && entry.storedSize &&
                 entry.storedSize <= 65u << 20);
    auto start = SteadyClock::now();
    ByteBuffer payload;

    if (slowReads >= slowReadThreshold) {

        payload = get(resourceKey, entry, fetch);
    }

    if (payload.empty()) {
        ++individualReads;
        auto readStart = SteadyClock::now();
        auto packed = fetch(entry.at - 4, std::size_t(entry.storedSize) + 4);
        auto durationMicros = uint64_t(elapsedMs(readStart) * 1000);
        readMicros += durationMicros;

        if (durationMicros >= slowReadMicros) {
            ++slowReads;
        }

        requireValid(packed.size() == std::size_t(entry.storedSize) + 4);
        payload = SgaArchive::decode(entry, packed.data());
    }

    totalMicros += uint64_t(elapsedMs(start) * 1000);

    return payload;
}

bool IconBlocks::icon(const std::string& resourceKey) {
    return plan::suffix(resourceKey, ".tga") &&
           (!resourceKey.rfind("art\\ui\\ingame\\", 0) ||
            !resourceKey.rfind("art\\ui\\ingame_disabled\\", 0));
}

void IconBlocks::build(const ResourceSource& source, std::size_t cap) noexcept try {
    std::vector<std::pair<SgaEntry, const std::string*>> files;

    for (auto& [resourceKey, entry] : source.archiveIndex) {
        // The owner verifies dependency overlaps before accessing a span.
        if (icon(resourceKey) && !source.localConflicts.count(resourceKey) && entry.storedSize &&
            entry.rawSize && entry.storedSize <= cap - 4) {
            files.push_back({entry, &resourceKey});
        }
    }

    std::sort(files.begin(), files.end(), [](auto& left, auto& right) {
        return std::tie(left.first.archive, left.first.at) <
               std::tie(right.first.archive, right.first.at);
    });
    std::size_t previousArchive = SIZE_MAX;

    for (auto& [entry, key] : files) {
        auto beginOffset = entry.at - 4, end = entry.at + entry.storedSize;

        if (previousArchive != entry.archive || beginOffset < spans.back().end ||
            beginOffset - spans.back().end > maxGap || end - spans.back().begin > cap) {
            spans.push_back({beginOffset, end, {}});
        } else {
            spans.back().end = end;
        }

        previousArchive = entry.archive;
        index.emplace(*key, spans.size() - 1);
    }
} catch (...) {
    index.clear();
    spans.clear();
    ++errors;
}

ByteBuffer IconBlocks::get(const std::string& resourceKey, SgaEntry entry,
                           const std::function<ByteBuffer(uint64_t, std::size_t)>& fetch) noexcept
    try {
    auto found = index.find(resourceKey);

    if (found == index.end()) {
        ++indexMisses;
        ++skips;

        return {};
    }

    auto& span = spans.at(found->second);
    std::size_t size = std::size_t(span.end - span.begin);
    requireValid(entry.at >= span.begin + 4 && entry.at + entry.storedSize <= span.end &&
                 entry.rawSize && entry.rawSize <= 64u << 20);
    ++requestNumber;

    if (!span.packed.empty() && requestNumber % budgetCheckInterval == 0) {
        budget(0, entry.rawSize);
    }

    if (span.packed.empty()) {
        if (span.touched) {
            ++expiredSpans;
            ++skips;

            return {};
        }

        if (size <= std::size_t(entry.storedSize) + 4) {
            ++singleEntrySkips;
            ++skips;

            return {};
        }

        if (!budget(size, entry.rawSize)) {
            ++skips;

            return {};
        }

        auto readStart = SteadyClock::now();
        auto packed = fetch(span.begin, size);
        const auto elapsed = uint64_t(elapsedMs(readStart) * 1000);
        readMicros += elapsed;
        requireValid(packed.size() == size);
        span.packed = std::move(packed);
        retainedBytes += size;
        peakBytes = std::max(peakBytes, retainedBytes);
        ++loads;
    } else {
        ++hits;
    }

    span.touched = requestNumber;
    auto result =
        SgaArchive::decode(entry, span.packed.data() + std::size_t(entry.at - 4 - span.begin));
    return result;
} catch (...) {
    ++errors;

    return {};
}

} // namespace kivren::match::detail
