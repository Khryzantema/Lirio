// SPDX-License-Identifier: BSD-3-Clause

#include "window.h"
#include "theme.h"

#include "ui/application.h"
#include "ui/combo_box.h"
#include "ui/event.h"
#include "ui/image_view.h"
#include "ui/label.h"
#include "ui/painter.h"
#include "ui/scroll_view.h"
#include "ui/text_field.h"
#include "ui/window_header.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;
using namespace cutefish::ui;

namespace installer {

namespace {

RectF insetRect(RectF r, double d)
{
    return {r.x + d, r.y + d, std::max(0.0, r.width - 2.0 * d), std::max(0.0, r.height - 2.0 * d)};
}

void clearViewChildren(View* view)
{
    while (!view->children().empty())
        view->takeChild(view->children().back().get());
}

std::string stripParensTitle(const std::string& s)
{
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

std::string labelBeforeColon(const std::string& s)
{
    size_t colon = s.find(':');
    return stripParensTitle(colon == std::string::npos ? s : s.substr(0, colon));
}

std::string readOsVersion()
{
    std::ifstream in("/etc/os-release");
    std::string line;
    while (std::getline(in, line)) {
        if (line.rfind("VERSION_ID=", 0) == 0) {
            std::string v = line.substr(11);
            if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
                v = v.substr(1, v.size() - 2);
            if (!v.empty())
                return v;
        }
    }
    return "0.9.5";
}

// Styled Cutefish action button (Primary, Secondary, or Danger).
class ActionButton : public View
{
public:
    enum class Style { Primary, Secondary, Danger };

    explicit ActionButton(Style style = Style::Secondary)
        : m_style(style)
    {
        setTracksHover(true);
        m_label = addChild<Label>();
        m_label->setFontSize(13);
        m_label->setWeight(600);
        m_label->setTextAlignment(Label::TextAlignment::Center);
        m_label->setVerticallyCentered(true);
        m_label->setFadesWhenDisabled(false);
        updateColors();
    }

    void setStyle(Style style)
    {
        if (m_style == style)
            return;
        m_style = style;
        updateColors();
        requestPaint();
    }

    void setText(const std::string& text)
    {
        m_label->setText(text);
        requestLayout();
        requestPaint();
    }

    double preferredWidth() const
    {
        return std::max(96.0, m_label->sizeHint().width + 36.0);
    }

    bool acceptsPointer() const override { return isEnabled(); }

    std::function<void()> onClicked;

protected:
    void layout() override
    {
        m_label->setGeometry(localRect());
    }

    void enabledChanged() override
    {
        updateColors();
        requestPaint();
    }

    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        const double radius = metrics::buttonRadius;
        const bool enabled = isEnabled();

        if (m_style == Style::Primary || m_style == Style::Danger) {
            Color base = (m_style == Style::Danger)
                ? colors::danger()
                : colors::accent().resolve();
            if (!enabled)
                base = base.withAlpha(0.36);
            else if (m_pressed)
                base = base.withAlpha(0.82);
            else if (m_hovered)
                base = base.withAlpha(0.92);
            painter.fillRoundedRect(r, radius, base);
        } else {
            Color bg = (m_hovered && enabled)
                ? colors::standardButtonHover().resolve()
                : colors::standardButton().resolve();
            if (!enabled)
                bg = bg.withAlpha(0.5);
            painter.fillRoundedRect(r, radius, bg);
            painter.strokeRoundedRect(insetRect(r, 0.5), radius - 0.5,
                                      colors::standardButtonBorder().resolve(), 1.0);
        }
    }

    void pointerEnter() override { m_hovered = true; requestPaint(); }
    void pointerLeave() override { m_hovered = false; m_pressed = false; requestPaint(); }
    void pointerPress(const PointerEvent& e) override
    {
        if (isEnabled() && e.button == MouseButton::Left) {
            m_pressed = true;
            requestPaint();
        }
    }
    void pointerRelease(const PointerEvent& e) override
    {
        const bool fire = m_pressed && isEnabled() && e.button == MouseButton::Left && localRect().contains(e.position);
        m_pressed = false;
        requestPaint();
        if (fire && onClicked)
            onClicked();
    }

private:
    void updateColors()
    {
        if (m_style == Style::Primary || m_style == Style::Danger) {
            m_label->setColor(isEnabled() ? Color::rgb(0xFFFFFF) : Color::rgb(0xFFFFFF).withAlpha(0.65));
        } else {
            m_label->setColor(isEnabled() ? colors::text() : colors::secondary());
        }
    }

    Style m_style;
    Label* m_label = nullptr;
    bool m_hovered = false;
    bool m_pressed = false;
};

// Selectable row inside a Cutefish list card (used for Languages).
class SelectRow : public View
{
public:
    SelectRow()
    {
        setTracksHover(true);
        m_title = addChild<Label>();
        m_title->setFontSize(13);
        m_title->setWeight(500);
        m_title->setElide(Label::Elide::Right);
        m_title->setVerticallyCentered(true);
        m_title->setColor(colors::text());

        m_sub = addChild<Label>();
        m_sub->setFontSize(12);
        m_sub->setElide(Label::Elide::Right);
        m_sub->setVerticallyCentered(true);
        m_sub->setColor(colors::secondary());

        m_check = addChild<Label>("✓");
        m_check->setFontSize(14);
        m_check->setWeight(700);
        m_check->setTextAlignment(Label::TextAlignment::Center);
        m_check->setVerticallyCentered(true);
        m_check->setColor(colors::accent());
        m_check->setVisible(false);
    }

    void setData(const std::string& title, const std::string& sub, bool selected)
    {
        m_title->setText(title);
        m_sub->setText(sub);
        m_selected = selected;
        m_title->setWeight(selected ? 600 : 500);
        m_check->setVisible(selected);
        requestLayout();
        requestPaint();
    }

    void setShowDivider(bool show) { m_divider = show; requestPaint(); }
    bool acceptsPointer() const override { return true; }

    std::function<void()> onClicked;

protected:
    void layout() override
    {
        const RectF r = localRect();
        const double pad = 14;
        const double checkW = 24;
        const double subW = m_sub->text().empty() ? 0 : std::min(190.0, m_sub->sizeHint().width + 8);
        const double titleW = std::max(40.0, r.width - 2 * pad - checkW - subW - 8);
        m_title->setGeometry({pad, 0, titleW, r.height});
        m_sub->setGeometry({pad + titleW + 8, 0, subW, r.height});
        m_check->setGeometry({r.width - pad - checkW, 0, checkW, r.height});
    }

    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        if (m_selected)
            painter.fillRoundedRect(insetRect(r, 2), 8, colors::cardSelected().resolve());
        else if (m_hovered)
            painter.fillRoundedRect(insetRect(r, 2), 8, colors::cardHover().resolve());
        if (m_divider && !m_selected)
            painter.fillRect({14, r.height - 1, r.width - 28, 1}, colors::separator().resolve());
    }

