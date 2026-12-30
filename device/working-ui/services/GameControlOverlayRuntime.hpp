// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>
#include <cstdlib>
#include <string>
#include <unistd.h>

namespace KiddosGames::GameControlOverlayRuntime {

inline constexpr char kSystemHookPath[] =
    "/usr/lib/kiddos/libkiddos-system-overlay.so";

inline bool isPreloadSeparator(char character) {
    return character == ':' || character == ' ' || character == '\t' ||
        character == '\n';
}

inline bool containsPreloadPath(const char* value, const char* path) {
    if (!value || !path || !*path) return false;
    const std::string wanted(path);
    const char* begin = value;
    while (*begin) {
        while (*begin && isPreloadSeparator(*begin)) ++begin;
        const char* end = begin;
        while (*end && !isPreloadSeparator(*end)) ++end;
        if (std::string(begin, end) == wanted) return true;
        begin = end;
    }
    return false;
}

inline std::string ldPreloadValue(const char* path, const char* inherited) {
    if (!path || !*path) return inherited ? inherited : "";
    if (!inherited || !*inherited) return path;
    if (containsPreloadPath(inherited, path)) return inherited;
    return std::string(path) + " " + inherited;
}

inline std::string ldPreloadValue(const char* inherited) {
    return ldPreloadValue(kSystemHookPath, inherited);
}

struct ActivationStatus {
    bool enabled;
    const char* reason;
    int errorNumber;
};

inline ActivationStatus activationStatus(const char* hookPath) {
    if (!hookPath || !*hookPath)
        return {false, "invalid-library-path", 0};
    if (access(hookPath, R_OK) != 0)
        return {false, "library-unreadable", errno};
    return {true, "ready", 0};
}

inline bool configureChildEnvironment(const char* cardPath,
                                      const char* hookPath,
                                      bool* inheritedPreloadRetained,
                                      std::string* failureReason) {
    if (inheritedPreloadRetained) *inheritedPreloadRetained = false;
    if (!cardPath || !*cardPath || !hookPath || !*hookPath) {
        if (failureReason) *failureReason = "invalid-ipc-or-library-path";
        return false;
    }
    if (access(hookPath, R_OK) != 0) {
        if (failureReason) *failureReason = "library-disappeared-before-exec";
        return false;
    }
    if (setenv("KIDDOS_CONTROL_CARD", cardPath, 1) != 0) {
        if (failureReason) *failureReason = "setenv-control-card-failed";
        return false;
    }
    const char* inherited = std::getenv("LD_PRELOAD");
    const bool hadInherited = inherited && *inherited;
    const std::string preload = ldPreloadValue(hookPath, inherited);
    if (setenv("LD_PRELOAD", preload.c_str(), 1) != 0) {
        unsetenv("KIDDOS_CONTROL_CARD");
        if (failureReason) *failureReason = "setenv-ld-preload-failed";
        return false;
    }
    if (inheritedPreloadRetained) *inheritedPreloadRetained = hadInherited;
    if (failureReason) failureReason->clear();
    return true;
}

} // namespace KiddosGames::GameControlOverlayRuntime
