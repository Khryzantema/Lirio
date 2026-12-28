// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace cutefish::base {
class EventLoop;
class Process;
}

namespace store {

namespace flatpak {

using ProgressFn = std::function<void(int percent, std::string status)>;
using CancelFn = std::function<void()>;

bool isInstalled(const std::string& appId);
// Fast batch scan of installed app IDs across system and user installations.
std::unordered_set<std::string> installedIds();
// The application's icon exported by Flatpak, or empty.
std::string exportedIcon(const std::string& appId);
// Installs from Flathub into the user or system installation. Returns a cancel handle.
CancelFn install(const std::string& appId, ProgressFn progress,
                 std::function<void(int exitCode)> done, cutefish::base::EventLoop& loop,
                 bool system = false);
// Installs a local .flatpak, .flatpakref, or .flatpakrepo file into user or system installation.
CancelFn installLocal(const std::string& filePath, ProgressFn progress,
                      std::function<void(int exitCode)> done, cutefish::base::EventLoop& loop,
                      bool system = false);
// Updates an installed application or runtime. Returns a cancel handle.
CancelFn update(const std::string& appId, bool system, ProgressFn progress,
                std::function<void(int exitCode)> done, cutefish::base::EventLoop& loop);
// Uninstalls an installed application. Returns a cancel handle.
CancelFn uninstall(const std::string& appId, ProgressFn progress,
                   std::function<void(int exitCode)> done, cutefish::base::EventLoop& loop);

// An application or runtime with an update waiting, as the update list shows
// it. Runtimes are not in the AppStream catalogue, so their name comes from
// flatpak itself.
struct UpdateInfo
{
    std::string id;
    std::string name;
    std::string branch;
    std::string origin;
    bool runtime = false;
    bool system = false;
};

// Everything with an update available, in both installations.
void listUpdates(std::function<void(std::vector<UpdateInfo>)> done,
                 cutefish::base::EventLoop& loop);
void launch(const std::string& appId);

} // namespace flatpak

// Fetches application icons from Flathub on demand and caches them in
// ~/.cache/lirio-appstore/icons. A cached icon answers at once, from the
// caller's stack.
class IconLoader
{
public:
    explicit IconLoader(cutefish::base::EventLoop& loop);
    ~IconLoader();

    IconLoader(const IconLoader&) = delete;
    IconLoader& operator=(const IconLoader&) = delete;

    // 0 when the icon is already available and `ready` ran synchronously;
    // otherwise a token for cancel().
    uint64_t request(const std::string& appId, std::function<void(std::string)> ready);
    // Low-priority background preload (e.g. for rows near the viewport).
    void prefetch(const std::string& appId);
    void cancel(uint64_t token);

    std::string cachedPath(const std::string& appId) const;

private:
    struct Waiter
    {
        uint64_t token = 0;
        std::function<void(std::string)> ready;
    };

    void enqueuePriority(const std::string& appId);
    void enqueuePrefetch(const std::string& appId);
    void startNext();
    void finish(std::string appId, bool ok);
    void deliver(const std::string& appId, const std::string& path);

    cutefish::base::EventLoop& m_loop;
    std::string m_directory;
    std::deque<std::string> m_priorityQueue;
    std::deque<std::string> m_prefetchQueue;
    std::unordered_set<std::string> m_inPriority;
    std::unordered_set<std::string> m_inPrefetch;
    std::unordered_map<std::string, std::unique_ptr<cutefish::base::Process>> m_jobs;
    std::unordered_map<std::string, std::vector<Waiter>> m_waiters;
    std::unordered_map<uint64_t, std::string> m_tokenApp;
    // Resolved local paths cached in memory to avoid stat() storms on scroll.
    mutable std::unordered_map<std::string, std::string> m_pathCache;
    // Icons flathub has none of; the letter stays instead of asking again.
    std::unordered_set<std::string> m_failed;
    uint64_t m_nextToken = 1;
    int m_active = 0;
    static constexpr int kMaxActive = 8;
    static constexpr size_t kMaxPrefetchQueue = 64;
};

} // namespace store
