// SPDX-License-Identifier: GPL-2.0-or-later
// A damaged save must produce a readable load error (std::runtime_error, which
// loadCityNG turns into the "Failed to load game" dialog and returns the player
// to the menu) and never terminate the program.
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include <zlib.h>
#include <cstdio>
#include <filesystem>
#include <random>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {
void need(bool ok, const std::string& what) { if(!ok) throw std::runtime_error(what); }

std::string readGz(const std::filesystem::path& file) {
  gzFile g = gzopen(file.string().c_str(), "rb");
  need(g != nullptr, "cannot open " + file.string());
  std::string text; char buf[65536]; int n;
  while((n = gzread(g, buf, sizeof buf)) > 0) text.append(buf, size_t(n));
  gzclose(g);
  return text;
}

void writeGz(const std::filesystem::path& file, const std::string& text) {
  gzFile g = gzopen(file.string().c_str(), "wb");
  need(g != nullptr, "cannot write " + file.string());
  gzwrite(g, text.data(), unsigned(text.size()));
  gzclose(g);
}

// Replace the contents of <tag>...</tag> in a saved game.
std::string withTagValue(std::string xml, const std::string& tag, const std::string& value) {
  const std::string open = "<" + tag + ">", close = "</" + tag + ">";
  const auto a = xml.find(open);
  need(a != std::string::npos, "saved game has no <" + tag + "> element");
  const auto b = xml.find(close, a);
  need(b != std::string::npos, "unterminated <" + tag + ">");
  return xml.substr(0, a + open.size()) + value + xml.substr(b);
}

std::string withAttribute(std::string xml, const std::string& tag,
                          const std::string& attribute, const std::string& value) {
  const auto start = xml.find("<" + tag + " ");
  need(start != std::string::npos, "missing XML element " + tag);
  const auto tagEnd = xml.find('>',start);
  const auto key = attribute + "=\"";
  const auto pos = xml.find(key,start);
  need(pos != std::string::npos && pos < tagEnd, "missing attribute " + attribute);
  const auto begin = pos + key.size();
  const auto end = xml.find('"',begin);
  need(end != std::string::npos && end < tagEnd, "unterminated attribute " + attribute);
  xml.replace(begin,end-begin,value);
  return xml;
}

std::string withPbarValue(std::string xml, int id, const std::string& tag, const std::string& value) {
  const auto start = xml.find("<pbar id=\"" + std::to_string(id) + "\"");
  need(start != std::string::npos, "missing legacy pbar");
  const auto end = xml.find("</pbar>",start);
  need(end != std::string::npos, "unterminated legacy pbar");
  const auto len=end+7-start;
  xml.replace(start,len,withTagValue(xml.substr(start,len),tag,value));
  return xml;
}

enum class Outcome { Loaded, LoadError, OtherException };

struct Attempt { Outcome outcome; std::string message; long long exportsThisYear = 0; };

Attempt tryLoad(const std::filesystem::path& file) {
  try {
    auto w = World::load(file);
    return {Outcome::Loaded, "", w->taxable.exportsThisYear};
  } catch(const std::runtime_error& e) {       // what loadCityNG catches
    return {Outcome::LoadError, e.what()};
  } catch(const std::exception& e) {            // would terminate the game
    return {Outcome::OtherException, e.what()};
  }
}
}  // namespace

