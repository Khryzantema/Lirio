// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/launchpad/launchpad_model.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <tuple>
#include <unistd.h>
#include <utility>

#include "base/desktop_entry.h"
#include "base/i18n.h"
#include "base/locale.h"
#include "base/paths.h"
#include "base/settings.h"
#include "base/strings.h"
#include "shell/common/app_launcher.h"
#include "shell/common/applications.h"
#include "shell/common/file_thread.h"
#include "shell/common/text_match.h"

namespace cutefish::shell {

using cutefish::i18n::tr;

namespace {

constexpr const char *kFavoritesFolderId = "folder:favorites";
constexpr const char *kRecentFolderId = "folder:recent";
constexpr const char *kRavenFolderId = "folder:raven";
constexpr size_t kMaxRecentApps = 18;

struct CategorySpec {
    const char *id;
    const char *title;
    std::vector<const char *> xdgTags;
};

const std::vector<CategorySpec> &categorySpecs()
{
    static const std::vector<CategorySpec> specs = {
        {kRavenFolderId, "Raven", {"X-Raven", "Raven"}},
        {"folder:cat_games", "Games", {"Game"}},
        {"folder:cat_internet", "Internet",
         {"Network", "WebBrowser", "Email", "InstantMessaging", "Chat", "FileTransfer"}},
        {"folder:cat_development", "Development",
         {"Development", "IDE", "Debugger", "RevisionControl", "WebDevelopment"}},
        {"folder:cat_graphics", "Graphics",
         {"Graphics", "2DGraphics", "3DGraphics", "RasterGraphics", "VectorGraphics", "Photography", "Viewer"}},
        {"folder:cat_multimedia", "Multimedia",
         {"AudioVideo", "Audio", "Video", "Player", "Recorder", "Music"}},
        {"folder:cat_office", "Office",
         {"Office", "WordProcessor", "Spreadsheet", "Presentation", "Calendar", "Finance", "Publishing"}},
        {"folder:cat_education", "Education", {"Education", "Languages", "Literature", "Teaching"}},
        {"folder:cat_science", "Science",
         {"Science", "Math", "Astronomy", "Chemistry", "Physics", "Engineering", "Electronics"}},
        {"folder:cat_system", "System",
         {"System", "Monitor", "TerminalEmulator", "PackageManager", "Emulator", "Security", "Filesystem",
          "FileManager", "FileTools"}},
        {"folder:cat_settings", "Settings",
         {"Settings", "HardwareSettings", "DesktopSettings", "Preferences"}},
        {"folder:cat_utilities", "Utilities",
         {"Utility", "Accessories", "Archiving", "Calculator", "Clock", "TextEditor"}},
        {"folder:cat_other", "Other", {}},
    };
    return specs;
}

bool isRavenEntry(const base::DesktopEntry &entry)
{
    for (const std::string &cat : entry.categories) {
        const std::string lower = toLower(cat);
        if (lower == "x-raven" || lower == "raven")
            return true;
    }
    if (entry.id.rfind("raven-app-", 0) == 0 || entry.id.rfind("raven-", 0) == 0)
        return true;
    const std::string execLower = toLower(entry.exec);
    if (execLower.find("raven-lirio") != std::string::npos
        || execLower.find("raven-bromelia") != std::string::npos
        || execLower.find("/binaries/raven ") != std::string::npos) {
        return true;
    }
    return false;
}

} // namespace

static void updateItem(LaunchpadItem *item, const base::DesktopEntry &entry)
{
    item->id = entry.id;
    item->name = entry.name;
    item->genericName = entry.genericName;
    item->comment = entry.comment;
    std::string icon = entry.icon;
    constexpr std::string_view kSymbolic = "-symbolic";
    if (icon.size() > kSymbolic.size() && icon.ends_with(kSymbolic))
        icon.erase(icon.size() - kSymbolic.size());
    item->iconName = std::move(icon);
}

std::string LaunchpadModel::classifyEntry(const base::DesktopEntry &entry)
{
    if (isRavenEntry(entry))
        return kRavenFolderId;

    const std::string idLower = toLower(entry.id);
    // Match KDE Plasma's standard suite categorization:
    //   Utilities: KCalc, KClock, KWrite/Kate, Spectacle
    //   System:    Dolphin (File Manager), Konsole, System Monitor, Partition Manager, Discover, Installer
    //   Settings:  System Settings
    //   Graphics:  Gwenview / Okular
    //   Multimedia: Dragon / Haruna
    //   Office:    Merkuro Calendar / KOrganizer
    if (idLower == "cutefish-text-editor" || idLower == "cutefish-calculator"
        || idLower == "cutefish-clock" || idLower == "cutefish-screenshot"
        || idLower == "cutefish-overview") {
        return "folder:cat_utilities";
    }
    if (idLower == "cutefish-filemanager" || idLower == "cutefish-terminal"
        || idLower == "cutefish-system-monitor" || idLower == "cutefish-disk-utility"
        || idLower == "lirio-appstore" || idLower == "lirio-install") {
        return "folder:cat_system";
    }
    if (idLower == "cutefish-settings")
        return "folder:cat_settings";
    if (idLower == "cutefish-preview")
        return "folder:cat_graphics";
    if (idLower == "cutefish-video-player")
        return "folder:cat_multimedia";
    if (idLower == "cutefish-calendar")
        return "folder:cat_office";

    const auto &specs = categorySpecs();
    for (const CategorySpec &spec : specs) {
        if (spec.xdgTags.empty())
            continue;
        for (const std::string &cat : entry.categories) {
            const std::string lower = toLower(cat);
            for (const char *tag : spec.xdgTags) {
                if (lower == toLower(tag))
                    return spec.id;
            }
        }
    }
    return "folder:cat_other";
}

std::string LaunchpadModel::categoryTitle(const std::string &folderId)
{
    if (folderId == kFavoritesFolderId)
        return tr("Favorites");
    if (folderId == kRecentFolderId)
        return tr("Recent");
    for (const CategorySpec &spec : categorySpecs()) {
        if (folderId == spec.id)
            return tr(spec.title);
    }
    return tr("Other");
}

LaunchpadModel::LaunchpadModel(Applications &applications, ApplicationLauncher &launcher, std::string path)
    : m_applications(applications)
    , m_launcher(launcher)
    , m_path(std::move(path))
    , m_rows(*this, [](const LaunchpadItem &item) { return item.id; },
             [](const LaunchpadItem &a, const LaunchpadItem &b) {
                 return a.name == b.name && a.genericName == b.genericName && a.comment == b.comment
                         && a.iconName == b.iconName && a.newInstalled == b.newInstalled
                         && std::equal(a.children.begin(), a.children.end(), b.children.begin(),
                                       b.children.end(), [](const LaunchpadItem &x, const LaunchpadItem &y) {
                                           return x.id == y.id && x.name == y.name && x.iconName == y.iconName
                                                   && x.newInstalled == y.newInstalled;
                                       });
             })
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.onTimeout = [this] { save(); };

