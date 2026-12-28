// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "switcher/switcher_view.h"

#include <algorithm>
#include <cmath>
#include <numeric>

#include "base/settings.h"
#include "core/logging.h"
#include "core/main_loop.h"
#include "core/preferences.h"
#include "decoration/decoration_theme.h"
#include "decoration/shadow.h"
#include "decoration/shadow_node.h"
#include "display/display_manager.h"
#include "render/glass.h"
#include "render/renderer.h"
#include "scene/node.h"
#include "scene/window_animation.h"
#include "scene/window_visual_node.h"
#include "toolkit/compositor_colors.h"
#include "toolkit/toolkit_host.h"
#include "ui/embedded_window.h"
#include "ui/icon_image.h"
#include "ui/image.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "wm/window.h"
#include "wm/window_manager.h"
#include "wm/window_state.h"

namespace cutefish::switcher {

namespace {

void setApplicationIconTheme(const std::string &name)
{
    ui::Theme theme = ui::Theme::current();
    theme.iconTheme = name;
    ui::Theme::setCurrent(theme);
}

void preloadApplicationIcon(const std::string &name, int pixels)
{
    if (!ui::IconImage::preload(name, pixels))
        ui::IconImage::preload(kFallbackIcon, pixels);
}

render::GlassParams panelGlass(bool darkMode)
{
    render::GlassParams glass;
    glass.enabled = true;
    glass.blurSigma = 10.0f;
    glass.displacement = 0.0f;
    glass.chroma = 0.0f;
    glass.saturation = 1.25f;
    glass.rim = 0.22f;
    glass.tintRed = darkMode ? 0.17f : 1.0f;
    glass.tintGreen = darkMode ? 0.17f : 1.0f;
    glass.tintBlue = darkMode ? 0.19f : 1.0f;
    glass.tintAlpha = darkMode ? 0.68f : 0.72f;
    return glass;
}

render::GlassParams selectionGlass(bool darkMode)
{
    render::GlassParams glass;
    glass.enabled = true;
    glass.blurSigma = 10.0f;
    glass.displacement = 0.0f;
    glass.chroma = 0.0f;
    glass.rim = 0.0f;
    glass.tintRed = glass.tintGreen = glass.tintBlue = darkMode ? 1.0f : 0.0f;
    glass.tintAlpha = darkMode ? 0.16f : 0.10f;
    return glass;
}

ui::Image bitmapToImage(const ui::Bitmap &bitmap)
{
    if (bitmap.isNull())
        return {};
    const ui::Bitmap rgba = bitmap.converted(ui::Bitmap::Format::Rgba8888Premultiplied);
    ui::Image image(rgba.width(), rgba.height());
    for (int y = 0; y < rgba.height(); ++y) {
        const uint8_t *line = rgba.constScanLine(y);
        uint32_t *out = image.bits() + size_t(y) * rgba.width();
        for (int x = 0; x < rgba.width(); ++x) {
            const uint8_t *pixel = line + size_t(x) * 4;
            const uint32_t a = pixel[3];
            const auto channel = [a](uint32_t value) {
                return a ? std::min<uint32_t>(255, (value * 255 + a / 2) / a) : 0;
            };
            out[x] = a << 24 | channel(pixel[0]) << 16 | channel(pixel[1]) << 8 | channel(pixel[2]);
        }
    }
    return image;
}

// The logical step whose multiples land on whole device pixels at `scale`.
int pixelStep(double scale)
{
    const int numerator = base::roundToInt(scale * 120);
    return numerator > 0 ? 120 / std::gcd(numerator, 120) : 1;
}

int snapDown(double value, int step)
{
    return int(std::floor(value / step)) * step;
}

int snapUp(double value, int step)
{
    return int(std::ceil(value / step)) * step;
}

class PanelNode final : public scene::Node
{
public:
    explicit PanelNode(SwitcherView *view)
        : Node("switcher-panel")
        , m_view(view)
    {
    }

    Content content() const override { return Content::Translucent; }

    // The outline is at most one physical pixel wide, so one logical pixel covers it.
    base::Rect absolutePaintBounds() const override
    {
        return absoluteGeometry().adjusted(-1, -1, 1, 1);
    }

