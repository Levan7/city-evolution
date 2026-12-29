// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>

#include "lincity/freight.hpp"
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/modules/river_industries.hpp"
#include "lincity/road_power.hpp"

namespace {
void check(bool condition, const char* reason) {
  if(!condition) throw std::runtime_error(reason);
}

Construction& build(World& world, int group, MapPoint place) {
  auto* spec = ConstructionGroup::getConstructionGroup(group);
  check(spec != nullptr, "Missing construction registration");
  world.buildConstruction(*spec, place);
  auto* building = world.map(place)->construction;
  check(building && building->constructionGroup->group == group, "Construction wasn't placed");
  return *building;
}

void water(World& world, MapPoint p) {
  world.map(p)->setTerrain(GROUP_WATER);
  world.map(p)->flags |= FLAG_IS_RIVER;
}

void testTourism(const std::filesystem::path& path) {
  auto w = new_barren_city(60);
  w->tech_level=MAX_TECH_LEVEL;
  w->total_money=1000000;
  auto& ski=build(*w,GROUP_SKI_RESORT,{10,10});
  auto& golf=build(*w,GROUP_GOLF_COURSE,{16,10});
  auto& hall=build(*w,GROUP_CONCERT_HALL,{22,10});
  auto& hotel=build(*w,GROUP_HOTEL,{28,10});
  auto& museum=build(*w,GROUP_MUSEUM,{32,10});
  for(auto* venue : {&ski,&golf,&hall,&hotel,&museum}) {
    for(Commodity item : {STUFF_LABOR,STUFF_FOOD,STUFF_GOODS,STUFF_WATER,STUFF_LOVOLT})
      venue->commodityCount[item]=venue->constructionGroup->commodityRuleCount[item].maxload;
    venue->update();
  }
  updateRegionalEconomy(*w);
  check(!w->evolution.visitorDemand,"Isolated attractions generated demand");
  for(int x=8;x<=36;++x) build(*w,GROUP_ROAD,{x,9});
  hotel.update();
  check(!static_cast<RiverIndustry&>(hotel).operating,"Hotel opened without demand");
  const auto cash=w->total_money;
  const auto receipts=w->civic.monthToDate.revenue;
  for(auto* venue : {&ski,&golf,&hall,&museum}) venue->update();
  updateRegionalEconomy(*w);
  check(w->evolution.tourismProviders==4 && w->evolution.visitorDemand==10,"Winter visitor calculation");
  hotel.update();
  check(w->total_money-cash==55+18+30+20+56 && w->total_money-cash==w->civic.monthToDate.revenue-receipts,
        "Service receipts did not reach treasury and ledger");
  check(golf.commodityCount[STUFF_WATER]==1450 && hall.commodityCount[STUFF_WASTE]==3,"Tourism supply chain");
  w->total_time=500;
  ski.commodityCount[STUFF_LABOR]=0;
  ski.update();
  updateRegionalEconomy(*w);
  check(w->evolution.visitorDemand==8,"Summer golf bonus or closed resort demand");
  const int before=w->total_money;
  golf.update();
  check(w->total_money-before==46,"Summer golf revenue");
  golf.flags|=FLAG_EVACUATE;
  hall.commodityCount[STUFF_WASTE]=hall.constructionGroup->commodityRuleCount[STUFF_WASTE].maxload;
  hall.update();
  updateRegionalEconomy(*w);
  check(w->evolution.visitorDemand==2,"Closed and evacuated venues still attract visitors");
  w->evolution.seasonClock=5*CityEvolution::hourMs+333;
  w->evolution.seasonChoice=3;
  w->save(path);
  auto loaded=World::load(path);
  for(auto* venue : {&ski,&golf,&hall,&hotel,&museum})
    check(loaded->map(venue->point)->getGroup()==venue->constructionGroup->group,"Venue save identity");
  check(loaded->evolution.seasonClock==w->evolution.seasonClock && loaded->evolution.displaySeason()==3,
        "Season timer and preference must survive save/load");
  std::filesystem::remove(path);
}

void testRiverAndProduction() {
  auto world = new_barren_city(60);
  world->total_money = 2000000;
  world->tech_level = MAX_TECH_LEVEL;
  auto* fishGroup = ConstructionGroup::getConstructionGroup(GROUP_FISHERY);
  check(!fishGroup->can_build_here(*world,{10,10}), "An inland fishing dock was allowed");
  for(int x=3; x<36; ++x) water(*world, {x,12});
  check(waterRoute(*world,{3,12},{20,12},30).size() == 18, "River route did not follow connected water");
  check(waterRoute(*world,{3,12},{20,13},30).empty(), "River route crossed dry land");

  auto& fish = build(*world,GROUP_FISHERY,{10,10});
  auto& road = build(*world,GROUP_ROAD,{9,10});
  for(int x=10; x<24; ++x) build(*world,GROUP_ROAD,{x,9});
  build(*world,GROUP_ROAD,{9,9});
  auto& hub = build(*world,GROUP_DELIVERY_HUB,{13,10});
  auto& market = build(*world,GROUP_MARKET,{16,10});
  fish.commodityCount[STUFF_LABOR] = 100;
  market.commodityCount[STUFF_LABOR] = 100;
  fish.update();
  check(fish.commodityCount[STUFF_FOOD] > 0, "A staffed fishing dock didn't land Food");
  distributeWarehouseFreight(*world);
  check(market.commodityCount[STUFF_FOOD] > 0 || hub.commodityCount[STUFF_FOOD] > 0,
    "Fish did not enter the market delivery network");
  (void)road;

  for(int x=8; x<=32; ++x) build(*world,GROUP_ROAD,{x,22});
  build(*world,GROUP_WAREHOUSE,{17,20});
  auto& wood = build(*world,GROUP_WOOD_FARM,{8,19});
  auto& mill = build(*world,GROUP_SAWMILL,{13,20});
  auto& vineyard = build(*world,GROUP_VINEYARD,{22,19});
  auto& winery = build(*world,GROUP_WINERY,{27,20});
  auto& cellar = build(*world,GROUP_SPARKLING_CELLAR,{30,20});
  for(auto* building : {&wood, &mill, &vineyard, &winery, &cellar})
    for(auto item : {STUFF_LABOR,STUFF_WATER,STUFF_LOVOLT,STUFF_GOODS})
      if(building->constructionGroup->commodityRuleCount[item].take)
        building->commodityCount[item] = 180;
  for(int day=0; day<42; ++day) {
    world->total_time = day;
    distributeWarehouseFreight(*world);
    for(auto* building : {&wood,&mill,&vineyard,&winery,&cellar}) building->update();
  }
  check(wood.commodityProd[STUFF_TIMBER] > 0 && mill.commodityProd[STUFF_GOODS] > 0, "Timber did not reach the sawmill");
  check(vineyard.commodityProd[STUFF_GRAPES] > 0 && winery.commodityProd[STUFF_WINE] > 0,
    "Grapes did not reach the winery");
  check(cellar.commodityProd[STUFF_SPARKLING] > 0, "Wine did not reach the sparkling cellar");
  check(hub.constructionGroup->commodityRuleCount[STUFF_GRAPES].maxload == 0 &&
        hub.constructionGroup->commodityRuleCount[STUFF_GOODS].maxload > 0,
        "The local hub should handle Food and Goods only");
}

void testMineralEconomy(const std::filesystem::path& path) {
  auto world = new_barren_city(100);
  world->total_money = 3000000;
  world->tech_level = MAX_TECH_LEVEL;
  int goldSites = 0, oilSites = 0, coalSites = 0;
  for(const auto& tile : world->map) {
    goldSites += tile.goldDeposit;
    oilSites += tile.oilDeposit;
    coalSites += tile.coal_reserve > 0;
  }
  check(goldSites == 4 && oilSites == 3 && coalSites > goldSites + oilSites,
    "Mineral sites must be less common than coal");
  const MapPoint mineAt(10,10), wellAt(14,10);
  world->map(mineAt)->goldDeposit = true;
  world->map(wellAt)->oilDeposit = true;
  auto* goldGroup = ConstructionGroup::getConstructionGroup(GROUP_GOLD_MINE);
  auto* oilGroup = ConstructionGroup::getConstructionGroup(GROUP_OIL_WELL);
  check(goldGroup->tech < portConstructionGroup.tech && oilGroup->tech > portConstructionGroup.tech,
    "The oil and gold unlock order is wrong");
  check(!goldGroup->can_build_here(*world,mineAt), "An unsurveyed mine was allowed");
  const int beforeSurvey = world->total_money;
  world->total_money = depositSurveyCost(GROUP_GOLD_MINE) - 1;
  surveyDeposit(*world,GROUP_GOLD_MINE);
  check(!world->goldSurveyDone && world->total_money == depositSurveyCost(GROUP_GOLD_MINE) - 1,
    "Gold survey was allowed without sufficient cash");
  world->total_money = beforeSurvey;
  surveyDeposit(*world,GROUP_GOLD_MINE);
  surveyDeposit(*world,GROUP_GOLD_MINE);
  check(world->total_money == beforeSurvey - depositSurveyCost(GROUP_GOLD_MINE) &&
        !world->oilSurveyDone, "Gold survey did not charge once independently");
  surveyDeposit(*world,GROUP_OIL_WELL);
  auto& mine = build(*world,GROUP_GOLD_MINE,mineAt);
  auto& well = build(*world,GROUP_OIL_WELL,wellAt);
  auto& jewelry = build(*world,GROUP_JEWELRY,{19,10});
  auto& refinery = build(*world,GROUP_OIL_REFINERY,{23,10});
  auto& coal = build(*world,GROUP_COAL_POWER,{29,10});
  build(*world,GROUP_WAREHOUSE,{17,10});
  const auto& mineReport = static_cast<const RiverIndustry&>(mine);
  const auto& refineryReport = static_cast<const RiverIndustry&>(refinery);
  check(mineReport.status() == "Connect to a road or rail",
    "New mine should show its missing connection immediately");
  for(int x=10; x<34; ++x) build(*world,GROUP_ROAD,{x,9});
  check(mineReport.status() == "Needs Labor (0/26)",
    "Connected mine should show the full labor requirement");
  refinery.commodityCount[STUFF_LABOR] = 64;
  check(refineryReport.status() == "Needs Crude oil (0/32)",
    "Staffed refinery should show how much crude oil it is missing");

  auto stock = [](Construction& building, Commodity item) {
    const int space = building.constructionGroup->commodityRuleCount[item].maxload;
    if(space) building.commodityCount[item] = space;
  };
  for(auto* building : {&mine,&well,&jewelry,&refinery,&coal})
    for(auto input : {STUFF_LABOR,STUFF_WATER,STUFF_LOVOLT})
      stock(*building,input);
  for(int i = 0; i < 250; ++i) {
    world->total_time = i;
    stock(mine,STUFF_LABOR);
    stock(mine,STUFF_WATER);
    stock(well,STUFF_LABOR);
    stock(well,STUFF_LOVOLT);
    mine.commodityCount[STUFF_GOLD] = 0;
    mine.commodityCount[STUFF_WASTE] = 0;
    well.commodityCount[STUFF_CRUDE_OIL] = 0;
    mine.update();
    well.update();
    check(mine.commodityCount[STUFF_GOLD] == 8 && well.commodityCount[STUFF_CRUDE_OIL] == 36,
      "A permanent deposit did not yield a full batch");
  }
  check(world->map(mineAt)->goldDeposit && world->map(wellAt)->oilDeposit,
    "Repeated extraction removed a permanent deposit");
  const int goldCapacity = mine.constructionGroup->commodityRuleCount[STUFF_GOLD].maxload;
  stock(mine,STUFF_GOLD);
  const int laborBefore = mine.commodityCount[STUFF_LABOR];
  mine.update();
  check(mine.commodityCount[STUFF_GOLD] == goldCapacity &&
        mine.commodityCount[STUFF_LABOR] == laborBefore, "A full mine still extracted gold");
  for(int i=0; i<16; ++i) {
    mine.update();
    well.update();
    distributeWarehouseFreight(*world);
    jewelry.update();
    refinery.update();
  }
  check(jewelry.commodityProd[STUFF_GOODS] > 0 && refinery.commodityProd[STUFF_GOODS] > 0,
    "Gold and oil did not reach their local processors");
  check(coal.commodityCount[STUFF_REFINERY_GAS] > 0, "Fuel gas did not reach the coal plant");
  stock(coal,STUFF_COAL);
  const int coalBefore = coal.commodityCount[STUFF_COAL];
  coal.update();
  check(coal.commodityCount[STUFF_HIVOLT] > 0 && coal.commodityCount[STUFF_COAL] > coalBefore-44,
    "Refinery gas did not displace some coal");

  for(int y=10; y<14; ++y) water(*world,{44,y});
  auto& port = static_cast<Port&>(build(*world,GROUP_PORT,{40,10}));
  stock(port,STUFF_LABOR);
  for(auto item : {STUFF_GOLD,STUFF_CRUDE_OIL}) {
    port.commodityRuleCount[item].give = true;
    stock(port,item);
  }
  port.update();
  check(port.currentTrade.exported[STUFF_GOLD] > 0 && port.currentTrade.exported[STUFF_CRUDE_OIL] > 0,
    "The port did not export both new resources");
  world->save(path);
  auto loaded = World::load(path);
  const auto* savedPort = static_cast<const Port*>(loaded->map({40,10})->construction);
  check(savedPort->currentTrade.exported[STUFF_GOLD] == port.currentTrade.exported[STUFF_GOLD] &&
        savedPort->currentTrade.exported[STUFF_CRUDE_OIL] == port.currentTrade.exported[STUFF_CRUDE_OIL],
    "New port trade entries were lost");
  check(loaded->goldSurveyDone && loaded->oilSurveyDone &&
        loaded->map(mineAt)->goldDeposit && loaded->map(wellAt)->oilDeposit,
    "Survey or permanent deposit was lost in the save");

  // Older test builds omitted the reserve field after a site ran dry.
  world->map(mineAt)->goldDeposit = false;
  world->map(wellAt)->oilDeposit = false;
  world->save(path);
  loaded = World::load(path);
  check(loaded->map(mineAt)->goldDeposit && loaded->map(wellAt)->oilDeposit,
    "An existing mine or well lost its deposit when upgrading a depleted save");
  std::filesystem::remove(path);
}

void testNeighborhoods(const std::filesystem::path& path) {
  auto w = new_barren_city(60);
  w->tech_level = MAX_TECH_LEVEL;
  w->total_money = 1000000;
  auto& e = w->evolution;
  Port port(*w,&portConstructionGroup);
  check(e.dailyNeed(port,STUFF_GOODS)==0 && e.dailyNeed(port,STUFF_LABOR)==100 &&
    port.commodityMaxCons[STUFF_LABOR]==100*NUMOF_DAYS_IN_MONTH,"Cargo capacity confused with demand");
  auto& home = static_cast<Residence&>(build(*w,GROUP_RESIDENCE_LL,{10,10}));
  auto& office = build(*w,67,{14,10});
  auto& farm = build(*w,GROUP_WOOD_FARM,{24,20});
  home.local_population = 0;
  check(!e.dailyNeed(home,STUFF_GOODS),"Empty housing requested goods");
  check(e.dailyNeed(office,STUFF_LABOR)==20 && e.dailyNeed(farm,STUFF_LABOR)==18,
    "Office or batch staffing demand not recognized");
  const auto notices=e.advise(*w);
  check(std::any_of(notices.begin(), notices.end(), [&](const auto& a) {
    return a.title=="Buildings short of labor" &&
      std::find(a.locations.begin(),a.locations.end(),office.point)!=a.locations.end();
  }),"Council omitted office staffing");
  build(*w,GROUP_PARKLAND,{13,10});
  build(*w,GROUP_MARKET,{12,13});
  build(*w,GROUP_SCHOOL,{9,14});
  e.assessLand(*w);
  check(e.valueAt(home.point)>=72,"Amenities failed to lift land value");
  const int base=home.max_population;
  for(int i=0;i<12;++i) {
    home.local_population=40;
    home.commodityCount[STUFF_LABOR]=0;
    for(auto item:{STUFF_LOVOLT,STUFF_WATER,STUFF_GOODS,STUFF_FOOD})
      home.commodityCount[item]=300;
    home.update();
    office.commodityProdPrev[STUFF_GOODS]=1800;
    e.developCity(*w);
    check(home.development==(i+1)/6,"Home changed level too early or late");
  }
  check(home.max_population==base*12/10 && office.development==2,"Missing level benefit");
  check(e.propertyPrice(home.point)>e.propertyPrice({50,50}), "Property estimate ignored amenities");
  check(e.addDistrict(*w, CityEvolution::DIST_HERITAGE, 9,9,12,12,"Old town"),
    "Historic district placement failed");
  w->map(home.point)->pollution=1000;
  office.commodityProdPrev[STUFF_GOODS]=0;
  for(int i=0;i<6;++i) e.developCity(*w);
  check(e.valueAt(home.point)<50 && home.development==2 && office.development==1,
    "Pollution, preservation or business decline incorrect");
  e.publish(*w);
  w->save(path);
  auto restored=World::load(path);
  std::filesystem::remove(path);
  auto& copy=static_cast<Residence&>(*restored->map(home.point)->construction);
  check(restored->evolution.isDistrict(copy.point,CityEvolution::DIST_HERITAGE) && copy.development==2 && copy.max_population==home.max_population
    && restored->evolution.news==e.news,"Neighborhood state or archive lost");
  e.removeDistrict(0);
  check(e.addDistrict(*w,CityEvolution::DIST_GENTRIFY,9,9,12,12,"Renewal"),
    "Gentrification area placement failed");
  w->map(home.point)->pollution=0;
  home.development=0;
  home.resizeHome();
  for(int month=0;month<3;++month) {
    home.local_population=40;
    home.commodityCount[STUFF_LABOR]=0;
    for(auto item:{STUFF_LOVOLT,STUFF_WATER,STUFF_GOODS,STUFF_FOOD})
      home.commodityCount[item]=300;
    home.update();
    e.developCity(*w);
  }
  check(home.development==1 && home.housingForm==GROUP_DACHA,
    "Gentrification did not change the house automatically");
  for(int group : {GROUP_DACHA,GROUP_VILLA,GROUP_LUXURY_HOME,GROUP_RESIDENTIAL_TOWER}) {
    auto& newHome=static_cast<Residence&>(build(*w,group,{30+4*(group-GROUP_DACHA),30}));
    check(newHome.max_population==housingCapacity(group),"New home capacity incorrect");
  }
  w->save(path);
  restored=World::load(path);
  std::filesystem::remove(path);
  check(static_cast<Residence*>(restored->map(home.point)->construction)->housingForm==GROUP_DACHA,
    "Redeveloped house appearance lost on reload");
  auto redevelopment=new_barren_city(55);
  redevelopment->total_money=1000000;
  redevelopment->tech_level=MAX_TECH_LEVEL;
  auto& district=redevelopment->evolution;
  const MapPoint factorySite(20,20);
  auto& oldFactory=build(*redevelopment,GROUP_INDUSTRY_L,factorySite);
  build(*redevelopment,GROUP_ROAD,{20,19});
  build(*redevelopment,GROUP_CITY_PARK,{19,20});
  build(*redevelopment,GROUP_MARKET,{23,20});
  for(int i=0;i<4;++i) build(*redevelopment,GROUP_RESIDENCE_LL,{11+i*4,12});
  district.assessLand(*redevelopment);
  check(!district.redevelopmentOption(*redevelopment,factorySite),"Factory offered outside a designated district");
  check(district.addDistrict(*redevelopment,CityEvolution::DIST_GENTRIFY,20,20,22,22,"Factory quarter"),
    "Factory quarter designation failed");
  oldFactory.commodityCount[STUFF_GOODS]=1;
  check(!district.redevelopmentOption(*redevelopment,factorySite),"Stocked factory offered for conversion");
  oldFactory.commodityCount[STUFF_GOODS]=0;
  auto* conversion=district.redevelopmentOption(*redevelopment,factorySite);
  check(conversion,"Idle factory did not receive a conversion proposal");
  check(district.redevelopFactory(*redevelopment,factorySite,*conversion) &&
    redevelopment->map(factorySite)->getGroup()==conversion->group,"Idle factory conversion failed");

  const int initialQuote=foreignTradeQuote(*w,STUFF_STEEL);
  bool moved=false;
  for(int month=1;month<=12;++month) {
    w->total_time=month*NUMOF_DAYS_IN_MONTH;
    const int quote=foreignTradeQuote(*w,STUFF_STEEL);
    check(quote>0 && quote==foreignTradeQuote(*w,STUFF_STEEL), "International quote unstable");
    moved|=quote!=initialQuote;
  }
  check(moved,"International prices stayed fixed");
  check(!e.holiday(11,14) && e.holiday(11,15) && e.holiday(12,31) &&
    e.holiday(1,1) && e.holiday(1,15) && !e.holiday(1,16),"PC calendar boundaries");
  check(e.seasonAt(0)==0 && e.seasonAt(200)==1 && e.seasonAt(500)==2 &&
    e.seasonAt(800)==3 && e.seasonAt(1100)==0 && e.harvestPercent(0)<e.harvestPercent(600),
    "Incorrect seasonal cycle");
  auto town=new_barren_city(70);
  auto& m=town->evolution;
  m.setFullAutonomy(*town,true);
  check(m.mayorBuiltMonth==m.mayorBuildingsPerMonth(),"Unexpected starter allowance");
  const int used=m.mayorBuiltMonth;
  m.setFullAutonomy(*town,true);
  check(m.mayorBuiltMonth==used,"Monthly construction allowance reset");
}

void testMayorFreightRepair() {
  auto world = new_barren_city(50);
  world->total_money = 500000;
  world->tech_level = MAX_TECH_LEVEL;
  auto& warehouse = build(*world,GROUP_WAREHOUSE,{10,10});
  auto& home = static_cast<Residence&>(build(*world,GROUP_RESIDENCE_LL,{18,10}));
  home.local_population = 60;
  auto& market = build(*world,GROUP_MARKET,{16,10});
  market.commodityCount[STUFF_LABOR] = 400;
  for(int x : {11,12,13,16,17,18}) build(*world,GROUP_ROAD,{x,9});
  warehouse.commodityCount[STUFF_GOODS] = 400;
  home.commodityMaxCons[STUFF_GOODS] = 1000;
  const auto advice = world->evolution.advise(*world);
  check(std::any_of(advice.begin(),advice.end(),[&](const auto& notice) {
    return notice.title == "Buildings short of goods" &&
      std::find(notice.locations.begin(),notice.locations.end(),home.point) != notice.locations.end();
    }), "Advisor did not link the undersupplied home");
  auto& mayor = world->evolution;
  mayor.fullAutonomy = true;
  mayor.mayorMode = 2;
  mayor.mayorRoads = true;
  bool road = false;
  std::string report;
  check(mayor.autonomousStep(*world,true,true,road,report) && road &&
    world->map({14,9})->getTransportGroup() == GROUP_ROAD &&
    world->map({15,9})->getTransportGroup() == GROUP_ROAD,
    "Mayor did not reconnect the stocked warehouse to the undersupplied home");
  distributeWarehouseFreight(*world);
  check(market.commodityCount[STUFF_GOODS] > 0, "The Mayor's repaired route did not deliver goods to the market");
}

void testRegionalEvents() {
  auto world = new_barren_city(50);
  world->total_money = 1000000;
  world->tech_level = MAX_TECH_LEVEL;
  auto& house = static_cast<Residence&>(build(*world,GROUP_RESIDENCE_LL,{10,10}));
  house.local_population = 40;
  const int normalPower = house.powerNeeded();
  auto other = new_barren_city(50);
  world->evolution.regionalEventSeed = 12345;
  other->evolution.regionalEventSeed = 67890;
  bool different = false;
  for(int month = 4; month < 100; ++month) {
    const int day = month * NUMOF_DAYS_IN_MONTH + 32;
    different |= regionalEvent(*world, day) != regionalEvent(*other, day);
  }
  check(different, "Regional events still follow the same calendar for different seeds");
  int days[4]{};
  for(int day=400; day<50000; ++day)
    if(!days[regionalEvent(*world, day)]) days[regionalEvent(*world, day)] = day;
  check(days[1] && days[2] && days[3], "Some regional events never occur");
  world->total_time = days[1];
  check(house.powerNeeded() > normalPower && gridTradePrice(*world) == 6,
    "Heat didn't increase household demand and peak prices");
  water(*world,{13,10});
  auto& road = build(*world,GROUP_ROAD,{14,10});
  world->total_time = days[2];
  check(floodDisrupts(*world,{14,10}) && !road.localTradeRule(STUFF_GOODS).take,
    "Flooded shoreline road continued forwarding Goods");
  world->total_time = days[3];
  auto& coal = build(*world,GROUP_COAL_POWER,{22,22});
  check(!coal.localTradeRule(STUFF_HIVOLT).give, "The grid outage didn't cut coal power");
  world->evolution.scenarioGoal = 2;
  for(int i=0; i<4; ++i) water(*world,{25,10+i});
  build(*world,GROUP_PORT,{21,10});
  world->taxable.exportsThisYear = 100000;
  updateRegionalEconomy(*world);
  check(world->evolution.achievementFlags & 2, "Export challenge did not unlock");
}

void testStorageAndSave(const std::filesystem::path& path) {
  auto world = new_barren_city(50);
  world->total_money = 1000000;
  world->tech_level = MAX_TECH_LEVEL;
  auto& solar = build(*world,GROUP_SOLAR_FARM,{8,10});
  auto& battery = static_cast<RiverIndustry&>(build(*world,GROUP_GRID_BATTERY,{15,10}));
  for(int x=8; x<23; ++x) build(*world,GROUP_ROAD,{x,9});
  solar.commodityCount[STUFF_HIVOLT] = 3200;

  distributeRoadPower(*world);
  const auto stored = battery.reserve;
  check(stored > 0 && stored <= batteryRate && !battery.operating, "Battery failed to charge from a connected solar farm");
  check(solar.commodityCount[STUFF_HIVOLT] + stored <= 3200, "Battery created energy");
  solar.commodityCount[STUFF_HIVOLT] = 0;
  auto& home = static_cast<Residence&>(build(*world,GROUP_RESIDENCE_LL,{19,10}));
  home.local_population = 20;
  distributeRoadPower(*world);
  check(battery.reserve < stored && home.commodityCount[STUFF_LOVOLT] > 0, "Home did not receive backup power");
  world->bulldozeArea({18,9});
  home.commodityCount[STUFF_LOVOLT] = 0;
  distributeRoadPower(*world);
  check(home.commodityCount[STUFF_LOVOLT] == 0, "Battery supplied a disconnected road");

  world->evolution.scenarioGoal = 1;
  world->evolution.achievementFlags = 1;
  world->evolution.regionalEventSeed = 0xfedcba98u;
  const int reserve = battery.reserve;
  world->save(path);
  auto loaded = World::load(path);
  const auto* restored = dynamic_cast<const RiverIndustry*>(loaded->map({15,10})->construction);
  check(restored && restored->reserve == reserve, "Stored electricity was lost in save");
  check(loaded->evolution.regionalEventSeed == world->evolution.regionalEventSeed,
    "Regional event seed was lost in save");
  check(loaded->evolution.scenarioGoal == 1 && loaded->evolution.achievementFlags == 1, "Challenge state was lost in save");
  std::filesystem::remove(path);
}
}

int main(int argc, char** argv) {
  try {
    initializeModules();
    testRiverAndProduction();
    testRegionalEvents();
    const auto path = argc > 1 ? argv[1] : "river-industries-check.scn.gz";
    testTourism(path);
    testStorageAndSave(path);
    testMineralEconomy(path);
    testMayorFreightRepair();
    testNeighborhoods(path);
    std::cout << "PASS neighborhood evolution, land, archive, seasons, council and Mayor limits\n";
    std::cout << "PASS river routes, food and specialty freight, battery dispatch, regional events, mineral chains, Mayor freight repairs and save state\n";
    return 0;
  } catch(const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
