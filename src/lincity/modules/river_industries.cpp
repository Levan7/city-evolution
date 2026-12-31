// SPDX-License-Identifier: GPL-2.0-or-later
#include "river_industries.hpp"

#include <algorithm>
#include <random>
#include <array>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

#include <libxml++/parsers/textreader.h>
#include <libxml/xmlwriter.h>

#include "city_business.hpp"
#include "port.hpp"
#include "lincity/civic_services.hpp"
#include "lincity/modules/residence.hpp"
#include "lincity/world.hpp"
#include "lincity-ng/Mps.hpp"
#include "util/xmlutil.hpp"
#include "util/gettextutil.hpp"
#include <fmt/format.h>

namespace {
struct Quantity {
  Commodity commodity = STUFF_COUNT;
  int amount = 0;
};
struct IndustrySpec {
  int group;
  const char* resource;
  const char* title;
  int size, cost, technology, range;
  std::array<Quantity, 5> inputs;
  std::array<Quantity, 2> outputs;
  int interval = 1;
};
constexpr IndustrySpec industries[] = {
  {GROUP_FISHERY, "FishingStation", "Fishing station", 2, 3400, 1, 0,
    {{{STUFF_LABOR, 22}}}, {{{STUFF_FOOD, 144}}}, 4},
  {GROUP_WOOD_FARM, "WoodFarm", "Wood farm", 3, 4800, 1, 0,
    {{{STUFF_LABOR, 18}, {STUFF_WATER, 12}}}, {{{STUFF_TIMBER, 200}}}, 10},
  {GROUP_SAWMILL, "LumberSawmill", "Sawmill", 2, 6000, 3, 0,
    {{{STUFF_LABOR, 12}, {STUFF_TIMBER, 16}}}, {{{STUFF_GOODS, 44}, {STUFF_WASTE, 1}}}},
  {GROUP_SOLAR_FARM, "UtilitySolarFarm", "Solar farm", 5, 76000, 42, 0,
    {{{STUFF_LABOR, 34}}}, {{{STUFF_HIVOLT, 7200}}}},
  {GROUP_GRID_BATTERY, "GridBattery", "Grid battery", 2, 21000, 40, 0,
    {}, {}},
  {GROUP_WASTE_ENERGY, "WasteEnergy", "Waste-to-energy plant", 3, 46000, 33, 0,
    {{{STUFF_LABOR, 28}, {STUFF_WASTE, 90}}}, {{{STUFF_HIVOLT, 1300}}}},
  {GROUP_EV_CHARGERS, "EVCharging", "EV charging station", 1, 7800, 52, 0,
    {{{STUFF_LABOR, 4}, {STUFF_LOVOLT, 90}}}, {}},
  {GROUP_DATA_CENTER, "DataCenter", "Data center", 3, 98000, 64, 0,
    {{{STUFF_LABOR, 38}, {STUFF_WATER, 90}, {STUFF_LOVOLT, 850}, {STUFF_COMPUTERS, 8}}},
    {{{STUFF_WASTE, 3}}}},
  {GROUP_DELIVERY_HUB, "DeliveryHub", "Local delivery hub", 1, 4000, 5, 8,
    {}, {}},
  {GROUP_HOSPITAL, "RegionalHospital", "Regional hospital", 3, 40000, 32, 19,
    {{{STUFF_LABOR, 48}, {STUFF_GOODS, 20}, {STUFF_WATER, 30}, {STUFF_LOVOLT, 110}}},
    {{{STUFF_WASTE, 5}}}},
  {GROUP_UNIVERSITY_CAMPUS, "UniversityCampus", "University campus", 4, 55000, 38, 0,
    {{{STUFF_LABOR, 48}, {STUFF_GOODS, 18}, {STUFF_WATER, 20}, {STUFF_LOVOLT, 100}}},
    {{{STUFF_WASTE, 3}}}},
  {GROUP_HOTEL, "CityHotel", "Hotel", 2, 14000, 15, 0,
    {{{STUFF_LABOR, 18}, {STUFF_FOOD, 14}, {STUFF_WATER, 18}, {STUFF_LOVOLT, 55}}},
    {{{STUFF_WASTE, 3}}}},
  {GROUP_CONVENTION_CENTER, "ConventionCenter", "Convention center", 4, 54000, 30, 0,
    {{{STUFF_LABOR, 32}, {STUFF_GOODS, 14}, {STUFF_WATER, 15}, {STUFF_LOVOLT, 110}}},
    {{{STUFF_WASTE, 3}}}},
  {GROUP_MUSEUM, "CityMuseum", "City museum", 3, 21500, 16, 0,
    {{{STUFF_LABOR, 16}, {STUFF_GOODS, 5}, {STUFF_LOVOLT, 35}}}, {{{STUFF_WASTE, 1}}}},
  {GROUP_VINEYARD, "CityVineyard", "Vineyard", 3, 5600, 2, 0,
    {{{STUFF_LABOR, 20}, {STUFF_WATER, 16}}}, {{{STUFF_GRAPES, 112}}}, 7},
  {GROUP_WINERY, "CityWinery", "Winery", 2, 9500, 5, 0,
    {{{STUFF_LABOR, 15}, {STUFF_GRAPES, 14}, {STUFF_WATER, 6}}},
    {{{STUFF_WINE, 10}, {STUFF_WASTE, 1}}}},
  {GROUP_SPARKLING_CELLAR, "SparklingCellar", "Sparkling wine cellar", 2, 18000, 15, 0,
    {{{STUFF_LABOR, 22}, {STUFF_WINE, 20}, {STUFF_GOODS, 4}, {STUFF_LOVOLT, 22}}},
    {{{STUFF_SPARKLING, 16}, {STUFF_WASTE, 2}}}, 3},
  {GROUP_DISTILLERY, "CityDistillery", "Distillery", 2, 12600, 8, 0,
    {{{STUFF_LABOR, 18}, {STUFF_GRAPES, 12}, {STUFF_WATER, 10}, {STUFF_LOVOLT, 24}}},
    {{{STUFF_SPIRITS, 8}, {STUFF_WASTE, 2}}}},
  {GROUP_GOLD_MINE, "GoldMine", "Gold mine", 2, 11000, 2, 0,
    {{{STUFF_LABOR, 26}, {STUFF_WATER, 8}}}, {{{STUFF_GOLD, 8}, {STUFF_WASTE, 2}}}},
  {GROUP_OIL_WELL, "OilWell", "Oil well", 2, 19000, GROUP_PORT_TECH * 100 / MAX_TECH_LEVEL + 5, 0,
    {{{STUFF_LABOR, 25}, {STUFF_LOVOLT, 85}}}, {{{STUFF_CRUDE_OIL, 36}}}},
  {GROUP_OIL_REFINERY, "OilRefinery", "Oil refinery", 3, 54000, GROUP_PORT_TECH * 100 / MAX_TECH_LEVEL + 9, 0,
    {{{STUFF_LABOR, 64}, {STUFF_CRUDE_OIL, 32}, {STUFF_WATER, 28}, {STUFF_LOVOLT, 160}}},
    {{{STUFF_GOODS, 100}, {STUFF_REFINERY_GAS, 24}}}},
  {GROUP_JEWELRY, "JewelryShop", "Jewelry shop", 2, 8500, 3, 0,
    {{{STUFF_LABOR, 18}, {STUFF_GOLD, 6}}}, {{{STUFF_GOODS, 40}}}},
  {GROUP_SKI_RESORT, "SkiResort", "Ski resort", 4, 46000, 25, 0,
    {{{STUFF_LABOR, 32}, {STUFF_GOODS, 8}, {STUFF_WATER, 32}, {STUFF_LOVOLT, 100}}},
    {{{STUFF_WASTE, 4}}}},
  {GROUP_GOLF_COURSE, "GolfCourse", "Golf course", 4, 29000, 18, 0,
    {{{STUFF_LABOR, 20}, {STUFF_GOODS, 4}, {STUFF_WATER, 50}, {STUFF_LOVOLT, 25}}},
    {{{STUFF_WASTE, 2}}}},
  {GROUP_CONCERT_HALL, "ConcertHall", "Concert hall", 3, 38000, 22, 0,
    {{{STUFF_LABOR, 26}, {STUFF_GOODS, 10}, {STUFF_WATER, 12}, {STUFF_LOVOLT, 75}}},
    {{{STUFF_WASTE, 3}}}},
  {GROUP_LAKE_RESORT, "LakeResort", "Lake resort", 3, 25000, 12, 0,
    {{{STUFF_LABOR,22},{STUFF_FOOD,12},{STUFF_WATER,24},{STUFF_GOODS,4},{STUFF_LOVOLT,45}}},
    {{{STUFF_WASTE,3}}}},
};

// Group numbers are persisted. IDs between jewelry and skiing are other modules.
constexpr const IndustrySpec& specFor(int group) {
  for(const auto& spec:industries) if(spec.group==group) return spec;
  throw std::out_of_range("Unknown regional industry");
}
static_assert([] {
  for(const auto& spec : industries)
    if(specFor(spec.group).group != spec.group) return false;
  return true;
}());

int venueReceipts(int group, const World& world) {
  const int demand = world.evolution.visitorDemand;
  const int season = CityEvolution::seasonAt(world.total_time);
  switch(group) {
    case GROUP_SKI_RESORT: return (season == 0 ? 55 : 25) + demand;
    case GROUP_GOLF_COURSE: return (season == 2 ? 38 : 18) + demand;
    case GROUP_CONCERT_HALL: return 30 + demand;
    case GROUP_LAKE_RESORT: return (season==2?45:22)+demand;
    case GROUP_HOTEL: return 26 + 3*demand;
    case GROUP_CONVENTION_CENTER: return 35 + demand;
    case GROUP_MUSEUM: return 20;
    default: return 0;
  }
}

class RiverIndustryGroup : public ConstructionGroup {
public:
  explicit RiverIndustryGroup(const IndustrySpec& spec)
    : ConstructionGroup(spec.title, spec.title, false, spec.group, spec.size, blue(20),
        0, spec.cost / 5, 12, spec.cost, spec.technology * MAX_TECH_LEVEL / 100, spec.range) {
    for(auto item : spec.inputs)
      if(item.amount) commodityRuleCount[item.commodity] = {item.amount * 30, true, false};
    for(auto item : spec.outputs)
      if(item.amount) commodityRuleCount[item.commodity] = {item.amount * 12, false, true};
    if(group == GROUP_GRID_BATTERY)
      commodityRuleCount[STUFF_HIVOLT] = {batteryRate, false, false};
  }
  Construction* createConstruction(World& world) override { return new RiverIndustry(world, this); }
  bool can_build(const World& world, Message::ptr& message) const override {
    if(!ConstructionGroup::can_build(world, message)) return false;
    if(group == GROUP_HOSPITAL && !world.stats.groupCount[GROUP_HEALTH]) {
      message = CityRequirementMessage::create("A regional hospital requires a health centre.");
      return false;
    }
    if(group == GROUP_UNIVERSITY_CAMPUS && !world.stats.groupCount[GROUP_UNIVERSITY]) {
      message = CityRequirementMessage::create("Build a university before opening an advanced campus.");
      return false;
    }
    return true;
  }
  bool can_build_here(const World& world, MapPoint point, Message::ptr& message) const override {
    if(!ConstructionGroup::can_build_here(world, point, message)) return false;
    if(isDepositIndustry(group)) {
      if(!depositSurveyDone(world, group)) {
        message = CityRequirementMessage::create("Survey the city to find deposits before building here.");
        return false;
      }
      if(!hasResourceDeposit(world, point, group)) {
        message = CityRequirementMessage::create("Place the top corner on a highlighted deposit.");
        return false;
      }
    }
    if(group == GROUP_LAKE_RESORT) {
      for(int i=0;i<size;++i) for(auto p:{point.e(i).n(),point.e(i).s(size),point.s(i).w(),point.s(i).e(size)})
        if(world.map.is_visible(p) && world.map(p)->is_water()) return true;
      message=CityRequirementMessage::create("Build the lake resort beside water.");
      return false;
    }
    if(group != GROUP_FISHERY || touchesNavigableWater(world, point, size)) return true;
    message = CityRequirementMessage::create("Place the fishing station beside a navigable river or coast.");
    return false;
  }
};

int nearbyDrivers(const Construction& building) {
  int drivers = 0;
  std::unordered_set<MapPoint> streets;
  std::unordered_set<const Construction*> homes;
  std::queue<std::pair<MapPoint, int>> pending;
  const auto& world = building.world;
  auto enqueue = [&](MapPoint point, int distance) {
    if(!world.map.is_visible(point) || floodDisrupts(world, point)) return;
    const auto* tile = world.map(point);
    if(tile->getTransportGroup() == GROUP_ROAD && tile->reportingConstruction &&
       !tile->reportingConstruction->isDead() && streets.insert(point).second)
      pending.emplace(point, distance);
  };
  const auto origin = building.point;
  for(auto tile : {origin.e(), origin.n(), origin.w(), origin.s()}) enqueue(tile, 1);
  while(!pending.empty()) {
    const auto [point, distance] = pending.front();
    pending.pop();
    for(auto tile : {point.e(), point.n(), point.w(), point.s()}) {
      if(!world.map.is_visible(tile)) continue;
      const auto* neighbor = world.map(tile)->reportingConstruction;
      if(neighbor && GROUP_IS_RESIDENCE(neighbor->constructionGroup->group) &&
         !neighbor->isDead() && !(neighbor->flags & FLAG_EVACUATE) && homes.insert(neighbor).second)
        drivers += static_cast<const Residence*>(neighbor)->local_population;
      if(distance < 9) enqueue(tile, distance + 1);
    }
  }
  return drivers;
}

bool hasStreet(const Construction& building, bool paved = false) {
  return std::any_of(building.neighbors.begin(), building.neighbors.end(), [paved](const auto* neighbor) {
    if(neighbor->isDead()) return false;
    const int group = neighbor->constructionGroup->group;
    return group == GROUP_ROAD || group == GROUP_ROAD_BRIDGE ||
      (!paved && (neighbor->flags & FLAG_IS_TRANSPORT));
  });
}

int dailyOutput(const World& world, const IndustrySpec& spec, Quantity item) {
  if(spec.group == GROUP_SOLAR_FARM) return item.amount * world.evolution.solarPercent() / 100;
  if(spec.group == GROUP_FISHERY && regionalEvent(world, world.total_time) == 2)
    return item.amount * 3 / 4;
  return item.amount;
}
}

