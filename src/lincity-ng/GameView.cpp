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
#include "lincity/traffic_era.hpp"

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


const int scale3d = 128; // guestimate value for good looking 3d view;

const float GameView::defaultTileWidth = 128;
const float GameView::defaultTileHeight = 64;
const float GameView::defaultZoom = 1.0;    // fastest drawing

namespace {

void setNightTint(Texture& texture, int darkness, int cloud = 0, bool powered = false)
{
    const int strength = powered ? 57 : 85;
    texture.setLighting(255 - darkness * strength / 1000 - cloud,
        255 - darkness * (strength - 12) / 1000 - cloud,
        255 - darkness * (strength - 33) / 1000 - cloud);
}

void drawLampGlow(Painter& painter, Vector2 center, Vector2 radius, Color color)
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

} // namespace

GameView::GameView() {
    keyScrollState = SCROLL_NONE;
    mouseScrollState = SCROLL_NONE;
}

GameView::~GameView() {
  for(auto* resource : publishedTileGroups) {
    resource->graphicsInfoVector.clear();
    resource->images_loaded = false;
  }
}

TileImageLoader::TileImageLoader(std::filesystem::path directory)
  : tileDirectory(std::move(directory)) {
  startuplog::mark("tile image loading started");
  thread = SDL_CreateThread(run, "TileLoader", this);
  if(!thread)
    run(this);
}

TileImageLoader::~TileImageLoader() {
  stopLoadingTiles.store(true, std::memory_order_relaxed);
  if(thread)
    SDL_WaitThread(thread, nullptr);
}

int TileImageLoader::run(void* data) {
  auto& loader = *static_cast<TileImageLoader*>(data);
  try {
    loader.readTileImages();
  } catch(...) {
    loader.tileLoadError = std::current_exception();
  }
  loader.tileImagesReady.store(true, std::memory_order_release);
  return 0;
}

void GameView::useTilePreload(std::unique_ptr<TileImageLoader> loader) {
  if(!tileLoader && !tileImagesPublished)
    tileLoader = std::move(loader);
}

void
GameView::parse(xmlpp::TextReader& reader) {
  while(reader.move_to_next_attribute()) {
    xmlpp::ustring name = reader.get_name();
    xmlpp::ustring value = reader.get_value();
    if(parseAttribute(reader));
    else
      unexpectedXmlAttribute(reader);
  }
  reader.move_to_element();

  const auto tileDirectory = getConfig()->appDataDir.get() / "images" / "tiles";
  blankGraphicsInfo.sprite = std::make_shared<TileSprite>();
  auto& blank = *blankGraphicsInfo.sprite;
  blank.image.reset(IMG_Load((tileDirectory / "blank.png").string().c_str()));
  if(!blank.image)
    throw std::runtime_error(fmt::format("could not load blank tile: {}", SDL_GetError()));
  blankGraphicsInfo.x = blank.image->w / 2;
  blankGraphicsInfo.y = blank.image->h;
  uploadTileSprite(blank);

  //GameView is resizable
  setFlags(FLAG_RESIZABLE);

  //start at location from savegame
  zoom = defaultZoom;
  tileWidth = defaultTileWidth * zoom;
  tileHeight = defaultTileHeight * zoom;

  mouseInGameView = false;
  dragging = false;
  leftButtonDown = false;
  roadDragging = false;
  ctrDrag = false;
  areaBulldoze = false;
  startRoad = MapPoint(0, 0);
  tileUnderMouse = MapPoint(0, 0);
  hideHigh = false;
  showTerrainHeight = false;
  cursorSize = 0;

  mapOverlay = overlayNone;
  buttonsConnected = false;
  lastStatusMessage = "";
  refreshMap = true;
}

void
GameView::setGame(Game *game) {
      this->game = game;
    hideHigh=false; analysisLayer=0; mapOverlay=overlayNone; updateBuildingViewIndicator(); setMapDirty();
  game->getMiniMap().mapChanged.connect([this](){
    if(mapOverlay != overlayNone || analysisLayer) {
      setDirty();
      setMapDirty();
    }
  });
}

World&
GameView::getWorld() const {
  return game->getWorld();
}

UserOperation *
GameView::getUserOperation() const {
  return &game->getUserOperation();
}

/*
 * Connect to GUI-Buttons.
 */
void GameView::connectButtons(){
    if( buttonsConnected ){
        return;
    }
    buttonsConnected = true;
    Component* root = this;
    while( root->getParent() ){
        root = root->getParent();
    }
    updateBuildingViewIndicator();
    Button* button = getButton( *root, "hideHighBuildings" );
    button->clicked.connect(std::bind(&GameView::buttonClicked, this, _1));

    button = getButton( *root, "showTerrainHeight" );
    button->clicked.connect(std::bind(&GameView::buttonClicked, this, _1));

    button = getButton( *root, "mapOverlay" );
    button->clicked.connect(std::bind(&GameView::buttonClicked, this, _1));
}

/*
 * Handle Clicks on Button.
 */
void GameView::updateBuildingViewIndicator(){Component* root=this;while(root->getParent())root=root->getParent();if(auto* b=dynamic_cast<Button*>(root->findComponent("ShowBuildingsButton")))b->setCaptionText(hideHigh?"Buildings hidden - show":"Buildings visible - hide");}
void GameView::buttonClicked( Button* button ){
    std::string name = button->getName();
    if(name=="ShowBuildingsButton"){hideHigh=!hideHigh;updateBuildingViewIndicator();setDirty();setMapDirty();return;}
    if( name == "hideHighBuildings" ){
        hideHigh = !hideHigh;
        updateBuildingViewIndicator();
        setDirty();
        setMapDirty();
        return;
    }
    if( name == "showTerrainHeight" ){
        if(getWorld().map.alt_step != 0) {
            showTerrainHeight = !showTerrainHeight;
        } else { // map is completely flat
            showTerrainHeight = false;
        }
        setDirty();
        return;
    }
    if( name == "mapOverlay" ){
        if(analysisLayer) { chooseLayer(0); return; }
        mapOverlay = (mapOverlay + 1) % (overlayMAX + 1);
        setDirty();
        setMapDirty();
        return;
    }
    std::cerr << "GameView::buttonClicked# Unhandled Button '" << name <<"',\n";
}

/*
 * size in Tiles of marking under Cursor
 * atm 0 is an outlined Version of size 1.
 */
void GameView::setCursorSize( int size )
{
    if( size != cursorSize )
    {
        cursorSize = size;
        setDirty();
    }
}

/*
 * evaluate main_screen_originx and main_screen_originy
 */
void GameView::readOrigin( bool redraw /* = true */ ) {
  show(getWorld().map.recentPoint, redraw);
}

/*
 * set main_screen_originx and main_screen_originy
 */
void GameView::writeOrigin() {
  getWorld().map.recentPoint = getCenter().x;
}

/*
 *  Get Tile in Center of Screen.
 */
MapPoint GameView::getCenter(){
    Vector2 center( getWidth() / 2, getHeight() / 2 );
    return getTile( center );
}

/*
 * Adjust the Zoomlevel.
 */
void GameView::setZoom(float newzoom){
    MapPoint centerTile  = getCenter();

    //if ( newzoom < .0625 ) return;
    if ( newzoom < .0312 ) return;
    if ( newzoom > 4 ) return;

    zoom = newzoom;

    // fix rounding errors...
    if(fabs(zoom - 1.0) < .01)
    {   zoom = 1;}

    tileWidth = defaultTileWidth * zoom;
    tileHeight = defaultTileHeight * zoom;

    //Show the Center
    show( centerTile );
}

void GameView::zoomMouse(float factor, Vector2 mousepos) {
    float newzoom = zoom * factor;

    //if ( newzoom < .0625 ) return;
    if (newzoom < .0312) {
        newzoom = .0312;
        factor = newzoom / zoom;
    }
    if(newzoom > 4) {
        newzoom = 4;
        factor = newzoom / zoom;
    }
    if(fabs(newzoom - 1.0) < .01) {
      // fix rounding errors...
      newzoom = 1;
      factor = newzoom / zoom;
    }

    zoom = newzoom;

    tileWidth = defaultTileWidth * zoom;
    tileHeight = defaultTileHeight * zoom;

    viewport = (viewport + mousepos) * factor - mousepos;
    constrainViewportPosition(true);

    viewportUpdated();
    setDirty();
}

/* set Zoomlevel to 100% */
void GameView::resetZoom(){
    setZoom( defaultZoom );
}

/* increase Zoomlevel */
void GameView::zoomIn(){
    setZoom( zoom * sqrt( 2.f ) );
}

/** decrease Zoomlevel */
void GameView::zoomOut(){
    setZoom( zoom / sqrt( 2.f ) );
}

/**
 *  Show City Tile(x/y) by centering the screen
 *  redraw = false is used on initialisation.
 */
void GameView::show( MapPoint map , bool redraw /* = true */ )
{
    Vector2 center;
    center.x = ( map.x - map.y ) * ( tileWidth / 2 );
    center.y = ( map.x + map.y ) * ( tileHeight / 2 ) + ( tileHeight / 2 );
    if( redraw ){
        viewport.x = center.x - ( getWidth() / 2 );
        viewport.y = center.y - ( getHeight() / 2 );
        viewportUpdated();
        setDirty();
    } else { //on startup getWidth is 0.
        viewport.x = center.x - ( getConfig()->videoX.get() / 2 );
        viewport.y = center.y - ( getConfig()->videoY.get() / 2 );
    }
}

namespace {
enum class SnowMaterial { None, Ground, Paving, Roof };

SnowMaterial snowMaterial(const std::string& group) {
  if(group=="Green" || group=="Desert" || group.rfind("Tree",0)==0 ||
     group=="CityPark" || group=="ParklandPlane" || group=="Farm")
    return SnowMaterial::Ground;
  if(group=="Road" || group=="Track" || group=="Rail" || group=="RoadBridge" ||
     group=="TrackBridge" || group=="RailBridge")
    return SnowMaterial::Paving;
  if(group.rfind("Residential",0)==0 || group.rfind("residential-",0)==0 ||
     group.rfind("office-",0)==0 || group.rfind("Market",0)==0 ||
     group.rfind("TransitBus",0)==0 || group=="Dacha" || group=="Villa" ||
     group=="LuxuryHome" || group=="Cinema" || group=="EvolutionCafe" ||
     group=="EvolutionFoodhall" || group=="School" || group=="University" ||
     group=="Health" || group=="CityMuseum" || group=="CityHotel" ||
     group=="GeorgianChurch" || group=="FireStation" || group=="PoliceStation" ||
     group=="LumberSawmill" || group=="WoodFarm" || group=="Airport" ||
     group=="EvolutionWarehouse" || group=="LargeWarehouse" || group=="ResidentialTower" ||
     group.rfind("Industry",0)==0 || group=="ComputerFactory" || group=="CarFactory" ||
     group=="OilRefinery" || group=="JewelryShop" || group=="Harbor" || group=="Mill" ||
     group=="RegionalHospital" || group=="UniversityCampus" || group=="ConventionCenter" ||
     group=="DeliveryHub" || group=="DataCenter" || group=="CityWinery" ||
     group=="SparklingCellar" || group=="CityDistillery")
    return SnowMaterial::Roof;
  return SnowMaterial::None;
}

// Build an alpha mask over each original sprite so snow follows its silhouette.
// Its opacity is driven independently by precipitation and thaw.
SDL_Surface* makeSnowLayer(SDL_Surface* source,SnowMaterial material) {
  if(!source || material==SnowMaterial::None) return nullptr;
  auto* mask=SDL_ConvertSurface(source,SDL_PIXELFORMAT_RGBA32);
  if(!mask) return nullptr;
  if(!SDL_LockSurface(mask)) { SDL_DestroySurface(mask); return nullptr; }
  for(int y=0;y<mask->h;++y) {
    auto* row=static_cast<Uint8*>(mask->pixels)+y*mask->pitch;
    for(int x=0;x<mask->w;++x) {
      auto* pixel=row+x*4;
      if(pixel[3]==0) continue;
      const int luma=(3*pixel[0]+6*pixel[1]+pixel[2])/10;
      const unsigned patch=(unsigned(x/5)*1664525u ^ unsigned(y/4)*2246822519u);
      const int texture=int((patch^(patch>>13))%29)-14;
      int alpha=0;
      const float h=float(y)/mask->h;
      switch(material) {
        case SnowMaterial::Ground: alpha=145+texture+luma/4; break;
        case SnowMaterial::Paving: {
          // Uneven shoulders and lighter ploughed surface. Keep the dark road readable.
          const float across=std::abs(float(x)/mask->w-.5f);
          alpha=24+int(90*across)+texture+(h<.21f || h>.78f ? 24 : 0);
          break;
        }
        case SnowMaterial::Roof: {
          const int brightness=std::max({pixel[0],pixel[1],pixel[2]});
          const int spread=brightness-std::min({pixel[0],pixel[1],pixel[2]});
          const bool roofColor=(pixel[0]>pixel[1]+15 && pixel[1]>=pixel[2]) || spread<36;
          alpha=h<.50f && roofColor ? 125+luma/4 : h<.60f ? 42 : 13;
          alpha+=texture;
          if(brightness<50) alpha/=3;
          break;
        }
        case SnowMaterial::None: break;
      }
      pixel[0]=static_cast<Uint8>(190+luma/5);
      pixel[1]=static_cast<Uint8>(206+luma/6);
      pixel[2]=static_cast<Uint8>(219+luma/8);
      pixel[3]=static_cast<Uint8>(pixel[3]*std::clamp(alpha,0,235)/255);
    }
  }
  SDL_UnlockSurface(mask);
  return mask;
}
}

