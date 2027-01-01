// SPDX-License-Identifier: GPL-2.0-or-later
#include "freight.hpp"
#include "modules/river_industries.hpp"

#include "world.hpp"
#include "transport.hpp"
#include "city_evolution.hpp"
#include "modules/all_modules.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <queue>
#include <set>
#include <tuple>

namespace {
constexpr auto& cargo = freightCommodities;

bool rail(int group) { return group == GROUP_RAIL || group == GROUP_RAIL_BRIDGE; }

bool available(const World& world, const Construction& building) {
  return !building.isDead() && !(building.flags & FLAG_EVACUATE)
    && !world.civic.burningAt(building.point.y * world.map.len() + building.point.x);
}

template<class Visit>
void perimeter(MapPoint p, int size, Visit visit) {
  for(int i=0; i<size; ++i) {
    visit(p.n().e(i));
    visit(p.w().s(i));
    visit(p.s(size).e(i));
    visit(p.e(size).s(i));
  }
}
}

void distributeWarehouseFreight(World& world) {
  auto& report=world.freightDiagnostics;
  report=FreightDiagnostics{};
  report.day=world.total_time;
  if(!world.stats.groupCount[GROUP_WAREHOUSE] && !world.stats.groupCount[GROUP_LARGE_WAREHOUSE] &&
     !world.stats.groupCount[GROUP_DELIVERY_HUB]) return;
  const int side = world.map.len();
  auto index = [side](MapPoint p) { return p.y * side + p.x; };
  auto at = [&world](MapPoint p) -> Construction* {
    return world.map.is_visible(p) ? world.map(p)->reportingConstruction : nullptr;
  };
  // A tile has one daily budget per commodity shared by all warehouse deliveries.
  std::map<int,std::array<int,std::size(cargo)>> used;
  for(auto* building : world.map.constructions) {
    if(!isWarehouseGroup(building->constructionGroup->group) || !available(world,*building))
      continue;
    auto* warehouse = static_cast<CityBusiness*>(building);
    ++report.warehouses;
    warehouse->freightSurveyed = false;
    warehouse->freightHasBuyer = false;

    struct Link { Construction* tile; int previous, distance; };
    std::map<int,Link> network;
    std::vector<std::pair<Construction*,int>> endpoints;
    std::set<int> seen;
    std::queue<int> pending;
    const int radius = warehouse->constructionGroup->range;
    const int reach = warehouse->constructionGroup->group == GROUP_LARGE_WAREHOUSE ? 96 :
      warehouse->constructionGroup->group == GROUP_DELIVERY_HUB ? 16 : WarehouseFreightRange;
    auto enqueue = [&](MapPoint p, int previous, int distance, Construction* prior) {
      auto* tile = at(p);
      if(!tile || !(tile->flags & FLAG_IS_TRANSPORT) || tile->isDead() || floodDisrupts(world, p) ||
         (prior && rail(tile->constructionGroup->group) != rail(prior->constructionGroup->group))) return;
      const int id = index(p);
      if(network.emplace(id,Link{tile,previous,distance}).second) pending.push(id);
    };
    perimeter(warehouse->point,warehouse->constructionGroup->size,
      [&](MapPoint p){ enqueue(p,-1,1,nullptr); });
    if(pending.empty()) continue;
    warehouse->freightSurveyed = true;
    ++report.connected;
    while(!pending.empty()) {
      const int id = pending.front(); pending.pop();
      const auto& link = network.at(id);
      MapPoint p(id%side,id/side);
      for(auto next : {p.n(),p.e(),p.s(),p.w()}) {
        auto* endpoint = at(next);
        if(!endpoint) continue;
        if(endpoint->flags & FLAG_IS_TRANSPORT) {
          enqueue(next,id,link.distance+1,link.tile);
          continue;
        }
        if(endpoint == warehouse || !available(world,*endpoint)) continue;
        if(link.distance > reach && !isWarehouseGroup(endpoint->constructionGroup->group)) continue;
        if(seen.insert(index(endpoint->point)).second) endpoints.emplace_back(endpoint,id);
      }
    }

    // Local cart delivery uses the service square. Longer transfers use road or rail.
    const auto origin = warehouse->point;
    const int size = warehouse->constructionGroup->size;
    for(int y=std::max(1,origin.y-radius); y<std::min(side-1,origin.y+size+radius); ++y)
      for(int x=std::max(1,origin.x-radius); x<std::min(side-1,origin.x+size+radius); ++x) {
        auto* endpoint = at({x,y});
        if(!endpoint || endpoint == warehouse || endpoint->flags & FLAG_IS_TRANSPORT ||
           isWarehouseGroup(endpoint->constructionGroup->group) || !available(world,*endpoint)) continue;
        if(seen.insert(index(endpoint->point)).second) endpoints.emplace_back(endpoint,-1);
      }

    // Local pickup remains possible when a narrow access track is saturated.
    auto inLocalRange = [&](const Construction& endpoint) {
      const int x = endpoint.point.x, y = endpoint.point.y;
      const int edge = endpoint.constructionGroup->size;
      return x < origin.x+size+radius && x+edge > origin.x-radius &&
             y < origin.y+size+radius && y+edge > origin.y-radius;
    };

    // Give local businesses and markets first use of shared route capacity.
    std::stable_partition(endpoints.begin(), endpoints.end(), [](const auto& entry) {
      return entry.first->constructionGroup->group != GROUP_PORT;
    });

    auto transfer = [&](Construction& from, Construction& to, int route, size_t i, int requested) {
      const auto stuff = cargo[i];
      if(!from.localTradeRule(stuff).give || !to.localTradeRule(stuff).take) return;
      int amount = std::min({requested,from.commodityCount[stuff],
        to.localTradeRule(stuff).maxload-to.commodityCount[stuff]});
      if(route < 0) amount = std::min(amount, 40);
      for(int id=route; amount>0 && id>=0; id=network.at(id).previous) {
        const auto& tile = *network.at(id).tile;
        const int capacity = tile.localTradeRule(stuff).maxload / TRANSPORT_RATE;
        amount = std::min(amount,capacity-used[id][i]);
      }
      if(amount<=0 && route>=0) {
        const auto& endpoint = &from==warehouse ? to : from;
        if(!isWarehouseGroup(endpoint.constructionGroup->group) && inLocalRange(endpoint)) {
          route = -1;
          amount = std::min({requested,from.commodityCount[stuff],
            to.localTradeRule(stuff).maxload-to.commodityCount[stuff],40});
        }
      }
      if(amount<=0) return;
      for(int id=route; id>=0; id=network.at(id).previous) used[id][i] += amount;
      (route<0?report.byCart:report.byRoute)[stuff]+=amount;
      from.commodityCount[stuff] -= amount;
      to.commodityCount[stuff] += amount;
      if(to.constructionGroup->group != GROUP_MARKET && !isWarehouseGroup(to.constructionGroup->group)) {
        if(stuff==STUFF_GOODS) world.taxable.goods += amount;
        if(stuff==STUFF_COAL) world.taxable.coal += amount;
      }
    };

    for(size_t i=0;i<std::size(cargo);++i) {
      auto stuff = cargo[i];
      if(!warehouse->localTradeRule(stuff).maxload) continue;
      // Start with farms whose storage is closest to capacity.
      if(stuff == STUFF_FOOD)
        std::stable_sort(endpoints.begin(),endpoints.end(),[](const auto& a,const auto& b) {
          auto priority = [](const Construction* building) {
            if(building->constructionGroup->group == GROUP_PORT) return -1;
            if(building->constructionGroup->group != GROUP_ORGANIC_FARM) return 0;
            return 1 + 100 * building->commodityCount[STUFF_FOOD] /
              building->constructionGroup->commodityRuleCount[STUFF_FOOD].maxload;
          };
          return priority(a.first)>priority(b.first);
        });
      for(auto [source,route] : endpoints) {
        const auto& supply = source->localTradeRule(stuff);
        const int group = source->constructionGroup->group;
        if(group == GROUP_MARKET || isWarehouseGroup(group)) continue;
        int reserve = supply.take ? supply.maxload/2 : 0;
        if(group == GROUP_PORT) {
          const auto& order = static_cast<const Port*>(source)->commodityRuleCount[stuff];
          if(!order.take || order.give) continue;
          // An import order is stock for the city, including the first half-load.
          reserve = 0;
        }
        transfer(*source,*warehouse,route,i,source->commodityCount[stuff]-reserve);
      }
      if(stuff == STUFF_GOODS) {
        // Collect only enough circulating transport stock to cover nearby
        // immediate consumer shortages. Do not divert all rail inventory.
        long long shortage = 0;
        for(auto [buyer, route] : endpoints) {
          (void)route;
          if(!buyer->localTradeRule(stuff).take) continue;
          shortage += std::max(0, CityEvolution::dailyNeed(*buyer, stuff) -
            buyer->commodityCount[stuff]);
        }
        int missing = static_cast<int>(std::clamp<long long>(
          shortage - warehouse->commodityCount[stuff], 0,
          warehouse->localTradeRule(stuff).maxload));
        for(const auto& [id, link] : network) {
          if(missing <= 0) break;
          if(link.distance > reach) continue;
          const auto& rule = link.tile->localTradeRule(stuff);
          // These are circulating goods, not a minimum inventory requirement.
          // Even one unit in a track is usable when a connected customer is short.
          if(!rule.give) continue;
          const int before = warehouse->commodityCount[stuff];
          transfer(*link.tile, *warehouse, id, i,
            std::min(missing, link.tile->commodityCount[stuff]));
          missing -= warehouse->commodityCount[stuff] - before;
        }
      }
      if(stuff == STUFF_GOODS || stuff == STUFF_STEEL) {
        auto priority = [stuff](const Construction& building) {
          const int group = building.constructionGroup->group;
          if(group == GROUP_PORT || isWarehouseGroup(group)) return 0;
          const int daily = CityEvolution::dailyNeed(building, stuff);
          return daily > 0 && building.commodityCount[stuff] < daily ? 2 : 1;
        };
        std::stable_sort(endpoints.begin(), endpoints.end(), [&](const auto& a, const auto& b) {
          return priority(*a.first) > priority(*b.first);
        });
      }
      // First satisfy essential demand across the catchment. Do not fill a
      // single customer's reserve or a huge market before other customers.
      if(stuff == STUFF_GOODS) {
        std::rotate(endpoints.begin(), endpoints.begin() +
          (endpoints.empty() ? 0 : world.total_time % endpoints.size()), endpoints.end());
        for(auto [buyer,route] : endpoints) {
          const auto& demand = buyer->localTradeRule(stuff);
          if(!demand.take || demand.give) continue;
          transfer(*warehouse,*buyer,route,i,
            CityEvolution::dailyNeed(*buyer,stuff)-buyer->commodityCount[stuff]);
        }
      }
      if(stuff == STUFF_GOODS)
        std::stable_partition(endpoints.begin(),endpoints.end(),[](const auto& e) {
          return CityEvolution::dailyNeed(*e.first,STUFF_GOODS)>0 &&
            !e.first->localTradeRule(STUFF_GOODS).give;
        });
      for(auto [buyer,route] : endpoints) {
        const int group = buyer->constructionGroup->group;
        if(GROUP_IS_RESIDENCE(group) &&
           (stuff != STUFF_GOODS || CityEvolution::dailyNeed(*buyer, stuff) <= 0))
          continue;
        const auto& demand = buyer->localTradeRule(stuff);
        if(isWarehouseGroup(group)) {
          const int surplus = warehouse->commodityCount[stuff] - warehouse->localTradeRule(stuff).maxload/2;
          transfer(*warehouse,*buyer,route,i,std::min(surplus,demand.maxload/2-buyer->commodityCount[stuff]));
          continue;
        }
        if(demand.give && group!=GROUP_MARKET && group!=GROUP_PORT) continue;
        if(group==GROUP_PORT) {
          const auto& order = static_cast<Port*>(buyer)->commodityRuleCount[stuff];
          if(!order.give || order.take || !world.tradeRule[stuff].give) continue;
          const int surplus = warehouse->commodityCount[stuff] - warehouse->localTradeRule(stuff).maxload/4;
          transfer(*warehouse,*buyer,route,i,std::min(surplus,demand.maxload-buyer->commodityCount[stuff]));
          continue;
        }
        if(group == GROUP_MARKET && stuff == STUFF_FOOD &&
           buyer->commodityCount[STUFF_LABOR] < static_cast<Market*>(buyer)->labor) continue;
        if(demand.take) warehouse->freightHasBuyer = true;
        const int target = stuff == STUFF_GOODS && CityEvolution::dailyNeed(*buyer, stuff)>0
          ? std::min(demand.maxload, 3 * CityEvolution::dailyNeed(*buyer, stuff))
          : group==GROUP_MARKET ? demand.maxload/4 : demand.maxload/2;
        transfer(*warehouse,*buyer,route,i,target-buyer->commodityCount[stuff]);
      }
    }
  }
  // Utilization is measured for the tiles actually used by the warehouse
  // pass, not all road/rail traffic or theoretical citywide capacity.
  for(const auto& [id, amounts]:used) {
    const auto* tile=at({id%side,id/side});
    if(!tile) continue;
    for(size_t i=0;i<std::size(cargo);++i) {
      if(amounts[i]<=0) continue;
      const auto stuff=cargo[i];
      const int capacity=tile->localTradeRule(stuff).maxload/TRANSPORT_RATE;
      report.routeUsed[stuff]+=amounts[i];
      report.routeCapacity[stuff]+=capacity;
      if(capacity>0 && amounts[i]>=capacity) ++report.saturatedTiles[stuff];
    }
  }
}

