// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world_setup.hpp"
#include "lincity/world.hpp"
#include <cstdlib>
#include <iostream>
#include <stdexcept>
static void require(bool ok,const char* s) {if(!ok) throw std::runtime_error(s);}
int main() {
  initializeModules();
  std::srand(4137);
  city_settings settings;
  settings.with_village=true;
  auto world=new_city(&settings,100);
  require(!world->map.constructions.empty(),"no starter village");
  require(world->total_money==WorldSetup::villageStartMoney,"wrong starter village reserve");
  world->do_time_step();
  require(world->total_money>0,"new village immediately lost its reserve");
  settings.with_village=false;
  auto empty=new_city(&settings,100);
  require(empty->map.constructions.empty() && empty->total_money==WorldSetup::emptyStartMoney,"empty world changed");
  std::cout<<"PASS starter village reserve and unchanged empty-world budget\n";
}
