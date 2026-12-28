// SPDX-License-Identifier: BSD-3-Clause

#include "widgets.h"

#include "flatpak.h"
#include "theme.h"

#include "base/i18n.h"
#include "ui/event.h"
#include "ui/icon.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>

using namespace cutefish::ui;
using cutefish::i18n::tr;

namespace store {

std::string firstCharacter(const std::string& text)
{
    if (text.empty())
        return "?";
    const unsigned char lead = static_cast<unsigned char>(text[0]);
    size_t length = 1;
    if ((lead & 0xE0) == 0xC0)
        length = 2;
    else if ((lead & 0xF0) == 0xE0)
        length = 3;
    else if ((lead & 0xF8) == 0xF0)
        length = 4;
    return text.substr(0, std::min(length, text.size()));
}

NavItem::NavItem(std::string glyph, std::string text, Color iconColor, double height)
    : m_glyph(std::move(glyph))
    , m_text(std::move(text))
    , m_iconColor(iconColor)
    , m_height(height)
{
    setTracksHover(true);
    m_icon = addChild<Icon>(m_glyph, 15);
    m_icon->setColor(Color::rgb(0xFFFFFF));
    m_label = addChild<Label>(m_text);
    m_label->setFontSize(12);
    m_label->setWeight(500);
    m_label->setVerticallyCentered(true);
    m_label->setElide(Label::Elide::Right);
    m_label->setColor(colors::text());
    m_badgeLabel = addChild<Label>();
    m_badgeLabel->setFontSize(10);
    m_badgeLabel->setWeight(600);
    m_badgeLabel->setTextAlignment(Label::TextAlignment::Center);
    m_badgeLabel->setVerticallyCentered(true);
    m_badgeLabel->setColor(colors::onAccent());
    m_badgeLabel->setVisible(false);
}

void NavItem::setSelected(bool selected)
{
    if (m_selected == selected)
        return;
    m_selected = selected;
    m_label->setWeight(selected ? 600 : 500);
    m_label->setColor(selected ? colors::accent() : colors::text());
    requestPaint();
}

void NavItem::setBadge(int count)
{
    m_badge = count;
    m_badgeLabel->setText(std::to_string(count));
    m_badgeLabel->setVisible(count > 0);
    requestLayout();
    requestPaint();
}

void NavItem::setText(std::string text)
{
    m_text = std::move(text);
    m_label->setText(m_text);
    requestLayout();
}

void NavItem::retranslate()
{
    m_label->setText(m_text);
}

void NavItem::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    const RectF rect = localRect();
    const double radius = theme.mediumRadius;

    if (m_pressed) {
        painter.fillRoundedRect(rect, radius, colors::pressed().resolve());
    } else if (m_selected) {
        painter.fillRoundedRect(rect, radius, colors::selected().resolve());
    } else if (isHovered()) {
        painter.fillRoundedRect(rect, radius, colors::hover().resolve());
    }

    // Settings-style 24x24 tinted rounded icon tile with vertical gradient.
    const double tile = metrics::sidebarIconTile;
    const double pad = (rect.height - tile) / 2.0;
    const RectF tileRect{pad, pad, tile, tile};
    painter.fillRoundedRect(
        tileRect, 6,
        LinearGradient::vertical(tileRect, m_iconColor.lighter(1.15), m_iconColor),
        themeCorners());

    if (m_badge > 0) {
        const double badgeW = m_badge >= 10 ? 22.0 : 18.0;
        const RectF badge{rect.width - badgeW - 8, (rect.height - 16) / 2, badgeW, 16};
        painter.fillRoundedRect(badge, 8, colors::accent().resolve());
    }
}