// Staff a market first, then supply actual next-day labor requirements of
// linked workplaces. Use the existing neighbors/partners and per-source
// transport limits; no labor is created or delivered across a disconnected map.
void distributeMarketLabor(World& world) {
  constexpr auto item=STUFF_LABOR;
  std::map<Construction*,int> picked;
  for(auto* building:world.map.constructions) {
    if(building->constructionGroup->group!=GROUP_MARKET || !available(world,*building)) continue;
    auto& market=static_cast<Market&>(*building);
    const auto rule=market.localTradeRule(item);
    if(!rule.take && !rule.give) continue;
    std::vector<Construction*> sources,customers;
    std::set<Construction*> seen;
    auto visit=[&](Construction* c) {
      if(c==&market || !seen.insert(c).second || !available(world,*c) ||
          c->constructionGroup->group==GROUP_MARKET || c->constructionGroup->group==GROUP_PORT) return;
      const auto& supply=c->localTradeRule(item);
      if(supply.give && (!supply.take || (c->flags&FLAG_IS_TRANSPORT)) &&
         !floodDisrupts(world,c->point)) sources.push_back(c);
      if(supply.take && !supply.give && CityEvolution::dailyNeed(*c,item)>0) customers.push_back(c);
    };
    for(auto* c:market.neighbors) visit(c);
    for(auto* c:market.partners) visit(c);
    long long shortage=market.labor;
    if(rule.give) for(const auto* c:customers)
      shortage+=std::max(0,CityEvolution::dailyNeed(*c,item)-c->commodityCount[item]);
    shortage=std::max(0LL,shortage-market.commodityCount[item]);
    if(rule.take) for(auto* source:sources) {
      const int amount=static_cast<int>(std::min<long long>({shortage,
        source->commodityCount[item],rule.maxload-market.commodityCount[item],
        source->localTradeRule(item).maxload/TRANSPORT_RATE-picked[source]}));
      if(amount<=0) continue;
      source->commodityCount[item]-=amount;
      market.commodityCount[item]+=amount;
      picked[source]+=amount;
      shortage-=amount;
    }
    if(!rule.give) continue;
    std::sort(customers.begin(),customers.end(),[](const auto* a,const auto* b) {
      return std::tie(a->point.y,a->point.x)<std::tie(b->point.y,b->point.x);
    });
    if(!customers.empty()) std::rotate(customers.begin(),customers.begin()+world.total_time%customers.size(),customers.end());
    for(auto* customer:customers) {
      const int need=std::min(customer->localTradeRule(item).maxload,CityEvolution::dailyNeed(*customer,item));
      const int amount=std::min(need-customer->commodityCount[item],market.commodityCount[item]-market.labor);
      if(amount<=0) continue;
      market.commodityCount[item]-=amount;
      customer->commodityCount[item]+=amount;
      world.taxable.labor+=amount;
    }
  }
}

