// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "shell/dock/dock_window_preview.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "shell/common/file_theme_icon.h"
#include "shell/common/task_windows.h"
#include "shell/dock/dock.h"
#include "shell/dock/dock_window.h"
#include "shell/shell_data.h"
#include "shell/shell_host.h"
#include "shell/shell_style.h"
#include "shell/shell_window.h"
#include "ui/bitmap.h"
#include "ui/bubble_shape.h"
#include "ui/embedded_window.h"
#include "ui/event.h"
#include "ui/frame_client.h"
#include "ui/image.h"
#include "ui/keys.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/view.h"
#include "ui/window.h"

namespace cutefish::shell {

namespace {

constexpr double kThumbHeight = 126;
constexpr double kCardMinWidth = 132;
constexpr double kCardMaxWidth = 300;
constexpr double kCardPadding = 8;
constexpr double kCardGap = 10;
constexpr double kOuterPadding = 12;
constexpr double kHeaderHeight = 24;
constexpr double kCloseSize = 18;
constexpr double kCardHeight = kCardPadding + kHeaderHeight + 6 + kThumbHeight + kCardPadding;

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

} // namespace

class DockWindowPreview::Card final : public ui::View
{
public:
    Card(uint64_t windowId, const std::string &title, const std::string &iconName, bool active,
         std::function<void(uint64_t)> onActivate, std::function<void(uint64_t)> onClose)
        : m_windowId(windowId)
        , m_active(active)
        , m_onActivate(std::move(onActivate))
        , m_onClose(std::move(onClose))
    {
        setName("dock-window-preview-card");
        const ui::Theme &theme = ui::Theme::current();
        m_fallbackIcon = addChild<FileThemeIcon>(iconName.empty() ? "application-x-desktop" : iconName, 44);
        m_fallbackIcon->setThemeSize(64);
        m_title = addChild<ui::Label>(title);
        m_title->setElide(ui::Label::Elide::Right);
        m_title->setFontSize(12);
        m_title->setColor(theme.text);
    }

    bool acceptsPointer() const override { return true; }

    void setThumbnail(const ui::Bitmap &bitmap)
    {
        m_thumbnail = bitmapToImage(bitmap);
        if (m_fallbackIcon)
            m_fallbackIcon->setVisible(m_thumbnail.isNull());
        requestPaint();
    }

protected:
    void layout() override
    {
        const ui::RectF r = localRect();
        const double titleX = kCardPadding;
        const double titleW = std::max(0.0, r.width - titleX - kCardPadding - kCloseSize - 4);
        m_title->setGeometry({titleX, kCardPadding, titleW, kHeaderHeight});
        const ui::RectF thumb = thumbArea();
        m_fallbackIcon->setGeometry({thumb.x + (thumb.width - 44) / 2, thumb.y + (thumb.height - 44) / 2, 44, 44});
    }

    void paint(ui::Painter &painter) override
    {
        const ui::Theme &theme = ui::Theme::current();
        const ui::RectF r = localRect();
        const bool dark = theme.darkMode;

        if (m_hovered) {
            const ui::Color hoverBg = dark ? ui::Color {255, 255, 255, 28} : ui::Color {0, 0, 0, 18};
            painter.drawRoundedRect(r, {10.0}, hoverBg);
        }

        // Thumbnail image (no opaque black backdrop behind loaded snapshots)
        const ui::RectF thumb = thumbArea();
        const ui::Color border = m_active
                ? theme.highlight
                : (dark ? ui::Color {255, 255, 255, 36} : ui::Color {0, 0, 0, 28});
        ui::RectF frameRect = thumb;

        if (!m_thumbnail.isNull() && m_thumbnail.width() > 0 && m_thumbnail.height() > 0) {
            const double imgW = m_thumbnail.width();
            const double imgH = m_thumbnail.height();
            // Always fill 100% of the thumbnail height, scaling width proportionally.
            const double drawH = thumb.height;
            const double drawW = std::min(thumb.width, drawH * (imgW / imgH));
            frameRect = {thumb.x + (thumb.width - drawW) / 2, thumb.y, drawW, drawH};
            painter.save();
            painter.clipRoundedRect(frameRect, 7.0);
            painter.drawImage(m_thumbnail, frameRect);
            painter.restore();
        } else {
            const ui::Color cardBg = dark ? ui::Color {255, 255, 255, 16} : ui::Color {0, 0, 0, 12};
            painter.drawRoundedRect(thumb, {7.0}, cardBg);
        }

        // Subtle border around thumbnail (accent for active window)
        painter.strokeRoundedRect(frameRect, 7.0, border, m_active ? 2 : 1);

        // Close button on hover
        if (m_hovered) {
            const ui::RectF closeR = closeRect();
            const ui::Color closeBg = m_closeHovered
                    ? ui::Color {255, 69, 58, 255}
                    : (dark ? ui::Color {255, 255, 255, 38} : ui::Color {0, 0, 0, 28});
            painter.drawRoundedRect(closeR, {closeR.width / 2}, closeBg);
            const ui::Color xColor = m_closeHovered ? ui::Color {255, 255, 255, 255} : theme.text;
            const double pad = 5.5;
            painter.drawLine({closeR.x + pad, closeR.y + pad},
                             {closeR.right() - pad, closeR.bottom() - pad}, xColor, 1.4);
            painter.drawLine({closeR.right() - pad, closeR.y + pad},
                             {closeR.x + pad, closeR.bottom() - pad}, xColor, 1.4);
        }
    }

