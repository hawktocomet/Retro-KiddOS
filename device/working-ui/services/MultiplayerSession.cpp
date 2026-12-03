// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "MultiplayerSession.hpp"

#include "MultiplayerInventory.hpp"
#include "MultiplayerWifiOwnership.hpp"
#include "PlayerAddressAllocator.hpp"
#include "PlayerRegistrationUdp.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <random>
#include <sstream>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <thread>
#include <utility>
#include <unistd.h>
#include <vector>

namespace KiddosMultiplayer {
namespace {

constexpr std::uint16_t RegistrationPort = 39999;
constexpr std::uint16_t ControlPort = 40000;

struct Peer {
    int fd = -1;
    std::string input;
    DeviceInventory inventory;
    bool hasInventory = false;
    std::chrono::steady_clock::time_point lastSeen =
        std::chrono::steady_clock::now();
};

std::string interfaceMacAddress(const char* interfaceName) {
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return {};

    ifreq request{};
    std::strncpy(request.ifr_name, interfaceName,
                 sizeof(request.ifr_name) - 1);
    if (ioctl(fd, SIOCGIFHWADDR, &request) != 0) {
        close(fd);
        return {};
    }
    close(fd);

    const auto* bytes = reinterpret_cast<const unsigned char*>(
        request.ifr_hwaddr.sa_data);
    char text[18]{};
    std::snprintf(text, sizeof(text), "%02x:%02x:%02x:%02x:%02x:%02x",
                  bytes[0], bytes[1], bytes[2],
                  bytes[3], bytes[4], bytes[5]);
    return text;
}

bool runIp(const std::vector<std::string>& args) {
    const pid_t child = fork();
    if (child < 0) return false;
    if (child == 0) {
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>("ip"));
        for (const auto& arg : args)
            argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp("ip", argv.data());
        _exit(127);
    }

    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno != EINTR) return false;
    }
    return WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

bool assignClientAddress(DirectLinkSession& link,
                         const std::string& address) {
    if (address != "10.0.0.2" && address != "10.0.0.3")
        return false;

    if (!runIp({"address", "del", link.localAddress + "/24",
                "dev", link.interfaceName}))
        return false;

    link.localAddress.clear();
    if (!runIp({"address", "add", address + "/24",
                "dev", link.interfaceName}))
        return false;

    link.localAddress = address;
    return true;
}

bool setNonBlocking(int fd) {
    const int flags = fcntl(fd, F_GETFL, 0);
    return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

int createControlListener() {
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(ControlPort);
    inet_pton(AF_INET, "10.0.0.1", &address.sin_addr);

    if (bind(fd, reinterpret_cast<sockaddr*>(&address),
             sizeof(address)) != 0 ||
        listen(fd, 8) != 0 || !setNonBlocking(fd)) {
        close(fd);
        return -1;
    }
    return fd;
}

bool sendLine(int fd, const std::string& line) {
    std::size_t sent = 0;
    while (sent < line.size()) {
        const ssize_t count = send(
            fd, line.data() + sent, line.size() - sent, MSG_NOSIGNAL);
        if (count < 0) {
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                pollfd writable{fd, POLLOUT, 0};
                int ready;
                do {
                    ready = poll(&writable, 1, 1000);
                } while (ready < 0 && errno == EINTR);
                if (ready > 0 && (writable.revents & POLLOUT))
                    continue;
            }
            return false;
        }
        if (count == 0) return false;
        sent += static_cast<std::size_t>(count);
    }
    return true;
}

std::string makeInventoryLine(const DeviceInventory& inventory) {
    std::string line = "INV|" + inventory.deviceId + "|";
    for (std::size_t i = 0; i < inventory.games.size(); ++i) {
        if (i) line += ';';
        const auto& game = inventory.games[i];
        line += game.gameId + "," + game.romSha256 + "," + game.coreSha256;
    }
    line += '\n';
    return line;
}

bool validHash(const std::string& value) {
    if (value.size() != 64) return false;
    return std::all_of(value.begin(), value.end(), [](unsigned char c) {
        return std::isxdigit(c) != 0;
    });
}

