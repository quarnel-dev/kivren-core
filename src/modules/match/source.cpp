// SPDX-License-Identifier: MPL-2.0

#include "source.hpp"
#include <bcrypt.h>

namespace kivren::match::detail {

Digest sha256(const void* data, std::size_t size) {
    Digest digest;
    requireValid(size <= UINT32_MAX && BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, (BYTE*)data,
                                                  ULONG(size), digest.data(), 32) == 0);
    return digest;
}

ResourceSource::ResourceSource(const std::vector<std::string>& mounts,
                               std::function<bool()> proceed) {
    // An overlap within the mod has no unique candidate, even with a dependency check.
    for (const auto& mount : mounts) {
        if (proceed && !proceed()) {
            throw std::runtime_error("cancelled");
        }

        const auto path = fs::u8path(mount.substr(2));

        if (mount.front() == 'D') {
            loose.emplace_back(std::make_unique<vfs::DemandVolume>(path));
        } else if (mount.front() == 'A') {
            auto archive = std::make_unique<SgaArchive>(path);
            archive->index(archives.size(), [&](const std::string& name, SgaEntry entry) {
                auto key = plan::key(name);

                if (isSupportedResource(key) && !archiveIndex.emplace(key, entry).second) {
                    duplicates.insert(key);
                    localConflicts.insert(key);
                }
            });
            archives.push_back(std::move(archive));
        }
    }

    for (const auto& mount : mounts) {
        if (mount.front() != 'G') {
            continue;
        }

        if (proceed && !proceed()) {
            throw std::runtime_error("cancelled");
        }

        const auto path = fs::u8path(mount.substr(2));
        SgaArchive guard(path);
        guard.index(0, [&](const std::string& name, SgaEntry) {
            auto key = plan::key(name);

            if (archiveIndex.count(key)) {
                duplicates.insert(std::move(key));
            }
        });
        requireValid(guard.valid());
    }

    collectArchiveProbes();
}

void ResourceSource::collectArchiveProbes() {
    // Pick distinct paths exclusive to a single mod archive in this profile.
    // A loose override is checked again by the owner at the point of use.
    exclusivePaths.resize(archives.size());

    for (const auto& [key, entry] : archiveIndex) {
        if (!entry.rawSize || duplicates.count(key)) {
            continue;
        }

        auto& paths = exclusivePaths[entry.archive];

        for (auto& path : paths) {
            if (path.empty()) {
                path = key;
                break;
            }
        }
    }
}

// An uncertain lookup also prevents serving bytes from an archive.
bool ResourceSource::hasLooseOverride(const std::string& key, std::size_t firstVolume) const {
    vfs::Size stamp[4]{};

    for (std::size_t index = firstVolume; index < loose.size(); ++index) {
        if (loose[index]->stamp(key, stamp) != vfs::Status::missing) {
            return true;
        }
    }

    return false;
}

bool ResourceSource::valid() const {
    for (auto& volume : loose) {
        if (!volume->valid()) {
            return false;
        }
    }

    return true;
}

ByteBuffer ResourceSource::read(const std::string& key, std::size_t maxBytes) {
    if (!isSupportedResource(key) || !valid()) {
        return {};
    }

    for (auto& volume : loose) {
        vfs::Blob payload;
        auto status = volume->read(key.c_str(), payload, maxBytes);

        if (status == vfs::Status::missing) {
            continue;
        }

        if (status != vfs::Status::ok) {
            return {};
        }

        ++diskHits;
        auto firstByte = static_cast<const BYTE*>(payload.data.get());

        return ByteBuffer(firstByte, firstByte + payload.size);
    }

    auto found = archiveIndex.find(key);

    if (found == archiveIndex.end() || duplicates.count(key)) {
        return {};
    }

    auto entry = found->second;

    if (entry.rawSize > maxBytes || !archives.at(entry.archive)->valid()) {
        return {};
    }

    auto payload = archives.at(entry.archive)->read(entry);
    ++archiveHits;

    return payload;
}

} // namespace kivren::match::detail
