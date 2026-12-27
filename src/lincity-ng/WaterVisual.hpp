// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Shared, original animated water overlay. Pixel coordinates are transformed
// into tile coordinates, so the effect never paints outside a water diamond.
// The four mask bits are north, east, south, west (land neighbours).
namespace WaterVisual {
inline constexpr int width = 96, height = 48, frames = 24, period = 3000;
inline constexpr float tau = 6.28318530718f;
inline constexpr float minimumZoom = .25f;
using Pixel = std::array<std::uint8_t,4>;
inline int frame(int ms) { return ((ms % period + period) % period) * frames / period; }
inline float bell(float x, float radius) {
  const float t = x / radius;
  return std::exp(-t*t);
}
inline float smooth(float t) {
  t = std::clamp(t,0.f,1.f);
  return t*t*(3.f-2.f*t);
}
inline Pixel pixel(int mask, int animation, int x, int y) {
  const float sx = (x+.5f)/width-.5f, sy = (y+.5f)/height;
  const float u = sy+sx, v = sy-sx;
  if(u<0.f || u>1.f || v<0.f || v>1.f) return {0,0,0,0};
  const float time = animation / float(frames);
  // Low contrast moving bands in open water. The spatial waves are periodic
  // across tile edges; a moving highlight reads as continuous flowing water.
  const float ripple=.5f+.5f*std::sin(tau*(2*u+3*v-time));
  const float texture=.5f+.5f*std::sin(tau*(5*u-4*v+time));
  float foam = 0.f;
  const float distances[] = {v,1-u,1-v,u};
  const float along[] = {u,v,u,v};
  for(int edge=0;edge<4;++edge) {
    if(!(mask & (1<<edge))) continue;
    const float a = along[edge];
    const float d = distances[edge];
    const float bend = .024f*std::sin(tau*(2*a+time))+.014f*std::sin(tau*(5*a-time));
    // Two crests approach the bank in succession. Dissolve in offshore and
    // on impact; the wider wash behind the crest retreats and fades.
    for(float phase : {time,std::fmod(time+.50f,1.f)}) {
      const float crest = .38f*(1.f-phase)+.025f+bend;
      const float envelope = smooth(phase/.18f)*smooth((1.f-phase)/.18f);
      const float wave = envelope*(.69f*bell(d-crest,.047f)
          +.26f*bell(d-crest-.065f,.102f));
      foam = std::max(foam,wave);
    }
    const float wash = .15f*bell(d,.11f)*(.65f+.35f*std::sin(tau*(time+a)));
    foam = std::max(foam,wash);
  }
  const float alpha = std::clamp(7.f+15.f*ripple*texture+184.f*foam,0.f,220.f);
  // Aqua glints blend into white, soft sea foam. No opaque white strokes.
  return {static_cast<std::uint8_t>(151.f+89.f*foam),
          static_cast<std::uint8_t>(198.f+49.f*foam),
          static_cast<std::uint8_t>(220.f+30.f*foam),
          static_cast<std::uint8_t>(alpha)};
}
}
