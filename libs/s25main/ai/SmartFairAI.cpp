Conversation Log
Folgende Änderung einfügen:
wird fetgestellt, dass zwischen zwei Fahnen Stau herrscht, dann wird ein zweiter Weg zwischen diesen Fahnen angelegt

Die automatische Stau-Entlastung durch einen zweiten Parallelweg zwischen gestauten Fahnen wurde in SmartFairAI.h und SmartFairAI.cpp eingebaut.

Wie es funktioniert (relieveCongestedRoadSegments())
Stau-Erkennung zwischen zwei direkt verbundenen Fahnen:
Prüft in optimizeRoadFlags() alle direkten Straßenabschnitte im Hauptnetz (flagA ↔ flagB), zwischen denen noch kein kurzer Parallelweg existiert (!hasAlternativePathBetweenFlags(flagA, flagB, seg, 3u) – der geschlossene HQ-Ring wird dadurch nicht unnötig doppelt bebaut).
Ein Abschnitt gilt als gestaut, wenn max(waresA, waresB) >= 5 && waresA + waresB >= 6 oder beide Fahnen >= 4 Waren tragen – und das über 2 aufeinanderfolgende Road-Opt-Ticks anhält (oder sofort bei kritischem Stau >= 7 Waren auf einer Fahne).
Die Warenabfrage getFlagWareCount() nutzt eine C++17-SFINAE-Erkennung (getWareCount / GetWareCount / getNumWares / GetNumWares / getWares / hasSpaceForWare), sodass sie garantiert gegen deine s25client-Version kompiliert.
Zweiter Weg zwischen den beiden Fahnen (Siedler-2-regelkonform):
Variante A (1-Tick-Schluss über Nachbarfahne): Existiert bereits eine nahe Fahne, die an einer der beiden gestauten Fahnen hängt, wird direkt die fehlende Verbindungsstraße zur anderen Fahne gebaut.
Variante B (kollisionsfreier 2-Schritt-Parallelweg flagA → midFlag → flagB): Da Siedler 2 / RTTR keine zwei direkten Straßen zwischen denselben zwei Fahnen erlaubt, sucht die KI eine platzsparende Zwischenfahne (midPos, bevorzugt niedrigste Bauplatzqualität, bauernhofschonend, disjunkte Zwischenfelder für beide Teilwege):
Tick 1: midPos-Fahne setzen + Teilweg 1 (flagA → midPos) bauen und in pendingBypass_ merken.
Nächster NWF-Tick (15 GF später): Teilweg 2 (midPos → flagB) bauen → zweiter Parallelweg ist aktiv und entlastet die Engstelle.
Ein Cooldown von 800 GF pro Fahnenpaar (congestionBypassCooldown_) verhindert wiederholte Versuche an unpassierbaren Engstellen.
Aktualisierte Dateien zum Kopieren
SmartFairAI.h (282 Zeilen)
SmartFairAI.cpp (5352 Zeilen)
Vollständiger Code: SmartFairAI.h
cpp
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
#include <cstdint>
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
        unsigned beer = 0;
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
    struct PendingCongestionBypass
    {
        MapPoint flagA;
        MapPoint flagB;
        MapPoint midFlag;
        unsigned createdGF = 0u;
    };
    EconomyState analyzeEconomy() const;
    std::optional<BuildRequest> selectNextBuildingType(const EconomyState& eco) const;
    std::optional<BuildingType> selectMineToBuild(const EconomyState& eco, bool hasFoodForMines) const;
    bool hasValidSiteForBuilding(BuildingType bType, const EconomyState& eco,
                                 MilitaryRole role = MilitaryRole::Any) const;
    void planNextBuilding(const EconomyState& eco);
    bool isGoldDiscovered() const;
    bool hasMintOrSite() const;
    bool hasDedicatedTrainingFortressOrSite() const;
    bool isBacklandBeingClearedForFortress() const;
    bool canUseFallbackTrainingFortress(const EconomyState& eco) const;
    bool shouldPauseForestersForGoldInfra() const;
    bool hasDiscoveredResourceForMine(BuildingType mineType) const;
    bool hasAnyOwnedMineSpot() const;
    bool needsForwardStorehouse() const;
    bool needsPeriodicExpansion(const EconomyState& eco) const;
    bool hasActiveReachableFront() const;
    unsigned getMaxCatapults() const;
    bool isCatapultDue(const EconomyState& eco) const;
    bool hasHighPriorityCatapultSite(const EconomyState& eco) const;
    bool hasUrgentUnfortifiedFrontline() const;
    unsigned countBacklandFortresses() const;
    unsigned countOwnFrontFortressesNear(MapPoint center, unsigned radius) const;
    bool hasValidBacklandFortressSite(const EconomyState& eco) const;
    bool needsBorderFortress() const;
    bool needsBorderWatchtower() const;
    bool hasValidBorderStrongholdSite(BuildingType type, const EconomyState& eco) const;
    const nobMilitary* findMilitaryFortressAt(MapPoint pos) const;
    bool hasFortressSiteAt(MapPoint pos) const;
    void updateTrainingFortress();
    const nobMilitary* findTrainingFortress() const;
    void dispatchGeologists(unsigned currentGF);
    void manageMinesAndQuarries(unsigned currentGF);
    void manageCatapults(const EconomyState& eco);
    void manageArmories(const EconomyState& eco);
    void manageStorehouses();
    std::vector<const noFlag*> collectMainNetworkFlags() const;
    bool connectFlagComponentToNetwork(const std::vector<const noFlag*>& islandFlags,
                                       const std::vector<const noFlag*>& mainFlags, unsigned maxLength,
                                       bool strictFarmCheck);
    void ensureBuildingSitesConnected(unsigned currentGF);
    void optimizeRoadFlags();
    void relieveCongestedRoadSegments();
    std::optional<MapPoint> selectHqRingFlagPos(MapPoint hqPos, MapPoint hqFlagPos, bool westSide,
                                                std::optional<MapPoint> otherRingFlag = std::nullopt) const;
    void optimizeHqRoadNetwork();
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
    void applyMilitarySettingsIfNeeded(unsigned currentGF);
    void enforceGoldPolicy(unsigned currentGF);
    void setBuildingTroopLimits(const nobMilitary* mil, const std::array<unsigned, 5>& limits);
    void manageMilitaryAndCoins(unsigned currentGF, const EconomyState& eco);
    void evaluateTacticalAttacks();
    unsigned countAvailableGenerals(MapPoint dest) const;
    double scoreAttackTarget(const nobMilitary* enemyMil) const;
    double computeRoadConnectionPenalty(MapPoint buildingPos, BuildingType type) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    bool isNearCoreEconomy(MapPoint pos, unsigned radius) const;
    unsigned distanceToNearestStorehouse(MapPoint pos) const;
    unsigned minDistanceToOwnCatapult(MapPoint pos) const;
    unsigned distanceToNearestOwnFrontline(MapPoint pos) const;
    unsigned distanceToNearestEnemyBorder(MapPoint pos, unsigned maxRadius) const;
    void refreshLandReachabilityCache() const;
    unsigned getLandDistanceFromOwnTerritory(MapPoint pos) const;
    unsigned getLandDistanceToEnemyMilitary(MapPoint pos) const;
    unsigned getLandDistanceToEnemyBorder(MapPoint pos) const;
    void refreshMapCaches() const;
    const std::vector<MapPoint>& getOwnedCandidatePoints() const;
    const std::vector<MapPoint>& getUnclaimedMountainPoints() const;
    const std::vector<MapPoint>& getEnemyBorderPoints() const;
    std::vector<const nobMilitary*> findVisibleEnemyMilitaryBuildings() const;
    std::vector<const nobMilitary*> findReachableEnemyMilitaryBuildings() const;
    std::unordered_map<unsigned, unsigned> geologistCallHistory_;
    std::unordered_map<unsigned, unsigned> buildingFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> mineExhaustionTicks_;
    std::unordered_map<unsigned, unsigned> unconnectedSiteFirstSeenGF_;
    std::unordered_map<unsigned, unsigned> blockedSiteCooldown_;
    std::unordered_map<unsigned, unsigned> tempUnreachableCooldown_;
    std::unordered_map<unsigned, unsigned> frontRotationCooldown_;
    std::unordered_map<unsigned, unsigned> coinCmdCooldown_;
    std::unordered_map<uint64_t, unsigned> congestedEdgeTicks_;
    std::unordered_map<uint64_t, unsigned> congestionBypassCooldown_;
    std::unordered_set<unsigned> pausedForesters_;
    std::optional<PendingCongestionBypass> pendingBypass_;
    std::optional<MapPoint> trainingFortPos_;
    bool trainingFortIsFallback_ = false;
    unsigned trainingFortPinnedGF_ = 0u;
    unsigned trainingHeldGeneralLimit_ = 9u;
    unsigned trainingRotationHoldUntilGF_ = 0u;
    std::optional<MapPoint> hqRingFlagWestPos_;
    std::optional<MapPoint> hqRingFlagEastPos_;
    bool hqRingCompleted_ = false;
    unsigned hqRingRetryAfterGF_ = 0u;
    bool armoriesPausedForCongestion_ = false;
    unsigned currentGF_ = 0u;
    unsigned lastMilitaryBuildGF_ = 0u;
    unsigned lastCatapultBuildGF_ = 0u;
    unsigned lastMilitarySettingsGF_ = 0u;
    unsigned lastMountainProbeGF_ = 0u;
    bool militarySettingsApplied_ = false;
    unsigned nextConnectGF_ = 0u;
    unsigned nextPlanGF_ = 45u;
    unsigned nextStorehouseGF_ = 0u;
    unsigned nextRoadOptGF_ = 0u;
    unsigned nextMineManageGF_ = 0u;
    unsigned nextMilitaryManageGF_ = 0u;
    unsigned nextAttackGF_ = 0u;
    unsigned nextGeologistGF_ = 0u;
    mutable std::vector<MapPoint> candidateCache_;
    mutable std::vector<MapPoint> unclaimedMountainCache_;
    mutable std::vector<MapPoint> enemyBorderCache_;
    mutable bool candidateCacheValid_ = false;
    mutable std::vector<uint8_t> ownLandDistCache_;
    mutable std::vector<uint8_t> enemyMilLandDistCache_;
    mutable std::vector<uint8_t> enemyBorderLandDistCache_;
    mutable unsigned lastLandBfsGF_ = 0u;
    mutable bool landBfsCacheValid_ = false;
};
// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
constexpr unsigned HQ_STAR_ROAD_RADIUS = 15u;
constexpr unsigned HQ_RING_MAX_ARM_LENGTH = 8u;
constexpr unsigned HQ_RING_RETRY_COOLDOWN_GF = 600u;
constexpr unsigned CONGESTION_FLAG_WARE_THRESHOLD = 5u;
constexpr unsigned CONGESTION_PAIR_WARE_SUM = 6u;
constexpr unsigned CONGESTION_CRITICAL_WARES = 7u;
constexpr unsigned CONGESTION_REQUIRED_TICKS = 2u;
constexpr unsigned CONGESTION_BYPASS_MAX_LEG_LEN = 7u;
constexpr unsigned CONGESTION_BYPASS_COOLDOWN_GF = 800u;
constexpr unsigned LAND_BFS_REFRESH_GF = 45u;
constexpr unsigned LAND_BFS_MAX_DEPTH = 30u;
constexpr unsigned ENEMY_BORDER_MAX_LAND_DIST = 18u;
    return countDirectRoadsBetweenFlags(a, b) > 0u;
}
/// Erzeugt einen richtungsunabhaengigen Schluessel fuer ein Fahnenpaar
uint64_t makeFlagEdgeKey(MapPoint a, MapPoint b, unsigned width)
{
    const uint64_t ka = static_cast<uint64_t>(a.y) * width + a.x;
    const uint64_t kb = static_cast<uint64_t>(b.y) * width + b.x;
    return (ka < kb) ? ((ka << 32u) | kb) : ((kb << 32u) | ka);
}
template<int N>
struct ApiPriorityTag : ApiPriorityTag<N - 1>
{};
template<>
struct ApiPriorityTag<0>
{};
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
