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
#include "buildings/nobHQ.h"// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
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
constexpr unsigned MAX_CATAPULTS = 5u;
constexpr unsigned CATAPULT_STOP_STONES = 10u;
constexpr unsigned CATAPULT_RESUME_STONES = 16u;
constexpr unsigned EXPANSION_INTERVAL_EARLY_GF = 450u;
constexpr unsigned EXPANSION_INTERVAL_LATE_GF = 750u;
constexpr unsigned BLOCKED_SITE_COOLDOWN_GF = 2500u;
constexpr unsigned GOLD_FORESTER_PAUSE_MAX_GF = 3000u;

constexpr BuildingType USUAL_BUILDING_TYPES[] = {
  BuildingType::Woodcutter,  BuildingType::Sawmill,       BuildingType::Forester,     BuildingType::Quarry,
  BuildingType::Fishery,     BuildingType::Hunter,        BuildingType::Farm,         BuildingType::Well,
  BuildingType::Mill,        BuildingType::Bakery,        BuildingType::PigFarm,      BuildingType::Slaughterhouse,
  BuildingType::Brewery,     BuildingType::CoalMine,      BuildingType::IronMine,     BuildingType::GraniteMine,
  BuildingType::GoldMine,    BuildingType::Ironsmelter,   BuildingType::Metalworks,   BuildingType::Armory,
  BuildingType::Mint,        BuildingType::Catapult};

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

/// Typabhaengiger Mindestabstand zwischen zwei Militaergebaeuden (an der Front dichtere Burgen-Linien erlaubt)
unsigned getMinMilitarySpacing(BuildingType newType, BuildingType existingType, bool frontline)
{
    if(frontline)
    {
        if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
            return 9u;
        if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
           || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress))
            return 8u;
        if(newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower)
            return 8u;
        if(newType == BuildingType::Fortress || existingType == BuildingType::Fortress
           || newType == BuildingType::Watchtower || existingType == BuildingType::Watchtower)
            return 4u;
        return 5u;
    }

    if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
        return 14u;
    if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
       || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress))
        return 11u;
    if(newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower)
        return 10u;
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

/// Sammelt alle Fahnen, die ueber Strassen von den gegebenen Startfahnen aus erreichbar sind
std::vector<const noFlag*> collectFlagsFromSeeds(const AIInterface& aii, const std::vector<const noFlag*>& seeds)
{
    std::vector<const noFlag*> flags;
    std::unordered_set<const noRoadNode*> visited;
    std::vector<const noRoadNode*> open;

    for(const noFlag* flag : seeds)
    {
        if(flag && aii.isOwnTerritory(flag->getPos()) && visited.insert(flag).second)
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
                if(other && aii.isOwnTerritory(other->getPos()) && visited.insert(other).second)
                    open.push_back(other);
            }
        }
    }
    return flags;
}

/// Sammelt alle Fahnen, die ueber Strassen mit einem Lager/HQ verbunden sind
std::vector<const noFlag*> collectFlags(const AIInterface& aii)
{
    std::vector<const noFlag*> seeds;
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh && wh->getFlag())
            seeds.push_back(wh->getFlag());
    }
    return collectFlagsFromSeeds(aii, seeds);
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
    currentGF_ = gf;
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
        manageCatapults(eco);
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

    // Freie (nicht in Militaergebaeuden stationierte) Soldaten je Rang 0..4 berechnen
    std::array<unsigned, 5> stationedByRank = {0u, 0u, 0u, 0u, 0u};
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++stationedByRank[rank];
        }
    }

    const std::array<unsigned, 5> totalByRank = {inv.people[Job::Private],
                                                 inv.people[Job::PrivateFirstClass],
                                                 inv.people[Job::Sergeant],
                                                 inv.people[Job::Officer],
                                                 inv.people[Job::General]};

    for(unsigned r = 0u; r < 5u; ++r)
        eco.hqByRank[r] = (totalByRank[r] > stationedByRank[r]) ? (totalByRank[r] - stationedByRank[r]) : 0u;

    eco.hqPrivates = eco.hqByRank[0];
    eco.hqNonGenerals = eco.hqByRank[0] + eco.hqByRank[1] + eco.hqByRank[2] + eco.hqByRank[3];
    eco.hqGenerals = eco.hqByRank[4];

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
            case BuildingType::Guardhouse:
                ++eco.militaryBuildings;
                ++eco.activeMilitaryExpansionSites;
                break;
            default: break;
        }
    }

    // Echter Werkzeugmangel: nur ausloesen, wenn ein benoetigtes Werkzeug wirklich 0 ist UND ein Gebaeude/Bedarf
    // mangels passender Fachkraft nicht mehr besetzt werden kann
    const unsigned totalMines = eco.getTotalMines();
    const bool missingPickAxe =
      (inv.goods[GoodType::PickAxe] == 0u)
      && (inv.people[Job::Miner] < totalMines || inv.people[Job::Stonemason] < eco.quarries);
    const bool missingAxe = (inv.goods[GoodType::Axe] == 0u) && (inv.people[Job::Woodcutter] < eco.woodcutters);
    const bool missingSaw = (inv.goods[GoodType::Saw] == 0u) && (inv.people[Job::Carpenter] < eco.sawmills);
    const bool missingShovel = (inv.goods[GoodType::Shovel] == 0u) && (inv.people[Job::Forester] < eco.foresters);
    const bool missingScythe = (inv.goods[GoodType::Scythe] == 0u) && (inv.people[Job::Farmer] < eco.farms);
    const bool missingRod = (inv.goods[GoodType::RodAndLine] == 0u) && (inv.people[Job::Fisher] < eco.fisheries);
    const bool missingBow = (inv.goods[GoodType::Bow] == 0u) && (inv.people[Job::Hunter] < eco.hunters);
    const bool missingRollingpin =
      (inv.goods[GoodType::Rollingpin] == 0u) && (inv.people[Job::Baker] < eco.bakeries);
    const bool missingCleaver =
      (inv.goods[GoodType::Cleaver] == 0u) && (inv.people[Job::Butcher] < eco.slaughterhouses);
    const bool missingCrucible =
      (inv.goods[GoodType::Crucible] == 0u)
      && (inv.people[Job::IronFounder] < eco.ironSmelters || inv.people[Job::Minter] < eco.mints);
    const bool missingTongs = (inv.goods[GoodType::Tongs] == 0u) && (inv.people[Job::Armorer] < eco.armories);
    const bool missingHammer =
      (inv.goods[GoodType::Hammer] == 0u)
      && ((eco.activeConstructionSites > 0u && inv.people[Job::Builder] == 0u)
          || (inv.people[Job::Geologist] == 0u && hasAnyOwnedMineSpot()));

    eco.toolShortage = missingPickAxe || missingAxe || missingSaw || missingShovel || missingScythe || missingRod
                       || missingBow || missingRollingpin || missingCleaver || missingCrucible || missingTongs
                       || missingHammer;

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

    // Erste Grenzerweiterung zuegig in alle Richtungen (mit Berg-Bevorzugung)
    if(eco.militaryBuildings < 3 && eco.activeMilitaryExpansionSites == 0u)
    {
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
    }

    // Stufe 2: Frueher Gold-Fokus, Ausbildungsburg, Front-Burgen & Front-Katapulte
    const bool goldDiscovered = isGoldDiscovered();
    const bool goldInfraPending =
      goldDiscovered && (aii.getBuildings(BuildingType::Mint).empty() || findTrainingFortress() == nullptr);

    if(eco.getTotalMines() < MAX_TOTAL_MINES && eco.goldMines < 1 && canPlace(BuildingType::GoldMine))
        return BuildRequest{BuildingType::GoldMine};

    // Ausbildungsburg sofort bei Goldfund (komplett unabhaengig von Militaer-Abstaenden; auf kleinen Karten Fallback)
    if(goldDiscovered && countBacklandFortresses() == 0u)
    {
        const bool canPlaceBackland = hasValidBacklandFortressSite(eco);
        const bool canPlaceFallback =
          !canPlaceBackland && eco.fortresses == 0u
          && hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingFallback);

        if(canPlaceBackland || canPlaceFallback)
        {
            if(eco.boards >= 4u && eco.stones >= 6u)
            {
                return BuildRequest{BuildingType::Fortress,
                                    canPlaceBackland ? MilitaryRole::TrainingBackland : MilitaryRole::TrainingFallback};
            }

            // Baustoffe fuer die Ausbildungsburg ansparen, sofern Holz- und Steinproduktion laufen
            const bool canProduceBoards = (eco.boards >= 4u) || (eco.woodcutters >= 1u && eco.sawmills >= 1u);
            const bool canProduceStones = (eco.stones >= 6u) || (eco.quarries >= 1u || eco.graniteMines >= 1u);
            if(canProduceBoards && canProduceStones)
                return std::nullopt;
        }
    }

    if(eco.mints < 1 && (eco.goldMines >= 1 || eco.gold >= 1) && canPlace(BuildingType::Mint))
        return BuildRequest{BuildingType::Mint};

    // Grenz-Burgen bei Feindsichtung konsequent und frueh hochziehen (Wachturm nur als Not-Fallback)
    if(eco.boards >= 6 && eco.stones >= 8 && needsBorderFortress()
       && hasValidBorderStrongholdSite(BuildingType::Fortress, eco))
    {
        return BuildRequest{BuildingType::Fortress, MilitaryRole::BorderStronghold};
    }
    if(eco.boards >= 4 && eco.stones >= 6 && needsBorderWatchtower()
       && hasValidBorderStrongholdSite(BuildingType::Watchtower, eco))
    {
        return BuildRequest{BuildingType::Watchtower, MilitaryRole::BorderStronghold};
    }

    // Katapulte an der Grenze (aktiv auf Feindgebaeude & als Befestigung im Abstand) mit Stein-Absicherung
    if(eco.catapults < MAX_CATAPULTS && eco.boards >= 6 && eco.stones >= 12
       && (eco.quarries >= 1 || eco.graniteMines >= 1 || eco.stones >= 20) && aii.canBuildCatapult()
       && canPlace(BuildingType::Catapult))
    {
        return BuildRequest{BuildingType::Catapult};
    }

    // Periodischer Expansions-Puls in alle Richtungen (verhindert Steckenbleiben in einem Gebiet)
    if(needsPeriodicExpansion(eco))
    {
        if(eco.stones >= 6 && eco.boards >= 6 && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
    }

    // Stufe 3: Schnelle Protein-Nahrung (2 Fischerhuetten + 1 Jaeger, falls moeglich)
    if(eco.fisheries < 2 && canPlace(BuildingType::Fishery))
        return BuildRequest{BuildingType::Fishery};
    if(eco.hunters < 1 && canPlace(BuildingType::Hunter))
        return BuildRequest{BuildingType::Hunter};

    // Fruehe Berg-Expansion: falls noch kein Berg im eigenen Gebiet liegt, zielstrebig zum Berg vorbauen
    if(!hasAnyOwnedMineSpot() && !getUnclaimedMountainPoints().empty() && eco.militaryBuildings < 7
       && eco.activeMilitaryExpansionSites == 0u)
    {
        if(canPlace(BuildingType::Barracks, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::MountainExpansion};
        if(canPlace(BuildingType::Guardhouse, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::MountainExpansion};
    }

    // Holz- und Steinproduktion moderat skalieren (keinen zweiten Foerster waehrend Gold-Bauplatz-Freiraeumung)
    if(eco.woodcutters < 4 && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.sawmills < 2 && eco.woodcutters >= 3 && canPlace(BuildingType::Sawmill))
        return BuildRequest{BuildingType::Sawmill};
    if(eco.foresters < 2 && !goldInfraPending && canPlace(BuildingType::Forester))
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

    // Schlosserei ausschliesslich bei echtem Werkzeugmangel bauen (kein passendes Werkzeug im Bestand & Bedarf offen)
    if(eco.metalworks < 1 && eco.toolShortage && (eco.ironSmelters >= 1 || eco.iron >= 1) && eco.boards >= 6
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

    // Standard-Expansion: gleichmaessig in alle offenen Richtungen (mit Berg-Bonus)
    if(eco.stones >= 6 && eco.boards >= 6 && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
        return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
    if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
        return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};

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
    unsigned maxParallelSites = (eco.boards > 15 && eco.stones > 12) ? 4u : 2u;
    if(maxParallelSites < 3u
       && ((eco.boards >= 8 && eco.stones >= 10 && needsBorderFortress())
           || (eco.boards >= 6 && needsPeriodicExpansion(eco))))
    {
        maxParallelSites = 3u;
    }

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
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const std::vector<const noFlag*> mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    for(const noFlag* flag : mainFlags)
    {
        if(flag)
            mainFlagKeys.insert(encode(flag->getPos()));
    }

    auto findBestReachableSpot = [&](BuildingType bType, MilitaryRole role) -> MapPoint {
        std::vector<std::pair<double, MapPoint>> scored;
        for(const MapPoint pt : candidates)
        {
            const BuildingQuality bq = aii.getBuildingQuality(pt);
            if(!canFitBuildingOnBQ(bType, bq))
                continue;

            const double score = scoreBuildingSite(pt, bType, eco, role);
            if(score > 0.0)
                scored.emplace_back(score, pt);
        }

        if(scored.empty())
            return MapPoint::invalid();

        const size_t checkLimit = std::min<size_t>(scored.size(), 15u);
        std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(checkLimit), scored.end(),
                          [](const auto& a, const auto& b) { return a.first > b.first; });

        for(size_t i = 0u; i < checkLimit; ++i)
        {
            const MapPoint pt = scored[i].second;
            const MapPoint flagPos = gwb.getNeighbour(pt, Direction::SouthEast);
            if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                continue;

            if(mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
                return pt;

            if(findShortestRoadToNetwork(flagPos, 24u, false, pt).has_value())
                return pt;
        }

        return MapPoint::invalid();
    };

    MapPoint bestSpot = findBestReachableSpot(targetType, targetRole);

    if(!bestSpot.isValid() && targetRole == MilitaryRole::TrainingBackland && eco.fortresses == 0u)
    {
        targetRole = MilitaryRole::TrainingFallback;
        bestSpot = findBestReachableSpot(targetType, targetRole);
    }

    if(!bestSpot.isValid() && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse
       && targetType != BuildingType::Fortress && targetType != BuildingType::Mint)
    {
        targetType = BuildingType::Barracks;
        targetRole = MilitaryRole::AllDirectionExpansion;
        if(aii.canBuildBuildingtype(targetType))
            bestSpot = findBestReachableSpot(targetType, targetRole);
    }

    if(bestSpot.isValid())
    {
        aii.SetBuildingSite(bestSpot, targetType);
        connectBuildingToRoadNetwork(bestSpot);
        if(isMilitaryBuildingType(targetType))
            lastMilitaryBuildGF_ = currentGF_;
    }
}

bool SmartFairAI::isGoldDiscovered() const
{
    const Inventory& inv = aii.getInventory();
    if(inv.goods[GoodType::Gold] > 0u || inv.goods[GoodType::Coins] > 0u)
        return true;

    if(!aii.getBuildings(BuildingType::GoldMine).empty())
        return true;

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::GoldMine)
            return true;
    }

    return hasDiscoveredResourceForMine(BuildingType::GoldMine);
}

bool SmartFairAI::shouldPauseForestersForGoldInfra(unsigned currentGF)
{
    if(!isGoldDiscovered())
    {
        goldForesterPauseStartGF_.reset();
        return false;
    }

    const bool hasFinishedMint = !aii.getBuildings(BuildingType::Mint).empty();
    const bool hasFinishedTrainingFort = (findTrainingFortress() != nullptr);
    if(hasFinishedMint && hasFinishedTrainingFort)
    {
        goldForesterPauseStartGF_.reset();
        return false;
    }

    if(!goldForesterPauseStartGF_.has_value())
        goldForesterPauseStartGF_ = currentGF;

    if((currentGF - *goldForesterPauseStartGF_) >= GOLD_FORESTER_PAUSE_MAX_GF)
        return false;

    // Kahlschlag-Schutz: Wenn kaum noch Bretter UND kaum noch Baeume um die Holzfaeller da sind,
    // Foerster nicht blockieren, damit der Ausbau nicht an Holzmangel scheitert
    const Inventory& inv = aii.getInventory();
    if(inv.goods[GoodType::Boards] < 8u)
    {
        bool hasTreesNearWoodcutters = false;
        for(const nobUsual* wc : aii.getBuildings(BuildingType::Woodcutter))
        {
            if(!wc)
                continue;
            unsigned treeCount = 0u;
            for(const MapPoint pt : gwb.getPointsInRadius(wc->getPos(), 7))
            {
                if(aii.getSurfaceResource(pt) == AISurfaceResource::Wood)
                {
                    ++treeCount;
                    if(treeCount >= 6u)
                    {
                        hasTreesNearWoodcutters = true;
                        break;
                    }
                }
            }
            if(hasTreesNearWoodcutters)
                break;
        }
        if(!hasTreesNearWoodcutters)
            return false;
    }

    return true;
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

bool SmartFairAI::needsPeriodicExpansion(const EconomyState& eco) const
{
    if(eco.woodcutters < 1 || eco.sawmills < 1 || eco.quarries < 1)
        return false;
    if(eco.activeMilitaryExpansionSites > 0u)
        return false;
    if((eco.hqNonGenerals + eco.hqGenerals) == 0u)
        return false;

    const unsigned interval = (eco.militaryBuildings < 6u) ? EXPANSION_INTERVAL_EARLY_GF : EXPANSION_INTERVAL_LATE_GF;
    return currentGF_ >= lastMilitaryBuildGF_ && (currentGF_ - lastMilitaryBuildGF_) >= interval;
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
    auto countOwnFortressesNear = [&](MapPoint center, unsigned radius) {
        unsigned count = 0u;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && mil->getBuildingType() == BuildingType::Fortress
               && gwb.calcDistance(center, mil->getPos()) <= radius)
                ++count;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Fortress
               && gwb.calcDistance(center, site->getPos()) <= radius)
                ++count;
        }
        return count;
    };

    // 1. Jedes eigene Front-Militaergebaeude braucht mindestens eine eigene Burg im 10-Felder-Umkreis
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        if(countOwnFortressesNear(pos, 10u) == 0u)
            return true;
    }

    // 2. Bei Feindsichtung: pro sichtbarem Feindabschnitt mindestens 2 eigene Burgen im 18-Felder-Umkreis anstreben
    for(const nobMilitary* enemy : findVisibleEnemyMilitaryBuildings())
    {
        if(!enemy)
            continue;
        const MapPoint ePos = enemy->getPos();

        bool ownFrontNearby = false;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && gwb.calcDistance(ePos, mil->getPos()) <= 22u)
            {
                ownFrontNearby = true;
                break;
            }
        }
        if(ownFrontNearby && countOwnFortressesNear(ePos, 18u) < 2u)
            return true;
    }

    return false;
}

