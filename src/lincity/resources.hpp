/* ---------------------------------------------------------------------- *
 * src/lincity/resources.hpp
 * This file is part of Lincity-NG.
 *
 * Copyright (C) 2022-2024 David Bears <dbear4q@gmail.com>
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

#ifndef __LINCITY_RESOURCES_HPP__
#define __LINCITY_RESOURCES_HPP__

#include <array>
#include <iostream>
#include <map>
#include <memory>
#include <SDL3_mixer/SDL_mixer.h>  // for MIX_Audio
#include <SDL3/SDL.h>       // for SDL_Surface
#include <string>           // for string
#include <vector>           // for vector

#include "gui/Texture.hpp"  // for Texture

enum class SnowMaterial { None, Ground, Trees, Paving, Water, Farm, Roof };

struct TileSprite {
    std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)> image{nullptr, SDL_DestroySurface};
    std::unique_ptr<Texture> texture;
    std::string snowSource; // Decode only when a visible sprite first needs snow.
    SnowMaterial snowMaterial = SnowMaterial::None;
    std::unique_ptr<Texture> snowTexture;
    // Only grass and tree sprites populate these. Summer uses the source.
    std::array<std::unique_ptr<Texture>,4> foliage;
};

struct GraphicsInfo {
    std::string nightKey;
    std::shared_ptr<TileSprite> sprite;
    int x = 0, y = 0;
};

//all instances are added to resMap
class ResourceGroup {
public:

    static ResourceGroup& ensure(const std::string& tag);

private:
    ResourceGroup(const std::string &tag)
    {
        graphicsInfoVector.clear();
        chunks.clear();
        resourceID = tag;
        images_loaded = false;
        sounds_loaded = false;
        is_vehicle = false;
        //std::cout << "new resourceGroup: " << tag << std::endl;
        if (resMap.count(tag))
        {   std::cout << "rejecting " << tag << " as another ResourceGroup"<< std::endl;}
        else
        {   resMap[tag] = this;}
    }
public:
    ~ResourceGroup()
    {
        if ( resMap.count(resourceID))
        {
            resMap.erase(resourceID);
            //std::cout << "sayonara: " << resourceID << std::endl;
        }
        else
        {   std::cout << "error: unreachable resourceGroup: " << resourceID << std::endl;}
    }
    std::string resourceID;
    bool images_loaded;
    bool sounds_loaded;
    bool is_vehicle; //vehicles are always rendered on upper left tile
    std::vector<MIX_Audio *> chunks;
    std::vector<GraphicsInfo> graphicsInfoVector;
    static std::map<std::string, ResourceGroup*> resMap;
};

struct ExtraFrame{
    ExtraFrame(void){
        move_x = 0;
        move_y = 0;
        frame = 0;
        resourceGroup = 0;
    }

    int move_x; // >0 moves frame to the right
    int move_y; // >0 moves frame downwards
    int frame; //frame >= 0 will be rendered as overlay
    ResourceGroup *resourceGroup; //overlay frame is choosen from its GraphicsInfoVector
};

#endif  // __LINCITY_RESOURCES_HPP__
