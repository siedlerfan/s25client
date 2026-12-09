// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "GameCommand.h"
#include "GamePlayer.h"
#include "NodalObjectTypes.h"
#include "ai/AIResource.h"
#include "factories/GameCommandFactory.h"
#include "gameTypes/ChatDestination.h"
#include "gameTypes/Direction.h"
#include "helpers/OptionalEnum.h"
#include "world/GameWorldBase.h"
#include <memory>
#include <vector>

class nobHQ;
class nobShipYard;
class RoadSegment;
class noBuilding;
class noBuildingSite;
class noFlag;
class noRoadNode;
class noShip;
class nobBaseWarehouse;
class nobHarborBuilding;
class nobMilitary;
class nobUsual;
struct Inventory;
class GameMessage_Chat;

class AIInterface : public GameCommandFactory
{
public:
    AIInterface(const GameWorldBase& gwb, std::vector<gc::GameCommandPtr>& gcs, unsigned char playerID);
    ~AIInterface();

    unsigned char getPlayerId() const { return playerID_; }
    unsigned getNumPlayers() const { return gwb.getNumPlayers(); }
    const std::vector<HarborId>& getUsableHarbors() const { return usableHarbors_; }

    bool isDefeated() const { return player_.isDefeated(); }
    /// Return the resource buried on a given spot (gold, coal, iron ore, granite (sub), fish, nothing)
    AISubSurfaceResource getSubsurfaceResource(MapPoint pt) const;
    /// Return the resource on top on a given spot (wood, stones, nothing)
    AISurfaceResource getSurfaceResource(MapPoint pt) const;
    /// Calculate the surface resource value on a given spot (wood/ stones/ farmland)
    /// when given a direction and lastvalue the calculation will be much faster O(n) vs O(n^2)
    int calcResourceValue(MapPoint pt, AIResource res, helpers::OptionalEnum<Direction> direction = std::nullopt,
                          int lastval = 0xffff) const;
    /// Calculate the resource value for a given point
    int getResourceRating(MapPoint pt, AIResource res) const;
    /// Check whether the given mine resource can be produced on otherwise empty mineable mountain.
    bool isMineResourceWorkEverywhere(AIResource res) const;
    /// Test whether a given point is part of the border or not
    bool isBorder(const MapPoint pt) const
    {
        return gwb.getNode(pt).boundary_stones[BorderStonePos::OnPoint] == (playerID_ + 1);
    }
    /// Test whether a given point is part of own territory
    bool isOwnTerritory(const MapPoint pt) const { return gwb.getNode(pt).owner == (playerID_ + 1); }

    bool isRoad(const MapPoint pt, Direction dir) { return gwb.getPointRoad(pt, dir) != PointRoad::None; }
    /// Test whether there is a object of a certain type on a spot
    bool isObjectTypeOnNode(const MapPoint pt, NodalObjectType objectType) const
    {
        return gwb.getNO(pt)->getType() == objectType;
    }
    /// Test whether there is specific building on a spot
    bool isBuildingOnNode(const MapPoint pt, BuildingType bld) const
    {
        const noBase* no = gwb.getNO(pt);
        const NodalObjectType noType = no->getType();
        return (noType == NodalObjectType::Building || noType == NodalObjectType::Buildingsite)
               && (static_cast<const noBaseBuilding*>(no)->getBuildingType() == bld);
    }
    /// Test whether the ai player can see a point
    bool isVisible(const MapPoint pt) const
    {
        return gwb.calcVisiblityWithAllies(pt, playerID_) == Visibility::Visible;
    }
    /// Return true when the building quality at the 2nd point is lower than the bq on the first point
    bool calcBQSumDifference(MapPoint pt1, MapPoint pt2) const;
    /// Return building quality on a given spot
    BuildingQuality getBuildingQuality(MapPoint pt) const;
    BuildingQuality getBuildingQualityAnyOwner(MapPoint pt) const;
    /// Tries to find a free path for a road and return length and the route
    bool findFreePathForNewRoad(MapPoint start, MapPoint target, std::vector<Direction>* route = nullptr,
                                unsigned* length = nullptr) const;
    /// Tries to find a route from start to target, returning length of that route if it exists
    bool findPathOnRoads(const noRoadNode& start, const noRoadNode& target, unsigned* length = nullptr) const;
    /// Checks if it is allowed to build catapults
    bool canBuildCatapult() const { return player_.canBuildCatapult(); }
    /// checks if the player is allowed to build the building type (lua maybe later addon?)
    bool canBuildBuildingtype(BuildingType bt) const { return player_.isBuildingEnabled(bt); }
    /// Test whether a player is attackable or not (alliances, etc)
    bool isPlayerAttackable(unsigned char playerID) const { return player_.isAttackable(playerID); }
    /// player.findWarehouse
    template<class T_IsWarehouseGood>
    nobBaseWarehouse* findWarehouse(const noRoadNode& start, const T_IsWarehouseGood& isWarehouseGood, bool to_wh,
                                    bool use_boat_roads, unsigned* length = nullptr,
                                    const RoadSegment* forbidden = nullptr) const
    {
        return player_.findWarehouse(start, isWarehouseGood, to_wh, use_boat_roads, length, forbidden);
    }
    /// Return the headquarter of the player (or null if destroyed)
    const nobHQ* getHeadquarter() const;
    /// Return reference to the list of building sites
    const std::list<noBuildingSite*>& getBuildingSites() const
    {
        return player_.getBuildingRegister().getBuildingSites();
    }
    const std::list<noBuildingSite*>& getPlayerBuildingSites(unsigned playerId) const
    {
        return gwb.getPlayer(playerId).getBuildingRegister().getBuildingSites();
    }
    /// Return a list to buildings of a given type
    const std::list<nobUsual*>& getBuildings(const BuildingType type) const
    {
        return player_.getBuildingRegister().getBuildings(type);
    }
    const std::list<nobUsual*>& getPlayerBuildings(const BuildingType type, unsigned playerId) const
    {
        return gwb.getPlayer(playerId).getBuildingRegister().getBuildings(type);
    }
    // Return a list containing all military buildings
    const std::list<nobMilitary*>& getMilitaryBuildings() const
    {
        return player_.getBuildingRegister().getMilitaryBuildings();
    }
    /// Return a list containing all harbors
    const std::list<nobHarborBuilding*>& getHarbors() const { return player_.getBuildingRegister().getHarbors(); }
    /// Return a list containing all storehouses and harbors and the hq
    const std::list<nobBaseWarehouse*>& getStorehouses() const
    {
        return player_.getBuildingRegister().getStorehouses();
    }

    /// Check if there is a building of the given type in a radius of at most maxDistance
    bool isBuildingNearby(BuildingType bldType, MapPoint pt, unsigned maxDistance) const;
    /// Check if there is a (useful) harbor spot in at most the given distance. onlyEmpty=True -> No harbor building
    /// there yet
    bool isHarborPosClose(MapPoint pt, unsigned maxDistance, bool onlyEmpty = false) const;

    /// Return the inventory of the AI player
    const Inventory& getInventory() const { return player_.getInventory(); }
    /// Return the number of ships
    unsigned getNumShips() const { return player_.getNumShips(); }
    /// Return the list of ships
    const std::vector<noShip*>& getShips() const { return player_.getShips(); }
    /// Return the ID of a given ship
    unsigned getShipID(const noShip& ship) const { return player_.getShipID(ship); }
    /// Test whether there is a possibility to start a expedition in a given direction from a given position, assuming a
    /// given starting harbor
    bool isExplorationDirectionPossible(MapPoint pt, const nobHarborBuilding* originHarbor,
                                        ShipDirection direction) const;
    /// Test whether there is a possibility to start a expedition in a given direction from a given position, assuming a
    /// given starting harbor
    bool isExplorationDirectionPossible(MapPoint pt, HarborId originHarborID, ShipDirection direction) const;
    Nation getNation() const { return player_.nation; }

    bool SetCoinsAllowed(const nobMilitary* building, bool enabled);
    using GameCommandFactory::SetCoinsAllowed;

    bool StartStopExpedition(const nobHarborBuilding* hb, bool start);
    using GameCommandFactory::StartStopExpedition;

    bool foundColony(const noShip& ship) { return foundColony(getShipID(ship)); }
    using GameCommandFactory::foundColony;

    bool travelToNextSpot(ShipDirection direction, const noShip& ship)
    {
        return travelToNextSpot(direction, getShipID(ship));
    }
    using GameCommandFactory::travelToNextSpot;

    bool CancelExpedition(const noShip& ship) { return CancelExpedition(getShipID(ship)); }
    using GameCommandFactory::CancelExpedition;

    bool SetShipYardMode(const nobShipYard* shipyard, bool buildShips);
    using GameCommandFactory::SetShipYardMode;

    bool DestroyBuilding(const noBuilding* building);
    using GameCommandFactory::DestroyBuilding;

    bool DestroyFlag(const noFlag* flag);
    using GameCommandFactory::DestroyFlag;

    bool CallSpecialist(const noFlag* flag, Job job);
    using GameCommandFactory::CallSpecialist;

    using GameCommandFactory::SendSoldiersHome;
    using GameCommandFactory::OrderNewSoldiers;

    /// Sends a chat messsage to all players
    void chat(const std::string& message, ChatDestination destination = ChatDestination::All);

    std::vector<std::unique_ptr<GameMessage_Chat>> fetchChatMessages();

    /// Pointer to GameWorld, containing all information about the world
    const GameWorldBase& gwb;

private:
    bool addGC(gc::GameCommandPtr gc) override
    {
        gcs.push_back(gc);
        return true;
    }

    /// Pointer to this player, containing all information about his economy, buildings, etc.
    const GamePlayer& player_;
    /// Pointer to the game commands queue, to send commands to the game
    std::vector<gc::GameCommandPtr>& gcs;
    std::vector<std::unique_ptr<GameMessage_Chat>> pendingChatMsgs_;
    /// ID of AI player
    const unsigned char playerID_;
    /// Harbor ids which have at least one other harbor at the same sea
    std::vector<HarborId> usableHarbors_;
};
```[cite: 6]

---

### 2. `AIInterface.cpp`

```cpp
// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "AIInterface.h"
#include "GameCommands.h"
#include "buildings/noBuilding.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobHQ.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobShipYard.h"
#include "gameData/TerrainDesc.h"
#include "gameTypes/MineResourceBehavior.h"
#include "helpers/IdRange.h"
#include "helpers/containerUtils.h"
#include "network/GameMessage_Chat.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noTree.h"
#include "pathfinding/FreePathFinder.h"
#include "pathfinding/PathConditionRoad.h"
#include "pathfinding/RoadPathFinder.h"
#include <limits>
#include <numeric>

class noRoadNode;

namespace {
/// Param for road-build pathfinding
struct Param_RoadPath
{
    /// Boat or normal road
    bool boat_road;
};

bool isPointOKRoadPath(const GameWorldBase& gwb, const MapPoint pt, const Direction, const void* param)
{
    const auto* prp = static_cast<const Param_RoadPath*>(param);
    return makePathConditionRoad(gwb, prp->boat_road).isNodeOk(pt);
}

/// Condition for comfort road construction with a possible flag every 2 steps
bool isPointOKRoadPathEvenStep(const GameWorldBase& gwb, const MapPoint pt, const Direction dir, const void* param)
{
    if(!isPointOKRoadPath(gwb, pt, dir, param))
        return false;
    const auto* prp = static_cast<const Param_RoadPath*>(param);
    return prp->boat_road || gwb.getBQ(pt, gwb.getNode(pt).owner - 1) != BuildingQuality::Nothing;
}

int getS4LikeMineResourceRating(const Resource resource, const unsigned defaultRating)
{
    if(resource.getAmount() == 0u)
        return 0;

    return std::max(1u, std::min(static_cast<unsigned>(resource.getAmount()), defaultRating));
}
} // namespace

AIInterface::AIInterface(const GameWorldBase& gwb, std::vector<gc::GameCommandPtr>& gcs, unsigned char playerID)
    : gwb(gwb), player_(gwb.getPlayer(playerID)), gcs(gcs), playerID_(playerID)
{
    for(const auto curHarborId : helpers::idRange<HarborId>(gwb.getNumHarborPoints()))
    {
        bool hasOtherHarbor = false;
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            const SeaId seaId = gwb.getSeaId(curHarborId, dir);
            if(!seaId)
                continue;

            for(const auto otherHarborId : helpers::idRangeAfter(curHarborId, gwb.getNumHarborPoints()))
            {
                if(gwb.isHarborAtSea(otherHarborId, seaId))
                {
                    hasOtherHarbor = true;
                    break;
                }
            }
            if(hasOtherHarbor)
                usableHarbors_.push_back(curHarborId);
        }
    }
}

AIInterface::~AIInterface() = default;

