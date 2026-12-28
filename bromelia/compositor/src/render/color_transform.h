// Copyright 2026 Reion Wong <reionwong@gmail.com>
// Use of this source code is governed by a BSD-style license that can be
// found in the LICENSE file.

#pragma once

#include <array>

namespace cutefish::render {

// Applied to the encoded values the display is sent, after composition.
struct ColorTransform {
    float red = 1;
    float green = 1;
    float blue = 1;
    float saturation = 1;

    bool isIdentity() const { return red == 1 && green == 1 && blue == 1 && saturation == 1; }

    // Row-major 3x3 matrix combining Rec.709 saturation with per-channel gains.
    std::array<float, 9> matrix() const
    {
        const float s = saturation;
        const float inv = 1.0f - s;
        constexpr float rw = 0.2126f;
        constexpr float gw = 0.7152f;
        constexpr float bw = 0.0722f;
        const float r0 = rw * inv;
        const float g0 = gw * inv;
        const float b0 = bw * inv;
        return {
                red * (r0 + s), red * g0, red * b0,
                green * r0, green * (g0 + s), green * b0,
                blue * r0, blue * g0, blue * (b0 + s),
        };
    }

    friend bool operator==(const ColorTransform &, const ColorTransform &) = default;
};

} // namespace cutefish::render
