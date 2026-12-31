/* ---------------------------------------------------------------------- *
 * src/lincity/xmlloadsave.cpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2024-2025 David Bears <dbear4q@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
** ---------------------------------------------------------------------- */

#include "xmlloadsave.hpp"

#include <libxml++/parsers/textreader.h>  // for TextReader
#include <libxml++/ustring.h>             // for ustring
#include <libxml/parser.h>                // for XML_PARSE_NONET, xmlOutputB...
#include <libxml/xmlIO.h>                 // for xmlOutputBufferClose, xmlOu...
#include <libxml/xmlerror.h>              // for XML_ERR_OK
#include <libxml/xmlreader.h>             // for xmlReaderForIO, xmlTextRead...
#include <libxml/xmlversion.h>            // for LIBXML_VERSION
#include <libxml/xmlwriter.h>             // for xmlTextWriterWriteElement
#include <zlib.h>                         // for gzclose, gzFile, gzopen
#include <algorithm>                      // for max, min
#include <array>                          // for array
#include <cassert>                        // for assert
#include <cctype>                         // for isspace
#include <charconv>                       // for from_chars_result, from_chars
#include <fmt/format.h>                   // for format
#include <system_error>                   // for errc
#include <cstdio>                         // for NULL, size_t
#include <deque>                          // for deque
#include <filesystem>                     // for path
#include <functional>                     // for function
#include <iostream>                       // for basic_ostream, operator<<
#include <list>                           // for list, _List_iterator
#include <limits>
#include <memory>                         // for allocator, unique_ptr, shar...
#include <regex>                          // for operator==, regex_match, regex
#include <set>                            // for set
#include <sstream>                        // for basic_ostringstream
#include <stdexcept>                      // for runtime_error, invalid_argu...
#include <string>                         // for basic_string, operator==
#include <system_error>                   // for system_error, make_error_code
#include <unordered_map>                  // for unordered_map, operator!=
#include <utility>                        // for pair
#include <vector>                         // for vector

#include "MapPoint.hpp"                   // for MapPoint
#include "commodities.hpp"                // for Commodity, CommodityRule
#include "lin-city.hpp"                   // for VOLATILE_FLAGS, FLAG_CRICKE...
#include "lintypes.hpp"                   // for xmlTextWriterPtr, Construction
#include "stats.hpp"                      // for Stats, Stat
#include "util.hpp"                       // for used_in_assert
#include "util/xmlutil.hpp"               // for xmlParse, xmlStr, xmlFormat
#include "modules/river_industries.hpp"
#include "world.hpp"                      // for World, MapTile, Map, Ground
#include "world_setup.hpp"
#include "terrain.hpp"
#include "modules/public_transport.hpp"

template<typename X>
static inline const xmlStrF f(const X x) { return xmlFormat(x); }
template<typename X>
static inline const xmlStrF fx(const X x) { return xmlFormatHex(x); }
template<typename X>
static inline X p(const xmlpp::ustring& s) { return xmlParse<X>(s); }

// Strict 64-bit parse for fields where a damaged value must not be guessed at.
// The whole text (ignoring surrounding whitespace) has to be one number that
// fits in 64 bits. Failures throw std::runtime_error, which the load dialog
// reports to the player; std::stoll would throw a std::logic_error instead,
// which nothing on the load path catches.
static long long parseChecked64(const xmlpp::ustring& s, const char* field) {
  const std::string text(s);
  const char* begin = text.data();
  const char* end = begin + text.size();
  while(begin < end && std::isspace(static_cast<unsigned char>(*begin))) ++begin;
  while(end > begin && std::isspace(static_cast<unsigned char>(end[-1]))) --end;
  long long value = 0;
  const auto result = std::from_chars(begin, end, value);
  if(result.ec == std::errc::result_out_of_range)
    throw std::runtime_error(fmt::format(
      "Save file is damaged: {} is out of range ({:?}).", field, text));
  if(begin == end || result.ec != std::errc{} || result.ptr != end)
    throw std::runtime_error(fmt::format(
      "Save file is damaged: {} is not a valid number ({:?}).", field, text));
  return value;
}

// Validate save dimensions before Map allocates side*side tile storage.
static int checkedMapSize(const xmlpp::ustring& text) {
  const auto side = parseChecked64(text, "map size");
  if(side < WorldSetup::sizes.front().side || side > WorldSetup::sizes.back().side)
    throw std::runtime_error("Save file is damaged: map size must be between 50 and 400.");
  return static_cast<int>(side);
}

static int checkedSaveInt(const xmlpp::ustring& text, const char* field) {
  const auto value = parseChecked64(text, field);
  if(value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max())
    throw std::runtime_error(fmt::format("Save file is damaged: {} is out of range.", field));
  return static_cast<int>(value);
}

static int checkedLegacyDifference(int value, int diff) {
  const auto previous = static_cast<long long>(value) - diff;
  if(previous < std::numeric_limits<int>::min() || previous > std::numeric_limits<int>::max())
    throw std::runtime_error("Save file is damaged: legacy pbar difference is out of range.");
  return static_cast<int>(previous);
}

static void saveGlobals(xmlTextWriterPtr xmlWriter, const World& world);
static void loadGlobals(xmlpp::TextReader& xmlReader, World& World,
  unsigned int ldsv_version
);
static void loadGlobals_v2130(xmlpp::TextReader& xmlReader, World& world,
  unsigned int ldsv_version
);
static void saveMap(xmlTextWriterPtr xmlWriter, const Map& map);
static void loadMap(xmlpp::TextReader& xmlReader, World& world,
  unsigned int ldsv_version
);
static void saveMapTile(xmlTextWriterPtr xmlWriter, const MapTile& tile);
static void loadMapTile(xmlpp::TextReader& xmlReader, MapTile& tile,
  unsigned int ldsv_version
);
template<typename A>
static void writeArray(xmlTextWriterPtr xmlWriter, const A& array,
  std::function<void(xmlTextWriterPtr, const typename A::value_type&)>
    writeElement
);
template<typename A>
static void readArray(xmlpp::TextReader& xmlReader, A& array,
  std::function<void(xmlpp::TextReader&, typename A::value_type&)> readElement
);
static void readArray_old(xmlpp::TextReader& xmlReader, std::deque<int>& array);
static void readPbar_old(xmlpp::TextReader& xmlReader, std::deque<int>& array);
static void readPbar_old(xmlpp::TextReader& xmlReader,
  std::deque<Stats::Inventory<>>& array
);

void
World::save(const std::filesystem::path& filename) const {
  gzFile gz_file = gzopen(filename.string().c_str(), "wb");
  if(!gz_file)
    throw std::runtime_error(
      std::string("failed to open file: ") + filename.string());

  // libxml2 before 2.13 does not expose xmlTextWriterClose. Always
  // capture write and close errors in the gzip callbacks (including ENOSPC
  // while zlib flushes its buffered data on close).
  struct SaveOutput {
    gzFile file;
    bool failed = false;
  } output{gz_file};
  int xmlStatus = 0;
  {
  xmlOutputBufferPtr xmlWriterBuffer = xmlOutputBufferCreateIO(
    [](void *ctx, const char *buf, int len) {
      auto& out = *static_cast<SaveOutput*>(ctx);
      if(gzwrite(out.file, buf, len) != len) {
        out.failed = true;
        return -1;
      }
      return len;
    },
    [](void *ctx) {
      auto& out = *static_cast<SaveOutput*>(ctx);
      if(gzclose(out.file) != Z_OK) out.failed = true;
      out.file = nullptr;
      return out.failed ? -1 : 0;
    },
    &output, nullptr);
  if(!xmlWriterBuffer) {
    gzclose(gz_file);
    throw std::runtime_error("failed to create XML output buffer");
  }
  xmlTextWriterPtr xmlWriter = xmlNewTextWriter(xmlWriterBuffer);
  if(!xmlWriter) {
    xmlOutputBufferClose(xmlWriterBuffer);
    throw std::runtime_error("failed to create XML text writer");
  }
  std::shared_ptr<xmlTextWriter> xmlWriterCloser(xmlWriter,
    [&xmlStatus](xmlTextWriterPtr xmlWriter) {
      #if LIBXML_VERSION >= 21300
      if(xmlTextWriterClose(xmlWriter) != XML_ERR_OK) xmlStatus = -1;
      #endif
      xmlFreeTextWriter(xmlWriter);
    }
  );

#ifdef DEBUG
  xmlTextWriterSetIndent(xmlWriter, true);
  xmlTextWriterSetIndentString(xmlWriter, (xmlStr)"  ");
#else
  xmlTextWriterSetIndent(xmlWriter, false);
#endif

  xmlTextWriterStartDocument(xmlWriter, NULL, NULL, NULL);
  xmlTextWriterWriteComment(xmlWriter,
    (xmlStr)"This file is a lincity savegame.");
  xmlTextWriterStartElement(xmlWriter, (xmlStr)"lc-game");
    xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"ldsv-version",
      f<unsigned int>(LOADSAVE_VERSION_CURRENT));
    xmlTextWriterStartElement(xmlWriter, (xmlStr)"globals");
      saveGlobals(xmlWriter, *this);
    xmlTextWriterEndElement(xmlWriter);
    xmlTextWriterStartElement(xmlWriter, (xmlStr)"map");
      saveMap(xmlWriter, map);
    xmlTextWriterEndElement(xmlWriter);
  xmlTextWriterEndElement(xmlWriter);
  if(xmlTextWriterEndDocument(xmlWriter) < 0 ||
     xmlTextWriterFlush(xmlWriter) < 0) xmlStatus = -1;
  } // end scope: close the XML writer and gzip stream.
  if(xmlStatus || output.failed)
    throw std::runtime_error("Failed to write complete save: " + filename.string());
}

