// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include "lincity-ng/NewYear.hpp"
#include <iostream>
#include <set>
#include <stdexcept>

static void check(bool ok,const char* why) {
  if(!ok) throw std::runtime_error(why);
}
static std::tm localDate(int year,int month,int day,int hour,int minute,int second) {
  std::tm t{};
  t.tm_year=year-1900;
  t.tm_mon=month-1;
  t.tm_mday=day;
  t.tm_hour=hour;
  t.tm_min=minute;
  t.tm_sec=second;
  return t;
}
static void midnight() {
  const auto before=localDate(2026,12,31,23,59,59);
  const auto after=localDate(2027,1,1,0,0,0);
  NewYear clock;
  check(!clock.observe(after) && clock.milliseconds()<0,"Loading at midnight replayed fireworks");
  check(!clock.observe(before) && clock.pollInterval()<=100,"Countdown failed");
  check(clock.observe(after) && clock.milliseconds()==0,"No midnight launch");
  clock.advance(1000);
  check(!clock.observe(after) && clock.milliseconds()==1000,"Duplicate show");
  clock.advance(NewYear::duration-1000);
  check(clock.milliseconds()<0,"Show never ended");
  clock.observe(before);
  check(!clock.observe(after),"Clock rollback replayed fireworks");
  clock.observe(localDate(2027,12,31,23,59,57));
  check(clock.observe(localDate(2028,1,1,0,0,1)),"Next year or skipped frame");
  NewYear sleep;
  sleep.observe(before);
  check(!sleep.observe(localDate(2027,1,1,7,30,0)),"Spurious wake-up show");
  check(!sleep.observe(localDate(2027,2,1,0,0,0)),"Ordinary midnight show");
}
static void letters() {
  auto w=new_barren_city(50);
  auto& e=w->evolution;
  w->tech_level=MAX_TECH_LEVEL;
  w->total_money=300000;
  w->people_pool=0;
  e.renameCity("Riverbend");
  const auto empty=e.advisorReports(*w);
  std::set<std::string> headings;
  for(const auto& r:empty) {
    check(!r.headline.empty() && !r.opening.empty() && !r.recommendation.empty(),"Incomplete advisor letter");
    check(!r.summary.empty() && !r.guidance.empty(),"Detailed briefing missing");
    headings.insert(r.headline);
  }
  check(headings.size()==DEPARTMENTS,"Repeated introduction across offices");
  check(empty[PLANNING].opening.find("Riverbend")!=std::string::npos,"Missing city name");
  w->buildConstruction(residenceLLConstructionGroup,{7,7});
  auto& home=static_cast<Residence&>(*w->map({7,7})->construction);
  home.local_population=12;
  home.flags&=~FLAG_FED;
  home.commodityCount[STUFF_FOOD]=home.commodityCount[STUFF_WATER]=0;
  w->map({7,7})->pollution=310;
  w->civic.budget[CivicServices::HEALTH]=0;
  w->civic.sick[357]=1;
  w->civic.missingFunds=320;
  w->transit.disconnected[0]=2;
  w->total_money=-1250;
  e.engNeed=10;
  e.engineers=3;
  auto reports=e.advisorReports(*w);
  for(int i=0;i<DEPARTMENTS;++i)
    check(reports[i].headline!=empty[i].headline,"Advisor ignored changed conditions");
  check(reports[ECONOMY].opening.find("Riverbend")!=std::string::npos &&
        !reports[ECONOMY].issues.front().locations.empty(),"Food issue lost location");
  check(reports[FINANCES].opening.find("$1250")!=std::string::npos &&
        reports[ENVIRONMENTAL].opening.find("310")!=std::string::npos &&
        reports[SAFETY].opening.find("$320")!=std::string::npos &&
        reports[LEARNING].opening.find("7 engineers")!=std::string::npos,"Figures do not match city");
  check(reports[MEDICINE].opening.find("zero")!=std::string::npos,"Unfunded services");
  e.lastVote=30;
  e.appointAdvisors();
  auto elected=e.advisorReports(*w);
  for(int i=0;i<DEPARTMENTS;++i) {
    check((elected[i].recommendation!=reports[i].recommendation)==(i<7),"Wrong advisor voice");
    check(elected[i].summary==reports[i].summary && elected[i].severity==reports[i].severity,
          "Appointment changed the data");
  }
  check(w->total_money==-1250 && e.planState==CityEvolution::PLAN_IDLE && !e.mayorMode,
        "Reading a letter altered the city");
  w->total_money=300000;
  home.flags|=FLAG_FED;
  home.commodityCount[STUFF_FOOD]=home.commodityCount[STUFF_WATER]=1000;
  w->buildConstruction(schoolConstructionGroup,{15,15});
  w->buildConstruction(marketConstructionGroup,{11,11});
  auto& market=*w->map({11,11})->construction;
  market.commodityCount[STUFF_GOODS]=200;
  check(e.advisorReports(*w)[ECONOMY].opening.find("200 goods")!=std::string::npos,
        "Stored goods missing from distribution advice");
}
int main() {
  try {
    initializeModules();
    midnight();
    letters();
    std::cout<<"PASS New Year rollover, once-only fireworks, personal letters and retained reports\n";
    return 0;
  } catch(const Message::Exception& ex) { std::cerr<<ex.getMessage()->str()<<'\n'; }
    catch(const std::exception& ex) { std::cerr<<ex.what()<<'\n'; }
  return 1;
}
