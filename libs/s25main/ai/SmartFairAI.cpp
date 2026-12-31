// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "SmartFairAI.h"
#include "GamePlayer.h"
#include "GlobalGameSettings.h"
#include "RoadSegment.h"
#include "addons/const_addons.h"
#include "buildings/noBaseBuilding.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "figures/nofActiveSoldier.h"
#include "figures/nofFarmhand.h"
#include "figures/nofPassiveSoldier.h"
#include "gameData/BuildingConsts.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/SettingTypeConv.h"
#include "gameData/TerrainDesc.h"
#include "gameData/WorldDescription.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/InventorySetting.h"
#include "gameTypes/Resource.h"
#include "helpers/EnumRange.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noRoadNode.h"
#include "nodeObjs/noSign.h"
#include "nodeObjs/noTree.h"
#include "notifications/BuildingNote.h"
#include "notifications/NotificationManager.h"
#include "pathfinding/FreePathFinder.h"
#include "pathfinding/FreePathFinderImpl.h"
#include "pathfinding/PathConditionHuman.h"
#include "world/GameWorldBase.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace {
constexpr unsigned NORMAL_TARGET_GOLD_MINES = 2u;
constexpr unsigned NORMAL_TARGET_IRON_MINES = 2u;
constexpr unsigned NORMAL_TARGET_COAL_MINES = 5u;
constexpr unsigned NORMAL_MAX_ORE_MINES =
  NORMAL_TARGET_GOLD_MINES + NORMAL_TARGET_IRON_MINES + NORMAL_TARGET_COAL_MINES; // 9 Erzminen
constexpr unsigned NORMAL_MAX_GRANITE_MINES = 1u;                                 // + 1 Granit-Reserve
constexpr unsigned NORMAL_MAX_TOTAL_MINES = NORMAL_MAX_ORE_MINES + NORMAL_MAX_GRANITE_MINES; // = 10 Minen gesamt
constexpr unsigned HARD_MAX_MINTS = 2u;                                                      // Harte Obergrenze: nie > 2 Muenzpraegereien
constexpr unsigned NORMAL_MAX_MINTS = 2u;
constexpr unsigned NORMAL_TARGET_BREWERIES = 1u;

constexpr unsigned WEAPON_TARGET_GOLD_MINES = 1u;
constexpr unsigned WEAPON_TARGET_IRON_MINES = 4u;
constexpr unsigned WEAPON_TARGET_COAL_MINES = 5u;
constexpr unsigned WEAPON_MAX_ORE_MINES =
  WEAPON_TARGET_GOLD_MINES + WEAPON_TARGET_IRON_MINES + WEAPON_TARGET_COAL_MINES; // 10 Erzminen
constexpr unsigned WEAPON_MAX_GRANITE_MINES = 1u;                                 // Notfall-Granitmine bei Steinmangel
constexpr unsigned WEAPON_MAX_TOTAL_MINES = WEAPON_MAX_ORE_MINES + WEAPON_MAX_GRANITE_MINES; // = 11 Minen inkl. Notfall-Granit
constexpr unsigned WEAPON_MAX_MINTS = 1u;
constexpr unsigned WEAPON_TARGET_BREWERIES = 2u;

// 3-stufige Wirtschaftsexpansion (1: Vorlauf/Anheizen, 2: Skalierung, 3: Vollausbau bis 20 Erzminen)
constexpr unsigned ECO_STAGE1_TRIGGER_ORE_MINES = 4u;
constexpr unsigned ECO_STAGE1_TRIGGER_FINISHED_FARMS = 2u;
constexpr unsigned ECO_STAGE1_TRIGGER_PRODUCTIVE_MINES = 3u;
constexpr unsigned ECO_STAGE2_TRIGGER_PRODUCTIVE_MINES = 5u;
constexpr unsigned ECO_STAGE2_TRIGGER_ORE_MINES = 6u;
constexpr unsigned ECO_STAGE2_TRIGGER_FINISHED_FARMS = 3u;
constexpr unsigned ECO_STAGE3_TRIGGER_PRODUCTIVE_MINES = 7u;
constexpr unsigned ECO_STAGE3_TRIGGER_ORE_MINES = 9u;
constexpr unsigned ECO_STAGE3_TRIGGER_FINISHED_FARMS = 5u;
constexpr unsigned SECOND_TRAINING_FORT_TRIGGER_PRODUCTIVE_MINES = 10u; // > 9 laufende Minen
constexpr unsigned MAX_TRAINING_FORTRESSES_STAGE1 = 1u;
constexpr unsigned MAX_TRAINING_FORTRESSES_STAGE2 = 2u;
constexpr unsigned SECOND_TRAINING_FORT_MIN_SPACING = 8u;
constexpr unsigned TRAINING_FORT_DIRECT_THREAT_LAND_DIST = 18u;
constexpr unsigned STAGE2_EXTRA_IRON_MINES = 4u;
constexpr unsigned STAGE2_EXTRA_COAL_MINES = 6u;
constexpr unsigned STAGE2_EXTRA_BREAD_CHAINS = 2u;
constexpr unsigned STAGE2_EXTRA_MEAT_CHAINS = 2u;
constexpr unsigned STAGE2_EXTRA_FARMS = 5u;
constexpr unsigned STAGE2_NORMAL_TARGET_BREWERIES = 3u;
constexpr unsigned STAGE2_WEAPON_TARGET_BREWERIES = 4u;
constexpr unsigned STAGE2_MAX_STOREHOUSES = 10u;
constexpr unsigned STAGE2_TARGET_DONKEY_BREEDERS = 2u;
constexpr unsigned ECO_WAVE1_ORDER_SCYTHES = 2u;
constexpr unsigned ECO_WAVE1_ORDER_PICKAXES = 3u;
constexpr unsigned ECO_WAVE1_ORDER_ROLLINGPINS = 1u;
constexpr unsigned ECO_WAVE1_ORDER_CLEAVERS = 0u;
constexpr unsigned ECO_WAVE2_ORDER_SCYTHES = 2u;
constexpr unsigned ECO_WAVE2_ORDER_PICKAXES = 4u;
constexpr unsigned ECO_WAVE2_ORDER_ROLLINGPINS = 1u;
constexpr unsigned ECO_WAVE2_ORDER_CLEAVERS = 1u;
constexpr unsigned ECO_WAVE3_ORDER_SCYTHES = 1u;
constexpr unsigned ECO_WAVE3_ORDER_PICKAXES = 3u;
constexpr unsigned ECO_WAVE3_ORDER_ROLLINGPINS = 0u;
constexpr unsigned ECO_WAVE3_ORDER_CLEAVERS = 1u;
constexpr unsigned ECO_WAVE_MAX_HAMMERS = 3u;

constexpr unsigned MAX_QUARRIES = 8u;
constexpr unsigned MAX_EXTRA_CLEARING_WOODCUTTERS = 4u;
constexpr unsigned WOOD_TRANSPORT_BOOST_BOARD_THRESHOLD = 50u;
constexpr unsigned MAX_HUNTERS = 4u;
constexpr unsigned MAX_FARMS = 8u;
constexpr unsigned TARGET_BREAD_CHAINS = 2u;
constexpr unsigned TARGET_MEAT_CHAINS = 2u;
constexpr unsigned TARGET_DONKEY_BREEDERS = 1u;
constexpr unsigned FARM_MIN_TILES_NORMAL = 7u;
constexpr unsigned FARM_MIN_TILES_FALLBACK = 5u;
constexpr unsigned FARM_MIN_TILES_EMERGENCY = 3u;
constexpr unsigned MAX_STOREHOUSES = 6u;
constexpr unsigned MAX_FRONT_FORTRESSES = 4u;
constexpr unsigned WATCHTOWER_GRID_MIN_SPACING = 15u;
constexpr unsigned WATCHTOWER_GRID_COVER_RADIUS = 17u;
constexpr unsigned TERRITORY_WATCHTOWER_COOLDOWN_PEACE_GF = 350u;
constexpr unsigned TERRITORY_WATCHTOWER_COOLDOWN_FRONT_GF = 180u;
constexpr unsigned BORDER_FORTRESS_COOLDOWN_GF = 220u;
constexpr unsigned BORDER_FORTRESS_COVER_RADIUS = 18u;
constexpr unsigned BORDER_WATCHTOWER_COVER_RADIUS = 15u;
constexpr unsigned GOLD_DEFENSE_COVER_RADIUS = 11u;
constexpr unsigned GOLD_DEFENSE_HQ_COVER_RADIUS = 15u;
constexpr unsigned GOLD_DEFENSE_TRAINING_COVER_RADIUS = 15u;
constexpr unsigned GOLD_DEFENSE_FORWARD_BUFFER_RADIUS = 20u;
constexpr unsigned GOLD_DEFENSE_FORWARD_BUFFER_MIN_ADVANCE = 3u;
constexpr unsigned GOLD_DEFENSE_HQ_MIN_SPACING_FORT = 10u;
constexpr unsigned GOLD_DEFENSE_HQ_MIN_SPACING_TOWER = 8u;
constexpr unsigned GOLD_DEFENSE_SPOT_EXPIRY_GF = 24000u;
constexpr unsigned STOREHOUSE_MIN_SPACING = 18u;
constexpr unsigned STOREHOUSE_IDEAL_SPACING = 22u;
constexpr unsigned STOREHOUSE_TRIGGER_DIST = 20u;
constexpr unsigned STOREHOUSE_BUILD_COOLDOWN_GF = 1000u;
constexpr unsigned PEACE_CATAPULT_CAP = 2u;
constexpr unsigned MAX_CATAPULT_CAP = 6u;
constexpr unsigned CATAPULT_BUILD_INTERVAL_PEACE_GF = 3000u;
constexpr unsigned CATAPULT_BUILD_INTERVAL_FRONT_GF = 1200u;
constexpr unsigned CATAPULT_EXTRA_COOLDOWN_GF = 700u;
constexpr unsigned CATAPULT_STOP_STONES = 8u;
constexpr unsigned CATAPULT_RESUME_STONES = 14u;
constexpr unsigned HQ_CATAPULT_EXCLUSION_RADIUS = 18u;
constexpr unsigned HQ_CATAPULT_EMERGENCY_RANGE = 15u;
constexpr unsigned CATAPULT_MIN_DIST_FRONT = 8u;
constexpr unsigned CATAPULT_MIN_DIST_SECOND_LINE = 10u;
constexpr unsigned CATAPULT_MIN_DIST_PEACE = 16u;
constexpr unsigned EXPANSION_INTERVAL_EARLY_GF = 220u;
constexpr unsigned EXPANSION_INTERVAL_LATE_GF = 400u;
constexpr unsigned OFFENSIVE_EXPANSION_INTERVAL_GF = 200u;
constexpr unsigned STANDARD_EXPANSION_COOLDOWN_GF = 120u;
constexpr unsigned BLOCKED_SITE_COOLDOWN_GF = 2500u;
constexpr unsigned TEMP_UNREACHABLE_COOLDOWN_GF = 350u;
constexpr unsigned TEMP_UNREACHABLE_MINE_COOLDOWN_GF = 60u;
constexpr unsigned TEMP_UNREACHABLE_SAWMILL_COOLDOWN_GF = 45u;
constexpr unsigned TEMP_UNREACHABLE_TRAINING_COOLDOWN_GF = 60u;
constexpr unsigned SAWMILL_DISCONNECT_GRACE_GF = 30u;
constexpr unsigned SAWMILL_SITE_FRESH_GRACE_GF = 45u;
constexpr unsigned SAWMILL_EMERGENCY_CANCEL_BOARDS_THRESHOLD = 5u;
constexpr unsigned SAWMILL_EMERGENCY_METALWORKS_PAUSE_BOARDS = 8u;
constexpr unsigned DEMOLISHED_MILITARY_COOLDOWN_GF = 6000u;
constexpr unsigned DEMOLISHED_MILITARY_EXCLUSION_RADIUS = 11u;
constexpr unsigned MILITARY_MIN_AGE_BEFORE_DEMOLISH_GF = 500u;
constexpr unsigned LOST_MINE_SPOT_EXPIRY_GF = 12000u;
constexpr unsigned LOST_MINE_GEOLOGIST_COOLDOWN_GF = 180u;
constexpr unsigned MOUNTAIN_PROBE_COOLDOWN_GF = 180u;
constexpr unsigned BACKLAND_CLEAR_MAX_WAIT_GF = 150u;
constexpr unsigned HQ_STAR_TARGET_ROUTES = 4u;
constexpr unsigned HQ_STAR_ROAD_RADIUS = 15u;
constexpr unsigned CONGESTION_FLAG_WARE_THRESHOLD = 5u;
constexpr unsigned CONGESTION_PAIR_WARE_SUM = 6u;
constexpr unsigned CONGESTION_CRITICAL_WARES = 7u;
constexpr unsigned CONGESTION_REQUIRED_TICKS = 2u;
constexpr unsigned CONGESTION_BYPASS_MAX_LEG_LEN = 7u;
constexpr unsigned CONGESTION_BYPASS_COOLDOWN_GF = 800u;
constexpr unsigned LAND_BFS_REFRESH_GF = 45u;
constexpr unsigned LAND_BFS_MAX_DEPTH = 45u;
constexpr unsigned ENEMY_BORDER_MAX_LAND_DIST = 24u;
constexpr unsigned ENEMY_MILITARY_MAX_LAND_DIST = 36u;
constexpr unsigned EARLY_WARNING_MIL_LAND_DIST = 36u;
constexpr unsigned EARLY_WARNING_BORDER_LAND_DIST = 24u;
constexpr uint8_t LAND_DIST_INF = 255u;
constexpr unsigned COIN_CMD_COOLDOWN_GF = 25u;
constexpr unsigned TRAINING_PIN_GRACE_GF = 60u;
constexpr unsigned TRAINING_ROTATION_HOLD_GF = 250u;
constexpr unsigned FRONT_ROTATION_COOLDOWN_GF = 75u;
constexpr unsigned MILITARY_SETTINGS_REAPPLY_GF = 600u;
constexpr unsigned ATTACK_TARGET_COOLDOWN_GF = 250u;
constexpr unsigned ATTACK_HQ_COOLDOWN_GF = 100u;
constexpr unsigned ATTACK_STALEMATE_SOFT_GF = 4500u;
constexpr unsigned ATTACK_STALEMATE_CONCENTRATE_GF = 6000u;
constexpr unsigned ATTACK_STALEMATE_BREAK_GF = 10000u;
constexpr unsigned ATTACK_STALEMATE_ATTRITION_GF = 15000u;
constexpr unsigned ATTACK_STALEMATE_DESPERATE_GF = 24000u;
constexpr unsigned ATTACK_ATTRITION_COOLDOWN_GF = 750u;
constexpr unsigned ATTACK_FINAL_PUSH_STAGNATION_GF = 1800u;

template<int N>
struct ApiPriorityTag : ApiPriorityTag<N - 1>
{};
template<>
struct ApiPriorityTag<0>
{};

template<typename BT>
constexpr auto resolveDonkeyBreederTypeImpl(ApiPriorityTag<3>) -> decltype(BT::DonkeyBreeder)
{
    return BT::DonkeyBreeder;
}
template<typename BT>
constexpr auto resolveDonkeyBreederTypeImpl(ApiPriorityTag<2>) -> decltype(BT::Donkeybreeder)
{
    return BT::Donkeybreeder;
}
template<typename BT>
constexpr auto resolveDonkeyBreederTypeImpl(ApiPriorityTag<1>) -> decltype(BT::DonkeyFarm)
{
    return BT::DonkeyFarm;
}

constexpr BuildingType DONKEY_BREEDER_TYPE = resolveDonkeyBreederTypeImpl<BuildingType>(ApiPriorityTag<3>{});

constexpr BuildingType USUAL_BUILDING_TYPES[] = {
  BuildingType::Woodcutter,  BuildingType::Sawmill,       BuildingType::Forester,     BuildingType::Quarry,
  BuildingType::Fishery,     BuildingType::Hunter,        BuildingType::Farm,         BuildingType::Well,
  BuildingType::Mill,        BuildingType::Bakery,        BuildingType::PigFarm,      BuildingType::Slaughterhouse,
  BuildingType::Brewery,     DONKEY_BREEDER_TYPE,         BuildingType::CoalMine,     BuildingType::IronMine,
  BuildingType::GraniteMine, BuildingType::GoldMine,      BuildingType::Ironsmelter,  BuildingType::Metalworks,
  BuildingType::Armory,      BuildingType::Mint,          BuildingType::Catapult};

/// Prueft, ob es sich um einen Minentyp handelt
bool isMineBuildingType(BuildingType bt)
{
    return bt == BuildingType::CoalMine || bt == BuildingType::IronMine || bt == BuildingType::GoldMine
           || bt == BuildingType::GraniteMine;
}

/// Bildet einen Minentyp auf den Index 0..3 ab (Kohle, Eisen, Gold, Granit)
size_t mineTypeToIndex(BuildingType bt)
{
    switch(bt)
    {
        case BuildingType::CoalMine: return 0u;
        case BuildingType::IronMine: return 1u;
        case BuildingType::GoldMine: return 2u;
        case BuildingType::GraniteMine: return 3u;
        default: return 4u;
    }
}

/// Ordnet einem Berg-Ressourcentyp das passende Minengebaeude zu
std::optional<BuildingType> resourceTypeToMineBuilding(ResourceType rt)
{
    switch(rt)
    {
        case ResourceType::Coal: return BuildingType::CoalMine;
        case ResourceType::Iron: return BuildingType::IronMine;
        case ResourceType::Gold: return BuildingType::GoldMine;
        case ResourceType::Granite: return BuildingType::GraniteMine;
        default: return std::nullopt;
    }
}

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

/// Liefert den echten Gebiets-Einflussradius eines Militaergebaeudes/HQ/Hafens (SFINAE-sicher mit konservativem Fallback)
template<typename MilT>
auto queryMilitaryRadiusImpl(const MilT* mil, bool, ApiPriorityTag<3>)
  -> decltype(static_cast<unsigned>(mil->getMilitaryRadius()))
{
    return mil ? static_cast<unsigned>(mil->getMilitaryRadius()) : 0u;
}
template<typename MilT>
auto queryMilitaryRadiusImpl(const MilT* mil, bool, ApiPriorityTag<2>)
  -> decltype(static_cast<unsigned>(mil->GetMilitaryRadius()))
{
    return mil ? static_cast<unsigned>(mil->GetMilitaryRadius()) : 0u;
}
template<typename MilT>
unsigned queryMilitaryRadiusImpl(const MilT* mil, bool upperBoundFallback, ApiPriorityTag<1>)
{
    if(!mil)
        return 0u;
    switch(mil->getBuildingType())
    {
        case BuildingType::Barracks: return upperBoundFallback ? 8u : 6u;
        case BuildingType::Guardhouse: return upperBoundFallback ? 9u : 7u;
        case BuildingType::Watchtower: return upperBoundFallback ? 10u : 8u;
        case BuildingType::Fortress: return upperBoundFallback ? 11u : 9u;
        case BuildingType::Headquarters: return upperBoundFallback ? 9u : 8u;
        case BuildingType::Storehouse: return 0u;
        default: return upperBoundFallback ? 8u : 7u; // Hafen
    }
}

template<typename MilT>
unsigned queryMilitaryRadius(const MilT* mil, bool upperBoundFallback)
{
    if(!mil)
        return 0u;
    return queryMilitaryRadiusImpl(mil, upperBoundFallback, ApiPriorityTag<3>{});
}

/// Effektive Kampfkraft eines Soldaten nach Rang (0 = Gefreiter .. 4 = General)
double getSoldierCombatPower(unsigned rank)
{
    constexpr std::array<double, 5> powerByRank = {1.0, 1.5, 2.2, 3.2, 4.5};
    return powerByRank[std::min(4u, rank)];
}

/// Absoluter harter Mindestabstand zwischen zwei Militaergebaeuden (verhindert Klumpen, blockiert aber keine Engpaesse)
unsigned getHardMinMilitarySpacing(BuildingType newType, BuildingType existingType, bool frontline)
{
    if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
        return frontline ? 10u : 12u;
    if(newType == BuildingType::Watchtower && existingType == BuildingType::Fortress)
        return frontline ? 10u : 13u;
    if(newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
        return frontline ? 8u : 10u;
    if(newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower)
        return frontline ? 10u : 12u;
    if(frontline && (newType == BuildingType::Fortress || existingType == BuildingType::Fortress))
        return 5u;
    return 5u;
}

/// Gewuenschter Idealabstand zwischen zwei Militaergebaeuden (darunter greift ein weicher Punktabzug)
unsigned getIdealMilitarySpacing(BuildingType newType, BuildingType existingType, bool frontline)
{
    if(frontline)
    {
        if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
            return 14u;
        if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
           || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress)
           || (newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower))
            return 12u;
        if(newType == BuildingType::Fortress || existingType == BuildingType::Fortress
           || newType == BuildingType::Watchtower || existingType == BuildingType::Watchtower)
            return 5u;
        return 5u;
    }

    if(newType == BuildingType::Fortress && existingType == BuildingType::Fortress)
        return 16u;
    if((newType == BuildingType::Fortress && existingType == BuildingType::Watchtower)
       || (newType == BuildingType::Watchtower && existingType == BuildingType::Fortress)
       || (newType == BuildingType::Watchtower && existingType == BuildingType::Watchtower))
        return 14u;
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

/// Zaehlt alle aktiven Wegsegmente an einer Fahne (inkl. Gebaeudeeingang)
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

/// Prueft, ob ein Wegsegment zwei echte Fahnen miteinander verbindet (kein Gebaeudeeingang)
bool isRoadToFlag(const RoadSegment* seg)
{
    if(!seg)
        return false;
    const noRoadNode* f1 = seg->getF1();
    const noRoadNode* f2 = seg->getF2();
    return f1 && f2 && f1->getGOT() == GO_Type::Flag && f2->getGOT() == GO_Type::Flag;
}

/// Zaehlt nur echte Strassenverbindungen zu anderen Fahnen (blendet Gebaeudeeingang aus)
unsigned countFlagRoadConnections(const noFlag* flag)
{
    if(!flag)
        return 0u;
    unsigned routes = 0u;
    for(const Direction dir : helpers::EnumRange<Direction>{})
    {
        if(isRoadToFlag(flag->getRoute(dir)))
            ++routes;
    }
    return routes;
}

/// Zaehlt, wie viele direkte Strassensegmente zwischen zwei Fahnen existieren
unsigned countDirectRoadsBetweenFlags(const noFlag* a, const noFlag* b)
{
    if(!a || !b || a == b)
        return 0u;

    unsigned count = 0u;
    for(const Direction dir : helpers::EnumRange<Direction>{})
    {
        const RoadSegment* seg = a->getRoute(dir);
        if(!isRoadToFlag(seg))
            continue;
        if((seg->getF1() == a && seg->getF2() == b) || (seg->getF1() == b && seg->getF2() == a))
            ++count;
    }
    return count;
}

/// Prueft, ob zwei Fahnen bereits direkt ueber ein einzelnes Strassensegment verbunden sind
bool areFlagsDirectlyConnected(const noFlag* a, const noFlag* b)
{
    return countDirectRoadsBetweenFlags(a, b) > 0u;
}

/// Erzeugt einen richtungsunabhaengigen Schluessel fuer ein Fahnenpaar
uint64_t makeFlagEdgeKey(MapPoint a, MapPoint b, unsigned width)
{
    const uint64_t ka = static_cast<uint64_t>(a.y) * width + a.x;
    const uint64_t kb = static_cast<uint64_t>(b.y) * width + b.x;
    return (ka < kb) ? ((ka << 32u) | kb) : ((kb << 32u) | ka);
}

struct DesiredToolWeights
{
    uint8_t tongs = 0u;
    uint8_t hammer = 0u;
    uint8_t axe = 0u;
    uint8_t saw = 0u;
    uint8_t pickAxe = 0u;
    uint8_t shovel = 0u;
    uint8_t crucible = 0u;
    uint8_t rodAndLine = 0u;
    uint8_t scythe = 0u;
    uint8_t cleaver = 0u;
    uint8_t rollingpin = 0u;
    uint8_t bow = 0u;

    std::array<uint8_t, 12> toArray() const
    {
        return {tongs, hammer, axe, saw, pickAxe, shovel, crucible, rodAndLine, scythe, cleaver, rollingpin, bow};
    }
};

template<typename FnPtr>
struct FirstMemberArg
{};

template<typename C, typename R, typename Arg0, typename... Rest>
struct FirstMemberArg<R (C::*)(Arg0, Rest...)>
{
    using type = std::remove_cv_t<std::remove_reference_t<Arg0>>;
};

template<typename C, typename R, typename Arg0, typename... Rest>
struct FirstMemberArg<R (C::*)(Arg0, Rest...) const>
{
    using type = std::remove_cv_t<std::remove_reference_t<Arg0>>;
};

template<typename C, typename R, typename Arg0, typename... Rest>
struct FirstMemberArg<R (C::*)(Arg0, Rest...) noexcept>
{
    using type = std::remove_cv_t<std::remove_reference_t<Arg0>>;
};

template<typename C, typename R, typename Arg0, typename... Rest>
struct FirstMemberArg<R (C::*)(Arg0, Rest...) const noexcept>
{
    using type = std::remove_cv_t<std::remove_reference_t<Arg0>>;
};

template<typename AiT,
         typename SettingsT = typename FirstMemberArg<decltype(&AiT::ChangeTools)>::type,
         typename IdxT = typename SettingsT::index_type>
auto applyToolSettingsImpl(AiT& aii, const DesiredToolWeights& w, ApiPriorityTag<5>)
  -> decltype(std::declval<SettingsT&>()[IdxT::Tongs] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Hammer] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Axe] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Saw] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::PickAxe] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Shovel] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Crucible] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::RodAndLine] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Scythe] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Cleaver] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Rollingpin] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Bow] = uint8_t{0},
              static_cast<bool>(aii.ChangeTools(std::declval<const SettingsT&>())))
{
    SettingsT s{};
    s[IdxT::Tongs] = w.tongs;
    s[IdxT::Hammer] = w.hammer;
    s[IdxT::Axe] = w.axe;
    s[IdxT::Saw] = w.saw;
    s[IdxT::PickAxe] = w.pickAxe;
    s[IdxT::Shovel] = w.shovel;
    s[IdxT::Crucible] = w.crucible;
    s[IdxT::RodAndLine] = w.rodAndLine;
    s[IdxT::Scythe] = w.scythe;
    s[IdxT::Cleaver] = w.cleaver;
    s[IdxT::Rollingpin] = w.rollingpin;
    s[IdxT::Bow] = w.bow;
    return static_cast<bool>(aii.ChangeTools(s));
}

template<typename AiT, typename SettingsT = typename FirstMemberArg<decltype(&AiT::ChangeTools)>::type>
auto applyToolSettingsImpl(AiT& aii, const DesiredToolWeights& w, ApiPriorityTag<4>)
  -> decltype(SettingsT{w.tongs, w.hammer, w.axe, w.saw, w.pickAxe, w.shovel,
                        w.crucible, w.rodAndLine, w.scythe, w.cleaver, w.rollingpin, w.bow},
              static_cast<bool>(aii.ChangeTools(std::declval<const SettingsT&>())))
{
    const SettingsT s = {w.tongs,    w.hammer,     w.axe,    w.saw,     w.pickAxe,    w.shovel,
                         w.crucible, w.rodAndLine, w.scythe, w.cleaver, w.rollingpin, w.bow};
    return static_cast<bool>(aii.ChangeTools(s));
}

template<typename AiT,
         typename SettingsT = typename FirstMemberArg<decltype(&AiT::changeTools)>::type,
         typename IdxT = typename SettingsT::index_type>
auto applyToolSettingsImpl(AiT& aii, const DesiredToolWeights& w, ApiPriorityTag<3>)
  -> decltype(std::declval<SettingsT&>()[IdxT::Tongs] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Hammer] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Axe] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Saw] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::PickAxe] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Shovel] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Crucible] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::RodAndLine] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Scythe] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Cleaver] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Rollingpin] = uint8_t{0},
              std::declval<SettingsT&>()[IdxT::Bow] = uint8_t{0},
              static_cast<bool>(aii.changeTools(std::declval<const SettingsT&>())))
{
    SettingsT s{};
    s[IdxT::Tongs] = w.tongs;
    s[IdxT::Hammer] = w.hammer;
    s[IdxT::Axe] = w.axe;
    s[IdxT::Saw] = w.saw;
    s[IdxT::PickAxe] = w.pickAxe;
    s[IdxT::Shovel] = w.shovel;
    s[IdxT::Crucible] = w.crucible;
    s[IdxT::RodAndLine] = w.rodAndLine;
    s[IdxT::Scythe] = w.scythe;
    s[IdxT::Cleaver] = w.cleaver;
    s[IdxT::Rollingpin] = w.rollingpin;
    s[IdxT::Bow] = w.bow;
    return static_cast<bool>(aii.changeTools(s));
}

template<typename AiT, typename SettingsT = typename FirstMemberArg<decltype(&AiT::changeTools)>::type>
auto applyToolSettingsImpl(AiT& aii, const DesiredToolWeights& w, ApiPriorityTag<2>)
  -> decltype(SettingsT{w.tongs, w.hammer, w.axe, w.saw, w.pickAxe, w.shovel,
                        w.crucible, w.rodAndLine, w.scythe, w.cleaver, w.rollingpin, w.bow},
              static_cast<bool>(aii.changeTools(std::declval<const SettingsT&>())))
{
    const SettingsT s = {w.tongs,    w.hammer,     w.axe,    w.saw,     w.pickAxe,    w.shovel,
                         w.crucible, w.rodAndLine, w.scythe, w.cleaver, w.rollingpin, w.bow};
    return static_cast<bool>(aii.changeTools(s));
}

template<typename AiT>
auto applyToolSettingsImpl(AiT& aii, const DesiredToolWeights& w, ApiPriorityTag<1>)
  -> decltype(static_cast<bool>(aii.ChangeTools(w.toArray())))
{
    return static_cast<bool>(aii.ChangeTools(w.toArray()));
}

template<typename AiT>
bool applyToolSettingsImpl(AiT&, const DesiredToolWeights&, ApiPriorityTag<0>)
{
    return false;
}

bool applyToolSettings(AIInterface& aii, const DesiredToolWeights& weights)
{
    return applyToolSettingsImpl(aii, weights, ApiPriorityTag<5>{});
}

template<typename FlagT>
auto queryFlagWareCountImpl(const FlagT* flag, ApiPriorityTag<6>) -> decltype(static_cast<unsigned>(flag->getWareCount()))
{
    return static_cast<unsigned>(flag->getWareCount());
}
template<typename FlagT>
auto queryFlagWareCountImpl(const FlagT* flag, ApiPriorityTag<5>) -> decltype(static_cast<unsigned>(flag->GetWareCount()))
{
    return static_cast<unsigned>(flag->GetWareCount());
}
template<typename FlagT>
auto queryFlagWareCountImpl(const FlagT* flag, ApiPriorityTag<4>) -> decltype(static_cast<unsigned>(flag->getNumWares()))
{
    return static_cast<unsigned>(flag->getNumWares());
}
template<typename FlagT>
auto queryFlagWareCountImpl(const FlagT* flag, ApiPriorityTag<3>) -> decltype(static_cast<unsigned>(flag->GetNumWares()))
{
    return static_cast<unsigned>(flag->GetNumWares());
}
template<typename FlagT>
auto queryFlagWareCountImpl(const FlagT* flag, ApiPriorityTag<2>) -> decltype(flag->getWares().size(), 0u)
{
    unsigned count = 0u;
    for(const auto& w : flag->getWares())
    {
        if(w != nullptr)
            ++count;
    }
    return count;
}
template<typename FlagT>
auto queryFlagWareCountImpl(const FlagT* flag, ApiPriorityTag<1>) -> decltype(flag->hasSpaceForWare(), 0u)
{
    return flag->hasSpaceForWare() ? 0u : 8u;
}
template<typename FlagT>
unsigned queryFlagWareCountImpl(const FlagT*, ApiPriorityTag<0>)
{
    return 0u;
}

/// Prueft, ob eine TerrainDesc-Instanz fruchtbares Gruenland (Vital) repraesentiert
template<typename DescT>
auto isTerrainDescVitalImpl(const DescT& desc, ApiPriorityTag<3>) -> decltype(static_cast<bool>(desc.isVital()))
{
    return static_cast<bool>(desc.isVital());
}
template<typename DescT>
auto isTerrainDescVitalImpl(const DescT& desc, ApiPriorityTag<2>) -> decltype(static_cast<bool>(desc.IsVital()))
{
    return static_cast<bool>(desc.IsVital());
}
template<typename DescT>
auto isTerrainDescVitalImpl(const DescT& desc, ApiPriorityTag<1>) -> decltype(static_cast<bool>(desc.humidity > 0))
{
    return desc.humidity > 0;
}

/// Prueft ueber Engine-Terrain-API (SFINAE-sicher), ob ein einzelner Kartenpunkt echtes Gruenland (kein Sand/Wueste) ist.
/// Rueckgabe: {konnteExaktGeprueftWerden, istGruenland}
template<typename WorldT, typename AiT>
auto queryExactVitalTileImpl(const WorldT& world, const AiT&, MapPoint pt, ApiPriorityTag<5>)
  -> decltype(static_cast<bool>(world.isVital(pt)), std::pair<bool, bool>{})
{
    return {true, static_cast<bool>(world.isVital(pt))};
}
template<typename WorldT, typename AiT>
auto queryExactVitalTileImpl(const WorldT& world, const AiT&, MapPoint pt, ApiPriorityTag<4>)
  -> decltype(static_cast<bool>(world.IsVital(pt)), std::pair<bool, bool>{})
{
    return {true, static_cast<bool>(world.IsVital(pt))};
}
template<typename WorldT, typename AiT>
auto queryExactVitalTileImpl(const WorldT& world, const AiT&, MapPoint pt, ApiPriorityTag<3>)
  -> decltype(isTerrainDescVitalImpl(world.getDescription().get(world.getNode(pt).t1), ApiPriorityTag<3>{}),
              std::pair<bool, bool>{})
{
    const auto& desc = world.getDescription();
    auto triVital = [&](MapPoint p, bool second) -> bool {
        if(!p.isValid())
            return false;
        const auto& n = world.getNode(p);
        return isTerrainDescVitalImpl(desc.get(second ? n.t2 : n.t1), ApiPriorityTag<3>{});
    };

    // Alle 6 angrenzenden Dreiecke um den Knoten pt muessen fruchtbares Gruenland sein (wie bei nofFarmhand)
    const MapPoint w = world.getNeighbour(pt, Direction::West);
    const MapPoint nw = world.getNeighbour(pt, Direction::NorthWest);
    const MapPoint ne = world.getNeighbour(pt, Direction::NorthEast);
    const bool allSixVital = triVital(pt, false) && triVital(pt, true) && triVital(w, true) && triVital(nw, false)
                             && triVital(nw, true) && triVital(ne, false);
    return {true, allSixVital};
}
template<typename WorldT, typename AiT>
auto queryExactVitalTileImpl(const WorldT& world, const AiT&, MapPoint pt, ApiPriorityTag<2>)
  -> decltype(isTerrainDescVitalImpl(world.GetDescription().get(world.getNode(pt).t1), ApiPriorityTag<3>{}),
              std::pair<bool, bool>{})
{
    const auto& desc = world.GetDescription();
    auto triVital = [&](MapPoint p, bool second) -> bool {
        if(!p.isValid())
            return false;
        const auto& n = world.getNode(p);
        return isTerrainDescVitalImpl(desc.get(second ? n.t2 : n.t1), ApiPriorityTag<3>{});
    };

    const MapPoint w = world.getNeighbour(pt, Direction::West);
    const MapPoint nw = world.getNeighbour(pt, Direction::NorthWest);
    const MapPoint ne = world.getNeighbour(pt, Direction::NorthEast);
    const bool allSixVital = triVital(pt, false) && triVital(pt, true) && triVital(w, true) && triVital(nw, false)
                             && triVital(nw, true) && triVital(ne, false);
    return {true, allSixVital};
}
template<typename WorldT, typename AiT,
         typename ResT = decltype(std::declval<const AiT&>().getSurfaceResource(std::declval<MapPoint>()))>
auto queryExactVitalTileImpl(const WorldT&, const AiT& aii, MapPoint pt, ApiPriorityTag<1>)
  -> decltype(ResT::Plantspace, std::pair<bool, bool>{})
{
    return {true, aii.getSurfaceResource(pt) == ResT::Plantspace};
}
template<typename WorldT, typename AiT>
std::pair<bool, bool> queryExactVitalTileImpl(const WorldT&, const AiT&, MapPoint, ApiPriorityTag<0>)
{
    return {false, false};
}

/// Prueft, ob ein einzelnes Feld echtes bepflanzbares Gruenland ist (kein Sand/Wueste/Strand/Berg)
bool isVitalMeadowTile(const GameWorldBase& gwb, const AIInterface& aii, MapPoint pt)
{
    if(!pt.isValid())
        return false;
    const auto [exactAvailable, isVital] = queryExactVitalTileImpl(gwb, aii, pt, ApiPriorityTag<5>{});
    if(exactAvailable)
        return isVital;
    // Fallback, falls keine direkte Terrain-API verfuegbar ist
    return aii.calcResourceValue(pt, AIResource::Plantspace) >= 24;
}

unsigned getWoodcutterWorkRadius(const GameWorldBase& gwb)
{
    return std::max(4u, nofFarmhand::getWorkRadius(gwb.getGGS(), Job::Woodcutter));
}

unsigned getStonemasonWorkRadius(const GameWorldBase& gwb)
{
    return std::max(4u, nofFarmhand::getWorkRadius(gwb.getGGS(), Job::Stonemason));
}

unsigned getMilitaryRadiusForType(BuildingType bt)
{
    switch(bt)
    {
        case BuildingType::Barracks: return MILITARY_RADIUS[0];
        case BuildingType::Guardhouse: return MILITARY_RADIUS[1];
        case BuildingType::Watchtower: return MILITARY_RADIUS[2];
        case BuildingType::Fortress: return MILITARY_RADIUS[3];
        case BuildingType::Headquarters: return HQ_RADIUS;
        case BuildingType::HarborBuilding: return HARBOR_RADIUS;
        default: return 0u;
    }
}

bool isMineableMountainTerrain(const GameWorldBase& gwb, MapPoint pt)
{
    if(!pt.isValid())
        return false;
    const WorldDescription& desc = gwb.getDescription();
    for(const DescIdx<TerrainDesc> tIdx : gwb.getTerrainsAround(pt))
    {
        if(desc.get(tIdx).getBQ() != TerrainBQ::Mine)
            return false;
    }
    const MapPoint se = gwb.getNeighbour(pt, Direction::SouthEast);
    if(!se.isValid())
        return false;
    return gwb.getNode(se).altitude <= gwb.getNode(pt).altitude + 3u;
}

bool isMountainBlockingTree(const GameWorldBase& gwb, const AIInterface& aii, MapPoint pt)
{
    if(!pt.isValid() || aii.getSurfaceResource(pt) != AISurfaceResource::Wood)
        return false;
    return isMineableMountainTerrain(gwb, pt)
           || isMineableMountainTerrain(gwb, gwb.getNeighbour(pt, Direction::NorthWest));
}

bool isFlatBuildableTerrain(const GameWorldBase& gwb, MapPoint pt)
{
    if(!pt.isValid())
        return false;
    const WorldDescription& desc = gwb.getDescription();
    for(const DescIdx<TerrainDesc> tIdx : gwb.getTerrainsAround(pt))
    {
        if(desc.get(tIdx).getBQ() != TerrainBQ::Castle)
            return false;
    }
    return true;
}

/// Liefert die Anzahl der aktuell auf einer Fahne wartenden Waren (0..8)
unsigned getFlagWareCount(const noFlag* flag)
{
    if(!flag)
        return 0u;
    return queryFlagWareCountImpl(flag, ApiPriorityTag<6>{});
}

/// Prueft, ob zwischen zwei Fahnen bereits ein alternativer Weg (ohne excludedSeg) ueber maxHops existiert
bool hasAlternativePathBetweenFlags(const noFlag* start, const noFlag* goal, const RoadSegment* excludedSeg,
                                    unsigned maxHops)
{
    if(!start || !goal || start == goal)
        return false;

    std::vector<std::pair<const noFlag*, unsigned>> queue;
    std::unordered_set<const noFlag*> visited;
    queue.reserve(24u);
    queue.emplace_back(start, 0u);
    visited.insert(start);

    for(size_t head = 0u; head < queue.size(); ++head)
    {
        const auto [cur, dist] = queue[head];
        if(dist >= maxHops)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = cur->getRoute(dir);
            if(!isRoadToFlag(seg) || seg == excludedSeg)
                continue;
            const noRoadNode* otherNode = (seg->getF1() == cur) ? seg->getF2() : seg->getF1();
            if(!otherNode || otherNode->getGOT() != GO_Type::Flag)
                continue;
            const noFlag* next = static_cast<const noFlag*>(otherNode);
            if(next == goal)
                return true;
            if(visited.insert(next).second)
                queue.emplace_back(next, dist + 1u);
        }
    }
    return false;
}

/// Prueft, ob zwei geplante Strassenabschnitte zur gemeinsamen Zwischenfahne endPos ein Zwischenfeld teilen
bool routesShareIntermediateTile(const GameWorldBase& gwb, MapPoint startA, const std::vector<Direction>& routeA,
                                 MapPoint startB, const std::vector<Direction>& routeB, MapPoint endPos)
{
    std::vector<MapPoint> tilesA;
    tilesA.reserve(routeA.size());
    MapPoint cur = startA;
    for(const Direction dir : routeA)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid() || cur == endPos)
            break;
        tilesA.push_back(cur);
    }

    cur = startB;
    for(const Direction dir : routeB)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid() || cur == endPos)
            break;
        if(cur == startA)
            return true;
        if(std::find(tilesA.begin(), tilesA.end(), cur) != tilesA.end())
            return true;
    }

    return false;
}

/// Berechnet die minimale Anzahl Strassensegmente (Hops) zwischen zwei Fahnen (gekappt bei maxHops)
unsigned getRoadHopsBetweenFlags(const noFlag* start, const noFlag* goal, unsigned maxHops)
{
    if(!start || !goal)
        return maxHops;
    if(start == goal)
        return 0u;

    std::vector<std::pair<const noFlag*, unsigned>> queue;
    std::unordered_set<const noFlag*> visited;
    queue.reserve(32u);
    queue.emplace_back(start, 0u);
    visited.insert(start);

    for(size_t head = 0u; head < queue.size(); ++head)
    {
        const auto [cur, dist] = queue[head];
        if(dist >= maxHops)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = cur->getRoute(dir);
            if(!isRoadToFlag(seg))
                continue;
            const noRoadNode* otherNode = (seg->getF1() == cur) ? seg->getF2() : seg->getF1();
            if(!otherNode || otherNode->getGOT() != GO_Type::Flag)
                continue;
            const noFlag* next = static_cast<const noFlag*>(otherNode);
            if(next == goal)
                return dist + 1u;
            if(visited.insert(next).second)
                queue.emplace_back(next, dist + 1u);
        }
    }
    return maxHops;
}

/// Zaehlt, wie viele grosse Burg-Bauplaetze auf den Zwischenfeldern einer neuen Strasse liegen
unsigned countCastleSpotsOnRoad(const GameWorldBase& gwb, const AIInterface& aii, MapPoint startFlagPos,
                                MapPoint endFlagPos, const std::vector<Direction>& route)
{
    unsigned count = 0u;
    MapPoint cur = startFlagPos;
    for(const Direction dir : route)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid() || cur == endFlagPos)
            break;
        if(aii.getBuildingQuality(cur) == BuildingQuality::Castle)
            ++count;
    }
    return count;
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
struct PathConditionHumanExcludingNode : PathConditionHuman
{
    MapPoint excludedPt;

    PathConditionHumanExcludingNode(const World& world, MapPoint excluded)
        : PathConditionHuman(world), excludedPt(excluded)
    {}

    bool isNodeOk(const MapPoint& pt) const
    {
        if(pt == excludedPt)
            return false;
        return PathConditionHuman::isNodeOk(pt);
    }
};

/// Prueft, ob ein Farmhand das Ziel sowohl bei seiner Suche vom Gebaeudefeld als auch nach dem Hinaustreten
/// von der zugehoerigen Fahne (mit blockiertem Gebaeudefeld) innerhalb der Weglaenge erreichen kann
bool canFarmhandReachTarget(const GameWorldBase& gwb, MapPoint bldPos, MapPoint targetPt, unsigned maxRoute = 20u)
{
    if(!bldPos.isValid() || !targetPt.isValid() || bldPos == targetPt)
        return false;
    if(!gwb.findHumanPath(bldPos, targetPt, maxRoute))
        return false;
    const MapPoint flagPos = gwb.getNeighbour(bldPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return false;
    if(flagPos == targetPt)
        return true;
    return gwb.getFreePathFinder().findPath(flagPos, targetPt, false, maxRoute, nullptr, nullptr, nullptr,
                                            PathConditionHumanExcludingNode(gwb, bldPos));
}

/// Prueft rein anhand sichtbaren Oberflaechen-Terrains analog MapLoader::removeUnusableFishResources,
/// ob ein Wasserfeld ueberhaupt Fisch enthalten kann (kein isolierter 1-Feld-Tuempel)
bool isFishableWaterNode(const GameWorldBase& gwb, MapPoint pt)
{
    if(!pt.isValid() || !gwb.isWaterPoint(pt))
        return false;
    for(const MapPoint nb : gwb.getNeighbours(pt))
    {
        if(nb.isValid() && gwb.isWaterPoint(nb))
            return true;
    }
    return false;
}
} // namespace

// ============================================================================
// 1. KONSTRUKTOR & HAUPTSCHLEIFE
// ============================================================================

SmartFairAI::SmartFairAI(unsigned char playerId, const GameWorldBase& gwb, AI::Level level)
    : AIPlayer(playerId, gwb, level)
{
    subBuildingNote_ = gwb.getNotifications().subscribe<BuildingNote>([this](const BuildingNote& note) {
        if(note.player != aii.getPlayerId() || note.type != BuildingNote::NoRessources || !note.pos.isValid())
            return;
        const unsigned key = static_cast<unsigned>(note.pos.y) * this->gwb.getWidth() + note.pos.x;
        if(note.bld == BuildingType::Quarry)
            notifiedOutOfResourcesQuarries_.insert(key);
        else if(note.bld == BuildingType::Fishery)
            notifiedOutOfResourcesFisheries_.insert(key);
    });
}

void SmartFairAI::runGF(unsigned gf, bool gfisnwf)
{
    currentGF_ = gf;

    if(aii.isDefeated())
        return;

    // Alle Spielbefehle strikt an NWF-Ticks koppeln, damit kein Befehl verworfen wird
    if(!gfisnwf)
        return;

    if(gf >= 10u && aii.getStorehouses().empty())
    {
        aii.Surrender();
        return;
    }

    candidateCacheValid_ = false;
    mainNetworkCacheValid_ = false;
    mainRoadSplitPointsValid_ = false;
    reservedTrainingCastleSpotsValid_ = false;
    validSiteMemo_.clear();
    tickCtx_.reset();

    const unsigned phase = (static_cast<unsigned>(aii.getPlayerId()) * 5u) % 19u;

    updateSawmillConnectivityState(gf);
    applyMilitarySettingsIfNeeded(gf);
    enforceGoldPolicy(gf);
    updateTrackedMines(gf);

    if(gf >= nextConnectGF_)
    {
        ensureBuildingSitesConnected(gf);
        if(nextConnectGF_ <= gf)
            nextConnectGF_ = gf + 15u;
    }

    if(gf >= nextRoadOptGF_)
    {
        optimizeRoadFlags();
        nextRoadOptGF_ = pendingBypass_.has_value() ? (gf + 15u) : (gf + 37u + (gf == 0u ? phase : 0u));
    }

    std::optional<EconomyState> cachedEco;
    const auto getEco = [&]() -> const EconomyState& {
        if(!cachedEco.has_value())
            cachedEco = analyzeEconomy();
        return *cachedEco;
    };

    const EconomyState& initEco = getEco();
    updateWeaponFocusMode(initEco);
    updateEconomyExpansionStage(initEco);
    applyBuildOrderIfNeeded(gf, initEco.connectedFinishedSawmills == 0u || initEco.sawmillEmergency);
    if(!toolSettingsApplied_)
        manageToolProduction(initEco);
    if(!transportSettingsApplied_)
        manageTransportPriorities(initEco);

    // Wartezeit fuer die Ausbildungsburg sofort erfassen (nicht erst alle 50 GF in updateTrainingFortress)
    if(wantsTrainingFortress(initEco) && !hasDedicatedTrainingFortressOrSite())
    {
        if(goldInfraFirstNeededGF_ == 0u)
            goldInfraFirstNeededGF_ = gf;
    } else
    {
        goldInfraFirstNeededGF_ = 0u;
    }

    if(initEco.sawmillEmergency)
    {
        const bool shouldCheckCancel =
          initEco.boards <= SAWMILL_EMERGENCY_CANCEL_BOARDS_THRESHOLD
          && (initEco.needsEmergencySawmillSite || initEco.connectedSawmillSites > 0u || initEco.boards <= 3u);
        const bool shouldThrottleMetalworks = initEco.boards < SAWMILL_EMERGENCY_METALWORKS_PAUSE_BOARDS;

        // Saegewerke duerfen niemals pausiert bleiben (z. B. nach Savegame-Uebernahme)
        for(const nobUsual* sawmill : aii.getBuildings(BuildingType::Sawmill))
        {
            if(sawmill && sawmill->isProductionDisabled())
                aii.SetProductionEnabled(sawmill->getPos(), true);
        }

        // Bei akut knappen Brettern unbegonnene Konkurrenz-Baustellen abbrechen, um Bretter & Bauarbeiter zu retten
        if(shouldCheckCancel && cancelCompetingSitesForSawmillEmergency(initEco))
        {
            cachedEco.reset();
            validSiteMemo_.clear();
            tickCtx_.reset();
        }

        // Schlosserei sofort drosseln, damit keine letzten Bretter fuer sonstige Werkzeuge verbraucht werden
        if(shouldThrottleMetalworks)
            manageToolProduction(getEco());
    }

    if(gf >= nextPlanGF_)
    {
        const EconomyState& planEco = getEco();
        planNextBuilding(planEco);
        unsigned planInterval = 12u;
        if(economyExpansionStage_ >= 3u)
            planInterval = (lastPlannedSiteGF_ == gf || planEco.activeConstructionSites < 10u) ? 4u : 8u;
        else if(economyExpansionStage_ == 2u)
            planInterval = (lastPlannedSiteGF_ == gf || planEco.activeConstructionSites < 9u) ? 6u : 8u;
        else if(economyExpansionStage_ == 1u)
            planInterval = (lastPlannedSiteGF_ == gf || planEco.activeConstructionSites < 7u) ? 8u : 10u;
        nextPlanGF_ = gf + planInterval;
    }

    if(gf >= nextStorehouseGF_)
    {
        manageStorehouses();
        nextStorehouseGF_ = gf + 25u;
    }

    if(gf >= nextMineManageGF_)
    {
        manageMinesAndQuarries(gf);
        nextMineManageGF_ = gf + 47u + (gf == 0u ? ((phase + 7u) % 19u) : 0u);
    }

    if(gf >= nextMilitaryManageGF_)
    {
        const EconomyState& eco = getEco();
        manageMilitaryAndCoins(gf, eco);
        manageCatapults(eco);
        manageArmories(eco);
        manageToolProduction(eco);
        manageTransportPriorities(eco);
        manageCoalAndSurplusConsumers(eco);
        nextMilitaryManageGF_ = gf + 53u + (gf == 0u ? ((phase + 13u) % 19u) : 0u);
    }

    if(gf >= nextAttackGF_)
    {
        evaluateTacticalAttacks();
        nextAttackGF_ = gf + 61u + (gf == 0u ? ((phase + 3u) % 19u) : 0u);
    }

    if(gf >= nextGeologistGF_)
    {
        dispatchGeologists(gf);
        nextGeologistGF_ = gf + 43u + (gf == 0u ? ((phase + 11u) % 19u) : 0u);
    }
}

void SmartFairAI::updateSawmillConnectivityState(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const std::vector<const noFlag*>& mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    for(const noFlag* flag : mainFlags)
    {
        if(flag)
            mainFlagKeys.insert(encode(flag->getPos()));
    }

    std::unordered_set<unsigned> activeDisconnected;
    bool hasConnectedFinished = false;
    bool hasDisconnectedSawmill = false;

    for(const nobUsual* sm : aii.getBuildings(BuildingType::Sawmill))
    {
        if(!sm)
            continue;
        const MapPoint smPos = sm->getPos();
        const MapPoint flagPos = gwb.getNeighbour(smPos, Direction::SouthEast);
        if(flagPos.isValid() && mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
        {
            hasConnectedFinished = true;
            hasEverHadFinishedSawmill_ = true;
        } else
        {
            const unsigned smKey = encode(smPos);
            activeDisconnected.insert(smKey);
            disconnectedSawmillFirstSeenGF_.emplace(smKey, currentGF);
            hasDisconnectedSawmill = true;
        }
    }

    for(auto it = disconnectedSawmillFirstSeenGF_.begin(); it != disconnectedSawmillFirstSeenGF_.end();)
    {
        if(activeDisconnected.find(it->first) == activeDisconnected.end())
            it = disconnectedSawmillFirstSeenGF_.erase(it);
        else
            ++it;
    }

    bool hasDisconnectedSawmillSite = false;
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Sawmill)
            continue;
        const MapPoint flagPos = gwb.getNeighbour(site->getPos(), Direction::SouthEast);
        if(!flagPos.isValid() || mainFlagKeys.find(encode(flagPos)) == mainFlagKeys.end())
            hasDisconnectedSawmillSite = true;
    }

    bool hasDisconnectedStorehouse = false;
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;
        const MapPoint flagPos = gwb.getNeighbour(wh->getPos(), Direction::SouthEast);
        if(!wh->getFlag() || !flagPos.isValid() || mainFlagKeys.find(encode(flagPos)) == mainFlagKeys.end())
        {
            hasDisconnectedStorehouse = true;
            break;
        }
    }

    // Bei abgetrenntem Saegewerk, unverbundener Saegewerk-Baustelle oder abgetrenntem Lagerhaus sofortige Weganbindung erzwingen
    if((!hasConnectedFinished && hasDisconnectedSawmill) || hasDisconnectedSawmillSite || hasDisconnectedStorehouse)
        nextConnectGF_ = std::min(nextConnectGF_, currentGF);
}

bool SmartFairAI::cancelCompetingSitesForSawmillEmergency(const EconomyState& eco)
{
    if(!eco.sawmillEmergency || eco.connectedFinishedSawmills > 0u
       || eco.boards > SAWMILL_EMERGENCY_CANCEL_BOARDS_THRESHOLD)
    {
        return false;
    }

    bool cancelledAny = false;
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;

        const BuildingType bt = site->getBuildingType();
        if(bt == BuildingType::Sawmill)
            continue;

        // Den allerersten Holzfaeller nur bei absolutem Bretter-Notstand (<= 2) abbrechen
        if(bt == BuildingType::Woodcutter && eco.woodcutters <= 1u && eco.boards >= 4u)
            continue;

        const unsigned deliveredBoards =
          static_cast<unsigned>(site->getBoards()) + static_cast<unsigned>(site->getUsedBoards());
        const unsigned deliveredStones =
          static_cast<unsigned>(site->getStones()) + static_cast<unsigned>(site->getUsedStones());
        const unsigned totalNeededBoards = BUILDING_COSTS[bt].boards;

        bool shouldCancel = false;
        if(deliveredBoards == 0u && deliveredStones == 0u)
        {
            // Verlustfreier Abbruch: gibt bestellte Bretter auf dem Transportweg & Bauarbeiter sofort frei
            shouldCancel = true;
        } else if(eco.boards <= 3u && deliveredBoards == 0u && totalNeededBoards > 0u)
        {
            // Keine Bretter verloren, verhindert aber Abfluss der letzten Bretter waehrend der Planierzeit
            shouldCancel = true;
        } else if(eco.boards <= 2u && deliveredBoards < totalNeededBoards)
        {
            // Letzte Rettung vor dauerhaftem Bretter-Deadlock (< 2 Bretter ohne Saegewerk)
            shouldCancel = true;
        }

        if(shouldCancel)
        {
            aii.DestroyBuilding(site->getPos());
            cancelledAny = true;
        }
    }

    return cancelledAny;
}

// ============================================================================
// 2. WIRTSCHAFTSANALYSE & ENGPASSGESTEUERTE BAUPRIORISIERUNG
// ============================================================================

SmartFairAI::EconomyState SmartFairAI::analyzeEconomy() const
{
    EconomyState eco;
    const Inventory& inv = aii.getInventory();

    eco.boards = inv.goods[GoodType::Boards];
    unsigned stonesInCatapults = 0u;
    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(catapult)
            stonesInCatapults += static_cast<unsigned>(catapult->getNumWares(0));
    }
    eco.stones = (inv.goods[GoodType::Stones] > stonesInCatapults) ? (inv.goods[GoodType::Stones] - stonesInCatapults) : 0u;
    eco.coal = inv.goods[GoodType::Coal];
    eco.ironOre = inv.goods[GoodType::IronOre];
    eco.iron = inv.goods[GoodType::Iron];
    eco.gold = inv.goods[GoodType::Gold];
    eco.coins = inv.goods[GoodType::Coins];
    eco.beer = inv.goods[GoodType::Beer];
    eco.grain = inv.goods[GoodType::Grain];
    eco.foodTotal = inv.goods[GoodType::Bread] + inv.goods[GoodType::Fish] + inv.goods[GoodType::Meat];

    // Echte freie Soldaten sowie Waffen und verfuegbare Bausteine direkt ueber alle Lagerhaeuser/HQ summieren
    constexpr std::array<Job, 5> soldierJobs = {
      Job::Private, Job::PrivateFirstClass, Job::Sergeant, Job::Officer, Job::General};

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;

        for(unsigned r = 0u; r < 5u; ++r)
            eco.hqByRank[r] += wh->getNumRealFigures(soldierJobs[r]);

        eco.warehouseBoards += wh->getNumRealWares(GoodType::Boards);
        eco.warehouseStones += wh->getNumRealWares(GoodType::Stones);
        eco.hqSwords += wh->getNumRealWares(GoodType::Sword);
        eco.hqShields += wh->getNumRealWares(GoodType::ShieldRomans) + wh->getNumRealWares(GoodType::ShieldVikings)
                         + wh->getNumRealWares(GoodType::ShieldAfricans)
                         + wh->getNumRealWares(GoodType::ShieldJapanese);
    }

    eco.hqPrivates = eco.hqByRank[0];
    eco.hqNonGenerals = eco.hqByRank[0] + eco.hqByRank[1] + eco.hqByRank[2] + eco.hqByRank[3];
    eco.hqGenerals = eco.hqByRank[4];
    eco.totalNonGenerals = inv.people[Job::Private] + inv.people[Job::PrivateFirstClass]
                           + inv.people[Job::Sergeant] + inv.people[Job::Officer];
    eco.totalGenerals = inv.people[Job::General];

    eco.woodcutters = static_cast<unsigned>(aii.getBuildings(BuildingType::Woodcutter).size());

    // Saegewerke strikt nach echter Anbindung ans Haupt-Wegenetz (HQ, bzw. Lagerhaus falls HQ fehlt) bewerten
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    const std::vector<const noFlag*>& mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    for(const noFlag* flag : mainFlags)
    {
        if(flag)
            mainFlagKeys.insert(encode(flag->getPos()));
    }

    unsigned graceDisconnectedFinishedSawmills = 0u;
    for(const nobUsual* sm : aii.getBuildings(BuildingType::Sawmill))
    {
        if(!sm)
            continue;
        const MapPoint flagPos = gwb.getNeighbour(sm->getPos(), Direction::SouthEast);
        if(flagPos.isValid() && mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
        {
            ++eco.connectedFinishedSawmills;
        } else
        {
            const auto it = disconnectedSawmillFirstSeenGF_.find(encode(sm->getPos()));
            const unsigned discAge =
              (it != disconnectedSawmillFirstSeenGF_.end() && currentGF_ >= it->second) ? (currentGF_ - it->second) : 0u;
            if(discAge < SAWMILL_DISCONNECT_GRACE_GF)
                ++graceDisconnectedFinishedSawmills;
        }
    }

    for(const nobUsual* wc : aii.getBuildings(BuildingType::Woodcutter))
    {
        if(!wc)
            continue;
        const MapPoint flagPos = gwb.getNeighbour(wc->getPos(), Direction::SouthEast);
        if(flagPos.isValid() && mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end())
            ++eco.connectedFinishedWoodcutters;
    }

    eco.foresters = static_cast<unsigned>(aii.getBuildings(BuildingType::Forester).size());
    eco.quarries = static_cast<unsigned>(aii.getBuildings(BuildingType::Quarry).size());
    eco.workingQuarries = 0u;
    for(const nobUsual* quarry : aii.getBuildings(BuildingType::Quarry))
    {
        if(!quarry || quarry->isProductionDisabled())
            continue;
        const unsigned qKey = encode(quarry->getPos());
        if(quarry->isOutOfResources() || notifiedOutOfResourcesQuarries_.count(qKey) != 0u)
            continue;
        if(quarry->getProductivity() > 0u)
        {
            ++eco.workingQuarries;
            continue;
        }
        const auto bIt = buildingFirstSeenGF_.find(qKey);
        const bool isFreshBuilding =
          (bIt == buildingFirstSeenGF_.end()) || (currentGF_ >= bIt->second && (currentGF_ - bIt->second) < 600u);
        if(!quarry->hasWorker())
        {
            const bool waitingForWorker =
              (bIt == buildingFirstSeenGF_.end()) || (currentGF_ >= bIt->second && (currentGF_ - bIt->second) < 1200u);
            if(waitingForWorker)
                ++eco.workingQuarries;
            continue;
        }
        const auto wIt = workerFirstSeenGF_.find(qKey);
        const bool isFreshWorker =
          (wIt == workerFirstSeenGF_.end()) || (currentGF_ >= wIt->second && (currentGF_ - wIt->second) < 600u);
        if(isFreshBuilding || isFreshWorker)
            ++eco.workingQuarries;
    }

    eco.fisheries = static_cast<unsigned>(aii.getBuildings(BuildingType::Fishery).size());
    eco.hunters = static_cast<unsigned>(aii.getBuildings(BuildingType::Hunter).size());
    eco.farms = static_cast<unsigned>(aii.getBuildings(BuildingType::Farm).size());
    eco.wells = static_cast<unsigned>(aii.getBuildings(BuildingType::Well).size());
    eco.mills = static_cast<unsigned>(aii.getBuildings(BuildingType::Mill).size());
    eco.bakeries = static_cast<unsigned>(aii.getBuildings(BuildingType::Bakery).size());
    eco.pigFarms = static_cast<unsigned>(aii.getBuildings(BuildingType::PigFarm).size());
    eco.slaughterhouses = static_cast<unsigned>(aii.getBuildings(BuildingType::Slaughterhouse).size());
    eco.finishedFisheries = eco.fisheries;
    eco.finishedHunters = eco.hunters;
    eco.finishedFarms = eco.farms;
    eco.finishedWells = eco.wells;
    eco.finishedMills = eco.mills;
    eco.finishedBakeries = eco.bakeries;
    eco.finishedPigFarms = eco.pigFarms;
    eco.finishedSlaughterhouses = eco.slaughterhouses;
    eco.breweries = static_cast<unsigned>(aii.getBuildings(BuildingType::Brewery).size());
    eco.donkeyBreeders = static_cast<unsigned>(aii.getBuildings(DONKEY_BREEDER_TYPE).size());

    eco.coalMines = static_cast<unsigned>(aii.getBuildings(BuildingType::CoalMine).size());
    eco.ironMines = static_cast<unsigned>(aii.getBuildings(BuildingType::IronMine).size());
    eco.graniteMines = static_cast<unsigned>(aii.getBuildings(BuildingType::GraniteMine).size());
    eco.goldMines = static_cast<unsigned>(aii.getBuildings(BuildingType::GoldMine).size());
    eco.productiveMines = 0u;
    for(const BuildingType mt :
        {BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GraniteMine, BuildingType::GoldMine})
    {
        for(const nobUsual* mine : aii.getBuildings(mt))
        {
            if(mine && !mine->isProductionDisabled() && mine->getProductivity() > 0u)
                ++eco.productiveMines;
        }
    }
    eco.ironSmelters = static_cast<unsigned>(aii.getBuildings(BuildingType::Ironsmelter).size());
    eco.metalworks = static_cast<unsigned>(aii.getBuildings(BuildingType::Metalworks).size());
    eco.armories = static_cast<unsigned>(aii.getBuildings(BuildingType::Armory).size());
    eco.mints = static_cast<unsigned>(aii.getBuildings(BuildingType::Mint).size());

    eco.catapults = static_cast<unsigned>(aii.getBuildings(BuildingType::Catapult).size());
    eco.storehouses = static_cast<unsigned>(aii.getStorehouses().size());

    // Fertige Wachtuerme und Burgen korrekt ueber getMilitaryBuildings() zaehlen
    eco.watchtowers = 0u;
    eco.fortresses = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        if(mil->getBuildingType() == BuildingType::Watchtower)
            ++eco.watchtowers;
        else if(mil->getBuildingType() == BuildingType::Fortress)
            ++eco.fortresses;
    }

    eco.militaryBuildings = static_cast<unsigned>(aii.getMilitaryBuildings().size());
    eco.activeConstructionSites = static_cast<unsigned>(aii.getBuildingSites().size());

    eco.connectedWoodcutters = eco.connectedFinishedWoodcutters;
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType bt = site->getBuildingType();
        switch(bt)
        {
            case BuildingType::Woodcutter:
            {
                ++eco.woodcutters;
                const MapPoint flagPos = gwb.getNeighbour(site->getPos(), Direction::SouthEast);
                const bool siteConnected =
                  flagPos.isValid() && mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end();
                const unsigned siteKey = encode(site->getPos());
                const auto unconnIt = unconnectedSiteFirstSeenGF_.find(siteKey);
                const unsigned unconnAge =
                  (unconnIt != unconnectedSiteFirstSeenGF_.end() && currentGF_ >= unconnIt->second)
                    ? (currentGF_ - unconnIt->second)
                    : 0u;
                const bool withinFreshGrace =
                  (unconnIt == unconnectedSiteFirstSeenGF_.end()) || (unconnAge <= SAWMILL_SITE_FRESH_GRACE_GF);
                if(siteConnected || withinFreshGrace)
                    ++eco.connectedWoodcutters;
                break;
            }
            case BuildingType::Sawmill:
            {
                const MapPoint flagPos = gwb.getNeighbour(site->getPos(), Direction::SouthEast);
                const bool siteConnected =
                  flagPos.isValid() && mainFlagKeys.find(encode(flagPos)) != mainFlagKeys.end();
                const unsigned siteKey = encode(site->getPos());
                const auto unconnIt = unconnectedSiteFirstSeenGF_.find(siteKey);
                const unsigned unconnAge =
                  (unconnIt != unconnectedSiteFirstSeenGF_.end() && currentGF_ >= unconnIt->second)
                    ? (currentGF_ - unconnIt->second)
                    : 0u;
                const bool withinFreshGrace =
                  (unconnIt == unconnectedSiteFirstSeenGF_.end()) || (unconnAge <= SAWMILL_SITE_FRESH_GRACE_GF);
                if(siteConnected || withinFreshGrace)
                    ++eco.connectedSawmillSites;
                break;
            }
            case BuildingType::Forester: ++eco.foresters; break;
            case BuildingType::Quarry:
                ++eco.quarries;
                ++eco.workingQuarries;
                break;
            case BuildingType::Fishery: ++eco.fisheries; break;
            case BuildingType::Hunter: ++eco.hunters; break;
            case BuildingType::Farm: ++eco.farms; break;
            case BuildingType::Well: ++eco.wells; break;
            case BuildingType::Mill: ++eco.mills; break;
            case BuildingType::Bakery: ++eco.bakeries; break;
            case BuildingType::PigFarm: ++eco.pigFarms; break;
            case BuildingType::Slaughterhouse: ++eco.slaughterhouses; break;
            case BuildingType::Brewery: ++eco.breweries; break;
            case DONKEY_BREEDER_TYPE: ++eco.donkeyBreeders; break;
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
                ++eco.activeMilitaryExpansionSites;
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

    eco.sawmills = eco.connectedFinishedSawmills + eco.connectedSawmillSites;
    const bool hasFinishedOrGraceSawmill =
      (eco.connectedFinishedSawmills > 0u) || (graceDisconnectedFinishedSawmills > 0u);
    eco.sawmillEmergency =
      (eco.connectedFinishedSawmills == 0u)
      && (hasEverHadFinishedSawmill_ || eco.boards < 10u || eco.connectedSawmillSites == 0u);
    eco.needsEmergencySawmillSite =
      eco.sawmillEmergency && !hasFinishedOrGraceSawmill && (eco.connectedSawmillSites == 0u);
    eco.needsEmergencyWoodcutter =
      (eco.connectedWoodcutters == 0u && eco.woodcutters > 0u
       && (eco.connectedFinishedSawmills > 0u || eco.connectedSawmillSites > 0u));

    // Echter Werkzeugmangel: prueft exakt, ob die Zahl unbesetzter Fachkraft-Slots den aktuellen Werkzeugbestand uebersteigt
    const auto calcDeficit = [](unsigned required, unsigned workers) -> unsigned {
        return (required > workers) ? (required - workers) : 0u;
    };

    const unsigned totalMines = eco.getTotalMines();
    const unsigned pickAxeNeed = calcDeficit(totalMines, inv.people[Job::Miner])
                                 + calcDeficit(eco.quarries, inv.people[Job::Stonemason]);
    const unsigned crucibleNeed = calcDeficit(eco.ironSmelters, inv.people[Job::IronFounder])
                                  + calcDeficit(eco.mints, inv.people[Job::Minter]);
    const unsigned desiredBuilders = getDesiredBuilderCount(eco);
    const unsigned desiredGeologists = hasAnyOwnedMineSpot() ? ((eco.militaryBuildings >= 4u) ? 2u : 1u) : 0u;
    const unsigned hammerNeed = calcDeficit(desiredBuilders, inv.people[Job::Builder])
                                + calcDeficit(desiredGeologists, inv.people[Job::Geologist]);

    const unsigned requiredSawmills = std::max(eco.sawmills, eco.sawmillEmergency ? 1u : 0u);
    const bool missingPickAxe = (inv.goods[GoodType::PickAxe] < pickAxeNeed);
    const bool missingAxe = (inv.goods[GoodType::Axe] < calcDeficit(eco.woodcutters, inv.people[Job::Woodcutter]));
    const bool missingSaw = (inv.goods[GoodType::Saw] < calcDeficit(requiredSawmills, inv.people[Job::Carpenter]));
    const bool missingShovel = (inv.goods[GoodType::Shovel] < calcDeficit(eco.foresters, inv.people[Job::Forester]));
    const bool missingScythe = (inv.goods[GoodType::Scythe] < calcDeficit(eco.farms, inv.people[Job::Farmer]));
    const bool missingBow = (inv.goods[GoodType::Bow] < calcDeficit(eco.hunters, inv.people[Job::Hunter]));
    const bool missingRollingpin =
      (inv.goods[GoodType::Rollingpin] < calcDeficit(eco.bakeries, inv.people[Job::Baker]));
    const bool missingCleaver =
      (inv.goods[GoodType::Cleaver] < calcDeficit(eco.slaughterhouses, inv.people[Job::Butcher]));
    const bool missingCrucible = (inv.goods[GoodType::Crucible] < crucibleNeed);
    const bool missingTongs = (inv.goods[GoodType::Tongs] < calcDeficit(eco.armories, inv.people[Job::Armorer]));
    const bool missingHammer = (inv.goods[GoodType::Hammer] < hammerNeed);

    eco.toolShortage = missingPickAxe || missingAxe || missingSaw || missingShovel || missingScythe || missingBow
                       || missingRollingpin || missingCleaver || missingCrucible || missingTongs || missingHammer;

    return eco;
}

void SmartFairAI::updateWeaponFocusMode(const EconomyState& eco)
{
    unsigned trainableNonGenerals = eco.hqNonGenerals;
    for(const nobMilitary* trainingFort : findTrainingFortresses())
    {
        if(!trainingFort || trainingFort->isNewBuilt() || trainingFort->isBeingCaptured())
            continue;
        for(const nofPassiveSoldier& soldier : trainingFort->getTroops())
        {
            if(static_cast<unsigned>(soldier.getRank()) < 4u)
                ++trainableNonGenerals;
        }
    }
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isNewBuilt() || mil->isBeingCaptured() || isTrainingFortress(mil))
            continue;
        if(!isFrontlineBuilding(mil->getPos()))
            continue;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            if(static_cast<unsigned>(soldier.getRank()) < 4u)
                ++trainableNonGenerals;
        }
    }

    const bool prevFocus = allGeneralsWeaponFocus_;
    if(!allGeneralsWeaponFocus_)
    {
        if(!hasEverEnteredWeaponFocus_)
        {
            const bool noTrainableLeft = (trainableNonGenerals == 0u && eco.totalGenerals >= 8u);
            const bool mostlyTrainedWithPipeline =
              (eco.totalGenerals >= 16u && eco.hqNonGenerals <= 8u && trainableNonGenerals <= 14u
               && (eco.coins >= 4u || hasActiveTrainingPipeline()));
            const bool largeGeneralArmy = (eco.totalGenerals >= 24u && eco.hqNonGenerals <= 12u);
            if(noTrainableLeft || mostlyTrainedWithPipeline || largeGeneralArmy)
            {
                allGeneralsWeaponFocus_ = true;
                hasEverEnteredWeaponFocus_ = true;
            }
        } else if(eco.totalGenerals >= 8u
                  && (trainableNonGenerals <= 4u || (eco.hqNonGenerals <= 6u && eco.coins >= 6u)))
        {
            allGeneralsWeaponFocus_ = true;
        }
    } else if(trainableNonGenerals >= 14u && eco.coins <= 2u)
    {
        allGeneralsWeaponFocus_ = false;
    }

    if(allGeneralsWeaponFocus_ && !prevFocus)
    {
        nextMineManageGF_ = std::min(nextMineManageGF_, currentGF_);
        nextPlanGF_ = std::min(nextPlanGF_, currentGF_);
        nextMilitaryManageGF_ = std::min(nextMilitaryManageGF_, currentGF_);
    }
}

void SmartFairAI::updateEconomyExpansionStage(const EconomyState& eco)
{
    unsigned desiredStage = economyExpansionStage_;
    if(desiredStage < 1u
       && ((eco.getOreMines() >= ECO_STAGE1_TRIGGER_ORE_MINES
            && eco.finishedFarms >= ECO_STAGE1_TRIGGER_FINISHED_FARMS)
           || (eco.productiveMines >= ECO_STAGE1_TRIGGER_PRODUCTIVE_MINES
               && (eco.ironSmelters >= 1u || eco.finishedFarms >= 2u))
           || (allGeneralsWeaponFocus_ && eco.getOreMines() >= ECO_STAGE1_TRIGGER_ORE_MINES)))
    {
        desiredStage = 1u;
    }
    if(desiredStage < 2u
       && (eco.productiveMines >= ECO_STAGE2_TRIGGER_PRODUCTIVE_MINES
           || (eco.getOreMines() >= ECO_STAGE2_TRIGGER_ORE_MINES
               && eco.finishedFarms >= ECO_STAGE2_TRIGGER_FINISHED_FARMS)
           || (allGeneralsWeaponFocus_ && eco.productiveMines >= 4u)))
    {
        desiredStage = 2u;
    }
    if(desiredStage < 3u
       && (eco.productiveMines >= ECO_STAGE3_TRIGGER_PRODUCTIVE_MINES
           || (eco.getOreMines() >= ECO_STAGE3_TRIGGER_ORE_MINES
               && eco.finishedFarms >= ECO_STAGE3_TRIGGER_FINISHED_FARMS)
           || (allGeneralsWeaponFocus_ && eco.productiveMines >= 6u)))
    {
        desiredStage = 3u;
    }

    if(desiredStage > economyExpansionStage_)
    {
        economyExpansionStage_ = desiredStage;
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        nextPlanGF_ = std::min(nextPlanGF_, currentGF_);
        nextMilitaryManageGF_ = std::min(nextMilitaryManageGF_, currentGF_);
    }

    if(!secondTrainingFortUnlocked_ && eco.productiveMines >= SECOND_TRAINING_FORT_TRIGGER_PRODUCTIVE_MINES
       && (wantsTrainingFortress(eco) || hasMintOrSite()))
    {
        secondTrainingFortUnlocked_ = true;
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        nextPlanGF_ = std::min(nextPlanGF_, currentGF_);
        nextMilitaryManageGF_ = std::min(nextMilitaryManageGF_, currentGF_);
    }

    if(economyExpansionStage_ > expansionToolWaveOrdered_ && !aii.getBuildings(BuildingType::Metalworks).empty())
        manageToolProduction(eco);
}

unsigned SmartFairAI::getEconomyExpansionStage() const
{
    return economyExpansionStage_;
}

unsigned SmartFairAI::getDesiredBuilderCount(const EconomyState& eco) const
{
    if(economyExpansionStage_ >= 3u)
        return std::min(10u, std::max(9u, eco.activeConstructionSites));
    if(economyExpansionStage_ == 2u)
        return std::min(9u, std::max(8u, eco.activeConstructionSites));
    if(economyExpansionStage_ == 1u)
        return std::min(7u, std::max(6u, eco.activeConstructionSites));
    if(eco.activeConstructionSites >= 6u)
        return 5u;
    if(eco.activeConstructionSites >= 5u)
        return 4u;
    if(eco.activeConstructionSites >= 4u)
        return 3u;
    if(eco.activeConstructionSites >= 2u)
        return 2u;
    return (eco.activeConstructionSites > 0u) ? 1u : 0u;
}

unsigned SmartFairAI::getTotalToolsOrdered() const
{
    const GamePlayer& self = gwb.getPlayer(aii.getPlayerId());
    unsigned total = 0u;
    for(const auto tool : helpers::EnumRange<Tool>{})
        total += self.getToolsOrdered(tool);
    return total;
}

unsigned SmartFairAI::getTargetBreadChains() const
{
    if(economyExpansionStage_ >= 2u)
        return TARGET_BREAD_CHAINS + STAGE2_EXTRA_BREAD_CHAINS;
    if(economyExpansionStage_ == 1u)
        return TARGET_BREAD_CHAINS + 1u;
    return TARGET_BREAD_CHAINS;
}

unsigned SmartFairAI::getTargetMeatChains() const
{
    if(economyExpansionStage_ >= 3u)
        return TARGET_MEAT_CHAINS + STAGE2_EXTRA_MEAT_CHAINS;
    if(economyExpansionStage_ == 2u)
        return TARGET_MEAT_CHAINS + 1u;
    return TARGET_MEAT_CHAINS;
}

unsigned SmartFairAI::getMaxFarms() const
{
    if(economyExpansionStage_ >= 3u)
        return MAX_FARMS + STAGE2_EXTRA_FARMS;
    if(economyExpansionStage_ == 2u)
        return MAX_FARMS + 4u;
    if(economyExpansionStage_ == 1u)
        return MAX_FARMS + 2u;
    return MAX_FARMS;
}

unsigned SmartFairAI::getMaxWells(const EconomyState& eco) const
{
    const unsigned wellCap = (economyExpansionStage_ >= 3u)
                               ? 16u
                               : ((economyExpansionStage_ == 2u) ? 13u : ((economyExpansionStage_ == 1u) ? 10u : 8u));
    const unsigned needed = std::max(eco.mills, eco.bakeries) + std::max(eco.pigFarms, eco.slaughterhouses)
                            + eco.breweries + eco.donkeyBreeders;
    return std::min(wellCap, needed);
}

unsigned SmartFairAI::getTargetGoldMines() const
{
    return allGeneralsWeaponFocus_ ? WEAPON_TARGET_GOLD_MINES : NORMAL_TARGET_GOLD_MINES;
}

unsigned SmartFairAI::getTargetIronMines() const
{
    const unsigned base = allGeneralsWeaponFocus_ ? WEAPON_TARGET_IRON_MINES : NORMAL_TARGET_IRON_MINES;
    const unsigned extra = (economyExpansionStage_ >= 3u)
                             ? STAGE2_EXTRA_IRON_MINES
                             : ((economyExpansionStage_ == 2u) ? 2u : ((economyExpansionStage_ == 1u) ? 1u : 0u));
    return base + extra;
}

unsigned SmartFairAI::getTargetCoalMines() const
{
    const unsigned base = allGeneralsWeaponFocus_ ? WEAPON_TARGET_COAL_MINES : NORMAL_TARGET_COAL_MINES;
    const unsigned extra = (economyExpansionStage_ >= 3u)
                             ? STAGE2_EXTRA_COAL_MINES
                             : ((economyExpansionStage_ == 2u) ? 4u : ((economyExpansionStage_ == 1u) ? 2u : 0u));
    return base + extra;
}

unsigned SmartFairAI::getMaxGraniteMines() const
{
    const unsigned base = allGeneralsWeaponFocus_ ? WEAPON_MAX_GRANITE_MINES : NORMAL_MAX_GRANITE_MINES;
    return (economyExpansionStage_ >= 2u) ? std::max(base, 2u) : base;
}

unsigned SmartFairAI::getMaxOreMines() const
{
    return getTargetGoldMines() + getTargetIronMines() + getTargetCoalMines();
}

unsigned SmartFairAI::getMaxTotalMines() const
{
    return getMaxOreMines() + getMaxGraniteMines();
}

unsigned SmartFairAI::getTargetMineCount(BuildingType bt) const
{
    switch(bt)
    {
        case BuildingType::CoalMine: return getTargetCoalMines();
        case BuildingType::IronMine: return getTargetIronMines();
        case BuildingType::GoldMine: return getTargetGoldMines();
        case BuildingType::GraniteMine: return getMaxGraniteMines();
        default: return 0u;
    }
}

unsigned SmartFairAI::getMaxMints() const
{
    const unsigned desired = allGeneralsWeaponFocus_ ? WEAPON_MAX_MINTS : NORMAL_MAX_MINTS;
    return std::min(desired, HARD_MAX_MINTS);
}

unsigned SmartFairAI::getTargetBreweries() const
{
    if(economyExpansionStage_ >= 3u)
        return allGeneralsWeaponFocus_ ? STAGE2_WEAPON_TARGET_BREWERIES : STAGE2_NORMAL_TARGET_BREWERIES;
    if(economyExpansionStage_ == 2u)
        return allGeneralsWeaponFocus_ ? 3u : 2u;
    return allGeneralsWeaponFocus_ ? WEAPON_TARGET_BREWERIES : NORMAL_TARGET_BREWERIES;
}

std::optional<SmartFairAI::BuildRequest> SmartFairAI::selectNextBuildingType(const EconomyState& eco) const
{
    const auto canPlace = [&](BuildingType bt, MilitaryRole role = MilitaryRole::Any, bool clearingWc = false) {
        return hasValidSiteForBuilding(bt, eco, role, clearingWc);
    };

    // Absolute Notfall-Prioritaet: Kein ans Haupt-Wegenetz (HQ/Lagerhaus) angebundenes fertiges Saegewerk vorhanden!
    if(eco.sawmillEmergency)
    {
        // Nur beim allerersten Spielstart mit ausreichend Start-Brettern den 1. Holzfaeller unmittelbar vorziehen
        if(!hasEverHadFinishedSawmill_ && eco.woodcutters == 0u && eco.boards >= 6u
           && canPlace(BuildingType::Woodcutter))
        {
            return BuildRequest{BuildingType::Woodcutter};
        }

        if(eco.needsEmergencySawmillSite)
        {
            if(canPlace(BuildingType::Sawmill))
                return BuildRequest{BuildingType::Sawmill};
            // Kein geeigneter Platz gefunden: strikter Baustopp, niemals durchfallen und Bretter verschwenden
            return std::nullopt;
        }

        // Saegewerk-Baustelle steht bereits (oder abgetrenntes Saegewerk ist in kurzer Reconnect-Frist):
        // strikter Baustopp fuer alle anderen Gebaeude bis wieder ein verbundenes Saegewerk arbeitet
        if(eco.connectedWoodcutters == 0u && eco.boards >= 6u && canPlace(BuildingType::Woodcutter))
            return BuildRequest{BuildingType::Woodcutter};

        return std::nullopt;
    }

    // Wenn das HQ-Netz zwar ein Saegewerk besitzt, aber alle Holzfaeller in einem abgeschnittenen Gebietsteil liegen,
    // sofort einen Holzfaeller im HQ-Hauptnetz nachbauen, damit die Bretterproduktion nicht zum Erliegen kommt
    if(eco.needsEmergencyWoodcutter && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};

    const bool hasMint = hasMintOrSite();
    const bool claimableGold = hasClaimableGoldForInfra();
    const bool trainingFortWanted = wantsTrainingFortress(eco);
    const bool needTrainingFortNow = trainingFortWanted && !hasDedicatedTrainingFortressOrSite();
    const bool savingForTrainingFort = needTrainingFortNow && !hasRealTrainingFortress();
    // Wachstuben (3 Steine) im Frieden nur bei echtem Stein-Ueberschuss und fertiger Ausbildungsburg-Planung bauen;
    // ansonsten guenstige Baracken (0 Steine) fuer normale Gebiets-Expansion nutzen
    const bool allowPeaceGuardhouse = (!savingForTrainingFort && eco.stones >= 10u && eco.boards >= 6u);

    // 1A: Falls eine Ausbildungsburg gebraucht wird und im Hinterland kein Platz frei ist,
    //     direkt eine Grenz-Ausbildungsburg statt einer Baracke/Wachstube bauen
    const auto tryBorderTrainingFortress = [&]() -> std::optional<BuildRequest> {
        if(shouldBuildBorderTrainingFortress(eco))
            return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBorderExpansion};
        return std::nullopt;
    };

    const auto selectOffensivePushBuilding = [&]() -> std::optional<BuildRequest> {
        // 2B: Bei Feindvorstoss mit stabiler Wirtschaft direkt eine Burg oder sonst guenstige Wachstube/Baracke setzen
        //     (keine teuren Wegwerf-Wachtuerme fuer laufende Vorstoss-Expansion)
        if(eco.stones >= 7u && eco.boards >= 5u && !hasActiveFrontFortressSite()
           && countFrontFortresses(true) < getMaxFrontFortresses(eco)
           && hasTroopReserveForNewStronghold(eco, BuildingType::Fortress)
           && canPlace(BuildingType::Fortress, MilitaryRole::OffensiveExpansion))
        {
            return BuildRequest{BuildingType::Fortress, MilitaryRole::OffensiveExpansion};
        }
        if(!savingForTrainingFort && eco.stones >= 6u && eco.boards >= 4u
           && canPlace(BuildingType::Guardhouse, MilitaryRole::OffensiveExpansion))
        {
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::OffensiveExpansion};
        }
        if(canPlace(BuildingType::Barracks, MilitaryRole::OffensiveExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::OffensiveExpansion};
        return std::nullopt;
    };

    // Stufe 1: Autarke Grund-Bauwirtschaft (Holz & Stein)
    if(eco.woodcutters < 1 && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.sawmills < 1 && canPlace(BuildingType::Sawmill))
        return BuildRequest{BuildingType::Sawmill};
    if(eco.woodcutters < 2 && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.quarries < 1 && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};

    const unsigned desiredQuarries = getDesiredQuarries(eco);
    const unsigned accessibleGranite = getAccessibleGraniteCount();
    if(accessibleGranite >= 10u && eco.quarries < std::min(desiredQuarries, 2u) && eco.boards >= 4u
       && canPlace(BuildingType::Quarry))
    {
        return BuildRequest{BuildingType::Quarry};
    }

    // Zwingende Kopplung: Sobald eine Muenzpraegerei existiert/im Bau ist und noch keine Ausbildungsburg steht,
    // die Ausbildungsburg sofort ohne Rohstoff- oder Rodungsverzoegerung noch vor Expansion & Foerster setzen
    if(hasMint && !hasDedicatedTrainingFortressOrSite())
    {
        if(hasValidBacklandFortressSite(eco))
            return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBackland};
        if(hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingBorderExpansion))
            return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBorderExpansion};
        if(!hasRealTrainingFortress()
           && hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingFallback))
        {
            return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingFallback};
        }
        if(!hasAnyCastleSpot() && !hasTrainingWatchtowerOrSite()
           && hasValidSiteForBuilding(BuildingType::Watchtower, eco, MilitaryRole::TrainingFallback))
        {
            return BuildRequest{BuildingType::Watchtower, MilitaryRole::TrainingFallback};
        }
    }

    const unsigned targetGoldMines = getTargetGoldMines();
    const unsigned targetIronMines = getTargetIronMines();
    const unsigned maxGraniteMines = getMaxGraniteMines();
    const unsigned excessIronForFallback =
      (!allGeneralsWeaponFocus_ && eco.ironMines > targetIronMines) ? (eco.ironMines - targetIronMines) : 0u;
    const unsigned maxOreMines = getMaxOreMines() + excessIronForFallback;
    const unsigned maxTotalMines = getMaxTotalMines() + excessIronForFallback;

    // Allererstes Goldvorkommen sofort erschliessen (0 Steine, noch vor Foerster & 4er-Erstexpansion)
    if(eco.goldMines < 1u && targetGoldMines >= 1u && eco.getOreMines() < maxOreMines
       && eco.getTotalMines() < maxTotalMines && canPlace(BuildingType::GoldMine))
    {
        return BuildRequest{BuildingType::GoldMine};
    }

    // Zwingende Granitmine: wenn keine Steine mehr erreichbar/verfuegbar sind (ohne Katapult-Steine)
    if(needsEmergencyGraniteMine(eco) && canPlace(BuildingType::GraniteMine))
        return BuildRequest{BuildingType::GraniteMine};

    if(eco.foresters < 1 && canPlace(BuildingType::Forester))
        return BuildRequest{BuildingType::Forester};

    // Erste Grenzerweiterung zuegig (bis zu 2 parallel, 3A) in alle Richtungen (mit Berg-Bevorzugung)
    if(eco.militaryBuildings < 4u && eco.activeMilitaryExpansionSites < getMaxParallelExpansionSites(eco))
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
        if(!savingForTrainingFort && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
    }

    // Bei reichen Steinvorkommen direkt nach Grundwirtschaft & Erstexpansion zuegig auf 2..4 Steinmetze skalieren
    const unsigned earlyStageQuarryTarget =
      std::min(desiredQuarries,
               (accessibleGranite >= 28u) ? 4u : ((accessibleGranite >= 16u) ? 3u : ((accessibleGranite >= 8u) ? 2u : 1u)));
    if(eco.quarries < earlyStageQuarryTarget && eco.boards >= 4u && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};

    // Dringende Rodungs-Holzfaeller (bewaldete Berge / blockierte Baustellen / blockierte Expansion) sofort setzen
    if(needsClearingWoodcutter(eco, true) && canPlace(BuildingType::Woodcutter, MilitaryRole::Any, true))
        return BuildRequest{BuildingType::Woodcutter, MilitaryRole::Any, true};

    // Stufe 2: Hoechste Gold-Prioritaet & gezielte Sicherung aller gesichteten Goldvorraete (3B)
    const bool goldDiscovered = isGoldDiscovered();
    const bool goldInfraPending =
      (claimableGold && !hasMint) || (trainingFortWanted && !hasDedicatedTrainingFortressOrSite());

    // 1. Goldmine hat hoechste Prioritaet, sobald ein Goldplatz im eigenen Gebiet sofort baubar ist
    //    (erste Goldmine oder dringender Ersatz nach Minenverlust, noch vor weiterer Berg-Expansion)
    const size_t goldMineIdx = mineTypeToIndex(BuildingType::GoldMine);
    const bool urgentGoldReplacement =
      (goldMineIdx < pendingMineReplacements_.size() && pendingMineReplacements_[goldMineIdx] > 0u
       && eco.goldMines < targetGoldMines);
    if(eco.getOreMines() < maxOreMines && (eco.goldMines < 1u || urgentGoldReplacement)
       && eco.goldMines < targetGoldMines && canPlace(BuildingType::GoldMine))
    {
        return BuildRequest{BuildingType::GoldMine};
    }

    // Immer wenn ein Goldschild oder angrenzende neutrale Bergfelder rund um gesichtetes Gold noch frei sind:
    // sofort prioritär dorthin expandieren (im Sparmodus fuer Ausbildungsburg nur Baracken ohne Steinkosten!)
    if(needsGoldMountainExpansion(eco))
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::MountainExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::MountainExpansion};
    }

    // Direkt zur Goldmine/Muenzpraegerei die erste Kohlemine hochziehen, damit die Anfangskohle nicht ausgeht
    if(eco.getOreMines() < maxOreMines && claimableGold && eco.coalMines < 1u && canPlace(BuildingType::CoalMine))
        return BuildRequest{BuildingType::CoalMine};

    // Muenzpraegerei erst bauen, sobald Gold real im Gebiet abbaubar oder im Bestand ist
    // (planNextBuilding setzt die Ausbildungsburg zwingend im exakt selben Zug mit der Muenzpraegerei!)
    if(claimableGold && eco.mints < 1u && eco.mints < getMaxMints() && canPlace(BuildingType::Mint))
        return BuildRequest{BuildingType::Mint};

    // Dedizierte Ausbildungsburg erst nach Goldfund bauen (Variante A: sobald Gold entdeckt wurde)
    if(needTrainingFortNow)
    {
        const Inventory& inv = aii.getInventory();
        const bool canProduceBoardsForTraining =
          (eco.boards >= 4u)
          || (eco.woodcutters >= 1u && eco.sawmills >= 1u
              && (inv.people[Job::Woodcutter] > 0u || inv.goods[GoodType::Axe] > 0u)
              && (inv.people[Job::Carpenter] > 0u || inv.goods[GoodType::Saw] > 0u));
        const bool canProduceStonesForTraining =
          (eco.stones >= 6u)
          || ((eco.workingQuarries >= 1u && getAccessibleGraniteCount() > 0u
               && (inv.people[Job::Stonemason] > 0u || inv.goods[GoodType::PickAxe] > 0u))
              || (eco.graniteMines >= 1u && (inv.people[Job::Miner] > 0u || inv.goods[GoodType::PickAxe] > 0u)));

        const bool immediateTraining = hasMint || claimableGold;
        const bool clearingBackland = !immediateTraining && isBacklandBeingClearedForFortress();
        const bool canPlaceBackland = hasValidBacklandFortressSite(eco);
        const bool canPlaceBorderTraining =
          !canPlaceBackland && !clearingBackland
          && hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingBorderExpansion);
        const bool canPlaceFallback = !canPlaceBackland && !canPlaceBorderTraining && canUseFallbackTrainingFortress(eco);

        if(canPlaceBackland || canPlaceBorderTraining || canPlaceFallback)
        {
            if(immediateTraining || (eco.boards >= 4u && eco.stones >= 6u))
            {
                const MilitaryRole chosenRole =
                  canPlaceBackland ? MilitaryRole::TrainingBackland
                                   : (canPlaceBorderTraining ? MilitaryRole::TrainingBorderExpansion
                                                             : MilitaryRole::TrainingFallback);
                return BuildRequest{BuildingType::Fortress, chosenRole};
            }
            // Solange noch KEINE echte Ausbildungsburg steht (unabhaengig von einer gepinnten Not-Baracke/Wachstube!),
            // Steine & Bretter verbindlich ansparen; steinfreie Minen/Steinbrueche/Rodungs-Holzfaeller durchlassen
            if(!hasRealTrainingFortress() && canProduceBoardsForTraining && canProduceStonesForTraining)
            {
                if(eco.stones < 6u && eco.boards >= 4u)
                {
                    if(eco.quarries < desiredQuarries && canPlace(BuildingType::Quarry))
                        return BuildRequest{BuildingType::Quarry};
                    if(needsEmergencyGraniteMine(eco) && canPlace(BuildingType::GraniteMine))
                        return BuildRequest{BuildingType::GraniteMine};
                    if(needsClearingWoodcutter(eco, true)
                       && canPlace(BuildingType::Woodcutter, MilitaryRole::Any, true))
                    {
                        return BuildRequest{BuildingType::Woodcutter, MilitaryRole::Any, true};
                    }
                }
                if(eco.stones < 6u && eco.boards >= 8u)
                {
                    if(const std::optional<BuildingType> replMine = selectUrgentMineReplacement(eco))
                        return BuildRequest{*replMine};
                    if(!isGoldDiscovered() && !hasAnyOwnedMineSpot() && needsMountainExpansion(eco)
                       && canPlace(BuildingType::Barracks, MilitaryRole::MountainExpansion))
                    {
                        return BuildRequest{BuildingType::Barracks, MilitaryRole::MountainExpansion};
                    }
                }
                return std::nullopt;
            }
        } else if(clearingBackland && !hasRealTrainingFortress() && eco.stones < 7u && canProduceBoardsForTraining
                  && canProduceStonesForTraining)
        {
            if(eco.boards >= 4u)
            {
                if(eco.quarries < desiredQuarries && canPlace(BuildingType::Quarry))
                    return BuildRequest{BuildingType::Quarry};
                if(needsEmergencyGraniteMine(eco) && canPlace(BuildingType::GraniteMine))
                    return BuildRequest{BuildingType::GraniteMine};
                if(needsClearingWoodcutter(eco, true) && canPlace(BuildingType::Woodcutter, MilitaryRole::Any, true))
                    return BuildRequest{BuildingType::Woodcutter, MilitaryRole::Any, true};
            }
            // Waehrend der kurzen Rodungs-Wartezeit keine Steine fuer andere Gebaeude verbrauchen
            return std::nullopt;
        } else if(claimableGold && !clearingBackland && !hasAnyCastleSpot() && !hasTrainingWatchtowerOrSite()
                  && hasValidSiteForBuilding(BuildingType::Watchtower, eco, MilitaryRole::TrainingFallback))
        {
            // Notfall-Fallback fuer extrem enge Karten ohne jeglichen Castle-Bauplatz:
            // Wachturm (6 Plaetze, House-Groesse) als Uebergangs-Ausbildungsgebaeude setzen, damit Muenzen genutzt werden
            if(immediateTraining || (eco.boards >= 4u && eco.stones >= 5u))
                return BuildRequest{BuildingType::Watchtower, MilitaryRole::TrainingFallback};
            if(!hasRealTrainingFortress() && canProduceBoardsForTraining && canProduceStonesForTraining)
                return std::nullopt;
        }
    }

    // Akute Front- und Fruehwarn-Sicherung (2A/2B/2C): ungeschuetzte Front-/Annaeherungsabschnitte frueh mit Burg sichern
    const bool canProduceBoards = (eco.boards >= 4u) || (eco.woodcutters >= 1u && eco.sawmills >= 1u);
    const bool canProduceStones = (eco.stones >= 7u) || (eco.workingQuarries >= 1u || eco.graniteMines >= 1u);
    const bool wantsBorderFortress = needsBorderFortress(eco);
    const bool canBuildBorderFortress =
      wantsBorderFortress && hasValidBorderStrongholdSite(BuildingType::Fortress, eco);
    const bool awaitingFirstBorderFortress =
      (countFrontFortresses(true) == 0u) && canBuildBorderFortress && canProduceBoards && canProduceStones
      && (eco.stones < 7u || eco.boards < 4u);

    if(hasUrgentUnfortifiedFrontline(eco) && hasValidBorderStrongholdSite(BuildingType::Fortress, eco))
    {
        if(eco.boards >= 4u && eco.stones >= 7u)
            return BuildRequest{BuildingType::Fortress, MilitaryRole::BorderStronghold};
        if(countFrontFortresses(true) == 0u && canProduceBoards && canProduceStones)
        {
            if(eco.stones < 7u && eco.boards >= 4u)
            {
                if(eco.quarries < desiredQuarries && canPlace(BuildingType::Quarry))
                    return BuildRequest{BuildingType::Quarry};
                if(needsEmergencyGraniteMine(eco) && canPlace(BuildingType::GraniteMine))
                    return BuildRequest{BuildingType::GraniteMine};
                if(needsClearingWoodcutter(eco, true) && canPlace(BuildingType::Woodcutter, MilitaryRole::Any, true))
                    return BuildRequest{BuildingType::Woodcutter, MilitaryRole::Any, true};
            }
            // Minen kosten 0 Steine: solange wir auf Steine fuer die Frontburg warten und genug Bretter
            // uebrig sind, dringenden Minen-Ersatz (z.B. nach Gebietsverlust) nicht ausbremsen
            if(eco.stones < 7u && eco.boards >= 8u)
            {
                if(const std::optional<BuildingType> replMine = selectUrgentMineReplacement(eco))
                    return BuildRequest{*replMine};
                if(!isGoldDiscovered() && !hasAnyOwnedMineSpot() && needsMountainExpansion(eco)
                   && canPlace(BuildingType::Barracks, MilitaryRole::MountainExpansion))
                {
                    return BuildRequest{BuildingType::Barracks, MilitaryRole::MountainExpansion};
                }
            }
            return std::nullopt;
        }
    }

    // Sofort-Ersatz fuer kuerzlich abgerissene oder durch Feinde zerstoerte Minen (hoechste Wirtschafts-Prioritaet)
    if(const std::optional<BuildingType> replMine = selectUrgentMineReplacement(eco))
        return BuildRequest{*replMine};

    // Stufe-1-Vorlauf: sofort eine Schlosserei fuer die gestuften Werkzeugwellen (zuerst Haemmer!) bauen
    if(economyExpansionStage_ >= 1u && eco.metalworks < 1u && (eco.ironSmelters >= 1u || eco.iron >= 1u)
       && eco.boards >= 4u && canPlace(BuildingType::Metalworks))
    {
        return BuildRequest{BuildingType::Metalworks};
    }

    // Wirtschaftsexpansion (> 9 laufende Minen): zweite Ausbildungsburg sofort ohne Materialcheck bauen
    if(wantsSecondTrainingFortress(eco) && hasValidSecondTrainingFortressSite(eco))
        return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBackland};

    // Zwingende Kopplung: 1. Eisenschmelze/Waffenschmiede immer sofort mit 1. Eisenmine; weitere Eisenminen
    // ziehen bei verfuegbarer Kohle ebenfalls 1:1 Schmelze und Schmiede vor Nebengebaeuden nach
    if(eco.ironMines >= 1u && (!awaitingFirstBorderFortress || eco.stones >= 10u))
    {
        const bool coalReadyForMore = (eco.coalMines >= 1u || eco.coal >= 4u) || !canPlace(BuildingType::CoalMine);
        const unsigned coupledTarget = coalReadyForMore ? std::min(targetIronMines, eco.ironMines) : 1u;
        if(eco.ironSmelters < coupledTarget && eco.ironSmelters <= eco.armories
           && canPlace(BuildingType::Ironsmelter))
        {
            return BuildRequest{BuildingType::Ironsmelter};
        }
        if(eco.armories < std::min(coupledTarget, eco.ironSmelters) && canPlace(BuildingType::Armory))
            return BuildRequest{BuildingType::Armory};
        if(eco.ironSmelters < coupledTarget && canPlace(BuildingType::Ironsmelter))
            return BuildRequest{BuildingType::Ironsmelter};
    }

    // Freigeschaltetes oder begonnenes Nahrungs-Trio (Brot/Fleisch) sofort eng beieinander komplettieren
    if(const std::optional<BuildingType> foodTrioStep = selectIncompleteFoodChainStep(eco))
    {
        const bool needsStones = (*foodTrioStep != BuildingType::Well);
        if(!awaitingFirstBorderFortress || !needsStones || eco.stones >= 10u)
            return BuildRequest{*foodTrioStep};
    }

    // Regelmaessiger Katapult-Bau-Takt (2C: bei wartender erster Schutzburg keine Steine vorab verbrauchen;
    // im Frieden erst nach den ersten 4 Bauernhoefen bauen)
    if((!awaitingFirstBorderFortress || eco.stones >= 16u) && (hasActiveReachableFront() || eco.farms >= 4u)
       && isCatapultDue(eco) && canPlace(BuildingType::Catapult))
        return BuildRequest{BuildingType::Catapult};

    // Falls eine bestehende Ausbildungsburg echt bedroht/Fallback ist, im sicheren Hinterland Ersatz nachbauen
    const bool hasPendingRepl =
      pendingReplacementTrainingPos_.has_value()
      && (hasFortressSiteAt(*pendingReplacementTrainingPos_)
          || findMilitaryFortressAt(*pendingReplacementTrainingPos_) != nullptr
          || (currentGF_ >= pendingReplacementTrainingGF_
              && (currentGF_ - pendingReplacementTrainingGF_) < TRAINING_PIN_GRACE_GF));
    const bool canReplaceFallbackFort =
      hasMint ? (eco.boards >= 4u && eco.stones >= 6u) : (eco.boards >= 6u && eco.stones >= 8u);
    if((goldDiscovered || trainingFortWanted) && hasFallbackTrainingFortress() && !hasPendingRepl
       && countSafeBacklandFortresses() < static_cast<unsigned>(trainingForts_.size()) && canReplaceFallbackFort
       && hasValidBacklandFortressSite(eco))
    {
        return BuildRequest{BuildingType::Fortress, MilitaryRole::TrainingBackland};
    }

    // Grenz-Burgen bei Feindsichtung (inkl. Fruehwarn-Zone 2A) zuegig ausbauen;
    // Wachturm ausschliesslich als Notfall-Fallback, wenn eine Grenz-Burg gebraucht wird, aber kein Castle-Bauplatz existiert
    if(canBuildBorderFortress)
    {
        if(eco.boards >= 4u && eco.stones >= 7u)
            return BuildRequest{BuildingType::Fortress, MilitaryRole::BorderStronghold};
        if(countFrontFortresses(true) == 0u && eco.boards >= 3u && eco.stones >= 4u && canProduceBoards && canProduceStones)
        {
            if(eco.boards >= 4u)
            {
                if(eco.quarries < desiredQuarries && canPlace(BuildingType::Quarry))
                    return BuildRequest{BuildingType::Quarry};
                if(needsClearingWoodcutter(eco, true) && canPlace(BuildingType::Woodcutter, MilitaryRole::Any, true))
                    return BuildRequest{BuildingType::Woodcutter, MilitaryRole::Any, true};
            }
            return std::nullopt;
        }
    }
    if(wantsBorderFortress && !canBuildBorderFortress && eco.boards >= 4u && eco.stones >= 6u
       && needsBorderWatchtower(eco) && hasValidBorderStrongholdSite(BuildingType::Watchtower, eco))
    {
        return BuildRequest{BuildingType::Watchtower, MilitaryRole::BorderStronghold};
    }

    // Eroberte oder frontnahe Goldressourcen gezielt mit Burg (bevorzugt) oder Wachturm absichern
    if(needsGoldDefenseStronghold(eco))
    {
        if(eco.boards >= 4u && eco.stones >= 7u && hasTroopReserveForNewStronghold(eco, BuildingType::Fortress)
           && canPlace(BuildingType::Fortress, MilitaryRole::GoldDefense))
        {
            return BuildRequest{BuildingType::Fortress, MilitaryRole::GoldDefense};
        }
        if(eco.boards >= 4u && eco.stones >= 5u && canPlace(BuildingType::Watchtower, MilitaryRole::GoldDefense))
            return BuildRequest{BuildingType::Watchtower, MilitaryRole::GoldDefense};
    }

    if((!awaitingFirstBorderFortress || eco.stones >= 12u) && (hasActiveReachableFront() || wantsBorderFortress)
       && needsTerritoryWatchtower(eco) && hasValidTerritoryWatchtowerSite(eco))
    {
        return BuildRequest{BuildingType::Watchtower, MilitaryRole::TerritoryDefenseWatchtower};
    }

    const unsigned activeFrontCatapults = countActiveFrontCatapults();
    const bool wantsExtraFrontCatapult =
      (!awaitingFirstBorderFortress || eco.stones >= 18u) && hasActiveReachableFront()
      && activeFrontCatapults < getMaxCatapults() && eco.boards >= 6u && eco.stones >= 16u
      && (eco.workingQuarries >= 1u || eco.graniteMines >= 1u || eco.stones >= 22u)
      && (lastCatapultBuildGF_ == 0u || (currentGF_ - lastCatapultBuildGF_) >= CATAPULT_EXTRA_COOLDOWN_GF)
      && aii.canBuildCatapult() && hasHighPriorityCatapultSite(eco);

    // Erste Front-Katapulte sofort setzen; weitere Zusatz-Katapulte erst nach Grundwirtschaft (verhindert Verdraengung)
    if(wantsExtraFrontCatapult && (activeFrontCatapults < 2u || (eco.farms >= 2u && eco.getTotalMines() >= 6u)))
        return BuildRequest{BuildingType::Catapult};

    // Frueher Expansions-Puls vor der Wirtschaft, solange Reich noch klein ist oder kein Berg erschlossen wurde
    const bool wantsPeriodicExpansion = needsPeriodicExpansion(eco);
    if(wantsPeriodicExpansion
       && (eco.militaryBuildings < 4u || (eco.farms >= 2u && (eco.militaryBuildings < 5u || !hasAnyOwnedMineSpot()))))
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
    }

    // Stufe 3: Schneller Start der ersten Fischerei & Bauernhoefe #1/#2 (4A), damit Felder zeitig wachsen
    const unsigned maxAllowedFisheries = getMaxAllowedFisheries();
    if(eco.fisheries < std::min(1u, maxAllowedFisheries) && canPlace(BuildingType::Fishery))
        return BuildRequest{BuildingType::Fishery};
    if(const std::optional<BuildRequest> step = selectFoodChainStep(eco, 2u))
        return step;
    if(eco.fisheries < std::min(2u, maxAllowedFisheries) && canPlace(BuildingType::Fishery))
        return BuildRequest{BuildingType::Fishery};
    if(eco.hunters < 1u && canPlace(BuildingType::Hunter))
        return BuildRequest{BuildingType::Hunter};

    // Allgemeine Berg-Expansion: zum Berg vorbauen, solange noch Minenplaetze / entdeckte Erzadern erschlossen werden muessen
    if(needsMountainExpansion(eco))
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::MountainExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::MountainExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::MountainExpansion};
    }

    // Holz- und Steinproduktion proaktiv vor dem Materialengpass skalieren (ab Stufe 1 bei < 36 Brettern)
    const bool scaleWood = (economyExpansionStage_ >= 1u && eco.boards < 36u && !goldInfraPending);
    const unsigned woodTarget = scaleWood ? ((economyExpansionStage_ >= 2u || eco.boards < 24u) ? 6u : 5u) : 4u;
    const unsigned sawmillTarget = scaleWood ? 3u : 2u;
    const unsigned foresterTarget = scaleWood ? 3u : 2u;
    if(eco.woodcutters < woodTarget && canPlace(BuildingType::Woodcutter))
        return BuildRequest{BuildingType::Woodcutter};
    if(eco.sawmills < sawmillTarget && eco.woodcutters >= (eco.sawmills == 1u ? 3u : 5u)
       && canPlace(BuildingType::Sawmill))
        return BuildRequest{BuildingType::Sawmill};
    if(eco.foresters < foresterTarget && !goldInfraPending && canPlace(BuildingType::Forester))
        return BuildRequest{BuildingType::Forester};
    if(needsClearingWoodcutter(eco, false) && canPlace(BuildingType::Woodcutter, MilitaryRole::Any, true))
        return BuildRequest{BuildingType::Woodcutter, MilitaryRole::Any, true};

    const unsigned midQuarryTarget = std::min(desiredQuarries, (accessibleGranite >= 38u) ? 6u : 5u);
    if(eco.quarries < midQuarryTarget && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};

    // Im Waffenfokus bei solider Nahrung Erzminen direkt auf 8 hochziehen, bevor Lagerhaeuser oder Nebengebaeude warten lassen
    const unsigned weaponFastMineCap = std::min(8u, getAllowedOreMines(eco));
    if(allGeneralsWeaponFocus_ && eco.finishedFarms >= 2u && (eco.finishedBakeries >= 2u || eco.foodTotal >= 18u)
       && eco.getOreMines() < weaponFastMineCap)
    {
        if(const std::optional<BuildingType> nextMine = selectMineToBuild(eco, true, weaponFastMineCap))
            return BuildRequest{*nextMine};
    }

    // Rechtzeitiges, regelmaessig verteiltes Zwischenlager bei Expansion (2C: keine Steine vor erster Schutzburg binden)
    const unsigned maxStorehouses =
      (economyExpansionStage_ >= 3u)
        ? STAGE2_MAX_STOREHOUSES
        : ((economyExpansionStage_ == 2u) ? 8u : ((economyExpansionStage_ == 1u) ? 7u : MAX_STOREHOUSES));
    if((!awaitingFirstBorderFortress || eco.stones >= 14u) && eco.boards >= 8u && eco.stones >= 6u
       && eco.storehouses < maxStorehouses && needsForwardStorehouse() && canPlace(BuildingType::Storehouse))
    {
        return BuildRequest{BuildingType::Storehouse};
    }

    const bool hasFoodForMines =
      (eco.fisheries >= 1u || eco.hunters >= 1u || eco.bakeries >= 1u || eco.foodTotal >= 3u);
    const unsigned allowedOreMines = getAllowedOreMines(eco);
    const bool ironDiscovered = (eco.ironMines >= 1u) || hasDiscoveredResourceForMine(BuildingType::IronMine);
    const bool coalSupplyReadyForIron = (eco.coalMines >= 1u || eco.coal >= 4u) || !canPlace(BuildingType::CoalMine);
    const unsigned desiredIronChain = std::min(targetIronMines, std::max(eco.ironMines, ironDiscovered ? 1u : 0u));
    const unsigned targetBreweries = getTargetBreweries();

    // Stufe 4a: Erste Kohle- & Eisenmine frueh ansetzen, dann sofort Bauernhoefe #3/#4 + Trios hochziehen
    if(hasFoodForMines && eco.getOreMines() < allowedOreMines && eco.getTotalMines() < maxTotalMines)
    {
        if(eco.coalMines < 1u && canPlace(BuildingType::CoalMine))
            return BuildRequest{BuildingType::CoalMine};
        if(eco.ironMines < 1u && canPlace(BuildingType::IronMine))
            return BuildRequest{BuildingType::IronMine};
    }
    if(const std::optional<BuildRequest> step = selectFoodChainStep(eco, 4u))
        return step;

    // Stufe 4b: Vor weiteren Erzminen zunaechst 1:1 Eisenschmelzen & Waffenschmieden fuer bestehende Eisenminen sichern
    if(eco.ironMines >= 1u && coalSupplyReadyForIron)
    {
        const unsigned matchedIronTarget = std::min(targetIronMines, eco.ironMines);
        if(eco.ironSmelters < matchedIronTarget && eco.ironSmelters <= eco.armories
           && canPlace(BuildingType::Ironsmelter))
        {
            return BuildRequest{BuildingType::Ironsmelter};
        }
        if(eco.armories < std::min(matchedIronTarget, eco.ironSmelters) && canPlace(BuildingType::Armory))
            return BuildRequest{BuildingType::Armory};
        if(eco.ironSmelters < matchedIronTarget && canPlace(BuildingType::Ironsmelter))
            return BuildRequest{BuildingType::Ironsmelter};
    }

    // Erzminen hochziehen (im Waffenfokus direkt auf Zielstand) + Eisenverarbeitung
    if(allGeneralsWeaponFocus_)
    {
        if(const std::optional<BuildingType> nextMine = selectMineToBuild(eco, hasFoodForMines, allowedOreMines))
            return BuildRequest{*nextMine};
    } else
    {
        const bool needFirstIronNow =
          (eco.ironMines < 1u && hasFoodForMines && eco.getOreMines() < maxOreMines
           && eco.getTotalMines() < maxTotalMines && canPlace(BuildingType::IronMine));
        if(eco.getOreMines() < std::min(8u, allowedOreMines) || needFirstIronNow)
        {
            const unsigned stage4Cap = needFirstIronNow
                                         ? std::max(std::min(8u, allowedOreMines), eco.getOreMines() + 1u)
                                         : std::min(8u, allowedOreMines);
            if(const std::optional<BuildingType> nextMine = selectMineToBuild(eco, hasFoodForMines, stage4Cap))
                return BuildRequest{*nextMine};
        }
    }

    if(ironDiscovered && coalSupplyReadyForIron && (eco.ironMines >= 1u || !canPlace(BuildingType::IronMine)))
    {
        const unsigned earlyIronChain = allGeneralsWeaponFocus_ ? desiredIronChain : std::min(2u, desiredIronChain);
        if(eco.ironSmelters < earlyIronChain && eco.ironSmelters <= eco.armories
           && canPlace(BuildingType::Ironsmelter))
        {
            return BuildRequest{BuildingType::Ironsmelter};
        }
        if(eco.armories < std::min(earlyIronChain, eco.ironSmelters) && canPlace(BuildingType::Armory))
            return BuildRequest{BuildingType::Armory};
        if(eco.ironSmelters < earlyIronChain && canPlace(BuildingType::Ironsmelter))
            return BuildRequest{BuildingType::Ironsmelter};
    }

    // Im Waffenfokus bzw. ab Stufe 2 zusaetzliche Brauereien samt Brunnen mit den Waffenschmieden nachziehen
    if((allGeneralsWeaponFocus_ || economyExpansionStage_ >= 2u) && eco.breweries >= 1u && eco.breweries < targetBreweries
       && eco.farms >= eco.breweries * 2u && eco.bakeries >= 1u && eco.armories >= eco.breweries * 2u
       && canPlace(BuildingType::Brewery))
    {
        return BuildRequest{BuildingType::Brewery};
    }
    if((allGeneralsWeaponFocus_ || economyExpansionStage_ >= 2u) && eco.breweries >= 2u)
    {
        const unsigned targetTotalWells = getMaxWells(eco);
        if(eco.wells < targetTotalWells && canPlace(BuildingType::Well))
            return BuildRequest{BuildingType::Well};
    }

    // Ersatz-Granitmine (auch im Waffenfokus): sobald keine produktiven Steinbrueche/erreichbaren Felsen mehr da sind
    if(maxGraniteMines > 0u && eco.graniteMines < maxGraniteMines && eco.workingQuarries == 0u
       && (eco.warehouseStones < 18u || eco.stones < 18u) && !canPlace(BuildingType::Quarry)
       && canPlace(BuildingType::GraniteMine))
    {
        return BuildRequest{BuildingType::GraniteMine};
    }

    // Schlosserei bei echtem Werkzeugmangel oder fuer die gestufte Wirtschaftsexpansion (ab Stufe 1) bauen
    if(eco.metalworks < 1 && (eco.toolShortage || economyExpansionStage_ >= 1u) && (eco.ironSmelters >= 1 || eco.iron >= 1)
       && eco.boards >= 6 && canPlace(BuildingType::Metalworks))
    {
        return BuildRequest{BuildingType::Metalworks};
    }

    // Stufe 4c: Bauernhoefe #5/#6 proaktiv vor dem weiteren Minen- & Midgame-Expansions-Ausbau hochziehen
    if(const std::optional<BuildRequest> step = selectFoodChainStep(eco, 6u))
        return step;

    // 3A: Midgame-Expansions-Puls parallel zum Wirtschaftsaufbau (verhindert Stillstand bis Stufe 6)
    if(wantsPeriodicExpansion && eco.boards >= 6u && eco.stones >= 4u)
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
    }

    // Brauereien (1 normal, 2 im Waffenfokus, 2..3 in Stufe 2, 3..4 in Stufe 3) + zugehoerige Brunnen nachziehen
    const unsigned finishedIronMines = static_cast<unsigned>(aii.getBuildings(BuildingType::IronMine).size());
    const unsigned finishedArmories = static_cast<unsigned>(aii.getBuildings(BuildingType::Armory).size());
    const bool wantsFirstBrewery =
      (eco.farms >= 1u && eco.bakeries >= 1u)
      && ((finishedArmories >= 1u) || (eco.armories >= 1u && (finishedIronMines >= 1u || eco.iron >= 2u))
          || (eco.hqSwords >= 5u && eco.hqShields >= 5u && eco.beer <= 2u));
    const bool wantsExtraBrewery =
      (allGeneralsWeaponFocus_ || economyExpansionStage_ >= 2u) && eco.breweries >= 1u && eco.farms >= eco.breweries * 2u
      && eco.bakeries >= 1u && eco.armories >= eco.breweries * 2u;
    if(((eco.breweries < 1u && wantsFirstBrewery) || wantsExtraBrewery) && eco.breweries < targetBreweries
       && canPlace(BuildingType::Brewery))
    {
        return BuildRequest{BuildingType::Brewery};
    }
    if(eco.breweries >= 1u)
    {
        const unsigned targetTotalWells = getMaxWells(eco);
        if(eco.wells < targetTotalWells && canPlace(BuildingType::Well))
            return BuildRequest{BuildingType::Well};
    }

    // Stufe 5a: Volle Steinbruch-Skalierung + mittlerer Bergbau bis zum aktuellen Erzminen-Limit (4B)
    if(eco.quarries < desiredQuarries && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};

    const bool needSecondIronNow =
      (eco.ironMines < 2u && hasFoodForMines && eco.getOreMines() < maxOreMines
       && eco.getTotalMines() < maxTotalMines && canPlace(BuildingType::IronMine));
    if(eco.getOreMines() < std::min(9u, allowedOreMines) || needSecondIronNow)
    {
        const unsigned stage5Cap = needSecondIronNow
                                     ? std::max(std::min(9u, allowedOreMines), eco.getOreMines() + 1u)
                                     : std::min(9u, allowedOreMines);
        if(const std::optional<BuildingType> nextMine = selectMineToBuild(eco, hasFoodForMines, stage5Cap))
            return BuildRequest{*nextMine};
    }

    if(!allGeneralsWeaponFocus_ && eco.goldMines >= 2u && eco.coalMines >= 2u && eco.mints < getMaxMints()
       && (eco.gold >= 2u || eco.coins < 6u) && canPlace(BuildingType::Mint))
    {
        return BuildRequest{BuildingType::Mint};
    }

    // Dauerhaftes Wachturm-Verteidigungsnetz in vernuenftigen Abstaenden ueber das Reich ausbauen
    if((!awaitingFirstBorderFortress || eco.stones >= 14u) && needsTerritoryWatchtower(eco)
       && hasValidTerritoryWatchtowerSite(eco))
    {
        return BuildRequest{BuildingType::Watchtower, MilitaryRole::TerritoryDefenseWatchtower};
    }

    // Stufe 5b: Proaktive Nahrungs-Skalierung bis zum vollen Bauernhof-Ziel (8 Basis / 13 in Stufe 2)
    if(const std::optional<BuildRequest> step = selectFoodChainStep(eco, getMaxFarms()))
        return step;

    // Fischer & Jaeger dynamisch nach Kuesten-/Wildangebot, Reichsgroesse & Nahrungsbedarf skalieren
    const unsigned desiredFisheries = getDesiredFisheries(eco);
    const unsigned desiredHunters = getDesiredHunters(eco);
    if(eco.foodTotal < 16u)
    {
        if(eco.fisheries < desiredFisheries && canPlace(BuildingType::Fishery))
            return BuildRequest{BuildingType::Fishery};
        if(eco.hunters < desiredHunters && canPlace(BuildingType::Hunter))
            return BuildRequest{BuildingType::Hunter};
    }

    // Gezielter Offensiv-Vormarsch zum Gegner, wenn ein sichtbarer Feind (insbesondere ein feindliches HQ)
    // noch knapp ausserhalb der Soldaten-Reichweite liegt
    const bool wantsOffensiveExpansion = needsOffensiveExpansion(eco);
    if(wantsOffensiveExpansion && (!hasEnemyTargetInSoldierAttackRange() || hasVisibleUnreachableEnemyHq())
       && eco.militaryBuildings >= 4u)
    {
        if(const std::optional<BuildRequest> pushReq = selectOffensivePushBuilding())
            return pushReq;
    }

    // Ab Stufe 1 die zusaetzlichen Nahrungsketten & Bauernhoefe frueh parallel zu den Zusatzminen hochziehen
    if(economyExpansionStage_ >= 1u)
    {
        if(const std::optional<BuildRequest> step = selectFoodChainStep(eco, getMaxFarms()))
            return step;
    }

    // Stufe 6a: Voller Bergbau-Ausbau (Basis 10 Minen; Stufe 2: +4 Eisen & +6 Kohle = bis 20 Minen)
    if(const std::optional<BuildingType> nextMine = selectMineToBuild(eco, hasFoodForMines, allowedOreMines))
        return BuildRequest{*nextMine};

    // 1:1 Eisenverarbeitung auch fuer alle weiteren Eisenminen (bis 2/4 Basis, bis 6/8 in Stufe 2) absichern
    if(eco.ironMines >= 2u && coalSupplyReadyForIron)
    {
        const unsigned minCoalForFullChain = allGeneralsWeaponFocus_ ? 3u : 4u;
        const unsigned targetIronIndustry =
          (eco.ironMines >= 3u && eco.coalMines >= minCoalForFullChain) ? desiredIronChain
                                                                        : std::min(2u, desiredIronChain);
        if(eco.ironSmelters < targetIronIndustry && eco.ironSmelters <= eco.armories
           && canPlace(BuildingType::Ironsmelter))
        {
            return BuildRequest{BuildingType::Ironsmelter};
        }
        if(eco.armories < std::min(targetIronIndustry, eco.ironSmelters) && canPlace(BuildingType::Armory))
            return BuildRequest{BuildingType::Armory};
        if(eco.ironSmelters < targetIronIndustry && canPlace(BuildingType::Ironsmelter))
            return BuildRequest{BuildingType::Ironsmelter};
    }

    // Stufe 6b: Proaktiver Bauernhof-Vollausbau (8 Basis / 13 in Stufe 2) vor sekundaeren Fuellern (4A)
    if(const std::optional<BuildRequest> step = selectFoodChainStep(eco, getMaxFarms()))
        return step;

    // Zusaetzliche Steinbrueche auf steinreichen Karten & im Mid-/Lategame nachziehen
    if(eco.quarries < desiredQuarries && canPlace(BuildingType::Quarry))
        return BuildRequest{BuildingType::Quarry};

    // Weitere Fischer & Jaeger an freien Kuesten-/Waldabschnitten nachziehen
    if(eco.fisheries < desiredFisheries && canPlace(BuildingType::Fishery))
        return BuildRequest{BuildingType::Fishery};
    if(eco.hunters < desiredHunters && canPlace(BuildingType::Hunter))
        return BuildRequest{BuildingType::Hunter};

    // Eselzucht (1 Basis, 2 in Stufe 2 bei hohem Warenaufkommen): verdoppelt Transportkapazitaet auf Hauptstrassen
    const unsigned targetDonkeyBreeders =
      (economyExpansionStage_ >= 2u && eco.farms >= 9u && eco.grain >= 8u) ? STAGE2_TARGET_DONKEY_BREEDERS
                                                                           : TARGET_DONKEY_BREEDERS;
    if(eco.donkeyBreeders < targetDonkeyBreeders && eco.farms >= 3u && eco.mills >= 2u && eco.wells >= 2u
       && eco.breweries >= 1u && eco.grain >= 5u && eco.boards >= 8u && eco.stones >= 6u
       && canPlace(DONKEY_BREEDER_TYPE))
    {
        return BuildRequest{DONKEY_BREEDER_TYPE};
    }

    // Lategame-Holzskalierung fuer grosse Reiche mit mehreren Zwischenlagern und hohem Bretterbedarf
    if(eco.storehouses >= 3u && eco.militaryBuildings >= 10u && !goldInfraPending && eco.boards < 18u)
    {
        const unsigned lateWoodcutterTarget = (eco.boards < 10u) ? 6u : 5u;
        if(eco.woodcutters < lateWoodcutterTarget && canPlace(BuildingType::Woodcutter))
            return BuildRequest{BuildingType::Woodcutter};
        if(eco.sawmills < 3u && eco.woodcutters >= 5u && canPlace(BuildingType::Sawmill))
            return BuildRequest{BuildingType::Sawmill};
        if(eco.foresters < 3u && canPlace(BuildingType::Forester))
            return BuildRequest{BuildingType::Forester};
    }

    // Zusaetzliche Front-Katapulte, falls oben fuer den Wirtschaftsaufbau zurueckgestellt
    if(wantsExtraFrontCatapult)
        return BuildRequest{BuildingType::Catapult};

    // Offensiver Expansions-Puls Richtung Gegner (schliesst Luecken nach Gebaeudezerstoerung und drueckt auf Feindminen/HQ)
    if(wantsOffensiveExpansion)
    {
        if(const std::optional<BuildRequest> pushReq = selectOffensivePushBuilding())
            return pushReq;
    }

    // Periodischer Expansions-Puls nach der Wirtschaftsskalierung
    if(wantsPeriodicExpansion)
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
    }

    // Standard-Expansion: gleichmaessig in alle offenen Richtungen, aber strikt begrenzt durch Slots/Truppen/Cooldown
    const bool standardExpOffCooldown =
      (lastMilitaryBuildGF_ == 0u
       || (currentGF_ >= lastMilitaryBuildGF_ && (currentGF_ - lastMilitaryBuildGF_) >= STANDARD_EXPANSION_COOLDOWN_GF));
    if(eco.activeMilitaryExpansionSites < getMaxParallelExpansionSites(eco)
       && (eco.hqNonGenerals + eco.hqGenerals) >= 1u && standardExpOffCooldown)
    {
        if(const std::optional<BuildRequest> trainBorder = tryBorderTrainingFortress())
            return trainBorder;
        if(allowPeaceGuardhouse && canPlace(BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Guardhouse, MilitaryRole::AllDirectionExpansion};
        if(canPlace(BuildingType::Barracks, MilitaryRole::AllDirectionExpansion))
            return BuildRequest{BuildingType::Barracks, MilitaryRole::AllDirectionExpansion};
    }

    return std::nullopt;
}

unsigned SmartFairAI::getFoodProductionCapacity(const EconomyState& eco) const
{
    const unsigned finishedBread = std::min(eco.finishedMills, eco.finishedBakeries);
    const unsigned finishedMeat = std::min(eco.finishedPigFarms, eco.finishedSlaughterhouses);
    const unsigned activeChains = std::min(eco.finishedFarms, finishedBread + finishedMeat);
    const unsigned extraGrainBonus = (eco.finishedFarms > activeChains) ? std::min(2u, eco.finishedFarms - activeChains) : 0u;
    const unsigned baseProtein = eco.finishedFisheries + eco.finishedHunters;
    return activeChains * 3u + extraGrainBonus + baseProtein;
}

unsigned SmartFairAI::getAllowedOreMines(const EconomyState& eco) const
{
    const bool hasBasicFood =
      (eco.finishedFisheries >= 1u || eco.finishedHunters >= 1u || eco.finishedBakeries >= 1u
       || eco.finishedSlaughterhouses >= 1u || eco.foodTotal >= 3u);
    if(!hasBasicFood)
        return (eco.goldMines == 0u) ? 1u : 2u;

    const unsigned foodCap = getFoodProductionCapacity(eco);
    const unsigned finishedChains =
      std::min(eco.finishedFarms, std::min(eco.finishedMills, eco.finishedBakeries)
                                    + std::min(eco.finishedPigFarms, eco.finishedSlaughterhouses));

    const unsigned maxOreMines = getMaxOreMines();

    if(economyExpansionStage_ >= 1u)
    {
        const unsigned totalBread = std::min(eco.mills, eco.bakeries);
        const unsigned totalMeat = std::min(eco.pigFarms, eco.slaughterhouses);
        const unsigned totalChains = std::min(eco.farms, totalBread + totalMeat);

        if(finishedChains >= 6u || foodCap >= 20u || (totalChains >= 7u && eco.foodTotal >= 20u)
           || (finishedChains >= 5u && eco.foodTotal >= 26u))
        {
            return maxOreMines;
        }
        if(finishedChains >= 5u || foodCap >= 17u || (totalChains >= 6u && eco.foodTotal >= 16u)
           || (finishedChains >= 4u && eco.foodTotal >= 22u))
        {
            return std::min(18u, maxOreMines);
        }
        if(finishedChains >= 4u || foodCap >= 14u || (totalChains >= 5u && eco.foodTotal >= 14u)
           || (finishedChains >= 3u && eco.foodTotal >= 18u))
        {
            return std::min(16u, maxOreMines);
        }
        if(finishedChains >= 3u || foodCap >= 10u || totalChains >= 4u || eco.foodTotal >= 15u)
            return std::min(14u, maxOreMines);
        if(finishedChains >= 2u || foodCap >= 8u || totalChains >= 3u)
            return std::min(11u, maxOreMines);
    }

    const unsigned baseMaxOre = allGeneralsWeaponFocus_ ? WEAPON_MAX_ORE_MINES : NORMAL_MAX_ORE_MINES;

    // Vollen Basis-Endstand (9 normal, 10 im Waffenfokus) freigeben, sobald echte fertige Nahrungsketten stehen
    if((finishedChains >= 3u && eco.finishedFarms >= 3u) || foodCap >= 10u
       || (finishedChains >= 2u && eco.foodTotal >= 18u))
    {
        return std::min(baseMaxOre, maxOreMines);
    }

    if(finishedChains >= 2u || foodCap >= 6u
       || (finishedChains >= 1u && (eco.finishedFarms >= 2u || eco.foodTotal >= 12u)))
        return std::min(allGeneralsWeaponFocus_ ? 9u : 8u, maxOreMines);

    if(finishedChains >= 1u || foodCap >= 4u || eco.foodTotal >= 10u)
        return std::min(6u, maxOreMines);

    // Startphase vor der ersten fertigen Brotkette: genug fuer Gold + Kohle + Eisen + 2. Kohle
    return std::min(4u, maxOreMines);
}

std::optional<BuildingType> SmartFairAI::selectUrgentMineReplacement(const EconomyState& eco) const
{
    const unsigned targetGold = getTargetGoldMines();
    const unsigned targetIron = getTargetIronMines();
    const unsigned targetCoal = getTargetCoalMines();
    const unsigned maxGranite = getMaxGraniteMines();
    const unsigned excessIronForFallback =
      (!allGeneralsWeaponFocus_ && eco.ironMines > targetIron) ? (eco.ironMines - targetIron) : 0u;
    const unsigned maxOreMines = getMaxOreMines() + excessIronForFallback;
    const unsigned maxTotalMines = getMaxTotalMines() + excessIronForFallback;

    const auto canPlaceMine = [&](BuildingType mineType) { return hasValidSiteForBuilding(mineType, eco); };
    const size_t granIdx = mineTypeToIndex(BuildingType::GraniteMine);
    if(maxGranite > 0u && granIdx < pendingMineReplacements_.size() && pendingMineReplacements_[granIdx] > 0u
       && eco.graniteMines < maxGranite && eco.workingQuarries == 0u
       && !hasValidSiteForBuilding(BuildingType::Quarry, eco)
       && (eco.warehouseStones < 20u || eco.stones < 20u) && canPlaceMine(BuildingType::GraniteMine))
    {
        return BuildingType::GraniteMine;
    }

    if(eco.getTotalMines() >= maxTotalMines)
        return std::nullopt;

    const auto isPendingOre = [&](BuildingType mineType, unsigned currentCount, unsigned targetCount) -> bool {
        const size_t idx = mineTypeToIndex(mineType);
        return idx < pendingMineReplacements_.size() && pendingMineReplacements_[idx] > 0u
               && currentCount < targetCount && eco.getOreMines() < maxOreMines && canPlaceMine(mineType);
    };

    // Wenn gar keine Kohlemine mehr laeuft, abgerissene Kohlemine zuerst ersetzen (Muenze & Schmelze brauchen Kohle)
    if(eco.coalMines == 0u && isPendingOre(BuildingType::CoalMine, eco.coalMines, targetCoal))
        return BuildingType::CoalMine;

    if(allGeneralsWeaponFocus_)
    {
        if(isPendingOre(BuildingType::IronMine, eco.ironMines, targetIron))
            return BuildingType::IronMine;

        if(isPendingOre(BuildingType::CoalMine, eco.coalMines, targetCoal))
            return BuildingType::CoalMine;

        if(isPendingOre(BuildingType::GoldMine, eco.goldMines, targetGold))
            return BuildingType::GoldMine;

        return std::nullopt;
    }

    if(isPendingOre(BuildingType::GoldMine, eco.goldMines, targetGold))
        return BuildingType::GoldMine;

    if(isPendingOre(BuildingType::IronMine, eco.ironMines, targetIron))
        return BuildingType::IronMine;

    if(isPendingOre(BuildingType::CoalMine, eco.coalMines, targetCoal))
        return BuildingType::CoalMine;

    return std::nullopt;
}

namespace {
void sortPointsDeterministically(std::vector<MapPoint>& pts)
{
    std::sort(pts.begin(), pts.end(), [](MapPoint a, MapPoint b) {
        if(a.y != b.y)
            return a.y < b.y;
        return a.x < b.x;
    });
}

std::vector<MapPoint> collectBuildingAndSitePositions(const AIInterface& aii, BuildingType type,
                                                      bool finishedOnly = false)
{
    std::vector<MapPoint> result;
    for(const nobUsual* bld : aii.getBuildings(type))
    {
        if(bld && bld->getPos().isValid())
            result.push_back(bld->getPos());
    }
    if(!finishedOnly)
    {
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == type && site->getPos().isValid())
                result.push_back(site->getPos());
        }
    }
    sortPointsDeterministically(result);
    return result;
}

struct MatchPair
{
    unsigned dist = 0u;
    size_t anchorIdx = 0u;
    size_t partnerIdx = 0u;
};

std::vector<std::optional<size_t>> greedyClosestMatch(const GameWorldBase& gwb, const std::vector<MapPoint>& anchors,
                                                      const std::vector<MapPoint>& partners, unsigned maxDist)
{
    std::vector<MatchPair> pairs;
    pairs.reserve(anchors.size() * partners.size());
    for(size_t ai = 0u; ai < anchors.size(); ++ai)
    {
        for(size_t pi = 0u; pi < partners.size(); ++pi)
        {
            const unsigned d = gwb.calcDistance(anchors[ai], partners[pi]);
            if(d <= maxDist)
                pairs.push_back(MatchPair{d, ai, pi});
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const MatchPair& a, const MatchPair& b) {
        if(a.dist != b.dist)
            return a.dist < b.dist;
        if(a.anchorIdx != b.anchorIdx)
            return a.anchorIdx < b.anchorIdx;
        return a.partnerIdx < b.partnerIdx;
    });

    std::vector<std::optional<size_t>> anchorToPartner(anchors.size(), std::nullopt);
    std::vector<bool> partnerUsed(partners.size(), false);
    for(const MatchPair& p : pairs)
    {
        if(anchorToPartner[p.anchorIdx].has_value() || partnerUsed[p.partnerIdx])
            continue;
        anchorToPartner[p.anchorIdx] = p.partnerIdx;
        partnerUsed[p.partnerIdx] = true;
    }
    return anchorToPartner;
}
} // namespace

std::vector<MapPoint> SmartFairAI::getUnassignedFarmPositions() const
{
    std::vector<MapPoint> farms = collectBuildingAndSitePositions(aii, BuildingType::Farm, true);
    if(farms.empty())
        farms = collectBuildingAndSitePositions(aii, BuildingType::Farm, false);
    if(farms.empty())
        return farms;

    std::vector<MapPoint> processors = collectBuildingAndSitePositions(aii, BuildingType::Mill, false);
    const std::vector<MapPoint> pigFarms = collectBuildingAndSitePositions(aii, BuildingType::PigFarm, false);
    processors.insert(processors.end(), pigFarms.begin(), pigFarms.end());
    sortPointsDeterministically(processors);

    const std::vector<std::optional<size_t>> matches = greedyClosestMatch(gwb, farms, processors, 14u);
    std::vector<MapPoint> unassigned;
    for(size_t i = 0u; i < farms.size(); ++i)
    {
        if(!matches[i].has_value())
            unassigned.push_back(farms[i]);
    }
    return unassigned.empty() ? farms : unassigned;
}

std::vector<MapPoint> SmartFairAI::getUnassignedBuildingPositions(BuildingType anchorType, BuildingType partnerType,
                                                                    unsigned maxDist) const
{
    const std::vector<MapPoint> anchors = collectBuildingAndSitePositions(aii, anchorType, false);
    if(anchors.empty())
        return anchors;
    const std::vector<MapPoint> partners = collectBuildingAndSitePositions(aii, partnerType, false);
    const std::vector<std::optional<size_t>> matches = greedyClosestMatch(gwb, anchors, partners, maxDist);

    std::vector<MapPoint> unassigned;
    for(size_t i = 0u; i < anchors.size(); ++i)
    {
        if(!matches[i].has_value())
            unassigned.push_back(anchors[i]);
    }
    return unassigned.empty() ? anchors : unassigned;
}

std::vector<SmartFairAI::UnservedWaterConsumer> SmartFairAI::getUnservedWaterConsumers() const
{
    const std::vector<MapPoint> mills = collectBuildingAndSitePositions(aii, BuildingType::Mill, false);
    const std::vector<MapPoint> bakeries = collectBuildingAndSitePositions(aii, BuildingType::Bakery, false);
    const std::vector<MapPoint> pigFarms = collectBuildingAndSitePositions(aii, BuildingType::PigFarm, false);
    const std::vector<MapPoint> slaughterhouses =
      collectBuildingAndSitePositions(aii, BuildingType::Slaughterhouse, false);
    const std::vector<MapPoint> breweries = collectBuildingAndSitePositions(aii, BuildingType::Brewery, false);
    const std::vector<MapPoint> donkeys = collectBuildingAndSitePositions(aii, DONKEY_BREEDER_TYPE, false);
    const std::vector<MapPoint> wells = collectBuildingAndSitePositions(aii, BuildingType::Well, false);

    // Baeckerei -> naechste gepaarte Muehle (fuer Dreiecks-Bonus bei der Brunnenplatzierung)
    const std::vector<std::optional<size_t>> bakeryToMill = greedyClosestMatch(gwb, bakeries, mills, 8u);
    // Schweinezucht -> naechste gepaarte Metzgerei (fuer Dreiecks-Bonus bei der Brunnenplatzierung)
    const std::vector<std::optional<size_t>> pigToSlaughter =
      greedyClosestMatch(gwb, pigFarms, slaughterhouses, 8u);

    std::vector<UnservedWaterConsumer> consumers;
    std::vector<MapPoint> consumerPositions;
    consumers.reserve(bakeries.size() + pigFarms.size() + breweries.size() + donkeys.size());
    consumerPositions.reserve(consumers.capacity());

    for(size_t i = 0u; i < bakeries.size(); ++i)
    {
        const MapPoint partner = bakeryToMill[i].has_value() ? mills[*bakeryToMill[i]] : MapPoint::invalid();
        consumers.push_back(UnservedWaterConsumer{BuildingType::Bakery, bakeries[i], partner});
        consumerPositions.push_back(bakeries[i]);
    }
    for(size_t i = 0u; i < pigFarms.size(); ++i)
    {
        const MapPoint partner =
          pigToSlaughter[i].has_value() ? slaughterhouses[*pigToSlaughter[i]] : MapPoint::invalid();
        consumers.push_back(UnservedWaterConsumer{BuildingType::PigFarm, pigFarms[i], partner});
        consumerPositions.push_back(pigFarms[i]);
    }
    for(const MapPoint pos : breweries)
    {
        consumers.push_back(UnservedWaterConsumer{BuildingType::Brewery, pos, MapPoint::invalid()});
        consumerPositions.push_back(pos);
    }
    for(const MapPoint pos : donkeys)
    {
        consumers.push_back(UnservedWaterConsumer{DONKEY_BREEDER_TYPE, pos, MapPoint::invalid()});
        consumerPositions.push_back(pos);
    }

    const std::vector<std::optional<size_t>> matchedWells = greedyClosestMatch(gwb, consumerPositions, wells, 10u);
    std::vector<UnservedWaterConsumer> unserved;
    for(size_t i = 0u; i < consumers.size(); ++i)
    {
        if(!matchedWells[i].has_value())
            unserved.push_back(consumers[i]);
    }
    return unserved;
}

bool SmartFairAI::hasUnservedConsumerWithNearbyWellSpot(BuildingType consumerType) const
{
    if(!tickCtx_.foodWaterValid)
    {
        tickCtx_.unservedWaterConsumers = getUnservedWaterConsumers();
        tickCtx_.foodWaterValid = true;
    }
    for(const UnservedWaterConsumer& c : tickCtx_.unservedWaterConsumers)
    {
        if(c.type != consumerType)
            continue;
        if(distanceToNearestBuildingOrSite(c.pos, BuildingType::Well) <= 7u)
            continue;

        const bool hasSpot = gwb.checkPointsInRadius(
          c.pos, 7,
          [&](const MapPoint nb, unsigned d) {
              if(d < 2u || !nb.isValid() || !aii.isOwnTerritory(nb) || isNearAnyFarm(nb, 3))
                  return false;
              const BuildingQuality nbq = aii.getBuildingQuality(nb);
              return canFitBuildingOnBQ(BuildingType::Well, nbq) && nbq != BuildingQuality::Mine;
          },
          false);
        if(hasSpot)
            return true;
    }
    return false;
}

std::optional<BuildingType> SmartFairAI::selectIncompleteFoodChainStep(const EconomyState& eco) const
{
    const auto canPlace = [&](BuildingType bt) { return hasValidSiteForBuilding(bt, eco); };
    const unsigned extraConsumers = eco.breweries + eco.donkeyBreeders;
    const unsigned wellCap = (economyExpansionStage_ >= 3u)
                               ? 16u
                               : ((economyExpansionStage_ == 2u) ? 13u : ((economyExpansionStage_ == 1u) ? 10u : 8u));

    // Trio 1: Brotkette #1 (Muehle -> Baeckerei -> Brunnen), sobald Bauernhof #1 fertig ist
    if(eco.finishedFarms >= 1u || eco.mills >= 1u || eco.bakeries >= 1u)
    {
        if(eco.mills < 1u)
        {
            if(canPlace(BuildingType::Mill))
                return BuildingType::Mill;
        } else
        {
            if(eco.bakeries < 1u && canPlace(BuildingType::Bakery))
                return BuildingType::Bakery;
            const unsigned minWells = std::min(wellCap, 1u + extraConsumers);
            if((eco.wells < minWells || (eco.wells < wellCap && hasUnservedConsumerWithNearbyWellSpot(BuildingType::Bakery)))
               && canPlace(BuildingType::Well))
            {
                return BuildingType::Well;
            }
        }
    }

    // Trio 2: Brotkette #2 (Muehle -> Baeckerei -> Brunnen), sobald Bauernhof #2 fertig ist
    if(eco.finishedFarms >= 2u || eco.mills >= 2u || eco.bakeries >= 2u)
    {
        if(eco.mills < 2u)
        {
            if(canPlace(BuildingType::Mill))
                return BuildingType::Mill;
        } else
        {
            if(eco.bakeries < 2u && canPlace(BuildingType::Bakery))
                return BuildingType::Bakery;
            const unsigned minWells = std::min(wellCap, 2u + extraConsumers);
            if((eco.wells < minWells || (eco.wells < wellCap && hasUnservedConsumerWithNearbyWellSpot(BuildingType::Bakery)))
               && canPlace(BuildingType::Well))
            {
                return BuildingType::Well;
            }
        }
    }

    // Trio 3: Fleischkette #1 (Schweinezucht -> Metzgerei -> Brunnen), sobald Bauernhof #3 fertig ist
    //         und beide Brotketten platziert sind
    if((eco.finishedFarms >= 3u && eco.mills >= TARGET_BREAD_CHAINS && eco.bakeries >= TARGET_BREAD_CHAINS)
       || eco.pigFarms >= 1u || eco.slaughterhouses >= 1u)
    {
        if(eco.pigFarms < 1u)
        {
            if(canPlace(BuildingType::PigFarm))
                return BuildingType::PigFarm;
        } else
        {
            if(eco.slaughterhouses < 1u && canPlace(BuildingType::Slaughterhouse))
                return BuildingType::Slaughterhouse;
            const unsigned breadCount = std::min(getTargetBreadChains(), std::max(eco.mills, eco.bakeries));
            const unsigned minWells = std::min(wellCap, breadCount + 1u + extraConsumers);
            if((eco.wells < minWells
                || (eco.wells < wellCap && hasUnservedConsumerWithNearbyWellSpot(BuildingType::PigFarm)))
               && canPlace(BuildingType::Well))
            {
                return BuildingType::Well;
            }
        }
    }

    // Trio 4: Fleischkette #2 (Schweinezucht -> Metzgerei -> Brunnen), sobald Bauernhof #4 fertig ist
    //         und Brotketten #1/#2 + Fleischkette #1 platziert sind
    if((eco.finishedFarms >= 4u && eco.mills >= TARGET_BREAD_CHAINS && eco.bakeries >= TARGET_BREAD_CHAINS
        && eco.pigFarms >= 1u && eco.slaughterhouses >= 1u)
       || eco.pigFarms >= 2u || eco.slaughterhouses >= 2u)
    {
        if(eco.pigFarms < 2u)
        {
            if(canPlace(BuildingType::PigFarm))
                return BuildingType::PigFarm;
        } else
        {
            if(eco.slaughterhouses < 2u && canPlace(BuildingType::Slaughterhouse))
                return BuildingType::Slaughterhouse;
            const unsigned breadCount = std::min(getTargetBreadChains(), std::max(eco.mills, eco.bakeries));
            const unsigned minWells = std::min(wellCap, breadCount + 2u + extraConsumers);
            if((eco.wells < minWells
                || (eco.wells < wellCap && hasUnservedConsumerWithNearbyWellSpot(BuildingType::PigFarm)))
               && canPlace(BuildingType::Well))
            {
                return BuildingType::Well;
            }
        }
    }

    // Ab Stufe 1 zusaetzliche Nahrungsketten (gestuft ueber getTargetBreadChains/getTargetMeatChains) parallel aufbauen
    if(economyExpansionStage_ >= 1u)
    {
        const unsigned targetBread = getTargetBreadChains();
        const unsigned targetMeat = getTargetMeatChains();

        // Zusaetzliche Brotketten (#3, #4) parallel zu neuen Bauernhoefen starten
        for(unsigned idx = TARGET_BREAD_CHAINS + 1u; idx <= targetBread; ++idx)
        {
            const unsigned requiredFarms = 2u + idx;        // 5 fuer Brot #3, 6 fuer Brot #4
            const unsigned minFinishedFarms = idx;          // 3 fuer Brot #3, 4 fuer Brot #4
            const bool prevReady = (idx == TARGET_BREAD_CHAINS + 1u)
                                     ? (eco.mills >= TARGET_BREAD_CHAINS && eco.bakeries >= TARGET_BREAD_CHAINS)
                                     : (eco.mills >= idx - 1u && eco.bakeries >= idx - 1u);
            if((eco.farms >= requiredFarms && eco.finishedFarms >= minFinishedFarms && prevReady)
               || eco.mills >= idx || eco.bakeries >= idx)
            {
                if(eco.mills < idx)
                {
                    if(canPlace(BuildingType::Mill))
                        return BuildingType::Mill;
                } else
                {
                    if(eco.bakeries < idx && canPlace(BuildingType::Bakery))
                        return BuildingType::Bakery;
                    const unsigned meatCount = std::min(targetMeat, std::max(eco.pigFarms, eco.slaughterhouses));
                    const unsigned minWells = std::min(wellCap, idx + meatCount + extraConsumers);
                    if((eco.wells < minWells
                        || (eco.wells < wellCap && hasUnservedConsumerWithNearbyWellSpot(BuildingType::Bakery)))
                       && canPlace(BuildingType::Well))
                    {
                        return BuildingType::Well;
                    }
                }
            }
        }

        // Zusaetzliche Fleischketten (#3, #4) parallel zu Brot #3/#4 starten (nicht erst nach fertigem Brot #4)
        for(unsigned idx = TARGET_MEAT_CHAINS + 1u; idx <= targetMeat; ++idx)
        {
            const unsigned requiredFarms = 3u + idx;        // 6 fuer Fleisch #3, 7 fuer Fleisch #4
            const unsigned minFinishedFarms = idx + 1u;     // 4 fuer Fleisch #3, 5 fuer Fleisch #4
            const bool prevReady = (idx == TARGET_MEAT_CHAINS + 1u)
                                     ? (eco.pigFarms >= TARGET_MEAT_CHAINS && eco.slaughterhouses >= TARGET_MEAT_CHAINS)
                                     : (eco.pigFarms >= idx - 1u && eco.slaughterhouses >= idx - 1u);
            if((eco.farms >= requiredFarms && eco.finishedFarms >= minFinishedFarms && prevReady)
               || eco.pigFarms >= idx || eco.slaughterhouses >= idx)
            {
                if(eco.pigFarms < idx)
                {
                    if(canPlace(BuildingType::PigFarm))
                        return BuildingType::PigFarm;
                } else
                {
                    if(eco.slaughterhouses < idx && canPlace(BuildingType::Slaughterhouse))
                        return BuildingType::Slaughterhouse;
                    const unsigned breadCount = std::min(targetBread, std::max(eco.mills, eco.bakeries));
                    const unsigned minWells = std::min(wellCap, breadCount + idx + extraConsumers);
                    if((eco.wells < minWells
                        || (eco.wells < wellCap && hasUnservedConsumerWithNearbyWellSpot(BuildingType::PigFarm)))
                       && canPlace(BuildingType::Well))
                    {
                        return BuildingType::Well;
                    }
                }
            }
        }
    }

    return std::nullopt;
}

std::optional<SmartFairAI::BuildRequest> SmartFairAI::selectFoodChainStep(const EconomyState& eco,
                                                                          unsigned maxFarms) const
{
    const unsigned cappedFarms = std::min(maxFarms, getMaxFarms());

    // Immer zuerst ein freigeschaltetes oder angefangenes Trio (Brot 1..4, Fleisch 1..4) eng geclustert komplettieren
    if(const std::optional<BuildingType> trioStep = selectIncompleteFoodChainStep(eco))
        return BuildRequest{*trioStep};

    const Inventory& inv = aii.getInventory();
    const bool canForgeScythes = (eco.metalworks >= 1u || eco.ironSmelters >= 1u);
    const unsigned maxStaffableFarms =
      canForgeScythes ? getMaxFarms() : std::max(2u, inv.people[Job::Farmer] + inv.goods[GoodType::Scythe] + 1u);

    const unsigned maxParallelFarmSites =
      (economyExpansionStage_ >= 3u) ? 5u
                                     : ((economyExpansionStage_ == 2u) ? 4u : ((economyExpansionStage_ == 1u) ? 3u : 2u));
    const unsigned activeFarmSites = (eco.farms > eco.finishedFarms) ? (eco.farms - eco.finishedFarms) : 0u;
    if(activeFarmSites >= maxParallelFarmSites)
        return std::nullopt;

    if(eco.farms < std::min(cappedFarms, maxStaffableFarms) && hasValidSiteForBuilding(BuildingType::Farm, eco))
        return BuildRequest{BuildingType::Farm};

    return std::nullopt;
}

std::optional<BuildingType> SmartFairAI::selectMineToBuild(const EconomyState& eco, bool hasFoodForMines,
                                                           unsigned maxOreMines) const
{
    const auto canPlaceMine = [&](BuildingType mineType) { return hasValidSiteForBuilding(mineType, eco); };
    const unsigned oreMines = eco.getOreMines();
    const unsigned targetGold = getTargetGoldMines();
    const unsigned targetIron = getTargetIronMines();
    const unsigned targetCoal = getTargetCoalMines();
    const unsigned maxGranite = getMaxGraniteMines();
    const unsigned excessIronForFallback =
      (!allGeneralsWeaponFocus_ && eco.ironMines > targetIron) ? (eco.ironMines - targetIron) : 0u;
    const unsigned effectiveOreCap =
      std::min(maxOreMines + excessIronForFallback, getMaxOreMines() + excessIronForFallback);
    const unsigned effectiveTotalCap = getMaxTotalMines() + excessIronForFallback;

    if(oreMines < effectiveOreCap && eco.getTotalMines() < effectiveTotalCap)
    {
        const unsigned baseCoal = allGeneralsWeaponFocus_ ? WEAPON_TARGET_COAL_MINES : NORMAL_TARGET_COAL_MINES;
        const unsigned baseIron = allGeneralsWeaponFocus_ ? WEAPON_TARGET_IRON_MINES : NORMAL_TARGET_IRON_MINES;

        if(allGeneralsWeaponFocus_)
        {
            // Basis Waffenfokus: 1 Goldmine, 4 Eisenminen, 5 Kohleminen (= 10 Minen)
            // Reihenfolge: Kohle & Eisen klar vor Gold
            if(eco.coalMines < 1u && (hasFoodForMines || eco.foodTotal >= 2u) && canPlaceMine(BuildingType::CoalMine))
                return BuildingType::CoalMine;

            if(hasFoodForMines)
            {
                if(eco.ironMines < 1u && canPlaceMine(BuildingType::IronMine))
                    return BuildingType::IronMine;
                if(eco.coalMines < 2u && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
                if(eco.ironMines < 2u && canPlaceMine(BuildingType::IronMine))
                    return BuildingType::IronMine;
                if(eco.coalMines < 3u && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
                if(eco.ironMines < 3u && canPlaceMine(BuildingType::IronMine))
                    return BuildingType::IronMine;
                if(eco.coalMines < 4u && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
                if(eco.goldMines < targetGold && canPlaceMine(BuildingType::GoldMine))
                    return BuildingType::GoldMine;
                if(eco.ironMines < std::min(baseIron, targetIron) && canPlaceMine(BuildingType::IronMine))
                    return BuildingType::IronMine;
                if(eco.coalMines < std::min(baseCoal, targetCoal) && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
            }
        } else
        {
            // Basis Normalprofil: 2 Goldminen, 2 Eisenminen, 5 Kohleminen (+ 1 Granit-Reserve)
            // Reihenfolge: 1. Gold -> 1. Kohle -> 1. Eisen -> 2. Kohle -> 2. Gold -> 2. Eisen -> 3. Kohle -> 4.-5. Kohle
            if(eco.goldMines < 1u && canPlaceMine(BuildingType::GoldMine))
                return BuildingType::GoldMine;

            if(eco.coalMines < 1u && (hasFoodForMines || eco.foodTotal >= 2u) && canPlaceMine(BuildingType::CoalMine))
                return BuildingType::CoalMine;

            if(hasFoodForMines)
            {
                if(eco.ironMines < 1u && canPlaceMine(BuildingType::IronMine))
                    return BuildingType::IronMine;
                if(eco.coalMines < 2u && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
                if(eco.goldMines < targetGold && canPlaceMine(BuildingType::GoldMine))
                    return BuildingType::GoldMine;
                if(eco.ironMines < std::min(baseIron, targetIron) && canPlaceMine(BuildingType::IronMine))
                    return BuildingType::IronMine;
                if(eco.coalMines < 3u && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
                if(eco.coalMines < std::min(baseCoal, targetCoal) && canPlaceMine(BuildingType::CoalMine))
                    return BuildingType::CoalMine;
            }
        }

        // Gestufte Zusatzminen: Eisen und Kohle im Verhaeltnis 6:4 abwechselnd ausbauen
        if(hasFoodForMines && economyExpansionStage_ >= 1u)
        {
            const bool wantCoal = (eco.coalMines < targetCoal) && canPlaceMine(BuildingType::CoalMine);
            const bool wantIron = (eco.ironMines < targetIron) && canPlaceMine(BuildingType::IronMine);
            if(wantCoal && wantIron)
            {
                const unsigned extraCoal = (eco.coalMines > baseCoal) ? (eco.coalMines - baseCoal) : 0u;
                const unsigned extraIron = (eco.ironMines > baseIron) ? (eco.ironMines - baseIron) : 0u;
                return (extraCoal * STAGE2_EXTRA_IRON_MINES <= extraIron * STAGE2_EXTRA_COAL_MINES)
                         ? BuildingType::CoalMine
                         : BuildingType::IronMine;
            }
            if(wantCoal)
                return BuildingType::CoalMine;
            if(wantIron)
                return BuildingType::IronMine;
            if(eco.goldMines < targetGold && canPlaceMine(BuildingType::GoldMine))
                return BuildingType::GoldMine;
        }
    }

    // Reserve-/Notfall-Granitmine (in Normalphase UND Waffenfokus): ohne funktionierende Steinbrueche bei Steinknappheit
    if(maxGranite > 0u && eco.graniteMines < maxGranite && eco.workingQuarries == 0u
       && !hasValidSiteForBuilding(BuildingType::Quarry, eco))
    {
        const bool needGraniteReplacement = (eco.warehouseStones < 18u || eco.stones < 18u);
        if(needGraniteReplacement && canPlaceMine(BuildingType::GraniteMine))
            return BuildingType::GraniteMine;
    }

    return std::nullopt;
}

bool SmartFairAI::hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco, MilitaryRole role,
                                          bool clearingWoodcutter) const
{
    if(!aii.canBuildBuildingtype(bType))
        return false;

    const uint32_t memoKey = (static_cast<uint32_t>(rttr::enumCast(bType)) << 8u)
                             | (static_cast<uint32_t>(role) << 1u) | (clearingWoodcutter ? 1u : 0u);
    const auto memoIt = validSiteMemo_.find(memoKey);
    if(memoIt != validSiteMemo_.end())
        return memoIt->second;

    bool found = false;
    for(const MapPoint pt : getCandidatePointsForBuilding(bType))
    {
        if(scoreBuildingSite(pt, bType, eco, role, clearingWoodcutter) > 0.0)
        {
            found = true;
            break;
        }
    }
    validSiteMemo_.emplace(memoKey, found);
    return found;
}

void SmartFairAI::planNextBuilding(const EconomyState& eco)
{
    // 4C: Gestufter Baustellen-Durchsatz (3..6 Basis, 6..8 Stufe 1, 7..10 Stufe 2, 7..12 Stufe 3)
    const unsigned slotHardCap = (economyExpansionStage_ >= 3u)
                                   ? 12u
                                   : ((economyExpansionStage_ == 2u) ? 10u : ((economyExpansionStage_ == 1u) ? 8u : 7u));
    unsigned maxParallelSites = (eco.woodcutters >= 1u && eco.sawmills >= 1u) ? 3u : 2u;
    if(economyExpansionStage_ >= 3u)
    {
        if(eco.boards >= 24u && eco.stones >= 16u)
            maxParallelSites = 12u;
        else if(eco.boards >= 18u && eco.stones >= 12u)
            maxParallelSites = 10u;
        else if(eco.boards >= 12u && eco.stones >= 8u)
            maxParallelSites = 8u;
        else
            maxParallelSites = 7u;
    } else if(economyExpansionStage_ == 2u)
    {
        if(eco.boards >= 20u && eco.stones >= 14u)
            maxParallelSites = 10u;
        else if(eco.boards >= 14u && eco.stones >= 10u)
            maxParallelSites = 9u;
        else if(eco.boards >= 10u && eco.stones >= 6u)
            maxParallelSites = 8u;
        else
            maxParallelSites = 7u;
    } else if(economyExpansionStage_ == 1u)
    {
        if(eco.boards >= 16u && eco.stones >= 10u)
            maxParallelSites = 8u;
        else if(eco.boards >= 10u && eco.stones >= 6u)
            maxParallelSites = 7u;
        else
            maxParallelSites = 6u;
    } else if(eco.boards >= 20u && eco.stones >= 14u)
        maxParallelSites = 6u;
    else if(eco.boards >= 14u && eco.stones >= 10u)
        maxParallelSites = 5u;
    else if(eco.boards >= 8u && eco.stones >= 5u)
        maxParallelSites = 4u;

    if(maxParallelSites < 4u
       && ((eco.boards >= 6u && needsPeriodicExpansion(eco)) || isCatapultDue(eco)))
    {
        maxParallelSites = 4u;
    }

    // 2C: Reservierter Zusatz-Slot fuer eine faellige Grenz-Burg bei Feindsichtung
    if(eco.boards >= 4u && eco.stones >= 7u
       && (hasUrgentUnfortifiedFrontline(eco) || needsBorderFortress(eco)))
    {
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));
    }

    // Reservierter Zusatz-Slot fuer Gold-Sicherung (Burg/Wachturm an eroberter/frontnaher Goldressource)
    const bool wantsGoldDefense =
      needsGoldDefenseStronghold(eco) && eco.boards >= 4u && eco.stones >= 5u
      && (hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::GoldDefense)
          || hasValidSiteForBuilding(BuildingType::Watchtower, eco, MilitaryRole::GoldDefense));
    if(wantsGoldDefense)
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Fuer dringenden Ersatz einer kuerzlich abgerissenen Mine einen Zusatz-Slot freigeben
    if(eco.boards >= 4u && selectUrgentMineReplacement(eco).has_value())
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Fuer dringende Rodungs-Holzfaeller (z.B. bewaldete Berge / blockierte Expansion) einen Zusatz-Slot freigeben
    if(eco.boards >= 3u && needsClearingWoodcutter(eco, true))
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Fuer die erste Goldmine immer einen Zusatz-Slot freigeben (Engine priorisiert sie auf Platz 1)
    const bool wantsFirstGoldMine =
      (eco.goldMines < 1u && getTargetGoldMines() >= 1u && hasValidSiteForBuilding(BuildingType::GoldMine, eco));
    if(wantsFirstGoldMine)
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Zwingende Notfall-Granitmine (wenn keine Steine mehr erreichbar/verfuegbar sind) niemals durch Queue-Cap blockieren
    const bool wantsEmergencyGraniteMine =
      needsEmergencyGraniteMine(eco) && hasValidSiteForBuilding(BuildingType::GraniteMine, eco);
    if(wantsEmergencyGraniteMine)
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Reservierter Zusatz-Slot fuer die dedizierte Ausbildungsburg (bzw. Notfall-Ausbildungsturm)
    // sowie fuer das gekoppelte Muenzpraegerei + Ausbildungsburg-Paar, damit volle Bauwarteschlangen sie niemals blockieren
    const bool hasMint = hasMintOrSite();
    const bool claimableGold = hasClaimableGoldForInfra();
    const bool needsTrainingFort = wantsTrainingFortress(eco) && !hasDedicatedTrainingFortressOrSite();
    const bool urgentTrainingWithMintOrGold = (hasMint || claimableGold) && !hasDedicatedTrainingFortressOrSite();
    const bool wantsFirstMintPair = claimableGold && eco.mints < 1u;

    const bool wantsSecondTrainingFort = wantsSecondTrainingFortress(eco) && hasValidSecondTrainingFortressSite(eco);

    const bool needsCoupledIronIndustry =
      eco.ironMines >= 1u && (eco.ironSmelters < 1u || eco.armories < 1u)
      && (eco.ironSmelters < 1u ? hasValidSiteForBuilding(BuildingType::Ironsmelter, eco)
                                : hasValidSiteForBuilding(BuildingType::Armory, eco));

    const bool wantsStage1Metalworks =
      economyExpansionStage_ >= 1u && eco.metalworks < 1u && (eco.ironSmelters >= 1u || eco.iron >= 1u)
      && eco.boards >= 4u && hasValidSiteForBuilding(BuildingType::Metalworks, eco);

    if(needsTrainingFort && (urgentTrainingWithMintOrGold || (eco.boards >= 4u && eco.stones >= 5u)))
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));
    if(wantsFirstMintPair || wantsSecondTrainingFort || needsCoupledIronIndustry || wantsStage1Metalworks)
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Reservierter Zusatz-Slot fuer die Komplettierung einer aktiven Brot- oder Fleischkette (Trio sofort buendeln)
    const std::optional<BuildingType> pendingFoodChainStep = selectIncompleteFoodChainStep(eco);
    const bool completingFoodChain = pendingFoodChainStep.has_value();
    const unsigned minStonesForFoodStep = (pendingFoodChainStep == BuildingType::Well) ? 0u : 2u;
    if(completingFoodChain && eco.boards >= 2u && eco.stones >= minStonesForFoodStep)
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));

    // Reservierter Zusatz-Slot fuer fruehe bzw. Expansions-Bauernhoefe, damit die Nahrungsbasis nie stockt
    if((eco.farms < 6u || economyExpansionStage_ >= 1u) && eco.farms < getMaxFarms() && eco.boards >= 3u
       && eco.stones >= 3u && hasValidSiteForBuilding(BuildingType::Farm, eco))
    {
        maxParallelSites = std::min(slotHardCap, std::max(maxParallelSites + 1u, 4u));
    }

    // Im Saegewerk-Notfall, bei abgeschnittenem Holzfaeller, fuer die erste Goldmine, Notfall-Granitmine,
    // beim gekoppelten Muenzpraegerei+Ausbildungsburg-Zug, bei fehlender Ausbildungsburg trotz Muenzpraegerei/Gold,
    // fuer die gekoppelte Eisenindustrie oder fuer die zweite Ausbildungsburg (> 9 Minen) darf eine volle
    // Baustellenliste die Auswahl niemals blockieren
    const bool bypassQueueCapForSelection = eco.needsEmergencySawmillSite || eco.needsEmergencyWoodcutter
                                            || wantsFirstGoldMine || wantsEmergencyGraniteMine || wantsGoldDefense
                                            || urgentTrainingWithMintOrGold || wantsFirstMintPair
                                            || wantsSecondTrainingFort || needsCoupledIronIndustry;
    if(!bypassQueueCapForSelection && eco.activeConstructionSites >= maxParallelSites)
        return;

    const std::optional<BuildRequest> targetOpt = selectNextBuildingType(eco);
    if(!targetOpt.has_value())
        return;

    BuildingType targetType = targetOpt->type;
    MilitaryRole targetRole = targetOpt->role;
    const bool targetClearingWoodcutter = targetOpt->clearingWoodcutter;
    if(!aii.canBuildBuildingtype(targetType))
        return;

    const auto isTrainingRole = [](BuildingType bt, MilitaryRole r) {
        return (bt == BuildingType::Fortress
                && (r == MilitaryRole::TrainingBackland || r == MilitaryRole::TrainingBorderExpansion
                    || r == MilitaryRole::TrainingFallback))
               || (bt == BuildingType::Watchtower && r == MilitaryRole::TrainingFallback);
    };

    const bool isBypassAllowedTarget =
      (targetType == BuildingType::Sawmill && eco.needsEmergencySawmillSite)
      || (targetType == BuildingType::Woodcutter && eco.needsEmergencyWoodcutter)
      || (targetType == BuildingType::GoldMine && wantsFirstGoldMine)
      || (targetType == BuildingType::GraniteMine && wantsEmergencyGraniteMine)
      || (targetRole == MilitaryRole::GoldDefense && wantsGoldDefense)
      || (targetType == BuildingType::Mint && wantsFirstMintPair)
      || (needsCoupledIronIndustry && (targetType == BuildingType::Ironsmelter || targetType == BuildingType::Armory))
      || ((urgentTrainingWithMintOrGold || wantsSecondTrainingFort) && isTrainingRole(targetType, targetRole));
    if(!isBypassAllowedTarget && eco.activeConstructionSites >= maxParallelSites)
        return;

    // Solange eine kritische Mine (insb. Goldmine), erste Muenzpraegerei oder erste Ausbildungsburg im Bau ist,
    // keine zusaetzlichen Nebenbaustellen eroeffnen, wenn Bretter oder Bauarbeiter knapp sind
    const bool hasFinishedCoalMine = !aii.getBuildings(BuildingType::CoalMine).empty();
    const bool hasFinishedIronMine = !aii.getBuildings(BuildingType::IronMine).empty();
    const bool hasFinishedMint = !aii.getBuildings(BuildingType::Mint).empty();
    const bool hasRealTrainingFort = hasRealTrainingFortress();

    bool hasGoldMineSite = false;
    bool hasCriticalMineOrMintSite = false;
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType sType = site->getBuildingType();
        if(sType == BuildingType::GoldMine)
        {
            hasGoldMineSite = true;
            hasCriticalMineOrMintSite = true;
        } else if((sType == BuildingType::CoalMine && !hasFinishedCoalMine)
                  || (sType == BuildingType::IronMine && !hasFinishedIronMine)
                  || (sType == BuildingType::Mint && !hasFinishedMint)
                  || (sType == BuildingType::Fortress && !hasRealTrainingFort))
        {
            hasCriticalMineOrMintSite = true;
        }
    }

    const bool isFoodTrioTarget =
      targetType == BuildingType::Mill || targetType == BuildingType::Bakery || targetType == BuildingType::PigFarm
      || targetType == BuildingType::Slaughterhouse || targetType == BuildingType::Well;
    const bool isHighPriorityBuild =
      isMineBuildingType(targetType) || targetType == BuildingType::Mint || targetType == BuildingType::Fortress
      || (targetType == BuildingType::Metalworks && economyExpansionStage_ >= 1u && eco.metalworks < 1u)
      || (targetType == BuildingType::Ironsmelter && eco.ironSmelters < eco.ironMines)
      || (targetType == BuildingType::Armory && eco.armories < std::min(eco.ironMines, eco.ironSmelters))
      || (targetType == BuildingType::Watchtower
          && (targetRole == MilitaryRole::BorderStronghold || targetRole == MilitaryRole::TrainingFallback
              || targetRole == MilitaryRole::GoldDefense))
      || (isFoodTrioTarget && completingFoodChain && !(hasGoldMineSite && eco.boards < 6u))
      || (targetType == BuildingType::Farm
          && (eco.farms < 6u || economyExpansionStage_ >= 1u || eco.grain < 8u || eco.foodTotal < 12u)
          && !(hasGoldMineSite && eco.boards < 6u))
      || (targetType == BuildingType::Woodcutter
          && (eco.woodcutters < 2u || targetClearingWoodcutter || eco.needsEmergencyWoodcutter))
      || (targetType == BuildingType::Sawmill && (eco.sawmills < 1u || eco.needsEmergencySawmillSite))
      || (targetType == BuildingType::Quarry && eco.quarries < 3u);

    if(hasCriticalMineOrMintSite && !isHighPriorityBuild)
    {
        const unsigned builders = aii.getInventory().people[Job::Builder];
        const unsigned throttleCap = hasGoldMineSite ? ((eco.boards < 8u) ? 2u : 3u) : 3u;
        const bool boardsTight = eco.boards < (hasGoldMineSite ? 12u : 10u);
        const bool buildersTight = eco.activeConstructionSites >= std::max(hasGoldMineSite ? 2u : 3u, builders);
        if((boardsTight || buildersTight) && eco.activeConstructionSites >= std::min(maxParallelSites, throttleCap))
            return;
    }

    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    const std::vector<const noFlag*>& mainFlags = collectMainNetworkFlags();
    std::unordered_set<unsigned> mainFlagKeys;
    mainFlagKeys.reserve(mainFlags.size());
    std::unordered_set<unsigned> mainRoadTileKeys;
    {
        std::unordered_set<const RoadSegment*> visitedSegs;
        for(const noFlag* flag : mainFlags)
        {
            if(!flag)
                continue;
            mainFlagKeys.insert(encode(flag->getPos()));
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                const RoadSegment* seg = flag->getRoute(dir);
                if(!isRoadToFlag(seg) || seg->getF1() != flag || !visitedSegs.insert(seg).second)
                    continue;
                const unsigned segLen = seg->getLength();
                MapPoint cur = flag->getPos();
                for(unsigned step = 0u; step + 1u < segLen; ++step)
                {
                    cur = gwb.getNeighbour(cur, seg->getRoute(step));
                    if(!cur.isValid())
                        break;
                    mainRoadTileKeys.insert(encode(cur));
                }
            }
        }
    }

    auto findBestReachableSpot = [&](BuildingType bType, MilitaryRole role, bool markUnreachable,
                                     MapPoint excludeCenter = MapPoint::invalid(), unsigned excludeRadius = 0u,
                                     MapPoint preferNearCenter = MapPoint::invalid(),
                                     bool clearingWoodcutter = false) -> MapPoint {
        std::vector<std::pair<double, MapPoint>> scored;
        for(const MapPoint pt : getCandidatePointsForBuilding(bType))
        {
            if(excludeCenter.isValid() && gwb.calcDistance(pt, excludeCenter) <= excludeRadius)
                continue;

            double score = scoreBuildingSite(pt, bType, eco, role, clearingWoodcutter);
            if(score > 0.0)
            {
                if(preferNearCenter.isValid())
                {
                    const unsigned nearDist = gwb.calcDistance(pt, preferNearCenter);
                    if(nearDist <= 12u)
                        score += static_cast<double>(13u - nearDist) * 1.5;
                }
                scored.emplace_back(score, pt);
            }
        }

        if(scored.empty())
            return MapPoint::invalid();

        const bool isEmergencySawmill =
          (bType == BuildingType::Sawmill && (eco.needsEmergencySawmillSite || eco.connectedFinishedSawmills == 0u));
        const bool isEmergencyWoodcutter = (bType == BuildingType::Woodcutter && eco.needsEmergencyWoodcutter);
        const bool isTrainingBld = isTrainingRole(bType, role);
        const bool isFirstGoldMine = (bType == BuildingType::GoldMine && eco.goldMines == 0u);
        const bool isFoodProcessor =
          (bType == BuildingType::Mill || bType == BuildingType::Bakery || bType == BuildingType::PigFarm
           || bType == BuildingType::Slaughterhouse || bType == BuildingType::Well);
        const bool isTerritoryWatchtower =
          (bType == BuildingType::Watchtower && role == MilitaryRole::TerritoryDefenseWatchtower);
        const bool isGoldDefense = (role == MilitaryRole::GoldDefense);
        const size_t maxCandidatesToCheck =
          (isEmergencySawmill || isEmergencyWoodcutter || isTrainingBld || isFirstGoldMine || clearingWoodcutter)
            ? 64u
            : ((bType == BuildingType::Farm) ? 48u : ((isTerritoryWatchtower || isGoldDefense) ? 36u : 18u));
        const size_t checkLimit = std::min<size_t>(scored.size(), maxCandidatesToCheck);

        std::vector<std::pair<double, MapPoint>> candidatesToCheck;
        if(bType == BuildingType::Farm && scored.size() > 1u)
        {
            const size_t sortLimit = std::min<size_t>(scored.size(), 160u);
            std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(sortLimit), scored.end(),
                              [](const auto& a, const auto& b) { return a.first > b.first; });
            candidatesToCheck.reserve(checkLimit);
            std::vector<std::pair<double, MapPoint>> skipped;
            skipped.reserve(sortLimit);
            for(size_t i = 0u; i < sortLimit && candidatesToCheck.size() < checkLimit; ++i)
            {
                bool tooClose = false;
                for(const auto& chosen : candidatesToCheck)
                {
                    if(gwb.calcDistance(scored[i].second, chosen.second) < 4u)
                    {
                        tooClose = true;
                        break;
                    }
                }
                if(!tooClose)
                    candidatesToCheck.push_back(scored[i]);
                else
                    skipped.push_back(scored[i]);
            }
            for(size_t i = 0u; i < skipped.size() && candidatesToCheck.size() < checkLimit; ++i)
                candidatesToCheck.push_back(skipped[i]);
        } else
        {
            std::partial_sort(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(checkLimit), scored.end(),
                              [](const auto& a, const auto& b) { return a.first > b.first; });
            candidatesToCheck.assign(scored.begin(), scored.begin() + static_cast<std::ptrdiff_t>(checkLimit));
        }

        const unsigned maxRoadLen =
          (bType == BuildingType::Farm)
            ? 44u
            : ((isMineBuildingType(bType) || isEmergencySawmill || isTrainingBld || isGoldDefense
                || bType == BuildingType::Storehouse)
                 ? 36u
                 : (isFoodProcessor
                      ? 32u
                      : ((clearingWoodcutter || isEmergencyWoodcutter || bType == BuildingType::Watchtower) ? 30u
                                                                                                            : 24u)));

        for(size_t i = 0u; i < candidatesToCheck.size(); ++i)
        {
            const MapPoint pt = candidatesToCheck[i].second;
            const MapPoint flagPos = gwb.getNeighbour(pt, Direction::SouthEast);
            if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                continue;

            const unsigned flagKey = encode(flagPos);
            if(mainFlagKeys.find(flagKey) != mainFlagKeys.end()
               || mainRoadTileKeys.find(flagKey) != mainRoadTileKeys.end())
            {
                return pt;
            }

            if(findShortestRoadToNetwork(flagPos, maxRoadLen, false, pt, false).has_value())
                return pt;
        }

        // Fuer Burgen, Wachtuerme, Notfall-Ausbildungstuerme, Minen, Notfall-Saegewerke, Rodungs-/Notfall-Holzfaeller,
        // Bauernhoefe und Lagerhaeuser bei engem Strassennetz auch T-Kreuzungs-Splits pruefen
        if(bType == BuildingType::Fortress || bType == BuildingType::Watchtower || isTrainingBld
           || isMineBuildingType(bType) || isEmergencySawmill || clearingWoodcutter || isEmergencyWoodcutter
           || bType == BuildingType::Farm || bType == BuildingType::Storehouse)
        {
            for(size_t i = 0u; i < candidatesToCheck.size(); ++i)
            {
                const MapPoint pt = candidatesToCheck[i].second;
                const MapPoint flagPos = gwb.getNeighbour(pt, Direction::SouthEast);
                if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                    continue;

                if(findShortestRoadToNetwork(flagPos, maxRoadLen, false, pt, true).has_value())
                    return pt;
            }
        }

        // Kurzzeitig nicht anschließbare Top-Kandidaten in Cooldown setzen, damit andere Bauauftraege nicht blockieren
        if(markUnreachable && !candidatesToCheck.empty())
        {
            for(size_t i = 0u; i < candidatesToCheck.size(); ++i)
                tempUnreachableCooldown_[encode(candidatesToCheck[i].second)] = currentGF_;
            reservedTrainingCastleSpotsValid_ = false;
            mainRoadSplitPointsValid_ = false;
            validSiteMemo_.clear();
        }

        return MapPoint::invalid();
    };

    auto placeBuildingSite = [&](MapPoint spot, BuildingType bType, MilitaryRole role,
                                 bool clearingWoodcutter = false) {
        if(!spot.isValid())
            return;

        aii.SetBuildingSite(spot, bType);
        lastPlannedSitePos_ = spot;
        lastPlannedSiteGF_ = currentGF_;
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        tickCtx_.reset();
        if(bType == BuildingType::Woodcutter && clearingWoodcutter)
            clearingWoodcutterSpots_.insert(encode(spot));
        if(isMineBuildingType(bType))
        {
            const size_t mineIdx = mineTypeToIndex(bType);
            if(mineIdx < pendingMineReplacements_.size() && pendingMineReplacements_[mineIdx] > 0u)
                --pendingMineReplacements_[mineIdx];
        }

        // Strasse am direkt naechsten NWF-Tick bauen, sobald die Baustelle (inkl. von noBaseBuilding gesetzter Fahne)
        // real auf der Karte liegt -> Engine-Pathfinding sieht die Baustelle selbst und findet den kuerzesten Weg
        nextConnectGF_ = currentGF_ + 1u;

        if(isMilitaryBuildingType(bType))
            lastMilitaryBuildGF_ = currentGF_;
        if((bType == BuildingType::Fortress
            && (role == MilitaryRole::BorderStronghold || role == MilitaryRole::OffensiveExpansion))
           || (bType == BuildingType::Watchtower && role == MilitaryRole::BorderStronghold))
        {
            lastBorderFortressBuildGF_ = currentGF_;
        }
        if(bType == BuildingType::Watchtower && !isTrainingRole(bType, role))
            lastWatchtowerBuildGF_ = currentGF_;
        if(bType == BuildingType::Catapult)
            lastCatapultBuildGF_ = currentGF_;
        if(bType == BuildingType::Storehouse)
            lastStorehouseBuildGF_ = currentGF_;
        if(isTrainingRole(bType, role))
        {
            const bool spotThreatened = isTrainingFortressPositionThreatened(spot, nullptr);
            const bool isFallbackRole =
              (bType != BuildingType::Fortress) || spotThreatened
              || (role == MilitaryRole::TrainingFallback)
              || (role == MilitaryRole::TrainingBorderExpansion && isApproachingEnemyZone(spot));

            if(static_cast<unsigned>(trainingForts_.size()) < getMaxTrainingFortresses())
            {
                if(!isTrainingFortressPos(spot))
                {
                    TrainingFortSlot slot;
                    slot.pos = spot;
                    slot.isFallback = isFallbackRole;
                    slot.pinnedGF = currentGF_;
                    slot.heldGeneralLimit = getMilitaryBuildingCapacity(bType);
                    slot.rotationHoldUntilGF = 0u;
                    trainingForts_.push_back(slot);
                }
            } else
            {
                bool pinnedDirectly = false;
                for(TrainingFortSlot& slot : trainingForts_)
                {
                    const nobMilitary* curMil = findMilitaryBuildingAt(slot.pos);
                    const bool slotIsRealFort =
                      (curMil != nullptr && curMil->getBuildingType() == BuildingType::Fortress);
                    if(curMil == nullptr
                       || (bType == BuildingType::Fortress && role != MilitaryRole::TrainingBackland && !slotIsRealFort))
                    {
                        slot.pos = spot;
                        slot.isFallback = isFallbackRole;
                        slot.pinnedGF = currentGF_;
                        slot.heldGeneralLimit = getMilitaryBuildingCapacity(bType);
                        slot.rotationHoldUntilGF = 0u;
                        pinnedDirectly = true;
                        break;
                    }
                }
                if(!pinnedDirectly && bType == BuildingType::Fortress && role == MilitaryRole::TrainingBackland
                   && hasFallbackTrainingFortress())
                {
                    pendingReplacementTrainingPos_ = spot;
                    pendingReplacementTrainingGF_ = currentGF_;
                }
            }
        }
    };

    auto findBestTrainingSpot = [&](BuildingType& outType, MilitaryRole& outRole) -> MapPoint {
        if(aii.canBuildBuildingtype(BuildingType::Fortress))
        {
            MapPoint spot = findBestReachableSpot(BuildingType::Fortress, MilitaryRole::TrainingBackland, false);
            if(spot.isValid())
            {
                outType = BuildingType::Fortress;
                outRole = MilitaryRole::TrainingBackland;
                return spot;
            }
            spot = findBestReachableSpot(BuildingType::Fortress, MilitaryRole::TrainingBorderExpansion, false);
            if(spot.isValid())
            {
                outType = BuildingType::Fortress;
                outRole = MilitaryRole::TrainingBorderExpansion;
                return spot;
            }
            if(!hasRealTrainingFortress())
            {
                spot = findBestReachableSpot(BuildingType::Fortress, MilitaryRole::TrainingFallback, false);
                if(spot.isValid())
                {
                    outType = BuildingType::Fortress;
                    outRole = MilitaryRole::TrainingFallback;
                    return spot;
                }
            }
        }
        if(!hasAnyCastleSpot() && !hasTrainingWatchtowerOrSite() && aii.canBuildBuildingtype(BuildingType::Watchtower))
        {
            MapPoint spot = findBestReachableSpot(BuildingType::Watchtower, MilitaryRole::TrainingFallback, false);
            if(spot.isValid())
            {
                outType = BuildingType::Watchtower;
                outRole = MilitaryRole::TrainingFallback;
                return spot;
            }
        }
        return MapPoint::invalid();
    };

    // Zwingende Kopplung im exakt selben Zug: Sobald eine Muenzpraegerei gesetzt wird und noch keine
    // dedizierte Ausbildungsburg steht, werden Ausbildungsburg UND Muenzpraegerei im selben NWF-Tick platziert
    if(targetType == BuildingType::Mint && eco.mints < getMaxMints() && !hasDedicatedTrainingFortressOrSite())
    {
        BuildingType fortType = BuildingType::Fortress;
        MilitaryRole fortRole = MilitaryRole::TrainingBackland;
        const MapPoint fortSpot = findBestTrainingSpot(fortType, fortRole);

        // Mindestens Abstand 3 zur Ausbildungsburg halten, damit weder BQCalculator (Radius 2) noch Fahnen kollidieren
        const MapPoint mintSpot = findBestReachableSpot(BuildingType::Mint, MilitaryRole::Any, true, fortSpot,
                                                        fortSpot.isValid() ? 2u : 0u, fortSpot);

        if(fortSpot.isValid())
            placeBuildingSite(fortSpot, fortType, fortRole);
        if(mintSpot.isValid())
            placeBuildingSite(mintSpot, BuildingType::Mint, MilitaryRole::Any);
        return;
    }

    // Zwingende Kopplung im exakt selben Zug: Mit der ersten Eisenmine direkt Eisenschmelze und Waffenschmiede setzen
    if(targetType == BuildingType::IronMine && eco.ironMines == 0u)
    {
        const MapPoint ironSpot = findBestReachableSpot(BuildingType::IronMine, MilitaryRole::Any, true);
        if(ironSpot.isValid())
        {
            placeBuildingSite(ironSpot, BuildingType::IronMine, MilitaryRole::Any);
            MapPoint smelterSpot = MapPoint::invalid();
            if(eco.ironSmelters == 0u && aii.canBuildBuildingtype(BuildingType::Ironsmelter))
            {
                smelterSpot = findBestReachableSpot(BuildingType::Ironsmelter, MilitaryRole::Any, false, ironSpot, 2u,
                                                    ironSpot);
                if(smelterSpot.isValid())
                    placeBuildingSite(smelterSpot, BuildingType::Ironsmelter, MilitaryRole::Any);
            }
            if(eco.armories == 0u && smelterSpot.isValid() && aii.canBuildBuildingtype(BuildingType::Armory))
            {
                const MapPoint armorySpot = findBestReachableSpot(BuildingType::Armory, MilitaryRole::Any, false,
                                                                  smelterSpot, 2u, smelterSpot);
                if(armorySpot.isValid() && gwb.calcDistance(armorySpot, ironSpot) > 2u)
                    placeBuildingSite(armorySpot, BuildingType::Armory, MilitaryRole::Any);
            }
        }
        return;
    }

    MapPoint bestSpot = findBestReachableSpot(targetType, targetRole, true, MapPoint::invalid(), 0u,
                                              MapPoint::invalid(), targetClearingWoodcutter);

    if(!bestSpot.isValid() && targetType == BuildingType::Fortress && !hasDedicatedTrainingFortressOrSite())
    {
        const bool skipClearWait = hasMint || claimableGold || !isBacklandBeingClearedForFortress();
        if(targetRole == MilitaryRole::TrainingBackland && skipClearWait)
        {
            targetRole = MilitaryRole::TrainingBorderExpansion;
            bestSpot = findBestReachableSpot(targetType, targetRole, false);
        }
        if(!bestSpot.isValid()
           && (targetRole == MilitaryRole::TrainingBackland || targetRole == MilitaryRole::TrainingBorderExpansion)
           && (hasMint || claimableGold || canUseFallbackTrainingFortress(eco)) && !hasRealTrainingFortress())
        {
            targetRole = MilitaryRole::TrainingFallback;
            bestSpot = findBestReachableSpot(targetType, targetRole, false);
        }
        if(!bestSpot.isValid() && isTrainingRole(targetType, targetRole) && (hasMint || claimableGold)
           && !hasAnyCastleSpot() && !hasTrainingWatchtowerOrSite()
           && aii.canBuildBuildingtype(BuildingType::Watchtower))
        {
            targetType = BuildingType::Watchtower;
            targetRole = MilitaryRole::TrainingFallback;
            bestSpot = findBestReachableSpot(targetType, targetRole, false);
        }
    }

    if(!bestSpot.isValid() && !eco.sawmillEmergency && !targetClearingWoodcutter && targetType != BuildingType::Sawmill
       && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse
       && targetType != BuildingType::Watchtower && targetType != BuildingType::Fortress
       && targetType != BuildingType::Mint && targetType != BuildingType::Catapult
       && targetType != BuildingType::Storehouse)
    {
        // Wenn der urspruengliche Bauplatz nur voruebergehend nicht erreichbar war, naechsten Tick neu priorisieren
        // statt sofort blind eine Baracke zu bauen; nur bei Bedarf & freiem Expansionsslot ausweichen
        if(!isMineBuildingType(targetType) && targetType != BuildingType::Farm && targetType != BuildingType::Mill
           && targetType != BuildingType::Bakery && targetType != BuildingType::Well
           && eco.activeMilitaryExpansionSites < getMaxParallelExpansionSites(eco)
           && (eco.hqNonGenerals + eco.hqGenerals) >= 1u)
        {
            targetType = BuildingType::Barracks;
            targetRole = MilitaryRole::AllDirectionExpansion;
            if(aii.canBuildBuildingtype(targetType))
                bestSpot = findBestReachableSpot(targetType, targetRole, false);
        }
    }

    if(bestSpot.isValid())
        placeBuildingSite(bestSpot, targetType, targetRole, targetClearingWoodcutter);
}

unsigned SmartFairAI::getStandardWoodcutterTarget(const EconomyState& eco) const
{
    if(eco.storehouses >= 3u && eco.militaryBuildings >= 10u && eco.boards < 18u)
        return (eco.boards < 10u) ? 6u : 5u;
    if(eco.militaryBuildings >= 4u || eco.farms >= 1u)
        return 4u;
    return 2u;
}

unsigned SmartFairAI::getMaxWoodcuttersWithClearing(const EconomyState& eco) const
{
    const unsigned standardTarget = getStandardWoodcutterTarget(eco);
    const Inventory& inv = aii.getInventory();
    const bool canForgeAxes = (eco.metalworks >= 1u || eco.ironSmelters >= 1u);
    const unsigned maxStaffable =
      inv.people[Job::Woodcutter] + inv.goods[GoodType::Axe] + (canForgeAxes ? MAX_EXTRA_CLEARING_WOODCUTTERS : 0u);
    return std::min(standardTarget + MAX_EXTRA_CLEARING_WOODCUTTERS, std::max(standardTarget, maxStaffable));
}

bool SmartFairAI::isTreeCoveredByWoodcutter(MapPoint treePos, unsigned workRadius) const
{
    if(!treePos.isValid())
        return false;
    for(const nobUsual* wc : aii.getBuildings(BuildingType::Woodcutter))
    {
        if(wc && !wc->isProductionDisabled() && gwb.calcDistance(treePos, wc->getPos()) <= workRadius)
            return true;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Woodcutter
           && gwb.calcDistance(treePos, site->getPos()) <= workRadius)
        {
            return true;
        }
    }
    return false;
}

bool SmartFairAI::needsClearingWoodcutter(const EconomyState& eco, bool urgentOnly) const
{
    if(eco.woodcutters < 1u || eco.sawmills < 1u || eco.boards < 2u
       || eco.woodcutters >= getMaxWoodcuttersWithClearing(eco))
    {
        return false;
    }

    const unsigned workRadius = getWoodcutterWorkRadius(gwb);

    // A. Bewaldete Bergfelder im eigenen Gebiet (immer dringend)
    for(const MapPoint pt : getForestedMountainPoints())
    {
        if(!isTreeCoveredByWoodcutter(pt, workRadius))
            return true;
    }

    // B. Durch Baeume blockierte, unverbundene Baustellen (immer dringend)
    if(!unconnectedSiteFirstSeenGF_.empty())
    {
        const unsigned width = gwb.getWidth();
        for(const auto& [siteKey, firstGF] : unconnectedSiteFirstSeenGF_)
        {
            (void)firstGF;
            const MapPoint sitePos(static_cast<MapCoord>(siteKey % width), static_cast<MapCoord>(siteKey / width));
            if(!sitePos.isValid())
                continue;
            const bool hasUncoveredTree = gwb.checkPointsInRadius(
              sitePos, 4,
              [&](const MapPoint treePt, unsigned) {
                  return treePt.isValid() && aii.isOwnTerritory(treePt)
                         && aii.getSurfaceResource(treePt) == AISurfaceResource::Wood
                         && !isTreeCoveredByWoodcutter(treePt, workRadius);
              },
              false);
            if(hasUncoveredTree)
                return true;
        }
    }

    // C. Grenz-/Durchgangs-Blockaden durch Wald ausserhalb von Foerster-Bereichen
    unsigned uncoveredBorder = 0u;
    for(const MapPoint pt : getBorderForestPoints())
    {
        if(distanceToNearestBuildingOrSite(pt, BuildingType::Forester) > 6u
           && !isTreeCoveredByWoodcutter(pt, workRadius))
        {
            ++uncoveredBorder;
        }
    }
    if(urgentOnly)
    {
        if(uncoveredBorder >= 14u
           || (uncoveredBorder >= 5u
               && !hasValidSiteForBuilding(BuildingType::Guardhouse, eco, MilitaryRole::AllDirectionExpansion)
               && !hasValidSiteForBuilding(BuildingType::Barracks, eco, MilitaryRole::AllDirectionExpansion)))
        {
            return true;
        }
    } else if(uncoveredBorder >= 5u)
    {
        return true;
    }

    // D. Flache Castle-/Bauernhof-Flaechen durch Wald blockiert
    const unsigned char myId = aii.getPlayerId();
    unsigned freeCastleSpots = 0u;
    for(const MapPoint cand : getCandidatePointsForBuilding(BuildingType::Fortress))
    {
        if(!gwb.isMilitaryBuildingNearNode(cand, myId))
        {
            if(++freeCastleSpots >= 6u)
                break;
        }
    }
    const bool needsFarmSpace = (eco.farms < getMaxFarms() && !hasValidSiteForBuilding(BuildingType::Farm, eco));
    if(freeCastleSpots == 0u || needsFarmSpace || (!urgentOnly && freeCastleSpots < 6u))
    {
        unsigned uncoveredFlat = 0u;
        for(const MapPoint pt : getFlatForestPoints())
        {
            if(distanceToNearestBuildingOrSite(pt, BuildingType::Forester) > 6u
               && !isTreeCoveredByWoodcutter(pt, workRadius))
            {
                if(++uncoveredFlat >= 4u)
                    return true;
            }
        }
    }

    return false;
}

bool SmartFairAI::hasClaimableGoldForInfra() const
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

bool SmartFairAI::isGoldDiscovered() const
{
    if(hasClaimableGoldForInfra())
        return true;

    return !getVisibleGoldSignPoints().empty();
}

bool SmartFairAI::wantsTrainingFortress(const EconomyState& /*eco*/) const
{
    // Ausbildungsburg erst bauen, sobald Gold gefunden wurde (Variante A: Goldschild, Goldmine oder Gold/Muenzen)
    return isGoldDiscovered();
}

unsigned SmartFairAI::getMaxTrainingFortresses() const
{
    return secondTrainingFortUnlocked_ ? MAX_TRAINING_FORTRESSES_STAGE2 : MAX_TRAINING_FORTRESSES_STAGE1;
}

unsigned SmartFairAI::getDesiredTrainingFortressCount(const EconomyState& eco) const
{
    if(!wantsTrainingFortress(eco) && !hasMintOrSite())
        return 0u;
    if(secondTrainingFortUnlocked_ || eco.productiveMines >= SECOND_TRAINING_FORT_TRIGGER_PRODUCTIVE_MINES)
        return MAX_TRAINING_FORTRESSES_STAGE2;
    return MAX_TRAINING_FORTRESSES_STAGE1;
}

bool SmartFairAI::isTrainingFortressPos(MapPoint pos) const
{
    if(!pos.isValid())
        return false;
    for(const TrainingFortSlot& slot : trainingForts_)
    {
        if(slot.pos == pos)
            return true;
    }
    return false;
}

bool SmartFairAI::isTrainingFortress(const nobMilitary* mil) const
{
    return mil != nullptr && isTrainingFortressPos(mil->getPos());
}

bool SmartFairAI::hasFallbackTrainingFortress() const
{
    for(const TrainingFortSlot& slot : trainingForts_)
    {
        if(slot.isFallback)
            return true;
    }
    return false;
}

bool SmartFairAI::isTrainingFortressPositionThreatened(MapPoint pos, const nobMilitary* mil) const
{
    if(!pos.isValid())
        return false;

    if(mil && (mil->isBeingCaptured() || mil->isUnderAttack()))
        return true;

    const unsigned eMilDist = getLandDistanceToEnemyMilitary(pos);
    const unsigned eBorDist = getLandDistanceToEnemyBorder(pos);

    // Unmittelbarer Landkontakt (Feindgrenze <= 8 oder Feindmilitaer <= 12)
    if(eBorDist <= 8u || eMilDist <= 12u)
        return true;

    // Nur als bedroht werten, wenn Feind landseitig in echter Angriffsnaehe ist
    const bool nearFrontier = (mil && mil->getFrontierDistance() == FrontierDistance::Near && eMilDist <= 22u);
    if(eMilDist > TRAINING_FORT_DIRECT_THREAT_LAND_DIST && !nearFrontier)
        return false;

    // Schirmt ein eigenes fertiges Nicht-Ausbildungs-Militaergebaeude die Burg Richtung Feind ab?
    for(const nobMilitary* other : aii.getMilitaryBuildings())
    {
        if(!other || other == mil || other->isNewBuilt() || other->isBeingCaptured())
            continue;
        if(isTrainingFortressPos(other->getPos()))
            continue;
        if(gwb.calcDistance(pos, other->getPos()) > 16u)
            continue;
        const unsigned otherEnemyDist = getLandDistanceToEnemyMilitary(other->getPos());
        if(otherEnemyDist + 3u <= eMilDist)
            return false;
    }

    return true;
}

bool SmartFairAI::isTrainingFortressThreatened(const nobMilitary* mil) const
{
    if(!mil)
        return false;
    return isTrainingFortressPositionThreatened(mil->getPos(), mil);
}

unsigned SmartFairAI::countSafeBacklandFortresses() const
{
    unsigned count = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos) && !isApproachingEnemyZone(pos) && !isTrainingFortressPositionThreatened(pos, mil))
            ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Fortress)
            continue;
        const MapPoint pos = site->getPos();
        if(!isFrontlineBuilding(pos) && !isApproachingEnemyZone(pos)
           && !isTrainingFortressPositionThreatened(pos, nullptr))
        {
            ++count;
        }
    }
    return count;
}

unsigned SmartFairAI::countDedicatedTrainingFortressesOrSites() const
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    std::unordered_set<unsigned> counted;

    for(const TrainingFortSlot& slot : trainingForts_)
    {
        if(!slot.pos.isValid())
            continue;
        const bool withinGrace =
          (slot.heldGeneralLimit >= 9u && currentGF_ >= slot.pinnedGF
           && (currentGF_ - slot.pinnedGF) < TRAINING_PIN_GRACE_GF);
        if(findMilitaryFortressAt(slot.pos) != nullptr || hasFortressSiteAt(slot.pos) || withinGrace)
            counted.insert(encode(slot.pos));
    }

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos) && !isApproachingEnemyZone(pos) && !isTrainingFortressPositionThreatened(pos, mil))
            counted.insert(encode(pos));
    }

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Fortress)
            continue;
        const MapPoint pos = site->getPos();
        if(!isFrontlineBuilding(pos) && !isApproachingEnemyZone(pos)
           && !isTrainingFortressPositionThreatened(pos, nullptr))
        {
            counted.insert(encode(pos));
        }
    }

    return static_cast<unsigned>(counted.size());
}

bool SmartFairAI::wantsSecondTrainingFortress(const EconomyState& eco) const
{
    return getDesiredTrainingFortressCount(eco) >= 2u && hasDedicatedTrainingFortressOrSite()
           && countDedicatedTrainingFortressesOrSites() < 2u;
}

bool SmartFairAI::hasValidSecondTrainingFortressSite(const EconomyState& eco) const
{
    return hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingBackland);
}

bool SmartFairAI::hasMintOrSite() const
{
    if(!aii.getBuildings(BuildingType::Mint).empty())
        return true;

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Mint)
            return true;
    }
    return false;
}

bool SmartFairAI::hasDedicatedTrainingFortressOrSite() const
{
    return countDedicatedTrainingFortressesOrSites() >= 1u;
}

bool SmartFairAI::hasRealTrainingFortress() const
{
    for(const nobMilitary* tf : findTrainingFortresses())
    {
        if(tf && tf->getBuildingType() == BuildingType::Fortress)
            return true;
    }
    return false;
}

bool SmartFairAI::hasTrainingWatchtowerOrSite() const
{
    for(const TrainingFortSlot& slot : trainingForts_)
    {
        if(const nobMilitary* mil = findMilitaryBuildingAt(slot.pos))
        {
            if(mil->getBuildingType() == BuildingType::Watchtower)
                return true;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Watchtower && site->getPos() == slot.pos)
                return true;
        }
    }

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && !mil->isBeingCaptured() && mil->getBuildingType() == BuildingType::Watchtower)
            return true;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Watchtower)
            return true;
    }
    return false;
}

bool SmartFairAI::isBacklandBeingClearedForFortress() const
{
    // 1B: Zeitfenster begrenzen, damit die Ausbildung bei unguenstigem Gelaende niemals endlos stockt
    if(goldInfraFirstNeededGF_ != 0u && currentGF_ >= goldInfraFirstNeededGF_
       && (currentGF_ - goldInfraFirstNeededGF_) >= BACKLAND_CLEAR_MAX_WAIT_GF)
    {
        return false;
    }

    for(const nobUsual* wc : aii.getBuildings(BuildingType::Woodcutter))
    {
        if(!wc || wc->isProductionDisabled())
            continue;
        const bool clearingCandidate = gwb.checkPointsInRadius(
          wc->getPos(), 7,
          [&](const MapPoint pt, unsigned) {
              if(!pt.isValid() || !aii.isOwnTerritory(pt) || isFrontlineBuilding(pt)
                 || aii.getSurfaceResource(pt) != AISurfaceResource::Wood
                 || gwb.isMilitaryBuildingNearNode(pt, aii.getPlayerId()))
              {
                  return false;
              }

              // Ein Gebaeude im Radius 2 verhindert laut Engine-BQ-Regel (BQCalculator) ohnehin jeden Castle-Bauplatz
              const bool blockedByNearbyBuilding = gwb.checkPointsInRadius(
                pt, 2,
                [&](const MapPoint checkPt, unsigned) {
                    return checkPt.isValid()
                           && (aii.isObjectTypeOnNode(checkPt, NodalObjectType::Building)
                               || aii.isObjectTypeOnNode(checkPt, NodalObjectType::Buildingsite));
                },
                false);
              if(blockedByNearbyBuilding)
                  return false;

              // Nur warten, wenn rund um den Baum ueberhaupt flaches, potenziell bebaubares Land liegt
              // (kein Bergkamm, Felsen oder Kuestenstreifen, auf dem ohnehin kein Castle-Platz entsteht)
              unsigned flatNeighbors = 0u;
              for(const Direction dir : helpers::EnumRange<Direction>{})
              {
                  const MapPoint nb = gwb.getNeighbour(pt, dir);
                  if(!nb.isValid() || !aii.isOwnTerritory(nb))
                      continue;
                  const BuildingQuality nbq = aii.getBuildingQuality(nb);
                  if((nbq != BuildingQuality::Nothing && nbq != BuildingQuality::Mine)
                     || aii.getSurfaceResource(nb) == AISurfaceResource::Wood)
                  {
                      ++flatNeighbors;
                  }
              }
              return flatNeighbors >= 4u;
          },
          false);
        if(clearingCandidate)
            return true;
    }
    return false;
}

bool SmartFairAI::hasAnyCastleSpot() const
{
    const unsigned char myId = aii.getPlayerId();
    for(const MapPoint pt : getCandidatePointsForBuilding(BuildingType::Fortress))
    {
        if(!gwb.isMilitaryBuildingNearNode(pt, myId))
            return true;
    }
    return false;
}

bool SmartFairAI::shouldBuildBorderTrainingFortress(const EconomyState& eco) const
{
    if(!wantsTrainingFortress(eco) || hasDedicatedTrainingFortressOrSite())
        return false;
    const bool immediateTraining = hasMintOrSite() || hasClaimableGoldForInfra();
    if(!immediateTraining && (eco.boards < 4u || eco.stones < 6u))
        return false;
    if(hasValidBacklandFortressSite(eco) || (!immediateTraining && isBacklandBeingClearedForFortress()))
        return false;
    return hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingBorderExpansion);
}

bool SmartFairAI::canUseFallbackTrainingFortress(const EconomyState& eco) const
{
    const bool immediateTraining = hasMintOrSite() || hasClaimableGoldForInfra();
    if(!immediateTraining && isBacklandBeingClearedForFortress())
        return false;
    if(hasRealTrainingFortress())
        return false;
    return hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingFallback);
}

bool SmartFairAI::shouldPauseForestersForGoldInfra() const
{
    const bool needsGoldInfra =
      (hasClaimableGoldForInfra() && !(hasMintOrSite() && hasDedicatedTrainingFortressOrSite()))
      || (isGoldDiscovered() && !hasDedicatedTrainingFortressOrSite() && !hasAnyCastleSpot());
    if(!needsGoldInfra)
        return false;

    // Strenger Notfall-Schutz: Pause nur bei echtem Holz-Stillstand aufheben (Boards < 3 UND kaum noch
    // faellbare Baeume um alle eigenen Holzfaeller zusammen)
    const Inventory& inv = aii.getInventory();
    if(inv.goods[GoodType::Boards] < 3u)
    {
        const auto& woodcutters = aii.getBuildings(BuildingType::Woodcutter);
        if(!woodcutters.empty())
        {
            const unsigned width = gwb.getWidth();
            std::unordered_set<unsigned> uniqueTreeKeys;
            for(const nobUsual* wc : woodcutters)
            {
                if(!wc)
                    continue;
                const bool enoughTrees = gwb.checkPointsInRadius(
                  wc->getPos(), 8,
                  [&](const MapPoint pt, unsigned) {
                      if(aii.isOwnTerritory(pt) && aii.getSurfaceResource(pt) == AISurfaceResource::Wood)
                      {
                          uniqueTreeKeys.insert(static_cast<unsigned>(pt.y) * width + pt.x);
                          return uniqueTreeKeys.size() >= 4u;
                      }
                      return false;
                  },
                  false);
                if(enoughTrees)
                    return true;
            }
            return false;
        }
    }

    return true;
}

bool SmartFairAI::hasDiscoveredResourceForMine(BuildingType mineType) const
{
    for(const MapPoint pt : getCandidatePointsForBuilding(BuildingType::GoldMine))
    {
        unsigned foundAmount = 0u;
        if(hasExploredSignWithResource(pt, mineType, foundAmount) && foundAmount > 0u)
            return true;
    }
    return false;
}

bool SmartFairAI::hasAnyOwnedMineSpot() const
{
    const unsigned width = gwb.getWidth();
    for(const MapPoint pt : getCandidatePointsForBuilding(BuildingType::GoldMine))
    {
        const unsigned key = static_cast<unsigned>(pt.y) * width + pt.x;
        if(depletedMineSpots_.find(key) != depletedMineSpots_.end() && !getSignAt(gwb, pt))
            continue;
        return true;
    }
    return false;
}

bool SmartFairAI::needsEmergencyGraniteMine(const EconomyState& eco) const
{
    const unsigned maxGranite = getMaxGraniteMines();
    if(maxGranite == 0u || eco.graniteMines >= maxGranite)
        return false;
    if(eco.workingQuarries > 0u)
        return false;
    // Echte Bausteine (ohne Steine in Katapulten): falls kein Steinbruch mehr erreichbare Steine abbauen kann
    const bool stonesLow = (eco.warehouseStones < 16u) || (eco.stones < 16u);
    if(!stonesLow)
        return false;
    return !hasValidSiteForBuilding(BuildingType::Quarry, eco);
}

unsigned SmartFairAI::getAccessibleGraniteCount() const
{
    refreshMapCaches();
    return accessibleGraniteCache_;
}

unsigned SmartFairAI::getDesiredQuarries(const EconomyState& eco) const
{
    // Dynamische Steinbruch-Skalierung (2..8) nach tatsaechlicher Groesse der Steinvorkommen & Reichsbedarf
    const unsigned graniteCount = getAccessibleGraniteCount();
    unsigned desired = 2u;

    if(graniteCount >= 8u || eco.stones < 24u || eco.farms >= 1u || eco.militaryBuildings >= 4u)
        desired = 3u;
    if(graniteCount >= 16u || (eco.stones < 20u && eco.militaryBuildings >= 4u) || eco.farms >= 2u
       || eco.fortresses >= 1u)
    {
        desired = 4u;
    }
    if(graniteCount >= 26u && (eco.stones < 45u || eco.militaryBuildings >= 4u || eco.farms >= 1u))
        desired = 5u;
    if(graniteCount >= 38u && (eco.stones < 60u || eco.militaryBuildings >= 6u || eco.farms >= 2u))
        desired = 6u;
    if(graniteCount >= 52u && (eco.stones < 80u || eco.militaryBuildings >= 8u))
        desired = 7u;
    if(graniteCount >= 70u)
        desired = MAX_QUARRIES;

    // Solange noch keine Schlosserei/Eisenverarbeitung existiert, genug Spitzhacken fuer die ersten 3 Erzminen
    // (Gold, Kohle, Eisen) reservieren, damit Steinmetze den Bergleuten nicht alle Start-Spitzhacken wegnehmen
    const Inventory& inv = aii.getInventory();
    const bool canForgeTools = (eco.metalworks >= 1u || eco.ironSmelters >= 1u || eco.iron >= 2u);
    if(!canForgeTools)
    {
        const unsigned reservedMiners = std::max(3u, eco.getTotalMines());
        const unsigned minerPickReserve =
          (reservedMiners > inv.people[Job::Miner]) ? (reservedMiners - inv.people[Job::Miner]) : 0u;
        const unsigned sparePicksForQuarries =
          (inv.goods[GoodType::PickAxe] > minerPickReserve) ? (inv.goods[GoodType::PickAxe] - minerPickReserve) : 0u;
        const unsigned maxSafeQuarries = std::max(1u, inv.people[Job::Stonemason] + sparePicksForQuarries);
        desired = std::min(desired, maxSafeQuarries);
    }

    return std::min(desired, MAX_QUARRIES);
}

unsigned SmartFairAI::getMaxAllowedFisheries() const
{
    const unsigned normalStartRods = nobHQ::getStartInventory(StartWares::Normal)[GoodType::RodAndLine];
    const Inventory& inv = aii.getInventory();
    const unsigned staffableFishers = inv.people[Job::Fisher] + inv.goods[GoodType::RodAndLine];
    return std::min(normalStartRods, staffableFishers);
}

unsigned SmartFairAI::getDesiredFisheries(const EconomyState& eco) const
{
    const unsigned maxAllowed = getMaxAllowedFisheries();
    if(maxAllowed == 0u)
        return 0u;

    // Dynamische Fischer-Skalierung bis zur Anzahl Start-Angeln im Normalzustand (6),
    // strikt begrenzt auf tatsaechlich vorhandene Fischer + Angeln (Schlosserei baut niemals Angeln)
    const unsigned normalStartRods = nobHQ::getStartInventory(StartWares::Normal)[GoodType::RodAndLine];
    unsigned desired = 2u;
    if(eco.militaryBuildings >= 5u || eco.getTotalMines() >= 2u)
        desired = 3u;
    if(eco.militaryBuildings >= 8u || eco.getTotalMines() >= 4u || eco.foodTotal < 12u)
        desired = 4u;
    if(eco.militaryBuildings >= 10u || eco.getTotalMines() >= 5u || eco.foodTotal < 16u)
        desired = 5u;
    if(eco.militaryBuildings >= 12u || eco.getTotalMines() >= 6u || economyExpansionStage_ >= 1u
       || (eco.farms >= 2u && eco.foodTotal < 12u))
        desired = normalStartRods;

    return std::min(desired, maxAllowed);
}

unsigned SmartFairAI::getDesiredHunters(const EconomyState& eco) const
{
    // Dynamische Jaeger-Skalierung (1..4) je nach Reichsgroesse & Nahrungsbedarf
    unsigned desired = 1u;
    if(eco.militaryBuildings >= 6u || eco.getTotalMines() >= 3u)
        desired = 2u;
    if(eco.militaryBuildings >= 10u || eco.getTotalMines() >= 6u)
        desired = 3u;
    if(eco.militaryBuildings >= 15u || (eco.getTotalMines() >= 7u && eco.foodTotal < 18u))
        desired = MAX_HUNTERS;

    const Inventory& inv = aii.getInventory();
    const bool canForgeTools = (eco.metalworks >= 1u || eco.ironSmelters >= 1u);
    const unsigned maxStaffable =
      inv.people[Job::Hunter] + inv.goods[GoodType::Bow] + (canForgeTools ? MAX_HUNTERS : 0u);
    desired = std::min(desired, std::max(1u, maxStaffable));
    return std::min(desired, MAX_HUNTERS);
}

bool SmartFairAI::hasActiveStorehouseSite() const
{
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Storehouse)
            return true;
    }
    return false;
}

bool SmartFairAI::needsForwardStorehouse() const
{
    // Niemals zwei Lagerhaeuser gleichzeitig oder kurz hintereinander bauen
    if(hasActiveStorehouseSite())
        return false;
    if(lastStorehouseBuildGF_ != 0u && currentGF_ >= lastStorehouseBuildGF_
       && (currentGF_ - lastStorehouseBuildGF_) < STOREHOUSE_BUILD_COOLDOWN_GF)
    {
        return false;
    }

    unsigned farActivityCount = 0u;
    auto checkDist = [&](MapPoint pos) -> bool {
        const unsigned dist = distanceToNearestStorehouse(pos);
        if(dist == std::numeric_limits<unsigned>::max())
            return false;
        if(dist > STOREHOUSE_TRIGGER_DIST)
            return true;
        if(dist >= STOREHOUSE_MIN_SPACING)
            ++farActivityCount;
        return false;
    };

    for(const nobBaseMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && checkDist(mil->getPos()))
            return true;
    }

    constexpr BuildingType outerTypes[] = {
      BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine,
      BuildingType::GraniteMine, BuildingType::Farm, BuildingType::Quarry};
    for(const BuildingType bt : outerTypes)
    {
        for(const nobUsual* bld : aii.getBuildings(bt))
        {
            if(bld && checkDist(bld->getPos()))
                return true;
        }
    }

    return farActivityCount >= 3u;
}

unsigned SmartFairAI::getMaxParallelExpansionSites(const EconomyState& eco) const
{
    const unsigned freeTroops = eco.hqNonGenerals + eco.hqGenerals;
    if(eco.woodcutters >= 2u && eco.sawmills >= 1u && eco.boards >= 6u && eco.stones >= 4u && freeTroops >= 2u)
        return 2u;
    return 1u;
}

bool SmartFairAI::hasExpansionSiteNear(MapPoint target, unsigned radius) const
{
    if(!target.isValid())
        return false;
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || !isMilitaryBuildingType(site->getBuildingType()))
            continue;
        if(gwb.calcDistance(site->getPos(), target) <= radius)
            return true;
    }
    return false;
}

bool SmartFairAI::needsPeriodicExpansion(const EconomyState& eco) const
{
    if(eco.woodcutters < 1 || eco.sawmills < 1 || eco.quarries < 1)
        return false;
    const unsigned maxParallelExp = getMaxParallelExpansionSites(eco);
    if(eco.activeMilitaryExpansionSites >= maxParallelExp)
        return false;
    if((eco.hqNonGenerals + eco.hqGenerals) == 0u)
        return false;

    const unsigned interval = (eco.militaryBuildings < 8u) ? EXPANSION_INTERVAL_EARLY_GF : EXPANSION_INTERVAL_LATE_GF;
    const unsigned effectiveInterval =
      (eco.activeMilitaryExpansionSites == 1u && eco.militaryBuildings < 6u) ? std::min(interval, 110u) : interval;
    return currentGF_ >= lastMilitaryBuildGF_ && (currentGF_ - lastMilitaryBuildGF_) >= effectiveInterval;
}

bool SmartFairAI::needsGoldMountainExpansion(const EconomyState& eco) const
{
    if(allGeneralsWeaponFocus_ && eco.goldMines >= getTargetGoldMines())
        return false;

    // Gold-Sicherung (3B): nicht durch eine einzelne fremde Expansions-Baustelle am anderen Kartenrand blockieren
    if(eco.woodcutters < 1u || eco.sawmills < 1u || eco.activeMilitaryExpansionSites >= 3u)
        return false;
    if((eco.hqNonGenerals + eco.hqGenerals) == 0u && eco.militaryBuildings >= 5u)
        return false;

    const bool offShortCooldown =
      (lastMilitaryBuildGF_ == 0u || (currentGF_ >= lastMilitaryBuildGF_ && (currentGF_ - lastMilitaryBuildGF_) >= 60u));

    const std::vector<MapPoint>& goldSigns = getVisibleGoldSignPoints();
    std::vector<MapPoint> goldRefs = goldSigns;
    for(const nobUsual* gm : aii.getBuildings(BuildingType::GoldMine))
    {
        if(gm)
            goldRefs.push_back(gm->getPos());
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::GoldMine)
            goldRefs.push_back(site->getPos());
    }
    if(goldRefs.empty())
        return false;

    // 1. Entdecktes Goldschild liegt noch ausserhalb der Grenze oder sein Fahnenfeld (SE) gehoert uns noch nicht:
    //    sofort sichern (umgeht kurzen Cooldown, solange nahe dem Goldschild noch keine Militaer-Baustelle steht)
    for(const MapPoint gPt : goldSigns)
    {
        const MapPoint se = gwb.getNeighbour(gPt, Direction::SouthEast);
        const bool readyToMine =
          aii.isOwnTerritory(gPt) && se.isValid() && aii.isOwnTerritory(se)
          && (aii.isObjectTypeOnNode(gPt, NodalObjectType::Building)
              || aii.isObjectTypeOnNode(gPt, NodalObjectType::Buildingsite)
              || aii.getBuildingQuality(gPt) == BuildingQuality::Mine);
        if(!readyToMine && getLandDistanceFromOwnTerritory(gPt) <= 30u && !hasExpansionSiteNear(gPt, 10u))
            return true;
    }

    if(!offShortCooldown)
        return false;

    // 2. Gold wurde am Berg entdeckt und angrenzende neutrale Bergfelder (Rest der Gold-/Erzader) sind noch frei:
    //    auch nach 2+ Goldminen prioritär einnehmen, damit dem Gegner keine Goldvorraete ueberlassen werden
    for(const MapPoint mPt : getUnclaimedMountainPoints())
    {
        if(getLandDistanceFromOwnTerritory(mPt) > 28u || hasExpansionSiteNear(mPt, 10u))
            continue;
        for(const MapPoint gRef : goldRefs)
        {
            if(gwb.calcDistance(mPt, gRef) <= 12u)
                return true;
        }
    }

    return false;
}

bool SmartFairAI::needsMountainExpansion(const EconomyState& eco) const
{
    if(eco.woodcutters < 2u || eco.sawmills < 1u
       || eco.activeMilitaryExpansionSites >= getMaxParallelExpansionSites(eco))
    {
        return false;
    }
    if((eco.hqNonGenerals + eco.hqGenerals) == 0u && eco.militaryBuildings >= 6u)
        return false;
    if(lastMilitaryBuildGF_ != 0u && currentGF_ >= lastMilitaryBuildGF_
       && (currentGF_ - lastMilitaryBuildGF_) < 110u)
    {
        return false;
    }

    const unsigned targetGoldMines = getTargetGoldMines();
    const unsigned targetIronMines = getTargetIronMines();
    const unsigned targetCoalMines = getTargetCoalMines();
    const unsigned maxOreMines = getMaxOreMines();

    // 1. Geologen haben Kohle-/Eisenschilder knapp ausserhalb der eigenen Grenze entdeckt
    if(eco.getOreMines() < maxOreMines && !getUnclaimedOreSignPoints().empty())
        return true;

    // 2. Noch kein Berg im Gebiet oder Ziel-Bergbau noch nicht abdeckbar bei nahem neutralem Berg
    const bool missingTargetMineSpot =
      (eco.getOreMines() < getAllowedOreMines(eco))
      && ((eco.goldMines < targetGoldMines && !hasValidSiteForBuilding(BuildingType::GoldMine, eco))
          || (eco.ironMines < targetIronMines && !hasValidSiteForBuilding(BuildingType::IronMine, eco))
          || (eco.coalMines < targetCoalMines && !hasValidSiteForBuilding(BuildingType::CoalMine, eco)));

    if(!hasAnyOwnedMineSpot() || eco.getOreMines() < 8u || missingTargetMineSpot
       || (!isGoldDiscovered() && eco.militaryBuildings < 14u))
    {
        for(const MapPoint mPt : getUnclaimedMountainPoints())
        {
            if(getLandDistanceFromOwnTerritory(mPt) <= 28u)
                return true;
        }
    }

    return false;
}

bool SmartFairAI::hasActiveGoldEconomy() const
{
    const Inventory& inv = aii.getInventory();
    if(inv.goods[GoodType::Gold] > 0u || inv.goods[GoodType::Coins] > 0u)
        return true;

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::GoldMine)
            return true;
    }

    const unsigned width = gwb.getWidth();
    for(const nobUsual* mine : aii.getBuildings(BuildingType::GoldMine))
    {
        if(!mine)
            continue;
        const unsigned key = static_cast<unsigned>(mine->getPos().y) * width + mine->getPos().x;
        const auto exIt = mineExhaustionTicks_.find(key);
        if(exIt == mineExhaustionTicks_.end() || exIt->second < 5u)
            return true;
    }

    return hasDiscoveredResourceForMine(BuildingType::GoldMine);
}

bool SmartFairAI::hasActiveTrainingPipeline() const
{
    bool hasReadyTrainingFort = false;
    for(const nobMilitary* trainingFort : findTrainingFortresses())
    {
        if(trainingFort && !trainingFort->isNewBuilt() && !trainingFort->isBeingCaptured())
        {
            hasReadyTrainingFort = true;
            break;
        }
    }
    if(!hasReadyTrainingFort)
        return false;

    const Inventory& inv = aii.getInventory();
    if(inv.goods[GoodType::Coins] > 0u)
        return true;

    const bool hasFinishedMint = !aii.getBuildings(BuildingType::Mint).empty();
    return hasFinishedMint && hasActiveGoldEconomy();
}

bool SmartFairAI::hasActiveSoldierProduction() const
{
    const Inventory& inv = aii.getInventory();
    const unsigned shields = inv.goods[GoodType::ShieldRomans] + inv.goods[GoodType::ShieldVikings]
                             + inv.goods[GoodType::ShieldAfricans] + inv.goods[GoodType::ShieldJapanese];
    if(inv.goods[GoodType::Sword] > 0u && shields > 0u && inv.goods[GoodType::Beer] > 0u)
        return true;

    const bool hasArmoryOrSite =
      !aii.getBuildings(BuildingType::Armory).empty()
      || std::any_of(aii.getBuildingSites().begin(), aii.getBuildingSites().end(),
                     [](const noBuildingSite* s) { return s && s->getBuildingType() == BuildingType::Armory; });
    const bool hasSmelterOrSite =
      !aii.getBuildings(BuildingType::Ironsmelter).empty()
      || std::any_of(aii.getBuildingSites().begin(), aii.getBuildingSites().end(),
                     [](const noBuildingSite* s) { return s && s->getBuildingType() == BuildingType::Ironsmelter; });
    const bool hasBreweryOrBeer =
      inv.goods[GoodType::Beer] > 0u || !aii.getBuildings(BuildingType::Brewery).empty()
      || std::any_of(aii.getBuildingSites().begin(), aii.getBuildingSites().end(),
                     [](const noBuildingSite* s) { return s && s->getBuildingType() == BuildingType::Brewery; });

    if(hasArmoryOrSite && hasBreweryOrBeer && inv.goods[GoodType::Coal] > 0u
       && (inv.goods[GoodType::Iron] > 0u || (hasSmelterOrSite && inv.goods[GoodType::IronOre] > 0u)))
    {
        return true;
    }

    const unsigned width = gwb.getWidth();
    auto hasActiveMineOrSite = [&](BuildingType mineType) -> bool {
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == mineType)
                return true;
        }
        for(const nobUsual* mine : aii.getBuildings(mineType))
        {
            if(!mine)
                continue;
            const unsigned key = static_cast<unsigned>(mine->getPos().y) * width + mine->getPos().x;
            const auto exIt = mineExhaustionTicks_.find(key);
            if(exIt == mineExhaustionTicks_.end() || exIt->second < 5u)
                return true;
        }
        return hasDiscoveredResourceForMine(mineType);
    };

    if(hasActiveMineOrSite(BuildingType::IronMine) && hasActiveMineOrSite(BuildingType::CoalMine))
        return true;

    // Solange eine aktive Gold-Ausbildung noch Nicht-Generaele hochstuft, verbessert sich die Kampfkraft noch
    if(hasActiveTrainingPipeline())
    {
        constexpr std::array<Job, 4> nonGeneralJobs = {
          Job::Private, Job::PrivateFirstClass, Job::Sergeant, Job::Officer};
        for(const nobBaseWarehouse* wh : aii.getStorehouses())
        {
            if(!wh)
                continue;
            for(const Job job : nonGeneralJobs)
            {
                if(wh->getNumRealFigures(job) > 0u)
                    return true;
            }
        }
        for(const nobMilitary* trainingFort : findTrainingFortresses())
        {
            if(!trainingFort)
                continue;
            for(const nofPassiveSoldier& soldier : trainingFort->getTroops())
            {
                if(static_cast<unsigned>(soldier.getRank()) < 4u)
                    return true;
            }
        }
    }

    return false;
}

bool SmartFairAI::isDepletedEndgame() const
{
    if(frontContactStartGF_ == 0u)
        return false;
    if(currentGF_ < 12000u && depletedMineSpots_.size() < 3u)
        return false;
    if(hasActiveSoldierProduction())
        return false;

    constexpr std::array<Job, 5> soldierJobs = {
      Job::Private, Job::PrivateFirstClass, Job::Sergeant, Job::Officer, Job::General};
    unsigned freeTroops = 0u;
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;
        for(const Job job : soldierJobs)
            freeTroops += wh->getNumRealFigures(job);
    }
    return freeTroops <= 1u;
}

unsigned SmartFairAI::getFrontStagnationGF() const
{
    if(frontContactStartGF_ == 0u)
        return 0u;
    const unsigned referenceGF = std::max({frontContactStartGF_, lastAttackGF_, lastFrontProgressGF_});
    return (currentGF_ >= referenceGF) ? (currentGF_ - referenceGF) : 0u;
}

bool SmartFairAI::hasEnemyTargetInSoldierAttackRange(bool forceRefresh) const
{
    if(!attackRangeCacheValid_ || forceRefresh || currentGF_ < lastAttackRangeCheckGF_
       || (currentGF_ - lastAttackRangeCheckGF_) >= 45u)
    {
        bool inRange = false;
        bool unreachableHq = false;
        // Echte Engine-Reichweite pruefen (relaxReserve=true -> minKeep=1), damit der Patt-Timer auch anlaeuft,
        // wenn Frontgebaeude nur noch 2 Soldaten (1 Angreifer) uebrig haben
        for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
        {
            if(enemyMil && !enemyMil->isBeingCaptured()
               && evaluateAvailableAttackForce(enemyMil->getPos(), false, true).totalSoldiers > 0u)
            {
                inRange = true;
                break;
            }
        }
        for(const nobBaseWarehouse* enemyWh : findVisibleEnemyAttackableWarehouses())
        {
            if(!enemyWh)
                continue;
            const bool isHq = (enemyWh->getBuildingType() == BuildingType::Headquarters);
            if(inRange && (!isHq || unreachableHq))
                continue;
            const bool canAttack = (evaluateAvailableAttackForce(enemyWh->getPos(), isHq, true).totalSoldiers > 0u);
            if(canAttack)
                inRange = true;
            else if(isHq && getLandDistanceFromOwnTerritory(enemyWh->getPos()) < LAND_DIST_INF)
                unreachableHq = true;
            if(inRange && unreachableHq)
                break;
        }
        cachedHasEnemyInAttackRange_ = inRange;
        cachedHasUnreachableEnemyHq_ = unreachableHq;
        lastAttackRangeCheckGF_ = currentGF_;
        attackRangeCacheValid_ = true;
    }
    return cachedHasEnemyInAttackRange_;
}

bool SmartFairAI::hasVisibleUnreachableEnemyHq(bool forceRefresh) const
{
    if(!attackRangeCacheValid_ || forceRefresh || currentGF_ < lastAttackRangeCheckGF_
       || (currentGF_ - lastAttackRangeCheckGF_) >= 45u)
    {
        (void)hasEnemyTargetInSoldierAttackRange(forceRefresh);
    }
    return cachedHasUnreachableEnemyHq_;
}

bool SmartFairAI::needsOffensiveExpansion(const EconomyState& eco) const
{
    if(eco.woodcutters < 2u || eco.sawmills < 1u || (eco.quarries < 1u && eco.graniteMines < 1u && eco.stones < 6u))
        return false;
    if(eco.activeMilitaryExpansionSites >= getMaxParallelExpansionSites(eco))
        return false;

    const unsigned freeTroops = eco.hqNonGenerals + eco.hqGenerals;
    const bool pushingToEnemyHq = hasVisibleUnreachableEnemyHq();
    const bool targetInRange = hasEnemyTargetInSoldierAttackRange();
    const bool endgamePush = (getFrontStagnationGF() >= ATTACK_STALEMATE_CONCENTRATE_GF || isDepletedEndgame())
                             && (!targetInRange || pushingToEnemyHq);
    const unsigned minFreeTroops = endgamePush ? 1u : 2u;
    if(freeTroops < minFreeTroops)
        return false;

    const bool hasReachableEnemies =
      !findReachableEnemyMilitaryBuildings().empty() || !getEnemyBorderPoints().empty();
    bool hasReachableEnemyWarehouse = false;
    if(!hasReachableEnemies)
    {
        for(const nobBaseWarehouse* enemyWh : findVisibleEnemyAttackableWarehouses())
        {
            if(enemyWh && getLandDistanceFromOwnTerritory(enemyWh->getPos()) < LAND_DIST_INF)
            {
                hasReachableEnemyWarehouse = true;
                break;
            }
        }
    }
    if(!hasReachableEnemies && !hasReachableEnemyWarehouse)
        return false;

    if(!pushingToEnemyHq && targetInRange && eco.hqGenerals < 2u && freeTroops < 6u)
        return false;

    const unsigned interval =
      pushingToEnemyHq ? OFFENSIVE_EXPANSION_INTERVAL_GF
                       : (targetInRange ? (OFFENSIVE_EXPANSION_INTERVAL_GF + 60u) : OFFENSIVE_EXPANSION_INTERVAL_GF);
    return lastMilitaryBuildGF_ == 0u
           || (currentGF_ >= lastMilitaryBuildGF_ && (currentGF_ - lastMilitaryBuildGF_) >= interval);
}

bool SmartFairAI::hasActiveReachableFront() const
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && isFrontlineBuilding(mil->getPos()))
            return true;
    }
    if(!findReachableEnemyMilitaryBuildings().empty())
        return true;
    return !getEnemyBorderPoints().empty();
}

unsigned SmartFairAI::countActiveFrontCatapults() const
{
    const bool activeFront = hasActiveReachableFront();
    auto isActiveCatapultPos = [&](MapPoint pos) -> bool {
        if(!pos.isValid())
            return false;
        if(activeFront)
        {
            if(isFrontlineBuilding(pos))
                return true;
            if(getLandDistanceToEnemyMilitary(pos) <= 26u || getLandDistanceToEnemyBorder(pos) <= 18u)
                return true;
            return distanceToNearestOwnFrontline(pos) <= 14u;
        }
        return getBorderlandValue(pos) > 0;
    };

    unsigned count = 0u;
    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(catapult && isActiveCatapultPos(catapult->getPos()))
            ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Catapult && isActiveCatapultPos(site->getPos()))
            ++count;
    }
    return count;
}

unsigned SmartFairAI::getMaxCatapults() const
{
    unsigned frontMilCount = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && isFrontlineBuilding(mil->getPos()))
            ++frontMilCount;
    }

    if(frontMilCount == 0u && !hasActiveReachableFront())
        return (aii.getMilitaryBuildings().size() >= 8u) ? PEACE_CATAPULT_CAP : 1u;

    return std::clamp(2u + frontMilCount / 2u, 2u, MAX_CATAPULT_CAP);
}

bool SmartFairAI::isCatapultDue(const EconomyState& eco) const
{
    if(!aii.canBuildCatapult())
        return false;
    if(countActiveFrontCatapults() >= getMaxCatapults())
        return false;

    const bool activeFront = hasActiveReachableFront();
    if(activeFront)
    {
        if(eco.stones < 12u || eco.boards < 4u)
            return false;
        if(eco.quarries < 1u && eco.graniteMines < 1u && eco.stones < 18u)
            return false;
        if(eco.militaryBuildings < 3u)
            return false;

        if(lastCatapultBuildGF_ == 0u)
            return currentGF_ >= CATAPULT_BUILD_INTERVAL_FRONT_GF;
        return currentGF_ >= lastCatapultBuildGF_
               && (currentGF_ - lastCatapultBuildGF_) >= CATAPULT_BUILD_INTERVAL_FRONT_GF;
    }

    // Zone 2 (ohne erreichbare Front): nur selten praeventiv und erst ab gefestigter Basiswirtschaft
    if(eco.farms < 1u || eco.stones < 16u || eco.boards < 6u || eco.militaryBuildings < 5u)
        return false;
    if(eco.quarries < 1u && eco.graniteMines < 1u && eco.stones < 24u)
        return false;

    if(lastCatapultBuildGF_ == 0u)
        return currentGF_ >= CATAPULT_BUILD_INTERVAL_PEACE_GF;

    return currentGF_ >= lastCatapultBuildGF_
           && (currentGF_ - lastCatapultBuildGF_) >= CATAPULT_BUILD_INTERVAL_PEACE_GF;
}

bool SmartFairAI::hasHighPriorityCatapultSite(const EconomyState& eco) const
{
    if(!aii.canBuildBuildingtype(BuildingType::Catapult))
        return false;

    for(const MapPoint pt : getCandidatePointsForBuilding(BuildingType::Catapult))
    {
        if(scoreBuildingSite(pt, BuildingType::Catapult, eco) >= 95.0)
            return true;
    }
    return false;
}

unsigned SmartFairAI::countFrontFortresses(bool includeBeingCaptured) const
{
    unsigned count = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || (!includeBeingCaptured && mil->isBeingCaptured()) || mil->getBuildingType() != BuildingType::Fortress)
            continue;
        if(isTrainingFortressPos(mil->getPos()))
            continue;
        ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Fortress)
            continue;
        if(isTrainingFortressPos(site->getPos())
           || (pendingReplacementTrainingPos_.has_value() && site->getPos() == *pendingReplacementTrainingPos_))
        {
            continue;
        }
        ++count;
    }
    return count;
}

bool SmartFairAI::hasActiveFrontFortressSite() const
{
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Fortress)
            continue;
        if(isTrainingFortressPos(site->getPos())
           || (pendingReplacementTrainingPos_.has_value() && site->getPos() == *pendingReplacementTrainingPos_))
        {
            continue;
        }
        return true;
    }
    return false;
}

unsigned SmartFairAI::countOwnWatchtowers(bool includeBeingCaptured) const
{
    unsigned count = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || (!includeBeingCaptured && mil->isBeingCaptured())
           || mil->getBuildingType() != BuildingType::Watchtower)
        {
            continue;
        }
        if(isTrainingFortressPos(mil->getPos()))
            continue;
        ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Watchtower)
            continue;
        if(isTrainingFortressPos(site->getPos()))
            continue;
        ++count;
    }
    return count;
}

bool SmartFairAI::hasActiveWatchtowerSite() const
{
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Watchtower)
            continue;
        if(isTrainingFortressPos(site->getPos()))
            continue;
        return true;
    }
    return false;
}

unsigned SmartFairAI::getMaxFrontFortresses(const EconomyState& eco) const
{
    if(eco.farms >= 3u && eco.getTotalMines() >= 6u)
        return MAX_FRONT_FORTRESSES;
    if((eco.farms >= 2u && eco.getTotalMines() >= 4u)
       || (hasActiveReachableFront() && (eco.farms >= 1u || eco.getTotalMines() >= 3u)
           && ((eco.hqGenerals + eco.hqNonGenerals) >= 5u || eco.militaryBuildings >= 6u)))
    {
        return 3u;
    }
    return 2u;
}

bool SmartFairAI::hasTroopReserveForNewStronghold(const EconomyState& eco, BuildingType type) const
{
    const unsigned currentFrontForts = countFrontFortresses(true);
    const unsigned totalOwnWatchtowers = countOwnWatchtowers(true);
    if(type == BuildingType::Fortress && currentFrontForts == 0u)
        return (eco.hqGenerals + eco.hqNonGenerals) >= 1u || eco.militaryBuildings >= 2u;

    unsigned totalFrontSlots = 0u;
    unsigned totalFrontTroops = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isNewBuilt())
            continue;
        if(isTrainingFortressPos(mil->getPos()))
            continue;
        if(isFrontlineBuilding(mil->getPos()))
        {
            totalFrontSlots += mil->getMaxTroopsCt();
            totalFrontTroops += mil->getNumTroops();
        }
    }

    const unsigned freeTroops = eco.hqGenerals + eco.hqNonGenerals;
    const unsigned unfilledFrontSlots = (totalFrontSlots > totalFrontTroops) ? (totalFrontSlots - totalFrontTroops) : 0u;

    if(type == BuildingType::Fortress)
    {
        // Wenn bereits genug (z.B. vom Gegner eroberte) Front-Burgen stehen und bestehende Frontplaetze
        // oder freie Reserven knapp sind, keine weiteren eigenen Burgen bauen
        if(currentFrontForts >= 2u && (unfilledFrontSlots > 4u || freeTroops < 5u))
            return false;
        if(currentFrontForts >= 1u && unfilledFrontSlots > 6u && freeTroops < 4u)
            return false;
    } else if(type == BuildingType::Watchtower)
    {
        if(totalOwnWatchtowers >= getMaxTerritoryWatchtowers(eco))
            return false;
        if(currentFrontForts == 0u && totalOwnWatchtowers == 0u)
            return freeTroops >= 1u || eco.militaryBuildings >= 2u;
        if(freeTroops < 2u)
            return false;
        if(unfilledFrontSlots > 6u && freeTroops < 4u)
            return false;
    }

    return true;
}

bool SmartFairAI::hasUrgentUnfortifiedFrontline(const EconomyState& eco) const
{
    if(hasActiveFrontFortressSite())
        return false;

    const unsigned currentFrontForts = countFrontFortresses(true);
    if(currentFrontForts >= getMaxFrontFortresses(eco))
        return false;

    if(!hasTroopReserveForNewStronghold(eco, BuildingType::Fortress))
        return false;

    // Ungedeckte akute Frontabschnitte (0 eigene Burgen im 18er-Radius) umgehen den Cooldown (2B),
    // damit eine zweite bedrohte Flanke nicht schutzlos liegen bleibt
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || !isFrontlineBuilding(mil->getPos()))
            continue;

        if(countOwnFrontFortressesNear(mil->getPos(), BORDER_FORTRESS_COVER_RADIUS, true) == 0u)
            return true;
    }

    if(currentFrontForts > 0u && lastBorderFortressBuildGF_ != 0u && currentGF_ >= lastBorderFortressBuildGF_
       && (currentGF_ - lastBorderFortressBuildGF_) < BORDER_FORTRESS_COOLDOWN_GF)
    {
        return false;
    }

    for(const MapPoint ePt : getEnemyBorderPoints())
    {
        bool ownNearBorder = false;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && isFrontlineBuilding(mil->getPos()) && gwb.calcDistance(ePt, mil->getPos()) <= 15u)
            {
                ownNearBorder = true;
                break;
            }
        }
        if(ownNearBorder && countOwnFrontFortressesNear(ePt, BORDER_FORTRESS_COVER_RADIUS, true) == 0u)
            return true;
    }

    return false;
}

unsigned SmartFairAI::countBacklandFortresses() const
{
    unsigned count = 0;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && !mil->isBeingCaptured() && mil->getBuildingType() == BuildingType::Fortress
           && !isFrontlineBuilding(mil->getPos()))
        {
            ++count;
        }
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Fortress && !isFrontlineBuilding(site->getPos()))
            ++count;
    }
    return count;
}

unsigned SmartFairAI::countOwnFrontFortressesNear(MapPoint center, unsigned radius, bool includeBeingCaptured) const
{
    unsigned count = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || (!includeBeingCaptured && mil->isBeingCaptured()) || mil->getBuildingType() != BuildingType::Fortress)
            continue;
        if(isTrainingFortressPos(mil->getPos()))
            continue;
        if(gwb.calcDistance(center, mil->getPos()) <= radius)
            ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Fortress)
            continue;
        if(isTrainingFortressPos(site->getPos())
           || (pendingReplacementTrainingPos_.has_value() && site->getPos() == *pendingReplacementTrainingPos_))
        {
            continue;
        }
        if(gwb.calcDistance(center, site->getPos()) <= radius)
            ++count;
    }
    return count;
}

unsigned SmartFairAI::countOwnStrongholdsNear(MapPoint center, unsigned radius, bool includeBeingCaptured) const
{
    unsigned count = 0u;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || (!includeBeingCaptured && mil->isBeingCaptured()))
            continue;
        const BuildingType bt = mil->getBuildingType();
        if(bt != BuildingType::Fortress && bt != BuildingType::Watchtower)
            continue;
        if(isTrainingFortressPos(mil->getPos()))
            continue;
        if(gwb.calcDistance(center, mil->getPos()) <= radius)
            ++count;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType bt = site->getBuildingType();
        if(bt != BuildingType::Fortress && bt != BuildingType::Watchtower)
            continue;
        if(isTrainingFortressPos(site->getPos())
           || (pendingReplacementTrainingPos_.has_value() && site->getPos() == *pendingReplacementTrainingPos_))
        {
            continue;
        }
        if(gwb.calcDistance(center, site->getPos()) <= radius)
            ++count;
    }
    return count;
}

bool SmartFairAI::hasValidBacklandFortressSite(const EconomyState& eco) const
{
    return hasValidSiteForBuilding(BuildingType::Fortress, eco, MilitaryRole::TrainingBackland);
}

bool SmartFairAI::needsBorderFortress(const EconomyState& eco) const
{
    // Nie zwei Grenz-Burgen gleichzeitig bauen, Limit nach Wirtschaftsstufe, eroberten Burgen & Truppenreserve einhalten
    if(hasActiveFrontFortressSite())
        return false;

    const unsigned currentFrontForts = countFrontFortresses(true);
    if(currentFrontForts >= getMaxFrontFortresses(eco))
        return false;

    if(!hasTroopReserveForNewStronghold(eco, BuildingType::Fortress))
        return false;

    // 1. Akuter Frontabschnitt ohne eigene Burg im 18er-Radius (umgeht Cooldown fuer ungedeckte zweite Flanke, 2B)
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        if(countOwnFrontFortressesNear(pos, BORDER_FORTRESS_COVER_RADIUS, true) == 0u)
            return true;
    }

    if(currentFrontForts > 0u && lastBorderFortressBuildGF_ != 0u && currentGF_ >= lastBorderFortressBuildGF_
       && (currentGF_ - lastBorderFortressBuildGF_) < BORDER_FORTRESS_COOLDOWN_GF)
    {
        return false;
    }

    // 2. Fruehwarn-Zone (2A): sobald ein eigener Grenzabschnitt in Annäherungsdistanz zum Feind liegt
    //    (<= 36 Landfelder zu Feindmilitaer oder <= 24 zu Feindgrenze), praeventiv 1 Deckungs-Burg vorziehen
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isApproachingEnemyZone(pos))
            continue;

        if(countOwnFrontFortressesNear(pos, BORDER_FORTRESS_COVER_RADIUS, true) == 0u)
            return true;
    }

    // 3. Bei landseitig erreichbarer Feindsichtung: 1 Front-/Fruehwarn-Burg pro Abschnitt
    for(const nobMilitary* enemy : findReachableEnemyMilitaryBuildings())
    {
        if(!enemy)
            continue;
        const MapPoint ePos = enemy->getPos();

        bool ownApproachingNearby = false;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && (isFrontlineBuilding(mil->getPos()) || isApproachingEnemyZone(mil->getPos()))
               && gwb.calcDistance(ePos, mil->getPos()) <= 34u)
            {
                ownApproachingNearby = true;
                break;
            }
        }
        if(ownApproachingNearby && countOwnFrontFortressesNear(ePos, 26u, true) == 0u)
            return true;
    }

    // 4. Landseitig erreichbarer Grenzkontakt/Annaeherung ohne sichtbares Feindgebaeude: 1 Burg im 18er Radius
    for(const MapPoint ePt : getEnemyBorderPoints())
    {
        bool ownNearBorder = false;
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && (isFrontlineBuilding(mil->getPos()) || isApproachingEnemyZone(mil->getPos()))
               && gwb.calcDistance(ePt, mil->getPos()) <= EARLY_WARNING_BORDER_LAND_DIST)
            {
                ownNearBorder = true;
                break;
            }
        }
        if(ownNearBorder && countOwnFrontFortressesNear(ePt, BORDER_FORTRESS_COVER_RADIUS, true) == 0u)
            return true;
    }

    return false;
}

bool SmartFairAI::needsBorderWatchtower(const EconomyState& eco) const
{
    // Nie parallel zu einer laufenden Burg- oder Wachturm-Baustelle bauen; hartes Cap & Cooldown einhalten
    if(hasActiveFrontFortressSite() || hasActiveWatchtowerSite())
        return false;

    const unsigned currentWatchtowers = countOwnWatchtowers(true);
    if(currentWatchtowers >= getMaxTerritoryWatchtowers(eco))
        return false;

    if(!hasTroopReserveForNewStronghold(eco, BuildingType::Watchtower))
        return false;

    if((currentWatchtowers > 0u || countFrontFortresses(true) > 0u) && lastBorderFortressBuildGF_ != 0u
       && currentGF_ >= lastBorderFortressBuildGF_
       && (currentGF_ - lastBorderFortressBuildGF_) < BORDER_FORTRESS_COOLDOWN_GF)
    {
        return false;
    }

    // Wachtuerme ausschliesslich fuer akute, ungedeckte Frontabschnitte (nie in der weiten Fruehwarnzone)
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint pos = mil->getPos();
        if(!isFrontlineBuilding(pos))
            continue;

        if(countOwnStrongholdsNear(pos, BORDER_WATCHTOWER_COVER_RADIUS, true) == 0u)
            return true;
    }
    return false;
}

bool SmartFairAI::hasValidBorderStrongholdSite(BuildingType type, const EconomyState& eco) const
{
    return hasValidSiteForBuilding(type, eco, MilitaryRole::BorderStronghold);
}

unsigned SmartFairAI::getMaxTerritoryWatchtowers(const EconomyState& eco) const
{
    const unsigned cap = (economyExpansionStage_ >= 3u)
                           ? 14u
                           : ((economyExpansionStage_ == 2u) ? 12u : ((economyExpansionStage_ == 1u) ? 11u : 10u));
    return std::clamp(2u + eco.militaryBuildings / 3u, 3u, cap);
}

bool SmartFairAI::needsTerritoryWatchtower(const EconomyState& eco) const
{
    if(hasActiveWatchtowerSite())
        return false;
    if(eco.woodcutters < 2u || eco.sawmills < 1u || (eco.workingQuarries < 1u && eco.graniteMines < 1u))
        return false;
    if(countOwnWatchtowers(true) >= getMaxTerritoryWatchtowers(eco))
        return false;

    // Keine Steine binden, solange die erste Ausbildungsburg noch angespart wird
    if(wantsTrainingFortress(eco) && !hasDedicatedTrainingFortressOrSite() && !hasRealTrainingFortress())
        return false;

    if((eco.hqGenerals + eco.hqNonGenerals) < 2u)
        return false;

    const bool frontCooldownOk =
      (lastWatchtowerBuildGF_ == 0u
       || (currentGF_ >= lastWatchtowerBuildGF_
           && (currentGF_ - lastWatchtowerBuildGF_) >= TERRITORY_WATCHTOWER_COOLDOWN_FRONT_GF));
    if(frontCooldownOk && eco.boards >= 5u && eco.stones >= 7u)
    {
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil || isTrainingFortress(mil))
                continue;
            const MapPoint pos = mil->getPos();
            if(!isFrontlineBuilding(pos) && !isApproachingEnemyZone(pos))
                continue;
            if(countOwnStrongholdsNear(pos, WATCHTOWER_GRID_COVER_RADIUS, true) == 0u)
                return true;
        }
    }

    const bool peaceCooldownOk =
      (lastWatchtowerBuildGF_ == 0u
       || (currentGF_ >= lastWatchtowerBuildGF_
           && (currentGF_ - lastWatchtowerBuildGF_) >= TERRITORY_WATCHTOWER_COOLDOWN_PEACE_GF));
    if(!peaceCooldownOk || eco.militaryBuildings < 4u || eco.farms < 4u || eco.boards < 8u || eco.stones < 10u)
        return false;

    const nobHQ* hq = aii.getHeadquarter();
    const MapPoint hqPos = hq ? hq->getPos() : MapPoint::invalid();

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || isTrainingFortress(mil))
            continue;
        const MapPoint pos = mil->getPos();
        if(hqPos.isValid() && gwb.calcDistance(pos, hqPos) < 10u)
            continue;
        if(countOwnStrongholdsNear(pos, WATCHTOWER_GRID_COVER_RADIUS, true) == 0u)
            return true;
    }

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || wh->getBuildingType() == BuildingType::Headquarters)
            continue;
        const MapPoint pos = wh->getPos();
        if(hqPos.isValid() && gwb.calcDistance(pos, hqPos) < 10u)
            continue;
        if(countOwnStrongholdsNear(pos, WATCHTOWER_GRID_COVER_RADIUS, true) == 0u)
            return true;
    }

    return false;
}

bool SmartFairAI::hasValidTerritoryWatchtowerSite(const EconomyState& eco) const
{
    return hasValidSiteForBuilding(BuildingType::Watchtower, eco, MilitaryRole::TerritoryDefenseWatchtower);
}

bool SmartFairAI::isGoldDefenseAnchorCovered(MapPoint pt) const
{
    if(!pt.isValid())
        return false;

    if(countOwnStrongholdsNear(pt, GOLD_DEFENSE_COVER_RADIUS, true) > 0u)
        return true;

    // Nicht eigene neutrale Ex-Feind-Goldspots muessen weiterhin direkt im 11er-Radius gesichert werden
    if(!aii.isOwnTerritory(pt))
        return false;

    const bool acuteFrontline = isFrontlineBuilding(pt);
    if(!acuteFrontline)
    {
        if(const nobHQ* hq = aii.getHeadquarter();
           hq && gwb.calcDistance(pt, hq->getPos()) <= GOLD_DEFENSE_HQ_COVER_RADIUS)
        {
            return true;
        }

        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
                continue;
            if(isTrainingFortressPos(mil->getPos())
               && gwb.calcDistance(pt, mil->getPos()) <= GOLD_DEFENSE_TRAINING_COVER_RADIUS)
            {
                return true;
            }
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(!site || site->getBuildingType() != BuildingType::Fortress)
                continue;
            const MapPoint sPos = site->getPos();
            const bool isTrainingSite =
              isTrainingFortressPos(sPos)
              || (pendingReplacementTrainingPos_.has_value() && sPos == *pendingReplacementTrainingPos_);
            if(isTrainingSite && gwb.calcDistance(pt, sPos) <= GOLD_DEFENSE_TRAINING_COVER_RADIUS)
                return true;
        }
    }

    const unsigned anchorEnemyMilDist = getLandDistanceToEnemyMilitary(pt);
    const unsigned anchorEnemyBorderDist = getLandDistanceToEnemyBorder(pt);
    const auto shieldsTowardEnemy = [&](MapPoint sPos) -> bool {
        if(!sPos.isValid() || gwb.calcDistance(pt, sPos) > GOLD_DEFENSE_FORWARD_BUFFER_RADIUS)
            return false;
        if(anchorEnemyMilDist < LAND_DIST_INF)
        {
            const unsigned sEnemyMilDist = getLandDistanceToEnemyMilitary(sPos);
            return sEnemyMilDist < LAND_DIST_INF
                   && (sEnemyMilDist + GOLD_DEFENSE_FORWARD_BUFFER_MIN_ADVANCE) <= anchorEnemyMilDist;
        }
        if(anchorEnemyBorderDist < LAND_DIST_INF)
        {
            const unsigned sEnemyBorderDist = getLandDistanceToEnemyBorder(sPos);
            return sEnemyBorderDist < LAND_DIST_INF
                   && (sEnemyBorderDist + GOLD_DEFENSE_FORWARD_BUFFER_MIN_ADVANCE) <= anchorEnemyBorderDist;
        }
        return false;
    };

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured())
            continue;
        const BuildingType bt = mil->getBuildingType();
        if(bt != BuildingType::Fortress && bt != BuildingType::Watchtower)
            continue;
        if(isTrainingFortressPos(mil->getPos()))
            continue;
        if(shieldsTowardEnemy(mil->getPos()))
            return true;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType bt = site->getBuildingType();
        if(bt != BuildingType::Fortress && bt != BuildingType::Watchtower)
            continue;
        const MapPoint sPos = site->getPos();
        if(isTrainingFortressPos(sPos)
           || (pendingReplacementTrainingPos_.has_value() && sPos == *pendingReplacementTrainingPos_))
        {
            continue;
        }
        if(shieldsTowardEnemy(sPos))
            return true;
    }

    return false;
}

std::vector<MapPoint> SmartFairAI::getUnfortifiedGoldDefenseAnchors() const
{
    if(tickCtx_.goldDefenseAnchorsValid)
        return tickCtx_.goldDefenseAnchors;

    tickCtx_.goldDefenseAnchors.clear();
    ensureTickEnemyStrategicBuildings();

    const unsigned width = gwb.getWidth();
    const auto addAnchor = [&](MapPoint pt) {
        if(!pt.isValid())
            return;
        if(isGoldDefenseAnchorCovered(pt))
            return;
        for(const MapPoint existing : tickCtx_.goldDefenseAnchors)
        {
            if(gwb.calcDistance(existing, pt) <= 6u)
                return;
        }
        tickCtx_.goldDefenseAnchors.push_back(pt);
    };

    // 1. Ehemals gesichtete feindliche Goldminen, deren Gebiet erobert/frei wurde -> sofort sichern
    for(auto it = observedGoldDefenseSpots_.begin(); it != observedGoldDefenseSpots_.end();)
    {
        const unsigned key = it->first;
        const unsigned seenGF = it->second;
        const MapPoint pt(static_cast<MapCoord>(key % width), static_cast<MapCoord>(key / width));
        if(!pt.isValid() || (currentGF_ >= seenGF && (currentGF_ - seenGF) > GOLD_DEFENSE_SPOT_EXPIRY_GF))
        {
            it = observedGoldDefenseSpots_.erase(it);
            continue;
        }
        const Resource res = gwb.getNode(pt).resources;
        if(res.getType() != ResourceType::Gold || res.getAmount() == 0u)
        {
            it = observedGoldDefenseSpots_.erase(it);
            continue;
        }

        const bool inOwnOrAdjacentNeutral =
          aii.isOwnTerritory(pt) || (gwb.getNode(pt).owner == 0u && getLandDistanceFromOwnTerritory(pt) <= 10u);
        if(inOwnOrAdjacentNeutral)
            addAnchor(pt);
        ++it;
    }

    // 2. Eigene Goldminen / Goldvorkommen in Front- oder Feindnaehe absichern
    for(const nobUsual* gm : aii.getBuildings(BuildingType::GoldMine))
    {
        if(!gm)
            continue;
        const MapPoint pt = gm->getPos();
        if(isFrontlineBuilding(pt) || isApproachingEnemyZone(pt) || getLandDistanceToEnemyMilitary(pt) <= 32u)
            addAnchor(pt);
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::GoldMine)
            continue;
        const MapPoint pt = site->getPos();
        if(isFrontlineBuilding(pt) || isApproachingEnemyZone(pt) || getLandDistanceToEnemyMilitary(pt) <= 32u)
            addAnchor(pt);
    }
    for(const MapPoint gPt : getVisibleGoldSignPoints())
    {
        if(!aii.isOwnTerritory(gPt))
            continue;
        if(isFrontlineBuilding(gPt) || isApproachingEnemyZone(gPt) || getLandDistanceToEnemyMilitary(gPt) <= 32u)
            addAnchor(gPt);
    }

    tickCtx_.goldDefenseAnchorsValid = true;
    return tickCtx_.goldDefenseAnchors;
}

bool SmartFairAI::needsGoldDefenseStronghold(const EconomyState& eco) const
{
    if(hasActiveFrontFortressSite() || hasActiveWatchtowerSite())
        return false;
    if(eco.woodcutters < 2u || eco.sawmills < 1u)
        return false;
    if((eco.hqGenerals + eco.hqNonGenerals) < 2u)
        return false;
    if(countOwnWatchtowers(true) >= getMaxTerritoryWatchtowers(eco) + 3u
       && countFrontFortresses(true) >= getMaxFrontFortresses(eco) + 2u)
    {
        return false;
    }
    return !getUnfortifiedGoldDefenseAnchors().empty();
}

SmartFairAI::ExpansionGainEstimate SmartFairAI::estimateNewClaimedTerritory(MapPoint pos, BuildingType type) const
{
    ExpansionGainEstimate est;
    const unsigned candRadius = getMilitaryRadiusForType(type);
    if(!pos.isValid() || candRadius == 0u)
        return est;

    ensureTickTerritoryHolders();
    std::vector<TerritoryHolder> relevantHolders;
    relevantHolders.reserve(tickCtx_.territoryHolders.size());
    for(const TerritoryHolder& h : tickCtx_.territoryHolders)
    {
        if(gwb.calcDistance(pos, h.pos) <= candRadius + h.radius)
            relevantHolders.push_back(h);
    }

    const unsigned char myId = aii.getPlayerId();
    const WorldDescription& desc = gwb.getDescription();

    gwb.forEachPointInRadius(pos, static_cast<unsigned short>(candRadius), [&](const MapPoint pt, unsigned) {
        if(!pt.isValid() || aii.isOwnTerritory(pt))
            return;

        bool alreadyCovered = false;
        for(const TerritoryHolder& h : relevantHolders)
        {
            if(gwb.calcDistance(pt, h.pos) <= h.radius)
            {
                alreadyCovered = true;
                break;
            }
        }
        if(alreadyCovered)
            return;

        if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
        {
            ++est.newInvisible;
            return;
        }

        const MapNode& node = gwb.getNode(pt);
        if(node.owner != 0u)
            return;

        if(desc.get(node.t1).is(ETerrain::Walkable) || desc.get(node.t2).is(ETerrain::Walkable))
        {
            ++est.newVisibleWalkable;
            if(aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine || isMountainBlockingTree(gwb, aii, pt)
               || getSignAt(gwb, pt) != nullptr)
            {
                ++est.newMountainTargets;
            }
        }
    });

    return est;
}

bool SmartFairAI::isForwardEarlyWarningFortress(const nobMilitary* mil) const
{
    if(!mil || mil->getBuildingType() != BuildingType::Fortress || mil->isNewBuilt() || mil->isBeingCaptured())
        return false;
    if(isTrainingFortressPos(mil->getPos()))
        return false;

    const MapPoint pos = mil->getPos();
    if(isFrontlineBuilding(pos) || !isApproachingEnemyZone(pos))
        return false;

    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    const unsigned selfKey = encode(pos);
    const unsigned selfEnemyDist =
      std::min(getLandDistanceToEnemyMilitary(pos), getLandDistanceToEnemyBorder(pos));

    // Nur die jeweils vorderste Deckungs-Burg im 18er-Radius Richtung Feind schuetzen;
    // ueberholte/dahinterliegende Burgen bleiben fuer den regulaeren Abriss freigegeben
    for(const nobMilitary* other : aii.getMilitaryBuildings())
    {
        if(!other || other == mil || other->isNewBuilt() || other->isBeingCaptured())
            continue;
        if(isTrainingFortressPos(other->getPos()))
            continue;
        if(other->getBuildingType() != BuildingType::Fortress)
            continue;
        if(gwb.calcDistance(pos, other->getPos()) > BORDER_FORTRESS_COVER_RADIUS)
            continue;

        const unsigned otherEnemyDist =
          std::min(getLandDistanceToEnemyMilitary(other->getPos()), getLandDistanceToEnemyBorder(other->getPos()));
        if(otherEnemyDist < selfEnemyDist
           || (otherEnemyDist == selfEnemyDist && encode(other->getPos()) < selfKey))
        {
            return false;
        }
    }

    return true;
}

bool SmartFairAI::canSafelyDemolishMilitary(const nobMilitary* mil) const
{
    if(!mil || mil->isNewBuilt() || mil->isBeingCaptured() || !mil->isDemolitionAllowed())
        return false;
    if(isTrainingFortressPos(mil->getPos()))
        return false;

    // Engine garantiert bei isUseless(): keinerlei Gebietsverlust
    if(mil->isUseless())
        return true;

    const nobHQ* hq = aii.getHeadquarter();
    if(!hq || !hq->getFlag())
        return false;

    const MapPoint milPos = mil->getPos();
    const MapPoint milFlagPos = mil->getFlag() ? mil->getFlag()->getPos() : gwb.getNeighbour(milPos, Direction::SouthEast);
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    struct Holder
    {
        MapPoint pos;
        unsigned radius;
    };

    std::vector<Holder> otherOwnHolders;
    for(const nobMilitary* other : aii.getMilitaryBuildings())
    {
        if(!other || other == mil || other->isNewBuilt() || other->isBeingCaptured())
            continue;
        const unsigned r = queryMilitaryRadius(other, false);
        if(r > 0u)
            otherOwnHolders.push_back({other->getPos(), r});
    }
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || wh->getBuildingType() == BuildingType::Storehouse)
            continue;
        const unsigned r = queryMilitaryRadius(wh, false);
        if(r > 0u)
            otherOwnHolders.push_back({wh->getPos(), r});
    }

    std::vector<Holder> enemyHolders;
    for(const nobMilitary* eMil : findVisibleEnemyMilitaryBuildings())
    {
        if(!eMil || eMil->isBeingCaptured())
            continue;
        const unsigned r = queryMilitaryRadius(eMil, true);
        if(r > 0u)
            enemyHolders.push_back({eMil->getPos(), r});
    }
    for(const nobBaseWarehouse* eWh : findVisibleEnemyAttackableWarehouses())
    {
        if(!eWh)
            continue;
        const unsigned r = queryMilitaryRadius(eWh, true);
        if(r > 0u)
            enemyHolders.push_back({eWh->getPos(), r});
    }

    // 1. Potenziell verlorene Felder im Einflussradius von mil konservativ bestimmen
    const unsigned milRadius = queryMilitaryRadius(mil, true);
    std::vector<MapPoint> lostTiles;
    std::unordered_set<unsigned> lostTileKeys;
    gwb.forEachPointInRadius(milPos, static_cast<unsigned short>(milRadius), [&](const MapPoint pt, unsigned) {
        if(!pt.isValid() || !aii.isOwnTerritory(pt))
            return;

        unsigned bestOwnDist = std::numeric_limits<unsigned>::max();
        for(const Holder& h : otherOwnHolders)
        {
            const unsigned d = gwb.calcDistance(pt, h.pos);
            if(d <= h.radius && d < bestOwnDist)
                bestOwnDist = d;
        }

        bool stillSafeOwn = (bestOwnDist != std::numeric_limits<unsigned>::max());
        if(stillSafeOwn)
        {
            for(const Holder& e : enemyHolders)
            {
                const unsigned ed = gwb.calcDistance(pt, e.pos);
                if(ed <= e.radius && ed <= bestOwnDist)
                {
                    stillSafeOwn = false;
                    break;
                }
            }
        }

        if(!stillSafeOwn)
        {
            lostTiles.push_back(pt);
            lostTileKeys.insert(encode(pt));
        }
    });

    if(lostTiles.empty())
        return true;

    const bool frontline = isFrontlineBuilding(milPos);
    const BuildingType milType = mil->getBuildingType();
    const bool isSmallPeaceBuilding =
      !frontline && (milType == BuildingType::Barracks || milType == BuildingType::Guardhouse);
    if(isSmallPeaceBuilding)
    {
        const WorldDescription& desc = gwb.getDescription();
        for(const MapPoint pt : lostTiles)
        {
            const MapNode& node = gwb.getNode(pt);
            if(desc.get(node.t1).is(ETerrain::Walkable) || desc.get(node.t2).is(ETerrain::Walkable))
                return false;
        }
    }
    const unsigned maxAllowedLostTiles = isSmallPeaceBuilding ? 0u : (frontline ? 55u : 90u);
    if(lostTiles.size() > maxAllowedLostTiles)
        return false;

    // 2. Schutz wertvoller Gebaeude, Baustellen, Gebaeudefahnen und Erzadern in lostTiles
    const MapPoint hqPos = hq->getPos();
    const MapPoint hqFlagPos = hq->getFlag()->getPos();
    for(const MapPoint pt : lostTiles)
    {
        if(pt == hqPos || pt == hqFlagPos)
            return false;

        if(pt != milPos
           && (aii.isObjectTypeOnNode(pt, NodalObjectType::Building)
               || aii.isObjectTypeOnNode(pt, NodalObjectType::Buildingsite)))
        {
            return false;
        }

        const MapPoint nw = gwb.getNeighbour(pt, Direction::NorthWest);
        if(nw.isValid() && nw != milPos
           && (aii.isObjectTypeOnNode(nw, NodalObjectType::Building)
               || aii.isObjectTypeOnNode(nw, NodalObjectType::Buildingsite)))
        {
            return false;
        }

        if(getSignAt(gwb, pt) != nullptr)
        {
            const Resource res = gwb.getNode(pt).resources;
            if(res.getAmount() > 0u
               && (res.getType() == ResourceType::Gold || res.getType() == ResourceType::Iron
                   || res.getType() == ResourceType::Coal))
            {
                return false;
            }
        }
    }

    // 3. Strassennetz-Analyse: pruefen, welche HQ-Strassensegmente von lostTiles beruehrt werden
    const std::vector<const noFlag*> hqMainFlags = collectFlagsFromSeeds(aii, {hq->getFlag()});
    std::unordered_set<const RoadSegment*> brokenSegs;
    std::unordered_set<unsigned> remainingRoadTiles;
    std::unordered_set<const RoadSegment*> seenSegs;

    for(const noFlag* flag : hqMainFlags)
    {
        if(!flag)
            continue;
        const MapPoint fPos = flag->getPos();
        const bool fLost = (lostTileKeys.find(encode(fPos)) != lostTileKeys.end());
        if(!fLost)
            remainingRoadTiles.insert(encode(fPos));

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = flag->getRoute(dir);
            if(!isRoadToFlag(seg) || seg->getF1() != flag || !seenSegs.insert(seg).second)
                continue;

            const noRoadNode* f2Node = seg->getF2();
            if(!f2Node)
                continue;

            bool segBroken = fLost || (lostTileKeys.find(encode(f2Node->getPos())) != lostTileKeys.end());
            std::vector<unsigned> segTileKeys;
            segTileKeys.reserve(seg->getLength());
            MapPoint cur = fPos;
            const unsigned len = seg->getLength();
            for(unsigned step = 0u; step + 1u < len; ++step)
            {
                cur = gwb.getNeighbour(cur, seg->getRoute(step));
                if(!cur.isValid())
                    break;
                const unsigned cKey = encode(cur);
                if(lostTileKeys.find(cKey) != lostTileKeys.end())
                    segBroken = true;
                segTileKeys.push_back(cKey);
            }

            if(segBroken)
            {
                brokenSegs.insert(seg);
            } else
            {
                for(const unsigned k : segTileKeys)
                    remainingRoadTiles.insert(k);
            }
        }
    }

    // Welche Fahnen bleiben ohne brokenSegs direkt im bestehenden HQ-Strassennetz verbunden?
    std::unordered_set<const noFlag*> stillRoadConnected;
    std::vector<const noFlag*> roadQueue;
    if(lostTileKeys.find(encode(hqFlagPos)) == lostTileKeys.end())
    {
        stillRoadConnected.insert(hq->getFlag());
        roadQueue.push_back(hq->getFlag());
    }
    for(size_t head = 0u; head < roadQueue.size(); ++head)
    {
        const noFlag* curFlag = roadQueue[head];
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = curFlag->getRoute(dir);
            if(!isRoadToFlag(seg) || brokenSegs.find(seg) != brokenSegs.end())
                continue;
            const noRoadNode* otherNode = (seg->getF1() == curFlag) ? seg->getF2() : seg->getF1();
            if(!otherNode || otherNode->getGOT() != GO_Type::Flag)
                continue;
            const noFlag* nextFlag = static_cast<const noFlag*>(otherNode);
            if(lostTileKeys.find(encode(nextFlag->getPos())) != lostTileKeys.end())
                continue;
            if(stillRoadConnected.insert(nextFlag).second)
                roadQueue.push_back(nextFlag);
        }
    }

    std::vector<const noFlag*> severedFlags;
    for(const noFlag* flag : hqMainFlags)
    {
        if(!flag || flag->getPos() == milFlagPos)
            continue;
        if(lostTileKeys.find(encode(flag->getPos())) != lostTileKeys.end())
            continue;
        if(stillRoadConnected.find(flag) == stillRoadConnected.end())
            severedFlags.push_back(flag);
    }

    // 4. Land-Korridor-BFS ab HQ-Fahne ueber verbleibendes eigenes, strassenbebaubares Gebiet (ohne lostTiles)
    auto isPassableForRoad = [&](MapPoint pt) -> bool {
        if(!pt.isValid() || !aii.isOwnTerritory(pt))
            return false;
        const unsigned key = encode(pt);
        if(lostTileKeys.find(key) != lostTileKeys.end())
            return false;
        if(remainingRoadTiles.find(key) != remainingRoadTiles.end())
            return true;
        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Building)
           || aii.isObjectTypeOnNode(pt, NodalObjectType::Buildingsite))
        {
            return false;
        }
        if(const noBase* obj = gwb.getNO(pt); obj && obj->getGOT() == GO_Type::Flag)
            return true;
        return aii.getBuildingQuality(pt) != BuildingQuality::Nothing;
    };

    std::unordered_set<unsigned> landReachableFromHq;
    std::vector<MapPoint> landQueue;
    if(isPassableForRoad(hqFlagPos))
    {
        landReachableFromHq.insert(encode(hqFlagPos));
        landQueue.push_back(hqFlagPos);
    }
    for(size_t head = 0u; head < landQueue.size(); ++head)
    {
        const MapPoint cur = landQueue[head];
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint nb = gwb.getNeighbour(cur, dir);
            if(!isPassableForRoad(nb))
                continue;
            if(landReachableFromHq.insert(encode(nb)).second)
                landQueue.push_back(nb);
        }
    }

    // Alle anderen eigenen Militaergebaeude, Lagerhaeuser, Minen & Hoefe muessen landseitig mit dem HQ verbunden bleiben
    for(const nobMilitary* other : aii.getMilitaryBuildings())
    {
        if(!other || other == mil)
            continue;
        const MapPoint fPos =
          other->getFlag() ? other->getFlag()->getPos() : gwb.getNeighbour(other->getPos(), Direction::SouthEast);
        if(fPos.isValid() && landReachableFromHq.find(encode(fPos)) == landReachableFromHq.end())
            return false;
    }
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || wh == hq || !wh->getFlag())
            continue;
        if(landReachableFromHq.find(encode(wh->getFlag()->getPos())) == landReachableFromHq.end())
            return false;
    }
    constexpr BuildingType vitalEcoTypes[] = {
      BuildingType::GoldMine, BuildingType::CoalMine, BuildingType::IronMine, BuildingType::Farm};
    for(const BuildingType bt : vitalEcoTypes)
    {
        for(const nobUsual* bld : aii.getBuildings(bt))
        {
            if(!bld || !bld->getFlag())
                continue;
            if(landReachableFromHq.find(encode(bld->getFlag()->getPos())) == landReachableFromHq.end())
                return false;
        }
    }

    // 5. Falls ein aktiver HQ-Weg getrennt wurde, muss ein kurzer, sofort wiederherstellbarer Ersatzweg (<= 12 Felder)
    //    im verbleibenden eigenen Gebiet zur noch verbundenen HQ-Strassenkomponente existieren
    if(!severedFlags.empty())
    {
        std::unordered_set<unsigned> connectedRoadTargetKeys;
        for(const noFlag* cf : stillRoadConnected)
        {
            if(cf)
                connectedRoadTargetKeys.insert(encode(cf->getPos()));
        }

        for(const noFlag* sf : severedFlags)
        {
            const MapPoint startPos = sf->getPos();
            if(landReachableFromHq.find(encode(startPos)) == landReachableFromHq.end())
                return false;

            std::vector<std::pair<MapPoint, unsigned>> bypassQueue;
            std::unordered_set<unsigned> bypassVisited;
            bypassQueue.emplace_back(startPos, 0u);
            bypassVisited.insert(encode(startPos));

            bool canRestoreShortBypass = false;
            for(size_t head = 0u; head < bypassQueue.size(); ++head)
            {
                const auto [cur, dist] = bypassQueue[head];
                if(dist >= 12u)
                    continue;

                for(const Direction dir : helpers::EnumRange<Direction>{})
                {
                    const MapPoint nb = gwb.getNeighbour(cur, dir);
                    if(!isPassableForRoad(nb))
                        continue;
                    const unsigned nbKey = encode(nb);
                    if(connectedRoadTargetKeys.find(nbKey) != connectedRoadTargetKeys.end())
                    {
                        canRestoreShortBypass = true;
                        break;
                    }
                    if(bypassVisited.insert(nbKey).second)
                        bypassQueue.emplace_back(nb, dist + 1u);
                }
                if(canRestoreShortBypass)
                    break;
            }

            if(!canRestoreShortBypass)
                return false;
        }
    }

    return true;
}

const nobMilitary* SmartFairAI::findMilitaryFortressAt(MapPoint pos) const
{
    if(!pos.isValid())
        return nullptr;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && !mil->isBeingCaptured() && mil->getBuildingType() == BuildingType::Fortress && mil->getPos() == pos)
            return mil;
    }
    return nullptr;
}

bool SmartFairAI::hasFortressSiteAt(MapPoint pos) const
{
    if(!pos.isValid())
        return false;

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Fortress && site->getPos() == pos)
            return true;
    }
    return false;
}

const nobMilitary* SmartFairAI::findMilitaryBuildingAt(MapPoint pos) const
{
    if(!pos.isValid())
        return nullptr;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && !mil->isBeingCaptured() && mil->getPos() == pos)
            return mil;
    }
    return nullptr;
}

bool SmartFairAI::hasMilitarySiteAt(MapPoint pos) const
{
    if(!pos.isValid())
        return false;

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && isMilitaryBuildingType(site->getBuildingType()) && site->getPos() == pos)
            return true;
    }
    return false;
}

void SmartFairAI::updateTrainingFortress()
{
    // 0. Wartezeit ohne Ausbildungsburg ueberwachen (wird fuer Meilenstein & Gold auch laufend in runGF gepflegt)
    if(hasDedicatedTrainingFortressOrSite())
    {
        goldInfraFirstNeededGF_ = 0u;
    } else if(hasClaimableGoldForInfra() && goldInfraFirstNeededGF_ == 0u)
    {
        goldInfraFirstNeededGF_ = currentGF_;
    }

    if(pendingReplacementTrainingPos_.has_value())
    {
        const bool replExists = (findMilitaryFortressAt(*pendingReplacementTrainingPos_) != nullptr)
                                || hasFortressSiteAt(*pendingReplacementTrainingPos_);
        const bool replWithinGrace =
          (currentGF_ >= pendingReplacementTrainingGF_
           && (currentGF_ - pendingReplacementTrainingGF_) < TRAINING_PIN_GRACE_GF);
        if(!replExists && !replWithinGrace)
        {
            pendingReplacementTrainingPos_.reset();
            pendingReplacementTrainingGF_ = 0u;
        }
    }

    // 1. Bestehende gepinnte Ausbildungsgebaeude pruefen (nur entfernen, wenn zerstoert/erobert; Duplikate bereinigen)
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    std::unordered_set<unsigned> seenSlotKeys;
    bool erasedAnySlot = false;
    for(auto it = trainingForts_.begin(); it != trainingForts_.end();)
    {
        const bool validPos = it->pos.isValid();
        const bool exists =
          validPos && ((findMilitaryBuildingAt(it->pos) != nullptr) || hasMilitarySiteAt(it->pos));
        const bool withinGrace =
          (currentGF_ >= it->pinnedGF && (currentGF_ - it->pinnedGF) < TRAINING_PIN_GRACE_GF);
        const bool isDuplicate = validPos && !seenSlotKeys.insert(encode(it->pos)).second;
        if((!exists && !withinGrace) || isDuplicate || !validPos)
        {
            it = trainingForts_.erase(it);
            erasedAnySlot = true;
        } else
        {
            ++it;
        }
    }
    if(erasedAnySlot)
    {
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        tickCtx_.reset();
    }

    // 2. Fallback-Status nur ueber strenge echte Bedrohungspruefung (1A) sowie Grace-sicher (1B) aktualisieren
    for(TrainingFortSlot& slot : trainingForts_)
    {
        const bool withinGrace =
          (currentGF_ >= slot.pinnedGF && (currentGF_ - slot.pinnedGF) < TRAINING_PIN_GRACE_GF);
        const nobMilitary* curMil = findMilitaryBuildingAt(slot.pos);
        const bool isNonFortress =
          !withinGrace
          && ((curMil != nullptr && curMil->getBuildingType() != BuildingType::Fortress)
              || (curMil == nullptr && !hasFortressSiteAt(slot.pos)));
        const bool threatened = curMil ? isTrainingFortressThreatened(curMil)
                                       : (!withinGrace && isTrainingFortressPositionThreatened(slot.pos, nullptr));

        if(!slot.isFallback && (threatened || isNonFortress))
        {
            slot.isFallback = true;
        } else if(slot.isFallback && curMil != nullptr && curMil->getBuildingType() == BuildingType::Fortress
                  && !threatened && !isApproachingEnemyZone(curMil->getPos()))
        {
            slot.isFallback = false;
        }
    }

    // 2b. Fallback-Slots nahtlos auf bessere, nicht anderweitig gepinnte sichere Hinterland-Burgen migrieren
    for(TrainingFortSlot& slot : trainingForts_)
    {
        if(!slot.isFallback)
            continue;

        const nobMilitary* bestBackland = nullptr;
        bool bestIsPendingRepl = false;
        bool bestGoldEnabled = false;
        unsigned bestDist = std::numeric_limits<unsigned>::max();
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
                continue;
            const MapPoint mPos = mil->getPos();
            if(isTrainingFortressPos(mPos))
                continue;
            if(isTrainingFortressThreatened(mil) || isFrontlineBuilding(mPos) || isApproachingEnemyZone(mPos))
                continue;

            const bool isPendingRepl =
              pendingReplacementTrainingPos_.has_value() && (mPos == *pendingReplacementTrainingPos_);
            const bool goldEnabled = !mil->isGoldDisabled();
            const unsigned dist = distanceToNearestStorehouse(mPos);
            const bool better =
              !bestBackland || (isPendingRepl && !bestIsPendingRepl)
              || (isPendingRepl == bestIsPendingRepl && goldEnabled && !bestGoldEnabled)
              || (isPendingRepl == bestIsPendingRepl && goldEnabled == bestGoldEnabled && dist < bestDist);
            if(better)
            {
                bestBackland = mil;
                bestIsPendingRepl = isPendingRepl;
                bestGoldEnabled = goldEnabled;
                bestDist = dist;
            }
        }
        if(bestBackland)
        {
            slot.pos = bestBackland->getPos();
            slot.isFallback = false;
            slot.pinnedGF = currentGF_;
            slot.heldGeneralLimit = bestBackland->getMaxTroopsCt();
            slot.rotationHoldUntilGF = 0u;
            if(pendingReplacementTrainingPos_.has_value() && bestBackland->getPos() == *pendingReplacementTrainingPos_)
            {
                pendingReplacementTrainingPos_.reset();
                pendingReplacementTrainingGF_ = 0u;
            }
            continue;
        }

        const nobMilitary* curMil = findMilitaryBuildingAt(slot.pos);
        const bool curIsFortress =
          (curMil != nullptr && curMil->getBuildingType() == BuildingType::Fortress) || hasFortressSiteAt(slot.pos);
        if(!curIsFortress)
        {
            // Von Wachturm/Wachstube/Baracke sofort auf eine freie fertige Burg aufwerten
            const nobMilitary* bestAnyFort = nullptr;
            bool bestSafe = false;
            bool bestGoldEnabledFort = false;
            unsigned bestAnyFortDist = std::numeric_limits<unsigned>::max();
            for(const nobMilitary* mil : aii.getMilitaryBuildings())
            {
                if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
                    continue;
                if(isTrainingFortressPos(mil->getPos()))
                    continue;
                const bool safe = !isTrainingFortressThreatened(mil) && !isApproachingEnemyZone(mil->getPos());
                const bool goldEnabled = !mil->isGoldDisabled();
                const unsigned dist = distanceToNearestStorehouse(mil->getPos());
                const bool better =
                  !bestAnyFort || (safe && !bestSafe)
                  || (safe == bestSafe && goldEnabled && !bestGoldEnabledFort)
                  || (safe == bestSafe && goldEnabled == bestGoldEnabledFort && dist < bestAnyFortDist);
                if(better)
                {
                    bestAnyFort = mil;
                    bestSafe = safe;
                    bestGoldEnabledFort = goldEnabled;
                    bestAnyFortDist = dist;
                }
            }
            if(bestAnyFort)
            {
                slot.pos = bestAnyFort->getPos();
                slot.isFallback =
                  isTrainingFortressThreatened(bestAnyFort) || isApproachingEnemyZone(bestAnyFort->getPos());
                slot.pinnedGF = currentGF_;
                slot.heldGeneralLimit = bestAnyFort->getMaxTroopsCt();
                slot.rotationHoldUntilGF = 0u;
                continue;
            }

            // Von Wachstube/Baracke (oder Baustelle) auf freien fertigen Wachturm (6 Plaetze) aufwerten
            const bool curIsFinishedWatchtower =
              (curMil != nullptr && curMil->getBuildingType() == BuildingType::Watchtower);
            if(!curIsFinishedWatchtower)
            {
                const nobMilitary* bestWt = nullptr;
                bool bestWtBackland = false;
                unsigned bestWtDist = std::numeric_limits<unsigned>::max();
                for(const nobMilitary* mil : aii.getMilitaryBuildings())
                {
                    if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Watchtower)
                        continue;
                    if(isTrainingFortressPos(mil->getPos()))
                        continue;
                    const bool backland = !isFrontlineBuilding(mil->getPos()) && !isApproachingEnemyZone(mil->getPos());
                    const unsigned dist = distanceToNearestStorehouse(mil->getPos());
                    if(!bestWt || (backland && !bestWtBackland) || (backland == bestWtBackland && dist < bestWtDist))
                    {
                        bestWt = mil;
                        bestWtBackland = backland;
                        bestWtDist = dist;
                    }
                }
                if(bestWt)
                {
                    slot.pos = bestWt->getPos();
                    slot.isFallback = true;
                    slot.pinnedGF = currentGF_;
                    slot.heldGeneralLimit = bestWt->getMaxTroopsCt();
                    slot.rotationHoldUntilGF = 0u;
                }
            }
        }
    }

    // 3. Offene Ausbildungs-Slots (bis getMaxTrainingFortresses()) mit sicheren Hinterland-Burgen/Baustellen fuellen
    while(static_cast<unsigned>(trainingForts_.size()) < getMaxTrainingFortresses())
    {
        const nobMilitary* bestBackland = nullptr;
        bool bestGoldEnabled = false;
        unsigned bestBacklandDist = std::numeric_limits<unsigned>::max();
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
                continue;
            const MapPoint mPos = mil->getPos();
            if(isTrainingFortressPos(mPos))
                continue;
            if(isTrainingFortressThreatened(mil) || isFrontlineBuilding(mPos) || isApproachingEnemyZone(mPos))
                continue;

            const bool goldEnabled = !mil->isGoldDisabled();
            const unsigned dist = distanceToNearestStorehouse(mPos);
            if(!bestBackland || (goldEnabled && !bestGoldEnabled)
               || (goldEnabled == bestGoldEnabled && dist < bestBacklandDist))
            {
                bestBackland = mil;
                bestGoldEnabled = goldEnabled;
                bestBacklandDist = dist;
            }
        }

        if(bestBackland)
        {
            TrainingFortSlot slot;
            slot.pos = bestBackland->getPos();
            slot.isFallback = false;
            slot.pinnedGF = currentGF_;
            slot.heldGeneralLimit = bestBackland->getMaxTroopsCt();
            slot.rotationHoldUntilGF = 0u;
            trainingForts_.push_back(slot);
            reservedTrainingCastleSpotsValid_ = false;
            mainRoadSplitPointsValid_ = false;
            validSiteMemo_.clear();
            tickCtx_.reset();
            if(pendingReplacementTrainingPos_.has_value() && slot.pos == *pendingReplacementTrainingPos_)
            {
                pendingReplacementTrainingPos_.reset();
                pendingReplacementTrainingGF_ = 0u;
            }
            continue;
        }

        MapPoint bestBacklandSite = MapPoint::invalid();
        unsigned bestSiteDist = std::numeric_limits<unsigned>::max();
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(!site || site->getBuildingType() != BuildingType::Fortress)
                continue;
            const MapPoint sPos = site->getPos();
            if(isTrainingFortressPos(sPos))
                continue;
            if(isFrontlineBuilding(sPos) || isApproachingEnemyZone(sPos)
               || isTrainingFortressPositionThreatened(sPos, nullptr))
            {
                continue;
            }
            const unsigned dist = distanceToNearestStorehouse(sPos);
            if(dist < bestSiteDist)
            {
                bestSiteDist = dist;
                bestBacklandSite = sPos;
            }
        }

        if(bestBacklandSite.isValid())
        {
            TrainingFortSlot slot;
            slot.pos = bestBacklandSite;
            slot.isFallback = false;
            slot.pinnedGF = currentGF_;
            slot.heldGeneralLimit = 9u;
            slot.rotationHoldUntilGF = 0u;
            trainingForts_.push_back(slot);
            reservedTrainingCastleSpotsValid_ = false;
            mainRoadSplitPointsValid_ = false;
            validSiteMemo_.clear();
            tickCtx_.reset();
            if(pendingReplacementTrainingPos_.has_value() && slot.pos == *pendingReplacementTrainingPos_)
            {
                pendingReplacementTrainingPos_.reset();
                pendingReplacementTrainingGF_ = 0u;
            }
            continue;
        }

        break;
    }

    // 4. Bewusster Fallback fuer enge Karten (ausschliesslich fuer Slot #1, niemals fuer die 2. Ausbildungsburg)
    if(!trainingForts_.empty())
        return;

    if(!hasClaimableGoldForInfra() || isBacklandBeingClearedForFortress())
        return;

    const unsigned char myId = aii.getPlayerId();
    auto isReachableCastleSpot = [&](MapPoint pt) -> bool {
        if(!canFitBuildingOnBQ(BuildingType::Fortress, aii.getBuildingQuality(pt)))
            return false;
        if(gwb.isMilitaryBuildingNearNode(pt, myId))
            return false;
        const unsigned key = static_cast<unsigned>(pt.y) * width + pt.x;
        const auto cdIt = blockedSiteCooldown_.find(key);
        if(cdIt != blockedSiteCooldown_.end() && (currentGF_ - cdIt->second) < BLOCKED_SITE_COOLDOWN_GF)
            return false;
        const auto unreachIt = tempUnreachableCooldown_.find(key);
        if(unreachIt != tempUnreachableCooldown_.end()
           && (currentGF_ - unreachIt->second) < TEMP_UNREACHABLE_TRAINING_COOLDOWN_GF)
        {
            return false;
        }
        return computeRoadConnectionPenalty(pt, BuildingType::Fortress, true) < 500.0;
    };

    bool hasReachableBacklandCastleSpot = false;
    bool hasReachableAnyCastleSpot = false;
    for(const MapPoint pt : getCandidatePointsForBuilding(BuildingType::Fortress))
    {
        if(!isReachableCastleSpot(pt))
            continue;
        hasReachableAnyCastleSpot = true;
        if(!isFrontlineBuilding(pt))
        {
            hasReachableBacklandCastleSpot = true;
            break;
        }
    }
    if(hasReachableBacklandCastleSpot)
        return;

    const nobMilitary* bestFallback = nullptr;
    unsigned bestFallbackDist = std::numeric_limits<unsigned>::max();
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured() || mil->getBuildingType() != BuildingType::Fortress)
            continue;
        const unsigned dist = distanceToNearestStorehouse(mil->getPos());
        if(dist < bestFallbackDist)
        {
            bestFallbackDist = dist;
            bestFallback = mil;
        }
    }

    if(bestFallback)
    {
        TrainingFortSlot slot;
        slot.pos = bestFallback->getPos();
        slot.isFallback = true;
        slot.pinnedGF = currentGF_;
        slot.heldGeneralLimit = bestFallback->getMaxTroopsCt();
        slot.rotationHoldUntilGF = 0u;
        trainingForts_.push_back(slot);
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        tickCtx_.reset();
        return;
    }

    MapPoint bestFallbackSite = MapPoint::invalid();
    unsigned bestFallbackSiteDist = std::numeric_limits<unsigned>::max();
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Fortress)
            continue;
        const unsigned dist = distanceToNearestStorehouse(site->getPos());
        if(dist < bestFallbackSiteDist)
        {
            bestFallbackSiteDist = dist;
            bestFallbackSite = site->getPos();
        }
    }

    if(bestFallbackSite.isValid())
    {
        TrainingFortSlot slot;
        slot.pos = bestFallbackSite;
        slot.isFallback = true;
        slot.pinnedGF = currentGF_;
        slot.heldGeneralLimit = 9u;
        slot.rotationHoldUntilGF = 0u;
        trainingForts_.push_back(slot);
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        tickCtx_.reset();
        return;
    }

    // 5. Notfall-Fallback bei extrem engen Karten ohne erreichbaren Castle-Bauplatz:
    //    Einen bestehenden Wachturm (oder groesstes vorhandenes Militaergebaeude) uebergangsweise fuer Gold freigeben,
    //    damit geprägte Muenzen sofort Generaele ausbilden statt ungenutzt im HQ zu liegen.
    if(hasReachableAnyCastleSpot)
        return;

    const nobMilitary* bestEmergencyMil = nullptr;
    unsigned bestEmergencyCap = 0u;
    bool bestEmergencyBackland = false;
    unsigned bestEmergencyDist = std::numeric_limits<unsigned>::max();
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured())
            continue;
        const unsigned cap = mil->getMaxTroopsCt();
        if(cap == 0u)
            continue;
        const bool backland = !isFrontlineBuilding(mil->getPos());
        const unsigned dist = distanceToNearestStorehouse(mil->getPos());
        if(!bestEmergencyMil || cap > bestEmergencyCap
           || (cap == bestEmergencyCap && backland && !bestEmergencyBackland)
           || (cap == bestEmergencyCap && backland == bestEmergencyBackland && dist < bestEmergencyDist))
        {
            bestEmergencyMil = mil;
            bestEmergencyCap = cap;
            bestEmergencyBackland = backland;
            bestEmergencyDist = dist;
        }
    }

    if(bestEmergencyMil)
    {
        TrainingFortSlot slot;
        slot.pos = bestEmergencyMil->getPos();
        slot.isFallback = true;
        slot.pinnedGF = currentGF_;
        slot.heldGeneralLimit = bestEmergencyCap;
        slot.rotationHoldUntilGF = 0u;
        trainingForts_.push_back(slot);
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        tickCtx_.reset();
        return;
    }

    MapPoint bestWtSite = MapPoint::invalid();
    unsigned bestWtSiteDist = std::numeric_limits<unsigned>::max();
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Watchtower)
            continue;
        const unsigned dist = distanceToNearestStorehouse(site->getPos());
        if(dist < bestWtSiteDist)
        {
            bestWtSiteDist = dist;
            bestWtSite = site->getPos();
        }
    }

    if(bestWtSite.isValid())
    {
        TrainingFortSlot slot;
        slot.pos = bestWtSite;
        slot.isFallback = true;
        slot.pinnedGF = currentGF_;
        slot.heldGeneralLimit = 6u;
        slot.rotationHoldUntilGF = 0u;
        trainingForts_.push_back(slot);
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
        tickCtx_.reset();
    }
}

std::vector<const nobMilitary*> SmartFairAI::findTrainingFortresses() const
{
    std::vector<const nobMilitary*> forts;
    forts.reserve(trainingForts_.size());
    for(const TrainingFortSlot& slot : trainingForts_)
    {
        if(const nobMilitary* mil = findMilitaryBuildingAt(slot.pos))
            forts.push_back(mil);
    }
    return forts;
}

const nobMilitary* SmartFairAI::findTrainingFortress() const
{
    const std::vector<const nobMilitary*> forts = findTrainingFortresses();
    return forts.empty() ? nullptr : forts.front();
}

// ============================================================================
// 3. GEOLOGEN, MINEN-/STEINBRUCH-/KATAPULT-/WAFFENSCHMIEDE-STEUERUNG & LAGER
// ============================================================================

void SmartFairAI::updateTrackedMines(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    constexpr BuildingType mineTypes[] = {
      BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine, BuildingType::GraniteMine};

    std::unordered_map<unsigned, BuildingType> currentMines;
    std::array<unsigned, 4> currentMineTotals = {0u, 0u, 0u, 0u};

    for(const BuildingType mType : mineTypes)
    {
        const size_t idx = mineTypeToIndex(mType);
        for(const nobUsual* mine : aii.getBuildings(mType))
        {
            if(!mine)
                continue;
            const MapPoint pos = mine->getPos();
            if(!pos.isValid())
                continue;
            const unsigned key = encode(pos);
            if(idx < currentMineTotals.size())
                ++currentMineTotals[idx];
            if(depletedMineSpots_.find(key) != depletedMineSpots_.end())
                continue;
            currentMines[key] = mType;
            // Aktive eigene Minen dauerhaft im Erz-Gedaechtnis halten (auch nach Save/Load, 100% fair)
            knownOreSpots_[key] = mType;
        }
    }

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType sType = site->getBuildingType();
        if(!isMineBuildingType(sType))
            continue;
        const MapPoint pos = site->getPos();
        if(!pos.isValid())
            continue;
        const unsigned key = encode(pos);
        const size_t idx = mineTypeToIndex(sType);
        if(idx < currentMineTotals.size())
            ++currentMineTotals[idx];
        if(depletedMineSpots_.find(key) != depletedMineSpots_.end()
           || blockedSiteCooldown_.find(key) != blockedSiteCooldown_.end())
        {
            continue;
        }
        currentMines[key] = sType;
        knownOreSpots_[key] = sType;
    }

    // 1. Externe Minenverluste erkennen (feindliche Einnahme, Gebietsverlust, Katapult)
    for(const auto& [key, prevType] : trackedActiveMines_)
    {
        if(currentMines.find(key) != currentMines.end())
            continue;
        if(depletedMineSpots_.find(key) != depletedMineSpots_.end())
            continue;
        if(blockedSiteCooldown_.find(key) != blockedSiteCooldown_.end())
            continue;

        const MapPoint lostPos(static_cast<MapCoord>(key % width), static_cast<MapCoord>(key / width));
        if(!lostPos.isValid())
            continue;

        knownOreSpots_[key] = prevType;
        const bool nowOwned = aii.isOwnTerritory(lostPos);
        const bool nowBuildable = nowOwned && (aii.getBuildingQuality(lostPos) == BuildingQuality::Mine);
        lostMineSpots_[key] = LostMineSpot{lostPos, prevType, currentGF, nowOwned, nowBuildable};

        const size_t idx = mineTypeToIndex(prevType);
        if(idx < pendingMineReplacements_.size())
        {
            const unsigned target = getTargetMineCount(prevType);
            if(pendingMineReplacements_[idx] < target)
                ++pendingMineReplacements_[idx];
            pendingMineReplacementGF_[idx] = currentGF;
        }

        // Sofortige Neubau- und Geologen-Pruefung ausloesen
        nextPlanGF_ = std::min(nextPlanGF_, currentGF);
        nextGeologistGF_ = std::min(nextGeologistGF_, currentGF);
    }

    trackedActiveMines_ = std::move(currentMines);

    // 2. Verlorene Minenplaetze auf Rueckeroberung und Abbrand der Ruine (noFire -> Mine) ueberwachen
    for(auto it = lostMineSpots_.begin(); it != lostMineSpots_.end();)
    {
        const unsigned key = it->first;
        LostMineSpot& spot = it->second;
        const size_t idx = mineTypeToIndex(spot.type);
        const unsigned target = getTargetMineCount(spot.type);

        if(trackedActiveMines_.find(key) != trackedActiveMines_.end()
           || depletedMineSpots_.find(key) != depletedMineSpots_.end()
           || (currentGF >= spot.lostGF && (currentGF - spot.lostGF) >= LOST_MINE_SPOT_EXPIRY_GF)
           || (idx < currentMineTotals.size() && currentMineTotals[idx] >= target))
        {
            it = lostMineSpots_.erase(it);
            continue;
        }

        const bool nowOwned = aii.isOwnTerritory(spot.pos);
        const bool isBurning = aii.isObjectTypeOnNode(spot.pos, NodalObjectType::Fire);
        if(nowOwned && !isBurning && gwb.getNode(spot.pos).resources.getAmount() == 0u)
        {
            knownOreSpots_.erase(key);
            it = lostMineSpots_.erase(it);
            continue;
        }

        const bool nowBuildable = nowOwned && (aii.getBuildingQuality(spot.pos) == BuildingQuality::Mine);
        const bool justRecaptured = (!spot.wasOwnedLastTick && nowOwned);
        const bool justCleared = (nowOwned && nowBuildable && !spot.wasBuildableLastTick);

        if(justRecaptured || justCleared)
        {
            // Alte Unerreichbarkeits-Cooldowns im Umfeld sofort loeschen
            gwb.forEachPointInRadius(spot.pos, 6, [&](const MapPoint pt, unsigned) {
                if(pt.isValid())
                    tempUnreachableCooldown_.erase(encode(pt));
            });

            if(idx < pendingMineReplacements_.size() && currentMineTotals[idx] < target)
            {
                if(pendingMineReplacements_[idx] == 0u)
                    pendingMineReplacements_[idx] = 1u;
                pendingMineReplacementGF_[idx] = currentGF;
            }

            nextConnectGF_ = std::min(nextConnectGF_, currentGF);
            nextPlanGF_ = std::min(nextPlanGF_, currentGF);
            nextGeologistGF_ = std::min(nextGeologistGF_, currentGF);
            reservedTrainingCastleSpotsValid_ = false;
            mainRoadSplitPointsValid_ = false;
            validSiteMemo_.clear();
        }

        spot.wasOwnedLastTick = nowOwned;
        spot.wasBuildableLastTick = nowBuildable;
        ++it;
    }
}

void SmartFairAI::dispatchGeologists(unsigned currentGF)
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    for(auto it = geologistCallHistory_.begin(); it != geologistCallHistory_.end();)
    {
        if(currentGF >= it->second && (currentGF - it->second) >= 800u)
            it = geologistCallHistory_.erase(it);
        else
            ++it;
    }

    struct FlagCandidate
    {
        const noFlag* flag = nullptr;
        unsigned priorityScore = 0;
    };

    const unsigned char myId = aii.getPlayerId();
    const uint8_t myOwner = static_cast<uint8_t>(myId + 1u);
    const std::vector<MapPoint>& knownGoldSigns = getVisibleGoldSignPoints();

    const std::vector<const noFlag*> allFlags = collectFlags(aii);
    std::vector<FlagCandidate> mountainFlags;

    for(const noFlag* flag : allFlags)
    {
        const MapPoint flagPos = flag->getPos();
        const unsigned key = encode(flagPos);

        bool nearLostMine = false;
        unsigned lostMinePriorityBonus = 0u;
        for(const auto& [lostKey, spot] : lostMineSpots_)
        {
            (void)lostKey;
            if(!spot.pos.isValid())
                continue;
            const uint8_t lostOwner = gwb.getNode(spot.pos).owner;
            if(lostOwner != myOwner && lostOwner != 0u)
                continue;
            if(gwb.calcDistance(flagPos, spot.pos) <= 10u)
            {
                nearLostMine = true;
                const unsigned bonus =
                  (spot.type == BuildingType::GoldMine)
                    ? 25u
                    : ((spot.type == BuildingType::CoalMine || spot.type == BuildingType::IronMine) ? 12u : 8u);
                if(bonus > lostMinePriorityBonus)
                    lostMinePriorityBonus = bonus;
            }
        }

        const unsigned flagCooldown =
          nearLostMine ? LOST_MINE_GEOLOGIST_COOLDOWN_GF : (knownGoldSigns.empty() ? 320u : 600u);
        const auto it = geologistCallHistory_.find(key);
        if(it != geologistCallHistory_.end() && (currentGF - it->second) < flagCooldown)
            continue;

        unsigned unexploredCount = 0;
        gwb.forEachPointInRadius(flagPos, 6, [&](const MapPoint pt, unsigned) {
            if(!pt.isValid())
                return;
            const uint8_t owner = gwb.getNode(pt).owner;
            if(owner != myOwner && owner != 0u)
                return;
            if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                return;

            // Auch neutrale Bergfelder direkt jenseits der Grenzfahne mitzaehlen (Geologen laufen ueber die Grenze!)
            const bool isMineSpot = (aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine);
            if(isMineSpot
               && (aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing)
                   || aii.isObjectTypeOnNode(pt, NodalObjectType::Environment))
               && !getSignAt(gwb, pt) && depletedMineSpots_.find(encode(pt)) == depletedMineSpots_.end())
            {
                ++unexploredCount;
            }
        });

        if(unexploredCount > 0)
        {
            unsigned goldProximityBonus = 0u;
            for(const MapPoint gPt : knownGoldSigns)
            {
                if(gwb.calcDistance(flagPos, gPt) <= 12u)
                {
                    goldProximityBonus = 6u;
                    break;
                }
            }
            mountainFlags.push_back({flag, unexploredCount + goldProximityBonus + lostMinePriorityBonus});
        }
    }

    const auto byMostUnexploredMines = [](const FlagCandidate& a, const FlagCandidate& b) {
        return a.priorityScore > b.priorityScore;
    };
    std::stable_sort(mountainFlags.begin(), mountainFlags.end(), byMostUnexploredMines);

    const Inventory& inv = aii.getInventory();
    const unsigned maxDispatches =
      std::clamp(inv.people[Job::Geologist] + inv.goods[GoodType::Hammer], 1u, 5u);
    unsigned dispatched = 0;
    for(const FlagCandidate& cand : mountainFlags)
    {
        if(dispatched >= maxDispatches)
            break;

        if(aii.CallSpecialist(cand.flag, Job::Geologist))
        {
            geologistCallHistory_[encode(cand.flag->getPos())] = currentGF;
            ++dispatched;
        }
    }

    // Aktive Berg-Erkundung: Wenn tiefe Bergbereiche weiter als 6 Felder von bestehenden Fahnen entfernt liegen,
    // eine Erkundungsfahne am/im Berg setzen und anbinden, damit Geologen alle Adern entdecken koennen
    bool hasOwnedLostMineSpot = false;
    for(const auto& [lostKey, spot] : lostMineSpots_)
    {
        (void)lostKey;
        if(spot.pos.isValid() && aii.isOwnTerritory(spot.pos))
        {
            hasOwnedLostMineSpot = true;
            break;
        }
    }
    const unsigned effectiveProbeCooldown = hasOwnedLostMineSpot ? 60u : MOUNTAIN_PROBE_COOLDOWN_GF;
    const bool probeOffCooldown =
      (lastMountainProbeGF_ == 0u || (currentGF >= lastMountainProbeGF_
                                      && (currentGF - lastMountainProbeGF_) >= effectiveProbeCooldown));
    if(!probeOffCooldown)
        return;

    const std::vector<const noFlag*>& mainFlags = collectMainNetworkFlags();
    if(mainFlags.empty())
        return;

    std::vector<MapPoint> deepUnexploredMines;
    for(const MapPoint pt : getCandidatePointsForBuilding(BuildingType::GoldMine))
    {
        if((!aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing)
            && !aii.isObjectTypeOnNode(pt, NodalObjectType::Environment))
           || getSignAt(gwb, pt))
        {
            continue;
        }
        if(depletedMineSpots_.find(encode(pt)) != depletedMineSpots_.end())
            continue;

        bool coveredByFlag = false;
        for(const noFlag* flag : mainFlags)
        {
            if(flag && gwb.calcDistance(pt, flag->getPos()) <= 6u)
            {
                coveredByFlag = true;
                break;
            }
        }
        if(!coveredByFlag)
            deepUnexploredMines.push_back(pt);
    }

    if(deepUnexploredMines.empty())
        return;

    struct ProbeCandidate
    {
        double score;
        MapPoint pos;
    };

    std::vector<ProbeCandidate> probeCandidates;
    std::unordered_set<unsigned> seenProbeKeys;

    for(const MapPoint mPt : deepUnexploredMines)
    {
        gwb.forEachPointInRadius(mPt, 3, [&](const MapPoint cand, unsigned) {
            if(!cand.isValid() || !aii.isOwnTerritory(cand))
                return;
            const unsigned key = encode(cand);
            if(!seenProbeKeys.insert(key).second)
                return;

            if(!aii.isObjectTypeOnNode(cand, NodalObjectType::Nothing))
                return;
            if(aii.getBuildingQuality(cand) == BuildingQuality::Nothing)
                return;
            if(hasAdjacentFlag(cand) || isNearAnyFarm(cand, 2))
                return;

            unsigned nearestFlagDist = std::numeric_limits<unsigned>::max();
            for(const noFlag* flag : mainFlags)
            {
                if(!flag)
                    continue;
                const unsigned d = gwb.calcDistance(cand, flag->getPos());
                if(d < nearestFlagDist)
                    nearestFlagDist = d;
            }
            if(nearestFlagDist < 3u || nearestFlagDist > 20u)
                return;

            unsigned coveredUnexplored = 0u;
            for(const MapPoint otherMine : deepUnexploredMines)
            {
                if(gwb.calcDistance(cand, otherMine) <= 5u)
                    ++coveredUnexplored;
            }
            if(coveredUnexplored == 0u)
                return;

            double goldProbeBonus = 0.0;
            for(const MapPoint gPt : knownGoldSigns)
            {
                if(gwb.calcDistance(cand, gPt) <= 14u)
                {
                    goldProbeBonus = 45.0;
                    break;
                }
            }

            double lostMineProbeBonus = 0.0;
            for(const auto& [lostKey, spot] : lostMineSpots_)
            {
                (void)lostKey;
                if(spot.pos.isValid() && gwb.calcDistance(cand, spot.pos) <= 10u)
                {
                    const double b = (spot.type == BuildingType::GoldMine) ? 60.0 : 30.0;
                    if(b > lostMineProbeBonus)
                        lostMineProbeBonus = b;
                }
            }

            const double score = static_cast<double>(coveredUnexplored) * 14.0
                                 - static_cast<double>(nearestFlagDist) * 1.8 + goldProbeBonus + lostMineProbeBonus;
            probeCandidates.push_back({score, cand});
        });
    }

    if(probeCandidates.empty())
        return;

    const size_t checkLimit = std::min<size_t>(probeCandidates.size(), 10u);
    std::partial_sort(probeCandidates.begin(), probeCandidates.begin() + static_cast<std::ptrdiff_t>(checkLimit),
                      probeCandidates.end(),
                      [](const ProbeCandidate& a, const ProbeCandidate& b) { return a.score > b.score; });

    for(size_t i = 0u; i < checkLimit; ++i)
    {
        const MapPoint probePos = probeCandidates[i].pos;
        const std::optional<RoadPathResult> road =
          findShortestRoadToNetwork(probePos, 26u, false, MapPoint::invalid(), true);

        if(road.has_value() && !road->route.empty())
        {
            if(road->needsTargetFlag)
                aii.SetFlag(road->targetFlag);
            if(aii.SetFlag(probePos))
            {
                aii.BuildRoad(probePos, false, road->route);
                lastMountainProbeGF_ = currentGF;
                return;
            }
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
        workerFirstSeenGF_.erase(key);
        mineExhaustionTicks_.erase(key);
        notifiedOutOfResourcesQuarries_.erase(key);
        notifiedOutOfResourcesFisheries_.erase(key);
    };

    // 1. Erschoepfte Minen nur abreissen, wenn Produktivitaet == 0% OBWOHL Nahrung in der Mine liegt
    constexpr BuildingType mineTypes[] = {
      BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine, BuildingType::GraniteMine};

    // Bestehende Ersatz-Vormerkungen gegen aktuellen Ist-Stand (inkl. Baustellen) abgleichen
    std::array<unsigned, 4> currentMineTotals = {0u, 0u, 0u, 0u};
    for(const BuildingType mType : mineTypes)
    {
        const size_t idx = mineTypeToIndex(mType);
        if(idx < currentMineTotals.size())
            currentMineTotals[idx] = static_cast<unsigned>(aii.getBuildings(mType).size());
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site)
            continue;
        const size_t idx = mineTypeToIndex(site->getBuildingType());
        if(idx < currentMineTotals.size())
            ++currentMineTotals[idx];
    }

    // 1a. Im Waffenfokus Ueberschussgebaeude sofort abbauen: Granitminen (Ziel 0), Goldminen (> 1), Muenzpraegereien (> 1)
    //     Wichtig: vor dem Abriss aus trackedActiveMines_ entfernen (und NICHT in depletedMineSpots_ eintragen),
    //     damit updateTrackedMines keinen Feindverlust meldet und knownOreSpots_ fuer spaeter erhalten bleibt.
    std::unordered_set<unsigned> demolishedSurplusKeys;
    bool demolishedAnySurplus = false;

    auto destroySiteWithStubFlag = [&](MapPoint sitePos, unsigned key) {
        const MapPoint flagPos = gwb.getNeighbour(sitePos, Direction::SouthEast);
        aii.DestroyBuilding(sitePos);
        if(flagPos.isValid() && aii.isOwnTerritory(flagPos))
        {
            const noBase* flagObj = gwb.getNO(flagPos);
            if(flagObj && flagObj->getGOT() == GO_Type::Flag)
            {
                const auto* flag = static_cast<const noFlag*>(flagObj);
                if(countFlagRoutes(flag) <= 1u)
                    aii.DestroyFlag(flag);
            }
        }
        trackedActiveMines_.erase(key);
        unconnectedSiteFirstSeenGF_.erase(key);
        roadSplitAttempted_.erase(key);
    };

    if(allGeneralsWeaponFocus_)
    {
        // Granitminen nur dann abbauen, wenn echte produktive Steinbrueche UND ausreichend Lager-Bausteine vorhanden sind
        unsigned warehouseStones = 0u;
        for(const nobBaseWarehouse* wh : aii.getStorehouses())
        {
            if(wh)
                warehouseStones += wh->getNumRealWares(GoodType::Stones);
        }
        bool hasWorkingQuarry = false;
        for(const nobUsual* q : aii.getBuildings(BuildingType::Quarry))
        {
            if(q && !q->isProductionDisabled() && q->getProductivity() > 0u)
            {
                hasWorkingQuarry = true;
                break;
            }
        }
        if(hasWorkingQuarry && warehouseStones >= 24u)
        {
            const size_t granIdx = mineTypeToIndex(BuildingType::GraniteMine);
            if(granIdx < pendingMineReplacements_.size())
                pendingMineReplacements_[granIdx] = 0u;
            for(auto it = lostMineSpots_.begin(); it != lostMineSpots_.end();)
            {
                if(it->second.type == BuildingType::GraniteMine)
                    it = lostMineSpots_.erase(it);
                else
                    ++it;
            }

            std::vector<MapPoint> graniteSites;
            for(const noBuildingSite* site : aii.getBuildingSites())
            {
                if(site && site->getBuildingType() == BuildingType::GraniteMine && site->getPos().isValid())
                    graniteSites.push_back(site->getPos());
            }
            for(const MapPoint pos : graniteSites)
            {
                const unsigned key = encode(pos);
                destroySiteWithStubFlag(pos, key);
                demolishedSurplusKeys.insert(key);
                if(granIdx < currentMineTotals.size() && currentMineTotals[granIdx] > 0u)
                    --currentMineTotals[granIdx];
                demolishedAnySurplus = true;
            }

            std::vector<const nobUsual*> graniteMines;
            for(const nobUsual* mine : aii.getBuildings(BuildingType::GraniteMine))
            {
                if(mine)
                    graniteMines.push_back(mine);
            }
            for(const nobUsual* mine : graniteMines)
            {
                const MapPoint pos = mine->getPos();
                const unsigned key = encode(pos);
                trackedActiveMines_.erase(key);
                demolishWithStubFlag(mine, key);
                demolishedSurplusKeys.insert(key);
                if(granIdx < currentMineTotals.size() && currentMineTotals[granIdx] > 0u)
                    --currentMineTotals[granIdx];
                demolishedAnySurplus = true;
            }
        }

        // Ueberzaehlige Goldminen abbauen (Ziel: 1)
        const unsigned goldTarget = getTargetGoldMines();
        const size_t goldIdx = mineTypeToIndex(BuildingType::GoldMine);
        std::vector<MapPoint> goldSites;
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::GoldMine && site->getPos().isValid())
                goldSites.push_back(site->getPos());
        }
        std::vector<const nobUsual*> goldMines;
        for(const nobUsual* mine : aii.getBuildings(BuildingType::GoldMine))
        {
            if(mine)
                goldMines.push_back(mine);
        }

        if(goldSites.size() + goldMines.size() > goldTarget)
        {
            std::sort(goldSites.begin(), goldSites.end(), [&](MapPoint a, MapPoint b) {
                const unsigned da = distanceToNearestStorehouse(a);
                const unsigned db = distanceToNearestStorehouse(b);
                if(da != db)
                    return da > db;
                return encode(a) > encode(b);
            });
            std::sort(goldMines.begin(), goldMines.end(), [&](const nobUsual* a, const nobUsual* b) {
                const unsigned ka = encode(a->getPos());
                const unsigned kb = encode(b->getPos());
                const auto itA = mineExhaustionTicks_.find(ka);
                const auto itB = mineExhaustionTicks_.find(kb);
                const unsigned exA = (itA != mineExhaustionTicks_.end()) ? itA->second : 0u;
                const unsigned exB = (itB != mineExhaustionTicks_.end()) ? itB->second : 0u;
                if(exA != exB)
                    return exA > exB;
                if(a->getProductivity() != b->getProductivity())
                    return a->getProductivity() < b->getProductivity();
                const unsigned da = distanceToNearestStorehouse(a->getPos());
                const unsigned db = distanceToNearestStorehouse(b->getPos());
                if(da != db)
                    return da > db;
                return ka > kb;
            });

            size_t siteIdx = 0u;
            size_t mineIdx = 0u;
            while((goldSites.size() - siteIdx) + (goldMines.size() - mineIdx) > goldTarget)
            {
                if(siteIdx < goldSites.size())
                {
                    const MapPoint pos = goldSites[siteIdx++];
                    const unsigned key = encode(pos);
                    destroySiteWithStubFlag(pos, key);
                    demolishedSurplusKeys.insert(key);
                } else if(mineIdx < goldMines.size())
                {
                    const nobUsual* mine = goldMines[mineIdx++];
                    const MapPoint pos = mine->getPos();
                    const unsigned key = encode(pos);
                    trackedActiveMines_.erase(key);
                    lostMineSpots_.erase(key);
                    demolishWithStubFlag(mine, key);
                    demolishedSurplusKeys.insert(key);
                } else
                {
                    break;
                }
                if(goldIdx < currentMineTotals.size() && currentMineTotals[goldIdx] > 0u)
                    --currentMineTotals[goldIdx];
                demolishedAnySurplus = true;
            }
        }
        if(goldIdx < pendingMineReplacements_.size() && goldIdx < currentMineTotals.size())
        {
            const unsigned allowedPending =
              (currentMineTotals[goldIdx] < goldTarget) ? (goldTarget - currentMineTotals[goldIdx]) : 0u;
            if(pendingMineReplacements_[goldIdx] > allowedPending)
                pendingMineReplacements_[goldIdx] = allowedPending;
        }

        if(demolishedAnySurplus)
        {
            nextPlanGF_ = std::min(nextPlanGF_, currentGF + 1u);
        }
    }

    // Ueberzaehlige Muenzpraegereien immer auf getMaxMints() begrenzen (harte Obergrenze: max. 2, Waffenfokus: 1)
    {
        const unsigned maxMints = getMaxMints();
        std::vector<MapPoint> mintSites;
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Mint && site->getPos().isValid())
                mintSites.push_back(site->getPos());
        }
        std::vector<const nobUsual*> finishedMints;
        for(const nobUsual* mint : aii.getBuildings(BuildingType::Mint))
        {
            if(mint)
                finishedMints.push_back(mint);
        }
        if(mintSites.size() + finishedMints.size() > maxMints)
        {
            MapPoint keepRefGold = MapPoint::invalid();
            for(const nobUsual* gm : aii.getBuildings(BuildingType::GoldMine))
            {
                if(gm && demolishedSurplusKeys.find(encode(gm->getPos())) == demolishedSurplusKeys.end())
                {
                    keepRefGold = gm->getPos();
                    break;
                }
            }
            const auto mintDistScore = [&](MapPoint pos) -> unsigned {
                if(keepRefGold.isValid())
                    return gwb.calcDistance(pos, keepRefGold);
                return distanceToNearestStorehouse(pos);
            };
            std::sort(mintSites.begin(), mintSites.end(), [&](MapPoint a, MapPoint b) {
                const unsigned da = mintDistScore(a);
                const unsigned db = mintDistScore(b);
                if(da != db)
                    return da > db;
                return encode(a) > encode(b);
            });
            std::sort(finishedMints.begin(), finishedMints.end(), [&](const nobUsual* a, const nobUsual* b) {
                const unsigned da = mintDistScore(a->getPos());
                const unsigned db = mintDistScore(b->getPos());
                if(da != db)
                    return da > db;
                return encode(a->getPos()) > encode(b->getPos());
            });

            size_t siteIdx = 0u;
            size_t mintIdx = 0u;
            bool demolishedAnyMint = false;
            while((mintSites.size() - siteIdx) + (finishedMints.size() - mintIdx) > maxMints)
            {
                if(siteIdx < mintSites.size())
                {
                    const MapPoint pos = mintSites[siteIdx++];
                    const unsigned key = encode(pos);
                    destroySiteWithStubFlag(pos, key);
                    demolishedSurplusKeys.insert(key);
                } else if(mintIdx < finishedMints.size())
                {
                    const nobUsual* mint = finishedMints[mintIdx++];
                    const unsigned key = encode(mint->getPos());
                    demolishWithStubFlag(mint, key);
                    demolishedSurplusKeys.insert(key);
                } else
                {
                    break;
                }
                demolishedAnyMint = true;
            }
            if(demolishedAnyMint)
            {
                nextPlanGF_ = std::min(nextPlanGF_, currentGF + 1u);
            }
        }
    }

    for(const BuildingType mType : mineTypes)
    {
        const size_t idx = mineTypeToIndex(mType);
        if(idx >= pendingMineReplacements_.size() || pendingMineReplacements_[idx] == 0u)
            continue;
        // Frisch im selben/letzten NWF-Tick vorgemerkte Abrisse noch nicht gegen alte Engine-Listen kuerzen
        if(currentGF >= pendingMineReplacementGF_[idx] && (currentGF - pendingMineReplacementGF_[idx]) < 5u)
            continue;
        const unsigned target = getTargetMineCount(mType);
        const unsigned deficit = (currentMineTotals[idx] < target) ? (target - currentMineTotals[idx]) : 0u;
        if(pendingMineReplacements_[idx] > deficit)
            pendingMineReplacements_[idx] = deficit;
    }

    for(const BuildingType mType : mineTypes)
    {
        for(const nobUsual* mine : aii.getBuildings(mType))
        {
            if(!mine)
                continue;

            const MapPoint pos = mine->getPos();
            const unsigned key = encode(pos);
            if(demolishedSurplusKeys.find(key) != demolishedSurplusKeys.end())
                continue;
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
                    depletedMineSpots_.insert(key);
                    knownOreSpots_.erase(key);
                    trackedActiveMines_.erase(key);
                    lostMineSpots_.erase(key);
                    demolishWithStubFlag(mine, key);
                    activeTrackedKeys.erase(key);

                    // Sofortigen Ersatz fuer diesen Minentyp vormerken und Bauplanung am naechsten NWF-Tick ausloesen
                    const size_t idx = mineTypeToIndex(mType);
                    if(idx < pendingMineReplacements_.size())
                    {
                        const unsigned target = getTargetMineCount(mType);
                        if(pendingMineReplacements_[idx] < target)
                            ++pendingMineReplacements_[idx];
                        pendingMineReplacementGF_[idx] = currentGF;
                        if(nextPlanGF_ > currentGF + 1u)
                            nextPlanGF_ = currentGF + 1u;
                    }
                }
            }
        }
    }

    // 2. Erschoepfte oder dauerhaft unerreichbare Steinbrueche (kein laufbar erreichbarer Granit / echte Erschoepfung) abreissen
    std::unordered_set<unsigned> liveQuarryKeys;
    for(const nobUsual* quarry : aii.getBuildings(BuildingType::Quarry))
    {
        if(!quarry)
            continue;

        const MapPoint pos = quarry->getPos();
        const unsigned key = encode(pos);
        liveQuarryKeys.insert(key);
        activeTrackedKeys.insert(key);

        const auto [it, inserted] = buildingFirstSeenGF_.emplace(key, currentGF);
        const unsigned age = (currentGF >= it->second) ? (currentGF - it->second) : 0u;
        if(quarry->hasWorker())
        {
            workerFirstSeenGF_.emplace(key, currentGF);
        } else
        {
            workerFirstSeenGF_.erase(key);
            mineExhaustionTicks_.erase(key);
        }

        const unsigned quarryWorkRadius = getStonemasonWorkRadius(gwb);
        const auto hasAnyGraniteInRadius = [&]() {
            return gwb.checkPointsInRadius(
              pos, static_cast<unsigned short>(quarryWorkRadius),
              [&](const MapPoint pt, unsigned) {
                  return pt.isValid() && aii.isObjectTypeOnNode(pt, NodalObjectType::Granite);
              },
              false);
        };

        if(quarry->isOutOfResources() || notifiedOutOfResourcesQuarries_.count(key) != 0u)
        {
            if(!quarry->is_working)
            {
                if(hasAnyGraniteInRadius())
                    blockedSiteCooldown_[key] = currentGF;
                demolishWithStubFlag(quarry, key);
                activeTrackedKeys.erase(key);
            }
            continue;
        }

        if(inserted || age < 90u)
            continue;

        const bool hasReachableGranite = gwb.checkPointsInRadius(
          pos, static_cast<unsigned short>(quarryWorkRadius),
          [&](const MapPoint pt, unsigned) {
              return pt.isValid() && aii.isObjectTypeOnNode(pt, NodalObjectType::Granite)
                     && canFarmhandReachTarget(gwb, pos, pt, 20u);
          },
          false);

        if(!hasReachableGranite)
        {
            if(!quarry->is_working)
            {
                if(hasAnyGraniteInRadius())
                    blockedSiteCooldown_[key] = currentGF;
                demolishWithStubFlag(quarry, key);
                activeTrackedKeys.erase(key);
            }
            continue;
        }

        const noFlag* flag = quarry->getFlag();
        if(!quarry->hasWorker() || quarry->isProductionDisabled() || quarry->is_working
           || (flag && !flag->hasSpaceForWare()))
        {
            mineExhaustionTicks_.erase(key);
            continue;
        }

        const auto wIt = workerFirstSeenGF_.find(key);
        const unsigned workerAge =
          (wIt != workerFirstSeenGF_.end() && currentGF >= wIt->second) ? (currentGF - wIt->second) : 0u;
        if(workerAge < 1100u)
        {
            mineExhaustionTicks_.erase(key);
            continue;
        }

        if(quarry->getProductivity() > 0u)
        {
            mineExhaustionTicks_.erase(key);
        } else if(++mineExhaustionTicks_[key] >= 15u)
        {
            demolishWithStubFlag(quarry, key);
            blockedSiteCooldown_[key] = currentGF;
            activeTrackedKeys.erase(key);
        }
    }
    for(auto nIt = notifiedOutOfResourcesQuarries_.begin(); nIt != notifiedOutOfResourcesQuarries_.end();)
    {
        if(liveQuarryKeys.find(*nIt) == liveQuarryKeys.end())
            nIt = notifiedOutOfResourcesQuarries_.erase(nIt);
        else
            ++nIt;
    }

    // 2b. Leergefischte Fischerhuetten (echte NoRessources-Meldung oder kein erreichbares Ufer / dauerhaft 0%) abreissen
    //     und das abgefischte Kuestengebiet merken, damit kein Neubau-Loop auf Tiefwasserfischen entsteht
    const unsigned fisherWorkRadius = nofFarmhand::getWorkRadius(gwb.getGGS(), Job::Fisher);
    const PathConditionHuman humanCond(gwb);
    std::unordered_set<unsigned> liveFisheryKeys;
    for(const nobUsual* fishery : aii.getBuildings(BuildingType::Fishery))
    {
        if(!fishery)
            continue;

        const MapPoint pos = fishery->getPos();
        const unsigned key = encode(pos);
        liveFisheryKeys.insert(key);
        activeTrackedKeys.insert(key);

        const auto [it, inserted] = buildingFirstSeenGF_.emplace(key, currentGF);
        const unsigned age = (currentGF >= it->second) ? (currentGF - it->second) : 0u;
        if(fishery->hasWorker())
        {
            workerFirstSeenGF_.emplace(key, currentGF);
        } else
        {
            workerFirstSeenGF_.erase(key);
            mineExhaustionTicks_.erase(key);
        }

        if(fishery->isOutOfResources() || notifiedOutOfResourcesFisheries_.count(key) != 0u)
        {
            if(!fishery->is_working)
            {
                markDepletedFishArea(pos, true);
                demolishWithStubFlag(fishery, key);
                activeTrackedKeys.erase(key);
            }
            continue;
        }

        if(inserted || age < 90u)
            continue;

        const bool hasReachableWaterShore = gwb.checkPointsInRadius(
          pos, static_cast<unsigned short>(fisherWorkRadius),
          [&](const MapPoint shorePt, unsigned) {
              if(!shorePt.isValid() || !humanCond.isNodeOk(shorePt) || !canFarmhandReachTarget(gwb, pos, shorePt, 20u))
                  return false;
              for(const MapPoint nb : gwb.getNeighbours(shorePt))
              {
                  if(isFishableWaterNode(gwb, nb))
                      return true;
              }
              return false;
          },
          false);

        if(!hasReachableWaterShore)
        {
            if(!fishery->is_working)
            {
                demolishWithStubFlag(fishery, key);
                blockedSiteCooldown_[key] = currentGF;
                activeTrackedKeys.erase(key);
            }
            continue;
        }

        const noFlag* flag = fishery->getFlag();
        if(!fishery->hasWorker() || fishery->isProductionDisabled() || fishery->is_working
           || (flag && !flag->hasSpaceForWare()))
        {
            mineExhaustionTicks_.erase(key);
            continue;
        }

        const auto wIt = workerFirstSeenGF_.find(key);
        const unsigned workerAge =
          (wIt != workerFirstSeenGF_.end() && currentGF >= wIt->second) ? (currentGF - wIt->second) : 0u;
        if(workerAge < 1200u)
        {
            mineExhaustionTicks_.erase(key);
            continue;
        }

        if(fishery->getProductivity() > 0u)
        {
            mineExhaustionTicks_.erase(key);
        } else if(++mineExhaustionTicks_[key] >= 12u)
        {
            markDepletedFishArea(pos, false);
            demolishWithStubFlag(fishery, key);
            activeTrackedKeys.erase(key);
        }
    }
    for(auto nIt = notifiedOutOfResourcesFisheries_.begin(); nIt != notifiedOutOfResourcesFisheries_.end();)
    {
        if(liveFisheryKeys.find(*nIt) == liveFisheryKeys.end())
        {
            const MapPoint pt(static_cast<MapCoord>(*nIt % width), static_cast<MapCoord>(*nIt / width));
            if(pt.isValid())
                markDepletedFishArea(pt, true);
            nIt = notifiedOutOfResourcesFisheries_.erase(nIt);
        } else
        {
            ++nIt;
        }
    }

    // 2c. Dauerhaft unproduktive Jaeger (leergejagtes Revier: 0% ueber ~900 GF) abreissen/umsetzen
    for(const nobUsual* hunter : aii.getBuildings(BuildingType::Hunter))
    {
        if(!hunter)
            continue;

        const MapPoint pos = hunter->getPos();
        const unsigned key = encode(pos);
        activeTrackedKeys.insert(key);

        const auto [it, inserted] = buildingFirstSeenGF_.emplace(key, currentGF);
        const unsigned age = currentGF - it->second;
        if(inserted || age < 600u)
            continue;

        if(!hunter->isProductionDisabled())
        {
            if(hunter->getProductivity() > 0)
            {
                mineExhaustionTicks_.erase(key);
            } else if(++mineExhaustionTicks_[key] >= 20u)
            {
                demolishWithStubFlag(hunter, key);
                activeTrackedKeys.erase(key);
            }
        }
    }

    // 2d. Komplett abgeholzte Holzfaeller (echter Arbeitsradius) abreissen; Rodungs-Holzfaeller duerfen
    //     auch nahe einem Foerster schneller weiterziehen. Bei frisch gerodeten Bergfeldern sofort Geologen rufen.
    const unsigned wcWorkRadius = getWoodcutterWorkRadius(gwb);
    {
        std::unordered_set<unsigned> liveWcKeys;
        for(const nobUsual* wc : aii.getBuildings(BuildingType::Woodcutter))
        {
            if(wc)
                liveWcKeys.insert(encode(wc->getPos()));
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Woodcutter)
                liveWcKeys.insert(encode(site->getPos()));
        }
        for(auto it = clearingWoodcutterSpots_.begin(); it != clearingWoodcutterSpots_.end();)
        {
            if(liveWcKeys.find(*it) == liveWcKeys.end())
                it = clearingWoodcutterSpots_.erase(it);
            else
                ++it;
        }

        const unsigned curForestedMountains = static_cast<unsigned>(getForestedMountainPoints().size());
        if(curForestedMountains < lastForestedMountainCount_)
        {
            geologistCallHistory_.clear();
            nextGeologistGF_ = std::min(nextGeologistGF_, currentGF);
        }
        lastForestedMountainCount_ = curForestedMountains;
    }

    for(const nobUsual* wc : aii.getBuildings(BuildingType::Woodcutter))
    {
        if(!wc)
            continue;

        const MapPoint pos = wc->getPos();
        const unsigned key = encode(pos);
        activeTrackedKeys.insert(key);

        const auto [it, inserted] = buildingFirstSeenGF_.emplace(key, currentGF);
        const unsigned age = currentGF - it->second;
        const bool isClearingWc = (clearingWoodcutterSpots_.find(key) != clearingWoodcutterSpots_.end());
        if(inserted || age < (isClearingWc ? 180u : 450u))
            continue;

        if(!isClearingWc && distanceToNearestBuildingOrSite(pos, BuildingType::Forester) <= wcWorkRadius + 1u)
        {
            mineExhaustionTicks_.erase(key);
            continue;
        }

        const bool hasTreesNearby = gwb.checkPointsInRadius(
          pos, static_cast<unsigned short>(wcWorkRadius),
          [&](const MapPoint pt, unsigned) {
              return pt.isValid() && aii.getSurfaceResource(pt) == AISurfaceResource::Wood;
          },
          false);

        if(hasTreesNearby)
        {
            mineExhaustionTicks_.erase(key);
            continue;
        }

        if(!wc->isProductionDisabled())
        {
            if(wc->getProductivity() > 0)
            {
                mineExhaustionTicks_.erase(key);
            } else if(++mineExhaustionTicks_[key] >= (isClearingWc ? 3u : 8u))
            {
                demolishWithStubFlag(wc, key);
                activeTrackedKeys.erase(key);
                bool clearedUnreach = false;
                for(auto uIt = tempUnreachableCooldown_.begin(); uIt != tempUnreachableCooldown_.end();)
                {
                    const MapPoint uPos(static_cast<MapCoord>(uIt->first % width),
                                        static_cast<MapCoord>(uIt->first / width));
                    if(uPos.isValid() && gwb.calcDistance(pos, uPos) <= 12u)
                    {
                        uIt = tempUnreachableCooldown_.erase(uIt);
                        clearedUnreach = true;
                    } else
                    {
                        ++uIt;
                    }
                }
                if(clearedUnreach)
                {
                    reservedTrainingCastleSpotsValid_ = false;
                    mainRoadSplitPointsValid_ = false;
                    validSiteMemo_.clear();
                }
                for(auto bIt = blockedSiteCooldown_.begin(); bIt != blockedSiteCooldown_.end();)
                {
                    const MapPoint bPos(static_cast<MapCoord>(bIt->first % width),
                                        static_cast<MapCoord>(bIt->first / width));
                    if(bPos.isValid() && gwb.calcDistance(pos, bPos) <= 12u)
                        bIt = blockedSiteCooldown_.erase(bIt);
                    else
                        ++bIt;
                }
                nextPlanGF_ = std::min(nextPlanGF_, currentGF + 1u);
                if(isClearingWc)
                {
                    clearingWoodcutterSpots_.erase(key);
                    for(auto gIt = geologistCallHistory_.begin(); gIt != geologistCallHistory_.end();)
                    {
                        const MapPoint gPos(static_cast<MapCoord>(gIt->first % width),
                                            static_cast<MapCoord>(gIt->first / width));
                        if(gPos.isValid() && gwb.calcDistance(pos, gPos) <= 10u)
                            gIt = geologistCallHistory_.erase(gIt);
                        else
                            ++gIt;
                    }
                    nextGeologistGF_ = std::min(nextGeologistGF_, currentGF);
                }
            }
        }
    }

    // 2e. Sehr enge fruehe Bauernhoefe kontrolliert verlegen, sobald eine deutlich groessere Wiese (>= 8 Felder)
    //     auf gerodetem oder erobertem Gebiet bereitsteht
    const auto& finishedFarmsList = aii.getBuildings(BuildingType::Farm);
    for(const nobUsual* farm : finishedFarmsList)
    {
        if(!farm)
            continue;
        const unsigned fKey = encode(farm->getPos());
        activeTrackedKeys.insert(fKey);
        buildingFirstSeenGF_.emplace(fKey, currentGF);
    }
    const bool relocationCooldownReady =
      (lastFarmRelocationGF_ == 0u) ? (currentGF >= 2000u)
                                    : (currentGF >= lastFarmRelocationGF_ && (currentGF - lastFarmRelocationGF_) >= 1500u);
    const Inventory& farmInv = aii.getInventory();
    const unsigned storedFood =
      farmInv.goods[GoodType::Bread] + farmInv.goods[GoodType::Fish] + farmInv.goods[GoodType::Meat];
    if(relocationCooldownReady && finishedFarmsList.size() >= 6u
       && (farmInv.goods[GoodType::Grain] >= 4u || storedFood >= 10u))
    {
        const nobUsual* worstFarm = nullptr;
        unsigned worstFarmTiles = 4u;
        unsigned worstFarmProd = 101u;
        for(const nobUsual* farm : finishedFarmsList)
        {
            if(!farm)
                continue;
            const MapPoint fPos = farm->getPos();
            const unsigned fKey = encode(fPos);
            const auto fIt = buildingFirstSeenGF_.find(fKey);
            if(fIt == buildingFirstSeenGF_.end() || (currentGF - fIt->second) < 1200u)
                continue;
            const unsigned tiles = countFarmableTilesInRadius2(fPos);
            const unsigned prod = farm->getProductivity();
            if(tiles <= 3u && (prod < 30u || tiles <= 2u))
            {
                if(!worstFarm || tiles < worstFarmTiles || (tiles == worstFarmTiles && prod < worstFarmProd))
                {
                    worstFarm = farm;
                    worstFarmTiles = tiles;
                    worstFarmProd = prod;
                }
            }
        }

        if(worstFarm)
        {
            bool foundBetterMeadow = false;
            for(const MapPoint cand : getCandidatePointsForBuilding(BuildingType::Farm))
            {
                if(aii.getBuildingQuality(cand) != BuildingQuality::Castle)
                    continue;
                const unsigned cKey = encode(cand);
                const auto cdIt = blockedSiteCooldown_.find(cKey);
                if(cdIt != blockedSiteCooldown_.end() && (currentGF - cdIt->second) < BLOCKED_SITE_COOLDOWN_GF)
                    continue;
                const auto unreachIt = tempUnreachableCooldown_.find(cKey);
                if(unreachIt != tempUnreachableCooldown_.end()
                   && (currentGF - unreachIt->second) < TEMP_UNREACHABLE_COOLDOWN_GF)
                {
                    continue;
                }
                if(aii.isBuildingNearby(BuildingType::Farm, cand, 4)
                   || aii.isBuildingNearby(BuildingType::Forester, cand, 5))
                {
                    continue;
                }
                if(countFarmableTilesInRadius2(cand) < 8u)
                    continue;
                if(computeRoadConnectionPenalty(cand, BuildingType::Farm, false) < 500.0)
                {
                    foundBetterMeadow = true;
                    break;
                }
            }

            if(foundBetterMeadow)
            {
                const unsigned wKey = encode(worstFarm->getPos());
                demolishWithStubFlag(worstFarm, wKey);
                activeTrackedKeys.erase(wKey);
                lastFarmRelocationGF_ = currentGF;
                nextPlanGF_ = std::min(nextPlanGF_, currentGF + 1u);
            }
        }
    }

    // 3. Katapulte bleiben dauerhaft stehen (kein automatischer Rueckbau;
    //    das Katapult-Limit zaehlt ueber countActiveFrontCatapults() nur aktive Front-/Grenz-Katapulte)

    // 4. Veraltete Tracking-Eintraege bereinigen
    for(auto it = buildingFirstSeenGF_.begin(); it != buildingFirstSeenGF_.end();)
    {
        if(activeTrackedKeys.find(it->first) == activeTrackedKeys.end())
            it = buildingFirstSeenGF_.erase(it);
        else
            ++it;
    }

    for(auto it = workerFirstSeenGF_.begin(); it != workerFirstSeenGF_.end();)
    {
        if(activeTrackedKeys.find(it->first) == activeTrackedKeys.end())
            it = workerFirstSeenGF_.erase(it);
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

    // 5. Verwaiste Fahnen und tote Stichstrassen nach Gebaeudeabrissen schrittweise zurueckbauen
    //    (rollt ungenutzte Sackgassen bis zur naechsten Kreuzung auf und gibt gebundene Traeger & Bauplaetze frei)
    std::unordered_set<unsigned> activeDeadEndKeys;
    unsigned prunedFlagsThisTick = 0u;
    constexpr unsigned maxPrunedFlagsPerTick = 4u;

    // Abgelaufene Schutzfristen fuer Relay-Fahnen aus der Korridor-Wiederanbindung bereinigen
    for(auto rIt = relayFlagProtectedUntilGF_.begin(); rIt != relayFlagProtectedUntilGF_.end();)
    {
        if(currentGF >= rIt->second)
            rIt = relayFlagProtectedUntilGF_.erase(rIt);
        else
            ++rIt;
    }

    for(const noFlag* flag : getOwnedFlags())
    {
        if(!flag)
            continue;

        const MapPoint fPos = flag->getPos();
        if(!fPos.isValid() || !aii.isOwnTerritory(fPos))
            continue;

        const unsigned roadConns = countFlagRoadConnections(flag);
        if(roadConns >= 2u)
            continue;

        const unsigned totalRoutes = countFlagRoutes(flag);
        if(totalRoutes > roadConns)
            continue; // Besitzt noch einen direkten Gebaeudeeingang

        const MapPoint nw = gwb.getNeighbour(fPos, Direction::NorthWest);
        const bool hasBuildingNW = nw.isValid()
                                   && (aii.isObjectTypeOnNode(nw, NodalObjectType::Building)
                                       || aii.isObjectTypeOnNode(nw, NodalObjectType::Buildingsite));
        if(hasBuildingNW)
            continue;

        // Schutz fuer eine soeben im selben/letzten NWF-Tick in Auftrag gegebene Baustelle
        if(lastPlannedSitePos_.isValid() && currentGF >= lastPlannedSiteGF_ && (currentGF - lastPlannedSiteGF_) <= 45u
           && gwb.getNeighbour(lastPlannedSitePos_, Direction::SouthEast) == fPos)
        {
            continue;
        }

        // Schutz fuer laufenden 2-Schritt-Stau-Bypass
        if(pendingBypass_.has_value() && pendingBypass_->midFlag == fPos)
            continue;

        const unsigned fKey = encode(fPos);

        // Schutz fuer Zwischenfahnen / Split-Fahnen laufender Korridor-Bruecken
        const auto relayIt = relayFlagProtectedUntilGF_.find(fKey);
        if(relayIt != relayFlagProtectedUntilGF_.end() && currentGF < relayIt->second)
            continue;

        // Schutz fuer aktive Geologen-Erkundungsfahnen am Berg
        const auto geoIt = geologistCallHistory_.find(fKey);
        if(geoIt != geologistCallHistory_.end() && currentGF >= geoIt->second && (currentGF - geoIt->second) < 750u)
            continue;

        if(roadConns == 1u)
        {
            const unsigned char myId = aii.getPlayerId();
            const uint8_t myOwner = static_cast<uint8_t>(myId + 1u);
            const bool coversUsefulMineSpot = gwb.checkPointsInRadius(
              fPos, 6,
              [&](const MapPoint pt, unsigned) {
                  if(!pt.isValid())
                      return false;
                  const uint8_t owner = gwb.getNode(pt).owner;
                  if(owner != myOwner && owner != 0u)
                      return false;
                  if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                      return false;
                  const unsigned ptKey = encode(pt);
                  if(depletedMineSpots_.find(ptKey) != depletedMineSpots_.end())
                      return false;

                  if(aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine)
                  {
                      const bool isUnexplored = (aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing)
                                                 || aii.isObjectTypeOnNode(pt, NodalObjectType::Environment))
                                                && !getSignAt(gwb, pt);
                      const bool hasKnownOre =
                        (getSignAt(gwb, pt) != nullptr || knownOreSpots_.find(ptKey) != knownOreSpots_.end())
                        && gwb.getNode(pt).resources.getAmount() > 0u;
                      return isUnexplored || hasKnownOre;
                  }
                  if(aii.isObjectTypeOnNode(pt, NodalObjectType::Fire)
                     && (lostMineSpots_.find(ptKey) != lostMineSpots_.end()
                         || knownOreSpots_.find(ptKey) != knownOreSpots_.end())
                     && gwb.getNode(pt).resources.getAmount() > 0u)
                  {
                      // Zufahrtsfahne nicht abreissen, solange eine zerstoerte Mine auf bekanntem Erz noch brennt
                      return true;
                  }
                  return false;
              },
              false);
            if(coversUsefulMineSpot)
                continue;
        }

        activeDeadEndKeys.insert(fKey);
        const unsigned seenTicks = ++deadEndFlagTicks_[fKey];
        const unsigned requiredTicks = (totalRoutes == 0u) ? 1u : ((getFlagWareCount(flag) > 0u) ? 4u : 2u);

        if(seenTicks >= requiredTicks && prunedFlagsThisTick < maxPrunedFlagsPerTick)
        {
            aii.DestroyFlag(flag);
            deadEndFlagTicks_.erase(fKey);
            activeDeadEndKeys.erase(fKey);
            ++prunedFlagsThisTick;
        }
    }

    for(auto it = deadEndFlagTicks_.begin(); it != deadEndFlagTicks_.end();)
    {
        if(activeDeadEndKeys.find(it->first) == activeDeadEndKeys.end())
            it = deadEndFlagTicks_.erase(it);
        else
            ++it;
    }
}

void SmartFairAI::manageCatapults(const EconomyState& eco)
{
    // Stein-Schutzschaltung mit Hysterese ueber echte Lager-Bausteine (ohne Steine in Katapulten)
    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(!catapult)
            continue;

        if(eco.warehouseStones < CATAPULT_STOP_STONES)
        {
            if(!catapult->isProductionDisabled())
                aii.SetProductionEnabled(catapult->getPos(), false);
        } else if(eco.warehouseStones >= CATAPULT_RESUME_STONES)
        {
            if(catapult->isProductionDisabled())
                aii.SetProductionEnabled(catapult->getPos(), true);
        }
    }
}

void SmartFairAI::manageArmories(const EconomyState& /*eco*/)
{
    // Waffenschmieden duerfen niemals am Arbeiten gehindert werden
    for(const nobUsual* armory : aii.getBuildings(BuildingType::Armory))
    {
        if(armory && armory->isProductionDisabled())
            aii.SetProductionEnabled(armory->getPos(), true);
    }
}

void SmartFairAI::manageToolProduction(const EconomyState& eco)
{
    const GamePlayer& self = gwb.getPlayer(aii.getPlayerId());
    const unsigned existingRodOrders = self.getToolsOrdered(Tool::RodAndLine);
    const bool zeroMeansRandom = (gwb.getGGS().getSelection(AddonId::METALWORKSBEHAVIORONZERO) == 0);

    const auto& metalworksList = aii.getBuildings(BuildingType::Metalworks);
    if(metalworksList.empty())
    {
        if(!toolSettingsApplied_ || existingRodOrders > 0u)
        {
            DesiredToolWeights initW;
            initW.rodAndLine = 0u;
            if(zeroMeansRandom)
                initW.hammer = 1u;

            bool applied = false;
            if(existingRodOrders > 0u)
            {
                ToolSettings s{};
                s[Tool::Hammer] = initW.hammer;
                s[Tool::RodAndLine] = 0u;
                helpers::EnumArray<int8_t, Tool> orderDelta{};
                orderDelta[Tool::RodAndLine] = -static_cast<int8_t>(std::min<unsigned>(existingRodOrders, 100u));
                applied = aii.ChangeTools(s, orderDelta.data());
            } else
            {
                applied = applyToolSettings(aii, initW);
            }
            if(applied)
            {
                lastToolWeights_ = initW.toArray();
                toolSettingsApplied_ = true;
            }
        }
        return;
    }

    const Inventory& inv = aii.getInventory();
    const auto calcDeficit = [](unsigned required, unsigned workers) -> unsigned {
        return (required > workers) ? (required - workers) : 0u;
    };

    const unsigned totalMines = eco.getTotalMines();
    const unsigned pickAxeDef = calcDeficit(totalMines, inv.people[Job::Miner])
                                + calcDeficit(eco.quarries, inv.people[Job::Stonemason]);
    const unsigned crucibleDef = calcDeficit(eco.ironSmelters, inv.people[Job::IronFounder])
                                 + calcDeficit(eco.mints, inv.people[Job::Minter]);
    const unsigned desiredBuilders = getDesiredBuilderCount(eco);
    const unsigned desiredGeologists = hasAnyOwnedMineSpot() ? ((eco.militaryBuildings >= 4u) ? 2u : 1u) : 0u;
    const unsigned hammerDef = calcDeficit(desiredBuilders, inv.people[Job::Builder])
                               + calcDeficit(desiredGeologists, inv.people[Job::Geologist]);

    const bool allowSpareBuffer = (eco.iron >= 6u && eco.boards >= 10u);

    auto calcWeight = [&](GoodType toolGood, unsigned deficit, bool criticalReserve) -> uint8_t {
        const unsigned stock = inv.goods[toolGood];
        if(stock < deficit)
            return static_cast<uint8_t>(std::min<unsigned>(10u, 7u + (deficit - stock) * 2u));
        if(criticalReserve && allowSpareBuffer && stock == 0u)
            return 3u;
        return 0u;
    };

    DesiredToolWeights w;
    const bool conserveBoardsForSawmill =
      eco.sawmillEmergency && eco.boards < SAWMILL_EMERGENCY_METALWORKS_PAUSE_BOARDS;
    const bool needEmergencySaw =
      conserveBoardsForSawmill && inv.people[Job::Carpenter] == 0u && inv.goods[GoodType::Saw] == 0u;

    const bool triggerExpansionWave = (economyExpansionStage_ > expansionToolWaveOrdered_) && !conserveBoardsForSawmill;
    const unsigned builderReserveTarget =
      (economyExpansionStage_ >= 3u) ? 9u
                                     : ((economyExpansionStage_ == 2u) ? 8u : ((economyExpansionStage_ == 1u) ? 6u : 3u));

    unsigned waveScythes = 0u;
    unsigned wavePickAxes = 0u;
    unsigned waveRollingpins = 0u;
    unsigned waveCleavers = 0u;
    unsigned waveHammers = 0u;
    unsigned waveCrucibles = 0u;
    unsigned waveTongs = 0u;
    if(triggerExpansionWave)
    {
        for(unsigned wave = expansionToolWaveOrdered_ + 1u; wave <= economyExpansionStage_; ++wave)
        {
            if(wave == 1u)
            {
                waveScythes += ECO_WAVE1_ORDER_SCYTHES;
                wavePickAxes += ECO_WAVE1_ORDER_PICKAXES;
                waveRollingpins += ECO_WAVE1_ORDER_ROLLINGPINS;
                waveCleavers += ECO_WAVE1_ORDER_CLEAVERS;
            } else if(wave == 2u)
            {
                waveScythes += ECO_WAVE2_ORDER_SCYTHES;
                wavePickAxes += ECO_WAVE2_ORDER_PICKAXES;
                waveRollingpins += ECO_WAVE2_ORDER_ROLLINGPINS;
                waveCleavers += ECO_WAVE2_ORDER_CLEAVERS;
            } else if(wave == 3u)
            {
                waveScythes += ECO_WAVE3_ORDER_SCYTHES;
                wavePickAxes += ECO_WAVE3_ORDER_PICKAXES;
                waveRollingpins += ECO_WAVE3_ORDER_ROLLINGPINS;
                waveCleavers += ECO_WAVE3_ORDER_CLEAVERS;
            }
        }

        const unsigned targetBuilderCap =
          (economyExpansionStage_ >= 3u) ? 10u : ((economyExpansionStage_ == 2u) ? 9u : 7u);
        const unsigned currentBuilderCapacity =
          inv.people[Job::Builder] + inv.goods[GoodType::Hammer] + self.getToolsOrdered(Tool::Hammer);
        const unsigned hammerWaveCap =
          std::min<unsigned>(6u, (economyExpansionStage_ - expansionToolWaveOrdered_) * ECO_WAVE_MAX_HAMMERS);
        waveHammers =
          std::min<unsigned>(hammerWaveCap,
                             (targetBuilderCap > currentBuilderCapacity) ? (targetBuilderCap - currentBuilderCapacity) : 0u);

        // Passende Schmelztiegel & Zangen gestuft fuer die zusaetzlichen Eisenschmelzen und Waffenschmieden mitbestellen
        const unsigned stageTargetIron = getTargetIronMines();
        const unsigned desiredCruciblesTotal = stageTargetIron + getMaxMints();
        const unsigned currentCruciblesTotal = inv.goods[GoodType::Crucible] + inv.people[Job::IronFounder]
                                               + inv.people[Job::Minter] + self.getToolsOrdered(Tool::Crucible);
        const unsigned crucibleWaveCap =
          (economyExpansionStage_ >= 3u) ? 6u : ((economyExpansionStage_ == 2u) ? 4u : 2u);
        waveCrucibles = std::min<unsigned>(
          crucibleWaveCap,
          (desiredCruciblesTotal > currentCruciblesTotal) ? (desiredCruciblesTotal - currentCruciblesTotal) : 0u);

        const unsigned desiredTongsTotal = stageTargetIron;
        const unsigned currentTongsTotal =
          inv.goods[GoodType::Tongs] + inv.people[Job::Armorer] + self.getToolsOrdered(Tool::Tongs);
        waveTongs = std::min<unsigned>(
          crucibleWaveCap, (desiredTongsTotal > currentTongsTotal) ? (desiredTongsTotal - currentTongsTotal) : 0u);
    }

    if(conserveBoardsForSawmill)
    {
        // Im Saegewerk-Notfall mit knappen Brettern keine Bretter fuer sonstige Werkzeuge verbrauchen;
        // nur falls keine Saege/Zimmermann vorhanden ist, exklusiv eine Saege herstellen
        w.saw = needEmergencySaw ? 10u : 0u;
    } else
    {
        const unsigned requiredSawmills = std::max(eco.sawmills, eco.sawmillEmergency ? 1u : 0u);
        w.tongs = calcWeight(GoodType::Tongs, calcDeficit(eco.armories, inv.people[Job::Armorer]), false);
        w.hammer = calcWeight(GoodType::Hammer, hammerDef, inv.people[Job::Builder] < builderReserveTarget);
        w.axe = calcWeight(GoodType::Axe, calcDeficit(eco.woodcutters, inv.people[Job::Woodcutter]), false);
        w.saw = calcWeight(GoodType::Saw, calcDeficit(requiredSawmills, inv.people[Job::Carpenter]), false);
        w.pickAxe = calcWeight(GoodType::PickAxe, pickAxeDef, true);
        w.shovel = calcWeight(GoodType::Shovel, calcDeficit(eco.foresters, inv.people[Job::Forester]), false);
        w.crucible = calcWeight(GoodType::Crucible, crucibleDef, false);
        w.rodAndLine = 0u;
        w.scythe = calcWeight(GoodType::Scythe, calcDeficit(eco.farms, inv.people[Job::Farmer]), true);
        w.cleaver = calcWeight(GoodType::Cleaver, calcDeficit(eco.slaughterhouses, inv.people[Job::Butcher]), false);
        w.rollingpin = calcWeight(GoodType::Rollingpin, calcDeficit(eco.bakeries, inv.people[Job::Baker]), false);
        w.bow = calcWeight(GoodType::Bow, calcDeficit(eco.hunters, inv.people[Job::Hunter]), false);

        // Solange Werkzeugwellen laufen, Bauarbeiter-Haemmer zuerst hoch gewichten, dann Nahrung/Hacken/Industrie
        if(self.getToolsOrdered(Tool::Hammer) > 0u || (triggerExpansionWave && waveHammers > 0u))
            w.hammer = std::max<uint8_t>(w.hammer, (inv.people[Job::Builder] < builderReserveTarget) ? 10u : 8u);
        if(self.getToolsOrdered(Tool::Scythe) > 0u || (triggerExpansionWave && waveScythes > 0u))
            w.scythe = std::max<uint8_t>(w.scythe, 8u);
        if(self.getToolsOrdered(Tool::Rollingpin) > 0u || (triggerExpansionWave && waveRollingpins > 0u))
            w.rollingpin = std::max<uint8_t>(w.rollingpin, 8u);
        if(self.getToolsOrdered(Tool::Cleaver) > 0u || (triggerExpansionWave && waveCleavers > 0u))
            w.cleaver = std::max<uint8_t>(w.cleaver, 8u);
        if(self.getToolsOrdered(Tool::PickAxe) > 0u || (triggerExpansionWave && wavePickAxes > 0u))
            w.pickAxe = std::max<uint8_t>(w.pickAxe, 6u);
        if(self.getToolsOrdered(Tool::Crucible) > 0u || (triggerExpansionWave && waveCrucibles > 0u))
            w.crucible = std::max<uint8_t>(w.crucible, 5u);
        if(self.getToolsOrdered(Tool::Tongs) > 0u || (triggerExpansionWave && waveTongs > 0u))
            w.tongs = std::max<uint8_t>(w.tongs, 5u);
    }

    w.rodAndLine = 0u;

    uint8_t desiredMaxWeight = 0u;
    for(const uint8_t val : w.toArray())
        desiredMaxWeight = std::max(desiredMaxWeight, val);

    // Bei METALWORKSBEHAVIORONZERO == 0 wuerde die Engine bei lauter Nullen zufaellig auch Angeln bauen
    if(zeroMeansRandom && desiredMaxWeight == 0u)
        w.hammer = 1u;

    const std::array<uint8_t, 12> arr = w.toArray();

    bool orderedBatchNow = false;
    if(triggerExpansionWave || existingRodOrders > 0u)
    {
        ToolSettings s{};
        s[Tool::Tongs] = w.tongs;
        s[Tool::Hammer] = w.hammer;
        s[Tool::Axe] = w.axe;
        s[Tool::Saw] = w.saw;
        s[Tool::PickAxe] = w.pickAxe;
        s[Tool::Shovel] = w.shovel;
        s[Tool::Crucible] = w.crucible;
        s[Tool::RodAndLine] = 0u;
        s[Tool::Scythe] = w.scythe;
        s[Tool::Cleaver] = w.cleaver;
        s[Tool::Rollingpin] = w.rollingpin;
        s[Tool::Bow] = w.bow;

        helpers::EnumArray<int8_t, Tool> orderDelta{};
        if(triggerExpansionWave)
        {
            orderDelta[Tool::Scythe] = static_cast<int8_t>(waveScythes);
            orderDelta[Tool::PickAxe] = static_cast<int8_t>(wavePickAxes);
            orderDelta[Tool::Rollingpin] = static_cast<int8_t>(waveRollingpins);
            orderDelta[Tool::Cleaver] = static_cast<int8_t>(waveCleavers);
            orderDelta[Tool::Hammer] = static_cast<int8_t>(waveHammers);
            orderDelta[Tool::Crucible] = static_cast<int8_t>(waveCrucibles);
            orderDelta[Tool::Tongs] = static_cast<int8_t>(waveTongs);
        }
        if(existingRodOrders > 0u)
            orderDelta[Tool::RodAndLine] = -static_cast<int8_t>(std::min<unsigned>(existingRodOrders, 100u));

        if(aii.ChangeTools(s, orderDelta.data()))
        {
            if(triggerExpansionWave)
            {
                expansionToolWaveOrdered_ = economyExpansionStage_;
                orderedBatchNow = true;
                nextPlanGF_ = std::min(nextPlanGF_, currentGF_ + 1u);
            }
            lastToolWeights_ = arr;
            toolSettingsApplied_ = true;
        }
    } else if(!toolSettingsApplied_ || arr != lastToolWeights_)
    {
        if(applyToolSettings(aii, w))
        {
            lastToolWeights_ = arr;
            toolSettingsApplied_ = true;
        }
    }

    // Schlosserei aktiv lassen, solange offene Bestellungen laufen; ansonsten bei fehlendem Bedarf pausieren
    // und im Saegewerk-Notfall Bretter fuer den Neubau schuetzen (mindestens 2 Bretter fuer das Saegewerk reservieren)
    const unsigned totalOrdered = getTotalToolsOrdered();
    const unsigned pendingNonRodOrders = (totalOrdered > existingRodOrders) ? (totalOrdered - existingRodOrders) : 0u;
    const bool hasPendingOrders = orderedBatchNow || (pendingNonRodOrders > 0u);
    bool shouldProduce = hasPendingOrders || ((desiredMaxWeight > 0u) && (eco.toolShortage || eco.iron >= 5u));
    if(conserveBoardsForSawmill)
    {
        const bool canSpendBoardOnSaw =
          needEmergencySaw && (eco.boards >= 3u || eco.connectedFinishedSawmills > 0u);
        shouldProduce = canSpendBoardOnSaw;
    }
    for(const nobUsual* mw : metalworksList)
    {
        if(!mw)
            continue;
        if(mw->isProductionDisabled() == shouldProduce)
            aii.SetProductionEnabled(mw->getPos(), shouldProduce);
    }
}

void SmartFairAI::manageTransportPriorities(const EconomyState& eco)
{
    const bool boostWoodTransport = (eco.warehouseBoards < WOOD_TRANSPORT_BOOST_BOARD_THRESHOLD);
    if(transportSettingsApplied_ && woodTransportBoosted_ == boostWoodTransport)
        return;

    TransportOrders desiredOrder = getOrderingFromTransportPrio(STD_TRANSPORT_PRIO);
    if(boostWoodTransport)
    {
        const uint8_t woodGroup = STD_TRANSPORT_PRIO[GoodType::Wood];
        const auto it = std::find(desiredOrder.begin(), desiredOrder.end(), woodGroup);
        if(it != desiredOrder.end())
            std::rotate(desiredOrder.begin(), it, it + 1);
    }

    if(aii.ChangeTransport(desiredOrder))
    {
        transportSettingsApplied_ = true;
        woodTransportBoosted_ = boostWoodTransport;
    }
}

void SmartFairAI::manageCoalAndSurplusConsumers(const EconomyState& eco)
{
    unsigned trainingNonGenerals = 0u;
    for(const nobMilitary* trainingFort : findTrainingFortresses())
    {
        if(!trainingFort)
            continue;
        for(const nofPassiveSoldier& soldier : trainingFort->getTroops())
        {
            if(static_cast<unsigned>(soldier.getRank()) < 4u)
                ++trainingNonGenerals;
        }
    }
    const unsigned soldiersNeedingCoins = eco.hqNonGenerals + trainingNonGenerals;

    // 1. Eisenschmelzen duerfen niemals am Arbeiten gehindert werden
    for(const nobUsual* smelter : aii.getBuildings(BuildingType::Ironsmelter))
    {
        if(smelter && smelter->isProductionDisabled())
            aii.SetProductionEnabled(smelter->getPos(), true);
    }

    // 2. Muenzpraegereien: im Waffenfokus bei knapper Kohle fruehzeitig zugunsten von Schmelzen/Schmieden pausieren
    if(!mintsPaused_)
    {
        if(allGeneralsWeaponFocus_)
        {
            if(eco.coal < 8u && eco.coins >= 6u && soldiersNeedingCoins <= 2u)
                mintsPaused_ = true;
        } else if(eco.coal < 6u && eco.coins >= 14u && soldiersNeedingCoins == 0u)
        {
            mintsPaused_ = true;
        }
    } else
    {
        if(allGeneralsWeaponFocus_)
        {
            if(eco.coal >= 12u || eco.coins <= 3u || soldiersNeedingCoins >= 4u)
                mintsPaused_ = false;
        } else if(eco.coins <= 9u || soldiersNeedingCoins >= 2u || eco.coal >= 10u)
        {
            mintsPaused_ = false;
        }
    }

    for(const nobUsual* mint : aii.getBuildings(BuildingType::Mint))
    {
        if(mint && mint->isProductionDisabled() != mintsPaused_)
            aii.SetProductionEnabled(mint->getPos(), !mintsPaused_);
    }

    // 3. Saegewerke duerfen niemals pausiert werden (z. B. nach Savegame-Uebernahme sofort reaktivieren)
    for(const nobUsual* sawmill : aii.getBuildings(BuildingType::Sawmill))
    {
        if(sawmill && sawmill->isProductionDisabled())
            aii.SetProductionEnabled(sawmill->getPos(), true);
    }

    // 4. Eselzucht: bei akutem Getreidemangel pausieren, damit Brauerei & Baeckereien Vorrang behalten
    if(!donkeyBreedersPaused_)
    {
        if(eco.grain < 2u && (eco.beer < 4u || eco.foodTotal < 6u))
            donkeyBreedersPaused_ = true;
    } else
    {
        if(eco.grain >= 5u)
            donkeyBreedersPaused_ = false;
    }

    for(const nobUsual* breeder : aii.getBuildings(DONKEY_BREEDER_TYPE))
    {
        if(breeder && breeder->isProductionDisabled() != donkeyBreedersPaused_)
            aii.SetProductionEnabled(breeder->getPos(), !donkeyBreedersPaused_);
    }
}

void SmartFairAI::manageStorehouses()
{
    // Schwerter, Schilde und Bier duerfen strikt nur im HQ eingelagert werden:
    // - HQ erhaelt explizit EInventorySetting::Collect ("Einlagern"), sodass Waffen & Bier gezielt ins HQ gezogen
    //   und dort eingelagert werden.
    // - Alle sekundaeren Lagerhaeuser/Haefen erhalten dauerhaft Stop | Send (Einlagern verbieten + Auslagern).
    const nobHQ* hq = aii.getHeadquarter();

    constexpr GoodType hqOnlyGoods[] = {GoodType::Sword,
                                        GoodType::ShieldRomans,
                                        GoodType::ShieldVikings,
                                        GoodType::ShieldAfricans,
                                        GoodType::ShieldJapanese,
                                        GoodType::Beer};

    const auto stopAndSend = InventorySetting(static_cast<EInventorySetting>(
      static_cast<uint8_t>(EInventorySetting::Stop) | static_cast<uint8_t>(EInventorySetting::Send)));
    const auto collectInHq = InventorySetting(EInventorySetting::Collect);
    const auto allowNormal = InventorySetting(static_cast<EInventorySetting>(0));

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;

        const bool isHq =
          (hq != nullptr && wh->getPos() == hq->getPos()) || wh->getBuildingType() == BuildingType::Headquarters;
        const InventorySetting desired = (hq == nullptr) ? allowNormal : (isHq ? collectInHq : stopAndSend);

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

const std::vector<const noFlag*>& SmartFairAI::collectMainNetworkFlags() const
{
    if(!mainNetworkCacheValid_)
    {
        if(const nobHQ* hq = aii.getHeadquarter())
        {
            if(const noFlag* hqFlag = hq->getFlag())
                mainFlagsCache_ = collectFlagsFromSeeds(aii, {hqFlag});
            else
                mainFlagsCache_ = collectFlags(aii);
        } else
        {
            mainFlagsCache_ = collectFlags(aii);
        }
        mainNetworkCacheValid_ = true;
    }
    return mainFlagsCache_;
}

const std::vector<MapPoint>& SmartFairAI::getMainRoadSplitPoints() const
{
    if(!mainRoadSplitPointsValid_)
    {
        mainRoadSplitPointsCache_.clear();
        std::unordered_set<const RoadSegment*> visitedSegs;
        for(const noFlag* netFlag : collectMainNetworkFlags())
        {
            if(!netFlag)
                continue;
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                const RoadSegment* seg = netFlag->getRoute(dir);
                if(!isRoadToFlag(seg) || seg->getF1() != netFlag || !visitedSegs.insert(seg).second)
                    continue;

                const unsigned segLen = seg->getLength();
                if(segLen < 4u)
                    continue;

                MapPoint cur = netFlag->getPos();
                for(unsigned step = 0u; step + 1u < segLen; ++step)
                {
                    cur = gwb.getNeighbour(cur, seg->getRoute(step));
                    if(!cur.isValid())
                        break;
                    if(step < 1u || step + 2u >= segLen)
                        continue;
                    if(!canSafelyPlaceSplitFlag(cur))
                        continue;
                    mainRoadSplitPointsCache_.push_back(cur);
                }
            }
        }
        mainRoadSplitPointsValid_ = true;
    }
    return mainRoadSplitPointsCache_;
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

    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    std::sort(pairs.begin(), pairs.end(),
              [](const FlagPair& a, const FlagPair& b) { return a.approxDist < b.approxDist; });

    // Raeumliche Streuung: pro Start- bzw. Zielfahne max. 3 Versuche, damit ein blockierter Keil nicht alle Tests aufbraucht
    std::vector<FlagPair> selectedPairs;
    selectedPairs.reserve(64u);
    std::unordered_map<unsigned, unsigned> startUseCount;
    std::unordered_map<unsigned, unsigned> endUseCount;
    constexpr unsigned maxDiverseChecks = 64u;
    for(const FlagPair& p : pairs)
    {
        if(selectedPairs.size() >= maxDiverseChecks)
            break;
        unsigned& sCount = startUseCount[encode(p.startPos)];
        unsigned& eCount = endUseCount[encode(p.endPos)];
        if(sCount >= 3u || eCount >= 3u)
            continue;
        ++sCount;
        ++eCount;
        selectedPairs.push_back(p);
    }

    MapPoint bestStart = MapPoint::invalid();
    std::vector<Direction> bestRoute;
    unsigned bestLength = std::numeric_limits<unsigned>::max();
    bool bestFarmSafe = false;

    for(const FlagPair& p : selectedPairs)
    {
        if(p.approxDist > bestLength)
            break;

        std::vector<Direction> route;
        unsigned rawLength = 0u;
        if(!aii.findFreePathForNewRoad(p.startPos, p.endPos, &route, &rawLength, std::min(maxLength, bestLength)))
            continue;

        const unsigned stepLen = static_cast<unsigned>(route.size());
        if(stepLen == 0u || stepLen > maxLength || stepLen > bestLength)
            continue;

        const bool farmSafe = isRoadPathSafeForFarms(p.startPos, p.endPos, route);
        if(strictFarmCheck && !farmSafe)
            continue;
        if(stepLen == bestLength && (!farmSafe || bestFarmSafe))
            continue;

        bestLength = stepLen;
        bestFarmSafe = farmSafe;
        bestStart = p.startPos;
        bestRoute = std::move(route);
    }

    if(!bestStart.isValid() || bestRoute.empty())
        return false;

    return aii.BuildRoad(bestStart, false, bestRoute);
}

bool SmartFairAI::bridgeComponentViaOwnCorridor(const std::vector<const noFlag*>& islandFlags,
                                                const std::vector<const noFlag*>& mainFlags, unsigned maxDirectRoadLen,
                                                unsigned currentGF)
{
    if(islandFlags.empty() || mainFlags.empty())
        return false;

    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    const size_t totalTiles = static_cast<size_t>(width) * height;
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    const auto decode = [&](unsigned k) {
        return MapPoint(static_cast<MapCoord>(k % width), static_cast<MapCoord>(k / width));
    };

    std::unordered_set<unsigned> islandFlagKeys;
    islandFlagKeys.reserve(islandFlags.size());
    for(const noFlag* iFlag : islandFlags)
    {
        if(iFlag && aii.isOwnTerritory(iFlag->getPos()))
            islandFlagKeys.insert(encode(iFlag->getPos()));
    }
    if(islandFlagKeys.empty())
        return false;

    struct CorridorSeed
    {
        MapPoint pos;
        bool needsSplitFlag = false;
    };

    constexpr unsigned NO_PARENT = std::numeric_limits<unsigned>::max();
    constexpr uint16_t DIST_INF = std::numeric_limits<uint16_t>::max();
    constexpr unsigned MAX_CORRIDOR_DEPTH = 180u;

    std::vector<uint16_t> dist(totalTiles, DIST_INF);
    std::vector<unsigned> parent(totalTiles, NO_PARENT);
    std::vector<unsigned> seedIdx(totalTiles, NO_PARENT);
    std::vector<CorridorSeed> seeds;
    std::vector<unsigned> queue;
    seeds.reserve(mainFlags.size() * 2u);
    queue.reserve(512u);

    // Bestehende Fahnen des Hauptnetzes zuerst seeden (bevorzugt gegenueber Strassen-Splits bei gleicher Distanz)
    for(const noFlag* mFlag : mainFlags)
    {
        if(!mFlag || !aii.isOwnTerritory(mFlag->getPos()))
            continue;
        const MapPoint mPos = mFlag->getPos();
        const unsigned k = encode(mPos);
        if(dist[k] != DIST_INF)
            continue;
        const unsigned sId = static_cast<unsigned>(seeds.size());
        seeds.push_back(CorridorSeed{mPos, false});
        dist[k] = 0u;
        seedIdx[k] = sId;
        queue.push_back(k);
    }

    // Zusaetzlich teilbare Strassenfelder zwischen Hauptnetz-Fahnen als Split-Seeds aufnehmen
    std::unordered_set<const RoadSegment*> visitedSegs;
    for(const noFlag* mFlag : mainFlags)
    {
        if(!mFlag)
            continue;
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = mFlag->getRoute(dir);
            if(!isRoadToFlag(seg) || seg->getF1() != mFlag || !visitedSegs.insert(seg).second)
                continue;
            const unsigned len = seg->getLength();
            if(len < 4u)
                continue;
            MapPoint cur = mFlag->getPos();
            for(unsigned step = 0u; step + 1u < len; ++step)
            {
                cur = gwb.getNeighbour(cur, seg->getRoute(step));
                if(!cur.isValid())
                    break;
                if(step < 1u || step + 2u >= len)
                    continue;
                if(!canSafelyPlaceSplitFlag(cur))
                    continue;
                const unsigned k = encode(cur);
                if(dist[k] != DIST_INF)
                    continue;
                const unsigned sId = static_cast<unsigned>(seeds.size());
                seeds.push_back(CorridorSeed{cur, true});
                dist[k] = 0u;
                seedIdx[k] = sId;
                queue.push_back(k);
            }
        }
    }

    if(queue.empty())
        return false;

    auto isPassable = [&](MapPoint pt, unsigned k) -> bool {
        if(!pt.isValid() || !aii.isOwnTerritory(pt))
            return false;
        if(islandFlagKeys.find(k) != islandFlagKeys.end())
            return true;
        return gwb.isRoadAvailable(false, pt);
    };

    unsigned reachedIslandKey = NO_PARENT;
    for(size_t head = 0u; head < queue.size(); ++head)
    {
        const unsigned curKey = queue[head];
        const unsigned curDist = dist[curKey];
        if(curDist >= MAX_CORRIDOR_DEPTH)
            continue;

        const MapPoint curPos = decode(curKey);
        const unsigned curSeed = seedIdx[curKey];
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint nb = gwb.getNeighbour(curPos, dir);
            if(!nb.isValid())
                continue;
            const unsigned nbKey = encode(nb);
            if(dist[nbKey] != DIST_INF)
                continue;
            if(!isPassable(nb, nbKey))
                continue;

            dist[nbKey] = static_cast<uint16_t>(curDist + 1u);
            parent[nbKey] = curKey;
            seedIdx[nbKey] = curSeed;

            if(islandFlagKeys.find(nbKey) != islandFlagKeys.end())
            {
                reachedIslandKey = nbKey;
                break;
            }
            queue.push_back(nbKey);
        }
        if(reachedIslandKey != NO_PARENT)
            break;
    }

    if(reachedIslandKey == NO_PARENT)
        return false;

    const unsigned chosenSeedId = seedIdx[reachedIslandKey];
    if(chosenSeedId == NO_PARENT || chosenSeedId >= seeds.size())
        return false;

    const CorridorSeed targetSeed = seeds[chosenSeedId];
    if(targetSeed.needsSplitFlag)
    {
        if(aii.SetFlag(targetSeed.pos))
        {
            relayFlagProtectedUntilGF_[encode(targetSeed.pos)] = currentGF + 600u;
            nextConnectGF_ = currentGF + 1u;
            return true;
        }
        return false;
    }

    // Korridorpfad von der abgeschnittenen Fahne bis zur Hauptnetz-Fahne rekonstruieren
    std::vector<MapPoint> corrPath;
    for(unsigned cur = reachedIslandKey; cur != NO_PARENT; cur = parent[cur])
        corrPath.push_back(decode(cur));

    if(corrPath.size() < 2u)
        return false;

    auto buildRouteFromCorrPath = [&](size_t fromIdx, size_t toIdx) -> std::vector<Direction> {
        std::vector<Direction> result;
        if(fromIdx >= toIdx || toIdx >= corrPath.size())
            return result;
        result.reserve(toIdx - fromIdx);
        for(size_t i = fromIdx; i < toIdx; ++i)
        {
            const MapPoint a = corrPath[i];
            const MapPoint b = corrPath[i + 1u];
            bool foundDir = false;
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                if(gwb.getNeighbour(a, dir) == b)
                {
                    result.push_back(dir);
                    foundDir = true;
                    break;
                }
            }
            if(!foundDir)
            {
                result.clear();
                return result;
            }
        }
        return result;
    };

    const MapPoint reachedIslandPos = corrPath.front();
    const unsigned pathSteps = static_cast<unsigned>(corrPath.size() - 1u);
    const unsigned directLimit = std::min(95u, maxDirectRoadLen);
    if(pathSteps <= directLimit)
    {
        std::vector<Direction> route;
        unsigned rawLen = 0u;
        if(!aii.findFreePathForNewRoad(reachedIslandPos, targetSeed.pos, &route, &rawLen, directLimit) || route.empty())
            route = buildRouteFromCorrPath(0u, corrPath.size() - 1u);
        if(!route.empty())
            return aii.BuildRoad(reachedIslandPos, false, route);
    }

    // Langer Umweg oder findFreePathForNewRoad gescheitert: Relay-Fahne auf dem Korridor setzen (Etappen-Bruecke)
    const size_t idealIdx = std::min<size_t>(50u, corrPath.size() / 2u);
    MapPoint relayPos = MapPoint::invalid();
    size_t relayIdx = 0u;
    for(int delta = 0; delta <= 20; ++delta)
    {
        const int candidates[2] = {static_cast<int>(idealIdx) + delta, static_cast<int>(idealIdx) - delta};
        const int count = (delta == 0) ? 1 : 2;
        for(int ci = 0; ci < count; ++ci)
        {
            const int idx = candidates[ci];
            if(idx <= 0 || idx >= static_cast<int>(corrPath.size()) - 1)
                continue;
            const MapPoint cand = corrPath[static_cast<size_t>(idx)];
            if(aii.isOwnTerritory(cand) && gwb.isRoadAvailable(false, cand)
               && aii.getBuildingQuality(cand) != BuildingQuality::Nothing && !hasAdjacentFlag(cand))
            {
                relayPos = cand;
                relayIdx = static_cast<size_t>(idx);
                break;
            }
        }
        if(relayPos.isValid())
            break;
    }

    if(!relayPos.isValid())
        return false;

    // Keine doppelten Relay-Fahnen nebeneinander spammen, solange eine nahe Relay-Fahne noch angebunden wird
    for(const auto& entry : relayFlagProtectedUntilGF_)
    {
        if(currentGF >= entry.second)
            continue;
        const unsigned rKey = entry.first;
        if(islandFlagKeys.find(rKey) != islandFlagKeys.end() || dist[rKey] == 0u)
            continue;
        const MapPoint rPos = decode(rKey);
        if(rPos.isValid() && gwb.calcDistance(rPos, relayPos) <= 20u)
            return false;
    }

    if(aii.SetFlag(relayPos))
    {
        relayFlagProtectedUntilGF_[encode(relayPos)] = currentGF + 600u;
        nextConnectGF_ = currentGF + 1u;
        std::vector<Direction> subRoute;
        unsigned rawLen = 0u;
        const unsigned relayMaxLen = std::min(95u, static_cast<unsigned>(relayIdx) + 12u);
        if(!aii.findFreePathForNewRoad(reachedIslandPos, relayPos, &subRoute, &rawLen, relayMaxLen)
           || subRoute.empty())
            subRoute = buildRouteFromCorrPath(0u, relayIdx);
        if(!subRoute.empty())
            aii.BuildRoad(reachedIslandPos, false, subRoute);
        return true;
    }
    return false;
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

    auto tryBridgeFlagComponent = [&](const noFlag* flag, unsigned maxLen,
                                      bool allowCorridorFallback = false) -> bool {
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
        const bool bridged = connectFlagComponentToNetwork(islandFlags, mainFlags, maxLen, false);

        if(bridged)
        {
            for(const noFlag* iFlag : islandFlags)
            {
                if(iFlag && mainFlagKeys.insert(encode(iFlag->getPos())).second)
                    mainFlags.push_back(iFlag);
            }
            return true;
        }

        if(allowCorridorFallback)
            bridgeComponentViaOwnCorridor(islandFlags, mainFlags, maxLen, currentGF);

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

    // 1. Abgetrennte Zwischenlager wieder an das HQ-Hauptnetz anbinden (inkl. Korridor-Umweg & Relay-Fahnen)
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;
        const MapPoint flagPos = gwb.getNeighbour(wh->getPos(), Direction::SouthEast);
        if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
            continue;
        const unsigned flagKey = encode(flagPos);
        if(mainFlagKeys.find(flagKey) != mainFlagKeys.end())
            continue;

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            if(reconnectAttempts < maxReconnectAttemptsPerTick)
            {
                aii.SetFlag(flagPos);
                ++reconnectAttempts;
            }
            continue;
        }

        const noFlag* whFlag = wh->getFlag();
        if(!whFlag)
        {
            const noBase* flagObj = gwb.getNO(flagPos);
            if(flagObj && flagObj->getGOT() == GO_Type::Flag)
                whFlag = static_cast<const noFlag*>(flagObj);
        }
        if(whFlag)
            tryBridgeFlagComponent(whFlag, 95u, true);
    }

    // 1a. Aktive Relay-/Split-Fahnen aus laufenden Korridor-Bruecken weiter ans Hauptnetz anbinden
    for(auto rIt = relayFlagProtectedUntilGF_.begin(); rIt != relayFlagProtectedUntilGF_.end();)
    {
        if(currentGF >= rIt->second)
        {
            rIt = relayFlagProtectedUntilGF_.erase(rIt);
            continue;
        }
        const unsigned rKey = rIt->first;
        ++rIt;
        if(reconnectAttempts >= maxReconnectAttemptsPerTick || mainFlagKeys.find(rKey) != mainFlagKeys.end())
            continue;
        const MapPoint rPos(static_cast<MapCoord>(rKey % width), static_cast<MapCoord>(rKey / width));
        if(!rPos.isValid() || !aii.isOwnTerritory(rPos))
            continue;
        const noBase* flagObj = gwb.getNO(rPos);
        if(flagObj && flagObj->getGOT() == GO_Type::Flag)
            tryBridgeFlagComponent(static_cast<const noFlag*>(flagObj), 95u, true);
    }

    // 1b. Hoechste Verbindungs-Prioritaet fuer abgetrennte fertige Saegewerke und Saegewerk-Baustellen
    bool hasConnectedFinishedSawmill = false;
    for(const nobUsual* sm : aii.getBuildings(BuildingType::Sawmill))
    {
        if(!sm)
            continue;
        const MapPoint smPos = sm->getPos();
        const MapPoint flagPos = gwb.getNeighbour(smPos, Direction::SouthEast);
        if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
            continue;

        const unsigned flagKey = encode(flagPos);
        if(mainFlagKeys.find(flagKey) != mainFlagKeys.end())
        {
            hasConnectedFinishedSawmill = true;
            continue;
        }

        if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        {
            if(reconnectAttempts < maxReconnectAttemptsPerTick)
            {
                aii.SetFlag(flagPos);
                ++reconnectAttempts;
            }
            pauseNearbyForesters(smPos);
            continue;
        }

        const noBase* flagObj = gwb.getNO(flagPos);
        const noFlag* smFlag =
          (flagObj && flagObj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(flagObj) : nullptr;
        if(smFlag && reconnectAttempts < maxReconnectAttemptsPerTick)
        {
            bool connected = false;
            if(countFlagRoadConnections(smFlag) == 0u)
            {
                ++reconnectAttempts;
                connected = connectBuildingToRoadNetwork(smPos, true);
            } else
            {
                connected = tryBridgeFlagComponent(smFlag, 65u, true);
            }

            if(connected)
            {
                if(mainFlagKeys.insert(flagKey).second)
                    mainFlags.push_back(smFlag);
                hasConnectedFinishedSawmill = true;
                continue;
            }
        }
        pauseNearbyForesters(smPos);
    }

    // 2. Unverbundene Baustellen pruefen (Saegewerk-Baustellen zuerst, danach Ausbildungsburg/Muenzpraegerei/Goldmine),
    //    ggf. nahe Foerster pausieren
    std::vector<const noBuildingSite*> orderedSites;
    orderedSites.reserve(aii.getBuildingSites().size());
    auto isCriticalGoldOrTrainingSite = [&](const noBuildingSite* site) -> bool {
        if(!site)
            return false;
        const BuildingType bt = site->getBuildingType();
        if(bt == BuildingType::Fortress || bt == BuildingType::Mint || bt == BuildingType::GoldMine)
            return true;
        return bt == BuildingType::Watchtower && isTrainingFortressPos(site->getPos());
    };
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Sawmill)
            orderedSites.push_back(site);
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() != BuildingType::Sawmill && isCriticalGoldOrTrainingSite(site))
            orderedSites.push_back(site);
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && site->getBuildingType() != BuildingType::Sawmill && !isCriticalGoldOrTrainingSite(site))
            orderedSites.push_back(site);
    }

    for(const noBuildingSite* site : orderedSites)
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

        if(siteFlag && reconnectAttempts < maxReconnectAttemptsPerTick)
        {
            bool connected = false;
            if(countFlagRoadConnections(siteFlag) == 0u)
            {
                ++reconnectAttempts;
                connected = connectBuildingToRoadNetwork(sitePos, true);
            } else
            {
                connected = tryBridgeFlagComponent(siteFlag, 40u);
            }

            if(connected)
            {
                if(mainFlagKeys.insert(flagKey).second)
                    mainFlags.push_back(siteFlag);
                activeUnconnectedSites.erase(siteKey);
                unconnectedSiteFirstSeenGF_.erase(siteKey);
                roadSplitAttempted_.erase(siteKey);
                continue;
            }
        }

        // Verbindung blockiert (oft frisch gepflanzte Baeume) -> Foerster in der Naehe deaktivieren, bis gebaut wird
        pauseNearbyForesters(sitePos);

        const unsigned maxUnconnectedDuration =
          (site->getBuildingType() == BuildingType::Sawmill && !hasConnectedFinishedSawmill) ? 300u : 1200u;
        if(unconnectedDuration >= maxUnconnectedDuration)
        {
            aii.DestroyBuilding(sitePos);
            if(siteFlag && countFlagRoutes(siteFlag) <= 1)
                aii.DestroyFlag(siteFlag);

            unconnectedSiteFirstSeenGF_.erase(siteKey);
            activeUnconnectedSites.erase(siteKey);
            trackedActiveMines_.erase(siteKey);
            blockedSiteCooldown_[siteKey] = currentGF;
        }
    }

    // 3. Abgetrennte Militaergebaeude (insb. frisch eroberte Gebiete) wieder mit dem HQ-Netz verbinden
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
            tryBridgeFlagComponent(milFlag, 65u, true);
    }

    // 4. Abgetrennte Wirtschaftsgebaeude (z.B. nach feindlicher Gebaeudeeinnahme) ueber Umgehungswege neu anbinden
    for(const BuildingType bt : USUAL_BUILDING_TYPES)
    {
        if(reconnectAttempts >= maxReconnectAttemptsPerTick)
            break;

        const bool isWoodOrCritical = (bt == BuildingType::Woodcutter || bt == BuildingType::Sawmill);
        const unsigned maxLen = isWoodOrCritical ? 65u : 45u;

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
                tryBridgeFlagComponent(bldFlag, maxLen, isWoodOrCritical);
        }
    }

    // 5. Gold-Bauplatz-Freiraeumung: Foerster konsequent pausieren, bis Muenzpraegerei & Ausbildungsburg stehen
    if(shouldPauseForestersForGoldInfra())
    {
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
            pauseForester(forester);
    }

    // 5b. Foerster in der Naehe aktiver Rodungs-Holzfaeller oder bewaldeter Berge pausieren
    if(!clearingWoodcutterSpots_.empty() || !getForestedMountainPoints().empty())
    {
        const std::vector<MapPoint>& forestedMountains = getForestedMountainPoints();
        for(const nobUsual* forester : aii.getBuildings(BuildingType::Forester))
        {
            if(!forester)
                continue;
            const MapPoint fPos = forester->getPos();
            bool shouldPause = false;
            for(const unsigned wcKey : clearingWoodcutterSpots_)
            {
                const MapPoint wcPos(static_cast<MapCoord>(wcKey % width), static_cast<MapCoord>(wcKey / width));
                if(wcPos.isValid() && gwb.calcDistance(fPos, wcPos) <= 8u)
                {
                    shouldPause = true;
                    break;
                }
            }
            if(!shouldPause)
            {
                for(const MapPoint mPt : forestedMountains)
                {
                    if(mPt.isValid() && gwb.calcDistance(fPos, mPt) <= 7u)
                    {
                        shouldPause = true;
                        break;
                    }
                }
            }
            if(shouldPause)
                pauseForester(forester);
        }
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
        {
            roadSplitAttempted_.erase(it->first);
            it = unconnectedSiteFirstSeenGF_.erase(it);
        } else
        {
            ++it;
        }
    }

    for(auto it = blockedSiteCooldown_.begin(); it != blockedSiteCooldown_.end();)
    {
        if((currentGF - it->second) >= BLOCKED_SITE_COOLDOWN_GF)
            it = blockedSiteCooldown_.erase(it);
        else
            ++it;
    }

    bool clearedUnreach = false;
    for(auto it = tempUnreachableCooldown_.begin(); it != tempUnreachableCooldown_.end();)
    {
        if((currentGF - it->second) >= TEMP_UNREACHABLE_COOLDOWN_GF)
        {
            it = tempUnreachableCooldown_.erase(it);
            clearedUnreach = true;
        } else
        {
            ++it;
        }
    }
    if(clearedUnreach)
    {
        reservedTrainingCastleSpotsValid_ = false;
        mainRoadSplitPointsValid_ = false;
        validSiteMemo_.clear();
    }

    for(auto it = congestionBypassCooldown_.begin(); it != congestionBypassCooldown_.end();)
    {
        if((currentGF - it->second) >= CONGESTION_BYPASS_COOLDOWN_GF)
            it = congestionBypassCooldown_.erase(it);
        else
            ++it;
    }
}

void SmartFairAI::optimizeHqRoadNetwork()
{
    const nobHQ* hq = aii.getHeadquarter();
    if(!hq)
        return;
    const noFlag* hqFlag = hq->getFlag();
    if(!hqFlag)
        return;

    const MapPoint hqFlagPos = hqFlag->getPos();
    const std::vector<const noFlag*>& mainFlags = collectMainNetworkFlags();
    if(mainFlags.size() < 2u)
        return;

    // Sternfoermige Ausgaenge direkt am Hauptquartier ueber moeglichst kurze, gerade Direktwege ausbauen
    const unsigned hqRoadCount = countFlagRoadConnections(hqFlag);
    if(hqRoadCount < HQ_STAR_TARGET_ROUTES)
    {
        struct StarTarget
        {
            unsigned dist;
            const noFlag* flag;
        };

        std::vector<StarTarget> starTargets;
        for(const noFlag* flag : mainFlags)
        {
            if(!flag || flag == hqFlag || areFlagsDirectlyConnected(hqFlag, flag))
                continue;
            const unsigned dist = gwb.calcDistance(hqFlagPos, flag->getPos());
            if(dist >= 2u && dist <= HQ_STAR_ROAD_RADIUS)
                starTargets.push_back({dist, flag});
        }

        if(!starTargets.empty())
        {
            const size_t checkLimit = std::min<size_t>(starTargets.size(), 24u);
            std::partial_sort(starTargets.begin(), starTargets.begin() + static_cast<std::ptrdiff_t>(checkLimit),
                              starTargets.end(),
                              [](const StarTarget& a, const StarTarget& b) { return a.dist < b.dist; });

            double bestScore = -1e9;
            std::vector<Direction> bestRoute;

            for(size_t i = 0u; i < checkLimit; ++i)
            {
                const noFlag* target = starTargets[i].flag;
                const MapPoint targetPos = target->getPos();
                const unsigned approxDist = starTargets[i].dist;

                std::vector<Direction> route;
                unsigned rawLength = 0u;
                if(!aii.findFreePathForNewRoad(hqFlagPos, targetPos, &route, &rawLength,
                                               std::min(12u, approxDist + 2u)))
                {
                    continue;
                }

                const unsigned stepLen = static_cast<unsigned>(route.size());
                // Nur kurze, moeglichst gerade Stern-Strahlen bauen (keine verwundenen Umwege)
                if(stepLen == 0u || stepLen > 12u || stepLen > approxDist + 2u)
                    continue;

                // Zwingend einen noch freien Strassenausgang der HQ-Fahne nutzen
                const Direction firstDir = route.front();
                if(firstDir == Direction::NorthWest || hqFlag->getRoute(firstDir) != nullptr)
                    continue;

                if(!isRoadPathSafeForFarms(hqFlagPos, targetPos, route))
                    continue;

                const unsigned hops = getRoadHopsBetweenFlags(hqFlag, target, 6u);
                if(hops < 2u)
                    continue;

                const unsigned castleCrossings = countCastleSpotsOnRoad(gwb, aii, hqFlagPos, targetPos, route);

                double score = 70.0 + static_cast<double>(hops) * 10.0 - static_cast<double>(stepLen) * 7.5
                               - static_cast<double>(castleCrossings) * 6.0;
                if(countFlagRoadConnections(target) < 2u)
                    score += 12.0;

                if(score > bestScore)
                {
                    bestScore = score;
                    bestRoute = std::move(route);
                }
            }

            if(!bestRoute.empty() && bestScore > 0.0)
            {
                if(aii.BuildRoad(hqFlagPos, false, bestRoute))
                    return; // Maximal 1 neue Strasse pro Tick fuer kollisionsfreien Ausbau
            }
        }
    }
}

void SmartFairAI::relieveCongestedRoadSegments()
{
    const unsigned width = gwb.getWidth();

    auto getFlagAt = [&](MapPoint p) -> const noFlag* {
        if(!p.isValid() || !aii.isOwnTerritory(p))
            return nullptr;
        const noBase* obj = gwb.getNO(p);
        return (obj && obj->getGOT() == GO_Type::Flag) ? static_cast<const noFlag*>(obj) : nullptr;
    };

    // 1. Laufenden 2-Schritt-Bypass zuerst abschliessen (Teilabschnitt 2: midFlag -> flagB)
    if(pendingBypass_.has_value())
    {
        const PendingCongestionBypass bp = *pendingBypass_;
        const uint64_t edgeKey = makeFlagEdgeKey(bp.flagA, bp.flagB, width);
        const noFlag* midFlag = getFlagAt(bp.midFlag);
        const noFlag* flagB = getFlagAt(bp.flagB);

        if(midFlag && flagB && !areFlagsDirectlyConnected(midFlag, flagB))
        {
            std::vector<Direction> routeB;
            unsigned lenB = 0u;
            if(aii.findFreePathForNewRoad(bp.midFlag, bp.flagB, &routeB, &lenB, CONGESTION_BYPASS_MAX_LEG_LEN + 1u)
               && !routeB.empty() && lenB <= CONGESTION_BYPASS_MAX_LEG_LEN + 1u
               && !routePassesThrough(bp.midFlag, routeB, bp.flagA))
            {
                aii.BuildRoad(bp.midFlag, false, routeB);
            }
            congestionBypassCooldown_[edgeKey] = currentGF_;
            congestedEdgeTicks_.erase(edgeKey);
            pendingBypass_.reset();
            return;
        }

        if((midFlag && flagB && areFlagsDirectlyConnected(midFlag, flagB))
           || currentGF_ >= bp.createdGF + 120u || !flagB)
        {
            congestionBypassCooldown_[edgeKey] = currentGF_;
            congestedEdgeTicks_.erase(edgeKey);
            pendingBypass_.reset();
        } else
        {
            return; // Auf Materialisierung der Zwischenfahne im naechsten NWF-Tick warten
        }
    }

    const std::vector<const noFlag*>& allFlags = collectMainNetworkFlags();
    if(allFlags.size() < 2u)
        return;

    struct CongestedEdge
    {
        unsigned severity;
        const noFlag* flagA;
        const noFlag* flagB;
        const RoadSegment* seg;
        uint64_t edgeKey;
    };

    std::vector<CongestedEdge> congestedEdges;
    std::unordered_set<uint64_t> activeCongestedKeys;
    std::unordered_set<const RoadSegment*> visitedSegs;

    for(const noFlag* flag : allFlags)
    {
        if(!flag)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = flag->getRoute(dir);
            if(!isRoadToFlag(seg) || seg->getF1() != flag || !visitedSegs.insert(seg).second)
                continue;

            const noFlag* flagA = static_cast<const noFlag*>(seg->getF1());
            const noFlag* flagB = static_cast<const noFlag*>(seg->getF2());
            if(!flagA || !flagB || flagA == flagB)
                continue;

            const MapPoint posA = flagA->getPos();
            const MapPoint posB = flagB->getPos();
            const uint64_t edgeKey = makeFlagEdgeKey(posA, posB, width);

            const auto cdIt = congestionBypassCooldown_.find(edgeKey);
            if(cdIt != congestionBypassCooldown_.end() && (currentGF_ - cdIt->second) < CONGESTION_BYPASS_COOLDOWN_GF)
                continue;

            // Nur eingreifen, wenn zwischen den beiden Fahnen noch kein kurzer Parallelweg existiert
            if(hasAlternativePathBetweenFlags(flagA, flagB, seg, 3u))
                continue;

            const unsigned waresA = getFlagWareCount(flagA);
            const unsigned waresB = getFlagWareCount(flagB);
            const unsigned maxWares = std::max(waresA, waresB);
            const unsigned sumWares = waresA + waresB;

            const bool isCongested =
              (maxWares >= CONGESTION_FLAG_WARE_THRESHOLD && sumWares >= CONGESTION_PAIR_WARE_SUM)
              || (waresA >= 4u && waresB >= 4u);

            if(!isCongested)
                continue;

            activeCongestedKeys.insert(edgeKey);
            const unsigned ticks = ++congestedEdgeTicks_[edgeKey];
            if(ticks >= CONGESTION_REQUIRED_TICKS || maxWares >= CONGESTION_CRITICAL_WARES)
            {
                const unsigned severity = sumWares * 10u + maxWares * 5u + ticks * 2u;
                congestedEdges.push_back({severity, flagA, flagB, seg, edgeKey});
            }
        }
    }

    // Abgeklungene Staus aus dem Zaehler entfernen
    for(auto it = congestedEdgeTicks_.begin(); it != congestedEdgeTicks_.end();)
    {
        if(activeCongestedKeys.find(it->first) == activeCongestedKeys.end())
            it = congestedEdgeTicks_.erase(it);
        else
            ++it;
    }

    if(congestedEdges.empty())
        return;

    std::sort(congestedEdges.begin(), congestedEdges.end(),
              [](const CongestedEdge& a, const CongestedEdge& b) { return a.severity > b.severity; });

    auto bqPenalty = [](BuildingQuality bq) -> double {
        switch(bq)
        {
            case BuildingQuality::Flag: return 0.0;
            case BuildingQuality::Hut: return 2.0;
            case BuildingQuality::House: return 5.0;
            case BuildingQuality::Mine: return 8.0;
            case BuildingQuality::Castle: return 14.0;
            case BuildingQuality::Harbor: return 18.0;
            default: return 30.0;
        }
    };

    // Maximal eine gestaute Verbindung pro Tick mit einem zweiten Parallelweg entlasten
    const size_t maxEdgesToTry = std::min<size_t>(congestedEdges.size(), 3u);
    for(size_t eIdx = 0u; eIdx < maxEdgesToTry; ++eIdx)
    {
        const CongestedEdge& edge = congestedEdges[eIdx];
        const noFlag* flagA = edge.flagA;
        const noFlag* flagB = edge.flagB;
        const MapPoint posA = flagA->getPos();
        const MapPoint posB = flagB->getPos();
        const unsigned maxTotalLen = std::min(12u, edge.seg->getLength() + 6u);

        // A) Zuerst pruefen, ob eine bestehende Nachbarfahne mit nur 1 fehlender Strasse den Parallelweg schliesst
        double bestSingleScore = -1e9;
        MapPoint bestSingleStart = MapPoint::invalid();
        std::vector<Direction> bestSingleRoute;

        for(const noFlag* mid : allFlags)
        {
            if(!mid || mid == flagA || mid == flagB)
                continue;

            const MapPoint midPos = mid->getPos();
            const unsigned dA = gwb.calcDistance(posA, midPos);
            const unsigned dB = gwb.calcDistance(posB, midPos);
            if(dA > CONGESTION_BYPASS_MAX_LEG_LEN || dB > CONGESTION_BYPASS_MAX_LEG_LEN)
                continue;

            const bool connA = areFlagsDirectlyConnected(flagA, mid);
            const bool connB = areFlagsDirectlyConnected(flagB, mid);
            if(connA == connB)
                continue;

            const MapPoint fromPos = connA ? midPos : posA;
            const MapPoint toPos = connA ? posB : midPos;
            const MapPoint otherPos = connA ? posA : posB;

            std::vector<Direction> route;
            unsigned len = 0u;
            if(!aii.findFreePathForNewRoad(fromPos, toPos, &route, &len, CONGESTION_BYPASS_MAX_LEG_LEN))
                continue;
            if(route.empty() || len > CONGESTION_BYPASS_MAX_LEG_LEN)
                continue;
            if(routePassesThrough(fromPos, route, otherPos))
                continue;
            if(!isRoadPathSafeForFarms(fromPos, toPos, route))
                continue;

            const unsigned castleCrossings = countCastleSpotsOnRoad(gwb, aii, fromPos, toPos, route);
            const double score =
              50.0 - static_cast<double>(len) * 5.0 - static_cast<double>(castleCrossings) * 8.0;
            if(score > bestSingleScore)
            {
                bestSingleScore = score;
                bestSingleStart = fromPos;
                bestSingleRoute = std::move(route);
            }
        }

        if(bestSingleStart.isValid() && !bestSingleRoute.empty())
        {
            if(aii.BuildRoad(bestSingleStart, false, bestSingleRoute))
            {
                congestionBypassCooldown_[edge.edgeKey] = currentGF_;
                congestedEdgeTicks_.erase(edge.edgeKey);
                return;
            }
        }

        // B) Parallelweg ueber eine eigene Zwischenfahne anlegen (flagA -> midPos -> flagB),
        //    da Siedler 2 / RTTR keine zwei direkten Strassen zwischen denselben 2 Fahnen erlaubt
        std::unordered_set<unsigned> seenCandidates;
        double bestBypassScore = -1e9;
        MapPoint bestMidPos = MapPoint::invalid();
        std::vector<Direction> bestRouteA;

        auto evaluateMidCandidate = [&](MapPoint cand) {
            if(!cand.isValid() || cand == posA || cand == posB || !aii.isOwnTerritory(cand))
                return;
            const unsigned key = static_cast<unsigned>(cand.y) * width + cand.x;
            if(!seenCandidates.insert(key).second)
                return;

            const unsigned dA = gwb.calcDistance(posA, cand);
            const unsigned dB = gwb.calcDistance(posB, cand);
            if(dA < 2u || dB < 2u || dA > CONGESTION_BYPASS_MAX_LEG_LEN || dB > CONGESTION_BYPASS_MAX_LEG_LEN)
                return;
            if(dA + dB > maxTotalLen)
                return;

            const bool alreadyFlag = aii.isObjectTypeOnNode(cand, NodalObjectType::Flag);
            if(!alreadyFlag)
            {
                if(!aii.isObjectTypeOnNode(cand, NodalObjectType::Nothing))
                    return;
                if(aii.getBuildingQuality(cand) == BuildingQuality::Nothing)
                    return;
                if(hasAdjacentFlag(cand) || isNearAnyFarm(cand, 2))
                    return;
            }

            std::vector<Direction> routeA;
            unsigned lenA = 0u;
            if(!aii.findFreePathForNewRoad(posA, cand, &routeA, &lenA, CONGESTION_BYPASS_MAX_LEG_LEN) || routeA.empty()
               || lenA > CONGESTION_BYPASS_MAX_LEG_LEN)
            {
                return;
            }
            if(flagA->getRoute(routeA.front()) != nullptr || routePassesThrough(posA, routeA, posB))
                return;
            if(!isRoadPathSafeForFarms(posA, cand, routeA))
                return;

            std::vector<Direction> routeB;
            unsigned lenB = 0u;
            if(!aii.findFreePathForNewRoad(posB, cand, &routeB, &lenB, CONGESTION_BYPASS_MAX_LEG_LEN) || routeB.empty()
               || lenB > CONGESTION_BYPASS_MAX_LEG_LEN)
            {
                return;
            }
            if(lenA + lenB > maxTotalLen)
                return;
            if(flagB->getRoute(routeB.front()) != nullptr || routePassesThrough(posB, routeB, posA))
                return;
            if(!isRoadPathSafeForFarms(posB, cand, routeB))
                return;
            if(routesShareIntermediateTile(gwb, posA, routeA, posB, routeB, cand))
                return;

            const unsigned castleCrossings = countCastleSpotsOnRoad(gwb, aii, posA, cand, routeA)
                                             + countCastleSpotsOnRoad(gwb, aii, posB, cand, routeB);
            const double spotPen = alreadyFlag ? 0.0 : bqPenalty(aii.getBuildingQuality(cand));
            const double score = 80.0 - static_cast<double>(lenA + lenB) * 4.5 - spotPen
                                 - static_cast<double>(castleCrossings) * 8.0;
            if(score > bestBypassScore)
            {
                bestBypassScore = score;
                bestMidPos = cand;
                bestRouteA = std::move(routeA);
            }
        };

        gwb.forEachPointInRadius(posA, 5, [&](const MapPoint cand, unsigned) { evaluateMidCandidate(cand); });
        gwb.forEachPointInRadius(posB, 5, [&](const MapPoint cand, unsigned) { evaluateMidCandidate(cand); });

        if(bestMidPos.isValid() && !bestRouteA.empty())
        {
            const bool flagReady = aii.isObjectTypeOnNode(bestMidPos, NodalObjectType::Flag) || aii.SetFlag(bestMidPos);
            if(flagReady && aii.BuildRoad(posA, false, bestRouteA))
            {
                pendingBypass_ = PendingCongestionBypass{posA, posB, bestMidPos, currentGF_};
                return; // Schritt 1 gebaut; Schritt 2 schliesst den Parallelweg im naechsten Tick
            }
        }

        // Kein geeigneter Parallelweg moeglich (z.B. Engpass/Fels) -> Cooldown setzen
        congestionBypassCooldown_[edge.edgeKey] = currentGF_;
        congestedEdgeTicks_.erase(edge.edgeKey);
    }
}

void SmartFairAI::optimizeRoadFlags()
{
    optimizeHqRoadNetwork();
    relieveCongestedRoadSegments();

    std::unordered_set<const RoadSegment*> visitedSegments;

    unsigned flagsPlacedThisTick = 0u;
    constexpr unsigned maxFlagsPerTick = 6u;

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
            if(length < 4u)
                continue;

            // Alle Zwischenpunkte der Strasse sammeln und moeglichst mittig splitten
            // (so hat jede Strasse alle 2-3 Felder eine Fahne -> schnelle Traeger & kurze Andockwege)
            std::vector<MapPoint> segTiles;
            segTiles.reserve(length);
            MapPoint curPos = flag->getPos();
            for(unsigned step = 0u; step + 1u < length; ++step)
            {
                curPos = gwb.getNeighbour(curPos, seg->getRoute(step));
                if(!curPos.isValid())
                    break;
                segTiles.push_back(curPos);
            }
            if(segTiles.size() < 3u)
                continue;

            const unsigned midIdx = static_cast<unsigned>(segTiles.size() / 2u);
            const std::array<unsigned, 3> tryOrder = {
              midIdx,
              (midIdx > 1u) ? (midIdx - 1u) : midIdx,
              (midIdx + 2u < segTiles.size()) ? (midIdx + 1u) : midIdx,
            };

            for(const unsigned idx : tryOrder)
            {
                if(idx == 0u || idx + 1u >= segTiles.size())
                    continue;
                if(canSafelyPlaceSplitFlag(segTiles[idx]))
                {
                    if(aii.SetFlag(segTiles[idx]))
                    {
                        ++flagsPlacedThisTick;
                        break;
                    }
                }
            }

            if(flagsPlacedThisTick >= maxFlagsPerTick)
                break;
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

bool SmartFairAI::isRoadPathSafeForReservedTrainingCastle(MapPoint startFlagPos, MapPoint endFlagPos,
                                                          const std::vector<Direction>& route,
                                                          MapPoint ignoredCastlePos) const
{
    const std::vector<MapPoint>& reserved = getReservedTrainingCastleSpots();
    if(reserved.empty())
        return true;

    MapPoint cur = startFlagPos;
    for(const Direction dir : route)
    {
        cur = gwb.getNeighbour(cur, dir);
        if(!cur.isValid())
            return false;
        if(cur == endFlagPos)
            break;

        for(const MapPoint rPos : reserved)
        {
            if(rPos == ignoredCastlePos)
                continue;
            // Laut BQCalculator stuft eine Strasse auf dem Castle-Feld selbst oder seinen W/NW/NE-Anbaufeldern
            // die Bauqualitaet sofort von Castle auf Flag bzw. House herab
            if(cur == rPos || cur == gwb.getNeighbour(rPos, Direction::West)
               || cur == gwb.getNeighbour(rPos, Direction::NorthWest)
               || cur == gwb.getNeighbour(rPos, Direction::NorthEast))
            {
                return false;
            }
        }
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

    // Reservierte Ausbildungsburg-Plaetze nicht durch T-Kreuzungsfahnen auf den blockierenden Nachbarfeldern
    // (W/NW/NE/E/SW oder dem Feld selbst) herabstufen; SE bleibt als regulare Gebaeudefahne zulaessig
    for(const MapPoint rPos : getReservedTrainingCastleSpots())
    {
        if(pos == rPos || pos == gwb.getNeighbour(rPos, Direction::West)
           || pos == gwb.getNeighbour(rPos, Direction::NorthWest)
           || pos == gwb.getNeighbour(rPos, Direction::NorthEast) || pos == gwb.getNeighbour(rPos, Direction::East)
           || pos == gwb.getNeighbour(rPos, Direction::SouthWest))
        {
            return false;
        }
    }

    // Hinweis: Eine Fahne auf pos blockiert NICHT einen Burg-Bauplatz auf NW(pos) -
    // im Gegenteil, ein Gebaeude auf NW(pos) wuerde pos direkt als eigene Fahne mitnutzen.
    return true;
}

std::optional<MapPoint> SmartFairAI::findCloserRoadSplitPoint(MapPoint startFlagPos, unsigned maxDistExclusive) const
{
    if(!startFlagPos.isValid() || maxDistExclusive <= 2u)
        return std::nullopt;

    std::optional<MapPoint> bestSplit;
    unsigned bestDist = maxDistExclusive;

    for(const MapPoint cur : getMainRoadSplitPoints())
    {
        const unsigned d = gwb.calcDistance(startFlagPos, cur);
        if(d >= 2u && d < bestDist)
        {
            bestDist = d;
            bestSplit = cur;
        }
    }

    return bestSplit;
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

    // Generell den global kuerzesten Weg (minimale Feldanzahl) zur naechstmoeglichen Fahne oder Strassen-T-Kreuzung
    // waehlen; Bauernhof-Schonung greift nur noch als Tie-Breaker bei exakt gleicher kuerzester Weglaenge
    const unsigned maxLen = allowFallback ? 36u : 26u;
    const std::optional<RoadPathResult> best =
      findShortestRoadToNetwork(flagPos, maxLen, false, buildingPos, true);

    const unsigned bestLen =
      (best.has_value() && !best->route.empty()) ? static_cast<unsigned>(best->route.size()) : (maxLen + 1u);

    // Falls eine noch ungesplittete Hauptstrasse deutlich naeher vorbeilaueft als die beste bestehende Fahne,
    // einmalig direkt eine T-Kreuzungsfahne auf dieser Strasse setzen und am naechsten NWF-Tick andocken
    const unsigned siteKey = static_cast<unsigned>(buildingPos.y) * gwb.getWidth() + buildingPos.x;
    if((!best.has_value() || !best->needsTargetFlag) && bestLen > 4u
       && roadSplitAttempted_.find(siteKey) == roadSplitAttempted_.end())
    {
        if(const std::optional<MapPoint> splitPt = findCloserRoadSplitPoint(flagPos, bestLen - 2u))
        {
            if(aii.SetFlag(*splitPt))
            {
                roadSplitAttempted_.insert(siteKey);
                nextConnectGF_ = currentGF_ + 1u;
                return false;
            }
        }
    }

    if(!best.has_value() || best->route.empty())
        return false;

    if(best->needsTargetFlag)
        aii.SetFlag(best->targetFlag);

    return aii.BuildRoad(flagPos, false, best->route);
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck,
                                       MapPoint forbiddenPoint, bool allowRoadSplits) const
{
    if(!startFlagPos.isValid() || maxLength == 0u)
        return std::nullopt;

    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    const size_t totalTiles = static_cast<size_t>(width) * height;
    const auto toIdx = [&](MapPoint p) { return static_cast<size_t>(p.y) * width + p.x; };

    if(roadTargetStamp_.size() != totalTiles)
    {
        roadTargetStamp_.assign(totalTiles, 0u);
        roadTargetNeedsFlag_.assign(totalTiles, 0u);
        roadTargetEpoch_ = 0u;
    }
    if(++roadTargetEpoch_ == 0u)
    {
        std::fill(roadTargetStamp_.begin(), roadTargetStamp_.end(), 0u);
        roadTargetEpoch_ = 1u;
    }
    const uint32_t targetEpoch = roadTargetEpoch_;

    unsigned targetCount = 0u;
    for(const noFlag* netFlag : collectMainNetworkFlags())
    {
        if(!netFlag)
            continue;

        const MapPoint targetPos = netFlag->getPos();
        if(!targetPos.isValid() || targetPos == startFlagPos || targetPos == forbiddenPoint)
            continue;

        const unsigned approxDist = gwb.calcDistance(startFlagPos, targetPos);
        if(approxDist == 0u || approxDist > maxLength)
            continue;

        const size_t k = toIdx(targetPos);
        if(roadTargetStamp_[k] != targetEpoch)
        {
            roadTargetStamp_[k] = targetEpoch;
            roadTargetNeedsFlag_[k] = 0u;
            ++targetCount;
        }
    }

    // Optional auch gueltige T-Kreuzungspunkte auf noch ungesplitteten Hauptstrassen als Ziel aufnehmen
    if(allowRoadSplits)
    {
        for(const MapPoint cur : getMainRoadSplitPoints())
        {
            if(!cur.isValid() || cur == startFlagPos || cur == forbiddenPoint)
                continue;

            const unsigned approxDist = gwb.calcDistance(startFlagPos, cur);
            if(approxDist < 2u || approxDist > maxLength)
                continue;

            const size_t k = toIdx(cur);
            if(roadTargetStamp_[k] != targetEpoch)
            {
                roadTargetStamp_[k] = targetEpoch;
                roadTargetNeedsFlag_[k] = 1u;
                ++targetCount;
            }
        }
    }

    if(targetCount == 0u)
        return std::nullopt;

    // Stufe 1: Eine begrenzte Multi-Target-BFS ueber bebaubares eigenes Land als exakter Erreichbarkeitsfilter
    // und Distanz-Untergrenze (ohne forbiddenPoint)
    if(roadBfsStamp_.size() != totalTiles)
    {
        roadBfsStamp_.assign(totalTiles, 0u);
        roadBfsDist_.assign(totalTiles, 0u);
        roadBfsEpoch_ = 0u;
    }
    if(++roadBfsEpoch_ == 0u)
    {
        std::fill(roadBfsStamp_.begin(), roadBfsStamp_.end(), 0u);
        roadBfsEpoch_ = 1u;
    }
    const uint32_t bfsEpoch = roadBfsEpoch_;

    struct ReachedTarget
    {
        unsigned minSteps;
        MapPoint pos;
        bool needsFlag;
    };

    std::vector<ReachedTarget> reachedTargets;
    reachedTargets.reserve(std::min<unsigned>(targetCount, 64u));

    roadBfsQueue_.clear();
    const size_t startIdx = toIdx(startFlagPos);
    roadBfsStamp_[startIdx] = bfsEpoch;
    roadBfsDist_[startIdx] = 0u;
    roadBfsQueue_.push_back(startFlagPos);

    for(size_t head = 0u; head < roadBfsQueue_.size(); ++head)
    {
        const MapPoint cur = roadBfsQueue_[head];
        const unsigned curDist = roadBfsDist_[toIdx(cur)];
        if(curDist >= maxLength)
            continue;

        const unsigned nextDist = curDist + 1u;
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint nb = gwb.getNeighbour(cur, dir);
            if(!nb.isValid() || nb == forbiddenPoint)
                continue;
            const size_t nbIdx = toIdx(nb);

            if(roadTargetStamp_[nbIdx] == targetEpoch)
            {
                reachedTargets.push_back({nextDist, nb, roadTargetNeedsFlag_[nbIdx] != 0u});
                roadTargetStamp_[nbIdx] = 0u;
            }

            if(roadBfsStamp_[nbIdx] != bfsEpoch && aii.isOwnTerritory(nb) && gwb.isRoadAvailable(false, nb))
            {
                roadBfsStamp_[nbIdx] = bfsEpoch;
                roadBfsDist_[nbIdx] = static_cast<uint16_t>(nextDist);
                roadBfsQueue_.push_back(nb);
            }
        }
    }

    if(reachedTargets.empty())
        return std::nullopt;

    std::sort(reachedTargets.begin(), reachedTargets.end(), [](const ReachedTarget& a, const ReachedTarget& b) {
        if(a.minSteps != b.minSteps)
            return a.minSteps < b.minSteps;
        return a.needsFlag < b.needsFlag;
    });

    // Stufe 2: Exakte Komfortstrassen-Suche (inkl. Even-Step-Abstandsregel) nur fuer erreichbare Top-Ziele
    auto findRouteAvoidingForbidden = [&](MapPoint targetPos, unsigned searchMaxLen,
                                          std::vector<Direction>& outRoute) -> bool {
        if(searchMaxLen == 0u)
            return false;
        std::vector<Direction> directRoute;
        unsigned rawLen = 0u;
        if(aii.findFreePathForNewRoad(startFlagPos, targetPos, &directRoute, &rawLen, searchMaxLen)
           && !directRoute.empty())
        {
            if(!routePassesThrough(startFlagPos, directRoute, forbiddenPoint))
            {
                outRoute = std::move(directRoute);
                return true;
            }
        }

        // Falls der direkte Weg durch eine noch nicht gesetzte Baustelle (forbiddenPoint) fuehrte:
        // kuerzesten 1-Feld-Umweg ueber die freien Nachbarfelder von startFlagPos suchen
        if(!forbiddenPoint.isValid() || searchMaxLen <= 1u)
            return false;

        unsigned bestDetourLen = std::numeric_limits<unsigned>::max();
        std::vector<Direction> bestDetour;

        for(const Direction firstDir : helpers::EnumRange<Direction>{})
        {
            unsigned maxSubLen = searchMaxLen - 1u;
            if(bestDetourLen < std::numeric_limits<unsigned>::max())
            {
                if(bestDetourLen <= 2u)
                    break;
                maxSubLen = std::min(maxSubLen, bestDetourLen - 2u);
            }

            const MapPoint nb = gwb.getNeighbour(startFlagPos, firstDir);
            if(!nb.isValid() || nb == forbiddenPoint || !aii.isOwnTerritory(nb))
                continue;
            if(!aii.isObjectTypeOnNode(nb, NodalObjectType::Nothing))
                continue;
            if(gwb.calcDistance(nb, targetPos) > maxSubLen)
                continue;

            std::vector<Direction> subRoute;
            unsigned subRawLen = 0u;
            if(!aii.findFreePathForNewRoad(nb, targetPos, &subRoute, &subRawLen, maxSubLen) || subRoute.empty())
                continue;
            if(routePassesThrough(nb, subRoute, forbiddenPoint) || routePassesThrough(nb, subRoute, startFlagPos))
                continue;

            const unsigned totalLen = static_cast<unsigned>(subRoute.size()) + 1u;
            if(totalLen < bestDetourLen)
            {
                bestDetourLen = totalLen;
                bestDetour.clear();
                bestDetour.reserve(totalLen);
                bestDetour.push_back(firstDir);
                bestDetour.insert(bestDetour.end(), subRoute.begin(), subRoute.end());
            }
        }

        if(bestDetour.empty())
            return false;

        outRoute = std::move(bestDetour);
        return true;
    };

    std::optional<RoadPathResult> bestResult;
    unsigned bestEffectiveLen = std::numeric_limits<unsigned>::max();
    unsigned bestLength = std::numeric_limits<unsigned>::max();
    bool bestFarmSafe = false;
    bool bestNeedsFlag = true;

    for(const ReachedTarget& cand : reachedTargets)
    {
        if(cand.minSteps > bestEffectiveLen)
            break;

        const unsigned searchMaxLen = std::min(maxLength, bestEffectiveLen);
        std::vector<Direction> route;
        if(!findRouteAvoidingForbidden(cand.pos, searchMaxLen, route))
            continue;

        const unsigned stepLen = static_cast<unsigned>(route.size());
        if(stepLen == 0u || stepLen > maxLength)
            continue;

        const bool farmSafe = isRoadPathSafeForFarms(startFlagPos, cand.pos, route);
        if(strictFarmCheck && !farmSafe)
            continue;

        const bool castleSafe =
          isRoadPathSafeForReservedTrainingCastle(startFlagPos, cand.pos, route, forbiddenPoint);
        const unsigned effectiveLen = stepLen + (castleSafe ? 0u : 3u);
        if(effectiveLen > bestEffectiveLen)
            continue;

        // Bei gleicher effektiver Weglaenge: kuerzeren echten Weg, bestehende Fahne vor Split und bauernhofschonend bevorzugen
        if(effectiveLen == bestEffectiveLen)
        {
            if(stepLen > bestLength)
                continue;
            if(stepLen == bestLength)
            {
                if(cand.needsFlag && !bestNeedsFlag)
                    continue;
                if(cand.needsFlag == bestNeedsFlag && (!farmSafe || bestFarmSafe))
                    continue;
            }
        }

        bestEffectiveLen = effectiveLen;
        bestLength = stepLen;
        bestFarmSafe = farmSafe;
        bestNeedsFlag = cand.needsFlag;
        bestResult = RoadPathResult{cand.pos, std::move(route), cand.needsFlag};
    }

    return bestResult;
}

// ============================================================================
// 5. STANDORTBEWERTUNG (SCORING)
// ============================================================================

double SmartFairAI::scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco, MilitaryRole role,
                                      bool clearingWoodcutter) const
{
    if(!pos.isValid() || !aii.isOwnTerritory(pos))
        return -1.0;

    // Kuerzlich mangels Wegverbindung abgerissene oder kurzzeitig unerreichbare Baustellen ueberspringen
    const unsigned key = static_cast<unsigned>(pos.y) * gwb.getWidth() + pos.x;
    const auto cdIt = blockedSiteCooldown_.find(key);
    if(cdIt != blockedSiteCooldown_.end() && (currentGF_ - cdIt->second) < BLOCKED_SITE_COOLDOWN_GF)
        return -1.0;

    const bool isEmergencySawmill =
      (type == BuildingType::Sawmill && (eco.needsEmergencySawmillSite || eco.connectedFinishedSawmills == 0u));
    const bool isTrainingFort =
      (type == BuildingType::Fortress
       && (role == MilitaryRole::TrainingBackland || role == MilitaryRole::TrainingBorderExpansion
           || role == MilitaryRole::TrainingFallback))
      || (type == BuildingType::Watchtower && role == MilitaryRole::TrainingFallback);

    const auto unreachIt = tempUnreachableCooldown_.find(key);
    if(unreachIt != tempUnreachableCooldown_.end())
    {
        unsigned unreachCooldown = TEMP_UNREACHABLE_COOLDOWN_GF;
        if(isEmergencySawmill)
        {
            unreachCooldown = TEMP_UNREACHABLE_SAWMILL_COOLDOWN_GF;
        } else if(isTrainingFort)
        {
            unreachCooldown = TEMP_UNREACHABLE_TRAINING_COOLDOWN_GF;
        } else if(isMineBuildingType(type))
        {
            const size_t mIdx = mineTypeToIndex(type);
            if((type == BuildingType::GoldMine && eco.goldMines == 0u)
               || (mIdx < pendingMineReplacements_.size() && pendingMineReplacements_[mIdx] > 0u))
            {
                unreachCooldown = TEMP_UNREACHABLE_MINE_COOLDOWN_GF;
            }
        }
        if((currentGF_ - unreachIt->second) < unreachCooldown)
            return -1.0;
    }

    const BuildingQuality bq = aii.getBuildingQuality(pos);
    if(!canFitBuildingOnBQ(type, bq))
        return -1.0;

    // Zuerst schnellen lokalen Standort-Score berechnen (filtert ~90% ungeeigneter Felder in O(1) aus,
    // bevor Strassenabstand und Footprint berechnet werden)
    double baseScore = 0.0;
    switch(type)
    {
        case BuildingType::Woodcutter: baseScore = evaluateWoodcutterSite(pos, clearingWoodcutter); break;
        case BuildingType::Forester: baseScore = evaluateForesterSite(pos); break;
        case BuildingType::Quarry: baseScore = evaluateQuarrySite(pos); break;
        case BuildingType::Fishery: baseScore = evaluateFisherySite(pos); break;
        case BuildingType::Hunter: baseScore = evaluateHunterSite(pos); break;
        case BuildingType::Farm: baseScore = evaluateFarmSite(pos, eco); break;

        case BuildingType::Sawmill:
        case BuildingType::Mill:
        case BuildingType::Bakery:
        case BuildingType::Well:
        case BuildingType::PigFarm:
        case BuildingType::Slaughterhouse:
        case BuildingType::Brewery:
        case DONKEY_BREEDER_TYPE: baseScore = evaluateFoodProcessingSite(pos, type, isEmergencySawmill); break;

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

    const double roadPenalty = computeRoadConnectionPenalty(
      pos, type, isEmergencySawmill || isTrainingFort || clearingWoodcutter || role == MilitaryRole::GoldDefense);
    if(roadPenalty >= 500.0)
        return -1.0;

    const double footprintPenalty = computeFootprintOpportunityPenalty(pos, type);
    const double finalScore = baseScore - roadPenalty - footprintPenalty;

    // Allererstes Grundwirtschaftsgebaeude (Holzfaeller/Saegewerk/Steinbruch #1), Notfall-Saegewerk sowie
    // die Ausbildungsburg nie komplett durch Footprint-Abzuege blockieren
    const bool isEssentialFirstStarter =
      isTrainingFort
      || (type == BuildingType::GoldMine && eco.goldMines == 0u)
      || (type == BuildingType::Woodcutter && eco.woodcutters == 0u)
      || (type == BuildingType::Sawmill && (eco.sawmills == 0u || isEmergencySawmill))
      || (type == BuildingType::Quarry && eco.quarries == 0u);
    if(isEssentialFirstStarter && finalScore <= 0.0 && (baseScore - roadPenalty) > 0.0)
        return 0.5;

    return finalScore;
}

double SmartFairAI::evaluateWoodcutterSite(MapPoint pos, bool clearingMode) const
{
    ensureTickWoodcutterContext();
    const unsigned workRadius = tickCtx_.woodcutterWorkRadius;

    if(clearingMode)
    {
        if(distanceToNearestBuildingOrSite(pos, BuildingType::Woodcutter) <= 2u)
            return -1.0;

        unsigned uncoveredMountainTrees = 0u;
        for(const MapPoint pt : tickCtx_.uncoveredMountainTrees)
        {
            if(gwb.calcDistance(pos, pt) <= workRadius)
                ++uncoveredMountainTrees;
        }

        unsigned uncoveredUnconnectedTrees = 0u;
        for(const MapPoint pt : tickCtx_.uncoveredUnconnectedTrees)
        {
            if(gwb.calcDistance(pos, pt) <= workRadius)
                ++uncoveredUnconnectedTrees;
        }

        unsigned uncoveredBorderTrees = 0u;
        for(const MapPoint pt : tickCtx_.uncoveredBorderTrees)
        {
            if(gwb.calcDistance(pos, pt) <= workRadius)
                ++uncoveredBorderTrees;
        }

        unsigned uncoveredFlatTrees = 0u;
        if(tickCtx_.needsFlatForestClearing)
        {
            for(const MapPoint pt : tickCtx_.uncoveredFlatTrees)
            {
                if(gwb.calcDistance(pos, pt) <= workRadius)
                    ++uncoveredFlatTrees;
            }
        }

        if(uncoveredMountainTrees == 0u && uncoveredUnconnectedTrees == 0u && uncoveredBorderTrees == 0u
           && uncoveredFlatTrees == 0u)
        {
            return -1.0;
        }

        unsigned totalReachableWood = 0u;
        gwb.forEachPointInRadius(pos, static_cast<unsigned short>(workRadius), [&](const MapPoint pt, unsigned) {
            if(pt.isValid() && aii.getSurfaceResource(pt) == AISurfaceResource::Wood)
                ++totalReachableWood;
        });

        double score = static_cast<double>(uncoveredMountainTrees) * 45.0
                       + static_cast<double>(uncoveredUnconnectedTrees) * 40.0
                       + static_cast<double>(uncoveredBorderTrees) * 22.0
                       + static_cast<double>(uncoveredFlatTrees) * 14.0
                       + std::min(20.0, static_cast<double>(totalReachableWood) * 1.5);
        if(distanceToNearestBuildingOrSite(pos, BuildingType::Woodcutter) <= 4u)
            score -= 10.0;
        if(distanceToNearestBuildingOrSite(pos, BuildingType::Forester) <= 6u)
            score -= 40.0;

        return score;
    }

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

    unsigned uncoveredMountainTrees = 0u;
    for(const MapPoint pt : tickCtx_.uncoveredMountainTrees)
    {
        if(gwb.calcDistance(pos, pt) <= workRadius)
            ++uncoveredMountainTrees;
    }
    score += std::min(90.0, static_cast<double>(uncoveredMountainTrees) * 18.0);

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

    // Beste grosse Bauernhof-Wiesen nach Moeglichkeit fuer Bauernhoefe freihalten
    if(aii.getBuildingQuality(pos) == BuildingQuality::Castle)
        score -= 18.0;
    if(plantSpace >= 40)
        score -= 10.0;

    // Keine Baeume auf/nahe Bergen oder an offenen Aussengrenzen anpflanzen
    bool nearMountain = false;
    for(const MapPoint mPt : getForestedMountainPoints())
    {
        if(gwb.calcDistance(pos, mPt) <= 7u)
        {
            nearMountain = true;
            break;
        }
    }
    if(!nearMountain)
    {
        nearMountain = gwb.checkPointsInRadius(
          pos, 7,
          [&](const MapPoint pt, unsigned) {
              return pt.isValid()
                     && (aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine || isMineableMountainTerrain(gwb, pt));
          },
          false);
    }
    if(nearMountain)
        score -= 35.0;
    if(getBorderlandValue(pos) > 0)
        score -= 20.0;

    return score;
}

double SmartFairAI::evaluateQuarrySite(MapPoint pos) const
{
    const unsigned nearestQuarry = distanceToNearestBuildingOrSite(pos, BuildingType::Quarry);
    if(nearestQuarry <= 1u)
        return -1.0;

    const unsigned workRadius = getStonemasonWorkRadius(gwb);
    std::vector<std::pair<MapPoint, unsigned>> graniteNodes;
    gwb.forEachPointInRadius(pos, static_cast<unsigned short>(workRadius), [&](const MapPoint pt, unsigned dist) {
        if(pt.isValid() && aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
            graniteNodes.emplace_back(pt, dist);
    });

    if(graniteNodes.empty())
        return -1.0;

    unsigned reachableGraniteNodes = 0u;
    unsigned stoneWeight = 0u;
    for(const auto& [pt, dist] : graniteNodes)
    {
        if(canFarmhandReachTarget(gwb, pos, pt, 20u))
        {
            ++reachableGraniteNodes;
            stoneWeight += (dist <= workRadius) ? (workRadius + 1u - dist) : 1u;
        }
    }

    if(reachableGraniteNodes == 0u)
        return -1.0;

    const int effectiveStoneVal =
      std::max(aii.calcResourceValue(pos, AIResource::Stones), static_cast<int>(reachableGraniteNodes * 8u));
    const bool largeDeposit =
      (reachableGraniteNodes >= 10u || (reachableGraniteNodes >= 6u && effectiveStoneVal >= 34));
    const bool mediumDeposit =
      (reachableGraniteNodes >= 5u || (reachableGraniteNodes >= 3u && effectiveStoneVal >= 20));
    const bool smallCluster = (reachableGraniteNodes >= 3u);

    // Auf winzigen Steinvorkommen Stapeln vermeiden; an mittleren/grossen Steinfeldern Steinmetze dichter zulassen
    if(!smallCluster && nearestQuarry <= 4u)
        return -1.0;
    if(!mediumDeposit && nearestQuarry <= 2u)
        return -1.0;

    double score = static_cast<double>(effectiveStoneVal) * 1.8 + static_cast<double>(reachableGraniteNodes) * 5.0
                   + static_cast<double>(stoneWeight) * 0.5;
    if(largeDeposit)
    {
        if(nearestQuarry <= 3u)
            score -= 14.0;
        else if(nearestQuarry <= 5u)
            score -= 6.0;
    } else
    {
        if(nearestQuarry <= 5u)
            score -= 28.0;
        else if(nearestQuarry <= 8u)
            score -= 10.0;
    }

    return score;
}

double SmartFairAI::evaluateFisherySite(MapPoint pos) const
{
    const unsigned width = gwb.getWidth();
    const unsigned posKey = static_cast<unsigned>(pos.y) * width + pos.x;
    if(depletedFisherySpots_.count(posKey) != 0u)
        return -1.0;

    ensureTickFisheryContext();
    if(posKey >= tickCtx_.nearFreshFishShoreMask.size() || tickCtx_.nearFreshFishShoreMask[posKey] == 0u)
        return -1.0;

    // Gleichmaessig entlang der Kueste verteilen (inkl. Baustellen pruefen)
    const unsigned nearestFishery = distanceToNearestBuildingOrSite(pos, BuildingType::Fishery);
    if(nearestFishery <= 5u)
        return -1.0;

    const unsigned fisherWorkRadius = tickCtx_.fisherWorkRadius;
    std::vector<unsigned> reachableFreshWaterKeys;
    unsigned reachableFreshShoreNodes = 0u;
    unsigned minShoreDist = fisherWorkRadius;
    bool touchesDepletedWater = false;

    gwb.forEachPointInRadius(
      pos, static_cast<unsigned short>(fisherWorkRadius),
      [&](const MapPoint pt, unsigned dist) {
          if(!pt.isValid())
              return;
          const unsigned ptKey = static_cast<unsigned>(pt.y) * width + pt.x;
          if(!depletedFishWaterNodes_.empty() && depletedFishWaterNodes_.count(ptKey) != 0u)
              touchesDepletedWater = true;

          if(ptKey >= tickCtx_.freshFishShoreMask.size() || tickCtx_.freshFishShoreMask[ptKey] == 0u)
              return;
          if(!canFarmhandReachTarget(gwb, pos, pt, 20u))
              return;

          ++reachableFreshShoreNodes;
          minShoreDist = std::min(minShoreDist, dist);
          for(const MapPoint nb : gwb.getNeighbours(pt))
          {
              if(!nb.isValid())
                  continue;
              const unsigned nbKey = static_cast<unsigned>(nb.y) * width + nb.x;
              if(nbKey < tickCtx_.freshCoastalWaterMask.size() && tickCtx_.freshCoastalWaterMask[nbKey] != 0u)
              {
                  if(std::find(reachableFreshWaterKeys.begin(), reachableFreshWaterKeys.end(), nbKey)
                     == reachableFreshWaterKeys.end())
                  {
                      reachableFreshWaterKeys.push_back(nbKey);
                  }
              } else if(!depletedFishWaterNodes_.empty() && depletedFishWaterNodes_.count(nbKey) != 0u)
              {
                  touchesDepletedWater = true;
              }
          }
      },
      false);

    const size_t minFreshWater = touchesDepletedWater ? 3u : 2u;
    if(reachableFreshWaterKeys.size() < minFreshWater)
        return -1.0;

    double score = static_cast<double>(reachableFreshWaterKeys.size()) * 14.0
                   + static_cast<double>(reachableFreshShoreNodes) * 4.0
                   + static_cast<double>(fisherWorkRadius + 1u - minShoreDist) * 4.0;
    if(nearestFishery <= 7u)
        score -= 25.0;

    return score;
}

double SmartFairAI::evaluateHunterSite(MapPoint pos) const
{
    // Genuegend Revierabstand (inkl. Baustellen) fuer mehrere Jaeger auf grossen Wild-Karten
    if(distanceToNearestBuildingOrSite(pos, BuildingType::Hunter) < 12u)
        return -1.0;

    const int woodVal = aii.calcResourceValue(pos, AIResource::Wood);
    const int plantVal = aii.calcResourceValue(pos, AIResource::Plantspace);
    const int habitat = woodVal + plantVal;
    if(habitat < 45)
        return -1.0;

    // Ausgewogenes Wald-/Wiesen-Revier (Wildtiere streifen an Waldraendern & offenen Flaechen) bevorzugen
    double score = static_cast<double>(habitat) * 0.65 + static_cast<double>(std::min(woodVal, plantVal)) * 0.4;
    if(isNearCoreEconomy(pos, 22))
        score += 10.0;

    return score;
}

double SmartFairAI::evaluateFarmSite(MapPoint pos, const EconomyState& eco) const
{
    if(aii.isBuildingNearby(BuildingType::Farm, pos, 4))
        return -1.0;
    if(aii.isBuildingNearby(BuildingType::Forester, pos, 5))
        return -1.0;

    // Echte bestellbare Gruenland-Felder im realen Bauern-Arbeitsradius (Radius 2, max. 17 Felder) zaehlen.
    // Verhindert zuverlaessig Bauernhoefe auf Sand/Wueste mit nur 1-3 bestellbaren Feldern.
    // Auf engen Karten fuer die ersten 4 Hoefe Notfall-Fallback auf 4 Felder zulassen, waehrend 7+/5-6 Felder
    // ueber die Scoring-Stufen klar vorgezogen werden (4D).
    const unsigned farmableTiles = countFarmableTilesInRadius2(pos);
    const unsigned minRequiredTiles =
      (eco.farms < 2u) ? FARM_MIN_TILES_EMERGENCY : ((eco.farms < 4u) ? 4u : FARM_MIN_TILES_FALLBACK);
    if(farmableTiles < minRequiredTiles)
        return -1.0;

    // Real bestellbare Radius-2-Gruenflaeche dominiert das Scoring klar vor allen anderen Faktoren
    double score = static_cast<double>(farmableTiles) * 14.0;
    if(farmableTiles >= FARM_MIN_TILES_NORMAL)
        score += 55.0;
    else if(farmableTiles >= FARM_MIN_TILES_FALLBACK)
        score += 22.0;
    else
        score -= 18.0;
    if(farmableTiles >= 9u)
        score += 25.0;
    if(isVitalMeadowTile(gwb, aii, pos))
        score += 18.0;

    // Zusatzbonus fuer offenes Umfeld (z.B. keine direkte Wald-/Fels-Enge)
    const int plantSpace = aii.calcResourceValue(pos, AIResource::Plantspace);
    score += std::min(25.0, static_cast<double>(std::max(0, plantSpace)) * 0.4);

    if(aii.isBuildingNearby(BuildingType::Farm, pos, 5))
        score -= 18.0;
    else if(aii.isBuildingNearby(BuildingType::Farm, pos, 6))
        score -= 10.0;
    if(aii.isBuildingNearby(BuildingType::Forester, pos, 6))
        score -= 15.0;
    if(isNearCoreEconomy(pos, 24))
        score += 6.0;

    // Sanfter Bonus (nur wenn genuegend Gruenland vorhanden), falls ausserhalb der Ackerzone (Radius 4..8)
    // direkt Bauplaetze fuer das zugehoerige Verarbeiter-Trio bereitstehen
    if(eco.farms < 4u)
    {
        unsigned castleSpots = 0u;
        unsigned houseSpots = 0u;
        unsigned hutSpots = 0u;
        gwb.forEachPointInRadius(pos, 8, [&](const MapPoint nb, unsigned d) {
            if(d < 4u || !nb.isValid() || !aii.isOwnTerritory(nb) || isNearAnyFarm(nb, 3))
                return;
            const BuildingQuality nbq = aii.getBuildingQuality(nb);
            if(canFitBuildingOnBQ(BuildingType::PigFarm, nbq))
                ++castleSpots;
            if(canFitBuildingOnBQ(BuildingType::Mill, nbq))
                ++houseSpots;
            if(canFitBuildingOnBQ(BuildingType::Well, nbq) && nbq != BuildingQuality::Mine)
                ++hutSpots;
        });
        if(eco.farms < 2u)
        {
            if(houseSpots >= 2u && hutSpots >= 3u)
                score += 14.0;
        } else if(castleSpots >= 1u && houseSpots >= 2u && hutSpots >= 3u)
        {
            score += 18.0;
        }
    }

    // Sanfter Bonus (nur wenn genuegend Gruenland vorhanden), falls Muehle/Baeckerei/Brunnen guenstig liegen
    const unsigned millDist = distanceToNearestBuildingOrSite(pos, BuildingType::Mill);
    const unsigned bakeryDist = distanceToNearestBuildingOrSite(pos, BuildingType::Bakery);
    const unsigned wellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well);
    const unsigned nearestBreadHub = std::min(millDist, std::min(bakeryDist, wellDist));
    if(nearestBreadHub >= 4u && nearestBreadHub <= 10u)
        score += static_cast<double>(11u - nearestBreadHub) * 0.8;

    return score;
}

double SmartFairAI::evaluateFoodProcessingSite(MapPoint pos, BuildingType type, bool sawmillEmergency) const
{
    double score = 40.0;

    if(isNearAnyFarm(pos, 3))
    {
        if(type == BuildingType::Sawmill && sawmillEmergency)
            score -= 25.0; // Im Saegewerk-Notfall nicht hart blockieren, sondern nur abwerten
        else
            return -1.0;
    }

    // Brauereien gezielt nah am HQ platzieren (Bier wird strikt nur im HQ eingelagert)
    if(type == BuildingType::Brewery)
    {
        if(const nobHQ* hq = aii.getHeadquarter())
        {
            const unsigned hqDist = gwb.calcDistance(pos, hq->getPos());
            if(hqDist <= 12u)
                score += 35.0;
            else if(hqDist <= 20u)
                score += 18.0;
            else
                score -= std::min(45.0, static_cast<double>(hqDist - 20u) * 2.2);
        }
    } else
    {
        const unsigned whDist = distanceToNearestStorehouse(pos);
        if(whDist <= 14)
            score += 12.0;
        else if(whDist > 26)
            score -= 12.0;
    }

    const unsigned infDist = std::numeric_limits<unsigned>::max();
    const auto findClosestPoint = [&](const std::vector<MapPoint>& pts) -> std::pair<unsigned, MapPoint> {
        unsigned bestDist = infDist;
        MapPoint bestPt = MapPoint::invalid();
        for(const MapPoint pt : pts)
        {
            if(!pt.isValid())
                continue;
            const unsigned d = gwb.calcDistance(pos, pt);
            if(d < bestDist)
            {
                bestDist = d;
                bestPt = pt;
            }
        }
        return {bestDist, bestPt};
    };

    switch(type)
    {
        case BuildingType::Sawmill:
        {
            const unsigned wcDist = distanceToNearestBuildingOrSite(pos, BuildingType::Woodcutter);
            if(wcDist <= 9u)
                score += static_cast<double>(11u - wcDist) * 3.5;

            if(sawmillEmergency)
            {
                // Im Notfall kurze Lieferwege fuer die letzten Bretter & Steine stark bevorzugen
                score += 35.0;
                const unsigned whDist = distanceToNearestStorehouse(pos);
                if(whDist <= 14u)
                    score += static_cast<double>(16u - whDist) * 3.0;
                if(const nobHQ* hq = aii.getHeadquarter())
                {
                    const unsigned hqDist = gwb.calcDistance(pos, hq->getPos());
                    if(hqDist <= 16u)
                        score += static_cast<double>(18u - hqDist) * 2.5;
                }
            }
            break;
        }
        case BuildingType::Mill:
        {
            // Muehle nahe eines noch unversorgten Bauernhofs (weder Muehle noch Schweinezucht zugeordnet)
            // sowie an einer Stelle, die direkt daneben (Radius 2..6) Platz fuer Baeckerei & Brunnen bietet
            if(!tickCtx_.foodUnassignedFarmsValid)
            {
                tickCtx_.unassignedFarms = getUnassignedFarmPositions();
                tickCtx_.foodUnassignedFarmsValid = true;
            }
            const unsigned farmDist = findClosestPoint(tickCtx_.unassignedFarms).first;
            if(farmDist <= 6u)
                score += 55.0;
            else if(farmDist <= 9u)
                score += 40.0 - static_cast<double>(farmDist - 6u) * 5.0;
            else if(farmDist <= 14u)
                score += 20.0 - static_cast<double>(farmDist - 9u) * 3.0;
            else if(farmDist < infDist)
                score -= std::min(25.0, static_cast<double>(farmDist - 14u) * 1.5);

            const unsigned bakeryDist = distanceToNearestBuildingOrSite(pos, BuildingType::Bakery, BuildingType::Mill, 7u);
            if(bakeryDist <= 8u)
                score += static_cast<double>(10u - bakeryDist) * 7.5;

            const unsigned wellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well, BuildingType::Bakery, 7u);
            if(wellDist <= 8u)
                score += static_cast<double>(10u - wellDist) * 5.0;

            // Cluster-Pruefung: Hat dieser Muehlen-Standort direkt daneben (Radius 2..6) Platz fuer Baeckerei + Brunnen?
            unsigned nearbyBakerySpots = 0u;
            unsigned nearbyWellSpots = 0u;
            gwb.forEachPointInRadius(pos, 6, [&](const MapPoint nb, unsigned d) {
                if(nearbyBakerySpots >= 2u && nearbyWellSpots >= 3u)
                    return;
                if(d < 2u || !nb.isValid() || !aii.isOwnTerritory(nb) || isNearAnyFarm(nb, 3))
                    return;
                const BuildingQuality nbq = aii.getBuildingQuality(nb);
                if(canFitBuildingOnBQ(BuildingType::Bakery, nbq))
                    ++nearbyBakerySpots;
                if(canFitBuildingOnBQ(BuildingType::Well, nbq) && nbq != BuildingQuality::Mine)
                    ++nearbyWellSpots;
            });
            if((nearbyBakerySpots >= 1u || bakeryDist <= 6u) && (nearbyWellSpots >= 2u || wellDist <= 6u))
                score += 55.0;
            else if((nearbyBakerySpots >= 1u || bakeryDist <= 6u) && nearbyWellSpots >= 1u)
                score += 32.0;
            else
                score -= 45.0;
            break;
        }
        case BuildingType::Bakery:
        {
            // Baeckerei zwingend moeglichst eng an noch unversorgter Muehle (1:1-Zuordnung) UND Brunnen platzieren
            if(!tickCtx_.foodUnassignedMillsValid)
            {
                tickCtx_.unassignedMills = getUnassignedBuildingPositions(BuildingType::Mill, BuildingType::Bakery, 12u);
                tickCtx_.foodUnassignedMillsValid = true;
            }
            const auto [millDist, targetMillPos] = findClosestPoint(tickCtx_.unassignedMills);
            const unsigned wellAtMillDist =
              targetMillPos.isValid() ? distanceToNearestBuildingOrSite(targetMillPos, BuildingType::Well) : infDist;
            const unsigned wellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well);

            if(millDist <= 5u)
                score += static_cast<double>(10u - millDist) * 18.0;
            else if(millDist <= 8u)
                score += static_cast<double>(10u - millDist) * 10.0;
            else if(millDist < infDist)
                score -= std::min(60.0, static_cast<double>(millDist - 8u) * 5.0);

            if(targetMillPos.isValid() && wellAtMillDist <= 5u)
            {
                if(wellDist <= 5u)
                    score += 35.0;
                else if(wellDist <= 7u)
                    score += static_cast<double>(9u - wellDist) * 8.0;
            } else if(millDist <= 5u && targetMillPos.isValid())
            {
                // Falls an dieser Muehle noch kein Brunnen steht, Standorte bevorzugen, die einen gemeinsamen
                // Hut-Platz (Radius 2..5 zu Muehle UND Baeckerei) frei lassen
                const bool hasSharedWellSpot = gwb.checkPointsInRadius(
                  targetMillPos, 5,
                  [&](const MapPoint nb, unsigned dMill) {
                      if(dMill < 2u || !nb.isValid() || nb == pos || !aii.isOwnTerritory(nb))
                          return false;
                      const unsigned dPos = gwb.calcDistance(pos, nb);
                      if(dPos < 2u || dPos > 5u || isNearAnyFarm(nb, 3))
                          return false;
                      const BuildingQuality nbq = aii.getBuildingQuality(nb);
                      return canFitBuildingOnBQ(BuildingType::Well, nbq) && nbq != BuildingQuality::Mine;
                  },
                  false);
                if(hasSharedWellSpot)
                    score += 22.0;
                else
                    score -= 25.0;
            }
            break;
        }
        case BuildingType::Well:
        {
            if(aii.getBuildingQuality(pos) == BuildingQuality::Mine)
                return -1.0;

            if(!tickCtx_.foodWaterValid)
            {
                tickCtx_.unservedWaterConsumers = getUnservedWaterConsumers();
                tickCtx_.foodWaterValid = true;
            }
            const std::vector<UnservedWaterConsumer>& unserved = tickCtx_.unservedWaterConsumers;
            unsigned bestUnservedBakeryDist = infDist;
            MapPoint bestBakeryPartner = MapPoint::invalid();
            unsigned bestUnservedPigDist = infDist;
            MapPoint bestPigPartner = MapPoint::invalid();
            unsigned bestUnservedBreweryDist = infDist;
            unsigned bestUnservedDonkeyDist = infDist;
            unsigned distinctClustersServed = 0u;
            bool hasUnservedFoodConsumer = false;

            for(const UnservedWaterConsumer& c : unserved)
            {
                const unsigned d = gwb.calcDistance(pos, c.pos);
                if(d <= 6u)
                    ++distinctClustersServed;
                switch(c.type)
                {
                    case BuildingType::Bakery:
                        hasUnservedFoodConsumer = true;
                        if(d < bestUnservedBakeryDist)
                        {
                            bestUnservedBakeryDist = d;
                            bestBakeryPartner = c.partnerPos;
                        }
                        break;
                    case BuildingType::PigFarm:
                        hasUnservedFoodConsumer = true;
                        if(d < bestUnservedPigDist)
                        {
                            bestUnservedPigDist = d;
                            bestPigPartner = c.partnerPos;
                        }
                        break;
                    case BuildingType::Brewery:
                        if(d < bestUnservedBreweryDist)
                            bestUnservedBreweryDist = d;
                        break;
                    case DONKEY_BREEDER_TYPE:
                        if(d < bestUnservedDonkeyDist)
                            bestUnservedDonkeyDist = d;
                        break;
                    default: break;
                }
            }

            const unsigned otherWellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well);
            if(otherWellDist <= 3u)
                score -= (distinctClustersServed >= 2u) ? 10.0 : 20.0;

            if(bestUnservedBakeryDist <= 5u)
                score += static_cast<double>(8u - bestUnservedBakeryDist) * 18.0;
            else if(bestUnservedBakeryDist <= 7u)
                score += static_cast<double>(9u - bestUnservedBakeryDist) * 10.0;
            if(bestUnservedBakeryDist <= 6u && bestBakeryPartner.isValid()
               && gwb.calcDistance(pos, bestBakeryPartner) <= 6u)
            {
                score += 40.0;
            }

            if(bestUnservedPigDist <= 5u)
                score += static_cast<double>(8u - bestUnservedPigDist) * 18.0;
            else if(bestUnservedPigDist <= 7u)
                score += static_cast<double>(9u - bestUnservedPigDist) * 10.0;
            if(bestUnservedPigDist <= 6u && bestPigPartner.isValid()
               && gwb.calcDistance(pos, bestPigPartner) <= 6u)
            {
                score += 40.0;
            }

            if(bestUnservedBreweryDist <= 7u)
                score += static_cast<double>(9u - bestUnservedBreweryDist) * 9.0;
            if(bestUnservedDonkeyDist <= 7u)
                score += static_cast<double>(9u - bestUnservedDonkeyDist) * 7.0;

            // Solange eine unversorgte Brot- oder Fleischkette existiert, weit entfernte Brunnen stark abwerten
            if(hasUnservedFoodConsumer && bestUnservedBakeryDist > 6u && bestUnservedPigDist > 6u)
                score -= 45.0;

            if(bestUnservedBakeryDist > 10u && bestUnservedPigDist > 10u && bestUnservedBreweryDist > 10u
               && bestUnservedDonkeyDist > 10u)
            {
                score -= 25.0;
            }
            break;
        }
        case BuildingType::PigFarm:
        {
            // Schweinezucht (Castle-Groesse) nahe eines noch unversorgten Bauernhofs (1:1-Zuordnung)
            // und an einem Platz mit direktem Raum (Radius 2..6, bevorzugt >= 3) fuer Metzgerei + Brunnen
            if(!tickCtx_.foodUnassignedFarmsValid)
            {
                tickCtx_.unassignedFarms = getUnassignedFarmPositions();
                tickCtx_.foodUnassignedFarmsValid = true;
            }
            const unsigned farmDist = findClosestPoint(tickCtx_.unassignedFarms).first;
            if(farmDist <= 6u)
                score += 55.0;
            else if(farmDist <= 9u)
                score += 40.0 - static_cast<double>(farmDist - 6u) * 5.0;
            else if(farmDist <= 14u)
                score += 20.0 - static_cast<double>(farmDist - 9u) * 3.0;
            else if(farmDist < infDist)
                score -= std::min(25.0, static_cast<double>(farmDist - 14u) * 1.5);

            unsigned nearbySlaughterSpots = 0u;
            unsigned safeSlaughterSpots = 0u;
            unsigned nearbyWellSpots = 0u;
            unsigned safeWellSpots = 0u;
            gwb.forEachPointInRadius(pos, 6, [&](const MapPoint nb, unsigned d) {
                if(d < 2u || !nb.isValid() || !aii.isOwnTerritory(nb) || isNearAnyFarm(nb, 3))
                    return;
                const BuildingQuality nbq = aii.getBuildingQuality(nb);
                if(canFitBuildingOnBQ(BuildingType::Slaughterhouse, nbq))
                {
                    ++nearbySlaughterSpots;
                    if(d >= 3u)
                        ++safeSlaughterSpots;
                }
                if(canFitBuildingOnBQ(BuildingType::Well, nbq) && nbq != BuildingQuality::Mine)
                {
                    ++nearbyWellSpots;
                    if(d >= 3u)
                        ++safeWellSpots;
                }
            });
            if(safeSlaughterSpots >= 1u && safeWellSpots >= 2u)
                score += 60.0;
            else if(nearbySlaughterSpots >= 1u && nearbyWellSpots >= 2u)
                score += 42.0;
            else if(nearbySlaughterSpots >= 1u && nearbyWellSpots >= 1u)
                score += 22.0;
            else
                score -= 45.0;

            // Ackerland-Schutz: bestes Gruenland fuer Bauernhoefe freihalten, falls Rand-Castle-Plaetze existieren
            const unsigned meadowTiles = countFarmableTilesInRadius2(pos);
            if(meadowTiles >= FARM_MIN_TILES_NORMAL)
                score -= 24.0 + static_cast<double>(meadowTiles - 6u) * 4.5;
            else if(meadowTiles >= FARM_MIN_TILES_FALLBACK)
                score -= 12.0;
            break;
        }
        case BuildingType::Slaughterhouse:
        {
            // Metzgerei zwingend eng an noch unversorgter Schweinezucht (1:1-Zuordnung) UND Brunnen platzieren
            if(!tickCtx_.foodUnassignedPigFarmsValid)
            {
                tickCtx_.unassignedPigFarms =
                  getUnassignedBuildingPositions(BuildingType::PigFarm, BuildingType::Slaughterhouse, 12u);
                tickCtx_.foodUnassignedPigFarmsValid = true;
            }
            const auto [pigDist, targetPigPos] = findClosestPoint(tickCtx_.unassignedPigFarms);
            const unsigned wellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well);

            if(pigDist <= 5u)
                score += static_cast<double>(10u - pigDist) * 18.0;
            else if(pigDist <= 8u)
                score += static_cast<double>(10u - pigDist) * 10.0;
            else if(pigDist < infDist)
                score -= std::min(60.0, static_cast<double>(pigDist - 8u) * 5.0);

            if(wellDist <= 6u)
            {
                score += static_cast<double>(9u - wellDist) * 10.0;
                if(pigDist <= 5u && wellDist <= 5u)
                    score += 35.0;
            } else if(pigDist <= 5u && targetPigPos.isValid())
            {
                const bool hasSharedWellSpot = gwb.checkPointsInRadius(
                  targetPigPos, 5,
                  [&](const MapPoint nb, unsigned dPig) {
                      if(dPig < 2u || !nb.isValid() || nb == pos || !aii.isOwnTerritory(nb))
                          return false;
                      if(gwb.calcDistance(pos, nb) < 2u || isNearAnyFarm(nb, 3))
                          return false;
                      const BuildingQuality nbq = aii.getBuildingQuality(nb);
                      return canFitBuildingOnBQ(BuildingType::Well, nbq) && nbq != BuildingQuality::Mine;
                  },
                  false);
                if(hasSharedWellSpot)
                    score += 22.0;
                else
                    score -= 25.0;
            }
            break;
        }
        case BuildingType::Brewery:
        {
            const unsigned farmDist = distanceToNearestBuildingOrSite(pos, BuildingType::Farm);
            const unsigned wellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well);
            if(farmDist <= 10u)
                score += static_cast<double>(12u - farmDist) * 3.0;
            if(wellDist <= 8u)
                score += static_cast<double>(10u - wellDist) * 5.0;
            break;
        }
        case DONKEY_BREEDER_TYPE:
        {
            const unsigned farmDist = distanceToNearestBuildingOrSite(pos, BuildingType::Farm);
            const unsigned wellDist = distanceToNearestBuildingOrSite(pos, BuildingType::Well);
            if(farmDist <= 10u)
                score += static_cast<double>(12u - farmDist) * 4.0;
            if(wellDist <= 8u)
                score += static_cast<double>(10u - wellDist) * 5.0;
            if(const nobHQ* hq = aii.getHeadquarter())
            {
                const unsigned hqDist = gwb.calcDistance(pos, hq->getPos());
                if(hqDist <= 22u)
                    score += static_cast<double>(24u - hqDist) * 1.2;
            }
            break;
        }
        default: break;
    }

    return score;
}

double SmartFairAI::evaluateMineSite(MapPoint pos, BuildingType mineType) const
{
    if(aii.getBuildingQuality(pos) != BuildingQuality::Mine)
        return -1.0;

    // Harter Mindestabstand 1 (direktes Aneinanderkleben verhindern), deutlicher Abzug bei 2 und weicher Abzug bei 3-4:
    // So werden weiter entfernte Schilder immer bevorzugt, aber kompakte Adern koennen sofort nachbesetzt werden
    if(aii.isBuildingNearby(mineType, pos, 1))
        return -1.0;

    unsigned signAmount = 0u;
    if(!hasExploredSignWithResource(pos, mineType, signAmount) || signAmount == 0u)
        return -1.0;

    double score = 45.0 + static_cast<double>(signAmount) * 12.0;
    if(aii.isBuildingNearby(mineType, pos, 2))
        score -= 26.0;
    else if(aii.isBuildingNearby(mineType, pos, 3))
        score -= 12.0;
    else if(aii.isBuildingNearby(mineType, pos, 4))
        score -= 5.0;

    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist <= 22)
        score += 10.0;

    return score;
}

double SmartFairAI::evaluateIndustrySite(MapPoint pos, BuildingType type) const
{
    if(isNearAnyFarm(pos, 3))
        return -1.0;

    double score = 45.0;

    // Waffenschmieden gezielt nah am HQ platzieren (Schwerter & Schilde werden strikt nur im HQ eingelagert)
    if(type == BuildingType::Armory)
    {
        if(const nobHQ* hq = aii.getHeadquarter())
        {
            const unsigned hqDist = gwb.calcDistance(pos, hq->getPos());
            if(hqDist <= 12u)
                score += 35.0;
            else if(hqDist <= 20u)
                score += 18.0;
            else
                score -= std::min(45.0, static_cast<double>(hqDist - 20u) * 2.2);
        }
    } else
    {
        const unsigned whDist = distanceToNearestStorehouse(pos);
        if(whDist <= 12)
            score += 20.0;
        else if(whDist > 24)
            score -= 15.0;
    }

    switch(type)
    {
        case BuildingType::Ironsmelter:
            if(aii.isBuildingNearby(BuildingType::IronMine, pos, 12))
                score += 20.0;
            if(aii.isBuildingNearby(BuildingType::CoalMine, pos, 12))
                score += 15.0;
            break;
        case BuildingType::Metalworks:
            if(aii.isBuildingNearby(BuildingType::Ironsmelter, pos, 10))
                score += 25.0;
            break;
        case BuildingType::Armory:
            if(aii.isBuildingNearby(BuildingType::Ironsmelter, pos, 10))
                score += 20.0;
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

    unsigned distToHq = std::numeric_limits<unsigned>::max();
    if(const nobHQ* hq = aii.getHeadquarter())
        distToHq = gwb.calcDistance(pos, hq->getPos());

    const unsigned minCatapultDist = minDistanceToOwnCatapult(pos);
    const unsigned enemyMilLandDist = getLandDistanceToEnemyMilitary(pos);
    const unsigned enemyBorderLandDist = getLandDistanceToEnemyBorder(pos);
    const unsigned ownFrontDist = distanceToNearestOwnFrontline(pos);

    unsigned minEnemyDist = std::numeric_limits<unsigned>::max();
    unsigned targetsInRange = 0u;
    double targetValueBonus = 0.0;

    // Nur landseitig erreichbare feindliche Militaergebaeude bewerten (keine Schussziele ueber unueberwindbares Wasser)
    if(enemyMilLandDist <= 28u)
    {
        const std::vector<const nobMilitary*>& enemies = findReachableEnemyMilitaryBuildings();
        for(const nobMilitary* enemy : enemies)
        {
            if(!enemy)
                continue;
            const unsigned d = gwb.calcDistance(pos, enemy->getPos());
            if(d < minEnemyDist)
                minEnemyDist = d;
            if(d <= HQ_CATAPULT_EMERGENCY_RANGE && enemyMilLandDist <= 22u)
            {
                ++targetsInRange;
                if(enemy->getBuildingType() == BuildingType::Fortress)
                    targetValueBonus += 30.0;
                else if(enemy->getBuildingType() == BuildingType::Watchtower)
                    targetValueBonus += 20.0;
                else
                    targetValueBonus += 10.0;
            }
        }
    }

    // Zone 1: HQ-Sperrzone (<= 18 Felder) - grundsaetzlich keine Katapulte bauen.
    // Notfall-Ausnahme: nur wenn ein landseitig erreichbares feindliches Militaergebaeude akut in Schussweite (<= 15) steht.
    if(distToHq <= HQ_CATAPULT_EXCLUSION_RADIUS)
    {
        if(targetsInRange == 0u || enemyMilLandDist > 22u)
            return -1.0;
    }

    bool ownStrongholdNearby = false;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const BuildingType bt = mil->getBuildingType();
        if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
           && gwb.calcDistance(pos, mil->getPos()) <= 12u)
        {
            ownStrongholdNearby = true;
            break;
        }
    }

    // Zone 3a: Direkte landseitig erreichbare Feindfront (Mindestabstand 8 Felder)
    if((minEnemyDist <= 16u && enemyMilLandDist <= 24u) || enemyBorderLandDist <= 10u)
    {
        if(minCatapultDist < CATAPULT_MIN_DIST_FRONT)
            return -1.0;

        double score = 115.0 + targetValueBonus;
        if(targetsInRange > 0u)
            score += static_cast<double>(targetsInRange) * 18.0;
        if(minEnemyDist <= 16u)
            score += static_cast<double>(17u - minEnemyDist) * 2.0;
        if(enemyBorderLandDist <= 10u)
            score += static_cast<double>(11u - enemyBorderLandDist) * 2.5;
        if(ownStrongholdNearby)
            score += 14.0;
        return score;
    }

    // Zone 3b: Zweite Reihe hinter landseitig erreichbarer Front (Mindestabstand 10 Felder)
    if(enemyBorderLandDist <= 18u || (minEnemyDist <= 24u && enemyMilLandDist <= 28u) || ownFrontDist <= 12u)
    {
        if(minCatapultDist < CATAPULT_MIN_DIST_SECOND_LINE)
            return -1.0;

        double score = 68.0;
        if(enemyBorderLandDist <= 18u)
            score += static_cast<double>(19u - enemyBorderLandDist) * 1.6;
        if(minEnemyDist <= 24u)
            score += static_cast<double>(25u - minEnemyDist) * 1.2;
        if(ownFrontDist <= 12u)
            score += static_cast<double>(13u - ownFrontDist) * 1.4;
        if(ownStrongholdNearby)
            score += 12.0;
        return score;
    }

    // Zone 2: Uebergangs-/Aussenzone ohne Feindsicht (nur im Frieden, distToHq > 18, Mindestabstand 16 Felder)
    if(!hasActiveReachableFront())
    {
        const int borderVal = getBorderlandValue(pos);
        if(borderVal > 0)
        {
            if(minCatapultDist < CATAPULT_MIN_DIST_PEACE)
                return -1.0;

            double score = 34.0 + std::min(24.0, static_cast<double>(borderVal) * 0.5);
            if(ownStrongholdNearby)
                score += 8.0;
            return score;
        }
    }

    return -1.0;
}

double SmartFairAI::evaluateStorehouseSite(MapPoint pos) const
{
    if(isNearAnyFarm(pos, 3))
        return -1.0;

    // Abstand zu allen bestehenden Lagern, HQ UND laufenden Lagerhaus-Baustellen pruefen
    const unsigned nearestWh = distanceToNearestStorehouse(pos);
    if(nearestWh < STOREHOUSE_MIN_SPACING || nearestWh == std::numeric_limits<unsigned>::max())
        return -1.0;

    // Regelmaessiger Optimalabstand (~22 Felder) statt erst ganz am Kartenrand zu bauen
    const unsigned distDiff =
      (nearestWh >= STOREHOUSE_IDEAL_SPACING) ? (nearestWh - STOREHOUSE_IDEAL_SPACING) : (STOREHOUSE_IDEAL_SPACING - nearestWh);
    double score = 70.0 - static_cast<double>(distDiff) * 2.5;

    // Bonus fuer echte unterversorgte Gebaeude (Militaer, Minen, Bauernhoefe) im 14-Felder-Einzugsgebiet
    unsigned underservedNearby = 0u;
    auto countUnderserved = [&](MapPoint bPos) {
        if(gwb.calcDistance(pos, bPos) <= 14u && distanceToNearestStorehouse(bPos) >= STOREHOUSE_MIN_SPACING)
            ++underservedNearby;
    };

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil)
            countUnderserved(mil->getPos());
    }
    constexpr BuildingType servedTypes[] = {
      BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine,
      BuildingType::GraniteMine, BuildingType::Farm, BuildingType::Quarry};
    for(const BuildingType bt : servedTypes)
    {
        for(const nobUsual* bld : aii.getBuildings(bt))
        {
            if(bld)
                countUnderserved(bld->getPos());
        }
    }

    score += std::min(36.0, static_cast<double>(underservedNearby) * 6.0);

    if(isFrontlineBuilding(pos))
        score -= 25.0;

    return score;
}

double SmartFairAI::evaluateMountainExpansionBonus(MapPoint pos, const EconomyState& eco) const
{
    const std::vector<MapPoint>& mountainPoints = getUnclaimedMountainPoints();
    const std::vector<MapPoint>& unclaimedOreSigns = getUnclaimedOreSignPoints();
    if(mountainPoints.empty() && unclaimedOreSigns.empty())
        return 0.0;

    ensureTickOwnMilAndHqPositions();

    auto calcBestExistingDist = [&](MapPoint target) -> unsigned {
        unsigned best = std::numeric_limits<unsigned>::max();
        for(const MapPoint ownPos : tickCtx_.ownMilAndHqPositions)
            best = std::min(best, gwb.calcDistance(ownPos, target));
        return best;
    };

    const unsigned targetGoldMines = getTargetGoldMines();
    const unsigned targetIronMines = getTargetIronMines();
    const unsigned maxOreMines = getMaxOreMines();
    const bool skipGoldFocus = allGeneralsWeaponFocus_ && eco.goldMines >= targetGoldMines;

    // ------------------------------------------------------------------------
    // A) Hoechster Fokus bei Goldfund: Militaergebaeude SO NAH WIE MOEGLICH
    //    an unerschlossene Goldschilder und angrenzende neutrale Gold-Bergfelder bauen!
    // ------------------------------------------------------------------------
    double goldExpansionBonus = 0.0;
    if(!skipGoldFocus)
    {
        if(!tickCtx_.mountainGoldValid)
        {
            tickCtx_.goldTargetsWithExistingDist.clear();
            std::vector<MapPoint> goldRefs = getVisibleGoldSignPoints();
            for(const nobUsual* gm : aii.getBuildings(BuildingType::GoldMine))
            {
                if(gm)
                    goldRefs.push_back(gm->getPos());
            }
            for(const noBuildingSite* site : aii.getBuildingSites())
            {
                if(site && site->getBuildingType() == BuildingType::GoldMine)
                    goldRefs.push_back(site->getPos());
            }

            for(const MapPoint gSign : getVisibleGoldSignPoints())
            {
                const MapPoint se = gwb.getNeighbour(gSign, Direction::SouthEast);
                const bool readyToMine =
                  aii.isOwnTerritory(gSign) && se.isValid() && aii.isOwnTerritory(se)
                  && (aii.isObjectTypeOnNode(gSign, NodalObjectType::Building)
                      || aii.isObjectTypeOnNode(gSign, NodalObjectType::Buildingsite)
                      || aii.getBuildingQuality(gSign) == BuildingQuality::Mine);
                if(!readyToMine && getLandDistanceFromOwnTerritory(gSign) <= 30u && !hasExpansionSiteNear(gSign, 9u))
                    tickCtx_.goldTargetsWithExistingDist.emplace_back(gSign, calcBestExistingDist(gSign));
            }

            // Auch bei bereits vorhandenen Goldminen angrenzende neutrale Bergfelder am Goldvorkommen sichern,
            // bevor der Gegner die Goldader uebernehmen kann
            if(!goldRefs.empty())
            {
                for(const MapPoint mPt : mountainPoints)
                {
                    if(getLandDistanceFromOwnTerritory(mPt) > 28u || hasExpansionSiteNear(mPt, 9u))
                        continue;
                    for(const MapPoint gRef : goldRefs)
                    {
                        if(gwb.calcDistance(mPt, gRef) <= 12u)
                        {
                            tickCtx_.goldTargetsWithExistingDist.emplace_back(mPt, calcBestExistingDist(mPt));
                            break;
                        }
                    }
                }
            }
            tickCtx_.mountainGoldValid = true;
        }

        if(!tickCtx_.goldTargetsWithExistingDist.empty())
        {
            unsigned nearestGoldDist = std::numeric_limits<unsigned>::max();
            MapPoint nearestGoldTarget = MapPoint::invalid();
            unsigned bestExistingGoldDist = std::numeric_limits<unsigned>::max();
            unsigned coveredGoldTiles = 0u;
            unsigned newlyClaimedGoldTiles = 0u;

            for(const auto& [gTarget, existingDist] : tickCtx_.goldTargetsWithExistingDist)
            {
                const unsigned d = gwb.calcDistance(pos, gTarget);
                if(d < nearestGoldDist)
                {
                    nearestGoldDist = d;
                    nearestGoldTarget = gTarget;
                    bestExistingGoldDist = existingDist;
                }
                if(d <= 9u)
                {
                    ++coveredGoldTiles;
                    if(existingDist > 8u)
                        ++newlyClaimedGoldTiles;
                }
            }

            if(nearestGoldTarget.isValid() && nearestGoldDist <= 30u)
            {
                const bool advancesCloser = (bestExistingGoldDist < std::numeric_limits<unsigned>::max()
                                             && nearestGoldDist < bestExistingGoldDist);

                if(advancesCloser || newlyClaimedGoldTiles > 0u)
                {
                    // Steiler Naehe-Gradient (-15 Punkte pro Feld Abstand): erzwingt den baufaehigen Platz
                    // direkt an der Felskante des Goldvorkommens statt auf der flachen Wiese dahinter
                    goldExpansionBonus = 155.0 + static_cast<double>(newlyClaimedGoldTiles) * 24.0
                                         + static_cast<double>(coveredGoldTiles) * 9.0;
                    if(nearestGoldDist <= 24u)
                        goldExpansionBonus += static_cast<double>(25u - nearestGoldDist) * 15.0;
                    if(advancesCloser)
                        goldExpansionBonus += static_cast<double>(bestExistingGoldDist - nearestGoldDist) * 24.0;
                }
            }
        }
    }

    // ------------------------------------------------------------------------
    // B) Allgemeine Berg- & Erzader-Erschliessung (unerschlossene Kohle-/Eisenschilder & Bergflanken)
    // ------------------------------------------------------------------------
    double priorityFactor = 0.0;
    if(!unclaimedOreSigns.empty() && eco.getOreMines() < maxOreMines)
        priorityFactor = 1.15;
    else if(eco.goldMines == 0u && targetGoldMines > 0u && !hasClaimableGoldForInfra())
        priorityFactor = 1.0;
    else if(eco.coalMines < 3u || eco.ironMines < targetIronMines || eco.goldMines < targetGoldMines)
        priorityFactor = 0.85;
    else if(eco.getOreMines() < maxOreMines)
        priorityFactor = 0.45;

    double generalMountainBonus = 0.0;
    if(priorityFactor > 0.0)
    {
        const std::vector<MapPoint>& targetPool =
          (!unclaimedOreSigns.empty() && eco.getOreMines() < maxOreMines) ? unclaimedOreSigns : mountainPoints;

        unsigned nearbyMountainTiles = 0u;
        unsigned nearestDist = std::numeric_limits<unsigned>::max();
        MapPoint nearestMountain = MapPoint::invalid();

        for(const MapPoint mPt : targetPool)
        {
            const unsigned d = gwb.calcDistance(pos, mPt);
            if(d <= 9u)
                ++nearbyMountainTiles;
            if(d < nearestDist)
            {
                nearestDist = d;
                nearestMountain = mPt;
            }
        }

        double rawBonus = std::min(static_cast<double>(nearbyMountainTiles) * 10.0, 120.0);
        if(nearestMountain.isValid() && nearestDist <= 30u)
        {
            const unsigned bestExistingDist = calcBestExistingDist(nearestMountain);
            if(bestExistingDist < std::numeric_limits<unsigned>::max() && nearestDist < bestExistingDist)
                rawBonus += static_cast<double>(bestExistingDist - nearestDist) * 12.0;

            // Ebenfalls moeglichst dicht an den Bergfuss heranbauen
            rawBonus += static_cast<double>(31u - nearestDist) * 5.5;
        }
        generalMountainBonus = rawBonus * priorityFactor;
    }

    return std::max(goldExpansionBonus, generalMountainBonus);
}

double SmartFairAI::evaluateOffensiveExpansionBonus(MapPoint pos) const
{
    if(!pos.isValid())
        return 0.0;

    const unsigned enemyMilLandDist = getLandDistanceToEnemyMilitary(pos);
    const unsigned enemyBorderLandDist = getLandDistanceToEnemyBorder(pos);
    if(enemyMilLandDist >= LAND_DIST_INF && enemyBorderLandDist >= LAND_DIST_INF)
        return 0.0;

    if(!tickCtx_.offensiveValid)
    {
        ensureTickOwnMilAndHqPositions();
        tickCtx_.bestOwnMilLandDist = LAND_DIST_INF;
        tickCtx_.bestOwnBorderLandDist = LAND_DIST_INF;
        for(const MapPoint ownPos : tickCtx_.ownMilAndHqPositions)
        {
            const unsigned dMil = getLandDistanceToEnemyMilitary(ownPos);
            if(dMil < tickCtx_.bestOwnMilLandDist)
                tickCtx_.bestOwnMilLandDist = dMil;
            const unsigned dBor = getLandDistanceToEnemyBorder(ownPos);
            if(dBor < tickCtx_.bestOwnBorderLandDist)
                tickCtx_.bestOwnBorderLandDist = dBor;
        }
        tickCtx_.offensiveValid = true;
    }

    const unsigned bestOwnMilLandDist = tickCtx_.bestOwnMilLandDist;
    const unsigned bestOwnBorderLandDist = tickCtx_.bestOwnBorderLandDist;

    double bonus = 0.0;
    if(enemyMilLandDist < LAND_DIST_INF)
    {
        bonus += static_cast<double>(LAND_BFS_MAX_DEPTH + 4u - std::min<unsigned>(enemyMilLandDist, LAND_BFS_MAX_DEPTH))
                 * 2.2;
        if(bestOwnMilLandDist < LAND_DIST_INF && enemyMilLandDist < bestOwnMilLandDist)
            bonus += static_cast<double>(bestOwnMilLandDist - enemyMilLandDist) * 10.5;
    }

    if(enemyBorderLandDist < LAND_DIST_INF)
    {
        bonus +=
          static_cast<double>(LAND_BFS_MAX_DEPTH + 2u - std::min<unsigned>(enemyBorderLandDist, LAND_BFS_MAX_DEPTH))
          * 1.4;
        if(bestOwnBorderLandDist < LAND_DIST_INF && enemyBorderLandDist < bestOwnBorderLandDist)
            bonus += static_cast<double>(bestOwnBorderLandDist - enemyBorderLandDist) * 8.0;
    }

    // Strategischer Druck auf aufgeklaerte feindliche Goldminen, Katapulte, Lagerhaeuser, Minen und HQs (100% fair)
    ensureTickEnemyStrategicBuildings();
    double strategicNearBonus = 0.0;

    for(const VisibleEnemyStrategicBld& bld : tickCtx_.visibleEnemyStrategicBuildings)
    {
        const unsigned dist = gwb.calcDistance(pos, bld.pos);
        if(dist == 0u || dist > 18u)
            continue;

        if(bld.type == BuildingType::GoldMine)
        {
            strategicNearBonus += 65.0;
            continue;
        }
        if(bld.type == BuildingType::Headquarters)
        {
            strategicNearBonus += 55.0;
            continue;
        }
        if(dist > 16u)
            continue;

        switch(bld.type)
        {
            case BuildingType::Catapult: strategicNearBonus += 50.0; break;
            case BuildingType::Storehouse: strategicNearBonus += 35.0; break;
            case BuildingType::IronMine:
            case BuildingType::CoalMine: strategicNearBonus += 22.0; break;
            default: break;
        }
    }

    bonus += std::min(130.0, strategicNearBonus);
    return std::min(240.0, bonus);
}

double SmartFairAI::evaluateDirectionalExpansionBonus(MapPoint pos) const
{
    ensureTickDirectionalContext();
    const MapPoint hqPos = tickCtx_.dirHqPos;
    if(!hqPos.isValid() || pos == hqPos)
        return 0.0;

    const double w = static_cast<double>(gwb.getWidth());
    const double h = static_cast<double>(gwb.getHeight());
    constexpr double PI = 3.14159265358979323846;

    double dx = static_cast<double>(static_cast<int>(pos.x) - static_cast<int>(hqPos.x));
    double dy = static_cast<double>(static_cast<int>(pos.y) - static_cast<int>(hqPos.y));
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
    const unsigned sector = std::min(7u, static_cast<unsigned>(angle / (2.0 * PI / 8.0)));

    const unsigned minCount = tickCtx_.dirMinSectorCount;
    const unsigned myCount = tickCtx_.dirSectorCounts[sector];

    if(myCount == 0u)
        return 60.0;
    if(myCount == minCount)
        return 30.0;
    if(myCount == minCount + 1u)
        return 10.0;

    return std::max(-24.0, -12.0 * static_cast<double>(myCount - minCount));
}

double SmartFairAI::evaluateOpenMeadowExpansionBonus(MapPoint pos) const
{
    if(!pos.isValid())
        return 0.0;

    // 100% fair (nur aufgeklaerte neutrale Felder): sucht gezielt freie Grossflaechen (Castle/House-Plains)
    // jenseits der Grenze, solange fuer die Ausbildungsburg noch nirgends ein Castle-Platz existiert
    const unsigned char myId = aii.getPlayerId();
    unsigned neutralCastleSpots = 0u;
    unsigned neutralFlatTiles = 0u;

    gwb.forEachPointInRadius(pos, 10, [&](const MapPoint pt, unsigned) {
        if(!pt.isValid() || gwb.getNode(pt).owner != 0u)
            return;
        if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
            return;

        const BuildingQuality bq = aii.getBuildingQualityAnyOwner(pt);
        if(bq == BuildingQuality::Castle)
            ++neutralCastleSpots;
        else if(bq == BuildingQuality::House || bq == BuildingQuality::Hut)
            ++neutralFlatTiles;
    });

    double bonus = std::min(180.0, static_cast<double>(neutralCastleSpots) * 45.0)
                   + std::min(40.0, static_cast<double>(neutralFlatTiles) * 2.5);
    return bonus;
}

double SmartFairAI::evaluateMilitarySite(MapPoint pos, BuildingType type, const EconomyState& eco,
                                         MilitaryRole role) const
{
    // Engine-Pflichtregel (GameWorld::SetBuildingSite): im Radius 4 um HQ, Hafen oder eigene
    // Militaergebaeude/-baustellen wird jedes Militaergebaeude stillschweigend verworfen
    if(gwb.isMilitaryBuildingNearNode(pos, aii.getPlayerId()))
        return -1.0;

    const bool frontline = isFrontlineBuilding(pos);
    const bool approachingEnemy = frontline || isApproachingEnemyZone(pos);

    // Ausbildungsburg: abseits der Engine-Pflichtregel (Radius 4) unabhaengig von zusaetzlichen Militaer-Abstandsregeln platzieren
    if(role == MilitaryRole::TrainingBackland || role == MilitaryRole::TrainingFallback)
    {
        if(role == MilitaryRole::TrainingBackland && (frontline || isTrainingFortressPositionThreatened(pos, nullptr)))
            return -1.0;

        const unsigned whDist = distanceToNearestStorehouse(pos);
        double score = frontline ? 110.0 : 140.0;
        if(approachingEnemy)
            score -= 45.0;
        if(whDist <= 16u)
            score += static_cast<double>(18u - whDist) * 2.5;
        else
            score -= std::min(30.0, static_cast<double>(whDist - 16u) * 1.5);

        if(aii.isBuildingNearby(BuildingType::Mint, pos, 14))
            score += 20.0;
        if(aii.isBuildingNearby(BuildingType::GoldMine, pos, 18))
            score += 10.0;

        if(role == MilitaryRole::TrainingBackland && !trainingForts_.empty())
        {
            unsigned minExistingTrainingDist = std::numeric_limits<unsigned>::max();
            for(const TrainingFortSlot& slot : trainingForts_)
            {
                if(slot.pos.isValid())
                    minExistingTrainingDist = std::min(minExistingTrainingDist, gwb.calcDistance(pos, slot.pos));
            }
            if(minExistingTrainingDist < SECOND_TRAINING_FORT_MIN_SPACING)
                score -= 24.0;
            else if(minExistingTrainingDist <= 26u)
                score += 14.0;
        }

        return score;
    }

    const int borderVal = getBorderlandValue(pos);

    // Grenz-Ausbildungsburg (1A): erweitert das Gebiet an der Grenze (statt Baracke/Wachstube)
    // und dient sofort als Ausbildungsburg, solange im Hinterland kein Burg-Bauplatz verfuegbar ist
    if(role == MilitaryRole::TrainingBorderExpansion)
    {
        if(type != BuildingType::Fortress)
            return -1.0;

        const double mountainBonus = evaluateMountainExpansionBonus(pos, eco);
        if(!frontline && borderVal <= 0 && mountainBonus < 60.0)
            return -1.0;

        // Nur gegenueber anderen Burgen/Wachtuermen Mindestabstand pruefen, damit bestehende
        // Baracken/Wachstuben den Bau der Grenz-Ausbildungsburg nicht blockieren
        auto checkBorderTrainingSpacing = [&](MapPoint otherPos, BuildingType otherType) -> bool {
            const unsigned dist = gwb.calcDistance(pos, otherPos);
            if(otherType == BuildingType::Fortress && dist < 8u)
                return false;
            if(otherType == BuildingType::Watchtower && dist < 6u)
                return false;
            return true;
        };

        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && !checkBorderTrainingSpacing(mil->getPos(), mil->getBuildingType()))
                return -1.0;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && isMilitaryBuildingType(site->getBuildingType())
               && !checkBorderTrainingSpacing(site->getPos(), site->getBuildingType()))
            {
                return -1.0;
            }
        }

        const unsigned whDist = distanceToNearestStorehouse(pos);
        double score = 130.0 + static_cast<double>(std::max(0, borderVal)) * 0.9 + mountainBonus * 0.7
                       + evaluateDirectionalExpansionBonus(pos) * 0.5;
        if(whDist <= 18u)
            score += static_cast<double>(20u - whDist) * 1.5;
        else
            score -= std::min(25.0, static_cast<double>(whDist - 18u) * 1.0);
        if(aii.isBuildingNearby(BuildingType::Mint, pos, 16))
            score += 18.0;
        if(frontline)
            score -= 18.0; // Friedliche Aussengrenze bevorzugen, Frontgrenze bleibt aber zulaessig

        return score;
    }

    // Gold-Sicherung: eroberte oder frontnahe Goldressourcen direkt mit Burg oder Wachturm absichern
    if(role == MilitaryRole::GoldDefense)
    {
        if(type != BuildingType::Fortress && type != BuildingType::Watchtower)
            return -1.0;
        if(isNearAnyFarm(pos, 2))
            return -1.0;

        const std::vector<MapPoint> anchors = getUnfortifiedGoldDefenseAnchors();
        unsigned bestAnchorDist = std::numeric_limits<unsigned>::max();
        unsigned coveredAnchors = 0u;
        for(const MapPoint anchor : anchors)
        {
            const unsigned d = gwb.calcDistance(pos, anchor);
            if(d <= GOLD_DEFENSE_COVER_RADIUS)
            {
                ++coveredAnchors;
                if(d < bestAnchorDist)
                    bestAnchorDist = d;
            }
        }
        if(coveredAnchors == 0u || bestAnchorDist > GOLD_DEFENSE_COVER_RADIUS)
            return -1.0;

        // Mindestabstand zu HQ sowie allen eigenen Burgen/Wachtuermen (inkl. Ausbildungsburgen, Baustellen & reservierter Slots) einhalten
        if(const nobHQ* hq = aii.getHeadquarter())
        {
            const unsigned hqMinSpacing =
              (type == BuildingType::Fortress) ? GOLD_DEFENSE_HQ_MIN_SPACING_FORT : GOLD_DEFENSE_HQ_MIN_SPACING_TOWER;
            if(gwb.calcDistance(pos, hq->getPos()) < hqMinSpacing)
                return -1.0;
        }
        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil)
                continue;
            const BuildingType otherType = mil->getBuildingType();
            if(otherType != BuildingType::Fortress && otherType != BuildingType::Watchtower)
                continue;
            if(gwb.calcDistance(pos, mil->getPos()) < getHardMinMilitarySpacing(type, otherType, frontline))
                return -1.0;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(!site)
                continue;
            const BuildingType otherType = site->getBuildingType();
            if(otherType != BuildingType::Fortress && otherType != BuildingType::Watchtower)
                continue;
            if(gwb.calcDistance(pos, site->getPos()) < getHardMinMilitarySpacing(type, otherType, frontline))
                return -1.0;
        }
        const unsigned trainingSlotMinSpacing = getHardMinMilitarySpacing(type, BuildingType::Fortress, frontline);
        for(const TrainingFortSlot& slot : trainingForts_)
        {
            if(slot.pos.isValid() && gwb.calcDistance(pos, slot.pos) < trainingSlotMinSpacing)
                return -1.0;
        }
        if(pendingReplacementTrainingPos_.has_value()
           && (hasFortressSiteAt(*pendingReplacementTrainingPos_)
               || findMilitaryFortressAt(*pendingReplacementTrainingPos_) != nullptr
               || (currentGF_ >= pendingReplacementTrainingGF_
                   && (currentGF_ - pendingReplacementTrainingGF_) < TRAINING_PIN_GRACE_GF))
           && gwb.calcDistance(pos, *pendingReplacementTrainingPos_) < trainingSlotMinSpacing)
        {
            return -1.0;
        }

        double score = (type == BuildingType::Fortress) ? 185.0 : 145.0;
        score += static_cast<double>(GOLD_DEFENSE_COVER_RADIUS + 2u - bestAnchorDist) * 9.0;
        score += std::min(40.0, static_cast<double>(coveredAnchors) * 18.0);
        if(borderVal > 0)
            score += std::min(24.0, static_cast<double>(borderVal) * 0.7);
        const unsigned enemyMilDist = getLandDistanceToEnemyMilitary(pos);
        if(enemyMilDist <= 30u)
            score += static_cast<double>(31u - enemyMilDist) * 0.8;
        return score;
    }

    // Dauerhaftes Wachturm-Verteidigungsnetz (auch im Landesinneren/Grenzsaum mit >= 15 Feldern Abstand zu Burgen/Tuerme)
    if(role == MilitaryRole::TerritoryDefenseWatchtower)
    {
        if(type != BuildingType::Watchtower)
            return -1.0;
        if(isNearAnyFarm(pos, 3))
            return -1.0;
        if(countOwnStrongholdsNear(pos, WATCHTOWER_GRID_MIN_SPACING, true) > 0u)
            return -1.0;
        if(const nobHQ* hq = aii.getHeadquarter(); hq && gwb.calcDistance(pos, hq->getPos()) < 8u)
            return -1.0;
        for(const TrainingFortSlot& slot : trainingForts_)
        {
            if(slot.pos.isValid() && gwb.calcDistance(pos, slot.pos) < 8u)
                return -1.0;
        }

        ensureTickTerritoryWatchtowerContext();
        unsigned uncoveredAnchors = 0u;
        for(const auto& [anchorPos, weight] : tickCtx_.uncoveredTerritoryWatchtowerAnchors)
        {
            if(gwb.calcDistance(pos, anchorPos) <= WATCHTOWER_GRID_COVER_RADIUS)
                uncoveredAnchors += weight;
        }

        if(uncoveredAnchors == 0u && borderVal <= 0 && !approachingEnemy)
            return -1.0;

        double score = 90.0;
        if(frontline)
            score += 35.0;
        else if(approachingEnemy)
            score += 25.0;
        if(borderVal > 0)
            score += 18.0 + std::min(25.0, static_cast<double>(borderVal) * 0.6);
        score += std::min(48.0, static_cast<double>(uncoveredAnchors) * 14.0);
        return score;
    }

    if(role == MilitaryRole::BorderStronghold && !approachingEnemy)
        return -1.0;

    const double mountainBonus =
      (role != MilitaryRole::BorderStronghold) ? evaluateMountainExpansionBonus(pos, eco) : 0.0;
    if(role == MilitaryRole::MountainExpansion && mountainBonus <= 15.0)
        return -1.0;

    // Direkt an steilen Bergflanken kann Borderland 0 sein, obwohl unerschlossene Minenfelder im Radius liegen
    const bool claimsMountainDirectly = (role == MilitaryRole::MountainExpansion && mountainBonus >= 80.0);
    if(!approachingEnemy && borderVal <= 0 && !claimsMountainDirectly)
        return -1.0;

    // Sperrzone nach eigenem Abriss: im Frieden (und fuer Baracken/Wachstuben generell ausser an akuter Front
    // oder bei unbesetztem Goldschild im Einflussradius) nicht nahe einer kuerzlich abgerissenen Position erneut bauen
    const bool isSmallMil = (type == BuildingType::Barracks || type == BuildingType::Guardhouse);
    const bool isPeacefulExpansion =
      (role == MilitaryRole::AllDirectionExpansion || role == MilitaryRole::MountainExpansion
       || role == MilitaryRole::Any);
    const bool checkDemolishCooldown =
      !demolishedMilitaryCooldown_.empty() && (isSmallMil || (isPeacefulExpansion && !approachingEnemy));
    if(checkDemolishCooldown)
    {
        bool bypassCooldown = false;
        if(isSmallMil)
        {
            if(frontline && (role == MilitaryRole::OffensiveExpansion || role == MilitaryRole::BorderStronghold))
            {
                bypassCooldown = true;
            } else
            {
                const unsigned milRadius = getMilitaryRadiusForType(type);
                for(const MapPoint gSign : getVisibleGoldSignPoints())
                {
                    if(gwb.calcDistance(pos, gSign) > milRadius)
                        continue;
                    const MapPoint se = gwb.getNeighbour(gSign, Direction::SouthEast);
                    const bool readyToMine =
                      aii.isOwnTerritory(gSign) && se.isValid() && aii.isOwnTerritory(se)
                      && (aii.isObjectTypeOnNode(gSign, NodalObjectType::Building)
                          || aii.isObjectTypeOnNode(gSign, NodalObjectType::Buildingsite)
                          || aii.getBuildingQuality(gSign) == BuildingQuality::Mine);
                    if(!readyToMine)
                    {
                        bypassCooldown = true;
                        break;
                    }
                }
            }
        }
        if(!bypassCooldown)
        {
            const unsigned width = gwb.getWidth();
            for(const auto& [dKey, dGF] : demolishedMilitaryCooldown_)
            {
                if(currentGF_ >= dGF && (currentGF_ - dGF) >= DEMOLISHED_MILITARY_COOLDOWN_GF)
                    continue;
                const MapPoint dPos(static_cast<MapCoord>(dKey % width), static_cast<MapCoord>(dKey / width));
                if(gwb.calcDistance(pos, dPos) <= DEMOLISHED_MILITARY_EXCLUSION_RADIUS)
                    return -1.0;
            }
        }
    }

    // Zweistufige Abstandsregeln: bei hochpriorisierter Gold-/Berg-Erschliessung weichere Strafe bis zum Engine-Mindestabstand 5
    const bool tightMountainPush = (role == MilitaryRole::MountainExpansion && mountainBonus >= 140.0);
    unsigned maxIdealDeficit = 0u;
    auto checkSpacing = [&](MapPoint otherPos, BuildingType otherType) -> bool {
        const unsigned dist = gwb.calcDistance(pos, otherPos);
        const unsigned hardMin = getHardMinMilitarySpacing(type, otherType, approachingEnemy);
        if(dist < hardMin)
            return false;
        const unsigned idealMin = getIdealMilitarySpacing(type, otherType, approachingEnemy);
        if(dist < idealMin)
            maxIdealDeficit = std::max(maxIdealDeficit, idealMin - dist);
        return true;
    };

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil && !checkSpacing(mil->getPos(), mil->getBuildingType()))
            return -1.0;
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && isMilitaryBuildingType(site->getBuildingType())
           && !checkSpacing(site->getPos(), site->getBuildingType()))
            return -1.0;
    }

    const double spacingPenalty = static_cast<double>(maxIdealDeficit) * (tightMountainPush ? 6.0 : 18.0);

    // Grenz-Festung gezielt an landseitig erreichbaren ungesicherten Front- UND Fruehwarn-Abschnitten platzieren (2A)
    if(role == MilitaryRole::BorderStronghold)
    {
        const bool isWatchtower = (type == BuildingType::Watchtower);
        const unsigned enemyMilLandDist = getLandDistanceToEnemyMilitary(pos);
        const unsigned enemyBorderLandDist = getLandDistanceToEnemyBorder(pos);

        if(isWatchtower)
        {
            // Wachtuerme ausschliesslich an akuter Frontlinie und niemals mitten im eigenen Gebiet setzen
            if(!frontline)
                return -1.0;
            if(borderVal <= 0 && enemyBorderLandDist > 10u && enemyMilLandDist > 18u)
                return -1.0;
            // Keine Doppelabdeckung neben bestehenden Burgen/Wachtuermen (inkl. Baustellen)
            if(countOwnStrongholdsNear(pos, BORDER_WATCHTOWER_COVER_RADIUS, true) > 0u)
                return -1.0;
        }

        ensureTickBorderStrongholdContext();

        unsigned minEnemyDist = std::numeric_limits<unsigned>::max();
        unsigned minUncoveredEnemyDist = std::numeric_limits<unsigned>::max();

        const unsigned maxEnemyCheckDist = isWatchtower ? 24u : EARLY_WARNING_MIL_LAND_DIST;
        const unsigned maxEnemyCoverDist = isWatchtower ? 24u : 34u;
        if(enemyMilLandDist <= maxEnemyCheckDist)
        {
            for(const ReachableEnemyInfo& enemyInfo : tickCtx_.borderStrongholdEnemies)
            {
                const unsigned d = gwb.calcDistance(pos, enemyInfo.pos);
                if(d < minEnemyDist)
                    minEnemyDist = d;
                const bool uncovered =
                  isWatchtower ? enemyInfo.uncoveredForWatchtower : enemyInfo.uncoveredForFortress;
                if(d <= maxEnemyCoverDist && uncovered && d < minUncoveredEnemyDist)
                    minUncoveredEnemyDist = d;
            }
        }

        bool coversUncoveredFront = (minUncoveredEnemyDist <= maxEnemyCoverDist);

        if(!coversUncoveredFront)
        {
            const unsigned coverRadius = isWatchtower ? BORDER_WATCHTOWER_COVER_RADIUS : BORDER_FORTRESS_COVER_RADIUS;
            const auto& uncoveredMils =
              isWatchtower ? tickCtx_.borderWatchtowerUncoveredOwnMils : tickCtx_.borderFortressUncoveredOwnMils;
            for(const MapPoint mPos : uncoveredMils)
            {
                if(gwb.calcDistance(pos, mPos) <= coverRadius)
                {
                    coversUncoveredFront = true;
                    break;
                }
            }
        }

        if(!coversUncoveredFront)
        {
            if(isWatchtower)
            {
                if(enemyBorderLandDist <= 15u
                   && countOwnStrongholdsNear(pos, BORDER_WATCHTOWER_COVER_RADIUS, true) == 0u)
                {
                    coversUncoveredFront = true;
                }
            } else if(enemyBorderLandDist <= EARLY_WARNING_BORDER_LAND_DIST
                      && countOwnFrontFortressesNear(pos, BORDER_FORTRESS_COVER_RADIUS) == 0u)
            {
                coversUncoveredFront = true;
            }
        }

        if(!coversUncoveredFront)
            return -1.0;

        // In der reinen Fruehwarn-Zone (noch nicht akut Front) moeglichst weit vorn Richtung Feind bauen
        if(!frontline && borderVal <= 0 && enemyMilLandDist > 28u && enemyBorderLandDist > 18u)
            return -1.0;

        double score = static_cast<double>(std::max(0, borderVal)) * 0.75 + 65.0 - spacingPenalty;
        if(type == BuildingType::Fortress)
            score += 75.0;
        else if(type == BuildingType::Watchtower)
            score += 30.0;

        if(frontline)
            score += 22.0; // Akute Frontabschnitte vor reinen Fruehwarn-Abschnitten absichern

        if(minUncoveredEnemyDist <= 34u)
            score += static_cast<double>(36u - minUncoveredEnemyDist) * 2.8;
        if(minEnemyDist <= 36u)
            score += static_cast<double>(38u - minEnemyDist) * 1.4;
        if(enemyBorderLandDist <= EARLY_WARNING_BORDER_LAND_DIST)
            score += static_cast<double>(EARLY_WARNING_BORDER_LAND_DIST + 1u - enemyBorderLandDist) * 2.4;

        return score;
    }

    const double rawOffensiveBonus =
      (role == MilitaryRole::OffensiveExpansion || role == MilitaryRole::AllDirectionExpansion
       || role == MilitaryRole::Any)
        ? evaluateOffensiveExpansionBonus(pos)
        : 0.0;
    if(role == MilitaryRole::OffensiveExpansion && (borderVal <= 0 || rawOffensiveBonus < 20.0))
        return -1.0;

    const double offensiveBonus =
      (role == MilitaryRole::OffensiveExpansion) ? rawOffensiveBonus : (rawOffensiveBonus * 0.30);

    // 1C: Falls eine Ausbildungsburg gebraucht wird, aber nirgends ein Castle-Platz liegt,
    //     gezielt Richtung offener, flacher Wiesen expandieren, um den ersten Burg-Bauplatz freizulegen
    const double openMeadowBonus =
      (wantsTrainingFortress(eco) && !hasDedicatedTrainingFortressOrSite() && !hasAnyCastleSpot()
       && (role == MilitaryRole::AllDirectionExpansion || role == MilitaryRole::Any
           || role == MilitaryRole::MountainExpansion))
        ? evaluateOpenMeadowExpansionBonus(pos)
        : 0.0;

    // Bei engem Abstand (unterhalb Idealabstand) nur bauen, wenn nennenswertes Neuland, Bergzugang oder Frontvorstoss
    if(maxIdealDeficit > 0u && borderVal < 15 && mountainBonus <= 25.0 && offensiveBonus < 35.0
       && openMeadowBonus < 45.0)
    {
        return -1.0;
    }

    double landGainBonus = 0.0;
    if(isSmallMil && role != MilitaryRole::BorderStronghold)
    {
        const ExpansionGainEstimate gain = estimateNewClaimedTerritory(pos, type);
        const unsigned totalNewPotential = gain.newVisibleWalkable + gain.newInvisible;

        if(role == MilitaryRole::AllDirectionExpansion || role == MilitaryRole::Any)
        {
            if(gain.newVisibleWalkable < 5u || totalNewPotential < 12u)
                return -1.0;
        } else if(role == MilitaryRole::MountainExpansion)
        {
            if(gain.newMountainTargets == 0u && (gain.newVisibleWalkable < 5u || totalNewPotential < 12u))
                return -1.0;
        } else if(role == MilitaryRole::OffensiveExpansion && !frontline)
        {
            if(gain.newVisibleWalkable < 4u || totalNewPotential < 10u)
                return -1.0;
        }

        auto violatesFortShadow = [&](MapPoint fortPos, bool isFinished) -> bool {
            if(gwb.calcDistance(pos, fortPos) > 10u)
                return false;
            if(!frontline)
                return !(role == MilitaryRole::MountainExpansion && gain.newMountainTargets >= 1u);
            if(!isFinished)
                return false;
            const bool strictlyCloserToEnemy =
              (getLandDistanceToEnemyMilitary(pos) < getLandDistanceToEnemyMilitary(fortPos))
              || (getLandDistanceToEnemyBorder(pos) < getLandDistanceToEnemyBorder(fortPos));
            return !(strictlyCloserToEnemy && gain.newVisibleWalkable >= 4u);
        };

        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(!mil || mil->getBuildingType() != BuildingType::Fortress || isTrainingFortress(mil))
                continue;
            if(violatesFortShadow(mil->getPos(), !mil->isNewBuilt()))
                return -1.0;
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(!site || site->getBuildingType() != BuildingType::Fortress || isTrainingFortressPos(site->getPos()))
                continue;
            if(violatesFortShadow(site->getPos(), false))
                return -1.0;
        }

        landGainBonus =
          std::min(50.0, static_cast<double>(gain.newVisibleWalkable) * 1.4 + static_cast<double>(gain.newInvisible) * 0.5);
    }

    const double directionalBonus =
      (role == MilitaryRole::AllDirectionExpansion || role == MilitaryRole::Any)
        ? evaluateDirectionalExpansionBonus(pos)
        : 0.0;

    double score = static_cast<double>(std::max(0, borderVal)) * 0.95 + 100.0 + mountainBonus + offensiveBonus
                   + directionalBonus + openMeadowBonus + landGainBonus - spacingPenalty;

    if(type == BuildingType::Fortress)
    {
        if(frontline || (role == MilitaryRole::OffensiveExpansion && approachingEnemy))
            score += 55.0;
        else
            return -1.0; // Burgen im Hinterland nur als dedizierte Ausbildungsburg
    } else if(type == BuildingType::Watchtower)
    {
        return -1.0; // Wachtuerme ausschliesslich als BorderStronghold-Fallback an akuter Front zulassen
    } else if(type == BuildingType::Guardhouse
              && (role == MilitaryRole::OffensiveExpansion || role == MilitaryRole::MountainExpansion))
    {
        score += 16.0;
    } else if(frontline)
    {
        score -= 10.0;
    }

    return score;
}

// ============================================================================
// 6. MILITAER-, MUENZ- & ANGRIFFSSTEUERUNG
// ============================================================================

void SmartFairAI::applyBuildOrderIfNeeded(unsigned currentGF, bool prioritizeSawmill)
{
    if(buildOrderApplied_ && buildOrderSawmillEmergency_ == prioritizeSawmill
       && buildOrderWeaponFocus_ == allGeneralsWeaponFocus_)
        return;

    // Eigene Baureihenfolge aktivieren: Minen (insb. Goldmine, im Waffenfokus Kohle/Eisen/Waffen), Muenzpraegerei,
    // Burgen und Baustoff-Basis erhalten von der Engine vorrangig Bretter & Steine gegenueber Nebenbaustellen.
    // Im Saegewerk-Notfall rutscht BuildingType::Sawmill dynamisch auf absoluten Platz 1 (Index 0).
    constexpr std::array<BuildingType, 28> normalPriorityPrefix = {
      BuildingType::GoldMine,       BuildingType::CoalMine,       BuildingType::IronMine,
      BuildingType::Mint,           BuildingType::Fortress,       BuildingType::Watchtower,
      BuildingType::Woodcutter,     BuildingType::Sawmill,        BuildingType::Quarry,
      BuildingType::Metalworks,     BuildingType::Farm,           BuildingType::Ironsmelter,
      BuildingType::Armory,         BuildingType::Fishery,        BuildingType::Hunter,
      BuildingType::Mill,           BuildingType::Bakery,         BuildingType::PigFarm,
      BuildingType::Slaughterhouse, BuildingType::Well,           BuildingType::GraniteMine,
      BuildingType::Storehouse,     BuildingType::Catapult,       BuildingType::Brewery,
      BuildingType::Guardhouse,     BuildingType::Barracks,       BuildingType::Forester,
      DONKEY_BREEDER_TYPE,
    };

    constexpr std::array<BuildingType, 28> weaponPriorityPrefix = {
      BuildingType::CoalMine,       BuildingType::IronMine,       BuildingType::Ironsmelter,
      BuildingType::Armory,         BuildingType::Brewery,        BuildingType::GoldMine,
      BuildingType::Mint,           BuildingType::Fortress,       BuildingType::Watchtower,
      BuildingType::Woodcutter,     BuildingType::Sawmill,        BuildingType::Quarry,
      BuildingType::Metalworks,     BuildingType::Farm,           BuildingType::Fishery,
      BuildingType::Hunter,         BuildingType::Mill,           BuildingType::Bakery,
      BuildingType::PigFarm,        BuildingType::Slaughterhouse, BuildingType::Well,
      BuildingType::Storehouse,     BuildingType::Catapult,       BuildingType::Guardhouse,
      BuildingType::Barracks,       BuildingType::Forester,       DONKEY_BREEDER_TYPE,
      BuildingType::GraniteMine,
    };

    const auto& priorityPrefix = allGeneralsWeaponFocus_ ? weaponPriorityPrefix : normalPriorityPrefix;

    const BuildOrders standardOrder = GamePlayer::getStandardBuildOrder();
    BuildOrders desiredOrder{};
    size_t writeIdx = 0u;

    const auto containsInRange = [](const BuildOrders& arr, size_t count, BuildingType bt) {
        for(size_t i = 0u; i < count; ++i)
        {
            if(arr[i] == bt)
                return true;
        }
        return false;
    };

    if(prioritizeSawmill && writeIdx < desiredOrder.size()
       && containsInRange(standardOrder, standardOrder.size(), BuildingType::Sawmill))
    {
        desiredOrder[writeIdx++] = BuildingType::Sawmill;
    }

    for(const BuildingType bt : priorityPrefix)
    {
        if(writeIdx >= desiredOrder.size())
            break;
        if(containsInRange(standardOrder, standardOrder.size(), bt) && !containsInRange(desiredOrder, writeIdx, bt))
            desiredOrder[writeIdx++] = bt;
    }

    for(const BuildingType bt : standardOrder)
    {
        if(writeIdx >= desiredOrder.size())
            break;
        if(!containsInRange(desiredOrder, writeIdx, bt))
            desiredOrder[writeIdx++] = bt;
    }

    if(writeIdx != desiredOrder.size())
        return;

    if(aii.ChangeBuildOrder(true, desiredOrder))
    {
        buildOrderApplied_ = (currentGF > 0u);
        buildOrderSawmillEmergency_ = prioritizeSawmill;
        buildOrderWeaponFocus_ = allGeneralsWeaponFocus_;
    }
}

void SmartFairAI::applyMilitarySettingsIfNeeded(unsigned currentGF)
{
    if(militarySettingsApplied_ && currentGF >= lastMilitarySettingsGF_
       && (currentGF - lastMilitarySettingsGF_) < MILITARY_SETTINGS_REAPPLY_GF)
    {
        return;
    }

    // 0: Rang (10 = starke Soldaten zuerst -> Generaele & hohe Raenge bevorzugen)
    // 1: Verteidigerstaerke (5 = maximal)
    // 2: Ausfaelle / aggressive Verteidiger (3 = moderat)
    // 3: Angreifer-Quote (5 = maximal)
    // 4: Inland/Far (8 = 100%), 5: Mid (8 = 100%), 6: Harbor (8 = 100%), 7: Near/Grenze (8 = 100%)
    const MilitarySettings desiredSettings = {10u, 5u, 3u, 5u, 8u, 8u, 8u, 8u};
    if(aii.ChangeMilitary(desiredSettings))
    {
        militarySettingsApplied_ = (currentGF > 0u);
        lastMilitarySettingsGF_ = currentGF;
    }
}

void SmartFairAI::enforceGoldPolicy(unsigned currentGF)
{
    updateTrainingFortress();

    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    const bool trainingPipelineActive = hasActiveTrainingPipeline();

    std::unordered_set<unsigned> currentOwnedKeys;

    // Exklusive Goldsteuerung auf jedem NWF-Tick:
    // Nur die fest gepinnten Ausbildungsburgen duerfen Gold erhalten; alle anderen Militaergebaeude
    // (inkl. Neubauten, Tuerme, Wachstuben und Front-Burgen) bekommen sofort die Goldsperre.
    // Zusaetzlich werden frisch eroberte / neu besetzte Gebaeude bei aktiver Ausbildungs-Pipeline
    // sofort fuer niedrige Raenge gesperrt, damit sie vor dem naechsten 50-GF-Tick keine Söldner abrufen.
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;

        const unsigned key = encode(mil->getPos());
        const bool isTraining = isTrainingFortress(mil);
        const bool allowGold = isTraining;

        if(mil->isGoldDisabled() == allowGold)
        {
            const auto cdIt = coinCmdCooldown_.find(key);
            if(cdIt == coinCmdCooldown_.end() || (currentGF - cdIt->second) >= COIN_CMD_COOLDOWN_GF)
            {
                aii.SetCoinsAllowed(mil, allowGold);
                coinCmdCooldown_[key] = currentGF;
            }
        } else
        {
            coinCmdCooldown_.erase(key);
        }

        if(mil->isNewBuilt())
            continue;

        if(mil->isBeingCaptured())
        {
            if(trainingPipelineActive && !isTraining)
            {
                std::array<unsigned, 5> byRank = {0u, 0u, 0u, 0u, 0u};
                for(const nofPassiveSoldier& soldier : mil->getTroops())
                    ++byRank[std::min(4u, static_cast<unsigned>(soldier.getRank()))];
                setBuildingTroopLimits(mil, {byRank[0], byRank[1], byRank[2], byRank[3], mil->getMaxTroopsCt()});
            }
            continue;
        }

        currentOwnedKeys.insert(key);
        if(knownOwnedMilitary_.find(key) == knownOwnedMilitary_.end())
        {
            if(trainingPipelineActive && !isTraining)
            {
                std::array<unsigned, 5> byRank = {0u, 0u, 0u, 0u, 0u};
                for(const nofPassiveSoldier& soldier : mil->getTroops())
                    ++byRank[std::min(4u, static_cast<unsigned>(soldier.getRank()))];
                setBuildingTroopLimits(mil, {byRank[0], byRank[1], byRank[2], byRank[3], mil->getMaxTroopsCt()});
            }
            // Sofortige Truppen-Neuberechnung & Strassen-Wiederanbindung im selben NWF-Tick
            // (entscheidend nach Rueckeroberung fuer schnellen Minen-Wiederaufbau)
            nextMilitaryManageGF_ = std::min(nextMilitaryManageGF_, currentGF);
            nextConnectGF_ = std::min(nextConnectGF_, currentGF);

            const MapPoint milPos = mil->getPos();
            bool clearedUnreach = false;
            for(auto uIt = tempUnreachableCooldown_.begin(); uIt != tempUnreachableCooldown_.end();)
            {
                const MapPoint uPos(static_cast<MapCoord>(uIt->first % width),
                                    static_cast<MapCoord>(uIt->first / width));
                if(uPos.isValid() && gwb.calcDistance(milPos, uPos) <= 16u)
                {
                    uIt = tempUnreachableCooldown_.erase(uIt);
                    clearedUnreach = true;
                } else
                {
                    ++uIt;
                }
            }
            if(clearedUnreach)
            {
                reservedTrainingCastleSpotsValid_ = false;
                mainRoadSplitPointsValid_ = false;
                validSiteMemo_.clear();
            }
            for(auto bIt = blockedSiteCooldown_.begin(); bIt != blockedSiteCooldown_.end();)
            {
                const MapPoint bPos(static_cast<MapCoord>(bIt->first % width),
                                    static_cast<MapCoord>(bIt->first / width));
                if(bPos.isValid() && gwb.calcDistance(milPos, bPos) <= 16u)
                    bIt = blockedSiteCooldown_.erase(bIt);
                else
                    ++bIt;
            }
            nextPlanGF_ = std::min(nextPlanGF_, currentGF);

            bool clearedGeoHistory = false;
            for(auto gIt = geologistCallHistory_.begin(); gIt != geologistCallHistory_.end();)
            {
                const MapPoint gPos(static_cast<MapCoord>(gIt->first % width),
                                    static_cast<MapCoord>(gIt->first / width));
                if(gPos.isValid() && gwb.calcDistance(milPos, gPos) <= 14u)
                {
                    gIt = geologistCallHistory_.erase(gIt);
                    clearedGeoHistory = true;
                } else
                {
                    ++gIt;
                }
            }
            if(clearedGeoHistory)
                nextGeologistGF_ = std::min(nextGeologistGF_, currentGF);

            for(const auto& [lostKey, spot] : lostMineSpots_)
            {
                (void)lostKey;
                if(spot.pos.isValid() && gwb.calcDistance(milPos, spot.pos) <= 16u)
                {
                    nextPlanGF_ = std::min(nextPlanGF_, currentGF);
                    nextGeologistGF_ = std::min(nextGeologistGF_, currentGF);
                    break;
                }
            }
        }
    }

    knownOwnedMilitary_ = std::move(currentOwnedKeys);

    for(auto it = coinCmdCooldown_.begin(); it != coinCmdCooldown_.end();)
    {
        if((currentGF - it->second) >= 200u)
            it = coinCmdCooldown_.erase(it);
        else
            ++it;
    }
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

    std::array<unsigned, 5> freeByRank = eco.hqByRank;
    const bool trainingPipelineActive = hasActiveTrainingPipeline();
    const bool producingRecruits =
      (eco.armories > 0u && eco.breweries > 0u) || (eco.hqSwords > 0u && eco.hqShields > 0u && eco.beer > 0u);

    // ------------------------------------------------------------------------
    // Hilfsfunktionen & Abriss ueberfluessiger Militaergebaeude (max. 1/Tick)
    // ------------------------------------------------------------------------
    auto hasFinishedOtherFortressNear = [&](const nobMilitary* self, unsigned radius, bool requireFront) -> bool {
        if(!self)
            return false;
        const MapPoint selfPos = self->getPos();
        for(const nobMilitary* other : aii.getMilitaryBuildings())
        {
            if(!other || other == self || isTrainingFortress(other) || other->isNewBuilt() || other->isBeingCaptured())
                continue;
            if(other->getBuildingType() != BuildingType::Fortress)
                continue;
            if(requireFront && !isFrontlineBuilding(other->getPos()))
                continue;
            if(gwb.calcDistance(selfPos, other->getPos()) <= radius)
                return true;
        }
        return false;
    };

    auto hasCloserOrEqualFrontFortressNear = [&](const nobMilitary* self, unsigned radius) -> bool {
        if(!self)
            return false;
        const MapPoint selfPos = self->getPos();
        const unsigned selfEnemyDist =
          std::min(getLandDistanceToEnemyMilitary(selfPos), getLandDistanceToEnemyBorder(selfPos));
        const unsigned selfKey = encode(selfPos);

        for(const nobMilitary* other : aii.getMilitaryBuildings())
        {
            if(!other || other == self || isTrainingFortress(other) || other->isNewBuilt() || other->isBeingCaptured())
                continue;
            if(other->getBuildingType() != BuildingType::Fortress || !isFrontlineBuilding(other->getPos()))
                continue;
            if(gwb.calcDistance(selfPos, other->getPos()) > radius)
                continue;

            const unsigned otherEnemyDist =
              std::min(getLandDistanceToEnemyMilitary(other->getPos()), getLandDistanceToEnemyBorder(other->getPos()));
            if(otherEnemyDist < selfEnemyDist || (otherEnemyDist == selfEnemyDist && encode(other->getPos()) < selfKey))
                return true;
        }
        return false;
    };

    const bool activeFront = hasActiveReachableFront();
    const unsigned totalFrontForts = countFrontFortresses(false);
    const unsigned maxFrontForts = getMaxFrontFortresses(eco);
    const nobMilitary* bestToDemolish = nullptr;
    unsigned bestDemolishPriority = 0u;

    for(auto it = demolishedMilitaryCooldown_.begin(); it != demolishedMilitaryCooldown_.end();)
    {
        if(currentGF >= it->second && (currentGF - it->second) >= DEMOLISHED_MILITARY_COOLDOWN_GF)
            it = demolishedMilitaryCooldown_.erase(it);
        else
            ++it;
    }

    std::unordered_set<unsigned> liveMilKeys;
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const unsigned mKey = encode(mil->getPos());
        liveMilKeys.insert(mKey);
        if(!mil->isNewBuilt())
            militaryFirstSeenGF_.emplace(mKey, currentGF);
    }
    for(auto it = militaryFirstSeenGF_.begin(); it != militaryFirstSeenGF_.end();)
    {
        if(liveMilKeys.find(it->first) == liveMilKeys.end())
            it = militaryFirstSeenGF_.erase(it);
        else
            ++it;
    }

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || isTrainingFortress(mil) || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;
        if(!mil->isDemolitionAllowed())
            continue;

        const MapPoint pos = mil->getPos();
        const BuildingType bt = mil->getBuildingType();
        const bool frontline = isFrontlineBuilding(pos);
        const unsigned frontDist = distanceToNearestOwnFrontline(pos);
        const unsigned enemyLandDist = getLandDistanceToEnemyMilitary(pos);
        const bool onOuterBorder = (getBorderlandValue(pos) > 0);
        const auto ageIt = militaryFirstSeenGF_.find(encode(pos));
        const unsigned milAge =
          (ageIt != militaryFirstSeenGF_.end() && currentGF >= ageIt->second) ? (currentGF - ageIt->second) : 0u;

        bool shouldDemolish = false;
        unsigned priority = 0u;

        if(bt == BuildingType::Fortress)
        {
            // Ueberfluessige (insb. vom Gegner eingenommene) Burgen im Cluster, ueber dem Burgen-Cap
            // oder im Hinterland gezielt abbauen -> spart bis zu 9 Soldaten/Generaele pro Burg.
            // Ausnahme: die jeweils vorderste praeventive Fruehwarn-Grenzburg Richtung gesichtetem Feind bleibt stehen.
            const bool earlyWarningFort = !frontline && isForwardEarlyWarningFortress(mil);
            const bool clusteredFrontFort = frontline && hasCloserOrEqualFrontFortressNear(mil, 12u);
            const bool overCapFort = (totalFrontForts > maxFrontForts)
                                     && ((!frontline && !earlyWarningFort && hasFinishedOtherFortressNear(mil, 18u, false))
                                         || (frontline && hasCloserOrEqualFrontFortressNear(mil, 18u)));
            const bool deepBackland = !frontline && !earlyWarningFort && frontDist > 12u && enemyLandDist > 20u;
            const bool duplicateBacklandFort =
              !frontline && !earlyWarningFort && hasFinishedOtherFortressNear(mil, 16u, false);
            const bool peaceInteriorFort = !activeFront && !frontline && !earlyWarningFort && !onOuterBorder;

            if(clusteredFrontFort || overCapFort)
            {
                shouldDemolish = true;
                priority = 500u + mil->getNumTroops() * 10u + std::min(enemyLandDist, 40u);
            } else if(deepBackland || duplicateBacklandFort || peaceInteriorFort)
            {
                shouldDemolish = true;
                priority = 420u + mil->getNumTroops() * 10u;
            }
        } else if(bt == BuildingType::Watchtower)
        {
            // Wachtuerme bilden das dauerhafte territoriale Verteidigungsnetz und werden niemals abgerissen
            // (verhindert Materialverschwendung und schuetzt das Hinterland vor Durchbruechen).
        } else
        {
            // Baracken & Wachstuben: nur im echten Landesinneren (!onOuterBorder), wenn komplett nutzlos (isUseless)
            // oder direkt im Schatten einer fertigen Burg abbauen -> verhindert Bau-Abriss-Schleifen an der Aussengrenze
            const bool redundantAtFrontFort = frontline && hasFinishedOtherFortressNear(mil, 10u, true);
            const bool redundantAtBacklandFort = !frontline && hasFinishedOtherFortressNear(mil, 10u, false);
            const bool trulyInterior = !frontline && (mil->isUseless() || redundantAtBacklandFort || !onOuterBorder);
            const bool frontRedundantAllowed =
              redundantAtFrontFort && (milAge >= 250u) && (mil->isUseless() || hasCloserOrEqualFrontFortressNear(mil, 10u));
            const bool interiorAllowed = trulyInterior && (milAge >= MILITARY_MIN_AGE_BEFORE_DEMOLISH_GF);
            if(interiorAllowed || frontRedundantAllowed)
            {
                shouldDemolish = true;
                priority = (frontRedundantAllowed ? 260u : 200u) + mil->getNumTroops() * 10u;
            }
        }

        if(shouldDemolish && priority > bestDemolishPriority && canSafelyDemolishMilitary(mil))
        {
            bestDemolishPriority = priority;
            bestToDemolish = mil;
        }
    }

    // Hoechstens 1 Militaergebaeude pro Tick abreissen, damit Grenzen & HQ-Verbindungen sauber neu berechnet werden
    if(bestToDemolish)
    {
        const MapPoint demolishedPos = bestToDemolish->getPos();
        const noFlag* flag = bestToDemolish->getFlag();
        aii.DestroyBuilding(bestToDemolish);
        if(flag && countFlagRoutes(flag) <= 1)
            aii.DestroyFlag(flag);
        demolishedMilitaryCooldown_[encode(demolishedPos)] = currentGF;
        militaryFirstSeenGF_.erase(encode(demolishedPos));
        landBfsCacheValid_ = false;
    }

    struct ManagedMilitary
    {
        const nobMilitary* mil;
        bool frontline;
        bool earlyWarning;
        unsigned cap;
        unsigned targetCount;
        std::array<unsigned, 5> byRank;
        unsigned totalTroops;
    };

    std::vector<ManagedMilitary> others;
    unsigned frontGeneralDeficit = 0u;
    unsigned frontNonGeneralsCount = 0u;
    const bool concentrateToFront =
      activeFront && (getFrontStagnationGF() >= ATTACK_STALEMATE_CONCENTRATE_GF || isDepletedEndgame());

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || isTrainingFortress(mil) || mil == bestToDemolish || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;

        const MapPoint pos = mil->getPos();
        const BuildingType bt = mil->getBuildingType();
        const bool frontline = isFrontlineBuilding(pos);
        const bool earlyWarning =
          !concentrateToFront && !frontline
          && ((bt == BuildingType::Fortress && isForwardEarlyWarningFortress(mil))
              || (bt == BuildingType::Watchtower && isApproachingEnemyZone(pos)));
        const unsigned frontDist = distanceToNearestOwnFrontline(pos);
        const unsigned cap = mil->getMaxTroopsCt();
        unsigned targetCount = 1u;

        if(frontline)
        {
            if(bt == BuildingType::Fortress && hasCloserOrEqualFrontFortressNear(mil, 10u))
                targetCount = std::min(cap, 3u); // Redundante Front-Burg (z.B. Korridor-Halter) drosseln
            else if(bt == BuildingType::Watchtower && hasFinishedOtherFortressNear(mil, 9u, true))
                targetCount = std::min(cap, 3u);
            else if((bt == BuildingType::Barracks || bt == BuildingType::Guardhouse)
                    && hasFinishedOtherFortressNear(mil, 9u, true))
                targetCount = 1u;
            else
                targetCount = cap;
        } else if(concentrateToFront)
        {
            // Im Patt oder Endspiel alle Hinterland-/Fruehwarn-Reserven auf 1 Wachposten drosseln,
            // damit die uebrigen Soldaten an die akute Front nachruecken
            targetCount = 1u;
        } else if(bt == BuildingType::Fortress)
        {
            if(earlyWarning)
            {
                // Fruehwarn-Grenzburg: gestaffelte Bereitschafts-Besatzung (4-5 Soldaten),
                // schaltet automatisch auf volle 9 Soldaten hoch, sobald Feind auf Frontdistanz heranrueckt
                const unsigned eMilDist = getLandDistanceToEnemyMilitary(pos);
                const unsigned eBorDist = getLandDistanceToEnemyBorder(pos);
                const bool closeWarning = (eMilDist <= 30u || eBorDist <= 19u);
                targetCount = std::min(cap, closeWarning ? 5u : 4u);
            } else
            {
                // Nur in 2. Reihe direkt hinter einer aktiven Front eine kleine Reserve halten;
                // im tiefen/friedlichen Hinterland auf 1 Soldaten drosseln, damit Generaele fuer Front & Angriff frei sind
                targetCount = (activeFront && frontDist <= 14u) ? std::min(cap, 3u) : 1u;
            }
        } else if(bt == BuildingType::Watchtower)
        {
            if(earlyWarning)
                targetCount = std::min(cap, 4u);
            else if(activeFront && frontDist <= 18u)
                targetCount = std::min(cap, 3u);
            else
                targetCount = (!activeFront && eco.hqGenerals >= 6u) ? 2u : 1u;
        } else
        {
            targetCount = (activeFront && frontDist <= 10u) ? std::min(cap, 2u) : 1u;
        }

        std::array<unsigned, 5> byRank = {0u, 0u, 0u, 0u, 0u};
        unsigned totalTroops = 0u;
        for(const nofPassiveSoldier& soldier : mil->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++byRank[rank];
            ++totalTroops;
        }

        if(frontline || earlyWarning)
        {
            if(targetCount > byRank[4])
                frontGeneralDeficit += (targetCount - byRank[4]);
            frontNonGeneralsCount += (totalTroops - byRank[4]);
        }

        others.push_back({mil, frontline, earlyWarning, cap, targetCount, byRank, totalTroops});
    }

    // ------------------------------------------------------------------------
    // A) Ausbildungsburgen: fertige Generaele aktiv an die Front pushen und
    //    dauerhaft Trainingsplaetze fuer nachrueckende Söldner/Gefreite offenhalten
    // ------------------------------------------------------------------------
    unsigned outgoingTrainingGenerals = 0u;
    unsigned trainingOpenSlots = 0u;
    unsigned remainingHqNonGenerals = eco.hqNonGenerals;

    for(TrainingFortSlot& slot : trainingForts_)
    {
        const nobMilitary* trainingFort = findMilitaryBuildingAt(slot.pos);
        if(!trainingFort || trainingFort->isNewBuilt() || trainingFort->isBeingCaptured())
            continue;

        const unsigned cap = trainingFort->getMaxTroopsCt();
        std::array<unsigned, 5> trainingByRank = {0u, 0u, 0u, 0u, 0u};
        unsigned currentNonGenerals = 0u;
        unsigned currentGenerals = 0u;
        for(const nofPassiveSoldier& soldier : trainingFort->getTroops())
        {
            const unsigned rank = std::min(4u, static_cast<unsigned>(soldier.getRank()));
            ++trainingByRank[rank];
            if(rank >= 4u)
                ++currentGenerals;
            else
                ++currentNonGenerals;
        }
        const unsigned currentTotal = currentNonGenerals + currentGenerals;
        const bool trainingFortThreatened = isTrainingFortressThreatened(trainingFort);
        const unsigned trainEnemyLandDist = getLandDistanceToEnemyMilitary(trainingFort->getPos());
        const unsigned rawDefenseMin =
          (trainEnemyLandDist <= 18u) ? ((cap >= 9u) ? 6u : ((cap >= 6u) ? 4u : 1u))
                                      : ((cap >= 9u) ? 4u : ((cap >= 6u) ? 3u : 1u));
        const unsigned maxDefenseCap = (cap >= 3u) ? (cap - 2u) : ((cap > 1u) ? 1u : 0u);
        const unsigned minDefenseGenerals = trainingFortThreatened ? std::min(rawDefenseMin, maxDefenseCap) : 0u;
        const bool holdActive = (currentGF < slot.rotationHoldUntilGF);

        const bool drainInactiveBacklandTrainingFort =
          concentrateToFront && !trainingFortThreatened
          && (!trainingPipelineActive
              || (!producingRecruits && currentNonGenerals == 0u && remainingHqNonGenerals == 0u
                  && frontNonGeneralsCount == 0u));

        const bool pushBacklandGenerals =
          !trainingFortThreatened
          && (frontGeneralDeficit > 0u || remainingHqNonGenerals > 0u || concentrateToFront
              || (trainingPipelineActive && (producingRecruits || frontNonGeneralsCount > 0u)));

        unsigned slotOutgoing = 0u;
        unsigned slotOpen = 0u;

        if(drainInactiveBacklandTrainingFort)
        {
            // Patt/Endspiel mit inaktiver Ausbildungsburg im Hinterland: bis auf 1 schwachen Wachposten
            // alle Soldaten (auch Nicht-Generaele) an die Front abziehen
            std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
            unsigned keepRank = 0u;
            for(unsigned r = 0u; r < 5u; ++r)
            {
                if(trainingByRank[r] > 0u)
                {
                    keepRank = r;
                    break;
                }
            }
            limits[keepRank] = 1u;
            slot.heldGeneralLimit = limits[4];
            slot.rotationHoldUntilGF = 0u;
            setBuildingTroopLimits(trainingFort, limits);

            const unsigned maxCanLeave = (currentTotal > 1u) ? (currentTotal - 1u) : 0u;
            const unsigned vacatedGenerals = (currentGenerals > limits[4]) ? (currentGenerals - limits[4]) : 0u;
            slotOutgoing = std::min(vacatedGenerals, maxCanLeave);
            slotOpen = 0u;
        } else if(pushBacklandGenerals)
        {
            // Sichere Hinterland-Ausbildungsburg: fertige Generaele sofort an HQ/Front abgeben
            // (Engine behaelt bei troops.size() == 1 stets mind. 1 Soldaten drin) und alle
            // freien Plaetze dauerhaft fuer Söldner/Gefreite offenhalten
            slot.heldGeneralLimit = 0u;
            slot.rotationHoldUntilGF = 0u;
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, 0u});

            const unsigned maxCanLeave = (currentTotal > 1u) ? (currentTotal - 1u) : 0u;
            slotOutgoing = std::min(currentGenerals, maxCanLeave);
            slotOpen = (cap > currentNonGenerals) ? (cap - currentNonGenerals) : 0u;

            unsigned reserveForTraining = std::min(remainingHqNonGenerals, slotOpen);
            remainingHqNonGenerals -= reserveForTraining;
            for(unsigned r = 0u; r < 4u && reserveForTraining > 0u; ++r)
            {
                const unsigned used = std::min(freeByRank[r], reserveForTraining);
                freeByRank[r] -= used;
                reserveForTraining -= used;
            }
        } else if(remainingHqNonGenerals > 0u
                  || (trainingFortThreatened && frontGeneralDeficit > 0u && currentGenerals > minDefenseGenerals))
        {
            const unsigned byCapacityKeep =
              (cap > currentNonGenerals + remainingHqNonGenerals)
                ? (cap - currentNonGenerals - remainingHqNonGenerals)
                : 0u;
            unsigned keepGenerals = byCapacityKeep;
            if(trainingFortThreatened && frontGeneralDeficit > 0u)
            {
                const unsigned afterFrontPush =
                  (currentGenerals > frontGeneralDeficit) ? (currentGenerals - frontGeneralDeficit) : 0u;
                keepGenerals = std::min(keepGenerals, afterFrontPush);
            }

            if(holdActive && remainingHqNonGenerals > 0u)
            {
                const unsigned additionalVacateKeep =
                  (currentGenerals > remainingHqNonGenerals) ? (currentGenerals - remainingHqNonGenerals) : 0u;
                keepGenerals = std::min(slot.heldGeneralLimit, additionalVacateKeep);
            }

            keepGenerals = std::clamp(keepGenerals, minDefenseGenerals, cap);
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, keepGenerals});

            if(keepGenerals < currentGenerals || holdActive)
            {
                slot.heldGeneralLimit = keepGenerals;
                slot.rotationHoldUntilGF = currentGF + TRAINING_ROTATION_HOLD_GF;
            }

            const unsigned maxCanLeave = (currentTotal > 1u) ? (currentTotal - 1u) : 0u;
            const unsigned vacated = (currentGenerals > keepGenerals) ? (currentGenerals - keepGenerals) : 0u;
            slotOutgoing = std::min(vacated, maxCanLeave);
            const unsigned maxTrainingSlots = (cap > keepGenerals) ? (cap - keepGenerals) : 0u;
            slotOpen = (maxTrainingSlots > currentNonGenerals) ? (maxTrainingSlots - currentNonGenerals) : 0u;

            unsigned reserveForTraining = std::min(remainingHqNonGenerals, slotOpen);
            remainingHqNonGenerals -= reserveForTraining;
            for(unsigned r = 0u; r < 4u && reserveForTraining > 0u; ++r)
            {
                const unsigned used = std::min(freeByRank[r], reserveForTraining);
                freeByRank[r] -= used;
                reserveForTraining -= used;
            }
        } else if(holdActive && currentTotal < cap)
        {
            // Waehrend des Anmarsches der Rekruten das General-Limit halten, damit Generaele nicht sofort umkehren
            const unsigned keepGenerals = std::clamp(slot.heldGeneralLimit, minDefenseGenerals, cap);
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, keepGenerals});
            const unsigned maxTrainingSlots = (cap > keepGenerals) ? (cap - keepGenerals) : 0u;
            slotOpen = (maxTrainingSlots > currentNonGenerals) ? (maxTrainingSlots - currentNonGenerals) : 0u;
        } else
        {
            // Keine wartenden Rekruten, kein Frontbedarf und keine aktive Pipeline -> Maximalbesetzung sichern
            slot.heldGeneralLimit = cap;
            slot.rotationHoldUntilGF = 0u;
            setBuildingTroopLimits(trainingFort, {cap, cap, cap, cap, cap});
        }

        outgoingTrainingGenerals += slotOutgoing;
        trainingOpenSlots += slotOpen;
    }

    // ------------------------------------------------------------------------
    // B) Uebrige Militaergebaeude:
    //    - Akute Front & Fruehwarn-Burgen erhalten vorrangig Generaele
    //    - Bei aktiver Ausbildungs-Pipeline bleiben Front-Slots fuer Generaele
    //      reserviert (Söldner gehen in die Ausbildungsburg statt an die Front)
    //    - Hinterland-Gebaeude ziehen keine Generaele von der Front ab
    // ------------------------------------------------------------------------
    std::stable_sort(others.begin(), others.end(), [](const ManagedMilitary& a, const ManagedMilitary& b) {
        if(a.frontline != b.frontline)
            return a.frontline > b.frontline;
        if(a.earlyWarning != b.earlyWarning)
            return a.earlyWarning > b.earlyWarning;
        if(a.targetCount != b.targetCount)
            return a.targetCount > b.targetCount;
        return a.cap > b.cap;
    });

    unsigned swapsThisTick = 0u;
    constexpr unsigned maxSwapsPerTick = 6u;
    unsigned remainingOutgoingGenerals = outgoingTrainingGenerals;

    for(const ManagedMilitary& entry : others)
    {
        const nobMilitary* mil = entry.mil;
        const MapPoint pos = mil->getPos();
        const unsigned key = encode(pos);
        const BuildingType bt = mil->getBuildingType();
        const bool frontline = entry.frontline;
        const bool earlyWarning = entry.earlyWarning;
        const unsigned targetCount = entry.targetCount;
        const unsigned maxAllowedPerRank = targetCount;
        const std::array<unsigned, 5>& byRank = entry.byRank;
        const unsigned totalTroops = entry.totalTroops;
        const unsigned emergencyMin =
          (bt == BuildingType::Fortress) ? std::min(targetCount, 3u) : std::min(targetCount, 2u);

        unsigned weakestPresent = 4u;
        for(unsigned r = 0u; r < 5u; ++r)
        {
            if(byRank[r] > 0u)
            {
                weakestPresent = r;
                break;
            }
        }

        const auto cdIt = frontRotationCooldown_.find(key);
        const bool offCooldown =
          (cdIt == frontRotationCooldown_.end() || (currentGF - cdIt->second) >= FRONT_ROTATION_COOLDOWN_GF);

        if(totalTroops < targetCount)
        {
            if(trainingPipelineActive)
            {
                if(!frontline && !earlyWarning)
                {
                    // Friedliches Hinterland: niemals Söldner wegschnappen und Generaele nur bei Ueberschuss nehmen
                    std::array<unsigned, 5> limits = byRank;
                    if(freeByRank[4] > 0u)
                    {
                        const unsigned take = std::min(freeByRank[4], targetCount - totalTroops);
                        freeByRank[4] -= take;
                        limits[4] = maxAllowedPerRank;
                    }
                    setBuildingTroopLimits(mil, limits);
                    continue;
                }

                // Akute Front / Fruehwarn-Burg: freie & aus der Ausbildungsburg anrueckende Generaele priorisieren
                unsigned remainingNeed = targetCount - totalTroops;
                const unsigned takeFreeGen = std::min(freeByRank[4], remainingNeed);
                freeByRank[4] -= takeFreeGen;
                remainingNeed -= takeFreeGen;

                const unsigned takeOutgoingGen = std::min(remainingOutgoingGenerals, remainingNeed);
                remainingOutgoingGenerals -= takeOutgoingGen;
                remainingNeed -= takeOutgoingGen;
                const unsigned generalsIncoming = takeFreeGen + takeOutgoingGen;

                std::array<unsigned, 5> limits = {byRank[0], byRank[1], byRank[2], byRank[3], maxAllowedPerRank};

                if(frontline && (totalTroops + generalsIncoming) < emergencyMin)
                {
                    // Nur fuer akute Notfall-Grundbesetzung (unter 2-3 Soldaten ohne verfuegbare Generaele)
                    // begrenzt niedrigere Raenge zulassen, niemals alle 9 Slots fuer Gefreite oeffnen
                    const unsigned emergencyNeed = emergencyMin - (totalTroops + generalsIncoming);
                    unsigned remEmergency = emergencyNeed;
                    unsigned minRankToAllow = 3u;
                    for(int r = 3; r >= 0; --r)
                    {
                        const unsigned ur = static_cast<unsigned>(r);
                        minRankToAllow = ur;
                        const unsigned take = std::min(freeByRank[ur], remEmergency);
                        freeByRank[ur] -= take;
                        remEmergency -= take;
                        if(remEmergency == 0u)
                            break;
                    }
                    if(remEmergency > 0u)
                        minRankToAllow = 0u;
                    for(unsigned r = minRankToAllow; r < 4u; ++r)
                        limits[r] = std::min(maxAllowedPerRank, byRank[r] + emergencyNeed);
                } else if(frontline && totalTroops >= emergencyMin && weakestPresent < 4u
                          && swapsThisTick < maxSwapsPerTick && offCooldown)
                {
                    // Auch bei halbvollen Frontgebaeuden sitzende Söldner/Gefreite aktiv in die Ausbildung schicken,
                    // sobald echte Generaele nachruecken oder genug Generaele zur Grundsicherung drinstehen
                    const unsigned safeSurplus = (totalTroops > emergencyMin) ? (totalTroops - emergencyMin) : 0u;
                    const unsigned maxEject =
                      (takeFreeGen > 0u) ? std::min(3u, (totalTroops > 1u ? totalTroops - 1u : 0u))
                                         : ((byRank[4] >= emergencyMin) ? std::min(3u, safeSurplus) : 0u);
                    const unsigned capacityForEject =
                      (takeFreeGen > 0u) ? std::max(takeFreeGen, trainingOpenSlots) : trainingOpenSlots;
                    const unsigned swapCount = std::min({byRank[weakestPresent], maxEject, capacityForEject});
                    if(swapCount > 0u)
                    {
                        limits[weakestPresent] = byRank[weakestPresent] - swapCount;
                        trainingOpenSlots = (trainingOpenSlots > swapCount) ? (trainingOpenSlots - swapCount) : 0u;
                        frontRotationCooldown_[key] = currentGF;
                        ++swapsThisTick;
                    }
                }

                setBuildingTroopLimits(mil, limits);
                continue;
            }

            // Ohne aktive Gold-Ausbildung: niedrigere Raenge nur sperren, wenn genuegend staerkere Reserven warten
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
            if(!frontline && !earlyWarning && (frontGeneralDeficit > 0u || trainingPipelineActive))
            {
                // Hinterland drosseln ohne Generaele aus dem HQ abzuziehen; bei Frontbedarf Generaele bevorzugt abgeben
                std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
                unsigned remKeep = targetCount;
                const int startRank =
                  (frontGeneralDeficit > 0u && byRank[4] > 0u && (totalTroops - byRank[4]) >= targetCount) ? 3 : 4;
                for(int r = startRank; r >= 0 && remKeep > 0u; --r)
                {
                    const unsigned ur = static_cast<unsigned>(r);
                    const unsigned keep = std::min(byRank[ur], remKeep);
                    limits[ur] = keep;
                    remKeep -= keep;
                }
                setBuildingTroopLimits(mil, limits);
                continue;
            }

            // Auf Zielstaerke mit moeglichst starken anwesenden Soldaten reduzieren
            std::array<unsigned, 5> limits = {0u, 0u, 0u, 0u, 0u};
            unsigned remKeep = targetCount;
            for(int r = 4; r >= 0 && remKeep > 0u; --r)
            {
                const unsigned ur = static_cast<unsigned>(r);
                const unsigned keep = std::min(byRank[ur], remKeep);
                limits[ur] = keep;
                remKeep -= keep;
            }
            if((frontline || earlyWarning) && byRank[4] < targetCount && freeByRank[4] > 0u)
            {
                --freeByRank[4];
                limits[4] = targetCount;
            }
            setBuildingTroopLimits(mil, limits);
            continue;
        }

        // Zielstaerke erreicht -> kontrollierte Rotation (Generaele an die Front, Söldner in die Ausbildungsburg)
        if(!frontline && !earlyWarning && (frontGeneralDeficit > 0u || trainingPipelineActive))
        {
            if(frontGeneralDeficit == 0u && freeByRank[4] > 0u && weakestPresent < 4u
               && swapsThisTick < maxSwapsPerTick && offCooldown)
            {
                std::array<unsigned, 5> limits = byRank;
                --freeByRank[4];
                limits[weakestPresent] = byRank[weakestPresent] - 1u;
                limits[4] = maxAllowedPerRank;
                setBuildingTroopLimits(mil, limits);
                frontRotationCooldown_[key] = currentGF;
                ++swapsThisTick;
                continue;
            }
            // Friedliches Hinterland zieht bei Frontbedarf / aktiver Ausbildung keine Generaele ab
            setBuildingTroopLimits(mil, byRank);
            continue;
        }

        if(trainingPipelineActive && (frontline || earlyWarning))
        {
            std::array<unsigned, 5> limits = {byRank[0], byRank[1], byRank[2], byRank[3], maxAllowedPerRank};

            if(weakestPresent < 4u && swapsThisTick < maxSwapsPerTick && offCooldown)
            {
                if(freeByRank[4] > 0u)
                {
                    const unsigned maxStep = std::min(3u, (totalTroops > 1u ? totalTroops - 1u : 1u));
                    const unsigned swapCount = std::min({freeByRank[4], byRank[weakestPresent], maxStep});
                    freeByRank[4] -= swapCount;
                    limits[weakestPresent] = byRank[weakestPresent] - swapCount;
                    frontRotationCooldown_[key] = currentGF;
                    ++swapsThisTick;
                } else if(frontline && byRank[4] >= emergencyMin && totalTroops > emergencyMin
                          && trainingOpenSlots > 0u)
                {
                    const unsigned safeSurplus = totalTroops - emergencyMin;
                    const unsigned swapCount = std::min({byRank[weakestPresent], safeSurplus, trainingOpenSlots, 3u});
                    if(swapCount > 0u)
                    {
                        limits[weakestPresent] = byRank[weakestPresent] - swapCount;
                        trainingOpenSlots -= swapCount;
                        frontRotationCooldown_[key] = currentGF;
                        ++swapsThisTick;
                    }
                }
            }

            // Niedrige Raenge bleiben gesperrt: marschieren Generaele zum Angriff aus, ruecken nur Generaele nach
            setBuildingTroopLimits(mil, limits);
            continue;
        }

        unsigned strongerAvailable = 0u;
        for(unsigned r = weakestPresent + 1u; r < 5u; ++r)
            strongerAvailable += freeByRank[r];

        if(weakestPresent < 4u && strongerAvailable > 0u && swapsThisTick < maxSwapsPerTick && offCooldown)
        {
            const unsigned maxStep =
              (frontline || targetCount >= 6u) ? std::min(3u, (totalTroops > 1u ? totalTroops - 1u : 1u)) : 1u;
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

        // Kein Tausch noetig (ohne aktive Gold-Ausbildung): niedrige Raenge nur bei genuegend starker Reserve sperren
        const unsigned reserveThreshold = std::max(2u, targetCount / 2u);
        unsigned fallbackMinRank = 0u;
        for(int r = static_cast<int>(weakestPresent); r >= 0; --r)
        {
            const unsigned ur = static_cast<unsigned>(r);
            unsigned freeAtOrAbove = 0u;
            for(unsigned k = ur; k < 5u; ++k)
                freeAtOrAbove += freeByRank[k];

            if(freeAtOrAbove >= reserveThreshold)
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

    for(auto it = frontRotationCooldown_.begin(); it != frontRotationCooldown_.end();)
    {
        if(currentGF >= it->second && (currentGF - it->second) >= (FRONT_ROTATION_COOLDOWN_GF * 2u))
            it = frontRotationCooldown_.erase(it);
        else
            ++it;
    }
}

void SmartFairAI::evaluateTacticalAttacks()
{
    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    for(auto it = attackTargetCooldown_.begin(); it != attackTargetCooldown_.end();)
    {
        if(currentGF_ >= it->second)
            it = attackTargetCooldown_.erase(it);
        else
            ++it;
    }

    const std::vector<const nobMilitary*>& enemyMils = findVisibleEnemyMilitaryBuildings();
    const std::vector<const nobBaseWarehouse*>& enemyWhs = findVisibleEnemyAttackableWarehouses();
    if(enemyMils.empty() && enemyWhs.empty())
    {
        frontContactStartGF_ = 0u;
        lastObservedEnemyTargetCount_ = 0u;
        lastObservedOwnMilCount_ = 0u;
        return;
    }

    // Echten Durchbruch erkennen (Feindziel zerstoert/erobert ohne eigenen Gebaeudeverlust -> Patt-Timer zuruecksetzen)
    const unsigned curEnemyTargetCount = static_cast<unsigned>(enemyMils.size() + enemyWhs.size());
    const unsigned curOwnMilCount = static_cast<unsigned>(aii.getMilitaryBuildings().size());
    if(frontContactStartGF_ > 0u)
    {
        if(curEnemyTargetCount < lastObservedEnemyTargetCount_ && curOwnMilCount >= lastObservedOwnMilCount_)
            lastFrontProgressGF_ = currentGF_;
        lastObservedEnemyTargetCount_ = curEnemyTargetCount;
        lastObservedOwnMilCount_ = curOwnMilCount;
    }

    // Pruefen, ob mindestens ein sichtbares Ziel ueberhaupt in Angriffsreichweite unserer Soldaten liegt
    if(!hasEnemyTargetInSoldierAttackRange(true))
        return;

    if(frontContactStartGF_ == 0u)
    {
        frontContactStartGF_ = currentGF_;
        lastObservedEnemyTargetCount_ = curEnemyTargetCount;
        lastObservedOwnMilCount_ = curOwnMilCount;
    }

    // Anti-Blockade / Lategame-Pattbrecher: benoetigtes Kampfkraftverhaeltnis sinkt gestuft bei Stillstand
    const unsigned stagnationGF = getFrontStagnationGF();
    const bool activeBuildup = hasActiveSoldierProduction();
    const bool depletedEndgame = !activeBuildup && isDepletedEndgame();
    const bool allowAttrition =
      (lastAttritionAttackGF_ == 0u)
      || (currentGF_ >= lastAttritionAttackGF_ && (currentGF_ - lastAttritionAttackGF_) >= ATTACK_ATTRITION_COOLDOWN_GF);

    double requiredRatio = 1.45;
    if(stagnationGF >= ATTACK_STALEMATE_BREAK_GF)
    {
        requiredRatio = 1.00;
    } else if(stagnationGF >= ATTACK_STALEMATE_SOFT_GF)
    {
        const double t = static_cast<double>(stagnationGF - ATTACK_STALEMATE_SOFT_GF)
                         / static_cast<double>(ATTACK_STALEMATE_BREAK_GF - ATTACK_STALEMATE_SOFT_GF);
        requiredRatio = 1.45 - t * 0.30; // 1.45 -> 1.15
    }

    struct AttackCandidate
    {
        MapPoint pos = MapPoint::invalid();
        double score = 0.0;
        unsigned attackCount = 0u;
        bool isHq = false;
        bool isAttrition = false;
    };

    AttackCandidate bestNormal;
    AttackCandidate bestAttrition;

    const auto considerCandidate = [&](MapPoint pos, double score, unsigned waveCount, bool isHq, bool isAttrition) {
        if(score <= 0.0 || waveCount == 0u)
            return;
        AttackCandidate& slot = isAttrition ? bestAttrition : bestNormal;
        if(score > slot.score)
        {
            slot.pos = pos;
            slot.score = score;
            slot.attackCount = waveCount;
            slot.isHq = isHq;
            slot.isAttrition = isAttrition;
        }
    };

    // 1. Sichtbare feindliche Militaergebaeude bewerten (inkl. strategischer Prioritaet: HQ-Schneise -> Katapult -> Minen -> Lager)
    for(const nobMilitary* enemyMil : enemyMils)
    {
        if(!enemyMil)
            continue;
        const MapPoint pos = enemyMil->getPos();
        if(attackTargetCooldown_.find(encode(pos)) != attackTargetCooldown_.end())
            continue;

        unsigned waveCount = 0u;
        bool isAttrition = false;
        const double score = scoreAttackTarget(enemyMil, requiredRatio, stagnationGF, depletedEndgame, activeBuildup,
                                               allowAttrition, waveCount, isAttrition);
        considerCandidate(pos, score, waveCount, false, isAttrition);
    }

    // 2. Sichtbare feindliche HQs und Haefen bewerten (HQ hat hoechste Prioritaet, sobald ein Angriff moeglich ist)
    for(const nobBaseWarehouse* enemyWh : enemyWhs)
    {
        if(!enemyWh)
            continue;
        const MapPoint pos = enemyWh->getPos();
        if(attackTargetCooldown_.find(encode(pos)) != attackTargetCooldown_.end())
            continue;

        const uint8_t owner = gwb.getNode(pos).owner;
        bool enemyStillHasMilitary = false;
        if(owner > 0u && static_cast<unsigned>(owner - 1u) < aii.getNumPlayers())
        {
            enemyStillHasMilitary =
              !gwb.getPlayer(static_cast<unsigned>(owner - 1u)).getBuildingRegister().getMilitaryBuildings().empty();
        }

        unsigned waveCount = 0u;
        bool isAttrition = false;
        const double score =
          scoreWarehouseAttackTarget(enemyWh, enemyStillHasMilitary, requiredRatio, stagnationGF, depletedEndgame,
                                     activeBuildup, allowAttrition, waveCount, isAttrition);
        considerCandidate(pos, score, waveCount, (enemyWh->getBuildingType() == BuildingType::Headquarters),
                          isAttrition);
    }

    // Regulaere/entscheidende Angriffe haben immer Vorrang vor Zermuerbungsangriffen
    const AttackCandidate& chosen =
      (bestNormal.pos.isValid() && bestNormal.score >= 15.0 && bestNormal.attackCount > 0u) ? bestNormal
                                                                                             : bestAttrition;
    if(!chosen.pos.isValid() || chosen.score < 15.0 || chosen.attackCount == 0u)
        return;

    if(aii.Attack(chosen.pos, chosen.attackCount, true))
    {
        if(chosen.isAttrition)
            lastAttritionAttackGF_ = currentGF_;
        else
            lastAttackGF_ = currentGF_;

        const unsigned cooldown = chosen.isHq ? ATTACK_HQ_COOLDOWN_GF : ATTACK_TARGET_COOLDOWN_GF;
        attackTargetCooldown_[encode(chosen.pos)] = currentGF_ + cooldown;
    }
}

SmartFairAI::AttackForceSummary SmartFairAI::evaluateAvailableAttackForce(MapPoint dest, bool isHqTarget,
                                                                          bool relaxReserve) const
{
    AttackForceSummary summary;
    const std::vector<const nobMilitary*>& visibleEnemies = findVisibleEnemyMilitaryBuildings();

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isNewBuilt() || mil->isBeingCaptured())
            continue;

        const unsigned troops = mil->getNumTroops();
        if(troops <= 1u)
            continue;

        const MapPoint milPos = mil->getPos();
        // Exakte Vorpruefung analog nobMilitary::getNumSoldiersForAttack (spart FoW/Front/findHumanPath)
        if(gwb.calcDistance(milPos, dest) > BASE_ATTACKING_DISTANCE + (troops - 2u) * EXTENDED_ATTACKING_DISTANCE)
            continue;

        const bool frontline = isFrontlineBuilding(milPos);
        const bool isTraining = isTrainingFortress(mil);
        const bool trainingThreatened = isTraining && isTrainingFortressThreatened(mil);

        // Hinterland-Ausbildungsburgen bleiben normal fuer Training reserviert; bei HQ-Angriff oder Patt/Endspiel
        // duerfen ueberschuessige Soldaten mit angreifen
        if(isTraining && !trainingThreatened && !isHqTarget && !relaxReserve)
            continue;

        unsigned minKeep = 1u;
        if(!relaxReserve)
        {
            if(isTraining)
            {
                const unsigned cap = mil->getMaxTroopsCt();
                if(cap >= 9u)
                    minKeep = isHqTarget ? (trainingThreatened ? 3u : 4u) : 6u;
                else
                    minKeep = isHqTarget ? std::min(cap, trainingThreatened ? 2u : 3u) : std::min(cap, (cap >= 6u) ? 4u : 2u);
            } else if(frontline)
            {
                bool threatenedBySecondEnemy = false;
                if(getLandDistanceToEnemyMilitary(milPos) <= 22u)
                {
                    for(const nobMilitary* otherEnemy : visibleEnemies)
                    {
                        if(!otherEnemy || otherEnemy->isBeingCaptured() || otherEnemy->getPos() == dest)
                            continue;
                        if(gwb.getPlayer(otherEnemy->getPlayer()).isDefeated())
                            continue;
                        if(otherEnemy->getNumTroops() >= 2u && gwb.calcDistance(milPos, otherEnemy->getPos()) <= 15u)
                        {
                            threatenedBySecondEnemy = true;
                            break;
                        }
                    }
                }

                const BuildingType bt = mil->getBuildingType();
                if(isHqTarget)
                {
                    minKeep = (threatenedBySecondEnemy && bt == BuildingType::Fortress) ? 2u : 1u;
                } else if(threatenedBySecondEnemy)
                {
                    minKeep = (bt == BuildingType::Fortress) ? 4u : ((bt == BuildingType::Watchtower) ? 3u : 2u);
                } else
                {
                    minKeep = (bt == BuildingType::Barracks) ? 1u : 2u;
                }
            }
        }

        if(troops <= minKeep)
            continue;

        const unsigned maxSendFromBld = troops - minKeep;
        const std::vector<nofPassiveSoldier*> candidates = mil->getSoldiersForAttack(dest);
        if(candidates.empty())
            continue;

        std::vector<unsigned> ranks;
        ranks.reserve(candidates.size());
        for(const nofPassiveSoldier* soldier : candidates)
        {
            if(soldier)
                ranks.push_back(std::min(4u, static_cast<unsigned>(soldier->getRank())));
        }
        std::sort(ranks.begin(), ranks.end(), [](unsigned a, unsigned b) { return a > b; });

        const size_t sendable = std::min<size_t>(ranks.size(), maxSendFromBld);
        for(size_t i = 0u; i < sendable; ++i)
        {
            const unsigned rank = ranks[i];
            const double power = getSoldierCombatPower(rank);
            ++summary.totalSoldiers;
            if(rank >= 3u)
                ++summary.strongSoldiers;
            if(rank >= 4u)
                ++summary.generals;
            summary.totalPower += power;
            summary.powersDescending.push_back(power);
        }
    }

    std::sort(summary.powersDescending.begin(), summary.powersDescending.end(),
              [](double a, double b) { return a > b; });
    return summary;
}

double SmartFairAI::computeStrategicTargetBonus(MapPoint targetPos, uint8_t enemyOwner) const
{
    if(!targetPos.isValid() || enemyOwner == 0u)
        return 0.0;

    double hqBonus = 0.0;
    double goldMineBonus = 0.0;
    double catapultBonus = 0.0;
    double storehouseBonus = 0.0;
    double otherMineBonus = 0.0;

    ensureTickEnemyStrategicBuildings();

    // Nur aufgeklaerte feindliche Gebaeude beruecksichtigen (100% fair, kein FoW-Cheating):
    // 1. HQ-Schneise (+160), 2. Goldmine (+145, statisch vor Katapult), 3. Katapult (+115),
    // 4. Lagerhaus (+80), 5. Eisen-/Kohlemine (+40) & Granitmine (+15)
    for(const VisibleEnemyStrategicBld& bld : tickCtx_.visibleEnemyStrategicBuildings)
    {
        if(bld.owner != enemyOwner || bld.pos == targetPos)
            continue;
        const unsigned dist = gwb.calcDistance(targetPos, bld.pos);
        if(dist > 13u)
            continue;

        if(bld.type == BuildingType::Headquarters)
        {
            hqBonus += 160.0;
            continue;
        }
        if(bld.type == BuildingType::GoldMine)
        {
            goldMineBonus += 145.0;
            continue;
        }

        if(dist > 10u)
            continue;

        switch(bld.type)
        {
            case BuildingType::Catapult: catapultBonus += 115.0; break;
            case BuildingType::Storehouse: storehouseBonus += 80.0; break;
            case BuildingType::IronMine:
            case BuildingType::CoalMine: otherMineBonus += 40.0; break;
            case BuildingType::GraniteMine: otherMineBonus += 15.0; break;
            default: break;
        }
    }

    return std::min(160.0, hqBonus) + std::min(210.0, goldMineBonus) + std::min(175.0, catapultBonus)
           + std::min(135.0, storehouseBonus) + std::min(100.0, otherMineBonus);
}

double SmartFairAI::scoreAttackTarget(const nobMilitary* enemyMil, double requiredRatio, unsigned stagnationGF,
                                      bool depletedEndgame, bool activeBuildup, bool allowAttrition,
                                      unsigned& outAttackCount, bool& outIsAttrition) const
{
    outAttackCount = 0u;
    outIsAttrition = false;
    if(!enemyMil || enemyMil->isBeingCaptured())
        return 0.0;

    // Echte Verteidiger-Kampfkraft nach Rang berechnen (9 Gefreite != 9 Generaele!)
    unsigned defenders = 0u;
    double defPower = 0.0;
    double strongestDefPower = 0.0;
    for(const nofPassiveSoldier& soldier : enemyMil->getTroops())
    {
        ++defenders;
        const double p = getSoldierCombatPower(static_cast<unsigned>(soldier.getRank()));
        defPower += p;
        strongestDefPower = std::max(strongestDefPower, p);
    }

    const MapPoint pos = enemyMil->getPos();
    const bool enemyDefeated = gwb.getPlayer(enemyMil->getPlayer()).isDefeated();
    const bool relaxReserve = (stagnationGF >= ATTACK_STALEMATE_BREAK_GF) || depletedEndgame || (defenders == 0u);
    const AttackForceSummary force = evaluateAvailableAttackForce(pos, false, relaxReserve);
    if(force.totalSoldiers == 0u)
        return 0.0;

    const double effectiveDefPower = (defenders == 0u) ? 0.5 : std::max(1.0, defPower);
    const double avgDefPower = (defenders > 0u) ? (defPower / static_cast<double>(defenders)) : 0.0;
    const double bestAttackerPower = force.powersDescending.empty() ? 0.0 : force.powersDescending.front();
    const double powerRatio = force.totalPower / effectiveDefPower;
    const bool goldActive = hasActiveGoldEconomy();

    // 1. Opportunistische Kleingruppen-, Aufraeum- & Standardangriffe
    const bool defeatedCleanup =
      enemyDefeated
      && ((defenders == 0u) || (defenders == 1u && powerRatio >= 1.25)
          || (force.totalSoldiers >= defenders + 1u && powerRatio >= 1.15));
    const bool smallTargetStrike =
      (defenders == 0u)
      || (defenders == 1u && ((force.totalSoldiers >= 2u && powerRatio >= 1.25) || (powerRatio >= 1.45)))
      || (defenders == 2u && force.strongSoldiers >= 2u && powerRatio >= 1.80);
    const bool strongAssault =
      (force.strongSoldiers >= 3u || force.generals >= 2u) && (force.totalSoldiers >= defenders + 1u)
      && (powerRatio >= requiredRatio);
    const bool goldlessAssault =
      !goldActive && (force.totalSoldiers >= std::max(4u, defenders + 2u)) && (powerRatio >= requiredRatio);
    const bool overwhelmingAssault =
      (force.totalSoldiers >= std::max(6u, defenders + 4u)) && (powerRatio >= requiredRatio + 0.45);
    const bool earlyOpportunism =
      (defenders <= 2u) && (effectiveDefPower <= 3.0) && (force.totalSoldiers >= 4u) && (powerRatio >= 1.80);

    // 2. Gestufter Pattbrecher (unabhaengig von Mindest-Truppenzahl)
    const bool softStalemateStrike =
      (stagnationGF >= ATTACK_STALEMATE_SOFT_GF) && (force.totalSoldiers >= 2u) && (powerRatio >= requiredRatio);
    const bool stalemateDecisive = (stagnationGF >= ATTACK_STALEMATE_BREAK_GF) && (powerRatio >= 1.0);

    const bool decisive = defeatedCleanup || smallTargetStrike || strongAssault || goldlessAssault || overwhelmingAssault
                          || earlyOpportunism || softStalemateStrike || stalemateDecisive;

    // 3. Zermuerbung / Endspiel-Durchbruch (auch mit 1-2 Soldaten)
    // Solange Soldatenproduktion oder Gold-Ausbildung aktiv laufen, erst bei langem Stillstand zermuerben
    const unsigned attritionThreshold = activeBuildup ? ATTACK_STALEMATE_ATTRITION_GF : ATTACK_STALEMATE_BREAK_GF;
    const unsigned desperateThreshold =
      activeBuildup ? ATTACK_STALEMATE_DESPERATE_GF
                    : (depletedEndgame ? ATTACK_STALEMATE_CONCENTRATE_GF : ATTACK_STALEMATE_ATTRITION_GF);
    const bool stalemateRankAdvantage =
      (stagnationGF >= attritionThreshold) && (defenders > 0u) && (bestAttackerPower > avgDefPower);
    const bool attritionEligible = (stagnationGF >= attritionThreshold) || depletedEndgame;
    const bool competitiveDuellist =
      (defenders == 0u) || (bestAttackerPower >= avgDefPower) || (bestAttackerPower >= strongestDefPower * 0.70);
    const bool attritionAssault =
      allowAttrition
      && (stalemateRankAdvantage || (attritionEligible && (competitiveDuellist || stagnationGF >= desperateThreshold)));

    if(!decisive && !attritionAssault)
        return 0.0;

    if(!decisive)
    {
        outIsAttrition = true;
        outAttackCount = force.totalSoldiers;

        // Bei Zermuerbung das relativ schwaechste erreichbare Ziel bevorzugen
        double score = 20.0 + 100.0 / (1.0 + effectiveDefPower * 0.35);
        score += std::min(40.0, powerRatio * 30.0);
        score += computeStrategicTargetBonus(pos, gwb.getNode(pos).owner) * 0.25;
        if(!enemyDefeated)
            score += 20.0;
        const unsigned whDist = distanceToNearestStorehouse(pos);
        if(whDist < 30u)
            score += static_cast<double>(30u - whDist) * 0.4;
        return score;
    }

    // Passende Wellengroesse berechnen (ausreichende Uebermacht, bei Pattbrecher voller Durchbruch)
    if(stalemateDecisive)
    {
        outAttackCount = force.totalSoldiers;
    } else if(defenders == 0u)
    {
        outAttackCount = std::min(force.totalSoldiers, 2u);
    } else
    {
        const double targetWavePower = effectiveDefPower * std::max(1.85, requiredRatio + 0.35);
        const unsigned minWaveSize = std::min(force.totalSoldiers, std::max(4u, defenders + 2u));
        double accumPower = 0.0;
        unsigned waveCount = 0u;
        for(const double p : force.powersDescending)
        {
            accumPower += p;
            ++waveCount;
            if(waveCount >= minWaveSize && accumPower >= targetWavePower)
                break;
        }
        outAttackCount = std::max(1u, std::min(force.totalSoldiers, std::max(waveCount, minWaveSize)));
    }

    double score = 20.0;
    switch(enemyMil->getBuildingType())
    {
        case BuildingType::Fortress: score += 30.0; break;
        case BuildingType::Watchtower: score += 22.0; break;
        case BuildingType::Guardhouse: score += 14.0; break;
        case BuildingType::Barracks: score += 10.0; break;
        default: break;
    }

    // Aktive Gegner vor Restgebaeuden besiegter Spieler priorisieren; Restgebaeude werden trotzdem voll aufgeraeumt
    if(!enemyDefeated)
        score += 30.0;

    // Strategische Prioritaetsziele: 1. HQ-Schneise, 2. Goldmine, 3. Katapult, 4. Lagerhaus, 5. sonstige Minen
    score += computeStrategicTargetBonus(pos, gwb.getNode(pos).owner);

    // Gutes Angreifer-/Verteidigerverhaeltnis klar belohnen (bevorzugt das billigste Ziel fuer maximalen Schaden)
    score += std::min(50.0, std::max(0.0, powerRatio - 1.0) * 28.0);
    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist < 30u)
        score += static_cast<double>(30u - whDist) * 0.6;

    return score;
}

double SmartFairAI::scoreWarehouseAttackTarget(const nobBaseWarehouse* enemyWh, bool enemyHasMilitary,
                                               double requiredRatio, unsigned stagnationGF, bool depletedEndgame,
                                               bool activeBuildup, bool allowAttrition, unsigned& outAttackCount,
                                               bool& outIsAttrition) const
{
    outAttackCount = 0u;
    outIsAttrition = false;
    if(!enemyWh)
        return 0.0;

    const BuildingType bt = enemyWh->getBuildingType();
    if(bt == BuildingType::Storehouse)
        return 0.0;

    constexpr std::array<Job, 5> soldierJobs = {
      Job::Private, Job::PrivateFirstClass, Job::Sergeant, Job::Officer, Job::General};

    unsigned totalDefenders = 0u;
    double defPower = 0.0;
    double strongestDefPower = 0.0;
    for(unsigned r = 0u; r < 5u; ++r)
    {
        const unsigned count = enemyWh->getNumRealFigures(soldierJobs[r]);
        if(count == 0u)
            continue;
        totalDefenders += count;
        const double p = getSoldierCombatPower(r);
        defPower += static_cast<double>(count) * p;
        strongestDefPower = std::max(strongestDefPower, p);
    }

    const bool isHq = (bt == BuildingType::Headquarters);
    const MapPoint pos = enemyWh->getPos();
    const bool relaxReserve = (stagnationGF >= ATTACK_STALEMATE_BREAK_GF) || depletedEndgame || !enemyHasMilitary
                              || (totalDefenders == 0u);
    const AttackForceSummary force = evaluateAvailableAttackForce(pos, isHq, relaxReserve);
    if(force.totalSoldiers == 0u)
        return 0.0;

    const double effectiveDefPower = (totalDefenders == 0u) ? 0.5 : std::max(isHq ? 1.0 : 2.0, defPower);
    const double avgDefPower = (totalDefenders > 0u) ? (defPower / static_cast<double>(totalDefenders)) : 0.0;
    const double bestAttackerPower = force.powersDescending.empty() ? 0.0 : force.powersDescending.front();
    const double powerRatio = force.totalPower / effectiveDefPower;
    const unsigned minAttackers = 5u;
    const bool goldActive = hasActiveGoldEconomy();

    // 1. Sofortige Chancen & regulaere Angriffe (inkl. 1-Soldat-Zugriff auf leeres HQ/Hafen)
    const bool emptyCapture = (totalDefenders == 0u);
    const bool weakHqOpportunism =
      isHq && (totalDefenders <= 2u) && (powerRatio >= 1.20)
      && ((force.totalSoldiers >= totalDefenders + 1u) || (bestAttackerPower > avgDefPower));
    const bool hqDirectKill =
      isHq && (force.totalSoldiers >= std::max(4u, totalDefenders + 2u))
      && (powerRatio >= std::max(1.25, requiredRatio - 0.10));
    const bool hqSoftStalemate =
      isHq && (stagnationGF >= ATTACK_STALEMATE_SOFT_GF) && (force.totalSoldiers >= 2u) && (powerRatio >= 1.10);
    const bool stalemateDecisive = (stagnationGF >= ATTACK_STALEMATE_BREAK_GF) && (powerRatio >= 1.0);
    const bool finalPushDecisive = !enemyHasMilitary && (powerRatio >= 1.0);
    const bool strongAssault =
      (force.strongSoldiers >= 4u || force.generals >= 3u) && (force.totalSoldiers >= minAttackers)
      && (powerRatio >= requiredRatio);
    const bool goldlessAssault =
      !goldActive && (force.totalSoldiers >= std::max(minAttackers + 2u, totalDefenders + 4u))
      && (powerRatio >= requiredRatio + 0.15);
    const bool overwhelmingAssault =
      (force.totalSoldiers >= std::max(10u, totalDefenders + 6u)) && (powerRatio >= requiredRatio + 0.50);

    const bool decisive = emptyCapture || weakHqOpportunism || hqDirectKill || hqSoftStalemate || stalemateDecisive
                          || finalPushDecisive || strongAssault || goldlessAssault || overwhelmingAssault;

    // 2. Zermuerbung / finaler Durchbruch gegen HQ/Hafen (ab 1 Soldat)
    // Solange Soldatenproduktion oder Gold-Ausbildung aktiv laufen, erst bei langem Stillstand zermuerben
    const unsigned attritionThreshold = activeBuildup ? ATTACK_STALEMATE_ATTRITION_GF : ATTACK_STALEMATE_BREAK_GF;
    const unsigned desperateThreshold =
      activeBuildup ? ATTACK_STALEMATE_DESPERATE_GF
                    : (depletedEndgame ? ATTACK_STALEMATE_CONCENTRATE_GF : ATTACK_STALEMATE_ATTRITION_GF);
    const bool finalPushAttrition =
      !enemyHasMilitary && (stagnationGF >= ATTACK_FINAL_PUSH_STAGNATION_GF || depletedEndgame);
    const bool stalemateRankAdvantage =
      (stagnationGF >= attritionThreshold) && (totalDefenders > 0u) && (bestAttackerPower > avgDefPower);
    const bool attritionEligible = (stagnationGF >= attritionThreshold) || depletedEndgame;
    const bool competitiveDuellist =
      (totalDefenders == 0u) || (bestAttackerPower >= avgDefPower) || (bestAttackerPower >= strongestDefPower * 0.70);
    const bool warehouseAttrition =
      allowAttrition
      && (finalPushAttrition || stalemateRankAdvantage
          || (attritionEligible && (competitiveDuellist || stagnationGF >= desperateThreshold)));

    if(!decisive && !warehouseAttrition)
        return 0.0;

    if(!decisive)
    {
        outIsAttrition = true;
        outAttackCount = force.totalSoldiers;

        double score = isHq ? (enemyHasMilitary ? 220.0 : 340.0) : 35.0;
        score += 100.0 / (1.0 + effectiveDefPower * (isHq ? 0.25 : 0.35));
        score += std::min(40.0, powerRatio * 30.0);
        const unsigned whDist = distanceToNearestStorehouse(pos);
        if(whDist < 30u)
            score += static_cast<double>(30u - whDist) * 0.5;
        return score;
    }

    if(isHq || !enemyHasMilitary || stalemateDecisive)
    {
        // Beim HQ-Angriff / finalen Durchbruch maximale verfuegbare Welle schicken, um den Gegner direkt auszuschalten
        outAttackCount = force.totalSoldiers;
    } else if(totalDefenders == 0u)
    {
        outAttackCount = std::min(force.totalSoldiers, 2u);
    } else
    {
        const double targetWavePower = effectiveDefPower * std::max(1.75, requiredRatio + 0.30);
        const unsigned minWave = std::min(force.totalSoldiers, minAttackers);
        double accumPower = 0.0;
        unsigned waveCount = 0u;
        for(const double p : force.powersDescending)
        {
            accumPower += p;
            ++waveCount;
            if(waveCount >= minWave && accumPower >= targetWavePower)
                break;
        }
        outAttackCount = std::max(
          1u, std::min(force.totalSoldiers, std::max(waveCount, std::min(force.totalSoldiers, totalDefenders + 6u))));
    }

    double score = isHq ? (enemyHasMilitary ? 240.0 : 340.0) : 55.0;
    score += std::min(isHq ? 70.0 : 50.0, std::max(0.0, powerRatio - 1.0) * (isHq ? 35.0 : 28.0));
    const unsigned whDist = distanceToNearestStorehouse(pos);
    if(whDist < 30u)
        score += static_cast<double>(30u - whDist) * 0.6;

    return score;
}

// ============================================================================
// 7. HILFSFUNKTIONEN FUER GEOMETRIE, RESSOURCEN, LANDWEG-BFS & FEINDKONTAKT
// ============================================================================

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos, BuildingType type, bool extendedReach) const
{
    const MapPoint flagPos = gwb.getNeighbour(buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    const unsigned minDist = getDistanceToNearestMainFlag(flagPos);

    const bool isMine = isMineBuildingType(type);
    const bool isEmergencySawmill = (type == BuildingType::Sawmill && extendedReach);
    const bool isClearingWoodcutter = (type == BuildingType::Woodcutter && extendedReach);
    const bool isTrainingFort =
      ((type == BuildingType::Fortress || type == BuildingType::Watchtower) && extendedReach);
    const bool isFoodProcessor =
      (type == BuildingType::Mill || type == BuildingType::Bakery || type == BuildingType::PigFarm
       || type == BuildingType::Slaughterhouse || type == BuildingType::Well);
    const bool allowExtendedReach =
      isMine || type == BuildingType::Farm || type == BuildingType::Storehouse || isFoodProcessor || isEmergencySawmill
      || isTrainingFort || isClearingWoodcutter || type == BuildingType::Quarry || type == BuildingType::Watchtower;
    const unsigned maxAllowedDist =
      (type == BuildingType::Farm)
        ? 42u
        : ((isMine || isEmergencySawmill || isTrainingFort)
             ? 36u
             : ((type == BuildingType::Storehouse)
                  ? 34u
                  : ((isFoodProcessor || isClearingWoodcutter || type == BuildingType::Watchtower)
                       ? 30u
                       : ((type == BuildingType::Quarry) ? 26u : 22u))));
    if(minDist == std::numeric_limits<unsigned>::max() || minDist > maxAllowedDist)
        return 500.0;

    const double factor = (type == BuildingType::Farm) ? 0.65 : (isMine ? 1.0 : (allowExtendedReach ? 1.2 : 1.5));
    return static_cast<double>(minDist) * factor;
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

    if(type != BuildingType::Farm && !isMineBuildingType(type) && isNearAnyFarm(pos, 3))
        penalty += 25.0;

    // Solange noch keine Ausbildungsburg existiert, 1-2 beste HQ-nahe Castle-Plaetze inkl. ihrer
    // Radius-2-Nachbarschaft (BQCalculator) sowie Radius-4-Militaersperrzone (isMilitaryBuildingNearNode) schuetzen
    if(type != BuildingType::Fortress && !isMineBuildingType(type))
    {
        const bool isPeacefulMilitary = isMilitaryBuildingType(type) && !isFrontlineBuilding(pos);
        for(const MapPoint rPos : getReservedTrainingCastleSpots())
        {
            const unsigned d = gwb.calcDistance(pos, rPos);
            if(type == BuildingType::Forester)
            {
                if(d <= 5u)
                {
                    penalty += 250.0;
                    break;
                }
            } else if(isPeacefulMilitary)
            {
                if(d <= 4u)
                {
                    penalty += 380.0;
                    break;
                }
            } else if(type == BuildingType::Farm)
            {
                if(d <= 3u)
                {
                    penalty += 350.0;
                    break;
                }
            } else if(d <= 2u)
            {
                penalty += 380.0;
                break;
            }
        }
    }

    return penalty;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const
{
    outAmount = 0u;
    if(!pos.isValid())
        return false;

    const unsigned key = static_cast<unsigned>(pos.y) * gwb.getWidth() + pos.x;
    const bool hasLiveSign = (getSignAt(gwb, pos) != nullptr);
    if(!hasLiveSign)
    {
        if(depletedMineSpots_.find(key) != depletedMineSpots_.end())
            return false;
        const auto it = knownOreSpots_.find(key);
        if(it == knownOreSpots_.end() || it->second != desiredMineType)
            return false;
    }

    const Resource res = gwb.getNode(pos).resources;
    if(res.getAmount() == 0u)
    {
        if(!hasLiveSign)
            knownOreSpots_.erase(key);
        return false;
    }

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

unsigned SmartFairAI::countFarmableTilesInRadius2(MapPoint pos) const
{
    if(!pos.isValid())
        return 0u;

    unsigned farmable = 0u;

    gwb.forEachPointInRadius(pos, 2, [&](const MapPoint pt, unsigned dist) {
        if(dist != 2u || !pt.isValid())
            return;
        if(!aii.isOwnTerritory(pt))
            return;

        const NodalObjectType noType = gwb.getNO(pt)->getType();
        if(noType != NodalObjectType::Nothing && noType != NodalObjectType::Environment
           && noType != NodalObjectType::Grainfield)
        {
            return;
        }

        // Entspricht nofFarmer::getNewFieldPointQuality: keine Strassen auf dem Feld
        for(const auto dir : helpers::EnumRange<Direction>{})
        {
            if(gwb.getPointRoad(pt, dir) != PointRoad::None)
                return;
        }

        // Keine direkt angrenzenden Gebaeude, Baustellen oder Weinfelder
        for(const MapPoint nb : gwb.getNeighbours(pt))
        {
            if(!nb.isValid())
                continue;
            const NodalObjectType nbType = gwb.getNO(nb)->getType();
            if(nbType == NodalObjectType::Building || nbType == NodalObjectType::Buildingsite
               || nbType == NodalObjectType::Grapefield)
            {
                return;
            }
        }

        // Echter Gruenland-Check (alle 6 Dreiecke Vital -> schliesst Sand, Wueste, Strand, Berg aus)
        if(!isVitalMeadowTile(gwb, aii, pt))
            return;

        ++farmable;
    });

    return farmable;
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    if(!pos.isValid())
        return false;

    // Nur landseitig erreichbare Feinde & Feindgrenzen zaehlen als aktive Front (kein Fehlalarm ueber Wasser)
    if(getLandDistanceToEnemyMilitary(pos) <= 24u)
        return true;

    return getLandDistanceToEnemyBorder(pos) <= 15u;
}

bool SmartFairAI::isApproachingEnemyZone(MapPoint pos) const
{
    if(!pos.isValid())
        return false;

    // Fruehwarn-Zone (weiter als akute Frontlinie): loest praeventiven Grenz-Burgbau aus,
    // ohne Hinterland-Abrissregeln oder Truppendrosselung zu verwaessern
    if(getLandDistanceToEnemyMilitary(pos) <= EARLY_WARNING_MIL_LAND_DIST)
        return true;

    return getLandDistanceToEnemyBorder(pos) <= EARLY_WARNING_BORDER_LAND_DIST;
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

    // Auch laufende Lagerhaus-Baustellen einbeziehen, damit niemals zwei Lager nebeneinander gesetzt werden
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Storehouse)
            continue;
        const unsigned dist = gwb.calcDistance(pos, site->getPos());
        if(dist < minDist)
            minDist = dist;
    }

    return minDist;
}

unsigned SmartFairAI::distanceToNearestBuildingOrSite(MapPoint pos, BuildingType type,
                                                      std::optional<BuildingType> excludeNearType,
                                                      unsigned excludeRadius) const
{
    unsigned minDist = std::numeric_limits<unsigned>::max();
    if(!pos.isValid())
        return minDist;

    auto isExcluded = [&](MapPoint candidatePos) -> bool {
        if(!excludeNearType.has_value() || excludeRadius == 0u)
            return false;
        const BuildingType exType = *excludeNearType;
        for(const nobUsual* ex : aii.getBuildings(exType))
        {
            if(ex && gwb.calcDistance(candidatePos, ex->getPos()) <= excludeRadius)
                return true;
        }
        for(const noBuildingSite* exSite : aii.getBuildingSites())
        {
            if(exSite && exSite->getBuildingType() == exType
               && gwb.calcDistance(candidatePos, exSite->getPos()) <= excludeRadius)
            {
                return true;
            }
        }
        return false;
    };

    for(const nobUsual* bld : aii.getBuildings(type))
    {
        if(!bld || isExcluded(bld->getPos()))
            continue;
        const unsigned d = gwb.calcDistance(pos, bld->getPos());
        if(d < minDist)
            minDist = d;
    }

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != type || isExcluded(site->getPos()))
            continue;
        const unsigned d = gwb.calcDistance(pos, site->getPos());
        if(d < minDist)
            minDist = d;
    }

    return minDist;
}

unsigned SmartFairAI::minDistanceToOwnCatapult(MapPoint pos) const
{
    unsigned minDist = std::numeric_limits<unsigned>::max();
    if(!pos.isValid())
        return minDist;

    for(const nobUsual* catapult : aii.getBuildings(BuildingType::Catapult))
    {
        if(!catapult)
            continue;
        const unsigned d = gwb.calcDistance(pos, catapult->getPos());
        if(d < minDist)
            minDist = d;
    }

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || site->getBuildingType() != BuildingType::Catapult)
            continue;
        const unsigned d = gwb.calcDistance(pos, site->getPos());
        if(d < minDist)
            minDist = d;
    }

    return minDist;
}

unsigned SmartFairAI::distanceToNearestOwnFrontline(MapPoint pos) const
{
    unsigned minDist = std::numeric_limits<unsigned>::max();
    if(!pos.isValid())
        return minDist;

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || !isFrontlineBuilding(mil->getPos()))
            continue;
        const unsigned d = gwb.calcDistance(pos, mil->getPos());
        if(d < minDist)
            minDist = d;
    }
    return minDist;
}

unsigned SmartFairAI::distanceToNearestEnemyBorder(MapPoint pos, unsigned maxRadius) const
{
    unsigned minDist = std::numeric_limits<unsigned>::max();
    if(!pos.isValid())
        return minDist;

    for(const MapPoint ePt : getEnemyBorderPoints())
    {
        const unsigned d = gwb.calcDistance(pos, ePt);
        if(d <= maxRadius && d < minDist)
            minDist = d;
    }
    return minDist;
}

void SmartFairAI::refreshLandReachabilityCache() const
{
    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    const size_t totalTiles = static_cast<size_t>(width) * height;

    if(landBfsCacheValid_ && ownLandDistCache_.size() == totalTiles && currentGF_ >= lastLandBfsGF_
       && (currentGF_ - lastLandBfsGF_) < LAND_BFS_REFRESH_GF)
    {
        return;
    }

    ownLandDistCache_.assign(totalTiles, LAND_DIST_INF);
    enemyMilLandDistCache_.assign(totalTiles, LAND_DIST_INF);
    enemyBorderLandDistCache_.assign(totalTiles, LAND_DIST_INF);

    std::vector<uint8_t> walkable(totalTiles, 0u);
    std::vector<MapPoint> ownSeeds;
    std::vector<MapPoint> enemyBorderSeeds;
    std::vector<MapPoint> enemyMilSeeds;
    std::vector<const noFlag*> visibleFlags;

    const unsigned char myId = aii.getPlayerId();
    const uint8_t myOwner = static_cast<uint8_t>(myId + 1u);
    const unsigned numPlayers = aii.getNumPlayers();

    const auto toIdx = [&](MapPoint pt) -> size_t { return static_cast<size_t>(pt.y) * width + pt.x; };
    const auto isAttackableOwner = [&](uint8_t owner) -> bool {
        if(owner == 0u || owner == myOwner)
            return false;
        const unsigned pid = static_cast<unsigned>(owner - 1u);
        if(pid >= numPlayers)
            return false;
        return aii.isPlayerAttackable(static_cast<unsigned char>(pid));
    };

    // 1. Aufgeklaerte begehbare Landfelder markieren (kein Fog-of-War-Cheating; Wasser/Lava/Gletscher bleiben 0)
    for(unsigned y = 0u; y < height; ++y)
    {
        for(unsigned x = 0u; x < width; ++x)
        {
            const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
            if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                continue;

            const size_t i = toIdx(pt);
            const noBase* obj = gwb.getNO(pt);
            const bool isFlagObj = (obj && obj->getGOT() == GO_Type::Flag);
            if(isFlagObj)
                visibleFlags.push_back(static_cast<const noFlag*>(obj));

            const bool isLand = (aii.getBuildingQualityAnyOwner(pt) != BuildingQuality::Nothing)
                                || isFlagObj
                                || aii.isObjectTypeOnNode(pt, NodalObjectType::Building)
                                || aii.isObjectTypeOnNode(pt, NodalObjectType::Buildingsite)
                                || (aii.getSurfaceResource(pt) == AISurfaceResource::Wood)
                                || (obj && obj->getGOT() == GO_Type::Sign);

            if(!isLand)
                continue;

            walkable[i] = 1u;

            const uint8_t owner = gwb.getNode(pt).owner;
            if(owner == myOwner)
            {
                ownLandDistCache_[i] = 0u;
                for(const Direction dir : helpers::EnumRange<Direction>{})
                {
                    const MapPoint nb = gwb.getNeighbour(pt, dir);
                    if(nb.isValid() && gwb.getNode(nb).owner != myOwner)
                    {
                        ownSeeds.push_back(pt);
                        break;
                    }
                }
            } else if(isAttackableOwner(owner))
            {
                enemyBorderLandDistCache_[i] = 0u;
                for(const Direction dir : helpers::EnumRange<Direction>{})
                {
                    const MapPoint nb = gwb.getNeighbour(pt, dir);
                    if(nb.isValid() && gwb.getNode(nb).owner != owner)
                    {
                        enemyBorderSeeds.push_back(pt);
                        break;
                    }
                }
            }
        }
    }

    // 2. Landstrassen-Felder direkt neben Fahnen ebenfalls als begehbar markieren (schliesst 1-Feld-Engpaesse ein,
    //    waehrend reine Wasser-/Bootstrassen ueber die BQ-Pruefung ausgeschlossen bleiben)
    for(const noFlag* flag : visibleFlags)
    {
        if(!flag)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = flag->getRoute(dir);
            if(!seg || seg->getF1() != flag)
                continue;

            const unsigned len = seg->getLength();
            if(len < 2u)
                continue;

            std::vector<MapPoint> roadTiles;
            roadTiles.reserve(len);
            bool hasLandBq = (len <= 3u);
            MapPoint cur = flag->getPos();

            for(unsigned step = 0u; step + 1u < len; ++step)
            {
                cur = gwb.getNeighbour(cur, seg->getRoute(step));
                if(!cur.isValid())
                    break;
                if(gwb.calcVisiblityWithAllies(cur, myId) == Visibility::Invisible)
                    continue;
                roadTiles.push_back(cur);
                if(!hasLandBq && aii.getBuildingQualityAnyOwner(cur) != BuildingQuality::Nothing)
                    hasLandBq = true;
            }

            if(hasLandBq)
            {
                for(const MapPoint rPt : roadTiles)
                    walkable[toIdx(rPt)] = 1u;
            }
        }
    }

    // 3. Eigene Militaergebaeude & HQ als Sicherheits-Seeds aufnehmen
    auto addOwnSeedPoint = [&](MapPoint pt) {
        if(!pt.isValid())
            return;
        const size_t i = toIdx(pt);
        walkable[i] = 1u;
        if(ownLandDistCache_[i] != 0u)
            ownLandDistCache_[i] = 0u;
        ownSeeds.push_back(pt);
    };

    if(const nobHQ* hq = aii.getHeadquarter())
    {
        addOwnSeedPoint(hq->getPos());
        if(const noFlag* hqFlag = hq->getFlag())
            addOwnSeedPoint(hqFlag->getPos());
    }
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        addOwnSeedPoint(mil->getPos());
        const MapPoint se = gwb.getNeighbour(mil->getPos(), Direction::SouthEast);
        if(se.isValid())
            addOwnSeedPoint(se);
    }

    // 4. Sichtbare feindliche Militaergebaeude (inkl. HQs/Haefen) als Seeds fuer die Rueckwaerts-BFS aufnehmen
    auto addEnemyMilSeed = [&](MapPoint ePos) {
        if(!ePos.isValid())
            return;
        const size_t i = toIdx(ePos);
        walkable[i] = 1u;
        if(enemyMilLandDistCache_[i] != 0u)
        {
            enemyMilLandDistCache_[i] = 0u;
            enemyMilSeeds.push_back(ePos);
        }
        const MapPoint se = gwb.getNeighbour(ePos, Direction::SouthEast);
        if(se.isValid() && gwb.calcVisiblityWithAllies(se, myId) != Visibility::Invisible)
        {
            const size_t seIdx = toIdx(se);
            walkable[seIdx] = 1u;
            if(enemyMilLandDistCache_[seIdx] != 0u)
            {
                enemyMilLandDistCache_[seIdx] = 0u;
                enemyMilSeeds.push_back(se);
            }
        }
    };

    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        if(enemyMil)
            addEnemyMilSeed(enemyMil->getPos());
    }
    for(const nobBaseWarehouse* enemyWh : findVisibleEnemyAttackableWarehouses())
    {
        if(enemyWh)
            addEnemyMilSeed(enemyWh->getPos());
    }

    // 5. Begrenzte Multi-Source-Breitensuche (max. LAND_BFS_MAX_DEPTH = 30 Schritte) ueber begehbares Land
    auto runBoundedBfs = [&](const std::vector<MapPoint>& seeds, std::vector<uint8_t>& distVec, unsigned maxDepth) {
        if(seeds.empty())
            return;

        std::vector<MapPoint> queue = seeds;
        for(size_t head = 0u; head < queue.size(); ++head)
        {
            const MapPoint cur = queue[head];
            const unsigned curDist = distVec[toIdx(cur)];
            if(curDist >= maxDepth)
                continue;

            const uint8_t nextDist = static_cast<uint8_t>(curDist + 1u);
            for(const Direction dir : helpers::EnumRange<Direction>{})
            {
                const MapPoint nb = gwb.getNeighbour(cur, dir);
                if(!nb.isValid())
                    continue;
                const size_t nbIdx = toIdx(nb);
                if(!walkable[nbIdx] || distVec[nbIdx] <= nextDist)
                    continue;

                distVec[nbIdx] = nextDist;
                queue.push_back(nb);
            }
        }
    };

    runBoundedBfs(ownSeeds, ownLandDistCache_, LAND_BFS_MAX_DEPTH);
    runBoundedBfs(enemyMilSeeds, enemyMilLandDistCache_, LAND_BFS_MAX_DEPTH);
    runBoundedBfs(enemyBorderSeeds, enemyBorderLandDistCache_, LAND_BFS_MAX_DEPTH);

    lastLandBfsGF_ = currentGF_;
    landBfsCacheValid_ = true;
}

unsigned SmartFairAI::getLandDistanceFromOwnTerritory(MapPoint pos) const
{
    if(!pos.isValid())
        return LAND_DIST_INF;

    refreshLandReachabilityCache();
    const unsigned width = gwb.getWidth();
    const size_t i = static_cast<size_t>(pos.y) * width + pos.x;
    unsigned best = (i < ownLandDistCache_.size()) ? ownLandDistCache_[i] : LAND_DIST_INF;
    if(best >= LAND_DIST_INF)
    {
        const MapPoint se = gwb.getNeighbour(pos, Direction::SouthEast);
        if(se.isValid())
        {
            const size_t seIdx = static_cast<size_t>(se.y) * width + se.x;
            if(seIdx < ownLandDistCache_.size() && ownLandDistCache_[seIdx] < LAND_DIST_INF)
                best = static_cast<unsigned>(ownLandDistCache_[seIdx]) + 1u;
        }
    }
    return best;
}

unsigned SmartFairAI::getLandDistanceToEnemyMilitary(MapPoint pos) const
{
    if(!pos.isValid())
        return LAND_DIST_INF;

    refreshLandReachabilityCache();
    const unsigned width = gwb.getWidth();
    const size_t i = static_cast<size_t>(pos.y) * width + pos.x;
    unsigned best = (i < enemyMilLandDistCache_.size()) ? enemyMilLandDistCache_[i] : LAND_DIST_INF;
    if(best >= LAND_DIST_INF)
    {
        const MapPoint se = gwb.getNeighbour(pos, Direction::SouthEast);
        if(se.isValid())
        {
            const size_t seIdx = static_cast<size_t>(se.y) * width + se.x;
            if(seIdx < enemyMilLandDistCache_.size() && enemyMilLandDistCache_[seIdx] < LAND_DIST_INF)
                best = static_cast<unsigned>(enemyMilLandDistCache_[seIdx]) + 1u;
        }
    }
    return best;
}

unsigned SmartFairAI::getLandDistanceToEnemyBorder(MapPoint pos) const
{
    if(!pos.isValid())
        return LAND_DIST_INF;

    refreshLandReachabilityCache();
    const unsigned width = gwb.getWidth();
    const size_t i = static_cast<size_t>(pos.y) * width + pos.x;
    unsigned best = (i < enemyBorderLandDistCache_.size()) ? enemyBorderLandDistCache_[i] : LAND_DIST_INF;
    if(best >= LAND_DIST_INF)
    {
        const MapPoint se = gwb.getNeighbour(pos, Direction::SouthEast);
        if(se.isValid())
        {
            const size_t seIdx = static_cast<size_t>(se.y) * width + se.x;
            if(seIdx < enemyBorderLandDistCache_.size() && enemyBorderLandDistCache_[seIdx] < LAND_DIST_INF)
                best = static_cast<unsigned>(enemyBorderLandDistCache_[seIdx]) + 1u;
        }
    }
    return best;
}

void SmartFairAI::refreshMapCaches() const
{
    if(candidateCacheValid_)
        return;

    refreshLandReachabilityCache();

    candidateCache_.clear();
    mineCandidates_.clear();
    hutCandidates_.clear();
    houseCandidates_.clear();
    castleCandidates_.clear();
    harborCandidates_.clear();
    unclaimedMountainCache_.clear();
    forestedMountainCache_.clear();
    borderForestCache_.clear();
    flatForestCache_.clear();
    visibleGoldSignCache_.clear();
    unclaimedOreSignCache_.clear();
    enemyBorderCache_.clear();
    mainFlagPosCache_.clear();
    ownedFlagsCache_.clear();
    accessibleGraniteCache_ = 0u;

    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    const size_t totalTiles = static_cast<size_t>(width) * height;
    const unsigned char myId = aii.getPlayerId();
    const uint8_t myOwner = static_cast<uint8_t>(myId + 1u);
    const unsigned numPlayers = aii.getNumPlayers();

    nearBorderlandMask_.assign(totalTiles, 0u);
    borderlandDist_.assign(totalTiles, 255u);
    scratchBfsQueue_.clear();

    for(unsigned y = 0u; y < height; ++y)
    {
        for(unsigned x = 0u; x < width; ++x)
        {
            const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
            const uint8_t owner = gwb.getNode(pt).owner;
            const bool isVisible = (gwb.calcVisiblityWithAllies(pt, myId) != Visibility::Invisible);

            if((owner == myOwner || (owner == 0u && getLandDistanceFromOwnTerritory(pt) <= 6u)) && isVisible
               && aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
            {
                ++accessibleGraniteCache_;
            }

            const unsigned ptKey = y * width + x;
            const bool hasLiveSign = (getSignAt(gwb, pt) != nullptr);
            if((owner == myOwner || owner == 0u) && isVisible)
            {
                if(hasLiveSign)
                {
                    const Resource res = gwb.getNode(pt).resources;
                    if(res.getAmount() > 0u)
                    {
                        if(depletedMineSpots_.find(ptKey) == depletedMineSpots_.end())
                        {
                            if(const std::optional<BuildingType> mType = resourceTypeToMineBuilding(res.getType()))
                                knownOreSpots_[ptKey] = *mType;
                        }
                    } else
                    {
                        knownOreSpots_.erase(ptKey);
                    }
                }

                const bool hasKnownOre =
                  hasLiveSign
                  || (depletedMineSpots_.find(ptKey) == depletedMineSpots_.end()
                      && knownOreSpots_.find(ptKey) != knownOreSpots_.end());
                if(hasKnownOre)
                {
                    const Resource res = gwb.getNode(pt).resources;
                    if(res.getAmount() > 0u)
                    {
                        const ResourceType rType = res.getType();
                        if(rType == ResourceType::Gold)
                            visibleGoldSignCache_.push_back(pt);

                        const bool wantGraniteSign =
                          (rType == ResourceType::Granite && aii.getBuildings(BuildingType::Quarry).empty()
                           && aii.getBuildings(BuildingType::GraniteMine).empty());
                        if(rType == ResourceType::Gold || rType == ResourceType::Coal || rType == ResourceType::Iron
                           || wantGraniteSign)
                        {
                            const MapPoint se = gwb.getNeighbour(pt, Direction::SouthEast);
                            const bool readyToMine =
                              (owner == myOwner) && se.isValid() && aii.isOwnTerritory(se)
                              && (aii.isObjectTypeOnNode(pt, NodalObjectType::Building)
                                  || aii.isObjectTypeOnNode(pt, NodalObjectType::Buildingsite)
                                  || aii.getBuildingQuality(pt) == BuildingQuality::Mine);
                            if(!readyToMine && getLandDistanceFromOwnTerritory(pt) <= 28u)
                                unclaimedOreSignCache_.push_back(pt);
                        }
                    } else if(!hasLiveSign)
                    {
                        knownOreSpots_.erase(ptKey);
                    }
                }
            }

            if(owner == myOwner)
            {
                if(aii.isBorder(pt))
                {
                    borderlandDist_[ptKey] = 0u;
                    nearBorderlandMask_[ptKey] = 1u;
                    scratchBfsQueue_.push_back(pt);
                }

                if(const noBase* obj = gwb.getNO(pt); obj && obj->getGOT() == GO_Type::Flag)
                    ownedFlagsCache_.push_back(static_cast<const noFlag*>(obj));

                if(aii.getSurfaceResource(pt) == AISurfaceResource::Wood)
                {
                    if(isMountainBlockingTree(gwb, aii, pt))
                    {
                        forestedMountainCache_.push_back(pt);
                    } else
                    {
                        const WorldDescription& desc = gwb.getDescription();
                        const bool nearNeutralWalkable = gwb.checkPointsInRadius(
                          pt, 3,
                          [&](const MapPoint nb, unsigned) {
                              if(!nb.isValid() || gwb.getNode(nb).owner != 0u)
                                  return false;
                              if(gwb.calcVisiblityWithAllies(nb, myId) == Visibility::Invisible)
                                  return false;
                              const MapNode& nbNode = gwb.getNode(nb);
                              return desc.get(nbNode.t1).is(ETerrain::Walkable)
                                     || desc.get(nbNode.t2).is(ETerrain::Walkable);
                          },
                          false);
                        if(nearNeutralWalkable)
                            borderForestCache_.push_back(pt);
                        if(isFlatBuildableTerrain(gwb, pt))
                            flatForestCache_.push_back(pt);
                    }
                }

                const BuildingQuality bq = aii.getBuildingQuality(pt);
                if(bq != BuildingQuality::Nothing && bq != BuildingQuality::Flag)
                {
                    candidateCache_.push_back(pt);
                    switch(bq)
                    {
                        case BuildingQuality::Mine: mineCandidates_.push_back(pt); break;
                        case BuildingQuality::Hut: hutCandidates_.push_back(pt); break;
                        case BuildingQuality::House:
                            hutCandidates_.push_back(pt);
                            houseCandidates_.push_back(pt);
                            break;
                        case BuildingQuality::Castle:
                            hutCandidates_.push_back(pt);
                            houseCandidates_.push_back(pt);
                            castleCandidates_.push_back(pt);
                            break;
                        case BuildingQuality::Harbor:
                            hutCandidates_.push_back(pt);
                            houseCandidates_.push_back(pt);
                            castleCandidates_.push_back(pt);
                            harborCandidates_.push_back(pt);
                            break;
                        default: break;
                    }
                }
            } else if(owner == 0u)
            {
                if(isVisible
                   && (aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine
                       || (aii.getSurfaceResource(pt) == AISurfaceResource::Wood && isMineableMountainTerrain(gwb, pt))))
                {
                    unclaimedMountainCache_.push_back(pt);
                }
            } else
            {
                const unsigned pid = static_cast<unsigned>(owner - 1u);
                if(pid < numPlayers && aii.isPlayerAttackable(static_cast<unsigned char>(pid)) && isVisible
                   && getLandDistanceFromOwnTerritory(pt) <= ENEMY_BORDER_MAX_LAND_DIST)
                {
                    for(const Direction dir : helpers::EnumRange<Direction>{})
                    {
                        const MapPoint nb = gwb.getNeighbour(pt, dir);
                        if(nb.isValid() && gwb.getNode(nb).owner != owner)
                        {
                            enemyBorderCache_.push_back(pt);
                            break;
                        }
                    }
                }
            }
        }
    }

    // Exakte Borderland-Vormaske: jedes eigene Feld mit Borderland > 0 liegt innerhalb von RES_RADIUS[Borderland]
    // Schritten (ausschliesslich ueber eigene Felder) zu einem eigenen Grenzfeld
    constexpr unsigned borderRadius = RES_RADIUS[AIResource::Borderland];
    for(size_t head = 0u; head < scratchBfsQueue_.size(); ++head)
    {
        const MapPoint cur = scratchBfsQueue_[head];
        const unsigned curIdx = static_cast<unsigned>(cur.y) * width + cur.x;
        const unsigned curDist = borderlandDist_[curIdx];
        if(curDist >= borderRadius)
            continue;
        const uint8_t nextDist = static_cast<uint8_t>(curDist + 1u);
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint nb = gwb.getNeighbour(cur, dir);
            if(!nb.isValid())
                continue;
            const unsigned nbIdx = static_cast<unsigned>(nb.y) * width + nb.x;
            if(borderlandDist_[nbIdx] <= nextDist || gwb.getNode(nb).owner != myOwner)
                continue;
            borderlandDist_[nbIdx] = nextDist;
            nearBorderlandMask_[nbIdx] = 1u;
            scratchBfsQueue_.push_back(nb);
        }
    }

    const std::vector<const noFlag*>& mainFlags = collectMainNetworkFlags();
    mainFlagPosCache_.reserve(mainFlags.size());
    distToMainFlagCache_.assign(totalTiles, 255u);
    scratchBfsQueue_.clear();
    for(const noFlag* flag : mainFlags)
    {
        if(flag && flag->getPos().isValid())
        {
            const MapPoint fPos = flag->getPos();
            mainFlagPosCache_.push_back(fPos);
            const unsigned fIdx = static_cast<unsigned>(fPos.y) * width + fPos.x;
            if(distToMainFlagCache_[fIdx] != 0u)
            {
                distToMainFlagCache_[fIdx] = 0u;
                scratchBfsQueue_.push_back(fPos);
            }
        }
    }

    // Uneingeschraenkte 6-Nachbarn-Hex-BFS bis Tiefe 45 (exakt gleich min gwb.calcDistance fuer alle Distanzen <= 45)
    constexpr unsigned MAX_MAIN_FLAG_BFS_DEPTH = 45u;
    for(size_t head = 0u; head < scratchBfsQueue_.size(); ++head)
    {
        const MapPoint cur = scratchBfsQueue_[head];
        const unsigned curIdx = static_cast<unsigned>(cur.y) * width + cur.x;
        const unsigned curDist = distToMainFlagCache_[curIdx];
        if(curDist >= MAX_MAIN_FLAG_BFS_DEPTH)
            continue;
        const uint8_t nextDist = static_cast<uint8_t>(curDist + 1u);
        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const MapPoint nb = gwb.getNeighbour(cur, dir);
            if(!nb.isValid())
                continue;
            const unsigned nbIdx = static_cast<unsigned>(nb.y) * width + nb.x;
            if(distToMainFlagCache_[nbIdx] <= nextDist)
                continue;
            distToMainFlagCache_[nbIdx] = nextDist;
            scratchBfsQueue_.push_back(nb);
        }
    }

    reservedTrainingCastleSpotsValid_ = false;
    candidateCacheValid_ = true;
}

void SmartFairAI::refreshReservedTrainingCastleSpots() const
{
    if(reservedTrainingCastleSpotsValid_)
        return;

    reservedTrainingCastleSpots_.clear();

    // Solange noch nicht alle gewuenschten Hinterland-Ausbildungsburgen stehen (1 in Stufe 1, 2 ab Stufe 2),
    // 1-2 beste HQ-nahe Castle-Plaetze reservieren, damit Bauernhoefe, Foerster, Baracken und Strassen sie nicht verbauen
    const unsigned desiredTrainingSlots =
      (secondTrainingFortUnlocked_ || economyExpansionStage_ >= 2u) ? MAX_TRAINING_FORTRESSES_STAGE2
                                                                    : MAX_TRAINING_FORTRESSES_STAGE1;
    const bool needsReservedCastleSpot =
      (countDedicatedTrainingFortressesOrSites() < desiredTrainingSlots)
      || (hasFallbackTrainingFortress() && countSafeBacklandFortresses() < static_cast<unsigned>(trainingForts_.size()));
    if(needsReservedCastleSpot)
    {
        const unsigned width = gwb.getWidth();
        const unsigned char myId = aii.getPlayerId();
        const nobHQ* hq = aii.getHeadquarter();
        const MapPoint hqPos = hq ? hq->getPos() : MapPoint::invalid();
        std::vector<std::pair<double, MapPoint>> castleCandidates;

        for(const MapPoint pt : castleCandidates_)
        {
            if(gwb.isMilitaryBuildingNearNode(pt, myId))
                continue;

            const unsigned ptKey = static_cast<unsigned>(pt.y) * width + pt.x;
            const auto cdIt = blockedSiteCooldown_.find(ptKey);
            if(cdIt != blockedSiteCooldown_.end() && (currentGF_ - cdIt->second) < BLOCKED_SITE_COOLDOWN_GF)
                continue;
            const auto unreachIt = tempUnreachableCooldown_.find(ptKey);
            if(unreachIt != tempUnreachableCooldown_.end()
               && (currentGF_ - unreachIt->second) < TEMP_UNREACHABLE_TRAINING_COOLDOWN_GF)
            {
                continue;
            }

            const MapPoint flagPos = gwb.getNeighbour(pt, Direction::SouthEast);
            if(!flagPos.isValid() || !aii.isOwnTerritory(flagPos))
                continue;

            const unsigned minFlagDist = getDistanceToNearestMainFlag(flagPos);
            if(minFlagDist == std::numeric_limits<unsigned>::max() || minFlagDist > 36u)
                continue;

            double score = isFrontlineBuilding(pt) ? 0.0 : 1000.0;
            if(isApproachingEnemyZone(pt))
                score -= 200.0;
            if(!trainingForts_.empty())
            {
                unsigned minTrainingDist = std::numeric_limits<unsigned>::max();
                for(const TrainingFortSlot& slot : trainingForts_)
                {
                    if(slot.pos.isValid())
                        minTrainingDist = std::min(minTrainingDist, gwb.calcDistance(pt, slot.pos));
                }
                if(minTrainingDist < SECOND_TRAINING_FORT_MIN_SPACING)
                    score -= 100.0;
            }
            if(hqPos.isValid())
                score -= static_cast<double>(gwb.calcDistance(pt, hqPos)) * 4.0;
            score -= static_cast<double>(minFlagDist) * 1.5;
            if(aii.isBuildingNearby(BuildingType::Mint, pt, 14))
                score += 40.0;
            if(aii.isBuildingNearby(BuildingType::GoldMine, pt, 18))
                score += 20.0;

            castleCandidates.emplace_back(score, pt);
        }

        if(!castleCandidates.empty())
        {
            std::sort(castleCandidates.begin(), castleCandidates.end(),
                      [](const auto& a, const auto& b) { return a.first > b.first; });
            reservedTrainingCastleSpots_.push_back(castleCandidates.front().second);

            // Auf Karten mit genuegend freien Castle-Plaetzen einen zweiten unabhaengigen Ausweichplatz sichern
            if(castleCandidates.size() >= 4u)
            {
                const MapPoint firstSpot = castleCandidates.front().second;
                for(size_t i = 1u; i < castleCandidates.size(); ++i)
                {
                    if(gwb.calcDistance(castleCandidates[i].second, firstSpot) >= 5u)
                    {
                        reservedTrainingCastleSpots_.push_back(castleCandidates[i].second);
                        break;
                    }
                }
            }
        }
    }

    reservedTrainingCastleSpotsValid_ = true;
}

unsigned SmartFairAI::getDistanceToNearestMainFlag(MapPoint pos) const
{
    refreshMapCaches();
    if(!pos.isValid())
        return std::numeric_limits<unsigned>::max();
    const size_t idx = static_cast<size_t>(pos.y) * gwb.getWidth() + pos.x;
    if(idx >= distToMainFlagCache_.size())
        return std::numeric_limits<unsigned>::max();
    const uint8_t d = distToMainFlagCache_[idx];
    return (d >= 255u) ? std::numeric_limits<unsigned>::max() : static_cast<unsigned>(d);
}

int SmartFairAI::getBorderlandValue(MapPoint pos) const
{
    if(!pos.isValid())
        return 0;
    refreshMapCaches();
    if(aii.isOwnTerritory(pos))
    {
        const size_t idx = static_cast<size_t>(pos.y) * gwb.getWidth() + pos.x;
        if(idx < nearBorderlandMask_.size() && nearBorderlandMask_[idx] == 0u)
            return 0;
    }
    return aii.calcResourceValue(pos, AIResource::Borderland);
}

void SmartFairAI::ensureTickVisibleEnemies() const
{
    if(tickCtx_.visibleEnemiesValid)
        return;

    tickCtx_.visibleEnemyMils.clear();
    tickCtx_.visibleEnemyAttackableWhs.clear();
    const unsigned numPlayers = aii.getNumPlayers();
    const unsigned char myId = aii.getPlayerId();

    for(unsigned pid = 0u; pid < numPlayers; ++pid)
    {
        if(pid == myId || !aii.isPlayerAttackable(static_cast<unsigned char>(pid)))
            continue;

        // Auch verbliebene Militaergebaeude bereits besiegter (HQ-/Lagerhaus-loser) Gegner beruecksichtigen,
        // damit die KI sie konsequent einnimmt und sich niemals einbaut
        const GamePlayer& enemy = gwb.getPlayer(pid);
        const BuildingRegister& reg = enemy.getBuildingRegister();
        for(const nobMilitary* mil : reg.getMilitaryBuildings())
        {
            if(mil && gwb.calcVisiblityWithAllies(mil->getPos(), myId) != Visibility::Invisible)
                tickCtx_.visibleEnemyMils.push_back(mil);
        }
        for(const nobBaseWarehouse* wh : reg.getStorehouses())
        {
            if(!wh || wh->getBuildingType() == BuildingType::Storehouse)
                continue;
            if(gwb.calcVisiblityWithAllies(wh->getPos(), myId) != Visibility::Invisible)
                tickCtx_.visibleEnemyAttackableWhs.push_back(wh);
        }
    }
    tickCtx_.visibleEnemiesValid = true;
}

void SmartFairAI::ensureTickWoodcutterContext() const
{
    if(tickCtx_.woodcutterValid)
        return;

    const unsigned workRadius = getWoodcutterWorkRadius(gwb);
    tickCtx_.woodcutterWorkRadius = workRadius;
    tickCtx_.uncoveredMountainTrees.clear();
    tickCtx_.uncoveredUnconnectedTrees.clear();
    tickCtx_.uncoveredBorderTrees.clear();
    tickCtx_.uncoveredFlatTrees.clear();
    tickCtx_.needsFlatForestClearing = false;

    for(const MapPoint pt : getForestedMountainPoints())
    {
        if(!isTreeCoveredByWoodcutter(pt, workRadius))
            tickCtx_.uncoveredMountainTrees.push_back(pt);
    }

    if(!unconnectedSiteFirstSeenGF_.empty())
    {
        const unsigned width = gwb.getWidth();
        std::unordered_set<unsigned> seenUnconn;
        for(const auto& [siteKey, firstGF] : unconnectedSiteFirstSeenGF_)
        {
            (void)firstGF;
            const MapPoint sitePos(static_cast<MapCoord>(siteKey % width), static_cast<MapCoord>(siteKey / width));
            if(!sitePos.isValid())
                continue;
            gwb.forEachPointInRadius(sitePos, 4, [&](const MapPoint pt, unsigned) {
                if(!pt.isValid() || !aii.isOwnTerritory(pt) || aii.getSurfaceResource(pt) != AISurfaceResource::Wood)
                    return;
                const unsigned treeKey = static_cast<unsigned>(pt.y) * width + pt.x;
                if(seenUnconn.find(treeKey) != seenUnconn.end())
                    return;
                if(!isTreeCoveredByWoodcutter(pt, workRadius))
                {
                    seenUnconn.insert(treeKey);
                    tickCtx_.uncoveredUnconnectedTrees.push_back(pt);
                }
            });
        }
    }

    for(const MapPoint pt : getBorderForestPoints())
    {
        if(distanceToNearestBuildingOrSite(pt, BuildingType::Forester) > 6u
           && !isTreeCoveredByWoodcutter(pt, workRadius))
        {
            tickCtx_.uncoveredBorderTrees.push_back(pt);
        }
    }

    const std::vector<MapPoint>& flatForests = getFlatForestPoints();
    if(!flatForests.empty())
    {
        const unsigned char myId = aii.getPlayerId();
        unsigned freeCastleSpots = 0u;
        unsigned goodFarmSpots = 0u;
        const bool wantsMoreFarms = (aii.getBuildings(BuildingType::Farm).size() < getMaxFarms());
        for(const MapPoint cand : getCandidatePointsForBuilding(BuildingType::Fortress))
        {
            if(freeCastleSpots < 6u && !gwb.isMilitaryBuildingNearNode(cand, myId))
                ++freeCastleSpots;
            if(wantsMoreFarms && goodFarmSpots < 2u && !aii.isBuildingNearby(BuildingType::Farm, cand, 4)
               && !aii.isBuildingNearby(BuildingType::Forester, cand, 5)
               && countFarmableTilesInRadius2(cand) >= FARM_MIN_TILES_NORMAL)
            {
                ++goodFarmSpots;
            }
            if(freeCastleSpots >= 6u && (!wantsMoreFarms || goodFarmSpots >= 2u))
                break;
        }
        const bool needsGoodFarmSpot = wantsMoreFarms && (goodFarmSpots < 2u);
        tickCtx_.needsFlatForestClearing = (freeCastleSpots < 6u || needsGoodFarmSpot);
        if(tickCtx_.needsFlatForestClearing)
        {
            for(const MapPoint pt : flatForests)
            {
                if(distanceToNearestBuildingOrSite(pt, BuildingType::Forester) > 6u
                   && !isTreeCoveredByWoodcutter(pt, workRadius))
                {
                    tickCtx_.uncoveredFlatTrees.push_back(pt);
                }
            }
        }
    }

    tickCtx_.woodcutterValid = true;
}

void SmartFairAI::ensureTickFisheryContext() const
{
    if(tickCtx_.fisheryValid)
        return;

    const unsigned width = gwb.getWidth();
    const unsigned height = gwb.getHeight();
    const size_t totalTiles = static_cast<size_t>(width) * height;
    const unsigned char myId = aii.getPlayerId();
    const unsigned fisherWorkRadius = nofFarmhand::getWorkRadius(gwb.getGGS(), Job::Fisher);

    tickCtx_.fisherWorkRadius = fisherWorkRadius;
    tickCtx_.freshCoastalWaterMask.assign(totalTiles, 0u);
    tickCtx_.freshFishShoreMask.assign(totalTiles, 0u);
    tickCtx_.nearFreshFishShoreMask.assign(totalTiles, 0u);

    const PathConditionHuman humanCond(gwb);
    std::vector<std::pair<MapPoint, unsigned>> bfsQueue;

    for(unsigned y = 0u; y < height; ++y)
    {
        for(unsigned x = 0u; x < width; ++x)
        {
            const MapPoint pt(static_cast<MapCoord>(x), static_cast<MapCoord>(y));
            if(!gwb.isWaterPoint(pt))
                continue;
            if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                continue;
            const unsigned key = y * width + x;
            if(depletedFishWaterNodes_.count(key) != 0u)
                continue;

            bool hasWaterNeighbor = false;
            std::array<MapPoint, 6> landNeighbors;
            size_t landCount = 0u;
            for(const MapPoint nb : gwb.getNeighbours(pt))
            {
                if(!nb.isValid())
                    continue;
                if(gwb.isWaterPoint(nb))
                    hasWaterNeighbor = true;
                else
                    landNeighbors[landCount++] = nb;
            }
            if(!hasWaterNeighbor || landCount == 0u)
                continue;

            tickCtx_.freshCoastalWaterMask[key] = 1u;
            for(size_t i = 0u; i < landCount; ++i)
            {
                const MapPoint shorePt = landNeighbors[i];
                const unsigned sKey = static_cast<unsigned>(shorePt.y) * width + shorePt.x;
                if(tickCtx_.freshFishShoreMask[sKey] == 0u && humanCond.isNodeOk(shorePt))
                {
                    tickCtx_.freshFishShoreMask[sKey] = 1u;
                    tickCtx_.nearFreshFishShoreMask[sKey] = 1u;
                    bfsQueue.emplace_back(shorePt, 0u);
                }
            }
        }
    }

    for(size_t head = 0u; head < bfsQueue.size(); ++head)
    {
        const auto [curPt, dist] = bfsQueue[head];
        if(dist >= fisherWorkRadius)
            continue;
        for(const MapPoint nb : gwb.getNeighbours(curPt))
        {
            if(!nb.isValid())
                continue;
            const unsigned nbKey = static_cast<unsigned>(nb.y) * width + nb.x;
            if(tickCtx_.nearFreshFishShoreMask[nbKey] != 0u)
                continue;
            tickCtx_.nearFreshFishShoreMask[nbKey] = 1u;
            bfsQueue.emplace_back(nb, dist + 1u);
        }
    }

    tickCtx_.fisheryValid = true;
}

void SmartFairAI::markDepletedFishArea(MapPoint pos, bool engineConfirmedOutOfResources)
{
    if(!pos.isValid())
        return;

    const unsigned width = gwb.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };
    depletedFisherySpots_.insert(encode(pos));

    const unsigned fisherWorkRadius = nofFarmhand::getWorkRadius(gwb.getGGS(), Job::Fisher);
    const PathConditionHuman humanCond(gwb);

    gwb.forEachPointInRadius(
      pos, static_cast<unsigned short>(fisherWorkRadius),
      [&](const MapPoint shorePt, unsigned) {
          if(!shorePt.isValid() || !humanCond.isNodeOk(shorePt))
              return;
          const bool reachable = engineConfirmedOutOfResources ? (shorePt != pos && gwb.findHumanPath(pos, shorePt, 20u))
                                                               : canFarmhandReachTarget(gwb, pos, shorePt, 20u);
          if(!reachable)
              return;
          for(const MapPoint nb : gwb.getNeighbours(shorePt))
          {
              if(nb.isValid() && gwb.isWaterPoint(nb))
                  depletedFishWaterNodes_.insert(encode(nb));
          }
      },
      false);

    tickCtx_.fisheryValid = false;
    validSiteMemo_.clear();
}

void SmartFairAI::ensureTickOwnMilAndHqPositions() const
{
    if(tickCtx_.ownMilAndHqValid)
        return;

    tickCtx_.ownMilAndHqPositions.clear();
    if(const nobHQ* hq = aii.getHeadquarter())
        tickCtx_.ownMilAndHqPositions.push_back(hq->getPos());
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil)
            tickCtx_.ownMilAndHqPositions.push_back(mil->getPos());
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(site && isMilitaryBuildingType(site->getBuildingType()))
            tickCtx_.ownMilAndHqPositions.push_back(site->getPos());
    }
    tickCtx_.ownMilAndHqValid = true;
}

void SmartFairAI::ensureTickEnemyStrategicBuildings() const
{
    if(tickCtx_.enemyStrategicValid)
        return;

    tickCtx_.visibleEnemyStrategicBuildings.clear();
    const unsigned numPlayers = aii.getNumPlayers();
    const unsigned char myId = aii.getPlayerId();
    const unsigned width = gwb.getWidth();
    constexpr BuildingType trackedTypes[] = {BuildingType::Catapult, BuildingType::GoldMine, BuildingType::IronMine,
                                             BuildingType::CoalMine, BuildingType::GraniteMine};

    const auto recordVisibleEnemyGoldMine = [&](MapPoint pt) {
        const unsigned key = static_cast<unsigned>(pt.y) * width + pt.x;
        const Resource res = gwb.getNode(pt).resources;
        if(res.getType() == ResourceType::Gold && res.getAmount() > 0u)
        {
            if(depletedMineSpots_.find(key) == depletedMineSpots_.end())
                knownOreSpots_[key] = BuildingType::GoldMine;
            observedGoldDefenseSpots_[key] = currentGF_;
        }
    };

    for(unsigned pid = 0u; pid < numPlayers; ++pid)
    {
        if(pid == myId || !aii.isPlayerAttackable(static_cast<unsigned char>(pid)))
            continue;
        const GamePlayer& enemy = gwb.getPlayer(pid);

        const uint8_t expectedOwner = static_cast<uint8_t>(pid + 1u);
        const BuildingRegister& reg = enemy.getBuildingRegister();

        for(const nobBaseWarehouse* wh : reg.getStorehouses())
        {
            if(!wh)
                continue;
            const BuildingType bt = wh->getBuildingType();
            if(bt != BuildingType::Headquarters && bt != BuildingType::Storehouse)
                continue;
            const MapPoint pt = wh->getPos();
            if(!pt.isValid() || gwb.getNode(pt).owner != expectedOwner)
                continue;
            if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                continue;
            tickCtx_.visibleEnemyStrategicBuildings.push_back({pt, expectedOwner, bt});
        }

        for(const BuildingType bt : trackedTypes)
        {
            for(const nobUsual* bld : reg.getBuildings(bt))
            {
                if(!bld)
                    continue;
                const MapPoint pt = bld->getPos();
                if(!pt.isValid() || gwb.getNode(pt).owner != expectedOwner)
                    continue;
                if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                    continue;
                tickCtx_.visibleEnemyStrategicBuildings.push_back({pt, expectedOwner, bt});
                if(bt == BuildingType::GoldMine)
                    recordVisibleEnemyGoldMine(pt);
            }
        }

        // Auch sichtbare feindliche Goldminen- und Katapult-Baustellen sofort strategisch erfassen (100% fair)
        for(const noBuildingSite* site : reg.getBuildingSites())
        {
            if(!site)
                continue;
            const BuildingType bt = site->getBuildingType();
            if(bt != BuildingType::GoldMine && bt != BuildingType::Catapult)
                continue;
            const MapPoint pt = site->getPos();
            if(!pt.isValid() || gwb.getNode(pt).owner != expectedOwner)
                continue;
            if(gwb.calcVisiblityWithAllies(pt, myId) == Visibility::Invisible)
                continue;
            tickCtx_.visibleEnemyStrategicBuildings.push_back({pt, expectedOwner, bt});
            if(bt == BuildingType::GoldMine)
                recordVisibleEnemyGoldMine(pt);
        }
    }

    tickCtx_.enemyStrategicValid = true;
}

void SmartFairAI::ensureTickDirectionalContext() const
{
    if(tickCtx_.directionalValid)
        return;

    MapPoint hqPos = MapPoint::invalid();
    if(const nobHQ* hq = aii.getHeadquarter())
    {
        hqPos = hq->getPos();
    } else
    {
        for(const nobBaseWarehouse* wh : aii.getStorehouses())
        {
            if(wh && wh->getPos().isValid())
            {
                hqPos = wh->getPos();
                break;
            }
        }
    }

    tickCtx_.dirHqPos = hqPos;
    tickCtx_.dirSectorCounts = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    tickCtx_.dirMinSectorCount = 0u;

    if(hqPos.isValid())
    {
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

        for(const nobMilitary* mil : aii.getMilitaryBuildings())
        {
            if(mil && mil->getPos() != hqPos)
                ++tickCtx_.dirSectorCounts[getSector(mil->getPos())];
        }
        for(const noBuildingSite* site : aii.getBuildingSites())
        {
            if(site && isMilitaryBuildingType(site->getBuildingType()) && site->getPos() != hqPos)
                ++tickCtx_.dirSectorCounts[getSector(site->getPos())];
        }

        tickCtx_.dirMinSectorCount =
          *std::min_element(tickCtx_.dirSectorCounts.begin(), tickCtx_.dirSectorCounts.end());
    }

    tickCtx_.directionalValid = true;
}

void SmartFairAI::ensureTickBorderStrongholdContext() const
{
    if(tickCtx_.borderStrongholdValid)
        return;

    tickCtx_.borderStrongholdEnemies.clear();
    tickCtx_.borderFortressUncoveredOwnMils.clear();
    tickCtx_.borderWatchtowerUncoveredOwnMils.clear();

    for(const nobMilitary* enemy : findReachableEnemyMilitaryBuildings())
    {
        if(!enemy)
            continue;
        const MapPoint ePos = enemy->getPos();
        tickCtx_.borderStrongholdEnemies.push_back(
          {enemy, ePos, countOwnFrontFortressesNear(ePos, 26u) == 0u,
           countOwnStrongholdsNear(ePos, 22u, true) == 0u});
    }

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const MapPoint mPos = mil->getPos();
        const bool isFront = isFrontlineBuilding(mPos);
        const bool isApproach = isFront || isApproachingEnemyZone(mPos);
        if(isFront && countOwnStrongholdsNear(mPos, BORDER_WATCHTOWER_COVER_RADIUS, true) == 0u)
            tickCtx_.borderWatchtowerUncoveredOwnMils.push_back(mPos);
        if(isApproach && countOwnFrontFortressesNear(mPos, BORDER_FORTRESS_COVER_RADIUS) == 0u)
            tickCtx_.borderFortressUncoveredOwnMils.push_back(mPos);
    }

    tickCtx_.borderStrongholdValid = true;
}

void SmartFairAI::ensureTickTerritoryWatchtowerContext() const
{
    if(tickCtx_.territoryWatchtowerValid)
        return;

    tickCtx_.uncoveredTerritoryWatchtowerAnchors.clear();

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || isTrainingFortress(mil))
            continue;
        const MapPoint mPos = mil->getPos();
        if(countOwnStrongholdsNear(mPos, WATCHTOWER_GRID_COVER_RADIUS, true) == 0u)
        {
            const unsigned weight = (isFrontlineBuilding(mPos) || isApproachingEnemyZone(mPos)) ? 2u : 1u;
            tickCtx_.uncoveredTerritoryWatchtowerAnchors.emplace_back(mPos, weight);
        }
    }
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || wh->getBuildingType() == BuildingType::Headquarters)
            continue;
        const MapPoint wPos = wh->getPos();
        if(countOwnStrongholdsNear(wPos, WATCHTOWER_GRID_COVER_RADIUS, true) == 0u)
            tickCtx_.uncoveredTerritoryWatchtowerAnchors.emplace_back(wPos, 2u);
    }
    constexpr BuildingType oreMineTypes[] = {BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GoldMine};
    for(const BuildingType mt : oreMineTypes)
    {
        for(const nobUsual* mine : aii.getBuildings(mt))
        {
            if(!mine)
                continue;
            const MapPoint minePos = mine->getPos();
            if(countOwnStrongholdsNear(minePos, WATCHTOWER_GRID_COVER_RADIUS, true) == 0u)
                tickCtx_.uncoveredTerritoryWatchtowerAnchors.emplace_back(minePos, 1u);
        }
    }

    tickCtx_.territoryWatchtowerValid = true;
}

void SmartFairAI::ensureTickTerritoryHolders() const
{
    if(tickCtx_.territoryHoldersValid)
        return;

    tickCtx_.territoryHolders.clear();
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->isBeingCaptured())
            continue;
        const unsigned r = queryMilitaryRadius(mil, false);
        if(r > 0u)
            tickCtx_.territoryHolders.push_back({mil->getPos(), r});
    }
    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        if(!site || !isMilitaryBuildingType(site->getBuildingType()))
            continue;
        const unsigned r = getMilitaryRadiusForType(site->getBuildingType());
        if(r > 0u)
            tickCtx_.territoryHolders.push_back({site->getPos(), r});
    }
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh || wh->getBuildingType() == BuildingType::Storehouse)
            continue;
        const unsigned r = queryMilitaryRadius(wh, false);
        if(r > 0u)
            tickCtx_.territoryHolders.push_back({wh->getPos(), r});
    }

    tickCtx_.territoryHoldersValid = true;
}

const std::vector<MapPoint>& SmartFairAI::getOwnedCandidatePoints() const
{
    refreshMapCaches();
    return candidateCache_;
}

const std::vector<MapPoint>& SmartFairAI::getCandidatePointsForBuilding(BuildingType bType) const
{
    refreshMapCaches();
    switch(BUILDING_SIZE[bType])
    {
        case BuildingQuality::Mine: return mineCandidates_;
        case BuildingQuality::Hut: return hutCandidates_;
        case BuildingQuality::House: return houseCandidates_;
        case BuildingQuality::Castle: return castleCandidates_;
        case BuildingQuality::Harbor: return harborCandidates_;
        default: return candidateCache_;
    }
}

const std::vector<MapPoint>& SmartFairAI::getUnclaimedMountainPoints() const
{
    refreshMapCaches();
    return unclaimedMountainCache_;
}

const std::vector<MapPoint>& SmartFairAI::getForestedMountainPoints() const
{
    refreshMapCaches();
    return forestedMountainCache_;
}

const std::vector<MapPoint>& SmartFairAI::getBorderForestPoints() const
{
    refreshMapCaches();
    return borderForestCache_;
}

const std::vector<MapPoint>& SmartFairAI::getFlatForestPoints() const
{
    refreshMapCaches();
    return flatForestCache_;
}

const std::vector<MapPoint>& SmartFairAI::getVisibleGoldSignPoints() const
{
    refreshMapCaches();
    return visibleGoldSignCache_;
}

const std::vector<MapPoint>& SmartFairAI::getUnclaimedOreSignPoints() const
{
    refreshMapCaches();
    return unclaimedOreSignCache_;
}

const std::vector<MapPoint>& SmartFairAI::getEnemyBorderPoints() const
{
    refreshMapCaches();
    return enemyBorderCache_;
}

const std::vector<MapPoint>& SmartFairAI::getMainNetworkFlagPositions() const
{
    refreshMapCaches();
    return mainFlagPosCache_;
}

const std::vector<MapPoint>& SmartFairAI::getReservedTrainingCastleSpots() const
{
    refreshMapCaches();
    refreshReservedTrainingCastleSpots();
    return reservedTrainingCastleSpots_;
}

const std::vector<const noFlag*>& SmartFairAI::getOwnedFlags() const
{
    refreshMapCaches();
    return ownedFlagsCache_;
}

const std::vector<const nobMilitary*>& SmartFairAI::findVisibleEnemyMilitaryBuildings() const
{
    ensureTickVisibleEnemies();
    return tickCtx_.visibleEnemyMils;
}

const std::vector<const nobMilitary*>& SmartFairAI::findReachableEnemyMilitaryBuildings() const
{
    if(!tickCtx_.reachableEnemiesValid)
    {
        tickCtx_.reachableEnemyMils.clear();
        for(const nobMilitary* mil : findVisibleEnemyMilitaryBuildings())
        {
            if(mil && getLandDistanceFromOwnTerritory(mil->getPos()) <= ENEMY_MILITARY_MAX_LAND_DIST)
                tickCtx_.reachableEnemyMils.push_back(mil);
        }
        tickCtx_.reachableEnemiesValid = true;
    }
    return tickCtx_.reachableEnemyMils;
}

const std::vector<const nobBaseWarehouse*>& SmartFairAI::findVisibleEnemyAttackableWarehouses() const
{
    ensureTickVisibleEnemies();
    return tickCtx_.visibleEnemyAttackableWhs;
}
