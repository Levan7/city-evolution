// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "residence.hpp"
class CivicBuildingGroup:public ConstructionGroup {
public:CivicBuildingGroup(const std::string&,int group,int size,int cost);Construction* createConstruction(World&)override;
};
// Civic landmarks are intentionally not economic producers or service providers.
class CivicLandmarkGroup : public ConstructionGroup {
public:
  CivicLandmarkGroup(const std::string&, int group, int cost, int tech);
  using ConstructionGroup::can_build;
  bool can_build(const World&, Message::ptr&) const override;
  Construction* createConstruction(World&) override;
};
extern CivicLandmarkGroup cityHallGroup, parliamentGroup;

// A privately maintained historic attraction. Unlike City Hall, it has
// no municipal payroll, operating costs, unrest or service responsibilities.
class CastleConstructionGroup : public ConstructionGroup {
public:
  CastleConstructionGroup();
  using ConstructionGroup::can_build;
  bool can_build(const World&, Message::ptr&) const override;
  Construction* createConstruction(World&) override;
};
extern CastleConstructionGroup draculaCastleGroup;
class DraculaCastle : public Construction {
public:
  explicit DraculaCastle(World&);
  void place(MapPoint) override;
  void detach() override;
  void update() override {}
  void report(Mps&,bool) const override;
  void torch() override {} // fictional, privately protected landmark
};

class CivicLandmark : public Construction {
public:
  CivicLandmark(World&, ConstructionGroup*);
  void update() override;
  void animate(unsigned long) override;
  void report(Mps&,bool) const override;
  void torch() override;
  bool protesting() const;
  bool ruined = false;
  bool modern = false;
  bool unrestFire = false;
  int unrestRisk = 0;
  int protestUntil = 0;
  int rebuildDays = 0;
  void save(xmlTextWriterPtr) const override;
protected:
  bool loadMember(xmlpp::TextReader&, unsigned int) override;
};

class CivicInstitutionGroup : public ConstructionGroup {
public:
  CivicInstitutionGroup(const std::string&, int group, int cost, int tech);
  Construction* createConstruction(World&) override;
};
class CivicInstitution : public Construction {
public:
  CivicInstitution(World&, ConstructionGroup*);
  void update() override;
  void report(Mps&,bool) const override;
  bool staffed() const;
};
extern CivicInstitutionGroup courthouseGroup, bankGroup;

extern CivicBuildingGroup policeGroup,glassOfficeGroup,bronzeOfficeGroup,decoOfficeGroup;
extern ResidenceConstructionGroup ivoryTowerGroup,brickTowerGroup,sandTowerGroup;
class CivicBuilding:public Construction {
public: CivicBuilding(World&,ConstructionGroup*);void update()override;void report(Mps&,bool)const override;
};
