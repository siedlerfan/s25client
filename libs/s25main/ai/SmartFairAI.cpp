// libs/s25main/ai/SmartFairAI.cpp
#include "SmartFairAI.h"
#include "GamePlayer.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHarborBuilding.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "gameData/BuildingProperties.h"
#include "helpers/EnumRange.h"
#include "nodeObjs/noBuildingSite.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noRoadNode.h"
#include "nodeObjs/noSign.h"
#include "world/GameWorldBase.h"
#include <algorithm>
#include <cmath>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace {
// SFINAE-Adapter für kompatible Zugriffe auf RTTR-Klassen unabhängig von camelCase/PascalCase
template<typename T, typename = void>
struct HasLowercaseGetPos : std::false_type
{};
template<typename T>
struct HasLowercaseGetPos<T, std::void_t<decltype(std::declval<const T&>().getPos())>> : std::true_type
{};

template<typename T>
MapPoint getObjPos(const T* obj)
{
    if constexpr(HasLowercaseGetPos<T>::value)
        return obj->getPos();
    else
        return obj->GetPos();
}

template<typename T, typename = void>
struct HasLowercaseGetWidth : std::false_type
{};
template<typename T>
struct HasLowercaseGetWidth<T, std::void_t<decltype(std::declval<const T&>().getWidth())>> : std::true_type
{};

unsigned getMapWidth(const GameWorldBase& gwb)
{
    if constexpr(HasLowercaseGetWidth<GameWorldBase>::value)
        return gwb.getWidth();
    else
        return gwb.GetWidth();
}

unsigned getMapHeight(const GameWorldBase& gwb)
{
    if constexpr(HasLowercaseGetWidth<GameWorldBase>::value)
        return gwb.getHeight();
    else
        return gwb.GetHeight();
}

template<typename T, typename = void>
struct HasLowercasePointsInRadius : std::false_type
{};
template<typename T>
struct HasLowercasePointsInRadius<
  T, std::void_t<decltype(std::declval<const T&>().getPointsInRadius(std::declval<MapPoint>(), 1u))>> : std::true_type
{};

auto getPointsInRadius(const GameWorldBase& gwb, MapPoint center, unsigned radius)
{
    if constexpr(HasLowercasePointsInRadius<GameWorldBase>::value)
        return gwb.getPointsInRadius(center, radius);
    else
        return gwb.GetPointsInRadius(center, radius);
}

template<typename T, typename = void>
struct HasLowercaseCalcDistance : std::false_type
{};
template<typename T>
struct HasLowercaseCalcDistance<
  T, std::void_t<decltype(std::declval<const T&>().calcDistance(std::declval<MapPoint>(), std::declval<MapPoint>()))>>
    : std::true_type
{};

unsigned calcDistance(const GameWorldBase& gwb, MapPoint a, MapPoint b)
{
    if constexpr(HasLowercaseCalcDistance<GameWorldBase>::value)
        return gwb.calcDistance(a, b);
    else
        return gwb.CalcDistance(a, b);
}

template<typename T, typename = void>
struct HasLowercaseGetNeighbour : std::false_type
{};
template<typename T>
struct HasLowercaseGetNeighbour<
  T, std::void_t<decltype(std::declval<const T&>().getNeighbour(std::declval<MapPoint>(), std::declval<Direction>()))>>
    : std::true_type
{};

MapPoint getNeighbour(const GameWorldBase& gwb, MapPoint pt, Direction dir)
{
    if constexpr(HasLowercaseGetNeighbour<GameWorldBase>::value)
        return gwb.getNeighbour(pt, dir);
    else
        return gwb.GetNeighbour(pt, dir);
}

template<typename T, typename = void>
struct HasLowercaseSoldiersForAttack : std::false_type
{};
template<typename T>
struct HasLowercaseSoldiersForAttack<
  T, std::void_t<decltype(std::declval<const T&>().getNumSoldiersForAttack(std::declval<MapPoint>(), 0u))>>
    : std::true_type
{};

unsigned getNumSoldiersForAttack(const GameWorldBase& gwb, MapPoint target, unsigned char playerId)
{
    if constexpr(HasLowercaseSoldiersForAttack<GameWorldBase>::value)
        return gwb.getNumSoldiersForAttack(target, playerId);
    else
        return gwb.GetNumSoldiersForAttack(target, playerId);
}

template<typename T, typename = void>
struct HasLowercaseIsGoldDisabled : std::false_type
{};
template<typename T>
struct HasLowercaseIsGoldDisabled<T, std::void_t<decltype(std::declval<const T&>().isGoldDisabled())>> : std::true_type
{};

