// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <limits>

static void require(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
static void supply(Construction* c){c->commodityCount[STUFF_LABOR]=100;c->commodityCount[STUFF_GOODS]=100;}
int main(){
 try{
  initializeModules();
  auto w=new_barren_city(100);w->total_money=1000000;
  w->buildConstruction(cityHallGroup,{30,30});
  auto* hall=static_cast<CivicLandmark*>(w->map({30,30})->construction);
  w->tech_level=MAX_TECH_LEVEL;hall->update();
  require(!hall->modern,"Gothic hall must not spontaneously modernize");
  int id=30*w->map.len()+30;
  // Ordinary fire: even destruction is not a political modernization event.
  require(w->civic.beginFire(*w,*hall),"ordinary fire");
  w->civic.forceBurn=id;hall->torch();w->civic.forceBurn=-1;
  hall->update();require(hall->ruined && hall->rebuildDays==0,"cannot rebuild while burning");
  w->civic.incidents.clear();for(int i=0;i<30;++i)hall->update();
  require(!hall->modern && !hall->ruined,"ordinary fire preserves era");
  // A saved landmark does not modernize, even if it was a protest fire.
  require(w->civic.beginFire(*w,*hall),"unrest fire");
  hall->unrestFire=true;w->civic.incidents.clear();hall->update();
  require(!hall->modern && !hall->unrestFire,"firefighter rescue preserves architecture");
  require(w->civic.beginFire(*w,*hall),"second unrest fire");
  hall->unrestFire=true;w->civic.forceBurn=id;hall->torch();w->civic.forceBurn=-1;
  w->civic.incidents.clear();for(int i=0;i<30;++i)hall->update();
  require(hall->modern && !hall->ruined,"destructive unrest modernizes at high technology");
  require(CivicServices::protestFireRisk(80,0)>CivicServices::protestFireRisk(80,100),"poor policing can escalate peaceful demonstration");
  require(CivicServices::protestFireRisk(10,100)>CivicServices::protestFireRisk(80,100),"approval affects escalation");
  w->buildConstruction(policeGroup,{25,30});supply(w->map({25,30})->construction);
  for(int x=25;x<=30;++x)w->buildConstruction(roadConstructionGroup,{x,29});
  const int protectedRisk=w->civic.policeProtection(*w,{30,30});
  require(protectedRisk>50,"near staffed police protection");
  w->civic.budget[CivicServices::POLICE]=20;
  require(w->civic.policeProtection(*w,{30,30})<protectedRisk,"underfunding reduces protection");
  w->civic.budget[CivicServices::POLICE]=100;
  w->buildConstruction(residenceHLConstructionGroup,{34,25});
  auto* home=static_cast<Residence*>(w->map({34,25})->construction);
  home->local_population=100;home->commodityCount[STUFF_GOODS]=20;
  const int target=25*w->map.len()+34;
  require(w->evolution.addDistrict(*w,CityEvolution::DIST_RESIDENTIAL,33,24,40,29,"Old Quarter"),"district");
  require(w->civic.reportTheft(*w,target),"theft created");
  require(home->commodityCount[STUFF_GOODS]==15&&!w->civic.reportTheft(*w,target),"theft charged only once");
  require(w->evolution.news.front().find("Old Quarter")!=std::string::npos,"news identifies district");
  for(int day=1;day<200&&w->civic.theftsSolved==0;++day){w->total_time=day;w->civic.update(*w);}
  require(w->civic.theftsSolved==1 && home->commodityCount[STUFF_GOODS]>=20,"police recover stolen goods");
  w->buildConstruction(courthouseGroup,{45,25});supply(w->map({45,25})->construction);
  w->buildConstruction(bankGroup,{50,25});supply(w->map({50,25})->construction);
  w->civic.budget[CivicServices::POLICE]=0;
  for(int month=0;month<24&&w->civic.missingFunds==0;++month)w->civic.lawAndFinance(*w,100,0,1,0,0);
  require(w->civic.missingFunds>0&&w->civic.corruptionNoticePending,"corruption loses funds and flags popup");
  require(w->stats.expenses.corruption.acc==w->civic.missingFunds,"loss matches expense ledger");
  const int lost=w->civic.missingFunds;
  w->civic.budget[CivicServices::POLICE]=80;
  w->civic.lawAndFinance(*w,100,0,1,0,1);
  require(w->civic.missingFunds<lost&&-w->stats.income.recovered_funds.acc==lost-w->civic.missingFunds,"recovery ledger matches missing balance");
  require(w->civic.justiceCoverage==100,"staffed court coverage");
  w->civic.bankRate=5;w->civic.lawAndFinance(*w,1000,0,1,1,1);
  const int lowDefaults=w->civic.defaultRate, lowNet=w->civic.lastBankNet;
  w->civic.bankRate=25;w->civic.lawAndFinance(*w,1000,0,1,1,1);
  require(lowNet>0 && w->civic.defaultRate>lowDefaults && w->civic.lastBankNet<lowNet,"excessive rate raises loss and defaults");
  auto path=std::filesystem::temp_directory_path()/"ce-preview36.scn.gz";w->save(path);
  auto loaded=World::load(path);std::filesystem::remove(path);
  require(loaded->civic.save()==w->civic.save(),"law finance save roundtrip");
  require(loaded->stats.expenses.corruption.acc==w->stats.expenses.corruption.acc &&
    loaded->stats.income.bank_interest.acc==w->stats.income.bank_interest.acc,"new financial ledger saved");
  // Version 1 legacy civic state is still accepted.
  CivicServices legacy;legacy.load("1 100 100 100 100 0 0 1 0 15 25000 0 0 0 0 0 1 0 728391 0 0 0",100);
  require(legacy.bankRate==5 && legacy.missingFunds==0,"legacy defaults");
  auto cap=new_barren_city(50);cap->total_money=std::numeric_limits<int>::max()-5;
  cap->income(15,cap->stats.income.bank_interest);
  require(cap->total_money==std::numeric_limits<int>::max() && cap->stats.income.bank_interest.acc==-5,"saturated treasury credit ledger");
  auto bus=new_barren_city(60);bus->total_money=1000000;bus->tech_level=MAX_TECH_LEVEL;
  for(int x:{5,20,35}){
    bus->buildConstruction(busStopGroup,{x,10});
    auto* stop=static_cast<TransitFacility*>(bus->map({x,10})->construction);
    stop->active=true;stop->busy=100;
  }
  for(int x=5;x<=35;++x)bus->buildConstruction(roadConstructionGroup,{x,11});
  bus->transit.update(*bus,false);
  require(bus->transit.routes.size()==2,"three staffed bus stops receive two connecting shuttles");
  for(const auto& route:bus->transit.routes)
    require(route.mode==TransitSystem::BUS && route.path.size()>1,"valid shuttle path");
  std::cout<<"PASS Preview 36 history, policing, theft, courts, corruption, bank risk and ledger save state\n";
 }catch(const Message::Exception& e){std::cerr<<e.getMessage()->str()<<'\n';return 1;}
 catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
