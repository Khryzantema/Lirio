// SPDX-FileCopyrightText: 2026 Reion Wong <reionwong@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "ui/popup_glass.h"

#include "ui/theme.h"

namespace cutefish::ui {

GlassMaterial popupGlass(bool darkMode)
{
    GlassMaterial glass;
    glass.blurSigma = 10;
    glass.displacement = 0;
    glass.chroma = 0;
    glass.saturation = 1.25;
    glass.rim = 0.22;
    // Frosted macOS Sequoia vibrancy over a blurred backdrop.
    if (darkMode) {
        glass.tintRed = 0.16;
        glass.tintGreen = 0.16;
        glass.tintBlue = 0.18;
        glass.tintAlpha = 0.72;
    } else {
        glass.tintRed = 0.98;
        glass.tintGreen = 0.98;
        glass.tintBlue = 0.99;
        glass.tintAlpha = 0.76;
    }
    return glass;
}

bool PopupGlass::update(Window& window)
{
    if (!window.backgroundGlassAvailable())
        return false;
    const bool darkMode = Theme::current().darkMode;
    if (m_darkMode != darkMode) {
        m_darkMode = darkMode;
        window.setBackgroundGlass(popupGlass(darkMode));
    }
    return true;
}

void PopupGlass::prepare(Window& window)
{
    window.setBackgroundColor(Color::rgb(0x000000).withAlpha(0));
    window.setTranslucentSubpixelText(!window.backgroundGlassAvailable());
}

} // namespace cutefish::ui
