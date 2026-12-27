/* ---------------------------------------------------------------------- *
 * src/lincity/Vehicles.cpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 1995-1997 I J Peters
 * Copyright (C) 1997-2005 Greg Sharp
 * Copyright (C) 2000-2004 Corey Keasling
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

#include "Vehicles.hpp"

#include <stdlib.h>         // for NULL
#include <bitset>           // for bitset
#include <cassert>          // for assert
#include <cmath>            // for ceil
#include <map>              // for map
#include <algorithm>
#include <random>           // for discrete_distribution
#include <string>           // for basic_string, operator<
#include <vector>           // for vector

#include "commodities.hpp"  // for Commodity
#include "groups.hpp"       // for GROUP_ROAD_BRIDGE, GROUP_TRACK_BRIDGE
#include "lintypes.hpp"     // for Construction
#include "resources.hpp"    // for ExtraFrame, ResourceGroup
#include "util/randutil.hpp"         // for BasicUrbg
#include "traffic_era.hpp"
#include "world.hpp"        // for World, Map, MapTile

Vehicle::Vehicle(World& world, MapPoint point, VehicleModel model0,
  VehicleStrategy vehicleStrategy
) :
  world(world), point(point)
{
  this->next = this->prev = this->old1 = this->old2 = point;
  this->anim = 0;
  this->death_counter = 100;
  this->turn_left = true;
  this->headings = 0;
  this->direction = 0;
  this->xr = (double)point.x;
  this->yr = (double)point.y;

  this->stuff_id = STUFF_LABOR;
  //TODO Choose a random model for suitable stuff
  this->model = VEHICLE_BLUECAR; // only implemented model
  (void)model0;
  this->strategy = vehicleStrategy;
  this->initial_cargo = world.map(point)->reportingConstruction
    ? world.map(point)->reportingConstruction->tellstuff(stuff_id,-2)
    : -1;

  frameIt = world.map(point)->createframe();
  frameIt->frame = -2; //special value to indicate fresh fast forward car
  framePt = point;
  frameIt->resourceGroup=ResourceGroup::resMap[TrafficEra::motorVehicle(world.tech_level,MAX_TECH_LEVEL,unsigned(point.x*131+point.y*17))?"Bluecar":"HorseTraffic"];
  speed0=frameIt->resourceGroup==ResourceGroup::resMap["HorseTraffic"]?BLUE_CAR_SPEED*2:BLUE_CAR_SPEED;
  speed = speed0;
}

Vehicle::~Vehicle() {
  world.vehicleList.remove(this);
  world.map(framePt)->killframe(frameIt);
}

void Vehicle::drive(void) {
  --death_counter;
  speed = speed0;
  int xstep = next.x - prev.x;
  int ystep = next.y - prev.y;
  if(next == prev && next != point) { // reverse at a road end
    const auto dx=next.x-point.x, dy=next.y-point.y;
    direction=dx>0?2:dx<0?6:dy>0?0:4;
  }
  else if(xstep == 2)
    direction = 2;
  else if(xstep == -2)
    direction = 6;
  else if(ystep == 2)
    direction = 0;
  else if(ystep == -2)
    direction = 4;
  else if(xstep == 1 && ystep == 1) {
    direction = 1;            //vertically down
    turn_left = prev.x == point.x; //turning left
  }
  else if(xstep == 1 && ystep == -1) {
    direction = 3; //horizontally right
    turn_left = prev.x != point.x; //turning left and YES == is correct
  }
  else if( (xstep == -1) && (ystep == 1) ) {
    direction = 7;
    turn_left = prev.x != point.x; //turning left and YES == is correct
  }
  else if(xstep == -1 && ystep == -1) {
    direction = 5;            //vertically up
    turn_left = prev.x == point.x; //turning left
  }

  if(direction&1)
    speed = (turn_left ? 3 : 1) * speed0 / 2;

  //now advance to position of the vehicle
  old2 = old1;
  old1 = prev;
  prev = point;
  point = next;

  if(frameIt->frame < -1)
    ++frameIt->frame;
  else {
    int s = (int)frameIt->resourceGroup->graphicsInfoVector.size();
    if(s)
      frameIt->frame = direction % s;
  }
}

void Vehicle::walk(unsigned long real_time) {
  double remaining = (double)(anim - real_time) / speed;
  double elapsed = 1 - remaining;
  //mx,my are like continuos coordinates for the map
  //(0,0) is always the southern corner of the tiles
  double mx = 0;
  double my = 0;
  switch(direction) { //pointing towards
  case 0: //lower left
    mx = -0.65;
    my = -remaining;
  break;
  case 4: //upper right
    mx = -0.27;
    my = -elapsed;
  break;
  case 2: //lower right
    mx = -remaining;
    my = -0.27;
  break;
  case 6: //upper left
    mx = -elapsed;
    my = -0.65;
  break;
  case 1: { //vertically down
    if(turn_left) {
      mx = -0.65 + elapsed * elapsed;
      my = -1.13 + 1 * elapsed;
    }
    else {
      mx =  -1 + 0.35 * elapsed;
      my = -0.27 + 0.27 * elapsed * elapsed;
    }
    break;
  }
  case 5: { //vertically up
    if(turn_left) {
      mx = -0.27 - 0.73 * elapsed * elapsed;
      my =  -0.65 * elapsed;
    }
    else {
      mx = 0 - 0.23 * elapsed;
      my = -0.65 - 0.35 * elapsed * elapsed;
    }
    break;
  }
  case 3: { //horizontally right
    if(turn_left) {
      if(elapsed < 0.5) {
        mx = -1 + elapsed;
        my =  -0.27 - 0.5 * elapsed * elapsed;
      }
      else {
        mx = -0.27 - 0.5 * remaining * remaining;
        my = -1 + remaining;
      }
    }
    else {
      mx = -0.27 * remaining * remaining;
      my = -0.27 * elapsed;
    }
    break;
  }
  case 7: { //horizontally left
    if(turn_left) {
      mx = -0.65 * elapsed;
      my = -0.65 + 0.65 * elapsed * elapsed;
    }
    else {
      mx = -0.65 - 0.35 * elapsed * elapsed;
      my = -1 + 0.35 * elapsed;
    }
    break;
  }
  }

  // a car with (mx,my)==(0,0) has its center in the southern corner
  mx += 0.25;
  my += 0.25;
  //update absolute floating positions
  xr = (double)prev.x + mx;
  yr = (double)prev.y + my;
  //choose tile for placing the frame
  MapPoint tile(ceil(xr), ceil(yr));
  //no need to go up or left
  if(tile.x < prev.x) tile.x = prev.x;
  if(tile.y < prev.y) tile.y = prev.y;
  //align animation to placement of frame on map
  mx = xr - (double)tile.x;
  my = yr - (double)tile.y;
  if(tile != framePt)
    move_frame(tile);

  //Apply the animation of the sprite
  //dx, dy are on-screen coordinates
  int dx = (mx - my) * 64;
  int dy = (mx + my) * 32;

  //Check for bridges and ramps
  switch(world.map(prev)->getGroup()) {
  case GROUP_TRACK_BRIDGE:
    dy -= TRACK_BRIDGE_HEIGHT;
    break;
  case GROUP_ROAD_BRIDGE:
    dy -= ROAD_BRIDGE_HEIGHT;
    break;
  case GROUP_ROAD:
    if(world.map(next)->getGroup() == GROUP_ROAD_BRIDGE
      || world.map(point)->getGroup() == GROUP_ROAD_BRIDGE
    ) {
      dy -= elapsed * ROAD_BRIDGE_HEIGHT / 2;
      frameIt->frame = 8 + direction/2; //going up hill
      if(world.map(point)->getGroup() == GROUP_ROAD_BRIDGE)
        dy -= ROAD_BRIDGE_HEIGHT / 2;
    }
    else if(world.map(old2)->getGroup() == GROUP_ROAD_BRIDGE
      || world.map(old1)->getGroup() == GROUP_ROAD_BRIDGE
    ) {
      dy -= remaining * ROAD_BRIDGE_HEIGHT / 2;
      frameIt->frame = 12 + direction/2; //going down hill
      if(world.map(old1)->getGroup() == GROUP_ROAD_BRIDGE)
        dy -= ROAD_BRIDGE_HEIGHT / 2;
    }
    break;
  case GROUP_TRACK:
    if(world.map(point)->getGroup() == GROUP_TRACK_BRIDGE) {
      dy -= elapsed * TRACK_BRIDGE_HEIGHT;
      frameIt->frame = 8 + direction/2; //going up hill
    }
    else if(world.map(old1)->getGroup() == GROUP_TRACK_BRIDGE) {
      dy -= remaining * TRACK_BRIDGE_HEIGHT;
      frameIt->frame = 12 + direction/2;// going down hill
    }
    break;
  }

  frameIt->move_x = dx;
  frameIt->move_y = dy;
}


void
Vehicle::move_frame(MapPoint newPoint) {
  if(!world.map(newPoint)->framesptr)
    world.map(newPoint)->framesptr = new std::list<ExtraFrame>;
  world.map(newPoint)->framesptr->splice(
    world.map(newPoint)->framesptr->end(),
    *world.map(framePt)->framesptr,
    frameIt
  );
  if(world.map(framePt)->framesptr->empty()) {
    delete world.map(framePt)->framesptr;
    world.map(framePt)->framesptr = NULL;
  }
  framePt = newPoint; //remember where the frame was put
}

bool Vehicle::acceptable_heading(MapPoint dest) {
  if(!world.map.is_visible(dest)||!world.map.is_visible(point)||!world.map.is_visible(prev))return false;
  unsigned short g = world.map(dest)->getTransportGroup();

  if(g != GROUP_TRACK && g != GROUP_ROAD) {
    if(g != GROUP_RAIL) return false;
    unsigned short g2 = world.map(prev)->getTransportGroup();
    MapPoint beyond(2*dest.x-point.x,2*dest.y-point.y);
    if(!world.map.is_visible(beyond)||!world.map.is_visible(prev))return false;
    unsigned short g3=world.map(beyond)->getTransportGroup();
    if(g2 != g3) return false;
  }

  //handle trivial case
  if(strategy == VEHICLE_STRATEGY_RANDOM) return true;

  //dont go nowhere
  if(!world.map(dest)->reportingConstruction) return false;
  //always leave from illegal area
  if(!world.map(point)->reportingConstruction) return true;

  switch(strategy) {
  case VEHICLE_STRATEGY_MAXIMIZE:
    return world.map(point)->reportingConstruction->tellstuff(stuff_id,-2)*24/25
        < world.map(dest)->reportingConstruction->tellstuff(stuff_id,-2)
      && initial_cargo*99/100
        < world.map(dest)->reportingConstruction->tellstuff(stuff_id,-2);
  case VEHICLE_STRATEGY_MINIMIZE:
    return world.map(point)->reportingConstruction->tellstuff(stuff_id,-2)
        > world.map(dest)->reportingConstruction->tellstuff(stuff_id,-2)*24/25
      && initial_cargo
        > world.map(dest)->reportingConstruction->tellstuff(stuff_id,-2)*99/100;
  default: //silence warning
    return true;
  }
  return false;
}


void Vehicle::getNewHeadings() {
  std::bitset<4> headings;
  if(recentPositions.empty()||recentPositions.back()!=point)recentPositions.push_back(point);
  if(recentPositions.size()>12)recentPositions.pop_front();
  auto fresh=[&](MapPoint p){return std::find(recentPositions.begin(),recentPositions.end(),p)==recentPositions.end()&&acceptable_heading(p);};

  //never turn back the car
  if(point.x >= prev.x && fresh(point.e())) headings.set(0);
  if(point.x <= prev.x && fresh(point.w())) headings.set(1);
  if(point.y <= prev.y && fresh(point.n())) headings.set(2);
  if(point.y >= prev.y && fresh(point.s())) headings.set(3);

  // Prefer a fresh legal heading. If all choices were exhausted, reverse
  // along an intact street instead of vanishing at the end of the road.
  if(headings.none()) {
    if(world.map.is_visible(point) && world.map.is_visible(prev) && point!=prev) {
      const auto from=world.map(point)->getTransportGroup();
      const auto to=world.map(prev)->getTransportGroup();
      if((from==GROUP_TRACK || from==GROUP_ROAD) && (to==GROUP_TRACK || to==GROUP_ROAD)) {
        next=prev; recentPositions.clear(); return;
      }
    }
    death_counter = 0;
    return;
  }

  //choose a random branch
  int choice = std::discrete_distribution({ // std::bitset has no iterator smh
    headings[0] ? 1. : 0.,
    headings[1] ? 1. : 0.,
    headings[2] ? 1. : 0.,
    headings[3] ? 1. : 0.
  })(BasicUrbg::get());

  //set the next destination
  switch(choice) {
  case 0: next = point.e(); break;
  case 1: next = point.w(); break;
  case 2: next = point.n(); break;
  case 3: next = point.s(); break;
  }
}


void
Vehicle::update(unsigned long real_time) {
  //get a new heading
  if(point == next)
    getNewHeadings();
  if(death_counter<=0) { delete this; return; }
  // check if it is time to make a step
  if(real_time > anim) { //move to dest
    drive();
    if (frameIt->frame < 0)
      anim = real_time + 50;
    else
      anim = real_time + speed;
  }
  //animate the sprite
  walk(real_time);
  //cars have limited lifespan
  if(death_counter <= 0)
    delete this;
}
