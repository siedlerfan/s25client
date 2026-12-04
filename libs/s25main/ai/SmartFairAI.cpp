// libs/s25main/ai/SmartFairAI.cpp
#include "SmartFairAI.h"
#include "GamePlayer.h"
#include "buildings/nobBaseMilitary.h"
#include "buildings/nobBaseWarehouse.h"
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
#include <limits>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace {
// SFINAE-Adapter für maximale Kompatibilität mit allen s25client-Methodennamen
template<typename T, typename = void>
struct HasLowerGetWidth : std::false_type
{};
template<typename T>
struct HasLowerGetWidth<T, std::void_t<decltype(std::declval<const T&>().getWidth())>> : std::true_type
{};

template<typename T, typename = void>
struct HasUpperGetWidth : std::false_type
{};
template<typename T>
struct HasUpperGetWidth<T, std::void_t<decltype(std::declval<const T&>().GetWidth())>> : std::true_type
{};

template<typename T>
unsigned worldWidth(const T& world)
{
    if constexpr(HasLowerGetWidth<T>::value)
        return world.getWidth();
    else if constexpr(HasUpperGetWidth<T>::value)
        return world.GetWidth();
    else
        return world.GetSize().x;
}

template<typename T>
unsigned worldHeight(const T& world)
{
    if constexpr(HasLowerGetWidth<T>::value)
        return world.getHeight();
    else if constexpr(HasUpperGetWidth<T>::value)
        return world.GetHeight();
    else
        return world.GetSize().y;
}

template<typename T, typename = void>
struct HasLowerGetNeighbour : std::false_type
{};
template<typename T>
struct HasLowerGetNeighbour<T, std::void_t<decltype(std::declval<const T&>().getNeighbour(MapPoint{}, Direction{}))>>
    : std::true_type
{};

template<typename T>
MapPoint getNeighbour(const T& world, MapPoint pt, Direction dir)
{
    if constexpr(HasLowerGetNeighbour<T>::value)
        return world.getNeighbour(pt, dir);
    else
        return world.GetNeighbour(pt, dir);
}

template<typename T, typename = void>
struct HasLowerGetPointsInRadius : std::false_type
{};
template<typename T>
struct HasLowerGetPointsInRadius<T, std::void_t<decltype(std::declval<const T&>().getPointsInRadius(MapPoint{}, 1u))>>
    : std::true_type
{};

template<typename T>
auto getPointsInRadius(const T& world, MapPoint pt, unsigned radius)
{
    if constexpr(HasLowerGetPointsInRadius<T>::value)
        return world.getPointsInRadius(pt, radius);
    else
        return world.GetPointsInRadius(pt, radius);
}

template<typename T, typename = void>
struct HasLowerCalcDistance : std::false_type
{};
template<typename T>
struct HasLowerCalcDistance<T, std::void_t<decltype(std::declval<const T&>().calcDistance(MapPoint{}, MapPoint{}))>>
    : std::true_type
{};

template<typename T>
unsigned calcDistance(const T& world, MapPoint p1, MapPoint p2)
{
    if constexpr(HasLowerCalcDistance<T>::value)
        return world.calcDistance(p1, p2);
    else
        return world.CalcDistance(p1, p2);
}

template<typename T, typename = void>
struct HasLowerGetNumSoldiers : std::false_type
{};
template<typename T>
struct HasLowerGetNumSoldiers<T,
                             std::void_t<decltype(std::declval<const T&>().getNumSoldiersForAttack(MapPoint{}, 0u))>>
    : std::true_type
{};

template<typename T>
unsigned getNumSoldiersForAttack(const T& world, MapPoint pt, unsigned playerId)
{
    if constexpr(HasLowerGetNumSoldiers<T>::value)
        return world.getNumSoldiersForAttack(pt, playerId);
    else
        return world.GetNumSoldiersForAttack(pt, playerId);
}

template<typename T, typename = void>
struct HasLowerGetPos : std::false_type
{};
template<typename T>
struct HasLowerGetPos<T, std::void_t<decltype(std::declval<const T&>().getPos())>> : std::true_type
{};

template<typename T>
MapPoint getObjPos(const T* obj)
{
    if constexpr(HasLowerGetPos<T>::value)
        return obj->getPos();
    else
        return obj->GetPos();
}

template<typename T, typename = void>
struct HasLowerGetBuildingType : std::false_type
{};
template<typename T>
struct HasLowerGetBuildingType<T, std::void_t<decltype(std::declval<const T&>().getBuildingType())>> : std::true_type
{};