bool SmartFairAI::needsBorderWatchtower() const
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        bool hasStrongholdNearby = false;
        for(const nobMilitary* otherMil : aii.getMilitaryBuildings())
        {
            if(!otherMil)
                continue;
            const BuildingType bt = otherMil->getBuildingType();
            if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
               && gwb.calcDistance(pos, otherMil->getPos()) <= 10u)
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
               && gwb.calcDistance(pos, site->getPos()) <= 10u)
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
    const nobMilitary* bestBackland = nullptr;
    unsigned bestBacklandDist = std::numeric_limits<unsigned>::max();

    const nobMilitary* bestFallback = nullptr;
    unsigned bestFallbackDist = std::numeric_limits<unsigned>::max();

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
            continue;

        const unsigned dist = distanceToNearestStorehouse(mil->getPos());
        if(!isFrontlineBuilding(mil->getPos()))
        {
            if(dist < bestBacklandDist)
            {
                bestBacklandDist = dist;
                bestBackland = mil;
            }
        } else if(dist < bestFallbackDist)
        {
            bestFallbackDist = dist;
            bestFallback = mil;
        }
    }

    return bestBackland ? bestBackland : bestFallback;
}

// ============================================================================
// 3. GEOLOGEN, MINEN-/STEINBRUCH-/KATAPULT-STEUERUNG & LAGER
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

    // 3. Veraltete Hinterland-Katapulte erst abbauen, wenn kein Frontgebiet und kein Feind mehr in der Naehe liegt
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
        if(inserted || age < 400u)
            continue;

        if(isFrontlineBuilding(pos))
            continue;

        bool hasEnemyNearby = false;
        for(const nobMilitary* enemy : enemies)
        {
            if(enemy && gwb.calcDistance(pos, enemy->getPos()) <= 18u)
            {
                hasEnemyNearby = true;
                break;
            }
        }

        if(!hasEnemyNearby)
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

