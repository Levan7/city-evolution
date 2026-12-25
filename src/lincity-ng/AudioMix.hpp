// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>

// All volume changes, including existing preferences and track changes, use
// the same gain mapping. Leave the mastered soundtrack and samples intact.
// Three tracks can overlap: music, one effect and the rain ambience.
namespace AudioMix {
inline constexpr int defaultMusicVolume = 80;
inline constexpr int defaultSoundVolume = 80;
inline constexpr float musicCeiling = 1.10f;
inline constexpr float effectCeiling = .28f;
inline constexpr float rainCeiling = .12f;
inline constexpr float stormIntensity = .42f;

inline float fraction(int volume) {
    return std::clamp(volume, 0, 100) * .01f;
}

inline float musicGain(int volume) {
    const float x = fraction(volume);
    // Lift saved mid-range music settings while keeping 0 silent and 100
    // bounded. The small gain above unity uses the masters' measured headroom.
    return musicCeiling * x * (1.8f - .8f * x);
}

inline float effectGain(int volume, float emphasis = 1.f) {
    return effectCeiling * fraction(volume) * std::clamp(emphasis, 0.f, 1.f);
}

inline float rainGain(int volume, float intensity) {
    const float weather = std::clamp(intensity / stormIntensity, 0.f, 1.f);
    return rainCeiling * fraction(volume) * weather;
}

inline float fadeRain(float current, float target, float elapsedMs) {
    // Retain a gentle fade even though rain has a lower maximum gain.
    const float step = rainCeiling * std::clamp(elapsedMs, 0.f, 100.f) / 600.f;
    return current + std::clamp(target - current, -step, step);
}
}
