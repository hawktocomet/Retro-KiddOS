// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 hawktocomet

#include "VideoPlaybackOverlay.hpp"

#include <SDL.h>
#include <SDL_image.h>

#include <array>
#include <cerrno>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <linux/input.h>
#include <map>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
#include <vector>

namespace KiddosServices {
namespace {

constexpr int ASS_OVERLAY_ID = 1;
constexpr int ARTWORK_OVERLAY_ID = 61;
constexpr int PROPERTY_PAUSE = 17;
constexpr int PROPERTY_TIME = 18;
constexpr int PROPERTY_DURATION = 19;
constexpr int PROPERTY_PLAYLIST = 20;

std::string jsonString(const std::string& value) {
    std::string result;
    result.reserve(value.size() + 2);
    result.push_back('"');
    for (unsigned char character : value) {
        switch (character) {
        case '"': result.append("\\\""); break;
        case '\\': result.append("\\\\"); break;
        case '\b': result.append("\\b"); break;
        case '\f': result.append("\\f"); break;
        case '\n': result.append("\\n"); break;
        case '\r': result.append("\\r"); break;
        case '\t': result.append("\\t"); break;
        default:
            if (character < 0x20) {
                char escaped[7];
                std::snprintf(escaped, sizeof(escaped), "\\u%04x", character);
                result.append(escaped);
            } else {
                result.push_back(static_cast<char>(character));
            }
        }
    }
    result.push_back('"');
    return result;
}

bool sendLine(int fd, const std::string& command) {
    if (fd < 0) return false;
    const std::string line = command + '\n';
    std::size_t offset = 0;
    while (offset < line.size()) {
        const ssize_t sent = send(fd, line.data() + offset,
                                  line.size() - offset, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) continue;
        if (sent <= 0) return false;
        offset += static_cast<std::size_t>(sent);
    }
    return true;
}

std::string observeCommand(int id, const char* property) {
    return "{\"command\":[\"observe_property\"," +
        std::to_string(id) + "," + jsonString(property) + "]}";
}

std::string setPropertyCommand(const char* property, double value) {
    char number[32];
    std::snprintf(number, sizeof(number), "%.3f", value);
    return "{\"command\":[\"set_property\"," + jsonString(property) +
        "," + number + "]}";
}

std::string assOverlayCommand(const std::string& data) {
    return "{\"command\":[\"osd-overlay\"," +
        std::to_string(ASS_OVERLAY_ID) +
        ",\"ass-events\"," + jsonString(data) + "]}";
}

std::string removeAssOverlayCommand() {
    return "{\"command\":[\"osd-overlay\"," +
        std::to_string(ASS_OVERLAY_ID) +
        ",\"none\",\"\"]}";
}

std::string joinAssEvents(const std::vector<std::string>& events) {
    std::string result;
    for (const auto& event : events) {
        if (!result.empty()) result.push_back('\n');
        result.append(event);
    }
    return result;
}

bool jsonProperty(const std::string& message, std::string& name,
                  std::string& value) {
    if (message.find(R"("event":"property-change")") == std::string::npos)
        return false;
    const std::size_t nameKey = message.find(R"("name")");
    const std::size_t dataKey = message.find(R"("data")");
    if (nameKey == std::string::npos || dataKey == std::string::npos)
        return false;
    const std::size_t nameColon = message.find(':', nameKey);
    const std::size_t nameStart = nameColon == std::string::npos
        ? std::string::npos
        : message.find('"', nameColon + 1);
    const std::size_t nameEnd = nameStart == std::string::npos
        ? std::string::npos : message.find('"', nameStart + 1);
    const std::size_t dataColon = message.find(':', dataKey);
    if (nameStart == std::string::npos || nameEnd == std::string::npos ||
        dataColon == std::string::npos)
        return false;
    const std::size_t dataStart = message.find_first_not_of(
        " \t\r\n", dataColon + 1);
    if (dataStart == std::string::npos) return false;
    name = message.substr(nameStart + 1, nameEnd - nameStart - 1);
    if (message[dataStart] == '"') {
        const std::size_t end = message.find('"', dataStart + 1);
        if (end == std::string::npos) return false;
        value = message.substr(dataStart + 1, end - dataStart - 1);
    } else {
        const std::size_t end = message.find_first_of(",}", dataStart);
        value = message.substr(dataStart,
            end == std::string::npos ? end : end - dataStart);
        const auto first = value.find_first_not_of(" \t\r\n");
        const auto last = value.find_last_not_of(" \t\r\n");
        if (first == std::string::npos) value.clear();
        else value = value.substr(first, last - first + 1);
    }
    return true;
}

bool jsonRequestId(const std::string& message, int& requestId) {
    const std::size_t key = message.find(R"("request_id")");
    if (key == std::string::npos) return false;
    const std::size_t colon = message.find(':', key);
    if (colon == std::string::npos) return false;
    const std::size_t start = message.find_first_not_of(" \t\r\n", colon + 1);
    if (start == std::string::npos) return false;
    char* end = nullptr;
    errno = 0;
    const long parsed = std::strtol(message.c_str() + start, &end, 10);
    if (errno || end == message.c_str() + start || parsed < 0 ||
        parsed > 1000000000)
        return false;
    requestId = static_cast<int>(parsed);
    return true;
}

bool parseBool(const std::string& value, bool& result) {
    if (value == "true") { result = true; return true; }
    if (value == "false") { result = false; return true; }
    return false;
}

bool parseFiniteNumber(const std::string& value, double& result) {
    if (value.empty() || value == "null") return false;
    char* end = nullptr;
    errno = 0;
    const double parsed = std::strtod(value.c_str(), &end);
    if (errno || end == value.c_str() || *end != '\0' || !std::isfinite(parsed))
        return false;
    result = parsed;
    return true;
}

} // namespace

struct MpvVideoOverlay::Impl {
    explicit Impl(VideoOverlayMetadata metadata) {
        state.metadata = std::move(metadata);
        visibleUntil = Clock::now() + kVideoOverlayIdleTimeout;
        transitionStart = Clock::now();
        transitionFrom = 0.0;
        transitionTo = 1.0;
        transitionActive = true;
        dirty = true;
        prepareArtwork();
    }

