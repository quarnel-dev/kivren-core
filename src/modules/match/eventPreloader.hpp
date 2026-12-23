// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "source.hpp"
#include <mutex>

namespace kivren::match::detail {

// One producer (FS owner) freezes the WHE list at Colours. Service reads only
// immutable records and its own file handles. Foreground never waits for a job.
struct EventPreloader {
    std::unordered_set<std::string> observed; // FS owner only, per session
    std::vector<ByteBuffer> models;
    std::size_t input = 0;
    std::atomic<bool> frozen{false};
    std::atomic<bool> stop{false};
    std::mutex gate;
    std::unordered_map<std::string, ByteBuffer> ready;
    unsigned used = 0;
    std::atomic<unsigned> batches{0};
    std::atomic<unsigned> published{0};
    std::atomic<unsigned> failures{0};
    std::atomic<uint64_t> fetched{0};
    void observe(const std::string& resourceKey, const ByteBuffer& payload) noexcept;
    ByteBuffer take(const std::string& resourceKey);
    void prepare(const ResourceSource& source) noexcept;
};

} // namespace kivren::match::detail
