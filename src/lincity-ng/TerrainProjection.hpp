// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "lincity/terrain.hpp"
#include <cmath>
#include <algorithm>
#include <vector>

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
struct Point {float x,y;};
inline std::array<Point,5> surface(MapPoint p,float width,float height,float level,
                                   const std::array<float,4>& corners) {
  const float cx=(p.x-p.y)*width*.5f;
  const float cy=(p.x+p.y+1)*height*.5f;
  const float step=height*Terrain::pixelStep/64.f;
  return {{{cx,cy-height*.5f-corners[0]*step},
           {cx+width*.5f,cy-corners[1]*step},
           {cx,cy+height*.5f-corners[2]*step},
           {cx-width*.5f,cy-corners[3]*step},
           {cx,cy-level*step}}};
}
inline bool triangle(Point p,Point a,Point b,Point c) {
  const auto cross=[](Point u,Point v,Point z) {
    return (v.x-u.x)*(z.y-u.y)-(v.y-u.y)*(z.x-u.x);
  };
  if(std::abs(cross(a,b,c))<.01f) return false;
  const float u=cross(a,b,p),v=cross(b,c,p),w=cross(c,a,p);
  return (u>=-.01f && v>=-.01f && w>=-.01f) || (u<=.01f && v<=.01f && w<=.01f);
}
template<class HeightAt,class CornersAt>
MapPoint pickSurface(float x,float y,float width,float height,HeightAt levelAt,CornersAt cornersAt,bool selectFaces=false) {
  const float step=height*Terrain::pixelStep/64.f;
  MapPoint best=flat(x,y,width,height);
  int depth=-1, lastX=-1;
  MapPoint previous(-999,-999);
  for(int level=0;level<=Terrain::maxLevel;++level) {
    const auto candidate=flat(x,y+level*step,width,height);
    if(candidate==previous) continue;
    previous=candidate;
    for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx) {
      const auto p=candidate.e(dx).s(dy);
      const int h=levelAt(p), order=p.x+p.y;
      if(h<0 || order<depth || (order==depth && p.x<lastX)) continue;
      const auto vertices=surface(p,width,height,float(h),cornersAt(p));
      bool top=false;
      for(int k=0;k<4;++k)
        top|=triangle({x,y},vertices[k],vertices[(k+1)%4],vertices[4]);
      bool face=false;
      // Faces are drawn before their own top, but after more distant tiles.
      // Prevent selecting a hidden building site through a higher cliff.
      if(!top) for(auto q:{p.e(),p.s()}) {
        const bool east=q.x>p.x;
        const int neighbor=levelAt(q);
        const auto front=surface(q,width,height,float(std::max(0,neighbor)),
          neighbor<0?std::array<float,4>{0,0,0,0}:cornersAt(q));
        const auto a=vertices[east?1:3], b=vertices[2];
        const Point c{b.x,std::max(b.y,front[east?3:1].y)}, d{a.x,std::max(a.y,front[0].y)};
        if(c.y-b.y>.01f && triangle({x,y},a,b,c)) face=true;
        if(d.y-a.y>.01f && triangle({x,y},a,c,d)) face=true;
      }
      if(top || face) {best=(top||selectFaces)?p:MapPoint(-1,-1);depth=order;lastX=p.x;}
    }
  }
  if(depth<0 && levelAt(best)>=0) return {-1,-1};
  return best;
}
// One route for both preview and construction, including both endpoints.
// No path is generated for an invalid anchor or endpoint.
template<class Valid>
std::vector<MapPoint> route(MapPoint start,MapPoint end,bool yFirst,Valid valid) {
  std::vector<MapPoint> path;
  if(!valid(start)||!valid(end)) return path;
  auto p=start;
  auto advance=[&](int MapPoint::*axis) {
    while(p.*axis!=end.*axis) {
      if(!valid(p)) {path.clear();return false;}
      path.push_back(p);
      p.*axis+=p.*axis<end.*axis?1:-1;
    }
    return true;
  };
  if(!advance(yFirst?&MapPoint::y:&MapPoint::x) ||
     !advance(yFirst?&MapPoint::x:&MapPoint::y)) return {};
  path.push_back(end);
  return path;
}
}
