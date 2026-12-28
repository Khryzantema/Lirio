// SPDX-License-Identifier: BSD-3-Clause

#include "sysupdate.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "base/process.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string_view>

namespace fs = std::filesystem;

namespace store::sysupdate {
namespace {

constexpr const char* kUpdaterBin = "/System/Binaries/lirio-update";

SystemUpdateInfo parsePorcelain(const std::string& output)
{
    SystemUpdateInfo info;
    size_t start = 0;
    while (start < output.size()) {
        const size_t end = output.find('\n', start);
        std::string line = output.substr(start, end == std::string::npos ? std::string::npos
                                                                         : end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
            line.pop_back();
        if (line.rfind("CURRENT=", 0) == 0)
            info.currentVersion = line.substr(8);
        else if (line.rfind("AVAILABLE=", 0) == 0)
            info.availableVersion = line.substr(10);
        else if (line == "UPDATE_AVAILABLE=yes")
            info.available = true;
        else if (line == "PENDING_REBOOT=yes")
            info.pendingReboot = true;
        else if (line.rfind("PENDING_VERSION=", 0) == 0)
            info.pendingVersion = line.substr(16);
        else if (line.rfind("SIZE_MB=", 0) == 0) {
            int mb = 0;
            const auto [ptr, ec] =
                std::from_chars(line.data() + 8, line.data() + line.size(), mb);
            if (ec == std::errc{} && ptr == line.data() + line.size() && mb > 0)
                info.sizeMb = mb;
        }
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    if (info.availableVersion.empty())
        info.available = false;
    return info;
}

} // namespace

void check(std::function<void(SystemUpdateInfo)> done, cutefish::base::EventLoop& loop)
{
    std::error_code ec;
    // Live ISO has no installed A/B/C disk slots; skip system update checks there.
    if (fs::exists("/Data/.lirio-live-mode", ec) || !fs::exists(kUpdaterBin, ec)) {
        if (done)
            done({});
        return;
    }

    auto* process = new cutefish::base::Process(&loop);
    process->onFinished = [process, &loop, done](int code, bool) {
        SystemUpdateInfo info;
        if (code == 0)
            info = parsePorcelain(process->standardOutput());
        if (done)
            done(std::move(info));
        loop.post([process] { delete process; });
    };

    if (!process->start(kUpdaterBin, {"check", "--porcelain"})) {
        delete process;
        if (done)
            done({});
    }
}

std::function<void()> apply(std::function<void(int, std::string)> progress,
                            std::function<void(int)> done,
                            cutefish::base::EventLoop& loop)
{
    struct State
    {
        bool cancelled = false;
        cutefish::base::Process* process = nullptr;
        std::string buffer;
        int lastPercent = 0;
        std::string lastStatus = cutefish::i18n::tr("Authenticating system update…");
    };

    auto state = std::make_shared<State>();
    auto* process = new cutefish::base::Process(&loop);
    state->process = process;

    if (progress)
        progress(0, state->lastStatus);

    process->onStandardOutput = [progress, state](std::string_view chunk) {
        std::fwrite(chunk.data(), 1, chunk.size(), stderr);
        std::fflush(stderr);
        if (!progress)
            return;
        state->buffer.append(chunk);
        size_t start = 0;
        bool changed = false;
        while (start < state->buffer.size()) {
            const size_t nl = state->buffer.find('\n', start);
            if (nl == std::string::npos)
                break;
            std::string line = state->buffer.substr(start, nl - start);
            while (!line.empty() && (line.back() == '\r' || line.back() == ' '))
                line.pop_back();
            if (line.rfind("PROGRESS ", 0) == 0) {
                int pct = 0;
                const auto [ptr, ec] =
                    std::from_chars(line.data() + 9, line.data() + line.size(), pct);
                if (ec == std::errc{}) {
                    const int clamped = std::clamp(pct, 0, 100);
                    if (clamped != state->lastPercent) {
                        state->lastPercent = clamped;
                        changed = true;
                    }
                }
            } else if (line.rfind(">>> ", 0) == 0 && line.size() > 4) {
                std::string step = line.substr(4);
                if (step != state->lastStatus) {
                    state->lastStatus = std::move(step);
                    changed = true;
                }
            }
            start = nl + 1;
        }
        if (start > 0)
            state->buffer.erase(0, start);
        if (state->buffer.size() > 4096)
            state->buffer.erase(0, state->buffer.size() - 4096);
        if (changed)
            progress(state->lastPercent, state->lastStatus);
    };
    process->onStandardError = [](std::string_view chunk) {
        std::fwrite(chunk.data(), 1, chunk.size(), stderr);
        std::fflush(stderr);
    };
    process->onFinished = [process, &loop, done, state](int code, bool) {
        if (state->process == process)
            state->process = nullptr;
        if (done)
            done(state->cancelled ? -2 : code);
        loop.post([process] { delete process; });
    };

    if (!process->start("pkexec", {kUpdaterBin, "apply"})) {
        state->process = nullptr;
        delete process;
        if (done)
            done(-1);
        return {};
    }

    return [state]() {
        if (state->cancelled)
            return;
        state->cancelled = true;
        if (state->process && state->process->isRunning())
            state->process->terminate();
    };
}

void rebootSystem()
{
    cutefish::base::Process::startDetached("systemctl", {"reboot"});
}

} // namespace store::sysupdate