std::unique_ptr<World>
World::load(const std::filesystem::path& filename) {
  gzFile gz_file = gzopen(filename.string().c_str(), "rb");
  if(!gz_file)
    throw std::runtime_error(
      std::string("failed to open file: ") + filename.string());

  xmlTextReaderPtr xmlCReader = xmlReaderForIO(
    [](void *ctx, char *buf, int len){
      return gzread((gzFile)ctx, buf, len);},
    [](void *ctx){return gzclose((gzFile)ctx);},
    gz_file,
    NULL,
    NULL,
    XML_PARSE_NONET
  );
  if(!xmlCReader) {
    gzclose(gz_file);
    throw std::runtime_error("failed to initialize XML parser");
  }

  xmlpp::TextReader xmlReader(xmlCReader);

  // initialize the reader and seek to the first node
  if(!xmlReader.read())
    throw std::runtime_error("save file is empty");

  // find the SaveGame node
  while(true) {
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element);
    else if(xmlReader.get_name() == "lc-game")
      break;
    else if(xmlReader.get_name() == "SaveGame") {
      // detected pre-2.13.0 format
      throw std::runtime_error(
        std::string("Detected a load/save format that is too old.") +
        " See the readme for how to update the load/save format.");
    }
    else
      unexpectedXmlElement(xmlReader);
    if(!xmlReader.next())
      throw std::runtime_error("failed to find <lc-game> element in save file");
  }

  // parse load/save version
  std::string versionStr = xmlReader.get_attribute("ldsv-version");
  if(versionStr.empty())
    throw std::runtime_error("failed to parse load/save version");
  unsigned int ldsv_version = xmlParse<unsigned int>(versionStr);
  if(ldsv_version > LOADSAVE_VERSION_CURRENT)
    throw std::runtime_error("load/save version too new");
  else if(ldsv_version < LOADSAVE_VERSION_COMPAT)
    throw std::runtime_error("load/save version too old");

  std::unique_ptr<World> world(new World());

  // parse sections
  bool seenGlobals = false, seenMap = false;
  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "lc-game");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  assert(depth == 0);
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    if(xmlReader.get_name() == "globals") {
      if(seenGlobals || (seenMap && ldsv_version <= 2130))
        throw std::runtime_error("Save file is damaged: repeated or misplaced globals section.");
      seenGlobals = true;
      loadGlobals(xmlReader, *world, ldsv_version);
    }
    else if(xmlReader.get_name() == "map") {
      if(seenMap || (!seenGlobals && ldsv_version <= 2130))
        throw std::runtime_error("Save file is damaged: repeated or misplaced map section.");
      seenMap = true;
      loadMap(xmlReader, *world, ldsv_version);
    }
    else {
      unexpectedXmlElement(xmlReader);
    }
    xmlReader.next();
  }
  assert(xmlReader.get_name() == "lc-game");
  assert(xmlReader.get_depth() == depth);

  if(!seenGlobals || !seenMap)
    throw std::runtime_error("Save file is damaged: missing globals or map section.");

  // warn about other elements in the file
  while(xmlReader.next()) {
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element)
      continue;
    unexpectedXmlElement(xmlReader);
  }

  if(!world->flu.pendingLoad.empty()){auto state=std::move(world->flu.pendingLoad);world->flu.load(state,world->map.len());}
  if(!world->civic.pendingLoad.empty()) {
    auto& civic = world->civic;
    auto state = std::move(civic.pendingLoad);
    const int reviewed = civic.taxReviewedDay, laborBase = civic.lastLaborTaxBase;
    const auto current = civic.monthToDate, last = civic.lastMonth;
    const bool monthly = civic.hasMonthlyHistory;
    civic.load(state, world->map.len());
    civic.taxReviewedDay = reviewed;
    civic.lastLaborTaxBase = laborBase;
    civic.monthToDate = current;
    civic.lastMonth = last;
    civic.hasMonthlyHistory = monthly;
  }
  for(auto* cells:{&world->transit.tunnels,&world->transit.viaducts,&world->transit.cables}) for(auto it=cells->begin();it!=cells->end();) { int n=world->map.len(),id=*it;if(id<0||id>=n*n||!world->map.is_visible(MapPoint(id%n,id/n)))it=cells->erase(it);else ++it; }
  for(auto it=world->overheadPowerLines.begin(); it!=world->overheadPowerLines.end();) {
    const int side=world->map.len(), id=*it;
    if(id<0 || id>=side*side || !world->map.is_visible({id%side,id/side}))
      it=world->overheadPowerLines.erase(it);
    else ++it;
  }
  // Extension fields are optional in older cities and validated before rendering.
  auto& e = world->evolution;
  e.incomeTaxLimit = std::clamp(e.incomeTaxLimit / 10 * 10, CityEvolution::BaseTaxLimit, CityEvolution::MaxTaxLimit);
  world->money_rates.income_tax = std::clamp(world->money_rates.income_tax, 0, e.incomeTaxLimit);
  world->civic.taxCeiling = std::min(world->civic.taxCeiling, e.incomeTaxLimit);
  e.mayorMode=std::clamp(e.mayorMode,0,2);
  e.mayorBudget=std::clamp(e.mayorBudget,0,CityEvolution::MAX_PLAN_BUDGET);
  e.mayorScope=std::clamp(e.mayorScope,0,2);e.mayorPace=std::clamp(e.mayorPace,1,3);e.planState=std::clamp(e.planState,0,3);e.planFocus=std::clamp(e.planFocus,0,int(CityEvolution::LAST_FOCUS));e.planBudgetYear=std::clamp(e.planBudgetYear,0,CityEvolution::MAX_PLAN_BUDGET);
  e.mayorSpent=std::max(0,e.mayorSpent);
  e.advisorSeats &= 127u;
  // A saved goal must be one the planner can actually propose.
  using CE = CityEvolution;
  const auto first=e.projects[0].group, second=e.projects[1].group;
  bool valid=first==0 && second==0;
  switch(e.planFocus) {
    case CE::FOCUS_INDUSTRY:
      valid=((first==GROUP_JEWELRY || first==GROUP_SAWMILL || first==GROUP_INDUSTRY_L) && second==GROUP_WAREHOUSE)
        || (first==GROUP_WOOD_FARM && second==GROUP_SAWMILL) || (first==GROUP_COMMUNE && second==GROUP_POTTERY);
      break;
    case CE::FOCUS_HOUSING: valid=first==GROUP_MARKET && second==GROUP_RESIDENCE_ML; break;
    case CE::FOCUS_TRANSIT: valid=first==GROUP_BUS_STOP && !second; break;
    case CE::FOCUS_SAFETY: valid=first==GROUP_POLICE && second==GROUP_COURTHOUSE; break;
    case CE::FOCUS_GREEN: valid=first==GROUP_PARKLAND && second==GROUP_RECYCLE; break;
    case CE::FOCUS_SUPPLY: valid=first==GROUP_WATERWELL && second==GROUP_WINDMILL; break;
    case CE::FOCUS_RECOVERY: valid=(first==GROUP_MARKET || first==GROUP_ORGANIC_FARM) && !second; break;
  }
  for(const auto& project : e.projects) {
    if(!valid || project.baseline<0 || project.baseline>world->map.len()*world->map.len() ||
       project.target<project.baseline || project.target>project.baseline+2 ||
       (!project.group && project.target!=0))
      throw std::runtime_error("Invalid five-year project");
  }
  e.districtX=std::clamp(e.districtX,1,std::max(1,world->map.len()-26));
  e.districtY=std::clamp(e.districtY,1,std::max(1,world->map.len()-26));
  e.skyMode = std::clamp(e.skyMode,0,2);
  e.weatherMode = std::clamp(e.weatherMode,0,5);
  e.skyPhase = std::clamp(e.skyPhase,0,3);
  e.weather = std::clamp(e.weather,0,4);
  e.skyDuration = std::clamp(e.skyDuration,45000,960000);
  e.weatherDuration = std::clamp(e.weatherDuration,24000,CityEvolution::maxWeatherDuration);
  e.snowCover = std::clamp(e.snowCover,0,12000);
  e.weatherSeason = std::clamp(e.weatherSeason,-1,3);
  e.seasonClock = std::clamp(e.seasonClock,0,12*CityEvolution::hourMs-1);
  e.seasonChoice = std::clamp(e.seasonChoice,-1,3);
  e.quickSeasonClock = std::clamp(e.quickSeasonClock,0,479999);
  e.skyElapsed = std::clamp(e.skyElapsed,0,e.skyDuration-1);
  e.weatherElapsed = std::clamp(e.weatherElapsed,0,e.weatherDuration-1);
  e.visualTime = std::clamp(e.visualTime,0,3599999);
  e.approval = std::clamp(e.approval,5,95);
  if(!e.randomState) e.randomState = 173831;
  for(auto* building : world->map.constructions)
    if(auto* stop = dynamic_cast<TransitFacility*>(building))
      stop->active = stop->hasOperatingSupplies();
  world->transit.update(*world,false,true);
  e.season = CityEvolution::seasonAt(world->total_time);
  e.assessLand(*world);
  e.mayorBuiltMonth=std::clamp(e.mayorBuiltMonth,0,6);
  e.mayorRoadsMonth=std::clamp(e.mayorRoadsMonth,0,30);
  return world;
}

