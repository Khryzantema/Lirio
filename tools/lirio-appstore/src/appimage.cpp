// SPDX-License-Identifier: BSD-3-Clause

#include "appimage.h"
#include "appimage_deps.h"
#include "util.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "base/json.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <elf.h>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace store::appimage {
namespace {

constexpr const char* kPrefix = "appimage:";
constexpr const char* kSystemRoot = "/Apps/appimage";
constexpr const char* kRuntimePaths[] = {
    "/System/Resources/lirio/appimage-runtime-x86_64",
    "/usr/share/lirio/appimage-runtime-x86_64",
};

std::string trim(std::string s)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.erase(s.begin());
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
        s.pop_back();
    return s;
}

std::string sanitizeSlug(std::string_view raw)
{
    std::string out;
    out.reserve(raw.size());
    bool lastDash = false;
    for (char c : raw) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (std::isalnum(uc)) {
            out.push_back(static_cast<char>(std::tolower(uc)));
            lastDash = false;
        } else if ((c == '-' || c == '_' || c == ' ' || c == '.') && !out.empty() && !lastDash) {
            out.push_back('-');
            lastDash = true;
        }
    }
    while (!out.empty() && out.back() == '-')
        out.pop_back();
    if (out.empty())
        out = "app";
    return out;
}

std::string guessNameFromFilename(const std::string& path)
{
    std::string stem = fs::path(path).stem().string();
    std::string lower = util::lower(stem);
    // Strip internal temp download prefixes if inspecting a staged file
    for (const char* pre : {"lirio-appimage-dl-", "lirio-appimage-"}) {
        const size_t len = std::strlen(pre);
        if (lower.rfind(pre, 0) == 0 && stem.size() > len) {
            stem.erase(0, len);
            lower.erase(0, len);
        }
    }
    // Strip common suffixes like -x86_64, -amd64, -linux, .appimage
    for (const char* suf : {"-x86_64", "_x86_64", "-amd64", "_amd64", "-linux", "_linux", ".appimage"}) {
        size_t pos = lower.find(suf);
        if (pos != std::string::npos && pos > 1) {
            stem.resize(pos);
            lower.resize(pos);
        }
    }
    // Replace separators with spaces
    for (char& c : stem) {
        if (c == '_' || c == '-')
            c = ' ';
    }
    // Trim trailing version tokens (e.g. "0 7 2", "v1.2.3", "0.4.32.3")
    auto isVersionToken = [](const std::string& tok) {
        if (tok.empty()) return false;
        size_t i = (tok[0] == 'v' || tok[0] == 'V') && tok.size() > 1 ? 1 : 0;
        bool hasDigit = false;
        for (; i < tok.size(); ++i) {
            const unsigned char ch = static_cast<unsigned char>(tok[i]);
            if (std::isdigit(ch)) {
                hasDigit = true;
            } else if (ch != '.') {
                return false;
            }
        }
        return hasDigit;
    };
    {
        std::istringstream iss(stem);
        std::vector<std::string> tokens;
        std::string tok;
        while (iss >> tok)
            tokens.push_back(tok);
        while (tokens.size() > 1 && isVersionToken(tokens.back()))
            tokens.pop_back();
        stem.clear();
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (i > 0) stem += ' ';
            stem += tokens[i];
        }
    }
    stem = trim(stem);
    if (!stem.empty())
        stem[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(stem[0])));
    return stem.empty() ? std::string(tr("Application")) : stem;
}

bool ensureDir(const fs::path& dir)
{
    std::error_code ec;
    fs::create_directories(dir, ec);
    return !ec && fs::is_directory(dir, ec);
}

bool isWritableDir(const fs::path& dir)
{
    std::error_code ec;
    if (!fs::exists(dir, ec)) {
        fs::create_directories(dir, ec);
        if (ec)
            return false;
    }
    return ::access(dir.c_str(), W_OK | X_OK) == 0;
}

std::string userStorageRoot()
{
    return util::dataHome() + "/lirio/appimages";
}

std::string appsDir() { return storageRoot() + "/apps"; }
std::string metaDir() { return storageRoot() + "/meta"; }
std::string userDesktopDir()
{
    const char* xdgDataHome = std::getenv("XDG_DATA_HOME");
    if (xdgDataHome && *xdgDataHome)
        return std::string(xdgDataHome) + "/applications";
    const char* home = std::getenv("HOME");
    return std::string(home ? home : "/tmp") + "/.local/share/applications";
}

std::string desktopDir()
{
    const std::string root = storageRoot();
    if (root == kSystemRoot)
        return root + "/exports/share/applications";
    return userDesktopDir();
}
std::string iconsDir() { return storageRoot() + "/exports/share/icons/hicolor/256x256/apps"; }

std::string escapeConf(const std::string& v)
{
    std::string out;
    out.reserve(v.size());
    for (char c : v) {
        if (c == '\n' || c == '\r')
            out.push_back(' ');
        else
            out.push_back(c);
    }
    return out;
}

bool writeMetaToPath(const AppImageMeta& m, const fs::path& dst)
{
    if (!ensureDir(dst.parent_path()))
        return false;
    const fs::path tmp = dst.string() + ".tmp";
    std::ofstream out(tmp, std::ios::trunc);
    if (!out)
        return false;
    out << "id=" << escapeConf(m.id) << "\n"
        << "slug=" << escapeConf(m.slug) << "\n"
        << "name=" << escapeConf(m.name) << "\n"
        << "summary=" << escapeConf(m.summary) << "\n"
        << "version=" << escapeConf(m.version) << "\n"
        << "exec_path=" << escapeConf(m.execPath) << "\n"
        << "icon_path=" << escapeConf(m.iconPath) << "\n"
        << "desktop_path=" << escapeConf(m.desktopPath) << "\n"
        << "upd_info=" << escapeConf(m.updInfo) << "\n"
        << "update_url=" << escapeConf(m.updateUrl) << "\n"
        << "release_tag=" << escapeConf(m.releaseTag) << "\n"
        << "etag=" << escapeConf(m.etag) << "\n"
        << "last_modified=" << escapeConf(m.lastModified) << "\n"
        << "size_bytes=" << m.sizeBytes << "\n"
        << "converted_fuse3=" << (m.convertedFuse3 ? "1" : "0") << "\n"
        << "extract_and_run=" << (m.extractAndRun ? "1" : "0") << "\n";
    out.close();
    std::error_code ec;
    fs::rename(tmp, dst, ec);
    return !ec;
}

int runCommandCapture(const std::vector<std::string>& args, std::string& output,
                      const std::string& cwd = {}, bool setExtractAndRun = false);

bool writeMeta(const AppImageMeta& m)
{
    const fs::path dst = fs::path(m.isSystem ? std::string(kSystemRoot) : userStorageRoot()) / "meta" / (m.slug + ".conf");
    if (m.isSystem && !isWritableDir(kSystemRoot)) {
        const fs::path stage = fs::path("/tmp") / ("lirio-appimage-meta-" + m.slug + ".conf");
        if (!writeMetaToPath(m, stage))
            return false;
        std::string ignored;
        const int rc = runCommandCapture({"pkexec", "install", "-m", "0644", stage.string(), dst.string()}, ignored);
        std::error_code ec;
        fs::remove(stage, ec);
        return rc == 0;
    }
    return writeMetaToPath(m, dst);
}

std::optional<AppImageMeta> readMetaFile(const fs::path& file)
{
    std::ifstream in(file);
    if (!in)
        return std::nullopt;
    AppImageMeta m;
    std::string line;
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string k = line.substr(0, eq);
        std::string v = line.substr(eq + 1);
        if (k == "id") m.id = v;
        else if (k == "slug") m.slug = v;
        else if (k == "name") m.name = v;
        else if (k == "summary") m.summary = v;
        else if (k == "version") m.version = v;
        else if (k == "exec_path") m.execPath = v;
        else if (k == "icon_path") m.iconPath = v;
        else if (k == "desktop_path") m.desktopPath = v;
        else if (k == "upd_info") m.updInfo = v;
        else if (k == "update_url") m.updateUrl = v;
        else if (k == "release_tag") m.releaseTag = v;
        else if (k == "etag") m.etag = v;
        else if (k == "last_modified") m.lastModified = v;
        else if (k == "size_bytes") m.sizeBytes = std::strtoull(v.c_str(), nullptr, 10);
        else if (k == "converted_fuse3") m.convertedFuse3 = (v == "1");
        else if (k == "extract_and_run") m.extractAndRun = (v == "1");
    }
    if (m.slug.empty() || m.execPath.empty())
        return std::nullopt;
    if (m.id.empty())
        m.id = std::string(kPrefix) + m.slug;
    if (m.name.empty())
        m.name = m.slug;
    return m;
}

// Simple wildcard matcher supporting '*' and '?'.
bool wildcardMatch(std::string_view pattern, std::string_view text)
{
    size_t p = 0, t = 0, star = std::string_view::npos, match = 0;
    while (t < text.size()) {
        if (p < pattern.size() && (pattern[p] == '?' ||
            std::tolower(static_cast<unsigned char>(pattern[p])) ==
                std::tolower(static_cast<unsigned char>(text[t])))) {
            ++p;
            ++t;
        } else if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            match = t;
        } else if (star != std::string_view::npos) {
            p = star + 1;
            t = ++match;
        } else {
            return false;
        }
    }
    while (p < pattern.size() && pattern[p] == '*')
        ++p;
    return p == pattern.size();
}

