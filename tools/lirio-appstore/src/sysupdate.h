// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <functional>
#include <string>

namespace cutefish::base {
class EventLoop;
}

namespace store::sysupdate {

inline constexpr const char* kSystemUpdateId = "org.lirio.System";

struct SystemUpdateInfo {
    std::string currentVersion;
    std::string availableVersion;
    bool available = false;
    bool pendingReboot = false;
    std::string pendingVersion;
    int sizeMb = 0;
};

// Checks `lirio-update check --porcelain` without requiring root.
// Immediately reports unavailable on the Live ISO (/Data/.lirio-live-mode).
void check(std::function<void(SystemUpdateInfo)> done, cutefish::base::EventLoop& loop);

// Runs `pkexec /System/Binaries/lirio-update apply` with progress (0..100) and step status.
// Returns a cancel handle that terminates the updater process.
std::function<void()> apply(std::function<void(int, std::string)> progress,
                            std::function<void(int)> done,
                            cutefish::base::EventLoop& loop);

// Reboots the machine via systemd.
void rebootSystem();

} // namespace store::sysupdate