    void pointerEnter() override
    {
        m_hovered = true;
        requestPaint();
    }

    void pointerMove(const ui::PointerEvent &event) override
    {
        const bool overClose = closeRect().contains(event.position);
        if (overClose != m_closeHovered) {
            m_closeHovered = overClose;
            requestPaint();
        }
    }

    void pointerLeave() override
    {
        m_hovered = false;
        m_closeHovered = false;
        requestPaint();
    }

    void pointerRelease(const ui::PointerEvent &event) override
    {
        if (event.button != ui::MouseButton::Left)
            return;
        if (closeRect().contains(event.position)) {
            if (m_onClose)
                m_onClose(m_windowId);
        } else if (localRect().contains(event.position)) {
            if (m_onActivate)
                m_onActivate(m_windowId);
        }
    }

private:
    ui::RectF thumbArea() const
    {
        const ui::RectF r = localRect();
        const double top = kCardPadding + kHeaderHeight + 6;
        return {kCardPadding, top, std::max(1.0, r.width - 2 * kCardPadding),
                std::max(1.0, r.height - top - kCardPadding)};
    }

    ui::RectF closeRect() const
    {
        const ui::RectF r = localRect();
        return {r.width - kCardPadding - kCloseSize, kCardPadding + (kHeaderHeight - kCloseSize) / 2,
                kCloseSize, kCloseSize};
    }

    uint64_t m_windowId = 0;
    bool m_active = false;
    bool m_hovered = false;
    bool m_closeHovered = false;
    FileThemeIcon *m_fallbackIcon = nullptr;
    ui::Label *m_title = nullptr;
    ui::Image m_thumbnail;
    std::function<void(uint64_t)> m_onActivate;
    std::function<void(uint64_t)> m_onClose;
};

class DockWindowPreview::Content final : public ui::View
{
public:
    explicit Content(std::function<void()> onDismiss)
        : m_onDismiss(std::move(onDismiss))
    {
        setName("dock-window-preview-content");
    }

    bool acceptsFocus() const override { return true; }

protected:
    bool keyPress(const ui::KeyEvent &event) override
    {
        if (event.key == ui::key::Escape) {
            if (m_onDismiss)
                m_onDismiss();
            return true;
        }
        return false;
    }

private:
    std::function<void()> m_onDismiss;
};

class DockWindowPreview::Animation final : public ui::FrameClient
{
public:
    Animation(ui::Window *window, ui::View *target, ui::PointF offset,
              ShellWindow *popup, const base::Rect &region, int radius,
              const render::GlassParams &baseGlass, const ui::Path &shape)
        : FrameClient(window)
        , m_target(target)
        , m_offset(offset)
        , m_popup(popup)
        , m_region(region)
        , m_radius(radius)
        , m_baseGlass(baseGlass)
        , m_shape(shape)
    {
        apply(0.0);
        start(1.0, 180.0, {});
    }

    void start(double to, double durationMs, std::function<void()> onFinished)
    {
        m_from = m_current;
        m_to = to;
        m_durationMs = std::max(1.0, durationMs);
        m_startNs = 0;
        m_onFinished = std::move(onFinished);
        startTicking();
    }

protected:
    void tick(uint64_t frameTimeNs) override
    {
        if (m_startNs == 0)
            m_startNs = frameTimeNs;
        const double elapsedMs = double(frameTimeNs - m_startNs) / 1e6;
        const double t = std::clamp(elapsedMs / m_durationMs, 0.0, 1.0);
        const double eased = m_to >= m_from
                ? 1.0 - std::pow(1.0 - t, 3.0)
                : 1.0 - std::pow(1.0 - t, 2.0);
        m_current = m_from + (m_to - m_from) * eased;
        apply(m_current);
        if (t >= 1.0) {
            stopTicking();
            auto finished = std::exchange(m_onFinished, {});
            if (finished)
                finished();
        }
    }

private:
    void apply(double progress)
    {
        if (m_target) {
            m_target->setOpacity(progress);
            const double scale = 0.94 + 0.06 * progress;
            m_target->setTransform({{m_offset.x * (1.0 - progress), m_offset.y * (1.0 - progress)}, scale});
        }
        if (m_popup) {
            render::GlassParams glass = m_baseGlass;
            glass.opacity = float(progress);
            m_popup->setBackgroundBlur(m_region, m_radius, glass, m_shape);
        }
    }

