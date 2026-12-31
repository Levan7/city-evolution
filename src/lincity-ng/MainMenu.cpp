/* ---------------------------------------------------------------------- *
 * src/lincity-ng/MainMenu.cpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2005      Matthias Braun <matze@braunis.de>
 * Copyright (C) 2025      David Bears <dbear4q@gmail.com>
 * Copyright (C) 2026      Marc Young <myoung008@gmail.com>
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

#include "MainMenu.hpp"
#include "StartupLog.hpp"                        // for startuplog::mark
#include <string_view>

#include <SDL3/SDL.h>                   // for SDL_EventType, Uint32, SDL_Ge...
#include <stdio.h>                      // for fprintf, size_t, stderr
#include <algorithm>                    // for min, sort
#include <array>                        // for array
#include <cassert>                      // for assert
#include <chrono>                       // for operator<, time_point
#include <cstdlib>                      // for abs
#include <functional>                   // for function, bind, _1, _2
#include <initializer_list>             // for initializer_list
#include <random>
#include <iomanip>                      // for operator<<, setfill, setw
#include <iostream>                     // for basic_ostream, operator<<
#include <sstream>                      // for basic_stringstream
#include <stdexcept>                    // for invalid_argument, out_of_range
#include <utility>                      // for pair, move
#include <vector>                       // for vector
#include <optional>
#include <string>

#include "Config.hpp"                   // for getConfig, Config
#include "GameView.hpp"
#include "Game.hpp"                     // for Game
#include "MainLincity.hpp"              // for loadCityNG, saveCityNG
#include "Sound.hpp"                    // for getSound, Sound, MusicTransport
#include "Util.hpp"                     // for getCheckButton, getButton
#include "gui/Button.hpp"               // for Button
#include "gui/CheckButton.hpp"          // for CheckButton
#include "gui/Component.hpp"            // for Component
#include "gui/ComponentLoader.hpp"      // for loadGUIFile
#include "gui/Desktop.hpp"              // for Desktop
#include "gui/DialogBuilder.hpp"        // for DialogBuilder
#include "gui/Event.hpp"                // for Event
#include "gui/Painter.hpp"              // for Painter
#include "gui/Paragraph.hpp"            // for Paragraph
#include "gui/Signal.hpp"               // for Signal
#include "gui/SwitchComponent.hpp"      // for SwitchComponent
#include "gui/WindowManager.hpp"        // for WindowManager
#include "lincity/init_game.hpp"        // for _CitySettings, new_city, city...
#include "lincity/lintypes.hpp"         // for NUMOF_DAYS_IN_MONTH
#include "lincity/stats.hpp"            // for Stat, Stats
#include "lincity/world.hpp"            // for World
#include "lincity/world_setup.hpp"
#include "main.hpp"                     // for resizeVideo, painter, videoSi...
#include "util/gettextutil.hpp"
#include "config.h"
#include "util/ptrutil.hpp"

using namespace std::placeholders;
using namespace std::string_literals;

extern std::string autoLanguage;

MainMenu::MainMenu(SDL_Window* _window)
    : window(_window)
{
    newWorldSeed = std::random_device{}();
    startuplog::mark("parsing main menu");
    loadMainMenu();
    startuplog::mark("main menu parsed");
    loadNewGameMenu();
    startuplog::mark("new-world controls ready");
    loadLoadGameMenu();
    loadSaveGameMenu();
    loadCreditsMenu();
    loadOptionsMenu();
    switchMenu(mainMenu);
    startuplog::mark("menus ready");
}

MainMenu::~MainMenu()
{
}

void
MainMenu::loadMainMenu() {
  menu = dynamic_unique_cast<Desktop>(loadGUIFile("gui/mainmenu.xml"));
  menuSwitch = dynamic_cast<SwitchComponent *>(
    menu->findComponent("menu-switch"));
  assert(menuSwitch);

  mainMenu = menuSwitch->findComponent("main-menu");
  // connect signals
  Button* quitButton = getButton(*mainMenu, "QuitButton");
  quitButton->clicked.connect(std::bind(&MainMenu::quitButtonClicked, this, _1));
  Button* continueButton = getButton(*mainMenu, "ContinueButton");
  continueButton->clicked.connect(std::bind(&MainMenu::continueButtonClicked, this, _1));
  Button* newGameButton = getButton(*mainMenu, "NewGameButton");
  newGameButton->clicked.connect(std::bind(&MainMenu::newGameButtonClicked, this, _1));
  Button* loadGameButton = getButton(*mainMenu, "LoadButton");
  loadGameButton->clicked.connect(std::bind(&MainMenu::loadGameButtonClicked, this, _1));
  Button* saveGameButton = getButton(*mainMenu, "SaveButton");
  saveGameButton->clicked.connect(std::bind(&MainMenu::saveGameButtonClicked, this, _1));
  Button* creditsButton = getButton(*mainMenu, "CreditsButton");
  creditsButton->clicked.connect(std::bind(&MainMenu::creditsButtonClicked, this, _1));
  Button* optionsButton = getButton(*mainMenu, "OptionsButton");
  optionsButton->clicked.connect(std::bind(&MainMenu::optionsButtonClicked, this, _1));
}

void
MainMenu::updateNewGameMenu() {
  std::filesystem::path scenarioDir = getConfig()->appDataDir.get() / "opening";
  CheckButton *button;

  button = getCheckButton(*newGameMenu, "File0");
  loadFiles.insert_or_assign(button, scenarioDir / "good_times.scn.gz");
  button->setCaptionText(_("Good Times"));

  button = getCheckButton(*newGameMenu, "File1");
  loadFiles.insert_or_assign(button, scenarioDir / "bad_times.scn.gz");
  button->setCaptionText(_("Bad Times"));

  button = getCheckButton(*newGameMenu, "File2");
  loadFiles.insert_or_assign(button, scenarioDir / "extreme_arid.scn.gz");
  button->setCaptionText(_("Extreme Arid"));

  button = getCheckButton(*newGameMenu, "File3");
  loadFiles.insert_or_assign(button, scenarioDir / "extreme_wetland.scn.gz");
  button->setCaptionText(_("Extreme Wetland"));

  button = getCheckButton(*newGameMenu, "File4");
  loadFiles.insert_or_assign(button, scenarioDir / "Beach.scn.gz");
  button->setCaptionText(_("Beach"));

  button = getCheckButton(*newGameMenu, "File5");
  loadFiles.insert_or_assign(button, scenarioDir / "Rocket_98.scn.gz");
  button->setCaptionText(_("Rocket 98"));
}

namespace {
std::string slotName(int slot) { return "Save " + std::to_string(slot); }

// Store names in ASCII so the same saves can be opened by the Windows and Linux builds.
std::string encodeSaveName(const std::string& name) {
  static constexpr char hex[] = "0123456789ABCDEF";
  std::string result;
  for(unsigned char ch : name) {
    if((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
       (ch >= '0' && ch <= '9') || ch == ' ' || ch == '-') {
      result += ch;
    } else {
      result += '%';
      result += hex[ch >> 4];
      result += hex[ch & 15];
    }
  }
  return result;
}

std::string saveCaption(const std::string& filename, int slot) {
  constexpr std::string_view suffix = ".scn.gz";
  if(filename.size() < 7 + suffix.size() || filename.compare(2,5,"City-") != 0 ||
     filename.compare(filename.size()-suffix.size(), suffix.size(), suffix) != 0)
    return slotName(slot) + " (older save)";
  const auto encoded = filename.substr(7, filename.size() - 7 - suffix.size());
  std::string result;
  constexpr std::string_view hex = "0123456789ABCDEF";
  for(size_t i = 0; i < encoded.size(); ++i) {
    if(encoded[i] == '%' && i + 2 < encoded.size()) {
      auto high = hex.find(encoded[i+1]);
      auto low = hex.find(encoded[i+2]);
      if(high != hex.npos && low != hex.npos) {
        result += char(high * 16 + low);
        i += 2;
        continue;
      }
    }
    result += encoded[i];
  }
  return result.empty() ? slotName(slot) : result;
}
}

void MainMenu::updateSaveName() {
  getParagraph(*saveGameMenu, "SaveName")->setText(saveName.empty()
    ? _("Optional name — select a slot and start typing")
    : _("Save name") + std::string("  ") + saveName);
}

void MainMenu::updateLoadSaveMenus() {
  std::array<std::filesystem::file_time_type, 6> fileTimes;
  fileTimes.fill(std::filesystem::file_time_type::min());
  for(int i = 0; i < 6; ++i) {
    const auto id = "File" + std::to_string(i);
    auto* button = getCheckButton(*loadGameMenu, id);
    loadFiles.erase(button);
    button->setCaptionText(slotName(i+1) + " (empty)");
    getCheckButton(*saveGameMenu, id)->setCaptionText(slotName(i+1) + " (empty)");
  }

  const auto dir = getConfig()->userDataDir.get();
  auto* autosave = getCheckButton(*loadGameMenu, "Autosave");
  loadFiles.erase(autosave);
  const auto recovery = dir / "Autosave.scn.gz";
  const bool hasAutosave = std::filesystem::is_regular_file(recovery);
  if(hasAutosave) loadFiles.emplace(autosave, recovery);
  autosave->setCaptionText(hasAutosave ? _("Autosave") : _("Autosave (empty)"));

  for(const auto& entry : std::filesystem::directory_iterator(dir)) {
    const auto filename = entry.path().filename().string();
    if(filename.size() < 5 || filename[0] < '1' || filename[0] > '6' ||
       filename[1] != '_' || filename.compare(filename.size()-3, 3, ".gz") != 0 || !entry.is_regular_file()) continue;
    const int i = filename[0] - '1';
    if(entry.last_write_time() < fileTimes[i]) continue;
    const auto id = "File" + std::to_string(i);
    auto* button = getCheckButton(*loadGameMenu, id);
    loadFiles.insert_or_assign(button, entry.path());
    const auto caption = saveCaption(filename, i+1);
    button->setCaptionText(caption);
    getCheckButton(*saveGameMenu, id)->setCaptionText(caption);
    fileTimes[i] = entry.last_write_time();
  }
}

void
MainMenu::loadNewGameMenu() {
  newGameMenu = menuSwitch->findComponent("newgame-menu");

  // connect signals
  Button* startButton = getButton(*newGameMenu, "StartButton");
  startButton->clicked.connect(std::bind(&MainMenu::newGameStartButtonClicked, this, _1));

  Button* backButton = getButton(*newGameMenu, "BackButton");
  backButton->clicked.connect(std::bind(&MainMenu::newGameBackButtonClicked, this, _1));

  CheckButton *button;
  button = getCheckButton(*newGameMenu,"WithVillage");
  if(getConfig()->startWithVillage.get()) button->check();
  else button->uncheck();
  button->clicked.connect([this](CheckButton*, int) { refreshWorldSetup(); });
  button = getCheckButton(*newGameMenu,"WithoutTrees");
  if(getConfig()->startWithoutTrees.get()) button->check();
  button->clicked.connect([this](CheckButton*, int) { refreshWorldSetup(); });
  getCheckButton(*newGameMenu,"NaturalRelief")->clicked.connect([this](CheckButton*,int){
    newWorldRelief=(newWorldRelief+1)%4;refreshWorldSetup();
  });
  getCheckButton(*newGameMenu,"SupernaturalEvents")->clicked.connect([this](CheckButton*,int){refreshWorldSetup();});
  getCheckButton(*newGameMenu, "MapSizePrev")->clicked.connect(
    [this](CheckButton*, int) { changeNewWorldLen(false); });
  getCheckButton(*newGameMenu, "MapSizeNext")->clicked.connect(
    [this](CheckButton*, int) { changeNewWorldLen(true); });
  auto* seed = getCheckButton(*newGameMenu, "WorldSeed");
  seed->clicked.connect([this](CheckButton*, int) {
    newWorldSeed = std::random_device{}();
    refreshWorldSetup();
  });
  getCheckButton(*newGameMenu, "WorldGoal")->clicked.connect([this](CheckButton*, int) {
    newWorldGoal = (newWorldGoal + 1) % 3;
    refreshWorldSetup();
  });
  for(const auto* name : {"RandomLandscape", "EstuaryArea"}) {
    auto* landscape = getCheckButton(*newGameMenu, name);
    landscape->clicked.connect(std::bind(&MainMenu::doubleClick, this, landscape, [this](){
      newGameStartButtonClicked(nullptr);
    }));
    newGameSelection.registerButton(landscape);
  }
  //button->setCaptionText(_("random empty board"));
  //button->clicked.connect(std::bind(&MainMenu::selectLoadGameButtonClicked, this, _1, _2));

  button = getCheckButton(*newGameMenu, "RiverDelta");
  button->setCaptionText(_("River delta"));
  button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
    [this](){ newGameStartButtonClicked(nullptr); }));
  newGameSelection.registerButton(button);

  button = getCheckButton(*newGameMenu, "DesertArea");
  button->setCaptionText(_("Semi-desert"));
  button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
    [this](){ newGameStartButtonClicked(nullptr); }));
  newGameSelection.registerButton(button);

  button = getCheckButton(*newGameMenu, "TemperateArea");
  button->setCaptionText(_("Temperate"));
  button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
    [this](){ newGameStartButtonClicked(nullptr); }));
  newGameSelection.registerButton(button);

  button = getCheckButton(*newGameMenu, "SwampArea");
  button->setCaptionText(_("Swamp"));
  button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
    [this](){ newGameStartButtonClicked(nullptr); }));
  newGameSelection.registerButton(button);

  button = getCheckButton(*newGameMenu, "BarrenArea");
  button->setCaptionText(_("Barren flatland"));
  button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
    [this](){ newGameStartButtonClicked(nullptr); }));
  newGameSelection.registerButton(button);

  for(const std::string& bName :
    {"File0", "File1", "File2", "File3", "File4", "File5"}
  ) {
    CheckButton *button = getCheckButton(*newGameMenu, bName);
    button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
      [this](){ newGameStartButtonClicked(nullptr); }));
    newGameSelection.registerButton(button);
  }

  // starting scenarios don't change, so we need only do this once
  updateNewGameMenu();
  newGameSelection.selected.connect(
    [this](RadioButtonGroup*, CheckButton*) { refreshWorldSetup(); });
  newGameSelection.select(getCheckButton(*newGameMenu, "RiverDelta"));
  refreshWorldSetup();
}

void MainMenu::refreshWorldSetup() {
  const auto* selection = newGameSelection.getSelection();
  const bool scenario = selection && loadFiles.count(const_cast<CheckButton*>(selection));
  const bool barren = selection && selection->getName() == "BarrenArea";
  if(barren) {
    getCheckButton(*newGameMenu, "WithVillage")->uncheck();
    getCheckButton(*newGameMenu, "WithoutTrees")->check();
  }
  getCheckButton(*newGameMenu, "MapSizePrev")->enable(!scenario);
  getCheckButton(*newGameMenu, "MapSizeNext")->enable(!scenario);
  getCheckButton(*newGameMenu, "WorldSeed")->enable(!scenario);
  getCheckButton(*newGameMenu, "WorldGoal")->enable(!scenario);
  getCheckButton(*newGameMenu, "WorldSeed")->setCaptionText("Seed " + std::to_string(newWorldSeed) + " · Shuffle");
  static constexpr const char* goals[] = {"Sandbox", "Clean grid by year 40", "Export port economy"};
  getCheckButton(*newGameMenu, "WorldGoal")->setCaptionText(goals[newWorldGoal]);
  getCheckButton(*newGameMenu,"NaturalRelief")->enable(!scenario && !barren);
  static constexpr const char* landscapeRelief[]={"Terrain: Flat","Terrain: Rolling hills","Terrain: Mountainous","Terrain: Alpine highlands"};
  getCheckButton(*newGameMenu,"NaturalRelief")->setCaptionText(landscapeRelief[newWorldRelief]);
  getCheckButton(*newGameMenu,"SupernaturalEvents")->enable(!scenario && !barren);
  getCheckButton(*newGameMenu, "WithVillage")->enable(!scenario && !barren);
  getCheckButton(*newGameMenu, "WithoutTrees")->enable(!scenario && !barren);
  getParagraph(*newGameMenu, "MapSizeParagraph")->setText(
    scenario ? "Scenario size" : WorldSetup::label(WorldSetup::boundedSize(getConfig()->worldSize.get())));
  getParagraph(*newGameMenu, "WorldSetupSummary")->setText(scenario
    ? "Scenarios keep their original size, buildings and starting money."
    : barren ? "Flat land. No buildings, roads, trees or rivers. Wells can access groundwater."
    : getCheckButton(*newGameMenu, "WithVillage")->isChecked()
      ? "Starter village with $100,000 to expand."
      : "Empty world: no buildings or roads. Start from scratch with $200,000.");
}

void MainMenu::changeNewWorldLen(bool next) {
  getConfig()->worldSize.session = WorldSetup::nextSize(getConfig()->worldSize.get(), next);
  refreshWorldSetup();
}

void
MainMenu::loadCreditsMenu() {
  creditsMenu = menuSwitch->findComponent("credits-menu");
  auto* pages = dynamic_cast<SwitchComponent*>(creditsMenu->findComponent("CreditsPages"));
  if(!pages) throw std::runtime_error("Missing credits pages");
  getButton(*creditsMenu, "AboutCreditsButton")->clicked.connect([pages](Button*) {
    pages->switchComponent("AboutPage");
  });
  getButton(*creditsMenu, "UpstreamCreditsButton")->clicked.connect([pages](Button*) {
    pages->switchComponent("UpstreamPage");
  });
  Button* backButton = getButton(*creditsMenu, "BackButton");
  backButton->clicked.connect(std::bind(&MainMenu::creditsBackButtonClicked, this, _1));
}

void
MainMenu::updateOptionsMenu() {
  //adjust checkbutton-states
  if(getConfig()->musicEnabled.get()) {
    getCheckButton(*optionsMenu, "BackgroundMusic")->check();
  } else {
    getCheckButton(*optionsMenu, "BackgroundMusic")->uncheck();
  }
  if(getConfig()->soundEnabled.get()) {
    getCheckButton(*optionsMenu, "SoundFX")->check();
  } else {
    getCheckButton(*optionsMenu, "SoundFX")->uncheck();
  }
  if(getConfig()->useFullScreen.get()) {
    getCheckButton(*optionsMenu, "Fullscreen")->check();
  } else {
    getCheckButton(*optionsMenu, "Fullscreen")->uncheck();
  }
  //current background track
  getButton(*optionsMenu,"Soundtrack")->setCaptionText(
    getConfig()->musicTheme.get()=="classic" ? "Soundtrack: Classic" : "Soundtrack: Default");
  musicParagraph = getParagraph( *optionsMenu, "musicParagraph");
  musicParagraph->setText(getSound()->isAudioOpen()?getSound()->currentTrack.title:"Audio unavailable on this device");


  int width = 0, height = 0;
  SDL_GetWindowSize(window, &width, &height);

  std::stringstream mode;
  if(getConfig()->useFullScreen.get()) {
    mode << "fullscreen";
  } else {
    mode << width << "x" << height;
  }
  getParagraph(*optionsMenu, "resolutionParagraph")->setText(mode.str());
  mode.str("");
  mode << getConfig()->worldSize.get();
  getParagraph( *optionsMenu, "WorldLenParagraph")->setText(mode.str());

#if ENABLE_NLS
  languageParagraph = getParagraph(*optionsMenu, "languageParagraph");
  currentLanguage = getConfig()->language.get();
  languageParagraph->setText(getConfig()->language.get());
  languages.clear();
  for(const auto& ent : std::filesystem::directory_iterator(
    getConfig()->appDataDir.get() / "locale")
  ) {
    if(!std::filesystem::exists(
      ent.path() / "LC_MESSAGES" / (PACKAGE_NAME + ".mo"s))
    ) continue;
    std::string lang = ent.path().filename().generic_string();
    languages.insert(lang);
#ifdef DEBUG
    std::cerr << "debug: detected available locale: " << lang << std::endl;
#endif
  }
  languages.insert("autodetect");
  languages.insert("en"); // English is the default when no translation is used
#endif
}

void
MainMenu::loadOptionsMenu() {
  optionsMenu = menuSwitch->findComponent("options-menu");
  CheckButton* currentCheckButton = getCheckButton(*optionsMenu, "BackgroundMusic");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "SoundFX");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "Fullscreen");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "MusicVolumePlus");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "MusicVolumeMinus");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "FXVolumePlus");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "FXVolumeMinus");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "TrackPrev");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "TrackNext");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "ResolutionPrev");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "ResolutionNext");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "WorldLenPrev");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "WorldLenNext");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
#if ENABLE_NLS
  currentCheckButton = getCheckButton(*optionsMenu, "LanguagePrev");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  currentCheckButton = getCheckButton(*optionsMenu, "LanguageNext");
  currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
#endif
  // currentCheckButton = getCheckButton(*optionsMenu, "BinaryMode");
  // currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));
  // currentCheckButton = getCheckButton(*optionsMenu, "SeedMode");
  // currentCheckButton->clicked.connect(std::bind(&MainMenu::optionsMenuButtonClicked, this, _1, _2));

  getButton(*optionsMenu,"Soundtrack")->clicked.connect([this](Button* button) {
    const bool classic=getConfig()->musicTheme.get()!="classic";
    if(!getSound()->selectMusicTheme(classic ? "classic" : "default")) {
      musicParagraph->setText("Could not load soundtrack. Check music files.");
      return;
    }
    button->setCaptionText(classic ? "Soundtrack: Classic" : "Soundtrack: Default");
    musicParagraph->setText(getSound()->isAudioOpen() ? getSound()->currentTrack.title : "Audio unavailable on this device");
  });
  Button* currentButton = getButton(*optionsMenu, "BackButton");
  currentButton->clicked.connect(std::bind(&MainMenu::optionsBackButtonClicked, this, _1));
}

void
MainMenu::loadLoadGameMenu() {
  loadGameMenu = menuSwitch->findComponent("loadgame-menu");

  // connect signals
  Button* loadButton = getButton(*loadGameMenu, "LoadButton");
  loadButton->clicked.connect(std::bind(&MainMenu::loadGameLoadButtonClicked, this, _1));
  Button* backButton = getButton(*loadGameMenu, "BackButton");
  backButton->clicked.connect(std::bind(&MainMenu::loadGameBackButtonClicked, this, _1));

  for(const std::string& bName :
    {"File0", "File1", "File2", "File3", "File4", "File5", "Autosave"}
  ) {
    CheckButton *button = getCheckButton(*loadGameMenu, bName);
    button->clicked.connect(std::bind(&MainMenu::doubleClick, this, _1,
      [this](){ loadGameLoadButtonClicked(nullptr); }));
    loadGameSelection.registerButton(button);
  }
}

void
MainMenu::loadSaveGameMenu() {
  saveGameMenu = menuSwitch->findComponent("savegame-menu");

  // connect signals
  Button* saveButton = getButton(*saveGameMenu, "SaveButton");
  saveButton->clicked.connect(std::bind(&MainMenu::loadGameSaveButtonClicked, this, _1));
  Button* backButton = getButton(*saveGameMenu, "BackButton");
  backButton->clicked.connect(std::bind(&MainMenu::loadGameBackButtonClicked, this, _1));

  for(const std::string& bName :
    {"File0", "File1", "File2", "File3", "File4", "File5"}
  ) {
    CheckButton *button = getCheckButton(*saveGameMenu, bName);
    saveGameSelection.registerButton(button);
  }
}

void
MainMenu::switchMenu(Component *newMenu) {
  if(menuSwitch->getActiveComponent() == saveGameMenu && newMenu != saveGameMenu)
    SDL_StopTextInput(window);
  if(newMenu == newGameMenu) {
    // updateNewGameMenu();
  }
  else if(newMenu == loadGameMenu) {
    updateLoadSaveMenus();
  }
  else if(newMenu == saveGameMenu) {
    saveName.clear();
    updateSaveName();
    updateLoadSaveMenus();
    SDL_StartTextInput(window);
  }
  else if(newMenu == optionsMenu) {
    updateOptionsMenu();
  }
  menuSwitch->switchComponent(newMenu->getName());
}

void
MainMenu::doubleClick(Component *button, std::function<void()> action) {
  Uint32 now = SDL_GetTicks();
  if(button == doubleClickButton && now - doubleClickTick < doubleClickTime) {
    doubleClickButton = nullptr;
    action();
  } else {
    doubleClickTick = now;
    doubleClickButton = button;
  }
}

void MainMenu::optionsMenuButtonClicked(CheckButton* button, int) {
    std::string buttonName = button->getName();
    if(buttonName == "BackgroundMusic") {
      getSound()->playSound("Click");
      getSound()->enableMusic(!getConfig()->musicEnabled.get());
      getConfig()->musicEnabled.sessionToConfig();
    } else if(buttonName == "MusicVolumePlus") {
      int volume = getConfig()->musicVolume.get();
      if(volume < 100) {
        if((volume += 5) > 100)
          volume = 100;
        getSound()->setMusicVolume(volume);
        getSound()->playSound("Click");
      }
      getConfig()->musicVolume.sessionToConfig();
    } else if(buttonName == "MusicVolumeMinus") {
      int volume = getConfig()->musicVolume.get();
      if(volume > 0) {
        if((volume -= 5) < 0)
          volume = 0;
        getSound()->setMusicVolume(volume);
        getSound()->playSound("Click");
      }
      getConfig()->musicVolume.sessionToConfig();
    } else if(buttonName == "SoundFX") {
      getConfig()->soundEnabled.session = !getConfig()->soundEnabled.get();
      getSound()->playSound("Click");
      getConfig()->soundEnabled.sessionToConfig();
    } else if(buttonName == "FXVolumePlus") {
      int volume = getConfig()->soundVolume.get();
      if(volume < 100) {
        if((volume += 5) > 100)
          volume = 100;
        getSound()->setSoundVolume(volume);
        getSound()->playSound("Click");
      }
      getConfig()->soundVolume.sessionToConfig();
    } else if(buttonName == "FXVolumeMinus") {
      int volume = getConfig()->soundVolume.get();
      if(volume > 0) {
        if((volume -= 5) < 0)
          volume = 0;
        getSound()->setSoundVolume(volume);
        getSound()->playSound("Click");
      }
      getConfig()->soundVolume.sessionToConfig();
    } else if(buttonName == "ResolutionPrev") {
      changeResolution(false);
      getConfig()->videoX.sessionToConfig();
      getConfig()->videoY.sessionToConfig();
    } else if(buttonName == "ResolutionNext") {
      changeResolution(true);
      getConfig()->videoX.sessionToConfig();
      getConfig()->videoY.sessionToConfig();
    } else if(buttonName == "WorldLenPrev") {
      changeWorldLen(false);
      getConfig()->worldSize.sessionToConfig();
    } else if(buttonName == "WorldLenNext") {
      changeWorldLen(true);
      getConfig()->worldSize.sessionToConfig();
#if ENABLE_NLS
    } else if(buttonName == "LanguagePrev") {
      changeLanguage(false);
      getConfig()->language.sessionToConfig();
    } else if(buttonName == "LanguageNext") {
      changeLanguage(true);
      getConfig()->language.sessionToConfig();
#endif
    } else if(buttonName == "Fullscreen") {
        getSound()->playSound("Click");
        getConfig()->useFullScreen.session = !getConfig()->useFullScreen.get();
        getConfig()->useFullScreen.sessionToConfig();
        getConfig()->save();
        resizeVideo(
          getConfig()->videoX.get(),
          getConfig()->videoY.get(),
          getConfig()->useFullScreen.get()
        );
        // switching to/from fullscreen may change the window size
        // that will be handled by a SDL_WINDOWEVENT_SIZE_CHANGED
    } else if(buttonName == "TrackPrev") {
        changeTrack(false);
    } else if(buttonName == "TrackNext") {
        changeTrack(true);
    } else {
        std::cerr << "MainMenu::optionsMenuButtonClicked " << buttonName << " unknown Button!\n";
    }
}

/** Changes the displayed resolution in the options menu.
This does not actually change the resolution. initVideo has to be called to do this.
@param next if true change to the next resolution in the list; otherwise change to the previous one
@todo sort modes before in ascending order and remove unsupported modes like 640x480
*/
void MainMenu::changeResolution(bool next) {
    if(getConfig()->useFullScreen.get()) {
        /* Resolution changes have no effect in desktop fullscreen mode */
        return;
    }

    // Create a list of candidate resolutions, including a few fallbacks in
    // case the window system doesn't provide any
    std::vector<std::pair<int, int>> resolutions;
    resolutions.push_back(std::pair<int, int>(800,600));
    resolutions.push_back(std::pair<int, int>(1024,768));
    resolutions.push_back(std::pair<int, int>(1280,1024));

    int display = SDL_GetDisplayForWindow(window);
    int nmodes;
    SDL_DisplayMode **modes = SDL_GetFullscreenDisplayModes(display, &nmodes);
    for (int i = 0; i < nmodes; ++i) {
        const SDL_DisplayMode *mode = modes[i];
        bool in_list = false;
        for (size_t j = 0; j < resolutions.size(); j++) {
            if (resolutions[j].first == mode->w && resolutions[j].second == mode->h) {
                in_list = true;
                break;
            }
        }
        if (!in_list) {
            resolutions.push_back(std::pair<int, int>(mode->w, mode->h));
        }
    }
    std::sort(resolutions.begin(), resolutions.end());

    const int width = getConfig()->videoX.get();
    const int height = getConfig()->videoY.get();
    int closest_mode = 0;
    int min_cost = 1000000000;
    for (size_t i = 0; i < resolutions.size(); ++i) {
        int cost = 2 * abs(resolutions[i].first - width) + abs(resolutions[i].second - height);
        if (cost < min_cost) {
            closest_mode = int(i);
            min_cost = cost;
        }
    }

    std::string currentMode = getParagraph( *optionsMenu, "resolutionParagraph")->getText();

    std::stringstream mode;
    mode.str("");
    mode << resolutions[closest_mode].first << "x" << resolutions[closest_mode].second;

    int new_mode = closest_mode + (next ? 1 : -1);
    /* Wrap around */
    if (new_mode < 0) {
        new_mode = int(resolutions.size()) - 1;
    } else if (new_mode >= int(resolutions.size())) {
        new_mode = 0;
    }

    mode.str("");
    mode << resolutions[new_mode].first << "x" << resolutions[new_mode].second;

    getSound()->playSound("Click");
    getParagraph( *optionsMenu, "resolutionParagraph")->setText(mode.str());
    getConfig()->videoX.session = resolutions[new_mode].first;
    getConfig()->videoY.session = resolutions[new_mode].second;
}