void TileImageLoader::readTileImages() {
  xmlpp::TextReader reader((tileDirectory / "images.xml").string());
  std::unordered_map<std::string, std::shared_ptr<TileSprite>> sprites;
  std::vector<GraphicsInfo>* frames = nullptr;
  std::string group;
  std::size_t frameCount = 0;
  while(!stopLoadingTiles.load(std::memory_order_relaxed) && reader.read()) {
    const auto type = reader.get_node_type();
    const auto element = reader.get_name();
    if(element == "group" && (type == xmlpp::TextReader::NodeType::Element ||
                               type == xmlpp::TextReader::NodeType::EndElement))
      frames = nullptr;
    if(type != xmlpp::TextReader::NodeType::Element)
      continue;
    if(element == "resourceID") {
      group = reader.get_attribute("name");
      if(group.empty())
        missingXmlAttribute(reader, "name");
      frames = &decodedTileGroups[group];
    } else if(element == "image" && frames) {
      const std::string file = reader.get_attribute("file");
      if(file.empty())
        missingXmlAttribute(reader, "file");
      auto [entry, inserted] = sprites.try_emplace(file);
      if(inserted) {
        entry->second = std::make_shared<TileSprite>();
        entry->second->image.reset(IMG_Load((tileDirectory / file).string().c_str()));
        entry->second->snowImage.reset(makeSnowLayer(entry->second->image.get(),snowMaterial(group)));
        if(!entry->second->image)
          fmt::println(stderr, "warning: failed to load tile image {:?}: {}", file, SDL_GetError());
      }

      auto sprite = entry->second;
      const auto x = reader.get_attribute("x");
      const auto y = reader.get_attribute("y");
      auto& frame = frames->emplace_back();
      frame.x = x.empty() ? (sprite->image ? sprite->image->w / 2 : 64) : xmlParse<int>(x);
      frame.y = y.empty() ? (sprite->image ? sprite->image->h : 32) : xmlParse<int>(y);
      frame.nightKey = group + ":" + std::to_string(frames->size() - 1);
      frame.sprite = std::move(sprite);
      ++frameCount;
    }
  }
  if(!stopLoadingTiles.load(std::memory_order_relaxed))
    startuplog::mark(fmt::format("tile images decoded ({} files for {} frames)", sprites.size(), frameCount));
}

void GameView::publishTileImages() {
  if(tileImagesPublished) return;
  if(!tileLoader)
    tileLoader = std::make_unique<TileImageLoader>(getConfig()->appDataDir.get() / "images" / "tiles");
  if(!tileLoader->tileImagesReady.load(std::memory_order_acquire)) return;

  if(tileLoader->tileLoadError)
    std::rethrow_exception(tileLoader->tileLoadError);
  auto& decodedTileGroups = tileLoader->decodedTileGroups;
  publishedTileGroups.reserve(decodedTileGroups.size());
  std::unordered_set<TileSprite*> queued;
  for(auto& [id, frames] : decodedTileGroups) {
    const auto group = ResourceGroup::resMap.find(id);
    if(group == ResourceGroup::resMap.end()) {
      fmt::println(stderr, "warning: unknown resourceID in images.xml: {}", id);
      continue;
    }
    auto* resource = group->second;
    resource->graphicsInfoVector = std::move(frames);
    resource->images_loaded = true;
    publishedTileGroups.push_back(resource);
    for(const auto& frame : resource->graphicsInfoVector)
      if(frame.sprite->image && queued.insert(frame.sprite.get()).second)
        tileUploadQueue.push_back(frame.sprite.get());
  }
  tileLoader.reset();
  tileImagesPublished = true;
  refreshMap = true;
}

/*
 * Scroll the map.
 */
void GameView::scroll(float elapsedTime)
{
    int scrollState = keyScrollState | mouseScrollState;
    if( scrollState == SCROLL_NONE ) {
        return;
    }

    //TODO: scroll speed should be configurable
    // The sqrt(zoom) makes it feel like the same speed at different zoom
    // levels.
    float amt = (elapsedTime * 1000) * 0.5 * sqrt(zoom);
    Vector2 dir = Vector2(0,0);

    if( keyScrollState & SCROLL_SHIFT_ALL ) {
        amt *= 4;
    }

    if( scrollState & SCROLL_UP_ALL ) {
        dir.y -= 1;
    }
    if( scrollState & SCROLL_DOWN_ALL ) {
        dir.y += 1;
    }
    if( scrollState & SCROLL_LEFT_ALL ) {
        dir.x -= 1;
    }
    if( scrollState & SCROLL_RIGHT_ALL ) {
        dir.x += 1;
    }

    if(dir == Vector2(0,0)) return;

    // The sqrt((float)tileWidth / tileHeight) makes vertical/horizonal
    // scrolling feel like the same speed. Surprisingly, without the square
    // root, it doesn't feel right.
    float norm = hypot(dir.x * sqrt((float)tileWidth / tileHeight), dir.y);
    // This makes diagonal scrolling parallel to map components.
    dir.x *= (float)tileWidth / tileHeight;
    viewport += dir * amt / norm;
    constrainViewportPosition(false);

    viewportUpdated();
    setDirty();
}

bool GameView::constrainViewportPosition(bool useScrollCorrection) {
  //If the centre of the Screen is not Part of the city
  //adjust viewport so it is.
  if(useScrollCorrection)
    viewport += scrollCorrection * zoom;
  Vector2 center = viewport + (Vector2(getWidth(), getHeight()) / 2);
  Vector2 centerTile = Vector2(
    center.y / tileHeight + center.x / tileWidth,
    center.y / tileHeight - center.x / tileWidth
  );
  bool outside = false;
  int mapSize = getWorld().map.len();
  if(centerTile.x < 1) {
      centerTile.x = 1;
      outside = true;
  }
  else if(centerTile.x > mapSize - 1) {
      centerTile.x = mapSize - 1;
      outside = true;
  }
  if(centerTile.y < 1) {
      centerTile.y = 1;
      outside = true;
  }
  else if(centerTile.y > mapSize - 1) {
      centerTile.y = mapSize - 1;
      outside = true;
  }

  if(outside) {
      Vector2 vpOld = viewport;
      center.x = ( centerTile.x - centerTile.y ) * tileWidth / 2;
      center.y = ( centerTile.x + centerTile.y ) * tileHeight / 2;
      viewport = center - (Vector2(getWidth(), getHeight()) / 2);
      if(useScrollCorrection)
        scrollCorrection = (vpOld - viewport) / zoom;
      else
        scrollCorrection = Vector2(0,0);
      viewportUpdated();
      setDirty();
      return true;
  }
  else {
    scrollCorrection = Vector2(0,0);
    return false;
  }
}

namespace {
constexpr int ParkZone = -1;
const char* parkPlacementProblem(const World& world, MapPoint a, MapPoint b) {
  const MapPoint first(std::min(a.x,b.x), std::min(a.y,b.y));
  const MapPoint last(std::max(a.x,b.x), std::max(a.y,b.y));
  if(!world.map.is_visible(first) || !world.map.is_visible(last))
    return N_("Keep the park inside the city map.");

  const long long area = 1LL * (last.x-first.x+1) * (last.y-first.y+1);
  Message::ptr reason;
  if(!cityParkGroup.can_build(world, reason) ||
     world.total_money < area * cityParkGroup.getCosts(world))
    return N_("The treasury cannot cover this park. Try a smaller area.");

  for(int y=first.y; y<=last.y; ++y)
    for(int x=first.x; x<=last.x; ++x)
      if(!cityParkGroup.can_build_here(world,{x,y},reason))
        return N_("Parks need clear land. Buildings and water block placement.");
  return nullptr;
}

void placeCityPark(World& world, MapPoint a, MapPoint b, GameView& view) {
  if(const auto* problem = parkPlacementProblem(world, a, b)) {
    view.printStatusMessage(_(problem));
    return;
  }
  const int left = std::min(a.x,b.x), top = std::min(a.y,b.y);
  const int right = std::max(a.x,b.x), bottom = std::max(a.y,b.y);
  const int width = right-left+1, height = bottom-top+1;
  const int centerX=(left+right)/2, centerY=(top+bottom)/2;
  for(int y=top; y<=bottom; ++y) for(int x=left; x<=right; ++x) {
    const MapPoint p(x,y);
    world.buildConstruction(cityParkGroup,p);
    const int style = x==centerX && y==centerY ? 4
      : x==centerX ? 1 : y==centerY ? 2 : 0;
    static_cast<Parkland*>(world.map(p)->reportingConstruction)->setParkTile(style);
  }
  view.printStatusMessage("Built a " + std::to_string(width) + "×" + std::to_string(height) + " City Park.");
}
}

void GameView::beginCityPark() {
  beginDistrictZone(ParkZone);
}

void GameView::cancelCityPark() {
  if(districtMode && districtType == ParkZone) {
    districtMode = false;
    districtDrag = false;
    setDirty();
  }
}

void GameView::beginDistrictZone(int type) {
  districtMode = true; districtDrag = false; districtType = type;
  roadDragging = false; areaBulldoze = false; leftButtonDown = false;
  printStatusMessage(type == ParkZone ? "Drag over clear land to build a City Park. Esc cancels." : type == 0 ? std::string("Drag a rectangle on the map for the mayor's work zone. Esc cancels.")
    : std::string("Drag a rectangle on the map for the new ") + CityEvolution::districtTypeName(type) + " district. It may cover existing buildings. Esc cancels.");
  setDirty();
}

