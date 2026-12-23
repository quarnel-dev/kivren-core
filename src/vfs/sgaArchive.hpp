// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <filesystem>
#include <fstream>
#include <functional>
#include <stdexcept>
#include <vector>
#include <cstdint>
#include <array>
#include <cstring>

namespace kivren::vfs {

namespace fs = std::filesystem;
using ByteBuffer = std::vector<unsigned char>;

template <class T> void requireValid(const T& value) {
    if (!value) {
        throw std::runtime_error("Invalid resource or incomplete I/O");
    }
}

// SGA v2 offsets point to compressed bytes. The preceding four bytes hold the CRC.
struct SgaEntry {
    std::size_t archive;
    uint64_t at;
    uint32_t storedSize, rawSize;
};

// An archive owns a single cursor. Background readers open their own instance.
class SgaArchive {
  private:
    std::ifstream stream;
    static uint32_t readField(const ByteBuffer& bytes, std::size_t offset, std::size_t width = 4);

  public:
    static bool decoderAvailable() noexcept;

    uint64_t length;
    fs::path location;
    fs::file_time_type modified;
    ByteBuffer get(uint64_t p, std::size_t n);
    explicit SgaArchive(fs::path p);
    bool valid() const;
    void index(std::size_t id, const std::function<void(const std::string&, SgaEntry)>& emit);
    static ByteBuffer decode(SgaEntry entry, const unsigned char* packed);
    ByteBuffer read(SgaEntry entry);
};

} // namespace kivren::vfs