void
MainMenu::changeWorldLen(bool next) {
  getConfig()->worldSize.session = WorldSetup::nextSize(getConfig()->worldSize.get(), next);
  getParagraph(*optionsMenu, "WorldLenParagraph")->setText(
    std::to_string(getConfig()->worldSize.get()));
}

void
MainMenu::changeTrack( bool next)
{
    if(next){
        getSound()->playSound("Click");
        getSound()->changeTrack(NEXT_TRACK);

    } else {
        getSound()->playSound("Click");
        getSound()->changeTrack(PREV_TRACK);
    }
    musicParagraph->setText(getSound()->isAudioOpen()?getSound()->currentTrack.title:"Audio unavailable on this device");
}

#if ENABLE_NLS
void
MainMenu::changeLanguage(bool next) {
  std::set<std::string>::iterator i =
    languages.find(getConfig()->language.get());
  if(next) { // next language in set
    i++;
    if(i == languages.end()) {
      i = languages.begin();
    }
  } else { // previous
    if(i == languages.begin()) {
      i = languages.end();
    }
    i--;
  }

  std::string newLang = *i;
  languageParagraph->setText(newLang);
  getConfig()->language.session = newLang;
  setLang(newLang);
  getSound()->playSound("Click");
}
#endif

void
MainMenu::quitButtonClicked(Button *) {
  getSound()->playSound( "Click" );
  state = State::QUIT;
}