bool parseInventoryLine(const std::string& line,
                        DeviceInventory& inventory) {
    if (line.rfind("INV|", 0) != 0) return false;
    const std::size_t split = line.find('|', 4);
    if (split == std::string::npos || split == 4) return false;

    DeviceInventory parsed;
    parsed.deviceId = line.substr(4, split - 4);
    const std::string entries = line.substr(split + 1);
    std::istringstream stream(entries);
    std::string entry;

    while (std::getline(stream, entry, ';')) {
        if (entry.empty()) continue;
        const std::size_t first = entry.find(',');
        const std::size_t second =
            first == std::string::npos ? first : entry.find(',', first + 1);
        if (first == std::string::npos || second == std::string::npos ||
            entry.find(',', second + 1) != std::string::npos)
            return false;

        InstalledGame game{
            entry.substr(0, first),
            entry.substr(first + 1, second - first - 1),
            entry.substr(second + 1)
        };

        const auto known = std::find_if(
            catalog().begin(), catalog().end(),
            [&](const GameDefinition& definition) {
                return definition.id == game.gameId;
            });
        if (known == catalog().end() ||
            !validHash(game.romSha256) || !validHash(game.coreSha256))
            return false;
        parsed.games.push_back(std::move(game));
    }

    inventory = std::move(parsed);
    return true;
}

std::string makeGamesLine(const std::vector<GameDefinition>& games) {
    std::string line = "GAMES|";
    for (std::size_t i = 0; i < games.size(); ++i) {
        if (i) line += ';';
        line += games[i].id;
    }
    line += '\n';
    return line;
}

bool findGame(const std::string& id, GameDefinition& game) {
    const auto found = std::find_if(
        catalog().begin(), catalog().end(),
        [&](const GameDefinition& candidate) { return candidate.id == id; });
    if (found == catalog().end()) return false;
    game = *found;
    return true;
}

bool parseGamesLine(const std::string& line,
                    std::vector<GameDefinition>& games) {
    if (line.rfind("GAMES|", 0) != 0) return false;
    std::vector<GameDefinition> parsed;
    std::istringstream stream(line.substr(6));
    std::string id;
    while (std::getline(stream, id, ';')) {
        if (id.empty()) continue;
        GameDefinition game;
        if (!findGame(id, game)) return false;
        parsed.push_back(std::move(game));
    }
    games = std::move(parsed);
    return true;
}

bool waitForStopOrDelay(const std::atomic<bool>& stopRequested,
                        std::chrono::milliseconds duration) {
    const auto end = std::chrono::steady_clock::now() + duration;
    while (!stopRequested.load() &&
           std::chrono::steady_clock::now() < end)
        std::this_thread::sleep_for(std::chrono::milliseconds(40));
    return stopRequested.load();
}

void closePeers(std::vector<Peer>& peers,
                PlayerAddressAllocator* allocator) {
    for (auto& peer : peers) {
        if (peer.fd >= 0) close(peer.fd);
        if (allocator && peer.hasInventory)
            allocator->release(peer.inventory.deviceId);
    }
    peers.clear();
}

} // namespace

MultiplayerSession::~MultiplayerSession() {
    stop();
}

void MultiplayerSession::publish(
    SessionState state, unsigned int playerNumber,
    unsigned int connectedPlayers, const std::string& message) {
    std::lock_guard<std::mutex> lock(mutex_);
    status_.state = state;
    status_.playerNumber = playerNumber;
    status_.connectedPlayers = connectedPlayers;
    status_.message = message;
    if (state == SessionState::Idle || state == SessionState::Searching ||
        state == SessionState::Joining || state == SessionState::Failed) {
        status_.sharedGames.clear();
        status_.selectedIndex = 0;
    }
}

SessionStatus MultiplayerSession::status() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

void MultiplayerSession::moveSelection(int direction) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (status_.state != SessionState::Hosting ||
        status_.sharedGames.empty() || direction == 0)
        return;

    const int count = static_cast<int>(status_.sharedGames.size());
    int selected = static_cast<int>(status_.selectedIndex);
    selected = (selected + (direction > 0 ? 1 : count - 1)) % count;
    status_.selectedIndex = static_cast<std::size_t>(selected);
}

bool MultiplayerSession::launchSelected() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (status_.state != SessionState::Hosting ||
        status_.sharedGames.empty() || !requestedLaunchId_.empty() ||
        pendingLaunch_)
        return false;

    const std::size_t index =
        std::min(status_.selectedIndex, status_.sharedGames.size() - 1);
    requestedLaunchId_ = status_.sharedGames[index].id;
    return true;
}

