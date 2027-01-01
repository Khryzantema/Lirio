// SPDX-License-Identifier: BSD-3-Clause

#include "flatpak.h"
#include "appimage.h"
#include "util.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "base/paths.h"
#include "base/process.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <filesystem>
#include <pty.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
using cutefish::i18n::tr;

namespace store {
namespace {

std::string dataHome()
{
    if (const char* value = std::getenv("XDG_DATA_HOME"); value && *value)
        return value;
    return cutefish::base::paths::dataHome();
}

std::string cacheHome()
{
    if (const char* value = std::getenv("XDG_CACHE_HOME"); value && *value)
        return value;
    return cutefish::base::paths::cacheHome();
}

std::vector<std::string> dataDirectories()
{
    std::vector<std::string> directories;
    directories.push_back(dataHome());
    if (const char* value = std::getenv("XDG_DATA_DIRS"); value && *value) {
        std::string list = value;
        size_t start = 0;
        while (start <= list.size()) {
            const size_t end = list.find(':', start);
            const std::string part = list.substr(start, end == std::string::npos ? std::string::npos
                                                                                 : end - start);
            if (!part.empty())
                directories.push_back(part);
            if (end == std::string::npos)
                break;
            start = end + 1;
        }
    } else {
        directories.push_back("/usr/local/share");
        directories.push_back("/usr/share");
    }
    directories.push_back("/var/lib/flatpak/exports/share");
    directories.push_back(dataHome() + "/flatpak/exports/share");
    return directories;
}

const char* const kIconSizes[] = {"128x128", "256x256", "64x64", "scalable"};
const char* const kIconSuffixes[] = {".png", ".svg"};

} // namespace

namespace flatpak {

bool isInstalled(const std::string& appId)
{
    if (!util::isValidAppId(appId))
        return false;
    const std::vector<std::string> roots{"/var/lib/flatpak", dataHome() + "/flatpak"};
    for (const std::string& root : roots) {
        std::error_code error;
        if (fs::exists(root + "/app/" + appId + "/current/active", error))
            return true;
    }
    return false;
}

std::unordered_set<std::string> installedIds()
{
    std::unordered_set<std::string> ids;
    const std::vector<std::string> roots{"/var/lib/flatpak/app", dataHome() + "/flatpak/app"};
    std::error_code error;
    for (const std::string& root : roots) {
        if (!fs::is_directory(root, error))
            continue;
        for (const auto& entry : fs::directory_iterator(root, error)) {
            if (!entry.is_directory(error))
                continue;
            const std::string id = entry.path().filename().string();
            if (util::isValidAppId(id) && fs::exists(entry.path() / "current/active", error))
                ids.insert(id);
        }
    }
    return ids;
}

std::string exportedIcon(const std::string& appId)
{
    if (!util::isValidAppId(appId))
        return {};
    std::error_code error;
    for (const std::string& base : dataDirectories()) {
        const std::vector<std::string> roots{base + "/flatpak/exports/share/icons",
                                             base + "/icons"};
        for (const std::string& root : roots) {
            for (const char* size : kIconSizes) {
                for (const char* suffix : kIconSuffixes) {
                    const std::string path =
                        root + "/hicolor/" + size + "/apps/" + appId + suffix;
                    if (fs::is_regular_file(path, error))
                        return path;
                }
            }
        }
    }
    return {};
}

namespace {

struct CancelState
{
    bool cancelled = false;
    cutefish::base::Process* process = nullptr;
    pid_t ptyPid = -1;
};

struct ProgressParser
{
    std::string buffer;
    std::unordered_map<int, std::string> stepRefs;
    int currentStep = 0;
    int totalSteps = 0;
    int lastPercent = -1;
    std::string lastStatus;

    static std::string stripAnsi(std::string_view sv)
    {
        std::string out;
        out.reserve(sv.size());
        for (size_t i = 0; i < sv.size(); ++i) {
            if (sv[i] == '\x1b' && i + 1 < sv.size()) {
                if (sv[i + 1] == '[') {
                    i += 2;
                    while (i < sv.size() && !(sv[i] >= '@' && sv[i] <= '~'))
                        ++i;
                    continue;
                }
                ++i;
                continue;
            }
            out.push_back(sv[i]);
        }
        return out;
    }

