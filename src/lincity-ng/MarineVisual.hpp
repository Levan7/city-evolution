// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>

namespace MarineVisual {
struct Pose {
  int segment;
  float blend;
  bool outbound, moving, offshore;
};
// Travel out, wait at the fishing ground/sea edge, sail back, then dock.
inline Pose pose(int clock, int segments, int tileTime, int dockTime, int farTime) {
  if(segments<1 || tileTime<1) return {0,0,true,false,false};
  const int duration=segments*tileTime;
  const int cycle=2*duration+dockTime+farTime;
  const int time=(clock%cycle+cycle)%cycle;
  const bool outbound=time<duration+farTime;
  const int elapsed=outbound ? time : time-duration-farTime;
  const float index=std::min(float(segments),float(elapsed)/tileTime);
  const int segment=std::min(segments-1,int(index));
  return {segment,index-segment,outbound,elapsed<duration,outbound && elapsed>=duration};
}
}
