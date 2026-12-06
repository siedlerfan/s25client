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
#include "gameData/BuildingConsts.h"
#include "gameData/BuildingProperties.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/Resource.h"
#include "helpers/EnumRange.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noRoadNode.h"
#include "nodeObjs/noSign.h"
#include "world/GameWorldBase.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_set>
#include <utility>

namespace {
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

    if(gf % 85 == 0)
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

    eco.woodcutters = static_cast<unsigned>(aii.getBuildings(BuildingType::Woodcutter).size());
    eco.sawmills = static_cast<unsigned>(aii.getBuildings(BuildingType::Sawmill).size());
    eco.foresters = static_cast<unsigned>(aii.getBuildings(BuildingType::Forester).size());
    eco.quarries = static_cast<unsigned>(aii.getBuildings(BuildingType::Quarry).size());

    eco.fisheries = static_cast<unsigned>(aii.getBuildings(BuildingType::Fishery).size());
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
    eco.militaryBuildings = static_cast<unsigned>(aii.getMilitaryBuildings().size());
    eco.activeConstructionSites = static_cast<unsigned>(aii.getBuildingSites().size());

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        const BuildingType bt = site->getBuildingType();
        switch(bt)
        {
            case BuildingType::Woodcutter: ++eco.woodcutters; break;
            case BuildingType::Sawmill: ++eco.sawmills; break;
            case BuildingType::Forester: ++eco.foresters; break;
            case BuildingType::Quarry: ++eco.quarries; break;
            case BuildingType::Fishery: ++eco.fisheries; break;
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
            case BuildingType::Barracks:
            case BuildingType::Guardhouse:
            case BuildingType::Watchtower:
            case BuildingType::Fortress: ++eco.militaryBuildings; break;
            default: break;
        }
    }

    return eco;
}

