// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "appimage.h"
#include "catalog.h"
#include "detail.h"
#include "featured.h"
#include "flatpak.h"
#include "home.h"
#include "installer.h"
#include "sysupdate.h"
#include "widgets.h"

#include "ui/file_chooser.h"
#include "ui/window.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace cutefish::ui {
class Label;
class ListView;
class ScrollView;
class Toast;
}

namespace store {

class Sidebar;

class StoreWindow
{
public:
    StoreWindow();
    ~StoreWindow();

    void show();

private:
    class Root;

    void loadCatalog();
    void reloadAppImages();
    const AppEntry* findAppImageEntry(const std::string& id) const;
    void openFileInstaller();
    void launchInstallerForPath(const std::string& path);
    void buildSections();
    void selectPage(const std::string& page);
    void showHome();
    void showInstalled();
    void showUpdates();
    void showCategory(const std::string& key, const std::string& title);
    void showOperations();
    void checkForUpdates();
    void updateApp(const AppEntry& entry);
    void updateAll();
    void uninstallApp(const AppEntry& entry);
    void cancelOperation(const std::string& id);
    bool hasUpdate(const std::string& id) const;
    const flatpak::UpdateInfo* updateInfo(const std::string& id) const;
    const AppEntry* updateEntry(const flatpak::UpdateInfo& info) const;
    void rebuildUpdateEntries();
    ActionState displayState(const std::string& id) const;
    void showDetail(const AppEntry& entry);
    void showCollection(const std::string& name, const std::string& title);
    void showList(const std::string& title, const std::vector<const AppEntry*>& entries,
                  const std::string& emptyText);
    void applySearch(const std::string& text);
    void refreshCurrentPage();
    void updateOperationBadge();
    void scheduleRefresh();
    void pushHistory(const std::string& page, const std::string& detailId = {});
    void navigateTo(size_t index);
    void goBack();
    void goForward();
    void updateNavButtons();

    std::vector<const AppEntry*> entriesForPage() const;
    std::vector<const AppEntry*> searchEntries() const;

    ActionState stateFor(const std::string& id) const;
    StateFn stateProvider() const;
    ActivateFn activateProvider();
    CancelFn cancelProvider();
    UninstallFn uninstallProvider();
    OpenFn openProvider();
    void activate(const AppEntry& entry);
    void install(const AppEntry& entry);
    void toast(std::string message);

    // Owned data/loaders declared BEFORE m_window so m_window (and child views
    // that call m_loader->cancel() in ~AppIconView) are destroyed first.
    Catalog m_catalog;
    std::vector<std::unique_ptr<AppEntry>> m_appImageEntries;
    std::map<std::string, appimage::AppImageUpdate> m_appImageUpdates;
    std::vector<std::unique_ptr<AppEntry>> m_updateEntries;
    std::unique_ptr<IconLoader> m_icons;
    std::unique_ptr<FeaturedLoader> m_featured;
    std::unique_ptr<cutefish::ui::FileChooser> m_fileChooser;
    std::unique_ptr<InstallerWindow> m_installerWindow;

    cutefish::ui::Window m_window;
    Root* m_root;
    Sidebar* m_sidebar;
    cutefish::ui::ScrollView* m_scroll;
    cutefish::ui::ListView* m_list;
    cutefish::ui::Label* m_pageTitle;
    cutefish::ui::Label* m_empty;
    PillButton* m_pageAction = nullptr;
    PillButton* m_pageSecondaryAction = nullptr;
    HomeView* m_home = nullptr;
    DetailView* m_detail = nullptr;
    std::unique_ptr<cutefish::ui::Toast> m_toast;

    std::vector<HomeSection> m_sections;
    std::vector<const AppEntry*> m_listEntries;

    std::map<std::string, ActionState> m_states;
    std::map<std::string, int> m_progress;
    std::map<std::string, std::string> m_operationStatus;
    std::map<std::string, flatpak::CancelFn> m_cancelHandles;
    std::vector<std::string> m_operationOrder;
    std::vector<flatpak::UpdateInfo> m_updates;
    sysupdate::SystemUpdateInfo m_sysUpdate;
    bool m_sysUpdateApplied = false;
    // Catalogue-less updates (runtimes) have an entry of their own, kept
    // alive while a row or page points at it.
    bool m_updatesChecked = false;
    bool m_checkingUpdates = false;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
    std::string m_page = "discover";
    std::string m_search;
    std::string m_emptyText;
    struct NavLocation
    {
        std::string page;
        std::string detailId;
    };
    std::vector<NavLocation> m_history;
    size_t m_historyIndex = 0;
    bool m_navigatingHistory = false;
    bool m_refreshQueued = false;
    bool m_suppressSearch = false;
};

} // namespace store
