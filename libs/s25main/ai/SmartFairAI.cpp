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
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "figures/nofActiveSoldier.h"
#include "figures/nofPassiveSoldier.h"
#include "gameData/BuildingConsts.h"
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

/// Prueft, ob es sich um ein regulaeres Militaergebaeude handelt
bool isMilitaryBuildingType(BuildingType bt)
{
    return getMilitaryBuildingCapacity(bt) > 0u;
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
        if(!aii.SetFlag(flagPos))
            return false;
    }

    for(const noFlag* netFlag : collectFlags(aii))
    {
        if(netFlag && netFlag->getPos() == flagPos)
            return true;
    }

    std::optional<RoadPathResult> best = findShortestRoadToNetwork(flagPos, 18u, true);
    if(!best.has_value() && allowFallback)
        best = findShortestRoadToNetwork(flagPos, 28u, false);

    if(!best.has_value() || best->route.empty())
        return false;

    return aii.BuildRoad(flagPos, false, best->route);
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck) const
{
    std::optional<RoadPathResult> bestResult;
    unsigned bestLength = std::numeric_limits<unsigned>::max();

    for(const noFlag* netFlag : collectFlags(aii))
    {
        if(!netFlag)
            continue;

        const MapPoint targetPos = netFlag->getPos();
        if(!targetPos.isValid() || targetPos == startFlagPos)
            continue;

        const unsigned approxDist = gwb.calcDistance(startFlagPos, targetPos);
        if(approxDist == 0u || approxDist > maxLength || approxDist >= bestLength)
            continue;

        std::vector<Direction> route;
        unsigned length = 0u;
        if(!aii.findFreePathForNewRoad(startFlagPos, targetPos, &route, &length))
            continue;

        if(route.empty() || length > maxLength || length >= bestLength)
            continue;

        if(strictFarmCheck && !isRoadPathSafeForFarms(startFlagPos, targetPos, route))
            continue;

        bestLength = length;
        bestResult = RoadPathResult{targetPos, std::move(route)};
    }

    return bestResult;
}

// ============================================================================
// 5. STANDORTBEWERTUNG (SCORING)
// ============================================================================

double SmartFairAI::scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco) const
{
    (void)eco;
    if(!pos.isValid() || !aii.isOwnTerritory(pos))
        return -1.0;

    const BuildingQuality bq = aii.getBuildingQuality(pos);
    if(!canFitBuildingOnBQ(type, bq))
        return -1.0;

    const double roadPenalty = computeRoadConnectionPenalty(pos);
    if(roadPenalty >= 500.0)
        return -1.0;

    double baseScore = 0.0;
    switch(type)
    {
        case BuildingType::Woodcutter: baseScore = evaluateWoodcutterSite(pos); break;
        case BuildingType::Forester: baseScore = evaluateForesterSite(pos); break;
        case BuildingType::Quarry: baseScore = evaluateQuarrySite(pos); break;
        case BuildingType::Fishery: baseScore = evaluateFisherySite(pos); break;
        case BuildingType::Hunter: baseScore = evaluateHunterSite(pos); break;
        case BuildingType::Farm: baseScore = evaluateFarmSite(pos); break;

        case BuildingType::Sawmill:
        case BuildingType::Mill:
        case BuildingType::Bakery:
        case BuildingType::Well:
        case BuildingType::PigFarm:
        case BuildingType::Slaughterhouse:
        case BuildingType::Brewery: baseScore = evaluateFoodProcessingSite(pos, type); break;

        case BuildingType::CoalMine:
        case BuildingType::IronMine:
        case BuildingType::GoldMine:
        case BuildingType::GraniteMine: baseScore = evaluateMineSite(pos, type); break;

        case BuildingType::Ironsmelter:
        case BuildingType::Metalworks:
        case BuildingType::Armory:
        case BuildingType::Mint: baseScore = evaluateIndustrySite(pos, type); break;

        case BuildingType::Catapult: baseScore = evaluateCatapultSite(pos); break;
        case BuildingType::Storehouse: baseScore = evaluateStorehouseSite(pos); break;

        case BuildingType::Barracks:
        case BuildingType::Guardhouse:
        case BuildingType::Watchtower:
        case BuildingType::Fortress: baseScore = evaluateMilitarySite(pos, type); break;

        default: return -1.0;
    }

    if(baseScore <= 0.0)
        return -1.0;

    const double footprintPenalty = computeFootprintOpportunityPenalty(pos, type);
    return baseScore - roadPenalty - footprintPenalty;
}