    m_applicationsChanged = m_applications.changed.connect([this] { onApplicationsChanged(); });
    m_load = runOnFileThread([path = m_path] { return load(path); },
                             [this](Stored stored) {
                                 m_firstLoad = !stored.valid;
                                 if (stored.valid) {
                                     m_favorites = std::move(stored.favorites);
                                     m_recent = std::move(stored.recent);
                                     m_categoryUsage = std::move(stored.categoryUsage);
                                     m_newAppIds.insert(stored.newAppIds.begin(), stored.newAppIds.end());
                                     m_knownAppIds.insert(stored.knownAppIds.begin(), stored.knownAppIds.end());
                                 }
                                 m_loaded = true;
                                 onApplicationsChanged();
                             });
}

LaunchpadModel::~LaunchpadModel()
{
    save();
    waitForFileThread();
}

LaunchpadModel::Stored LaunchpadModel::load(const std::string &path)
{
    const base::Settings settings(path);
    Stored stored;
    if (!settings.contains("Launchpad/favorites") && !settings.contains("Launchpad/knownAppIds")
        && !settings.contains("Launchpad/recent") && !settings.contains("Launchpad/categoryUsage"))
        return stored;

    stored.favorites = settings.stringListValue("Launchpad/favorites");
    stored.recent = settings.stringListValue("Launchpad/recent");
    stored.newAppIds = settings.stringListValue("Launchpad/newAppIds");
    stored.knownAppIds = settings.stringListValue("Launchpad/knownAppIds");
    for (const std::string &entry : settings.stringListValue("Launchpad/categoryUsage")) {
        const size_t eq = entry.find('=');
        if (eq == std::string::npos)
            continue;
        const std::string key = entry.substr(0, eq);
        const int val = base::strings::toNumber<int>(entry.substr(eq + 1)).value_or(0);
        if (!key.empty() && val > 0)
            stored.categoryUsage[key] = val;
    }
    stored.valid = true;
    return stored;
}

