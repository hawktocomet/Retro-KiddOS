// SPDX-License-Identifier: GPL-3.0-or-later

#include "../services/HardwareServiceClient.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>

namespace {

bool runReplyCase(const std::filesystem::path& directory,
                  const char* reply, bool expected) {
    const auto socketPath = directory / (expected ? "ready.sock" : "failed.sock");
    const int server = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (server < 0) return false;
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string path = socketPath.string();
    if (path.size() >= sizeof(address.sun_path)) {
        close(server);
        return false;
    }
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    if (bind(server, reinterpret_cast<const sockaddr*>(&address),
             sizeof(address)) != 0) {
        close(server);
        return false;
    }

    std::atomic<bool> gotRequest{false};
    std::thread service([&] {
        char request[64]{};
        sockaddr_un client{};
        socklen_t clientLength = sizeof(client);
        const ssize_t count = recvfrom(server, request, sizeof(request) - 1, 0,
            reinterpret_cast<sockaddr*>(&client), &clientLength);
        if (count == 18 && std::memcmp(request, "PREPARE_GAME_AUDIO", 18) == 0) {
            gotRequest = true;
            (void)sendto(server, reply, std::strlen(reply), 0,
                reinterpret_cast<const sockaddr*>(&client), clientLength);
        }
    });

    setenv("KIDDOS_HARDWARE_SOCKET", path.c_str(), 1);
    const bool result = KiddosServices::HardwareServiceClient{}
        .prepareGameplayAudio(std::chrono::milliseconds(500));
    service.join();
    close(server);
    std::filesystem::remove(socketPath);
    return result == expected && gotRequest;
}

}

int main() {
    char templatePath[] = "/tmp/kiddos-game-audio-test-XXXXXX";
    char* created = mkdtemp(templatePath);
    if (!created) return 1;
    const std::filesystem::path directory(created);
    if (!runReplyCase(directory, "GAME_AUDIO_READY", true)) {
        std::cerr << "game launch did not wait for a successful hardware ack\n";
        std::filesystem::remove_all(directory);
        return 2;
    }
    if (!runReplyCase(directory, "GAME_AUDIO_FAILED", false)) {
        std::cerr << "hardware failure must block gameplay audio launch\n";
        std::filesystem::remove_all(directory);
        return 3;
    }
    setenv("KIDDOS_HARDWARE_SOCKET",
           (directory / "missing.sock").c_str(), 1);
    if (KiddosServices::HardwareServiceClient{}
            .prepareGameplayAudio(std::chrono::milliseconds(100))) {
        std::cerr << "missing hardware service must fail closed\n";
        std::filesystem::remove_all(directory);
        return 4;
    }
    unsetenv("KIDDOS_HARDWARE_SOCKET");
    std::filesystem::remove_all(directory);
    std::cout << "PASS: gameplay waits for verified hardware audio policy\n";
    return 0;
}
