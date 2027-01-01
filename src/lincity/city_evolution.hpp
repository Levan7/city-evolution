// SPDX-License-Identifier: GPL-2.0-or-later
// City Evolution additions, GPL-2.0-or-later.
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "MapPoint.hpp"
class World;
class Construction;
class ConstructionGroup;
// One plain-language message from a city advisor. severity: 0 note, 1 warning, 2 urgent.
enum Department { FINANCES, ECONOMY, MOBILITY, PLANNING, ENVIRONMENTAL, SAFETY, MEDICINE, LEARNING, UTILITIES, DEPARTMENTS };
struct Advice {
  int severity;
  std::string title, text;
  std::vector<MapPoint> locations;
  Department department = PLANNING;
};
struct AdvisorReport {
  std::string name, office, summary, guidance;
  std::string headline, opening, recommendation;
  int portrait = 0, severity = 0, focus = 0;
  std::vector<Advice> issues;
};
struct CityEvolution {
  // ---- Skilled workforce (people, not buildings) -------------------------------
  // Technicians are trained by working schools, engineers by working universities.
  // Training is gradual: one school adds about 6 technicians a month, one university
  // about 5 engineers a month (scaled by how many days it really worked).
  static constexpr int TECHS_PER_SCHOOL_MONTH = 6, ENGINEERS_PER_UNI_MONTH = 5;
  static constexpr int CAMPUS_TECHS = 20, CAMPUS_ENGINEERS = 40;
  // Only technicians are limited by housing (1 per 10 residents). Engineers have no housing limit.
  static constexpr int RESIDENTS_PER_TECH = 10;
  // Factories work without skilled staff, but slowly: 25% speed unprepared, 100% when fully staffed.
  static constexpr int FACTORY_L_TECHS = 6, FACTORY_L_ENGINEERS = 1, FACTORY_H_TECHS = 10, FACTORY_H_ENGINEERS = 3;
  static constexpr int FACTORY_UNSKILLED_SPEED = 250; // per mille
  // Skilled people retire slowly (3 per 1000 a month, about a 28-year career). If approval is below 40%
  // 30 more per 1000 a month emigrate. Fractions carry over, so small groups lose people too.
  static constexpr int RETIRE_PERMILLE = 3, EMIGRATE_PERMILLE = 30;
  static int lossPermille(int approval) { return RETIRE_PERMILLE + (approval < 40 ? EMIGRATE_PERMILLE : 0); }
  // Forecast with exactly the monthly rules of updateWorkforce: loss first, then new graduates, then the cap.
  static int projectSkilled(int start, int perMonth, int months, int cap, int ratePermille = RETIRE_PERMILLE) {
    int v = start, carry = 0;
    for(int m = 0; m < months; ++m) { const int tot = v * ratePermille + carry; carry = tot % 1000; v = std::min(cap, std::max(0, v + perMonth - tot / 1000)); }
    return v;
  }
  // Months until `have` reaches `need`, or -1 if training can never beat retirement within 50 years.
  static int monthsToReach(int have, int need, int perMonth, int cap, int ratePermille = RETIRE_PERMILLE) {
    if(have >= need) return 0;
    int v = have, carry = 0;
    for(int m = 1; m <= 600; ++m) { const int tot = v * ratePermille + carry; carry = tot % 1000; v = std::min(cap, std::max(0, v + perMonth - tot / 1000)); if(v >= need) return m; }
    return -1;
  }
  int techCarry = 0, engCarry = 0;          // fractions of a person (per 1000) not yet lost
  int technicians = 0, engineers = 0;      // skilled people living in the city
  int techNeed = 0, engNeed = 0, campuses = 0;
  int techCoverage = 1000, engCoverage = 1000; // per mille of the need that is staffed
  int churchesWorking=0,spiritualCoverage=0;
  int residents = 0, schoolsWorking = 0, universitiesWorking = 0, lightFactories = 0, heavyFactories = 0;
  int techTrainedMonth = 0, engTrainedMonth = 0, skilledLeftMonth = 0;
  int campusSpeed() const { return std::min(techCoverage, engCoverage); }   // per mille
  // Factories: 25% speed with no skilled staff, rising to 100% as the staff they need appear.
  int industrySpeed() const { return FACTORY_UNSKILLED_SPEED + (1000 - FACTORY_UNSKILLED_SPEED) * campusSpeed() / 1000; }
  // A machine running at `speed` per mille works that share of its ready days (deterministic).
  static bool skilledDay(int& credit, int speed) {
    credit = std::min(credit + speed, 2000);
    if(credit < 1000) return false;
    credit -= 1000; return true;
  }
  std::vector<Advice> advise(World& world) const;
  std::array<AdvisorReport, DEPARTMENTS> advisorReports(World& world) const;
  static Department departmentFor(int group);
  unsigned advisorSeats = 0;
  int appointAdvisors();