void NavItem::layout()
{
    const RectF rect = localRect();
    const double tile = metrics::sidebarIconTile;
    const double pad = (rect.height - tile) / 2.0;
    const double glyph = 15.0;
    m_icon->setGeometry({pad + (tile - glyph) / 2.0, pad + (tile - glyph) / 2.0, glyph, glyph});

    const double labelX = pad + tile + metrics::s;
    const double badgeW = m_badge >= 10 ? 22.0 : 18.0;
    const double rightReserve = m_badge > 0 ? (badgeW + 14.0) : 8.0;
    const double labelWidth = std::max(0.0, rect.width - labelX - rightReserve);
    m_label->setGeometry({labelX, 0, labelWidth, rect.height});

    if (m_badge > 0) {
        m_badgeLabel->setGeometry({rect.width - badgeW - 8, (rect.height - 16) / 2, badgeW, 16});
    }
}

void NavItem::hoverChanged()
{
    requestPaint();
}

void NavItem::pointerPress(const PointerEvent& event)
{
    if (event.button == MouseButton::Left) {
        m_pressed = true;
        requestPaint();
    }
}

void NavItem::pointerRelease(const PointerEvent& event)
{
    const bool wasPressed = m_pressed;
    m_pressed = false;
    requestPaint();
    if (wasPressed && localRect().contains(event.position) && onClicked)
        onClicked();
}

SectionHeader::SectionHeader(std::string text)
    : m_text(std::move(text))
{
    setTracksHover(true);
    m_label = addChild<Label>(m_text + "  \u203a");
    m_label->setFontSize(14);
    m_label->setWeight(600);
    m_label->setVerticallyCentered(true);
    m_label->setColor(colors::headerTitle());
    m_label->setElide(Label::Elide::Right);
}

void SectionHeader::setText(std::string text)
{
    m_text = std::move(text);
    m_label->setText(m_text + "  \u203a");
}

void SectionHeader::paint(Painter&)
{
}

void SectionHeader::layout()
{
    m_label->setGeometry(localRect());
}

void SectionHeader::hoverChanged()
{
    m_label->setColor(isHovered() ? colors::accent() : colors::headerTitle());
}

void SectionHeader::pointerPress(const PointerEvent& event)
{
    if (event.button == MouseButton::Left)
        m_pressed = true;
}

void SectionHeader::pointerRelease(const PointerEvent& event)
{
    const bool wasPressed = m_pressed;
    m_pressed = false;
    if (wasPressed && localRect().contains(event.position) && onClicked)
        onClicked();
}

PillButton::PillButton()
{
    setTracksHover(true);
    m_label = addChild<Label>();
    m_label->setTextAlignment(Label::TextAlignment::Center);
    m_label->setVerticallyCentered(true);
    m_label->setWeight(600);
    m_label->setFontSize(12);
    m_label->setColor(colors::text());
}

void PillButton::setText(std::string text)
{
    m_text = std::move(text);
    m_label->setText(m_text);
}

void PillButton::setStyle(Style style)
{
    m_style = style;
    updateLabelColor();
    requestPaint();
}

void PillButton::setFontWeight(int weight)
{
    m_label->setWeight(weight);
}

void PillButton::setButtonWidth(double width)
{
    m_width = width;
    requestLayout();
}

void PillButton::setInteractive(bool interactive)
{
    m_interactive = interactive;
    updateLabelColor();
    requestPaint();
}

void PillButton::updateLabelColor()
{
    if (!m_interactive)
        m_label->setColor(colors::tertiary());
    else if (m_style == Style::Filled)
        m_label->setColor(colors::onAccent());
    else if (m_style == Style::Danger)
        m_label->setColor(colors::danger());
    else if (m_style == Style::Tinted)
        m_label->setColor(colors::text());
    else
        m_label->setColor(colors::accent());
}

void PillButton::setFontSize(double size)
{
    m_label->setFontSize(size);
}