bool isMilitaryGoldDisabled(const nobMilitary* mil)
{
    if constexpr(HasLowercaseIsGoldDisabled<nobMilitary>::value)
        return mil->isGoldDisabled();
    else
        return mil->IsGoldDisabled();
}

template<typename T, typename = void>
struct HasLowercaseGetNumTroops : std::false_type
{};
template<typename T>
struct HasLowercaseGetNumTroops<T, std::void_t<decltype(std::declval<const T&>().getNumTroops())>> : std::true_type
{};

unsigned getMilitaryNumTroops(const nobMilitary* mil)
{
    if constexpr(HasLowercaseGetNumTroops<nobMilitary>::value)
        return mil->getNumTroops();
    else
        return mil->GetNumTroops();
}

template<typename T, typename = void>
struct HasLowercaseGetBuildingType : std::false_type
{};
template<typename T>
struct HasLowercaseGetBuildingType<T, std::void_t<decltype(std::declval<const T&>().getBuildingType())>> : std::true_type
{};

BuildingType getSiteBuildingType(const noBuildingSite* site)
{
    if constexpr(HasLowercaseGetBuildingType<noBuildingSite>::value)
        return site->getBuildingType();
    else
        return site->GetBuildingType();
}

template<typename T, typename = void>
struct HasLowercaseGetRoute : std::false_type
{};
template<typename T>
struct HasLowercaseGetRoute<T, std::void_t<decltype(std::declval<const T&>().getRoute(std::declval<Direction>()))>>
    : std::true_type
{};

const RoadSegment* getFlagRoute(const noFlag* flag, Direction dir)
{
    if constexpr(HasLowercaseGetRoute<noFlag>::value)
        return flag->getRoute(dir);
    else
        return flag->GetRoute(dir);
}

template<typename T, typename = void>
struct HasLowercaseSegRoute : std::false_type
{};
template<typename T>
struct HasLowercaseSegRoute<T, std::void_t<decltype(std::declval<const T&>().getRoute())>> : std::true_type
{};

const std::vector<Direction>& getSegmentRoute(const RoadSegment* seg)
{
    if constexpr(HasLowercaseSegRoute<RoadSegment>::value)
        return seg->getRoute();
    else
        return seg->GetRoute();
}

template<typename T, typename = void>
struct HasLowercaseGetResource : std::false_type
{};
template<typename T>
struct HasLowercaseGetResource<T, std::void_t<decltype(std::declval<const T&>().getResource())>> : std::true_type
{};

template<typename T, typename = void>
struct HasLowercaseGetType : std::false_type
{};
template<typename T>
struct HasLowercaseGetType<T, std::void_t<decltype(std::declval<const T&>().getType())>> : std::true_type
{};

Resource readSignResource(const noSign* sign)
{
    if constexpr(HasLowercaseGetResource<noSign>::value)
        return sign->getResource();
    else
        return sign->GetResource();
}

ResourceType readResourceType(const Resource& res)
{
    if constexpr(HasLowercaseGetType<Resource>::value)
        return res.getType();
    else
        return res.GetType();
}

unsigned readResourceAmount(const Resource& res)
{
    if constexpr(HasLowercaseGetType<Resource>::value)
        return res.getAmount();
    else
        return res.GetAmount();
}

bool canFitBuildingOnBQ(BuildingType type, BuildingQuality bq)
{
    if(bq == BuildingQuality::Nothing || bq == BuildingQuality::Flag)
        return false;

    const BuildingSize size = BuildingProperties::GetSize(type);
    if(size == BuildingSize::Mine)
        return bq == BuildingQuality::Mine;
    if(size == BuildingSize::Harbor)
        return bq == BuildingQuality::Harbor;

    if(bq == BuildingQuality::Mine || bq == BuildingQuality::Harbor)
        return false;

    if(size == BuildingSize::Castle)
        return bq == BuildingQuality::Castle;
    if(size == BuildingSize::Hut)
        return true;

    return bq != BuildingQuality::Hut;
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

    if(gf % 240 == 0 && gf > 600)
        cleanupObsoleteHinterlandMilitary();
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
    eco.storehouses = static_cast<unsigned>(aii.getStorehouses().size());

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
    eco.goldMines = static_cast<unsigned>(aii.getBuildings(BuildingType::GoldMine).size());
    eco.graniteMines = static_cast<unsigned>(aii.getBuildings(BuildingType::GraniteMine).size());
    eco.ironSmelters = static_cast<unsigned>(aii.getBuildings(BuildingType::IronSmelter).size());
    eco.metalworks = static_cast<unsigned>(aii.getBuildings(BuildingType::Metalworks).size());
    eco.armories = static_cast<unsigned>(aii.getBuildings(BuildingType::Armory).size());
    eco.mints = static_cast<unsigned>(aii.getBuildings(BuildingType::Mint).size());

    eco.militaryBuildings = static_cast<unsigned>(aii.getMilitaryBuildings().size());
    eco.catapults = static_cast<unsigned>(aii.getBuildings(BuildingType::Catapult).size());
    eco.activeConstructionSites = static_cast<unsigned>(aii.getBuildingSites().size());

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        switch(getSiteBuildingType(site))
        {
            case BuildingType::Woodcutter: ++eco.woodcutters; break;
            case BuildingType::Sawmill: ++eco.sawmills; break;
            case BuildingType::Forester: ++eco.foresters; break;
            case BuildingType::Quarry: ++eco.quarries; break;
            case BuildingType::Storehouse: ++eco.storehouses; break;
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
            case BuildingType::GoldMine: ++eco.goldMines; break;
            case BuildingType::GraniteMine: ++eco.graniteMines; break;
            case BuildingType::IronSmelter: ++eco.ironSmelters; break;
            case BuildingType::Metalworks: ++eco.metalworks; break;
            case BuildingType::Armory: ++eco.armories; break;
            case BuildingType::Mint: ++eco.mints; break;
            case BuildingType::Catapult: ++eco.catapults; break;
            case BuildingType::Barracks:
            case BuildingType::Guardhouse:
            case BuildingType::Watchtower:
            case BuildingType::Fortress: ++eco.militaryBuildings; break;
            default: break;
        }
    }

    return eco;
}

