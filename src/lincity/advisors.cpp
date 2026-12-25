// SPDX-License-Identifier: GPL-2.0-or-later
#include "city_evolution.hpp"
#include "world.hpp"
#include "modules/residence.hpp"
#include "modules/public_transport.hpp"
#include <numeric>
#include <utility>

namespace {
using CE = CityEvolution;
const char* const names[] = {
  "Nino Dvali", "Giorgi Lomi", "Maya Ellis", "Ken Ito", "Clara Moss",
  "Leon Hayes", "Dr. Hana Li", "Irene West", "Luka Beri",
  "David Cole", "Elena Braun", "Ravi Sen", "Ada Foster", "Felix Grove",
  "Tamar Ross", "Dr. Omar Ali"
};
struct Office { const char* title; int focus; };
constexpr Office offices[] = {
  {"Finance",CE::FOCUS_RECOVERY}, {"Economy",CE::FOCUS_INDUSTRY},
  {"Transport",CE::FOCUS_TRANSIT}, {"City planning",CE::FOCUS_HOUSING},
  {"Environment",CE::FOCUS_GREEN}, {"Public safety",CE::FOCUS_SAFETY},
  {"Healthcare",CE::FOCUS_LIVABLE}, {"Education",CE::FOCUS_SKILLS},
  {"Utilities",CE::FOCUS_SUPPLY}
};
static_assert(std::size(offices)==DEPARTMENTS);
using std::to_string;
}

int CityEvolution::appointAdvisors() {
  // Two career specialists keep their posts. Rotate the starting seat by term.
  const int changes = lastVote < 40 ? 7 : lastVote < 50 ? 4 : lastVote < 60 ? 2 : 0;
  for(int i=0;i<changes;++i) advisorSeats ^= 1u << ((unsigned(electionCount)*3u+i)%7);
  return changes;
}

Department CityEvolution::departmentFor(int group) {
  if(GROUP_IS_RESIDENCE(group) || isCivicLandmarkGroup(group)) return PLANNING;
  switch(group) {
    case GROUP_BANK: return FINANCES;
    case GROUP_TRACK: case GROUP_ROAD: case GROUP_RAIL: case GROUP_TRACK_BRIDGE:
    case GROUP_ROAD_BRIDGE: case GROUP_RAIL_BRIDGE: case GROUP_BUS_STOP:
    case GROUP_BUS_TERMINAL: case GROUP_RAIL_STATION: case GROUP_METRO_STATION:
    case GROUP_ELEVATED_STATION: case GROUP_METRO_TRACK: case GROUP_ELEVATED_TRACK:
    case GROUP_EV_CHARGERS: case GROUP_PORT: case GROUP_AIRPORT: return MOBILITY;
    case GROUP_HEALTH: case GROUP_HOSPITAL: return MEDICINE;
    case GROUP_FIRESTATION: case GROUP_POLICE: case GROUP_COURTHOUSE: return SAFETY;
    case GROUP_UNIVERSITY: case GROUP_SCHOOL: case GROUP_UNIVERSITY_CAMPUS:
    case GROUP_TECH_CAMPUS: case GROUP_DATA_CENTER: case GROUP_ROCKET: return LEARNING;
    case GROUP_TIP: case GROUP_PARKLAND: case GROUP_PARKPOND: case GROUP_CITY_PARK:
    case GROUP_RECYCLE: case GROUP_WASTE_ENERGY: return ENVIRONMENTAL;
    case GROUP_POWER_LINE: case GROUP_WATERWELL: case GROUP_SOLAR_POWER:
    case GROUP_SOLAR_FARM: case GROUP_GRID_BATTERY: case GROUP_COAL_POWER:
    case GROUP_SUBSTATION: case GROUP_WINDMILL: case GROUP_WIND_POWER:
    case GROUP_NUCLEAR_POWER: return UTILITIES;
    case GROUP_CHURCH: case GROUP_MONUMENT: case GROUP_CRICKET: case GROUP_MUSEUM:
    case GROUP_FOOTBALL: case GROUP_CINEMA: case GROUP_RACING_CIRCUIT:
    case GROUP_AMUSEMENT_PARK: return PLANNING;
    default: return ECONOMY;
  }
}

