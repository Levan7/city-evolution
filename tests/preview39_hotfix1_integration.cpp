// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include <iostream>
#include <stdexcept>

static void require(bool pass,const char* why) {
  if(!pass) throw std::runtime_error(why);
}
static int tileId(const World& w,MapPoint p) {return p.y*w.map.len()+p.x;}

static void unrest() {
  auto w=new_barren_city(50);
  w->total_money=1000000;
  w->tech_level=0;
  w->buildConstruction(cityHallGroup,{20,20});
  auto* hall=static_cast<CivicLandmark*>(w->map({20,20})->construction);
  const int id=tileId(*w,hall->point);
  w->stats.population.housed_m.stat=100;
  w->evolution.approval=0;
  w->tech_level=fireStationConstructionGroup.tech-1;
  int protests=0;
  for(int month=1;month<=100;++month) {
    w->total_time=month*NUMOF_DAYS_IN_MONTH;
    hall->update();
    protests+=hall->protesting();
    require(!w->civic.burningAt(id) && !hall->unrestFire && hall->unrestRisk==0,
      "Unrest fire occurred before fire station unlock");
  }
  require(protests>0,"Protests must still occur before fire station unlock");

  // Reach the actual fire unlock without building a station. Run genuine
  // protest rolls (no manually forced ignition); the lack of a station
  // must not protect the landmark from deliberate fires.
  w->tech_level=fireStationConstructionGroup.tech;
  for(int month=101;month<=300 && !w->civic.burningAt(id);++month) {
    w->total_time=month*NUMOF_DAYS_IN_MONTH;
    hall->update();
  }
  require(w->civic.burningAt(id) && hall->unrestFire,"Natural unrest fails to ignite an unprotected hall");
  for(int day=0;day<120;++day) {
    ++w->total_time;
    hall->update();
    w->civic.update(*w);
  }
  require(hall->ruined && w->civic.burningAt(id),"Unanswered protest fire must destroy the hall");
  for(int day=0;day<150;++day) {
    ++w->total_time;
    hall->update();
    w->civic.update(*w);
  }
  require(!hall->ruined && !hall->modern && !w->civic.burningAt(id),
    "Low-tech Gothic hall must rebuild after natural burnout");
  // An ordinary fire must not be relabelled as unrest by monthly rolls.
  w->tech_level=MAX_TECH_LEVEL;
  require(w->civic.beginFire(*w,*hall),"Ordinary fire ignition");
  for(int month=0;month<20;++month) {
    w->total_time+=NUMOF_DAYS_IN_MONTH;
    hall->update();
    require(!hall->unrestFire,"Ordinary fire relabelled as a political fire");
  }
  w->civic.incidents.clear();
  w->total_time=(w->total_time/NUMOF_DAYS_IN_MONTH+1)*NUMOF_DAYS_IN_MONTH;
  // A new, genuine political fire at high technology must modernize the
  // same historical site when no firefighters are built.
  for(int month=0;month<200 && !w->civic.burningAt(id);++month) {
    hall->update();
    if(!w->civic.burningAt(id)) w->total_time+=NUMOF_DAYS_IN_MONTH;
  }
  require(w->civic.burningAt(id) && hall->unrestFire,"High-tech natural unrest did not ignite");
  for(int day=0;day<270;++day) {
    ++w->total_time;
    hall->update();
    w->civic.update(*w);
  }
  require(hall->modern && !hall->ruined && !w->civic.burningAt(id),
    "Destructive high-tech unrest must rebuild a modern city hall");
}
static void corruption() {
  auto w=new_barren_city(50);
  w->total_money=1000000;
  w->tech_level=policeGroup.tech-1;
  require(policeGroup.tech==MAX_TECH_LEVEL/200 && !policeGroup.can_build(*w),"Police must unlock at 0.5%");
  w->civic.budget[CivicServices::POLICE]=0;
  w->civic.corruptionMonths=2; // legacy pre-unlock grace counter
  const auto balance=w->total_money;
  for(int month=0;month<100;++month)
    w->civic.lawAndFinance(*w,100,0,0,0,0);
  require(!w->civic.policeAvailable(*w) && w->civic.corruptionMonths==0 &&
    !w->civic.missingFunds && !w->civic.corruptionNoticePending &&
    !w->stats.expenses.corruption.acc && w->total_money==balance,
    "Locked police generated corruption losses or notice");
  w->tech_level=policeGroup.tech;
  require(policeGroup.can_build(*w) && w->civic.policeAvailable(*w),"Police unavailable at unlock");
  for(int month=0;month<2;++month) w->civic.lawAndFinance(*w,100,0,0,0,0);
  require(w->civic.corruptionMonths==2 && !w->civic.missingFunds,"Grace period started before unlock");
  for(int month=0;month<100 && !w->civic.missingFunds;++month)
    w->civic.lawAndFinance(*w,100,0,0,0,0);
  require(w->civic.missingFunds>0 && w->civic.corruptionNoticePending &&
    w->stats.expenses.corruption.acc==w->civic.missingFunds,"Post-unlock corruption does not work");
  const int lost=w->civic.missingFunds;
  // Do not silently erase already-accounted losses when tech falls.
  w->tech_level=policeGroup.tech-1;
  w->civic.lawAndFinance(*w,100,0,0,0,0);
  require(w->civic.missingFunds==lost && w->civic.corruptionMonths==0,"Existing ledger changed below unlock");
  const auto report=w->evolution.advisorReports(*w)[SAFETY];
  require(report.headline=="Building the foundations of public safety",
    "Corruption warning appeared in advisor briefing before police unlock");
  for(const auto& issue:report.issues)
    require(issue.title!="Corruption","Corruption issue appeared before police unlock");
  w->tech_level=policeGroup.tech;
  w->buildConstruction(policeGroup,{20,20});
  w->tech_level=0;
  require(w->civic.policeAvailable(*w),"Existing police station lost availability after technology decline");
  w->civic.budget[CivicServices::POLICE]=100;
  w->civic.lawAndFinance(*w,100,0,0,0,1);
  require(w->civic.missingFunds<lost,"Police investigation must still recover money");
}
int main() {
  try {
    initializeModules();
    unrest();
    corruption();
    std::cout<<"PASS natural civic unrest, unlock gates, burnout, reconstruction and corruption grace period\n";
  } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