double SmartFairAI::evaluateWoodcutterSite(MapPoint pos) const
{
    const int woodVal = aii.calcResourceValue(pos, AIResource::Wood);
    if(woodVal <= 15)
        return -1.0;

    double score = static_cast<double>(woodVal);
    if(aii.isBuildingNearby(BuildingType::Woodcutter, pos, 5))
        score -= 35.0;
    if(aii.isBuildingNearby(BuildingType::Forester, pos, 7))
        score += 25.0;
    if(aii.isBuildingNearby(BuildingType::Sawmill, pos, 10))
        score += 10.0;

    return score;
}

double SmartFairAI::evaluateForesterSite(MapPoint pos) const
{
    if(isNearAnyFarm(pos, 6))
        return -1.0;

    const int plantSpace = aii.calcResourceValue(pos, AIResource::Plantspace);
    if(plantSpace <= 20)
        return -1.0;

    double score = static_cast<double>(plantSpace);
    if(aii.isBuildingNearby(BuildingType::Forester, pos, 8))
        score -= 45.0;
    if(aii.isBuildingNearby(BuildingType::Woodcutter, pos, 7))
        score += 30.0;

    return score;
}

double SmartFairAI::evaluateQuarrySite(MapPoint pos) const
{
    const int stoneVal = aii.calcResourceValue(pos, AIResource::Stones);
    if(stoneVal <= 0)
        return -1.0;

    double score = static_cast<double>(stoneVal) * 1.5;
    if(aii.isBuildingNearby(BuildingType::Quarry, pos, 6))
        score -= 40.0;

    return score;
}

double SmartFairAI::evaluateFisherySite(MapPoint pos) const
{
    const int fishVal = aii.calcResourceValue(pos, AIResource::Fish);
    if(fishVal <= 0)
        return -1.0;

    double score = static_cast<double>(fishVal) * 2.0;
    if(aii.isBuildingNearby(BuildingType::Fishery, pos, 6))
        score -= 45.0;

    return score;
}

double SmartFairAI::evaluateHunterSite(MapPoint pos) const
{
    if(aii.isBuildingNearby(BuildingType::Hunter, pos, 10))
        return -1.0;

    const int woodVal = aii.calcResourceValue(pos, AIResource::Wood);
    const int plantVal = aii.calcResourceValue(pos, AIResource::Plantspace);
    const int habitat = woodVal + plantVal;
    if(habitat < 40)
        return -1.0;

    double score = static_cast<double>(habitat) * 0.6;
    if(isNearCoreEconomy(pos, 18))
        score += 10.0;

    return score;
}

double SmartFairAI::evaluateFarmSite(MapPoint pos) const
{
    if(aii.isBuildingNearby(BuildingType::Farm, pos, 6))
        return -1.0;
    if(aii.isBuildingNearby(BuildingType::Forester, pos, 6))
        return -1.0;

    const int plantSpace = aii.calcResourceValue(pos, AIResource::Plantspace);
    if(plantSpace < 45)
        return -1.0;

    double score = static_cast<double>(plantSpace) * 1.4;
    if(isNearCoreEconomy(pos, 20))
        score += 15.0;

    return score;
}

