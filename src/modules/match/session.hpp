// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "resourceCache.hpp"
#include "eventPreloader.hpp"
#include "iconBlocks.hpp"
#include "modelBlocks.hpp"

namespace kivren::match::detail {

inline long long timestampMicros() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               SteadyClock::now().time_since_epoch())
        .count();
}

struct LobbyPreloader {
    struct Entry {
        ByteBuffer data;
        std::string mark;
        unsigned generation;
    };

    // All tables are immutable on the UI side. A bit represents a selected race.
    std::set<std::string> cached;
    std::vector<std::string> mounts;
    std::string profile;
    std::vector<std::pair<unsigned, std::string>> seeds;
    std::atomic<unsigned long long> state{0};
    std::atomic<long long> quiet{0};
    std::atomic<long long> heartbeat{0};
    std::atomic<bool> stop{false};
    std::atomic<bool> failed{false};
    std::atomic<bool> exited{false};
    std::atomic<unsigned> reads{0};
    std::atomic<unsigned> published{0};
    std::atomic<unsigned> passes{0};
    std::mutex gate;
    std::unordered_map<std::string, Entry> ram;
    std::size_t bytes = 0;
    std::thread worker;
    LobbyPreloader(std::vector<std::string> mountList, std::string tag,
                   std::vector<std::pair<unsigned, std::string>> jobs)
        : mounts(std::move(mountList)), profile(std::move(tag)), seeds(std::move(jobs)) {}
    LobbyPreloader(const LobbyPreloader&) = delete;

    ~LobbyPreloader() {
        finish();
    }

    void launch();
    void signal(unsigned generation, unsigned mask) noexcept;
    void pulse(bool input, bool stutter) noexcept;
    void start() noexcept;
    void cancel() noexcept;
    void finish();

    // Called only during asset requests. Busy or late data is a miss.
    ByteBuffer take(const std::string& resourceKey, const std::string& mark);
    void run();
};

struct PriorityStats {
    unsigned matches = 0;
    unsigned fallbacks = 0;
    uint64_t totalMicros = 0;
    uint64_t queryMicros = 0;
    uint64_t peakMicros = 0;
    unsigned queries = 0;
};

struct MatchSession {
    std::string profile;
    std::vector<std::string> mounted;
    ResourceSource source;
    ResourceCache cache;
    LobbyPreloader* lobby;
    ModelBlocks models;
    bool events = false;
    IconBlocks ui;
    EventPreloader ahead;
    PriorityStats priority;
    unsigned ramHits = 0;
    uint64_t archiveMicros = 0;
    MatchSession(std::string profileTag, const std::vector<std::string>& mountList,
                 fs::path location, std::size_t diskBudget, LobbyPreloader* preloader = nullptr,
                 std::function<bool()> proceed = {})
        : profile(profileTag), mounted(mountList), source(mountList, std::move(proceed)),
          cache(location, diskBudget, profileTag), lobby(preloader) {
        ui.build(source);
        models.build(source);
    }

    ByteBuffer demand(const std::string& resourceKey) noexcept;
};

} // namespace kivren::match::detail
