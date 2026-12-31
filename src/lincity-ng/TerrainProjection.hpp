// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "lincity/terrain.hpp"
#include <cmath>

namespace TerrainProjection {
inline MapPoint flat(float x,float y,float width,float height) {
  return {int(std::floor(y/height+x/width)),int(std::floor(y/height-x/width))};
}
// Test the inverse projection at each bounded elevation. Choose the last
// painted top when diamonds overlap. No whole-map scan is necessary.
template<class HeightAt>
MapPoint pick(float x,float y,float width,float height,HeightAt levelAt) {
  const float step=height*Terrain::pixelStep/64.f;
  MapPoint best=flat(x,y,width,height);
  int depth=-1;
  for(int level=0;level<=Terrain::maxLevel;++level) {
    const auto p=flat(x,y+level*step,width,height);
    if(levelAt(p)==level && p.x+p.y>=depth) { best=p; depth=p.x+p.y; }
  }
  // A visible side face has no corresponding top. Avoid accidental placement
  // on the unrelated flat-projection tile underneath that face.
  if(depth<0 && levelAt(best)>=0) return {-1,-1};
  return best;
}
}