// Runs a command synchronously (called only from worker threads!) and returns stdout.
int runCommandCapture(const std::vector<std::string>& args, std::string& output,
                      const std::string& cwd, bool setExtractAndRun)
{
    int pipefd[2];
    if (::pipe(pipefd) != 0)
        return -1;
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        return -1;
    }
    if (pid == 0) {
        ::close(pipefd[0]);
        ::dup2(pipefd[1], STDOUT_FILENO);
        ::dup2(pipefd[1], STDERR_FILENO);
        ::close(pipefd[1]);
        if (!cwd.empty())
            (void)::chdir(cwd.c_str());
        if (setExtractAndRun)
            ::setenv("APPIMAGE_EXTRACT_AND_RUN", "1", 1);
        std::vector<char*> argv;
        argv.reserve(args.size() + 1);
        for (const auto& a : args)
            argv.push_back(const_cast<char*>(a.c_str()));
        argv.push_back(nullptr);
        ::execvp(argv[0], argv.data());
        ::_exit(127);
    }
    ::close(pipefd[1]);
    char buf[4096];
    ssize_t n;
    while ((n = ::read(pipefd[0], buf, sizeof(buf))) > 0)
        output.append(buf, static_cast<size_t>(n));
    ::close(pipefd[0]);
    int status = 0;
    ::waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Finds ELF section offset & size by section name in a buffer containing an ELF64 header.
bool findElfSection(const std::vector<uint8_t>& buf, const char* secName,
                    uint64_t& outOffset, uint64_t& outSize)
{
    if (buf.size() < sizeof(Elf64_Ehdr))
        return false;
    Elf64_Ehdr ehdr{};
    std::memcpy(&ehdr, buf.data(), sizeof(ehdr));
    if (ehdr.e_shoff == 0 || ehdr.e_shnum == 0 || ehdr.e_shentsize < sizeof(Elf64_Shdr))
        return false;
    if (ehdr.e_shstrndx >= ehdr.e_shnum)
        return false;
    const uint64_t shTableEnd = ehdr.e_shoff + static_cast<uint64_t>(ehdr.e_shnum) * ehdr.e_shentsize;
    if (shTableEnd > buf.size())
        return false;

    Elf64_Shdr shstr{};
    std::memcpy(&shstr, buf.data() + ehdr.e_shoff + static_cast<uint64_t>(ehdr.e_shstrndx) * ehdr.e_shentsize,
                sizeof(shstr));
    if (shstr.sh_offset + shstr.sh_size > buf.size())
        return false;

    for (uint16_t i = 0; i < ehdr.e_shnum; ++i) {
        Elf64_Shdr sh{};
        std::memcpy(&sh, buf.data() + ehdr.e_shoff + static_cast<uint64_t>(i) * ehdr.e_shentsize, sizeof(sh));
        if (sh.sh_name >= shstr.sh_size)
            continue;
        const char* name = reinterpret_cast<const char*>(buf.data() + shstr.sh_offset + sh.sh_name);
        const size_t maxLen = shstr.sh_size - sh.sh_name;
        if (std::strncmp(name, secName, maxLen) == 0 && std::strlen(secName) < maxLen) {
            if (sh.sh_offset + sh.sh_size <= buf.size()) {
                outOffset = sh.sh_offset;
                outSize = sh.sh_size;
                return true;
            }
        }
    }
    return false;
}

// Writes the AppImage (converting FUSE2 -> FUSE3 via type2-runtime if needed).
bool copyOrConvertBinary(const std::string& srcPath, const std::string& dstPath,
                         const InspectionResult& insp, bool& outConverted, std::string& outErr)
{
    outConverted = false;
    const std::string rtPath = runtimePath();
    const bool doConvert = insp.isType2 && insp.hasSquashfs && insp.needsFuse3Convert && !rtPath.empty();

    std::ifstream src(srcPath, std::ios::binary);
    if (!src) {
        outErr = tr("Could not open the AppImage file.");
        return false;
    }

    const std::string tmpPath = dstPath + ".part";
    std::ofstream dst(tmpPath, std::ios::binary | std::ios::trunc);
    if (!dst) {
        outErr = format(tr("No write permission in {dir}"), {{"dir", appsDir()}});
        return false;
    }

    if (doConvert) {
        std::ifstream rtFile(rtPath, std::ios::binary);
        if (!rtFile) {
            outErr = tr("Failed to read the FUSE3 runtime.");
            return false;
        }
        std::vector<uint8_t> rtBuf((std::istreambuf_iterator<char>(rtFile)),
                                   std::istreambuf_iterator<char>());
        // Preserve embedded .upd_info string inside the new runtime if present
        if (!insp.updInfo.empty()) {
            uint64_t updOff = 0, updSz = 0;
            if (findElfSection(rtBuf, ".upd_info", updOff, updSz) && updSz > 1) {
                std::memset(rtBuf.data() + updOff, 0, updSz);
                const size_t copyLen = std::min<size_t>(insp.updInfo.size(), updSz - 1);
                std::memcpy(rtBuf.data() + updOff, insp.updInfo.data(), copyLen);
            }
        }
        dst.write(reinterpret_cast<const char*>(rtBuf.data()), static_cast<std::streamsize>(rtBuf.size()));
        src.seekg(static_cast<std::streamoff>(insp.elfSize), std::ios::beg);
        outConverted = true;
    }

    std::vector<char> chunk(256 * 1024);
    while (src) {
        src.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
        const std::streamsize got = src.gcount();
        if (got > 0)
            dst.write(chunk.data(), got);
    }
    dst.close();
    if (!dst) {
        std::error_code ec;
        fs::remove(tmpPath, ec);
        outErr = tr("Write error while saving the AppImage.");
        return false;
    }

    ::chmod(tmpPath.c_str(), 0755);
    std::error_code ec;
    fs::rename(tmpPath, dstPath, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        outErr = format(tr("Failed to finalize file: {error}"), {{"error", ec.message()}});
        return false;
    }
    return true;
}

struct ParsedDesktopAction
{
    std::string id;
    std::string name;
    std::string args;
    std::vector<std::pair<std::string, std::string>> localizedNames;
    int nameRank = 0;
};

struct ParsedDesktop
{
    std::string name;
    std::string genericName;
    std::string comment;
    std::string icon;
    std::string categories;
    std::string keywords;
    std::string mimeType;
    std::string version;
    std::string startupWmClass;
    std::string startupNotify;
    std::string desktopStem;
    std::vector<std::pair<std::string, std::string>> localizedEntries;
    std::vector<ParsedDesktopAction> actions;
    bool terminal = false;
};

