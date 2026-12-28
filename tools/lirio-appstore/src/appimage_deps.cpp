// SPDX-License-Identifier: BSD-3-Clause

#include "appimage_deps.h"
#include "appimage.h"

#include "base/i18n.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <poll.h>
#include <set>
#include <signal.h>
#include <sstream>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace fs = std::filesystem;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace store::appimage {
namespace {

constexpr const char* kDebianMirror = "https://deb.debian.org/debian";
constexpr const char* kPackagesUrl = "https://deb.debian.org/debian/dists/trixie/main/binary-amd64/Packages.xz";
constexpr const char* kContentsUrl = "https://deb.debian.org/debian/dists/trixie/main/Contents-amd64.gz";
constexpr time_t kCacheTtlSeconds = 24 * 60 * 60;

bool ensureDir(const fs::path& dir)
{
    std::error_code ec;
    fs::create_directories(dir, ec);
    return !ec && fs::is_directory(dir, ec);
}

std::string depsCacheDir() { return storageRoot() + "/deps/cache"; }

std::string trim(std::string_view sv)
{
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front())))
        sv.remove_prefix(1);
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())))
        sv.remove_suffix(1);
    return std::string(sv);
}

// Never download core libc, C++ runtime, GPU, or Wayland libraries from Debian —
// those must always come from the host Lírio OS.
bool isBlacklistedSoname(const std::string& so)
{
    static const char* const kPrefixes[] = {
        "libc.so", "libm.so", "libdl.so", "libpthread.so", "librt.so",
        "libresolv.so", "libutil.so", "libanl.so", "libcrypt.so",
        "ld-linux-", "linux-vdso.", "libstdc++.so", "libgcc_s.so",
        "libGLdispatch.so", "libEGL.so",
        "libGLESv", "libvulkan.so", "libdrm",
        "libgbm.so", "libwayland-", "libnvidia-", "libcuda",
        "libasound.so", "libpipewire-", "libpulse", "libdbus-1.so",
        "libsystemd.so", "libudev.so",
    };
    for (const char* p : kPrefixes) {
        if (so.rfind(p, 0) == 0)
            return true;
    }
    return false;
}

