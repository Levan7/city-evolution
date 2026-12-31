// SPDX-License-Identifier: GPL-2.0-or-later
#include "civic_buildings.hpp"
#include "firestation.hpp"
#include "lincity/terrain.hpp"
#include "lincity/world.hpp"
#include "lincity-ng/Mps.hpp"
#include <algorithm>
#include <stdexcept>
#include "lincity/resources.hpp"
#include "util/xmlutil.hpp"
#include <libxml++/parsers/textreader.h>
#include <libxml/xmlwriter.h>
CivicBuildingGroup policeGroup("Police station",63,2,8000),glassOfficeGroup("Cyan glass offices",67,3,85000),bronzeOfficeGroup("Charcoal / bronze offices",68,3,85000),decoOfficeGroup("Art Deco offices",69,3,85000);
ResidenceConstructionGroup ivoryTowerGroup("Ivory / blue apartments","Ivory / blue apartments",true,64,3,cyan(24),0,1000,50,60000,MAX_TECH_LEVEL*60/100,0),brickTowerGroup("Red brick apartments","Red brick apartments",true,65,3,cyan(24),0,1000,50,60000,MAX_TECH_LEVEL*60/100,0),sandTowerGroup("Sand / green apartments","Sand / green apartments",true,66,3,cyan(24),0,1000,50,60000,MAX_TECH_LEVEL*60/100,0);
CivicBuildingGroup::CivicBuildingGroup(const std::string& name,int group,int size,int cost):ConstructionGroup(name,name,group!=GROUP_POLICE,group,size,blue(24),0,1000,50,cost,group==GROUP_POLICE?MAX_TECH_LEVEL/200:MAX_TECH_LEVEL*60/100,0){
 commodityRuleCount[STUFF_LABOR]={2000,true,false};commodityRuleCount[STUFF_GOODS]={4000,group==63,group!=63};commodityRuleCount[STUFF_WASTE]={1000,false,true};
 if(group!=63){commodityRuleCount[STUFF_LOVOLT]={2000,true,false};commodityRuleCount[STUFF_WATER]={2000,true,false};}
}
Construction* CivicBuildingGroup::createConstruction(World& w){return new CivicBuilding(w,this);}
CivicBuilding::CivicBuilding(World& w,ConstructionGroup* g):Construction(w){constructionGroup=g;initialize_commodities();
 const bool police = g->group==GROUP_POLICE;
 commodityMaxCons[STUFF_LABOR]=(police?4:20)*NUMOF_DAYS_IN_MONTH;
 if(police) commodityMaxCons[STUFF_GOODS]=NUMOF_DAYS_IN_MONTH;
 else {
   commodityMaxCons[STUFF_LOVOLT]=20*NUMOF_DAYS_IN_MONTH;
   commodityMaxCons[STUFF_WATER]=4*NUMOF_DAYS_IN_MONTH;
   commodityMaxProd[STUFF_GOODS]=48*NUMOF_DAYS_IN_MONTH;
 }
 commodityMaxProd[STUFF_WASTE]=NUMOF_DAYS_IN_MONTH;
}
void CivicBuilding::update(){
 if(constructionGroup->group==63){world.expense(world.civic.cost(CivicServices::POLICE,4, world.total_time, point.x + point.y),world.stats.expenses.police);if(world.civic.funded(CivicServices::POLICE,world.total_time,point.x+point.y)&&commodityCount[STUFF_LABOR]>=4&&commodityCount[STUFF_GOODS]>=1&&commodityCount[STUFF_WASTE]<1000){consumeStuff(STUFF_LABOR,4);consumeStuff(STUFF_GOODS,1);produceStuff(STUFF_WASTE,1);}}
 else if(commodityCount[STUFF_LABOR]>=20&&commodityCount[STUFF_LOVOLT]>=20&&commodityCount[STUFF_WATER]>=4&&commodityCount[STUFF_GOODS]<3950&&commodityCount[STUFF_WASTE]<1000){consumeStuff(STUFF_LABOR,20);consumeStuff(STUFF_LOVOLT,20);consumeStuff(STUFF_WATER,4);produceStuff(STUFF_GOODS,20+20*world.civic.education/1000+4*development);produceStuff(STUFF_WASTE,1);}
 if(world.total_time%NUMOF_DAYS_IN_MONTH==NUMOF_DAYS_IN_MONTH-1)reset_prod_counters();
}
void CivicBuilding::report(Mps& m,bool production)const{m.add_s(constructionGroup->name);if(constructionGroup->group==63){m.add_s("4 labor + 1 goods/day; $4/day");int out=0;for(auto& u:world.civic.units)if(u.home==point.y*world.map.len()+point.x)++out;m.add_sfp("Crews responding",out);}else m.add_s(std::string("Goods L")+std::to_string(1+development)+"  Land "+std::to_string(world.evolution.valueAt(point)));list_commodities(m,production);}


