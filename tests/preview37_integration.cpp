// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include <filesystem>
#include <iostream>
#include <set>
#include <stdexcept>

using CE=CityEvolution;
static void check(bool condition,const std::string& message) {
  if(!condition) throw std::runtime_error(message);
}
static auto town() {
  auto w=new_barren_city(50);
  w->tech_level=MAX_TECH_LEVEL;
  w->total_money=5000000;
  for(int x=3;x<45;++x) w->buildConstruction(roadConstructionGroup,{x,9});
  return w;
}
static auto reload(World& w) {
  auto path=std::filesystem::path("preview37-roundtrip.scn.gz");
  w.save(path);
  auto copy=World::load(path);
  std::filesystem::remove(path);
  return copy;
}
static void testCabinet() {
  auto w=town();
  auto& e=w->evolution;
  auto original=e.advisorReports(*w);
  std::set<int> portraits;
  for(const auto& r:original) {
    check(!r.name.empty() && !r.office.empty() && !r.summary.empty() && !r.guidance.empty(),"Incomplete briefing");
    portraits.insert(r.portrait);
  }
  check(portraits.size()==9 && CE::departmentFor(GROUP_HOSPITAL)==MEDICINE &&
    CE::departmentFor(GROUP_BUS_STOP)==MOBILITY && CE::departmentFor(GROUP_COURTHOUSE)==SAFETY &&
    CE::departmentFor(GROUP_BANK)==FINANCES && CE::departmentFor(GROUP_SAWMILL)==ECONOMY,"Department coverage");
  for(auto vote:{60,59,49,39}) {
    auto old=e.advisorReports(*w);
    ++e.electionCount;
    e.lastVote=vote;
    int expected=vote==60?0:vote==59?2:vote==49?4:7;
    check(e.appointAdvisors()==expected,"Appointment threshold");
    auto now=e.advisorReports(*w);
    int changed=0;
    for(int i=0;i<DEPARTMENTS;++i) {
      changed+=old[i].portrait!=now[i].portrait;
      check((old[i].name==now[i].name)==(old[i].portrait==now[i].portrait),"Wrong portrait");
    }
    check(changed==expected && now[LEARNING].portrait==original[LEARNING].portrait &&
      now[UTILITIES].portrait==original[UTILITIES].portrait,"Cabinet turnover");
  }
  check(reload(*w)->evolution.advisorSeats==e.advisorSeats,"Appointments lost");
}
static void testPlans() {
  for(int focus=1;focus<=CE::LAST_FOCUS;++focus) {
    auto w=town();
    auto& e=w->evolution;
    e.mayorMode=0;
    e.mayorPace=1;
    e.setMayorScopeZone(*w,10,3,39,22);
    const int original=w->total_money;
    e.suggestFocus(*w,focus);
    check(w->total_money==original && !e.mayorMode && e.planState==CE::PLAN_PROPOSED,"Draft spent money");
    e.approvePlan(*w);
    e.suggestFocus(*w,focus%CE::LAST_FOCUS+1);
    check(e.planState==CE::PLAN_ACTIVE && e.planFocus==focus && e.mayorMode==2 &&
      e.planBudgetYear>0 && e.mayorScope==2,"Approval did not grant scoped authority");
    auto copy=reload(*w);
    auto& mayor=copy->evolution;
    check(mayor.projects[0].group==e.projects[0].group && mayor.projects[1].target==e.projects[1].target &&
      mayor.planFocus==focus && mayor.mayorMode==2,"Plan lost on save");
    mayor.runMayor(*copy);
    check(mayor.planSpent>0 && mayor.planSpent==original-copy->total_money &&
      mayor.planSpent<=mayor.planBudgetYear,std::string("No funded project for ")+CE::focusName(focus)+" "+mayor.mayorReport);
    for(auto* b:copy->map.constructions) if(b->constructionGroup->group!=GROUP_ROAD)
      check(b->point.x>=10 && b->point.x+b->constructionGroup->size<=40 && b->point.y>=3 &&
        b->point.y+b->constructionGroup->size<=23,"Construction outside zone");
    mayor.mayorMode=0;
    int remaining=copy->total_money;
    mayor.runMayor(*copy);
    check(copy->total_money==remaining,"Mayor ignored revocation");
  }
  auto w=town();
  auto& e=w->evolution;
  e.suggestFocus(*w,CE::FOCUS_SAFETY);
  e.mayorServices=false;
  e.approvePlan(*w);
  e.runMayor(*w);
  check(!e.planSpent && e.planProgress(*w).find("switches")!=std::string::npos,"Blocked services bypassed");
  e.mayorServices=true;
  e.adjustPlanBudget(*w,100000);
  e.runMayor(*w);
  check(w->stats.groupCount[GROUP_POLICE]==1 && w->stats.groupCount[GROUP_COURTHOUSE]==1 &&
    e.planProgress(*w).find("2/2")!=std::string::npos,"Two targets not completed");
  w->total_time+=CE::PLAN_YEARS*NUMOF_DAYS_IN_YEAR;
  e.updatePlan(*w);
  check(e.plansSucceeded==1 && !e.mayorMode && e.mayorBudget==10000,"Failed review or restoration");
  e.projects[0].group=GROUP_FIRE;
  bool rejected=false;
  try { reload(*w); } catch(const std::exception&) { rejected=true; }
  std::filesystem::remove("preview37-roundtrip.scn.gz");
  check(rejected,"Invalid plan accepted");
}
static void testCalendar() {
  for(bool full:{false,true}) {
    auto w=town();
    auto& e=w->evolution;
    e.fullAutonomy=full;
    e.mayorMode=full ? 2 : 0;
    e.mayorPace=1;
    e.nextElection=1;
    e.approval=5;
    e.suggestFocus(*w,CE::FOCUS_TRANSIT);
    e.approvePlan(*w);
    for(int day=0;day<=NUMOF_DAYS_IN_MONTH;++day) w->do_time_step();
    check(e.electionCount==1 && e.advisorSeats && e.planState==CE::PLAN_ACTIVE,"Election disrupted active plan");
    check(w->stats.groupCount[GROUP_BUS_STOP]>=1 && e.planSpent>0,"Calendar did not execute approved plan");
    check(e.mayorSpent<=e.planBudgetYear,"Exceeded active plan cap");
  }
}
static void testAmbulance() {
  auto w=town();
  w->buildConstruction(healthCentreConstructionGroup,{3,10});
  w->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_HOSPITAL),{18,10});
  w->buildConstruction(residenceLLConstructionGroup,{28,10});
  static_cast<Residence*>(w->map({28,10})->construction)->local_population=35;
  const int home=528;
  auto& c=w->civic;
  c.budget[CivicServices::HEALTH]=0;
  w->total_time=5;
  w->flu.households[home].infectious[0]=1;
  w->flu.recount();
  w->flu.update(*w);
  c.update(*w);
  check(c.units.empty() && c.incidents.size()==1,"Single patient or funding rule");
  c.budget[CivicServices::HEALTH]=100;
  w->total_time=10;
  c.update(*w);
  check(c.units.size()==1 && c.units.front().home==518 && c.units.front().kind==CivicServices::MEDICAL_CALL,
    "Regional hospital should answer the nearer call");
  check(w->evolution.advisorReports(*w)[MEDICINE].summary.find("Crews out (including returns): 1")!=std::string::npos,"Crew missing from briefing");
  auto back=reload(*w);
  check(back->civic.save()==c.save(),"Lost route");
  bool moved=false,returned=false;
  for(int day=11;day<100;++day) {
    back->total_time=day;
    back->civic.update(*back);
    for(const auto& u:back->civic.units) {
      moved|=u.step>0 && !u.returning;
      returned|=u.returning;
    }
  }
  check(moved && returned && back->civic.units.empty() && !back->flu.infectiousAt(home),"Crew did not treat and return");
}
int main() {
  try {
    initializeModules();
    testCabinet();
    testPlans();
    testCalendar();
    testAmbulance();
    std::cout<<"PASS cabinet, ten approved plans, construction authority, save/load and medical response\n";
    return 0;
  } catch(const Message::Exception& ex) { std::cerr<<ex.getMessage()->str()<<'\n'; }
    catch(const std::exception& ex) { std::cerr<<ex.what()<<'\n'; }
  return 1;
}
