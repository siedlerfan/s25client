// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ai/AIPlayer.h"
#include "gameTypes/BuildingTypes.h"
#include "gameTypes/Direction.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/SettingsTypes.h"
#include "notifications/Subscription.h"
#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class noFlag;
class nobBaseWarehouse;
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
        TrainingBorderExpansion,
        TrainingFallback,
        BorderStronghold,
        MountainExpansion,
        OffensiveExpansion,
        AllDirectionExpansion,
        TerritoryDefenseWatchtower,
        GoldDefense
    };

    struct BuildRequest
    {
        BuildingType type;
        MilitaryRole role = MilitaryRole::Any;
        bool clearingWoodcutter = false;
    };

    struct ExpansionGainEstimate
    {
        unsigned newVisibleWalkable = 0u;
        unsigned newInvisible = 0u;
        unsigned newMountainTargets = 0u;
    };

    struct EconomyState
    {
        unsigned boards = 0;
        unsigned warehouseBoards = 0;
        unsigned stones = 0;
        unsigned warehouseStones = 0;
        unsigned coal = 0;
        unsigned ironOre = 0;
        unsigned iron = 0;
        unsigned gold = 0;
        unsigned coins = 0;
        unsigned beer = 0;
        unsigned grain = 0;
        unsigned foodTotal = 0;

        unsigned hqSwords = 0;
        unsigned hqShields = 0;
        unsigned hqPrivates = 0;
        unsigned hqNonGenerals = 0;
        unsigned hqGenerals = 0;
        unsigned totalNonGenerals = 0;
        unsigned totalGenerals = 0;
        std::array<unsigned, 5> hqByRank = {0u, 0u, 0u, 0u, 0u};

        bool toolShortage = false;

        unsigned woodcutters = 0;
        unsigned sawmills = 0;
        unsigned foresters = 0;
        unsigned quarries = 0;
        unsigned workingQuarries = 0;

        unsigned fisheries = 0;
        unsigned hunters = 0;
        unsigned farms = 0;
        unsigned wells = 0;
        unsigned mills = 0;
        unsigned bakeries = 0;
        unsigned pigFarms = 0;
        unsigned slaughterhouses = 0;
        unsigned finishedFisheries = 0;
        unsigned finishedHunters = 0;
        unsigned finishedFarms = 0;
        unsigned finishedWells = 0;
        unsigned finishedMills = 0;
        unsigned finishedBakeries = 0;
        unsigned finishedPigFarms = 0;
        unsigned finishedSlaughterhouses = 0;
        unsigned breweries = 0;
        unsigned donkeyBreeders = 0;

        unsigned coalMines = 0;
        unsigned ironMines = 0;
        unsigned graniteMines = 0;
        unsigned goldMines = 0;
        unsigned productiveMines = 0;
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

        unsigned connectedFinishedSawmills = 0;
        unsigned connectedSawmillSites = 0;
        unsigned connectedFinishedWoodcutters = 0;
        unsigned connectedWoodcutters = 0;
        bool sawmillEmergency = false;
        bool needsEmergencySawmillSite = false;
        bool needsEmergencyWoodcutter = false;

        unsigned getTotalMines() const { return coalMines + ironMines + graniteMines + goldMines; }
        unsigned getOreMines() const { return coalMines + ironMines + goldMines; }
    };

    struct RoadPathResult
    {
        MapPoint targetFlag;
        std::vector<Direction> route;
        bool needsTargetFlag = false;
    };

    struct PendingCongestionBypass
    {
        MapPoint flagA;
        MapPoint flagB;
        MapPoint midFlag;
        unsigned createdGF = 0u;
    };

    struct AttackForceSummary
    {
        unsigned totalSoldiers = 0u;
        unsigned strongSoldiers = 0u;
        unsigned generals = 0u;
        double totalPower = 0.0;
        std::vector<double> powersDescending;
    };

    struct LostMineSpot
    {
        MapPoint pos = MapPoint::invalid();
        BuildingType type = BuildingType::GoldMine;
        unsigned lostGF = 0u;
        bool wasOwnedLastTick = false;
        bool wasBuildableLastTick = false;
    };

    struct UnservedWaterConsumer
    {
        BuildingType type = BuildingType::Bakery;
        MapPoint pos = MapPoint::invalid();
        MapPoint partnerPos = MapPoint::invalid();
    };

    struct TrainingFortSlot
    {
        MapPoint pos = MapPoint::invalid();
        bool isFallback = false;
        unsigned pinnedGF = 0u;
        unsigned heldGeneralLimit = 9u;
        unsigned rotationHoldUntilGF = 0u;
    };

    EconomyState analyzeEconomy() const;
    void updateWeaponFocusMode(const EconomyState& eco);
    void updateEconomyExpansionStage(const EconomyState& eco);
    unsigned getEconomyExpansionStage() const;
    unsigned getDesiredBuilderCount(const EconomyState& eco) const;
    unsigned getTotalToolsOrdered() const;
    unsigned getTargetBreadChains() const;
    unsigned getTargetMeatChains() const;
    unsigned getMaxFarms() const;
    unsigned getMaxWells(const EconomyState& eco) const;
    unsigned getTargetGoldMines() const;
    unsigned getTargetIronMines() const;
    unsigned getTargetCoalMines() const;
    unsigned getMaxGraniteMines() const;
    unsigned getMaxOreMines() const;
    unsigned getMaxTotalMines() const;
    unsigned getTargetMineCount(BuildingType bt) const;
    unsigned getMaxMints() const;
    unsigned getTargetBreweries() const;
    std::optional<BuildRequest> selectNextBuildingType(const EconomyState& eco) const;
    unsigned getFoodProductionCapacity(const EconomyState& eco) const;
    unsigned getAllowedOreMines(const EconomyState& eco) const;
    std::optional<BuildingType> selectUrgentMineReplacement(const EconomyState& eco) const;
    std::optional<BuildingType> selectIncompleteFoodChainStep(const EconomyState& eco) const;
    std::optional<BuildRequest> selectFoodChainStep(const EconomyState& eco, unsigned maxFarms) const;
    std::vector<MapPoint> getUnassignedFarmPositions() const;
    std::vector<MapPoint> getUnassignedBuildingPositions(BuildingType anchorType, BuildingType partnerType,
                                                         unsigned maxDist) const;
    std::vector<UnservedWaterConsumer> getUnservedWaterConsumers() const;
    bool hasUnservedConsumerWithNearbyWellSpot(BuildingType consumerType) const;
    std::optional<BuildingType> selectMineToBuild(const EconomyState& eco, bool hasFoodForMines,
                                                  unsigned maxOreMines = 12u) const;
    bool hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco,
                                 MilitaryRole role = MilitaryRole::Any, bool clearingWoodcutter = false) const;
    void updateSawmillConnectivityState(unsigned currentGF);
    bool cancelCompetingSitesForSawmillEmergency(const EconomyState& eco);
    void planNextBuilding(const EconomyState& eco);

    unsigned getStandardWoodcutterTarget(const EconomyState& eco) const;
    unsigned getMaxWoodcuttersWithClearing(const EconomyState& eco) const;
    bool isTreeCoveredByWoodcutter(MapPoint treePos, unsigned workRadius) const;
    bool needsClearingWoodcutter(const EconomyState& eco, bool urgentOnly) const;

    bool isGoldDiscovered() const;
    bool hasClaimableGoldForInfra() const;
    bool wantsTrainingFortress(const EconomyState& eco) const;
    unsigned getMaxTrainingFortresses() const;
    unsigned getDesiredTrainingFortressCount(const EconomyState& eco) const;
    unsigned countDedicatedTrainingFortressesOrSites() const;
    bool wantsSecondTrainingFortress(const EconomyState& eco) const;
    bool hasValidSecondTrainingFortressSite(const EconomyState& eco) const;
    bool isTrainingFortressPos(MapPoint pos) const;
    bool isTrainingFortress(const nobMilitary* mil) const;
    bool hasFallbackTrainingFortress() const;
    bool isTrainingFortressPositionThreatened(MapPoint pos, const nobMilitary* mil = nullptr) const;
    bool isTrainingFortressThreatened(const nobMilitary* mil) const;
    unsigned countSafeBacklandFortresses() const;
    bool hasMintOrSite() const;
    bool hasDedicatedTrainingFortressOrSite() const;
    bool hasRealTrainingFortress() const;
    bool hasTrainingWatchtowerOrSite() const;
    bool isBacklandBeingClearedForFortress() const;
    bool hasAnyCastleSpot() const;
    bool shouldBuildBorderTrainingFortress(const EconomyState& eco) const;
    bool canUseFallbackTrainingFortress(const EconomyState& eco) const;
    bool shouldPauseForestersForGoldInfra() const;

    bool hasDiscoveredResourceForMine(BuildingType mineType) const;
    bool hasAnyOwnedMineSpot() const;
    bool needsEmergencyGraniteMine(const EconomyState& eco) const;
    unsigned getAccessibleGraniteCount() const;
    unsigned getDesiredQuarries(const EconomyState& eco) const;
    unsigned getMaxAllowedFisheries() const;
    unsigned getDesiredFisheries(const EconomyState& eco) const;
    unsigned getDesiredHunters(const EconomyState& eco) const;
    bool hasActiveStorehouseSite() const;
    bool needsForwardStorehouse() const;
    unsigned getMaxParallelExpansionSites(const EconomyState& eco) const;
    bool hasExpansionSiteNear(MapPoint target, unsigned radius) const;
    bool needsPeriodicExpansion(const EconomyState& eco) const;
    bool needsGoldMountainExpansion(const EconomyState& eco) const;
    bool needsMountainExpansion(const EconomyState& eco) const;
    bool hasActiveGoldEconomy() const;
    bool hasActiveTrainingPipeline() const;
    bool hasActiveSoldierProduction() const;
    bool isDepletedEndgame() const;
    unsigned getFrontStagnationGF() const;
    bool hasEnemyTargetInSoldierAttackRange(bool forceRefresh = false) const;
    bool hasVisibleUnreachableEnemyHq(bool forceRefresh = false) const;
    bool needsOffensiveExpansion(const EconomyState& eco) const;

    bool hasActiveReachableFront() const;
    unsigned countActiveFrontCatapults() const;
    unsigned getMaxCatapults() const;
    bool isCatapultDue(const EconomyState& eco) const;
    bool hasHighPriorityCatapultSite(const EconomyState& eco) const;

    unsigned countBacklandFortresses() const;
    unsigned countFrontFortresses(bool includeBeingCaptured = false) const;
    bool hasActiveFrontFortressSite() const;
    unsigned countOwnWatchtowers(bool includeBeingCaptured = false) const;
    bool hasActiveWatchtowerSite() const;
    unsigned getMaxFrontFortresses(const EconomyState& eco) const;
    unsigned countOwnFrontFortressesNear(MapPoint center, unsigned radius, bool includeBeingCaptured = false) const;
    unsigned countOwnStrongholdsNear(MapPoint center, unsigned radius, bool includeBeingCaptured = false) const;
    bool hasTroopReserveForNewStronghold(const EconomyState& eco, BuildingType type) const;
    bool hasValidBacklandFortressSite(const EconomyState& eco) const;
    bool hasUrgentUnfortifiedFrontline(const EconomyState& eco) const;
    bool needsBorderFortress(const EconomyState& eco) const;
    bool needsBorderWatchtower(const EconomyState& eco) const;
    bool hasValidBorderStrongholdSite(BuildingType type, const EconomyState& eco) const;
    unsigned getMaxTerritoryWatchtowers(const EconomyState& eco) const;
    bool needsTerritoryWatchtower(const EconomyState& eco) const;
    bool hasValidTerritoryWatchtowerSite(const EconomyState& eco) const;
    bool isGoldDefenseAnchorCovered(MapPoint pt) const;
    std::vector<MapPoint> getUnfortifiedGoldDefenseAnchors() const;
    bool needsGoldDefenseStronghold(const EconomyState& eco) const;
    ExpansionGainEstimate estimateNewClaimedTerritory(MapPoint pos, BuildingType type) const;
    bool isForwardEarlyWarningFortress(const nobMilitary* mil) const;
    bool canSafelyDemolishMilitary(const nobMilitary* mil) const;

    const nobMilitary* findMilitaryFortressAt(MapPoint pos) const;
    bool hasFortressSiteAt(MapPoint pos) const;
    const nobMilitary* findMilitaryBuildingAt(MapPoint pos) const;
    bool hasMilitarySiteAt(MapPoint pos) const;
    void updateTrainingFortress();
    std::vector<const nobMilitary*> findTrainingFortresses() const;
    const nobMilitary* findTrainingFortress() const;

    void updateTrackedMines(unsigned currentGF);
    void dispatchGeologists(unsigned currentGF);
    void manageMinesAndQuarries(unsigned currentGF);
    void manageCatapults(const EconomyState& eco);
    void manageArmories(const EconomyState& eco);
    void manageToolProduction(const EconomyState& eco);
    void manageTransportPriorities(const EconomyState& eco);
    void manageCoalAndSurplusConsumers(const EconomyState& eco);
    void manageStorehouses();

    const std::vector<const noFlag*>& collectMainNetworkFlags() const;
    const std::vector<MapPoint>& getMainRoadSplitPoints() const;
    bool connectFlagComponentToNetwork(const std::vector<const noFlag*>& islandFlags,
                                       const std::vector<const noFlag*>& mainFlags, unsigned maxLength,
                                       bool strictFarmCheck);
    bool bridgeComponentViaOwnCorridor(const std::vector<const noFlag*>& islandFlags,
                                       const std::vector<const noFlag*>& mainFlags, unsigned maxDirectRoadLen,
                                       unsigned currentGF);
    void ensureBuildingSitesConnected(unsigned currentGF);
    void optimizeRoadFlags();
    void relieveCongestedRoadSegments();
    void optimizeHqRoadNetwork();
    bool hasAdjacentFlag(MapPoint pos) const;
    bool isNearAnyFarm(MapPoint pos, unsigned radius) const;
    bool isRoadPathSafeForFarms(MapPoint startFlagPos, MapPoint endFlagPos,
                               const std::vector<Direction>& route) const;
    bool isRoadPathSafeForReservedTrainingCastle(MapPoint startFlagPos, MapPoint endFlagPos,
                                                 const std::vector<Direction>& route,
                                                 MapPoint ignoredCastlePos = MapPoint::invalid()) const;
    bool routePassesThrough(MapPoint startFlagPos, const std::vector<Direction>& route, MapPoint forbidden) const;
    bool canSafelyPlaceSplitFlag(MapPoint pos) const;
    bool connectBuildingToRoadNetwork(MapPoint buildingPos, bool allowFallback = false);
    std::optional<RoadPathResult>
    findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength, bool strictFarmCheck,
                              MapPoint forbiddenPoint = MapPoint::invalid(), bool allowRoadSplits = false) const;
    std::optional<MapPoint> findCloserRoadSplitPoint(MapPoint startFlagPos, unsigned maxDistExclusive) const;

    double scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco,
                             MilitaryRole role = MilitaryRole::Any, bool clearingWoodcutter = false) const;
    double evaluateWoodcutterSite(MapPoint pos, bool clearingMode = false) const;
    double evaluateForesterSite(MapPoint pos) const;
    double evaluateQuarrySite(MapPoint pos) const;
    double evaluateFisherySite(MapPoint pos) const;
    double evaluateHunterSite(MapPoint pos) const;
    double evaluateFarmSite(MapPoint pos, const EconomyState& eco) const;
    double evaluateFoodProcessingSite(MapPoint pos, BuildingType type, bool sawmillEmergency = false) const;
    double evaluateMineSite(MapPoint pos, BuildingType mineType) const;
    double evaluateIndustrySite(MapPoint pos, BuildingType type) const;
    double evaluateCatapultSite(MapPoint pos) const;
    double evaluateStorehouseSite(MapPoint pos) const;
    double evaluateMilitarySite(MapPoint pos, BuildingType type, const EconomyState& eco, MilitaryRole role) const;
    double evaluateMountainExpansionBonus(MapPoint pos, const EconomyState& eco) const;
    double evaluateOffensiveExpansionBonus(MapPoint pos) const;
    double evaluateDirectionalExpansionBonus(MapPoint pos) const;
    double evaluateOpenMeadowExpansionBonus(MapPoint pos) const;

    void applyBuildOrderIfNeeded(unsigned currentGF, bool prioritizeSawmill);
    void applyMilitarySettingsIfNeeded(unsigned currentGF);
    void enforceGoldPolicy(unsigned currentGF);
    void setBuildingTroopLimits(const nobMilitary* mil, const std::array<unsigned, 5>& limits);
    void manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco);
    void evaluateTacticalAttacks();
    AttackForceSummary evaluateAvailableAttackForce(MapPoint dest, bool isHqTarget = false,
                                                    bool relaxReserve = false) const;
    double computeStrategicTargetBonus(MapPoint targetPos, uint8_t enemyOwner) const;
    double scoreAttackTarget(const nobMilitary* enemyMil, double requiredRatio, unsigned stagnationGF,
                             bool depletedEndgame, bool activeBuildup, bool allowAttrition, unsigned& outAttackCount,
                             bool& outIsAttrition) const;
    double scoreWarehouseAttackTarget(const nobBaseWarehouse* enemyWh, bool enemyHasMilitary, double requiredRatio,
                                      unsigned stagnationGF, bool depletedEndgame, bool activeBuildup,
                                      bool allowAttrition, unsigned& outAttackCount, bool& outIsAttrition) const;

    double computeRoadConnectionPenalty(MapPoint buildingPos, BuildingType type, bool extendedReach = false) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const;
    unsigned countFarmableTilesInRadius2(MapPoint pos) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    bool isApproachingEnemyZone(MapPoint pos) const;
    bool isNearCoreEconomy(MapPoint pos, unsigned radius) const;
    unsigned distanceToNearestStorehouse(MapPoint pos) const;
    unsigned distanceToNearestBuildingOrSite(MapPoint pos, BuildingType type,
                                             std::optional<BuildingType> excludeNearType = std::nullopt,
                                             unsigned excludeRadius = 0u) const;
    unsigned minDistanceToOwnCatapult(MapPoint pos) const;
    unsigned distanceToNearestOwnFrontline(MapPoint pos) const;
    unsigned distanceToNearestEnemyBorder(MapPoint pos, unsigned maxRadius) const;

    void refreshLandReachabilityCache() const;
    unsigned getLandDistanceFromOwnTerritory(MapPoint pos) const;
    unsigned getLandDistanceToEnemyMilitary(MapPoint pos) const;
    unsigned getLandDistanceToEnemyBorder(MapPoint pos) const;

    void refreshMapCaches() const;
    void refreshReservedTrainingCastleSpots() const;
    void ensureTickVisibleEnemies() const;
    void ensureTickWoodcutterContext() const;
    void ensureTickFisheryContext() const;
    void markDepletedFishArea(MapPoint pos, bool engineConfirmedOutOfResources);
    void ensureTickOwnMilAndHqPositions() const;
    void ensureTickEnemyStrategicBuildings() const;
    void ensureTickDirectionalContext() const;
    void ensureTickBorderStrongholdContext() const;
    void ensureTickTerritoryWatchtowerContext() const;
    void ensureTickTerritoryHolders() const;
    unsigned getDistanceToNearestMainFlag(MapPoint pos) const;
    int getBorderlandValue(MapPoint pos) const;
    const std::vector<MapPoint>& getOwnedCandidatePoints() const;
    const std::vector<MapPoint>& getCandidatePointsForBuilding(BuildingType bType) const;
    const std::vector<MapPoint>& getUnclaimedMountainPoints() const;
    const std::vector<MapPoint>& getForestedMountainPoints() const;
    const std::vector<MapPoint>& getBorderForestPoints() const;
    const std::vector<MapPoint>& getFlatForestPoints() const;
    const std::vector<MapPoint>& getVisibleGoldSignPoints() const;
    const std::vector<MapPoint>& getUnclaimedOreSignPoints() const;
    const std::vector<MapPoint>& getEnemyBorderPoints() const;
    const std::vector<MapPoint>& getMainNetworkFlagPositions() const;
    const std::vector<MapPoint>& getReservedTrainingCastleSpots() const;
    const std::vector<const noFlag*>& getOwnedFlags() const;
    const std::vector<const nobMilitary*>& findVisibleEnemyMilitaryBuildings() const;
    const std::vector<const nobMilitary*>& findReachableEnemyMilitaryBuildings() const;
    const std::vector<const nobBaseWarehouse*>& findVisibleEnemyAttackableWarehouses() const;

    struct VisibleEnemyStrategicBld
    {
        MapPoint pos;
        uint8_t owner;
        BuildingType type;
    };

    struct ReachableEnemyInfo
    {
        const nobMilitary* mil;
        MapPoint pos;
        bool uncoveredForFortress;
        bool uncoveredForWatchtower;
    };

    struct TerritoryHolder
    {
        MapPoint pos;
        unsigned radius;
    };

    struct TickPlanContext
    {
        bool visibleEnemiesValid = false;
        std::vector<const nobMilitary*> visibleEnemyMils;
        std::vector<const nobBaseWarehouse*> visibleEnemyAttackableWhs;

        bool reachableEnemiesValid = false;
        std::vector<const nobMilitary*> reachableEnemyMils;

        bool woodcutterValid = false;
        unsigned woodcutterWorkRadius = 0u;
        std::vector<MapPoint> uncoveredMountainTrees;
        std::vector<MapPoint> uncoveredUnconnectedTrees;
        std::vector<MapPoint> uncoveredBorderTrees;
        std::vector<MapPoint> uncoveredFlatTrees;
        bool needsFlatForestClearing = false;

        bool ownMilAndHqValid = false;
        std::vector<MapPoint> ownMilAndHqPositions;

        bool mountainGoldValid = false;
        std::vector<std::pair<MapPoint, unsigned>> goldTargetsWithExistingDist;

        bool offensiveValid = false;
        unsigned bestOwnMilLandDist = 0u;
        unsigned bestOwnBorderLandDist = 0u;

        bool enemyStrategicValid = false;
        std::vector<VisibleEnemyStrategicBld> visibleEnemyStrategicBuildings;

        bool directionalValid = false;
        MapPoint dirHqPos = MapPoint::invalid();
        std::array<unsigned, 8> dirSectorCounts = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
        unsigned dirMinSectorCount = 0u;

        bool borderStrongholdValid = false;
        std::vector<ReachableEnemyInfo> borderStrongholdEnemies;
        std::vector<MapPoint> borderFortressUncoveredOwnMils;
        std::vector<MapPoint> borderWatchtowerUncoveredOwnMils;

        bool territoryWatchtowerValid = false;
        std::vector<std::pair<MapPoint, unsigned>> uncoveredTerritoryWatchtowerAnchors;

        bool territoryHoldersValid = false;
        std::vector<TerritoryHolder> territoryHolders;

        bool foodUnassignedFarmsValid = false;
        std::vector<MapPoint> unassignedFarms;
        bool foodUnassignedMillsValid = false;
        std::vector<MapPoint> unassignedMills;
        bool foodUnassignedPigFarmsValid = false;
        std::vector<MapPoint> unassignedPigFarms;
        bool foodWaterValid = false;
        std::vector<UnservedWaterConsumer> unservedWaterConsumers;
        bool goldDefenseAnchorsValid = false;
        std::vector<MapPoint> goldDefenseAnchors;

        bool fisheryValid = false;
        unsigned fisherWorkRadius = 0u;
        std::vector<uint8_t> freshCoastalWaterMask;
        std::vector<uint8_t> freshFishShoreMask;
        std::vector<uint8_t> nearFreshFishShoreMask;

        void reset()
        {
            visibleEnemiesValid = false;
            visibleEnemyMils.clear();
            visibleEnemyAttackableWhs.clear();
            reachableEnemiesValid = false;
            reachableEnemyMils.clear();
            woodcutterValid = false;
            woodcutterWorkRadius = 0u;
            uncoveredMountainTrees.clear();
            uncoveredUnconnectedTrees.clear();
            uncoveredBorderTrees.clear();
            uncoveredFlatTrees.clear();
            needsFlatForestClearing = false;
            ownMilAndHqValid = false;
            ownMilAndHqPositions.clear();
            mountainGoldValid = false;
            goldTargetsWithExistingDist.clear();
            offensiveValid = false;
            bestOwnMilLandDist = 0u;
            bestOwnBorderLandDist = 0u;
            enemyStrategicValid = false;
            visibleEnemyStrategicBuildings.clear();
            directionalValid = false;
            dirHqPos = MapPoint::invalid();
            dirSectorCounts = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
            dirMinSectorCount = 0u;
            borderStrongholdValid = false;
            borderStrongholdEnemies.clear();
            borderFortressUncoveredOwnMils.clear();
            borderWatchtowerUncoveredOwnMils.clear();
            territoryWatchtowerValid = false;
            uncoveredTerritoryWatchtowerAnchors.clear();
            territoryHoldersValid = false;
            territoryHolders.clear();
            foodUnassignedFarmsValid = false;
            unassignedFarms.clear();
            foodUnassignedMillsValid = false;
            unassignedMills.clear();
            foodUnassignedPigFarmsValid = false;
            unassignedPigFarms.clear();
            foodWaterValid = false;
            unservedWaterConsumers.clear();
            goldDefenseAnchorsValid = false;
            goldDefenseAnchors.clear();
            fisheryValid = false;
            fisherWorkRadius = 0u;
        }
    };

    std::unordered_map<unsigned, unsigned> geologistCallHistory_;
    std::unordered_map<unsigned, unsigned> buildingFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> workerFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> militaryFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> demolishedMilitaryCooldown_;
    std::unordered_map<unsigned, unsigned> mineExhaustionTicks_;
    std::unordered_map<unsigned, unsigned> unconnectedSiteFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> blockedSiteCooldown_;
    std::unordered_map<unsigned, unsigned> tempUnreachableCooldown_;
    std::unordered_map<unsigned, unsigned> frontRotationCooldown_;
    std::unordered_map<unsigned, unsigned> coinCmdCooldown_;
    std::unordered_map<unsigned, unsigned> attackTargetCooldown_;
    std::unordered_map<uint64_t, unsigned> congestedEdgeTicks_;
    std::unordered_map<uint64_t, unsigned> congestionBypassCooldown_;
    std::unordered_map<unsigned, unsigned> deadEndFlagTicks_;
    std::unordered_set<unsigned> depletedMineSpots_;
    std::unordered_set<unsigned> depletedFishWaterNodes_;
    std::unordered_set<unsigned> depletedFisherySpots_;
    std::unordered_set<unsigned> notifiedOutOfResourcesQuarries_;
    std::unordered_set<unsigned> notifiedOutOfResourcesFisheries_;
    std::unordered_set<unsigned> pausedForesters_;
    std::unordered_set<unsigned> clearingWoodcutterSpots_;
    std::unordered_set<unsigned> roadSplitAttempted_;
    std::unordered_set<unsigned> knownOwnedMilitary_;
    std::array<unsigned, 4> pendingMineReplacements_ = {0u, 0u, 0u, 0u};
    std::array<unsigned, 4> pendingMineReplacementGF_ = {0u, 0u, 0u, 0u};
    std::unordered_map<unsigned, BuildingType> trackedActiveMines_;
    std::unordered_map<unsigned, LostMineSpot> lostMineSpots_;
    std::unordered_map<unsigned, unsigned> disconnectedSawmillFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> relayFlagProtectedUntilGF_;
    // Declared after notifiedOutOfResources* sets so unsubscription happens before they are destroyed
    Subscription subBuildingNote_;

    std::optional<PendingCongestionBypass> pendingBypass_;

    std::vector<TrainingFortSlot> trainingForts_;
    std::optional<MapPoint> pendingReplacementTrainingPos_;
    unsigned pendingReplacementTrainingGF_ = 0u;
    bool secondTrainingFortUnlocked_ = false;
    unsigned goldInfraFirstNeededGF_ = 0u;
    unsigned lastForestedMountainCount_ = 0u;

    bool mintsPaused_ = false;
    bool donkeyBreedersPaused_ = false;
    bool transportSettingsApplied_ = false;
    bool woodTransportBoosted_ = false;
    bool toolSettingsApplied_ = false;
    std::array<uint8_t, 12> lastToolWeights_ = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};

    MapPoint lastPlannedSitePos_ = MapPoint::invalid();
    unsigned lastPlannedSiteGF_ = 0u;
    bool hasEverHadFinishedSawmill_ = false;

    unsigned currentGF_ = 0u;
    unsigned lastMilitaryBuildGF_ = 0u;
    unsigned lastBorderFortressBuildGF_ = 0u;
    unsigned lastWatchtowerBuildGF_ = 0u;
    unsigned lastFarmRelocationGF_ = 0u;
    unsigned lastCatapultBuildGF_ = 0u;
    unsigned lastStorehouseBuildGF_ = 0u;
    unsigned lastMilitarySettingsGF_ = 0u;
    unsigned lastMountainProbeGF_ = 0u;
    unsigned lastAttackGF_ = 0u;
    unsigned lastAttritionAttackGF_ = 0u;
    unsigned lastFrontProgressGF_ = 0u;
    unsigned frontContactStartGF_ = 0u;
    unsigned lastObservedEnemyTargetCount_ = 0u;
    unsigned lastObservedOwnMilCount_ = 0u;
    bool militarySettingsApplied_ = false;
    bool buildOrderApplied_ = false;
    bool buildOrderSawmillEmergency_ = false;
    bool buildOrderWeaponFocus_ = false;
    bool allGeneralsWeaponFocus_ = false;
    bool hasEverEnteredWeaponFocus_ = false;
    unsigned economyExpansionStage_ = 0u;
    unsigned expansionToolWaveOrdered_ = 0u;

    unsigned nextConnectGF_ = 0u;
    unsigned nextPlanGF_ = 0u;
    unsigned nextStorehouseGF_ = 0u;
    unsigned nextRoadOptGF_ = 0u;
    unsigned nextMineManageGF_ = 0u;
    unsigned nextMilitaryManageGF_ = 0u;
    unsigned nextAttackGF_ = 0u;
    unsigned nextGeologistGF_ = 0u;

    mutable std::vector<MapPoint> candidateCache_;
    mutable std::vector<MapPoint> mineCandidates_;
    mutable std::vector<MapPoint> hutCandidates_;
    mutable std::vector<MapPoint> houseCandidates_;
    mutable std::vector<MapPoint> castleCandidates_;
    mutable std::vector<MapPoint> harborCandidates_;
    mutable std::vector<MapPoint> unclaimedMountainCache_;
    mutable std::vector<MapPoint> forestedMountainCache_;
    mutable std::vector<MapPoint> borderForestCache_;
    mutable std::vector<MapPoint> flatForestCache_;
    mutable std::vector<MapPoint> visibleGoldSignCache_;
    mutable std::vector<MapPoint> unclaimedOreSignCache_;
    mutable std::vector<MapPoint> enemyBorderCache_;
    mutable std::vector<MapPoint> mainFlagPosCache_;
    mutable std::vector<MapPoint> reservedTrainingCastleSpots_;
    mutable std::vector<const noFlag*> ownedFlagsCache_;
    mutable std::vector<const noFlag*> mainFlagsCache_;
    mutable std::vector<MapPoint> mainRoadSplitPointsCache_;
    mutable std::unordered_map<unsigned, BuildingType> knownOreSpots_;
    mutable std::unordered_map<unsigned, unsigned> observedGoldDefenseSpots_;
    mutable unsigned accessibleGraniteCache_ = 0u;
    mutable bool candidateCacheValid_ = false;
    mutable bool mainNetworkCacheValid_ = false;
    mutable bool mainRoadSplitPointsValid_ = false;
    mutable bool reservedTrainingCastleSpotsValid_ = false;

    mutable std::vector<uint8_t> distToMainFlagCache_;
    mutable std::vector<uint8_t> nearBorderlandMask_;
    mutable std::vector<uint8_t> borderlandDist_;
    mutable std::vector<MapPoint> scratchBfsQueue_;

    mutable std::vector<uint32_t> roadBfsStamp_;
    mutable std::vector<uint16_t> roadBfsDist_;
    mutable std::vector<MapPoint> roadBfsQueue_;
    mutable uint32_t roadBfsEpoch_ = 0u;
    mutable std::vector<uint32_t> roadTargetStamp_;
    mutable std::vector<uint8_t> roadTargetNeedsFlag_;
    mutable uint32_t roadTargetEpoch_ = 0u;

    mutable std::unordered_map<uint32_t, bool> validSiteMemo_;
    mutable TickPlanContext tickCtx_;

    mutable bool cachedHasEnemyInAttackRange_ = false;
    mutable bool cachedHasUnreachableEnemyHq_ = false;
    mutable unsigned lastAttackRangeCheckGF_ = 0u;
    mutable bool attackRangeCacheValid_ = false;

    mutable std::vector<uint8_t> ownLandDistCache_;
    mutable std::vector<uint8_t> enemyMilLandDistCache_;
    mutable std::vector<uint8_t> enemyBorderLandDistCache_;
    mutable unsigned lastLandBfsGF_ = 0u;
    mutable bool landBfsCacheValid_ = false;
};
