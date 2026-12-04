// libs/s25main/ai/SmartFairAI.cpp
#include "SmartFairAI.h"
#include "GamePlayer.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobMilitary.h"
#include "gameData/BuildingProperties.h"
#include "helpers/EnumRange.h"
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

namespace {
unsigned calcHexDistance(const GameWorldBase& world, MapPoint a, MapPoint b)
{
    return world.CalcDistance(a, b);
}

std::vector<MapPoint> getPointsInRadius(const GameWorldBase& world, MapPoint center, unsigned radius)
{
    return world.GetPointsInRadius(center, radius);
}
} // namespace

// ============================================================================
// 1. KONSTRUKTOR, KOMMANDO-ANBINDUNG & HAUPTSCHLEIFE
// ============================================================================

SmartFairAI::SmartFairAI(unsigned playerId, const GameWorldBase& world, AI::Level level)
    : AIPlayer(playerId, world, level)
{}

bool SmartFairAI::AddGC(gc::GameCommandPtr gc)
{
    gcs.push_back(std::move(gc));
    return true;
}

void SmartFairAI::runGF(unsigned gf, bool isFirstGF)
{
    // Entzerrung über Modulo-Ticks, um CPU-Last gering zu halten
    if(isFirstGF || gf % 20 == 0)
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
    const GamePlayer& me = world.GetPlayer(playerId);
    const Inventory& inv = me.GetInventory();
    const BuildingCount& bCounts = me.GetBuildingRegister().GetBuildingNums();

    eco.boards = inv.goods[GoodType::Boards];
    eco.stones = inv.goods[GoodType::Stones];
    eco.woodcutters = bCounts.buildings[BuildingType::Woodcutter];
    eco.sawmills = bCounts.buildings[BuildingType::Sawmill];
    eco.foresters = bCounts.buildings[BuildingType::Forester];
    eco.quarries = bCounts.buildings[BuildingType::Quarry];
    eco.farms = bCounts.buildings[BuildingType::Farm];
    eco.activeConstructionSites = static_cast<unsigned>(me.GetBuildingRegister().GetBuildingSites().size());

    return eco;
}

void SmartFairAI::planNextBuilding(const EconomyState& eco)
{
    // Keine Baustellen-Inflation: Maximal 2 parallele Baustellen im frühen Spiel,
    // damit Bretter und Steine nicht auf zu viele halbfertige Projekte verteilt werden.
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

    MapPoint bestPos = MapPoint::Invalid();
    double bestScore = 0.0;

    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(!world.CanBuildBuilding(pt, targetType, playerId))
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
        SetBuildingSite(bestPos, targetType);
        connectBuildingToRoadNetwork(bestPos);
    }
}

// ============================================================================
// 3. FAHNEN-SPLITTING & STRASSENNETZ-ANBINDUNG
// ============================================================================

void SmartFairAI::optimizeRoadFlags()
{
    const GamePlayer& me = world.GetPlayer(playerId);
    std::unordered_set<const RoadSegment*> visitedSegments;

    unsigned flagsPlacedThisTick = 0;
    constexpr unsigned maxFlagsPerTick = 3;

    for(const noFlag* flag : me.GetBuildingRegister().GetFlags())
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
                curPos = world.GetNeighbour(curPos, route[step]);
            }

            if(canSafelyPlaceSplitFlag(curPos))
            {
                if(SetFlag(curPos))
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
    if(!pos.isValid())
        return false;

    if(world.GetNode(pos).owner != playerId + 1)
        return false;

    if(!world.IsFlagPossible(pos, playerId))
        return false;

    // Taktische Schutzregel: Eine Fahne direkt nordwestlich eines freien Großbauplatzes
    // (Castle/Harbor) würde diesen Bauplatz auf Medium/Hut degradieren.
    const MapPoint nwNeighbour = world.GetNeighbour(pos, Direction::NorthWest);
    if(nwNeighbour.isValid())
    {
        const BuildingQuality bq = world.GetBQ(nwNeighbour, playerId);
        if(bq == BuildingQuality::Castle || bq == BuildingQuality::Harbor)
            return false;
    }

    return true;
}