void LaunchpadModel::save()
{
    // A shutdown before the first scan must not set a baseline.
    if (!m_loaded || m_firstLoad)
        return;
    m_saveTimer.stop();

    std::vector<std::string> usageList;
    usageList.reserve(m_categoryUsage.size());
    for (const auto &[k, v] : m_categoryUsage) {
        if (v > 0)
            usageList.push_back(k + "=" + std::to_string(v));
    }
    std::vector<std::string> newIds(m_newAppIds.begin(), m_newAppIds.end());
    std::vector<std::string> knownIds(m_knownAppIds.begin(), m_knownAppIds.end());

    fileThread().post([path = m_path, favorites = m_favorites, recent = m_recent, usageList = std::move(usageList),
                       newIds = std::move(newIds), knownIds = std::move(knownIds)] {
        base::Settings settings(path);
        settings.remove("Launchpad");
        settings.setValue("Launchpad/favorites", favorites);
        settings.setValue("Launchpad/recent", recent);
        settings.setValue("Launchpad/categoryUsage", usageList);
        settings.setValue("Launchpad/newAppIds", newIds);
        settings.setValue("Launchpad/knownAppIds", knownIds);
        settings.sync();
    });
}

void LaunchpadModel::delaySave()
{
    m_saveTimer.start(kSaveDelay);
}

void LaunchpadModel::setColumns(int columns)
{
    const int clamped = std::max(1, columns);
    if (clamped == m_columns)
        return;
    m_columns = clamped;
    if (m_loaded && !m_applications.isLoading()) {
        rebuildItems();
        updateRows();
    }
}

void LaunchpadModel::retranslate()
{
    if (!m_loaded || m_applications.isLoading())
        return;
    rebuildItems();
    updateRows();
}

bool LaunchpadModel::isFavorite(const std::string &id) const
{
    return std::find(m_favorites.begin(), m_favorites.end(), id) != m_favorites.end();
}

void LaunchpadModel::addFavorite(const std::string &id)
{
    if (id.empty() || LaunchpadItem::isFolderId(id) || isFavorite(id))
        return;
    m_favorites.push_back(id);
    rebuildItems();
    changed();
}

void LaunchpadModel::removeFavorite(const std::string &id)
{
    const auto it = std::find(m_favorites.begin(), m_favorites.end(), id);
    if (it == m_favorites.end())
        return;
    m_favorites.erase(it);
    rebuildItems();
    changed();
}

void LaunchpadModel::beginReorder() {}

void LaunchpadModel::endReorder(bool) {}

void LaunchpadModel::search(const std::string &key)
{
    const std::string trimmed(base::strings::trimmed(key));
    if (trimmed == m_searchKey)
        return;
    m_searchKey = trimmed;
    updateRows();
}

void LaunchpadModel::updateRows()
{
    if (m_searchKey.empty()) {
        m_rows.sync(m_items);
        return;
    }

    const std::string needleLower = toLower(m_searchKey);
    std::vector<LaunchpadItem> prefixMatches;
    std::vector<LaunchpadItem> otherMatches;

    for (const LaunchpadItem &item : m_allApps) {
        const std::string nameLower = toLower(item.name);
        if (nameLower.rfind(needleLower, 0) == 0) {
            prefixMatches.push_back(item);
            continue;
        }
        bool matched = containsIgnoringCase(item.name, m_searchKey)
                || containsIgnoringCase(item.genericName, m_searchKey)
                || containsIgnoringCase(item.comment, m_searchKey)
                || containsIgnoringCase(item.id, m_searchKey);
        if (!matched) {
            if (const DesktopEntryPtr entry = m_applications.byId(item.id)) {
                for (const std::string &kw : entry->keywords) {
                    if (containsIgnoringCase(kw, m_searchKey)) {
                        matched = true;
                        break;
                    }
                }
            }
        }
        if (matched)
            otherMatches.push_back(item);
    }

    std::vector<LaunchpadItem> results;
    results.reserve(prefixMatches.size() + otherMatches.size());
    results.insert(results.end(), std::make_move_iterator(prefixMatches.begin()),
                   std::make_move_iterator(prefixMatches.end()));
    results.insert(results.end(), std::make_move_iterator(otherMatches.begin()),
                   std::make_move_iterator(otherMatches.end()));
    m_rows.sync(results);
}