static void saveGlobals(xmlTextWriterPtr xmlWriter, const World& world) {
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"flu_state",(xmlStr)world.flu.save().c_str());
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"civic_taxReviewedDay", f(world.civic.taxReviewedDay));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"civic_laborTaxBase", f(world.civic.lastLaborTaxBase));
  std::ostringstream monthlyLedger;
  const auto& civic = world.civic;
  monthlyLedger << civic.hasMonthlyHistory << ' ' << civic.monthToDate.revenue << ' '
    << civic.monthToDate.operating << ' ' << civic.monthToDate.incomeTax << ' '
    << civic.lastMonth.revenue << ' ' << civic.lastMonth.operating << ' ' << civic.lastMonth.incomeTax;
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"monthly_fiscal", (xmlStr)monthlyLedger.str().c_str());
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"civic_state",(xmlStr)world.civic.save().c_str());
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_view",f(world.transit.view));
  for(size_t mode=0; mode<world.transit.fares.size(); ++mode) {
    const auto tag = "transit_fare_" + std::to_string(mode);
    xmlTextWriterWriteElement(xmlWriter,(xmlStr)tag.c_str(),f(world.transit.fares[mode]));
  }
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"evolution_tax_limit",f(world.evolution.incomeTaxLimit));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"evolution_tax_referendum",f<int>(world.evolution.taxReferendum));
  for(int id:world.overheadPowerLines) xmlTextWriterWriteElement(xmlWriter,(xmlStr)"overhead_power_line",f(id));
  for(int id:world.transit.tunnels) xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_tunnel",f(id));
  for(int id:world.transit.viaducts) xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_viaduct",f(id));
  for(int id:world.transit.cables) xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_cable",f(id));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_fares_ly",f(world.stats.income.transit_fares.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"service_revenue_ly",f(world.stats.income.service_revenue.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_fares_ytd",f(world.stats.income.transit_fares.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"service_revenue_ytd",f(world.stats.income.service_revenue.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"bank_interest_ly",f(world.stats.income.bank_interest.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"bank_interest_ytd",f(world.stats.income.bank_interest.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"recovered_funds_ly",f(world.stats.income.recovered_funds.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"recovered_funds_ytd",f(world.stats.income.recovered_funds.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"courts_ly",f(world.stats.expenses.courts.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"courts_ytd",f(world.stats.expenses.courts.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"corruption_ly",f(world.stats.expenses.corruption.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"corruption_ytd",f(world.stats.expenses.corruption.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"bank_losses_ly",f(world.stats.expenses.bank_losses.stat));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"bank_losses_ytd",f(world.stats.expenses.bank_losses.acc));
  xmlTextWriterWriteElement(xmlWriter,(xmlStr)"transit_assessed",f(world.transit.assessedMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_skyMode", f(world.evolution.skyMode));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_snowCover", f(static_cast<int>(world.evolution.snowCover)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_quickSeasons", f(static_cast<int>(world.evolution.quickSeasons)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_weatherSeason", f(world.evolution.weatherSeason));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_seasonClock", f(static_cast<int>(world.evolution.seasonClock)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_seasonChoice", f(static_cast<int>(world.evolution.seasonChoice)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_quickSeasonClock", f(static_cast<int>(world.evolution.quickSeasonClock)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_weatherMode", f(world.evolution.weatherMode));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_skyPhase", f(world.evolution.skyPhase));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_skyElapsed", f(world.evolution.skyElapsed));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_skyDuration", f(world.evolution.skyDuration));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_weather", f(world.evolution.weather));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_eventSeed", f(world.evolution.regionalEventSeed));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_scenarioGoal", f(world.evolution.scenarioGoal));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_scenarioStart", f(world.evolution.scenarioStart));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_achievements", f(world.evolution.achievementFlags));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_weatherElapsed", f(world.evolution.weatherElapsed));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_weatherDuration", f(world.evolution.weatherDuration));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_airportFare", f(world.evolution.airportFare));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_visualTime", f(world.evolution.visualTime));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_randomState", f(world.evolution.randomState));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_approval", f(world.evolution.approval));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_electionCount", f(world.evolution.electionCount));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_lastVote", f(world.evolution.lastVote));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_nextElection", f(world.evolution.nextElection));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_pedestrians", f(world.evolution.pedestrians));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_district_outlines", f(world.evolution.districtOutlines));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_poweredHomes", f(world.evolution.poweredHomes));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_homes", f(world.evolution.homes));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_amenities", f(world.evolution.amenities));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_operatingBusinesses", f(world.evolution.operatingBusinesses));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_newJobs", f(world.evolution.newJobs));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_fullAutonomy", f(world.evolution.fullAutonomy));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorMode", f(world.evolution.mayorMode));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorBudget", f(world.evolution.mayorBudget));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorSpent", f(world.evolution.mayorSpent));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorYear", f(world.evolution.mayorYear));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_lastPopulation", f(world.evolution.lastPopulation));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_lastEdition", f(world.evolution.lastEdition));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorRoadsMonth", f(world.evolution.mayorRoadsMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorBuiltMonth", f(world.evolution.mayorBuiltMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_autonomyMonth", f(world.evolution.autonomyMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_districtX", f(world.evolution.districtX));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_districtY", f(world.evolution.districtY));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorProjects", f(world.evolution.mayorProjects));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorServices", f(world.evolution.mayorServices));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorParks", f(world.evolution.mayorParks));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorRoads", f(world.evolution.mayorRoads));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_lightFactories", f(world.evolution.lightFactories));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_heavyFactories", f(world.evolution.heavyFactories));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_techCarry", f(world.evolution.techCarry));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_engCarry", f(world.evolution.engCarry));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_technicians", f(world.evolution.technicians));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_engineers", f(world.evolution.engineers));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_techNeed", f(world.evolution.techNeed));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_engNeed", f(world.evolution.engNeed));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_campuses", f(world.evolution.campuses));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_techCoverage", f(world.evolution.techCoverage));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_engCoverage", f(world.evolution.engCoverage));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_residents", f(world.evolution.residents));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_schoolsWorking", f(world.evolution.schoolsWorking));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_universitiesWorking", f(world.evolution.universitiesWorking));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_techTrainedMonth", f(world.evolution.techTrainedMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_engTrainedMonth", f(world.evolution.engTrainedMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_skilledLeftMonth", f(world.evolution.skilledLeftMonth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planState", f(world.evolution.planState));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"advisor_seats", f(int(world.evolution.advisorSeats)));
  for(int i=0;i<2;++i) {
    const auto& goal = world.evolution.projects[i];
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)(i?"project_b_id":"project_a_id"), f(goal.group));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)(i?"project_b_base":"project_a_base"), f(goal.baseline));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)(i?"project_b_target":"project_a_target"), f(goal.target));
  }
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planFocus", f(world.evolution.planFocus));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planNumber", f(world.evolution.planNumber));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planStartDay", f(world.evolution.planStartDay));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planNextProposalDay", f(world.evolution.planNextProposalDay));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planBudgetYear", f(world.evolution.planBudgetYear));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planEstimate", f(world.evolution.planEstimate));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planSpent", f(world.evolution.planSpent));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planBudgetBefore", f(world.evolution.planBudgetBefore));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planModeBefore", f(world.evolution.planModeBefore));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planAuto", f(world.evolution.planAuto));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtSchools", f(world.evolution.tgtSchools));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtHealth", f(world.evolution.tgtHealth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtParks", f(world.evolution.tgtParks));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtUniversities", f(world.evolution.tgtUniversities));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtCampuses", f(world.evolution.tgtCampuses));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtTechnicians", f(world.evolution.tgtTechnicians));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtEngineers", f(world.evolution.tgtEngineers));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_tgtApproval", f(world.evolution.tgtApproval));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseSchools", f(world.evolution.baseSchools));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseHealth", f(world.evolution.baseHealth));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseParks", f(world.evolution.baseParks));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseUniversities", f(world.evolution.baseUniversities));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseCampuses", f(world.evolution.baseCampuses));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseTechnicians", f(world.evolution.baseTechnicians));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseEngineers", f(world.evolution.baseEngineers));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_baseApproval", f(world.evolution.baseApproval));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_plansDone", f(world.evolution.plansDone));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_plansSucceeded", f(world.evolution.plansSucceeded));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planWhy", (xmlStr)world.evolution.planWhy.c_str());
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_planResult", (xmlStr)world.evolution.planResult.c_str());
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorScope", f(world.evolution.mayorScope));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorDistrict", f(world.evolution.mayorDistrict));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorX0", f(world.evolution.mayorX0));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorY0", f(world.evolution.mayorY0));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorX1", f(world.evolution.mayorX1));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorY1", f(world.evolution.mayorY1));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_mayorPace", f(world.evolution.mayorPace));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_cityName", (xmlStr)world.evolution.cityName.c_str());
  for(const auto& d : world.evolution.districts) {
    std::string row = std::to_string(d.type) + "|" + std::to_string(d.x0) + "|" + std::to_string(d.y0) + "|" + std::to_string(d.x1) + "|" + std::to_string(d.y1) + "|" + d.name;
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_district", (xmlStr)row.c_str());
  }
  for(const auto& item : world.evolution.news) xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evolution_news", (xmlStr)item.c_str());


  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"given_scene",                 f(world.given_scene));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"total_time",                  f(world.total_time));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"people_pool",                 f(world.people_pool));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"total_money",                 f(world.total_money));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"tech_level",                  f(world.tech_level));

  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"rockets_launched",            f(world.rockets_launched));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"rockets_launched_success",    f(world.rockets_launched_success));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"gold_survey_done", f(int(world.goldSurveyDone)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"oil_survey_done", f(int(world.oilSurveyDone)));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coal_survey_done",            f(world.coal_survey_done));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"game_end",                    f(world.gameEnd));

  xmlTextWriterStartElement(xmlWriter, (xmlStr)"money_rates");
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"income_tax_rate",           f(world.money_rates.income_tax));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coal_tax_rate",             f(world.money_rates.coal_tax));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"dole_rate",                 f(world.money_rates.dole));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"transport_cost_rate",       f(world.money_rates.transport_cost));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"goods_tax_rate",            f(world.money_rates.goods_tax));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"export_tax_rate",           f(world.money_rates.export_tax));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"import_cost_rate",          f(world.money_rates.import_cost));
  xmlTextWriterEndElement(xmlWriter);

  xmlTextWriterStartElement(xmlWriter, (xmlStr)"taxable");
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"labor",                     f(world.taxable.labor));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coal",                      f(world.taxable.coal));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"goods",                     f(world.taxable.goods));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"trade_ex",                  f(world.taxable.trade_ex));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"exportsThisYear", f(std::to_string(world.taxable.exportsThisYear)));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"laborRemainder", f(world.taxable.laborRemainder));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coalRemainder", f(world.taxable.coalRemainder));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"goodsRemainder", f(world.taxable.goodsRemainder));
  xmlTextWriterEndElement(xmlWriter);

  xmlTextWriterStartElement(xmlWriter, (xmlStr)"tradeRules");
    for(Commodity c = STUFF_INIT; c < STUFF_COUNT; c++) {
      const char * const &cname = commodityStandardName(c);
      xmlTextWriterWriteElement(xmlWriter,
        (xmlStr)(std::string("import_")+cname+"_enable").c_str(),
        xmlFormat<int>(world.tradeRule[c].take));
      xmlTextWriterWriteElement(xmlWriter,
        (xmlStr)(std::string("export_")+cname+"_enable").c_str(),
        xmlFormat<int>(world.tradeRule[c].give));
    }
  xmlTextWriterEndElement(xmlWriter);

  xmlTextWriterStartElement(xmlWriter, (xmlStr)"stats");
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"highest_tech_level",        f(world.stats.highest_tech_level));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"total_pollution",           f(world.stats.total_pollution));

    xmlTextWriterStartElement(xmlWriter, (xmlStr)"population");
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"population_lm",           f(world.stats.population.population_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"population_mtd",          f(world.stats.population.population_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"housed_lm",               f(world.stats.population.housed_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"housed_mtd",              f(world.stats.population.housed_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"starving_lm",             f(world.stats.population.starving_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"starving_mtd",            f(world.stats.population.starving_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unemployed_lm",           f(world.stats.population.unemployed_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unemployed_mtd",          f(world.stats.population.unemployed_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"housing_lm",              f(world.stats.population.housing_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"housing_mtd",             f(world.stats.population.housing_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"births_lm",               f(world.stats.population.births_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"births_mtd",              f(world.stats.population.births_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"deaths_lm",               f(world.stats.population.deaths_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"deaths_mtd",              f(world.stats.population.deaths_m.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unnat_deaths_lm",         f(world.stats.population.unnat_deaths_m.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unnat_deaths_mtd",        f(world.stats.population.unnat_deaths_m.acc));

      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"evacuated_total",         f(world.stats.population.evacuated_t));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"births_total",            f(world.stats.population.births_t));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"pollution_deaths_total",  f(world.stats.population.pollution_deaths_t));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"starve_deaths_total",     f(world.stats.population.starve_deaths_t));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unemployed_days_total",   f(world.stats.population.unemployed_days_t));

      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unemployed_history",      f(world.stats.population.unemployed_history));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"pollution_deaths_history",f(world.stats.population.pollution_deaths_history));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"starve_deaths_history",   f(world.stats.population.starve_deaths_history));

      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"max_pop_ever",            f(world.stats.population.max_pop_ever));
    xmlTextWriterEndElement(xmlWriter);

    xmlTextWriterStartElement(xmlWriter, (xmlStr)"income");
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"income_tax_ly",           f(world.stats.income.income_tax.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"income_tax_ytd",          f(world.stats.income.income_tax.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coal_tax_ly",             f(world.stats.income.coal_tax.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coal_tax_ytd",            f(world.stats.income.coal_tax.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"goods_tax_ly",            f(world.stats.income.goods_tax.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"goods_tax_ytd",           f(world.stats.income.goods_tax.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"export_tax_ly",           f(world.stats.income.export_tax.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"export_tax_ytd",          f(world.stats.income.export_tax.acc));
    xmlTextWriterEndElement(xmlWriter);

    xmlTextWriterStartElement(xmlWriter, (xmlStr)"expenses");
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"construction_ly",         f(world.stats.expenses.construction.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"construction_ytd",        f(world.stats.expenses.construction.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coalSurvey_ly",           f(world.stats.expenses.coalSurvey.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coalSurvey_ytd",          f(world.stats.expenses.coalSurvey.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"import_ly",               f(world.stats.expenses.import.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"import_ytd",              f(world.stats.expenses.import.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unemployment_ly",         f(world.stats.expenses.unemployment.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"unemployment_ytd",        f(world.stats.expenses.unemployment.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"transport_ly",            f(world.stats.expenses.transport.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"transport_ytd",           f(world.stats.expenses.transport.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"windmill_ly",             f(world.stats.expenses.windmill.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"windmill_ytd",            f(world.stats.expenses.windmill.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"university_ly",           f(world.stats.expenses.university.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"university_ytd",          f(world.stats.expenses.university.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"recycle_ly",              f(world.stats.expenses.recycle.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"recycle_ytd",             f(world.stats.expenses.recycle.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"deaths_ly",               f(world.stats.expenses.deaths.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"deaths_ytd",              f(world.stats.expenses.deaths.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"health_ly",               f(world.stats.expenses.health.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"health_ytd",              f(world.stats.expenses.health.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"rockets_ly",              f(world.stats.expenses.rockets.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"rockets_ytd",             f(world.stats.expenses.rockets.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"church_ly", f(world.stats.expenses.church.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"police_ly", f(world.stats.expenses.police.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"church_ytd", f(world.stats.expenses.church.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"police_ytd", f(world.stats.expenses.police.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"school_ly",               f(world.stats.expenses.school.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"school_ytd",              f(world.stats.expenses.school.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"firestation_ly",          f(world.stats.expenses.firestation.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"firestation_ytd",         f(world.stats.expenses.firestation.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"cricket_ly",              f(world.stats.expenses.cricket.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"cricket_ytd",             f(world.stats.expenses.cricket.acc));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"interest_ly",             f(world.stats.expenses.interest.stat));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"interest_ytd",            f(world.stats.expenses.interest.acc));
    xmlTextWriterEndElement(xmlWriter);

    xmlTextWriterStartElement(xmlWriter, (xmlStr)"sustainability");
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"mining_flag",             f(world.stats.sustainability.mining_flag));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"mining_years",            f(world.stats.sustainability.mining_years));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"trade_flag",              f(world.stats.sustainability.trade_flag));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"trade_years",             f(world.stats.sustainability.trade_years));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"old_money",               f(world.stats.sustainability.old_money));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"money_years",             f(world.stats.sustainability.money_years));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"old_population",          f(world.stats.sustainability.old_population));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"population_years",        f(world.stats.sustainability.population_years));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"old_tech",                f(world.stats.sustainability.old_tech));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"tech_years",              f(world.stats.sustainability.tech_years));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"fire_years",              f(world.stats.sustainability.fire_years));
      xmlTextWriterWriteElement(xmlWriter, (xmlStr)"sustainable",             f(world.stats.sustainability.sustainable));
    xmlTextWriterEndElement(xmlWriter);

    xmlTextWriterStartElement(xmlWriter, (xmlStr)"history");
      std::vector<std::pair<std::deque<int>, xmlStr>> histories_int({
        {world.stats.history.pop, (xmlStr)"pop"},
        {world.stats.history.starve, (xmlStr)"starve"},
        {world.stats.history.nojobs, (xmlStr)"nojobs"},
        {world.stats.history.ppool, (xmlStr)"ppool"},
        {world.stats.history.tech, (xmlStr)"tech"},
        {world.stats.history.money, (xmlStr)"money"},
        {world.stats.history.pollution, (xmlStr)"pollution"},
        {world.stats.history.births, (xmlStr)"births"},
        {world.stats.history.deaths, (xmlStr)"deaths"},
        {world.stats.history.unnat_deaths, (xmlStr)"unnat_deaths"}
      });
      for(auto& history : histories_int) {
        xmlTextWriterStartElement(xmlWriter, history.second);
          writeArray(xmlWriter, history.first,
            [](xmlTextWriterPtr xmlWriter, const int& el) {
              xmlTextWriterWriteString(xmlWriter, f(el));
            }
          );
        xmlTextWriterEndElement(xmlWriter);
      }

      std::vector<std::pair<
        std::deque<Stats::Inventory<int>>,
        xmlStr
      >> histories_inv({
        {world.stats.history.tenants, (xmlStr)"tenants"}
      });
      for(Commodity s = STUFF_INIT; s < STUFF_COUNT; s++) {
        histories_inv.push_back({
          world.stats.history.inventory[s],
          (xmlStr)commodityStandardName(s)
        });
      }
      for(auto& history : histories_inv) {
        xmlTextWriterStartElement(xmlWriter, history.second);
          writeArray(xmlWriter, history.first,
            [](xmlTextWriterPtr xmlWriter, const Stats::Inventory<>& el) {
              xmlTextWriterWriteElement(xmlWriter, (xmlStr)"amount",
                f(el.amount));
              xmlTextWriterWriteElement(xmlWriter, (xmlStr)"capacity",
                f(el.capacity));
            }
          );
        xmlTextWriterEndElement(xmlWriter);
      }
    xmlTextWriterEndElement(xmlWriter);
  xmlTextWriterEndElement(xmlWriter);
}

static void loadGlobals(xmlpp::TextReader& xmlReader, World& world,
  unsigned int ldsv_version
) {
  if(ldsv_version <= 2130) {
    loadGlobals_v2130(xmlReader, world, ldsv_version);
    return;
  }

  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "globals");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    const std::string xml_tag = xmlReader.get_name();
    if(xml_tag == "given_scene")                      world.given_scene = p<std::string>(xmlReader.read_inner_xml());
    else if(xml_tag == "total_time")                  world.total_time = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "people_pool")                 world.people_pool = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "total_money")                 world.stats.total_money = world.total_money = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "tech_level")                  world.stats.tech_level = world.tech_level = p<int>(xmlReader.read_inner_xml());

    else if(xml_tag == "evolution_lightFactories") world.evolution.lightFactories = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_heavyFactories") world.evolution.heavyFactories = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_techCarry") world.evolution.techCarry = std::clamp(p<int>(xmlReader.read_inner_xml()), 0, 999);
    else if(xml_tag == "evolution_engCarry") world.evolution.engCarry = std::clamp(p<int>(xmlReader.read_inner_xml()), 0, 999);
    else if(xml_tag == "evolution_technicians") world.evolution.technicians = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_engineers") world.evolution.engineers = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_techNeed") world.evolution.techNeed = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_engNeed") world.evolution.engNeed = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_campuses") world.evolution.campuses = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_techCoverage") world.evolution.techCoverage = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_engCoverage") world.evolution.engCoverage = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_residents") world.evolution.residents = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_schoolsWorking") world.evolution.schoolsWorking = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_universitiesWorking") world.evolution.universitiesWorking = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_techTrainedMonth") world.evolution.techTrainedMonth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_engTrainedMonth") world.evolution.engTrainedMonth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_skilledLeftMonth") world.evolution.skilledLeftMonth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planState") world.evolution.planState = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "advisor_seats") world.evolution.advisorSeats = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "project_a_id" || xml_tag == "project_b_id")
      world.evolution.projects[xml_tag == "project_b_id"].group = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "project_a_base" || xml_tag == "project_b_base")
      world.evolution.projects[xml_tag == "project_b_base"].baseline = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "project_a_target" || xml_tag == "project_b_target")
      world.evolution.projects[xml_tag == "project_b_target"].target = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planFocus") world.evolution.planFocus = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planNumber") world.evolution.planNumber = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planStartDay") world.evolution.planStartDay = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planNextProposalDay") world.evolution.planNextProposalDay = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planBudgetYear") world.evolution.planBudgetYear = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planEstimate") world.evolution.planEstimate = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planSpent") world.evolution.planSpent = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planBudgetBefore") world.evolution.planBudgetBefore = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planModeBefore") world.evolution.planModeBefore = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planAuto") world.evolution.planAuto = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtSchools") world.evolution.tgtSchools = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtHealth") world.evolution.tgtHealth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtParks") world.evolution.tgtParks = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtUniversities") world.evolution.tgtUniversities = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtCampuses") world.evolution.tgtCampuses = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtTechnicians") world.evolution.tgtTechnicians = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtEngineers") world.evolution.tgtEngineers = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_tgtApproval") world.evolution.tgtApproval = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseSchools") world.evolution.baseSchools = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseHealth") world.evolution.baseHealth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseParks") world.evolution.baseParks = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseUniversities") world.evolution.baseUniversities = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseCampuses") world.evolution.baseCampuses = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseTechnicians") world.evolution.baseTechnicians = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseEngineers") world.evolution.baseEngineers = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_baseApproval") world.evolution.baseApproval = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_plansDone") world.evolution.plansDone = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_plansSucceeded") world.evolution.plansSucceeded = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_planWhy") world.evolution.planWhy = xmlReader.read_string2().value_or("");
    else if(xml_tag == "evolution_planResult") world.evolution.planResult = xmlReader.read_string2().value_or("");
    else if(xml_tag == "evolution_mayorScope") world.evolution.mayorScope = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorDistrict") world.evolution.mayorDistrict = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorX0") world.evolution.mayorX0 = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorY0") world.evolution.mayorY0 = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorX1") world.evolution.mayorX1 = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorY1") world.evolution.mayorY1 = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorPace") world.evolution.mayorPace = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_cityName") world.evolution.cityName = xmlReader.read_string2().value_or("");
    else if(xml_tag == "evolution_district") {
      if(world.evolution.districts.size() < size_t(CityEvolution::MAX_DISTRICTS)) {
        const std::string row = xmlReader.read_string2().value_or("");
        CityEvolution::District d; size_t pos = 0; int field = 0; int vals[5] = {0, 0, 0, 0, 0};
        while(field < 5) { size_t bar = row.find('|', pos); if(bar == std::string::npos) break; try { vals[field] = std::stoi(row.substr(pos, bar - pos)); } catch(...) {} pos = bar + 1; ++field; }
        if(field == 5) { d.type = vals[0]; d.x0 = vals[1]; d.y0 = vals[2]; d.x1 = vals[3]; d.y1 = vals[4]; d.name = row.substr(pos);
          if(d.type >= CityEvolution::DIST_INDUSTRIAL && d.type <= CityEvolution::DIST_RESIDENTIAL && d.x1 >= d.x0 && d.y1 >= d.y0 && d.x0 >= 0 && d.y0 >= 0) world.evolution.districts.push_back(d); }
      }
    }
    else if(xml_tag == "flu_state") world.flu.pendingLoad=xmlReader.read_string2().value_or("");
    else if(xml_tag == "monthly_fiscal") {
      std::istringstream ledger(xmlReader.read_inner_xml());
      auto& c = world.civic;
      ledger >> c.hasMonthlyHistory >> c.monthToDate.revenue >> c.monthToDate.operating
        >> c.monthToDate.incomeTax >> c.lastMonth.revenue >> c.lastMonth.operating >> c.lastMonth.incomeTax;
      if(!ledger) throw std::runtime_error("Invalid monthly fiscal ledger");
    }
    else if(xml_tag == "civic_laborTaxBase") world.civic.lastLaborTaxBase = std::max(-1, p<int>(xmlReader.read_inner_xml()));
    else if(xml_tag == "civic_taxReviewedDay") world.civic.taxReviewedDay = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "civic_state") world.civic.pendingLoad=xmlReader.read_string2().value_or("");
    else if(xml_tag == "transit_tunnel" || xml_tag=="transit_viaduct" || xml_tag=="transit_cable") {int id=p<int>(xmlReader.read_inner_xml());if(id>=0&&id<160000) (xml_tag=="transit_tunnel"?world.transit.tunnels:xml_tag=="transit_cable"?world.transit.cables:world.transit.viaducts).insert(id);}
    else if(xml_tag=="transit_fares_ly") world.stats.income.transit_fares.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="service_revenue_ly") world.stats.income.service_revenue.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="transit_fares_ytd") world.stats.income.transit_fares.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="service_revenue_ytd") world.stats.income.service_revenue.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="bank_interest_ly") world.stats.income.bank_interest.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="bank_interest_ytd") world.stats.income.bank_interest.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="recovered_funds_ly") world.stats.income.recovered_funds.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="recovered_funds_ytd") world.stats.income.recovered_funds.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="courts_ly") world.stats.expenses.courts.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="courts_ytd") world.stats.expenses.courts.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="corruption_ly") world.stats.expenses.corruption.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="corruption_ytd") world.stats.expenses.corruption.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="bank_losses_ly") world.stats.expenses.bank_losses.stat=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="bank_losses_ytd") world.stats.expenses.bank_losses.acc=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag.size() == 14 && xml_tag.substr(0,13) == "transit_fare_" &&
      xml_tag[13] >= '0' && xml_tag[13] <= '4')
      world.transit.fares[xml_tag[13]-'0'] = std::clamp(p<int>(xmlReader.read_inner_xml()),0,TransitSystem::MaxFare);
    else if(xml_tag=="evolution_tax_limit") world.evolution.incomeTaxLimit=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag=="evolution_tax_referendum") world.evolution.taxReferendum=p<int>(xmlReader.read_inner_xml())!=0;
    else if(xml_tag=="overhead_power_line") world.overheadPowerLines.insert(p<int>(xmlReader.read_inner_xml()));
    else if(xml_tag=="transit_view") world.transit.view=std::clamp(p<int>(xmlReader.read_inner_xml()),0,4);
    else if(xml_tag=="transit_assessed") world.transit.assessedMonth=p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_skyMode") world.evolution.skyMode = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_snowCover") world.evolution.snowCover = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_quickSeasons") world.evolution.quickSeasons = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_seasonClock") world.evolution.seasonClock = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_seasonChoice") world.evolution.seasonChoice = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_quickSeasonClock") world.evolution.quickSeasonClock = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_weatherSeason") world.evolution.weatherSeason = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_weatherMode") world.evolution.weatherMode = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_skyPhase") world.evolution.skyPhase = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_skyElapsed") world.evolution.skyElapsed = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_skyDuration") world.evolution.skyDuration = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_weather") world.evolution.weather = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_eventSeed") world.evolution.regionalEventSeed = p<uint32_t>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_scenarioGoal") world.evolution.scenarioGoal = std::clamp(p<int>(xmlReader.read_inner_xml()),0,2);
    else if(xml_tag == "evolution_scenarioStart") world.evolution.scenarioStart = std::max(0,p<int>(xmlReader.read_inner_xml()));
    else if(xml_tag == "evolution_achievements") world.evolution.achievementFlags = p<int>(xmlReader.read_inner_xml()) & 7;
    else if(xml_tag == "evolution_weatherElapsed") world.evolution.weatherElapsed = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_weatherDuration") world.evolution.weatherDuration = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_airportFare") world.evolution.airportFare = std::clamp(p<int>(xmlReader.read_inner_xml()), 0, CityEvolution::maxAirportFare);
    else if(xml_tag == "evolution_visualTime") world.evolution.visualTime = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_randomState") world.evolution.randomState = p<unsigned int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_approval") world.evolution.approval = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_electionCount") world.evolution.electionCount = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_lastVote") world.evolution.lastVote = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_nextElection") world.evolution.nextElection = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_pedestrians") world.evolution.pedestrians = p<bool>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_district_outlines") world.evolution.districtOutlines = p<bool>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_poweredHomes") world.evolution.poweredHomes = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_homes") world.evolution.homes = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_amenities") world.evolution.amenities = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_operatingBusinesses") world.evolution.operatingBusinesses = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_newJobs") world.evolution.newJobs = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_fullAutonomy") world.evolution.fullAutonomy = p<bool>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorMode") world.evolution.mayorMode = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorBudget") world.evolution.mayorBudget = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorSpent") world.evolution.mayorSpent = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorYear") world.evolution.mayorYear = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_lastPopulation") world.evolution.lastPopulation = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_lastEdition") world.evolution.lastEdition = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorRoadsMonth") world.evolution.mayorRoadsMonth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorBuiltMonth") world.evolution.mayorBuiltMonth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_autonomyMonth") world.evolution.autonomyMonth = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_districtX") world.evolution.districtX = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_districtY") world.evolution.districtY = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorProjects") world.evolution.mayorProjects = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorServices") world.evolution.mayorServices = p<bool>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorParks") world.evolution.mayorParks = p<bool>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_mayorRoads") world.evolution.mayorRoads = p<bool>(xmlReader.read_inner_xml());
    else if(xml_tag == "evolution_news") { if(world.evolution.news.size() < CityEvolution::newsLimit) world.evolution.news.push_back(xmlReader.read_string2().value_or("")); }

    else if(xml_tag == "rockets_launched")            world.rockets_launched = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "rockets_launched_success")    world.rockets_launched_success = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "gold_survey_done") world.goldSurveyDone = p<int>(xmlReader.read_inner_xml()) != 0;
    else if(xml_tag == "oil_survey_done") world.oilSurveyDone = p<int>(xmlReader.read_inner_xml()) != 0;
    else if(xml_tag == "coal_survey_done")            world.coal_survey_done = p<int>(xmlReader.read_inner_xml());
    else if(xml_tag == "game_end")                    world.gameEnd = p<bool>(xmlReader.read_inner_xml());

    else if(xml_tag == "money_rates") {
      if(!xmlReader.is_empty_element() && xmlReader.read())
      while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
        if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
          xmlReader.next();
          continue;
        }
        const std::string xml_tag = xmlReader.get_name();
        if(xml_tag == "income_tax_rate")          world.money_rates.income_tax = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "coal_tax_rate")       world.money_rates.coal_tax = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "dole_rate")           world.money_rates.dole = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "transport_cost_rate") world.money_rates.transport_cost = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "goods_tax_rate")      world.money_rates.goods_tax = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "export_tax_rate")     world.money_rates.export_tax = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "import_cost_rate")    world.money_rates.import_cost = p<int>(xmlReader.read_inner_xml());
        else
          unexpectedXmlElement(xmlReader);
        xmlReader.next();
      }
    }

    else if(xml_tag == "taxable") {
      if(!xmlReader.is_empty_element() && xmlReader.read())
      while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
        if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
          xmlReader.next();
          continue;
        }
        const std::string xml_tag = xmlReader.get_name();
        if(xml_tag == "labor")         world.taxable.labor = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "coal")     world.taxable.coal = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "goods")    world.taxable.goods = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "trade_ex") world.taxable.trade_ex = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "exportsThisYear") world.taxable.exportsThisYear = std::max(0LL, parseChecked64(xmlReader.read_inner_xml(), "exportsThisYear"));
        else if(xml_tag == "laborRemainder") world.taxable.laborRemainder = std::clamp(p<int>(xmlReader.read_inner_xml()),0,99);
        else if(xml_tag == "coalRemainder") world.taxable.coalRemainder = std::clamp(p<int>(xmlReader.read_inner_xml()),0,9);
        else if(xml_tag == "goodsRemainder") world.taxable.goodsRemainder = std::clamp(p<int>(xmlReader.read_inner_xml()),0,99);
        else
          unexpectedXmlElement(xmlReader);
        xmlReader.next();
      }
    }

    else if(xml_tag == "tradeRules") {
      if(!xmlReader.is_empty_element() && xmlReader.read())
      while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
        if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
          xmlReader.next();
          continue;
        }
        std::smatch match;
        Commodity stuff;
        std::string xml_tag = xmlReader.get_name();
        if(std::regex_match(xml_tag, match,
            std::regex("(import|export)_(\\w+)_enable"))
          && (stuff = commodityFromStandardName(match[2].str().c_str())) !=
            STUFF_COUNT
        ) {
          CommodityRule& rule = world.tradeRule[stuff];
          bool& ixenable = match[1] == "import" ? rule.take : rule.give;
          ixenable = p<int>(xmlReader.read_inner_xml());
        }
        else
          unexpectedXmlElement(xmlReader);
        xmlReader.next();
      }
    }

    else if(xml_tag == "stats") {
      if(!xmlReader.is_empty_element() && xmlReader.read())
      while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
        if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
          xmlReader.next();
          continue;
        }
        const std::string xml_tag = xmlReader.get_name();
        if(xml_tag == "highest_tech_level")   world.stats.highest_tech_level = p<int>(xmlReader.read_inner_xml());
        else if(xml_tag == "total_pollution") world.stats.total_pollution = p<int>(xmlReader.read_inner_xml());

        else if(xml_tag == "population") {
          if(!xmlReader.is_empty_element() && xmlReader.read())
          while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
            if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
              xmlReader.next();
              continue;
            }
            const std::string xml_tag = xmlReader.get_name();
            if(xml_tag == "population_lm")         world.stats.population.population_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "population_mtd")   world.stats.population.population_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "housed_lm")        world.stats.population.housed_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "housed_mtd")       world.stats.population.housed_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "starving_lm")      world.stats.population.starving_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "starving_mtd")     world.stats.population.starving_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unemployed_lm")    world.stats.population.unemployed_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unemployed_mtd")   world.stats.population.unemployed_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "housing_lm")       world.stats.population.housing_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "housing_mtd")      world.stats.population.housing_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "births_lm")        world.stats.population.births_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "births_mtd")       world.stats.population.births_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "deaths_lm")        world.stats.population.deaths_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "deaths_mtd")       world.stats.population.deaths_m.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unnat_deaths_lm")  world.stats.population.unnat_deaths_m.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unnat_deaths_mtd") world.stats.population.unnat_deaths_m.acc = p<int>(xmlReader.read_inner_xml());

            else if(xml_tag == "evacuated_total")  world.stats.population.evacuated_t = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "births_total")     world.stats.population.births_t = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "pollution_deaths_total") world.stats.population.pollution_deaths_t = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "starve_deaths_total") world.stats.population.starve_deaths_t = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unemployed_days_total") world.stats.population.unemployed_days_t = p<int>(xmlReader.read_inner_xml());

            else if(xml_tag == "unemployed_history") world.stats.population.unemployed_history = p<float>(xmlReader.read_inner_xml());
            else if(xml_tag == "pollution_deaths_history") world.stats.population.pollution_deaths_history = p<float>(xmlReader.read_inner_xml());
            else if(xml_tag == "starve_deaths_history") world.stats.population.starve_deaths_history = p<float>(xmlReader.read_inner_xml());

            else if(xml_tag == "max_pop_ever")     world.stats.population.max_pop_ever = p<int>(xmlReader.read_inner_xml());

            else
              unexpectedXmlElement(xmlReader);
            xmlReader.next();
          }
        }

        else if(xml_tag == "income") {
          if(!xmlReader.is_empty_element() && xmlReader.read())
          while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
            if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
              xmlReader.next();
              continue;
            }
            const std::string xml_tag = xmlReader.get_name();
            if(xml_tag == "income_tax_ly")       world.stats.income.income_tax.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "income_tax_ytd") world.stats.income.income_tax.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "coal_tax_ly")    world.stats.income.coal_tax.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "coal_tax_ytd")   world.stats.income.coal_tax.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "goods_tax_ly")   world.stats.income.goods_tax.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "goods_tax_ytd")  world.stats.income.goods_tax.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "export_tax_ly")  world.stats.income.export_tax.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "export_tax_ytd") world.stats.income.export_tax.acc = p<int>(xmlReader.read_inner_xml());
            else
              unexpectedXmlElement(xmlReader);
            xmlReader.next();
          }
        }

        else if(xml_tag == "expenses") {
          if(!xmlReader.is_empty_element() && xmlReader.read())
          while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
            if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
              xmlReader.next();
              continue;
            }
            const std::string xml_tag = xmlReader.get_name();
            if(xml_tag == "construction_ly")       world.stats.expenses.construction.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "construction_ytd") world.stats.expenses.construction.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "coalSurvey_ly")    world.stats.expenses.coalSurvey.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "coalSurvey_ytd")   world.stats.expenses.coalSurvey.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "import_ly")        world.stats.expenses.import.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "import_ytd")       world.stats.expenses.import.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unemployment_ly")  world.stats.expenses.unemployment.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "unemployment_ytd") world.stats.expenses.unemployment.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "transport_ly")     world.stats.expenses.transport.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "transport_ytd")    world.stats.expenses.transport.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "windmill_ly")      world.stats.expenses.windmill.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "windmill_ytd")     world.stats.expenses.windmill.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "university_ly")    world.stats.expenses.university.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "university_ytd")   world.stats.expenses.university.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "recycle_ly")       world.stats.expenses.recycle.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "recycle_ytd")      world.stats.expenses.recycle.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "deaths_ly")        world.stats.expenses.deaths.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "deaths_ytd")       world.stats.expenses.deaths.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "health_ly")        world.stats.expenses.health.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "health_ytd")       world.stats.expenses.health.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "rockets_ly")       world.stats.expenses.rockets.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "rockets_ytd")      world.stats.expenses.rockets.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "church_ly") world.stats.expenses.church.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "police_ly") world.stats.expenses.police.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "church_ytd") world.stats.expenses.church.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "police_ytd") world.stats.expenses.police.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "school_ly")        world.stats.expenses.school.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "school_ytd")       world.stats.expenses.school.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "firestation_ly")   world.stats.expenses.firestation.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "firestation_ytd")  world.stats.expenses.firestation.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "cricket_ly")       world.stats.expenses.cricket.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "cricket_ytd")      world.stats.expenses.cricket.acc = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "interest_ly")      world.stats.expenses.interest.stat = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "interest_ytd")     world.stats.expenses.interest.acc = p<int>(xmlReader.read_inner_xml());
            else
              unexpectedXmlElement(xmlReader);
            xmlReader.next();
          }
        }

        else if(xml_tag == "sustainability") {
          if(!xmlReader.is_empty_element() && xmlReader.read())
          while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
            if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
              xmlReader.next();
              continue;
            }
            const std::string xml_tag = xmlReader.get_name();
            if(xml_tag == "mining_flag")           world.stats.sustainability.mining_flag = p<bool>(xmlReader.read_inner_xml());
            else if(xml_tag == "mining_years")     world.stats.sustainability.mining_years = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "trade_flag")       world.stats.sustainability.trade_flag = p<bool>(xmlReader.read_inner_xml());
            else if(xml_tag == "trade_years")      world.stats.sustainability.trade_years = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "old_money")        world.stats.sustainability.old_money = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "money_years")      world.stats.sustainability.money_years = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "old_population")   world.stats.sustainability.old_population = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "population_years") world.stats.sustainability.population_years = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "old_tech")         world.stats.sustainability.old_tech = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "tech_years")       world.stats.sustainability.tech_years = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "fire_years")       world.stats.sustainability.fire_years = p<int>(xmlReader.read_inner_xml());
            else if(xml_tag == "sustainable")      world.stats.sustainability.sustainable = p<bool>(xmlReader.read_inner_xml());
            else
              unexpectedXmlElement(xmlReader);
            xmlReader.next();
          }
        }

        else if(xml_tag == "history") {
          if(!xmlReader.is_empty_element() && xmlReader.read())
          while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
            if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
              xmlReader.next();
              continue;
            }

            const std::unordered_map<std::string, std::deque<int>&> histories({
              {"pop", world.stats.history.pop},
              {"starve", world.stats.history.starve},
              {"nojobs", world.stats.history.nojobs},
              {"ppool", world.stats.history.ppool},
              {"tech", world.stats.history.tech},
              {"money", world.stats.history.money},
              {"pollution", world.stats.history.pollution},
              {"births", world.stats.history.births},
              {"deaths", world.stats.history.deaths},
              {"unnat_deaths", world.stats.history.unnat_deaths}
            });
            if(auto historyIt = histories.find(xmlReader.get_name());
              historyIt != histories.end()
            ) {
              std::deque<int>& history = historyIt->second;
              readArray(xmlReader, history,
                [](xmlpp::TextReader& xmlReader, int& el) {
                  el = p<int>(xmlReader.read_inner_xml());
                }
              );
            }
            else if(Commodity stuff =
                commodityFromStandardName(xmlReader.get_name().c_str());
              stuff != STUFF_COUNT || xmlReader.get_name() == "tenants"
            ) {
              std::deque<Stats::Inventory<>>& history = stuff != STUFF_COUNT
                ? world.stats.history.inventory[stuff]
                : world.stats.history.tenants;
              readArray(xmlReader, history,
                [](xmlpp::TextReader& xmlReader, Stats::Inventory<>& el) {
                  if(!xmlReader.is_empty_element() && xmlReader.read())
                  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
                    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
                      xmlReader.next();
                      continue;
                    }

                    if(xmlReader.get_name() == "amount")
                      el.amount = p<int>(xmlReader.read_inner_xml());
                    else if(xmlReader.get_name() == "capacity")
                      el.capacity = p<int>(xmlReader.read_inner_xml());
                    else
                      unexpectedXmlElement(xmlReader);
                    xmlReader.next();
                  }
                }
              );
            }
            else {
              unexpectedXmlElement(xmlReader);
            }
            xmlReader.next();
          }
        }

        else
          unexpectedXmlElement(xmlReader);

        xmlReader.next();
      }
    }
    else {
      unexpectedXmlElement(xmlReader);
    }
    xmlReader.next();
  }
  assert(xmlReader.get_name() == "globals");
  assert(xmlReader.get_depth() == depth);
}