void SmartFairAI::connectBuildingToRoadNetwork(MapPoint buildingPos)
{
    // Die Gebäudefahne liegt in Siedler 2 immer südöstlich (Direction::SouthEast) des Gebäudes
    const MapPoint flagPos = world.GetNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return;

    if(world.GetNO(flagPos)->GetType() != NodalObjectType::Flag)
    {
        if(!SetFlag(flagPos))
            return;
    }

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 18);
    if(!pathOpt.has_value() || pathOpt->route.empty())
        return;

    BuildRoad(flagPos, false, pathOpt->route);

    // Wenn die neu geplante Straße mindestens 4 Felder lang ist, sofort die
    // Mittelpunktfahne mitbeauftragen
    if(pathOpt->route.size() >= 4)
    {
        MapPoint midPos = flagPos;
        const size_t half = pathOpt->route.size() / 2;
        for(size_t i = 0; i < half; ++i)
            midPos = world.GetNeighbour(midPos, pathOpt->route[i]);

        if(canSafelyPlaceSplitFlag(midPos))
            SetFlag(midPos);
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

    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * world.GetWidth() + p.x; };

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
            const MapPoint nextPos = world.GetNeighbour(current.pos, dir);
            if(!nextPos.isValid())
                continue;

            // Ziel erreicht: Eine andere bestehende eigene Fahne wurde getroffen
            if(nextPos != startFlagPos && world.GetNO(nextPos)->GetType() == NodalObjectType::Flag &&
               world.GetNode(nextPos).owner == playerId + 1)
            {
                std::vector<Direction> fullRoute = current.path;
                fullRoute.push_back(dir);
                return RoadPathResult{nextPos, std::move(fullRoute)};
            }

            const unsigned key = encode(nextPos);
            if(visited.count(key))
                continue;

            if(world.IsRoadAvailable(false, nextPos) && world.GetNode(nextPos).owner == playerId + 1)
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

    for(const MapPoint pt : getPointsInRadius(world, pos, 7))
    {
        if(pt == pos)
            continue;

        const noBase* obj = world.GetNO(pt);
        if(obj && obj->GetType() == NodalObjectType::Tree)
        {
            const auto* tree = static_cast<const noTree*>(obj);
            if(tree->GetSize() >= 2)
            {
                const unsigned dist = calcHexDistance(world, pos, pt);
                treeScore += (tree->GetSize() == 3 ? 6.0 : 3.0) / (1.0 + 0.30 * dist);
                ++treeCount;
            }
        }
    }

    if(treeCount < 4)
        return -1.0;

    double overlapPenalty = 0.0;
    for(const MapPoint pt : getPointsInRadius(world, pos, 6))
    {
        const BuildingType bt = world.GetBuildingTypeAt(pt);
        if(bt == BuildingType::Woodcutter)
            overlapPenalty += 28.0;
        else if(bt == BuildingType::Farm)
            overlapPenalty += 40.0;
    }

    return treeScore - overlapPenalty;
}

