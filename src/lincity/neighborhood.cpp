// SPDX-License-Identifier: GPL-2.0-or-later
#include "city_evolution.hpp"
#include "world.hpp"
#include "modules/residence.hpp"
#include "modules/market.hpp"
#include "modules/port.hpp"
#include "modules/river_industries.hpp"
#include "modules/city_business.hpp"
#include <array>
#include <cstdlib>

int CityEvolution::seasonAt(int days) {
  return ((std::max(0,days)/NUMOF_DAYS_IN_MONTH+1)%12)/3;
}
const char* CityEvolution::seasonName(int index) {
  static constexpr const char* names[] = {"Winter","Spring","Summer","Autumn"};
  return names[std::clamp(index,0,3)];
}
int CityEvolution::harvestPercent(int days) {
  static constexpr int harvest[] = {85,100,110,105};
  return harvest[seasonAt(days)];
}

int CityEvolution::dailyNeed(const Construction& c, int item) {
  if(c.flags & (FLAG_EVACUATE|FLAG_IS_TRANSPORT)) return 0;
  // Trading a product is not the same as consuming it. A port staffs a
  // shipment with 100 workers irrespective of the storage/export limit.
  if(c.constructionGroup->group==GROUP_PORT) return item==STUFF_LABOR?PORT_LABOR:0;
  if(auto market=dynamic_cast<const Market*>(&c)) return item==STUFF_LABOR?market->labor:0;
  if(auto home = dynamic_cast<const Residence*>(&c)) {
    if(item == STUFF_GOODS) return home->local_population/4; // first purchase, second is optional
    if(item == STUFF_WATER || item == STUFF_FOOD) return home->local_population;
    if(!home->local_population) return 0;
  }
  if(auto plant = dynamic_cast<const RiverIndustry*>(&c))
    return plant->batchNeed(static_cast<Commodity>(item));
  return c.commodityMaxCons[item]/NUMOF_DAYS_IN_MONTH;
}

std::string CityEvolution::supplyBlock(const Construction& c) {
  if(auto plant = dynamic_cast<const RiverIndustry*>(&c)) {
    int drivers = 0;
    return plant->operatingBlocker(drivers);
  }
  // Limit exact recipe diagnoses to single-recipe producers. Mills and light
  // industry can substitute fuel or run below their published maximum.
  const int g = c.constructionGroup->group;
  if(g == GROUP_POTTERY || (g>=67 && g<=69) || g == GROUP_POLICE) {
    for(auto item : {STUFF_LABOR, STUFF_ORE, STUFF_COAL, STUFF_WATER, STUFF_LOVOLT, STUFF_GOODS}) {
      const int need = dailyNeed(c,item);
      if(need>0 && c.commodityCount[item]<need)
        return std::string("Needs ")+commodityName(item)+" ("+
          std::to_string(c.commodityCount[item])+"/"+std::to_string(need)+")";
    }
  }
  return {};
}

bool CityEvolution::develops(int g) {
  return GROUP_IS_RESIDENCE(g) || (g>=67 && g<=69) || g==GROUP_CAFE || g==GROUP_FOODHALL;
}
int CityEvolution::valueAt(MapPoint p) const {
  if(p.x<0 || p.y<0 || p.x>=landSide || p.y>=landSide) return 50;
  return land[p.y*landSide+p.x];
}

