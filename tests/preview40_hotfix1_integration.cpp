// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/world.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/freight.hpp"
#include "lincity-ng/CityNews.hpp"
#include "lincity-ng/MarineVisual.hpp"
#include "lincity/modules/river_industries.hpp"
#include "lincity/modules/civic_buildings.hpp"
#include <algorithm>
#include <iostream>
#include <stdexcept>

static void require(bool pass,const char* why) {
  if(!pass) throw std::runtime_error(why);
}
static Construction& build(World& w,ConstructionGroup& g,MapPoint p) {
  w.buildConstruction(g,p);
  auto* c=w.map(p)->reportingConstruction;
  require(c && c->constructionGroup==&g,"fixture construction");
  return *c;
}
static long long goods(const World& w) {
  long long total=0;
  for(auto* c:w.map.constructions) total+=c->commodityCount[STUFF_GOODS];
  return total;
}
int main() try {
  initializeModules();
  {
    auto w=new_barren_city(100);
    w->total_money=1000000; w->tech_level=MAX_TECH_LEVEL;
    auto& depot=build(*w,warehouseConstructionGroup,{10,10});
    auto& home=static_cast<Residence&>(build(*w,residenceLLConstructionGroup,{24,10}));
    home.local_population=40;
    auto& second=static_cast<Residence&>(build(*w,residenceLLConstructionGroup,{27,10}));
    second.local_population=40;
    for(int x=10;x<=28;++x) {
      auto& tile=build(*w,trackConstructionGroup,{x,9});
      tile.commodityCount[STUFF_GOODS]=2; // far below the old 256-unit pickup floor
    }
    depot.commodityCount[STUFF_GOODS]=0;
    auto& isolated=static_cast<Residence&>(build(*w,residenceLLConstructionGroup,{60,60}));
    isolated.local_population=40;
    const auto before=goods(*w);
    distributeWarehouseFreight(*w);
    require(home.commodityCount[STUFF_GOODS]>=10 && second.commodityCount[STUFF_GOODS]>=10,
      "scattered goods must supply both connected homes before reserves");
    require(isolated.commodityCount[STUFF_GOODS]==0,"freight crossed disconnected map");
    require(goods(*w)==before,"warehouse freight created or destroyed goods");
    const auto advice=w->evolution.advise(*w);
    require(std::any_of(advice.begin(),advice.end(),[&](const auto& a) {
      return a.title=="Homes short of goods" &&
        std::find(a.locations.begin(),a.locations.end(),isolated.point)!=a.locations.end();
    }),"missing exact residence location");
  }
  {
    auto w=new_barren_city(100);
    w->total_money=1000000;
    auto& market=static_cast<Market&>(build(*w,marketConstructionGroup,{15,15}));
    auto& home=static_cast<Residence&>(build(*w,residenceLLConstructionGroup,{19,15}));
    auto& other=static_cast<Residence&>(build(*w,residenceLLConstructionGroup,{22,15}));
    home.local_population=other.local_population=40;
    market.commodityCount[STUFF_GOODS]=20;
    market.commodityCount[STUFF_LABOR]=0;
    distributeMarketGoods(*w);
    require(home.commodityCount[STUFF_GOODS]==0,"unstaffed market distributed goods");
    market.commodityCount[STUFF_LABOR]=100;
    market.commodityRuleCount[STUFF_GOODS].give=false;
    distributeMarketGoods(*w);
    require(home.commodityCount[STUFF_GOODS]==0,"market release permission ignored");
    market.commodityRuleCount[STUFF_GOODS].give=true;
    const auto before=goods(*w);
    distributeMarketGoods(*w);
    require(home.commodityCount[STUFF_GOODS]==10 && other.commodityCount[STUFF_GOODS]==10,
      "market must serve both local homes even below one inventory-ratio unit");
    require(goods(*w)==before,"market delivery did not conserve goods");
  }
  {
    auto w=new_barren_city(100);
    w->total_money=1000000;
    auto& pottery=build(*w,potteryConstructionGroup,{10,10});
    pottery.update(); // temporarily short of inputs
    pottery.commodityCount[STUFF_LABOR]=35;
    pottery.commodityCount[STUFF_ORE]=11;
    pottery.commodityCount[STUFF_COAL]=2;
    pottery.update();
    require(pottery.commodityCount[STUFF_GOODS]==35,"pottery failed to resume on restock");
    w->total_money=-50000;
    Message::ptr reason;
    w->tech_level=0;
    require(!policeGroup.can_build(*w,reason),"police unlocked too early");
    w->tech_level=policeGroup.tech;
    require(policeGroup.can_build(*w,reason),"police must be buildable on credit");
    require(!glassOfficeGroup.can_build(*w,reason),"office unlock changed");
    const auto wet=[&](MapPoint p) {
      w->map(p)->setTerrain(GROUP_WATER);
      w->map(p)->flags|=FLAG_IS_RIVER;
    };
    for(int y=93;y<=98;++y) for(int x=5;x<95;++x) wet({x,y});
    for(int y=60;y<93;++y) wet({50,y});
    const auto coastal=coastalWaterRoute(*w,{50,60});
    require(!coastal.empty() && coastal.front()==MapPoint(50,60) &&
      coastalOpening(*w,coastal.back()),"port must reach broad open sea");
    for(auto p:coastal) require(openBoatWater(*w,p),"freighter crossed land");
    for(int y=20;y<25;++y) for(int x=20;x<25;++x) wet({x,y});
    require(coastalWaterRoute(*w,{22,22}).empty(),"inland pond permits ocean shipping");
    // A bridge obstructing the only channel prevents a coastal voyage.
    w->tech_level=MAX_TECH_LEVEL; w->total_money=1000000;
    w->buildConstruction(roadConstructionGroup,{50,80});
    require(!openBoatWater(*w,{50,80}) && coastalWaterRoute(*w,{50,60}).empty(),
      "freighter sailed through a bridge");
    auto fishing=MarineVisual::pose(10000,4,2000,3000,24000);
    require(!fishing.moving && fishing.offshore && fishing.blend==1.f,
      "fisherman must stop at the fishing ground");
    auto stillFishing=MarineVisual::pose(31000,4,2000,3000,24000);
    require(stillFishing.offshore && !stillFishing.moving,"fishing stop too short");
    auto returning=MarineVisual::pose(34000,4,2000,3000,24000);
    require(!returning.outbound && returning.moving,"boat must sail back");
  }
  const std::vector<std::string> archive={
    "The city is now called Vani.",
    "Year 3, month 2 | Winter | 310 residents (+6), 62% approval, 0 upgraded buildings. Treasury $-43451.",
    "A grid outage occurred.",
    "Year 3, month 1 | Winter | 304 residents (+6), 62% approval, 0 upgraded buildings. Treasury $2000."
  };
  const auto month=CityNews::monthly(archive[1]);
  require(month.date=="Year 3, month 2 — Winter" && month.treasury=="Treasury: -$43451.","monthly archive format");
  const auto events=CityNews::events(archive);
  require(events.size()==2 && events[1].text=="A grid outage occurred." &&
    events[1].period.find("Year 3, month 2")!=std::string::npos,"news archive grouping");
  require(CityNews::monthly("Year 3, invalid").date.empty(),"malformed legacy news handling");
  std::cout<<"PASS low-stock freight, market staffing and permissions, consumer locations, stock conservation, readable archives, police lending and coastal navigation\n";
  return 0;
} catch(const std::exception& e) {std::cerr<<e.what()<<"\n";return 1;}