    static std::string trim(std::string_view sv)
    {
        size_t a = 0;
        while (a < sv.size() && (sv[a] == ' ' || sv[a] == '\t' || sv[a] == '\r' || sv[a] == '\n'))
            ++a;
        size_t b = sv.size();
        while (b > a && (sv[b - 1] == ' ' || sv[b - 1] == '\t' || sv[b - 1] == '\r' || sv[b - 1] == '\n'))
            --b;
        return std::string(sv.substr(a, b - a));
    }

    static std::string describeRef(const std::string& ref)
    {
        if (ref.rfind("org.freedesktop.Platform", 0) == 0
            || ref.rfind("org.gnome.Platform", 0) == 0
            || ref.rfind("org.kde.Platform", 0) == 0
            || ref.rfind("org.freedesktop.Sdk", 0) == 0) {
            return "runtime " + ref;
        }
        return ref;
    }

    void parseLine(const std::string& line, const ProgressFn& cb)
    {
        if (line.empty())
            return;

        // 1) Detect numbered ref table lines like:
        //    "1. [|] org.freedesktop.Platform.GL.default 25.08 ..."
        //    "2.     app.zen_browser.zen                 stable ..."
        {
            size_t i = 0;
            int idx = 0;
            while (i < line.size() && std::isdigit(static_cast<unsigned char>(line[i]))) {
                idx = idx * 10 + (line[i] - '0');
                ++i;
            }
            if (idx > 0 && idx < 200 && i < line.size() && line[i] == '.') {
                // Find the first token that looks like a Flatpak ref (contains '.')
                size_t tok = i + 1;
                while (tok < line.size()) {
                    while (tok < line.size() && (line[tok] == ' ' || line[tok] == '\t'))
                        ++tok;
                    size_t end = tok;
                    while (end < line.size() && line[end] != ' ' && line[end] != '\t')
                        ++end;
                    const std::string token = line.substr(tok, end - tok);
                    if (token.find('.') != std::string::npos && util::isValidAppId(token)) {
                        stepRefs[idx] = token;
                        if (idx > totalSteps)
                            totalSteps = idx;
                        break;
                    }
                    tok = end;
                }
            }
        }

        // 2) Detect "Installing X/Y" / "Instalando X/Y" / "Updating X/Y" / "Atualizando X/Y"
        std::string verb;
        if (line.find("Instalando") != std::string::npos || line.find("Installing") != std::string::npos)
            verb = "Instalando";
        else if (line.find("Atualizando") != std::string::npos || line.find("Updating") != std::string::npos)
            verb = "Atualizando";
        else if (line.find("Desinstalando") != std::string::npos || line.find("Uninstalling") != std::string::npos)
            verb = "Removendo";
        else if (line.find("Baixando") != std::string::npos || line.find("Downloading") != std::string::npos)
            verb = "Baixando";
        else if (line.find("Procurando") != std::string::npos || line.find("Looking for") != std::string::npos)
            verb = "Preparando";

        // Parse X/Y fraction if present
        for (size_t s = 0; s < line.size(); ++s) {
            if (line[s] == '/' && s > 0 && s + 1 < line.size()
                && std::isdigit(static_cast<unsigned char>(line[s - 1]))
                && std::isdigit(static_cast<unsigned char>(line[s + 1]))) {
                size_t a = s;
                while (a > 0 && std::isdigit(static_cast<unsigned char>(line[a - 1])))
                    --a;
                size_t b = s + 1;
                while (b < line.size() && std::isdigit(static_cast<unsigned char>(line[b])))
                    ++b;
                int step = 0, total = 0;
                const auto r1 = std::from_chars(line.data() + a, line.data() + s, step);
                const auto r2 = std::from_chars(line.data() + s + 1, line.data() + b, total);
                if (r1.ec == std::errc{} && r2.ec == std::errc{} && step >= 1 && total >= step && total < 200) {
                    currentStep = step;
                    totalSteps = total;
                    break;
                }
            }
        }

        // 3) Parse percentage if present
        int stepPct = -1;
        const size_t percentPos = line.rfind('%');
        if (percentPos != std::string::npos && percentPos > 0) {
            size_t from = percentPos;
            while (from > 0 && std::isdigit(static_cast<unsigned char>(line[from - 1])))
                --from;
            if (from < percentPos) {
                int pct = 0;
                const auto [ptr, ec] = std::from_chars(line.data() + from, line.data() + percentPos, pct);
                if (ec == std::errc{})
                    stepPct = std::clamp(pct, 0, 100);
            }
        }

        std::string status = lastStatus;
        if (!verb.empty()) {
            if (currentStep > 0 && totalSteps > 0) {
                auto it = stepRefs.find(currentStep);
                if (it != stepRefs.end()) {
                    status = verb + " " + describeRef(it->second) + " (" + std::to_string(currentStep)
                             + "/" + std::to_string(totalSteps) + ")…";
                } else {
                    status = verb + " componente " + std::to_string(currentStep) + "/"
                             + std::to_string(totalSteps) + "…";
                }
            } else if (verb == "Preparando") {
                status = "Procurando dependências…";
            } else {
                status = verb + "…";
            }
        }

        int overallPct = lastPercent < 0 ? 0 : lastPercent;
        if (stepPct >= 0) {
            if (totalSteps > 1 && currentStep >= 1 && currentStep <= totalSteps) {
                overallPct = std::clamp(((currentStep - 1) * 100 + stepPct) / totalSteps, 0, 100);
            } else {
                overallPct = stepPct;
            }
        }

        if (overallPct != lastPercent || status != lastStatus) {
            lastPercent = overallPct;
            lastStatus = status;
            if (cb)
                cb(overallPct, status);
        }
    }

