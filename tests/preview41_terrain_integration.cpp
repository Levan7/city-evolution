// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/terrain.hpp"
#include "lincity-ng/TerrainProjection.hpp"
#include "lincity-ng/WaterfallVisual.hpp"
#include "lincity-ng/CityOverview.hpp"
#include "lincity/modules/river_industries.hpp"
#include <vector>
#include <queue>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

static void require(bool value,const char* message) {
  if(!value) throw std::runtime_error(message);
}
// The scenic falls are allowed only on one short, two-tile-wide side
// channel. All original water must stay level and every old shipping route
// must still work using the game's actual marine pathfinder.
static void checkCanyon(World& w, const World& flat, bool expect) {
  std::vector<MapPoint> lips;
  int added=0,source=0,lower=0;
  for(const auto& t:w.map) {
    const auto p=t.point;
    const auto& old=*flat.map(p);
    if(old.is_water()) {
      require(t.is_water() && t.relief==0 && t.is_river()==old.is_river(),
        "original navigable water moved or elevated");
    } else if(t.is_water()) {
      ++added;
      if(t.relief>0) {
        ++source;
        require(!t.is_river() && t.relief==2,"elevated source available to boats");
      } else {
        ++lower;
        require(t.is_river(),"plunge pool disconnected from navigable water");
      }
      require(t.ground.water_alt==t.ground.altitude,"scenic water hydrology invalid");
    }
    require(t.ground.altitude==old.ground.altitude &&
      ((!old.is_water()&&t.is_water()) || t.ground.water_alt==old.ground.water_alt),
      "relief changed existing hydrology");
    for(auto q:{p.e(),p.s(),p.n(),p.w()}) if(Terrain::waterfall(w.map,p,q)) {
      require(!old.is_water() && !flat.map(q)->is_water() &&
        t.relief-w.map(q)->relief==2 && (q==p.e()||q==p.s()),
        "waterfall on original waterway or not front facing");
      lips.push_back(p);
    }
  }
  if(expect) require(lips.size()==2 && added==20 && source==12 && lower==8,
    "expected one complete canyon waterfall");
  require((lips.empty() && added==0) ||
    (lips.size()==2 && added==20 && source==12 && lower==8 &&
      std::abs(lips[0].x-lips[1].x)+std::abs(lips[0].y-lips[1].y)==1),
    "multiple or incomplete canyon waterfalls");
  for(auto lip:lips) {
    // Player water edits use this same connection routine. A high source
    // lake must not become a navigable extension of its lower river.
    w.map.connect_rivers(lip.x,lip.y);
    require(!w.map(lip)->is_river(),"river connection propagated uphill through falls");
  }
  // Sample a far-reaching route in each connected navigable component.
  // The flat map is the pre-relief water graph; the real relief pathfinder
  // must reach the same far endpoint without crossing any height change.
  const int n=w.map.len();
  std::vector<unsigned char> seen(n*n,0);
  auto id=[n](MapPoint p){return p.y*n+p.x;};
  int checked=0;
  for(const auto& t:flat.map) {
    const auto p=t.point;
    if(!openBoatWater(flat,p)||seen[id(p)]) continue;
    std::queue<MapPoint> pending;
    pending.push(p);seen[id(p)]=1;
    MapPoint end=p;
    while(!pending.empty()) {
      end=pending.front();pending.pop();
      for(auto q:{end.e(),end.s(),end.n(),end.w()})
        if(openBoatWater(flat,q)&&!seen[id(q)]) {
          seen[id(q)]=1;pending.push(q);
        }
    }
    if(end==p) continue;
    auto route=waterRoute(w,p,end,n*n,true);
    require(!route.empty() && route.back()==end,"original boat route blocked by relief");
    for(auto q:route) require(w.map(q)->relief==0,"boat route crosses waterfall");
    ++checked;
    // If this component reaches a wide sea exit, it must still do so.
    const auto oldCoast=coastalWaterRoute(flat,p);
    if(!oldCoast.empty()) require(!coastalWaterRoute(w,p).empty(),"port lost ocean route");
  }
  std::cout<<"Canyon: "<<lips.size()<<" adjacent lips, "<<added<<" new water tiles, "
    <<checked<<" original marine components checked\n";
}
int main() try {
  initializeModules();
  require(CityEvolution::departmentFor(GROUP_DRACULA_CASTLE)==PLANNING,"castle absent from planning advisor");
  for(int size:{50,100,150,200}) {
    city_settings settings;
    settings.with_village=true;
    settings.natural_relief=true;
    settings.terrain_seed=275930;
    seedWorldGeneration(91382);
    auto w=new_temperate_city(&settings,size);
    require(w->map.reliefEnabled,"natural relief disabled");
    int raised=0, peak=0, falls=0, plains=0, rockyBanks=0;
    for(const auto& tile:w->map) {
      raised+=tile.relief>0;
      rockyBanks+=Terrain::cascadeBank(w->map,tile.point);
      peak=std::max(peak,tile.relief);
      plains+=!tile.is_water() && tile.relief<=2;
      require(tile.relief>=0 && tile.relief<=Terrain::maxLevel,"height out of bounds");
      if(w->map.is_border(tile.point)) require(tile.relief==0,"map boundary raised");
      for(auto q:{tile.point.e(),tile.point.w(),tile.point.n(),tile.point.s()})
        falls+=Terrain::waterfall(w->map,tile.point,q);
      for(auto q:{tile.point.e(),tile.point.s()}) if(w->map.is_inside(q))
        require(std::abs(tile.relief-w->map(q)->relief)<=
          (tile.is_water() && w->map(q)->is_water()?Terrain::maxWaterDrop:1),"ungraded edge");
    }
    require(raised>0 && peak>=(size>=100?12:4),"natural world lacks substantial mountains");
    require(plains>size*size/12,"not enough buildable plains");
    require(falls<=2,"too many waterfalls");
    if(size>=150) require(falls==2,"scenic waterfall missing");
    if(size>=150) require(rockyBanks>0,"waterfall has no sculpted rocky banks");
    std::cout<<"Terrain "<<size<<": peak "<<peak<<", waterfall edges "<<falls<<", plains "<<plains<<"\n";
    for(const auto* c:w->map.constructions)
      require(Terrain::levelFootprint(w->map,c->point,c->constructionGroup->size),"starter footprint split");
    settings.natural_relief=false;
    seedWorldGeneration(91382);
    auto flat=new_temperate_city(&settings,size);
    require(!flat->map.reliefEnabled,"classic map is not default");
    for(const auto& t:flat->map) {
      require(t.relief==0,"classic land raised");
    }
    checkCanyon(*w,*flat,size>=150);
    for(const auto& t:w->map) if(Terrain::smoothGround(w->map,t.point)) {
      const auto levels=Terrain::surfaceLevels(w->map,t.point);
      for(float h:levels) require(std::abs(h-t.relief)<=1.01f,"corner exceeds safe slope");
      // A shared corner between four open tiles must be identical.
      const auto p=t.point;
      if(Terrain::smoothGround(w->map,p.e()) && Terrain::smoothGround(w->map,p.n()) &&
         Terrain::smoothGround(w->map,p.ne()))
        require(levels[1]==Terrain::surfaceLevels(w->map,p.e())[0],"crack in shared slope");
    }
    if(size>=100) {
      require(Terrain::addCastle(*w,275930),"natural castle site missing");
      require(w->map(w->map.castle)->relief>=peak-5,"castle not placed on a summit");
      if(size==150) {
        const auto path=std::filesystem::temp_directory_path()/"ce-mountain-roundtrip.scn.gz";
        w->save(path);auto reload=World::load(path);std::filesystem::remove(path);
        for(const auto& t:w->map)
          require(t.relief==reload->map(t.point)->relief,"mountain or waterfall height lost");
      }
    }
  }
  // Reproduce the recording's river-delta world size/seed.
  {
    city_settings settings;settings.with_village=true;settings.natural_relief=true;
    settings.supernatural=true;settings.terrain_seed=3599589605u;
    seedWorldGeneration(settings.terrain_seed);
    auto map=new_city(&settings,200);
    int maxHeight=0,waterfalls=0,frontFalls=0,tallFalls=0;
    for(const auto& t:map->map) {
      maxHeight=std::max(maxHeight,t.relief);
      for(auto q:{t.point.e(),t.point.s()}) frontFalls+=Terrain::waterfall(map->map,t.point,q);
      for(auto q:{t.point.e(),t.point.s(),t.point.n(),t.point.w()}) {
        if(Terrain::waterfall(map->map,t.point,q)) {++waterfalls; tallFalls+=t.relief-map->map(q)->relief==2;}
      }
    }
    require(maxHeight>=20 && waterfalls==2 && frontFalls==2 && tallFalls==2,"video seed lacks mountains or one scenic falls");
    require(map->map.is_visible(map->map.castle) && map->map(map->map.castle)->relief>=maxHeight-5,
      "video seed castle not on a mountain");
    settings.natural_relief=false;settings.supernatural=false;
    seedWorldGeneration(settings.terrain_seed);
    auto flat=new_city(&settings,200);
    checkCanyon(*map,*flat,true);
    std::cout<<"Video seed: peak "<<maxHeight<<", waterfall edges "<<waterfalls<<", tall falls "<<tallFalls<<", castle "<<map->map(map->map.castle)->relief<<"\n";
  }
  for(int size:{100,150,200,400}) {
    for(unsigned seed:{123u,98765u}) {
      city_settings settings;settings.with_village=false;settings.natural_relief=true;
      settings.terrain_seed=seed;
      seedWorldGeneration(seed);auto w=new_city(&settings,size);
      settings.natural_relief=false;
      seedWorldGeneration(seed);auto flat=new_city(&settings,size);
      checkCanyon(*w,*flat,size>=150);
    }
  }
  {
    for(int preset:{1,2,3}) {
      city_settings settings;settings.natural_relief=true;settings.relief_level=preset;settings.terrain_seed=275930;
      seedWorldGeneration(91382);auto region=new_temperate_city(&settings,150);
      int peak=0;for(const auto& t:region->map)peak=std::max(peak,t.relief);
      require(peak<=(preset==1?8:preset==2?17:32),"relief preset exceeds maximum");
      require(peak>=(preset==1?3:preset==2?9:18),"relief preset too flat");
    }
    auto farm=new_barren_city(50);farm->map.reliefEnabled=true;farm->total_money=100000;
    for(int y=0;y<4;++y) for(int x=0;x<4;++x) farm->map({10+x,10+y})->relief=4+x+y;
    Message::ptr msg;
    require(organic_farmConstructionGroup.can_build_here(*farm,{10,10},msg),"farm rejected on sloping terrain");
    farm->buildConstruction(organic_farmConstructionGroup,{10,10});
    require(Terrain::levelFootprint(farm->map,{10,10},4) && farm->map({10,10})->getGroup()==GROUP_ORGANIC_FARM,"farm foundation not graded");
    for(int x=20;x<26;++x) {
      farm->map({x,10})->relief=x-20;
      farm->buildConstruction(trackConstructionGroup,{x,10});
    }
    for(int x=20;x<25;++x) {
      auto a=Terrain::surfaceLevels(farm->map,{x,10}),b=Terrain::surfaceLevels(farm->map,{x+1,10});
      require(a[1]==b[0] && a[2]==b[3],"road slope contains a seam");
    }
    auto* start=farm->map({20,10})->construction;
    auto* end=farm->map({25,10})->construction;
    start->commodityCount[STUFF_WATER]=start->constructionGroup->commodityRuleCount[STUFF_WATER].maxload;
    for(int day=0;day<50;++day) for(auto* c:farm->map.constructions)c->trade();
    require(end->commodityCount[STUFF_WATER]>0,"road water failed to propagate");
    farm->tech_level=MAX_TECH_LEVEL;farm->total_money=1000000;
    auto* lake=ConstructionGroup::getConstructionGroup(GROUP_LAKE_RESORT);
    require(lake && !lake->can_build_here(*farm,{30,30},msg),"lake resort accepted without water");
    farm->map({29,30})->setTerrain(GROUP_WATER);
    require(lake->can_build_here(*farm,{30,30},msg),"shoreline resort denied");
    farm->buildConstruction(*lake,{30,30});
    require(farm->stats.groupCount[GROUP_LAKE_RESORT]==1,"lake resort not registered");
    farm->buildConstruction(trackConstructionGroup,{30,29});
    auto* attraction=static_cast<RiverIndustry*>(farm->map({30,30})->construction);
    for(auto stuff:{STUFF_LABOR,STUFF_FOOD,STUFF_WATER,STUFF_GOODS,STUFF_LOVOLT})
      attraction->commodityCount[stuff]=lake->commodityRuleCount[stuff].maxload;
    const int cash=farm->total_money;
    attraction->update();
    require(attraction->operating && farm->total_money>cash && attraction->commodityCount[STUFF_WASTE]>0,"resort did not consume supplies and earn revenue");
    updateRegionalEconomy(*farm);
    require(farm->evolution.tourismProviders>0 && farm->evolution.visitorDemand>0,"resort did not attract tourists");
    std::cout<<"PASS terrain presets, graded farm, joined road ramps, road water and lakeside resort\n";
  }
  {
    // Both bridge axes and all three surface transport types. Approach
    // artwork must not enter the terrain texture mesh, even on raised banks.
    for(auto* group:{&trackConstructionGroup,&roadConstructionGroup,&railConstructionGroup}) {
      for(bool vertical:{false,true}) {
        auto city=new_barren_city(50);city->map.reliefEnabled=true;
        city->total_money=10000000;city->tech_level=MAX_TECH_LEVEL;
        const auto at=[&](int i){return vertical?MapPoint(20,i):MapPoint(i,20);};
        for(int i=10;i<=30;++i) {
          auto* t=city->map(at(i));
          t->relief=std::min(8,std::max(0,std::max(20-i,i-21)));
          if(i>=20&&i<=21) t->setTerrain(GROUP_WATER);
        }
        for(int i=10;i<=30;++i) city->buildConstruction(*group,at(i));
        for(int i=20;i<=21;++i)
          require(city->map(at(i))->is_water() && city->map(at(i))->is_transport() &&
            city->map(at(i))->relief==0,"bridge lost water level or transport");
        for(int i:{19,22}) {
          require(city->map(at(i))->getTopType()>=11 && !Terrain::rampSurface(city->map,at(i)),
            "bridge approach is cropped by terrain mesh");
          require(city->map(at(i))->relief==0,"bridge approach elevation mismatch");
        }
        for(int i=10;i<30;++i) {
          const auto u=at(i),v=at(i+1);
          require(std::abs(city->map(u)->relief-city->map(v)->relief)<=1,
            "stepped bridge approach");
          const auto a=Terrain::surfaceLevels(city->map,u),b=Terrain::surfaceLevels(city->map,v);
          require(vertical?(a[3]==b[0]&&a[2]==b[1]):(a[1]==b[0]&&a[2]==b[3]),
            "bridge or hillside route has a disconnected edge");
        }
        auto saved=std::filesystem::temp_directory_path()/"ce-bridge-grade-roundtrip.scn.gz";
        city->save(saved);auto restored=World::load(saved);std::filesystem::remove(saved);
        for(int i=10;i<=30;++i)
          require(restored->map(at(i))->relief==city->map(at(i))->relief &&
            restored->map(at(i))->getGroup()==city->map(at(i))->getGroup(),
            "bridge grading lost on save/load");
      }
    }
    // A cliff face is a valid route-drag endpoint, not a foundation site.
    const MapPoint cliff(15,15);
    const auto height=[&](MapPoint p){return p==cliff?4:-1;};
    const auto corners=[&](MapPoint){return std::array<float,4>{4,4,4,4};};
    const auto vertices=TerrainProjection::surface(cliff,128,64,4,corners(cliff));
    const float x=(vertices[1].x+vertices[2].x)/2;
    const float y=(vertices[1].y+vertices[2].y)/2+15;
    require(TerrainProjection::pickSurface(x,y,128,64,height,corners)==MapPoint(-1,-1),
      "cliff treated as building top");
    require(TerrainProjection::pickSurface(x,y,128,64,height,corners,true)==cliff,
      "route drag jumps away from cliff");
    require(!TerrainProjection::triangle({30,30},{0,0},{1,1},{2,2}),
      "degenerate terrain triangle erroneously picks unrelated coordinates");
    const auto valid=[](MapPoint p){return p.x>0&&p.x<49&&p.y>0&&p.y<49;};
    require(TerrainProjection::route({8,15},{-1,-1},false,valid).empty(),
      "invalid route endpoint reaches map edge");
    for(bool yFirst:{false,true}) {
      const auto route=TerrainProjection::route({8,15},{15,20},yFirst,valid);
      require(route.size()==13&&route.front()==MapPoint(8,15)&&route.back()==MapPoint(15,20),
        "route preview lost pressed endpoint");
      for(size_t i=1;i<route.size();++i)
        require(std::abs(route[i].x-route[i-1].x)+std::abs(route[i].y-route[i-1].y)==1,
          "disconnected preview path");
    }
    std::cout<<"PASS continuous bridge approaches, both drag axes, cliff picking and save/load\n";
  }
  auto w=new_barren_city(100);
  w->map.reliefEnabled=true;
  w->total_money=1000000;
  w->tech_level=0;
  const MapPoint p(10,10);
  int before=w->total_money;
  Terrain::edit(*w,p,Terrain::Edit::Raise);
  require(w->map(p)->relief==1 && w->total_money==before-Terrain::editCost,"paid terrain edit");
  Terrain::edit(*w,p,Terrain::Edit::Raise);
  require(w->map(p)->relief==1,"steep cliff allowed");
  require(!Terrain::levelFootprint(w->map,p,2),"unsupported building footprint");
  Message::ptr problem;
  require(residenceLLConstructionGroup.can_build_here(*w,p,problem),"moderate slope refused");
  Terrain::edit(*w,p,Terrain::Edit::Lower);
  require(Terrain::levelFootprint(w->map,p,2),"flattening failed");
  w->buildConstruction(residenceLLConstructionGroup,p);
  auto* home=static_cast<Residence*>(w->map(p)->construction);
  home->local_population=20;
  Terrain::edit(*w,p,Terrain::Edit::Raise);
  require(w->map(p)->relief==0,"building terrain modified");
  require(Terrain::addCastle(*w,1234),"castle missing on clear map");
  const auto castle=w->map.castle;
  require(w->map(castle)->construction && w->map(castle)->getGroup()==GROUP_DRACULA_CASTLE &&
    !w->map(castle)->is_bare(),"landmark not registered");
  require(w->stats.groupCount[GROUP_DRACULA_CASTLE]==1,"castle count");
  require(!draculaCastleGroup.can_build(*w),"second castle allowed");
  const int money=w->total_money;
  w->map(castle)->construction->update();
  updateRegionalEconomy(*w);
  require(w->total_money==money && w->evolution.tourismProviders==1 &&
    w->evolution.visitorDemand==4,"castle upkeep or tourism contribution");
  require(!residenceLLConstructionGroup.can_build_here(*w,castle,problem),"castle can be built over");
  w->evolution.regionalEventSeed=0;
  w->total_time=4*NUMOF_DAYS_IN_MONTH;
  Terrain::updateCastle(*w);
  require(w->map.castleVisit==p && home->local_population==20,"visitor not directed to occupied home");
  const auto path=std::filesystem::temp_directory_path()/"ce-preview41-relief.scn.gz";
  Terrain::edit(*w,{30,30},Terrain::Edit::Raise);
  w->save(path);
  auto saved=World::load(path);
  std::filesystem::remove(path);
  require(saved->map.reliefEnabled && saved->map({30,30})->relief==1 &&
    saved->map.castle==castle && saved->map.castleVisit==p &&
    saved->map(castle)->getGroup()==GROUP_DRACULA_CASTLE,
    "relief or landmark lost during save round trip");
  {
    auto fresh=new_barren_city(50);
    fresh->total_money=100000;fresh->tech_level=0;
    require(draculaCastleGroup.can_build(*fresh),"castle unavailable at 0% tech");
    fresh->buildConstruction(draculaCastleGroup,{10,10});
    require(fresh->map.castle==MapPoint(10,10) && fresh->total_money==94000 &&
      fresh->map({14,14})->reportingConstruction==fresh->map({10,10})->construction,
      "manual 5x5 civic castle placement");
    fresh->bulldozeArea({10,10});
    require(!fresh->map.is_visible(fresh->map.castle),"castle reference not cleared");
    updateRegionalEconomy(*fresh);
    require(fresh->evolution.visitorDemand==0,"tourism remains after demolition");
  }
  for(int surface=0;surface<WaterfallVisual::RockFace;++surface) {
    int changed=0,bright=0,clear=0;
    for(int y=0;y<WaterfallVisual::height;++y) for(int x=0;x<WaterfallVisual::width;++x) {
      const auto kind=static_cast<WaterfallVisual::Surface>(surface);
      const auto a=WaterfallVisual::pixel(kind,0,x,y),b=WaterfallVisual::pixel(kind,5,x,y);
      changed+=a!=b;bright+=a[0]>200&&a[3]>120;clear+=a[3]<30;
    }
    require(changed>500 && bright>50 && clear>100,"whitewater texture lacks foam, transparency or motion");
  }
  for(int height=0;height<=Terrain::maxLevel;++height) {
    const MapPoint sample(12,9);
    const float px=(sample.x-sample.y)*64.f;
    const float py=(sample.x+sample.y+1)*32.f-height*Terrain::pixelStep;
    require(TerrainProjection::pick(px,py,128,64,[&](MapPoint q){return q==sample?height:-1;})==sample,
      "elevated tile centre selection");
  }
  {
    // Render/pick exactly the same triangular surface, including its slopes.
    const auto p=MapPoint(12,9);
    const std::array<float,4> corner={11.5f,12.f,12.5f,12.f};
    const auto vertices=TerrainProjection::surface(p,128,64,12,corner);
    const auto point=(TerrainProjection::Point{(vertices[4].x+vertices[1].x+vertices[2].x)/3,
      (vertices[4].y+vertices[1].y+vertices[2].y)/3});
    require(TerrainProjection::pickSurface(point.x,point.y,128,64,
      [&](MapPoint q){return q==p?12:-1;},[&](MapPoint){return corner;})==p,"sloped surface picking");
    // Ensure the elevated overview raster stays within its padded image.
    constexpr int side=148,margin=(Terrain::maxLevel*Terrain::pixelStep+15)/16;
    constexpr int width=CityOverview::width(side),height=CityOverview::height(side)+margin;
    std::vector<std::uint8_t> image(width*height*4+64,0xaa);
    CityOverview::tile(image.data(),width*4,side,0,0,{1,2,3,255},margin,margin,margin);
    CityOverview::tile(image.data(),width*4,side,side-1,side-1,{1,2,3,255},margin,margin,margin);
    require(std::all_of(image.end()-64,image.end(),[](auto c){return c==0xaa;}),"overview writes past image");
  }
  std::cout<<"PASS mountains, waterfalls, flat maps, construction, castle, visitors, saves and sloped picking\n";
  return 0;
} catch(const Message::Exception& ex) {
  std::cerr<<ex.getMessage()->str()<<'\n';return 1;
} catch(const std::exception& ex) {
  std::cerr<<ex.what()<<'\n';return 1;
}
