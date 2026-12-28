// SPDX-License-Identifier: BSD-3-Clause

#include "detail.h"

#include "appimage.h"
#include "sysupdate.h"
#include "theme.h"

#include "base/i18n.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/text_field.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace store {
namespace {

std::string friendlyLicense(const std::string& license)
{
    if (license.empty())
        return {};
    if (license.rfind("LicenseRef-proprietary", 0) == 0)
        return tr("Proprietary");
    if (license.rfind("LicenseRef-", 0) == 0) {
        const std::string rest = license.substr(11);
        const size_t equals = rest.find('=');
        return equals == std::string::npos ? rest : rest.substr(0, equals);
    }
    return license;
}

std::string joinedCategories(const std::vector<std::string>& categories)
{
    std::string out;
    size_t count = 0;
    for (const std::string& category : categories) {
        if (count == 3)
            break;
        if (!out.empty())
            out += "  ·  ";
        out += category;
        ++count;
    }
    return out;
}

} // namespace

DetailView::DetailView(const AppEntry& entry, ActionState state, IconLoader* loader,
                       ActivateFn activate, CancelFn cancel, UninstallFn uninstall,
                       std::function<void()> onBack,
                       std::function<void(const std::string& id, const std::string& url)> onSaveUpdateUrl)
    : m_entry(entry)
    , m_state(state)
    , m_onBack(std::move(onBack))
{
    setName("detail");
    setTracksHover(false);

    m_back = addChild<PillButton>();
    m_back->setText(std::string("‹  ") + tr("Back"));
    m_back->setStyle(PillButton::Style::Plain);
    m_back->setButtonWidth(76);
    m_back->setFontSize(12.5);
    m_back->onClicked = [this] {
        if (m_onBack)
            m_onBack();
    };

    m_icon = addChild<AppIconView>(kIconSize, 18);
    m_icon->setApp(entry.id, entry.name, loader);

    m_name = addChild<Label>(entry.name);
    m_name->setFontSize(22);
    m_name->setWeight(700);
    m_name->setColor(colors::text());
    m_name->setElide(Label::Elide::Right);

    m_developer = addChild<Label>(entry.developer.empty() ? tr("Unknown") : entry.developer);
    m_developer->setFontSize(12.5);
    m_developer->setColor(colors::secondary());
    m_developer->setElide(Label::Elide::Right);

    m_summary = addChild<Label>(entry.summary);
    m_summary->setFontSize(12.5);
    m_summary->setColor(colors::body());
    m_summary->setWrap(true);
    m_summary->setMaximumLineCount(2);
    m_summary->setElide(Label::Elide::Right);

    m_cancel = addChild<PillButton>();
    m_cancel->setFontSize(12);
    m_cancel->setText(tr("Cancel"));
    m_cancel->setStyle(PillButton::Style::Danger);
    m_cancel->setButtonWidth(82);
    m_cancel->setVisible(false);
    m_cancel->onClicked = [this, cancel] {
        if (cancel)
            cancel(m_entry.id);
    };

    m_uninstall = addChild<PillButton>();
    m_uninstall->setFontSize(12);
    m_uninstall->setText(tr("Uninstall"));
    m_uninstall->setStyle(PillButton::Style::Danger);
    m_uninstall->setButtonWidth(94);
    m_uninstall->setVisible(false);
    m_uninstall->onClicked = [this, uninstall] {
        if (uninstall)
            uninstall(m_entry);
    };

    m_scopeBtn = addChild<PillButton>();
    m_scopeBtn->setFontSize(11.5);
    m_scopeBtn->setText(tr("Just me"));
    m_scopeBtn->setStyle(PillButton::Style::Tinted);
    m_scopeBtn->setButtonWidth(128);
    m_scopeBtn->setVisible(false);
    m_scopeBtn->onClicked = [this] {
        m_systemWide = !m_systemWide;
        m_scopeBtn->setText(m_systemWide ? tr("All users") : tr("Just me"));
        requestLayout();
    };

    m_action = addChild<PillButton>();
    m_action->setFontSize(12.5);
    m_action->setButtonWidth(kActionWidth);
    m_action->onClicked = [this, activate] {
        if (m_state == ActionState::Installing || m_state == ActionState::Updating
            || m_state == ActionState::Uninstalling)
            return;
        if (activate)
            activate(m_entry);
    };

    m_percentLabel = addChild<Label>();
    m_percentLabel->setFontSize(11.5);
    m_percentLabel->setWeight(600);
    m_percentLabel->setColor(colors::text());
    m_percentLabel->setTextAlignment(Label::TextAlignment::Right);
    m_percentLabel->setVerticallyCentered(true);
    m_percentLabel->setVisible(false);

    m_statusLabel = addChild<Label>();
    m_statusLabel->setFontSize(11.5);
    m_statusLabel->setColor(colors::secondary());
    m_statusLabel->setElide(Label::Elide::Right);
    m_statusLabel->setVisible(false);

    m_about = addChild<Label>(tr("About"));
    m_about->setFontSize(13.5);
    m_about->setWeight(600);
    m_about->setColor(colors::headerTitle());

    const std::string description =
        entry.description.empty() ? std::string(tr("No description available.")) : std::string();
    if (!description.empty()) {
        m_paragraphs.push_back(addChild<Label>(description));
    } else {
        for (const std::string& paragraph : entry.description) {
            m_paragraphs.push_back(addChild<Label>(paragraph));
        }
    }
    for (Label* paragraph : m_paragraphs) {
        paragraph->setFontSize(13);
        paragraph->setColor(colors::body());
        paragraph->setWrap(true);
        paragraph->setElide(Label::Elide::None);
    }

    m_information = addChild<Label>(tr("Information"));
    m_information->setFontSize(13.5);
    m_information->setWeight(600);
    m_information->setColor(colors::headerTitle());

    auto addInfo = [this](const std::string& key, const std::string& value) {
        if (value.empty())
            return;
        InfoRow row;
        row.key = addChild<Label>(key);
        row.key->setFontSize(12.5);
        row.key->setColor(colors::secondary());
        row.key->setVerticallyCentered(true);
        row.value = addChild<Label>(value);
        row.value->setFontSize(12.5);
        row.value->setColor(colors::text());
        row.value->setTextAlignment(Label::TextAlignment::Right);
        row.value->setVerticallyCentered(true);
        row.value->setElide(Label::Elide::Right);
        m_info.push_back(row);
    };

    addInfo(tr("Developer"), entry.developer);
    addInfo(tr("Category"), joinedCategories(entry.categories));
    addInfo(tr("License"), friendlyLicense(entry.license));
    addInfo(tr("Identifier"), entry.id);

    if (appimage::isAppImageId(entry.id)) {
        auto meta = appimage::findById(entry.id);
        m_updateHeading = addChild<Label>(tr("AppImage Updates"));
        m_updateHeading->setFontSize(13.5);
        m_updateHeading->setWeight(600);
        m_updateHeading->setColor(colors::headerTitle());

        const std::string srcLabel = meta
            ? appimage::effectiveUpdateSourceLabel(*meta)
            : std::string(tr("Not configured"));
        m_updateSourceLabel = addChild<Label>(
            format(tr("Current source: {source}"), {{"source", srcLabel}}));
        m_updateSourceLabel->setFontSize(12);
        m_updateSourceLabel->setColor(colors::secondary());
        m_updateSourceLabel->setElide(Label::Elide::Right);

        m_updateUrlField = addChild<TextField>(meta ? meta->updateUrl : std::string{});
        m_updateUrlField->setPlaceholder(tr("GitHub/GitLab/Codeberg URL or direct link (use * for version)"));
        m_updateUrlField->setFontSize(12);

        m_updateSaveBtn = addChild<PillButton>();
        m_updateSaveBtn->setText(tr("Save"));
        m_updateSaveBtn->setStyle(PillButton::Style::Tinted);
        m_updateSaveBtn->setButtonWidth(78);
        m_updateSaveBtn->setFontSize(12);

        auto saveAction = [this, onSaveUpdateUrl]() {
            if (!m_updateUrlField)
                return;
            const std::string url = m_updateUrlField->text();
            if (onSaveUpdateUrl)
                onSaveUpdateUrl(m_entry.id, url);
            if (auto updated = appimage::findById(m_entry.id)) {
                m_updateSourceLabel->setText(format(
                    tr("Current source: {source}"),
                    {{"source", appimage::effectiveUpdateSourceLabel(*updated)}}));
            }
        };
        m_updateSaveBtn->onClicked = saveAction;
        m_updateUrlField->onAccepted = saveAction;
    }

    setActionState(state);
}

