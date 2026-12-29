// SPDX-FileCopyrightText: 2026 Khryzantema
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "base/event_loop.h"
#include "base/i18n.h"
#include "ui/icon.h"
#include "ui/label.h"
#include "ui/slider.h"
#include "ui/theme.h"
#include "widgets/card.h"
#include "widgets/listrow.h"
#include "widgets/metrics.h"
#include "widgets/sections.h"
#include "widgets/sliderrow.h"
#include "window/page.h"
#include "window/pagelist.h"
#include "window/settingswindow.h"

using namespace cutefish::ui;
using cutefish::base::EventLoop;
using cutefish::base::LoopHandle;
using cutefish::i18n::format;
using cutefish::i18n::tr;
using cutefish::i18n::trNoop;

namespace settings {

namespace {

struct SchedulerOption {
    const char* id;
    const char* title;
    const char* subtitle;
};

static const SchedulerOption kOptions[] = {
    {"bore", trNoop("BORE (Default)"),
     trNoop("Burst-oriented interactive scheduler tuned for desktop responsiveness")},
    {"eevdf", trNoop("EEVDF (Standard Linux)"),
     trNoop("Mainline Linux fair scheduler without burst adjustments")},
    {"lirio_turbo", trNoop("Lírio Turbo (sched_ext)"),
     trNoop("Packs tasks into preferred boost cores and overflows automatically under heavy load")},
    {"lirio_lowlat", trNoop("Low-Latency Gaming (sched_ext)"),
     trNoop("Short 2 ms time slices spread across idle physical cores")},
};

struct SchedulerStatus {
    std::string active = "bore";
    std::string configured = "bore";
    int turboCores = 0;       // 0 = recommended default
    int physCores = 4;
    int recommendedCores = 2;
};

static std::string readTrimmed(const char* path)
{
    std::ifstream f(path);
    if (!f)
        return {};
    std::string s;
    std::getline(f, s);
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' '))
        s.pop_back();
    return s;
}

static SchedulerStatus queryStatus()
{
    SchedulerStatus st;
    FILE* p = popen("/System/Binaries/lirio-scheduler status 2>/dev/null", "r");
    if (p) {
        char buf[256];
        while (fgets(buf, sizeof(buf), p)) {
            std::string line(buf);
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
                line.pop_back();
            auto eq = line.find('=');
            if (eq == std::string::npos)
                continue;
            const std::string k = line.substr(0, eq);
            const std::string v = line.substr(eq + 1);
            if (k == "ACTIVE")
                st.active = v;
            else if (k == "CONFIGURED")
                st.configured = v;
            else if (k == "TURBO_CORES")
                st.turboCores = std::atoi(v.c_str());
            else if (k == "PHYS_CORES")
                st.physCores = std::max(1, std::atoi(v.c_str()));
            else if (k == "RECOMMENDED_CORES")
                st.recommendedCores = std::max(1, std::atoi(v.c_str()));
        }
        pclose(p);
    } else {
        if (readTrimmed("/sys/kernel/sched_ext/state") == "enabled") {
            const std::string ops = readTrimmed("/sys/kernel/sched_ext/root/ops");
            if (!ops.empty())
                st.active = ops;
        } else {
            st.active = (readTrimmed("/proc/sys/kernel/sched_bore") == "1") ? "bore" : "eevdf";
        }
        st.configured = st.active;
    }
    st.recommendedCores = std::clamp(st.recommendedCores, 1, st.physCores);
    if (st.turboCores > 0)
        st.turboCores = std::clamp(st.turboCores, 1, st.physCores);
    return st;
}

static std::string prettySchedulerName(const std::string& id)
{
    if (id == "bore")
        return tr("BORE");
    if (id == "eevdf")
        return tr("EEVDF");
    if (id == "lirio_turbo")
        return tr("Lírio Turbo (sched_ext)");
    if (id == "lirio_lowlat")
        return tr("Low-Latency Gaming (sched_ext)");
    return id;
}

// Styled check row matching Settings' native CheckRow (18 px "check" glyph in theme highlight).
class SchedulerChoiceRow : public ListRow
{
public:
    explicit SchedulerChoiceRow(std::string text)
        : ListRow(std::move(text))
    {
        m_check = addContent<TrailingIcon>("check", 18);
        m_check->setVisible(false);
    }

    void setChecked(bool checked)
    {
        if (checked == m_checked)
            return;
        m_checked = checked;
        m_check->setVisible(checked);
        requestLayout();
    }

protected:
    void layout() override
    {
        m_check->icon()->setColor(Theme::current().highlight);
        ListRow::layout();
    }

private:
    TrailingIcon* m_check = nullptr;
    bool m_checked = false;
};