double SmartFairAI::evaluateFoodProcessingSite(MapPoint pos, BuildingType type) const
{
    if(isNearAnyFarm(pos, 3))
        return -1.0;

    double score = 40.0;
    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist <= 14)
        score += 15.0;
    else if(whDist > 26)
        score -= 15.0;

    switch(type)
    {
        case BuildingType::Sawmill:
            if(aii.isBuildingNearby(BuildingType::Woodcutter, pos, 9))
                score += 25.0;
            break;
        case BuildingType::Mill:
            if(aii.isBuildingNearby(BuildingType::Farm, pos, 9))
                score += 30.0;
            break;
        case BuildingType::Bakery:
            if(aii.isBuildingNearby(BuildingType::Mill, pos, 8))
                score += 25.0;
            if(aii.isBuildingNearby(BuildingType::Well, pos, 8))
                score += 20.0;
            break;
        case BuildingType::Well:
            if(aii.getBuildingQuality(pos) == BuildingQuality::Mine)
                return -1.0;
            if(aii.isBuildingNearby(BuildingType::Well, pos, 4))
                score -= 20.0;
            if(aii.isBuildingNearby(BuildingType::Bakery, pos, 8) || aii.isBuildingNearby(BuildingType::PigFarm, pos, 8)
               || aii.isBuildingNearby(BuildingType::Brewery, pos, 8))
                score += 25.0;
            break;
        case BuildingType::PigFarm:
            if(aii.isBuildingNearby(BuildingType::Farm, pos, 9))
                score += 25.0;
            if(aii.isBuildingNearby(BuildingType::Well, pos, 8))
                score += 15.0;
            break;
        case BuildingType::Slaughterhouse:
            if(aii.isBuildingNearby(BuildingType::PigFarm, pos, 8))
                score += 30.0;
            break;
        case BuildingType::Brewery:
            if(aii.isBuildingNearby(BuildingType::Farm, pos, 10))
                score += 20.0;
            if(aii.isBuildingNearby(BuildingType::Well, pos, 8))
                score += 20.0;
            break;
        default: break;
    }

    return score;
}

double SmartFairAI::evaluateMineSite(MapPoint pos, BuildingType mineType) const
{
    if(aii.getBuildingQuality(pos) != BuildingQuality::Mine)
        return -1.0;

    if(aii.isBuildingNearby(mineType, pos, 4))
        return -1.0;

    unsigned bestSignAmount = 0u;
    for(const MapPoint nearPt : gwb.getPointsInRadius(pos, 3))
    {
        unsigned foundAmount = 0u;
        if(hasExploredSignWithResource(nearPt, mineType, foundAmount) && foundAmount > bestSignAmount)
            bestSignAmount = foundAmount;
    }

    AIResource aiRes = AIResource::Coal;
    switch(mineType)
    {
        case BuildingType::CoalMine: aiRes = AIResource::Coal; break;
        case BuildingType::IronMine: aiRes = AIResource::Ironore; break;
        case BuildingType::GoldMine: aiRes = AIResource::Gold; break;
        case BuildingType::GraniteMine: aiRes = AIResource::Granite; break;
        default: return -1.0;
    }

    if(bestSignAmount == 0u && !aii.isMineResourceWorkEverywhere(aiRes))
        return -1.0;

    double score = (bestSignAmount > 0u) ? (45.0 + static_cast<double>(bestSignAmount) * 12.0) : 25.0;
    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist <= 18)
        score += 10.0;

    return score;
}

double SmartFairAI::evaluateIndustrySite(MapPoint pos, BuildingType type) const
{
    if(isNearAnyFarm(pos, 3))
        return -1.0;

    double score = 45.0;
    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist <= 12)
        score += 20.0;
    else if(whDist > 24)
        score -= 15.0;

    switch(type)
    {
        case BuildingType::Ironsmelter:
            if(aii.isBuildingNearby(BuildingType::IronMine, pos, 12))
                score += 20.0;
            if(aii.isBuildingNearby(BuildingType::CoalMine, pos, 12))
                score += 15.0;
            break;
        case BuildingType::Metalworks:
        case BuildingType::Armory:
            if(aii.isBuildingNearby(BuildingType::Ironsmelter, pos, 10))
                score += 25.0;
            break;
        case BuildingType::Mint:
            if(aii.isBuildingNearby(BuildingType::GoldMine, pos, 12))
                score += 20.0;
            break;
        default: break;
    }

    return score;
}