void DetailView::setActionState(ActionState state)
{
    m_state = state;
    const bool busy = (state == ActionState::Installing || state == ActionState::Updating
                       || state == ActionState::Uninstalling);
    m_cancel->setVisible(busy);
    m_uninstall->setVisible(state == ActionState::Installed
                            && m_entry.id != sysupdate::kSystemUpdateId);
    if (m_scopeBtn) {
        const bool canChooseScope = (state == ActionState::Get || state == ActionState::Failed)
                && !appimage::isAppImageId(m_entry.id)
                && m_entry.id != sysupdate::kSystemUpdateId;
        m_scopeBtn->setVisible(canChooseScope);
    }
    m_percentLabel->setVisible(busy);
    m_statusLabel->setVisible(busy);

    switch (state) {
    case ActionState::Get:
        m_action->setText(tr("Get"));
        m_action->setStyle(PillButton::Style::Filled);
        m_action->setInteractive(true);
        m_action->setButtonWidth(kActionWidth);
        break;
    case ActionState::Update:
        m_action->setText(tr("Update"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(kActionWidth);
        break;
    case ActionState::Updating:
        m_action->setText(tr("Updating…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(114);
        break;
    case ActionState::Installed:
        m_action->setText(tr("Open"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(kActionWidth);
        break;
    case ActionState::Installing:
        m_action->setText(tr("Installing…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(114);
        break;
    case ActionState::Uninstalling:
        m_action->setText(tr("Removing…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(114);
        break;
    case ActionState::Reboot:
        m_action->setText(tr("Restart"));
        m_action->setStyle(PillButton::Style::Filled);
        m_action->setInteractive(true);
        m_action->setButtonWidth(98);
        break;
    case ActionState::Failed:
        m_action->setText(tr("Try again"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(116);
        break;
    }
    requestLayout();
    requestPaint();
}

void DetailView::setProgress(int percent, std::string status)
{
    m_percent = std::clamp(percent, 0, 100);
    m_percentLabel->setText(std::to_string(m_percent) + "%");
    m_statusLabel->setText(status.empty() ? std::string(tr("Preparing…")) : std::move(status));
    requestPaint();
}

double DetailView::contentWidth(double width) const
{
    return std::max(200.0, width - 2 * kPadding);
}

double DetailView::heroHeight() const
{
    const bool busy = (m_state == ActionState::Installing || m_state == ActionState::Updating
                       || m_state == ActionState::Uninstalling);
    return busy ? 142.0 : 112.0;
}

double DetailView::heightForWidth(double width) const
{
    const double cardW = contentWidth(width);
    const double textW = std::max(120.0, cardW - 2 * kCardPadX);

    double y = kTopPadding + kBackRowHeight + heroHeight() + kSectionGap;

    // About section + card.
    y += kHeadingHeight + kLabelGap;
    double aboutBodyH = 2 * kCardPadY;
    for (size_t i = 0; i < m_paragraphs.size(); ++i) {
        aboutBodyH += m_paragraphs[i]->heightForWidth(textW);
        if (i + 1 < m_paragraphs.size())
            aboutBodyH += kParagraphGap;
    }
    y += aboutBodyH;

    // AppImage update source card (Gear Lever style).
    if (m_updateHeading) {
        y += kSectionGap + kHeadingHeight + kLabelGap;
        y += 88.0;
    }

    // Information section + grouped card.
    if (!m_info.empty()) {
        y += kSectionGap + kHeadingHeight + kLabelGap;
        y += kInfoRowHeight * double(m_info.size());
    }

    return y + kPadding;
}

void DetailView::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    const Color cardBg = colors::card().resolve();
    const Color sep = colors::separator().resolve();

    if (m_heroRect.width > 0)
        painter.fillRoundedRect(m_heroRect, theme.bigRadius, cardBg);

    if (m_aboutCardRect.width > 0)
        painter.fillRoundedRect(m_aboutCardRect, theme.bigRadius, cardBg);

    if (m_updateCardRect.width > 0)
        painter.fillRoundedRect(m_updateCardRect, theme.bigRadius, cardBg);

    if (m_infoCardRect.width > 0 && !m_info.empty()) {
        painter.fillRoundedRect(m_infoCardRect, theme.bigRadius, cardBg);
        for (size_t i = 1; i < m_info.size(); ++i) {
            const double sepY = m_infoCardRect.y + kInfoRowHeight * double(i);
            painter.drawHorizontalLine(m_infoCardRect.x + kCardPadX, sepY,
                                       std::max(0.0, m_infoCardRect.width - 2 * kCardPadX), sep);
        }
    }

    const bool busy = (m_state == ActionState::Installing || m_state == ActionState::Updating
                       || m_state == ActionState::Uninstalling);
    if (busy && m_barRect.width > 0) {
        const double radius = m_barRect.height / 2;
        painter.fillRoundedRect(m_barRect, radius, colors::tint().resolve());
        if (m_percent > 0) {
            const double fillW = std::max(m_barRect.height, m_barRect.width * (m_percent / 100.0));
            const RectF fill{m_barRect.x, m_barRect.y, std::min(m_barRect.width, fillW), m_barRect.height};
            painter.fillRoundedRect(fill, radius, colors::accent().resolve());
        }
    }
}

void DetailView::layout()
{
    const RectF rect = localRect();
    const double cardW = contentWidth(rect.width);
    const double textW = std::max(120.0, cardW - 2 * kCardPadX);

    // Back link + Hero card.
    m_back->setGeometry({kPadding - 6, kTopPadding - 2, 76, 26});
    const double hH = heroHeight();
    m_heroRect = {kPadding, kTopPadding + kBackRowHeight, cardW, hH};

    const double iconX = m_heroRect.x + kCardPadX;
    const double iconY = m_heroRect.y + (112.0 - kIconSize) / 2.0;
    m_icon->setGeometry({iconX, iconY, kIconSize, kIconSize});

    const SizeF action = m_action->sizeHint();
    PillButton* secondaryBtn = m_cancel->isVisible()                     ? m_cancel
                               : m_uninstall->isVisible()                ? m_uninstall
                               : (m_scopeBtn && m_scopeBtn->isVisible()) ? m_scopeBtn
                                                                         : nullptr;
    const double secondaryW = secondaryBtn ? secondaryBtn->sizeHint().width + 8 : 0;

    const double textLeft = iconX + kIconSize + 16;
    const double actionLeft =
        std::max(textLeft + 80, m_heroRect.x + m_heroRect.width - kCardPadX - action.width);
    const double leftMostBtn = actionLeft - secondaryW;
    const double nameWidth = std::max(80.0, leftMostBtn - textLeft - 14);

    m_name->setGeometry({textLeft, m_heroRect.y + 18, nameWidth, 28});
    m_developer->setGeometry({textLeft, m_heroRect.y + 47, nameWidth, 18});

    const double btnY = m_heroRect.y + 22;
    m_action->setGeometry({actionLeft, btnY, action.width, kActionHeight});
    if (secondaryBtn) {
        const SizeF sec = secondaryBtn->sizeHint();
        secondaryBtn->setGeometry({actionLeft - 8 - sec.width, btnY, sec.width, kActionHeight});
    }

    const bool busy = (m_state == ActionState::Installing || m_state == ActionState::Updating
                       || m_state == ActionState::Uninstalling);
    if (busy) {
        m_summary->setGeometry({textLeft, m_heroRect.y + 67, nameWidth, 18});
        const double progressW =
            std::max(120.0, m_heroRect.x + m_heroRect.width - kCardPadX - textLeft);
        const double pctWidth = 40;
        const double barWidth = std::max(40.0, progressW - pctWidth - 8);
        m_barRect = {textLeft, m_heroRect.y + 98, barWidth, 6};
        m_percentLabel->setGeometry({textLeft + barWidth + 8, m_heroRect.y + 92, pctWidth, 18});
        m_statusLabel->setGeometry({textLeft, m_heroRect.y + 112, progressW, 18});
    } else {
        m_barRect = {};
        m_summary->setGeometry({textLeft, m_heroRect.y + 68, nameWidth,
                                std::min(36.0, m_summary->heightForWidth(nameWidth))});
    }

    // About section + card.
    double y = m_heroRect.y + m_heroRect.height + kSectionGap;
    m_about->setGeometry({kPadding + kCardPadX, y, textW, kHeadingHeight});
    y += kHeadingHeight + kLabelGap;

    const double aboutCardTop = y;
    y += kCardPadY;
    for (size_t i = 0; i < m_paragraphs.size(); ++i) {
        const double h = m_paragraphs[i]->heightForWidth(textW);
        m_paragraphs[i]->setGeometry({kPadding + kCardPadX, y, textW, h});
        y += h;
        if (i + 1 < m_paragraphs.size())
            y += kParagraphGap;
    }
    y += kCardPadY;
    m_aboutCardRect = {kPadding, aboutCardTop, cardW, y - aboutCardTop};

    // AppImage update source card.
    if (m_updateHeading) {
        y += kSectionGap;
        m_updateHeading->setGeometry({kPadding + kCardPadX, y, textW, kHeadingHeight});
        y += kHeadingHeight + kLabelGap;

        const double updTop = y;
        m_updateSourceLabel->setGeometry({kPadding + kCardPadX, updTop + 14, textW, 18});
        const double saveW = 78.0;
        const double fieldW = std::max(120.0, textW - saveW - 10.0);
        m_updateUrlField->setGeometry({kPadding + kCardPadX, updTop + 42, fieldW, 30});
        m_updateSaveBtn->setGeometry({kPadding + kCardPadX + fieldW + 10.0, updTop + 43, saveW, 28});
        y = updTop + 88.0;
        m_updateCardRect = {kPadding, updTop, cardW, 88.0};
    } else {
        m_updateCardRect = {};
    }

    // Information section + grouped card.
    if (!m_info.empty()) {
        y += kSectionGap;
        m_information->setGeometry({kPadding + kCardPadX, y, textW, kHeadingHeight});
        y += kHeadingHeight + kLabelGap;

        const double infoTop = y;
        for (InfoRow& row : m_info) {
            row.key->setGeometry({kPadding + kCardPadX, y, kInfoKeyWidth, kInfoRowHeight});
            row.value->setGeometry({kPadding + kCardPadX + kInfoKeyWidth, y,
                                    std::max(0.0, textW - kInfoKeyWidth), kInfoRowHeight});
            y += kInfoRowHeight;
        }
        m_infoCardRect = {kPadding, infoTop, cardW, y - infoTop};
    } else {
        m_infoCardRect = {};
    }
}

} // namespace store
