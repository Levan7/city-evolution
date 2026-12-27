// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace RailVisual {
enum class Era { Steam, LateSteam, Diesel, Electric };
inline std::uint32_t hash(std::uint32_t n) {
  n ^= n >> 16; n *= 0x7feb352dU; n ^= n >> 15; n *= 0x846ca68bU; return n ^ (n >> 16);
}
// Choose once per route and technology era, never once per animation frame.
// A small proportion of later services keeps historical steam trains alive.
inline Era era(int tech,int maximum,std::uint32_t route) {
  const int percent=maximum>0 ? int(std::clamp(tech*100LL/maximum,0LL,100LL)) : 0;
  if(percent<20) return Era::Steam;
  if(percent<40) return Era::LateSteam;
  const auto heritage=hash(route)%100;
  if(heritage<5) return Era::LateSteam;
  if(percent<65 || heritage<35) return Era::Diesel;
  return Era::Electric;
}
inline bool smoke(Era e) { return e != Era::Electric; }
inline bool steam(Era e) { return e == Era::Steam || e == Era::LateSteam; }
inline int coaches(Era e, int segments) {
  return std::clamp(segments-1,0,e==Era::Steam?2:e==Era::LateSteam?3:4);
}
inline constexpr float spacing=.85f;
// Keep the entire consist on its actual path. The engine moves from the
// departure station to the arrival station, then reverses as a push-pull consist.
// At endpoints, vehicles do not pile up: the train's tail is at the station.
struct Position { int segment; float fraction; bool returning; };
inline Position position(int segments, int cars, int car, float elapsed) {
  if(segments<=0) return {0,0,false};
  const float length=std::min(float(segments),cars*spacing);
  const float run=std::max(0.f,segments-length);
  const float stop=1.8f, leg=run+stop;
  const float phase=std::fmod(std::max(0.f,elapsed),2*leg);
  const bool back=phase>=leg;
  const float local=back?phase-leg:phase;
  const float travel=std::clamp(local-stop,0.f,run);
  const float head=back ? segments-travel : length+travel;
  const float p=std::clamp(head-car*spacing,0.f,float(segments));
  const int segment=std::clamp(int(p),0,segments-1);
  return {segment,p-segment,back};
}
}
