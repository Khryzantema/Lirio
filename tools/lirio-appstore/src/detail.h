// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "catalog.h"
#include "theme.h"
#include "widgets.h"

#include "ui/view.h"

#include <functional>
#include <string>
#include <vector>

namespace cutefish::ui {
class Label;
class TextField;
}

namespace store {

// The page of one application styled with Cutefish Settings cards: hero card,
// grouped About card, and grouped Information card with inset row separators.
class DetailView : public cutefish::ui::View
{
public:
    DetailView(const AppEntry& entry, ActionState state, IconLoader* loader,
               ActivateFn activate, CancelFn cancel, UninstallFn uninstall,
               std::function<void()> onBack,
               std::function<void(const std::string& id, const std::string& url)> onSaveUpdateUrl = {});

    void setActionState(ActionState state);
    void setProgress(int percent, std::string status);
    const std::string& appId() const { return m_entry.id; }
    bool installSystemWide() const { return m_systemWide; }

    double heightForWidth(double width) const override;
    cutefish::ui::SizeF sizeHint() const override { return {0, heightForWidth(0)}; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;

private:
    struct InfoRow
    {
        cutefish::ui::Label* key;
        cutefish::ui::Label* value;
    };

    double contentWidth(double width) const;
    double heroHeight() const;

    // A copy: the entry may be a synthetic update that stops existing when
    // the list is refreshed.
    AppEntry m_entry;
    ActionState m_state = ActionState::Get;
    std::function<void()> m_onBack;
    int m_percent = 0;
    cutefish::ui::RectF m_heroRect;
    cutefish::ui::RectF m_aboutCardRect;
    cutefish::ui::RectF m_updateCardRect;
    cutefish::ui::RectF m_infoCardRect;
    cutefish::ui::RectF m_barRect;

    PillButton* m_back;
    AppIconView* m_icon;
    cutefish::ui::Label* m_name;
    cutefish::ui::Label* m_developer;
    cutefish::ui::Label* m_summary;
    PillButton* m_cancel;
    PillButton* m_uninstall;
    PillButton* m_scopeBtn = nullptr;
    PillButton* m_action;
    bool m_systemWide = false;
    cutefish::ui::Label* m_percentLabel;
    cutefish::ui::Label* m_statusLabel;
    cutefish::ui::Label* m_about;
    std::vector<cutefish::ui::Label*> m_paragraphs;
    cutefish::ui::Label* m_information;
    std::vector<InfoRow> m_info;

    // Optional AppImage update source card (Gear Lever style).
    cutefish::ui::Label* m_updateHeading = nullptr;
    cutefish::ui::Label* m_updateSourceLabel = nullptr;
    cutefish::ui::TextField* m_updateUrlField = nullptr;
    PillButton* m_updateSaveBtn = nullptr;

    static constexpr double kTopPadding = metrics::headerHeight + metrics::m;
    static constexpr double kBackRowHeight = 32;
    static constexpr double kPadding = metrics::pageMargin;
    static constexpr double kCardPadX = metrics::cardHorizontalPadding;
    static constexpr double kCardPadY = metrics::cardVerticalPadding;
    static constexpr double kSectionGap = metrics::sectionSpacing;
    static constexpr double kLabelGap = metrics::sectionLabelSpacing;
    static constexpr double kHeadingHeight = 20;
    static constexpr double kParagraphGap = 10;
    static constexpr double kInfoRowHeight = 40;
    static constexpr double kInfoKeyWidth = 156;
    static constexpr double kActionHeight = 28;
    static constexpr double kActionWidth = 92;
    static constexpr double kIconSize = 76;
};

} // namespace store
