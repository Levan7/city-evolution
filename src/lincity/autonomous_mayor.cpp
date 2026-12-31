// SPDX-License-Identifier: GPL-2.0-or-later
// Rolling city planner. Uses normal construction costs/rules and the player's area.
#include "city_evolution.hpp"
#include "world.hpp"
#include "modules/all_modules.hpp"
#include "modules/river_industries.hpp"
#include "modules/city_business.hpp"
#include <algorithm>
#include <queue>
#include <map>
#include <limits>
#include <numeric>

void CityEvolution::setFullAutonomy(World& w,bool enabled) {
 fullAutonomy=enabled;
 if(enabled){mayorMode=2;mayorServices=mayorRoads=mayorParks=true;mayorPace=3;w.civic.autoTax=w.civic.autoBudget=true;}
 mayorReport=enabled?"Full autonomy ON: establish supply chains, connect projects and grow within "+mayorScopeText()+". No free money or population.":"Full autonomy OFF. Limited mayor permissions apply.";
 if(enabled)runMayor(w);
}
int CityEvolution::autonomousStep(World& w,bool allowBuilding,bool allowRoad,bool& builtRoad,std::string& report) {
 builtRoad=false;if(!fullAutonomy||mayorMode==0){report="Mayor is OFF.";return 0;}
 int x0,y0,x1,y1;mayorBounds(w,x0,y0,x1,y1);const int n=w.map.len(),inf=100000000;
 auto inside=[&](int x,int y){return x>=x0&&y>=y0&&x<x1&&y<y1&&w.map.is_visible({x,y});};
 auto roadAt=[&](int x,int y) {
   if(!inside(x,y)) return false;
   const auto* tile = w.map({x,y});
   const auto* building = tile->reportingConstruction;
   const int group = tile->getTransportGroup();
   return building && !building->isDead() && (group == GROUP_TRACK || group == GROUP_ROAD);
 };
 auto free=[&](int x,int y){return inside(x,y)&&!isDistrict({x,y},DIST_HERITAGE)&&!w.map({x,y})->reportingConstruction&&(w.map({x,y})->is_bare()||w.map({x,y})->is_water());};
 const int gridX=(x0+x1)/2,gridY=(y0+y1)/2;
 auto corridor=[&](int x,int y){return (x-gridX+6*n)%6==0||(y-gridY+6*n)%6==0;};
 std::map<int,int> count;int pop=0,capacity=0,homes=0,ax=0,ay=0,jams=0,unpowered=0,employed=0,unfed=0;long long food=0,goods=0,labor=0,ore=0,coal=0;std::vector<Construction*> existing;
 MapPoint supplies(-1,-1), jobs(-1,-1), outage(-1,-1), hunger(-1,-1);
 int blockedWorkshops=0, shortWater=0, occupied=0;
 int goodsShort=0, laborShort=0, fishingSupply=0;
 std::array<long long, STUFF_COUNT> stocks{};
 for(auto*c:w.map.constructions){auto p=c->point;if(!inside(p.x,p.y))continue;existing.push_back(c);int g=c->constructionGroup->group;++count[g];
  if(c->isDead() || (c->flags & FLAG_EVACUATE)) { existing.pop_back(); --count[g]; continue; }
  const int goodsNeed = dailyNeed(*c, STUFF_GOODS);
  const int laborNeed = dailyNeed(*c, STUFF_LABOR);
  if(goodsNeed>c->commodityCount[STUFF_GOODS]) supplies=p;
  if(laborNeed>c->commodityCount[STUFF_LABOR]) jobs=p;
  if(c->constructionGroup->commodityRuleCount[STUFF_GOODS].give &&
     !c->constructionGroup->commodityRuleCount[STUFF_GOODS].take &&
     !supplyBlock(*c).empty()) ++blockedWorkshops;
  goodsShort += goodsNeed > 0 && c->commodityCount[STUFF_GOODS] < goodsNeed;
  laborShort += laborNeed > 0 && c->commodityCount[STUFF_LABOR] < laborNeed;
  for(auto item : freightCommodities)
    if(c->localTradeRule(item).give) stocks[item] += c->commodityCount[item];
  if(g == GROUP_FISHERY && (c->commodityProd[STUFF_FOOD] > 0 || c->commodityProdPrev[STUFF_FOOD] > 0)) ++fishingSupply;
  // Consumers cannot redistribute their private reserves.
  auto offered = [&](Commodity item) {
    return c->localTradeRule(item).give ? std::max(0,c->commodityCount[item]-dailyNeed(*c,item)) : 0;
  };
  food+=offered(STUFF_FOOD); goods+=offered(STUFF_GOODS);
  labor+=offered(STUFF_LABOR); ore+=offered(STUFF_ORE); coal+=offered(STUFF_COAL);
  if(GROUP_IS_RESIDENCE(g)){auto*r=static_cast<Residence*>(c);pop+=r->local_population;capacity+=r->max_population;++homes;if(r->local_population>0) {
    ++occupied;
    if(!r->hasElectricity()) { ++unpowered; outage=p; }
    employed+=bool(c->flags&FLAG_EMPLOYED);
    if(!(c->flags&FLAG_FED)) {
      ++unfed; hunger=p;
      shortWater+=c->commodityCount[STUFF_WATER]<r->local_population;
    }
  }
  ax+=p.x;ay+=p.y;}
  if(auto*t=dynamic_cast<Transport*>(c))for(int k=0;k<STUFF_COUNT;++k)if(t->constructionGroup->commodityRuleCount[k].maxload>0&&t->trafficCount[k]*100LL/t->constructionGroup->commodityRuleCount[k].maxload>80){++jams;break;}
 }
 MapPoint anchor(homes?ax/homes:(x0+x1)/2,homes?ay/homes:(y0+y1)/2);
 // Full control replaces the limited mayor's fixed $25k lock, but never spends cash it lacks.
 const int reserve=pop<1000?std::min(1000,std::max(0,w.total_money/10)):std::min(w.civic.reserve,std::max(1000,w.total_money/5));
 // Where recurring expenses exceed receipts, keep six months of runway
 // before committing to expansion. Never add credit to the construction budget.
 const auto budget=w.civic.monthlyFiscal(w);
 const int buffer=pop>=700 ? int(std::clamp(6LL*(budget.operating-budget.revenue),0LL,50000LL)) : 0;
 const int protectedCash=std::max(reserve,buffer);
 int available=w.total_money>protectedCash ? w.total_money-protectedCash : 0;
 if(planState==PLAN_ACTIVE) {
   available=std::min(available,std::max(0,planBudgetYear-mayorSpent));
   if(!available) { report="Plan spending paused. Check the yearly limit and protected cash."; return 0; }
 }
 auto& road=w.tech_level>=roadConstructionGroup.tech?roadConstructionGroup:trackConstructionGroup;
 Message::ptr message;
 allowRoad &= mayorRoads && road.can_build(w,message);
 auto account=[&](int before,ConstructionGroup& g,MapPoint p,const std::string& why,int roads){int spent=std::max(0,before-w.total_money);mayorSpent+=spent;++mayorProjects;mayorRoadsMonth+=roads;report="Built "+g.name+" at "+std::to_string(p.x)+","+std::to_string(p.y)+" ($"+std::to_string(spent)+"): "+why+".";if(g.group!=GROUP_TRACK&&g.group!=GROUP_ROAD)headline("Mayor: "+report);};
 if(!allowBuilding&&!allowRoad){report="Monthly construction allowance used.";return 0;}
 if(available<road.getCosts(w)){report="Waiting for revenue: $"+std::to_string(w.total_money)+" treasury, $"+std::to_string(protectedCash)+" adaptive reserve. No borrowing or free funds.";return 0;}
 // One reusable route field per decision; trees are buildable terrain, buildings are obstacles.
 std::vector<int> dist(n*n,inf),parent(n*n,-1);using Node=std::pair<int,int>;std::priority_queue<Node,std::vector<Node>,std::greater<Node>> q;
 int roadsFound=0;
 for(int y=y0;y<y1;++y)for(int x=x0;x<x1;++x)if(roadAt(x,y)){int id=y*n+x;dist[id]=0;q.push({0,id});++roadsFound;}
 if(!roadsFound){
  if(!allowRoad){report="Need a starter street; monthly road limit reached.";return 0;}
  MapPoint best(-1,-1);int score=inf;
  for(int y=y0+2;y<y1-2;++y)for(int x=x0+2;x<x1-2;++x){if(!free(x,y)||w.map({x,y})->is_water())continue;int d=std::abs(x-anchor.x)+std::abs(y-anchor.y);if(d<score&&road.can_build_here(w,{x,y},message)){best={x,y};score=d;}}
  if(best.x<0){report="No buildable land for a starter street inside the selected area.";return 0;}
  int before=w.total_money;w.buildConstruction(road,best);account(before,road,best,"start a connected settlement",0);builtRoad=true;return 1;
 }
 const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
 const auto streetNeighbors = [&](int id, const auto& visit) {
   const int x = id % n, y = id / n;
   for(int k = 0; k < 4; ++k)
     if(inside(x + dx[k], y + dy[k])) visit((y + dy[k]) * n + x + dx[k]);
 };
 auto perimeter = [&](const Construction& building, const auto& visit) {
   const auto p = building.point;
   const int size = building.constructionGroup->size;
   for(int i = 0; i < size; ++i)
     for(auto tile : {p.n().e(i), p.w().s(i), p.s(size).e(i), p.e(size).s(i)})
       if(roadAt(tile.x, tile.y)) visit(tile.y * n + tile.x);
 };
 // Reconnect stocked suppliers to undersupplied destinations before adding capacity.
 if(allowRoad && roadsFound > 1) {
   constexpr Commodity priorities[] = {STUFF_FOOD, STUFF_GOODS};
   struct FreightBalance { std::array<long long, 2> stock{}, shortage{}; };
   std::vector<FreightBalance> balance;
   std::vector<int> district(n*n, -1);
   for(int y = y0; y < y1; ++y) for(int x = x0; x < x1; ++x) {
     const int id = y*n+x;
     if(dist[id] != 0 || district[id] != -1) continue;
     const int label = int(balance.size());
     balance.emplace_back();
     std::queue<int> roads;
     district[id] = label;
     roads.push(id);
     while(!roads.empty()) {
       const int at = roads.front();
       roads.pop();
       streetNeighbors(at, [&](int to) {
         if(dist[to] != 0 || district[to] != -1) return;
         district[to] = label;
         roads.push(to);
       });
     }
   }
   if(balance.size() > 1) {
     for(auto* building : existing) {
       if(building->flags & FLAG_IS_TRANSPORT) continue;
       std::vector<int> access;
       perimeter(*building, [&](int id) {
         const int label = district[id];
         if(std::find(access.begin(), access.end(), label) == access.end()) access.push_back(label);
       });
       for(int label : access) for(size_t i = 0; i < std::size(priorities); ++i) {
         const auto item = priorities[i];
         const auto rule = building->localTradeRule(item);
         const int stock = building->commodityCount[item];
         const int dailyUse = dailyNeed(*building,item);
         if(rule.give) balance[label].stock[i] += std::max(0, stock - 2 * dailyUse);
         if(rule.take) balance[label].shortage[i] += std::max(0, dailyUse - stock);
       }
     }
     const int maxTiles = std::min(12, mayorRoadTilesPerMonth() - mayorRoadsMonth);
     std::vector<int> best;
     for(size_t i = 0; i < std::size(priorities) && best.empty() && maxTiles > 0; ++i) {
       std::queue<int> open;
       std::vector<int> previous(n*n, -1), steps(n*n, 0);
       for(int id = 0; id < n*n; ++id) {
         if(district[id] < 0) continue;
         const auto& source = balance[district[id]];
         if(source.stock[i] < std::max(20LL, 2 * source.shortage[i])) continue;
         open.push(id);
         previous[id] = id;
       }
       while(!open.empty() && best.empty()) {
         const int from = open.front();
         open.pop();
         streetNeighbors(from, [&](int next) {
           if(previous[next] != -1 || !best.empty()) return;
           if(district[next] >= 0) {
             const auto& target = balance[district[next]];
             if(steps[from] == 0 || target.shortage[i] <= target.stock[i]) return;
             for(int at = from; previous[at] != at; at = previous[at]) best.push_back(at);
             return;
           }
           const MapPoint tile(next % n,next / n);
           if(steps[from] == maxTiles || !free(tile.x,tile.y) ||
              !road.can_build_here(w,tile,message)) return;
           previous[next] = from;
           steps[next] = steps[from] + 1;
           open.push(next);
         });
       }
       if(best.empty() || int(best.size()) * road.getCosts(w) > available) continue;
       const int before = w.total_money;
       for(auto it = best.rbegin(); it != best.rend(); ++it)
         w.buildConstruction(road,{*it%n,*it/n});
       account(before,road,{best.front()%n,best.front()/n},
         std::string("reconnect stocked suppliers to buildings short of ") + commodityName(priorities[i]),
         int(best.size()) - 1);
       builtRoad = true;
       return 1;
     }
   }
 }
 while(!q.empty()){auto[d,id]=q.top();q.pop();if(d!=dist[id]||d>80)continue;int x=id%n,y=id/n;for(int k=0;k<4;++k){int xx=x+dx[k],yy=y+dy[k];if(!free(xx,yy))continue;int ni=yy*n+xx,nd=d+(w.map({xx,yy})->is_water()?8:1);if(nd<dist[ni]){dist[ni]=nd;parent[ni]=id;q.push({nd,ni});}}}
 auto ring=[&](MapPoint p,int size){int best=-1;for(int a=0;a<size;++a)for(auto t:{p.e(a).n(),p.e(a).s(size),p.s(a).w(),p.s(a).e(size)})if(inside(t.x,t.y)&&dist[t.y*n+t.x]<inf&&(best<0||dist[t.y*n+t.x]<dist[best]))best=t.y*n+t.x;return best;};
 auto path=[&](int id){std::vector<MapPoint> route;while(id>=0&&dist[id]>0&&route.size()<80){route.emplace_back(id%n,id/n);id=parent[id];}std::reverse(route.begin(),route.end());return route;};
 // Rank isolated sites by current benefit per weighted route effort.
 // Preserve the existing district, budget, road allowance, and build rules.
 if(allowRoad) {
   int medicalCalls=0, fireCalls=0, policeCalls=0;
   for(const auto& incident:w.civic.incidents) {
     if(incident.target<0 || incident.target>=n*n ||
        !inside(incident.target%n,incident.target/n)) continue;
     if(incident.kind==CivicServices::MEDICAL_CALL) ++medicalCalls;
     else if(incident.kind==CivicServices::FIRE_CALL) ++fireCalls;
     else if(incident.kind==CivicServices::CRIME_CALL ||
             incident.kind==CivicServices::ZOMBIE_CALL) ++policeCalls;
   }
   Construction* target=nullptr;
   MapPoint firstTile;
   std::string bestReason;
   long long bestScore=-1;
   for(auto* c:existing) {
     const int group=c->constructionGroup->group;
     if(c->flags&FLAG_IS_TRANSPORT || group==GROUP_CITY_PARK) continue;
     const int id=ring(c->point,c->constructionGroup->size);
     if(id<0 || dist[id]==0 || dist[id]>80) continue;
     const auto route=path(id);
     if(route.empty() || !road.can_build_here(w,route.front(),message)) continue;
     long long benefit=90;
     const char* reason="restore access";
     if(GROUP_IS_RESIDENCE(group)) {
       const auto* home=static_cast<const Residence*>(c);
       const int residents=std::clamp(home->local_population,0,1000);
       benefit=45; // Empty housing is below occupied homes and working suppliers.
       if(residents>0) {
         benefit=200+std::min(300,residents*2);
         reason="occupied homes";
         if(!(c->flags&FLAG_FED)) {
           benefit+=240;
           reason="hungry residents";
         }
         if(c->commodityCount[STUFF_WATER]<residents) {
           benefit+=120;
           if(c->flags&FLAG_FED) reason="water shortage";
         }
         if(!home->hasElectricity()) {
           benefit+=75;
           if((c->flags&FLAG_FED) && c->commodityCount[STUFF_WATER]>=residents)
             reason="homes without power";
         }
       }
     } else if(group==GROUP_MARKET || group==GROUP_ORGANIC_FARM || group==GROUP_FISHERY) {
       const long long stock=std::max(0,c->commodityCount[STUFF_FOOD]);
       const long long production=std::max({0,c->commodityProd[STUFF_FOOD],c->commodityProdPrev[STUFF_FOOD]});
       benefit=150+std::min(180LL,(stock+production)/50);
       if(unfed || food<pop*3LL) benefit+=160;
       reason="food supply and distribution";
     } else if(group==GROUP_HOSPITAL || group==GROUP_HEALTH ||
               group==GROUP_FIRESTATION || group==GROUP_POLICE) {
       const bool health=group==GROUP_HOSPITAL || group==GROUP_HEALTH;
       const int calls=health?medicalCalls:group==GROUP_FIRESTATION?fireCalls:policeCalls;
       benefit=180+std::min(430LL,100LL*calls);
       if(health && w.flu.active>0) benefit+=100;
       reason=calls>0?"emergency service demand":"public service access";
     } else if(group==GROUP_WATERWELL || group==GROUP_SUBSTATION ||
               group==GROUP_WINDMILL || group==GROUP_WIND_POWER ||
               group==GROUP_COAL_POWER || group==GROUP_SOLAR_POWER ||
               group==GROUP_NUCLEAR_POWER || group==GROUP_SOLAR_FARM ||
               group==GROUP_WASTE_ENERGY) {
       benefit=160+std::min(230LL,30LL*(group==GROUP_WATERWELL?shortWater:unpowered));
       reason="essential utility access";
     } else if(c->constructionGroup->commodityRuleCount[STUFF_LABOR].take) {
       const long long need=std::max(0,dailyNeed(*c,STUFF_LABOR));
       const long long shortage=std::max(0LL,need-c->commodityCount[STUFF_LABOR]);
       benefit=110+std::min(180LL,shortage);
       reason="employment and production";
     }
     // Dijkstra's cost includes a bridge/water penalty. A short, useful
     // connection can beat a much longer one; no full-route spending occurs.
     const long long score=benefit*1024/(8+dist[id]);
     if(score>bestScore ||
        (score==bestScore && target &&
         (c->point.y<target->point.y ||
          (c->point.y==target->point.y && c->point.x<target->point.x)))) {
       target=c;
       firstTile=route.front();
       bestReason=reason;
       bestScore=score;
     }
   }
   if(target) {
     const int before=w.total_money;
     w.buildConstruction(road,firstTile);
     account(before,road,firstTile,"connect isolated "+target->constructionGroup->name+
       " (priority: "+bestReason+")",0);
     builtRoad=true;
     return 1;
   }
 }
 if(!allowBuilding){report="Monthly building allowance used; next assessment after this month.";return 0;}
 struct Need{ConstructionGroup*g;std::string why;bool planned=false;};std::vector<Need> needs;
 auto want=[&](bool yes,ConstructionGroup&g,const char*why){if(yes)needs.push_back({&g,why});};
 const int farms=count[GROUP_ORGANIC_FARM]+fishingSupply,markets=count[GROUP_MARKET],communes=count[GROUP_COMMUNE];
 ConstructionGroup* planBuilding = nullptr;
 std::string planReason;
 // mayorSpent is reset every calendar year. planSpent is cumulative
 // across the entire five-year term and belongs only in the plan review.
 const bool strained=occupied>0 && laborShort>=std::max(3,occupied/2) && labor<pop/3;
 const bool expandGoods=!strained && blockedWorkshops==0;
 const int workshops=count[GROUP_POTTERY]+count[GROUP_MILL]+count[GROUP_BLACKSMITH]+count[GROUP_INDUSTRY_L]
   + count[GROUP_SAWMILL]+count[GROUP_JEWELRY]+count[GROUP_OIL_REFINERY];
 want(!count[GROUP_WATERWELL],waterwellConstructionGroup,"establish clean water");
 auto regional = [&](bool needed, int group, const char* reason) {
   if(!needed || count[group]) return;
   if(auto* candidate = ConstructionGroup::getConstructionGroup(group))
     want(w.tech_level >= candidate->tech, *candidate, reason);
 };
 regional(pop >= 70 && food < pop*3LL && !farms, GROUP_FISHERY, "supply food from a usable waterfront");
 want(!farms,organic_farmConstructionGroup,"establish food production");
 want(!markets,marketConstructionGroup,"distribute food, water, labor and goods");
 // Prefer denser starter homes once food, access and cash are secure.
 // A small treasury must still be able to afford the first street and well.
 const bool stable=farms && markets && available>30000 && unfed*3<=occupied;
 ConstructionGroup& starterHome=stable && (homes%3==1 || (pop>500 && unpowered==0))
   ? residenceHLConstructionGroup : available>15000 ? residenceMLConstructionGroup : residenceLLConstructionGroup;
 want(homes<4 || (pop>0 && w.people_pool>20 && capacity-pop < std::max(25,pop/4)),starterHome,"provide starter housing for arriving residents");
 want(shortWater>0 && count[GROUP_WATERWELL]<std::max(2,homes/5),waterwellConstructionGroup,
   "restore water near occupied homes before adding farms");
 want(unfed && food>pop*3LL && markets<std::max(2,homes/6),marketConstructionGroup,
   "bring food already in stock closer to hungry households");
 want(laborShort>=3 && capacity-pop<std::max(20,pop/8) && farms && markets,
   starterHome,"build near employers that cannot fill shifts");
 if(!unfed && !strained && mayorSpent < planBudgetYear && planNextBuild(w, planBuilding, planReason) && planBuilding)
   needs.insert(needs.begin(),{planBuilding, planReason, true});
 want(pop>160 && labor>pop && goodsShort && communes<std::min(6,2*count[GROUP_POTTERY]) &&
   (ore<100 || blockedWorkshops),communeConstructionGroup,"replace missing ore for idle potteries");
 want(communes<2,communeConstructionGroup,"supply renewable coal and ore before factories");
 want(!workshops,potteryConstructionGroup,"provide early jobs and locally produced goods");
 // No repeated farm spam if labor is missing; add capacity as actual population rises.
 want(farms<std::max(2,(pop+109)/110) && pop>=100 &&
   (food<pop*8LL || unfed*3>homes || (labor>200 && !strained && pop>=120 && (unpowered || farms==1))),organic_farmConstructionGroup,
   "protect food supply against seasonal shortfalls");
 want(count[GROUP_WATERWELL]<std::max(1,homes/6),waterwellConstructionGroup,"extend water capacity");
 want(expandGoods&&pop>80&&goods<pop*2LL&&workshops<std::max(2,(pop+109)/110)&&ore>40&&coal>20,potteryConstructionGroup,"goods shortage with raw materials available");
 want(pop>50&&goods>100&&!count[GROUP_CHURCH],churchConstructionGroup,"support wellbeing and informal learning while formal education unlocks");
 want(mayorServices&&homes>=4&&goods>100&&!count[GROUP_SCHOOL],schoolConstructionGroup,"train workers once essentials are supplied");
 const int generators = count[GROUP_WINDMILL] + count[GROUP_WIND_POWER]
   + count[GROUP_COAL_POWER] + count[GROUP_SOLAR_POWER] + count[GROUP_NUCLEAR_POWER]
   + count[GROUP_SOLAR_FARM] + count[GROUP_WASTE_ENERGY];
 const int highVoltage = generators - count[GROUP_WINDMILL];
 regional(mayorServices && unpowered > 1 && highVoltage > 0, GROUP_SUBSTATION, "distribute available grid electricity");
 want(mayorServices && pop>150 && unpowered>0 &&
   generators < std::max(1,(unpowered+5)/6),windmillConstructionGroup,
   "supply streets serving homes without power");
 const int freightHubs = count[GROUP_WAREHOUSE] + count[GROUP_LARGE_WAREHOUSE] + count[GROUP_DELIVERY_HUB];
 regional(goodsShort >= 2 && goods > pop && homes >= 6 && !freightHubs, GROUP_DELIVERY_HUB,
   "deliver locally stocked goods to nearby consumers");
 want(goodsShort >= 2 && goods > pop && freightHubs < std::max(1, homes/10),
   warehouseConstructionGroup, "move existing goods to buildings short of supplies");
 want(expandGoods && goodsShort >= 2 && goods < pop && count[GROUP_MILL] < std::max(1, pop/1200)
   && food > 10LL*pop && coal > 40, millConstructionGroup, "turn surplus food into locally needed goods");
 want(expandGoods && goodsShort>1 && goods<pop && unpowered==0 && pop>500 && labor>50 &&
   !count[67] && !count[68] && !count[69], glassOfficeGroup,
   "use educated workers and reliable power to supply goods without ore");
 want(mayorServices && approval < 55 && goods > pop && homes >= 8 && !count[GROUP_FOODHALL],
   foodHallConstructionGroup, "provide a neighborhood amenity while approval is low");
 const bool crowded = capacity > 0 && pop*100/capacity > 65;
 const bool wantsHousing=farms && markets && occupied>0 && !strained &&
   !unpowered && unfed*3<=occupied && employed*3>=occupied*2 && (crowded || w.people_pool>35);
 const bool hasRedevelopment = std::any_of(districts.begin(),districts.end(),[&](const District& d) {
   return d.type==DIST_GENTRIFY && d.x0<x1 && d.x1>=x0 && d.y0<y1 && d.y1>=y0;
 });
 if(wantsHousing && hasRedevelopment && count[GROUP_HEALTH]) {
   regional(pop>=1400 && available>175000, GROUP_RESIDENTIAL_TOWER,
     "meet high housing demand in a serviced redevelopment zone with transit");
   regional(pop>=650 && available>95000, GROUP_LUXURY_HOME,
     "add dense housing in an accessible redevelopment zone");
   regional(pop>=200 && available>55000 && mayorParks, GROUP_VILLA,
     "add low-density housing on a prime redevelopment site");
 }
 regional(wantsHousing && stable && homes>=4 && available>34000, GROUP_DACHA,
   "add garden housing to a growing neighborhood");
 const bool growingNeighborhood = pop >= 120 && homes < std::min(8,1+pop/30) && unfed*3 <= homes;
 want(farms && markets && unfed*3<=occupied && employed*3>=occupied*2 && (crowded || growingNeighborhood ||
   (pop>150 && homes<8 && w.people_pool>20)), starterHome,
   "expand housing as the settlement grows");
 want(markets<std::max(2,homes/8) && pop>=120 &&
   (unfed*3>homes || employed*2<occupied || homes>=10),marketConstructionGroup,
   "extend neighborhood supply and labor distribution");
 want(mayorServices&&pop>250&&!count[GROUP_FIRESTATION],fireStationConstructionGroup,"provide fire response");
 want(mayorServices&&pop>300&&!count[GROUP_HEALTH]&&!count[GROUP_HOSPITAL],healthCentreConstructionGroup,"provide healthcare");
 want(mayorServices&&pop>400&&!count[GROUP_POLICE]&&w.civic.crime>30,policeGroup,"provide police response");
 want(mayorServices&&pop>400&&count[GROUP_SCHOOL]<std::max(pop>=800 ? 4 : 2,pop/500)&&goods>pop && available>50000,schoolConstructionGroup,"expand education with funded supplies");
 want(mayorServices&&pop>500&&workshops>1&&goods>pop&&!count[GROUP_UNIVERSITY],universityConstructionGroup,"train engineers for industry");
 want(expandGoods&&pop>400&&goods<pop*3LL&&ore>200&&coal>100&&count[GROUP_INDUSTRY_L]<std::max(1,pop/900),industryLightConstructionGroup,"productive jobs with raw materials already present");
 want(mayorParks && pop>=140 && count[GROUP_PARKLAND]+count[GROUP_CITY_PARK]<std::max(1,homes/12),
   parklandConstructionGroup,"add green space to growing neighborhoods");
 want(pop>700&&goods>pop&&!count[GROUP_CHURCH],churchConstructionGroup,"support neighborhood wellbeing");
 want(mayorServices && pop>200 && (jams>2 || (jobs.x>=0 && employed*2<occupied)) &&
   count[GROUP_BUS_STOP]+count[GROUP_BUS_TERMINAL]<std::max(2,homes/7),
   busStopGroup,"connect housing and jobs on busy streets");
 want(mayorServices && pop>300 && markets>=2 && !freightHubs &&
   (ore>500 || goods>500),warehouseConstructionGroup,"move surplus freight between neighborhoods");
 want(expandGoods && pop>=100 && employed<occupied && ore>40 && coal>20 &&
   workshops<std::max(2,pop/90),potteryConstructionGroup,"add jobs where housing lacks work");
 want(pop>=110 && goods>pop && !count[GROUP_CAFE],cafeConstructionGroup,
   "add a neighborhood employer and amenity");
 want(pop>1000&&engineers>=20&&technicians>=10&&goods>pop&&!count[GROUP_TECH_CAMPUS],techCampusConstructionGroup,"use the trained workforce for higher value jobs");
 want(pop>1000&&pop*100/std::max(1,capacity)>80&&w.total_money>150000,ivoryTowerGroup,"add high density housing where demand is strong");
 // Regional facilities need a local buyer, operating input or an identifiable civic need.
 const bool supplyReady = !strained && pop >= 200 && labor > 100 && unfed * 3 <= homes;
 const bool gridReady = highVoltage && unpowered * 3 <= homes;
 // A sawmill needs timber but the old farm rule waited for an existing
 // sawmill. Bootstrap only when the second link is unlocked and affordable.
 regional(supplyReady && goodsShort>=2 && w.tech_level>=3*MAX_TECH_LEVEL/100 &&
   available>=20000 && !count[GROUP_SAWMILL] && stocks[STUFF_TIMBER]<32,
   GROUP_WOOD_FARM,"grow timber for local goods production");
 regional(supplyReady && goodsShort >= 2 && stocks[STUFF_TIMBER] >= 32, GROUP_SAWMILL, "turn available timber into goods");
 regional(supplyReady && count[GROUP_SAWMILL] && stocks[STUFF_TIMBER] < 32, GROUP_WOOD_FARM, "feed a timber shortage at the sawmill");
 regional(supplyReady && goodsShort >= 2 && stocks[STUFF_GOLD] >= 12, GROUP_JEWELRY, "turn available gold into goods");
 regional(supplyReady && count[GROUP_JEWELRY] && stocks[STUFF_GOLD] < 12 && w.goldSurveyDone,
   GROUP_GOLD_MINE, "supply gold to local jewelry shops");
 regional(supplyReady && gridReady && goodsShort >= 2 && stocks[STUFF_CRUDE_OIL] >= 64,
   GROUP_OIL_REFINERY, "supply goods and recover fuel gas from available oil");
 regional(supplyReady && gridReady && count[GROUP_OIL_REFINERY] && stocks[STUFF_CRUDE_OIL] < 64 && w.oilSurveyDone,
   GROUP_OIL_WELL, "supply a refinery short of crude oil");
 regional(supplyReady && mayorServices && pop >= 650 && unpowered >= 4 && highVoltage < 2,
   GROUP_SOLAR_FARM, "add grid generation for an underserved city");
 regional(supplyReady && mayorServices && highVoltage && unpowered > 0 &&
   (count[GROUP_SOLAR_FARM] || count[GROUP_SOLAR_POWER] || count[GROUP_WIND_POWER]),
   GROUP_GRID_BATTERY, "store variable grid production for shortages");
 regional(supplyReady && mayorServices && unpowered > 0 && count[GROUP_RECYCLE] &&
   (count[GROUP_TIP] || pop >= 650), GROUP_WASTE_ENERGY, "recover useful energy from city waste");
 regional(supplyReady && gridReady && pop >= 500 && jams > 2, GROUP_EV_CHARGERS, "serve motorists in a busy neighborhood");
 regional(supplyReady && gridReady && stocks[STUFF_COMPUTERS] >= 32, GROUP_DATA_CENTER, "put locally available computers to work");
 regional(supplyReady && gridReady && mayorServices && count[GROUP_HEALTH] && pop >= 850,
   GROUP_HOSPITAL, "expand funded health coverage");
 regional(supplyReady && gridReady && mayorServices && count[GROUP_UNIVERSITY] && pop >= 900,
   GROUP_UNIVERSITY_CAMPUS, "expand funded research and skilled training");
 regional(supplyReady && gridReady && goods>=std::max(350,pop) && available>=45000 &&
   (visitorDemand>0 || (pop>=450 && (count[GROUP_CITY_PARK] || count[GROUP_CAFE]))),
   GROUP_CINEMA, "open a staffed attraction in a supplied neighborhood");
 regional(supplyReady && gridReady && goods >= pop && count[GROUP_AIRPORT], GROUP_MUSEUM, "add an attraction near the aviation economy");
 regional(supplyReady && gridReady && visitorDemand > 0, GROUP_HOTEL, "serve existing visitor demand");
 regional(supplyReady && gridReady && goods >= pop && count[GROUP_HOTEL] && visitorDemand >= 5,
   GROUP_CONVENTION_CENTER, "grow a functioning visitor economy");
 const bool tourismReady = supplyReady && gridReady && !shortWater && goods >= pop &&
   count[GROUP_HOTEL] && visitorDemand >= 4 && available >= 90000;
 regional(tourismReady && pop >= 600 && season==2, GROUP_LAKE_RESORT, "open a supplied waterfront resort");
 regional(tourismReady && pop >= 800, GROUP_CONCERT_HALL, "add year-round performances for hotel guests");
 regional(tourismReady && pop >= 1200 && stocks[STUFF_WATER] >= 500 && season==2,
   GROUP_GOLF_COURSE, "serve summer visitors with spare water");
 regional(tourismReady && pop >= 1200 && stocks[STUFF_WATER] >= 320 && season==0,
   GROUP_SKI_RESORT, "attract winter visitors to local hotels");
 const bool wineMarket = count[GROUP_PORT] || count[GROUP_WINERY] || count[GROUP_DISTILLERY];
 regional(supplyReady && wineMarket && stocks[STUFF_GRAPES] < 28, GROUP_VINEYARD, "supply a local processor or port with grapes");
 regional(supplyReady && count[GROUP_PORT] && stocks[STUFF_GRAPES] >= 56, GROUP_WINERY, "process available grapes for export");
 regional(supplyReady && gridReady && count[GROUP_PORT] && stocks[STUFF_WINE] >= 60,
   GROUP_SPARKLING_CELLAR, "process surplus wine for export");
 regional(supplyReady && gridReady && count[GROUP_PORT] && stocks[STUFF_GRAPES] >= 112,
   GROUP_DISTILLERY, "use surplus grapes to supply spirit exports");
 regional(mayorServices && supplyReady && count[GROUP_POLICE] && (w.civic.missingFunds || w.civic.crime>35),
   GROUP_COURTHOUSE,"expand justice coverage and aid investigations");
 regional(mayorServices && supplyReady && pop>=900 && budget.revenue>budget.operating && w.civic.bankRate<=8,
   GROUP_BANK,"offer low-rate municipal lending in a city with an operating surplus");
 // Inspect the registered recipes for missing inputs. Only producers
 // with a supported site strategy can be automatic; never treat a store as a producer.
 if(supplyReady && mayorServices) {
   std::array<long long,STUFF_COUNT> demand{};
   for(auto* buyer:existing) for(auto item:freightCommodities)
     if(buyer->localTradeRule(item).take)
       demand[item]+=std::max(0,dailyNeed(*buyer,item)-buyer->commodityCount[item]);
   for(int id=1;id<NUM_OF_GROUPS;++id) {
     auto* supplier=ConstructionGroup::getConstructionGroup(id);
     if(!supplier || count[id] || supplier->tech>w.tech_level || supplier->getCosts(w)>available) continue;
     const auto& rules=supplier->commodityRuleCount;
     for(auto item:freightCommodities) {
       if(!demand[item] || stocks[item]>=demand[item] || !rules[item].give || rules[item].take) continue;
       bool ready=true;
       for(auto input:freightCommodities)
         if(rules[input].take && !rules[input].give && stocks[input]<=0) ready=false;
       if(!ready) continue;
       bool viable=false;
       switch(id) {
         case GROUP_INDUSTRY_H: viable=ore>=200 && coal>=100 && gridReady && engineers>=3 && technicians>=10; break;
         case GROUP_COMPUTER_FACTORY: case GROUP_CAR_FACTORY:
           viable=gridReady && stocks[STUFF_STEEL]>=100 && technicians>=10; break;
         case GROUP_BLACKSMITH: viable=coal>=40 && stocks[STUFF_STEEL]>=50; break;
         case GROUP_WOOD_FARM: case GROUP_VINEYARD: viable=shortWater==0; break;
         case GROUP_WINERY: case GROUP_SAWMILL: case GROUP_JEWELRY:
           viable=item!=STUFF_GOODS || expandGoods; break;
         case GROUP_COMMUNE: viable=item==STUFF_ORE || item==STUFF_COAL; break;
         default: break;
       }
       if(viable) {
         needs.push_back({supplier,"meet local "+std::string(commodityName(item))+" demand from existing buyers"});
         break;
       }
     }
   }
 }
 // Funding/technology failures do not block cheaper necessities farther down the list.
 std::string blocked;
 for(const auto& need : needs) {
  auto& g = *need.g;
  // A fallback request must not bypass a blocked plan target.
  if(planState==PLAN_ACTIVE && !need.planned) {
    bool target=false;
    for(const auto& goal:projects) target|=goal.group==g.group;
    if(target && (g.group==GROUP_PARKLAND ? !mayorParks : !mayorServices)) continue;
  }
  message.reset();
  if(!g.can_build(w,message) || g.getCosts(w) > available) {
   if(blocked.empty()) {
    if(auto requirement = dynamic_message_cast<CityRequirementMessage>(message))
     blocked = requirement->text;
    else if(g.group == GROUP_UNIVERSITY && count[GROUP_SCHOOL] < 4 * (count[GROUP_UNIVERSITY] + 1))
     blocked = "Build four elementary schools per university";
    else if(w.tech_level < g.tech) {
     const int tenths = (g.tech * 1000 + MAX_TECH_LEVEL - 1) / MAX_TECH_LEVEL;
     blocked = g.name + " unlocks at " + std::to_string(tenths/10)
       + "." + std::to_string(tenths%10) + "% technology";
    } else blocked = g.name + " needs $" + std::to_string(g.getCosts(w)) + " after the reserve";
   }
   continue;
  }
  // Route short connections towards observed demand, bounded by the player's zone.
  MapPoint target=anchor;
  if(jobs.x>=0 && GROUP_IS_RESIDENCE(g.group)) target=jobs;
  if(hunger.x>=0 && (g.group==GROUP_WATERWELL || g.group==GROUP_MARKET)) target=hunger;
  if(supplies.x>=0 && (isWarehouseGroup(g.group) || g.group==GROUP_DELIVERY_HUB)) target=supplies;
  if(outage.x>=0 && (g.group==GROUP_WINDMILL || g.group==GROUP_SUBSTATION)) target=outage;
  MapPoint best(-1,-1);std::vector<MapPoint> bestRoute;int bestScore=inf;
  for(int y=y0;y+g.size<=y1;++y)for(int x=x0;x+g.size<=x1;++x){
   const int distance = std::abs(x-target.x)+std::abs(y-target.y);
   if(distance*2 > bestScore) continue;
   const MapPoint p(x,y);
   if(g.group==GROUP_DACHA && (valueAt(p)<60 || w.map(p)->pollution>=100)) continue;
   if(g.group>=GROUP_VILLA && g.group<=GROUP_RESIDENTIAL_TOWER) {
     const int minimum=g.group==GROUP_RESIDENTIAL_TOWER ? 85 : g.group==GROUP_LUXURY_HOME ? 78 : 75;
     if(valueAt(p)<minimum || w.map(p)->pollution>=100 || !isDistrict(p,DIST_GENTRIFY)) continue;
     if(g.group!=GROUP_VILLA && !std::any_of(existing.begin(),existing.end(),[&](const Construction* c) {
       const auto* stop=dynamic_cast<const TransitFacility*>(c);
       return stop && stop->active && std::abs(x-stop->point.x)+std::abs(y-stop->point.y)<=8;
     })) continue;
   }
   bool clear=true;int dry=0, roadReserve=0;
   for(int j=0;j<g.size&&clear;++j)for(int i=0;i<g.size;++i){auto*t=w.map(p.e(i).s(j));if(!t->is_bare()||t->reportingConstruction||isDistrict(p.e(i).s(j),DIST_HERITAGE) ||
      (g.group>=GROUP_VILLA && g.group<=GROUP_RESIDENTIAL_TOWER && !isDistrict(p.e(i).s(j),DIST_GENTRIFY))) {
       clear=false;break;
     }dry+=!(t->flags&FLAG_HAS_UNDERGROUND_WATER);roadReserve+=corridor(x+i,y+j);}
   if(!clear||(g.group==GROUP_WATERWELL&&dry)||!g.can_build_here(w,p,message))continue;
   int id=ring(p,g.size);if(id<0)continue;auto route=path(id);if(!route.empty()&&(!allowRoad||int(route.size())>mayorRoadTilesPerMonth()-mayorRoadsMonth))continue;
   if(std::any_of(route.begin(),route.end(),[&](MapPoint tile) {
     return tile.x>=x && tile.x<x+g.size && tile.y>=y && tile.y<y+g.size;
   })) continue;
   int cost=g.getCosts(w)+int(route.size())*road.getCosts(w);if(cost > available || (need.planned && cost > planBudgetYear - mayorSpent)) continue;
   int score=distance*2+int(route.size())*5+roadReserve*18;
   if(g.group==GROUP_ORGANIC_FARM)score+=dry*10;
   if(GROUP_IS_RESIDENCE(g.group)) {
     score+=w.map(p)->pollution/20+(100-valueAt(p))/4;
     if(!isDistrict(p,DIST_RESIDENTIAL)) score+=20;
   } else if(g.group==GROUP_INDUSTRY_H || g.group==GROUP_COAL_POWER ||
             g.group==GROUP_OIL_REFINERY || g.group==GROUP_TIP) {
     bool inResidential=false;
     for(int dy=0;dy<g.size;++dy)
       for(int dx=0;dx<g.size;++dx)
         inResidential |= isDistrict(p.e(dx).s(dy),DIST_RESIDENTIAL);
     if(inResidential) continue;
   }
   // Avoid merging all new bus coverage onto one stop.
   if(g.group==GROUP_BUS_STOP)for(auto*c:existing)if(c->constructionGroup->group==GROUP_BUS_STOP&&std::abs(c->point.x-x)+std::abs(c->point.y-y)<10)score+=1000;
   if(score<bestScore){best=p;bestScore=score;bestRoute=std::move(route);}
  }
  if(best.x<0){if(blocked.empty())blocked=g.name+" needs a buildable site with an affordable access route";continue;}
  // Preflight the entire road project. No player building is demolished or replaced.
  bool valid=true;for(auto p:bestRoute)valid&=!isDistrict(p,DIST_HERITAGE) && road.can_build_here(w,p,message);if(!valid)continue;
  int before=w.total_money;
  try {
    for(auto p : bestRoute) w.buildConstruction(road,p);
    w.buildConstruction(g,best);
    account(before,g,best,need.why,int(bestRoute.size()));
    if(need.planned) planSpent += std::max(0,before-w.total_money);
    return 1;
  }
  catch(const Message::Exception&){mayorSpent+=std::max(0,before-w.total_money);report="Project deferred after ordinary construction checks.";return 0;}
 }
 // Upgrade loaded dirt tracks when road technology and cash permit, rather than adding idle factories.
 if(allowRoad&&w.tech_level>=roadConstructionGroup.tech)for(auto*c:existing)if(c->constructionGroup->group==GROUP_TRACK){auto*t=static_cast<Transport*>(c);bool loaded=false;for(int k=0;k<STUFF_COUNT;++k)loaded|=t->trafficCount[k]>t->constructionGroup->commodityRuleCount[k].maxload*3/4&&t->trafficCount[k]>0;MapPoint p=c->point;if(loaded&&roadConstructionGroup.getCosts(w)<=available&&roadConstructionGroup.can_build_here(w,p,message)){int before=w.total_money;w.buildConstruction(roadConstructionGroup,p);account(before,roadConstructionGroup,p,"upgrade a congested track",0);builtRoad=true;return 1;}}
 report=blocked.empty()?"Monitoring supplies, housing demand and service operation. No justified affordable project this month.":"Waiting: "+blocked+". Other priorities checked; treasury $"+std::to_string(w.total_money)+".";
 return 0;
}
