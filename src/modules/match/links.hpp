// SPDX-License-Identifier: MPL-2.0

#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace kivren::match::plan {

using Bytes = std::string_view;

inline std::string key(std::string_view path) {
    std::string normalized;

    if (path.size() > 250) {
        return {};
    }

    for (unsigned char character : path) {
        if (character < 32 || character >= 127 || strchr(":*?\"<>|%", character)) {
            return {};
        }

        if (character == '/') {
            character = '\\';
        }

        if (character == '\\' && !normalized.empty() && normalized.back() == character) {
            continue;
        }

        normalized += char(character >= 'A' && character <= 'Z' ? character + 32 : character);
    }

    for (std::size_t start = 0;;) {
        auto separator = normalized.find('\\', start);
        auto part = std::string_view(normalized).substr(start, separator - start);

        if (part.empty() || part.back() == '.' || part.back() == ' ' || part.front() == ' ') {
            return {};
        }

        if (separator == std::string::npos) {
            break;
        }

        start = separator + 1;
    }

    return normalized;
}

inline bool suffix(const std::string& path, std::string_view extension) {
    return path.size() > extension.size() &&
           path.compare(path.size() - extension.size(), extension.size(), extension) == 0;
}

struct Links {
    std::vector<std::string> effects;
    std::vector<std::string> audio;

    bool parse(const Bytes& data) {
        if (data.size() < 24 || memcmp(data.data(), "Relic Chunky", 12)) {
            return false;
        }

        return chunks(data, 24, data.size(), 0);
    }

    bool chunks(const Bytes& bytes, std::size_t cursor, std::size_t end, int depth) {
        if (depth > 10) {
            return false;
        }

        auto readWord = [&](std::size_t offset) {
            uint32_t value;
            std::memcpy(&value, bytes.data() + offset, 4);

            return std::size_t(value);
        };

        while (cursor < end) {
            if (end - cursor < 20) {
                return false;
            }

            const auto tag = std::string_view((const char*)bytes.data() + cursor, 8);
            std::size_t payloadOffset = cursor + 20 + readWord(cursor + 16);
            cursor = payloadOffset + readWord(cursor + 12);

            if (cursor > end) {
                return false;
            }

            if (tag.substr(0, 4) == "FOLD" && !chunks(bytes, payloadOffset, cursor, depth + 1)) {
                return false;
            }

            if (tag != "DATAEVNT") {
                continue;
            }

            if (payloadOffset + 4 > cursor) {
                return false;
            }

            std::size_t count = readWord(payloadOffset);
            payloadOffset += 4;
            auto read = [&](std::string& out) {
                if (payloadOffset + 4 > cursor) {
                    return false;
                }

                std::size_t length = readWord(payloadOffset);
                payloadOffset += 4;

                if (length > cursor - payloadOffset) {
                    return false;
                }

                auto literal = std::string_view((const char*)bytes.data() + payloadOffset, length);

                while (!literal.empty() && !literal.back()) {
                    literal.remove_suffix(1);
                }

                out = key(literal);
                payloadOffset += length;

                return true;
            };

            for (std::size_t index = 0; index < count; index++) {
                std::string name, path;

                if (!read(name) || !read(path)) {
                    return false;
                }

                if (path.empty()) {
                    continue;
                }

                if (name == "fx") {
                    effects.push_back("art\\fx\\" + path + (suffix(path, ".lua") ? "" : ".lua"));
                }

                if (name == "sound") {
                    audio.push_back("sound\\" + path);
                }

                if (effects.size() + audio.size() > 8192) {
                    return false;
                }
            }

            if (payloadOffset != cursor) {
                return false;
            }
        }

        return true;
    }
};

// Read literal properties only. Never run Lua or evaluate expressions.
template <class F> void textures(Bytes bytes, F emit) {
    std::string_view text((const char*)bytes.data(), bytes.size());
    std::size_t cursor = 0;
    auto skipWhitespace = [&] {
        while (cursor < text.size() && strchr(" \r\n\t", text[cursor])) {
            ++cursor;
        }
    };

    auto token = [&](std::string_view expected) {
        skipWhitespace();

        if (text.substr(cursor, expected.size()) != expected) {
            return false;
        }

        cursor += expected.size();

        return true;
    };

    auto quoted = [&]() -> std::string {
        if (!token("\"")) {
            return {};
        }

        auto closingQuote = text.find('"', cursor);

        if (closingQuote == text.npos) {
            return {};
        }

        auto value = key(text.substr(cursor, closingQuote - cursor));
        cursor = closingQuote + 1;

        return value;
    };

    auto emitStem = [&](std::string value) {
        if (suffix(value, ".dds") || suffix(value, ".tga") || suffix(value, ".rtx")) {
            value.resize(value.size() - 4);
        }

        emit("art\\fx\\" + value);
    };

    // Keep the same search order for both supported Lua property layouts.
    while ((cursor = text.find("name", cursor)) != text.npos) {
        cursor += 4;

        if (!token("=") || quoted() != "texture" || !token(",") || !token("type") || !token("=") ||
            quoted() != "vartype_string" || !token(",") || !token("value") || !token("=")) {
            continue;
        }

        auto texture = quoted();

        if (texture.empty()) {
            continue;
        }

        emitStem(texture);
    }

    cursor = 0;

    while ((cursor = text.find("value", cursor)) != text.npos) {
        cursor += 5;

        if (!token("=")) {
            continue;
        }

        auto texture = quoted();

        if (texture.empty() || !token(",") || !token("type") || !token("=") ||
            quoted() != "vartype_string" || !token(",") || !token("name") || !token("=") ||
            quoted() != "texture") {
            continue;
        }

        emitStem(texture);
    }
}

} // namespace kivren::match::plan