BuildingType SmartFairAI::selectNextBuildingType(const EconomyState& eco) const
{
    // Stufe 1: Autarke Grund-Bauwirtschaft (Holz & Stein)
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

    // Holz- und Steinproduktion auf 4 Holzfäller + 2 Sägewerke + 2 Förster + 2 Steinbrüche skalieren
    if(eco.woodcutters < 4)
        return BuildingType::Woodcutter;
    if(eco.sawmills < 2)
        return BuildingType::Sawmill;
    if(eco.foresters < 2)
        return BuildingType::Forester;
    if(eco.quarries < 2)
        return BuildingType::Quarry;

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
        if(eco.coalMines < 1 && hasDiscoveredResourceForMine(ResourceType::Coal))
            return BuildingType::CoalMine;
        if(eco.ironMines < 1 && hasDiscoveredResourceForMine(ResourceType::Iron))
            return BuildingType::IronMine;
    }

    // Stufe 4: Eisenschmelze, Waffenschmiede und Brauerei für Soldatenproduktion
    if((eco.coalMines >= 1 && eco.ironMines >= 1) || (eco.coal >= 2 && eco.ironOre >= 2))
    {
        if(eco.ironSmelters < 1)
            return BuildingType::IronSmelter;
        if(eco.armories < 1)
            return BuildingType::Armory;
    }

    // Dezentrales Zwischenlager, wenn die Transportwege von der Front/den Minen zu lang werden
    if(eco.storehouses < 4 && eco.boards >= 10 && eco.stones >= 8 && needsLogisticsStorehouse())
        return BuildingType::Storehouse;

    // Zweiter Bauernhof-Komplex + ausreichende Wasserversorgung + Fleisch- und Bierproduktion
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
    // Dritter Brunnen deckt den Mehrbedarf von Brauerei & Schweinezucht
    if(eco.wells < 3 && (eco.breweries >= 1 || eco.pigFarms >= 1))
        return BuildingType::Well;
    if(eco.slaughterhouses < 1 && eco.pigFarms >= 1)
        return BuildingType::Slaughterhouse;

    // Stufe 5: Goldabbau & Münzprägerei für Generäle an der Front
    if((eco.bakeries >= 2 || eco.slaughterhouses >= 1) && eco.coalMines >= 1)
    {
        if(eco.goldMines < 1 && hasDiscoveredResourceForMine(ResourceType::Gold))
            return BuildingType::GoldMine;
        if(eco.mints < 1 && (eco.goldMines >= 1 || eco.gold >= 1))
            return BuildingType::Mint;
    }

    // Zweite Minen- & Schmiedewelle für hohen Truppenausstoß
    if(eco.bakeries >= 2 || eco.slaughterhouses >= 1)
    {
        if(eco.coalMines < 2 && hasDiscoveredResourceForMine(ResourceType::Coal))
            return BuildingType::CoalMine;
        if(eco.ironMines < 2 && hasDiscoveredResourceForMine(ResourceType::Iron))
            return BuildingType::IronMine;
        if(eco.ironSmelters < 2 && eco.ironMines >= 2 && eco.coalMines >= 2)
            return BuildingType::IronSmelter;
        if(eco.armories < 2 && eco.ironSmelters >= 2)
            return BuildingType::Armory;
    }

    // Taktisches Katapult an Front-Engpässen gegen feindliche Festungen/Wachtürme
    if(shouldBuildFrontlineCatapult(eco))
        return BuildingType::Catapult;

    // Notfall-Granitmine, falls Oberflächensteine knapp werden
    if(eco.stones < 6 && eco.graniteMines < 1 && hasDiscoveredResourceForMine(ResourceType::Granite))
        return BuildingType::GraniteMine;

    // Standard: Kontinuierliche territoriale Expansion (Wachturm/Wachstube/Baracke je nach Baustofflage)
    if(eco.stones >= 12 && eco.boards >= 10 && eco.armories >= 1)
        return BuildingType::Watchtower;
    if(eco.stones >= 6 && eco.boards >= 6)
        return BuildingType::Guardhouse;
    return BuildingType::Barracks;
}