template<typename T>
BuildingType getBldType(const T* obj)
{
    if constexpr(HasLowerGetBuildingType<T>::value)
        return obj->getBuildingType();
    else
        return obj->GetBuildingType();
}

template<typename T, typename = void>
struct HasLowerGetRouteDir : std::false_type
{};
template<typename T>
struct HasLowerGetRouteDir<T, std::void_t<decltype(std::declval<const T&>().getRoute(Direction{}))>> : std::true_type
{};

template<typename T>
const RoadSegment* getFlagRoute(const T* flag, Direction dir)
{
    if constexpr(HasLowerGetRouteDir<T>::value)
        return flag->getRoute(dir);
    else
        return flag->GetRoute(dir);
}

template<typename T, typename = void>
struct HasLowerGetRouteVec : std::false_type
{};
template<typename T>
struct HasLowerGetRouteVec<T, std::void_t<decltype(std::declval<const T&>().getRoute())>> : std::true_type
{};

template<typename T>
const std::vector<Direction>& getSegRoute(const T* seg)
{
    if constexpr(HasLowerGetRouteVec<T>::value)
        return seg->getRoute();
    else
        return seg->GetRoute();
}

template<typename T, typename = void>
struct HasLowerIsGoldDisabled : std::false_type
{};
template<typename T>
struct HasLowerIsGoldDisabled<T, std::void_t<decltype(std::declval<const T&>().isGoldDisabled())>> : std::true_type
{};

template<typename T>
bool isGoldDisabled(const T* mil)
{
    if constexpr(HasLowerIsGoldDisabled<T>::value)
        return mil->isGoldDisabled();
    else
        return mil->IsGoldDisabled();
}

template<typename T, typename = void>
struct HasLowerGetNumTroops : std::false_type
{};
template<typename T>
struct HasLowerGetNumTroops<T, std::void_t<decltype(std::declval<const T&>().getNumTroops())>> : std::true_type
{};

template<typename T>
unsigned getNumTroops(const T* mil)
{
    if constexpr(HasLowerGetNumTroops<T>::value)
        return mil->getNumTroops();
    else
        return mil->GetNumTroops();
}

template<typename T, typename = void>
struct HasLowerGetResource : std::false_type
{};
template<typename T>
struct HasLowerGetResource<T, std::void_t<decltype(std::declval<const T&>().getResource())>> : std::true_type
{};

template<typename T, typename = void>
struct HasLowerResType : std::false_type
{};
template<typename T>
struct HasLowerResType<T, std::void_t<decltype(std::declval<const T&>().getType())>> : std::true_type
{};

auto readSignResource(const noSign* sign)
{
    if constexpr(HasLowerGetResource<noSign>::value)
        return sign->getResource();
    else
        return sign->GetResource();
}

template<typename ResT>
auto readResourceType(const ResT& res)
{
    if constexpr(HasLowerResType<ResT>::value)
        return res.getType();
    else
        return res.GetType();
}

template<typename ResT>
unsigned readResourceAmount(const ResT& res)
{
    if constexpr(HasLowerResType<ResT>::value)
        return res.getAmount();
    else
        return res.GetAmount();
}

template<typename Props = BuildingProperties, typename = void>
struct HasUpperBldSize : std::false_type
{};
template<typename Props>
struct HasUpperBldSize<Props, std::void_t<decltype(Props::GetSize(BuildingType{}))>> : std::true_type
{};

BuildingSize getBuildingSize(BuildingType type)
{
    if constexpr(HasUpperBldSize<BuildingProperties>::value)
        return BuildingProperties::GetSize(type);
    else
        return BuildingProperties::getSize(type);
}

bool isMilitaryBuilding(BuildingType type)
{
    if constexpr(HasUpperBldSize<BuildingProperties>::value)
        return BuildingProperties::IsMilitary(type);
    else
        return BuildingProperties::isMilitary(type);
}

