// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace CityOverview {
// At eight screen pixels per tile or less, sprites and tiny actors are
// unreadable. A single isometric raster preserves every tile's position.
constexpr float maxZoom = .063f;

struct Span { int first, last; };

// Clip an isometric scan row (x+i, y-i) to the playable map. This avoids
// scanning or drawing enormous numbers of off-map tiles when zoomed out.
inline Span row(int x, int y, int last, int mapSide) {
  return {std::max({0, 1-x, y-(mapSide-2)}),
          std::min({last, mapSide-2-x, y-1})};
}

using Pixel = std::array<std::uint8_t, 4>;
constexpr int width(int side) { return side*8; }
constexpr int height(int side) { return side*4; }

// Rasterize a diamond without blending or overdraw. Coordinates x/y range
// from 0 to side-1. The SDL RGBA32 surface can have a padded row pitch.
inline void tile(std::uint8_t* pixels, std::size_t pitch, int side,
                 int x, int y, Pixel color, int topOffset=0, int lift=0, int face=0) {
  const int cx = 4*(side+x-y);
  const int top = 2*(x+y)+topOffset-lift;
  // Draw the exposed front edge first, in the same back-to-front order as
  // the city view. Fill only the lower diamond rows, never the empty sky.
  if(face>0) {
    Pixel rock=color;
    for(int k=0;k<3;++k) rock[k]=static_cast<std::uint8_t>(rock[k]*3/5);
    for(int dy=0;dy<face;++dy) {
      auto* p=pixels+std::size_t(top+2+dy)*pitch+4*(cx-2);
      for(int dx=0;dx<4;++dx,p+=4) std::copy(rock.begin(),rock.end(),p);
    }
  }
  for(int dy=0; dy<4; ++dy) {
    const int half = (dy==0 || dy==3) ? 1 : 3;
    auto* p = pixels + std::size_t(top+dy)*pitch + 4*(cx-half);
    for(int dx=-half; dx<half; ++dx, p+=4)
      std::copy(color.begin(), color.end(), p);
  }
}

// Snow is strongest on land, weaker on vegetation and construction,
// and never covers open water. Lighting remains independent of the HUD.
inline Pixel tint(Pixel p, int snow, int snowWeight, int darkness, bool cloudy) {
  const int cover = std::clamp(snow,0,12000)*snowWeight/12000;
  const int dark = std::clamp(darkness,0,1000);
  const int white[] = {226,236,240};
  const int shade[] = {148,136,113};
  for(int i=0; i<3; ++i) {
    const int mixed = (p[i]*(100-cover)+white[i]*cover)/100;
    p[i] = static_cast<std::uint8_t>(mixed*(255-dark*shade[i]/1000-(cloudy?10:0))/255);
  }
  return p;
}
}