AISubSurfaceResource AIInterface::getSubsurfaceResource(const MapPoint pt) const
{
    const Resource subres = gwb.getNode(pt).resources;
    if(subres.getAmount() == 0u)
        return AISubSurfaceResource::Nothing;
    switch(subres.getType())
    {
        case ResourceType::Iron: return AISubSurfaceResource::Ironore;
        case ResourceType::Gold: return AISubSurfaceResource::Gold;
        case ResourceType::Coal: return AISubSurfaceResource::Coal;
        case ResourceType::Granite: return AISubSurfaceResource::Granite;
        case ResourceType::Fish: return AISubSurfaceResource::Fish;
        case ResourceType::Nothing:
        case ResourceType::Water: break;
    }
    return AISubSurfaceResource::Nothing;
}

AISurfaceResource AIInterface::getSurfaceResource(const MapPoint pt) const
{
    const auto& node = gwb.getNode(pt);
    NodalObjectType no = node.obj ? node.obj->getType() : NodalObjectType::Nothing;
    DescIdx<TerrainDesc> t1 = node.t1;
    // valid terrain?
    if(gwb.getDescription().get(t1).is(ETerrain::Walkable))
    {
        if(no == NodalObjectType::Tree)
        {
            // exclude pineapple because it's not a real tree
            if(static_cast<const noTree*>(node.obj)->producesWood())
                return AISurfaceResource::Wood;
            else
                return AISurfaceResource::Blocked;
        } else if(no == NodalObjectType::Granite)
            return AISurfaceResource::Stones;
        else if(no == NodalObjectType::Nothing || no == NodalObjectType::Environment)
            return AISurfaceResource::Nothing;
        else
            return AISurfaceResource::Blocked;
    } else
        return AISurfaceResource::Blocked;
}

int AIInterface::getResourceRating(const MapPoint pt, AIResource res) const
{
    switch(res)
    {
        case AIResource::Wood:
            if(getSurfaceResource(pt) == AISurfaceResource::Wood)
                return RES_RADIUS[res];
            else if(isBuildingOnNode(pt, BuildingType::Woodcutter))
                return -40;
            else if(isBuildingOnNode(pt, BuildingType::Forester))
                return 20;
            break;
        case AIResource::Stones:
            if(getSurfaceResource(pt) == AISurfaceResource::Stones)
                return RES_RADIUS[res];
            break;
        case AIResource::Plantspace:
            if(getSurfaceResource(pt) == AISurfaceResource::Nothing
               && gwb.getDescription().get(gwb.getNode(pt).t1).isVital())
                return RES_RADIUS[res];
            else if(isBuildingOnNode(pt, BuildingType::Forester))
                return -40;
            else if(isBuildingOnNode(pt, BuildingType::Farm))
                return -20;
            break;
        case AIResource::Borderland:
            if(isOwnTerritory(pt) && !isBorder(pt))
                return 0;
            else
            {
                const auto& desc = gwb.getDescription();
                const auto& node = gwb.getNode(pt);
                if(desc.get(node.t1).is(ETerrain::Walkable) || desc.get(node.t2).is(ETerrain::Walkable))
                    return RES_RADIUS[res];
            }
            break;
        case AIResource::Gold:
        case AIResource::Ironore:
        case AIResource::Coal:
        case AIResource::Granite:
        {
            const Resource subres = gwb.getNode(pt).resources;
            if(convertToNodeResource(getSubsurfaceResource(pt)) == res)
            {
                const auto mineBuildingType = getMineBuildingType(subres.getType());
                if(mineBuildingType
                   && getMineResourceBehavior(gwb.getGGS(), *mineBuildingType)
                        == MineResourceBehavior::S4LikeExhaustion)
                    return getS4LikeMineResourceRating(subres, RES_RADIUS[res]);

                return RES_RADIUS[res];
            }
            if(isMineResourceWorkEverywhere(res)
               && gwb.isOfTerrain(pt, [](const TerrainDesc& desc) { return desc.is(ETerrain::Mineable); }))
                return RES_RADIUS[res];
            break;
        }
        case AIResource::Fish:
            if(convertToNodeResource(getSubsurfaceResource(pt)) == res)
                return RES_RADIUS[res];
            break;
    }
    return 0;
}

bool AIInterface::isMineResourceWorkEverywhere(const AIResource res) const
{
    const auto resourceType = convertToResourceType(res);
    if(!resourceType)
        return false;

    const auto mineBuildingType = getMineBuildingType(*resourceType);
    return mineBuildingType
           && getMineResourceBehavior(gwb.getGGS(), *mineBuildingType) == MineResourceBehavior::WorkEverywhere;
}

int AIInterface::calcResourceValue(const MapPoint pt, AIResource res, helpers::OptionalEnum<Direction> direction,
                                   int lastval) const
{
    const unsigned resRadius = RES_RADIUS[res];
    if(!direction) // calculate complete value from scratch (3n^2+3n+1)
    {
        std::vector<MapPoint> pts = gwb.getPointsInRadiusWithCenter(pt, resRadius);
        return std::accumulate(pts.begin(), pts.end(), 0, [this, res](int lhs, const auto& curPt) {
            return lhs + this->getResourceRating(curPt, res);
        });
    } else // calculate different nodes only (4n+2 ?anyways much faster)
    {
        const auto iDirection = rttr::enumCast(*direction);
        int returnVal = lastval;
        // add new points
        // first: go radius steps towards direction-1
        MapPoint tmpPt(pt);
        for(unsigned i = 0; i < resRadius; i++)
            tmpPt = gwb.getNeighbour(tmpPt, *direction - 1u);
        // then clockwise around at radius distance to get all new points
        for(unsigned i = iDirection + 1u; i < iDirection + 3u; ++i)
        {
            int numSteps = resRadius;
            // add 1 extra step on the second side we check to complete the side
            if(i == iDirection + 2u)
                ++numSteps;
            for(MapCoord r2 = 0; r2 < numSteps; ++r2)
            {
                returnVal += getResourceRating(tmpPt, res);
                tmpPt = gwb.getNeighbour(tmpPt, convertToDirection(i));
            }
        }
        // now substract old points not in range of new point
        // go to old center point:
        tmpPt = pt;
        tmpPt = gwb.getNeighbour(tmpPt, *direction + 3u);
        // next: go to the first old point we have to substract
        for(unsigned i = 0; i < RES_RADIUS[res]; i++)
            tmpPt = gwb.getNeighbour(tmpPt, *direction + 2u);
        // now clockwise around at radius distance to remove all old points
        for(int i = iDirection + 4; i < iDirection + 6; ++i)
        {
            int numSteps = resRadius;
            if(i == iDirection + 5)
                ++numSteps;
            for(MapCoord r2 = 0; r2 < numSteps; ++r2)
            {
                returnVal -= getResourceRating(tmpPt, res);
                tmpPt = gwb.getNeighbour(tmpPt, convertToDirection(i));
            }
        }
        return returnVal;
    }
    // if(returnval<0&&lastval>=0&&res==AIResource::Borderland)
    // LOG.write(("AIInterface::CalcResourceValue - warning: negative returnvalue direction %i oldval %i\n", direction,
    // lastval);
}

bool AIInterface::findFreePathForNewRoad(MapPoint start, MapPoint target, std::vector<Direction>* route /*= nullptr*/,
                                         unsigned* length /*= nullptr*/) const
{
    bool boat = false;
    return gwb.getFreePathFinder().findPathAlternatingConditions(start, target, false, 100, route, length, nullptr,
                                                                 isPointOKRoadPath, isPointOKRoadPathEvenStep, nullptr,
                                                                 (void*)&boat);
}

bool AIInterface::calcBQSumDifference(const MapPoint pt1, const MapPoint pt2) const
{
    return getBuildingQuality(pt2) < getBuildingQuality(pt1);
}

BuildingQuality AIInterface::getBuildingQuality(const MapPoint pt) const
{
    return gwb.getBQ(pt, playerID_);
}

BuildingQuality AIInterface::getBuildingQualityAnyOwner(const MapPoint pt) const
{
    return gwb.getNode(pt).bq;
}

bool AIInterface::findPathOnRoads(const noRoadNode& start, const noRoadNode& target, unsigned* length) const
{
    if(length)
        return gwb.getRoadPathFinder().findPath(start, target, false, std::numeric_limits<unsigned>::max(), nullptr,
                                                length);
    else
        return gwb.getRoadPathFinder().pathExists(start, target, false);
}

const nobHQ* AIInterface::getHeadquarter() const
{
    return gwb.getSpecObj<nobHQ>(player_.getHQPos());
}

bool AIInterface::isBuildingNearby(BuildingType bldType, const MapPoint pt, unsigned maxDistance) const
{
    for(const nobUsual* bld : getBuildings(bldType))
    {
        if(gwb.calcDistance(pt, bld->getPos()) <= maxDistance)
            return true;
    }
    for(const noBuildingSite* bldSite : getBuildingSites())
    {
        if(bldSite->getBuildingType() == bldType)
        {
            if(gwb.calcDistance(pt, bldSite->getPos()) <= maxDistance)
                return true;
        }
    }
    return false;
}

bool AIInterface::isHarborPosClose(const MapPoint pt, unsigned maxDistance, bool onlyempty) const
{
    for(const auto id : helpers::idRange<HarborId>(gwb.getNumHarborPoints()))
    {
        const MapPoint harborPoint = gwb.getHarborPoint(id);
        if(gwb.calcDistance(pt, harborPoint) <= maxDistance && helpers::contains(usableHarbors_, id))
        {
            if(!onlyempty || !isBuildingOnNode(harborPoint, BuildingType::HarborBuilding))
                return true;
        }
    }
    return false;
}

bool AIInterface::isExplorationDirectionPossible(const MapPoint pt, const nobHarborBuilding* originHarbor,
                                                 ShipDirection direction) const
{
    return isExplorationDirectionPossible(pt, originHarbor->getHarborPosID(), direction);
}

bool AIInterface::isExplorationDirectionPossible(const MapPoint pt, HarborId originHarborID,
                                                 ShipDirection direction) const
{
    return gwb.getNextFreeHarborPoint(pt, originHarborID, direction, playerID_).isValid();
}

bool AIInterface::SetCoinsAllowed(const nobMilitary* building, const bool enabled)
{
    return SetCoinsAllowed(building->getPos(), enabled);
}
bool AIInterface::StartStopExpedition(const nobHarborBuilding* hb, bool start)
{
    return StartStopExpedition(hb->getPos(), start);
}
bool AIInterface::SetShipYardMode(const nobShipYard* shipyard, bool buildShips)
{
    return SetShipYardMode(shipyard->getPos(), buildShips);
}
bool AIInterface::DestroyBuilding(const noBuilding* building)
{
    return DestroyBuilding(building->getPos());
}
bool AIInterface::DestroyFlag(const noFlag* flag)
{
    return DestroyFlag(flag->getPos());
}
bool AIInterface::CallSpecialist(const noFlag* flag, Job job)
{
    return CallSpecialist(flag->getPos(), job);
}

void AIInterface::chat(const std::string& message, ChatDestination destination)
{
    pendingChatMsgs_.push_back(std::make_unique<GameMessage_Chat>(playerID_, destination, message));
}

std::vector<std::unique_ptr<GameMessage_Chat>> AIInterface::fetchChatMessages()
{
    std::vector<std::unique_ptr<GameMessage_Chat>> tmp;
    std::swap(tmp, pendingChatMsgs_);
    return tmp;
}
```[cite: 5]

---

### 3. `SmartFairAI.h`

```cpp
// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/AIPlayer.h"
#include "gameTypes/BuildingTypes.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class nobMilitary;

class SmartFairAI : public AIPlayer
{
public:
    SmartFairAI(unsigned char playerId, const GameWorldBase& gwb, AI::Level level);

    void runGF(unsigned gf, bool gfisnwf) override;
    void onChatMessage(unsigned, ChatDestination, const std::string&) override {}

private:
    struct EconomyState
    {
        unsigned boards = 0;
        unsigned stones = 0;
        unsigned coal = 0;
        unsigned ironOre = 0;
        unsigned iron = 0;
        unsigned gold = 0;
        unsigned coins = 0;
        unsigned foodTotal = 0;

        unsigned hqSwords = 0;
        unsigned hqShields = 0;
        unsigned hqPrivates = 0;
        unsigned hqGenerals = 0;

        unsigned woodcutters = 0;
        unsigned sawmills = 0;
        unsigned foresters = 0;
        unsigned quarries = 0;

        unsigned fisheries = 0;
        unsigned hunters = 0;
        unsigned farms = 0;
        unsigned wells = 0;
        unsigned mills = 0;
        unsigned bakeries = 0;
        unsigned pigFarms = 0;
        unsigned slaughterhouses = 0;
        unsigned breweries = 0;

        unsigned coalMines = 0;
        unsigned ironMines = 0;
        unsigned graniteMines = 0;
        unsigned goldMines = 0;
        unsigned ironSmelters = 0;
        unsigned metalworks = 0;
        unsigned armories = 0;
        unsigned mints = 0;

