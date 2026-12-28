// SPDX-License-Identifier: BSD-3-Clause

#include "installer.h"

#include "theme.h"
#include "util.h"
#include "widgets.h"

#include "base/i18n.h"
#include "ui/application.h"
#include "ui/event.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/theme.h"
#include "ui/window_header.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace fs = std::filesystem;
using namespace cutefish::ui;
using cutefish::i18n::format;
using cutefish::i18n::tr;

namespace store {
namespace {

RectF insetRect(RectF r, double d)
{
    return {r.x + d, r.y + d, std::max(0.0, r.width - 2.0 * d), std::max(0.0, r.height - 2.0 * d)};
}

std::string formatBytes(uint64_t bytes)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    if (bytes >= 1024ULL * 1024 * 1024)
        oss << (static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0)) << " GB";
    else if (bytes >= 1024ULL * 1024)
        oss << (static_cast<double>(bytes) / (1024.0 * 1024.0)) << " MB";
    else if (bytes >= 1024ULL)
        oss << (static_cast<double>(bytes) / 1024.0) << " KB";
    else
        return std::to_string(bytes) + " B";
    return oss.str();
}

std::string parseFlatpakRefAppId(const std::string& path)
{
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("Name=", 0) == 0) {
            std::string id = line.substr(5);
            while (!id.empty() && (id.back() == '\r' || id.back() == '\n' || id.back() == ' '))
                id.pop_back();
            return id;
        }
    }
    return {};
}

std::string findLocalFlatpakIcon(const std::string& appId)
{
    if (appId.empty())
        return {};
    std::error_code ec;
    const std::vector<std::string> roots = {
        "/Apps/flatpak",
        "/var/lib/flatpak",
        util::dataHome() + "/flatpak",
    };
    for (const std::string& root : roots) {
        const fs::path appstream = fs::path(root) / "appstream";
        if (fs::is_directory(appstream, ec)) {
            for (const auto& remote : fs::directory_iterator(appstream, ec)) {
                if (!remote.is_directory(ec))
                    continue;
                for (const char* sz : {"128x128", "64x64"}) {
                    const fs::path p = remote.path() / "x86_64/active/icons" / sz / (appId + ".png");
                    if (fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0)
                        return p.string();
                }
            }
        }
        for (const char* rel : {
                 "exports/share/icons/hicolor/256x256/apps/",
                 "exports/share/icons/hicolor/128x128/apps/",
                 "exports/share/icons/hicolor/scalable/apps/",
             }) {
            for (const char* ext : {".png", ".svg"}) {
                const fs::path p = fs::path(root) / (std::string(rel) + appId + ext);
                if (fs::is_regular_file(p, ec) && fs::file_size(p, ec) > 0)
                    return p.string();
            }
        }
    }
    return {};
}

std::string parseFlatpakRefTitle(const std::string& path)
{
    std::ifstream in(path);
    std::string line;
    std::string title, name;
    while (std::getline(in, line)) {
        if (line.rfind("Title=", 0) == 0)
            title = line.substr(6);
        else if (line.rfind("Name=", 0) == 0)
            name = line.substr(5);
    }
    if (!title.empty())
        return title;
    if (!name.empty()) {
        size_t dot = name.rfind('.');
        return dot != std::string::npos ? name.substr(dot + 1) : name;
    }
    return fs::path(path).stem().string();
}

} // namespace

