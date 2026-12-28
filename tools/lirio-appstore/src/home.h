// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "theme.h"
#include "widgets.h"

#include "ui/view.h"

#include <functional>
#include <string>
#include <vector>

namespace store {

struct HomeSection
{
    std::string title;
    std::vector<const AppEntry*> apps;
    // The page this shelf title opens, e.g. "category:games".
    std::string page;
};

// The discover page: shelves of Settings-style application cards scrolling
// smoothly beneath the floating window header.
class HomeView : public cutefish::ui::View
{
public:
    HomeView(std::vector<HomeSection> sections, IconLoader* loader, StateFn state,
             ActivateFn activate, CancelFn cancel, OpenFn open,
             std::function<void(std::string)> openPage);

    void refreshStates(const StateFn& state);

    double heightForWidth(double width) const override;
    cutefish::ui::SizeF sizeHint() const override { return {0, heightForWidth(0)}; }

protected:
    void layout() override;

private:
    struct Shelf
    {
        SectionHeader* title;
        std::vector<AppCard*> cards;
    };

    int columnsFor(double width) const;

    std::vector<Shelf> m_shelves;
    static constexpr double kTopPadding = metrics::headerHeight + metrics::m;
    static constexpr double kPadding = metrics::pageMargin;
    static constexpr double kHeaderHeight = 28;
    static constexpr double kCardHeight = 98;
    static constexpr double kGap = metrics::m;
    static constexpr double kShelfGap = metrics::sectionSpacing;
};

} // namespace store