void
MainMenu::creditsButtonClicked(Button* ) {
  getSound()->playSound("Click");
  auto* pages = dynamic_cast<SwitchComponent*>(creditsMenu->findComponent("CreditsPages"));
  if(pages) pages->switchComponent("AboutPage");
  switchMenu(creditsMenu);
}

void
MainMenu::optionsButtonClicked(Button* ) {
  getSound()->playSound("Click");
  switchMenu(optionsMenu);
}

void
MainMenu::continueButtonClicked(Button* ) {
  startuplog::mark("Continue selected");
  getSound()->playSound( "Click" );
  state = State::GAME;

  if(!game) {
    std::unique_ptr<World> world;
    std::filesystem::path file =
      getConfig()->userDataDir.get() / "9_currentGameNG.scn.gz";
    const auto autosave = file.parent_path() / "Autosave.scn.gz";
    if(std::filesystem::exists(autosave) && (!std::filesystem::exists(file) ||
      std::filesystem::last_write_time(autosave) > std::filesystem::last_write_time(file)))
      file = autosave;
    if(std::filesystem::exists(file)) {
      startuplog::mark("loading saved city");
      world = loadCityNG(file);
      const auto resume = autosave.parent_path() / "9_currentGameNG.scn.gz";
      if(!world && file == autosave && std::filesystem::exists(resume))
        world = loadCityNG(resume);
    }
    else {
      city_settings city;
      city.with_village  = getConfig()->startWithVillage.get();
      city.without_trees = getConfig()->startWithoutTrees.get();

      //by default create a new City
      startuplog::mark("generating starter city");
      world = new_city(&city, getConfig()->worldSize.get());
    }

    if(world) {
      ensureGame();
      game->setWorld(std::move(world));
    }
    else {
      state = State::MENU;
    }
  }
}