// Fast built-in mapping from common desktop sonames (Electron, Chromium, GTK3,
// Qt, SDL) to Debian Trixie package names, avoiding the 40 MB Contents index
// in 99% of cases.
const std::unordered_map<std::string, std::string>& knownSonameMap()
{
    static const std::unordered_map<std::string, std::string> kMap = {
        {"libnspr4.so", "libnspr4"},
        {"libplc4.so", "libnspr4"},
        {"libplds4.so", "libnspr4"},
        {"libnss3.so", "libnss3"},
        {"libnssutil3.so", "libnss3"},
        {"libsmime3.so", "libnss3"},
        {"libssl3.so", "libnss3"},
        {"libatk-1.0.so.0", "libatk1.0-0t64"},
        {"libatk-bridge-2.0.so.0", "libatk-bridge2.0-0t64"},
        {"libatspi.so.0", "libatspi2.0-0t64"},
        {"libcups.so.2", "libcups2t64"},
        {"libcairo.so.2", "libcairo2"},
        {"libcairo-gobject.so.2", "libcairo-gobject2"},
        {"libpango-1.0.so.0", "libpango-1.0-0"},
        {"libpangocairo-1.0.so.0", "libpangocairo-1.0-0"},
        {"libpangoft2-1.0.so.0", "libpangoft2-1.0-0"},
        {"libgtk-3.so.0", "libgtk-3-0t64"},
        {"libgdk-3.so.0", "libgtk-3-0t64"},
        {"libXcomposite.so.1", "libxcomposite1"},
        {"libXdamage.so.1", "libxdamage1"},
        {"libXrandr.so.2", "libxrandr2"},
        {"libXtst.so.6", "libxtst6"},
        {"libXScrnSaver.so.1", "libxss1"},
        {"libXinerama.so.1", "libxinerama1"},
        {"libXcursor.so.1", "libxcursor1"},
        {"libXi.so.6", "libxi6"},
        {"libXfixes.so.3", "libxfixes3"},
        {"libXrender.so.1", "libxrender1"},
        {"libthai.so.0", "libthai0"},
        {"libdatrie.so.1", "libdatrie1"},
        {"libfribidi.so.0", "libfribidi0"},
        {"libpixman-1.so.0", "libpixman-1-0"},
        {"libxcb-render.so.0", "libxcb-render0"},
        {"libxcb-shm.so.0", "libxcb-shm0"},
        {"libepoxy.so.0", "libepoxy0"},
        {"libcolord.so.2", "libcolord2"},
        {"libavahi-client.so.3", "libavahi-client3"},
        {"libavahi-common.so.3", "libavahi-common3"},
        {"libgnutls.so.30", "libgnutls30t64"},
        {"libgssapi_krb5.so.2", "libgssapi-krb5-2"},
        {"libkrb5.so.3", "libkrb5-3"},
        {"libk5crypto.so.3", "libk5crypto3"},
        {"libkrb5support.so.0", "libkrb5support0"},
        {"libcom_err.so.2", "libcom-err2"},
        {"libkeyutils.so.1", "libkeyutils1"},
        {"libhogweed.so.6", "libhogweed6t64"},
        {"libnettle.so.8", "libnettle8t64"},
        {"libgmp.so.10", "libgmp10"},
        {"libp11-kit.so.0", "libp11-kit0"},
        {"libtasn1.so.6", "libtasn1-6"},
        {"libunistring.so.5", "libunistring5"},
        {"libidn2.so.0", "libidn2-0"},
        {"libnotify.so.4", "libnotify4"},
        {"libsecret-1.so.0", "libsecret-1-0"},
        {"libcloudproviders.so.0", "libcloudproviders0"},
        {"liblcms2.so.2", "liblcms2-2"},
        {"libgraphite2.so.3", "libgraphite2-3"},
        {"libX11-xcb.so.1", "libx11-xcb1"},
        {"libxkbfile.so.1", "libxkbfile1"},
        {"libSDL2-2.0.so.0", "libsdl2-2.0-0"},
        {"libGL.so.1", "libgl1"},
        {"libGLX.so.0", "libglx0"},
        {"libOpenGL.so.0", "libopengl0"},
    };
    return kMap;
}

int runCmd(const std::vector<std::string>& args,
           std::string& stdoutOut,
           const std::string& ldLibraryPath = {})
{
    stdoutOut.clear();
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
        int devnull = ::open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            ::dup2(devnull, STDERR_FILENO);
            ::close(devnull);
        }
        ::close(pipefd[1]);
        if (!ldLibraryPath.empty())
            ::setenv("LD_LIBRARY_PATH", ldLibraryPath.c_str(), 1);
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
        stdoutOut.append(buf, static_cast<size_t>(n));
    ::close(pipefd[0]);
    int status = 0;
    ::waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool isElfFile(const fs::path& p)
{
    std::ifstream f(p, std::ios::binary);
    if (!f)
        return false;
    unsigned char magic[4] = {};
    f.read(reinterpret_cast<char*>(magic), 4);
    return f.gcount() == 4 && magic[0] == 0x7f && magic[1] == 'E' && magic[2] == 'L' && magic[3] == 'F';
}

// Parses `ldd` output for `<soname> => not found` entries.
void collectMissingFromLdd(const fs::path& binary,
                           const std::string& ldPath,
                           std::set<std::string>& missing)
{
    std::string out;
    if (runCmd({"ldd", binary.string()}, out, ldPath) != 0 && out.empty())
        return;
    std::istringstream iss(out);
    std::string line;
    while (std::getline(iss, line)) {
        size_t pos = line.find("=> not found");
        if (pos == std::string::npos)
            continue;
        std::string so = trim(std::string_view(line).substr(0, pos));
        if (!so.empty() && so.find('/') == std::string::npos && !isBlacklistedSoname(so))
            missing.insert(so);
    }
}

