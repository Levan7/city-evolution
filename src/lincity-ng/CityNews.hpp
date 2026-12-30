// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <vector>
#include <utility>

namespace CityNews {
struct Edition {
  std::string date, summary, treasury;
};

// Read the existing save format as well as fresh cities. Unrecognized entries
// are kept as news events rather than discarded or assigned invented dates.
inline Edition monthly(const std::string& line) {
  if(line.rfind("Year ",0)!=0) return {};
  const auto first=line.find(" | ");
  if(first==std::string::npos) return {};
  const auto second=line.find(" | ",first+3);
  const auto treasury=line.find(". Treasury $");
  if(second==std::string::npos || treasury==std::string::npos || treasury<second+3) return {};
  Edition result;
  result.date=line.substr(0,first)+" — "+line.substr(first+3,second-first-3);
  result.summary=line.substr(second+3,treasury-second-3)+".";
  const std::string amount=line.substr(treasury+12);
  result.treasury=amount.rfind("-",0)==0 ? "Treasury: -$"+amount.substr(1) : "Treasury: $"+amount;
  return result;
}

struct Event { std::string period, text; };
inline std::vector<Event> events(const std::vector<std::string>& news) {
  std::vector<Event> out;
  std::string period="Since the last monthly review";
  for(const auto& line : news) {
    const auto edition=monthly(line);
    if(!edition.date.empty()) period="Before the "+edition.date+" review";
    else if(!line.empty()) out.push_back({period,line});
  }
  return out;
}
}