    void releaseRenderResources() override { m_view->releaseRenderResources(); }

protected:
    void paint(render::Renderer &renderer, const base::Rect &bounds) const override
    {
        render::Texture *texture = m_view->panelTexture(renderer);
        if (!texture)
            return;
        const decoration::Theme *theme = m_view->theme();
        const bool darkMode = theme && theme->darkMode();
        renderer.drawBackgroundBlur(bounds, SwitcherView::kRadius, bounds, panelGlass(darkMode));
        if (const base::Rect selection = m_view->selectionBounds(); !selection.isEmpty()) {
            renderer.drawBackgroundBlur(selection, m_view->selectionRadius(), bounds,
                                        selectionGlass(darkMode));
        }
        renderer.drawTextureMapped(texture, bounds, 1.0f, base::AffineTransform());
        if (!theme)
            return;
        const decoration::WindowVisualStyle style = theme->visualStyle();
        scene::WindowVisualState state;
        state.shape = {base::RectF(bounds), double(SwitcherView::kRadius)};
        state.drawOutline = true;
        state.outlineWidthPx = style.outlineWidthPx;
        state.outlineColor = style.activeOutline;
        state.highlightColor = style.highlight;
        scene::paintWindowOutline(renderer, state.shape, state);
    }

private:
    SwitcherView *m_view;
};

} // namespace

class ApplicationIcon final : public ui::IconImage
{
public:
    ApplicationIcon() { setFallbackName(kFallbackIcon); }

    void setIcon(const std::string &name, int pixels)
    {
        setName(name);
        setPixels(pixels);
    }
};

class SwitcherCell final : public ui::View
{
public:
    SwitcherCell()
    {
        m_fallbackIcon = addChild<ApplicationIcon>();
        m_badgeIcon = addChild<ApplicationIcon>();
    }

    void setIcon(const std::string &name, int pixels)
    {
        m_fallbackIcon->setIcon(name, pixels);
        m_badgeIcon->setIcon(name, pixels);
    }

    void setThumbnail(const ui::Bitmap &bitmap)
    {
        m_thumbnail = bitmapToImage(bitmap);
        m_fallbackIcon->setVisible(m_thumbnail.isNull());
        requestPaint();
    }

    void clearThumbnail()
    {
        m_thumbnail = {};
        m_fallbackIcon->setVisible(true);
        requestPaint();
    }

    void setSelected(bool selected)
    {
        if (m_selected == selected)
            return;
        m_selected = selected;
        requestPaint();
    }

    void setDarkMode(bool dark)
    {
        if (m_dark == dark)
            return;
        m_dark = dark;
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF thumb = thumbRect();
        const double fallbackSize = std::clamp(std::min(thumb.width, thumb.height) * 0.45, 24.0, 52.0);
        m_fallbackIcon->setGeometry({thumb.x + (thumb.width - fallbackSize) / 2,
                                     thumb.y + (thumb.height - fallbackSize) / 2,
                                     fallbackSize, fallbackSize});
        const double badgeSize = std::clamp(thumb.height * 0.34, 20.0, 38.0);
        const double inset = 6.0;
        m_badgeIcon->setGeometry({thumb.x + inset, thumb.bottom() - badgeSize - inset,
                                  badgeSize, badgeSize});
        raiseChild(m_badgeIcon);
    }

    void paint(ui::Painter &painter) override
    {
        const ui::RectF thumb = thumbRect();
        const ui::Theme &theme = ui::Theme::current();
        const ui::Color border = m_selected
                ? theme.highlight
                : (m_dark ? ui::Color {255, 255, 255, 38} : ui::Color {0, 0, 0, 32});

        if (!m_thumbnail.isNull()) {
            const double imgW = m_thumbnail.width();
            const double imgH = m_thumbnail.height();
            if (imgW > 0 && imgH > 0) {
                // Always fill 100% of thumbnail height, scaling width proportionally,
                // with no opaque black backdrop behind the window snapshot.
                const double drawH = thumb.height;
                const double drawW = std::min(thumb.width, drawH * (imgW / imgH));
                const ui::RectF dest {thumb.x + (thumb.width - drawW) / 2, thumb.y, drawW, drawH};
                painter.save();
                painter.clipRoundedRect(dest, 8.0);
                painter.drawImage(m_thumbnail, dest);
                painter.restore();
                painter.strokeRoundedRect(dest, 8.0, border, m_selected ? 2 : 1);
                return;
            }
        }

        const ui::Color cardBg = m_dark ? ui::Color {255, 255, 255, 16} : ui::Color {0, 0, 0, 12};
        painter.drawRoundedRect(thumb, {8.0}, cardBg);
        painter.strokeRoundedRect(thumb, 8.0, border, m_selected ? 2 : 1);
    }

private:
    ui::RectF thumbRect() const
    {
        const ui::RectF r = localRect();
        const double pad = std::max(6.0, r.width * 0.05);
        return {pad, pad, std::max(1.0, r.width - 2 * pad), std::max(1.0, r.height - 2 * pad)};
    }