void SmartFairAI::planNextBuilding(const EconomyState& eco)
{
    const unsigned maxParallelSites = (eco.boards > 15 && eco.stones > 12) ? 4u : 2u;
    if(eco.activeConstructionSites >= maxParallelSites)
        return;

    BuildingType targetType = selectNextBuildingType(eco);
    if(targetType == BuildingType::Nothing || !aii.canBuildBuildingtype(targetType))
        return;

    const std::vector<MapPoint> candidates = getOwnedCandidatePoints();

    auto findBestSpot = [&](BuildingType bType) -> std::pair<MapPoint, double> {
        MapPoint best = MapPoint::Invalid();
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

    auto [bestPos, bestScore] = findBestSpot(targetType);

    // Bei waldarmem Start: Wenn schon 1 Holzfäller steht, aber kein zweiter Platz frei ist,
    // trotzdem sofort das erste Sägewerk bauen, damit Bretter produziert werden.
    if(!bestPos.isValid() && targetType == BuildingType::Woodcutter && eco.woodcutters == 1 && eco.sawmills == 0)
    {
        targetType = BuildingType::Sawmill;
        if(aii.canBuildBuildingtype(targetType))
            std::tie(bestPos, bestScore) = findBestSpot(targetType);
    }

    // Allgemeiner Fallback: Gebiet durch Militärgebäude erweitern, falls kein Bauplatz passt
    if(!bestPos.isValid() && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse &&
       targetType != BuildingType::Watchtower)
    {
        targetType = (eco.stones >= 6 && eco.boards >= 6) ? BuildingType::Guardhouse : BuildingType::Barracks;
        if(aii.canBuildBuildingtype(targetType))
            std::tie(bestPos, bestScore) = findBestSpot(targetType);
    }

    if(bestPos.isValid())
    {
        aii.SetBuildingSite(bestPos, targetType);
        connectBuildingToRoadNetwork(bestPos);
    }
}

bool SmartFairAI::hasDiscoveredResourceForMine(ResourceType resType) const
{
    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(aii.getBuildingQuality(pt) != BuildingQuality::Mine)
            continue;

        for(const MapPoint nearPt : getPointsInRadius(gwb, pt, 3))
        {
            ResourceType foundType = ResourceType::Nothing;
            unsigned foundAmount = 0;
            if(hasExploredSignWithResource(nearPt, foundType, foundAmount) && foundType == resType && foundAmount > 0)
                return true;
        }
    }
    return false;
}

bool SmartFairAI::needsLogisticsStorehouse() const
{
    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        if(getDistanceToNearestStorehouse(getObjPos(mil)) > 24u)
            return true;
    }
    return false;
}

bool SmartFairAI::shouldBuildFrontlineCatapult(const EconomyState& eco) const
{
    if(!aii.canBuildCatapult() || !aii.canBuildBuildingtype(BuildingType::Catapult))
        return false;
    // Hohe Steinreserve (16+) verlangen, damit Katapult-Munition den Ausbau nicht bremst
    if(eco.catapults >= 2 || eco.stones < 16 || eco.boards < 8)
        return false;

    return !findVisibleEnemyMilitaryBuildings().empty();
}

// ============================================================================
// 3. AUTOMATISCHE GEOLOGEN-ENTSENDUNG
// ============================================================================