    void feed(std::string_view chunk, const ProgressFn& cb)
    {
        buffer.append(stripAnsi(chunk));
        size_t start = 0;
        while (start < buffer.size()) {
            const size_t sep = buffer.find_first_of("\r\n", start);
            if (sep == std::string::npos)
                break;
            const std::string line = trim(std::string_view(buffer).substr(start, sep - start));
            if (!line.empty())
                parseLine(line, cb);
            start = sep + 1;
        }
        if (start > 0)
            buffer.erase(0, start);
        if (buffer.size() > 4096)
            buffer.erase(0, buffer.size() - 4096);
        // Also parse trailing partial line if it already contains a percentage (e.g. PTY progress bar without trailing \r yet)
        if (!buffer.empty() && buffer.find('%') != std::string::npos) {
            const std::string partial = trim(buffer);
            if (!partial.empty())
                parseLine(partial, cb);
        }
    }
};

// Runs flatpak inside a pseudo-terminal (PTY) so flatpak enables its real-time
// percentage progress output instead of suppressing it on a pipe.
// When `elevate` is true (--system mutations), runs via `pkexec /System/Binaries/flatpak`
// so the graphical Polkit agent prompts for administrator authentication up front
// instead of failing at the end of a download with flatpak-system-helper Deploy denied.
void runWithPty(cutefish::base::EventLoop& loop, const std::vector<std::string>& arguments,
                std::function<void(int)> done, ProgressFn progress,
                std::shared_ptr<CancelState> cancelState, bool elevate = false)
{
    if (cancelState && cancelState->cancelled) {
        if (done)
            done(-2);
        return;
    }

    struct winsize ws {};
    ws.ws_col = 120;
    ws.ws_row = 30;

    int masterFd = -1;
    int slaveFd = -1;
    if (openpty(&masterFd, &slaveFd, nullptr, nullptr, &ws) < 0) {
        if (done)
            done(-1);
        return;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        close(masterFd);
        close(slaveFd);
        if (done)
            done(-1);
        return;
    }

    if (pid == 0) {
        close(masterFd);
        // Detach from any controlling terminal and bind stdin to /dev/null so
        // flatpak sees isatty(STDIN_FILENO) == 0 and does NOT register its CLI
        // text Polkit agent (FlatpakPolkitAgentTextListener). That allows the
        // desktop graphical Polkit agent (cutefish-polkit-agent) to prompt for
        // administrator authentication on --system operations, while stdout and
        // stderr stay on the PTY so flatpak still emits real-time progress %.
        setsid();
        const int devnull = open("/dev/null", O_RDONLY);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            if (devnull > STDERR_FILENO)
                close(devnull);
        }
        dup2(slaveFd, STDOUT_FILENO);
        dup2(slaveFd, STDERR_FILENO);
        if (slaveFd > STDERR_FILENO)
            close(slaveFd);

        setenv("TERM", "xterm", 1);
        setenv("COLUMNS", "120", 1);
        std::vector<char*> argv;
        argv.reserve(arguments.size() + 3);
        const char* program = elevate ? "pkexec" : "flatpak";
        argv.push_back(const_cast<char*>(program));
        if (elevate)
            argv.push_back(const_cast<char*>("/System/Binaries/flatpak"));
        for (const std::string& arg : arguments)
            argv.push_back(const_cast<char*>(arg.c_str()));
        argv.push_back(nullptr);
        execvp(program, argv.data());
        _exit(127);
    }

