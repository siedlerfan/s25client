// libs/s25main/ai/SmartFairAI.cpp
#include "SmartFairAI.h"
#include "GamePlayer.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobMilitary.h"
#include "gameData/BuildingProperties.h"
#include "helpers/EnumRange.h"
#include "nodeObjs/noBuildingSite.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noRoadNode.h"
#include "nodeObjs/noSign.h"
#include "nodeObjs/noTree.h"
#include "world/GameWorldBase.h"
#include <algorithm>
#include <cmath>
#include <queue>
#include <unordered_set>

// ============================================================================
// 1. KONSTRUKTOR & HAUPTSCHLEIFE
// ============================================================================

SmartFairAI::SmartFairAI(unsigned char playerId, const GameWorldBase& gwb, AI::Level level)
    : AIPlayer(playerId, gwb, level)
{}

void SmartFairAI::runGF(unsigned gf, bool gfisnwf)
{
    if(gfisnwf || gf % 20 == 0)
    {
        EconomyState eco = analyzeEconomy();
        planNextBuilding(eco);
    }

    if(gf % 35 == 0)
        optimizeRoadFlags();

    if(gf % 50 == 0)
        manageFrontlineCoins();

    if(gf % 60 == 0)
        evaluateTacticalAttacks();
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
    eco.woodcutters = static_cast<unsigned>(aii.getBuildings(BuildingType::Woodcutter).size());
    eco.sawmills = static_cast<unsigned>(aii.getBuildings(BuildingType::Sawmill).size());
    eco.foresters = static_cast<unsigned>(aii.getBuildings(BuildingType::Forester).size());
    eco.quarries = static_cast<unsigned>(aii.getBuildings(BuildingType::Quarry).size());
    eco.farms = static_cast<unsigned>(aii.getBuildings(BuildingType::Farm).size());
    eco.activeConstructionSites = static_cast<unsigned>(aii.getBuildingSites().size());

    // Laufende Baustellen bei der Zählung mitberücksichtigen, damit nicht doppelt gebaut wird
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        switch(site->GetBuildingType())
        {
            case BuildingType::Woodcutter: ++eco.woodcutters; break;
            case BuildingType::Sawmill: ++eco.sawmills; break;
            case BuildingType::Forester: ++eco.foresters; break;
            case BuildingType::Quarry: ++eco.quarries; break;
            case BuildingType::Farm: ++eco.farms; break;
            default: break;
        }
    }

    return eco;
}

void SmartFairAI::planNextBuilding(const EconomyState& eco)
{
    const unsigned maxParallelSites = (eco.boards > 15 && eco.stones > 12) ? 4u : 2u;
    if(eco.activeConstructionSites >= maxParallelSites)
        return;

    BuildingType targetType = BuildingType::Nothing;

    // 1. Strikter Aufbau der autarken Bauwirtschaft (Verhältnis ~ 2 Holzfäller : 1 Sägewerk : 1 Förster)
    if(eco.woodcutters < 2)
        targetType = BuildingType::Woodcutter;
    else if(eco.sawmills < 1)
        targetType = BuildingType::Sawmill;
    else if(eco.quarries < 1)
        targetType = BuildingType::Quarry;
    else if(eco.foresters < 1)
        targetType = BuildingType::Forester;
    else if(eco.woodcutters < 4 && eco.sawmills < 2)
        targetType = (eco.woodcutters <= eco.sawmills * 2) ? BuildingType::Woodcutter : BuildingType::Sawmill;
    else
        // 2. Territoriale Expansion zu Ressourcen (Eisen, Kohle, Granit)
        targetType = BuildingType::Barracks;

    if(!aii.canBuildBuildingtype(targetType))
        return;

    MapPoint bestPos = MapPoint::Invalid();
    double bestScore = 0.0;

    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        const BuildingQuality bq = aii.getBuildingQuality(pt);
        if(bq == BuildingQuality::Nothing || bq == BuildingQuality::Flag)
            continue;

        if(!BuildingProperties::CanBeBuiltOn(targetType, bq))
            continue;

        const double score = scoreBuildingSite(pt, targetType, eco);
        if(score > bestScore)
        {
            bestScore = score;
            bestPos = pt;
        }
    }

    if(bestPos.isValid())
    {
        aii.SetBuildingSite(bestPos, targetType);
        connectBuildingToRoadNetwork(bestPos);
    }
}

// ============================================================================
// 3. FAHNEN-SPLITTING & STRASSENNETZ-ANBINDUNG
// ============================================================================