void
GameView::event(const Event& event) {
  // District zone mode: a left-button drag selects the rectangle; nothing is built or bulldozed.
  if(districtMode) {
    if(event.type == Event::KEYDOWN && event.scancode == SDL_SCANCODE_ESCAPE) {
      districtMode = false; districtDrag = false; printStatusMessage("Area selection cancelled."); setDirty(); return;
    }
    if(event.type == Event::MOUSEBUTTONDOWN && event.mousebutton == SDL_BUTTON_LEFT && event.inside) {
      districtStart = districtEnd = getTile(event.mousepos); districtDrag = true; setDirty(); return;
    }
    if(event.type == Event::MOUSEMOTION && districtDrag) { districtEnd = getTile(event.mousepos); setDirty(); }
    if(event.type == Event::MOUSEBUTTONUP && event.mousebutton == SDL_BUTTON_LEFT && districtDrag) {
      districtEnd = getTile(event.mousepos);
      districtDrag = false; districtMode = districtType == ParkZone;
      auto& world = getWorld();
      if(districtType == ParkZone) {
        if(event.inside)
          placeCityPark(world, districtStart, districtEnd, *this);
        else
          printStatusMessage(_("Release over the map to build the park."));
      } else if(!event.inside) {
        printStatusMessage("Release over the map to designate a zone.");
      } else if(districtType == 0) {
        game->mayorZoneDrawn(districtStart.x, districtStart.y, districtEnd.x, districtEnd.y);
      } else if(world.evolution.addDistrict(world, districtType, districtStart.x, districtStart.y, districtEnd.x, districtEnd.y, "")) {
        game->districtDrawn(int(world.evolution.districts.size()) - 1);
      } else {
        printStatusMessage("That zone is too small or you already have 12 districts. Drag at least 2x2 tiles.");
      }
      setDirty(); return;
    }
    if(event.type == Event::MOUSEBUTTONUP || event.type == Event::MOUSEBUTTONDOWN) return;
  }
  switch(event.type) {
  case Event::MOUSEMOTION: {
    if(dragging) {
      viewport -= event.mousemove;
      constrainViewportPosition(true);
      viewportUpdated();
      setPanningCursor();
      setDirty();
      break;
    }
    else {
      scrollCorrection = Vector2(0,0);
    }

    mouseScrollState = SCROLL_NONE;
    if(event.mousepos.x < scrollBorder)
      mouseScrollState |= SCROLL_LEFT;
    else if(event.mousepos.x > getWidth() - scrollBorder)
      mouseScrollState |= SCROLL_RIGHT;

    if(event.mousepos.y < scrollBorder)
      mouseScrollState |= SCROLL_UP;
    else if(event.mousepos.y > getHeight() - scrollBorder)
      mouseScrollState |= SCROLL_DOWN;

    if(!event.inside) {
      mouseInGameView = false;
      break;
    }
    mouseInGameView = true;

    MapPoint tile = getTile(event.mousepos);
    if(!roadDragging && leftButtonDown && cursorSize == 1
      && getUserOperation()->action != UserOperation::ACTION_EVACUATE
    ) {
      roadDragging = true;
      startRoad = tile;
      areaBulldoze = (SDL_GetModState() & SDL_KMOD_CTRL);
    }

    if(roadDragging && cursorSize != 1) {
      roadDragging = false;
      areaBulldoze = false;
      ctrDrag = false;
    }
    // bulldoze at once while still dragging

    if(roadDragging && !areaBulldoze
      && getUserOperation()->action == UserOperation::ACTION_BULLDOZE
      && tile != startRoad
    ) {
      game->executeUserOperation(startRoad);
      startRoad = tile;
    }

    if(tileUnderMouse != tile) {
      tileUnderMouse = tile;
      setDirty();
      //update mps target
      if(getUserOperation()->action == UserOperation::ACTION_EVACUATE)
        game->getMpsMap().setTile(
          game->getWorld().map.is_visible(tile)
          ? game->getWorld().map(tile)
          : nullptr
        );
    }
  } break;
  case Event::MOUSEBUTTONDOWN: {
    if(!event.inside);
    else if(event.mousebutton == SDL_BUTTON_MIDDLE) {
      dragging = true;
      ctrDrag = false;
      mouseScrollState = SCROLL_NONE;
    }
    else if(event.mousebutton == SDL_BUTTON_LEFT) {
      roadDragging = false;
      areaBulldoze = false;
      ctrDrag = false;
      leftButtonDown = true;
    }
  } break;
  case Event::MOUSEBUTTONUP: {
    if(event.mousebutton == SDL_BUTTON_MIDDLE) {
      if(dragging) {
        dragging = false;
        setDefaultCursor();
        break;
      }
      dragging = false;
    }
    if(event.mousebutton == SDL_BUTTON_LEFT) {
      if(roadDragging && event.inside) {
        MapPoint endRoad = getTile(event.mousepos);
        roadDragging = false;
        areaBulldoze = false;
        leftButtonDown = false;
        if(cursorSize != 1)
          //roadDragging was aborted with Escape
          break;
        if(blockingDialogIsOpen)
          break;

        //build last tile first to play the sound
        Message::ptr dummyMsg;
        // check if allowed to avoid many dialogs for bulk ops
        if(getUserOperation()->isAllowedHere(
          game->getWorld(), endRoad, dummyMsg)
        ) {
          game->executeUserOperation(endRoad);
        }
        MapPoint currentTile = startRoad;
        int stepx = ( startRoad.x > endRoad.x ) ? -1 : 1;
        int stepy = ( startRoad.y > endRoad.y ) ? -1 : 1;
        if(getUserOperation()->action ==
          UserOperation::ACTION_BULLDOZE
        ) {
          for(currentTile.x = startRoad.x;
            currentTile.x != endRoad.x + stepx;
            currentTile.x += stepx
          )
          for(currentTile.y = startRoad.y;
            currentTile.y != endRoad.y + stepy;
            currentTile.y += stepy
          ) {
            if(getUserOperation()->isAllowedHere(
              game->getWorld(), currentTile, dummyMsg)
            ) {
              game->executeUserOperation(currentTile);
            }
          }
        }
        else if(getUserOperation()->action ==
          UserOperation::ACTION_BUILD
        ) {
          int* v1 = ctrDrag ? &currentTile.y : &currentTile.x;
          int* v2 = ctrDrag ? &currentTile.x : &currentTile.y;
          int* l1 = ctrDrag ? &endRoad.y : &endRoad.x;
          int* l2 = ctrDrag ? &endRoad.x : &endRoad.y;
          int* s1 = ctrDrag ? &stepy : &stepx;
          int* s2 = ctrDrag ? &stepx : &stepy;

          while(*v1 != *l1) {
            if(getUserOperation()->isAllowedHere(
              game->getWorld(), currentTile, dummyMsg)
            ) {
              game->executeUserOperation(currentTile);
            }
            *v1 += *s1;
          }
          while(*v2 != *l2) {
            if(getUserOperation()->isAllowedHere(
              game->getWorld(), currentTile, dummyMsg)
            ) {
              game->executeUserOperation(currentTile);
            }
            *v2 += *s2;
          }
        }
        break;
      }
      roadDragging = false;
      ctrDrag = false;
      areaBulldoze = false;
      leftButtonDown = false;
    }
    if(!event.inside)
      break;

    if(event.mousebutton == SDL_BUTTON_LEFT) {
      if(!blockingDialogIsOpen) {
        game->executeUserOperation(getTile(event.mousepos));
      }
    }
    else if(event.mousebutton == SDL_BUTTON_RIGHT) {
      // show info on the clicked thing
      MapPoint point = getTile(event.mousepos);
      if(!inCity(point)) break;
      game->getMpsMap().query(game->getWorld().map(point));
      game->getMiniMap().switchView("MapMPS");
    }
  } break;
  case Event::MOUSEWHEEL: {
    if(!event.inside || event.scrolly == 0)
      break;
    if(event.scrolly > 0)
      zoomMouse(sqrt(2.f), event.mousepos);
    else
      zoomMouse(sqrt(0.5), event.mousepos);
  } break;
  case Event::WINDOWLEAVE: {
    mouseInGameView = false;
    mouseScrollState = SCROLL_NONE;
  } break;
  case Event::WINDOWENTER:
    break;
  case Event::KEYDOWN: {
    switch(event.scancode) {
    case SDL_SCANCODE_LCTRL:
    case SDL_SCANCODE_RCTRL:
      if(roadDragging)
        ctrDrag = !ctrDrag;
      break;
    case SDL_SCANCODE_KP_8:
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_W:
      keyScrollState |= SCROLL_UP;
      break;
    case SDL_SCANCODE_KP_2:
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_S:
      keyScrollState |= SCROLL_DOWN;
      break;
    case SDL_SCANCODE_KP_4:
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_A:
      keyScrollState |= SCROLL_LEFT;
      break;
    case SDL_SCANCODE_KP_6:
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_D:
      keyScrollState |= SCROLL_RIGHT;
      break;
    case SDL_SCANCODE_KP_7:
      keyScrollState |= SCROLL_UP_LEFT;
      break;
    case SDL_SCANCODE_KP_9:
      keyScrollState |= SCROLL_UP_RIGHT;
      break;
    case SDL_SCANCODE_KP_1:
      keyScrollState |= SCROLL_DOWN_LEFT;
      break;
    case SDL_SCANCODE_KP_3:
      keyScrollState |= SCROLL_DOWN_RIGHT;
      break;
    case SDL_SCANCODE_LSHIFT:
      keyScrollState |= SCROLL_LSHIFT;
      break;
    case SDL_SCANCODE_RSHIFT:
      keyScrollState |= SCROLL_RSHIFT;
      break;
    case SDL_SCANCODE_N:
      getMiniMap()->scrollPageDown(true);
      break;
    case SDL_SCANCODE_M:
      getMiniMap()->scrollPageDown(false);
      break;
    }
  } break;
  case Event::KEYUP: {
    switch(event.scancode) {
    case SDL_SCANCODE_G: {
      MpsMap& mps = game->getMpsMap();
      if(mps.page == MpsMap::Page::GROUND)
        mps.page = MpsMap::Page::INVENTORY;
      else
        mps.page = MpsMap::Page::GROUND;
      mps.refresh();
      game->getMiniMap().switchView("MapMPS");
      break;
    }
    case SDL_SCANCODE_H: {
      hideHigh = !hideHigh;
      updateBuildingViewIndicator();
      setDirty();
      setMapDirty();
    } break;
    case SDL_SCANCODE_L:
      chooseLayer((analysisLayer+1)%layerCount);
      break;
    case SDL_SCANCODE_V: {
      if(analysisLayer) { chooseLayer(0); break; }
      mapOverlay = (mapOverlay+1)%(overlayMAX+1);
      setDirty();
      setMapDirty();
    } break;
    //Zoom
    case SDL_SCANCODE_KP_PLUS:
      zoomIn();
      break;
    case SDL_SCANCODE_KP_MINUS:
      zoomOut();
      break;
    case SDL_SCANCODE_RETURN:
    case SDL_SCANCODE_RETURN2:
      resetZoom();
      break;
    //Scroll
    case SDL_SCANCODE_KP_8:
    case SDL_SCANCODE_UP:
    case SDL_SCANCODE_W:
      keyScrollState &= ~SCROLL_UP;
      break;
    case SDL_SCANCODE_KP_2:
    case SDL_SCANCODE_DOWN:
    case SDL_SCANCODE_S:
      keyScrollState &= ~SCROLL_DOWN;
      break;
    case SDL_SCANCODE_KP_4:
    case SDL_SCANCODE_LEFT:
    case SDL_SCANCODE_A:
      keyScrollState &= ~SCROLL_LEFT;
      break;
    case SDL_SCANCODE_KP_6:
    case SDL_SCANCODE_RIGHT:
    case SDL_SCANCODE_D:
      keyScrollState &= ~SCROLL_RIGHT;
      break;
    case SDL_SCANCODE_KP_7:
      keyScrollState &= ~SCROLL_UP_LEFT;
      break;
    case SDL_SCANCODE_KP_9:
      keyScrollState &= ~SCROLL_UP_RIGHT;
      break;
    case SDL_SCANCODE_KP_1:
      keyScrollState &= ~SCROLL_DOWN_LEFT;
      break;
    case SDL_SCANCODE_KP_3:
      keyScrollState &= ~SCROLL_DOWN_RIGHT;
      break;
    case SDL_SCANCODE_LSHIFT:
      keyScrollState &= ~SCROLL_LSHIFT;
      break;
    case SDL_SCANCODE_RSHIFT:
      keyScrollState &= ~SCROLL_RSHIFT;
      break;
    case SDL_SCANCODE_KP_5: {
      show(MapPoint(getWorld().map.len() / 2, getWorld().map.len() / 2));
      setDirty();
    } break;
    }
  } break;
  case Event::UPDATE: {
    scroll(event.elapsedTime);
  } break;
  default:
    break;
  }
}

void GameView::setPanningCursor() {
    desktop->setSystemCursor(this, SDL_SYSTEM_CURSOR_MOVE);
}

void GameView::setDefaultCursor() {
    desktop->tryClearCursor(this);
}

/*
 * Parent tells us to change size.
 */
void GameView::resize(float newwidth , float newheight )
{
    width = newwidth;
    height = newheight;
    if(width < 0) width = 0;
    if(height < 0) height = 0;
    viewportUpdated();
    setDirty();
}

/*
 *  We should draw the whole City again.
 */
void GameView::viewportUpdated()
{
    if( !getMiniMap() ){ //initialization not completed
        return;
    }

    static MapPoint oldCenter = this->getCenter();
    static float oldZoom = zoom;

    MapPoint newCenter = this->getCenter();

    if ( (oldCenter != newCenter) || (oldZoom != zoom) ) {
      //Tell Minimap about new Corners
      Vector2 viewport2 = viewport + getSize();
      getMiniMap()->setGameViewCorners(
        Vector2(
          viewport.y / tileHeight + viewport.x / tileWidth,
          viewport.y / tileHeight - viewport.x / tileWidth
        ),
        Vector2(
          viewport2.y / tileHeight + viewport2.x / tileWidth,
          viewport2.y / tileHeight - viewport2.x / tileWidth
        )
      );

      oldCenter = newCenter;
      oldZoom = zoom;
    }

    refreshMap = true;
}

/*
 * Find point on Screen, where lower right corner of tile
 * is placed.
 */
