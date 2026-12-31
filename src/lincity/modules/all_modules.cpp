/* ---------------------------------------------------------------------- *
 * src/lincity/modules/all_modules.cpp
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

#include "all_modules.hpp"

#include <map>                    // for map
#include <string>                 // for basic_string, operator<

#include "lincity/lintypes.hpp"     // for ConstructionGroup
#include "lincity/resources.hpp"  // for ResourceGroup

#include "river_industries.hpp"

void initializeModules() {
    ConstructionGroup::clearGroupMap();
    registerRiverIndustries(false);
    ConstructionGroup::addConstructionGroup(&deliveryHubConstructionGroup);
    for(auto* g : {&warehouseConstructionGroup, &techCampusConstructionGroup, &cafeConstructionGroup, &foodHallConstructionGroup}) ConstructionGroup::addConstructionGroup(g);
    ConstructionGroup::addConstructionGroup(&fireStationConstructionGroup);
    ConstructionGroup::addConstructionGroup(&healthCentreConstructionGroup);
    ConstructionGroup::addConstructionGroup(&cricketConstructionGroup);
    ConstructionGroup::addConstructionGroup(&footballConstructionGroup);
    for(auto* group : {&largeWarehouseConstructionGroup, &computerFactoryConstructionGroup,
                       &carFactoryConstructionGroup, &nuclearPowerConstructionGroup,
                       &airportConstructionGroup, &racingCircuitConstructionGroup, &amusementParkConstructionGroup, &cinemaGroup})
      ConstructionGroup::addConstructionGroup(group);
    ConstructionGroup::addConstructionGroup(&potteryConstructionGroup);
    ConstructionGroup::addConstructionGroup(&monumentConstructionGroup);
    ConstructionGroup::addConstructionGroup(&blacksmithConstructionGroup);
    ConstructionGroup::addConstructionGroup(&waterwellConstructionGroup);
    ConstructionGroup::addConstructionGroup(&communeConstructionGroup);
    ConstructionGroup::addConstructionGroup(&windmillConstructionGroup);
    ConstructionGroup::addConstructionGroup(&windpowerConstructionGroup);
    ConstructionGroup::addConstructionGroup(&coal_powerConstructionGroup);
    ConstructionGroup::addConstructionGroup(&solarPowerConstructionGroup);
    ConstructionGroup::addConstructionGroup(&substationConstructionGroup);
    ConstructionGroup::addConstructionGroup(&millConstructionGroup);
    ConstructionGroup::addConstructionGroup(&organic_farmConstructionGroup);
    ConstructionGroup::addConstructionGroup(&dachaGroup);
    ConstructionGroup::addConstructionGroup(&villaGroup);
    ConstructionGroup::addConstructionGroup(&luxuryHomeGroup);
    ConstructionGroup::addConstructionGroup(&residentialTowerGroup);
    ConstructionGroup::addConstructionGroup(&gothicHomeGroup);
    ConstructionGroup::addConstructionGroup(&cityHallGroup);
    ConstructionGroup::addConstructionGroup(&parliamentGroup);
    ConstructionGroup::addConstructionGroup(&draculaCastleGroup);
    ConstructionGroup::addConstructionGroup(&courthouseGroup);
    ConstructionGroup::addConstructionGroup(&bankGroup);
    ConstructionGroup::addConstructionGroup(&residenceLLConstructionGroup);
    ConstructionGroup::addConstructionGroup(&residenceMLConstructionGroup);
    ConstructionGroup::addConstructionGroup(&residenceHLConstructionGroup);
    ConstructionGroup::addConstructionGroup(&residenceLHConstructionGroup);
    ConstructionGroup::addConstructionGroup(&residenceMHConstructionGroup);
    ConstructionGroup::addConstructionGroup(&residenceHHConstructionGroup);
    ConstructionGroup::addConstructionGroup(&schoolConstructionGroup);
    ConstructionGroup::addConstructionGroup(&universityConstructionGroup);
    ConstructionGroup::addConstructionGroup(&trackConstructionGroup);
    ConstructionGroup::addConstructionGroup(&roadConstructionGroup);
    ConstructionGroup::addConstructionGroup(&railConstructionGroup);
    ConstructionGroup::addConstructionGroup(&trackbridgeConstructionGroup);
    ConstructionGroup::addConstructionGroup(&roadbridgeConstructionGroup);
    ConstructionGroup::addConstructionGroup(&railbridgeConstructionGroup);
    ConstructionGroup::addConstructionGroup(&powerlineConstructionGroup);
    ConstructionGroup::addConstructionGroup(&parklandConstructionGroup);
    ConstructionGroup::addConstructionGroup(&cityParkGroup);
    ConstructionGroup::addConstructionGroup(&parkpondConstructionGroup);
    ConstructionGroup::addConstructionGroup(&oremineConstructionGroup);
    ConstructionGroup::addConstructionGroup(&coalmineConstructionGroup);
    ConstructionGroup::addConstructionGroup(&tipConstructionGroup);
    ConstructionGroup::addConstructionGroup(&recycleConstructionGroup);
    ConstructionGroup::addConstructionGroup(&portConstructionGroup);
    ConstructionGroup::addConstructionGroup(&fireConstructionGroup);
    ConstructionGroup::addConstructionGroup(&industryLightConstructionGroup);
    ConstructionGroup::addConstructionGroup(&industryHeavyConstructionGroup);
    ConstructionGroup::addConstructionGroup(&marketConstructionGroup);
    ConstructionGroup::addConstructionGroup(&rocketPadConstructionGroup);
    ConstructionGroup::addConstructionGroup(&shantyConstructionGroup);


    for(auto* g : {&busStopGroup,&busTerminalGroup,&railStationGroup,&metroStationGroup,&elevatedStationGroup,&metroTrackGroup,&elevatedTrackGroup,&cableStationGroup,&cableTrackGroup}) ConstructionGroup::addConstructionGroup(g);
    ConstructionGroup::addConstructionGroup(&churchConstructionGroup);
    for(auto* g:{&policeGroup,&glassOfficeGroup,&bronzeOfficeGroup,&decoOfficeGroup})ConstructionGroup::addConstructionGroup(g);
    for(auto* g:{&ivoryTowerGroup,&brickTowerGroup,&sandTowerGroup})ConstructionGroup::addConstructionGroup(g);
    ConstructionGroup::clearResourcepMap();
    registerRiverIndustries(true);
    ConstructionGroup::addResourceID("DeliveryHub", &deliveryHubConstructionGroup);
    ConstructionGroup::addResourceID("PoliceStation",&policeGroup);
    ConstructionGroup::addResourceID("residential-ivory-blue",&ivoryTowerGroup);
    ConstructionGroup::addResourceID("residential-red-brick",&brickTowerGroup);
    ConstructionGroup::addResourceID("residential-sand-green",&sandTowerGroup);
    ConstructionGroup::addResourceID("office-cyan-glass",&glassOfficeGroup);
    ConstructionGroup::addResourceID("office-charcoal-bronze",&bronzeOfficeGroup);
    ConstructionGroup::addResourceID("office-art-deco",&decoOfficeGroup);
    ConstructionGroup::addResourceID("GeorgianChurch",&churchConstructionGroup);
    ResourceGroup::ensure("HorseTraffic"); ResourceGroup::resMap["HorseTraffic"]->is_vehicle=true;
    ResourceGroup::ensure("CommuneVariant1"); ResourceGroup::ensure("CommuneVariant2");
    for(const char* id:{"ResidentialLowLow","ResidentialMedLow","ResidentialHighLow","ResidentialLow","ResidentialMedHigh","ResidentialHighHigh"})ResourceGroup::ensure(std::string(id)+"Variant1");
    ConstructionGroup::addResourceID("TransitBusStop",&busStopGroup);
    ConstructionGroup::addResourceID("TransitBusTerminal",&busTerminalGroup);
    ConstructionGroup::addResourceID("TransitRail",&railStationGroup);
    ConstructionGroup::addResourceID("TransitMetro",&metroStationGroup);
    ConstructionGroup::addResourceID("TransitElevated",&elevatedStationGroup);
    ConstructionGroup::addResourceID("TransitTunnel",&metroTrackGroup);
    ConstructionGroup::addResourceID("TransitViaduct",&elevatedTrackGroup);
    ConstructionGroup::addResourceID("TransitCableStation",&cableStationGroup);
    ConstructionGroup::addResourceID("TransitCableLine",&cableTrackGroup);
    ConstructionGroup::addResourceID("EvolutionWarehouse", &warehouseConstructionGroup);
    ConstructionGroup::addResourceID("EvolutionTech", &techCampusConstructionGroup);
    ConstructionGroup::addResourceID("EvolutionCafe", &cafeConstructionGroup);
    ConstructionGroup::addResourceID("EvolutionFoodhall", &foodHallConstructionGroup);
    ConstructionGroup::addResourceID("Water", &waterConstructionGroup);
    ConstructionGroup::addResourceID("Green", &bareConstructionGroup);
    ConstructionGroup::addResourceID("Tree", &treeConstructionGroup);
    ConstructionGroup::addResourceID("Tree2", &tree2ConstructionGroup);
    ConstructionGroup::addResourceID("Tree3", &tree3ConstructionGroup);
    ConstructionGroup::addResourceID("Desert", &desertConstructionGroup);

    ConstructionGroup::addResourceID("Blacksmith", &blacksmithConstructionGroup);
    ConstructionGroup::addResourceID("FireStation", &fireStationConstructionGroup);
    ConstructionGroup::addResourceID("Health", &healthCentreConstructionGroup);
    ConstructionGroup::addResourceID("SportsCroud", &cricketConstructionGroup);
    ConstructionGroup::addResourceID("FootballStadium", &footballConstructionGroup);
    ConstructionGroup::addResourceID("LargeWarehouse", &largeWarehouseConstructionGroup);
    ConstructionGroup::addResourceID("ComputerFactory", &computerFactoryConstructionGroup);
    ConstructionGroup::addResourceID("CarFactory", &carFactoryConstructionGroup);
    ConstructionGroup::addResourceID("NuclearPower", &nuclearPowerConstructionGroup);
    ConstructionGroup::addResourceID("Airport", &airportConstructionGroup);
    ConstructionGroup::addResourceID("RacingCircuit", &racingCircuitConstructionGroup);
    ConstructionGroup::addResourceID("Cinema", &cinemaGroup);
    ConstructionGroup::addResourceID("AmusementPark", &amusementParkConstructionGroup);
    ConstructionGroup::addResourceID("Pottery", &potteryConstructionGroup);
    //ConstructionGroup::addResourceID("Monument", &monumentFinishedConstructionGroup);
    ConstructionGroup::addResourceID("MonumentConstruction", &monumentConstructionGroup);
    ResourceGroup::ensure("Monument");
    ConstructionGroup::addResourceID("Waterwell", &waterwellConstructionGroup);
    ConstructionGroup::addResourceID("Commune", &communeConstructionGroup);
    ConstructionGroup::addResourceID("WindMill", &windmillConstructionGroup);
    ConstructionGroup::addResourceID("WindMillHTech", &windpowerConstructionGroup);
    ResourceGroup::ensure("WindMillHTechRG");
    ResourceGroup::ensure("WindMillHTechG");
//  ConstructionGroup::addResourceID("WindMillHTechRG", &windpower_RG_ConstructionGroup);
//  ConstructionGroup::addResourceID("WindMillHTechG", &windpower_G_ConstructionGroup);
    ConstructionGroup::addResourceID("PowerCoalEmpty", &coal_powerConstructionGroup);
    ResourceGroup::ensure("PowerCoalLow");
    ResourceGroup::ensure("PowerCoalMed");
    ResourceGroup::ensure("PowerCoalFull");
    //ConstructionGroup::addResourceID("PowerCoalLow", &coal_power_low_ConstructionGroup);
    //ConstructionGroup::addResourceID("PowerCoalMed", &coal_power_med_ConstructionGroup);
    //ConstructionGroup::addResourceID("PowerCoalFull", &coal_power_full_ConstructionGroup);
    ConstructionGroup::addResourceID("PowerSolar", &solarPowerConstructionGroup);
    ResourceGroup::ensure("Substation");
    ConstructionGroup::addResourceID("SubstationOff", &substationConstructionGroup);
    //ConstructionGroup::addResourceID("Substation", &substation_RG_ConstructionGroup);
    ResourceGroup::ensure("SubstationOn");
    //ConstructionGroup::addResourceID("SubstationOn", &substation_G_ConstructionGroup);
    ConstructionGroup::addResourceID("Mill", &millConstructionGroup);
    ConstructionGroup::addResourceID("Farm", &organic_farmConstructionGroup);
    ConstructionGroup::addResourceID("GothicHome", &gothicHomeGroup);
    ConstructionGroup::addResourceID("GothicCityHall", &cityHallGroup);
    ResourceGroup::ensure("ModernCityHall");
    ConstructionGroup::addResourceID("ModernParliament", &parliamentGroup);
    ConstructionGroup::addResourceID("DraculaCastle", &draculaCastleGroup);
    ConstructionGroup::addResourceID("Courthouse", &courthouseGroup);
    ConstructionGroup::addResourceID("MunicipalBank", &bankGroup);
    ConstructionGroup::addResourceID("Dacha", &dachaGroup);
    ConstructionGroup::addResourceID("Villa", &villaGroup);
    ConstructionGroup::addResourceID("LuxuryHome", &luxuryHomeGroup);
    ConstructionGroup::addResourceID("ResidentialTower", &residentialTowerGroup);
    ConstructionGroup::addResourceID("ResidentialLowLow", &residenceLLConstructionGroup);
    ConstructionGroup::addResourceID("ResidentialMedLow", &residenceMLConstructionGroup);
    ConstructionGroup::addResourceID("ResidentialHighLow", &residenceHLConstructionGroup);
    ConstructionGroup::addResourceID("ResidentialLow", &residenceLHConstructionGroup);
    ConstructionGroup::addResourceID("ResidentialMedHigh", &residenceMHConstructionGroup);
    ConstructionGroup::addResourceID("ResidentialHighHigh", &residenceHHConstructionGroup);
    ConstructionGroup::addResourceID("School", &schoolConstructionGroup);
    ConstructionGroup::addResourceID("University", &universityConstructionGroup);
    ConstructionGroup::addResourceID("Track", &trackConstructionGroup);
    ConstructionGroup::addResourceID("Road", &roadConstructionGroup);
    ConstructionGroup::addResourceID("Rail", &railConstructionGroup);
    ConstructionGroup::addResourceID("TrackBridge", &trackbridgeConstructionGroup);
    ConstructionGroup::addResourceID("RoadBridge", &roadbridgeConstructionGroup);
    ConstructionGroup::addResourceID("RailBridge", &railbridgeConstructionGroup);
    ConstructionGroup::addResourceID("PowerLine", &powerlineConstructionGroup);
    ConstructionGroup::addResourceID("ParklandPlane", &parklandConstructionGroup);
    ConstructionGroup::addResourceID("CityPark", &cityParkGroup);
    ConstructionGroup::addResourceID("ParklandLake", &parkpondConstructionGroup);
    ConstructionGroup::addResourceID("OreMine", &oremineConstructionGroup);
    ConstructionGroup::addResourceID("CoalMine", &coalmineConstructionGroup);
    ResourceGroup::ensure("CoalMineLow");
    ResourceGroup::ensure("CoalMineMed");
    ResourceGroup::ensure("CoalMineFull");
    //ConstructionGroup::addResourceID("CoalMineLow", &coalmine_L_ConstructionGroup);
    //ConstructionGroup::addResourceID("CoalMineMed", &coalmine_M_ConstructionGroup);
    //ConstructionGroup::addResourceID("CoalMineFull", &coalmine_H_ConstructionGroup);
    ConstructionGroup::addResourceID("Tip", &tipConstructionGroup);
    ConstructionGroup::addResourceID("Recycle", &recycleConstructionGroup);
    ConstructionGroup::addResourceID("Harbor", &portConstructionGroup);
    ConstructionGroup::addResourceID("Fire", &fireConstructionGroup);
    ResourceGroup::ensure("FireWasteLand");
    //ConstructionGroup::addResourceID("FireWasteLand", &fireWasteLandConstructionGroup);
    ConstructionGroup::addResourceID("IndustryLight", &industryLightConstructionGroup);
    ResourceGroup::ensure("IndustryLightQ");
    ResourceGroup::ensure("IndustryLightL");
    ResourceGroup::ensure("IndustryLightM");
    ResourceGroup::ensure("IndustryLightH");
    //ConstructionGroup::addResourceID("IndustryLightQ", &industryLight_Q_ConstructionGroup);
    //ConstructionGroup::addResourceID("IndustryLightL", &industryLight_L_ConstructionGroup);
    //ConstructionGroup::addResourceID("IndustryLightM", &industryLight_M_ConstructionGroup);
    //ConstructionGroup::addResourceID("IndustryLightH", &industryLight_H_ConstructionGroup);
    ConstructionGroup::addResourceID("IndustryHigh", &industryHeavyConstructionGroup);
    ResourceGroup::ensure("IndustryHighL");
    ResourceGroup::ensure("IndustryHighM");
    ResourceGroup::ensure("IndustryHighH");
    //ConstructionGroup::addResourceID("IndustryHighL", &industryHeavy_L_ConstructionGroup);
    //ConstructionGroup::addResourceID("IndustryHighM", &industryHeavy_M_ConstructionGroup);
    //ConstructionGroup::addResourceID("IndustryHighH", &industryHeavy_H_ConstructionGroup);
    ConstructionGroup::addResourceID("MarketEmpty", &marketConstructionGroup);
    ResourceGroup::ensure("MarketLow");
    ResourceGroup::ensure("MarketMed");
    ResourceGroup::ensure("MarketFull");
    //ConstructionGroup::addResourceID("MarketLow", &market_low_ConstructionGroup);
    //ConstructionGroup::addResourceID("MarketMed", &market_med_ConstructionGroup);
    //ConstructionGroup::addResourceID("MarketFull", &market_full_ConstructionGroup);
    ConstructionGroup::addResourceID("Rocket", &rocketPadConstructionGroup);
    ConstructionGroup::addResourceID("Shanty", &shantyConstructionGroup);

    //resources for extra sprites
    ResourceGroup::ensure("ChildOnSwing"); //used at School
    ResourceGroup::ensure("BlackSmoke");   //used at Coalpower Station
    ResourceGroup::ensure("GraySmoke");    //used at light Industry

    //resources for vehicles
    ResourceGroup::ensure("Bluecar");
    ResourceGroup::resMap["Bluecar"]->is_vehicle = true;


}