void SmartFairAI::manageCatapults(const EconomyState& eco)
{
    // Stein-Schutzschaltung mit Hysterese: unter 10 Steinen pausieren, ab 16 Steinen wieder freigeben
    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(!catapult)
            continue;

        if(eco.stones < CATAPULT_STOP_STONES)
        {
            if(!catapult->isProductionDisabled())
                aii.SetProductionEnabled(catapult->getPos(), false);
        } else if(eco.stones >= CATAPULT_RESUME_STONES)
        {
            if(catapult->isProductionDisabled())
                aii.SetProductionEnabled(catapult->getPos(), true);
        }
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
// 4. FAHNEN-SPLITTING, BAUERNHOF-SCHUTZ & STRASSENNETZ-ANBINDUNG / REPARATUR
// ============================================================================

std::vector<const noFlag*> SmartFairAI::collectMainNetworkFlags() const
{
    if(const nobHQ* hq = aii.getHeadquarter())
    {
        if(const noFlag* hqFlag = hq->getFlag())
            return collectFlagsFromSeeds(aii, {hqFlag});
    }
    return collectFlags(aii);
}

bool SmartFairAI::connectFlagComponentToNetwork(const std::vector<const noFlag*>& islandFlags,
                                                const std::vector<const noFlag*>& mainFlags, unsigned maxLength,
                                                bool strictFarmCheck)
{
    if(islandFlags.empty() || mainFlags.empty())
        return false;

    struct FlagPair
    {
        unsigned approxDist;
        MapPoint startPos;
        MapPoint endPos;
    };

    std::vector<FlagPair> pairs;
    for(const noFlag* iFlag : islandFlags)
    {
        if(!iFlag || !aii.isOwnTerritory(iFlag->getPos()))
            continue;
        const MapPoint iPos = iFlag->getPos();

        for(const noFlag* mFlag : mainFlags)
        {
            if(!mFlag || !aii.isOwnTerritory(mFlag->getPos()))
                continue;
            const MapPoint mPos = mFlag->getPos();
            if(iPos == mPos)
                return true;

            const unsigned dist = gwb.calcDistance(iPos, mPos);
            if(dist > 0u && dist <= maxLength)
                pairs.push_back({dist, iPos, mPos});
        }
    }

    if(pairs.empty())
        return false;

    const size_t checkLimit = std::min<size_t>(pairs.size(), 16u);
    std::partial_sort(pairs.begin(), pairs.begin() + static_cast<std::ptrdiff_t>(checkLimit), pairs.end(),
                      [](const FlagPair& a, const FlagPair& b) { return a.approxDist < b.approxDist; });

    MapPoint bestStart = MapPoint::invalid();
    std::vector<Direction> bestRoute;
    unsigned bestLength = std::numeric_limits<unsigned>::max();

    for(size_t i = 0u; i < checkLimit; ++i)
    {
        if(pairs[i].approxDist >= bestLength)
            break;

        std::vector<Direction> route;
        unsigned length = 0u;
        if(!aii.findFreePathForNewRoad(pairs[i].startPos, pairs[i].endPos, &route, &length))
            continue;
        if(route.empty() || length > maxLength || length >= bestLength)
            continue;
        if(strictFarmCheck && !isRoadPathSafeForFarms(pairs[i].startPos, pairs[i].endPos, route))
            continue;

        bestLength = length;
        bestStart = pairs[i].startPos;
        bestRoute = std::move(route);
    }

    if(!bestStart.isValid() || bestRoute.empty())
        return false;

    return aii.BuildRoad(bestStart, false, bestRoute);
}

void SmartFairAI::ensureBuildingSitesConnected(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    std::vector<const noFlag*> mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    for(const noFlag* flag : mainFlags)
    {
        if(flag)
            mainFlagKeys.insert(encode(flag->getPos()));
    }

    std::unordered_set<unsigned> processedDisconnectedFlags;
    std::unordered_set<unsigned> activeUnconnectedSites;
    std::unordered_set<unsigned> desiredPausedForesters;

    unsigned reconnectAttempts = 0u;
    constexpr unsigned maxReconnectAttemptsPerTick = 6u;

    auto tryBridgeFlagComponent = [&](const noFlag* flag, unsigned strictMaxLen, unsigned fallbackMaxLen) -> bool {
        if(!flag || !aii.isOwnTerritory(flag->getPos()))
            return false;

        const unsigned fKey = encode(flag->getPos());
        if(mainFlagKeys.find(fKey) != mainFlagKeys.end())
            return true;
        if(processedDisconnectedFlags.find(fKey) != processedDisconnectedFlags.end())
            return false;
        if(reconnectAttempts >= maxReconnectAttemptsPerTick)
            return false;

        const std::vector<const noFlag*> islandFlags = collectFlagsFromSeeds(aii, {flag});
        for(const noFlag* iFlag : islandFlags)
        {
            if(iFlag)
                processedDisconnectedFlags.insert(encode(iFlag->getPos()));
        }

        ++reconnectAttempts;
        bool bridged = connectFlagComponentToNetwork(islandFlags, mainFlags, strictMaxLen, true);
        if(!bridged)
            bridged = connectFlagComponentToNetwork(islandFlags, mainFlags, fallbackMaxLen, false);

        if(bridged)
        {
            for(const noFlag* iFlag : islandFlags)
            {
                if(iFlag && mainFlagKeys.insert(encode(iFlag->getPos())).second)
                    mainFlags.push_back(iFlag);
            }
            return true;
        }
        return false;
    };

    auto pauseForester = [&](const nobUsual* forester) {
        if(!forester)
            return;
        const MapPoint fPos = forester->getPos();
        const unsigned fKey = encode(fPos);
        desiredPausedForesters.insert(fKey);
        pausedForesters_.insert(fKey);
        if(!forester->isProductionDisabled())
            aii.SetProductionEnabled(fPos, false);
    };

    auto pauseNearbyForesters = [&](MapPoint pos) {
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
        {
            if(forester && gwb.calcDistance(pos, forester->getPos()) <= 11u)
                pauseForester(forester);
        }
    };

    // 1. Abgetrennte Zwischenlager wieder an das HQ-Hauptnetz anbinden (z.B. nach Gebietsverlust)
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || !wh->getFlag())
            continue;
        const unsigned flagKey = encode(wh->getFlag()->getPos());
        if(mainFlagKeys.find(flagKey) == mainFlagKeys.end())
            tryBridgeFlagComponent(wh->getFlag(), 24u, 45u);
    }

    // 2. Unverbundene Baustellen pruefen, ggf. nahe Foerster pausieren und nur nach langer Blockade abreissen
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;

        const MapPoint sitePos = site->getPos();
        const MapPoint flagPos = gwb.getNeighbour(sitePos, Direction::SouthEast);
        if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
            continue;

        const unsigned flagKey = encode(flagPos);
        if(mainFlagKeys.find(flagKey) != mainFlagKeys.end())
            continue;

        const unsigned siteKey = encode(sitePos);
        activeUnconnectedSites.insert(siteKey);
        const auto it = unconnectedSiteFirstSeenGF_.emplace(siteKey, currentGF).first;
        const unsigned unconnectedDuration = currentGF - it->second;

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            if(reconnectAttempts < maxReconnectAttemptsPerTick)
            {
                aii.SetFlag(flagPos);
                ++reconnectAttempts;
            }
            pauseNearbyForesters(sitePos);
            continue;
        }

        const noBase* flagObj = gwb.getNO(flagPos);
        const noFlag* siteFlag =
          (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;

        if(siteFlag && tryBridgeFlagComponent(siteFlag, 20u, 40u))
        {
            activeUnconnectedSites.erase(siteKey);
            unconnectedSiteFirstSeenGF_.erase(siteKey);
            continue;
        }

        // Verbindung blockiert (oft frisch gepflanzte Baeume) -> Foerster in der Naehe deaktivieren, bis gebaut wird
        pauseNearbyForesters(sitePos);

        if(unconnectedDuration >= 1200u)
        {
            aii.DestroyBuilding(sitePos);
            if(siteFlag && countFlagRoutes(siteFlag) <= 1)
                aii.DestroyFlag(siteFlag);

            unconnectedSiteFirstSeenGF_.erase(siteKey);
            activeUnconnectedSites.erase(siteKey);
            blockedSiteCooldown_[siteKey] = currentGF;
        }
    }

    // 3. Abgetrennte Militaergebaeude wieder mit dem HQ-Netz verbinden
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || reconnectAttempts >= maxReconnectAttemptsPerTick)
            break;

        const MapPoint flagPos = gwb.getNeighbour(mil->getPos(), Direction::SouthEast);
        if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
            continue;

        if(mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
            continue;

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            aii.SetFlag(flagPos);
            ++reconnectAttempts;
            continue;
        }

        const noBase* flagObj = gwb.getNO(flagPos);
        const noFlag* milFlag =
          (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;
        if(milFlag)
            tryBridgeFlagComponent(milFlag, 24u, 45u);
    }

    // 4. Abgetrennte Wirtschaftsgebaeude (z.B. nach feindlicher Gebaeudeeinnahme) ueber Umgehungswege neu anbinden
    for(const BuildingType bt : USUAL_BUILDING_TYPES)
    {
        if(reconnectAttempts >= maxReconnectAttemptsPerTick)
            break;

        for(const nobUsual* bld : aii.getBuildings(bt))
        {
            if(!bld || reconnectAttempts >= maxReconnectAttemptsPerTick)
                break;

            const MapPoint flagPos = gwb.getNeighbour(bld->getPos(), Direction::SouthEast);
            if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                continue;

            if(mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
                continue;

            if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
            {
                aii.SetFlag(flagPos);
                ++reconnectAttempts;
                continue;
            }

            const noBase* flagObj = gwb.getNO(flagPos);
            const noFlag* bldFlag =
              (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;
            if(bldFlag)
                tryBridgeFlagComponent(bldFlag, 24u, 45u);
        }
    }

    // 5. Gold-Bauplatz-Freiraeumung: Foerster pausieren, bis Muenzpraegerei und Ausbildungsburg fertig sind
    if(shouldPauseForestersForGoldInfra(currentGF))
    {
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
            pauseForester(forester);
    }

    // 6. Pausierte Foerster wieder aktivieren, sobald kein Pausengrund mehr vorliegt
    for(auto it = pausedForesters_.begin(); it != pausedForesters_.end();)
    {
        if(desiredPausedForesters.find(*it) != desiredPausedForesters.end())
        {
            ++it;
            continue;
        }

        const unsigned key = *it;
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
        {
            if(forester && encode(forester->getPos()) == key)
            {
                if(forester->isProductionDisabled())
                    aii.SetProductionEnabled(forester->getPos(), true);
                break;
            }
        }
        it = pausedForesters_.erase(it);
    }

    for(auto it = unconnectedSiteFirstSeenGF_.begin(); it != unconnectedSiteFirstSeenGF_.end();)
    {
        if(activeUnconnectedSites.find(it->first) == activeUnconnectedSites.end())
            it = unconnectedSiteFirstSeenGF_.erase(it);
        else
            ++it;
    }

    for(auto it = blockedSiteCooldown_.begin(); it != blockedSiteCooldown_.end();)
    {
        if((currentGF - it->second) >= BLOCKED_SITE_COOLDOWN_GF)
            it = blockedSiteCooldown_.erase(it);
        else
            ++it;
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

bool SmartFairAI::routePassesThrough(MapPoint startFlagPos, const std::vector<Direction>& route,
                                     MapPoint forbidden) const
{
    if(!forbidden.isValid())
        return false;

    MapPoint cur = startFlagPos;
    for(const Direction dir : route)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid())
            return true;
        if(cur == forbidden)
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
    if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
        return false;

    if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        if(!aii.SetFlag(flagPos))
            return false;
    }

    for(const noFlag* netFlag : collectMainNetworkFlags())
    {
        if(netFlag && netFlag->getPos() == flagPos)
            return true;
    }

    std::optional<RoadPathResult> best = findShortestRoadToNetwork(flagPos, 18u, true, buildingPos);
    if(!best.has_value() && allowFallback)
        best = findShortestRoadToNetwork(flagPos, 32u, false, buildingPos);

    if(!best.has_value() || best->route.empty())
        return false;

    return aii.BuildRoad(flagPos, false, best->route);
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck,
                                       MapPoint forbiddenPoint) const
{
    std::optional<RoadPathResult> bestResult;
    unsigned bestLength = std::numeric_limits<unsigned>::max();

    for(const noFlag* netFlag : collectMainNetworkFlags())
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

        if(routePassesThrough(startFlagPos, route, forbiddenPoint))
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

    // Kuerzlich mangels Wegverbindung abgerissene Baustellen nicht sofort am selben Ort neu setzen
    const unsigned key = static_cast<unsigned>(pos.y) * gwb.getWidth() + pos.x;
    const auto cdIt = blockedSiteCooldown_.find(key);
    if(cdIt != blockedSiteCooldown_.end() && (currentGF_ - cdIt->second) < BLOCKED_SITE_COOLDOWN_GF)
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

    // Katapulte im Abstand entlang der Front verteilen (Mindestabstand 10 Felder)
    if(aii.isBuildingNearby(BuildingType::Catapult, pos, 9))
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
        if(d <= 15u)
        {
            ++targetsInRange;
            if(enemy->getBuildingType() == BuildingType::Fortress)
                targetValueBonus += 25.0;
            else if(enemy->getBuildingType() == BuildingType::Watchtower)
                targetValueBonus += 15.0;
            else
                targetValueBonus += 8.0;
        }
    }

    bool ownStrongholdNearby = false;
    bool ownMilitaryNearby = false;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const unsigned d = gwb.calcDistance(pos, mil->getPos());
        if(d <= 10u)
        {
            ownMilitaryNearby = true;
            if(mil->getBuildingType() == BuildingType::Fortress || mil->getBuildingType() == BuildingType::Watchtower)
                ownStrongholdNearby = true;
        }
    }

    // Fall 1: Feindliches Militaergebaeude direkt in Schussreichweite (<= 15 Felder)
    if(targetsInRange > 0u)
    {
        double score = 85.0 - static_cast<double>(minEnemyDist) * 1.5 + static_cast<double>(targetsInRange - 1u) * 18.0
                       + targetValueBonus;
        if(ownStrongholdNearby)
            score += 12.0;
        return score;
    }

    // Fall 2: Praeventive Frontbefestigung entlang einer aktiven Feindgrenze
    if(!ownMilitaryNearby)
        return -1.0;

    const uint8_t myOwner = static_cast<uint8_t>(aii.getPlayerId() + 1u);
    unsigned minEnemyBorderDist = std::numeric_limits<unsigned>::max();
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 10))
    {
        const uint8_t owner = gwb.getNode(pt).owner;
        if(owner != 0u && owner != myOwner)
        {
            const unsigned d = gwb.calcDistance(pos, pt);
            if(d < minEnemyBorderDist)
                minEnemyBorderDist = d;
        }
    }

    if(minEnemyDist > 22u && minEnemyBorderDist > 10u)
        return -1.0;

    double score = 48.0;
    if(minEnemyDist <= 22u)
        score += static_cast<double>(23u - minEnemyDist) * 1.8;
    if(minEnemyBorderDist <= 10u)
        score += static_cast<double>(11u - minEnemyBorderDist) * 2.2;
    if(ownStrongholdNearby)
        score += 14.0;

    return score;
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