static void loadGlobals_v2130(xmlpp::TextReader& xmlReader, World& world,
  unsigned int ldsv_version
) {
  int uncounted_import = 0;
  int uncounted_unemployment = 0;
  int uncounted_transport = 0;
  int uncounted_windmill = 0;
  int uncounted_university = 0;
  int uncounted_recycle = 0;
  int uncounted_deaths = 0;
  int uncounted_health = 0;
  int uncounted_rockets = 0;
  int uncounted_school = 0;
  int uncounted_firestation = 0;
  int uncounted_cricket = 0;

  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "globals");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    const std::string xml_tag = xmlReader.get_name();
    const std::string xml_val = xmlReader.read_inner_xml();
    if(xml_tag == "given_scene")                      world.given_scene = xml_val;
    else if(xml_tag == "global_aridity")              ; // removed
    else if(xml_tag == "global_mountainity")          ; // removed
    else if(xml_tag == "world_side_len")              world.map = Map(checkedMapSize(xml_val));
    else if(xml_tag == "world_id")                    ; // removed
    else if(xml_tag == "old_setup_ground")            ; // removed
    else if(xml_tag == "climate")                     ; // removed

    else if(xml_tag == "main_screen_originx")         world.map.recentPoint.x = p<int>(xml_val);
    else if(xml_tag == "main_screen_originy")         world.map.recentPoint.y = p<int>(xml_val);
    else if(xml_tag == "total_time")                  world.total_time = p<int>(xml_val);

    else if(xml_tag == "people_pool")                 world.people_pool = p<int>(xml_val);
    else if(xml_tag == "total_money")                 world.stats.total_money = world.total_money = p<int>(xml_val);
    else if(xml_tag == "ly_income_tax")               world.stats.income.income_tax.stat = p<int>(xml_val);
    else if(xml_tag == "income_tax")                  world.taxable.labor = p<int>(xml_val);
    else if(xml_tag == "income_tax_rate")             world.money_rates.income_tax = p<int>(xml_val);

    else if(xml_tag == "ly_interest")                 world.stats.expenses.interest.stat = p<int>(xml_val);
    else if(xml_tag == "ly_coal_tax")                 world.stats.income.coal_tax.stat = p<int>(xml_val);
    else if(xml_tag == "coal_tax")                    world.taxable.coal = p<int>(xml_val);
    else if(xml_tag == "coal_tax_rate")               world.money_rates.coal_tax = p<int>(xml_val);

    else if(xml_tag == "ly_unemployment_cost")        world.stats.expenses.unemployment.stat = p<int>(xml_val);
    else if(xml_tag == "unemployment_cost")           uncounted_unemployment = p<int>(xml_val);
    else if(xml_tag == "dole_rate")                   world.money_rates.dole = p<int>(xml_val);

    else if(xml_tag == "ly_transport_cost")           world.stats.expenses.transport.stat = p<int>(xml_val);
    else if(xml_tag == "transport_cost")              uncounted_transport = p<int>(xml_val);
    else if(xml_tag == "transport_cost_rate")         world.money_rates.transport_cost = p<int>(xml_val);
    else if(xml_tag == "ly_goods_tax")                world.stats.income.goods_tax.stat = p<int>(xml_val);
    else if(xml_tag == "goods_tax")                   world.taxable.goods = p<int>(xml_val);
    else if(xml_tag == "goods_tax_rate")              world.money_rates.goods_tax = p<int>(xml_val);

    else if(xml_tag == "ly_export_tax")               world.stats.income.export_tax.stat = p<int>(xml_val);
    else if(xml_tag == "export_tax")                  world.taxable.trade_ex = p<int>(xml_val);
    else if(xml_tag == "export_tax_rate")             world.money_rates.export_tax = p<int>(xml_val);
    else if(xml_tag == "ly_import_cost")              world.stats.expenses.import.stat = p<int>(xml_val);
    else if(xml_tag == "import_cost")                 uncounted_import = p<int>(xml_val);
    else if(xml_tag == "import_cost_rate")            world.money_rates.import_cost = p<int>(xml_val);

    else if(xml_tag == "ly_university_cost")          world.stats.expenses.university.stat = p<int>(xml_val);
    else if(xml_tag == "university_cost")             uncounted_university = p<int>(xml_val);
    else if(xml_tag == "ly_recycle_cost")             world.stats.expenses.recycle.stat = p<int>(xml_val);
    else if(xml_tag == "recycle_cost")                uncounted_recycle = p<int>(xml_val);
    else if(xml_tag == "ly_school_cost")              world.stats.expenses.school.stat = p<int>(xml_val);
    else if(xml_tag == "school_cost")                 uncounted_school = p<int>(xml_val);

    else if(xml_tag == "ly_health_cost")              world.stats.expenses.health.stat = p<int>(xml_val);
    else if(xml_tag == "health_cost")                 uncounted_health = p<int>(xml_val);
    else if(xml_tag == "ly_deaths_cost")              world.stats.expenses.deaths.stat = p<int>(xml_val);
    else if(xml_tag == "deaths_cost")                 uncounted_deaths = p<int>(xml_val);
    else if(xml_tag == "ly_rocket_pad_cost")          world.stats.expenses.rockets.stat = p<int>(xml_val);
    else if(xml_tag == "rocket_pad_cost")             uncounted_rockets = p<int>(xml_val);

    else if(xml_tag == "ly_windmill_cost")            world.stats.expenses.windmill.stat = p<int>(xml_val);
    else if(xml_tag == "windmill_cost")               uncounted_windmill = p<int>(xml_val);
    else if(xml_tag == "ly_fire_cost")                world.stats.expenses.firestation.stat = p<int>(xml_val);
    else if(xml_tag == "fire_cost")                   uncounted_firestation = p<int>(xml_val);
    else if(xml_tag == "ly_cricket_cost")             world.stats.expenses.cricket.stat = p<int>(xml_val);
    else if(xml_tag == "cricket_cost")                uncounted_cricket = p<int>(xml_val);

    else if(xml_tag == "tech_level")                  world.stats.tech_level = world.tech_level = p<int>(xml_val);
    else if(xml_tag == "highest_tech_level")          world.stats.highest_tech_level = p<int>(xml_val);
    else if(xml_tag == "tpopulation")                 world.stats.population.housed_m.acc = p<int>(xml_val);
    else if(xml_tag == "thousing")                    world.stats.population.housing_m.acc = p<int>(xml_val);
    else if(xml_tag == "tstarving_population")        world.stats.population.starving_m.acc = p<int>(xml_val);
    else if(xml_tag == "tunemployed_population")      world.stats.population.unemployed_m.acc = p<int>(xml_val);

    else if(xml_tag == "total_pollution")             world.stats.total_pollution = p<int>(xml_val);
    else if(xml_tag == "rockets_launched")            world.rockets_launched = p<int>(xml_val);
    else if(xml_tag == "rockets_launched_success")    world.rockets_launched_success = p<int>(xml_val);

    else if(xml_tag == "coal_survey_done")            world.coal_survey_done = p<int>(xml_val);
    else if(xml_tag == "cheat_flag")                  ;
    else if(xml_tag == "total_pollution_deaths")      world.stats.population.pollution_deaths_t = p<int>(xml_val);
    else if(xml_tag == "pollution_deaths_history")    world.stats.population.pollution_deaths_history = p<float>(xml_val);
    else if(xml_tag == "total_starve_deaths")         world.stats.population.starve_deaths_t = p<int>(xml_val);
    else if(xml_tag == "starve_deaths_history")       world.stats.population.starve_deaths_history = p<float>(xml_val);

    else if(xml_tag == "total_unemployed_days")       world.stats.population.unemployed_days_t += p<int>(xml_val);
    else if(xml_tag == "total_unemployed_years")      world.stats.population.unemployed_days_t += p<int>(xml_val) * NUMOF_DAYS_IN_YEAR; // deprecated
    else if(xml_tag == "unemployed_history")          world.stats.population.unemployed_history = p<float>(xml_val);
    else if(xml_tag == "max_pop_ever")                world.stats.population.max_pop_ever = p<int>(xml_val);
    else if(xml_tag == "total_evacuated")             world.stats.population.evacuated_t = p<int>(xml_val);
    else if(xml_tag == "total_births")                world.stats.population.births_t = p<int>(xml_val);

    else if(xml_tag == "sust_dig_ore_coal_tip_flag")  world.stats.sustainability.mining_flag = p<int>(xml_val);
    else if(xml_tag == "sust_dig_ore_coal_count")     world.stats.sustainability.mining_years = p<int>(xml_val);
    else if(xml_tag == "sust_port_count")             world.stats.sustainability.trade_years = p<int>(xml_val);
    else if(xml_tag == "sust_old_money_count")        world.stats.sustainability.money_years = p<int>(xml_val);
    else if(xml_tag == "sust_old_population_count")   world.stats.sustainability.population_years = p<int>(xml_val);
    else if(xml_tag == "sust_old_tech_count")         world.stats.sustainability.tech_years = p<int>(xml_val);
    else if(xml_tag == "sust_fire_count")             world.stats.sustainability.fire_years = p<int>(xml_val);
    else if(xml_tag == "sust_old_money")              world.stats.sustainability.old_money = p<int>(xml_val);
    else if(xml_tag == "sust_port_flag")              world.stats.sustainability.trade_flag = p<int>(xml_val);
    else if(xml_tag == "sust_old_population")         world.stats.sustainability.old_population = p<int>(xml_val);
    else if(xml_tag == "sust_old_tech")               world.stats.sustainability.old_tech = p<int>(xml_val);
    else if(xml_tag == "sustain_flag")                world.stats.sustainability.sustainable = p<int>(xml_val);

    else if(xml_tag == "monthgraph_pop")              readArray_old(xmlReader, world.stats.history.pop);
    else if(xml_tag == "monthgraph_starve")           readArray_old(xmlReader, world.stats.history.starve);
    else if(xml_tag == "monthgraph_nojobs")           readArray_old(xmlReader, world.stats.history.nojobs);
    else if(xml_tag == "monthgraph_ppool")            readArray_old(xmlReader, world.stats.history.ppool);
    else if(xml_tag == "pbar") {
      int id = p<int>(xmlReader.get_attribute("id"));
      switch(id) {
      case 0: break; // pop
      case 1: readPbar_old(xmlReader, world.stats.history.tech); break;
      case 2: readPbar_old(xmlReader, world.stats.history.money); break;
      case 3: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_FOOD]); break;
      case 4: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_LABOR]); break;
      case 5: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_GOODS]); break;
      case 6: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_COAL]); break;
      case 7: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_ORE]); break;
      case 8: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_STEEL]); break;
      case 9: readPbar_old(xmlReader, world.stats.history.pollution); break;
      case 10: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_LOVOLT]); break;
      case 11: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_HIVOLT]); break;
      case 12: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_WATER]); break;
      case 13: readPbar_old(xmlReader, world.stats.history.inventory[STUFF_WASTE]); break;
      case 14: readPbar_old(xmlReader, world.stats.history.tenants); break;
      default:
        std::cerr << "warning: skipping invalid pbar id: " << id << std::endl
          << "  Someone may be trying something nasty."
          << " See https://github.com/lincity-ng/lincity-ng/issues/205"
          << " for more information." << std::endl;
        break;
      }
    }
    else goto more_globals; goto found_global; more_globals:

    for(Commodity c = STUFF_INIT; c < STUFF_COUNT; c++) {
      bool *ixenable = NULL;
      const char * const &cname = commodityNames[c];
      if(xml_tag == std::string("import_") + cname + "_enable")
        ixenable = &world.tradeRule[c].take;
      else if(xml_tag == std::string("export_") + cname + "_enable")
        ixenable = &world.tradeRule[c].give;
      else continue;

      *ixenable = p<int>(xml_val);
      goto found_global;
    }

    unexpectedXmlElement(xmlReader);

    found_global: ;
    xmlReader.next();
  }
  assert(xmlReader.get_name() == "globals");
  assert(xmlReader.get_depth() == depth);

  world.gameEnd = false;

  world.expense(uncounted_import * world.money_rates.import_cost / 100,
    world.stats.expenses.import);
  world.expense(uncounted_unemployment * world.money_rates.dole / 100,
    world.stats.expenses.unemployment);
  world.expense(uncounted_transport * world.money_rates.transport_cost / 100,
    world.stats.expenses.transport);
  world.expense(uncounted_windmill, world.stats.expenses.windmill);
  world.expense(uncounted_university, world.stats.expenses.university);
  world.expense(uncounted_recycle, world.stats.expenses.recycle);
  world.expense(uncounted_deaths, world.stats.expenses.deaths);
  world.expense(uncounted_health * world.tech_level / 10000,
    world.stats.expenses.health);
  world.expense(uncounted_rockets, world.stats.expenses.rockets);
  world.expense(uncounted_school, world.stats.expenses.school);
  world.expense(uncounted_firestation * world.tech_level / 10000,
    world.stats.expenses.firestation);
  world.expense(uncounted_cricket, world.stats.expenses.cricket);

  world.stats.population.population_m.acc++; // don't lose the game immediately
}

