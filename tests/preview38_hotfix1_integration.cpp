// SPDX-License-Identifier: GPL-2.0-or-later
#include "lincity/init_game.hpp"
#include "lincity/modules/all_modules.hpp"
#include "lincity/world.hpp"
#include "lincity/world_setup.hpp"

#include <algorithm>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

static void require(bool ok, const char* message) {
    if(!ok) throw std::runtime_error(message);
}

static void inspect(const World& world, int side, double cap) {
    int wet=0, largestSquare=0;
    std::vector<int> dry(side*side);
    std::vector<bool> seen(side*side);
    for(int y=1;y<side-1;++y) for(int x=1;x<side-1;++x) {
        MapPoint p(x,y);
        const auto index=y*side+x;
        const auto* tile=world.map(p);
        if(!tile->is_water()) {
            dry[index]=1+std::min({dry[index-1],dry[index-side],dry[index-side-1]});
            largestSquare=std::max(largestSquare,dry[index]);
            continue;
        }
        ++wet;
        require(tile->is_river(),"Unexpected random wetland water tile");
        if(seen[index]) continue;
        std::deque<MapPoint> pending{p};
        seen[index]=true;
        int count=0;
        while(!pending.empty()) {
            auto v=pending.front(); pending.pop_front(); ++count;
            for(auto q:{v.n(),v.s(),v.e(),v.w()}) {
                if(!world.map.is_visible(q)||seen[q.y*side+q.x]||!world.map(q)->is_water()) continue;
                seen[q.y*side+q.x]=true; pending.push_back(q);
            }
        }
        require(count>=12,"Isolated tiny surface-water component");
    }
    require(wet<=cap*(side-2)*(side-2),"Excessive surface-water coverage");
    // Scale the minimum construction area for small maps.
    const int minimumSquare = side < 100 ? 12 : 18;
    require(largestSquare>=minimumSquare,
        "Missing useful contiguous building land");
    if(side>=150) for(int x=1;x<side-1;++x)
        require(world.map(MapPoint(x,side-3))->is_river(),"Coast must remain navigable");
    std::cout<<"Map "<<side<<": water "<<100.*wet/((side-2)*(side-2))
             <<"%, dry square "<<largestSquare<<" tiles wide\n";
}

int main() {
    try {
        initializeModules();
        require(WorldSetup::coastFraction(100)==0 &&
            WorldSetup::coastFraction(150)<WorldSetup::coastFraction(200) &&
            WorldSetup::coastFraction(200)<WorldSetup::coastFraction(300) &&
            WorldSetup::coastFraction(300)<WorldSetup::coastFraction(400),
            "Coast fraction must increase gradually with size");
        for(const auto& preset:WorldSetup::sizes) {
            const int side=preset.side;
            const double cap=side<=150?.15:side==200?.18:side==300?.23:.27;
            for(int climate=0;climate<5;++climate) {
                city_settings settings;
                auto world=create_new_city(&settings,side,climate==0||climate==4,climate);
                inspect(*world,side,cap);
            }
        }
        for(int i=0;i<5;++i) {
            city_settings settings;
            settings.with_village=true;
            auto world=create_new_city(&settings,150,i==0||i==4,i);
            inspect(*world,150,.15);
        }
        auto world=new_barren_city(50);
        inspect(*world,50,0);
        const MapPoint pond(10,10);
        world->floodArea(pond);
        require(world->map(pond)->is_water(),"Player-made water must remain available");
        const auto path=std::filesystem::current_path()/"hf38-water-save.gz";
        world->save(path);
        auto loaded=World::load(path);
        std::filesystem::remove(path);
        require(loaded->map(pond)->is_water(),"Saved water must not disappear automatically");
        loaded->bulldozeArea(pond);
        require(!loaded->map(pond)->is_water(),"Existing unwanted water can be cleared");
        std::cout<<"PASS terrain ratios, buildable land, coasts, villages and saved water\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';
        return 1;
    }
}
