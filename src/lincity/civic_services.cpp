// SPDX-License-Identifier: GPL-2.0-or-later
#include "civic_services.hpp"
#include "world.hpp"
#include "modules/residence.hpp"
#include "modules/civic_buildings.hpp"
#include "modules/school.hpp"
#include "modules/university.hpp"
#include "modules/firestation.hpp"
#include "modules/health_centre.hpp"
#include "modules/fire.hpp"
#include <algorithm>
#include <queue>
#include <set>
#include <sstream>
#include <stdexcept>
#include <limits>
namespace {
int idOf(const World& w,MapPoint p){return p.y*w.map.len()+p.x;}
MapPoint pointOf(const World& w,int id){return {id%w.map.len(),id/w.map.len()};}
Construction* at(const World& w,int id){int n=w.map.len();return id>=0&&id<n*n?w.map(pointOf(w,id))->reportingConstruction:nullptr;}
int serviceFor(int kind){return kind==CivicServices::FIRE_CALL?CivicServices::FIRE:kind==CivicServices::MEDICAL_CALL?CivicServices::HEALTH:CivicServices::POLICE;}
bool responds(int group, int service) {
 if(service==CivicServices::HEALTH) return group==GROUP_HEALTH || group==GROUP_HOSPITAL;
 return group==(service==CivicServices::FIRE ? GROUP_FIRESTATION : GROUP_POLICE);
}
}
bool CivicServices::funded(int s,int day,int seed)const {int b=std::clamp(budget[s],0,100);return ((1LL*day+seed)*b)%100<b;}
int CivicServices::cost(int service, int base, int day, int seed) const {
 const long long scaled = 1LL * base * std::clamp(budget[service], 0, 200);
 const int remainder = scaled % 100;
 // Spread fractional dollars across days so a $2 school at 5% costs $10
 // per 100 days instead of paying a rounded-up $1 every day.
 return scaled / 100 + (((1LL * day + seed) * remainder) % 100 < remainder);
}
int CivicServices::illAt(int id)const{auto i=sick.find(id);return i==sick.end()?0:i->second;}
bool CivicServices::burningAt(int id)const{for(auto& c:incidents)if(c.kind==FIRE_CALL&&c.target==id&&c.severity>0)return true;return false;}
bool CivicServices::fireResponseAt(int id)const{for(auto& u:units)if(!u.returning&&u.kind==FIRE_CALL&&u.step+1>=int(u.path.size()))for(auto& c:incidents)if(c.id==u.call&&c.target==id)return true;return false;}
bool CivicServices::beginFire(World& w,Construction& c){int id=idOf(w,c.point);if(forceBurn==id||c.constructionGroup->group==GROUP_FIRE)return false;if(burningAt(id))return true;if(isCivicLandmarkGroup(c.constructionGroup->group)&&static_cast<CivicLandmark&>(c).ruined)return false;bool added=addIncident(FIRE_CALL,id,60);if(added)w.evolution.headline("Fire reported: emergency crews needed.");return added;}
bool CivicServices::addIncident(int kind,int target,int severity){
 for(auto& c:incidents)if(c.kind==kind&&c.target==target)return true;
 if(incidents.size()>=64){if(kind!=FIRE_CALL&&kind!=ZOMBIE_CALL)return false;auto it=std::find_if(incidents.begin(),incidents.end(),[](auto& c){return c.kind==MEDICAL_CALL||c.kind==CRIME_CALL;});if(it==incidents.end())return false;incidents.erase(it);}
 incidents.push_back({nextId++,kind,target,std::clamp(severity,1,100),0});return true;
}
bool CivicServices::stationReady(const Construction& c,int s)const{
 // Every funded station keeps one crew on call. Supplies improve capacity and
 // daily service, but a temporarily empty storeroom cannot strand a crew.
 return budget[s]>0 && !(c.flags & FLAG_EVACUATE);
}
int CivicServices::terrainCost(const World& w,int id,int home,int target)const{
 int n=w.map.len();if(id<0||id>=n*n)return 0;auto p=pointOf(w,id);if(!w.map.is_visible(p))return 0;auto* t=w.map(p);auto* c=t->reportingConstruction;
 if(c){int root=idOf(w,c->point),g=c->constructionGroup->group;if(root==home||root==target)return 15;if(g==GROUP_ROAD||g==GROUP_ROAD_BRIDGE)return 3;if(g==GROUP_TRACK||g==GROUP_TRACK_BRIDGE)return 5;if(g==GROUP_RAIL||g==GROUP_RAIL_BRIDGE)return 9;return 0;}
 if(t->group==GROUP_WATER)return 0;
 return t->group==GROUP_TREE||t->group==GROUP_TREE2||t->group==GROUP_TREE3?24:15;
}
std::vector<int> CivicServices::route(const World& w,int home,int target)const{
 int n=w.map.len();auto* dest=at(w,target);if(!dest||home<0||home>=n*n)return {};
 std::vector<int> d(n*n,std::numeric_limits<int>::max()),prev(n*n,-1);using Node=std::pair<int,int>;std::priority_queue<Node,std::vector<Node>,std::greater<Node>> q;d[home]=0;q.push({0,home});int end=-1;
 while(!q.empty()){auto [distance,id]=q.top();q.pop();if(distance!=d[id])continue;auto p=pointOf(w,id);int x=std::clamp(p.x,dest->point.x,dest->point.x+dest->constructionGroup->size-1),y=std::clamp(p.y,dest->point.y,dest->point.y+dest->constructionGroup->size-1);if(std::abs(p.x-x)+std::abs(p.y-y)<=1){end=id;break;}
  for(auto v:{p.n(),p.s(),p.e(),p.w()}){if(!w.map.is_visible(v))continue;int next=idOf(w,v),cost=terrainCost(w,next,home,target);if(cost&&distance+cost<d[next]){d[next]=distance+cost;prev[next]=id;q.push({d[next],next});}}
 }
 if(end<0)return {};std::vector<int> path;for(int id=end;id>=0;id=prev[id])path.push_back(id);std::reverse(path.begin(),path.end());return path;
}
void CivicServices::monthly(World& w){
 int pop=0,unemployed=0,capacity=0,extreme=0,worst=-1,worstPol=-1,police=0,courts=0,banks=0,staffedPolice=0;std::vector<int> homes;std::map<int,int> next;
 for(auto* c:w.map.constructions){if(c->isDead())continue;int g=c->constructionGroup->group;
  if(g==GROUP_SCHOOL)capacity+=static_cast<School*>(c)->busy*5;
  if(g==GROUP_UNIVERSITY)capacity+=static_cast<University*>(c)->busy*8;
  if(g==GROUP_POLICE&&stationReady(*c,POLICE)){++police;if(c->commodityCount[STUFF_LABOR]>=4&&c->commodityCount[STUFF_GOODS]>=1)++staffedPolice;}
  if(g==GROUP_COURTHOUSE || g==GROUP_BANK) {
   const auto* institution=static_cast<const CivicInstitution*>(c);
   if(institution->staffed()) (g==GROUP_COURTHOUSE?courts:banks)++;
  }
  if(!GROUP_IS_RESIDENCE(g))continue;auto* r=static_cast<Residence*>(c);int count=r->local_population;if(count<=0)continue;int id=idOf(w,c->point);homes.push_back(id);pop+=count;if(!(c->flags&FLAG_EMPLOYED))unemployed+=count;
  int pollution=w.map(c->point)->pollution;if(pollution>1500)extreme+=count;if(pollution>worstPol){worstPol=pollution;worst=id;}
  int risk=std::clamp((pollution-80)/12,0,350)*(1000-education/3)/1000;int target=count*risk/1000,old=illAt(id);int recovery=(w.map(c->point)->flags&FLAG_HEALTH_COVER)&&budget[HEALTH]>0?std::max(1,old*budget[HEALTH]/300):old/10;int value=std::clamp(old+(target-old)/3-recovery,0,count);if(value)next[id]=value;if(value>0)addIncident(MEDICAL_CALL,id,std::min(30,value));
 }
 sick=std::move(next);sickTotal=0;for(auto& [id,count]:sick)sickTotal+=count;
 int target=pop?int(std::min(1000LL,1LL*capacity*1000*std::max(100,budget[EDUCATION])/100/pop)):0;int delta=target-education;education=std::clamp(education+delta/12+(delta>0?1:delta<0?-1:0),0,1000);
 lawAndFinance(w,pop,unemployed,courts,banks,staffedPolice);
 crime=pop?std::clamp(100-education/12+unemployed*100/pop-w.evolution.approval/4
   -std::min(25,(police+staffedPolice)*5*std::min(budget[POLICE],100)/100)
   -justiceCoverage/4-std::min(10,w.money_rates.dole/5)+defaultRate/2,1,200):0;
 if(!homes.empty()) {
  // More populated cities can have more incidents, but bound monthly work.
  const int attempts=std::clamp(pop/1000+1,1,8);
  for(int i=0;i<attempts;++i) {
   const int id=homes[random()%homes.size()];
   const int risk=crime*(150-policeProtection(w,pointOf(w,id)))/100;
   if(random()%1000 < unsigned(risk)) reportTheft(w,id);
  }
 }
 exposureMonths=pop>=100&&extreme*2>=pop?exposureMonths+1:std::max(0,exposureMonths-2);if(zombieCooldown>0)--zombieCooldown;
 if(zombiesEnabled&&exposureMonths>=24&&w.total_time>=5*NUMOF_DAYS_IN_YEAR&&zombieCooldown==0&&worst>=0&&random()%240==0){addIncident(ZOMBIE_CALL,worst,8);zombieCooldown=120;zombieNoticePending=true;w.evolution.headline("Your city was so polluted that zombies appeared. S.T.A.R.S. report for duty!");}
 if(autoTax)adjustTaxes(w);
 if(autoBudget) adjustFunding(w, false);
}

