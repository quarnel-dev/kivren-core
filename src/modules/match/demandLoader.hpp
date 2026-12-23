// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "icons.hpp"
#include "loadingMarkers.hpp"

#include "vfs/vfs.hpp"

namespace kivren::match {

namespace detail {

class MatchRuntime;
}

class Loader {
    const DWORD owner = GetCurrentThreadId();
    std::filesystem::path root;
    std::filesystem::path gameDir;
    std::filesystem::path moduleFile;
    plan::IconCatalog icons;
    HANDLE log = INVALID_HANDLE_VALUE;
    std::unique_ptr<detail::MatchRuntime> job;
    std::string tail;
    bool live = false;
    bool closing = false;
    bool menu = false;
    ULONGLONG nextPoll = 0;
    ULONGLONG startedAt = 0;
    const ULONGLONG activationStartedAt = GetTickCount64();
    bool activationReported = false;
    void prepare(bool idle);
    void end(bool success) noexcept;
    unsigned milestones[7]{};
    void recordMilestone(detail::LoadingMarker marker, const std::string& line);
    void marker(const std::string& line);

  public:
    Loader(const wchar_t* path, const wchar_t* gameDirectory, const wchar_t* descriptor = nullptr);
    ~Loader();
    void observe(const char* path, const vfs::Blob& payload) noexcept;
    bool running() const noexcept;
    void tick(bool force = false) noexcept;
    vfs::Status read(const char* path, const char* extension, vfs::Blob& out) noexcept;
};

} // namespace kivren::match
