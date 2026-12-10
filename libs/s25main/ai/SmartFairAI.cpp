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
constexpr unsigned MAX_CATAPULTS = 3u;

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

/// Typabhaengiger Mindestabstand zwischen zwei Militaergebaeuden (verhindert Burgen-Klumpen)
unsigned getMinMilitarySpacing(BuildingType newType, BuildingType existingType)
{
    if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
        return 15u;
    if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
       || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress))
        return 12u;
    if(newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower)
        return 11u;
    return 6u;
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

    applyMilitarySettingsIfNeeded();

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

    // Freie (nicht in Militaergebaeuden stationierte) Soldaten berechnen
    unsigned stationedPrivates = 0u;
    unsigned stationedNonGenerals = 0u;
    unsigned stationedGenerals = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = static_cast<unsigned>(soldier.getRank());
            if(rank >= 4u)
            {
                ++stationedGenerals;
            } else
            {
                ++stationedNonGenerals;
                if(rank == 0u)
                    ++stationedPrivates;
            }
        }
    }

    const unsigned totalPrivates = inv.people[Job::Private];
    const unsigned totalNonGenerals = inv.people[Job::Private] + inv.people[Job::PrivateFirstClass]
                                      + inv.people[Job::Sergeant] + inv.people[Job::Officer];
    const unsigned totalGenerals = inv.people[Job::General];

    eco.hqPrivates = (totalPrivates > stationedPrivates) ? (totalPrivates - stationedPrivates) : 0u;
    eco.hqNonGenerals = (totalNonGenerals > stationedNonGenerals) ? (totalNonGenerals - stationedNonGenerals) : 0u;
    eco.hqGenerals = (totalGenerals > stationedGenerals) ? (totalGenerals - stationedGenerals) : 0u;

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

    // Echter Werkzeugmangel: nur ausloesen, wenn ein benoetigtes Werkzeug im Lagerbestand wirklich auf 0 ist
    const unsigned totalMines = eco.getTotalMines();
    eco.toolShortage = (inv.goods[GoodType::PickAxe] == 0u && (totalMines >= 3u || eco.quarries >= 2u))
                       || (inv.goods[GoodType::Axe] == 0u && eco.woodcutters >= 3u)
                       || (inv.goods[GoodType::Saw] == 0u && eco.sawmills >= 2u)
                       || (inv.goods[GoodType::Scythe] == 0u && eco.farms >= 2u)
                       || (inv.goods[GoodType::Hammer] == 0u && eco.activeConstructionSites >= 1u)
                       || (inv.goods[GoodType::Crucible] == 0u && (eco.ironSmelters + eco.mints) >= 2u)
                       || (inv.goods[GoodType::Tongs] == 0u && eco.armories >= 1u)
                       || (inv.goods[GoodType::Shovel] == 0u && eco.foresters >= 2u);

    return eco;
}

