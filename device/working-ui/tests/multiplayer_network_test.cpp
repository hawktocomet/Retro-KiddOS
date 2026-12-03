// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "../services/MultiplayerNetwork.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

using namespace KiddosMultiplayer;

namespace {

int failures = 0;

void check(bool condition, const char* description) {
    std::printf("%s: %s\n", condition ? "PASS" : "FAIL", description);
    if (!condition) ++failures;
}

void testHostConfig() {
    const auto config = makeDirectLinkConfig(DirectLinkRole::Host);
    check(config.interfaceName == "p2p0",
          "host uses the p2p0 interface");
    check(config.ssid == "RetroPixelDirect",
          "host uses the direct-link SSID");
    check(config.localAddress == "10.0.0.1",
          "host uses the expected local IP");
    check(config.peerAddress.empty(),
          "host does not assume a single peer IP");
    check(config.wpaConfig.find("mode=2") != std::string::npos,
          "host WPA config enables access point mode");
    check(config.wpaConfig.find("ap_scan=2\nnetwork={") == 0,
          "host WPA config puts AP scan mode before its network block");
    check(config.wpaConfig.find("mode=2") != std::string::npos,
          "host WPA config enables access point mode inside the network block");
    check(config.wpaConfig.find("frequency=2432") != std::string::npos,
          "host shares channel 5 with the concurrent home Wi-Fi radio");
    check(config.wpaConfig.find("proto=RSN") != std::string::npos &&
              config.wpaConfig.find("pairwise=CCMP") != std::string::npos &&
              config.wpaConfig.find("group=CCMP") != std::string::npos,
          "host WPA config matches the validated RSN/CCMP setup");
    check(config.wpaConfig.find("psk=\"12345678\"") != std::string::npos,
          "host WPA config contains the expected passphrase");
}

void testClientConfig() {
    const auto config = makeDirectLinkConfig(DirectLinkRole::Client);
    check(config.interfaceName == "p2p0",
          "client uses the p2p0 interface");
    check(config.localAddress == "10.0.0.254",
          "client uses the temporary registration IP");
    check(config.peerAddress == "10.0.0.1",
          "client uses the expected peer IP");
    check(config.wpaConfig.find("ssid=\"RetroPixelDirect\"") !=
              std::string::npos,
          "client WPA config uses the direct-link SSID");
    check(config.wpaConfig.find("psk=\"12345678\"") !=
              std::string::npos,
          "client WPA config contains the expected passphrase");
    check(config.wpaConfig.find("frequency=2432") != std::string::npos,
          "client scans on the host and home-radio channel");
    check(config.wpaConfig.find("proto=RSN") != std::string::npos &&
              config.wpaConfig.find("pairwise=CCMP") != std::string::npos &&
              config.wpaConfig.find("group=CCMP") != std::string::npos,
          "client WPA config matches the validated RSN/CCMP setup");
    check(config.wpaConfig.find("scan_ssid=1") != std::string::npos,
          "client explicitly scans for the multiplayer SSID");
    check(config.wpaConfig.find("mode=2") == std::string::npos,
          "client WPA config does not enable AP mode");
    check(config.wpaConfig.find("ap_scan=2") == std::string::npos,
          "client WPA config omits AP scan mode");
}

void testClientPeerDetection() {
    check(!clientAssociationSawPeer("No suitable network found"),
          "does not infer a host from a scan with no matching network");
    check(clientAssociationSawPeer("Trying to associate with 02:00:00:00:00:01"),
          "records a discovered host while association is attempted");
    check(clientAssociationSawPeer("BSS: Add new id 0 SSID 'RetroPixelDirect'"),
          "records a visible host beacon before association is attempted");
    check(clientAssociationSawPeer("CTRL-EVENT-ASSOC-REJECT status_code=1"),
          "treats an association rejection as evidence that a host exists");
    check(clientAssociationSawPeer("CTRL-EVENT-CONNECTED - Connection to peer"),
          "treats a completed WPA association as evidence that a host exists");
}

void testProvisionalAddresses() {
    const std::string blue =
        provisionalClientAddress("54:e4:bd:cc:b3:8b");
    const std::string purple =
        provisionalClientAddress("54:e4:bd:cc:b3:a1");
    check(!blue.empty() && !purple.empty() && blue != purple,
          "joining devices receive distinct provisional addresses");
    check(blue.rfind("10.0.0.", 0) == 0 && purple.rfind("10.0.0.", 0) == 0,
          "provisional addresses stay on the direct-link subnet");
    check(provisionalClientAddress("invalid").empty(),
          "rejects malformed provisional-address identities");
}


std::string makeTempFile(const std::string& directory,
                         const char* prefix) {
    std::string path = directory + "/" + prefix + "-XXXXXX";
    std::vector<char> buffer(path.begin(), path.end());
    buffer.push_back('\0');

    int fd = mkstemp(buffer.data());
    if (fd < 0) return {};

    close(fd);
    return buffer.data();
}

void testExitedSupplicantCleanup() {
    char directoryTemplate[] = "/tmp/kiddos-network-test-XXXXXX";
    char* directory = mkdtemp(directoryTemplate);
    check(directory != nullptr, "creates isolated cleanup test directory");
    if (!directory) return;

    const std::string dir(directory);
    const std::string ipLog = dir + "/ip.log";
    const std::string fakeIp = dir + "/ip";

    {
        std::ofstream script(fakeIp);
        script << "#!/bin/sh\n"
                  "printf '%s\\n' \"$*\" >> \"$KIDDOS_IP_LOG\"\n"
                  "exit 0\n";
    }

    chmod(fakeIp.c_str(), 0700);

    const char* oldPathValue = std::getenv("PATH");
    const std::string oldPath = oldPathValue ? oldPathValue : "";
    setenv("PATH", dir.c_str(), 1);
    setenv("KIDDOS_IP_LOG", ipLog.c_str(), 1);

    DirectLinkSession session;
    session.processId = static_cast<int>(fork());

    if (session.processId == 0)
        _exit(0);

    if (session.processId < 0) {
        check(false, "creates exited supplicant test process");
        setenv("PATH", oldPath.c_str(), 1);
        unlink(fakeIp.c_str());
        rmdir(dir.c_str());
        return;
    }

    const pid_t child = static_cast<pid_t>(session.processId);
    siginfo_t info{};

    for (int i = 0; i < 100; ++i) {
        if (waitid(P_PID, static_cast<id_t>(child), &info,
                   WEXITED | WNOHANG | WNOWAIT) == 0 &&
            info.si_pid == child)
            break;
        usleep(10000);
    }

    session.configPath = makeTempFile(dir, "config");
    session.logPath = makeTempFile(dir, "supplicant");
    const std::string configPath = session.configPath;
    const std::string logPath = session.logPath;
    session.localAddress = "10.0.0.1";
    session.interfaceName = "p2p0";
    session.interfaceWasUp = false;
    session.active = true;

    check(!configPath.empty() && !logPath.empty(),
          "creates temporary session files");

    const bool ready = directLinkIsReady(session);
    check(!ready, "reports an exited supplicant as not ready");
    check(!session.active && session.processId == -1,
          "resets stale session state");
    check(session.configPath.empty() && session.logPath.empty(),
          "clears temporary file paths");
    check(access(configPath.c_str(), F_OK) != 0 &&
              access(logPath.c_str(), F_OK) != 0,
          "deletes temporary config and log files");

    int status = 0;
    errno = 0;
    const pid_t waitResult = waitpid(child, &status, WNOHANG);
    check(waitResult == -1 && errno == ECHILD,
          "reaps the exited supplicant process");

    std::ifstream commands(ipLog);
    std::string command;
    std::getline(commands, command);
    check(command.find("address del 10.0.0.1/24 dev p2p0") !=
              std::string::npos,
          "removes the stale session IP using the fake ip command");

    std::string restoreCommand;
    std::getline(commands, restoreCommand);
    check(restoreCommand.find("link set p2p0 down") != std::string::npos,
          "restores the interface to its original down state");

    setenv("PATH", oldPath.c_str(), 1);
    unsetenv("KIDDOS_IP_LOG");

    unlink(fakeIp.c_str());
    unlink(ipLog.c_str());
    rmdir(dir.c_str());
}


void testExplicitStopCleanup() {
    char directoryTemplate[] = "/tmp/kiddos-stop-test-XXXXXX";
    char* directory = mkdtemp(directoryTemplate);
    check(directory != nullptr, "creates isolated stop test directory");
    if (!directory) return;

    const std::string dir(directory);
    const std::string ipLog = dir + "/ip.log";
    const std::string fakeIp = dir + "/ip";

    {
        std::ofstream script(fakeIp);
        script << "#!/bin/sh\n"
                  "printf '%s\\n' \"$*\" >> \"$KIDDOS_IP_LOG\"\n"
                  "exit 0\n";
    }
    chmod(fakeIp.c_str(), 0700);

    const char* oldPathValue = std::getenv("PATH");
    const std::string oldPath = oldPathValue ? oldPathValue : "";
    setenv("PATH", dir.c_str(), 1);
    setenv("KIDDOS_IP_LOG", ipLog.c_str(), 1);

    DirectLinkSession session;
    const pid_t child = fork();

    if (child == 0) {
        for (;;) pause();
    }

    if (child < 0) {
        check(false, "creates running supplicant test process");
        setenv("PATH", oldPath.c_str(), 1);
        unsetenv("KIDDOS_IP_LOG");
        unlink(fakeIp.c_str());
        rmdir(dir.c_str());
        return;
    }

    session.processId = static_cast<int>(child);
    session.configPath = makeTempFile(dir, "config");
    session.logPath = makeTempFile(dir, "supplicant");
    const std::string configPath = session.configPath;
    const std::string logPath = session.logPath;
    session.localAddress = "10.0.0.1";
    session.interfaceName = "p2p0";
    session.interfaceWasUp = false;
    session.active = true;

    stopDirectLink(session);

    check(!session.active && session.processId == -1,
          "explicit stop resets session state");
    check(session.configPath.empty() && session.logPath.empty(),
          "explicit stop clears temporary paths");
    check(access(configPath.c_str(), F_OK) != 0 &&
              access(logPath.c_str(), F_OK) != 0,
          "explicit stop deletes config and log files");

    int status = 0;
    errno = 0;
    const pid_t waitResult = waitpid(child, &status, WNOHANG);
    check(waitResult == -1 && errno == ECHILD,
          "explicit stop terminates and reaps its child process");

    std::ifstream commands(ipLog);
    std::string removeAddress;
    std::string restoreInterface;
    std::getline(commands, removeAddress);
    std::getline(commands, restoreInterface);

    check(removeAddress.find("address del 10.0.0.1/24 dev p2p0") !=
              std::string::npos,
          "explicit stop removes the assigned IP");
    check(restoreInterface.find("link set p2p0 down") !=
              std::string::npos,
          "explicit stop restores the original interface state");

    setenv("PATH", oldPath.c_str(), 1);
    unsetenv("KIDDOS_IP_LOG");

    unlink(fakeIp.c_str());
    unlink(ipLog.c_str());
    rmdir(dir.c_str());
}


void testPartialSessionCleanup() {
    char directoryTemplate[] = "/tmp/kiddos-partial-test-XXXXXX";
    char* directory = mkdtemp(directoryTemplate);
    check(directory != nullptr, "creates isolated partial-session directory");
    if (!directory) return;

    const std::string dir(directory);
    const std::string ipLog = dir + "/ip.log";
    const std::string fakeIp = dir + "/ip";

    {
        std::ofstream script(fakeIp);
        script << "#!/bin/sh\n"
                  "printf '%s\\n' \"$*\" >> \"$KIDDOS_IP_LOG\"\n"
                  "exit 0\n";
    }
    chmod(fakeIp.c_str(), 0700);

    const char* oldPathValue = std::getenv("PATH");
    const std::string oldPath = oldPathValue ? oldPathValue : "";
    setenv("PATH", dir.c_str(), 1);
    setenv("KIDDOS_IP_LOG", ipLog.c_str(), 1);

    DirectLinkSession session;
    session.configPath = makeTempFile(dir, "config");
    session.logPath = makeTempFile(dir, "supplicant");
    const std::string configPath = session.configPath;
    const std::string logPath = session.logPath;
    session.localAddress = "10.0.0.1";
    session.interfaceName = "p2p0";
    session.interfaceWasUp = false;
    session.active = false;
    session.processId = -1;

    stopDirectLink(session);

    check(session.processId == -1 && !session.active,
          "partial cleanup leaves session inactive");
    check(session.configPath.empty() && session.logPath.empty(),
          "partial cleanup clears temporary paths");
    check(access(configPath.c_str(), F_OK) != 0 &&
              access(logPath.c_str(), F_OK) != 0,
          "partial cleanup deletes temporary files");

    std::ifstream commands(ipLog);
    std::string removeAddress;
    std::string restoreInterface;
    std::getline(commands, removeAddress);
    std::getline(commands, restoreInterface);

    check(removeAddress.find("address del 10.0.0.1/24 dev p2p0") !=
              std::string::npos,
          "partial cleanup removes the assigned IP");
    check(restoreInterface.find("link set p2p0 down") !=
              std::string::npos,
          "partial cleanup restores the original interface state");

    setenv("PATH", oldPath.c_str(), 1);
    unsetenv("KIDDOS_IP_LOG");

    unlink(fakeIp.c_str());
    unlink(ipLog.c_str());
    rmdir(dir.c_str());
}

} // namespace

int main() {
    testHostConfig();
    testClientConfig();
    testClientPeerDetection();
    testProvisionalAddresses();
    testExitedSupplicantCleanup();
    testExplicitStopCleanup();
    testPartialSessionCleanup();

    return failures == 0 ? 0 : 1;
}
