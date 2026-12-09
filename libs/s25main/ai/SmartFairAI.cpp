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
        if(it != geologistCallHistory_.end() && (currentGF - it->second) < 750
