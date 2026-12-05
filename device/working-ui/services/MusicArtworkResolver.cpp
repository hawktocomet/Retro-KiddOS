// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MusicArtworkResolver.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>
#include <system_error>
#include <vector>

namespace KiddosServices {
namespace fs = std::filesystem;
namespace {

struct EmbeddedImage {
    std::string extension;
    std::vector<unsigned char> bytes;
};

std::uint32_t readBe32(const unsigned char* data) {
    return (static_cast<std::uint32_t>(data[0]) << 24) |
           (static_cast<std::uint32_t>(data[1]) << 16) |
           (static_cast<std::uint32_t>(data[2]) << 8) |
           static_cast<std::uint32_t>(data[3]);
}

bool readFile(const fs::path& path, std::vector<unsigned char>& bytes) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    input.seekg(0, std::ios::end);
    const auto length = input.tellg();
    if (length <= 0) return false;
    input.seekg(0, std::ios::beg);
    constexpr std::size_t kMetadataLimit = 32 * 1024 * 1024;
    bytes.resize(std::min(static_cast<std::size_t>(length), kMetadataLimit));
    return static_cast<bool>(input.read(
        reinterpret_cast<char*>(bytes.data()),
        static_cast<std::streamsize>(bytes.size())));
}

std::string extensionFor(const unsigned char* data, std::size_t size) {
    static constexpr std::array<unsigned char, 8> png{
        0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    if (size >= png.size() &&
        std::equal(png.begin(), png.end(), data)) return ".png";
    if (size >= 3 && data[0] == 0xff && data[1] == 0xd8 &&
        data[2] == 0xff) return ".jpg";
    return {};
}

bool setImage(EmbeddedImage& image,
              const unsigned char* data, std::size_t size) {
    const std::string extension = extensionFor(data, size);
    if (extension.empty() || size > 16 * 1024 * 1024) return false;
    image.extension = extension;
    image.bytes.assign(data, data + size);
    return true;
}

bool extractMp3Image(const std::vector<unsigned char>& bytes,
                     EmbeddedImage& image) {
    if (bytes.size() < 10 || bytes[0] != 'I' || bytes[1] != 'D' ||
        bytes[2] != '3' || bytes[3] < 3 || bytes[3] > 4 ||
        (bytes[5] & 0x80) != 0)
        return false;
    const std::size_t tagLength =
        (static_cast<std::size_t>(bytes[6] & 0x7f) << 21) |
        (static_cast<std::size_t>(bytes[7] & 0x7f) << 14) |
        (static_cast<std::size_t>(bytes[8] & 0x7f) << 7) |
        static_cast<std::size_t>(bytes[9] & 0x7f);
    std::size_t offset = 10;
    const std::size_t limit = std::min(bytes.size(), offset + tagLength);
    while (offset + 10 <= limit) {
        if (bytes[offset] == 0) break;
        const std::size_t frameSize = bytes[3] == 4
            ? (static_cast<std::size_t>(bytes[offset + 4] & 0x7f) << 21) |
              (static_cast<std::size_t>(bytes[offset + 5] & 0x7f) << 14) |
              (static_cast<std::size_t>(bytes[offset + 6] & 0x7f) << 7) |
              static_cast<std::size_t>(bytes[offset + 7] & 0x7f)
            : readBe32(bytes.data() + offset + 4);
        if (frameSize == 0 || frameSize > limit - offset - 10) break;
        if (bytes[offset] == 'A' && bytes[offset + 1] == 'P' &&
            bytes[offset + 2] == 'I' && bytes[offset + 3] == 'C' &&
            frameSize >= 5) {
            const std::size_t end = offset + 10 + frameSize;
            std::size_t cursor = offset + 11; // Encoding then MIME.
            while (cursor < end && bytes[cursor] != 0) ++cursor;
            if (cursor + 2 >= end) return false;
            ++cursor; // MIME terminator.
            ++cursor; // Picture type.
            const unsigned char encoding = bytes[offset + 10];
            if (encoding == 1 || encoding == 2) {
                while (cursor + 1 < end &&
                       !(bytes[cursor] == 0 && bytes[cursor + 1] == 0))
                    ++cursor;
                if (cursor + 1 >= end) return false;
                cursor += 2;
            } else {
                while (cursor < end && bytes[cursor] != 0) ++cursor;
                if (cursor >= end) return false;
                ++cursor;
            }
            return setImage(image, bytes.data() + cursor, end - cursor);
        }
        offset += 10 + frameSize;
    }
    return false;
}

bool extractFlacImage(const std::vector<unsigned char>& bytes,
                      EmbeddedImage& image) {
    if (bytes.size() < 8 || bytes[0] != 'f' || bytes[1] != 'L' ||
        bytes[2] != 'a' || bytes[3] != 'C') return false;
    std::size_t offset = 4;
    while (offset + 4 <= bytes.size()) {
        const unsigned char header = bytes[offset];
        const std::size_t blockLength =
            (static_cast<std::size_t>(bytes[offset + 1]) << 16) |
            (static_cast<std::size_t>(bytes[offset + 2]) << 8) |
            static_cast<std::size_t>(bytes[offset + 3]);
        offset += 4;
        if (blockLength > bytes.size() - offset) return false;
        if ((header & 0x7f) == 6 && blockLength >= 32) {
            std::size_t cursor = offset;
            const std::size_t end = offset + blockLength;
            cursor += 4; // Picture type.
            if (cursor + 4 > end) return false;
            const std::uint32_t mimeLength = readBe32(bytes.data() + cursor);
            cursor += 4;
            if (mimeLength > end - cursor) return false;
            const std::string mime(
                reinterpret_cast<const char*>(bytes.data() + cursor),
                mimeLength);
            cursor += mimeLength;
            if (cursor + 4 > end) return false;
            const std::uint32_t descriptionLength =
                readBe32(bytes.data() + cursor);
            cursor += 4;
            if (descriptionLength > end - cursor) return false;
            cursor += descriptionLength;
            if (cursor + 20 > end) return false;
            cursor += 16; // Width, height, depth and indexed colors.
            const std::uint32_t dataLength = readBe32(bytes.data() + cursor);
            cursor += 4;
            if (dataLength > end - cursor) return false;
            if (mime == "image/jpeg" || mime == "image/png")
                return setImage(image, bytes.data() + cursor, dataLength);
            return false;
        }
        offset += blockLength;
        if ((header & 0x80) != 0) break;
    }
    return false;
}

std::string stableId(const std::string& value) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (const unsigned char byte : value) {
        hash ^= byte;
        hash *= 1099511628211ULL;
    }
    std::ostringstream result;
    result << std::hex << std::setw(16) << std::setfill('0') << hash;
    return result.str();
}

fs::path defaultCacheDirectory() {
    const char* overridePath = std::getenv("KIDDOS_MUSIC_ARTWORK_CACHE_DIR");
    if (overridePath && *overridePath) return overridePath;
    return "/storage/.config/kiddos/music-artwork";
}

bool cacheEmbeddedImage(const MusicTrack& track, const fs::path& directory,
                        fs::path& cached) {
    const std::string sourceExtension =
        fs::path(track.path).extension().string();
    if (sourceExtension != ".mp3" && sourceExtension != ".MP3" &&
        sourceExtension != ".flac" && sourceExtension != ".FLAC")
        return false;
    std::error_code error;
    const auto size = fs::file_size(track.path, error);
    if (error) return false;
    const auto modified = fs::last_write_time(track.path, error);
    if (error) return false;
    const std::string identity = track.path + ":" + std::to_string(size) +
        ":" + std::to_string(modified.time_since_epoch().count());
    const std::string prefix = stableId(identity);
    for (const char* extension : {".jpg", ".png"}) {
        fs::path candidate = directory / (prefix + extension);
        if (fs::is_regular_file(candidate, error) && !error) {
            cached = std::move(candidate);
            return true;
        }
        error.clear();
    }

    std::vector<unsigned char> source;
    EmbeddedImage image;
    if (!readFile(track.path, source)) return false;
    bool found = false;
    if (sourceExtension == ".mp3" || sourceExtension == ".MP3")
        found = extractMp3Image(source, image);
    else if (sourceExtension == ".flac" || sourceExtension == ".FLAC")
        found = extractFlacImage(source, image);
    if (!found) return false;

    fs::create_directories(directory, error);
    if (error) return false;
    cached = directory / (prefix + image.extension);
    fs::path temporary = cached;
    temporary += ".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output || !output.write(
                reinterpret_cast<const char*>(image.bytes.data()),
                static_cast<std::streamsize>(image.bytes.size()))) {
            output.close();
            fs::remove(temporary, error);
            return false;
        }
    }
    fs::rename(temporary, cached, error);
    if (error) {
        fs::remove(temporary, error);
        return false;
    }
    return true;
}

} // namespace

std::string resolveMusicTrackArtwork(
    const MusicTrack& track, const std::string& playlistArtwork,
    const fs::path& cacheDirectory) {
    if (!track.path.empty()) {
        for (const char* extension : {".cover.jpg", ".cover.png"}) {
            const fs::path sidecar = track.path + extension;
            std::error_code error;
            if (fs::is_regular_file(sidecar, error) && !error)
                return sidecar.string();
        }
        fs::path cached;
        if (cacheEmbeddedImage(track,
                cacheDirectory.empty() ? defaultCacheDirectory()
                                       : cacheDirectory,
                cached))
            return cached.string();
    }
    return playlistArtwork;
}

} // namespace KiddosServices