// Mounts a Type-2 AppImage temporarily via --appimage-mount, returning the
// mountpoint and child PID (caller must SIGTERM + waitpid).
bool mountAppImageTemp(const std::string& appImagePath, std::string& mountPoint, pid_t& childPid)
{
    mountPoint.clear();
    childPid = -1;
    int pipefd[2];
    if (::pipe(pipefd) != 0)
        return false;
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        return false;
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
        ::execl(appImagePath.c_str(), appImagePath.c_str(), "--appimage-mount", static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(pipefd[1]);

    std::string line;
    char ch = 0;
    struct pollfd pfd = {pipefd[0], POLLIN, 0};
    for (int tries = 0; tries < 50; ++tries) {
        int r = ::poll(&pfd, 1, 100);
        if (r > 0 && (pfd.revents & POLLIN)) {
            ssize_t n = ::read(pipefd[0], &ch, 1);
            if (n <= 0)
                break;
            if (ch == '\n')
                break;
            line.push_back(ch);
        } else if (r < 0) {
            break;
        }
    }
    ::close(pipefd[0]);

    line = trim(line);
    std::error_code ec;
    if (!line.empty() && fs::is_directory(line, ec)) {
        mountPoint = line;
        childPid = pid;
        return true;
    }
    ::kill(pid, SIGTERM);
    ::waitpid(pid, nullptr, 0);
    return false;
}

void unmountAppImageTemp(pid_t pid)
{
    if (pid <= 0)
        return;
    ::kill(pid, SIGTERM);
    int status = 0;
    for (int i = 0; i < 20; ++i) {
        if (::waitpid(pid, &status, WNOHANG) == pid)
            return;
        ::usleep(50000);
    }
    ::kill(pid, SIGKILL);
    ::waitpid(pid, &status, 0);
}

std::vector<fs::path> findAppImageExecutables(const fs::path& mountRoot)
{
    std::vector<fs::path> bins;
    std::error_code ec;
    auto scanDir = [&](const fs::path& dir) {
        if (!fs::is_directory(dir, ec))
            return;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec))
                continue;
            const auto perms = entry.status(ec).permissions();
            const bool isExec = (perms & (fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec))
                                != fs::perms::none;
            if (!isExec)
                continue;
            const std::string name = entry.path().filename().string();
            if (name.find(".so") != std::string::npos)
                continue;
            if (isElfFile(entry.path()))
                bins.push_back(entry.path());
            if (bins.size() >= 12)
                return;
        }
    };
    scanDir(mountRoot);
    scanDir(mountRoot / "usr" / "bin");
    scanDir(mountRoot / "bin");
    return bins;
}

bool ensureCachedFile(const std::string& url, const fs::path& dst)
{
    std::error_code ec;
    if (fs::is_regular_file(dst, ec) && fs::file_size(dst, ec) > 0) {
        struct stat st {};
        if (::stat(dst.c_str(), &st) == 0 && (std::time(nullptr) - st.st_mtime) < kCacheTtlSeconds)
            return true;
    }
    ensureDir(dst.parent_path());
    const fs::path tmp = dst.string() + ".part." + std::to_string(::getpid());
    std::string ignored;
    int rc = runCmd({"curl", "-fsSL", "--http1.1", "--retry", "3", "--connect-timeout", "15",
                     "-o", tmp.string(), url}, ignored);
    if (rc != 0 || !fs::is_regular_file(tmp, ec) || fs::file_size(tmp, ec) == 0) {
        fs::remove(tmp, ec);
        return false;
    }
    fs::rename(tmp, dst, ec);
    return !ec;
}