std::optional<SmartFairAI::BuildRequest> SmartFairAI::selectNextBuildingType(const EconomyState& eco) const
{
    const auto canPlace = [&](BuildingType bt, MilitaryRole role = MilitaryRole::Any) {
        return hasValidSiteForBuilding(bt, eco, role);
    };

    // Stufe 1: Autarke Grund-Bauwirtschaft (Holz & Stein)
    if(eco.woodcutters < 1 && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.sawmills < 1 && eco.woodcutters >= 1 && canPlace(BuildingType::Sawmill))
        return BuildRequest{BuildingType::Sawmill};
    if(eco.woodcutters < 2 && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.quarries < 1 && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};
    if(eco.foresters < 1 && canPlace(BuildingType::Forester))
        return BuildRequest{BuildingType::Forester};

    // Erste Grenzerweiterung gezielt in Richtung Berg & Ressourcen
    if(eco.militaryBuildings < 2)
    {
        if(canPlace(BuildingType::Barracks))
            return BuildRequest{BuildingType::Barracks};
        if(canPlace(BuildingType::Guardhouse))
            return BuildRequest{BuildingType::Guardhouse};
    }

    // Stufe 2: Frueher Gold-Fokus & Ausbildungsburg sofort bei Goldfund
    const bool goldDiscovered =
      (eco.goldMines >= 1 || eco.gold >= 1 || eco.coins >= 1 || hasDiscoveredResourceForMine(BuildingType::GoldMine));

    if(eco.getTotalMines() < MAX_TOTAL_MINES && eco.goldMines < 1 && canPlace(BuildingType::GoldMine))
        return BuildRequest{BuildingType::GoldMine};

    // Ausbildungsburg im Hinterland sobald Gold entdeckt wurde (baut parallel zur Goldmine/Muenzpraegerei)
    if(goldDiscovered && countBacklandFortresses() == 0 && eco.boards >= 10 && eco.stones >= 12
       && hasValidBacklandFortressSite(eco))
    {
        return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBackland};
    }

    if(eco.mints < 1 && (eco.goldMines >= 1 || eco.gold >= 1) && canPlace(BuildingType::Mint))
        return BuildRequest{BuildingType::Mint};

    // Grenz-Burg (oder Wachturm-Fallback) an Frontabschnitten mit Feindkontakt (mit grossem Abstand)
    if(eco.boards >= 12 && eco.stones >= 16 && needsBorderFortress())
    {
        if(hasValidBorderStrongholdSite(BuildingType::Fortress, eco))
            return BuildRequest{BuildingType::Fortress, MilitaryRole::BorderStronghold};
        if(hasValidBorderStrongholdSite(BuildingType::Watchtower, eco))
            return BuildRequest{BuildingType::Watchtower, MilitaryRole::BorderStronghold};
    }

    // Stufe 3: Schnelle Protein-Nahrung (2 Fischerhuetten + 1 Jaeger, falls moeglich)
    if(eco.fisheries < 2 && canPlace(BuildingType::Fishery))
        return BuildRequest{BuildingType::Fishery};
    if(eco.hunters < 1 && canPlace(BuildingType::Hunter))
        return BuildRequest{BuildingType::Hunter};

    // Fruehe Berg-Expansion: falls noch kein Berg im eigenen Gebiet liegt, zielstrebig zum Berg vorbauen
    if(!hasAnyOwnedMineSpot() && !getUnclaimedMountainPoints().empty() && eco.militaryBuildings < 6)
    {
        if(canPlace(BuildingType::Barracks, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::MountainExpansion};
        if(canPlace(BuildingType::Guardhouse, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::MountainExpansion};
    }

    // Holz- und Steinproduktion moderat skalieren
    if(eco.woodcutters < 4 && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.sawmills < 2 && eco.woodcutters >= 3 && canPlace(BuildingType::Sawmill))
        return BuildRequest{BuildingType::Sawmill};
    if(eco.foresters < 2 && canPlace(BuildingType::Forester))
        return BuildRequest{BuildingType::Forester};
    if(eco.quarries < 2 && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};

    // Dezentrales Zwischenlager bei stark gestrecktem Reich (maximal 3 Lager insgesamt)
    if(eco.boards >= 12 && eco.stones >= 10 && eco.storehouses < 3 && needsForwardStorehouse()
       && canPlace(BuildingType::Storehouse))
        return BuildRequest{BuildingType::Storehouse};

    // Stufe 4: 1:1 Verarbeitungs-Kopplung pro Eisenmine (Eisenschmelze & Waffenschmiede)
    if(eco.ironSmelters < eco.ironMines && canPlace(BuildingType::Ironsmelter))
        return BuildRequest{BuildingType::Ironsmelter};
    if(eco.armories < eco.ironMines && eco.ironSmelters >= 1 && canPlace(BuildingType::Armory))
        return BuildRequest{BuildingType::Armory};

    // Brauerei + Brunnen genau einmal bauen, sobald im HQ >= 1 Schwert und >= 1 Schild liegen
    if(eco.hqSwords >= 1 && eco.hqShields >= 1 && eco.breweries < 1)
    {
        if(eco.wells < eco.bakeries + 1 && canPlace(BuildingType::Well))
            return BuildRequest{BuildingType::Well};
        if(canPlace(BuildingType::Brewery))
            return BuildRequest{BuildingType::Brewery};
    }

    // Notfall-Schlosserei: nur frueh bauen, wenn tatsaechlich akuter Werkzeugmangel herrscht
    if(eco.metalworks < 1 && eco.toolShortage && eco.ironSmelters >= 1 && eco.boards >= 6
       && canPlace(BuildingType::Metalworks))
        return BuildRequest{BuildingType::Metalworks};

    // Stufe 5: Erste Getreide- & Brotkette (Bauernhof -> Muehle -> Brunnen -> Baecker)
    if(eco.farms < 1 && canPlace(BuildingType::Farm))
        return BuildRequest{BuildingType::Farm};
    if(eco.farms >= 1)
    {
        if(eco.mills < 1 && canPlace(BuildingType::Mill))
            return BuildRequest{BuildingType::Mill};
        if(eco.wells < 1 && canPlace(BuildingType::Well))
            return BuildRequest{BuildingType::Well};
        if(eco.bakeries < 1 && canPlace(BuildingType::Bakery))
            return BuildRequest{BuildingType::Bakery};
    }

    // Stufe 6: Bergbau (Gold, Kohle, Eisen & Notfall-Granit im ausgewogenen Verhaeltnis, max. 10 Minen)
    const bool hasFoodForMines = (eco.fisheries >= 1 || eco.hunters >= 1 || eco.bakeries >= 1 || eco.foodTotal >= 4);
    const std::optional<BuildingType> nextMine = selectMineToBuild(eco, hasFoodForMines);
    if(nextMine.has_value())
        return BuildRequest{*nextMine};

    // Katapulte in Grenznaehe (dosiert: max. 3 gesamt, >= 12 Felder Abstand, nur bei solidem Steinvorrat)
    if(eco.stones >= 18 && (eco.quarries >= 1 || eco.stones >= 30) && eco.catapults < MAX_CATAPULTS
       && aii.canBuildCatapult() && canPlace(BuildingType::Catapult))
    {
        return BuildRequest{BuildingType::Catapult};
    }

    // Stufe 7: Zweiter Bauernhof-Komplex (Bauernhof -> Muehle -> Brunnen -> Baecker) + Fleischversorgung
    if(eco.farms < 2 && canPlace(BuildingType::Farm))
        return BuildRequest{BuildingType::Farm};
    if(eco.farms >= 2)
    {
        if(eco.mills < 2 && canPlace(BuildingType::Mill))
            return BuildRequest{BuildingType::Mill};
        const unsigned minWellsForSecondComplex = (eco.breweries >= 1) ? 3u : 2u;
        if(eco.wells < minWellsForSecondComplex && canPlace(BuildingType::Well))
            return BuildRequest{BuildingType::Well};
        if(eco.bakeries < 2 && canPlace(BuildingType::Bakery))
            return BuildRequest{BuildingType::Bakery};
        if(eco.pigFarms < 1 && canPlace(BuildingType::PigFarm))
            return BuildRequest{BuildingType::PigFarm};
        if(eco.slaughterhouses < 1 && eco.pigFarms >= 1 && canPlace(BuildingType::Slaughterhouse))
            return BuildRequest{BuildingType::Slaughterhouse};
    }

    // Dritter Bauernhof-Komplex bei hoher Minen-Auslastung
    if(eco.getTotalMines() >= 6 && eco.farms < 3 && canPlace(BuildingType::Farm))
        return BuildRequest{BuildingType::Farm};
    if(eco.farms >= 3)
    {
        if(eco.mills < 3 && canPlace(BuildingType::Mill))
            return BuildRequest{BuildingType::Mill};
        const unsigned minWellsForThirdComplex = (eco.breweries >= 1) ? 4u : 3u;
        if(eco.wells < minWellsForThirdComplex && canPlace(BuildingType::Well))
            return BuildRequest{BuildingType::Well};
        if(eco.bakeries < 3 && canPlace(BuildingType::Bakery))
            return BuildRequest{BuildingType::Bakery};
    }

    // Stufe 8: Lategame-Schlosserei (erst wenn Wirtschaft und Ruestung voll laufen)
    if(eco.metalworks < 1 && eco.ironSmelters >= 1 && eco.armories >= 1 && eco.getTotalMines() >= 6 && eco.farms >= 2
       && eco.boards >= 16 && eco.stones >= 12 && canPlace(BuildingType::Metalworks))
    {
        return BuildRequest{BuildingType::Metalworks};
    }

    // Standard-Expansion: zuegig Richtung Berg/Landgewinn mit Wachstuben & Baracken (keine blinden Doppel-Burgen)
    if(eco.stones >= 6 && eco.boards >= 6 && canPlace(BuildingType::Guardhouse))
        return BuildRequest{BuildingType::Guardhouse};
    if(canPlace(BuildingType::Barracks))
        return BuildRequest{BuildingType::Barracks};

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

bool SmartFairAI::hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco, MilitaryRole role) const
{
    if(!aii.canBuildBuildingtype(bType))
        return false;

    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        const BuildingQuality bq = aii.getBuildingQuality(pt);
        if(!canFitBuildingOnBQ(bType, bq))
            continue;

        if(scoreBuildingSite(pt, bType, eco, role) > 0.0)
            return true;
    }
    return false;
}

