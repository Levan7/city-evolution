/* ---------------------------------------------------------------------- *
 * src/lincity-ng/GameCouncil.cpp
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
#include "CityNews.hpp"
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
#include "gui/Image.hpp"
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

void Game::showTransport() {
  if(gui->findComponent("TransportWindow")) return;
  auto panel=dynamic_unique_cast<Window>(loadGUIFile("gui/transport.xml"));auto* w=panel.get();
  auto refresh=[this,w]() {
    world->transit.update(*world,false);auto& t=world->transit;
    const char* labels[]={"Bus","Rail","Underground","Elevated","Cable car"};
    for(int i=0;i<TransitSystem::MODE_COUNT;++i) {
      getParagraph(*w, "Fare" + std::to_string(i==TransitSystem::CABLE?5:i))->setText("$" + std::to_string(t.fares[i]) + " / trip");
    }
    for(int i=0;i<TransitSystem::MODE_COUNT;++i) {
      getParagraph(*w, ("TransitMode"+std::to_string(i==TransitSystem::CABLE?5:i)).c_str())->setText(
        std::string(labels[i])+": "+std::to_string(t.passengers[i])+" trips/month | "+
        std::to_string(t.connected[i])+" connected | "+std::to_string(t.disconnected[i])+
        " disconnected | "+std::to_string(t.unstaffed[i])+" unstaffed");
    }
    getParagraph(*w,"TransitSummary")->setText(std::to_string(t.servedHomes.size())+" homes with job access | Shopping trips "+std::to_string(std::accumulate(t.shoppingTrips.begin(),t.shoppingTrips.end(),0))+"/month | Fares about $"+std::to_string(t.faresMonth)+"/month");
    int airports = 0, operating = 0;
    for(const auto* building : world->map.constructions)
      if(!building->isDead() && building->constructionGroup->group == GROUP_AIRPORT) {
        ++airports;
        operating += static_cast<const CityBusiness*>(building)->operating;
      }
    getParagraph(*w,"TransitMode4")->setText("Regional airports: " + std::to_string(operating)
      + " operating / " + std::to_string(airports) + " built | " + std::to_string(world->evolution.ticketsPerDay()) + " tickets per active airport/day");
    getParagraph(*w,"Fare4")->setText("$" + std::to_string(world->evolution.airportFare));
    const char* views[]={"Normal city view","Show all transit","Underground track view","Elevated track view","Cable line view"};
    getButton(*w,"TransitView")->setCaptionText(views[std::clamp(t.view,0,4)]);
    getGameView().setMapDirty();getGameView().setDirty();
  };
  for(int mode=0; mode<TransitSystem::MODE_COUNT; ++mode) {
    auto change = [this, refresh, mode](int amount) {
      auto& fare = world->transit.fares[mode];
      fare = std::clamp(fare + amount, 0, TransitSystem::MaxFare);
      refresh();
    };
    getButton(*w,"FareDown" + std::to_string(mode==TransitSystem::CABLE?5:mode))->clicked.connect([change](Button*) {change(-1);});
    getButton(*w,"FareUp" + std::to_string(mode==TransitSystem::CABLE?5:mode))->clicked.connect([change](Button*) {change(1);});
  }
  auto changeAirFare = [this,refresh](int amount) {
    auto& fare = world->evolution.airportFare;
    fare = std::clamp(fare + amount, 0, CityEvolution::maxAirportFare);
    refresh();
  };
  getButton(*w,"FareDown4")->clicked.connect([changeAirFare](Button*) {changeAirFare(-1);});
  getButton(*w,"FareUp4")->clicked.connect([changeAirFare](Button*) {changeAirFare(1);});
  getButton(*w,"TransitView")->clicked.connect([this,refresh](Button*) {world->transit.view=(world->transit.view+1)%5;refresh();});
  getButton(*w,"TransitRefresh")->clicked.connect([refresh](Button*) {refresh();});
  getButton(*w,"TransitFreight")->clicked.connect([this](Button*) {showFreight();});
  getButton(*w,"TransitClose")->clicked.connect([this,w](Button*) {windowmanager->removeWindow(w);});
  windowmanager->addWindow(std::move(panel));refresh();
}

void Game::showCityHall(bool mayor, const char* page) {
  if(auto* existing = gui->findComponent("CityHall")) {
    auto* pages = dynamic_cast<SwitchComponent*>(existing->findComponent("HallPages"));
    if(pages && mayor) pages->switchComponent("MayorPage");
    if(pages && page) pages->switchComponent(page);
    return;
  }
  auto hall = dynamic_unique_cast<Window>(loadGUIFile("gui/cityhall.xml"));
  Window* w = hall.get();
  auto refresh = [this, w]() {
    const auto& e = world->evolution;
    getButton(*w,"TaxReferendum")->setCaptionText(e.taxReferendum ? "Withdraw tax proposal" :
      e.incomeTaxLimit >= CityEvolution::MaxTaxLimit ? "Maximum tax limit reached" :
      "Propose " + std::to_string(e.incomeTaxLimit + 10) + "% income tax limit");
    getParagraph(*w,"TaxMandate")->setText("Income tax limit " + std::to_string(e.incomeTaxLimit)
      + "%  |  Approval of 60% passes a proposal. Below 50% restores the 30% limit.");
    const char* focus=CityEvolution::focusName(e.planFocus);
    getButton(*w,"PlanFocus")->setCaptionText(e.planState==CityEvolution::PLAN_PROPOSED ? std::string("Focus: ")+focus : std::string("Focus locked: ")+focus);
    const std::string seasonName = CityEvolution::seasonName(e.displaySeason());
    const std::string tempo = e.holidaySnow ? "Holiday winter" :
      e.quickSeasons ? "Quick: " + seasonName + " (2 min)" :
      e.seasonChoice >= 0 ? "Fixed: " + seasonName :
      "Auto: " + seasonName + (e.seasonClock < 4*CityEvolution::hourMs ? " (1 h)" : " (2 h)");
    getButton(*w,"SeasonTempo")->setCaptionText(tempo);
    getButton(*w,"WeatherControl")->setCaptionText(e.holidaySnow ? "Weather: Holiday snow" :
      e.weatherMode==5 ? "Weather: Snow" :
      e.weatherMode==1 ? "Weather: Clear" : "Weather: Automatic");
    getButton(*w,"PedestrianControl")->setCaptionText(e.pedestrians?"People visible - hide":"People hidden - show");
    getParagraph(*w,"CivicSummary")->setText("Happy people: " + std::to_string(e.approval)
      + "% | Homes with electricity: " + std::to_string(e.poweredHomes) + "/" + std::to_string(e.homes));
    getParagraph(*w,"ElectionSummary")->setText("Past elections: " + std::to_string(e.electionCount)
      + " | Last result: " + std::to_string(e.lastVote) + "% | Next in " + std::to_string(std::max(0,e.nextElection-world->total_time)) + " days");
    getParagraph(*w,"EconomySummary")->setText("Businesses: " + std::to_string(e.operatingBusinesses)
      + " working | " + std::to_string(e.newJobs) + " jobs | " + std::to_string(e.amenities) + " amenities");
    const char* eventNames[] = {"No regional alert", "Heat wave", "River flooding", "Grid outage"};
    getParagraph(*w, "RegionalGoals")->setText(regionalGoals(*world));
    getParagraph(*w, "ClockExplanation")->setText(std::string(eventNames[regionalEvent(*world, world->total_time)]) +
      ". Visitor demand " + std::to_string(e.visitorDemand) +
      ". Grid trade " + std::to_string(gridTradePrice(*world)) + "¢ per unit.");
    getParagraph(*w,"AtmosphereSummary")->setText("Spiritual wellbeing: "+std::to_string(e.spiritualCoverage)+"% homes | "+std::to_string(e.churchesWorking)+" churches open. Sunlight for solar: "+std::to_string(e.solarPercent())+"%.");
    {
      const bool on=e.mayorMode!=0;
      getParagraph(*w,"MayorOn")->setText(on?"THE MAYOR IS ON: he builds inside his area and budget":"");
      getParagraph(*w,"MayorOff")->setText(on?"":"THE MAYOR IS OFF: he only gives advice and builds nothing");
      getButton(*w,"MayorToggle")->setCaptionText(on?"Turn the mayor OFF":"Turn the mayor ON");
      getParagraph(*w,"MayorScopeText")->setText("Works in: "+e.mayorScopeText()+(e.mayorScope==0?"":". Outlined in pink on the map."));
      static const char* paceNames[]={"careful","normal","fast"};
      const bool running=e.planState==CityEvolution::PLAN_ACTIVE;
      getParagraph(*w,"MayorBudgetText")->setText(running ?
        "Plan budget: $"+std::to_string(e.planBudgetYear)+" per year. Mayor spent $"+std::to_string(e.mayorSpent)+" this year. "+e.planProgress(*world)
        : e.fullAutonomy
        ? "Full control (annual cap inactive): cash $"+std::to_string(world->total_money)
          +"; adaptive reserve; up to 6 buildings and 30 street tiles per month."
        : "Budget: $"+std::to_string(e.mayorBudget)+" a year (spent $"+std::to_string(e.mayorSpent)
          +"). Pace "+paceNames[std::clamp(e.mayorPace,1,3)-1]+": up to "+std::to_string(e.mayorBuildingsPerMonth())+" buildings and "
          +std::to_string(e.mayorRoadTilesPerMonth())+" road tiles a month. Keeps $25,000 safe.");
      getButton(*w,"MayorBudgetDown")->setCaptionText(running?"Lower plan budget":e.fullAutonomy?"Annual cap inactive (full control)":"Lower annual cap: $"+std::to_string(e.mayorBudget));
      getButton(*w,"MayorBudgetUp")->setCaptionText(running?"Raise plan budget":e.fullAutonomy?"Uses cash minus reserve":"Raise annual cap: $"+std::to_string(e.mayorBudget));
      getButton(*w,"MayorFullAutonomy")->setCaptionText(e.fullAutonomy&&e.mayorMode?"Full autonomy: ON":"Full autonomy: OFF");
      getParagraph(*w,"MayorReport")->setText(e.mayorReport);
      getButton(*w,"MayorPace")->setCaptionText(std::string("Pace: ")+paceNames[std::clamp(e.mayorPace,1,3)-1]);
      getButton(*w,"MayorScopeDistrict")->setCaptionText(e.mayorScope==1 && e.mayorDistrict>=0 && e.mayorDistrict<int(e.districts.size()) ? "Area: "+e.districts[e.mayorDistrict].name.substr(0,22)
        : e.mayorScope==2 ? "Area: drawn zone" : "Area: whole city");
      getButton(*w,"MayorServices")->setCaptionText(std::string("Basic services: ")+(e.mayorServices?"allowed":"blocked"));
      getButton(*w,"MayorParks")->setCaptionText(std::string("Parks: ")+(e.mayorParks?"allowed":"blocked"));
      getButton(*w,"MayorRoads")->setCaptionText(std::string("Roads: ")+(e.mayorRoads?"allowed":"blocked"));
      getParagraph(*w,"CityLine")->setText(namingDistrict==-2 ? "City name: "+namingBuffer+"_   (type, Enter = save, Esc = cancel)"
        : "City: "+(e.cityName.empty()?std::string("(no name yet)"):e.cityName)+"   |   Happy people: "+std::to_string(e.approval)+"%   |   Homes with power: "+std::to_string(e.poweredHomes)+"/"+std::to_string(e.homes));
    }
    getParagraph(*w,"WorkHead")->setText("WORKFORCE");
    getParagraph(*w,"AdviceHead")->setText("ADVISORS");
    auto pct=[](int per1000){ return std::to_string(per1000/10)+"%"; };
    getParagraph(*w,"WorkTech")->setText("Technicians (trained by schools): "+std::to_string(e.technicians)+" live here, "
      +std::to_string(e.techNeed)+" needed"+(e.techNeed?" ("+pct(e.techCoverage)+" staffed)":""));
    getParagraph(*w,"WorkEng")->setText("Engineers (trained by universities): "+std::to_string(e.engineers)+" live here, "
      +std::to_string(e.engNeed)+" needed"+(e.engNeed?" ("+pct(e.engCoverage)+" staffed)":""));
    getParagraph(*w,"WorkCampus")->setText(e.campuses ? std::to_string(e.campuses)+" technology campus(es) running at "+pct(e.campusSpeed())+" speed"
      : "No technology campus yet. It needs "+std::to_string(CityEvolution::CAMPUS_ENGINEERS)+" engineers and "+std::to_string(CityEvolution::CAMPUS_TECHS)+" technicians each.");
    getParagraph(*w,"WorkTrain")->setText("Last month: +"+std::to_string(e.techTrainedMonth)+" technicians, +"+std::to_string(e.engTrainedMonth)
      +" engineers trained; "+std::to_string(e.skilledLeftMonth)+" skilled people left.");
    {
      auto lines=e.planLines(*world);
      const char* ids[]={"PlanL1","PlanL2","PlanL3","PlanL4","PlanL5"};
      for(int i=0;i<5;++i) getParagraph(*w,ids[i])->setText(i<int(lines.size())?lines[i]:"");
      const bool proposed=e.planState==CityEvolution::PLAN_PROPOSED, active=e.planState==CityEvolution::PLAN_ACTIVE;
      getButton(*w,"PlanApprove")->setCaptionText(proposed?"Approve plan":active?"Plan is running":"Approve plan (none yet)");
      getButton(*w,"PlanReject")->setCaptionText(proposed?"Reject plan":active?"Reject plan (already running)":"Reject plan (none yet)");
      getButton(*w,"PlanAuto")->setCaptionText(std::string("Auto-approve plans: ")+(e.planAuto?(e.mayorMode?"on":"paused"):"off"));
    }
    {
      const auto& dl = e.districts;
      distSel = dl.empty() ? 0 : std::clamp(distSel, 0, int(dl.size()) - 1);
      getParagraph(*w,"DistHead")->setText("DISTRICTS: " + std::to_string(dl.size()) + " of " + std::to_string(CityEvolution::MAX_DISTRICTS));
      if(dl.empty()) {
        getParagraph(*w,"DistSel")->setText("No districts yet. Choose a type, press Draw zone, then drag a rectangle on the map.");
        getParagraph(*w,"DistDetail")->setText("A zone may cover buildings you already built. Matching buildings form a cluster with real bonuses.");
        getParagraph(*w,"DistList")->setText("");
      } else {
        getParagraph(*w,"DistSel")->setText("Selected " + std::to_string(distSel + 1) + " of " + std::to_string(dl.size()) + ": " + dl[distSel].name
          + " [" + CityEvolution::districtTypeName(dl[distSel].type) + "]");
        getParagraph(*w,"DistDetail")->setText(e.describeDistrict(distSel));
        std::string all="Use Previous and Next to inspect each district.";
        getParagraph(*w,"DistList")->setText(all);
      }
      getParagraph(*w,"DistNaming")->setText((namingDistrict >= 0) ? "Name: " + namingBuffer + "_    (type, Enter = save, Esc = cancel)"
        : "Map outlines: residential mint green, historic gold, industrial orange, technology blue, farming green, trade yellow, university purple.");
      getButton(*w,"DistToggleOutlines")->setCaptionText(e.districtOutlines?"Hide district outlines":"Show district outlines");
      getButton(*w,"DistNewType")->setCaptionText(std::string("New zone type: ") + CityEvolution::districtTypeName(newDistType));
    }
    auto advice=e.advise(*world);
    const char* tags[]={"[Note] ","[Warning] ","[URGENT] "};
    for(int i=0;i<2;++i) {
      auto* para=getParagraph(*w,("Advice"+std::to_string(i+1)).c_str());
      if(i<int(advice.size())) para->setText(std::string(tags[std::clamp(advice[i].severity,0,2)])+advice[i].title+": "+advice[i].text);
      else para->setText("");
    }
    if(auto* scroll=dynamic_cast<ScrollView*>(w->findComponent("CouncilAdviceScroll")))
      scroll->refreshContent();

  };
  refresh();
  hallRefresh = refresh; hallPtr = w;
  auto close = [this,w]() { if(namingDistrict != -1) finishNaming(true); windowmanager->removeWindow(w); };
  getButton(*w,"CityServices")->clicked.connect([this,close](Button*) { close();showPublicServices(); });
  getButton(*w,"CityClose")->clicked.connect([close](Button*) { close(); });
  getButton(*w,"PedestrianControl")->clicked.connect([this,refresh](Button*) {
    world->evolution.pedestrians = !world->evolution.pedestrians;
    getGameView().printStatusMessage(world->evolution.pedestrians ? "Pedestrians on" : "Pedestrians off");
    refresh(); getGameView().setDirty();
  });
  auto* pages=dynamic_cast<SwitchComponent*>(w->findComponent("HallPages"));
  if(mayor && pages) pages->switchComponent("MayorPage");
  if(page && pages) pages->switchComponent(page);
  for(auto entry : {std::pair<const char*,const char*>{"CouncilTab","CouncilPage"},{"DistrictsTab","DistrictsPage"},{"PlanTab","PlanPage"},{"WeatherTab","WeatherPage"},{"MayorTab","MayorPage"}})
    getButton(*w,entry.first)->clicked.connect([pages,entry](Button*) {pages->switchComponent(entry.second);});
  getButton(*w,"DistToggleOutlines")->clicked.connect([this,refresh](Button*) {world->evolution.districtOutlines=!world->evolution.districtOutlines;refresh();getGameView().setDirty();});
  getButton(*w,"DistNewType")->clicked.connect([this,refresh](Button*) {newDistType=newDistType%CityEvolution::DIST_RESIDENTIAL+1;refresh();});
  getButton(*w,"DistNew")->clicked.connect([this,w](Button*) {
    if(namingDistrict != -1) finishNaming(true);
    windowmanager->removeWindow(w); hallPtr = nullptr;
    getGameView().beginDistrictZone(newDistType);
  });
  getButton(*w,"DistPrev")->clicked.connect([this,refresh](Button*) {int n=int(world->evolution.districts.size());if(n){distSel=(distSel+n-1)%n;focusDistrict(distSel);}refresh();});
  getButton(*w,"DistNext")->clicked.connect([this,refresh](Button*) {int n=int(world->evolution.districts.size());if(n){distSel=(distSel+1)%n;focusDistrict(distSel);}refresh();});
  getButton(*w,"DistRename")->clicked.connect([this](Button*) {if(!world->evolution.districts.empty()) startNaming(distSel);});
  getButton(*w,"DistRetype")->clicked.connect([this,refresh](Button*) {world->evolution.retypeDistrict(*world,distSel,newDistType);refresh();getGameView().setDirty();});
  getButton(*w,"DistDelete")->clicked.connect([this,refresh](Button*) {
    if(namingDistrict != -1) finishNaming(false);
    world->evolution.removeDistrict(distSel); distSel=std::max(0,distSel-1); refresh(); getGameView().setDirty();});
  getButton(*w,"PlanApprove")->clicked.connect([this,refresh](Button*) {world->evolution.approvePlan(*world);refresh();});
  getButton(*w,"PlanReject")->clicked.connect([this,refresh](Button*) {world->evolution.rejectPlan(*world);refresh();});
  getButton(*w,"PlanFocus")->clicked.connect([this,refresh](Button*) {auto& e=world->evolution;
    if(e.planState!=CityEvolution::PLAN_PROPOSED)
      getGameView().printStatusMessage("Focus changes apply to a proposed plan. The active plan keeps its agreed targets.");
    else { e.changePlanFocus(*world); getGameView().printStatusMessage("Plan focus changed; review the new targets before approval."); }
    refresh();});
  getButton(*w,"PlanAuto")->clicked.connect([this,refresh](Button*) {auto& e=world->evolution;e.planAuto=!e.planAuto;if(e.planAuto&&e.mayorMode&&e.planState==CityEvolution::PLAN_PROPOSED)e.approvePlan(*world);refresh();});
  getButton(*w,"PlanBudgetDown")->clicked.connect([this,refresh](Button*) {auto& e=world->evolution;e.adjustPlanBudget(*world,-std::max(5000,e.planBudgetYear/10));refresh();});
  getButton(*w,"PlanBudgetUp")->clicked.connect([this,refresh](Button*) {auto& e=world->evolution;e.adjustPlanBudget(*world,std::max(5000,e.planBudgetYear/10));refresh();});
  getButton(*w,"MayorFullAutonomy")->clicked.connect([this,refresh](Button*){auto& e=world->evolution;e.setFullAutonomy(*world,!(e.fullAutonomy&&e.mayorMode));refresh();});
  getButton(*w,"MayorToggle")->clicked.connect([this,refresh](Button*) {
    auto& e=world->evolution; e.mayorMode = e.mayorMode==0 ? 2 : 0; if(!e.mayorMode)e.fullAutonomy=false;
    getGameView().printStatusMessage(e.mayorMode ? "The mayor is ON." : "The mayor is OFF: advice only.");
    refresh(); getGameView().setDirty();
  });
  getButton(*w,"MayorScopeDistrict")->clicked.connect([this,refresh](Button*) {
    auto& e=world->evolution; const int n=int(e.districts.size());
    // whole city -> district 1 -> ... -> district n -> whole city
    if(e.mayorScope==1 && e.mayorDistrict+1<n) { e.setMayorScopeDistrict(e.mayorDistrict+1); focusDistrict(e.mayorDistrict); }
    else if(e.mayorScope!=1 && n>0) { e.setMayorScopeDistrict(0); focusDistrict(0); }
    else e.setMayorScopeCity();
    refresh(); getGameView().setDirty();
  });
  getButton(*w,"MayorScopeZone")->clicked.connect([this,w](Button*) {
    windowmanager->removeWindow(w); hallPtr = nullptr;
    getGameView().beginDistrictZone(0); // 0 = zone for the mayor
  });
  getButton(*w,"MayorPace")->clicked.connect([this,refresh](Button*) {auto& e=world->evolution;e.mayorPace=e.mayorPace%3+1;refresh();});
  getButton(*w,"MayorBudgetDown")->clicked.connect([this,refresh](Button*) {
    auto& e=world->evolution; if(e.planState==CityEvolution::PLAN_ACTIVE) {
      e.adjustPlanBudget(*world,-std::max(5000,e.planBudgetYear/10));
      refresh();
      return;
    }
    if(e.fullAutonomy){getGameView().printStatusMessage("Annual cap applies in limited control. Full autonomy uses available cash minus its reserve.");return;} static const int steps[]={5000,10000,25000,50000,100000,250000,500000,1000000};
    int i=0; for(int k=0;k<8;++k) if(steps[k]<e.mayorBudget) i=k; e.mayorBudget=steps[std::max(0,i)]; if(e.mayorBudget>=steps[0]&&steps[0]>=e.mayorBudget) e.mayorBudget=steps[0]; refresh(); });
  getButton(*w,"MayorBudgetUp")->clicked.connect([this,refresh](Button*) {
    auto& e=world->evolution; if(e.planState==CityEvolution::PLAN_ACTIVE) {
      e.adjustPlanBudget(*world,std::max(5000,e.planBudgetYear/10));
      refresh();
      return;
    }
    if(e.fullAutonomy){getGameView().printStatusMessage("Annual cap applies in limited control. Full autonomy uses available cash minus its reserve.");return;} static const int steps[]={5000,10000,25000,50000,100000,250000,500000,1000000};
    for(int k=0;k<8;++k) if(steps[k]>e.mayorBudget) {e.mayorBudget=steps[k];break;} refresh(); });
  getButton(*w,"MayorServices")->clicked.connect([this,refresh](Button*) {world->evolution.mayorServices=!world->evolution.mayorServices;refresh();});
  getButton(*w,"MayorParks")->clicked.connect([this,refresh](Button*) {world->evolution.mayorParks=!world->evolution.mayorParks;refresh();});
  getButton(*w,"MayorRoads")->clicked.connect([this,refresh](Button*) {world->evolution.mayorRoads=!world->evolution.mayorRoads;refresh();});
  getButton(*w,"TaxReferendum")->clicked.connect([this,refresh](Button*) {
    auto& e = world->evolution;
    if(e.incomeTaxLimit < CityEvolution::MaxTaxLimit) e.taxReferendum = !e.taxReferendum;
    refresh();
  });
  getButton(*w,"RenameCity")->clicked.connect([this](Button*) {startNaming(-2);});
  getButton(*w,"CityPaper")->clicked.connect([this](Button*) {cityPaper();});
  getButton(*w,"ResourcesReport")->clicked.connect([this](Button*) {showResources();});
  getButton(*w,"SeasonTempo")->clicked.connect([this,refresh](Button*) {
    auto& climate=world->evolution;
    if(climate.holidaySnow) return;
    if(climate.quickSeasons) {
      climate.quickSeasons=false;
      climate.seasonChoice=-1;
    } else if(climate.seasonChoice==0) {
      climate.quickSeasons=true;
      climate.quickSeasonClock=0;
      climate.seasonChoice=-1;
    } else {
      climate.seasonChoice=climate.seasonChoice<0 ? 1 : (climate.seasonChoice+1)%4;
    }
    refresh();
    getGameView().setMapDirty();
  });
  getButton(*w,"WeatherControl")->clicked.connect([this,refresh](Button*) {
    auto& climate=world->evolution;
    if(climate.holidaySnow) { refresh(); return; }
    auto& mode=climate.weatherMode;
    mode=mode==0 ? 5 : mode==5 ? 1 : 0;
    refresh();
    getGameView().setMapDirty();
    getGameView().setDirty();
  });
  getButton(*w,"PropertyDesk")->clicked.connect([this](Button*) {propertyDesk();});
  getButton(*w,"CityLayers")->clicked.connect([this](Button*) {cityLayers();});
  getButton(*w,"AllAdvice")->clicked.connect([this](Button*) {showCityAdvisors();});
  windowmanager->addWindow(std::move(hall));
}

void Game::focusDistrict(int index) {
  if(index < 0 || index >= int(world->evolution.districts.size())) return;
  const auto& d = world->evolution.districts[index];
  getGameView().show(MapPoint((d.x0 + d.x1) / 2, (d.y0 + d.y1) / 2));
}

void Game::refreshHall() {
  if(hallRefresh && hallPtr && gui->findComponent("CityHall") == hallPtr) hallRefresh();
}

void Game::startNaming(int index) {
  if(index != -2 && (index < 0 || index >= int(world->evolution.districts.size()))) return;
  namingDistrict = index; namingBuffer.clear();
  SDL_StartTextInput(window);
  refreshHall();
}

void Game::finishNaming(bool save) {
  if(namingDistrict == -1) return;
  if(save && !namingBuffer.empty()) {
    if(namingDistrict == -2) {
      world->evolution.renameCity(namingBuffer);
      SDL_SetWindowTitle(window, ("City Evolution - " + world->evolution.cityName).c_str());
    } else world->evolution.renameDistrict(namingDistrict, namingBuffer);
  }
  namingDistrict = -1; namingBuffer.clear();
  SDL_StopTextInput(window);
  refreshHall(); getGameView().setDirty();
}

void Game::mayorZoneDrawn(int x0, int y0, int x1, int y1) {
  world->evolution.setMayorScopeZone(*world, x0, y0, x1, y1);
  showCityHall(true);
  refreshHall();
}

void Game::districtDrawn(int index) {
  distSel = index;
  showCityHall(false, "DistrictsPage");
  startNaming(index);
}

void Game::closeHallForMap() {
  if(auto* roster=dynamic_cast<Window*>(gui->findComponent("AdvisorList")))
    windowmanager->removeWindow(roster);
  if(hallPtr && gui->findComponent("CityHall")==hallPtr) {
    if(namingDistrict!=-1) finishNaming(true);
    windowmanager->removeWindow(static_cast<Window*>(hallPtr));
    hallPtr=nullptr;
  }
  getButtonPanel().selectQueryTool();
}

void Game::cityLayers() {
  DialogBuilder dialog;
  dialog.titleText("Map overlays").buttonSet(DialogBuilder::ButtonSet::OK);
  dialog.messageAddText("Select a view below. Choose Normal view to clear the overlay.");
  dialog.messageAddText("Building development responds automatically to local services and demand.");
  for(int layer=0;layer<GameView::layerCount;++layer) {
    dialog.messageAddAction(GameView::layerName(layer),[this,layer] {
      closeHallForMap();
      getGameView().chooseLayer(layer);
    });
  }
  dialog.messageAddAction(world->evolution.districtOutlines
      ? "Hide district outlines" : "Show district outlines",[this] {
    world->evolution.districtOutlines=!world->evolution.districtOutlines;
    getGameView().setDirty();
    closeHallForMap();
  });
  dialog.build();
}

void Game::propertyDesk() {
  auto& city = world->evolution;
  city.assessLand(*world);
  auto window = dynamic_unique_cast<Window>(loadGUIFile("gui/property.xml"));
  auto* panel = window.get();
  const auto close = [this,panel](Button*) {windowmanager->removeWindow(panel);};
  getButton(*panel,"PropertyBack")->clicked.connect(close);
  const auto showMap = [this,close](Button* button,int layer) {
    close(button);
    closeHallForMap();
    getGameView().chooseLayer(layer);
  };
  getButton(*panel,"PropertyMap")->clicked.connect([showMap](Button* b) {showMap(b,1);});
  getButton(*panel,"PropertyNormal")->clicked.connect([showMap](Button* b) {showMap(b,0);});
  const auto draw = [this,close](Button* button,int type) {
    close(button);
    closeHallForMap();
    getGameView().chooseLayer(0);
    getGameView().beginDistrictZone(type);
  };
  getButton(*panel,"PropertyGentrify")->clicked.connect([draw](Button* b) {draw(b,CityEvolution::DIST_GENTRIFY);});
  getButton(*panel,"PropertyHistoric")->clicked.connect([draw](Button* b) {draw(b,CityEvolution::DIST_HERITAGE);});
  getButton(*panel,"PropertySites")->clicked.connect([this,close](Button* b) {close(b); propertySites();});
  windowmanager->addWindow(std::move(window));
}

void Game::propertySites() {
  auto& city=world->evolution;
  DialogBuilder desk;
  desk.titleText("Residential sites and redevelopment proposals").buttonSet(DialogBuilder::ButtonSet::OK);
  desk.messageAddText("Select a property to visit it, or review an eligible factory conversion.");
  std::vector<Construction*> homes;
  for(auto* building : world->map.constructions) {
    if(!building->isDead() && GROUP_IS_RESIDENCE(building->constructionGroup->group))
      homes.push_back(building);
  }
  const size_t shown = std::min<size_t>(5,homes.size());
  std::partial_sort(homes.begin(),homes.begin()+shown,homes.end(),[&city](const auto* a,const auto* b) {
    return city.propertyPrice(a->point) > city.propertyPrice(b->point);
  });
  if(shown) desk.messageAddTextBold("Most expensive residential sites");
  else desk.messageAddText("Build housing to see residential value estimates here.");
  const auto visit = [this](MapPoint site) {
    closeHallForMap();
    getGameView().focusLocation(site);
  };
  for(size_t i=0; i<shown; ++i) {
    const auto* home=homes[i];
    const MapPoint site=home->point;
    desk.messageAddAction(home->constructionGroup->name + "  $" +
      std::to_string(city.propertyPrice(site)) + "/tile  " + std::to_string(site.x) +
      ", " + std::to_string(site.y), [visit,site] {visit(site);});
  }
  int proposals=0;
  for(auto* factory : world->map.constructions) {
    if(proposals>=5) break;
    const MapPoint site=factory->point;
    const auto* replacement=city.redevelopmentOption(*world,site);
    if(!replacement) continue;
    ++proposals;
    desk.messageAddAction("Review " + replacement->name + " proposal at " +
      std::to_string(site.x) + ", " + std::to_string(site.y), [this,visit,site] {
      auto* replacement=world->evolution.redevelopmentOption(*world,site);
      if(!replacement) return;
      const int cost=replacement->getCosts(*world) +
        world->map(site)->reportingConstruction->constructionGroup->bul_cost;
      DialogBuilder confirm;
      confirm.titleText("Convert idle factory").buttonSet(DialogBuilder::ButtonSet::OK);
      confirm.messageAddText("Replace the idle factory with " + replacement->name +
        " for $" + std::to_string(cost) + ". This removes the old factory.");
      confirm.messageAddAction("Approve construction", [this,visit,site,replacement] {
        if(world->evolution.redevelopFactory(*world,site,*replacement)) visit(site);
      });
      confirm.build();
    });
  }
  desk.build();
}

void Game::cityPaper() {
  auto panel = dynamic_unique_cast<Window>(loadGUIFile("gui/city-paper.xml"));
  auto* paper = panel.get();
  auto& city = world->evolution;
  const int month = world->total_time / NUMOF_DAYS_IN_MONTH;
  const auto advice = city.advise(*world);
  const auto setText = [paper](const char* id, const std::string& text) {
    getParagraph(*paper,id)->setText(text);
  };
  setText("Edition",(city.cityName.empty() ? std::string("Local edition") : city.cityName) +
    "  •  " + CityEvolution::seasonName(CityEvolution::seasonAt(world->total_time)) +
    "  •  Year " + std::to_string(month/12) + " / Month " + std::to_string(month%12+1));
  setText("Headline",advice.empty() ? "A quiet month at City Hall" : advice.front().title);
  setText("CouncilNews", advice.size()>1 ? advice[1].title + ". " + advice[1].text :
    "Public approval is " + std::to_string(city.approval) + "% this month.");
  setText("Lead",advice.empty() ? "The council reports no urgent problems. Building activity and city finances are reviewed each month." : advice.front().text);
  const auto ledger=world->civic.monthlyFiscal(*world);
  setText("Business","Treasury $" + std::to_string(world->total_money) + ". Monthly receipts $" +
    std::to_string(ledger.revenue) + ", operating costs $" + std::to_string(ledger.operating) + ".");
  setText("Neighbors","Public approval " + std::to_string(city.approval) + "%. Farm yield " +
    std::to_string(CityEvolution::harvestPercent(world->total_time)) + "% of normal this season." +
    (advice.size()>1 ? " " + advice[1].title + "." : ""));
  auto* siteButton=getButton(*paper,"PaperVisit");
  siteButton->setCaptionText("Locate current issues");
  siteButton->clicked.connect([this,paper](Button*) {
    windowmanager->removeWindow(paper);
    DialogBuilder report;
    report.titleText("Current city problems — locate a site").buttonSet(DialogBuilder::ButtonSet::OK);
    const auto& city=world->evolution;
    const auto advice=city.advise(*world);
    if(advice.empty()) report.messageAddText("No current council warnings.");
    for(const auto& a : advice) {
      report.messageAddTextBold(a.title);
      report.messageAddText(a.text);
      for(const auto point : a.locations) {
        if(!world->map.is_visible(point)) continue;
        const auto* building=world->map(point)->reportingConstruction;
        if(!building || building->isDead()) continue;
        const int district=city.districtAt(point.x,point.y);
        std::string label=building->constructionGroup->name+
          (district<0 ? std::string() : " in "+city.districts[district].name)+
          " ("+std::to_string(point.x)+", "+std::to_string(point.y)+")";
        if(a.title=="Homes short of goods" || a.title=="Businesses and services short of goods")
          label+=" — "+std::to_string(building->commodityCount[STUFF_GOODS])+" of "+
            std::to_string(CityEvolution::dailyNeed(*building,STUFF_GOODS))+" goods needed";
        if(a.title=="Goods production blocked") {
          const auto blocker=CityEvolution::supplyBlock(*building);
          if(!blocker.empty()) label+=" — "+blocker;
        }
        report.messageAddAction("Go to "+label,[this,point] {
          closeHallForMap();
          getGameView().focusLocation(point);
        });
      }
    }
    report.build();
  });
  getButton(*paper,"PaperArchive")->clicked.connect([this](Button*) {
    DialogBuilder archive;
    archive.titleText("The City Times — past issues").buttonSet(DialogBuilder::ButtonSet::OK);
    archive.messageAddText("Read past incidents separately from routine monthly statistics. Newest entries first.");
    archive.messageAddAction("News and incidents", [this] {
      DialogBuilder events;
      events.titleText("The City Times — news and incidents").buttonSet(DialogBuilder::ButtonSet::OK);
      const auto items=CityNews::events(world->evolution.news);
      events.messageAddText("Historical events may already be resolved. Open current issues to find active problems.");
      std::string previous;
      for(const auto& item : items) {
        if(item.period!=previous) {
          events.messageAddTextBold(item.period);
          previous=item.period;
        }
        events.messageAddText(item.text);
      }
      if(items.empty()) events.messageAddText("No recorded incidents yet.");
      events.build();
    });
    archive.messageAddAction("Monthly city history", [this] {
      DialogBuilder history;
      history.titleText("The City Times — monthly history").buttonSet(DialogBuilder::ButtonSet::OK);
      bool found=false;
      for(const auto& line : world->evolution.news) {
        const auto edition=CityNews::monthly(line);
        if(edition.date.empty()) continue;
        found=true;
        history.messageAddTextBold(edition.date);
        history.messageAddText(edition.summary);
        history.messageAddText(edition.treasury);
      }
      if(!found) history.messageAddText("The first edition arrives at the monthly review.");
      history.build();
    });
    archive.build();
  });
  windowmanager->addWindow(std::move(panel));
}

void Game::showCityAdvisors() {
  if(gui->findComponent("AdvisorList")) return;
  auto panel=dynamic_unique_cast<Window>(loadGUIFile("gui/advisors.xml"));
  auto* roster=panel.get();
  const auto& e=world->evolution;
  getParagraph(*roster,"CabinetTerm")->setText(e.electionCount==0 ?
    "Founding administration   |   First review at the next election" :
    "Election "+std::to_string(e.electionCount)+"   |   "+std::to_string(e.lastVote)+
    "% approval   |   "+(e.lastVote>=60?"All advisors retained":"Appointments reviewed"));
  auto openPlan=[this]() {
    if(auto* list=dynamic_cast<Window*>(gui->findComponent("AdvisorList")))
      windowmanager->removeWindow(list);
    showCityHall(false,"PlanPage");
    refreshHall();
  };
  auto reports=e.advisorReports(*world);
  for(int i=0;i<DEPARTMENTS;++i) {
    auto& r=reports[i];
    const std::string id=std::to_string(i);
    const std::string file="images/advisors/"+std::to_string(r.portrait)+".png";
    auto* portrait=dynamic_cast<Image*>(roster->findComponent("AdvisorPortrait"+id));
    if(!portrait) throw std::runtime_error("Missing advisor portrait slot "+id);
    portrait->setFile(file);
    getParagraph(*roster,"AdvisorName"+id)->setText(r.name);
    getParagraph(*roster,"AdvisorStatus"+id)->setText(r.severity==2?"URGENT":r.severity==1?"Review needed":"Briefing ready");
    auto* office=getButton(*roster,"AdvisorOffice"+id);
    office->setCaptionText(r.office);
    office->clicked.connect([this,i,file,openPlan,r=std::move(r)](Button*) {
      DialogBuilder dialog;
      dialog.titleText(r.office+" - "+r.name).imageFile(file).buttonSet(DialogBuilder::ButtonSet::OK);
      dialog.messageAddTextBold(r.headline);
      dialog.messageAddText(r.opening);
      dialog.messageAddText(r.recommendation);
      dialog.messageAddTextBold("Department report");
      dialog.messageAddText(r.summary);
      dialog.messageAddText(r.guidance);
      auto& city=world->evolution;
      if(city.planState==CityEvolution::PLAN_ACTIVE) {
        dialog.messageAddAction(std::string("Review active plan - ")+city.focusName(city.planFocus),openPlan);
        dialog.messageAddText(city.planProgress(*world));
      } else {
        dialog.messageAddAction(std::string("Draft plan - ")+city.focusName(r.focus),
          [this,openPlan,focus=r.focus] {
            world->evolution.suggestFocus(*world,focus);
            openPlan();
          });
        dialog.messageAddText("Replaces an unapproved draft. Review costs in Plan. Auto-approval follows your Mayor settings.");
      }
      for(const auto& a:r.issues) {
        dialog.messageAddTextBold(std::string(a.severity==2?"Urgent - ":a.severity==1?"Review - ":"")+a.title);
        dialog.messageAddText(a.text);
        int shown=0;
        for(auto p:a.locations) {
          if(shown==4) break;
          auto* building=world->map(p)->reportingConstruction;
          if(!building) continue;
          const int d=city.districtAt(p.x,p.y);
          auto where=d<0?std::string():" in "+city.districts[d].name;
          dialog.messageAddAction("Go to "+building->constructionGroup->name+where+" ("+
            std::to_string(p.x)+", "+std::to_string(p.y)+")",[this,p] {
              closeHallForMap();
              getGameView().focusLocation(p);
            });
          ++shown;
        }
      }
      const auto tools=getButtonPanel().advisorTools(i);
      dialog.messageAddTextBold("Department tools ("+std::to_string(tools.size())+")");
      for(const auto& entry:tools) dialog.messageAddText(entry);
      dialog.build();
    });
  }
  getButton(*roster,"AdvisorAll")->clicked.connect([this](Button*) {showAllAdvice();});
  getButton(*roster,"AdvisorPlan")->clicked.connect([openPlan](Button*) {openPlan();});
  getButton(*roster,"AdvisorClose")->clicked.connect([this,roster](Button*) {windowmanager->removeWindow(roster);});
  windowmanager->addWindow(std::move(panel));
}

namespace {
std::string percentReady(int value) {
  return value<0?"No demand":std::to_string(value/10)+"."+std::to_string(value%10)+"%";
}
std::string locationName(const Construction& building) {
  return building.constructionGroup->name+" ("+std::to_string(building.point.x)+", "+std::to_string(building.point.y)+")";
}
}

void Game::showResources() {
  DialogBuilder report;
  report.titleText("Resources and workforce").buttonSet(DialogBuilder::ButtonSet::OK);
  int people=0,capacity=0;
  struct Stock { long long total=0,transport=0,stores=0,net=0,need=0,missing=0; int deficient=0; };
  std::array<Stock,STUFF_COUNT> stocks{};
  for(const auto* c:world->map.constructions) {
    if(c->isDead()) continue;
    const int group=c->constructionGroup->group;
    if(const auto* home=dynamic_cast<const Residence*>(c)) {
      people+=home->local_population;
      capacity+=home->max_population;
    }
    const bool route=c->flags&FLAG_IS_TRANSPORT;
    const bool store=group==GROUP_MARKET || isWarehouseGroup(group) || group==GROUP_PORT;
    const bool usable=!(c->flags&FLAG_EVACUATE) && !world->civic.burningAt(c->point.y*world->map.len()+c->point.x);
    for(Commodity item=STUFF_INIT;item<STUFF_COUNT;++item) {
      auto& s=stocks[item];
      const int amount=c->commodityCount[item];
      s.total+=amount;
      if(route) s.transport+=amount;
      else if(store) s.stores+=amount;
      s.net+=c->commodityProdPrev[item];
      if(!usable || !c->localTradeRule(item).take) continue;
      const int need=CityEvolution::dailyNeed(*c,item);
      if(need<=0) continue;
      s.need+=need;
      s.missing+=need-std::clamp(amount,0,need);
      s.deficient+=amount<need;
    }
  }
  report.messageAddTextBold("People and daily supply");
  report.messageAddText(std::to_string(people)+" housed / "+std::to_string(capacity)+" housing places; "+
    std::to_string(world->people_pool)+" people seeking homes. Last month average jobless residents: "+
    std::to_string(world->stats.population.unemployed_m.stat/NUMOF_DAYS_IN_MONTH)+".");
  report.messageAddText("Labor ready: "+percentReady(CityEvolution::laborReadiness(*world))+
    " | Goods ready: "+percentReady(CityEvolution::goodsReadiness(*world))+
    ". Labor is a daily resource, not a count of people.");
  report.messageAddAction("Inspect goods and freight deliveries",[this]{showFreight();});
  report.messageAddTextBold("All commodity stocks");
  report.messageAddText("Transport = roads/rails. Stores = markets, warehouses and ports. Net is the recorded last-month production/consumption balance, not imports minus exports. Need is the next operating day or batch at actual consumers.");
  for(Commodity item=STUFF_INIT;item<STUFF_COUNT;++item) {
    const auto& s=stocks[item];
    report.messageAddTextBold(std::string(commodityName(item))+" — "+std::to_string(s.total));
    report.messageAddText("Transport "+std::to_string(s.transport)+" | Stores "+std::to_string(s.stores)+
      " | Other buildings "+std::to_string(s.total-s.transport-s.stores)+
      " | Last month net "+std::to_string(s.net));
    if(s.need) report.messageAddText("Next batch: "+std::to_string(s.need-s.missing)+"/"+
      std::to_string(s.need)+" ready; "+std::to_string(s.deficient)+" buildings short.");
  }
  report.build();
}

void Game::showFreight() {
  DialogBuilder report;
  report.titleText("Goods and freight inspector").buttonSet(DialogBuilder::ButtonSet::OK);
  report.messageAddText("Goods ready: "+percentReady(CityEvolution::goodsReadiness(*world))+
    " | Labor ready: "+percentReady(CityEvolution::laborReadiness(*world)));
  report.messageAddAction("Open all resource stocks",[this]{showResources();});
  const auto& f=world->freightDiagnostics;
  report.messageAddTextBold("Warehouse route utilization");
  if(f.day<0) report.messageAddText("No recorded deliveries yet. Run the simulation for one day.");
  else {
    report.messageAddText("Last measured day "+std::to_string(f.day)+": "+std::to_string(f.connected)+"/"+
      std::to_string(f.warehouses)+" available freight facilities connected. Utilization covers the latest warehouse pass on used route tiles only; local carts are separate.");
    for(auto item:freightCommodities) {
      if(!f.byRoute[item] && !f.byCart[item]) continue;
      report.messageAddText(std::string(commodityName(item))+": "+std::to_string(f.byRoute[item])+
        " routed, "+std::to_string(f.byCart[item])+" by local cart; "+
        (f.routeCapacity[item]?std::to_string(f.routeUsed[item]*100/f.routeCapacity[item])+"% used route capacity":"no routed capacity")+
        ", "+std::to_string(f.saturatedTiles[item])+" saturated tiles.");
    }
  }
  auto focus=[this](MapPoint p) {
    if(auto* transport=dynamic_cast<Window*>(gui->findComponent("TransportWindow")))
      windowmanager->removeWindow(transport);
    closeHallForMap();
    getGameView().focusLocation(p);
  };
  report.messageAddTextBold("Consumer shortages — select a building");
  int links=0;
  const auto advice=world->evolution.advise(*world);
  for(const auto& a:advice) {
    if(a.title!="Homes short of goods" && a.title!="Businesses and services short of goods" &&
       a.title!="Buildings short of labor" && a.title!="Goods production blocked") continue;
    report.messageAddText(a.title+": "+a.text);
    int shown=0;
    for(auto p:a.locations) {
      if(!world->map.is_visible(p)) continue;
      const auto* building=world->map(p)->reportingConstruction;
      if(!building || building->isDead()) continue;
      if(shown>=12) continue;
      ++shown; ++links;
      report.messageAddAction("Inspect "+locationName(*building),[focus,p]{focus(p);});
    }
    if(a.locations.size()>static_cast<size_t>(shown)) report.messageAddText("Showing the first "+std::to_string(shown)+" locations; see Advisors for all affected sites.");
  }
  if(!links) report.messageAddText("No essential goods or labor shortage reported.");
  report.messageAddTextBold("Stations — next operating day");
  int stationWarnings=0, facilities=0;
  for(const auto* building:world->map.constructions) {
    if(building->isDead()) continue;
    if(const auto* stop=dynamic_cast<const TransitFacility*>(building)) {
      const bool bus=stop->mode()==TransitSystem::BUS;
      if(stop->hasOperatingSupplies()) continue;
      ++stationWarnings;
      if(stationWarnings<=16) {
        const auto p=stop->point;
        report.messageAddAction(locationName(*stop)+": labor "+std::to_string(stop->commodityCount[STUFF_LABOR])+
          "/"+std::to_string(bus?2:8)+(bus?"":"; electricity "+std::to_string(stop->commodityCount[STUFF_LOVOLT])+"/15"),
          [focus,p]{focus(p);});
      }
    }
  }
  if(!stationWarnings) report.messageAddText("No station currently below its next-day supply requirement.");
  else report.messageAddText(std::to_string(stationWarnings)+" station(s) below daily supply. Power, workers, route continuity and fares all affect service.");
  report.messageAddTextBold("Markets, freight stores and ports");
  for(const auto* building:world->map.constructions) {
    if(building->isDead()) continue;
    const int group=building->constructionGroup->group;
    if(group!=GROUP_MARKET && group!=GROUP_PORT && !isWarehouseGroup(group)) continue;
    if(++facilities>30) continue;
    const auto p=building->point;
    std::string detail=" | Goods "+std::to_string(building->commodityCount[STUFF_GOODS])+
      " / "+std::to_string(building->localTradeRule(STUFF_GOODS).maxload);
    if(group==GROUP_MARKET) detail+=" | Labor "+std::to_string(building->commodityCount[STUFF_LABOR])+
      "/"+std::to_string(static_cast<const Market*>(building)->labor);
    if(isWarehouseGroup(group) && f.day>=0) {
      const auto& warehouse=static_cast<const CityBusiness&>(*building);
      detail+=warehouse.freightSurveyed ? (warehouse.freightHasBuyer?" | Buyers found":" | No buyer found") : " | No route surveyed";
    }
    if(group==GROUP_PORT) {
      int imports=0,exports=0;
      for(auto item:freightCommodities) {
        const auto& order=static_cast<const Port*>(building)->commodityRuleCount[item];
        imports+=order.take && world->tradeRule[item].take;
        exports+=order.give && world->tradeRule[item].give;
      }
      detail+=" | "+std::to_string(imports)+" import / "+std::to_string(exports)+" export orders enabled";
    }
    report.messageAddAction(locationName(*building)+detail,[focus,p]{focus(p);});
  }
  if(!facilities) report.messageAddText("Build a market, warehouse or port to distribute resources.");
  else if(facilities>30) report.messageAddText("Showing 30 of "+std::to_string(facilities)+" facilities.");
  report.build();
}

void Game::showAllAdvice() {
  DialogBuilder dialog;
  dialog.titleText("City advisors").buttonSet(DialogBuilder::ButtonSet::OK);
  dialog.messageAddText("City Steward: elections report public approval and never remove your building control.");
  const auto& e = world->evolution;
  dialog.messageAddText("Approval " + std::to_string(e.approval) + "%.");
  if(world->stats.groupCount[GROUP_SOLAR_POWER] || world->stats.groupCount[GROUP_SOLAR_FARM])
    dialog.messageAddText("Sunlight allows solar plants to produce up to " + std::to_string(e.solarPercent())
      + "% of rated output right now. Night and rain reduce generation.");
  auto inspect = [this](MapPoint point) {
    closeHallForMap();
    getGameView().focusLocation(point);
  };
  {
    const char* tags[] = {"[Note] ", "[Warning] ", "[URGENT] "};
    const auto advice = world->evolution.advise(*world);
    for(const auto& a : advice)
      dialog.messageAddText(std::string(tags[std::clamp(a.severity, 0, 2)]) + a.title + ": " + a.text);
    for(const auto& a : advice) {
      if(a.locations.empty()) continue;
      dialog.messageAddText(a.title + " — select a location");
      for(auto point : a.locations) {
        const auto* building = world->map(point)->reportingConstruction;
        if(!building) continue;
        dialog.messageAddAction("Go to " + building->constructionGroup->name + " (" +
          std::to_string(point.x) + ", " + std::to_string(point.y) + ")",
          [inspect, point] { inspect(point); });
      }
    }
  }
  const auto debtAdvice = world->civic.debtAdvice(*world);
  if(!debtAdvice.empty()) dialog.messageAddText(debtAdvice);
  int supplyWarnings = 0, transitWarnings = 0;
  for(const auto* building : world->map.constructions) {
    if(building->isDead()) continue;
    const std::string location = " (" + std::to_string(building->point.x)
      + ", " + std::to_string(building->point.y) + ")";
    if(const auto* home = dynamic_cast<const Residence*>(building); home && supplyWarnings < 3) {
      const auto advice = home->foodSupplyAdvice();
      if(!advice.empty()) {
        dialog.messageAddText("Housing" + location + ". " + advice + ".");
        ++supplyWarnings;
      }
    }
    if(const auto* stop = dynamic_cast<const TransitFacility*>(building);
       stop && stop->mode() == TransitSystem::BUS && stop->overloaded() && transitWarnings < 3) {
      const bool terminal = building->constructionGroup->group == GROUP_BUS_TERMINAL;
      dialog.messageAddAction("Go to " + building->constructionGroup->name + location,
        [inspect, point=building->point] { inspect(point); });
      dialog.messageAddText("Estimated demand: "
        + std::to_string(stop->requestedTrips) + " monthly trips, but handles up to "
        + std::to_string(stop->monthlyCapacity()) + ". "
        + (terminal ? "Add a nearby bus stop to share the load."
                    : "Consider a bus terminal or a second stop closer to part of the neighbourhood."));
      ++transitWarnings;
    }
  }
  int homes = 0, schools = 0, universities = 0, issues = 0;
  for(const Construction* building : world->map.constructions) {
    const auto group = building->constructionGroup->group;
    if(building->isDead() || (building->flags & FLAG_EVACUATE)) continue;
    if(GROUP_IS_RESIDENCE(group)) {
      const auto& r=static_cast<const Residence&>(*building);
      if(r.local_population>0) ++homes;
    }
    if(group == GROUP_SCHOOL) ++schools;
    if(group == GROUP_UNIVERSITY) ++universities;
    const std::string coordinates = " (" + std::to_string(building->point.x) + ", " + std::to_string(building->point.y) + ")";
    if(issues<4) {
      auto cause=CityEvolution::supplyBlock(*building);
      if(!cause.empty()) {
        const auto point=building->point;
        dialog.messageAddAction(building->constructionGroup->name+coordinates+" — "+cause,
          [inspect,point] { inspect(point); });
        ++issues;
      }
    }
    if((group == GROUP_INDUSTRY_L || group == GROUP_INDUSTRY_H || group == GROUP_COAL_POWER ||
        group == GROUP_COMPUTER_FACTORY || group == GROUP_CAR_FACTORY || group == GROUP_NUCLEAR_POWER ||
        (group >= GROUP_TECH_CAMPUS && group <= GROUP_FOODHALL)) && issues < 4) {
      std::string missing;
      for(Commodity stuff = STUFF_INIT; stuff < STUFF_COUNT; stuff++) {
        int daily = CityEvolution::dailyNeed(*building,stuff);
        if(daily > 0 && building->commodityCount[stuff] < daily)
          missing += (missing.empty() ? "" : ", ") + std::string(
            stuff == STUFF_LABOR ? "workers" : stuff == STUFF_LOVOLT || stuff == STUFF_HIVOLT
            ? "electricity" : commodityStandardName(stuff));
      }
      if(!missing.empty()) {
        dialog.messageAddText(building->constructionGroup->name + coordinates + " is below full-rate stock for " + missing
          + ". Check neighboring transport and input producers.");
        ++issues;
      }
    }
    if(group != GROUP_PORT && group != GROUP_INDUSTRY_L && group != GROUP_INDUSTRY_H && !isWarehouseGroup(group)) continue;
    bool road = false, rail = false, metro = false;
    const int side=world->map.len(), size=building->constructionGroup->size;
    for(int y=-1;y<=size;++y) for(int x=-1;x<=size;++x) {
      if((x==-1||x==size) && (y==-1||y==size)) continue;
      const auto p=building->point.e(x).s(y);
      if(world->map.is_visible(p)) metro |= world->transit.tunnels.count(p.y*side+p.x) || world->transit.viaducts.count(p.y*side+p.x);
    }
    for(const Construction* neighbor : building->neighbors) {
      const auto ng = neighbor->constructionGroup->group;
      road |= ng == GROUP_TRACK || ng == GROUP_ROAD || ng == GROUP_TRACK_BRIDGE || ng == GROUP_ROAD_BRIDGE;
      rail |= ng == GROUP_RAIL || ng == GROUP_RAIL_BRIDGE;
    }
    const std::string where = " (" + std::to_string(building->point.x) + ", " + std::to_string(building->point.y) + ")";
    if(!road && !rail && !metro && issues < 4) {
      dialog.messageAddText(building->constructionGroup->name + where
        + " has no direct transport neighbor. Connect a road, freight railway or metro track to any edge.");
      ++issues;
    }
    if(isWarehouseGroup(group) && rail && !road && issues < 4) {
      dialog.messageAddText("Freight warehouse" + where + ": add a road or track at its edge to distribute rail freight locally.");
      ++issues;
    }
    if(group == GROUP_PORT && issues < 4) {
      bool stockpiled = false;
      for(Commodity stuff : {STUFF_COAL, STUFF_ORE, STUFF_STEEL, STUFF_GOODS}) {
        const auto& rule = static_cast<const Port*>(building)->commodityRuleCount[stuff];
        if(rule.take && rule.maxload > 0 && building->commodityCount[stuff] > rule.maxload * 4 / 5)
          stockpiled = true;
      }
      if(stockpiled) {
        dialog.messageAddText("Imported stock is piling up at port" + where
          + (rail ? ". Check that its transport network reaches factories that consume those materials."
                  : ". Consider a railway toward your industrial district and check factory input demand."));
        ++issues;
      }
    }
  }
  if(schools && !universities)
    dialog.messageAddText("Education: schools are established. As technology rises, add a university and supply it with labor and goods.");
  if(!issues && homes && schools)
    dialog.messageAddText("No direct factory/port access problem found. This is an initial diagnostic; inspect building inventories for production shortages.");
  dialog.messageAddText("Map: " + std::to_string(world->map.len()) + " x " + std::to_string(world->map.len())
    + ". Larger boundaries are selected when creating a new world.");
  dialog.build();
}

static std::string dollars(long long v) {
  std::string digits = std::to_string(v < 0 ? -v : v), out;
  for(size_t i = 0; i < digits.size(); ++i) {
    if(i && (digits.size() - i) % 3 == 0) out += ',';
    out += digits[i];
  }
  return std::string(v < 0 ? "-$" : "$") + out;
}

void Game::showPublicServices() {
  if(gui->findComponent("PublicServices")) return;
  auto panel = dynamic_unique_cast<Window>(loadGUIFile("gui/publicservices.xml"));
  auto* w = panel.get();
  auto* pages = dynamic_cast<SwitchComponent*>(w->findComponent("ServicePages"));

  // Every text and caption in the window is rebuilt here after each click.
  auto refresh = [this, w]() {
    auto& civic = world->civic;
    auto& rates = world->money_rates;
    const auto fiscal = civic.monthlyFiscal(*world);
    const long long balance = fiscal.revenue - fiscal.operating;
    getParagraph(*w, "ServiceSummary")->setText("Cash " + dollars(world->total_money) + (civic.hasMonthlyHistory ? "   |   Last month: revenue " : "   |   Monthly baseline: revenue ") + dollars(fiscal.revenue)
      + ", running costs " + dollars(fiscal.operating) + ", balance " + (balance >= 0 ? "+" : "") + dollars(balance));

    // Taxes page
    const long long estimatedTax = civic.laborTaxBase(*world) * rates.income_tax / 100;
    getParagraph(*w, "IncomeLine")->setText("Income tax: " + std::to_string(rates.income_tax) + "%  (limit " + std::to_string(world->evolution.incomeTaxLimit) + "%, estimated " + dollars(estimatedTax) + "/mo)");
    getParagraph(*w, "GoodsLine")->setText("Goods tax: " + std::to_string(rates.goods_tax) + "%");
    getParagraph(*w, "SocialLine")->setText("Social support: " + std::to_string(rates.dole) + "   (help for the jobless)");
    getParagraph(*w, "CeilingLine")->setText("Tax ceiling for automation: " + std::to_string(civic.taxCeiling) + "%");
    std::string why;
    const int recommended = civic.recommendedTax(*world, &why);
    getParagraph(*w, "AdvisorText")->setText(civic.taxNote.empty()
      ? "Financial advisor: recommends " + std::to_string(recommended) + "% income tax (now " + std::to_string(rates.income_tax) + "%). " + why
      : "Financial advisor: " + civic.taxNote);
    getButton(*w, "AutoTax")->setCaptionText(civic.autoTax ? "Taxes are automatic (click to stop)" : "Set taxes automatically now");

    // Services page
    static const char* serviceNames[] = {"Education", "Health", "Fire", "Police"};
    static const char* lineNames[] = {"EducationLine", "HealthLine", "FireLine", "PoliceLine"};
    const auto& counts = world->stats.groupCount;
    const unsigned facilities[] = {counts[GROUP_SCHOOL] + counts[GROUP_UNIVERSITY],
      counts[GROUP_HEALTH], counts[GROUP_FIRESTATION], counts[GROUP_POLICE]};
    for(int i = 0; i < 4; ++i)
      getParagraph(*w, lineNames[i])->setText(std::string(serviceNames[i]) + " funding: "
        + std::to_string(civic.budget[i]) + "%   (" + (facilities[i] == 0
        ? "no buildings, $0" : std::to_string(facilities[i]) + (facilities[i] == 1 ? " facility" : " facilities")) + ")");
    getParagraph(*w, "ServiceHealth")->setText("Flu cases: " + std::to_string(world->flu.active) + "   |   Pollution illness: " + std::to_string(civic.sickTotal)
      + "   |   Education: " + std::to_string(civic.education / 10) + "%   |   Incident risk: " + std::to_string(civic.crime / 10)
      + "%   |   Crews: " + std::to_string(civic.units.size())
      + ". Below 100% reduces operating days. Above 100% increases capacity.");
    getButton(*w, "AutoBudget")->setCaptionText(civic.autoBudget ? "Auto funding: ON (click to stop)" : "Apply recommended funding and turn on auto funding");

    getParagraph(*w,"LawLine")->setText("Crime reports: "+std::to_string(civic.crimeReports)+
      " | thefts solved: "+std::to_string(civic.theftsSolved)+" | justice coverage: "+std::to_string(civic.justiceCoverage)+"%");
    getParagraph(*w,"CorruptionLine")->setText(civic.policeAvailable(*world)
      ? "Missing public funds: "+dollars(civic.missingFunds)+
        " | recovered this year: "+dollars(-1LL*world->stats.income.recovered_funds.acc)
      : "Corruption investigations unlock with police at 0.5% technology.");
    getParagraph(*w,"BankRateLine")->setText("Annual lending interest: "+std::to_string(civic.bankRate)+"%");
    getParagraph(*w,"BankResultLine")->setText("Banks: "+std::to_string(counts[GROUP_BANK])+
      " | annualized default risk: "+std::to_string(civic.defaultRate)+"% | last monthly net: "+dollars(civic.lastBankNet));
    // Automation page
    const bool autonomous = world->evolution.fullAutonomy && world->evolution.mayorMode;
    getButton(*w, "FullAutonomy")->setCaptionText(autonomous ? "Full autonomy: ON (click to stop)" : "Full autonomy: OFF");
    getParagraph(*w, "ReserveLine")->setText("Cash reserve: " + dollars(civic.reserve) + "   (kept in the treasury)");
    getButton(*w, "FluToggle")->setCaptionText(world->flu.enabled ? "Flu transmission: ON" : "Flu transmission: OFF");
    getParagraph(*w, "AutomationHelp")->setText(
      "Full autonomy: the mayor builds and manages his area, and switches on automatic taxes and funding.   "
      "Auto-adjust taxes (Taxes tab): sets income tax to the advisor's rate at once, then follows it one point a month.   "
      "Auto funding applies now, then reviews monthly.   Changing a value by hand switches its automation off.");
    getParagraph(*w, "ServiceNote")->setText("Manual changes turn off that automation. Tax receipts arrive monthly. " + (civic.fundingNote.empty()
      ? std::string("Services need facilities, staff and goods.") : civic.fundingNote));
    getGameView().setMapDirty();
  };

  // bind(): run an action when a button is clicked, then redraw the window.
  auto bind = [w, refresh](const char* name, std::function<void()> action) {
    getButton(*w, name)->clicked.connect([action, refresh](Button*) { action(); refresh(); });
  };
  auto tabs = [&](const char* button, const char* page) {
    getButton(*w, button)->clicked.connect([pages, page](Button*) { if(pages) pages->switchComponent(page); });
  };
  tabs("TabTaxes", "TaxPage"); tabs("TabServices", "ServicesPage"); tabs("TabAutomation", "AutomationPage");
  tabs("TabLawFinance","LawFinancePage");
  bind("BankRateDown",[this](){world->civic.bankRate=std::max(1,world->civic.bankRate-1);});
  bind("BankRateUp",[this](){world->civic.bankRate=std::min(25,world->civic.bankRate+1);});

  // Taxes: a manual change always switches automatic taxes off.
  auto manualTax = [this](int& rate, int delta, int low, int high) {
    world->civic.autoTax = false; world->civic.taxNote.clear();
    rate = std::clamp(rate + delta, low, high);
  };
  bind("TaxDown",      [this, manualTax]() { manualTax(world->money_rates.income_tax, -1, 0, world->evolution.incomeTaxLimit); });
  bind("TaxUp",        [this, manualTax]() { manualTax(world->money_rates.income_tax, +1, 0, world->evolution.incomeTaxLimit); });
  bind("BusinessDown", [this, manualTax]() { manualTax(world->money_rates.goods_tax, -1, 0, 20); });
  bind("BusinessUp",   [this, manualTax]() { manualTax(world->money_rates.goods_tax, +1, 0, 20); });
  bind("SocialDown",   [this]() { world->money_rates.dole = std::max(0, world->money_rates.dole - 5); });
  bind("SocialUp",     [this]() { world->money_rates.dole = std::min(100, world->money_rates.dole + 5); });
  bind("CeilingDown",  [this]() { world->civic.taxCeiling = std::max(5, world->civic.taxCeiling - 1); });
  bind("CeilingUp",    [this]() { world->civic.taxCeiling = std::min(world->evolution.incomeTaxLimit, world->civic.taxCeiling + 1); });
  bind("AutoTax", [this]() {
    auto& civic = world->civic;
    if(civic.autoTax) { civic.autoTax = false; civic.taxNote = "Automatic taxes stopped. The rate stays where it is."; }
    else { civic.autoTax = true; civic.applyRecommendedTax(*world); } // takes effect now, not at the next monthly review
  });

  // Service funding: separate minus and plus buttons, 5% steps from 0 to 200%.
  static const char* downNames[] = {"EduDown", "HealthDown", "FireDown", "PoliceDown"};
  static const char* upNames[] = {"EduUp", "HealthUp", "FireUp", "PoliceUp"};
  for(int i = 0; i < 4; ++i) {
    bind(downNames[i], [this, i]() { world->civic.autoBudget = false; int& b = world->civic.budget[i]; b = std::max(0, b - 5); });
    bind(upNames[i],   [this, i]() { world->civic.autoBudget = false; int& b = world->civic.budget[i]; b = std::min(200, b + 5); });
  }
  bind("AutoBudget", [this]() {
    auto& civic = world->civic;
    civic.autoBudget = !civic.autoBudget;
    if(civic.autoBudget) civic.adjustFunding(*world, true);
  });

  // Automation
  bind("FullAutonomy", [this]() { auto& e = world->evolution; e.setFullAutonomy(*world, !(e.fullAutonomy && e.mayorMode)); });
  getButton(*w, "OpenMayorArea")->clicked.connect([this, w](Button*) { windowmanager->removeWindow(w); showCityHall(true); });
  bind("ReserveDown", [this]() { world->civic.reserve = std::max(25000, world->civic.reserve - 25000); });
  bind("ReserveUp",   [this]() { world->civic.reserve = std::min(1000000, world->civic.reserve + 25000); });
  bind("FluToggle",   [this]() { world->flu.enabled = !world->flu.enabled; if(!world->flu.enabled) world->flu.clear(); });

  getButton(*w, "ServicesClose")->clicked.connect([this, w](Button*) { windowmanager->removeWindow(w); });
  windowmanager->addWindow(std::move(panel));
  refresh();
}