static void saveMap(xmlTextWriterPtr xmlWriter, const Map& map) {
  xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"size", f(map.len()));
  xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"mineral-deposits", (xmlStr)"1");
  if(map.reliefEnabled) xmlTextWriterWriteAttribute(xmlWriter,(xmlStr)"natural-relief",(xmlStr)"1");
  if(map.is_visible(map.castle)) {
    xmlTextWriterWriteAttribute(xmlWriter,(xmlStr)"castle-x",f(map.castle.x));
    xmlTextWriterWriteAttribute(xmlWriter,(xmlStr)"castle-y",f(map.castle.y));
    if(map.is_visible(map.castleVisit)) {
      xmlTextWriterWriteAttribute(xmlWriter,(xmlStr)"castle-visit-x",f(map.castleVisit.x));
      xmlTextWriterWriteAttribute(xmlWriter,(xmlStr)"castle-visit-y",f(map.castleVisit.y));
    }
  }

  for(const MapTile& tile : map) {
    xmlTextWriterStartElement(xmlWriter, (xmlStr)"MapTile");
      xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"group", f(tile.group));
      xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"map-x", f(tile.point.x));
      xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"map-y", f(tile.point.y));
      saveMapTile(xmlWriter, tile);
    xmlTextWriterEndElement(xmlWriter);
  }

  for(Construction *cst : map.constructions) {
    if(cst->isDead()) continue;
    xmlTextWriterStartElement(xmlWriter, (xmlStr)"Construction");
      xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"group", f(cst->constructionGroup->group));
      xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"map-x", f(cst->point.x));
      xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"map-y", f(cst->point.y));
      cst->save(xmlWriter);
    xmlTextWriterEndElement(xmlWriter);
  }

  xmlTextWriterStartElement(xmlWriter, (xmlStr)"recentPoint");
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"x", f(map.recentPoint.x));
    xmlTextWriterWriteElement(xmlWriter, (xmlStr)"y", f(map.recentPoint.y));
  xmlTextWriterEndElement(xmlWriter);
}