    close(slaveFd);

    const int flags = fcntl(masterFd, F_GETFL, 0);
    if (flags >= 0)
        fcntl(masterFd, F_SETFL, flags | O_NONBLOCK);
    fcntl(masterFd, F_SETFD, FD_CLOEXEC);

    if (cancelState)
        cancelState->ptyPid = pid;

    struct PtyJob
    {
        int masterFd = -1;
        int watchId = 0;
        pid_t pid = -1;
        bool finished = false;
        ProgressParser parser;
        ProgressFn progress;
        std::function<void(int)> done;
        std::shared_ptr<CancelState> cancelState;
    };

    auto job = std::make_shared<PtyJob>();
    job->masterFd = masterFd;
    job->pid = pid;
    job->progress = std::move(progress);
    job->done = std::move(done);
    job->cancelState = std::move(cancelState);

    auto finishJob = [job, &loop]() {
        if (job->finished)
            return;
        job->finished = true;
        if (job->watchId) {
            loop.unwatch(job->watchId);
            job->watchId = 0;
        }
        if (job->masterFd >= 0) {
            close(job->masterFd);
            job->masterFd = -1;
        }
        int status = 0;
        int code = -1;
        while (waitpid(job->pid, &status, 0) < 0) {
            if (errno != EINTR)
                break;
        }
        if (WIFEXITED(status))
            code = WEXITSTATUS(status);
        else if (WIFSIGNALED(status))
            code = 128 + WTERMSIG(status);
        if (job->cancelState && job->cancelState->ptyPid == job->pid)
            job->cancelState->ptyPid = -1;
        if (job->cancelState && job->cancelState->cancelled)
            code = -2;
        if (job->done)
            job->done(code);
    };

