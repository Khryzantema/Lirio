// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#ifndef CUTEFISH_SHELL_LAUNCHPAD_LAUNCHPAD_TWEEN_H_
#define CUTEFISH_SHELL_LAUNCHPAD_LAUNCHPAD_TWEEN_H_

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>

#include "ui/animation.h"
#include "ui/frame_client.h"

namespace cutefish::shell {

namespace easing {

inline double linear(double t)
{
    return t;
}

inline double outCubic(double t)
{
    const double u = t - 1;
    return u * u * u + 1;
}

inline double outBack(double t)
{
    constexpr double s = 1.70158;
    const double u = t - 1;
    return u * u * ((s + 1) * u + s) + 1;
}

inline double inOutQuad(double t)
{
    return t < 0.5 ? 2 * t * t : -2 * t * t + 4 * t - 1;
}

} // namespace easing

class LaunchpadTween
{
public:
    using Curve = double (*)(double);

    LaunchpadTween() = default;
    LaunchpadTween(const LaunchpadTween &) = delete;
    LaunchpadTween &operator=(const LaunchpadTween &) = delete;

    // `update` hears each value, the last one `to`.
    void start(ui::Window *window, double from, double to, std::chrono::milliseconds duration, Curve curve,
               std::function<void(double)> update)
    {
        m_to = to;
        m_update = std::move(update);
        if (!window || duration.count() <= 0) {
            finish();
            return;
        }
        if (!m_animation || m_animation->window() != window)
            m_animation = std::make_unique<ui::Animation>(window);
        m_animation->stop();
        m_animation->setEasing(ui::Animation::Easing::Linear);
        m_animation->setDuration(duration);
        m_running = true;
        m_animation->onUpdate = [this, from, to, curve](double t) {
            m_value = from + (to - from) * curve(t);
            if (m_update)
                m_update(m_value);
        };
        m_animation->onFinished = [this] {
            m_running = false;
            m_value = m_to;
        };
        m_value = from;
        m_animation->start();
    }

    void finish()
    {
        if (m_animation)
            m_animation->stop();
        m_running = false;
        m_value = m_to;
        if (m_update)
            m_update(m_to);
    }

    void stop()
    {
        if (m_animation)
            m_animation->stop();
        m_running = false;
    }

    bool isRunning() const { return m_running; }
    double target() const { return m_to; }

private:
    std::unique_ptr<ui::Animation> m_animation;
    std::function<void(double)> m_update;
    double m_value = 0;
    double m_to = 0;
    bool m_running = false;
};

class LaunchpadSpring
{
public:
    LaunchpadSpring() = default;
    LaunchpadSpring(const LaunchpadSpring &) = delete;
    LaunchpadSpring &operator=(const LaunchpadSpring &) = delete;

    // Keeps its speed if already running; `update` hears each value, the last
    // one `to`.
    void start(ui::Window *window, double from, double to, std::function<void(double)> update)
    {
        m_value = from;
        m_to = to;
        m_update = std::move(update);
        if (!window) {
            finish();
            return;
        }
        if (!m_driver || m_driver->window() != window) {
            m_driver = std::make_unique<Driver>(window, this);
            m_running = false;
            m_velocity = 0;
        }
        if (!m_running) {
            m_running = true;
            m_driver->start();
        }
    }

    void finish()
    {
        stop();
        m_value = m_to;
        if (m_update)
            m_update(m_to);
    }

    void stop()
    {
        if (m_driver)
            m_driver->stop();
        m_running = false;
        m_velocity = 0;
    }

    bool isRunning() const { return m_running; }
    double target() const { return m_to; }

private:
    // Radians per second.
    static constexpr double kFrequency = 2 * 3.14159265358979 / 0.25;
    static constexpr double kRestDistance = 0.1;
    static constexpr double kRestSpeed = 5.0;

    class Driver final : public ui::FrameClient
    {
    public:
        Driver(ui::Window *window, LaunchpadSpring *spring)
            : FrameClient(window)
            , m_spring(spring)
        {
        }

        void start()
        {
            m_lastNs = 0;
            startTicking();
        }

        void stop() { stopTicking(); }

    protected:
        void tick(uint64_t frameTimeNs) override
        {
            const double seconds = m_lastNs ? double(frameTimeNs - m_lastNs) / 1e9 : 1.0 / 60;
            m_lastNs = frameTimeNs;
            m_spring->step(seconds);
        }

    private:
        LaunchpadSpring *m_spring;
        uint64_t m_lastNs = 0;
    };

    void step(double seconds)
    {
        const double offset = m_value - m_to;
        const double coefficient = m_velocity + kFrequency * offset;
        const double decay = std::exp(-kFrequency * seconds);
        const double next = (offset + coefficient * seconds) * decay;
        m_velocity = (m_velocity - kFrequency * coefficient * seconds) * decay;
        if (std::abs(next) < kRestDistance && std::abs(m_velocity) < kRestSpeed) {
            finish();
            return;
        }
        m_value = m_to + next;
        if (m_update)
            m_update(m_value);
    }

    std::unique_ptr<Driver> m_driver;
    std::function<void(double)> m_update;
    double m_value = 0;
    double m_velocity = 0;
    double m_to = 0;
    bool m_running = false;
};

// Dock-style proximity magnification wave for 2D icon grids.
class LaunchpadProximityMagnifier
{
public:
    static constexpr double kAmountRampMs = 140.0;
    static constexpr double kFocusSettleMs = 120.0;
    static constexpr double kFrameIntervalMs = 1000.0 / 60.0;
    static constexpr double kSettledTimeConstants = 6.64;
    static constexpr double kOffsetSnap = 1e-2;