    ui::View *m_target = nullptr;
    ui::PointF m_offset;
    ShellWindow *m_popup = nullptr;
    base::Rect m_region;
    int m_radius = 0;
    render::GlassParams m_baseGlass;
    ui::Path m_shape;
    uint64_t m_startNs = 0;
    double m_from = 0.0;
    double m_to = 1.0;
    double m_current = 0.0;
    double m_durationMs = 180.0;
    std::function<void()> m_onFinished;
};

DockWindowPreview::DockWindowPreview(DockWindow *dock, Shell *shell)
    : m_dock(dock)
    , m_shell(shell)
{
}

DockWindowPreview::~DockWindowPreview()
{
    onHidden = nullptr;
    if (m_showToken)
        *m_showToken = false;
    m_animation.reset();
    m_window.reset();
}

bool DockWindowPreview::isShown() const
{
    return m_window && !m_window->isHidden() && !m_closing;
}

void DockWindowPreview::hide()
{
    m_appId.clear();
    if (m_showToken)
        *m_showToken = false;
    if (!m_window || m_window->isHidden() || m_closing)
        return;
    if (m_animation) {
        m_closing = true;
        m_animation->start(0.0, 140.0, [this] { finishHide(); });
        return;
    }
    finishHide();
}

void DockWindowPreview::finishHide()
{
    m_closing = false;
    m_animation.reset();
    if (m_window)
        m_window->hide();
    if (onHidden)
        onHidden();
}

void DockWindowPreview::show(const std::string &appId, const std::string &iconName,
                             const std::vector<DockModel::WindowInfo> &windows,
                             const base::PointF &target, double farSide)
{
    if (windows.empty()) {
        hide();
        return;
    }
    m_appId = appId;

    const DockSettings::Direction direction = m_dock->dock().settings().direction();
    const bool across = direction != DockSettings::Bottom;
    const ui::Theme &theme = ui::Theme::current();

    const base::Rect dockGeom = m_dock->window()->geometry();
    const Shell::Output *output = m_shell->output({});
    base::Rect available = output ? m_shell->workArea(*output) : base::Rect();
    available.translate(-dockGeom.x(), -dockGeom.y());

    TaskWindows &taskWindows = m_shell->taskWindows();
    const int count = int(windows.size());
    std::vector<double> cardWidths(size_t(count), 216.0);
    for (int i = 0; i < count; ++i) {
        if (const TaskWindow *tw = taskWindows.window(windows[size_t(i)].id);
            tw && tw->geometry.width() > 0 && tw->geometry.height() > 0) {
            const double aspect = double(tw->geometry.width()) / double(tw->geometry.height());
            const double thumbW = std::clamp(std::round(kThumbHeight * aspect),
                                             kCardMinWidth - 2 * kCardPadding,
                                             kCardMaxWidth - 2 * kCardPadding);
            cardWidths[size_t(i)] = thumbW + 2 * kCardPadding;
        }
    }

    // Wrap cards into rows that fit comfortably inside the output's work area.
    const double maxRowW = std::max(360.0, available.width() - 2 * kOuterPadding - 48.0);
    struct RowSlice {
        int start = 0;
        int end = 0;
        double width = 0;
    };
    std::vector<RowSlice> rowSlices;
    int idx = 0;
    while (idx < count) {
        RowSlice slice {idx, idx, 0.0};
        while (slice.end < count) {
            const double nextW = slice.width + (slice.end > slice.start ? kCardGap : 0.0) + cardWidths[size_t(slice.end)];
            if (slice.end > slice.start && nextW > maxRowW)
                break;
            slice.width = nextW;
            ++slice.end;
        }
        rowSlices.push_back(slice);
        idx = slice.end;
    }

    double maxContentRowW = 0;
    for (const RowSlice &s : rowSlices)
        maxContentRowW = std::max(maxContentRowW, s.width);

    ui::BubbleShape bubble;
    bubble.radius = componentRadius(ShellComponent::DockTooltip, theme.bigRadius);
    bubble.continuousCorners = true;
    bubble.arrowEdge = across ? ui::BubbleShape::Edge::None : ui::BubbleShape::Edge::Bottom;

    const int rows = int(rowSlices.size());
    const double contentW = maxContentRowW + 2 * kOuterPadding;
    const double contentH = rows * kCardHeight + (rows - 1) * kCardGap + 2 * kOuterPadding;
    const double width = std::ceil(std::max(contentW, across ? 0.0 : bubble.minimumEdgeLength()));
    const double height = std::ceil(contentH + (across ? 0.0 : bubble.arrowLength));

    const double gap = theme.smallSpacing + (across ? bubble.arrowLength : 0.0);

    double x = 0;
    double y = 0;
    if (across) {
        x = direction == DockSettings::Left ? farSide + gap : farSide - gap - width;
        y = std::round(std::clamp(target.y() - height / 2, double(available.y()),
                                  std::max(double(available.y()), available.y() + available.height() - height)));
    } else {
        x = std::round(std::clamp(target.x() - width / 2, double(available.x()),
                                  std::max(double(available.x()), available.x() + available.width() - width)));
        y = farSide - gap - height;
    }
    bubble.width = width;
    bubble.height = height;
    bubble.arrowPosition = across ? target.y() - y : target.x() - x;
    const ui::RectF body = bubble.bodyRect();

    ui::PopupPlacement placement;
    placement.anchorRect = {x, y, 1, 1};
    placement.anchor = ui::PopupAnchor::TopLeft;
    placement.gravity = ui::PopupAnchor::BottomRight;
    placement.flipX = placement.flipY = placement.slide = false;

    if (m_showToken)
        *m_showToken = false;
    m_showToken = std::make_shared<bool>(true);

    m_closing = false;
    m_animation.reset();
    m_window.reset();
    m_window = ui::Window::createPopup(m_dock->window()->window(), placement, true);
    m_window->onCloseRequested = [this] { hide(); };

    auto content = std::make_unique<Content>([this] { hide(); });
    content->setLayered(true);
    ui::View *contentRaw = content.get();
    DockModel &model = m_dock->dock().applications();

    std::weak_ptr<bool> token = m_showToken;
    for (int r = 0; r < rows; ++r) {
        const RowSlice &slice = rowSlices[size_t(r)];
        double cursorX = body.x + (body.width - slice.width) / 2;
        const double rowY = body.y + kOuterPadding + r * (kCardHeight + kCardGap);
        for (int i = slice.start; i < slice.end; ++i) {
            const DockModel::WindowInfo &info = windows[size_t(i)];
            const double cardW = cardWidths[size_t(i)];
            Card *card = content->addChild<Card>(
                    info.id, info.title.empty() ? appId : info.title, iconName, info.active,
                    [this, &model](uint64_t winId) {
                        if (m_closing)
                            return;
                        hide();
                        model.activateWindow(winId);
                    },
                    [this, &taskWindows](uint64_t winId) {
                        if (m_closing)
                            return;
                        taskWindows.close(winId);
                        hide();
                    });
            card->setGeometry({cursorX, rowY, cardW, kCardHeight});
            cursorX += cardW + kCardGap;

            const double dpiScale = output ? std::max(1.0, output->scale) : 1.0;
            const int snapMaxPx = std::max(480, int(std::ceil(std::max(cardW, kThumbHeight) * dpiScale * 2.0)));
            taskWindows.requestWindowSnapshot(
                    info.id,
                    [token, card](const ui::Bitmap &bitmap) {
                        if (const auto live = token.lock(); live && *live && !bitmap.isNull())
                            card->setThumbnail(bitmap);
                    },
                    snapMaxPx);
        }
    }

    m_window->setContentView(std::move(content));
    m_window->resize({width, height});
    m_window->show();

    ShellWindow *popup =
            m_shell->host()->windowFor(static_cast<ui::EmbeddedWindow *>(m_window.get()));
    const render::GlassParams glass =
            componentGlass(ShellComponent::MenubarPanel,
                           theme.darkMode ? popupGlass(0.17, 0.17, 0.19, 0.6) : popupGlass(1, 1, 1, 0.6),
                           theme.darkMode);
    const base::Rect region(int(std::floor(body.x)), int(std::floor(body.y)), int(std::ceil(body.width)),
                            int(std::ceil(body.height)));
    const int radius = int(std::lround(std::min(bubble.radius, std::min(body.width, body.height) / 2)));

    ui::PointF slideOffset {0, 10};
    if (direction == DockSettings::Left)
        slideOffset = {-10, 0};
    else if (direction == DockSettings::Right)
        slideOffset = {10, 0};
    m_animation = std::make_unique<Animation>(m_window.get(), contentRaw, slideOffset,
                                              popup, region, radius, glass, bubble.path());
}

} // namespace cutefish::shell