double SmartFairAI::evaluateCatapultSite(MapPoint pos) const
{
    if(!isFrontlineBuilding(pos))
        return -1.0;

    if(aii.isBuildingNearby(BuildingType::Catapult, pos, 8))
        return -1.0;

    const std::vector<const nobMilitary*> enemies = findVisibleEnemyMilitaryBuildings();
    unsigned minEnemyDist = std::numeric_limits<unsigned>::max();
    for(const nobMilitary* enemy : enemies)
    {
        if(!enemy)
            continue;
        const unsigned d = gwb.calcDistance(pos, enemy->getPos());
        if(d < minEnemyDist)
            minEnemyDist = d;
    }

    if(minEnemyDist > 16u)
        return -1.0;

    return 70.0 - static_cast<double>(minEnemyDist) * 2.0;
}

double SmartFairAI::evaluateStorehouseSite(MapPoint pos) const
{
    if(isNearAnyFarm(pos, 3))
        return -1.0;

    const unsigned nearestWh = distanceToNearestStorehouse(pos);
    if(nearestWh < 18u || nearestWh == std::numeric_limits<unsigned>::max())
        return -1.0;

    double score = 35.0 + static_cast<double>(std::min(nearestWh, 36u));
    if(isFrontlineBuilding(pos))
        score -= 20.0;

    return score;
}

double SmartFairAI::evaluateMilitarySite(MapPoint pos, BuildingType type) const
{
    const bool frontline = isFrontlineBuilding(pos);
    const int borderVal = aii.calcResourceValue(pos, AIResource::Borderland);

    if(!frontline && borderVal <= 0 && type != BuildingType::Fortress)
        return -1.0;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && gwb.calcDistance(pos, mil->getPos()) < 5u)
            return -1.0;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && isMilitaryBuildingType(site->getBuildingType()) && gwb.calcDistance(pos, site->getPos()) < 5u)
            return -1.0;
    }

    double score = static_cast<double>(std::max(0, borderVal)) * 0.9 + 15.0;

    if(type == BuildingType::Fortress)
    {
        if(frontline)
        {
            score += 45.0;
        } else
        {
            const unsigned whDist = distanceToNearestStorehouse(pos);
            if(whDist <= 14u)
                score += 40.0;
        }
    } else if(type == BuildingType::Watchtower)
    {
        if(frontline)
            score += 30.0;
    } else if(frontline)
    {
        score -= 10.0;
    }

    return score;
}

// ============================================================================
// 6. MILITAER-, MUENZ- & ANGRIFFSSTEUERUNG
// ============================================================================

void SmartFairAI::manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const nobMilitary* trainingFort = findTrainingFortress();
    bool trainingActive = false;

    if(trainingFort)
    {
        unsigned totalTroops = 0u;
        unsigned generals = 0u;
        for(const nofPassiveSoldier& soldier : trainingFort->getTroops())
        {
            ++totalTroops;
            if(static_cast<unsigned>(soldier.getRank()) >= 4u)
                ++generals;
        }

        const unsigned cap = getMilitaryBuildingCapacity(trainingFort->getBuildingType());
        if(totalTroops >= cap && generals >= totalTroops)
        {
            if(!trainingFort->isGoldDisabled())
                aii.SetCoinsAllowed(trainingFort, false);
            trainingFortressRefilling_ = true;
            if(trainingRefillStartGF_ == 0u)
                trainingRefillStartGF_ = currentGF;
        } else if(totalTroops > 0u && generals < totalTroops && (eco.coins >= 1u || eco.goldMines >= 1u))
        {
            if(trainingFort->isGoldDisabled())
                aii.SetCoinsAllowed(trainingFort, true);
            trainingFortressRefilling_ = false;
            trainingRefillStartGF_ = 0u;
            trainingActive = true;
        }
    }

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil == trainingFort)
            continue;

        const MapPoint pos = mil->getPos();
        const unsigned key = encode(pos);
        const auto cdIt = frontRotationCooldown_.find(key);
        if(cdIt != frontRotationCooldown_.end() && (currentGF - cdIt->second) < 150u)
            continue;

        bool hasUnpromoted = false;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            if(static_cast<unsigned>(soldier.getRank()) < 4u)
            {
                hasUnpromoted = true;
                break;
            }
        }

        const BuildingType bt = mil->getBuildingType();
        const bool isStronghold = (bt == BuildingType::Fortress || bt == BuildingType::Watchtower);
        const bool allowCoins = !trainingActive && isFrontlineBuilding(pos) && isStronghold && hasUnpromoted
                                && eco.coins >= 3u;

        if(mil->isGoldDisabled() == allowCoins)
        {
            aii.SetCoinsAllowed(mil, allowCoins);
            frontRotationCooldown_[key] = currentGF;
        }
    }
}

