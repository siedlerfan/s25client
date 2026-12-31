// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
 
#include "PointOutput.h"
#include "RttrForeachPt.h"
#include "ai/AIPlayer.h"
#include "ai/SmartFairAI.h"
#include "ai/aijh/AIPlayerJH.h"
#include "buildings/noBuilding.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobBaseWarehouse.h"
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobUsual.h"
#include "factories/AIFactory.h"
#include "factories/BuildingFactory.h"
#include "figures/nofPassiveSoldier.h"
#include "helpers/EnumRange.h"
#include "helpers/containerUtils.h"
#include "network/GameMessage_Chat.h"
#include "notifications/NodeNote.h"
#include "pathfinding/PathConditionHuman.h"
#include "worldFixtures/WorldWithGCExecution.h"
#include "worldFixtures/terrainHelpers.h"
#include "nodeObjs/noEnvObject.h"
#include "nodeObjs/noFlag.h"
#include "nodeObjs/noGranite.h"
#include "nodeObjs/noSign.h"
#include "nodeObjs/noTree.h"
#include "gameTypes/GameTypesOutput.h"
#include "gameTypes/MineResourceBehavior.h"
#include "gameTypes/Resource.h"
#include "gameData/BuildingProperties.h"
#include "gameData/MilitaryConsts.h"
#include "gameData/SettingTypeConv.h"
#include "gameData/WorldDescription.h"
#include "rttr/test/random.hpp"
#include <boost/test/unit_test.hpp>
#include <memory>
#include <set>
#include <unordered_map>
#include <unordered_set>
 
namespace {
// We need border land
using BiggerWorldWithGCExecution = WorldWithGCExecution<1, 24, 22>;
using EmptyWorldFixture1P = WorldFixture<CreateEmptyWorld, 1>;
using EmptyWorldFixture2P = WorldFixture<CreateEmptyWorld, 2>;
 
template<class T_Col>
inline bool containsBldType(const T_Col& collection, BuildingType type)
{
    return helpers::containsIf(collection,
                               [type](const noBaseBuilding* bld) { return bld->getBuildingType() == type; });
}
 
inline bool playerHasBld(const GamePlayer& player, BuildingType type)
{
    const BuildingRegister& blds = player.getBuildingRegister();
    if(containsBldType(blds.getBuildingSites(), type))
        return true;
    if(BuildingProperties::isMilitary(type))
        return containsBldType(blds.getMilitaryBuildings(), type);
    if(BuildingProperties::isWareHouse(type)) // Includes harbors
        return containsBldType(blds.getStorehouses(), type);
    return !blds.getBuildings(type).empty();
}
 
DescIdx<TerrainDesc> getMineableTerrain(const WorldDescription& desc)
{
    const auto terrain = desc.terrain.find([](const TerrainDesc& t) { return t.is(ETerrain::Mineable); });
    BOOST_TEST_REQUIRE(terrain);
    return terrain;
}
 
void makeWorldMineable(GameWorld& world)
{
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
        node.resources = Resource();
    }
    world.initAfterLoad();
}
 
// Mark every node as a usable, owned, reachable build spot so the AI's position search only depends on the
// mine resource behavior under test and not on unrelated terrain/ownership state.
void initAIJhNodes(AIJH::AIPlayerJH& aijh, const GameWorld& world, const unsigned player)
{
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        AIJH::Node& node = aijh.getAINode(pt);
        node.bq = world.getBQ(pt, player);
        node.owned = true;
        node.reachable = true;
        node.farmed = false;
    }
}
 
struct MockAI final : public AIPlayer
{
    MockAI(unsigned char playerId, const GameWorldBase& gwb, const AI::Level level) : AIPlayer(playerId, gwb, level) {}
    // LCOV_EXCL_START
    void runGF(unsigned /*gf*/, bool /*gfisnwf*/) override {}
    void onChatMessage(unsigned /*sendPlayerId*/, ChatDestination, const std::string& /*msg*/) override {}
    // LCOV_EXCL_STOP
};
} // namespace
 
// Note game command execution is emulated to be like the ones send via network:
// Run "Network Frame" then execute GCs from last NWF
// Also use "HARD" AI for faster execution
BOOST_AUTO_TEST_SUITE(AI)
 
BOOST_FIXTURE_TEST_CASE(PlayerHasBld_IsCorrect, EmptyWorldFixture1P)
{
    const GamePlayer& player = world.getPlayer(0);
    BOOST_TEST(playerHasBld(player, BuildingType::Headquarters));
    MapPoint pos = player.getHQPos();
    for(const auto bld : {BuildingType::Woodcutter, BuildingType::Barracks, BuildingType::Storehouse})
    {
        pos = world.makeMapPoint(pos + Position(2, 0));
        BOOST_TEST_INFO(bld);
        BOOST_TEST(!playerHasBld(player, bld));
        BuildingFactory::createBuilding(world, bld, pos, player.getPlayerId(), Nation::Romans);
        BOOST_TEST_INFO(bld);
        BOOST_TEST(playerHasBld(player, bld));
    }
}
 
BOOST_FIXTURE_TEST_CASE(AIChat, EmptyWorldFixture2P)
{
    MockAI ai(1, world, AI::Level::Easy);
    ai.getAIInterface().chat("Hello players!");
    ai.getAIInterface().chat("2nd Message!", ChatDestination::Allies);
    const auto msgs = ai.getAIInterface().fetchChatMessages();
    BOOST_TEST_REQUIRE(msgs.size() == 2u);
    BOOST_TEST(msgs[0]->player == 1u);
    BOOST_TEST(msgs[0]->destination == ChatDestination::All);
    BOOST_TEST(msgs[0]->text == "Hello players!");
    BOOST_TEST(msgs[1]->player == 1u);
    BOOST_TEST(msgs[1]->destination == ChatDestination::Allies);
    BOOST_TEST(msgs[1]->text == "2nd Message!");
    // Messages cleared by first call
    BOOST_TEST(ai.getAIInterface().fetchChatMessages().empty());
    // Can readd
    const auto dest = rttr::test::randomEnum<ChatDestination>();
    ai.getAIInterface().chat("Hello again!", dest);
    // Iterate just like in executeNWF function
    for(auto& msg : ai.getAIInterface().fetchChatMessages())
    {
        BOOST_TEST(msg->player == 1u);
        BOOST_TEST(msg->destination == dest);
        BOOST_TEST(msg->text == "Hello again!");
    }
}
 
BOOST_FIXTURE_TEST_CASE(MineResourceRatingAccountsForS4LikeExhaustion, EmptyWorldFixture1P)
{
    const MapPoint resourcePos = world.makeMapPoint(world.getPlayer(0).getHQPos() + Position(2, 0));
    world.getNodeWriteable(resourcePos).resources = Resource(ResourceType::Coal, 1);
 
    MockAI ai(0, world, AI::Level::Easy);
    const auto ratingWith = [&](const MineResourceBehavior behavior) {
        ggs.setSelection(AddonId::COALMINE_RESOURCE_BEHAVIOR, static_cast<unsigned>(behavior));
        return ai.getAIInterface().getResourceRating(resourcePos, AIResource::Coal);
    };
 
    // A spot with a coal deposit gets the full radius rating for all behaviors that mine the deposit as-is...
    const int defaultRating = ratingWith(MineResourceBehavior::Default);
    BOOST_TEST(defaultRating == static_cast<int>(RES_RADIUS[AIResource::Coal]));
    BOOST_TEST(ratingWith(MineResourceBehavior::Inexhaustible) == defaultRating);
    BOOST_TEST(ratingWith(MineResourceBehavior::WorkEverywhere) == defaultRating);
 
    // ...only S4-like exhaustion lowers the rating because a nearly depleted deposit produces less over its lifetime.
    const int s4LikeRating = ratingWith(MineResourceBehavior::S4LikeExhaustion);
    BOOST_TEST(s4LikeRating > 0);
    BOOST_TEST(s4LikeRating < defaultRating);
}
 
BOOST_FIXTURE_TEST_CASE(MineWorkEverywhereAffectsMatchingResourceOnly, EmptyWorldFixture1P)
{
    // Whole world is mineable terrain but has no mineral deposits at all.
    makeWorldMineable(world);
    ggs.setSelection(AddonId::COALMINE_RESOURCE_BEHAVIOR, static_cast<unsigned>(MineResourceBehavior::WorkEverywhere));
 
    AIJH::AIPlayerJH ai(0, world, AI::Level::Hard);
    initAIJhNodes(ai, world, 0);
 
    // The HQ is the only guaranteed reachable/owned starting spot, so searches are centered on it.
    const MapPoint searchCenter = world.getPlayer(0).getHQPos();
    // The only iron deposit sits well outside the search radius below, so default iron mining has no reachable spot.
    const MapPoint ironPos = world.makeMapPoint(searchCenter + Position(8, 0));
    world.getNodeWriteable(ironPos).resources = Resource(ResourceType::Iron, 4);
 
    // WorkEverywhere coal treats any mineable node as a coal spot, even one that actually holds an iron deposit.
    BOOST_TEST(ai.getAIInterface().getResourceRating(ironPos, AIResource::Coal)
               == static_cast<int>(RES_RADIUS[AIResource::Coal]));
    // So coal finds a spot right around the HQ, while default iron finds none because its only deposit is out of range.
    BOOST_TEST(ai.findBestPosition(searchCenter, AIResource::Coal, BuildingQuality::Mine, 5).isValid());
    BOOST_TEST(!ai.findBestPosition(searchCenter, AIResource::Ironore, BuildingQuality::Mine, 5).isValid());
}
 
BOOST_FIXTURE_TEST_CASE(GraniteMineResourceBehaviorAffectsAIMineSearch, EmptyWorldFixture1P)
{
    // Mineable terrain everywhere but no deposits, so only the granite behavior decides what the AI can place.
    makeWorldMineable(world);
    const MapPoint searchCenter = world.getPlayer(0).getHQPos();
    // The AI rates all nodes once during setup, so each behavior needs an AI of its own.
    const auto findsMineSpotFor = [&](const MineResourceBehavior behavior, const AIResource res) {
        ggs.setSelection(AddonId::GRANITEMINE_RESOURCE_BEHAVIOR, static_cast<unsigned>(behavior));
        AIJH::AIPlayerJH ai(0, world, AI::Level::Hard);
        initAIJhNodes(ai, world, 0);
        return ai.findBestPosition(searchCenter, res, BuildingQuality::Mine, 5).isValid();
    };
 
    // Default: No resources, no spot.
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::Default, AIResource::Granite));
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::Default, AIResource::Coal));
    // Same for S4-like exhaustion
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::S4LikeExhaustion, AIResource::Granite));
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::S4LikeExhaustion, AIResource::Coal));
    // WorkEverywhere lets the AI place a granite mine on any mineable node, but only for granite, not coal.
    BOOST_TEST(findsMineSpotFor(MineResourceBehavior::WorkEverywhere, AIResource::Granite));
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::WorkEverywhere, AIResource::Coal));
    // Inexhaustible does not imply "work everywhere": without an actual deposit there is still no spot.
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::Inexhaustible, AIResource::Granite));
    BOOST_TEST(!findsMineSpotFor(MineResourceBehavior::Inexhaustible, AIResource::Coal));
    // But if we place a granite deposit, the AI can find it
    world.getNodeWriteable(searchCenter).resources = Resource(ResourceType::Granite, 1);
    for(const auto behavior : helpers::EnumRange<MineResourceBehavior>{})
        BOOST_TEST_CONTEXT("Behavior: " << rttr::enumCast(behavior))
        {
            BOOST_TEST(findsMineSpotFor(behavior, AIResource::Granite));
            BOOST_TEST(!findsMineSpotFor(behavior, AIResource::Coal));
        }
}
 
