// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "backend.h"

#include "ui/window.h"

#include <memory>
#include <string>
#include <vector>

namespace cutefish::ui {
class Label;
}

namespace installer {

enum class Step {
    Welcome = 0,
    Disk = 1,
    Account = 2,
    Confirm = 3,
    Installing = 4,
};

class InstallerAppWindow
{
public:
    InstallerAppWindow();
    ~InstallerAppWindow();

    void show();

private:
    class RootView;

    void onLanguageSelected(int langIndex);
    void refreshDisks();
    void rebuildRegionCombos();
    bool validateAccount(std::string& errorOut) const;
    void goToStep(Step step);
    void beginInstall();
    void handleInstallEvent(const InstallEvent& ev);
    void updateInstallWidgets();
    void updateFooter();
    void retranslateAll();

    std::unique_ptr<cutefish::ui::Window> m_window;
    RootView* m_root = nullptr;
    cutefish::ui::View* m_instBar = nullptr;
    cutefish::ui::Label* m_instPct = nullptr;
    std::vector<cutefish::ui::Label*> m_instStepLabels;
    cutefish::ui::Label* m_instLogLbl = nullptr;

    Metadata m_meta;
    Translator m_tr;
    std::vector<DiskInfo> m_disks;

    Step m_step = Step::Welcome;
    int m_selectedLang = -1;
    int m_selectedDisk = -1;

    std::string m_fullName;
    std::string m_username;
    bool m_usernameEdited = false;
    std::string m_password;
    std::string m_passwordConfirm;
    std::string m_hostname = "lirio";

    std::vector<std::string> m_orderedTimezones;
    std::vector<KeymapDef> m_orderedKeymaps;
    std::string m_selectedTz = "UTC";
    std::string m_selectedKmXkb = "us";
    std::string m_selectedKmVconsole = "us";
    std::string m_selectedKmLabel = "English (US)";

    std::string m_accountError;

    bool m_installing = false;
    bool m_installDone = false;
    bool m_installFailed = false;
    int m_installStep = 0;
    int m_installProgress = 0;
    std::string m_installDetail;
    std::string m_installError;
    std::vector<std::string> m_logs;
};

} // namespace installer
