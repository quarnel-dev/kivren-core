// SPDX-License-Identifier: MPL-2.0

#define NOMINMAX
#include <windows.h>
#include "sgaArchive.hpp"
#include "zlibBindings.hpp"

namespace kivren::vfs {

namespace {

using Unzip = int (*)(BYTE*, std::size_t*, const BYTE*, std::size_t);

Unzip resolveDecoder() noexcept {
    return reinterpret_cast<Unzip>(
        GetProcAddress(GetModuleHandleW(zlibBindings::moduleName), zlibBindings::expand));
}

uint32_t crc(const ByteBuffer& bytes) {
    using Fast = uint32_t (*)(uint32_t, const BYTE*, uint32_t);
    static const auto fast = reinterpret_cast<Fast>(
        GetProcAddress(GetModuleHandleW(zlibBindings::moduleName), zlibBindings::checksum));
    if (fast && bytes.size() <= UINT32_MAX) {
        return fast(0, bytes.data(), uint32_t(bytes.size()));
    }

    static const auto table = []() {
        std::array<uint32_t, 256> entries{};

        for (unsigned i = 0; i < 256; i++) {
            unsigned checksum = i;

            for (int j = 0; j < 8; j++) {
                checksum = (checksum >> 1) ^ ((checksum & 1) ? 0xedb88320u : 0);
            }

            entries[i] = checksum;
        }

        return entries;
    }();
    uint32_t checksum = ~0u;

    for (auto byte : bytes) {
        checksum = (checksum >> 8) ^ table[(checksum ^ byte) & 255];
    }

    return ~checksum;
}

} // namespace

bool SgaArchive::decoderAvailable() noexcept {
    return resolveDecoder() != nullptr;
}

ByteBuffer SgaArchive::get(uint64_t offset, std::size_t size) {
    requireValid(offset <= length && size <= length - offset);
    ByteBuffer data(size);
    stream.clear();
    stream.seekg(offset);
    requireValid(stream.read((char*)data.data(), size));

    return data;
}

uint32_t SgaArchive::readField(const ByteBuffer& bytes, std::size_t offset, std::size_t width) {
    uint32_t value = 0;
    requireValid(offset <= bytes.size() && width <= 4 && width <= bytes.size() - offset);
    std::memcpy(&value, bytes.data() + offset, width);

    return value;
}

SgaArchive::SgaArchive(fs::path path)
    : stream(path, std::ios::binary), length(fs::file_size(path)), location(path),
      modified(fs::last_write_time(path)) {
    requireValid(bool(stream));
}

bool SgaArchive::valid() const {
    return fs::file_size(location) == length && fs::last_write_time(location) == modified;
}

void SgaArchive::index(std::size_t id,
                       const std::function<void(const std::string&, SgaEntry)>& emit) {
    auto header = get(0, 180);
    requireValid(!memcmp(header.data(), "_ARCHIVE", 8) && readField(header, 8) == 2);
    uint64_t dataOffset = readField(header, 176), directorySize = readField(header, 172);
    requireValid(directorySize <= 32 * 1024 * 1024 && dataOffset >= 180 + directorySize &&
                 dataOffset <= length);
    auto directory = get(180, directorySize);
    std::size_t folderTable = readField(directory, 6), fileTable = readField(directory, 12),
                stringTable = readField(directory, 18), fileCount = readField(directory, 16, 2),
                folderCount = readField(directory, 10, 2);
    requireValid(readField(directory, 4, 2) == 1 &&
                 folderTable + 12 * folderCount <= directorySize &&
                 fileTable + 20 * fileCount <= directorySize && stringTable <= directorySize);
    auto readName = [&](std::size_t relativeOffset) {
        auto nameOffset = stringTable + relativeOffset;
        requireValid(nameOffset < directorySize);
        auto begin = (char*)directory.data() + nameOffset;
        auto terminator = (char*)memchr(begin, 0, directorySize - nameOffset);
        requireValid(terminator);

        return std::string(begin, terminator);
    };

    requireValid(readField(directory, 0) + uint64_t(5) <= directorySize &&
                 _strnicmp((char*)directory.data() + readField(directory, 0), "data", 5) == 0);
    for (std::size_t folderIndex = 0; folderIndex < folderCount; folderIndex++) {
        auto folderOffset = folderTable + 12 * folderIndex;
        auto folder = readName(readField(directory, folderOffset));
        auto fileIndex = readField(directory, folderOffset + 8, 2),
             endIndex = readField(directory, folderOffset + 10, 2);
        requireValid(fileIndex <= endIndex && endIndex <= fileCount);

        for (; fileIndex < endIndex; fileIndex++) {
            auto fileOffset = fileTable + 20 * fileIndex;
            auto key = folder + "\\" + readName(readField(directory, fileOffset));
            SgaEntry entry{id, dataOffset + readField(directory, fileOffset + 8),
                           readField(directory, fileOffset + 12),
                           readField(directory, fileOffset + 16)};
            requireValid(entry.at >= dataOffset + 4 && entry.at <= length &&
                         entry.storedSize <= length - entry.at);
            emit(key, entry);
        }
    }
}

ByteBuffer SgaArchive::decode(SgaEntry entry, const BYTE* packed) {
    ByteBuffer data(entry.rawSize);

    if (entry.storedSize == entry.rawSize) {
        std::memcpy(data.data(), packed + 4, entry.rawSize);
    } else {
        std::size_t decodedSize = entry.rawSize;
        auto decoder = resolveDecoder();
        requireValid(decoder &&
                     decoder(data.data(), &decodedSize, packed + 4, entry.storedSize) == 0 &&
                     decodedSize == entry.rawSize);
    }

    uint32_t expected;
    std::memcpy(&expected, packed, 4);
    requireValid(crc(data) == expected);

    return data;
}

ByteBuffer SgaArchive::read(SgaEntry entry) {
    requireValid(entry.rawSize && entry.rawSize <= 64u << 20 && entry.storedSize &&
                 entry.storedSize <= 65u << 20);
    auto packed = get(entry.at - 4, entry.storedSize + 4);

    return decode(entry, packed.data());
}

} // namespace kivren::vfs
