// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/road_power.hpp"
#include "lincity/modules/port.hpp"
#include "lincity/world.hpp"
#include "lincity/freight.hpp"
#include <iostream>
#include <stdexcept>
static void need(bool b,const char*m){if(!b)throw std::runtime_error(m);}
static int electricity(int end,bool cut){auto w=new_barren_city(140);w->total_money=10000000;w->tech_level=MAX_TECH_LEVEL;w->buildConstruction(windmillConstructionGroup,{3,10});w->buildConstruction(residenceLLConstructionGroup,{end,10});for(int x=3;x<end+3;++x)w->buildConstruction(trackConstructionGroup,{x,9});auto* source=w->map({3,10})->reportingConstruction;auto* h=static_cast<Residence*>(w->map({end,10})->reportingConstruction);h->local_population=100;source->commodityCount[STUFF_LOVOLT]=100;if(cut)w->bulldozeArea({8,9});distributeRoadPower(*w);int got=h->commodityCount[STUFF_LOVOLT];need(source->commodityCount[STUFF_LOVOLT]>=0&&got+source->commodityCount[STUFF_LOVOLT]<=100,"power created or negative source stock");return got;}
static int passengers(int end,bool river,int fare=1){auto w=new_barren_city(140);w->total_money=10000000;w->tech_level=MAX_TECH_LEVEL;w->buildConstruction(residenceLLConstructionGroup,{3,2});static_cast<Residence*>(w->map({3,2})->reportingConstruction)->local_population=80;w->buildConstruction(schoolConstructionGroup,{end,2});w->buildConstruction(busStopGroup,{5,7});w->buildConstruction(busStopGroup,{end,7});for(int x=5;x<=end;++x)w->buildConstruction(trackConstructionGroup,{x,8});for(auto p:{MapPoint(5,7),MapPoint(end,7)}){auto*f=static_cast<TransitFacility*>(w->map(p)->reportingConstruction);f->active=true;f->busy=100;}if(river)for(int x=1;x<139;++x)w->map({x,5})->setTerrain(GROUP_WATER);w->transit.fares[0]=fare;w->transit.update(*w,false);need(w->transit.connected[0]==2,"distance or fare removed physical route connection");return w->transit.passengers[0];}
static void negativeTreasury() {
  auto w = new_barren_city(50);
  w->total_money = -15000000;
  w->tech_level = 0;
  int expected = w->total_money;
  for(auto entry : {std::pair<ConstructionGroup*,MapPoint>{&warehouseConstructionGroup,{4,4}},
                    {&busStopGroup,{10,10}}, {&busTerminalGroup,{14,10}},
                    {&trackConstructionGroup,{10,11}}}) {
    expected -= entry.first->getCosts(*w);
    w->buildConstruction(*entry.first,entry.second);
    need(w->total_money == expected,"construction did not charge the negative treasury");
  }
  Message::ptr message;
  need(!metroTrackGroup.can_build(*w,message),"negative-balance policy bypassed technology");
  w->tech_level = MAX_TECH_LEVEL;
  expected -= metroTrackGroup.getCosts(*w);
  need(w->transit.place(*w,{10,11},false) && w->total_money == expected,
    "underground track could not charge a negative balance");
  need(!churchConstructionGroup.can_build(*w,message),"non-infrastructure cash check was removed");
}

static void congestedBusStops() {
  auto w = new_barren_city(60);
  w->total_money = 500000;
  w->tech_level = MAX_TECH_LEVEL;
  w->buildConstruction(residenceLLConstructionGroup,{5,4});
  auto* home = static_cast<Residence*>(w->map({5,4})->reportingConstruction);
  home->local_population = 250;
  w->buildConstruction(schoolConstructionGroup,{17,4});
  w->buildConstruction(busStopGroup,{5,7});
  w->buildConstruction(busTerminalGroup,{16,6});
  for(int x=5;x<=17;++x) w->buildConstruction(trackConstructionGroup,{x,8});
  auto* stop = static_cast<TransitFacility*>(w->map({5,7})->reportingConstruction);
  auto* terminal = static_cast<TransitFacility*>(w->map({16,6})->reportingConstruction);
  stop->active = terminal->active = true;
  stop->busy = terminal->busy = 100;
  w->transit.update(*w,false);
  need(stop->overloaded() && !terminal->overloaded(),"small-stop crowding not detected");
  need(stop->endpointTrips == 200 && terminal->endpointTrips == 200
    && w->transit.passengers[0] == 200,"route ignored the bottleneck at a small stop");
}

