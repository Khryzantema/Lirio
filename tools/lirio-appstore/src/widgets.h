// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "catalog.h"

#include "ui/geometry.h"
#include "ui/view.h"

#include <functional>
#include <memory>
#include <string>

namespace cutefish::ui {
class Icon;
class ImageView;
class Label;
class Painter;
}

namespace store {

class IconLoader;

enum class ActionState {
    Get,
    Update,
    Installed,
    Installing,
    Updating,
    Uninstalling,
    Reboot,
    Failed,
};

using StateFn = std::function<ActionState(const std::string&)>;
using ActivateFn = std::function<void(const AppEntry&)>;
using CancelFn = std::function<void(const std::string&)>;
using UninstallFn = std::function<void(const AppEntry&)>;
// Runs when an application's card or row is clicked: opens its detail page.
using OpenFn = std::function<void(const AppEntry&)>;

std::string firstCharacter(const std::string& text);

// A row of the sidebar: Settings-style 24x24 tinted icon tile, title, and an
// optional count badge.
class NavItem : public cutefish::ui::View
{
public:
    NavItem(std::string glyph, std::string text, cutefish::ui::Color iconColor,
            double height = 34);

    std::function<void()> onClicked;
    void setSelected(bool selected);
    bool isSelected() const { return m_selected; }
    void setBadge(int count);
    void setText(std::string text);
    void retranslate();

    bool acceptsPointer() const override { return true; }
    cutefish::ui::SizeF sizeHint() const override { return {0, m_height}; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;
    void hoverChanged() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;

private:
    std::string m_glyph;
    std::string m_text;
    cutefish::ui::Color m_iconColor;
    double m_height;
    bool m_selected = false;
    bool m_pressed = false;
    int m_badge = 0;
    cutefish::ui::Icon* m_icon;
    cutefish::ui::Label* m_label;
    cutefish::ui::Label* m_badgeLabel;
};

// A shelf title that opens the whole section: "Escritório ›".
class SectionHeader : public cutefish::ui::View
{
public:
    explicit SectionHeader(std::string text);

    std::function<void()> onClicked;
    void setText(std::string text);

    bool acceptsPointer() const override { return true; }
    cutefish::ui::SizeF sizeHint() const override { return {0, 24}; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;
    void hoverChanged() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;

private:
    std::string m_text;
    cutefish::ui::Label* m_label;
    bool m_pressed = false;
};

// A rounded action button: "Obter", "Abrir", "Instalando…".
class PillButton : public cutefish::ui::View
{
public:
    enum class Style { Filled, Tinted, Plain, Danger };

    PillButton();

    std::function<void()> onClicked;
    void setText(std::string text);
    void setStyle(Style style);
    void setButtonWidth(double width);
    void setInteractive(bool interactive);
    void setFontSize(double size);
    void setFontWeight(int weight);

    bool acceptsPointer() const override { return true; }
    cutefish::ui::SizeF sizeHint() const override { return {m_width, m_height}; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;
    void hoverChanged() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;

private:
    void updateLabelColor();

    Style m_style = Style::Filled;
    cutefish::ui::Label* m_label;
    std::string m_text;
    double m_width = 74;
    double m_height = 28;
    bool m_pressed = false;
    bool m_interactive = true;
};

// An application icon: the Flatpak export or a Flathub download, over a
// placeholder with the application's first letter.
class AppIconView : public cutefish::ui::View
{
public:
    AppIconView(double size, double radius);
    ~AppIconView() override;

    void setApp(const std::string& appId, const std::string& appName, IconLoader* loader);

    cutefish::ui::SizeF sizeHint() const override { return {m_size, m_size}; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;

private:
    double m_size;
    double m_radius;
    std::string m_appId;
    IconLoader* m_loader = nullptr;
    cutefish::ui::Label* m_letter;
    cutefish::ui::ImageView* m_image;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
    uint64_t m_token = 0;
};

// A small card of the home shelves: icon, name, subtitle and action.
class AppCard : public cutefish::ui::View
{
public:
    AppCard();

    void setApp(const AppEntry& entry, ActionState state, IconLoader* loader,
                ActivateFn activate);
    void setActionState(ActionState state);
    void setCancel(CancelFn cancel);
    void setOpen(OpenFn open);
    const std::string& appId() const { return m_id; }

    bool acceptsPointer() const override { return true; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;
    void hoverChanged() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;

private:
    std::string m_id;
    const AppEntry* m_entry = nullptr;
    ActionState m_state = ActionState::Get;
    ActivateFn m_activate;
    CancelFn m_cancelFn;
    OpenFn m_open;
    bool m_pressed = false;
    AppIconView* m_icon;
    cutefish::ui::Label* m_name;
    cutefish::ui::Label* m_subtitle;
    PillButton* m_cancel;
    PillButton* m_action;
};

// A row of the search, category and installed lists.
class AppRow : public cutefish::ui::View
{
public:
    AppRow();

    void setApp(const AppEntry& entry, ActionState state, IconLoader* loader,
                ActivateFn activate);
    void setActionState(ActionState state);
    void setCancel(CancelFn cancel);
    void setUninstall(UninstallFn uninstall);
    void setOpen(OpenFn open);
    // Replaces the developer and category line, e.g. with update details.
    void setMetaText(std::string text);
    // Enables or disables the Operations progress bar + percentage + step status.
    void setOperationProgress(bool active, int percent = 0, std::string status = {});

    bool acceptsPointer() const override { return true; }

protected:
    void paint(cutefish::ui::Painter& painter) override;
    void layout() override;
    void hoverChanged() override;
    void pointerPress(const cutefish::ui::PointerEvent& event) override;
    void pointerRelease(const cutefish::ui::PointerEvent& event) override;

private:
    std::string m_id;
    const AppEntry* m_entry = nullptr;
    ActionState m_state = ActionState::Get;
    ActivateFn m_activate;
    CancelFn m_cancelFn;
    UninstallFn m_uninstallFn;
    OpenFn m_open;
    bool m_pressed = false;
    bool m_operationMode = false;
    int m_percent = 0;
    cutefish::ui::RectF m_barRect;
    AppIconView* m_icon;
    cutefish::ui::Label* m_name;
    cutefish::ui::Label* m_summary;
    cutefish::ui::Label* m_meta;
    cutefish::ui::Label* m_percentLabel;
    PillButton* m_cancel;
    PillButton* m_uninstall;
    PillButton* m_action;
};

} // namespace store
