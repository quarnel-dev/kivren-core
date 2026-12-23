// SPDX-License-Identifier: MPL-2.0

#pragma once

#include "links.hpp"
#include <set>

namespace kivren::match::plan {

// Observe only RGD bytes the activation path has already produced.
// Reject malformed tables before publishing any paths from that file.
struct IconCatalog {
    std::set<std::string> stems;
    std::size_t files = 0;
    std::size_t invalid = 0;

    struct Parser {
        static constexpr std::size_t entryBytes = 12;
        static constexpr uint32_t iconKeyHash = 0x931d540e;
        Bytes bytes;
        std::vector<std::string> names;
        std::size_t remainingEntries = 150000;

        uint32_t readWord(std::size_t offset) const {
            uint32_t value;
            std::memcpy(&value, bytes.data() + offset, 4);

            return value;
        }

        bool table(std::size_t begin, std::size_t end, int depth) {
            if (depth > 40 || begin + 4 > end || end > bytes.size()) {
                return false;
            }

            const std::size_t count = readWord(begin);

            if (count > remainingEntries || count > (end - begin - 4) / entryBytes) {
                return false;
            }

            remainingEntries -= count;
            const std::size_t data = begin + 4 + 12 * count;

            for (std::size_t index = 0; index < count; ++index) {
                const auto entryOffset = begin + 4 + index * entryBytes;
                const auto valueStart = data + readWord(entryOffset + 8);
                const auto valueEnd = index + 1 < count ? data + readWord(entryOffset + 20) : end;

                if (valueStart > valueEnd || valueEnd > end) {
                    return false;
                }

                const auto type = readWord(entryOffset + 4);

                if (type == 100 || type == 101) {
                    if (!table(valueStart, valueEnd, depth + 1)) {
                        return false;
                    }
                } else if (type == 3 && readWord(entryOffset) == iconKeyHash &&
                           valueEnd - valueStart <= 256) {
                    auto name = bytes.substr(valueStart, valueEnd - valueStart);
                    auto iconKey = key(name.substr(0, name.find('\0')));

                    if (!iconKey.empty() && iconKey.size() < 200 &&
                        iconKey.find('~') == iconKey.npos) {
                        if (names.size() >= 256) {
                            return false;
                        }

                        names.push_back(std::move(iconKey));
                    }
                }
            }

            return true;
        }

        bool run() {
            if (bytes.size() < 56 || bytes.substr(0, 12) != "Relic Chunky" ||
                bytes.substr(24, 8) != "DATAAEGD") {
                return false;
            }

            std::size_t tableOffset = 52ull + readWord(40);

            return tableOffset + 4 <= bytes.size() &&
                   table(tableOffset, tableOffset + readWord(tableOffset - 4), 0);
        }
    };

    void ingest(const std::string& path, Bytes bytes) {
        if (files >= 32000 || stems.size() >= 4096 || bytes.size() > (16u << 20)) {
            return;
        }

        if (path.rfind("attrib\\ebps\\", 0) && path.rfind("attrib\\sbps\\", 0)) {
            return;
        }

        ++files;
        Parser parser{bytes};

        if (!parser.run()) {
            ++invalid;

            return;
        }

        for (auto& iconKey : parser.names) {
            if (stems.size() < 4096) {
                stems.insert(std::move(iconKey));
            }
        }
    }
};

} // namespace kivren::match::plan
