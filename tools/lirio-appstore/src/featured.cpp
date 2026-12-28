// SPDX-License-Identifier: BSD-3-Clause

#include "featured.h"

#include "base/event_loop.h"
#include "base/json.h"
#include "base/paths.h"
#include "base/process.h"

#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <ctime>
#include <optional>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>

namespace fs = std::filesystem;

namespace store {
namespace {

std::string cacheHome()
{
    if (const char* value = std::getenv("XDG_CACHE_HOME"); value && *value)
        return value;
    return cutefish::base::paths::cacheHome();
}

constexpr std::time_t kFreshness = 6 * 60 * 60;

std::string readFile(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// The app ids of a flathub.org collection response, in its order.
std::vector<std::string> parseCollection(const std::string& text)
{
    std::vector<std::string> ids;
    const std::optional<cutefish::base::json::Value> root =
        cutefish::base::json::Value::parse(text);
    if (!root)
        return ids;
    for (const cutefish::base::json::Value& hit : (*root)["hits"].toArray()) {
        const std::string id = hit["app_id"].toString();
        if (!id.empty())
            ids.push_back(id);
    }
    return ids;
}

bool writeLines(const std::string& path, const std::vector<std::string>& lines)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file)
        return false;
    for (const std::string& line : lines)
        file << line << '\n';
    return bool(file);
}

} // namespace

FeaturedLoader::FeaturedLoader(cutefish::base::EventLoop& loop)
    : m_loop(loop)
{
    m_directory = cacheHome() + "/lirio-appstore/collections";
    std::error_code error;
    fs::create_directories(m_directory, error);
}

std::string FeaturedLoader::pathFor(const std::string& name) const
{
    return m_directory + "/" + name + ".txt";
}

bool FeaturedLoader::readCache(Source& source)
{
    const std::string path = pathFor(source.name);
    struct stat info {};
    if (stat(path.c_str(), &info) != 0)
        return false;

    std::ifstream file(path, std::ios::binary);
    if (!file)
        return false;
    std::string line;
    source.target->clear();
    while (std::getline(file, line)) {
        if (!line.empty())
            source.target->push_back(line);
    }

    source.fresh = std::time(nullptr) - info.st_mtime < kFreshness;
    return true;
}

void FeaturedLoader::load(std::function<void()> changed)
{
    m_changed = std::move(changed);

    Source popular{"popular", "https://flathub.org/api/v2/collection/popular",
                   &m_collections.popular};
    Source trending{"trending", "https://flathub.org/api/v2/collection/trending",
                    &m_collections.trending};

    for (Source* source : {&popular, &trending}) {
        if (readCache(*source))
            m_collections.loaded = true;
    }

    m_pending = 0;
    for (Source* source : {&popular, &trending}) {
        if (source->fresh)
            continue;
        ++m_pending;
        fetch(*source);
    }

}

FeaturedLoader::~FeaturedLoader() = default;

void FeaturedLoader::fetch(Source& source)
{
    const std::string cache = pathFor(source.name);
    const std::string temporary = cache + ".json";

    auto process = std::make_unique<cutefish::base::Process>(&m_loop);
    cutefish::base::Process* raw = process.get();
    process->onFinished = [this, raw, target = source.target, cache, temporary](int code, bool) {
        auto it = std::find_if(m_jobs.begin(), m_jobs.end(),
                               [raw](const std::unique_ptr<cutefish::base::Process>& job) {
                                   return job.get() == raw;
                               });
        if (it != m_jobs.end()) {
            auto job = std::move(*it);
            m_jobs.erase(it);
            m_loop.post([job = std::shared_ptr<cutefish::base::Process>(std::move(job))] {});
        }

        if (code == 0) {
            const std::vector<std::string> ids = parseCollection(readFile(temporary));
            if (!ids.empty()) {
                *target = ids;
                if (!writeLines(cache, ids))
                    std::fprintf(stderr, "lirio-appstore: cannot write %s\n", cache.c_str());
            }
        } else {
            std::fprintf(stderr, "lirio-appstore: flathub collection request failed (%d)\n", code);
        }
        std::error_code error;
        fs::remove(temporary, error);

        if (--m_pending == 0) {
            m_collections.loaded = !m_collections.popular.empty()
                                   || !m_collections.trending.empty();
            if (m_changed)
                m_changed();
        }
    };
    process->setStandardErrorForwarded(true);
    process->start("curl", {"-fsSL", "--connect-timeout", "4", "--max-time", "12",
                            "-o", temporary, source.url});

    if (!process->isRunning()) {
        std::fprintf(stderr, "lirio-appstore: cannot start curl for %s\n", source.name.c_str());
        if (--m_pending == 0 && m_changed)
            m_changed();
        return;
    }

    m_jobs.push_back(std::move(process));
}

} // namespace store
