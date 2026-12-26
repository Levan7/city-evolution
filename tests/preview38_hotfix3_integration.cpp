// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include <iostream>
#include <stdexcept>
static void require(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
int main() {
  initializeModules();
  // Exercise the leak both with and without the next simulated day, and
  // with another building already occupying the same tile.
  for(int round=0;round<12;++round) {
    auto world=new_barren_city(50);
    world->total_money=10000000;
    world->tech_level=MAX_TECH_LEVEL;
    const MapPoint p{12,12};
    world->buildConstruction(schoolConstructionGroup,p);
    world->buildConstruction(marketConstructionGroup,{20,20});
    world->buildConstruction(roadConstructionGroup,{18,18});
    world->bulldozeArea(p);
    world->bulldozeArea({20,20});
    world->bulldozeArea({18,18});
    require(!world->map(p)->construction,"school still attached after bulldoze");
    world->buildConstruction(schoolConstructionGroup,p);
    auto* replacement=world->map(p)->construction;
    if(round%2==0) world->do_time_step();
    require(world->map(p)->construction==replacement,"replacement removed by deferred deletion");
    // Closing the world now must release both dead and live buildings exactly once.
  }
  std::cout<<"PASS repeated close after demolition and same-tile replacement\n";
}
