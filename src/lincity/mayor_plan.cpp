// SPDX-License-Identifier: GPL-2.0-or-later
// The mayor's five-year plan. Deterministic: no randomness, integers only.
#include "city_evolution.hpp"
#include "world.hpp"
#include "lintypes.hpp"
#include "modules/city_business.hpp"
#include "modules/all_modules.hpp"
#include "modules/school.hpp"
#include "modules/university.hpp"
#include "modules/health_centre.hpp"
#include "modules/parkland.hpp"

namespace {
std::string n(int v) { return std::to_string(v); }
std::string money(int v) {
  std::string d = std::to_string(v < 0 ? -static_cast<long long>(v) : v), out;
  for(size_t i = 0; i < d.size(); ++i) { if(i && (d.size() - i) % 3 == 0) out += ','; out += d[i]; }
  return std::string(v < 0 ? "-$" : "$") + out;
}


struct Counts {
  int homes, schools, health, parks, unis, campuses, occupied, dark, exposed, full;
  std::array<int,NUM_OF_GROUPS> groups;
  std::array<long long,STUFF_COUNT> stock;
};
Counts countNow(World& w, const CityEvolution& mayor) {
  int x0,y0,x1,y1;
  mayor.mayorBounds(w,x0,y0,x1,y1);
  Counts c{};
  for(const auto* building : w.map.constructions) {
    const auto p = building->point;
    const auto* group = building->constructionGroup;
    if(building->isDead() || (building->flags & FLAG_EVACUATE) ||
       p.x < x0 || p.y < y0 || p.x+group->size > x1 || p.y+group->size > y1) continue;
    ++c.groups.at(group->group);
    for(auto item:freightCommodities)
      if(building->localTradeRule(item).give) c.stock[item]+=building->commodityCount[item];
    if(GROUP_IS_RESIDENCE(group->group)) {
      const auto& home=static_cast<const Residence&>(*building);
      ++c.homes;
      if(home.local_population>0) {
        ++c.occupied;
        c.dark+=!home.hasElectricity();
        c.exposed+=w.map(p)->pollution>80;
        c.full+=home.local_population*10>=home.max_population*9;
      }
    }
    c.schools += group->group == GROUP_SCHOOL;
    c.health += group->group == GROUP_HEALTH || group->group == GROUP_HOSPITAL;
    c.parks += group->group == GROUP_PARKLAND;
    c.unis += group->group == GROUP_UNIVERSITY;
    c.campuses += group->group == GROUP_TECH_CAMPUS;
  }
  return c;
}
int costOf(World& w, ConstructionGroup& g) { return g.getCosts(w); }
} // namespace

const char* CityEvolution::focusName(int focus) {
  static constexpr const char* names[]={"None","Livable city","Skills and education","Technology hub",
    "Industry","Housing","Public transit","Law and order","Clean city","Basic utilities","Recovery"};
  return focus>=1 && focus<=LAST_FOCUS ? names[focus] : names[0];
}

void CityEvolution::suggestFocus(World& w,int focus) {
  if(planState==PLAN_ACTIVE || focus<1 || focus>LAST_FOCUS) return;
  if(planState==PLAN_PROPOSED) --planNumber;
  proposePlan(w,focus);
}

