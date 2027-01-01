// Copyright (C) 2005 - 2026 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Game.h"
#include "GamePlayer.h"
#include "Loader.h"
#include "NWFInfo.h"
#include "WindowManager.h"
#include "buildings/noBuildingSite.h"
#include "buildings/nobHQ.h"
#include "buildings/nobMilitary.h"
#include "buildings/nobStorehouse.h"
#include "buildings/nobUsual.h"
#include "desktops/dskGameInterface.h"
#include "driver/KeyEvent.h"
#include "driver/MouseCoords.h"
#include "drivers/VideoDriverWrapper.h"
#include "factories/BuildingFactory.h"
#include "factories/GameCommandFactory.h"
#include "ingameWindows/iwBaseWarehouse.h"
#include "ingameWindows/iwBuilding.h"
#include "ingameWindows/iwBuildingSite.h"
#include "ingameWindows/iwHQ.h"
#include "ingameWindows/iwInventory.h"
#include "ingameWindows/iwMilitaryBuilding.h"
#include "notifications/BuildingNote.h"
#include "ogl/glArchivItem_Bitmap_Raw.h"
#include "uiHelper/uiHelpers.hpp"
#include "world/GameWorldView.h"
#include "world/MapBase.h"
#include "worldFixtures/CreateEmptyWorld.h"
#include "worldFixtures/WorldFixture.h"
#include "gameData/const_gui_ids.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/PixelBufferBGRA.h"
#include <mockupDrivers/MockupVideoDriver.h>
#include <boost/test/unit_test.hpp>

namespace {

using EmptyWorldFixture2P = WorldFixture<CreateEmptyWorld, 2, 48, 24>;

void ensureDummyMapAndWaresLoaded()
{
    LOADER.loadDummyMapFiles();
    libsiedler2::Archiv& map = LOADER.getArchive("map_0_z");
    if(map.size() <= 2360)
        map.allocInc(2361 - map.size());
    libsiedler2::PixelBufferBGRA buffer(1, 1);
    for(unsigned i = 2250; i <= 2360; ++i)
    {
        if(!map[i])
        {
            auto bmp = std::make_unique<glArchivItem_Bitmap_Raw>();
            bmp->create(buffer);
            map.set(i, std::move(bmp));
        }
    }
}

class RecordingGCFactory : public GameCommandFactory
{
public:
    unsigned count = 0;

protected:
    bool addGC(gc::GameCommandPtr) override
    {
        ++count;
        return true;
    }
};

class TestGameInterface : public dskGameInterface
{
public:
    TestGameInterface(std::shared_ptr<Game> game, std::shared_ptr<const NWFInfo> nwfInfo, unsigned playerIdx)
        : dskGameInterface(std::move(game), std::move(nwfInfo), playerIdx, false)
    {}

    void setActive(bool activate = true) override { Desktop::setActive(activate); }
    void msgPaintBefore() override { Desktop::msgPaintBefore(); }
    void msgPaintAfter() override { Desktop::msgPaintAfter(); }

    void clickMapPoint(MapPoint pt, const Position& mousePos = Position(200, 300))
    {
        VIDEODRIVER.setMousePos(mousePos);
        gwv.setSelectedPt(pt);
        MouseCoords mc(mousePos);
        mc.ldown = true;
        contextClick(mc);
    }

    void triggerKey(const KeyEvent& ke) { msgKeyDown(ke); }
    void triggerButton(unsigned ctrlId) { msgButtonClick(ctrlId); }
    GameWorldView& getViewMutable() { return gwv; }
};

struct AIOnlyInspectFixture : uiHelper::Fixture, EmptyWorldFixture2P
{
    TestGameInterface* gi = nullptr;

    AIOnlyInspectFixture()
    {
        ensureDummyMapAndWaresLoaded();
        for(unsigned i = 0; i < world.getNumPlayers(); ++i)
            world.getPlayer(i).ps = PlayerState::AI;

        auto nwfInfo = std::make_shared<NWFInfo>();
        auto desktop = std::make_unique<TestGameInterface>(game, nwfInfo, 0);
        gi = desktop.get();
        WINDOWMANAGER.switchTo(std::move(desktop));
        WINDOWMANAGER.draw();
    }