Vector2 GameView::getScreenPoint(MapPoint mp)
{
    Vector2 point;
    point.x = (mp.x - mp.y) * ( tileWidth / 2 );
    point.y = (mp.x + mp.y) * ( tileHeight / 2 );

    //we want the lower right corner
    point.y += tileHeight;

    if ((showTerrainHeight) && (inCity(mp))){
        // shift the tile upward to show altitude
        point.y -= (float) ( (getWorld().map(mp)->ground.altitude) * scale3d) * zoom  / (float) getWorld().map.alt_step ;
    }

    //on Screen
    point -= viewport;

    return point;
}

/*
 * Find Tile at point on viewport
 */
MapPoint GameView::getTile(const Vector2& p)
{
    MapPoint tile;
    // Map Point to virtual Screen
    Vector2 point = p + viewport;
    tile.x = (int) floorf(point.y / tileHeight + point.x / tileWidth);
    tile.y = (int) floorf(point.y / tileHeight - point.x / tileWidth);

    return tile;
}

/*
 * Draw a filled Diamond inside given Rectangle
 */
void GameView::fillDiamond( Painter& painter, const Rect2D& rect )
{
    Vector2 points[ 4 ];
    points[ 0 ].x = rect.p1.x + ( rect.getWidth() / 2 );
    points[ 0 ].y = rect.p1.y;
    points[ 1 ].x = rect.p1.x;
    points[ 1 ].y = rect.p1.y + ( rect.getHeight() / 2 );
    points[ 2 ].x = rect.p1.x + ( rect.getWidth() / 2 );
    points[ 2 ].y = rect.p2.y;
    points[ 3 ].x = rect.p2.x;
    points[ 3 ].y = rect.p1.y + ( rect.getHeight() / 2 );
    painter.fillPolygon( 4, points );
}

/*
 * Draw a outlined Diamond inside given Rectangle
 */
void GameView::drawDiamond( Painter& painter, const Rect2D& rect )
{
    if( !buttonsConnected ) connectButtons();//has to be done here,
                    // because now everything else is initialized.
    Vector2 points[ 4 ];
    points[ 0 ].x = rect.p1.x + ( rect.getWidth() / 2 );
    points[ 0 ].y = rect.p1.y;
    points[ 1 ].x = rect.p1.x;
    points[ 1 ].y = rect.p1.y + ( rect.getHeight() / 2 );
    points[ 2 ].x = rect.p1.x + ( rect.getWidth() / 2 );
    points[ 2 ].y = rect.p2.y;
    points[ 3 ].x = rect.p2.x;
    points[ 3 ].y = rect.p1.y + ( rect.getHeight() / 2 );
    painter.drawPolygon( 4, points );
}

/*
 * Check if Tile is in City
 * in oldgui you can edit (1,1) to (98,98) with world.len() 100
 * i.e. there is a hidden border of green tiles arround the city
 */
bool GameView::inCity( MapPoint tile )
{
    return getWorld().map.is_visible(tile);
}

/*
 * Draw MiniMapOverlay for tile.
 */
const char* GameView::layerName(int layer) {
  static constexpr const char* names[layerCount]={
    "Normal view","Property prices • red below $606, green $1,000+ per tile",
    "Development • red L1, yellow L2, green L3",
    "Goods • red below target, green supplied",
    "Labor • red below target, green staffed",
    "Power • red homes without electricity",
    "Pollution • green below 50, red at 200+"
  };
  return names[std::clamp(layer,0,layerCount-1)];
}
void GameView::chooseLayer(int layer) {
  analysisLayer=std::clamp(layer,0,layerCount-1);
  if(analysisLayer) getWorld().evolution.assessLand(getWorld());
  mapOverlay=overlayNone;
  printStatusMessage(std::string(layerName(analysisLayer)) + (analysisLayer ? "  |  L: next view   V: normal map" : ""));
  setMapDirty();
  setDirty();
}

void GameView::drawOverlay(Painter& painter, const MapPoint &tile){
    Color black;
    black.parse("black");
    Color miniMapColor;

    Vector2 tileOnScreenPoint = getScreenPoint(tile);
    Rect2D tilerect( 0, 0, tileWidth, tileHeight );
    tileOnScreenPoint.x = tileOnScreenPoint.x - ( tileWidth / 2);
    tileOnScreenPoint.y -= tileHeight;
    tilerect.move( tileOnScreenPoint );
    if(analysisLayer) {
      if(!inCity(tile)) return;
      auto* t=getWorld().map(tile);
      auto* c=t->reportingConstruction;
      int band=0;
      if(analysisLayer==1) {
        const int score=getWorld().evolution.valueAt(tile);
        if(t->is_water()) return;
        band=score<45?0:score<60?1:2;
      } else if(analysisLayer==6) band=t->pollution>=200?0:t->pollution>=50?1:2;
      else if(!c || c->isDead()) return;
      else if(analysisLayer==2) {
        if(!CityEvolution::develops(c->constructionGroup->group)) return;
        band=c->development;
      } else if(analysisLayer==5) {
        auto* home=dynamic_cast<Residence*>(c);
        if(!home || !home->local_population) return;
        band=home->hasElectricity()?2:0;
      } else {
        auto item=analysisLayer==3?STUFF_GOODS:STUFF_LABOR;
        const int need=CityEvolution::dailyNeed(*c,item);
        if(need<=0) return;
        band=c->commodityCount[item]>=need?2:0;
      }
      painter.setFillColor(band==0?Color(242,64,67,164):band==1?Color(248,188,57,119):Color(52,215,145,129));
      fillDiamond(painter,tilerect);
      return;
    }
    //Outside of the Map gets Black overlay
    if( !inCity( tile ) ) {
            painter.setFillColor( black );
    } else {
        miniMapColor = getMiniMap()->getColor(*getWorld().map(tile));
        if( mapOverlay == overlayOn ){
            miniMapColor.a = 200;  //Transparent
        }
        painter.setFillColor( miniMapColor );
    }
    fillDiamond( painter, tilerect );
}

/*
 * If the current Tile is Part of a Building, return the
 * Coordinates of the tile that contains the real informations.
 */
MapPoint GameView::realTile(MapPoint point) {
  if(!inCity(point))
    return point;
  else if(getWorld().map(point)->reportingConstruction)
    return getWorld().map(point)->reportingConstruction->point;
  else
    return point;
}

bool GameView::loadingTileTextures() const {
  return !tileImagesPublished || nextTileUpload < tileUploadQueue.size();
}

bool GameView::tileUploadBudgetAvailable() const {
  return tileUploadsLeft > 0 && tileUploadBudgetNS > 0;
}

void GameView::uploadTileSprite(TileSprite& sprite) {
  const auto start = SDL_GetTicksNS();
  sprite.texture.reset(texture_manager->create(sprite.image.get()));
  sprite.texture->setScaleMode(Texture::ScaleMode::NEAREST);
  sprite.image.reset();
  tileUploadBudgetNS -= std::min(tileUploadBudgetNS, SDL_GetTicksNS() - start);
  if(tileUploadsLeft) --tileUploadsLeft;
}

void GameView::uploadTileTextures() {
  if(nextTileUpload == tileUploadQueue.size())
    return;
  while(nextTileUpload < tileUploadQueue.size()) {
    auto& sprite = *tileUploadQueue[nextTileUpload];
    if(sprite.image) {
      if(!tileUploadBudgetAvailable()) return;
      uploadTileSprite(sprite);
    }
    ++nextTileUpload;
  }
  startuplog::mark("tile textures created");
}

void GameView::drawTexture(Painter& painter, const MapPoint &tile, GraphicsInfo *graphicsInfo, unsigned char opacity)
{
    Rect2D tilerect( 0, 0, tileWidth, tileHeight );
    Vector2 tileOnScreenPoint = getScreenPoint( tile );
    auto& sprite = *graphicsInfo->sprite;
    if(sprite.image && tileUploadBudgetAvailable())
        uploadTileSprite(sprite);
    if(sprite.image)
        visibleTileFrameReady = false;
    const auto& texture = sprite.texture;
    if(texture)
    {
        tileOnScreenPoint.x -= graphicsInfo->x * zoom;
        tileOnScreenPoint.y -= graphicsInfo->y * zoom;
        tilerect.move( tileOnScreenPoint );
        tilerect.setSize(texture->getWidth() * zoom,
            texture->getHeight() * zoom);
        // Light sprites in the map render pass instead of painting a veil over
        // the completed scene. Terrain, powered buildings and UI stay distinct.
        const auto& e = getWorld().evolution;
        const int dark = (graphicsInfo->nightKey.rfind("Fire:",0)==0 || graphicsInfo->nightKey.rfind("FireWasteLand:",0)==0)?0:(e.darkness()/25)*25;
        bool powered = false;
        if(inCity(tile)) {
          auto* c = getWorld().map(tile)->reportingConstruction;
          if(c) powered = GROUP_IS_RESIDENCE(c->constructionGroup->group)
            ? static_cast<const Residence*>(c)->hasElectricity() : c->commodityCount[STUFF_LOVOLT] > 0;
        }
        const int cloud = e.currentWeather() ? 10 : 0;
        setNightTint(*texture, dark, cloud, powered);
        if(opacity != 255) texture->setOpacity(opacity);
        painter.drawStretchTexture(texture.get(), tilerect);
        if(opacity != 255) texture->setOpacity(255);
        texture->setLighting(255,255,255);
        if(e.snowCover>0 && !analysisLayer && opacity==255) {
          if(sprite.snowImage && tileUploadBudgetAvailable()) {
            const auto start=SDL_GetTicksNS();
            sprite.snowTexture.reset(texture_manager->create(sprite.snowImage.get()));
            sprite.snowTexture->setScaleMode(Texture::ScaleMode::NEAREST);
            sprite.snowImage.reset();
            tileUploadBudgetNS-=std::min(tileUploadBudgetNS,SDL_GetTicksNS()-start);
            --tileUploadsLeft;
          }
          if(sprite.snowTexture) {
            setNightTint(*sprite.snowTexture,dark,cloud,powered);
            sprite.snowTexture->setOpacity(static_cast<Uint8>(std::clamp(e.snowCover*255/12000,0,255)));
            painter.drawStretchTexture(sprite.snowTexture.get(),tilerect);
          }
        }
        bool occupied=true;
        if(inCity(tile)) { auto* c=getWorld().map(tile)->reportingConstruction; if(c){int group=c->constructionGroup->group;if(GROUP_IS_RESIDENCE(group))occupied=static_cast<Residence*>(c)->local_population>0;else if(group==GROUP_HEALTH)occupied=static_cast<HealthCentre*>(c)->active;else if(group==GROUP_FIRESTATION)occupied=static_cast<FireStation*>(c)->active;else if(group==GROUP_POLICE)occupied=getWorld().civic.stationReady(*c,CivicServices::POLICE);} }
        drawNightLayers(painter,graphicsInfo->nightKey,tilerect,occupied,powered);
    }
}