void CivicServices::adjustFunding(const World& w, bool immediate) {
 const Fiscal accounts = monthlyFiscal(w);
 const bool underPressure = w.total_money < reserve || accounts.operating > accounts.revenue;
 const bool outbreak = accounts.population > 0 && sickTotal + w.flu.active > accounts.population / 20;
 const auto previous = budget;
 for(int service = 0; service < int(budget.size()); ++service) {
  const int desired = service == HEALTH && outbreak ? (underPressure ? 100 : 125)
    : underPressure ? 75 : 100;
  budget[service] = immediate ? desired : budget[service] + std::clamp(desired - budget[service], -10, 10);
 }
 if(previous != budget)
  fundingNote = outbreak ? "Funding reviewed for illness and running costs."
    : underPressure ? "Funding reviewed to protect the cash reserve."
                    : "Funding reviewed to restore standard service levels.";
}

void CivicServices::update(World& w){
 if(w.total_time%NUMOF_DAYS_IN_MONTH==0)monthly(w);
 if(!zombiesEnabled)incidents.erase(std::remove_if(incidents.begin(),incidents.end(),[](auto& c){return c.kind==ZOMBIE_CALL;}),incidents.end());
 for(auto* c:w.map.constructions)if(!c->isDead()&&c->constructionGroup->group==GROUP_FIRE&&static_cast<Fire*>(c)->burning_days<FIRE_LENGTH)addIncident(FIRE_CALL,idOf(w,c->point),60);
 for(auto& c:incidents) {
  ++c.age;
  auto* b=at(w,c.target);
  if(c.kind!=FIRE_CALL || !b || c.severity<=0 || b->constructionGroup->group==GROUP_FIRE) continue;
  if(isCivicLandmarkGroup(b->constructionGroup->group)) {
   auto* landmark=static_cast<CivicLandmark*>(b);
   if(!landmark->ruined && c.age>=120 && (!fireResponseAt(c.target) || c.age>=360)) {
    forceBurn=c.target; landmark->torch(); forceBurn=-1;
   }
   // A ruined landmark has only finite fuel. Do not restart its incident
   // timer when torch() finds it already ruined, including in old saves.
   if(landmark->ruined && c.age>=240) {
    c.severity=0;
    w.evolution.headline(b->constructionGroup->name+" fire burned out; reconstruction will begin.");
   }
  } else if(c.age>=600 && !fireResponseAt(c.target)) {
   forceBurn=c.target; b->torch(); forceBurn=-1; c.age=0;
  }
 }
 incidents.erase(std::remove_if(incidents.begin(),incidents.end(),[&](auto& c){auto* b=at(w,c.target);return !b||c.severity<=0||(c.kind==FIRE_CALL&&b->constructionGroup->group==GROUP_FIRE&&static_cast<Fire*>(b)->burning_days>=FIRE_LENGTH)||(c.kind==MEDICAL_CALL&&(!GROUP_IS_RESIDENCE(b->constructionGroup->group)||illAt(c.target)+w.flu.infectiousAt(c.target)<=0))||(c.kind==CRIME_CALL&&c.age>=600)||(c.kind==ZOMBIE_CALL&&c.age>=1200);}),incidents.end());
 for(auto it=units.begin();it!=units.end();){auto& u=*it;int service=serviceFor(u.kind);auto* station=at(w,u.home);if(!station||idOf(w,station->point)!=u.home||station->isDead()||!responds(station->constructionGroup->group,service)){it=units.erase(it);continue;}
  auto call=std::find_if(incidents.begin(),incidents.end(),[&](auto& c){return c.id==u.call;});if(call==incidents.end()&&!u.returning){u.path.resize(std::min(int(u.path.size()),u.step+1));std::reverse(u.path.begin(),u.path.end());u.step=0;u.credit=0;u.returning=true;}
  if(u.path.empty()){it=units.erase(it);continue;}

  if(u.step+1<int(u.path.size())){// Medical crews take three days per two road tiles so the player can follow a call.
   u.credit+=u.kind==FIRE_CALL || u.kind==MEDICAL_CALL ? 2 : 6;int target=u.returning?u.home:call->target;int cost=terrainCost(w,u.path[u.step+1],u.home,target);if(!cost){auto newPath=route(w,u.path[u.step],target);if(newPath.empty()){it=units.erase(it);continue;}u.path=std::move(newPath);u.step=0;u.credit=0;}else if(u.credit>=cost){u.credit=std::min(24,u.credit-cost);++u.step;}}
  else if(u.returning){it=units.erase(it);continue;}
  else if(call!=incidents.end()) {
   ++u.working;
   auto* building = at(w,call->target);
   const int strength = 2 + budget[service]/50;
   if(u.kind==FIRE_CALL) {
    // Let the crew work for several seconds at normal simulation speed.
    constexpr int minimumSprayDays = 72;
    if(u.working % 4 == 0) {
      const int minimumSeverity = u.working < minimumSprayDays ? 1 : 0;
      call->severity = std::max(minimumSeverity, call->severity - strength);
    }
    if(building && building->constructionGroup->group==GROUP_FIRE && call->severity<=0)
     static_cast<Fire*>(building)->burning_days = FIRE_LENGTH+1;
   } else if(u.working%std::max(2,7-strength)==0) {
    --call->severity;
    if(u.kind==MEDICAL_CALL) {
     w.flu.treat(call->target,1);
     auto illness = sick.find(call->target);
     if(illness!=sick.end() && illness->second>0) --illness->second;
    }
   }
   if(call->severity<=0) {
    ++resolved;
    if(u.kind==CRIME_CALL) {
      ++theftsSolved;
      if(building && call->stolen>0) {
        const int maxload=building->constructionGroup->commodityRuleCount[STUFF_GOODS].maxload;
        const int returned=std::min(call->stolen,std::max(0,maxload-building->commodityCount[STUFF_GOODS]));
        building->commodityCount[STUFF_GOODS]+=returned;
        w.evolution.headline("Police solved a theft in "+neighborhood(w,call->target)+
          ": "+std::to_string(returned)+" goods recovered.");
      } else w.evolution.headline("Police resolved a crime in "+neighborhood(w,call->target)+".");
      call->stolen=0;
    } else w.evolution.headline(u.kind==FIRE_CALL ? "Fire put out; crew returning." :
      "Emergency resolved; crew returning.");
   }
  }
  ++it;
 }
 if(w.total_time%5==0 && !incidents.empty()) {
  // Index the available stations once per dispatch round, even during an epidemic.
  std::array<std::vector<int>,4> stations;
  std::map<int,int> deployed;
  std::set<int> assigned;
  for(const auto& u:units) {
   ++deployed[u.home];
   if(!u.returning) assigned.insert(u.call);
  }
  for(auto* b:w.map.constructions) {
   if(b->isDead()) continue;
   for(int s:{HEALTH,FIRE,POLICE})
    if(responds(b->constructionGroup->group,s) && stationReady(*b,s))
     stations[s].push_back(idOf(w,b->point));
  }
  for(const auto& c:incidents) {
   if(units.size()>=128) break;
   if(c.severity<=0 || assigned.count(c.id)) continue;
   int s=serviceFor(c.kind),best=-1,lowest=std::numeric_limits<int>::max();
   std::vector<int> chosen;
   for(int home:stations[s]) {
    if(deployed[home]>=std::max(1,budget[s]/50)) continue;
    auto path=route(w,home,c.target);
    if(path.empty()) continue;
    int distance=0;
    for(int id:path) distance+=terrainCost(w,id,home,c.target);
    if(distance<lowest || (distance==lowest && home<best)) {
     lowest=distance;
     best=home;
     chosen=std::move(path);
    }
   }
   if(best>=0) {
    Unit u;
    u.kind=c.kind;
    u.home=best;
    u.call=c.id;
    u.path=std::move(chosen);
    units.push_back(std::move(u));
    ++deployed[best];
   }
  }
 }
 sickTotal=0;for(auto& [id,count]:sick)sickTotal+=count;
}
std::string CivicServices::save()const{
 std::ostringstream o;o<<2<<' ';for(int b:budget)o<<b<<' ';o<<autoBudget<<' '<<autoTax<<' '<<zombiesEnabled<<' '<<zombieNoticePending<<' '<<taxCeiling<<' '<<reserve<<' '<<education<<' '<<crime<<' '<<sickTotal<<' '<<exposureMonths<<' '<<zombieCooldown<<' '<<nextId<<' '<<resolved<<' '<<rng<<' '<<sick.size()<<' ';for(auto& [id,count]:sick)o<<id<<' '<<count<<' ';o<<incidents.size()<<' ';for(auto& c:incidents)o<<c.id<<' '<<c.kind<<' '<<c.target<<' '<<c.severity<<' '<<c.age<<' '<<c.stolen<<' ';o<<units.size()<<' ';for(auto& u:units){o<<u.kind<<' '<<u.home<<' '<<u.call<<' '<<u.step<<' '<<u.credit<<' '<<u.working<<' '<<u.returning<<' '<<u.path.size()<<' ';for(int id:u.path)o<<id<<' ';}o<<justiceCoverage<<' '<<bankRate<<' '<<defaultRate<<' '<<crimeReports<<' '<<theftsSolved<<' '<<corruptionMonths<<' '<<missingFunds<<' '<<lastBankNet<<' '<<corruptionNoticePending;return o.str();
}
void CivicServices::load(const std::string& text,int side){
 CivicServices v;std::istringstream in(text);int version;auto require=[&](bool ok){if(!ok)throw std::runtime_error("Invalid civic service save state");};require(bool(in>>version)&&(version==1||version==2));for(int& b:v.budget){in>>b;require(b>=0&&b<=200);}in>>v.autoBudget>>v.autoTax>>v.zombiesEnabled>>v.zombieNoticePending>>v.taxCeiling>>v.reserve>>v.education>>v.crime>>v.sickTotal>>v.exposureMonths>>v.zombieCooldown>>v.nextId>>v.resolved>>v.rng;require(bool(in)&&v.taxCeiling>=1&&v.taxCeiling<=CityEvolution::MaxTaxLimit&&v.reserve>=0&&v.reserve<=1000000&&v.education>=0&&v.education<=1000&&v.crime>=0&&v.crime<=200&&v.exposureMonths>=0&&v.zombieCooldown>=0&&v.nextId>0&&v.resolved>=0);int cells=side*side,n;auto valid=[&](int id){return id>=0&&id<cells;};in>>n;require(bool(in)&&n>=0&&n<=cells);for(int j=0;j<n;++j){int id,count;in>>id>>count;require(bool(in)&&valid(id)&&count>=0&&count<=100000);v.sick[id]=count;}in>>n;require(bool(in)&&n>=0&&n<=64);std::set<int> ids;for(int j=0;j<n;++j){Incident c;in>>c.id>>c.kind>>c.target>>c.severity>>c.age;if(version>=2)in>>c.stolen;require(bool(in)&&c.id>0&&c.id<v.nextId&&ids.insert(c.id).second&&c.kind>=0&&c.kind<=3&&valid(c.target)&&c.severity>=-3&&c.severity<=100&&c.age>=0&&c.stolen>=0&&c.stolen<=25);v.incidents.push_back(c);}in>>n;require(bool(in)&&n>=0&&n<=128);for(int j=0;j<n;++j){Unit u;int steps;in>>u.kind>>u.home>>u.call>>u.step>>u.credit>>u.working>>u.returning>>steps;require(bool(in)&&u.kind>=0&&u.kind<=3&&valid(u.home)&&steps>0&&steps<=cells&&u.step>=0&&u.step<steps&&u.credit>=0&&u.credit<=100&&u.working>=0);for(int k=0;k<steps;++k){int id;in>>id;require(bool(in)&&valid(id));if(k){int prev=u.path.back();require(std::abs(prev%side-id%side)+std::abs(prev/side-id/side)==1);}u.path.push_back(id);}v.units.push_back(std::move(u));}if(version>=2){
 in>>v.justiceCoverage>>v.bankRate>>v.defaultRate>>v.crimeReports>>v.theftsSolved>>v.corruptionMonths>>v.missingFunds>>v.lastBankNet>>v.corruptionNoticePending;
 require(bool(in)&&v.justiceCoverage>=0&&v.justiceCoverage<=100&&v.bankRate>=1&&v.bankRate<=25&&v.defaultRate>=0&&v.defaultRate<=100&&v.crimeReports>=0&&v.theftsSolved>=0&&v.corruptionMonths>=0&&v.missingFunds>=0&&v.missingFunds<=1000000);
 }in>>std::ws;require(in.eof());*this=std::move(v);
}