bool isDepositIndustry(int group) {
  return group == GROUP_GOLD_MINE || group == GROUP_OIL_WELL;
}

bool depositSurveyDone(const World& world, int group) {
  return group == GROUP_GOLD_MINE ? world.goldSurveyDone : world.oilSurveyDone;
}

int depositSurveyCost(int group) {
  return group == GROUP_GOLD_MINE ? 3500 : 9500;
}

bool hasResourceDeposit(const World& world, MapPoint point, int group) {
  const auto& tile = *world.map(point);
  return group == GROUP_GOLD_MINE ? tile.goldDeposit : tile.oilDeposit;
}

void surveyDeposit(World& world, int group) {
  if(!isDepositIndustry(group) || depositSurveyDone(world, group)) return;
  const auto* spec = ConstructionGroup::getConstructionGroup(group);
  const int cost = depositSurveyCost(group);
  if(!spec || world.tech_level < spec->tech || world.total_money < cost) return;
  world.expense(cost, world.stats.expenses.coalSurvey, false);
  (group == GROUP_GOLD_MINE ? world.goldSurveyDone : world.oilSurveyDone) = true;
}

void generateMineralDeposits(World& world) {
  const int side = world.map.len();
  std::vector<MapPoint> sites;
  uint32_t seed = side;
  for(int y = 1; y + 2 < side; ++y)
    for(int x = 1; x + 2 < side; ++x) {
      const MapPoint p(x, y);
      seed = seed * 31u + uint32_t(world.map(p)->ground.altitude);
      if(world.map(p)->is_bare() && world.map(p.e())->is_bare() &&
         world.map(p.s())->is_bare() && world.map(p.e().s())->is_bare())
        sites.push_back(p);
    }
  std::mt19937 random(seed);
  std::shuffle(sites.begin(), sites.end(), random);
  int goldSites = std::max(2, side * side * 4 / 10000);
  int oilSites = std::max(2, side * side * 3 / 10000);
  std::vector<MapPoint> used;
  for(auto p : sites) {
    if(!goldSites && !oilSites) break;
    if(std::any_of(used.begin(), used.end(), [p](MapPoint other) {
      return std::max(std::abs(p.x - other.x), std::abs(p.y - other.y)) < 6;
    })) continue;
    auto& tile = *world.map(p);
    if(goldSites && (goldSites >= oilSites || !oilSites)) {
      tile.goldDeposit = true;
      --goldSites;
    } else {
      tile.oilDeposit = true;
      --oilSites;
    }
    used.push_back(p);
  }
}