    LaunchpadProximityMagnifier() = default;
    LaunchpadProximityMagnifier(const LaunchpadProximityMagnifier &) = delete;
    LaunchpadProximityMagnifier &operator=(const LaunchpadProximityMagnifier &) = delete;

    void setOnUpdate(std::function<void()> update) { m_update = std::move(update); }

    void track(ui::Window *window, double x, double y)
    {
        if (!m_tracking) {
            if (amount() > 0.0) {
                m_offsetX = focusX() - x;
                m_offsetY = focusY() - y;
            } else {
                m_offsetX = m_offsetY = 0.0;
            }
            m_velX = m_velY = 0.0;
            m_tracking = true;
        }
        m_pointerX = x;
        m_pointerY = y;
        m_target = 1.0;
        startDriver(window);
        if (m_update)
            m_update();
    }

    void leave(ui::Window *window)
    {
        if (!m_tracking && m_target == 0.0)
            return;
        m_pointerX = focusX();
        m_pointerY = focusY();
        m_offsetX = m_offsetY = 0.0;
        m_velX = m_velY = 0.0;
        m_tracking = false;
        m_target = 0.0;
        if (m_progress > 0.0)
            startDriver(window);
        if (m_update)
            m_update();
    }

    void reset()
    {
        if (m_driver)
            m_driver->stop();
        m_tracking = false;
        m_progress = 0.0;
        m_target = 0.0;
        m_offsetX = m_offsetY = 0.0;
        m_velX = m_velY = 0.0;
        m_lastMs = -1.0;
        if (m_update)
            m_update();
    }

    double amount() const { return m_progress * m_progress * (3.0 - 2.0 * m_progress); }
    double focusX() const { return m_pointerX + m_offsetX; }
    double focusY() const { return m_pointerY + m_offsetY; }
    bool isActive() const { return m_progress > 0.0 || m_target > 0.0; }

    static double scaleAt(double iconX, double iconY, double focusX, double focusY, double amount,
                          double peak, double radius)
    {
        if (amount <= 0.0 || peak <= 1.0 || radius <= 0.0)
            return 1.0;
        const double d = std::hypot(iconX - focusX, iconY - focusY);
        if (d >= radius)
            return 1.0;
        const double w = 0.5 * (1.0 + std::cos(std::numbers::pi * d / radius));
        // Squared raised-cosine gives a steep, focused ramp so the hovered icon
        // clearly stands out while neighbors still swell smoothly as the cursor approaches.
        const double weight = w * w;
        return 1.0 + amount * (peak - 1.0) * weight;
    }

private:
    class Driver final : public ui::FrameClient
    {
    public:
        Driver(ui::Window *window, LaunchpadProximityMagnifier *owner)
            : FrameClient(window)
            , m_owner(owner)
        {
        }

        void start()
        {
            if (!isTicking())
                startTicking();
        }

        void stop()
        {
            if (isTicking())
                stopTicking();
        }

    protected:
        void tick(uint64_t frameTimeNs) override { m_owner->advance(double(frameTimeNs) / 1e6); }

    private:
        LaunchpadProximityMagnifier *m_owner;
    };

    static void springAxis(double &value, double &velocity, double seconds)
    {
        const double rate = kSettledTimeConstants / (kFocusSettleMs / 1000.0);
        const double drive = velocity + rate * value;
        const double decay = std::exp(-rate * seconds);
        value = (value + drive * seconds) * decay;
        velocity = (velocity - rate * drive * seconds) * decay;
        if (std::abs(value) < kOffsetSnap && std::abs(velocity) < kOffsetSnap * rate) {
            value = 0.0;
            velocity = 0.0;
        }
    }

    void startDriver(ui::Window *window)
    {
        if (!window) {
            m_progress = m_target;
            m_offsetX = m_offsetY = 0.0;
            m_velX = m_velY = 0.0;
            return;
        }
        if (!m_driver || m_driver->window() != window)
            m_driver = std::make_unique<Driver>(window, this);
        m_driver->start();
    }

    void advance(double nowMs)
    {
        const double elapsedMs = m_lastMs < 0.0 ? kFrameIntervalMs
                                                : std::clamp(nowMs - m_lastMs, 0.0, kFrameIntervalMs);
        m_lastMs = nowMs;
        const double step = elapsedMs / kAmountRampMs;
        m_progress = m_target > m_progress ? std::min(m_target, m_progress + step)
                                           : std::max(m_target, m_progress - step);
        springAxis(m_offsetX, m_velX, elapsedMs / 1000.0);
        springAxis(m_offsetY, m_velY, elapsedMs / 1000.0);
        if (m_update)
            m_update();
        if (m_progress == m_target && m_offsetX == 0.0 && m_offsetY == 0.0 && m_velX == 0.0 && m_velY == 0.0) {
            m_lastMs = -1.0;
            if (m_driver)
                m_driver->stop();
        }
    }

    std::unique_ptr<Driver> m_driver;
    std::function<void()> m_update;
    bool m_tracking = false;
    double m_pointerX = 0.0;
    double m_pointerY = 0.0;
    double m_offsetX = 0.0;
    double m_offsetY = 0.0;
    double m_velX = 0.0;
    double m_velY = 0.0;
    double m_progress = 0.0;
    double m_target = 0.0;
    double m_lastMs = -1.0;
};

} // namespace cutefish::shell

#endif // CUTEFISH_SHELL_LAUNCHPAD_LAUNCHPAD_TWEEN_H_
