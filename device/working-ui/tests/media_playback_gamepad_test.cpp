#include "../services/MediaPlaybackGamepad.hpp"

#include <cassert>
#include <chrono>
#include <cstring>
#include <string>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <unistd.h>

namespace {

void sendLine(int fd, const std::string& line) {
    const std::string wire = line + '\n';
    std::size_t offset = 0;
    while (offset < wire.size()) {
        const ssize_t sent = send(fd, wire.data() + offset,
                                  wire.size() - offset, MSG_NOSIGNAL);
        assert(sent > 0);
        offset += static_cast<std::size_t>(sent);
    }
}

std::string receiveLine(int fd) {
    std::string result;
    char byte = 0;
    while (recv(fd, &byte, 1, 0) == 1 && byte != '\n')
        result.push_back(byte);
    return result;
}

void testPersistentPauseOverlayIpc() {
    sockaddr_un address{};
    address.sun_family = AF_UNIX;
    const std::string path = "/tmp/kiddos-pause-test-" +
                             std::to_string(getpid()) + ".sock";
    assert(path.size() < sizeof(address.sun_path));
    std::strncpy(address.sun_path, path.c_str(), sizeof(address.sun_path) - 1);

    const int server = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    assert(server >= 0);
    assert(bind(server, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0);
    assert(listen(server, 1) == 0);

    {
        KiddosServices::MpvPauseOverlay overlay;
        assert(overlay.poll(path));
        const int client = accept(server, nullptr, nullptr);
        assert(client >= 0);
        assert(receiveLine(client) ==
               KiddosServices::mpvPauseObserverCommand());

        sendLine(client,
            R"({"request_id":1,"error":"success"})"
            "\n"
            R"({"event":"property-change","id":17,"name":"pause","data":false})");
        assert(overlay.poll(path));
        assert(receiveLine(client) ==
               KiddosServices::mpvPauseOverlayRemoveCommand());

        for (int cycle = 0; cycle < 10; ++cycle) {
            sendLine(client,
                R"({"event":"property-change","id":17,"name":"pause","data":true})");
            assert(overlay.poll(path));
            assert(receiveLine(client) ==
                   KiddosServices::mpvPauseOverlayAddCommand());

            // A seek or another property notification must not remove the
            // persistent overlay while MPV continues reporting pause=true.
            sendLine(client,
                R"({"event":"property-change","id":18,"name":"volume","data":false})");
            assert(overlay.poll(path));
            pollfd noUnexpectedCommand{client, POLLIN, 0};
            assert(poll(&noUnexpectedCommand, 1, 20) == 0);

            sendLine(client,
                R"({"event":"property-change","id":17,"name":"pause","data":false})");
            assert(overlay.poll(path));
            assert(receiveLine(client) ==
                   KiddosServices::mpvPauseOverlayRemoveCommand());
        }
        close(client);
    }

    close(server);
    unlink(path.c_str());
}

} // namespace

int main() {
    input_event event{};
    event.type = EV_KEY;
    event.value = 1;

    event.code = BTN_EAST;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::TogglePause);
    assert(std::strcmp(KiddosServices::mpvCommandForMediaPlaybackAction(
                           KiddosServices::mediaPlaybackActionForEvent(event)),
                       R"({"command":["cycle","pause"]})") == 0);

    event.code = BTN_DPAD_LEFT;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);
    assert(std::strcmp(KiddosServices::mpvCommandForMediaPlaybackAction(
                           KiddosServices::mediaPlaybackActionForEvent(event)),
                       R"({"command":["osd-bar","seek",-10]})") == 0);
    event.code = BTN_DPAD_RIGHT;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::SeekForward);
    assert(std::strcmp(KiddosServices::mpvCommandForMediaPlaybackAction(
                           KiddosServices::mediaPlaybackActionForEvent(event)),
                       R"({"command":["osd-bar","seek",10]})") == 0);

    assert(std::strcmp(KiddosServices::mpvPauseObserverCommand(),
                       R"({"command":["observe_property",17,"pause"]})") == 0);
    assert(std::strcmp(KiddosServices::mpvPauseOverlayAddCommand(),
                       R"({"command":["osd-overlay",42,"ass-events","{\\an7\\pos(28,28)\\fs34\\bord3\\shad1\\1c&HFFFFFF&\\3c&H000000&}|| PAUSED"]})") == 0);
    assert(std::strcmp(KiddosServices::mpvPauseOverlayRemoveCommand(),
                       R"({"command":["osd-overlay",42,"none",""]})") == 0);

    bool paused = false;
    assert(KiddosServices::parseMpvPausePropertyChange(
        R"({"event":"property-change","id":17,"name":"pause","data":true})",
        paused));
    assert(paused);
    assert(KiddosServices::parseMpvPausePropertyChange(
        R"({"event":"property-change","id":17,"name":"pause","data":false})",
        paused));
    assert(!paused);
    assert(!KiddosServices::parseMpvPausePropertyChange(
        R"({"event":"property-change","id":17,"name":"volume","data":true})",
        paused));
    assert(!KiddosServices::parseMpvPausePropertyChange(
        R"({"event":"property-change","id":17,"name":"pause","data":"false"})",
        paused));
    testPersistentPauseOverlayIpc();

    using Controls = KiddosServices::MediaPlaybackControls;
    using Clock = Controls::Clock;
    const auto start = Clock::time_point{};
    Controls controls;
    input_event heldLeft{};
    heldLeft.type = EV_KEY;
    heldLeft.code = BTN_DPAD_LEFT;
    heldLeft.value = 1;
    assert(controls.handleEvent(heldLeft, start) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);
    assert(controls.hasHeldSeek());
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(399)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(400)) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);

    // Kernel repeat events and duplicate value-1 presses do not create extra
    // seeks or reset the application-controlled repeat timer.
    heldLeft.value = 2;
    assert(controls.handleEvent(heldLeft, start + std::chrono::milliseconds(450)) ==
           KiddosServices::MediaPlaybackAction::None);
    heldLeft.value = 1;
    assert(controls.handleEvent(heldLeft, start + std::chrono::milliseconds(450)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(599)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(600)) ==
           KiddosServices::MediaPlaybackAction::SeekBackward);

    heldLeft.value = 0;
    assert(controls.handleEvent(heldLeft, start + std::chrono::milliseconds(610)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(!controls.hasHeldSeek());
    assert(controls.repeatIfDue(start + std::chrono::seconds(5)) ==
           KiddosServices::MediaPlaybackAction::None);

    input_event heldRight{};
    heldRight.type = EV_KEY;
    heldRight.code = BTN_DPAD_RIGHT;
    heldRight.value = 1;
    assert(controls.handleEvent(heldRight, start + std::chrono::seconds(6)) ==
           KiddosServices::MediaPlaybackAction::SeekForward);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(6399)) ==
           KiddosServices::MediaPlaybackAction::None);
    assert(controls.repeatIfDue(start + std::chrono::milliseconds(6400)) ==
           KiddosServices::MediaPlaybackAction::SeekForward);
    controls.clearHeldSeek();
    assert(!controls.hasHeldSeek());
    assert(controls.repeatIfDue(start + std::chrono::seconds(20)) ==
           KiddosServices::MediaPlaybackAction::None);

    event.code = BTN_SOUTH;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::None);
    event.code = BTN_EAST;
    event.value = 2;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::None);
    event.value = 1;
    event.type = EV_ABS;
    assert(KiddosServices::mediaPlaybackActionForEvent(event) ==
           KiddosServices::MediaPlaybackAction::None);
}
