// SPDX-License-Identifier: BSD-3-Clause

#include "backend.h"

#include "base/json.h"

#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
using cutefish::base::json::Value;

namespace installer {

namespace {

std::string jsonEscape(const std::string& s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    return out;
}

std::string runCapture(const std::vector<std::string>& args, int* exitCode = nullptr)
{
    int pipefd[2];
    if (::pipe(pipefd) != 0)
        return {};
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        return {};
    }
    if (pid == 0) {
        ::close(pipefd[0]);
        ::dup2(pipefd[1], STDOUT_FILENO);
        int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            ::dup2(devnull, STDERR_FILENO);
            ::close(devnull);
        }
        ::close(pipefd[1]);
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& a : args)
            argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    ::close(pipefd[1]);
    std::string out;
    char buf[8192];
    ssize_t n;
    while ((n = ::read(pipefd[0], buf, sizeof(buf))) > 0)
        out.append(buf, static_cast<size_t>(n));
    ::close(pipefd[0]);
    int status = 0;
    ::waitpid(pid, &status, 0);
    if (exitCode)
        *exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return out;
}

std::string foldAscii(const std::string& input)
{
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size(); ++i) {
        unsigned char c = static_cast<unsigned char>(input[i]);
        if (c < 0x80) {
            out.push_back(static_cast<char>(std::tolower(c)));
        } else if (c == 0xC3 && i + 1 < input.size()) {
            unsigned char n = static_cast<unsigned char>(input[++i]);
            if ((n >= 0x80 && n <= 0x85) || (n >= 0xA0 && n <= 0xA5)) out.push_back('a');
            else if (n == 0x87 || n == 0xA7) out.push_back('c');
            else if ((n >= 0x88 && n <= 0x8B) || (n >= 0xA8 && n <= 0xAB)) out.push_back('e');
            else if ((n >= 0x8C && n <= 0x8F) || (n >= 0xAC && n <= 0xAF)) out.push_back('i');
            else if (n == 0x91 || n == 0xB1) out.push_back('n');
            else if ((n >= 0x92 && n <= 0x96) || (n >= 0xB2 && n <= 0xB6) || n == 0x98 || n == 0xB8) out.push_back('o');
            else if ((n >= 0x99 && n <= 0x9C) || (n >= 0xB9 && n <= 0xBC)) out.push_back('u');
            else if (n == 0x9F) out += "ss";
            else {
                out.push_back(static_cast<char>(c));
                out.push_back(static_cast<char>(n));
            }
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    return out;
}

} // namespace

std::string DiskInfo::sizeHuman() const
{
    const double gib = static_cast<double>(sizeBytes) / (1024.0 * 1024.0 * 1024.0);
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    if (gib >= 1000.0)
        oss << (gib / 1024.0) << " TiB";
    else
        oss << gib << " GiB";
    return oss.str();
}

void Translator::setCatalogs(std::map<std::string, std::map<std::string, std::string>> catalogs)
{
    m_catalogs = std::move(catalogs);
}

void Translator::setLocale(const std::string& locale)
{
    m_locale = locale;
}

std::string Translator::t(const std::string& key) const
{
    if (auto it = m_catalogs.find(m_locale); it != m_catalogs.end()) {
        if (auto kv = it->second.find(key); kv != it->second.end())
            return kv->second;
    }
    if (auto it = m_catalogs.find("en_US.UTF-8"); it != m_catalogs.end()) {
        if (auto kv = it->second.find(key); kv != it->second.end())
            return kv->second;
    }
    return key;
}

std::string Translator::tf(const std::string& key, const std::string& placeholder, const std::string& value) const
{
    std::string s = t(key);
    size_t pos = 0;
    while ((pos = s.find(placeholder, pos)) != std::string::npos) {
        s.replace(pos, placeholder.size(), value);
        pos += value.size();
    }
    return s;
}

std::string backendBinaryPath()
{
    if (const char* env = std::getenv("LIRIO_INSTALL_BIN"); env && *env)
        return env;
    std::error_code ec;
    for (const char* p : {"/System/Binaries/lirio-install", "/usr/bin/lirio-install",
                          "./lirio-install", "./tools/lirio-install/target/release/lirio-install"}) {
        if (fs::is_regular_file(p, ec))
            return p;
    }
    return "lirio-install";
}

