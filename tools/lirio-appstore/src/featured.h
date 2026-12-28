// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace cutefish::base {
class EventLoop;
class Process;
}

namespace store {

// Flathub's curated collections, in the order flathub.org shows them.
struct FeaturedCollections
{
    std::vector<std::string> popular;
    std::vector<std::string> trending;
    bool loaded = false;
};

// Reads the collections from a cache at once, then refreshes them from
// flathub.org in the background. `changed` runs on the loop whenever the
// collections gain or replace something.
class FeaturedLoader
{
public:
    explicit FeaturedLoader(cutefish::base::EventLoop& loop);
    ~FeaturedLoader();

    void load(std::function<void()> changed);
    const FeaturedCollections& collections() const { return m_collections; }

private:
    struct Source
    {
        std::string name;
        std::string url;
        std::vector<std::string>* target;
        bool fresh = false;
    };

    std::string pathFor(const std::string& name) const;
    bool readCache(Source& source);
    void fetch(Source& source);

    cutefish::base::EventLoop& m_loop;
    std::string m_directory;
    FeaturedCollections m_collections;
    std::function<void()> m_changed;
    std::vector<std::unique_ptr<cutefish::base::Process>> m_jobs;
    int m_pending = 0;
};

} // namespace store