BOOST_FIXTURE_TEST_CASE(KeepBQUpdated, BiggerWorldWithGCExecution)
{
    addStartResources();
    // Place some trees to reduce BQ at some points
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(pt.x % 4 == 0 && pt.y % 2 == 0 && world.getNode(pt).bq == BuildingQuality::Castle
           && world.calcDistance(pt, hqPos) > 6)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    world.initAfterLoad();
 
    auto ai = std::make_unique<AIJH::AIPlayerJH>(curPlayer, world, AI::Level::Hard);
    const AIJH::AIPlayerJH& aijh = static_cast<AIJH::AIPlayerJH&>(*ai);
 
    const auto assertBqEqualOnWholeMap = [this, &aijh](const unsigned lineNr) {
        BOOST_TEST_CONTEXT("Line #" << lineNr)
        RTTR_FOREACH_PT(MapPoint, world.getSize())
        {
            BOOST_TEST_INFO(pt);
            BOOST_TEST(this->world.getBQ(pt, curPlayer) == aijh.getAINode(pt).bq);
        }
    };
    const auto assertBqEqualAround = [this, &aijh](const unsigned lineNr, MapPoint pt, unsigned radius) {
        BOOST_TEST_CONTEXT("Line #" << lineNr)
        world.checkPointsInRadius(
          pt, radius,
          [&](const MapPoint curPt, unsigned) {
              BOOST_TEST_INFO(curPt);
              BOOST_TEST(this->world.getBQ(curPt, curPlayer) == aijh.getAINode(curPt).bq);
              return false;
          },
          true);
    };
 
    // 100GFs for initialization
    for(unsigned gf = 0; gf < 100; ++gf)
    {
        em.executeNextGF();
        ai->runGF(em.getCurrentGF(), true);
    }
    assertBqEqualOnWholeMap(__LINE__);
 
    // Set and destroy flag everywhere possible
    std::vector<MapPoint> possibleFlagNodes;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(world.getBQ(pt, curPlayer) != BuildingQuality::Nothing && !world.isFlagAround(pt))
            possibleFlagNodes.push_back(pt);
    }
    for(const MapPoint flagPos : possibleFlagNodes)
    {
        this->SetFlag(flagPos);
        BOOST_TEST_REQUIRE(world.getSpecObj<noFlag>(flagPos));
        em.executeNextGF();
        ai->runGF(em.getCurrentGF(), true);
        assertBqEqualAround(__LINE__, flagPos, 3);
 
        this->DestroyFlag(flagPos);
        BOOST_TEST_REQUIRE(!world.getSpecObj<noFlag>(flagPos));
        em.executeNextGF();
        ai->runGF(em.getCurrentGF(), true);
        assertBqEqualAround(__LINE__, flagPos, 3);
    }
 
    // Build road
    const MapPoint flagPos = world.makeMapPoint(world.getNeighbour(hqPos, Direction::SouthEast) + Position(4, 0));
    this->BuildRoad(world.getNeighbour(hqPos, Direction::SouthEast), false, std::vector<Direction>(4, Direction::East));
    BOOST_TEST_REQUIRE(world.getSpecObj<noFlag>(flagPos)->getRoute(Direction::West));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), true);
    assertBqEqualAround(__LINE__, flagPos, 6);
 
    // Destroy road and flag
    this->DestroyFlag(flagPos);
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), true);
    assertBqEqualAround(__LINE__, flagPos, 6);
 
    // Build building
    const MapPoint bldPos = world.makeMapPoint(hqPos + Position(5, 0));
    this->SetBuildingSite(bldPos, BuildingType::Barracks);
    BOOST_TEST_REQUIRE(world.getSpecObj<noBuildingSite>(bldPos));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), true);
    assertBqEqualAround(__LINE__, bldPos, 6);
 
    this->BuildRoad(world.getNeighbour(bldPos, Direction::SouthEast), false,
                    std::vector<Direction>(5, Direction::West));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), true);
    RTTR_EXEC_TILL(2000, world.getSpecObj<noBuilding>(bldPos));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), false);
    assertBqEqualOnWholeMap(__LINE__);
 
    // Gain land
    const nobMilitary* bld = world.getSpecObj<nobMilitary>(bldPos);
    for(unsigned i = 0; i < 500; i++)
    {
        em.executeNextGF();
        ai->runGF(em.getCurrentGF(), false);
        if(bld->getNumTroops() > 0u)
            break;
    }
    BOOST_TEST_REQUIRE(bld->getNumTroops() > 0u);
    assertBqEqualOnWholeMap(__LINE__);
 
    // Move the boundary by one node
    std::set<MapPoint, MapPointLess> outerBoundaryNodes;
    std::vector<MapPoint> borderNodes;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(world.isBorderNode(pt, curPlayer + 1))
        {
            borderNodes.push_back(pt);
            world.checkPointsInRadius(
              pt, 1,
              [&outerBoundaryNodes, &world = this->world, curPlayer = this->curPlayer](const MapPoint curPt, unsigned) {
                  if(world.getNode(curPt).owner != curPlayer + 1)
                      outerBoundaryNodes.insert(curPt);
                  return false;
              },
              false);
        }
    }
    // Once to outside
    for(const MapPoint pt : outerBoundaryNodes)
        world.setOwner(pt, curPlayer + 1);
    world.recalcBorderStones(Position(0, 0), Extent(world.getSize()));
    for(const MapPoint pt : outerBoundaryNodes)
        world.getNotifications().publish(NodeNote(NodeNote::Owner, pt));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), false);
    assertBqEqualOnWholeMap(__LINE__);
 
    // And back
    for(const MapPoint pt : outerBoundaryNodes)
        world.setOwner(pt, 0);
    world.recalcBorderStones(Position(0, 0), Extent(world.getSize()));
    for(const MapPoint pt : outerBoundaryNodes)
        world.getNotifications().publish(NodeNote(NodeNote::Owner, pt));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), false);
    assertBqEqualOnWholeMap(__LINE__);
 
    // And once to inside
    for(const MapPoint pt : borderNodes)
        world.setOwner(pt, 0);
    world.recalcBorderStones(Position(0, 0), Extent(world.getSize()));
    for(const MapPoint pt : borderNodes)
        world.getNotifications().publish(NodeNote(NodeNote::Owner, pt));
    em.executeNextGF();
    ai->runGF(em.getCurrentGF(), false);
    assertBqEqualOnWholeMap(__LINE__);
}
 
BOOST_FIXTURE_TEST_CASE(BuildWoodIndustry, WorldWithGCExecution<1>)
{
    // Place a few trees
    for(const MapPoint& pt : world.getPointsInRadius(hqPos + MapPoint(4, 0), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    world.initAfterLoad();
 
    const GamePlayer& player = world.getPlayer(curPlayer);
    auto ai = std::make_unique<AIJH::AIPlayerJH>(curPlayer, world, AI::Level::Hard);
    // Build a woodcutter, sawmill and forester at some point
    for(unsigned gf = 0; gf < 2000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
        {
            gc->execute(world, curPlayer);
        }
        if(playerHasBld(player, BuildingType::Sawmill) && playerHasBld(player, BuildingType::Woodcutter)
           && playerHasBld(player, BuildingType::Forester))
            break;
    }
    BOOST_TEST(playerHasBld(player, BuildingType::Sawmill));
    BOOST_TEST(playerHasBld(player, BuildingType::Woodcutter));
    BOOST_TEST(playerHasBld(player, BuildingType::Forester));
}
 
namespace {
void forceExpansion(const GamePlayer& player, GameWorld& world)
{
    // No space for saw mill due to altitude diff of 3 in range 2 -> Huts only
    for(unsigned y = 0; y < world.getHeight(); y += 2)
    {
        for(unsigned x = 0; x < world.getWidth(); x += 2)
            world.changeAltitude(MapPoint(x, y), 13);
    }
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        BOOST_TEST_REQUIRE(world.getBQ(pt, player.getPlayerId()) <= BuildingQuality::Hut);
    }
}
 
void runUntilMilitaryBuildingSiteFound(TestEventManager& em, unsigned curPlayer, GameWorld& world,
                                       const std::list<noBuildingSite*>& bldSites)
{
    auto ai = std::make_unique<AIJH::AIPlayerJH>(curPlayer, world, AI::Level::Hard);
    for(unsigned gf = 0; gf < 2000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
        {
            gc->execute(world, curPlayer);
        }
        if(containsBldType(bldSites, BuildingType::Barracks) || containsBldType(bldSites, BuildingType::Guardhouse))
            break;
    }
}
} // namespace
 
BOOST_FIXTURE_TEST_CASE(ExpandWhenNoSpace, BiggerWorldWithGCExecution)
{
    const auto& player = world.getPlayer(curPlayer);
    const auto& bldSites = player.getBuildingRegister().getBuildingSites();
 
    forceExpansion(player, world);
    runUntilMilitaryBuildingSiteFound(em, curPlayer, world, bldSites);
 
    BOOST_TEST_REQUIRE(
      (containsBldType(bldSites, BuildingType::Barracks) || containsBldType(bldSites, BuildingType::Guardhouse)));
}
 
BOOST_FIXTURE_TEST_CASE(DoNotBuildMilitaryBuildingsWithinComputerBarrier, BiggerWorldWithGCExecution)
{
    const auto& player = world.getPlayer(curPlayer);
    const auto& bldSites = player.getBuildingRegister().getBuildingSites();
 
    const auto& barrierPt = player.getHQPos();
    constexpr auto radius = HQ_RADIUS;
 
    world.setComputerBarrier(barrierPt, radius);
    forceExpansion(player, world);
    runUntilMilitaryBuildingSiteFound(em, curPlayer, world, bldSites);
 
    BOOST_TEST_REQUIRE(
      !(containsBldType(bldSites, BuildingType::Barracks) || containsBldType(bldSites, BuildingType::Guardhouse)));
}
 
BOOST_FIXTURE_TEST_CASE(DoBuildMilitaryBuildingsOutsideComputerBarrier, BiggerWorldWithGCExecution)
{
    const auto& player = world.getPlayer(curPlayer);
    const auto& bldSites = player.getBuildingRegister().getBuildingSites();
 
    auto barrierPt = player.getHQPos();
    // move barrier 2 tiles west of HQ, now military buildings should be buildable to the east
    barrierPt.x -= 2;
    constexpr auto radius = HQ_RADIUS;
 
    world.setComputerBarrier(barrierPt, radius);
    forceExpansion(player, world);
    runUntilMilitaryBuildingSiteFound(em, curPlayer, world, bldSites);
 
    BOOST_TEST_REQUIRE(
      (containsBldType(bldSites, BuildingType::Barracks) || containsBldType(bldSites, BuildingType::Guardhouse)));
 
    for(noBuildingSite* bldSite : bldSites)
        BOOST_TEST_REQUIRE(!world.checkPointsInRadius(
          barrierPt, radius,
          [bldSite](const MapPoint& pt, unsigned) {
              const auto type = bldSite->getBuildingType();
              return (type == BuildingType::Barracks || type == BuildingType::Guardhouse) && pt == bldSite->getPos();
          },
          true));
}

namespace {
using SmartFairWorldFixture = WorldWithGCExecution<1, 32, 32>;

void setupBasicSmartFairEconomyWorld(GameWorld& world, MapPoint hqPos, unsigned stonesCount)
{
    // Place trees and granite outside immediate HQ radius-2 so woodcutters, quarries, and Castle spots all fit
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(6, -4)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, -4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 24;
    inv[GoodType::Stones] = stonesCount;
    inv[GoodType::Gold] = 4;
    inv[GoodType::Coal] = 8;
    hq->addToInventory(inv, true);
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SmartFairAI_BuildsTrainingFortressInSameTurnAsMint, SmartFairWorldFixture)
{
    setupBasicSmartFairEconomyWorld(world, hqPos, 16u);
    const GamePlayer& player = world.getPlayer(curPlayer);
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool mintBuilt = false;
    bool fortressPresentOnMintTurn = false;

    for(unsigned gf = 0; gf < 2500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        const bool hadMintBefore = playerHasBld(player, BuildingType::Mint);
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const bool hasMintNow = playerHasBld(player, BuildingType::Mint);
        const bool hasFortressNow = playerHasBld(player, BuildingType::Fortress);
        if(!hadMintBefore && hasMintNow)
        {
            mintBuilt = true;
            fortressPresentOnMintTurn = hasFortressNow;
            break;
        }
    }

    BOOST_TEST(mintBuilt);
    BOOST_TEST(fortressPresentOnMintTurn);
    BOOST_TEST(playerHasBld(player, BuildingType::Fortress));
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_BuildsTrainingFortressWithMintEvenWithLowStones, SmartFairWorldFixture)
{
    // Start with only 3 stones (below the old 6-stone threshold)
    setupBasicSmartFairEconomyWorld(world, hqPos, 3u);
    const GamePlayer& player = world.getPlayer(curPlayer);
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool mintBuilt = false;
    bool fortressPresentOnMintTurn = false;

    for(unsigned gf = 0; gf < 2500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        const bool hadMintBefore = playerHasBld(player, BuildingType::Mint);
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const bool hasMintNow = playerHasBld(player, BuildingType::Mint);
        const bool hasFortressNow = playerHasBld(player, BuildingType::Fortress);
        if(!hadMintBefore && hasMintNow)
        {
            mintBuilt = true;
            fortressPresentOnMintTurn = hasFortressNow;
            break;
        }
    }

    BOOST_TEST(mintBuilt);
    BOOST_TEST(fortressPresentOnMintTurn);
    BOOST_TEST(playerHasBld(player, BuildingType::Fortress));
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_RebuildsDestroyedTrainingFortressWhileMintExists, SmartFairWorldFixture)
{
    setupBasicSmartFairEconomyWorld(world, hqPos, 16u);
    const GamePlayer& player = world.getPlayer(curPlayer);
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    // Wait until both Mint and Fortress exist
    for(unsigned gf = 0; gf < 2500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);
        if(playerHasBld(player, BuildingType::Mint) && playerHasBld(player, BuildingType::Fortress))
            break;
    }
    BOOST_TEST_REQUIRE(playerHasBld(player, BuildingType::Mint));
    BOOST_TEST_REQUIRE(playerHasBld(player, BuildingType::Fortress));

    // Destroy all fortresses/fortress sites while Mint remains
    std::vector<MapPoint> fortPositions;
    for(const noBuildingSite* site : player.getBuildingRegister().getBuildingSites())
    {
        if(site && site->getBuildingType() == BuildingType::Fortress)
            fortPositions.push_back(site->getPos());
    }
    for(const nobMilitary* mil : player.getBuildingRegister().getMilitaryBuildings())
    {
        if(mil && mil->getBuildingType() == BuildingType::Fortress)
            fortPositions.push_back(mil->getPos());
    }
    for(const MapPoint pos : fortPositions)
        this->DestroyBuilding(pos);
    BOOST_TEST_REQUIRE(!playerHasBld(player, BuildingType::Fortress));

    // SmartFairAI must promptly place a replacement training fortress
    for(unsigned gf = 0; gf < 600;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);
        if(playerHasBld(player, BuildingType::Fortress))
            break;
    }
    BOOST_TEST(playerHasBld(player, BuildingType::Fortress));
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_BuildsTrainingFortressInSameTurnAsMintAfterGoldDiscovery, SmartFairWorldFixture)
{
    // Place trees, granite, and a mineable mountain patch with discovered gold and coal signs (0 starting gold)
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(6, 4)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, 4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint mountainCenter = world.makeMapPoint(hqPos + Position(0, -7));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(mountainCenter, 3))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }
    const MapPoint goldPos = mountainCenter;
    const MapPoint coalPos = world.makeMapPoint(mountainCenter + Position(2, 0));
    world.getNodeWriteable(goldPos).resources = Resource(ResourceType::Gold, 7);
    world.getNodeWriteable(coalPos).resources = Resource(ResourceType::Coal, 7);
    world.setNO(goldPos, new noSign(goldPos, Resource(ResourceType::Gold, 7)));
    world.setNO(coalPos, new noSign(coalPos, Resource(ResourceType::Coal, 7)));
    world.initAfterLoad();
    BOOST_TEST_REQUIRE(world.getBQ(goldPos, curPlayer) == BuildingQuality::Mine);
    BOOST_TEST_REQUIRE(world.getBQ(coalPos, curPlayer) == BuildingQuality::Mine);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 28;
    inv[GoodType::Stones] = 16;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::Coal] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool mintPlaced = false;
    bool fortressPresentOnMintTurn = false;
    bool bothFinished = false;

    for(unsigned gf = 0; gf < 12000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        const bool hadMintBefore = playerHasBld(player, BuildingType::Mint);
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const bool hasMintNow = playerHasBld(player, BuildingType::Mint);
        const bool hasFortressNow = playerHasBld(player, BuildingType::Fortress);
        if(!hadMintBefore && hasMintNow)
        {
            mintPlaced = true;
            fortressPresentOnMintTurn = hasFortressNow;
        }

        const bool finishedMint = !player.getBuildingRegister().getBuildings(BuildingType::Mint).empty();
        bool finishedFortWithCoins = false;
        for(const nobMilitary* mil : player.getBuildingRegister().getMilitaryBuildings())
        {
            if(mil && mil->getBuildingType() == BuildingType::Fortress && !mil->isGoldDisabled())
            {
                finishedFortWithCoins = true;
                break;
            }
        }
        if(finishedMint && finishedFortWithCoins)
        {
            bothFinished = true;
            break;
        }
    }

    BOOST_TEST(mintPlaced);
    BOOST_TEST(fortressPresentOnMintTurn);
    BOOST_TEST(bothFinished);
}

