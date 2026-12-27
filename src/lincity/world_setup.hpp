// SPDX-License-Identifier: GPL-2.0-or-later
// Shared map-creation policy for the Expanded Worlds community build.
#ifndef LINCITY_WORLD_SETUP_HPP
#define LINCITY_WORLD_SETUP_HPP

#include <algorithm>
#include <array>
#include <string>

namespace WorldSetup {
struct SizePreset { int side; const char* name; };
inline constexpr std::array<SizePreset, 6> sizes{{
  {50, "Small"}, {100, "Medium-small"}, {150, "Medium"},
  {200, "Large"}, {300, "Huge"}, {400, "Vast"}
}};
inline constexpr int emptyStartMoney = 200000;
inline constexpr int villageStartMoney = 100000;
inline int nextSize(int current, bool larger) {
  if(larger) {
    for(const auto& size : sizes) if(size.side > current) return size.side;
    return sizes.back().side;
  }
  for(auto it = sizes.rbegin(); it != sizes.rend(); ++it)
    if(it->side < current) return it->side;
  return sizes.front().side;
}
inline std::string label(int side) {
  std::string name = "Custom";
  for(const auto& size : sizes) if(size.side == side) name = size.name;
  return name + "  " + std::to_string(side) + " x " + std::to_string(side);
}
inline int boundedSize(int side) { return std::clamp(side, 50, 400); }
// Fraction of the visible map reserved for the southern ocean. Scale with
// map size so medium worlds remain land-rich and vast worlds gain coastline.
inline constexpr double coastFraction(int side) {
  return side < 150 ? 0.0 : 0.045 + 0.00030 * std::clamp(side - 150, 0, 250);
}
inline constexpr double riverFraction(int side) {
  return 0.032 + 0.00008 * std::clamp(side - 50, 0, 350);
}
inline int altitudeStep(int low, int high) { return std::max(1, (high - low) / 10); }
}
#endif