void SmartFairAI::planNextBuilding(const EconomyState& eco)
{
    const unsigned maxParallelSites = (eco.boards > 15 && eco.stones > 12) ? 4u : 2u;
    if(eco.activeConstructionSites >= maxParallelSites)
        return;

    const std::optional<BuildRequest> targetOpt = selectNextBuildingType(eco);
    if(!targetOpt.has_value())
        return;

    BuildingType targetType = targetOpt->type;
    MilitaryRole targetRole = targetOpt->role;
    if(!aii.canBuildBuildingtype(targetType))
        return;

    const std::vector<MapPoint>& candidates = getOwnedCandidatePoints();

    auto findBestSpot = [&](BuildingType bType, MilitaryRole role) -> std::pair<MapPoint, double> {
        MapPoint best = MapPoint::invalid();
        double topScore = 0.0;

        for(const MapPoint pt : candidates)
        {
            const BuildingQuality bq = aii.getBuildingQuality(pt);
            if(!canFitBuildingOnBQ(bType, bq))
                continue;

            const double score = scoreBuildingSite(pt, bType, eco, role);
            if(score > topScore)
            {
                topScore = score;
                best = pt;
            }
        }
        return {best, topScore};
    };

    std::pair<MapPoint, double> best = findBestSpot(targetType, targetRole);

    if(!best.first.isValid() && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse)
    {
        targetType = BuildingType::Barracks;
        targetRole = MilitaryRole::Any;
        if(aii.canBuildBuildingtype(targetType))
            best = findBestSpot(targetType, targetRole);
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

bool SmartFairAI::hasAnyOwnedMineSpot() const
{
    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(aii.getBuildingQuality(pt) == BuildingQuality::Mine)
            return true;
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
    return hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingBackland);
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
               && gwb.calcDistance(pos, otherMil->getPos()) <= 15u)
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
               && gwb.calcDistance(pos, site->getPos()) <= 15u)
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
    return hasValidSiteForBuilding(type, eco, MilitaryRole::BorderStronghold);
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
// 3. GEOLOGEN, MINEN-/STEINBRUCH-/KATAPULT-ABRISS & LAGER-STEUERUNG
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

    // 3. Veraltete Katapulte ohne feindliches Militaergebaeude in Reichweite wieder abbauen
    const std::vector<const nobMilitary*> enemies = findVisibleEnemyMilitaryBuildings();
    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(!catapult)
            continue;

        const MapPoint pos = catapult->getPos();
        const unsigned key = encode(pos);
        activeTrackedKeys.insert(key);

        const auto [it, inserted] = buildingFirstSeenGF_.emplace(key, currentGF);
        const unsigned age = currentGF - it->second;
        if(inserted || age < 220u)
            continue;

        bool hasTargetInRange = false;
        for(const nobMilitary* enemy : enemies)
        {
            if(enemy && gwb.calcDistance(pos, enemy->getPos()) <= 15u)
            {
                hasTargetInRange = true;
                break;
            }
        }

        if(!hasTargetInRange)
        {
            demolishWithStubFlag(catapult, key);
            activeTrackedKeys.erase(key);
        }
    }

    // 4. Veraltete Tracking-Eintraege bereinigen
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

    // 5. Verwaiste Sackgassen-Fahnen ohne Gebaeude und ohne Strassenanschluss entfernen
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