ParsedDesktop parseDesktopFile(const fs::path& path)
{
    ParsedDesktop d;
    d.desktopStem = path.stem().string();
    std::string fullLoc, shortLoc;
    const char* envLoc = std::getenv("LC_ALL");
    if (!envLoc || !*envLoc) envLoc = std::getenv("LC_MESSAGES");
    if (!envLoc || !*envLoc) envLoc = std::getenv("LANG");
    if (envLoc && *envLoc) {
        fullLoc = envLoc;
        if (size_t dot = fullLoc.find('.'); dot != std::string::npos)
            fullLoc.resize(dot);
        if (size_t at = fullLoc.find('@'); at != std::string::npos)
            fullLoc.resize(at);
        if (size_t under = fullLoc.find('_'); under != std::string::npos)
            shortLoc = fullLoc.substr(0, under);
        else
            shortLoc = fullLoc;
    }
    const std::string nameFull = fullLoc.empty() ? "" : ("Name[" + fullLoc + "]");
    const std::string nameShort = shortLoc.empty() ? "" : ("Name[" + shortLoc + "]");
    const std::string commentFull = fullLoc.empty() ? "" : ("Comment[" + fullLoc + "]");
    const std::string commentShort = shortLoc.empty() ? "" : ("Comment[" + shortLoc + "]");
    int nameRank = 0;
    int commentRank = 0;

    std::ifstream in(path);
    std::string line;
    bool inMain = false;
    ParsedDesktopAction* currentAction = nullptr;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#')
            continue;
        if (line.front() == '[' && line.back() == ']') {
            inMain = (line == "[Desktop Entry]");
            currentAction = nullptr;
            constexpr const char kActionPrefix[] = "[Desktop Action ";
            if (line.rfind(kActionPrefix, 0) == 0 && line.size() > sizeof(kActionPrefix)) {
                std::string actId = trim(line.substr(sizeof(kActionPrefix) - 1,
                                                     line.size() - sizeof(kActionPrefix)));
                if (!actId.empty()) {
                    d.actions.push_back(ParsedDesktopAction{std::move(actId), {}, {}, {}, 0});
                    currentAction = &d.actions.back();
                }
            }
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        if (currentAction) {
            if (k == "Name" && currentAction->nameRank < 1) { currentAction->name = v; currentAction->nameRank = 1; }
            else if (!nameShort.empty() && k == nameShort && currentAction->nameRank < 2) { currentAction->name = v; currentAction->nameRank = 2; }
            else if (!nameFull.empty() && k == nameFull && currentAction->nameRank < 3) { currentAction->name = v; currentAction->nameRank = 3; }
            if (k.rfind("Name[", 0) == 0 && k.back() == ']') {
                currentAction->localizedNames.emplace_back(k, v);
            } else if (k == "Exec") {
                // Strip the original executable token, keeping its arguments (e.g. "--new-window --private").
                size_t i = 0;
                if (i < v.size() && (v[i] == '"' || v[i] == '\'')) {
                    const char q = v[i++];
                    while (i < v.size() && v[i] != q)
                        ++i;
                    if (i < v.size())
                        ++i;
                } else {
                    while (i < v.size() && !std::isspace(static_cast<unsigned char>(v[i])))
                        ++i;
                }
                currentAction->args = trim(v.substr(i));
            }
            continue;
        }
        if (!inMain)
            continue;
        if (k == "Name" && nameRank < 1) { d.name = v; nameRank = 1; }
        else if (!nameShort.empty() && k == nameShort && nameRank < 2) { d.name = v; nameRank = 2; }
        else if (!nameFull.empty() && k == nameFull && nameRank < 3) { d.name = v; nameRank = 3; }
        else if (k == "GenericName") {
            d.genericName = v;
            if (commentRank < 1) { d.comment = v; commentRank = 1; }
        }
        else if (k == "Comment" && commentRank < 2) { d.comment = v; commentRank = 2; }
        else if (!commentShort.empty() && k == commentShort && commentRank < 3) { d.comment = v; commentRank = 3; }
        else if (!commentFull.empty() && k == commentFull && commentRank < 4) { d.comment = v; commentRank = 4; }
        else if (k == "Icon") d.icon = v;
        else if (k == "Categories") d.categories = v;
        else if (k == "Keywords") d.keywords = v;
        else if (k == "MimeType") d.mimeType = v;
        else if (k == "StartupWMClass") d.startupWmClass = v;
        else if (k == "StartupNotify") d.startupNotify = v;
        else if (k == "X-AppImage-Version") d.version = v;
        else if (k == "Terminal") d.terminal = (v == "true" || v == "1");

        if (k.back() == ']' && (k.rfind("Name[", 0) == 0 || k.rfind("GenericName[", 0) == 0
                                || k.rfind("Comment[", 0) == 0 || k.rfind("Keywords[", 0) == 0)) {
            d.localizedEntries.emplace_back(k, v);
        }
    }
    return d;
}

std::string detectIconExtension(const fs::path& file)
{
    std::string ext = util::lower(file.extension().string());
    if (ext == ".svg" || ext == ".png")
        return ext;
    std::ifstream in(file, std::ios::binary);
    char head[16] = {};
    in.read(head, sizeof(head));
    if (std::memcmp(head, "\x89PNG", 4) == 0)
        return ".png";
    std::string s(head, static_cast<size_t>(in.gcount()));
    if (s.find("<svg") != std::string::npos || s.find("<?xml") != std::string::npos)
        return ".svg";
    return ".png";
}

// Extracts .desktop and icon from an executable AppImage into a temporary directory.
struct ExtractedInfo
{
    ParsedDesktop desktop;
    fs::path iconFile;
    fs::path tempRoot;
};

ExtractedInfo extractFromAppImage(const std::string& appImagePath, bool useExtractAndRun)
{
    ExtractedInfo info;
    char tmpl[] = "/tmp/lirio-appimage-XXXXXX";
    char* dir = ::mkdtemp(tmpl);
    if (!dir)
        return info;
    info.tempRoot = dir;

    std::string out;
    // Extract top-level .desktop and .DirIcon quickly
    runCommandCapture({appImagePath, "--appimage-extract", "*.desktop"}, out, dir, useExtractAndRun);
    runCommandCapture({appImagePath, "--appimage-extract", ".DirIcon"}, out, dir, useExtractAndRun);

    const fs::path sqRoot = info.tempRoot / "squashfs-root";
    std::error_code ec;
    auto resolveSymlinkInSquashfs = [&](fs::path current) -> fs::path {
        for (int hop = 0; hop < 4; ++hop) {
            if (!fs::is_symlink(current, ec))
                break;
            std::string target = fs::read_symlink(current, ec).string();
            if (target.empty())
                break;
            fs::path resolved;
            if (target.front() == '/') {
                while (!target.empty() && target.front() == '/')
                    target.erase(target.begin());
                resolved = (sqRoot / target).lexically_normal();
            } else {
                resolved = (current.parent_path() / target).lexically_normal();
            }
            fs::path rel = fs::relative(resolved, sqRoot, ec);
            if (ec || rel.empty() || rel.string().rfind("..", 0) == 0)
                break;
            runCommandCapture({appImagePath, "--appimage-extract", rel.string()}, out, dir, useExtractAndRun);
            current = sqRoot / rel;
        }
        return current;
    };

    fs::path desktopPath;
    if (fs::is_directory(sqRoot, ec)) {
        for (const auto& entry : fs::directory_iterator(sqRoot, ec)) {
            if (entry.path().extension() == ".desktop") {
                desktopPath = entry.path();
                break;
            }
        }
    }
    if (!desktopPath.empty()) {
        const std::string originalStem = desktopPath.stem().string();
        desktopPath = resolveSymlinkInSquashfs(desktopPath);
        if (fs::is_regular_file(desktopPath, ec)) {
            info.desktop = parseDesktopFile(desktopPath);
            if (!originalStem.empty())
                info.desktop.desktopStem = originalStem;
        }
    }
    if (info.desktop.name.empty() && info.desktop.icon.empty()) {
        runCommandCapture({appImagePath, "--appimage-extract", "usr/share/applications/*.desktop"},
                          out, dir, useExtractAndRun);
        const fs::path appsSubdir = sqRoot / "usr/share/applications";
        if (fs::is_directory(appsSubdir, ec)) {
            for (const auto& entry : fs::directory_iterator(appsSubdir, ec)) {
                if (entry.path().extension() == ".desktop") {
                    fs::path resolved = resolveSymlinkInSquashfs(entry.path());
                    if (fs::is_regular_file(resolved, ec)) {
                        info.desktop = parseDesktopFile(resolved);
                        break;
                    }
                }
            }
        }
    }

    auto isValidIconFile = [](const fs::path& p) -> bool {
        std::error_code iec;
        if (!fs::is_regular_file(p, iec) || fs::file_size(p, iec) < 16)
            return false;
        std::ifstream in(p, std::ios::binary);
        char head[32] = {};
        in.read(head, sizeof(head));
        const size_t n = static_cast<size_t>(in.gcount());
        if (n >= 4 && std::memcmp(head, "\x89PNG", 4) == 0)
            return true;
        std::string s(head, n);
        if (s.find("<svg") != std::string::npos || s.find("<?xml") != std::string::npos)
            return true;
        return false;
    };

    auto checkIconCandidate = [&](const fs::path& p) -> bool {
        if (isValidIconFile(p)) {
            info.iconFile = p;
            return true;
        }
        return false;
    };

    // Prefer vector SVG icons first so icons stay razor-sharp at every size,
    // falling back to high-res PNGs and .DirIcon only when no SVG is bundled.
    if (!info.desktop.icon.empty()) {
        std::string ic = info.desktop.icon;
        if (ic.size() > 4) {
            const std::string tail = util::lower(ic.substr(ic.size() - 4));
            if (tail == ".png" || tail == ".svg")
                ic.resize(ic.size() - 4);
        }
        for (const std::string& pat : {
                 "usr/share/icons/hicolor/scalable/apps/" + ic + ".svg",
                 ic + ".svg",
                 "usr/share/pixmaps/" + ic + ".svg",
             }) {
            if (pat.empty() || pat.front() == '/')
                continue;
            runCommandCapture({appImagePath, "--appimage-extract", pat}, out, dir, useExtractAndRun);
            if (checkIconCandidate(resolveSymlinkInSquashfs(sqRoot / pat)))
                break;
        }
    }

    // Next try high-res PNGs (512 -> 256), then .DirIcon, then smaller PNGs.
    if (info.iconFile.empty() && !info.desktop.icon.empty()) {
        std::string ic = info.desktop.icon;
        if (ic.size() > 4) {
            const std::string tail = util::lower(ic.substr(ic.size() - 4));
            if (tail == ".png" || tail == ".svg")
                ic.resize(ic.size() - 4);
        }
        for (const std::string& pat : {
                 "usr/share/icons/hicolor/512x512/apps/" + ic + ".png",
                 "usr/share/icons/hicolor/256x256/apps/" + ic + ".png",
                 info.desktop.icon,
                 ic + ".png",
             }) {
            if (pat.empty() || pat.front() == '/')
                continue;
            runCommandCapture({appImagePath, "--appimage-extract", pat}, out, dir, useExtractAndRun);
            if (checkIconCandidate(resolveSymlinkInSquashfs(sqRoot / pat)))
                break;
        }
    }

    // Resolve .DirIcon, following chained symlinks inside squashfs-root.
    if (info.iconFile.empty())
        checkIconCandidate(resolveSymlinkInSquashfs(sqRoot / ".DirIcon"));

    // Remaining PNG sizes as fallback.
    if (info.iconFile.empty() && !info.desktop.icon.empty()) {
        std::string ic = info.desktop.icon;
        if (ic.size() > 4) {
            const std::string tail = util::lower(ic.substr(ic.size() - 4));
            if (tail == ".png" || tail == ".svg")
                ic.resize(ic.size() - 4);
        }
        for (const std::string& pat : {
                 "usr/share/icons/hicolor/192x192/apps/" + ic + ".png",
                 "usr/share/icons/hicolor/128x128/apps/" + ic + ".png",
                 "usr/share/icons/hicolor/96x96/apps/" + ic + ".png",
                 "usr/share/icons/hicolor/64x64/apps/" + ic + ".png",
                 "usr/share/icons/hicolor/48x48/apps/" + ic + ".png",
                 "usr/share/pixmaps/" + ic + ".png",
             }) {
            if (pat.empty() || pat.front() == '/')
                continue;
            runCommandCapture({appImagePath, "--appimage-extract", pat}, out, dir, useExtractAndRun);
            if (checkIconCandidate(resolveSymlinkInSquashfs(sqRoot / pat)))
                break;
        }
    }

    // Last-resort wildcard fallback: extract top-level icons or hicolor app icons and pick the best one.
    if (info.iconFile.empty()) {
        runCommandCapture({appImagePath, "--appimage-extract", "*.png"}, out, dir, useExtractAndRun);
        runCommandCapture({appImagePath, "--appimage-extract", "*.svg"}, out, dir, useExtractAndRun);
        runCommandCapture({appImagePath, "--appimage-extract", "usr/share/icons/hicolor/*/apps/*.png"},
                          out, dir, useExtractAndRun);
        runCommandCapture({appImagePath, "--appimage-extract", "usr/share/icons/hicolor/*/apps/*.svg"},
                          out, dir, useExtractAndRun);

        fs::path best;
        uint64_t bestScore = 0;
        if (fs::is_directory(sqRoot, ec)) {
            for (const auto& entry : fs::recursive_directory_iterator(sqRoot, ec)) {
                if (!entry.is_regular_file(ec))
                    continue;
                const std::string ext = util::lower(entry.path().extension().string());
                if (ext != ".png" && ext != ".svg")
                    continue;
                if (!isValidIconFile(entry.path()))
                    continue;
                uint64_t score = fs::file_size(entry.path(), ec);
                if (ext == ".svg")
                    score += 1024 * 1024; // Prefer crisp scalable SVG when available
                if (score > bestScore) {
                    bestScore = score;
                    best = entry.path();
                }
            }
        }
        if (!best.empty())
            info.iconFile = best;
    }

    // Ensure the preview icon path always has an explicit .png/.svg extension
    // (ImageView may rely on the extension, and .DirIcon has none).
    if (!info.iconFile.empty()) {
        const std::string ext = util::lower(info.iconFile.extension().string());
        if (ext != ".png" && ext != ".svg") {
            const fs::path normalized = info.tempRoot / ("preview-icon" + detectIconExtension(info.iconFile));
            fs::copy_file(info.iconFile, normalized, fs::copy_options::overwrite_existing, ec);
            if (!ec)
                info.iconFile = normalized;
        }
    }

    return info;
}

