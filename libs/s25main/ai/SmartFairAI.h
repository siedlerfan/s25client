// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "AIPlayer.h"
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

        // Nahrungskette
        unsigned fisheries = 0;
        unsigned farms = 0;
        unsigned wells = 0;
        unsigned mills = 0;
        unsigned bakeries = 0;
        unsigned pigFarms = 0;
        unsigned slaughterhouses = 0;
        unsigned breweries = 0;

        // Bergbau, Rüstung & Münzprägung
        unsigned coalMines = 0;
        unsigned ironMines = 0;
        unsigned graniteMines = 0;
        unsigned goldMines = 0;
        unsigned ironSmelters = 0;
        unsigned metalworks = 0;
        unsigned armories = 0;
        unsigned mints = 0;

        // Militär, Lager & Baustellen
        unsigned catapults = 0;
        unsigned storehouses = 0;
        unsigned militaryBuildings = 0;
        unsigned activeConstructionSites = 0;
    };

    struct RoadPathResult
    {
        MapPoint targetFlagPos = MapPoint::invalid();
        std::vector<Direction> route;
    };

    // Merkt sich pro Fahnen-Koordinate den letzten Geologen-Ruf (verhindert Spam)
    std::map<unsigned, unsigned> geologistCallHistory_;
    /// Zwischenspeicher fuer die Bauplatz-Kandidaten (wird in jedem Spielzug neu berechnet)
    mutable std::vector<MapPoint> candidateCache_;
    mutable bool candidateCacheValid_ = false;

    // Hauptzyklen der KI-Steuerung
    EconomyState analyzeEconomy() const;
    void planNextBuilding(const EconomyState& eco);
    void dispatchGeologists(unsigned currentGF);
    void optimizeRoadFlags();
    void manageFrontlineCoins();
    void evaluateTacticalAttacks();

    // Entscheidungslogik für den nächsten Bauauftrag
    std::optional<BuildingType> selectNextBuildingType(const EconomyState& eco) const;
    bool hasDiscoveredResourceForMine(BuildingType mineType) const;
    bool needsForwardStorehouse() const;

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
    double evaluateMineSite(MapPoint pos, BuildingType mineType) const;
    double evaluateIndustrySite(MapPoint pos, BuildingType type) const;
    double evaluateCatapultSite(MapPoint pos) const;
    double evaluateStorehouseSite(MapPoint pos) const;
    double evaluateMilitarySite(MapPoint pos, BuildingType type) const;

    // Logistik-, Opportunitäts- und Erkundungshilfen
    double computeRoadConnectionPenalty(MapPoint buildingPos) const;
    double computeFootprintOpportunityPenalty(MapPoint pos, BuildingType type) const;
    bool hasExploredSignWithResource(MapPoint pos, BuildingType desiredMineType, unsigned& outAmount) const;
    bool isFrontlineBuilding(MapPoint pos) const;
    unsigned distanceToNearestStorehouse(MapPoint pos) const;
    double scoreAttackTarget(const nobMilitary* enemyMil) const;
    unsigned countAvailableAttackers(MapPoint dest) const;
    const std::vector<MapPoint>& getOwnedCandidatePoints() const;
    std::vector<const nobMilitary*> findVisibleEnemyMilitaryBuildings() const;
};