    ~Impl() {
        closeConnection();
        for (const auto& [requestId, path] : pendingArtworkFiles) {
            (void)requestId;
            (void)unlink(path.c_str());
        }
    }

    bool prepareArtwork() {
        artworkPixels.clear();
        if (state.metadata.artworkPath.empty()) return false;
        SDL_Surface* source = IMG_Load(state.metadata.artworkPath.c_str());
        if (!source) {
            std::fprintf(stderr, "KiddOS: video artwork unavailable: %s\n",
                         IMG_GetError());
            return false;
        }
        if (source->w <= 0 || source->h <= 0 ||
            static_cast<std::uint64_t>(source->w) * source->h > 64ULL * 1024 * 1024) {
            SDL_FreeSurface(source);
            std::fprintf(stderr, "KiddOS: video artwork dimensions are invalid\n");
            return false;
        }
        SDL_Surface* target = SDL_CreateRGBSurfaceWithFormat(
            0, kVideoOverlayArtworkWidth, kVideoOverlayArtworkHeight, 32,
            SDL_PIXELFORMAT_BGRA32);
        if (!target) {
            SDL_FreeSurface(source);
            return false;
        }
        (void)SDL_FillRect(target, nullptr,
            SDL_MapRGBA(target->format, 0, 0, 0, 0));
        const double scale = std::min(
            static_cast<double>(kVideoOverlayArtworkWidth) / source->w,
            static_cast<double>(kVideoOverlayArtworkHeight) / source->h);
        const int width = std::max(1, static_cast<int>(std::lround(source->w * scale)));
        const int height = std::max(1, static_cast<int>(std::lround(source->h * scale)));
        SDL_Rect destination{
            (kVideoOverlayArtworkWidth - width) / 2,
            (kVideoOverlayArtworkHeight - height) / 2,
            width, height,
        };
        SDL_SetSurfaceBlendMode(source, SDL_BLENDMODE_BLEND);
        const int scaled = SDL_BlitScaled(source, nullptr, target, &destination);
        SDL_FreeSurface(source);
        if (scaled != 0) {
            SDL_FreeSurface(target);
            return false;
        }

        artworkPixels.resize(static_cast<std::size_t>(kVideoOverlayArtworkWidth) *
                             kVideoOverlayArtworkHeight * 4);
        if (SDL_MUSTLOCK(target)) SDL_LockSurface(target);
        const auto* pixels = static_cast<const unsigned char*>(target->pixels);
        for (int y = 0; y < kVideoOverlayArtworkHeight; ++y) {
            const auto* row = pixels + static_cast<std::size_t>(y) * target->pitch;
            std::memcpy(artworkPixels.data() +
                static_cast<std::size_t>(y) * kVideoOverlayArtworkWidth * 4,
                        row, static_cast<std::size_t>(kVideoOverlayArtworkWidth) * 4);
        }
        if (SDL_MUSTLOCK(target)) SDL_UnlockSurface(target);
        SDL_FreeSurface(target);

        artworkDirty = true;
        return true;
    }