double SmartFairAI::evaluateForesterSite(MapPoint pos) const
{
    unsigned plantableTiles = 0;
    unsigned nearbyWoodcutters = 0;

    for(const MapPoint pt : getPointsInRadius(world, pos, 6))
    {
        if(pt == pos)
            continue;

        const BuildingType bt = world.GetBuildingTypeAt(pt);
        if(bt == BuildingType::Woodcutter)
            ++nearbyWoodcutters;
        else if(bt == BuildingType::Farm)
            return -1.0;

        if(world.IsPlantable(pt))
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

    for(const MapPoint pt : getPointsInRadius(world, pos, 7))
    {
        const noBase* obj = world.GetNO(pt);
        if(obj && obj->GetType() == NodalObjectType::Granite)
        {
            const auto* granite = static_cast<const noGranite*>(obj);
            const unsigned amount = granite->GetAmount();
            const unsigned dist = calcHexDistance(world, pos, pt);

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

    for(const MapPoint pt : getPointsInRadius(world, pos, 3))
    {
        if(pt == pos || pt == world.GetNeighbour(pos, Direction::SouthEast))
            continue;

        if(world.GetNO(pt)->GetType() == NodalObjectType::Nothing &&
           world.GetBQ(pt, playerId) != BuildingQuality::Nothing)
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
    unsigned mountainNodeCount = 0;
    double exploredOreBonus = 0.0;
    double enemyPressureBonus = 0.0;

    for(const MapPoint pt : getPointsInRadius(world, pos, captureRadius))
    {
        const MapNode& node = world.GetNode(pt);

        if(node.owner == 0)
            ++newlyClaimedLand;

        const noBase* obj = world.GetNO(pt);
        if(obj && obj->GetType() == NodalObjectType::Granite)
            ++visibleGraniteCount;

        if(world.IsMountain(pt))
            ++mountainNodeCount;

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

    for(const MapPoint pt : getPointsInRadius(world, pos, 5))
    {
        if(pt != pos && BuildingProperties::IsMilitary(world.GetBuildingTypeAt(pt)))
            return -1.0;
    }

    if(newlyClaimedLand < 6 && exploredOreBonus <= 0.0 && enemyPressureBonus <= 0.0)
        return -1.0;

    return static_cast<double>(newlyClaimedLand) * 1.3 +
           static_cast<double>(visibleGraniteCount) * 2.5 +
           static_cast<double>(mountainNodeCount) * 1.1 +
           exploredOreBonus +
           enemyPressureBonus;
}

// ============================================================================
// 5. MILITÄR-ÖKONOMIE, ANGRIFFSFÜHRUNG & KARTENABFRAGEN
// ============================================================================

void SmartFairAI::manageFrontlineCoins()
{
    const GamePlayer& me = world.GetPlayer(playerId);

    // Goldmünzen strikt für das Hinterland sperren – nur Frontgebäude befördern Generäle
    for(const nobMilitary* mil : me.GetBuildingRegister().GetMilitaryBuildings())
    {
        if(!mil)
            continue;

        const bool shouldReceiveCoins = isFrontlineBuilding(mil->GetPos());
        if(mil->IsGoldDisabled() == shouldReceiveCoins)
        {
            SetCoinsAllowed(mil->GetPos(), shouldReceiveCoins);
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
        const unsigned availableAttackers = world.GetNumSoldiersForAttack(targetPos, playerId);
        const unsigned estimatedDefenders = enemyMil->GetNumTroops();

        // Nur angreifen bei klarer lokaler Überlegenheit (mindestens 1,6-fache Übermacht)
        if(availableAttackers >= 4 && availableAttackers * 10 >= estimatedDefenders * 16)
        {
            Attack(targetPos, availableAttackers, true);
            break;
        }
    }
}

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos) const
{
    const MapPoint flagPos = world.GetNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    if(world.GetNO(flagPos)->GetType() == NodalObjectType::Flag)
        return 0.0;

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 18);
    if(!pathOpt.has_value())
        return 1000.0;

    return static_cast<double>(pathOpt->route.size()) * 2.2;
}

double SmartFairAI::computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const
{
    const BuildingSize neededSize = BuildingProperties::GetSize(type);
    const BuildingQuality availableBQ = world.GetBQ(pos, playerId);

    if(neededSize == BuildingSize::Hut && availableBQ == BuildingQuality::Castle)
        return 22.0;

    if(neededSize == BuildingSize::Medium && availableBQ == BuildingQuality::Castle)
        return 10.0;

    return 0.0;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, ResourceType& outType, unsigned& outAmount) const
{
    const noBase* obj = world.GetNO(pos);
    if(!obj || obj->GetType() != NodalObjectType::Sign)
        return false;

    const auto* sign = static_cast<const noSign*>(obj);
    outType = sign->GetResource().GetType();
    outAmount = sign->GetResource().GetAmount();
    return outType != ResourceType::Nothing && outAmount > 0;
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    // Ein Militärgebäude gilt als Frontgebäude, wenn im Radius 14 fremdes Land
    // oder unerschlossenes Niemandsland an der Außengrenze liegt.
    for(const MapPoint pt : getPointsInRadius(world, pos, 14))
    {
        const unsigned owner = world.GetNode(pt).owner;
        if(owner != 0 && owner != playerId + 1)
            return true;
    }
    return false;
}

std::vector<MapPoint> SmartFairAI::getOwnedCandidatePoints() const
{
    std::vector<MapPoint> candidates;
    const unsigned width = world.GetWidth();
    const unsigned height = world.GetHeight();

    // Suchfenster um eigene bestehende Gebäude herum aufspannen (performanter als Vollkartenscan)
    const GamePlayer& me = world.GetPlayer(playerId);
    std::unordered_set<unsigned> visited;

    for(const nobBaseMilitary* mil : me.GetBuildingRegister().GetMilitaryBuildings())
    {
        if(!mil)
            continue;

        for(const MapPoint pt : getPointsInRadius(world, mil->GetPos(), 16))
        {
            if(pt.x >= width || pt.y >= height)
                continue;

            const unsigned key = static_cast<unsigned>(pt.y) * width + pt.x;
            if(visited.insert(key).second)
            {
                if(world.GetNode(pt).owner == playerId + 1 && world.GetBQ(pt, playerId) != BuildingQuality::Nothing)
                {
                    candidates.push_back(pt);
                }
            }
        }
    }

    return candidates;
}

std::vector<const nobMilitary*> SmartFairAI::findVisibleEnemyMilitaryBuildings() const
{
    std::vector<const nobMilitary*> targets;
    const GamePlayer& me = world.GetPlayer(playerId);
    std::unordered_set<const nobMilitary*> seen;

    // Alle Grenzbereiche um unsere eigenen Militärgebäude nach sichtbaren Feindbauten absuchen
    for(const nobBaseMilitary* myMil : me.GetBuildingRegister().GetMilitaryBuildings())
    {
        if(!myMil)
            continue;

        for(const MapPoint pt : getPointsInRadius(world, myMil->GetPos(), 18))
        {
            const unsigned nodeOwner = world.GetNode(pt).owner;
            if(nodeOwner == 0 || nodeOwner == playerId + 1)
                continue;

            // Verbündete verschonen
            const unsigned targetPlayerIdx = nodeOwner - 1;
            if(me.IsAlly(targetPlayerIdx))
                continue;

            const noBase* obj = world.GetNO(pt);
            if(obj && obj->GetType() == NodalObjectType::Building)
            {
                const BuildingType bt = world.GetBuildingTypeAt(pt);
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