  // ---- The mayor's mandate: where he works, how fast, and how much he may spend -------
  // mayorMode: 0 = OFF (he only advises and builds nothing), 2 = ON (builds inside his area and budget).
  // (mayorMode 1 is the old square "district manager", kept so old cities still load.)
  bool fullAutonomy = false;
  void setFullAutonomy(World&,bool);
  int autonomousStep(World&,bool,bool,bool&,std::string&);
  int mayorScope = 0;      // 0 whole city, 1 one district, 2 a zone drawn on the map
  int mayorDistrict = -1;  // index into `districts` when mayorScope == 1
  int mayorX0 = 0, mayorY0 = 0, mayorX1 = 0, mayorY1 = 0; // zone when mayorScope == 2 (inclusive)
  int mayorPace = 2;       // 1 careful, 2 normal, 3 fast
  int mayorBuiltMonth = 0, mayorRoadsMonth = 0;
  std::string cityName;
  int mayorBuildingsPerMonth() const { static const int v[] = {1, 3, 6}; return v[std::clamp(mayorPace, 1, 3) - 1]; }
  int mayorRoadTilesPerMonth() const { static const int v[] = {4, 12, 30}; return v[std::clamp(mayorPace, 1, 3) - 1]; }
  void mayorBounds(World& world, int& x0, int& y0, int& x1, int& y1) const; // upper bounds exclusive
  void setMayorScopeCity();
  void setMayorScopeDistrict(int index);
  void setMayorScopeZone(World& world, int x0, int y0, int x1, int y1);
  std::string mayorScopeText() const;
  int mayorStep(World& world, bool allowBuilding, bool allowRoad, bool& builtRoad, std::string& report);
  void renameCity(std::string name);

  // ---- Districts: zones the player draws on the map, types and names -----------------
  // A district is a rectangle (it may cover existing buildings). Its type says what the player
  // wants it to become. Matching buildings inside it form a cluster with real effects:
  //   Industrial: 2+ factories inside -> they run 20% faster (helps while staff are short).
  //   Technology: a campus with a school or university in the same district runs 20% faster.
  //   University: schools and universities inside train 25% more people.
  //   Residential: supplied homes on clean land gain a modest desirability bonus.
  //   Farming / Trade: no speed effect yet; advisors check storage, roads and ports.
  enum DistrictType { DIST_INDUSTRIAL = 1, DIST_TECH = 2, DIST_FARMING = 3, DIST_TRADE = 4, DIST_UNIVERSITY = 5, DIST_GENTRIFY = 6, DIST_HERITAGE = 7, DIST_RESIDENTIAL = 8 };
  static constexpr int MAX_DISTRICTS = 12, DISTRICT_CLUSTER_BONUS = 200 /*per mille*/, UNIVERSITY_DISTRICT_TRAINING = 125 /*percent*/;
  struct District { int type = 0, x0 = 0, y0 = 0, x1 = 0, y1 = 0; std::string name; };
  struct DistrictStats {
    int buildings = 0, homes = 0, schools = 0, universities = 0, campuses = 0, factories = 0, farms = 0;
    int backedUpFarms = 0, ports = 0, warehouses = 0, markets = 0, fit = 0, bestType = 0;
  };
  std::vector<District> districts;
  std::vector<DistrictStats> districtStats; // recomputed each month, not saved
  static const char* districtTypeName(int type);
  int districtAt(int x, int y) const;                // index of the district covering a tile, or -1
  bool addDistrict(World& world, int type, int x0, int y0, int x1, int y1, std::string name); // false if invalid or full
  void removeDistrict(int index);
  void renameDistrict(int index, std::string name);
  void retypeDistrict(World& world, int index, int type);
  void updateDistricts(World& world);
  // Extra speed (per mille, multiplicative) a machine at (x,y) gets from its district. kind: 0 factory, 1 campus.
  int districtBonusAt(int x, int y, int kind) const;
  std::string describeDistrict(int index) const;     // one line for City Hall