double SmartFairAI::evaluateDirectionalExpansionBonus(MapPoint pos) const
{
    const nobHQ* hq = aii.getHeadquarter();
    if(!hq)
        return 0.0;

    const MapPoint hqPos = hq->getPos();
    if(pos == hqPos)
        return 0.0;

    const double w = static_cast<double>(gwb.getWidth());
    const double h = static_cast<double>(gwb.getHeight());
    constexpr double PI = 3.14159265358979323846;

    auto getSector = [&](MapPoint pt) -> unsigned {
        double dx = static_cast<double>(static_cast<int>(pt.x) - static_cast<int>(hqPos.x));
        double dy = static_cast<double>(static_cast<int>(pt.y) - static_cast<int>(hqPos.y));
        if(dx > w * 0.5)
            dx -= w;
        else if(dx < -w * 0.5)
            dx += w;
        if(dy > h * 0.5)
            dy -= h;
        else if(dy < -h * 0.5)
            dy += h;

        double angle = std::atan2(dy, dx);
        if(angle < 0.0)
            angle += 2.0 * PI;
        const unsigned sector = static_cast<unsigned>(angle / (2.0 * PI / 8.0));
        return std::min(7u, sector);
    };

    std::array<unsigned, 8> sectorCounts = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && mil->getPos() != hqPos)
            ++sectorCounts[getSector(mil->getPos())];
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && isMilitaryBuildingType(site->getBuildingType()) && site->getPos() != hqPos)
            ++sectorCounts[getSector(site->getPos())];
    }

    const unsigned minCount = *std::min_element(sectorCounts.begin(), sectorCounts.end());
    const unsigned myCount = sectorCounts[getSector(pos)];

    if(myCount == 0u)
        return 60.0;
    if(myCount == minCount)
        return 30.0;
    if(myCount == minCount + 1u)
        return 10.0;

    return -12.0 * static_cast<double>(myCount - minCount);
}

double SmartFairAI::evaluateMilitarySite(MapPoint pos, BuildingType type, const EconomyState& eco,
                                         MilitaryRole role) const
{
    const bool frontline = isFrontlineBuilding(pos);

    // Ausbildungsburg: voellig unabhaengig von jeglichen Militaer-Abstandsregeln platzieren
    if(role == MilitaryRole::TrainingBackland || role == MilitaryRole::TrainingFallback)
    {
        if(role == MilitaryRole::TrainingBackland && frontline)
            return -1.0;

        const unsigned whDist = distanceToNearestStorehouse(pos);
        double score = frontline ? 90.0 : 120.0;
        if(whDist <= 16u)
            score += static_cast<double>(18u - whDist) * 2.5;
        else
            score -= std::min(30.0, static_cast<double>(whDist - 16u) * 1.5);

        if(aii.isBuildingNearby(BuildingType::Mint, pos, 14))
            score += 20.0;
        if(aii.isBuildingNearby(BuildingType::GoldMine, pos, 18))
            score += 10.0;

        return score;
    }

    const int borderVal = aii.calcResourceValue(pos, AIResource::Borderland);

    if(role == MilitaryRole::BorderStronghold && !frontline)
        return -1.0;

    if(!frontline && borderVal <= 0)
        return -1.0;

    // Typabhaengige Abstandsregeln (an der Front dichtere Burgen-Verteidigung erlaubt)
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const unsigned minDist = getMinMilitarySpacing(type, mil->getBuildingType(), frontline);
        if(gwb.calcDistance(pos, mil->getPos()) < minDist)
            return -1.0;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || !isMilitaryBuildingType(site->getBuildingType()))
            continue;
        const unsigned minDist = getMinMilitarySpacing(type, site->getBuildingType(), frontline);
        if(gwb.calcDistance(pos, site->getPos()) < minDist)
            return -1.0;
    }

    // Grenz-Festung gezielt an ungesicherten Frontabschnitten & gegenueber sichtbaren Feinden platzieren
    if(role == MilitaryRole::BorderStronghold)
    {
        auto countOwnFortressesNear = [&](MapPoint center, unsigned radius) {
            unsigned count = 0u;
            for(const nobMilitary* mil : aii.getMilitaryBuildings())
            {
                if(mil && mil->getBuildingType() == BuildingType::Fortress
                   && gwb.calcDistance(center, mil->getPos()) <= radius)
                    ++count;
            }
            for(const noBuildingSite* site : aii.getBuildingSites())
            {
                if(site && site->getBuildingType() == BuildingType::Fortress
                   && gwb.calcDistance(center, site->getPos()) <= radius)
                    ++count;
            }
            return count;
        };

        const std::vector<const nobMilitary*> enemies = findVisibleEnemyMilitaryBuildings();
        unsigned minEnemyDist = std::numeric_limits<unsigned>::max();
        unsigned minUncoveredEnemyDist = std::numeric_limits<unsigned>::max();

        for(const nobMilitary* enemy : enemies)
        {
            if(!enemy)
                continue;
            const unsigned d = gwb.calcDistance(pos, enemy->getPos());
            if(d < minEnemyDist)
                minEnemyDist = d;
            if(d <= 20u && countOwnFortressesNear(enemy->getPos(), 18u) < 2u && d < minUncoveredEnemyDist)
                minUncoveredEnemyDist = d;
        }

        bool coversUncoveredFront = (minUncoveredEnemyDist <= 20u);
        if(!coversUncoveredFront)
        {
            for(const nobMilitary* mil : aii.getMilitaryBuildings())
            {
                if(!mil || !isFrontlineBuilding(mil->getPos()))
                    continue;
                if(gwb.calcDistance(pos, mil->getPos()) <= 12u && countOwnFortressesNear(mil->getPos(), 10u) == 0u)
                {
                    coversUncoveredFront = true;
                    break;
                }
            }
        }

        if(!coversUncoveredFront)
            return -1.0;

        double score = static_cast<double>(std::max(0, borderVal)) * 0.6 + 50.0;
        if(type == BuildingType::Fortress)
            score += 60.0;
        else if(type == BuildingType::Watchtower)
            score += 30.0;

        if(minUncoveredEnemyDist <= 20u)
            score += static_cast<double>(22u - minUncoveredEnemyDist) * 3.0;
        if(minEnemyDist <= 22u)
            score += static_cast<double>(24u - minEnemyDist) * 1.5;

        return score;
    }

    const double mountainBonus = evaluateMountainExpansionBonus(pos, eco);
    if(role == MilitaryRole::MountainExpansion && mountainBonus <= 5.0)
        return -1.0;

    const double directionalBonus =
      (role == MilitaryRole::AllDirectionExpansion || role == MilitaryRole::Any)
        ? evaluateDirectionalExpansionBonus(pos)
        : 0.0;

    double score = static_cast<double>(std::max(0, borderVal)) * 0.95 + 15.0 + mountainBonus + directionalBonus;

    if(type == BuildingType::Fortress)
    {
        if(frontline)
            score += 55.0;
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

    // 0: Rang (10 = starke Soldaten zuerst -> Generaele & hohe Raenge bevorzugen)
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

    // ------------------------------------------------------------------------
    // A) Exklusive Goldsteuerung:
    //    Nur die Ausbildungsburg bekommt Gold - und das einfach IMMER!
    //    Alle anderen Militaergebaeude (auch neu gebaute) haben immer Goldsperre.
    // ------------------------------------------------------------------------
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const bool allowGold = (mil == trainingFort);
        if(mil->isGoldDisabled() == allowGold)
            aii.SetCoinsAllowed(mil, allowGold);
    }

    // ------------------------------------------------------------------------
    // B) Ausbildungsburg: durchgehend trainieren & fertige Generaele ausrotieren
    //    (auf kleinen Karten in Frontnaehe bleiben 3 Generaele zur Verteidigung)
    // ------------------------------------------------------------------------
    if(trainingFort && !trainingFort->isNewBuilt() && !trainingFort->isBeingCaptured())
    {
        const unsigned cap = trainingFort->getMaxTroopsCt();
        if(eco.hqNonGenerals > 0u)
        {
            const unsigned keepGenerals = isFrontlineBuilding(trainingFort->getPos()) ? std::min(3u, cap) : 0u;
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, keepGenerals});
        } else
        {
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, cap});
        }
    }

    // ------------------------------------------------------------------------
    // C) Uebrige Militaergebaeude:
    //    - Nutzlose Hinterland-Gebaeude abreissen
    //    - Alle anderen (Front zuerst, danach Hinterland) mit Generaelen bzw.
    //      den staerkstmoeglichen verfuegbaren Soldaten besetzen & aufwerten
    // ------------------------------------------------------------------------
    struct ManagedMilitary
    {
        const nobMilitary* mil;
        bool frontline;
        unsigned cap;
    };

    std::vector<ManagedMilitary> others;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil == trainingFort || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;

        const bool frontline = isFrontlineBuilding(mil->getPos());
        if(!frontline && mil->isUseless() && mil->isDemolitionAllowed()
           && mil->getBuildingType() != BuildingType::Fortress)
        {
            const noFlag* flag = mil->getFlag();
            aii.DestroyBuilding(mil);
            if(flag && countFlagRoutes(flag) <= 1)
                aii.DestroyFlag(flag);
            continue;
        }

        others.push_back({mil, frontline, mil->getMaxTroopsCt()});
    }

    std::stable_sort(others.begin(), others.end(), [](const ManagedMilitary& a, const ManagedMilitary& b) {
        if(a.frontline != b.frontline)
            return a.frontline > b.frontline;
        return a.cap > b.cap;
    });

    std::array<unsigned, 5> freeByRank = eco.hqByRank;
    unsigned swapsThisTick = 0u;
    constexpr unsigned maxSwapsPerTick = 4u;

    for(const ManagedMilitary& entry : others)
    {
        const nobMilitary* mil = entry.mil;
        const MapPoint pos = mil->getPos();
        const unsigned key = encode(pos);
        const unsigned cap = entry.cap;
        const bool frontline = entry.frontline;
        const unsigned targetCount = frontline ? std::max(1u, mil->calcRequiredNumTroops()) : 1u;
        const unsigned maxAllowedPerRank = frontline ? cap : 1u;

        std::array<unsigned, 5> byRank = {0u, 0u, 0u, 0u, 0u};
        unsigned totalTroops = 0u;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++byRank[rank];
            ++totalTroops;
        }

        if(totalTroops < targetCount)
        {
            // Unterbesetzt: fehlende Plaetze mit den staerksten verfuegbaren freien Soldaten auffuellen
            unsigned remainingNeed = targetCount - totalTroops;
            unsigned minRankToAllow = 4u;
            for(int r = 4; r >= 0; --r)
            {
                const unsigned ur = static_cast<unsigned>(r);
                minRankToAllow = ur;
                const unsigned take = std::min(freeByRank[ur], remainingNeed);
                freeByRank[ur] -= take;
                remainingNeed -= take;
                if(remainingNeed == 0u)
                    break;
            }
            if(remainingNeed > 0u)
                minRankToAllow = 0u;

            std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
            for(unsigned r = 0u; r < 5u; ++r)
                limits[r] = (r >= minRankToAllow) ? maxAllowedPerRank : byRank[r];

            setBuildingTroopLimits(mil, limits);
            continue;
        }

        if(totalTroops > targetCount)
        {
            // Hinterland-Gebaeude mit > 1 Soldaten auf 1 moeglichst starken Soldaten reduzieren
            unsigned topPresent = 0u;
            for(int r = 4; r >= 0; --r)
            {
                if(byRank[static_cast<unsigned>(r)] > 0u)
                {
                    topPresent = static_cast<unsigned>(r);
                    break;
                }
            }

            unsigned bestStrongerFree = 5u;
            for(int r = 4; r > static_cast<int>(topPresent); --r)
            {
                if(freeByRank[static_cast<unsigned>(r)] > 0u)
                {
                    bestStrongerFree = static_cast<unsigned>(r);
                    break;
                }
            }

            std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
            if(bestStrongerFree < 5u)
            {
                --freeByRank[bestStrongerFree];
                for(unsigned r = topPresent + 1u; r < 5u; ++r)
                    limits[r] = 1u;
            } else
            {
                for(unsigned r = topPresent; r < 5u; ++r)
                    limits[r] = 1u;
            }

            setBuildingTroopLimits(mil, limits);
            continue;
        }

        // Zielstaerke erreicht -> pruefen, ob schwaechere Soldaten gegen staerkere freie Soldaten getauscht werden
        unsigned weakestPresent = 4u;
        for(unsigned r = 0u; r < 5u; ++r)
        {
            if(byRank[r] > 0u)
            {
                weakestPresent = r;
                break;
            }
        }

        unsigned strongerAvailable = 0u;
        for(unsigned r = weakestPresent + 1u; r < 5u; ++r)
            strongerAvailable += freeByRank[r];

        if(weakestPresent < 4u && strongerAvailable > 0u && swapsThisTick < maxSwapsPerTick)
        {
            const auto cdIt = frontRotationCooldown_.find(key);
            const bool offCooldown = (cdIt == frontRotationCooldown_.end() || (currentGF - cdIt->second) >= 150u);

            if(offCooldown)
            {
                const unsigned maxStep = frontline ? std::min(2u, (totalTroops > 1u ? totalTroops - 1u : 1u)) : 1u;
                const unsigned swapCount = std::min(strongerAvailable, std::min(byRank[weakestPresent], maxStep));

                unsigned toConsume = swapCount;
                for(int r = 4; r > static_cast<int>(weakestPresent) && toConsume > 0u; --r)
                {
                    const unsigned ur = static_cast<unsigned>(r);
                    const unsigned used = std::min(freeByRank[ur], toConsume);
                    freeByRank[ur] -= used;
                    toConsume -= used;
                }

                std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
                limits[weakestPresent] = byRank[weakestPresent] - swapCount;
                for(unsigned r = weakestPresent + 1u; r < 5u; ++r)
                    limits[r] = maxAllowedPerRank;

                setBuildingTroopLimits(mil, limits);
                frontRotationCooldown_[key] = currentGF;
                ++swapsThisTick;
                continue;
            }
        }

        // Kein Tausch noetig: Raenge so einstellen, dass bei Verlusten sofort der staerkste verfuegbare Rang nachrueckt
        unsigned fallbackMinRank = 0u;
        for(int r = static_cast<int>(weakestPresent); r >= 0; --r)
        {
            const unsigned ur = static_cast<unsigned>(r);
            unsigned freeAtOrAbove = 0u;
            for(unsigned k = ur; k < 5u; ++k)
                freeAtOrAbove += freeByRank[k];

            if(freeAtOrAbove > 0u)
            {
                fallbackMinRank = ur;
                break;
            }
        }

        std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
        for(unsigned r = 0u; r < 5u; ++r)
            limits[r] = (r >= fallbackMinRank) ? maxAllowedPerRank : byRank[r];

        setBuildingTroopLimits(mil, limits);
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
    for(const noFlag* flag : collectMainNetworkFlags())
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
        if(enemyMil && gwb.calcDistance(pos, enemyMil->getPos()) <= 22u)
            return true;
    }

    const uint8_t myOwner = static_cast<uint8_t>(aii.getPlayerId() + 1u);
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 9))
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
constexpr unsigned MAX_CATAPULTS = 5u;
constexpr unsigned CATAPULT_STOP_STONES = 10u;
constexpr unsigned CATAPULT_RESUME_STONES = 16u;
constexpr unsigned EXPANSION_INTERVAL_EARLY_GF = 450u;
constexpr unsigned EXPANSION_INTERVAL_LATE_GF = 750u;
constexpr unsigned BLOCKED_SITE_COOLDOWN_GF = 2500u;

