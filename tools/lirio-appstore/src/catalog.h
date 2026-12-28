// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include <string>
#include <string_view>
#include <vector>
#include <unordered_map>

namespace store {

// One application of the Flatpak catalogue, as its AppStream data describes it.
struct AppEntry
{
    std::string id;
    std::string name;
    std::string summary;
    std::string developer;
    std::string license;
    std::vector<std::string> categories;
    // The long description, one entry per paragraph.
    std::vector<std::string> description;
    // Precomputed lowercase strings for zero-allocation sorting and instant search.
    std::string nameLower;
    std::string searchText;
    bool installed = false;

    // Whether a category name contains `needle`, case-insensitively.
    bool hasCategory(std::string_view needle) const;
};

struct Catalog
{
    std::vector<AppEntry> apps;
    std::unordered_map<std::string, size_t> m_index;
    // The appstream.xml the entries came from; empty when there was none.
    std::string source;
    bool loaded = false;

    void rebuildIndex();
    static Catalog load();
    const AppEntry* find(const std::string& id) const;
    AppEntry* find(const std::string& id);
};

} // namespace store