// Each category contributes only its closest/highest benefit. A row of
// identical parks cannot buy unlimited land value. No prices or money created.
void CityEvolution::assessLand(World& w) {
  landSide = w.map.len();
  const int n = landSide;
  land.resize(n*n);
  enum { Green, Access, Services, Shops, Nuisance, Count };
  std::vector<std::array<unsigned char,Count>> effects(n*n);
  for(auto* c:w.map.constructions) {
    if(c->isDead() || c->flags & (FLAG_EVACUATE|FLAG_IS_TRANSPORT)) continue;
    const int g=c->constructionGroup->group;
    int category, weight;
    switch(g) {
      case GROUP_PARKLAND: case GROUP_PARKPOND: case GROUP_CITY_PARK:
        category=Green; weight=g==GROUP_CITY_PARK?22:15; break;
      case GROUP_BUS_STOP: case GROUP_BUS_TERMINAL: case GROUP_METRO_STATION:
      case GROUP_RAIL_STATION: case GROUP_ELEVATED_STATION:
        category=Access; weight=13; break;
      case GROUP_SCHOOL: case GROUP_HEALTH: case GROUP_HOSPITAL: case GROUP_UNIVERSITY:
        category=Services; weight=17; break;
      case GROUP_MARKET: case GROUP_CAFE: case GROUP_FOODHALL: case GROUP_MUSEUM:
        category=Shops; weight=12; break;
      case GROUP_INDUSTRY_H: case GROUP_OIL_REFINERY: case GROUP_COAL_POWER:
      case GROUP_TIP: case GROUP_COALMINE: case GROUP_OIL_WELL:
        category=Nuisance; weight=24; break;
      default: continue;
    }
    const int x0=c->point.x, y0=c->point.y, size=c->constructionGroup->size;
    for(int y=std::max(0,y0-8);y<std::min(n,y0+size+8);++y)
      for(int x=std::max(0,x0-8);x<std::min(n,x0+size+8);++x) {
        const int distance=std::max({0,x0-x,y0-y,x-x0-size+1,y-y0-size+1});
        auto& value=effects[y*n+x][category];
        value=std::max<int>(value,weight*(9-distance)/9);
      }
  }
  for(int y=0;y<n;++y) for(int x=0;x<n;++x) {
    auto& e=effects[y*n+x];
    const int pollution=std::clamp(w.map({x,y})->pollution/10,0,44);
    land[y*n+x]=std::clamp(50+e[Green]+e[Access]+e[Services]+e[Shops]-e[Nuisance]-pollution,0,100);
  }
}

void CityEvolution::developCity(World& w) {
  assessLand(w);
  int up=0,down=0;
  for(auto* c:w.map.constructions) {
    if(c->isDead() || !develops(c->constructionGroup->group) || c->preserved ||
       c->flags & FLAG_EVACUATE) continue;
    auto* home=dynamic_cast<Residence*>(c);
    const int value=valueAt(c->point);
    bool thriving, suffering;
    if(home) {
      thriving=home->local_population*2>=home->max_population && home->hasElectricity()
        && (home->flags&FLAG_FED) && (home->flags&FLAG_EMPLOYED);
      suffering=!home->local_population || !(home->flags&FLAG_FED) || !home->hasElectricity();
    } else {
      auto* shop=dynamic_cast<CityBusiness*>(c);
      const int days=shop ? shop->busy : c->commodityProdPrev[STUFF_GOODS]/20;
      thriving=days>=60;
      suffering=days<15;
    }
    const int direction=suffering || value<35 ? -1 :
      thriving && value>=60+c->development*12 ? 1 : 0;
    if(!direction || (direction>0 && c->development==2) || (direction<0 && !c->development)) {
      c->trend=0;
      continue;
    }
    c->trend=(c->trend*direction>0?c->trend:0)+direction;
    if(std::abs(c->trend)<6) continue;
    c->development+=direction;
    c->trend=0;
    if(home) home->resizeHome();
    if(direction>0) ++up; else ++down;
  }
  if(up || down) headline("Neighborhoods: "+std::to_string(up)+" buildings improved, "+
    std::to_string(down)+" declined.");
}

void CityEvolution::publish(World& w) {
  const int month=w.total_time/NUMOF_DAYS_IN_MONTH;
  if(lastEdition==month) return;
  lastEdition=month;
  int pop=0, high=0;
  for(auto* c:w.map.constructions) {
    if(c->isDead()) continue;
    if(auto* home=dynamic_cast<Residence*>(c)) pop+=home->local_population;
    if(c->development>0) ++high;
  }
  std::string change=lastPopulation<0?"":pop==lastPopulation?" (unchanged)":
    " ("+std::string(pop>lastPopulation?"+":"")+std::to_string(pop-lastPopulation)+")";
  lastPopulation=pop;
  headline("Year "+std::to_string(month/12)+", month "+std::to_string(month%12+1)+
    " | "+seasonName(season)+" | "+std::to_string(pop)+" residents"+change+
    ", "+std::to_string(approval)+"% approval, "+std::to_string(high)+
    " upgraded buildings. Treasury $"+std::to_string(w.total_money)+".");
}