    ApplicationIcon *m_fallbackIcon = nullptr;
    ApplicationIcon *m_badgeIcon = nullptr;
    ui::Image m_thumbnail;
    bool m_selected = false;
    bool m_dark = false;
};

class SwitcherContent final : public ui::View
{
public:
    SwitcherContent()
    {
        m_name = addChild<ui::Label>();
        m_name->setFontSize(12);
        m_name->setWeight(600);
        m_name->setElide(ui::Label::Elide::Right);
    }

    void setEntries(const std::vector<ApplicationInfo> &entries, int iconPixels)
    {
        while (m_cells.size() > entries.size()) {
            takeChild(m_cells.back());
            m_cells.pop_back();
        }
        while (m_cells.size() < entries.size())
            m_cells.push_back(addChild<SwitcherCell>());
        raiseChild(m_name);
        m_names.clear();
        for (size_t i = 0; i < entries.size(); ++i) {
            m_cells[i]->setIcon(entries[i].icon, iconPixels);
            m_cells[i]->clearThumbnail();
            m_cells[i]->setDarkMode(m_dark);
            m_cells[i]->setSelected(int(i) == m_selected);
            m_names.push_back(entries[i].name);
        }
        updateName();
        requestLayout();
    }

    void setThumbnail(size_t index, const ui::Bitmap &bitmap)
    {
        if (index < m_cells.size())
            m_cells[index]->setThumbnail(bitmap);
    }

    void setSelected(int index)
    {
        if (index == m_selected)
            return;
        m_selected = index;
        for (size_t i = 0; i < m_cells.size(); ++i)
            m_cells[i]->setSelected(int(i) == m_selected);
        updateName();
        requestLayout();
    }

    void setMetrics(double rowX, const std::vector<double> &cellX,
                    const std::vector<double> &cellWidths, double cellHeight, double padding)
    {
        m_rowX = rowX;
        m_cellX = cellX;
        m_cellWidths = cellWidths;
        m_cellHeight = cellHeight;
        m_padding = padding;
        requestLayout();
    }

    void setDarkMode(bool dark)
    {
        m_dark = dark;
        m_name->setColor(ui::ColorProvider::forMode(dark).get(toolkit::CompositorColor::SwitcherName));
        for (SwitcherCell *cell : m_cells)
            cell->setDarkMode(dark);
    }

protected:
    void layout() override
    {
        const double width = geometry().width;
        const double rowY = (geometry().height - m_cellHeight) / 2 - 4;
        for (size_t i = 0; i < m_cells.size() && i < m_cellX.size() && i < m_cellWidths.size(); ++i) {
            m_cells[i]->setGeometry({m_rowX + m_cellX[i], rowY, m_cellWidths[i], m_cellHeight});
        }
        if (!m_name->isVisible() || m_selected < 0 || size_t(m_selected) >= m_cellX.size())
            return;
        const ui::SizeF hint = m_name->sizeHint();
        const double nameWidth = std::min(hint.width, width - 2 * m_padding);
        const double centre = m_rowX + m_cellX[size_t(m_selected)] + m_cellWidths[size_t(m_selected)] / 2;
        const double x = std::max(m_padding,
                                 std::min(centre - nameWidth / 2, width - m_padding - nameWidth));
        const double y = rowY + m_cellHeight + 4;
        m_name->setGeometry({x, y, nameWidth, hint.height});
    }

private:
    void updateName()
    {
        const bool shown = m_selected >= 0 && m_selected < int(m_names.size());
        m_name->setText(shown ? m_names[size_t(m_selected)] : std::string());
        m_name->setVisible(shown);
    }