    void pointerEnter() override { m_hovered = true; requestPaint(); }
    void pointerLeave() override { m_hovered = false; requestPaint(); }
    void pointerPress(const PointerEvent& e) override
    {
        if (e.button == MouseButton::Left && onClicked)
            onClicked();
    }

private:
    Label* m_title = nullptr;
    Label* m_sub = nullptr;
    Label* m_check = nullptr;
    bool m_selected = false;
    bool m_hovered = false;
    bool m_divider = false;
};

// Selectable Disk card with radio indicator, size, model, and transport badge.
class DiskCard : public View
{
public:
    DiskCard()
    {
        setTracksHover(true);
        m_model = addChild<Label>();
        m_model->setFontSize(14);
        m_model->setWeight(600);
        m_model->setElide(Label::Elide::Right);
        m_model->setColor(colors::text());

        m_details = addChild<Label>();
        m_details->setFontSize(12);
        m_details->setElide(Label::Elide::Right);
        m_details->setColor(colors::secondary());

        m_size = addChild<Label>();
        m_size->setFontSize(14);
        m_size->setWeight(700);
        m_size->setTextAlignment(Label::TextAlignment::Right);
        m_size->setVerticallyCentered(true);
        m_size->setColor(colors::text());
    }

    void setDisk(const DiskInfo& disk, const std::string& removableBadge, bool selected)
    {
        m_selected = selected;
        m_model->setText(disk.model.empty() ? disk.name : disk.model);
        std::string info = disk.path;
        if (!disk.tran.empty()) {
            std::string up = disk.tran;
            std::transform(up.begin(), up.end(), up.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
            info += "  ·  " + up;
        }
        if (disk.removable && !removableBadge.empty())
            info += "  ·  " + removableBadge;
        m_details->setText(info);
        m_size->setText(disk.sizeHuman());
        requestLayout();
        requestPaint();
    }

    bool acceptsPointer() const override { return true; }
    std::function<void()> onClicked;

protected:
    void layout() override
    {
        const RectF r = localRect();
        const double sizeW = 92;
        const double left = 48;
        const double textW = std::max(60.0, r.width - left - sizeW - 20);
        m_model->setGeometry({left, 13, textW, 20});
        m_details->setGeometry({left, 35, textW, 18});
        m_size->setGeometry({r.width - sizeW - 16, 0, sizeW, r.height});
    }

    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        const Color bg = m_selected
            ? colors::cardSelected().resolve()
            : (m_hovered ? colors::cardHover().resolve() : colors::card().resolve());
        painter.fillRoundedRect(r, metrics::cardRadius, bg);
        const Color border = m_selected
            ? colors::accent().resolve()
            : colors::separator().resolve();
        painter.strokeRoundedRect(insetRect(r, 0.75), metrics::cardRadius - 0.75, border, m_selected ? 1.5 : 1.0);

        // Radio indicator circle on the left.
        const double cx = 24;
        const double cy = r.height * 0.5;
        const RectF outer{cx - 9, cy - 9, 18, 18};
        if (m_selected) {
            painter.fillRoundedRect(outer, 9, colors::accent().resolve());
            painter.fillRoundedRect({cx - 3.5, cy - 3.5, 7, 7}, 3.5, Color::rgb(0xFFFFFF));
        } else {
            painter.strokeRoundedRect(outer, 9, colors::secondary().resolve(), 1.5);
        }
    }

    void pointerEnter() override { m_hovered = true; requestPaint(); }
    void pointerLeave() override { m_hovered = false; requestPaint(); }
    void pointerPress(const PointerEvent& e) override
    {
        if (e.button == MouseButton::Left && onClicked)
            onClicked();
    }

private:
    Label* m_model = nullptr;
    Label* m_details = nullptr;
    Label* m_size = nullptr;
    bool m_selected = false;
    bool m_hovered = false;
};

// Simple rounded Cutefish card container with optional internal row dividers.
class CardBox : public View
{
public:
    enum class Tone { Normal, Danger, Success };

    explicit CardBox(Tone tone = Tone::Normal) : m_tone(tone) {}

    void setTone(Tone tone) { m_tone = tone; requestPaint(); }
    void setRowDividers(int rowCount, double rowHeight, double topPad)
    {
        m_divRows = rowCount;
        m_divRowH = rowHeight;
        m_divTop = topPad;
        requestPaint();
    }

protected:
    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        if (m_tone == Tone::Danger) {
            painter.fillRoundedRect(r, metrics::cardRadius, colors::dangerSurface());
            painter.strokeRoundedRect(insetRect(r, 0.5), metrics::cardRadius - 0.5, colors::dangerBorder(), 1.0);
        } else if (m_tone == Tone::Success) {
            const Color ok = colors::success();
            painter.fillRoundedRect(r, metrics::cardRadius, ok.withAlpha(colors::dark() ? 0.16 : 0.10));
            painter.strokeRoundedRect(insetRect(r, 0.5), metrics::cardRadius - 0.5, ok.withAlpha(0.42), 1.0);
        } else {
            painter.fillRoundedRect(r, metrics::cardRadius, colors::card().resolve());
            painter.strokeRoundedRect(insetRect(r, 0.5), metrics::cardRadius - 0.5, colors::separator().resolve(), 1.0);
        }
        if (m_divRows > 1) {
            const Color sep = colors::separator().resolve();
            for (int i = 1; i < m_divRows; ++i)
                painter.fillRect({14, m_divTop + i * m_divRowH, r.width - 28, 1}, sep);
        }
    }

private:
    Tone m_tone = Tone::Normal;
    int m_divRows = 0;
    double m_divRowH = 0;
    double m_divTop = 0;
};

// Progress bar widget with smooth rounded track.
class ProgressBar : public View
{
public:
    void setValue(int pct)
    {
        m_pct = std::clamp(pct, 0, 100);
        requestPaint();
    }

protected:
    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        const double radius = r.height * 0.5;
        painter.fillRoundedRect(r, radius, colors::separator().resolve());
        const double w = std::max(r.height, r.width * (m_pct / 100.0));
        if (m_pct > 0)
            painter.fillRoundedRect({r.x, r.y, std::min(r.width, w), r.height}, radius, colors::accent().resolve());
    }

private:
    int m_pct = 0;
};

// Vertical page container whose layout callback positions children and sets content height.
class PageCanvas : public View
{
public:
    std::function<double(double width)> onLayoutPage;

    SizeF sizeHint() const override { return {m_lastWidth, m_lastHeight}; }

    void relayout(double width)
    {
        m_lastWidth = width;
        if (onLayoutPage)
            m_lastHeight = onLayoutPage(width);
        setLayoutHints({.preferredWidth = m_lastWidth, .preferredHeight = m_lastHeight});
    }

protected:
    void layout() override
    {
        if (onLayoutPage && geometry().width > 0) {
            m_lastWidth = geometry().width;
            m_lastHeight = onLayoutPage(m_lastWidth);
        }
    }

private:
    double m_lastWidth = 520;
    double m_lastHeight = 420;
};

} // namespace

