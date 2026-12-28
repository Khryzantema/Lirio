// SPDX-License-Identifier: BSD-3-Clause

#pragma once

#include "appimage.h"
#include "flatpak.h"

#include "ui/window.h"

#include <functional>
#include <memory>
#include <string>

namespace cutefish::ui {
class Label;
}

namespace store {

class PillButton;

// macOS .dmg-style drag-to-install window for local .AppImage, .flatpak,
// .flatpakref, and .flatpakrepo files.
class InstallerWindow
{
public:
    explicit InstallerWindow(std::string filePath, std::function<void()> onInstalled = {},
                             bool quitOnClose = false);
    ~InstallerWindow();

    void show();

    // Returns true if the given path has an installable extension.
    static bool isSupportedFile(const std::string& path);

private:
    enum class Kind { AppImage, FlatpakBundle, FlatpakRef, FlatpakRepo, Unknown };
    enum class Phase { Ready, Installing, Done, Failed };

    class Root;
    class DragCanvas;

    void inspectPackage();
    void startInstall();
    void cancelInstall();
    void updatePhaseUi();

    std::string m_filePath;
    std::function<void()> m_onInstalled;
    Kind m_kind = Kind::Unknown;
    Phase m_phase = Phase::Ready;

    std::string m_appName;
    std::string m_subtitle;
    std::string m_iconPath;
    std::string m_previewTempDir;
    std::string m_installedAppImageId;
    std::string m_statusText;
    int m_progress = 0;
    bool m_systemWide = false;

    flatpak::CancelFn m_cancelHandle;
    std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

    cutefish::ui::Window m_window;
    Root* m_root = nullptr;
    DragCanvas* m_canvas = nullptr;
    cutefish::ui::Label* m_titleLabel = nullptr;
    cutefish::ui::Label* m_subtitleLabel = nullptr;
    cutefish::ui::Label* m_hintLabel = nullptr;
    PillButton* m_scopeBtn = nullptr;
    PillButton* m_secondaryBtn = nullptr;
    PillButton* m_primaryBtn = nullptr;
};

} // namespace store