void CityEvolution::proposePlan(World& w, int forced) {
  if(planState==PLAN_ACTIVE) return;
  const Counts c = countNow(w, *this);
  const int cap = residents, techCap = residents / RESIDENTS_PER_TECH; // engineers have no housing limit
  const int months = PLAN_YEARS * 12;
  projects={};
  int focus = forced>=1 && forced<=LAST_FOCUS ? forced : 0;
  if(!focus && c.occupied>0) {
    const auto accounts=w.civic.monthlyFiscal(w);
    if(w.total_money<0 && accounts.revenue<accounts.operating) focus=FOCUS_RECOVERY;
    else if(w.civic.policeAvailable(w) && (w.civic.missingFunds || w.civic.crime>=55)) focus=FOCUS_SAFETY;
    else if(c.dark*2>=c.occupied && !c.groups[GROUP_WINDMILL]) focus=FOCUS_SUPPLY;
    else if(c.exposed*3>=c.occupied && !c.groups[GROUP_RECYCLE]) focus=FOCUS_GREEN;
    else if(c.full*4>=3*c.occupied && w.people_pool>0) focus=FOCUS_HOUSING;
    else if(c.occupied>=8 && !c.groups[GROUP_BUS_STOP] && !c.groups[GROUP_BUS_TERMINAL] &&
            c.groups[GROUP_ROAD]>=10) focus=FOCUS_TRANSIT;
    else if(c.occupied>=6 && goodsReadiness(w)>=0 && goodsReadiness(w)<350 &&
            !c.groups[GROUP_POTTERY] && !c.groups[GROUP_SAWMILL] && !c.groups[GROUP_INDUSTRY_L])
      focus=FOCUS_INDUSTRY;
  }
  if(!focus) focus = (c.unis >= 1 && c.schools >= 2 && w.tech_level >= techCampusConstructionGroup.tech) ? FOCUS_TECH
                   : c.homes >= 8 ? FOCUS_SKILLS : FOCUS_LIVABLE;
  std::string why, note;
  tgtSchools = c.schools; tgtHealth = c.health; tgtParks = c.parks; tgtUniversities = c.unis; tgtCampuses = c.campuses;
  tgtApproval = 0;
  auto goal=[&](int slot,int id,int extra) {
    projects.at(slot)={id,c.groups[id],c.groups[id]+extra};
  };
  if(focus == FOCUS_LIVABLE) {
    tgtSchools = std::max(c.schools, std::max(1, c.homes / 8));
    tgtHealth = std::max(c.health, c.homes >= 16 || w.flu.active || w.civic.sickTotal ? 1 : 0);
    tgtParks = std::max(c.parks, std::max(1, c.homes / 8));
    tgtApproval = 70;
    why = "Support "+n(c.homes)+" homes with schools, healthcare and parks. Illness brings the first clinic forward.";
  } else if(focus == FOCUS_SKILLS) {
    tgtSchools = std::max(c.schools, std::min(c.homes / 6 + 1, c.schools + 3));
    tgtUniversities = std::max(c.unis, 1);
    tgtHealth = std::max(c.health, c.homes >= 16 ? 1 : 0);
    tgtApproval = 60;
    why = "Train workers for industry. Schools: " + n(c.schools) + ". Universities: " + n(c.unis) + ".";
  } else if(focus==FOCUS_TECH) {
    tgtSchools = std::max(c.schools, 2);
    tgtUniversities = std::max(c.unis, 1);
    tgtHealth = std::max(c.health, c.homes >= 16 ? 1 : 0);
    tgtApproval = 60;
    tgtCampuses = c.campuses + 1;
    why = "Train local graduates before adding a technology campus.";
  } else if(focus==FOCUS_INDUSTRY) {
    // Choose a real production chain using local inventories and technology.
    const auto unlocked=[&](int id) {
      auto* g=ConstructionGroup::getConstructionGroup(id);
      return g && g->tech<=w.tech_level;
    };
    if(c.stock[STUFF_GOLD]>=6 && unlocked(GROUP_JEWELRY)) {
      goal(0,GROUP_JEWELRY,1); goal(1,GROUP_WAREHOUSE,1);
      why="Use available gold for jewelry and add freight storage for goods.";
    } else if(c.stock[STUFF_TIMBER]>=16 && unlocked(GROUP_SAWMILL)) {
      goal(0,GROUP_SAWMILL,1); goal(1,GROUP_WAREHOUSE,1);
      why="Turn existing timber into goods and add freight storage.";
    } else if(c.stock[STUFF_ORE]>=200 && c.stock[STUFF_COAL]>=100 && unlocked(GROUP_INDUSTRY_L)) {
      goal(0,GROUP_INDUSTRY_L,1); goal(1,GROUP_WAREHOUSE,1);
      why="Ore and coal are available. Add light industry and freight storage.";
    } else if(unlocked(GROUP_SAWMILL)) {
      goal(0,GROUP_WOOD_FARM,1); goal(1,GROUP_SAWMILL,1);
      why="Supply a sawmill from a wood farm. Connect water, labour and freight.";
    } else {
      goal(0,GROUP_COMMUNE,1); goal(1,GROUP_POTTERY,1);
      why="Use a commune to supply ore and coal for pottery.";
    }
  } else if(focus==FOCUS_HOUSING) {
    goal(0,GROUP_MARKET,c.groups[GROUP_MARKET]?0:1);
    goal(1,GROUP_RESIDENCE_ML,2);
    why="Add two homes close to a market and jobs. Check food and water before expanding.";
  } else if(focus==FOCUS_TRANSIT) {
    goal(0,GROUP_BUS_STOP,2);
    why="Add a pair of bus stops. Connect both by street and supply staff for service.";
  } else if(focus==FOCUS_SAFETY) {
    goal(0,GROUP_POLICE,1); goal(1,GROUP_COURTHOUSE,1);
    why="Add policing and a courthouse. Keep police funded and supply both buildings.";
  } else if(focus==FOCUS_GREEN) {
    goal(0,GROUP_PARKLAND,2); goal(1,GROUP_RECYCLE,1);
    why="Add green space and recycling. Route waste away from homes.";
  } else if(focus==FOCUS_SUPPLY) {
    goal(0,GROUP_WATERWELL,1); goal(1,GROUP_WINDMILL,1);
    why="Place a well on wet ground and add local generation. Check market and power connections.";
  } else {
    goal(0,c.groups[GROUP_MARKET]?GROUP_ORGANIC_FARM:GROUP_MARKET,1);
    why="Support local trade with one project. Restore cash and balance operating costs. Tax and funding controls stay as set.";
  }
  // Skilled-worker goals come from a real projection that uses the same monthly rules as the game.
  // A new school takes about 6 months to start working, a new university about 12.
  if(tgtUniversities > c.unis) {
    const int citySchools = w.stats.groupCount[GROUP_SCHOOL];
    const int cityUniversities = w.stats.groupCount[GROUP_UNIVERSITY];
    tgtSchools = std::max(tgtSchools, c.schools +
      std::max(0, 4 * (cityUniversities + tgtUniversities - c.unis) - citySchools));
  }
  const int engCap = std::max(cap, engineers), techCapV = std::max(techCap, technicians);
  const int uniDelay = tgtUniversities > c.unis ? 12 : 0, schoolDelay = tgtSchools > c.schools ? 6 : 0;
  const int projEng = projectSkilled(projectSkilled(engineers, c.unis * ENGINEERS_PER_UNI_MONTH, uniDelay, engCap),
                                     tgtUniversities * ENGINEERS_PER_UNI_MONTH, months - uniDelay, engCap);
  const int projTech = projectSkilled(projectSkilled(technicians, c.schools * TECHS_PER_SCHOOL_MONTH, schoolDelay, techCapV),
                                      tgtSchools * TECHS_PER_SCHOOL_MONTH, months - schoolDelay, techCapV);
  // Goals cover what existing factories and campuses already need, plus the planned new campuses.
  const int newCampuses = std::max(0, tgtCampuses - c.campuses);
  tgtEngineers = focus == FOCUS_LIVABLE ? engineers : std::min(projEng, std::max(engineers, engNeed + newCampuses * CAMPUS_ENGINEERS));
  tgtTechnicians = focus == FOCUS_LIVABLE ? technicians : std::min(projTech, std::max(technicians, techNeed + newCampuses * CAMPUS_TECHS));
  if(focus>FOCUS_TECH) {
    tgtTechnicians=technicians; tgtEngineers=engineers;
  }
  if((focus==FOCUS_TECH || focus==FOCUS_SKILLS) && (lightFactories + heavyFactories) && industrySpeed() < 1000)
    note += " Staffing limits factories to " + n(industrySpeed()/10) + "%.";
  // Cost: every missing building at today's price, plus 20% for basics the mayor adds along the way.
  int est = 0;
  est += std::max(0, tgtSchools - c.schools) * costOf(w, schoolConstructionGroup);
  est += std::max(0, tgtHealth - c.health) * costOf(w, healthCentreConstructionGroup);
  est += std::max(0, tgtParks - c.parks) * costOf(w, parklandConstructionGroup);
  est += std::max(0, tgtUniversities - c.unis) * costOf(w, universityConstructionGroup);
  est += std::max(0, tgtCampuses - c.campuses) * costOf(w, techCampusConstructionGroup);
  int largest=0;
  auto price=[&](int id) {
    auto* group=ConstructionGroup::getConstructionGroup(id);
    return group ? group->getCosts(w) : 0;
  };
  for(const auto& goal:projects) if(goal.target>goal.baseline) {
    const int cost=price(goal.group);
    est+=cost*(goal.target-goal.baseline);
    largest=std::max(largest,cost);
  }
  if(tgtSchools>c.schools) largest=std::max(largest,price(GROUP_SCHOOL));
  if(tgtHealth>c.health) largest=std::max(largest,price(GROUP_HEALTH));
  if(tgtParks>c.parks) largest=std::max(largest,price(GROUP_PARKLAND));
  if(tgtUniversities>c.unis) largest=std::max(largest,price(GROUP_UNIVERSITY));
  if(tgtCampuses>c.campuses) largest=std::max(largest,price(GROUP_TECH_CAMPUS));
  est = est + est / 5;
  planEstimate = est;
  planBudgetYear = std::clamp(((est / PLAN_YEARS) / 1000 + 1) * 1000, 5000, MAX_PLAN_BUDGET);
  planBudgetYear=std::min(MAX_PLAN_BUDGET,std::max(planBudgetYear,largest+largest/5));
  if(est>0 && w.total_money < est / 2)
    note += " Low funds. Cash: " + money(w.total_money) + ".";
  baseSchools = c.schools; baseHealth = c.health; baseParks = c.parks; baseUniversities = c.unis; baseCampuses = c.campuses;
  baseTechnicians = technicians; baseEngineers = engineers; baseApproval = approval;
  planFocus = focus; planState = PLAN_PROPOSED;
  planWhy = why + note;
  ++planNumber;
  headline("Mayor proposes five-year plan " + n(planNumber) + ": " + focusName(focus) + ". Open City Hall > Plan to decide.");
}

