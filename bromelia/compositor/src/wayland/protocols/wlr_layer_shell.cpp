// Copyright 2026 Lirio Linux
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#include "wayland/protocols/wlr_layer_shell.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "base/geometry.h"
#include "compositor/compositor.h"
#include "compositor/surface.h"
#include "compositor/surface_observer.h"
#include "core/logging.h"
#include "input/seat.h"
#include "scene/node.h"
#include "wayland/protocols/wl_output.h"
#include "wayland/serial_tracker.h"
#include "wayland/server_util.h"
#include "wm/window_manager.h"

#include "xdg-shell-server-protocol.h"
// The generated C header uses `namespace` as a parameter name, which is a C++ keyword.
#define namespace namespace_
#include "wlr-layer-shell-unstable-v1-server-protocol.h"
#undef namespace

namespace cutefish::wayland {

namespace {

constexpr uint32_t kAllAnchors = ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP
        | ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM | ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT
        | ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT;

bool isValidLayer(uint32_t layer)
{
    return layer <= ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY;
}

} // namespace

struct WaylandLayerShell::LayerSurface : compositor::SurfaceObserver {
    struct State {
        uint32_t width = 0;
        uint32_t height = 0;
        uint32_t anchor = 0;
        int32_t exclusiveZone = 0;
        int32_t marginTop = 0;
        int32_t marginRight = 0;
        int32_t marginBottom = 0;
        int32_t marginLeft = 0;
        uint32_t keyboardInteractivity = ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE;
        uint32_t layer = ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND;
    };

    WaylandLayerShell *owner = nullptr;
    wl_resource *resource = nullptr;
    compositor::Surface *surface = nullptr;
    std::string namespaceName;
    std::string outputName;
    bool explicitOutput = false;
    bool configured = false;
    bool mapped = false;
    bool closed = false;
    uint32_t lastConfiguredWidth = 0;
    uint32_t lastConfiguredHeight = 0;
    State pending;
    State current;

    LayerSurface(WaylandLayerShell *owner, wl_resource *resource, compositor::Surface *surface,
                 uint32_t layer, std::string namespaceName, std::optional<std::string> output)
        : owner(owner)
        , resource(resource)
        , surface(surface)
        , namespaceName(std::move(namespaceName))
        , explicitOutput(output.has_value())
    {
        pending.layer = layer;
        current.layer = layer;
        if (output)
            outputName = *output;

        surface->setHasRole(true);
        surface->setHidden(true);
        if (scene::Node *container = owner->layerContainer(layer))
            surface->reparentNode(container);
        surface->addSurfaceObserver(this);
        owner->addLayerSurface(this);
    }

    ~LayerSurface() override
    {
        if (owner)
            owner->removeLayerSurface(this);

        if (surface) {
            const auto alive = surface->lifetimeToken();
            surface->removeSurfaceObserver(this);
            if (owner && owner->seat() && !owner->seat()->wasShutdown()
                && owner->seat()->focusedSurface() == surface) {
                owner->seat()->setFocusedSurface(nullptr);
            }
            surface->setHidden(true);
            if (*alive) {
                (*alive)->reparentNode(nullptr);
                (*alive)->setHasRole(false);
            }
            surface = nullptr;
        }

        if (owner && owner->compositor())
            owner->compositor()->scheduleRepaint();
    }

    void onSurfaceDestroying(compositor::Surface *) override
    {
        if (owner && owner->seat() && !owner->seat()->wasShutdown()
            && owner->seat()->focusedSurface() == surface) {
            owner->seat()->setFocusedSurface(nullptr);
        }
        surface = nullptr;
        mapped = false;
    }

    std::optional<base::Rect> resolveOutputBounds() const
    {
        if (!owner || !owner->compositor())
            return std::nullopt;
        const auto &views = owner->compositor()->outputViews();
        if (views.empty())
            return std::nullopt;

        if (!outputName.empty()) {
            for (const auto &view : views) {
                if (view.waylandName == outputName)
                    return view.bounds;
            }
            if (explicitOutput)
                return std::nullopt;
        }
        return views.front().bounds;
    }

