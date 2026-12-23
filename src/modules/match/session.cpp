// SPDX-License-Identifier: MPL-2.0

#include "session.hpp"

namespace kivren::match::detail {

namespace {

constexpr std::size_t lobbyBudget = 48ull << 20;
constexpr std::size_t queueLimit = 8192;
constexpr long long maxHeartbeatAgeMicros = 80000;
constexpr long long slowReadCooldownMicros = 300000;
constexpr long long slowLobbyReadMicros = 16000;

void appendDependencies(const std::string& resourceKey, const ByteBuffer& payload,
                        std::vector<std::string>& queue) {
    if (queue.size() >= queueLimit) {
        return;
    }

    plan::Bytes text(reinterpret_cast<const char*>(payload.data()), payload.size());

    if (plan::suffix(resourceKey, ".whe")) {
        plan::Links dependencies;

        if (dependencies.parse(text)) {
            for (auto& dependency : dependencies.effects) {
                if (queue.size() < queueLimit) {
                    queue.push_back(dependency);
                }
            }

            for (auto& dependency : dependencies.audio) {
                if (queue.size() < queueLimit) {
                    queue.push_back(dependency + ".fda");
                }
            }
        }
    }

    if (plan::suffix(resourceKey, ".lua")) {
        auto emit = [&](const auto& stem) {
            if (queue.size() < queueLimit - 2) {
                for (auto extension : {".rtx", ".dds", ".tga"}) {
                    queue.push_back(stem + extension);
                }
            }
        };

        plan::textures(text, emit);
    }
}

} // namespace

void LobbyPreloader::launch() {
    worker = std::thread([this] {
        try {
            run();
        } catch (...) {
            if (!stop) {
                failed = true;
            }
        }

        exited = true;
    });
}

void LobbyPreloader::signal(unsigned generation, unsigned mask) noexcept {
    auto currentTime = timestampMicros();
    quiet = currentTime + 350000;
    heartbeat = currentTime;
    state = (uint64_t(generation) << 32) | mask;
}

void LobbyPreloader::pulse(bool input, bool stutter) noexcept {
    auto currentTime = timestampMicros();

    if (input || stutter) {
        quiet = currentTime + (stutter ? 500000 : 200000);
    }

    heartbeat = currentTime;
}

void LobbyPreloader::start() noexcept {
    stop = true;
}

void LobbyPreloader::cancel() noexcept {
    state = 0;
    stop = true;
}

void LobbyPreloader::finish() {
    stop = true;

    if (worker.joinable()) {
        worker.join();
    }
}

ByteBuffer LobbyPreloader::take(const std::string& resourceKey, const std::string& mark) {
    if (!stop || !state || failed) {
        return {};
    }

    std::unique_lock<std::mutex> lock(gate, std::try_to_lock);

    if (!lock) {
        return {};
    }

    auto found = ram.find(resourceKey);

    if (found == ram.end() || found->second.generation != (state >> 32) ||
        found->second.mark != mark) {
        return {};
    }

    return std::move(found->second.data);
}

void LobbyPreloader::run() {
    requireValid(SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN));
    long long cooldownUntil = 0;
    auto idle = [&] {
        auto currentTime = timestampMicros();

        return currentTime >= quiet && currentTime >= cooldownUntil &&
               currentTime - heartbeat < maxHeartbeatAgeMicros;
    };

    std::unique_ptr<ResourceSource> reader;
    uint64_t active = 0;
    std::vector<std::string> pendingKeys;
    std::size_t position = 0;
    std::set<std::string> seen;

    while (!stop) {
        uint64_t newState = state;

        if (!newState || !idle()) {
            Sleep(4);
            continue;
        }

        if (!reader) {
            reader = std::make_unique<ResourceSource>(mounts, [&] {
                while (!stop && !idle()) {
                    Sleep(4);
                }

                return !stop;
            });
            continue;
        }

        if (newState != active) {
            active = newState;
            position = 0;
            pendingKeys.clear();
            seen.clear();
            {
                std::lock_guard<std::mutex> lock(gate);
                ram.clear();
                bytes = 0;
                published = 0;
            }

            for (auto& [mask, resourceKey] : seeds) {
                if ((!mask || (mask & unsigned(active))) && isSupportedResource(resourceKey)) {
                    pendingKeys.push_back(resourceKey);
                }
            }

            ++passes;
        }

        if (position >= pendingKeys.size() || bytes >= lobbyBudget) {
            Sleep(4);
            continue;
        }

        auto resourceKey = pendingKeys[position++];

        if (!isSupportedResource(resourceKey) || !seen.insert(resourceKey).second) {
            continue;
        }

        auto startedAt = timestampMicros();
        auto mark = resourceIdentity(*reader, profile, resourceKey);

        if (stop || active != state || mark.empty() || cached.count(mark)) {
            continue;
        }

        if (!idle()) {
            seen.erase(resourceKey);
            --position;
            continue;
        }

        ++reads;
        auto payload = reader->read(resourceKey, 1 << 20);

        if (timestampMicros() - startedAt > slowLobbyReadMicros) {
            cooldownUntil = timestampMicros() + slowReadCooldownMicros;
        }

        if (!reader->valid()) {
            throw std::runtime_error("changed source");
        }

        if (stop || active != state || payload.empty() || bytes + payload.size() > lobbyBudget) {
            continue;
        }

        appendDependencies(resourceKey, payload, pendingKeys);
        {
            std::lock_guard<std::mutex> lock(gate);

            if (!stop && state == active) {
                bytes += payload.size();
                ram.emplace(resourceKey,
                            Entry{std::move(payload), std::move(mark), unsigned(active >> 32)});
                ++published;
            }
        }

        Sleep(2);
    }

    SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_END);
}

ByteBuffer MatchSession::demand(const std::string& resourceKey) noexcept try {
    if (!isSupportedResource(resourceKey) || !source.valid()) {
        return {};
    }

    auto identity = resourceIdentity(source, profile, resourceKey);
    ByteBuffer payload;

    if (lobby && !identity.empty() && lobby->profile == profile && lobby->mounts == mounted) {
        payload = lobby->take(resourceKey, identity);

        if (!payload.empty()) {
            ramHits++;
        }
    }

    if (!identity.empty() && identity[0] == '@') {
        identity.clear();
    }

    if (payload.empty() && !identity.empty()) {
        payload = cache.get(identity);
    }

    if (payload.empty()) {
        payload = source.read(resourceKey);
    }

    if (!source.valid()) {
        return {};
    }

    if (!identity.empty() && !payload.empty()) {
        cache.observe(identity, payload);
    }

    return payload;
} catch (...) {
    return {};
}

} // namespace kivren::match::detail