void registerRiverIndustries(bool resources) {
  static std::vector<RiverIndustryGroup> groups = [] {
    std::vector<RiverIndustryGroup> result;
    result.reserve(std::size(industries));
    for(const auto& spec : industries)
      if(spec.group != GROUP_DELIVERY_HUB) result.emplace_back(spec);
    return result;
  }();
  for(auto& group : groups) {
    if(resources) ConstructionGroup::addResourceID(specFor(group.group).resource, &group);
    else ConstructionGroup::addConstructionGroup(&group);
  }
}

std::vector<MapPoint> shorelineWater(const World& world, MapPoint p, int size) {
  std::vector<MapPoint> result;
  for(int i = 0; i < size; ++i) {
    for(MapPoint tile : {p.e(size).s(i), p.w().s(i), p.s(size).e(i), p.n().e(i)}) {
      if(world.map.is_visible(tile) && world.map(tile)->is_river())
        result.push_back(tile);
    }
  }
  return result;
}

bool touchesNavigableWater(const World& world, MapPoint point, int size) {
  return !shorelineWater(world, point, size).empty();
}

bool openBoatWater(const World& world, MapPoint p) {
  return world.map.is_visible(p) && world.map(p)->is_river() &&
    world.map(p)->is_water() && !world.map(p)->is_transport();
}