// The hall is one persistent site with two historically appropriate models.
// Keeping its group and footprint stable also keeps saved incidents valid.
CastleConstructionGroup draculaCastleGroup;
CastleConstructionGroup::CastleConstructionGroup()
  : ConstructionGroup("Dracula's Castle","Dracula's castles",true,GROUP_DRACULA_CASTLE,
      Terrain::castleSize,blue(24),0,600,0,6000,0,0) {}
bool CastleConstructionGroup::can_build(const World& w,Message::ptr& message) const {
  if(w.map.is_visible(w.map.castle) || w.stats.groupCount[group]) {
    message=CityRequirementMessage::create("Only one Dracula castle may exist in a city.");
    return false;
  }
  return ConstructionGroup::can_build(w,message);
}
Construction* CastleConstructionGroup::createConstruction(World& w) {
  return new DraculaCastle(w);
}
DraculaCastle::DraculaCastle(World& w):Construction(w) {
  constructionGroup=&draculaCastleGroup;
  flags|=FLAG_NEVER_EVACUATE;
  initialize_commodities();
}
void DraculaCastle::place(MapPoint p) {
  if(world.stats.groupCount[GROUP_DRACULA_CASTLE] ||
      (world.map.is_visible(world.map.castle) && world.map.castle!=p))
    throw std::runtime_error("Only one Dracula castle may exist in a city.");
  Construction::place(p);
  world.map.castle=p;
}
void DraculaCastle::detach() {
  if(world.map.castle==point) {
    world.map.castle={-1,-1};
    world.map.castleVisit={-1,-1};
  }
  Construction::detach();
}
void DraculaCastle::report(Mps& m,bool) const {
  m.add_s("Dracula's Castle");
  m.add_s("Private estate: no municipal upkeep");
  m.add_s("Historic tourism attraction");
  m.add_sd("Visitor demand contribution",4);
  m.add_s("Night-time legends and mysterious visitors");
}

CivicLandmarkGroup cityHallGroup("City hall", GROUP_CITY_HALL, 15000, 0);
CivicLandmarkGroup parliamentGroup("Parliament", GROUP_PARLIAMENT, 65000, MAX_TECH_LEVEL*60/100);

CivicLandmarkGroup::CivicLandmarkGroup(const std::string& name, int group, int cost, int tech)
  : ConstructionGroup(name,name,true,group,4,blue(24),0,cost/10,20,cost,tech,0) {}

bool CivicLandmarkGroup::can_build(const World& w, Message::ptr& message) const {
  if(!ConstructionGroup::can_build(w,message)) return false;
  if(w.stats.groupCount[group]) {
    message = CityRequirementMessage::create("Only one of this civic landmark may be built in a city.");
    return false;
  }
  return true;
}

Construction* CivicLandmarkGroup::createConstruction(World& w) {
  return new CivicLandmark(w,this);
}

CivicLandmark::CivicLandmark(World& w, ConstructionGroup* g) : Construction(w) {
  constructionGroup=g;
  initialize_commodities();
  modern=w.tech_level>=MAX_TECH_LEVEL/4;
}

bool CivicLandmark::protesting() const {
  return !ruined && protestUntil > world.total_time &&
    !world.civic.burningAt(point.y*world.map.len()+point.x);
}