void SmartFairAI::dispatchGeologists(unsigned currentGF)
{
    const unsigned width = getMapWidth(gwb);
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    struct FlagCandidate
    {
        const noFlag* flag = nullptr;
        unsigned unexploredMines = 0;
    };

    std::vector<FlagCandidate> mountainFlags;

    for(const noFlag* flag : player.getBuildingRegister().getFlags())
    {
        if(!flag)
            continue;

        const MapPoint flagPos = getObjPos(flag);
        const unsigned key = encode(flagPos);

        const auto it = geologistCallHistory_.find(key);
        if(it != geologistCallHistory_.end() && (currentGF - it->second) < 900u)
            continue;

        unsigned unexploredCount = 0;
        for(const MapPoint pt : getPointsInRadius(gwb, flagPos, 5))
        {
            if(!aii.isOwnTerritory(pt))
                continue;

            if(aii.getBuildingQualityAnyOwner(pt) == BuildingQuality::Mine &&
               aii.isObjectTypeOnNode(pt, NodalObjectType::Nothing))
            {
                bool alreadySurveyed = false;
                for(const MapPoint checkPt : getPointsInRadius(gwb, pt, 1))
                {
                    if(aii.isObjectTypeOnNode(checkPt, NodalObjectType::Sign))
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

    std::sort(mountainFlags.begin(), mountainFlags.end(),
              [](const FlagCandidate& a, const FlagCandidate& b) { return a.unexploredMines > b.unexploredMines; });

    unsigned dispatched = 0;
    for(const FlagCandidate& cand : mountainFlags)
    {
        if(dispatched >= 2)
            break;

        if(aii.CallSpecialist(cand.flag, Job::Geologist))
        {
            geologistCallHistory_[encode(getObjPos(cand.flag))] = currentGF;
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

    for(const noFlag* flag : player.getBuildingRegister().getFlags())
    {
        if(flagsPlacedThisTick >= maxFlagsPerTick)
            break;
        if(!flag)
            continue;

        for(const Direction dir : helpers::EnumRange<Direction>{})
        {
            const RoadSegment* seg = getFlagRoute(flag, dir);
            if(!seg || visitedSegments.count(seg))
                continue;

            visitedSegments.insert(seg);

            const std::vector<Direction>& route = getSegmentRoute(seg);
            const size_t length = route.size();

            // Erst ab Länge 4 teilen: Dadurch entstehen zwei Segmente der Länge >= 2.
            if(length < 4)
                continue;

            const size_t targetStep = length / 2;
            MapPoint curPos = getObjPos(flag);

            for(size_t step = 0; step < targetStep; ++step)
                curPos = getNeighbour(gwb, curPos, route[step]);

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
        const MapPoint nb = getNeighbour(gwb, pos, dir);
        if(nb.isValid() && aii.isObjectTypeOnNode(nb, NodalObjectType::Flag))
            return true;
    }
    return false;
}

bool SmartFairAI::canSafelyPlaceSplitFlag(MapPoint pos) const
{
    if(!pos.isValid() || !aii.isOwnTerritory(pos))
        return false;

    if(aii.getBuildingQuality(pos) == BuildingQuality::Nothing)
        return false;

    // Zwei Fahnen dürfen niemals direkt nebeneinander stehen (Mindestabstand 2 Wegfelder)
    if(hasAdjacentFlag(pos))
        return false;

    // Taktische Schutzregel: Eine Fahne direkt nordwestlich eines freien Großbauplatzes
    // (Castle/Harbor) würde diesen Bauplatz auf Medium/Hut degradieren.
    const MapPoint nwNeighbour = getNeighbour(gwb, pos, Direction::NorthWest);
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
    const MapPoint flagPos = getNeighbour(gwb, buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return;

    if(!aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
    {
        if(!aii.SetFlag(flagPos))
            return;
    }

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 20);
    if(!pathOpt.has_value() || pathOpt->route.empty())
        return;

    aii.BuildRoad(flagPos, false, pathOpt->route);

    if(pathOpt->route.size() >= 4)
    {
        MapPoint midPos = flagPos;
        const size_t half = pathOpt->route.size() / 2;
        for(size_t i = 0; i < half; ++i)
            midPos = getNeighbour(gwb, midPos, pathOpt->route[i]);

        if(canSafelyPlaceSplitFlag(midPos))
            aii.SetFlag(midPos);
    }
}

std::optional<SmartFairAI::RoadPathResult>
SmartFairAI::findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength) const
{
    // Eigene Fahnen im Umkreis sammeln und nach Luftlinie sortieren,
    // dann den exakten RTTR-Straßen-Pathfinder (findFreePathForNewRoad) nutzen.
    std::vector<std::pair<unsigned, MapPoint>> nearbyFlags;

    for(const noFlag* flag : player.getBuildingRegister().getFlags())
    {
        if(!flag)
            continue;
        const MapPoint fPos = getObjPos(flag);
        if(fPos == startFlagPos)
            continue;

        const unsigned dist = calcDistance(gwb, startFlagPos, fPos);
        if(dist > 0 && dist <= maxLength)
            nearbyFlags.emplace_back(dist, fPos);
    }

    std::sort(nearbyFlags.begin(), nearbyFlags.end(),
              [](const auto& a, const auto& b) { return a.first < b.first; });

    std::optional<RoadPathResult> bestResult;
    unsigned bestLen = maxLength + 1;

    const size_t maxCandidatesToTest = std::min<size_t>(nearbyFlags.size(), 6);
    for(size_t i = 0; i < maxCandidatesToTest; ++i)
    {
        const MapPoint targetFlag = nearbyFlags[i].second;
        if(nearbyFlags[i].first >= bestLen)
            break;

        std::vector<Direction> route;
        unsigned routeLen = 0;
        if(aii.findFreePathForNewRoad(startFlagPos, targetFlag, &route, &routeLen))
        {
            if(!route.empty() && routeLen < bestLen)
            {
                bestLen = routeLen;
                bestResult = RoadPathResult{targetFlag, std::move(route)};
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
            rawUtility = evaluateMineSite(pos, ResourceType::Coal, BuildingType::CoalMine);
            break;
        case BuildingType::IronMine:
            rawUtility = evaluateMineSite(pos, ResourceType::Iron, BuildingType::IronMine);
            break;
        case BuildingType::GoldMine:
            rawUtility = evaluateMineSite(pos, ResourceType::Gold, BuildingType::GoldMine);
            break;
        case BuildingType::GraniteMine:
            rawUtility = evaluateMineSite(pos, ResourceType::Granite, BuildingType::GraniteMine);
            break;
        case BuildingType::IronSmelter:
        case BuildingType::Armory:
        case BuildingType::Metalworks:
        case BuildingType::Mint:
            rawUtility = evaluateIndustrySite(pos);
            break;
        case BuildingType::Storehouse:
            rawUtility = evaluateStorehouseSite(pos);
            break;
        case BuildingType::Catapult:
            rawUtility = evaluateCatapultSite(pos);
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

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 7))
    {
        if(pt == pos)
            continue;

        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Tree))
        {
            const unsigned dist = calcDistance(gwb, pos, pt);
            treeScore += 5.0 / (1.0 + 0.30 * dist);
            ++treeCount;
        }
    }

    if(treeCount < 4)
        return -1.0;

    double overlapPenalty = 0.0;
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 6))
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

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 6))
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
    unsigned graniteNodes = 0;

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 7))
    {
        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Granite))
        {
            const unsigned dist = calcDistance(gwb, pos, pt);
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

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 3))
    {
        if(pt == pos || pt == getNeighbour(gwb, pos, Direction::SouthEast))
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

double SmartFairAI::evaluateFoodProcessingSite(MapPoint pos, BuildingType type) const
{
    double synergyScore = 30.0;

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 8))
    {
        if(pt == pos)
            continue;

        const unsigned dist = calcDistance(gwb, pos, pt);
        const double proximityBonus = 18.0 / (1.0 + 0.25 * dist);

        if(aii.isBuildingOnNode(pt, BuildingType::Farm))
            synergyScore += proximityBonus * 1.5;
        else if(type == BuildingType::Bakery &&
                (aii.isBuildingOnNode(pt, BuildingType::Mill) || aii.isBuildingOnNode(pt, BuildingType::Well)))
            synergyScore += proximityBonus * 1.4;
        else if(type == BuildingType::Slaughterhouse && aii.isBuildingOnNode(pt, BuildingType::PigFarm))
            synergyScore += proximityBonus * 1.6;
        else if((type == BuildingType::PigFarm || type == BuildingType::Brewery) &&
                aii.isBuildingOnNode(pt, BuildingType::Well))
            synergyScore += proximityBonus * 1.3;
    }

    return synergyScore;
}

