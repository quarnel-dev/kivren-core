// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace kivren::vfs {

using Size = std::uint64_t;
enum class Status { ok, missing, outside, unavailable };
enum class Kind { missing, file, directory };

struct Metadata {
    Kind kind{};
    Size modified{}, size{};
};

struct Blob {
    std::unique_ptr<void, decltype(&std::free)> data{nullptr, &std::free};
    Size size{};
};

struct Stats {
    int stage{};
    Size published{}, hits{}, late{}, firstMs{}, scanMs{}, readyMs{}, learned{}, waitMs{},
        sourceReads{}, packReads{};
};

struct Options {
    std::filesystem::path root;
    std::string subtree; // One directory below root, also the virtual prefix.
    std::filesystem::path cacheDir, fallbackDir;
    std::string extension; // Empty selects ordinary indexed reads without KMC.
    bool (*allowSave)(void*) noexcept = nullptr;
    void* context = nullptr;
    bool legacyRootKey = false; // For the original activation provider only.
};

// Separate instances have independent lifetimes. Join clients before destruction.
// Callback context must outlive the volume. The worker may poll it during reads.
class Volume {
    struct Impl;
    std::unique_ptr<Impl> p;

  public:
    explicit Volume(Options);
    ~Volume();
    Volume(const Volume&) = delete;
    Volume& operator=(const Volume&) = delete;
    Status stat(const char*, Metadata&) const noexcept;
    Status read(const char*, Blob&) const noexcept;
    Status list(const char* directory, std::vector<std::string>& names) const noexcept;
    Stats stats() const noexcept;
};

} // namespace kivren::vfs