constexpr BuildingType USUAL_BUILDING_TYPES[] = {
  BuildingType::Woodcutter,  BuildingType::Sawmill,       BuildingType::Forester,     BuildingType::Quarry,
  BuildingType::Fishery,     BuildingType::Hunter,        BuildingType::Farm,         BuildingType::Well,
  BuildingType::Mill,        BuildingType::Bakery,        BuildingType::PigFarm,      BuildingType::Slaughterhouse,
  BuildingType::Brewery,     BuildingType::CoalMine,      BuildingType::IronMine,     BuildingType::GraniteMine,
  BuildingType::GoldMine,    BuildingType::Ironsmelter,   BuildingType::Metalworks,   BuildingType::Armory,
  BuildingType::Mint,        BuildingType::Catapult};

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

/// Typabhaengiger Mindestabstand zwischen zwei Militaergebaeuden (an der Front dichtere Burgen-Linien erlaubt)
unsigned getMinMilitarySpacing(BuildingType newType, BuildingType existingType, bool frontline)
{
    if(frontline)
    {
        if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
            return 9u;
        if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
           || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress))
            return 8u;
        if(newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower)
            return 8u;
        if(newType == BuildingType::Fortress || existingType == BuildingType::Fortress
           || newType == BuildingType::Watchtower || existingType == BuildingType::Watchtower)
            return 4u;
        return 5u;
    }

    if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
        return 14u;
    if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
       || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress))
        return 11u;
    if(newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower)
        return 10u;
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

/// Sammelt alle Fahnen, die ueber Strassen von den gegebenen Startfahnen aus erreichbar sind
std::vector<const noFlag*> collectFlagsFromSeeds(const AIInterface& aii, const std::vector<const noFlag*>& seeds)
{
    std::vector<const noFlag*> flags;
    std::unordered_set<const noRoadNode*> visited;
    std::vector<const noRoadNode*> open;

    for(const noFlag* flag : seeds)
    {
        if(flag && aii.isOwnTerritory(flag->getPos()) && visited.insert(flag).second)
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
                if(other && aii.isOwnTerritory(other->getPos()) && visited.insert(other).second)
                    open.push_back(other);
            }
        }
    }
    return flags;
}

/// Sammelt alle Fahnen, die ueber Strassen mit einem Lager/HQ verbunden sind
std::vector<const noFlag*> collectFlags(const AIInterface& aii)
{
    std::vector<const noFlag*> seeds;
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh && wh->getFlag())
            seeds.push_back(wh->getFlag());
    }
    return collectFlagsFromSeeds(aii, seeds);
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
    currentGF_ = gf;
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
        manageCatapults(eco);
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

    // Freie (nicht in Militaergebaeuden stationierte) Soldaten je Rang 0..4 berechnen
    std::array<unsigned, 5> stationedByRank = {0u, 0u, 0u, 0u, 0u};
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++stationedByRank[rank];
        }
    }

    const std::array<unsigned, 5> totalByRank = {inv.people[Job::Private],
                                                 inv.people[Job::PrivateFirstClass],
                                                 inv.people[Job::Sergeant],
                                                 inv.people[Job::Officer],
                                                 inv.people[Job::General]};

    for(unsigned r = 0u; r < 5u; ++r)
        eco.hqByRank[r] = (totalByRank[r] > stationedByRank[r]) ? (totalByRank[r] - stationedByRank[r]) : 0u;

    eco.hqPrivates = eco.hqByRank[0];
    eco.hqNonGenerals = eco.hqByRank[0] + eco.hqByRank[1] + eco.hqByRank[2] + eco.hqByRank[3];
    eco.hqGenerals = eco.hqByRank[4];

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
            case BuildingType::Guardhouse:
                ++eco.militaryBuildings;
                ++eco.activeMilitaryExpansionSites;
                break;
            default: break;
        }
    }

    // Echter Werkzeugmangel: nur ausloesen, wenn ein benoetigtes Werkzeug wirklich 0 ist UND ein Gebaeude/Bedarf
    // mangels passender Fachkraft nicht mehr besetzt werden kann
    const unsigned totalMines = eco.getTotalMines();
    const bool missingPickAxe =
      (inv.goods[GoodType::PickAxe] == 0u)
      && (inv.people[Job::Miner] < totalMines || inv.people[Job::Stonemason] < eco.quarries);
    const bool missingAxe = (inv.goods[GoodType::Axe] == 0u) && (inv.people[Job::Woodcutter] < eco.woodcutters);
    const bool missingSaw = (inv.goods[GoodType::Saw] == 0u) && (inv.people[Job::Carpenter] < eco.sawmills);
    const bool missingShovel = (inv.goods[GoodType::Shovel] == 0u) && (inv.people[Job::Forester] < eco.foresters);
    const bool missingScythe = (inv.goods[GoodType::Scythe] == 0u) && (inv.people[Job::Farmer] < eco.farms);
    const bool missingRod = (inv.goods[GoodType::RodAndLine] == 0u) && (inv.people[Job::Fisher] < eco.fisheries);
    const bool missingBow = (inv.goods[GoodType::Bow] == 0u) && (inv.people[Job::Hunter] < eco.hunters);
    const bool missingRollingpin =
      (inv.goods[GoodType::Rollingpin] == 0u) && (inv.people[Job::Baker] < eco.bakeries);
    const bool missingCleaver =
      (inv.goods[GoodType::Cleaver] == 0u) && (inv.people[Job::Butcher] < eco.slaughterhouses);
    const bool missingCrucible =
      (inv.goods[GoodType::Crucible] == 0u)
      && (inv.people[Job::IronFounder] < eco.ironSmelters || inv.people[Job::Minter] < eco.mints);
    const bool missingTongs = (inv.goods[GoodType::Tongs] == 0u) && (inv.people[Job::Armorer] < eco.armories);
    const bool missingHammer =
      (inv.goods[GoodType::Hammer] == 0u)
      && ((eco.activeConstructionSites > 0u && inv.people[Job::Builder] == 0u)
          || (inv.people[Job::Geologist] == 0u && hasAnyOwnedMineSpot()));

    eco.toolShortage = missingPickAxe || missingAxe || missingSaw || missingShovel || missingScythe || missingRod
                       || missingBow || missingRollingpin || missingCleaver || missingCrucible || missingTongs
                       || missingHammer;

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

    // Erste Grenzerweiterung zuegig in alle Richtungen (mit Berg-Bevorzugung)
    if(eco.militaryBuildings < 3 && eco.activeMilitaryExpansionSites == 0u)
    {
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
    }

    // Stufe 2: Frueher Gold-Fokus, Ausbildungsburg, Front-Burgen & Front-Katapulte
    const bool goldDiscovered =
      (eco.goldMines >= 1 || eco.gold >= 1 || eco.coins >= 1 || hasDiscoveredResourceForMine(BuildingType::GoldMine));

    if(eco.getTotalMines() < MAX_TOTAL_MINES && eco.goldMines < 1 && canPlace(BuildingType::GoldMine))
        return BuildRequest{BuildingType::GoldMine};

    // Ausbildungsburg im Hinterland sobald Gold entdeckt wurde (auf kleinen Karten Fallback auf Front-Burg)
    if(goldDiscovered && countBacklandFortresses() == 0 && eco.boards >= 8 && eco.stones >= 10)
    {
        if(hasValidBacklandFortressSite(eco))
            return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBackland};
        if(eco.fortresses == 0 && hasValidBorderStrongholdSite(BuildingType::Fortress, eco))
            return BuildRequest{BuildingType::Fortress, MilitaryRole::BorderStronghold};
    }

    if(eco.mints < 1 && (eco.goldMines >= 1 || eco.gold >= 1) && canPlace(BuildingType::Mint))
        return BuildRequest{BuildingType::Mint};

    // Grenz-Burgen bei Feindsichtung konsequent und frueh hochziehen (Wachturm nur als Not-Fallback)
    if(eco.boards >= 6 && eco.stones >= 8 && needsBorderFortress()
       && hasValidBorderStrongholdSite(BuildingType::Fortress, eco))
    {
        return BuildRequest{BuildingType::Fortress, MilitaryRole::BorderStronghold};
    }
    if(eco.boards >= 4 && eco.stones >= 6 && needsBorderWatchtower()
       && hasValidBorderStrongholdSite(BuildingType::Watchtower, eco))
    {
        return BuildRequest{BuildingType::Watchtower, MilitaryRole::BorderStronghold};
    }

    // Katapulte an der Grenze (aktiv auf Feindgebaeude & als Befestigung im Abstand) mit Stein-Absicherung
    if(eco.catapults < MAX_CATAPULTS && eco.boards >= 6 && eco.stones >= 12
       && (eco.quarries >= 1 || eco.graniteMines >= 1 || eco.stones >= 20) && aii.canBuildCatapult()
       && canPlace(BuildingType::Catapult))
    {
        return BuildRequest{BuildingType::Catapult};
    }

    // Periodischer Expansions-Puls in alle Richtungen (verhindert Steckenbleiben in einem Gebiet)
    if(needsPeriodicExpansion(eco))
    {
        if(eco.stones >= 6 && eco.boards >= 6 && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
    }

    // Stufe 3: Schnelle Protein-Nahrung (2 Fischerhuetten + 1 Jaeger, falls moeglich)
    if(eco.fisheries < 2 && canPlace(BuildingType::Fishery))
        return BuildRequest{BuildingType::Fishery};
    if(eco.hunters < 1 && canPlace(BuildingType::Hunter))
        return BuildRequest{BuildingType::Hunter};

    // Fruehe Berg-Expansion: falls noch kein Berg im eigenen Gebiet liegt, zielstrebig zum Berg vorbauen
    if(!hasAnyOwnedMineSpot() && !getUnclaimedMountainPoints().empty() && eco.militaryBuildings < 7
       && eco.activeMilitaryExpansionSites == 0u)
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

    // Schlosserei ausschliesslich bei echtem Werkzeugmangel bauen (kein passendes Werkzeug im Bestand & Bedarf offen)
    if(eco.metalworks < 1 && eco.toolShortage && (eco.ironSmelters >= 1 || eco.iron >= 1) && eco.boards >= 6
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

    // Standard-Expansion: gleichmaessig in alle offenen Richtungen (mit Berg-Bonus)
    if(eco.stones >= 6 && eco.boards >= 6 && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
        return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
    if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
        return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};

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
    unsigned maxParallelSites = (eco.boards > 15 && eco.stones > 12) ? 4u : 2u;
    if(maxParallelSites < 3u
       && ((eco.boards >= 8 && eco.stones >= 10 && needsBorderFortress())
           || (eco.boards >= 6 && needsPeriodicExpansion(eco))))
    {
        maxParallelSites = 3u;
    }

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
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const std::vector<const noFlag*> mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    for(const noFlag* flag : mainFlags)
    {
        if(flag)
            mainFlagKeys.insert(encode(flag->getPos()));
    }

    auto findBestReachableSpot = [&](BuildingType bType, MilitaryRole role) -> MapPoint {
        std::vector<std::pair<double, MapPoint>> scored;
        for(const MapPoint pt : candidates)
        {
            const BuildingQuality bq = aii.getBuildingQuality(pt);
            if(!canFitBuildingOnBQ(bType, bq))
                continue;

            const double score = scoreBuildingSite(pt, bType, eco, role);
            if(score > 0.0)
                scored.emplace_back(score, pt);
        }

        if(scored.empty())
            return MapPoint::invalid();

        const size_t checkLimit = std::min<size_t>(scored.size(), 15u);
        std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(checkLimit), scored.end(),
                          [](const auto& a, const auto& b) { return a.first > b.first; });

        for(size_t i = 0u; i < checkLimit; ++i)
        {
            const MapPoint pt = scored[i].second;
            const MapPoint flagPos = gwb.getNeighbour(pt, Direction::SouthEast);
            if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                continue;

            if(mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
                return pt;

            if(findShortestRoadToNetwork(flagPos, 24u, false, pt).has_value())
                return pt;
        }

        return MapPoint::invalid();
    };

    MapPoint bestSpot = findBestReachableSpot(targetType, targetRole);

    if(!bestSpot.isValid() && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse)
    {
        targetType = BuildingType::Barracks;
        targetRole = MilitaryRole::AllDirectionExpansion;
        if(aii.canBuildBuildingtype(targetType))
            bestSpot = findBestReachableSpot(targetType, targetRole);
    }

    if(bestSpot.isValid())
    {
        aii.SetBuildingSite(bestSpot, targetType);
        connectBuildingToRoadNetwork(bestSpot);
        if(isMilitaryBuildingType(targetType))
            lastMilitaryBuildGF_ = currentGF_;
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

bool SmartFairAI::needsPeriodicExpansion(const EconomyState& eco) const
{
    if(eco.woodcutters < 1 || eco.sawmills < 1 || eco.quarries < 1)
        return false;
    if(eco.activeMilitaryExpansionSites > 0u)
        return false;
    if((eco.hqNonGenerals + eco.hqGenerals) == 0u)
        return false;

    const unsigned interval = (eco.militaryBuildings < 6u) ? EXPANSION_INTERVAL_EARLY_GF : EXPANSION_INTERVAL_LATE_GF;
    return currentGF_ >= lastMilitaryBuildGF_ && (currentGF_ - lastMilitaryBuildGF_) >= interval;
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
    auto countOwnFortressesNear = [&](MapPoint center, unsigned radius) {
        unsigned count = 0u;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && mil->getBuildingType() == BuildingType::Fortress
               && gwb.calcDistance(center, mil->getPos()) <= radius)
                ++count;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Fortress
               && gwb.calcDistance(center, site->getPos()) <= radius)
                ++count;
        }
        return count;
    };

    // 1. Jedes eigene Front-Militaergebaeude braucht mindestens eine eigene Burg im 10-Felder-Umkreis
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        if(countOwnFortressesNear(pos, 10u) == 0u)
            return true;
    }

    // 2. Bei Feindsichtung: pro sichtbarem Feindabschnitt mindestens 2 eigene Burgen im 18-Felder-Umkreis anstreben
    for(const nobMilitary* enemy : findVisibleEnemyMilitaryBuildings())
    {
        if(!enemy)
            continue;
        const MapPoint ePos = enemy->getPos();

        bool ownFrontNearby = false;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && gwb.calcDistance(ePos, mil->getPos()) <= 22u)
            {
                ownFrontNearby = true;
                break;
            }
        }
        if(ownFrontNearby && countOwnFortressesNear(ePos, 18u) < 2u)
            return true;
    }

    return false;
}