static void marketFreight() {
  auto w = new_barren_city(60);
  w->total_money = 500000;
  w->tech_level = 0;
  w->buildConstruction(warehouseConstructionGroup,{5,5});
  w->buildConstruction(marketConstructionGroup,{9,5});
  w->buildConstruction(residenceLLConstructionGroup,{13,5});
  auto* warehouse = w->map({5,5})->reportingConstruction;
  auto* market = w->map({9,5})->reportingConstruction;
  auto* home = w->map({13,5})->reportingConstruction;
  warehouse->commodityCount[STUFF_FOOD] = 10000;
  market->commodityCount[STUFF_LABOR] = 500;
  distributeWarehouseFreight(*w);
  need(warehouse->commodityCount[STUFF_FOOD] == 10000,"warehouse shipped across a disconnected network");
  need(w->freightDiagnostics.connected==0 && w->freightDiagnostics.byRoute[STUFF_FOOD]==0,"disconnected freight telemetry incorrect");
  for(int x=5;x<=10;++x)w->buildConstruction(trackConstructionGroup,{x,7});
  for(int day=0;day<12;++day) {
    distributeWarehouseFreight(*w);
    need(w->freightDiagnostics.connected==1 && w->freightDiagnostics.routeUsed[STUFF_FOOD]<=w->freightDiagnostics.routeCapacity[STUFF_FOOD],"freight capacity telemetry incorrect");
    market->update();
  }
  need(warehouse->commodityCount[STUFF_FOOD] < 10000
    && market->commodityCount[STUFF_FOOD] > 0 && home->commodityCount[STUFF_FOOD] > 0,
    "warehouse stock did not flow through a nearby market to housing");
  need(warehouse->commodityCount[STUFF_FOOD] + market->commodityCount[STUFF_FOOD]
    + home->commodityCount[STUFF_FOOD] == 10000,"market trade did not conserve stock");
}

static void dailyLabor() {
  auto w=new_barren_city(60);
  w->total_money=500000;
  w->tech_level=MAX_TECH_LEVEL;
  w->buildConstruction(marketConstructionGroup,{8,5});
  w->buildConstruction(busStopGroup,{12,5});
  auto* market=static_cast<Market*>(w->map({8,5})->reportingConstruction);
  auto* stop=static_cast<TransitFacility*>(w->map({12,5})->reportingConstruction);
  market->commodityCount[STUFF_LABOR]=market->labor+100;
  stop->commodityCount[STUFF_LABOR]=0;
  need(CityEvolution::dailyNeed(*stop,STUFF_LABOR)==2,"station daily labor requirement missing");
  const int initial=market->commodityCount[STUFF_LABOR];
  // Markets already have local partnerships, including a nearby bus stop.
  const auto saved=stop->commodityCount[STUFF_LABOR];
  distributeMarketLabor(*w);
  need(stop->commodityCount[STUFF_LABOR]==saved+2,"market did not prioritize bus staffing");
  need(market->commodityCount[STUFF_LABOR]+stop->commodityCount[STUFF_LABOR]==initial,"local labor not conserved");
  need(CityEvolution::laborReadiness(*w)==1000,"daily labor readiness incorrectly counts storage");
}
static void oreFreight() {
  auto w = new_barren_city(70);
  w->total_money = 500000;
  w->tech_level = MAX_TECH_LEVEL;
  w->map({3,3})->ore_reserve=MIN_ORE_RESERVE_FOR_MINE;
  w->buildConstruction(oremineConstructionGroup,{3,3});
  w->buildConstruction(warehouseConstructionGroup,{22,5});
  w->buildConstruction(marketConstructionGroup,{43,5});
  w->buildConstruction(potteryConstructionGroup,{56,5});
  for(int x=3;x<=44;++x) w->buildConstruction(trackConstructionGroup,{x,7});
  auto* mine=w->map({3,3})->construction;
  auto* store=w->map({22,5})->construction;
  auto* market=static_cast<Market*>(w->map({43,5})->construction);
  auto* pottery=w->map({56,5})->construction;
  mine->commodityCount[STUFF_ORE]=85000;
  market->commodityCount[STUFF_LABOR]=500;
  market->commodityRuleCount[STUFF_ORE].take=false;
  distributeWarehouseFreight(*w);
  need(store->commodityCount[STUFF_ORE]>0 && market->commodityCount[STUFF_ORE]==0,
       "warehouse did not collect ore or ignored the market receive rule");
  market->commodityRuleCount[STUFF_ORE].take=true;
  for(int day=0;day<12;++day) {
    distributeWarehouseFreight(*w);
    market->update();
  }
  need(pottery->commodityCount[STUFF_ORE]>0,"road warehouse and market did not supply the pottery");
  need(mine->commodityCount[STUFF_ORE]+store->commodityCount[STUFF_ORE]
       +market->commodityCount[STUFF_ORE]+pottery->commodityCount[STUFF_ORE]==85000,
       "warehouse freight did not conserve ore");
  w->bulldozeArea({34,7});
  int marketStock=market->commodityCount[STUFF_ORE];
  distributeWarehouseFreight(*w);
  need(market->commodityCount[STUFF_ORE]==marketStock,"freight crossed a severed track");
}

