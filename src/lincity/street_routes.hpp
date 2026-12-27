// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "MapPoint.hpp"
#include <vector>
class World;
bool isStreetTile(const World&,MapPoint);
// Returns adjacent steps excluding start, with no repeated tile. Empty means no useful trip.
std::vector<MapPoint> planStreetTrip(const World&,MapPoint,unsigned seed);

// Return a new adjacent destination trip, or a single legal step if a road
// edit has shortened an existing actor's network. New actors still require
// a proper trip (planStreetTrip).
std::vector<MapPoint> continueStreetTrip(const World&,MapPoint,unsigned seed);
bool isStreetStep(const World&,MapPoint from,MapPoint to);
