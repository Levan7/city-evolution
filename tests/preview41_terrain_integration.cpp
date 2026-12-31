// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/terrain.hpp"
#include "lincity-ng/TerrainProjection.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <stdexcept>

static void require(bool value,const char* message) {
  if(!value) throw std::runtime_error(message);
}
int main() try {
  initializeModules();
  for(int size:{50,100,150}) {
    city_settings settings;
    settings.with_village=true;
    settings.natural_relief=true;
    settings.terrain_seed=275930;
    seedWorldGeneration(91382);
    auto w=new_temperate_city(&settings,size);
    require(w->map.reliefEnabled,"natural relief disabled");
    int raised=0;
    for(const auto& tile:w->map) {
      raised+=tile.relief>0;
      require(tile.relief>=0 && tile.relief<=Terrain::maxLevel,"height out of bounds");
      require(!tile.is_water() || tile.relief==0,"water raised");
      for(auto q:{tile.point.e(),tile.point.s()}) if(w->map.is_inside(q))
        require(std::abs(tile.relief-w->map(q)->relief)<=1,"ungraded edge");
    }
    require(raised>0,"natural world lacks hills");
    for(const auto* c:w->map.constructions)
      require(Terrain::levelFootprint(w->map,c->point,c->constructionGroup->size),"starter footprint split");
    settings.natural_relief=false;
    seedWorldGeneration(91382);
    auto flat=new_temperate_city(&settings,size);
    require(!flat->map.reliefEnabled,"classic map is not default");
    for(const auto& t:flat->map) {
      require(t.relief==0,"classic land raised");
      require(t.is_water()==w->map(t.point)->is_water(),"relief changed river topology");
      require(t.ground.altitude==w->map(t.point)->ground.altitude &&
        t.ground.water_alt==w->map(t.point)->ground.water_alt,"relief changed underlying hydrology");
    }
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
  require(!residenceLLConstructionGroup.can_build_here(*w,p,problem),"construction on uneven ground");
  Terrain::edit(*w,p,Terrain::Edit::Lower);
  require(Terrain::levelFootprint(w->map,p,2),"flattening failed");
  w->buildConstruction(residenceLLConstructionGroup,p);
  auto* home=static_cast<Residence*>(w->map(p)->construction);
  home->local_population=20;
  Terrain::edit(*w,p,Terrain::Edit::Raise);
  require(w->map(p)->relief==0,"building terrain modified");
  require(Terrain::addCastle(*w,1234),"castle missing on clear map");
  const auto castle=w->map.castle;
  require(w->map(castle)->haunted && !w->map(castle)->is_bare(),"landmark not reserved");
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
    saved->map.castle==castle && saved->map.castleVisit==p && saved->map(castle)->haunted,
    "relief or landmark lost during save round trip");
  for(int height=0;height<=Terrain::maxLevel;++height) {
    const MapPoint sample(12,9);
    const float px=(sample.x-sample.y)*64.f;
    const float py=(sample.x+sample.y+1)*32.f-height*Terrain::pixelStep;
    require(TerrainProjection::pick(px,py,128,64,[&](MapPoint q){return q==sample?height:-1;})==sample,
      "elevated tile centre selection");
  }
  std::cout<<"PASS classic and natural maps, construction, terrain edits, castle, visitors, saves and picking\n";
  return 0;
} catch(const Message::Exception& ex) {
  std::cerr<<ex.getMessage()->str()<<'\n';return 1;
} catch(const std::exception& ex) {
  std::cerr<<ex.what()<<'\n';return 1;
}