class SchedulerPage : public Page
{
public:
    explicit SchedulerPage(SettingsWindow& window)
        : Page(window, tr("Scheduler"))
    {
        m_status = queryStatus();
        m_selectedCores = (m_status.turboCores > 0) ? m_status.turboCores : m_status.recommendedCores;

        // Status card
        Section* statusSection = content()->addChild<Section>(tr("Status"));
        statusSection->setLayoutHints({.fillWidth = true});
        Card* statusCard = statusSection->addChild<Card>(Card::Style::List);
        m_activeRow = statusCard->addChild<InfoRow>(tr("Active scheduler"), prettySchedulerName(m_status.active));
        m_coresRow = statusCard->addChild<InfoRow>(tr("Physical cores"), coresSummary());

        // Scheduler selection card
        Section* choiceSection = content()->addChild<Section>(tr("CPU Scheduler"));
        choiceSection->setLayoutHints({.fillWidth = true});
        Card* choiceCard = choiceSection->addChild<Card>(Card::Style::List);
        for (const auto& opt : kOptions) {
            SchedulerChoiceRow* row = choiceCard->addChild<SchedulerChoiceRow>(tr(opt.title));
            const std::string id = opt.id;
            row->onClicked = [this, id] { applyScheduler(id, m_selectedCores); };
            m_rows.push_back({id, row});
        }
        m_hintLabel = choiceSection->addChild<Footnote>(descriptionFor(m_status.active));

        // Lírio Turbo boost core packing section (only visible when Lírio Turbo is active)
        m_turboSection = content()->addChild<Section>(tr("Lírio Turbo Boost Packing"));
        m_turboSection->setLayoutHints({.fillWidth = true});
        Card* turboCard = m_turboSection->addChild<Card>(Card::Style::List);

        m_turboRow = turboCard->addChild<SliderRow>(tr("Cores"));
        const int maxCores = std::max(2, m_status.physCores);
        m_turboRow->setRange(1, maxCores);
        m_turboRow->setStepSize(1);
        m_turboRow->setCaptions("1", std::to_string(maxCores));
        m_turboRow->slider()->setValueToolTip([](double value) {
            return format(tr("{n} cores"), {{"n", std::to_string(int(std::lround(value)))}});
        });
        m_turboRow->setValue(m_selectedCores);
        m_turboRow->onMoved = [this](double value) {
            const int n = std::clamp(int(std::lround(value)), 1, m_status.physCores);
            if (n != m_selectedCores) {
                m_selectedCores = n;
                m_coresRow->setValue(coresSummary());
                m_turboDesc->setText(turboSummary());
            }
        };
        m_turboRow->onPressedChanged = [this] {
            if (!m_turboRow->isPressed() && m_status.active == "lirio_turbo")
                applyScheduler("lirio_turbo", m_selectedCores);
        };

        m_turboDesc = m_turboSection->addChild<Footnote>(turboSummary());

        refreshUi();
    }

    ~SchedulerPage() override { *m_alive = false; }

private:
    struct OptionRow {
        std::string id;
        SchedulerChoiceRow* row;
    };

    std::string coresSummary() const
    {
        if (m_status.active == "lirio_turbo") {
            return format(tr("{total} ({boost} boost)"),
                          {{"total", std::to_string(m_status.physCores)},
                           {"boost", std::to_string(m_selectedCores)}});
        }
        return std::to_string(m_status.physCores);
    }

    std::string turboSummary() const
    {
        return tr("Keeps active tasks inside these physical cores to hold maximum turbo frequency, "
                  "automatically overflowing to all remaining cores when load exceeds them.");
    }

    static std::string descriptionFor(const std::string& id)
    {
        for (const auto& opt : kOptions) {
            if (id == opt.id)
                return tr(opt.subtitle);
        }
        return {};
    }

    void refreshUi()
    {
        m_activeRow->setValue(prettySchedulerName(m_status.active));
        m_coresRow->setValue(coresSummary());
        const std::string selected = m_status.active;
        for (auto& entry : m_rows) {
            entry.row->setChecked(entry.id == selected);
            entry.row->setEnabled(!m_busy);
        }
        m_hintLabel->setText(m_errorText.empty() ? descriptionFor(selected) : m_errorText);
        const bool showTurbo = (selected == "lirio_turbo" && m_status.physCores > 1);
        m_turboSection->setVisible(showTurbo);
        m_turboRow->setSliderEnabled(!m_busy);
        m_turboDesc->setText(turboSummary());
    }

    void applyScheduler(const std::string& id, int turboCores)
    {
        if (m_busy)
            return;
        m_busy = true;
        m_errorText.clear();
        refreshUi();

        LoopHandle loop = EventLoop::current()->handle();
        auto alive = m_alive;
        std::thread([this, alive, loop, id, turboCores] {
            const std::string cmd = "pkexec /System/Binaries/lirio-scheduler set " + id + " "
                                  + std::to_string(turboCores) + " >/dev/null 2>&1";
            const int rc = std::system(cmd.c_str());
            SchedulerStatus updated = queryStatus();
            loop.post([this, alive, rc, id, updated = std::move(updated)]() mutable {
                if (!*alive)
                    return;
                m_busy = false;
                m_status = std::move(updated);
                m_selectedCores = (m_status.turboCores > 0) ? m_status.turboCores : m_status.recommendedCores;
                m_turboRow->setValue(m_selectedCores);
                if (rc != 0 && m_status.active != id)
                    m_errorText = tr("Could not switch scheduler (authentication canceled or unsupported).");
                refreshUi();
            });
        }).detach();
    }

    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);
    SchedulerStatus m_status;
    int m_selectedCores = 4;
    bool m_busy = false;
    std::string m_errorText;

    InfoRow* m_activeRow = nullptr;
    InfoRow* m_coresRow = nullptr;
    Footnote* m_hintLabel = nullptr;
    Section* m_turboSection = nullptr;
    SliderRow* m_turboRow = nullptr;
    Footnote* m_turboDesc = nullptr;
    std::vector<OptionRow> m_rows;
};

} // namespace

static const PageRegistration registration("scheduler", [](SettingsWindow& window) -> std::unique_ptr<Page> {
    return std::make_unique<SchedulerPage>(window);
});

} // namespace settings