void PillButton::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    const RectF rect = localRect();
    const double radius = std::min(theme.mediumRadius, rect.height / 2.0);

    if (m_style == Style::Filled) {
        const Color base = colors::accent().resolve();
        painter.fillRoundedRect(rect, radius,
                                isHovered() && m_interactive ? base.lighter(1.06) : base);
    } else if (m_style == Style::Tinted) {
        const Color fill = isHovered() && m_interactive
                               ? colors::standardButtonHover().resolve()
                               : colors::standardButton().resolve();
        painter.fillRoundedRect(rect, radius, fill);
        painter.strokeRoundedRect(rect, radius, colors::standardButtonBorder().resolve(), 1);
    } else if (m_style == Style::Danger) {
        const Color fill = isHovered() && m_interactive
                               ? colors::dangerTintHover().resolve()
                               : colors::dangerTint().resolve();
        painter.fillRoundedRect(rect, radius, fill);
    } else if (isHovered() && m_interactive) {
        painter.fillRoundedRect(rect, radius, colors::hover().resolve());
    }

    if (m_pressed)
        painter.fillRoundedRect(rect, radius, Color::rgb(0x000000).withAlpha(0.10));
}

void PillButton::layout()
{
    m_label->setGeometry(localRect());
}

void PillButton::hoverChanged()
{
    requestPaint();
}

void PillButton::pointerPress(const PointerEvent& event)
{
    if (event.button != MouseButton::Left || !m_interactive)
        return;
    m_pressed = true;
    requestPaint();
}

void PillButton::pointerRelease(const PointerEvent& event)
{
    if (!m_pressed)
        return;
    m_pressed = false;
    requestPaint();
    if (m_interactive && localRect().contains(event.position) && onClicked)
        onClicked();
}

AppIconView::AppIconView(double size, double radius)
    : m_size(size)
    , m_radius(radius)
{
    m_letter = addChild<Label>();
    m_letter->setTextAlignment(Label::TextAlignment::Center);
    m_letter->setVerticallyCentered(true);
    m_letter->setWeight(600);
    m_letter->setFontSize(std::round(size * 0.40));
    m_letter->setColor(colors::secondary());

    m_image = addChild<ImageView>();
    m_image->setFillMode(ImageView::FillMode::PreserveAspectFit);
    m_image->setCornerRadius(radius);
    m_image->setVisible(false);
}

AppIconView::~AppIconView()
{
    *m_alive = false;
    if (m_loader && m_token)
        m_loader->cancel(m_token);
}

void AppIconView::setApp(const std::string& appId, const std::string& appName, IconLoader* loader)
{
    if (m_loader && m_token)
        m_loader->cancel(m_token);
    m_token = 0;
    m_loader = loader;
    m_appId = appId;
    m_letter->setText(firstCharacter(appName));
    m_image->setSource({});
    m_image->setVisible(false);
    m_letter->setVisible(true);

    if (!loader || appId.empty())
        return;

    const std::shared_ptr<bool> alive = m_alive;
    m_token = loader->request(appId, [this, alive](std::string path) {
        if (!*alive || path.empty())
            return;
        m_image->setSource(std::move(path));
        m_image->setVisible(true);
        m_letter->setVisible(false);
    });
}

void AppIconView::paint(Painter& painter)
{
    painter.fillRoundedRect(localRect(), m_radius, colors::tint().resolve());
}

void AppIconView::layout()
{
    m_letter->setGeometry(localRect());
    m_image->setGeometry(localRect());
}

AppCard::AppCard()
{
    setTracksHover(true);
    m_icon = addChild<AppIconView>(46, 11);
    m_name = addChild<Label>();
    m_name->setFontSize(13);
    m_name->setWeight(600);
    m_name->setColor(colors::text());
    m_name->setElide(Label::Elide::Right);
    m_subtitle = addChild<Label>();
    m_subtitle->setFontSize(11.5);
    m_subtitle->setColor(colors::secondary());
    m_subtitle->setElide(Label::Elide::Right);
    m_cancel = addChild<PillButton>();
    m_cancel->setFontSize(11);
    m_cancel->setText(tr("Cancel"));
    m_cancel->setStyle(PillButton::Style::Danger);
    m_cancel->setButtonWidth(62);
    m_cancel->setVisible(false);
    m_cancel->onClicked = [this] {
        if (m_cancelFn && !m_id.empty())
            m_cancelFn(m_id);
    };
    m_action = addChild<PillButton>();
    m_action->setFontSize(11);
}