// Interactive macOS .dmg-style drag-and-drop canvas:
// [ App Icon ]   --->   [ Apps Folder ]
class InstallerWindow::DragCanvas : public View
{
public:
    DragCanvas()
    {
        setTracksHover(true);

        m_folderImage = addChild<ImageView>();
        m_folderImage->setFillMode(ImageView::FillMode::PreserveAspectFit);
        std::error_code ec;
        for (const char* p : {"/System/Resources/icons/Cutefish/places/scalable/folder.svg",
                              "/usr/share/icons/Cutefish/places/scalable/folder.svg"}) {
            if (fs::is_regular_file(p, ec)) {
                m_folderPath = p;
                break;
            }
        }
        for (const char* p : {"/System/Resources/icons/Cutefish/places/scalable/folder-open.svg",
                              "/usr/share/icons/Cutefish/places/scalable/folder-open.svg"}) {
            if (fs::is_regular_file(p, ec)) {
                m_folderOpenPath = p;
                break;
            }
        }
        if (!m_folderPath.empty()) {
            m_folderImage->setSource(m_folderPath);
            m_folderImage->setVisible(true);
        } else {
            m_folderImage->setVisible(false);
        }

        m_appImage = addChild<ImageView>();
        m_appImage->setFillMode(ImageView::FillMode::PreserveAspectFit);
        m_appImage->setCornerRadius(14);
        m_appImage->setVisible(false);

        m_appLetter = addChild<Label>();
        m_appLetter->setFontSize(34);
        m_appLetter->setWeight(700);
        m_appLetter->setTextAlignment(Label::TextAlignment::Center);
        m_appLetter->setVerticallyCentered(true);
        m_appLetter->setColor(Color::rgb(0xFFFFFF));

        m_appNameLabel = addChild<Label>();
        m_appNameLabel->setFontSize(12);
        m_appNameLabel->setWeight(600);
        m_appNameLabel->setTextAlignment(Label::TextAlignment::Center);
        m_appNameLabel->setElide(Label::Elide::Right);
        m_appNameLabel->setColor(colors::text());

        m_targetLabel = addChild<Label>("Apps");
        m_targetLabel->setFontSize(12);
        m_targetLabel->setWeight(600);
        m_targetLabel->setTextAlignment(Label::TextAlignment::Center);
        m_targetLabel->setColor(colors::text());
    }

    std::function<void()> onDropped;

    void setApp(const std::string& name, const std::string& iconPath, bool isFlatpak)
    {
        m_name = name;
        m_isFlatpak = isFlatpak;
        m_appNameLabel->setText(name);
        m_appLetter->setText(firstCharacter(name));
        if (!iconPath.empty()) {
            m_appImage->setSource(iconPath);
            m_appImage->setVisible(true);
            m_appLetter->setVisible(false);
        } else {
            m_appImage->setSource({});
            m_appImage->setVisible(false);
            m_appLetter->setVisible(true);
        }
        requestLayout();
        requestPaint();
    }

    void setLocked(bool locked)
    {
        m_locked = locked;
        if (locked) {
            m_dragging = false;
            m_overTarget = false;
        }
        requestLayout();
        requestPaint();
    }

    void setDone(bool done)
    {
        m_done = done;
        requestPaint();
    }

    bool acceptsPointer() const override { return !m_locked; }

protected:
    RectF homeIconRect() const
    {
        const RectF r = localRect();
        const double cy = r.height * 0.44;
        return {r.width * 0.23 - 42, cy - 42, 84, 84};
    }

    RectF targetFolderRect() const
    {
        const RectF r = localRect();
        const double cy = r.height * 0.44;
        return {r.width * 0.77 - 44, cy - 40, 88, 80};
    }

    RectF currentIconRect() const
    {
        if (!m_dragging)
            return homeIconRect();
        return {m_dragPos.x - m_grabOffset.x, m_dragPos.y - m_grabOffset.y, 84, 84};
    }

    void layout() override
    {
        const RectF iconR = currentIconRect();
        const RectF homeR = homeIconRect();
        const RectF targetR = targetFolderRect();

        m_appImage->setGeometry({iconR.x + 8, iconR.y + 8, iconR.width - 16, iconR.height - 16});
        m_appLetter->setGeometry(iconR);
        m_folderImage->setGeometry(targetR);
        m_appNameLabel->setGeometry({homeR.x - 36, homeR.y + homeR.height + 12, homeR.width + 72, 20});
        m_targetLabel->setGeometry({targetR.x - 24, targetR.y + targetR.height + 12, targetR.width + 48, 20});
    }

    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        const bool dark = Theme::current().dark;
        const Color accent = colors::accent().resolve();

        // Outer macOS installer stage card
        painter.fillRoundedRect(r, 14, colors::card().resolve());
        painter.strokeRoundedRect(insetRect(r, 0.5), 13.5, colors::separator().resolve(), 1.0);

        const RectF homeR = homeIconRect();
        const RectF targetR = targetFolderRect();
        const RectF iconR = currentIconRect();

        // Subtle origin slot while dragging
        if (m_dragging) {
            painter.fillRoundedRect(homeR, 18,
                                    dark ? Color::rgb(0xFFFFFF).withAlpha(0.05)
                                         : Color::rgb(0x000000).withAlpha(0.04));
            painter.strokeRoundedRect(insetRect(homeR, 1.0), 17,
                                      dark ? Color::rgb(0xFFFFFF).withAlpha(0.14)
                                           : Color::rgb(0x000000).withAlpha(0.12),
                                      1.2);
        }