    job->watchId = loop.watch(masterFd, EPOLLIN | EPOLLHUP | EPOLLERR,
                              [job, finishJob](uint32_t) {
                                  char buf[4096];
                                  while (true) {
                                      const ssize_t n = read(job->masterFd, buf, sizeof(buf));
                                      if (n > 0) {
                                          std::fwrite(buf, 1, size_t(n), stderr);
                                          std::fflush(stderr);
                                          job->parser.feed(std::string_view(buf, size_t(n)),
                                                           job->progress);
                                          continue;
                                      }
                                      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
                                          return;
                                      // EOF or EIO (slave closed) -> child exited
                                      finishJob();
                                      return;
                                  }
                              });
}

// Runs flatpak and hands its end to `done` on the loop. With `progress`, the
// output goes to the terminal too and both percentages and step descriptions
// are parsed out of it.
void run(cutefish::base::EventLoop& loop, const std::vector<std::string>& arguments,
         std::function<void(int, const std::string&)> done,
         ProgressFn progress = {},
         std::shared_ptr<CancelState> cancelState = nullptr,
         bool elevate = false)
{
    if (cancelState && cancelState->cancelled) {
        if (done)
            done(-2, {});
        return;
    }

    auto* process = new cutefish::base::Process(&loop);
    if (cancelState)
        cancelState->process = process;

    if (progress) {
        auto parser = std::make_shared<ProgressParser>();
        process->onStandardOutput = [progress, parser](std::string_view chunk) {
            std::fwrite(chunk.data(), 1, chunk.size(), stderr);
            std::fflush(stderr);
            parser->feed(chunk, progress);
        };
    }
    process->onStandardError = [](std::string_view chunk) {
        std::fwrite(chunk.data(), 1, chunk.size(), stderr);
        std::fflush(stderr);
    };
    process->onFinished = [process, &loop, done, cancelState](int code, bool) {
        if (cancelState && cancelState->process == process)
            cancelState->process = nullptr;
        const std::string output = process->standardOutput();
        if (done)
            done(cancelState && cancelState->cancelled ? -2 : code, output);
        // The loop holds the process until its callback has returned.
        loop.post([process] { delete process; });
    };

    std::vector<std::string> execArgs;
    if (elevate) {
        execArgs.reserve(arguments.size() + 1);
        execArgs.push_back("/System/Binaries/flatpak");
        execArgs.insert(execArgs.end(), arguments.begin(), arguments.end());
    }
    if (!process->start(elevate ? "pkexec" : "flatpak", elevate ? execArgs : arguments)) {
        if (cancelState && cancelState->process == process)
            cancelState->process = nullptr;
        delete process;
        if (done)
            done(-1, {});
    }
}

CancelFn makeCancelHandle(std::shared_ptr<CancelState> state)
{
    return [state = std::move(state)]() {
        if (!state || state->cancelled)
            return;
        state->cancelled = true;
        if (state->process && state->process->isRunning())
            state->process->terminate();
        if (state->ptyPid > 0)
            ::kill(state->ptyPid, SIGTERM);
    };
}

std::vector<std::string> outputLines(const std::string& output)
{
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < output.size()) {
        const size_t end = output.find('\n', start);
        std::string line = output.substr(start, end == std::string::npos ? std::string::npos
                                                                        : end - start);
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
            line.pop_back();
        size_t first = 0;
        while (first < line.size() && (line[first] == ' ' || line[first] == '\t'))
            ++first;
        line.erase(0, first);
        if (!line.empty())
            lines.push_back(std::move(line));
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return lines;
}

// The tab-separated fields of a `flatpak --columns` line.
std::vector<std::string> splitTabs(const std::string& line)
{
    std::vector<std::string> fields;
    size_t start = 0;
    while (true) {
        const size_t end = line.find('\t', start);
        fields.push_back(line.substr(start, end == std::string::npos ? std::string::npos
                                                                    : end - start));
        if (end == std::string::npos)
            break;
        start = end + 1;
    }
    return fields;
}

} // namespace

CancelFn install(const std::string& appId, ProgressFn progress,
                 std::function<void(int)> done, cutefish::base::EventLoop& loop,
                 bool system)
{
    if (!util::isValidAppId(appId)) {
        if (done)
            done(-1);
        return {};
    }
    auto cancelState = std::make_shared<CancelState>();
    if (progress)
        progress(0, tr("Preparing installation…"));
    if (system) {
        // System Flathub remote is pre-configured; elevate via pkexec so Polkit
        // prompts via cutefish-polkit-agent before downloading.
        runWithPty(loop,
                   {"install", "--system", "--assumeyes", "--", "flathub", appId},
                   done, progress, cancelState, /*elevate=*/true);
        return makeCancelHandle(cancelState);
    }
    // The image configures Flathub for the system installation only, and
    // `install --user` looks at the user's own remotes. Adding it is a no-op
    // when it already exists, so it is cheaper to ask every time than to track.
    run(loop,
        {"remote-add", "--user", "--if-not-exists", "flathub",
         "/System/Resources/flathub.flatpakrepo"},
        [appId, progress, done, cancelState, &loop](int, const std::string&) {
            if (cancelState->cancelled) {
                if (done)
                    done(-2);
                return;
            }
            runWithPty(loop,
                       {"install", "--user", "--assumeyes", "--", "flathub", appId},
                       done, progress, cancelState);
        },
        {}, cancelState);
    return makeCancelHandle(cancelState);
}

CancelFn installLocal(const std::string& filePath, ProgressFn progress,
                      std::function<void(int)> done, cutefish::base::EventLoop& loop,
                      bool system)
{
    std::error_code ec;
    if (filePath.empty() || !fs::is_regular_file(filePath, ec)) {
        if (done)
            done(-1);
        return {};
    }
    auto cancelState = std::make_shared<CancelState>();
    const std::string ext = util::lower(fs::path(filePath).extension().string());
    const std::string scopeFlag = system ? "--system" : "--user";

    if (ext == ".flatpakrepo") {
        if (progress)
            progress(20, tr("Adding Flatpak repository…"));
        const std::string repoName = fs::path(filePath).stem().string();
        run(loop, {"remote-add", scopeFlag, "--if-not-exists", repoName, filePath},
            [done, progress](int code, const std::string&) {
                if (progress && code == 0)
                    progress(100, tr("Repository added"));
                if (done)
                    done(code);
            },
            {}, cancelState, /*elevate=*/system);
        return makeCancelHandle(cancelState);
    }

    if (progress)
        progress(0, tr("Preparing Flatpak installation…"));
    if (system) {
        runWithPty(loop, {"install", "--system", "--assumeyes", "--", filePath},
                   done, progress, cancelState, /*elevate=*/true);
        return makeCancelHandle(cancelState);
    }
    run(loop,
        {"remote-add", "--user", "--if-not-exists", "flathub",
         "/System/Resources/flathub.flatpakrepo"},
        [filePath, progress, done, cancelState, &loop](int, const std::string&) {
            if (cancelState->cancelled) {
                if (done)
                    done(-2);
                return;
            }
            runWithPty(loop, {"install", "--user", "--assumeyes", "--", filePath},
                       done, progress, cancelState);
        },
        {}, cancelState);
    return makeCancelHandle(cancelState);
}

CancelFn update(const std::string& appId, bool system, ProgressFn progress,
                std::function<void(int)> done, cutefish::base::EventLoop& loop)
{
    if (!util::isValidAppId(appId)) {
        if (done)
            done(-1);
        return {};
    }
    auto cancelState = std::make_shared<CancelState>();
    if (progress)
        progress(0, tr("Checking update…"));
    std::vector<std::string> arguments{"update", system ? "--system" : "--user",
                                       "--assumeyes", "--", appId};

    runWithPty(loop, arguments, done, progress, cancelState, /*elevate=*/system);
    return makeCancelHandle(cancelState);
}

CancelFn uninstall(const std::string& appId, ProgressFn progress,
                   std::function<void(int)> done, cutefish::base::EventLoop& loop)
{
    if (!util::isValidAppId(appId)) {
        if (done)
            done(-1);
        return {};
    }
    std::error_code error;
    const bool isUser = fs::exists(dataHome() + "/flatpak/app/" + appId + "/current/active", error);
    const bool isSystem = !isUser && fs::exists("/var/lib/flatpak/app/" + appId + "/current/active", error);
    auto cancelState = std::make_shared<CancelState>();
    if (progress)
        progress(0, tr("Removing application…"));

    std::vector<std::string> arguments{"uninstall", isSystem ? "--system" : "--user",
                                       "--assumeyes", "--", appId};

    runWithPty(loop, arguments, done, progress, cancelState, /*elevate=*/isSystem);
    return makeCancelHandle(cancelState);
}

void listUpdates(std::function<void(std::vector<UpdateInfo>)> done,
                 cutefish::base::EventLoop& loop)
{
    auto updates = std::make_shared<std::vector<UpdateInfo>>();

    auto collect = [updates](bool system, const std::string& output) {
        for (const std::string& line : outputLines(output)) {
            const std::vector<std::string> fields = splitTabs(line);
            if (fields.size() < 6 || !util::isValidAppId(fields[0]))
                continue;
            UpdateInfo info;
            info.id = fields[0];
            info.name = fields[1].empty() ? fields[0] : fields[1];
            info.branch = fields[2];
            info.origin = fields[3];
            info.runtime = fields[5].rfind("runtime/", 0) == 0;
            info.system = system;
            // A user copy answers for the item when both have it; preserve distinct branches.
            const bool duplicate =
                std::any_of(updates->begin(), updates->end(),
                            [&info](const UpdateInfo& other) {
                                return other.id == info.id && other.branch == info.branch;
                            });
            if (!duplicate)
                updates->push_back(std::move(info));
        }
    };

    auto finish = [updates, done] {
        // Applications first, then the runtimes they depend on.
        std::stable_sort(updates->begin(), updates->end(),
                         [](const UpdateInfo& a, const UpdateInfo& b) {
                             if (a.runtime != b.runtime)
                                 return !a.runtime;
                             return a.name < b.name;
                         });
        if (done)
            done(std::move(*updates));
    };

    // One installation at a time: flatpak locks its caches while it reads
    // them, and two at once trip over each other.
    run(loop,
        {"remote-ls", "--user", "--updates",
         "--columns=application,name,branch,origin,version,ref"},
        [&loop, collect, finish](int code, const std::string& output) {
            if (code == 0)
                collect(false, output);
            run(loop,
                {"remote-ls", "--system", "--updates",
                 "--columns=application,name,branch,origin,version,ref"},
                [collect, finish](int systemCode, const std::string& systemOutput) {
                    if (systemCode == 0)
                        collect(true, systemOutput);
                    finish();
                });
        });
}

void launch(const std::string& appId)
{
    if (!util::isValidAppId(appId))
        return;
    cutefish::base::Process::startDetached("flatpak", {"run", "--", appId});
}

} // namespace flatpak