// Parse GitHub / GitLab / Codeberg / Static update source from either updateUrl or .upd_info.
struct UpdateSource
{
    enum class Kind { None, GitHub, Codeberg, GitLab, Static };
    Kind kind = Kind::None;
    std::string owner;
    std::string repo;
    std::string assetPattern;
    std::string staticUrl;
};

UpdateSource parseUpdateSource(const AppImageMeta& meta)
{
    UpdateSource src;
    const std::string raw = !meta.updateUrl.empty() ? trim(meta.updateUrl) : trim(meta.updInfo);
    if (raw.empty())
        return src;

    // 1) Embedded AppImageUpdate format: gh-releases-zsync|owner|repo|tag|pattern.AppImage.zsync
    if (raw.rfind("gh-releases-zsync|", 0) == 0) {
        std::vector<std::string> parts;
        size_t pos = 0;
        while (pos <= raw.size()) {
            size_t next = raw.find('|', pos);
            parts.push_back(raw.substr(pos, next == std::string::npos ? std::string::npos : next - pos));
            if (next == std::string::npos)
                break;
            pos = next + 1;
        }
        if (parts.size() >= 5) {
            src.kind = UpdateSource::Kind::GitHub;
            src.owner = parts[1];
            src.repo = parts[2];
            src.assetPattern = parts[4];
            if (src.assetPattern.size() > 6 &&
                src.assetPattern.substr(src.assetPattern.size() - 6) == ".zsync") {
                src.assetPattern.resize(src.assetPattern.size() - 6);
            }
            return src;
        }
    }

    // 2) Embedded zsync|https://...
    if (raw.rfind("zsync|", 0) == 0) {
        std::string url = raw.substr(6);
        if (url.size() > 6 && url.substr(url.size() - 6) == ".zsync")
            url.resize(url.size() - 6);
        src.kind = UpdateSource::Kind::Static;
        src.staticUrl = url;
        return src;
    }

    // 3) GitHub URL (with optional wildcard asset pattern, Gear Lever style)
    auto parseForgeUrl = [&](const std::string& host, UpdateSource::Kind kind) -> bool {
        const std::string prefix = "https://" + host + "/";
        if (raw.rfind(prefix, 0) != 0)
            return false;
        std::string rest = raw.substr(prefix.size());
        size_t s1 = rest.find('/');
        if (s1 == std::string::npos)
            return false;
        src.owner = rest.substr(0, s1);
        rest = rest.substr(s1 + 1);
        size_t s2 = rest.find('/');
        src.repo = (s2 == std::string::npos) ? rest : rest.substr(0, s2);
        if (src.repo.size() > 4 && src.repo.substr(src.repo.size() - 4) == ".git")
            src.repo.resize(src.repo.size() - 4);
        src.kind = kind;
        // Extract asset filename pattern if full release download URL was pasted
        size_t lastSlash = raw.rfind('/');
        if (s2 != std::string::npos && lastSlash != std::string::npos && lastSlash + 1 < raw.size()) {
            std::string tail = raw.substr(lastSlash + 1);
            if (util::lower(tail).find("appimage") != std::string::npos || tail.find('*') != std::string::npos)
                src.assetPattern = tail;
        }
        return !src.owner.empty() && !src.repo.empty();
    };

    if (parseForgeUrl("github.com", UpdateSource::Kind::GitHub))
        return src;
    if (parseForgeUrl("codeberg.org", UpdateSource::Kind::Codeberg))
        return src;
    if (parseForgeUrl("gitlab.com", UpdateSource::Kind::GitLab))
        return src;

    if (raw.rfind("https://", 0) == 0 || raw.rfind("http://", 0) == 0) {
        src.kind = UpdateSource::Kind::Static;
        src.staticUrl = raw;
        return src;
    }

    return src;
}

std::string guessVersionFromFilename(const std::string& path)
{
    std::string stem = fs::path(path).filename().string();
    // Strip trailing .AppImage (case-insensitive)
    if (stem.size() > 9 && util::lower(stem.substr(stem.size() - 9)) == ".appimage")
        stem.resize(stem.size() - 9);
    // Look for a version segment like -0.7.2, -v0.7.2, _1.2.3.4
    for (size_t i = 0; i < stem.size(); ++i) {
        if (i > 0 && stem[i - 1] != '-' && stem[i - 1] != '_' && stem[i - 1] != ' ')
            continue;
        size_t j = i;
        if (j < stem.size() && (stem[j] == 'v' || stem[j] == 'V'))
            ++j;
        if (j >= stem.size() || !std::isdigit(static_cast<unsigned char>(stem[j])))
            continue;
        size_t k = j;
        int dots = 0;
        while (k < stem.size() && (std::isdigit(static_cast<unsigned char>(stem[k])) || stem[k] == '.')) {
            if (stem[k] == '.')
                ++dots;
            ++k;
        }
        if (dots >= 1 && k > j && stem[k - 1] != '.'
            && (k == stem.size() || stem[k] == '-' || stem[k] == '_' || stem[k] == '+' || stem[k] == ' ')) {
            return stem.substr(j, k - j);
        }
    }
    return {};
}

std::string pickMatchingAsset(const std::vector<std::pair<std::string, std::string>>& assets,
                              const std::string& pattern)
{
    if (!pattern.empty()) {
        for (const auto& [name, url] : assets) {
            if (wildcardMatch(pattern, name))
                return url;
        }
    }
    // Fallback: best x86_64/amd64 .AppImage asset
    std::string fallback;
    for (const auto& [name, url] : assets) {
        std::string lo = util::lower(name);
        if (lo.size() < 9 || lo.substr(lo.size() - 9) != ".appimage")
            continue;
        if (lo.find("arm64") != std::string::npos || lo.find("aarch64") != std::string::npos ||
            lo.find("i386") != std::string::npos || lo.find("i686") != std::string::npos)
            continue;
        if (lo.find("x86_64") != std::string::npos || lo.find("amd64") != std::string::npos ||
            lo.find("x64") != std::string::npos)
            return url;
        if (fallback.empty())
            fallback = url;
    }
    return fallback;
}