namespace {

void drawFootballMatch(Painter& painter, Vector2 origin, float zoom, int time) {
  constexpr float tau = 6.2831853f;
  const float play = float(time % 24000) * tau / 24000;
  auto onPitch = [&](float across, float down) {
    return origin + Vector2(112 - 19*down + (160 + 38*down)*across, 65 + 64*down)*zoom;
  };
  const auto ball = onPitch(.5f + .37f*std::sin(play), .5f + .31f*std::sin(play*2));
  for(int team = 0; team < 2; ++team) {
    for(int player = 0; player < 5; ++player) {
      const float phase = play * (player % 2 ? 2 : 3) + player*1.31f + team;
      const float formation = team == 0 ? .26f : .74f;
      const auto feet = onPitch(formation + .18f*std::sin(play) + .075f*std::sin(phase),
                                 .16f + .17f*player + .075f*std::cos(phase));
      const float stride = std::sin(float(time % 460)*tau/460 + player)*1.9f;
      const Vector2 waist = feet-Vector2(0, 3)*zoom;
      painter.setLineColor(Color(32, 40, 49));
      painter.drawLine(waist, feet+Vector2(-stride, 0)*zoom);
      painter.drawLine(waist, feet+Vector2(stride, -1)*zoom);
      painter.setFillColor(team == 0 ? Color(209, 55, 47) : Color(60, 126, 227));
      painter.fillRectangle(Rect2D(waist-Vector2(1.7f, 3)*zoom, waist+Vector2(1.7f, .5f)*zoom));
      painter.setFillColor(Color(244, 192, 149));
      painter.fillRectangle(Rect2D(waist-Vector2(1, 5)*zoom, waist+Vector2(1, -3)*zoom));
    }
  }
  painter.setFillColor(Color(253, 249, 234));
  painter.fillRectangle(Rect2D(ball-Vector2(1.3f, 1.3f)*zoom, ball+Vector2(1.3f, 1.3f)*zoom));
}

void drawFerrisWheel(Painter& painter, Vector2 origin, float zoom, int time, bool running, bool night) {
  constexpr float tau = 6.2831853f;
  const float phase = running ? float(time % 18000)*tau/18000 : 0;
  const auto hub = origin + Vector2(261, 52)*zoom;
  auto wheel = [&](float angle) {
    return hub + Vector2(36*std::cos(angle), 35*std::sin(angle) - 12*std::cos(angle))*zoom;
  };
  const Color frame(118, 71, 48);
  const Color trim = night && running ? Color(255, 208, 111) : Color(223, 183, 117);
  const Vector2 support[] = {
    origin+Vector2(239, 95)*zoom, hub, hub+Vector2(4, 2)*zoom, origin+Vector2(247, 98)*zoom
  };
  painter.setFillColor(frame);
  painter.fillPolygon(4, support);
  const Vector2 rearSupport[] = {
    origin+Vector2(279, 93)*zoom, hub, hub+Vector2(-3, -2)*zoom, origin+Vector2(285, 91)*zoom
  };
  painter.fillPolygon(4, rearSupport);
  constexpr int rimSegments = 24;
  for(int i = 0; i < rimSegments; ++i) {
    const auto a = wheel(tau*i/rimSegments), b = wheel(tau*(i+1)/rimSegments);
    painter.setLineColor(frame);
    painter.drawLine(a+Vector2(0, 1)*zoom, b+Vector2(0, 1)*zoom);
    painter.setLineColor(trim);
    painter.drawLine(a, b);
  }
  constexpr int cabins = 8;
  const Color paint[] = {Color(171, 54, 56), Color(47, 116, 115), Color(191, 132, 57)};
  for(int i = 0; i < cabins; ++i) {
    const auto seat = wheel(phase + tau*i/cabins);
    painter.setLineColor(trim);
    painter.drawLine(hub, seat);
    painter.setFillColor(paint[i%3]);
    painter.fillRectangle(Rect2D(seat+Vector2(-4, 1)*zoom, seat+Vector2(4, 7)*zoom));
    painter.setFillColor(trim);
    painter.fillRectangle(Rect2D(seat+Vector2(-4, 0)*zoom, seat+Vector2(4, 2)*zoom));
  }
  painter.setFillColor(frame);
  painter.fillRectangle(Rect2D(hub-Vector2(3, 3)*zoom, hub+Vector2(3, 3)*zoom));
}

} // namespace

void GameView::drawTile(Painter& painter, const MapPoint &tile)
{

    //is Tile in City? If not draw Blank
    if( ! inCity( tile ) )
    {
        drawTexture(painter, tile, &blankGraphicsInfo);
        return;
    }

    //Texture* texture = 0;
    MapPoint upperLeft = realTile(tile);

    ConstructionGroup *cstgrp =
      getWorld().map(upperLeft)->getTopConstructionGroup();
    ResourceGroup *resgrp;
    unsigned short size = cstgrp->size;

    // The foreground sprites do not cover every pixel of their footprints.
    // Draw the terrain and foreground together in the building's paint pass.
    if(tile.n(size-1) == upperLeft)
    {
        if(cstgrp->group == GROUP_AIRPORT || cstgrp->group == GROUP_RACING_CIRCUIT ||
           cstgrp->group == GROUP_LARGE_WAREHOUSE || cstgrp->group == GROUP_WINDMILL ||
           cstgrp->group == GROUP_AMUSEMENT_PARK || cstgrp->group >= GROUP_FISHERY) {
            auto& ground = ResourceGroup::resMap.at("Green")->graphicsInfoVector;
            if(!ground.empty())
                for(int y = 0; y < size; ++y)
                    for(int x = 0; x < size; ++x)
                        drawTexture(painter, upperLeft.e(x).s(y), &ground.front());
        }
        resgrp = getWorld().map(upperLeft)->getTileResourceGroup();
        //adjust OnScreenPoint of big Tiles
        MapPoint lowerRightTile(tile.e(size-1));
        unsigned short textureType = getWorld().map(upperLeft)->getTopType();

        // if we hide high buildings, hide trees as well
        if (hideHigh && (cstgrp == &treeConstructionGroup
         || cstgrp == &tree2ConstructionGroup
         || cstgrp == &tree3ConstructionGroup ))
        {
            cstgrp = &bareConstructionGroup;
            resgrp = ResourceGroup::resMap["Green"];
        }
        GraphicsInfo *graphicsInfo = 0;
        //draw visible tiles underneath constructions
        if(Construction *cst = getWorld().map(upperLeft)->reportingConstruction;
          !cst || (cst->flags & FLAG_TRANSPARENT))
        {
            if (resgrp->images_loaded)
            {
                size_t s = resgrp->graphicsInfoVector.size();
                if (s)
                {
                    graphicsInfo = &resgrp->graphicsInfoVector
                        [ getWorld().map(upperLeft)->type  % s];
                    drawTexture(painter, lowerRightTile, graphicsInfo);
                }
            }
        }
        bool draw_colored_site = true;

        if(!hideHigh || (size==1 && (GROUP_IS_BARE(cstgrp->group) || cstgrp->group==GROUP_WATER || cstgrp->group==GROUP_POWER_LINE || cstgrp->group==GROUP_FIRE || cstgrp->group==GROUP_ROAD || cstgrp->group==GROUP_ROAD_BRIDGE || cstgrp->group==GROUP_TRACK || cstgrp->group==GROUP_TRACK_BRIDGE || cstgrp->group==GROUP_RAIL || cstgrp->group==GROUP_RAIL_BRIDGE)))
        {
            draw_colored_site = false;
            if (getWorld().map(upperLeft)->framesptr)
            {
                for(std::list<ExtraFrame>::iterator frit = getWorld().map(upperLeft)->framesptr->begin();
                    frit != getWorld().map(upperLeft)->framesptr->end(); std::advance(frit, 1))
                {
                    if(frit->resourceGroup && frit->resourceGroup->images_loaded)
                    {
                        size_t s2 = frit->resourceGroup->graphicsInfoVector.size();
                        if((frit->frame >= 0) && s2)
                        {
                            graphicsInfo = &frit->resourceGroup->graphicsInfoVector[frit->frame % s2];
                            const auto* home=dynamic_cast<const Residence*>(getWorld().map(upperLeft)->reportingConstruction);
                            if(home && home->housingForm && frit==home->frameIt) {
                                auto* style=ResourceGroup::resMap[home->housingAppearance().resourceID];
                                if(style && style->images_loaded && !style->graphicsInfoVector.empty())
                                    graphicsInfo=&style->graphicsInfoVector.front();
                            }
                            int old_x = graphicsInfo->x;
                            int old_y = graphicsInfo->y;
                            float ms=(frit->resourceGroup==ResourceGroup::resMap["GraySmoke"]||frit->resourceGroup==ResourceGroup::resMap["BlackSmoke"])?0.8f:1.0f;
                            graphicsInfo->x = old_x - int(std::lround(frit->move_x*ms));
                            graphicsInfo->y = old_y - int(std::lround(frit->move_y*ms));
                            if( frit->resourceGroup->is_vehicle)
                            {
                                //only draw vehicles on top of...
                                switch (cstgrp->group)
                                {
                                    case GROUP_BARE:
                                    case GROUP_DESERT:
                                    case GROUP_WATER:
                                    case GROUP_TRACK:
                                    case GROUP_TRACK_BRIDGE:
                                    case GROUP_ROAD:
                                    case GROUP_ROAD_BRIDGE:
                                    case GROUP_RAIL:
                                    case GROUP_RAIL_BRIDGE:
                                    case GROUP_ORGANIC_FARM:
                                    case GROUP_WATERWELL:
                                    case GROUP_SHANTY:
                                    case GROUP_FOOTBALL:
                                    case GROUP_CRICKET:
                                    case GROUP_SUBSTATION:
                                    //add anything else with low northen corner
                                        drawTexture(painter, upperLeft, graphicsInfo);
                                    break;
                                    default:
                                    break;
                                }


                            }
                            else
                            {
                                drawTexture(painter, lowerRightTile, graphicsInfo);
                                const auto* building = getWorld().map(upperLeft)->reportingConstruction;
                                if(!hideHigh && building && graphicsInfo->sprite->texture
                                   && frit == building->frameIt) {
                                    const auto origin = getScreenPoint(lowerRightTile)
                                      - Vector2(graphicsInfo->x, graphicsInfo->y)*zoom;
                                    const auto& evolution = getWorld().evolution;
                                    if(cstgrp->group == GROUP_FOOTBALL && static_cast<const Cricket&>(*building).matchInProgress)
                                        drawFootballMatch(painter, origin, zoom, evolution.visualTime);
                                    else if(cstgrp->group == GROUP_AMUSEMENT_PARK)
                                        drawFerrisWheel(painter, origin, zoom, evolution.visualTime,
                                          static_cast<const CityBusiness&>(*building).operating, evolution.darkness() > 500);
                                    const auto* home = dynamic_cast<const Residence*>(building);
                                    const bool noPower = home ? home->local_population > 0 && !home->hasElectricity()
                                      : building->missingElectricity();
                                    if(noPower) {
                                        const auto top = getScreenPoint(lowerRightTile)
                                          - Vector2(0, graphicsInfo->y * zoom + 10);
                                        painter.setFillColor(Color(35, 29, 21, 225));
                                        painter.fillRectangle(Rect2D(top.x-6, top.y-6, top.x+6, top.y+7));
                                        painter.setLineColor(Color(255, 203, 86));
                                        painter.drawLine(top + Vector2(1,-4), top + Vector2(-2,1));
                                        painter.drawLine(top + Vector2(-2,1), top + Vector2(2,0));
                                        painter.drawLine(top + Vector2(2,0), top + Vector2(-1,5));
                                    }
                                }
                            }
                            graphicsInfo->x = old_x;
                            graphicsInfo->y = old_y;
                        }
                    }
                    else
                    {   draw_colored_site = true;}
                }
            }
        }

        if(draw_colored_site)
        {
            Rect2D tilerect( 0, 0, size * tileWidth, size * tileHeight );
            Vector2 tileOnScreenPoint = getScreenPoint( lowerRightTile );
            tileOnScreenPoint.x =  tileOnScreenPoint.x - ( tileWidth*size / 2);
            tileOnScreenPoint.y -= tileHeight*size;
            tilerect.move( tileOnScreenPoint );
            painter.setFillColor(getMiniMap()->getColorNormal(*getWorld().map(tile)));
            fillDiamond( painter, tilerect );
        }
        if(mapOverlay != overlayOnly && (cstgrp->group == GROUP_ROAD || cstgrp->group == GROUP_TRACK
          || cstgrp->group == GROUP_ROAD_BRIDGE || cstgrp->group == GROUP_TRACK_BRIDGE))
        {
          if(!analysisLayer && (festive || getWorld().evolution.snowCover>=6000 ||
             getWorld().evolution.darkness()>50))
            drawStreetLamps(painter,tile);
          drawStreetActors(painter,tile);
        }
        if(mapOverlay != overlayOnly && (cstgrp->group==GROUP_ROAD || cstgrp->group==GROUP_ROAD_BRIDGE || cstgrp->group==GROUP_TRACK || cstgrp->group==GROUP_TRACK_BRIDGE || cstgrp->group==GROUP_RAIL || cstgrp->group==GROUP_RAIL_BRIDGE)) drawTransit(painter,0,tile);

        if(!hideHigh && mapOverlay!=overlayOnly) {
          auto* parent=getWorld().map(upperLeft)->reportingConstruction;
          if(parent){auto stock=buildingStockVisual(*parent);if(stock.kind>=0&&stock.level>0){const char* kinds[]={"food","goods","ore","coal"};auto tx=texture_manager->load(std::string("images/activity/")+kinds[stock.kind]+"-"+std::to_string(stock.level)+".png");auto p=getScreenPoint(lowerRightTile)-Vector2(tileWidth*.60f,tileHeight*.48f);int dark=getWorld().evolution.darkness();tx->setLighting(255-dark*148/1000,255-dark*136/1000,255-dark*113/1000);painter.drawStretchTexture(tx,Rect2D(p.x-25*zoom,p.y-47*zoom,p.x+25*zoom,p.y+3*zoom));tx->setLighting(255,255,255);}}
        }
        if(!hideHigh && !analysisLayer) drawSeason(painter,upperLeft,lowerRightTile,cstgrp->group);
        // Static details follow their building visibility.
        if(!hideHigh && mapOverlay != overlayOnly &&
          (cstgrp->group==GROUP_ORGANIC_FARM || cstgrp->group==GROUP_WAREHOUSE || cstgrp->group==GROUP_MARKET)) {
          bool motor=TrafficEra::motorVehicle(getWorld().tech_level,MAX_TECH_LEVEL,unsigned(upperLeft.x*131+upperLeft.y*17));
          const char* name=cstgrp->group==GROUP_ORGANIC_FARM?"horse-cart":cstgrp->group==GROUP_WAREHOUSE?(motor?"truck":"horse-cart"):"horse";
          auto texture=texture_manager->load(std::string("images/transit/")+name+".png");
          auto p=getScreenPoint(lowerRightTile)-Vector2(tileWidth*.2f,tileHeight*.65f);
          float width=texture->getWidth()*zoom,height=texture->getHeight()*zoom;
          Rect2D detailRect(p.x-width/2,p.y-height,p.x+width/2,p.y);
          int dark=getWorld().evolution.darkness();texture->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);painter.drawStretchTexture(texture,detailRect);texture->setLighting(255,255,255);
          drawNightLayers(painter,std::string("Traffic:")+name+":0",detailRect,true,true);
        }
        //last draw suspended power cables on top
        //only works for size == 1
        if (getWorld().map(upperLeft)->flags & (FLAG_POWER_CABLES_0 | FLAG_POWER_CABLES_90))
        {
            resgrp = ResourceGroup::resMap["PowerLine"];
            if(resgrp->images_loaded)
            {
                if (getWorld().map(upperLeft)->flags & FLAG_POWER_CABLES_0)
                {   drawTexture(painter, upperLeft, &resgrp->graphicsInfoVector[23]);}
                if (getWorld().map(upperLeft)->flags & FLAG_POWER_CABLES_90)
                {   drawTexture(painter, upperLeft, &resgrp->graphicsInfoVector[22]);}
            }
        }
    }


}