        unsigned catapults = 0;
        unsigned storehouses = 0;
        unsigned watchtowers = 0;
        unsigned fortresses = 0;
        unsigned militaryBuildings = 0;
        unsigned activeConstructionSites = 0;

        unsigned getTotalMines() const { return coalMines + ironMines + graniteMines + goldMines; }
    };

    struct RoadPathResult
    {
        MapPoint targetFlag;
        std::vector<Direction> route;
    };

    EconomyState analyzeEconomy() const;
    std::optional<BuildingType> selectNextBuildingType(const EconomyState& eco) const;
    std::optional<BuildingType> selectMineToBuild(const EconomyState& eco, bool hasFoodForMines) const;
    bool hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco) const;
    void planNextBuilding(const EconomyState& eco);
    bool hasDiscoveredResourceForMine(BuildingType mineType) const;
    bool needsForwardStorehouse() const;

    unsigned countBacklandFortresses() const;
    bool hasValidBacklandFortressSite(const EconomyState& eco) const;
    bool needsBorderFortress() const;
    bool hasValidBorderStrongholdSite(BuildingType type, const EconomyState& eco) const;
    const nobMilitary* findTrainingFortress() const;

    void dispatchGeologists(unsigned currentGF);
    void manageMinesAndQuarries(unsigned currentGF);
    void manageStorehouses();

    void ensureBuildingSitesConnected(unsigned currentGF);
    void optimizeRoadFlags();
    bool hasAdjacentFlag(MapPoint pos) const;
    bool isNearAnyFarm(MapPoint pos, unsigned radius) const;
    bool isRoadPathSafeForFarms(MapPoint startFlagPos, MapPoint endFlagPos,
                               const std::vector<Direction>& route) const;
    bool canSafelyPlaceSplitFlag(MapPoint pos) const;
    bool connectBuildingToRoadNetwork(MapPoint buildingPos, bool allowFallback = false);
    std::optional<RoadPathResult>
    findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck) const;

    double scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco) const;
    double evaluateWoodcutterSite(MapPoint pos) const;
    double evaluateForesterSite(MapPoint pos) const;
    double evaluateQuarrySite(MapPoint pos) const;
    double evaluateFisherySite(MapPoint pos) const;
    double evaluateHunterSite(MapPoint pos) const;
    double evaluateFarmSite(MapPoint pos) const;
    double evaluateFoodProcessingSite(MapPoint pos, BuildingType type) const;
    double evaluateMineSite(MapPoint pos, BuildingType mineType) const;
    double evaluateIndustrySite(MapPoint pos, BuildingType type) const;
    double evaluateCatapultSite(MapPoint pos) const;
    double evaluateStorehouseSite(MapPoint pos) const;
    double evaluateMilitarySite(MapPoint pos, BuildingType type) const;

    void manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco);
    void evaluateTacticalAttacks();
    unsigned countAvailableAttackers(MapPoint dest) const;
    double scoreAttackTarget(const nobMilitary* enemyMil) const;
    double computeRoadConnectionPenalty(MapPoint buildingPos) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    bool isNearCoreEconomy(MapPoint pos, unsigned radius) const;
    unsigned distanceToNearestStorehouse(MapPoint pos) const;
    const std::vector<MapPoint>& getOwnedCandidatePoints() const;
    std::vector<const nobMilitary*> findVisibleEnemyMilitaryBuildings() const;

    std::unordered_map<unsigned, unsigned> geologistCallHistory_;
    std::unordered_map<unsigned, unsigned> buildingFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> mineExhaustionTicks_;
    std::unordered_map<unsigned, unsigned> unconnectedSiteFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> frontRotationCooldown_;

    bool trainingFortressRefilling_ = false;
    unsigned trainingRefillStartGF_ = 0;

    mutable std::vector<MapPoint> candidateCache_;
    mutable bool candidateCacheValid_ = false;
};
```[cite: 3]

---

### 4. `SmartFairAI.cpp`

```cpp
// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SmartFairAI.h"
#include "GamePlayer.h"
#include "RoadSegment.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "figures/nofActiveSoldier.h"
#include "figures/nofPassiveSoldier.h"
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/InventorySetting.h"
#include "gameTypes/Resource.h"
#include "helpers/EnumRange.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noRoadNode.h"
#include "nodeObjs/noSign.h"
#include "world/GameWorldBase.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_set>
#include <utility>

namespace {
constexpr unsigned MAX_TOTAL_MINES = 10u;

/// Maximale Soldatenkapazitaet je Militaergebaeudetyp
unsigned getMilitaryBuildingCapacity(BuildingType bt)
{
    switch(bt)
    {
        case BuildingType::Barracks: return 2u;
        case BuildingType::Guardhouse: return 3u;
        case BuildingType::Watchtower: return 6u;
        case BuildingType::Fortress: return 9u;
        default: return 0u;
    }
}

/// Kann ein Gebaeude dieses Typs auf einem Bauplatz mit dieser Qualitaet errichtet werden?
bool canFitBuildingOnBQ(BuildingType type, BuildingQuality bq)
{
    if(bq == BuildingQuality::Nothing || bq == BuildingQuality::Flag)
        return false;
    return canUseBq(bq, BUILDING_SIZE[type]);
}

/// Liefert das Rohstoffschild auf diesem Punkt oder nullptr
const noSign* getSignAt(const GameWorldBase& world, MapPoint pt)
{
    const noBase* obj = world.getNO(pt);
    if(obj && obj->getGOT() == GO_Type::Sign)
        return static_cast<const noSign*>(obj);
    return nullptr;
}

/// Zaehlt die aktiven Wegsegmente an einer Fahne
unsigned countFlagRoutes(const noFlag* flag)
{
    if(!flag)
        return 0;
    unsigned routes = 0;
    for(const Direction dir : helpers::EnumRange<Direction>{})
    {
        if(flag->getRoute(dir))
            ++routes;
    }
    return routes;
}

/// Sammelt alle Fahnen, die ueber Strassen mit einem Lager/HQ verbunden sind
std::vector<const noFlag*> collectFlags(const AIInterface& aii)
{
    std::vector<const noFlag*> flags;
    std::unordered_set<const noRoadNode*> visited;
    std::vector<const noRoadNode*> open;

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        const noFlag* flag = wh ? wh->getFlag() : nullptr;
        if(flag && visited.insert(flag).second)
            open.push_back(flag);
    }

    while(!open.empty())
    {
        const noRoadNode* node = open.back();
        open.pop_back();

        if(node->getGOT() == GO_Type::Flag)
            flags.push_back(static_cast<const noFlag*>(node));

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = node->getRoute(dir);
            if(!seg)
                continue;
            const noRoadNode* const ends[2] = {seg->getF1(), seg->getF2()};
            for(const noRoadNode* other : ends)
            {
                if(other && visited.insert(other).second)
                    open.push_back(other);
            }
        }
    }
    return flags;
}
} // namespace

// ============================================================================
// 1. KONSTRUKTOR & HAUPTSCHLEIFE
// ============================================================================

SmartFairAI::SmartFairAI(unsigned char playerId, const GameWorldBase& gwb, AI::Level level)
    : AIPlayer(playerId, gwb, level)
{}

void SmartFairAI::runGF(unsigned gf, bool gfisnwf)
{
    candidateCacheValid_ = false;

    if(gf % 15 == 0)
        ensureBuildingSitesConnected(gf);

    if(gfisnwf || gf % 20 == 0)
    {
        EconomyState eco = analyzeEconomy();
        planNextBuilding(eco);
    }

    if(gf % 25 == 0)
        manageStorehouses();

    if(gf % 35 == 0)
        optimizeRoadFlags();

    if(gf % 45 == 0)
        manageMinesAndQuarries(gf);

    if(gf % 50 == 0)
    {
        EconomyState eco = analyzeEconomy();
        manageMilitaryAndCoins(gf, eco);
    }

    if(gf % 60 == 0)
        evaluateTacticalAttacks();

    if(gf % 75 == 0)
        dispatchGeologists(gf);
}

// ============================================================================
// 2. WIRTSCHAFTSANALYSE & ENGPASSGESTEUERTE BAUPRIORISIERUNG
// ============================================================================

SmartFairAI::EconomyState SmartFairAI::analyzeEconomy() const
{
    EconomyState eco;
    const Inventory& inv = aii.getInventory();

    eco.boards = inv.goods[GoodType::Boards];
    eco.stones = inv.goods[GoodType::Stones];
    eco.coal = inv.goods[GoodType::Coal];
    eco.ironOre = inv.goods[GoodType::IronOre];
    eco.iron = inv.goods[GoodType::Iron];
    eco.gold = inv.goods[GoodType::Gold];
    eco.coins = inv.goods[GoodType::Coins];
    eco.foodTotal = inv.goods[GoodType::Bread] + inv.goods[GoodType::Fish] + inv.goods[GoodType::Meat];

    eco.hqPrivates = inv.people[Job::Private];
    eco.hqGenerals = inv.people[Job::General];

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh && wh->getBuildingType() == BuildingType::Headquarters)
        {
            eco.hqSwords = wh->getNumRealWares(GoodType::Sword);
            eco.hqShields = wh->getNumRealWares(GoodType::ShieldRomans) + wh->getNumRealWares(GoodType::ShieldVikings)
                            + wh->getNumRealWares(GoodType::ShieldAfricans)
                            + wh->getNumRealWares(GoodType::ShieldJapanese);
            break;
        }
    }

    eco.woodcutters = static_cast<unsigned>(aii.getBuildings(BuildingType::Woodcutter).size());
    eco.sawmills = static_cast<unsigned>(aii.getBuildings(BuildingType::Sawmill).size());
    eco.foresters = static_cast<unsigned>(aii.getBuildings(BuildingType::Forester).size());
    eco.quarries = static_cast<unsigned>(aii.getBuildings(BuildingType::Quarry).size());

    eco.fisheries = static_cast<unsigned>(aii.getBuildings(BuildingType::Fishery).size());
    eco.hunters = static_cast<unsigned>(aii.getBuildings(BuildingType::Hunter).size());
    eco.farms = static_cast<unsigned>(aii.getBuildings(BuildingType::Farm).size());
    eco.wells = static_cast<unsigned>(aii.getBuildings(BuildingType::Well).size());
    eco.mills = static_cast<unsigned>(aii.getBuildings(BuildingType::Mill).size());
    eco.bakeries = static_cast<unsigned>(aii.getBuildings(BuildingType::Bakery).size());
    eco.pigFarms = static_cast<unsigned>(aii.getBuildings(BuildingType::PigFarm).size());
    eco.slaughterhouses = static_cast<unsigned>(aii.getBuildings(BuildingType::Slaughterhouse).size());
    eco.breweries = static_cast<unsigned>(aii.getBuildings(BuildingType::Brewery).size());

    eco.coalMines = static_cast<unsigned>(aii.getBuildings(BuildingType::CoalMine).size());
    eco.ironMines = static_cast<unsigned>(aii.getBuildings(BuildingType::IronMine).size());
    eco.graniteMines = static_cast<unsigned>(aii.getBuildings(BuildingType::GraniteMine).size());
    eco.goldMines = static_cast<unsigned>(aii.getBuildings(BuildingType::GoldMine).size());
    eco.ironSmelters = static_cast<unsigned>(aii.getBuildings(BuildingType::Ironsmelter).size());
    eco.metalworks = static_cast<unsigned>(aii.getBuildings(BuildingType::Metalworks).size());
    eco.armories = static_cast<unsigned>(aii.getBuildings(BuildingType::Armory).size());
    eco.mints = static_cast<unsigned>(aii.getBuildings(BuildingType::Mint).size());

    eco.catapults = static_cast<unsigned>(aii.getBuildings(BuildingType::Catapult).size());
    eco.storehouses = static_cast<unsigned>(aii.getStorehouses().size());
    eco.watchtowers = static_cast<unsigned>(aii.getBuildings(BuildingType::Watchtower).size());
    eco.fortresses = static_cast<unsigned>(aii.getBuildings(BuildingType::Fortress).size());
    eco.militaryBuildings = static_cast<unsigned>(aii.getMilitaryBuildings().size());
    eco.activeConstructionSites = static_cast<unsigned>(aii.getBuildingSites().size());

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType bt = site->getBuildingType();
        switch(bt)
        {
            case BuildingType::Woodcutter: ++eco.woodcutters; break;
            case BuildingType::Sawmill: ++eco.sawmills; break;
            case BuildingType::Forester: ++eco.foresters; break;
            case BuildingType::Quarry: ++eco.quarries; break;
            case BuildingType::Fishery: ++eco.fisheries; break;
            case BuildingType::Hunter: ++eco.hunters; break;
            case BuildingType::Farm: ++eco.farms; break;
            case BuildingType::Well: ++eco.wells; break;
            case BuildingType::Mill: ++eco.mills; break;
            case BuildingType::Bakery: ++eco.bakeries; break;
            case BuildingType::PigFarm: ++eco.pigFarms; break;
            case BuildingType::Slaughterhouse: ++eco.slaughterhouses; break;
            case BuildingType::Brewery: ++eco.breweries; break;
            case BuildingType::CoalMine: ++eco.coalMines; break;
            case BuildingType::IronMine: ++eco.ironMines; break;
            case BuildingType::GraniteMine: ++eco.graniteMines; break;
            case BuildingType::GoldMine: ++eco.goldMines; break;
            case BuildingType::Ironsmelter: ++eco.ironSmelters; break;
            case BuildingType::Metalworks: ++eco.metalworks; break;
            case BuildingType::Armory: ++eco.armories; break;
            case BuildingType::Mint: ++eco.mints; break;
            case BuildingType::Catapult: ++eco.catapults; break;
            case BuildingType::Storehouse: ++eco.storehouses; break;
            case BuildingType::Watchtower:
                ++eco.watchtowers;
                ++eco.militaryBuildings;
                break;
            case BuildingType::Fortress:
                ++eco.fortresses;
                ++eco.militaryBuildings;
                break;
            case BuildingType::Barracks:
            case BuildingType::Guardhouse: ++eco.militaryBuildings; break;
            default: break;
        }
    }

    return eco;
}