std::optional<AppImageUpdate> checkSingleApp(const AppImageMeta& meta)
{
    const UpdateSource src = parseUpdateSource(meta);
    if (src.kind == UpdateSource::Kind::None)
        return std::nullopt;

    if (src.kind == UpdateSource::Kind::GitHub || src.kind == UpdateSource::Kind::Codeberg) {
        const std::string apiUrl = (src.kind == UpdateSource::Kind::GitHub)
            ? ("https://api.github.com/repos/" + src.owner + "/" + src.repo + "/releases/latest")
            : ("https://codeberg.org/api/v1/repos/" + src.owner + "/" + src.repo + "/releases/latest");
        std::string body;
        if (runCommandCapture({"curl", "-fsSL", "--max-time", "12",
                               "-H", "Accept: application/vnd.github+json",
                               "-H", "User-Agent: LirioAppStore/1.0", apiUrl},
                              body) != 0)
            return std::nullopt;

        auto parsed = cutefish::base::json::Value::parse(body);
        if (!parsed || !parsed->isObject())
            return std::nullopt;

        const std::string tag = (*parsed)["tag_name"].toString();
        if (tag.empty())
            return std::nullopt;

        // Compare against saved releaseTag or version
        auto normVer = [](std::string v) {
            if (!v.empty() && (v[0] == 'v' || v[0] == 'V'))
                v.erase(v.begin());
            return v;
        };
        if (!meta.releaseTag.empty() && normVer(meta.releaseTag) == normVer(tag))
            return std::nullopt;
        if (meta.releaseTag.empty() && !meta.version.empty() && normVer(meta.version) == normVer(tag))
            return std::nullopt;

        std::vector<std::pair<std::string, std::string>> assets;
        std::map<std::string, int64_t> assetSizes;
        const auto& arr = (*parsed)["assets"];
        if (arr.isArray()) {
            for (const auto& item : arr.toArray()) {
                std::string aname = item["name"].toString();
                std::string aurl = item["browser_download_url"].toString();
                if (!aname.empty() && !aurl.empty()) {
                    const int64_t asize = item["size"].toInt(0);
                    if (asize > 0)
                        assetSizes[aurl] = asize;
                    assets.emplace_back(std::move(aname), std::move(aurl));
                }
            }
        }
        const std::string dlUrl = pickMatchingAsset(assets, src.assetPattern);
        if (dlUrl.empty())
            return std::nullopt;

        // If the remote asset has the exact same byte size as the installed AppImage
        // (and wasn't repacked for FUSE3), it is already that release — backfill the
        // missing release_tag instead of offering a redundant re-download.
        if (!meta.convertedFuse3 && meta.sizeBytes > 0) {
            if (auto it = assetSizes.find(dlUrl); it != assetSizes.end()
                && static_cast<uint64_t>(it->second) == meta.sizeBytes) {
                if (meta.releaseTag.empty()) {
                    AppImageMeta updated = meta;
                    updated.releaseTag = tag;
                    if (updated.version.empty())
                        updated.version = tag;
                    writeMeta(updated);
                }
                return std::nullopt;
            }
        }

        AppImageUpdate upd;
        upd.id = meta.id;
        upd.name = meta.name;
        upd.currentVersion = !meta.releaseTag.empty() ? meta.releaseTag : meta.version;
        upd.newVersion = tag;
        upd.downloadUrl = dlUrl;
        upd.newTag = tag;
        upd.provider = (src.kind == UpdateSource::Kind::GitHub) ? "GitHub" : "Codeberg";
        return upd;
    }

    if (src.kind == UpdateSource::Kind::GitLab) {
        const std::string apiUrl = "https://gitlab.com/api/v4/projects/" + src.owner + "%2F" + src.repo
            + "/releases/permalink/latest";
        std::string body;
        if (runCommandCapture({"curl", "-fsSL", "--max-time", "12", apiUrl}, body) != 0)
            return std::nullopt;
        auto parsed = cutefish::base::json::Value::parse(body);
        if (!parsed || !parsed->isObject())
            return std::nullopt;
        const std::string tag = (*parsed)["tag_name"].toString();
        if (tag.empty() || tag == meta.releaseTag)
            return std::nullopt;

        std::vector<std::pair<std::string, std::string>> assets;
        const auto& links = (*parsed)["assets"]["links"];
        if (links.isArray()) {
            for (const auto& item : links.toArray()) {
                std::string aname = item["name"].toString();
                std::string aurl = item["direct_asset_url"].toString();
                if (aurl.empty())
                    aurl = item["url"].toString();
                if (!aname.empty() && !aurl.empty())
                    assets.emplace_back(std::move(aname), std::move(aurl));
            }
        }
        const std::string dlUrl = pickMatchingAsset(assets, src.assetPattern);
        if (dlUrl.empty())
            return std::nullopt;

        AppImageUpdate upd;
        upd.id = meta.id;
        upd.name = meta.name;
        upd.currentVersion = !meta.releaseTag.empty() ? meta.releaseTag : meta.version;
        upd.newVersion = tag;
        upd.downloadUrl = dlUrl;
        upd.newTag = tag;
        upd.provider = "GitLab";
        return upd;
    }

    if (src.kind == UpdateSource::Kind::Static) {
        std::string headers;
        if (runCommandCapture({"curl", "-fsSIL", "--max-time", "12", src.staticUrl}, headers) != 0)
            return std::nullopt;
        std::string etag, lastMod;
        std::istringstream iss(headers);
        std::string line;
        while (std::getline(iss, line)) {
            std::string lo = util::lower(line);
            if (lo.rfind("etag:", 0) == 0)
                etag = trim(line.substr(5));
            else if (lo.rfind("last-modified:", 0) == 0)
                lastMod = trim(line.substr(14));
        }
        bool changed = false;
        if (!etag.empty() && !meta.etag.empty() && etag != meta.etag)
            changed = true;
        else if (!lastMod.empty() && !meta.lastModified.empty() && lastMod != meta.lastModified)
            changed = true;
        else if (meta.etag.empty() && meta.lastModified.empty() && (!etag.empty() || !lastMod.empty()))
            changed = true;

        if (!changed)
            return std::nullopt;

        AppImageUpdate upd;
        upd.id = meta.id;
        upd.name = meta.name;
        upd.currentVersion = meta.version;
        upd.newVersion = tr("New version");
        upd.downloadUrl = src.staticUrl;
        upd.newEtag = etag;
        upd.newLastModified = lastMod;
        upd.provider = "URL";
        return upd;
    }

    return std::nullopt;
}

} // namespace

bool isAppImageId(const std::string& id)
{
    return id.rfind(kPrefix, 0) == 0;
}

std::string storageRoot()
{
    if (isWritableDir(kSystemRoot))
        return kSystemRoot;
    const std::string fallback = util::dataHome() + "/lirio/appimages";
    ensureDir(fallback);
    return fallback;
}

std::string runtimePath()
{
    std::error_code ec;
    for (const char* p : kRuntimePaths) {
        if (fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 4096)
            return p;
    }
    return {};
}