bool SmartFairAI::needsBorderWatchtower() const
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        bool hasStrongholdNearby = false;
        for(const nobMilitary* otherMil : aii.getMilitaryBuildings())
        {
            if(!otherMil)
                continue;
            const BuildingType bt = otherMil->getBuildingType();
            if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
               && gwb.calcDistance(pos, otherMil->getPos()) <= 10u)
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
               && gwb.calcDistance(pos, site->getPos()) <= 10u)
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
    const nobMilitary* bestBackland = nullptr;
    unsigned bestBacklandDist = std::numeric_limits<unsigned>::max();

    const nobMilitary* bestFallback = nullptr;
    unsigned bestFallbackDist = std::numeric_limits<unsigned>::max();

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
            continue;

        const unsigned dist = distanceToNearestStorehouse(mil->getPos());
        if(!isFrontlineBuilding(mil->getPos()))
        {
            if(dist < bestBacklandDist)
            {
                bestBacklandDist = dist;
                bestBackland = mil;
            }
        } else if(dist < bestFallbackDist)
        {
            bestFallbackDist = dist;
            bestFallback = mil;
        }
    }

    return bestBackland ? bestBackland : bestFallback;
}

// ============================================================================
// 3. GEOLOGEN, MINEN-/STEINBRUCH-/KATAPULT-STEUERUNG & LAGER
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

    // 3. Veraltete Hinterland-Katapulte erst abbauen, wenn kein Frontgebiet und kein Feind mehr in der Naehe liegt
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
        if(inserted || age < 400u)
            continue;

        if(isFrontlineBuilding(pos))
            continue;

        bool hasEnemyNearby = false;
        for(const nobMilitary* enemy : enemies)
        {
            if(enemy && gwb.calcDistance(pos, enemy->getPos()) <= 18u)
            {
                hasEnemyNearby = true;
                break;
            }
        }

        if(!hasEnemyNearby)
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