void SmartFairAI::optimizeRoadFlags()
{
    std::unordered_set<const RoadSegment*> visitedSegments;

    unsigned flagsPlacedThisTick = 0;
    constexpr unsigned maxFlagsPerTick = 3;

    for(const noFlag* flag : player.getBuildingRegister().getFlags())
    {
        if(flagsPlacedThisTick >= maxFlagsPerTick)
            break;
        if(!flag)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = flag->GetRoute(dir);
            if(!seg || visitedSegments.count(seg))
                continue;

            visitedSegments.insert(seg);

            const std::vector<Direction>& route = seg->GetRoute();
            const size_t length = route.size();

            // Erst ab Länge 4 teilen: Dadurch entstehen zwei Segmente der Länge >= 2.
            if(length < 4)
                continue;

            const size_t targetStep = length / 2;
            MapPoint curPos = flag->GetPos();

            for(size_t step = 0; step < targetStep; ++step)
            {
                curPos = gwb.GetNeighbour(curPos, route[step]);
            }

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

bool SmartFairAI::canSafelyPlaceSplitFlag(MapPoint pos) const
{
    if(!pos.isValid() || !aii.isOwnTerritory(pos))
        return false;

    if(aii.getBuildingQuality(pos) == BuildingQuality::Nothing)
        return false;

    // Taktische Schutzregel: Eine Fahne direkt nordwestlich eines freien Großbauplatzes
    // (Castle/Harbor) würde diesen Bauplatz auf Medium/Hut degradieren.
    const MapPoint nwNeighbour = gwb.GetNeighbour(pos, Direction::NorthWest);
    if(nwNeighbour.isValid())
    {
        const BuildingQuality bq = aii.getBuildingQuality(nwNeighbour);
        if(bq == BuildingQuality::Castle || bq == BuildingQuality::Harbor)
            return false;
    }

    return true;
}

void SmartFairAI::connectBuildingToRoadNetwork(MapPoint buildingPos)
{
    const MapPoint flagPos = gwb.GetNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return;

    if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        if(!aii.SetFlag(flagPos))
            return;
    }

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 18);
    if(!pathOpt.has_value() || pathOpt->route.empty())
        return;

    aii.BuildRoad(flagPos, false, pathOpt->route);

    if(pathOpt->route.size() >= 4)
    {
        MapPoint midPos = flagPos;
        const size_t half = pathOpt->route.size() / 2;
        for(size_t i = 0; i < half; ++i)
            midPos = gwb.GetNeighbour(midPos, pathOpt->route[i]);

        if(canSafelyPlaceSplitFlag(midPos))
            aii.SetFlag(midPos);
    }
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength) const
{
    struct QueueNode
    {
        MapPoint pos;
        std::vector<Direction> path;
    };

    std::queue<QueueNode> bfs;
    std::unordered_set<unsigned> visited;

    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * gwb.GetWidth() + p.x; };

    bfs.push({startFlagPos, {}});
    visited.insert(encode(startFlagPos));

    while(!bfs.empty())
    {
        QueueNode current = std::move(bfs.front());
        bfs.pop();

        if(current.path.size() >= maxLength)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint nextPos = gwb.GetNeighbour(current.pos, dir);
            if(!nextPos.isValid() || !aii.isOwnTerritory(nextPos))
                continue;

            // Ziel erreicht: Eine andere bestehende eigene Fahne wurde getroffen
            if(nextPos != startFlagPos && aii.isObjectTypeOnNode(nextPos, NodalObjectType::Flag))
            {
                std::vector<Direction> fullRoute = current.path;
                fullRoute.push_back(dir);
                return RoadPathResult{nextPos, std::move(fullRoute)};
            }

            const unsigned key = encode(nextPos);
            if(visited.count(key))
                continue;

            if(aii.isObjectTypeOnNode(nextPos, NodalObjectType::Nothing))
            {
                visited.insert(key);
                std::vector<Direction> nextPath = current.path;
                nextPath.push_back(dir);
                bfs.push({nextPos, std::move(nextPath)});
            }
        }
    }

    return std::nullopt;
}

// ============================================================================
// 4. RESSOURCEN-BEWERTUNG & MULTI-KRITERIEN BAUPLATZ-SCORING
// ============================================================================

double SmartFairAI::scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco) const
{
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
        case BuildingType::Farm:
            rawUtility = evaluateFarmSite(pos);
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
    const double footprintPenalty = computeFootprintOpportunityPenalty(pos, type);
    const double scarcityBoost = (eco.boards < 6 && type == BuildingType::Woodcutter) ? 1.25 : 1.0;

    return (rawUtility * scarcityBoost) - roadPenalty - footprintPenalty;
}