void
MainMenu::newGameButtonClicked(Button* ) {
  getSound()->playSound("Click");
  refreshWorldSetup();
  switchMenu(newGameMenu);
}

void
MainMenu::loadGameButtonClicked(Button* ) {
  getSound()->playSound("Click");
  switchMenu(loadGameMenu);
}

void
MainMenu::saveGameButtonClicked(Button* ) {
  getSound()->playSound( "Click" );
  if(game) {
    switchMenu(saveGameMenu);
  }
}

void
MainMenu::creditsBackButtonClicked(Button* ) {
  getSound()->playSound("Click");
  switchMenu(mainMenu);
}

void
MainMenu::optionsBackButtonClicked(Button *) {
  getSound()->playSound("Click");
  getConfig()->save();
  int width = 0, height = 0;
  SDL_GetWindowSize(window, &width, &height);
  if(getConfig()->videoX.get() != width
    || getConfig()->videoY.get() != height
  ) {
    resizeVideo(getConfig()->videoX.get(), getConfig()->videoY.get(),
      getConfig()->useFullScreen.get());
  }
#if ENABLE_NLS
  else if(currentLanguage != getConfig()->language.get())
  {
    // TODO: re-parse GUI to update translatable text
    DialogBuilder()
      .titleText(_("Warning"))
      .messageAddTextBold(_("Restart Required"))
      .messageAddText(_("Changing the language requires restarting City Evolution"
        " for changes to take full effect."))
      .imageFile("images/gui/dialogs/warning.png")
      .buttonSet(DialogBuilder::ButtonSet::OK)
      .build();
  }
#endif
  gotoMainMenu();
}