static void preview22Buildings() {
  auto w = new_barren_city(130);
  w->total_money = 10000000;
  w->tech_level = MAX_TECH_LEVEL;
  w->buildConstruction(warehouseConstructionGroup,{4,20});
  w->buildConstruction(largeWarehouseConstructionGroup,{103,20});
  w->buildConstruction(marketConstructionGroup,{10,20});
  for(int x=4;x<=105;++x) w->buildConstruction(trackConstructionGroup,{x,23});
  for(int x=4;x<=5;++x) w->buildConstruction(trackConstructionGroup,{x,22});
  auto* source = w->map({4,20})->construction;
  auto* destination = w->map({103,20})->construction;
  auto* market = w->map({10,20})->construction;
  source->commodityCount[STUFF_ORE] = 19000;
  distributeWarehouseFreight(*w);
  need(destination->commodityCount[STUFF_ORE]>0,"no long-distance warehouse relay");
  need(market->commodityCount[STUFF_ORE]>0,"local warehouse delivery needs a direct loading tile");
  need(source->commodityCount[STUFF_ORE]+destination->commodityCount[STUFF_ORE]
       +market->commodityCount[STUFF_ORE]==19000,"warehouse relay lost ore");
  w->bulldozeArea({50,23});
  const int delivered = destination->commodityCount[STUFF_ORE];
  distributeWarehouseFreight(*w);
  need(destination->commodityCount[STUFF_ORE]==delivered,"warehouse relay crossed a severed track");

  for(auto* group : {&computerFactoryConstructionGroup,&carFactoryConstructionGroup,&nuclearPowerConstructionGroup}) {
    w->buildConstruction(*group,{20+10*(group->group-GROUP_COMPUTER_FACTORY),35});
    auto* facility=w->map({20+10*(group->group-GROUP_COMPUTER_FACTORY),35})->construction;
    auto output=group->group==GROUP_NUCLEAR_POWER ? STUFF_HIVOLT : STUFF_GOODS;
    facility->update();
    need(facility->commodityCount[output]==0,"new industry operated without supplies");
    for(auto commodity : {STUFF_LABOR,STUFF_STEEL,STUFF_WATER,STUFF_LOVOLT})
      facility->commodityCount[commodity]=group->commodityRuleCount[commodity].maxload;
    facility->update();
    need(facility->commodityCount[output]>0,"supplied facility failed to produce");
  }
  w->buildConstruction(footballConstructionGroup,{60,40});
  auto* stadium=static_cast<Cricket*>(w->map({60,40})->construction);
  stadium->commodityCount[STUFF_LABOR]=CRICKET_LABOR;
  stadium->commodityCount[STUFF_GOODS]=CRICKET_GOODS;
  stadium->update();
  stadium->cover();
  need(stadium->active && (w->map({70,40})->flags & FLAG_CRICKET_COVER_CHECK),
       "football stadium did not provide sports coverage");

  const auto stop=TransitSystem::walkingArea(*w,{80,60},1,TransitSystem::BUS);
  const auto terminal=TransitSystem::walkingArea(*w,{80,60},2,TransitSystem::BUS);
  const int side=w->map.len();
  need(stop.count(68*side+88) && !stop.count(69*side+89),"bus stop catchment is not an eight-tile square");
  need(terminal.count(75*side+95) && !terminal.count(76*side+96),"terminal catchment is not a fourteen-tile square");
}