double SmartFairAI::evaluateMineSite(MapPoint pos, ResourceType desiredResource, BuildingType mineType) const
{
    double signScore = 0.0;

    // NUR bereits durch eigene Geologen erkundete Rohstoffschilder im Umkreis auswerten (kein Map-Hack!)
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 3))
    {
        ResourceType foundType = ResourceType::Nothing;
        unsigned foundAmount = 0;

        if(hasExploredSignWithResource(pt, foundType, foundAmount) && foundType == desiredResource && foundAmount > 0)
        {
            const unsigned dist = calcDistance(gwb, pos, pt);
            signScore += (static_cast<double>(foundAmount) * 14.0) / (1.0 + 0.4 * dist);
        }
    }

    if(signScore <= 0.0)
        return -1.0;

    if(aii.isBuildingNearby(mineType, pos, 4))
        signScore -= 45.0;

    return signScore;
}

double SmartFairAI::evaluateIndustrySite(MapPoint pos) const
{
    double logisticsScore = 35.0;

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 10))
    {
        if(pt == pos)
            continue;

        const unsigned dist = calcDistance(gwb, pos, pt);
        const double bonus = 16.0 / (1.0 + 0.25 * dist);

        if(aii.isBuildingOnNode(pt, BuildingType::CoalMine) || aii.isBuildingOnNode(pt, BuildingType::IronMine) ||
           aii.isBuildingOnNode(pt, BuildingType::GoldMine))
            logisticsScore += bonus * 1.4;
        else if(aii.isBuildingOnNode(pt, BuildingType::IronSmelter))
            logisticsScore += bonus * 1.3;
    }

    return logisticsScore;
}

