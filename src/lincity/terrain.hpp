// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "MapPoint.hpp"
#include <string>
class World;
class Map;

namespace Terrain {
constexpr int maxLevel = 10;
constexpr int pixelStep = 8; // height per level at the default 128x64 tile size
constexpr int editCost = 50;
constexpr int castleSize = 3;
enum class Edit { Lower, Raise, Flatten };
void generate(World&, unsigned seed);
bool levelFootprint(const Map&, MapPoint, int size);
std::string edit(World&, MapPoint, Edit);
bool addCastle(World&, unsigned seed);
void updateCastle(World&);
}