// Root view hosting the Cutefish Sidebar, WindowHeader, ScrollView content, and Footer.
class InstallerAppWindow::RootView : public View
{
public:
    RootView()
    {
        m_header = addChild<WindowHeader>(metrics::headerHeight);
        m_header->setContentUnderButtons(true);

        // Sidebar brand logo + title
        m_logo = addChild<ImageView>();
        m_logo->setFillMode(ImageView::FillMode::PreserveAspectFit);
        std::error_code ec;
        for (const char* p : {"/System/Resources/branding/svg/lirio-icon-color.svg",
                              "/System/Resources/icons/hicolor/scalable/apps/lirio-install.svg",
                              "/System/Resources/pixmaps/lirio-linux-logo.png"}) {
            if (fs::is_regular_file(p, ec)) {
                m_logo->setSource(p);
                m_hasLogo = true;
                break;
            }
        }
        m_logo->setVisible(m_hasLogo);

        m_brandTitle = addChild<Label>("Lírio Linux");
        m_brandTitle->setFontSize(15);
        m_brandTitle->setWeight(700);
        m_brandTitle->setColor(colors::text());

        m_brandSub = addChild<Label>(readOsVersion());
        m_brandSub->setFontSize(11);
        m_brandSub->setColor(colors::secondary());

        for (int i = 0; i < 5; ++i) {
            auto* check = addChild<Label>("✓");
            check->setFontSize(11);
            check->setWeight(700);
            check->setTextAlignment(Label::TextAlignment::Center);
            check->setVerticallyCentered(true);
            check->setColor(Color::rgb(0xFFFFFF));
            check->setVisible(false);
            m_stepChecks.push_back(check);

            auto* lbl = addChild<Label>();
            lbl->setFontSize(13);
            lbl->setVerticallyCentered(true);
            lbl->setElide(Label::Elide::Right);
            m_stepLabels.push_back(lbl);
        }

        m_scroll = addChild<ScrollView>();
        m_canvas = m_scroll->setContent<PageCanvas>();

        m_backBtn = addChild<ActionButton>(ActionButton::Style::Secondary);
        m_nextBtn = addChild<ActionButton>(ActionButton::Style::Primary);
    }

    WindowHeader* header() const { return m_header; }
    ScrollView* scroll() const { return m_scroll; }
    PageCanvas* canvas() const { return m_canvas; }
    ActionButton* backButton() const { return m_backBtn; }
    ActionButton* nextButton() const { return m_nextBtn; }

    void setStepState(int currentStep, bool allDone, const std::vector<std::string>& titles)
    {
        m_currentStep = currentStep;
        m_allDone = allDone;
        for (size_t i = 0; i < m_stepLabels.size() && i < titles.size(); ++i) {
            // Strip leading "1. " since we draw the numbered/check badge ourselves.
            std::string label = titles[i];
            if (label.size() > 3 && std::isdigit(static_cast<unsigned char>(label[0])) && label[1] == '.')
                label = stripParensTitle(label.substr(2));
            m_stepLabels[i]->setText(label);
            const bool done = allDone || (int(i) < currentStep);
            const bool active = (int(i) == currentStep && !allDone);
            m_stepChecks[i]->setVisible(done);
            m_stepLabels[i]->setWeight(active ? 600 : 500);
            m_stepLabels[i]->setColor(active ? colors::accent() : colors::text());
        }
        requestPaint();
    }

    void refreshContentHeight()
    {
        const double w = std::max(360.0, geometry().width - metrics::sidebarWidth);
        m_canvas->relayout(w);
        m_canvas->setGeometry({0, 0, w, m_canvas->sizeHint().height});
        requestLayout();
    }

protected:
    void layout() override
    {
        const RectF r = localRect();
        const double sb = metrics::sidebarWidth;
        const double hh = metrics::headerHeight;
        const double fh = metrics::footerHeight;

        m_header->setGeometry({0, 0, r.width, hh});

        // Sidebar branding below traffic lights
        const double brandY = hh + 12;
        m_logo->setGeometry({18, brandY, 34, 34});
        m_brandTitle->setGeometry({60.0, brandY + 1, sb - 72, 18});
        m_brandSub->setGeometry({60.0, brandY + 19, sb - 72, 14});

        double sy = brandY + 56;
        for (size_t i = 0; i < m_stepLabels.size(); ++i) {
            m_stepChecks[i]->setGeometry({20, sy + 9, 18, 18});
            m_stepLabels[i]->setGeometry({46, sy, sb - 58, 36});
            sy += 42;
        }

        const double contentW = std::max(300.0, r.width - sb);
        const double contentH = std::max(200.0, r.height - hh - fh);
        m_scroll->setGeometry({sb, hh, contentW, contentH});
        m_canvas->relayout(contentW);
        m_canvas->setGeometry({0, 0, contentW, m_canvas->sizeHint().height});

        // Footer buttons
        const double btnH = 34;
        const double btnY = r.height - fh + (fh - btnH) * 0.5;
        const double backW = m_backBtn->preferredWidth();
        const double nextW = m_nextBtn->preferredWidth();
        m_backBtn->setGeometry({sb + metrics::xl, btnY, backW, btnH});
        m_nextBtn->setGeometry({r.width - metrics::xl - nextW, btnY, nextW, btnH});
    }

    void paint(Painter& painter) override
    {
        const RectF r = localRect();
        const double sb = metrics::sidebarWidth;
        const double hh = metrics::headerHeight;
        const double fh = metrics::footerHeight;

        // Full window background + sidebar panel
        painter.fillRect(r, colors::window().resolve());
        painter.fillRect({0, 0, sb, r.height}, colors::sidebar().resolve());
        painter.fillRect({sb, 0, 1, r.height}, colors::separator().resolve());

        // Footer separator
        painter.fillRect({sb + 1, r.height - fh, r.width - sb - 1, 1}, colors::separator().resolve());

        // Fallback brand glyph when SVG isn't present
        if (!m_hasLogo) {
            const RectF badge{18, hh + 12, 34, 34};
            painter.fillRoundedRect(badge, 9, colors::accent().resolve());
        }

        // Stepper pills and circles in the sidebar
        double sy = hh + 12 + 56;
        for (int i = 0; i < 5; ++i) {
            const bool done = m_allDone || (i < m_currentStep);
            const bool active = !m_allDone && (i == m_currentStep);
            const RectF pill{12, sy, sb - 24, 36};
            if (active)
                painter.fillRoundedRect(pill, 9, colors::cardSelected().resolve());

            const double cx = 29;
            const double cy = sy + 18;
            const RectF dot{cx - 9, cy - 9, 18, 18};
            if (done) {
                painter.fillRoundedRect(dot, 9, colors::success());
            } else if (active) {
                painter.fillRoundedRect(dot, 9, colors::accent().resolve());
                painter.fillRoundedRect({cx - 3, cy - 3, 6, 6}, 3, Color::rgb(0xFFFFFF));
            } else {
                painter.strokeRoundedRect(dot, 9, colors::secondary().resolve(), 1.3);
            }
            sy += 42;
        }
    }

private:
    WindowHeader* m_header = nullptr;
    ImageView* m_logo = nullptr;
    bool m_hasLogo = false;
    Label* m_brandTitle = nullptr;
    Label* m_brandSub = nullptr;
    std::vector<Label*> m_stepChecks;
    std::vector<Label*> m_stepLabels;
    ScrollView* m_scroll = nullptr;
    PageCanvas* m_canvas = nullptr;
    ActionButton* m_backBtn = nullptr;
    ActionButton* m_nextBtn = nullptr;
    int m_currentStep = 0;
    bool m_allDone = false;
};

