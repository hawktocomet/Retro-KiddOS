// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MusicMetadataReader.hpp"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace KiddosServices {
namespace {

std::uint32_t synchsafe(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0] & 0x7f) << 21) |
           (static_cast<std::uint32_t>(p[1] & 0x7f) << 14) |
           (static_cast<std::uint32_t>(p[2] & 0x7f) << 7) |
           static_cast<std::uint32_t>(p[3] & 0x7f);
}

void appendUtf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7f) out.push_back(static_cast<char>(cp));
    else if (cp <= 0x7ff) {
        out.push_back(static_cast<char>(0xc0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else if (cp <= 0xffff) {
        out.push_back(static_cast<char>(0xe0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    } else {
        out.push_back(static_cast<char>(0xf0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3f)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3f)));
    }
}

std::string decodeText(const unsigned char* bytes, std::size_t length) {
    if (!length) return {};
    const unsigned encoding = bytes[0];
    ++bytes;
    --length;
    std::string out;
    if (encoding == 1 || encoding == 2) {
        bool little = encoding == 1;
        if (length >= 2 && bytes[0] == 0xff && bytes[1] == 0xfe) {
            little = true; bytes += 2; length -= 2;
        } else if (length >= 2 && bytes[0] == 0xfe && bytes[1] == 0xff) {
            little = false; bytes += 2; length -= 2;
        }
        for (std::size_t i = 0; i + 1 < length; i += 2) {
            std::uint32_t cp = little
                ? static_cast<std::uint32_t>(bytes[i] | (bytes[i + 1] << 8))
                : static_cast<std::uint32_t>((bytes[i] << 8) | bytes[i + 1]);
            if (!cp) break;
            if (cp >= 0xd800 && cp <= 0xdbff && i + 3 < length) {
                const std::uint32_t low = little
                    ? static_cast<std::uint32_t>(bytes[i + 2] | (bytes[i + 3] << 8))
                    : static_cast<std::uint32_t>((bytes[i + 2] << 8) | bytes[i + 3]);
                if (low >= 0xdc00 && low <= 0xdfff) {
                    cp = 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
                    i += 2;
                }
            }
            appendUtf8(out, cp);
        }
    } else if (encoding == 0) {
        while (length && (bytes[length - 1] == 0 || bytes[length - 1] == ' '))
            --length;
        for (std::size_t i = 0; i < length && bytes[i]; ++i)
            appendUtf8(out, bytes[i]);
    } else {
        std::size_t n = 0;
        while (n < length && bytes[n]) ++n;
        while (n && bytes[n - 1] == ' ') --n;
        out.assign(reinterpret_cast<const char*>(bytes), n);
    }
    return out;
}

std::string lower(std::string value) {
    for (char& c : value) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    return value;
}

void setComment(MusicMetadata& metadata, const std::string& key,
                const std::string& value) {
    const std::string k = lower(key);
    if (k == "title" && metadata.title.empty()) metadata.title = value;
    if (k == "artist" && metadata.artist.empty()) metadata.artist = value;
}

void parseVorbisComments(MusicMetadata& metadata,
                         const std::vector<unsigned char>& bytes) {
    // Vorbis comments are ASCII key/value pairs even when stored in Ogg pages.
    const std::string blob(bytes.begin(), bytes.end());
    for (const char* key : {"TITLE=", "title=", "ARTIST=", "artist="}) {
        const std::size_t at = blob.find(key);
        if (at == std::string::npos) continue;
        std::size_t end = blob.find('\0', at + std::char_traits<char>::length(key));
        if (end == std::string::npos) end = blob.find('\n', at + std::char_traits<char>::length(key));
        if (end == std::string::npos) end = blob.size();
        const std::size_t keyLength = std::char_traits<char>::length(key) - 1;
        setComment(metadata, std::string(key, keyLength),
            blob.substr(at + keyLength + 1, end - at - keyLength - 1));
    }
}

void parseId3(MusicMetadata& metadata,
              const std::vector<unsigned char>& bytes) {
    if (bytes.size() < 10 || bytes[0] != 'I' || bytes[1] != 'D' || bytes[2] != '3')
        return;
    const int version = bytes[3];
    std::size_t at = 10;
    const std::size_t limit = std::min(bytes.size(), at + synchsafe(bytes.data() + 6));
    while (at + (version == 2 ? 6u : 10u) <= limit) {
        const std::size_t header = version == 2 ? 6 : 10;
        std::string id(reinterpret_cast<const char*>(bytes.data() + at), version == 2 ? 3 : 4);
        if (id[0] == 0) break;
        std::uint32_t size = 0;
        if (version == 2) {
            size = (bytes[at + 3] << 16) | (bytes[at + 4] << 8) | bytes[at + 5];
        } else if (version == 4) {
            size = synchsafe(bytes.data() + at + 4);
        } else {
            size = (bytes[at + 4] << 24) | (bytes[at + 5] << 16) |
                   (bytes[at + 6] << 8) | bytes[at + 7];
        }
        at += header;
        if (size > limit - at) break;
        if ((id == "TIT2" || id == "TT2") && metadata.title.empty())
            metadata.title = decodeText(bytes.data() + at, size);
        else if ((id == "TPE1" || id == "TP1") && metadata.artist.empty())
            metadata.artist = decodeText(bytes.data() + at, size);
        at += size;
        if (!metadata.title.empty() && !metadata.artist.empty()) break;
    }
}

void parseMp4Atoms(MusicMetadata& metadata,
                   const std::vector<unsigned char>& bytes) {
    auto readU32 = [&](std::size_t off) -> std::uint32_t {
        return (static_cast<std::uint32_t>(bytes[off]) << 24) |
               (static_cast<std::uint32_t>(bytes[off + 1]) << 16) |
               (static_cast<std::uint32_t>(bytes[off + 2]) << 8) |
               static_cast<std::uint32_t>(bytes[off + 3]);
    };
    const unsigned char tags[2][4] = {{0xa9, 'n', 'a', 'm'}, {0xa9, 'A', 'R', 'T'}};
    for (int t = 0; t < 2; ++t) {
        std::string& dst = (t == 0) ? metadata.title : metadata.artist;
        if (!dst.empty()) continue;
        for (std::size_t i = 4; i + 20 <= bytes.size(); ++i) {
            if (bytes[i] == tags[t][0] &&
                bytes[i + 1] == tags[t][1] &&
                bytes[i + 2] == tags[t][2] &&
                bytes[i + 3] == tags[t][3]) {
                const std::uint32_t boxSize = readU32(i - 4);
                const std::uint32_t dataSize = readU32(i + 4);
                if (boxSize >= 24 && dataSize > 16 &&
                    i + 12 <= bytes.size() &&
                    bytes[i + 8] == 'd' && bytes[i + 9] == 'a' &&
                    bytes[i + 10] == 't' && bytes[i + 11] == 'a' &&
                    i + 4 + dataSize <= bytes.size()) {
                    const std::size_t textOff = i + 20;
                    const std::size_t textLen = (i + 4 + dataSize) - textOff;
                    if (textLen > 0) {
                        dst.assign(reinterpret_cast<const char*>(bytes.data() + textOff), textLen);
                        break;
                    }
                }
            }
        }
    }
}

} // namespace

MusicMetadata readMusicMetadata(const std::string& path) {
    MusicMetadata metadata;
    std::ifstream input(path, std::ios::binary);
    if (!input) return metadata;
    std::vector<unsigned char> bytes(2 * 1024 * 1024);
    input.read(reinterpret_cast<char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    bytes.resize(static_cast<std::size_t>(input.gcount()));
    parseId3(metadata, bytes);
    if (metadata.title.empty() || metadata.artist.empty())
        parseVorbisComments(metadata, bytes);
    if (metadata.title.empty() || metadata.artist.empty())
        parseMp4Atoms(metadata, bytes);
    if (metadata.title.empty() || metadata.artist.empty()) {
        input.clear();
        input.seekg(0, std::ios::end);
        const std::streamoff totalSize = input.tellg();
        if (totalSize > static_cast<std::streamoff>(bytes.size())) {
            const std::size_t tailSize = static_cast<std::size_t>(
                std::min<std::streamoff>(totalSize, 512 * 1024));
            input.seekg(-static_cast<std::streamoff>(tailSize), std::ios::end);
            std::vector<unsigned char> tail(tailSize);
            input.read(reinterpret_cast<char*>(tail.data()),
                       static_cast<std::streamsize>(tail.size()));
            tail.resize(static_cast<std::size_t>(input.gcount()));
            parseMp4Atoms(metadata, tail);
        }
    }

    // ID3v1 is located at EOF, so seek only when newer metadata was incomplete.
    if (metadata.title.empty() || metadata.artist.empty()) {
        input.clear();
        input.seekg(-128, std::ios::end);
        unsigned char tag[128]{};
        if (input.read(reinterpret_cast<char*>(tag), sizeof(tag)) &&
            tag[0] == 'T' && tag[1] == 'A' && tag[2] == 'G') {
            auto legacy = [](const unsigned char* p, std::size_t n) {
                while (n && (p[n - 1] == 0 || p[n - 1] == ' ')) --n;
                return std::string(reinterpret_cast<const char*>(p), n);
            };
            if (metadata.title.empty()) metadata.title = legacy(tag + 3, 30);
            if (metadata.artist.empty()) metadata.artist = legacy(tag + 33, 30);
        }
    }
    return metadata;
}

} // namespace KiddosServices