/*
 * Mark a tile with current cursor
 */
void GameView::markTile(Painter& painter, MapPoint point) {
    Vector2 tileOnScreenPoint = getScreenPoint(point);
    {
      MapPoint upperLeft = realTile(point);
      Construction *cst;
      if(game->getMpsMap().tile
        && upperLeft == realTile(game->getMpsMap().tile->point)
        && getUserOperation()->action == UserOperation::ACTION_QUERY
        && (cst = getWorld().map(point)->reportingConstruction)
      ) {
        ConstructionGroup *constructionGroup = cst->constructionGroup;
        int range = constructionGroup->range;
        int edgelen = 2 * range + constructionGroup->size;
        painter.setFillColor(Color(0, 255, 0, 64));
        Rect2D rangerect(0, 0, tileWidth * edgelen, tileHeight * edgelen);
        Vector2 screenPoint = getScreenPoint(upperLeft);
        screenPoint.x -= tileWidth * (0.5*edgelen);
        screenPoint.y -= tileHeight * (range + 1);
        rangerect.move(screenPoint);
        fillDiamond(painter, rangerect);
      }
    }

    if( getUserOperation()->action == UserOperation::ACTION_QUERY) //  cursorSize == 0
    {
        Color alphawhite( 255, 255, 255, 128 );
        painter.setLineColor( alphawhite );
        Rect2D tilerect( 0, 0, tileWidth, tileHeight );
        tileOnScreenPoint.x -= ( tileWidth / 2);
        tileOnScreenPoint.y -= tileHeight;
        tilerect.move( tileOnScreenPoint );
        drawDiamond( painter, tilerect );
    }
    else
    {
        Color alphablue( 0, 0, 255, 128 );
        Color alphared( 255, 0, 0, 128 );
        Message::ptr tmpMsg;
        if(getUserOperation()->isAllowedHere(getWorld(), point, tmpMsg))
          painter.setFillColor(alphablue);
        else
          painter.setFillColor(alphared);

        Rect2D tilerect( 0, 0, tileWidth * cursorSize, tileHeight * cursorSize );
        tileOnScreenPoint.x -= (tileWidth * cursorSize / 2);
        tileOnScreenPoint.y -= tileHeight;
        tilerect.move( tileOnScreenPoint );
        fillDiamond( painter, tilerect );

        if(getUserOperation()->action == UserOperation::ACTION_BUILD)
        {
            // Draw range for selected_building
            int range = getUserOperation()->constructionGroup->range;
            if (range > 0 )
            {
                int edgelen = 2 * range + getUserOperation()->constructionGroup->size ;
                painter.setFillColor( Color( 0, 0, 128, 64 ) );
                Rect2D rangerect( 0,0,
                                  tileWidth  * ( edgelen) ,
                                  tileHeight * ( edgelen) );
                Vector2 screenPoint = getScreenPoint(point);
                screenPoint.x -= tileWidth  * ( 0.5*edgelen );
                screenPoint.y -= tileHeight * ( range + 1 );
                rangerect.move( screenPoint );
                fillDiamond( painter, rangerect );
            }//endif range > 0
        }
    }//endelse ACTION_QUERY
}

/*
 *  Paint an isometric View of the City in the component.
 */