InstallerAppWindow::InstallerAppWindow()
{
    m_meta = loadMetadata();
    m_tr.setCatalogs(m_meta.catalogs);
    m_tr.setLocale("en_US.UTF-8");
    m_disks = listDisks();

    m_window = std::make_unique<Window>();
    m_window->setTitle("Install Lírio Linux");
    m_window->setMinimumSize({700, 520});
    m_window->resize({800, 580});

    auto root = std::make_unique<RootView>();
    m_root = root.get();
    m_window->setContentView(std::move(root));
    m_root->backButton()->onClicked = [this] {
        if (m_step == Step::Welcome) {
            m_window->hide();
            Application::instance()->loop().quit();
        } else if (m_step == Step::Disk) {
            goToStep(Step::Welcome);
        } else if (m_step == Step::Account) {
            goToStep(Step::Disk);
        } else if (m_step == Step::Confirm) {
            goToStep(Step::Account);
        } else if (m_step == Step::Installing) {
            if (m_installDone) {
                m_window->hide();
                Application::instance()->loop().quit();
            } else if (m_installFailed) {
                goToStep(Step::Confirm);
            }
        }
    };
    m_root->nextButton()->onClicked = [this] {
        if (m_step == Step::Welcome) {
            if (m_selectedLang >= 0)
                goToStep(Step::Disk);
        } else if (m_step == Step::Disk) {
            if (m_selectedDisk >= 0)
                goToStep(Step::Account);
        } else if (m_step == Step::Account) {
            std::string err;
            if (validateAccount(err)) {
                m_accountError.clear();
                goToStep(Step::Confirm);
            } else {
                m_accountError = err;
                goToStep(Step::Account);
            }
        } else if (m_step == Step::Confirm) {
            beginInstall();
        } else if (m_step == Step::Installing && m_installDone) {
            rebootSystem();
        }
    };

    // Pre-populate default region order
    rebuildRegionCombos();
    goToStep(Step::Welcome);
}

InstallerAppWindow::~InstallerAppWindow() = default;

void InstallerAppWindow::show()
{
    m_window->show();
}

void InstallerAppWindow::onLanguageSelected(int langIndex)
{
    if (langIndex < 0 || langIndex >= int(m_meta.languages.size()))
        return;
    m_selectedLang = langIndex;
    m_tr.setLocale(m_meta.languages[size_t(langIndex)].locale);
    rebuildRegionCombos();
    retranslateAll();
}

void InstallerAppWindow::refreshDisks()
{
    std::string prevPath = (m_selectedDisk >= 0 && m_selectedDisk < int(m_disks.size()))
        ? m_disks[size_t(m_selectedDisk)].path
        : std::string();
    m_disks = listDisks();
    m_selectedDisk = -1;
    for (int i = 0; i < int(m_disks.size()); ++i) {
        if (m_disks[size_t(i)].path == prevPath) {
            m_selectedDisk = i;
            break;
        }
    }
    if (m_step == Step::Disk)
        goToStep(Step::Disk);
}

void InstallerAppWindow::rebuildRegionCombos()
{
    const LanguageDef* lang = (m_selectedLang >= 0 && m_selectedLang < int(m_meta.languages.size()))
        ? &m_meta.languages[size_t(m_selectedLang)]
        : (!m_meta.languages.empty() ? &m_meta.languages[0] : nullptr);

    m_orderedTimezones.clear();
    std::set<std::string> seenTz;
    if (lang) {
        for (const auto& tz : lang->suggestedTimezones) {
            if (seenTz.insert(tz).second)
                m_orderedTimezones.push_back(tz);
        }
    }
    for (const auto& tz : m_meta.timezones) {
        if (seenTz.insert(tz).second)
            m_orderedTimezones.push_back(tz);
    }
    if (!m_orderedTimezones.empty())
        m_selectedTz = m_orderedTimezones.front();

    m_orderedKeymaps.clear();
    std::set<std::string> seenKm;
    if (lang) {
        for (const auto& xkb : lang->suggestedKeymaps) {
            for (const auto& km : m_meta.keymaps) {
                if (km.xkb == xkb && seenKm.insert(km.xkb).second)
                    m_orderedKeymaps.push_back(km);
            }
        }
    }
    for (const auto& km : m_meta.keymaps) {
        if (seenKm.insert(km.xkb).second)
            m_orderedKeymaps.push_back(km);
    }
    if (!m_orderedKeymaps.empty()) {
        m_selectedKmXkb = m_orderedKeymaps.front().xkb;
        m_selectedKmVconsole = m_orderedKeymaps.front().vconsole;
        m_selectedKmLabel = m_orderedKeymaps.front().label;
    }
}

bool InstallerAppWindow::validateAccount(std::string& errorOut) const
{
    if (m_username.empty()) {
        errorOut = m_tr.t("err_user_empty");
        return false;
    }
    const bool validStart = (m_username.front() >= 'a' && m_username.front() <= 'z');
    bool validChars = validStart && m_username.size() <= 32;
    for (char c : m_username) {
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) {
            validChars = false;
            break;
        }
    }
    if (!validChars) {
        errorOut = m_tr.t("err_user_invalid");
        return false;
    }
    if (m_meta.systemNames.count(m_username) > 0) {
        errorOut = m_tr.tf("err_user_reserved", "{user}", m_username);
        return false;
    }
    if (m_password.size() < 3) {
        errorOut = m_tr.t("err_pass_short");
        return false;
    }
    if (m_password != m_passwordConfirm) {
        errorOut = m_tr.t("err_pass_mismatch");
        return false;
    }
    bool hostOk = !m_hostname.empty() && m_hostname.size() <= 63
        && m_hostname.front() != '-' && m_hostname.back() != '-';
    for (char c : m_hostname) {
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '-') {
            hostOk = false;
            break;
        }
    }
    if (!hostOk) {
        errorOut = m_tr.t("err_host_invalid");
        return false;
    }
    return true;
}

void InstallerAppWindow::retranslateAll()
{
    m_window->setTitle(m_tr.t("welcome_heading"));
    m_root->setStepState(int(m_step), m_installDone, {
        m_tr.t("step_welcome"),
        m_tr.t("step_disk"),
        m_tr.t("step_account"),
        m_tr.t("step_confirm"),
        m_tr.t("step_install"),
    });
    updateFooter();
}

