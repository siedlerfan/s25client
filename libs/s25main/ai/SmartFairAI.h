// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/AIPlayer.h"
#include "gameTypes/BuildingTypes.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/SettingsTypes.h"
#include <array>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class noFlag;
class nobMilitary;

class SmartFairAI : public AIPlayer
{
public:
    SmartFairAI(unsigned char playerId, const GameWorldBase& gwb, AI::Level level);

    void runGF(unsigned gf, bool gfisnwf) override;
    void onChatMessage(unsigned, ChatDestination, const std::string&) override {}

private:
    enum class MilitaryRole
    {
        Any,
        TrainingBackland,
        TrainingFallback,
        BorderStronghold,
        MountainExpansion,
        AllDirectionExpansion
    };

    struct BuildRequest
    {
        BuildingType type;
        MilitaryRole role = MilitaryRole::Any;
    };

    struct EconomyState
    {
        unsigned boards = 0;
        unsigned stones = 0;
        unsigned coal = 0;
        unsigned ironOre = 0;
        unsigned iron = 0;
        unsigned gold = 0;
        unsigned coins = 0;
        unsigned foodTotal = 0;

        unsigned hqSwords = 0;
        unsigned hqShields = 0;
        unsigned hqPrivates = 0;
        unsigned hqNonGenerals = 0;
        unsigned hqGenerals = 0;
        std::array<unsigned, 5> hqByRank = {0u, 0u, 0u, 0u, 0u};

        bool toolShortage = false;

        unsigned woodcutters = 0;
        unsigned sawmills = 0;
        unsigned foresters = 0;
        unsigned quarries = 0;

        unsigned fisheries = 0;
        unsigned hunters = 0;
        unsigned farms = 0;
        unsigned wells = 0;
        unsigned mills = 0;
        unsigned bakeries = 0;
        unsigned pigFarms = 0;
        unsigned slaughterhouses = 0;
        unsigned breweries = 0;

        unsigned coalMines = 0;
        unsigned ironMines = 0;
        unsigned graniteMines = 0;
        unsigned goldMines = 0;
        unsigned ironSmelters = 0;
        unsigned metalworks = 0;
        unsigned armories = 0;
        unsigned mints = 0;

        unsigned catapults = 0;
        unsigned storehouses = 0;
        unsigned watchtowers = 0;
        unsigned fortresses = 0;
        unsigned militaryBuildings = 0;
        unsigned activeConstructionSites = 0;
        unsigned activeMilitaryExpansionSites = 0;

        unsigned getTotalMines() const { return coalMines + ironMines + graniteMines + goldMines; }
    };

    struct RoadPathResult
    {
        MapPoint targetFlag;
        std::vector<Direction> route;
    };