    std::string writeArtwork(double opacity) {
        if (artworkPixels.empty()) return {};
        std::vector<unsigned char> pixels = artworkPixels;
        const unsigned alpha = static_cast<unsigned>(
            std::lround(std::clamp(opacity, 0.0, 1.0) * 255.0));
        for (std::size_t offset = 0; offset < pixels.size(); offset += 4) {
            for (std::size_t channel = 0; channel < 4; ++channel)
                pixels[offset + channel] = static_cast<unsigned char>(
                    (static_cast<unsigned>(pixels[offset + channel]) * alpha +
                     127) / 255);
        }
        std::array<char, 40> pattern{};
        std::strcpy(pattern.data(), "/tmp/kiddos-video-art-XXXXXX");
        const int descriptor = mkstemp(pattern.data());
        if (descriptor < 0) return {};
        (void)fchmod(descriptor, 0600);
        std::size_t offset = 0;
        while (offset < pixels.size()) {
            const ssize_t written = write(descriptor, pixels.data() + offset,
                                          pixels.size() - offset);
            if (written < 0 && errno == EINTR) continue;
            if (written <= 0) {
                close(descriptor);
                (void)unlink(pattern.data());
                return {};
            }
            offset += static_cast<std::size_t>(written);
        }
        close(descriptor);
        return pattern.data();
    }

    bool connect(const std::string& path, Clock::time_point now) {
        if (path.size() >= sizeof(sockaddr_un::sun_path)) return false;
        const int descriptor = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (descriptor < 0) return false;
        sockaddr_un address{};
        address.sun_family = AF_UNIX;
        std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);
        if (::connect(descriptor, reinterpret_cast<sockaddr*>(&address),
                      sizeof(address)) != 0) {
            close(descriptor);
            return false;
        }
        fd = descriptor;
        socketPath = path;
        receiveBuffer.clear();
        sentVisible = false;
        lastOpacityBucket = -1;
        lastProgressBucket = -1;
        (void)sendLine(fd, observeCommand(PROPERTY_PAUSE, "pause"));
        (void)sendLine(fd, observeCommand(PROPERTY_TIME, "time-pos"));
        (void)sendLine(fd, observeCommand(PROPERTY_DURATION, "duration"));
        (void)sendLine(fd, observeCommand(PROPERTY_PLAYLIST, "playlist-pos"));
        applyPresentation();
        visibleUntil = now + kVideoOverlayIdleTimeout;
        transitionStart = now;
        transitionFrom = 0.0;
        transitionTo = 1.0;
        transitionActive = true;
        dirty = true;
        return true;
    }

    bool applyPresentation() {
        if (fd < 0) return false;
        const auto properties = videoPresentationProperties(state.presentation);
        return sendLine(fd, setPropertyCommand(
                   "video-aspect-override", properties.aspectOverride)) &&
               sendLine(fd, setPropertyCommand("panscan", properties.panscan));
    }

    bool command(const std::string& json) {
        return sendLine(fd, json);
    }

    void closeConnection() {
        if (fd >= 0) close(fd);
        fd = -1;
        receiveBuffer.clear();
        sentVisible = false;
        dirty = true;
    }