CivicServices::Fiscal CivicServices::fiscal(const World& w) const {
 const auto& in=w.stats.income; const auto& ex=w.stats.expenses; Fiscal f;
 // Revenue accounts are ledger credits, stored with a negative sign.
 f.revenue=-(1LL*in.income_tax.stat+in.goods_tax.stat+in.coal_tax.stat+in.export_tax.stat+in.transit_fares.stat+in.service_revenue.stat+in.bank_interest.stat+in.recovered_funds.stat);
 f.operating=1LL*ex.import.stat+ex.unemployment.stat+ex.transport.stat+ex.windmill.stat+ex.university.stat+ex.recycle.stat+ex.deaths.stat+ex.health.stat+ex.school.stat+ex.police.stat+ex.courts.stat+ex.corruption.stat+ex.bank_losses.stat+ex.church.stat+ex.firestation.stat+ex.cricket.stat+ex.interest.stat+ex.rockets.stat;
 f.incomeTax=-1LL*in.income_tax.stat;
 for(auto*c:w.map.constructions) if(auto*r=dynamic_cast<Residence*>(c)) f.population+=r->local_population;
 return f;
}

CivicServices::Fiscal CivicServices::monthlyFiscal(const World& w) const {
 if(hasMonthlyHistory) {
  auto result = lastMonth;
  for(auto* building : w.map.constructions)
   if(auto* home = dynamic_cast<Residence*>(building); home && !home->isDead())
    result.population += home->local_population;
  return result;
 }
 const auto annual = fiscal(w);
 return {annual.revenue / 12, annual.operating / 12, annual.incomeTax / 12, annual.population};
}