        // Center arrow indicator
        const double midY = homeR.y + homeR.height * 0.5;
        const double midX = r.width * 0.5;
        const Color arrowCol = m_overTarget
            ? accent
            : (m_dragging ? accent.withAlpha(0.78)
                          : (dark ? Color::rgb(0xFFFFFF).withAlpha(0.28)
                                  : Color::rgb(0x000000).withAlpha(0.22)));
        painter.fillRoundedRect({midX - 24, midY - 2, 38, 4}, 2, arrowCol);
        painter.fillRoundedRect({midX + 8, midY - 8, 12, 4}, 2, arrowCol);
        painter.fillRoundedRect({midX + 8, midY + 4, 12, 4}, 2, arrowCol);
        painter.fillRoundedRect({midX + 14, midY - 4, 8, 8}, 4, arrowCol);

        // Drop target highlight ring around Apps folder
        if (m_overTarget || m_done) {
            const Color glow = m_done ? Color::rgb(0x28C840) : accent;
            const RectF ring = insetRect(targetR, -10.0);
            painter.fillRoundedRect(ring, 20, glow.withAlpha(dark ? 0.18 : 0.12));
            painter.strokeRoundedRect(insetRect(ring, 1.0), 19, glow.withAlpha(0.85), 2.0);
        }

        // Fallback folder drawing only when Cutefish folder.svg is unavailable
        if (!m_folderImage->isVisible()) {
            const Color tabCol = m_done ? Color::rgb(0x24A83B) : Color::rgb(0x1668E3);
            const Color topCol = m_done ? Color::rgb(0x4CD964) : Color::rgb(0x47B8FF);
            const Color botCol = m_done ? Color::rgb(0x20A53A) : Color::rgb(0x1266E8);
            const Color rimCol = m_done ? Color::rgb(0x146E24) : Color::rgb(0x072F73);

            const RectF tab{targetR.x + 2, targetR.y + 4, 34, 18};
            painter.fillRoundedRect(tab, 6, tabCol);
            const RectF back{targetR.x + 2, targetR.y + 12, targetR.width - 4, targetR.height - 14};
            painter.fillRoundedRect(back, 12, tabCol);
            const RectF front{targetR.x, targetR.y + 19, targetR.width, targetR.height - 19};
            painter.fillRoundedRect(front, 13, LinearGradient::vertical(front, topCol, botCol));
            painter.strokeRoundedRect(insetRect(front, 0.6), 12.4, rimCol.withAlpha(0.65), 1.2);

            const double gx = front.x + front.width * 0.5 - 12;
            const double gy = front.y + front.height * 0.5 - 11;
            const Color emblem = Color::rgb(0xFFFFFF).withAlpha(0.85);
            painter.fillRoundedRect({gx, gy, 10, 10}, 3, emblem);
            painter.fillRoundedRect({gx + 14, gy, 10, 10}, 3, emblem);
            painter.fillRoundedRect({gx, gy + 14, 10, 10}, 3, emblem);
            painter.fillRoundedRect({gx + 14, gy + 14, 10, 10}, 3, emblem);
        }

