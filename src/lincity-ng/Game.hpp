/* ---------------------------------------------------------------------- *
 * src/lincity-ng/Game.hpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2005      Matthias Braun <matze@braunis.de>
 * Copyright (C) 2025      David Bears <dbear4q@gmail.com>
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

#ifndef __GAME_HPP__
#define __GAME_HPP__

#include <SDL3/SDL.h>            // for SDL_Window
#include <set>
#include <memory>
#include <functional>
#include <filesystem>
#include <string>                // for unique_ptr
#include <string>                // for string

#include "UserOperation.hpp"     // for UserOperation
#include "gui/Signal.hpp"        // for Signal
#include "lincity/messages.hpp"  // for Message

class ButtonPanel;
class Component;
class ConstructionGroup;
class EconomyGraph;
class GameView;
class HelpWindow;
class LCPBar;
class MapPoint;
class MiniMap;
class MpsFinance;
class MpsMap;
class WindowManager;
class World;

class Game {
public:
    Game(SDL_Window *window);
    ~Game();

    void run();
#ifdef CE_UI_SCREENSHOTS
    void captureUi(const std::filesystem::path& directory);
#endif

    void showHelpWindow(std::string topic);

    World& getWorld() const;
    void setWorld(std::unique_ptr<World>&& world);
    UserOperation& getUserOperation();
    const UserOperation& getUserOperation() const;
    void executeUserOperation(MapPoint point);
    bool offerMineralSurvey(int group);
    /// Called by the map view after the player drew a new district: opens the Districts page and asks for a name.
    void districtDrawn(int index);
    /// Called after the player drew the mayor's work zone on the map.
    void mayorZoneDrawn(int x0, int y0, int x1, int y1);

    Component& getGui() const;
    WindowManager& getWindowManager() const;
    GameView& getGameView() const;
    MiniMap& getMiniMap() const;
    EconomyGraph& getEconomyGraph() const;
    MpsMap& getMpsMap() const;
    MpsFinance& getMpsFinance() const;
    LCPBar& getPBar1() const;
    LCPBar& getPBar2() const;
    ButtonPanel& getButtonPanel() const;

private:
    std::unique_ptr<World> world;

    std::unique_ptr<Component> gui;
    GameView *gameview = nullptr;
    MiniMap *minimap = nullptr;
    EconomyGraph *economygraph = nullptr;
    WindowManager *windowmanager = nullptr;
    MpsMap *mpsmap = nullptr;
    MpsFinance *mpsfinance = nullptr;
    LCPBar *pbar1 = nullptr;
    LCPBar *pbar2 = nullptr;
    ButtonPanel *buttonpanel = nullptr;

    UserOperation userOperation;
    void setUserOperation(const UserOperation& op);
    bool mineralSurveyOpen = false;

    void loadGui();
    void handleMessage(Message::ptr message);

    bool running;
    unsigned long long autosavePlayTime = 0;
    void backToMainMenu();
    void showSaveFailure();
    bool exitWithoutSave = false;
    bool saveExitDialogOpen = false;
    void testAllHelpFiles();
    void quickLoad();
    void quickSave();
    std::unique_ptr<HelpWindow> helpWindow;
    SDL_Window *window;

    void updateDate() const;
    void updateMoney() const;

    void updateTech();
    void showCityAdvisors();
    void showAllAdvice();
    void cityPaper();
    void propertyDesk();
    void propertySites();
    void cityLayers();
    void closeHallForMap();
    void showTransport();
    void showResources();
    void showFreight();
    void showPublicServices();
    void showCityHall(bool mayor = false, const char* page = nullptr);
    int distSel = 0, newDistType = 1, namingDistrict = -1;
    std::string namingBuffer;
    std::function<void()> hallRefresh;
    Component* hallPtr = nullptr;
    void startNaming(int index);
    void focusDistrict(int index);
    void finishNaming(bool save);
    void refreshHall();
    std::set<unsigned short> announcedBuildings;

    struct {
      Signal<> onAccept;
      bool accepted = false;
      bool pending = false;
    } warnBullWater, warnBullShanty, warnBullMonument;
};

#endif


/** @file lincity-ng/Game.hpp */
