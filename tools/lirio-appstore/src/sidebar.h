// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/geometry.h"
#include "ui/view.h"

#include <functional>
#include <string>
#include <vector>

namespace cutefish::ui {
class ImageView;
class Label;
class ScrollView;
class SearchField;
}

namespace store {

class NavItem;

// Full-height frosted sidebar matching Cutefish Settings and File Explorer:
// top search field below window controls, scrollable grouped navigation with
// tinted 24x24 icon tiles, and user footer pinned at the bottom.
class Sidebar : public cutefish::ui::View
{
public:
    Sidebar();

    std::function<void(std::string)> onPageSelected;
    std::function<void(std::string)> onSearchChanged;

    void select(const std::string& page);
    void setUser(std::string name);
    void setUpdates(int count);
    void setOperations(int count);
    void clearSearch();
    bool searchHasFocus() const;
    bool isPointInSearch(cutefish::ui::PointF windowPos) const;
    void focusSearch();
    void focusSearchWithText(const std::string& append);

    cutefish::ui::SizeF sizeHint() const override { return {216, 0}; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;

private:
    class NavList;

    struct Entry
    {
        std::string page;
        NavItem* item;
    };

    NavItem* addItem(const std::string& page, const std::string& glyph,
                     const std::string& text, cutefish::ui::Color iconColor);

    cutefish::ui::SearchField* m_search;
    cutefish::ui::ScrollView* m_scroll;
    NavList* m_list;
    cutefish::ui::Label* m_user;
    cutefish::ui::Label* m_avatarLetter;
    cutefish::ui::ImageView* m_avatar;
    std::vector<Entry> m_entries;
    NavItem* m_operations = nullptr;
    NavItem* m_updates = nullptr;
    std::string m_selected = "discover";
    bool m_lastDark = false;
};

} // namespace store