    MapPoint findBuildablePoint(unsigned playerIdx) const
    {
        const MapPoint hq = world.getPlayer(playerIdx).getHQPos();
        for(const MapPoint pt : world.getPointsInRadius(hq, 5))
        {
            if(pt != hq && world.getBQ(pt, playerIdx) >= BuildingQuality::Hut)
                return pt;
        }
        return MapPoint::invalid();
    }
};

} // namespace

BOOST_AUTO_TEST_SUITE(AIOnlyInspectTests)

BOOST_FIXTURE_TEST_CASE(IsAIOnlyGameClassification, AIOnlyInspectFixture)
{
    BOOST_TEST(world.isAIOnlyGame());

    // Locked + AI is still AI-only
    world.getPlayer(0).ps = PlayerState::Locked;
    world.getPlayer(1).ps = PlayerState::AI;
    BOOST_TEST(world.isAIOnlyGame());

    // Zero AI players -> not AI-only
    world.getPlayer(1).ps = PlayerState::Locked;
    BOOST_TEST(!world.isAIOnlyGame());

    // Any human player -> never AI-only
    world.getPlayer(0).ps = PlayerState::Occupied;
    world.getPlayer(1).ps = PlayerState::AI;
    BOOST_TEST(!world.isAIOnlyGame());
}

BOOST_FIXTURE_TEST_CASE(ConstructionAidShowsAllAIsAndToggles, AIOnlyInspectFixture)
{
    const MapPoint pt0 = findBuildablePoint(0);
    const MapPoint pt1 = findBuildablePoint(1);
    BOOST_TEST_REQUIRE(pt0.isValid());
    BOOST_TEST_REQUIRE(pt1.isValid());

    const GameWorldView& view = gi->getView();

    // In AI-only mode, BQ is visible for both AI players (viewer is on player 0)
    unsigned owner0 = 99;
    unsigned owner1 = 99;
    BOOST_TEST((view.getDisplayBQ(pt0, &owner0) != BuildingQuality::Nothing));
    BOOST_TEST(owner0 == 0u);
    BOOST_TEST((view.getDisplayBQ(pt1, &owner1) != BuildingQuality::Nothing));
    BOOST_TEST(owner1 == 1u);

    // Toggle on & off via Space key
    const bool initialShowBQ = view.isShowBQ();
    KeyEvent spaceKey;
    spaceKey.kt = KeyType::Char;
    spaceKey.c = ' ';
    gi->triggerKey(spaceKey);
    BOOST_TEST(view.isShowBQ() == !initialShowBQ);
    gi->triggerKey(spaceKey);
    BOOST_TEST(view.isShowBQ() == initialShowBQ);

    // Toggle on & off via Construction Aid button (ID 2 on dskGameInterface)
    gi->triggerButton(2);
    BOOST_TEST(view.isShowBQ() == !initialShowBQ);
    gi->triggerButton(2);
    BOOST_TEST(view.isShowBQ() == initialShowBQ);

    // Anti-cheat: as soon as a human player participates, other players' BQ is hidden
    world.getPlayer(0).ps = PlayerState::Occupied;
    BOOST_TEST((view.getDisplayBQ(pt0) != BuildingQuality::Nothing));
    BOOST_TEST((view.getDisplayBQ(pt1) == BuildingQuality::Nothing));
}