std::optional<BuildingType> SmartFairAI::selectNextBuildingType(const EconomyState& eco) const
{
    const auto canPlace = [&](BuildingType bt) { return hasValidSiteForBuilding(bt, eco); };

    // Stufe 1: Autarke Grund-Bauwirtschaft (Holz & Stein)
    if(eco.woodcutters < 1 && canPlace(BuildingType::Woodcutter))
        return BuildingType::Woodcutter;
    if(eco.sawmills < 1 && eco.woodcutters >= 1 && canPlace(BuildingType::Sawmill))
        return BuildingType::Sawmill;
    if(eco.woodcutters < 2 && canPlace(BuildingType::Woodcutter))
        return BuildingType::Woodcutter;
    if(eco.quarries < 1 && canPlace(BuildingType::Quarry))
        return BuildingType::Quarry;
    if(eco.foresters < 1 && canPlace(BuildingType::Forester))
        return BuildingType::Forester;

    // Erste Grenzerweiterung zu Bergen & Ressourcen
    if(eco.militaryBuildings < 2)
    {
        if(canPlace(BuildingType::Barracks))
            return BuildingType::Barracks;
        if(canPlace(BuildingType::Guardhouse))
            return BuildingType::Guardhouse;
    }

    // Stufe 2: Frueher Gold-Fokus (nutzt Start-Nahrung & 16 Start-Kohle im HQ fuer 50 Start-Soldaten)
    if(eco.getTotalMines() < MAX_TOTAL_MINES && eco.goldMines < 1 && canPlace(BuildingType::GoldMine))
        return BuildingType::GoldMine;
    if(eco.mints < 1 && (eco.goldMines >= 1 || eco.gold >= 1) && canPlace(BuildingType::Mint))
        return BuildingType::Mint;

    // Szenario 1: Ausbildungsburg im Hinterland sobald Muenzpraegerei steht (1 Muenze wertet 9 Soldaten auf)
    if(eco.mints >= 1 && (eco.goldMines >= 1 || eco.gold >= 1 || eco.coins >= 1) && countBacklandFortresses() == 0
       && eco.boards >= 14 && eco.stones >= 18 && hasValidBacklandFortressSite(eco))
    {
        return BuildingType::Fortress;
    }

    // Szenario 2: Grenz-Burg (oder Wachturm-Fallback) an Frontabschnitten mit Feindkontakt
    if(eco.boards >= 12 && eco.stones >= 16 && needsBorderFortress())
    {
        if(hasValidBorderStrongholdSite(BuildingType::Fortress, eco))
            return BuildingType::Fortress;
        if(hasValidBorderStrongholdSite(BuildingType::Watchtower, eco))
            return BuildingType::Watchtower;
    }

    // Stufe 3: Schnelle Protein-Nahrung (2 Fischerhuetten + 1 Jaeger, falls moeglich)
    if(eco.fisheries < 2 && canPlace(BuildingType::Fishery))
        return BuildingType::Fishery;
    if(eco.hunters < 1 && canPlace(BuildingType::Hunter))
        return BuildingType::Hunter;

    // Holz- und Steinproduktion moderat skalieren (ohne Blockade bei fehlendem Platz)
    if(eco.woodcutters < 4 && canPlace(BuildingType::Woodcutter))
        return BuildingType::Woodcutter;
    if(eco.sawmills < 2 && eco.woodcutters >= 3 && canPlace(BuildingType::Sawmill))
        return BuildingType::Sawmill;
    if(eco.foresters < 2 && canPlace(BuildingType::Forester))
        return BuildingType::Forester;
    if(eco.quarries < 2 && canPlace(BuildingType::Quarry))
        return BuildingType::Quarry;

    // Dezentrales Zwischenlager bei stark gestrecktem Reich (maximal 3 Lager insgesamt)
    if(eco.boards >= 12 && eco.stones >= 10 && eco.storehouses < 3 && needsForwardStorehouse()
       && canPlace(BuildingType::Storehouse))
        return BuildingType::Storehouse;

    // Stufe 4: 1:1 Verarbeitungs-Kopplung pro Eisenmine (Eisenschmelze & Waffenschmiede)
    if(eco.ironSmelters < eco.ironMines && canPlace(BuildingType::Ironsmelter))
        return BuildingType::Ironsmelter;
    if(eco.armories < eco.ironMines && eco.ironSmelters >= 1 && canPlace(BuildingType::Armory))
        return BuildingType::Armory;

    // Brauerei + Brunnen genau einmal bauen, sobald im HQ >= 1 Schwert und >= 1 Schild liegen
    if(eco.hqSwords >= 1 && eco.hqShields >= 1 && eco.breweries < 1)
    {
        if(eco.wells < eco.bakeries + 1 && canPlace(BuildingType::Well))
            return BuildingType::Well;
        if(canPlace(BuildingType::Brewery))
            return BuildingType::Brewery;
    }

    // Stufe 5: Erste Getreide- & Brotkette (Bauernhof -> Muehle -> Brunnen -> Baecker)
    if(eco.farms < 1 && canPlace(BuildingType::Farm))
        return BuildingType::Farm;
    if(eco.farms >= 1)
    {
        if(eco.mills < 1 && canPlace(BuildingType::Mill))
            return BuildingType::Mill;
        if(eco.wells < 1 && canPlace(BuildingType::Well))
            return BuildingType::Well;
        if(eco.bakeries < 1 && canPlace(BuildingType::Bakery))
            return BuildingType::Bakery;
    }

    // Werkzeugsicherung (1 Schlosserei sobald Eisenproduktion anlaeuft)
    if(eco.metalworks < 1 && (eco.ironSmelters >= 1 || eco.iron >= 1) && eco.boards >= 6
       && canPlace(BuildingType::Metalworks))
        return BuildingType::Metalworks;

    // Stufe 6: Bergbau (Gold, Kohle, Eisen & Notfall-Granit im ausgewogenen Verhaeltnis, max. 10 Minen)
    const bool hasFoodForMines = (eco.fisheries >= 1 || eco.hunters >= 1 || eco.bakeries >= 1 || eco.foodTotal >= 4);
    const std::optional<BuildingType> nextMine = selectMineToBuild(eco, hasFoodForMines);
    if(nextMine.has_value())
        return *nextMine;

    // Stufe 7: Zweiter Bauernhof-Komplex (Bauernhof -> Muehle -> Brunnen -> Baecker) + Fleischversorgung
    if(eco.farms < 2 && canPlace(BuildingType::Farm))
        return BuildingType::Farm;
    if(eco.farms >= 2)
    {
        if(eco.mills < 2 && canPlace(BuildingType::Mill))
            return BuildingType::Mill;
        const unsigned minWellsForSecondComplex = (eco.breweries >= 1) ? 3u : 2u;
        if(eco.wells < minWellsForSecondComplex && canPlace(BuildingType::Well))
            return BuildingType::Well;
        if(eco.bakeries < 2 && canPlace(BuildingType::Bakery))
            return BuildingType::Bakery;
        if(eco.pigFarms < 1 && canPlace(BuildingType::PigFarm))
            return BuildingType::PigFarm;
        if(eco.slaughterhouses < 1 && eco.pigFarms >= 1 && canPlace(BuildingType::Slaughterhouse))
            return BuildingType::Slaughterhouse;
    }

    // Dritter Bauernhof-Komplex bei hoher Minen-Auslastung
    if(eco.getTotalMines() >= 6 && eco.farms < 3 && canPlace(BuildingType::Farm))
        return BuildingType::Farm;
    if(eco.farms >= 3)
    {
        if(eco.mills < 3 && canPlace(BuildingType::Mill))
            return BuildingType::Mill;
        const unsigned minWellsForThirdComplex = (eco.breweries >= 1) ? 4u : 3u;
        if(eco.wells < minWellsForThirdComplex && canPlace(BuildingType::Well))
            return BuildingType::Well;
        if(eco.bakeries < 3 && canPlace(BuildingType::Bakery))
            return BuildingType::Bakery;
    }

    // Stufe 8: Katapulte an stark umkaempften Fronten (nur bei ausreichend Stein)
    if(eco.stones >= 16 && eco.catapults < 2 && aii.canBuildCatapult() && canPlace(BuildingType::Catapult))
        return BuildingType::Catapult;

    // Standard: Kontinuierliche territoriale Expansion (inkl. Burgen bei reichlich Material)
    if(eco.stones >= 24 && eco.boards >= 20 && eco.militaryBuildings >= 8 && canPlace(BuildingType::Fortress))
        return BuildingType::Fortress;
    if(eco.stones >= 14 && eco.boards >= 14 && eco.militaryBuildings >= 6 && canPlace(BuildingType::Watchtower))
        return BuildingType::Watchtower;
    if(eco.stones >= 6 && eco.boards >= 6 && canPlace(BuildingType::Guardhouse))
        return BuildingType::Guardhouse;
    if(canPlace(BuildingType::Barracks))
        return BuildingType::Barracks;

    return std::nullopt;
}

std::optional<BuildingType> SmartFairAI::selectMineToBuild(const EconomyState& eco, bool hasFoodForMines) const
{
    if(eco.getTotalMines() >= MAX_TOTAL_MINES)
        return std::nullopt;

    const auto canPlaceMine = [&](BuildingType mineType) { return hasValidSiteForBuilding(mineType, eco); };

    // Erste Goldmine hat immer hoechste Prioritaet (auch ohne Nahrungsgebaeude)
    if(eco.goldMines < 1 && canPlaceMine(BuildingType::GoldMine))
        return BuildingType::GoldMine;

    if(hasFoodForMines)
    {
        // Basisversorgung: 1 Kohlemine + 1 Eisenmine aufbauen
        if(eco.coalMines < 1 && canPlaceMine(BuildingType::CoalMine))
            return BuildingType::CoalMine;
        if(eco.ironMines < 1 && canPlaceMine(BuildingType::IronMine))
            return BuildingType::IronMine;

        // Kohle-Engpassschutz: Schmelzen, Schmieden und Muenzpraegerei verbrauchen dauerhaft Kohle
        if(eco.coal < 5 && eco.coalMines < 5 && canPlaceMine(BuildingType::CoalMine))
            return BuildingType::CoalMine;

        // Ausgewogenes Zielverhaeltnis im Verlauf: ca. 2 Kohle : 1 Eisen : 1 Gold (bis max. 10 Minen)
        const unsigned targetGold = (eco.getTotalMines() >= 4) ? 2u : 1u;
        const unsigned targetIron = (eco.getTotalMines() >= 6) ? 3u : 2u;
        const unsigned targetCoal = std::max(2u, (eco.ironMines + eco.goldMines) + 1u);

        if(eco.coalMines < targetCoal && eco.coalMines < 5 && canPlaceMine(BuildingType::CoalMine))
            return BuildingType::CoalMine;
        if(eco.ironMines < targetIron && eco.ironMines < 3 && canPlaceMine(BuildingType::IronMine))
            return BuildingType::IronMine;
        if(eco.goldMines < targetGold && eco.goldMines < 2 && canPlaceMine(BuildingType::GoldMine))
            return BuildingType::GoldMine;

        // Fallback innerhalb der 10-Minen-Grenze, falls ein Ressourcentyp auf der Karte dominiert
        if(eco.coalMines < 5 && canPlaceMine(BuildingType::CoalMine))
            return BuildingType::CoalMine;
        if(eco.ironMines < 3 && canPlaceMine(BuildingType::IronMine))
            return BuildingType::IronMine;
        if(eco.goldMines < 2 && canPlaceMine(BuildingType::GoldMine))
            return BuildingType::GoldMine;
    }

    // Notfall-Granitmine: maximal 1, nur bei < 10 Steinen und wenn kein Steinbruch mehr Stein abbauen kann
    if(eco.graniteMines < 1 && eco.stones < 10 && !hasValidSiteForBuilding(BuildingType::Quarry, eco)
       && canPlaceMine(BuildingType::GraniteMine))
    {
        return BuildingType::GraniteMine;
    }

    return std::nullopt;
}