bool coastalOpening(const World& world, MapPoint p) {
  const int edge=world.map.len()-2;
  // A genuinely wide water exit, not a one-tile inland river outlet.
  if(p.y==1 || p.y==edge) {
    if(openBoatWater(world,p) && openBoatWater(world,p.w()) &&
      openBoatWater(world,p.e()) && openBoatWater(world,p.w(2)) &&
      openBoatWater(world,p.e(2))) return true;
  }
  if(p.x==1 || p.x==edge) {
    if(openBoatWater(world,p) && openBoatWater(world,p.n()) &&
      openBoatWater(world,p.s()) && openBoatWater(world,p.n(2)) &&
      openBoatWater(world,p.s(2))) return true;
  }
  return false;
}

std::vector<MapPoint> waterRoute(const World& world, MapPoint start, MapPoint goal, int maxDistance, bool openOnly) {
  const auto navigable=[&](MapPoint p) {
    return openOnly ? openBoatWater(world,p) : world.map.is_visible(p) && world.map(p)->is_river();
  };
  if(!navigable(start)) return {};
  const bool findFurthest = goal == MapPoint(-1,-1);
  std::unordered_map<MapPoint, MapPoint> previous{{start, start}};
  std::queue<std::pair<MapPoint, int>> pending;
  pending.emplace(start, 0);
  MapPoint end = start;
  while(!pending.empty()) {
    const auto [p, distance] = pending.front();
    pending.pop();
    end = p;
    if(p == goal) break;
    if(distance >= maxDistance) continue;
    for(auto next : {p.n(), p.e(), p.s(), p.w()})
      if(navigable(next) && world.map(next)->relief==world.map(p)->relief &&
        previous.emplace(next, p).second) pending.emplace(next, distance + 1);
  }
  if(!findFurthest && end != goal) return {};
  std::vector<MapPoint> route;
  for(auto tile = end; tile != start; tile = previous.at(tile)) route.push_back(tile);
  route.push_back(start);
  std::reverse(route.begin(), route.end());
  return route;
}