double SmartFairAI::scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco, MilitaryRole role) const
{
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
        case BuildingType::Fortress: baseScore = evaluateMilitarySite(pos, type, eco, role); break;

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
    if(isNearAnyFarm(pos, 3))
        return -1.0;

    if(!isFrontlineBuilding(pos))
        return -1.0;

    // Maximal ein Katapult pro Frontabschnitt (Mindestabstand 12 Felder)
    if(aii.isBuildingNearby(BuildingType::Catapult, pos, 12))
        return -1.0;

    const std::vector<const nobMilitary*> enemies = findVisibleEnemyMilitaryBuildings();
    unsigned minEnemyDist = std::numeric_limits<unsigned>::max();
    unsigned targetsInRange = 0u;
    double targetValueBonus = 0.0;

    for(const nobMilitary* enemy : enemies)
    {
        if(!enemy)
            continue;
        const unsigned d = gwb.calcDistance(pos, enemy->getPos());
        if(d < minEnemyDist)
            minEnemyDist = d;
        if(d <= 14u)
        {
            ++targetsInRange;
            if(enemy->getBuildingType() == BuildingType::Fortress)
                targetValueBonus += 20.0;
            else if(enemy->getBuildingType() == BuildingType::Watchtower)
                targetValueBonus += 12.0;
        }
    }

    if(targetsInRange == 0u || minEnemyDist > 14u)
        return -1.0;

    return 65.0 - static_cast<double>(minEnemyDist) * 2.0 + static_cast<double>(targetsInRange - 1u) * 15.0
           + targetValueBonus;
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

double SmartFairAI::evaluateMountainExpansionBonus(MapPoint pos, const EconomyState& eco) const
{
    const std::vector<MapPoint>& mountainPoints = getUnclaimedMountainPoints();
    if(mountainPoints.empty())
        return 0.0;

    // Staerke des Berg-Fokus: maximal solange noch kein Gold gefunden, danach fuer Kohle/Eisen moderater
    double priorityFactor = 0.0;
    if(eco.goldMines == 0u && !hasDiscoveredResourceForMine(BuildingType::GoldMine))
        priorityFactor = 1.0;
    else if(eco.coalMines < 2u || eco.ironMines < 1u)
        priorityFactor = 0.65;
    else if(eco.getTotalMines() < 6u)
        priorityFactor = 0.25;
    else
        return 0.0;

    unsigned nearbyMountainTiles = 0u;
    unsigned nearestDist = std::numeric_limits<unsigned>::max();
    MapPoint nearestMountain = MapPoint::invalid();

    for(const MapPoint mPt : mountainPoints)
    {
        const unsigned d = gwb.calcDistance(pos, mPt);
        if(d <= 10u)
            ++nearbyMountainTiles;
        if(d < nearestDist)
        {
            nearestDist = d;
            nearestMountain = mPt;
        }
    }

    double rawBonus = std::min(static_cast<double>(nearbyMountainTiles) * 9.0, 110.0);

    if(nearestMountain.isValid() && nearestDist <= 32u)
    {
        unsigned bestExistingDist = std::numeric_limits<unsigned>::max();
        if(const nobHQ* hq = aii.getHeadquarter())
            bestExistingDist = gwb.calcDistance(hq->getPos(), nearestMountain);

        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil)
                continue;
            const unsigned d = gwb.calcDistance(mil->getPos(), nearestMountain);
            if(d < bestExistingDist)
                bestExistingDist = d;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(!site || !isMilitaryBuildingType(site->getBuildingType()))
                continue;
            const unsigned d = gwb.calcDistance(site->getPos(), nearestMountain);
            if(d < bestExistingDist)
                bestExistingDist = d;
        }

        if(bestExistingDist < std::numeric_limits<unsigned>::max() && nearestDist < bestExistingDist)
            rawBonus += static_cast<double>(bestExistingDist - nearestDist) * 8.5;

        rawBonus += static_cast<double>(32u - nearestDist) * 1.2;
    }

    return rawBonus * priorityFactor;
}

