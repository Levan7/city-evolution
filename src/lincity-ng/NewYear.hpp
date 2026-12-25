// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <ctime>

// Runtime only. A save loaded on January 1 must never start a celebration.
class NewYear {
  int armedYear = -1;
  int lastShow = -1;
  int elapsed = -1;
public:
  static constexpr int duration = 24000;
  int milliseconds() const { return elapsed; }
  int pollInterval() const { return armedYear >= 0 ? 100 : 10000; }
  void advance(int ms) {
    if(elapsed >= 0 && (elapsed += ms) >= duration) elapsed = -1;
  }
  bool observe(const std::tm& local) {
    const int year=local.tm_year+1900;
    const bool eve=local.tm_mon==11 && local.tm_mday==31 &&
                   local.tm_hour==23 && local.tm_min==59;
    const bool midnight=local.tm_mon==0 && local.tm_mday==1 &&
                        local.tm_hour==0 && local.tm_min==0 && local.tm_sec<10;
    const bool start=midnight && armedYear==year && year>lastShow;
    armedYear=eve ? year+1 : -1;
    if(start) {
      lastShow=year;
      elapsed=0;
    }
    return start;
  }
};
