// SPDX-License-Identifier: GPL-2.0-or-later
#include "terrain.hpp"
#include "world.hpp"
#include "lintypes.hpp"
#include "resources.hpp"
#include "modules/residence.hpp"
#include "modules/church.hpp"
#include "modules/civic_buildings.hpp"
#include "lin-city.hpp"
#include <algorithm>
#include <cmath>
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
// A small side valley, not a dam across an existing shipping route. Its
// two contiguous lips form one front-facing waterfall into a plunge pool.
// The raised source is deliberately a lake, not a navigable river.
struct Canyon {
  MapPoint mouth{-1,-1};
  bool east=false;
  MapPoint at(int upstream,int across) const {
    return east?mouth.w(upstream).s(across):mouth.n(upstream).e(across);
  }
};
constexpr int canyonHeight=2;
constexpr int canyonLength=9;
constexpr int canyonWater[10][2]={
  {1,0}, // mouth is existing water; row zero is unused
  {0,0},{0,1},{-1,1},{0,1}, // approach and plunge pool
  {0,1},{-1,1},{-1,2},{0,1},{1,1} // elevated source and wider basin
};
Canyon chooseCanyon(const Map& m,const std::vector<int>& zero,unsigned seed) {
  const int n=m.len();
  Canyon best;
  if(n<90) return best; // small maps prioritize construction land
  const auto id=[n](MapPoint p){return p.y*n+p.x;};
  std::vector<int> clearance(n*n,maxLevel);
  for(const auto& t:m) if(t.is_water()) clearance[id(t.point)]=0;
  distanceSweep(n,clearance,[](int& v,int near){v=std::min(v,near+1);});
  int bestScore=-1;
  for(const auto& t:m) {
    const auto p=t.point;
    // Inland river only: do not use the ocean, map border or an occupied
    // bridge. Keep the entire site well away from the starter settlement.
    if(!t.is_water()||!t.is_river()||t.reportingConstruction||
      zero[id(p)]<6||p.y>=n-std::max(10,n/6)) continue;
    for(bool east:{true,false}) {
      const Canyon candidate{p,east};
      bool room=true;
      for(int u=1;u<=canyonLength+1&&room;++u)
        for(int v=-2;v<=3;++v) {
          const auto q=candidate.at(u,v);
          if(!m.is_visible(q)||!m(q)->is_bare()||zero[id(q)]<3) {
            room=false;break;
          }
        }
      if(!room) continue;
      const auto basin=candidate.at(8,1);
      // Choose a spacious mountain-side location with room for rocky
      // ridges rather than a narrow strip between two main channels.
      const int score=clearance[id(basin)]*120+zero[id(basin)]*24+
        int(mix(seed^unsigned(id(p))*2u^unsigned(east))%200u);
      if(score>bestScore) {bestScore=score;best=candidate;}
    }
  }
  return best;
}

}
void generate(World& world, unsigned seed, Relief relief) {
  Map& m=world.map;
  const int n=m.len();
  m.reliefEnabled=true;
  const auto id=[n](MapPoint p){return p.y*n+p.x;};
  std::vector<int> zero(n*n,maxLevel);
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
  // Every existing river, lake and coast remains at the same datum.
  // Create at most one scenic tributary on otherwise unused inland land,
  // so no existing water route can acquire a waterfall or be severed.
  const Canyon canyon=chooseCanyon(m,zero,seed);
  const bool hasCanyon=m.is_visible(canyon.mouth);
  std::vector<int> ceiling=zero;
  for(const auto& t:m) if(t.is_water()) ceiling[id(t.point)]=0;
  if(hasCanyon) {
    for(int u=1;u<=canyonLength;++u)
      for(int v=canyonWater[u][0];v<=canyonWater[u][1];++v) {
        const auto q=canyon.at(u,v);
        auto& t=*m(q);
        t.setTerrain(GROUP_WATER);
        t.flags &= ~(FLAG_IS_RIVER | FLAG_IS_LAKE);
        // Boats can approach the foot from the existing river; the
        // elevated source lake isn't a shipping/fishing route.
        t.flags |= u<5?FLAG_IS_RIVER:FLAG_IS_LAKE;
        t.ground.water_alt=t.ground.altitude;
        ceiling[id(q)]=u<5?0:canyonHeight;
      }
  }
  // Respect both banks and fixed footprints. The two contiguous
  // waterfall lips are the only generated changes in water elevation.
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
  if(hasCanyon) {
    // Raise two irregular shoulders alongside the recessed channel.
    // Leave a broad approach at the mouth and round off the source basin.
    for(int u=-1;u<=canyonLength+7;++u)
      for(int v=-8;v<=9;++v) {
        const auto q=canyon.at(u,v);
        if(!m.is_visible(q)||!m(q)->is_bare()) continue;
        const int side=std::min(std::abs(v+1),std::abs(v-2));
        const int shoulder=std::max(0,8-2*std::abs(side-3)-
          std::max(0,3-u)*2-std::max(0,u-canyonLength-1)*2);
        cascadeHill[id(q)]=std::max(cascadeHill[id(q)],std::min(shoulder,relief==Relief::Rolling?5:8));
        if(u>=3&&u<=canyonLength+1&&side<=4&&shoulder>=4) rock[id(q)]=1;
      }
  }
  struct Peak {MapPoint p;int height;float radius;};
  std::vector<Peak> peaks;
  const int count=relief==Relief::Rolling? (n>=90?3:2):relief==Relief::Mountainous? (n>=150?4:3):(n>=150?5:n>=90?4:2);
  const int peakLimit=relief==Relief::Rolling?8:relief==Relief::Mountainous?17:maxLevel;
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
    const int height=std::max(2,std::min(peakLimit,ceiling[id(site)]-4));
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
       t.getGroup()==GROUP_TREE3) && ((rock[id(t.point)] && mix(seed^unsigned(id(t.point)))%100u<25u) || (t.relief>=15 &&
       (t.relief>=24 || mix(seed^unsigned(id(t.point)))%100u<unsigned((t.relief-14)*10)))))
      t.setTerrain(GROUP_BARE);
  }
}
bool smoothGround(const Map& m,MapPoint p) {
  if(!m.is_visible(p)) return false;
  const auto* t=m(p);
  return t->is_bare() && (t->getGroup()==GROUP_BARE || t->getGroup()==GROUP_DESERT);
}
namespace {
int approachRadius(const Map& m,MapPoint p) {
  if(!m.is_visible(p)||!m(p)->is_transport()||m(p)->is_water()) return 0;
  const auto* c=m(p)->reportingConstruction;
  const int frame=c->frameIt->frame;
  // The normal land-transport frames are 0..10. Bridge entrances,
  // elevated decks and rail crossings have their own non-planar artwork.
  if(frame>=11 && frame<=16) return 1;
  if(frame>=17 && frame<=20 && c->constructionGroup->group!=GROUP_TRACK) return 2;
  return 0;
}
}
bool rampSurface(const Map& m,MapPoint p) {
  return m.is_visible(p)&&m(p)->is_transport()&&!m(p)->is_water()&&
    m(p)->reportingConstruction->frameIt->frame>=0 &&
    m(p)->reportingConstruction->frameIt->frame<11;
}
void gradeBridgeApproaches(Map& m,int x0,int y0,int x1,int y1) {
  if(!m.reliefEnabled) return;
  std::queue<MapPoint> graded;
  for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
    const MapPoint p(x,y);
    const int radius=approachRadius(m,p);
    if(!radius) {
      // A newly extended route may meet an already graded approach.
      // Seed its neighbouring road tiles too, to maintain the grade.
      if(rampSurface(m,p)) graded.push(p);
      continue;
    }
    const auto group=m(p)->getTransportGroup();
    // Same directions as the authored entrance frames. Never alter water,
    // buildings or adjacent scenery; only the constructed road platform.
    bool found=false;
    for(int d=1;d<=radius&&!found;++d) {
      for(auto q:{p.e(d),p.w(d),p.n(d),p.s(d)}) {
        if(!m.is_visible(q)||!m(q)->is_water()||!m(q)->is_transport()||
           m(q)->getTransportGroup()!=group) continue;
        if(d==2) {
          const MapPoint middle((p.x+q.x)/2,(p.y+q.y)/2);
          if(!m(middle)->is_transport()||m(middle)->getTransportGroup()!=group) continue;
        }
        m(p)->relief=m(q)->relief;
        graded.push(p);found=true;break;
      }
    }
  }
  // Bridge entrances are fixed platforms. Cut back connected roads only
  // as far as needed for a continuous grade, instead of leaving a ladder
  // of vertical steps against an entrance or a newly laid road. Heights only decrease,
  // so even a loop of interconnected roads terminates.
  while(!graded.empty()) {
    const auto p=graded.front();graded.pop();
    for(auto q:{p.e(),p.w(),p.n(),p.s()}) {
      if(!rampSurface(m,q) || m(q)->relief<=m(p)->relief+1) continue;
      m(q)->relief=m(p)->relief+1;
      graded.push(q);
    }
  }
}
bool slopedRamp(const Map& m,MapPoint p) {
  if(!rampSurface(m,p)) return false;
  const auto levels=surfaceLevels(m,p);
  return std::any_of(levels.begin(),levels.end(),[&](float level){return level!=m(p)->relief;});
}
std::array<float,4> surfaceLevels(const Map& m,MapPoint p) {
  if(!m.is_visible(p)) return {0,0,0,0};
  const float h=float(m(p)->relief);
  std::array<float,4> levels={h,h,h,h};
  if(rampSurface(m,p)) {
    const MapPoint corners[]={p,p.e(),p.e().s(),p.s()};
    for(int i=0;i<4;++i) {
      auto c=corners[i];float sum=0,fixedSum=0;int count=0,fixedCount=0;
      for(auto q:{c,c.w(),c.nw(),c.n()}) if(m.is_visible(q)&&m(q)->is_transport()) {
        sum+=m(q)->relief;++count;
        if(!rampSurface(m,q)) {fixedSum+=m(q)->relief;++fixedCount;}
      }
      levels[i]=fixedCount?fixedSum/fixedCount:count?sum/count:h;
    }
    return levels;
  }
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
// Ordinary building footprints can be cut and filled as part of construction.
// Preserve the level site invariant for sprites, save files and simulation;
// never grade occupied tiles, existing waterways, or an extreme cliff.
bool buildableFootprint(const Map& m,MapPoint p,int size) {
  if(levelFootprint(m,p,size)) return true;
  if(!m.is_visible(p)||!m.is_visible(p.e(size-1).s(size-1))) return false;
  int lo=maxLevel,hi=0;
  for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
    const auto* tile=m(p.e(x).s(y));
    if(!tile->is_bare()) return false;
    lo=std::min(lo,tile->relief);hi=std::max(hi,tile->relief);
  }
  return hi-lo<=std::max(4,2*(size-1));
}
void gradeFoundation(Map& m,MapPoint p,int size) {
  if(levelFootprint(m,p,size)||!buildableFootprint(m,p,size)) return;
  int sum=0;
  for(int y=0;y<size;++y) for(int x=0;x<size;++x) sum+=m(p.e(x).s(y))->relief;
  const int target=(sum+size*size/2)/(size*size);
  for(int y=0;y<size;++y) for(int x=0;x<size;++x) m(p.e(x).s(y))->relief=target;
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
       w.transit.tunnels.count(id) || w.transit.viaducts.count(id) || w.transit.cables.count(id))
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