/**
 * Either create selected random terrain or load a scenario.
**/
void
MainMenu::newGameStartButtonClicked(Button *) {
  CheckButton *sel = newGameSelection.getSelection();
  if(!sel) return;

  startuplog::mark("new city selected");
  getSound()->playSound("Click");

  std::unique_ptr<World> world;
  auto fileIt = loadFiles.find(sel);
  if(fileIt == loadFiles.end()) {
    const std::string& bName = sel->getName();
    city_settings settings;
    settings.with_village =
      getCheckButton(*newGameMenu, "WithVillage")->isChecked();
    settings.without_trees =
      getCheckButton(*newGameMenu, "WithoutTrees")->isChecked();
    settings.natural_relief = newWorldRelief!=0;
    settings.relief_level=std::max(1,newWorldRelief);
    settings.supernatural = getCheckButton(*newGameMenu,"SupernaturalEvents")->isChecked();
    settings.terrain_seed = newWorldSeed;
    getConfig()->worldSize.session = WorldSetup::boundedSize(getConfig()->worldSize.get());
    getConfig()->worldSize.config = getConfig()->worldSize.get();
    getConfig()->startWithVillage.config = settings.with_village;
    getConfig()->startWithoutTrees.config = settings.without_trees;
    getConfig()->save();
    startuplog::mark("generating selected landscape");
    seedWorldGeneration(newWorldSeed);
    if(bName == "RandomLandscape") {
      using Generator = std::unique_ptr<World>(*)(city_settings*, int);
      static constexpr Generator generators[] = {new_city, new_temperate_city, new_desert_city, new_swamp_city, new_estuary_city};
      world = generators[newWorldSeed % std::size(generators)](&settings, getConfig()->worldSize.get());
    } else if(bName == "EstuaryArea") {
      world = new_estuary_city(&settings, getConfig()->worldSize.get());
    } else if(bName == "BarrenArea") {
      world = new_barren_city(getConfig()->worldSize.get());
    } else if(bName == "RiverDelta") {
      world = new_city(&settings, getConfig()->worldSize.get());
    } else if(bName == "DesertArea") {
      world = new_desert_city(&settings, getConfig()->worldSize.get());
    } else if(bName == "TemperateArea") {
      world = new_temperate_city(&settings, getConfig()->worldSize.get());
    } else if(bName == "SwampArea") {
      world = new_swamp_city(&settings, getConfig()->worldSize.get());
    }
    assert(world);
    if(world) {
      world->evolution.regionalEventSeed = newWorldSeed ? newWorldSeed : 1;
      world->evolution.seedWeather(newWorldSeed);
      world->evolution.scenarioGoal = newWorldGoal;
      world->evolution.scenarioStart = world->total_time;
    }
  }
  else {
    startuplog::mark("loading scenario");
    world = loadCityNG(fileIt->second);
  }

  startuplog::mark("new world preparation finished");
  if(world) {
    ensureGame();
    game->setWorld(std::move(world));
    state = State::GAME;
  }
}