void InstallerAppWindow::updateFooter()
{
    ActionButton* back = m_root->backButton();
    ActionButton* next = m_root->nextButton();

    back->setVisible(true);
    next->setVisible(true);
    back->setEnabled(true);
    next->setEnabled(true);
    next->setStyle(ActionButton::Style::Primary);

    switch (m_step) {
    case Step::Welcome:
        back->setText(m_tr.t("btn_exit"));
        next->setText(m_tr.t("btn_continue"));
        next->setEnabled(m_selectedLang >= 0);
        break;
    case Step::Disk:
        back->setText(m_tr.t("btn_back"));
        next->setText(m_tr.t("btn_continue"));
        next->setEnabled(m_selectedDisk >= 0);
        break;
    case Step::Account:
        back->setText(m_tr.t("btn_back"));
        next->setText(m_tr.t("btn_review"));
        break;
    case Step::Confirm:
        back->setText(m_tr.t("btn_back"));
        next->setText(m_tr.t("btn_install_now"));
        next->setStyle(ActionButton::Style::Danger);
        break;
    case Step::Installing:
        if (m_installDone) {
            back->setText(m_tr.t("btn_close_live"));
            next->setText(m_tr.t("btn_reboot_now"));
        } else if (m_installFailed) {
            back->setText(m_tr.t("btn_back"));
            next->setVisible(false);
        } else {
            back->setVisible(false);
            next->setVisible(false);
        }
        break;
    }
    m_root->requestLayout();
}