void distributeMarketGoods(World& world) {
  std::map<Construction*,int> picked;
  for(auto* building : world.map.constructions) {
    if(building->constructionGroup->group != GROUP_MARKET || !available(world,*building))
      continue;
    auto& market = static_cast<Market&>(*building);
    const auto rule = market.localTradeRule(STUFF_GOODS);
    if(!rule.give || market.commodityCount[STUFF_LABOR] < market.labor) continue;
    std::vector<Construction*> customers;
    std::vector<Construction*> sources;
    std::set<Construction*> seen;
    auto visit = [&](Construction* c) {
      if(!seen.insert(c).second || !available(world,*c)) return;
      const auto supply = c->localTradeRule(STUFF_GOODS);
      if(supply.take && !supply.give && CityEvolution::dailyNeed(*c,STUFF_GOODS)>0)
        customers.push_back(c);
      // Only local producers and directly adjacent surface transport.
      // Other markets, ports and warehouses keep their existing freight rules.
      if(supply.give && (!supply.take || (c->flags & FLAG_IS_TRANSPORT)) &&
        c->constructionGroup->group!=GROUP_PORT && !floodDisrupts(world,c->point))
        sources.push_back(c);
    };
    for(auto* c : market.neighbors) visit(c);
    for(auto* c : market.partners) visit(c);
    if(customers.empty()) continue;
    std::sort(customers.begin(),customers.end(),[](auto* a,auto* b) {
      return std::tie(a->point.y,a->point.x)<std::tie(b->point.y,b->point.x);
    });
    std::rotate(customers.begin(),customers.begin()+world.total_time%customers.size(),customers.end());
    // Fill one day's need first, then a small two-day reserve. Holding stock
    // in a massive market bin is not useful when households cannot buy it.
    for(int days : {1,2}) {
      long long shortage=0;
      for(auto* c : customers)
        shortage+=std::max(0,std::min(c->localTradeRule(STUFF_GOODS).maxload,
          days*CityEvolution::dailyNeed(*c,STUFF_GOODS))-c->commodityCount[STUFF_GOODS]);
      if(rule.take) for(auto* source : sources) {
        const int amount=static_cast<int>(std::min<long long>({
          shortage-market.commodityCount[STUFF_GOODS],
          source->commodityCount[STUFF_GOODS],
          rule.maxload-market.commodityCount[STUFF_GOODS],
          source->localTradeRule(STUFF_GOODS).maxload/TRANSPORT_RATE-picked[source]}));
        if(amount<=0) continue;
        source->commodityCount[STUFF_GOODS]-=amount;
        picked[source]+=amount;
        market.commodityCount[STUFF_GOODS]+=amount;
      }
      for(auto* c : customers) {
        const auto demand=c->localTradeRule(STUFF_GOODS);
        const int target=std::min(demand.maxload,days*CityEvolution::dailyNeed(*c,STUFF_GOODS));
        const int amount=std::min(target-c->commodityCount[STUFF_GOODS],market.commodityCount[STUFF_GOODS]);
        if(amount<=0) continue;
        market.commodityCount[STUFF_GOODS]-=amount;
        c->commodityCount[STUFF_GOODS]+=amount;
        world.taxable.goods+=amount;
      }
    }
  }
}