void GameView::draw(Painter& painter)
{
    publishTileImages();
    tileUploadsLeft = 24;
    tileUploadBudgetNS = 6'000'000;
    if(loadingTileTextures() || !visibleTileFrameReady)
      refreshMap = true;
    visibleTileFrameReady = tileImagesPublished;
    updateStreetActors();
    int frame=getWorld().evolution.visualTime/80;
    if(!getWorld().transit.routes.empty()&&frame!=lastTransitFrame){refreshMap=true;lastTransitFrame=frame;}
    const auto& sky = getWorld().evolution;
    const int lightLevel = sky.darkness()/25 + sky.currentWeather()*100 + sky.snowCover/150*1000;
    if(lightLevel != lastLightLevel) { refreshMap = true; lastLightLevel = lightLevel; }
    // Constraining the position here shouldn't be necessary if other parts of the code are correct.
    // if( constrainViewportPosition(true) ) {
    //     // Returning causes the display to lag. I'm not sure why it's needed anyway.
    //     // return;
    // }

    //The Corners of The Screen
    Vector2 upperLeft( 0, 0);
    Vector2 upperRight( getWidth(), 0 );
    Vector2 lowerLeft( 0, getHeight() );

    if (showTerrainHeight)
    {
        // printf("h = %f,     z = %f \n ", getHeight(), zoom);
        // getHeight = size in pixel of the screen (eg 1024x768)
        Vector2 lowerLeft( 0, getHeight() * ( 1 + getHeight() * zoom / (float)scale3d ));
    }

    //Find visible Tiles
    MapPoint upperLeftTile  = getTile( upperLeft );
    MapPoint upperRightTile = getTile( upperRight );
    MapPoint lowerLeftTile  = getTile( lowerLeft );

    //draw Background
    Color black;
    black.parse("black");
    painter.setFillColor(black);
    painter.clear();

    //draw Tiles
    MapPoint currentTile;
    //Draw some extra tiles depending on the maximal size of a building.
    int extratiles = 7;
    upperLeftTile.x -= extratiles;
    upperRightTile.y -= extratiles;
    upperRightTile.x += extratiles;
    lowerLeftTile.y +=  extratiles;

    if(!mapTexture || refreshMap) {
      if(!mapTexture
        || mapTexture->getWidth() != (int)getWidth()
        || mapTexture->getHeight() != (int)getHeight()
      ) {
        mapTexture = painter.createTargetTexture(getWidth(), getHeight());
      }

      painter.pushRenderTarget(mapTexture.get());
      painter.setFillColor(Color(0,0,0));
      painter.clear();

      if(mapOverlay != overlayOnly) {
        for(int k = 0; k <= 2 * (lowerLeftTile.y - upperLeftTile.y); k++)
        for(int i = 0; i <= upperRightTile.x - upperLeftTile.x; i++) {
          currentTile.x = upperLeftTile.x + i + k / 2 + k % 2;
          currentTile.y = upperLeftTile.y - i + k / 2;
          drawTile(painter, currentTile);
        }
      }
      if(analysisLayer || mapOverlay != overlayNone) {
        for(int k = 0; k <= 2 * (lowerLeftTile.y - upperLeftTile.y); k++)
        for(int i = 0; i <= upperRightTile.x - upperLeftTile.x; i++) {
          currentTile.x = upperLeftTile.x + i + k / 2 + k % 2;
          currentTile.y = upperLeftTile.y - i + k / 2;
          drawOverlay(painter, currentTile);
        }
      }
      painter.popRenderTarget();
      refreshMap = false;
    }
    painter.drawTexture(mapTexture.get(), Vector2(0,0));
    const auto* placement = getUserOperation();
    const int miningGroup = placement->action == UserOperation::ACTION_BUILD && placement->constructionGroup
      ? placement->constructionGroup->group : -1;
    const bool surveyCoal = miningGroup == GROUP_COALMINE && getWorld().coal_survey_done;
    const bool surveyMineral = isDepositIndustry(miningGroup) && depositSurveyDone(getWorld(), miningGroup);
    if(surveyCoal || surveyMineral) {
      for(int k = 0; k <= 2 * (lowerLeftTile.y - upperLeftTile.y); ++k)
      for(int i = 0; i <= upperRightTile.x - upperLeftTile.x; ++i) {
        const MapPoint p(upperLeftTile.x + i + (k+1)/2, upperLeftTile.y - i + k/2);
        if(!inCity(p)) continue;
        const int coal = surveyCoal ? getWorld().map(p)->coal_reserve : 0;
        if(surveyCoal ? coal <= 0 : !hasResourceDeposit(getWorld(), p, miningGroup)) continue;
        const auto screen = getScreenPoint(p);
        const bool rich = surveyMineral || coal >= COAL_RESERVE_SIZE / 2;
        painter.setFillColor(miningGroup == GROUP_OIL_WELL ? Color(117, 202, 230, 168) :
          (rich ? Color(255, 156, 49, 165) : Color(239, 212, 80, 120)));
        fillDiamond(painter, Rect2D(screen.x-tileWidth/2, screen.y-tileHeight,
                                   screen.x+tileWidth/2, screen.y));
      }
    }
    if(mapOverlay != overlayOnly) {
      const auto& world = getWorld();
      const int side = world.map.len();
      auto poleTop = [&](MapPoint p) {
        return getScreenPoint(p)-Vector2(0,tileHeight*.5f+25*zoom);
      };
      for(int id : world.overheadPowerLines) {
        const MapPoint p(id%side,id/side);
        const auto top=poleTop(p);
        if(top.x < -tileWidth || top.y < -tileHeight ||
           top.x > getWidth()+tileWidth || top.y > getHeight()+tileHeight) continue;
        painter.setLineColor(Color(106,94,76));
        painter.drawLine(top,getScreenPoint(p)-Vector2(0,tileHeight*.5f));
        painter.setLineColor(Color(218,204,170));
        for(auto next : {p.n(),p.e(),p.s(),p.w()}) {
          if(!inCity(next)) continue;
          const bool wire = world.overheadPowerLines.count(next.y*side+next.x);
          if((wire && (next.x>p.x || next.y>p.y)) ||
             world.map(next)->getGroup()==GROUP_POWER_LINE)
        {
          const auto end = poleTop(next);
          painter.setLineColor(Color(218,204,170));
          painter.drawLine(top, end);
          if(world.poweredOverheadLines.count(id)) {
            // Use the same phase on every segment so pulses cross the river.
            const float phase = std::fmod(world.evolution.visualTime / 500.0f, 1.0f);
            const auto pulse = top + (end - top) * phase;
            painter.setLineColor(Color(112,219,255,160));
            painter.drawLine(pulse - Vector2(5,0)*zoom, pulse + Vector2(5,0)*zoom);
            painter.setLineColor(Color(246,255,255));
            painter.drawLine(pulse - Vector2(0,3)*zoom, pulse + Vector2(0,3)*zoom);
          }
        }
        }
      }
      drawTransit(painter,1);drawEmergencyActors(painter);drawCityLife(painter);drawRiverTraffic(painter);drawAirportFlights(painter);drawCircuitRaces(painter);
      if(flightTime>=0) drawSleigh(painter);
    }

    int cost = 0;
    //display commodities continously
    if(getUserOperation()->action == UserOperation::ACTION_EVACUATE) {
      game->getMpsMap().refresh();
      game->getMiniMap().switchView("MapMPS");
    }
    drawDistricts(painter);
    const auto& world = getWorld();
    const auto* op = getUserOperation();
    const MapTile* selection = game->getMpsMap().tile;
    const Construction* station = selection ? selection->reportingConstruction : nullptr;
    const ConstructionGroup* group = nullptr;
    MapPoint coveragePoint = tileUnderMouse;
    if(op->action != UserOperation::ACTION_BUILD && station) {
      group = station->constructionGroup;
      coveragePoint = station->point;
    } else if(op->action == UserOperation::ACTION_BUILD && mouseInGameView && !blockingDialogIsOpen) {
      group = op->constructionGroup;
    }
    const int coverageMode = group ? TransitSystem::stationMode(group->group) : -1;
    if(coverageMode >= 0 && inCity(coveragePoint)) {
      const int reach=coverageMode==TransitSystem::BUS ? TransitSystem::busReach(group->size)
        : TransitSystem::walkingRadius(coverageMode);
      const int end=group->size+reach-1;
      for(int offset=-reach; offset<=end; ++offset)
        for(const auto edge:{coveragePoint.e(offset).n(reach),coveragePoint.e(offset).s(end),
                             coveragePoint.w(reach).s(offset),coveragePoint.e(end).s(offset)}) {
          if(!inCity(edge)) continue;
          const auto pt=getScreenPoint(edge);
          Rect2D diamond(0,0,tileWidth,tileHeight);
          diamond.move(pt-Vector2(tileWidth/2,tileHeight));
          painter.setFillColor(Color(105,214,243,35));
          fillDiamond(painter,diamond);
        }
      const auto area = TransitSystem::walkingArea(world,coveragePoint,group->size,coverageMode);
      for(const auto& [id, steps] : area) {
        MapPoint point(id % world.map.len(), id / world.map.len());
        const auto pt = getScreenPoint(point);
        Rect2D diamond(0,0,tileWidth,tileHeight);
        diamond.move(pt-Vector2(tileWidth/2,tileHeight));
        painter.setFillColor(Color(63,200,245,steps==0 ? 110 : 55));
        fillDiamond(painter,diamond);
      }
    }
    if(group && group->group == GROUP_SUBSTATION && inCity(coveragePoint)) {
      const bool existing = station && station->point == coveragePoint &&
        station->constructionGroup == group && op->action != UserOperation::ACTION_BUILD;
      const int reach = existing ? substationReach(*station) : MaxSubstationReach;
      for(int dy=-reach; dy<=reach; ++dy) for(int dx=-reach; dx<=reach; ++dx) {
        const auto tile = coveragePoint.e(dx).s(dy);
        if(!inCity(tile)) continue;
        const auto screen = getScreenPoint(tile);
        Rect2D diamond(0,0,tileWidth,tileHeight);
        diamond.move(screen-Vector2(tileWidth/2,tileHeight));
        painter.setFillColor(Color(255,202,65,reach ? 56 : 130));
        fillDiamond(painter,diamond);
      }
    }
    //Mark Tile under Mouse // TODO: handle showTerrainHeight
    if(mouseInGameView && !blockingDialogIsOpen) {
        MapPoint lastRazed( -1,-1 );
        int tiles = 0;
        if( roadDragging && ( cursorSize == 1 ) &&
        (getUserOperation()->action == UserOperation::ACTION_BUILD || getUserOperation()->action == UserOperation::ACTION_BULLDOZE))
        {
            //use same method to find all Tiles as in GameView::event(const Event& event)
            int stepx = ( startRoad.x > tileUnderMouse.x ) ? -1 : 1;
            int stepy = ( startRoad.y > tileUnderMouse.y ) ? -1 : 1;
            currentTile = startRoad;

            if (getUserOperation()->action == UserOperation::ACTION_BULLDOZE)
            {
                for (;currentTile.x != tileUnderMouse.x + stepx; currentTile.x += stepx) {
                    for (currentTile.y = startRoad.y; currentTile.y != tileUnderMouse.y + stepy; currentTile.y += stepy) {
                        markTile( painter, currentTile );
                        if( realTile( currentTile ) != lastRazed ){
                            cost += bulldozeCost( currentTile );
                            lastRazed = realTile( currentTile );
                        }
                        tiles++;
                    }
                }
            }
            else if (getUserOperation()->action == UserOperation::ACTION_BUILD)
            {
                int* v1 = ctrDrag ? &currentTile.y :&currentTile.x;
                int* v2 = ctrDrag ? &currentTile.x :&currentTile.y;
                int* l1 = ctrDrag ? &tileUnderMouse.y :&tileUnderMouse.x;
                int* l2 = ctrDrag ? &tileUnderMouse.x :&tileUnderMouse.y;
                int* s1 = ctrDrag ? &stepy: &stepx;
                int* s2 = ctrDrag ? &stepx: &stepy;

                while( *v1 != *l1)
                {
                    markTile( painter, currentTile );
                    cost += buildCost( currentTile );
                    tiles++;
                    *v1 += *s1;
                }
                while( *v2 != *l2 + *s2 )
                {
                    markTile( painter, currentTile );
                    cost += buildCost( currentTile );
                    tiles++;
                    *v2 += *s2;
                }

            }
        }
        else
        {
            markTile( painter, tileUnderMouse );
            tiles++;
            if( (getUserOperation()->action == UserOperation::ACTION_BULLDOZE ) && realTile( currentTile ) != lastRazed ) {
                    cost += bulldozeCost( tileUnderMouse );
            } else {
                cost += buildCost( tileUnderMouse );
            }
        }
        std::stringstream prize;
        if( getUserOperation()->action == UserOperation::ACTION_BULLDOZE ){
            if( roadDragging ){
                prize << _("Estimated Bulldoze Cost: ");
            } else {
                prize << _("Bulldoze Cost: ");
            }
            if( cost > 0 ) {
                prize << cost << _("$");
            } else {
                prize << _("n/a");
            }
            printStatusMessage( prize.str() );
        }
        else if( getUserOperation()->action == UserOperation::ACTION_BUILD)
        {
            std::string buildingName =  getUserOperation()->constructionGroup->name;
            prize << _(buildingName);
            prize << _(": Cost to build ");
            if( cost > 0 ) {
                prize << cost << _("$");
        } else {
                prize << _("n/a");
            }
            printStatusMessage( prize.str() );
        } else if(!analysisLayer) {
           showToolInfo( tiles );
        }
        {
          auto& ev = getWorld().evolution;
          if(districtMode && districtDrag) {
            const auto* problem = districtType == ParkZone
              ? parkPlacementProblem(getWorld(), districtStart, districtEnd) : nullptr;
            if(problem) {
              printStatusMessage(_(problem));
              return;
            }
            printStatusMessage(std::string(districtType == ParkZone ? "City Park: " : districtType == 0 ? "Mayor's work zone: " : std::string("New ") + CityEvolution::districtTypeName(districtType) + " district: ")
              + std::to_string(std::abs(districtEnd.x - districtStart.x) + 1) + "x" + std::to_string(std::abs(districtEnd.y - districtStart.y) + 1)
              + " tiles. Release the mouse to create it.");
          } else if(districtMode) {
            printStatusMessage(districtType == ParkZone ? "Drag over clear land to build a City Park. Esc cancels." : districtType == 0 ? std::string("Drag a rectangle for the mayor's work zone. Esc cancels.")
              : std::string("Drag a rectangle for the new ") + CityEvolution::districtTypeName(districtType) + " district. Esc cancels.");
          } else if(getUserOperation()->action == UserOperation::ACTION_QUERY) {
            const int di = ev.districtAt(tileUnderMouse.x, tileUnderMouse.y);
            if(analysisLayer==1 && inCity(tileUnderMouse) && !getWorld().map(tileUnderMouse)->is_water()) {
              const auto price=ev.propertyPrice(tileUnderMouse);
              printStatusMessage("Estimated property price $" + std::to_string(price) + "/tile  |  " +
                (di>=0 ? ev.districts[di].name : std::string(layerName(analysisLayer))) +
                "  |  L: next view   V: normal map");
            } else if(analysisLayer) {
              printStatusMessage(std::string(layerName(analysisLayer)) + "  |  L: next view   V: normal map");
            } else if(di >= 0) {
              printStatusMessage("District: " + ev.describeDistrict(di));
            }
          }
        }
    }
    uploadTileTextures();
}

// Colored outlines of every district, plus the rectangle being dragged.
void GameView::drawDistricts(Painter& painter) {
  auto& ev = getWorld().evolution;
  auto outline = [&](int x0, int y0, int x1, int y1, Color color) {
    painter.setFillColor(color);
    auto tileAt = [&](int x, int y) {
      if(!inCity(MapPoint(x, y))) return;
      Vector2 pt = getScreenPoint(MapPoint(x, y));
      if(pt.x < -tileWidth || pt.x > getWidth() + tileWidth || pt.y < 0 || pt.y > getHeight() + 2 * tileHeight) return;
      Rect2D r(0, 0, tileWidth, tileHeight);
      pt.x -= tileWidth / 2; pt.y -= tileHeight; r.move(pt);
      fillDiamond(painter, r);
    };
    for(int x = x0; x <= x1; ++x) { tileAt(x, y0); tileAt(x, y1); }
    for(int y = y0 + 1; y < y1; ++y) { tileAt(x0, y); tileAt(x1, y); }
  };
  static const Color colors[] = {Color(255, 255, 255, 120), Color(255, 140, 0, 140), Color(0, 200, 255, 140),
                                  Color(70, 210, 70, 140), Color(255, 220, 0, 140), Color(175, 95, 255, 140), Color(45, 205, 193, 155), Color(196, 147, 76, 155)};
  for(const auto& d : ev.districts) outline(d.x0, d.y0, d.x1, d.y1, colors[std::clamp(d.type, 0, int(CityEvolution::DIST_HERITAGE))]);
  if(ev.mayorScope != 0) {
    int mx0, my0, mx1, my1; ev.mayorBounds(getWorld(), mx0, my0, mx1, my1);
    outline(mx0, my0, mx1 - 1, my1 - 1, Color(255, 70, 200, 150)); // the mayor's work area
  }
  if(districtMode && districtType == ParkZone && (districtDrag || mouseInGameView)) {
    const MapPoint a = districtDrag ? districtStart : tileUnderMouse;
    const MapPoint b = districtDrag ? districtEnd : tileUnderMouse;
    const int left = std::min(a.x,b.x), right = std::max(a.x,b.x);
    const int top = std::min(a.y,b.y), bottom = std::max(a.y,b.y);
    const auto corner = getScreenPoint({left,top}) - Vector2(0,tileHeight);
    const Vector2 dx(tileWidth/2, tileHeight/2), dy(-tileWidth/2, tileHeight/2);
    const auto east = dx * (right-left+1), south = dy * (bottom-top+1);
    const Vector2 polygon[] = {corner, corner+east, corner+east+south, corner+south};
    painter.setFillColor((districtDrag && !mouseInGameView) || parkPlacementProblem(getWorld(),a,b)
      ? Color(255,65,65,135) : Color(55,235,100,135));
    painter.fillPolygon(4,polygon);
  } else if(districtMode && districtDrag)
    outline(std::min(districtStart.x, districtEnd.x), std::min(districtStart.y, districtEnd.y),
            std::max(districtStart.x, districtEnd.x), std::max(districtStart.y, districtEnd.y), Color(255, 255, 255, 200));
}

