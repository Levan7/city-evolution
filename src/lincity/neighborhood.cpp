// SPDX-License-Identifier: GPL-2.0-or-later
#include "city_evolution.hpp"
#include "world.hpp"
#include "modules/residence.hpp"
#include "modules/market.hpp"
#include "modules/port.hpp"
#include "modules/public_transport.hpp"
#include "modules/river_industries.hpp"
#include "modules/city_business.hpp"
#include "modules/all_modules.hpp"
#include "transport.hpp"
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
  if(auto station=dynamic_cast<const TransitFacility*>(&c)) {
    const bool bus=station->mode()==TransitSystem::BUS;
    return item==STUFF_LABOR?(bus?2:8):item==STUFF_LOVOLT?(bus?0:15):0;
  }
  if(auto home = dynamic_cast<const Residence*>(&c)) {
    if(item == STUFF_GOODS) return home->local_population/4; // first purchase, second is optional
    if(item == STUFF_WATER || item == STUFF_FOOD) return home->local_population;
    if(!home->local_population) return 0;
  }
  if(auto plant = dynamic_cast<const RiverIndustry*>(&c))
    return plant->batchNeed(static_cast<Commodity>(item));
  return c.commodityMaxCons[item]/NUMOF_DAYS_IN_MONTH;
}

namespace {
int inputReadiness(const World& world, Commodity item) {
  long long required = 0, ready = 0;
  for(const auto* c : world.map.constructions) {
    if(c->isDead() || world.civic.burningAt(c->point.y * world.map.len() + c->point.x))
      continue;
    const int need = CityEvolution::dailyNeed(*c, item);
    if(need <= 0 || !c->localTradeRule(item).take) continue;
    required += need;
    ready += std::clamp(c->commodityCount[item], 0, need);
  }
  return required ? static_cast<int>(ready * 1000 / required) : -1;
}
}
int CityEvolution::goodsReadiness(const World& world) { return inputReadiness(world,STUFF_GOODS); }
int CityEvolution::laborReadiness(const World& world) { return inputReadiness(world,STUFF_LABOR); }