using SmartFairFoodWorldFixture = WorldWithGCExecution<1, 48, 48>;

BOOST_FIXTURE_TEST_CASE(SmartFairAI_BuildsFoodChainsInFiveStepsWithTightTrioClusters, SmartFairFoodWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(7, -5)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-7, -5)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 70;
    inv[GoodType::Stones] = 60;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::Coal] = 8;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    auto countFinished = [&](BuildingType bt) { return static_cast<unsigned>(blds.getBuildings(bt).size()); };
    auto countTotal = [&](BuildingType bt) {
        unsigned total = countFinished(bt);
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == bt)
                ++total;
        }
        return total;
    };
    auto collectPositions = [&](BuildingType bt) {
        std::vector<MapPoint> pts;
        for(const nobUsual* bld : blds.getBuildings(bt))
        {
            if(bld)
                pts.push_back(bld->getPos());
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == bt)
                pts.push_back(site->getPos());
        }
        return pts;
    };

    bool sawMill1BeforeFarm1Done = false;
    bool sawMill2BeforeFarm2Done = false;
    bool sawPig1BeforeFarm3Done = false;
    bool sawPig2BeforeFarm4Done = false;
    bool reachedStep5 = false;

    for(unsigned gf = 0; gf < 18000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const unsigned finFarms = countFinished(BuildingType::Farm);
        const unsigned totFarms = countTotal(BuildingType::Farm);
        const unsigned totMills = countTotal(BuildingType::Mill);
        const unsigned totBakeries = countTotal(BuildingType::Bakery);
        const unsigned totWells = countTotal(BuildingType::Well);
        const unsigned totPigs = countTotal(BuildingType::PigFarm);
        const unsigned totSlaughters = countTotal(BuildingType::Slaughterhouse);

        const bool trio2Placed = (totMills >= 2u && totBakeries >= 2u && totWells >= 2u);
        const bool trio3Placed = (trio2Placed && totPigs >= 1u && totSlaughters >= 1u && totWells >= 3u);
        const bool trio4Placed = (trio3Placed && totPigs >= 2u && totSlaughters >= 2u && totWells >= 4u);

        if(totMills >= 1u && finFarms < 1u)
            sawMill1BeforeFarm1Done = true;
        if(totMills >= 2u && finFarms < 2u)
            sawMill2BeforeFarm2Done = true;
        if(totPigs >= 1u && finFarms < 3u)
            sawPig1BeforeFarm3Done = true;
        if(totPigs >= 2u && finFarms < 4u)
            sawPig2BeforeFarm4Done = true;

        if(totFarms >= 5u && trio4Placed)
        {
            reachedStep5 = true;
            break;
        }
    }

    BOOST_TEST(!sawMill1BeforeFarm1Done);
    BOOST_TEST(!sawMill2BeforeFarm2Done);
    BOOST_TEST(!sawPig1BeforeFarm3Done);
    BOOST_TEST(!sawPig2BeforeFarm4Done);
    BOOST_TEST_REQUIRE(reachedStep5);

    const std::vector<MapPoint> mills = collectPositions(BuildingType::Mill);
    const std::vector<MapPoint> bakeries = collectPositions(BuildingType::Bakery);
    const std::vector<MapPoint> wells = collectPositions(BuildingType::Well);
    const std::vector<MapPoint> pigFarms = collectPositions(BuildingType::PigFarm);
    const std::vector<MapPoint> slaughters = collectPositions(BuildingType::Slaughterhouse);

    BOOST_TEST_REQUIRE(mills.size() >= 2u);
    BOOST_TEST_REQUIRE(bakeries.size() >= 2u);
    BOOST_TEST_REQUIRE(pigFarms.size() >= 2u);
    BOOST_TEST_REQUIRE(slaughters.size() >= 2u);
    BOOST_TEST_REQUIRE(wells.size() >= 4u);

    auto minDistTo = [&](MapPoint pt, const std::vector<MapPoint>& list) {
        unsigned best = std::numeric_limits<unsigned>::max();
        for(const MapPoint other : list)
            best = std::min(best, world.calcDistance(pt, other));
        return best;
    };

    for(const MapPoint bakery : bakeries)
    {
        BOOST_TEST(minDistTo(bakery, mills) <= 6u);
        BOOST_TEST(minDistTo(bakery, wells) <= 6u);
    }

    for(const MapPoint slaughter : slaughters)
    {
        unsigned bestPigDist = std::numeric_limits<unsigned>::max();
        MapPoint bestPig = MapPoint::invalid();
        for(const MapPoint pig : pigFarms)
        {
            const unsigned d = world.calcDistance(slaughter, pig);
            if(d < bestPigDist)
            {
                bestPigDist = d;
                bestPig = pig;
            }
        }
        BOOST_TEST(bestPigDist <= 6u);
        BOOST_TEST_REQUIRE(bestPig.isValid());
        BOOST_TEST(minDistTo(bestPig, wells) <= 6u);
    }
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_RecognizesEnvironmentTilesAsFarmableMeadow, SmartFairWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(6, -4)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, -4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    // Fill remaining empty meadow tiles around HQ with non-blocking decorative environment objects
    for(const MapPoint& pt : world.getPointsInRadius(hqPos, 11))
    {
        if(pt != hqPos && !world.getNode(pt).obj)
            world.setNO(pt, new noEnvObject(pt, 500));
    }
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 28;
    inv[GoodType::Stones] = 16;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::Coal] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool farmPlaced = false;
    for(unsigned gf = 0; gf < 3000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        if(playerHasBld(player, BuildingType::Farm))
        {
            farmPlaced = true;
            break;
        }
    }

    BOOST_TEST(farmPlaced);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_ClearsTreesOnMountainsWithExtraClearingWoodcutters, SmartFairWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(8, 5)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, 4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }

    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint mountainCenter = world.makeMapPoint(hqPos + Position(-6, -5));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(mountainCenter, 2))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }

    std::vector<MapPoint> forestedMountainTiles;
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(mountainCenter, 1))
    {
        if(!world.getNode(pt).obj)
        {
            world.setNO(pt, new noTree(pt, 0, 3));
            forestedMountainTiles.push_back(pt);
        }
    }
    world.initAfterLoad();
    BOOST_TEST_REQUIRE(!forestedMountainTiles.empty());
    BOOST_TEST_REQUIRE(world.getBQ(mountainCenter, curPlayer) == BuildingQuality::Nothing);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 40;
    inv[GoodType::Stones] = 24;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::Coal] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    unsigned maxWoodcutters = 0u;
    unsigned treesCleared = 0u;
    bool exposedMineSpot = false;

    for(unsigned gf = 0; gf < 8000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        unsigned curWoodcutters = static_cast<unsigned>(blds.getBuildings(BuildingType::Woodcutter).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Woodcutter)
                ++curWoodcutters;
        }
        maxWoodcutters = std::max(maxWoodcutters, curWoodcutters);

        unsigned curCleared = 0u;
        for(const MapPoint pt : forestedMountainTiles)
        {
            const noBase* obj = world.getNode(pt).obj;
            if(!obj || obj->getType() != NodalObjectType::Tree)
            {
                ++curCleared;
                if(world.getBQ(pt, curPlayer) == BuildingQuality::Mine)
                    exposedMineSpot = true;
            }
        }
        treesCleared = std::max(treesCleared, curCleared);

        if(exposedMineSpot && treesCleared > 0u && maxWoodcutters >= 3u)
            break;
    }

    BOOST_TEST(maxWoodcutters >= 3u);
    BOOST_TEST(treesCleared > 0u);
    BOOST_TEST(exposedMineSpot);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_NoGuardhouseBuildDemolishLoop, SmartFairFoodWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(7, -5)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-7, -5)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 80;
    inv[GoodType::Stones] = 80;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::Coal] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    const unsigned width = world.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    std::unordered_map<unsigned, unsigned> activeGuardhouseOccupiedGF;
    std::unordered_map<unsigned, unsigned> guardhouseFirstSeenGF;
    std::unordered_map<unsigned, MapPoint> trackedGuardhousePos;
    std::vector<std::pair<MapPoint, unsigned>> demolishedGuardhouses;
    bool demolishedTooSoon = false;
    bool rebuiltNearDemolished = false;
    unsigned maxMilitary = 0u;

    for(unsigned gf = 0; gf < 12000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        maxMilitary = std::max(maxMilitary, static_cast<unsigned>(blds.getMilitaryBuildings().size()));

        std::unordered_set<unsigned> liveGuardhouses;
        for(const nobMilitary* mil : blds.getMilitaryBuildings())
        {
            if(!mil || mil->getBuildingType() != BuildingType::Guardhouse)
                continue;
            const MapPoint pos = mil->getPos();
            const unsigned key = encode(pos);
            liveGuardhouses.insert(key);
            const unsigned firstSeenGF = guardhouseFirstSeenGF.emplace(key, gf).first->second;
            if(!mil->isNewBuilt())
            {
                activeGuardhouseOccupiedGF.emplace(key, gf);
                trackedGuardhousePos.emplace(key, pos);
            }
            for(const auto& [dPos, dGF] : demolishedGuardhouses)
            {
                if(firstSeenGF > dGF && world.calcDistance(pos, dPos) <= 10u)
                    rebuiltNearDemolished = true;
            }
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(!site || site->getBuildingType() != BuildingType::Guardhouse)
                continue;
            const MapPoint pos = site->getPos();
            const unsigned key = encode(pos);
            const unsigned firstSeenGF = guardhouseFirstSeenGF.emplace(key, gf).first->second;
            for(const auto& [dPos, dGF] : demolishedGuardhouses)
            {
                if(firstSeenGF > dGF && world.calcDistance(pos, dPos) <= 10u)
                    rebuiltNearDemolished = true;
            }
        }

        for(auto it = trackedGuardhousePos.begin(); it != trackedGuardhousePos.end();)
        {
            if(liveGuardhouses.find(it->first) == liveGuardhouses.end())
            {
                const auto occIt = activeGuardhouseOccupiedGF.find(it->first);
                if(occIt != activeGuardhouseOccupiedGF.end() && (gf - occIt->second) < 500u)
                    demolishedTooSoon = true;
                demolishedGuardhouses.emplace_back(it->second, gf);
                activeGuardhouseOccupiedGF.erase(it->first);
                it = trackedGuardhousePos.erase(it);
            } else
            {
                ++it;
            }
        }
    }

    BOOST_TEST(maxMilitary >= 4u);
    BOOST_TEST(!demolishedTooSoon);
    BOOST_TEST(!rebuiltNearDemolished);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_ScalesQuarriesRapidlyWhenGraniteAbundant, SmartFairWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(6, -4)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(hqPos + Position(-6, -4)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(hqPos + Position(-6, 5)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 40;
    inv[GoodType::Stones] = 16;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::Coal] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    unsigned maxQuarries = 0u;
    for(unsigned gf = 0; gf < 2500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        unsigned curQuarries = static_cast<unsigned>(blds.getBuildings(BuildingType::Quarry).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Quarry)
                ++curQuarries;
        }
        maxQuarries = std::max(maxQuarries, curQuarries);
        if(maxQuarries >= 3u)
            break;
    }

    BOOST_TEST(maxQuarries >= 3u);
}

