// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "PlayerRegistrationUdp.hpp"

#include "PlayerRegistrationHandler.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {

int createRegistrationServerSocket(
    std::uint16_t port, const std::string& bindAddress) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);

    if (inet_pton(AF_INET, bindAddress.c_str(),
                  &address.sin_addr) != 1 ||
        bind(fd, reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) != 0) {
        close(fd);
        return -1;
    }

    return fd;
}

std::uint16_t registrationSocketPort(int socketFd) {
    sockaddr_in address{};
    socklen_t length = sizeof(address);

    if (getsockname(socketFd, reinterpret_cast<sockaddr*>(&address),
                    &length) != 0)
        return 0;

    return ntohs(address.sin_port);
}

bool processRegistrationDatagram(
    int socketFd, PlayerAddressAllocator& allocator) {
    std::uint8_t buffer[256]{};
    sockaddr_in clientAddress{};
    socklen_t clientLength = sizeof(clientAddress);

    const ssize_t received = recvfrom(
        socketFd, buffer, sizeof(buffer), 0,
        reinterpret_cast<sockaddr*>(&clientAddress), &clientLength);

    if (received < 0) return false;

    const std::vector<std::uint8_t> request(
        buffer, buffer + received);
    std::vector<std::uint8_t> response;

    if (!handleRegistrationPacket(request, allocator, response))
        return false;

    const ssize_t sent = sendto(
        socketFd, response.data(), response.size(), 0,
        reinterpret_cast<sockaddr*>(&clientAddress), clientLength);

    return sent == static_cast<ssize_t>(response.size());
}

RegistrationResponse requestPlayerAssignment(
    const std::string& serverAddress,
    std::uint16_t port,
    const std::string& clientId,
    int timeoutMilliseconds) {
    RegistrationResponse rejected;

    if (timeoutMilliseconds <= 0) return rejected;

    const auto request = encodeRegistrationRequest({clientId});
    if (request.empty()) return rejected;

    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return rejected;

    timeval timeout{};
    timeout.tv_sec = timeoutMilliseconds / 1000;
    timeout.tv_usec = (timeoutMilliseconds % 1000) * 1000;

    if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO,
                   &timeout, sizeof(timeout)) != 0) {
        close(fd);
        return rejected;
    }

    sockaddr_in server{};
    server.sin_family = AF_INET;
    server.sin_port = htons(port);

    if (inet_pton(AF_INET, serverAddress.c_str(),
                  &server.sin_addr) != 1) {
        close(fd);
        return rejected;
    }

    const ssize_t sent = sendto(
        fd, request.data(), request.size(), 0,
        reinterpret_cast<sockaddr*>(&server), sizeof(server));

    if (sent != static_cast<ssize_t>(request.size())) {
        close(fd);
        return rejected;
    }

    std::uint8_t buffer[256]{};
    const ssize_t received = recvfrom(
        fd, buffer, sizeof(buffer), 0, nullptr, nullptr);

    close(fd);

    if (received < 0) return rejected;

    const std::vector<std::uint8_t> response(
        buffer, buffer + received);

    RegistrationResponse decoded;
    if (!decodeRegistrationResponse(response, decoded))
        return rejected;

    return decoded;
}

} // namespace KiddosMultiplayer
