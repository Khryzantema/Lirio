// SPDX-License-Identifier: BSD-3-Clause

#include "sidebar.h"

#include "theme.h"
#include "widgets.h"

#include "base/i18n.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/scroll_view.h"
#include "ui/search_field.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <pwd.h>
#include <unistd.h>

using namespace cutefish::ui;
using cutefish::i18n::tr;

namespace store {
namespace {

std::string avatarPath()
{
    std::string user;
    if (const passwd* info = getpwuid(getuid()); info && info->pw_name)
        user = info->pw_name;
    if (!user.empty()) {
        const std::string path = "/var/lib/AccountsService/icons/" + user;
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error))
            return path;
    }

    const char* home = std::getenv("HOME");
    if (!home || !*home)
        return {};
    for (const char* name : {"/.face", "/.face.icon"}) {
        const std::string path = std::string(home) + name;
        std::error_code error;
        if (std::filesystem::is_regular_file(path, error))
            return path;
    }
    return {};
}

} // namespace

class Sidebar::NavList : public View
{
public:
    NavList()
    {
        m_section = addChild<Label>(tr("CATEGORIES"));
        m_section->setFontSize(10);
        m_section->setWeight(600);
        m_section->setLetterSpacing(0.6);
        m_section->setColor(colors::tertiary());
    }

    void addEntry(std::string page, NavItem* item)
    {
        m_items.push_back({std::move(page), item});
    }

    double heightForWidth(double) const override
    {
        double y = 4;
        bool sectionPlaced = false;
        for (const auto& entry : m_items) {
            if (!sectionPlaced && entry.page.rfind("category:", 0) == 0) {
                y += metrics::sidebarGroupSpacing + 22;
                sectionPlaced = true;
            }
            y += metrics::sidebarItemHeight + metrics::sidebarItemSpacing;
        }
        return y + 8;
    }

    SizeF sizeHint() const override { return {0, heightForWidth(0)}; }

protected:
    void layout() override
    {
        const double width = localRect().width;
        const double margin = metrics::sidebarMargin;
        double y = 4;
        bool sectionPlaced = false;
        for (const auto& entry : m_items) {
            if (!sectionPlaced && entry.page.rfind("category:", 0) == 0) {
                y += metrics::sidebarGroupSpacing;
                m_section->setGeometry({margin + 6, y, std::max(0.0, width - 2 * margin - 12), 16});
                y += 22;
                sectionPlaced = true;
            }
            entry.item->setGeometry(
                {margin, y, std::max(0.0, width - 2 * margin), metrics::sidebarItemHeight});
            y += metrics::sidebarItemHeight + metrics::sidebarItemSpacing;
        }
    }

private:
    struct Item
    {
        std::string page;
        NavItem* item;
    };

    Label* m_section;
    std::vector<Item> m_items;
};

Sidebar::Sidebar()
{
    setName("sidebar");
    setTracksHover(false);

    m_lastDark = colors::dark();
    m_search = addChild<SearchField>(tr("Search"));
    m_search->setFontSize(12);
    m_search->setFill(colors::sidebarSearch());
    m_search->onTextChanged = [this] {
        if (onSearchChanged)
            onSearchChanged(m_search->text());
    };

    m_scroll = addChild<ScrollView>();
    m_scroll->setScrollDirections(false, true);
    auto list = std::make_unique<NavList>();
    m_list = list.get();
    m_scroll->setContentView(std::move(list));

    // Primary views with Cutefish Settings-style tinted icon tiles.
    addItem("discover", "compass", tr("Discover"), Color::rgb(0x3478F6));
    addItem("installed", "installed", tr("Installed"), Color::rgb(0x30B0C7));
    m_operations = addItem("operations", "operations", tr("Operations"), Color::rgb(0x5856D6));
    m_updates = addItem("updates", "updates", tr("Updates"), Color::rgb(0xFF9500));

    // Categories.
    addItem("category:office", "productivity", tr("Office"), Color::rgb(0x007AFF));
    addItem("category:internet", "internet", tr("Internet"), Color::rgb(0x32ADE6));
    addItem("category:media", "media", tr("Multimedia"), Color::rgb(0xFF2D55));
    addItem("category:games", "games", tr("Games"), Color::rgb(0xAF52DE));
    addItem("category:graphics", "graphics", tr("Graphics"), Color::rgb(0xFF9F0A));
    addItem("category:development", "development", tr("Development"), Color::rgb(0x34C759));
    addItem("category:education", "education", tr("Education"), Color::rgb(0x5AC8FA));
    addItem("category:science", "science", tr("Science"), Color::rgb(0x5856D6));
    addItem("category:system", "system", tr("System"), Color::rgb(0x8E8E93));
    addItem("category:utilities", "utilities", tr("Utilities"), Color::rgb(0x64D2FF));

    m_avatar = addChild<ImageView>();
    m_avatar->setFillMode(ImageView::FillMode::PreserveAspectCrop);
    m_avatar->setCornerRadius(14);
    m_avatar->setVisible(false);

    m_avatarLetter = addChild<Label>();
    m_avatarLetter->setTextAlignment(Label::TextAlignment::Center);
    m_avatarLetter->setVerticallyCentered(true);
    m_avatarLetter->setWeight(700);
    m_avatarLetter->setFontSize(12);
    m_avatarLetter->setColor(colors::onAccent());

    m_user = addChild<Label>();
    m_user->setFontSize(12);
    m_user->setWeight(600);
    m_user->setVerticallyCentered(true);
    m_user->setColor(colors::text());
    m_user->setElide(Label::Elide::Right);

    select("discover");
}