/*
 * Show informatiosn about selected Tool
 */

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
    if(!road(a.next)){a.next=a.point;a.progress=0;a.route=planStreetTrip(world,a.point,a.style++);a.routeIndex=0;}
    if(a.point==a.next || a.progress>=1.f) {
      if(a.point!=a.next){a.previous=a.point;a.point=a.next;a.progress-=1.f;}
      if(a.routeIndex>=a.route.size()){it=streetActors.erase(it);continue;}
      if(!road(a.route[a.routeIndex])){a.route=planStreetTrip(world,a.point,++a.style);a.routeIndex=0;}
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
  const char* directions[]={"SE","SW","NW","NE"};
  for(size_t ri=0;ri<transit.routes.size();++ri){const auto& route=transit.routes[ri];bool raised=route.mode>=2;
    if((modeFilter==0 && raised)||(modeFilter==1 && !raised)||(route.mode==2 && transit.view!=2&&transit.view!=1))continue;
    int segments=int(route.path.size())-1;if(segments<1)continue;
    float progress=std::fmod(w.evolution.visualTime/(route.mode==0?650.f:420.f)+ri*4.f,2.f*segments);bool back=progress>segments;if(back)progress=2.f*segments-progress;
    int i=std::min(segments-1,int(progress));float f=progress-i;auto from=route.path[i],to=route.path[i+1];
    if(modeFilter==0 && tile!=(f<.5f?from:to))continue;
    auto pos=center(from)*(1-f)+center(to)*f;if(route.mode==3)pos-=Vector2(0,42*zoom);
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
    painter.setFillColor(Color(233,243,250,202));
    for(int i=0;i<155;++i) {
      const float x=std::fmod(i*131.71f+e.visualTime*.023f,getWidth()+20)-10;
      const float y=std::fmod(i*89.03f+e.visualTime*(.035f+(i%5)*.01f),getHeight()+20)-10;
      const float size=1.0f+(i%4)*.52f;
      painter.fillRectangle(Rect2D(x,y,x+size,y+size));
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
}

void GameView::showToolInfo( int number /*= 0*/ )
{
    std::stringstream infotextstream;

    if( getUserOperation()->action == UserOperation::ACTION_QUERY ) //query
    {
        infotextstream << _("Query Tool: Show information about selected building.");
    }
    else if( getUserOperation()->action == UserOperation::ACTION_BULLDOZE ) //bulldoze
    {
        infotextstream << _("Bulldozer: remove building -price varies-");
    }
    else if( getUserOperation()->action == UserOperation::ACTION_BUILD )
    {
        infotextstream << getUserOperation()->constructionGroup->getName();
        infotextstream << _(": Cost to build ") << getUserOperation()->constructionGroup->getCosts(getWorld()) <<_("$");
        infotextstream << _(", to bulldoze ") << getUserOperation()->constructionGroup->bul_cost <<_("$") << ".";
        if(getUserOperation()->constructionGroup->group == GROUP_COALMINE) {
            infotextstream << (getWorld().coal_survey_done
                ? " Survey: orange = richer deposit, yellow = smaller deposit."
                : " Buy the coal survey to see deposits.");
        }
        if( number > 1 ){
            infotextstream << _(" To build ") << number << _(" of them ");
            infotextstream << _("will cost about ") << number*getUserOperation()->constructionGroup->getCosts(getWorld()) << _("$") << "-";
        }
    }
    else if ( getUserOperation()->action == UserOperation::ACTION_EVACUATE )
    {
        infotextstream << _("Evacuation of commodities is for free.");
    }
    else if ( getUserOperation()->action == UserOperation::ACTION_FLOOD )
    {
        infotextstream <<  _("Water") << _(": Cost to build ") << GROUP_WATER_COST << _("$");
        infotextstream << _(", to bulldoze ") << GROUP_WATER_BUL_COST << _("$") << ".";
    }

    printStatusMessage( infotextstream.str() );
}

/*
 * Print a Message to the StatusBar.
 */
// TODO: this method should be moved to the Game class
void GameView::printStatusMessage( std::string message ){
    if( message == lastStatusMessage ){
        return;
    }
    Component* root = this;
    while( root->getParent() )
        root = root->getParent();
    Desktop* desktop = dynamic_cast<Desktop*> (root);
    if(!desktop) {
        std::cerr << "Root not a desktop!?!\n";
        return;
    }

    try {
        Paragraph* statusParagraph = getParagraph( *root, "statusParagraph");
        statusParagraph->setText( message );
    } catch(std::exception& e) {
        std::cerr << "Couldn't print status message '" << message  << "': "
            << e.what() << "\n";
        return;
    }
    lastStatusMessage = message;
}

int GameView::bulldozeCost( MapPoint tile ){

    if (!getWorld().map.is_visible(tile))
    {   return 0;}
    Construction *reportingConstruction = getWorld().map(tile)->reportingConstruction;
    if (reportingConstruction)
    {   return reportingConstruction->constructionGroup->bul_cost;}
    else
    {
        int group = getWorld().map(tile)->getGroup();
        if (group == GROUP_DESERT)
        {   return 0;}
        else if (group == GROUP_WATER)
        {   return GROUP_WATER_BUL_COST;}
        else
        {   return 1;}
    }
    return 0;
}

int GameView::buildCost(MapPoint tile) {
  Message::ptr tmp;
  if(!getUserOperation()->isAllowedHere(getWorld(), tile, tmp)
    || getUserOperation()->action == UserOperation::ACTION_QUERY
    || getUserOperation()->action == UserOperation::ACTION_EVACUATE
  )
    return 0;
  if(getUserOperation()->action == UserOperation::ACTION_BUILD) {
    if (getWorld().map(tile)->is_water()) //building a bridge
      return BRIDGE_FACTOR * getUserOperation()->constructionGroup->getCosts(getWorld());
    else //building on land
      return getUserOperation()->constructionGroup->getCosts(getWorld());
  }
  if(getUserOperation()->action == UserOperation::ACTION_FLOOD)
    return GROUP_WATER_COST;
  return 0;
}

//Register as Component
IMPLEMENT_COMPONENT_FACTORY(GameView)

/** @file lincity-ng/GameView.cpp */

void GameView::drawNightLayers(Painter& painter,const std::string& key,const Rect2D& rect,bool occupied,bool powered) {
  const auto& e = getWorld().evolution;
  const float amount = e.darkness() / 1000.f;
  if(!occupied || amount <= 0 || key.empty()) return;

  // Fixture positions are in pixels relative to the venue sprite.
  const auto venueLamp = [&](Vector2 fixture, Color color) {
    const auto p = rect.p1 + fixture * zoom;
    drawLampGlow(painter, p, Vector2(13, 10) * zoom, color);
    painter.setFillColor(Color(255, 238, 184, int(amount * 230)));
    painter.fillRectangle(Rect2D(p - Vector2(1.5f, 1) * zoom,
                                 p + Vector2(1.5f, 1) * zoom));
  };
  if(powered && key == "Airport:0") {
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
   if(call.kind==CivicServices::ZOMBIE_CALL) {
     const auto p=getScreenPoint(tile)-Vector2(0,tileHeight);
     painter.setFillColor(Color(133,180,102));
     for(int i=0;i<std::min(4,call.severity);++i)
       painter.fillRectangle(Rect2D(p.x+i*4*zoom,p.y-10*zoom,p.x+(i*4+3)*zoom,p.y));
   }
 }
 for(const auto& u:w.civic.units){if(u.path.empty()||u.step>=int(u.path.size()))continue;int id=u.path[u.step];int next=u.step+1<int(u.path.size())?u.path[u.step+1]:id;auto a=point(id),b=point(next);int cost=w.civic.terrainCost(w,next,u.home,u.returning?u.home:next);float f=next==id?0:std::clamp(u.credit/float(std::max(1,cost)),0.f,1.f);auto p=getScreenPoint(a)*(1-f)+getScreenPoint(b)*f-Vector2(0,tileHeight*.52f);
  int dx=b.x-a.x,dy=b.y-a.y;const char* direction=dx>0?"SE":dy>0?"SW":dx<0?"NW":"NE";bool motor=TrafficEra::motorVehicle(w.tech_level,MAX_TECH_LEVEL,unsigned(u.home));std::string kind=motor?(u.kind==CivicServices::FIRE_CALL?"firetruck-":u.kind==CivicServices::MEDICAL_CALL?"ambulance-":"policecar-"):u.kind==CivicServices::FIRE_CALL?"pumpwagon-":"carriage-";
  std::string file=std::string("images/")+(!motor&&u.kind!=CivicServices::FIRE_CALL?"transit/":"emergency/")+kind+direction+".png";auto tx=texture_manager->load(file);float width=tx->getWidth()*zoom,height=tx->getHeight()*zoom;int dark=w.evolution.darkness();tx->setLighting(255-dark*110/1000,255-dark*95/1000,255-dark*65/1000);painter.drawStretchTexture(tx,Rect2D(p.x-width/2,p.y-height,p.x+width/2,p.y));tx->setLighting(255,255,255);
  if(motor&&w.evolution.visualTime%800<400){painter.setFillColor(Color(120,195,255));painter.fillRectangle(Rect2D(p.x-2*zoom,p.y-height*.8f,p.x+2*zoom,p.y-height*.8f+2*zoom));}
  if(dark>0){painter.setFillColor(Color(255,215,145));painter.fillRectangle(Rect2D(p.x+width*.25f,p.y-5*zoom,p.x+width*.25f+2*zoom,p.y-3*zoom));}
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
 const bool streetTree=festive && decor<3;
 const bool festoon=festive && (tile.x+tile.y)%3==0;
 const bool regularLamp=night>.05f && (tile.x+tile.y)%3==0;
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
   painter.setFillColor(Color(255,232,167,int(250*night)));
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
   const float height=46*zoom;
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

void GameView::drawRiverTraffic(Painter& painter) {
  const auto& world = getWorld();
  const auto& map = world.map;
  const int clock = world.evolution.visualTime;
  if(riverRoutesAt < 0 || clock - riverRoutesAt >= 10000) {
    riverRoutesAt = clock;
    riverBoats.clear();
    const auto addBoat = [&](MapPoint start, MapPoint dock, int group, const char* sprite,
                             int distance, int tileTime, int stopTime, int pixelWidth) {
      auto route = waterRoute(world, start, {-1,-1}, distance);
      if(route.size() < 3) return;
      riverBoats.push_back({sprite, std::move(route), dock, group,
        int(riverBoats.size()) * 1700, tileTime, stopTime, pixelWidth});
    };
    const int side = map.len();
    for(int region = 1; region <= 3; ++region) {
      const int row = side * region / 4;
      MapPoint start(-1,-1);
      for(int y = row; y < std::min(side - 1, row + 9) && start.x < 0; ++y)
        for(int x = 1; x < side - 1; ++x)
          if(map({x,y})->is_river()) { start = {x,y}; break; }
      if(start.x >= 0) addBoat(start, {}, 0, "cabin-launch", 24, 1450, 1000, 51);
    }
    for(const auto* building : map.constructions) {
      if(building->isDead() || riverBoats.size() >= 28) continue;
      const int group = building->constructionGroup->group;
      if(group != GROUP_PORT && group != GROUP_FISHERY) continue;
      if(group == GROUP_PORT && static_cast<const Port*>(building)->working_days == 0 &&
         static_cast<const Port*>(building)->busy == 0) continue;
      if(group == GROUP_FISHERY && !static_cast<const RiverIndustry*>(building)->operating) continue;
      auto docks = shorelineWater(world, building->point, building->constructionGroup->size);
      if(!docks.empty())
        addBoat(docks[docks.size() / 2], building->point, group,
          group == GROUP_PORT ? "coastal-freighter" : "fishing-skiff",
          group == GROUP_PORT ? 42 : 8, group == GROUP_PORT ? 2300 : 1900,
          group == GROUP_PORT ? 6500 : 4600, group == GROUP_PORT ? 126 : 42);
    }
  }

  for(const auto& boat : riverBoats) {
    if(boat.buildingGroup) {
      const auto* dock = map(boat.dock)->construction;
      if(!dock || dock->isDead() || dock->constructionGroup->group != boat.buildingGroup) continue;
    }
    const int segments = int(boat.path.size()) - 1;
    const int duration = segments * boat.tileTime;
    const int time = (clock + boat.offset) % (2 * (duration + boat.dockTime));
    const bool outbound = time < duration + boat.dockTime;
    const int elapsed = outbound ? time : time - duration - boat.dockTime;
    const float index = std::min(float(segments), float(elapsed) / boat.tileTime);
    const int segment = std::min(segments - 1, int(index));
    const auto first = boat.path[outbound ? segment : segments - segment];
    const auto second = boat.path[outbound ? segment + 1 : segments - segment - 1];
    const float blend = index - segment;
    if(!map(first)->is_river() || !map(second)->is_river() ||
       map(blend < .5f ? first : second)->is_transport()) continue;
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
    if(elapsed < duration) {
      const auto aft = center - step * .21f;
      painter.setLineColor(Color(192,225,226,115));
      painter.drawLine(aft, aft - step * .25f + Vector2(0, 2 * zoom));
      painter.drawLine(aft, aft - step * .25f - Vector2(0, 2 * zoom));
    }
    painter.drawStretchTexture(sprite, Rect2D(center.x - width / 2, center.y - height * .72f,
      center.x + width / 2, center.y + height * .28f));
    sprite->setLighting(255,255,255);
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
  calendarCheck = 30000;
  const auto now = std::time(nullptr);
  const auto* local = std::localtime(&now);
  const bool wasFestive = festive;
  festive = local && CityEvolution::holiday(local->tm_mon + 1, local->tm_mday);
  auto& holidaySnow = getWorld().evolution.holidaySnow;
  const bool hadHolidaySnow = holidaySnow;
  holidaySnow = local && CityEvolution::holidaySnowDate(local->tm_mon + 1, local->tm_mday);
  if(festive != wasFestive || holidaySnow != hadHolidaySnow) {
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
  } else if(home) {
    const float night=e.darkness()/1000.f;
    drawLampGlow(painter, base-Vector2(0,39)*zoom, Vector2(46,14)*zoom,
      Color(255,187,93,int(26*night)));
    for(int i=-6;i<=6;++i) {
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