std::vector<MapPoint> coastalWaterRoute(const World& world, MapPoint start) {
  if(!openBoatWater(world,start)) return {};
  std::unordered_map<MapPoint,MapPoint> previous{{start,start}};
  std::queue<MapPoint> pending;
  pending.push(start);
  while(!pending.empty()) {
    const auto p=pending.front();
    pending.pop();
    if(p!=start && coastalOpening(world,p)) {
      std::vector<MapPoint> route;
      for(auto tile=p;tile!=start;tile=previous.at(tile)) route.push_back(tile);
      route.push_back(start);
      std::reverse(route.begin(),route.end());
      return route;
    }
    for(auto next : {p.n(),p.e(),p.s(),p.w()})
      if(openBoatWater(world,next) && world.map(next)->relief==world.map(p)->relief &&
        previous.emplace(next,p).second)
        pending.push(next);
  }
  return {};
}

RiverIndustry::RiverIndustry(World& world, ConstructionGroup* group) : Construction(world) {
  constructionGroup = group;
  initialize_commodities();
  const auto& spec = specFor(group->group);
  for(auto item : spec.inputs)
    if(item.amount) commodityMaxCons[item.commodity] = item.amount * NUMOF_DAYS_IN_MONTH / spec.interval;
  for(auto item : spec.outputs)
    if(item.amount) commodityMaxProd[item.commodity] = item.amount * NUMOF_DAYS_IN_MONTH / spec.interval;
}

