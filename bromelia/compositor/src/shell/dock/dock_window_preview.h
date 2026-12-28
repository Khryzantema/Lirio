// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_DOCK_DOCK_WINDOW_PREVIEW_H_
#define CUTEFISH_SHELL_DOCK_DOCK_WINDOW_PREVIEW_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "base/geometry.h"
#include "shell/dock/dock_model.h"
#include "ui/geometry.h"

namespace cutefish::ui {
class Window;
} // namespace cutefish::ui

namespace cutefish::shell {

class DockWindow;
class Shell;

class DockWindowPreview
{
public:
    DockWindowPreview(DockWindow *dock, Shell *shell);
    ~DockWindowPreview();

    void show(const std::string &appId, const std::string &iconName,
              const std::vector<DockModel::WindowInfo> &windows,
              const base::PointF &target, double farSide);
    void hide();
    bool isShown() const;
    const std::string &appId() const { return m_appId; }

    std::function<void()> onHidden;

private:
    class Card;
    class Content;
    class Animation;

    void finishHide();

    DockWindow *m_dock;
    Shell *m_shell;
    std::unique_ptr<ui::Window> m_window;
    std::unique_ptr<Animation> m_animation;
    std::string m_appId;
    std::shared_ptr<bool> m_showToken;
    bool m_closing = false;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_DOCK_DOCK_WINDOW_PREVIEW_H_