    bool computeConfigureSize(const base::Rect &outputBounds, uint32_t &outWidth,
                              uint32_t &outHeight) const
    {
        const bool anchorLeft = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT) != 0;
        const bool anchorRight = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT) != 0;
        const bool anchorTop = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP) != 0;
        const bool anchorBottom = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM) != 0;

        int32_t width = static_cast<int32_t>(current.width);
        if (width == 0) {
            if (anchorLeft && anchorRight) {
                width = std::max(0, outputBounds.width() - current.marginLeft - current.marginRight);
            } else {
                wl_resource_post_error(
                        resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_SIZE,
                        "width 0 requires both left and right anchors");
                return false;
            }
        }

        int32_t height = static_cast<int32_t>(current.height);
        if (height == 0) {
            if (anchorTop && anchorBottom) {
                height = std::max(0, outputBounds.height() - current.marginTop
                                             - current.marginBottom);
            } else {
                wl_resource_post_error(
                        resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_SIZE,
                        "height 0 requires both top and bottom anchors");
                return false;
            }
        }

        outWidth = static_cast<uint32_t>(width);
        outHeight = static_cast<uint32_t>(height);
        return true;
    }

    base::Point computePosition(const base::Rect &outputBounds, const base::Size &size) const
    {
        const bool anchorLeft = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_LEFT) != 0;
        const bool anchorRight = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT) != 0;
        const bool anchorTop = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP) != 0;
        const bool anchorBottom = (current.anchor & ZWLR_LAYER_SURFACE_V1_ANCHOR_BOTTOM) != 0;

        int x = outputBounds.x();
        if (anchorLeft)
            x = outputBounds.x() + current.marginLeft;
        else if (anchorRight)
            x = outputBounds.x() + outputBounds.width() - current.marginRight - size.width();
        else
            x = outputBounds.x() + (outputBounds.width() - size.width()) / 2;

        int y = outputBounds.y();
        if (anchorTop)
            y = outputBounds.y() + current.marginTop;
        else if (anchorBottom)
            y = outputBounds.y() + outputBounds.height() - current.marginBottom - size.height();
        else
            y = outputBounds.y() + (outputBounds.height() - size.height()) / 2;

        return base::Point(x, y);
    }

    void sendConfigure(uint32_t width, uint32_t height)
    {
        if (!resource || closed || !owner || !owner->serialTracker())
            return;
        const uint32_t serial = owner->serialTracker()->nextSerial(SerialTracker::OTHER_EVENT);
        zwlr_layer_surface_v1_send_configure(resource, serial, width, height);
        configured = true;
        lastConfiguredWidth = width;
        lastConfiguredHeight = height;
    }

    void sendClosed()
    {
        if (!resource || closed)
            return;
        closed = true;
        zwlr_layer_surface_v1_send_closed(resource);
        if (surface)
            surface->setHidden(true);
        mapped = false;
    }

    void updateLayoutForOutputChange()
    {
        if (closed || !surface)
            return;
        const auto outputBounds = resolveOutputBounds();
        if (!outputBounds) {
            sendClosed();
            return;
        }
        if (!configured)
            return;

        uint32_t width = 0;
        uint32_t height = 0;
        if (!computeConfigureSize(*outputBounds, width, height))
            return;

        if (width != lastConfiguredWidth || height != lastConfiguredHeight)
            sendConfigure(width, height);

        if (mapped && surface->hasContents()) {
            const base::Size content = surface->contentSize();
            const base::Size effective(content.width() > 0 ? content.width() : int(width),
                                       content.height() > 0 ? content.height() : int(height));
            surface->setPosition(computePosition(*outputBounds, effective));
            if (owner && owner->compositor())
                owner->compositor()->scheduleRepaint();
        }
    }

    void onSurfaceCommit(compositor::Surface *) override
    {
        if (closed || !surface || !owner)
            return;

        const bool layerChanged = current.layer != pending.layer;
        current = pending;

        if (layerChanged) {
            if (scene::Node *container = owner->layerContainer(current.layer))
                surface->reparentNode(container);
        }

        const auto outputBounds = resolveOutputBounds();
        if (!outputBounds) {
            sendClosed();
            return;
        }

        uint32_t cfgWidth = 0;
        uint32_t cfgHeight = 0;
        if (!computeConfigureSize(*outputBounds, cfgWidth, cfgHeight))
            return;

        if (!configured || cfgWidth != lastConfiguredWidth || cfgHeight != lastConfiguredHeight) {
            sendConfigure(cfgWidth, cfgHeight);
            if (!surface->hasContents())
                return;
        }

        if (surface->hasContents()) {
            if (scene::Node *container = owner->layerContainer(current.layer))
                surface->reparentNode(container);

            const base::Size content = surface->contentSize();
            const base::Size effective(content.width() > 0 ? content.width() : int(cfgWidth),
                                       content.height() > 0 ? content.height() : int(cfgHeight));
            surface->setPosition(computePosition(*outputBounds, effective));
            const bool newlyMapped = !mapped;
            mapped = true;
            surface->setHidden(false);

            if (current.keyboardInteractivity
                        == ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE
                && (current.layer == ZWLR_LAYER_SHELL_V1_LAYER_TOP
                    || current.layer == ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY)
                && owner->seat() && !owner->seat()->wasShutdown()
                && owner->seat()->allowsFocus(surface)) {
                owner->seat()->setFocusedSurface(surface);
            }

            if ((newlyMapped || layerChanged) && owner->windowManager())
                owner->windowManager()->restackScene();
            if (owner->compositor())
                owner->compositor()->scheduleRepaint();
        } else if (mapped) {
            mapped = false;
            surface->setHidden(true);
            if (owner->seat() && !owner->seat()->wasShutdown()
                && owner->seat()->focusedSurface() == surface) {
                owner->seat()->setFocusedSurface(nullptr);
            }
            if (owner->compositor())
                owner->compositor()->scheduleRepaint();
        }
    }
};

