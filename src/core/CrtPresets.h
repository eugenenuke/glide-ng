// SPDX-FileCopyrightText: 2020-2026 The DOSBox Staging Team
// SPDX-FileCopyrightText: 2020-2021 Hyllian <sergiogdb@gmail.com>
// SPDX-FileCopyrightText: 2020 Tyrells
// SPDX-FileCopyrightText: 2026 glide-ng Contributors
// SPDX-License-Identifier: MIT

#pragma once

#include <cctype>
#include <cstdint>
#include <string>

namespace GlideWrapper {

/// Selectable CRT presentation shader presets based on Hyllian's CRT shader.
enum class CrtShaderMode : uint8_t {
    Off = 0,
    Auto = 1,
    Vga = 2,
    Vga4k = 3,
    Arcade = 4
};

/// Resolved uniform parameters passed to Vulkan and OpenGL ES CRT presentation shaders.
struct CrtShaderParams {
    float scanlinesStrength{0.85f};
    float beamMinWidth{0.95f};
    float beamMaxWidth{1.30f};
    float colorBoost{2.50f};
    float sharpnessHack{1.0f};
    float phosphorLayout{2.0f};
    float maskIntensity{0.55f};
    float antiRinging{1.0f};
    float inputGamma{2.40f};
    float outputGamma{2.48f};
    float hfilterProfile{0.0f};  // 0.0 = Hermite, 1.0 = Catmull-Rom
};

/// Return canonical lowercase configuration token for @p mode.
inline const char* CrtShaderModeToString(CrtShaderMode mode) noexcept {
    switch (mode) {
        case CrtShaderMode::Off:    return "off";
        case CrtShaderMode::Auto:   return "auto";
        case CrtShaderMode::Vga:    return "vga";
        case CrtShaderMode::Vga4k:  return "vga-4k";
        case CrtShaderMode::Arcade: return "arcade";
    }
    return "off";
}

/// Parse a CRT shader configuration string into @p outMode.
inline bool ParseCrtShaderMode(const std::string& raw, CrtShaderMode& outMode) {
    size_t start = 0;
    while (start < raw.size() &&
           std::isspace(static_cast<unsigned char>(raw[start]))) {
        ++start;
    }
    size_t end = raw.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(raw[end - 1]))) {
        --end;
    }

    std::string s = raw.substr(start, end - start);
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }

    if (s == "off" || s == "none" || s == "0" || s == "false" ||
        s == "no" || s == "disabled") {
        outMode = CrtShaderMode::Off;
        return true;
    }
    if (s == "auto" || s == "on" || s == "1" || s == "true" || s == "yes") {
        outMode = CrtShaderMode::Auto;
        return true;
    }
    if (s == "vga" || s == "vga-1440p" || s == "vga1440p") {
        outMode = CrtShaderMode::Vga;
        return true;
    }
    if (s == "vga-4k" || s == "vga4k" || s == "4k") {
        outMode = CrtShaderMode::Vga4k;
        return true;
    }
    if (s == "arcade" || s == "crt-arcade") {
        outMode = CrtShaderMode::Arcade;
        return true;
    }
    return false;
}

/// Resolve preset parameters for the given guest and destination dimensions.
/// Returns false when the CRT pass should be skipped (mode == Off, invalid dims,
/// or Auto with vertical scale < 2.0x).
inline bool ResolveCrtUniforms(CrtShaderMode mode, uint32_t guestW,
                               uint32_t guestH, uint32_t dstW, uint32_t dstH,
                               CrtShaderParams& out) noexcept {
    if (mode == CrtShaderMode::Off || guestW == 0 || guestH == 0 ||
        dstW == 0 || dstH == 0) {
        return false;
    }

    const auto setVga1440p = [&out]() noexcept {
        out.scanlinesStrength = 0.85f;
        out.beamMinWidth = 0.95f;
        out.beamMaxWidth = 1.30f;
        out.colorBoost = 2.50f;
        out.sharpnessHack = 1.0f;
        out.phosphorLayout = 2.0f;
        out.maskIntensity = 0.55f;
        out.antiRinging = 1.0f;
        out.inputGamma = 2.40f;
        out.outputGamma = 2.48f;
        out.hfilterProfile = 0.0f;
    };

    const auto setVga4k = [&out]() noexcept {
        out.scanlinesStrength = 0.90f;
        out.beamMinWidth = 1.00f;
        out.beamMaxWidth = 1.40f;
        out.colorBoost = 3.65f;
        out.sharpnessHack = 1.0f;
        out.phosphorLayout = 11.0f;
        out.maskIntensity = 0.65f;
        out.antiRinging = 1.0f;
        out.inputGamma = 2.40f;
        out.outputGamma = 2.48f;
        out.hfilterProfile = 0.0f;
    };

    switch (mode) {
        case CrtShaderMode::Auto: {
            const float vScale =
                static_cast<float>(dstH) / static_cast<float>(guestH);
            if (vScale < 2.0f) {
                return false;
            }
            if (vScale >= 3.0f && dstH >= 1800u) {
                setVga4k();
            } else if (vScale >= 3.0f) {
                setVga1440p();
            } else {
                // Lighter VGA curve for 2x..3x vertical scales (e.g. 640x480 @ 1080p)
                out.scanlinesStrength = 0.70f;
                out.beamMinWidth = 0.95f;
                out.beamMaxWidth = 1.25f;
                out.colorBoost = 2.10f;
                out.sharpnessHack = 1.0f;
                out.phosphorLayout = 2.0f;
                out.maskIntensity = 0.45f;
                out.antiRinging = 1.0f;
                out.inputGamma = 2.40f;
                out.outputGamma = 2.40f;
                out.hfilterProfile = 0.0f;
            }
            return true;
        }
        case CrtShaderMode::Vga:
            setVga1440p();
            return true;
        case CrtShaderMode::Vga4k:
            setVga4k();
            return true;
        case CrtShaderMode::Arcade:
            out.scanlinesStrength = 0.75f;
            out.beamMinWidth = 1.00f;
            out.beamMaxWidth = 1.20f;
            out.colorBoost = 2.00f;
            out.sharpnessHack = 1.0f;
            out.phosphorLayout =
                (dstH >= 1800u) ? 17.0f : ((dstH >= 1400u) ? 14.0f : 11.0f);
            out.maskIntensity = 0.30f;
            out.antiRinging = 1.0f;
            out.inputGamma = 2.40f;
            out.outputGamma = 2.25f;
            out.hfilterProfile = 0.0f;
            return true;
        case CrtShaderMode::Off:
            break;
    }
    return false;
}

}  // namespace GlideWrapper