void InstallerAppWindow::goToStep(Step step)
{
    m_step = step;
    m_instBar = nullptr;
    m_instPct = nullptr;
    m_instStepLabels.clear();
    m_instLogLbl = nullptr;
    m_root->scroll()->setScrollPosition({0, 0});

    PageCanvas* page = m_root->canvas();
    clearViewChildren(page);

    retranslateAll();

    const double padX = metrics::xl;
    const double padTop = metrics::m;

    if (step == Step::Welcome) {
        auto* heading = page->addChild<Label>(m_tr.t("welcome_heading"));
        heading->setFontSize(22);
        heading->setWeight(700);
        heading->setColor(colors::text());

        auto* sub = page->addChild<Label>(m_tr.t("welcome_subtitle"));
        sub->setFontSize(13);
        sub->setWrap(true);
        sub->setColor(colors::secondary());

        auto* infoCard = page->addChild<CardBox>();
        auto* b1 = infoCard->addChild<Label>("•  " + m_tr.t("welcome_bullet_erofs"));
        auto* b2 = infoCard->addChild<Label>("•  " + m_tr.t("welcome_bullet_btrfs"));
        auto* b3 = infoCard->addChild<Label>("•  " + m_tr.t("welcome_bullet_boot"));
        for (Label* b : {b1, b2, b3}) {
            b->setFontSize(12);
            b->setWrap(true);
            b->setColor(colors::text());
        }

        auto* searchField = page->addChild<TextField>();
        searchField->setPlaceholder(m_tr.t("lang_search_placeholder"));

        auto* listCard = page->addChild<CardBox>();
        struct LangItem { int index; SelectRow* row; };
        auto items = std::make_shared<std::vector<LangItem>>();
        auto emptyLangLbl = std::make_shared<Label*>(nullptr);

        auto populateLangs = [this, listCard, items, emptyLangLbl, heading, sub, b1, b2, b3, searchField](const std::string& q) {
            clearViewChildren(listCard);
            items->clear();
            *emptyLangLbl = nullptr;
            std::vector<int> filtered;
            for (int i = 0; i < int(m_meta.languages.size()); ++i) {
                const auto& l = m_meta.languages[size_t(i)];
                if (matchesQuery(l.nativeName + " " + l.englishName + " " + l.locale, q))
                    filtered.push_back(i);
            }
            if (filtered.empty()) {
                auto* lbl = listCard->addChild<Label>(m_tr.t("lang_none_found"));
                lbl->setFontSize(13);
                lbl->setTextAlignment(Label::TextAlignment::Center);
                lbl->setVerticallyCentered(true);
                lbl->setColor(colors::secondary());
                *emptyLangLbl = lbl;
            }
            for (size_t k = 0; k < filtered.size(); ++k) {
                int idx = filtered[k];
                const auto& l = m_meta.languages[size_t(idx)];
                auto* row = listCard->addChild<SelectRow>();
                row->setData(l.nativeName,
                             l.englishName == l.nativeName ? std::string() : l.englishName,
                             idx == m_selectedLang);
                row->setShowDivider(k + 1 < filtered.size());
                row->onClicked = [this, idx, items, heading, sub, b1, b2, b3, searchField] {
                    onLanguageSelected(idx);
                    heading->setText(m_tr.t("welcome_heading"));
                    sub->setText(m_tr.t("welcome_subtitle"));
                    b1->setText("•  " + m_tr.t("welcome_bullet_erofs"));
                    b2->setText("•  " + m_tr.t("welcome_bullet_btrfs"));
                    b3->setText("•  " + m_tr.t("welcome_bullet_boot"));
                    searchField->setPlaceholder(m_tr.t("lang_search_placeholder"));
                    for (auto& it : *items) {
                        const auto& ld = m_meta.languages[size_t(it.index)];
                        it.row->setData(ld.nativeName,
                                        ld.englishName == ld.nativeName ? std::string() : ld.englishName,
                                        it.index == m_selectedLang);
                    }
                };
                items->push_back({idx, row});
            }
            m_root->refreshContentHeight();
        };

        searchField->onTextChanged = [populateLangs, searchField] {
            populateLangs(searchField->text());
        };

        page->onLayoutPage = [padX, padTop, heading, sub, infoCard, b1, b2, b3, searchField, listCard, items, emptyLangLbl](double w) {
            const double innerW = std::max(260.0, w - 2 * padX);
            double y = padTop;
            heading->setGeometry({padX, y, innerW, 28});
            y += 32;
            sub->setGeometry({padX, y, innerW, 20});
            y += 26;

            infoCard->setGeometry({padX, y, innerW, 84});
            b1->setGeometry({14, 10, innerW - 28, 20});
            b2->setGeometry({14, 32, innerW - 28, 20});
            b3->setGeometry({14, 54, innerW - 28, 20});
            y += 96;

            searchField->setGeometry({padX, y, innerW, 34});
            y += 44;

            const double rowH = 38;
            const double listH = std::max(56.0, items->size() * rowH + 8.0);
            listCard->setGeometry({padX, y, innerW, listH});
            if (*emptyLangLbl) {
                (*emptyLangLbl)->setGeometry({14, 0, innerW - 28, listH});
            } else {
                double ry = 4;
                for (auto& it : *items) {
                    it.row->setGeometry({4, ry, innerW - 8, rowH});
                    ry += rowH;
                }
            }
            y += listH + metrics::xl;
            return y;
        };

        populateLangs("");
    } else if (step == Step::Disk) {
        auto* heading = page->addChild<Label>(stripParensTitle(m_tr.t("disk_title")));
        heading->setFontSize(18);
        heading->setWeight(700);
        heading->setWrap(true);
        heading->setColor(colors::text());

        auto* refreshBtn = page->addChild<ActionButton>(ActionButton::Style::Secondary);
        refreshBtn->setText(m_tr.t("btn_refresh"));
        refreshBtn->onClicked = [this] { refreshDisks(); };

        auto* hint = page->addChild<Label>(
            m_selectedDisk >= 0 ? m_tr.t("disk_selected_hint") : m_tr.t("disk_unselected_hint"));
        hint->setFontSize(12);
        hint->setWrap(true);
        hint->setColor(m_selectedDisk >= 0 ? colors::accent() : colors::secondary());

        auto cards = std::make_shared<std::vector<DiskCard*>>();
        CardBox* emptyCard = nullptr;
        Label* emptyLbl = nullptr;

        if (m_disks.empty()) {
            emptyCard = page->addChild<CardBox>();
            emptyLbl = emptyCard->addChild<Label>(m_tr.t("disk_none_found"));
            emptyLbl->setFontSize(13);
            emptyLbl->setWrap(true);
            emptyLbl->setTextAlignment(Label::TextAlignment::Center);
            emptyLbl->setColor(colors::secondary());
        } else {
            for (int i = 0; i < int(m_disks.size()); ++i) {
                auto* card = page->addChild<DiskCard>();
                card->setDisk(m_disks[size_t(i)], m_tr.t("disk_removable"), i == m_selectedDisk);
                card->onClicked = [this, i, cards, hint] {
                    m_selectedDisk = i;
                    for (int k = 0; k < int(cards->size()); ++k)
                        (*cards)[size_t(k)]->setDisk(m_disks[size_t(k)], m_tr.t("disk_removable"), k == m_selectedDisk);
                    hint->setText(m_tr.t("disk_selected_hint"));
                    hint->setColor(colors::accent());
                    updateFooter();
                };
                cards->push_back(card);
            }
        }

        page->onLayoutPage = [padX, padTop, heading, refreshBtn, hint, cards, emptyCard, emptyLbl](double w) {
            const double innerW = std::max(260.0, w - 2 * padX);
            double y = padTop;
            const double btnW = refreshBtn->preferredWidth();
            heading->setGeometry({padX, y, innerW - btnW - 12, 40});
            refreshBtn->setGeometry({padX + innerW - btnW, y + 2, btnW, 32});
            y += 44;

            hint->setGeometry({padX, y, innerW, 28});
            y += 34;

            if (emptyCard) {
                emptyCard->setGeometry({padX, y, innerW, 96});
                emptyLbl->setGeometry({20, 24, innerW - 40, 48});
                y += 110;
            } else {
                for (DiskCard* c : *cards) {
                    c->setGeometry({padX, y, innerW, 66});
                    y += 76;
                }
            }
            return y + metrics::xl;
        };
    } else if (step == Step::Account) {
        auto* heading = page->addChild<Label>(stripParensTitle(m_tr.t("account_title")));
        heading->setFontSize(18);
        heading->setWeight(700);
        heading->setColor(colors::text());

        CardBox* errCard = nullptr;
        Label* errLbl = nullptr;
        if (!m_accountError.empty()) {
            errCard = page->addChild<CardBox>(CardBox::Tone::Danger);
            errLbl = errCard->addChild<Label>(m_accountError);
            errLbl->setFontSize(12);
            errLbl->setWeight(600);
            errLbl->setWrap(true);
            errLbl->setVerticallyCentered(true);
            errLbl->setColor(colors::danger());
        }

        auto* accountCard = page->addChild<CardBox>();
        accountCard->setRowDividers(5, 44, 6);
        auto makeRow = [&](CardBox* card, const std::string& labelText, const std::string& initial, bool password) {
            auto* lbl = card->addChild<Label>(labelText);
            lbl->setFontSize(13);
            lbl->setWeight(500);
            lbl->setVerticallyCentered(true);
            lbl->setColor(colors::text());
            auto* tf = card->addChild<TextField>(initial);
            if (password)
                tf->setEchoMode(TextField::EchoMode::Password);
            return std::pair{lbl, tf};
        };

        auto [lFull, fFull] = makeRow(accountCard, m_tr.t("field_full_name"), m_fullName, false);
        auto [lUser, fUser] = makeRow(accountCard, m_tr.t("field_username"), m_username, false);
        auto [lPass, fPass] = makeRow(accountCard, m_tr.t("field_password"), m_password, true);
        auto [lPass2, fPass2] = makeRow(accountCard, m_tr.t("field_password_confirm"), m_passwordConfirm, true);
        auto [lHost, fHost] = makeRow(accountCard, m_tr.t("field_hostname"), m_hostname, false);

        fFull->onTextChanged = [this, fFull, fUser] {
            m_fullName = fFull->text();
            if (!m_usernameEdited) {
                m_username = deriveUsername(m_fullName);
                fUser->setText(m_username);
            }
        };
        fUser->onTextChanged = [this, fUser] {
            if (fUser->text() != m_username) {
                m_username = fUser->text();
                m_usernameEdited = !m_username.empty();
            }
        };
        fPass->onTextChanged = [this, fPass] { m_password = fPass->text(); };
        fPass2->onTextChanged = [this, fPass2] { m_passwordConfirm = fPass2->text(); };
        fHost->onTextChanged = [this, fHost] { m_hostname = fHost->text(); };
        fHost->onAccepted = [this] {
            if (m_root->nextButton()->onClicked)
                m_root->nextButton()->onClicked();
        };

        auto* regionCard = page->addChild<CardBox>();
        regionCard->setRowDividers(2, 44, 6);
        auto* lTz = regionCard->addChild<Label>(labelBeforeColon(m_tr.t("tz_title")));
        lTz->setFontSize(13);
        lTz->setWeight(500);
        lTz->setVerticallyCentered(true);
        lTz->setColor(colors::text());

        auto* cTz = regionCard->addChild<ComboBox>(m_orderedTimezones);
        cTz->setEditable(true);
        int tzIdx = 0;
        for (int i = 0; i < int(m_orderedTimezones.size()); ++i) {
            if (m_orderedTimezones[size_t(i)] == m_selectedTz) {
                tzIdx = i;
                break;
            }
        }
        cTz->setCurrentIndex(tzIdx);
        auto syncTz = [this, cTz] {
            const int idx = cTz->currentIndex();
            if (idx >= 0 && idx < int(m_orderedTimezones.size()))
                m_selectedTz = m_orderedTimezones[size_t(idx)];
        };
        cTz->onActivated = [syncTz](int) { syncTz(); };
        cTz->onAccepted = syncTz;
        cTz->onFocusLost = syncTz;

        auto* lKm = regionCard->addChild<Label>(labelBeforeColon(m_tr.t("km_title")));
        lKm->setFontSize(13);
        lKm->setWeight(500);
        lKm->setVerticallyCentered(true);
        lKm->setColor(colors::text());

        std::vector<std::string> kmLabels;
        int kmIdx = 0;
        for (int i = 0; i < int(m_orderedKeymaps.size()); ++i) {
            kmLabels.push_back(m_orderedKeymaps[size_t(i)].label + " (" + m_orderedKeymaps[size_t(i)].xkb + ")");
            if (m_orderedKeymaps[size_t(i)].xkb == m_selectedKmXkb)
                kmIdx = i;
        }
        auto* cKm = regionCard->addChild<ComboBox>(std::move(kmLabels));
        cKm->setEditable(true);
        cKm->setCurrentIndex(kmIdx);
        auto syncKm = [this, cKm] {
            const int idx = cKm->currentIndex();
            if (idx >= 0 && idx < int(m_orderedKeymaps.size())) {
                m_selectedKmXkb = m_orderedKeymaps[size_t(idx)].xkb;
                m_selectedKmVconsole = m_orderedKeymaps[size_t(idx)].vconsole;
                m_selectedKmLabel = m_orderedKeymaps[size_t(idx)].label;
            }
        };
        cKm->onActivated = [syncKm](int) { syncKm(); };
        cKm->onAccepted = syncKm;
        cKm->onFocusLost = syncKm;

        page->onLayoutPage = [=](double w) {
            const double innerW = std::max(260.0, w - 2 * padX);
            double y = padTop;
            heading->setGeometry({padX, y, innerW, 26});
            y += 34;

            if (errCard) {
                errCard->setGeometry({padX, y, innerW, 42});
                errLbl->setGeometry({16, 0, innerW - 32, 42});
                y += 52;
            }

            const double rowH = 44;
            const double labelW = std::min(190.0, innerW * 0.38);
            const double fieldW = innerW - labelW - 36;
            accountCard->setGeometry({padX, y, innerW, 5 * rowH + 12});
            std::pair<Label*, TextField*> rows[5] = {
                {lFull, fFull}, {lUser, fUser}, {lPass, fPass}, {lPass2, fPass2}, {lHost, fHost}};
            for (int i = 0; i < 5; ++i) {
                const double ry = 6 + i * rowH;
                rows[i].first->setGeometry({14, ry, labelW, rowH});
                rows[i].second->setGeometry({14 + labelW + 8, ry + 5, fieldW, 34});
            }
            y += 5 * rowH + 26;

            regionCard->setGeometry({padX, y, innerW, 2 * rowH + 12});
            lTz->setGeometry({14, 6, labelW, rowH});
            cTz->setGeometry({14 + labelW + 8, 11, fieldW, 34});
            lKm->setGeometry({14, 6 + rowH, labelW, rowH});
            cKm->setGeometry({14 + labelW + 8, 11 + rowH, fieldW, 34});
            y += 2 * rowH + 12 + metrics::xl;
            return y;
        };
    } else if (step == Step::Confirm) {
        auto* heading = page->addChild<Label>(stripParensTitle(m_tr.t("confirm_title")));
        heading->setFontSize(20);
        heading->setWeight(700);
        heading->setColor(colors::text());

        auto* summaryCard = page->addChild<CardBox>();
        summaryCard->setRowDividers(5, 36, 6);
        const std::string langName = (m_selectedLang >= 0 && m_selectedLang < int(m_meta.languages.size()))
            ? m_meta.languages[size_t(m_selectedLang)].nativeName : m_tr.locale();
        const std::string diskDesc = (m_selectedDisk >= 0 && m_selectedDisk < int(m_disks.size()))
            ? (m_disks[size_t(m_selectedDisk)].path + " (" + m_disks[size_t(m_selectedDisk)].sizeHuman() + ")")
            : "";
        const std::string userDesc = m_fullName.empty() ? m_username : (m_fullName + " (" + m_username + ")");

        struct KV { Label* k; Label* v; };
        auto kvs = std::make_shared<std::vector<KV>>();
        const std::vector<std::pair<std::string, std::string>> pairs = {
            {m_tr.t("confirm_lang"), langName},
            {m_tr.t("confirm_disk"), diskDesc},
            {m_tr.t("confirm_user"), userDesc},
            {m_tr.t("confirm_host"), m_hostname},
            {m_tr.t("confirm_tz_km"), m_selectedTz + "  ·  " + m_selectedKmLabel},
        };
        for (const auto& [k, v] : pairs) {
            auto* lk = summaryCard->addChild<Label>(k);
            lk->setFontSize(13);
            lk->setColor(colors::secondary());
            lk->setVerticallyCentered(true);
            auto* lv = summaryCard->addChild<Label>(v);
            lv->setFontSize(13);
            lv->setWeight(600);
            lv->setTextAlignment(Label::TextAlignment::Right);
            lv->setElide(Label::Elide::Right);
            lv->setVerticallyCentered(true);
            lv->setColor(colors::text());
            kvs->push_back({lk, lv});
        }

        auto* layoutCard = page->addChild<CardBox>();
        auto* lHead = layoutCard->addChild<Label>(m_tr.t("confirm_layout_heading"));
        lHead->setFontSize(12);
        lHead->setWeight(600);
        lHead->setColor(colors::secondary());
        auto pLabels = std::make_shared<std::vector<Label*>>();
        for (const char* key : {"confirm_p1", "confirm_p2", "confirm_p3", "confirm_p4", "confirm_p5"}) {
            auto* pl = layoutCard->addChild<Label>(m_tr.t(key));
            pl->setFontSize(11);
            pl->setFontFamily("monospace");
            pl->setElide(Label::Elide::Right);
            pl->setColor(colors::text());
            pLabels->push_back(pl);
        }

        auto* warnCard = page->addChild<CardBox>(CardBox::Tone::Danger);
        auto* warnLbl = warnCard->addChild<Label>(m_tr.t("confirm_warning"));
        warnLbl->setFontSize(13);
        warnLbl->setWeight(600);
        warnLbl->setWrap(true);
        warnLbl->setTextAlignment(Label::TextAlignment::Center);
        warnLbl->setVerticallyCentered(true);
        warnLbl->setColor(colors::danger());

        page->onLayoutPage = [=](double w) {
            const double innerW = std::max(260.0, w - 2 * padX);
            double y = padTop;
            heading->setGeometry({padX, y, innerW, 28});
            y += 36;

            const double rowH = 36;
            summaryCard->setGeometry({padX, y, innerW, kvs->size() * rowH + 12});
            for (size_t i = 0; i < kvs->size(); ++i) {
                const double ry = 6 + i * rowH;
                (*kvs)[i].k->setGeometry({16, ry, 160, rowH});
                (*kvs)[i].v->setGeometry({180, ry, innerW - 196, rowH});
            }
            y += kvs->size() * rowH + 24;

            layoutCard->setGeometry({padX, y, innerW, 134});
            lHead->setGeometry({16, 10, innerW - 32, 18});
            double py = 32;
            for (Label* pl : *pLabels) {
                pl->setGeometry({16, py, innerW - 32, 18});
                py += 19;
            }
            y += 146;

            warnCard->setGeometry({padX, y, innerW, 48});
            warnLbl->setGeometry({16, 0, innerW - 32, 48});
            y += 60 + metrics::xl;
            return y;
        };
    } else if (step == Step::Installing) {
        auto* heading = page->addChild<Label>(
            m_installDone ? m_tr.t("done_heading")
                          : (m_installFailed ? m_tr.t("error_heading") : m_tr.t("installing_wait")));
        heading->setFontSize(18);
        heading->setWeight(700);
        heading->setWrap(true);
        heading->setColor(m_installDone ? ColorRecipe(colors::success())
                                        : (m_installFailed ? ColorRecipe(colors::danger()) : colors::text()));

        CardBox* bannerCard = nullptr;
        Label* bannerText = nullptr;
        if (m_installDone) {
            bannerCard = page->addChild<CardBox>(CardBox::Tone::Success);
            bannerText = bannerCard->addChild<Label>(m_tr.t("done_line1") + "\n" + m_tr.t("done_line2"));
            bannerText->setFontSize(13);
            bannerText->setWrap(true);
            bannerText->setVerticallyCentered(true);
            bannerText->setColor(colors::text());
        } else if (m_installFailed) {
            bannerCard = page->addChild<CardBox>(CardBox::Tone::Danger);
            bannerText = bannerCard->addChild<Label>(m_installError);
            bannerText->setFontSize(13);
            bannerText->setWrap(true);
            bannerText->setVerticallyCentered(true);
            bannerText->setColor(colors::danger());
        }

        auto* bar = page->addChild<ProgressBar>();
        m_instBar = bar;

        auto* pctLbl = page->addChild<Label>();
        pctLbl->setFontSize(12);
        pctLbl->setElide(Label::Elide::Right);
        pctLbl->setColor(colors::secondary());
        m_instPct = pctLbl;

        auto* stepsCard = page->addChild<CardBox>();
        auto stepLbls = std::make_shared<std::vector<Label*>>();
        for (int i = 0; i < 6; ++i) {
            auto* sl = stepsCard->addChild<Label>();
            sl->setFontSize(12);
            sl->setElide(Label::Elide::Right);
            stepLbls->push_back(sl);
            m_instStepLabels.push_back(sl);
        }

        auto* logCard = page->addChild<CardBox>();
        auto* logLbl = logCard->addChild<Label>();
        logLbl->setFontSize(11);
        logLbl->setFontFamily("monospace");
        logLbl->setWrap(true);
        logLbl->setColor(colors::secondary());
        m_instLogLbl = logLbl;

        updateInstallWidgets();

        page->onLayoutPage = [=](double w) {
            const double innerW = std::max(260.0, w - 2 * padX);
            double y = padTop;
            heading->setGeometry({padX, y, innerW, 44});
            y += 48;

            if (bannerCard) {
                bannerCard->setGeometry({padX, y, innerW, 74});
                bannerText->setGeometry({16, 0, innerW - 32, 74});
                y += 86;
            }

            bar->setGeometry({padX, y, innerW, 8});
            y += 14;
            pctLbl->setGeometry({padX, y, innerW, 18});
            y += 28;

            stepsCard->setGeometry({padX, y, innerW, 6 * 26 + 16});
            for (size_t i = 0; i < stepLbls->size(); ++i)
                (*stepLbls)[i]->setGeometry({16, 8.0 + double(i) * 26.0, innerW - 32, 24});
            y += 6 * 26 + 28;

            logCard->setGeometry({padX, y, innerW, 132});
            logLbl->setGeometry({14, 10, innerW - 28, 112});
            y += 144 + metrics::xl;
            return y;
        };
    }

    m_root->refreshContentHeight();
}