    std::vector<SwitcherCell *> m_cells;
    std::vector<std::string> m_names;
    ui::Label *m_name = nullptr;
    int m_selected = -1;
    bool m_dark = false;
    double m_rowX = 0;
    std::vector<double> m_cellX;
    std::vector<double> m_cellWidths;
    double m_cellHeight = SwitcherView::kCellHeight;
    double m_padding = SwitcherView::kPadding;
};

SwitcherView::SwitcherView(scene::Node *container, wm::WindowManager *manager,
                           const decoration::Theme *theme, BundleLookup bundleLookup)
    : m_manager(manager)
    , m_theme(theme)
    , m_bundleLookup(std::move(bundleLookup))
    , m_warmTimer(core::mainLoop())
    , m_preloadTimer(core::mainLoop())
{
    if (m_theme) {
        m_shadow = static_cast<decoration::ShadowNode *>(
                container->addChild(std::make_unique<decoration::ShadowNode>(m_theme)));
        m_shadow->setVisible(false);
    }
    m_panel = container->addChild(std::make_unique<PanelNode>(this));
    m_panel->setVisible(false);

    m_warmTimer.setSingleShot(true);
    m_warmTimer.onTimeout = [this] { warmNext(); };
    m_preloadTimer.setSingleShot(true);
    m_preloadTimer.onTimeout = [this] { preload(); };
}

void SwitcherView::preloadAfter(std::chrono::milliseconds delay)
{
    m_preloadTimer.start(delay);
}

SwitcherView::~SwitcherView()
{
    if (m_cycleToken)
        *m_cycleToken = false;
    // The panel node calls back into this view; the scene outlives it.
    m_panel->parent()->removeChild(m_panel);
    if (m_shadow)
        m_shadow->parent()->removeChild(m_shadow);
    m_panelTexture.reset();
    toolkit::destroyWindow(m_window);
}

void SwitcherView::ensureWindow()
{
    if (m_window)
        return;
    toolkit::application();
    m_window = std::make_unique<ui::EmbeddedWindow>();
    auto content = std::make_unique<SwitcherContent>();
    m_content = content.get();
    m_window->setContentView(std::move(content));
    m_window->onRenderRequested = [this] { markDirty(); };
    m_panelTexture = std::make_unique<toolkit::PanelTexture>(m_window.get());
}

void SwitcherView::markDirty()
{
    m_dirty = true;
    if (m_shown)
        m_panel->notifyChanged();
}

void SwitcherView::preload()
{
    ensureWindow();
    // Drawing once loads the fonts and the icon theme, which cost far more than the views.
    const auto [area, scale] = outputFor({});
    layout({{"Aa", kFallbackIcon}}, {16.0 / 10.0}, 0, area, scale);
    m_panelTexture->renderImage();

    for (wm::Window *window : m_manager->windows())
        m_warmQueue.push_back(window->id());
    m_windowAdded = m_manager->windowAdded.connect([this](wm::Window *window) {
        m_warmQueue.push_back(window->id());
        if (!m_warmTimer.isActive())
            m_warmTimer.start(std::chrono::milliseconds(kWarmDelayMs));
    });
    if (!m_warmQueue.empty())
        m_warmTimer.start(std::chrono::nanoseconds(0));
}

int SwitcherView::iconPixels(double scale)
{
    return base::roundToInt(64 * scale);
}

void SwitcherView::followIconTheme()
{
    const base::Settings settings(preferencesFile("services"));
    const std::string theme = settings.stringValue("Appearance/IconTheme", "Cutefish");
    if (theme == m_iconTheme)
        return;
    m_iconTheme = theme;
    setApplicationIconTheme(theme);
}

void SwitcherView::warmNext()
{
    if (m_warmQueue.empty())
        return;
    const uint64_t id = m_warmQueue.front();
    m_warmQueue.pop_front();
    wm::Window *window = m_manager->windowById(id);
    if (window && !window->skipTaskbar()) {
        m_applications.refresh();
        const ApplicationInfo info = applicationInfo(window);
        preloadApplicationIcon(info.icon, iconPixels(outputFor({}).second));
    }
    // One window per turn of the event loop, so no frame waits for many.
    if (!m_warmQueue.empty())
        m_warmTimer.start(std::chrono::nanoseconds(0));
}

ApplicationInfo SwitcherView::applicationInfo(const wm::Window *window)
{
    const auto bundle = m_bundleLookup ? m_bundleLookup(window->id()) : std::nullopt;
    ApplicationInfo info = bundle ? *bundle : m_applications.lookup(window->applicationId(), window->title());
    if (info.icon.empty())
        info.icon = kFallbackIcon;
    if (info.icon == kFallbackIcon && !window->iconFile().empty())
        info.icon = window->iconFile();
    return info;
}

std::pair<base::Rect, double> SwitcherView::outputFor(const std::string &output) const
{
    const base::Rect area = m_manager->outputForNewWindow();
    if (const display::DisplayManager *displays = m_manager->displayManager();
        displays && displays->applied()) {
        for (const auto &logical : displays->applied()->logicalDisplays) {
            if (logical.waylandName == output || (output.empty() && logical.bounds == area))
                return {logical.bounds, logical.scale.value()};
        }
    }
    return {area, 1};
}

void SwitcherView::showWindowCycle(const std::vector<wm::Window *> &entries, int selected,
                                   const std::string &output)
{
    ensureWindow();
    m_applications.refresh();
    if (m_cycleToken)
        *m_cycleToken = false;
    m_cycleToken = std::make_shared<bool>(true);

    std::vector<ApplicationInfo> list;
    std::vector<double> aspects;
    list.reserve(entries.size());
    aspects.reserve(entries.size());
    for (wm::Window *window : entries) {
        ApplicationInfo info = applicationInfo(window);
        if (!window->title().empty())
            info.name = window->title();
        list.push_back(std::move(info));
        const base::Rect b = window->bounds();
        const double aspect = (b.width() > 0 && b.height() > 0) ? double(b.width()) / double(b.height()) : 16.0 / 10.0;
        aspects.push_back(aspect);
    }
    const auto [area, scale] = outputFor(output);
    layout(list, aspects, selected, area, scale);

    std::weak_ptr<bool> token = m_cycleToken;
    for (size_t i = 0; i < entries.size(); ++i) {
        wm::Window *window = entries[i];
        if (!window)
            continue;
        if (window->state() && window->state()->isMinimized() && !window->minimizedSnapshot().isNull()) {
            m_content->setThumbnail(i, window->minimizedSnapshot());
            continue;
        }
        if (auto *animation = dynamic_cast<scene::WindowAnimation *>(window->node())) {
            wm::WindowManager *manager = m_manager;
            const double cellW = i < m_cellWidths.size() ? m_cellWidths[i] : kCellWidth;
            const int snapMaxPx = std::max(480, base::roundToInt(std::max(cellW, m_cellHeight) * scale * 2.0));
            animation->requestPreviewSnapshot(
                    [this, manager, token, i](const ui::Bitmap &bitmap) {
                        manager->runLater(std::chrono::milliseconds(0), [this, token, i, bitmap] {
                            if (const auto live = token.lock(); live && *live && m_content && !bitmap.isNull()) {
                                m_content->setThumbnail(i, bitmap);
                                markDirty();
                            }
                        });
                    },
                    snapMaxPx);
        }
    }

    m_shown = true;
    m_panel->setGeometry(m_bounds);
    m_panel->setVisible(true);
    if (m_shadow) {
        // Its corner has to be the glass's, or the shadow's tighter one shows past it.
        static_assert(kRadius <= decoration::ShadowGeometry::kMaxRadius);
        m_shadow->update(m_bounds, wm::ShadowElevation::Active, decoration::Corners(), kRadius);
        m_shadow->setVisible(true);
    }
    m_panel->notifyChanged();
}

void SwitcherView::layout(const std::vector<ApplicationInfo> &entries, const std::vector<double> &aspects,
                          int selected, const base::Rect &area, double scale)
{
    followIconTheme();

    m_count = static_cast<int>(entries.size());
    const int step = pixelStep(scale);
    const double available = area.width() - 2 * kScreenMargin - 2 * kPadding;
    constexpr double kThumbBaseH = kCellHeight - 16.0;
    std::vector<double> rawWidths;
    rawWidths.reserve(entries.size());
    double totalRawW = 0.0;
    for (size_t i = 0; i < entries.size(); ++i) {
        const double aspect = i < aspects.size() ? aspects[i] : (16.0 / 10.0);
        const double thumbW = std::clamp(std::round(kThumbBaseH * aspect), 104.0, 280.0);
        const double w = thumbW + 16.0;
        rawWidths.push_back(w);
        totalRawW += w;
    }

    const double fitScale = (totalRawW > available && totalRawW > 0) ? (available / totalRawW) : 1.0;
    m_cellSize = std::floor(kCellWidth * fitScale);
    m_cellHeight = std::max(72.0, std::round(kCellHeight * fitScale));
    m_cellWidths.clear();
    m_cellX.clear();
    double row = 0.0;
    for (double rawW : rawWidths) {
        const double w = std::max(64.0, std::floor(rawW * fitScale));
        m_cellX.push_back(row);
        m_cellWidths.push_back(w);
        row += w;
    }

    const base::Size size(snapUp(row + 2 * kPadding, step),
                          snapUp(m_cellHeight + 2 * kVerticalPadding + 14, step));
    m_rowX = (size.width() - row) / 2;
    const base::Point position(snapDown(area.x() + (area.width() - size.width()) / 2.0, step),
                               snapDown(area.y() + (area.height() - size.height()) / 2.0, step));
    m_bounds = base::Rect(position, size);

    m_window->setScale(scale);
    m_window->setSize({double(size.width()), double(size.height())});
    m_content->setDarkMode(m_theme && m_theme->darkMode());
    m_content->setMetrics(m_rowX, m_cellX, m_cellWidths, m_cellHeight, kPadding);
    m_content->setEntries(entries, iconPixels(scale));
    m_content->setSelected(selected);
    m_selected = selected;
    m_dirty = true;
}

void SwitcherView::selectWindowCycleEntry(int index)
{
    if (m_content)
        m_content->setSelected(index);
    m_selected = index;
    // The selection's glass is the node's, not the image's.
    if (m_shown)
        markDirty();
}

void SwitcherView::hideWindowCycle()
{
    if (m_cycleToken)
        *m_cycleToken = false;
    m_shown = false;
    m_panel->setVisible(false);
    if (m_shadow)
        m_shadow->setVisible(false);
}

base::Rect SwitcherView::selectionBounds() const
{
    if (!m_shown || m_selected < 0 || size_t(m_selected) >= m_cellX.size()
        || size_t(m_selected) >= m_cellWidths.size())
        return {};
    const double inset = 2.0;
    return base::RectF(m_bounds.x() + m_rowX + m_cellX[size_t(m_selected)] + inset,
                       m_bounds.y() + rowY() + inset, m_cellWidths[size_t(m_selected)] - 2 * inset,
                       m_cellHeight - 2 * inset)
            .toNearestRect();
}

bool SwitcherView::windowCycleViewContains(const base::PointF &location) const
{
    // Both edges count as inside.
    return m_shown && location.x() >= m_bounds.x() && location.x() <= m_bounds.right()
            && location.y() >= m_bounds.y() && location.y() <= m_bounds.bottom();
}

int SwitcherView::windowCycleEntryAt(const base::PointF &location) const
{
    if (!windowCycleViewContains(location))
        return -1;
    const base::PointF local =
            location - base::PointF(m_bounds.origin()) - base::PointF(m_rowX, rowY());
    if (local.x() < 0 || local.y() < 0 || local.y() >= m_cellHeight)
        return -1;
    for (size_t i = 0; i < m_cellX.size() && i < m_cellWidths.size(); ++i) {
        if (local.x() >= m_cellX[i] && local.x() < m_cellX[i] + m_cellWidths[i])
            return int(i);
    }
    return -1;
}

ui::Bitmap SwitcherView::renderImage()
{
    if (!m_shown || !m_window)
        return {};
    if (m_dirty || m_panelTexture->image().isNull()) {
        m_dirty = false;
        m_panelTexture->renderImage();
    }
    return m_panelTexture->image();
}

render::Texture *SwitcherView::panelTexture(render::Renderer &renderer)
{
    if (!m_shown || !m_window)
        return nullptr;
    const bool dirty = m_dirty;
    m_dirty = false;
    return m_panelTexture->texture(renderer, dirty);
}

void SwitcherView::releaseRenderResources()
{
    if (m_panelTexture)
        m_panelTexture->releaseRenderResources();
}

} // namespace cutefish::switcher