bool SmartFairAI::hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco) const
{
    if(!aii.canBuildBuildingtype(bType))
        return false;

    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        const BuildingQuality bq = aii.getBuildingQuality(pt);
        if(!canFitBuildingOnBQ(bType, bq))
            continue;

        if(scoreBuildingSite(pt, bType, eco) > 0.0)
            return true;
    }
    return false;
}

void SmartFairAI::planNextBuilding(const EconomyState& eco)
{
    const unsigned maxParallelSites = (eco.boards > 15 && eco.stones > 12) ? 4u : 2u;
    if(eco.activeConstructionSites >= maxParallelSites)
        return;

    const std::optional<BuildingType> targetOpt = selectNextBuildingType(eco);
    if(!targetOpt.has_value())
        return;

    BuildingType targetType = *targetOpt;
    if(!aii.canBuildBuildingtype(targetType))
        return;

    const std::vector<MapPoint>& candidates = getOwnedCandidatePoints();

    auto findBestSpot = [&](BuildingType bType) -> std::pair<MapPoint, double> {
        MapPoint best = MapPoint::invalid();
        double topScore = 0.0;

        for(const MapPoint pt : candidates)
        {
            const BuildingQuality bq = aii.getBuildingQuality(pt);
            if(!canFitBuildingOnBQ(bType, bq))
                continue;

            const double score = scoreBuildingSite(pt, bType, eco);
            if(score > topScore)
            {
                topScore = score;
                best = pt;
            }
        }
        return {best, topScore};
    };

    std::pair<MapPoint, double> best = findBestSpot(targetType);

    if(!best.first.isValid() && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse)
    {
        targetType = BuildingType::Barracks;
        if(aii.canBuildBuildingtype(targetType))
            best = findBestSpot(targetType);
    }

    if(best.first.isValid())
    {
        aii.SetBuildingSite(best.first, targetType);
        connectBuildingToRoadNetwork(best.first);
    }
}

bool SmartFairAI::hasDiscoveredResourceForMine(BuildingType mineType) const
{
    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(aii.getBuildingQuality(pt) != BuildingQuality::Mine)
            continue;

        for(const MapPoint nearPt : gwb.getPointsInRadius(pt, 3))
        {
            unsigned foundAmount = 0;
            if(hasExploredSignWithResource(nearPt, mineType, foundAmount) && foundAmount > 0)
                return true;
        }
    }
    return false;
}

bool SmartFairAI::needsForwardStorehouse() const
{
    for(const nobBaseMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        if(distanceToNearestStorehouse(mil->getPos()) > 26)
            return true;
    }
    return false;
}

unsigned SmartFairAI::countBacklandFortresses() const
{
    unsigned count = 0;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && mil->getBuildingType() == BuildingType::Fortress && !isFrontlineBuilding(mil->getPos()))
            ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Fortress && !isFrontlineBuilding(site->getPos()))
            ++count;
    }
    return count;
}

bool SmartFairAI::hasValidBacklandFortressSite(const EconomyState& eco) const
{
    if(!aii.canBuildBuildingtype(BuildingType::Fortress))
        return false;

    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(!canFitBuildingOnBQ(BuildingType::Fortress, aii.getBuildingQuality(pt)))
            continue;
        if(!isFrontlineBuilding(pt) && scoreBuildingSite(pt, BuildingType::Fortress, eco) > 0.0)
            return true;
    }
    return false;
}

bool SmartFairAI::needsBorderFortress() const
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        // Pruefen, ob an diesem Frontabschnitt bereits eine Burg oder ein Wachturm steht oder gebaut wird
        bool hasStrongholdNearby = false;
        for(const nobMilitary* otherMil : aii.getMilitaryBuildings())
        {
            if(!otherMil)
                continue;
            const BuildingType bt = otherMil->getBuildingType();
            if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
               && gwb.calcDistance(pos, otherMil->getPos()) <= 14)
            {
                hasStrongholdNearby = true;
                break;
            }
        }
        if(hasStrongholdNearby)
            continue;

        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(!site)
                continue;
            const BuildingType bt = site->getBuildingType();
            if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
               && gwb.calcDistance(pos, site->getPos()) <= 14)
            {
                hasStrongholdNearby = true;
                break;
            }
        }

        if(!hasStrongholdNearby)
            return true;
    }
    return false;
}

bool SmartFairAI::hasValidBorderStrongholdSite(BuildingType type, const EconomyState& eco) const
{
    if(!aii.canBuildBuildingtype(type))
        return false;

    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(!canFitBuildingOnBQ(type, aii.getBuildingQuality(pt)))
            continue;
        if(isFrontlineBuilding(pt) && scoreBuildingSite(pt, type, eco) > 0.0)
            return true;
    }
    return false;
}

const nobMilitary* SmartFairAI::findTrainingFortress() const
{
    const nobMilitary* best = nullptr;
    unsigned bestDist = std::numeric_limits<unsigned>::max();

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isNewBuilt() || mil->getBuildingType() != BuildingType::Fortress)
            continue;
        if(isFrontlineBuilding(mil->getPos()))
            continue;

        const unsigned dist = distanceToNearestStorehouse(mil->getPos());
        if(dist < bestDist)
        {
            bestDist = dist;
            best = mil;
        }
    }
    return best;
}

// ============================================================================
// 3. GEOLOGEN, MINEN-/STEINBRUCH-ABRISS & LAGER-STEUERUNG
// ============================================================================

void SmartFairAI::dispatchGeologists(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    struct FlagCandidate
    {
        const noFlag* flag = nullptr;
        unsigned unexploredMines = 0;
    };

    std::vector<FlagCandidate> mountainFlags;

    for(const noFlag* flag : collectFlags(aii))
    {
        const MapPoint flagPos = flag->getPos();
        const unsigned key = encode(flagPos);

        const auto it = geologistCallHistory_.find(key);
        if(it != geologistCallHistory_.end() && (currentGF - it->second) < 750u)
            continue;

        unsigned unexploredCount = 0;
        for(const MapPoint pt : gwb.getPointsInRadius(flagPos, 5))
        {
            if(!aii.isOwnTerritory(pt))
                continue;

            const bool isMineSpot = aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine;
            if(isMineSpot && aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing))
            {
                bool alreadySurveyed = false;
                for(const MapPoint checkPt : gwb.getPointsInRadius(pt, 1))
                {
                    if(getSignAt(gwb, checkPt))
                    {
                        alreadySurveyed = true;
                        break;
                    }
                }
                if(!alreadySurveyed)
                    ++unexploredCount;
            }
        }

        if(unexploredCount > 0)
            mountainFlags.push_back({flag, unexploredCount});
    }

    const auto byMostUnexploredMines = [](const FlagCandidate& a, const FlagCandidate& b) {
        return a.unexploredMines > b.unexploredMines;
    };
    std::stable_sort(mountainFlags.begin(), mountainFlags.end(), byMostUnexploredMines);

    unsigned dispatched = 0;
    for(const FlagCandidate& cand : mountainFlags)
    {
        if(dispatched >= 2)
            break;

        if(aii.CallSpecialist(cand.flag, Job::Geologist))
        {
            geologistCallHistory_[encode(cand.flag->getPos())] = currentGF;
            ++dispatched;
        }
    }
}

void SmartFairAI::manageMinesAndQuarries(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    std::unordered_set<unsigned> activeTrackedKeys;

    const auto demolishWithStubFlag = [&](const nobUsual* bld, unsigned key) {
        const noFlag* flag = bld->getFlag();
        aii.DestroyBuilding(bld);
        if(flag && countFlagRoutes(flag) <= 1)
            aii.DestroyFlag(flag);

        buildingFirstSeenGF_.erase(key);
        mineExhaustionTicks_.erase(key);
    };

    // 1. Erschoepfte Minen nur abreissen, wenn Produktivitaet == 0% OBWOHL Nahrung in der Mine liegt
    constexpr BuildingType mineTypes[] = {
      BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine, BuildingType::GraniteMine};

    for(const BuildingType mType : mineTypes)
    {
        for(const nobUsual* mine : aii.getBuildings(mType))
        {
            if(!mine)
                continue;

            const MapPoint pos = mine->getPos();
            const unsigned key = encode(pos);
            activeTrackedKeys.insert(key);

            const unsigned short prod = mine->getProductivity();
            const unsigned foodInMine = static_cast<unsigned>(mine->getNumWares(0))
                                        + static_cast<unsigned>(mine->getNumWares(1))
                                        + static_cast<unsigned>(mine->getNumWares(2));

            if(prod > 0)
            {
                mineExhaustionTicks_.erase(key);
            } else if(foodInMine > 0)
            {
                const unsigned ticks = ++mineExhaustionTicks_[key];
                if(ticks >= 10u)
                {
                    demolishWithStubFlag(mine, key);
                    activeTrackedKeys.erase(key);
                }
            }
        }
    }

    // 2. Erschoepfte Steinbrueche ohne verbleibende Granitfelsen im Arbeitsradius abreissen
    for(const nobUsual* quarry : aii.getBuildings(BuildingType::Quarry))
    {
        if(!quarry)
            continue;

        const MapPoint pos = quarry->getPos();
        const unsigned key = encode(pos);
        activeTrackedKeys.insert(key);

        const auto [it, inserted] = buildingFirstSeenGF_.emplace(key, currentGF);
        const unsigned age = currentGF - it->second;
        if(inserted || age < 90u)
            continue;

        bool hasGraniteLeft = false;
        for(const MapPoint pt : gwb.getPointsInRadius(pos, 7))
        {
            if(aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
            {
                hasGraniteLeft = true;
                break;
            }
        }

        if(!hasGraniteLeft)
        {
            demolishWithStubFlag(quarry, key);
            activeTrackedKeys.erase(key);
        }
    }

    // 3. Veraltete Tracking-Eintraege bereinigen
    for(auto it = buildingFirstSeenGF_.begin(); it != buildingFirstSeenGF_.end();)
    {
        if(activeTrackedKeys.find(it->first) == activeTrackedKeys.end())
            it = buildingFirstSeenGF_.erase(it);
        else
            ++it;
    }

    for(auto it = mineExhaustionTicks_.begin(); it != mineExhaustionTicks_.end();)
    {
        if(activeTrackedKeys.find(it->first) == activeTrackedKeys.end())
            it = mineExhaustionTicks_.erase(it);
        else
            ++it;
    }

    // 4. Verwaiste Sackgassen-Fahnen ohne Gebaeude und ohne Strassenanschluss entfernen
    for(const noFlag* flag : collectFlags(aii))
    {
        if(!flag || countFlagRoutes(flag) > 0)
            continue;

        const MapPoint nw = gwb.getNeighbour(flag->getPos(), Direction::NorthWest);
        const bool hasBuildingNW = nw.isValid()
                                   && (aii.isObjectTypeOnNode(nw, NodalObjectType::Building)
                                       || aii.isObjectTypeOnNode(nw, NodalObjectType::Buildingsite));
        if(!hasBuildingNW)
            aii.DestroyFlag(flag);
    }
}

void SmartFairAI::manageStorehouses()
{
    const nobBaseWarehouse* hq = nullptr;
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh && wh->getBuildingType() == BuildingType::Headquarters)
        {
            hq = wh;
            break;
        }
    }

    constexpr GoodType hqOnlyGoods[] = {GoodType::Sword,
                                        GoodType::ShieldRomans,
                                        GoodType::ShieldVikings,
                                        GoodType::ShieldAfricans,
                                        GoodType::ShieldJapanese,
                                        GoodType::Beer};

    const auto stopAndSend = InventorySetting(static_cast<EInventorySetting>(
      static_cast<uint8_t>(EInventorySetting::Stop) | static_cast<uint8_t>(EInventorySetting::Send)));
    const auto allowNormal = InventorySetting(static_cast<EInventorySetting>(0));

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;

        const bool isSecondaryWarehouse = (hq != nullptr && wh->getBuildingType() != BuildingType::Headquarters);
        const InventorySetting desired = isSecondaryWarehouse ? stopAndSend : allowNormal;

        for(const GoodType good : hqOnlyGoods)
        {
            if(wh->getInventorySetting(good) != desired)
                aii.SetInventorySetting(wh->getPos(), good, desired);
        }
    }
}

// ============================================================================
// 4. FAHNEN-SPLITTING, BAUERNHOF-SCHUTZ & STRASSENNETZ-ANBINDUNG
// ============================================================================

