// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <map>
#include <string>
#include <vector>
class World; class Construction; class MapPoint;
struct CivicServices {
 enum Service { EDUCATION, HEALTH, FIRE, POLICE };
 enum Kind { FIRE_CALL, MEDICAL_CALL, CRIME_CALL, ZOMBIE_CALL };
 struct Incident { int id,kind,target,severity,age; int stolen=0; };
 struct Unit { int kind,home,call,step=0,credit=0,working=0; bool returning=false; std::vector<int> path; };
 std::array<int,4> budget{100,100,100,100};
 bool autoBudget=false,autoTax=false,zombiesEnabled=true,zombieNoticePending=false;
 int taxReviewedDay=-1;
 int lastLaborTaxBase=-1; // optional for older saves
 void adjustFunding(const World&, bool immediate);
 long long laborTaxBase(const World&) const;
 int taxCeiling=15,reserve=25000,education=0,crime=0,sickTotal=0,exposureMonths=0,zombieCooldown=0,nextId=1,resolved=0,forceBurn=-1;
 int justiceCoverage=0, bankRate=5, defaultRate=0;
 int crimeReports=0, theftsSolved=0, corruptionMonths=0, missingFunds=0;
 int lastBankNet=0;
 bool corruptionNoticePending=false;
 bool policeAvailable(const World&) const;
 int policeProtection(const World&,MapPoint) const;
 static int protestFireRisk(int approval,int protection);
 std::string neighborhood(const World&,int target) const;
 bool reportTheft(World&,int target);
 void lawAndFinance(World&,int population,int unemployed,int courts,int banks,int stations);
 unsigned rng=728391;
 std::map<int,int> sick; std::vector<Incident> incidents; std::vector<Unit> units; std::string pendingLoad;
 bool funded(int s,int day,int seed) const;
 int cost(int s,int base,int day,int seed) const;
 int illAt(int id) const;
 bool burningAt(int id) const;
 bool fireResponseAt(int id) const;
 bool beginFire(World&,Construction&);
 bool addIncident(int kind,int target,int severity);
 std::vector<int> route(const World&,int home,int target) const;
 int terrainCost(const World&,int id,int home,int target) const;
 bool stationReady(const Construction&,int service) const;
 // ---- Taxes -----------------------------------------------------------------------------
 // fiscal(): last completed year's tax income and running costs (construction excluded).
 struct Fiscal { long long revenue=0, operating=0, incomeTax=0; int population=0; };
 Fiscal fiscal(const World&) const;
 Fiscal monthToDate, lastMonth;
 bool hasMonthlyHistory = false;
 std::string fundingNote;
 Fiscal monthlyFiscal(const World&) const;
 // The income-tax rate the financial advisor recommends, and why. Never above the ceiling.
 int recommendedTax(const World&, std::string* why=nullptr) const;
 // Button "Auto-adjust taxes": jump to the recommended rate right now (any month, any size of change).
 std::string applyRecommendedTax(World&);
 // Monthly automation while auto tax is ON: moves one point per month toward the recommended rate.
 void adjustTaxes(World&);
 std::string financialAdvice(const World&) const;
 std::string debtAdvice(const World&) const;
 std::string taxNote; // last automatic change and its reason (shown in the budget window, not saved)
 void update(World&); void monthly(World&);
 std::string save() const; void load(const std::string&,int side);
 unsigned random(){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
};