    double currentOpacity(Clock::time_point now) const {
        if (!transitionActive) return transitionTo;
        const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
            now - transitionStart);
        const double fraction = std::clamp(
            static_cast<double>(elapsed.count()) /
                kVideoOverlayFadeDuration.count(), 0.0, 1.0);
        return transitionFrom + (transitionTo - transitionFrom) * fraction;
    }

    void transitionToOpacity(double target, Clock::time_point now) {
        const double current = currentOpacity(now);
        if ((target <= 0.0 && transitionTo <= 0.0) ||
            (target >= 1.0 && transitionTo >= 1.0))
            return;
        transitionFrom = current;
        transitionTo = target;
        transitionStart = now;
        transitionActive = true;
        dirty = true;
    }

    void parseEvent(const std::string& message, Clock::time_point now) {
        std::string name;
        std::string value;
        if (!jsonProperty(message, name, value)) return;
        if (name == "pause") {
            bool paused = state.paused;
            if (parseBool(value, paused) && paused != state.paused) {
                state.paused = paused;
                if (paused) transitionToOpacity(1.0, now);
                else visibleUntil = now + kVideoOverlayIdleTimeout;
                dirty = true;
            }
        } else if (name == "time-pos") {
            double seconds = 0.0;
            if (parseFiniteNumber(value, seconds)) {
                state.positionSeconds = std::max(0.0, seconds);
                state.hasPosition = true;
            } else {
                state.hasPosition = false;
            }
            dirty = true;
        } else if (name == "duration") {
            double seconds = 0.0;
            if (parseFiniteNumber(value, seconds) && seconds > 0.0) {
                state.durationSeconds = seconds;
                state.hasDuration = true;
            } else {
                state.hasDuration = false;
            }
            dirty = true;
        } else if (name == "playlist-pos") {
            char* end = nullptr;
            const long parsed = std::strtol(value.c_str(), &end, 10);
            if (end != value.c_str() && *end == '\0' && parsed >= 0 &&
                parsed <= 100000)
                state.playlistPosition = static_cast<int>(parsed);
            dirty = true;
        }
    }

    bool draw(double opacity) {
        if (fd < 0) return false;
        if (opacity <= 0.001) {
            if (!sentVisible) return true;
            bool removed = command(removeAssOverlayCommand());
            removed = command("{\"command\":[\"overlay-remove\"," +
                std::to_string(ARTWORK_OVERLAY_ID) + "]}") && removed;
            if (removed) {
                sentVisible = false;
                hasArtworkOverlay = false;
                lastArtworkOpacityBucket = -1;
            }
            return removed;
        }

        const auto events = renderVideoOverlayAss(state, opacity);
        if (!command(assOverlayCommand(joinAssEvents(events))))
            return false;
        const int opacityBucket = static_cast<int>(std::lround(opacity * 16.0));
        if (!artworkPixels.empty() &&
            (artworkDirty || opacityBucket != lastArtworkOpacityBucket)) {
            const std::string artworkFile = writeArtwork(opacity);
            if (!artworkFile.empty()) {
                const int requestId = nextArtworkRequestId++;
                const std::string artCommand =
                    "{\"command\":[\"overlay-add\"," +
                    std::to_string(ARTWORK_OVERLAY_ID) + "," +
                    std::to_string(kVideoOverlayArtworkX) + "," +
                    std::to_string(kVideoOverlayArtworkY) + "," +
                    jsonString(artworkFile) + ",0,\"bgra\"," +
                    std::to_string(kVideoOverlayArtworkWidth) + "," +
                    std::to_string(kVideoOverlayArtworkHeight) + "," +
                    std::to_string(kVideoOverlayArtworkWidth * 4) +
                    "],\"request_id\":" + std::to_string(requestId) + "}";
                if (!command(artCommand)) {
                    (void)unlink(artworkFile.c_str());
                    return false;
                }
                pendingArtworkFiles.emplace(requestId, artworkFile);
                hasArtworkOverlay = true;
                lastArtworkOpacityBucket = opacityBucket;
            } else if (hasArtworkOverlay) {
                if (!command("{\"command\":[\"overlay-remove\"," +
                             std::to_string(ARTWORK_OVERLAY_ID) + "]}"))
                    return false;
                hasArtworkOverlay = false;
            }
            artworkDirty = false;
        } else if (artworkPixels.empty() && hasArtworkOverlay) {
            if (!command("{\"command\":[\"overlay-remove\"," +
                         std::to_string(ARTWORK_OVERLAY_ID) + "]}"))
                return false;
            hasArtworkOverlay = false;
            lastArtworkOpacityBucket = -1;
        }
        sentVisible = true;
        return true;
    }

    bool poll(const std::string& path, Clock::time_point now) {
        if (fd < 0) {
            if (now < nextConnectAttempt) return false;
            nextConnectAttempt = now + std::chrono::milliseconds(250);
            if (!connect(path, now)) return false;
        }

        char buffer[4096];
        for (;;) {
            const ssize_t count = recv(fd, buffer, sizeof(buffer), MSG_DONTWAIT);
            if (count > 0) {
                receiveBuffer.append(buffer, static_cast<std::size_t>(count));
                if (receiveBuffer.size() > 65536) {
                    closeConnection();
                    return false;
                }
                std::size_t newline = std::string::npos;
                while ((newline = receiveBuffer.find('\n')) != std::string::npos) {
                    const std::string message = receiveBuffer.substr(0, newline);
                    receiveBuffer.erase(0, newline + 1);
                    int requestId = -1;
                    if (jsonRequestId(message, requestId)) {
                        const auto pending = pendingArtworkFiles.find(requestId);
                        if (pending != pendingArtworkFiles.end()) {
                            (void)unlink(pending->second.c_str());
                            pendingArtworkFiles.erase(pending);
                        }
                    }
                    parseEvent(message, now);
                }
                continue;
            }
            if (count == 0) {
                closeConnection();
                return false;
            }
            if (errno == EINTR) continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            closeConnection();
            return false;
        }

        const bool targetVisible = state.paused || state.seeking || now < visibleUntil;
        transitionToOpacity(targetVisible ? 1.0 : 0.0, now);
        double opacity = currentOpacity(now);
        if (transitionActive && now - transitionStart >= kVideoOverlayFadeDuration) {
            transitionActive = false;
            opacity = transitionTo;
            dirty = true;
        }

        const int opacityBucket = static_cast<int>(std::lround(opacity * 16.0));
        const int progressBucket = state.hasPosition
            ? static_cast<int>(std::floor(state.positionSeconds * 4.0)) : -1;
        const bool progressChanged = targetVisible &&
            progressBucket != lastProgressBucket;
        if (dirty || opacityBucket != lastOpacityBucket || progressChanged) {
            if (!draw(opacity)) {
                std::fprintf(stderr,
                    "KiddOS: MPV video overlay update failed; playback continues\n");
                closeConnection();
                return false;
            }
            lastOpacityBucket = opacityBucket;
            lastProgressBucket = progressBucket;
            dirty = false;
        }
        return true;
    }

    void beginActivity(Clock::time_point now, bool seeking) {
        state.seeking = seeking;
        visibleUntil = now + kVideoOverlayIdleTimeout;
        if (!state.paused) transitionToOpacity(1.0, now);
        dirty = true;
    }

    VideoOverlayState state;
    int fd = -1;
    std::string socketPath;
    std::string receiveBuffer;
    std::vector<unsigned char> artworkPixels;
    std::map<int, std::string> pendingArtworkFiles;
    int nextArtworkRequestId = 1000;
    Clock::time_point nextConnectAttempt{};
    Clock::time_point visibleUntil{};
    Clock::time_point transitionStart{};
    double transitionFrom = 0.0;
    double transitionTo = 1.0;
    bool transitionActive = false;
    bool sentVisible = false;
    bool hasArtworkOverlay = false;
    bool artworkDirty = true;
    bool dirty = true;
    int lastOpacityBucket = -1;
    int lastArtworkOpacityBucket = -1;
    int lastProgressBucket = -1;
};