void AppCard::setApp(const AppEntry& entry, ActionState state, IconLoader* loader,
                     ActivateFn activate)
{
    m_id = entry.id;
    m_entry = &entry;
    m_activate = std::move(activate);
    m_name->setText(entry.name);
    m_subtitle->setText(entry.summary);
    m_icon->setApp(entry.id, entry.name, loader);
    m_action->onClicked = [this] {
        if (m_state == ActionState::Installing || m_state == ActionState::Updating
            || m_state == ActionState::Uninstalling)
            return;
        if (m_activate && m_entry)
            m_activate(*m_entry);
    };
    setActionState(state);
}

void AppCard::setActionState(ActionState state)
{
    m_state = state;
    const bool busy = (state == ActionState::Installing || state == ActionState::Updating
                       || state == ActionState::Uninstalling);
    m_cancel->setVisible(busy);
    switch (state) {
    case ActionState::Get:
        m_action->setText(tr("Get"));
        m_action->setStyle(PillButton::Style::Filled);
        m_action->setInteractive(true);
        m_action->setButtonWidth(60);
        break;
    case ActionState::Update:
        m_action->setText(tr("Update"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(72);
        break;
    case ActionState::Updating:
        m_action->setText(tr("Updating…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(88);
        break;
    case ActionState::Installed:
        m_action->setText(tr("Open"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(60);
        break;
    case ActionState::Installing:
        m_action->setText(tr("Installing…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(82);
        break;
    case ActionState::Uninstalling:
        m_action->setText(tr("Removing…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(86);
        break;
    case ActionState::Reboot:
        m_action->setText(tr("Restart"));
        m_action->setStyle(PillButton::Style::Filled);
        m_action->setInteractive(true);
        m_action->setButtonWidth(78);
        break;
    case ActionState::Failed:
        m_action->setText(tr("Try again"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(96);
        break;
    }
    requestLayout();
}

void AppCard::setCancel(CancelFn cancel)
{
    m_cancelFn = std::move(cancel);
}

void AppCard::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    const RectF rect = localRect();
    painter.fillRoundedRect(rect, theme.bigRadius,
                            isHovered() ? colors::cardHover().resolve()
                                        : colors::card().resolve());
}

void AppCard::layout()
{
    const RectF rect = localRect();
    const double textLeft = 72;
    const double textWidth = std::max(24.0, rect.width - textLeft - 14);
    m_icon->setGeometry({14, 14, 46, 46});
    m_name->setGeometry({textLeft, 15, textWidth, 18});
    m_subtitle->setGeometry({textLeft, 34, textWidth, 16});
    const SizeF action = m_action->sizeHint();
    const double actionX = rect.width - 14 - action.width;
    const double actionY = rect.height - 8 - action.height;
    m_action->setGeometry({actionX, actionY, action.width, action.height});
    if (m_cancel->isVisible()) {
        const SizeF cancel = m_cancel->sizeHint();
        const double cancelW = std::min(cancel.width, std::max(44.0, actionX - 20));
        m_cancel->setGeometry({actionX - 6 - cancelW, actionY, cancelW, action.height});
    }
}

void AppCard::setOpen(OpenFn open)
{
    m_open = std::move(open);
}

void AppCard::hoverChanged()
{
    requestPaint();
}

void AppCard::pointerPress(const PointerEvent& event)
{
    if (event.button == MouseButton::Left)
        m_pressed = true;
}

void AppCard::pointerRelease(const PointerEvent& event)
{
    const bool wasPressed = m_pressed;
    m_pressed = false;
    if (wasPressed && localRect().contains(event.position) && m_open && m_entry)
        m_open(*m_entry);
}

AppRow::AppRow()
{
    setTracksHover(true);
    m_icon = addChild<AppIconView>(46, 11);
    m_name = addChild<Label>();
    m_name->setFontSize(13.5);
    m_name->setWeight(600);
    m_name->setColor(colors::text());
    m_name->setElide(Label::Elide::Right);
    m_summary = addChild<Label>();
    m_summary->setFontSize(11.5);
    m_summary->setColor(colors::secondary());
    m_summary->setElide(Label::Elide::Right);
    m_meta = addChild<Label>();
    m_meta->setFontSize(10.5);
    m_meta->setColor(colors::tertiary());
    m_meta->setElide(Label::Elide::Right);
    m_percentLabel = addChild<Label>();
    m_percentLabel->setFontSize(11.5);
    m_percentLabel->setWeight(600);
    m_percentLabel->setColor(colors::text());
    m_percentLabel->setTextAlignment(Label::TextAlignment::Right);
    m_percentLabel->setVerticallyCentered(true);
    m_percentLabel->setVisible(false);
    m_cancel = addChild<PillButton>();
    m_cancel->setFontSize(11.5);
    m_cancel->setText(tr("Cancel"));
    m_cancel->setStyle(PillButton::Style::Danger);
    m_cancel->setButtonWidth(74);
    m_cancel->setVisible(false);
    m_cancel->onClicked = [this] {
        if (m_cancelFn && !m_id.empty())
            m_cancelFn(m_id);
    };
    m_uninstall = addChild<PillButton>();
    m_uninstall->setFontSize(11.5);
    m_uninstall->setText(tr("Uninstall"));
    m_uninstall->setStyle(PillButton::Style::Danger);
    m_uninstall->setButtonWidth(88);
    m_uninstall->setVisible(false);
    m_uninstall->onClicked = [this] {
        if (m_uninstallFn && m_entry)
            m_uninstallFn(*m_entry);
    };
    m_action = addChild<PillButton>();
    m_action->setFontSize(11.5);
}

void AppRow::setApp(const AppEntry& entry, ActionState state, IconLoader* loader,
                    ActivateFn activate)
{
    m_id = entry.id;
    m_entry = &entry;
    m_activate = std::move(activate);
    m_name->setText(entry.name);
    m_summary->setText(entry.summary);
    std::string meta = entry.developer;
    if (!entry.categories.empty()) {
        if (!meta.empty())
            meta += "  •  ";
        meta += entry.categories.front();
    }
    m_meta->setText(meta);
    m_icon->setApp(entry.id, entry.name, loader);
    m_action->onClicked = [this] {
        if (m_state == ActionState::Installing || m_state == ActionState::Updating
            || m_state == ActionState::Uninstalling)
            return;
        if (m_activate && m_entry)
            m_activate(*m_entry);
    };
    setOperationProgress(false);
    setActionState(state);
}

void AppRow::setActionState(ActionState state)
{
    m_state = state;
    const bool busy = (state == ActionState::Installing || state == ActionState::Updating
                       || state == ActionState::Uninstalling);
    m_cancel->setVisible(busy);
    m_uninstall->setVisible(state == ActionState::Installed && static_cast<bool>(m_uninstallFn));
    switch (state) {
    case ActionState::Get:
        m_action->setText(tr("Get"));
        m_action->setStyle(PillButton::Style::Filled);
        m_action->setInteractive(true);
        m_action->setButtonWidth(72);
        break;
    case ActionState::Update:
        m_action->setText(tr("Update"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(82);
        break;
    case ActionState::Updating:
        m_action->setText(tr("Updating…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(104);
        break;
    case ActionState::Installed:
        m_action->setText(tr("Open"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(72);
        break;
    case ActionState::Installing:
        m_action->setText(tr("Installing…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(96);
        break;
    case ActionState::Uninstalling:
        m_action->setText(tr("Removing…"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(false);
        m_action->setButtonWidth(96);
        break;
    case ActionState::Reboot:
        m_action->setText(tr("Restart"));
        m_action->setStyle(PillButton::Style::Filled);
        m_action->setInteractive(true);
        m_action->setButtonWidth(84);
        break;
    case ActionState::Failed:
        m_action->setText(tr("Try again"));
        m_action->setStyle(PillButton::Style::Tinted);
        m_action->setInteractive(true);
        m_action->setButtonWidth(104);
        break;
    }
    requestLayout();
}

void AppRow::setCancel(CancelFn cancel)
{
    m_cancelFn = std::move(cancel);
}

void AppRow::setUninstall(UninstallFn uninstall)
{
    m_uninstallFn = std::move(uninstall);
    m_uninstall->setVisible(m_state == ActionState::Installed && static_cast<bool>(m_uninstallFn));
    requestLayout();
}

void AppRow::setOperationProgress(bool active, int percent, std::string status)
{
    m_operationMode = active;
    m_percent = std::clamp(percent, 0, 100);
    m_summary->setVisible(!active);
    m_percentLabel->setVisible(active);
    if (active) {
        m_percentLabel->setText(std::to_string(m_percent) + "%");
        m_meta->setColor(colors::secondary());
        m_meta->setText(status.empty() ? std::string("Preparando…") : std::move(status));
    } else {
        m_meta->setColor(colors::tertiary());
    }
    requestLayout();
    requestPaint();
}

void AppRow::paint(Painter& painter)
{
    const Theme& theme = Theme::current();
    const RectF rect = localRect();
    painter.fillRoundedRect(rect, theme.bigRadius,
                            isHovered() ? colors::cardHover().resolve()
                                        : colors::card().resolve());

    if (m_operationMode && m_barRect.width > 0) {
        const double radius = m_barRect.height / 2;
        painter.fillRoundedRect(m_barRect, radius, colors::tint().resolve());
        if (m_percent > 0) {
            const double fillW = std::max(m_barRect.height, m_barRect.width * (m_percent / 100.0));
            const RectF fill{m_barRect.x, m_barRect.y, std::min(m_barRect.width, fillW), m_barRect.height};
            painter.fillRoundedRect(fill, radius, colors::accent().resolve());
        }
    }
}

void AppRow::layout()
{
    const RectF rect = localRect();
    const SizeF action = m_action->sizeHint();
    PillButton* secondary = m_cancel->isVisible()      ? m_cancel
                            : m_uninstall->isVisible() ? m_uninstall
                                                       : nullptr;
    const SizeF secSize = secondary ? secondary->sizeHint() : SizeF{0, 0};
    const double actionX = rect.width - 16 - action.width;
    const double rightButtonsWidth = action.width + (secondary ? (secSize.width + 8) : 0);
    const double textWidth = std::max(80.0, rect.width - 76 - 16 - rightButtonsWidth - 16);

    m_icon->setGeometry({16, (rect.height - 46) / 2, 46, 46});
    m_action->setGeometry({actionX, (rect.height - action.height) / 2, action.width, action.height});
    if (secondary) {
        secondary->setGeometry({actionX - 8 - secSize.width, (rect.height - secSize.height) / 2,
                                secSize.width, secSize.height});
    }

    if (m_operationMode) {
        m_name->setGeometry({76, 12, textWidth, 20});
        const double pctWidth = 38;
        const double barWidth = std::max(40.0, textWidth - pctWidth - 8);
        m_barRect = {76, 39, barWidth, 6};
        m_percentLabel->setGeometry({76 + barWidth + 8, 33, pctWidth, 18});
        m_meta->setGeometry({76, 54, textWidth, 18});
    } else {
        m_barRect = {};
        m_name->setGeometry({76, 12, textWidth, 20});
        m_summary->setGeometry({76, 32, textWidth, 17});
        m_meta->setGeometry({76, 50, textWidth, 15});
    }
}

void AppRow::setOpen(OpenFn open)
{
    m_open = std::move(open);
}

void AppRow::setMetaText(std::string text)
{
    m_meta->setText(std::move(text));
}

void AppRow::hoverChanged()
{
    requestPaint();
}

void AppRow::pointerPress(const PointerEvent& event)
{
    if (event.button == MouseButton::Left)
        m_pressed = true;
}

void AppRow::pointerRelease(const PointerEvent& event)
{
    const bool wasPressed = m_pressed;
    m_pressed = false;
    if (wasPressed && localRect().contains(event.position) && m_open && m_entry)
        m_open(*m_entry);
}

} // namespace store