std::optional<BuildingType> SmartFairAI::selectNextBuildingType(const EconomyState& eco) const
{
    // Stufe 1: Autarke Grund-Bauwirtschaft (Holz & Stein)
    if(eco.woodcutters < 1)
        return BuildingType::Woodcutter;
    if(eco.sawmills < 1 && eco.activeConstructionSites >= 1 && eco.woodcutters == 1)
        return BuildingType::Sawmill;
    if(eco.woodcutters < 2)
        return BuildingType::Woodcutter;
    if(eco.sawmills < 1)
        return BuildingType::Sawmill;
    if(eco.quarries < 1)
        return BuildingType::Quarry;
    if(eco.foresters < 1)
        return BuildingType::Forester;

    // Erste Grenzerweiterung zu Bergen & Ressourcen
    if(eco.militaryBuildings < 2)
        return BuildingType::Barracks;

    // Holzproduktion auf 4 Holzfäller + 2 Sägewerke + 2 Förster skalieren
    if(eco.woodcutters < 4)
        return BuildingType::Woodcutter;
    if(eco.sawmills < 2)
        return BuildingType::Sawmill;
    if(eco.foresters < 2)
        return BuildingType::Forester;
    if(eco.quarries < 2)
        return BuildingType::Quarry;

    // Dezentrales Zwischenlager bei stark gestrecktem Reich (maximal 3 Lager insgesamt)
    if(eco.boards >= 12 && eco.stones >= 10 && eco.storehouses < 3 && needsForwardStorehouse())
        return BuildingType::Storehouse;

    // Stufe 2: Schnelle Nahrung (Fischer) + Brotkette (Bauernhof -> Brunnen -> Mühle -> Bäckerei)
    if(eco.fisheries < 1)
        return BuildingType::Fishery;

    if(eco.farms < 1)
        return BuildingType::Farm;
    if(eco.wells < 1)
        return BuildingType::Well;
    if(eco.mills < 1)
        return BuildingType::Mill;
    if(eco.bakeries < 1)
        return BuildingType::Bakery;

    // Werkzeugsicherung (Hämmer, Spitzhacken, Sensen, Äxte)
    if(eco.metalworks < 1 && eco.boards >= 6)
        return BuildingType::Metalworks;

    // Stufe 3: Bergbau auf durch Geologen entdeckte Kohle- und Eisenvorkommen
    const bool hasFoodForMines = (eco.fisheries >= 1 || eco.bakeries >= 1 || eco.foodTotal >= 4);
    if(hasFoodForMines)
    {
        if(eco.coalMines < 1 && hasDiscoveredResourceForMine(BuildingType::CoalMine))
            return BuildingType::CoalMine;
        if(eco.ironMines < 1 && hasDiscoveredResourceForMine(BuildingType::IronMine))
            return BuildingType::IronMine;
    }

    // Stufe 4: Eisenschmelze, Waffenschmiede und Brauerei für Soldatenproduktion
    if((eco.coalMines >= 1 && eco.ironMines >= 1) || (eco.coal >= 2 && eco.ironOre >= 2))
    {
        if(eco.ironSmelters < 1)
            return BuildingType::Ironsmelter;
        if(eco.armories < 1)
            return BuildingType::Armory;
    }

    // Zweiter Bauernhof-Komplex + Fleisch-, Wasser- und Bierproduktion
    if(eco.farms < 2)
        return BuildingType::Farm;
    if(eco.wells < 2)
        return BuildingType::Well;
    if(eco.mills < 2)
        return BuildingType::Mill;
    if(eco.bakeries < 2)
        return BuildingType::Bakery;
    if(eco.breweries < 1 && eco.armories >= 1)
        return BuildingType::Brewery;
    if(eco.pigFarms < 1 && eco.farms >= 2)
        return BuildingType::PigFarm;
    if(eco.slaughterhouses < 1 && eco.pigFarms >= 1)
        return BuildingType::Slaughterhouse;
    if(eco.wells < 3 && (eco.breweries >= 1 || eco.pigFarms >= 1))
        return BuildingType::Well;

    // Stufe 5: Goldabbau & Münzprägerei für Offiziere/Generäle
    if((eco.bakeries >= 2 || eco.slaughterhouses >= 1) && eco.coalMines >= 1)
    {
        if(eco.goldMines < 1 && hasDiscoveredResourceForMine(BuildingType::GoldMine))
            return BuildingType::GoldMine;
        if(eco.mints < 1 && (eco.goldMines >= 1 || eco.gold >= 1))
            return BuildingType::Mint;
    }

    // Zweite Minen- & Schmiedewelle
    if(eco.bakeries >= 2 || eco.slaughterhouses >= 1)
    {
        if(eco.coalMines < 2 && hasDiscoveredResourceForMine(BuildingType::CoalMine))
            return BuildingType::CoalMine;
        if(eco.ironMines < 2 && hasDiscoveredResourceForMine(BuildingType::IronMine))
            return BuildingType::IronMine;
        if(eco.ironSmelters < 2 && eco.ironMines >= 2 && eco.coalMines >= 2)
            return BuildingType::Ironsmelter;
        if(eco.armories < 2 && eco.ironSmelters >= 2)
            return BuildingType::Armory;
    }

    // Stufe 6: Katapulte an stark umkämpften Fronten (nur bei ausreichend Stein)
    if(eco.stones >= 16 && eco.catapults < 2 && aii.canBuildCatapult())
        return BuildingType::Catapult;

    // Notfall-Granitmine bei Steinknappheit
    if(eco.stones < 6 && eco.graniteMines < 1 && hasDiscoveredResourceForMine(BuildingType::GraniteMine))
        return BuildingType::GraniteMine;

    // Standard: Kontinuierliche territoriale Expansion
    if(eco.stones >= 14 && eco.boards >= 14 && eco.militaryBuildings >= 6)
        return BuildingType::Watchtower;
    return (eco.stones >= 6 && eco.boards >= 6) ? BuildingType::Guardhouse : BuildingType::Barracks;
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

    // Fallback: Falls fuer ein gewuenschtes Spezialgebaeude (z. B. Fischer oder Katapult)
    // aktuell kein passender Bauplatz existiert, stattdessen Gebiet erweitern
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

// ============================================================================
// 3. AUTOMATISCHE GEOLOGEN-ENTSENDUNG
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
        if(it != geologistCallHistory_.end() && (currentGF - it->second) < 900u)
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

    // stable_sort: gleiche Werte behalten ihre Reihenfolge -> auf allen Rechnern identisches Ergebnis (wichtig fuer
    // Multiplayer und Replays)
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

// ============================================================================
// 4. FAHNEN-SPLITTING & STRASSENNETZ-ANBINDUNG
// ============================================================================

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
            // Die Wegbeschreibung des Segments gilt ab Fahne 1 -> nur von dort aus auswerten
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

bool SmartFairAI::canSafelyPlaceSplitFlag(MapPoint pos) const
{
    if(!pos.isValid() || !aii.isOwnTerritory(pos))
        return false;

    if(hasAdjacentFlag(pos))
        return false;

    // Taktische Schutzregel: Eine Fahne direkt nordwestlich eines freien Großbauplatzes
    // (Castle/Harbor) würde diesen Bauplatz auf House/Hut degradieren.
    const MapPoint nwNeighbour = gwb.getNeighbour(pos, Direction::NorthWest);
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
    const MapPoint flagPos = gwb.getNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return;

    if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        if(!aii.SetFlag(flagPos))
            return;
    }

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 22);
    if(!pathOpt.has_value() || pathOpt->route.empty())
        return;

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
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength) const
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

    const size_t maxChecks = std::min<size_t>(candidateFlags.size(), 8);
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
            if(!route.empty() && length < bestLen)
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