int main(int argc, char** argv) {
  try {
    initializeModules();
    // Concurrent debug and release suites must not overwrite one another's saves.
    std::filesystem::path dir;
    std::random_device entropy;
    for(int attempt=0;attempt<16;++attempt) {
      dir=std::filesystem::temp_directory_path()/("save_robustness_"+std::to_string(entropy()));
      if(std::filesystem::create_directory(dir)) break;
      dir.clear();
    }
    need(!dir.empty(),"could not allocate an isolated save test directory");
#ifdef FIXTURE_DIR
    const std::filesystem::path defaultFixture = std::filesystem::path(FIXTURE_DIR) / "Transport-Sandbox.scn.gz";
#else
    const std::filesystem::path defaultFixture = "tests/fixtures/Transport-Sandbox.scn.gz";
#endif
    const std::filesystem::path fixture = argc > 1 ? std::filesystem::path(argv[1]) : defaultFixture;

    // 1. A valid older save (written before exportsThisYear existed) still loads;
    //    the missing optional field keeps its default.
    need(readGz(fixture).find("exportsThisYear") == std::string::npos,
      "fixture is expected to predate exportsThisYear");
    auto older = tryLoad(fixture);
    need(older.outcome == Outcome::Loaded, "older save without exportsThisYear failed to load: " + older.message);
    need(older.exportsThisYear == 0, "missing exportsThisYear did not keep its default");

    // 2. A current save round-trips the 64-bit value.
    {
      auto w = World::load(fixture);
      w->taxable.exportsThisYear = 123456789012LL;
      w->save(dir / "current.scn.gz");
    }
    auto current = tryLoad(dir / "current.scn.gz");
    need(current.outcome == Outcome::Loaded && current.exportsThisYear == 123456789012LL,
      "current save did not round-trip exportsThisYear");
    const std::string xml = readGz(dir / "current.scn.gz");

    // 3. Values that are accepted.
    struct Good { const char* text; long long expected; };
    for(Good g : {Good{" 42 ", 42}, Good{"0007", 7}, Good{"9223372036854775807", 9223372036854775807LL},
                  Good{"-5", 0 /* negative totals are clamped, as before */}}) {
      writeGz(dir / "good.scn.gz", withTagValue(xml, "exportsThisYear", g.text));
      auto r = tryLoad(dir / "good.scn.gz");
      need(r.outcome == Outcome::Loaded && r.exportsThisYear == g.expected,
        std::string("valid exportsThisYear \"") + g.text + "\" was not accepted: " + r.message);
    }

    // 4. Malformed or out-of-range values give a readable load error, not a crash
    //    and not a logic_error (which nothing on the load path catches).
    for(const char* bad : {"abc", "12abc", "", "   ", "1.5", "0x10", "9223372036854775808",
                           "99999999999999999999999"}) {
      writeGz(dir / "bad.scn.gz", withTagValue(xml, "exportsThisYear", bad));
      auto r = tryLoad(dir / "bad.scn.gz");
      need(r.outcome != Outcome::OtherException,
        std::string("exportsThisYear \"") + bad + "\" threw a non-runtime_error exception: " + r.message);
      need(r.outcome == Outcome::LoadError,
        std::string("malformed exportsThisYear \"") + bad + "\" was accepted");
      need(r.message.find("exportsThisYear") != std::string::npos,
        std::string("load error does not name the damaged field: ") + r.message);
    }

    // 5. Trailing text in an ordinary numeric field used to assert() and abort
    //    debug builds before any load error could be shown. Reaching the next
    //    line at all is the check; the load may succeed or report an error.
    writeGz(dir / "trailing.scn.gz", withTagValue(xml, "total_time", "5abc"));
    auto trailing = tryLoad(dir / "trailing.scn.gz");
    need(trailing.outcome != Outcome::OtherException, "trailing characters threw: " + trailing.message);

    // Reject an array index that has a valid numeric prefix but invalid suffix.
    std::string invalidIndex = xml;
    auto index = invalidIndex.find("<index_0>");
    need(index != std::string::npos, "current save missing history array");
    auto endIndex = invalidIndex.find("</index_0>", index);
    need(endIndex != std::string::npos, "current save has unclosed array item");
    invalidIndex.replace(endIndex, 10, "</index_0abc>");
    invalidIndex.replace(index, 9, "<index_0abc>");
    writeGz(dir / "bad-index.scn.gz", invalidIndex);
    const auto badIndex = tryLoad(dir / "bad-index.scn.gz");
    need(badIndex.outcome == Outcome::LoadError &&
         badIndex.message.find("history array index") != std::string::npos,
         "malformed history index was not rejected: " + badIndex.message);

    // 6. Validate dimensions before allocating the map in current and legacy formats.
    auto expectLoadError = [&](const std::string& damaged, const std::string& detail) {
      writeGz(dir / "malformed.scn.gz", damaged);
      const auto r=tryLoad(dir / "malformed.scn.gz");
      need(r.outcome==Outcome::LoadError && r.message.find(detail)!=std::string::npos,
           "expected readable " + detail + " error, got: " + r.message);
    };
    const auto openings = defaultFixture.lexically_normal().parent_path().parent_path().parent_path() / "data" / "opening";
    const auto legacyFile = openings / "good_times.scn.gz";
    const auto legacy = readGz(legacyFile);
    for(const auto& file : std::filesystem::directory_iterator(openings))
      if(file.path().extension()==".gz" && file.path().stem().extension()==".scn") {
        const auto r=tryLoad(file.path());
        need(r.outcome==Outcome::Loaded, "bundled legacy scenario failed: " + file.path().string() + ": " + r.message);
      }
    for(const char* bad : {"0","-1","49","401","2147483647","9223372036854775808","100abc",""}) {
      expectLoadError(withAttribute(xml,"map","size",bad),"map size");
      expectLoadError(withTagValue(legacy,"world_side_len",bad),"map size");
    }
    // Both the scalar and inventory legacy pbar overloads previously read
    // front() on an empty deque.
    for(int id : {1,3}) {
      expectLoadError(withPbarValue(legacy,id,"data",""),"empty legacy pbar");
      expectLoadError(withPbarValue(legacy,id,"data","   "),"empty legacy pbar");
      expectLoadError(withPbarValue(withPbarValue(legacy,id,"data","2147483647"),id,"diff","-1"),
                      "legacy pbar difference");
    }

    // 7. Validate a complete footprint before invoking even Transport::place,
    // and reject overlapping objects before registering any of them. Include a
    // market and school to exercise destruction of unplaced pending objects.
    {
      auto town=new_barren_city(50);
      town->tech_level=MAX_TECH_LEVEL;
      town->total_money=10000000;
      town->buildConstruction(marketConstructionGroup,{6,6});
      town->buildConstruction(schoolConstructionGroup,{15,6});
      town->buildConstruction(roadConstructionGroup,{25,6});
      town->save(dir/"footprints.scn.gz");
      const auto valid=readGz(dir/"footprints.scn.gz");
      need(tryLoad(dir/"footprints.scn.gz").outcome==Outcome::Loaded,"valid footprint save failed");
      for(const char* bad : {"-1","50","2147483647"})
        expectLoadError(withAttribute(valid,"Construction","map-x",bad),"construction outside the map");
      // Select the road explicitly rather than relying on pointer iteration order.
      const auto roadTag=std::string("<Construction group=\"")+std::to_string(GROUP_ROAD)+"\"";
      const auto road=valid.find(roadTag);
      need(road!=std::string::npos,"missing road construction in fixture");
      expectLoadError(valid.substr(0,road)+withAttribute(valid.substr(road),"Construction","map-y","-1"),
                      "construction outside the map");
      const auto first=valid.find("<Construction ");
      const auto last=valid.find("</Construction>",first)+15;
      need(first!=std::string::npos && last>first,"missing construction in fixture");
      const auto duplicate=valid.substr(first,last-first);
      expectLoadError(valid.substr(0,last)+duplicate+valid.substr(last),"overlapping constructions");
      const auto map=valid.find("<map ");
      const auto endMap=valid.find("</map>",map);
      need(map!=std::string::npos && endMap!=std::string::npos,"missing map in fixture");
      expectLoadError(valid.substr(0,map)+valid.substr(endMap+6),"missing globals or map");
    }

    // Failure to create a file and a failure that appears only while
    // compressed data is flushed must both propagate to the caller.
    auto w = World::load(dir / "current.scn.gz");
    auto expectSaveFailure = [&](const std::filesystem::path& path) {
      bool failed = false;
      try { w->save(path); }
      catch(const std::runtime_error&) { failed = true; }
      need(failed, "save unexpectedly succeeded: " + path.string());
    };
    expectSaveFailure(dir / "missing-directory" / "save.scn.gz");
#ifdef __linux__
    if(std::filesystem::exists("/dev/full"))
      expectSaveFailure("/dev/full");
#endif

    std::filesystem::remove_all(dir);
    std::cout << "PASS modern and legacy scenarios, strict map dimensions, construction bounds and overlap, empty legacy history, round trip, numeric validation and write/flush failure\n";
  } catch(const std::exception& e) {
    std::cerr << "FAIL: " << e.what() << "\n";
    return 1;
  }
  return 0;
}