void
MainMenu::newGameBackButtonClicked(Button* ) {
  getSound()->playSound("Click");
  switchMenu(mainMenu);
}

void
MainMenu::loadGameBackButtonClicked(Button* ) {
  getSound()->playSound("Click");
  switchMenu(mainMenu);
}

void
MainMenu::gotoMainMenu() {
  switchMenu(mainMenu);
}

void
MainMenu::loadGameLoadButtonClicked(Button *) {
  CheckButton *sel = loadGameSelection.getSelection();
  if(!sel) return;
  auto fileIt = loadFiles.find(sel);
  if(fileIt == loadFiles.end()) return; // empty slot selected
  getSound()->playSound("Click");
  startuplog::mark("loading selected saved city");
  if(std::unique_ptr<World> world = loadCityNG(fileIt->second)) {
    startuplog::mark("selected saved city loaded");
    ensureGame();
    game->setWorld(std::move(world));
    state = State::GAME;
  }
}

void
MainMenu::loadGameSaveButtonClicked(Button *) {
  static const std::array<std::string, 6> buttonNames = {
    "File0", "File1", "File2", "File3", "File4", "File5"
  };

  CheckButton *sel = saveGameSelection.getSelection();
  if(!sel) return;

  const auto slot = std::find(buttonNames.begin(), buttonNames.end(), sel->getName());
  if(slot == buttonNames.end() || !game) {
    std::cerr << "warning: invalid save slot or no active game" << std::endl;
    return;
  }
  const auto i = slot - buttonNames.begin();
  World& world = game->getWorld();

  getSound()->playSound( "Click" );

  const auto first = saveName.find_first_not_of(' ');
  const auto name = first == std::string::npos ? slotName(i+1)
    : saveName.substr(first, saveName.find_last_not_of(' ') - first + 1);
  const auto dir = getConfig()->userDataDir.get();
  const auto filename = dir / (std::to_string(i+1) + "_City-" + encodeSaveName(name) + ".scn.gz");
  const auto previous = loadFiles.find(getCheckButton(*loadGameMenu, buttonNames[i]));
  if(!saveCityNG(world, filename)) {
    getParagraph(*saveGameMenu, "SaveName")->setText(_("Could not save. Check that the save folder is writable."));
    return;
  }
  if(previous != loadFiles.end() && previous->second != filename) {
    std::error_code error;
    std::filesystem::remove(previous->second, error);
  }
  gotoMainMenu();
}

