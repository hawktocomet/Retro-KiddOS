// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MultiplayerLauncher.hpp"

#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <netinet/in.h>
#include <sstream>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

void testOverrideConfig() {
    const std::string cfg = buildNetplayOverrideConfig();
    check(cfg.find("run_ahead_enabled = \"false\"") != std::string::npos,
          "override disables run-ahead");
    check(cfg.find("rewind_enable = \"false\"") != std::string::npos,
          "override disables rewind");
    check(cfg.find("savestate_auto_load = \"false\"") != std::string::npos,
          "override disables savestate auto-load");
    check(cfg.find("netplay_client_swap_input = \"true\"") !=
              std::string::npos,
          "client maps its local Player 1 controls to its assigned netplay slot");
    check(cfg.find("netplay_use_mitm_server = \"false\"") != std::string::npos,
          "override disables MITM relay");
    check(cfg.find("netplay_nat_traversal = \"false\"") != std::string::npos,
          "override disables NAT traversal");
    check(cfg.find("netplay_public_announce = \"false\"") != std::string::npos,
          "override disables public lobby announce");
    check(cfg.find("netplay_input_latency_frames_min = \"3\"") !=
              std::string::npos,
          "override sets minimum input latency frames to 3");
    check(cfg.find("core_info_savestate_bypass = \"true\"") !=
              std::string::npos,
          "override enables core info savestate bypass");
    check(cfg.find("netplay_check_frames = \"0\"") != std::string::npos,
          "override disables periodic netplay check frames");
    check(cfg.find("libretro_info_path = \"/tmp/cores\"") != std::string::npos,
          "override sets libretro info path");
    check(cfg.find("\\n") == std::string::npos,
          "override does not contain escaped literal backslash-n");
}

void testWriteOverrideFile() {
    char dirTemplate[] = "/tmp/kiddos-launcher-test-XXXXXX";
    char* dir = mkdtemp(dirTemplate);
    check(dir != nullptr, "creates temp directory for override file");
    if (!dir) return;

    const std::string path = std::string(dir) + "/kiddos_netplay.cfg";
    check(writeNetplayOverrideFile(path),
          "writes isolated netplay override file");

    struct stat st {};
    check(stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600,
          "override file uses restrictive 0600 permissions");

    std::ifstream in(path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    check(buffer.str() == buildNetplayOverrideConfig(),
          "written override file matches expected contents");

    unlink(path.c_str());
    rmdir(dir);
}

void testLaunchArguments() {
    const GameDefinition game{
        "sailormn",
        "Sailor Moon",
        "arcade",
        "/storage/roms/arcade/sailormn.zip",
        "/usr/lib/libretro/fbneo_libretro.so"
    };

    const auto containsPair = [](const std::vector<std::string>& args,
                                 const std::string& flag,
                                 const std::string& value) {
        for (std::size_t i = 0; i + 1 < args.size(); ++i) {
            if (args[i] == flag && args[i + 1] == value)
                return true;
        }
        return false;
    };
    const auto containsFlag = [](const std::vector<std::string>& args,
                                 const std::string& flag) {
        for (const auto& arg : args) {
            if (arg == flag) return true;
        }
        return false;
    };

    const auto hostArgs =
        buildLaunchArguments(game, true, "10.0.0.1", NetplayOverridePath);
    check(containsPair(hostArgs, "--appendconfig", "/tmp/kiddos_netplay.cfg"),
          "host passes isolated /tmp/kiddos_netplay.cfg");
    check(containsFlag(hostArgs, "--host"), "host passes --host");
    check(!containsFlag(hostArgs, "--connect"), "host omits --connect");
    check(containsPair(hostArgs, "--port", "55435"),
          "host passes port 55435");

    const auto clientArgs =
        buildLaunchArguments(game, false, "10.0.0.1", NetplayOverridePath);
    check(containsPair(clientArgs, "--appendconfig", "/tmp/kiddos_netplay.cfg"),
          "client passes isolated /tmp/kiddos_netplay.cfg");
    check(containsPair(clientArgs, "--connect", "10.0.0.1"),
          "client passes --connect host IP");
    check(!containsFlag(clientArgs, "--host"), "client omits --host");
    check(containsPair(clientArgs, "--port", "55435"),
          "client passes port 55435");
}

void testProcNetTcpParsing() {
    std::istringstream established(
        "  sl  local_address rem_address   st\n"
        "   0: 00000000:D88B 00000000:0000 01 00000000:00000000\n");
    check(!hasListeningPortInProcNetTcp(established, 55435),
          "ignores non-listening TCP socket states");

    std::istringstream listeningV4(
        "  sl  local_address rem_address   st\n"
        "   0: 00000000:D88B 00000000:0000 0A 00000000:00000000\n");
    check(hasListeningPortInProcNetTcp(listeningV4, 55435),
          "detects IPv4 listening socket on port 55435");

    std::istringstream listeningV6Lower(
        "  sl  local_address rem_address   st\n"
        "   0: 00000000000000000000000000000000:d88b "
        "00000000000000000000000000000000:0000 0a 00000000:00000000\n");
    check(hasListeningPortInProcNetTcp(listeningV6Lower, 55435),
          "detects IPv6 listening socket on port 55435");
}

void testWaitForTcpPortReady() {
    const int listener = socket(AF_INET, SOCK_STREAM, 0);
    check(listener >= 0, "creates loopback probe socket");
    if (listener < 0) return;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(0);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        check(false, "binds loopback probe socket");
        close(listener);
        return;
    }

    socklen_t len = sizeof(addr);
    getsockname(listener, reinterpret_cast<sockaddr*>(&addr), &len);
    const std::uint16_t port = ntohs(addr.sin_port);

    check(!waitForTcpPortReady(
              "127.0.0.1", port, std::chrono::milliseconds(150)),
          "waitForTcpPortReady times out before listen()");

    std::thread serverThread([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(80));
        listen(listener, 4);
    });

    check(waitForTcpPortReady(
              "127.0.0.1", port, std::chrono::milliseconds(1500)),
          "waitForTcpPortReady succeeds once TCP listener starts");

    serverThread.join();
    close(listener);
}

} // namespace

int main() {
    testOverrideConfig();
    testWriteOverrideFile();
    testLaunchArguments();
    testProcNetTcpParsing();
    testWaitForTcpPortReady();

    return failures == 0 ? 0 : 1;
}