void RiverIndustry::place(MapPoint position) {
  Construction::place(position);
  if(constructionGroup->group != GROUP_FISHERY) return;
  const int size = constructionGroup->size;
  int right = 0, left = 0;
  for(auto water : shorelineWater(world, position, size)) {
    if(water.x >= position.x + size || water.y < position.y) ++right;
    else ++left;
  }
  frameIt->frame = left > right ? 1 : 0;
}

std::string RiverIndustry::status() const {
  if(constructionGroup->group == GROUP_GRID_BATTERY) {
    if(operating) return N_("Discharging into the grid");
    return reserve == batteryCapacity ? N_("Fully charged") : N_("Waiting for surplus grid power");
  }
  int drivers = 0;
  const auto reason = operatingBlocker(drivers);
  if(!reason.empty()) return reason;
  if(specFor(constructionGroup->group).interval > 1) return N_("Ready for the next batch");
  return operating ? N_("Operating") : N_("Ready to operate");
}

int RiverIndustry::batchNeed(Commodity requested) const {
  for(auto item : specFor(constructionGroup->group).inputs)
    if(item.commodity==requested && item.amount)
      return item.amount + (requested==STUFF_WATER && regionalEvent(world,world.total_time)==1 ? item.amount/2 : 0);
  return 0;
}

std::string RiverIndustry::operatingBlocker(int& drivers) const {
  const int group = constructionGroup->group;
  const auto& spec = specFor(group);
  const auto& rules = constructionGroup->commodityRuleCount;
  const int day = world.total_time;
  for(int y = 0; y < spec.size; ++y)
    for(int x = 0; x < spec.size; ++x)
      if(floodDisrupts(world, point.e(x).s(y))) return N_("Flooded site");
  if(isDepositIndustry(group) && !hasResourceDeposit(world, point, group))
    return N_("No deposit at this site");
  if(group == GROUP_FISHERY && !touchesNavigableWater(world, point, spec.size))
    return N_("Needs a navigable shoreline");
  if(!hasStreet(*this, group == GROUP_EV_CHARGERS))
    return group == GROUP_EV_CHARGERS ? N_("Connect to a paved road") : N_("Connect to a road or rail");
  if(group == GROUP_SOLAR_FARM && world.evolution.solarPercent() == 0) return N_("Waiting for sunlight");
  if(group == GROUP_FISHERY && world.map(point)->pollution > 350)
    return N_("Shore too polluted for fishing");
  if((group == GROUP_HOSPITAL || group == GROUP_UNIVERSITY_CAMPUS) && world.total_money < -1999999900)
    return N_("City credit limit reached");
  if(group == GROUP_HOSPITAL && !world.civic.funded(CivicServices::HEALTH, day, point.x + point.y))
    return N_("Needs health funding");
  if(group == GROUP_UNIVERSITY_CAMPUS && !world.civic.funded(CivicServices::EDUCATION, day, point.x + point.y))
    return N_("Needs education funding");
  if(group == GROUP_HOTEL && !world.evolution.visitorDemand) return N_("Waiting for visitors");
  if(group == GROUP_EV_CHARGERS) {
    drivers = nearbyDrivers(*this);
    if(!drivers) return N_("No residents connected by nearby paved roads");
  }
  for(auto item : spec.inputs) {
    if(!item.amount) continue;
    const int needed = batchNeed(item.commodity);
    if(commodityCount[item.commodity] < needed) return fmt::format(_("Needs {} ({}/{})"), _(commodityName(item.commodity)),
      commodityCount[item.commodity], needed);
  }
  for(auto item : spec.outputs) {
    if(item.commodity == STUFF_REFINERY_GAS) continue;
    if(item.amount && commodityCount[item.commodity] > rules[item.commodity].maxload - dailyOutput(world, spec, item))
      return fmt::format(_("{} output needs storage space"), _(commodityName(item.commodity)));
  }
  return {};
}