double SmartFairAI::evaluateFarmSite(MapPoint pos) const
{
    unsigned arableTiles = 0;

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 3))
    {
        if(pt == pos || pt == gwb.getNeighbour(pos, Direction::SouthEast))
            continue;

        const bool isFree = aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing);
        if(isFree && aii.getBuildingQuality(pt) != BuildingQuality::Nothing)
        {
            ++arableTiles;
        }
    }

    if(arableTiles < 10)
        return -1.0;

    return static_cast<double>(arableTiles) * 5.5;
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
            synergyScore += proximityBonus * 1.5;
        else if(type == BuildingType::Bakery && (nearMill || nearWell))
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

    // NUR bereits durch eigene Geologen erkundete Rohstoffschilder im Umkreis auswerten (kein Map-Hack!)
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

        // NUR bereits durch eigene Geologen erkundete Rohstoffschilder auswerten (kein Map-Hack!)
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

    for(const MapPoint pt : gwb.getPointsInRadius(pos, 5))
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

    if(newlyClaimedLand < 6 && exploredOreBonus <= 0.0 && enemyPressureBonus <= 0.0)
        return -1.0;

    double militaryScore = static_cast<double>(newlyClaimedLand) * 1.3;
    militaryScore += static_cast<double>(visibleGraniteCount) * 2.5;
    militaryScore += static_cast<double>(mineableNodeCount) * 1.8;
    militaryScore += exploredOreBonus + enemyPressureBonus;
    return militaryScore;
}

// ============================================================================
// 6. MILITÄR-ÖKONOMIE, ANGRIFFSFÜHRUNG & KARTENABFRAGEN
// ============================================================================

void SmartFairAI::manageFrontlineCoins()
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;

        const bool shouldReceiveCoins = isFrontlineBuilding(mil->getPos());
        if(mil->isGoldDisabled() == shouldReceiveCoins)
        {
            aii.SetCoinsAllowed(mil, shouldReceiveCoins);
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
        if(myMil->isUnderAttack() || myMil->isNewBuilt())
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

    if(availableAttackers < 4 || availableAttackers * 10 < estimatedDefenders * 16)
        return -1.0;

    const double superiorityRatio =
      static_cast<double>(availableAttackers) / std::max(1.0, static_cast<double>(estimatedDefenders));

    double strategicValue = 25.0;
    const BuildingType bt = enemyMil->getBuildingType();
    if(bt == BuildingType::Fortress)
        strategicValue = 65.0;
    else if(bt == BuildingType::Watchtower)
        strategicValue = 45.0;
    else if(bt == BuildingType::Guardhouse)
        strategicValue = 32.0;

    return strategicValue * superiorityRatio;
}

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos) const
{
    const MapPoint flagPos = gwb.getNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    if(aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        return 0.0;

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 22);
    if(!pathOpt.has_value())
        return 1000.0;

    return static_cast<double>(pathOpt->route.size()) * 2.2;
}

double SmartFairAI::computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const
{
    const BuildingQuality neededSize = BUILDING_SIZE[type];
    const BuildingQuality availableBQ = aii.getBuildingQuality(pos);

    if(neededSize == BuildingQuality::Hut && availableBQ == BuildingQuality::Castle)
        return 22.0;

    if(neededSize != BuildingQuality::Castle && availableBQ == BuildingQuality::Castle)
        return 10.0;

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