std::array<AdvisorReport,DEPARTMENTS> CityEvolution::advisorReports(World& w) const {
  std::array<AdvisorReport,DEPARTMENTS> result{};
  for(int i=0;i<DEPARTMENTS;++i) {
    auto& r=result[i];
    r.portrait = i<7 && (advisorSeats & (1u<<i)) ? i+9 : i;
    r.name=names[r.portrait];
    r.office=offices[i].title;
    r.focus=offices[i].focus;
  }
  auto issue=[&](Department d,int severity,const std::string& title,const std::string& text,
                 std::vector<MapPoint> locations=std::vector<MapPoint>{}) {
    result[d].issues.push_back({severity,title,text,std::move(locations),d});
  };
  for(auto& advice:advise(w)) {
    if(advice.title!="All quiet") result[advice.department].issues.push_back(std::move(advice));
  }
  const auto& civic=w.civic;
  const auto accounts=civic.monthlyFiscal(w);
  auto& finance=result[FINANCES];
  finance.summary="Cash $"+to_string(w.total_money)+". Monthly receipts $"+to_string(accounts.revenue)+
    ", running costs $"+to_string(accounts.operating)+". Bank rate "+to_string(civic.bankRate)+
    "%, defaults "+to_string(civic.defaultRate)+"%, net $"+to_string(civic.lastBankNet)+".";
  finance.guidance=civic.financialAdvice(w)+" "+civic.debtAdvice(w);
  if(w.total_money<0 || accounts.operating>accounts.revenue)
    issue(FINANCES,w.total_money<0?2:1,"Budget pressure","Review recurring expenses and the income tax ceiling before approving new works.");
  if(civic.lastBankNet<0) issue(FINANCES,1,"Lending losses","Lower the lending rate in Law / Bank and monitor next month's defaults.");

  int occupied=0, capacity=0, population=0, powered=0, covered=0, worst=0, ambulances=0, calls=0;
  std::vector<MapPoint> exposed, patients, uncovered, crowded;
  std::array<int,NUM_OF_GROUPS> counts{};
  std::array<int,DEPARTMENTS> blocked{};
  for(const auto* b:w.map.constructions) {
    if(b->isDead() || (b->flags & FLAG_EVACUATE)) continue;
    const auto p=b->point;
    const int id=p.y*w.map.len()+p.x, g=b->constructionGroup->group;
    if(g>=0 && g<NUM_OF_GROUPS) ++counts[g];
    if(auto* home=dynamic_cast<const Residence*>(b)) {
      capacity+=home->max_population;
      if(home->local_population<=0) continue;
      population+=home->local_population;
      ++occupied;
      powered+=home->hasElectricity();
      if(w.map(p)->flags&FLAG_HEALTH_COVER) ++covered;
      else uncovered.push_back(p);
      int pollution=w.map(p)->pollution;
      if(pollution>80) exposed.push_back(p);
      worst=std::max(worst,pollution);
      if(civic.illAt(id)>0 || w.flu.infectiousAt(id)>0) patients.push_back(p);
      continue;
    }
    if(auto* stop=dynamic_cast<const TransitFacility*>(b); stop && stop->overloaded()) {
      if(crowded.size()<3) issue(MOBILITY,1,"Over capacity",to_string(stop->requestedTrips)+
        " requested trips for "+to_string(stop->monthlyCapacity())+" places. Add a stop near the busiest homes.",{p});
      crowded.push_back(p);
    }
    if(b->flags & FLAG_IS_TRANSPORT) continue;
    const auto d=departmentFor(g);
    const auto cause=supplyBlock(*b);
    if(!cause.empty() && ++blocked[d]<=4)
      issue(d,1,b->constructionGroup->name,cause+". Inspect the local supply route.",{p});
  }
  const int goods=goodsReadiness(w);
  auto& economy=result[ECONOMY];
  economy.summary="Goods readiness "+(goods<0?std::string("has no current demand"):to_string(goods/10)+"%")+
    ". "+to_string(counts[GROUP_MARKET])+" markets, "+to_string(counts[GROUP_WAREHOUSE]+
      counts[GROUP_LARGE_WAREHOUSE]+counts[GROUP_DELIVERY_HUB])+" freight stores. Factory speed from skills "+to_string(industrySpeed()/10)+"%.";
  economy.guidance="Readiness measures one day or batch at consumers. If stores have stock, check receiving permissions and routes. Check ore and coal at potteries or timber at sawmills before adding producers.";
  if(blocked[ECONOMY] && occupied>powered) economy.focus=FOCUS_SUPPLY;
  auto sum=[](const auto& values){return std::accumulate(values.begin(),values.end(),0LL);};
  auto& t=result[MOBILITY];
  t.summary=to_string(sum(w.transit.passengers))+" trips/month, "+to_string(w.transit.servedHomes.size())+
    " homes with job access. "+to_string(sum(w.transit.disconnected))+" disconnected, "+
    to_string(sum(w.transit.unstaffed))+" unstaffed and "+to_string(crowded.size())+" overloaded stops.";
  t.guidance="Open Transport report for each mode. Join paired bus stops by road or track and make sure both ends have workers. Match rail, underground and elevated stations to their own networks.";
  if(sum(w.transit.disconnected)||sum(w.transit.unstaffed))
    issue(MOBILITY,1,"Service gaps","Restore missing links or staff existing routes before expanding.");
  auto& plan=result[PLANNING];
  plan.summary=to_string(population)+" housed out of "+to_string(capacity)+" places. "+
    to_string(w.people_pool)+" awaiting housing. Approval "+to_string(approval)+"%.";
  plan.guidance="Use a residential district on clean, supplied land. Check vacancies before building. The mayor works in "+mayorScopeText()+".";
  auto& environment=result[ENVIRONMENTAL];
  environment.summary=to_string(exposed.size())+" occupied homes above 80 pollution. Highest residential reading "+
    to_string(worst)+". "+to_string(counts[GROUP_RECYCLE])+" recycling centres.";
  environment.guidance="Inspect the pollution overlay. Separate heavy industry from housing and check waste routes before adding a recycling centre.";
  if(!exposed.empty()) issue(ENVIRONMENTAL,worst>=500?2:1,"Residential exposure",
    "Pollution increases illness risk. Check upwind facilities and waste collection.",std::move(exposed));
  auto& safety=result[SAFETY];
  safety.summary="Crime index "+to_string(civic.crime)+". Police funding "+to_string(civic.budget[CivicServices::POLICE])+
    "%, justice coverage "+to_string(civic.justiceCoverage)+"%. "+to_string(civic.theftsSolved)+" thefts resolved.";
  safety.guidance="Provide staffed police near homes and landmarks, clear road access for fire crews and enough supplies for courts.";
  if(civic.missingFunds) issue(SAFETY,2,"Corruption","$"+to_string(civic.missingFunds)+
    " outstanding. Fund police to at least 60% and supply officers. Court coverage speeds recovery.");
  if(civic.crime>30 || (population>=100 && civic.budget[CivicServices::POLICE]<40))
    issue(SAFETY,1,"Public order","Inspect local patrol access and check the police budget against corruption risk.");
  for(const auto& u:civic.units) ambulances+=u.kind==CivicServices::MEDICAL_CALL;
  for(const auto& c:civic.incidents) calls+=c.kind==CivicServices::MEDICAL_CALL && c.severity>0;
  auto& health=result[MEDICINE];
  health.summary=to_string(covered)+"/"+to_string(occupied)+" occupied homes covered. Flu cases "+to_string(w.flu.active)+
    ", pollution illness "+to_string(civic.sickTotal)+". Open calls: "+to_string(calls)+". Crews out (including returns): "+to_string(ambulances)+".";
  health.guidance="Fund healthcare and connect homes to a health centre or regional hospital. Crews travel faster on roads. Reducing pollution addresses a source of illness.";
  if(!patients.empty()) issue(MEDICINE,ambulances==0?2:1,"Households with illness",
    "Check patients and access to care.",std::move(patients));
  if(!uncovered.empty()) issue(MEDICINE,1,"Outside health coverage","Check health funding, goods, workers and distance.",std::move(uncovered));
  auto& education=result[LEARNING];
  education.summary="Technicians "+to_string(technicians)+"/"+to_string(techNeed)+", engineers "+to_string(engineers)+"/"+
    to_string(engNeed)+" available/needed. Trained last month "+to_string(techTrainedMonth)+" and "+to_string(engTrainedMonth)+".";
  education.guidance="Support four schools per university. Training needs staff and goods. University districts boost training. Each tech campus needs 20 technicians and 40 engineers.";
  if(engCoverage==1000 && techCoverage==1000 && counts[GROUP_UNIVERSITY]) education.focus=FOCUS_TECH;
  auto& power=result[UTILITIES];
  power.summary=to_string(powered)+"/"+to_string(occupied)+" occupied homes powered. "+to_string(counts[GROUP_WATERWELL])+
    " wells. Solar output ceiling "+to_string(solarPercent())+"% in current conditions.";
  power.guidance="Check power lines and substations between high-voltage plants and homes. Use grid batteries for intermittent supply. Place wells on wet ground.";
  for(auto& r:result) {
    std::stable_sort(r.issues.begin(),r.issues.end(),[](const Advice& a,const Advice& b){return a.severity>b.severity;});
    if(!r.issues.empty()) r.severity=r.issues.front().severity;
  }
  return result;
}