void SmartFairAI::manageCatapults(const EconomyState& eco)
{
    // Stein-Schutzschaltung mit Hysterese: unter 10 Steinen pausieren, ab 16 Steinen wieder freigeben
    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(!catapult)
            continue;

        if(eco.stones < CATAPULT_STOP_STONES)
        {
            if(!catapult->isProductionDisabled())
                aii.SetProductionEnabled(catapult->getPos(), false);
        } else if(eco.stones >= CATAPULT_RESUME_STONES)
        {
            if(catapult->isProductionDisabled())
                aii.SetProductionEnabled(catapult->getPos(), true);
        }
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
// 4. FAHNEN-SPLITTING, BAUERNHOF-SCHUTZ & STRASSENNETZ-ANBINDUNG / REPARATUR
// ============================================================================

std::vector<const noFlag*> SmartFairAI::collectMainNetworkFlags() const
{
    if(const nobHQ* hq = aii.getHeadquarter())
    {
        if(const noFlag* hqFlag = hq->getFlag())
            return collectFlagsFromSeeds(aii, {hqFlag});
    }
    return collectFlags(aii);
}

bool SmartFairAI::connectFlagComponentToNetwork(const std::vector<const noFlag*>& islandFlags,
                                                const std::vector<const noFlag*>& mainFlags, unsigned maxLength,
                                                bool strictFarmCheck)
{
    if(islandFlags.empty() || mainFlags.empty())
        return false;

    struct FlagPair
    {
        unsigned approxDist;
        MapPoint startPos;
        MapPoint endPos;
    };

    std::vector<FlagPair> pairs;
    for(const noFlag* iFlag : islandFlags)
    {
        if(!iFlag || !aii.isOwnTerritory(iFlag->getPos()))
            continue;
        const MapPoint iPos = iFlag->getPos();

        for(const noFlag* mFlag : mainFlags)
        {
            if(!mFlag || !aii.isOwnTerritory(mFlag->getPos()))
                continue;
            const MapPoint mPos = mFlag->getPos();
            if(iPos == mPos)
                return true;

            const unsigned dist = gwb.calcDistance(iPos, mPos);
            if(dist > 0u && dist <= maxLength)
                pairs.push_back({dist, iPos, mPos});
        }
    }

    if(pairs.empty())
        return false;

    const size_t checkLimit = std::min<size_t>(pairs.size(), 16u);
    std::partial_sort(pairs.begin(), pairs.begin() + static_cast<std::ptrdiff_t>(checkLimit), pairs.end(),
                      [](const FlagPair& a, const FlagPair& b) { return a.approxDist < b.approxDist; });

    MapPoint bestStart = MapPoint::invalid();
    std::vector<Direction> bestRoute;
    unsigned bestLength = std::numeric_limits<unsigned>::max();

    for(size_t i = 0u; i < checkLimit; ++i)
    {
        if(pairs[i].approxDist >= bestLength)
            break;

        std::vector<Direction> route;
        unsigned length = 0u;
        if(!aii.findFreePathForNewRoad(pairs[i].startPos, pairs[i].endPos, &route, &length))
            continue;
        if(route.empty() || length > maxLength || length >= bestLength)
            continue;
        if(strictFarmCheck && !isRoadPathSafeForFarms(pairs[i].startPos, pairs[i].endPos, route))
            continue;

        bestLength = length;
        bestStart = pairs[i].startPos;
        bestRoute = std::move(route);
    }

    if(!bestStart.isValid() || bestRoute.empty())
        return false;

    return aii.BuildRoad(bestStart, false, bestRoute);
}

void SmartFairAI::ensureBuildingSitesConnected(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    std::vector<const noFlag*> mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    for(const noFlag* flag : mainFlags)
    {
        if(flag)
            mainFlagKeys.insert(encode(flag->getPos()));
    }

    std::unordered_set<unsigned> processedDisconnectedFlags;
    std::unordered_set<unsigned> activeUnconnectedSites;
    std::unordered_set<unsigned> desiredPausedForesters;

    unsigned reconnectAttempts = 0u;
    constexpr unsigned maxReconnectAttemptsPerTick = 6u;

    auto tryBridgeFlagComponent = [&](const noFlag* flag, unsigned strictMaxLen, unsigned fallbackMaxLen) -> bool {
        if(!flag || !aii.isOwnTerritory(flag->getPos()))
            return false;

        const unsigned fKey = encode(flag->getPos());
        if(mainFlagKeys.find(fKey) != mainFlagKeys.end())
            return true;
        if(processedDisconnectedFlags.find(fKey) != processedDisconnectedFlags.end())
            return false;
        if(reconnectAttempts >= maxReconnectAttemptsPerTick)
            return false;

        const std::vector<const noFlag*> islandFlags = collectFlagsFromSeeds(aii, {flag});
        for(const noFlag* iFlag : islandFlags)
        {
            if(iFlag)
                processedDisconnectedFlags.insert(encode(iFlag->getPos()));
        }

        ++reconnectAttempts;
        bool bridged = connectFlagComponentToNetwork(islandFlags, mainFlags, strictMaxLen, true);
        if(!bridged)
            bridged = connectFlagComponentToNetwork(islandFlags, mainFlags, fallbackMaxLen, false);

        if(bridged)
        {
            for(const noFlag* iFlag : islandFlags)
            {
                if(iFlag && mainFlagKeys.insert(encode(iFlag->getPos())).second)
                    mainFlags.push_back(iFlag);
            }
            return true;
        }
        return false;
    };

    auto pauseNearbyForesters = [&](MapPoint pos) {
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
        {
            if(!forester)
                continue;
            const MapPoint fPos = forester->getPos();
            if(gwb.calcDistance(pos, fPos) <= 11u)
            {
                const unsigned fKey = encode(fPos);
                desiredPausedForesters.insert(fKey);
                pausedForesters_.insert(fKey);
                if(!forester->isProductionDisabled())
                    aii.SetProductionEnabled(fPos, false);
            }
        }
    };

    // 1. Abgetrennte Zwischenlager wieder an das HQ-Hauptnetz anbinden (z.B. nach Gebietsverlust)
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || !wh->getFlag())
            continue;
        const unsigned flagKey = encode(wh->getFlag()->getPos());
        if(mainFlagKeys.find(flagKey) == mainFlagKeys.end())
            tryBridgeFlagComponent(wh->getFlag(), 24u, 45u);
    }

    // 2. Unverbundene Baustellen pruefen, ggf. nahe Foerster pausieren und nur nach langer Blockade abreissen
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;

        const MapPoint sitePos = site->getPos();
        const MapPoint flagPos = gwb.getNeighbour(sitePos, Direction::SouthEast);
        if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
            continue;

        const unsigned flagKey = encode(flagPos);
        if(mainFlagKeys.find(flagKey) != mainFlagKeys.end())
            continue;

        const unsigned siteKey = encode(sitePos);
        activeUnconnectedSites.insert(siteKey);
        const auto it = unconnectedSiteFirstSeenGF_.emplace(siteKey, currentGF).first;
        const unsigned unconnectedDuration = currentGF - it->second;

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            if(reconnectAttempts < maxReconnectAttemptsPerTick)
            {
                aii.SetFlag(flagPos);
                ++reconnectAttempts;
            }
            pauseNearbyForesters(sitePos);
            continue;
        }

        const noBase* flagObj = gwb.getNO(flagPos);
        const noFlag* siteFlag =
          (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;

        if(siteFlag && tryBridgeFlagComponent(siteFlag, 20u, 40u))
        {
            activeUnconnectedSites.erase(siteKey);
            unconnectedSiteFirstSeenGF_.erase(siteKey);
            continue;
        }

        // Verbindung blockiert (oft frisch gepflanzte Baeume) -> Foerster in der Naehe deaktivieren, bis gebaut wird
        pauseNearbyForesters(sitePos);

        if(unconnectedDuration >= 1200u)
        {
            aii.DestroyBuilding(sitePos);
            if(siteFlag && countFlagRoutes(siteFlag) <= 1)
                aii.DestroyFlag(siteFlag);

            unconnectedSiteFirstSeenGF_.erase(siteKey);
            activeUnconnectedSites.erase(siteKey);
            blockedSiteCooldown_[siteKey] = currentGF;
        }
    }

    // 3. Abgetrennte Militaergebaeude wieder mit dem HQ-Netz verbinden
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || reconnectAttempts >= maxReconnectAttemptsPerTick)
            break;

        const MapPoint flagPos = gwb.getNeighbour(mil->getPos(), Direction::SouthEast);
        if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
            continue;

        if(mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
            continue;

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            aii.SetFlag(flagPos);
            ++reconnectAttempts;
            continue;
        }

        const noBase* flagObj = gwb.getNO(flagPos);
        const noFlag* milFlag =
          (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;
        if(milFlag)
            tryBridgeFlagComponent(milFlag, 24u, 45u);
    }

    // 4. Abgetrennte Wirtschaftsgebaeude (z.B. nach feindlicher Gebaeudeeinnahme) ueber Umgehungswege neu anbinden
    for(const BuildingType bt : USUAL_BUILDING_TYPES)
    {
        if(reconnectAttempts >= maxReconnectAttemptsPerTick)
            break;

        for(const nobUsual* bld : aii.getBuildings(bt))
        {
            if(!bld || reconnectAttempts >= maxReconnectAttemptsPerTick)
                break;

            const MapPoint flagPos = gwb.getNeighbour(bld->getPos(), Direction::SouthEast);
            if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                continue;

            if(mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
                continue;

            if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
            {
                aii.SetFlag(flagPos);
                ++reconnectAttempts;
                continue;
            }

            const noBase* flagObj = gwb.getNO(flagPos);
            const noFlag* bldFlag =
              (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;
            if(bldFlag)
                tryBridgeFlagComponent(bldFlag, 24u, 45u);
        }
    }

    // 5. Pausierte Foerster wieder aktivieren, sobald keine blockierte Baustelle mehr in ihrer Naehe liegt
    for(auto it = pausedForesters_.begin(); it != pausedForesters_.end();)
    {
        if(desiredPausedForesters.find(*it) != desiredPausedForesters.end())
        {
            ++it;
            continue;
        }

        const unsigned key = *it;
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
        {
            if(forester && encode(forester->getPos()) == key)
            {
                if(forester->isProductionDisabled())
                    aii.SetProductionEnabled(forester->getPos(), true);
                break;
            }
        }
        it = pausedForesters_.erase(it);
    }

    for(auto it = unconnectedSiteFirstSeenGF_.begin(); it != unconnectedSiteFirstSeenGF_.end();)
    {
        if(activeUnconnectedSites.find(it->first) == activeUnconnectedSites.end())
            it = unconnectedSiteFirstSeenGF_.erase(it);
        else
            ++it;
    }

    for(auto it = blockedSiteCooldown_.begin(); it != blockedSiteCooldown_.end();)
    {
        if((currentGF - it->second) >= BLOCKED_SITE_COOLDOWN_GF)
            it = blockedSiteCooldown_.erase(it);
        else
            ++it;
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

bool SmartFairAI::routePassesThrough(MapPoint startFlagPos, const std::vector<Direction>& route,
                                     MapPoint forbidden) const
{
    if(!forbidden.isValid())
        return false;

    MapPoint cur = startFlagPos;
    for(const Direction dir : route)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid())
            return true;
        if(cur == forbidden)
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
    if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
        return false;

    if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        if(!aii.SetFlag(flagPos))
            return false;
    }

    for(const noFlag* netFlag : collectMainNetworkFlags())
    {
        if(netFlag && netFlag->getPos() == flagPos)
            return true;
    }

    std::optional<RoadPathResult> best = findShortestRoadToNetwork(flagPos, 18u, true, buildingPos);
    if(!best.has_value() && allowFallback)
        best = findShortestRoadToNetwork(flagPos, 32u, false, buildingPos);

    if(!best.has_value() || best->route.empty())
        return false;

    return aii.BuildRoad(flagPos, false, best->route);
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck,
                                       MapPoint forbiddenPoint) const
{
    std::optional<RoadPathResult> bestResult;
    unsigned bestLength = std::numeric_limits<unsigned>::max();

    for(const noFlag* netFlag : collectMainNetworkFlags())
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

        if(routePassesThrough(startFlagPos, route, forbiddenPoint))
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

    // Kuerzlich mangels Wegverbindung abgerissene Baustellen nicht sofort am selben Ort neu setzen
    const unsigned key = static_cast<unsigned>(pos.y) * gwb.getWidth() + pos.x;
    const auto cdIt = blockedSiteCooldown_.find(key);
    if(cdIt != blockedSiteCooldown_.end() && (currentGF_ - cdIt->second) < BLOCKED_SITE_COOLDOWN_GF)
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

    // Katapulte im Abstand entlang der Front verteilen (Mindestabstand 10 Felder)
    if(aii.isBuildingNearby(BuildingType::Catapult, pos, 9))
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
        if(d <= 15u)
        {
            ++targetsInRange;
            if(enemy->getBuildingType() == BuildingType::Fortress)
                targetValueBonus += 25.0;
            else if(enemy->getBuildingType() == BuildingType::Watchtower)
                targetValueBonus += 15.0;
            else
                targetValueBonus += 8.0;
        }
    }

    bool ownStrongholdNearby = false;
    bool ownMilitaryNearby = false;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const unsigned d = gwb.calcDistance(pos, mil->getPos());
        if(d <= 10u)
        {
            ownMilitaryNearby = true;
            if(mil->getBuildingType() == BuildingType::Fortress || mil->getBuildingType() == BuildingType::Watchtower)
                ownStrongholdNearby = true;
        }
    }

    // Fall 1: Feindliches Militaergebaeude direkt in Schussreichweite (<= 15 Felder)
    if(targetsInRange > 0u)
    {
        double score = 85.0 - static_cast<double>(minEnemyDist) * 1.5 + static_cast<double>(targetsInRange - 1u) * 18.0
                       + targetValueBonus;
        if(ownStrongholdNearby)
            score += 12.0;
        return score;
    }

    // Fall 2: Praeventive Frontbefestigung entlang einer aktiven Feindgrenze
    if(!ownMilitaryNearby)
        return -1.0;

    const uint8_t myOwner = static_cast<uint8_t>(aii.getPlayerId() + 1u);
    unsigned minEnemyBorderDist = std::numeric_limits<unsigned>::max();
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 10))
    {
        const uint8_t owner = gwb.getNode(pt).owner;
        if(owner != 0u && owner != myOwner)
        {
            const unsigned d = gwb.calcDistance(pos, pt);
            if(d < minEnemyBorderDist)
                minEnemyBorderDist = d;
        }
    }

    if(minEnemyDist > 22u && minEnemyBorderDist > 10u)
        return -1.0;

    double score = 48.0;
    if(minEnemyDist <= 22u)
        score += static_cast<double>(23u - minEnemyDist) * 1.8;
    if(minEnemyBorderDist <= 10u)
        score += static_cast<double>(11u - minEnemyBorderDist) * 2.2;
    if(ownStrongholdNearby)
        score += 14.0;

    return score;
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