        // Draw draggable App icon tile
        if (!m_done) {
            if (!m_appImage->isVisible()) {
                const Color topC = m_isFlatpak ? Color::rgb(0x4A90E2) : Color::rgb(0x7B61FF);
                const Color botC = m_isFlatpak ? Color::rgb(0x1E5CC7) : Color::rgb(0x4F35D6);
                painter.fillRoundedRect(iconR, 18, LinearGradient::vertical(iconR, topC, botC));
                painter.strokeRoundedRect(insetRect(iconR, 0.5), 17.5,
                                          m_dragging ? accent.withAlpha(0.75) : Color::rgb(0xFFFFFF).withAlpha(0.22),
                                          m_dragging ? 1.5 : 1.0);
            } else {
                painter.fillRoundedRect(iconR, 18,
                                        dark ? Color::rgb(0xFFFFFF).withAlpha(m_dragging ? 0.10 : 0.06)
                                             : Color::rgb(0x000000).withAlpha(m_dragging ? 0.06 : 0.03));
                painter.strokeRoundedRect(insetRect(iconR, 0.5), 17.5,
                                          m_dragging ? accent.withAlpha(0.65) : colors::separator().resolve(),
                                          m_dragging ? 1.5 : 1.0);
            }
        }
    }

    void pointerPress(const PointerEvent& event) override
    {
        if (m_locked || m_done || event.button != MouseButton::Left)
            return;
        const RectF homeR = homeIconRect();
        if (homeR.contains(event.position)) {
            m_dragging = true;
            m_grabOffset = {event.position.x - homeR.x, event.position.y - homeR.y};
            m_dragPos = event.position;
            m_overTarget = false;
            requestLayout();
            requestPaint();
        }
    }

    void pointerMove(const PointerEvent& event) override
    {
        if (!m_dragging)
            return;
        m_dragPos = event.position;
        const RectF iconR = currentIconRect();
        const PointF center{iconR.x + iconR.width * 0.5, iconR.y + iconR.height * 0.5};
        const RectF hitZone = insetRect(targetFolderRect(), -18.0);
        const bool nowOver = hitZone.contains(center);
        if (nowOver != m_overTarget) {
            m_overTarget = nowOver;
            if (!m_folderPath.empty())
                m_folderImage->setSource((m_overTarget && !m_folderOpenPath.empty())
                                             ? m_folderOpenPath
                                             : m_folderPath);
        }
        requestLayout();
        requestPaint();
    }

    void pointerRelease(const PointerEvent&) override
    {
        if (!m_dragging)
            return;
        const bool dropped = m_overTarget;
        m_dragging = false;
        m_overTarget = false;
        if (!m_folderPath.empty())
            m_folderImage->setSource(m_folderPath);
        requestLayout();
        requestPaint();
        if (dropped && onDropped)
            onDropped();
    }

private:
    ImageView* m_appImage = nullptr;
    ImageView* m_folderImage = nullptr;
    Label* m_appLetter = nullptr;
    Label* m_appNameLabel = nullptr;
    Label* m_targetLabel = nullptr;
    std::string m_folderPath;
    std::string m_folderOpenPath;
    std::string m_name;
    bool m_isFlatpak = false;
    bool m_locked = false;
    bool m_done = false;
    bool m_dragging = false;
    bool m_overTarget = false;
    PointF m_grabOffset{};
    PointF m_dragPos{};
};

class InstallerWindow::Root : public View
{
public:
    Root()
    {
        setTracksHover(false);
        m_header = addChild<WindowHeader>(metrics::headerHeight);
        m_header->setContentUnderButtons(true);
    }

    std::function<void()> onLayout;
    std::function<void()> onEnter;
    int progress = 0;
    bool showProgress = false;

    bool acceptsFocus() const override { return true; }

protected:
    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        painter.fillRect(r, colors::window().resolve());

        if (showProgress) {
            const RectF bar{24, r.height - 62, r.width - 48, 5};
            painter.fillRoundedRect(bar, 2.5, colors::tint().resolve());
            const double frac = std::clamp(progress / 100.0, 0.04, 1.0);
            painter.fillRoundedRect({bar.x, bar.y, bar.width * frac, bar.height},
                                    2.5, colors::accent().resolve());
        }
    }

    void layout() override
    {
        const RectF r = localRect();
        m_header->setGeometry({0, 0, r.width, metrics::headerHeight});
        if (onLayout)
            onLayout();
    }

    bool keyPress(const KeyEvent& event) override
    {
        if (event.key == 0xff0d || event.key == 0xff8d) { // Return / KP_Enter
            if (onEnter) {
                onEnter();
                return true;
            }
        }
        return false;
    }

private:
    WindowHeader* m_header = nullptr;
};

bool InstallerWindow::isSupportedFile(const std::string& path)
{
    const std::string ext = util::lower(fs::path(path).extension().string());
    return ext == ".appimage" || ext == ".flatpak" || ext == ".flatpakref" || ext == ".flatpakrepo";
}