Metadata loadMetadata()
{
    Metadata meta;
    const std::string raw = runCapture({backendBinaryPath(), "--metadata"});
    auto parsed = Value::parse(raw);
    if (!parsed || !parsed->isObject())
        return meta;

    if (const auto& langs = (*parsed)["languages"]; langs.isArray()) {
        for (const auto& item : langs.toArray()) {
            LanguageDef l;
            l.locale = item["locale"].toString();
            l.nativeName = item["native_name"].toString();
            l.englishName = item["english_name"].toString();
            if (const auto& tzs = item["suggested_timezones"]; tzs.isArray()) {
                for (const auto& tz : tzs.toArray())
                    l.suggestedTimezones.push_back(tz.toString());
            }
            if (const auto& kms = item["suggested_keymaps"]; kms.isArray()) {
                for (const auto& km : kms.toArray())
                    l.suggestedKeymaps.push_back(km.toString());
            }
            if (!l.locale.empty())
                meta.languages.push_back(std::move(l));
        }
    }

    if (const auto& tzs = (*parsed)["timezones"]; tzs.isArray()) {
        for (const auto& tz : tzs.toArray())
            meta.timezones.push_back(tz.toString());
    }

    if (const auto& kms = (*parsed)["keymaps"]; kms.isArray()) {
        for (const auto& item : kms.toArray()) {
            KeymapDef k;
            k.xkb = item["xkb"].toString();
            k.vconsole = item["vconsole"].toString();
            k.label = item["label"].toString();
            if (!k.xkb.empty())
                meta.keymaps.push_back(std::move(k));
        }
    }

    if (const auto& sys = (*parsed)["system_names"]; sys.isArray()) {
        for (const auto& n : sys.toArray())
            meta.systemNames.insert(n.toString());
    }

    if (const auto& cats = (*parsed)["catalogs"]; cats.isObject()) {
        for (const auto& [loc, obj] : cats.toObject()) {
            if (!obj.isObject())
                continue;
            auto& map = meta.catalogs[loc];
            for (const auto& [k, v] : obj.toObject())
                map[k] = v.toString();
        }
    }

    return meta;
}

std::vector<DiskInfo> listDisks()
{
    std::vector<DiskInfo> disks;
    const std::string raw = runCapture({backendBinaryPath(), "--list-disks"});
    auto parsed = Value::parse(raw);
    if (!parsed || !parsed->isArray())
        return disks;

    for (const auto& item : parsed->toArray()) {
        DiskInfo d;
        d.path = item["path"].toString();
        d.name = item["name"].toString();
        d.sizeBytes = static_cast<uint64_t>(std::max<int64_t>(0, item["size_bytes"].toInt(0)));
        d.model = item["model"].toString();
        d.tran = item["tran"].toString();
        d.removable = item["removable"].toBool(false);
        if (!d.path.empty())
            disks.push_back(std::move(d));
    }
    return disks;
}