void
MainMenu::run() {
    DialogBuilder::setDefaultWindowManager(dynamic_cast<WindowManager *>(
      menu->findComponent("windowManager")));

    {
      int width, height;
      SDL_GetWindowSize(window, &width, &height);
      {auto ui=resizeUserInterface();menu->resize(ui.width,ui.height);}
    }
    int frame = 0;
    Uint32 next_gui = 0, next_fps = 0;
    __attribute__((unused))
    Uint32 prev_gui = 0, prev_fps = 0;
    Uint32 next_task;
    Uint32 tick = 0;
    state = State::MENU;
    while(state == State::MENU) {
        getSound()->update();
        next_task = std::min({next_gui, next_fps});
        while(true) {
            SDL_Event event;
            int event_timeout = next_task - SDL_GetTicks();
            if(event_timeout < 0) event_timeout = 0;
            int status = SDL_WaitEventTimeout(&event, event_timeout);
            if(!status) break; // timed out

            mapUserInterfaceEvent(event);
            switch(event.type) {
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                    videoSizeChanged(event.window.data1, event.window.data2);
                    {auto ui=resizeUserInterface();menu->resize(ui.width,ui.height);}
                    int windowWidth=0,windowHeight=0;SDL_GetWindowSize(window,&windowWidth,&windowHeight);
                    getConfig()->videoX.session = windowWidth;
                    getConfig()->videoY.session = windowHeight;
                    getConfig()->videoX.sessionToConfig();
                    getConfig()->videoY.sessionToConfig();

                    if(menuSwitch->getActiveComponent() == optionsMenu) {
                        std::stringstream mode;
                        mode.str("");
                        if (getConfig()->useFullScreen.get()) {
                            mode << "fullscreen";
                        } else {
                            mode << event.window.data1 << "x" << event.window.data2;
                        }
                        getParagraph( *optionsMenu, "resolutionParagraph")->setText(mode.str());
                    }
                    break;
                }
                case SDL_EVENT_TEXT_INPUT:
                    if(menuSwitch->getActiveComponent() == saveGameMenu) {
                      const std::string input = event.text.text;
                      if(saveName.size() + input.size() <= 48) saveName += input;
                      updateSaveName();
                    }
                    break;
                case SDL_EVENT_KEY_DOWN:
                    if(menuSwitch->getActiveComponent() == saveGameMenu) {
                      if(event.key.key == SDLK_BACKSPACE && !saveName.empty()) {
                        size_t start = saveName.size() - 1;
                        while(start && (static_cast<unsigned char>(saveName[start]) & 0xc0) == 0x80) --start;
                        saveName.resize(start);
                        updateSaveName();
                      } else if(event.key.key == SDLK_RETURN || event.key.key == SDLK_KP_ENTER) {
                        loadGameSaveButtonClicked(nullptr);
                      }
                      break;
                    }
                    { Event gui_event(event); menu->event(gui_event); }
                    break;
                case SDL_EVENT_MOUSE_MOTION:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_WHEEL:{
                    Event gui_event(event);
                    menu->event(gui_event);
                    break;
                }
                case SDL_EVENT_KEY_UP: {
                    if(menuSwitch->getActiveComponent() == saveGameMenu) {
                      if(event.key.key == SDLK_ESCAPE) gotoMainMenu();
                      break;
                    }
                    Event gui_event(event);
                    //In menu ESC as well as ^c exits the game.
                    //might come in handy if video-mode is not working as expected.
                    if( ( gui_event.key == SDLK_ESCAPE ) ||
                        ( gui_event.key == SDLK_C && ( gui_event.mod & SDL_KMOD_CTRL) ) ){
                        state = State::QUIT;
                        break;
                    }
                    menu->event(gui_event);
                    break;
                }
                case SDL_EVENT_QUIT:
                    state = State::QUIT;
                    break;
                default:
                    break;
            }

            if(menu->needsRedraw())
              next_task = tick;
        }

        tick = SDL_GetTicks();
        frame++;

        if(tick >= next_gui) { // gui update
            // fire update event
            menu->event(Event((tick - prev_gui) / 1000.0f));

            next_gui = tick + 1000/10; // 10 FPS
            prev_gui = tick;
        }

        if(tick >= next_fps) {
#ifdef DEBUG_FPS
            printf("MainMenu FPS: %d.\n", (frame*1000) / (tick - prev_fps));
#endif
            frame = 0;
            next_fps = tick + 1000;
            prev_fps = tick;
        }

        if(menu->needsRedraw()) {
            menu->draw(*painter);
            painter->updateScreen();
            static bool firstFrame = true;
            if(firstFrame) {
              firstFrame = false;
              startuplog::mark("main menu on screen");
              startTilePreload();
            }
        }

        if(state == State::GAME) {
          startuplog::mark("starting game");
          launchGame();
        }
    }
}

