// SPDX-License-Identifier: MPL-2.0

#include "eventPreloader.hpp"

namespace kivren::match::detail {

namespace {

constexpr std::size_t maxModels = 4096;
constexpr std::size_t maxInputBytes = 32ull << 20;
constexpr std::size_t maxJobs = 8192;
constexpr uint64_t maxGap = 64ull << 10;
constexpr uint64_t maxBlock = 1ull << 20;
constexpr uint64_t maxPreparationBytes = 96ull << 20;
constexpr uint64_t minimumAvailable = 1ull << 30;

struct Request {
    std::string key;
    SgaEntry entry;
};

// File order keeps probes on one archive together and deduplicates aliases.
using Location = std::pair<std::size_t, uint64_t>;
using Requests = std::map<Location, Request>;

void enqueue(Requests& requests, const ResourceSource& source, const std::string& key) {
    // Speculative bytes stay private until the owner confirms the winning source.
    if (requests.size() >= maxJobs || source.localConflicts.count(key)) {
        return;
    }

    const auto found = source.archiveIndex.find(key);

    if (found == source.archiveIndex.end()) {
        return;
    }

    const auto& entry = found->second;

    if (!entry.rawSize || !entry.storedSize || entry.rawSize > maxBlock ||
        entry.storedSize > maxBlock) {
        return;
    }

    requests.try_emplace(Location{entry.archive, entry.at}, Request{key, entry});
}

void enqueueTextures(Requests& textures, const ResourceSource& source, const ByteBuffer& lua) {
    const plan::Bytes text(reinterpret_cast<const char*>(lua.data()), lua.size());
    const auto enqueueStem = [&](const std::string& stem) {
        if (stem.size() > 241) {
            return;
        }

        for (auto extension : {".rtx", ".dds", ".tga"}) {
            enqueue(textures, source, stem + extension);
        }
    };

    plan::textures(text, enqueueStem);
}

struct ReadBlock {
    Requests::const_iterator next;
    uint64_t offset;
    uint64_t size;
};

ReadBlock groupAdjacent(Requests::const_iterator first, Requests::const_iterator end) {
    const auto& initial = first->second.entry;
    const auto offset = initial.at - sizeof(uint32_t);
    auto limit = initial.at + initial.storedSize;
    auto next = std::next(first);

    for (; next != end; ++next) {
        const auto& entry = next->second.entry;
        const auto crcOffset = entry.at - sizeof(uint32_t);
        const auto nextLimit = entry.at + entry.storedSize;

        if (entry.archive != initial.archive || crcOffset < limit || crcOffset - limit > maxGap ||
            nextLimit - offset > maxBlock) {
            break;
        }

        limit = nextLimit;
    }

    return {next, offset, limit - offset};
}

bool hasMemoryHeadroom() {
    MEMORYSTATUSEX memory{sizeof(memory)};

    return GlobalMemoryStatusEx(&memory) &&
           std::min(memory.ullAvailPhys, memory.ullAvailPageFile) >= minimumAvailable;
}

} // namespace

void EventPreloader::observe(const std::string& key, const ByteBuffer& payload) noexcept try {
    if (frozen || stop || !plan::suffix(key, ".whe") || models.size() >= maxModels ||
        payload.size() > maxInputBytes - input) {
        return;
    }

    if (!observed.insert(key).second) {
        return;
    }

    try {
        models.push_back(payload);
        input += payload.size();
    } catch (...) {
        observed.erase(key);

        throw;
    }
} catch (...) {
    ++failures;
}

ByteBuffer EventPreloader::take(const std::string& key) {
    if (!published) {
        return {};
    }

    std::unique_lock<std::mutex> lock(gate, std::try_to_lock);

    if (!lock) {
        return {};
    }

    const auto found = ready.find(key);

    if (found == ready.end()) {
        return {};
    }

    ++used;
    auto payload = std::move(found->second);
    ready.erase(found);

    return payload;
}

void EventPreloader::prepare(const ResourceSource& source) noexcept try {
    if (!frozen || stop || !SgaArchive::decoderAvailable()) {
        return;
    }

    // The owner sets frozen after the last append. Only this worker consumes the list.
    Requests effects, textures;
    std::vector<ByteBuffer> inputs;
    inputs.swap(models);

    for (const auto& model : inputs) {
        if (stop) {
            return;
        }

        plan::Links links;

        if (!links.parse({reinterpret_cast<const char*>(model.data()), model.size()})) {
            continue;
        }

        for (const auto& key : links.effects) {
            enqueue(effects, source, key);
        }

        for (const auto& stem : links.audio) {
            enqueue(effects, source, stem + ".fda");
        }
    }

    inputs.clear();

    // Read the direct dependencies first. Only their Lua files identify the second pass.
    std::size_t currentArchive = SIZE_MAX;
    uint64_t decodedBytes = 0;
    std::unique_ptr<SgaArchive> reader;

    for (const auto* pass : {&effects, &textures}) {
        auto cursor = pass->cbegin();

        while (cursor != pass->cend() && !stop) {
            const auto block = groupAdjacent(cursor, pass->cend());

            if (block.next == std::next(cursor)) {
                ++cursor; // Leave isolated reads to the normal request path.
                continue;
            }

            if (!hasMemoryHeadroom() || fetched + block.size > maxPreparationBytes) {
                return;
            }

            const auto archiveId = cursor->second.entry.archive;

            if (currentArchive != archiveId) {
                const auto& original = *source.archives.at(archiveId);

                if (!original.valid()) {
                    return;
                }

                reader = std::make_unique<SgaArchive>(original.location);

                if (reader->length != original.length || reader->modified != original.modified) {
                    return;
                }

                currentArchive = archiveId;
            }

            if (stop) {
                return;
            }

            const auto packed = reader->get(block.offset, block.size);
            ++batches;
            fetched += packed.size();

            for (; cursor != block.next; ++cursor) {
                const auto& [key, entry] = cursor->second;

                if (stop || decodedBytes + entry.rawSize > maxPreparationBytes) {
                    return;
                }

                const auto offset = entry.at - sizeof(uint32_t) - block.offset;
                auto payload = SgaArchive::decode(entry, packed.data() + offset);

                if (pass == &effects && plan::suffix(key, ".lua")) {
                    enqueueTextures(textures, source, payload);
                }

                decodedBytes += payload.size();
                std::lock_guard<std::mutex> lock(gate);
                ready.emplace(key, std::move(payload));
                ++published;
            }
        }
    }
} catch (...) {
    ++failures;
}

} // namespace kivren::match::detail