InstallerWindow::InstallerWindow(std::string filePath, std::function<void()> onInstalled,
                                 bool quitOnClose)
    : m_filePath(std::move(filePath))
    , m_onInstalled(std::move(onInstalled))
{
    m_window.setTitle(tr("Install Application"));
    m_window.setBackgroundColor(colors::window());
    m_window.setMinimumSize({480, 340});
    m_window.resize({540, 376});

    auto closeSelf = [this, quitOnClose] {
        if (quitOnClose)
            Application::instance()->quit();
        else
            m_window.hide();
    };
    m_window.onCloseRequested = closeSelf;

    auto root = std::make_unique<Root>();
    m_root = root.get();

    m_titleLabel = m_root->addChild<Label>(tr("Install Application"));
    m_titleLabel->setFontSize(17);
    m_titleLabel->setWeight(700);
    m_titleLabel->setColor(colors::text());
    m_titleLabel->setElide(Label::Elide::Right);

    m_subtitleLabel = m_root->addChild<Label>();
    m_subtitleLabel->setFontSize(12);
    m_subtitleLabel->setColor(colors::secondary());
    m_subtitleLabel->setElide(Label::Elide::Right);

    m_canvas = m_root->addChild<DragCanvas>();
    m_canvas->onDropped = [this] { startInstall(); };

    m_hintLabel = m_root->addChild<Label>(tr("Drag the app to Apps to install"));
    m_hintLabel->setFontSize(12);
    m_hintLabel->setColor(colors::secondary());
    m_hintLabel->setElide(Label::Elide::Right);

    m_scopeBtn = m_root->addChild<PillButton>();
    m_scopeBtn->setText(tr("Just me"));
    m_scopeBtn->setStyle(PillButton::Style::Tinted);
    m_scopeBtn->setButtonWidth(124);
    m_scopeBtn->setFontSize(11.5);
    m_scopeBtn->onClicked = [this]() {
        m_systemWide = !m_systemWide;
        m_scopeBtn->setText(m_systemWide ? tr("All users") : tr("Just me"));
    };

    m_secondaryBtn = m_root->addChild<PillButton>();
    m_secondaryBtn->setText(tr("Cancel"));
    m_secondaryBtn->setStyle(PillButton::Style::Tinted);
    m_secondaryBtn->setButtonWidth(88);
    m_secondaryBtn->setFontSize(12);
    m_secondaryBtn->onClicked = [this, closeSelf] {
        if (m_phase == Phase::Installing)
            cancelInstall();
        else
            closeSelf();
    };

    m_primaryBtn = m_root->addChild<PillButton>();
    m_primaryBtn->setText(tr("Install"));
    m_primaryBtn->setStyle(PillButton::Style::Filled);
    m_primaryBtn->setButtonWidth(96);
    m_primaryBtn->setFontSize(12);
    m_primaryBtn->onClicked = [this, closeSelf] {
        if (m_phase == Phase::Ready || m_phase == Phase::Failed) {
            startInstall();
        } else if (m_phase == Phase::Done) {
            if (!m_installedAppImageId.empty())
                appimage::launch(m_installedAppImageId);
            closeSelf();
        }
    };

    m_root->onEnter = [this] {
        if (m_phase == Phase::Ready)
            startInstall();
    };

    m_root->onLayout = [this] {
        const RectF r = m_root->localRect();
        const double pad = 24;
        m_titleLabel->setGeometry({pad, 44, r.width - pad * 2, 24});
        m_subtitleLabel->setGeometry({pad, 69, r.width - pad * 2, 18});
        m_canvas->setGeometry({pad, 98, r.width - pad * 2, r.height - 178});

        const double footerY = r.height - 46;
        const double priW = m_primaryBtn->isVisible() ? m_primaryBtn->sizeHint().width : 0.0;
        const double secW = m_secondaryBtn->isVisible() ? m_secondaryBtn->sizeHint().width : 0.0;
        const double scpW = (m_scopeBtn && m_scopeBtn->isVisible()) ? m_scopeBtn->sizeHint().width : 0.0;
        double rightX = r.width - pad;
        if (priW > 0) {
            rightX -= priW;
            m_primaryBtn->setGeometry({rightX, footerY, priW, 30});
            rightX -= 8;
        }
        if (scpW > 0) {
            rightX -= scpW;
            m_scopeBtn->setGeometry({rightX, footerY, scpW, 30});
            rightX -= 8;
        }
        if (secW > 0) {
            rightX -= secW;
            m_secondaryBtn->setGeometry({rightX, footerY, secW, 30});
            rightX -= 10;
        }
        m_hintLabel->setGeometry({pad, footerY + 5, std::max(60.0, rightX - pad), 20});
    };

    m_window.setContentView(std::move(root));

    inspectPackage();
    updatePhaseUi();
}

InstallerWindow::~InstallerWindow()
{
    *m_alive = false;
    if (m_cancelHandle)
        m_cancelHandle();
    if (!m_previewTempDir.empty()) {
        std::error_code ec;
        fs::remove_all(m_previewTempDir, ec);
    }
}