IconLoader::IconLoader(cutefish::base::EventLoop& loop)
    : m_loop(loop)
{
    m_directory = cacheHome() + "/lirio-appstore/icons";
    std::error_code error;
    fs::create_directories(m_directory, error);
}

IconLoader::~IconLoader() = default;

std::string IconLoader::cachedPath(const std::string& appId) const
{
    if (appimage::isAppImageId(appId))
        return appimage::iconPathForId(appId);
    if (!util::isValidAppId(appId))
        return {};
    if (auto it = m_pathCache.find(appId); it != m_pathCache.end())
        return it->second;

    const std::string exported = flatpak::exportedIcon(appId);
    if (!exported.empty()) {
        m_pathCache[appId] = exported;
        return exported;
    }
    const std::string cached = m_directory + "/" + appId + ".png";
    std::error_code error;
    if (fs::is_regular_file(cached, error)) {
        m_pathCache[appId] = cached;
        return cached;
    }
    return {};
}

uint64_t IconLoader::request(const std::string& appId, std::function<void(std::string)> ready)
{
    if (appimage::isAppImageId(appId)) {
        const std::string p = appimage::iconPathForId(appId);
        if (!p.empty() && ready)
            ready(p);
        return 0;
    }
    if (!util::isValidAppId(appId))
        return 0;

    const std::string available = cachedPath(appId);
    if (!available.empty()) {
        if (ready)
            ready(available);
        return 0;
    }

    // Flathub already said it has no picture for this one.
    if (m_failed.find(appId) != m_failed.end())
        return 0;

    const uint64_t token = m_nextToken++;
    m_waiters[appId].push_back({token, std::move(ready)});
    m_tokenApp[token] = appId;
    if (m_jobs.find(appId) == m_jobs.end())
        enqueuePriority(appId);
    return token;
}

