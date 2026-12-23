// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "session.hpp"
#include "telemetry.hpp"

namespace kivren::match::detail {

// Source ID queries must stay on the thread handling the engine's read.
struct SourceSelector {
    using Query = uint32_t* (*)(uint32_t*, const char*, int);
    Query query = nullptr;
    uint32_t invalidId = 0;

    static SourceSelector fromEngine() noexcept;
    bool selects(const ResourceSource& source, const std::string& key, std::size_t archiveIndex,
                 PriorityStats& stats) const;

  private:
    uint32_t lookup(const std::string& key, PriorityStats& stats) const;
    bool matchesArchive(const ResourceSource& source, const std::string& key,
                        std::size_t archiveIndex, PriorityStats& stats) const;
};

// Only the owning FS thread requests data. The service owns the lifetime of the snapshot.
class MatchRuntime {
    SourceSelector selector;
    LobbyPreloader lobby;
    fs::path file;
    fs::path module;
    fs::path dataRoot;
    std::atomic<MatchSession*> visible{nullptr};
    std::atomic<bool> ending{false};
    std::atomic<bool> save{false};
    std::thread service;

    void runService() noexcept;
    void pollLobby() noexcept;

  public:
    std::atomic<bool> done{false};
    std::atomic<bool> error{false};

    bool ready() const noexcept {
        return visible.load() != nullptr;
    }

    MatchRuntime(const fs::path& data, std::vector<std::pair<unsigned, std::string>> jobs,
                 fs::path location, fs::path descriptor, SourceSelector selection = {})
        : selector(selection), lobby({}, "", std::move(jobs)), file(std::move(location)),
          module(std::move(descriptor)), dataRoot(data) {}
    void launch();
    void start() noexcept;
    void pause() noexcept;
    void snapshot(const char* stage) noexcept;
    vfs::Status read(const std::string& path, vfs::Blob& out) noexcept;
    void end(bool complete) noexcept;
    void join();
    ~MatchRuntime();
};

} // namespace kivren::match::detail
