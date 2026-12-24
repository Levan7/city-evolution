// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include "lincity/freight.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>

static void require(bool good,const char* why) { if(!good) throw std::runtime_error(why); }

int main() {
  try {
    initializeModules();
    auto w=new_barren_city(100);
    w->total_money=1000000;
    w->tech_level=0;
    w->buildConstruction(gothicHomeGroup,{12,12});
    auto* home=static_cast<Residence*>(w->map({12,12})->construction);
    require(home->max_population==80,"Gothic home capacity");
    home->local_population=40;
    require(CityEvolution::goodsReadiness(*w)==0,"empty occupied home readiness");
    home->commodityCount[STUFF_GOODS]=5;
    require(CityEvolution::goodsReadiness(*w)==500,"half an essential household purchase");
    w->buildConstruction(trackConstructionGroup,{11,12});
    auto* track=w->map({11,12})->construction;
    track->commodityCount[STUFF_GOODS]=track->constructionGroup->commodityRuleCount[STUFF_GOODS].maxload;
    require(CityEvolution::goodsReadiness(*w)==500,"transport storage must not change consumer readiness");
    home->commodityCount[STUFF_GOODS]=10;
    require(CityEvolution::goodsReadiness(*w)==1000,"fully supplied home readiness");
    require(GOODS_MAKE_TECH_SCHOOL==30 && UNIVERSITY_GOODS==150,"education goods balance");
    require(w->evolution.addDistrict(*w,CityEvolution::DIST_RESIDENTIAL,10,10,20,20,"Old town"),"new residential district");
    w->evolution.districtOutlines=false;

    w->buildConstruction(cityHallGroup,{30,30});
    auto* hall=dynamic_cast<CivicLandmark*>(w->map({30,30})->construction);
    require(hall && !hall->modern && !cityHallGroup.can_build(*w),"Gothic city hall and unique limit");
    require(!parliamentGroup.can_build(*w),"Parliament technology gate");
    w->tech_level=MAX_TECH_LEVEL/4;
    hall->update();
    require(!hall->modern && !gothicHomeGroup.can_build(*w),"historic hall preserved during era transition");
    require(home->constructionGroup->group==GROUP_GOTHIC_HOME,"existing heritage home preserved");
    w->tech_level=MAX_TECH_LEVEL*60/100;
    w->buildConstruction(parliamentGroup,{40,40});
    auto* parliament=dynamic_cast<CivicLandmark*>(w->map({40,40})->construction);
    require(parliament && !parliamentGroup.can_build(*w),"Parliament unique limit");
    hall->torch();
    hall->unrestFire=true; // simulate an unrest-caused fire
    const int id=30*w->map.len()+30;
    require(w->civic.burningAt(id),"real civic fire incident");
    w->civic.forceBurn=id;
    hall->torch();
    w->civic.forceBurn=-1;
    require(hall->ruined && !hall->protesting(),"ruined landmark keeps the same footprint");
    for(auto& incident:w->civic.incidents) if(incident.target==id) incident.severity=0;
    for(int day=0;day<30;++day) hall->update();
    require(!hall->ruined && hall->modern,"reconstruction after suppression");
    w->total_time=100;
    parliament->protestUntil=130;
    require(parliament->protesting(),"active protest");
    const auto path=std::filesystem::temp_directory_path()/"city-evolution-preview35.scn.gz";
    w->save(path);
    auto loaded=World::load(path);
    std::filesystem::remove(path);
    require(!loaded->evolution.districtOutlines &&
      loaded->evolution.isDistrict({12,12},CityEvolution::DIST_RESIDENTIAL),"district type and view preference survive load");
    auto* savedHall=dynamic_cast<CivicLandmark*>(loaded->map({30,30})->construction);
    auto* savedParliament=dynamic_cast<CivicLandmark*>(loaded->map({40,40})->construction);
    require(savedHall && savedHall->modern && !savedHall->ruined && savedParliament &&
      savedParliament->protesting(),"landmark state survives load");
    city_settings empty; empty.with_village=false; empty.without_trees=true;
    for(int size : {150,200,300,400}) {
      auto map=create_new_city(&empty,size,true,0);
      require(map->map.constructions.empty(),"coastal empty world");
      for(int x=1;x<size-1;++x)
        require(map->map({x,size-3})->is_river(),"continuous navigable coastal band");
    }
    auto barren=new_barren_city(150);
    for(const auto& t:barren->map) require(!t.is_water(),"barren sandbox must stay dry");
    std::cout<<"PASS Preview 35 goods, architecture, civic incidents, restoration, districts, saved state and coastal map checks\n";
    return 0;
  } catch(const Message::Exception& ex) {
    std::cerr<<ex.getMessage()->str()<<'\n';return 1;
  } catch(const std::exception& ex) {
    std::cerr<<ex.what()<<'\n';return 1;
  }
}