// Fallback lookup in Debian Trixie Contents-amd64.gz for sonames not in knownSonameMap().
std::unordered_map<std::string, std::string> lookupSonamesInContents(const std::set<std::string>& sonames)
{
    std::unordered_map<std::string, std::string> result;
    if (sonames.empty())
        return result;
    const fs::path contentsPath = fs::path(depsCacheDir()) / "Contents-amd64.gz";
    if (!ensureCachedFile(kContentsUrl, contentsPath))
        return result;

    // Stream-decompress via gzip -dc
    int pipefd[2];
    if (::pipe(pipefd) != 0)
        return result;
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        return result;
    }
    if (pid == 0) {
        ::close(pipefd[0]);
        ::dup2(pipefd[1], STDOUT_FILENO);
        ::close(pipefd[1]);
        ::execlp("gzip", "gzip", "-dc", contentsPath.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(pipefd[1]);

    FILE* fp = ::fdopen(pipefd[0], "r");
    if (fp) {
        char buf[1024];
        while (std::fgets(buf, sizeof(buf), fp)) {
            std::string_view line(buf);
            const bool isLib = (line.rfind("usr/lib/x86_64-linux-gnu/", 0) == 0
                                || line.rfind("lib/x86_64-linux-gnu/", 0) == 0);
            if (!isLib)
                continue;
            size_t sp = line.find_first_of(" \t");
            if (sp == std::string_view::npos)
                continue;
            std::string_view path = line.substr(0, sp);
            size_t slash = path.rfind('/');
            if (slash == std::string_view::npos)
                continue;
            std::string file(path.substr(slash + 1));
            if (sonames.find(file) == sonames.end() || result.count(file))
                continue;
            std::string rest = trim(line.substr(sp));
            // Format: section/pkg[,section/pkg2]
            size_t comma = rest.find(',');
            if (comma != std::string::npos)
                rest.resize(comma);
            size_t secSlash = rest.rfind('/');
            if (secSlash != std::string::npos)
                rest = rest.substr(secSlash + 1);
            if (!rest.empty())
                result[file] = rest;
            if (result.size() == sonames.size())
                break;
        }
        std::fclose(fp);
    } else {
        ::close(pipefd[0]);
    }
    ::kill(pid, SIGTERM);
    ::waitpid(pid, nullptr, 0);
    return result;
}

// Resolves a set of Debian package names to their current relative `Filename:`
// paths in Debian Trixie Packages.xz.
std::unordered_map<std::string, std::string> lookupPackagesInIndex(const std::set<std::string>& pkgs)
{
    std::unordered_map<std::string, std::string> result;
    if (pkgs.empty())
        return result;
    const fs::path indexPath = fs::path(depsCacheDir()) / "Packages.xz";
    if (!ensureCachedFile(kPackagesUrl, indexPath))
        return result;

    int pipefd[2];
    if (::pipe(pipefd) != 0)
        return result;
    pid_t pid = ::fork();
    if (pid < 0) {
        ::close(pipefd[0]);
        ::close(pipefd[1]);
        return result;
    }
    if (pid == 0) {
        ::close(pipefd[0]);
        ::dup2(pipefd[1], STDOUT_FILENO);
        ::close(pipefd[1]);
        ::execlp("xz", "xz", "-dc", indexPath.c_str(), static_cast<char*>(nullptr));
        ::_exit(127);
    }
    ::close(pipefd[1]);

    FILE* fp = ::fdopen(pipefd[0], "r");
    if (fp) {
        char buf[2048];
        std::string currentPkg;
        bool wanted = false;
        while (std::fgets(buf, sizeof(buf), fp)) {
            std::string_view line(buf);
            if (line == "\n" || line == "\r\n") {
                currentPkg.clear();
                wanted = false;
                continue;
            }
            if (line.rfind("Package: ", 0) == 0) {
                currentPkg = trim(line.substr(9));
                wanted = (pkgs.find(currentPkg) != pkgs.end() && !result.count(currentPkg));
            } else if (wanted && line.rfind("Filename: ", 0) == 0) {
                result[currentPkg] = trim(line.substr(10));
                if (result.size() == pkgs.size())
                    break;
            }
        }
        std::fclose(fp);
    } else {
        ::close(pipefd[0]);
    }
    ::kill(pid, SIGTERM);
    ::waitpid(pid, nullptr, 0);
    return result;
}

// Pure C++ `ar` archive reader: extracts `data.tar.{xz,zst,gz}` from a .deb file.
bool extractDataTarFromDeb(const fs::path& debPath, const fs::path& outDir, fs::path& outTarPath)
{
    std::ifstream in(debPath, std::ios::binary);
    if (!in)
        return false;
    char magic[8] = {};
    in.read(magic, 8);
    if (in.gcount() != 8 || std::memcmp(magic, "!<arch>\n", 8) != 0)
        return false;

    while (in.good()) {
        char hdr[60] = {};
        in.read(hdr, 60);
        if (in.gcount() != 60)
            break;
        if (hdr[58] != '`' || hdr[59] != '\n')
            break;

        std::string name = trim(std::string_view(hdr, 16));
        if (!name.empty() && name.back() == '/')
            name.pop_back();
        std::string sizeStr = trim(std::string_view(hdr + 48, 10));
        uint64_t size = 0;
        try {
            size = std::stoull(sizeStr);
        } catch (...) {
            break;
        }

        if (name.rfind("data.tar", 0) == 0) {
            outTarPath = outDir / name;
            std::ofstream out(outTarPath, std::ios::binary | std::ios::trunc);
            if (!out)
                return false;
            std::vector<char> buf(65536);
            uint64_t rem = size;
            while (rem > 0) {
                size_t chunk = static_cast<size_t>(std::min<uint64_t>(rem, buf.size()));
                in.read(buf.data(), static_cast<std::streamsize>(chunk));
                if (in.gcount() <= 0)
                    return false;
                out.write(buf.data(), in.gcount());
                rem -= static_cast<uint64_t>(in.gcount());
            }
            return out.good();
        }
        uint64_t skip = size + (size & 1);
        in.seekg(static_cast<std::streamoff>(skip), std::ios::cur);
    }
    return false;
}

bool downloadAndExtractDeb(const std::string& relFilename,
                           std::vector<fs::path>& newlyInstalledLibs,
                           bool& installedSchemas)
{
    std::error_code ec;
    const fs::path tmpRoot = fs::temp_directory_path(ec)
                             / ("lirio-deb-" + std::to_string(::getpid()) + "-" + std::to_string(std::rand()));
    ensureDir(tmpRoot);
    const fs::path debPath = tmpRoot / "pkg.deb";
    const fs::path extractDir = tmpRoot / "root";
    ensureDir(extractDir);

    std::string ignored;
    const std::string url = std::string(kDebianMirror) + "/" + relFilename;
    bool ok = false;
    if (runCmd({"curl", "-fsSL", "--http1.1", "--retry", "3", "--connect-timeout", "15",
                "-o", debPath.string(), url}, ignored) == 0) {
        fs::path dataTar;
        if (extractDataTarFromDeb(debPath, tmpRoot, dataTar)
            && runCmd({"tar", "-xf", dataTar.string(), "-C", extractDir.string()}, ignored) == 0) {
            ensureDir(depsLibDir());
            for (const char* sub : {"usr/lib/x86_64-linux-gnu", "lib/x86_64-linux-gnu"}) {
                const fs::path srcDir = extractDir / sub;
                if (!fs::is_directory(srcDir, ec))
                    continue;
                for (const auto& entry : fs::directory_iterator(srcDir, ec)) {
                    const std::string fname = entry.path().filename().string();
                    if (fname.find(".so") == std::string::npos)
                        continue;
                    if (isBlacklistedSoname(fname))
                        continue;
                    const fs::path dst = fs::path(depsLibDir()) / fname;
                    if (entry.is_symlink(ec)) {
                        fs::path target = fs::read_symlink(entry.path(), ec);
                        fs::remove(dst, ec);
                        fs::create_symlink(target, dst, ec);
                    } else if (entry.is_regular_file(ec)) {
                        fs::copy_file(entry.path(), dst, fs::copy_options::overwrite_existing, ec);
                        if (!ec)
                            newlyInstalledLibs.push_back(dst);
                    }
                }
            }
            // Also copy GSettings XML schemas (e.g. libgtk-3-common) if present
            const fs::path schemasSrc = extractDir / "usr/share/glib-2.0/schemas";
            if (fs::is_directory(schemasSrc, ec)) {
                ensureDir(depsSchemasDir());
                for (const auto& entry : fs::directory_iterator(schemasSrc, ec)) {
                    if (entry.is_regular_file(ec)) {
                        fs::copy_file(entry.path(), fs::path(depsSchemasDir()) / entry.path().filename(),
                                      fs::copy_options::overwrite_existing, ec);
                        installedSchemas = true;
                    }
                }
            }
            ok = true;
        }
    }
    fs::remove_all(tmpRoot, ec);
    return ok;
}

} // namespace

