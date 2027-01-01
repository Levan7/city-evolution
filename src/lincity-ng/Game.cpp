/* ---------------------------------------------------------------------- *
 * src/lincity-ng/Game.cpp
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

#include <numeric>
#include "Game.hpp"
#include "StartupLog.hpp"
#include "lincity/modules/civic_buildings.hpp"

#include <SDL3/SDL.h>                       // for SDL_KeyCode, Uint32, SDL_...
#include <assert.h>                         // for assert
#include <fmt/format.h>                     // for format, native_formatter:...
#include <stddef.h>                         // for NULL
#include <algorithm>                        // for min
#include <filesystem>                       // for path, operator/, director...
#include <functional>                       // for function, bind, _1
#include <initializer_list>                 // for initializer_list
#include <iostream>                         // for basic_ostream, operator<<
#include <list>                             // for list
#include <optional>                         // for optional
#include <stdexcept>                        // for runtime_error
#include <typeinfo>                         // for type_info
#include <utility>                          // for move

#include "ButtonPanel.hpp"                  // for ButtonPanel
#include "Config.hpp"                       // for getConfig, Config
#include "Dialog.hpp"                       // for Dialog, closeAllDialogs
#include "EconomyGraph.hpp"                 // for EconomyGraph
#include "GameView.hpp"                     // for GameView
#include "HelpWindow.hpp"                   // for HelpWindow
#include "MainLincity.hpp"                  // for saveCityNG, loadCityNG
#include "MiniMap.hpp"                      // for MiniMap
#include "Mps.hpp"                          // for MpsMap, MpsFinance
#include "PBar.hpp"                         // for LCPBar
#include "Sound.hpp"                        // for getSound, Sound
#include "TimerInterface.hpp"               // for get_real_time_with
#include "Util.hpp"                         // for getButton
#include "gui/Button.hpp"                   // for Button
#include "gui/CheckButton.hpp"
#include "gui/Component.hpp"                // for Component
#include "gui/ComponentLoader.hpp"          // for loadGUIFile
#include "gui/Desktop.hpp"                  // for Desktop
#include "gui/DialogBuilder.hpp"            // for DialogBuilder
#include "gui/Event.hpp"                    // for Event
#include "gui/Painter.hpp"                  // for Painter
#include "gui/Signal.hpp"                   // for Signal
#include "gui/SwitchComponent.hpp"
#include "gui/Window.hpp"
#include "gui/Paragraph.hpp"
#include "gui/WindowManager.hpp"            // for WindowManager
#include "lincity/MapPoint.hpp"             // for MapPoint, operator<<
#include "lincity/groups.hpp"               // for GROUP_MARKET, GROUP_MONUMENT
#include "lincity/lin-city.hpp"             // for MAX_TECH_LEVEL, ANIMATE_D...
#include "lincity/lintypes.hpp"             // for ConstructionGroup, Constr...
#include "lincity/messages.hpp"             // for dynamic_message_cast, Mes...
#include "lincity/modules/all_modules.hpp"  // for RocketPad, ParklandConstr...
#include "lincity/world.hpp"
#include "lincity/modules/river_industries.hpp"                // for World, Map, MapTile
#include "main.hpp"                         // for painter, videoSizeChanged
#include "util/gettextutil.hpp"             // for _
#include "util/ptrutil.hpp"                 // for dynamic_unique_cast

using namespace std::placeholders;

Game::Game(SDL_Window *window) : window(window) {
  loadGui();
  startuplog::mark("city interface ready");
}

Game::~Game() = default;

void Game::showHelpWindow( std::string topic ){
    helpWindow->showTopic( topic );
}

void Game::backToMainMenu(){
    closeAllDialogs();
    if(!saveCityNG(*world, getConfig()->userDataDir.get() / "9_currentGameNG.scn.gz")) {
      showSaveFailure();
      return;
    }
    running = false;
}

void Game::quickLoad(){
  closeAllDialogs();

  //load file
  getGameView().printStatusMessage("quick load...");
  std::string filename("quicksave.scn.gz");
  if(std::unique_ptr<World> world =
    loadCityNG(getConfig()->userDataDir.get() / filename)
  ) {
    setWorld(std::move(world));
    getGameView().printStatusMessage("quick load successful.");
  } else {
    getGameView().printStatusMessage("quick load failed!");
  }
}

void Game::quickSave(){
  //save file
  getGameView().printStatusMessage("quick save...");
  if(saveCityNG(*world, getConfig()->userDataDir.get() / "quicksave.scn.gz"))
    getGameView().printStatusMessage(_("Quick save successful."));
  else
    showSaveFailure();
}

void Game::showSaveFailure() {
  getGameView().printStatusMessage(_("Save failed. Check free space and save folder permissions."));
  DialogBuilder()
    .titleText(_("Save failed"))
    .messageAddText(_("Your city was not saved. The previous save is unchanged. "
                      "Check free disk space and save folder permissions, then try again."))
    .buttonSet(DialogBuilder::ButtonSet::OK)
    .windowManager(windowmanager)
    .build();
}

void Game::testAllHelpFiles(){
  getGameView().printStatusMessage("Testing Help Files...");

  std::filesystem::path dir = getConfig()->appDataDir.get() / "help" / "en";
  for(auto& dirEntry : std::filesystem::directory_iterator(dir)) {
    if(!dirEntry.is_regular_file()) continue;
    std::cerr << "--- Examining " << dirEntry.path().stem() << "\n";
    helpWindow->showTopic(dirEntry.path().stem().string());
  }
}

void
Game::loadGui() {
  gui = dynamic_unique_cast<Desktop>(loadGUIFile("gui/app.xml"));

  gameview = dynamic_cast<GameView *>(gui->findComponent("GameView"));
  minimap = dynamic_cast<MiniMap *>(gui->findComponent("MiniMap"));
  buttonpanel =
    dynamic_cast<ButtonPanel *>(gui->findComponent("ButtonPanel"));
  economygraph =
    dynamic_cast<EconomyGraph *>(gui->findComponent("EconomyGraph"));
  windowmanager = dynamic_cast<WindowManager *>(
    gui->findComponent("windowManager"));
  mpsmap = dynamic_cast<MpsMap *>(gui->findComponent("MapMPS"));
  mpsfinance = dynamic_cast<MpsFinance *>(gui->findComponent("GlobalMPS"));
  pbar1 = dynamic_cast<LCPBar *>(gui->findComponent("PBar"));
  pbar2 = dynamic_cast<LCPBar *>(gui->findComponent("PBar2nd"));
  gameview->setGame(this);
  minimap->setGame(this);
  buttonpanel->setGame(this);
  economygraph->setGame(this);
  mpsfinance->setGame(this);
  pbar1->setGame(this);
  pbar2->setGame(this);

  buttonpanel->selected.connect(std::bind(&Game::setUserOperation, this, _1));

  Button* gameMenu = getButton(*gui, "GameMenuButton");
  gameMenu->clicked.connect(std::bind(&Game::backToMainMenu, this));
  getButton(*gui, "CityAdvisorsButton")->clicked.connect(
    [this](Button*) { showCityHall(); });

  getButton(*gui, "MayorButton")->clicked.connect(
    [this](Button*) { showCityHall(true); });

  getButton(*gui,"TransportButton")->clicked.connect([this](Button*) {showTransport();});
  Button* helpButton = getButton(*gui, "HelpButton");
  helpButton->clicked.connect([this](Button *) {
    helpWindow->showTopic("help");
  });

  Button* statButton = getButton(*gui, "StatButton");
  statButton->clicked.connect([this](Button *) {
    new Dialog(*this, GAME_STATS);
  });

  helpWindow.reset(new HelpWindow(windowmanager));

  int width = 0, height = 0;
  SDL_GetWindowSize(window, &width, &height);
  {auto ui=resizeUserInterface();gui->resize(ui.width,ui.height);}
}

World&
Game::getWorld() const {
  assert(world);
  return *world;
}



void
Game::setWorld(std::unique_ptr<World>&& world) {
  this->world = std::move(world);
  gameview->resetTerrainView();
  gameview->setMapDirty();
  gameview->clearLocation();
  gameview->resetAirportFlights();
  gameview->cancelCityPark();
  autosavePlayTime = 0;
  this->world->transit.update(*this->world,false);
  this->world->evolution.skyMode = 0;
  gameview->refreshHolidayCalendar();

  for(auto w : {&warnBullWater, &warnBullShanty, &warnBullMonument})
    w->onAccept.clear();
  getButtonPanel().selectQueryTool();
  getButtonPanel().updateTech();
  getMpsMap().query(nullptr);
  gameview->show(this->world->map.recentPoint);
  this->world->setUpdated(World::Updatable::MONEY);
  updateDate();
  updateMoney();
  getSound()->setTechLevel(this->world->tech_level);

  announcedBuildings.clear();
  for(const auto* group : buttonpanel->unlockedBuildings())
    announcedBuildings.insert(group->group);
  startuplog::mark("city setup finished");
}

void
Game::updateTech() {
  buttonpanel->updateTech();
  getSound()->setTechLevel(world->tech_level);
  std::vector<const ConstructionGroup*> unlocked;
  for(const auto* group : buttonpanel->unlockedBuildings())
    if(announcedBuildings.insert(group->group).second)
      unlocked.push_back(group);
  if(unlocked.empty()) return;

  DialogBuilder notice;
  notice.titleText(_("New Buildings and Tools"))
    .messageAddText(_("Available in the build menu:"));
  for(const auto* group : unlocked)
    notice.messageAddTextBold(group->group==GROUP_INDUSTRY_H
      ? "Steelworks (Industry menu: Heavy industry)" : group->getName());
  notice.imageFile("images/gui/dialogs/invention.png")
    .buttonSet(DialogBuilder::ButtonSet::OK)
    .build();
}

UserOperation&
Game::getUserOperation() {
  return userOperation;
}

const UserOperation&
Game::getUserOperation() const {
  return userOperation;
}

void
Game::setUserOperation(const UserOperation& op) {
  getGameView().cancelCityPark();
  userOperation = op;
  getGameView().setMapDirty();

  for(auto w : {&warnBullWater, &warnBullShanty, &warnBullMonument})
    w->accepted = false;;
  getGameView().setCursorSize(userOperation.cursorSize());
  getGameView().showToolInfo();
}

bool
Game::offerMineralSurvey(int group) {
  if(group == GROUP_COALMINE) {
    if(!world->coal_survey_done && !blockingDialogIsOpen && !mineralSurveyOpen)
      new Dialog(*this, ASK_COAL_SURVEY);
    return true;
  }
  if(!isDepositIndustry(group) || depositSurveyDone(*world, group))
    return false;
  const auto* mine = ConstructionGroup::getConstructionGroup(group);
  if(!mine || world->tech_level < mine->tech)
    return false;
  if(mineralSurveyOpen)
    return true;

  const int cost = depositSurveyCost(group);
  DialogBuilder survey;
  survey.titleText(group == GROUP_GOLD_MINE ? _("Gold deposit survey") : _("Oil deposit survey"))
    .messageAddText(fmt::format(_("Survey the city for ${}. Once surveyed, deposits are "
      "highlighted whenever you select this building from Mining."), cost));
  if(world->total_money < cost) {
    survey.messageAddText(_("The city needs enough cash to pay for this survey."))
      .buttonSet(DialogBuilder::ButtonSet::OK)
      .onOk([this] { mineralSurveyOpen = false; });
  } else {
    survey.buttonSet(DialogBuilder::ButtonSet::YESNO)
      .onNo([this] { mineralSurveyOpen = false; })
      .onYes([this, group, surveyedWorld = world.get()] {
        mineralSurveyOpen = false;
        if(world.get() == surveyedWorld) {
          surveyDeposit(*world, group);
          getGameView().setDirty();
        }
      });
  }
  survey.build();
  mineralSurveyOpen = true;
  return true;
}

void
Game::executeUserOperation(MapPoint point) {
  try {
    if(!world->map.is_visible(point))
      OutsideMapMessage::create(point)->throwEx();

    switch(userOperation.action) {
    case UserOperation::ACTION_QUERY: {
      // TODO: do dialogs on double-click, not 'second-click'
      if(getMpsMap().tile == world->map(point)) {
        Construction *cst = world->map(point)->reportingConstruction;
        switch(world->map(point)->getGroup()) {
        case GROUP_MARKET:
          new Dialog(*this, EDIT_MARKET, cst->point);
          break;
        case GROUP_PORT:
          new Dialog(*this, EDIT_PORT, cst->point);
          break;
        case GROUP_ROCKET:
          RocketPad *rocket = dynamic_cast<RocketPad *>(cst);
          assert(rocket);
          if(rocket->stage == RocketPad::AWAITING) {
            new Dialog(*this, ASK_LAUNCH_ROCKET, cst->point);
          }
          break;
        }
      }

      getMpsMap().query(world->map(point));
      getMiniMap().switchView("MapMPS");

      break;
    }

    case UserOperation::ACTION_BUILD: {
      // TODO: move dependence on SDL_GetKeyboardState elsewhere (GameView?)
      if(userOperation.constructionGroup == &parklandConstructionGroup
        && SDL_GetKeyboardState(NULL)[SDL_SCANCODE_K]
      )
        userOperation.constructionGroup = &parkpondConstructionGroup;

      break;
    }

    case UserOperation::ACTION_BULLDOZE: {
      if(Message::ptr msg; !userOperation.isAllowedHere(*world, point, msg)) {
        // don't issue a warning if we can't bulldoze anyway
        break;
      }

      if(world->transit.view==4) break; // remove only the selected overhead cable layer
      unsigned short grp = world->map(point)->getGroup();
      decltype(warnBullWater) *warnStatus = nullptr;
      switch(grp) {
      case GROUP_MONUMENT:
        warnStatus = &warnBullMonument;
        break;
      case GROUP_RIVER:
        warnStatus = &warnBullWater;
        break;
      case GROUP_SHANTY:
        warnStatus = &warnBullShanty;
        break;
      }
      if(!warnStatus || warnStatus->accepted)
        break;

      Construction *cst = world->map(point)->reportingConstruction;
      warnStatus->onAccept.connect([this, point, cst, grp]() {
        // make sure things haven't changed
        // there must be a better way to do this
        if(world->map(point)->reportingConstruction == cst
          && world->map(point)->getGroup() == grp
        ) {
          try{
            userOperation.execute(*world, point);
            getMpsMap().setTile(world->map(point));
            getSound()->playSound("Raze");
          } catch(const Message::Exception& ex) {
            handleMessage(ex.getMessage());
          }
        }
      });

      if(warnStatus->pending)
        return;

      DialogBuilder()
        .titleText("Warning")
        .messageAddTextBold("Warning:")
        .messageAddText(fmt::format(_("Bulldozing a {} costs a lot of money."),
          _(world->map(point)->getConstructionGroup()->name)))
        .messageAddText("Want to bulldoze?")
        .imageFile("images/gui/dialogs/warning.png")
        // TODO: use "Bulldoze"/"Leave It" buttons
        .buttonSet(DialogBuilder::ButtonSet::YESNO)
        .onYes([warnStatus]() {
          warnStatus->pending = false;
          warnStatus->accepted = true;
          warnStatus->onAccept();
        })
        .onNo([warnStatus]() {
          warnStatus->pending = false;
          warnStatus->onAccept.clear();
        })
        .build();
      warnStatus->pending = true;

      return;
    }

    case UserOperation::ACTION_EVACUATE:
    case UserOperation::ACTION_FLOOD:
      break;

    default: {
      std::cerr << "warning: unknown map operation" << std::endl;
      return;
    }
    }

    userOperation.execute(*world, point);

    getMpsMap().setTile(world->map(point));
    if(userOperation.action == UserOperation::ACTION_BUILD ||
       userOperation.action == UserOperation::ACTION_FLOOD)
      getSound()->playPlacementSound();
    else if(userOperation.action == UserOperation::ACTION_BULLDOZE)
      getSound()->playSound("Raze");
    else
      getSound()->playSound(*world->map(point));
  } catch(const Message::Exception& ex) {
    handleMessage(ex.getMessage());
  }
}

Component&
Game::getGui() const {
  return *gui;
}

WindowManager&
Game::getWindowManager() const {
  return *windowmanager;
}

GameView&
Game::getGameView() const {
  assert(gameview);
  return *gameview;
}

MiniMap&
Game::getMiniMap() const {
  assert(minimap);
  return *minimap;
}

EconomyGraph&
Game::getEconomyGraph() const {
  assert(economygraph);
  return *economygraph;
}

MpsMap&
Game::getMpsMap() const {
  return *mpsmap;
}

MpsFinance&
Game::getMpsFinance() const {
  return *mpsfinance;
}

LCPBar&
Game::getPBar1() const {
  return *pbar1;
}

LCPBar&
Game::getPBar2() const {
  return *pbar2;
}

ButtonPanel&
Game::getButtonPanel() const {
  return *buttonpanel;
}




void
Game::run() {
    struct StopRainOnExit {
      ~StopRainOnExit() { getSound()->stopRainAmbience(); }
    } stopRainOnExit;
    assert(world);
    if(!world) return;

    // init GUI
    Desktop* desktop = dynamic_cast<Desktop*> (gui.get());
    if(!desktop)
      throw std::runtime_error("Toplevel component is not a Desktop");
    {auto ui=resizeUserInterface();gui->resize(ui.width,ui.height);}
    DialogBuilder::setDefaultWindowManager(dynamic_cast<WindowManager *>(
      desktop->findComponent("windowManager")));
    world->setUpdated(World::Updatable::MONEY);

    getButtonPanel().selectQueryTool();

    int frame = 0;
    bool new_day = true, new_month = true, new_year = true;
    Uint32 next_execute = ~0, next_animate = ~0, next_gui = 0, next_fps = 0;
    [[maybe_unused]]
    Uint32 prev_execute = 0, prev_animate = 0, prev_gui = 0, prev_fps = 0;
    Uint32 next_task;
    Uint32 next_building_animation = 0;
    int lastThunder = -1;
    constexpr Uint64 autosaveInterval = 30 * 60 * 1000;
    Uint64 lastPlayTick = SDL_GetTicks();

    running = true;
    exitWithoutSave = false;
    saveExitDialogOpen = false;
    bool firstCityFrame = true;
    while(true) {
        getSound()->update();
        next_task = std::min({next_execute, next_animate, next_gui, next_fps});
        while(true) {
            if(!running) return;
            SDL_Event event;
            int event_timeout = next_task - SDL_GetTicks();
            if(event_timeout < 0) event_timeout = 0;
            int status = SDL_WaitEventTimeout(&event, event_timeout);
            if(!status) break; // timed out

            mapUserInterfaceEvent(event);
            switch(event.type) {
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: {
                    videoSizeChanged(event.window.data1, event.window.data2);
                    {auto ui=resizeUserInterface();gui->resize(ui.width,ui.height);}
                    int windowWidth=0,windowHeight=0;SDL_GetWindowSize(window,&windowWidth,&windowHeight);
                    getConfig()->videoX.session = windowWidth;
                    getConfig()->videoY.session = windowHeight;
                    getConfig()->videoX.sessionToConfig();
                    getConfig()->videoY.sessionToConfig();
                    break;
                }
                case SDL_EVENT_WINDOW_MOUSE_ENTER:
                case SDL_EVENT_WINDOW_MOUSE_LEAVE: {
                    Event gui_event(event);
                    gui->event(gui_event);
                    break;
                    }
                case SDL_EVENT_TEXT_INPUT: {
                  if(namingDistrict != -1 && namingBuffer.size() < 32) { namingBuffer += event.text.text; refreshHall(); }
                  break;
                }
                case SDL_EVENT_KEY_UP: {
                  if(namingDistrict != -1) break; // typing a name: no shortcuts
                  Event gui_event(event);
                  if(gui_event.key == SDLK_ESCAPE || gui_event.key == SDLK_Q) {
                    getGameView().cancelAreaSelection();
                    getButtonPanel().selectQueryTool();
                    break;
                  }
                  if(gui_event.key == SDLK_B) {
                    getButtonPanel().toggleBulldozeTool();
                    break;
                  }
                  if(gui_event.key == SDLK_F6) showCityHall();
                  if(gui_event.key == SDLK_F7) showPublicServices();
                  if(gui_event.key == SDLK_F1) {
                    helpWindow->showTopic("help");
                      break;
                  }
                  if(gui_event.key == SDLK_F12) {
                    quickSave();
                    break;
                  }
                  if(gui_event.key == SDLK_F9) {
                    quickLoad();
                    break;
                  }
#ifdef DEBUG
                  if(gui_event.key == SDLK_F5) {
                    testAllHelpFiles();
                    break;
                  }
#endif
                  int need_break=true;
                  switch(gui_event.key) {
                    case SDLK_GRAVE: getMiniMap().mapViewChangeDisplayMode(MiniMap::NORMAL); break;
                    case SDLK_1: getMiniMap().mapViewChangeDisplayMode(MiniMap::STARVE); break;
                    case SDLK_2: getMiniMap().mapViewChangeDisplayMode(MiniMap::UB40); break;
                    case SDLK_3: getMiniMap().mapViewChangeDisplayMode(MiniMap::POWER); break;
                    case SDLK_4: getMiniMap().mapViewChangeDisplayMode(MiniMap::FIRE); break;
                    case SDLK_5: getMiniMap().mapViewChangeDisplayMode(MiniMap::CRICKET); break;
                    case SDLK_6: getMiniMap().mapViewChangeDisplayMode(MiniMap::HEALTH); break;
                    case SDLK_7: getMiniMap().mapViewChangeDisplayMode(MiniMap::TRAFFIC); break;
                    case SDLK_8: getMiniMap().mapViewChangeDisplayMode(MiniMap::POLLUTION); break;
                    case SDLK_9: getMiniMap().mapViewChangeDisplayMode(MiniMap::COAL); break;
                    case SDLK_0: getMiniMap().mapViewChangeDisplayMode(MiniMap::COMMODITIES); break;
                    default:  need_break=false;
                  }
                  if (need_break) break;

                  gui->event(gui_event);
                  break;
                }
                case SDL_EVENT_MOUSE_MOTION:
                case SDL_EVENT_MOUSE_BUTTON_UP:
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                case SDL_EVENT_MOUSE_WHEEL:
                case SDL_EVENT_KEY_DOWN: {
                    if(namingDistrict != -1) {
                      if(event.type != SDL_EVENT_KEY_DOWN) break;
                      const SDL_Keycode k = event.key.key;
                      if(k == SDLK_RETURN || k == SDLK_KP_ENTER) finishNaming(true);
                      else if(k == SDLK_ESCAPE) finishNaming(false);
                      else if(k == SDLK_BACKSPACE && !namingBuffer.empty()) {
                        do { namingBuffer.pop_back(); } while(!namingBuffer.empty() && (static_cast<unsigned char>(namingBuffer.back()) & 0xC0) == 0x80);
                        refreshHall();
                      }
                      break;
                    }
                    Event gui_event(event);
                    gui->event(gui_event);
                    break;
                }
                case SDL_EVENT_QUIT: {
                    // Leave text-entry mode so a save-failure choice remains clickable.
                    if(namingDistrict != -1) finishNaming(false);
                    if(!exitWithoutSave &&
                       !saveCityNG(*world, getConfig()->userDataDir.get() / "9_currentGameNG.scn.gz")) {
                      if(!saveExitDialogOpen) {
                        saveExitDialogOpen = true;
                        DialogBuilder()
                          .titleText(_("Save failed"))
                          .messageAddText(_("Your city could not be saved. Exit without saving?"))
                          .buttonSet(DialogBuilder::ButtonSet::YESNO)
                          .windowManager(windowmanager)
                          .onNo([this] { saveExitDialogOpen = false; })
                          .onYes([this] {
                            saveExitDialogOpen = false;
                            exitWithoutSave = true;
                            SDL_Event quit{};
                            quit.type = SDL_EVENT_QUIT;
                            if(!SDL_PushEvent(&quit)) {
                              exitWithoutSave = false;
                              showSaveFailure();
                            }
                          })
                          .build();
                      }
                      break;
                    }
                    exitWithoutSave = false;
                    // Main menu owns final application shutdown.
                    if(!SDL_PushEvent(&event)) {
                      getGameView().printStatusMessage(_("Could not exit. Try again."));
                      break;
                    }
                    return;
                }
                default:
                    break;
            }

            if(desktop->needsRedraw())
              next_task = 0;
        }

        const Uint64 now = SDL_GetTicks();
        const bool playing = !firstCityFrame && simDelay != SIM_DELAY_PAUSE && !blockingDialogIsOpen &&
          !windowmanager->hasOpenWindows();
        if(playing && next_execute != Uint32(~0)) autosavePlayTime += now - lastPlayTick;
        lastPlayTick = now;
        Uint32 tick = now;
        get_real_time_with(tick);
        frame++;

        if(tick >= next_gui) { // gui update
            const int weather = world->evolution.currentWeather();
            getSound()->setRainAmbience(weather == 3 ? .42f : weather == 2 ? .28f : 0.f);
            // fire update event
            gui->event(Event((tick - prev_gui) / 1000.0f));

            // show any pending dialogs
            if(world->civic.zombieNoticePending && !blockingDialogIsOpen) {
              world->civic.zombieNoticePending = false;
              DialogBuilder().titleText("Pollution outbreak")
                .messageAddText("Your city was so polluted that zombies appeared. "
                                "S.T.A.R.S. report for duty! Police crews are responding; "
                                "reduce pollution to prevent another outbreak.")
                .buttonSet(DialogBuilder::ButtonSet::OK).build();
            }
            if(world->civic.corruptionNoticePending && world->civic.policeAvailable(*world) && !blockingDialogIsOpen && !windowmanager->hasOpenWindows()) {
              world->civic.corruptionNoticePending=false;
              DialogBuilder().titleText("Corruption scandal")
                .messageAddText("$"+std::to_string(world->civic.missingFunds)+" in public funds are missing. Restore police funding to at least 60%, supply nearby stations and establish courts to support investigations.")
                .buttonSet(DialogBuilder::ButtonSet::OK).build();
            }
            while(Message::ptr message = world->popMessage())
              handleMessage(message);

            if(world->isUpdated(World::Updatable::MAP)) {
              getGameView().setDirty();
              getGameView().setMapDirty();
              getMiniMap().setDirty();
              getMiniMap().setMapDirty();
              world->clearUpdated(World::Updatable::MAP);
            }

            // update the help window
            // TODO: Why is this not triggered by the gui update?
            helpWindow->update();

            if(new_day) {
              new_day = false;
              updateDate();
            }
            if(new_month) {
              new_month = false;
              getPBar1().refresh();
              getPBar2().refresh();
              getMpsMap().refresh();
              getEconomyGraph().setDirty();
              getGameView().setMapDirty();
              getMiniMap().setMapDirty();
            }
            if(new_year) {
              new_year = false;
              getMpsFinance().refresh();
            }
            if(world->isUpdated(World::Updatable::MONEY)) {
              updateMoney();
              world->clearUpdated(World::Updatable::MONEY);
            }

            if(firstCityFrame || gameview->loadingTileTextures())
              gameview->setDirty();

            // reschedule
            next_gui = tick + 1000/30; // 30 FPS
            prev_gui = tick;
        }
        if(!firstCityFrame && tick >= next_execute && simDelay != SIM_DELAY_PAUSE && !blockingDialogIsOpen && !windowmanager->hasOpenWindows()) { // execute
            // simulation timestep
            int previousElection = world->evolution.electionCount;
            world->do_time_step();
            // A simulation step can change buildings, terrain and stock visuals.
            getGameView().setMapDirty();
            updateTech();
            if(world->evolution.electionCount != previousElection)
              getGameView().printStatusMessage("Election results are ready in City hall. You remain City Steward.");

            new_day = true;
            if(world->total_time % NUMOF_DAYS_IN_MONTH == 0)
              new_month = true;
            if(autosavePlayTime >= autosaveInterval) {
              autosavePlayTime = 0;
              if(!saveCityNG(*world, getConfig()->userDataDir.get() / "Autosave.scn.gz"))
                getGameView().printStatusMessage("Autosave failed. Check the save folder.");
            }
            if(world->total_time % NUMOF_DAYS_IN_YEAR == 0)
              new_year = true;

            // reschedule
            next_execute = tick + simDelay;
            prev_execute = tick;
        }
        if(!firstCityFrame && tick >= next_animate) { // game animation
          // animate
          const int elapsed=std::min<Uint32>(250, tick - prev_animate);
          getGameView().holidayClock(elapsed);
          world->evolution.advance(playing ? int(tick - prev_animate) : 0);
          const int flash = world->evolution.lightningFlash();
          if(flash >= 0 && flash != lastThunder) {
            lastThunder = flash;
            getSound()->playSound("Thunder", .28f);
          }
          if(tick >= next_building_animation) {
            world->do_animate(tick);
            next_building_animation = tick + ANIMATE_DELAY;
            getGameView().refreshBuildingAnimations();
          }
          // Weather and raised transit still repaint at the display cadence.
          // Ground map invalidation is controlled by visible content instead.
          getGameView().setDirty();

          // reschedule
          const bool movingStreetActors = world->evolution.pedestrians
            || getConfig()->carsEnabled.get() || !world->transit.routes.empty();
          next_animate = tick + (movingStreetActors ? 1000 / 30 : ANIMATE_DELAY);
          prev_animate = tick;
        }
        if(tick >= next_fps) { // fps
#ifdef DEBUG_FPS
          printf("FPS: %d\n", (frame*1000) / (tick - prev_fps));
#endif
          getEconomyGraph().newFPS(frame);
          frame = 0;

          // reschedule
          next_fps = tick + 1000;
          prev_fps = tick;
        }

        if(desktop->needsRedraw()) { // redraw
          desktop->draw(*painter);
          // Keep the menu visible until the city viewport can be drawn.
          if(!firstCityFrame || gameview->visibleTilesReady()) {
            painter->updateScreen();
            if(firstCityFrame) {
              firstCityFrame = false;
              startuplog::mark("first city frame presented");
            }
          }
        }

        // this is kind of janky, but it works for now
        if( firstCityFrame || simDelay == SIM_DELAY_PAUSE || blockingDialogIsOpen || windowmanager->hasOpenWindows() ) {
          // deschedule execute and animate
          next_execute = ~0;
          next_animate = ~0;
        }
        else if(next_execute == (Uint32)~0 || next_animate == (Uint32)~0) {
            // reschedule execute and animate
            next_execute = tick;
            next_animate = tick;
            prev_animate = tick;
            next_building_animation = tick;
        }
    }
}

void
Game::handleMessage(Message::ptr message_) {
  if(auto requirement = dynamic_message_cast<CityRequirementMessage>(message_)) {
    DialogBuilder().titleText("City requirements").messageAddText(requirement->text)
      .buttonSet(DialogBuilder::ButtonSet::OK).build();
    return;
  }
  if(FireStartedMessage::ptr message =
    dynamic_message_cast<FireStartedMessage>(message_)
  ) {
    DialogBuilder()
      .titleText(_("Fire!"))
      .messageAddTextBold(_("A Fire has Started"))
      .messageAddText(fmt::format(_("A fire was reported at a {}. A funded, staffed fire station can send a crew if it has a route."),
        _(message->getGroup().name)))
      .messageAddAction(_("Go to fire location"), [this, point=message->getPoint()] {
        if(!world->map.is_visible(point)) return;
        getButtonPanel().selectQueryTool();
        getGameView().focusLocation(point);
      })
      .imageFile("images/gui/dialogs/warning.png")
      .buttonSet(DialogBuilder::ButtonSet::OK)
      .build();
  }
  else if(OutOfMoneyMessage::ptr message =
    dynamic_message_cast<OutOfMoneyMessage>(message_)
  ) {
    if(message->isOutOfCredit()) {
        DialogBuilder()
          .titleText(_("Warning!"))
          .messageAddTextBold(_("Out of Credit"))
          .messageAddText(_("You are deep in debt and at the end of your"
            "credit line. You are about to find out what happens when "
            "government checks bounce."))
          .imageFile("images/gui/dialogs/warning.png") // TODO: money icon
          .buttonSet(DialogBuilder::ButtonSet::OK)
          .build();
    }
    else {
      DialogBuilder()
        .titleText(_("Warning!"))
        .messageAddTextBold(_("Out of Money"))
        .messageAddText(_("You just spent all your money. Further spending "
          "will require you to take out a loan which you must pay interest "
          "on. And certain projects you are not allowed to pay for with "
          "credit. The legislative council strongly advises you learn to "
          "budget."))
        .imageFile("images/gui/dialogs/warning.png") // TODO: money icon
        .buttonSet(DialogBuilder::ButtonSet::OK)
        .build();
    }
  }
  else if(RocketReadyMessage::ptr message =
    dynamic_message_cast<RocketReadyMessage>(message_)
  ) {
    DialogBuilder()
      .titleText(_("Rocket Ready"))
      .messageAddTextBold(_("A Rocket is Ready for Launch"))
      .messageAddText(fmt::format(_("The rocket at {} has finished construction"
          " and is ready for takeoff. You may choose to launch now or later. If"
          " you choose to wait, beware it costs money to keep the rocket in"
          " tip-top shape until launch day."),
        message->getPoint()))
      .messageAddText(_("Launch now?"))
      .imageFile("images/gui/dialogs/info.png") // TODO: rocket icon
      .buttonSet(DialogBuilder::ButtonSet::YESNO)
      .onYes([this, point = message->getPoint()]() {
        RocketPad *rocket = dynamic_cast<RocketPad *>(
          getWorld().map(point)->construction);
        if(!rocket) return; // it must have been deleted
        rocket->launch_rocket();
      })
      .build();
  }
  else if(RocketResultMessage::ptr message =
    dynamic_message_cast<RocketResultMessage>(message_)
  ) {
    DialogBuilder dialog;
    dialog
      .titleText(_("Rocket Launched"))
      .imageFile("images/gui/dialogs/info.png") // TODO: rocket icon
      .buttonSet(DialogBuilder::ButtonSet::OK);
    switch(message->getResult()) {
    case RocketResultMessage::LaunchResult::FAIL:
      dialog
        .messageAddTextBold(_("Rocket Crashed"))
        .messageAddText(_("Looks like your rocket technology leaves some to be"
          " desired. Thankfully this was a test flight, so no people were on"
          " board. The scientists say they have identified the cause of the"
          " crash and are confident future launches will go smoothly."))
        .imageFile("images/gui/dialogs/warning.png");
      break;
    case RocketResultMessage::LaunchResult::SUCCESS:
      dialog
        .messageAddTextBold(_("Test Launch Successful"))
        .messageAddText(_("The rocket successfully completed a test flight."));
        // TODO: Add information about # of successful test launches so far
        //       and/or # of remaining successful test launches before
        //       evacuating people.
      break;
    case RocketResultMessage::LaunchResult::EVAC:
      dialog
        .messageAddTextBold(_("Evacuation Launch Successful"))
        .messageAddText(_("You have successfully evacuated 1000 people. You "
          "may consider reducing the size of your economy appropriately."));
      break;
    case RocketResultMessage::LaunchResult::EVAC_WIN:
      dialog
        .titleText("You Won!")
        .messageAddTextBold(_("You Evacuated Everyone!"))
        .messageAddText(_("Congradulations! You have successfully evacuated "
          "everyone from the city and won the game."));
      break;
    default:
      std::cerr << "warning: unknown rocket result" << std::endl;
      dialog.messageAddText(_("The rocket result was not recognized."));
    }
    dialog.build();
  }
  else if(NoPeopleLeftMessage::ptr message =
    dynamic_message_cast<NoPeopleLeftMessage>(message_)
  ) {
    DialogBuilder()
      .titleText(_("You Lost!"))
      .messageAddTextBold(_("Everyone Died!"))
      .messageAddText(_("Your leadership drove the city to ruin, and "
        "all the people died."))
      .imageFile("images/gui/dialogs/warning.png")
      .buttonSet(DialogBuilder::ButtonSet::OK)
      .build();
  }
  else if(SustainableEconomyMessage::ptr message =
    dynamic_message_cast<SustainableEconomyMessage>(message_)
  ) {
    DialogBuilder()
      .titleText(_("You Won!"))
      .messageAddTextBold(_("Economy Sustainable"))
      .messageAddText(_("Well done! Thanks to your excellent leadership, the "
        "city council has determined the economy is sustainable and "
        "(at least theoretically) may continue indefinitely in prosperity. "
        "Therefore, you may retire from your position -- of course with a "
        "substantial pension."))
      .imageFile("images/gui/dialogs/info.png")
      .buttonSet(DialogBuilder::ButtonSet::OK)
      .build();
  }
  else if(OutsideMapMessage::ptr message =
    dynamic_message_cast<OutsideMapMessage>(message_)
  ) {
    // silently ignore requests to do stuff outside the map
  }
  else if(CannotBuildMessage::ptr message =
    dynamic_message_cast<CannotBuildMessage>(message_)
  ) {
    CannotBuildHereMessage::ptr hereMessage =
      dynamic_message_cast<CannotBuildHereMessage>(message);
    Message::ptr reason_ = message->getReason();
    const int group = message->getGroup().group;
    if(hereMessage && isDepositIndustry(group) &&
       dynamic_message_cast<CityRequirementMessage>(reason_) && offerMineralSurvey(group))
      return;
    DialogBuilder dialog;
    dialog
      .titleText(_("Cannot Build"))
      .messageAddTextBold(fmt::format(
        hereMessage ? _("Cannot build a {} here.") : _("Cannot build a {}."),
        _(message->getGroup().name)))
      .imageFile("images/gui/dialogs/warning.png")
      .buttonSet(DialogBuilder::ButtonSet::OK);
    if(OutOfMoneyMessage::ptr reason =
      dynamic_message_cast<OutOfMoneyMessage>(reason_)
    ) {
      if(reason->isOutOfCredit()) {
        dialog.messageAddText(_("You do not have sufficient credit to build "
          "this."));
      }
      else {
        dialog.messageAddText(_("You cannot build this on credit."));
      }
    }
    else if(NotEnoughTechMessage::ptr reason =
      dynamic_message_cast<NotEnoughTechMessage>(reason_)
    ) {
      const std::string formatStr = hereMessage
        ? _("Your tech level is too low. Building a {} here requires {:.1f}"
          " tech level, but you have only {:.1f} tech level.")
        : _("Your tech level is too low. Building a {} requires {:.1f}"
          " tech level, but you have only {:.1f} tech level.");
      dialog.messageAddText(fmt::format(formatStr,
        _(message->getGroup().name),
        reason->getRequiredTech() * 100.0f / MAX_TECH_LEVEL,
        reason->getCurrentTech() * 100.0f / MAX_TECH_LEVEL));
    }
    else if(SpaceOccupiedMessage::ptr reason =
      dynamic_message_cast<SpaceOccupiedMessage>(reason_)
    ) {
      dialog.messageAddText(_("This space is occupied."));
    }
    else if(OutsideMapMessage::ptr reason =
      dynamic_message_cast<OutsideMapMessage>(reason_)
    ) {
      dialog.messageAddText(_("Silly! You cannot build outside the map."));
    }
    else if(DesertHereMessage::ptr reason =
      dynamic_message_cast<DesertHereMessage>(reason_)
    ) {
      dialog.messageAddText(fmt::format(
        _("A {} needs water, but this space is desert."),
        _(message->getGroup().name)));
    }
    else if(NoOreMessage::ptr reason =
      dynamic_message_cast<NoOreMessage>(reason_)
    ) {
      dialog.messageAddText(_("There are no ore reserves left here."));
    }
    else if(auto reason = dynamic_message_cast<CityRequirementMessage>(reason_)) {
      dialog.messageAddText(reason->text);
    }
    else if(!reason_) {
// #ifdef DEBUG
      // clang doesn't like '*' operator in typeid
      const CannotBuildMessage& message_raw = *message;
      std::cerr << "warning: no reason given in CannotBuildMessage: "
        << typeid(message_raw).name() << ": "
        << message->str() << std::endl;
// #endif
    }
    else {
// #ifdef DEBUG
      // clang doesn't like '*' operator in typeid
      const Message& reason_raw = *reason_;
      std::cerr << "warning: unrecognized reason in CannotBuildMessage: "
        << typeid(reason_raw).name() << ": "
        << reason_->str() << std::endl;
// #endif
      dialog
        .messageAddText(_("unrecognized reason"))
        .imageFile("images/gui/dialogs/error.png");
    }
    dialog.build();
  }
  else if(CannotBulldozeThisMessage::ptr message =
    dynamic_message_cast<CannotBulldozeThisMessage>(message_)
  ) {
    DialogBuilder dialog;
    dialog
      .titleText(_("Cannot Bulldoze"))
      .messageAddTextBold(fmt::format(_("Cannot bulldoze this {}."),
        _(message->getGroup().name)))
      .imageFile("images/gui/dialogs/warning.png")
      .buttonSet(DialogBuilder::ButtonSet::OK);
    if(CannotBulldozeNonemptyTipMessage::ptr message =
      dynamic_message_cast<CannotBulldozeNonemptyTipMessage>(message_)
    ) {
      dialog.messageAddText(_("You cannot bulldoze this land fill because it is"
        " full of waste."));
    }
    else if(CannotBulldozeIncompleteMonumentMessage::ptr message =
      dynamic_message_cast<CannotBulldozeIncompleteMonumentMessage>(message_)
    ) {
      dialog.messageAddText(_("You cannot bulldoze this monument because it is"
        " still under construction."));
    }
    else if(CannotBulldozeThisEverMessage::ptr message =
      dynamic_message_cast<CannotBulldozeThisEverMessage>(message_)
    ) {
      dialog.messageAddText(fmt::format(
        _("You are not allowed to bulldoze {}."),
        _(message->getGroup().name_plural)));
    }
    else {{
// #ifdef DEBUG
      // clang doesn't like '*' operator in typeid
      const Message& message_raw = *message_;
      std::cerr << "warning: unrecognized message derived from "
        << "CannotBulldozeThisMessage: "
        << typeid(message_raw).name() << ": "
        << message_->str() << std::endl;
// #endif
      CannotBulldozeThisMessage::ptr message =
        dynamic_message_cast<CannotBulldozeThisMessage>(message_);
      dialog.messageAddText(fmt::format(_("You are not allowed to bulldoze this"
        " {}, but we're not exactly sure why."),
        _(message->getGroup().name)));
      dialog.imageFile("images/gui/dialogs/warning.png");
    }}
    dialog.build();
  }
  else if(CannotEvacuateThisMessage::ptr message =
    dynamic_message_cast<CannotEvacuateThisMessage>(message_)
  ) {
    DialogBuilder()
      .titleText(_("Cannot Evacuate"))
      .imageFile("images/gui/dialogs/warning.png")
      .buttonSet(DialogBuilder::ButtonSet::OK)
      .messageAddTextBold(fmt::format(_("Cannot evacuate {}."),
        _(message->getGroup().name)))
      .messageAddText(fmt::format(_("You are not allowed to evacuate {}."),
        _(message->getGroup().name_plural)))
      .build();
  }
  else {
// #ifdef DEBUG
    // clang doesn't like '*' operator in typeid
    const Message& message_raw = *message_;
    std::cerr << "warning: encountered unrecognized message: "
      << typeid(message_raw).name() << ": "
      << message_->str() << std::endl;
// #endif
    DialogBuilder().titleText(_("Error"))
      .messageAddText(message_->str())
      .imageFile("images/gui/dialogs/error.png")
      .buttonSet(DialogBuilder::ButtonSet::OK).build();
  }
}

/** @file lincity-ng/Game.cpp */

// "1234567" -> "$1,234,567"