void InstallerWindow::show()
{
    m_window.show();
}

void InstallerWindow::inspectPackage()
{
    const std::string ext = util::lower(fs::path(m_filePath).extension().string());
    std::error_code ec;
    const uint64_t fsz = fs::is_regular_file(m_filePath, ec) ? fs::file_size(m_filePath, ec) : 0;

    if (ext == ".appimage") {
        m_kind = Kind::AppImage;
        appimage::PreviewInfo prev = appimage::extractPreview(m_filePath);
        m_appName = prev.name;
        m_iconPath = prev.tempIconPath;
        m_previewTempDir = prev.tempDir;

        if (!prev.inspection.valid) {
            m_phase = Phase::Failed;
            m_statusText = prev.inspection.error;
            m_subtitle = tr("Invalid AppImage file");
        } else {
            std::string sub = "AppImage · " + formatBytes(fsz);
            if (prev.inspection.needsFuse3Convert && prev.inspection.hasSquashfs)
                sub += std::string(" · ") + tr("Automatic FUSE3 conversion");
            else if (prev.inspection.isType2)
                sub += std::string(" · ") + tr("Native FUSE3");
            m_subtitle = sub;
        }
    } else if (ext == ".flatpak") {
        m_kind = Kind::FlatpakBundle;
        m_appName = fs::path(m_filePath).stem().string();
        m_iconPath = findLocalFlatpakIcon(m_appName);
        m_subtitle = std::string(tr("Flatpak package")) + " · " + formatBytes(fsz);
    } else if (ext == ".flatpakref") {
        m_kind = Kind::FlatpakRef;
        m_appName = parseFlatpakRefTitle(m_filePath);
        m_iconPath = findLocalFlatpakIcon(parseFlatpakRefAppId(m_filePath));
        m_subtitle = tr("Flatpak reference (installs via remote)");
    } else if (ext == ".flatpakrepo") {
        m_kind = Kind::FlatpakRepo;
        m_appName = fs::path(m_filePath).stem().string();
        m_subtitle = tr("Flatpak repository");
    } else {
        m_kind = Kind::Unknown;
        m_appName = fs::path(m_filePath).filename().string();
        m_subtitle = tr("Unsupported format");
        m_phase = Phase::Failed;
        m_statusText = tr("Use .AppImage, .flatpak, .flatpakref, or .flatpakrepo files.");
    }

    const std::string title = format(tr("Install {name}"), {{"name", m_appName}});
    m_window.setTitle(title);
    m_titleLabel->setText(title);
    m_subtitleLabel->setText(m_subtitle);
    m_canvas->setApp(m_appName, m_iconPath, m_kind != Kind::AppImage);
}

void InstallerWindow::startInstall()
{
    if (m_phase == Phase::Installing || m_kind == Kind::Unknown)
        return;

    m_phase = Phase::Installing;
    m_progress = 4;
    m_statusText = tr("Starting installation…");
    updatePhaseUi();

    auto alive = m_alive;
    auto& loop = Application::instance()->loop();

    auto onProgress = [this, alive](int pct, std::string status) {
        if (!*alive)
            return;
        m_progress = pct;
        if (!status.empty())
            m_statusText = std::move(status);
        m_root->progress = m_progress;
        m_hintLabel->setText(m_statusText);
        m_root->requestPaint();
    };

    if (m_kind == Kind::AppImage) {
        const bool sys = m_systemWide;
        m_cancelHandle = appimage::installFile(
            m_filePath, onProgress,
            [this, alive, sys](bool ok, appimage::AppImageMeta meta, std::string err) {
                if (!*alive)
                    return;
                m_cancelHandle = {};
                if (ok) {
                    m_phase = Phase::Done;
                    m_progress = 100;
                    m_installedAppImageId = meta.id;
                    m_appName = meta.name;
                    m_titleLabel->setText(format(tr("{name} installed"), {{"name", meta.name}}));
                    if (sys) {
                        m_statusText = meta.convertedFuse3
                                           ? tr("Installed for all users (FUSE3)")
                                           : tr("Installed for all users");
                    } else {
                        m_statusText = meta.convertedFuse3
                                           ? tr("Installed for your user (FUSE3)")
                                           : tr("Installed for your user");
                    }
                    if (m_onInstalled)
                        m_onInstalled();
                } else {
                    m_phase = Phase::Failed;
                    m_statusText = err.empty() ? std::string(tr("Failed to install AppImage.")) : err;
                }
                updatePhaseUi();
            },
            loop, {}, {}, {}, {}, sys);
    } else {
        m_cancelHandle = flatpak::installLocal(
            m_filePath, onProgress,
            [this, alive](int code) {
                if (!*alive)
                    return;
                m_cancelHandle = {};
                if (code == 0) {
                    m_phase = Phase::Done;
                    m_progress = 100;
                    m_titleLabel->setText(format(tr("{name} installed"), {{"name", m_appName}}));
                    m_statusText = tr("Flatpak application installed successfully");
                    if (m_onInstalled)
                        m_onInstalled();
                } else if (code == -2) {
                    m_phase = Phase::Ready;
                    m_statusText = tr("Installation canceled");
                } else {
                    m_phase = Phase::Failed;
                    m_statusText = format(tr("Installation failed (exit code {code})"),
                                          {{"code", std::to_string(code)}});
                }
                updatePhaseUi();
            },
            loop, m_systemWide);
    }
}