int LaunchpadModel::findById(const std::string &id) const
{
    std::string canonicalId = id;
    if (const DesktopEntryPtr entry = m_applications.byPath(id))
        canonicalId = entry->id;
    for (size_t i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id == canonicalId)
            return int(i);
    }
    return -1;
}

void LaunchpadModel::clearNewInstalled(const std::vector<std::string> &ids)
{
    bool didChange = false;
    for (const std::string &id : ids) {
        std::string canonicalId = id;
        if (const DesktopEntryPtr entry = m_applications.byPath(id))
            canonicalId = entry->id;
        if (LaunchpadItem::isFolderId(canonicalId))
            continue;
        if (m_newAppIds.erase(canonicalId) > 0) {
            didChange = true;
        } else if (!findItem(canonicalId)) {
            m_openedUnknownIds.insert(id);
        }
    }
    if (didChange) {
        rebuildItems();
        changed();
    }
}

void LaunchpadModel::move(int, int) {}

const LaunchpadItem *LaunchpadModel::item(const std::string &id) const
{
    for (const LaunchpadItem &item : m_items) {
        if (item.id == id)
            return &item;
        for (const LaunchpadItem &child : item.children) {
            if (child.id == id)
                return &child;
        }
    }
    for (const LaunchpadItem &app : m_allApps) {
        if (app.id == id)
            return &app;
    }
    return nullptr;
}

LaunchpadItem *LaunchpadModel::findItem(const std::string &id)
{
    return const_cast<LaunchpadItem *>(std::as_const(*this).item(id));
}

std::string LaunchpadModel::folderOf(const std::string &id) const
{
    for (const LaunchpadItem &item : m_items) {
        if (item.id == kFavoritesFolderId || item.id == kRecentFolderId)
            continue;
        for (const LaunchpadItem &child : item.children) {
            if (child.id == id)
                return item.id;
        }
    }
    return {};
}

void LaunchpadModel::changed()
{
    updateRows();
    delaySave();
}

std::string LaunchpadModel::createFolder(const std::string &, const std::string &) { return {}; }
std::string LaunchpadModel::merge(const std::string &, const std::string &, const std::string &) { return {}; }
void LaunchpadModel::removeFromFolder(const std::string &) {}
void LaunchpadModel::moveInFolder(const std::string &, int, int) {}
void LaunchpadModel::renameFolder(const std::string &, const std::string &) {}
void LaunchpadModel::ungroupFolder(const std::string &) {}

void LaunchpadModel::sendToDesktop(const std::string &key)
{
    DesktopEntryPtr entry = m_applications.byId(key);
    if (!entry)
        entry = m_applications.byPath(key);
    if (!entry)
        return;
    // A link, not a copy: the file manager runs only launchers that resolve
    // into a menu directory.
    fileThread().post([source = entry->path] {
        const std::string desktop = base::paths::userDirectory(base::paths::UserDirectory::Desktop);
        const std::string target = desktop + '/' + std::filesystem::path(source).filename().string();
        (void)symlink(source.c_str(), target.c_str());
    });
}

bool LaunchpadModel::launchRow(int row)
{
    if (row < 0 || row >= count())
        return false;
    return launch(rows()[size_t(row)].id);
}

bool LaunchpadModel::launch(const std::string &idOrPath)
{
    DesktopEntryPtr entry = m_applications.byId(idOrPath);
    if (!entry)
        entry = m_applications.byPath(idOrPath);
    if (!entry)
        return false;

    const std::string appId = entry->id;
    m_newAppIds.erase(appId);

    // Update Recent (most recent first, capped at kMaxRecentApps).
    m_recent.erase(std::remove(m_recent.begin(), m_recent.end(), appId), m_recent.end());
    m_recent.insert(m_recent.begin(), appId);
    if (m_recent.size() > kMaxRecentApps)
        m_recent.resize(kMaxRecentApps);

    // Increment learned category usage.
    const std::string catId = classifyEntry(*entry);
    m_categoryUsage[catId] += 1;

    rebuildItems();
    changed();

    if (entry->bundle && entry->exec.empty()) {
        ApplicationLauncher::openInFileManager(entry->path);
        applicationLaunched();
        return true;
    }
    const std::vector<std::string> command = entry->command();
    if (command.empty())
        return false;
    m_launcher.launchCommand(command, entry->workingDirectory, entry->id);
    applicationLaunched();
    return true;
}

