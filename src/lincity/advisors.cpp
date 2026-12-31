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
    case GROUP_ELEVATED_STATION: case GROUP_METRO_TRACK: case GROUP_ELEVATED_TRACK: case GROUP_CABLE_STATION: case GROUP_CABLE_TRACK:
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
    case GROUP_SKI_RESORT: case GROUP_GOLF_COURSE: case GROUP_CONCERT_HALL: case GROUP_LAKE_RESORT:
    case GROUP_AMUSEMENT_PARK: case GROUP_DRACULA_CASTLE: return PLANNING;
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
  int hungryHomes=0, thirstyHomes=0;
  long long goodsInStores=0;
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
      if(!(home->flags&FLAG_FED)) {
        hungryHomes+=home->commodityCount[STUFF_FOOD]<home->local_population;
        thirstyHomes+=home->commodityCount[STUFF_WATER]<home->local_population;
      }
      powered+=home->hasElectricity();
      if(w.map(p)->flags&FLAG_HEALTH_COVER) ++covered;
      else uncovered.push_back(p);
      int pollution=w.map(p)->pollution;
      if(pollution>80) exposed.push_back(p);
      worst=std::max(worst,pollution);
      if(civic.illAt(id)>0 || w.flu.infectiousAt(id)>0) patients.push_back(p);
      continue;
    }
    if((g==GROUP_MARKET || isWarehouseGroup(g) || g==GROUP_PORT) && b->localTradeRule(STUFF_GOODS).give)
      goodsInStores+=b->commodityCount[STUFF_GOODS];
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
  t.guidance="Open Transport report for each mode. Join paired bus stops by road or track and make sure both ends have workers. Match rail, underground, elevated and cable stations to their own networks.";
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
  safety.guidance=civic.policeAvailable(w)
    ? "Provide staffed police near homes and landmarks, clear road access for fire crews and enough supplies for courts."
    : "Police unlock at 0.5% technology. Prepare roads and invest in education.";
  if(civic.policeAvailable(w) && civic.missingFunds) issue(SAFETY,2,"Corruption","$"+to_string(civic.missingFunds)+
    " outstanding. Fund police to at least 60% and supply officers. Court coverage speeds recovery.");
  if(civic.policeAvailable(w) && (civic.crime>30 || (population>=100 && civic.budget[CivicServices::POLICE]<40)))
    issue(SAFETY,1,"Public order","Inspect local patrol access and check the police budget against corruption risk.");
  for(const auto& u:civic.units) ambulances+=u.kind==CivicServices::MEDICAL_CALL;
  for(const auto& c:civic.incidents) calls+=c.kind==CivicServices::MEDICAL_CALL && c.severity>0;
  auto& health=result[MEDICINE];
  health.summary=to_string(covered)+"/"+to_string(occupied)+" occupied homes covered. Flu cases "+to_string(w.flu.active)+
    ", pollution illness "+to_string(civic.sickTotal)+". Open calls: "+to_string(calls)+". Crews out (including returns): "+to_string(ambulances)+".";
  health.guidance="Fund healthcare and connect homes to a health centre or regional hospital. Crews travel faster on roads. Reducing pollution addresses a source of illness.";
  const int patientHomes=int(patients.size());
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
  // A short personal note leads into the exact diagnostics. Appointments
  // change the voice, while priorities and simulation data stay the same.
  auto write=[](AdvisorReport& r,std::string headline,std::string observation,
                const char* advice,const char* alternate=nullptr) {
    r.headline=std::move(headline);
    r.opening=std::move(observation);
    r.recommendation=alternate && r.portrait>=DEPARTMENTS ? alternate : advice;
  };
  const auto town=cityName.empty()?std::string("our city"):cityName;
  const auto balance=accounts.revenue-accounts.operating;
  if(w.total_money<0)
    write(finance,"The red ink has reached my desk",
      "Steward, we're $"+to_string(-static_cast<long long>(w.total_money))+" below zero. I'd rather tell you now than at the opening of a new town hall.",
      "Let the ribbon wait. Protect the services families use every day and price the next project again when the treasury recovers.",
      "I want a list of commitments we can postpone. Start with construction and leave the clinics open.");
  else if(balance<0)
    write(finance,"A little more goes out than comes in",
      "I checked the sums twice. At this rate we'll use $"+to_string(-balance)+" of our savings each month just to keep the doors open.",
      "Let's find the biggest recurring expense before we ask families for another dollar.",
      "Price a year of running the next building before you sign for the bricks.");
  else if(civic.lastBankNet<0)
    write(finance,"An expensive month at the bank",
      "Our municipal bank lost $"+to_string(-static_cast<long long>(civic.lastBankNet))+" last month. A handsome rate on paper means very little if borrowers can't pay.",
      "I'd ease the lending rate and watch next month's defaults.",
      "Bring the bank's rate down a step. Let's see how much actually comes back.");
  else if(balance>0)
    write(finance,"A little breathing room",
      "Here's a figure I like, Steward. Monthly receipts are $"+to_string(balance)+" above running costs. We have room to think ahead.",
      "Keep a cushion for a bad season before you promise a new service.",
      "Put a price on the next year's staffing before we spend the surplus.");
  else
    write(finance,"Before we break ground",
      "The books balance for now. My favourite question at a groundbreaking is who pays the wages next winter.",
      "Leave enough cash for supplies once the builders go home.",
      "I'll take one busy, well-supplied market over two empty ones. Spend in stages.");

  if(hungryHomes)
    write(economy,"Supper can't wait",
      "Steward, we've got people going hungry in "+town+". I'd put every factory proposal aside until we know where the food stopped.",
      "Start at one hungry home and work back through its market to a farm or fishery.",
      "I'll take the market end. You check whether the farm has enough hands to bring in the harvest.");
  else if(goods>=0 && goods<1000 && goodsInStores>0)
    write(economy,"Stock on the shelves, empty hands",
      "We've got "+to_string(goodsInStores)+" goods in distribution, yet some customers are short. I wouldn't order another factory just yet.",
      "Pick one customer below and trace the last delivery. Can the store release goods and can the customer receive them?",
      "Follow the road out of the nearest stocked market. One missing connection could save us the price of a factory.");
  else if(goods>=0 && goods<1000)
    write(economy,"Orders waiting at the workshop",
      "We're short of goods for the next round of work. You can fill a street with workshops and still get nothing out of them if the inputs don't arrive.",
      "Check a producer's stock first. A pottery needs ore, coal and hands to work the kiln.",
      "Find the first empty bin on the production line. I'd start with timber at a sawmill or coal at a pottery.");
  else if(goods==1000)
    write(economy,"Ready for the next shift",
      "Every customer in our goods survey has enough for the next day or batch. Now that's a supply line worth looking after.",
      "Watch the stores when you open a new factory. A busy day can eat through a small reserve.",
      "Before expanding, see how quickly our workshops replenish what customers take.");
  else
    write(economy,"Who will buy the first batch?",
      "I don't see any current demand in the goods figures. That's a fine time to decide where our first deliveries should go.",
      "Keep a route open between workshops, markets and the people they serve.",
      "Give me a customer and a road to their door before we invest in a new production line.");

  if(sum(w.transit.disconnected))
    write(t,"A gap in the line",
      "A stop can look splendid on the street and still take you nowhere. We've got disconnected stops on the books.",
      "Choose one in Transport report and follow its route all the way to the next stop.",
      "Walk the route backwards from the destination. Look for a missing link or a change of network.");
  else if(sum(w.transit.unstaffed))
    write(t,"Waiting for the crew",
      "The timetable has a staffing problem, Steward. Some of our stops are short of workers.",
      "Check how labour reaches each end before we extend a line.",
      "I'd get the existing stops staffed before asking the same neighbourhood to run another.");
  else if(!crowded.empty())
    write(t,"The queue outgrew the stop",
      "We have more requests than places at a stop. People want to ride, and I'd like them to get aboard.",
      "Look at the busiest stop below. A second boarding point near those homes could share the load.",
      "Check the route from the homes to the jobs. Put extra capacity where that queue begins.");
  else if(sum(w.transit.passengers))
    write(t,"A city on the move",
      "Our networks carried "+to_string(sum(w.transit.passengers))+" passenger trips in the monthly figures. I like imagining how many walks across town that saved.",
      "Look for homes beyond walking distance when you plan the next stop.",
      "Compare the quieter lines with the busiest one before adding capacity.");
  else
    write(t,"A line worth riding",
      "If I could draw our first route in pencil, I'd start at a front door and finish at a workplace. The passenger count is still zero.",
      "Try two staffed stops on one connected street, with homes at one end and jobs at the other.",
      "Choose the busiest workplace first. Now find a neighbourhood that could use a ride there.");

  const int vacant=std::max(0,capacity-population);
  if(!capacity)
    write(plan,"The first front door",
      "Every street in "+town+" is still a possibility. Let's give the first families a good reason to stay.",
      "Set the first homes within easy reach of a market, water and work.",
      "I'd start with one small block on clean land. Leave space at the corner for services.");
  else if(w.people_pool>vacant)
    write(plan,"More neighbours than rooms",
      "Even if we filled every vacancy, we'd still need room for "+to_string(w.people_pool-vacant)+" more people. That's quite a welcome committee.",
      "Extend a street that already has food and water, then add homes a few at a time.",
      "Mark out a residential district near work. Check the market can feed the next block before we build it.");
  else if(w.people_pool>0)
    write(plan,"Empty rooms and a waiting list",
      "I counted "+to_string(vacant)+" vacant places. We have room for the people waiting, so why aren't they moving in?",
      "Pick a quiet building. Check what a family would find there for dinner, water and a day's work.",
      "Let's visit a vacant home before approving more. Look for a missing utility or a long trip to work.");
  else if(population>=1000)
    write(plan,"A thousand reasons to plan ahead",
      "More than a village now, Steward. "+town+" has room under its roofs for a whole generation of new stories.",
      "Keep the next neighbourhood close to shops and give it a way across town.",
      "Save a corner for a park while there's still a corner to save.");
  else
    write(plan,"Room to grow",
      "There's nobody on the housing waiting list. This is when I like to take a pencil to the map.",
      "Save space for a school and a little greenery before the next street fills up.",
      "Choose the next residential street while we can still give it clean air and a short walk to work.");

  if(worst>80)
    write(environment,"The air at the front door",
      "The worst reading beside an occupied home is "+to_string(worst)+". That's air someone has to breathe every morning.",
      "Open the pollution map at that address. Check nearby industry and waste before we build another home there.",
      "Trace the pollution back to its source. Keep new housing clear of the worst stretch while we tackle it.");
  else if(!occupied)
    write(environment,"A little foresight costs nothing",
      "There's still time to choose what our first residents will see outside the kitchen window.",
      "Set the heavy workshops back from the homes and leave a clear route for waste.",
      "Reserve a clean strip for housing before industry takes the best sites.");
  else
    write(environment,"A good day to open the windows",
      "No occupied home is above our pollution watch level. I'd like to keep it that way as "+town+" grows.",
      "Check the pollution map again after the next factory starts work.",
      "Give waste a route out of the neighbourhood before we invite more industry in.");

  if(!civic.policeAvailable(w))
    write(safety,"Building the foundations of public safety",
      "Our first police stations become available at 0.5% technology. Until then, municipal corruption scandals are not part of the city's challenges.",
      "Invest in education and reliable supplies to unlock police services.",
      "Keep the settlement connected so future crews can reach residents.");
  else if(civic.missingFunds)
    write(safety,"Money missing from City Hall",
      "Steward, $"+to_string(civic.missingFunds)+" is still unaccounted for. Every month this drags on gives people another reason to doubt us.",
      "Keep police funding at 60% or more and check that officers have supplies. The courts can help us recover the money.",
      "I'll follow the accounts. Please check that police have the funding and supplies to follow the case.");
  else if(civic.crime>30)
    write(safety,"A call for a closer patrol",
      "The crime index has reached "+to_string(civic.crime)+". A station on the far side of town can be a long way away when someone needs help.",
      "Check the roads from our stations to the neighbourhoods in the crime reports.",
      "Look at the latest theft reports together. Which streets keep coming up?");
  else if(population>=100 && civic.budget[CivicServices::POLICE]<40)
    write(safety,"A thin line on the budget",
      "Police funding is down to "+to_string(civic.budget[CivicServices::POLICE])+"%. I'd rather discuss that today than explain a scandal tomorrow.",
      "Review the police budget and inspect station supplies.",
      "I'd protect the investigation budget before we spend on another station.");
  else
    write(safety,"The route before the siren",
      "I have a small test for every new street. If a fire broke out at the far end, how would a crew get there?",
      "Look for gaps in the road network around homes and civic buildings.",
      "Follow the shortest route to City Hall. A river crossing can make a remarkable difference.");

  if(patientHomes && !civic.budget[CivicServices::HEALTH])
    write(health,"A call with no crew to send",
      "We have illness at home and health funding is at zero. I can't send another crew until that changes.",
      "Restore funding first. Then check that a health centre or hospital can reach the patients.",
      "Please reopen the health budget today. I'll be looking for a clear route from the nearest facility.");
  else if(patientHomes)
    write(health,"House calls in "+town,
      "People are ill in "+to_string(patientHomes)+(patientHomes==1?" household.":" households.")+
      (calls?" We have open calls to follow up.":" I'm watching for new calls."),
      "Look at the homes below. A short road to a funded clinic can save a crew a long trip across rough ground.",
      "Check the patients' streets for pollution as well as access. I want to know why people keep getting sick.");
  else if(occupied>covered)
    write(health,"Beyond the clinic's reach",
      "Some families fall outside our health coverage. I'd like to reach them before the next bout of flu.",
      "Inspect the nearest facility for staff and goods, then check the distance to those homes.",
      "Start at one uncovered home and work back toward care. Does it need a closer clinic or better supplies?");
  else
    write(health,"Time for a little prevention",
      "No occupied home is reporting flu or pollution illness right now. That's the kind of quiet I like.",
      "Keep the routes to our homes clear for the next house call.",
      "Let's use the quiet spell to check health funding and supplies.");

  if(skilledLeftMonth>0 && approval<40)
    write(education,"Graduates packing their bags",
      "We lost "+to_string(skilledLeftMonth)+" skilled residents last month. It hurts to see people we trained decide to leave.",
      "Look at what families are missing before we build more classrooms. Start with food, housing and power.");
  else if(engNeed>engineers)
    write(education,"An empty chair at the drawing board",
      "We're short of "+to_string(engNeed-engineers)+" engineers. I can train a graduate, Steward, but I can't do it overnight.",
      counts[GROUP_UNIVERSITY] ? "Check university supplies and last month's graduates. Give the new intake time to finish."
        : "Plan for four schools per university. We'll need a university to train our own engineers.");
  else if(techNeed>technicians)
    write(education,"Hands to run the machines",
      "The city needs "+to_string(techNeed-technicians)+" more technicians. Every one of them starts in a classroom.",
      "Check the schools for staff and goods. If the training limit is holding us back, we'll need more residents.");
  else if(techTrainedMonth+engTrainedMonth>0)
    write(education,"Graduation day",
      "We trained "+to_string(techTrainedMonth+engTrainedMonth)+" people last month. I'd be delighted to see them build their careers here.",
      "Compare the graduates with the staff needed for our next workshop or campus.");
  else
    write(education,"A school for the next shift",
      "The best time to start training people is while the factory is still a sketch on your desk.",
      "Make room for a school near a reliable supply of workers and goods.");

  if(thirstyHomes)
    write(power,"A dry tap is an urgent matter",
      "Some homes in "+town+" are short of water. No family should have to wait for the next big project to get a drink.",
      "Follow the supply from a well on wet ground to the market serving those homes.");
  else if(occupied>powered)
    write(power,"The lights are out",
      "We have "+to_string(occupied-powered)+(occupied-powered==1?" occupied home":" occupied homes")+" without power. I'd like to know where the current stops.",
      "Start at a dark home and trace the low-voltage supply back. Check the substation before ordering another power plant.");
  else if(occupied)
    write(power,"Every occupied home has power",
      "All the lights can come on tonight, Steward. My next concern is what happens when the next street fills up.",
      "Check the grid after sunset. If the daytime surplus disappears, look at storage before adding more solar panels.");
  else
    write(power,"Before the first kettle boils",
      "With nobody settled here yet we can still choose a good place for the well. The ground gets a vote on this one.",
      "Find underground water and leave a short route from the well to the market.");

  for(auto& r:result) {
    std::stable_sort(r.issues.begin(),r.issues.end(),[](const Advice& a,const Advice& b){return a.severity>b.severity;});
    if(!r.issues.empty()) r.severity=r.issues.front().severity;
  }
  return result;
}
