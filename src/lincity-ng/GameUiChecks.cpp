/* ---------------------------------------------------------------------- *
 * src/lincity-ng/GameUiChecks.cpp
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
#include "lincity/world_setup.hpp"
#include "StartupLog.hpp"
#include "lincity/modules/civic_buildings.hpp"
#include "lincity/init_game.hpp"
#include "lincity/modules/river_industries.hpp"
#include "MarineVisual.hpp"
#include "lincity/terrain.hpp"
#include "lincity/resources.hpp"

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
#include "gui/ScrollView.hpp"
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

#ifdef CE_UI_SCREENSHOTS
void Game::captureUi(const std::filesystem::path& directory) {
  // Game::setWorld must apply today's real calendar before the first frame.
  if(world->evolution.holidaySnow != gameview->festive ||
      (gameview->festive && (world->evolution.currentWeather()!=4 ||
                            world->evolution.snowCover!=12000)))
    throw std::runtime_error("Holiday calendar did not initialize city snowfall");
  // The capture sequence sets up its own weather and holiday scenes.
  world->evolution.setHolidaySnow(false);
  world->evolution.snowCover=0;
  gameview->festive = false;
  gameview->setMapDirty();
  const auto ui = resizeUserInterface();
  gui->resize(ui.width, ui.height);
  DialogBuilder::setDefaultWindowManager(windowmanager);
  const MapPoint port(23, 24);
  for(int y = 10; y < 40; ++y) {
    auto* tile = world->map({27,y});
    tile->setTerrain(GROUP_WATER);
    tile->flags |= FLAG_IS_RIVER;
  }
  world->buildConstruction(portConstructionGroup, port);
  world->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_FISHERY), {28,23});
  world->map.connect_transport(20,20,33,31);
  gameview->show({25,25});
  const auto timeout = SDL_GetTicks() + 15000;
  bool firstFrameReady = false;
  while(!firstFrameReady || gameview->loadingTileTextures()) {
    if(SDL_GetTicks() >= timeout)
      throw std::runtime_error("Tile loader did not finish during the screenshot test");
    gameview->setDirty();
    gui->draw(*painter);
    if(gameview->visibleTilesReady()) {
      painter->updateScreen();
      firstFrameReady = true;
    }
    SDL_Delay(1);
  }
  gameview->setMapDirty();
  getMpsMap().query(world->map({28,23}));
  world->setUpdated(World::Updatable::MONEY);
  getCheckButton(*gui, "BPFarmButton")->clicked(getCheckButton(*gui, "BPFarmButton"), SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "food-drawer.png");
  auto* farm = getCheckButton(*gui, "BPFarmButton");
  farm->clicked(farm, SDL_BUTTON_LEFT);
  auto* industry = getCheckButton(*gui, "BPIndustryButton");
  industry->clicked(industry, SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "industry-drawer.png");
  auto clickAt = [this](float x, float y) {
    for(auto type : {SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_EVENT_MOUSE_BUTTON_UP}) {
      SDL_Event event{};
      event.type = type;
      event.button.button = SDL_BUTTON_LEFT;
      event.button.x = x;
      event.button.y = y;
      gui->event(Event(event));
    }
  };
  auto clickToolAt = [this, &clickAt](float x, float y, unsigned short group) {
    clickAt(x, y);
    if(!userOperation.constructionGroup || userOperation.constructionGroup->group != group)
      throw std::runtime_error("Build drawer tool was not selectable");
  };
  auto clickDialogButton = [this, &clickAt](const char* name) {
    auto* button = getButton(*windowmanager, name);
    const auto center = button->relative2Global(button->getSize() / 2);
    clickAt(center.x, center.y);
  };
  clickToolAt(173, 420, GROUP_OIL_REFINERY);
  industry->clicked(industry, SDL_BUTTON_LEFT);
  clickToolAt(272, 420, GROUP_JEWELRY);
  buttonpanel->selectQueryTool();
  showCityHall(false, "WeatherPage");
  gui->draw(*painter);
  saveUiScreenshot(directory / "climate-goals.png");
  auto* tempo=getButton(*windowmanager,"SeasonTempo");
  if(tempo->getCaptionText()!="Auto: Spring (1 h)")
    throw std::runtime_error("Incorrect initial visual season");
  for(int season : {1,2,3,0}) {
    clickDialogButton("SeasonTempo");
    if(world->evolution.seasonChoice!=season || world->evolution.displaySeason()!=season)
      throw std::runtime_error("City Outlook season selection failed");
  }
  clickDialogButton("SeasonTempo");
  if(!world->evolution.quickSeasons) throw std::runtime_error("Quick seasons unavailable");
  clickDialogButton("SeasonTempo");
  if(world->evolution.quickSeasons || world->evolution.seasonChoice!=-1)
    throw std::runtime_error("Auto season did not resume");
  clickDialogButton("PropertyDesk");
  gui->draw(*painter);
  saveUiScreenshot(directory / "property-desk.png");
  clickDialogButton("PropertyMap");
  if(gameview->analysisLayer!=1 || hallPtr)
    throw std::runtime_error("Property map button did not open the overlay");
  for(auto key : {SDL_SCANCODE_L,SDL_SCANCODE_V}) {
    SDL_Event input{};
    input.type=SDL_EVENT_KEY_UP;
    input.key.scancode=key;
    gameview->event(Event(input));
    const int expected=key==SDL_SCANCODE_L ? 2 : 0;
    if(gameview->analysisLayer!=expected) throw std::runtime_error("Map view shortcut failed");
  }
  showCityHall(false,"WeatherPage");
  windowmanager->removeWindow(static_cast<Window*>(hallPtr));
  hallPtr = nullptr;
  auto* dialog = new Dialog(*this, EDIT_PORT, port);
  gui->draw(*painter);
  saveUiScreenshot(directory / "port-trade.png");
  clickDialogButton("TradePrices");
  gui->draw(*painter);
  saveUiScreenshot(directory / "market-prices.png");
  clickDialogButton("ok-button");
  auto* tradeList = windowmanager->findComponent("PortTradeScroll");
  auto* oilRow = tradeList->findComponent("SellCrude oil");
  const auto beforeScroll = oilRow->relative2Global(Vector2(0,0));
  const auto tradeCenter = tradeList->relative2Global(tradeList->getSize() / 2);
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.y = -20;
  wheel.wheel.mouse_x = tradeCenter.x;
  wheel.wheel.mouse_y = tradeCenter.y;
  gui->event(Event(wheel));
  if(oilRow->relative2Global(Vector2(0,0)).y >= beforeScroll.y)
    throw std::runtime_error("Port trade list did not scroll");
  gui->draw(*painter);
  saveUiScreenshot(directory / "port-trade-bottom.png");
  dialog->closeDialog();
  showHelpWindow("wood-farm");
  gui->draw(*painter);
  saveUiScreenshot(directory / "wood-farm-help.png");
  windowmanager->removeWindow(static_cast<Window*>(windowmanager->findComponent("HelpWindow")));

  auto* freight = getCheckButton(*gui, "BPFreightButton");
  freight->clicked(freight, SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "freight-drawer.png");
  freight->clicked(freight, SDL_BUTTON_LEFT);

  auto* services = getCheckButton(*gui, "BPSchoolButton");
  services->clicked(services, SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "services-drawer.png");
  services->clicked(services, SDL_BUTTON_LEFT);

  auto* mining = getCheckButton(*gui, "BPMiningButton");
  mining->clicked(mining, SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "mining-drawer.png");
  const int surveyBudget = world->total_money;
  clickToolAt(370, 100, GROUP_GOLD_MINE);
  if(!windowmanager->hasOpenWindows() || world->goldSurveyDone)
    throw std::runtime_error("Gold mine selection should offer a survey before charging");
  clickDialogButton("no-button");
  if(world->total_money != surveyBudget || world->goldSurveyDone)
    throw std::runtime_error("Declining a survey should leave the city unchanged");

  mining->clicked(mining, SDL_BUTTON_LEFT);
  clickToolAt(370, 100, GROUP_GOLD_MINE);
  gui->draw(*painter);
  saveUiScreenshot(directory / "gold-survey.png");
  clickDialogButton("yes-button");
  if(!world->goldSurveyDone || world->oilSurveyDone ||
     world->total_money != surveyBudget - depositSurveyCost(GROUP_GOLD_MINE))
    throw std::runtime_error("Accepting the gold survey should unlock only gold");

  world->map({23,22})->goldDeposit = true;
  gui->draw(*painter);
  saveUiScreenshot(directory / "gold-deposit.png");
  mining->clicked(mining, SDL_BUTTON_LEFT);
  clickToolAt(370, 100, GROUP_GOLD_MINE);
  if(windowmanager->hasOpenWindows())
    throw std::runtime_error("Reselecting a surveyed mineral should not open a dialog");

  mining->clicked(mining, SDL_BUTTON_LEFT);
  clickToolAt(173, 180, GROUP_OIL_WELL);
  clickDialogButton("yes-button");
  if(!world->oilSurveyDone ||
     world->total_money != surveyBudget - depositSurveyCost(GROUP_GOLD_MINE) - depositSurveyCost(GROUP_OIL_WELL))
    throw std::runtime_error("Oil well selection should have a separate survey");
  mining->clicked(mining, SDL_BUTTON_LEFT);
  clickToolAt(173, 100, GROUP_COALMINE);
  clickDialogButton("No");
  if(world->coal_survey_done)
    throw std::runtime_error("Declining the coal survey purchased it");
  const auto coalBudget = world->total_money;
  mining->clicked(mining, SDL_BUTTON_LEFT);
  clickToolAt(173, 100, GROUP_COALMINE);
  clickDialogButton("Yes");
  if(!world->coal_survey_done || world->total_money != coalBudget - 1000000)
    throw std::runtime_error("Coal mine selection did not buy the existing survey");

  buttonpanel->selectQueryTool();
  getMpsMap().setTile(world->map(port));
  getMiniMap().switchView("MapMPS");
  auto* cargoHint = getParagraph(getMpsMap(), "mps_text12");
  if(cargoHint->getText().find("Trade History") == std::string::npos || cargoHint->getHeight() > 20)
    throw std::runtime_error("Port cargo hint should fit one line");
  gui->draw(*painter);
  saveUiScreenshot(directory / "port-info.png");
  gameview->focusLocation(port.e(1));
  SDL_Event release{};
  release.type=SDL_EVENT_MOUSE_BUTTON_UP;
  release.button.button=SDL_BUTTON_LEFT;
  release.button.x=ui.width/2+120;
  release.button.y=ui.height/2;
  gameview->event(Event(release));
  if(gameview->focusOrigin!=port || gameview->focusSize!=portConstructionGroup.size ||
     getMpsMap().tile!=world->map(port))
    throw std::runtime_error("Location focus missed the multi-tile port");
  gui->draw(*painter);
  saveUiScreenshot(directory / "location-focus.png");
  gameview->clearLocation();
  gameview->show({25,25});

  // The fixture began at maximum technology, when Gothic homes are
  // deliberately unavailable. Lowering tech makes them available for the
  // first time in this fixture. Test that era gate separately so its
  // legitimate unlock notice cannot be mistaken for a coal-mine notice.
  auto* gothicHome = getCheckButton(*gui, "BuildGothicHome");
  if(gothicHome->isEnabled())
    throw std::runtime_error("Gothic housing remained available at maximum technology");
  world->tech_level = 0;
  buttonpanel->updateTech();
  if(getCheckButton(*gui, "BPMFireButton")->isEnabled())
    throw std::runtime_error("Fire station available before its technology unlock");
  if(getCheckButton(*gui, "BPMPoliceButton")->isEnabled())
    throw std::runtime_error("Police station available before its technology unlock");
  world->tech_level = policeGroup.tech;
  buttonpanel->updateTech();
  if(!getCheckButton(*gui, "BPMPoliceButton")->isEnabled())
    throw std::runtime_error("Police station unavailable at 0.5 percent technology");
  announcedBuildings.insert(GROUP_POLICE);
  world->tech_level = fireStationConstructionGroup.tech;
  buttonpanel->updateTech();
  if(!getCheckButton(*gui, "BPMFireButton")->isEnabled())
    throw std::runtime_error("Fire station unavailable at one percent technology");
  announcedBuildings.insert(GROUP_FIRESTATION);
  world->tech_level = coalmineConstructionGroup.tech - 1;
  buttonpanel->updateTech();
  if(!gothicHome->isEnabled())
    throw std::runtime_error("Gothic housing was unavailable during its historic era");
  announcedBuildings.insert(GROUP_GOTHIC_HOME);
  announcedBuildings.erase(GROUP_COALMINE);
  updateTech();
  if(windowmanager->hasOpenWindows())
    throw std::runtime_error("Coal mine was announced before its unlock");
  ++world->tech_level;
  updateTech();
  if(!windowmanager->hasOpenWindows() || !announcedBuildings.count(GROUP_COALMINE))
    throw std::runtime_error("Coal mine was not announced at its unlock");
  clickDialogButton("ok-button");
  updateTech();
  if(windowmanager->hasOpenWindows())
    throw std::runtime_error("An already announced building unlocked twice");
  world->tech_level = MAX_TECH_LEVEL;
  buttonpanel->updateTech();
  if(gothicHome->isEnabled())
    throw std::runtime_error("Gothic housing did not retire when technology advanced");

  gameview->show({16,34});
  for(int i = 0; i < 5; ++i)
    gameview->zoomOut();
  auto parkPointer = [this](Event::Type type, MapPoint tile) {
    Event event(type);
    event.inside = true;
    event.mousebutton = SDL_BUTTON_LEFT;
    event.mousepos = gameview->getScreenPoint(tile) - Vector2(0, gameview->tileHeight/2);
    event.mousemove = Vector2(0,0);
    gameview->event(event);
  };
  gameview->beginCityPark();
  const auto beforePan = gameview->getScreenPoint({16,34});
  Event panDown(Event::MOUSEBUTTONDOWN);
  panDown.inside = true;
  panDown.mousebutton = SDL_BUTTON_MIDDLE;
  panDown.mousepos = beforePan;
  gameview->event(panDown);
  Event panMove(Event::MOUSEMOTION);
  panMove.inside = true;
  panMove.mousepos = beforePan + Vector2(48,0);
  panMove.mousemove = Vector2(48,0);
  gameview->event(panMove);
  Event panUp(Event::MOUSEBUTTONUP);
  panUp.inside = true;
  panUp.mousebutton = SDL_BUTTON_MIDDLE;
  panUp.mousepos = panMove.mousepos;
  gameview->event(panUp);
  if(gameview->getScreenPoint({16,34}).x == beforePan.x)
    throw std::runtime_error("Middle-button panning failed with City Park selected");
  gameview->show({16,34});
  parkPointer(Event::MOUSEBUTTONDOWN, {10,34});
  parkPointer(Event::MOUSEMOTION, {27,34});
  gui->draw(*painter);
  saveUiScreenshot(directory / "park-blocked.png");
  parkPointer(Event::MOUSEBUTTONUP, {27,34});
  if(!world->map({10,34})->is_bare() || !world->map({27,34})->is_water())
    throw std::runtime_error("A blocked park drag modified the map");
  parkPointer(Event::MOUSEBUTTONDOWN, {3,35});
  parkPointer(Event::MOUSEMOTION, {24,35});
  gui->draw(*painter);
  saveUiScreenshot(directory / "park-valid.png");
  parkPointer(Event::MOUSEBUTTONUP, {24,35});
  if(world->map({3,35})->getGroup() != GROUP_CITY_PARK ||
     world->map({24,35})->getGroup() != GROUP_CITY_PARK)
    throw std::runtime_error("A valid City Park larger than 20 tiles did not build");
  gameview->cancelCityPark();

  // Exercise the live widgets at both screenshot resolutions.
  // Preview 36: verify the full budget page lifecycle and interest controls.
  showPublicServices();
  clickDialogButton("TabLawFinance");
  const int originalBankRate = world->civic.bankRate;
  clickDialogButton("BankRateUp");
  if(world->civic.bankRate != std::min(25, originalBankRate+1))
    throw std::runtime_error("Bank interest control did not increase");
  clickDialogButton("BankRateDown");
  if(world->civic.bankRate != originalBankRate)
    throw std::runtime_error("Bank interest control did not restore the rate");
  gui->draw(*painter);
  saveUiScreenshot(directory / "law-bank.png");
  clickDialogButton("ServicesClose");
  if(windowmanager->hasOpenWindows())
    throw std::runtime_error("Budget window did not close");
  showTransport();
  const int originalCableFare=world->transit.fares[TransitSystem::CABLE];
  clickDialogButton("FareUp5");
  if(world->transit.fares[TransitSystem::CABLE]!=originalCableFare+1) throw std::runtime_error("Cable fare control failed");
  clickDialogButton("FareDown5");
  for(int i=0;i<22;++i) clickDialogButton("FareUp4");
  if(world->evolution.airportFare!=20) throw std::runtime_error("Flight fare ceiling");
  gui->draw(*painter);
  saveUiScreenshot(directory / "airport-fare.png");
  clickDialogButton("TransitFreight");
  if(!windowmanager->findComponent("dialog-action-0")) throw std::runtime_error("Freight inspector missing stock report link");
  gui->draw(*painter);
  saveUiScreenshot(directory/"freight-inspector.png");
  clickDialogButton("ok-button");
  clickDialogButton("TransitClose");
  showCityHall(false,"CouncilPage");
  clickDialogButton("ResourcesReport");
  if(!windowmanager->findComponent("dialog-action-0")) throw std::runtime_error("Resources report missing freight link");
  gui->draw(*painter);
  saveUiScreenshot(directory/"resource-stocks.png");
  clickDialogButton("ok-button");
  gui->draw(*painter);
  saveUiScreenshot(directory / "council.png");
  // Long advice must scroll; the button row must stay outside the viewport.
  auto* adviceScroll=dynamic_cast<ScrollView*>(gui->findComponent("CouncilAdviceScroll"));
  if(!adviceScroll) throw std::runtime_error("Council advice scroll area missing");
  auto* advice2=getParagraph(*gui,"Advice2");
  std::string longAdvice;
  for(int i=0;i<12;++i) longAdvice+="Connect occupied neighborhoods to essential services. ";
  advice2->setText(longAdvice);
  adviceScroll->refreshContent();
  const auto adviceBottom=advice2->relative2Global(Vector2(0,advice2->getHeight())).y;
  const auto adviceCenter=adviceScroll->relative2Global(adviceScroll->getSize()/2);
  SDL_Event adviceWheel{};
  adviceWheel.type=SDL_EVENT_MOUSE_WHEEL;
  adviceWheel.wheel.mouse_x=adviceCenter.x;
  adviceWheel.wheel.mouse_y=adviceCenter.y;
  adviceWheel.wheel.y=-100;
  adviceWheel.wheel.integer_y=-100;
  gui->event(Event(adviceWheel));
  if(advice2->relative2Global(Vector2(0,advice2->getHeight())).y >= adviceBottom)
    throw std::runtime_error("Long Council advice cannot be scrolled");
  saveUiScreenshot(directory / "council-advice-scrolled.png");
  refreshHall();
  clickDialogButton("CityLayers");
  gui->draw(*painter);
  saveUiScreenshot(directory / "layers.png");
  clickDialogButton("ok-button");
  clickDialogButton("CityPaper");
  gui->draw(*painter);
  saveUiScreenshot(directory / "city-paper.png");
  if(!gui->findComponent("CityTimes")) throw std::runtime_error("Newspaper did not open");
  // Exercise both archive tabs, then a live issue location.
  const auto savedNews=world->evolution.news;
  world->evolution.news={"Fire put out; crew returning.",
    "Year 0, month 1 | Winter | 100 residents (+4), 60% approval, 0 upgraded buildings. Treasury $200000."};
  for(int section=0;section<2;++section) {
    clickDialogButton("PaperArchive");
    auto* archiveLink=dynamic_cast<Paragraph*>(windowmanager->findComponent("dialog-action-"+std::to_string(section)));
    if(!archiveLink || !archiveLink->firstLinkPoint())
      throw std::runtime_error("Newspaper archive section missing");
    const auto pos=archiveLink->relative2Global(*archiveLink->firstLinkPoint());
    clickAt(pos.x,pos.y);
    gui->draw(*painter);
    saveUiScreenshot(directory / (section==0 ? "city-paper-incidents.png" : "city-paper-history.png"));
    clickDialogButton("ok-button");
  }
  world->evolution.news=savedNews;
  clickDialogButton("PaperVisit");
  auto* issueLink=dynamic_cast<Paragraph*>(windowmanager->findComponent("dialog-action-0"));
  if(!issueLink || !issueLink->firstLinkPoint())
    throw std::runtime_error("Newspaper failed to locate a current building");
  gui->draw(*painter);
  saveUiScreenshot(directory / "city-paper-current-issues.png");
  auto* issueScroll=issueLink->getParent()->getParent();
  const auto issueCenter=issueScroll->relative2Global(issueScroll->getSize()/2);
  const auto issueTop=issueScroll->relative2Global(Vector2()).y;
  for(int attempt=0;attempt<200;++attempt) {
    const auto pos=issueLink->relative2Global(*issueLink->firstLinkPoint());
    if(pos.y>=issueTop && pos.y<issueTop+issueScroll->getHeight()) break;
    SDL_Event wheel{};
    wheel.type=SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.mouse_x=issueCenter.x;
    wheel.wheel.mouse_y=issueCenter.y;
    wheel.wheel.y=pos.y<issueTop ? 1 : -1;
    wheel.wheel.integer_y=int(wheel.wheel.y);
    gui->event(Event(wheel));
  }
  const auto issuePoint=issueLink->relative2Global(*issueLink->firstLinkPoint());
  clickAt(issuePoint.x,issuePoint.y);
  if(windowmanager->hasOpenWindows() || gameview->focusSize==0)
    throw std::runtime_error("Newspaper issue link did not focus a building");
  gui->draw(*painter);
  saveUiScreenshot(directory / "city-paper-focused.png");
  gameview->clearLocation();
  for(int layer=0;layer<GameView::layerCount;++layer) {
    gameview->chooseLayer(layer);
    gui->draw(*painter);
    if(layer==1) saveUiScreenshot(directory / "land-value.png");
  }
  gameview->chooseLayer(0);
  gameview->show({16,34});
  gameview->festive=true;
  gameview->flightTime=8100;
  gameview->setMapDirty();
  gui->draw(*painter);
  saveUiScreenshot(directory / "winter-flight.png");

  gameview->festive=false;
  gameview->flightTime=-1;
  auto* homesMenu=getCheckButton(*gui,"BPResidenceButton");
  homesMenu->clicked(homesMenu,SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "homes-drawer.png");
  auto* tower=getCheckButton(*gui,"BuildResidentialTower");
  const auto centre=tower->relative2Global(tower->getSize()/2);
  clickToolAt(centre.x,centre.y,GROUP_RESIDENTIAL_TOWER);
  buttonpanel->selectQueryTool();

  auto* civicMenu = getCheckButton(*gui,"BPCivicButton");
  civicMenu->clicked(civicMenu,SDL_BUTTON_LEFT);
  gui->draw(*painter);
  saveUiScreenshot(directory / "civic-drawer.png");
  auto* courtTool = getCheckButton(*gui,"BuildCourthouse");
  auto courtCentre = courtTool->relative2Global(courtTool->getSize()/2);
  clickToolAt(courtCentre.x,courtCentre.y,GROUP_COURTHOUSE);
  civicMenu->clicked(civicMenu,SDL_BUTTON_LEFT);
  auto* bankTool = getCheckButton(*gui,"BuildMunicipalBank");
  auto bankCentre = bankTool->relative2Global(bankTool->getSize()/2);
  clickToolAt(bankCentre.x,bankCentre.y,GROUP_BANK);
  civicMenu->clicked(civicMenu,SDL_BUTTON_LEFT);
  auto* castleTool=getCheckButton(*gui,"BuildDraculaCastle");
  const auto castleCentre=castleTool->relative2Global(castleTool->getSize()/2);
  clickToolAt(castleCentre.x,castleCentre.y,GROUP_DRACULA_CASTLE);
  buttonpanel->selectQueryTool();

  ConstructionGroup* layouts[] = {&dachaGroup,&villaGroup,&luxuryHomeGroup,&residentialTowerGroup,&cinemaGroup};
  world->total_money=3000000;
  for(int i=0;i<5;++i) world->buildConstruction(*layouts[i],{7+i*4,19});
  for(int x=7;x<=26;++x) world->buildConstruction(roadConstructionGroup,{x,22});
  for(int y=23;y<28;++y) for(int x=12;x<17;++x) {
    const MapPoint tile(x,y);
    world->buildConstruction(cityParkGroup,tile);
    static_cast<Parkland*>(world->map(tile)->construction)->setParkTile(
      x==14 && y==25 ? 4 : x==14 ? 1 : y==25 ? 2 : 0);
  }
  gameview->resetZoom();
  gameview->zoomOut();
  gameview->zoomOut();
  gameview->show({16,21});
  gui->draw(*painter);
  saveUiScreenshot(directory / "new-neighborhood.png");
  // Exercise the real holiday override even when the test runs in summer.
  world->evolution.season=2;
  world->evolution.setHolidaySnow(true);
  if(world->evolution.currentWeather()!=4 || world->evolution.snowCover!=12000)
    throw std::runtime_error("Holiday snow override did not settle snow");
  gameview->setMapDirty();
  gameview->setDirty();
  gui->draw(*painter);
  saveUiScreenshot(directory / "snowy-neighborhood.png");
  world->evolution.skyMode=2;
  gameview->festive=true;
  gameview->setMapDirty();
  gameview->setDirty();
  gui->draw(*painter);
  saveUiScreenshot(directory / "holiday-park.png");
  // Use a local test clock without changing the machine date or the save.
  const auto originalClock=gameview->newYear;
  gameview->newYear=NewYear{};
  std::tm date{};
  date.tm_year=126; date.tm_mon=11; date.tm_mday=31;
  date.tm_hour=23; date.tm_min=59; date.tm_sec=59;
  gameview->newYear.observe(date);
  date.tm_year=127; date.tm_mon=0; date.tm_mday=1;
  date.tm_hour=date.tm_min=date.tm_sec=0;
  if(!gameview->newYear.observe(date)) throw std::runtime_error("No New Year show");
  gameview->newYear.advance(20600);
  gameview->setDirty();
  gui->draw(*painter);
  saveUiScreenshot(directory / "new-year.png");
  gameview->newYear=originalClock;
  gameview->flightTime=9400;
  gameview->setDirty();
  gui->draw(*painter);
  saveUiScreenshot(directory / "holiday-sleigh.png");

  // A closer, representative early village on grass, soil and trees.
  // Keep this fixture unchanged across the clear, accumulating, fully snowy,
  // and thawed captures so the image regression checks measure surface snow.
  gameview->festive=false;
  gameview->flightTime=-1;
  auto& weather=world->evolution;
  weather.setHolidaySnow(false);
  weather.skyMode=1;
  weather.weatherMode=1;
  weather.snowCover=0;
  weather.pedestrians=false;
  for(int x=29;x<=42;++x) for(int y=29;y<=42;++y)
    world->map({x,y})->setTerrain(GROUP_BARE);
  auto terrain=[&](int x,int y,unsigned short type) {
    world->map({x,y})->setTerrain(type);
  };
  terrain(33,36,GROUP_DESERT);
  terrain(33,38,GROUP_TREE);
  terrain(32,38,GROUP_TREE2);
  terrain(34,39,GROUP_TREE3);
  terrain(34,32,GROUP_WATER);
  world->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_RESIDENCE_LL),{31,31});
  world->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_ORGANIC_FARM),{35,30});
  world->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_MARKET),{35,35});
  world->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_COMMUNE),{38,35});
  for(int x=29;x<=42;++x) world->buildConstruction(roadConstructionGroup,{x,34});
  world->map.connect_transport(29,29,42,42);
  gameview->resetZoom();
  gameview->show({35,34});
  auto captureSnow=[&](const char* filename) {
    gameview->setMapDirty();
    gameview->setDirty();
    gui->draw(*painter);
    saveUiScreenshot(directory / filename);
  };
  for(int season=0;season<4;++season) {
    weather.seasonChoice=season;
    const auto file="season-"+std::to_string(season)+".png";
    captureSnow(file.c_str());
  }
  // Use original summer vegetation for the historical snow gain measurements.
  weather.seasonChoice=2;
  captureSnow("village-clear.png");
  // Hold cloud lighting constant when showing snow accumulation and thaw.
  weather.snowCover=6000;
  captureSnow("village-half-snow.png");
  weather.snowCover=12000;
  captureSnow("village-snow.png");
  // Exercise cold animation variants with the background budget already
  // exhausted. A single draw must prepare the exact visible snow frame.
  for(const char* name : {"Commune","CommuneVariant1","CommuneVariant2","Farm","MarketLow","MarketMed","MarketFull","Courthouse","MunicipalBank","SkiResort","GolfCourse","ConcertHall","LakeResort","TransitCableStation"}) {
    auto* resource=ResourceGroup::resMap.at(name);
    for(auto& frame : resource->graphicsInfoVector) {
      if(frame.sprite->snowMaterial==SnowMaterial::None) continue;
      gameview->tileUploadsLeft=0;
      gameview->tileUploadBudgetNS=0;
      gameview->drawTexture(*painter,{35,34},&frame);
      if(!frame.sprite->texture || !frame.sprite->snowTexture || !frame.sprite->snowSource.empty())
        throw std::runtime_error("Visible animation frame is missing its snow texture");
    }
  }
  // A genuine snowfall screenshot, with particles on top of the settled city.
  weather.weatherMode=2;
  captureSnow("village-cloudy.png");
  weather.weatherMode=5;
  captureSnow("village-snowfall.png");
  weather.weatherMode=1;
  weather.snowCover=0;
  captureSnow("village-thawed.png");
  weather.seasonChoice=-1;

  // Real SDL mouse events test the previously crashing advisor-style path,
  // and a synthetic re-entrant signal proves that only one action runs.
  auto* manager = windowmanager;
  int actions = 0;
  Window* target = nullptr;
  Paragraph* link = nullptr;
  DialogBuilder()
    .titleText("Window lifecycle regression")
    .messageAddAction("Go to the city", [&] {
      ++actions;
      gameview->focusLocation({31,31});
      manager->removeWindow(target);  // same window already queued to close
      link->linkClicked(link, "0");   // re-entrant delivery of the same action
      DialogBuilder().titleText("Follow-up").messageAddText("Opened once")
        .buttonSet(DialogBuilder::ButtonSet::OK).build();
    })
    .buttonSet(DialogBuilder::ButtonSet::OK).build();
  link = dynamic_cast<Paragraph*>(manager->findComponent("dialog-action-0"));
  if(!link || !link->firstLinkPoint())
    throw std::runtime_error("Dialog link did not lay out");
  for(Component* parent=link; parent; parent=parent->getParent()) {
    if(auto* found=dynamic_cast<Window*>(parent)) { target=found; break; }
  }
  if(!target) throw std::runtime_error("Dialog link has no owning window");
  link->linkClicked(link, "0abc"); // malformed links must not navigate
  if(actions != 0) throw std::runtime_error("Malformed dialog action executed");
  const auto linkPoint=link->relative2Global(*link->firstLinkPoint());
  clickAt(linkPoint.x, linkPoint.y);
  if(actions != 1 || manager->findComponent("dialog-action-0"))
    throw std::runtime_error("Dialog action did not close exactly once");
  clickDialogButton("ok-button");
  if(manager->hasOpenWindows())
    throw std::runtime_error("Follow-up window did not close");
  if(gameview->focusOrigin!=MapPoint(31,31) || gameview->focusSize==0 ||
     getMpsMap().tile!=world->map({31,31}))
    throw std::runtime_error("Dialog link lost its residence selection");
  gameview->clearLocation();
  gameview->show({35,34});
  manager->removeWindow(nullptr);
  auto detached=std::make_unique<Window>();
  manager->removeWindow(detached.get()); // never a child

  // Exercise actual City Hall / City Layers hyperlinks and reopening.
  for(int cycle=0; cycle<3; ++cycle) {
    showCityHall(false, "CouncilPage");
    clickDialogButton("CityLayers");
    auto* layerLink = dynamic_cast<Paragraph*>(manager->findComponent("dialog-action-0"));
    if(!layerLink || !layerLink->firstLinkPoint())
      throw std::runtime_error("City Layers link unavailable");
    const auto pos=layerLink->relative2Global(*layerLink->firstLinkPoint());
    clickAt(pos.x, pos.y);
    if(manager->findComponent("dialog-action-0"))
      throw std::runtime_error("City Layers link failed to close");
    closeHallForMap();
    if(manager->hasOpenWindows())
      throw std::runtime_error("Council window did not close");
  }
  // Actual City Advisors "Go to" link (the original reported crash).
  showCityHall(false, "CouncilPage");
  clickDialogButton("AllAdvice");
  if(!gui->findComponent("AdvisorList")) throw std::runtime_error("Advisor directory missing");
  gui->draw(*painter);
  saveUiScreenshot(directory / "advisors.png");
  size_t toolCount=0;
  bool castleAdvice=false;
  for(int i=0;i<DEPARTMENTS;++i) {
    const auto entries=getButtonPanel().advisorTools(i);
    toolCount+=entries.size();
    if(i==PLANNING)
      castleAdvice=std::any_of(entries.begin(),entries.end(),[](const std::string& entry) {
        return entry.find("Dracula's Castle")!=std::string::npos &&
               entry.find("no municipal upkeep")!=std::string::npos;
      });
    clickDialogButton(("AdvisorOffice"+std::to_string(i)).c_str());
    if(!manager->findComponent("ok-button")) throw std::runtime_error("Briefing did not open");
    if(!manager->findComponent("dialog-action-0"))
      throw std::runtime_error("Missing advisor plan link after introduction");
    gui->draw(*painter);
    saveUiScreenshot(directory / ("advisor-"+std::to_string(i)+".png"));
    if(i==ECONOMY) saveUiScreenshot(directory / "economy-advisor.png");
    clickDialogButton("ok-button");
  }
  // Verify every registered tool is assigned to an advisor. Keep a floor
  // protecting the current catalogue, but do not break new building additions.
  const auto registered=getButtonPanel().catalogueToolCount();
  if(registered<108 || toolCount!=registered)
    throw std::runtime_error("Advisor catalogue mismatch: "+std::to_string(toolCount)+
      " entries for "+std::to_string(registered)+" registered tools");
  if(!castleAdvice) throw std::runtime_error("Planning advisor missing Dracula castle tourism guidance");
  clickDialogButton("AdvisorAll");
  auto* advisorLink=dynamic_cast<Paragraph*>(manager->findComponent("dialog-action-0"));
  if(!advisorLink || !advisorLink->firstLinkPoint())
    throw std::runtime_error("Advisor did not provide a location action");
  Component* scroll=advisorLink->getParent()->getParent();
  const auto viewport=scroll->relative2Global(Vector2());
  const auto viewportCenter=scroll->relative2Global(scroll->getSize()/2);
  for(int attempt=0; attempt<200; ++attempt) {
    const auto pos=advisorLink->relative2Global(*advisorLink->firstLinkPoint());
    if(pos.y >= viewport.y && pos.y < viewport.y+scroll->getHeight()) break;
    SDL_Event wheel{};
    wheel.type=SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.mouse_x=viewportCenter.x;
    wheel.wheel.mouse_y=viewportCenter.y;
    wheel.wheel.y=pos.y < viewport.y ? 1 : -1;
    wheel.wheel.integer_y=static_cast<int>(wheel.wheel.y);
    gui->event(Event(wheel));
  }
  const auto advisorPoint=advisorLink->relative2Global(*advisorLink->firstLinkPoint());
  clickAt(advisorPoint.x, advisorPoint.y);
  if(manager->hasOpenWindows())
    throw std::runtime_error("City advisor navigation did not close both windows");

  // The real quicksave UI must report a filesystem failure and keep the
  // previously committed save. The screenshot runner uses a fresh user dir.
  quickSave();
  const auto save=getConfig()->userDataDir.get() / "quicksave.scn.gz";
  const auto previousSize=std::filesystem::file_size(save);
  // The parent is a regular file. Config writes must warn instead of
  // throwing or touching this existing save.
  getConfig()->save(save / "blocked" / "settings.xml");
  if(std::filesystem::file_size(save)!=previousSize)
    throw std::runtime_error("Failed configuration write damaged a save");
  auto pending=save;
  pending += ".tmp";
  std::filesystem::create_directory(pending);
  quickSave();
  if(!manager->hasOpenWindows() || std::filesystem::file_size(save)!=previousSize)
    throw std::runtime_error("Failed quicksave did not report error or preserve previous save");
  clickDialogButton("ok-button");
  if(manager->hasOpenWindows())
    throw std::runtime_error("Save failure dialog did not close");
  std::cout << "PASS live window lifecycle, advisor navigation and failed quicksave" << std::endl;
  // Native water and railway fixtures. The two water captures differ
  // only in wave phase; the policy test also checks every mask and frame.
  {
    auto coast=new_barren_city(60);
    coast->total_money=5000000;
    coast->tech_level=MAX_TECH_LEVEL;
    for(int x=22;x<=38;++x)
      for(int y=30;y<=39;++y)
        coast->map({x,y})->setTerrain(GROUP_WATER);
    coast->map.desert_water_frontiers(MapPoint(20,20),MapPoint(41,42));
    for(int x=22;x<=38;++x) coast->buildConstruction(railConstructionGroup,{x,27});
    for(int x=22;x<=24;++x) coast->buildConstruction(trackConstructionGroup,{x,25});
    coast->total_money=WorldSetup::villageStartMoney;
    setWorld(std::move(coast));
    if(getParagraph(*gui,"moneyParagraph")->getText().find("100 000")==std::string::npos ||
       getParagraph(*gui,"dateParagraph")->getText().empty())
      throw std::runtime_error("Initial HUD not populated from the active city");
    auto& sky=world->evolution;
    sky.setHolidaySnow(false); sky.skyMode=1; sky.weatherMode=1;
    sky.snowCover=0; sky.pedestrians=true;
    // Force the end of a live visual actor's trip, not merely a route lookup.
    GameView::StreetActor actor{{23,25},{24,25},{22,25},1.f,false,5,5};
    actor.route={{24,25}}; actor.routeIndex=1;
    gameview->streetActors={actor};
    gameview->trafficRefresh=5000; gameview->lastAtmosphereTime=0; sky.visualTime=50;
    gameview->updateStreetActors();
    if(gameview->streetActors.size()!=1 || gameview->streetActors.front().point!=MapPoint(24,25) ||
       gameview->streetActors.front().next!=MapPoint(23,25))
      throw std::runtime_error("Visible street actor disappeared at a dead end");
    sky.pedestrians=false; gameview->streetActors.clear(); gameview->streetActorsByTile.clear();
    gameview->festive=false;
    gameview->chooseLayer(0); gameview->mapOverlay=GameView::overlayNone;
    gameview->resetZoom(); gameview->show({30,30});
    auto capture=[&](const char* name,int time) {
      sky.visualTime=time; gameview->setMapDirty(); gui->draw(*painter);
      saveUiScreenshot(directory / name);
    };
    capture("shore-early.png",375);
    capture("shore-late.png",1125);
    if(gameview->waterTextureFailed || std::none_of(gameview->waterTextures.begin(),
       gameview->waterTextures.end(),[](const auto& tex){return bool(tex);}))
      throw std::runtime_error("Native water textures were not drawn");
    TransitRoute rail; rail.mode=TransitSystem::RAIL;
    for(int x=22;x<=38;++x) rail.path.emplace_back(x,27);
    world->transit.routes.push_back(rail);
    world->tech_level=MAX_TECH_LEVEL/10;
    gameview->show({30,27});
    capture("rail-steam.png",3000);
    if(gameview->railActorsByTile.size()<3)
      throw std::runtime_error("Native steam train consist was not generated");
    world->tech_level=MAX_TECH_LEVEL;
    capture("rail-modern.png",3000);
    if(gameview->railActorsByTile.size()<3)
      throw std::runtime_error("Native modern train consist was not generated");
    // Extend the water fixture to a wide coast, build a real port and
    // fishery, then verify that actual native actors have usable routes.
    for(int x=22;x<=38;++x) for(int y=30;y<=58;++y) {
      auto* tile=world->map({x,y});
      tile->setTerrain(GROUP_WATER);
      tile->flags|=FLAG_IS_RIVER;
    }
    world->total_money=5000000;
    world->buildConstruction(portConstructionGroup,{18,34});
    world->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_FISHERY),{39,34});
    world->map.desert_water_frontiers(MapPoint(17,29),MapPoint(41,59));
    gameview->riverRoutesAt=-1;
    gameview->show({29,39});
    capture("marine-traffic.png",22000);
    const auto ship=std::find_if(gameview->riverBoats.begin(),gameview->riverBoats.end(),
      [](const auto& boat){return boat.ocean && boat.buildingGroup==GROUP_PORT;});
    const auto fishing=std::find_if(gameview->riverBoats.begin(),gameview->riverBoats.end(),
      [](const auto& boat){return boat.fishing && boat.buildingGroup==GROUP_FISHERY;});
    if(ship==gameview->riverBoats.end() || fishing==gameview->riverBoats.end() ||
       !coastalOpening(*world,ship->path.back()))
      throw std::runtime_error("Native coastal port or fishing route missing");
    const int fishStop=(int(fishing->path.size())-1)*fishing->tileTime+1000;
    const int cycle=2*(int(fishing->path.size())-1)*fishing->tileTime+fishing->dockTime+fishing->farTime;
    capture("marine-fishing.png",(fishStop-fishing->offset)%cycle+cycle);
  }
  // Real renderer regression: large maps at maximum zoom-out must use a
  // single cached overview. Panning and atmospheric frames do not rerasterize
  // it, while a map edit and switching cities invalidate it.
  for(int side : {150,400}) {
    auto broad = new_barren_city(side);
    broad->total_money=5000000;
    broad->tech_level=MAX_TECH_LEVEL;
    const int mid=side/2;
    for(int i=1;i<side-1;++i) {
      broad->map({mid-10,i})->setTerrain(GROUP_WATER);
      broad->map({mid+10,i})->setTerrain(GROUP_TREE2);
    }
    for(int i=mid-5;i<mid+8;++i)
      broad->buildConstruction(roadConstructionGroup,{i,mid});
    setWorld(std::move(broad));
    gameview->chooseLayer(0);
    gameview->mapOverlay=GameView::overlayNone;
    gameview->festive=false;
    world->evolution.setHolidaySnow(false);
    world->evolution.skyMode=1;
    world->evolution.weatherMode=1;
    world->evolution.snowCover=12000;
    gameview->setZoom(.03125f);
    gameview->show({mid,mid});
    gameview->setMapDirty();
    gui->draw(*painter);
    if(!gameview->overviewTexture || gameview->overviewSide!=side-2)
      throw std::runtime_error("Native overview missing or stale after map switch");
    const auto revision=gameview->overviewRevision;
    for(int frame=0;frame<8;++frame) {
      gameview->show({mid+frame%2,mid});
      gui->draw(*painter);
    }
    if(gameview->overviewRevision!=revision)
      throw std::runtime_error("Panning unnecessarily rebuilt the city raster");
    saveUiScreenshot(directory / ("overview-"+std::to_string(side)+".png"));
    // A map-only edit must schedule a paint even when the desktop is idle.
    // Do not force a paint here: that would hide a missing invalidation.
    gui->draw(*painter);
    auto* desktop = dynamic_cast<Desktop*>(gui.get());
    if(!desktop || desktop->needsRedraw())
      throw std::runtime_error("Expected an idle desktop before map edit");
    world->map({mid+1,mid+1})->setTerrain(GROUP_TREE);
    gameview->setMapDirty();
    if(!desktop->needsRedraw())
      throw std::runtime_error("Map edit did not schedule a desktop redraw");
    gui->draw(*painter);
    if(gameview->overviewRevision!=revision+1)
      throw std::runtime_error("Overview did not update after map edit");
    gameview->resetZoom();
    gui->draw(*painter);
    if(gameview->overviewMode())
      throw std::runtime_error("Detailed sprites did not resume after zooming in");
  }
  std::cout << "PASS cached native overviews at 150 and 400 tiles, panning and map updates" << std::endl;
  {
    auto landscape=new_barren_city(100);
    landscape->total_money=5000000;
    Terrain::generate(*landscape,275930);
    if(!Terrain::addCastle(*landscape,275930))
      throw std::runtime_error("Natural landscape lacks castle site");
    if(landscape->stats.groupCount[GROUP_DRACULA_CASTLE]!=1)
      throw std::runtime_error("Castle did not register as a civic construction");
    const auto site=landscape->map.castle;
    setWorld(std::move(landscape));
    gameview->chooseLayer(0);
    gameview->mapOverlay=GameView::overlayNone;
    gameview->festive=false;
    world->evolution.setHolidaySnow(false);
    world->evolution.skyMode=1;
    world->evolution.weatherMode=1;
    world->evolution.snowCover=0;
    gameview->resetZoom();
    gameview->show(site.e(1).s(1));
    if(!gameview->reliefView()) throw std::runtime_error("Natural terrain view did not activate");
    const auto center=site.e(1).s(1);
    const auto screen=gameview->getScreenPoint(center)-Vector2(0,gameview->tileHeight/2);
    if(gameview->getTile(screen)!=center)
      throw std::runtime_error("Native relief mouse picking mismatch");
    gameview->setMapDirty(); gui->draw(*painter);
    saveUiScreenshot(directory / "terrain-castle.png");
    gameview->setZoom(.38f);gameview->show(center);gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory / "terrain-castle-wide.png");
    gameview->resetZoom();
    gameview->showTerrainHeight=false;
    gameview->show(center); gameview->setMapDirty(); gui->draw(*painter);
    saveUiScreenshot(directory / "terrain-flat-planning.png");
    gameview->showTerrainHeight=true;
    gameview->setZoom(.03125f); gameview->show(center); gameview->setMapDirty();
    gui->draw(*painter);
    if(!gameview->overviewTexture || gameview->overviewSide!=98 ||
       gameview->overviewTexture->getHeight()<=CityOverview::height(98))
      throw std::runtime_error("Natural relief must preserve elevation in the cached overview");
    saveUiScreenshot(directory / "terrain-overview.png");
    gameview->showTerrainHeight=false;gameview->show(center);gameview->setMapDirty();gui->draw(*painter);
    if(gameview->overviewTexture->getHeight()!=CityOverview::height(98))
      throw std::runtime_error("Flat overview retained elevation");
    saveUiScreenshot(directory / "terrain-overview-flat.png");
    std::cout<<"PASS natural relief native render, picking and overview"<<std::endl;
  }
  {
    auto region=new_barren_city(50);region->map.reliefEnabled=true;
    region->tech_level=MAX_TECH_LEVEL;region->total_money=10000000;
    for(int y=8;y<32;++y) for(int x=8;x<32;++x)
      region->map({x,y})->relief=std::max(0,std::min(8,x-12));
    region->buildConstruction(organic_farmConstructionGroup,{17,16});
    for(int y=17;y<24;++y) for(int x=25;x<28;++x) {
      region->map({x,y})->relief=5;
      region->map({x,y})->setTerrain(GROUP_WATER);
    }
    for(int x=13;x<32;++x) region->buildConstruction(roadConstructionGroup,{x,20});
    for(int x=25;x<28;++x)
      if(!region->map({x,20})->is_water() || !region->map({x,20})->is_transport())
        throw std::runtime_error("Alpine bridge fixture failed");
    region->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_LAKE_RESORT),{22,21});
    for(auto p:{MapPoint(14,22),MapPoint(30,22)}) {
      region->buildConstruction(cableStationGroup,p);
      auto* station=static_cast<TransitFacility*>(region->map(p)->construction);
      station->active=true;station->busy=100;
    }
    for(int x=16;x<30;++x)
      if(!region->transit.placeCable(*region,{x,22})) throw std::runtime_error("Cable line fixture placement failed");
    setWorld(std::move(region));gameview->festive=false;
    world->evolution.setHolidaySnow(false);world->evolution.skyMode=1;
    world->evolution.weatherMode=1;world->evolution.snowCover=0;
    gameview->setZoom(.55f);gameview->show({22,21});gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory/"alpine-transport.png");
    world->evolution.snowCover=12000;gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory/"alpine-transport-winter.png");
    // Drag from the actual press point on a hillside. Motion across a
    // non-map point must not overwrite the last valid route endpoint.
    gameview->show({18,14});
    userOperation.action=UserOperation::ACTION_BUILD;
    userOperation.constructionGroup=&roadConstructionGroup;
    gameview->setCursorSize(1);
    const MapPoint pressed(13,14),destination(20,14);
    const auto pointer=[&](Event::Type type,Vector2 pos) {
      Event event(type);
      event.inside=true;event.mousebutton=SDL_BUTTON_LEFT;
      event.mousepos=pos;event.mousemove=Vector2(0,0);
      gameview->event(event);
    };
    const auto centre=[&](MapPoint p) {
      return gameview->getScreenPoint(p)-Vector2(0,gameview->tileHeight/2);
    };
    pointer(Event::MOUSEBUTTONDOWN,centre(pressed));
    pointer(Event::MOUSEMOTION,centre(destination));
    if(!gameview->roadDragging || gameview->startRoad!=pressed ||
       gameview->tileUnderMouse!=destination)
      throw std::runtime_error("Terrain drag did not preserve press and destination");
    pointer(Event::MOUSEMOTION,Vector2(-10000,-10000));
    if(gameview->tileUnderMouse!=destination)
      throw std::runtime_error("Invalid terrain point redirected road preview");
    pointer(Event::MOUSEMOTION,centre(destination));
    gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory/"alpine-road-drag.png");
    pointer(Event::MOUSEBUTTONUP,centre(destination));
    for(int x=pressed.x;x<=destination.x;++x)
      if(world->map({x,pressed.y})->getGroup()!=GROUP_ROAD)
        throw std::runtime_error("Terrain road drag lost a route tile");
    if(world->map({1,pressed.y})->is_transport())
      throw std::runtime_error("Terrain road drag built to the map edge");
    buttonpanel->selectQueryTool();
    gameview->show({25,20});gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory/"alpine-bridge-crossing.png");
    std::cout<<"PASS native hillside road drag and bridge crossing"<<std::endl;
  }
  {
    // A real renderer regression for market and warehouse coverage. Use the
    // same camera and sky for each pair, including every terrain preset.
    const MapPoint origin(49,49);
    // These fixtures set the operation directly rather than clicking a tool
    // button. The query button can remain checked, so tryCheck() alone may
    // not fire its callback. Reset the same operation state explicitly.
    const auto queryTool=[&]() {
      buttonpanel->selectQueryTool();
      userOperation.action=UserOperation::ACTION_QUERY;
      userOperation.constructionGroup=nullptr;
      gameview->setCursorSize(0);
    };
    for(int preset=0; preset<=3; ++preset) {
      auto region=new_barren_city(100);
      region->tech_level=MAX_TECH_LEVEL;region->total_money=10000000;
      if(preset) Terrain::generate(*region,275930,static_cast<Terrain::Relief>(preset));
      setWorld(std::move(region));
      gameview->festive=false;world->evolution.setHolidaySnow(false);
      world->evolution.skyMode=1;world->evolution.weatherMode=1;world->evolution.snowCover=0;
      const auto captureCoverage=[&](const std::string& stem) {
        queryTool();
        getMpsMap().setTile(nullptr);
        gameview->mouseInGameView=false;
        gameview->setMapDirty();gui->draw(*painter);
        saveUiScreenshot(directory/(stem+"-clear.png"));
        for(auto groupId:{GROUP_MARKET,GROUP_WAREHOUSE}) {
          auto* group=ConstructionGroup::getConstructionGroup(groupId);
          if(!group || group->range<=0) throw std::runtime_error("Coverage fixture lacks a building radius");
          userOperation.action=UserOperation::ACTION_BUILD;
          userOperation.constructionGroup=group;
          gameview->setCursorSize(group->size);
          gameview->tileUnderMouse=origin;gameview->mouseInGameView=true;
          gameview->setDirty();gui->draw(*painter);
          saveUiScreenshot(directory/(stem+(groupId==GROUP_MARKET?"-market.png":"-warehouse.png")));
        }
        queryTool();gameview->mouseInGameView=false;
      };
      gameview->setZoom(.38f);gameview->show(origin);
      captureCoverage("coverage-"+std::to_string(preset));
      if(preset==3) {
        gameview->setZoom(.03125f);gameview->show(origin);
        captureCoverage("coverage-overview");
        gameview->showTerrainHeight=false;
        gameview->setZoom(.38f);gameview->show(origin);
        captureCoverage("coverage-planning");
      }
    }
    // An exposed cliff must remain invalid for ordinary foundation picking
    // but valid for a mayor, normal district or City Park drag.
    auto region=new_barren_city(100);
    region->map.reliefEnabled=true;
    region->tech_level=MAX_TECH_LEVEL;region->total_money=10000000;
    const MapPoint cliff(23,23),other(20,20);
    region->map(cliff)->setTerrain(GROUP_TREE);
    region->map(cliff)->relief=4;
    region->buildConstruction(*ConstructionGroup::getConstructionGroup(GROUP_MARKET),{27,27});
    setWorld(std::move(region));gameview->festive=false;
    world->evolution.setHolidaySnow(false);world->evolution.skyMode=1;
    world->evolution.weatherMode=1;world->evolution.snowCover=0;
    gameview->setZoom(.55f);gameview->show(cliff);gameview->setMapDirty();
    const auto vertices=gameview->reliefSurface(cliff);
    const auto face=(vertices[1]+vertices[2])*.5f+Vector2(0,15*gameview->zoom);
    const auto top=gameview->getScreenPoint(other)-Vector2(0,gameview->tileHeight/2);
    if(gameview->getTile(face)!=MapPoint(-1,-1) || gameview->getTile(face,true)!=cliff ||
       gameview->getTile(top,true)!=other)
      throw std::runtime_error("District cliff-picking fixture did not expose the visible face");
    const auto pointer=[&](Event::Type type,Vector2 pos,bool inside=true) {
      Event e(type);e.inside=inside;e.mousebutton=SDL_BUTTON_LEFT;
      e.mousepos=pos;e.mousemove=Vector2(0,0);gameview->event(e);
    };
    gameview->beginDistrictZone(0);
    pointer(Event::MOUSEBUTTONDOWN,face);
    pointer(Event::MOUSEMOTION,top);
    if(!gameview->districtDrag || gameview->districtStart!=cliff || gameview->districtEnd!=other)
      throw std::runtime_error("Mayor drag from visible cliff did not select its grid cell");
    pointer(Event::MOUSEBUTTONUP,Vector2(-10000,-10000),false);
    if(world->evolution.mayorScope!=0 || gameview->districtDrag ||
       !gameview->inDistrictMode() || gameview->districtFeedback.empty())
      throw std::runtime_error("Invalid mayor release created an area or provided no retry feedback");
    pointer(Event::MOUSEBUTTONDOWN,top);
    pointer(Event::MOUSEMOTION,face);
    gui->draw(*painter);saveUiScreenshot(directory/"mountain-mayor-zone.png");
    pointer(Event::MOUSEBUTTONUP,face);
    const auto& ev=world->evolution;
    if(ev.mayorScope!=2 || ev.mayorX0!=other.x || ev.mayorY0!=other.y ||
       ev.mayorX1!=cliff.x || ev.mayorY1!=cliff.y)
      throw std::runtime_error("Mayor zone release on cliff did not commit the expected bounds");
    closeHallForMap();
    gameview->beginDistrictZone(CityEvolution::DIST_RESIDENTIAL);
    pointer(Event::MOUSEBUTTONDOWN,face);
    pointer(Event::MOUSEMOTION,top);
    pointer(Event::MOUSEBUTTONUP,top);
    if(ev.districts.empty() || ev.districts.back().x0!=other.x || ev.districts.back().y0!=other.y ||
       ev.districts.back().x1!=cliff.x || ev.districts.back().y1!=cliff.y)
      throw std::runtime_error("Residential district did not use the full terrain rectangle");
    closeHallForMap();
    gameview->beginCityPark();
    pointer(Event::MOUSEBUTTONDOWN,face);
    pointer(Event::MOUSEMOTION,top);
    if(!gameview->districtDrag || gameview->districtStart!=cliff || gameview->districtEnd!=other)
      throw std::runtime_error("City Park could not select terrain face");
    gui->draw(*painter);saveUiScreenshot(directory/"mountain-park-range.png");
    gameview->cancelCityPark();
    // Inspect an existing market while the mouse is elsewhere: the green
    // coverage remains anchored to the construction, rather than the pointer.
    queryTool();
    gameview->mouseInGameView=false;
    gameview->show({27,27});getMpsMap().setTile(nullptr);
    gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory/"coverage-existing-clear.png");
    getMpsMap().setTile(world->map({27,27}));
    gameview->setDirty();gui->draw(*painter);
    saveUiScreenshot(directory/"coverage-existing-market.png");
    std::cout<<"PASS native coverage, cliff-face mayor and district selection, and City Park preview"<<std::endl;
  }
  {
    // Real landscape, not only the barren renderer fixture: reproduce the
    // player's large river-delta seed and capture an actual waterfall.
    city_settings settings;settings.with_village=true;settings.natural_relief=true;
    settings.supernatural=true;settings.terrain_seed=3599589605u;
    seedWorldGeneration(settings.terrain_seed);
    auto landscape=new_city(&settings,200);
    MapPoint falls(-1,-1);
    int peak=0,waterfallEdges=0;
    for(const auto& tile:landscape->map) {
      peak=std::max(peak,tile.relief);
      for(auto q:{tile.point.e(),tile.point.s(),tile.point.w(),tile.point.n()})
        if(Terrain::waterfall(landscape->map,tile.point,q)) {
          ++waterfallEdges;
          if(q==tile.point.e()||q==tile.point.s()) falls=tile.point;
        }
    }
    if(peak<20 || waterfallEdges!=2 || !landscape->map.is_visible(falls))
      throw std::runtime_error("Large natural world needs mountains and exactly one wide waterfall");
    const auto castle=landscape->map.castle;
    if(!landscape->map.is_visible(castle))
      throw std::runtime_error("Large natural world missing highland castle");
    setWorld(std::move(landscape));
    gameview->festive=false;world->evolution.setHolidaySnow(false);
    world->evolution.skyMode=1;world->evolution.weatherMode=1;world->evolution.snowCover=0;
    gameview->setZoom(.25f);gameview->show(castle.e(1).s(1));gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory / "mountain-landscape.png");
    // Capture the whole canyon (upper lake, plunge pool and ridges) as
    // well as the close-up animation, at both tested resolutions.
    gameview->setZoom(.32f);gameview->show(falls);gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory / "scenic-canyon.png");
    gameview->setZoom(1.f);gameview->show(falls);
    world->evolution.visualTime=1300;gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory / "waterfall-early.png");
    world->evolution.visualTime=1560;gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory / "waterfall-late.png");
    world->evolution.snowCover=12000;gameview->setZoom(.25f);gameview->show(castle.e(1).s(1));
    gameview->setMapDirty();gui->draw(*painter);
    saveUiScreenshot(directory / "mountain-winter.png");
    std::cout<<"PASS river-delta mountains, waterfall and winter rendering"<<std::endl;
  }


}
#endif
