// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MultiplayerCatalog.hpp"

#include <cctype>
#include <cstdio>
#include <string>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

const std::string ROM_HASH =
    "d3d8ad85cf62fffc7fe050a24848be9b6fcb9e15004bff7b0177d65eab0dcdd1";

const std::string CORE_HASH =
    "323d19960a296c8783572aeeac52236db72180e245d5382ca292f1f62fbb8c09";

DeviceInventory device(
    const std::string& id,
    const std::string& romHash = ROM_HASH,
    const std::string& coreHash = CORE_HASH) {
    return {id, {{"sailormn", romHash, coreHash}}};
}

void testCatalog() {
    const auto& games = catalog();
    check(games.size() == 1, "catalog contains one multiplayer game");
    check(games.front().id == "sailormn", "catalog identifies Sailor Moon");
    check(games.front().romPath == "/storage/roms/arcade/sailormn.zip",
          "catalog uses the Sailor Moon ROM path");
    check(games.front().corePath == "/usr/lib/libretro/fbneo_libretro.so",
          "catalog uses the FBNeo core path");
}

void testSingleDevice() {
    check(resolveSharedGames({device("blue")}).size() == 1,
          "single device resolves its installed game");
}

void testTwoDevices() {
    check(resolveSharedGames({device("blue"), device("purple")}).size() == 1,
          "two devices resolve a matching shared game");
}

void testThreeDevices() {
    check(resolveSharedGames({
        device("blue"), device("green"), device("purple")
    }).size() == 1, "three devices resolve a matching shared game");
}

void testMissingGame() {
    auto other = device("other");
    other.games.clear();
    check(resolveSharedGames({device("blue"), other}).empty(),
          "game missing from one device is rejected");
}

void testDifferentRom() {
    check(resolveSharedGames({
        device("blue"), device("other", "different-rom", CORE_HASH)
    }).empty(), "different ROM fingerprints are rejected");
}

void testDifferentCore() {
    check(resolveSharedGames({
        device("blue"), device("other", ROM_HASH, "different-core")
    }).empty(), "different core fingerprints are rejected");
}

void testCaseInsensitiveHashes() {
    auto other = device("other");
    for (char& c : other.games.front().romSha256) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    check(resolveSharedGames({device("blue"), other}).size() == 1,
          "SHA256 fingerprints are compared case-insensitively");
}

void testEmptyParticipants() {
    check(resolveSharedGames({}).empty(),
          "empty participant list resolves no games");
}

void testDuplicateDevice() {
    check(resolveSharedGames({device("blue"), device("blue")}).empty(),
          "duplicate device IDs are rejected");
}

void testDuplicateGame() {
    auto other = device("other");
    other.games.push_back(other.games.front());
    check(resolveSharedGames({device("blue"), other}).empty(),
          "duplicate game entries are rejected");
}

void testMissingFingerprint() {
    check(resolveSharedGames({
        device("blue"), device("other", "", CORE_HASH)
    }).empty(), "missing ROM fingerprint is rejected");
}

} // namespace

int main() {
    testCatalog();
    testSingleDevice();
    testTwoDevices();
    testThreeDevices();
    testMissingGame();
    testDifferentRom();
    testDifferentCore();
    testCaseInsensitiveHashes();
    testEmptyParticipants();
    testDuplicateDevice();
    testDuplicateGame();
    testMissingFingerprint();

    return failures == 0 ? 0 : 1;
}
