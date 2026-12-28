// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "ui/color_mixer.h"
#include "ui/color_provider.h"
#include "ui/theme.h"

namespace installer::metrics {

// 4 px grid matching Cutefish Settings and AppStore.
inline constexpr double xxs = 2;
inline constexpr double xs = 4;
inline constexpr double s = 8;
inline constexpr double m = 12;
inline constexpr double l = 16;
inline constexpr double xl = 24;

inline constexpr double headerHeight = 44;
inline constexpr double sidebarWidth = 212;
inline constexpr double footerHeight = 60;
inline constexpr double cardRadius = 12;
inline constexpr double buttonRadius = 8;
inline constexpr double rowHeight = 42;

} // namespace installer::metrics

namespace installer::colors {

using cutefish::ui::Color;
using cutefish::ui::ColorId;
using cutefish::ui::ColorRecipe;
using cutefish::ui::Theme;
using cutefish::ui::withAlpha;

inline bool dark()
{
    return Theme::current().darkMode;
}

inline ColorRecipe window()
{
    return ColorId::SecondBackground;
}

inline ColorRecipe sidebar()
{
    return dark() ? ColorRecipe(ColorId::Background)
                  : ColorRecipe(Color::rgb(0xE8EBEE));
}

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

inline ColorRecipe cardSelected()
{
    return withAlpha(ColorId::Highlight, dark() ? 0.22 : 0.12);
}

inline ColorRecipe separator()
{
    return withAlpha(ColorId::Text, dark() ? 0.09 : 0.08);
}

inline ColorRecipe text()
{
    return ColorId::Text;
}

inline ColorRecipe secondary()
{
    return withAlpha(ColorId::Text, dark() ? 0.62 : 0.56);
}

inline ColorRecipe accent()
{
    return ColorId::Highlight;
}

inline ColorRecipe accentText()
{
    return ColorId::HighlightedText;
}

inline ColorRecipe standardButton()
{
    return dark() ? ColorRecipe(Color::rgb(0x3A3A3C))
                  : ColorRecipe(Color::rgb(0xFFFFFF));
}

inline ColorRecipe standardButtonHover()
{
    return dark() ? ColorRecipe(Color::rgb(0x48484A))
                  : ColorRecipe(Color::rgb(0xF5F5F7));
}

inline ColorRecipe standardButtonBorder()
{
    return withAlpha(ColorId::Text, dark() ? 0.12 : 0.10);
}

inline Color success()
{
    return Color::rgb(0x28C840);
}

inline Color danger()
{
    return dark() ? Color::rgb(0xFF5A52) : Color::rgb(0xD93025);
}

inline Color dangerSurface()
{
    return danger().withAlpha(dark() ? 0.16 : 0.10);
}

inline Color dangerBorder()
{
    return danger().withAlpha(dark() ? 0.42 : 0.30);
}

} // namespace installer::colors
