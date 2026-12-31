// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "MapPoint.hpp"
#include <string>
#include <array>
class World;
class Map;

namespace Terrain {
constexpr int maxLevel = 32;
constexpr int pixelStep = 20; // height per level at the default 128x64 tile size
constexpr int editCost = 50;
constexpr int maxWaterDrop = 2;
constexpr int castleSize = 5;
constexpr int legacyCastleSize = 3;
enum class Edit { Lower, Raise, Flatten };
enum class Relief { Rolling=1, Mountainous=2, Alpine=3 };
void generate(World&, unsigned seed, Relief relief=Relief::Alpine);
bool buildableFootprint(const Map&, MapPoint, int size);
void gradeFoundation(Map&, MapPoint, int size);
bool rampSurface(const Map&, MapPoint);
bool slopedRamp(const Map&, MapPoint);
// Preserve authored bridge approaches and grade their road platforms to water level.
void gradeBridgeApproaches(Map&, int x0, int y0, int x1, int y1);
// Smooth open-ground corners; buildings, roads, trees and water retain level platforms.
bool smoothGround(const Map&, MapPoint);
std::array<float,4> surfaceLevels(const Map&, MapPoint);
int slopeShade(const Map&, MapPoint);
bool waterfall(const Map&, MapPoint upper, MapPoint lower);
bool cascadeBank(const Map&, MapPoint);
bool levelFootprint(const Map&, MapPoint, int size);
std::string edit(World&, MapPoint, Edit);
bool addCastle(World&, unsigned seed);
void updateCastle(World&);
}