void CityEvolution::approvePlan(World& w) {
  if(planState != PLAN_PROPOSED) return;
  planState = PLAN_ACTIVE; planStartDay = w.total_time; planSpent = 0;
  planBudgetBefore = mayorBudget; planModeBefore = mayorMode;
  if(mayorMode == 0) mayorMode = 2; // approving a plan authorises the mayor to carry it out
  mayorBudget = planBudgetYear;
  headline("Plan " + n(planNumber) + " approved: " + focusName(planFocus) + ", budget " + money(planBudgetYear) + " a year until year "
    + n(w.total_time / NUMOF_DAYS_IN_YEAR + PLAN_YEARS) + ".");
}

void CityEvolution::rejectPlan(World& w) {
  if(planState != PLAN_PROPOSED) return;
  planState = PLAN_REJECTED; planNextProposalDay = w.total_time + NUMOF_DAYS_IN_YEAR;
  headline("Plan " + n(planNumber) + " rejected. The mayor will bring a new proposal in one year.");
}

void CityEvolution::changePlanFocus(World& w) {
  if(planState != PLAN_PROPOSED) return;
  const int next = planFocus % LAST_FOCUS + 1;
  --planNumber; // same plan, different focus
  proposePlan(w, next);
}

void CityEvolution::adjustPlanBudget(World& w, int delta) {
  if(planState != PLAN_PROPOSED && planState != PLAN_ACTIVE) return;
  planBudgetYear = std::clamp(planBudgetYear + delta, 5000, MAX_PLAN_BUDGET);
  if(planState == PLAN_ACTIVE) mayorBudget = planBudgetYear;
}