void SmartFairAI::evaluateTacticalAttacks()
{
    const std::vector<const nobMilitary*> enemies = findVisibleEnemyMilitaryBuildings();
    if(enemies.empty())
        return;

    const nobMilitary* bestTarget = nullptr;
    double bestScore = 0.0;

    for(const nobMilitary* enemyMil : enemies)
    {
        if(!enemyMil)
            continue;
        const double score = scoreAttackTarget(enemyMil);
        if(score > bestScore)
        {
            bestScore = score;
            bestTarget = enemyMil;
        }
    }

    if(!bestTarget || bestScore < 15.0)
        return;

    const MapPoint targetPos = bestTarget->getPos();
    const unsigned available = countAvailableAttackers(targetPos);
    const unsigned defenders = bestTarget->getNumTroops();
    const unsigned required = std::max(3u, defenders * 2u + 2u);

    if(available >= required)
    {
        const unsigned attackCount = std::min(available, defenders * 3u + 3u);
        aii.Attack(targetPos, attackCount, true);
    }
}

unsigned SmartFairAI::countAvailableAttackers(MapPoint dest) const
{
    unsigned total = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isNewBuilt())
            continue;
        if(gwb.calcDistance(mil->getPos(), dest) > 20u)
            continue;

        const unsigned troops = mil->getNumTroops();
        const unsigned minKeep = isFrontlineBuilding(mil->getPos()) ? 2u : 1u;
        if(troops > minKeep)
            total += (troops - minKeep);
    }
    return total;
}

double SmartFairAI::scoreAttackTarget(const nobMilitary* enemyMil) const
{
    if(!enemyMil)
        return 0.0;

    const MapPoint pos = enemyMil->getPos();
    const unsigned available = countAvailableAttackers(pos);
    const unsigned defenders = enemyMil->getNumTroops();
    if(available < defenders * 2u + 2u)
        return 0.0;

    double score = 20.0;
    switch(enemyMil->getBuildingType())
    {
        case BuildingType::Fortress: score += 35.0; break;
        case BuildingType::Watchtower: score += 25.0; break;
        case BuildingType::Guardhouse: score += 15.0; break;
        case BuildingType::Barracks: score += 10.0; break;
        default: break;
    }

    score += static_cast<double>(available - defenders) * 2.5;
    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist < 30u)
        score += static_cast<double>(30u - whDist);

    return score;
}

// ============================================================================
// 7. HILFSFUNKTIONEN FUER GEOMETRIE, RESSOURCEN & FEINDKONTAKT
// ============================================================================

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos) const
{
    const MapPoint flagPos = gwb.getNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    unsigned minDist = std::numeric_limits<unsigned>::max();
    for(const noFlag* flag : collectFlags(aii))
    {
        if(!flag)
            continue;
        const unsigned dist = gwb.calcDistance(flagPos, flag->getPos());
        if(dist < minDist)
            minDist = dist;
    }

    if(minDist == std::numeric_limits<unsigned>::max() || minDist > 18u)
        return 500.0;

    return static_cast<double>(minDist) * 1.5;
}

