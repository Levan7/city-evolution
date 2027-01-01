#include "lincity/modules/cricket.hpp"
#include "lincity/modules/city_business.hpp"
/* ---------------------------------------------------------------------- *
 * src/lincity-ng/GameView.cpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2005      Wolfgang Becker <uafr@gmx.de>
 * Copyright (C) 2024-2025 David Bears <dbear4q@gmail.com>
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

#include "GameView.hpp"
#include <tuple>
#include "lincity/street_routes.hpp"
#include "lincity/road_power.hpp"
#include "NightCrops.hpp"
#include <cmath>
#include "lincity/building_visual_state.hpp"
#include "lincity/modules/health_centre.hpp"
#include "lincity/modules/firestation.hpp"
#include "lincity/modules/residence.hpp"
#include "lincity/modules/civic_buildings.hpp"
#include "lincity/traffic_era.hpp"
#include "RailVisual.hpp"
#include "MarineVisual.hpp"
#include "lincity/terrain.hpp"

#include <SDL3/SDL.h>                     // for SDL_Scancode, SDL_BUTTON_LEFT
#include <SDL3_image/SDL_image.h>         // for IMG_Load
#include <assert.h>                       // for assert
#include <fmt/base.h>                     // for println
#include <fmt/format.h>                   // for format
#include <libxml++/parsers/textreader.h>  // for TextReader
#include <libxml++/ustring.h>             // for ustring
#include <array>
#include <cstdio>                         // for stderr
#include <cmath>                          // for sqrt, fabs, fabsf, floorf
#include <cstddef>                        // for size_t, NULL
#include <exception>                      // for exception
#include <functional>                     // for bind, _1, function
#include <iostream>                       // for operator<<, basic_ostream
#include <iterator>                       // for advance
#include <list>                           // for _List_iterator, list, opera...
#include <unordered_set>
#include <map>                            // for map, operator!=
#include <sstream>                        // for basic_stringstream
#include <stdexcept>                      // for runtime_error
#include <utility>                        // for pair
#include <vector>                         // for vector
#include <fmt/std.h> // IWYU pragma: keep

#include "StartupLog.hpp"
#include "Config.hpp"                     // for getConfig, Config
#include "Dialog.hpp"                     // for blockingDialogIsOpen
#include <ctime>
#include "Sound.hpp"
#include "Game.hpp"                       // for Game
#include "MiniMap.hpp"                    // for MiniMap, getMiniMap
#include "Mps.hpp"                        // for MpsMap
#include "Util.hpp"                       // for getButton, getParagraph
#include "gui/Button.hpp"                 // for Button
#include "gui/Color.hpp"                  // for Color
#include "gui/ComponentFactory.hpp"       // for IMPLEMENT_COMPONENT_FACTORY
#include "gui/Desktop.hpp"                // for Desktop
#include "gui/Event.hpp"                  // for Event
#include "gui/Painter.hpp"                // for Painter
#include "gui/Paragraph.hpp"              // for Paragraph
#include "gui/Rect2D.hpp"                 // for Rect2D
#include "gui/Signal.hpp"                 // for Signal
#include "gui/Texture.hpp"                // for Texture
#include "gui/TextureManager.hpp"         // for TextureManager, texture_man...
#include "lincity-ng/UserOperation.hpp"   // for UserOperation
#include "lincity/all_buildings.hpp"      // for GROUP_WATER_BUL_COST, GROUP...
#include "lincity/groups.hpp"             // for GROUP_DESERT, GROUP_WATER
#include "lincity/modules/parkland.hpp"
#include "lincity/lin-city.hpp"           // for FLAG_POWER_CABLES_0, FLAG_P...
#include "lincity/lintypes.hpp"           // for ConstructionGroup, Construc...
#include "lincity/messages.hpp"           // for Message
#include "lincity/modules/tile.hpp"       // for TileConstructionGroup, bare...
#include "lincity/transport.hpp"          // for BRIDGE_FACTOR
#include "lincity/world.hpp"
#include "lincity/modules/river_industries.hpp"
#include "lincity/modules/port.hpp"              // for Map, World, MapTile, Ground
#include "util/gettextutil.hpp"           // for _
#include "util/xmlutil.hpp"               // for xmlParse, unexpectedXmlAttr...

using namespace std::placeholders;


void GameView::setNightTint(Texture& texture, int darkness, int cloud, bool powered)
{
    const int strength = powered ? 57 : 85;
    texture.setLighting(255 - darkness * strength / 1000 - cloud,
        255 - darkness * (strength - 12) / 1000 - cloud,
        255 - darkness * (strength - 33) / 1000 - cloud);
}

void GameView::drawLampGlow(Painter& painter, Vector2 center, Vector2 radius, Color color)
{
    if(color.a == 0)
        return;
    static const std::array<Vector2, 12> unitCircle = {
        Vector2(1, 0), Vector2(.866f, .5f), Vector2(.5f, .866f),
        Vector2(0, 1), Vector2(-.5f, .866f), Vector2(-.866f, .5f),
        Vector2(-1, 0), Vector2(-.866f, -.5f), Vector2(-.5f, -.866f),
        Vector2(0, -1), Vector2(.5f, -.866f), Vector2(.866f, -.5f)
    };
    painter.setFillColor(color);
    for(float scale : {1.f, .68f, .36f}) {
        std::array<Vector2, unitCircle.size()> points;
        for(size_t i = 0; i < unitCircle.size(); ++i)
            points[i] = center + Vector2(unitCircle[i].x * radius.x,
                                        unitCircle[i].y * radius.y) * scale;
        painter.fillPolygon(points.size(), points.data());
    }
}

// Dynamic city life is rendered after terrain and before the cursor/HUD.
// Commodity transport remains the engine's real inventory simulation.
void GameView::updateStreetActors() {
  auto& world = getWorld();
  auto& e = world.evolution;
  int delta = lastAtmosphereTime < 0 ? 0 : (e.visualTime-lastAtmosphereTime+3600000)%3600000;
  lastAtmosphereTime = e.visualTime;
  delta = std::min(delta,250);
  auto road = [&world](MapPoint p) {
    if(!world.map.is_visible(p)) return false;
    int g = world.map(p)->getGroup();
    return g == GROUP_ROAD || g == GROUP_TRACK || g == GROUP_ROAD_BRIDGE || g == GROUP_TRACK_BRIDGE;
  };
  if(!e.pedestrians && !getConfig()->carsEnabled.get()) streetActors.clear();
  trafficRefresh -= delta;
  if(trafficRefresh <= 0 && (e.pedestrians || getConfig()->carsEnabled.get())) {
    trafficRefresh = 5000;
    // Retire only well outside the camera, not at a visible road end.
    // Otherwise permanent actors in an old district could fill the cap
    // and prevent activity when the player pans to a new neighbourhood.
    streetActors.erase(std::remove_if(streetActors.begin(),streetActors.end(),
      [&](const StreetActor& actor) {
        const auto p=getScreenPoint(actor.point);
        const float margin=std::max(240.f,3*tileWidth);
        return p.x < -margin || p.y < -margin ||
          p.x > getWidth()+margin || p.y > getHeight()+margin;
      }),streetActors.end());
    std::vector<MapPoint> streets;
    for(auto* c : world.map.constructions) if(road(c->point)) {
      auto screen = getScreenPoint(c->point);
      if(screen.x > -100 && screen.y > -100 && screen.x < getWidth()+100 && screen.y < getHeight()+100)
        streets.push_back(c->point);
    }
    if(!streets.empty()) {
      const size_t trips = static_cast<size_t>(std::max(0,e.visitorDemand));
      const size_t target = std::min<size_t>(96, streets.size()/2+1 + std::min(trips,streets.size()/3));
      for(size_t attempt=0;attempt<target*4&&streetActors.size()<target;++attempt) {
        unsigned int seed=unsigned(attempt*2246822519U+streetActors.size()*2654435761U+e.visualTime);
        MapPoint p=streets[seed%streets.size()];
        bool occupied=false;for(auto& actor:streetActors)occupied|=actor.point==p;
        if(occupied)continue;
        auto route=planStreetTrip(world,p,seed);if(route.size()<2)continue;
        StreetActor actor{p,p,p,0,streetActors.size()%3==0,seed,seed};actor.route=std::move(route);streetActors.push_back(std::move(actor));
      }
    }
  }
  for(auto it = streetActors.begin(); it != streetActors.end();) {
    auto& a = *it;
    if(!road(a.point)){it=streetActors.erase(it);continue;}
    if(a.next!=a.point && !isStreetStep(world,a.point,a.next)) {
      a.next=a.point;a.progress=0;a.route.clear();a.routeIndex=0;
    }
    if(a.point==a.next || a.progress>=1.f) {
      if(a.point!=a.next){a.previous=a.point;a.point=a.next;a.progress-=1.f;}
      if(a.routeIndex>=a.route.size() || !isStreetStep(world,a.point,a.route[a.routeIndex])) {
        a.route=continueStreetTrip(world,a.point,++a.style);
        a.routeIndex=0;
      }
      if(a.route.empty()){it=streetActors.erase(it);continue;}
      a.next=a.route[a.routeIndex++];
    }
    bool motor=TrafficEra::motorVehicle(world.tech_level,MAX_TECH_LEVEL,a.appearance);
    const float congestion = a.car ? 1.f + std::min(1.f,
      world.transit.roadTripsAt(a.point,world.map.len())/6000.f) : 1.f;
    a.progress += delta / ((a.car ? (motor ? 2800.f : 3600.f) : 5200.f) * congestion);
    ++it;
  }
  streetActorsByTile.clear();
  for(size_t i = 0; i < streetActors.size(); ++i) {
    const auto& actor = streetActors[i];
    const auto tile = actor.progress < .5f ? actor.point : actor.next;
    streetActorsByTile.emplace(tile.y * world.map.len() + tile.x, i);
  }
}

namespace {
void drawHorseStride(Painter& painter, const Texture* texture, const Rect2D& dest,
                    float zoom, bool east, bool north, bool carriage, float phase) {
  const float width = texture->getWidth();
  const float height = texture->getHeight();
  auto piece = [&](float left, float top, float right, float bottom, float shift) {
    if(right <= left || bottom <= top) return;
    // Each map direction projects at a 2:1 diagonal on screen.
    const bool downSlope = east != north;
    const Vector2 offset(shift * zoom, shift * zoom * (downSlope ? .5f : -.5f));
    painter.pushClipRect(Rect2D(dest.p1 + Vector2(left, top) * zoom + offset,
                               dest.p1 + Vector2(right, bottom) * zoom + offset));
    painter.drawStretchTexture(texture, Rect2D(dest.p1 + offset, dest.p2 + offset));
    painter.popClipRect();
  };

  // The four original sprites face diagonally. Mirror the limb regions for
  // westbound sprites and leave the cart, driver and wheels still in the pose.
  const float horseLeft = carriage && east ? (north ? 34 : 25) : 0;
  const float horseRight = carriage && !east ? width - (north ? 34 : 25) : width;
  const float split = (horseLeft + horseRight) / 2;
  piece(0, 0, horseLeft, height, 0);
  piece(horseRight, 0, width, height, 0);
  for(int leg = 0; leg < 2; ++leg) {
    const bool front = east ? leg == 1 : leg == 0;
    const float hip = carriage ? (north ? 23 : 31) : (north ? (front ? 23 : 28) : 16);
    const float left = leg ? split : horseLeft;
    const float right = leg ? horseRight : split;
    const float stride = (front ? phase : -phase) * (east ? 1.f : -1.f);
    piece(left, 0, right, hip, 0);
    for(float row = hip; row < height; row += 2) {
      const float bend = std::clamp((row - hip) / 9.f, 0.f, 1.f);
      piece(left, row, right, std::min(row + 2, height), std::round(stride * bend * 3.f));
    }
  }
}
}

void GameView::drawStreetActors(Painter& painter, MapPoint tile) {
  const auto& e = getWorld().evolution;
  const auto actors = streetActorsByTile.equal_range(tile.y * getWorld().map.len() + tile.x);
  for(auto it = actors.first; it != actors.second; ++it) {
    const auto& a = streetActors[it->second];
    if((a.car && !getConfig()->carsEnabled.get()) || (!a.car && !e.pedestrians)) { continue; }
    auto from=getScreenPoint(a.point), to=getScreenPoint(a.next);
    auto p=from+(to-from)*std::min(1.f,a.progress);
    p.y-=tileHeight*.52f;
    p.x+=a.car ? 0 : tileWidth*.19f;
    if(p.x<0 || p.y<0 || p.x>getWidth() || p.y>getHeight()) { continue; }
    float z=std::clamp(zoom,.4f,2.5f);
    if(a.car) {
      int dx=a.next.x-a.point.x,dy=a.next.y-a.point.y;
      const char* direction=dx>0?"SE":dy>0?"SW":dx<0?"NW":"NE";
      bool motor=TrafficEra::motorVehicle(getWorld().tech_level,MAX_TECH_LEVEL,a.appearance);
      const char* kind=motor?"car-":(a.appearance%2?"carriage-":"horse-walk-");
      auto texture=texture_manager->load(std::string("images/transit/")+kind+direction+".png");
      float width=texture->getWidth()*zoom,height=texture->getHeight()*zoom;
      Rect2D actorRect(p.x-width/2,p.y-height+4*zoom,p.x+width/2,p.y+4*zoom);
      texture->setLighting(255-e.darkness()*110/1000,255-e.darkness()*95/1000,255-e.darkness()*65/1000);
      if(motor) painter.drawStretchTexture(texture, actorRect);
      else {
        const bool east = dx > 0 || dy < 0;
        const bool north = dx < 0 || dy < 0;
        const float stride = std::sin(a.progress * 18.8495559f);
        drawHorseStride(painter, texture, actorRect, zoom, east, north, a.appearance % 2, stride);
      }
      texture->setLighting(255,255,255);
      drawNightLayers(painter,std::string("Traffic:")+kind+direction+":0",actorRect,true,true);
    } else {
      const bool woman=(a.appearance%2)==0;
      const int dx=a.next.x-a.point.x,dy=a.next.y-a.point.y;
      const char* direction=woman?(dx>0?"SE":dy>0?"SW":dx<0?"NW":"NE"):(dx>0||dy<0?"NE":"SW");
      auto texture=texture_manager->load(std::string("images/transit/")+(woman?"woman-":"pedestrian-")+direction+"-0"+std::to_string(int(a.progress*8)%4)+".png");
      texture->setLighting(255-e.darkness()*110/1000,255-e.darkness()*95/1000,255-e.darkness()*65/1000);
      painter.drawStretchTexture(texture,Rect2D(p.x-8*zoom,p.y-21*zoom,p.x+8*zoom,p.y+3*zoom));
      texture->setLighting(255,255,255);
    }
  }
}


void GameView::updateRailActors() {
  railActorsByTile.clear();
  const auto& w=getWorld();
  const int side=w.map.len();
  for(const auto& route : w.transit.routes) {
    if(route.mode!=TransitSystem::RAIL || route.path.size()<2) continue;
    const auto start=route.path.front(), end=route.path.back();
    const unsigned seed=RailVisual::hash(unsigned(start.x+start.y*side)
      ^ (unsigned(end.x+end.y*side)*977u));
    const auto era=RailVisual::era(w.tech_level,MAX_TECH_LEVEL,seed);
    const int segments=int(route.path.size())-1;
    const int coaches=RailVisual::coaches(era,segments);
    const float elapsed=w.evolution.visualTime/(RailVisual::steam(era)?900.f:620.f)+seed%29;
    for(int car=0;car<=coaches;++car) {
      const auto p=RailVisual::position(segments,coaches,car,elapsed);
      const auto from=route.path[p.segment], to=route.path[p.segment+1];
      if(!w.map.is_visible(from)||!w.map.is_visible(to) ||
         w.map(from)->getTransportGroup()!=GROUP_RAIL || w.map(to)->getTransportGroup()!=GROUP_RAIL ||
         std::abs(from.x-to.x)+std::abs(from.y-to.y)!=1) continue;
      const auto tile=p.fraction<.5f?from:to;
      railActorsByTile.emplace(tile.y*side+tile.x,RailActor{from,to,p.fraction,era,p.returning,car,seed});
    }
  }
}

void GameView::drawRailActors(Painter& painter,MapPoint tile) {
  const auto& w=getWorld();
  const auto range=railActorsByTile.equal_range(tile.y*w.map.len()+tile.x);
  const int dark=w.evolution.darkness();
  for(auto it=range.first;it!=range.second;++it) {
    const auto& a=it->second;
    const auto step=getScreenPoint(a.to)-getScreenPoint(a.from);
    const auto p=getScreenPoint(a.from)+step*a.fraction-Vector2(0,tileHeight/2);
    if(p.x < -100*zoom || p.x > getWidth()+100*zoom ||
       p.y < -100*zoom || p.y > getHeight()+100*zoom) continue;
    // The locomotive remains at the same end of the consist when reversing.
    // Its physical orientation does not flip or teleport at a terminus.
    const int dx=a.to.x-a.from.x,dy=a.to.y-a.from.y;
    const char* direction=dx>0?"SE":dy>0?"SW":dx<0?"NW":"NE";
    const char* prefix=a.car?(RailVisual::steam(a.era)?"rail-coach-":"rail-modern-coach-"):
      a.era==RailVisual::Era::Steam?"rail-steam-":
      a.era==RailVisual::Era::LateSteam?"rail-late-steam-":
      a.era==RailVisual::Era::Diesel?"rail-diesel-":"train-";
    auto* texture=texture_manager->load(std::string("images/transit/")+prefix+direction+".png");
    const bool original=!a.car && a.era==RailVisual::Era::Electric;
    const float width=texture->getWidth()*zoom,height=texture->getHeight()*zoom;
    const float bottom=original?4*zoom:19*zoom;
    const Rect2D rect(p.x-width/2,p.y-height+bottom,p.x+width/2,p.y+bottom);
    texture->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);
    painter.drawStretchTexture(texture,rect);
    texture->setLighting(255,255,255);
    if(original) drawNightLayers(painter,std::string("Traffic:train-")+direction+":0",rect,true,true);
    if(!a.car && RailVisual::smoke(a.era) && zoom>=.35f) {
      const bool steam=RailVisual::steam(a.era);
      auto* smoke=texture_manager->load("images/transit/rail-smoke.png");
      smoke->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);
      const Vector2 origin=p+step*(steam?.22f:.05f)-Vector2(0,(steam?29.f:18.f)*zoom);
      for(int n=0;n<5;++n) {
        const float age=std::fmod(w.evolution.visualTime/1800.f+n*.2f+(a.seed%17)/17.f,1.f);
        const float radius=(4+age*12)*zoom*(steam?1.f:.65f);
        const auto center=origin+step*(a.returning?age*.45f:-age*.45f)+Vector2(age*6*zoom,-age*28*zoom);
        smoke->setOpacity(static_cast<unsigned char>((steam?144:85)*(1-age)));
        painter.drawStretchTexture(smoke,Rect2D(center.x-radius,center.y-radius,center.x+radius,center.y+radius));
      }
      smoke->setOpacity(255); smoke->setLighting(255,255,255);
    }
  }
}

namespace {
struct TransitPose { MapPoint from,to; float fraction; bool back; };
TransitPose routePose(const TransitRoute& route, int visualTime, size_t ri) {
  const int segments=int(route.path.size())-1;
  const float travel=route.mode==TransitSystem::CABLE?950.f:route.mode==TransitSystem::BUS?650.f:420.f;
  const float dwell=route.mode==TransitSystem::BUS?1200.f/travel:0.f;
  const float clock=std::fmod(visualTime/travel+ri*4.f,2.f*(segments+dwell));
  const bool back=clock>=segments+dwell;
  const float progress=back?segments-std::clamp(clock-segments-2*dwell,0.f,float(segments)):
    std::clamp(clock-dwell,0.f,float(segments));
  const int i=std::min(segments-1,int(progress));
  return {route.path[i],route.path[i+1],progress-i,back};
}
}

void GameView::indexGroundTransit() {
  groundTransitRoutes.clear();
  const auto& w=getWorld();
  for(size_t i=0;i<w.transit.routes.size();++i) {
    const auto& route=w.transit.routes[i];
    if(route.mode!=TransitSystem::BUS || route.path.size()<2) continue;
    const auto pose=routePose(route,w.evolution.visualTime,i);
    const auto tile=pose.fraction<.5f?pose.from:pose.to;
    if(w.map.is_visible(tile)) groundTransitRoutes[tile.y*w.map.len()+tile.x].push_back(i);
  }
}

void GameView::drawTransit(Painter& painter,int modeFilter,MapPoint tile) {
  auto& w=getWorld();auto& transit=w.transit;
  auto center=[this](MapPoint p){return getScreenPoint(p)-Vector2(0,tileHeight/2);};
  const int length=w.map.len();
  if(modeFilter==1) {
    for(int layer=0;layer<2;++layer) {
      if(layer==0 && transit.view!=2 && transit.view!=1)continue;
      const auto& cells=layer?transit.viaducts:transit.tunnels;
      for(int id:cells){MapPoint p(id%length,id/length);auto a=center(p);if(a.x < -tileWidth || a.x>getWidth()+tileWidth || a.y < -100 || a.y>getHeight()+100)continue;
        if(layer){auto top=a-Vector2(0,42*zoom);painter.setLineColor(Color(171,191,183));painter.drawLine(a,top);a=top;}
        painter.setLineColor(layer?Color(207,198,163):Color(53,210,207,180));
        for(MapPoint n:{p.e(),p.s()})if(w.map.is_visible(n)&&cells.count(n.y*length+n.x)) {
          auto b=center(n);if(layer)b-=Vector2(0,42*zoom);
          Vector2 tangent=b-a;float norm=std::sqrt(tangent.x*tangent.x+tangent.y*tangent.y);
          if(norm<=0)continue;Vector2 side(-tangent.y/norm*8*zoom,tangent.x/norm*8*zoom);
          if(layer) {
            Vector2 depth(0,6*zoom);Vector2 wall[]={a+side,b+side,b+side+depth,a+side+depth};
            painter.setFillColor(Color(84,103,103));painter.fillPolygon(4,wall);
          }
          Vector2 deck[]={a+side,b+side,b-side,a-side};
          painter.setFillColor(layer?Color(147,157,150):Color(22,96,104,210));painter.fillPolygon(4,deck);
          painter.setLineColor(layer?Color(83,92,84):Color(56,148,148));
          for(int k=0;k<5;++k){auto c=a+(b-a)*(k/5.f);painter.drawLine(c+side*.8f,c-side*.8f);}
          painter.setLineColor(layer?Color(231,220,180):Color(98,237,223));
          painter.drawLine(a+side*.55f,b+side*.55f);painter.drawLine(a-side*.55f,b-side*.55f);
          if(layer) {
            Vector2 ground=center(p);Vector2 pier[]={a+Vector2(-3*zoom,5*zoom),a+Vector2(3*zoom,5*zoom),ground+Vector2(3*zoom,0),ground+Vector2(-3*zoom,0)};
            painter.setFillColor(Color(125,144,139));painter.fillPolygon(4,pier);
          }
        }
        painter.setFillColor(layer?Color(151,169,161):Color(53,210,207,160));painter.fillRectangle(Rect2D(a.x-2*zoom,a.y-2*zoom,a.x+2*zoom,a.y+2*zoom));
      }
    }
  }
  if(modeFilter==1 && zoom>=.16f) {
    auto elevated=[&](MapPoint p){return center(p)-Vector2(0,58*zoom);};
    for(int id:transit.cables) {
      const MapPoint p(id%length,id/length);
      const auto ground=center(p), top=elevated(p);
      if(top.x < -tileWidth || top.x>getWidth()+tileWidth || top.y < -160 || top.y>getHeight()+160) continue;
      // Towers follow the terrain; the wire stays above the sloped ground.
      if((p.x+p.y)%3==0) {
        painter.setLineColor(Color(111,129,129));
        painter.drawLine(ground,top);
        painter.drawLine(ground+Vector2(3*zoom,0),top+Vector2(3*zoom,0));
        painter.drawLine(top-Vector2(5*zoom,0),top+Vector2(5*zoom,0));
      }
      painter.setLineColor(Color(62,75,77));
      for(auto n:{p.e(),p.s()}) if(w.map.is_visible(n)&&transit.cables.count(n.y*length+n.x)) {
        const auto end=elevated(n);
        painter.drawLine(top,end);
        painter.drawLine(top+Vector2(0,2*zoom),end+Vector2(0,2*zoom));
      }
    }
  }
  const char* directions[]={"SE","SW","NW","NE"};
  const auto ground=groundTransitRoutes.find(tile.y*length+tile.x);
  if(modeFilter==0 && ground==groundTransitRoutes.end()) return;
  const size_t count=modeFilter==0?ground->second.size():transit.routes.size();
  for(size_t index=0;index<count;++index) {
    const size_t ri=modeFilter==0?ground->second[index]:index;
    const auto& route=transit.routes[ri];bool raised=route.mode>=2;
    if(route.mode==TransitSystem::RAIL) continue;
    if((modeFilter==0 && raised)||(modeFilter==1 && !raised)||(route.mode==2 && transit.view!=2&&transit.view!=1))continue;
    if(route.path.size()<2) continue;
    const auto pose=routePose(route,w.evolution.visualTime,ri);
    const bool back=pose.back;
    const float f=pose.fraction;
    const auto from=pose.from,to=pose.to;
    if(modeFilter==0 && tile!=(f<.5f?from:to))continue;
    auto pos=center(from)*(1-f)+center(to)*f;if(route.mode==3)pos-=Vector2(0,42*zoom);
    if(route.mode==TransitSystem::CABLE) {
      if(zoom<.16f) continue;
      pos-=Vector2(0,58*zoom);
      painter.setLineColor(Color(62,75,77));
      painter.drawLine(pos,pos+Vector2(0,7*zoom));
      painter.setFillColor(Color(158,53,40));
      painter.fillRectangle(Rect2D(pos+Vector2(-9*zoom,7*zoom),pos+Vector2(9*zoom,23*zoom)));
      painter.setFillColor(Color(158,198,209));
      painter.fillRectangle(Rect2D(pos+Vector2(-7*zoom,9*zoom),pos+Vector2(7*zoom,16*zoom)));
      painter.setLineColor(Color(56,67,68));
      painter.drawLine(pos+Vector2(0,9*zoom),pos+Vector2(0,16*zoom));
      continue;
    }
    int dx=(to.x-from.x)*(back?-1:1),dy=(to.y-from.y)*(back?-1:1);int dir=dx>0?0:dy>0?1:dx<0?2:3;
    bool motor=TrafficEra::motorVehicle(w.tech_level,MAX_TECH_LEVEL,unsigned(ri*37));
    auto texture=texture_manager->load(std::string("images/transit/")+(route.mode==0?(motor?"bus-":"carriage-"):"train-")+directions[dir]+".png");
    float width=texture->getWidth()*zoom,height=texture->getHeight()*zoom;
    Rect2D actorRect(pos.x-width/2,pos.y-height+4*zoom,pos.x+width/2,pos.y+4*zoom);
    int darkness=w.evolution.darkness();texture->setLighting(255-darkness*110/1000,255-darkness*95/1000,255-darkness*65/1000);painter.drawStretchTexture(texture,actorRect);texture->setLighting(255,255,255);
    drawNightLayers(painter,std::string("Traffic:")+(route.mode==0?(motor?"bus-":"carriage-"):"train-")+directions[dir]+":0",actorRect,true,true);
  }
}

void GameView::drawCityLife(Painter& painter) {
  auto& world = getWorld();
  auto& e = world.evolution;
  const int weather=e.currentWeather();
  if(weather==4) {
    // Scale by viewport area, not map size. Three depth layers keep the
    // flakes soft and varied, with a gentle wind rather than a white veil.
    const int flakes=std::clamp(int(getWidth()*getHeight()/4400.f),150,650);
    for(int layer=0;layer<3;++layer) {
      painter.setFillColor(Color(236,245,251,125+layer*45));
      for(int i=layer;i<flakes;i+=3) {
        const float time=e.visualTime;
        const float drift=std::sin(time*.0009f+i*.77f)*7.f;
        const float x=std::fmod(i*131.71f+time*(.015f+layer*.009f)+drift+20,
          getWidth()+32)-16;
        const float y=std::fmod(i*89.03f+time*(.027f+layer*.016f+(i%5)*.004f),
          getHeight()+32)-16;
        const float size=1.1f+layer*.75f+(i%3)*.23f;
        painter.fillRectangle(Rect2D(x,y,x+size,y+size));
      }
    }
  } else if(weather==2 || weather==3) {
    const int drops=weather==3 ? 200 : 100;
    painter.setLineColor(Color(159,193,222,weather==3 ? 145 : 105));
    for(int i=0;i<drops;++i) {
      float x=std::fmod(i*137.31f + e.visualTime*.09f,getWidth()+30)-15;
      float y=std::fmod(i*97.73f + e.visualTime*.43f,getHeight()+50)-25;
      painter.drawLine(Vector2(x,y),Vector2(x-4,y+13));
    }
    if(e.lightningFlash() >= 0) {
      painter.setFillColor(Color(201,218,255,105));
      painter.fillRectangle(Rect2D(0,0,getWidth(),getHeight()));
    }
  }
  if(newYear.milliseconds()>=0) drawFireworks(painter);
}

void GameView::drawNightLayers(Painter& painter,const std::string& key,const Rect2D& rect,bool occupied,bool powered) {
  const auto& e = getWorld().evolution;
  const float amount = e.darkness() / 1000.f;
  if(!occupied || amount <= 0 || key.empty() || key.rfind("ChildOnSwing:",0)==0) return;

  // Fixture positions are in pixels relative to the venue sprite.
  const auto venueLamp = [&](Vector2 fixture, Color color) {
    const auto p = rect.p1 + fixture * zoom;
    drawLampGlow(painter, p, Vector2(13, 10) * zoom, color);
    painter.setFillColor(Color(255, 238, 184, int(amount * 230)));
    painter.fillRectangle(Rect2D(p - Vector2(1.5f, 1) * zoom,
                                 p + Vector2(1.5f, 1) * zoom));
  };
  if(key=="GothicCityHall:0") {
    for(Vector2 fixture : {Vector2(214,260),Vector2(286,253)})
      venueLamp(fixture, Color(255,221,154,int(amount*25)));
  } else if(key=="ModernCityHall:0") {
    for(Vector2 fixture : {Vector2(195,262),Vector2(304,262)})
      venueLamp(fixture, Color(255,221,154,int(amount*25)));
  } else if(key=="ModernParliament:0") {
    for(Vector2 fixture : {Vector2(220,252),Vector2(292,252)})
      venueLamp(fixture, Color(255,221,154,int(amount*25)));
  } else if(key=="Courthouse:0" || key=="MunicipalBank:0") {
    for(Vector2 fixture : {Vector2(150,254),Vector2(235,254)})
      venueLamp(fixture,Color(255,221,154,int(amount*25)));
  } else if(key=="GothicHome:0") {
    venueLamp(Vector2(185,170), Color(255,221,154,int(amount*20)));
  } else if(powered && key == "Airport:0") {
    for(Vector2 fixture : {Vector2(492, 164), Vector2(588, 162), Vector2(519, 255),
                           Vector2(340, 284), Vector2(409, 285)})
      venueLamp(fixture, Color(255, 223, 156, int(amount * 33)));
  } else if(powered && key == "RacingCircuit:0") {
    for(Vector2 fixture : {Vector2(435, 194), Vector2(461, 188), Vector2(486, 181),
                           Vector2(514, 174), Vector2(536, 167)})
      venueLamp(fixture, Color(255, 203, 118, int(amount * 32)));
  }

  auto it=nightCrops.find(key);
  if(it==nightCrops.end()) {auto fallback=key;auto variant=fallback.find("Variant");auto colon=fallback.find(":");if(variant!=std::string::npos&&colon!=std::string::npos)fallback.erase(variant,colon-variant);it=nightCrops.find(fallback);}
  if(it==nightCrops.end())return;
  float late=0;
  if(e.skyPhase==2) late=std::clamp(float(e.skyElapsed)/std::max(1,e.skyDuration)*2.f-.6f,0.f,1.f);
  const bool lantern = key.rfind("Residential", 0) == 0 || key.rfind("Commune", 0) == 0;
  const bool vehicle = key.rfind("Traffic:", 0) == 0;
  for(const auto& layer:it->second) {
    if(layer.electric&&!powered&&!lantern)continue;
    float alpha = std::min(1.f, amount * 1.55f) * (layer.evening ? 1 - late * .24f : 1);
    if(layer.electric && !powered) alpha *= .58f;
    auto tx = texture_manager->load(layer.file);
    const Vector2 p = rect.p1 + Vector2(layer.x, layer.y) * zoom;
    const Vector2 size = Vector2(tx->getWidth(), tx->getHeight()) * zoom;
    if(!vehicle && zoom >= .45f && tx->getWidth() <= 80 && tx->getHeight() <= 60) {
      drawLampGlow(painter, p + size * .5f, size * .58f + Vector2(7, 5) * zoom,
                   Color(255, 201, 112, int(alpha * 20)));
    }
    tx->setOpacity(static_cast<unsigned char>(255 * alpha));
    painter.drawStretchTexture(tx, Rect2D(p, p + size));
    tx->setOpacity(255);
  }
}

void GameView::drawEmergencyActors(Painter& painter) {
 auto& w=getWorld();int n=w.map.len();auto point=[n](int id){return MapPoint(id%n,id/n);};
 for(const auto& call:w.civic.incidents) {
   const auto tile=point(call.target);
   if(!w.map.is_visible(tile)) continue;
   const auto* building=w.map(tile)->construction;
   if(!building) continue;
   if(call.kind==CivicServices::FIRE_CALL && call.severity>0 &&
      building->constructionGroup->group!=GROUP_FIRE) {
     auto* fire=ResourceGroup::resMap["Fire"];
     if(fire && !fire->graphicsInfoVector.empty())
       drawTexture(painter,tile.e(building->constructionGroup->size-1),
         &fire->graphicsInfoVector[(w.evolution.visualTime/100)%fire->graphicsInfoVector.size()],
         static_cast<unsigned char>(std::clamp(56 + call.severity*4, 56, 255)));
   }
   if(call.kind==CivicServices::CRIME_CALL && call.severity>0 && call.stolen>0 && w.evolution.pedestrians) {
     auto p=getScreenPoint(tile.e(building->constructionGroup->size-1).s(building->constructionGroup->size-1))-Vector2(0,tileHeight*.6f);
     if(p.x>-100*zoom&&p.x<getWidth()+100*zoom&&p.y>-100*zoom&&p.y<getHeight()+100*zoom){
       const float phase=w.evolution.visualTime/900.f;
       p+=Vector2(std::sin(phase)*22*zoom,std::cos(phase)*8*zoom);
       const auto frame=(w.evolution.visualTime/140)%4;
       const auto file=std::string("images/transit/pedestrian-")+(std::cos(phase)>0?"NE":"SW")+"-0"+std::to_string(frame)+".png";
       auto actor=texture_manager->load(file);
       const int dark=w.evolution.darkness();
       actor->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);
       painter.drawStretchTexture(actor,Rect2D(p.x-8*zoom,p.y-21*zoom,p.x+8*zoom,p.y+3*zoom));
       actor->setLighting(255,255,255);
       painter.setFillColor(Color(143,101,64));
       painter.fillRectangle(Rect2D(p.x+3*zoom,p.y-12*zoom,p.x+8*zoom,p.y-5*zoom));
     }
   }
   if(call.kind==CivicServices::ZOMBIE_CALL) {
     const auto p=getScreenPoint(tile)-Vector2(0,tileHeight);
     painter.setFillColor(Color(133,180,102));
     for(int i=0;i<std::min(4,call.severity);++i)
       painter.fillRectangle(Rect2D(p.x+i*4*zoom,p.y-10*zoom,p.x+(i*4+3)*zoom,p.y));
   }
 }
 // Demonstrators occupy the landmark's foreground plaza. They are visual
 // actors only, and never block a road or change inventory/traffic.
 if(w.evolution.pedestrians &&
    (w.stats.groupCount[GROUP_CITY_HALL] || w.stats.groupCount[GROUP_PARLIAMENT]))
   for(const auto* building:w.map.constructions) {
     if(building->isDead() || !isCivicLandmarkGroup(building->constructionGroup->group)) continue;
     const auto* landmark=static_cast<const CivicLandmark*>(building);
     if(!landmark->protesting() && !(landmark->unrestFire && !landmark->ruined)) continue;
     const int edge=landmark->constructionGroup->size-1;
     const auto center=getScreenPoint(landmark->point.e(edge).s(edge))-Vector2(0,tileHeight*.7f);
     if(center.x < -120*zoom || center.x > getWidth()+120*zoom ||
        center.y < -100*zoom || center.y > getHeight()+100*zoom) continue;
     for(int i=0;i<12;++i) {
       const float phase=w.evolution.visualTime*(landmark->unrestFire?.005f:.002f)+i*.8f;
       const auto p=center+Vector2(((i%6-2.5f)*15+std::sin(phase)*5)*zoom,((i/6-1)*9+std::cos(phase)*3)*zoom);
       const auto frame=(w.evolution.visualTime/180+i)%4;
       const auto file=std::string("images/transit/")+(i%2?"pedestrian-SW-0":"woman-SE-0")+std::to_string(frame)+".png";
       auto actor=texture_manager->load(file);
       int dark=w.evolution.darkness();
       actor->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);
       painter.drawStretchTexture(actor,Rect2D(p.x-8*zoom,p.y-21*zoom,p.x+8*zoom,p.y+3*zoom));
       actor->setLighting(255,255,255);
       if(i%3==0) {
         painter.setFillColor(Color(120,91,63));
         painter.fillRectangle(Rect2D(p.x+2*zoom,p.y-29*zoom,p.x+3*zoom,p.y-11*zoom));
         painter.setFillColor(Color(230-dark*70/1000,222-dark*60/1000,197-dark*45/1000));
         painter.fillRectangle(Rect2D(p.x-3*zoom,p.y-(31+std::sin(phase)*2)*zoom,p.x+9*zoom,p.y-(24+std::sin(phase)*2)*zoom));
       }
     }
   }
 for(const auto& u:w.civic.units) {
  if(u.path.empty() || u.step>=int(u.path.size())) continue;
  int id=u.path[u.step];
  int next=u.step+1<int(u.path.size()) ? u.path[u.step+1] : id;
  auto a=point(id), b=point(next);
  int cost=w.civic.terrainCost(w,next,u.home,u.returning?u.home:-1);
  float f=next==id ? 0 : std::clamp(u.credit/float(std::max(1,cost)),0.f,1.f);
  auto p=getScreenPoint(a)*(1-f)+getScreenPoint(b)*f-Vector2(0,tileHeight*.52f);
  int dx=b.x-a.x, dy=b.y-a.y;
  if(id==next && u.step>0) {
    const auto previous=point(u.path[u.step-1]);
    dx=a.x-previous.x; dy=a.y-previous.y;
  }
  const char* direction=dx>0?"SE":dy>0?"SW":dx<0?"NW":"NE";
  bool motor=TrafficEra::motorVehicle(w.tech_level,MAX_TECH_LEVEL,unsigned(u.home));
  std::string kind=motor
    ? (u.kind==CivicServices::FIRE_CALL?"firetruck-":u.kind==CivicServices::MEDICAL_CALL?"ambulance-":"policecar-")
    : u.kind==CivicServices::FIRE_CALL?"pumpwagon-":"carriage-";
  std::string file=std::string("images/")+
    (!motor&&u.kind!=CivicServices::FIRE_CALL?"transit/":"emergency/")+kind+direction+".png";
  auto tx=texture_manager->load(file);
  float width=tx->getWidth()*zoom, height=tx->getHeight()*zoom;
  int dark=w.evolution.darkness();
  tx->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);
  painter.drawStretchTexture(tx,Rect2D(p.x-width/2,p.y-height,p.x+width/2,p.y));
  tx->setLighting(255,255,255);
  if(motor&&w.evolution.visualTime%800<400){painter.setFillColor(Color(120,195,255));painter.fillRectangle(Rect2D(p.x-2*zoom,p.y-height*.8f,p.x+2*zoom,p.y-height*.8f+2*zoom));}
  if(dark>0){painter.setFillColor(Color(255,215,145));painter.fillRectangle(Rect2D(p.x+width*.25f,p.y-5*zoom,p.x+width*.25f+2*zoom,p.y-3*zoom));}
  if(u.kind==CivicServices::MEDICAL_CALL && !u.returning) {
    // A teal medical cross also distinguishes early horse-drawn crews.
    float y=p.y-height-6*zoom;
    painter.setFillColor(Color(12,70,78,225));
    painter.fillRectangle(Rect2D(p.x-6*zoom,y-6*zoom,p.x+6*zoom,y+6*zoom));
    painter.setFillColor(Color(130,255,218));
    painter.fillRectangle(Rect2D(p.x-4*zoom,y-zoom,p.x+4*zoom,y+zoom));
    painter.fillRectangle(Rect2D(p.x-zoom,y-4*zoom,p.x+zoom,y+4*zoom));
  }
  if(u.kind==CivicServices::FIRE_CALL && !u.returning && next==id) {
    const auto call=std::find_if(w.civic.incidents.begin(),w.civic.incidents.end(),
      [&](const auto& incident){return incident.id==u.call;});
    if(call!=w.civic.incidents.end()) {
      const auto target=getScreenPoint(point(call->target))-Vector2(0,tileHeight*.65f);
      const auto nozzle=p-Vector2(0,height*.50f);
      painter.setLineColor(Color(173,224,250,230));
      for(int stream=-1;stream<=1;++stream)
        for(int part=0;part<6;++part) {
          const float t=part/6.f;
          const float b=(part+1)/6.f;
          const float wobble=std::sin(w.evolution.visualTime*.016f+stream+part)*2*zoom;
          auto arc = [&](float f) {
            return nozzle*(1-f)+target*f-Vector2(0,(60*f*(1-f)+stream*3+wobble)*zoom);
          };
          painter.drawLine(arc(t),arc(b));
        }
    }
  }
 }

}

void GameView::drawStreetLamps(Painter& painter,MapPoint tile) {
 auto& w=getWorld();float night=w.evolution.darkness()/1000.f;
 const unsigned sample=unsigned(tile.x)*2246822519u ^ unsigned(tile.y)*3266489917u;
 const unsigned decor=(sample^(sample>>15))%47;
 const bool snowy=w.evolution.snowCover>=3000 || w.evolution.currentWeather()==4;
 const bool streetTree=festive && decor<3;
 const bool festoon=festive && (tile.x+tile.y)%(snowy?2:3)==0;
 const bool regularLamp=(night>.05f && (tile.x+tile.y)%3==0) || festoon;
 const bool snowman=w.evolution.snowCover>=6000 && decor>=3 && decor<7;
 if(!streetTree && !festoon && !regularLamp && !snowman) return;
 auto visible=getScreenPoint(tile);if(visible.x<0||visible.y<0||visible.x>getWidth()||visible.y>getHeight())return;
 bool settled=false;
 for(int dy=-3;dy<=3 && !settled;++dy) for(int dx=-3;dx<=3;++dx) {
   const MapPoint neighbor(tile.x+dx,tile.y+dy);
   if(!w.map.is_visible(neighbor)) continue;
   const auto* c=w.map(neighbor)->reportingConstruction;
   if(c && !(c->flags & FLAG_IS_TRANSPORT) && !c->isDead()) {settled=true; break;}
 }
 if(!settled)return;
 const auto base=getScreenPoint(tile)+Vector2(tileWidth*.25f,-tileHeight*.55f);
 const auto lamp=base-Vector2(0,28*zoom);
 if(regularLamp) {
   drawLampGlow(painter,base,Vector2(44,19)*zoom,Color(255,190,85,int(night*36)));
   drawLampGlow(painter,lamp,Vector2(12,12)*zoom,Color(255,210,120,int(night*36)));
   painter.setLineColor(Color(100,90,68));
   painter.drawLine(base,lamp);
   painter.setFillColor(Color(255,232,167,int(150+100*night)));
   painter.fillRectangle(Rect2D(lamp-Vector2(2,2)*zoom,lamp+Vector2(2,3)*zoom));
 }
 if(festoon) {
   constexpr int bulbs=7;
   const Color colors[]={Color(255,104,85),Color(255,225,139),Color(123,243,183)};
   const Vector2 end=lamp-Vector2(44,12)*zoom;
   auto prev=lamp;
   for(int i=1;i<=bulbs;++i) {
     const float t=i/float(bulbs);
     const auto bulb=lamp+(end-lamp)*t+Vector2(0,7*std::sin(t*3.14159f)*zoom);
     painter.setLineColor(Color(79,69,49));
     painter.drawLine(prev,bulb);
     const auto color=colors[(i+tile.x)%3];
     drawLampGlow(painter,bulb,Vector2(8,7)*zoom,Color(color.r,color.g,color.b,int(33*night)));
     painter.setFillColor(color);
     painter.fillRectangle(Rect2D(bulb-Vector2(1.3f,1.3f)*zoom,bulb+Vector2(1.3f,1.3f)*zoom));
     prev=bulb;
   }
 }
 if(streetTree) {
   const auto foot=base+Vector2(9,6)*zoom;
   const auto* tree=texture_manager->load("images/holiday/christmas-tree.png");
   const float height=38*zoom;
   const float halfWidth=height*tree->getWidth()/tree->getHeight()*.5f;
   drawLampGlow(painter,foot,Vector2(26,11)*zoom,Color(255,199,112,int(31*night)));
   painter.drawStretchTexture(tree,Rect2D(foot.x-halfWidth,foot.y-height,foot.x+halfWidth,foot.y));
 }
 if(snowman) {
   const auto foot=base+Vector2(9,6)*zoom;
   const auto spot=[&](float x,float y,float rx,float ry,Color color) {
     const auto shade=static_cast<Uint8>(night*65);
     color.r=std::max(0,int(color.r)-shade);
     color.g=std::max(0,int(color.g)-shade);
     color.b=std::max(0,int(color.b)-shade);
     drawLampGlow(painter,foot+Vector2(x,y)*zoom,Vector2(rx,ry)*zoom,color);
   };
   spot(2,0,9,3,Color(39,60,74,95));
   spot(0,-6,7,6,Color(211,226,237));
   spot(0,-14,5,5,Color(229,239,244));
   spot(0,-17,5,1.4f,Color(162,50,54));
   spot(0,-21,4,4,Color(238,247,250));
   spot(-1,-22,.75f,.75f,Color(43,51,58));
   spot(2,-22,.75f,.75f,Color(43,51,58));
   spot(3,-20,1.8f,.8f,Color(214,122,51));
   spot(0,-26,4,1.5f,Color(54,62,66));
 }
}


void GameView::resetAirportFlights() {
  airportFlights.clear();
  streetActors.clear();
  streetActorsByTile.clear();
  railActorsByTile.clear();
  lastAtmosphereTime=-1; trafficRefresh=0;
  riverBoats.clear();
  riverRoutesAt = -1;
  flightWaveStarted = -1;
}

void GameView::planAirportFlights() {
  const auto& world = getWorld();
  airportFlights.clear();
  flightWaveStarted = world.evolution.visualTime;
  std::vector<MapPoint> airports;
  for(const auto* building : world.map.constructions)
    if(!building->isDead() && building->constructionGroup->group == GROUP_AIRPORT &&
       static_cast<const CityBusiness*>(building)->operating)
      airports.push_back(building->point);
  std::sort(airports.begin(), airports.end(), [](MapPoint a, MapPoint b) {
    return std::tie(a.x, a.y) < std::tie(b.x, b.y);
  });
  // Keep both endpoints for the whole flight so a missed operating day
  // cannot turn an in-flight trip into a different route.
  for(size_t i = 0; i < airports.size(); ++i)
    airportFlights.push_back({airports[i], airports[(i+1) % airports.size()], int(i % 5) * 400});
}

Texture* GameView::waterfallTexture(WaterfallVisual::Surface kind) {
  if(waterfallTextureFailed) return nullptr;
  const auto f=kind==WaterfallVisual::RockFace?0:WaterfallVisual::frame(getWorld().evolution.visualTime);
  auto& texture=waterfallTextures[int(kind)*WaterfallVisual::frames+f];
  if(!texture) {
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(
      SDL_CreateSurface(WaterfallVisual::width,WaterfallVisual::height,SDL_PIXELFORMAT_RGBA32),
      SDL_DestroySurface);
    if(!surface||!SDL_LockSurface(surface.get())) {waterfallTextureFailed=true;return nullptr;}
    auto* pixels=static_cast<Uint8*>(surface->pixels);
    for(int y=0;y<WaterfallVisual::height;++y)
      for(int x=0;x<WaterfallVisual::width;++x) {
        const auto rgba=WaterfallVisual::pixel(kind,f,x,y);
        std::copy(rgba.begin(),rgba.end(),pixels+y*surface->pitch+x*4);
      }
    SDL_UnlockSurface(surface.get());
    try {
      texture.reset(texture_manager->create(surface.get()));
      texture->setScaleMode(Texture::ScaleMode::LINEAR);
    } catch(const std::exception& e) {
      fmt::println(stderr,"warning: waterfall texture unavailable: {}",e.what());
      waterfallTextureFailed=true;
    }
  }
  return texture.get();
}
void GameView::drawWaterfallPatch(Painter& painter,WaterfallVisual::Surface kind,
                                  const std::array<Vector2,4>& q) {
  const auto* texture=waterfallTexture(kind);
  if(!texture) return;
  if(kind!=WaterfallVisual::RockFace) {
    float minX=q[0].x,maxX=q[0].x,minY=q[0].y,maxY=q[0].y;
    for(const auto& p:q) { minX=std::min(minX,p.x); maxX=std::max(maxX,p.x); minY=std::min(minY,p.y); maxY=std::max(maxY,p.y); }
    visibleFalls |= maxX>=0 && maxY>=0 && minX<=getWidth() && minY<=getHeight();
  }
  const Vector2 points[]={q[0],q[1],q[2],q[3],(q[0]+q[1]+q[2]+q[3])*.25f};
  const Vector2 uv[]={{0,0},{1,0},{1,1},{0,1},{.5f,.5f}};
  const int dark=getWorld().evolution.darkness();
  painter.drawTerrainFan(texture,points,uv,Color(255-dark*127/1000,
    255-dark*104/1000,255-dark*84/1000));
}

// Draw original soft wave crests before foreground buildings. All textures
// are shared by 16 shore masks and 24 phases; no per-tile allocation.
void GameView::drawWaterSurface(Painter& painter, MapPoint tile) {
  if(zoom < WaterVisual::minimumZoom || overviewMode() || waterTextureFailed) return;
  const auto& world = getWorld();
  const auto& sky = world.evolution;
  const auto pos = getScreenPoint(tile);
  if(pos.x < -tileWidth/2 || pos.x > getWidth()+tileWidth/2 ||
     pos.y < 0 || pos.y > getHeight()+tileHeight) return;
  visibleWater=true;
  const MapPoint neighbours[] = {tile.n(),tile.e(),tile.s(),tile.w()};
  int mask=0;
  for(int i=0;i<4;++i)
    if(world.map.is_visible(neighbours[i]) && !world.map(neighbours[i])->is_water())
      mask |= 1<<i;
  const int frame=WaterVisual::frame(sky.visualTime);
  auto& texture=waterTextures[mask*WaterVisual::frames+frame];
  if(!texture) {
    std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> surface(
      SDL_CreateSurface(WaterVisual::width,WaterVisual::height,SDL_PIXELFORMAT_RGBA32),
      SDL_DestroySurface);
    if(!surface || !SDL_LockSurface(surface.get())) { waterTextureFailed=true; return; }
    auto* pixels=static_cast<Uint8*>(surface->pixels);
    for(int y=0;y<WaterVisual::height;++y)
      for(int x=0;x<WaterVisual::width;++x) {
        const auto sample=WaterVisual::pixel(mask,frame,x,y);
        std::copy(sample.begin(),sample.end(),pixels+y*surface->pitch+x*4);
      }
    SDL_UnlockSurface(surface.get());
    try {
      texture.reset(texture_manager->create(surface.get()));
      texture->setScaleMode(Texture::ScaleMode::LINEAR);
    } catch(const std::exception& error) {
      fmt::println(stderr,"warning: animated water unavailable: {}",error.what());
      waterTextureFailed=true;
      return;
    }
  }
  const int dark=sky.darkness();
  const bool storm=sky.currentWeather()==3;
  // Confined streams and tiny lakes have softer banks than the open coast.
  const bool narrow=(mask&(mask-1))!=0;
  texture->setLighting(255-dark*148/1000,255-dark*136/1000,255-dark*113/1000);
  texture->setOpacity(narrow ? (storm?190:138) : (storm?255:218));
  painter.drawStretchTexture(texture.get(),Rect2D(pos.x-tileWidth/2,pos.y-tileHeight,
                                                    pos.x+tileWidth/2,pos.y));
  texture->setOpacity(255);
  texture->setLighting(255,255,255);

  if(reliefView()) {
    const auto surface=reliefSurface(tile);
    for(int i=0;i<4;++i) {
      const auto q=neighbours[i];
      if(!Terrain::waterfall(world.map,tile,q) && !Terrain::waterfall(world.map,q,tile)) continue;
      // Wrap whitewater continuously over the same real edge. The upper
      // stream accelerates at the lip; the lower tile is the plunge pool.
      const auto a=surface[i],b=surface[(i+1)%4];
      const bool upper=Terrain::waterfall(world.map,tile,q);
      const auto oppositeA=surface[(i+3)%4],oppositeB=surface[(i+2)%4];
      const float reach=upper?.55f:.94f;
      drawWaterfallPatch(painter,upper?WaterfallVisual::Crest:WaterfallVisual::Pool,
        {a,b,b+(oppositeB-b)*reach,a+(oppositeA-a)*reach});
    }
  }
  // Sparse raindrop rings. Every ring expands within the central diamond,
  // away from trees, bridges and the shoreline.
  if(zoom>=.5f && (sky.currentWeather()==2 || storm)) {
    const unsigned seed=RailVisual::hash(unsigned(tile.x)*131u+unsigned(tile.y)*977u);
    if(seed%3==0) {
      const float phase=((sky.visualTime+int(seed%1000))%1000)/1000.f;
      const auto center=pos-Vector2(0,tileHeight/2);
      const float radius=(2.f+phase*10.f)*zoom;
      painter.setLineColor(Color(205,232,240,int(115*(1.f-phase))));
      Vector2 ring[12];
      for(int i=0;i<12;++i) {
        const float a=WaterVisual::tau*i/12;
        ring[i]=center+Vector2(std::cos(a)*radius,std::sin(a)*radius*.5f);
      }
      painter.drawPolygon(12,ring);
    }
  }
}

void GameView::drawRiverTraffic(Painter& painter) {
  const auto& world = getWorld();
  const auto& map = world.map;
  const int clock = world.evolution.visualTime;
  if(riverRoutesAt < 0 || (clock-riverRoutesAt+3600000)%3600000 >= 20000) {
    riverRoutesAt = clock;
    riverBoats.clear();
    const auto addBoat = [&](std::vector<MapPoint> route, MapPoint dock, int group,
                             const char* sprite, int tileTime, int dockTime, int farTime,
                             int pixelWidth, bool fishing, bool ocean) {
      if(route.size() < 2 || riverBoats.size()>=28) return;
      const int offset=(route.front().x*1937+route.front().y*3671)%90000;
      riverBoats.push_back({sprite, std::move(route), dock, group,
        offset, tileTime, dockTime, farTime, fishing, ocean, pixelWidth});
    };
    const int side = map.len();
    for(int region = 1; region <= 3; ++region) {
      const int row = side * region / 4;
      MapPoint start(-1,-1);
      for(int y = row; y < std::min(side - 1, row + 9) && start.x < 0; ++y)
        for(int x = 1; x < side - 1; ++x)
          if(openBoatWater(world,{x,y})) { start = {x,y}; break; }
      if(start.x >= 0)
        addBoat(waterRoute(world,start,{-1,-1},24,true),{},0,"cabin-launch",
          1450,1000,1500,51,false,false);
    }
    // Three dispersed sea fishing grounds, independent of the fishery economy.
    // The generated coast is along the southern edge; other coastlines also work.
    for(int region=1;region<=3;++region) {
      const int center=side*region/4;
      MapPoint start(-1,-1);
      for(int i=-8;i<=8 && start.x<0;++i) {
        for(auto edge : {MapPoint(center+i,side-2),MapPoint(center+i,1),
                        MapPoint(1,center+i),MapPoint(side-2,center+i)}) {
          if(!coastalOpening(world,edge)) continue;
          const auto inland=edge.y==side-2 ? edge.n(2) : edge.y==1 ? edge.s(2) :
            edge.x==1 ? edge.e(2) : edge.w(2);
          if(openBoatWater(world,inland)) {start=inland;break;}
        }
      }
      if(start.x>=0)
        addBoat(waterRoute(world,start,{-1,-1},6,true),{},0,"fishing-skiff",
          2000,18000,26000,42,true,false);
    }
    int freighters=0;
    for(const auto* building : map.constructions) {
      if(building->isDead() || riverBoats.size() >= 28) continue;
      const int group = building->constructionGroup->group;
      if(group != GROUP_PORT && group != GROUP_FISHERY) continue;
      auto docks = shorelineWater(world, building->point, building->constructionGroup->size);
      if(docks.empty()) continue;
      if(group==GROUP_PORT) {
        if(freighters>=4) continue;
        // Only a connected, unobstructed coast permits an ocean freighter.
        for(auto dock : docks) {
          auto route=coastalWaterRoute(world,dock);
          if(route.size()<2) continue;
          addBoat(std::move(route),building->point,group,"coastal-freighter",
            1800,9000,12000,126,false,true);
          ++freighters;
          break;
        }
      } else {
        for(auto dock : docks) {
          auto route=waterRoute(world,dock,{-1,-1},8,true);
          if(route.size()<2) continue;
          addBoat(std::move(route),building->point,group,"fishing-skiff",
            1900,4500,24000,42,true,false);
          break;
        }
      }
    }
  }

  for(const auto& boat : riverBoats) {
    if(boat.buildingGroup) {
      const auto* dock = map(boat.dock)->construction;
      if(!dock || dock->isDead() || dock->constructionGroup->group != boat.buildingGroup) continue;
    }
    const int segments = int(boat.path.size()) - 1;
    const auto pose=MarineVisual::pose(clock+boat.offset,segments,boat.tileTime,boat.dockTime,boat.farTime);
    if(boat.ocean && pose.offshore) continue; // the ship has left the map
    const auto first=boat.path[pose.outbound ? pose.segment : segments-pose.segment];
    const auto second=boat.path[pose.outbound ? pose.segment+1 : segments-pose.segment-1];
    const float blend=pose.blend;
    if(!openBoatWater(world,first) || !openBoatWater(world,second)) continue;
    const Vector2 start = getScreenPoint(first);
    const Vector2 step = getScreenPoint(second) - start;
    const Vector2 center = start + step * blend - Vector2(0, tileHeight * .5f);
    if(center.x < -150 * zoom || center.x > getWidth() + 150 * zoom ||
       center.y < -90 * zoom || center.y > getHeight() + 90 * zoom) continue;
    const char* direction = step.x >= 0 ? (step.y < 0 ? "ne" : "se") : (step.y < 0 ? "nw" : "sw");
    auto* sprite = texture_manager->load("images/river/" + boat.sprite + "-" + direction + ".png");
    const float width = boat.width * zoom;
    const float height = width * sprite->getHeight() / sprite->getWidth();
    const int dark = world.evolution.darkness() * 100 / 1000;
    sprite->setLighting(255 - dark, 255 - dark, 255 - dark / 2);
    if(pose.moving) {
      const auto aft = center - step * .21f;
      painter.setLineColor(Color(192,225,226,115));
      painter.drawLine(aft, aft - step * .25f + Vector2(0, 2 * zoom));
      painter.drawLine(aft, aft - step * .25f - Vector2(0, 2 * zoom));
    }
    if(boat.fishing && !pose.moving && (pose.offshore || !boat.buildingGroup)) {
      const float phase=(clock%3000)/3000.f;
      const Vector2 water=center+Vector2(width*.33f,3*zoom);
      const float radius=(3+phase*9)*zoom;
      painter.setLineColor(Color(211,235,240,int(110*(1-phase))));
      Vector2 ripple[12];
      for(int i=0;i<12;++i) {
        const float angle=WaterVisual::tau*i/12;
        ripple[i]=water+Vector2(std::cos(angle)*radius,std::sin(angle)*radius*.4f);
      }
      painter.drawPolygon(12,ripple);
      // A nearly stationary boat, with a subtle fishing line and a water ripple.
      painter.setLineColor(Color(170,182,164,175));
      painter.drawLine(center+Vector2(width*.12f,-height*.24f),water);
    }
    const float bob=std::sin(clock/900.f+boat.offset)*.6f*zoom;
    painter.drawStretchTexture(sprite, Rect2D(center.x - width / 2, center.y - height * .72f+bob,
      center.x + width / 2, center.y + height * .28f+bob));
    sprite->setLighting(255,255,255);
  }
  // Small coastal birds: use the existing sea-fishing paths as water anchors.
  // No per-tile scans, physics or economic effects.
  if(zoom>=.45f) for(const auto& boat : riverBoats) {
    if(!boat.fishing || boat.buildingGroup || boat.path.size()<2) continue;
    const float cycle=std::fmod((clock+boat.offset)/11000.f,2.f);
    const float travel=cycle<=1.f ? cycle : 2.f-cycle;
    const float index=travel*(boat.path.size()-1);
    const int segment=std::min(int(boat.path.size())-2,int(index));
    const auto a=getScreenPoint(boat.path[segment]);
    const auto b=getScreenPoint(boat.path[segment+1]);
    for(int i=0;i<2;++i) {
      const auto location=a+(b-a)*(index-segment)-
        Vector2((i*18-9)*zoom,(32+i*8)*zoom);
      if(location.x<0 || location.y<0 || location.x>getWidth() || location.y>getHeight()) continue;
      const float wing=(2.5f+2.f*std::sin(clock/110.f+i))*zoom;
      const int shade=235-world.evolution.darkness()*100/1000;
      painter.setLineColor(Color(shade,shade,shade,220));
      painter.drawLine(location-Vector2(6*zoom,wing),location);
      painter.drawLine(location,location+Vector2(6*zoom,-wing));
    }
  }
}

void GameView::drawAirportFlights(Painter& painter) {
  const auto& world = getWorld();
  const int now = world.evolution.visualTime;
  int elapsed = (now - flightWaveStarted + 3600000) % 3600000;
  if(flightWaveStarted < 0 || elapsed >= (airportFlights.empty() ? 1500 : 60000)) {
    planAirportFlights();
    elapsed = 0;
  }

  constexpr int runwayRollMs = 5600;
  constexpr int offMapPauseMs = 2400;
  const Vector2 runwayAxis(345, -156);
  const Vector2 heading = runwayAxis / std::hypot(runwayAxis.x, runwayAxis.y);
  // Match the airport sprite's 6x6 anchor and its painted runway centerline.
  auto threshold = [this](MapPoint airport) {
    return getScreenPoint(airport.e(5).s(5)) + Vector2(-221, -131)*zoom;
  };
  auto liveAirport = [&](MapPoint point) {
    if(!inCity(point)) return false;
    const auto* building = world.map(point)->construction;
    return building && !building->isDead() && building->constructionGroup->group == GROUP_AIRPORT;
  };
  for(const auto& flight : airportFlights) {
    const int time = elapsed - flight.delay;
    if(time < 0 || !liveAirport(flight.departure) || !liveAirport(flight.arrival))
      continue;

    const bool local = flight.departure == flight.arrival;
    const Vector2 takeoffStart = threshold(flight.departure);
    const Vector2 takeoffEnd = takeoffStart + runwayAxis*zoom;
    const Vector2 landingStart = threshold(flight.arrival);
    const Vector2 landingEnd = landingStart + runwayAxis*zoom;
    const Vector2 gap = landingStart - takeoffEnd;
    const float distance = std::hypot(gap.x, gap.y) / zoom;
    const int cruiseMs = local ? 36000 : std::clamp(int(distance * 11), 12000, 46000);
    const int landingTime = runwayRollMs + cruiseMs;
    Vector2 location, direction = heading;
    float altitude = 0;

    if(time < runwayRollMs) {
      const float t = float(time) / runwayRollMs;
      location = takeoffStart + runwayAxis*(t*t*zoom);
    } else if(time < landingTime) {
      Vector2 a = takeoffEnd, d = landingStart;
      Vector2 startHeading = heading, endHeading = heading;
      float t = float(time - runwayRollMs) / cruiseMs;
      if(local) {
        const int legMs = (cruiseMs - offMapPauseMs) / 2;
        const int airTime = time - runwayRollMs;
        if(airTime < legMs) {
          d = getScreenPoint(MapPoint(flight.departure.x, -9));
          endHeading = d - a;
          endHeading = endHeading / std::hypot(endHeading.x, endHeading.y);
          t = float(airTime) / legMs;
          altitude = 132 * t * (2-t);
        } else if(airTime >= legMs + offMapPauseMs) {
          a = getScreenPoint(MapPoint(-9, flight.arrival.y));
          startHeading = d - a;
          startHeading = startHeading / std::hypot(startHeading.x, startHeading.y);
          t = float(airTime - legMs - offMapPauseMs) / legMs;
          altitude = 132 * (1-t*t);
        } else continue;
      } else {
        altitude = 132 * std::sin(t*3.14159265f);
      }

      // Cubic Bézier handles align with the runway direction on departure
      // and arrival, including when the destination lies behind the runway.
      const Vector2 span = d - a;
      const float length = std::hypot(span.x, span.y) / zoom;
      const float handle = std::clamp(length * .32f, 120.f, 560.f) * zoom;
      const Vector2 b = a + startHeading*handle;
      const Vector2 c = d - endHeading*handle;
      const float u = 1-t;
      location = a*(u*u*u) + b*(3*u*u*t) + c*(3*u*t*t) + d*(t*t*t);
      direction = (b-a)*(u*u) + (c-b)*(2*u*t) + (d-c)*(t*t);
    } else if(time < landingTime + runwayRollMs) {
      const float t = float(time - landingTime) / runwayRollMs;
      location = landingStart + (landingEnd-landingStart)*(t*(2-t));
    } else continue;

    location -= Vector2(0, (altitude+9)*zoom);
    const float margin = 56*zoom;
    if(location.x < -margin || location.y < -margin ||
       location.x > getWidth()+margin || location.y > getHeight()+margin)
      continue;

    // Sixteen headings of the same airliner painted on the parked apron.
    const int frame = (int(std::lround(std::atan2(direction.y, direction.x) / .39269908f)) + 16) % 16;
    Texture* aircraft = texture_manager->load("images/aircraft/airliner-" + std::to_string(frame) + ".png");
    const Vector2 radius(aircraft->getWidth()*zoom/2, aircraft->getHeight()*zoom/2);
    setNightTint(*aircraft, world.evolution.darkness());
    painter.drawStretchTexture(aircraft, Rect2D(location-radius, location+radius));
    aircraft->setLighting(255, 255, 255);
  }
}

void GameView::drawCircuitRaces(Painter& painter) {
  // Road centerline in the circuit sprite's coordinates.
  static const Vector2 route[] = {{110,188},{146,156},{255,143},{286,126},{284,94},
    {305,71},{367,64},{408,72},{442,100},{482,114},{522,115},{579,121},{616,147},
    {624,175},{655,191},{670,209},{648,228},{595,232},{552,257},{524,285},
    {470,295},{434,292},{410,273},{375,274},{349,302},{309,315},{263,300},
    {245,269},{199,248},{141,243},{106,225},{101,206}};
  constexpr size_t segments = sizeof(route)/sizeof(route[0]);
  static const auto distances = [] {
    std::array<float, segments+1> cumulative{};
    for(size_t i = 0; i < segments; ++i) {
      const auto delta = route[(i+1)%segments] - route[i];
      cumulative[i+1] = cumulative[i] + std::hypot(delta.x, delta.y);
    }
    return cumulative;
  }();
  const auto& world = getWorld();
  const Color colors[] = {Color(220,52,42),Color(70,145,246),Color(255,200,61)};
  for(const auto* building : world.map.constructions) {
    if(building->isDead() || building->constructionGroup->group != GROUP_RACING_CIRCUIT ||
       !static_cast<const CityBusiness*>(building)->operating) continue;
    const auto origin = getScreenPoint(building->point.e(5).s(5)) - Vector2(384,384)*zoom;
    for(int car = 0; car < 3; ++car) {
      const float lap = std::fmod(world.evolution.visualTime/30000.f + 1.f - car*.035f, 1.f);
      const float traveled = lap * distances.back();
      const size_t segment = std::upper_bound(distances.begin(), distances.end(), traveled) - distances.begin() - 1;
      const auto a = route[segment], b = route[(segment+1)%segments];
      const float fraction = (traveled-distances[segment]) / (distances[segment+1]-distances[segment]);
      const auto location = origin + (a + (b-a)*fraction)*zoom;
      const auto f = (b-a)*(zoom/std::hypot(b.x-a.x,b.y-a.y));
      const Vector2 side(-f.y,f.x);
      Vector2 chassis[] = {location+f*5, location+f*2+side*3, location-f*4+side*2,
                           location-f*5, location-f*4-side*2, location+f*2-side*3};
      painter.setFillColor(colors[car]);
      painter.fillPolygon(6,chassis);
      painter.setLineColor(Color(31,39,45));
      painter.drawLine(location-side*2, location+side*2);
    }
  }
}

void GameView::refreshHolidayCalendar() {

  const auto now = std::time(nullptr);
  const auto* local = std::localtime(&now);
  if(local && newYear.observe(*local)) {
    printStatusMessage("Happy New Year, City Steward!");
    setDirty();
  }
  calendarCheck = newYear.pollInterval();
  const bool wasFestive = festive;
  festive = local && CityEvolution::holiday(local->tm_mon + 1, local->tm_mday);
  getWorld().evolution.setHolidaySnow(festive);
  if(festive != wasFestive) {
    setMapDirty();
    setDirty();
  }
  if(!festive) {
    flightTime = -1;
    santaWait = 0;
    return;
  }
  if(!holidaySeed) holidaySeed = static_cast<unsigned>(now) ^ static_cast<unsigned>(SDL_GetTicks());
  if(!santaWait) santaWait = 480000 + holidaySeed % 420001;
}

void GameView::holidayClock(int elapsed) {
  newYear.advance(elapsed);
  calendarCheck -= elapsed;
  if(calendarCheck <= 0) refreshHolidayCalendar();
  if(!festive) return;
  if(flightTime>=0) {
    flightTime+=elapsed;
    if(flightTime>=16500) flightTime=-1;
  } else if((santaWait-=elapsed)<=0) {
    holidaySeed=holidaySeed*1664525u+1013904223u;
    santaWait=1200000+holidaySeed%900001;
    flightTime=0;
    getSound()->playSound("Santa",.32f);
  }
}

void GameView::drawSeason(Painter& painter,MapPoint origin,MapPoint front,int group) {
  const bool home=GROUP_IS_RESIDENCE(group);
  const auto* parkTile=group==GROUP_CITY_PARK
    ? static_cast<const Parkland*>(getWorld().map(origin)->reportingConstruction) : nullptr;
  const bool building=CityEvolution::develops(group);
  if(!parkTile && !building) return;
  const auto& e=getWorld().evolution;
  const int seed=origin.x*37+origin.y*19;
  const auto base=getScreenPoint(front);
  auto box=[&](float x,float y,float w,float h,Color color) {
    painter.setFillColor(color);
    painter.fillRectangle(Rect2D(base.x+x*zoom,base.y+y*zoom,
      base.x+(x+w)*zoom,base.y+(y+h)*zoom));
  };
  auto* c=getWorld().map(origin)->reportingConstruction;
  if(building && c && c->development) {
    // One landscaped frontage per level. Preserve the original footprint.
    for(int side=0;side<c->development;++side) {
      for(int i=0;i<6;++i) {
        const float x=(side?1:-1)*(7+4*i), y=-10-2*i;
        box(x,y,5,4,Color(49,74,40));
        box(x,y-2,5,3,Color(105,152,53));
        box(x+1,y-3,2,2,side?Color(244,108,91):Color(255,221,105));
      }
    }
  }
  // Path furniture and walkers use the paths laid down by the park tool.
  if(parkTile && parkTile->tileStyle()>0 && zoom>=.4f) {
    const int tileStyle=parkTile->tileStyle();
    if(tileStyle != 4 || !festive) {
      box(-24,-44,24,4,Color(109,69,41));
      box(-22,-40,21,3,Color(164,108,63));
      box(-22,-37,2,3,Color(55,47,38));
      box(-4,-37,2,3,Color(55,47,38));
    }
    if(e.darkness()>50 && tileStyle<4 && seed%3==0) {
      const auto lamp=base-Vector2(28,57)*zoom;
      const auto foot=base-Vector2(28,28)*zoom;
      const float night=e.darkness()/1000.f;
      drawLampGlow(painter,foot,Vector2(30,13)*zoom,Color(255,183,91,int(22*night)));
      drawLampGlow(painter,lamp,Vector2(13,13)*zoom,Color(255,212,135,int(36*night)));
      painter.setLineColor(Color(61,53,46));
      painter.drawLine(lamp,foot);
      box(-30,-59,4,4,Color(255,229,175));
    }
    if(e.pedestrians && tileStyle<4 && seed%3==0) {
      const int beat=(e.visualTime/40+seed*13)%160;
      const bool forward=beat<80;
      const float stride=forward?beat/80.f:(160-beat)/80.f;
      auto path=tileStyle==2 ? Vector2(-tileWidth/2,tileHeight/2)
                            : Vector2(tileWidth/2,tileHeight/2);
      const auto p=base-Vector2(0,tileHeight/2)+path*(stride-.5f);
      const char* direction=(tileStyle==2)==forward?"SW":"NE";
      auto* person=texture_manager->load(std::string("images/transit/pedestrian-")+direction+"-0"+
        std::to_string(beat/6%4)+".png");
      painter.drawStretchTexture(person,Rect2D(p.x-8*zoom,p.y-21*zoom,p.x+8*zoom,p.y+3*zoom));
    }
  }
  const bool snowy=e.snowCover>=3000 || e.currentWeather()==4;
  if(e.snowCover>=3000 && e.pedestrians && zoom>=.38f &&
     ((parkTile && parkTile->tileStyle()==0 && seed%5==0) ||
      (home && seed%7==0 && c && static_cast<const Residence*>(c)->local_population>0))) {
    // Two small children play on the foreground lawn, never on traffic lanes.
    const float phase=float((e.visualTime+seed*173)%6400)/3200.f;
    const bool reverse=phase>=1.f;
    const float t=phase-std::floor(phase);
    const float sway=std::sin(e.visualTime*.006f+seed)*2.5f;
    const float night=e.darkness()/1000.f;
    auto tone=[&](Color color) {
      return Color(int(color.r*(1-.40f*night)),int(color.g*(1-.35f*night)),
                   int(color.b*(1-.25f*night)),color.a);
    };
    for(int i=0;i<2;++i) {
      const float x=(i?18.f:-18.f)+sway*(i?1:-1), y=-15.f+(i?0:3);
      const bool throwing=(i==int(reverse) && t<.26f);
      const auto coat=tone(i?Color(198,71,65):Color(62,123,181));
      const float step=std::sin(e.visualTime*.013f+i)*1.7f;
      box(x-4,y-1,8,2,tone(Color(61,80,74,130)));
      box(x-2-step,y-5,2,5,tone(Color(39,47,56)));
      box(x+1+step,y-5,2,5,tone(Color(39,47,56)));
      box(x-3,y-12,6,8,coat);
      box(x-2,y-16,4,4,tone(Color(221,173,125)));
      box(x-3,y-18,6,3,tone(i?Color(239,205,105):Color(171,74,83)));
      box(x+(i?-5:3),y-(throwing?14:10),3,3,coat);
    }
    if(t>.26f && t<.85f) {
      const float flight=(t-.26f)/.59f;
      const float x=(reverse?1:-1)*(18-36*flight);
      const float y=-27-18*4*flight*(1-flight);
      box(x-1.5f,y,3,3,tone(Color(244,249,250)));
    }
  }
  if(!festive) return;
  const Color lights[]={Color(255,73,62),Color(255,223,108),Color(52,242,168),Color(142,212,255)};
  if(parkTile && parkTile->tileStyle()==4) {
    const auto centre=base-Vector2(0,tileHeight*.42f);
    const auto* tree=texture_manager->load("images/holiday/christmas-tree.png");
    const float height=144*zoom;
    const float width=height*tree->getWidth()/tree->getHeight();
    const float night=e.darkness()/1000.f;
    drawLampGlow(painter,centre,Vector2(62,23)*zoom,Color(255,189,89,int(44*night)));
    drawLampGlow(painter,centre-Vector2(0,height*.92f),Vector2(28,29)*zoom,
      Color(255,211,113,int(29*night)));
    painter.drawStretchTexture(tree,Rect2D(centre.x-width*.5f,centre.y-height,
      centre.x+width*.5f,centre.y));
  } else if(home || (building && seed%2==0)) {
    const float night=e.darkness()/1000.f;
    drawLampGlow(painter, base-Vector2(0,39)*zoom, Vector2(46,14)*zoom,
      Color(255,187,93,int(26*night)));
    const int span=snowy?8:6;
    for(int i=-span;i<=span;++i) {
      const float y=-42-std::abs(i)*2.4f;
      box(i*6-3,y,6,1,Color(45,82,51));
      box(i*6-2,y-2,5,5,Color(255,213,98,58));
      const auto light=lights[(seed+i+8)%4];
      drawLampGlow(painter,base+Vector2(i*6,y)*zoom,Vector2(5,5)*zoom,
        Color(light.r,light.g,light.b,int(25*night)));
      box(i*6-1,y,3,3,light);
    }
  }
}

void GameView::drawSleigh(Painter& painter) {
  const float t=flightTime/16500.f;
  const int animation=(flightTime/95)%8;
  const auto* sleigh=texture_manager->load("images/holiday/santa-gallop-"+std::to_string(animation)+".png");
  const float width=std::clamp(getWidth()*.125f,135.f,240.f);
  const float height=width*sleigh->getHeight()/sleigh->getWidth();
  const float x=t*(getWidth()+width)-width;
  const float y=getHeight()*(.20f+(holidaySeed%11)*.01f-.10f*std::sin(t*3.14159f))
                +6*std::sin(t*25);
  const float night=getWorld().evolution.darkness()/1000.f;
  drawLampGlow(painter,Vector2(x+width*.25f,y+height*.64f),Vector2(width*.28f,height*.6f),
    Color(255,185,89,int(29*night)));
  painter.drawStretchTexture(sleigh,Rect2D(x,y,x+width,y+height));
}

// Screen-space bursts stay over the city during pans. The clock and particle
// directions are independent of game speed, saved weather and simulation RNG.
void GameView::drawFireworks(Painter& painter) {
  const float seconds=newYear.milliseconds()*.001f;
  const float width=getWidth(), height=getHeight();
  const float scale=std::min(width/1280.f,height/720.f);
  const Color palette[]={Color(255,197,77),Color(102,232,255),Color(255,106,142),
                         Color(172,145,255),Color(103,255,185)};
  auto trail=[&](Vector2 head,Vector2 tail,Color hue,float opacity,float radius) {
    hue.a=static_cast<unsigned char>(std::clamp(opacity,0.f,1.f)*255);
    painter.setLineColor(hue);
    painter.drawLine(tail,head);
    painter.setFillColor(Color(255,245,205,hue.a));
    painter.fillRectangle(Rect2D(head.x-radius,head.y-radius,head.x+radius,head.y+radius));
  };
  // A staggered opening, followed by a short, denser finale.
  for(int i=0;i<23;++i) {
    const float launch=i<14 ? 1.22f*i : 17.1f+(i-14)*.48f;
    const float rise=.78f+.07f*(i%4);
    const float t=seconds-launch-rise;
    if(t < -rise || t>=2.05f) continue;
    const Color hue=palette[i%5];
    const Vector2 centre(width*(.21f+.58f*((i*7+5)%17)/16.f),
                         height*(.22f+.19f*((i*5+2)%9)/8.f));
    if(t<0) {
      auto rocket=[&](float u) {
        return centre+Vector2((i%2?1.f:-1.f)*43*scale*u,height*(.18f*u+.29f*u*u));
      };
      const auto head=rocket(-t/rise);
      drawLampGlow(painter,head,Vector2(6,6)*scale,Color(255,197,100,55));
      trail(head,rocket((-t+.055f)/rise),hue,.95f,1.6f*scale);
      continue;
    }
    const float glow=std::max(0.f,1.f-3.f*t);
    drawLampGlow(painter,centre,Vector2(36,36)*scale,Color(hue.r,hue.g,hue.b,int(94*glow)));
    for(int k=0;k<48;++k) {
      const float life=1.25f+.075f*((k*7+i)%11);
      if(t>=life) continue;
      const float angle=2.399963f*k+i*.84f;
      const float speed=(k%3==0?92.f:170.f)+float((k*31+i*17)%59);
      const Vector2 v(std::cos(angle)*speed,std::sin(angle)*speed);
      auto spark=[&](float age) {
        const float travel=(1.f-std::exp(-1.55f*age))/1.55f;
        return centre+(v*travel+Vector2(8*age*age,37*age*age))*scale;
      };
      const float fade=std::min(1.f,(life-t)*1.5f);
      trail(spark(t),spark(std::max(0.f,t-.115f)),k%3?hue:Color(255,218,136),
            fade,scale*(.65f+.65f*fade));
    }
  }
}

// Original fictional landmark and optional nocturnal visitor.
void GameView::drawCastle(Painter& painter, MapPoint front) {
  auto* texture=texture_manager->load("images/landmarks/dracula-castle.png");
  const float width=tileWidth*3.4f;
  const float height=width*texture->getHeight()/texture->getWidth();
  const auto p=getScreenPoint(front);
  if(p.x+width/2<0 || p.x-width/2>getWidth() || p.y<0 || p.y-height>getHeight()) return;
  const auto& sky=getWorld().evolution;
  setNightTint(*texture,sky.darkness(),0,false);
  painter.drawStretchTexture(texture,Rect2D(p-Vector2(width/2,height),p+Vector2(width/2,0)));
  texture->setLighting(255,255,255);
}

void GameView::drawCastleVisitor(Painter& painter) {
  const auto& w=getWorld();
  if(hideHigh || zoom<.35f || w.evolution.darkness()<600 ||
      !w.map.is_visible(w.map.castle) || !w.map.is_visible(w.map.castleVisit)) return;
  const auto* h=dynamic_cast<const Residence*>(w.map(w.map.castleVisit)->reportingConstruction);
  if(!h || h->isDead() || h->local_population<=0) return;
  const int size=w.map(w.map.castle)->haunted?Terrain::legacyCastleSize:Terrain::castleSize;
  const auto castle=getScreenPoint(w.map.castle.e(size-1).s(size-1))-Vector2(0,85*zoom*size/3.f);
  const auto door=getScreenPoint(h->point.e(h->constructionGroup->size-1).s(h->constructionGroup->size-1))-Vector2(0,5*zoom);
  const float t=float(w.evolution.visualTime%30000)/1000.f;
  if(t>=22.f) return;
  if(t>=8.f && t<14.f) {
    // A small cloaked figure pauses and knocks, then turns back into a bat.
    const auto p=door+Vector2(-11,0)*zoom;
    Vector2 cloak[]={p+Vector2(-5,0)*zoom,p+Vector2(-3,-13)*zoom,
      p+Vector2(3,-13)*zoom,p+Vector2(5,0)*zoom};
    painter.setFillColor(Color(42,28,49));
    painter.fillPolygon(4,cloak);
    painter.setFillColor(Color(197,183,168));
    painter.fillRectangle(Rect2D(p+Vector2(-2,-18)*zoom,p+Vector2(2,-13)*zoom));
    painter.setLineColor(Color(117,73,81));
    painter.drawLine(p+Vector2(1,-10)*zoom,p+Vector2(7+2*std::sin(t*12),-8)*zoom);
    return;
  }
  const float blend=t<8.f?t/8.f:1.f-(t-14.f)/8.f;
  const auto p=castle+(door-castle)*blend-
    Vector2(0,std::sin(blend*3.14159265f)*45*zoom);
  if(p.x<0 || p.x>getWidth() || p.y<0 || p.y>getHeight()) return;
  const float flap=std::sin(t*18)*5;
  Vector2 bat[]={p+Vector2(-11,-3-flap)*zoom,p+Vector2(-5,-2)*zoom,
    p+Vector2(-2,-3)*zoom,p+Vector2(0,1)*zoom,p+Vector2(2,-3)*zoom,
    p+Vector2(5,-2)*zoom,p+Vector2(11,-3-flap)*zoom,p+Vector2(7,4)*zoom,
    p+Vector2(3,2)*zoom,p+Vector2(0,6)*zoom,p+Vector2(-3,2)*zoom,p+Vector2(-7,4)*zoom};
  painter.setFillColor(Color(30,20,37));
  painter.fillPolygon(12,bat);
}