void InstallerAppWindow::beginInstall()
{
    if (m_selectedDisk < 0 || m_selectedDisk >= int(m_disks.size()) || m_installing)
        return;

    m_installing = true;
    m_installDone = false;
    m_installFailed = false;
    m_installStep = 0;
    m_installProgress = 2;
    m_installDetail = m_tr.t("installing_starting");
    m_installError.clear();
    m_logs.clear();

    goToStep(Step::Installing);

    InstallRequest req;
    req.diskPath = m_disks[size_t(m_selectedDisk)].path;
    req.locale = m_tr.locale();
    req.fullName = m_fullName.empty() ? m_username : m_fullName;
    req.username = m_username;
    req.password = m_password;
    req.hostname = m_hostname;
    req.timezone = m_selectedTz;
    req.keymap = m_selectedKmVconsole;
    req.xkbLayout = m_selectedKmXkb;

    startInstall(req, Application::instance()->loop(), [this](const InstallEvent& ev) {
        handleInstallEvent(ev);
    });
}

void InstallerAppWindow::updateInstallWidgets()
{
    if (auto* bar = static_cast<ProgressBar*>(m_instBar))
        bar->setValue(m_installDone ? 100 : m_installProgress);
    if (m_instPct) {
        m_instPct->setText(std::to_string(m_installDone ? 100 : m_installProgress) + "%  ·  "
                           + (m_installDetail.empty() ? m_tr.t("installing_starting") : m_installDetail));
    }
    for (int i = 0; i < int(m_instStepLabels.size()); ++i) {
        const bool done = m_installDone || i < m_installStep;
        const bool cur = !m_installDone && !m_installFailed && i == m_installStep;
        const std::string prefix = done ? "✓  " : (cur ? "●  " : "○  ");
        Label* sl = m_instStepLabels[size_t(i)];
        sl->setText(prefix + m_tr.t("inst_step_" + std::to_string(i)));
        sl->setWeight(cur ? 600 : 400);
        sl->setColor(done ? ColorRecipe(colors::success())
                          : (cur ? colors::accent() : colors::secondary()));
    }
    if (m_instLogLbl) {
        std::ostringstream logStream;
        const size_t startLog = m_logs.size() > 8 ? m_logs.size() - 8 : 0;
        for (size_t i = startLog; i < m_logs.size(); ++i) {
            if (i > startLog) logStream << "\n";
            logStream << m_logs[i];
        }
        m_instLogLbl->setText(logStream.str());
    }
}

void InstallerAppWindow::handleInstallEvent(const InstallEvent& ev)
{
    bool terminalStateChanged = false;
    switch (ev.type) {
    case InstallEvent::Type::Step:
        m_installStep = ev.stepIndex;
        m_installProgress = std::max(m_installProgress, ev.progress);
        break;
    case InstallEvent::Type::Progress:
        m_installProgress = std::max(m_installProgress, ev.progress);
        m_installDetail = ev.text;
        break;
    case InstallEvent::Type::Log:
        m_logs.push_back(ev.text);
        if (m_logs.size() > 200)
            m_logs.erase(m_logs.begin());
        break;
    case InstallEvent::Type::Done:
        m_installing = false;
        m_installDone = true;
        m_installProgress = 100;
        m_installStep = 6;
        terminalStateChanged = true;
        break;
    case InstallEvent::Type::Error:
        m_installing = false;
        m_installFailed = true;
        m_installError = ev.text;
        terminalStateChanged = true;
        break;
    }
    if (m_step == Step::Installing) {
        if (terminalStateChanged)
            goToStep(Step::Installing);
        else
            updateInstallWidgets();
    }
}

} // namespace installer