namespace {

void layerSurfaceSetSize(wl_client *, wl_resource *resource, uint32_t width, uint32_t height)
{
    auto *layerSurface = getUserDataAs<WaylandLayerShell::LayerSurface>(resource);
    if (!layerSurface)
        return;
    layerSurface->pending.width = width;
    layerSurface->pending.height = height;
}

void layerSurfaceSetAnchor(wl_client *, wl_resource *resource, uint32_t anchor)
{
    auto *layerSurface = getUserDataAs<WaylandLayerShell::LayerSurface>(resource);
    if (!layerSurface)
        return;
    if ((anchor & ~kAllAnchors) != 0) {
        wl_resource_post_error(resource, ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_ANCHOR,
                               "invalid anchor bitmask %u", anchor);
        return;
    }
    layerSurface->pending.anchor = anchor;
}

void layerSurfaceSetExclusiveZone(wl_client *, wl_resource *resource, int32_t zone)
{
    auto *layerSurface = getUserDataAs<WaylandLayerShell::LayerSurface>(resource);
    if (!layerSurface)
        return;
    layerSurface->pending.exclusiveZone = zone;
}

void layerSurfaceSetMargin(wl_client *, wl_resource *resource, int32_t top, int32_t right,
                           int32_t bottom, int32_t left)
{
    auto *layerSurface = getUserDataAs<WaylandLayerShell::LayerSurface>(resource);
    if (!layerSurface)
        return;
    layerSurface->pending.marginTop = top;
    layerSurface->pending.marginRight = right;
    layerSurface->pending.marginBottom = bottom;
    layerSurface->pending.marginLeft = left;
}

void layerSurfaceSetKeyboardInteractivity(wl_client *, wl_resource *resource,
                                          uint32_t keyboardInteractivity)
{
    auto *layerSurface = getUserDataAs<WaylandLayerShell::LayerSurface>(resource);
    if (!layerSurface)
        return;
    const uint32_t maxMode = wl_resource_get_version(resource) >= 4
            ? ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_ON_DEMAND
            : ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE;
    if (keyboardInteractivity > maxMode) {
        wl_resource_post_error(resource,
                               ZWLR_LAYER_SURFACE_V1_ERROR_INVALID_KEYBOARD_INTERACTIVITY,
                               "invalid keyboard interactivity %u", keyboardInteractivity);
        return;
    }
    layerSurface->pending.keyboardInteractivity = keyboardInteractivity;
}

void layerSurfaceGetPopup(wl_client *, wl_resource *, wl_resource *)
{
    // Popups parented to layer surfaces are accepted without error.
}

void layerSurfaceAckConfigure(wl_client *, wl_resource *, uint32_t)
{
}

void layerSurfaceDestroy(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

void layerSurfaceSetLayer(wl_client *, wl_resource *resource, uint32_t layer)
{
    auto *layerSurface = getUserDataAs<WaylandLayerShell::LayerSurface>(resource);
    if (!layerSurface)
        return;
    if (!isValidLayer(layer)) {
        wl_resource_post_error(resource, ZWLR_LAYER_SHELL_V1_ERROR_INVALID_LAYER,
                               "invalid layer %u", layer);
        return;
    }
    layerSurface->pending.layer = layer;
}

const struct zwlr_layer_surface_v1_interface kLayerSurfaceImpl = {
    layerSurfaceSetSize,
    layerSurfaceSetAnchor,
    layerSurfaceSetExclusiveZone,
    layerSurfaceSetMargin,
    layerSurfaceSetKeyboardInteractivity,
    layerSurfaceGetPopup,
    layerSurfaceAckConfigure,
    layerSurfaceDestroy,
    layerSurfaceSetLayer,
};

void layerShellGetLayerSurface(wl_client *client, wl_resource *resource, uint32_t id,
                               wl_resource *surfaceResource, wl_resource *outputResource,
                               uint32_t layer, const char *namespaceName)
{
    auto *shell = getUserDataAs<WaylandLayerShell>(resource);
    auto *surface = getUserDataAs<compositor::Surface>(surfaceResource);
    if (!shell || !surface)
        return;

    if (!isValidLayer(layer)) {
        wl_resource_post_error(resource, ZWLR_LAYER_SHELL_V1_ERROR_INVALID_LAYER,
                               "invalid layer %u", layer);
        return;
    }
    if (surface->hasRole()) {
        wl_resource_post_error(resource, ZWLR_LAYER_SHELL_V1_ERROR_ROLE,
                               "wl_surface already has a role");
        return;
    }
    if (surface->hasContents() || surface->hasPendingAttachedBuffer()) {
        wl_resource_post_error(resource, ZWLR_LAYER_SHELL_V1_ERROR_ALREADY_CONSTRUCTED,
                               "wl_surface already has a buffer attached");
        return;
    }

    wl_resource *layerResource = wl_resource_create(client, &zwlr_layer_surface_v1_interface,
                                                    wl_resource_get_version(resource), id);
    if (!layerResource) {
        wl_client_post_no_memory(client);
        return;
    }

    std::optional<std::string> outputName;
    if (outputResource)
        outputName = outputNameFromResource(outputResource);

    auto layerSurface = std::make_unique<WaylandLayerShell::LayerSurface>(
            shell, layerResource, surface, layer, namespaceName ? namespaceName : "",
            std::move(outputName));
    setImplementation(layerResource, &kLayerSurfaceImpl, std::move(layerSurface));

    CF_DEBUG(cfWayland) << "zwlr_layer_surface_v1 created: namespace="
                        << (namespaceName ? namespaceName : "") << " layer=" << layer;
}

void layerShellDestroy(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

const struct zwlr_layer_shell_v1_interface kLayerShellImpl = {
    layerShellGetLayerSurface,
    layerShellDestroy,
};

void bindLayerShell(wl_client *client, void *data, uint32_t version, uint32_t id)
{
    wl_resource *resource = wl_resource_create(
            client, &zwlr_layer_shell_v1_interface, std::min(version, kWlrLayerShellVersion), id);
    if (!resource) {
        wl_client_post_no_memory(client);
        return;
    }
    wl_resource_set_implementation(resource, &kLayerShellImpl, data, nullptr);
}

} // namespace

WaylandLayerShell::WaylandLayerShell(compositor::Compositor *compositor,
                                     wm::WindowManager *windowManager, input::Seat *seat,
                                     SerialTracker *serialTracker,
                                     std::array<scene::Node *, 4> layerContainers)
    : m_compositor(compositor)
    , m_windowManager(windowManager)
    , m_seat(seat)
    , m_serialTracker(serialTracker)
    , m_layerContainers(layerContainers)
{
    if (m_compositor) {
        m_outputViewsChanged = m_compositor->outputViewsChanged.connect([this] {
            onOutputViewsChanged();
        });
    }
}

WaylandLayerShell::~WaylandLayerShell()
{
    m_outputViewsChanged.reset();
    for (LayerSurface *surface : m_surfaces)
        surface->owner = nullptr;
    m_surfaces.clear();
}

scene::Node *WaylandLayerShell::layerContainer(uint32_t layer) const
{
    if (layer >= m_layerContainers.size())
        return nullptr;
    return m_layerContainers[layer];
}

void WaylandLayerShell::addLayerSurface(LayerSurface *surface)
{
    m_surfaces.push_back(surface);
}

void WaylandLayerShell::removeLayerSurface(LayerSurface *surface)
{
    std::erase(m_surfaces, surface);
}

void WaylandLayerShell::onOutputViewsChanged()
{
    // Copy list in case a client responds or surfaces are destroyed.
    const auto surfaces = m_surfaces;
    for (LayerSurface *surface : surfaces)
        surface->updateLayoutForOutputChange();
}

wl_global *createWlrLayerShellGlobal(wl_display *display, WaylandLayerShell *shell)
{
    return wl_global_create(display, &zwlr_layer_shell_v1_interface, kWlrLayerShellVersion, shell,
                            bindLayerShell);
}

} // namespace cutefish::wayland
