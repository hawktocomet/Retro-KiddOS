// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MusicArtworkResolver.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {
const std::array<unsigned char, 8> pngSignature{
    0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};

void appendBe32(std::vector<unsigned char>& bytes, std::uint32_t value) {
    bytes.push_back(static_cast<unsigned char>(value >> 24));
    bytes.push_back(static_cast<unsigned char>(value >> 16));
    bytes.push_back(static_cast<unsigned char>(value >> 8));
    bytes.push_back(static_cast<unsigned char>(value));
}

void writeBytes(const fs::path& path,
                const std::vector<unsigned char>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    assert(out.good());
}

std::vector<unsigned char> mp3WithArt() {
    std::vector<unsigned char> payload{0x00}; // ID3 text encoding.
    const std::string mime = "image/png";
    payload.insert(payload.end(), mime.begin(), mime.end());
    payload.push_back(0);
    payload.push_back(3); // Front cover.
    payload.push_back(0); // Empty description.
    payload.insert(payload.end(), pngSignature.begin(), pngSignature.end());

    std::vector<unsigned char> bytes{'I','D','3',3,0,0,0,0,0,
        static_cast<unsigned char>(payload.size() + 10)};
    bytes.insert(bytes.end(), {'A','P','I','C'});
    appendBe32(bytes, static_cast<std::uint32_t>(payload.size()));
    bytes.insert(bytes.end(), {0,0});
    bytes.insert(bytes.end(), payload.begin(), payload.end());
    return bytes;
}

std::vector<unsigned char> flacWithArt() {
    std::vector<unsigned char> block;
    appendBe32(block, 3); // Front cover.
    const std::string mime = "image/png";
    appendBe32(block, static_cast<std::uint32_t>(mime.size()));
    block.insert(block.end(), mime.begin(), mime.end());
    appendBe32(block, 0); // Empty description.
    appendBe32(block, 1); // Width.
    appendBe32(block, 1); // Height.
    appendBe32(block, 24); // Depth.
    appendBe32(block, 0); // Indexed colors.
    appendBe32(block, static_cast<std::uint32_t>(pngSignature.size()));
    block.insert(block.end(), pngSignature.begin(), pngSignature.end());

    std::vector<unsigned char> bytes{'f','L','a','C'};
    bytes.push_back(0x86); // Last metadata block, PICTURE.
    bytes.push_back(static_cast<unsigned char>(block.size() >> 16));
    bytes.push_back(static_cast<unsigned char>(block.size() >> 8));
    bytes.push_back(static_cast<unsigned char>(block.size()));
    bytes.insert(bytes.end(), block.begin(), block.end());
    return bytes;
}

bool startsWithPng(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::array<unsigned char, 8> signature{};
    return static_cast<bool>(in.read(
        reinterpret_cast<char*>(signature.data()), signature.size())) &&
        signature == pngSignature;
}
}

int main() {
    std::string temporary = "/tmp/kiddos-music-art-XXXXXX";
    char* root = mkdtemp(temporary.data());
    assert(root);
    const fs::path directory(root);
    const fs::path cache = directory / "cache";
    const fs::path audio = directory / "song.mp3";
    writeBytes(audio, mp3WithArt());
    const fs::path explicitArt = audio.string() + ".cover.png";
    writeBytes(explicitArt, std::vector<unsigned char>{1,2,3});

    MusicTrack track{"Song", audio.string()};
    assert(KiddosServices::resolveMusicTrackArtwork(
        track, "playlist.jpg", cache) == explicitArt.string());
    fs::remove(explicitArt);
    const std::string embedded = KiddosServices::resolveMusicTrackArtwork(
        track, "playlist.jpg", cache);
    assert(embedded != "playlist.jpg" && startsWithPng(embedded));
    assert(KiddosServices::resolveMusicTrackArtwork(
        track, "playlist.jpg", cache) == embedded);

    const fs::path flac = directory / "song.flac";
    writeBytes(flac, flacWithArt());
    MusicTrack flacTrack{"FLAC Song", flac.string()};
    const std::string flacArt = KiddosServices::resolveMusicTrackArtwork(
        flacTrack, "fallback.jpg", cache);
    assert(flacArt != "fallback.jpg" && startsWithPng(flacArt));

    const fs::path plainAudio = directory / "plain.wav";
    writeBytes(plainAudio, std::vector<unsigned char>{1,2,3,4});
    MusicTrack plainTrack{"Plain", plainAudio.string()};
    assert(KiddosServices::resolveMusicTrackArtwork(
        plainTrack, "playlist-cover.jpg", cache) == "playlist-cover.jpg");

    fs::remove_all(directory);
}