static void loadMap(xmlpp::TextReader& xmlReader, World& world,
  unsigned int ldsv_version
) {
  Map& map = world.map;
  const bool hasMineralDeposits = xmlReader.get_attribute("mineral-deposits") == "1";
  std::list<std::pair<std::unique_ptr<Construction>, MapPoint>> constructions;

  if(ldsv_version > 2130) {
    map = Map(checkedMapSize(xmlReader.get_attribute("size")));
  }

  // Legacy dimensions were read in globals. Track all construction footprints
  // before invoking module-specific load/place code, which may assume valid tiles.
  const int side = map.len();
  map.reliefEnabled = xmlReader.get_attribute("natural-relief") == "1";
  auto optionalPoint=[&](const char* xName,const char* yName) {
    const auto x=xmlReader.get_attribute(xName),y=xmlReader.get_attribute(yName);
    if(x.empty() && y.empty()) return MapPoint(-1,-1);
    const MapPoint p(checkedSaveInt(x,xName),checkedSaveInt(y,yName));
    if(!map.is_visible(p)) throw std::runtime_error("Save file is damaged: invalid castle location.");
    return p;
  };
  map.castle=optionalPoint("castle-x","castle-y");
  map.castleVisit=optionalPoint("castle-visit-x","castle-visit-y");
  if(map.is_visible(map.castle) && (map.castle.x>side-1-Terrain::legacyCastleSize ||
      map.castle.y>side-1-Terrain::legacyCastleSize))
    throw std::runtime_error("Save file is damaged: castle outside map.");
  std::vector<unsigned char> occupied(static_cast<size_t>(side)*side, 0);
  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "map");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    if(xmlReader.get_name() == "MapTile") {
      const int group = checkedSaveInt(xmlReader.get_attribute("group"), "map tile group");
      MapPoint point(
        checkedSaveInt(xmlReader.get_attribute("map-x"), "map tile x"),
        checkedSaveInt(xmlReader.get_attribute("map-y"), "map tile y")
      );
      if(group < 0 || group >= NUM_OF_GROUPS)
        throw std::runtime_error("Save file is damaged: invalid map tile group.");
      if(!map.is_inside(point))
        throw std::runtime_error("a MapTile seems to be outside the map");
      MapTile& tile = *map(point);
      tile.group = group;
      loadMapTile(xmlReader, tile, ldsv_version);
    }
    else if(xmlReader.get_name() == "Construction") {
      const int group = checkedSaveInt(xmlReader.get_attribute("group"), "construction group");
      MapPoint point(
        checkedSaveInt(xmlReader.get_attribute("map-x"), "construction x"),
        checkedSaveInt(xmlReader.get_attribute("map-y"), "construction y")
      );
      ConstructionGroup* cstgrp = group >= 0 && group < NUM_OF_GROUPS ?
        ConstructionGroup::getConstructionGroup(group) : nullptr;
      if(!cstgrp)
        throw std::runtime_error("Save file is damaged: invalid construction group.");
      const int size = cstgrp->size;
      // Match Construction::place: one tile beyond the footprint must be in
      // the map. Check with subtraction to avoid signed-coordinate overflow.
      if(size <= 0 || point.x < 0 || point.y < 0 ||
         point.x >= side-size || point.y >= side-size)
        throw std::runtime_error("Save file is damaged: construction outside the map.");
      for(int y=point.y; y<point.y+size; ++y)
        for(int x=point.x; x<point.x+size; ++x) {
          auto& used=occupied[y*side+x];
          if(used)
            throw std::runtime_error("Save file is damaged: overlapping constructions.");
          used=1;
        }
      std::unique_ptr<Construction> cst(cstgrp->createConstruction(world));
      if(!cst)
        throw std::runtime_error("Save file is damaged: could not create construction.");
      cst->load(xmlReader, ldsv_version);
      constructions.emplace_back(std::move(cst), point);
    }
    else if(xmlReader.get_name() == "recentPoint" && ldsv_version > 2130) {
      bool found_x = false, found_y = false;
      if(!xmlReader.is_empty_element() && xmlReader.read())
      while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
        if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
          xmlReader.next();
          continue;
        }
        if(xmlReader.get_name() == "x") {
          map.recentPoint.x = p<int>(xmlReader.read_inner_xml());
          found_x = true;
        }
        else if(xmlReader.get_name() == "y") {
          map.recentPoint.y = p<int>(xmlReader.read_inner_xml());
          found_y = true;
        }
        else
          unexpectedXmlElement(xmlReader);
        xmlReader.next();
      }
      if(!found_x) missingXmlElement(xmlReader, "x");
      if(!found_y) missingXmlElement(xmlReader, "y");
    }
    else
      unexpectedXmlElement(xmlReader);

    xmlReader.next();
  }
  assert(xmlReader.get_name() == "map");
  assert(xmlReader.get_depth() == depth);

  for(auto& cst : constructions) {
    // Pending constructions are owned until placement registers them with
    // their map tile. On an exception after registration the map owns them.
    try {
      cst.first->place(cst.second);
    } catch(...) {
      if(map(cst.second)->construction == cst.first.get()) cst.first.release();
      throw;
    }
    const auto group = cst.first->constructionGroup->group;
    cst.first.release();
    // A mine or well in an earlier test save may have exhausted its deposit.
    if(group == GROUP_GOLD_MINE) map(cst.second)->goldDeposit = true;
    if(group == GROUP_OIL_WELL) map(cst.second)->oilDeposit = true;
  }

  if(map.is_visible(map.castle)) {
    const auto* castle=map(map.castle)->construction;
    const bool built=castle && castle->constructionGroup->group==GROUP_DRACULA_CASTLE;
    const int size=built?Terrain::castleSize:Terrain::legacyCastleSize;
    if(!Terrain::levelFootprint(map,map.castle,size))
      throw std::runtime_error("Save file is damaged: uneven castle site.");
    if(!built) for(int y=0;y<size;++y) for(int x=0;x<size;++x) {
      auto* t=map(map.castle.e(x).s(y));
      if(!t->is_bare()) throw std::runtime_error("Save file is damaged: castle overlaps construction or water.");
      t->haunted=true;
    }
  }
  if(!map.is_visible(map.castle)) map.castleVisit={-1,-1};
  if(!map.reliefEnabled) for(auto& t:map) t.relief=0;
  if(!hasMineralDeposits) generateMineralDeposits(world);

  map.alt_min = map.alt_max = map(MapPoint(0,0))->ground.altitude;
  for(const MapTile& tile : map) {
    map.alt_min = std::min(map.alt_min, tile.ground.altitude);
    map.alt_max = std::max(map.alt_max, tile.ground.altitude);
  }
  map.alt_step = WorldSetup::altitudeStep(map.alt_min, map.alt_max);

  map.connect_transport(1, 1, map.len() - 2, map.len() - 2);
  map.desert_water_frontiers(0, 0, map.len(), map.len());
}