InspectionResult inspectFile(const std::string& path)
{
    InspectionResult res;
    res.guessedName = guessNameFromFilename(path);

    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        res.error = tr("File not found.");
        return res;
    }
    res.fileSize = fs::file_size(path, ec);
    if (res.fileSize < sizeof(Elf64_Ehdr) + 16) {
        res.error = tr("File is too small to be an AppImage.");
        return res;
    }

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        res.error = tr("Could not read file.");
        return res;
    }

    Elf64_Ehdr ehdr{};
    in.read(reinterpret_cast<char*>(&ehdr), sizeof(ehdr));
    if (!in || std::memcmp(ehdr.e_ident, ELFMAG, SELFMAG) != 0) {
        res.error = tr("This file is not a valid ELF AppImage.");
        return res;
    }

    if (ehdr.e_ident[8] == 'A' && ehdr.e_ident[9] == 'I' && ehdr.e_ident[10] == 2)
        res.isType2 = true;
    else if (ehdr.e_ident[8] == 'A' && ehdr.e_ident[9] == 'I' && ehdr.e_ident[10] == 1)
        res.isType1 = true;

    if (ehdr.e_ident[EI_CLASS] != ELFCLASS64) {
        res.error = tr("Only 64-bit (x86_64) AppImages are supported.");
        return res;
    }

    // Calculate ELF end offset exactly as AppImage/type2-runtime does
    uint64_t elfEnd = sizeof(Elf64_Ehdr);
    if (ehdr.e_phoff > 0 && ehdr.e_phnum > 0)
        elfEnd = std::max<uint64_t>(elfEnd, ehdr.e_phoff + static_cast<uint64_t>(ehdr.e_phnum) * ehdr.e_phentsize);
    if (ehdr.e_shoff > 0 && ehdr.e_shnum > 0)
        elfEnd = std::max<uint64_t>(elfEnd, ehdr.e_shoff + static_cast<uint64_t>(ehdr.e_shnum) * ehdr.e_shentsize);

    // Cap runtime inspection at 8 MiB to avoid reading huge non-AppImage ELFs
    if (elfEnd > res.fileSize || elfEnd > 8 * 1024 * 1024) {
        res.error = tr("Invalid AppImage ELF header.");
        return res;
    }

    // Also check section offsets so elfEnd covers all ELF sections
    if (ehdr.e_shoff > 0 && ehdr.e_shnum > 0) {
        in.seekg(static_cast<std::streamoff>(ehdr.e_shoff), std::ios::beg);
        for (uint16_t i = 0; i < ehdr.e_shnum; ++i) {
            Elf64_Shdr sh{};
            in.read(reinterpret_cast<char*>(&sh), sizeof(sh));
            if (ehdr.e_shentsize > sizeof(sh))
                in.seekg(static_cast<std::streamoff>(ehdr.e_shentsize - sizeof(sh)), std::ios::cur);
            if (sh.sh_type != SHT_NOBITS && sh.sh_offset + sh.sh_size <= res.fileSize)
                elfEnd = std::max<uint64_t>(elfEnd, sh.sh_offset + sh.sh_size);
        }
    }
    res.elfSize = elfEnd;

    // Check SquashFS magic ("hsqs") at elfSize
    if (elfEnd + 4 <= res.fileSize) {
        char magic[4] = {};
        in.seekg(static_cast<std::streamoff>(elfEnd), std::ios::beg);
        in.read(magic, 4);
        if (std::memcmp(magic, "hsqs", 4) == 0) {
            res.hasSquashfs = true;
            if (!res.isType1)
                res.isType2 = true;
        }
    }

    // Read ELF runtime portion to extract .upd_info and detect libfuse.so.2
    std::vector<uint8_t> rtBuf(static_cast<size_t>(elfEnd));
    in.seekg(0, std::ios::beg);
    in.read(reinterpret_cast<char*>(rtBuf.data()), static_cast<std::streamsize>(rtBuf.size()));

    uint64_t updOff = 0, updSz = 0;
    if (findElfSection(rtBuf, ".upd_info", updOff, updSz) && updSz > 0) {
        const char* p = reinterpret_cast<const char*>(rtBuf.data() + updOff);
        size_t len = ::strnlen(p, static_cast<size_t>(updSz));
        res.updInfo = trim(std::string(p, len));
    }

    // Detect legacy FUSE2 dependency in runtime ELF
    const char needle[] = "libfuse.so.2";
    auto it = std::search(rtBuf.begin(), rtBuf.end(), std::begin(needle), std::end(needle) - 1);
    res.needsFuse3Convert = (it != rtBuf.end());

    res.valid = res.isType2 || res.isType1 || res.hasSquashfs;
    if (!res.valid)
        res.error = tr("This binary does not appear to be a valid AppImage.");
    return res;
}

PreviewInfo extractPreview(const std::string& path)
{
    PreviewInfo p;
    p.inspection = inspectFile(path);
    p.name = p.inspection.guessedName;
    if (!p.inspection.valid)
        return p;

    // Freshly downloaded AppImages usually lack +x (0644). Temporarily add +x
    // so --appimage-extract can read the .desktop and icon without copying the file.
    struct stat origStat{};
    bool restoredMode = false;
    bool canExec = (::access(path.c_str(), X_OK) == 0);
    if (!canExec && ::stat(path.c_str(), &origStat) == 0) {
        if (::chmod(path.c_str(), origStat.st_mode | 0111) == 0) {
            canExec = true;
            restoredMode = true;
        }
    }
    if (canExec) {
        auto ext = extractFromAppImage(path, p.inspection.needsFuse3Convert || p.inspection.isType1);
        if (restoredMode)
            ::chmod(path.c_str(), origStat.st_mode);
        p.tempDir = ext.tempRoot.string();
        if (!ext.desktop.name.empty())
            p.name = ext.desktop.name;
        p.summary = ext.desktop.comment;
        p.version = !ext.desktop.version.empty() ? ext.desktop.version : guessVersionFromFilename(path);
        if (!ext.iconFile.empty())
            p.tempIconPath = ext.iconFile.string();
    }
    return p;
}

std::vector<AppImageMeta> listInstalled()
{
    std::vector<AppImageMeta> list;
    std::map<std::string, AppImageMeta> bySlug;
    std::error_code ec;
    auto scanRoot = [&](const std::string& root, bool isSys) {
        const fs::path dir = fs::path(root) / "meta";
        if (!fs::is_directory(dir, ec))
            return;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.path().extension() != ".conf")
                continue;
            auto meta = readMetaFile(entry.path());
            if (meta && fs::is_regular_file(meta->execPath, ec)) {
                meta->isSystem = isSys;
                bySlug[meta->slug] = std::move(*meta);
            }
        }
    };
    scanRoot(kSystemRoot, true);
    scanRoot(userStorageRoot(), false);
    for (auto& [slug, meta] : bySlug)
        list.push_back(std::move(meta));
    std::sort(list.begin(), list.end(), [](const AppImageMeta& a, const AppImageMeta& b) {
        return util::lower(a.name) < util::lower(b.name);
    });
    return list;
}

std::optional<AppImageMeta> findById(const std::string& id)
{
    if (!isAppImageId(id))
        return std::nullopt;
    const std::string slug = id.substr(std::strlen(kPrefix));
    std::error_code ec;
    for (const auto& [root, isSys] : {std::pair<std::string, bool>{userStorageRoot(), false},
                                      std::pair<std::string, bool>{kSystemRoot, true}}) {
        auto meta = readMetaFile(fs::path(root) / "meta" / (slug + ".conf"));
        if (meta && fs::is_regular_file(meta->execPath, ec)) {
            meta->isSystem = isSys;
            return meta;
        }
    }
    return std::nullopt;
}

std::string iconPathForId(const std::string& id)
{
    auto meta = findById(id);
    if (!meta || meta->iconPath.empty())
        return {};
    std::error_code ec;
    return fs::is_regular_file(meta->iconPath, ec) ? meta->iconPath : std::string{};
}

AppEntry toAppEntry(const AppImageMeta& m)
{
    AppEntry e;
    e.id = m.id;
    e.name = m.name;
    e.summary = !m.summary.empty() ? m.summary
                                   : (m.convertedFuse3 ? tr("AppImage · Converted to FUSE3") : "AppImage");
    e.developer = m.version.empty() ? "AppImage" : ("AppImage · " + m.version);
    e.license = m.convertedFuse3 ? "AppImage (FUSE3)" : "AppImage";
    e.categories = {"AppImage"};
    if (!m.summary.empty())
        e.description.push_back(m.summary);
    e.description.push_back(format(tr("Installed at {path}"), {{"path", m.execPath}}));
    if (m.convertedFuse3)
        e.description.push_back(tr("Legacy FUSE2 runtime automatically converted to Lírio's native FUSE3."));
    e.nameLower = util::lower(e.name);
    e.searchText = util::lower(e.name + " " + e.summary + " appimage");
    e.installed = true;
    return e;
}