BOOST_FIXTURE_TEST_CASE(ClickAIBuildingsAndWarehouseWithSideBySideInventory, AIOnlyInspectFixture)
{
    const MapPoint p1HqPos = world.getPlayer(1).getHQPos();
    const MapPoint woodcutterPos = world.getNeighbour(p1HqPos, Direction::West);
    const MapPoint barracksPos = world.getNeighbour(world.getNeighbour(p1HqPos, Direction::East), Direction::East);
    const MapPoint sitePos = world.getNeighbour(world.getNeighbour(p1HqPos, Direction::West), Direction::West);

    auto* woodcutter =
      dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, BuildingType::Woodcutter, woodcutterPos, 1, Nation::Romans));
    auto* barracks =
      dynamic_cast<nobMilitary*>(BuildingFactory::createBuilding(world, BuildingType::Barracks, barracksPos, 1, Nation::Romans));
    world.SetBuildingSite(BuildingType::Sawmill, sitePos, 1);
    auto* site = world.getSpecObj<noBuildingSite>(sitePos);
    BOOST_TEST_REQUIRE(woodcutter != nullptr);
    BOOST_TEST_REQUIRE(barracks != nullptr);
    BOOST_TEST_REQUIRE(site != nullptr);

    // 1. Click AI player 1's usual building -> opens iwBuilding
    gi->clickMapPoint(woodcutterPos);
    auto* bldWnd = dynamic_cast<iwBuilding*>(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(woodcutterPos)));
    BOOST_TEST_REQUIRE(bldWnd != nullptr);

    // 2. Click AI player 1's military building -> opens iwMilitaryBuilding
    gi->clickMapPoint(barracksPos);
    auto* milWnd =
      dynamic_cast<iwMilitaryBuilding*>(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(barracksPos)));
    BOOST_TEST_REQUIRE(milWnd != nullptr);

    // 3. Click AI player 1's building site -> opens iwBuildingSite
    gi->clickMapPoint(sitePos);
    auto* siteWnd =
      dynamic_cast<iwBuildingSite*>(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(sitePos)));
    BOOST_TEST_REQUIRE(siteWnd != nullptr);

    // 4. Click AI player 1's HQ -> opens iwHQ AND iwInventory directly next to it
    gi->clickMapPoint(p1HqPos, Position(200, 300));
    auto* hqWnd = dynamic_cast<iwHQ*>(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(p1HqPos)));
    auto* invWnd = dynamic_cast<iwInventory*>(WINDOWMANAGER.findNonModalWindow(CGI_AI_INVENTORY + 1));
    BOOST_TEST_REQUIRE(hqWnd != nullptr);
    BOOST_TEST_REQUIRE(invWnd != nullptr);
    // Placed directly to the right of HQ window without overlapping
    BOOST_TEST(invWnd->getPos().y == hqWnd->getPos().y);
    BOOST_TEST(invWnd->getPos().x == hqWnd->getPos().x + static_cast<int>(hqWnd->getSize().x) + 2 * IngameWindow::borderSize.x);

    // Also test near right screen edge (800x600): inventory flips cleanly to the left of HQ window
    hqWnd->close();
    invWnd->close();
    WINDOWMANAGER.draw();
    gi->clickMapPoint(p1HqPos, Position(790, 300));
    hqWnd = dynamic_cast<iwHQ*>(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(p1HqPos)));
    invWnd = dynamic_cast<iwInventory*>(WINDOWMANAGER.findNonModalWindow(CGI_AI_INVENTORY + 1));
    BOOST_TEST_REQUIRE(hqWnd != nullptr);
    BOOST_TEST_REQUIRE(invWnd != nullptr);
    BOOST_TEST(invWnd->getPos().y == hqWnd->getPos().y);
    BOOST_TEST(invWnd->getPos().x + static_cast<int>(invWnd->getSize().x) <= hqWnd->getPos().x);

    // 5. All windows close normally (right-click & Escape)
    const DrawPoint invCenter = invWnd->getPos() + DrawPoint(invWnd->getSize()) / 2;
    MouseCoords rightClick(invCenter);
    rightClick.rdown = true;
    WINDOWMANAGER.msgRightDown(rightClick);
    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.findNonModalWindow(CGI_AI_INVENTORY + 1) == nullptr);

    KeyEvent escKey;
    escKey.kt = KeyType::Escape;
    WINDOWMANAGER.msgKeyDown(escKey);
    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(p1HqPos)) == nullptr);

    // 6. Destroying an inspected AI building automatically closes its open window (no dangling pointer)
    world.getNotifications().publish(BuildingNote(BuildingNote::Destroyed, 1, woodcutterPos, BuildingType::Woodcutter));
    WINDOWMANAGER.draw();
    BOOST_TEST(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(woodcutterPos)) == nullptr);
}