// Which building should the plan add next? Order matters: people first, campus last.
bool CityEvolution::planNextBuild(World& w, ConstructionGroup*& group, std::string& reason) const {
  group=nullptr;
  reason.clear();
  if(planState != PLAN_ACTIVE) return false;
  const Counts c = countNow(w, *this);
  const int yearsIn = (w.total_time - planStartDay) / NUMOF_DAYS_IN_YEAR;
  std::string blocked; // things the plan wants but your switches forbid
  auto fail = [&](const std::string& why) { reason = blocked.empty() ? why : why + "; also held back by your switches: " + blocked; return false; };
  for(const auto& project:projects) {
    if(!project.group || c.groups.at(project.group)>=project.target) continue;
    auto* candidate=ConstructionGroup::getConstructionGroup(project.group);
    if(!candidate) continue;
    if(project.group==GROUP_PARKLAND ? !mayorParks : !mayorServices) {
      blocked+=candidate->name+" (permission off) ";
      continue;
    }
    if(candidate->tech>w.tech_level) {
      blocked+=candidate->name+" needs "+n((candidate->tech*100+MAX_TECH_LEVEL-1)/MAX_TECH_LEVEL)+"% technology. ";
      continue;
    }
    group=candidate;
    reason="plan: "+std::string(focusName(planFocus))+" ("+n(c.groups[project.group])+"/"+n(project.target)+")";
    return true;
  }
  if(c.schools < tgtSchools) {
    if(mayorServices) { group = &schoolConstructionGroup; reason = "plan: more schools (" + n(c.schools) + " of " + n(tgtSchools) + ")"; return true; }
    blocked += "schools (Basic services are blocked) ";
  }
  if(c.health < tgtHealth) {
    if(mayorServices) { group = &healthCentreConstructionGroup; reason = "plan: health coverage"; return true; }
    blocked += "a clinic (Basic services are blocked) ";
  }
  if(c.unis < tgtUniversities) {
    if(mayorServices) { group = &universityConstructionGroup; reason = "plan: a university to train engineers"; return true; }
    blocked += "a university (Basic services are blocked) ";
  }
  if(c.parks < tgtParks) {
    if(mayorParks) { group = &parklandConstructionGroup; reason = "plan: green space"; return true; }
    blocked += "parks (Parks are blocked) ";
  }
  if(c.campuses < tgtCampuses) {
    if(!mayorServices) return fail("plan: technology campus blocked by service permissions");
    // Do not build a campus that would stand empty: wait until half of its engineers exist (or year 3).
    if(engineers * 2 >= CAMPUS_ENGINEERS || yearsIn >= 3) { group = &techCampusConstructionGroup; reason = "plan: technology campus"; return true; }
    return fail("plan: waiting for engineers (" + n(engineers) + " of " + n(CAMPUS_ENGINEERS / 2) + " needed) before building the campus");
  }
  if(!blocked.empty()) { reason="Check switches and unlocks: "+blocked; return false; }
  return false;
}