bool canFitBuildingOnBQ(BuildingType type, BuildingQuality bq)
{
    if(bq == BuildingQuality::Nothing || bq == BuildingQuality::Flag)
        return false;

    const BuildingSize size = getBuildingSize(type);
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
    eco.ironSmelters = static_cast<unsigned>(aii.getBuildings(BuildingType::IronSmelter).size());
    eco.metalworks = static_cast<unsigned>(aii.getBuildings(BuildingType::Metalworks).size());
    eco.armories = static_cast<unsigned>(aii.getBuildings(BuildingType::Armory).size());
    eco.mints = static_cast<unsigned>(aii.getBuildings(BuildingType::Mint).size());

    eco.catapults = static_cast<unsigned>(aii.getBuildings(BuildingType::Catapult).size());
    eco.storehouses = static_cast<unsigned>(aii.getStorehouses().size());
    eco.militaryBuildings = static_cast<unsigned>(aii.getMilitaryBuildings().size());
    eco.activeConstructionSites = static_cast<unsigned>(aii.getBuildingSites().size());

    for(const noBuildingSite* site : aii.getBuildingSites())
    {
        const BuildingType bt = getBldType(site);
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
            case BuildingType::IronSmelter: ++eco.ironSmelters; break;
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
            return BuildingType::IronSmelter;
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
            return BuildingType::IronSmelter;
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

    // Fallback: Falls für ein gewünschtes Spezialgebäude (z. B. Fischer oder Katapult)
    // aktuell kein passender Bauplatz existiert, stattdessen Gebiet erweitern
    if(!bestPos.isValid() && targetType != BuildingType::Barracks && targetType != BuildingType::Guardhouse)
    {
        targetType = BuildingType::Barracks;
        if(aii.canBuildBuildingtype(targetType))
            std::tie(bestPos, bestScore) = findBestSpot(targetType);
    }

    if(bestPos.isValid())
    {
        aii.SetBuildingSite(bestPos, targetType);
        connectBuildingToRoadNetwork(bestPos);
    }
}

bool SmartFairAI::hasDiscoveredResourceForMine(BuildingType mineType) const
{
    for(const MapPoint pt : getOwnedCandidatePoints())
    {
        if(aii.getBuildingQuality(pt) != BuildingQuality::Mine)
            continue;

        for(const MapPoint nearPt : getPointsInRadius(gwb, pt, 3))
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
        if(distanceToNearestStorehouse(getObjPos(mil)) > 26)
            return true;
    }
    return false;
}

// ============================================================================
// 3. AUTOMATISCHE GEOLOGEN-ENTSENDUNG
// ============================================================================

void SmartFairAI::dispatchGeologists(unsigned currentGF)
{
    const unsigned width = worldWidth(gwb);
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

            const std::vector<Direction>& route = getSegRoute(seg);
            const size_t length = route.size();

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

    if(hasAdjacentFlag(pos))
        return false;

    // Taktische Schutzregel: Eine Fahne direkt nordwestlich eines freien Großbauplatzes
    // (Castle/Harbor) würde diesen Bauplatz auf House/Hut degradieren.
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

    const auto pathOpt = findShortestRoadToNetwork(flagPos, 22);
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
    struct FlagDist
    {
        MapPoint pos;
        unsigned approxDist;
    };

    std::vector<FlagDist> candidateFlags;
    for(const noFlag* flag : player.getBuildingRegister().getFlags())
    {
        if(!flag)
            continue;
        const MapPoint fPos = getObjPos(flag);
        if(fPos == startFlagPos)
            continue;

        const unsigned d = calcDistance(gwb, startFlagPos, fPos);
        if(d <= maxLength)
            candidateFlags.push_back({fPos, d});
    }

    std::sort(candidateFlags.begin(), candidateFlags.end(),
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
        case BuildingType::IronSmelter:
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

double SmartFairAI::evaluateMineSite(MapPoint pos, BuildingType mineType) const
{
    double signScore = 0.0;

    // NUR bereits durch eigene Geologen erkundete Rohstoffschilder im Umkreis auswerten (kein Map-Hack!)
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 3))
    {
        unsigned foundAmount = 0;
        if(hasExploredSignWithResource(pt, mineType, foundAmount) && foundAmount > 0)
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

double SmartFairAI::evaluateIndustrySite(MapPoint pos, BuildingType type) const
{
    double logisticsScore = 35.0;

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 10))
    {
        if(pt == pos)
            continue;

        const unsigned dist = calcDistance(gwb, pos, pt);
        const double bonus = 16.0 / (1.0 + 0.25 * dist);

        if(type == BuildingType::Mint)
        {
            if(aii.isBuildingOnNode(pt, BuildingType::GoldMine) || aii.isBuildingOnNode(pt, BuildingType::CoalMine))
                logisticsScore += bonus * 1.5;
        } else
        {
            if(aii.isBuildingOnNode(pt, BuildingType::CoalMine) || aii.isBuildingOnNode(pt, BuildingType::IronMine))
                logisticsScore += bonus * 1.4;
            else if(aii.isBuildingOnNode(pt, BuildingType::IronSmelter))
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
        const unsigned dist = calcDistance(gwb, pos, getObjPos(enemyMil));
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
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 10))
    {
        if(aii.isObjectTypeOnNode(pt, NodalObjectType::Building) ||
           aii.isObjectTypeOnNode(pt, NodalObjectType::Buildingsite))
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
        unsigned resAmount = 0;
        if(hasExploredSignWithResource(pt, BuildingType::IronMine, resAmount) ||
           hasExploredSignWithResource(pt, BuildingType::CoalMine, resAmount))
            exploredOreBonus += 14.0 * resAmount;
        else if(hasExploredSignWithResource(pt, BuildingType::GoldMine, resAmount))
            exploredOreBonus += 18.0 * resAmount;

        if(node.owner != 0 && node.owner != playerId + 1)
            enemyPressureBonus += 3.5;
    }

    for(const MapPoint pt : getPointsInRadius(gwb, pos, 5))
    {
        if(pt == pos)
            continue;
        const noBase* obj = gwb.getNO(pt);
        if(obj && (obj->getType() == NodalObjectType::Building || obj->getType() == NodalObjectType::Buildingsite))
        {
            const BuildingType bt = getBldType(static_cast<const noBaseBuilding*>(obj));
            if(isMilitaryBuilding(bt))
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
        if(isGoldDisabled(mil) == shouldReceiveCoins)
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
        if(!enemyMil)
            continue;

        const double score = scoreAttackTarget(enemyMil);
        if(score > bestTargetScore)
        {
            bestTargetScore = score;
            bestTarget = enemyMil;
        }
    }

    if(bestTarget)
    {
        const MapPoint targetPos = getObjPos(bestTarget);
        const unsigned availableAttackers = getNumSoldiersForAttack(gwb, targetPos, playerId);
        if(availableAttackers >= 4)
            aii.Attack(targetPos, availableAttackers, true);
    }
}

double SmartFairAI::scoreAttackTarget(const nobMilitary* enemyMil) const
{
    const MapPoint targetPos = getObjPos(enemyMil);
    const unsigned availableAttackers = getNumSoldiersForAttack(gwb, targetPos, playerId);
    const unsigned estimatedDefenders = getNumTroops(enemyMil);

    if(availableAttackers < 4 || availableAttackers * 10 < estimatedDefenders * 16)
        return -1.0;

    const double superiorityRatio = static_cast<double>(availableAttackers) /
                                    std::max(1.0, static_cast<double>(estimatedDefenders));

    double strategicValue = 25.0;
    const BuildingType bt = getBldType(enemyMil);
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
    const MapPoint flagPos = getNeighbour(gwb, buildingPos, Direction::SouthEast);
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
    const BuildingSize neededSize = getBuildingSize(type);
    const BuildingQuality availableBQ = aii.getBuildingQuality(pos);

    if(neededSize == BuildingSize::Hut && availableBQ == BuildingQuality::Castle)
        return 22.0;

    if(neededSize != BuildingSize::Castle && availableBQ == BuildingQuality::Castle)
        return 10.0;

    return 0.0;
}

bool SmartFairAI::hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const
{
    const noBase* obj = gwb.getNO(pos);
    if(!obj || obj->getType() != NodalObjectType::Sign)
        return false;

    const auto* sign = static_cast<const noSign*>(obj);
    const auto res = readSignResource(sign);
    const auto resType = readResourceType(res);
    outAmount = readResourceAmount(res);

    if(outAmount == 0)
        return false;

    switch(desiredMineType)
    {
        case BuildingType::CoalMine:
            return resType == ResourceType::Coal;
        case BuildingType::IronMine:
            return resType == ResourceType::Iron;
        case BuildingType::GoldMine:
            return resType == ResourceType::Gold;
        case BuildingType::GraniteMine:
            return resType == ResourceType::Granite;
        default:
            return false;
    }
}

bool SmartFairAI::isFrontlineBuilding(MapPoint pos) const
{
    for(const MapPoint pt : getPointsInRadius(gwb, pos, 14))
    {
        const unsigned owner = gwb.getNode(pt).owner;
        if(owner != 0 && owner != playerId + 1)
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
        const unsigned d = calcDistance(gwb, pos, getObjPos(wh));
        if(d < minDist)
            minDist = d;
    }
    return minDist;
}

std::vector<MapPoint> SmartFairAI::getOwnedCandidatePoints() const
{
    std::vector<MapPoint> candidates;
    const unsigned width = worldWidth(gwb);
    const unsigned height = worldHeight(gwb);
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

    for(const nobBaseMilitary* myMil : aii.getMilitaryBuildings())
    {
        if(!myMil)
            continue;

        for(const MapPoint pt : getPointsInRadius(gwb, getObjPos(myMil), 18))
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
                const BuildingType bt = getBldType(static_cast<const noBaseBuilding*>(obj));
                if(isMilitaryBuilding(bt))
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