static void saveMapTile(xmlTextWriterPtr xmlWriter, const MapTile& tile) {
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"flags",     fx(tile.flags & ~VOLATILE_FLAGS));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"type",       f(tile.type));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"air_pol",    f(tile.pollution));
  // Keep the reserve tags so saves written with quantity values still load.
  if(tile.goldDeposit) xmlTextWriterWriteElement(xmlWriter, (xmlStr)"gold_reserve", f(1));
  if(tile.oilDeposit) xmlTextWriterWriteElement(xmlWriter, (xmlStr)"oil_reserve", f(1));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"ore",        f(tile.ore_reserve));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"coal",       f(tile.coal_reserve));

  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"altitude",   f(tile.ground.altitude));
  if(tile.relief) xmlTextWriterWriteElement(xmlWriter,(xmlStr)"terrain-level",f(tile.relief));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"ecotable",   f(tile.ground.ecotable));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"wastes",     f(tile.ground.wastes));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"grd_pol",    f(tile.ground.pollution));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"water_alt",  f(tile.ground.water_alt));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"water_pol",  f(tile.ground.water_pol));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"water_wast", f(tile.ground.water_wast));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"water_next", f(tile.ground.water_next));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"int1",       f(tile.ground.int1));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"int2",       f(tile.ground.int2));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"int3",       f(tile.ground.int3));
  xmlTextWriterWriteElement(xmlWriter, (xmlStr)"int4",       f(tile.ground.int4));
}