double SmartFairAI::evaluateWoodcutterSite(MapPoint pos) const
{
    double treeScore = 0.0;
    unsigned treeCount = 0;

    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 7))
    {
        if(pt == pos)
            continue;

        const noBase* obj = gwb.getNO(pt);
        if(obj && obj->getType() == NodalObjectType::Tree)
        {
            const auto* tree = static_cast<const noTree*>(obj);
            if(tree->GetSize() >= 2)
            {
                const unsigned dist = gwb.CalcDistance(pos, pt);
                treeScore += (tree->GetSize() == 3 ? 6.0 : 3.0) / (1.0 + 0.30 * dist);
                ++treeCount;
            }
        }
    }

    if(treeCount < 4)
        return -1.0;

    double overlapPenalty = 0.0;
    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 6))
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

    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 6))
    {
        if(pt == pos)
            continue;

        if(aii.isBuildingOnNode(pt, BuildingType::Woodcutter))
            ++nearbyWoodcutters;
        else if(aii.isBuildingOnNode(pt, BuildingType::Farm))
            return -1.0;

        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing) &&
           aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
            ++plantableTiles;
    }

    if(nearbyWoodcutters == 0 || plantableTiles < 14)
        return -1.0;

    return static_cast<double>(plantableTiles) * 1.4 + static_cast<double>(nearbyWoodcutters) * 18.0;
}

double SmartFairAI::evaluateQuarrySite(MapPoint pos) const
{
    double graniteScore = 0.0;
    unsigned totalStoneUnits = 0;

    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 7))
    {
        const noBase* obj = gwb.getNO(pt);
        if(obj && obj->getType() == NodalObjectType::Granite)
        {
            const auto* granite = static_cast<const noGranite*>(obj);
            const unsigned amount = granite->GetAmount();
            const unsigned dist = gwb.CalcDistance(pos, pt);

            totalStoneUnits += amount;
            graniteScore += (static_cast<double>(amount) * 4.5) / (1.0 + 0.25 * dist);
        }
    }

    if(totalStoneUnits < 12)
        return -1.0;

    return graniteScore;
}

double SmartFairAI::evaluateFarmSite(MapPoint pos) const
{
    unsigned arableTiles = 0;

    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 3))
    {
        if(pt == pos || pt == gwb.GetNeighbour(pos, Direction::SouthEast))
            continue;

        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing) &&
           aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
        {
            ++arableTiles;
        }
    }

    if(arableTiles < 10)
        return -1.0;

    return static_cast<double>(arableTiles) * 5.5;
}

double SmartFairAI::evaluateMilitarySite(MapPoint pos, BuildingType type) const
{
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

    for(const MapPoint pt : gwb.GetPointsInRadius(pos, captureRadius))
    {
        const MapNode& node = gwb.getNode(pt);

        if(node.owner == 0)
            ++newlyClaimedLand;

        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
            ++visibleGraniteCount;

        if(aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine)
            ++mineableNodeCount;

        // NUR bereits durch eigene Geologen erkundete Rohstoffschilder auswerten (kein Map-Hack!)
        ResourceType resType = ResourceType::Nothing;
        unsigned resAmount = 0;
        if(hasExploredSignWithResource(pt, resType, resAmount))
        {
            if(resType == ResourceType::Iron || resType == ResourceType::Coal)
                exploredOreBonus += 14.0 * resAmount;
            else if(resType == ResourceType::Gold)
                exploredOreBonus += 18.0 * resAmount;
        }

        if(node.owner != 0 && node.owner != playerId + 1)
            enemyPressureBonus += 3.5;
    }

    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 5))
    {
        if(pt == pos)
            continue;
        const noBase* obj = gwb.getNO(pt);
        if(obj && (obj->getType() == NodalObjectType::Building || obj->getType() == NodalObjectType::Buildingsite))
        {
            const BuildingType bt = static_cast<const noBaseBuilding*>(obj)->getBuildingType();
            if(BuildingProperties::IsMilitary(bt))
                return -1.0;
        }
    }

    if(newlyClaimedLand < 6 && exploredOreBonus <= 0.0 && enemyPressureBonus <= 0.0)
        return -1.0;

    return static_cast<double>(newlyClaimedLand) * 1.3 +
           static_cast<double>(visibleGraniteCount) * 2.5 +
           static_cast<double>(mineableNodeCount) * 1.5 +
           exploredOreBonus +
           enemyPressureBonus;
}

// ============================================================================
// 5. MILITÄR-ÖKONOMIE, ANGRIFFSFÜHRUNG & KARTENABFRAGEN
// ============================================================================

