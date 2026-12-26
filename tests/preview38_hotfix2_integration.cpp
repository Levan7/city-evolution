// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <stdexcept>

static void require(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
static int id(const World& w,MapPoint p){return p.y*w.map.len()+p.x;}
static void advance(World& w,CivicLandmark& hall,int days) {
  for(int i=0;i<days;++i) {
    ++w.total_time;
    w.civic.update(w);
    if(!w.civic.burningAt(id(w,hall.point))) hall.update();
  }
}
static void landmark(bool highTech,bool unrest,bool parliament,bool saveReload) {
  auto w=new_barren_city(50);
  w->total_money=10000000;
  w->tech_level=parliament?MAX_TECH_LEVEL:0;
  w->buildConstruction(parliament?parliamentGroup:cityHallGroup,{20,20});
  auto* hall=static_cast<CivicLandmark*>(w->map({20,20})->construction);
  w->tech_level=highTech?MAX_TECH_LEVEL:0;
  w->civic.budget[CivicServices::FIRE]=0;
  require(w->civic.beginFire(*w,*hall),"landmark ignition");
  hall->unrestFire=unrest;
  advance(*w,*hall,120);
  require(hall->ruined && w->civic.burningAt(id(*w,hall->point)),"unanswered landmark fire destroys building");
  if(saveReload) {
    // Recreate the historical stuck-fire state (timer reset while ruined).
    w->civic.incidents.front().age=1;
    auto path=std::filesystem::temp_directory_path()/"ce-hf2-fire.scn.gz";
    w->save(path);
    w=World::load(path);
    std::filesystem::remove(path);
    hall=static_cast<CivicLandmark*>(w->map({20,20})->construction);
    require(hall->ruined && w->civic.burningAt(id(*w,hall->point)),"active ruined landmark survives save");
  }
  advance(*w,*hall,300);
  require(!hall->ruined && !w->civic.burningAt(id(*w,hall->point)),"landmark burns out and rebuilds without crew");
  require(hall->modern==(parliament||(highTech&&unrest)),"historical architecture preserved except high-tech destructive unrest");
}
int main(){
 try {
  initializeModules();
  auto w=new_barren_city(50);
  w->tech_level=0;w->total_money=1000000;
  require(fireStationConstructionGroup.tech==MAX_TECH_LEVEL/100 && !fireStationConstructionGroup.can_build(*w),"fire station locked at zero tech");
  w->tech_level=fireStationConstructionGroup.tech-1;
  require(!fireStationConstructionGroup.can_build(*w),"fire station locked immediately before unlock");
  w->tech_level=fireStationConstructionGroup.tech;
  require(fireStationConstructionGroup.can_build(*w),"fire station available at one percent tech");
  w->buildConstruction(fireStationConstructionGroup,{15,20});
  w->buildConstruction(cityHallGroup,{20,20});
  auto* hall=static_cast<CivicLandmark*>(w->map({20,20})->construction);
  auto* station=w->map({15,20})->construction;
  station->commodityCount[STUFF_LABOR]=100;station->commodityCount[STUFF_GOODS]=100;
  require(w->civic.beginFire(*w,*hall),"nearby fire call");
  advance(*w,*hall,150);
  require(!hall->ruined&&!w->civic.burningAt(id(*w,hall->point)),"nearby early fire station saves landmark");
  landmark(false,true,false,false);
  landmark(true,true,false,true);
  landmark(true,false,false,false);
  landmark(true,true,true,false);
  auto debt=new_barren_city(50);debt->total_money=1;
  for(int i=0;i<20;++i) {
    debt->expense(2,debt->stats.expenses.construction);
    debt->income(2,debt->stats.income.income_tax);
  }
  require(!debt->popMessage(),"no modal debt warning on repeated crossing");
  require(std::count(debt->evolution.news.begin(),debt->evolution.news.end(),
    "Treasury in debt: review the Finance Advisor and budget.")==1,"debt notice deduplicated");
  bool rejected=false;
  try { debt->expense(10,debt->stats.expenses.construction,false); }
  catch(const Message::Exception&) { rejected=true; }
  require(rejected&&debt->total_money==1,"unaffordable purchase remains blocked");
  auto burned=new_barren_city(50);burned->total_money=1000000;burned->tech_level=MAX_TECH_LEVEL;
  burned->civic.budget[CivicServices::FIRE]=0;
  burned->buildConstruction(potteryConstructionGroup,{20,20});
  burned->map({20,20})->construction->torch();
  for(int day=1;day<=601;++day){burned->total_time=day;burned->civic.update(*burned);}
  require(burned->map({20,20})->construction->constructionGroup->group==GROUP_FIRE,"ordinary fire destroys building");
  for(int day=0;day<FIRE_LENGTH+AFTER_FIRE_LENGTH+2&&burned->map({20,20})->construction;++day)
    burned->map({20,20})->construction->update();
  require(!burned->map({20,20})->construction,"ordinary fire and smoke expire naturally");
  std::cout<<"PASS early firefighting, finite fires, historical reconstruction and non-modal debt notices\n";
 }catch(const Message::Exception& e){std::cerr<<e.getMessage()->str()<<'\n';return 1;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