long long CivicServices::laborTaxBase(const World& w) const {
 if(hasMonthlyHistory) return std::max(0, lastLaborTaxBase);
 if(lastLaborTaxBase >= 0) return lastLaborTaxBase / 12;
 const int elapsed = w.total_time % NUMOF_DAYS_IN_YEAR + 1;
 return elapsed >= NUMOF_DAYS_IN_MONTH
   ? std::max(0, w.taxable.labor) * 1LL * NUMOF_DAYS_IN_MONTH / elapsed : 0;
}

int CivicServices::recommendedTax(const World& w, std::string* why) const {
 const int rate=w.money_rates.income_tax, ceiling=std::clamp(taxCeiling,1,w.evolution.incomeTaxLimit);
 const Fiscal f=monthlyFiscal(w);
 const long long base=laborTaxBase(w);
 const long long otherRevenue=f.revenue-f.incomeTax;
 const long long projected=otherRevenue+base*std::min(rate,ceiling)/100;
 const long long gap=f.operating-projected;
 auto say=[&](const std::string& text){if(why)*why=text;};
 int target=std::min(rate,ceiling);

 if(base <= 0) {
  say("No measured taxable labor yet. Connect housing to working businesses and check again after the city runs.");
 } else if(gap>0) {
  const long long needed=(std::max(0LL,f.operating-otherRevenue)*100+base-1)/base;
  target=int(std::min<long long>(ceiling,needed));
  const long long remaining=f.operating-otherRevenue-base*target/100;
  if(remaining>0)
   say("At the "+std::to_string(ceiling)+"% ceiling, the projected shortfall is $"
       +std::to_string(remaining)+"/month. Review running costs and grow taxable activity.");
  else
   say("At the current rate, projected revenue falls short by $"+std::to_string(gap)
       +"/month. The suggested rate covers estimated running costs.");
 } else if(w.total_money<reserve) {
  target=std::min(ceiling,rate+1);
  say(target==rate ? "The rate is at the tax ceiling. Cash remains below the reserve."
    : "Projected revenue covers running costs. The extra point helps rebuild the cash reserve.");
 } else if(w.total_money>4LL*reserve && -gap>f.operating/4 && rate>8) {
  const long long cut=std::min<long long>(rate-8,std::max<long long>(1,(-gap)*50/base));
  target=std::min(ceiling,rate-int(cut));
  say("Projected revenue exceeds running costs. The city can ease income taxes.");
 } else {
  say("Projected revenue covers running costs. Keep the current rate.");
 }
 if(why && rate>ceiling && gap<=0) *why+=" The tax ceiling is "+std::to_string(ceiling)+"%.";
 return std::clamp(target,0,w.evolution.incomeTaxLimit);
}