using SmartFairLargeWorldFixture = WorldWithGCExecution<1, 64, 64>;

namespace {
nobMilitary* createOccupiedMilitary(GameWorld& world, unsigned char playerId, BuildingType bt, MapPoint pos,
                                    unsigned rank)
{
    auto* mil = static_cast<nobMilitary*>(
      BuildingFactory::createBuilding(world, bt, pos, playerId, Nation::Romans));
    const Job job = (rank == 4u) ? Job::General : Job::Private;
    auto& soldier = world.addFigure(pos, std::make_unique<nofPassiveSoldier>(pos, playerId, mil, mil, rank));
    mil->gotWorker(job, soldier);
    soldier.walkToGoal();
    return mil;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SmartFairAI_CouplesSmelterAndArmoryWithFirstIronMine, SmartFairFoodWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(7, 5)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-7, 5)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint mountainCenter = world.makeMapPoint(hqPos + Position(0, -8));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(mountainCenter, 4))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }
    const auto addOreSign = [&](Position offset, ResourceType rt) {
        const MapPoint p = world.makeMapPoint(mountainCenter + offset);
        world.getNodeWriteable(p).resources = Resource(rt, 7);
        world.setNO(p, new noSign(p, Resource(rt, 7)));
    };
    addOreSign(Position(-3, 0), ResourceType::Gold);
    addOreSign(Position(0, 0), ResourceType::Coal);
    addOreSign(Position(3, 0), ResourceType::Iron);
    addOreSign(Position(0, -2), ResourceType::Coal);
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 60;
    inv[GoodType::Stones] = 40;
    inv[GoodType::Coal] = 8;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    auto countTotal = [&](BuildingType bt) {
        unsigned total = static_cast<unsigned>(blds.getBuildings(bt).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == bt)
                ++total;
        }
        return total;
    };

    std::optional<unsigned> ironMineGF;
    std::optional<unsigned> smelterGF;
    std::optional<unsigned> armoryGF;
    unsigned oreMinesAtChainComplete = 0u;

    for(unsigned gf = 0; gf < 15000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        if(!ironMineGF.has_value() && countTotal(BuildingType::IronMine) >= 1u)
            ironMineGF = gf;
        if(!smelterGF.has_value() && countTotal(BuildingType::Ironsmelter) >= 1u)
            smelterGF = gf;
        if(!armoryGF.has_value() && countTotal(BuildingType::Armory) >= 1u)
            armoryGF = gf;

        if(ironMineGF.has_value() && smelterGF.has_value() && armoryGF.has_value())
        {
            oreMinesAtChainComplete = countTotal(BuildingType::GoldMine) + countTotal(BuildingType::CoalMine)
                                      + countTotal(BuildingType::IronMine);
            break;
        }
    }

    BOOST_TEST_REQUIRE(ironMineGF.has_value());
    BOOST_TEST_REQUIRE(smelterGF.has_value());
    BOOST_TEST_REQUIRE(armoryGF.has_value());
    BOOST_TEST(*smelterGF <= *ironMineGF + 150u);
    BOOST_TEST(*armoryGF <= *ironMineGF + 150u);
    BOOST_TEST(oreMinesAtChainComplete <= 6u);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_WeaponFocusActivatesWithBacklandPrivateAndScalesPastSixMines,
                        SmartFairLargeWorldFixture)
{
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint mountainCenter = world.makeMapPoint(hqPos + Position(0, -10));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(mountainCenter, 6))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }
    std::vector<MapPoint> signPts;
    const auto addOreSign = [&](Position offset, ResourceType rt) {
        const MapPoint p = world.makeMapPoint(mountainCenter + offset);
        world.getNodeWriteable(p).resources = Resource(rt, 7);
        world.setNO(p, new noSign(p, Resource(rt, 7)));
        signPts.push_back(p);
    };
    addOreSign(Position(-4, -2), ResourceType::Gold);
    addOreSign(Position(-2, -2), ResourceType::Gold);
    addOreSign(Position(0, -2), ResourceType::Iron);
    addOreSign(Position(2, -2), ResourceType::Iron);
    addOreSign(Position(4, -2), ResourceType::Iron);
    addOreSign(Position(-4, 0), ResourceType::Coal);
    addOreSign(Position(-2, 0), ResourceType::Coal);
    addOreSign(Position(0, 0), ResourceType::Coal);
    addOreSign(Position(2, 0), ResourceType::Coal);
    addOreSign(Position(4, 0), ResourceType::Coal);
    addOreSign(Position(-3, 2), ResourceType::Iron);
    addOreSign(Position(0, 2), ResourceType::Coal);
    addOreSign(Position(3, 2), ResourceType::Coal);

    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(0, 17)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(8, 6)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    // Real occupied military territory covering the entire mountain and southern economy zone
    createOccupiedMilitary(world, curPlayer, BuildingType::Fortress, world.makeMapPoint(hqPos + Position(-9, -10)),
                           4u);
    createOccupiedMilitary(world, curPlayer, BuildingType::Fortress, world.makeMapPoint(hqPos + Position(9, -10)), 4u);
    createOccupiedMilitary(world, curPlayer, BuildingType::Fortress, world.makeMapPoint(hqPos + Position(0, 10)), 4u);
    // Peaceful backland Barracks holding 1 Private (previously prevented totalNonGenerals == 0 forever)
    createOccupiedMilitary(world, curPlayer, BuildingType::Barracks, world.makeMapPoint(hqPos + Position(8, 0)), 0u);

    // Pre-build basic economy and 3 complete bread chains inside real owned territory
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(-2, 14)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(2, 14)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(hqPos + Position(0, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(6, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-6, 1)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-8, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-6, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-4, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-6, 13)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-6, 9)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-4, 9)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-2, 7)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(6, 13)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(6, 9)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(4, 9)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(2, 7)), curPlayer,
                                    Nation::Romans);

    world.initAfterLoad();

    unsigned mineableSignCount = 0u;
    for(const MapPoint pt : signPts)
    {
        if(world.getBQ(pt, curPlayer) == BuildingQuality::Mine)
            ++mineableSignCount;
    }
    BOOST_TEST_REQUIRE(mineableSignCount >= 8u);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 120;
    inv[GoodType::Stones] = 120;
    inv[GoodType::Fish] = 30;
    inv[GoodType::Bread] = 30;
    inv[GoodType::Meat] = 30;
    inv[GoodType::Coal] = 20;
    inv[GoodType::IronOre] = 20;
    inv[GoodType::Coins] = 8;
    inv[GoodType::Sword] = 0;
    inv[GoodType::ShieldRomans] = 0;
    inv[GoodType::Beer] = 0;
    inv[Job::Private] = 4;
    inv[Job::General] = 25;
    inv[Job::Builder] = 12;
    inv[Job::Miner] = 14;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    auto countTotal = [&](BuildingType bt) {
        unsigned total = static_cast<unsigned>(blds.getBuildings(bt).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == bt)
                ++total;
        }
        return total;
    };

    unsigned maxOreMines = 0u;
    unsigned maxIronMines = 0u;
    unsigned maxSmelters = 0u;
    unsigned maxArmories = 0u;

    for(unsigned gf = 0; gf < 16000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const unsigned ironCount = countTotal(BuildingType::IronMine);
        const unsigned oreCount = countTotal(BuildingType::GoldMine) + countTotal(BuildingType::CoalMine) + ironCount;
        const unsigned smelterCount = countTotal(BuildingType::Ironsmelter);
        const unsigned armoryCount = countTotal(BuildingType::Armory);
        maxOreMines = std::max(maxOreMines, oreCount);
        maxIronMines = std::max(maxIronMines, ironCount);
        maxSmelters = std::max(maxSmelters, smelterCount);
        maxArmories = std::max(maxArmories, armoryCount);

        if(maxOreMines >= 7u && maxIronMines >= 2u && maxSmelters >= 2u && maxArmories >= 2u)
            break;
    }

    BOOST_TEST(maxOreMines >= 7u);
    BOOST_TEST(maxIronMines >= 2u);
    BOOST_TEST(maxSmelters >= 2u);
    BOOST_TEST(maxArmories >= 2u);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_ReconnectsDisconnectedStorehousesViaDetour, SmartFairLargeWorldFixture)
{
    const DescIdx<TerrainDesc> waterTerrain = getWaterTerrain(world.getDescription());
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        world.setOwner(pt, curPlayer + 1);
        MapNode& node = world.getNodeWriteable(pt);
        std::fill(node.boundary_stones.begin(), node.boundary_stones.end(), 0);
    }

    // Horizontal water barrier between HQ and Storehouse #2 forcing a detour > 45 tiles around either end
    for(int dx = -24; dx <= 24; ++dx)
    {
        for(int dy = -6; dy <= -5; ++dy)
        {
            const MapPoint wPt = world.makeMapPoint(hqPos + Position(dx, dy));
            MapNode& node = world.getNodeWriteable(wPt);
            node.t1 = node.t2 = waterTerrain;
        }
    }

    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(4, -14)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }

    const MapPoint wh2Pos = world.makeMapPoint(hqPos + Position(0, -10));
    auto* wh2 = static_cast<nobBaseWarehouse*>(
      BuildingFactory::createBuilding(world, BuildingType::Storehouse, wh2Pos, curPlayer, Nation::Romans));
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(hqPos + Position(4, 2)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(wh2Pos + Position(3, -2)),
                                    curPlayer, Nation::Romans);
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    BOOST_TEST_REQUIRE(wh2 != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 40;
    inv[GoodType::Stones] = 40;
    hq->addToInventory(inv, true);

    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);
    bool reconnected = false;
    for(unsigned gf = 0; gf < 1500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        if(hq->getFlag() && wh2->getFlag() && ai->getAIInterface().findPathOnRoads(*hq->getFlag(), *wh2->getFlag()))
        {
            reconnected = true;
            break;
        }
    }

    BOOST_TEST(reconnected);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_RebuildsWoodcutterInHQHalfWhenCutOffFromWoodcutters, SmartFairLargeWorldFixture)
{
    const DescIdx<TerrainDesc> waterTerrain = getWaterTerrain(world.getDescription());
    const unsigned barrierX = static_cast<unsigned>(hqPos.x) + 10u;

    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        world.setOwner(pt, curPlayer + 1);
        MapNode& node = world.getNodeWriteable(pt);
        std::fill(node.boundary_stones.begin(), node.boundary_stones.end(), 0);
        if(pt.x >= barrierX && pt.x < barrierX + 3u)
            node.t1 = node.t2 = waterTerrain;
    }

    // Trees on HQ half and on the cut-off island
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, 4)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    const MapPoint islandCenter =
      world.makeMapPoint(Position(static_cast<int>(barrierX + 10u), static_cast<int>(hqPos.y)));
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(islandCenter + Position(5, 0)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }

    // HQ half has a Sawmill, while all 3 existing Woodcutters sit on the unreachable water-separated island
    auto* sm = static_cast<nobUsual*>(BuildingFactory::createBuilding(
      world, BuildingType::Sawmill, world.makeMapPoint(hqPos + Position(3, 2)), curPlayer, Nation::Romans));
    BuildingFactory::createBuilding(world, BuildingType::Storehouse, islandCenter, curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter,
                                    world.makeMapPoint(islandCenter + Position(3, -3)), curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter,
                                    world.makeMapPoint(islandCenter + Position(3, 3)), curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter,
                                    world.makeMapPoint(islandCenter + Position(7, 3)), curPlayer, Nation::Romans);
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    BOOST_TEST_REQUIRE(sm != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 30;
    inv[GoodType::Stones] = 30;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool builtHqHalfWoodcutter = false;
    for(unsigned gf = 0; gf < 1200;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        for(const nobUsual* wc : blds.getBuildings(BuildingType::Woodcutter))
        {
            if(wc && wc->getPos().x < barrierX)
            {
                builtHqHalfWoodcutter = true;
                break;
            }
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Woodcutter && site->getPos().x < barrierX)
            {
                builtHqHalfWoodcutter = true;
                break;
            }
        }
        if(builtHqHalfWoodcutter)
            break;
    }

    BOOST_TEST(builtHqHalfWoodcutter);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_BuildsPermanentSpacedWatchtowers, SmartFairLargeWorldFixture)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, 8)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-8, -7)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }

    // 6 real occupied Barracks forming a large, continuous territory requiring spaced Watchtowers
    for(const Position offset : {Position(12, 0), Position(0, -12), Position(-12, 0), Position(0, 12),
                                 Position(22, 0), Position(0, -22)})
    {
        createOccupiedMilitary(world, curPlayer, BuildingType::Barracks, world.makeMapPoint(hqPos + offset), 0u);
    }

    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(-4, 5)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(-8, 5)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(hqPos + Position(-2, 2)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(-6, -5)),
                                    curPlayer, Nation::Romans);

    // 4 complete food chains placed cleanly inside real owned HQ + (-12,0) + (0,12) territory
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-15, 0)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-16, 4)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-13, 4)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-10, 4)), curPlayer,
                                    Nation::Romans);

    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-15, -5)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-11, -3)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-13, -7)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-9, -3)), curPlayer,
                                    Nation::Romans);

    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(0, 16)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::PigFarm, world.makeMapPoint(hqPos + Position(-4, 15)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Slaughterhouse, world.makeMapPoint(hqPos + Position(-4, 12)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-3, 17)), curPlayer,
                                    Nation::Romans);

    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(5, 14)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::PigFarm, world.makeMapPoint(hqPos + Position(4, 9)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Slaughterhouse, world.makeMapPoint(hqPos + Position(6, 11)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(2, 10)), curPlayer,
                                    Nation::Romans);
    world.initAfterLoad();

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    BOOST_TEST_REQUIRE(blds.getBuildings(BuildingType::Farm).size() == 4u);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 120;
    inv[GoodType::Stones] = 120;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[Job::General] = 12;
    inv[Job::Private] = 20;
    inv[Job::Builder] = 10;
    hq->addToInventory(inv, true);

    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    const unsigned width = world.getWidth();
    const auto encode = [&](MapPoint p) { return static_cast<unsigned>(p.y) * width + p.x; };

    std::unordered_set<unsigned> finishedWatchtowersSeen;
    std::vector<MapPoint> watchtowerPositions;
    bool watchtowerDemolished = false;
    bool spacingViolated = false;

    for(unsigned gf = 0; gf < 12000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        std::unordered_set<unsigned> liveFinishedWatchtowers;
        std::vector<MapPoint> curWatchtowers;
        for(const nobMilitary* mil : blds.getMilitaryBuildings())
        {
            if(!mil || mil->getBuildingType() != BuildingType::Watchtower)
                continue;
            const unsigned key = encode(mil->getPos());
            liveFinishedWatchtowers.insert(key);
            finishedWatchtowersSeen.insert(key);
            curWatchtowers.push_back(mil->getPos());
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Watchtower)
                curWatchtowers.push_back(site->getPos());
        }

        for(const unsigned prevKey : finishedWatchtowersSeen)
        {
            if(liveFinishedWatchtowers.find(prevKey) == liveFinishedWatchtowers.end())
                watchtowerDemolished = true;
        }

        for(size_t i = 0u; i < curWatchtowers.size(); ++i)
        {
            for(size_t j = i + 1u; j < curWatchtowers.size(); ++j)
            {
                if(world.calcDistance(curWatchtowers[i], curWatchtowers[j]) < 15u)
                    spacingViolated = true;
            }
        }
        if(curWatchtowers.size() > watchtowerPositions.size())
            watchtowerPositions = curWatchtowers;
    }

    BOOST_TEST(!watchtowerPositions.empty());
    BOOST_TEST(!watchtowerDemolished);
    BOOST_TEST(!spacingViolated);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_BuildsFarmAfterForestClearedAndInConqueredArea, SmartFairLargeWorldFixture)
{
    const MapPoint bridgePos = world.makeMapPoint(hqPos + Position(13, 0));
    const MapPoint outpostPos = world.makeMapPoint(hqPos + Position(24, 0));
    const MapPoint conqueredMeadow = world.makeMapPoint(hqPos + Position(28, 0));

    // Forest around HQ so there is no clean farm meadow right next to HQ (only the distant conquered meadow)
    for(const MapPoint& pt : world.getPointsInRadius(hqPos, 11))
    {
        if(world.calcDistance(pt, hqPos) <= 4u)
            continue;
        if(std::abs(int(pt.y) - int(hqPos.y)) <= 2 && pt.x > hqPos.x)
            continue; // keep corridor clear
        if(world.calcDistance(pt, world.makeMapPoint(hqPos + Position(-6, -4))) <= 2u)
            continue; // keep quarry area clear
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, -4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    world.initAfterLoad();

    // Real continuous occupied territory bridging HQ to the conquered Watchtower meadow (no pre-built roads)
    createOccupiedMilitary(world, curPlayer, BuildingType::Guardhouse, bridgePos, 0u);
    nobMilitary* outpost = createOccupiedMilitary(world, curPlayer, BuildingType::Watchtower, outpostPos, 0u);
    BOOST_TEST_REQUIRE(world.getNode(world.makeMapPoint(hqPos + Position(18, 0))).owner == curPlayer + 1);
    BOOST_TEST_REQUIRE(world.getBQ(conqueredMeadow, curPlayer) == BuildingQuality::Castle);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 80;
    inv[GoodType::Stones] = 80;
    inv[GoodType::Scythe] = 10;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool outpostConnected = false;
    bool farmBuiltInConqueredArea = false;

    for(unsigned gf = 0; gf < 10000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        if(!outpostConnected && hq->getFlag() && outpost->getFlag()
           && ai->getAIInterface().findPathOnRoads(*hq->getFlag(), *outpost->getFlag()))
        {
            outpostConnected = true;
        }

        for(const nobUsual* farm : blds.getBuildings(BuildingType::Farm))
        {
            if(farm && world.calcDistance(farm->getPos(), outpostPos) <= 12u)
                farmBuiltInConqueredArea = true;
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Farm
               && world.calcDistance(site->getPos(), outpostPos) <= 12u)
            {
                farmBuiltInConqueredArea = true;
            }
        }
        if(outpostConnected && farmBuiltInConqueredArea)
            break;
    }

    BOOST_TEST(outpostConnected);
    BOOST_TEST(farmBuiltInConqueredArea);
}

