// libs/s25main/ai/SmartFairAI.h
#pragma once

#include "AIPlayer.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodType.h"
#include "gameTypes/JobTypes.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Resource.h"
#include <map>
#include <optional>
#include <vector>

class RoadSegment;
class noFlag;
class nobMilitary;

class SmartFairAI : public AIPlayer
{
public:
    SmartFairAI(unsigned char playerId, const GameWorldBase& gwb, AI::Level level);

    void runGF(unsigned gf, bool gfisnwf) override;
    void onChatMessage(unsigned, ChatDestination, const std::string&) override {}

private:
    struct EconomyState
    {
        // Lagerbestände
        unsigned boards = 0;
        unsigned stones = 0;
        unsigned coal = 0;
        unsigned ironOre = 0;
        unsigned iron = 0;
        unsigned gold = 0;
        unsigned coins = 0;
        unsigned foodTotal = 0;

        // Grund- und Bauwirtschaft
        unsigned woodcutters = 0;
        unsigned sawmills = 0;
        unsigned foresters = 0;
        unsigned quarries = 0;
        unsigned storehouses = 0;

        // Nahrungskette
        unsigned fisheries = 0;
        unsigned farms = 0;
        unsigned wells = 0;
        unsigned mills = 0;
        unsigned bakeries = 0;
        unsigned pigFarms = 0;
        unsigned slaughterhouses = 0;
        unsigned breweries = 0;

        // Bergbau, Münzprägung & Rüstungsindustrie
        unsigned coalMines = 0;
        unsigned ironMines = 0;
        unsigned goldMines = 0;
        unsigned graniteMines = 0;
        unsigned ironSmelters = 0;
        unsigned metalworks = 0;
        unsigned armories = 0;
        unsigned mints = 0;

        // Militär, Belagerung & Baustellen
        unsigned militaryBuildings = 0;
        unsigned catapults = 0;
        unsigned activeConstructionSites = 0;
    };

    struct RoadPathResult
    {
        MapPoint targetFlagPos = MapPoint::Invalid();
        std::vector<Direction> route;
    };

    // Merkt sich pro Fahnen-Koordinate den letzten Geologen-Ruf (verhindert Spam)
    std::map<unsigned, unsigned> geologistCallHistory_;

    // Hauptzyklen der KI-Steuerung
    EconomyState analyzeEconomy() const;
    void planNextBuilding(const EconomyState& eco);
    void dispatchGeologists(unsigned currentGF);
    void optimizeRoadFlags();
    void manageFrontlineCoins();
    void evaluateTacticalAttacks();
    void cleanupObsoleteHinterlandMilitary();

    // Entscheidungslogik für den nächsten Bauauftrag
    BuildingType selectNextBuildingType(const EconomyState& eco) const;
    bool hasDiscoveredResourceForMine(ResourceType resType) const;
    bool needsLogisticsStorehouse() const;
    bool shouldBuildFrontlineCatapult(const EconomyState& eco) const;

    // Straßennetz & Fahnen-Splitting
    bool hasAdjacentFlag(MapPoint pos) const;
    bool canSafelyPlaceSplitFlag(MapPoint pos) const;
    void connectBuildingToRoadNetwork(MapPoint buildingPos);
    std::optional<RoadPathResult> findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength) const;

    // Bauplatz-Bewertung (Multi-Kriterien Utility-Scoring)
    double scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco) const;
    double evaluateWoodcutterSite(MapPoint pos) const;
    double evaluateForesterSite(MapPoint pos) const;
    double evaluateQuarrySite(MapPoint pos) const;
    double evaluateFisherySite(MapPoint pos) const;
    double evaluateFarmSite(MapPoint pos) const;
    double evaluateFoodProcessingSite(MapPoint pos, BuildingType type) const;
    double evaluateMineSite(MapPoint pos, ResourceType desiredResource, BuildingType mineType) const;
    double evaluateIndustrySite(MapPoint pos) const;
    double evaluateStorehouseSite(MapPoint pos) const;
    double evaluateCatapultSite(MapPoint pos) const;
    double evaluateMilitarySite(MapPoint pos, BuildingType type) const;

    // Logistik-, Opportunitäts-, Erkundungs- und Angriffshilfen
    unsigned getDistanceToNearestStorehouse(MapPoint pos) const;
    double computeRoadConnectionPenalty(MapPoint buildingPos) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, ResourceType& outType, unsigned& outAmount) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    double scoreAttackTarget(const nobMilitary* enemyMil, unsigned availableAttackers) const;
    std::vector<MapPoint> getOwnedCandidatePoints() const;
    std::vector<const nobMilitary*> findVisibleEnemyMilitaryBuildings() const;
};