void CivicLandmark::update() {
  if(ruined) {
    if(world.civic.burningAt(point.y*world.map.len()+point.x)) return;
    // Once a crew extinguishes the fire or the fuel burns out, start the
    // restoration countdown. Keep the existing historical rules.
    if(!rebuildDays) rebuildDays=30;
    if(--rebuildDays==0) {
      ruined=false;
      if(unrestFire && world.tech_level>=MAX_TECH_LEVEL/4) modern=true;
      unrestFire=false; unrestRisk=0;
      world.evolution.headline(constructionGroup->name+" rebuilt after the fire.");
    }
    return;
  }
  // A rescued landmark retains its original architecture. Only a
  // destructive unrest fire permits modernization on reconstruction.
  // Never roll a new protest against a burning landmark. In particular,
  // an ordinary fire must not be relabelled as unrest during a later month.
  if(world.civic.burningAt(point.y*world.map.len()+point.x)) return;
  unrestFire=false;
  unrestRisk=0;
  if(world.total_time%NUMOF_DAYS_IN_MONTH != 0 || protesting() ||
     world.stats.population.housed_m.stat<=0) return;
  const int approval=world.evolution.approval;
  // Even satisfied cities occasionally hold peaceful demonstrations.
  const unsigned chance=approval<20?60:approval<40?35:approval<65?12:4;
  if(world.civic.random()%100 >= chance) return;
  protestUntil=world.total_time+20+static_cast<int>(world.civic.random()%21);
  world.evolution.headline("Citizens are demonstrating at "+constructionGroup->name+". Query it to read their demands.");
  // Peaceful demonstrations remain possible from the start; deliberate
  // ignition is introduced only when the player can unlock fire stations.
  if(world.tech_level < fireStationConstructionGroup.tech) return;
  const int protection=world.civic.policeProtection(world,point);
  unrestRisk=CivicServices::protestFireRisk(approval,protection);
  if(world.civic.random()%100 < unsigned(unrestRisk)) {
    if(world.civic.beginFire(world,*this)) {
      unrestFire=true;
      world.evolution.headline("Public unrest: "+constructionGroup->name+" is burning. Police protection "+
        std::to_string(protection)+"%.");
    }
  }
}

void CivicLandmark::torch() {
  const int id=point.y*world.map.len()+point.x;
  if(world.civic.forceBurn!=id) {
    world.civic.beginFire(world,*this);
    return;
  }
  if(!ruined) {
    ruined=true;
    protestUntil=0;
    rebuildDays=0;
    world.evolution.headline(constructionGroup->name+" ruined. Rebuilding starts once the fire is extinguished or burns out.");
  }
}

void CivicLandmark::animate(unsigned long) {
  const char* key=ruined?"FireWasteLand":
    constructionGroup->group==GROUP_PARLIAMENT?"ModernParliament":
    modern?"ModernCityHall":"GothicCityHall";
  const auto group=ResourceGroup::resMap.find(key);
  if(group!=ResourceGroup::resMap.end() && group->second &&
     !group->second->graphicsInfoVector.empty()) {
    frameIt->resourceGroup=group->second;
    frameIt->frame=ruined?static_cast<int>(group->second->graphicsInfoVector.size())-1:0;
  }
}

void CivicLandmark::report(Mps& m,bool) const {
  m.add_s(constructionGroup->group==GROUP_CITY_HALL ?
    (modern?"Modern city hall":"Gothic city hall"):"Parliament");
  m.add_sd("Public approval %",world.evolution.approval);
  const bool burning=world.civic.burningAt(point.y*world.map.len()+point.x);
  if(burning) m.add_s(ruined?"Ruined - fire still burning":"Fire - crews needed");
  else if(ruined) m.add_sd("Rebuilding: days left",rebuildDays?rebuildDays:30);
  else m.add_s(protesting()?"Public demonstration":"Public square is quiet");
  m.add_sd("Police protection %",world.civic.policeProtection(world,point));
  if(world.tech_level < fireStationConstructionGroup.tech && !burning && !ruined)
    m.add_s("Unrest fires unlock at 1% tech");
  m.add_s("Citizens' priorities:");
  const auto advice=world.evolution.advise(world);
  if(advice.empty()) m.add_s("Maintain city services");
  else for(size_t i=0;i<std::min<size_t>(3,advice.size());++i)
    m.add_s(advice[i].title);
}

