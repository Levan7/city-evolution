// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// Original procedural whitewater. Texture-space x runs along the river lip,
// y runs downstream/down the sheet. The same cyclic phase advects the water,
// froth and bubbles, so all three surfaces appear connected.
namespace WaterfallVisual {
constexpr int width=96,height=96,frames=16,period=1200;
constexpr float tau=6.28318530718f;
enum Surface { Sheet, Crest, Pool, RockFace, SurfaceCount };
using Pixel=std::array<std::uint8_t,4>;
inline int frame(int ms) {return ((ms%period+period)%period)*frames/period;}
inline float smooth(float v) {v=std::clamp(v,0.f,1.f);return v*v*(3.f-2.f*v);}
inline float wave(float t) {return .5f+.5f*std::sin(tau*t);}
inline float bell(float x,float r) {return std::exp(-x*x/(r*r));}
inline float noise(float x,float y,int wrap) {
  const int ix=int(std::floor(x)),iy=int(std::floor(y));
  const float a=smooth(x-ix),b=smooth(y-iy);
  const auto sample=[wrap](int u,int v) {
    v=(v%wrap+wrap)%wrap;
    std::uint32_t h=std::uint32_t(u)*0x9e3779b9u ^ std::uint32_t(v)*0x85ebca6bu;
    h^=h>>16;h*=0x7feb352du;h^=h>>15;h*=0x846ca68bu;h^=h>>16;
    return float(h&65535u)/65535.f;
  };
  const float top=sample(ix,iy)*(1-a)+sample(ix+1,iy)*a;
  const float bottom=sample(ix,iy+1)*(1-a)+sample(ix+1,iy+1)*a;
  return top*(1-b)+bottom*b;
}
inline Pixel pixel(Surface kind,int f,int x,int y) {
  const float u=(x+.5f)/width,v=(y+.5f)/height,t=f/float(frames);
  const auto channel=[&](float n){return static_cast<std::uint8_t>(std::clamp(n,0.f,255.f));};
  const float distortion=(noise(5*u,4*v-4*t,4)-.5f)*.075f;
  const float vertical=noise(18*(u+distortion),3*v-4*t,4)*.54f+
    noise(43*(u+distortion),7*v-8*t,8)*.32f+noise(82*u,13*v-16*t,16)*.14f;
  const float turbulence=noise(12*u,10*v-12*t,12)*.48f+
    noise(29*u,25*v-24*t,24)*.35f+noise(60*u,50*v-48*t,48)*.17f;
  const float edge=std::min(u,1.f-u);
  if(kind==RockFace) {
    // Broken, weathered strata behind the water. The texture is static and
    // shaded using actual slope orientation; no uniform rectangular wall.
    const float fractures=noise(13*u,4*v,8);
    const float strata=wave(7*v+1.4f*noise(5*u,3*v,4));
    const float grain=noise(90*u,80*v,96);
    const float tone=std::clamp(.24f+.32f*strata+.23f*fractures+.17f*grain,0.f,1.f);
    return {channel(61+93*tone),channel(62+88*tone),channel(57+82*tone),255};
  }
  if(kind==Sheet) {
    const float breakup=.026f+.035f*wave(4*v-2*t)+.025f*wave(9*v-3*t);
    const float silhouette=smooth((edge-breakup)/.075f);
    const float white=smooth(.14f+.72f*vertical+.37f*turbulence+.28f*v);
    const float crest=bell(v,.10f)*.25f,base=bell(1-v,.16f)*.40f;
    const float foam=std::clamp(white+crest+base,0.f,1.f);
    return {channel(61+188*foam),channel(129+124*foam),channel(157+98*foam),
      channel(255*silhouette*(.81f+.19f*vertical))};
  }
  // Crest approaches the lip; the pool extends away from it with irregular,
  // expanding arcs, bright bubbles and soft dissipation into river colour.
  const float spread=smooth(edge/(.11f+.10f*v));
  const float shape=kind==Crest?bell(v,.24f):bell(v,.50f);
  const float ripples=kind==Crest?wave(7*v+2*t+2*u):
    wave(8*v-3*t+1.5f*wave(4*u+v));
  const float bubble=smooth((turbulence-.35f)*2.1f);
  const float foam=std::clamp(.23f+vertical*.27f+bubble*.42f+ripples*.36f,0.f,1.f);
  const float cutoff=smooth((1-v)*5.f);
  return {channel(151+100*foam),channel(196+58*foam),channel(210+45*foam),
    channel(255*spread*shape*cutoff*(.25f+.70f*foam))};
}
}