BOOST_FIXTURE_TEST_CASE(AIOnlyBuildingWindowsAreStrictlyReadOnly, AIOnlyInspectFixture)
{
    const MapPoint p1HqPos = world.getPlayer(1).getHQPos();
    const MapPoint woodcutterPos = world.getNeighbour(p1HqPos, Direction::West);
    const MapPoint barracksPos = world.getNeighbour(world.getNeighbour(p1HqPos, Direction::East), Direction::East);
    const MapPoint sitePos = world.getNeighbour(world.getNeighbour(p1HqPos, Direction::West), Direction::West);

    auto* hq = world.getSpecObj<nobHQ>(p1HqPos);
    auto* woodcutter =
      dynamic_cast<nobUsual*>(BuildingFactory::createBuilding(world, BuildingType::Woodcutter, woodcutterPos, 1, Nation::Romans));
    auto* barracks =
      dynamic_cast<nobMilitary*>(BuildingFactory::createBuilding(world, BuildingType::Barracks, barracksPos, 1, Nation::Romans));
    world.SetBuildingSite(BuildingType::Sawmill, sitePos, 1);
    auto* site = world.getSpecObj<noBuildingSite>(sitePos);

    RecordingGCFactory gcFactory;
    GameWorldView& view = gi->getViewMutable();

    // Usual building: demolish (5) and production toggle (6) must do nothing
    {
        iwBuilding wnd(view, gcFactory, woodcutter);
        Window& baseWnd = wnd;
        const bool wasDisabled = woodcutter->isProductionDisabledVirtual();
        baseWnd.msgButtonClick(5);
        baseWnd.msgButtonClick(6);
        BOOST_TEST(!wnd.shouldBeClosed());
        BOOST_TEST(woodcutter->isProductionDisabledVirtual() == wasDisabled);
        BOOST_TEST(gcFactory.count == 0u);
    }

    // Building site: demolish (3) must do nothing
    {
        iwBuildingSite wnd(view, site);
        Window& baseWnd = wnd;
        baseWnd.msgButtonClick(3);
        BOOST_TEST(!wnd.shouldBeClosed());
        BOOST_TEST(gcFactory.count == 0u);
    }

    // Military building: demolish (5), gold toggle (6), send home (10) must do nothing
    {
        iwMilitaryBuilding wnd(view, gcFactory, barracks);
        Window& baseWnd = wnd;
        const bool wasGoldDisabled = barracks->isGoldDisabledVirtual();
        baseWnd.msgButtonClick(5);
        baseWnd.msgButtonClick(6);
        baseWnd.msgButtonClick(10);
        BOOST_TEST(!wnd.shouldBeClosed());
        BOOST_TEST(barracks->isGoldDisabledVirtual() == wasGoldDisabled);
        BOOST_TEST(gcFactory.count == 0u);
    }

    // HQ / Warehouse: ware toggle (group 100, ctrl 100), select all (17), reserve +/- (group 102)
    {
        iwHQ wnd(view, gcFactory, hq);
        Window& baseWnd = wnd;
        const InventorySetting beforeSetting = hq->getInventorySettingVisual(GoodType::Wood);
        const unsigned beforeReserve = *hq->getReserveClaimedVisualPointer(0);
        baseWnd.msgGroupButtonClick(100, 100); // warePageID=100, GoodType::Wood (0) -> ctrl 100
        baseWnd.msgButtonClick(17);            // ID_SELECT_ALL
        baseWnd.msgGroupButtonClick(102, 16);  // grpIdReserve=102, plus rank 0
        BOOST_TEST(!wnd.shouldBeClosed());
        BOOST_TEST((hq->getInventorySettingVisual(GoodType::Wood) == beforeSetting));
        BOOST_TEST(*hq->getReserveClaimedVisualPointer(0) == beforeReserve);
        BOOST_TEST(gcFactory.count == 0u);
    }
}

BOOST_FIXTURE_TEST_CASE(HumanPlayerPreventsInspectingOpponentBuildings, AIOnlyInspectFixture)
{
    // Make player 0 human -> anti-cheat must prevent inspecting player 1's buildings/HQ
    world.getPlayer(0).ps = PlayerState::Occupied;

    const MapPoint p1HqPos = world.getPlayer(1).getHQPos();
    const MapPoint woodcutterPos = world.getNeighbour(p1HqPos, Direction::West);
    BuildingFactory::createBuilding(world, BuildingType::Woodcutter, woodcutterPos, 1, Nation::Romans);

    gi->clickMapPoint(woodcutterPos);
    BOOST_TEST(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(woodcutterPos)) == nullptr);

    gi->clickMapPoint(p1HqPos);
    BOOST_TEST(WINDOWMANAGER.findNonModalWindow(CGI_BUILDING + MapBase::createGUIID(p1HqPos)) == nullptr);
    BOOST_TEST(WINDOWMANAGER.findNonModalWindow(CGI_AI_INVENTORY + 1) == nullptr);
}

BOOST_AUTO_TEST_SUITE_END()
