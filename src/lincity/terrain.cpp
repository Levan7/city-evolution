// SPDX-License-Identifier: GPL-2.0-or-later
#include "terrain.hpp"
#include "world.hpp"
#include "lintypes.hpp"
#include "modules/residence.hpp"
#include "modules/church.hpp"
#include "modules/civic_buildings.hpp"
#include "lin-city.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <queue>
#include <functional>
#include <vector>

namespace Terrain {
namespace {
template<class Update>
void distanceSweep(int n, std::vector<int>& values, Update update) {
  for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
    const int i=y*n+x;
    if(x) update(values[i],values[i-1]);
    if(y) update(values[i],values[i-n]);
  }
  for(int y=n-1;y>=0;--y) for(int x=n-1;x>=0;--x) {
    const int i=y*n+x;
    if(x+1<n) update(values[i],values[i+1]);
    if(y+1<n) update(values[i],values[i+n]);
  }
}
// Weighted distance propagation: land grades remain at one level per edge,
// while a river can descend two levels on a connected waterfall lip.
void gradeBounds(const Map& m,std::vector<int>& height,bool minimum) {
  const int n=m.len();
  using Entry=std::pair<int,int>;
  std::priority_queue<Entry,std::vector<Entry>,std::greater<Entry>> pending;
  const int sign=minimum?-1:1;
  for(int i=0;i<n*n;++i) pending.emplace(height[i]*sign,i);
  while(!pending.empty()) {
    const auto [value,i]=pending.top();pending.pop();
    if(value!=height[i]*sign) continue;
    const MapPoint p(i%n,i/n);
    for(auto q:{p.e(),p.w(),p.n(),p.s()}) if(m.is_inside(q)) {
      const int j=q.y*n+q.x;
      const int cost=m(p)->is_water() && m(q)->is_water()?maxWaterDrop:1;
      if(value+cost<height[j]*sign) {
        height[j]=(value+cost)*sign;pending.emplace(value+cost,j);
      }
    }
  }
}
unsigned mix(unsigned v) {
  v^=v>>16; v*=0x7feb352du; v^=v>>15; v*=0x846ca68bu; return v^(v>>16);
}
}
void generate(World& world, unsigned seed) {
  Map& m=world.map;
  const int n=m.len();
  m.reliefEnabled=true;
  const auto id=[n](MapPoint p){return p.y*n+p.x;};
  std::vector<int> zero(n*n,maxLevel), riverDistance(n*n,-1);
  std::deque<MapPoint> pending;
  // Keep ocean exits and broad starting settlements at the original datum.
  for(const auto& t:m) if(m.is_border(t.point)) zero[id(t.point)]=0;
  if(!m.constructions.empty()) {
    int x0=n,y0=n,x1=0,y1=0;
    for(const auto* c:m.constructions) {
      x0=std::min(x0,c->point.x); y0=std::min(y0,c->point.y);
      x1=std::max(x1,c->point.x+c->constructionGroup->size-1);
      y1=std::max(y1,c->point.y+c->constructionGroup->size-1);
    }
    for(int y=std::max(1,y0-6);y<=std::min(n-2,y1+6);++y)
      for(int x=std::max(1,x0-6);x<=std::min(n-2,x1+6);++x) zero[id({x,y})]=0;
  }
  distanceSweep(n,zero,[](int& v,int near){v=std::min(v,near+1);});
  for(const auto& t:m) if(t.is_water() && zero[id(t.point)]<=2) {
    riverDistance[id(t.point)]=0; pending.push_back(t.point);
  }
  // Follow the existing river network inland. The coast stays level;
  // stepped headwaters are real elevated water tiles, not decorative streams.
  while(!pending.empty()) {
    const auto p=pending.front(); pending.pop_front();
    for(auto q:{p.e(),p.w(),p.n(),p.s()}) if(m.is_inside(q) && m(q)->is_water() &&
      riverDistance[id(q)]<0) {
      riverDistance[id(q)]=riverDistance[id(p)]+1; pending.push_back(q);
    }
  }
  std::vector<int> ceiling=zero;
  for(const auto& t:m) if(t.is_water()) {
    const int i=id(t.point);
    ceiling[i]=std::min(zero[i],std::clamp(2*(riverDistance[i]/24),0,12));
  }
  // Respect both banks and every fixed footprint, even where streams nearly
  // touch. Two-level waterfall lips are the only exception to land grading.
  gradeBounds(m,ceiling,false);
  std::vector<int> floor(n*n,0);
  for(const auto& t:m) if(t.is_water()) floor[id(t.point)]=ceiling[id(t.point)];
  // Give streams solid banks at least as high as their water surface.
  // This removes the floating blue ledges produced by the old grading.
  for(const auto& t:m) if(t.is_water())
    for(auto q:{t.point.e(),t.point.w(),t.point.n(),t.point.s()})
      if(m.is_inside(q) && !m(q)->is_water())
        floor[id(q)]=std::max(floor[id(q)],std::min(ceiling[id(q)],ceiling[id(t.point)]));
  gradeBounds(m,floor,true);
  // Build rocky ravines around genuine drops. Higher banks frame the lip,
  // while the lower stream keeps a recessed plunge pool. Both sides blend
  // into the surrounding hills rather than exposing suspended water walls.
  std::vector<int> cascadeHill(n*n,0), rock(n*n,0);
  for(const auto& t:m) if(t.is_water()) {
    const auto upper=t.point;
    const int high=ceiling[id(upper)];
    for(auto lower:{upper.e(),upper.w(),upper.n(),upper.s()}) {
      if(!m.is_visible(lower)||!m(lower)->is_water()||high-ceiling[id(lower)]<2) continue;
      const int dx=lower.x-upper.x,dy=lower.y-upper.y;
      for(int y=-7;y<=7;++y) for(int x=-7;x<=7;++x) {
        const auto q=upper.e(x).s(y);
        const int d=std::abs(x)+std::abs(y);
        if(!m.is_visible(q)||!m(q)->is_bare()||d>8) continue;
        const int along=x*dx+y*dy;
        const int bank=high + std::min(5,d/2) - std::max(0,along)*2;
        const int desired=std::max(0,bank-std::max(0,d-5)*2);
        cascadeHill[id(q)]=std::max(cascadeHill[id(q)],desired);
        if(d<=3 && along<=1) rock[id(q)]=1;
      }
    }
  }
  struct Peak {MapPoint p;int height;float radius;};
  std::vector<Peak> peaks;
  const int count=n>=150?5:n>=90?4:2;
  for(int k=0;k<count;++k) {
    int best=-1; MapPoint site(-1,-1);
    for(int y=4;y<n-4;++y) for(int x=4;x<n-4;++x) {
      const MapPoint p(x,y);
      if(!m(p)->is_bare() || ceiling[id(p)]<5) continue;
      bool separated=true;
      for(const auto& peak:peaks)
        if(std::hypot(float(p.x-peak.p.x),float(p.y-peak.p.y))<n*.24f) separated=false;
      if(!separated) continue;
      const int score=ceiling[id(p)]*160+int(mix(seed^unsigned(id(p)))%150u);
      if(score>best) {best=score;site=p;}
    }
    if(!m.is_visible(site)) break;
    // Leave room for a small, level summit suitable for a landmark.
    const int height=std::max(2,std::min(maxLevel,ceiling[id(site)]-4));
    peaks.push_back({site,height,std::max(n*.19f,height*1.8f+4.f)});
  }
  const float phase=float(seed%6283u)/1000.f;
  for(auto& t:m) {
    const int i=id(t.point);
    if(t.is_water()) {t.relief=ceiling[i];continue;}
    const float x=t.point.x/float(n-1),y=t.point.y/float(n-1);
    // Broad low foothills with large buildable plains. Concentrated rounded
    // peaks climb from them rather than lifting the whole map uniformly.
    const float rolling=std::max(0.f,2.5f*std::sin(12*x+5*y+phase)+
      2.5f*std::cos(13*y-4*x+phase*.7f)-1.f);
    float height=rolling;
    for(const auto& peak:peaks) {
      const float d=std::hypot(float(t.point.x-peak.p.x),float(t.point.y-peak.p.y));
      const float f=std::clamp((d-4.5f)/peak.radius,0.f,1.f);
      const float profile=1.f-f*f*(3.f-2.f*f);
      height=std::max(height,peak.height*profile);
    }
    t.relief=std::clamp(std::max(int(std::round(height)),cascadeHill[i]),floor[i],ceiling[i]);
  }
  // Enforce the construction grade on every edge without moving water or
  // the starter plateau. Floor is already a compatible minimum.
  std::vector<int> grades(n*n);
  for(const auto& t:m) grades[id(t.point)]=t.relief;
  gradeBounds(m,grades,false);
  for(auto& t:m) {
    t.relief=grades[id(t.point)];
    // Forests thin toward the exposed rocky summits. Preserve ground ecology
    // and underlying resources; do not change water or any construction.
    if(t.is_bare() && (t.getGroup()==GROUP_TREE || t.getGroup()==GROUP_TREE2 ||
       t.getGroup()==GROUP_TREE3) && (rock[id(t.point)] || (t.relief>=10 &&
       (t.relief>=17 || mix(seed^unsigned(id(t.point)))%100u<unsigned((t.relief-9)*13)))))
      t.setTerrain(GROUP_BARE);
  }
}
bool smoothGround(const Map& m,MapPoint p) {
  if(!m.is_visible(p)) return false;
  const auto* t=m(p);
  return t->is_bare() && (t->getGroup()==GROUP_BARE || t->getGroup()==GROUP_DESERT);
}
std::array<float,4> surfaceLevels(const Map& m,MapPoint p) {
  if(!m.is_visible(p)) return {0,0,0,0};
  const float h=float(m(p)->relief);
  std::array<float,4> levels={h,h,h,h};
  if(!smoothGround(m,p)) return levels;
  // At each shared grid vertex average the four incident open ground tiles.
  // At trees, buildings, roads and water keep the adjacent tile platform
  // intact and render the exposed transition as an earth/rock face.
  const MapPoint corners[]={p,p.e(),p.e().s(),p.s()};
  for(int i=0;i<4;++i) {
    const auto c=corners[i];
    const MapPoint adjacent[]={c,c.w(),c.nw(),c.n()};
    float sum=0; bool open=true;
    for(auto q:adjacent) {
      if(!smoothGround(m,q)) {open=false;break;}
      sum+=m(q)->relief;
    }
    if(open) levels[i]=sum*.25f;
  }
  return levels;
}
int slopeShade(const Map& m,MapPoint p) {
  if(!m.is_visible(p)) return 0;
  const int h=m(p)->relief;
  const auto height=[&](MapPoint q){return m.is_visible(q)?m(q)->relief:h;};
  // Sun from upper left; contrasting slopes remain visible even under snow.
  return std::clamp((height(p.e())-height(p.w()))*20-
                    (height(p.s())-height(p.n()))*12,-58,46);
}
bool waterfall(const Map& m,MapPoint upper,MapPoint lower) {
  return std::abs(upper.x-lower.x)+std::abs(upper.y-lower.y)==1 &&
    m.is_visible(upper) && m.is_visible(lower) && m(upper)->is_water() &&
    m(lower)->is_water() && m(upper)->relief>m(lower)->relief;
}
bool cascadeBank(const Map& m,MapPoint p) {
  if(!smoothGround(m,p)||m(p)->relief<2) return false;
  for(int y=-2;y<=2;++y) for(int x=-2;x<=2;++x) {
    if(std::abs(x)+std::abs(y)>3) continue;
    const auto up=p.e(x).s(y);
    if(!m.is_visible(up)||!m(up)->is_water()) continue;
    for(auto down:{up.e(),up.w(),up.n(),up.s()})
      if(waterfall(m,up,down)&&m(up)->relief-m(down)->relief>=2 &&
          (p.x-up.x)*(down.x-up.x)+(p.y-up.y)*(down.y-up.y)<=1)
        return true;
  }
  return false;
}
bool levelFootprint(const Map& map, MapPoint p, int size) {
  if(!map.is_visible(p)||!map.is_visible(p.e(size-1).s(size-1))) return false;
  if(!map.reliefEnabled || size<=1) return true;
  const int level=map(p)->relief;
  for(int y=0;y<size;++y) for(int x=0;x<size;++x)
    if(map(p.e(x).s(y))->relief!=level) return false;
  return true;
}
std::string edit(World& w, MapPoint p, Edit action) {
  auto& m=w.map;
  if(!m.reliefEnabled) return "Terraforming is available in Natural relief worlds.";
  if(!m.is_visible(p)) return "Select land inside the map.";
  const int radius=action==Edit::Flatten?1:0;
  const int target=m(p)->relief+(action==Edit::Raise?1:action==Edit::Lower?-1:0);
  if(target<0||target>maxLevel) return "Terrain height limit reached.";
  auto inside=[&](MapPoint q){return std::abs(q.x-p.x)<=radius&&std::abs(q.y-p.y)<=radius;};
  int cost=0;
  for(int y=-radius;y<=radius;++y) for(int x=-radius;x<=radius;++x) {
    auto q=p.e(x).s(y);
    if(!m.is_visible(q)) return "Keep the terraforming area inside the map.";
    auto* t=m(q);
    const int id=q.y*m.len()+q.x;
    if(!t->is_bare() || w.overheadPowerLines.count(id) ||
       w.transit.tunnels.count(id) || w.transit.viaducts.count(id))
      return "Clear land only; water, buildings, networks and the castle are protected.";
    for(auto next:{q.e(),q.w(),q.n(),q.s()}) {
      if(!m.is_inside(next)||inside(next)) continue;
      // Allow an edit to repair a pre-existing cliff, never make it steeper.
      if(std::abs(target-m(next)->relief)>std::max(1,std::abs(t->relief-m(next)->relief)))
        return "Slope too steep. Grade adjacent land first.";
    }
    cost+=std::abs(t->relief-target)*editCost;
  }
  if(!cost) return "Terrain is already level.";
  if(w.total_money<cost) return "Not enough cash for terraforming.";
  w.expense(cost,w.stats.expenses.construction,false);
  for(int y=-radius;y<=radius;++y) for(int x=-radius;x<=radius;++x)
    m(p.e(x).s(y))->relief=target;
  w.setUpdated(World::Updatable::MAP);
  return "Terrain changed. Cost $"+std::to_string(cost)+".";
}
bool addCastle(World& w, unsigned seed) {
  auto& m=w.map;
  if(m.is_visible(m.castle)) return false;
  int best=-1;
  MapPoint site(-1,-1);
  const MapPoint centre=m.recentPoint;
  for(int y=3;y<m.len()-castleSize-3;++y) for(int x=3;x<m.len()-castleSize-3;++x) {
    MapPoint p(x,y);
    bool clear=levelFootprint(m,p,castleSize);
    for(int dy=-2;dy<castleSize+2&&clear;++dy) for(int dx=-2;dx<castleSize+2;++dx)
      if(!m(p.e(dx).s(dy))->is_bare()) { clear=false; break; }
    if(!clear) continue;
    const unsigned tie=(unsigned(x)*73856093u ^ unsigned(y)*19349663u ^ seed)%31u;
    const int score=m(p)->relief*1000+std::abs(x-centre.x)+std::abs(y-centre.y)+int(tie);
    if(score>best) { best=score; site=p; }
  }
  if(!m.is_visible(site)) return false;
  // A generated private estate uses the same real construction and tourist
  // simulation as a player-built castle, but does not charge city funds.
  const auto recent=m.recentPoint;
  draculaCastleGroup.placeItem(w,site);
  m.recentPoint=recent;
  w.evolution.headline("An isolated Gothic castle overlooks the region. Night-time legends are already circulating.");
  return true;
}
void updateCastle(World& w) {
  auto& m=w.map;
  if(!m.is_visible(m.castle)||w.total_time%NUMOF_DAYS_IN_MONTH) return;
  m.castleVisit={-1,-1};
  const unsigned month=unsigned(w.total_time/NUMOF_DAYS_IN_MONTH);
  // A rare incident, deterministic across reloads. Churches offer protection.
  if(month<2 || (month+(w.evolution.regionalEventSeed%4))%4) return;
  int best=std::numeric_limits<int>::max();
  for(const auto* c:m.constructions) {
    auto* home=dynamic_cast<const Residence*>(c);
    if(!home || home->isDead() || home->local_population<=0 || churchServes(w,home->point)) continue;
    const int d=std::abs(home->point.x-m.castle.x)+std::abs(home->point.y-m.castle.y);
    if(d<best || (d==best && (home->point.y<m.castleVisit.y ||
      (home->point.y==m.castleVisit.y&&home->point.x<m.castleVisit.x)))) {
      best=d; m.castleVisit=home->point;
    }
  }
  if(m.is_visible(m.castleVisit))
    w.evolution.headline("Midnight mystery at ("+std::to_string(m.castleVisit.x)+", "+
      std::to_string(m.castleVisit.y)+"): residents report a cloaked visitor knocking at their door. A bat was seen flying toward the castle.");
}
}