static void preview23CityPolicy() {
  auto w = new_barren_city(60);
  w->total_money = 500000;
  w->tech_level = MAX_TECH_LEVEL;
  w->evolution.taxReferendum = true;
  w->evolution.nextElection = w->total_time = 100;
  w->evolution.updateCity(*w);
  need(w->evolution.incomeTaxLimit==40 && !w->evolution.taxReferendum,"approved proposal did not raise the cap");
  w->money_rates.income_tax = 38;
  w->civic.taxCeiling = 40;
  w->transit.fares[0] = 8;
  w->evolution.taxReferendum = true;
  w->buildConstruction(cityParkGroup,{10,10});
  auto* park = static_cast<Parkland*>(w->map({10,10})->construction);
  park->setParkTile(4);
  w->map({10,11})->pollution = 50;
  park->update();
  need(w->map({10,11})->pollution==49,"city park did not clean nearby air");

  for(int y=20; y<24; ++y) {
    w->map({24,y})->setTerrain(GROUP_WATER);
    w->map({24,y})->flags |= FLAG_IS_RIVER;
  }
  w->buildConstruction(portConstructionGroup,{20,20});
  auto* port=static_cast<Port*>(w->map({20,20})->construction);
  port->commodityRuleCount[STUFF_ORE].give=true;
  port->commodityCount[STUFF_ORE]=5000;
  port->commodityCount[STUFF_LABOR]=1000;
  w->tradeRule[STUFF_ORE].give=false;
  port->update();
  need(port->commodityCount[STUFF_ORE]==5000,"port exported a closed commodity");
  w->tradeRule[STUFF_ORE].give=true;
  port->update();
  const auto quote=foreignTradeQuote(*w,STUFF_ORE);
  need(port->commodityCount[STUFF_ORE]==2500 && w->taxable.trade_ex==2500*quote/10000,
    "open export did not sell stock or account for the receipt");
  port->commodityRuleCount[STUFF_ORE].give=false;
  port->commodityRuleCount[STUFF_ORE].take=true;
  port->commodityCount[STUFF_ORE]=0;
  w->total_money = 379774;
  w->do_coal_survey();
  const int debt = w->total_money;
  need(debt == -620226, "coal survey did not charge the treasury");
  port->update();
  need(port->commodityCount[STUFF_ORE] == 0 && w->total_money == debt,
       "port did not skip an unaffordable import after the coal survey");

  w->total_money = 500000;
  const int cash = w->total_money;
  port->update();
  need(port->commodityCount[STUFF_ORE]==3000 && cash-w->total_money==11LL*3000*quote*w->money_rates.import_cost/100000,
    "imports did not charge above the base export price");

  const auto file = std::filesystem::temp_directory_path()/"city-evolution-network-policy.scn.gz";
  w->save(file);
  auto loaded=World::load(file);
  std::filesystem::remove(file);
  need(loaded->evolution.incomeTaxLimit==40 && loaded->evolution.taxReferendum &&
    loaded->money_rates.income_tax==38 && loaded->civic.taxCeiling==40 &&
    loaded->transit.fares[0]==8,"policy or fares lost on load");
  need(loaded->map({10,10})->construction->constructionGroup==&cityParkGroup,"park lost on load");
  loaded->evolution.approval=5;
  loaded->evolution.nextElection=loaded->total_time=200;
  loaded->evolution.updateCity(*loaded);
  need(loaded->evolution.incomeTaxLimit==30 && loaded->civic.taxCeiling==30 &&
    loaded->money_rates.income_tax==30,"low approval did not restore the base cap");
}