flatpak::CancelFn installFile(const std::string& srcPath,
                              flatpak::ProgressFn progress,
                              std::function<void(bool ok, AppImageMeta meta, std::string error)> done,
                              cutefish::base::EventLoop& loop,
                              const std::string& overrideSlug,
                              const std::string& releaseTag,
                              const std::string& etag,
                              const std::string& lastModified,
                              bool systemWide)
{
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    auto postProgress = [&loop, progress](int pct, std::string status) {
        if (!progress)
            return;
        loop.post([progress, pct, status = std::move(status)]() mutable {
            progress(pct, std::move(status));
        });
    };

    std::thread([srcPath, overrideSlug, releaseTag, etag, lastModified, systemWide,
                 cancelled, postProgress, done, &loop]() {
        postProgress(10, tr("Inspecting AppImage…"));
        InspectionResult insp = inspectFile(srcPath);
        if (!insp.valid) {
            loop.post([done, err = insp.error]() {
                if (done) done(false, {}, err);
            });
            return;
        }
        if (cancelled->load()) {
            loop.post([done]() { if (done) done(false, {}, tr("Canceled")); });
            return;
        }

        const std::string targetRoot = systemWide ? std::string(kSystemRoot) : userStorageRoot();
        const std::string targetApps = targetRoot + "/apps";
        const std::string targetMeta = targetRoot + "/meta";
        const std::string targetDesktop = systemWide
                ? (targetRoot + "/exports/share/applications")
                : userDesktopDir();
        const std::string targetIcons = targetRoot + "/exports/share/icons/hicolor/256x256/apps";
        const bool needsElevation = systemWide && !isWritableDir(kSystemRoot);

        const std::string slug = !overrideSlug.empty() ? overrideSlug : sanitizeSlug(insp.guessedName);
        const std::string finalExec = targetApps + "/" + slug + ".AppImage";
        const std::string finalDesktop = targetDesktop + "/lirio-appimage-" + slug + ".desktop";
        const std::string finalConf = targetMeta + "/" + slug + ".conf";

        std::error_code ec;
        const fs::path stageRoot = fs::path("/tmp") / ("lirio-appimage-stage-" + slug);
        if (needsElevation) {
            fs::remove_all(stageRoot, ec);
            ensureDir(stageRoot);
        } else {
            ensureDir(targetApps);
            ensureDir(targetMeta);
            ensureDir(targetDesktop);
            ensureDir(targetIcons);
        }
        const std::string workBin = needsElevation ? (stageRoot / (slug + ".AppImage")).string() : finalExec;

        postProgress(35, insp.needsFuse3Convert && insp.hasSquashfs
                             ? tr("Converting runtime to FUSE3…")
                             : tr("Copying application…"));

        bool converted = false;
        std::string err;
        if (!copyOrConvertBinary(srcPath, workBin, insp, converted, err)) {
            if (needsElevation)
                fs::remove_all(stageRoot, ec);
            loop.post([done, err]() { if (done) done(false, {}, err); });
            return;
        }

        if (cancelled->load()) {
            fs::remove(workBin, ec);
            if (needsElevation)
                fs::remove_all(stageRoot, ec);
            loop.post([done]() { if (done) done(false, {}, tr("Canceled")); });
            return;
        }

        postProgress(70, tr("Extracting icon and menu entry…"));
        const bool needsExtractRun = insp.isType1 || (insp.needsFuse3Convert && !converted);
        ExtractedInfo ext = extractFromAppImage(workBin, needsExtractRun);

        // Preserve existing user updateUrl if reinstalling/updating the same slug
        auto existing = readMetaFile(fs::path(targetMeta) / (slug + ".conf"));

        AppImageMeta meta;
        meta.slug = slug;
        meta.id = std::string(kPrefix) + slug;
        meta.name = !ext.desktop.name.empty()
                ? ext.desktop.name
                : (existing && !existing->name.empty() ? existing->name : insp.guessedName);
        meta.summary = ext.desktop.comment;
        const std::string guessedVer = guessVersionFromFilename(srcPath);
        meta.version = !ext.desktop.version.empty() ? ext.desktop.version
                     : (!releaseTag.empty() ? releaseTag : guessedVer);
        meta.execPath = finalExec;
        meta.desktopPath = finalDesktop;
        meta.updInfo = insp.updInfo;
        meta.updateUrl = existing ? existing->updateUrl : std::string{};
        meta.releaseTag = !releaseTag.empty() ? releaseTag : (existing && !existing->releaseTag.empty() ? existing->releaseTag : meta.version);
        meta.etag = !etag.empty() ? etag : (existing ? existing->etag : std::string{});
        meta.lastModified = !lastModified.empty() ? lastModified : (existing ? existing->lastModified : std::string{});
        meta.convertedFuse3 = converted;
        meta.extractAndRun = needsExtractRun;
        meta.isSystem = systemWide;
        meta.sizeBytes = fs::file_size(workBin, ec);

        std::string workIcon;
        if (!ext.iconFile.empty()) {
            const std::string iconExt = detectIconExtension(ext.iconFile);
            const fs::path finalIcon = fs::path(targetIcons) / ("lirio-appimage-" + slug + iconExt);
            const fs::path dstIcon = needsElevation ? (stageRoot / ("icon" + iconExt)) : finalIcon;
            fs::copy_file(ext.iconFile, dstIcon, fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                meta.iconPath = finalIcon.string();
                workIcon = dstIcon.string();
            }
        }
        if (!ext.tempRoot.empty())
            fs::remove_all(ext.tempRoot, ec);

        // Resolve any missing shared libraries (e.g. Electron/GTK3/NSS) on demand.
        const bool useDeps = resolveDependencies(workBin, needsExtractRun, cancelled, postProgress);

        const std::string workDesktop = needsElevation ? (stageRoot / "app.desktop").string() : finalDesktop;
        {
            std::ofstream df(workDesktop, std::ios::trunc);
            if (df) {
                df << "[Desktop Entry]\n"
                   << "Type=Application\n"
                   << "Name=" << meta.name << "\n";
                if (!ext.desktop.genericName.empty())
                    df << "GenericName=" << ext.desktop.genericName << "\n";
                if (!meta.summary.empty())
                    df << "Comment=" << meta.summary << "\n";
                for (const auto& [lk, lv] : ext.desktop.localizedEntries)
                    df << lk << "=" << lv << "\n";
                std::string envPrefix;
                if (meta.extractAndRun)
                    envPrefix += "APPIMAGE_EXTRACT_AND_RUN=1 ";
                if (useDeps || fs::is_directory("/Apps/appimage/deps/lib", ec)) {
                    std::string ld = depsLibDir();
                    if (ld != "/Apps/appimage/deps/lib" && fs::is_directory("/Apps/appimage/deps/lib", ec))
                        ld += ":/Apps/appimage/deps/lib";
                    envPrefix += "LD_LIBRARY_PATH=\"" + ld + "\" ";
                    if (fs::is_directory(depsSchemasDir(), ec))
                        envPrefix += "GSETTINGS_SCHEMA_DIR=\"" + depsSchemasDir() + "\" ";
                    else if (fs::is_directory("/Apps/appimage/deps/share/glib-2.0/schemas", ec))
                        envPrefix += "GSETTINGS_SCHEMA_DIR=\"/Apps/appimage/deps/share/glib-2.0/schemas\" ";
                }
                const std::string execBase = !envPrefix.empty()
                        ? ("env " + envPrefix + "\"" + meta.execPath + "\"")
                        : ("\"" + meta.execPath + "\"");
                df << "Exec=" << execBase << " %U\n";
                df << "TryExec=" << meta.execPath << "\n";
                if (!meta.iconPath.empty())
                    df << "Icon=" << meta.iconPath << "\n";
                const std::string wmClass = !ext.desktop.startupWmClass.empty()
                        ? ext.desktop.startupWmClass
                        : ext.desktop.desktopStem;
                if (!wmClass.empty())
                    df << "StartupWMClass=" << wmClass << "\n";
                if (!ext.desktop.startupNotify.empty())
                    df << "StartupNotify=" << ext.desktop.startupNotify << "\n";
                df << "Terminal=" << (ext.desktop.terminal ? "true" : "false") << "\n";
                if (!ext.desktop.categories.empty())
                    df << "Categories=" << ext.desktop.categories << "\n";
                else
                    df << "Categories=Utility;\n";
                if (!ext.desktop.keywords.empty())
                    df << "Keywords=" << ext.desktop.keywords << "\n";
                if (!ext.desktop.mimeType.empty())
                    df << "MimeType=" << ext.desktop.mimeType << "\n";
                std::vector<const ParsedDesktopAction*> validActions;
                for (const auto& act : ext.desktop.actions) {
                    if (!act.id.empty() && !act.name.empty())
                        validActions.push_back(&act);
                }
                if (!validActions.empty()) {
                    df << "Actions=";
                    for (const auto* act : validActions)
                        df << act->id << ";";
                    df << "\n";
                }
                df << "X-Lirio-AppImage=true\n";
                for (const auto* act : validActions) {
                    df << "\n[Desktop Action " << act->id << "]\n"
                       << "Name=" << act->name << "\n";
                    for (const auto& [lk, lv] : act->localizedNames)
                        df << lk << "=" << lv << "\n";
                    df << "Exec=" << execBase;
                    if (!act->args.empty())
                        df << " " << act->args;
                    df << "\n";
                }
            }
        }

        if (needsElevation) {
            postProgress(88, tr("Authenticating system-wide installation…"));
            const fs::path stageConf = stageRoot / "app.conf";
            writeMetaToPath(meta, stageConf);
            std::string pkOut;
            const int rc = runCommandCapture(
                {"pkexec", "sh", "-c",
                 "set -e; "
                 "mkdir -p \"$1/apps\" \"$1/meta\" \"$1/exports/share/applications\" \"$1/exports/share/icons/hicolor/256x256/apps\"; "
                 "install -m 0755 \"$2\" \"$3\"; "
                 "install -m 0644 \"$4\" \"$5\"; "
                 "install -m 0644 \"$6\" \"$7\"; "
                 "if [ -n \"$8\" ] && [ -f \"$8\" ]; then install -m 0644 \"$8\" \"$9\"; fi; "
                 "update-desktop-database \"$1/exports/share/applications\" 2>/dev/null || true",
                 "_", targetRoot, workBin, finalExec, workDesktop, finalDesktop,
                 stageConf.string(), finalConf, workIcon, meta.iconPath},
                pkOut);
            fs::remove_all(stageRoot, ec);
            if (rc != 0) {
                loop.post([done]() {
                    if (done) done(false, {}, tr("Administrator authentication canceled or failed."));
                });
                return;
            }
        } else {
            postProgress(92, tr("Finalizing installation…"));
            writeMetaToPath(meta, finalConf);
            std::string ignored;
            runCommandCapture({"update-desktop-database", targetDesktop}, ignored);
        }

        // Also symlink into ~/.local/share/applications when system-wide so
        // Cutefish Launchpad's inotify watcher picks up the new AppImage immediately.
        const std::string uDir = userDesktopDir();
        if (uDir != targetDesktop && ensureDir(uDir)) {
            const fs::path linkPath = fs::path(uDir) / ("lirio-appimage-" + slug + ".desktop");
            fs::remove(linkPath, ec);
            fs::create_symlink(meta.desktopPath, linkPath, ec);
        }

        postProgress(100, tr("Installed"));
        loop.post([done, meta = std::move(meta)]() mutable {
            if (done) done(true, std::move(meta), {});
        });
    }).detach();

    return [cancelled]() { cancelled->store(true); };
}

