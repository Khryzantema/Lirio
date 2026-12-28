// SPDX-License-Identifier: BSD-3-Clause

#include "storewindow.h"

#include "home.h"
#include "sidebar.h"
#include "theme.h"

#include "base/event_loop.h"
#include "base/i18n.h"
#include "ui/application.h"
#include "ui/header_backdrop.h"
#include "ui/label.h"
#include "ui/list_view.h"
#include "ui/painter.h"
#include "ui/scroll_view.h"
#include "ui/sidebar_divider.h"
#include "ui/theme.h"
#include "ui/toast.h"
#include "ui/window_header.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <pwd.h>
#include <unistd.h>

using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace store {
namespace {

std::string lower(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    return result;
}

std::string userName()
{
    if (const char* user = std::getenv("USER"); user && *user)
        return user;
    if (const passwd* info = getpwuid(getuid()); info && info->pw_name)
        return info->pw_name;
    return "user";
}

struct CategoryDef
{
    const char* key;
    const char* title;
    std::vector<const char*> matches;
};

const std::vector<CategoryDef>& categories()
{
    static const std::vector<CategoryDef> list{
        {"office", "Office", {"Office", "Productivity"}},
        {"internet", "Internet", {"Network"}},
        {"media", "Multimedia", {"AudioVideo", "Audio", "Video"}},
        {"games", "Games", {"Game"}},
        {"graphics", "Graphics", {"Graphics", "Photography"}},
        {"development", "Development", {"Development"}},
        {"education", "Education", {"Education"}},
        {"science", "Science", {"Science"}},
        {"system", "System", {"System"}},
        {"utilities", "Utilities", {"Utility"}},
    };
    return list;
}

bool matches(const AppEntry& entry, const std::string& key)
{
    for (const CategoryDef& category : categories()) {
        if (key != category.key)
            continue;
        for (const char* needle : category.matches) {
            if (entry.hasCategory(needle))
                return true;
        }
    }
    return false;
}

const char* categoryTitle(const std::string& key)
{
    for (const CategoryDef& category : categories()) {
        if (key == category.key)
            return tr(category.title);
    }
    return tr("Applications");
}

} // namespace

namespace {

// Header content anchored from the sidebar's right edge: clean page title
// and right-aligned action buttons.
class StoreHeaderBar : public View
{
public:
    StoreHeaderBar()
    {
        title = addChild<Label>(tr("Discover"));
        title->setName("window:title");
        title->setFontSize(13.5);
        title->setWeight(600);
        title->setVerticallyCentered(true);
        title->setColor(colors::headerTitle());
        title->setElide(Label::Elide::Right);

        secondaryAction = addChild<PillButton>();
        secondaryAction->setFontSize(12);
        secondaryAction->setButtonWidth(116);
        secondaryAction->setVisible(false);

        action = addChild<PillButton>();
        action->setFontSize(12);
        action->setButtonWidth(116);
        action->setVisible(false);
    }

    bool acceptsPointer() const override { return false; }

    void setSidebarWidth(double width)
    {
        if (m_sidebarWidth == width)
            return;
        m_sidebarWidth = width;
        requestLayout();
    }

    Label* title = nullptr;
    PillButton* action = nullptr;
    PillButton* secondaryAction = nullptr;

protected:
    void layout() override
    {
        const RectF rect = localRect();
        const double rightMargin = 16.0;
        double rightEdge = rect.width - rightMargin;
        const double btnH = 26.0;
        const double btnY = std::round((rect.height - btnH) / 2.0);

        if (action->isVisible()) {
            const SizeF sz = action->sizeHint();
            rightEdge -= sz.width;
            action->setGeometry({rightEdge, btnY, sz.width, btnH});
            rightEdge -= 8.0;
        }
        if (secondaryAction->isVisible()) {
            const SizeF sz = secondaryAction->sizeHint();
            rightEdge -= sz.width;
            secondaryAction->setGeometry({rightEdge, btnY, sz.width, btnH});
            rightEdge -= 8.0;
        }

        const double titleX = std::round(m_sidebarWidth + metrics::pageMargin);
        const double titleW = std::max(40.0, rightEdge - titleX - 8.0);
        title->setGeometry({titleX, 0, titleW, rect.height});
    }

private:
    double m_sidebarWidth = metrics::sidebarDefaultWidth;
};

// Full-bleed right content area with floating HeaderBackdrop (matching
// Cutefish Settings and File Explorer).
class ContentPane : public View
{
public:
    ContentPane()
    {
        setClipsChildren(true);

        scroll = addChild<ScrollView>();
        scroll->setScrollDirections(false, true);

        list = addChild<ListView>();
        list->setRowHeight(76);
        list->setSpacing(8);
        list->setMargins({metrics::pageMargin, metrics::m,
                          metrics::pageMargin, metrics::pageMargin});

        empty = addChild<Label>();
        empty->setFontSize(13);
        empty->setColor(colors::secondary());
        empty->setTextAlignment(Label::TextAlignment::Center);
        empty->setWrap(true);

        backdrop = addChild<HeaderBackdrop>(scroll, HeaderBackdrop::Edge::Top);
    }

    bool acceptsPointer() const override { return false; }

    void paint(Painter& painter) override
    {
        const RectF rect = localRect();
        painter.fillRect(rect, colors::panel().resolve());
        if (list && list->isVisible()) {
            painter.drawHorizontalLine(0, metrics::headerHeight - 1, rect.width,
                                       colors::separator().resolve());
        }
    }

    void layout() override
    {
        const RectF rect = localRect();
        scroll->setGeometry(rect);
        list->setGeometry({0, metrics::headerHeight, rect.width,
                           std::max(0.0, rect.height - metrics::headerHeight)});
        empty->setGeometry({60, rect.height / 2 - 30, std::max(0.0, rect.width - 120), 60});
        backdrop->setGeometry({0, 0, rect.width, metrics::headerHeight});
    }

    ScrollView* scroll = nullptr;
    ListView* list = nullptr;
    Label* empty = nullptr;
    HeaderBackdrop* backdrop = nullptr;
};

} // namespace

class StoreWindow::Root : public View
{
public:
    Root()
    {
        setClickFocusOnly(true);
    }

    std::function<bool(const KeyEvent&)> onUnhandledKey;

    bool acceptsPointer() const override { return false; }
    bool acceptsFocus() const override { return true; }

    void setChildren(Sidebar* sidebar, ContentPane* panel, WindowHeader* header,
                     StoreHeaderBar* headerBar, SidebarDivider* divider)
    {
        m_sidebar = sidebar;
        m_panel = panel;
        m_header = header;
        m_headerBar = headerBar;
        m_divider = divider;
        m_divider->setSidebarWidth(m_sidebarWidth);
        m_divider->onResized = [this](double w) {
            m_sidebarWidth = std::round(w);
            if (m_headerBar)
                m_headerBar->setSidebarWidth(m_sidebarWidth);
            requestLayout();
        };
        m_divider->onFinished = [this](double w) {
            m_sidebarWidth = std::round(w);
            if (m_headerBar)
                m_headerBar->setSidebarWidth(m_sidebarWidth);
            requestLayout();
        };
        requestLayout();
    }

    void paint(Painter& painter) override
    {
        painter.fillRect(localRect(), colors::window().resolve());
    }

    void layout() override
    {
        const RectF rect = localRect();
        const double sw = std::clamp(m_sidebarWidth, metrics::sidebarMinWidth,
                                     std::min(metrics::sidebarMaxWidth, rect.width * 0.4));
        if (m_sidebar)
            m_sidebar->setGeometry({0, 0, sw, rect.height});
        if (m_panel)
            m_panel->setGeometry({sw, 0, std::max(0.0, rect.width - sw), rect.height});
        if (m_header)
            m_header->setGeometry({0, 0, rect.width, metrics::headerHeight});
        if (m_headerBar)
            m_headerBar->setSidebarWidth(sw);
        if (m_divider) {
            m_divider->setSidebarWidth(sw);
            m_divider->setGeometry(
                {sw - SidebarDivider::kWidth / 2.0, 0, SidebarDivider::kWidth, rect.height});
        }
    }

protected:
    bool keyPress(const KeyEvent& event) override
    {
        if (onUnhandledKey)
            return onUnhandledKey(event);
        return false;
    }

private:
    double m_sidebarWidth = metrics::sidebarDefaultWidth;
    Sidebar* m_sidebar = nullptr;
    ContentPane* m_panel = nullptr;
    WindowHeader* m_header = nullptr;
    StoreHeaderBar* m_headerBar = nullptr;
    SidebarDivider* m_divider = nullptr;
};

StoreWindow::StoreWindow()
    : m_icons(std::make_unique<IconLoader>(Application::instance()->loop()))
    , m_featured(std::make_unique<FeaturedLoader>(Application::instance()->loop()))
{
    m_window.resize({1120, 720});
    m_window.setMinimumSize({920, 620});
    m_window.setTitle(tr("App Store"));
    m_window.setBackgroundColor(colors::window());
    m_window.onCloseRequested = [] { Application::instance()->quit(); };

    auto root = std::make_unique<Root>();
    Root* rootPtr = root.get();
    m_sidebar = root->addChild<Sidebar>();
    auto* panel = root->addChild<ContentPane>();
    auto* header = root->addChild<WindowHeader>(metrics::headerHeight);
    header->setContentUnderButtons(true);
    auto* headerBar = header->setContent<StoreHeaderBar>();
    auto* divider = root->addChild<SidebarDivider>(
        metrics::sidebarMinWidth, metrics::sidebarMaxWidth, metrics::sidebarDefaultWidth);
    root->setChildren(m_sidebar, panel, header, headerBar, divider);

    m_scroll = panel->scroll;
    m_list = panel->list;
    m_empty = panel->empty;
    m_pageTitle = headerBar->title;
    m_pageAction = headerBar->action;
    m_pageSecondaryAction = headerBar->secondaryAction;

    m_root = rootPtr;
    m_window.setContentView(std::move(root));

    // Clicking anywhere outside the search field removes its focus/outline/caret.
    m_window.onPointerPressed = [this](PointF position, MouseButton) {
        if (m_sidebar && m_sidebar->searchHasFocus() && !m_sidebar->isPointInSearch(position))
            m_root->setFocus(FocusReason::Mouse);
    };

    // Typing anywhere in the window without an input focused starts searching immediately.
    m_root->onUnhandledKey = [this](const KeyEvent& event) -> bool {
        if (event.key == 0xff1b) { // Escape
            if (m_sidebar && m_sidebar->searchHasFocus())
                m_root->setFocus(FocusReason::Keyboard);
            if (!m_search.empty()) {
                m_search.clear();
                m_suppressSearch = true;
                m_sidebar->clearSearch();
                m_suppressSearch = false;
                selectPage(m_page);
            } else if (m_detail) {
                goBack();
            }
            return true;
        }
        if ((event.modifiers & AltModifier) != 0) {
            if (event.key == 0xff51) { // Alt+Left
                goBack();
                return true;
            }
            if (event.key == 0xff53) { // Alt+Right
                goForward();
                return true;
            }
        }
        if ((event.modifiers & (ControlModifier | AltModifier | SuperModifier)) != 0)
            return false;
        if (m_sidebar && !m_sidebar->searchHasFocus() && !event.text.empty()) {
            const unsigned char ch = static_cast<unsigned char>(event.text[0]);
            if (ch >= 0x20 && ch != 0x7f) {
                m_sidebar->focusSearchWithText(event.text);
                return true;
            }
        }
        return false;
    };

    m_window.addShortcut(ControlModifier, 'f', [this] {
        if (m_sidebar)
            m_sidebar->focusSearch();
    });
    m_root->setFocus(FocusReason::Other);

    m_toast = std::make_unique<Toast>(&m_window);

    m_featured->load([this, alive = m_alive] {
        if (!*alive)
            return;
        buildSections();
        if (m_page == "discover" && m_search.empty() && !m_detail)
            showHome();
    });

    m_sidebar->setUser(userName());
    m_sidebar->onPageSelected = [this](std::string page) {
        m_search.clear();
        m_suppressSearch = true;
        m_sidebar->clearSearch();
        m_suppressSearch = false;
        Application::instance()->loop().post([this, alive = m_alive, page = std::move(page)] {
            if (!*alive)
                return;
            selectPage(page);
        });
    };
    m_sidebar->onSearchChanged = [this](std::string text) {
        if (m_suppressSearch)
            return;
        m_search = std::move(text);
        applySearch(m_search);
    };

    loadCatalog();
    checkForUpdates();

    m_list->createItem = [] { return std::unique_ptr<View>(new AppRow()); };
    m_list->bindItem = [this](View* item, size_t row) {
        auto* appRow = static_cast<AppRow*>(item);
        if (row >= m_listEntries.size())
            return;
        const AppEntry* entry = m_listEntries[row];
        const bool inCatalog = m_catalog.find(entry->id) != nullptr;
        const bool isAppImg = appimage::isAppImageId(entry->id);
        IconLoader* loader = (inCatalog || isAppImg) ? m_icons.get() : nullptr;
        const ActionState state = displayState(entry->id);
        appRow->setApp(*entry, state, loader, activateProvider());
        appRow->setCancel(cancelProvider());
        appRow->setUninstall(m_page == "installed" && entry->id != sysupdate::kSystemUpdateId
                                 ? uninstallProvider()
                                 : UninstallFn{});
        appRow->setOpen(openProvider());

        // Predictively prefetch icons around the visible viewport in distance order
        // (items immediately below the fold first, then just above).
        if (m_icons && !m_listEntries.empty()) {
            const size_t aheadEnd = std::min(m_listEntries.size(), row + 20);
            for (size_t i = row + 1; i < aheadEnd; ++i) {
                const std::string& id = m_listEntries[i]->id;
                if (m_catalog.find(id))
                    m_icons->prefetch(id);
            }
            const size_t behindStart = row > 6 ? row - 6 : 0;
            for (size_t i = row; i > behindStart; --i) {
                const std::string& id = m_listEntries[i - 1]->id;
                if (m_catalog.find(id))
                    m_icons->prefetch(id);
            }
        }

        if (m_page == "operations") {
            const bool busy = (state == ActionState::Installing || state == ActionState::Updating
                               || state == ActionState::Uninstalling);
            if (busy) {
                const auto progress = m_progress.find(entry->id);
                const int pct = progress != m_progress.end() ? progress->second : 0;
                const auto st = m_operationStatus.find(entry->id);
                const std::string status = st != m_operationStatus.end() ? st->second : std::string();
                appRow->setOperationProgress(true, pct, status);
            } else if (state == ActionState::Failed) {
                appRow->setOperationProgress(false);
                appRow->setMetaText(tr("Operation failed — click Try again"));
            }
        } else if (m_page == "updates") {
            const flatpak::UpdateInfo* info = updateInfo(entry->id);
            if (info && !inCatalog) {
                std::string meta = info->id == sysupdate::kSystemUpdateId
                                       ? std::string(tr("Operating system • Slot A/B/C"))
                                       : (appimage::isAppImageId(info->id)
                                              ? ("AppImage • " + info->origin)
                                              : std::string(info->runtime ? tr("Runtime")
                                                                          : tr("Application")));
                if (info->id != sysupdate::kSystemUpdateId && !appimage::isAppImageId(info->id)) {
                    if (!info->branch.empty())
                        meta += " • " + info->branch;
                    meta += std::string(" • ") + (info->system ? tr("System") : tr("User"));
                }
                appRow->setMetaText(std::move(meta));
            }
        }
    };

    selectPage("discover");
}

StoreWindow::~StoreWindow()
{
    if (m_alive) {
        *m_alive = false;
    }
}

void StoreWindow::show()
{
    m_window.show();
}

void StoreWindow::loadCatalog()
{
    m_catalog = Catalog::load();
    const std::unordered_set<std::string> installed = flatpak::installedIds();
    for (AppEntry& entry : m_catalog.apps)
        entry.installed = installed.find(entry.id) != installed.end();
    if (m_catalog.loaded) {
        std::fprintf(stderr, "lirio-appstore: %zu applications from %s\n",
                     m_catalog.apps.size(), m_catalog.source.c_str());
    } else {
        std::fprintf(stderr, "lirio-appstore: no Flatpak AppStream catalogue found\n");
    }
    reloadAppImages();
    buildSections();
}

void StoreWindow::reloadAppImages()
{
    m_appImageEntries.clear();
    for (const auto& meta : appimage::listInstalled())
        m_appImageEntries.push_back(std::make_unique<AppEntry>(appimage::toAppEntry(meta)));
}

const AppEntry* StoreWindow::findAppImageEntry(const std::string& id) const
{
    for (const auto& e : m_appImageEntries) {
        if (e->id == id)
            return e.get();
    }
    return nullptr;
}

void StoreWindow::openFileInstaller()
{
    m_fileChooser = std::make_unique<FileChooser>(&m_window);
    m_fileChooser->setMode(FileChooser::Mode::OpenFile);
    m_fileChooser->setTitle(tr("Install package (.AppImage / .flatpak)"));
    m_fileChooser->setAcceptLabel(tr("Open"));

    FileChooser::Filter pkgFilter;
    pkgFilter.name = tr("Applications (*.AppImage, *.flatpak, *.flatpakref, *.flatpakrepo)");
    pkgFilter.patterns = {"*.AppImage", "*.appimage", "*.flatpak", "*.flatpakref", "*.flatpakrepo"};
    m_fileChooser->setFilters({pkgFilter});

    m_fileChooser->onAccepted = [this, alive = m_alive](const std::vector<std::string>& paths,
                                                        const std::string&) {
        if (!*alive || paths.empty())
            return;
        launchInstallerForPath(paths.front());
    };
    m_fileChooser->open();
}

void StoreWindow::launchInstallerForPath(const std::string& path)
{
    if (!InstallerWindow::isSupportedFile(path)) {
        toast(tr("Unsupported format. Use .AppImage, .flatpak, or .flatpakref."));
        return;
    }
    m_installerWindow = std::make_unique<InstallerWindow>(path, [this, alive = m_alive] {
        if (!*alive)
            return;
        reloadAppImages();
        const std::unordered_set<std::string> installed = flatpak::installedIds();
        for (AppEntry& entry : m_catalog.apps)
            entry.installed = installed.find(entry.id) != installed.end();
        scheduleRefresh();
    });
    m_installerWindow->show();
}

void StoreWindow::buildSections()
{
    static const std::vector<std::string> featured{
        "org.mozilla.firefox", "com.spotify.Client", "com.discordapp.Discord",
        "org.telegram.desktop", "md.obsidian.Obsidian", "com.visualstudio.code",
        "org.gimp.GIMP", "org.kde.krita", "org.blender.Blender", "org.videolan.VLC",
        "org.libreoffice.LibreOffice", "com.obsproject.Studio", "org.inkscape.Inkscape",
        "org.audacityteam.Audacity", "org.kde.kdenlive", "com.heroicgameslauncher.hgl",
        "com.usebottles.bottles", "app.zen_browser.zen", "org.signal.Signal",
        "com.slack.Slack", "net.lutris.Lutris", "org.prismlauncher.PrismLauncher",
    };

    m_sections.clear();

    auto pick = [this](const std::vector<std::string>& ids,
                       std::vector<const AppEntry*>* into) {
        for (const std::string& id : ids) {
            if (into->size() >= 5)
                break;
            const AppEntry* entry = m_catalog.find(id);
            if (entry && std::find(into->begin(), into->end(), entry) == into->end())
                into->push_back(entry);
        }
    };

    std::vector<const AppEntry*> curated;
    if (m_featured)
        pick(m_featured->collections().popular, &curated);

    // Without Flathub's list, a hand-picked set keeps the shelf from vanishing.
    if (curated.empty()) {
        for (const std::string& id : featured) {
            if (curated.size() >= 5)
                break;
            if (const AppEntry* entry = m_catalog.find(id))
                curated.push_back(entry);
        }
    }
    if (curated.size() < 5) {
        for (const AppEntry& entry : m_catalog.apps) {
            if (curated.size() >= 5)
                break;
            if (std::find(curated.begin(), curated.end(), &entry) == curated.end())
                curated.push_back(&entry);
        }
    }
    if (!curated.empty())
        m_sections.push_back({tr("Featured"), curated, "collection:popular"});

    if (m_featured && !m_featured->collections().trending.empty()) {
        std::vector<const AppEntry*> trending;
        pick(m_featured->collections().trending, &trending);
        if (!trending.empty())
            m_sections.push_back({tr("Trending"), trending, "collection:trending"});
    }

    for (const CategoryDef& category : categories()) {
        std::vector<const AppEntry*> apps;
        for (const AppEntry& entry : m_catalog.apps) {
            if (apps.size() >= 5)
                break;
            if (matches(entry, category.key))
                apps.push_back(&entry);
        }
        if (!apps.empty())
            m_sections.push_back({categoryTitle(category.key), apps, "category:" + std::string(category.key)});
    }

    // Prefetch Home shelf icons immediately so Discover renders crisply.
    if (m_icons) {
        for (const HomeSection& section : m_sections) {
            for (const AppEntry* app : section.apps)
                m_icons->prefetch(app->id);
        }
    }
}

ActionState StoreWindow::stateFor(const std::string& id) const
{
    const auto found = m_states.find(id);
    if (found != m_states.end())
        return found->second;
    const AppEntry* entry = m_catalog.find(id);
    if (entry)
        return entry->installed ? ActionState::Installed : ActionState::Get;
    if (findAppImageEntry(id))
        return ActionState::Installed;
    // Updates of runtimes have no catalogue entry, but are installed.
    for (const auto& update : m_updateEntries) {
        if (update->id == id)
            return ActionState::Installed;
    }
    return ActionState::Get;
}

StateFn StoreWindow::stateProvider() const
{
    return [this](const std::string& id) { return stateFor(id); };
}

ActivateFn StoreWindow::activateProvider()
{
    return [this](const AppEntry& entry) { activate(entry); };
}

CancelFn StoreWindow::cancelProvider()
{
    return [this](const std::string& id) { cancelOperation(id); };
}

UninstallFn StoreWindow::uninstallProvider()
{
    return [this](const AppEntry& entry) { uninstallApp(entry); };
}

OpenFn StoreWindow::openProvider()
{
    return [this](const AppEntry& entry) { showDetail(entry); };
}

void StoreWindow::activate(const AppEntry& entry)
{
    const ActionState state = displayState(entry.id);
    if (state == ActionState::Installing || state == ActionState::Updating
        || state == ActionState::Uninstalling)
        return;
    if (state == ActionState::Reboot) {
        sysupdate::rebootSystem();
        return;
    }
    if (state == ActionState::Update || (state == ActionState::Failed && hasUpdate(entry.id))) {
        updateApp(entry);
        return;
    }
    if (state == ActionState::Installed) {
        if (appimage::isAppImageId(entry.id))
            appimage::launch(entry.id);
        else
            flatpak::launch(entry.id);
        return;
    }
    install(entry);
}

void StoreWindow::cancelOperation(const std::string& id)
{
    auto it = m_cancelHandles.find(id);
    if (it != m_cancelHandles.end()) {
        flatpak::CancelFn fn = std::move(it->second);
        m_cancelHandles.erase(it);
        if (fn)
            fn();
    }
    m_progress.erase(id);
    m_operationStatus.erase(id);
    m_states.erase(id);
    m_operationOrder.erase(std::remove(m_operationOrder.begin(), m_operationOrder.end(), id),
                           m_operationOrder.end());
    updateOperationBadge();
    scheduleRefresh();
    toast(tr("Operation canceled"));
}

void StoreWindow::uninstallApp(const AppEntry& entry)
{
    const ActionState state = displayState(entry.id);
    if (state == ActionState::Installing || state == ActionState::Updating
        || state == ActionState::Uninstalling)
        return;

    if (appimage::isAppImageId(entry.id)) {
        if (appimage::uninstall(entry.id)) {
            m_states.erase(entry.id);
            m_appImageUpdates.erase(entry.id);
            m_updates.erase(std::remove_if(m_updates.begin(), m_updates.end(),
                                           [&](const flatpak::UpdateInfo& item) {
                                               return item.id == entry.id;
                                           }),
                            m_updates.end());
            reloadAppImages();
            m_sidebar->setUpdates(int(m_updates.size()));
            if (m_detail && m_detail->appId() == entry.id)
                selectPage("installed");
            else
                scheduleRefresh();
            toast(format(tr("{name} was removed"), {{"name", entry.name}}));
        } else {
            toast(format(tr("Could not remove {name}"), {{"name", entry.name}}));
        }
        return;
    }

    m_states[entry.id] = ActionState::Uninstalling;
    if (std::find(m_operationOrder.begin(), m_operationOrder.end(), entry.id)
        == m_operationOrder.end())
        m_operationOrder.push_back(entry.id);
    m_progress[entry.id] = 0;
    m_operationStatus[entry.id] = tr("Removing application…");
    updateOperationBadge();
    scheduleRefresh();
    toast(format(tr("Removing {name}…"), {{"name", entry.name}}));

    m_cancelHandles[entry.id] = flatpak::uninstall(
        entry.id,
        [this, alive = m_alive, id = entry.id](int percent, std::string status) {
            if (!*alive)
                return;
            m_progress[id] = percent;
            if (!status.empty())
                m_operationStatus[id] = std::move(status);
            if (m_detail && m_detail->appId() == id)
                m_detail->setProgress(m_progress[id], m_operationStatus[id]);
            if (m_page == "operations")
                scheduleRefresh();
        },
        [this, alive = m_alive, id = entry.id, name = entry.name](int code) {
            if (!*alive)
                return;
            m_cancelHandles.erase(id);
            m_progress.erase(id);
            m_operationStatus.erase(id);
            if (code == -2) {
                m_states.erase(id);
            } else if (code == 0) {
                m_states[id] = ActionState::Get;
                m_operationOrder.erase(std::remove(m_operationOrder.begin(),
                                                   m_operationOrder.end(), id),
                                       m_operationOrder.end());
                if (AppEntry* found = m_catalog.find(id))
                    found->installed = false;
                toast(format(tr("{name} was removed"), {{"name", name}}));
            } else {
                m_states[id] = ActionState::Installed;
                toast(format(tr("Could not remove {name}"), {{"name", name}}));
            }
            updateOperationBadge();
            scheduleRefresh();
        },
        Application::instance()->loop());
}

bool StoreWindow::hasUpdate(const std::string& id) const
{
    return std::any_of(m_updates.begin(), m_updates.end(),
                       [&id](const flatpak::UpdateInfo& info) { return info.id == id; });
}

const flatpak::UpdateInfo* StoreWindow::updateInfo(const std::string& id) const
{
    for (const flatpak::UpdateInfo& info : m_updates) {
        if (info.id == id)
            return &info;
    }
    return nullptr;
}

const AppEntry* StoreWindow::updateEntry(const flatpak::UpdateInfo& info) const
{
    if (const AppEntry* entry = m_catalog.find(info.id))
        return entry;
    if (const AppEntry* entry = findAppImageEntry(info.id))
        return entry;
    for (const auto& entry : m_updateEntries) {
        if (entry->id == info.id)
            return entry.get();
    }
    return nullptr;
}

void StoreWindow::rebuildUpdateEntries()
{
    m_updateEntries.clear();
    for (const flatpak::UpdateInfo& info : m_updates) {
        if (m_catalog.find(info.id))
            continue;

        auto entry = std::make_unique<AppEntry>();
        entry->id = info.id;
        entry->name = info.name;
        entry->developer = info.origin.empty() ? "Flatpak" : info.origin;
        entry->installed = true;
        if (info.id == sysupdate::kSystemUpdateId) {
            entry->developer = "Lírio Linux";
            if (m_sysUpdate.pendingReboot || m_sysUpdateApplied) {
                const std::string& ver = !m_sysUpdate.pendingVersion.empty()
                                             ? m_sysUpdate.pendingVersion
                                             : m_sysUpdate.availableVersion;
                entry->summary = format(tr("Update ready ({version}) — restart to apply"),
                                        {{"version", ver}});
            } else {
                entry->summary =
                    format(tr("System update ({current} → {available})"),
                           {{"current", m_sysUpdate.currentVersion},
                            {"available", m_sysUpdate.availableVersion}})
                    + (m_sysUpdate.sizeMb > 0 ? " • " + std::to_string(m_sysUpdate.sizeMb) + " MB"
                                              : "");
            }
            entry->description.push_back(tr(
                "New atomic Lírio Linux image written to an inactive A/B/C slot. "
                "Your current system stays intact and the update takes effect after restarting."));
        } else if (info.runtime) {
            entry->summary = tr("Flatpak Runtime");
            entry->description.push_back(tr(
                "Flatpak environment component used by installed applications. "
                "Updating it brings security fixes and compatibility improvements."));
        } else {
            entry->summary = tr("Flatpak Application");
            entry->description.push_back(tr("Update published on Flathub."));
        }
        m_updateEntries.push_back(std::move(entry));
    }
}

ActionState StoreWindow::displayState(const std::string& id) const
{
    if (id == sysupdate::kSystemUpdateId && (m_sysUpdate.pendingReboot || m_sysUpdateApplied))
        return ActionState::Reboot;
    if (m_page == "updates" && hasUpdate(id)) {
        const auto found = m_states.find(id);
        if (found != m_states.end()
            && (found->second == ActionState::Updating || found->second == ActionState::Failed))
            return found->second;
        return ActionState::Update;
    }
    return stateFor(id);
}

void StoreWindow::install(const AppEntry& entry)
{
    m_states[entry.id] = ActionState::Installing;
    if (std::find(m_operationOrder.begin(), m_operationOrder.end(), entry.id)
        == m_operationOrder.end())
        m_operationOrder.push_back(entry.id);
    m_progress[entry.id] = 0;
    m_operationStatus[entry.id] = tr("Preparing installation…");
    updateOperationBadge();
    scheduleRefresh();
    toast(format(tr("Installing {name}…"), {{"name", entry.name}}));
    std::fprintf(stderr, "lirio-appstore: installing %s\n", entry.id.c_str());

    const bool systemWide = m_detail && m_detail->appId() == entry.id && m_detail->installSystemWide();
    m_cancelHandles[entry.id] = flatpak::install(
        entry.id,
        [this, alive = m_alive, id = entry.id](int percent, std::string status) {
            if (!*alive)
                return;
            m_progress[id] = percent;
            if (!status.empty())
                m_operationStatus[id] = std::move(status);
            if (m_detail && m_detail->appId() == id)
                m_detail->setProgress(m_progress[id], m_operationStatus[id]);
            if (m_page == "operations")
                scheduleRefresh();
        },
        [this, alive = m_alive, id = entry.id, name = entry.name](int code) {
            if (!*alive)
                return;
            std::fprintf(stderr, "lirio-appstore: installation of %s exited with %d\n",
                         id.c_str(), code);
            m_cancelHandles.erase(id);
            m_progress.erase(id);
            m_operationStatus.erase(id);
            if (code == -2) {
                m_states.erase(id);
            } else if (code == 0) {
                m_states[id] = ActionState::Installed;
                m_operationOrder.erase(std::remove(m_operationOrder.begin(),
                                                   m_operationOrder.end(), id),
                                       m_operationOrder.end());
                if (AppEntry* found = m_catalog.find(id))
                    found->installed = true;
                toast(format(tr("{name} was installed"), {{"name", name}}));
            } else {
                m_states[id] = ActionState::Failed;
                toast(format(tr("Could not install {name}"), {{"name", name}}));
            }
            updateOperationBadge();
            scheduleRefresh();
        },
        Application::instance()->loop(), systemWide);
}

void StoreWindow::updateOperationBadge()
{
    int active = 0;
    for (const auto& [id, state] : m_states) {
        (void)id;
        if (state == ActionState::Installing || state == ActionState::Updating
            || state == ActionState::Uninstalling)
            ++active;
    }
    m_sidebar->setOperations(active);
}

void StoreWindow::toast(std::string message)
{
    if (m_toast)
        m_toast->show(std::move(message));
}

void StoreWindow::selectPage(const std::string& page)
{
    m_page = page;
    m_detail = nullptr;
    m_sidebar->select(page);
    pushHistory(page);

    if (page == "discover") {
        showHome();
        return;
    }
    if (page == "installed") {
        showInstalled();
        return;
    }
    if (page == "operations") {
        showOperations();
        return;
    }
    if (page == "updates") {
        showUpdates();
        return;
    }
    const std::string prefix = "category:";
    if (page.rfind(prefix, 0) == 0) {
        const std::string key = page.substr(prefix.size());
        showCategory(key, categoryTitle(key));
        return;
    }
    const std::string collectionPrefix = "collection:";
    if (page.rfind(collectionPrefix, 0) == 0) {
        const std::string key = page.substr(collectionPrefix.size());
        showCollection(key, key == "trending" ? tr("Trending") : tr("Featured"));
        return;
    }
    showHome();
}

void StoreWindow::showHome()
{
    if (!m_catalog.loaded) {
        showList(tr("Discover"), {},
                 tr("Flatpak catalogue not found.\nRun `flatpak update --appstream flathub`."));
        return;
    }

    m_detail = nullptr;
    auto home = std::make_unique<HomeView>(
        m_sections, m_icons.get(), stateProvider(), activateProvider(), cancelProvider(),
        openProvider(), [this](std::string page) { selectPage(page); });
    m_home = home.get();
    m_scroll->setContentView(std::move(home));
    m_scroll->setScrollPosition({0, 0});
    Application::instance()->loop().post([this, alive = m_alive] {
        if (*alive)
            m_scroll->setScrollPosition({0, 0});
    });

    m_scroll->setVisible(true);
    m_list->setVisible(false);
    m_pageTitle->setText(tr("Discover"));
    m_pageTitle->setVisible(true);
    m_empty->setVisible(false);
    m_pageAction->setVisible(false);
    if (m_pageSecondaryAction)
        m_pageSecondaryAction->setVisible(false);
    if (m_pageTitle->parent())
        m_pageTitle->parent()->requestLayout();
}

void StoreWindow::showInstalled()
{
    reloadAppImages();
    std::vector<const AppEntry*> installed;
    for (const auto& entry : m_appImageEntries)
        installed.push_back(entry.get());
    for (const AppEntry& entry : m_catalog.apps) {
        if (entry.installed)
            installed.push_back(&entry);
    }
    showList(tr("Installed"), installed, tr("No applications installed yet."));

    if (m_pageAction) {
        m_pageAction->setText(tr("Install file…"));
        m_pageAction->setStyle(PillButton::Style::Tinted);
        m_pageAction->setButtonWidth(128);
        m_pageAction->setInteractive(true);
        m_pageAction->setVisible(true);
        m_pageAction->onClicked = [this] { openFileInstaller(); };
        if (m_pageAction->parent())
            m_pageAction->parent()->requestLayout();
    }
}

void StoreWindow::showOperations()
{
    std::vector<const AppEntry*> entries;
    for (const std::string& id : m_operationOrder) {
        const flatpak::UpdateInfo* info = updateInfo(id);
        if (info) {
            if (const AppEntry* entry = updateEntry(*info))
                entries.push_back(entry);
        } else if (const AppEntry* entry = m_catalog.find(id)) {
            entries.push_back(entry);
        }
    }
    showList(tr("Operations"), entries, tr("No operations in progress."));
}

void StoreWindow::showUpdates()
{
    std::vector<const AppEntry*> entries;
    for (const flatpak::UpdateInfo& info : m_updates) {
        if (const AppEntry* entry = updateEntry(info))
            entries.push_back(entry);
    }
    showList(tr("Updates"), entries,
             m_updatesChecked ? tr("Everything is up to date.") : tr("Checking for updates…"));

    m_pageAction->setText(m_checkingUpdates ? tr("Checking…") : tr("Refresh"));
    m_pageAction->setStyle(PillButton::Style::Tinted);
    m_pageAction->setButtonWidth(116);
    m_pageAction->setInteractive(!m_checkingUpdates);
    m_pageAction->setVisible(true);
    m_pageAction->onClicked = [this] { checkForUpdates(); };

    if (m_pageSecondaryAction) {
        bool hasPending = false;
        for (const flatpak::UpdateInfo& info : m_updates) {
            const ActionState st = displayState(info.id);
            if (st != ActionState::Updating && st != ActionState::Reboot) {
                hasPending = true;
                break;
            }
        }
        m_pageSecondaryAction->setText(tr("Update all"));
        m_pageSecondaryAction->setStyle(PillButton::Style::Filled);
        m_pageSecondaryAction->setButtonWidth(116);
        m_pageSecondaryAction->setInteractive(hasPending);
        m_pageSecondaryAction->setVisible(!entries.empty());
        m_pageSecondaryAction->onClicked = [this] { updateAll(); };
    }
    if (m_pageAction->parent())
        m_pageAction->parent()->requestLayout();

    if (!m_updatesChecked)
        checkForUpdates();
}

void StoreWindow::updateAll()
{
    std::vector<const AppEntry*> pending;
    for (const flatpak::UpdateInfo& info : m_updates) {
        const ActionState st = displayState(info.id);
        if (st == ActionState::Updating || st == ActionState::Installing
            || st == ActionState::Uninstalling || st == ActionState::Reboot)
            continue;
        if (const AppEntry* entry = updateEntry(info))
            pending.push_back(entry);
    }
    if (pending.empty())
        return;
    for (const AppEntry* entry : pending)
        updateApp(*entry);
    if (m_pageSecondaryAction)
        m_pageSecondaryAction->setInteractive(false);
}

void StoreWindow::checkForUpdates()
{
    if (m_checkingUpdates)
        return;
    m_checkingUpdates = true;

    if (m_pageAction) {
        m_pageAction->setText(tr("Checking…"));
        m_pageAction->setInteractive(false);
    }

    auto flatpakResult = std::make_shared<std::vector<flatpak::UpdateInfo>>();
    auto sysResult = std::make_shared<sysupdate::SystemUpdateInfo>();
    auto appImgResult = std::make_shared<std::vector<appimage::AppImageUpdate>>();
    auto pending = std::make_shared<int>(3);

    auto finalize = [this, alive = m_alive, flatpakResult, sysResult, appImgResult, pending]() {
        if (!*alive)
            return;
        if (--(*pending) > 0)
            return;

        m_checkingUpdates = false;
        const std::string prevVersion = !m_sysUpdate.pendingVersion.empty()
                                            ? m_sysUpdate.pendingVersion
                                            : m_sysUpdate.availableVersion;
        m_sysUpdate = *sysResult;
        if (m_sysUpdateApplied && m_sysUpdate.pendingVersion.empty()
            && m_sysUpdate.availableVersion.empty() && !prevVersion.empty()) {
            m_sysUpdate.pendingVersion = prevVersion;
        }
        m_updates.clear();
        m_appImageUpdates.clear();

        if (m_sysUpdate.available || m_sysUpdate.pendingReboot || m_sysUpdateApplied) {
            const std::string& ver = !m_sysUpdate.pendingVersion.empty()
                                         ? m_sysUpdate.pendingVersion
                                         : m_sysUpdate.availableVersion;
            flatpak::UpdateInfo sysInfo;
            sysInfo.id = sysupdate::kSystemUpdateId;
            sysInfo.name = ver.empty() ? "Lírio Linux" : ("Lírio Linux " + ver);
            sysInfo.branch = ver;
            sysInfo.origin = "Lírio Linux";
            sysInfo.runtime = true;
            sysInfo.system = true;
            m_updates.push_back(std::move(sysInfo));
        }
        for (const auto& u : *appImgResult) {
            m_appImageUpdates[u.id] = u;
            flatpak::UpdateInfo info;
            info.id = u.id;
            info.name = u.name;
            info.branch = u.newVersion;
            info.origin = u.provider;
            m_updates.push_back(std::move(info));
        }
        for (auto& u : *flatpakResult)
            m_updates.push_back(std::move(u));

        rebuildUpdateEntries();
        m_updatesChecked = true;
        m_sidebar->setUpdates(int(m_updates.size()));
        if (m_pageAction) {
            m_pageAction->setText(tr("Refresh"));
            m_pageAction->setInteractive(true);
        }
        std::fprintf(stderr, "lirio-appstore: %zu updates available (system=%s, appimages=%zu)\n",
                     m_updates.size(), m_sysUpdate.available ? "yes" : "no",
                     appImgResult->size());
        if (!m_detail && m_search.empty() && (m_page == "updates" || m_page == "operations")) {
            if (m_page == "updates")
                showUpdates();
            else if (m_page == "operations")
                showOperations();
        }
    };

    flatpak::listUpdates(
        [flatpakResult, finalize](std::vector<flatpak::UpdateInfo> updates) {
            *flatpakResult = std::move(updates);
            finalize();
        },
        Application::instance()->loop());

    sysupdate::check(
        [sysResult, finalize](sysupdate::SystemUpdateInfo info) {
            *sysResult = std::move(info);
            finalize();
        },
        Application::instance()->loop());

    appimage::checkUpdates(
        [appImgResult, finalize](std::vector<appimage::AppImageUpdate> updates) {
            *appImgResult = std::move(updates);
            finalize();
        },
        Application::instance()->loop());
}

void StoreWindow::updateApp(const AppEntry& entry)
{
    m_states[entry.id] = ActionState::Updating;
    if (std::find(m_operationOrder.begin(), m_operationOrder.end(), entry.id)
        == m_operationOrder.end())
        m_operationOrder.push_back(entry.id);
    m_progress[entry.id] = 0;
    m_operationStatus[entry.id] = entry.id == sysupdate::kSystemUpdateId
                                      ? tr("Authenticating system update…")
                                      : tr("Checking update…");
    updateOperationBadge();
    scheduleRefresh();
    toast(format(tr("Updating {name}…"), {{"name", entry.name}}));
    std::fprintf(stderr, "lirio-appstore: updating %s\n", entry.id.c_str());

    if (entry.id == sysupdate::kSystemUpdateId) {
        m_cancelHandles[entry.id] = sysupdate::apply(
            [this, alive = m_alive, id = entry.id](int percent, std::string status) {
                if (!*alive)
                    return;
                m_progress[id] = percent;
                if (!status.empty())
                    m_operationStatus[id] = std::move(status);
                if (m_detail && m_detail->appId() == id)
                    m_detail->setProgress(m_progress[id], m_operationStatus[id]);
                if (m_page == "operations" || m_page == "updates")
                    scheduleRefresh();
            },
            [this, alive = m_alive, id = entry.id, name = entry.name](int code) {
                if (!*alive)
                    return;
                std::fprintf(stderr, "lirio-appstore: system update exited with %d\n", code);
                m_cancelHandles.erase(id);
                m_progress.erase(id);
                m_operationStatus.erase(id);
                if (code == -2) {
                    m_states.erase(id);
                } else if (code == 0) {
                    m_sysUpdateApplied = true;
                    m_sysUpdate.available = false;
                    m_sysUpdate.pendingReboot = true;
                    if (!m_sysUpdate.availableVersion.empty())
                        m_sysUpdate.pendingVersion = m_sysUpdate.availableVersion;
                    m_states[id] = ActionState::Reboot;
                    m_operationOrder.erase(std::remove(m_operationOrder.begin(),
                                                       m_operationOrder.end(), id),
                                           m_operationOrder.end());
                    rebuildUpdateEntries();
                    m_sidebar->setUpdates(int(m_updates.size()));
                    toast(format(tr("{name} ready! Restart your computer to apply."), {{"name", name}}));
                } else {
                    m_states[id] = ActionState::Failed;
                    toast(tr("Could not update the system"));
                }
                updateOperationBadge();
                scheduleRefresh();
            },
            Application::instance()->loop());
        return;
    }

    if (appimage::isAppImageId(entry.id)) {
        auto it = m_appImageUpdates.find(entry.id);
        if (it == m_appImageUpdates.end()) {
            m_states[entry.id] = ActionState::Installed;
            scheduleRefresh();
            return;
        }
        m_cancelHandles[entry.id] = appimage::updateApp(
            it->second,
            [this, alive = m_alive, id = entry.id](int percent, std::string status) {
                if (!*alive)
                    return;
                m_progress[id] = percent;
                if (!status.empty())
                    m_operationStatus[id] = std::move(status);
                if (m_detail && m_detail->appId() == id)
                    m_detail->setProgress(m_progress[id], m_operationStatus[id]);
                if (m_page == "operations" || m_page == "updates")
                    scheduleRefresh();
            },
            [this, alive = m_alive, id = entry.id, name = entry.name](bool ok, std::string err) {
                if (!*alive)
                    return;
                m_cancelHandles.erase(id);
                m_progress.erase(id);
                m_operationStatus.erase(id);
                if (ok) {
                    m_states[id] = ActionState::Installed;
                    m_appImageUpdates.erase(id);
                    m_updates.erase(std::remove_if(m_updates.begin(), m_updates.end(),
                                                   [&id](const flatpak::UpdateInfo& item) {
                                                       return item.id == id;
                                                   }),
                                    m_updates.end());
                    m_operationOrder.erase(std::remove(m_operationOrder.begin(),
                                                       m_operationOrder.end(), id),
                                           m_operationOrder.end());
                    reloadAppImages();
                    m_sidebar->setUpdates(int(m_updates.size()));
                    toast(format(tr("{name} was updated"), {{"name", name}}));
                } else {
                    m_states[id] = ActionState::Failed;
                    toast(err.empty() ? format(tr("Could not update {name}"), {{"name", name}}) : err);
                }
                updateOperationBadge();
                scheduleRefresh();
            },
            Application::instance()->loop());
        return;
    }

    const flatpak::UpdateInfo* info = updateInfo(entry.id);
    const bool system = info && info->system;

    m_cancelHandles[entry.id] = flatpak::update(
        entry.id, system,
        [this, alive = m_alive, id = entry.id](int percent, std::string status) {
            if (!*alive)
                return;
            m_progress[id] = percent;
            if (!status.empty())
                m_operationStatus[id] = std::move(status);
            if (m_detail && m_detail->appId() == id)
                m_detail->setProgress(m_progress[id], m_operationStatus[id]);
            if (m_page == "operations" || m_page == "updates")
                scheduleRefresh();
        },
        [this, alive = m_alive, id = entry.id, name = entry.name](int code) {
            if (!*alive)
                return;
            std::fprintf(stderr, "lirio-appstore: update of %s exited with %d\n", id.c_str(), code);
            m_cancelHandles.erase(id);
            m_progress.erase(id);
            m_operationStatus.erase(id);
            if (code == -2) {
                m_states.erase(id);
            } else if (code == 0) {
                m_states[id] = ActionState::Installed;
                m_updates.erase(std::remove_if(m_updates.begin(), m_updates.end(),
                                               [&id](const flatpak::UpdateInfo& item) {
                                                   return item.id == id;
                                               }),
                                m_updates.end());
                m_operationOrder.erase(std::remove(m_operationOrder.begin(),
                                                   m_operationOrder.end(), id),
                                       m_operationOrder.end());
                m_sidebar->setUpdates(int(m_updates.size()));
                toast(format(tr("{name} was updated"), {{"name", name}}));
            } else {
                m_states[id] = ActionState::Failed;
                toast(format(tr("Could not update {name}"), {{"name", name}}));
            }
            updateOperationBadge();
            scheduleRefresh();
            // One update often brings the refs it depends on along; list
            // again so the page and the badge show what is really left.
            if (code == 0)
                checkForUpdates();
        },
        Application::instance()->loop());
}

void StoreWindow::showCategory(const std::string& key, const std::string& title)
{
    std::vector<const AppEntry*> apps;
    for (const AppEntry& entry : m_catalog.apps) {
        if (matches(entry, key))
            apps.push_back(&entry);
    }
    showList(title, apps, tr("No applications in this category."));
}

void StoreWindow::showList(const std::string& title, const std::vector<const AppEntry*>& entries,
                           const std::string& emptyText)
{
    m_detail = nullptr;
    if (m_pageAction)
        m_pageAction->setVisible(false);
    if (m_pageSecondaryAction)
        m_pageSecondaryAction->setVisible(false);
    m_list->setRowHeight(m_page == "operations" ? 88 : 76);
    m_listEntries = entries;
    m_pageTitle->setText(title);
    m_emptyText = emptyText;
    m_list->setRowCount(entries.size());
    m_list->reload();
    m_list->scrollToRow(0);

    // Immediately warm the icon cache for the top items (including those just below the fold)
    // so opening any category or search page feels instant on scroll.
    if (m_icons) {
        const size_t warmCount = std::min<size_t>(entries.size(), 24);
        for (size_t i = 0; i < warmCount; ++i) {
            if (m_catalog.find(entries[i]->id))
                m_icons->prefetch(entries[i]->id);
        }
    }

    m_scroll->setVisible(false);
    m_list->setVisible(true);
    m_pageTitle->setVisible(true);
    m_empty->setText(emptyText);
    m_empty->setVisible(entries.empty());
    if (m_pageTitle->parent())
        m_pageTitle->parent()->requestLayout();
}

void StoreWindow::applySearch(const std::string& text)
{
    if (text.empty()) {
        selectPage(m_page);
        return;
    }
    const std::string catPrefix = "category:";
    if (m_page.rfind(catPrefix, 0) == 0) {
        const std::string key = m_page.substr(catPrefix.size());
        const std::string title = format(
            tr("Results in {category} for “{query}”"),
            {{"category", categoryTitle(key)}, {"query", text}});
        showList(title, searchEntries(), tr("Nothing found in this category."));
        return;
    }
    if (m_page != "discover") {
        m_page = "discover";
        m_sidebar->select("discover");
    }
    const std::string title = format(tr("Results for “{query}”"), {{"query", text}});
    showList(title, searchEntries(), tr("Nothing found."));
}

std::vector<const AppEntry*> StoreWindow::searchEntries() const
{
    const std::string query = lower(m_search);
    std::vector<const AppEntry*> prefixMatches;
    std::vector<const AppEntry*> nameMatches;
    std::vector<const AppEntry*> otherMatches;
    if (query.empty())
        return prefixMatches;

    const std::string catPrefix = "category:";
    const bool inCategory = m_page.rfind(catPrefix, 0) == 0;
    const std::string catKey = inCategory ? m_page.substr(catPrefix.size()) : std::string();

    if (!inCategory) {
        for (const auto& entry : m_appImageEntries) {
            if (entry->nameLower.rfind(query, 0) == 0)
                prefixMatches.push_back(entry.get());
            else if (entry->nameLower.find(query) != std::string::npos)
                nameMatches.push_back(entry.get());
            else if (entry->searchText.find(query) != std::string::npos)
                otherMatches.push_back(entry.get());
        }
    }

    for (const AppEntry& entry : m_catalog.apps) {
        if (inCategory && !matches(entry, catKey))
            continue;
        if (entry.nameLower.rfind(query, 0) == 0)
            prefixMatches.push_back(&entry);
        else if (entry.nameLower.find(query) != std::string::npos)
            nameMatches.push_back(&entry);
        else if (entry.searchText.find(query) != std::string::npos)
            otherMatches.push_back(&entry);
    }

    prefixMatches.reserve(prefixMatches.size() + nameMatches.size() + otherMatches.size());
    prefixMatches.insert(prefixMatches.end(), nameMatches.begin(), nameMatches.end());
    prefixMatches.insert(prefixMatches.end(), otherMatches.begin(), otherMatches.end());
    return prefixMatches;
}

std::vector<const AppEntry*> StoreWindow::entriesForPage() const
{
    if (!m_search.empty())
        return searchEntries();

    std::vector<const AppEntry*> entries;
    if (m_page == "installed") {
        for (const auto& entry : m_appImageEntries)
            entries.push_back(entry.get());
        for (const AppEntry& entry : m_catalog.apps) {
            if (entry.installed)
                entries.push_back(&entry);
        }
    } else if (m_page == "operations") {
        for (const std::string& id : m_operationOrder) {
            const flatpak::UpdateInfo* info = updateInfo(id);
            const AppEntry* entry = info ? updateEntry(*info) : m_catalog.find(id);
            if (entry)
                entries.push_back(entry);
        }
    } else if (m_page == "updates") {
        for (const flatpak::UpdateInfo& info : m_updates) {
            if (const AppEntry* entry = updateEntry(info))
                entries.push_back(entry);
        }
    } else if (m_page.rfind("category:", 0) == 0) {
        const std::string key = m_page.substr(std::string("category:").size());
        for (const AppEntry& entry : m_catalog.apps) {
            if (matches(entry, key))
                entries.push_back(&entry);
        }
    } else if (m_page.rfind("collection:", 0) == 0) {
        const std::string key = m_page.substr(std::string("collection:").size());
        if (m_featured) {
            const std::vector<std::string>& ids = key == "trending"
                                                       ? m_featured->collections().trending
                                                       : m_featured->collections().popular;
            for (const std::string& id : ids) {
                if (const AppEntry* entry = m_catalog.find(id))
                    entries.push_back(entry);
            }
        }
    }
    return entries;
}

void StoreWindow::showCollection(const std::string& name, const std::string& title)
{
    std::vector<const AppEntry*> entries;
    if (m_featured) {
        const std::vector<std::string>& ids = name == "trending"
                                                  ? m_featured->collections().trending
                                                  : m_featured->collections().popular;
        for (const std::string& id : ids) {
            if (const AppEntry* entry = m_catalog.find(id))
                entries.push_back(entry);
        }
    }
    showList(title, entries,
             tr("No connection to Flathub. Try again in a moment."));
}

void StoreWindow::showDetail(const AppEntry& entry)
{
    m_home = nullptr;
    const ActionState st = displayState(entry.id);
    const bool hasIcon = m_catalog.find(entry.id) != nullptr || appimage::isAppImageId(entry.id);
    auto detail = std::make_unique<DetailView>(
        entry, st, hasIcon ? m_icons.get() : nullptr, activateProvider(),
        cancelProvider(), uninstallProvider(),
        [this] {
            if (!m_search.empty())
                applySearch(m_search);
            else
                goBack();
        },
        [this](const std::string& id, const std::string& url) {
            if (appimage::setUpdateUrl(id, url))
                toast(url.empty() ? tr("Update source removed") : tr("Update source saved"));
            else
                toast(tr("Could not save update source"));
        });
    if (st == ActionState::Installing || st == ActionState::Updating
        || st == ActionState::Uninstalling) {
        const auto pIt = m_progress.find(entry.id);
        const auto sIt = m_operationStatus.find(entry.id);
        detail->setProgress(pIt != m_progress.end() ? pIt->second : 0,
                            sIt != m_operationStatus.end() ? sIt->second : std::string());
    }
    m_detail = detail.get();
    pushHistory(m_page, entry.id);
    m_scroll->setContentView(std::move(detail));
    m_scroll->setScrollPosition({0, 0});
    Application::instance()->loop().post([this, alive = m_alive] {
        if (*alive)
            m_scroll->setScrollPosition({0, 0});
    });

    m_scroll->setVisible(true);
    m_list->setVisible(false);
    m_pageTitle->setText(entry.name);
    m_pageTitle->setVisible(true);
    m_empty->setVisible(false);
    if (m_pageAction)
        m_pageAction->setVisible(false);
    if (m_pageSecondaryAction)
        m_pageSecondaryAction->setVisible(false);
    if (m_pageTitle->parent())
        m_pageTitle->parent()->requestLayout();
}

void StoreWindow::pushHistory(const std::string& page, const std::string& detailId)
{
    if (m_navigatingHistory)
        return;
    if (!m_history.empty()) {
        const NavLocation& cur = m_history[m_historyIndex];
        if (cur.page == page && cur.detailId == detailId) {
            updateNavButtons();
            return;
        }
        if (m_historyIndex + 1 < m_history.size())
            m_history.erase(m_history.begin() + std::ptrdiff_t(m_historyIndex + 1),
                            m_history.end());
    }
    m_history.push_back({page, detailId});
    if (m_history.size() > 50)
        m_history.erase(m_history.begin());
    m_historyIndex = m_history.size() - 1;
    updateNavButtons();
}

void StoreWindow::navigateTo(size_t index)
{
    if (index >= m_history.size())
        return;
    m_navigatingHistory = true;
    m_historyIndex = index;
    const NavLocation loc = m_history[index];
    if (loc.detailId.empty()) {
        selectPage(loc.page);
    } else {
        m_page = loc.page;
        m_sidebar->select(loc.page);
        const flatpak::UpdateInfo* upd = updateInfo(loc.detailId);
        const AppEntry* entry = upd ? updateEntry(*upd) : m_catalog.find(loc.detailId);
        if (entry)
            showDetail(*entry);
        else
            selectPage(loc.page);
    }
    m_navigatingHistory = false;
    updateNavButtons();
}

void StoreWindow::goBack()
{
    if (m_detail && !m_search.empty()) {
        applySearch(m_search);
        return;
    }
    if (m_historyIndex > 0)
        navigateTo(m_historyIndex - 1);
    else if (m_detail)
        selectPage(m_page);
}

void StoreWindow::goForward()
{
    if (m_historyIndex + 1 < m_history.size())
        navigateTo(m_historyIndex + 1);
}

void StoreWindow::updateNavButtons()
{
}

void StoreWindow::refreshCurrentPage()
{
    if (m_detail) {
        const std::string id = m_detail->appId();
        const ActionState st = displayState(id);
        m_detail->setActionState(st);
        if (st == ActionState::Installing || st == ActionState::Updating
            || st == ActionState::Uninstalling) {
            const auto pIt = m_progress.find(id);
            const auto sIt = m_operationStatus.find(id);
            m_detail->setProgress(pIt != m_progress.end() ? pIt->second : 0,
                                  sIt != m_operationStatus.end() ? sIt->second : std::string());
        }
        return;
    }
    if (m_page == "discover" && m_search.empty()) {
        if (m_home)
            m_home->refreshStates(stateProvider());
        return;
    }

    m_listEntries = entriesForPage();
    m_list->setRowCount(m_listEntries.size());
    m_list->reload();
    if (m_list->isVisible()) {
        m_empty->setVisible(m_listEntries.empty());
        m_empty->setText(m_emptyText);
    }
    if (m_page == "updates" && m_pageSecondaryAction) {
        bool hasPending = false;
        for (const flatpak::UpdateInfo& info : m_updates) {
            const ActionState st = displayState(info.id);
            if (st != ActionState::Updating && st != ActionState::Reboot) {
                hasPending = true;
                break;
            }
        }
        m_pageSecondaryAction->setVisible(!m_listEntries.empty());
        m_pageSecondaryAction->setInteractive(hasPending);
        if (m_pageSecondaryAction->parent())
            m_pageSecondaryAction->parent()->requestLayout();
    }
}

void StoreWindow::scheduleRefresh()
{
    if (m_refreshQueued)
        return;
    m_refreshQueued = true;
    Application::instance()->loop().post([this, alive = m_alive] {
        if (!*alive)
            return;
        m_refreshQueued = false;
        refreshCurrentPage();
    });
}

} // namespace store