void RiverIndustry::update() {
  if(world.total_time % NUMOF_DAYS_IN_MONTH == NUMOF_DAYS_IN_MONTH - 1) {
    busy = workingDays;
    workingDays = 0;
    reset_prod_counters();
  }
  const int group = constructionGroup->group;
  if(group == GROUP_GRID_BATTERY) return;
  int drivers = 0;
  operating = operatingBlocker(drivers).empty();
  if(!operating) return;

  const auto& spec = specFor(group);
  const auto& rules = constructionGroup->commodityRuleCount;
  const int day = world.total_time;
  if((day + point.x + point.y) % spec.interval != 0) return;
  for(auto item : spec.inputs) {
    if(!item.amount) continue;
    if(item.commodity == STUFF_WATER && regionalEvent(world, day) == 1) item.amount += item.amount / 2;
    consumeStuff(item.commodity, item.amount);
  }
  for(auto item : spec.outputs)
    if(item.amount) {
      const int output = std::min(dailyOutput(world, spec, item), rules[item.commodity].maxload - commodityCount[item.commodity]);
      if(output > 0) produceStuff(item.commodity, output);
    }
  if(group == GROUP_OIL_REFINERY || group == GROUP_OIL_WELL || group == GROUP_GOLD_MINE)
    world.map(point)->pollution += group == GROUP_OIL_REFINERY ? 5 : 2;

  ++workingDays;
  if(group == GROUP_DATA_CENTER || group == GROUP_UNIVERSITY_CAMPUS)
    world.tech_level = std::min(MAX_TECH_LEVEL, world.tech_level + (group == GROUP_DATA_CENTER ? 6 : 9));
  if(group == GROUP_WASTE_ENERGY && day % 8 == 0) ++world.map(point)->pollution;
  if(group == GROUP_HOSPITAL) {
    world.expense(world.civic.cost(CivicServices::HEALTH, 34, day, point.x + point.y), world.stats.expenses.health);
    for(int y = point.y - spec.range; y <= point.y + spec.range; ++y)
      for(int x = point.x - spec.range; x <= point.x + spec.range; ++x)
        if(world.map.is_visible({x,y})) world.map({x,y})->flags |= FLAG_HEALTH_COVER_CHECK;
  }
  if(group == GROUP_UNIVERSITY_CAMPUS)
    world.expense(world.civic.cost(CivicServices::EDUCATION, 32, day, point.x + point.y), world.stats.expenses.university);
  const int receipts = group == GROUP_DATA_CENTER ? 48 :
    group == GROUP_EV_CHARGERS ? 8 + std::min(32, drivers / 12) : venueReceipts(group, world);
  if(receipts) world.income(receipts, world.stats.income.service_revenue);
}

void RiverIndustry::report(Mps& mps, bool production) const {
  mps.add_s(constructionGroup->name);
  if(constructionGroup->group == GROUP_GRID_BATTERY) {
    mps.add_s(status());
    mps.add_sd(N_("Stored high voltage"), reserve);
    mps.add_sd(N_("Storage capacity"), batteryCapacity);
    mps.add_sd(N_("Daily transfer limit"), batteryRate);
    mps.add_s(N_("Charges after city demand"));
    mps.add_s(N_("Discharges into local shortages"));
    return;
  }
  mps.add_s(status());
  if(isDepositIndustry(constructionGroup->group))
    mps.add_s(N_("Permanent deposit"));
  if(const int receipts = venueReceipts(constructionGroup->group, world)) {
    mps.add_sd(N_("Visitor demand"), world.evolution.visitorDemand);
    mps.add_sd(N_("Service revenue/day"), operating ? receipts : 0);
  }
  mps.add_sd(N_("Batches last month"), busy);
  list_commodities(mps, production);
}

void RiverIndustry::save(xmlTextWriterPtr writer) const {
  Construction::save(writer);
  xmlTextWriterWriteElement(writer, (xmlStr)"batches", xmlFormat<int>(workingDays));
  xmlTextWriterWriteElement(writer, (xmlStr)"previous_batches", xmlFormat<int>(busy));
  xmlTextWriterWriteElement(writer, (xmlStr)"stored_energy", xmlFormat<int>(reserve));
}

bool RiverIndustry::loadMember(xmlpp::TextReader& reader, unsigned int version) {
  const auto name = reader.get_name();
  if(name == "batches") workingDays = std::clamp(xmlParse<int>(reader.read_inner_xml()), 0, 100);
  else if(name == "previous_batches") busy = std::clamp(xmlParse<int>(reader.read_inner_xml()), 0, 100);
  else if(name == "stored_energy") reserve = std::clamp(xmlParse<int>(reader.read_inner_xml()), 0, batteryCapacity);
  else return Construction::loadMember(reader, version);
  return true;
}