MpvVideoOverlay::MpvVideoOverlay(VideoOverlayMetadata metadata)
    : impl_(new Impl(std::move(metadata))) {}

MpvVideoOverlay::~MpvVideoOverlay() { delete impl_; }

void MpvVideoOverlay::setMetadata(VideoOverlayMetadata metadata) {
    const bool artworkChanged = impl_->state.metadata.artworkPath !=
        metadata.artworkPath;
    impl_->state.metadata = std::move(metadata);
    if (artworkChanged) {
        (void)impl_->prepareArtwork();
        impl_->artworkDirty = true;
    }
    impl_->dirty = true;
}

void MpvVideoOverlay::setPlaylistIndex(int index) {
    impl_->state.playlistPosition = std::max(-1, index);
}

void MpvVideoOverlay::activity(Clock::time_point now, bool seeking) {
    impl_->beginActivity(now, seeking);
}

void MpvVideoOverlay::seekReleased(Clock::time_point now) {
    impl_->beginActivity(now, false);
}

void MpvVideoOverlay::cyclePresentation(Clock::time_point now) {
    impl_->state.presentation =
        nextVideoPresentation(impl_->state.presentation);
    impl_->dirty = true;
    impl_->beginActivity(now, impl_->state.seeking);
    if (impl_->fd >= 0 && !impl_->applyPresentation())
        impl_->closeConnection();
}

bool MpvVideoOverlay::sendCommand(const std::string& command) {
    return impl_->command(command);
}

bool MpvVideoOverlay::poll(const std::string& socketPath,
                           Clock::time_point now) {
    return impl_->poll(socketPath, now);
}

void MpvVideoOverlay::clear() {
    if (impl_->fd >= 0) {
        (void)impl_->command(removeAssOverlayCommand());
        (void)impl_->command("{\"command\":[\"overlay-remove\"," +
            std::to_string(ARTWORK_OVERLAY_ID) + "]}");
    }
    impl_->state.seeking = false;
    impl_->state.paused = false;
    impl_->visibleUntil = Clock::now();
    impl_->transitionToOpacity(0.0, Clock::now());
    impl_->dirty = true;
}

VideoPresentation MpvVideoOverlay::presentation() const {
    return impl_->state.presentation;
}

const VideoOverlayState& MpvVideoOverlay::state() const {
    return impl_->state;
}

} // namespace KiddosServices
