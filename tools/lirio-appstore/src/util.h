#ifndef LIRIO_STORE_UTIL_H
#define LIRIO_STORE_UTIL_H

#include <string>
#include <string_view>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

namespace util {

inline std::string lower(std::string_view s) {
    std::string res;
    res.reserve(s.size());
    for (char c : s) {
        res.push_back(std::tolower(static_cast<unsigned char>(c)));
    }
    return res;
}

inline std::string dataHome() {
    if (const char* env = std::getenv("XDG_DATA_HOME")) {
        return env;
    }
    if (const char* home = std::getenv("HOME")) {
        return std::string(home) + "/.local/share";
    }
    return "/tmp";
}

inline std::string cacheHome() {
    if (const char* env = std::getenv("XDG_CACHE_HOME")) {
        return env;
    }
    if (const char* home = std::getenv("HOME")) {
        return std::string(home) + "/.cache";
    }
    return "/tmp";
}

inline bool isValidAppId(std::string_view id) {
    if (id.empty()) return false;
    if (id.front() == '-' || id.front() == '.') return false;
    if (id.find("..") != std::string_view::npos || id.find('/') != std::string_view::npos) return false;
    if (id.find('.') == std::string_view::npos) return false;

    for (char c : id) {
        if (!((c >= 'A' && c <= 'Z') ||
              (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') ||
              c == '_' || c == '.' || c == '-')) {
            return false;
        }
    }
    return true;
}

enum class ActionState {
    Install,
    Uninstall,
    Update,
    Installing,
    Uninstalling,
    Updating
};

struct ActionConfig {
    std::string label;
    bool enabled;
    bool destructive;
};

inline ActionConfig applyActionState(ActionState state, const std::string& trInstall, const std::string& trUninstall, const std::string& trUpdate, const std::string& trInstalling, const std::string& trUninstalling, const std::string& trUpdating) {
    switch (state) {
        case ActionState::Install:
            return {trInstall, true, false};
        case ActionState::Uninstall:
            return {trUninstall, true, true};
        case ActionState::Update:
            return {trUpdate, true, false};
        case ActionState::Installing:
            return {trInstalling, false, false};
        case ActionState::Uninstalling:
            return {trUninstalling, false, false};
        case ActionState::Updating:
            return {trUpdating, false, false};
    }
    return {"", false, false};
}

} // namespace util

#endif // LIRIO_STORE_UTIL_H