bool uninstall(const std::string& id)
{
    auto meta = findById(id);
    if (!meta)
        return false;
    std::error_code ec;
    const fs::path metaPath = fs::path(meta->isSystem ? std::string(kSystemRoot) : userStorageRoot())
            / "meta" / (meta->slug + ".conf");
    const fs::path userLink = fs::path(userDesktopDir()) / ("lirio-appimage-" + meta->slug + ".desktop");
    if (meta->isSystem && !isWritableDir(kSystemRoot)) {
        std::string ignored;
        const int rc = runCommandCapture(
            {"pkexec", "sh", "-c",
             "rm -f -- \"$1\" \"$2\" \"$3\" \"$4\"; "
             "update-desktop-database /Apps/appimage/exports/share/applications 2>/dev/null || true",
             "_", meta->execPath, meta->desktopPath, meta->iconPath, metaPath.string()},
            ignored);
        if (rc != 0)
            return false;
        fs::remove(userLink, ec);
        return true;
    }
    fs::remove(meta->execPath, ec);
    if (!meta->desktopPath.empty())
        fs::remove(meta->desktopPath, ec);
    fs::remove(userLink, ec);
    if (!meta->iconPath.empty())
        fs::remove(meta->iconPath, ec);
    fs::remove(metaPath, ec);
    std::string ignored;
    runCommandCapture({"update-desktop-database", meta->isSystem ? (std::string(kSystemRoot) + "/exports/share/applications") : userDesktopDir()}, ignored);
    return true;
}

void launch(const std::string& id)
{
    auto meta = findById(id);
    if (!meta)
        return;
    pid_t pid = ::fork();
    if (pid == 0) {
        ::setsid();
        if (meta->extractAndRun)
            ::setenv("APPIMAGE_EXTRACT_AND_RUN", "1", 1);
        std::error_code ec;
        std::string ld;
        if (hasInstalledDeps())
            ld = depsLibDir();
        if (fs::is_directory("/Apps/appimage/deps/lib", ec)
            && ld.find("/Apps/appimage/deps/lib") == std::string::npos) {
            if (!ld.empty())
                ld += ":";
            ld += "/Apps/appimage/deps/lib";
        }
        if (!ld.empty()) {
            const char* cur = std::getenv("LD_LIBRARY_PATH");
            if (cur && *cur)
                ld = std::string(cur) + ":" + ld;
            ::setenv("LD_LIBRARY_PATH", ld.c_str(), 1);
            if (fs::is_directory(depsSchemasDir(), ec))
                ::setenv("GSETTINGS_SCHEMA_DIR", depsSchemasDir().c_str(), 1);
            else if (fs::is_directory("/Apps/appimage/deps/share/glib-2.0/schemas", ec))
                ::setenv("GSETTINGS_SCHEMA_DIR", "/Apps/appimage/deps/share/glib-2.0/schemas", 1);
        }
        ::execl(meta->execPath.c_str(), meta->execPath.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
}

bool setUpdateUrl(const std::string& id, const std::string& url)
{
    auto meta = findById(id);
    if (!meta)
        return false;
    meta->updateUrl = trim(url);
    return writeMeta(*meta);
}

std::string effectiveUpdateSourceLabel(const AppImageMeta& meta)
{
    const UpdateSource src = parseUpdateSource(meta);
    switch (src.kind) {
    case UpdateSource::Kind::GitHub:
        return "GitHub · " + src.owner + "/" + src.repo
               + (meta.updateUrl.empty() ? (std::string(" (") + tr("automatic") + ")") : "");
    case UpdateSource::Kind::Codeberg:
        return "Codeberg · " + src.owner + "/" + src.repo;
    case UpdateSource::Kind::GitLab:
        return "GitLab · " + src.owner + "/" + src.repo;
    case UpdateSource::Kind::Static:
        return std::string(tr("Static URL"))
               + (meta.updateUrl.empty() ? (std::string(" (") + tr("automatic") + ")") : "");
    case UpdateSource::Kind::None:
        return tr("Not configured");
    }
    return tr("Not configured");
}

void checkUpdates(std::function<void(std::vector<AppImageUpdate>)> done,
                  cutefish::base::EventLoop& loop)
{
    auto installed = listInstalled();
    if (installed.empty()) {
        loop.post([done]() { if (done) done({}); });
        return;
    }

    std::thread([installed = std::move(installed), done, &loop]() {
        std::vector<AppImageUpdate> updates;
        for (const auto& m : installed) {
            if (auto u = checkSingleApp(m))
                updates.push_back(std::move(*u));
        }
        loop.post([done, updates = std::move(updates)]() mutable {
            if (done) done(std::move(updates));
        });
    }).detach();
}

flatpak::CancelFn updateApp(const AppImageUpdate& upd,
                            flatpak::ProgressFn progress,
                            std::function<void(bool ok, std::string error)> done,
                            cutefish::base::EventLoop& loop)
{
    auto meta = findById(upd.id);
    if (!meta) {
        if (done) done(false, tr("AppImage not found."));
        return {};
    }
    auto cancelled = std::make_shared<std::atomic<bool>>(false);
    auto childPid = std::make_shared<std::atomic<pid_t>>(0);

    auto postProgress = [&loop, progress](int pct, std::string status) {
        if (!progress)
            return;
        loop.post([progress, pct, status = std::move(status)]() mutable {
            progress(pct, std::move(status));
        });
    };

    std::thread([upd, slug = meta->slug, isSystem = meta->isSystem, cancelled, childPid, postProgress, progress, done, &loop]() {
        postProgress(5, tr("Downloading update…"));
        const std::string tmpDl = "/tmp/lirio-appimage-dl-" + slug + ".AppImage";
        std::error_code ec;
        fs::remove(tmpDl, ec);

        // Fetch Content-Length if available for smooth progress bar
        uint64_t totalBytes = 0;
        {
            std::string hdrs;
            if (runCommandCapture({"curl", "-fsSIL", "--max-time", "10", upd.downloadUrl}, hdrs) == 0) {
                std::istringstream iss(hdrs);
                std::string line;
                while (std::getline(iss, line)) {
                    if (util::lower(line).rfind("content-length:", 0) == 0)
                        totalBytes = std::strtoull(trim(line.substr(15)).c_str(), nullptr, 10);
                }
            }
        }

        pid_t pid = ::fork();
        if (pid == 0) {
            ::execlp("curl", "curl", "-fsSL", "--retry", "3", "-o", tmpDl.c_str(),
                     upd.downloadUrl.c_str(), static_cast<char*>(nullptr));
            ::_exit(127);
        }
        childPid->store(pid);

        int status = 0;
        while (::waitpid(pid, &status, WNOHANG) == 0) {
            if (cancelled->load()) {
                ::kill(pid, SIGTERM);
                ::waitpid(pid, &status, 0);
                fs::remove(tmpDl, ec);
                loop.post([done]() { if (done) done(false, tr("Canceled")); });
                return;
            }
            if (totalBytes > 0 && fs::is_regular_file(tmpDl, ec)) {
                uint64_t cur = fs::file_size(tmpDl, ec);
                int pct = 5 + static_cast<int>((cur * 65) / totalBytes);
                if (pct > 70) pct = 70;
                postProgress(pct, format(tr("Downloading update ({done} / {total} MB)…"),
                                         {{"done", std::to_string(cur / (1024 * 1024))},
                                          {"total", std::to_string(totalBytes / (1024 * 1024))}}));
            }
            ::usleep(250000);
        }
        childPid->store(0);

        if (!WIFEXITED(status) || WEXITSTATUS(status) != 0 || !fs::is_regular_file(tmpDl, ec)) {
            fs::remove(tmpDl, ec);
            loop.post([done]() { if (done) done(false, tr("Failed to download update.")); });
            return;
        }

        postProgress(75, tr("Applying update…"));
        loop.post([tmpDl, slug, isSystem, upd, progress, done, &loop]() {
            installFile(
                tmpDl,
                [progress](int p, std::string s) {
                    if (progress)
                        progress(75 + (p * 25) / 100, std::move(s));
                },
                [tmpDl, done](bool ok, AppImageMeta, std::string err) {
                    std::error_code rec;
                    fs::remove(tmpDl, rec);
                    if (done) done(ok, std::move(err));
                },
                loop, slug, upd.newTag, upd.newEtag, upd.newLastModified, isSystem);
        });
    }).detach();

    return [cancelled, childPid]() {
        cancelled->store(true);
        pid_t p = childPid->load();
        if (p > 0)
            ::kill(p, SIGTERM);
    };
}

} // namespace store::appimage