std::string CivicServices::applyRecommendedTax(World& w) {
 std::string why; const int target=recommendedTax(w,&why); int& rate=w.money_rates.income_tax; const int old=rate;
 rate=target; taxReviewedDay=w.total_time; // counts as this month's review
 taxNote = old==target ? "Income tax stays at "+std::to_string(target)+"%. "+why
                       : "Income tax set to "+std::to_string(target)+"% (was "+std::to_string(old)+"%). "+why;
 return taxNote;
}

void CivicServices::adjustTaxes(World& w) {
 if(taxReviewedDay>=0 && taxReviewedDay/NUMOF_DAYS_IN_MONTH==w.total_time/NUMOF_DAYS_IN_MONTH)return;
 taxReviewedDay=w.total_time;
 std::string why; const int target=recommendedTax(w,&why); int& rate=w.money_rates.income_tax; const int old=rate;
 if(rate>target) --rate; else if(rate<target) ++rate; // smooth: one point per monthly review
 if(rate!=old) taxNote="Automatic review: income tax "+std::to_string(old)+"% to "+std::to_string(rate)+"% (heading for "+std::to_string(target)+"%). "+why;
}
std::string CivicServices::debtAdvice(const World& w) const {
 if(w.total_money >= 0) return {};
 const Fiscal f = fiscal(w);
 const auto& ex = w.stats.expenses;
 const long long debt = -1LL * w.total_money;
 const long long balance = f.revenue - f.operating;
 std::string text = "Treasury is $" + std::to_string(debt) + " below zero. ";
 if(ex.interest.stat > 0)
  text += "Interest cost $" + std::to_string(ex.interest.stat) + " last year. ";
 if(f.operating == 0 && f.revenue == 0)
  return text + "There is no completed-year operating history yet. Hold off on optional construction and establish a tax base.";
 if(balance > 0) {
  const long long years = (debt + balance - 1) / balance;
  return text + "The last year's operating surplus was $" + std::to_string(balance)
    + ". At that pace, with no new construction, recovery takes about "
    + std::to_string(years) + " game year(s).";
 }
 text += "Pause optional construction until recurring income exceeds running costs. ";
 const long long services = 1LL * ex.school.stat + ex.university.stat
   + ex.health.stat + ex.firestation.stat + ex.police.stat;
 if(ex.import.stat > 0 && ex.import.stat >= services && ex.import.stat >= ex.transport.stat)
  text += "Review port imports first. They cost $" + std::to_string(ex.import.stat) + " last year.";
 else if(ex.transport.stat > 0 && ex.transport.stat >= services)
  text += "Review idle transit and freight facilities. Transport cost $" + std::to_string(ex.transport.stat) + " last year.";
 else if(services > 0)
  text += "Public services cost $" + std::to_string(services) + " last year. Use Auto funding or reduce unused capacity.";
 else
  text += "Connect homes to food and workplaces to grow recurring tax income.";
 return text;
}