void CityEvolution::updatePlan(World& w) {
  const Counts c = countNow(w, *this);
  if(planState == PLAN_PROPOSED && planAuto && mayorMode != 0) approvePlan(w); // 'decides alone' still needs the mayor ON
  if((planState == PLAN_IDLE || (planState == PLAN_REJECTED && w.total_time >= planNextProposalDay)) && c.homes >= 4 && residents > 0) {
    if(planState == PLAN_REJECTED) planState = PLAN_IDLE;
    proposePlan(w);
    if(planAuto && mayorMode != 0) approvePlan(w);
    return;
  }
  if(planState != PLAN_ACTIVE || w.total_time < planStartDay + PLAN_YEARS * NUMOF_DAYS_IN_YEAR) return;
  // ---- Five years are over: judge the plan against its own goals. ----
  struct Goal { const char* name; int have, want, from; };
  std::vector<Goal> goals = {
    {"schools", c.schools, tgtSchools, baseSchools}, {"clinics", c.health, tgtHealth, baseHealth}, {"parks", c.parks, tgtParks, baseParks},
    {"universities", c.unis, tgtUniversities, baseUniversities}, {"campuses", c.campuses, tgtCampuses, baseCampuses},
    {"technicians", technicians, tgtTechnicians, baseTechnicians}, {"engineers", engineers, tgtEngineers, baseEngineers},
    {"approval %", approval, tgtApproval, tgtApproval ? -1 : 0}};
  for(const auto& goal:projects) if(goal.group)
    if(auto* group=ConstructionGroup::getConstructionGroup(goal.group))
      goals.push_back({group->name.c_str(),c.groups[goal.group],goal.target,goal.baseline});
  if(planFocus==FOCUS_RECOVERY) {
    auto f=w.civic.monthlyFiscal(w);
    goals.push_back({"nonnegative cash",int(w.total_money>=0),1,0});
    goals.push_back({"balanced operations",int(f.revenue>=f.operating),1,0});
  }
  int total = 0, met = 0; std::string detail;
  for(const Goal& g : goals) {
    if(g.want <= g.from) continue; // the plan asked for nothing new here
    ++total; const bool ok = g.have >= g.want; met += ok;
    detail += std::string(detail.empty() ? "" : "; ") + g.name + " " + n(g.have) + "/" + n(g.want) + (ok ? " ok" : " MISSED");
  }
  const bool onBudget = planSpent <= planEstimate + planEstimate / 4;
  const char* verdict = met == total ? "SUCCESS" : met * 2 >= total ? "PARTLY ACHIEVED" : "FAILED";
  planResult = std::string("Plan ") + n(planNumber) + " (" + focusName(planFocus) + "): " + verdict + ". " + n(met) + " of " + n(total)
    + " goals met. " + detail + ". Spent " + money(planSpent) + " of " + money(planEstimate) + (onBudget ? " (within budget)." : " (over budget).");
  ++plansDone; plansSucceeded += met == total;
  headline("Five-year review: " + planResult);
  // Finishing a plan never gives the mayor more authority than you left him with.
  mayorBudget = planBudgetBefore; mayorMode = std::min(mayorMode, planModeBefore);
  planState = PLAN_IDLE; planNextProposalDay = w.total_time;
}