void InstallerWindow::cancelInstall()
{
    if (m_cancelHandle) {
        m_cancelHandle();
        m_cancelHandle = {};
    }
    m_phase = Phase::Ready;
    m_statusText = tr("Installation canceled");
    updatePhaseUi();
}

void InstallerWindow::updatePhaseUi()
{
    m_root->showProgress = (m_phase == Phase::Installing);
    m_root->progress = m_progress;
    m_canvas->setLocked(m_phase == Phase::Installing || m_phase == Phase::Done);
    m_canvas->setDone(m_phase == Phase::Done);
    if (m_scopeBtn)
        m_scopeBtn->setVisible((m_phase == Phase::Ready || m_phase == Phase::Failed)
                               && m_kind != Kind::Unknown);

    switch (m_phase) {
    case Phase::Ready:
        m_hintLabel->setText(m_statusText.empty()
                                 ? tr("Drag the icon to Apps or click Install")
                                 : m_statusText);
        m_secondaryBtn->setText(tr("Cancel"));
        m_secondaryBtn->setStyle(PillButton::Style::Tinted);
        m_secondaryBtn->setButtonWidth(88);
        m_secondaryBtn->setVisible(true);
        m_primaryBtn->setText(tr("Install"));
        m_primaryBtn->setStyle(PillButton::Style::Filled);
        m_primaryBtn->setButtonWidth(96);
        m_primaryBtn->setInteractive(true);
        m_primaryBtn->setVisible(true);
        break;
    case Phase::Installing:
        m_hintLabel->setText(m_statusText);
        m_secondaryBtn->setText(tr("Cancel"));
        m_secondaryBtn->setStyle(PillButton::Style::Danger);
        m_secondaryBtn->setButtonWidth(88);
        m_secondaryBtn->setVisible(true);
        m_primaryBtn->setVisible(false);
        break;
    case Phase::Done:
        m_hintLabel->setText(m_statusText);
        m_secondaryBtn->setText(tr("Close"));
        m_secondaryBtn->setStyle(PillButton::Style::Tinted);
        m_secondaryBtn->setButtonWidth(84);
        m_secondaryBtn->setVisible(!m_installedAppImageId.empty());
        m_primaryBtn->setText(m_installedAppImageId.empty() ? tr("Done") : tr("Open"));
        m_primaryBtn->setStyle(PillButton::Style::Filled);
        m_primaryBtn->setButtonWidth(96);
        m_primaryBtn->setInteractive(true);
        m_primaryBtn->setVisible(true);
        break;
    case Phase::Failed:
        m_hintLabel->setText(m_statusText);
        m_secondaryBtn->setText(tr("Close"));
        m_secondaryBtn->setStyle(PillButton::Style::Tinted);
        m_secondaryBtn->setButtonWidth(84);
        m_secondaryBtn->setVisible(true);
        m_primaryBtn->setText(tr("Try again"));
        m_primaryBtn->setStyle(PillButton::Style::Filled);
        m_primaryBtn->setButtonWidth(142);
        m_primaryBtn->setInteractive(m_kind != Kind::Unknown);
        m_primaryBtn->setVisible(m_kind != Kind::Unknown);
        break;
    }

    m_root->requestLayout();
    m_root->requestPaint();
}

} // namespace store