#ifdef CE_UI_SCREENSHOTS
void MainMenu::captureUi(const std::filesystem::path& directory) {
  std::filesystem::create_directories(directory);
  newWorldSeed = 275930;
  newWorldGoal = 1;
  newGameSelection.select(getCheckButton(*newGameMenu, "EstuaryArea"));
  refreshWorldSetup();
  switchMenu(newGameMenu);
  const auto ui = resizeUserInterface();
  menu->resize(ui.width,ui.height);
  menu->draw(*painter);
  if(getCheckButton(*newGameMenu,"WithVillage")->isChecked() &&
     getParagraph(*newGameMenu,"WorldSetupSummary")->getText().find("$100,000")==std::string::npos)
    throw std::runtime_error("Starter village budget missing from New world");
  saveUiScreenshot(directory / "new-world.png");
  auto* reliefButton=getCheckButton(*newGameMenu,"NaturalRelief");
  const int beforeRelief=newWorldRelief;
  for(int i=1;i<=4;++i) {
    auto pos=reliefButton->relative2Global(reliefButton->getSize()/2);
    for(auto type:{SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event event{};event.type=type;event.button.button=SDL_BUTTON_LEFT;
      event.button.x=pos.x;event.button.y=pos.y;menu->event(Event(event));
    }
    if(newWorldRelief!=(beforeRelief+i)%4)
      throw std::runtime_error("Terrain selector did not cycle");
  }
  for(const auto* name:{"SupernaturalEvents"}) {
    auto* checkbox=getCheckButton(*newGameMenu,name);
    const bool before=checkbox->isChecked();
    auto pos=checkbox->relative2Global(checkbox->getSize()/2);
    for(auto type:{SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event event{};
      event.type=type;
      event.button.button=SDL_BUTTON_LEFT;
      event.button.x=pos.x; event.button.y=pos.y;
      menu->event(Event(event));
    }
    if(checkbox->isChecked()==before)
      throw std::runtime_error(std::string(name)+" did not register a click");
    if(before) checkbox->check(); else checkbox->uncheck();
  }

  switchMenu(optionsMenu);
  menu->draw(*painter);
  saveUiScreenshot(directory / "options.png");
  auto* theme=getButton(*optionsMenu,"Soundtrack");
  const auto firstTheme=getConfig()->musicTheme.get();
  const bool enabled=getConfig()->musicEnabled.get();
  for(int round=0;round<2;++round) {
    auto pos=theme->relative2Global(theme->getSize()/2);
    for(auto type:{SDL_EVENT_MOUSE_BUTTON_DOWN,SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event event{};
      event.type=type;
      event.button.button=SDL_BUTTON_LEFT;
      event.button.x=pos.x;
      event.button.y=pos.y;
      menu->event(Event(event));
    }
    if((getConfig()->musicTheme.get()==firstTheme)!=(round==1) || getConfig()->musicEnabled.get()!=enabled)
      throw std::runtime_error("Soundtrack toggle or mute state failed");
    menu->draw(*painter);
    if(!round) saveUiScreenshot(directory / "options-classic.png");
  }
  // Exercise the new project credit page and legacy acknowledgments as live controls.
  creditsButtonClicked(nullptr);
  menu->draw(*painter);
  saveUiScreenshot(directory / "about-city-evolution.png");
  auto* creditPages = dynamic_cast<SwitchComponent*>(creditsMenu->findComponent("CreditsPages"));
  if(!creditPages || !creditPages->getActiveComponent() ||
     creditPages->getActiveComponent()->getName() != "AboutPage")
    throw std::runtime_error("City Evolution credits did not open");
  auto clickCreditButton = [&](const char* name) {
    auto* button = getButton(*creditsMenu, name);
    const auto position = button->relative2Global(button->getSize()/2);
    for(auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event event{};
      event.type=type;
      event.button.button=SDL_BUTTON_LEFT;
      event.button.x=position.x;
      event.button.y=position.y;
      menu->event(Event(event));
    }
  };
  clickCreditButton("UpstreamCreditsButton");
  if(!creditPages->getActiveComponent() || creditPages->getActiveComponent()->getName() != "UpstreamPage")
    throw std::runtime_error("Upstream credits tab did not open");
  menu->draw(*painter);
  saveUiScreenshot(directory / "upstream-credits.png");
  clickCreditButton("AboutCreditsButton");
  if(!creditPages->getActiveComponent() || creditPages->getActiveComponent()->getName() != "AboutPage")
    throw std::runtime_error("City Evolution credits tab did not reopen");
  clickCreditButton("BackButton");
  switchMenu(optionsMenu);
  const auto clickArrowRim = [&](Component& page, const char* button, const char* label) {
    auto* arrow=getCheckButton(page,button);
    const auto position=arrow->relative2Global(arrow->getSize()/2 + Vector2(19,0));
    const auto before=getParagraph(page,label)->getText();
    for(auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event event{};
      event.type=type;
      event.button.button=SDL_BUTTON_LEFT;
      event.button.x=position.x;
      event.button.y=position.y;
      menu->event(Event(event));
    }
    if(getParagraph(page,label)->getText()==before)
      throw std::runtime_error(std::string(button) + " did not register a click away from the glyph");
  };
  clickArrowRim(*optionsMenu,"WorldLenNext","WorldLenParagraph");
  switchMenu(newGameMenu);
  refreshWorldSetup();
  clickArrowRim(*newGameMenu,"MapSizePrev","MapSizeParagraph");
  clickArrowRim(*newGameMenu,"MapSizeNext","MapSizeParagraph");

  auto fixture = new_barren_city(50);
  fixture->total_money = 5000000;
  fixture->tech_level = MAX_TECH_LEVEL;
  fixture->evolution.scenarioGoal = 1;
  ensureGame();
  game->setWorld(std::move(fixture));
  game->captureUi(directory);
}
#endif

void MainMenu::startTilePreload() {
  if(!game && !tilePreload)
    tilePreload = std::make_unique<TileImageLoader>(getConfig()->appDataDir.get() / "images" / "tiles");
}

void MainMenu::ensureGame() {
  if(game) return;
  startTilePreload();
  game = std::make_unique<Game>(window);
  game->getGameView().useTilePreload(std::move(tilePreload));
}

void
MainMenu::launchGame() {
  assert(game);
  game->run();
  state = State::MENU;
  switchMenu(mainMenu);
  DialogBuilder::setDefaultWindowManager(dynamic_cast<WindowManager *>(
    menu->findComponent("windowManager")));
}

/** @file lincity-ng/MainMenu.cpp */