static void overheadPower() {
  auto w = new_barren_city(60);
  w->total_money = 10000000;
  w->tech_level = MAX_TECH_LEVEL;
  w->buildConstruction(coal_powerConstructionGroup,{4,10});
  w->buildConstruction(roadConstructionGroup,{9,10});
  w->map({10,10})->setTerrain(GROUP_WATER);
  w->buildConstruction(substationConstructionGroup,{12,10});
  for(int x=8; x<=11; ++x) w->buildConstruction(powerlineConstructionGroup,{x,10});
  need(w->map({9,10})->getGroup()==GROUP_ROAD && w->map({10,10})->is_water(),
       "overhead line replaced the road or water");
  auto* plant = w->map({4,10})->construction;
  auto* station = w->map({12,10})->construction;
  plant->commodityCount[STUFF_HIVOLT]=8000;
  distributeRoadPower(*w);
  const int reach = substationReach(*station);
  need(reach>0 && station->commodityCount[STUFF_HIVOLT]>0,"crossing did not carry power");
  w->bulldozeArea({9,10});
  plant->commodityCount[STUFF_HIVOLT]=8000;
  distributeRoadPower(*w);
  need(substationReach(*station)>0 && substationReach(*station)<reach,
       "a paved-road segment should give less coverage than a continuous wire");
  w->buildConstruction(powerlineConstructionGroup,{9,10});
  plant->commodityCount[STUFF_HIVOLT]=8000;
  distributeRoadPower(*w);
  need(substationReach(*station)==reach,"restoring the wire should extend coverage");
  const auto file=std::filesystem::temp_directory_path()/"ce-wire-crossing.scn.gz";
  w->save(file);
  auto loaded=World::load(file);
  std::filesystem::remove(file);
  need(loaded->overheadPowerLines==w->overheadPowerLines,"overhead crossings did not survive save");
  w->bulldozeArea({10,10});
  distributeRoadPower(*w);
  need(w->map({10,10})->is_water() && substationReach(*station)==0,
       "removing the wire changed the river or left stale grid coverage");
}