static void loadMapTile(xmlpp::TextReader& xmlReader, MapTile& tile,
  unsigned int ldsv_version
) {
  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "MapTile");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    std::string xml_tag = xmlReader.get_name();
    std::string xml_val = xmlReader.read_inner_xml();
    if     (xml_tag == "flags") {
      if(ldsv_version > 2130)        tile.flags             = p<unsigned int>(xml_val) & ~VOLATILE_FLAGS;
      else {
        tile.flags = (unsigned int)p<int>(xml_val);
        tile.flags = 0
          | (tile.flags & 0x00000100 ? FLAG_MARKET_COVER | FLAG_MARKET_COVER_CHECK : 0)
          | (tile.flags & 0x00100000 ? FLAG_FIRE_COVER | FLAG_FIRE_COVER_CHECK : 0)
          | (tile.flags & 0x00200000 ? FLAG_HEALTH_COVER | FLAG_HEALTH_COVER_CHECK : 0)
          | (tile.flags & 0x00400000 ? FLAG_CRICKET_COVER | FLAG_CRICKET_COVER_CHECK : 0)
          | (tile.flags & 0x00800000 ? FLAG_IS_RIVER : 0)
          | (tile.flags & 0x01000000 ? FLAG_IS_LAKE : 0)
          // | (tile.flags & 0x08000000 ? FLAG_INVISIBLE : 0)
          | (tile.flags & 0x20000000 ? FLAG_HAS_UNDERGROUND_WATER : 0);
      }
    }
    else if(xml_tag == "type")       tile.type              = p<int>(xml_val);
    else if(xml_tag == "air_pol")    tile.pollution         = p<int>(xml_val);
    else if(xml_tag == "gold_reserve") tile.goldDeposit = p<int>(xml_val) > 0;
    else if(xml_tag == "oil_reserve")  tile.oilDeposit = p<int>(xml_val) > 0;
    else if(xml_tag == "ore")        tile.ore_reserve       = p<int>(xml_val);
    else if(xml_tag == "coal")       tile.coal_reserve      = p<int>(xml_val);

    else if(xml_tag == "altitude")   tile.ground.altitude   = p<int>(xml_val);
    else if(xml_tag == "terrain-level") {
      tile.relief=checkedSaveInt(xml_val,"terrain level");
      if(tile.relief<0 || tile.relief>Terrain::maxLevel)
        throw std::runtime_error("Save file is damaged: invalid terrain level.");
    }
    else if(xml_tag == "ecotable")   tile.ground.ecotable   = p<int>(xml_val);
    else if(xml_tag == "wastes")     tile.ground.wastes     = p<int>(xml_val);
    else if(xml_tag == "grd_pol")    tile.ground.pollution  = p<int>(xml_val);
    else if(xml_tag == "water_alt")  tile.ground.water_alt  = p<int>(xml_val);
    else if(xml_tag == "water_pol")  tile.ground.water_pol  = p<int>(xml_val);
    else if(xml_tag == "water_wast") tile.ground.water_wast = p<int>(xml_val);
    else if(xml_tag == "water_next") tile.ground.water_next = p<int>(xml_val);
    else if(xml_tag == "int1")       tile.ground.int1       = p<int>(xml_val);
    else if(xml_tag == "int2")       tile.ground.int2       = p<int>(xml_val);
    else if(xml_tag == "int3")       tile.ground.int3       = p<int>(xml_val);
    else if(xml_tag == "int4")       tile.ground.int4       = p<int>(xml_val);
    else unexpectedXmlElement(xmlReader);

    xmlReader.next();
  }
  assert(xmlReader.get_name() == "MapTile");
  assert(xmlReader.get_depth() == depth);

  tile.flags &= ~VOLATILE_FLAGS;
}

template<typename A>
static void writeArray(xmlTextWriterPtr xmlWriter, const A& array,
  std::function<void(xmlTextWriterPtr, const typename A::value_type&)>
    writeElement
) {
  xmlTextWriterWriteAttribute(xmlWriter, (xmlStr)"size",
    xmlFormat<std::size_t>(array.size()));
  for(int i = 0; i < array.size(); i++) {
    xmlTextWriterStartElement(xmlWriter,
      (xmlStr)(std::ostringstream() << "index_" << i).str().c_str()
    );
      writeElement(xmlWriter, array.at(i));
    xmlTextWriterEndElement(xmlWriter);
  }
}

template<typename A>
static void readArray(xmlpp::TextReader& xmlReader, A& array,
  std::function<void(xmlpp::TextReader&, typename A::value_type&)> readElement
) {
  // array.resize(std::stoull(xmlReader.get_attribute("size")));
  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }
    if(xmlReader.get_name().substr(0, 6) != "index_") {
      unexpectedXmlElement(xmlReader);
      xmlReader.next();
      continue;
    }
    const auto name = std::string(xmlReader.get_name());
    const auto index = parseChecked64(name.substr(6), "history array index");
    if(index < 0)
      throw std::runtime_error("Save file is damaged: negative history array index.");
    if(static_cast<unsigned long long>(index) >= array.size()) {
      // Different versions may save differently sized histories.
      xmlReader.next();
      continue;
    }
    readElement(xmlReader, array.at(static_cast<std::size_t>(index)));
    xmlReader.next();
  }
  assert(xmlReader.get_depth() == depth);
}

static void readArray_old(xmlpp::TextReader& xmlReader, std::deque<int>& array) {
  const std::string str = xmlReader.read_inner_xml();
  const char *s = str.data();
  const char *e = s + str.size();
  array.clear();
  while(s < e) {
    if(std::isspace(static_cast<unsigned char>(*s))) { s++; continue; }
    int v;
    std::from_chars_result r = std::from_chars(s, e, v);
    if(r.ec != std::errc{})
      throw std::system_error(std::make_error_code(r.ec));
    s = r.ptr;
    array.push_back(v);
  }
}

static void readPbar_old(xmlpp::TextReader& xmlReader, std::deque<int>& array) {
  size_t arraySize = array.size();
  int diff = 0;
  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "pbar");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    if(xmlReader.get_name() == "diff")
      diff = checkedSaveInt(xmlReader.read_inner_xml(), "legacy pbar diff");
    else if(xmlReader.get_name() == "data") {
      const std::string str = xmlReader.read_inner_xml();
      const char *s = str.data();
      const char *e = s + str.size();
      array.clear();
      while(s < e) {
        if(std::isspace(static_cast<unsigned char>(*s))) { s++; continue; }
        int v;
        std::from_chars_result r = std::from_chars(s, e, v);
        if(r.ec != std::errc{})
          throw std::system_error(std::make_error_code(r.ec));
        s = r.ptr;
        array.push_front(v);
        if(array.size() > arraySize) array.pop_back();
      }
      if(array.empty())
        throw std::runtime_error("Save file is damaged: empty legacy pbar data.");
    }
    else
      unexpectedXmlElement(xmlReader);

    xmlReader.next();
  }
  assert(xmlReader.get_name() == "pbar");
  assert(xmlReader.get_depth() == depth);

  if(array.empty())
    throw std::runtime_error("Save file is damaged: empty legacy pbar data.");
  array.push_back(checkedLegacyDifference(array.front(), diff));
  array.resize(arraySize);
}

static void readPbar_old(xmlpp::TextReader& xmlReader,
  std::deque<Stats::Inventory<>>& array
) {
  size_t arraySize = array.size();
  int diff = 0;
  assert(xmlReader.get_node_type() == xmlpp::TextReader::NodeType::Element);
  assert(xmlReader.get_name() == "pbar");
  [[used_in_assert]] int depth = xmlReader.get_depth();
  if(!xmlReader.is_empty_element() && xmlReader.read())
  while(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::EndElement) {
    assert(xmlReader.get_depth() == depth + 1);
    if(xmlReader.get_node_type() != xmlpp::TextReader::NodeType::Element) {
      xmlReader.next();
      continue;
    }

    if(xmlReader.get_name() == "diff")
      diff = checkedSaveInt(xmlReader.read_inner_xml(), "legacy pbar diff");
    else if(xmlReader.get_name() == "data") {
      const std::string str = xmlReader.read_inner_xml();
      const char *s = str.data();
      const char *e = s + str.size();
      array.clear();
      while(s < e) {
        if(std::isspace(static_cast<unsigned char>(*s))) { s++; continue; }
        int v;
        std::from_chars_result r = std::from_chars(s, e, v);
        if(r.ec != std::errc{})
          throw std::system_error(std::make_error_code(r.ec));
        s = r.ptr;
        array.push_front((Stats::Inventory<>){.amount = v, .capacity = 1000});
        if(array.size() > arraySize) array.pop_back();
      }
      if(array.empty())
        throw std::runtime_error("Save file is damaged: empty legacy pbar data.");
    }
    else
      unexpectedXmlElement(xmlReader);

    xmlReader.next();
  }
  assert(xmlReader.get_name() == "pbar");
  assert(xmlReader.get_depth() == depth);

  if(array.empty())
    throw std::runtime_error("Save file is damaged: empty legacy pbar data.");
  array.push_back((Stats::Inventory<>){
    .amount = checkedLegacyDifference(array.front().amount, diff),
    .capacity = 1000
  });
  array.resize(arraySize);
}