void SmartFairAI::ensureBuildingSitesConnected(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const std::vector<const noFlag*> connectedFlags = collectFlags(aii);
    std::unordered_set<unsigned> connectedFlagKeys;
    connectedFlagKeys.reserve(connectedFlags.size());
    for(const noFlag* flag : connectedFlags)
    {
        if(flag)
            connectedFlagKeys.insert(encode(flag->getPos()));
    }

    std::unordered_set<unsigned> activeUnconnectedSites;
    unsigned reconnectAttempts = 0;
    constexpr unsigned maxReconnectAttemptsPerTick = 4u;

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;

        const MapPoint sitePos = site->getPos();
        const MapPoint flagPos = gwb.getNeighbour(sitePos, Direction::SouthEast);
        if(!flagPos.isValid())
            continue;

        const unsigned flagKey = encode(flagPos);
        if(connectedFlagKeys.find(flagKey) != connectedFlagKeys.end())
            continue;

        const unsigned siteKey = encode(sitePos);
        activeUnconnectedSites.insert(siteKey);
        const auto it = unconnectedSiteFirstSeenGF_.emplace(siteKey, currentGF).first;
        const unsigned unconnectedDuration = currentGF - it->second;

        if(reconnectAttempts >= maxReconnectAttemptsPerTick)
            continue;

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            aii.SetFlag(flagPos);
            ++reconnectAttempts;
            continue;
        }

        ++reconnectAttempts;
        if(!connectBuildingToRoadNetwork(sitePos, true) && unconnectedDuration >= 750u)
        {
            const noBase* flagObj = gwb.getNO(flagPos);
            const noFlag* stubFlag =
              (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;

            aii.DestroyBuilding(sitePos);
            if(stubFlag && countFlagRoutes(stubFlag) <= 1)
                aii.DestroyFlag(stubFlag);

            unconnectedSiteFirstSeenGF_.erase(siteKey);
            activeUnconnectedSites.erase(siteKey);
        }
    }

    for(auto it = unconnectedSiteFirstSeenGF_.begin(); it != unconnectedSiteFirstSeenGF_.end();)
    {
        if(activeUnconnectedSites.find(it->first) == activeUnconnectedSites.end())
            it = unconnectedSiteFirstSeenGF_.erase(it);
        else
            ++it;
    }

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || reconnectAttempts >= maxReconnectAttemptsPerTick)
            break;

        const MapPoint flagPos = gwb.getNeighbour(mil->getPos(), Direction::SouthEast);
        if(!flagPos.isValid())
            continue;

        if(connectedFlagKeys.find(encode(flagPos)) == connectedFlagKeys.end())
        {
            ++reconnectAttempts;
            connectBuildingToRoadNetwork(mil->getPos(), true);
        }
    }
}

void SmartFairAI::optimizeRoadFlags()
{
    std::unordered_set<const RoadSegment*> visitedSegments;

    unsigned flagsPlacedThisTick = 0;
    constexpr unsigned maxFlagsPerTick = 3;

    for(const noFlag* flag : collectFlags(aii))
    {
        if(flagsPlacedThisTick >= maxFlagsPerTick)
            break;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = flag->getRoute(dir);
            if(!seg || seg->getF1() != flag || !visitedSegments.insert(seg).second)
                continue;

            const unsigned length = seg->getLength();
            if(length < 4)
                continue;

            const unsigned targetStep = length / 2;
            MapPoint curPos = flag->getPos();

            for(unsigned step = 0; step < targetStep; ++step)
                curPos = gwb.getNeighbour(curPos, seg->getRoute(step));

            if(canSafelyPlaceSplitFlag(curPos))
            {
                if(aii.SetFlag(curPos))
                {
                    ++flagsPlacedThisTick;
                    if(flagsPlacedThisTick >= maxFlagsPerTick)
                        break;
                }
            }
        }
    }
}

bool SmartFairAI::hasAdjacentFlag(MapPoint pos) const
{
    for(const Direction dir : helpers::EnumRange<Direction>{})
    {
        const MapPoint nb = gwb.getNeighbour(pos, dir);
        if(nb.isValid() && aii.isObjectTypeOnNode(nb, NodalObjectType::Flag))
            return true;
    }
    return false;
}

bool SmartFairAI::isNearAnyFarm(MapPoint pos, unsigned radius) const
{
    if(!pos.isValid())
        return false;

    for(const nobUsual* farm : aii.getBuildings(BuildingType::Farm))
    {
        if(!farm)
            continue;
        const MapPoint farmPos = farm->getPos();
        const MapPoint farmFlag = gwb.getNeighbour(farmPos, Direction::SouthEast);
        if(pos != farmFlag && gwb.calcDistance(pos, farmPos) <= radius)
            return true;
    }

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Farm)
            continue;
        const MapPoint farmPos = site->getPos();
        const MapPoint farmFlag = gwb.getNeighbour(farmPos, Direction::SouthEast);
        if(pos != farmFlag && gwb.calcDistance(pos, farmPos) <= radius)
            return true;
    }

    return false;
}

bool SmartFairAI::isRoadPathSafeForFarms(MapPoint startFlagPos, MapPoint endFlagPos,
                                        const std::vector<Direction>& route) const
{
    MapPoint cur = startFlagPos;
    for(const Direction dir : route)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid())
            return false;
        if(cur == endFlagPos)
            break;
        if(isNearAnyFarm(cur, 2))
            return false;
    }
    return true;
}

bool SmartFairAI::canSafelyPlaceSplitFlag(MapPoint pos) const
{
    if(!pos.isValid() || !aii.isOwnTerritory(pos))
        return false;

    if(hasAdjacentFlag(pos))
        return false;

    if(isNearAnyFarm(pos, 2))
        return false;

    const MapPoint nwNeighbour = gwb.getNeighbour(pos, Direction::NorthWest);
    if(nwNeighbour.isValid())
    {
        const BuildingQuality bq = aii.getBuildingQuality(nwNeighbour);
        if(bq == BuildingQuality::Castle || bq == BuildingQuality::Harbor)
            return false;
    }

    return true;
}

bool SmartFairAI::connectBuildingToRoadNetwork(MapPoint buildingPos, bool allowFallback)
{
    const MapPoint flagPos = gwb.getNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return false;

    if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        aii.SetFlag(flagPos);
        return false;
    }

    for(const noFlag* netFlag : collectFlags(aii))
    {
        if(netFlag && netFlag->getPos() == flagPos)
            return true;
    }

    const unsigned searchRadius = allowFallback ? 32u : 22u;
    auto pathOpt = findShortestRoadToNetwork(flagPos, searchRadius, true);
    if(!pathOpt.has_value() && allowFallback)
        pathOpt = findShortestRoadToNetwork(flagPos, searchRadius, false);

    if(!pathOpt.has_value() || pathOpt->route.empty())
        return false;

    aii.BuildRoad(flagPos, false, pathOpt->route);

    if(pathOpt->route.size() >= 4)
    {
        MapPoint midPos = flagPos;
        const size_t half = pathOpt->route.size() / 2;
        for(size_t i = 0; i < half; ++i)
            midPos = gwb.getNeighbour(midPos, pathOpt->route[i]);

        if(canSafelyPlaceSplitFlag(midPos))
            aii.SetFlag(midPos);
    }

    return true;
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck) const
{
    struct FlagDist
    {
        MapPoint pos;
        unsigned approxDist;
    };

    std::vector<FlagDist> candidateFlags;
    for(const noFlag* flag : collectFlags(aii))
    {
        const MapPoint fPos = flag->getPos();
        if(fPos == startFlagPos)
            continue;

        const unsigned d = gwb.calcDistance(startFlagPos, fPos);
        if(d <= maxLength)
            candidateFlags.push_back({fPos, d});
    }

    std::stable_sort(candidateFlags.begin(), candidateFlags.end(),
                     [](const FlagDist& a, const FlagDist& b) { return a.approxDist < b.approxDist; });

    const size_t maxChecks = std::min<size_t>(candidateFlags.size(), strictFarmCheck ? 10u : 16u);
    std::optional<RoadPathResult> bestResult;
    unsigned bestLen = maxLength + 1;

    for(size_t i = 0; i < maxChecks; ++i)
    {
        if(candidateFlags[i].approxDist >= bestLen)
            break;

        std::vector<Direction> route;
        unsigned length = 0;
        if(aii.findFreePathForNewRoad(startFlagPos, candidateFlags[i].pos, &route, &length))
        {
            const bool farmSafe =
              !strictFarmCheck || isRoadPathSafeForFarms(startFlagPos, candidateFlags[i].pos, route);
            if(!route.empty() && length < bestLen && farmSafe)
            {
                bestLen = length;
                bestResult = RoadPathResult{candidateFlags[i].pos, std::move(route)};
            }
        }
    }

    return bestResult;
}

// ============================================================================
// 5. RESSOURCEN-BEWERTUNG & MULTI-KRITERIEN BAUPLATZ-SCORING
// ============================================================================

double SmartFairAI::scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco) const
{
    if(type != BuildingType::Farm)
    {
        const MapPoint flagPos = gwb.getNeighbour(pos, Direction::SouthEast);
        if(isNearAnyFarm(pos, 2) || isNearAnyFarm(flagPos, 2))
            return -1.0;
    }

    double rawUtility = 0.0;

    switch(type)
    {
        case BuildingType::Woodcutter:
            rawUtility = evaluateWoodcutterSite(pos);
            break;
        case BuildingType::Forester:
            rawUtility = evaluateForesterSite(pos);
            break;
        case BuildingType::Quarry:
            rawUtility = evaluateQuarrySite(pos);
            break;
        case BuildingType::Fishery:
            rawUtility = evaluateFisherySite(pos);
            break;
        case BuildingType::Hunter:
            rawUtility = evaluateHunterSite(pos);
            break;
        case BuildingType::Farm:
            rawUtility = evaluateFarmSite(pos);
            break;
        case BuildingType::Well:
        case BuildingType::Mill:
        case BuildingType::Bakery:
        case BuildingType::PigFarm:
        case BuildingType::Slaughterhouse:
        case BuildingType::Brewery:
            rawUtility = evaluateFoodProcessingSite(pos, type);
            break;
        case BuildingType::CoalMine:
        case BuildingType::IronMine:
        case BuildingType::GraniteMine:
        case BuildingType::GoldMine:
            rawUtility = evaluateMineSite(pos, type);
            break;
        case BuildingType::Ironsmelter:
        case BuildingType::Armory:
        case BuildingType::Metalworks:
        case BuildingType::Mint:
            rawUtility = evaluateIndustrySite(pos, type);
            break;
        case BuildingType::Catapult:
            rawUtility = evaluateCatapultSite(pos);
            break;
        case BuildingType::Storehouse:
            rawUtility = evaluateStorehouseSite(pos);
            break;
        case BuildingType::Barracks:
        case BuildingType::Guardhouse:
        case BuildingType::Watchtower:
        case BuildingType::Fortress:
            rawUtility = evaluateMilitarySite(pos, type);
            break;
        case BuildingType::Sawmill:
            rawUtility = 45.0;
            break;
        default:
            rawUtility = 20.0;
            break;
    }

    if(rawUtility <= 0.0)
        return -1.0;

    const double roadPenalty = computeRoadConnectionPenalty(pos);
    if(roadPenalty >= 900.0)
        return -1.0;

    const double footprintPenalty = computeFootprintOpportunityPenalty(pos, type);
    const double scarcityBoost = (eco.boards < 6 && type == BuildingType::Woodcutter) ? 1.25 : 1.0;

    return (rawUtility * scarcityBoost) - roadPenalty - footprintPenalty;
}

double SmartFairAI::evaluateWoodcutterSite(MapPoint pos) const
{
    double treeScore = 0.0;
    unsigned treeCount = 0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 7))
    {
        if(pt == pos)
            continue;

        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Tree))
        {
            const unsigned dist = gwb.calcDistance(pos, pt);
            treeScore += 5.0 / (1.0 + 0.30 * dist);
            ++treeCount;
        }
    }

    if(treeCount < 4)
        return -1.0;

    double overlapPenalty = 0.0;
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 6))
    {
        if(aii.isBuildingOnNode(pt, BuildingType::Woodcutter))
            overlapPenalty += 28.0;
        else if(aii.isBuildingOnNode(pt, BuildingType::Farm))
            overlapPenalty += 40.0;
    }

    return treeScore - overlapPenalty;
}

double SmartFairAI::evaluateForesterSite(MapPoint pos) const
{
    unsigned plantableTiles = 0;
    unsigned nearbyWoodcutters = 0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 6))
    {
        if(pt == pos)
            continue;

        if(aii.isBuildingOnNode(pt, BuildingType::Woodcutter))
            ++nearbyWoodcutters;
        else if(aii.isBuildingOnNode(pt, BuildingType::Farm))
            return -1.0;

        const bool isFree = aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing);
        if(isFree && aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
            ++plantableTiles;
    }

    if(nearbyWoodcutters == 0 || plantableTiles < 14)
        return -1.0;

    return static_cast<double>(plantableTiles) * 1.4 + static_cast<double>(nearbyWoodcutters) * 18.0;
}

double SmartFairAI::evaluateQuarrySite(MapPoint pos) const
{
    double graniteScore = 0.0;
    unsigned graniteNodes = 0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 7))
    {
        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
        {
            const unsigned dist = gwb.calcDistance(pos, pt);
            graniteScore += 14.0 / (1.0 + 0.25 * dist);
            ++graniteNodes;
        }
    }

    if(graniteNodes < 2)
        return -1.0;

    return graniteScore;
}