double SmartFairAI::evaluateStorehouseSite(MapPoint pos) const
{
    const unsigned distToClosestWh = getDistanceToNearestStorehouse(pos);
    if(distToClosestWh < 18u || distToClosestWh > 45u)
        return -1.0;

    if(isFrontlineBuilding(pos))
        return -1.0;

    unsigned servedBuildings = 0;
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 12))
    {
        if(pt == pos)
            continue;
        const noBase* obj = gwb.getNO(pt);
        if(obj && obj->getType() == NodalObjectType::Building)
            ++servedBuildings;
    }

    if(servedBuildings < 3)
        return -1.0;

    return static_cast<double>(distToClosestWh) * 1.8 + static_cast<double>(servedBuildings) * 6.0;
}

double SmartFairAI::evaluateCatapultSite(MapPoint pos) const
{
    double bestTargetScore = 0.0;

    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        if(!enemyMil)
            continue;

        const MapPoint enemyPos = getObjPos(enemyMil);
        const unsigned dist = calcDistance(gwb, pos, enemyPos);

        if(dist >= 6u && dist <= 15u)
        {
            const double targetWeight = 65.0 + static_cast<double>(getMilitaryNumTroops(enemyMil)) * 5.0;
            bestTargetScore = std::max(bestTargetScore, targetWeight - static_cast<double>(dist));
        }
    }

    if(bestTargetScore <= 0.0)
        return -1.0;

    bool hasFriendlyCover = false;
    for(const nobMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(myMil && calcDistance(gwb, pos, getObjPos(myMil)) <= 7u)
        {
            hasFriendlyCover = true;
            break;
        }
    }

    if(!hasFriendlyCover)
        return -1.0;

    return bestTargetScore;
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
    const unsigned char myOwnerId = static_cast<unsigned char>(playerId + 1);

    for(const MapPoint pt : getPointsInRadius(gwb, pos, captureRadius))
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

        if(node.owner != 0 && node.owner != myOwnerId)
            enemyPressureBonus += 3.5;
    }

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 5))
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
           static_cast<double>(mineableNodeCount) * 1.8 +
           exploredOreBonus +
           enemyPressureBonus;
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

        const bool shouldReceiveCoins = isFrontlineBuilding(getObjPos(mil));
        if(isMilitaryGoldDisabled(mil) == shouldReceiveCoins)
        {
            aii.SetCoinsAllowed(mil, shouldReceiveCoins);
        }
    }
}

double SmartFairAI::scoreAttackTarget(const nobMilitary* enemyMil, unsigned availableAttackers) const
{
    const unsigned estimatedDefenders = getMilitaryNumTroops(enemyMil);
    const MapPoint targetPos = getObjPos(enemyMil);

    // Sicherheitsschwelle: Mindestens 4 Angreifer und >= 1,6-fache lokale Übermacht
    if(availableAttackers < 4 || availableAttackers * 10 < estimatedDefenders * 16)
        return -1.0;

    const double superiorityRatio = static_cast<double>(availableAttackers) / std::max(1u, estimatedDefenders);
    double targetScore = superiorityRatio * 25.0 + static_cast<double>(availableAttackers) * 2.0;

    // Bonus für schwächer ausgebaute Grenzposten (Baracke/Wachstube), die leicht fallen
    const BuildingType bt = enemyMil->getBuildingType();
    if(bt == BuildingType::Barracks || bt == BuildingType::Guardhouse)
        targetScore += 15.0;

    // Nähe zu unseren eigenen Militärgebäuden belohnen (kurze Marschwege)
    unsigned minFriendlyDist = 999u;
    for(const nobMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(myMil)
            minFriendlyDist = std::min(minFriendlyDist, calcDistance(gwb, targetPos, getObjPos(myMil)));
    }
    targetScore -= static_cast<double>(minFriendlyDist) * 1.2;

    return targetScore;
}