  // ---- Five-year plan: the mayor's long-term strategy -------------------------------
  // The mayor proposes a plan (goals, cost, expected outcome). You approve, change focus or
  // budget, or reject it. An approved plan steers what the mayor builds. After five years
  // (5 x NUMOF_DAYS_IN_YEAR days) the plan is judged against its goals.
  enum PlanState { PLAN_IDLE = 0, PLAN_PROPOSED = 1, PLAN_ACTIVE = 2, PLAN_REJECTED = 3 };
  enum PlanFocus { FOCUS_LIVABLE = 1, FOCUS_SKILLS = 2, FOCUS_TECH = 3,
    FOCUS_INDUSTRY, FOCUS_HOUSING, FOCUS_TRANSIT, FOCUS_SAFETY, FOCUS_GREEN,
    FOCUS_SUPPLY, FOCUS_RECOVERY, LAST_FOCUS = FOCUS_RECOVERY };
  static const char* focusName(int focus);
  // Two explicit construction targets for each new capital plan.
  struct Project { int group=0, baseline=0, target=0; };
  std::array<Project,2> projects{};
  void suggestFocus(World&, int focus);
  std::string planProgress(World&) const;
  static constexpr int PLAN_YEARS = 5, MAX_PLAN_BUDGET = 2000000;
  int planState = 0, planFocus = 0, planNumber = 0, planStartDay = 0, planNextProposalDay = 0;
  int planBudgetYear = 0, planEstimate = 0, planSpent = 0, planBudgetBefore = 0, planModeBefore = 0, planAuto = 0;
  int tgtSchools = 0, tgtHealth = 0, tgtParks = 0, tgtUniversities = 0, tgtCampuses = 0;
  int tgtTechnicians = 0, tgtEngineers = 0, tgtApproval = 0;
  int baseSchools = 0, baseHealth = 0, baseParks = 0, baseUniversities = 0, baseCampuses = 0;
  int baseTechnicians = 0, baseEngineers = 0, baseApproval = 0;
  int plansDone = 0, plansSucceeded = 0;
  std::string planWhy, planResult;
  void updatePlan(World& world);                       // monthly: propose, adopt, evaluate
  void proposePlan(World& world, int forcedFocus = 0); // builds goals, cost and expected outcome
  void approvePlan(World& world);
  void rejectPlan(World& world);
  void changePlanFocus(World& world);                  // propose again with the next focus
  void adjustPlanBudget(World& world, int delta);
  bool planNextBuild(World& world, ConstructionGroup*& group, std::string& reason) const;
  std::vector<std::string> planLines(World& world) const; // text for the City Hall page
  // Real active-play milliseconds, deliberately independent of simulation days.
  int skyMode = 0; // 0 occasional nights, 1 permanent day, 2 permanent night
  uint32_t regionalEventSeed = 0;
  int scenarioGoal = 0, scenarioStart = 0, achievementFlags = 0;
  int visitorDemand = 0, tourismProviders = 0;
  bool holidaySnow = false; // Runtime computer calendar; never serialized.
  int weatherMode = 0; // 0 changing, 1 clear, 2 clouds, 3 rain, 4 storm, 5 snow
  int skyPhase = 0; // daylight, dusk, night, dawn
  int skyElapsed = 0;
  int skyDuration = 720000;
  int weather = 0;
  int weatherElapsed = 0;
  int weatherDuration = 24000;
  static constexpr int maxWeatherDuration = 480000;
  int snowRemainder = 0; // fractional snow/melt milliseconds, transient
  int snowCover = 0; // 0..12000, rises while snowing and melts after the storm
  bool quickSeasons = false;
  int quickSeasonClock = 0;
  int weatherSeason = -1;
  // Keep the visual year independent of simulated crops, taxes and tourism.
  // One bounded counter tracks the introductory year and all subsequent years.
  static constexpr int hourMs = 3600000;
  int seasonClock = 0;
  int seasonChoice = -1; // automatic, or 0 winter through 3 autumn
  int displaySeason() const {
    if(holidaySnow) return 0;
    if(quickSeasons) return quickSeasonClock / 120000;
    if(seasonChoice >= 0) return seasonChoice;
    const int index = seasonClock < 4*hourMs ? seasonClock/hourMs :
      (seasonClock-4*hourMs)/(2*hourMs);
    return (index+1)%4; // start in spring
  }
  void advanceSeasons(unsigned elapsed) {
    if(holidaySnow || quickSeasons || seasonChoice >= 0) return;
    const auto next = seasonClock + static_cast<unsigned long long>(elapsed);
    seasonClock = next < 4*hourMs ? int(next) :
      4*hourMs + int((next-4*hourMs)%(8*hourMs));
  }
  int visualTime = 0;
  static constexpr int maxAirportFare = 20;
  int airportFare = 5;
  int ticketsPerDay() const {
    return (600+visitorDemand*4)/(10+4*std::max(0,airportFare-1));
  }
  unsigned int randomState = 173831;
  static constexpr int BaseTaxLimit = 30, MaxTaxLimit = 70;
  int incomeTaxLimit = BaseTaxLimit;
  bool taxReferendum = false;
  int approval = 60, electionCount = 0, lastVote = 60;
  int nextElection = 4800;
  int poweredHomes = 0, homes = 0, amenities = 0;
  int operatingBusinesses = 0, newJobs = 0;
  bool pedestrians = true;
  bool districtOutlines = true;
  int mayorMode = 0; // advice only, district manager, city manager
  int mayorBudget = 10000, mayorSpent = 0, mayorYear = -1;
  int districtX = 0, districtY = 0, mayorProjects = 0;
  bool mayorServices = true, mayorParks = true, mayorRoads = false;
  std::string mayorReport = "Advice only: no spending authority granted.";
  void runMayor(World& world);
  static constexpr size_t newsLimit = 48;
  std::vector<std::string> news;
  std::vector<unsigned char> land;
  int landSide = 0, season = 0, lastPopulation = -1;
  int autonomyMonth = -1, lastEdition = -1;
  static constexpr bool holiday(int month, int day) {
    return (month == 11 && day >= 15) || month == 12 || (month == 1 && day >= 1 && day <= 15);
  }
  // The live computer calendar takes precedence over the city calendar and
  // weather preference. Preserve the underlying preference and seeded events.
  void setHolidaySnow(bool active) {
    if(active && !holidaySnow) {
      // A city opened during the holidays should already look wintry.
      snowCover = 12000;
      snowRemainder = 0;
    }
    holidaySnow = active;
  }
  // Use the world seed once at generation. Loaded cities keep their saved RNG state.
  void seedWeather(uint32_t seed) {
    randomState = seed ^ 0x9e3779b9u;
    if(!randomState) randomState = 173831;
  }
  static int seasonAt(int days);
  static const char* seasonName(int index);
  static int harvestPercent(int days);
  static int dailyNeed(const Construction& c, int item);
  // Thousandths of one essential goods purchase/operating batch held by
  // actual consumers. Stock sitting in transport or export stores is not supply.
  static int goodsReadiness(const World& world);
  static int laborReadiness(const World& world);
  void attractResidents(World& world);
  static bool develops(int group);
  static std::string supplyBlock(const Construction& c);
  int valueAt(MapPoint p) const;
  int propertyPrice(MapPoint p) const;
  bool isDistrict(MapPoint p, DistrictType type) const;
  ConstructionGroup* redevelopmentOption(World& w, MapPoint site) const;
  bool redevelopFactory(World& w, MapPoint site, ConstructionGroup& replacement);
  void assessLand(World& w);
  void developCity(World& w);
  void publish(World& w);
  unsigned int random() { randomState ^= randomState << 13; randomState ^= randomState >> 17; randomState ^= randomState << 5; return randomState; }
  void advance(int milliseconds) {
    advanceSeasons(std::max(0,milliseconds));
    milliseconds = std::clamp(milliseconds, 0, 250);
    visualTime = (visualTime + milliseconds) % 3600000;
    skyElapsed += milliseconds;
    if(skyElapsed >= skyDuration) {
      skyElapsed -= skyDuration;
      skyPhase = (skyPhase + 1) % 4;
      skyDuration = (skyPhase == 0) ? 480000 + random()%480001 :
        (skyPhase == 2) ? 180000 + random()%180001 : 45000;
    }
    if(quickSeasons) quickSeasonClock = (quickSeasonClock + milliseconds) % 480000;
    const int outdoorSeason = displaySeason();
    weatherElapsed += milliseconds;
    // Use the visual season for weather. Do not disturb the simulation RNG.
    // Do not interrupt storms on every change of season at fast game speeds.
    if(weatherSeason != outdoorSeason || weatherElapsed >= weatherDuration) {
      weatherSeason = outdoorSeason;
      weatherElapsed = 0;
      const int roll = random()%100;
      static constexpr int clear[] = {34, 42, 65, 40};
      static constexpr int cloud[] = {63, 65, 83, 65};
      static constexpr int snow[]  = {91, 70, 83, 70};
      weather = roll < clear[outdoorSeason] ? 0 :
        roll < cloud[outdoorSeason] ? 1 :
        roll < snow[outdoorSeason] ? 4 :
        roll < (outdoorSeason == 0 ? 98 : 95) ? 2 : 3;
      const int minimum = weather == 4 ? 300000 : 180000;
      weatherDuration = minimum + random()%180001;
    }
    if(outdoorSeason == 2 && weather == 4) weather = 1;
    // Roughly 48 seconds to settle, 2–4 minutes to thaw. Winter retains
    // some snow between showers; warmer seasons clear it naturally.
    const int target = currentWeather() == 4 ? 12000 :
      outdoorSeason == 0 && weatherMode == 0 ? 3000 : 0;
    if(snowCover != target) {
      const int divisor = snowCover < target ? 4 : (outdoorSeason == 0 ? 20 : 10);
      snowRemainder += milliseconds;
      const int change = snowRemainder / divisor;
      snowRemainder %= divisor;
      snowCover = snowCover < target ? std::min(target,snowCover+change) :
                                       std::max(target,snowCover-change);
    } else snowRemainder = 0;
  }
  int darkness() const {
    if(skyMode == 1) return 0;
    if(skyMode == 2) return 1000;
    if(skyPhase == 0) return 0;
    if(skyPhase == 2) return 1000;
    int fade = std::clamp(skyElapsed * 1000 / std::max(1, skyDuration), 0, 1000);
    return skyPhase == 1 ? fade : 1000 - fade;
  }
  int currentWeather() const {
    if(holidaySnow) return 4;
    if(weatherMode) return weatherMode - 1;
    return weather;
  }
  int lightningFlash() const {
    return currentWeather() == 3 && visualTime % 19000 < 180 ? visualTime / 19000 : -1;
  }
  int solarPercent() const {
    const int sky = 100 - darkness()/10;
    const int cloud = currentWeather() == 0 ? 100 : currentWeather() == 1 ? 70 : currentWeather() == 2 ? 45 : 25;
    return sky * cloud / 100;
  }
  void headline(const std::string& text) {
    news.insert(news.begin(), text);
    if(news.size() > newsLimit) news.resize(newsLimit);
  }
  void updateWorkforce(World& world);
  void updateCity(World& world);
};