void SmartFairAI::manageFrontlineCoins()
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;

        const bool shouldReceiveCoins = isFrontlineBuilding(mil->GetPos());
        if(mil->IsGoldDisabled() == shouldReceiveCoins)
        {
            aii.SetCoinsAllowed(mil, shouldReceiveCoins);
        }
    }
}

void SmartFairAI::evaluateTacticalAttacks()
{
    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        if(!enemyMil)
            continue;

        const MapPoint targetPos = enemyMil->GetPos();
        const unsigned availableAttackers = gwb.GetNumSoldiersForAttack(targetPos, playerId);
        const unsigned estimatedDefenders = enemyMil->GetNumTroops();

        // Nur angreifen bei klarer lokaler Überlegenheit (mindestens 1,6-fache Übermacht)
        if(availableAttackers >= 4 && availableAttackers * 10 >= estimatedDefenders * 16)
        {
            aii.Attack(targetPos, availableAttackers, true);
            break;
        }
    }
}

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos) const
{
    const MapPoint flagPos = gwb.GetNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    if(aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        return 0.0;

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 18);
    if(!pathOpt.has_value())
        return 1000.0;

    return static_cast<double>(pathOpt->route.size()) * 2.2;
}

double SmartFairAI::computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const
{
    const BuildingSize neededSize = BuildingProperties::GetSize(type);
    const BuildingQuality availableBQ = aii.getBuildingQuality(pos);

    if(neededSize == BuildingSize::Hut && availableBQ == BuildingQuality::Castle)
        return 22.0;

    if(neededSize == BuildingSize::Medium && availableBQ == BuildingQuality::Castle)
        return 10.0;

    return 0.0;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, ResourceType& outType, unsigned& outAmount) const
{
    const noBase* obj = gwb.getNO(pos);
    if(!obj || obj->getType() != NodalObjectType::Sign)
        return false;

    const auto* sign = static_cast<const noSign*>(obj);
    outType = sign->GetResource().GetType();
    outAmount = sign->GetResource().GetAmount();
    return outType != ResourceType::Nothing && outAmount > 0;
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    for(const MapPoint pt : gwb.GetPointsInRadius(pos, 14))
    {
        const unsigned owner = gwb.getNode(pt).owner;
        if(owner != 0 && owner != playerId + 1)
            return true;
    }
    return false;
}

std::vector<MapPoint> SmartFairAI::getOwnedCandidatePoints() const
{
    std::vector<MapPoint> candidates;
    const unsigned width = gwb.GetWidth();
    const unsigned height = gwb.GetHeight();
    std::unordered_set<unsigned> visited;

    const auto collectAround = [&](MapPoint center, unsigned radius) {
        if(!center.isValid())
            return;
        for(const MapPoint pt : gwb.GetPointsInRadius(center, radius))
        {
            if(pt.x >= width || pt.y >= height)
                continue;

            const unsigned key = static_cast<unsigned>(pt.y) * width + pt.x;
            if(visited.insert(key).second)
            {
                if(aii.isOwnTerritory(pt) && aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
                {
                    candidates.push_back(pt);
                }
            }
        }
    };

    // Startgebiet rund um Hauptquartier und Lagerhäuser einbeziehen
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh)
            collectAround(wh->GetPos(), 16);
    }

    // Alle Militärgebäude und deren Grenzbereich einbeziehen
    for(const nobBaseMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil)
            collectAround(mil->GetPos(), 16);
    }

    return candidates;
}

std::vector<const nobMilitary*> SmartFairAI::findVisibleEnemyMilitaryBuildings() const
{
    std::vector<const nobMilitary*> targets;
    std::unordered_set<const nobMilitary*> seen;

    for(const nobBaseMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(!myMil)
            continue;

        for(const MapPoint pt : gwb.GetPointsInRadius(myMil->GetPos(), 18))
        {
            const unsigned nodeOwner = gwb.getNode(pt).owner;
            if(nodeOwner == 0 || nodeOwner == playerId + 1)
                continue;

            const unsigned char targetPlayerIdx = static_cast<unsigned char>(nodeOwner - 1);
            if(!aii.isPlayerAttackable(targetPlayerIdx))
                continue;

            const noBase* obj = gwb.getNO(pt);
            if(obj && obj->getType() == NodalObjectType::Building)
            {
                const BuildingType bt = static_cast<const noBaseBuilding*>(obj)->getBuildingType();
                if(BuildingProperties::IsMilitary(bt))
                {
                    const auto* enemyMil = static_cast<const nobMilitary*>(obj);
                    if(seen.insert(enemyMil).second)
                        targets.push_back(enemyMil);
                }
            }
        }
    }

    return targets;
}