void startInstall(const InstallRequest& request,
                  cutefish::base::EventLoop& loop,
                  std::function<void(const InstallEvent&)> onEvent)
{
    std::thread([request, &loop, onEvent = std::move(onEvent)]() {
        auto emit = [&](InstallEvent ev) {
            loop.post([onEvent, ev = std::move(ev)]() {
                if (onEvent)
                    onEvent(ev);
            });
        };

        std::ostringstream payload;
        payload << "{"
                << "\"disk_path\":\"" << jsonEscape(request.diskPath) << "\","
                << "\"locale\":\"" << jsonEscape(request.locale) << "\","
                << "\"full_name\":\"" << jsonEscape(request.fullName) << "\","
                << "\"username\":\"" << jsonEscape(request.username) << "\","
                << "\"password\":\"" << jsonEscape(request.password) << "\","
                << "\"hostname\":\"" << jsonEscape(request.hostname) << "\","
                << "\"timezone\":\"" << jsonEscape(request.timezone) << "\","
                << "\"keymap\":\"" << jsonEscape(request.keymap) << "\","
                << "\"xkb_layout\":\"" << jsonEscape(request.xkbLayout) << "\""
                << "}";
        const std::string json = payload.str();

        std::vector<std::string> cmd;
        const std::string bin = backendBinaryPath();
        if (::geteuid() == 0) {
            cmd = {bin, "--install-json"};
        } else {
            int sudoCheck = -1;
            runCapture({"sudo", "-n", "true"}, &sudoCheck);
            if (sudoCheck == 0)
                cmd = {"sudo", "-n", bin, "--install-json"};
            else
                cmd = {"pkexec", bin, "--install-json"};
        }

        int inPipe[2], outPipe[2];
        if (::pipe(inPipe) != 0 || ::pipe(outPipe) != 0) {
            emit({InstallEvent::Type::Error, 0, 0, "Failed to create installer pipes."});
            return;
        }

        pid_t pid = ::fork();
        if (pid < 0) {
            ::close(inPipe[0]); ::close(inPipe[1]);
            ::close(outPipe[0]); ::close(outPipe[1]);
            emit({InstallEvent::Type::Error, 0, 0, "Failed to launch installer backend."});
            return;
        }

        if (pid == 0) {
            ::close(inPipe[1]);
            ::close(outPipe[0]);
            ::dup2(inPipe[0], STDIN_FILENO);
            ::dup2(outPipe[1], STDOUT_FILENO);
            ::dup2(outPipe[1], STDERR_FILENO);
            ::close(inPipe[0]);
            ::close(outPipe[1]);
            std::vector<char*> argv;
            argv.reserve(cmd.size() + 1);
            for (const auto& a : cmd)
                argv.push_back(const_cast<char*>(a.c_str()));
            argv.push_back(nullptr);
            ::execvp(argv[0], argv.data());
            ::_exit(127);
        }

        ::close(inPipe[0]);
        ::close(outPipe[1]);

        size_t written = 0;
        while (written < json.size()) {
            ssize_t w = ::write(inPipe[1], json.data() + written, json.size() - written);
            if (w <= 0)
                break;
            written += static_cast<size_t>(w);
        }
        ::close(inPipe[1]);

        bool sawTerminal = false;
        std::string pending;
        char buf[4096];
        ssize_t n;
        while ((n = ::read(outPipe[0], buf, sizeof(buf))) > 0) {
            pending.append(buf, static_cast<size_t>(n));
            size_t nl;
            while ((nl = pending.find('\n')) != std::string::npos) {
                std::string line = pending.substr(0, nl);
                pending.erase(0, nl + 1);
                if (!line.empty() && line.back() == '\r')
                    line.pop_back();
                if (line.empty())
                    continue;
                auto parsed = Value::parse(line);
                if (parsed && parsed->isObject()) {
                    const std::string type = (*parsed)["type"].toString();
                    if (type == "step") {
                        emit({InstallEvent::Type::Step,
                              static_cast<int>((*parsed)["index"].toInt(0)),
                              static_cast<int>((*parsed)["progress"].toInt(0)),
                              {}});
                    } else if (type == "progress") {
                        emit({InstallEvent::Type::Progress,
                              0,
                              static_cast<int>((*parsed)["progress"].toInt(0)),
                              (*parsed)["detail"].toString()});
                    } else if (type == "log") {
                        emit({InstallEvent::Type::Log, 0, 0, (*parsed)["message"].toString()});
                    } else if (type == "done") {
                        sawTerminal = true;
                        emit({InstallEvent::Type::Done, 0, 100, {}});
                    } else if (type == "error") {
                        sawTerminal = true;
                        emit({InstallEvent::Type::Error, 0, 0, (*parsed)["message"].toString()});
                    }
                } else {
                    emit({InstallEvent::Type::Log, 0, 0, line});
                }
            }
        }
        ::close(outPipe[0]);

        int status = 0;
        ::waitpid(pid, &status, 0);
        if (!sawTerminal) {
            const int code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
            if (code == 0)
                emit({InstallEvent::Type::Done, 0, 100, {}});
            else
                emit({InstallEvent::Type::Error, 0, 0,
                      "Installer backend exited unexpectedly (code " + std::to_string(code) + ")."});
        }
    }).detach();
}

void rebootSystem()
{
    pid_t pid = ::fork();
    if (pid == 0) {
        ::setsid();
        if (::geteuid() == 0) {
            ::execlp("systemctl", "systemctl", "reboot", static_cast<char*>(nullptr));
        } else {
            ::execlp("sudo", "sudo", "-n", "systemctl", "reboot", static_cast<char*>(nullptr));
            ::execlp("systemctl", "systemctl", "reboot", static_cast<char*>(nullptr));
        }
        ::_exit(127);
    }
}

bool matchesQuery(const std::string& haystack, const std::string& query)
{
    const std::string q = foldAscii(query);
    const std::string h = foldAscii(haystack);
    std::istringstream iss(q);
    std::string tok;
    while (iss >> tok) {
        if (h.find(tok) == std::string::npos)
            return false;
    }
    return true;
}

std::string deriveUsername(const std::string& fullName)
{
    const std::string folded = foldAscii(fullName);
    std::string out;
    for (char c : folded) {
        if (c == ' ')
            break;
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')
            out.push_back(c);
    }
    while (!out.empty() && !(out.front() >= 'a' && out.front() <= 'z'))
        out.erase(out.begin());
    if (out.size() > 32)
        out.resize(32);
    return out;
}

} // namespace installer