void SmartFairAI::evaluateTacticalAttacks()
{
    const nobMilitary* bestTarget = nullptr;
    unsigned bestAttackers = 0;
    double bestScore = 0.0;

    for(const nobMilitary* enemyMil : findVisibleEnemyMilitaryBuildings())
    {
        if(!enemyMil)
            continue;

        const MapPoint targetPos = getObjPos(enemyMil);
        const unsigned availableAttackers = getNumSoldiersForAttack(gwb, targetPos, playerId);
        const double score = scoreAttackTarget(enemyMil, availableAttackers);

        if(score > bestScore)
        {
            bestScore = score;
            bestTarget = enemyMil;
            bestAttackers = availableAttackers;
        }
    }

    if(bestTarget && bestAttackers >= 4)
    {
        aii.Attack(getObjPos(bestTarget), bestAttackers, true);
    }
}

void SmartFairAI::cleanupObsoleteHinterlandMilitary()
{
    if(aii.getMilitaryBuildings().size() <= 5)
        return;

    const unsigned char myOwnerId = static_cast<unsigned char>(playerId + 1);

    for(const nobMilitary* mil : aii.getMilitaryBuildings())
    {
        if(!mil || mil->getBuildingType() != BuildingType::Barracks)
            continue;

        const MapPoint pos = getObjPos(mil);
        if(isFrontlineBuilding(pos))
            continue;

        bool completelySurroundedByOwnLand = true;
        for(const MapPoint pt : getPointsInRadius(gwb, pos, 16))
        {
            if(gwb.getNode(pt).owner != myOwnerId)
            {
                completelySurroundedByOwnLand = false;
                break;
            }
        }

        if(completelySurroundedByOwnLand)
        {
            aii.DestroyBuilding(mil);
            break;
        }
    }
}

unsigned SmartFairAI::getDistanceToNearestStorehouse(MapPoint pos) const
{
    unsigned minDist = 9999u;
    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(!wh)
            continue;
        minDist = std::min(minDist, calcDistance(gwb, pos, getObjPos(wh)));
    }
    return minDist;
}

double SmartFairAI::computeRoadConnectionPenalty(MapPoint buildingPos) const
{
    const MapPoint flagPos = getNeighbour(gwb, buildingPos, Direction::SouthEast);
    if(!flagPos.isValid())
        return 1000.0;

    if(aii.isObjectTypeOnNode(flagPos, NodalObjectType::Flag))
        return 0.0;

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 20);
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

    if(neededSize != BuildingSize::Castle && availableBQ == BuildingQuality::Castle)
        return 10.0;

    return 0.0;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, ResourceType& outType, unsigned& outAmount) const
{
    const noBase* obj = gwb.getNO(pos);
    if(!obj || obj->getType() != NodalObjectType::Sign)
        return false;

    const auto* sign = static_cast<const noSign*>(obj);
    const Resource res = readSignResource(sign);
    outType = readResourceType(res);
    outAmount = readResourceAmount(res);
    return outType != ResourceType::Nothing && outAmount > 0;
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    const unsigned char myOwnerId = static_cast<unsigned char>(playerId + 1);
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 14))
    {
        const unsigned owner = gwb.getNode(pt).owner;
        if(owner != 0 && owner != myOwnerId)
            return true;
    }
    return false;
}

std::vector<MapPoint> SmartFairAI::getOwnedCandidatePoints() const
{
    std::vector<MapPoint> candidates;
    const unsigned width = getMapWidth(gwb);
    const unsigned height = getMapHeight(gwb);
    std::unordered_set<unsigned> visited;

    const auto collectAround = [&](MapPoint center, unsigned radius) {
        if(!center.isValid())
            return;
        for(const MapPoint pt : getPointsInRadius(gwb, center, radius))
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

    for(const nobBaseWarehouse* wh : aii.getStorehouses())
    {
        if(wh)
            collectAround(getObjPos(wh), 18);
    }

    for(const nobHarborBuilding* hb : aii.getHarbors())
    {
        if(hb)
            collectAround(getObjPos(hb), 18);
    }

    for(const nobBaseMilitary* mil : aii.getMilitaryBuildings())
    {
        if(mil)
            collectAround(getObjPos(mil), 18);
    }

    return candidates;
}

std::vector<const nobMilitary*> SmartFairAI::findVisibleEnemyMilitaryBuildings() const
{
    std::vector<const nobMilitary*> targets;
    std::unordered_set<const nobMilitary*> seen;
    const unsigned char myOwnerId = static_cast<unsigned char>(playerId + 1);

    for(const nobBaseMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(!myMil)
            continue;

        for(const MapPoint pt : getPointsInRadius(gwb, getObjPos(myMil), 18))
        {
            const unsigned nodeOwner = gwb.getNode(pt).owner;
            if(nodeOwner == 0 || nodeOwner == myOwnerId)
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
