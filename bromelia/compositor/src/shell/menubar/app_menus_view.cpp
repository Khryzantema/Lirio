// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/menubar/app_menus_view.h"

#include <algorithm>
#include <optional>

#include <pwd.h>
#include <unistd.h>

#include "core/main_loop.h"
#include "cutefish/accounts/account_picture.h"
#include "cutefish/accounts/user_account.h"
#include "shell/shell.h"
#include "shell/menubar/bar_item.h"
#include "shell/menubar/menu_bar.h"
#include "ui/icon.h"
#include "ui/image_view.h"
#include "ui/menu.h"
#include "ui/painter.h"
#include "ui/window.h"

namespace cutefish::shell {

namespace {

void ensureLirioGlyphRegistered()
{
    static bool registered = false;
    if (registered)
        return;
    registered = true;
    ui::Icon::registerGlyph(
            "lirio-symbolic",
            R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512"><path fill="#000000" fill-rule="evenodd" d="M254.19,47.78 C235.90,57.20 214.00,90.48 205.62,109.30 C200.45,120.91 197.87,133.22 193.39,145.04 C184.61,143.23 177.18,136.71 168.82,133.14 C149.79,125.01 130.36,118.63 109.57,117.71 C104.16,117.47 93.59,115.73 88.71,117.79 C85.48,119.15 89.17,117.99 86.17,119.65 C83.73,144.99 99.07,179.22 111.45,201.01 C114.76,206.85 119.60,211.48 122.35,217.55 C114.51,222.46 105.24,224.84 97.28,229.83 C79.49,240.97 65.41,260.11 59.07,279.96 C56.82,287.02 52.81,297.12 55.01,304.58 C56.17,308.51 55.04,303.67 56.63,307.44 C58.39,307.60 59.48,308.27 61.34,307.88 C69.44,306.17 81.33,298.22 89.61,294.82 C102.84,289.39 119.43,286.72 133.62,285.42 C178.57,281.31 227.80,305.71 243.92,349.52 C251.06,368.95 250.05,378.90 244.09,398.38 C242.89,402.28 242.14,407.37 239.33,410.52 C238.72,411.21 237.66,411.32 236.95,411.90 C232.60,400.15 230.07,387.64 224.02,376.46 C213.37,356.81 195.23,343.24 175.20,334.48 C164.29,329.72 149.96,324.28 138.40,328.28 C136.70,337.20 140.65,345.27 143.72,353.64 C154.21,382.26 169.95,399.56 196.92,413.43 C203.79,416.96 210.98,419.40 218.20,422.03 C222.94,423.75 225.74,423.95 230.04,426.81 C226.94,434.71 221.56,441.23 215.80,447.50 C213.15,450.39 209.62,452.72 207.86,456.34 C206.99,458.13 207.56,459.26 207.38,461.07 C209.45,462.29 210.20,463.76 213.01,463.42 C220.08,462.55 234.76,441.06 238.72,434.74 C247.13,421.35 253.69,406.48 257.61,391.12 C259.42,384.01 259.75,376.60 260.77,369.37 C263.24,352.02 271.78,335.07 283.23,321.91 C313.96,286.59 362.08,279.49 405.75,290.26 C413.06,292.07 420.71,294.46 427.50,297.71 C432.89,300.30 444.49,307.24 449.77,308.11 C453.68,308.75 449.09,307.71 453.01,307.93 C453.95,306.37 455.12,305.74 455.50,303.78 C456.88,296.71 453.02,286.02 450.77,279.30 C444.24,259.78 431.46,241.72 414.03,230.39 C405.84,225.06 395.49,223.14 388.21,216.89 C391.97,210.10 396.94,204.04 400.92,197.32 C410.14,181.73 416.49,164.53 420.80,147.01 C422.68,139.36 425.62,130.02 424.59,122.04 C423.98,117.33 424.56,123.46 423.43,118.97 C419.46,117.52 424.65,118.47 420.50,117.48 C414.54,116.06 407.32,117.45 401.28,117.71 C380.05,118.65 359.75,124.89 340.46,133.62 C332.57,137.19 325.22,142.92 317.02,145.10 C313.00,137.16 312.08,128.38 308.82,120.12 C301.22,100.89 291.03,83.21 277.62,67.41 C271.09,59.71 263.93,50.97 254.19,47.78 Z M152.69,339.47 C169.40,340.76 190.65,353.08 202.09,365.25 C206.40,369.84 209.45,375.12 212.82,380.38 C217.40,387.54 223.67,399.22 223.41,407.96 C223.28,412.47 223.22,406.58 222.49,410.91 C203.46,407.73 182.20,394.06 170.03,379.11 C166.84,375.18 164.79,370.63 162.14,366.36 C158.63,360.70 151.53,348.99 151.74,342.32 C151.87,338.10 151.96,343.53 152.69,339.47 Z M441.12,291.48 C429.91,287.65 419.22,281.28 407.60,278.74 C375.77,271.79 334.39,271.82 305.63,289.04 C295.76,294.95 285.18,302.19 277.51,310.82 C272.67,316.27 268.77,322.55 263.95,328.04 C262.39,317.36 267.28,307.89 270.45,297.83 C274.87,283.78 281.99,270.13 291.33,258.66 C300.73,247.11 323.07,233.13 337.44,229.14 C349.07,225.91 362.90,225.25 374.81,227.00 C391.49,229.47 409.96,238.69 421.49,251.08 C425.68,255.58 428.88,260.98 432.15,266.15 C436.09,272.37 441.69,281.01 441.89,288.61 C441.91,289.60 441.24,290.50 441.12,291.48 Z M245.34,326.64 C239.53,319.00 233.42,311.06 226.41,304.48 C221.85,300.21 216.60,297.09 211.39,293.71 C205.53,289.92 199.25,285.68 192.74,283.10 C167.99,273.26 139.95,272.86 113.93,276.58 C104.76,277.90 95.43,280.47 86.90,284.07 C80.73,286.67 75.27,289.82 68.68,290.93 C69.22,281.27 73.77,272.03 79.27,264.03 C82.08,259.93 84.64,255.57 88.03,251.91 C107.48,230.86 139.33,222.39 166.96,227.77 C181.78,230.66 204.08,243.01 214.56,253.84 C223.65,263.24 230.66,275.61 235.58,287.58 C240.47,299.48 247.80,313.64 245.34,326.64 Z M255.73,61.64 C270.36,74.54 282.19,89.60 290.62,107.19 C292.50,111.14 295.07,114.80 296.54,118.93 C299.27,126.59 301.89,134.62 303.75,142.54 C304.95,147.63 305.23,154.01 307.58,158.69 C308.79,161.10 310.35,161.28 312.41,162.58 C322.88,158.81 331.07,150.96 340.98,145.94 C360.90,135.85 389.06,126.26 411.54,129.26 C412.23,145.10 404.85,165.43 397.57,179.55 C395.04,184.45 391.88,188.99 389.22,193.82 C386.20,199.30 379.89,211.02 374.14,213.60 C370.02,215.46 364.78,213.89 360.46,213.89 C355.94,213.89 351.23,214.46 346.74,214.97 C335.99,216.17 320.89,222.61 311.14,227.49 C299.74,233.20 291.13,242.14 282.61,251.42 C279.30,255.02 276.40,258.90 272.73,261.93 C272.97,246.08 280.16,230.74 285.22,215.93 C287.11,210.36 288.50,204.13 291.40,198.98 C294.21,194.00 300.85,193.58 303.80,188.40 C307.58,181.74 304.27,173.17 297.29,170.34 C291.18,167.87 283.08,170.77 280.70,177.05 C278.24,183.57 282.55,188.05 281.07,193.30 C279.15,200.16 275.33,206.30 272.94,212.98 C268.85,224.36 266.58,236.30 262.30,247.59 C259.26,236.70 261.08,224.82 261.09,213.50 C261.10,197.38 259.58,180.71 261.16,164.69 C261.69,159.35 267.18,156.97 267.77,150.01 C268.34,143.25 262.07,137.14 255.48,137.04 C248.19,136.93 241.37,143.40 242.09,150.95 C242.60,156.42 247.92,159.15 248.66,164.17 C250.54,176.85 248.77,189.99 248.77,202.73 C248.77,216.65 250.45,230.82 248.06,244.59 C241.73,235.84 241.14,222.87 237.25,212.67 C234.87,206.44 229.34,197.81 228.79,191.38 C228.39,186.79 231.34,183.11 230.00,178.29 C227.92,170.79 219.45,167.50 212.49,170.59 C206.42,173.29 202.91,181.04 205.66,187.26 C208.38,193.38 215.72,193.69 218.85,199.28 C222.04,204.95 223.60,211.62 225.62,217.76 C230.45,232.41 236.29,246.62 237.44,262.11 C232.91,258.21 229.42,253.11 225.27,248.65 C212.54,234.98 199.91,226.75 182.42,220.30 C171.75,216.36 160.95,214.36 149.62,213.85 C144.93,213.65 138.61,215.65 134.51,212.82 C127.48,207.96 123.67,198.07 119.47,190.99 C108.42,172.35 98.84,151.11 98.43,129.13 C105.45,128.39 111.82,129.27 118.75,130.37 C137.23,133.31 152.37,137.04 169.03,145.99 C175.37,149.39 181.29,153.48 187.44,157.19 C190.18,158.85 192.86,161.28 196.02,162.14 C199.77,163.17 195.44,161.68 199.28,162.30 C200.57,161.07 201.90,160.75 202.75,158.99 C204.81,154.65 204.56,148.91 205.72,144.27 C207.44,137.38 209.63,130.51 211.82,123.74 C213.36,118.99 215.82,114.80 218.03,110.35 C226.99,92.34 238.26,72.53 255.73,61.64 Z"/></svg>)svg");
}

} // namespace

class AppMenusView::Entry final : public BarItem
{
public:
    Entry(BarContext *bar, const AppMenusModel::Row &row)
        : BarItem(bar)
        , m_row(row)
    {
        if (row.kind == AppMenusModel::Kind::User) {
            ensureLirioGlyphRegistered();
            setInsets(BarContext::kEdgeMargin - (BarContext::kItemGap - BarContext::kHighlightGap) / 2,
                      BarContext::kHighlightGap / 2);
            setGlyphWidth(22);
            m_logo = addChild<ui::Icon>("lirio-symbolic", 22);
        } else {
            setInsets(BarContext::kHighlightGap / 2, BarContext::kHighlightGap / 2);
            m_label = addChild<BarLabel>();
            m_label->setText(row.title);
        }
        updateLook();
    }