static void gridTradeAndHistory() {
  auto world = new_barren_city(60);
  world->total_money = 2000000;
  world->tech_level = MAX_TECH_LEVEL;
  for(int x = 20; x < 24; ++x) {
    world->map({x,24})->setTerrain(GROUP_WATER);
    world->map({x,24})->flags |= FLAG_IS_RIVER;
  }
  world->buildConstruction(portConstructionGroup,{20,20});
  world->buildConstruction(substationConstructionGroup,{26,20});
  world->buildConstruction(powerlineConstructionGroup,{24,20});
  world->buildConstruction(powerlineConstructionGroup,{25,20});
  const auto point = MapPoint(20,20);
  auto& port = *static_cast<Port*>(world->map(point)->construction);
  auto& order = port.commodityRuleCount[STUFF_HIVOLT];
  order.take = true;
  port.commodityCount[STUFF_LABOR] = PORT_LABOR;
  world->total_time = NUMOF_DAYS_IN_MONTH-1;
  port.update();
  need(port.commodityCount[STUFF_HIVOLT] == PORT_GRID_CAPACITY/2,
      "staffed port did not import grid power");
  need(port.tradeHistory.size() == 1 &&
      port.tradeHistory.front().imported[STUFF_HIVOLT] == PORT_GRID_CAPACITY/2,
      "port failed to record the completed month's trade");
  world->buildConstruction(warehouseConstructionGroup,{15,22});
  for(int x = 17; x <= 19; ++x) world->buildConstruction(roadConstructionGroup,{x,22});
  port.commodityRuleCount[STUFF_GOODS].take = true;
  port.commodityCount[STUFF_GOODS] = 300;
  distributeWarehouseFreight(*world);
  need(world->map({15,22})->construction->commodityCount[STUFF_GOODS] > 0,
      "warehouse could not pick up low-stock goods from an importing port");
  distributeRoadPower(*world);
  need(world->map({26,20})->construction->commodityCount[STUFF_HIVOLT] > 0,
      "imported port electricity did not enter the connected grid");

  world->buildConstruction(coal_powerConstructionGroup,{20,15});
  world->buildConstruction(powerlineConstructionGroup,{20,19});
  world->map({20,15})->construction->commodityCount[STUFF_HIVOLT] = 15000;
  order.take = false;
  order.give = true;
  port.commodityCount[STUFF_HIVOLT] = 0;
  distributeRoadPower(*world);
  const auto stocked = port.commodityCount[STUFF_HIVOLT];
  need(stocked >= PORT_GRID_CAPACITY/PORT_TRIGGER_RATE*2,
      "exporting port did not accept surplus power from the grid");
  port.commodityCount[STUFF_LABOR] = PORT_LABOR;
  ++world->total_time;
  port.update();
  need(port.currentTrade.exported[STUFF_HIVOLT] == stocked/2,
      "port did not record the grid electricity export");

  world->evolution.airportFare = 6;
  auto file = std::filesystem::temp_directory_path()/"ce-grid-trade.scn.gz";
  world->save(file);
  auto loaded = World::load(file);
  std::filesystem::remove(file);
  const auto& restored = *static_cast<Port*>(loaded->map(point)->construction);
  need(restored.tradeHistory.size() == 1 &&
      restored.tradeHistory.front().month == port.tradeHistory.front().month &&
      restored.tradeHistory.front().imports == port.tradeHistory.front().imports &&
      restored.tradeHistory.front().exportCents == port.tradeHistory.front().exportCents &&
      restored.tradeHistory.front().imported == port.tradeHistory.front().imported &&
      restored.tradeHistory.front().exported == port.tradeHistory.front().exported &&
      restored.currentTrade.exported[STUFF_HIVOLT] == stocked/2
      && restored.commodityRuleCount[STUFF_HIVOLT].give && loaded->evolution.airportFare == 6,
      "save lost a port order, trade history, or the airport fare");
}

int main(){try{initializeModules();gridTradeAndHistory();overheadPower();preview23CityPolicy();negativeTreasury();congestedBusStops();marketFreight();dailyLabor();oreFreight();preview22Buildings();int shortTrip=passengers(20,false),longTrip=passengers(100,false);need(shortTrip>longTrip&&longTrip>0,"long trips have no efficiency penalty");need(passengers(20,false,8)<shortTrip,"higher fares did not reduce demand");need(passengers(20,true)==0,"pedestrians walk through an uncrossed river");int near=electricity(13,false),far=electricity(113,false);need(near>far&&far>0,"distance losses missing");need(electricity(13,true)==0,"power crossed cut road");
 auto w=new_barren_city(60);w->total_money=10000000;w->tech_level=MAX_TECH_LEVEL;w->buildConstruction(busStopGroup,{10,9});w->buildConstruction(busStopGroup,{35,11});for(int x=10;x<=35;++x)w->buildConstruction(trackConstructionGroup,{x,10});w->transit.update(*w,false);need(w->transit.connected[0]==2&&w->transit.disconnected[0]==0&&w->transit.unstaffed[0]==2,"track link, opposite sides or staffing reported disconnected");need(w->transit.passengers[0]==0,"unstaffed route carries passengers");w->bulldozeArea({22,10});w->transit.update(*w,false);need(w->transit.connected[0]==0&&w->transit.disconnected[0]==2,"route remains connected across break");
 for(int value:{5,15,25}){w->civic.budget[0]=value;int days=0;for(int day=0;day<100;++day)days+=w->civic.funded(0,day,9);need(days==value,"granular funding not respected");}
 std::cout<<"PASS referenda, fare demand, park pollution, port restrictions and pricing, save/load, negative treasury placement, stop capacity, warehouse-to-market-to-home freight, opposite-side dirt-track stops, staffing vs connectivity, broken streets, distance power losses, energy conservation and 5/15/25 percent funding\n";
}catch(const std::exception&e){std::cerr<<e.what();return 1;}}