double SmartFairAI::evaluateMilitarySite(MapPoint pos, BuildingType type, const EconomyState& eco,
                                         MilitaryRole role) const
{
    const bool frontline = isFrontlineBuilding(pos);
    const int borderVal = aii.calcResourceValue(pos, AIResource::Borderland);

    if(role == MilitaryRole::TrainingBackland && frontline)
        return -1.0;
    if(role == MilitaryRole::BorderStronghold && !frontline)
        return -1.0;

    if(role != MilitaryRole::TrainingBackland && !frontline && borderVal <= 0)
        return -1.0;

    // Typabhaengige Abstandsregeln (keine doppelten Burgen nebeneinander)
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const unsigned minDist = getMinMilitarySpacing(type, mil->getBuildingType());
        if(gwb.calcDistance(pos, mil->getPos()) < minDist)
            return -1.0;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || !isMilitaryBuildingType(site->getBuildingType()))
            continue;
        const unsigned minDist = getMinMilitarySpacing(type, site->getBuildingType());
        if(gwb.calcDistance(pos, site->getPos()) < minDist)
            return -1.0;
    }

    // Ausbildungsburg: sicher im Hinterland, moeglichst kurze Wege zum HQ/Lager und zur Muenzpraegerei
    if(role == MilitaryRole::TrainingBackland)
    {
        const unsigned whDist = distanceToNearestStorehouse(pos);
        double score = 90.0;
        if(whDist <= 16u)
            score += static_cast<double>(18u - whDist) * 2.5;
        else
            score -= static_cast<double>(whDist - 16u) * 1.5;

        if(aii.isBuildingNearby(BuildingType::Mint, pos, 14))
            score += 20.0;
        if(aii.isBuildingNearby(BuildingType::GoldMine, pos, 18))
            score += 10.0;

        return score;
    }

    const double mountainBonus = evaluateMountainExpansionBonus(pos, eco);
    if(role == MilitaryRole::MountainExpansion && mountainBonus <= 5.0)
        return -1.0;

    double score = static_cast<double>(std::max(0, borderVal)) * 0.9 + 15.0 + mountainBonus;

    if(type == BuildingType::Fortress)
    {
        if(frontline)
            score += 45.0;
        else
            return -1.0; // Burgen im Hinterland nur als dedizierte Ausbildungsburg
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

void SmartFairAI::applyMilitarySettingsIfNeeded()
{
    if(militarySettingsApplied_)
        return;

    // 0: Rang (10 = starke Soldaten zuerst -> Generaele an die Front)
    // 1: Verteidigerstaerke (5 = maximal)
    // 2: Ausfaelle / aggressive Verteidiger (3 = moderat)
    // 3: Angreifer-Quote (5 = maximal)
    // 4: Inland/Far (8 = 100%, damit die Ausbildungsburg immer voll besetzt wird; andere Inland-Gebaeude werden per
    //    SetTroopLimit gedrosselt oder abgerissen)
    // 5: Mid (6), 6: Harbor (8), 7: Near/Grenze (8 = 100%)
    const MilitarySettings desiredSettings = {10u, 5u, 3u, 5u, 8u, 6u, 8u, 8u};
    if(aii.ChangeMilitary(desiredSettings))
        militarySettingsApplied_ = true;
}

void SmartFairAI::setBuildingTroopLimits(const nobMilitary* mil, const std::array<unsigned, 5>& limits)
{
    if(!mil)
        return;

    const MapPoint pos = mil->getPos();
    for(unsigned rank = 0u; rank < 5u; ++rank)
    {
        if(mil->getTroopLimit(rank) != limits[rank])
            aii.SetTroopLimit(pos, static_cast<unsigned char>(rank), limits[rank]);
    }
}

void SmartFairAI::manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const nobMilitary* trainingFort = findTrainingFortress();
    bool trainingActive = false;

    // ------------------------------------------------------------------------
    // A) Ausbildungsburg: immer voll besetzen, Muenz-Effizienz & echte Rotation
    //    (Generaele raus -> Söldner/Rekruten rein -> ausbilden)
    // ------------------------------------------------------------------------
    if(trainingFort && !trainingFort->isBeingCaptured())
    {
        unsigned totalTroops = 0u;
        unsigned generals = 0u;
        for(const nofPassiveSoldier& soldier : trainingFort->getTroops())
        {
            ++totalTroops;
            if(static_cast<unsigned>(soldier.getRank()) >= 4u)
                ++generals;
        }

        const unsigned cap = trainingFort->getMaxTroopsCt();
        const bool canFeedCoins = (eco.coins >= 1u || eco.goldMines >= 1u || eco.mints >= 1u);

        if(totalTroops > 0u && generals >= totalTroops)
        {
            // Alle Soldaten in der Ausbildungsburg sind fertig ausgebildete Generaele -> Muenzstopp & Rotation starten
            if(!trainingFort->isGoldDisabled())
                aii.SetCoinsAllowed(trainingFort, false);

            if(eco.hqNonGenerals > 0u)
            {
                trainingFortressRefilling_ = true;
                if(trainingRefillStartGF_ == 0u)
                    trainingRefillStartGF_ = currentGF;
                setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, 0u});
            }
        } else
        {
            const bool needRefill =
              trainingFortressRefilling_ || totalTroops < cap || (generals > 0u && trainingFort->isGoldDisabled());

            if(needRefill)
            {
                if(trainingRefillStartGF_ == 0u)
                    trainingRefillStartGF_ = currentGF;

                const unsigned refillElapsed = currentGF - trainingRefillStartGF_;
                const bool readyFullClean = (totalTroops >= cap && generals == 0u);
                const bool readyFullTimeout = (totalTroops >= cap && generals < totalTroops && refillElapsed >= 600u);
                const bool readyPartialNoRecruits =
                  (totalTroops >= 4u && generals < totalTroops && eco.hqNonGenerals == 0u && refillElapsed >= 450u);

                if(readyFullClean || readyFullTimeout || readyPartialNoRecruits)
                {
                    // Burg ist voll mit Rekruten -> Ausbildung starten
                    trainingFortressRefilling_ = false;
                    trainingRefillStartGF_ = 0u;
                    setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, cap});
                    if(canFeedCoins && trainingFort->isGoldDisabled())
                        aii.SetCoinsAllowed(trainingFort, true);
                    trainingActive = canFeedCoins;
                } else
                {
                    // Noch im Auffuell-/Rotationsmodus: keine Muenzen verschwenden, Generaele raus & Rekruten rein
                    if(!trainingFort->isGoldDisabled())
                        aii.SetCoinsAllowed(trainingFort, false);
                    if(eco.hqNonGenerals > 0u)
                        setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, 0u});
                }
            } else
            {
                // Laufende Ausbildung bei voller Burg
                setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, cap});
                if(canFeedCoins && trainingFort->isGoldDisabled())
                    aii.SetCoinsAllowed(trainingFort, true);
                trainingActive = canFeedCoins;
            }
        }
    }

    // ------------------------------------------------------------------------
    // B) Uebrige Militaergebaeude:
    //    - Hinterland: nutzlose Baracken abreissen, sonst max. 1 schwacher Soldat (keine Generaele binden)
    //    - Front: so viele Generaele wie moeglich per kontrollierter Rotation nachziehen
    // ------------------------------------------------------------------------
    unsigned remainingFreeGenerals = eco.hqGenerals;
    unsigned frontSwapsThisTick = 0u;
    constexpr unsigned maxFrontSwapsPerTick = 2u;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil == trainingFort || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;

        const MapPoint pos = mil->getPos();
        const unsigned key = encode(pos);
        const bool frontline = isFrontlineBuilding(pos);
        const unsigned cap = mil->getMaxTroopsCt();

        if(!frontline)
        {
            // Muenzen im Hinterland ausserhalb der Ausbildungsburg immer aus
            if(!mil->isGoldDisabled())
                aii.SetCoinsAllowed(mil, false);

            // Nutzlose Hinterland-Baracken/Wachstuben abreissen, damit Soldaten frei werden
            if(mil->isUseless() && mil->isDemolitionAllowed() && mil->getBuildingType() != BuildingType::Fortress)
            {
                const noFlag* flag = mil->getFlag();
                aii.DestroyBuilding(mil);
                if(flag && countFlagRoutes(flag) <= 1)
                    aii.DestroyFlag(flag);
                continue;
            }

            // Noetige Hinterland-Gebaeude auf maximal 1 Nicht-General drosseln (Generaele abziehen!)
            if(eco.hqPrivates > 0u)
                setBuildingTroopLimits(mil, {1u, 0u, 0u, 0u, 0u});
            else if(eco.hqNonGenerals > 0u)
                setBuildingTroopLimits(mil, {1u, 1u, 1u, 1u, 0u});
            else
                setBuildingTroopLimits(mil, {1u, 1u, 1u, 1u, 1u});

            continue;
        }

        // Front-Militaergebaeude analysieren
        std::array<unsigned, 5> byRank = {0u, 0u, 0u, 0u, 0u};
        unsigned totalTroops = 0u;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++byRank[rank];
            ++totalTroops;
        }

        const unsigned nonGenerals = totalTroops - byRank[4];
        const unsigned required = mil->calcRequiredNumTroops();

        // Wenn Unterbesetzung droht und keine freien Generaele da sind: alle Raenge sofort wieder freigeben
        if(totalTroops < required && remainingFreeGenerals == 0u)
        {
            setBuildingTroopLimits(mil, {cap, cap, cap, cap, cap});
        } else if(remainingFreeGenerals > 0u && nonGenerals > 0u && totalTroops >= 2u
                  && frontSwapsThisTick < maxFrontSwapsPerTick)
        {
            const auto cdIt = frontRotationCooldown_.find(key);
            const bool offCooldown = (cdIt == frontRotationCooldown_.end() || (currentGF - cdIt->second) >= 200u);

            if(offCooldown)
            {
                // Schwaechsten vorhandenen Rang (0..3) schrittweise gegen wartende Generaele aus dem HQ tauschen
                unsigned weakestRank = 4u;
                for(unsigned r = 0u; r < 4u; ++r)
                {
                    if(byRank[r] > 0u)
                    {
                        weakestRank = r;
                        break;
                    }
                }

                if(weakestRank < 4u)
                {
                    const unsigned swapCount = std::min(remainingFreeGenerals, std::min(byRank[weakestRank], 2u));
                    std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, cap};
                    limits[weakestRank] = byRank[weakestRank] - swapCount;
                    for(unsigned r = weakestRank + 1u; r < 4u; ++r)
                        limits[r] = byRank[r];

                    setBuildingTroopLimits(mil, limits);
                    remainingFreeGenerals -= swapCount;
                    ++frontSwapsThisTick;
                    frontRotationCooldown_[key] = currentGF;
                }
            }
        } else if(nonGenerals == 0u)
        {
            // Voll mit Generaelen: bei Bedarf wieder normale Limits erlauben, falls keine Reserve-Generaele da sind
            if(remainingFreeGenerals > 0u)
                setBuildingTroopLimits(mil, {0u, 0u, 0u, 0u, cap});
            else
                setBuildingTroopLimits(mil, {cap, cap, cap, cap, cap});
        }

        // Muenzen an der Front nur bei echtem Ueberschuss (Ausbildungsburg hat immer Vorrang)
        const BuildingType bt = mil->getBuildingType();
        const bool isStronghold = (bt == BuildingType::Fortress || bt == BuildingType::Watchtower);
        const bool allowCoins = !trainingActive && isStronghold && nonGenerals > 0u && eco.coins >= 6u;

        if(mil->isGoldDisabled() == allowCoins)
            aii.SetCoinsAllowed(mil, allowCoins);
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
    const unsigned availableGenerals = countAvailableGenerals(targetPos);
    const unsigned defenders = bestTarget->getNumTroops();
    const bool isLargeTarget =
      (bestTarget->getBuildingType() == BuildingType::Fortress || bestTarget->getBuildingType() == BuildingType::Watchtower);
    const unsigned minBaseGenerals = isLargeTarget ? 5u : 4u;
    const unsigned requiredGenerals = std::max(minBaseGenerals, defenders + 2u);

    // Erst angreifen, wenn genuegend Generaele bereitstehen (keine fruehen Gefreiten-Angriffe)
    if(availableGenerals >= requiredGenerals)
    {
        const unsigned attackCount = std::min(availableGenerals, defenders * 2u + 3u);
        aii.Attack(targetPos, attackCount, true);
    }
}

