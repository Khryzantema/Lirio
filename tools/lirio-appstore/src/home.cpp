// SPDX-License-Identifier: BSD-3-Clause

#include "home.h"

#include <algorithm>
#include <cmath>

using namespace cutefish::ui;

namespace store {

HomeView::HomeView(std::vector<HomeSection> sections, IconLoader* loader, StateFn state,
                   ActivateFn activate, CancelFn cancel, OpenFn open,
                   std::function<void(std::string)> openPage)
{
    setName("home");

    for (HomeSection& section : sections) {
        Shelf shelf;
        shelf.title = addChild<SectionHeader>(section.title);
        const std::string page = section.page;
        shelf.title->onClicked = [openPage, page] {
            if (openPage && !page.empty())
                openPage(page);
        };
        for (const AppEntry* entry : section.apps) {
            AppCard* card = addChild<AppCard>();
            card->setApp(*entry, state(entry->id), loader, activate);
            card->setCancel(cancel);
            card->setOpen(open);
            shelf.cards.push_back(card);
        }
        m_shelves.push_back(std::move(shelf));
    }
}

void HomeView::refreshStates(const StateFn& state)
{
    for (Shelf& shelf : m_shelves) {
        for (AppCard* card : shelf.cards)
            card->setActionState(state(card->appId()));
    }
}

int HomeView::columnsFor(double width) const
{
    const double inside = width - 2 * kPadding;
    return std::clamp(int(inside / 180), 2, 5);
}

double HomeView::heightForWidth(double width) const
{
    double y = kTopPadding;
    for (size_t i = 0; i < m_shelves.size(); ++i)
        y += kHeaderHeight + kCardHeight + (i + 1 < m_shelves.size() ? kShelfGap : 0);
    return y + kPadding;
}

void HomeView::layout()
{
    const RectF rect = localRect();
    const int columns = columnsFor(rect.width);
    const double inside = std::max(0.0, rect.width - 2 * kPadding);
    const double cardWidth = std::max(80.0, (inside - (columns - 1) * kGap) / columns);

    double y = kTopPadding;
    for (Shelf& shelf : m_shelves) {
        shelf.title->setGeometry({kPadding + 4, y, std::max(0.0, inside - 4), 22});
        y += kHeaderHeight;
        for (size_t i = 0; i < shelf.cards.size(); ++i) {
            AppCard* card = shelf.cards[i];
            const bool visible = int(i) < columns;
            card->setVisible(visible);
            if (!visible)
                continue;
            card->setGeometry({kPadding + i * (cardWidth + kGap), y, cardWidth, kCardHeight});
        }
        y += kCardHeight + kShelfGap;
    }
}

} // namespace store