std::string CityEvolution::supplyBlock(const Construction& c) {
  if(auto plant = dynamic_cast<const RiverIndustry*>(&c)) {
    int drivers = 0;
    return plant->operatingBlocker(drivers);
  }
  // Limit exact recipe diagnoses to single-recipe producers. Mills and light
  // industry can substitute fuel or run below their published maximum.
  const int g = c.constructionGroup->group;
  if(g == GROUP_POTTERY || g == GROUP_BLACKSMITH || (g>=67 && g<=69) || g == GROUP_POLICE) {
    for(auto item : {STUFF_LABOR, STUFF_ORE, STUFF_COAL, STUFF_STEEL, STUFF_WATER, STUFF_LOVOLT, STUFF_GOODS}) {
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
int CityEvolution::propertyPrice(MapPoint p) const {
  // Estimated sale value per tile. A quadratic curve keeps prime sites scarce.
  const int score = valueAt(p);
  return 100 + score * score / 4;
}

bool CityEvolution::isDistrict(MapPoint p, DistrictType type) const {
  const int index = districtAt(p.x, p.y);
  return index >= 0 && districts[index].type == type;
}

ConstructionGroup* CityEvolution::redevelopmentOption(World& w, MapPoint site) const {
  if(!w.map.is_visible(site) || !isDistrict(site, DIST_GENTRIFY) || valueAt(site) < 60 ||
     w.overheadPowerLines.count(site.y*w.map.len()+site.x))
    return nullptr;
  const auto* factory = w.map(site)->reportingConstruction;
  if(!factory || factory->isDead() || factory->point != site)
    return nullptr;
  const int group = factory->constructionGroup->group;
  if(group != GROUP_INDUSTRY_L && group != GROUP_INDUSTRY_H)
    return nullptr;
  if(factory->commodityProdPrev[STUFF_STEEL] || factory->commodityProdPrev[STUFF_GOODS] ||
     factory->commodityProd[STUFF_GOODS] || factory->commodityProd[STUFF_STEEL])
    return nullptr;
  for(int item : {STUFF_GOODS, STUFF_STEEL, STUFF_ORE, STUFF_COAL})
    if(factory->commodityCount[item] > 0) return nullptr;
  for(int y=0; y<factory->constructionGroup->size; ++y)
    for(int x=0; x<factory->constructionGroup->size; ++x)
      if(!isDistrict(site.e(x).s(y),DIST_GENTRIFY)) return nullptr;

  Message::ptr message;
  ConstructionGroup* hotel = ConstructionGroup::getConstructionGroup(GROUP_HOTEL);
  for(auto* choice : {visitorDemand > 0 ? hotel : nullptr,
      static_cast<ConstructionGroup*>(&foodHallConstructionGroup),
      static_cast<ConstructionGroup*>(&cafeConstructionGroup)}) {
    if(!choice || choice->size > factory->constructionGroup->size ||
       w.total_money < choice->getCosts(w) + factory->constructionGroup->bul_cost ||
       !choice->can_build(w,message)) continue;
    for(int offset=0; offset<choice->size; ++offset)
      for(const auto adj : {site.n().e(offset),site.w().s(offset),
          site.s(choice->size).e(offset),site.e(choice->size).s(offset)})
        if(w.map.is_visible(adj) && w.map(adj)->is_transport()) return choice;
  }
  return nullptr;
}

bool CityEvolution::redevelopFactory(World& w, MapPoint site, ConstructionGroup& replacement) {
  if(redevelopmentOption(w,site) != &replacement) return false;
  w.bulldozeArea(site);
  w.buildConstruction(replacement,site);
  headline("An idle factory site has reopened as " + replacement.name + ".");
  return true;
}

void CityEvolution::assessLand(World& w) {
  landSide = w.map.len();
  const int n = landSide;
  land.resize(n*n);
  enum { Green, Access, Services, Shops, Nuisance, Heritage, Congestion, Count };
  std::vector<std::array<unsigned char,Count>> effects(n*n);
  for(auto* c:w.map.constructions) {
    if(c->isDead() || c->flags & FLAG_EVACUATE) continue;
    const int g=c->constructionGroup->group;
    int category, weight;
    switch(g) {
      case GROUP_PARKLAND: case GROUP_PARKPOND: case GROUP_CITY_PARK:
        category=Green; weight=g==GROUP_CITY_PARK?22:15; break;
      case GROUP_BUS_STOP: case GROUP_BUS_TERMINAL: case GROUP_METRO_STATION:
      case GROUP_RAIL_STATION: case GROUP_ELEVATED_STATION: case GROUP_CABLE_STATION:
        category=Access; weight=static_cast<const TransitFacility*>(c)->active ? 13 : 3; break;
      case GROUP_SCHOOL: case GROUP_HEALTH: case GROUP_HOSPITAL: case GROUP_UNIVERSITY:
        category=Services; weight=17; break;
      case GROUP_MARKET: case GROUP_CAFE: case GROUP_FOODHALL: case GROUP_HOTEL:
      case GROUP_SKI_RESORT: case GROUP_GOLF_COURSE: case GROUP_CONCERT_HALL: case GROUP_LAKE_RESORT:
      case GROUP_CONVENTION_CENTER: case GROUP_AMUSEMENT_PARK: case GROUP_CINEMA:
        category=Shops; weight=12; break;
      case GROUP_CHURCH: case GROUP_MUSEUM:
        category=Heritage; weight=isDistrict(c->point, DIST_HERITAGE)?16:8; break;
      case GROUP_ROAD: case GROUP_ROAD_BRIDGE: case GROUP_TRACK: case GROUP_TRACK_BRIDGE: {
        const auto* road=dynamic_cast<const Transport*>(c);
        if(!road) continue;
        const int used=std::max(road->trafficCount[STUFF_GOODS],road->trafficCount[STUFF_LABOR]);
        const int cap=std::max(1,road->constructionGroup->commodityRuleCount[STUFF_GOODS].maxload);
        const int busLoad=std::min(100,w.transit.roadTripsAt(c->point,n)/60);
        weight=std::clamp(static_cast<int>(100LL*used/cap)+busLoad-55,0,25);
        if(!weight) continue;
        category=Congestion;
        break;
      }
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
    land[y*n+x]=std::clamp(50+e[Green]+e[Access]+e[Services]+e[Shops]+e[Heritage]-e[Nuisance]-e[Congestion]-pollution,0,100);
  }
}

void CityEvolution::developCity(World& w) {
  assessLand(w);
  int up=0,down=0;
  for(auto* c:w.map.constructions) {
    if(c->isDead() || !develops(c->constructionGroup->group) ||
       c->flags & FLAG_EVACUATE || isDistrict(c->point,DIST_HERITAGE)) continue;
    const bool renewal = isDistrict(c->point,DIST_GENTRIFY);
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
    int form = 0;
    if(home && renewal && direction>0 && !housingCapacity(c->constructionGroup->group)) {
      const int group = c->constructionGroup->group;
      const bool lowRise = group==GROUP_RESIDENCE_LL || group==GROUP_RESIDENCE_ML ||
        group==GROUP_RESIDENCE_LH;
      const bool transit = w.transit.covered(c->point,w.map.len());
      const int stage = std::min(2,c->development+1);
      if(lowRise || transit) {
        const int preferred = lowRise ? (stage==1 ? GROUP_DACHA : GROUP_VILLA) :
          (stage==1 ? GROUP_LUXURY_HOME : GROUP_RESIDENTIAL_TOWER);
        auto* style = ConstructionGroup::getConstructionGroup(preferred);
        if(style && w.tech_level>=style->tech) form = preferred;
      }
    }
    const bool redesignOnly = home && direction>0 && c->development==2 && form && home->housingForm!=form;
    if(!direction || (direction>0 && c->development==2 && !redesignOnly) || (direction<0 && !c->development)) {
      c->trend=0;
      continue;
    }
    c->trend=(c->trend*direction>0?c->trend:0)+direction;
    if(std::abs(c->trend)<(renewal && direction>0 ? 3 : 6)) continue;
    c->trend=0;
    if(redesignOnly) {
      home->housingForm=form;
      ++up;
      continue;
    }
    c->development+=direction;
    if(home) {
      if(!c->development) home->housingForm = 0;
      if(form) home->housingForm = form;
      if(direction<0 && c->development==1) {
        if(home->housingForm==GROUP_VILLA) home->housingForm=GROUP_DACHA;
        if(home->housingForm==GROUP_RESIDENTIAL_TOWER) home->housingForm=GROUP_LUXURY_HOME;
      }
      home->resizeHome();
    }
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