void MultiplayerSession::markHostReady() {
    hostReadyRequested_.store(true);
}

void MultiplayerSession::cancelHostLaunch() {
    cancelLaunchRequested_.store(true);
}

void MultiplayerSession::setGameplayActive(bool active) {
    gameplayActive_.store(active);
}

bool MultiplayerSession::isRunning() const {
    return workerRunning_.load();
}

std::optional<GameDefinition> MultiplayerSession::takeLaunchRequest() {
    std::lock_guard<std::mutex> lock(mutex_);
    auto result = pendingLaunch_;
    pendingLaunch_.reset();
    return result;
}

void MultiplayerSession::start() {
    if (worker_.joinable()) {
        if (workerRunning_.load()) return;
        worker_.join();
    }
    stopRequested_.store(false);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        requestedLaunchId_.clear();
        pendingLaunch_.reset();
        preparedLaunch_.reset();
        hostReadyRequested_.store(false);
        cancelLaunchRequested_.store(false);
        gameplayActive_.store(false);
    }
    workerRunning_.store(true);
    publish(SessionState::Searching, 0, 0, "FINDING PLAYERS...");
    worker_ = std::thread(&MultiplayerSession::run, this);
}

void MultiplayerSession::stop() {
    stopRequested_.store(true);
    if (worker_.joinable()) worker_.join();
    workerRunning_.store(false);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        requestedLaunchId_.clear();
        pendingLaunch_.reset();
        preparedLaunch_.reset();
        hostReadyRequested_.store(false);
        cancelLaunchRequested_.store(false);
        gameplayActive_.store(false);
    }
    publish(SessionState::Idle, 0, 0, "PRESS R TO PLAY TOGETHER");
}