    EconomyState analyzeEconomy() const;
    std::optional<BuildRequest> selectNextBuildingType(const EconomyState& eco) const;
    std::optional<BuildingType> selectMineToBuild(const EconomyState& eco, bool hasFoodForMines) const;
    bool hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco,
                                 MilitaryRole role = MilitaryRole::Any) const;
    void planNextBuilding(const EconomyState& eco);
    bool isGoldDiscovered() const;
    bool shouldPauseForestersForGoldInfra() const;
    bool hasDiscoveredResourceForMine(BuildingType mineType) const;
    bool hasAnyOwnedMineSpot() const;
    bool needsForwardStorehouse() const;
    bool needsPeriodicExpansion(const EconomyState& eco) const;
    unsigned getDesiredMaxCatapults() const;
    bool needsCatapultBuild(const EconomyState& eco) const;

    unsigned countBacklandFortresses() const;
    bool hasValidBacklandFortressSite(const EconomyState& eco) const;
    bool hasTrainingFortressSiteInProgress() const;
    bool needsBorderFortress() const;
    bool needsBorderWatchtower() const;
    bool hasValidBorderStrongholdSite(BuildingType type, const EconomyState& eco) const;
    void updateTrainingFortress(const EconomyState& eco);
    const nobMilitary* findTrainingFortress() const;

    void dispatchGeologists(unsigned currentGF);
    void manageMinesAndQuarries(unsigned currentGF);
    void manageCatapults(const EconomyState& eco);
    void manageStorehouses();

    std::vector<const noFlag*> collectMainNetworkFlags() const;
    bool connectFlagComponentToNetwork(const std::vector<const noFlag*>& islandFlags,
                                       const std::vector<const noFlag*>& mainFlags, unsigned maxLength,
                                       bool strictFarmCheck);
    void ensureBuildingSitesConnected(unsigned currentGF);
    void optimizeRoadFlags();
    bool hasAdjacentFlag(MapPoint pos) const;
    bool isNearAnyFarm(MapPoint pos, unsigned radius) const;
    bool isRoadPathSafeForFarms(MapPoint startFlagPos, MapPoint endFlagPos,
                               const std::vector<Direction>& route) const;
    bool routePassesThrough(MapPoint startFlagPos, const std::vector<Direction>& route, MapPoint forbidden) const;
    bool canSafelyPlaceSplitFlag(MapPoint pos) const;
    bool connectBuildingToRoadNetwork(MapPoint buildingPos, bool allowFallback = false);
    std::optional<RoadPathResult>
    findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck,
                              MapPoint forbiddenPoint = MapPoint::invalid()) const;

    double scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco,
                             MilitaryRole role = MilitaryRole::Any) const;
    double evaluateWoodcutterSite(MapPoint pos) const;
    double evaluateForesterSite(MapPoint pos) const;
    double evaluateQuarrySite(MapPoint pos) const;
    double evaluateFisherySite(MapPoint pos) const;
    double evaluateHunterSite(MapPoint pos) const;
    double evaluateFarmSite(MapPoint pos) const;
    double evaluateFoodProcessingSite(MapPoint pos, BuildingType type) const;
    double evaluateMineSite(MapPoint pos, BuildingType mineType) const;
    double evaluateIndustrySite(MapPoint pos, BuildingType type) const;
    double evaluateCatapultSite(MapPoint pos) const;
    double evaluateStorehouseSite(MapPoint pos) const;
    double evaluateMilitarySite(MapPoint pos, BuildingType type, const EconomyState& eco, MilitaryRole role) const;
    double evaluateMountainExpansionBonus(MapPoint pos, const EconomyState& eco) const;
    double evaluateDirectionalExpansionBonus(MapPoint pos) const;

    void applyMilitarySettingsIfNeeded();
    void enforceExclusiveCoinPolicy();
    void setBuildingTroopLimits(const nobMilitary* mil, const std::array<unsigned, 5>& limits);
    void manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco);
    void evaluateTacticalAttacks();
    unsigned countAvailableGenerals(MapPoint dest) const;
    double scoreAttackTarget(const nobMilitary* enemyMil) const;
    double computeRoadConnectionPenalty(MapPoint buildingPos) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    bool isNearFrontlineMilitary(MapPoint pos, unsigned radius) const;
    unsigned distanceToEnemyBorder(MapPoint pos) const;
    bool isNearCoreEconomy(MapPoint pos, unsigned radius) const;
    unsigned distanceToNearestStorehouse(MapPoint pos) const;
    void refreshMapCaches() const;
    const std::vector<MapPoint>& getOwnedCandidatePoints() const;
    const std::vector<MapPoint>& getUnclaimedMountainPoints() const;
    const std::vector<MapPoint>& getEnemyBorderPoints() const;
    std::vector<const nobMilitary*> findVisibleEnemyMilitaryBuildings() const;

    std::unordered_map<unsigned, unsigned> geologistCallHistory_;
    std::unordered_map<unsigned, unsigned> buildingFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> mineExhaustionTicks_;
    std::unordered_map<unsigned, unsigned> unconnectedSiteFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> blockedSiteCooldown_;
    std::unordered_map<unsigned, unsigned> frontRotationCooldown_;
    std::unordered_set<unsigned> pausedForesters_;

    std::optional<MapPoint> trainingFortPos_;
    std::optional<MapPoint> plannedTrainingFortPos_;

    unsigned currentGF_ = 0u;
    unsigned nwfCount_ = 0u;
    unsigned lastConnectGF_ = 0u;
    unsigned lastBuildGF_ = 0u;
    unsigned lastStorehouseGF_ = 0u;
    unsigned lastRoadOptimizeGF_ = 0u;
    unsigned lastMineManageGF_ = 0u;
    unsigned lastMilitaryManageGF_ = 0u;
    unsigned lastAttackEvalGF_ = 0u;
    unsigned lastGeologistGF_ = 0u;
    unsigned lastMilitaryBuildGF_ = 0u;
    unsigned lastCatapultBuildGF_ = 0u;
    unsigned lastTrainingRotationGF_ = 0u;

    mutable std::vector<MapPoint> candidateCache_;
    mutable std::vector<MapPoint> unclaimedMountainCache_;
    mutable std::vector<MapPoint> enemyBorderCache_;
    mutable bool candidateCacheValid_ = false;
};
