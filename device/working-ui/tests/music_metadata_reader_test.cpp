// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet
#include "../services/MusicMetadataReader.hpp"

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

namespace {
void addFrame(std::vector<unsigned char>& tag, const std::string& id,
              const std::string& value) {
    const std::size_t size = value.size() + 1;
    tag.insert(tag.end(), id.begin(), id.end());
    tag.push_back(static_cast<unsigned char>((size >> 24) & 0xff));
    tag.push_back(static_cast<unsigned char>((size >> 16) & 0xff));
    tag.push_back(static_cast<unsigned char>((size >> 8) & 0xff));
    tag.push_back(static_cast<unsigned char>(size & 0xff));
    tag.push_back(0); tag.push_back(0);
    tag.push_back(0);
    tag.insert(tag.end(), value.begin(), value.end());
}

void addSynchsafe(std::vector<unsigned char>& bytes, std::size_t value) {
    bytes.push_back(static_cast<unsigned char>((value >> 21) & 0x7f));
    bytes.push_back(static_cast<unsigned char>((value >> 14) & 0x7f));
    bytes.push_back(static_cast<unsigned char>((value >> 7) & 0x7f));
    bytes.push_back(static_cast<unsigned char>(value & 0x7f));
}
}

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char* what) {
        if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
        else std::printf("PASS: %s\n", what);
    };

    std::vector<unsigned char> frames;
    addFrame(frames, "TIT2", "Monkeys Spinning Monkeys");
    addFrame(frames, "TPE1", "Kevin MacLeod");
    std::vector<unsigned char> v23{'I','D','3',3,0,0};
    addSynchsafe(v23, frames.size());
    v23.insert(v23.end(), frames.begin(), frames.end());
    const std::string mp3 = "/tmp/kiddos-metadata-reader-test.mp3";
    { std::ofstream out(mp3, std::ios::binary); out.write(
        reinterpret_cast<const char*>(v23.data()), v23.size()); }
    auto metadata = KiddosServices::readMusicMetadata(mp3);
    check(metadata.title == "Monkeys Spinning Monkeys" &&
              metadata.artist == "Kevin MacLeod",
          "reads MP3 ID3v2 title and artist");

    std::vector<unsigned char> oldFrames;
    auto addOldFrame = [&](const char* id, const std::string& value) {
        const std::size_t size = value.size() + 1;
        oldFrames.insert(oldFrames.end(), id, id + 3);
        oldFrames.push_back((size >> 16) & 0xff);
        oldFrames.push_back((size >> 8) & 0xff);
        oldFrames.push_back(size & 0xff);
        oldFrames.push_back(0);
        oldFrames.insert(oldFrames.end(), value.begin(), value.end());
    };
    addOldFrame("TT2", "Old title");
    addOldFrame("TP1", "Old artist");
    std::vector<unsigned char> v22{'I','D','3',2,0,0};
    addSynchsafe(v22, oldFrames.size());
    v22.insert(v22.end(), oldFrames.begin(), oldFrames.end());
    { std::ofstream out(mp3, std::ios::binary | std::ios::trunc); out.write(
        reinterpret_cast<const char*>(v22.data()), v22.size()); }
    metadata = KiddosServices::readMusicMetadata(mp3);
    check(metadata.title == "Old title" && metadata.artist == "Old artist",
          "reads legacy ID3v2.2 frames");

    const std::string ogg = "/tmp/kiddos-metadata-reader-test.ogg";
    { std::ofstream out(ogg, std::ios::binary);
      const char comments[] = "OggS\0TITLE=Vorbis title\0ARTIST=Vorbis artist\0";
      out.write(comments, sizeof(comments) - 1); }
    metadata = KiddosServices::readMusicMetadata(ogg);
    check(metadata.title == "Vorbis title" && metadata.artist == "Vorbis artist",
          "reads Vorbis comments used by Ogg and FLAC tracks");

    { std::ofstream out(ogg, std::ios::binary | std::ios::trunc); out << "OggS"; }
    metadata = KiddosServices::readMusicMetadata(ogg);
    check(metadata.title.empty() && metadata.artist.empty(),
          "missing embedded metadata is reported empty for UI fallbacks");
    std::remove(mp3.c_str());
    std::remove(ogg.c_str());
    return failures ? 1 : 0;
}