namespace {
DescIdx<TerrainDesc> getUnreachableLandTerrain(const WorldDescription& desc)
{
    const auto terrain = desc.terrain.find([](const TerrainDesc& t) { return t.is(ETerrain::Unreachable); });
    BOOST_TEST_REQUIRE(terrain);
    return terrain;
}

void ownEntireWorld(GameWorld& world, unsigned char playerId)
{
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        world.setOwner(pt, playerId + 1);
        world.setVisibility(pt, playerId, Visibility::Visible);
        MapNode& node = world.getNodeWriteable(pt);
        std::fill(node.boundary_stones.begin(), node.boundary_stones.end(), 0);
    }
}

void setupBasicWoodEcoForSmartFair(GameWorld& world, unsigned char playerId, MapPoint hqPos)
{
    for(const MapPoint& pt : world.getPointsInRadius(world.makeMapPoint(hqPos + Position(-6, 10)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(-4, 8)),
                                    playerId, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(hqPos + Position(0, 6)), playerId,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Forester, world.makeMapPoint(hqPos + Position(-8, 12)),
                                    playerId, Nation::Romans);
}

/// Configures a rectangular water pond whose coastal W1 tiles (bordering walkable shore) get coastalFishAmount,
/// while deep interior water tiles (W2+) always get Fish=4 to mirror real maps.
void configureFishPond(GameWorld& world, MapPoint center, int halfW, int halfH, unsigned char coastalFishAmount,
                       bool blockAllExceptSouth, unsigned& outWalkableCoastalW1, unsigned& outDeepFish)
{
    const DescIdx<TerrainDesc> waterTerrain = getWaterTerrain(world.getDescription());
    const DescIdx<TerrainDesc> unreachableTerrain = getUnreachableLandTerrain(world.getDescription());

    for(int dy = -halfH; dy <= halfH; ++dy)
    {
        for(int dx = -halfW; dx <= halfW; ++dx)
        {
            const MapPoint pt = world.makeMapPoint(center + Position(dx, dy));
            MapNode& node = world.getNodeWriteable(pt);
            node.t1 = node.t2 = waterTerrain;
            node.resources = Resource();
        }
    }

    if(blockAllExceptSouth)
    {
        // Surround west, east, and north sides with unreachable terrain so only the narrow south shore is fishable
        for(int dy = -halfH - 2; dy <= halfH - 1; ++dy)
        {
            for(int dx = -halfW - 2; dx <= halfW + 2; ++dx)
            {
                if(dy >= -halfH && dy <= halfH && dx >= -halfW && dx <= halfW)
                    continue;
                const MapPoint pt = world.makeMapPoint(center + Position(dx, dy));
                MapNode& node = world.getNodeWriteable(pt);
                node.t1 = node.t2 = unreachableTerrain;
            }
        }
    }

    world.initAfterLoad();

    const PathConditionHuman humanCond(world);
    outWalkableCoastalW1 = 0u;
    outDeepFish = 0u;
    for(int dy = -halfH - 1; dy <= halfH + 1; ++dy)
    {
        for(int dx = -halfW - 1; dx <= halfW + 1; ++dx)
        {
            const MapPoint pt = world.makeMapPoint(center + Position(dx, dy));
            if(!world.isWaterPoint(pt))
                continue;
            bool hasWaterNb = false;
            bool hasNonWaterNb = false;
            bool hasWalkableShoreNb = false;
            for(const MapPoint nb : world.getNeighbours(pt))
            {
                if(world.isWaterPoint(nb))
                    hasWaterNb = true;
                else
                {
                    hasNonWaterNb = true;
                    if(humanCond.isNodeOk(nb))
                        hasWalkableShoreNb = true;
                }
            }
            if(!hasWaterNb)
                continue;
            if(!hasNonWaterNb)
            {
                world.getNodeWriteable(pt).resources = Resource(ResourceType::Fish, 4);
                ++outDeepFish;
            } else if(hasWalkableShoreNb)
            {
                world.getNodeWriteable(pt).resources = Resource(ResourceType::Fish, coastalFishAmount);
                ++outWalkableCoastalW1;
            }
        }
    }
}

unsigned sumGraniteUnitsInRadius(const GameWorld& world, MapPoint center, unsigned radius)
{
    unsigned total = 0u;
    world.forEachPointInRadius(center, radius, [&](const MapPoint pt, unsigned) {
        if(pt.isValid() && world.getNO(pt)->getType() == NodalObjectType::Granite)
            total += static_cast<unsigned>(world.getSpecObj<noGranite>(pt)->getSize()) + 1u;
    });
    return total;
}
} // namespace

