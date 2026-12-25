// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

// All volume changes, including existing preferences and track changes, use
// the same gain mapping. Leave the mastered soundtrack and samples intact.
// Three tracks can overlap: music, one effect and the rain ambience.
namespace AudioMix {
inline constexpr int defaultMusicVolume = 80;
inline constexpr int defaultSoundVolume = 100;
inline constexpr float musicCeiling = 1.21f;
inline constexpr float effectCeiling = .90f * .93f; // 7% below Hotfix 1
inline constexpr float rainCeiling = effectCeiling * .42f;
inline constexpr float stormIntensity = .42f;
inline constexpr float limiterKnee = .82f;
inline constexpr float limiterCeiling = .96f;

inline float fraction(int volume) {
    return std::clamp(volume, 0, 100) * .01f;
}

inline float musicGain(int volume) {
    const float x = fraction(volume);
    // Lift saved mid-range music settings while keeping 0 silent and 100
    // bounded. Hotfix 1 raises the Preview 38 music curve by 10%.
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
    // Keep the rain transition gentle, with a 600ms maximum-volume fade.
    const float step = rainCeiling * std::clamp(elapsedMs, 0.f, 100.f) / 600.f;
    return current + std::clamp(target - current, -step, step);
}

// Linked-channel soft peak protection. Single tracks normally fall below
// the knee. Only loud overlapping peaks are gently compressed, without a
// persistent reduction in music or effect volume. No allocation or locks.
inline float limitedPeak(float peak) {
    if(peak <= limiterKnee) return peak;
    const float span = limiterCeiling - limiterKnee;
    const float excess = peak - limiterKnee;
    return limiterKnee + span * (excess / (span + excess));
}

inline void limitMix(float* pcm, int samples, int channels) {
    if(!pcm || samples <= 0) return;
    channels = std::max(1, channels);
    for(int i = 0; i < samples;) {
        const int count = std::min(channels, samples - i);
        float peak = 0.f;
        for(int c = 0; c < count; ++c) {
            float& sample = pcm[i+c];
            if(!std::isfinite(sample)) sample = 0.f;
            peak = std::max(peak, std::abs(sample));
        }
        if(peak > limiterKnee) {
            const float gain = limitedPeak(peak) / peak;
            for(int c = 0; c < count; ++c) pcm[i+c] *= gain;
        }
        i += count;
    }
}
}
