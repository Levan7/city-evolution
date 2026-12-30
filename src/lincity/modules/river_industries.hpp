// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "lincity/lintypes.hpp"

bool isDepositIndustry(int group);
bool depositSurveyDone(const World& world, int group);
int depositSurveyCost(int group);
bool hasResourceDeposit(const World& world, MapPoint point, int group);
void surveyDeposit(World& world, int group);
void generateMineralDeposits(World& world);

void registerRiverIndustries(bool resources);
bool touchesNavigableWater(const World& world, MapPoint origin, int size);
std::vector<MapPoint> shorelineWater(const World& world, MapPoint origin, int size);
std::vector<MapPoint> waterRoute(const World& world, MapPoint start, MapPoint goal, int maxDistance, bool openOnly = false);
bool openBoatWater(const World& world, MapPoint point);
bool coastalOpening(const World& world, MapPoint point);
std::vector<MapPoint> coastalWaterRoute(const World& world, MapPoint start);
void updateRegionalEconomy(World& world);
bool floodDisrupts(const World& world, MapPoint point);
int regionalEvent(const World& world, int day);
int gridTradePrice(const World& world);
std::string regionalGoals(const World& world);

class RiverIndustry : public Construction {
public:
  RiverIndustry(World& world, ConstructionGroup* group);
  void place(MapPoint point) override;
  void update() override;
  void report(Mps& mps, bool production) const override;
  void save(xmlTextWriterPtr writer) const override;
  bool loadMember(xmlpp::TextReader& reader, unsigned int version) override;
  std::string status() const;
  int workingDays = 0, busy = 0, reserve = 0;
  bool operating = false;
  int batchNeed(Commodity item) const;
  std::string operatingBlocker(int& drivers) const;
};

inline constexpr int batteryCapacity = 36000;
inline constexpr int batteryRate = 2400;