BOOST_FIXTURE_TEST_CASE(SmartFairAI_KeepsQuarryAliveWhileWorkerArrivesAndMinesStones, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    // Granite ~15 tiles east of HQ so worker travel + first 400-GF productivity tick exceeds the old 643-GF window
    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(15, 0));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    world.initAfterLoad();

    const unsigned initialGranite = sumGraniteUnitsInRadius(world, graniteCenter, 3u);
    BOOST_TEST_REQUIRE(initialGranite > 0u);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 40;
    inv[GoodType::Stones] = 16;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[Job::Stonemason] = 2;
    inv[Job::Fisher] = 0;
    inv[GoodType::RodAndLine] = 0;
    inv[Job::Builder] = 8;
    inv[Job::Planer] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    std::vector<MapPoint> finishedQuarryPositions;
    unsigned firstQuarryFinishGF = 0u;
    bool quarryDemolishedWithGranite = false;
    bool stonesMined = false;

    for(unsigned gf = 0; gf < 5000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        for(const nobUsual* q : blds.getBuildings(BuildingType::Quarry))
        {
            if(!q)
                continue;
            const MapPoint qPos = q->getPos();
            if(std::find(finishedQuarryPositions.begin(), finishedQuarryPositions.end(), qPos)
               == finishedQuarryPositions.end())
            {
                finishedQuarryPositions.push_back(qPos);
                if(firstQuarryFinishGF == 0u)
                    firstQuarryFinishGF = em.getCurrentGF();
            }
        }

        for(const MapPoint qPos : finishedQuarryPositions)
        {
            if(world.getNO(qPos)->getType() != NodalObjectType::Building)
            {
                if(sumGraniteUnitsInRadius(world, qPos, 8u) > 0u)
                    quarryDemolishedWithGranite = true;
            }
        }

        if(sumGraniteUnitsInRadius(world, graniteCenter, 3u) < initialGranite)
        {
            stonesMined = true;
            if(firstQuarryFinishGF != 0u && em.getCurrentGF() - firstQuarryFinishGF >= 1200u)
                break;
        }
    }

    BOOST_TEST(!finishedQuarryPositions.empty());
    BOOST_TEST(!quarryDemolishedWithGranite);
    BOOST_TEST(stonesMined);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_DoesNotDemolishQuarryWaitingForWorker, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    const MapPoint quarryPos = world.makeMapPoint(hqPos + Position(-6, -4));
    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(-9, -4));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    auto* quarry = static_cast<nobUsual*>(
      BuildingFactory::createBuilding(world, BuildingType::Quarry, quarryPos, curPlayer, Nation::Romans));
    world.initAfterLoad();
    BOOST_TEST_REQUIRE(quarry != nullptr);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 40;
    inv[GoodType::Stones] = 40;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::PickAxe] = 0;
    inv[GoodType::Iron] = 0;
    inv[GoodType::IronOre] = 0;
    inv[Job::Stonemason] = 0;
    inv[Job::Miner] = 0;
    hq->addToInventory(inv, true);

    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);
    for(unsigned gf = 0; gf < 1400;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);
    }

    const nobUsual* surviving = world.getSpecObj<nobUsual>(quarryPos);
    BOOST_TEST_REQUIRE(surviving != nullptr);
    BOOST_TEST(surviving->getBuildingType() == BuildingType::Quarry);
    BOOST_TEST(!surviving->hasWorker());
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_RemembersDepletedFishAreaAndDoesNotRebuildLoop, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    // Pre-build a Quarry with granite so SmartFairAI prioritizes building a Fishery
    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(-10, 4));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(-7, 4)), curPlayer,
                                    Nation::Romans);

    // Small pond north of HQ: W1 coastal fish has amount 1 (depletes quickly), deep water W2+ keeps Fish=4 forever
    const MapPoint pondCenter = world.makeMapPoint(hqPos + Position(0, -11));
    unsigned w1Count = 0u;
    unsigned deepFishCount = 0u;
    configureFishPond(world, pondCenter, 3, 3, 1u, true, w1Count, deepFishCount);
    BOOST_TEST_REQUIRE(w1Count >= 2u);
    BOOST_TEST_REQUIRE(deepFishCount >= 4u);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 60;
    inv[GoodType::Stones] = 60;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::RodAndLine] = 4;
    inv[Job::Fisher] = 0;
    inv[Job::Builder] = 8;
    inv[Job::Planer] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool everBuiltFishery = false;
    MapPoint firstFisheryPos = MapPoint::invalid();
    bool allDemolished = false;
    unsigned demolishedGF = 0u;
    bool rebuiltAfterDepletion = false;

    for(unsigned gf = 0; gf < 30000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        unsigned pondFisheriesOrSites = 0u;
        for(const nobUsual* f : blds.getBuildings(BuildingType::Fishery))
        {
            if(f && world.calcDistance(f->getPos(), pondCenter) <= 10u)
                ++pondFisheriesOrSites;
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Fishery
               && world.calcDistance(site->getPos(), pondCenter) <= 10u)
            {
                ++pondFisheriesOrSites;
            }
        }

        if(!everBuiltFishery)
        {
            for(const nobUsual* f : blds.getBuildings(BuildingType::Fishery))
            {
                if(f)
                {
                    everBuiltFishery = true;
                    firstFisheryPos = f->getPos();
                    break;
                }
            }
        } else if(!allDemolished)
        {
            if(world.getNO(firstFisheryPos)->getType() != NodalObjectType::Building && pondFisheriesOrSites == 0u)
            {
                allDemolished = true;
                demolishedGF = em.getCurrentGF();
            }
        } else
        {
            if(pondFisheriesOrSites > 0u)
                rebuiltAfterDepletion = true;
            if(em.getCurrentGF() - demolishedGF >= 2500u)
                break;
        }
    }

    // Confirm W1 actually depleted while deep water still holds fish
    unsigned remainingW1Fish = 0u;
    unsigned remainingDeepFish = 0u;
    const PathConditionHuman humanCond(world);
    for(int dy = -4; dy <= 4; ++dy)
    {
        for(int dx = -4; dx <= 4; ++dx)
        {
            const MapPoint pt = world.makeMapPoint(pondCenter + Position(dx, dy));
            if(!world.isWaterPoint(pt))
                continue;
            bool hasNonWaterNb = false;
            bool hasWalkableShoreNb = false;
            for(const MapPoint nb : world.getNeighbours(pt))
            {
                if(!world.isWaterPoint(nb))
                {
                    hasNonWaterNb = true;
                    if(humanCond.isNodeOk(nb))
                        hasWalkableShoreNb = true;
                }
            }
            if(world.getNode(pt).resources.has(ResourceType::Fish))
            {
                if(!hasNonWaterNb)
                    ++remainingDeepFish;
                else if(hasWalkableShoreNb)
                    ++remainingW1Fish;
            }
        }
    }

    BOOST_TEST(everBuiltFishery);
    BOOST_TEST(allDemolished);
    BOOST_TEST(remainingW1Fish == 0u);
    BOOST_TEST(remainingDeepFish > 0u);
    BOOST_TEST(!rebuiltAfterDepletion);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_MovesFisheryToFreshCoastAfterDepletion, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(-12, 6));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(-9, 6)), curPlayer,
                                    Nation::Romans);

    // Segment 1 (depleted quickly: Fish=1 on narrow walkable south shore, Fish=4 in deep interior)
    const MapPoint seg1Center = world.makeMapPoint(hqPos + Position(-11, -11));
    unsigned seg1W1 = 0u;
    unsigned seg1Deep = 0u;
    configureFishPond(world, seg1Center, 3, 3, 1u, true, seg1W1, seg1Deep);
    BOOST_TEST_REQUIRE(seg1W1 >= 2u);
    BOOST_TEST_REQUIRE(seg1Deep >= 4u);

    // Segment 2 (fresh coastline ~24 tiles east with full Fish=4)
    const MapPoint seg2Center = world.makeMapPoint(hqPos + Position(13, -11));
    unsigned seg2W1 = 0u;
    unsigned seg2Deep = 0u;
    configureFishPond(world, seg2Center, 4, 3, 4u, false, seg2W1, seg2Deep);
    BOOST_TEST_REQUIRE(seg2W1 >= 4u);
    BOOST_TEST_REQUIRE(seg2Deep >= 4u);

    // Pre-build Fishery #1 right on Segment 1's south shore
    const MapPoint fishery1Pos = world.makeMapPoint(seg1Center + Position(0, 5));
    BOOST_TEST_REQUIRE(world.getBQ(fishery1Pos, curPlayer) != BuildingQuality::Nothing);
    BuildingFactory::createBuilding(world, BuildingType::Fishery, fishery1Pos, curPlayer, Nation::Romans);
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 70;
    inv[GoodType::Stones] = 70;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::RodAndLine] = 6;
    inv[Job::Fisher] = 1;
    inv[Job::Builder] = 8;
    inv[Job::Planer] = 4;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    // Keep seg2 hidden until all pre-depletion fisheries near seg1 are demolished so the AI migrates to newly revealed seg2
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(seg2Center, 8))
        world.setVisibility(pt, curPlayer, Visibility::Invisible);

    bool seg1AllDemolished = false;
    unsigned demolishedGF = 0u;
    bool rebuiltNearSeg1 = false;
    bool builtNearSeg2 = false;

    for(unsigned gf = 0; gf < 30000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        unsigned seg1FisheriesOrSites = 0u;
        bool seg2HasFisheryOrSite = false;
        for(const nobUsual* f : blds.getBuildings(BuildingType::Fishery))
        {
            if(!f)
                continue;
            if(world.calcDistance(f->getPos(), seg1Center) <= 10u)
                ++seg1FisheriesOrSites;
            if(world.calcDistance(f->getPos(), seg2Center) <= 10u)
                seg2HasFisheryOrSite = true;
        }
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(!site || site->getBuildingType() != BuildingType::Fishery)
                continue;
            if(world.calcDistance(site->getPos(), seg1Center) <= 10u)
                ++seg1FisheriesOrSites;
            if(world.calcDistance(site->getPos(), seg2Center) <= 10u)
                seg2HasFisheryOrSite = true;
        }

        if(!seg1AllDemolished)
        {
            if(world.getNO(fishery1Pos)->getType() != NodalObjectType::Building && seg1FisheriesOrSites == 0u)
            {
                seg1AllDemolished = true;
                demolishedGF = em.getCurrentGF();
                for(const MapPoint& pt : world.getPointsInRadiusWithCenter(seg2Center, 8))
                    world.setVisibility(pt, curPlayer, Visibility::Visible);
            }
        } else
        {
            if(seg1FisheriesOrSites > 0u)
                rebuiltNearSeg1 = true;
            if(seg2HasFisheryOrSite)
                builtNearSeg2 = true;
            if(builtNearSeg2 && em.getCurrentGF() - demolishedGF >= 2500u)
                break;
        }
    }

    BOOST_TEST(seg1AllDemolished);
    BOOST_TEST(!rebuiltNearSeg1);
    BOOST_TEST(builtNearSeg2);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_DoesNotBuildFisheryOnUnreachableWater, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(-10, 4));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(-7, 4)), curPlayer,
                                    Nation::Romans);

    // Water pond completely ringed by unreachable terrain: Fish=4 lies within radius 5 of owned land,
    // but no shore node is walkable/reachable by a human path
    const DescIdx<TerrainDesc> waterTerrain = getWaterTerrain(world.getDescription());
    const DescIdx<TerrainDesc> unreachableTerrain = getUnreachableLandTerrain(world.getDescription());
    const MapPoint pondCenter = world.makeMapPoint(hqPos + Position(0, -10));
    for(int dy = -4; dy <= 4; ++dy)
    {
        for(int dx = -4; dx <= 4; ++dx)
        {
            const MapPoint pt = world.makeMapPoint(pondCenter + Position(dx, dy));
            MapNode& node = world.getNodeWriteable(pt);
            if(std::abs(dx) <= 2 && std::abs(dy) <= 2)
            {
                node.t1 = node.t2 = waterTerrain;
                node.resources = Resource(ResourceType::Fish, 4);
            } else
            {
                node.t1 = node.t2 = unreachableTerrain;
            }
        }
    }
    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 60;
    inv[GoodType::Stones] = 60;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::RodAndLine] = 4;
    inv[Job::Fisher] = 1;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    bool builtAnyFishery = false;
    for(unsigned gf = 0; gf < 2000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        if(!blds.getBuildings(BuildingType::Fishery).empty())
            builtAnyFishery = true;
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Fishery)
                builtAnyFishery = true;
        }
    }

    BOOST_TEST(!builtAnyFishery);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_RampsEconomyExpansionInStages, SmartFairLargeWorldFixture)
{
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint mountainCenter = world.makeMapPoint(hqPos + Position(0, -10));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(mountainCenter, 6))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }

    // Pre-build military buildings BEFORE creating mines/economy buildings so RecalcTerritory does not destroy them
    createOccupiedMilitary(world, curPlayer, BuildingType::Fortress, world.makeMapPoint(hqPos + Position(-9, -10)),
                           4u);
    createOccupiedMilitary(world, curPlayer, BuildingType::Fortress, world.makeMapPoint(hqPos + Position(9, -10)), 4u);
    createOccupiedMilitary(world, curPlayer, BuildingType::Fortress, world.makeMapPoint(hqPos + Position(0, 10)), 4u);
    createOccupiedMilitary(world, curPlayer, BuildingType::Guardhouse, world.makeMapPoint(hqPos + Position(-16, 12)),
                           0u);
    createOccupiedMilitary(world, curPlayer, BuildingType::Guardhouse, world.makeMapPoint(hqPos + Position(16, 12)),
                           0u);
    ownEntireWorld(world, curPlayer);

    const auto addOreMine = [&](BuildingType bt, Position offset, ResourceType rt) {
        const MapPoint p = world.makeMapPoint(mountainCenter + offset);
        world.getNodeWriteable(p).resources = Resource(rt, 7);
        BuildingFactory::createBuilding(world, bt, p, curPlayer, Nation::Romans);
    };
    addOreMine(BuildingType::GoldMine, Position(-3, -1), ResourceType::Gold);
    addOreMine(BuildingType::CoalMine, Position(0, -1), ResourceType::Coal);
    addOreMine(BuildingType::CoalMine, Position(3, -1), ResourceType::Coal);
    addOreMine(BuildingType::IronMine, Position(0, 2), ResourceType::Iron);

    // Rich forests so woodcutters #3..#5 and sawmill #3 can be placed immediately
    for(const Position forestOff : {Position(-8, 12), Position(8, 12), Position(0, 16), Position(-14, 4), Position(14, 4)})
    {
        for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(hqPos + forestOff), 2))
        {
            if(!world.getNode(pt).obj)
                world.setNO(pt, new noTree(pt, 0, 3));
        }
    }
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(hqPos + Position(9, 7)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }

    // Pre-build 2 woodcutters, 1 sawmill, 1 forester, 2 quarries, 2 finished farms + 2 bread chains,
    // iron smelter, armory, mint (no Metalworks yet, 0 productive mines)
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(-6, 9)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(hqPos + Position(6, 9)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(hqPos + Position(0, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Forester, world.makeMapPoint(hqPos + Position(-10, 8)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(6, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(11, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-8, 1)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-6, 4)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-4, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-2, 5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-12, -4)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-10, -1)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-8, -2)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-6, -1)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Ironsmelter, world.makeMapPoint(hqPos + Position(6, -1)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Armory, world.makeMapPoint(hqPos + Position(10, -1)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mint, world.makeMapPoint(hqPos + Position(4, 2)), curPlayer,
                                    Nation::Romans);

    world.initAfterLoad();

    nobHQ* hq = world.getPlayer(curPlayer).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 30;
    inv[GoodType::Stones] = 60;
    inv[GoodType::Iron] = 20;
    inv[GoodType::Coal] = 20;
    inv[GoodType::Fish] = 30;
    inv[GoodType::Bread] = 30;
    inv[GoodType::Meat] = 30;
    inv[GoodType::Hammer] = 0;
    inv[GoodType::Tongs] = 2;
    inv[GoodType::Crucible] = 2;
    inv[GoodType::Axe] = 4;
    inv[GoodType::Saw] = 2;
    inv[GoodType::Shovel] = 2;
    inv[GoodType::PickAxe] = 4;
    inv[GoodType::Scythe] = 4;
    inv[GoodType::Rollingpin] = 2;
    inv[GoodType::Cleaver] = 2;
    inv[Job::Builder] = 4;
    inv[Job::Metalworker] = 1;
    inv[Job::Miner] = 6;
    hq->addToInventory(inv, true);

    const GamePlayer& player = world.getPlayer(curPlayer);
    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    auto countTotal = [&](BuildingType bt) {
        unsigned total = static_cast<unsigned>(blds.getBuildings(bt).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == bt)
                ++total;
        }
        return total;
    };
    BOOST_TEST_REQUIRE(countTotal(BuildingType::GoldMine) + countTotal(BuildingType::CoalMine)
                         + countTotal(BuildingType::IronMine)
                       == 4u);

    auto countProductiveMines = [&]() {
        unsigned count = 0u;
        for(const BuildingType mt :
            {BuildingType::CoalMine, BuildingType::IronMine, BuildingType::GraniteMine, BuildingType::GoldMine})
        {
            for(const nobUsual* m : blds.getBuildings(mt))
            {
                if(m && !m->isProductionDisabled() && m->getProductivity() > 0u)
                    ++count;
            }
        }
        return count;
    };

    bool metalworksBuiltBeforeSevenProductive = false;
    unsigned maxWoodcutters = 0u;
    unsigned maxSawmills = 0u;
    unsigned maxBuilderCapacity = 0u;

    for(unsigned gf = 0; gf < 12000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const unsigned prodMines = countProductiveMines();
        const unsigned mwTotal = countTotal(BuildingType::Metalworks);
        if(mwTotal >= 1u && prodMines < 7u)
            metalworksBuiltBeforeSevenProductive = true;

        maxWoodcutters = std::max(maxWoodcutters, countTotal(BuildingType::Woodcutter));
        maxSawmills = std::max(maxSawmills, countTotal(BuildingType::Sawmill));

        const Inventory& curInv = player.getInventory();
        const unsigned builderCap =
          curInv.people[Job::Builder] + curInv.goods[GoodType::Hammer] + player.getToolsOrdered(Tool::Hammer);
        maxBuilderCapacity = std::max(maxBuilderCapacity, builderCap);

        if(metalworksBuiltBeforeSevenProductive && maxBuilderCapacity >= 6u && maxWoodcutters >= 5u
           && maxSawmills >= 3u)
        {
            break;
        }
    }

    BOOST_TEST(metalworksBuiltBeforeSevenProductive);
    BOOST_TEST(maxBuilderCapacity >= 6u);
    BOOST_TEST(maxWoodcutters >= 5u);
    BOOST_TEST(maxSawmills >= 3u);
}

