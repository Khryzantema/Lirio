// Copyright 2026 Lirio Linux
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_WAYLAND_PROTOCOLS_WLR_LAYER_SHELL_H_
#define CUTEFISH_WAYLAND_PROTOCOLS_WLR_LAYER_SHELL_H_

#include <wayland-server-core.h>

#include <array>
#include <cstdint>
#include <vector>

#include "base/signal.h"

namespace cutefish::compositor {
class Compositor;
}

namespace cutefish::input {
class Seat;
}

namespace cutefish::scene {
class Node;
}

namespace cutefish::wm {
class WindowManager;
}

namespace cutefish::wayland {

class SerialTracker;

constexpr uint32_t kWlrLayerShellVersion = 4;

class WaylandLayerShell
{
public:
    WaylandLayerShell(compositor::Compositor *compositor, wm::WindowManager *windowManager,
                      input::Seat *seat, SerialTracker *serialTracker,
                      std::array<scene::Node *, 4> layerContainers);
    WaylandLayerShell(const WaylandLayerShell &) = delete;
    WaylandLayerShell &operator=(const WaylandLayerShell &) = delete;
    ~WaylandLayerShell();

    compositor::Compositor *compositor() const { return m_compositor; }
    wm::WindowManager *windowManager() const { return m_windowManager; }
    input::Seat *seat() const { return m_seat; }
    SerialTracker *serialTracker() const { return m_serialTracker; }
    scene::Node *layerContainer(uint32_t layer) const;

    struct LayerSurface;

    void addLayerSurface(LayerSurface *surface);
    void removeLayerSurface(LayerSurface *surface);

private:
    void onOutputViewsChanged();

    compositor::Compositor *m_compositor = nullptr;
    wm::WindowManager *m_windowManager = nullptr;
    input::Seat *m_seat = nullptr;
    SerialTracker *m_serialTracker = nullptr;
    std::array<scene::Node *, 4> m_layerContainers {};
    std::vector<LayerSurface *> m_surfaces;
    base::Subscription m_outputViewsChanged;
};

wl_global *createWlrLayerShellGlobal(wl_display *display, WaylandLayerShell *shell);

} // namespace cutefish::wayland

#endif // CUTEFISH_WAYLAND_PROTOCOLS_WLR_LAYER_SHELL_H_