std::string CivicServices::financialAdvice(const World& w) const {
 const Fiscal f=fiscal(w); const auto& ex=w.stats.expenses;
 int farms=0,markets=0,workshops=0;
 for(auto*c:w.map.constructions){int g=c->constructionGroup->group;farms+=g==GROUP_ORGANIC_FARM;markets+=g==GROUP_MARKET;workshops+=g==GROUP_POTTERY||g==GROUP_INDUSTRY_L;}
 std::string why; const int target=recommendedTax(w,&why);
 std::string result="Recommended income tax: "+std::to_string(target)+"% (now "+std::to_string(w.money_rates.income_tax)+"%). "+why+" ";
 result+="Last year: revenue $"+std::to_string(f.revenue)+", running costs $"+std::to_string(f.operating)+" (construction excluded). ";
 if(f.revenue==0)result+="No tax base yet: connect occupied housing to food, water, markets and jobs before raising taxes. ";
 else if(f.operating>f.revenue)result+="To earn more without raising taxes, check idle services and missing workers or supplies, and add workplaces for unemployed people. ";
 if(!farms)result+="Build a farm on suitable land for local food. ";
 if(!markets)result+="Add a connected market to distribute food and goods. ";
 if(!workshops)result+="Consider a pottery workshop once workers, ore and coal are available. ";
 if(ex.unemployment.stat>f.incomeTax/2)result+="Social support is a large expense: connect homes to jobs. ";
 return result;
}