void distributeMetroSupplies(World& world) {
  const int side = world.map.len();
  for(const auto* tracks : {&world.transit.tunnels,&world.transit.viaducts}) {
    std::set<int> seen;
    for(int start : *tracks) {
      if(!seen.insert(start).second) continue;
      std::queue<int> pending;
      pending.push(start);
      std::set<Construction*> nearby;
      int length = 0;
      while(!pending.empty()) {
        const int id=pending.front();
        pending.pop();
        ++length;
        const MapPoint p(id%side,id/side);
        for(auto tile : {p,p.n(),p.e(),p.s(),p.w()}) {
          if(!world.map.is_visible(tile)) continue;
          const int next=tile.y*side+tile.x;
          if(tracks->count(next) && seen.insert(next).second) pending.push(next);
          auto* endpoint=world.map(tile)->reportingConstruction;
          if(endpoint && !(endpoint->flags&FLAG_IS_TRANSPORT) && available(world,*endpoint))
            nearby.insert(endpoint);
        }
      }
      if(nearby.size()<2) continue;
      std::vector<Construction*> endpoints(nearby.begin(),nearby.end());
      std::sort(endpoints.begin(),endpoints.end(),[](const auto* a,const auto* b) {
        return std::tie(a->point.y,a->point.x)<std::tie(b->point.y,b->point.x);
      });
      std::rotate(endpoints.begin(),endpoints.begin()+world.total_time%endpoints.size(),endpoints.end());
      // Limited daily delivery keeps passenger tracks from replacing freight rail.
      for(auto stuff : {STUFF_LABOR,STUFF_FOOD,STUFF_WATER,STUFF_COAL,STUFF_ORE,STUFF_GOODS,STUFF_STEEL}) {
        int capacity=std::max(20,100-length/3);
        for(auto* destination : endpoints) {
          const auto& demand=destination->localTradeRule(stuff);
          if(!demand.take || !demand.maxload) continue;
          int need=demand.maxload/4-destination->commodityCount[stuff];
          for(auto* source : endpoints) {
            if(need<=0 || capacity<=0) break;
            if(source==destination || source->constructionGroup->group==GROUP_PORT) continue;
            const auto& supply=source->localTradeRule(stuff);
            if(!supply.give) continue;
            const int reserve=supply.take ? supply.maxload/2 : 0;
            const int amount=std::min({need,capacity,source->commodityCount[stuff]-reserve});
            if(amount<=0) continue;
            source->commodityCount[stuff]-=amount;
            destination->commodityCount[stuff]+=amount;
            need-=amount;
            capacity-=amount;
            const int group=destination->constructionGroup->group;
            if(group==GROUP_MARKET || isWarehouseGroup(group)) continue;
            if(stuff==STUFF_LABOR) world.taxable.labor+=amount;
            if(stuff==STUFF_COAL) world.taxable.coal+=amount;
            if(stuff==STUFF_GOODS) world.taxable.goods+=amount;
          }
          if(capacity<=0) break;
        }
      }
    }
  }
}