void IconLoader::prefetch(const std::string& appId)
{
    if (!util::isValidAppId(appId))
        return;
    if (m_failed.find(appId) != m_failed.end())
        return;
    if (!cachedPath(appId).empty())
        return;
    if (m_jobs.find(appId) != m_jobs.end())
        return;
    if (m_inPriority.find(appId) != m_inPriority.end()
        || m_inPrefetch.find(appId) != m_inPrefetch.end())
        return;
    enqueuePrefetch(appId);
}

void IconLoader::cancel(uint64_t token)
{
    const auto found = m_tokenApp.find(token);
    if (found == m_tokenApp.end())
        return;
    auto& waiters = m_waiters[found->second];
    waiters.erase(std::remove_if(waiters.begin(), waiters.end(),
                                 [token](const Waiter& waiter) { return waiter.token == token; }),
                  waiters.end());
    m_tokenApp.erase(found);
}

void IconLoader::enqueuePriority(const std::string& appId)
{
    if (m_inPriority.find(appId) != m_inPriority.end())
        return;
    // LIFO push_front so newly visible icons on screen always download before scrolled-past ones.
    m_priorityQueue.push_front(appId);
    m_inPriority.insert(appId);
    startNext();
}

void IconLoader::enqueuePrefetch(const std::string& appId)
{
    if (m_prefetchQueue.size() >= kMaxPrefetchQueue) {
        m_inPrefetch.erase(m_prefetchQueue.front());
        m_prefetchQueue.pop_front();
    }
    // FIFO push_back so items immediately below the fold download first.
    m_prefetchQueue.push_back(appId);
    m_inPrefetch.insert(appId);
    startNext();
}

