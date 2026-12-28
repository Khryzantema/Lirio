// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/color_mixer.h"
#include "ui/color_provider.h"
#include "ui/theme.h"

namespace store::metrics {

// 4 px spacing grid matching Cutefish Settings and File Explorer.
inline constexpr double xxs = 2;
inline constexpr double xs = 4;
inline constexpr double s = 8;
inline constexpr double m = 12;
inline constexpr double l = 16;
inline constexpr double xl = 24;

inline constexpr double headerHeight = 44;
inline constexpr double sidebarDefaultWidth = 216;
inline constexpr double sidebarMinWidth = 180;
inline constexpr double sidebarMaxWidth = 260;
inline constexpr double sidebarMargin = m;
inline constexpr double sidebarSearchHeight = 28;
inline constexpr double sidebarItemHeight = 34;
inline constexpr double sidebarItemSpacing = xxs;
inline constexpr double sidebarGroupSpacing = l;
inline constexpr double sidebarIconTile = 24;

inline constexpr double pageMargin = xl;
inline constexpr double cardHorizontalPadding = l;
inline constexpr double cardVerticalPadding = m;
inline constexpr double sectionSpacing = xl;
inline constexpr double sectionLabelSpacing = s;

} // namespace store::metrics

namespace store::colors {

using cutefish::ui::Color;
using cutefish::ui::ColorId;
using cutefish::ui::ColorRecipe;
using cutefish::ui::Theme;
using cutefish::ui::darker;
using cutefish::ui::lighter;
using cutefish::ui::withAlpha;

inline bool dark()
{
    return Theme::current().darkMode;
}

// Full-bleed content background (matches File Explorer: #2C2C2D dark / #FFFFFF light).
inline ColorRecipe window()
{
    return ColorId::SecondBackground;
}

// Sidebar surface (matches File Explorer: #1C1D1D dark / #E8EBEE light).
inline ColorRecipe sidebar()
{
    return dark() ? ColorRecipe(ColorId::Background)
                  : ColorRecipe(Color::rgb(0xE8EBEE));
}

inline ColorRecipe sidebarSearch()
{
    return ColorId::SecondBackground;
}

inline ColorRecipe panel()
{
    return ColorId::SecondBackground;
}

// Grouped card surface over the main content background.
inline ColorRecipe card()
{
    return dark() ? ColorRecipe(Color::rgb(0x363638))
                  : ColorRecipe(ColorId::Background);
}

inline ColorRecipe cardHover()
{
    return dark() ? ColorRecipe(Color::rgb(0x404043))
                  : ColorRecipe(Color::rgb(0xECEEF3));
}

// Secondary elevated button surface (exact Settings StandardButton).
inline ColorRecipe standardButton()
{
    return dark() ? ColorRecipe(Color::rgb(0x363636))
                  : ColorRecipe(Color::rgb(0xFFFFFF));
}

inline ColorRecipe standardButtonHover()
{
    return dark() ? ColorRecipe(Color::rgb(0x424242))
                  : ColorRecipe(Color::rgb(0xF5F5F7));
}

inline ColorRecipe standardButtonBorder()
{
    return withAlpha(ColorId::Text, dark() ? 0.10 : 0.08);
}

inline ColorRecipe text()
{
    return ColorId::Text;
}

inline ColorRecipe headerTitle()
{
    return withAlpha(ColorId::Text, 0.85);
}

// The long description: a little softer than the headings.
inline ColorRecipe body()
{
    return withAlpha(ColorId::Text, dark() ? 0.86 : 0.80);
}

inline ColorRecipe secondary()
{
    return withAlpha(ColorId::Text, 0.62);
}

inline ColorRecipe tertiary()
{
    return withAlpha(ColorId::Text, 0.42);
}

inline ColorRecipe accent()
{
    return ColorId::Highlight;
}

inline ColorRecipe onAccent()
{
    return ColorId::HighlightedText;
}

inline ColorRecipe danger()
{
    return Color::rgb(0xd94b4b);
}

inline ColorRecipe dangerTint()
{
    return withAlpha(Color::rgb(0xd94b4b), dark() ? 0.18 : 0.10);
}

inline ColorRecipe dangerTintHover()
{
    return withAlpha(Color::rgb(0xd94b4b), dark() ? 0.26 : 0.16);
}

inline ColorRecipe separator()
{
    return ColorId::Separator;
}

inline ColorRecipe hover()
{
    return withAlpha(ColorId::Text, dark() ? 0.06 : 0.04);
}

// Neutral selection pill matching Settings SidebarItemCurrent.
inline ColorRecipe selected()
{
    return withAlpha(ColorId::Text, dark() ? 0.10 : 0.05);
}

inline ColorRecipe pressed()
{
    return ColorId::ItemPressed;
}

inline ColorRecipe tint()
{
    return withAlpha(ColorId::Text, dark() ? 0.12 : 0.07);
}

inline ColorRecipe tintHover()
{
    return withAlpha(ColorId::Text, dark() ? 0.18 : 0.11);
}

inline ColorRecipe shadow()
{
    return withAlpha(Color::rgb(0x000000), dark() ? 0.28 : 0.10);
}

} // namespace store::colors