std::vector<base::DesktopAction> LaunchpadModel::actions(const std::string &id) const
{
    DesktopEntryPtr entry = m_applications.byId(id);
    if (!entry)
        entry = m_applications.byPath(id);
    if (!entry)
        return {};
    return entry->actions;
}

bool LaunchpadModel::launchAction(const std::string &id, const std::string &actionId)
{
    DesktopEntryPtr entry = m_applications.byId(id);
    if (!entry)
        entry = m_applications.byPath(id);
    if (!entry)
        return false;

    const auto it = std::find_if(entry->actions.begin(), entry->actions.end(),
                                 [&actionId](const base::DesktopAction &a) { return a.id == actionId; });
    if (it == entry->actions.end() || it->exec.empty())
        return false;

    const std::vector<std::string> command = base::DesktopEntry::parseExec(it->exec);
    if (command.empty())
        return false;

    const std::string appId = entry->id;
    m_newAppIds.erase(appId);
    m_recent.erase(std::remove(m_recent.begin(), m_recent.end(), appId), m_recent.end());
    m_recent.insert(m_recent.begin(), appId);
    if (m_recent.size() > kMaxRecentApps)
        m_recent.resize(kMaxRecentApps);
    m_categoryUsage[classifyEntry(*entry)] += 1;
    rebuildItems();
    changed();

    m_launcher.launchCommand(command, entry->workingDirectory, entry->id);
    applicationLaunched();
    return true;
}

void LaunchpadModel::onApplicationsChanged()
{
    if (!reconcile())
        return;
    updateRows();
    delaySave();
}

bool LaunchpadModel::reconcile()
{
    if (!m_loaded || m_applications.isLoading())
        return false;

    const std::vector<DesktopEntryPtr> &available = m_applications.applications();
    std::set<std::string> currentIds;
    for (const DesktopEntryPtr &entry : available) {
        if (entry->terminal)
            continue;
        currentIds.insert(entry->id);
        if (!m_firstLoad && !m_knownAppIds.count(entry->id)) {
            if (!m_openedUnknownIds.erase(entry->id))
                m_newAppIds.insert(entry->id);
        }
        m_knownAppIds.insert(entry->id);
    }

    // Prune newAppIds that are no longer installed.
    for (auto it = m_newAppIds.begin(); it != m_newAppIds.end();) {
        if (!currentIds.count(*it))
            it = m_newAppIds.erase(it);
        else
            ++it;
    }

    if (m_firstLoad)
        m_firstLoad = false;

    rebuildItems();
    return true;
}