std::vector<std::string> CityEvolution::planLines(World& w) const {
  std::vector<std::string> L;
  const Counts c = countNow(w, *this);
  if(planState == PLAN_IDLE || planState == PLAN_REJECTED) {
    L.push_back(planState == PLAN_REJECTED ? "Plan rejected. The mayor will propose a new one in about a year." : "No plan yet. The mayor proposes one once you have a few homes.");
    if(!planResult.empty()) L.push_back("Last review: " + planResult);
    return L;
  }
  const int year = planState == PLAN_ACTIVE ? std::min(PLAN_YEARS, (w.total_time - planStartDay) / NUMOF_DAYS_IN_YEAR + 1) : 0;
  L.push_back(std::string(planState == PLAN_PROPOSED ? "PROPOSED PLAN " : "ACTIVE PLAN ") + n(planNumber) + ": " + focusName(planFocus)
    + (planState == PLAN_ACTIVE ? " (year " + n(year) + " of " + n(PLAN_YEARS) + ")" : ""));
  L.push_back("Why: " + planWhy);
  std::string goals;
  auto add = [&](const char* name, int have, int want, int from) { if(want > from) goals += std::string(goals.empty() ? "" : ", ") + name + " " + n(have) + " -> " + n(want); };
  add("schools", c.schools, tgtSchools, baseSchools); add("clinics", c.health, tgtHealth, baseHealth); add("parks", c.parks, tgtParks, baseParks);
  add("universities", c.unis, tgtUniversities, baseUniversities); add("campuses", c.campuses, tgtCampuses, baseCampuses);
  add("technicians", technicians, tgtTechnicians, baseTechnicians); add("engineers", engineers, tgtEngineers, baseEngineers);
  for(const auto& goal:projects) if(goal.group)
    if(auto* group=ConstructionGroup::getConstructionGroup(goal.group))
      add(group->name.c_str(),c.groups[goal.group],goal.target,goal.baseline);
  if(planFocus==FOCUS_RECOVERY) {
    auto f=w.civic.monthlyFiscal(w);
    goals+=", cash "+money(w.total_money)+", monthly net $"+std::to_string(f.revenue-f.operating)+" (both at least zero)";
  }
  if(tgtApproval > 0) goals += std::string(goals.empty() ? "" : ", ") + "approval " + n(approval) + "% -> " + n(tgtApproval) + "%";
  L.push_back("Goals in 5 years: " + (goals.empty() ? std::string("keep everything running well") : goals));
  L.push_back("Cost: about " + money(planEstimate) + " in total, " + money(planBudgetYear) + " a year. "
    + (planState == PLAN_ACTIVE ? "Spent so far: " + money(planSpent) + "." : "Nothing is built until you approve."));
  L.push_back(planState==PLAN_PROPOSED ?
    "Approval enables mayor construction in the selected area. Existing permissions still apply." :
    planProgress(w));
  return L;
}

std::string CityEvolution::planProgress(World& w) const {
  if(planState!=PLAN_ACTIVE) return {};
  const Counts c=countNow(w,*this);
  int met=0, total=0;
  auto track=[&](int have,int target,int base) {
    if(target>base) { ++total; met+=have>=target; }
  };
  track(c.schools,tgtSchools,baseSchools); track(c.health,tgtHealth,baseHealth);
  track(c.parks,tgtParks,baseParks); track(c.unis,tgtUniversities,baseUniversities);
  track(c.campuses,tgtCampuses,baseCampuses); track(technicians,tgtTechnicians,baseTechnicians);
  track(engineers,tgtEngineers,baseEngineers);
  if(tgtApproval) track(approval,tgtApproval,-1);
  for(const auto& p:projects) if(p.group) track(c.groups[p.group],p.target,p.baseline);
  if(planFocus==FOCUS_RECOVERY) {
    const auto f=w.civic.monthlyFiscal(w);
    total+=2; met+=int(w.total_money>=0)+int(f.revenue>=f.operating);
  }
  std::string status=n(met)+"/"+n(total)+" goals met. ";
  if(!mayorMode) return status+"Mayor off. Enable the mayor or build manually.";
  ConstructionGroup* next=nullptr;
  std::string reason;
  if(planNextBuild(w,next,reason)) {
    const int price=next->getCosts(w);
    status+="Next: "+next->name+" "+money(price)+". ";
    if(w.tech_level<next->tech) status+="Technology too low.";
    else if(price>planBudgetYear-mayorSpent) status+="Waiting for annual funds.";
    else if(!fullAutonomy && w.total_money<25000+price) status+="Protecting $25,000 reserve.";
    else status+="See Mayor for access and supplies.";
  } else status+=reason.empty()?"Monitoring results until review.":reason;
  return status;
}
