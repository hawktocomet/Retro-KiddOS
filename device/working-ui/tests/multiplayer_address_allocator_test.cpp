// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/PlayerAddressAllocator.hpp"

#include <cstdio>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

void testSequentialAssignments() {
    PlayerAddressAllocator allocator;

    const auto first = allocator.acquire("client-a");
    const auto second = allocator.acquire("client-b");
    const auto third = allocator.acquire("client-c");

    check(first && first->playerNumber == 2 &&
              first->address == "10.0.0.2",
          "first client receives Player 2 address");
    check(second && second->playerNumber == 3 &&
              second->address == "10.0.0.3",
          "second client receives Player 3 address");
    check(third && third->playerNumber == 4 &&
              third->address == "10.0.0.4",
          "third client receives Player 4 address");
}

void testExistingLease() {
    PlayerAddressAllocator allocator;

    const auto first = allocator.acquire("client-a");
    const auto repeated = allocator.acquire("client-a");

    check(first && repeated &&
              first->playerNumber == repeated->playerNumber &&
              first->address == repeated->address,
          "reconnecting client retains its existing lease");
    check(allocator.activeLeases() == 1,
          "repeated request does not create another lease");
}

void testReleaseAndReuse() {
    PlayerAddressAllocator allocator;

    allocator.acquire("client-a");
    allocator.acquire("client-b");

    check(allocator.release("client-a"),
          "connected client lease can be released");

    const auto next = allocator.acquire("client-c");
    check(next && next->playerNumber == 2 &&
              next->address == "10.0.0.2",
          "released player slot is reused");
    check(!allocator.release("unknown"),
          "unknown client cannot release another lease");
}

void testInvalidClient() {
    PlayerAddressAllocator allocator;

    check(!allocator.acquire(""),
          "empty client identity is rejected");
    check(allocator.activeLeases() == 0,
          "invalid request does not create a lease");
}

} // namespace

int main() {
    testSequentialAssignments();
    testExistingLease();
    testReleaseAndReuse();
    testInvalidClient();

    return failures == 0 ? 0 : 1;
}