double SmartFairAI::computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const
{
    double penalty = 0.0;
    const BuildingQuality bq = aii.getBuildingQuality(pos);
    if(bq == BuildingQuality::Castle && BUILDING_SIZE[type] != BuildingQuality::Castle
       && BUILDING_SIZE[type] != BuildingQuality::Mine)
    {
        penalty += 12.0;
    }

    if(type != BuildingType::Farm && isNearAnyFarm(pos, 3))
        penalty += 25.0;

    return penalty;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const
{
    outAmount = 0u;
    if(!pos.isValid() || !getSignAt(gwb, pos))
        return false;

    const Resource res = gwb.getNode(pos).resources;
    if(res.getAmount() == 0u)
        return false;

    bool matches = false;
    switch(desiredMineType)
    {
        case BuildingType::CoalMine: matches = (res.getType() == ResourceType::Coal); break;
        case BuildingType::IronMine: matches = (res.getType() == ResourceType::Iron); break;
        case BuildingType::GoldMine: matches = (res.getType() == ResourceType::Gold); break;
        case BuildingType::GraniteMine: matches = (res.getType() == ResourceType::Granite); break;
        default: matches = false; break;
    }

    if(matches)
    {
        outAmount = res.getAmount();
        return true;
    }
    return false;
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    if(!pos.isValid())
        return false;

    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        if(enemyMil && gwb.calcDistance(pos, enemyMil->getPos()) <= 16u)
            return true;
    }

    const uint8_t myOwner = static_cast<uint8_t>(aii.getPlayerId() + 1u);
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 7))
    {
        const uint8_t owner = gwb.getNode(pt).owner;
        if(owner != 0u && owner != myOwner)
            return true;
    }

    return false;
}

bool SmartFairAI::isNearCoreEconomy(MapPoint pos, unsigned radius) const
{
    if(!pos.isValid())
        return false;

    const nobHQ* hq = aii.getHeadquarter();
    if(hq && gwb.calcDistance(pos, hq->getPos()) <= radius)
        return true;

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh && gwb.calcDistance(pos, wh->getPos()) <= radius)
            return true;
    }

    return false;
}

unsigned SmartFairAI::distanceToNearestStorehouse(MapPoint pos) const
{
    unsigned minDist = std::numeric_limits<unsigned>::max();
    if(!pos.isValid())
        return minDist;

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;
        const unsigned dist = gwb.calcDistance(pos, wh->getPos());
        if(dist < minDist)
            minDist = dist;
    }
    return minDist;
}

const std::vector<MapPoint>& SmartFairAI::getOwnedCandidatePoints() const
{
    if(!candidateCacheValid_)
    {
        candidateCache_.clear();
        const unsigned width = gwb.getWidth();
        const unsigned height = gwb.getHeight();

        for(unsigned y = 0u; y < height; ++y)
        {
            for(unsigned x = 0u; x < width; ++x)
            {
                const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
                if(!aii.isOwnTerritory(pt))
                    continue;

                const BuildingQuality bq = aii.getBuildingQuality(pt);
                if(bq != BuildingQuality::Nothing && bq != BuildingQuality::Flag)
                    candidateCache_.push_back(pt);
            }
        }
        candidateCacheValid_ = true;
    }
    return candidateCache_;
}

std::vector<const nobMilitary*> SmartFairAI::findVisibleEnemyMilitaryBuildings() const
{
    std::vector<const nobMilitary*> result;
    const unsigned numPlayers = aii.getNumPlayers();
    const unsigned char myId = aii.getPlayerId();

    for(unsigned pid = 0u; pid < numPlayers; ++pid)
    {
        if(pid == myId || !aii.isPlayerAttackable(static_cast<unsigned char>(pid)))
            continue;

        const GamePlayer& enemy = gwb.getPlayer(pid);
        if(enemy.isDefeated())
            continue;

        for(const nobMilitary* mil : enemy.getBuildingRegister().getMilitaryBuildings())
        {
            if(mil && aii.isVisible(mil->getPos()))
                result.push_back(mil);
        }
    }
    return result;
}
