// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include "commodities.hpp"

class World;
// Transient counters of the latest completed warehouse distribution pass.
// Not persisted: a newly loaded city reports no telemetry until its next day.
struct FreightDiagnostics {
  int day=-1, warehouses=0, connected=0;
  std::array<long long,STUFF_COUNT> byRoute{}, byCart{}, routeUsed{}, routeCapacity{};
  std::array<int,STUFF_COUNT> saturatedTiles{};
};
inline constexpr int WarehouseFreightRange = 48;
void distributeWarehouseFreight(World&);
void distributeMarketGoods(World&);
void distributeMarketLabor(World&);
void distributeMetroSupplies(World&);