void LaunchpadModel::rebuildItems()
{
    const std::vector<DesktopEntryPtr> &available = m_applications.applications();
    const base::Locale &locale = base::Locale::system();

    std::map<std::string, LaunchpadItem> appById;
    std::map<std::string, std::vector<LaunchpadItem>> byCategory;

    m_allApps.clear();
    for (const DesktopEntryPtr &entry : available) {
        if (entry->terminal || appById.count(entry->id))
            continue;
        LaunchpadItem item;
        updateItem(&item, *entry);
        item.newInstalled = m_newAppIds.count(entry->id) > 0;
        appById.emplace(entry->id, item);
        m_allApps.push_back(item);
        byCategory[classifyEntry(*entry)].push_back(std::move(item));
    }

    const auto sortByName = [&locale](std::vector<LaunchpadItem> &list) {
        std::sort(list.begin(), list.end(), [&locale](const LaunchpadItem &a, const LaunchpadItem &b) {
            return locale.compare(a.name, b.name) < 0;
        });
    };
    sortByName(m_allApps);
    for (auto &[catId, apps] : byCategory)
        sortByName(apps);

    // Build Favorites folder (always present).
    LaunchpadItem favFolder;
    favFolder.id = kFavoritesFolderId;
    favFolder.name = categoryTitle(kFavoritesFolderId);
    for (const std::string &id : m_favorites) {
        if (const auto it = appById.find(id); it != appById.end())
            favFolder.children.push_back(it->second);
    }

    // Build Recent folder (always present).
    LaunchpadItem recentFolder;
    recentFolder.id = kRecentFolderId;
    recentFolder.name = categoryTitle(kRecentFolderId);
    for (const std::string &id : m_recent) {
        if (const auto it = appById.find(id); it != appById.end())
            recentFolder.children.push_back(it->second);
    }

    // Build non-empty category folders, ordered by learned usage descending
    // (ties keep natural priority order, with Raven first).
    std::vector<std::pair<size_t, LaunchpadItem>> categories;
    const auto &specs = categorySpecs();
    for (size_t i = 0; i < specs.size(); ++i) {
        const auto it = byCategory.find(specs[i].id);
        if (it == byCategory.end() || it->second.empty())
            continue;
        LaunchpadItem folder;
        folder.id = specs[i].id;
        folder.name = categoryTitle(folder.id);
        folder.children = std::move(it->second);
        folder.newInstalled = std::any_of(folder.children.begin(), folder.children.end(),
                                          [](const LaunchpadItem &child) { return child.newInstalled; });
        categories.emplace_back(i, std::move(folder));
    }

    std::stable_sort(categories.begin(), categories.end(),
                     [this](const std::pair<size_t, LaunchpadItem> &a, const std::pair<size_t, LaunchpadItem> &b) {
                         const auto ua = m_categoryUsage.find(a.second.id);
                         const auto ub = m_categoryUsage.find(b.second.id);
                         const int countA = ua != m_categoryUsage.end() ? ua->second : 0;
                         const int countB = ub != m_categoryUsage.end() ? ub->second : 0;
                         if (countA != countB)
                             return countA > countB;
                         return a.first < b.first;
                     });

    // Assemble ordered sequence: [Favorites (if non-empty), Recent (if non-empty), ...categories]
    std::vector<LaunchpadItem> ordered;
    ordered.reserve(2 + categories.size());
    if (!favFolder.children.empty())
        ordered.push_back(std::move(favFolder));
    if (!recentFolder.children.empty())
        ordered.push_back(std::move(recentFolder));
    for (auto &[idx, folder] : categories)
        ordered.push_back(std::move(folder));

    // Keep strict left-to-right ordering: Favorites, Recent, then categories by usage.
    m_items = std::move(ordered);
}

LaunchpadPageModel::LaunchpadPageModel(LaunchpadModel &source)
    : m_source(source)
    , m_rows(*this, [](const std::string &id) { return id; })
{
    const auto resync = [this](int, int) { sync(); };
    m_subscriptions.push_back(m_source.rowsInserted.connect(resync));
    m_subscriptions.push_back(m_source.rowsRemoved.connect(resync));
    m_subscriptions.push_back(m_source.rowMoved.connect(resync));
    m_subscriptions.push_back(m_source.modelReset.connect([this] { this->sync(); }));
    m_subscriptions.push_back(m_source.dataChanged.connect([this](int first, int last) {
        for (int row = 0; row < count(); ++row) {
            const int source = sourceRow(row);
            if (source >= first && source <= last)
                dataChanged(row, row);
        }
    }));
    sync();
}

void LaunchpadPageModel::setStartIndex(int startIndex)
{
    if (startIndex == m_startIndex)
        return;
    m_startIndex = startIndex;
    sync();
}

void LaunchpadPageModel::setLimitCount(int limitCount)
{
    if (limitCount == m_limitCount)
        return;
    m_limitCount = limitCount;
    sync();
}

int LaunchpadPageModel::sourceRow(int row) const
{
    if (row < 0 || row >= count())
        return -1;
    const std::string &id = m_rows.rows()[size_t(row)];
    const auto &rows = m_source.rows();
    const int end = std::min(int(rows.size()), m_startIndex + m_limitCount);
    for (int source = std::max(0, m_startIndex); source < end; ++source) {
        if (rows[size_t(source)].id == id)
            return source;
    }
    return -1;
}

const LaunchpadItem *LaunchpadPageModel::item(int row) const
{
    const int source = sourceRow(row);
    return source < 0 ? nullptr : &m_source.rows()[size_t(source)];
}

void LaunchpadPageModel::sync()
{
    std::vector<std::string> ids;
    const auto &rows = m_source.rows();
    const int end = std::min(int(rows.size()), m_startIndex + m_limitCount);
    for (int source = std::max(0, m_startIndex); source < end; ++source)
        ids.push_back(rows[size_t(source)].id);
    m_rows.sync(ids);
}

} // namespace cutefish::shell
