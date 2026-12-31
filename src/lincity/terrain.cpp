// SPDX-License-Identifier: GPL-2.0-or-later
#include "terrain.hpp"
#include "world.hpp"
#include "lintypes.hpp"
#include "modules/residence.hpp"
#include "modules/church.hpp"
#include "lin-city.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <vector>

namespace Terrain {
void generate(World& world, unsigned seed) {
  Map& m = world.map;
  const int n = m.len();
  m.reliefEnabled = true;
  // Existing hydrology/ecology altitudes are retained; visual relief is a
  // separate bounded layer. All water and starter sites are at level zero.
  std::vector<int> dist(n*n, n*2);
  std::deque<MapPoint> queue;
  auto pin = [&](MapPoint p) {
    const int id=p.y*n+p.x;
    if(dist[id]) { dist[id]=0; queue.push_back(p); }
  };
  for(const auto& t:m) if(t.is_water() || m.is_border(t.point)) pin(t.point);
  if(!m.constructions.empty()) {
    int x0=n,y0=n,x1=0,y1=0;
    for(const auto* c:m.constructions) {
      x0=std::min(x0,c->point.x); y0=std::min(y0,c->point.y);
      x1=std::max(x1,c->point.x+c->constructionGroup->size-1);
      y1=std::max(y1,c->point.y+c->constructionGroup->size-1);
    }
    for(int y=std::max(1,y0-3);y<=std::min(n-2,y1+3);++y)
      for(int x=std::max(1,x0-3);x<=std::min(n-2,x1+3);++x) pin({x,y});
  }
  while(!queue.empty()) {
    auto p=queue.front(); queue.pop_front();
    for(auto q:{p.e(),p.w(),p.n(),p.s()}) {
      if(!m.is_inside(q)) continue;
      int& next=dist[q.y*n+q.x];
      if(next > dist[p.y*n+p.x]+1) { next=dist[p.y*n+p.x]+1; queue.push_back(q); }
    }
  }
  const double phase=(seed%6283u)/1000.;
  for(auto& t:m) {
    const double x=t.point.x/double(n-1), y=t.point.y/double(n-1);
    // Broad rounded hills and low plains, seeded independently of map size.
    const double wave=.52+.25*std::sin(9*x+4*y+phase)+.23*std::cos(11*y-5*x+phase*.7);
    const int h=std::clamp(int(std::round((wave-.26)*maxLevel*1.5)),0,maxLevel);
    t.relief=std::min(h,dist[t.point.y*n+t.point.x]/2);
  }
  // Limit slopes to one level per edge, including small worlds.
  // Monotone relaxation terminates in <= maxLevel sweeps.
  for(int i=0;i<maxLevel;++i)
    for(auto& t:m) for(auto q:{t.point.e(),t.point.w(),t.point.n(),t.point.s()})
      if(m.is_inside(q)) t.relief=std::min(t.relief,m(q)->relief+1);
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
  m.castle=site;
  for(int y=0;y<castleSize;++y) for(int x=0;x<castleSize;++x) {
    auto* t=m(site.e(x).s(y));
    t->setTerrain(GROUP_BARE); t->haunted=true;
  }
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