bool CivicServices::policeAvailable(const World& w) const {
 // Existing stations from older saves still count as available even if
 // technology has since fallen below the new construction threshold.
 return w.tech_level >= policeGroup.tech || w.stats.groupCount[GROUP_POLICE] > 0;
}

int CivicServices::policeProtection(const World& w,MapPoint target) const {
 if(budget[POLICE]<=0) return 0;
 const int targetId=idOf(w,target);
 // Evaluate nearby stations by actual traversable path. Limit searches on
 // large maps; distance alone cannot protect a neighborhood across water.
 std::vector<std::pair<int,const Construction*>> nearby;
 for(auto* c:w.map.constructions) {
  if(c->isDead()||c->constructionGroup->group!=GROUP_POLICE||!stationReady(*c,POLICE))continue;
  const int distance=std::abs(c->point.x-target.x)+std::abs(c->point.y-target.y);
  if(distance<=40) nearby.emplace_back(distance,c);
 }
 std::sort(nearby.begin(),nearby.end(),[&](auto a,auto b){
  return a.first!=b.first?a.first<b.first:idOf(w,a.second->point)<idOf(w,b.second->point);
 });
 int best=0;
 for(size_t i=0;i<std::min<size_t>(3,nearby.size());++i){
  const auto* c=nearby[i].second;
  const int home=idOf(w,c->point);
  auto path=route(w,home,targetId);
  if(path.empty())continue;
  int cost=0;for(int tile:path)cost+=terrainCost(w,tile,home,targetId);
  int protection=std::min(100,budget[POLICE])*std::clamp(130-cost/3,0,100)/100;
  // A funded but undersupplied station still has some emergency capacity.
  if(c->commodityCount[STUFF_LABOR]<4 || c->commodityCount[STUFF_GOODS]<1)protection=protection/2;
  int out=0;for(auto& u:units)if(u.home==home)++out;
  if(out>=std::max(1,budget[POLICE]/50))protection=protection/2;
  best=std::max(best,protection);
 }
 return best;
}

int CivicServices::protestFireRisk(int approval,int protection) {
 // Conditional probability during a demonstration, not a monthly rate.
 // Good policing lowers the risk even in a very unhappy city.
 const int anger=std::clamp(40-approval,0,40);
 return std::clamp(anger/3+(100-std::clamp(protection,0,100))*18/100,0,35);
}