double SmartFairAI::evaluateDirectionalExpansionBonus(MapPoint pos) const
{
    const nobHQ* hq = aii.getHeadquarter();
    if(!hq)
        return 0.0;

    const MapPoint hqPos = hq->getPos();
    if(pos == hqPos)
        return 0.0;

    const double w = static_cast<double>(gwb.getWidth());
    const double h = static_cast<double>(gwb.getHeight());
    constexpr double PI = 3.14159265358979323846;

    auto getSector = [&](MapPoint pt) -> unsigned {
        double dx = static_cast<double>(static_cast<int>(pt.x) - static_cast<int>(hqPos.x));
        double dy = static_cast<double>(static_cast<int>(pt.y) - static_cast<int>(hqPos.y));
        if(dx > w * 0.5)
            dx -= w;
        else if(dx < -w * 0.5)
            dx += w;
        if(dy > h * 0.5)
            dy -= h;
        else if(dy < -h * 0.5)
            dy += h;

        double angle = std::atan2(dy, dx);
        if(angle < 0.0)
            angle += 2.0 * PI;
        const unsigned sector = static_cast<unsigned>(angle / (2.0 * PI / 8.0));
        return std::min(7u, sector);
    };

    std::array<unsigned, 8> sectorCounts = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && mil->getPos() != hqPos)
            ++sectorCounts[getSector(mil->getPos())];
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && isMilitaryBuildingType(site->getBuildingType()) && site->getPos() != hqPos)
            ++sectorCounts[getSector(site->getPos())];
    }

    const unsigned minCount = *std::min_element(sectorCounts.begin(), sectorCounts.end());
    const unsigned myCount = sectorCounts[getSector(pos)];

    if(myCount == 0u)
        return 60.0;
    if(myCount == minCount)
        return 30.0;
    if(myCount == minCount + 1u)
        return 10.0;

    return -12.0 * static_cast<double>(myCount - minCount);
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

    // Typabhaengige Abstandsregeln (an der Front dichtere Burgen-Verteidigung erlaubt)
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const unsigned minDist = getMinMilitarySpacing(type, mil->getBuildingType(), frontline);
        if(gwb.calcDistance(pos, mil->getPos()) < minDist)
            return -1.0;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || !isMilitaryBuildingType(site->getBuildingType()))
            continue;
        const unsigned minDist = getMinMilitarySpacing(type, site->getBuildingType(), frontline);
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

    // Grenz-Festung gezielt an ungesicherten Frontabschnitten & gegenueber sichtbaren Feinden platzieren
    if(role == MilitaryRole::BorderStronghold)
    {
        auto countOwnFortressesNear = [&](MapPoint center, unsigned radius) {
            unsigned count = 0u;
            for(const nobMilitary* mil : aii.getMilitaryBuildings())
            {
                if(mil && mil->getBuildingType() == BuildingType::Fortress
                   && gwb.calcDistance(center, mil->getPos()) <= radius)
                    ++count;
            }
            for(const noBuildingSite* site : aii.getBuildingSites())
            {
                if(site && site->getBuildingType() == BuildingType::Fortress
                   && gwb.calcDistance(center, site->getPos()) <= radius)
                    ++count;
            }
            return count;
        };

        const std::vector<const nobMilitary*> enemies = findVisibleEnemyMilitaryBuildings();
        unsigned minEnemyDist = std::numeric_limits<unsigned>::max();
        unsigned minUncoveredEnemyDist = std::numeric_limits<unsigned>::max();

        for(const nobMilitary* enemy : enemies)
        {
            if(!enemy)
                continue;
            const unsigned d = gwb.calcDistance(pos, enemy->getPos());
            if(d < minEnemyDist)
                minEnemyDist = d;
            if(d <= 20u && countOwnFortressesNear(enemy->getPos(), 18u) < 2u && d < minUncoveredEnemyDist)
                minUncoveredEnemyDist = d;
        }

        bool coversUncoveredFront = (minUncoveredEnemyDist <= 20u);
        if(!coversUncoveredFront)
        {
            for(const nobMilitary* mil : aii.getMilitaryBuildings())
            {
                if(!mil || !isFrontlineBuilding(mil->getPos()))
                    continue;
                if(gwb.calcDistance(pos, mil->getPos()) <= 12u && countOwnFortressesNear(mil->getPos(), 10u) == 0u)
                {
                    coversUncoveredFront = true;
                    break;
                }
            }
        }

        if(!coversUncoveredFront)
            return -1.0;

        double score = static_cast<double>(std::max(0, borderVal)) * 0.6 + 50.0;
        if(type == BuildingType::Fortress)
            score += 60.0;
        else if(type == BuildingType::Watchtower)
            score += 30.0;

        if(minUncoveredEnemyDist <= 20u)
            score += static_cast<double>(22u - minUncoveredEnemyDist) * 3.0;
        if(minEnemyDist <= 22u)
            score += static_cast<double>(24u - minEnemyDist) * 1.5;

        return score;
    }

    const double mountainBonus = evaluateMountainExpansionBonus(pos, eco);
    if(role == MilitaryRole::MountainExpansion && mountainBonus <= 5.0)
        return -1.0;

    const double directionalBonus =
      (role == MilitaryRole::AllDirectionExpansion || role == MilitaryRole::Any)
        ? evaluateDirectionalExpansionBonus(pos)
        : 0.0;

    double score = static_cast<double>(std::max(0, borderVal)) * 0.95 + 15.0 + mountainBonus + directionalBonus;

    if(type == BuildingType::Fortress)
    {
        if(frontline)
            score += 55.0;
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

    // 0: Rang (10 = starke Soldaten zuerst -> Generaele & hohe Raenge bevorzugen)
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

    // ------------------------------------------------------------------------
    // A) Exklusive Goldsteuerung:
    //    Nur die Ausbildungsburg bekommt Gold - und das einfach IMMER!
    //    Alle anderen Militaergebaeude (auch neu gebaute) haben immer Goldsperre.
    // ------------------------------------------------------------------------
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const bool allowGold = (mil == trainingFort);
        if(mil->isGoldDisabled() == allowGold)
            aii.SetCoinsAllowed(mil, allowGold);
    }

    // ------------------------------------------------------------------------
    // B) Ausbildungsburg: durchgehend trainieren & fertige Generaele ausrotieren
    //    (auf kleinen Karten in Frontnaehe bleiben 3 Generaele zur Verteidigung)
    // ------------------------------------------------------------------------
    if(trainingFort && !trainingFort->isNewBuilt() && !trainingFort->isBeingCaptured())
    {
        const unsigned cap = trainingFort->getMaxTroopsCt();
        if(eco.hqNonGenerals > 0u)
        {
            const unsigned keepGenerals = isFrontlineBuilding(trainingFort->getPos()) ? std::min(3u, cap) : 0u;
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, keepGenerals});
        } else
        {
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, cap});
        }
    }

    // ------------------------------------------------------------------------
    // C) Uebrige Militaergebaeude:
    //    - Nutzlose Hinterland-Gebaeude abreissen
    //    - Alle anderen (Front zuerst, danach Hinterland) mit Generaelen bzw.
    //      den staerkstmoeglichen verfuegbaren Soldaten besetzen & aufwerten
    // ------------------------------------------------------------------------
    struct ManagedMilitary
    {
        const nobMilitary* mil;
        bool frontline;
        unsigned cap;
    };

    std::vector<ManagedMilitary> others;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil == trainingFort || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;

        const bool frontline = isFrontlineBuilding(mil->getPos());
        if(!frontline && mil->isUseless() && mil->isDemolitionAllowed()
           && mil->getBuildingType() != BuildingType::Fortress)
        {
            const noFlag* flag = mil->getFlag();
            aii.DestroyBuilding(mil);
            if(flag && countFlagRoutes(flag) <= 1)
                aii.DestroyFlag(flag);
            continue;
        }

        others.push_back({mil, frontline, mil->getMaxTroopsCt()});
    }

    std::stable_sort(others.begin(), others.end(), [](const ManagedMilitary& a, const ManagedMilitary& b) {
        if(a.frontline != b.frontline)
            return a.frontline > b.frontline;
        return a.cap > b.cap;
    });

    std::array<unsigned, 5> freeByRank = eco.hqByRank;
    unsigned swapsThisTick = 0u;
    constexpr unsigned maxSwapsPerTick = 4u;

    for(const ManagedMilitary& entry : others)
    {
        const nobMilitary* mil = entry.mil;
        const MapPoint pos = mil->getPos();
        const unsigned key = encode(pos);
        const unsigned cap = entry.cap;
        const bool frontline = entry.frontline;
        const unsigned targetCount = frontline ? std::max(1u, mil->calcRequiredNumTroops()) : 1u;
        const unsigned maxAllowedPerRank = frontline ? cap : 1u;

        std::array<unsigned, 5> byRank = {0u, 0u, 0u, 0u, 0u};
        unsigned totalTroops = 0u;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++byRank[rank];
            ++totalTroops;
        }

        if(totalTroops < targetCount)
        {
            // Unterbesetzt: fehlende Plaetze mit den staerksten verfuegbaren freien Soldaten auffuellen
            unsigned remainingNeed = targetCount - totalTroops;
            unsigned minRankToAllow = 4u;
            for(int r = 4; r >= 0; --r)
            {
                const unsigned ur = static_cast<unsigned>(r);
                minRankToAllow = ur;
                const unsigned take = std::min(freeByRank[ur], remainingNeed);
                freeByRank[ur] -= take;
                remainingNeed -= take;
                if(remainingNeed == 0u)
                    break;
            }
            if(remainingNeed > 0u)
                minRankToAllow = 0u;

            std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
            for(unsigned r = 0u; r < 5u; ++r)
                limits[r] = (r >= minRankToAllow) ? maxAllowedPerRank : byRank[r];

            setBuildingTroopLimits(mil, limits);
            continue;
        }

        if(totalTroops > targetCount)
        {
            // Hinterland-Gebaeude mit > 1 Soldaten auf 1 moeglichst starken Soldaten reduzieren
            unsigned topPresent = 0u;
            for(int r = 4; r >= 0; --r)
            {
                if(byRank[static_cast<unsigned>(r)] > 0u)
                {
                    topPresent = static_cast<unsigned>(r);
                    break;
                }
            }

            unsigned bestStrongerFree = 5u;
            for(int r = 4; r > static_cast<int>(topPresent); --r)
            {
                if(freeByRank[static_cast<unsigned>(r)] > 0u)
                {
                    bestStrongerFree = static_cast<unsigned>(r);
                    break;
                }
            }

            std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
            if(bestStrongerFree < 5u)
            {
                --freeByRank[bestStrongerFree];
                for(unsigned r = topPresent + 1u; r < 5u; ++r)
                    limits[r] = 1u;
            } else
            {
                for(unsigned r = topPresent; r < 5u; ++r)
                    limits[r] = 1u;
            }

            setBuildingTroopLimits(mil, limits);
            continue;
        }

        // Zielstaerke erreicht -> pruefen, ob schwaechere Soldaten gegen staerkere freie Soldaten getauscht werden
        unsigned weakestPresent = 4u;
        for(unsigned r = 0u; r < 5u; ++r)
        {
            if(byRank[r] > 0u)
            {
                weakestPresent = r;
                break;
            }
        }

        unsigned strongerAvailable = 0u;
        for(unsigned r = weakestPresent + 1u; r < 5u; ++r)
            strongerAvailable += freeByRank[r];

        if(weakestPresent < 4u && strongerAvailable > 0u && swapsThisTick < maxSwapsPerTick)
        {
            const auto cdIt = frontRotationCooldown_.find(key);
            const bool offCooldown = (cdIt == frontRotationCooldown_.end() || (currentGF - cdIt->second) >= 150u);

            if(offCooldown)
            {
                const unsigned maxStep = frontline ? std::min(2u, (totalTroops > 1u ? totalTroops - 1u : 1u)) : 1u;
                const unsigned swapCount = std::min(strongerAvailable, std::min(byRank[weakestPresent], maxStep));

                unsigned toConsume = swapCount;
                for(int r = 4; r > static_cast<int>(weakestPresent) && toConsume > 0u; --r)
                {
                    const unsigned ur = static_cast<unsigned>(r);
                    const unsigned used = std::min(freeByRank[ur], toConsume);
                    freeByRank[ur] -= used;
                    toConsume -= used;
                }

                std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
                limits[weakestPresent] = byRank[weakestPresent] - swapCount;
                for(unsigned r = weakestPresent + 1u; r < 5u; ++r)
                    limits[r] = maxAllowedPerRank;

                setBuildingTroopLimits(mil, limits);
                frontRotationCooldown_[key] = currentGF;
                ++swapsThisTick;
                continue;
            }
        }

        // Kein Tausch noetig: Raenge so einstellen, dass bei Verlusten sofort der staerkste verfuegbare Rang nachrueckt
        unsigned fallbackMinRank = 0u;
        for(int r = static_cast<int>(weakestPresent); r >= 0; --r)
        {
            const unsigned ur = static_cast<unsigned>(r);
            unsigned freeAtOrAbove = 0u;
            for(unsigned k = ur; k < 5u; ++k)
                freeAtOrAbove += freeByRank[k];

            if(freeAtOrAbove > 0u)
            {
                fallbackMinRank = ur;
                break;
            }
        }

        std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
        for(unsigned r = 0u; r < 5u; ++r)
            limits[r] = (r >= fallbackMinRank) ? maxAllowedPerRank : byRank[r];

        setBuildingTroopLimits(mil, limits);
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
    for(const noFlag* flag : collectMainNetworkFlags())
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
        if(enemyMil && gwb.calcDistance(pos, enemyMil->getPos()) <= 22u)
            return true;
    }

    const uint8_t myOwner = static_cast<uint8_t>(aii.getPlayerId() + 1u);
    for(const MapPoint pt : gwb.getPointsInRadius(pos, 9))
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