unsigned SmartFairAI::countAvailableGenerals(MapPoint dest) const
{
    const nobMilitary* trainingFort = findTrainingFortress();
    unsigned totalGenerals = 0u;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil == trainingFort || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;

        const unsigned troops = mil->getNumTroops();
        const unsigned minKeep = isFrontlineBuilding(mil->getPos()) ? 2u : 1u;
        if(troops <= minKeep)
            continue;

        const unsigned maxSendFromBld = troops - minKeep;
        const std::vector<nofPassiveSoldier*> candidates = mil->getSoldiersForAttack(dest);
        unsigned bldGenerals = 0u;
        for(const nofPassiveSoldier* soldier : candidates)
        {
            if(soldier && static_cast<unsigned>(soldier->getRank()) >= 4u)
                ++bldGenerals;
        }

        totalGenerals += std::min(bldGenerals, maxSendFromBld);
    }

    return totalGenerals;
}

double SmartFairAI::scoreAttackTarget(const nobMilitary* enemyMil) const
{
    if(!enemyMil)
        return 0.0;

    const MapPoint pos = enemyMil->getPos();
    const unsigned availableGenerals = countAvailableGenerals(pos);
    const unsigned defenders = enemyMil->getNumTroops();
    const bool isLargeTarget =
      (enemyMil->getBuildingType() == BuildingType::Fortress || enemyMil->getBuildingType() == BuildingType::Watchtower);
    const unsigned minBaseGenerals = isLargeTarget ? 5u : 4u;
    const unsigned requiredGenerals = std::max(minBaseGenerals, defenders + 2u);

    if(availableGenerals < requiredGenerals)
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

    score += static_cast<double>(availableGenerals - defenders) * 3.0;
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

void SmartFairAI::refreshMapCaches() const
{
    if(candidateCacheValid_)
        return;

    candidateCache_.clear();
    unclaimedMountainCache_.clear();

    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    const unsigned char myId = aii.getPlayerId();

    for(unsigned y = 0u; y < height; ++y)
    {
        for(unsigned x = 0u; x < width; ++x)
        {
            const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
            if(aii.isOwnTerritory(pt))
            {
                const BuildingQuality bq = aii.getBuildingQuality(pt);
                if(bq != BuildingQuality::Nothing && bq != BuildingQuality::Flag)
                    candidateCache_.push_back(pt);
            } else if(gwb.getNode(pt).owner == 0u && aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine
                      && gwb.calcVisiblityWithAllies(pt, myId) != Visibility::Invisible)
            {
                unclaimedMountainCache_.push_back(pt);
            }
        }
    }

    candidateCacheValid_ = true;
}

const std::vector<MapPoint>& SmartFairAI::getOwnedCandidatePoints() const
{
    refreshMapCaches();
    return candidateCache_;
}

const std::vector<MapPoint>& SmartFairAI::getUnclaimedMountainPoints() const
{
    refreshMapCaches();
    return unclaimedMountainCache_;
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