void CivicLandmark::save(xmlTextWriterPtr writer) const {
  xmlTextWriterWriteElement(writer,(xmlStr)"landmark_ruined",xmlFormat<int>(ruined));
  xmlTextWriterWriteElement(writer,(xmlStr)"landmark_modern",xmlFormat<int>(modern));
  xmlTextWriterWriteElement(writer,(xmlStr)"landmark_unrest_fire",xmlFormat<int>(unrestFire));
  xmlTextWriterWriteElement(writer,(xmlStr)"landmark_protest_until",xmlFormat<int>(protestUntil));
  xmlTextWriterWriteElement(writer,(xmlStr)"landmark_rebuild_days",xmlFormat<int>(rebuildDays));
  Construction::save(writer);
}

bool CivicLandmark::loadMember(xmlpp::TextReader& reader,unsigned int version) {
  const auto name=reader.get_name();
  if(name=="landmark_ruined") ruined=xmlParse<int>(reader.read_inner_xml())!=0;
  else if(name=="landmark_modern") modern=xmlParse<int>(reader.read_inner_xml())!=0;
  else if(name=="landmark_unrest_fire") unrestFire=xmlParse<int>(reader.read_inner_xml())!=0;
  else if(name=="landmark_protest_until") protestUntil=std::max(0,xmlParse<int>(reader.read_inner_xml()));
  else if(name=="landmark_rebuild_days") rebuildDays=std::clamp(xmlParse<int>(reader.read_inner_xml()),0,30);
  else return Construction::loadMember(reader,version);
  return true;
}

CivicInstitutionGroup courthouseGroup("Courthouse", GROUP_COURTHOUSE, 18000, MAX_TECH_LEVEL*8/100);
CivicInstitutionGroup bankGroup("Municipal bank", GROUP_BANK, 30000, MAX_TECH_LEVEL*20/100);
CivicInstitutionGroup::CivicInstitutionGroup(const std::string& name,int group,int cost,int tech)
 : ConstructionGroup(name,name,true,group,3,blue(24),0,cost/10,20,cost,tech,0) {
  commodityRuleCount[STUFF_LABOR]={1000,true,false};
  commodityRuleCount[STUFF_GOODS]={500,true,false};
  commodityRuleCount[STUFF_WASTE]={500,false,true};
}
Construction* CivicInstitutionGroup::createConstruction(World& w){return new CivicInstitution(w,this);}
CivicInstitution::CivicInstitution(World& w,ConstructionGroup* g):Construction(w){
  constructionGroup=g;initialize_commodities();
  commodityMaxCons[STUFF_LABOR]=4*NUMOF_DAYS_IN_MONTH;
  commodityMaxCons[STUFF_GOODS]=NUMOF_DAYS_IN_MONTH;
  commodityMaxProd[STUFF_WASTE]=NUMOF_DAYS_IN_MONTH;
}
bool CivicInstitution::staffed() const {
  return !(flags&FLAG_EVACUATE) &&
    !world.civic.burningAt(point.y*world.map.len()+point.x) &&
    (commodityCount[STUFF_LABOR]>=4 && commodityCount[STUFF_GOODS]>=1 && commodityCount[STUFF_WASTE]<500);
}
void CivicInstitution::update(){
  if(staffed() && commodityCount[STUFF_WASTE]<500){
    consumeStuff(STUFF_LABOR,4);consumeStuff(STUFF_GOODS,1);produceStuff(STUFF_WASTE,1);
    if(constructionGroup->group==GROUP_COURTHOUSE)
      world.expense(3,world.stats.expenses.courts);
  }
  if(world.total_time%NUMOF_DAYS_IN_MONTH==NUMOF_DAYS_IN_MONTH-1)reset_prod_counters();
}
void CivicInstitution::report(Mps& m,bool production) const{
  m.add_s(constructionGroup->name);
  m.add_s(staffed()?"Staffed and supplied":"Needs labor and goods");
  if(constructionGroup->group==GROUP_COURTHOUSE){
    m.add_sd("City justice coverage %",world.civic.justiceCoverage);
    m.add_s("Reduces crime and improves order");
  }else{
    m.add_sd("Annual lending rate %",world.civic.bankRate);
    m.add_sd("City loan defaults %",world.civic.defaultRate);
    m.add_s("Budget: adjust lending rate");
  }
  list_commodities(m,production);
}