double SmartFairAI::evaluateFisherySite(MapPoint pos) const
{
    const int fishRating = aii.getResourceRating(pos, AIResource::Fish);
    if(fishRating <= 0)
        return -1.0;

    if(aii.isBuildingNearby(BuildingType::Fishery, pos, 6))
        return -1.0;

    return static_cast<double>(fishRating) * 2.5;
}

double SmartFairAI::evaluateHunterSite(MapPoint pos) const
{
    if(aii.isBuildingNearby(BuildingType::Hunter, pos, 8))
        return -1.0;

    unsigned animalCount = 0;
    unsigned treeCount = 0;
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 9))
    {
        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Tree))
            ++treeCount;

        for(const noBase& fig : gwb.getFigures(pt))
        {
            if(fig.getGOT() == GO_Type::Animal)
                ++animalCount;
        }
    }

    if(animalCount == 0 && treeCount < 8)
        return -1.0;

    return static_cast<double>(animalCount) * 16.0 + static_cast<double>(treeCount) * 0.9;
}

double SmartFairAI::evaluateFarmSite(MapPoint pos) const
{
    if(isNearAnyFarm(pos, 5))
        return -1.0;

    unsigned arableRadius3 = 0;
    unsigned arableRadius2 = 0;
    const MapPoint ownFlag = gwb.getNeighbour(pos, Direction::SouthEast);

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 3))
    {
        if(pt == pos || pt == ownFlag)
            continue;

        const bool isFree = aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing);
        if(isFree && aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
        {
            ++arableRadius3;
            if(gwb.calcDistance(pos, pt) <= 2)
                ++arableRadius2;
        }
    }

    if(arableRadius3 < 12 || arableRadius2 < 9)
        return -1.0;

    return static_cast<double>(arableRadius3) * 4.5 + static_cast<double>(arableRadius2) * 3.5;
}

double SmartFairAI::evaluateFoodProcessingSite(MapPoint pos, BuildingType type) const
{
    double synergyScore = 30.0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 8))
    {
        if(pt == pos)
            continue;

        const unsigned dist = gwb.calcDistance(pos, pt);
        const double proximityBonus = 18.0 / (1.0 + 0.25 * dist);
        const bool nearMill = aii.isBuildingOnNode(pt, BuildingType::Mill);
        const bool nearWell = aii.isBuildingOnNode(pt, BuildingType::Well);

        if(aii.isBuildingOnNode(pt, BuildingType::Farm))
        {
            if(dist >= 3)
                synergyScore += proximityBonus * 1.6;
        } else if(type == BuildingType::Bakery && (nearMill || nearWell))
            synergyScore += proximityBonus * 1.4;
        else if(type == BuildingType::Slaughterhouse && aii.isBuildingOnNode(pt, BuildingType::PigFarm))
            synergyScore += proximityBonus * 1.6;
        else if((type == BuildingType::PigFarm || type == BuildingType::Brewery) && nearWell)
            synergyScore += proximityBonus * 1.3;
    }

    return synergyScore;
}

double SmartFairAI::evaluateMineSite(MapPoint pos, BuildingType mineType) const
{
    double signScore = 0.0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 3))
    {
        unsigned foundAmount = 0;
        if(hasExploredSignWithResource(pt, mineType, foundAmount) && foundAmount > 0)
        {
            const unsigned dist = gwb.calcDistance(pos, pt);
            signScore += (static_cast<double>(foundAmount) * 14.0) / (1.0 + 0.4 * dist);
        }
    }

    if(signScore <= 0.0)
        return -1.0;

    if(aii.isBuildingNearby(mineType, pos, 4))
        signScore -= 45.0;

    return signScore;
}

double SmartFairAI::evaluateIndustrySite(MapPoint pos, BuildingType type) const
{
    double logisticsScore = 35.0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 10))
    {
        if(pt == pos)
            continue;

        const unsigned dist = gwb.calcDistance(pos, pt);
        const double bonus = 16.0 / (1.0 + 0.25 * dist);

        if(type == BuildingType::Mint)
        {
            if(aii.isBuildingOnNode(pt, BuildingType::GoldMine) || aii.isBuildingOnNode(pt, BuildingType::CoalMine))
                logisticsScore += bonus * 1.5;
        } else
        {
            if(aii.isBuildingOnNode(pt, BuildingType::CoalMine) || aii.isBuildingOnNode(pt, BuildingType::IronMine))
                logisticsScore += bonus * 1.4;
            else if(aii.isBuildingOnNode(pt, BuildingType::Ironsmelter))
                logisticsScore += bonus * 1.3;
        }
    }

    return logisticsScore;
}

double SmartFairAI::evaluateCatapultSite(MapPoint pos) const
{
    if(aii.isBuildingNearby(BuildingType::Catapult, pos, 8))
        return -1.0;

    double targetScore = 0.0;
    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        if(!enemyMil)
            continue;
        const unsigned dist = gwb.calcDistance(pos, enemyMil->getPos());
        if(dist <= 15)
            targetScore += (20.0 - static_cast<double>(dist)) * 4.0;
    }

    if(targetScore <= 0.0)
        return -1.0;

    return targetScore;
}

double SmartFairAI::evaluateStorehouseSite(MapPoint pos) const
{
    const unsigned distToExistingWH = distanceToNearestStorehouse(pos);
    if(distToExistingWH < 20)
        return -1.0;

    unsigned nearbyActiveBuildings = 0;
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 10))
    {
        const bool hasBuilding = aii.isObjectTypeOnNode(pt, NodalObjectType::Building);
        const bool hasSite = aii.isObjectTypeOnNode(pt, NodalObjectType::Buildingsite);
        if(hasBuilding || hasSite)
            ++nearbyActiveBuildings;
    }

    if(nearbyActiveBuildings < 3)
        return -1.0;

    return static_cast<double>(distToExistingWH) * 2.0 + static_cast<double>(nearbyActiveBuildings) * 6.0;
}

double SmartFairAI::evaluateMilitarySite(MapPoint pos, BuildingType type) const
{
    const bool isFrontline = isFrontlineBuilding(pos);

    // Sonderrolle A: Ausbildungsburg im Hinterland (1 Burg nahe HQ & Muenzpraegerei zur Gold-Aufwertung)
    if(type == BuildingType::Fortress && !isFrontline)
    {
        if(countBacklandFortresses() > 0)
            return -1.0;

        // Nicht direkt neben bestehende Militaergebaeude quetschen
        for(const MapPoint pt : gwb.getPointsInRadius(pos, 4))
        {
            if(pt == pos)
                continue;
            const noBase* obj = gwb.getNO(pt);
            if(obj && (obj->getType() == NodalObjectType::Building || obj->getType() == NodalObjectType::Buildingsite))
            {
                const BuildingType bt = static_cast<const noBaseBuilding*>(obj)->getBuildingType();
                if(BuildingProperties::isMilitary(bt))
                    return -1.0;
            }
        }

        const unsigned distWH = distanceToNearestStorehouse(pos);
        if(distWH > 22)
            return -1.0;

        double trainingScore = 110.0 - static_cast<double>(distWH) * 2.5;
        for(const MapPoint pt : gwb.getPointsInRadius(pos, 14))
        {
            if(aii.isBuildingOnNode(pt, BuildingType::Mint))
            {
                const unsigned dMint = gwb.calcDistance(pos, pt);
                trainingScore += 45.0 / (1.0 + 0.2 * dMint);
            }
        }
        return trainingScore;
    }

    // Sonderrolle B & Standard: Grenz-Festung / Wachturm / Expansions-Militaer
    unsigned captureRadius = 8;
    if(type == BuildingType::Guardhouse)
        captureRadius = 9;
    else if(type == BuildingType::Watchtower)
        captureRadius = 11;
    else if(type == BuildingType::Fortress)
        captureRadius = 13;

    unsigned newlyClaimedLand = 0;
    unsigned visibleGraniteCount = 0;
    unsigned mineableNodeCount = 0;
    double exploredOreBonus = 0.0;
    double enemyPressureBonus = 0.0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, captureRadius))
    {
        const MapNode& node = gwb.getNode(pt);

        if(node.owner == 0)
            ++newlyClaimedLand;

        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
            ++visibleGraniteCount;

        if(aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine)
            ++mineableNodeCount;

        unsigned resAmount = 0;
        bool ironOrCoal = hasExploredSignWithResource(pt, BuildingType::IronMine, resAmount);
        if(!ironOrCoal)
            ironOrCoal = hasExploredSignWithResource(pt, BuildingType::CoalMine, resAmount);

        if(ironOrCoal)
            exploredOreBonus += 14.0 * resAmount;
        else if(hasExploredSignWithResource(pt, BuildingType::GoldMine, resAmount))
            exploredOreBonus += 18.0 * resAmount;

        if(node.owner != 0 && node.owner != playerId + 1u && aii.isVisible(pt))
            enemyPressureBonus += 3.5;
    }

    const bool isStronghold = (type == BuildingType::Fortress || type == BuildingType::Watchtower);

    // Abstand zu eigenen Militaergebaeuden pruefen
    const unsigned checkRadius = isStronghold ? 12u : 5u;
    for(const MapPoint pt : gwb.getPointsInRadius(pos, checkRadius))
    {
        if(pt == pos)
            continue;
        const noBase* obj = gwb.getNO(pt);
        if(!obj || (obj->getType() != NodalObjectType::Building && obj->getType() != NodalObjectType::Buildingsite))
            continue;

        const BuildingType bt = static_cast<const noBaseBuilding*>(obj)->getBuildingType();
        if(!BuildingProperties::isMilitary(bt))
            continue;

        const unsigned dist = gwb.calcDistance(pos, pt);
        if(isStronghold)
        {
            // Keine zwei Festungen/Wachtuerme direkt nebeneinander bauen
            if(bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
                return -1.0;
            // Kleine Baracken an der Front duerfen durch eine Grenz-Burg abgeloest werden (Mindestabstand 3)
            if(dist < 3)
                return -1.0;
        } else if(dist <= 5)
        {
            return -1.0;
        }
    }

    if(newlyClaimedLand < 6 && exploredOreBonus <= 0.0 && enemyPressureBonus <= 0.0)
        return -1.0;

    double militaryScore = static_cast<double>(newlyClaimedLand) * 1.3;
    militaryScore += static_cast<double>(visibleGraniteCount) * 2.5;
    militaryScore += static_cast<double>(mineableNodeCount) * 1.8;
    militaryScore += exploredOreBonus + enemyPressureBonus;

    if(isStronghold && isFrontline)
        militaryScore += 35.0;

    return militaryScore;
}

// ============================================================================
// 6. MILITAER-OEKONOMIE, SOLDATEN-ROTATION, ANGRIFFE & KARTENABFRAGEN
// ============================================================================