    const AppMenusModel::Row &row() const { return m_row; }

    double preferredWidth() const
    {
        if (m_logo) {
            const double size = geometry().height > 4.0 ? geometry().height - 4.0 : 22.0;
            return BarContext::kItemGap / 2 + BarContext::kEdgeMargin + size
                    + BarContext::kSmallSpacing * 2;
        }
        return BarContext::kItemGap + m_label->sizeHint().width + BarContext::kSmallSpacing * 2;
    }

    void setAvatar(const std::string &, ui::Color) {}

    void updateLook()
    {
        if (m_logo) {
            // Black in Light theme, white in Dark theme.
            m_logo->setColor(bar()->menuTextColor());
        }
        if (m_label) {
            if (m_row.kind == AppMenusModel::Kind::Application)
                m_label->setWeight(bar()->lightContents() ? 600 : 500);
            m_label->setTextColor(bar()->menuTextColor());
            m_label->setDropShadow(bar()->lightContents());
        }
        barChanged();
    }

protected:
    void layout() override
    {
        if (m_logo) {
            // Leave 2px margin above and 2px below the Lírio symbolic icon.
            const double size = std::max(BarContext::kIconSize, geometry().height - 4.0);
            setGlyphWidth(size);
            m_logo->setSize(size);
            m_logo->setGeometry(centred({size, size}));
        }
        if (m_label)
            m_label->setGeometry(centred(m_label->sizeHint()));
    }

private:
    const AppMenusModel::Row m_row;
    BarLabel *m_label = nullptr;
    ui::Icon *m_logo = nullptr;
};

AppMenusView::AppMenusView(Shell *shell, MenuBarAppMenusHost host)
    : m_host(std::move(host))
{
    setName("app-menus-view");
    MenuBar *menuBar = m_host.menuBar;
    m_model = std::make_unique<AppMenusModel>(shell, menuBar ? &menuBar->appMenuRegistrar() : nullptr,
                                              menuBar ? &menuBar->powerActions() : nullptr);

    m_subscriptions.push_back(m_model->switched.connect([this] {
        endFlash();
        if (m_currentIndex > 0)
            close();
    }));
    m_subscriptions.push_back(m_model->rowsChanged.connect([this] { rebuildEntries(); }));
    m_subscriptions.push_back(
            m_model->activationRequested.connect([this](size_t row) { open(int(row), true); }));
    m_subscriptions.push_back(m_model->menuClosed.connect([this] { onMenuClosed(); }));
    m_subscriptions.push_back(m_model->keyActivated.connect([this](size_t row) { flash(row); }));
    m_subscriptions.push_back(m_model->keyReleased.connect([this] { endFlash(); }));

    if (const passwd *entry = getpwuid(getuid()))
        m_userColor = ui::Color::rgb(accounts::pictureColor(entry->pw_name));
    setUserIcon({});
    if (shell->bus()) {
        if (base::dbus::Connection *system = base::dbus::Connection::system(core::mainLoop())) {
            m_account = std::make_unique<accounts::UserAccount>(system);
            m_subscriptions.push_back(m_account->changed.connect([this] { setUserIcon(m_account->iconFileName()); }));
            setUserIcon(m_account->iconFileName());
        }
    }
    rebuildEntries();
}

AppMenusView::~AppMenusView()
{
    m_subscriptions.clear();
    m_switching = true;
    if (m_openMenu)
        m_openMenu->close();
    m_openMenu = nullptr;
    m_model.reset();
}

BarItem *AppMenusView::entry(size_t index) const
{
    return index < m_entries.size() ? m_entries[index] : nullptr;
}

void AppMenusView::setUserIcon(const std::string &file)
{
    m_userIcon = file;
    if (!m_entries.empty())
        m_entries.front()->setAvatar(m_userIcon, m_userColor);
}

void AppMenusView::barChanged()
{
    for (Entry *entry : m_entries)
        entry->updateLook();
    requestLayout();
}

void AppMenusView::rebuildEntries()
{
    const std::vector<AppMenusModel::Row> &rows = m_model->rows();

    size_t keep = 0;
    while (keep < m_entries.size() && keep < rows.size() && m_entries[keep]->row() == rows[keep]
           && rows[keep].kind == AppMenusModel::Kind::User)
        ++keep;
    while (m_entries.size() > keep) {
        Entry *entry = m_entries.back();
        m_entries.pop_back();
        std::shared_ptr<ui::View> retired(takeChild(entry));
        // Its own pointer handling may be what is running.
        core::mainLoop()->post([retired] {});
    }
    for (size_t i = keep; i < rows.size(); ++i) {
        Entry *entry = addChild<Entry>(m_host.bar, rows[i]);
        entry->setName(rows[i].kind == AppMenusModel::Kind::User ? "user" : "entry-" + rows[i].title);
        const int index = int(i);
        entry->onClicked = [this, index](const ui::PointerEvent &event) {
            if (event.button != ui::MouseButton::Left)
                return;
            if (m_currentIndex == index) {
                close();
            } else if (m_model->hasMenu(size_t(index))) {
                open(index);
            } else {
                close();
                m_model->trigger(size_t(index));
            }
        };
        entry->onEntered = [this, index] {
            if (m_currentIndex != -1 && m_currentIndex != index)
                open(index);
        };
        m_entries.push_back(entry);
    }
    if (!m_entries.empty())
        m_entries.front()->setAvatar(m_userIcon, m_userColor);

    if (m_currentIndex >= 0) {
        const std::optional<size_t> row =
                m_openMenu && m_openMenu->isOpen() ? m_model->rowOf(m_openMenu) : std::nullopt;
        if (row)
            m_currentIndex = int(*row);
        else
            close();
    }
    m_flashIndex = -1;
    for (size_t i = 0; i < m_entries.size(); ++i)
        m_entries[i]->setChecked(int(i) == m_currentIndex);
    requestLayout();
}

void AppMenusView::flash(size_t row)
{
    // A menu that is open holds the keyboard, so no key equivalent comes
    // from the application meanwhile.
    if (m_currentIndex != -1 || row >= m_entries.size())
        return;
    endFlash();
    m_flashIndex = int(row);
    m_entries[row]->setChecked(true);
}

void AppMenusView::endFlash()
{
    if (m_flashIndex >= 0 && size_t(m_flashIndex) < m_entries.size() && m_flashIndex != m_currentIndex)
        m_entries[size_t(m_flashIndex)]->setChecked(false);
    m_flashIndex = -1;
}

void AppMenusView::layout()
{
    double x = 0;
    const double height = geometry().height;
    for (Entry *entry : m_entries) {
        const double width = entry->preferredWidth();
        entry->setGeometry({x, 0, width, height});
        x += width;
    }
}

void AppMenusView::open(int index, bool keyboard)
{
    if (index < 0 || size_t(index) >= m_entries.size())
        return;
    Entry *entry = m_entries[size_t(index)];
    ui::Window *window = this->window();
    if (!window)
        return;
    ui::Menu *menu = m_model->menuAt(size_t(index));
    if (!menu)
        return;

    if (m_host.closePanels)
        m_host.closePanels();
    if (m_host.closeTrayMenu)
        m_host.closeTrayMenu();

    m_switching = true;
    if (m_openMenu && m_openMenu != menu)
        m_openMenu->close();
    m_switching = false;

    endFlash();
    m_currentIndex = index;
    m_openMenu = menu;
    for (size_t i = 0; i < m_entries.size(); ++i)
        m_entries[i]->setChecked(int(i) == m_currentIndex);

    const ui::PointF at = entry->mapToWindow({entry->leftInset(), entry->geometry().height + kPopupMargin});
    menu->setAvailableGeometry(m_host.availableGeometry ? std::optional<ui::RectF>(m_host.availableGeometry())
                                                        : std::nullopt);
    menu->onNavigateLeft = [this] { step(-1); };
    menu->onNavigateRight = [this] { step(1); };
    m_switching = true;
    menu->close();
    m_switching = false;
    // `keyboard` is ignored: no row is lit until a key or the pointer picks
    // one.
    (void)keyboard;
    menu->popupAt(window, at);
    if (!menu->isOpen())
        onMenuClosed();
}

void AppMenusView::close()
{
    ui::Menu *menu = m_openMenu;
    m_currentIndex = -1;
    m_openMenu = nullptr;
    for (Entry *entry : m_entries)
        entry->setChecked(false);
    if (menu) {
        m_switching = true;
        menu->close();
        m_switching = false;
    }
}

void AppMenusView::onMenuClosed()
{
    if (m_switching)
        return;
    if (m_openMenu && m_openMenu->isOpen())
        return;
    close();
}

void AppMenusView::step(int step)
{
    const int count = int(m_entries.size());
    for (int offset = 1; offset < count; ++offset) {
        const int index = ((m_currentIndex + step * offset) % count + count) % count;
        if (m_model->hasMenu(size_t(index))) {
            open(index, true);
            return;
        }
    }
}

} // namespace cutefish::shell
