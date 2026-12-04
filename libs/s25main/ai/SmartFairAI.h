// libs/s25main/ai/SmartFairAI.h
#pragma once

#include "AIPlayer.h"
#include "GameCommandFactory.h"
#include "gameTypes/BuildingQuality.h"
#include "gameTypes/BuildingType.h"
#include "gameTypes/Direction.h"
#include "gameTypes/GoodType.h"
#include "gameTypes/MapCoordinates.h"
#include "gameTypes/Resource.h"
#include <optional>
#include <vector>

class RoadSegment;
class noFlag;
class nobMilitary;

class SmartFairAI : public AIPlayer, public GameCommandFactory
{
public:
    SmartFairAI(unsigned playerId, const GameWorldBase& world, AI::Level level);

    void runGF(unsigned gf, bool isFirstGF) override;

protected:
    bool AddGC(gc::GameCommandPtr gc) override;

private:
    struct EconomyState
    {
        unsigned boards = 0;
        unsigned stones = 0;
        unsigned woodcutters = 0;
        unsigned sawmills = 0;
        unsigned foresters = 0;
        unsigned quarries = 0;
        unsigned farms = 0;
        unsigned activeConstructionSites = 0;
    };

    struct RoadPathResult
    {
        MapPoint targetFlagPos = MapPoint::Invalid();
        std::vector<Direction> route;
    };

    // Hauptzyklen der KI-Steuerung
    EconomyState analyzeEconomy() const;
    void planNextBuilding(const EconomyState& eco);
    void optimizeRoadFlags();
    void manageFrontlineCoins();
    void evaluateTacticalAttacks();

    // Straßennetz & Fahnen-Splitting
    bool canSafelyPlaceSplitFlag(MapPoint pos) const;
    void connectBuildingToRoadNetwork(MapPoint buildingPos);
    std::optional<RoadPathResult> findShortestRoadToNetwork(MapPoint startFlagPos, unsigned maxLength) const;

    // Bauplatz-Bewertung (Multi-Kriterien Utility-Scoring)
    double scoreBuildingSite(MapPoint pos, BuildingType type, const EconomyState& eco) const;
    double evaluateWoodcutterSite(MapPoint pos) const;
    double evaluateForesterSite(MapPoint pos) const;
    double evaluateQuarrySite(MapPoint pos) const;
    double evaluateFarmSite(MapPoint pos) const;
    double evaluateMilitarySite(MapPoint pos, BuildingType type) const;

    // Logistik-, Opportunitäts- und Erkundungshilfen
    double computeRoadConnectionPenalty(MapPoint buildingPos) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, ResourceType& outType, unsigned& outAmount) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    std::vector<MapPoint> getOwnedCandidatePoints() const;
    std::vector<const nobMilitary*> findVisibleEnemyMilitaryBuildings() const;
};