std::string CivicServices::neighborhood(const World& w,int target) const {
 const auto p=pointOf(w,target);
 const int district=w.evolution.districtAt(p.x,p.y);
 const std::string location="("+std::to_string(p.x)+", "+std::to_string(p.y)+")";
 return district>=0 ? w.evolution.districts[district].name+" "+location :
   "neighborhood "+location;
}

bool CivicServices::reportTheft(World& w,int target) {
 auto* home=at(w,target);
 if(!home || !GROUP_IS_RESIDENCE(home->constructionGroup->group) ||
    static_cast<Residence*>(home)->local_population<=0 || home->commodityCount[STUFF_GOODS]<=0)return false;
 if(std::any_of(incidents.begin(),incidents.end(),[&](const Incident& c){
  return c.kind==CRIME_CALL&&c.target==target;
 }))return false;
 if(!addIncident(CRIME_CALL,target,5))return false;
 auto& incident=incidents.back();
 incident.stolen=std::min(5,home->commodityCount[STUFF_GOODS]);
 home->commodityCount[STUFF_GOODS]-=incident.stolen;
 ++crimeReports;
 std::string cause=!(home->flags&FLAG_EMPLOYED)?"employment hardship":
   policeProtection(w,home->point)<40?"weak local police protection":
   education<300?"limited education":"opportunistic theft";
 w.evolution.headline("Theft in "+neighborhood(w,target)+": "+std::to_string(incident.stolen)+
   " goods stolen. Contributing risk: "+cause+".");
 return true;
}

void CivicServices::lawAndFinance(World& w,int population,int unemployed,int courts,int banks,int stations) {
 justiceCoverage=population>0?static_cast<int>(std::min(100LL,1LL*courts*3000*100/population)):0;
 // Municipal bank portfolio is bounded by serviced residents and branch
 // capacity. Report interest net of annualized defaults; the treasury
 // receives only the net operating result, never the notional loan principal.
 defaultRate=0;lastBankNet=0;
 if(banks>0&&population>0) {
  bankRate=std::clamp(bankRate,1,25);
  const int hardship=static_cast<int>(std::clamp(100LL*unemployed/population,0LL,100LL));
  const int excess=std::max(0,bankRate-8);
  defaultRate=std::clamp(1+hardship/10+excess*excess/9+std::max(0,45-w.evolution.approval)/10,0,100);
  const long long portfolio=std::min(50000LL*banks,100LL*population);
  const int income=static_cast<int>(std::min({1000000LL,portfolio*bankRate/1200,
    1LL*std::numeric_limits<int>::max()-w.total_money}));
  const int losses=static_cast<int>(std::min(1000000LL,portfolio*defaultRate/1200));
  if(income)w.income(income,w.stats.income.bank_interest);
  const int payable=static_cast<int>(std::min<long long>(losses,std::max(0LL,1LL*w.total_money+2000000000LL)));
  if(payable)w.expense(payable,w.stats.expenses.bank_losses);
  lastBankNet=income-payable;
  if(excess>0 && defaultRate>=12)
   w.evolution.headline("Banking stress: lending defaults reached "+std::to_string(defaultRate)+
     "% annualized. High interest and hardship are reducing household wellbeing.");
 }
 // Start the grace period only after the police tool is available.
 // Keep any actual historical loss/ledger intact, but pause new scandals
 // and outstanding notifications while there is no way to build police.
 if(!policeAvailable(w)) {
  corruptionMonths=0;
  return;
 }
 // Three consecutive months below the minimum funding threshold, or
 // without staffed police, can trigger a municipal corruption scandal.
 if(population>=100&&(budget[POLICE]<40||stations==0)) {
  corruptionMonths=std::min(24,corruptionMonths+1);
  if(corruptionMonths>=3 && w.total_money>1000 && missingFunds<1000000 && random()%100<35) {
   const int stolen=std::min({1000000-missingFunds,5000,std::max(100,w.total_money/100)});
   w.expense(stolen,w.stats.expenses.corruption,false);
   if(missingFunds==0)corruptionNoticePending=true;
   missingFunds+=stolen;
   w.evolution.headline("Corruption scandal: $"+std::to_string(stolen)+
     " missing from the treasury. Restore police funding and oversight.");
  }
 } else {
  corruptionMonths=0;
  if(missingFunds>0&&budget[POLICE]>=60&&stations>0) {
   const int recovered=std::min(missingFunds,std::max(50,missingFunds*(10+justiceCoverage/5)/100));
   const int actual=static_cast<int>(std::min<long long>(recovered,1LL*std::numeric_limits<int>::max()-w.total_money));
   if(actual>0){w.income(actual,w.stats.income.recovered_funds);missingFunds-=actual;
    if(missingFunds==0)corruptionNoticePending=false;
    w.evolution.headline("Anti-corruption investigation recovered $"+std::to_string(actual)+
     ". Outstanding: $"+std::to_string(missingFunds)+".");}
  }
 }
}
