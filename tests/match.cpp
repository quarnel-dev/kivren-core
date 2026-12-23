// SPDX-License-Identifier: MPL-2.0

#include "modules/match/eventPreloader.hpp"
#include "modules/match/loadingMarkers.hpp"
#include "modules/match/resourceCache.hpp"
#include "modules/match/runtime.hpp"
#include "core/logFiles.hpp"
#include "modules/search/filter.hpp"
#include <iostream>

namespace {

namespace match = kivren::match::detail;

namespace fs = std::filesystem;
using kivren::vfs::ByteBuffer;

void check(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

void testMapFilters() {
    namespace search = kivren::search;
    constexpr unsigned available = (1u << 2) | (1u << 4) | (1u << 8);

    check(search::IsAvailableSlotFilter(0, available), "All maps unavailable");
    check(search::IsAvailableSlotFilter(2, available) &&
              search::IsAvailableSlotFilter(4, available) &&
              search::IsAvailableSlotFilter(8, available),
          "Available player counts rejected");
    check(!search::IsAvailableSlotFilter(3, available) &&
              !search::IsAvailableSlotFilter(9, available),
          "Unavailable player count accepted");
    check(search::IsAvailableSlotFilter(0, 0) && !search::IsAvailableSlotFilter(2, 0),
          "Empty catalogue accepted a player count");

    check(search::MatchesSlots(7, 0) && search::MatchesSlots(7, 7) &&
              !search::MatchesSlots(7, 8),
          "Incorrect slot match");
}

void testDiagnostics() {
    namespace core = kivren::core;
    const auto token = "diagnostic-test-" + std::to_string(GetCurrentProcessId()) + "-" +
                       std::to_string(GetTickCount64());
    core::LogPerformance("Test", token.c_str());
    core::LogError("Test", token.c_str());

    wchar_t executable[1024]{};
    const auto size = GetModuleFileNameW(nullptr, executable, 1024);
    check(size && size < 1024, "Cannot resolve diagnostic test executable");

    const auto directory = fs::path(executable).parent_path() / ".kivren" / "Logs";

    for (const auto* filename : {"Performance.log", "Errors.log"}) {
        std::ifstream input(directory / filename);
        check(input.good(), "Cannot open the diagnostic log");

        std::string line;
        bool found = false;
        while (std::getline(input, line)) {
            if (line.find("[Test] " + token) != std::string::npos) {
                found = line.find("[pid=") != std::string::npos;
            }
        }

        check(found, "Timestamped diagnostic event not recorded as a line");
    }
}

void testLoadingMarkers() {
    using match::classifyMarker;
    using match::LoadingAction;
    using match::loadingAction;
    using match::LoadingMarker;
    check(classifyMarker("GAME -- Shutdown play") == LoadingMarker::shutdownPlay,
          "Leaving the menu was mistaken for cancellation");
    check(loadingAction(classifyMarker("GAME -- Preloading all models"), false) ==
              LoadingAction::start,
          "Models cannot start a second match");
    check(loadingAction(classifyMarker("GAME -- Restarting"), true) == LoadingAction::cancel,
          "Restart should discard the live session");
    check(loadingAction(classifyMarker("GAME -- Using player profile"), true) ==
              LoadingAction::returnToMenu,
          "Returning to the profile did not end the live session");
    check(loadingAction(classifyMarker("GAME -- Initializing Sim-Vis"), true) ==
              LoadingAction::complete,
          "Sim-Vis should finish a live session");
    check(loadingAction(classifyMarker("finished loading ("), false) == LoadingAction::none,
          "A late ready marker completed an inactive session");
}

void testEvents() {
    match::EventPreloader queue;
    const ByteBuffer payload(1024, 17);
    queue.observe("art\\one.whe", payload);
    queue.observe("art\\one.whe", payload);
    queue.observe("art\\one.whm", payload);
    queue.observe("art\\two.whe", payload);
    queue.frozen = true;
    queue.observe("art\\late.whe", payload);
    check(queue.input == 2 * payload.size(), "Unexpected WHE memory usage");
    check(queue.models.size() == 2, "Duplicate or late WHE accepted");
    check(queue.take("art\\missing.lua").empty(), "Unexpected speculative hit");
    check(!match::isSupportedResource("art\\maps\\sample.dds"), "Map entered the resource set");
    check(!match::isSupportedResource("art\\..\\sample.dds"), "Invalid resource path accepted");
}

void testArchive() {
    // CRC32 of the standard test string 123456789, stored in little-endian order.
    ByteBuffer packed{0x26, 0x39, 0xf4, 0xcb, '1', '2', '3', '4', '5', '6', '7', '8', '9'};
    const kivren::vfs::SgaEntry entry{0, 4, 9, 9};
    auto data = kivren::vfs::SgaArchive::decode(entry, packed.data());
    check(data == ByteBuffer(packed.begin() + 4, packed.end()), "Stored SGA bytes differ");
    packed.back() ^= 1;

    try {
        kivren::vfs::SgaArchive::decode(entry, packed.data());
    } catch (const std::runtime_error&) {
        return;
    }

    throw std::runtime_error("Bad SGA checksum accepted");
}

// A minimal valid SGA v2 with one stock data entry and a known CRC.
void writeArchive(const fs::path& path) {
    constexpr uint32_t headerSize = 180, indexSize = 88;
    constexpr uint32_t dataOffset = headerSize + indexSize;
    ByteBuffer archive(dataOffset + 13, 0);
    const auto put = [&](std::size_t offset, uint32_t value, std::size_t width = 4) {
        std::memcpy(archive.data() + offset, &value, width);
    };

    std::memcpy(archive.data(), "_ARCHIVE", 8);
    put(8, 2);
    put(172, indexSize);
    put(176, dataOffset);
    put(headerSize, 64);
    put(headerSize + 4, 1, 2);
    put(headerSize + 6, 32);
    put(headerSize + 10, 1, 2);
    put(headerSize + 12, 44);
    put(headerSize + 16, 1, 2);
    put(headerSize + 18, 64);
    put(headerSize + 32, 5);
    put(headerSize + 42, 1, 2);
    put(headerSize + 44, 12);
    put(headerSize + 52, 4);
    put(headerSize + 56, 9);
    put(headerSize + 60, 9);
    constexpr char names[] = "data\0art\\fx\0example.lua";
    std::memcpy(archive.data() + headerSize + 64, names, sizeof(names));
    put(dataOffset, 0xcbf43926);
    std::memcpy(archive.data() + dataOffset + 4, "123456789", 9);
    std::ofstream output(path, std::ios::binary);
    check(bool(output.write(reinterpret_cast<const char*>(archive.data()), archive.size())),
          "Could not write SGA fixture");
}

uint32_t* queryTestSource(uint32_t* id, const char* path, int mode) {
    if (mode != 1 || std::strcmp(path, "data:missing") == 0) {
        *id = 0;
    } else if (std::strcmp(path, "data:other") == 0) {
        *id = 31;
    } else {
        *id = 17;
    }

    return id;
}

void testIconIndex(match::ResourceSource& guarded, const std::string& key) {
    const std::string icon = "art\\ui\\ingame\\fixture.tga";
    guarded.archiveIndex.emplace(icon, guarded.archiveIndex.at(key));
    guarded.duplicates.insert(icon);
    match::IconBlocks eligible;
    eligible.build(guarded);
    check(eligible.index.count(icon) == 1, "Dependency icon was excluded");
    guarded.localConflicts.insert(icon);
    match::IconBlocks ambiguous;
    ambiguous.build(guarded);
    check(!ambiguous.index.count(icon), "Local conflict entered icon index");
}

void testArchivePriority(const fs::path& directory) {
    const auto primary = directory / "primary.sga";
    const auto dependency = directory / "dependency.sga";
    writeArchive(primary);
    writeArchive(dependency);
    const auto primaryMount = "A " + primary.u8string();
    const auto dependencyMount = "G " + dependency.u8string();
    const std::string key = "art\\fx\\example.lua";
    {
        match::ResourceSource unambiguous({primaryMount});
        check(unambiguous.read(key).size() == 9, "Unique archive resource not served");
        match::ResourceSource guarded({dependencyMount, primaryMount});
        check(guarded.archives.size() == 1, "Dependency became a payload source");
        check(guarded.duplicates.count(key) == 1 && guarded.read(key).empty(),
              "Dependency overlap did not fall back to the engine");
        testIconIndex(guarded, key);
        const match::SourceSelector selection{queryTestSource, 0};
        match::PriorityStats stats;
        check(!selection.selects(guarded, key, 0, stats), "Accepted incomplete probes");
        auto& paths = guarded.exclusivePaths[0];
        paths = {"first", "second", "third"};
        stats = {};
        check(selection.selects(guarded, key, 0, stats), "Verified source rejected");
        check(stats.queries == 4 && stats.matches == 1 && stats.fallbacks == 0,
              "Incorrect priority counters");
        check(!match::SourceSelector{}.selects(guarded, key, 0, stats), "Missing engine binding");
        check(!selection.selects(guarded, "missing", 0, stats), "Invalid winner");
        paths[1] = "missing";
        check(!selection.selects(guarded, key, 0, stats), "Invalid probe");
        paths[1] = "other";
        check(!selection.selects(guarded, key, 0, stats), "Another archive matched");
        check(stats.fallbacks == 4 && stats.matches == 1, "Incorrect fallback count");
        paths[1] = "second";
        match::ResourceSource repeated({primaryMount, primaryMount});
        repeated.exclusivePaths[0] = paths;
        check(!selection.selects(repeated, key, 0, stats), "Local conflict bypassed");
    }

    fs::remove(primary);
    fs::remove(dependency);
}

void testCache(const fs::path& directory) {
    static_assert(match::sharedCacheLimit == (4ull << 30));
    constexpr uint64_t limit = 128 * 1024;
    const std::string key = "test|0|art\\fx\\example.lua|1|4096|2|3";
    const ByteBuffer data(4096, 71);
    {
        match::ResourceCache cache(directory, limit, "test");
        cache.observe("@archive", data);
        check(cache.pending.empty(), "SGA payload staged on disk");
        cache.observe(key, data);
        check(cache.staged == data.size(), "No memory headroom to stage cache test");
        check(cache.commit(), "Cache commit failed");
    }
    {
        match::ResourceCache other(directory, limit, "other");
        check(other.get(key).empty(), "Cache crossed a profile boundary");
    }
    {
        match::ResourceCache cache(directory, limit, "test");
        check(cache.get(key) == data, "Zstd round trip failed");
        check(cache.get(key + "4").empty(), "Stale file version accepted");
    }

    for (const auto& file : fs::directory_iterator(directory)) {
        if (!match::ResourceCache::owned(file.path())) {
            continue;
        }

        std::fstream stream(file.path(), std::ios::binary | std::ios::in | std::ios::out);
        stream.seekg(-1, std::ios::end);
        const int last = stream.get();
        stream.seekp(-1, std::ios::end);
        stream.put(static_cast<char>(last ^ 1));
        check(stream.good(), "Cannot mutate fixture");
    }
    {
        match::ResourceCache cache(directory, limit, "test");
        check(cache.get(key).empty() && cache.corrupt, "Corrupt segment accepted");
    }

    for (const auto& file : fs::directory_iterator(directory)) {
        if (match::ResourceCache::owned(file.path())) {
            std::fstream stream(file.path(), std::ios::binary | std::ios::in | std::ios::out);
            stream.put('\0');
            check(stream.good(), "Cannot corrupt the segment header");
        }
    }

    {
        match::ResourceCache cache(directory, limit, "test");
        check(cache.get(key).empty() && cache.corrupt, "Damaged header accepted");
        cache.observe(key, data);
        check(cache.commit(), "Could not repair a segment with a damaged header");
    }

    match::ResourceCache repaired(directory, limit, "test");
    check(repaired.get(key) == data && !repaired.corrupt, "Repaired segment was not reusable");
}

} // namespace

int main() try {
    testMapFilters();
    testDiagnostics();
    testEvents();
    testLoadingMarkers();
    testArchive();
    auto scratch = fs::current_path() / ("fixture-" + std::to_string(GetCurrentProcessId()) + "-" +
                                         std::to_string(GetTickCount64()));
    check(fs::create_directory(scratch), "Cannot create isolated fixture");
    testArchivePriority(scratch);
    testCache(scratch);

    for (const auto& file : fs::directory_iterator(scratch)) {
        if (match::ResourceCache::owned(file.path()) || file.path().filename() == "K81.lock") {
            fs::remove(file.path());
        }
    }

    fs::remove(scratch);
    std::cout
        << "PASS diagnostics, markers, WHE, paths, SGA CRC/priority, Zstd, profile isolation, cache repair\n";
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';

    return 1;
}