NavItem* Sidebar::addItem(const std::string& page, const std::string& glyph,
                          const std::string& text, Color iconColor)
{
    NavItem* item = m_list->addChild<NavItem>(glyph, text, iconColor, metrics::sidebarItemHeight);
    item->onClicked = [this, page] {
        select(page);
        if (onPageSelected)
            onPageSelected(page);
    };
    m_list->addEntry(page, item);
    m_entries.push_back({page, item});
    return item;
}

void Sidebar::select(const std::string& page)
{
    m_selected = page;
    for (Entry& entry : m_entries)
        entry.item->setSelected(entry.page == page);
}

void Sidebar::setUser(std::string name)
{
    m_user->setText(name);
    m_avatarLetter->setText(firstCharacter(name));

    const std::string path = avatarPath();
    if (path.empty())
        return;
    m_avatar->setSource(path);
    m_avatar->setVisible(true);
    m_avatarLetter->setVisible(false);
}

void Sidebar::setUpdates(int count)
{
    if (m_updates)
        m_updates->setBadge(count);
}

void Sidebar::setOperations(int count)
{
    if (m_operations)
        m_operations->setBadge(count);
}

void Sidebar::clearSearch()
{
    m_search->setText({});
}

bool Sidebar::searchHasFocus() const
{
    return m_search && m_search->hasFocus();
}

bool Sidebar::isPointInSearch(PointF windowPos) const
{
    if (!m_search)
        return false;
    return m_search->localRect().contains(m_search->mapFromWindow(windowPos));
}

void Sidebar::focusSearch()
{
    if (m_search)
        m_search->setFocus(FocusReason::Keyboard);
}

void Sidebar::focusSearchWithText(const std::string& append)
{
    if (!m_search)
        return;
    m_search->setFocus(FocusReason::Keyboard);
    m_search->setText(m_search->text() + append);
}

void Sidebar::paint(Painter& painter)
{
    if (colors::dark() != m_lastDark) {
        m_lastDark = colors::dark();
        if (m_search)
            m_search->setFill(colors::sidebarSearch());
    }
    const RectF rect = localRect();
    painter.fillRect(rect, colors::sidebar().resolve());
    // Crisp right divider matching Settings and File Explorer.
    painter.fillRect({rect.width - 1, 0, 1, rect.height}, colors::separator().resolve());

    // Footer separator + fallback avatar circle.
    const double footerY = rect.height - 52;
    painter.drawHorizontalLine(metrics::sidebarMargin, footerY,
                               std::max(0.0, rect.width - 2 * metrics::sidebarMargin),
                               colors::separator().resolve());
    const RectF avatar{metrics::sidebarMargin + 2, footerY + 12, 28, 28};
    painter.fillEllipse(avatar, colors::accent().resolve());
}

void Sidebar::layout()
{
    const RectF rect = localRect();
    const double width = rect.width;
    const double margin = metrics::sidebarMargin;
    const double footerHeight = 52;

    const double searchY = metrics::headerHeight + 4;
    m_search->setGeometry({margin, searchY, std::max(0.0, width - 2 * margin),
                           metrics::sidebarSearchHeight});

    const double listTop = searchY + metrics::sidebarSearchHeight + metrics::s;
    const double listHeight = std::max(0.0, rect.height - listTop - footerHeight);
    m_scroll->setGeometry({0, listTop, std::max(0.0, width - 1), listHeight});

    const double footerY = rect.height - footerHeight;
    const RectF avatar{margin + 2, footerY + 12, 28, 28};
    m_avatar->setGeometry(avatar);
    m_avatarLetter->setGeometry(avatar);
    m_user->setGeometry({margin + 38, footerY + 12, std::max(0.0, width - margin - 48), 28});
}

} // namespace store