void SmartFairAI::manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    // Verbundene Fahnen einmalig sammeln, um gekappte Burgen nicht versehentlich zu leeren
    const std::vector<const noFlag*> connectedFlags = collectFlags(aii);
    std::unordered_set<const noFlag*> connectedFlagSet(connectedFlags.begin(), connectedFlags.end());
    const auto isConnectedToNetwork = [&](const nobMilitary* mil) {
        const noFlag* flag = mil ? mil->getFlag() : nullptr;
        return flag != nullptr && connectedFlagSet.find(flag) != connectedFlagSet.end();
    };

    const auto readMilitarySettings = [&]() {
        MilitarySettings settings{};
        const GamePlayer& player = gwb.getPlayer(playerId);
        for(unsigned i = 0; i < settings.size(); ++i)
            settings[i] = player.getMilitarySetting(i);
        return settings;
    };

    const Inventory& inv = aii.getInventory();
    const unsigned upgradableSoldiersInStock = inv.people[Job::Private] + inv.people[Job::PrivateFirstClass]
                                               + inv.people[Job::Sergeant] + inv.people[Job::Officer];

    const nobMilitary* trainingFortress = findTrainingFortress();
    const MilitarySettings currentSettings = readMilitarySettings();
    MilitarySettings desiredSettings = currentSettings;
    MilitarySettings lastSentSettings = currentSettings;

    // 1. Ausbildungsburg im Hinterland: Gold-Aufwertung & Rotation (Generaele raus, Rekruten rein)
    if(trainingFortress != nullptr)
    {
        unsigned stationed = 0;
        unsigned generals = 0;
        for(const nofPassiveSoldier& soldier : trainingFortress->getTroops())
        {
            ++stationed;
            if(soldier.getRank() >= 4)
                ++generals;
        }

        // Muenzen nur zulassen, solange noch nicht alle stationierten Soldaten Generaele sind
        const bool needsCoins = (stationed > 0 && generals < stationed);
        if(trainingFortress->isGoldDisabled() == needsCoins)
            aii.SetCoinsAllowed(trainingFortress, needsCoins);

        if(trainingFortressRefilling_)
        {
            desiredSettings[0] = 0;  // Schwache zuerst nachruecken lassen
            desiredSettings[1] = 10; // Maximale Besatzung im Hinterland

            const bool refillDone = (stationed >= 7 && generals <= 1);
            const bool refillTimedOut = (currentGF - trainingRefillStartGF_) >= 600u;
            if(refillDone || refillTimedOut)
            {
                trainingFortressRefilling_ = false;
                desiredSettings[0] = 10;
            }
        } else
        {
            desiredSettings[0] = 10;
            desiredSettings[1] = 10;

            const bool batchGraduated = (stationed >= 4 && generals == stationed) || (generals >= 7);
            const bool noGoldLeftToUpgrade =
              (generals >= 2 && eco.coins == 0 && eco.gold == 0 && eco.goldMines == 0);
            const bool noSoldiersOutside = (trainingFortress->getNumTroops() == stationed);

            if((batchGraduated || noGoldLeftToUpgrade) && upgradableSoldiersInStock >= 4 && noSoldiersOutside
               && !trainingFortress->isUnderAttack() && isConnectedToNetwork(trainingFortress))
            {
                desiredSettings[0] = 0;
                desiredSettings[1] = 10;
                desiredSettings[2] = 10;
                if(desiredSettings != lastSentSettings)
                {
                    aii.ChangeMilitary(desiredSettings);
                    lastSentSettings = desiredSettings;
                }

                const MapPoint fortPos = trainingFortress->getPos();
                aii.SendSoldiersHome(fortPos);
                aii.OrderNewSoldiers(fortPos);

                trainingFortressRefilling_ = true;
                trainingRefillStartGF_ = currentGF;
            }
        }
    } else
    {
        trainingFortressRefilling_ = false;
        desiredSettings[0] = 10;
    }

    desiredSettings[2] = 10; // Maximale Besatzung an der Grenze sicherstellen

    if(desiredSettings != lastSentSettings)
        aii.ChangeMilitary(desiredSettings);

    // 2. Front-Militaergebaeude: Muenzen fokussieren, Generaele einrotieren & veraltete Baracken abloesen
    const bool trainingUsesCoins = (trainingFortress != nullptr && !trainingFortress->isGoldDisabled());
    bool rotatedFrontThisTick = false;
    bool demolishedBarracksThisTick = false;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil == trainingFortress)
            continue;

        const MapPoint pos = mil->getPos();
        const BuildingType bt = mil->getBuildingType();
        const bool frontline = isFrontlineBuilding(pos);
        const bool isStronghold = (bt == BuildingType::Fortress || bt == BuildingType::Watchtower);

        // Muenzen an der Front nur an Burgen/Wachtuerme geben (und nur bei Muenz-Ueberschuss oder ohne Ausbildungsburg)
        const bool shouldReceiveCoins = frontline && isStronghold && (!trainingUsesCoins || eco.coins >= 3);
        if(mil->isGoldDisabled() == shouldReceiveCoins)
            aii.SetCoinsAllowed(mil, shouldReceiveCoins);

        // Fertige Generaele aus dem HQ gegen schwache Soldaten in sicheren Grenz-Burgen/Wachtuermen tauschen
        if(!rotatedFrontThisTick && !trainingFortressRefilling_ && frontline && isStronghold && !mil->isUnderAttack()
           && !mil->isNewBuilt() && isConnectedToNetwork(mil))
        {
            const unsigned key = encode(pos);
            const auto it = frontRotationCooldown_.find(key);
            const bool cooldownReady = (it == frontRotationCooldown_.end() || (currentGF - it->second) >= 1500u);

            if(cooldownReady)
            {
                unsigned stationed = 0;
                unsigned weakSoldiers = 0;
                unsigned generals = 0;
                for(const nofPassiveSoldier& soldier : mil->getTroops())
                {
                    ++stationed;
                    if(soldier.getRank() <= 1)
                        ++weakSoldiers;
                    else if(soldier.getRank() >= 4)
                        ++generals;
                }

                const unsigned cap = getMilitaryBuildingCapacity(bt);
                const bool noSoldiersOutside = (mil->getNumTroops() == stationed);
                // Nur tauschen, wenn genug Generaele im HQ alle frei werdenden Plaetze ersetzen koennen
                if(noSoldiersOutside && stationed >= cap && weakSoldiers >= 3 && generals <= 1
                   && eco.hqGenerals >= (stationed - 1))
                {
                    aii.SendSoldiersHome(pos);
                    aii.OrderNewSoldiers(pos);

                    frontRotationCooldown_[key] = currentGF;
                    rotatedFrontThisTick = true;
                }
            }
        }

        // Veraltete Front-Baracken abreissen, sobald daneben eine fertige Burg/Wachturm mit >= 4 Soldaten steht
        if(!demolishedBarracksThisTick && bt == BuildingType::Barracks && !mil->isUnderAttack() && !mil->isNewBuilt())
        {
            bool replacedByStronghold = false;
            for(const nobMilitary* otherMil : aii.getMilitaryBuildings())
            {
                if(!otherMil || otherMil == mil || otherMil->isNewBuilt())
                    continue;
                const BuildingType otherBt = otherMil->getBuildingType();
                if((otherBt == BuildingType::Fortress || otherBt == BuildingType::Watchtower)
                   && gwb.calcDistance(pos, otherMil->getPos()) <= 6 && otherMil->getTroops().size() >= 4)
                {
                    replacedByStronghold = true;
                    break;
                }
            }

            if(replacedByStronghold)
            {
                const noFlag* flag = mil->getFlag();
                aii.DestroyBuilding(mil);
                if(flag && countFlagRoutes(flag) <= 1)
                    aii.DestroyFlag(flag);
                demolishedBarracksThisTick = true;
            }
        }
    }
}

void SmartFairAI::evaluateTacticalAttacks()
{
    const nobMilitary* bestTarget = nullptr;
    double bestTargetScore = 0.0;

    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        const double score = scoreAttackTarget(enemyMil);
        if(score > bestTargetScore)
        {
            bestTargetScore = score;
            bestTarget = enemyMil;
        }
    }

    if(bestTarget)
    {
        const MapPoint targetPos = bestTarget->getPos();
        const unsigned availableAttackers = countAvailableAttackers(targetPos);
        if(availableAttackers >= 4)
            aii.Attack(targetPos, availableAttackers, true);
    }
}

unsigned SmartFairAI::countAvailableAttackers(MapPoint dest) const
{
    unsigned count = 0;
    for(const nobMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(!myMil || myMil->isUnderAttack() || myMil->isNewBuilt())
            continue;
        count += myMil->getNumSoldiersForAttack(dest);
    }
    return count;
}

double SmartFairAI::scoreAttackTarget(const nobMilitary* enemyMil) const
{
    const MapPoint targetPos = enemyMil->getPos();
    const unsigned availableAttackers = countAvailableAttackers(targetPos);
    const unsigned estimatedDefenders = enemyMil->getNumTroops();
    const BuildingType bt = enemyMil->getBuildingType();

    unsigned minAttackers = 4u;
    unsigned superiorityFactor = 16u; // 1.6x
    double strategicValue = 25.0;

    if(bt == BuildingType::Fortress)
    {
        minAttackers = 12u;
        superiorityFactor = 18u; // 1.8x gegen voll besetzte Feind-Burgen
        strategicValue = 65.0;
    } else if(bt == BuildingType::Watchtower)
    {
        minAttackers = 7u;
        superiorityFactor = 16u;
        strategicValue = 45.0;
    } else if(bt == BuildingType::Guardhouse)
    {
        strategicValue = 32.0;
    }

    if(availableAttackers < minAttackers || availableAttackers * 10 < estimatedDefenders * superiorityFactor)
        return -1.0;

    const double superiorityRatio =
      static_cast<double>(availableAttackers) / std::max(1.0, static_cast<double>(estimatedDefenders));

    return strategicValue * superiorityRatio;
}

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos) const
{
    const MapPoint flagPos = gwb.getNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    if(aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        for(const noFlag* netFlag : collectFlags(aii))
        {
            if(netFlag && netFlag->getPos() == flagPos)
                return 0.0;
        }
    }

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 22, true);
    if(!pathOpt.has_value())
        return 1000.0;

    return static_cast<double>(pathOpt->route.size()) * 2.2;
}

double SmartFairAI::computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const
{
    const BuildingQuality neededSize = BUILDING_SIZE[type];
    const BuildingQuality availableBQ = aii.getBuildingQuality(pos);

    if(availableBQ == BuildingQuality::Castle && neededSize != BuildingQuality::Castle)
    {
        // Grosse Bauplaetze im Kernland fuer die Ausbildungsburg reservieren
        if(isNearCoreEconomy(pos, 14) && type != BuildingType::Farm && type != BuildingType::Storehouse)
            return (neededSize == BuildingQuality::Hut) ? 65.0 : 45.0;

        if(neededSize == BuildingQuality::Hut)
            return 22.0;
        return 10.0;
    }

    return 0.0;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const
{
    outAmount = 0;
    if(!aii.isVisible(pos))
        return false;

    const noSign* sign = getSignAt(gwb, pos);
    if(!sign)
        return false;

    const Resource res = sign->getResource();
    switch(desiredMineType)
    {
        case BuildingType::CoalMine:
            if(!res.has(ResourceType::Coal))
                return false;
            break;
        case BuildingType::IronMine:
            if(!res.has(ResourceType::Iron))
                return false;
            break;
        case BuildingType::GoldMine:
            if(!res.has(ResourceType::Gold))
                return false;
            break;
        case BuildingType::GraniteMine:
            if(!res.has(ResourceType::Granite))
                return false;
            break;
        default: return false;
    }
    outAmount = res.getAmount();
    return outAmount > 0;
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 14))
    {
        if(!aii.isVisible(pt))
            continue;
        const unsigned owner = gwb.getNode(pt).owner;
        if(owner != 0 && owner != playerId + 1u)
            return true;
    }
    return false;
}

bool SmartFairAI::isNearCoreEconomy(MapPoint pos, unsigned radius) const
{
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh && wh->getBuildingType() == BuildingType::Headquarters && gwb.calcDistance(pos, wh->getPos()) <= radius)
            return true;
    }
    for(const nobUsual* mint : aii.getBuildings(BuildingType::Mint))
    {
        if(mint && gwb.calcDistance(pos, mint->getPos()) <= radius)
            return true;
    }
    return false;
}

unsigned SmartFairAI::distanceToNearestStorehouse(MapPoint pos) const
{
    unsigned minDist = std::numeric_limits<unsigned>::max();
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;
        const unsigned d = gwb.calcDistance(pos, wh->getPos());
        if(d < minDist)
            minDist = d;
    }
    return minDist;
}

const std::vector<MapPoint>& SmartFairAI::getOwnedCandidatePoints() const
{
    if(candidateCacheValid_)
        return candidateCache_;

    candidateCache_.clear();
    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    std::unordered_set<unsigned> visited;

    const auto collectAround = [&](MapPoint center, unsigned radius) {
        if(!center.isValid())
            return;
        for(const MapPoint pt : gwb.getPointsInRadius(center, radius))
        {
            if(pt.x >= width || pt.y >= height)
                continue;

            const unsigned key = static_cast<unsigned>(pt.y) * width + pt.x;
            if(visited.insert(key).second)
            {
                if(aii.isOwnTerritory(pt) && aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
                {
                    candidateCache_.push_back(pt);
                }
            }
        }
    };

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh)
            collectAround(wh->getPos(), 18);
    }

    for(const nobBaseMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil)
            collectAround(mil->getPos(), 18);
    }

    candidateCacheValid_ = true;
    return candidateCache_;
}

std::vector<const nobMilitary*> SmartFairAI::findVisibleEnemyMilitaryBuildings() const
{
    std::vector<const nobMilitary*> targets;
    std::unordered_set<const nobMilitary*> seen;

    for(const nobMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(!myMil)
            continue;

        for(const MapPoint pt : gwb.getPointsInRadius(myMil->getPos(), 18))
        {
            if(!aii.isVisible(pt))
                continue;
            const unsigned nodeOwner = gwb.getNode(pt).owner;
            if(nodeOwner == 0 || nodeOwner == playerId + 1u)
                continue;

            const unsigned char targetPlayerIdx = static_cast<unsigned char>(nodeOwner - 1);
            if(!aii.isPlayerAttackable(targetPlayerIdx))
                continue;

            const noBase* obj = gwb.getNO(pt);
            if(obj && obj->getType() == NodalObjectType::Building)
            {
                const BuildingType bt = static_cast<const noBaseBuilding*>(obj)->getBuildingType();
                if(BuildingProperties::isMilitary(bt))
                {
                    const auto* enemyMil = static_cast<const nobMilitary*>(obj);
                    if(!enemyMil->isNewBuilt() && seen.insert(enemyMil).second)
                        targets.push_back(enemyMil);
                }
            }
        }
    }

    return targets;
}
```[cite: 4]
