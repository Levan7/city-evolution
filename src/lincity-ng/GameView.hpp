/* ---------------------------------------------------------------------- *
 * src/lincity-ng/GameView.hpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2005      Wolfgang Becker <uafr@gmx.de>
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

#ifndef __GAMEVIEW_HPP__
#define __GAMEVIEW_HPP__

#include <SDL3/SDL.h>             // for Uint32, SDL_Surface, SDL_Thread
#include <atomic>
#include <exception>
#include <filesystem>             // for path
#include <map>
#include <memory>                 // for unique_ptr
#include <vector>
#include <unordered_map>
#include <string>                 // for string, basic_string

#include "NewYear.hpp"
#include "CityOverview.hpp"
#include "WaterVisual.hpp"
#include "WaterfallVisual.hpp"
#include "RailVisual.hpp"
#include <array>
#include "gui/Component.hpp"      // for Component
#include "gui/Vector2.hpp"        // for Vector2
#include "lincity/MapPoint.hpp"   // for MapPoint
#include "lincity/resources.hpp"  // for GraphicsInfo

class Button;
class Color;
class Game;
class Painter;
class Rect2D;
class Texture;
class UserOperation;
class World;
namespace xmlpp {
class TextReader;
}  // namespace xmlpp

// Decodes SDL surfaces in the background without touching live game resources.
class TileImageLoader {
public:
    explicit TileImageLoader(std::filesystem::path directory);
    ~TileImageLoader();
    TileImageLoader(const TileImageLoader&) = delete;
    TileImageLoader& operator=(const TileImageLoader&) = delete;

private:
    friend class GameView;
    static int run(void* data);
    void readTileImages();

    const std::filesystem::path tileDirectory;
    SDL_Thread* thread = nullptr;
    std::atomic<bool> stopLoadingTiles{false}, tileImagesReady{false};
    std::exception_ptr tileLoadError;
    std::map<std::string, std::vector<GraphicsInfo>> decodedTileGroups;
};

class GameView : public Component
{
public:
    GameView();
    ~GameView();

    void parse(xmlpp::TextReader& reader);

    void draw(Painter& painter);
    void resize(float width, float height );
    void event(const Event& event);
    /// Start drawing a district zone: the next left-button drag on the map selects its rectangle.
    void beginDistrictZone(int type);
    static constexpr int layerCount=7;
    static const char* layerName(int layer);
    void chooseLayer(int layer);
    void refreshHolidayCalendar();
    void holidayClock(int elapsed);
    void beginCityPark();
    void cancelCityPark();
    void cancelAreaSelection();
    void refreshBuildingAnimations() { if(!overviewMode() && visibleBuildings) refreshMap = true; }
    bool inDistrictMode() const { return districtMode; }
    void setDirty() { Component::setDirty(); }
    // Invalidating the cached map must also schedule a desktop repaint.
    // Otherwise Desktop::draw can return without visiting this component.
    void setMapDirty() {
        refreshMap = true;
        overviewDirty = true;
        // Explicit map changes may alter elevation, water or building footprints.
        if(++terrainEpoch == 0) { terrainCache.clear(); terrainEpoch = 1; }
        setDirty();
    }
    bool overviewMode() const { return zoom <= CityOverview::maxZoom; }
    void resetTerrainView();
    bool reliefView() const;
    float reliefLift(MapPoint) const;

    //Show City Tile(x/y) by centering the screen
    void show(MapPoint point, bool redraw = true );
    MapPoint getCenter();
    void focusLocation(MapPoint point);
    void clearLocation() { focusSize=0; setDirty(); }

    //Set Zoomlevel to default
    void resetZoom();
    //increase Zoomlevel
    void zoomIn();
    //decrease Zoomlevel
    void zoomOut();

    //scroll the map
    void scroll(float elapsedTime);

    //size in Tiles of marking under Cursor
    void setCursorSize( int size );

    //Show informations about selected Tool (and price to build several tiles)
    void showToolInfo( int number = 0 );

    //evaluate main_screen_originx and main_screen_originy
    void readOrigin( bool redraw = true );
    //set main_screen_originx and main_screen_originy
    void writeOrigin();

    void printStatusMessage( std::string message );

    bool loadingTileTextures() const;
    bool visibleTilesReady() const { return visibleTileFrameReady; }
    void useTilePreload(std::unique_ptr<TileImageLoader> loader);

    //check if tile is in city
    bool inCity( MapPoint tile );

    void setGame(Game *game);
    void resetAirportFlights();


private:
#ifdef CE_UI_SCREENSHOTS
    friend class Game;
#endif
    struct StreetActor { MapPoint point, next, previous; float progress; bool car; unsigned int style, appearance; std::vector<MapPoint> route; size_t routeIndex=0; };
    std::vector<StreetActor> streetActors;
    std::unordered_multimap<int, size_t> streetActorsByTile;
    int lastAtmosphereTime = -1, trafficRefresh = 0;
    bool festive=false;
    NewYear newYear;
    void drawFireworks(Painter&);
    int calendarCheck=0, santaWait=0, flightTime=-1;
    unsigned holidaySeed=0;
    void drawSleigh(Painter&);
    int analysisLayer=0;
    void drawCityLife(Painter& painter);
    void drawSeason(Painter&,MapPoint,MapPoint,int);
    struct AirportFlight {
        MapPoint departure, arrival;
        int delay;
    };
    std::vector<AirportFlight> airportFlights;
    int flightWaveStarted = -1;
    void planAirportFlights();
    void drawAirportFlights(Painter& painter);
    void drawRiverTraffic(Painter& painter);
    void drawWaterSurface(Painter&, MapPoint);
    std::array<std::unique_ptr<Texture>,16*WaterVisual::frames> waterTextures;
    bool waterTextureFailed=false;
    std::array<std::unique_ptr<Texture>,WaterfallVisual::SurfaceCount*WaterfallVisual::frames> waterfallTextures;
    bool waterfallTextureFailed=false;
    Texture* waterfallTexture(WaterfallVisual::Surface);
    void drawWaterfallPatch(Painter&,WaterfallVisual::Surface,const std::array<Vector2,4>&);
    int lastWaterfallFrame=-1;
    struct RiverBoat {
      std::string sprite;
      std::vector<MapPoint> path;
      MapPoint dock;
      int buildingGroup;
      int offset, tileTime, dockTime, farTime;
      bool fishing, ocean;
      int width;
    };
    std::vector<RiverBoat> riverBoats;
    int riverRoutesAt = -1;
    void drawCircuitRaces(Painter& painter);
    void drawTransit(Painter&,int modeFilter=-1,MapPoint tile=MapPoint(-1,-1));
    void indexGroundTransit();
    std::unordered_map<int,std::vector<size_t>> groundTransitRoutes;
    struct RailActor { MapPoint from,to; float fraction; RailVisual::Era era; bool returning; int car; unsigned seed; };
    std::unordered_multimap<int,RailActor> railActorsByTile;
    void updateRailActors();
    void drawRailActors(Painter&,MapPoint);
    int lastWaterFrame=-1;
    int lastTransitFrame=-1;
    void updateStreetActors();
    void drawEmergencyActors(Painter& painter);
  static void setNightTint(Texture& texture, int darkness, int cloud=0, bool powered=false);
  static void drawLampGlow(Painter& painter, Vector2 center, Vector2 radius, Color color);
  void drawNightLayers(Painter& painter, const std::string& key, const Rect2D& rect, bool occupied, bool powered);
  void drawStreetLamps(Painter&, MapPoint);
  void drawStreetActors(Painter& painter, MapPoint tile);
    void connectButtons();
    void updateBuildingViewIndicator();
    void buttonClicked( Button* button );
    Vector2 getScreenPoint(MapPoint point);
    MapPoint getTile(const Vector2& point, bool selectFaces = false);
    bool routePlacement() const;
    MapPoint flatTile(const Vector2& point) const;
    struct CachedRelief {
      unsigned levelsEpoch=0, bankEpoch=0;
      std::array<float,4> levels{};
      bool bank=false;
    };
    mutable std::vector<CachedRelief> terrainCache;
    unsigned terrainEpoch=1;
    bool rasterizingTerrain=false;
    bool visibleWater=false, visibleFalls=false, visibleStreets=false, visibleBuildings=false;
    bool tileOnScreen(MapPoint, float margin=0);
    std::array<float,4> cachedSurfaceLevels(MapPoint) const;
    bool cachedCascadeBank(MapPoint) const;
    std::array<Vector2,5> reliefSurface(MapPoint) const;
    void drawReliefFaces(Painter&, MapPoint);
    void drawCastle(Painter&,MapPoint);
    void drawCastleVisitor(Painter&);
    void drawTile(Painter& painter, const MapPoint &point);
    void drawTexture(Painter& painter, const MapPoint &point, GraphicsInfo *graphicsInfo, unsigned char opacity = 255, bool terrainGround = false);
    void drawOverlay(Painter& painter, const MapPoint &point);
    void fillDiamond( Painter& painter, const Rect2D& rect );
    void drawDiamond( Painter& painter, const Rect2D& rect );
    void viewportUpdated();
    void setZoom(float newzoom);
    void zoomMouse(float factor, Vector2 mousepos);
    bool constrainViewportPosition(bool useScrollCorrection);
    void publishTileImages();
    void uploadTileTextures();
    void uploadTileSprite(TileSprite& sprite);
    void ensureSnowTexture(TileSprite& sprite);
    bool tileUploadBudgetAvailable() const;

    float tileWidth, tileHeight, zoom;

    Game *game = nullptr;
    World& getWorld() const;
    UserOperation *getUserOperation() const;

    enum {
        SCROLL_NONE = 0x0,
        SCROLL_UP = 1,
        SCROLL_DOWN = (1 << 1),
        SCROLL_LEFT = (1 << 2),
        SCROLL_RIGHT = (1 << 3),
        SCROLL_UP_LEFT = (1 << 4),
        SCROLL_UP_RIGHT = (1 << 5),
        SCROLL_DOWN_LEFT = (1 << 6),
        SCROLL_DOWN_RIGHT = (1 << 7),
        SCROLL_LSHIFT = (1 << 8),
        SCROLL_RSHIFT = (1 << 9),
        SCROLL_UP_ALL = SCROLL_UP | SCROLL_UP_LEFT | SCROLL_UP_RIGHT,
        SCROLL_DOWN_ALL = SCROLL_DOWN | SCROLL_DOWN_LEFT | SCROLL_DOWN_RIGHT,
        SCROLL_LEFT_ALL = SCROLL_LEFT | SCROLL_UP_LEFT | SCROLL_DOWN_LEFT,
        SCROLL_RIGHT_ALL = SCROLL_RIGHT | SCROLL_UP_RIGHT | SCROLL_DOWN_RIGHT,
        SCROLL_SHIFT_ALL = SCROLL_LSHIFT | SCROLL_RSHIFT,
    };
    int keyScrollState;
    int mouseScrollState;

    //upper left corner of the viewport on virtual screen
    Vector2 viewport;

    int bulldozeCost( MapPoint tile );
    int buildCost( MapPoint tile );

    GraphicsInfo blankGraphicsInfo;

    std::unique_ptr<TileImageLoader> tileLoader;
    bool tileImagesPublished = false;
    bool visibleTileFrameReady = false;
    std::vector<ResourceGroup*> publishedTileGroups;
    std::vector<TileSprite*> tileUploadQueue;
    std::size_t nextTileUpload = 0;
    Uint64 tileUploadBudgetNS = 0;
    unsigned int tileUploadsLeft = 0;

    MapPoint tileUnderMouse;
    MapPoint focusOrigin{-1,-1};
    int focusSize = 0;
    void drawLocation(Painter& painter);
    bool mouseInGameView;
    bool dragging;
    Vector2 scrollCorrection;

    bool roadDragging, ctrDrag, leftButtonDown;
    // NOTE: leftButtonDown indicates whether the middle button is down
    //       (I didn't bother to refactor the name.)
    MapPoint startRoad;
    bool districtMode = false, districtDrag = false;
    int districtType = 0;
    std::string districtFeedback;
    MapPoint districtStart, districtEnd;
    void drawDistricts(Painter& painter);
    bool areaBulldoze;

    static const float defaultTileWidth;
    static const float defaultTileHeight;
    static const float defaultZoom;

    bool hideHigh, showTerrainHeight;
    int mapOverlay;
    static const int overlayNone = 0;
    static const int overlayOn = 1;
    static const int overlayOnly = 2;
    static const int overlayMAX = 2;

    void fillMapTile(Painter&, MapPoint);
    void fillMapArea(Painter&, MapPoint first, MapPoint last);
    void markTile(Painter& painter, MapPoint tile);

    int cursorSize;
    bool buttonsConnected;

    std::unique_ptr<Texture> mapTexture;
    std::unique_ptr<Texture> overviewTexture;
    bool overviewDirty = true;
    int overviewLight = -1;
    int overviewSide = 0;
    unsigned overviewRevision = 0;
    bool drawOverview(Painter& painter);
    bool refreshMap;
    int lastLightLevel = -1;
    int lastWinterFrame = -1;

    MapPoint realTile( MapPoint tile );
    std::string lastStatusMessage;

    void setPanningCursor();
    void setDefaultCursor();
};

Uint32 autoScroll( Uint32 interval, void *param );
static const int scrollBorder = 5;

#endif


/** @file lincity-ng/GameView.hpp */
