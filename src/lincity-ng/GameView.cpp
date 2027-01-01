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
#include "TerrainProjection.hpp"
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
#include <algorithm>
#include <cstring>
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




const float GameView::defaultTileWidth = 128;
const float GameView::defaultTileHeight = 64;
const float GameView::defaultZoom = 1.0;    // fastest drawing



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
        if(!getWorld().map.reliefEnabled) {
            printStatusMessage("Classic flat world. Choose Natural relief when creating a new world.");
            return;
        }
        const auto center=getCenter();
        showTerrainHeight = !showTerrainHeight;
        show(center);
        setMapDirty();
        printStatusMessage(showTerrainHeight?"Natural relief visible. [ lower, ] raise, backslash levels 3x3.":"Flat planning view. Terrain rules still apply.");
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
    if(!reliefView()) return flatTile(center);
    const auto p=getTile(center);
    return inCity(p)?p:flatTile(center);
}

/*
 * Adjust the Zoomlevel.
 */
void GameView::setZoom(float newzoom){
    MapPoint centerTile  = getCenter();

    //if ( newzoom < .0625 ) return;
    if ( newzoom < .0312f ) return;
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
// Keep a map coordinate, never a pointer to a building that can be demolished.
void GameView::focusLocation(MapPoint point) {
    if(!inCity(point)) return;
    if(hideHigh) { hideHigh=false; updateBuildingViewIndicator(); }
    if(mapOverlay==overlayOnly) mapOverlay=overlayNone;
    auto* building = getWorld().map(point)->reportingConstruction;
    focusOrigin = building ? building->point : point;
    focusSize = building ? building->constructionGroup->size : 1;
    districtMode = districtDrag = false;
    leftButtonDown = roadDragging = false;
    const int offset = (focusSize-1)/2;
    show(focusOrigin.e(offset).s(offset));
    if(focusSize%2==0) {
        viewport.y += tileHeight/2;
        viewportUpdated();
    }
    auto& report = game->getMpsMap();
    report.page = MpsMap::Page::INVENTORY;
    report.setTile(getWorld().map(focusOrigin));
    game->getMiniMap().switchView("MapMPS");
    setMapDirty();
}

void GameView::drawLocation(Painter& painter) {
    if(!focusSize || !inCity(focusOrigin)) return;
    const auto centre = getScreenPoint(focusOrigin) + Vector2(0,(focusSize-2)*tileHeight*.5f);
    const float rx = tileWidth*focusSize*.5f;
    const float ry = tileHeight*focusSize*.5f;
    // Contrasting strokes stay legible over roofs, overlays, snow and night.
    for(int i=0;i<5;++i) {
        const float dx=rx+2*i, dy=ry+i;
        painter.setLineColor(i==0 || i==4 ? Color(20,29,38) : Color(255,211,48));
        const auto top=centre-Vector2(0,dy), bottom=centre+Vector2(0,dy);
        const auto left=centre-Vector2(dx,0), right=centre+Vector2(dx,0);
        painter.drawLine(top,left);
        painter.drawLine(top,right);
        painter.drawLine(bottom,left);
        painter.drawLine(bottom,right);
    }
    const auto tip=centre-Vector2(0,std::min(ry+7.f, getHeight()*.35f));
    for(int i=0;i<9;++i) {
        painter.setLineColor(i<2 || i>6 ? Color(20,29,38) : Color(255,211,48));
        const auto v=tip-Vector2(0,i);
        painter.drawLine(v,v-Vector2(11,10));
        painter.drawLine(v,v+Vector2(11,-10));
    }
}

void GameView::show( MapPoint map , bool redraw /* = true */ )
{
    Vector2 center;
    center.x = ( map.x - map.y ) * ( tileWidth / 2 );
    center.y = ( map.x + map.y ) * ( tileHeight / 2 ) + ( tileHeight / 2 ) - reliefLift(map);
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
// Classify terrain and moving objects explicitly. All remaining resource
// groups are stationary structures, including village variants and new art.
SnowMaterial snowMaterial(const std::string& group) {
  if(group=="Green" || group=="Desert")
    return SnowMaterial::Ground;
  if(group.rfind("Tree",0)==0)
    return SnowMaterial::Trees;
  if(group=="Water" || group=="ParklandLake")
    return SnowMaterial::Water;
  if(group=="Farm" || group=="CityVineyard")
    return SnowMaterial::Farm;
  if(group=="Road" || group=="Track" || group=="Rail" || group=="RoadBridge" ||
     group=="TrackBridge" || group=="RailBridge")
    return SnowMaterial::Paving;
  if(group=="PowerLine" ||
     group=="Fire" || group=="FireWasteLand" || group=="GraySmoke" ||
     group=="BlackSmoke" || group=="ChildOnSwing" || group=="SportsCroud" ||
     group=="Bluecar" || group=="HorseTraffic" || group=="Rocket" ||
     group=="TransitTunnel" || group=="TransitViaduct" || group=="TransitCableLine" || group=="PowerSolar" ||
     group=="UtilitySolarFarm" || group.rfind("WindMill",0)==0)
    return SnowMaterial::None;
  return SnowMaterial::Roof;
}

// Smooth, deterministic snow patches in sprite space. Blend between noise
// samples instead of stamping rectangular blocks across roof textures.
float snowEase(float t) {
  t=std::clamp(t,0.f,1.f);
  return t*t*(3.f-2.f*t);
}

float snowMix(float a,float b,float t) { return a+(b-a)*t; }

float snowNoise(int x,int y,int scale) {
  const auto hash=[](int a,int b) {
    unsigned n=unsigned(a)*1664525u ^ unsigned(b)*2246822519u;
    n=(n^(n>>16))*3266489917u;
    return float((n^(n>>15))&255u)/255.f;
  };
  const float u=snowEase(float(x%scale)/scale);
  const float v=snowEase(float(y%scale)/scale);
  return snowMix(snowMix(hash(x/scale,y/scale),hash(x/scale+1,y/scale),u),
    snowMix(hash(x/scale,y/scale+1),hash(x/scale+1,y/scale+1),u),v);
}

// A translucent, luminance-preserving layer, drawn with the original sprite.
// Each material has a different maximum accumulation, so roads and buildings
// are readable even when the simulation reports its maximum snow cover.
SDL_Surface* makeSnowLayer(SDL_Surface* source,SnowMaterial material) {
  if(!source || material==SnowMaterial::None) return nullptr;
  auto* mask=SDL_ConvertSurface(source,SDL_PIXELFORMAT_RGBA32);
  if(!mask) return nullptr;
  if(!SDL_LockSurface(mask)) { SDL_DestroySurface(mask); return nullptr; }

  // Measure distance from the upper silhouette and the isometric footprint.
  // The latter lets lawns, soil and gardens in composite building art collect
  // snow too, rather than bleaching only a narrow strip at the top of a roof.
  std::vector<int> top(mask->w,mask->h);
  if(material==SnowMaterial::Roof || material==SnowMaterial::Farm) {
    for(int y=0;y<mask->h;++y) {
      const auto* row=static_cast<const Uint8*>(mask->pixels)+y*mask->pitch;
      for(int x=0;x<mask->w;++x) {
        if(top[x]==mask->h && row[x*4+3]>96) top[x]=y;
      }
    }
  }
  const float roofBand=std::max(10.f,std::min(mask->w*.18f,mask->h*.50f));
  const int patchSize=std::max(10,mask->w/12);
  for(int y=0;y<mask->h;++y) {
    auto* row=static_cast<Uint8*>(mask->pixels)+y*mask->pitch;
    for(int x=0;x<mask->w;++x) {
      auto* pixel=row+x*4;
      if(pixel[3]==0) continue;
      const int r=pixel[0],g=pixel[1],b=pixel[2];
      const int luma=(3*r+6*g+b)/10;
      const int spread=std::max({r,g,b})-std::min({r,g,b});
      const float patch=.65f*snowNoise(x,y,patchSize)+.35f*snowNoise(x,y,5);
      const float light=snowEase((luma-24.f)/110.f);
      const float green=snowEase((g-r+4.f)/16.f)*snowEase((g-b)/18.f);
      const float soil=snowEase((r-b-8.f)/34.f)*snowEase((g-b-3.f)/20.f);
      const float halfWidth=mask->w*.5f;
      const float distance=std::abs(x-halfWidth);
      const float groundTop=mask->h-halfWidth+distance*.5f;
      const float onGround=snowEase((y-groundTop+8.f)/24.f);
      const float groundBottom=mask->h-distance*.5f;
      const float rim=std::max(1.f-snowEase((y-groundTop)/30.f),
        1.f-snowEase((groundBottom-y)/30.f));
      const float grassLight=snowEase((luma-40.f)/85.f);
      // Snow catches on brighter leaves and branches in irregular clumps;
      // dark gaps and trunks retain their original depth and color.
      const float canopyFrost=(40.f+115.f*light+60.f*patch)*green;
      float alpha=0.f;
      switch(material) {
        case SnowMaterial::Ground:
          // Mostly settled snow, with patches and the grass/soil underneath
          // still showing. The original texture supplies the fine detail.
          alpha=150.f+70.f*patch;
          break;
        case SnowMaterial::Trees:
          // Frost the branches, but retain dark foliage and trunks. The
          // exposed grass beneath trees collects a deeper layer of snow.
          alpha=canopyFrost;
          alpha=snowMix(alpha,155.f+55.f*patch,
            onGround*green*std::max(rim,grassLight));
          break;
        case SnowMaterial::Paving:
          // Lighter snow than surrounding ground. Keep pavement, tracks,
          // markings and bridge railings fully legible.
          alpha=31.f+42.f*patch;
          if(luma<55) alpha*=.55f;
          break;
        case SnowMaterial::Water:
          // Snow on the land/vegetation at the riverbanks, never the water.
          alpha=(120.f+55.f*patch)*std::max(green,soil);
          break;
        case SnowMaterial::Farm:
        case SnowMaterial::Roof: {
          const float exposed=1.f-snowEase((y-top[x]-3.f)/roofBand);
          // Desaturated slate and cool roof tiles, and red terracotta.
          // Soft color weights avoid hard white speckles and flat roof bands.
          const float slate=1.f-snowEase((spread-18.f)/45.f);
          const float cool=snowEase((b-r+3.f)/24.f);
          const float tile=snowEase((r-g-4.f)/24.f)*
            (1.f-snowEase((g-b-22.f)/36.f));
          const float roof=std::max({slate,cool,tile})*(1.f-green);
          const float roofFrost=(50.f+75.f*exposed)*roof*
            (.30f+.70f*light)*(.65f+.35f*patch);
          const float lawn=(145.f+50.f*patch)*onGround*green*
            std::max(rim,grassLight);
          // Tan soil and footpaths near the footprint, rather than the
          // vertical façades of the buildings.
          const float edge=snowEase((distance/halfWidth-.35f)/.45f);
          const float front=snowEase((float(y)/mask->h-.76f)/.20f);
          const float yard=(85.f+55.f*patch)*soil*onGround*
            (material==SnowMaterial::Farm ? .85f : std::max({edge,front,rim*.8f}));
          const float leafFrost=canopyFrost*.78f;
          alpha=std::max({roofFrost,lawn,yard,leafFrost});
          break;
        }
        case SnowMaterial::None: break;
      }
      // Retain source shading (including roof tile relief and road texture)
      // rather than stamping flat white on the scene.
      pixel[0]=static_cast<Uint8>(184+luma*65/255);
      pixel[1]=static_cast<Uint8>(193+luma*60/255);
      pixel[2]=static_cast<Uint8>(201+luma*52/255);
      pixel[3]=static_cast<Uint8>(pixel[3]*std::clamp(alpha,0.f,210.f)/255.f);
    }
  }
  SDL_UnlockSurface(mask);
  SDL_SetSurfaceColorKey(mask,false,0);
  SDL_SetSurfaceBlendMode(mask,SDL_BLENDMODE_BLEND);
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
        entry->second->snowMaterial = snowMaterial(group);
        if(entry->second->snowMaterial != SnowMaterial::None)
          entry->second->snowSource = (tileDirectory / file).string();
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
  if(getSound()) getSound()->playPlacementSound();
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

void GameView::cancelAreaSelection() {
  if(districtMode) printStatusMessage("Area selection cancelled.");
  districtMode=false; districtDrag=false; districtFeedback.clear();
  roadDragging=false; areaBulldoze=false; leftButtonDown=false;
  setDirty();
}

void GameView::beginDistrictZone(int type) {
  districtMode = true; districtDrag = false; districtType = type;
  districtFeedback.clear();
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
      districtMode = false; districtDrag = false; districtFeedback.clear(); printStatusMessage("Area selection cancelled."); setDirty(); return;
    }
    if(event.type == Event::MOUSEBUTTONDOWN && event.mousebutton == SDL_BUTTON_MIDDLE && event.inside) {
      districtDrag = false;
      setDirty();
    }
    if(event.type == Event::MOUSEBUTTONDOWN && event.mousebutton == SDL_BUTTON_LEFT && event.inside && !dragging) {
      // Areas select the owning grid cell even on a visible cliff face.
      districtStart = districtEnd = getTile(event.mousepos, true);
      districtDrag = inCity(districtStart);
      mouseInGameView = true;
      tileUnderMouse = districtStart;
      districtFeedback = districtDrag ? "" : _("Start the selection on a tile inside the city.");
      if(!districtFeedback.empty()) printStatusMessage(districtFeedback);
      setDirty(); return;
    }
    if(event.type == Event::MOUSEMOTION && districtDrag) {
      const auto p = getTile(event.mousepos, true);
      if(event.inside && inCity(p)) districtEnd = p;
      setDirty();
    }
    if(event.type == Event::MOUSEBUTTONUP && event.mousebutton == SDL_BUTTON_LEFT && districtDrag) {
      const auto endpoint = getTile(event.mousepos, true);
      districtDrag = false;
      if(!event.inside || !inCity(endpoint)) {
        // Never commit a smaller or unintended area after an invalid release.
        districtFeedback = _("Area not created. Release on a tile inside the city and try again.");
        printStatusMessage(districtFeedback);
        setDirty(); return;
      }
      districtEnd = endpoint;
      districtFeedback.clear();
      districtMode = districtType == ParkZone;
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
    if((event.type == Event::MOUSEBUTTONUP || event.type == Event::MOUSEBUTTONDOWN) &&
       event.mousebutton != SDL_BUTTON_MIDDLE) return;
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

    MapPoint tile = getTile(event.mousepos,districtMode || routePlacement());
    if(!inCity(tile)) {
      // A cliff or an off-map pointer is not a road destination.
      if(!roadDragging) tileUnderMouse=tile;
      setDirty(); break;
    }
    if(!roadDragging && leftButtonDown && cursorSize == 1 && inCity(startRoad)
      && (getUserOperation()->action == UserOperation::ACTION_BUILD ||
          getUserOperation()->action == UserOperation::ACTION_BULLDOZE)
    ) {
      roadDragging = true;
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
    if(event.inside && focusSize && event.mousebutton!=SDL_BUTTON_MIDDLE) clearLocation();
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
      startRoad = getTile(event.mousepos,routePlacement());
      tileUnderMouse = startRoad;
      setDirty();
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
      // A link can close its own dialog during mouse-up. That release
      // must not query the unrelated map tile underneath it.
      if(focusSize && !leftButtonDown) break;
      if(routePlacement() && leftButtonDown && !inCity(startRoad)) {
        roadDragging=ctrDrag=areaBulldoze=leftButtonDown=false;
        setDirty(); break;
      }
      if(roadDragging && event.inside) {
        MapPoint endRoad = getTile(event.mousepos,routePlacement());
        roadDragging = false;
        areaBulldoze = false;
        leftButtonDown = false;
        if(!inCity(endRoad) || !inCity(startRoad) || cursorSize != 1)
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
          for(const auto p:TerrainProjection::route(startRoad,endRoad,ctrDrag,
              [&](MapPoint q){return inCity(q);})) {
            if(p!=endRoad && getUserOperation()->isAllowedHere(game->getWorld(),p,dummyMsg))
              game->executeUserOperation(p);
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
        const auto point=getTile(event.mousepos,routePlacement());
        if(inCity(point) && getWorld().map(point)->haunted &&
           getUserOperation()->action==UserOperation::ACTION_QUERY)
          printStatusMessage("Dracula's Castle — a mysterious protected landmark. Watch for nocturnal visitors.");
        else if(inCity(point)) game->executeUserOperation(point);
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
    case SDL_SCANCODE_LEFTBRACKET:
    case SDL_SCANCODE_RIGHTBRACKET:
    case SDL_SCANCODE_BACKSLASH:
      if(mouseInGameView && !blockingDialogIsOpen && !districtMode && !dragging) {
        auto action=event.scancode==SDL_SCANCODE_LEFTBRACKET?Terrain::Edit::Lower:
          event.scancode==SDL_SCANCODE_RIGHTBRACKET?Terrain::Edit::Raise:Terrain::Edit::Flatten;
        printStatusMessage(Terrain::edit(getWorld(),tileUnderMouse,action));
        setMapDirty();
      }
      break;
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

    point.y -= reliefLift(mp);

    //on Screen
    point -= viewport;

    return point;
}

/*
 * Find Tile at point on viewport
 */
void GameView::resetTerrainView() {
    showTerrainHeight=getWorld().map.reliefEnabled;
}
bool GameView::reliefView() const {
    return game && showTerrainHeight && getWorld().map.reliefEnabled;
}
float GameView::reliefLift(MapPoint p) const {
    if(!reliefView() || !getWorld().map.is_visible(p)) return 0;
    return getWorld().map(p)->relief*Terrain::pixelStep*zoom;
}
MapPoint GameView::flatTile(const Vector2& p) const {
    const auto point=p+viewport;
    return TerrainProjection::flat(point.x,point.y,tileWidth,tileHeight);
}
bool GameView::routePlacement() const {
    const auto* op=getUserOperation();
    if(op->action!=UserOperation::ACTION_BUILD || !op->constructionGroup) return false;
    switch(op->constructionGroup->group) {
      case GROUP_TRACK: case GROUP_ROAD: case GROUP_RAIL:
      case GROUP_METRO_TRACK: case GROUP_ELEVATED_TRACK: case GROUP_CABLE_TRACK:
      case GROUP_POWER_LINE: return true;
      default: return false;
    }
}
MapPoint GameView::getTile(const Vector2& p, bool selectFaces) {
    if(!reliefView()) return flatTile(p);
    const auto point=p+viewport;
    const auto level=[&](MapPoint q){return inCity(q)?getWorld().map(q)->relief:-1;};
    if(overviewMode()) return TerrainProjection::pick(point.x,point.y,tileWidth,tileHeight,level);
    return TerrainProjection::pickSurface(point.x,point.y,tileWidth,tileHeight,level,
      [&](MapPoint q){return Terrain::surfaceLevels(getWorld().map,q);},selectFaces);
}
bool GameView::tileOnScreen(MapPoint p, float margin) {
    const auto pos=getScreenPoint(p);
    return pos.x>=-tileWidth-margin && pos.x<=getWidth()+tileWidth+margin &&
      pos.y>=-margin && pos.y<=getHeight()+tileHeight+margin;
}
std::array<float,4> GameView::cachedSurfaceLevels(MapPoint p) const {
    const auto& map=getWorld().map;
    if(!rasterizingTerrain || !map.is_visible(p)) return Terrain::surfaceLevels(map,p);
    auto& entry=terrainCache[static_cast<size_t>(p.y)*map.len()+p.x];
    if(entry.levelsEpoch!=terrainEpoch) {
      entry.levels=Terrain::surfaceLevels(map,p);
      entry.levelsEpoch=terrainEpoch;
    }
    return entry.levels;
}
bool GameView::cachedCascadeBank(MapPoint p) const {
    const auto& map=getWorld().map;
    if(!rasterizingTerrain || !map.is_visible(p)) return Terrain::cascadeBank(map,p);
    auto& entry=terrainCache[static_cast<size_t>(p.y)*map.len()+p.x];
    if(entry.bankEpoch!=terrainEpoch) {
      entry.bank=Terrain::cascadeBank(map,p);
      entry.bankEpoch=terrainEpoch;
    }
    return entry.bank;
}
std::array<Vector2,5> GameView::reliefSurface(MapPoint p) const {
    const auto& map=getWorld().map;
    const auto vertices=TerrainProjection::surface(p,tileWidth,tileHeight,
      map.is_visible(p)?float(map(p)->relief):0.f,cachedSurfaceLevels(p));
    std::array<Vector2,5> points;
    for(int i=0;i<5;++i) points[i]=Vector2(vertices[i].x,vertices[i].y)-viewport;
    return points;
}
void GameView::drawReliefFaces(Painter& painter,MapPoint p) {
    if(!reliefView()) return;
    const auto& world=getWorld();
    const auto top=reliefSurface(p);
    const int dark=world.evolution.darkness();
    const bool snow=world.evolution.snowCover>=3000;
    for(const auto q:{p.e(),p.s()}) {
      const bool east=q.x>p.x;
      const auto front=reliefSurface(q);
      const Vector2 a=top[east?1:3],b=top[2];
      // Neighbour's back edge occupies exactly the same projected grid edge.
      const Vector2 c(b.x,std::max(b.y,front[east?3:1].y));
      const Vector2 d(a.x,std::max(a.y,front[0].y));
      if(c.y-b.y<.1f && d.y-a.y<.1f) continue;
      const Vector2 face[]={a,b,c,d};
      const bool falls=Terrain::waterfall(world.map,p,q);
      int r=east?85:126,g=east?79:111,bl=east?70:91;
      if(world.map(p)->relief>=12) {r=east?97:145;g=r-4;bl=r-7;}
      if(world.map(p)->is_transport()) {r=east?80:100;g=r;bl=r+5;}
      const bool rocky=falls || (zoom>=.35f && cachedCascadeBank(p));
      if(rocky) {
        r=east?82:119;g=east?83:116;bl=east?79:108;
      }
      if(snow && !falls) {r=(r+190)/2;g=(g+199)/2;bl=(bl+204)/2;}
      painter.setFillColor(Color(r*(1000-dark/2)/1000,g*(1000-dark/2)/1000,bl*(1000-dark/3)/1000));
      painter.fillPolygon(4,face);
      if(rocky && zoom>=.35f && !analysisLayer && (!snow || falls))
        drawWaterfallPatch(painter,WaterfallVisual::RockFace,{a,b,c,d});
      if(falls && !analysisLayer) {
        // The rock cliff remains behind the translucent water. Soft,
        // turbulent channels flow from the crest down into the foamy pool.
        if(zoom>=.16f) {
          drawWaterfallPatch(painter,WaterfallVisual::Sheet,{a,b,c,d});
        } else {
          // Simplified distant falls: the light colour remains visible
          // without allocating a procedural animated texture.
          painter.setFillColor(Color(176,209,219));
          painter.fillPolygon(4,face);
        }
      } else if(zoom>=.35f) {
        // Subtle stratification makes tall exposed banks read as soil/rock.
        painter.setLineColor(Color(snow?190:83,snow?205:77,snow?210:67,140));
        painter.drawLine(a+(d-a)*.62f,b+(c-b)*.62f);
      }
    }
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
  // Prepare foliage and grassy edges once, before releasing
  // the decoded image. No per-tile blending pass or per-frame allocation.
  if(sprite.snowMaterial==SnowMaterial::Trees ||
     sprite.snowMaterial==SnowMaterial::Ground) {
    for(int season : {0,1,3}) {
      std::unique_ptr<SDL_Surface,decltype(&SDL_DestroySurface)> copy(
        SDL_ConvertSurface(sprite.image.get(),SDL_PIXELFORMAT_RGBA32),SDL_DestroySurface);
      if(!copy || !SDL_LockSurface(copy.get())) continue;
      for(int y=0;y<copy->h;++y) for(int x=0;x<copy->w;++x) {
        auto* p=static_cast<Uint8*>(copy->pixels)+y*copy->pitch+4*x;
        const int r=p[0], g=p[1], b=p[2];
        if(!p[3] || g<=b || g<r) continue;
        const bool leaves=sprite.snowMaterial==SnowMaterial::Trees && y<copy->h-42;
        const float patch=snowNoise(x,y,9);
        if(season==0) {
          p[0]=(2*r+g)/3;
          p[1]=(g*4+r)/5;
          p[2]=(b+g)/2;
        } else if(season==1) {
          if(leaves && g>85 && patch>.78f) {
            p[0]=std::min(255,g+98); p[1]=std::min(255,g+39); p[2]=std::min(255,g+62);
          } else {
            p[0]=std::min(255,r+g/8); p[1]=std::min(255,g+g/6); p[2]=std::min(255,b+g/9);
          }
        } else {
          p[0]=std::min(255,leaves ? (g*17)/10 : g+g/8);
          p[1]=leaves ? int(g*(.52f+patch*.6f)) : g;
          p[2]=b*3/4;
        }
      }
      SDL_UnlockSurface(copy.get());
      sprite.foliage[season].reset(texture_manager->create(copy.get()));
      if(sprite.foliage[season]) sprite.foliage[season]->setScaleMode(Texture::ScaleMode::NEAREST);
    }
  }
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

// Visible sprites are a correctness requirement, not background uploads.
// Finish a newly requested snow layer before drawing its matching frame.
void GameView::ensureSnowTexture(TileSprite& sprite) {
  if(sprite.snowSource.empty()) return;
  const auto start=SDL_GetTicksNS();
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> decoded(
    sprite.image ? nullptr : IMG_Load(sprite.snowSource.c_str()), SDL_DestroySurface);
  auto* source=sprite.image ? sprite.image.get() : decoded.get();
  std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> mask(
    makeSnowLayer(source,sprite.snowMaterial), SDL_DestroySurface);
  if(mask) {
    sprite.snowTexture.reset(texture_manager->create(mask.get()));
    if(sprite.snowTexture)
      sprite.snowTexture->setScaleMode(Texture::ScaleMode::NEAREST);
  }
  if(!sprite.snowTexture)
    fmt::println(stderr,"warning: failed to prepare snow texture {}",sprite.snowSource);
  // Attempt once, even if an asset is damaged. Never re-decode every frame.
  sprite.snowSource.clear();
  tileUploadBudgetNS-=std::min(tileUploadBudgetNS,SDL_GetTicksNS()-start);
  if(tileUploadsLeft) --tileUploadsLeft;
}

void GameView::drawTexture(Painter& painter, const MapPoint &tile, GraphicsInfo *graphicsInfo, unsigned char opacity, bool terrainGround)
{
    auto& sprite = *graphicsInfo->sprite;
    if(!sprite.texture && !sprite.image) return;
    const int width=sprite.texture ? sprite.texture->getWidth() : sprite.image->w;
    const int height=sprite.texture ? sprite.texture->getHeight() : sprite.image->h;
    const float spriteZoom = graphicsInfo->nightKey.rfind("DraculaCastle:",0)==0
      ? zoom*Terrain::castleSize/float(Terrain::legacyCastleSize) : zoom;
    Vector2 tileOnScreenPoint=getScreenPoint(tile)-Vector2(graphicsInfo->x,graphicsInfo->y)*spriteZoom;
    const Rect2D tilerect(tileOnScreenPoint,tileOnScreenPoint+Vector2(width,height)*spriteZoom);
    const bool visible=tilerect.overlap(Rect2D(0,0,getWidth(),getHeight()));
    const auto& e=getWorld().evolution;
    const bool snow=e.snowCover>0 && !analysisLayer && opacity==255 && visible;
    // Prepare the actual selected frame (including animation variants) and
    // its mask together. Background upload budgets must never expose a bare
    // animation frame in a settled snowy city.
    if(snow) ensureSnowTexture(sprite);
    if(sprite.image && (visible || tileUploadBudgetAvailable()))
      uploadTileSprite(sprite);
    const auto& variation=sprite.foliage[e.displaySeason()];
    const auto& texture=(!analysisLayer && variation) ? variation : sprite.texture;
    if(texture)
    {
        // Light sprites in the map render pass instead of painting a veil over
        // the completed scene. Terrain, powered buildings and UI stay distinct.
        const int dark = (graphicsInfo->nightKey.rfind("Fire:",0)==0 || graphicsInfo->nightKey.rfind("FireWasteLand:",0)==0)?0:(e.darkness()/25)*25;
        bool powered = false;
        if(inCity(tile)) {
          auto* c = getWorld().map(tile)->reportingConstruction;
          if(c) powered = GROUP_IS_RESIDENCE(c->constructionGroup->group)
            ? static_cast<const Residence*>(c)->hasElectricity() : c->commodityCount[STUFF_LOVOLT] > 0;
        }
        const int cloud = e.currentWeather() ? 10 : 0;
        const bool landscape=reliefView() && inCity(tile) && getWorld().map(tile)->is_bare();
        const int slope=landscape?Terrain::slopeShade(getWorld().map,tile):0;
        const auto light=[&](int strength){return std::clamp(247+slope-dark*strength/1000-cloud,0,255);};
        if(terrainGround) {
          const auto points=reliefSurface(tile);
          Vector2 uv[5];
          const Vector2 source[]={Vector2(0,-64),Vector2(64,-32),Vector2(0,0),
                                   Vector2(-64,-32),Vector2(0,-32)};
          for(int i=0;i<5;++i)
            uv[i]=Vector2(std::clamp((graphicsInfo->x+source[i].x)/width,0.f,1.f),
                          std::clamp((graphicsInfo->y+source[i].y)/height,0.f,1.f));
          if(Terrain::rampSurface(getWorld().map,tile)) {
            const int cover=std::clamp(e.snowCover*85/12000,0,85);
            const auto base=[&](int c,int white,int illumination) {
              return ((c*(100-cover)+white*cover)/100)*illumination/255;
            };
            painter.drawTerrainFan(nullptr,points.data(),uv,
              Color(base(96,226,light(85)),base(138,236,light(73)),base(66,240,light(52))));
            painter.drawTerrainFan(texture.get(),points.data(),uv,Color(light(85),light(73),light(52)));
            if(snow && sprite.snowTexture)
              painter.drawTerrainFan(sprite.snowTexture.get(),points.data(),uv,
                Color(light(85),light(73),light(52),std::clamp(e.snowCover*255/12000,0,255)));
            return;
          }
          const int level=getWorld().map(tile)->relief;
          const bool desert=getWorld().map(tile)->getGroup()==GROUP_DESERT;
          const int rock=cachedCascadeBank(tile)?32:
            std::clamp((level-15)*12,0,100);
          const auto blend=[&](int grass,int stone){return (grass*(100-rock)+stone*rock)/100;};
          const int baseR=blend(desert?169:96,139),baseG=blend(desert?151:138,132),
                    baseB=blend(desert?91:66,118);
          const int cover=std::clamp(e.snowCover*85/12000,0,85);
          const auto ground=[&](int c,int white,int strength) {
            return std::clamp(((c*(100-cover)+white*cover)/100+slope)*(1000-dark*strength/1000)/1000,0,255);
          };
          painter.drawTerrainFan(nullptr,points.data(),uv,Color(ground(baseR,226,400),ground(baseG,236,350),ground(baseB,240,280)));
          painter.drawTerrainFan(texture.get(),points.data(),uv,Color(light(85),light(73),light(52),255-rock*155/100));
          if(snow && sprite.snowTexture)
            painter.drawTerrainFan(sprite.snowTexture.get(),points.data(),uv,
              Color(light(85),light(73),light(52),std::clamp(e.snowCover*255/12000,0,255)));
          return;
        }
        setNightTint(*texture, dark, cloud, powered);
        if(landscape) texture->setLighting(light(85),light(73),light(52));
        if(opacity != 255) texture->setOpacity(opacity);
        painter.drawStretchTexture(texture.get(), tilerect);
        if(opacity != 255) texture->setOpacity(255);
        texture->setLighting(255,255,255);
        if(snow && sprite.snowTexture) {
          setNightTint(*sprite.snowTexture,dark,cloud,powered);
          if(landscape) sprite.snowTexture->setLighting(light(85),light(73),light(52));
          sprite.snowTexture->setOpacity(static_cast<Uint8>(std::clamp(e.snowCover*255/12000,0,255)));
          painter.drawStretchTexture(sprite.snowTexture.get(),tilerect);
        }
        bool occupied=true;
        if(inCity(tile)) {
          if(auto* c=getWorld().map(tile)->reportingConstruction) {
            int group=c->constructionGroup->group;
            if(GROUP_IS_RESIDENCE(group)) occupied=static_cast<Residence*>(c)->local_population>0;
            else if(group==GROUP_HEALTH) occupied=static_cast<HealthCentre*>(c)->active;
            else if(group==GROUP_FIRESTATION) occupied=static_cast<FireStation*>(c)->active;
            else if(group==GROUP_POLICE) occupied=getWorld().civic.stationReady(*c,CivicServices::POLICE);
          }
        }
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

    drawReliefFaces(painter,tile);
    if(reliefView() && Terrain::smoothGround(getWorld().map,tile)) {
      auto* ground=getWorld().map(tile)->getTileResourceGroup();
      if(ground->images_loaded && !ground->graphicsInfoVector.empty()) {
        auto& graphics=ground->graphicsInfoVector[getWorld().map(tile)->type%ground->graphicsInfoVector.size()];
        drawTexture(painter,tile,&graphics,255,true);
        return;
      }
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
        const auto* buildingOnTile=getWorld().map(upperLeft)->reportingConstruction;
        if(buildingOnTile && tileOnScreen(upperLeft, size*tileWidth+100*zoom)) {
          if(buildingOnTile->flags & FLAG_IS_TRANSPORT) visibleStreets=true;
          else visibleBuildings=true;
        }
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

        if(!hideHigh || (size==1 && (GROUP_IS_BARE(cstgrp->group) ||
            cstgrp->group==GROUP_WATER || cstgrp->group==GROUP_POWER_LINE ||
            cstgrp->group==GROUP_FIRE || cstgrp->group==GROUP_ROAD ||
            cstgrp->group==GROUP_ROAD_BRIDGE || cstgrp->group==GROUP_TRACK ||
            cstgrp->group==GROUP_TRACK_BRIDGE || cstgrp->group==GROUP_RAIL ||
            cstgrp->group==GROUP_RAIL_BRIDGE)))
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
                            // A school has two main frames and a separate swing layer.
                            // After dark use the empty-yard sprite with its matching lights;
                            // the children return in daylight without changing the simulation.
                            const bool schoolNight=cstgrp->group==GROUP_SCHOOL && getWorld().evolution.darkness()>50;
                            if(schoolNight && frit->resourceGroup==ResourceGroup::resMap.at("ChildOnSwing")) continue;
                            const bool schoolBase=schoolNight && buildingOnTile && frit==buildingOnTile->frameIt;
                            graphicsInfo = &frit->resourceGroup->graphicsInfoVector[schoolBase?0:frit->frame % s2];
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
                                const auto* road=getWorld().map(upperLeft)->reportingConstruction;
                                const bool ramp=reliefView()&&Terrain::rampSurface(getWorld().map,upperLeft)&&
                                  road&&frit==road->frameIt&&[&] {
                                    const auto levels=cachedSurfaceLevels(upperLeft);
                                    return std::any_of(levels.begin(),levels.end(),[&](float h){return h!=getWorld().map(upperLeft)->relief;});
                                  }();
                                drawTexture(painter, lowerRightTile, graphicsInfo,255,ramp);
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
        if(mapOverlay == overlayNone && !analysisLayer && cstgrp->group == GROUP_WATER)
          drawWaterSurface(painter, tile);
        if(mapOverlay != overlayOnly && (cstgrp->group == GROUP_ROAD || cstgrp->group == GROUP_TRACK
          || cstgrp->group == GROUP_ROAD_BRIDGE || cstgrp->group == GROUP_TRACK_BRIDGE))
        {
          if(!analysisLayer && (festive || getWorld().evolution.snowCover>=3000 || getWorld().evolution.currentWeather()==4 ||
             getWorld().evolution.darkness()>50))
            drawStreetLamps(painter,tile);
          drawStreetActors(painter,tile);
        }
        if(mapOverlay != overlayOnly && (cstgrp->group==GROUP_ROAD || cstgrp->group==GROUP_ROAD_BRIDGE || cstgrp->group==GROUP_TRACK || cstgrp->group==GROUP_TRACK_BRIDGE || cstgrp->group==GROUP_RAIL || cstgrp->group==GROUP_RAIL_BRIDGE)) drawTransit(painter,0,tile);
        if(mapOverlay != overlayOnly && (cstgrp->group==GROUP_RAIL || cstgrp->group==GROUP_RAIL_BRIDGE)) drawRailActors(painter,tile);

        if(!hideHigh && mapOverlay!=overlayOnly) {
          auto* parent=getWorld().map(upperLeft)->reportingConstruction;
          if(parent) {
            auto stock=buildingStockVisual(*parent);
            if(stock.kind>=0 && stock.level>0) {
              const char* kinds[]={"food","goods","ore","coal"};
              auto tx=texture_manager->load(std::string("images/activity/")+kinds[stock.kind]+
                "-"+std::to_string(stock.level)+".png");
              auto p=getScreenPoint(lowerRightTile)-Vector2(tileWidth*.60f,tileHeight*.48f);
              int dark=getWorld().evolution.darkness();
              tx->setLighting(255-dark*148/1000,255-dark*136/1000,255-dark*113/1000);
              painter.drawStretchTexture(tx,Rect2D(p.x-25*zoom,p.y-47*zoom,p.x+25*zoom,p.y+3*zoom));
              tx->setLighting(255,255,255);
            }
          }
        }
        if(!hideHigh && !analysisLayer) drawSeason(painter,upperLeft,lowerRightTile,cstgrp->group);
        // Static details follow their building visibility.
        if(!hideHigh && mapOverlay != overlayOnly &&
          (cstgrp->group==GROUP_ORGANIC_FARM || cstgrp->group==GROUP_WAREHOUSE || cstgrp->group==GROUP_MARKET)) {
          bool motor=TrafficEra::motorVehicle(getWorld().tech_level,MAX_TECH_LEVEL,unsigned(upperLeft.x*131+upperLeft.y*17));
          const char* name=cstgrp->group==GROUP_ORGANIC_FARM?"horse-cart":cstgrp->group==GROUP_WAREHOUSE?(motor?"truck":"horse-cart"):"horse";
          auto texture=texture_manager->load(std::string("images/transit/")+name+".png");
          auto p=getScreenPoint(lowerRightTile)-Vector2(tileWidth*.28f,tileHeight*.83f);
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
    if(!hideHigh && mapOverlay!=overlayOnly && getWorld().map.is_visible(getWorld().map.castle) &&
       getWorld().map(getWorld().map.castle)->haunted &&
       tile==getWorld().map.castle.e(Terrain::legacyCastleSize-1).s(Terrain::legacyCastleSize-1))
      drawCastle(painter,tile);

}

/*
 * Mark a tile with current cursor
 */
// Shared by coverage, district borders and the area cursor. Coverage must
// use the same projected top as the terrain, not a large flat diamond.
void GameView::fillMapTile(Painter& painter, MapPoint point) {
    if(!inCity(point)) return;
    const auto pt = getScreenPoint(point);
    const float margin = tileHeight + (reliefView() ? Terrain::maxLevel*Terrain::pixelStep*zoom : 0.f);
    if(pt.x < -tileWidth || pt.x > getWidth()+tileWidth ||
       pt.y < -margin || pt.y > getHeight()+margin) return;
    if(reliefView() && !overviewMode()) {
        const auto surface = reliefSurface(point);
        painter.fillPolygon(4,surface.data());
    } else {
        fillDiamond(painter,Rect2D(pt.x-tileWidth/2,pt.y-tileHeight,pt.x+tileWidth/2,pt.y));
    }
}

void GameView::fillMapArea(Painter& painter, MapPoint first, MapPoint last) {
    // Map coordinates exclude the one-tile invisible border.
    const int limit = getWorld().map.len()-2;
    const int x0 = std::max(1,std::min(first.x,last.x));
    const int y0 = std::max(1,std::min(first.y,last.y));
    const int x1 = std::min(limit,std::max(first.x,last.x));
    const int y1 = std::min(limit,std::max(first.y,last.y));
    if(x0>x1 || y0>y1) return;
    if(!reliefView()) {
        const auto corner = getScreenPoint({x0,y0})-Vector2(0,tileHeight);
        const Vector2 east = Vector2(tileWidth/2,tileHeight/2)*(x1-x0+1);
        const Vector2 south = Vector2(-tileWidth/2,tileHeight/2)*(y1-y0+1);
        const Vector2 polygon[] = {corner,corner+east,corner+east+south,corner+south};
        painter.fillPolygon(4,polygon);
        return;
    }
    // The overview uses raised, simplified diamonds; the detailed view
    // follows the actual slope of each tile. Paint in depth order.
    for(int d=x0+y0; d<=x1+y1; ++d)
        for(int x=std::max(x0,d-y1); x<=std::min(x1,d-y0); ++x)
            fillMapTile(painter,{x,d-x});
}

void GameView::markTile(Painter& painter, MapPoint point) {
    if(!inCity(point)) return;
    const auto* op = getUserOperation();
    if(op->action == UserOperation::ACTION_QUERY) {
        // Preserve the selection cue for objects with no range.
        const auto* selected = game->getMpsMap().tile;
        const auto* cst = getWorld().map(point)->reportingConstruction;
        if(selected && cst && cst->constructionGroup->range == 0 &&
           realTile(point) == realTile(selected->point)) {
            painter.setFillColor(Color(0,255,0,64));
            const auto origin = realTile(point);
            const int end = cst->constructionGroup->size-1;
            fillMapArea(painter,origin,origin.e(end).s(end));
        }
        painter.setLineColor(Color(255,255,255,128));
        if(reliefView() && !overviewMode()) {
            const auto surface=reliefSurface(point);
            painter.drawPolygon(4,surface.data());
        } else {
            const auto pt=getScreenPoint(point);
            drawDiamond(painter,Rect2D(pt.x-tileWidth/2,pt.y-tileHeight,pt.x+tileWidth/2,pt.y));
        }
    } else {
        Message::ptr tmpMsg;
        painter.setFillColor(op->isAllowedHere(getWorld(),point,tmpMsg)
          ? Color(0,0,255,128) : Color(255,0,0,128));
        if(cursorSize>0)
            fillMapArea(painter,point,point.e(cursorSize-1).s(cursorSize-1));
    }
}

/*
 *  Paint an isometric View of the City in the component.
 */
bool GameView::drawOverview(Painter& painter) {
  auto& world = getWorld();
  const int side = world.map.len()-2;
  const bool relief=reliefView();
  const int margin=relief?(Terrain::maxLevel*Terrain::pixelStep+15)/16:0;
  if(overviewDirty || !overviewTexture || overviewSide != side) {
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image(
      SDL_CreateSurface(CityOverview::width(side), CityOverview::height(side)+margin,
                        SDL_PIXELFORMAT_RGBA32), SDL_DestroySurface);
    if(!image || !SDL_LockSurface(image.get())) return false;
    auto* pixels = static_cast<Uint8*>(image->pixels);
    std::memset(pixels, 0, std::size_t(image->pitch)*image->h);
    const auto& sky = world.evolution;
    const bool cloudy = sky.currentWeather()!=0;
    const int snow = (sky.snowCover/1500)*1500;
    const int dark = (sky.darkness()/100)*100;
    // Diagonal order is important for elevated tiles that overlap.
    for(int diagonal=0;diagonal<2*side-1;++diagonal)
    for(int x=std::max(0,diagonal-side+1);x<=std::min(side-1,diagonal);++x) {
      const int y=diagonal-x;
      auto& tile = *world.map({x+1,y+1});
      const auto group = tile.getGroup();
      CityOverview::Pixel color;
      int cover = 26;
      switch(group) {
        case GROUP_BARE: color={104,143,72,255}; cover=82; break;
        case GROUP_DESERT: color={182,164,105,255}; cover=85; break;
        case GROUP_TREE: case GROUP_TREE2: case GROUP_TREE3:
          color=hideHigh ? CityOverview::Pixel{104,143,72,255}
                         : CityOverview::Pixel{55,99,57,255};
          cover=hideHigh?82:58; break;
        case GROUP_WATER: color={67,112,172,255}; cover=0; break;
        case GROUP_ROAD: case GROUP_ROAD_BRIDGE: color={101,105,110,255}; cover=18; break;
        case GROUP_TRACK: case GROUP_TRACK_BRIDGE: color={147,119,83,255}; cover=18; break;
        case GROUP_RAIL: case GROUP_RAIL_BRIDGE: color={81,87,94,255}; cover=18; break;
        case GROUP_FIRE: color={244,99,35,255}; cover=0; break;
        default: {
          const auto c = getMiniMap()->getColorNormal(tile);
          color={static_cast<Uint8>(55+c.r*3/4), static_cast<Uint8>(55+c.g*3/4),
                 static_cast<Uint8>(55+c.b*3/4),255};
          break;
        }
      }
      if(group==GROUP_BARE || group==GROUP_TREE || group==GROUP_TREE2 || group==GROUP_TREE3) {
        const bool meadow=group==GROUP_BARE || hideHigh;
        switch(sky.displaySeason()) {
          case 0: color=meadow ? CityOverview::Pixel{106,138,116,255} : CityOverview::Pixel{65,93,87,255}; break;
          case 1: color=meadow ? CityOverview::Pixel{132,174,87,255} : CityOverview::Pixel{73,131,62,255}; break;
          case 3: color=meadow ? CityOverview::Pixel{166,144,67,255} : CityOverview::Pixel{152,83,39,255}; break;
        }
      }
      if(relief && !tile.is_water() && GROUP_IS_BARE(group)) {
        if(tile.relief>=12 && group==GROUP_BARE) color={145,136,118,255};
        const int shade=Terrain::slopeShade(world.map,tile.point);
        for(int c=0;c<3;++c) color[c]=static_cast<Uint8>(std::clamp(int(color[c])+shade,0,255));
      }
      if(tile.haunted) { color={120,95,125,255}; cover=50; }
      if(GROUP_IS_BARE(group)) {
        const int noise=(x*73+y*137+x*y*11)%19-9;
        for(int i=0;i<3;++i) color[i]=static_cast<Uint8>(std::clamp(int(color[i])+noise,0,255));
      }
      const int id = (y+1)*world.map.len()+x+1;
      if(world.transit.cables.count(id)) { color={171,85,56,255}; cover=18; }
      else if(world.transit.viaducts.count(id)) { color={174,171,155,255}; cover=18; }
      else if((world.transit.view==1 || world.transit.view==2) && world.transit.tunnels.count(id)) {
        color={41,171,170,255}; cover=0;
      }
      const auto liftOf=[&](MapPoint p) {
        return relief && world.map.is_visible(p)?(world.map(p)->relief*Terrain::pixelStep+8)/16:0;
      };
      const int lift=liftOf(tile.point);
      const int face=std::max({0,lift-liftOf(tile.point.e()),lift-liftOf(tile.point.s())});
      CityOverview::tile(pixels,image->pitch,side,x,y,
                         CityOverview::tint(color,snow,cover,dark,cloudy),margin,lift,face);
    }
    SDL_UnlockSurface(image.get());
    try {
      overviewTexture.reset(texture_manager->create(image.get()));
      overviewTexture->setScaleMode(Texture::ScaleMode::NEAREST);
    } catch(const std::exception& e) {
      fmt::println(stderr,"warning: could not create city overview: {}", e.what());
      return false;
    }
    overviewDirty=false;
    overviewSide=side;
    ++overviewRevision;
  }
  const auto corner = getScreenPoint({1,1}) - Vector2(side*tileWidth/2,
    tileHeight+margin*tileHeight/4.f-reliefLift({1,1}));
  painter.drawStretchTexture(overviewTexture.get(),
    Rect2D(corner,corner+Vector2(side*tileWidth,side*tileHeight+margin*tileHeight/4.f)));
  return true;
}

void GameView::draw(Painter& painter)
{
    publishTileImages();
    tileUploadsLeft = 24;
    tileUploadBudgetNS = 6'000'000;
    if(loadingTileTextures() || !visibleTileFrameReady)
      refreshMap = true;
    visibleTileFrameReady = tileImagesPublished;
    const bool overview = overviewMode();
    if(!overview) {
      updateStreetActors();
      updateRailActors();
      const int waterFrame=WaterVisual::frame(getWorld().evolution.visualTime);
      const int waterfallFrame=WaterfallVisual::frame(getWorld().evolution.visualTime);
      if(visibleFalls && waterfallFrame!=lastWaterfallFrame) refreshMap=true;
      if(visibleWater && waterFrame!=lastWaterFrame) refreshMap=true;
      lastWaterfallFrame=waterfallFrame;
      lastWaterFrame=waterFrame;
    }
    // The ground actors are depth-sorted with buildings. Keep that ordering,
    // but do not invalidate an empty mountain view for city-wide routes.
    const int frame=getWorld().evolution.visualTime/(reliefView()?80:33);
    if(!overview && visibleStreets && frame!=lastTransitFrame) refreshMap=true;
    lastTransitFrame=frame;
    const auto& sky = getWorld().evolution;
    const int winterFrame = sky.snowCover >= 3000 && sky.pedestrians ? sky.visualTime/100 : -1;
    if(!overview && visibleStreets && winterFrame != lastWinterFrame) refreshMap=true;
    lastWinterFrame=winterFrame;
    const int lightLevel = sky.darkness()/25 + sky.currentWeather()*100 + sky.snowCover/150*1000 + sky.displaySeason()*100000;
    if(!overview && lightLevel != lastLightLevel) { refreshMap = true; lastLightLevel = lightLevel; }
    if(overview) {
      const int light = sky.darkness()/100 + sky.currentWeather()*16 + sky.snowCover/1500*128 + sky.displaySeason()*2048;
      if(light != overviewLight) {
        setMapDirty();
        overviewLight=light;
      }
    }
    // Constraining the position here shouldn't be necessary if other parts of the code are correct.
    // if( constrainViewportPosition(true) ) {
    //     // Returning causes the display to lag. I'm not sure why it's needed anyway.
    //     // return;
    // }

    //The Corners of The Screen
    Vector2 upperLeft( 0, 0);
    Vector2 upperRight( getWidth(), 0 );
    Vector2 lowerLeft( 0, getHeight() );

    if(reliefView()) lowerLeft.y += Terrain::maxLevel*Terrain::pixelStep*zoom;

    // Scan the flat grid in paint order; only picking uses the elevated inverse.
    MapPoint upperLeftTile  = flatTile(upperLeft);
    MapPoint upperRightTile = flatTile(upperRight);
    MapPoint lowerLeftTile  = flatTile(lowerLeft);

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

    // At distant zoom levels, draw only playable tiles. Near the city the
    // original textured border remains unchanged. Preserve diagonal order.
    auto visibleTiles = [&](auto draw) {
      const int last = upperRightTile.x-upperLeftTile.x;
      for(int k=0; k<=2*(lowerLeftTile.y-upperLeftTile.y); ++k) {
        const int x=upperLeftTile.x+(k+1)/2, y=upperLeftTile.y+k/2;
        const auto span = zoom<=.25f
          ? CityOverview::row(x,y,last,getWorld().map.len())
          : CityOverview::Span{0,last};
        for(int i=span.first;i<=span.last;++i)
          draw(MapPoint(x+i,y-i));
      }
    };
    if(!mapTexture || refreshMap) {
      visibleWater=visibleFalls=visibleStreets=visibleBuildings=false;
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
        if(!overview || !drawOverview(painter)) {
          if(reliefView() && !overview) {
            const size_t cells=static_cast<size_t>(getWorld().map.len())*getWorld().map.len();
            if(terrainCache.size()!=cells) terrainCache.assign(cells,CachedRelief{});
            rasterizingTerrain=true;
          }
          indexGroundTransit();
          visibleTiles([&](MapPoint p){ drawTile(painter,p); });
          rasterizingTerrain=false;
        }
      }
      if(analysisLayer || mapOverlay != overlayNone)
        visibleTiles([&](MapPoint p){ drawOverlay(painter,p); });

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
      visibleTiles([&](MapPoint p) {
        if(!inCity(p)) return;
        const int coal = surveyCoal ? getWorld().map(p)->coal_reserve : 0;
        if(surveyCoal ? coal <= 0 : !hasResourceDeposit(getWorld(), p, miningGroup)) return;
        const auto screen = getScreenPoint(p);
        const bool rich = surveyMineral || coal >= COAL_RESERVE_SIZE / 2;
        painter.setFillColor(miningGroup == GROUP_OIL_WELL ? Color(117, 202, 230, 168) :
          (rich ? Color(255, 156, 49, 165) : Color(239, 212, 80, 120)));
        fillDiamond(painter, Rect2D(screen.x-tileWidth/2, screen.y-tileHeight,
                                   screen.x+tileWidth/2, screen.y));
      });
    }
    if(mapOverlay != overlayOnly && !overview) {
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
      drawTransit(painter,1);drawEmergencyActors(painter);drawCityLife(painter);drawRiverTraffic(painter);drawAirportFlights(painter);drawCircuitRaces(painter);drawCastleVisitor(painter);
      if(flightTime>=0) drawSleigh(painter);
    }
    if(mapOverlay != overlayOnly && overview) drawCityLife(painter);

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
    if(!districtMode && op->action != UserOperation::ACTION_BUILD && station) {
      group = station->constructionGroup;
      coveragePoint = station->point;
    } else if(!districtMode && op->action == UserOperation::ACTION_BUILD && mouseInGameView && !blockingDialogIsOpen) {
      group = op->constructionGroup;
    }
    const int coverageMode = group ? TransitSystem::stationMode(group->group) : -1;
    // Paint generic service range independently of the footprint cursor.
    // Stations and substations retain their specialised connectivity/range.
    if(group && group->range>0 && coverageMode<0 && group->group!=GROUP_SUBSTATION &&
       inCity(coveragePoint) && (op->action==UserOperation::ACTION_BUILD || op->action==UserOperation::ACTION_QUERY)) {
      const int reach=group->range;
      const int end=group->size+reach-1;
      painter.setFillColor(op->action==UserOperation::ACTION_BUILD ? Color(0,0,128,64) : Color(0,255,0,64));
      fillMapArea(painter,coveragePoint.w(reach).n(reach),coveragePoint.e(end).s(end));
    }
    if(coverageMode >= 0 && inCity(coveragePoint)) {
      const int reach=coverageMode==TransitSystem::BUS ? TransitSystem::busReach(group->size)
        : TransitSystem::walkingRadius(coverageMode);
      const int end=group->size+reach-1;
      for(int offset=-reach; offset<=end; ++offset)
        for(const auto edge:{coveragePoint.e(offset).n(reach),coveragePoint.e(offset).s(end),
                             coveragePoint.w(reach).s(offset),coveragePoint.e(end).s(offset)}) {
          if(!inCity(edge)) continue;
          painter.setFillColor(Color(105,214,243,35));
          fillMapTile(painter,edge);
        }
      const auto area = TransitSystem::walkingArea(world,coveragePoint,group->size,coverageMode);
      for(const auto& [id, steps] : area) {
        MapPoint point(id % world.map.len(), id / world.map.len());
        painter.setFillColor(Color(63,200,245,steps==0 ? 110 : 55));
        fillMapTile(painter,point);
      }
    }
    if(group && group->group == GROUP_SUBSTATION && inCity(coveragePoint)) {
      const bool existing = station && station->point == coveragePoint &&
        station->constructionGroup == group && op->action != UserOperation::ACTION_BUILD;
      const int reach = existing ? substationReach(*station) : MaxSubstationReach;
      painter.setFillColor(Color(255,202,65,reach ? 56 : 130));
      fillMapArea(painter,coveragePoint.w(reach).n(reach),coveragePoint.e(reach).s(reach));
    }
    //Mark Tile under Mouse // TODO: handle showTerrainHeight
    if(mouseInGameView && !blockingDialogIsOpen) {
        MapPoint lastRazed( -1,-1 );
        int tiles = 0;
        if( roadDragging && inCity(startRoad) && inCity(tileUnderMouse) && ( cursorSize == 1 ) &&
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
                for(const auto p:TerrainProjection::route(startRoad,tileUnderMouse,ctrDrag,
                    [&](MapPoint q){return inCity(q);})) {
                    markTile(painter,p);
                    cost+=buildCost(p);
                    ++tiles;
                }
            }
        }
        else if(inCity(tileUnderMouse))
        {
            markTile( painter, tileUnderMouse );
            tiles++;
            if( (getUserOperation()->action == UserOperation::ACTION_BULLDOZE ) && realTile( tileUnderMouse ) != lastRazed ) {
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
          } else if(districtMode && !districtFeedback.empty()) {
            printStatusMessage(districtFeedback);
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
    drawLocation(painter);
    uploadTileTextures();
}

// Colored outlines of every district, plus the rectangle being dragged.
void GameView::drawDistricts(Painter& painter) {
  auto& ev = getWorld().evolution;
  auto outline = [&](int x0, int y0, int x1, int y1, Color color) {
    painter.setFillColor(color);
    auto tileAt = [&](int x, int y) {
      fillMapTile(painter,{x,y});
    };
    for(int x = x0; x <= x1; ++x) { tileAt(x, y0); if(y1!=y0) tileAt(x, y1); }
    for(int y = y0 + 1; y < y1; ++y) { tileAt(x0, y); if(x1!=x0) tileAt(x1, y); }
  };
  static const Color colors[] = {Color(255, 255, 255, 120), Color(255, 140, 0, 140), Color(0, 200, 255, 140),
                                  Color(70, 210, 70, 140), Color(255, 220, 0, 140), Color(175, 95, 255, 140), Color(45, 205, 193, 155), Color(196, 147, 76, 155), Color(111, 224, 161, 155)};
  if(ev.districtOutlines) for(const auto& d : ev.districts) outline(d.x0, d.y0, d.x1, d.y1, colors[std::clamp(d.type, 0, int(CityEvolution::DIST_RESIDENTIAL))]);
  if(ev.districtOutlines && ev.mayorScope != 0) {
    int mx0, my0, mx1, my1; ev.mayorBounds(getWorld(), mx0, my0, mx1, my1);
    outline(mx0, my0, mx1 - 1, my1 - 1, Color(255, 70, 200, 150)); // the mayor's work area
  }
  if(districtMode && districtType == ParkZone && (districtDrag || mouseInGameView)) {
    const MapPoint a = districtDrag ? districtStart : tileUnderMouse;
    const MapPoint b = districtDrag ? districtEnd : tileUnderMouse;
    painter.setFillColor((districtDrag && !mouseInGameView) || parkPlacementProblem(getWorld(),a,b)
      ? Color(255,65,65,135) : Color(55,235,100,135));
    if(inCity(a) && inCity(b)) fillMapArea(painter,a,b);
  } else if(districtMode && districtDrag)
    outline(std::min(districtStart.x, districtEnd.x), std::min(districtStart.y, districtEnd.y),
            std::max(districtStart.x, districtEnd.x), std::max(districtStart.y, districtEnd.y), Color(255, 255, 255, 200));
}

/*
 * Show informatiosn about selected Tool
 */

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