void MultiplayerSession::run() {
    struct RunningGuard {
        std::atomic<bool>& flag;
        ~RunningGuard() { flag.store(false); }
    } runningGuard{workerRunning_};

    MultiplayerWifiOwnership wifiOwnership(systemWifiOwnershipBackend());
    publish(SessionState::Joining, 0, 0, "PREPARING MULTIPLAYER...");
    if (!wifiOwnership.acquire()) {
        publish(SessionState::Failed, 0, 0, "CAN'T START MULTIPLAYER");
        return;
    }

    publish(SessionState::Joining, 0, 0, "LOOKING FOR AN EXISTING GAME...");
    bool clientLinkStarted =
        startDirectLink(link_, DirectLinkRole::Client, 4000, &stopRequested_);

    // A client association failure is not evidence that a room is absent.
    // If the scan saw an AP (or it completed a WPA association that did not
    // remain ready), retry client mode and never fall back to an independent
    // host. This prevents a failed join from producing a second room.
    if (!clientLinkStarted && !stopRequested_.load()) {
        if (link_.peerObserved) {
            publish(SessionState::Joining, 0, 0,
                    "ROOM FOUND  •  RETRYING CONNECTION");
            clientLinkStarted =
                startDirectLink(link_, DirectLinkRole::Client, 5000,
                                &stopRequested_);
        } else {
            // Empty-room starts use a small random stagger. The loser keeps
            // scanning in client mode and can observe the first AP before it
            // considers hosting.
            std::random_device random;
            const unsigned int stagger = 150 + (random() % 850);
            waitForStopOrDelay(
                stopRequested_, std::chrono::milliseconds(stagger));
            if (!stopRequested_.load())
                clientLinkStarted = startDirectLink(
                    link_, DirectLinkRole::Client, 7000, &stopRequested_);
        }
    }

    // Give a concurrently starting peer time to expose its AP. The final
    // bounded client scan lets one device see the other's beacon before
    // either creates a competing host room.
    if (!clientLinkStarted && !link_.peerObserved &&
        !stopRequested_.load()) {
        waitForStopOrDelay(stopRequested_, std::chrono::milliseconds(250));
        if (!stopRequested_.load())
            clientLinkStarted = startDirectLink(
                link_, DirectLinkRole::Client, 4000, &stopRequested_);
    }

    if (!clientLinkStarted && link_.peerObserved &&
        !stopRequested_.load()) {
        publish(SessionState::Failed, 0, 0,
                "ROOM FOUND  •  COULDN'T JOIN");
        return;
    }

    if (!clientLinkStarted && !stopRequested_.load() &&
        startDirectLink(link_, DirectLinkRole::Host, 10000,
                        &stopRequested_)) {
        const int registration = createRegistrationServerSocket(
            RegistrationPort, "10.0.0.1");
        const int listener = createControlListener();

        if (registration >= 0 && listener >= 0) {
            PlayerAddressAllocator allocator;
            const std::string hostId = interfaceMacAddress("p2p0");
            const DeviceInventory localInventory =
                scanInventory(hostId, catalog());
            std::vector<Peer> peers;
            std::vector<GameDefinition> lastSharedGames;
            auto lastGameBroadcast = std::chrono::steady_clock::now();

            publish(SessionState::Hosting, 1, 1,
                    "PLAYER 1  •  WAITING FOR FRIENDS");

            bool wasGameplayActive = false;
            while (!stopRequested_.load() && directLinkIsReady(link_)) {
                pollfd base[2] = {
                    {registration, POLLIN, 0},
                    {listener, POLLIN, 0}
                };
                const int ready = poll(base, 2, 120);
                if (ready < 0 && errno != EINTR) break;

                const bool inGameplay = gameplayActive_.load();
                const auto loopNow = std::chrono::steady_clock::now();
                if (wasGameplayActive && !inGameplay) {
                    for (auto& peer : peers)
                        peer.lastSeen = loopNow;
                }
                wasGameplayActive = inGameplay;

                if (base[0].revents & POLLIN)
                    processRegistrationDatagram(registration, allocator);

                if (base[1].revents & POLLIN) {
                    for (;;) {
                        const int client = accept(listener, nullptr, nullptr);
                        if (client < 0) {
                            if (errno == EINTR) continue;
                            break;
                        }
                        if (!setNonBlocking(client)) {
                            close(client);
                            continue;
                        }
                        peers.push_back({client, {}, {}, false,
                                         std::chrono::steady_clock::now()});
                    }
                }

                for (std::size_t i = 0; i < peers.size();) {
                    pollfd item{peers[i].fd,
                                static_cast<short>(POLLIN | POLLHUP | POLLERR),
                                0};
                    poll(&item, 1, 0);
                    bool remove = (item.revents & (POLLHUP | POLLERR)) != 0;

                    if (!remove && (item.revents & POLLIN)) {
                        char buffer[2048];
                        const ssize_t count =
                            recv(peers[i].fd, buffer, sizeof(buffer), 0);
                        if (count <= 0) {
                            remove = true;
                        } else {
                            peers[i].lastSeen = std::chrono::steady_clock::now();
                            peers[i].input.append(
                                buffer, static_cast<std::size_t>(count));
                            if (peers[i].input.size() > 16384)
                                remove = true;

                            std::size_t newline = std::string::npos;
                            while (!remove &&
                                   (newline = peers[i].input.find('\n')) !=
                                       std::string::npos) {
                                const std::string line =
                                    peers[i].input.substr(0, newline);
                                peers[i].input.erase(0, newline + 1);
                                if (line == "PING" && peers[i].hasInventory) {
                                    if (!sendLine(peers[i].fd, "PONG\n"))
                                        remove = true;
                                    continue;
                                }

                                DeviceInventory inventory;
                                if (peers[i].hasInventory ||
                                    !parseInventoryLine(line, inventory)) {
                                    remove = true;
                                } else {
                                    peers[i].inventory = std::move(inventory);
                                    peers[i].hasInventory = true;
                                }
                            }
                        }
                    }

                    if (!remove && !inGameplay &&
                        loopNow - peers[i].lastSeen >
                            std::chrono::seconds(10))
                        remove = true;

                    if (remove) {
                        if (peers[i].fd >= 0) close(peers[i].fd);
                        if (peers[i].hasInventory)
                            allocator.release(peers[i].inventory.deviceId);
                        peers.erase(peers.begin() +
                                    static_cast<std::ptrdiff_t>(i));
                    } else {
                        ++i;
                    }
                }

                const bool allInventoriesReady =
                    !peers.empty() &&
                    std::all_of(peers.begin(), peers.end(),
                        [](const Peer& peer) { return peer.hasInventory; });

                std::vector<GameDefinition> sharedGames;
                if (allInventoriesReady) {
                    std::vector<DeviceInventory> inventories;
                    inventories.push_back(localInventory);
                    for (const auto& peer : peers)
                        inventories.push_back(peer.inventory);
                    sharedGames = resolveSharedGames(inventories);
                }

                const bool sharedGamesChanged =
                    sharedGames.size() != lastSharedGames.size() ||
                    !std::equal(sharedGames.begin(), sharedGames.end(),
                        lastSharedGames.begin(),
                        [](const GameDefinition& a,
                           const GameDefinition& b) { return a.id == b.id; });
                const auto broadcastNow = std::chrono::steady_clock::now();
                if (allInventoriesReady &&
                    (sharedGamesChanged ||
                     broadcastNow - lastGameBroadcast >=
                         std::chrono::seconds(1))) {
                    const std::string message = makeGamesLine(sharedGames);
                    for (auto& peer : peers)
                        if (peer.hasInventory) sendLine(peer.fd, message);
                    lastGameBroadcast = broadcastNow;
                }
                if (sharedGamesChanged) lastSharedGames = sharedGames;

                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    status_.connectedPlayers =
                        1 + static_cast<unsigned int>(peers.size());
                    status_.sharedGames = sharedGames;
                    if (status_.selectedIndex >= sharedGames.size())
                        status_.selectedIndex = 0;
                    status_.message = !sharedGames.empty()
                        ? "CHOOSE A GAME TO PLAY"
                        : (peers.empty()
                            ? "PLAYER 1  •  WAITING FOR FRIENDS"
                            : (!allInventoriesReady
                                ? "CHECKING SHARED GAMES..."
                                : "NO GAMES MATCH ON EVERY DEVICE"));
                }

                if (hostReadyRequested_.exchange(false)) {
                    for (auto& peer : peers)
                        if (peer.hasInventory) sendLine(peer.fd, "READY\n");
                }
                if (cancelLaunchRequested_.exchange(false)) {
                    for (auto& peer : peers)
                        if (peer.hasInventory) sendLine(peer.fd, "CANCEL\n");
                }

                std::string launchId;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    launchId.swap(requestedLaunchId_);
                }
                if (!launchId.empty()) {
                    GameDefinition game;
                    if (findGame(launchId, game) &&
                        std::any_of(sharedGames.begin(), sharedGames.end(),
                            [&](const GameDefinition& item) {
                                return item.id == launchId;
                            })) {
                        bool delivered = true;
                        for (auto& peer : peers)
                            delivered = sendLine(peer.fd,
                                "PREPARE|" + launchId + "\n") && delivered;
                        if (delivered) {
                            std::lock_guard<std::mutex> lock(mutex_);
                            pendingLaunch_ = game;
                            hostReadyRequested_.store(false);
                            cancelLaunchRequested_.store(false);
                        }
                    }
                }
            }

            closePeers(peers, &allocator);
            close(registration);
            close(listener);
            stopDirectLink(link_);
            if (!wifiOwnership.release())
                std::fprintf(stderr,
                    "KiddOS: normal Wi-Fi restoration did not complete cleanly\n");
            if (!stopRequested_.load())
                publish(SessionState::Failed, 0, 0, "CONNECTION LOST");
            return;
        }

        if (registration >= 0) close(registration);
        if (listener >= 0) close(listener);
        stopDirectLink(link_);
    }

    if (stopRequested_.load()) return;
    if (!clientLinkStarted) {
        publish(SessionState::Failed, 0, 0, "NO PLAYER FOUND");
        return;
    }

    publish(SessionState::Joining, 0, 0, "JOINING PLAYER 1...");
    const std::string mac = interfaceMacAddress("p2p0");
    RegistrationResponse assignment;
    for (int attempt = 0; attempt < 12 && !stopRequested_.load(); ++attempt) {
        assignment = requestPlayerAssignment(
            "10.0.0.1", RegistrationPort, mac, 750);
        if (assignment.accepted) break;
        waitForStopOrDelay(stopRequested_, std::chrono::milliseconds(250));
    }

    if (!assignment.accepted || assignment.playerNumber < 2 ||
        assignment.playerNumber > MaximumPlayerNumber ||
        assignment.address !=
            "10.0.0." + std::to_string(assignment.playerNumber) ||
        !assignClientAddress(link_, assignment.address)) {
        stopDirectLink(link_);
        if (!stopRequested_.load())
            publish(SessionState::Failed, 0, 0, "COULDN'T JOIN PLAYER 1");
        return;
    }

    int control = -1;
    for (int attempt = 0; attempt < 12 && !stopRequested_.load(); ++attempt) {
        control = socket(AF_INET, SOCK_STREAM, 0);
        if (control < 0) break;

        sockaddr_in host{};
        host.sin_family = AF_INET;
        host.sin_port = htons(ControlPort);
        inet_pton(AF_INET, "10.0.0.1", &host.sin_addr);

        if (connect(control, reinterpret_cast<sockaddr*>(&host),
                    sizeof(host)) == 0)
            break;

        close(control);
        control = -1;
        waitForStopOrDelay(stopRequested_, std::chrono::milliseconds(250));
    }

    if (control < 0 || stopRequested_.load()) {
        if (control >= 0) close(control);
        stopDirectLink(link_);
        if (!stopRequested_.load())
            publish(SessionState::Failed, 0, 0, "COULDN'T JOIN PLAYER 1");
        return;
    }

    const DeviceInventory localInventory = scanInventory(mac, catalog());
    if (!sendLine(control, makeInventoryLine(localInventory)) ||
        !setNonBlocking(control)) {
        close(control);
        stopDirectLink(link_);
        if (!stopRequested_.load())
            publish(SessionState::Failed, 0, 0, "COULDN'T SEND GAME LIST");
        return;
    }

    publish(SessionState::Connected, assignment.playerNumber, 0,
            "CONNECTED  •  PLAYER " +
                std::to_string(assignment.playerNumber));

    std::string input;
    auto lastHeartbeat = std::chrono::steady_clock::now();
    auto lastHostResponse = lastHeartbeat;
    bool wasGameplayActive = false;
    while (!stopRequested_.load()) {
        pollfd item{control, static_cast<short>(POLLIN | POLLHUP | POLLERR), 0};
        const int ready = poll(&item, 1, 180);
        const auto now = std::chrono::steady_clock::now();
        const bool inGameplay = gameplayActive_.load();
        if (wasGameplayActive && !inGameplay)
            lastHostResponse = now;
        wasGameplayActive = inGameplay;

        if (ready < 0 && errno != EINTR) break;
        if (item.revents & (POLLHUP | POLLERR | POLLNVAL)) break;
        if (!inGameplay &&
            now - lastHostResponse > std::chrono::seconds(10)) break;
        if (now - lastHeartbeat >= std::chrono::seconds(2)) {
            if (!sendLine(control, "PING\n") && !inGameplay) break;
            lastHeartbeat = now;
        }

        if (item.revents & POLLIN) {
            char buffer[2048];
            const ssize_t count = recv(control, buffer, sizeof(buffer), 0);
            if (count <= 0) break;
            input.append(buffer, static_cast<std::size_t>(count));
            if (input.size() > 16384) break;

            std::size_t newline = std::string::npos;
            while ((newline = input.find('\n')) != std::string::npos) {
                const std::string line = input.substr(0, newline);
                input.erase(0, newline + 1);

                if (line == "PONG") {
                    lastHostResponse = std::chrono::steady_clock::now();
                    continue;
                }

                std::vector<GameDefinition> games;
                if (parseGamesLine(line, games)) {
                    std::lock_guard<std::mutex> lock(mutex_);
                    status_.sharedGames = std::move(games);
                    status_.message = status_.sharedGames.empty()
                        ? "NO GAMES MATCH ON EVERY DEVICE"
                        : "HOST IS CHOOSING A GAME";
                    continue;
                }

                if (line.rfind("PREPARE|", 0) == 0) {
                    GameDefinition game;
                    if (findGame(line.substr(8), game)) {
                        std::lock_guard<std::mutex> lock(mutex_);
                        preparedLaunch_ = game;
                    }
                    continue;
                }

                if (line == "CANCEL") {
                    std::lock_guard<std::mutex> lock(mutex_);
                    preparedLaunch_.reset();
                    continue;
                }

                if (line == "READY") {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (preparedLaunch_) {
                        pendingLaunch_ = preparedLaunch_;
                        preparedLaunch_.reset();
                    }
                }
            }
        }
    }

    close(control);
    stopDirectLink(link_);
    if (!stopRequested_.load())
        publish(SessionState::Failed, 0, 0, "CONNECTION LOST");
}

} // namespace KiddosMultiplayer