std::string depsLibDir() { return storageRoot() + "/deps/lib"; }
std::string depsSchemasDir() { return storageRoot() + "/deps/share/glib-2.0/schemas"; }

bool hasInstalledDeps()
{
    std::error_code ec;
    const fs::path dir(depsLibDir());
    if (!fs::is_directory(dir, ec))
        return false;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.path().filename().string().find(".so") != std::string::npos)
            return true;
    }
    return false;
}

bool resolveDependencies(const std::string& appImagePath,
                         bool useExtractAndRun,
                         const std::shared_ptr<std::atomic<bool>>& cancelled,
                         const std::function<void(int pct, const std::string& status)>& progress)
{
    if (useExtractAndRun)
        return hasInstalledDeps();

    std::string mountPoint;
    pid_t mountPid = -1;
    if (!mountAppImageTemp(appImagePath, mountPoint, mountPid))
        return hasInstalledDeps();

    std::vector<fs::path> bins = findAppImageExecutables(mountPoint);
    const std::string baseLd = mountPoint + "/usr/lib:" + mountPoint + "/lib:" + depsLibDir();

    std::set<std::string> missing;
    for (const auto& bin : bins)
        collectMissingFromLdd(bin, baseLd, missing);

    unmountAppImageTemp(mountPid);

    if (missing.empty())
        return hasInstalledDeps();

    if (cancelled && cancelled->load())
        return false;

    ensureDir(depsLibDir());
    ensureDir(depsCacheDir());

    std::unordered_set<std::string> downloadedPkgs;
    bool installedAny = false;
    bool installedSchemas = false;
    const auto& fastMap = knownSonameMap();

    for (int pass = 0; pass < 6 && !missing.empty(); ++pass) {
        if (cancelled && cancelled->load())
            break;

        if (progress)
            progress(76 + pass * 3, format(tr("Resolving shared libraries ({count} missing)…"),
                                           {{"count", std::to_string(missing.size())}}));

        std::set<std::string> wantedPkgs;
        std::set<std::string> unknownSonames;
        for (const auto& so : missing) {
            auto it = fastMap.find(so);
            if (it != fastMap.end()) {
                if (!downloadedPkgs.count(it->second))
                    wantedPkgs.insert(it->second);
            } else {
                unknownSonames.insert(so);
            }
        }

        if (!unknownSonames.empty()) {
            if (progress)
                progress(78 + pass * 3, tr("Looking up libraries in Debian repository…"));
            auto found = lookupSonamesInContents(unknownSonames);
            for (const auto& [so, pkg] : found) {
                if (!downloadedPkgs.count(pkg))
                    wantedPkgs.insert(pkg);
            }
        }

        // If GTK3 is being pulled in, also pull libgtk-3-common (GSettings schemas)
        // and libepoxy0 (Debian's libgdk-3 requires GLX symbols in libepoxy, while
        // the host libepoxy is EGL-only).
        if (wantedPkgs.count("libgtk-3-0t64")) {
            if (!downloadedPkgs.count("libgtk-3-common"))
                wantedPkgs.insert("libgtk-3-common");
            if (!downloadedPkgs.count("libepoxy0"))
                wantedPkgs.insert("libepoxy0");
        }

        if (wantedPkgs.empty())
            break;

        auto pkgUrls = lookupPackagesInIndex(wantedPkgs);
        if (pkgUrls.empty())
            break;

        std::vector<fs::path> newlyInstalledLibs;
        size_t doneCount = 0;
        for (const auto& [pkg, relPath] : pkgUrls) {
            if (cancelled && cancelled->load())
                break;
            downloadedPkgs.insert(pkg);
            ++doneCount;
            if (progress)
                progress(80 + static_cast<int>((doneCount * 10) / std::max<size_t>(1, pkgUrls.size())),
                         format(tr("Downloading runtime library {pkg}…"), {{"pkg", pkg}}));
            if (downloadAndExtractDeb(relPath, newlyInstalledLibs, installedSchemas))
                installedAny = true;
        }

        if (newlyInstalledLibs.empty())
            break;

        // Check transitive dependencies of newly extracted libraries
        std::set<std::string> nextMissing;
        for (const auto& lib : newlyInstalledLibs)
            collectMissingFromLdd(lib, depsLibDir(), nextMissing);
        missing = std::move(nextMissing);
    }

    if (installedSchemas) {
        std::string ignored;
        runCmd({"glib-compile-schemas", depsSchemasDir()}, ignored);
    }

    return installedAny || hasInstalledDeps();
}

} // namespace store::appimage
