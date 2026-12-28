// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_LAUNCHPAD_LAUNCHPAD_MODEL_H_
#define CUTEFISH_SHELL_LAUNCHPAD_LAUNCHPAD_MODEL_H_

#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "base/signal.h"
#include "base/thread_pool.h"
#include "base/timer.h"
#include "shell/common/list_model.h"
#include "shell/common/synced_list.h"

namespace cutefish::base {
struct DesktopAction;
struct DesktopEntry;
} // namespace cutefish::base

namespace cutefish::shell {

class Applications;
class ApplicationLauncher;

struct LaunchpadItem {
    // A desktop id, or for a folder kFolderPrefix and its number.
    std::string id;
    std::string name;
    std::string genericName;
    std::string comment;
    std::string iconName;
    bool newInstalled = false;
    // Never empty for a folder; empty for an application.
    std::vector<LaunchpadItem> children;

    static constexpr const char *kFolderPrefix = "folder:";
    static bool isFolderId(const std::string &id) { return id.rfind(kFolderPrefix, 0) == 0; }
    bool isFolder() const { return isFolderId(id); }

    bool operator==(const LaunchpadItem &) const = default;
};

// Stored in the [Launchpad] group of shell.conf: order, newAppIds,
// Folder<n>/name and Folder<n>/apps.
class LaunchpadModel : public ListModelSignals
{
public:
    static constexpr std::chrono::milliseconds kSaveDelay{1000};

    // Both must outlive the model.
    LaunchpadModel(Applications &applications, ApplicationLauncher &launcher, std::string path);
    ~LaunchpadModel();

    LaunchpadModel(const LaunchpadModel &) = delete;
    LaunchpadModel &operator=(const LaunchpadModel &) = delete;

    const std::vector<LaunchpadItem> &rows() const { return m_rows.rows(); }
    int count() const { return int(m_rows.rows().size()); }
    const std::vector<LaunchpadItem> &allItems() const { return m_items; }

    // Always returns true for auto-generated PlasmaPad category folders.
    static bool isCategoryFolderId(const std::string &id) { return LaunchpadItem::isFolderId(id); }

    void setColumns(int columns);
    int columns() const { return m_columns; }
    void retranslate();

    bool isFavorite(const std::string &id) const;
    void addFavorite(const std::string &id);
    void removeFavorite(const std::string &id);

    void search(const std::string &key);
    // -1 for none, also for an application in a folder.
    int findById(const std::string &id) const;
    // Null when absent.
    const LaunchpadItem *item(const std::string &id) const;
    // Empty at the top level.
    std::string folderOf(const std::string &id) const;
    void clearNewInstalled(const std::vector<std::string> &ids);
    // Not while searching.
    void move(int from, int to);
    // A drag that ends without a drop puts the order back as it was.
    void beginReorder();
    void endReorder(bool keep);

    std::string createFolder(const std::string &id, const std::string &name);
    // Empty when nothing changed.
    std::string merge(const std::string &id, const std::string &target, const std::string &name);
    void removeFromFolder(const std::string &id);
    void moveInFolder(const std::string &folder, int from, int to);
    void renameFolder(const std::string &folder, const std::string &name);
    void ungroupFolder(const std::string &folder);

    void sendToDesktop(const std::string &key);

    bool launch(const std::string &idOrPath);
    bool launchRow(int row);
    std::vector<base::DesktopAction> actions(const std::string &id) const;
    bool launchAction(const std::string &id, const std::string &actionId);

    void save();

    base::Signal<> applicationLaunched;

private:
    struct Stored {
        bool valid = false;
        std::vector<std::string> favorites;
        std::vector<std::string> recent;
        std::map<std::string, int> categoryUsage;
        std::vector<std::string> newAppIds;
        std::vector<std::string> knownAppIds;
    };

    static Stored load(const std::string &path);
    static std::string classifyEntry(const base::DesktopEntry &entry);
    static std::string categoryTitle(const std::string &folderId);
    void onApplicationsChanged();
    // False while either is still loading.
    bool reconcile();
    void rebuildItems();
    LaunchpadItem *findItem(const std::string &id);
    void changed();
    void updateRows();
    void delaySave();

    Applications &m_applications;
    ApplicationLauncher &m_launcher;
    std::string m_path;
    int m_columns = 5;
    std::vector<LaunchpadItem> m_items;
    std::vector<LaunchpadItem> m_allApps;
    std::vector<std::string> m_favorites;
    std::vector<std::string> m_recent;
    std::map<std::string, int> m_categoryUsage;
    std::set<std::string> m_newAppIds;
    std::set<std::string> m_knownAppIds;
    SyncedList<LaunchpadItem> m_rows;
    std::string m_searchKey;
    std::set<std::string> m_openedUnknownIds;
    bool m_loaded = false;
    bool m_firstLoad = false;
    base::Timer m_saveTimer;
    bool m_savePending = false;
    base::Job m_load;
    base::Subscription m_applicationsChanged;
};

class LaunchpadPageModel : public ListModelSignals
{
public:
    explicit LaunchpadPageModel(LaunchpadModel &source);

    int startIndex() const { return m_startIndex; }
    void setStartIndex(int startIndex);
    int limitCount() const { return m_limitCount; }
    void setLimitCount(int limitCount);

    int count() const { return int(m_rows.rows().size()); }
    int sourceRow(int row) const;
    const LaunchpadItem *item(int row) const;

private:
    void sync();

    LaunchpadModel &m_source;
    SyncedList<std::string> m_rows;
    int m_startIndex = 0;
    int m_limitCount = 0;
    std::vector<base::Subscription> m_subscriptions;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_LAUNCHPAD_LAUNCHPAD_MODEL_H_