using SmartFairGoldDefenseFixture = WorldWithGCExecution<2, 96, 64>;

BOOST_FIXTURE_TEST_CASE(SmartFairAI_GoldDefenseSkipsMineCoveredByHQOrTrainingFortress, SmartFairGoldDefenseFixture)
{
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint p0HqPos = world.getPlayer(0).getHQPos();
    const MapPoint p1HqPos = world.getPlayer(1).getHQPos();
    const MapPoint goldMinePos = world.makeMapPoint(p0HqPos + Position(17, 0));
    const MapPoint trainingFortPos = world.makeMapPoint(p0HqPos + Position(5, 0));
    const MapPoint barracksPos = world.makeMapPoint(p0HqPos + Position(13, 0));
    // Three back-flank fortresses cap front fortresses at getMaxFrontFortresses(3) so BorderStronghold stays quiet,
    // while all stay farther from the enemy than goldMinePos (so none acts as a forward buffer).
    const MapPoint flankFort1Pos = world.makeMapPoint(p0HqPos + Position(11, -16));
    const MapPoint flankFort2Pos = world.makeMapPoint(p0HqPos + Position(11, 16));
    const MapPoint flankFort3Pos = world.makeMapPoint(p0HqPos + Position(-12, 0));
    const MapPoint enemyFortPos = world.makeMapPoint(p1HqPos + Position(-3, 0));

    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(goldMinePos, 3))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }
    world.getNodeWriteable(goldMinePos).resources = Resource(ResourceType::Gold, 7);
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(p0HqPos + Position(-7, 8)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(p0HqPos + Position(-6, -4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }

    // Pre-build military buildings BEFORE creating mines/economy buildings so RecalcTerritory does not destroy them
    createOccupiedMilitary(world, 0, BuildingType::Fortress, trainingFortPos, 4u);
    createOccupiedMilitary(world, 0, BuildingType::Barracks, barracksPos, 0u);
    createOccupiedMilitary(world, 0, BuildingType::Fortress, flankFort1Pos, 4u);
    createOccupiedMilitary(world, 0, BuildingType::Fortress, flankFort2Pos, 4u);
    createOccupiedMilitary(world, 0, BuildingType::Fortress, flankFort3Pos, 4u);
    createOccupiedMilitary(world, 1, BuildingType::Fortress, enemyFortPos, 4u);

    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(p0HqPos + Position(-4, 6)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(p0HqPos + Position(-8, 5)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(p0HqPos + Position(0, 6)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(p0HqPos + Position(-3, -4)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mint, world.makeMapPoint(p0HqPos + Position(0, -6)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::GoldMine, goldMinePos, 0, Nation::Romans);

    world.initAfterLoad();

    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        world.setVisibility(pt, 0, Visibility::Visible);
    }

    const BuildingRegister& blds = world.getPlayer(0).getBuildingRegister();
    BOOST_TEST_REQUIRE(blds.getBuildings(BuildingType::GoldMine).size() == 1u);

    const unsigned hqToGoldDist = world.calcDistance(p0HqPos, goldMinePos);
    const unsigned trainToGoldDist = world.calcDistance(trainingFortPos, goldMinePos);
    const unsigned goldToEnemyFortDist = world.calcDistance(goldMinePos, enemyFortPos);
    const unsigned flank1ToEnemyDist = world.calcDistance(flankFort1Pos, enemyFortPos);
    const unsigned flank2ToEnemyDist = world.calcDistance(flankFort2Pos, enemyFortPos);
    BOOST_TEST_REQUIRE(hqToGoldDist > 15u);
    BOOST_TEST_REQUIRE(trainToGoldDist > 11u);
    BOOST_TEST_REQUIRE(trainToGoldDist <= 15u);
    BOOST_TEST_REQUIRE(goldToEnemyFortDist > 24u);
    BOOST_TEST_REQUIRE(goldToEnemyFortDist <= 32u);
    BOOST_TEST_REQUIRE(flank1ToEnemyDist > goldToEnemyFortDist);
    BOOST_TEST_REQUIRE(flank2ToEnemyDist > goldToEnemyFortDist);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 80;
    inv[GoodType::Stones] = 80;
    inv[Job::General] = 10;
    hq->addToInventory(inv, true);

    auto ai = std::make_unique<SmartFairAI>(0, world, AI::Level::Hard);

    for(unsigned gf = 0; gf < 2500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, 0);
    }

    unsigned duplicateStrongholdsNearGold = 0u;
    for(const nobMilitary* mil : blds.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const BuildingType bt = mil->getBuildingType();
        if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower) && mil->getPos() != trainingFortPos
           && mil->getPos() != flankFort1Pos && mil->getPos() != flankFort2Pos && mil->getPos() != flankFort3Pos
           && world.calcDistance(mil->getPos(), goldMinePos) <= 11u)
        {
            ++duplicateStrongholdsNearGold;
        }
    }
    for(const noBuildingSite* site : blds.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType bt = site->getBuildingType();
        if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
           && world.calcDistance(site->getPos(), goldMinePos) <= 11u)
        {
            ++duplicateStrongholdsNearGold;
        }
    }
    BOOST_TEST(duplicateStrongholdsNearGold == 0u);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_GoldDefenseRespectsForwardBufferStronghold, SmartFairGoldDefenseFixture)
{
    const DescIdx<TerrainDesc> mineableTerrain = getMineableTerrain(world.getDescription());
    const MapPoint p0HqPos = world.getPlayer(0).getHQPos();
    const MapPoint p1HqPos = world.getPlayer(1).getHQPos();
    const MapPoint goldMinePos = world.makeMapPoint(p0HqPos + Position(18, 0));
    const MapPoint bufferFortPos = world.makeMapPoint(p0HqPos + Position(31, 0));
    const MapPoint flankFort2Pos = world.makeMapPoint(p0HqPos + Position(31, -22));
    const MapPoint flankFort3Pos = world.makeMapPoint(p0HqPos + Position(31, 22));
    const MapPoint trainingFortPos = world.makeMapPoint(p0HqPos + Position(-6, -8));
    const MapPoint enemyFortPos = world.makeMapPoint(p1HqPos + Position(-2, 0));

    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(goldMinePos, 3))
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = mineableTerrain;
    }
    world.getNodeWriteable(goldMinePos).resources = Resource(ResourceType::Gold, 7);
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(p0HqPos + Position(-7, 8)), 2))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noTree(pt, 0, 3));
    }
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(world.makeMapPoint(p0HqPos + Position(-6, -4)), 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }

    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(p0HqPos + Position(-4, 6)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, world.makeMapPoint(p0HqPos + Position(-8, 5)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Sawmill, world.makeMapPoint(p0HqPos + Position(0, 6)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(p0HqPos + Position(-3, -4)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mint, world.makeMapPoint(p0HqPos + Position(0, -6)), 0,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::GoldMine, goldMinePos, 0, Nation::Romans);

    createOccupiedMilitary(world, 0, BuildingType::Fortress, trainingFortPos, 4u);
    createOccupiedMilitary(world, 0, BuildingType::Barracks, world.makeMapPoint(goldMinePos + Position(-4, 0)), 0u);
    createOccupiedMilitary(world, 0, BuildingType::Fortress, bufferFortPos, 4u);
    createOccupiedMilitary(world, 0, BuildingType::Fortress, flankFort2Pos, 4u);
    createOccupiedMilitary(world, 0, BuildingType::Fortress, flankFort3Pos, 4u);
    createOccupiedMilitary(world, 1, BuildingType::Fortress, enemyFortPos, 4u);

    world.initAfterLoad();

    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        world.setVisibility(pt, 0, Visibility::Visible);
    }

    const BuildingRegister& blds = world.getPlayer(0).getBuildingRegister();
    BOOST_TEST_REQUIRE(blds.getBuildings(BuildingType::GoldMine).size() == 1u);

    const unsigned hqToGoldDist = world.calcDistance(p0HqPos, goldMinePos);
    const unsigned trainToGoldDist = world.calcDistance(trainingFortPos, goldMinePos);
    const unsigned bufferToGoldDist = world.calcDistance(bufferFortPos, goldMinePos);
    const unsigned goldToEnemyFortDist = world.calcDistance(goldMinePos, enemyFortPos);
    const unsigned bufferToEnemyFortDist = world.calcDistance(bufferFortPos, enemyFortPos);
    BOOST_TEST_REQUIRE(hqToGoldDist > 15u);
    BOOST_TEST_REQUIRE(trainToGoldDist > 15u);
    BOOST_TEST_REQUIRE(bufferToGoldDist > 11u);
    BOOST_TEST_REQUIRE(bufferToGoldDist <= 20u);
    BOOST_TEST_REQUIRE(goldToEnemyFortDist > 24u);
    BOOST_TEST_REQUIRE(goldToEnemyFortDist <= 32u);
    BOOST_TEST_REQUIRE(bufferToEnemyFortDist + 3u <= goldToEnemyFortDist);

    nobHQ* hq = world.getPlayer(0).getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 80;
    inv[GoodType::Stones] = 80;
    inv[Job::General] = 10;
    hq->addToInventory(inv, true);

    auto ai = std::make_unique<SmartFairAI>(0, world, AI::Level::Hard);

    for(unsigned gf = 0; gf < 2500;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, 0);
    }

    unsigned duplicateStrongholdsNearGold = 0u;
    for(const nobMilitary* mil : blds.getMilitaryBuildings())
    {
        if(!mil)
            continue;
        const BuildingType bt = mil->getBuildingType();
        if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower) && mil->getPos() != trainingFortPos
           && mil->getPos() != bufferFortPos && mil->getPos() != flankFort2Pos && mil->getPos() != flankFort3Pos
           && world.calcDistance(mil->getPos(), goldMinePos) <= 11u)
        {
            ++duplicateStrongholdsNearGold;
        }
    }
    for(const noBuildingSite* site : blds.getBuildingSites())
    {
        if(!site)
            continue;
        const BuildingType bt = site->getBuildingType();
        if((bt == BuildingType::Fortress || bt == BuildingType::Watchtower)
           && world.calcDistance(site->getPos(), goldMinePos) <= 11u)
        {
            ++duplicateStrongholdsNearGold;
        }
    }
    BOOST_TEST(duplicateStrongholdsNearGold == 0u);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_ThrottlesFisheriesToAvailableRodsAndNeverForgesRods, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(-10, 4));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(-7, 4)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Ironsmelter, world.makeMapPoint(hqPos + Position(5, 4)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Metalworks, world.makeMapPoint(hqPos + Position(8, 4)),
                                    curPlayer, Nation::Romans);

    // Long fresh fish coastline north of HQ with room for many well-spaced fisheries
    const DescIdx<TerrainDesc> waterTerrain = getWaterTerrain(world.getDescription());
    for(int dy = -14; dy <= -11; ++dy)
    {
        for(int dx = -20; dx <= 20; ++dx)
        {
            const MapPoint pt = world.makeMapPoint(hqPos + Position(dx, dy));
            MapNode& node = world.getNodeWriteable(pt);
            node.t1 = node.t2 = waterTerrain;
            node.resources = Resource(ResourceType::Fish, 7);
        }
    }
    world.initAfterLoad();

    GamePlayer& player = world.getPlayer(curPlayer);
    BOOST_TEST_REQUIRE(player.getToolPriority(Tool::RodAndLine) == 1u);

    nobHQ* hq = player.getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::Normal);
    inv[GoodType::Boards] = 60;
    inv[GoodType::Stones] = 60;
    inv[GoodType::Iron] = 30;
    inv[GoodType::Fish] = 2;
    inv[GoodType::Bread] = 2;
    inv[GoodType::Meat] = 2;
    inv[GoodType::Gold] = 0;
    inv[GoodType::Coins] = 0;
    inv[GoodType::RodAndLine] = 2;
    inv[Job::Fisher] = 0;
    inv[Job::Metalworker] = 1;
    inv[Job::Builder] = 8;
    inv[Job::Planer] = 4;
    hq->addToInventory(inv, true);

    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    auto countFisheriesAndSites = [&]() {
        unsigned total = static_cast<unsigned>(blds.getBuildings(BuildingType::Fishery).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Fishery)
                ++total;
        }
        return total;
    };

    unsigned maxFisheries = 0u;
    for(unsigned gf = 0; gf < 5000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        maxFisheries = std::max(maxFisheries, countFisheriesAndSites());
    }

    BOOST_TEST(maxFisheries == 2u);
    BOOST_TEST(player.getToolPriority(Tool::RodAndLine) == 0u);
    BOOST_TEST(player.getToolsOrdered(Tool::RodAndLine) == 0u);
    BOOST_TEST(player.getInventory().people[Job::Fisher] + player.getInventory().goods[GoodType::RodAndLine] == 2u);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_CapsFisheriesAtNormalStartRodCountEvenWithALotRods, SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);
    setupBasicWoodEcoForSmartFair(world, curPlayer, hqPos);

    const MapPoint graniteCenter = world.makeMapPoint(hqPos + Position(-10, 4));
    for(const MapPoint& pt : world.getPointsInRadiusWithCenter(graniteCenter, 1))
    {
        if(!world.getNode(pt).obj)
            world.setNO(pt, new noGranite(GraniteType::One, 5));
    }
    BuildingFactory::createBuilding(world, BuildingType::Quarry, world.makeMapPoint(hqPos + Position(-7, 4)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(-10, -3)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(-7, -3)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(-4, -4)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(-2, -5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Farm, world.makeMapPoint(hqPos + Position(10, -3)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Mill, world.makeMapPoint(hqPos + Position(7, -3)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Bakery, world.makeMapPoint(hqPos + Position(4, -4)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Well, world.makeMapPoint(hqPos + Position(2, -5)), curPlayer,
                                    Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Ironsmelter, world.makeMapPoint(hqPos + Position(6, 4)),
                                    curPlayer, Nation::Romans);
    BuildingFactory::createBuilding(world, BuildingType::Metalworks, world.makeMapPoint(hqPos + Position(10, 4)),
                                    curPlayer, Nation::Romans);

    // Two long fresh fish coastlines (north and south) with room for 10+ well-spaced fisheries
    const DescIdx<TerrainDesc> waterTerrain = getWaterTerrain(world.getDescription());
    for(const std::pair<int, int>& range : {std::pair<int, int>{-15, -12}, std::pair<int, int>{16, 19}})
    {
        for(int dy = range.first; dy <= range.second; ++dy)
        {
            for(int dx = -22; dx <= 22; ++dx)
            {
                const MapPoint pt = world.makeMapPoint(hqPos + Position(dx, dy));
                MapNode& node = world.getNodeWriteable(pt);
                node.t1 = node.t2 = waterTerrain;
                node.resources = Resource(ResourceType::Fish, 7);
            }
        }
    }
    world.initAfterLoad();

    const unsigned normalStartRods = nobHQ::getStartInventory(StartWares::Normal)[GoodType::RodAndLine];
    BOOST_TEST_REQUIRE(normalStartRods == 6u);

    GamePlayer& player = world.getPlayer(curPlayer);
    nobHQ* hq = player.getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    hq->clear();
    GoodsAndPeopleCounts inv = nobHQ::getStartInventory(StartWares::ALot);
    BOOST_TEST_REQUIRE(inv[GoodType::RodAndLine] == 12u);
    inv[GoodType::Boards] = 70;
    inv[GoodType::Stones] = 70;
    inv[GoodType::Fish] = 2;
    inv[GoodType::Bread] = 2;
    inv[GoodType::Meat] = 2;
    inv[Job::Builder] = 10;
    inv[Job::Planer] = 6;
    hq->addToInventory(inv, true);

    const BuildingRegister& blds = player.getBuildingRegister();
    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    auto countFisheriesAndSites = [&]() {
        unsigned total = static_cast<unsigned>(blds.getBuildings(BuildingType::Fishery).size());
        for(const noBuildingSite* site : blds.getBuildingSites())
        {
            if(site && site->getBuildingType() == BuildingType::Fishery)
                ++total;
        }
        return total;
    };

    unsigned maxFisheries = 0u;
    std::optional<unsigned> reachedCapGF;
    for(unsigned gf = 0; gf < 10000;)
    {
        std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
        for(unsigned i = 0; i < 5; i++, gf++)
        {
            em.executeNextGF();
            ai->runGF(em.getCurrentGF(), i == 0);
        }
        for(gc::GameCommandPtr& gc : aiGcs)
            gc->execute(world, curPlayer);

        const unsigned curFisheries = countFisheriesAndSites();
        maxFisheries = std::max(maxFisheries, curFisheries);
        if(curFisheries >= normalStartRods && !reachedCapGF.has_value())
            reachedCapGF = em.getCurrentGF();
        if(reachedCapGF.has_value() && em.getCurrentGF() - *reachedCapGF >= 2500u)
            break;
    }

    BOOST_TEST(maxFisheries == normalStartRods);
    BOOST_TEST(player.getToolPriority(Tool::RodAndLine) == 0u);
    BOOST_TEST(player.getToolsOrdered(Tool::RodAndLine) == 0u);
    BOOST_TEST(player.getInventory().people[Job::Fisher] + player.getInventory().goods[GoodType::RodAndLine] == 12u);
}

BOOST_FIXTURE_TEST_CASE(SmartFairAI_NeverPausesSawmillsAndBoostsWoodTransportBelow50WarehouseBoards,
                        SmartFairLargeWorldFixture)
{
    ownEntireWorld(world, curPlayer);

    // Restrict walkable terrain to a tight horizontal strip around Sawmill, HQ, and Storehouse so no extra sites exist
    const DescIdx<TerrainDesc> unreachableTerrain = getUnreachableLandTerrain(world.getDescription());
    const DescIdx<TerrainDesc> meadowT1 = world.getNode(hqPos).t1;
    const DescIdx<TerrainDesc> meadowT2 = world.getNode(hqPos).t2;
    const MapPoint storehousePos = world.makeMapPoint(hqPos + Position(3, 0));
    const MapPoint sawmillPos = world.makeMapPoint(hqPos + Position(-3, 0));
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        MapNode& node = world.getNodeWriteable(pt);
        node.t1 = node.t2 = unreachableTerrain;
    }
    for(int dy = -1; dy <= 2; ++dy)
    {
        for(int dx = -4; dx <= 4; ++dx)
        {
            MapNode& node = world.getNodeWriteable(world.makeMapPoint(hqPos + Position(dx, dy)));
            node.t1 = meadowT1;
            node.t2 = meadowT2;
        }
    }

    auto* storehouse = static_cast<nobBaseWarehouse*>(
      BuildingFactory::createBuilding(world, BuildingType::Storehouse, storehousePos, curPlayer, Nation::Romans));
    auto* sawmill = static_cast<nobUsual*>(
      BuildingFactory::createBuilding(world, BuildingType::Sawmill, sawmillPos, curPlayer, Nation::Romans));
    world.initAfterLoad();

    const MapPoint hqFlagPos = world.getNeighbour(hqPos, Direction::SouthEast);
    this->BuildRoad(hqFlagPos, false, {Direction::East, Direction::East, Direction::East});
    this->BuildRoad(hqFlagPos, false, {Direction::West, Direction::West, Direction::West});

    unsigned freeBuildingSpots = 0u;
    RTTR_FOREACH_PT(MapPoint, world.getSize())
    {
        if(world.getBQ(pt, curPlayer) >= BuildingQuality::Hut)
            ++freeBuildingSpots;
    }
    BOOST_TEST_REQUIRE(freeBuildingSpots == 0u);

    GamePlayer& player = world.getPlayer(curPlayer);
    nobHQ* hq = player.getHQ();
    BOOST_TEST_REQUIRE(hq != nullptr);
    BOOST_TEST_REQUIRE(storehouse != nullptr);
    BOOST_TEST_REQUIRE(sawmill != nullptr);

    auto runTicks = [&](unsigned numGfs, auto& ai) {
        for(unsigned gf = 0; gf < numGfs;)
        {
            std::vector<gc::GameCommandPtr> aiGcs = ai->fetchGameCommands();
            for(unsigned i = 0; i < 5 && gf < numGfs; i++, gf++)
            {
                em.executeNextGF();
                ai->runGF(em.getCurrentGF(), i == 0);
            }
            for(gc::GameCommandPtr& gc : aiGcs)
                gc->execute(world, curPlayer);
        }
    };

    auto ai = std::make_unique<SmartFairAI>(curPlayer, world, AI::Level::Hard);

    // Phase 1: HQ = 90 boards, Storehouse = 0 boards -> sawmill must stay enabled, wood transport stays standard
    hq->clear();
    storehouse->clear();
    GoodsAndPeopleCounts p1Inv;
    p1Inv[GoodType::Boards] = 90;
    p1Inv[Job::Carpenter] = 1;
    p1Inv[Job::Helper] = 10;
    hq->addToInventory(p1Inv, true);

    runTicks(300u, ai);
    BOOST_TEST_REQUIRE(hq->getFlag() != nullptr);
    BOOST_TEST_REQUIRE(storehouse->getFlag() != nullptr);
    BOOST_TEST_REQUIRE(sawmill->getFlag() != nullptr);
    BOOST_TEST_REQUIRE(ai->getAIInterface().findPathOnRoads(*hq->getFlag(), *sawmill->getFlag()));
    BOOST_TEST_REQUIRE(ai->getAIInterface().findPathOnRoads(*hq->getFlag(), *storehouse->getFlag()));
    BOOST_TEST_REQUIRE(hq->getNumRealWares(GoodType::Boards) + storehouse->getNumRealWares(GoodType::Boards) == 90u);
    BOOST_TEST(!sawmill->isProductionDisabled());
    BOOST_TEST(player.getTransportPriority(GoodType::Wood) == STD_TRANSPORT_PRIO[GoodType::Wood]);

    // Phase 2: HQ = 30, Storehouse = 19 (sum 49 < 50), plus 25 non-warehouse boards (global >= 74)
    //          -> wood transport MUST be boosted to highest priority (0) and sawmill stays enabled
    hq->clear();
    storehouse->clear();
    GoodsAndPeopleCounts hqP2;
    hqP2[GoodType::Boards] = 30;
    hqP2[Job::Helper] = 10;
    hq->addToInventory(hqP2, true);
    GoodCounts shP2;
    shP2[GoodType::Boards] = 19;
    storehouse->addToInventory(shP2, true);
    player.increaseInventoryWare(GoodType::Boards, 25);

    BOOST_TEST_REQUIRE(hq->getNumRealWares(GoodType::Boards) + storehouse->getNumRealWares(GoodType::Boards) == 49u);
    BOOST_TEST_REQUIRE(player.getInventory().goods[GoodType::Boards] >= 74u);

    runTicks(200u, ai);
    BOOST_TEST(hq->getNumRealWares(GoodType::Boards) + storehouse->getNumRealWares(GoodType::Boards) == 49u);
    BOOST_TEST(player.getTransportPriority(GoodType::Wood) == 0u);
    BOOST_TEST(!sawmill->isProductionDisabled());

    // Phase 3: Add 1 board to Storehouse -> exact threshold 50 warehouse boards -> standard wood transport restored
    GoodCounts oneBoard;
    oneBoard[GoodType::Boards] = 1;
    storehouse->addToInventory(oneBoard, true);
    BOOST_TEST_REQUIRE(hq->getNumRealWares(GoodType::Boards) + storehouse->getNumRealWares(GoodType::Boards) == 50u);

    runTicks(200u, ai);
    BOOST_TEST(hq->getNumRealWares(GoodType::Boards) + storehouse->getNumRealWares(GoodType::Boards) == 50u);
    BOOST_TEST(player.getTransportPriority(GoodType::Wood) == STD_TRANSPORT_PRIO[GoodType::Wood]);
    BOOST_TEST(!sawmill->isProductionDisabled());
}

BOOST_AUTO_TEST_SUITE_END()