void IconLoader::startNext()
{
    while (m_active < kMaxActive && (!m_priorityQueue.empty() || !m_prefetchQueue.empty())) {
        std::string appId;
        if (!m_priorityQueue.empty()) {
            appId = std::move(m_priorityQueue.front());
            m_priorityQueue.pop_front();
            m_inPriority.erase(appId);
        } else {
            appId = std::move(m_prefetchQueue.front());
            m_prefetchQueue.pop_front();
            m_inPrefetch.erase(appId);
        }

        if (m_jobs.find(appId) != m_jobs.end() || !cachedPath(appId).empty())
            continue;

        const std::string target = m_directory + "/" + appId + ".png";
        const std::string temporary = target + ".part";
        const std::string url =
            "https://dl.flathub.org/repo/appstream/x86_64/icons/128x128/" + appId + ".png";

        auto process = std::make_unique<cutefish::base::Process>(&m_loop);
        process->onFinished = [this, appId](int code, bool) { finish(appId, code == 0); };
        const bool started = process->start("curl", {"-fsSLg", "--connect-timeout", "10",
                                                     "--max-time", "45", "-o", temporary, "--", url});

        if (!started || !process->isRunning()) {
            m_failed.insert(appId);
            deliver(appId, {});
            continue;
        }

        m_jobs[appId] = std::move(process);
        ++m_active;
    }
}

void IconLoader::finish(std::string appId, bool ok)
{
    const std::string target = m_directory + "/" + appId + ".png";
    const std::string temporary = target + ".part";

    std::error_code error;
    std::string path;
    const bool isFile = ok && fs::is_regular_file(temporary, error) && !error;
    const auto size = isFile ? fs::file_size(temporary, error) : 0;
    if (isFile && !error && size > 0) {
        fs::rename(temporary, target, error);
        if (!error) {
            path = target;
            m_pathCache[appId] = path;
        }
    }
    if (path.empty()) {
        fs::remove(temporary, error);
        m_failed.insert(appId);
        std::fprintf(stderr, "lirio-appstore: could not fetch the icon of %s\n", appId.c_str());
    }

    if (auto it = m_jobs.find(appId); it != m_jobs.end()) {
        auto* raw = it->second.release();
        m_jobs.erase(it);
        m_loop.post([raw] { delete raw; });
    }
    --m_active;
    deliver(appId, path);
    startNext();
}

void IconLoader::deliver(const std::string& appId, const std::string& path)
{
    const auto found = m_waiters.find(appId);
    if (found == m_waiters.end())
        return;
    const std::vector<Waiter> waiters = std::move(found->second);
    m_waiters.erase(found);
    for (const Waiter& waiter : waiters) {
        m_tokenApp.erase(waiter.token);
        if (waiter.ready)
            waiter.ready(path);
    }
}

} // namespace store
