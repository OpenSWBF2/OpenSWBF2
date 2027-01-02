#include "unit/galactic_testing.h"

#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "Battlefront2/Source/FocLua.h"
#include "Battlefront2/Source/FocLuaContrast.h"
#include "Battlefront2/Source/FocLuaObjects.h"
#include "Battlefront2/Source/FocLuaPlans.h"
#include "EawFL/EawCore.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAiRoutes.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticCovert.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticVictory.h"

using namespace GalacticTesting;

namespace
{
const unsigned int kLong = 3000;

class PlanHost
{
public:
    explicit PlanHost(unsigned int uPlayers)
    {
        REQUIRE(FocLua::Open());
        FocLuaContrast::Load();
        REQUIRE(FocLuaPlans::Open(&GalacticSim::Start()));
        REQUIRE(GalacticAiData::AiPlayers() == uPlayers);
    }

    ~PlanHost()
    {
        FocLuaPlans::Close();
        FocLua::Close();
        EawSetLogSink(0);
    }
};

void QuietStore(Overlay& kOverlay)
{
    kOverlay.Write("GalacticFreeStore.lua", "function Base_Definitions() end function main() end\n",
                   "Scripts\\FreeStore");
}

void MagicPlan(Overlay& kOverlay, const std::string& sUnits, const std::string& sRest)
{
    kOverlay.NoAttacks();
    kOverlay.Write("BuildEconomicStructurePlan.lua",
                   "require('pgevents')\nfunction Definitions()\n"
                   "Category = 'Build_Economic_Structure'\nIgnoreTarget = true\n"
                   "AllowFreeStoreUnits = false\nMagicPlan = true\nMagicPlanStealing = false\n"
                   "TaskForce = { { 'StructureForce', 'DenyHeroAttach', '" +
                       sUnits + "' } } end\n" + sRest,
                   "Scripts\\AI");
}

const char* const kpcWaits = "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
                             "local block = StructureForce.Produce_Force(Target)\n"
                             "while true do coroutine.yield(true) end end\n";

const GalacticAiGoals::Goal* ArmedPlan(int iPlayer)
{
    for (unsigned int i = 0; i < GalacticAiGoals::Active(iPlayer); ++i)
    {
        const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt(iPlayer, i);
        if (kGoal.bRunning && !kGoal.bExited && GalacticAiBuild::FleetOf(kGoal.uSerial, 0) >= 0)
        {
            return &kGoal;
        }
    }
    return 0;
}

const GalacticAiGoals::Goal& AwaitForce(int iPlayer)
{
    for (unsigned int i = 0; i < 600 && !ArmedPlan(iPlayer); ++i)
    {
        Step();
    }
    REQUIRE(ArmedPlan(iPlayer));
    return *ArmedPlan(iPlayer);
}

float FreeWay(unsigned int uPlanet, void*)
{
    return GalacticPaths::Restricted(uPlanet) ? -1.0f : 0.0f;
}

unsigned int WayOf(unsigned int uFrom, unsigned int uNodes, unsigned int* auPath)
{
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        if (GalacticPaths::FindPath(uFrom, p, 0, FreeWay, 0, auPath, GalacticFleets::kMaxPath) == uNodes)
        {
            return uNodes;
        }
    }
    return 0;
}

void Vacate(unsigned int uPlanet, int iOwner)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticSim::ObjectAt(i).bAlive && GalacticSim::ObjectAt(i).uPlanet == uPlanet)
        {
            if (GalacticFleets::FleetOf(i) >= 0)
            {
                GalacticFleets::Remove((unsigned int)GalacticFleets::FleetOf(i), i);
            }
            GalacticSim::Retire(i);
        }
    }
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    kPlanet.iOwner = iOwner;
    kPlanet.iBaseOwner = -1;
    kPlanet.iStationLevel = 0;
    kPlanet.iStationOwner = -1;
    kPlanet.uStation = FocDatabase::kNone;
    GalacticFleets::Sweep();
}

const GalacticFleets::Fleet& FleetAt(unsigned int uFleet)
{
    return GalacticFleets::At(uFleet);
}
}

TEST_CASE_NAMED(FGalacticAiWarBribe, "Unit::GalacticAiWar::A bribed trip is paid at each planet", "[EngineFilter]")
{
    const float fCheap = 15.0f;
    const float fDear = 30.0f;
    const float fStart = 1000.0f;
    Overlay kOverlay;
    QuietStore(kOverlay);
    MagicPlan(kOverlay, "Crusader_Gunship = 1", kpcWaits);
    const Difficulty kDifficulty(1);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    GalacticAiData::SeatForTests((int)uZann, "BasicRebel");
    PlanHost kHost(2);
    const GalacticAiGoals::Goal& kGoal = AwaitForce((int)uZann);
    const unsigned int uFleet = (unsigned int)GalacticAiBuild::FleetOf(kGoal.uSerial, 0);
    const unsigned int uFrom = FleetAt(uFleet).uPlanet;
    unsigned int auPath[GalacticFleets::kMaxPath];
    REQUIRE(WayOf(uFrom, 4, auPath) == 4);
    Vacate(auPath[1], (int)uEmpire);
    Vacate(auPath[2], (int)uRebel);
    Vacate(auPath[3], (int)uEmpire);
    Place(auPath[1], uEmpire, "Tartan_Patrol_Cruiser");
    Place(auPath[2], uRebel, "Corellian_Corvette");
    Place(auPath[3], uEmpire, "Tartan_Patrol_Cruiser");
    REQUIRE(GalacticFleets::Occupier(auPath[1]) == (int)uEmpire);
    REQUIRE(GalacticFleets::Occupier(auPath[2]) == (int)uRebel);
    SetCredits(uEmpire, fStart);
    SetCredits(uRebel, fStart);
    const unsigned int uBribes = GalacticFleets::Bribes();
    const auto fnGo = [&]() {
        return GalacticAiMoves::Order((int)uZann, uFleet, auPath[3], GalacticAiData::kReachAny, kGoal.uSerial, 0);
    };
    const auto fnArrive = [&](unsigned int uPlanet) {
        for (unsigned int i = 0; i < kLong && FleetAt(uFleet).uPlanet != uPlanet && FleetAt(uFleet).bAlive; ++i)
        {
            Step();
        }
        REQUIRE(FleetAt(uFleet).uPlanet == uPlanet);
    };
    const auto fnPay = [&](unsigned int uCount, float fToll) {
        for (unsigned int i = 0; i < kLong && GalacticFleets::Bribes() < uBribes + uCount; ++i)
        {
            SetCredits(uZann, fStart);
            SetCredits(uEmpire, fStart);
            SetCredits(uRebel, fStart);
            Step();
        }
        REQUIRE(GalacticFleets::Bribes() == uBribes + uCount);
        CHECK(GalacticFleets::BribeAt(uBribes + uCount - 1).fTotal == fToll);
        CHECK(Credits(uZann) <= fStart - fToll);
        CHECK(Credits(uEmpire) <= fStart);
        CHECK(Credits(uRebel) <= fStart);
    };
    const unsigned int uRecords = GalacticConflicts::Records();
    const unsigned int uShip = FleetAt(uFleet).uHead;
    const auto fnFought = [&](unsigned int uPlanet) {
        bool bFought = false;
        for (unsigned int r = uRecords; r < GalacticConflicts::Records(); ++r)
        {
            const GalacticConflicts::BattleRecord& kRecord = GalacticConflicts::RecordAt(r);
            for (unsigned int c = 0; c < kRecord.kBattle.uCount; ++c)
            {
                bFought = bFought || (kRecord.uPlanet == uPlanet && kRecord.kBattle.akAll[c].uObject == uShip);
            }
        }
        return bFought;
    };
    SUBCASE("each contested planet on the way is paid on arrival")
    {
        SetCredits(uZann, fStart);
        const unsigned int uBlock = fnGo();
        REQUIRE(GalacticAiMoves::Find(uBlock));
        CHECK(!GalacticAiMoves::Find(uBlock)->bFinished);
        CHECK(FleetAt(uFleet).bOnLeg);
        CHECK(FleetAt(uFleet).uPath == 2);
        CHECK(Credits(uZann) == fStart);
        fnPay(1, fCheap);
        fnPay(2, fDear);
        fnArrive(auPath[3]);
        Step(30);
        CHECK(!fnFought(auPath[1]));
        CHECK(!fnFought(auPath[2]));
        CHECK(fnFought(auPath[3]));
        CHECK(GalacticFleets::Bribes() == uBribes + 2);
    }
    SUBCASE("a fleet that is one credit short stays and fights")
    {
        REQUIRE(GalacticAiMoves::Find(fnGo()));
        fnPay(1, fCheap);
        for (unsigned int i = 0; i < kLong && FleetAt(uFleet).uPlanet != auPath[2]; ++i)
        {
            SetCredits(uZann, fDear - 1.0f);
            Step();
        }
        CHECK(!fnFought(auPath[1]));
        Step(3);
        CHECK(fnFought(auPath[2]));
        CHECK(GalacticFleets::Bribes() == uBribes + 1);
    }
}

namespace
{
struct Trip
{
    unsigned int uUnit;
    unsigned int uFleet;
    unsigned int auPath[GalacticFleets::kMaxPath];
};

bool FindTrip(int iPlayer, unsigned int uNodes, Trip* pOut)
{
    for (unsigned int i = 0; i < GalacticSim::Planets() * GalacticSim::Planets(); ++i)
    {
        const unsigned int uFrom = i / GalacticSim::Planets();
        const unsigned int uTo = i % GalacticSim::Planets();
        const GalacticAiRoutes::Route kRoute = GalacticAiRoutes::Find(iPlayer, uFrom, uTo);
        if (GalacticSim::Planet(uFrom).iOwner == iPlayer && kRoute.bFound && kRoute.fThreat <= 0.0f &&
            GalacticAiRoutes::Path(iPlayer, uFrom, uTo, pOut->auPath, GalacticFleets::kMaxPath) == uNodes)
        {
            return true;
        }
    }
    return false;
}

void AwaitStop(unsigned int uFleet)
{
    for (unsigned int i = 0; i < kLong && GalacticAiMoves::Tracks(uFleet); ++i)
    {
        Step();
    }
}
}

TEST_CASE_NAMED(FGalacticAiWarIdle, "Unit::GalacticAiWar::An idle unit follows the safe cached route", "[EngineFilter]")
{
    Overlay kOverlay;
    QuietStore(kOverlay);
    MagicPlan(kOverlay, "Star_Destroyer = 1", "function StructureForce_Thread() end\n");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const int iEmpire = (int)PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    PlanHost kHost(2);
    Step(3);
    Trip kTrip;
    REQUIRE(FindTrip(iEmpire, 3, &kTrip));
    const unsigned int uMiddle = kTrip.auPath[1];
    const unsigned int uTo = kTrip.auPath[2];
    const auto fnPlace = [&]() {
        kTrip.uUnit = Place(kTrip.auPath[0], (unsigned int)iEmpire, "Star_Destroyer");
        kTrip.uFleet = Detach(kTrip.uUnit);
        Step(3);
        return GalacticAiBuild::Redeploy(iEmpire, kTrip.uUnit, uTo);
    };
    SUBCASE("it crosses a neutral planet")
    {
        Vacate(uMiddle, -1);
        Step(100);
        REQUIRE(GalacticAiRoutes::Find(iEmpire, kTrip.auPath[0], uTo).fThreat <= 0.0f);
        REQUIRE(fnPlace());
        CHECK(GalacticAiBuild::InTransit(kTrip.uUnit));
        AwaitStop((unsigned int)GalacticFleets::FleetOf(kTrip.uUnit));
        CHECK(GalacticSim::ObjectAt(kTrip.uUnit).uPlanet == uTo);
        CHECK(!GalacticAiBuild::InTransit(kTrip.uUnit));
    }
    SUBCASE("it stays while the route is not safe")
    {
        Vacate(uTo, (int)uRebel);
        for (unsigned int i = 0; i < 6; ++i)
        {
            Place(uTo, uRebel, "Calamari_Cruiser");
        }
        Step(100);
        REQUIRE(GalacticAiRoutes::Find(iEmpire, kTrip.auPath[0], uTo).fThreat > 0.0f);
        CHECK(fnPlace());
        Step(6);
        CHECK(GalacticSim::ObjectAt(kTrip.uUnit).uPlanet == kTrip.auPath[0]);
        CHECK(!GalacticAiBuild::InTransit(kTrip.uUnit));
    }
    SUBCASE("it stops before a planet that an enemy holds in orbit")
    {
        REQUIRE(fnPlace());
        const unsigned int uFleet = (unsigned int)GalacticFleets::FleetOf(kTrip.uUnit);
        REQUIRE(FleetAt(uFleet).bOnLeg);
        Vacate(uTo, (int)uRebel);
        Place(uTo, uRebel, "Corellian_Corvette");
        REQUIRE(GalacticFleets::Occupier(uTo) == (int)uRebel);
        AwaitStop(uFleet);
        CHECK(GalacticSim::ObjectAt(kTrip.uUnit).uPlanet == uMiddle);
        CHECK(!GalacticAiBuild::InTransit(kTrip.uUnit));
    }
    SUBCASE("on its last leg it arrives and fights")
    {
        REQUIRE(fnPlace());
        const unsigned int uFleet = (unsigned int)GalacticFleets::FleetOf(kTrip.uUnit);
        for (unsigned int i = 0; i < kLong && !(FleetAt(uFleet).bOnLeg && FleetAt(uFleet).uTo == uTo); ++i)
        {
            Step();
        }
        REQUIRE(FleetAt(uFleet).uTo == uTo);
        const unsigned int uRecords = GalacticConflicts::Records();
        Vacate(uTo, (int)uRebel);
        Place(uTo, uRebel, "Corellian_Corvette");
        for (unsigned int i = 0; i < kLong && GalacticConflicts::Records() == uRecords; ++i)
        {
            Step();
        }
        REQUIRE(GalacticConflicts::Records() > uRecords);
        CHECK(GalacticConflicts::RecordAt(uRecords).uPlanet == uTo);
    }
}

namespace
{
const char* const kpcMarch = "events = ''\n"
                             "function Say(s) events = events .. s .. ' ' end\n"
                             "function Note(s) Say(s) GlobalValue.Set(key, events) end\n"
                             "function StructureForce_Space_Conflict_Begin(tf) Note('begin') end\n"
                             "function StructureForce_Space_Conflict_End(tf) Note('end') end\n"
                             "function StructureForce_Ground_Conflict_Begin(tf) Note('ground') end\n"
                             "function StructureForce_Unit_Destroyed(tf) Note('lost') end\n"
                             "function StructureForce_No_Units_Remaining(tf) Note('none') end\n"
                             "function StructureForce_Original_Target_Owner_Changed(tf, old, new)\n"
                             "Note((old and old.Get_Faction_Name() or 'none') .. '>' .. (new and new.Get_Faction_Name() or 'none')) end\n"
                             "function StructureForce_Original_Target_Destroyed(tf) Note('target') ScriptExit() end\n"
                             "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
                             "key = Target.Get_Type().Get_Name()\n"
                             "local block = StructureForce.Produce_Force(Target)\n"
                             "while not GlobalValue.Get('GO' .. key) do coroutine.yield(true) end\n"
                             "block = StructureForce.Move_To(FindPlanet(GlobalValue.Get('GO' .. key)))\n"
                             "while not block.IsFinished() do coroutine.yield(true) end\n"
                             "Note('done')\n"
                             "while true do coroutine.yield(true) end end\n";

const char* const kpcCase = "function Go() GlobalValue.Set('GO' .. place.Get_Type().Get_Name(), dest) end\n"
                            "function Dest() dest = place.Get_Type().Get_Name() end\n"
                            "function Read() text = GlobalValue.Get(place.Get_Type().Get_Name()) or '' end\n";

int SetPlace(FocLua_State* L)
{
    FocLuaPlans::SetGlobal(L, "place", FocLuaObjects::kPlanet, *static_cast<const unsigned int*>(FocLua::HostData()));
    return 0;
}

void Ask(int iCase, unsigned int uPlanet, const char* pcFunction)
{
    REQUIRE(FocLua::CallHost(iCase, "place", SetPlace, &uPlanet).iStatus == 0);
    REQUIRE(FocLua::CallGlobal(iCase, pcFunction).iStatus == 0);
}

int ReadText(FocLua_State* L)
{
    FocLua::Api().pushstring(L, "text");
    FocLua::Api().rawget(L, FOCLUA_GLOBALSINDEX);
    const char* const pcText = FocLua::Api().tostring(L, -1);
    *static_cast<std::string*>(FocLua::HostData()) = pcText ? pcText : "";
    return 0;
}

std::string Heard(int iCase, unsigned int uTarget)
{
    std::string sText;
    Ask(iCase, uTarget, "Read");
    REQUIRE(FocLua::ReadHost(iCase, "text", ReadText, &sText).iStatus == 0);
    return sText;
}

void Send(int iCase, unsigned int uTarget, unsigned int uTo)
{
    Ask(iCase, uTo, "Dest");
    Ask(iCase, uTarget, "Go");
}

void Play(unsigned int uFrames = 1)
{
    for (unsigned int i = 0; i < uFrames; ++i)
    {
        Step();
        while (GalacticConflicts::Summaries())
        {
            const unsigned int uBattle = GalacticConflicts::SummaryAt(0).uSerial;
            GalacticConflicts::ReadLosses(uBattle);
            GalacticConflicts::SummaryClosed(uBattle);
        }
    }
}

template <typename Fn>
bool PlayTo(Fn fnDone)
{
    for (unsigned int i = 0; i < kLong && !fnDone(); ++i)
    {
        Play();
    }
    return fnDone();
}

void Escort(unsigned int uFleet, unsigned int uShips, const char* pcShip = "Star_Destroyer")
{
    for (unsigned int i = 0; i < uShips; ++i)
    {
        const unsigned int uShip = Place(FleetAt(uFleet).uPlanet, (unsigned int)FleetAt(uFleet).iOwner, pcShip);
        const int iOwn = GalacticFleets::FleetOf(uShip);
        REQUIRE((iOwn == (int)uFleet || GalacticFleets::Transfer(FleetAt(uFleet).iOwner, uShip, (int)uFleet, 0)));
    }
}
}

TEST_CASE_NAMED(FGalacticAiWarBattle, "Unit::GalacticAiWar::A task force goes on after a won battle", "[EngineFilter]")
{
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcCase, "Scripts\\AI");
    MagicPlan(kOverlay, "Tartan_Patrol_Cruiser = 1", kpcMarch);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    PlanHost kHost(2);
    int iCase = 0;
    unsigned int uStep = 0;
    REQUIRE(FocLuaPlans::Prepare("T_CASE", FocLua::kKindPlan, (int)uEmpire, 0, &iCase, &uStep) ==
            GalacticAi::kAnswerDone);
    const GalacticAiGoals::Goal& kGoal = AwaitForce((int)uEmpire);
    const unsigned int uTarget = (unsigned int)kGoal.iTarget;
    const unsigned int uSerial = kGoal.uSerial;
    const unsigned int uFleet = (unsigned int)GalacticAiBuild::FleetOf(uSerial, 0);
    Play(3);
    unsigned int auPath[GalacticFleets::kMaxPath];
    REQUIRE(WayOf(FleetAt(uFleet).uPlanet, 3, auPath) == 3);
    const unsigned int uMiddle = auPath[1];
    const unsigned int uTo = auPath[2];
    const auto fnMarch = [&]() {
        Vacate(uMiddle, -1);
        Vacate(uTo, (int)uEmpire);
        Send(iCase, uTarget, uTo);
        REQUIRE(PlayTo([&] { return FleetAt(uFleet).bOnLeg; }));
        CHECK(FleetAt(uFleet).uPath == 2);
    };
    const auto fnSecond = [&]() -> const GalacticAiGoals::Goal* {
        for (unsigned int i = 0; i < GalacticAiGoals::Active((int)uEmpire); ++i)
        {
            const GalacticAiGoals::Goal& kOther = GalacticAiGoals::ActiveAt((int)uEmpire, i);
            const int iFleet = kOther.bRunning && kOther.uSerial != uSerial ? GalacticAiBuild::FleetOf(kOther.uSerial, 0) : -1;
            if (iFleet >= 0 && FleetAt((unsigned int)iFleet).uPlanet != uMiddle &&
                FleetAt((unsigned int)iFleet).uPlanet != uTo)
            {
                return &kOther;
            }
        }
        return 0;
    };
    SUBCASE("it waits for the end of the battle and then arrives")
    {
        Escort(uFleet, 3);
        fnMarch();
        REQUIRE(PlayTo([&] { return fnSecond() != 0; }));
        const unsigned int uOther = fnSecond()->uSerial;
        const unsigned int uOtherFleet = (unsigned int)GalacticAiBuild::FleetOf(uOther, 0);
        unsigned int auOther[GalacticFleets::kMaxPath];
        REQUIRE(WayOf(FleetAt(uOtherFleet).uPlanet, 2, auOther) == 2);
        Place(uMiddle, uRebel, "Corellian_Corvette");
        REQUIRE(PlayTo([] { return GalacticConflicts::AnyOpen(); }));
        CHECK(FleetAt(uFleet).uPlanet == uMiddle);
        const unsigned int uBlock =
            GalacticAiMoves::Order((int)uEmpire, uOtherFleet, auOther[1], GalacticAiData::kReachAny, uOther, 0);
        REQUIRE(GalacticAiMoves::Find(uBlock));
        CHECK(!FleetAt(uOtherFleet).bOnLeg);
        CHECK(!GalacticAiMoves::Find(uBlock)->bFinished);
        bool bEarly = false;
        REQUIRE(PlayTo([&] {
            const bool bOpen = GalacticConflicts::AnyOpen();
            bEarly = bEarly || (bOpen && (FleetAt(uFleet).bOnLeg || FleetAt(uOtherFleet).bOnLeg));
            return !bOpen;
        }));
        CHECK(!bEarly);
        CHECK(Heard(iCase, uTarget) == "begin end ");
        Play(6);
        CHECK(FleetAt(uOtherFleet).bOnLeg);
        CHECK(FleetAt(uFleet).bOnLeg);
        CHECK(FleetAt(uFleet).uTo == uTo);
        REQUIRE(PlayTo([&] { return !FleetAt(uFleet).bOnLeg; }));
        Play(9);
        CHECK(FleetAt(uFleet).uPlanet == uTo);
        CHECK(Heard(iCase, uTarget) == "begin end done ");
    }
    SUBCASE("a retreat ends the move")
    {
        const unsigned int uOwn = FleetAt(uFleet).uHead;
        Escort(uFleet, 18, "Tartan_Patrol_Cruiser");
        fnMarch();
        for (unsigned int i = 0; i < 6; ++i)
        {
            Place(uMiddle, uRebel, "Calamari_Cruiser");
        }
        const unsigned int uRecords = GalacticConflicts::Records();
        REQUIRE(PlayTo([&] { return GalacticConflicts::Records() > uRecords; }));
        REQUIRE(GalacticConflicts::RecordAt(uRecords).iRetreating == (int)uEmpire);
        const GalacticConflicts::BattleRecord& kRecord = GalacticConflicts::RecordAt(uRecords);
        const unsigned int uSide = kRecord.kBattle.aiOwner[0] == (int)uEmpire ? 0 : 1;
        const GalacticAutoResolve::SideResult& kSide = kRecord.kResult.akSide[uSide];
        REQUIRE(kSide.uAlive < kSide.uCount);
        CHECK(GalacticAiSelect::Get_Survival_Rate((int)uEmpire, TypeOf("Tartan_Patrol_Cruiser")) ==
              (float)kSide.uAlive / (float)kSide.uCount);
        const std::string sHeard = GalacticSim::ObjectAt(uOwn).bAlive ? "begin none end " : "begin lost none end ";
        CHECK(Heard(iCase, uTarget) == sHeard);
        REQUIRE(FleetAt(uFleet).bOnLeg);
        const unsigned int uBack = FleetAt(uFleet).uTo;
        CHECK(uBack != uTo);
        REQUIRE(PlayTo([&] { return !FleetAt(uFleet).bOnLeg; }));
        Play(30);
        CHECK(FleetAt(uFleet).uPlanet == uBack);
        CHECK(!FleetAt(uFleet).bOnLeg);
        CHECK(Heard(iCase, uTarget) == sHeard + "done ");
    }
    SUBCASE("a force that waits beside a new enemy gets its own battle")
    {
        REQUIRE(PlayTo([&] { return fnSecond() != 0; }));
        const unsigned int uOther = fnSecond()->uSerial;
        const unsigned int uOtherFleet = (unsigned int)GalacticAiBuild::FleetOf(uOther, 0);
        const unsigned int uBeside = FleetAt(uOtherFleet).uPlanet;
        Escort(uFleet, 3);
        fnMarch();
        Place(uMiddle, uRebel, "Corellian_Corvette");
        REQUIRE(PlayTo([] { return GalacticConflicts::AnyOpen(); }));
        const unsigned int uHostile = Detach(Place(uBeside, uEmpire, "Tartan_Patrol_Cruiser"));
        GalacticFleets::Edit(uHostile).iOwner = (int)uRebel;
        GalacticSim::EditObject(FleetAt(uHostile).uHead).iOwner = (int)uRebel;
        REQUIRE(!GalacticConflicts::Queued(uBeside));
        GalacticAiMoves::Order((int)uEmpire, uOtherFleet, uTo, GalacticAiData::kReachAny, uOther, 0);
        CHECK(GalacticConflicts::Queued(uBeside));
    }
    SUBCASE("an enemy that takes no part in battles holds nobody up")
    {
        fnMarch();
        const unsigned int uIdle = Detach(Place(uTo, uEmpire, "Tartan_Patrol_Cruiser"));
        GalacticFleets::Edit(uIdle).iOwner = (int)uRebel;
        GalacticSim::SimObject& kIdle = GalacticSim::EditObject(FleetAt(uIdle).uHead);
        kIdle.iOwner = (int)uRebel;
        kIdle.uType = FocDatabase::Find(FocDatabase::GameObjects, "Non_Combat_Gallofree");
        REQUIRE(kIdle.uType != FocDatabase::kNone);
        REQUIRE(PlayTo([&] { return FleetAt(uFleet).uPlanet == uTo; }));
        unsigned int uOpen = 0;
        for (unsigned int i = 0; i < 60; ++i)
        {
            Play(1);
            uOpen += GalacticConflicts::Queued(uTo) ? 1 : 0;
        }
        CHECK(uOpen < 6);
        CHECK(Heard(iCase, uTarget).find("done ") != std::string::npos);
    }
    SUBCASE("losses and target changes reach the plan")
    {
        GalacticPolitics::ForceOwner(uTarget, (int)uRebel, 100.0f);
        Play(2);
        const std::string sOwners = Heard(iCase, uTarget);
        CHECK(sOwners.find("EMPIRE>REBEL ") == 0);
        unsigned int uUnit = 0;
        REQUIRE(GalacticAiBuild::Members(uSerial, 0, &uUnit, 1) == 1);
        GalacticFleets::Remove(uFleet, uUnit);
        GalacticSim::Retire(uUnit);
        Play(2);
        CHECK(Heard(iCase, uTarget) == sOwners + "lost none ");
        GalacticDestruction::DestroyPlanet(uTarget, (int)uEmpire);
        Play(6);
        CHECK(Heard(iCase, uTarget) == sOwners + "lost none target ");
        CHECK((!GalacticAiGoals::Find(uSerial) || GalacticAiGoals::Find(uSerial)->bFinished));
    }
}

namespace
{
const char* const kpcDrill = "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
                             "key = Target.Get_Type().Get_Name()\n"
                             "local block = StructureForce.Produce_Force(Target)\n"
                             "local seen = 0\n"
                             "while true do\n"
                             "local turn = GlobalValue.Get('TURN' .. key) or 0\n"
                             "if turn ~= seen then seen = turn\n"
                             "local act = StructureForce[GlobalValue.Get('GO' .. key)]()\n"
                             "local said = 'none'\n"
                             "if act then said = (act.IsFinished() and 'ended' or 'open') .. (act.Result() and ' fleet' or '') end\n"
                             "GlobalValue.Set(key, said .. turn) end\n"
                             "coroutine.yield(true) end end\n";

const char* const kpcOrders = "turn = 0\nfunction Order(word) turn = turn + 1\n"
                              "GlobalValue.Set('GO' .. place.Get_Type().Get_Name(), word)\n"
                              "GlobalValue.Set('TURN' .. place.Get_Type().Get_Name(), turn) end\n"
                              "function Launch() Order('Launch_Units') end\n"
                              "function Form() Order('Form_Units') end\n"
                              "function Land() Order('Land_Units') end\n"
                              "function Read() text = GlobalValue.Get(place.Get_Type().Get_Name()) or '' end\n";

int CaseScript(unsigned int uPlayer)
{
    int iCase = 0;
    unsigned int uStep = 0;
    REQUIRE(FocLuaPlans::Prepare("T_CASE", FocLua::kKindPlan, (int)uPlayer, 0, &iCase, &uStep) ==
            GalacticAi::kAnswerDone);
    return iCase;
}

void Erase(unsigned int uObject)
{
    if (GalacticFleets::FleetOf(uObject) >= 0)
    {
        GalacticFleets::Remove((unsigned int)GalacticFleets::FleetOf(uObject), uObject);
    }
    GalacticSim::Retire(uObject);
    GalacticFleets::Sweep();
}

unsigned int MembersOf(unsigned int uGoal, unsigned int* puOut, bool bJoined = true)
{
    return GalacticAiBuild::Members(uGoal, 0, puOut, GalacticAi::kMaxUnits, bJoined);
}
}

namespace
{
const char* const kpcInvade =
    "events = ''\n"
    "function Note(s) events = events .. s .. ' ' GlobalValue.Set(key, events) end\n"
    "function Owner() return dest.Get_Owner().Get_Faction_Name() end\n"
    "function Fire(when) if FIRE == when then StructureForce.Activate_Ability() end end\n"
    "function StructureForce_Ground_Conflict_Begin(tf) Note('begin') Fire('begin') end\n"
    "function StructureForce_Ground_Conflict_End(tf) Note('end:' .. Owner()) Fire('end') end\n"
    "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
    "key = Target.Get_Type().Get_Name()\n"
    "local block = StructureForce.Produce_Force(Target)\n"
    "while not GlobalValue.Get('GO' .. key) do PumpEvents() coroutine.yield(true) end\n"
    "dest = FindPlanet(GlobalValue.Get('GO' .. key))\n"
    "if LAUNCH then StructureForce.Launch_Units() StructureForce.Form_Units() end\n"
    "block = StructureForce.Move_To(dest)\n"
    "while not block.IsFinished() do PumpEvents() coroutine.yield(true) end\n"
    "block = StructureForce.Invade()\n"
    "if not block then Note('none') else\n"
    "Note(tostring(block.IsFinished()) .. ':' .. tostring(block.Result()))\n"
    "while not block.IsFinished() do PumpEvents() coroutine.yield(true) end\n"
    "Note('done:' .. tostring(block.Result())) end\n"
    "while true do PumpEvents() coroutine.yield(true) end end\n";
}

namespace
{
unsigned int Board(unsigned int uFleet, const char* pcType)
{
    const int iOwner = FleetAt(uFleet).iOwner;
    const unsigned int uUnit = Place(FleetAt(uFleet).uFrom, (unsigned int)iOwner, pcType);
    const int iOwn = GalacticFleets::Single(iOwner, uUnit);
    REQUIRE(iOwn >= 0);
    GalacticFleets::Remove((unsigned int)iOwn, uUnit);
    REQUIRE(GalacticFleets::Add(uFleet, uUnit));
    GalacticFleets::Sweep();
    return uUnit;
}
}

TEST_CASE_NAMED(FGalacticAiWarInvade, "Unit::GalacticAiWar::An invasion tells its end from its result", "[EngineFilter]")
{
    const char* pcSquad = "Imperial_Stormtrooper_Squad";
    const char* pcGuard = "Rebel_Infantry_Squad";
    bool bLaunch = true;
    bool bStays = false;
    bool bLifted = false;
    unsigned int uGuards = 0;
    unsigned int uExtra = 0;
    bool bOwn = false;
    bool bClosed = false;
    std::string sFire;
    std::string sEnd;
    SUBCASE("won")
    {
        uGuards = 1;
        uExtra = 4;
        sEnd = "false:false begin end:REBEL done:true ";
    }
    SUBCASE("lost")
    {
        uGuards = 10;
        sEnd = "false:false begin end:REBEL done:false ";
    }
    SUBCASE("undefended")
    {
        uExtra = 1;
        sEnd = "false:false done:true ";
    }
    SUBCASE("invaders who cannot fight on land")
    {
        pcSquad = "Fleet_Com_Empire_Team";
        uGuards = 1;
        uExtra = 1;
        bStays = true;
        sEnd = "false:false done:true ";
    }
    SUBCASE("only a hero who does not fight defends")
    {
        pcGuard = "Mon_Mothma_Team";
        uGuards = 1;
        bLifted = true;
        sEnd = "false:false done:true ";
    }
    SUBCASE("without transports")
    {
        bLaunch = false;
        sEnd = "none ";
    }
    SUBCASE("a closed surface")
    {
        bClosed = true;
        sEnd = "none ";
    }
    SUBCASE("its own planet")
    {
        bOwn = true;
        sEnd = "false:false ";
    }
    SUBCASE("the plan destroys the planet before the battle")
    {
        uGuards = 1;
        sFire = "begin";
        sEnd = "false:false begin done:false ";
    }
    SUBCASE("the plan destroys the planet after the battle")
    {
        uGuards = 1;
        sFire = "end";
        sEnd = "false:false begin end:REBEL done:false ";
    }
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcCase, "Scripts\\AI");
    MagicPlan(kOverlay, std::string(pcSquad) + " = 4', 'Tartan_Patrol_Cruiser = 1",
              std::string(bLaunch ? "LAUNCH = true\n" : "LAUNCH = false\n") + "FIRE = '" + sFire + "'\n" + kpcInvade);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    PlanHost kHost(2);
    const int iCase = CaseScript(uEmpire);
    const GalacticAiGoals::Goal& kGoal = AwaitForce((int)uEmpire);
    const unsigned int uTarget = (unsigned int)kGoal.iTarget;
    const unsigned int uFleet = (unsigned int)GalacticAiBuild::FleetOf(kGoal.uSerial, 0);
    unsigned int uTo = GalacticFleets::kNoPlanet;
    const GalacticPaths::Link* pLinks = 0;
    const unsigned int uLinks = GalacticPaths::Links(FleetAt(uFleet).uPlanet, &pLinks);
    for (unsigned int i = 0; i < uLinks; ++i)
    {
        uTo = GalacticFleets::SurfaceOpen(pLinks[i].uTo) ? pLinks[i].uTo : uTo;
    }
    REQUIRE(uTo != GalacticFleets::kNoPlanet);
    Vacate(uTo, (int)(bOwn ? uEmpire : uRebel));
    std::vector<unsigned int> kGuards;
    for (unsigned int i = 0; i < uGuards; ++i)
    {
        kGuards.push_back(Place(uTo, uRebel, pcGuard));
    }
    if (bClosed)
    {
        GalacticSim::EditPlanet(uTo).bDestroyed = true;
    }
    Send(iCase, uTarget, uTo);
    REQUIRE(PlayTo([&] { return FleetAt(uFleet).bOnLeg; }));
    std::vector<unsigned int> kExtra;
    for (unsigned int i = 0; i < uExtra; ++i)
    {
        kExtra.push_back(Board(uFleet, pcSquad));
    }
    if (!sFire.empty())
    {
        REQUIRE(PlayTo([&] { return !FleetAt(uFleet).bOnLeg; }));
        GalacticSim::EditObject(Board(uFleet, "Death_Star_II")).uPlanet = uTo;
    }
    const unsigned int uBattles = GalacticConflicts::Records();
    PlayTo([&] { return Heard(iCase, uTarget).size() >= sEnd.size(); });
    if (!sFire.empty())
    {
        Play(2);
        CHECK(Heard(iCase, uTarget) == sEnd);
        CHECK(GalacticSim::Planet(uTo).bDestroyed);
        CHECK(GalacticFleets::Landed(uTo) == 0);
        CHECK(GalacticConflicts::Records() == uBattles + (sFire == "end" ? 1 : 0));
        return;
    }
    for (const unsigned int uUnit : kExtra)
    {
        const GalacticSim::SimObject& kUnit = GalacticSim::ObjectAt(uUnit);
        CHECK(kUnit.bAlive);
        CHECK(kUnit.uKind == FocCampaign::kForceGarrison);
        CHECK(kUnit.uPlanet == uTo);
        CHECK(GalacticFleets::FleetOf(uUnit) < 0);
    }
    for (unsigned int i = 0; i < uGuards && (bStays || bLifted); ++i)
    {
        CHECK(GalacticSim::ObjectAt(kGuards[i]).bAlive);
        CHECK((GalacticFleets::FleetOf(kGuards[i]) >= 0) == bLifted);
    }
    const int iOwner = (int)(bOwn || (!bStays && sEnd.find("true") != std::string::npos) ? uEmpire : uRebel);
    PlayTo([&] { return bClosed || GalacticSim::Planet(uTo).iOwner == iOwner; });
    Play(60);
    CHECK(Heard(iCase, uTarget) == sEnd);
    CHECK((bClosed || GalacticSim::Planet(uTo).iOwner == iOwner));
}

TEST_CASE_NAMED(FGalacticAiWarLandings, "Unit::GalacticAiWar::Landings on held ground follow the program", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const int iEmpire = (int)PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uPlanet = PlanetOf("Anaxes");
    const auto fnLanded = [&](unsigned int uUnit) {
        const GalacticSim::SimObject& kUnit = GalacticSim::ObjectAt(uUnit);
        return kUnit.bAlive && kUnit.uKind == FocCampaign::kForceGarrison && kUnit.uPlanet == uPlanet &&
               GalacticFleets::FleetOf(uUnit) < 0;
    };
    SUBCASE("troops land beside foreign ones on their own planet")
    {
        Vacate(uPlanet, iEmpire);
        const unsigned int uFirst = Place(uPlanet, (unsigned int)iEmpire, "Fleet_Com_Empire_Team");
        const unsigned int uTeam = Place(uPlanet, (unsigned int)iEmpire, "Fleet_Com_Empire_Team");
        const unsigned int uFleet = Detach(uTeam);
        REQUIRE(GalacticFleets::LandObject(Detach(uFirst), uFirst, uPlanet));
        GalacticFleets::Sweep();
        const unsigned int uGuard = Place(uPlanet, uRebel, "Rebel_Infantry_Squad");
        const unsigned int uOther = Place(uPlanet, uRebel, "Rebel_Infantry_Squad");
        REQUIRE(fnLanded(uGuard));
        REQUIRE(fnLanded(uOther));
        const unsigned int uBattles = GalacticConflicts::Records();
        CHECK(GalacticFleets::Land(iEmpire, uFleet, uPlanet));
        Step(2);
        CHECK(fnLanded(uGuard));
        CHECK(fnLanded(uOther));
        CHECK(fnLanded(uTeam));
        CHECK(GalacticConflicts::Records() == uBattles);
        const unsigned int uNext = Detach(uTeam);
        CHECK(!GalacticConflicts::Admit(uPlanet, GalacticConflicts::kLand, GalacticConflicts::kLanding, iEmpire, uNext));
    }
    bool bRaid = false;
    bool bTwo = false;
    SUBCASE("two fleets of one player take their turns")
    {
        bTwo = true;
    }
    SUBCASE("two raids of one player take their turns")
    {
        bTwo = true;
        bRaid = true;
    }
    if (!bTwo)
    {
        return;
    }
    Vacate(uPlanet, (int)uRebel);
    unsigned int auUnit[2];
    unsigned int auFleet[2];
    for (unsigned int i = 0; i < 2; ++i)
    {
        auUnit[i] = Place(uPlanet, (unsigned int)iEmpire, "Imperial_Stormtrooper_Squad");
        auFleet[i] = Detach(auUnit[i]);
    }
    for (unsigned int i = 0; i < 2; ++i)
    {
        GalacticSim::EditObject(auUnit[i]).bRaiding = bRaid;
        REQUIRE((bRaid ? GalacticFleets::RaidLanding(auFleet[i], uPlanet)
                       : GalacticFleets::Land(iEmpire, auFleet[i], uPlanet)));
    }
    Step();
    CHECK(fnLanded(auUnit[0]));
    CHECK(GalacticFleets::FleetOf(auUnit[1]) == (int)auFleet[1]);
    CHECK(GalacticConflicts::AnyOpen());
    Step();
    CHECK(!GalacticSim::ObjectAt(auUnit[0]).bAlive);
    CHECK(fnLanded(auUnit[1]));
    CHECK(!GalacticConflicts::AnyOpen());
}

TEST_CASE_NAMED(FGalacticAiWarRaid, "Unit::GalacticAiWar::A raid follows the raid rules", "[EngineFilter]")
{
    const char* const pcSquad = "Rebel_Infantry_Squad";
    bool bMerge = false;
    bool bShip = false;
    SUBCASE("a good one lands past the enemy fleet")
    {
    }
    SUBCASE("a force with a ship cannot raid")
    {
        bShip = true;
    }
    SUBCASE("a merge on the way breaks the rule")
    {
        bMerge = true;
    }
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcCase, "Scripts\\AI");
    MagicPlan(kOverlay, std::string(pcSquad) + (bShip ? " = 2', 'Corellian_Corvette = 1" : " = 2"),
              "events = ''\n"
              "function Note(s) events = events .. s .. ' ' GlobalValue.Set(key, events) end\n"
              "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
              "key = Target.Get_Type().Get_Name()\n"
              "Note(tostring(StructureForce.Is_Raid_Capable()))\n"
              "local block = StructureForce.Produce_Force(Target)\n"
              "while not GlobalValue.Get('GO' .. key) do coroutine.yield(true) end\n"
              "StructureForce.Launch_Units() StructureForce.Form_Units()\n"
              "Note(tostring(StructureForce.Is_Raid_Capable()))\n"
              "block = StructureForce.Raid(FindPlanet(GlobalValue.Get('GO' .. key)))\n"
              "while block and not block.IsFinished() do coroutine.yield(true) end\n"
              "if block then Note('done') end while true do coroutine.yield(true) end end\n");
    if (bShip)
    {
        AddExpectedErrorPlain("BUILDECONOMICSTRUCTUREPLAN ends, a call was rejected: Raid: the task force is not raid capable",
                              EAutomationExpectedErrorFlags::Contains, 0);
    }
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    GalacticAiData::SeatForTests((int)uRebel, "BasicRebel");
    PlanHost kHost(3);
    const int iCase = CaseScript(uRebel);
    const GalacticAiGoals::Goal* pGoal = 0;
    REQUIRE(PlayTo([&] {
        for (unsigned int i = 0; !pGoal && i < GalacticAiGoals::Active((int)uRebel); ++i)
        {
            const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt((int)uRebel, i);
            unsigned int uUnit = 0;
            pGoal = kGoal.bRunning && GalacticAiBuild::Members(kGoal.uSerial, 0, &uUnit, 1, true) ? &kGoal : 0;
        }
        return pGoal != 0;
    }));
    GalacticAiGoals::BlockProposals((int)uRebel, true);
    const unsigned int uTarget = (unsigned int)pGoal->iTarget;
    const unsigned int uSerial = pGoal->uSerial;
    unsigned int auUnits[GalacticAi::kMaxUnits];
    REQUIRE(MembersOf(uSerial, auUnits) == (bShip ? 3u : 2u));
    unsigned int auPath[GalacticFleets::kMaxPath];
    REQUIRE(WayOf(GalacticSim::ObjectAt(auUnits[0]).uPlanet, 3, auPath) == 3);
    Vacate(auPath[1], (int)uRebel);
    Vacate(auPath[2], (int)uEmpire);
    GalacticPolitics::ForceOwner(auPath[2], (int)uEmpire, 100.0f);
    REQUIRE(GalacticFleets::SurfaceOpen(auPath[2]));
    const unsigned int uGuard = Place(auPath[2], uEmpire, "Star_Destroyer");
    const unsigned int uRecords = GalacticConflicts::Records();
    const auto fnFoughtAbove = [&]() {
        bool bFought = false;
        for (unsigned int r = uRecords; r < GalacticConflicts::Records(); ++r)
        {
            bFought = bFought || (GalacticConflicts::RecordAt(r).uPlanet == auPath[2] &&
                                  GalacticConflicts::RecordAt(r).uLayer == GalacticConflicts::kSpace);
        }
        return bFought;
    };
    Send(iCase, uTarget, auPath[2]);
    if (bShip)
    {
        Play(30);
        CHECK(Heard(iCase, uTarget) == "false false ");
        CHECK((!GalacticAiGoals::Find(uSerial) || GalacticAiGoals::Find(uSerial)->bFinished));
        return;
    }
    const auto fnFleet = [&]() { return GalacticFleets::FleetOf(auUnits[0]); };
    REQUIRE(PlayTo([&] { return fnFleet() >= 0 && FleetAt((unsigned int)fnFleet()).bOnLeg; }));
    const unsigned int uFleet = (unsigned int)fnFleet();
    CHECK(Heard(iCase, uTarget) == "false true ");
    CHECK(FleetAt(uFleet).uPath == 2);
    CHECK(FleetAt(uFleet).iRaid == (int)auPath[2]);
    REQUIRE(PlayTo([&] { return FleetAt(uFleet).bOnLeg && FleetAt(uFleet).uTo == auPath[2]; }));
    CHECK(FleetAt(uFleet).iRaid == (int)auPath[2]);
    if (bMerge)
    {
        Place(auPath[2], uEmpire, "Imperial_Stormtrooper_Squad");
        Board(uFleet, pcSquad);
        CHECK(!GalacticFleets::IsRaidForce(uFleet));
    }
    const auto fnOver = [&]() {
        const GalacticAiGoals::Goal* const pNow = GalacticAiGoals::Find(uSerial);
        return !pNow || pNow->bFinished;
    };
    PlayTo([&] { return fnOver() || Heard(iCase, uTarget).find("done") != std::string::npos; });
    CHECK(Heard(iCase, uTarget) == (bMerge ? "false true " : "false true done "));
    CHECK(fnOver() == bMerge);
    CHECK(fnFoughtAbove() == bMerge);
    for (const unsigned int uUnit : { auUnits[0], auUnits[1] })
    {
        const GalacticSim::SimObject& kUnit = GalacticSim::ObjectAt(uUnit);
        CHECK((kUnit.bAlive && kUnit.uKind == FocCampaign::kForceGarrison && kUnit.uPlanet == auPath[2]) == !bMerge);
    }
    const int iOwner = (int)(bMerge ? uEmpire : uRebel);
    PlayTo([&] { return GalacticSim::Planet(auPath[2]).iOwner == iOwner; });
    CHECK(GalacticSim::Planet(auPath[2]).iOwner == iOwner);
    CHECK(GalacticSim::ObjectAt(uGuard).bAlive);
}

TEST_CASE_NAMED(FGalacticAiWarContrast, "Unit::GalacticAiWar::A strengthened target calls the attack off",
                "[EngineFilter]")
{
    bool bTest = true;
    unsigned int uWhen = 0;
    SUBCASE("while the force gathers") { uWhen = 0; }
    SUBCASE("while the fleet is on its way") { uWhen = 1; }
    SUBCASE("on the last jump") { uWhen = 2; }
    SUBCASE("a plan that asked for no test goes on") { bTest = false; }
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcCase, "Scripts\\AI");
    kOverlay.NoAttacks();
    kOverlay.Write("ConquerOpponentPlan.lua",
                   std::string("require('pgevents')\nfunction Definitions()\n"
                               "MinContrastScale = 1.25\nMaxContrastScale = 1.75\nCategory = 'Conquer_Opponent'\n"
                               "TaskForce = { { 'MainForce', 'DenyHeroAttach', "
                               "'Frigate | Capital | Corvette = 1,20' } } end\n"
                               "function MainForce_Thread() MainForce.Set_As_Goal_System_Removable(false)\n"
                               "key = Target.Get_Type().Get_Name()\n"
                               "local block = MainForce.Produce_Force(MainForce.Get_Stage())\n") +
                       (bTest ? "" : "MainForce.Test_Target_Contrast(false)\n") +
                       "while not block.IsFinished() do coroutine.yield(true) end\n"
                       "while not GlobalValue.Get('GO' .. key) do coroutine.yield(true) end\n"
                       "MainForce.Move_To(Target)\n"
                       "while true do coroutine.yield(true) end end\n",
                   "Scripts\\AI");
    const Difficulty kDifficulty(3);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    PlanHost kHost(2);
    const int iCase = CaseScript(uEmpire);
    const GalacticAiGoals::Goal* pGoal = 0;
    unsigned int auUnits[GalacticAi::kMaxUnits];
    REQUIRE(PlayTo([&] {
        for (unsigned int i = 0; !pGoal && i < GalacticAiGoals::Active((int)uEmpire); ++i)
        {
            const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt((int)uEmpire, i);
            const bool bAttack = strcmp(GalacticAiData::GoalAt(kGoal.uGoal).acName, "Conquer_Opponent") == 0;
            auUnits[0] = kGoal.kEstimate.uUnits ? (unsigned int)kGoal.kEstimate.akUnits[0].iObject : 0;
            pGoal = bAttack && kGoal.bRunning && kGoal.kEstimate.uUnits ? &kGoal : 0;
        }
        return pGoal != 0;
    }));
    const unsigned int uSerial = pGoal->uSerial;
    const unsigned int uTarget = (unsigned int)pGoal->iTarget;
    const auto fnEnded = [&]() {
        const GalacticAiGoals::Goal* const pNow = GalacticAiGoals::Find(uSerial);
        return !pNow || pNow->bFinished;
    };
    const auto fnFleet = [&]() { return GalacticFleets::FleetOf(auUnits[0]); };
    if (uWhen || !bTest)
    {
        Send(iCase, uTarget, uTarget);
        REQUIRE(PlayTo([&] { return fnFleet() >= 0 && FleetAt((unsigned int)fnFleet()).bOnLeg; }));
    }
    if (uWhen == 1)
    {
        CHECK(FleetAt((unsigned int)fnFleet()).uTo != uTarget);
    }
    if (uWhen == 2)
    {
        REQUIRE(PlayTo([&] { return FleetAt((unsigned int)fnFleet()).uTo == uTarget; }));
    }
    REQUIRE(!fnEnded());
    const unsigned int uDraws = GalacticRandom::Draws();
    CHECK(GalacticAiSelect::Holds(*GalacticAiGoals::Find(uSerial)));
    CHECK(GalacticRandom::Draws() == uDraws);
    const unsigned int uGuards = 40;
    for (unsigned int i = 0; i < uGuards; ++i)
    {
        Place(uTarget, (unsigned int)GalacticSim::Planet(uTarget).iOwner, "Calamari_Cruiser");
    }
    const unsigned int uRecords = GalacticConflicts::Records();
    const unsigned int uPasses = GalacticAiGoals::TurnOf((int)uEmpire).uPasses;
    PlayTo([&] { return fnEnded() || GalacticAiGoals::TurnOf((int)uEmpire).uPasses >= uPasses + 2; });
    CHECK(fnEnded() == bTest);
    if (!bTest)
    {
        return;
    }
    CHECK(GalacticAiSelect::HoldOf(auUnits[0]).uAssigned != uSerial);
    CHECK(GalacticAiSelect::HoldOf(auUnits[0]).uReserved != uSerial);
    CHECK(!GalacticAiBuild::Members(uSerial, 0, auUnits + 1, 1, true));
    if (uWhen == 2)
    {
        PlayTo([&] { return GalacticConflicts::Records() > uRecords; });
        REQUIRE(GalacticConflicts::Records() > uRecords);
        CHECK(GalacticConflicts::RecordAt(uRecords).uPlanet == uTarget);
    }
}

TEST_CASE_NAMED(FGalacticAiWarTroops, "Unit::GalacticAiWar::Troops launch form and land by the rules", "[EngineFilter]")
{
    const char* const pcSquad = "Imperial_Stormtrooper_Squad";
    const unsigned int uSquads = 4;
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcOrders, "Scripts\\AI");
    MagicPlan(kOverlay, std::string(pcSquad) + " = 4', 'Tartan_Patrol_Cruiser = 1", kpcDrill);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    PlanHost kHost(2);
    const int iCase = CaseScript(uEmpire);
    const GalacticAiGoals::Goal& kGoal = AwaitForce((int)uEmpire);
    const unsigned int uTarget = (unsigned int)kGoal.iTarget;
    const unsigned int uSerial = kGoal.uSerial;
    const unsigned int uFleet = (unsigned int)GalacticAiBuild::FleetOf(uSerial, 0);
    unsigned int auUnits[GalacticAi::kMaxUnits];
    REQUIRE(MembersOf(uSerial, auUnits) == uSquads + 1);
    unsigned int* const pEnd = auUnits + uSquads + 1;
    const auto fnLanded = [](unsigned int uUnit) {
        return GalacticFleets::FleetOf(uUnit) < 0 && GalacticSim::ObjectAt(uUnit).uKind == FocCampaign::kForceGarrison;
    };
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && std::find(auUnits, pEnd, i) == pEnd && kObject.uPlanet == uTarget &&
            (kObject.uKind == FocCampaign::kForceGarrison || kObject.uKind == FocCampaign::kForceFleet))
        {
            Erase(i);
        }
    }
    unsigned int* const pShip = std::find_if(auUnits, pEnd, [&](unsigned int u) { return !fnLanded(u); });
    REQUIRE(pShip != pEnd);
    std::rotate(pShip, pShip + 1, pEnd);
    for (unsigned int i = 0; i < uSquads; ++i)
    {
        REQUIRE(fnLanded(auUnits[i]));
    }
    const auto fnOrder = [&](const char* pcWord) {
        const std::string sBefore = Heard(iCase, uTarget);
        Ask(iCase, uTarget, pcWord);
        REQUIRE(PlayTo([&] { return Heard(iCase, uTarget) != sBefore; }));
        return Heard(iCase, uTarget);
    };
    const auto fnFleetSerial = [&](unsigned int uUnit) {
        return FleetAt((unsigned int)GalacticFleets::FleetOf(uUnit)).uSerial;
    };
    SUBCASE("up, together and down again")
    {
        CHECK(fnOrder("Launch") == "ended1");
        for (unsigned int i = 0; i < uSquads; ++i)
        {
            REQUIRE(GalacticFleets::FleetOf(auUnits[i]) >= 0);
            CHECK((i == 0 || fnFleetSerial(auUnits[i - 1]) < fnFleetSerial(auUnits[i])));
        }
        CHECK(GalacticFleets::FleetOf(auUnits[uSquads]) == (int)uFleet);
        CHECK(FleetAt(uFleet).uMembers == 1);
        CHECK(fnOrder("Form") == "ended fleet2");
        for (unsigned int i = 0; i < uSquads; ++i)
        {
            CHECK(GalacticFleets::FleetOf(auUnits[i]) == (int)uFleet);
        }
        CHECK(FleetAt(uFleet).uMembers == uSquads + 1);
        REQUIRE(GalacticFleets::GroundCapacity() == 10);
        for (unsigned int i = 0; i < 8; ++i)
        {
            Place(uTarget, uEmpire, pcSquad);
        }
        REQUIRE(GalacticFleets::Landed(uTarget) == 8);
        std::vector<unsigned int> kOrder;
        for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
        {
            if (u != auUnits[uSquads])
            {
                kOrder.push_back(u);
            }
        }
        REQUIRE(kOrder.size() == uSquads);
        CHECK(fnOrder("Land") == "ended fleet3");
        CHECK(GalacticFleets::Landed(uTarget) == 10);
        CHECK(GalacticFleets::FleetOf(kOrder[0]) == (int)uFleet);
        CHECK(GalacticFleets::FleetOf(kOrder[1]) == (int)uFleet);
        REQUIRE(fnLanded(kOrder[2]));
        REQUIRE(fnLanded(kOrder[3]));
        CHECK(GalacticSim::ObjectAt(kOrder[3]).uLanding < GalacticSim::ObjectAt(kOrder[2]).uLanding);
    }
    SUBCASE("a blockade stops the launch")
    {
        const unsigned int uShut = (uTarget + 1) % GalacticSim::Planets();
        Vacate(uShut, (int)uEmpire);
        CHECK(!GalacticFleets::Is_Planet_Under_Blockade(uShut));
        const unsigned int uEnemy = Place(uShut, uRebel, "Corellian_Corvette");
        CHECK(GalacticFleets::Is_Planet_Under_Blockade(uShut));
        GalacticSim::EditObject(auUnits[2]).uPlanet = uShut;
        CHECK(fnOrder("Launch") == "none1");
        CHECK(GalacticFleets::FleetOf(auUnits[0]) >= 0);
        CHECK(GalacticFleets::FleetOf(auUnits[1]) >= 0);
        CHECK(fnLanded(auUnits[2]));
        CHECK(fnLanded(auUnits[3]));
        const unsigned int uIdle = Place(uShut, uEmpire, pcSquad);
        Play(3);
        REQUIRE(fnLanded(uIdle));
        CHECK(!GalacticAiBuild::Redeploy((int)uEmpire, uIdle, uTarget));
        CHECK(fnLanded(uIdle));
        Erase(uEnemy);
        CHECK(GalacticAiBuild::Redeploy((int)uEmpire, uIdle, uTarget));
        CHECK(!fnLanded(uIdle));
    }
}

namespace
{
GalacticAi::Estimate skTroop;
int siTrooper;
unsigned int suTroop;

bool EstimateTroop(unsigned int uGoal, GalacticAi::Estimate* pOut)
{
    const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    if (!pGoal || pGoal->iPlayer != siTrooper || pGoal->iTarget < 0 || (suTroop && suTroop != uGoal) ||
        _stricmp(GalacticAiData::PlanAt(pGoal->uPlan).acName, "BuildEconomicStructurePlan") != 0)
    {
        return false;
    }
    suTroop = uGoal;
    *pOut = skTroop;
    return true;
}

struct Troop
{
    explicit Troop(unsigned int uPlayer)
    {
        skTroop = GalacticAi::Estimate();
        skTroop.fSeconds = 10.0f;
        siTrooper = (int)uPlayer;
        suTroop = 0;
        GalacticAi::SetEstimate(EstimateTroop);
    }
    ~Troop()
    {
        GalacticAi::SetEstimate(0);
    }
    unsigned int Add(unsigned int uPlanet, const char* pcType)
    {
        const unsigned int uUnit = Place(uPlanet, (unsigned int)siTrooper, pcType);
        skTroop.akUnits[skTroop.uUnits] = { TypeOf(pcType), 0, (int)uUnit, skTroop.uUnits,
                                            GalacticSim::ObjectAt(uUnit).uSerial };
        ++skTroop.uUnits;
        return uUnit;
    }
};

const char* const kpcGather = "events = ''\n"
                              "function Note(s) events = events .. s .. ' ' GlobalValue.Set(key, events) end\n"
                              "function StructureForce_Production_Failed(tf, kind) Note('failed') end\n"
                              "function StructureForce_Unit_Destroyed(tf) Note('lost') end\n"
                              "function StructureForce_No_Units_Remaining(tf) Note('none') end\n"
                              "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
                              "key = Target.Get_Type().Get_Name()\n"
                              "while not GlobalValue.Get('GO' .. key) do PumpEvents() coroutine.yield(true) end\n"
                              "local stage = FindPlanet(GlobalValue.Get('GO' .. key))\n"
                              "local block = StructureForce.Produce_Force(stage, SYNC)\n"
                              "while not block.IsFinished() do PumpEvents() coroutine.yield(true) end\n"
                              "Note('done ' .. tostring(block.Result()) .. ' ' .. StructureForce.Get_Force_Count())\n"
                              "while true do PumpEvents() coroutine.yield(true) end end\n";
}

TEST_CASE_NAMED(FGalacticAiWarGather, "Unit::GalacticAiWar::A group gathers without its lost member", "[EngineFilter]")
{
    const char* const pcSquad = "Imperial_Stormtrooper_Squad";
    const char* const pcQuick = "Tartan_Patrol_Cruiser";
    const char* const pcSlow = "Star_Destroyer";
    bool bSynchronized = false;
    SUBCASE("each on its own")
    {
    }
    SUBCASE("synchronized")
    {
        bSynchronized = true;
    }
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcCase, "Scripts\\AI");
    kOverlay.Write("BuildEconomicStructurePlan.lua",
                   "require('pgevents')\nfunction Definitions()\n"
                   "Category = 'Build_Economic_Structure'\nIgnoreTarget = true\nAllowFreeStoreUnits = true\n"
                   "TaskForce = { { 'StructureForce', 'Tartan_Patrol_Cruiser = 1' } } end\nSYNC = " +
                       std::string(bSynchronized ? "true\n" : "false\n") + kpcGather,
                   "Scripts\\AI");
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    PlanHost kHost(2);
    Troop kTroop(uEmpire);
    const int iCase = CaseScript(uEmpire);
    unsigned int uStage = 0;
    const GalacticPaths::Link* pLinks = 0;
    while (uStage < GalacticSim::Planets() && GalacticPaths::Links(uStage, &pLinks) < 3)
    {
        ++uStage;
    }
    REQUIRE(uStage < GalacticSim::Planets());
    const unsigned int auFrom[] = { pLinks[0].uTo, pLinks[1].uTo, pLinks[2].uTo };
    Vacate(uStage, (int)uEmpire);
    for (const unsigned int uFrom : auFrom)
    {
        Vacate(uFrom, (int)uEmpire);
    }
    std::vector<unsigned int> kUnits;
    if (bSynchronized)
    {
        kUnits = { kTroop.Add(auFrom[0], pcQuick), kTroop.Add(auFrom[0], pcSlow), kTroop.Add(auFrom[0], pcQuick) };
    }
    else
    {
        kUnits = { kTroop.Add(auFrom[0], pcQuick), kTroop.Add(auFrom[1], pcSquad), kTroop.Add(auFrom[2], pcSlow),
                   kTroop.Add(auFrom[2], pcSquad), kTroop.Add(uStage, pcSlow) };
        Place(auFrom[1], uRebel, "Corellian_Corvette");
        REQUIRE(GalacticFleets::Is_Planet_Under_Blockade(auFrom[1]));
    }
    REQUIRE(PlayTo([] {
        const GalacticAiGoals::Goal* const pGoal = suTroop ? GalacticAiGoals::Find(suTroop) : 0;
        return pGoal && pGoal->bRunning;
    }));
    const unsigned int uTarget = (unsigned int)GalacticAiGoals::Find(suTroop)->iTarget;
    const auto fnMoves = [](unsigned int uUnit) {
        const int iFleet = GalacticFleets::FleetOf(uUnit);
        return iFleet >= 0 && FleetAt((unsigned int)iFleet).bOnLeg;
    };
    const auto fnListed = [&](const char* pcType) {
        unsigned int uCount = 0;
        for (unsigned int i = 0; i < GalacticAiBuild::Tasks((int)uEmpire); ++i)
        {
            const GalacticAiBuild::Task& kTask = GalacticAiBuild::TaskAt((int)uEmpire, i);
            uCount += kTask.uGoal == suTroop && kTask.bListed && kTask.uType == TypeOf(pcType) ? 1 : 0;
        }
        return uCount;
    };
    unsigned int auUnits[GalacticAi::kMaxUnits];
    Send(iCase, uTarget, uStage);
    if (bSynchronized)
    {
        REQUIRE(GalacticAiSelect::JumpSpeed(TypeOf(pcSlow), (int)uEmpire) <
                GalacticAiSelect::JumpSpeed(TypeOf(pcQuick), (int)uEmpire));
        REQUIRE(PlayTo([&] { return fnMoves(kUnits[1]) || fnMoves(kUnits[0]) || fnMoves(kUnits[2]); }));
        CHECK(fnMoves(kUnits[1]));
        CHECK(!fnMoves(kUnits[0]));
        CHECK(!fnMoves(kUnits[2]));
        CHECK(MembersOf(suTroop, auUnits) == 1);
        CHECK(MembersOf(suTroop, auUnits, false) == 2);
        CHECK(Heard(iCase, uTarget) == "");
        Erase(kUnits[2]);
        REQUIRE(PlayTo([&] { return Heard(iCase, uTarget) != ""; }));
        CHECK(Heard(iCase, uTarget) == "failed ");
        CHECK(fnListed(pcQuick) == 1);
        CHECK(!fnMoves(kUnits[0]));
        REQUIRE(PlayTo([&] { return fnMoves(kUnits[0]); }));
        CHECK(fnMoves(kUnits[1]));
        REQUIRE(PlayTo([&] { return Heard(iCase, uTarget) != "failed "; }));
        CHECK(Heard(iCase, uTarget) == "failed done true 2 ");
    }
    else
    {
        REQUIRE(PlayTo([&] { return fnMoves(kUnits[0]); }));
        REQUIRE(PlayTo([&] { return Heard(iCase, uTarget) != ""; }));
        CHECK(MembersOf(suTroop, auUnits) == 4);
        CHECK(MembersOf(suTroop, auUnits, false) == 0);
        CHECK(Heard(iCase, uTarget) == "failed ");
        CHECK(GalacticFleets::FleetOf(kUnits[1]) < 0);
        CHECK(GalacticAiSelect::HoldOf(kUnits[1]).uAssigned == GalacticAiSelect::kNoGoal);
        CHECK(fnListed(pcQuick) == 1);
        CHECK(fnListed(pcSquad) == 1);
        REQUIRE(fnMoves(kUnits[0]));
        Erase(kUnits[0]);
        Play(3);
        CHECK(Heard(iCase, uTarget) == "failed lost ");
        CHECK(fnListed(pcQuick) == 0);
        REQUIRE(PlayTo([&] { return Heard(iCase, uTarget) != "failed lost "; }));
        CHECK(Heard(iCase, uTarget) == "failed lost done true 3 ");
        CHECK(fnListed(pcSquad) == 1);
        CHECK(fnListed(pcSlow) == 2);
    }
    const unsigned int uLeft = MembersOf(suTroop, auUnits);
    REQUIRE(uLeft == (bSynchronized ? 2u : 3u));
    const int iFleet = GalacticAiBuild::FleetOf(suTroop, 0);
    REQUIRE(iFleet >= 0);
    CHECK(FleetAt((unsigned int)iFleet).uPlanet == uStage);
    CHECK(FleetAt((unsigned int)iFleet).uMembers == uLeft);
    for (unsigned int i = 0; i < uLeft; ++i)
    {
        CHECK(GalacticFleets::FleetOf(auUnits[i]) == iFleet);
    }
}

namespace
{
unsigned int Expected(unsigned int uState, unsigned int uBefore, const std::vector<float>& afWeights, unsigned int uAfter)
{
    const unsigned int uEndState = GalacticRandom::State();
    const unsigned int uEnd = GalacticRandom::Draws();
    REQUIRE(uEnd > uBefore + uAfter);
    GalacticRandom::Restore(uState, uBefore);
    while (GalacticRandom::Draws() + 1 + uAfter < uEnd)
    {
        GalacticRandom::Next();
    }
    float fTotal = 0.0f;
    for (size_t i = 0; i < afWeights.size(); ++i)
    {
        fTotal += afWeights[i];
    }
    float fLeft = GalacticRandom::Float(0.0f, fTotal);
    unsigned int uChosen = 0;
    while (uChosen + 1 < afWeights.size() && (afWeights[uChosen] <= 0.0f || fLeft > afWeights[uChosen]))
    {
        fLeft -= afWeights[uChosen++];
    }
    GalacticRandom::Restore(uEndState, uEnd);
    return uChosen;
}

unsigned int Agent(unsigned int uPlanet, unsigned int uPlayer, const char* pcType)
{
    const unsigned int uAgent = Place(uPlanet, uPlayer, pcType);
    if (GalacticFleets::FleetOf(uAgent) >= 0)
    {
        Detach(uAgent);
    }
    return uAgent;
}
}

TEST_CASE_NAMED(FGalacticAiWarChoices, "Unit::GalacticAiWar::The computer chooses by the noted weights",
                "[EngineFilter]")
{
    const float fStart = 50000.0f;
    const int iWait = 150;
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uZann = PlayerOf("Underworld");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    const unsigned int uThyferra = PlanetOf("Thyferra");
    REQUIRE(GalacticAi::Load(&GalacticSim::Start()));
    REQUIRE(!GalacticAiData::HumanSeat((int)uZann));
    SetCredits(uZann, fStart);

    SUBCASE("corruption")
    {
        const unsigned int uBespin = PlanetOf("Bespin");
        const auto fnCorrupt = [&](unsigned int uPlanet, float* pfPaid) {
            SetCredits(uZann, fStart);
            const unsigned int uAgent = Agent(uPlanet, uZann, "Underworld_Saboteur_Team");
            REQUIRE(GalacticCorruption::PrepareCorruption((int)uZann, uAgent, uPlanet));
            CHECK(OfferOf(uAgent) == 0);
            CHECK(!GalacticSim::ObjectAt(uAgent).bAlive);
            *pfPaid = fStart - Credits(uZann);
        };
        const auto fnFinish = [&](unsigned int uPlanet) {
            Step(iWait - 1);
            CHECK(GalacticCorruption::Transitioning(uPlanet));
            Step(4);
            const int iType = GalacticCorruption::Current(uPlanet);
            REQUIRE(iType != GalacticCorruption::kNone);
            REQUIRE(GalacticCorruption::BeginRemoval(uPlanet, 0.0f));
            Step(4);
            REQUIRE(GalacticCorruption::Current(uPlanet) == GalacticCorruption::kNone);
            return iType;
        };
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            if (GalacticSim::ObjectAt(i).bAlive && GalacticSim::ObjectAt(i).iOwner == (int)uZann &&
                strstr(FocDatabase::Name(GalacticSim::HeldType(GalacticSim::ObjectAt(i))), "Destroyer_Droid"))
            {
                if (GalacticFleets::FleetOf(i) >= 0)
                {
                    GalacticFleets::Remove((unsigned int)GalacticFleets::FleetOf(i), i);
                }
                GalacticSim::Retire(i);
            }
        }
        GalacticFleets::Sweep();
        float fPaid = 0.0f;
        const unsigned int uStays = Agent(uAnaxes, uZann, "Underworld_Saboteur_Team");
        CHECK(!GalacticCorruption::PrepareCorruption((int)uZann, uStays, uAnaxes));
        CHECK(GalacticSim::ObjectAt(uStays).bAlive);
        CHECK(Credits(uZann) == fStart);

        Place(PlanetOf("Wayland"), uZann, "Bossk_Team");
        Place(PlanetOf("Wayland"), uZann, "Tyber_Zann_Team");
        fnCorrupt(uAnaxes, &fPaid);
        CHECK(fPaid == 1000.0f);
        CHECK(fnFinish(uAnaxes) == GalacticCorruption::kIntimidation);
        fnCorrupt(uBespin, &fPaid);
        CHECK(fPaid == 1000.0f);
        CHECK(fnFinish(uBespin) == GalacticCorruption::kPiracy);

        unsigned int auTaken[2] = {};
        for (unsigned int i = 0; i < 8; ++i)
        {
            const unsigned int uUses = GalacticCorruption::Uses((int)uZann, GalacticCorruption::kIntimidation);
            const std::vector<float> afWeights = {2.0f / (float)(uUses + 1), 2.5f};
            const unsigned int uState = GalacticRandom::State();
            const unsigned int uDraws = GalacticRandom::Draws();
            fnCorrupt(uAnaxes, &fPaid);
            CHECK(GalacticRandom::Draws() == uDraws + 1);
            const unsigned int uChosen = Expected(uState, uDraws, afWeights, 0);
            ++auTaken[uChosen];
            CHECK(fPaid == 1000.0f);
            CHECK(fnFinish(uAnaxes) ==
                  (uChosen ? GalacticCorruption::kBlackMarket : GalacticCorruption::kIntimidation));
        }
        CHECK(auTaken[0] > 0);
        CHECK(auTaken[1] > 0);
    }
    SUBCASE("market")
    {
        Corrupt(uAnaxes, GalacticCorruption::kBlackMarket);
        std::vector<float> afWeights = {2000.0f, 3000.0f, 22000.0f, 26950.0f, 31900.0f};
        std::vector<unsigned int> auItems;
        for (unsigned int i = 0; i < GalacticMarket::Items(); ++i)
        {
            if (GalacticMarket::ItemAt(i).uFaction == GalacticSim::Player(uEmpire).uFaction)
            {
                auItems.push_back(i);
            }
        }
        REQUIRE(auItems.size() == afWeights.size());
        for (size_t n = 0; n < auItems.size(); ++n)
        {
            SetCredits(uZann, fStart);
            const unsigned int uBuyer = Agent(uAnaxes, uZann, "Tyber_Zann_Team");
            const unsigned int uState = GalacticRandom::State();
            const unsigned int uDraws = GalacticRandom::Draws();
            REQUIRE(GalacticMarket::Prepare((int)uZann, uBuyer, uAnaxes));
            const unsigned int uChosen = Expected(uState, uDraws, afWeights, 0);
            CHECK(GalacticMarket::Owned((int)uZann, auItems[uChosen]));
            CHECK(Credits(uZann) == fStart - afWeights[uChosen]);
            CHECK(!GalacticSim::ObjectAt(uBuyer).bAlive);
            CHECK(OfferOf(uBuyer) == 0);
            afWeights[uChosen] = 0.0f;
        }
        SetCredits(uZann, fStart);
        const unsigned int uBuyer = Agent(uAnaxes, uZann, "Tyber_Zann_Team");
        CHECK(!GalacticMarket::Prepare((int)uZann, uBuyer, uAnaxes));
        CHECK(GalacticSim::ObjectAt(uBuyer).bAlive);
        CHECK(Credits(uZann) == fStart);
        CHECK(OfferOf(uBuyer) == 0);
    }
    SUBCASE("sabotage")
    {
        const float fPoor = 3999.0f;
        const unsigned int uHoth = PlanetOf("Hoth");
        Corrupt(uHoth, GalacticCorruption::kBribery);
        const unsigned int auPrisons[] = {Place(uHoth, uRebel, "Imperial_Prison_Facility"),
                                          Place(uHoth, uRebel, "Imperial_Prison_Facility")};
        GalacticSim::EditObject(auPrisons[0]).uKind = FocCampaign::kForceGroundStructure;
        GalacticSim::EditObject(auPrisons[1]).uKind = FocCampaign::kForceOrbitalStructure;
        unsigned int uUnpriced = 0;
        for (unsigned int n = 0; n < 2; ++n)
        {
            SetCredits(uZann, fPoor);
            std::vector<unsigned int> auStructures;
            for (unsigned int k = 0; k < 2; ++k)
            {
                const unsigned int uKind = k ? FocCampaign::kForceOrbitalStructure : FocCampaign::kForceGroundStructure;
                for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
                {
                    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
                    const float fBase = FocDatabase::GetFloat(kObject.uType, "Sabotage_Cost_Credits", 0.0f);
                    if (kObject.bAlive && kObject.uPlanet == uHoth && kObject.uKind == uKind &&
                        fBase * (float)(1u << n) <= fPoor)
                    {
                        auStructures.push_back(i);
                        uUnpriced += fBase < 1.0f ? 1 : 0;
                    }
                }
            }
            REQUIRE(auStructures.size() > 1);
            const unsigned int uAgent = Agent(uHoth, uZann, "Underworld_Saboteur_Team");
            const unsigned int uState = GalacticRandom::State();
            const unsigned int uDraws = GalacticRandom::Draws();
            REQUIRE(GalacticCovert::PrepareSabotage((int)uZann, uAgent, uHoth));
            const unsigned int uEndState = GalacticRandom::State();
            const unsigned int uEnd = GalacticRandom::Draws();
            GalacticRandom::Restore(uState, uDraws);
            const unsigned int uChosen = GalacticRandom::Index((unsigned int)auStructures.size());
            CHECK(GalacticRandom::Draws() == uEnd);
            GalacticRandom::Restore(uEndState, uEnd);
            for (size_t i = 0; i < auStructures.size(); ++i)
            {
                CHECK(GalacticSim::ObjectAt(auStructures[i]).bAlive == (i != uChosen));
            }
            CHECK(Credits(uZann) == fPoor);
            CHECK(!GalacticSim::ObjectAt(uAgent).bAlive);
            CHECK(GalacticCovert::SabotageCount(uHoth) == n + 1);
            CHECK(OfferOf(uAgent) == 0);
        }
        CHECK(uUnpriced > 0);
    }
    SUBCASE("neutralize")
    {
        const unsigned int auHeroes[] = {Place(uThyferra, uEmpire, "Darth_Team"),
                                         Place(uThyferra, uRebel, "Mon_Mothma_Team"),
                                         Place(uThyferra, uRebel, "Han_Solo_Team")};
        const unsigned int uAgent = Agent(uThyferra, uZann, "Bossk_Team");
        Step();
        const unsigned int uState = GalacticRandom::State();
        const unsigned int uDraws = GalacticRandom::Draws();
        REQUIRE(GalacticCovert::PrepareNeutralize((int)uZann, uAgent, uThyferra));
        CHECK(GalacticRandom::Draws() == uDraws + 7);
        const unsigned int uChosen = Expected(uState, uDraws, {1.0f, 0.0f, 1.0f}, 0);
        for (unsigned int i = 0; i < 3; ++i)
        {
            CHECK(GalacticSim::ObjectAt(auHeroes[i]).bAlive == (i != uChosen));
        }
        CHECK(Credits(uZann) < fStart);
        CHECK(!GalacticSim::ObjectAt(uAgent).bAlive);
        CHECK(OfferOf(uAgent) == 0);

        SetCredits(uZann, 1.0f);
        const unsigned int uPoor = Agent(uThyferra, uZann, "Bossk_Team");
        Step();
        CHECK(!GalacticCovert::PrepareNeutralize((int)uZann, uPoor, uThyferra));
        CHECK(GalacticSim::ObjectAt(uPoor).bAlive);
    }
    GalacticAi::End();
}

TEST_CASE_NAMED(FGalacticAiWarTheft, "Unit::GalacticAiWar::The computer steals by the noted weights", "[EngineFilter]")
{
    const float fStart = 50000.0f;
    Conquest kConquest("Sandbox_Gateways_Empire");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    REQUIRE(GalacticAi::Load(&GalacticSim::Start()));
    REQUIRE(!GalacticAiData::HumanSeat((int)uRebel));
    const unsigned int uPolus = PlanetOf("Polus");
    const int iTech = GalacticSim::Player(uRebel).iTech;
    unsigned int uThefts = 0;
    while (GalacticSim::Player(uRebel).iTech == iTech && uThefts < 64)
    {
        SetCredits(uRebel, fStart);
        const unsigned int uDroids = Agent(uPolus, uRebel, "Droids_Team");
        GalacticTech::SliceOption akRows[GalacticTech::kMaxSliceRows];
        const unsigned int uRows = GalacticTech::TypeOptions(
            (int)uRebel, GalacticSim::HeldType(GalacticSim::ObjectAt(uDroids)), uPolus, akRows, GalacticTech::kMaxSliceRows);
        REQUIRE(uRows > 0);
        const unsigned int uState = GalacticRandom::State();
        const unsigned int uDraws = GalacticRandom::Draws();
        const bool bStolen = GalacticTech::Prepare((int)uRebel, uDroids, uPolus);
        CHECK(!GalacticSim::ObjectAt(uDroids).bAlive);
        CHECK(OfferOf(uDroids) == 0);
        if (bStolen)
        {
            const unsigned int uChosen = Expected(uState, uDraws, std::vector<float>(uRows, 1.0f), 1);
            CHECK(GalacticProduction::Unlocked((int)uRebel, akRows[uChosen].uType));
            CHECK(Credits(uRebel) == fStart - akRows[uChosen].fCost);
            CHECK((GalacticSim::Player(uRebel).iTech == iTech + 1) == (uRows == 1));
        }
        ++uThefts;
    }
    CHECK(GalacticSim::Player(uRebel).iTech == iTech + 1);
    CHECK(uThefts > 1);
    GalacticAi::End();
}

namespace
{
const char* const kpcFire =
    "function StructureForce_Thread() StructureForce.Set_As_Goal_System_Removable(false)\n"
    "key = Target.Get_Type().Get_Name()\n"
    "StructureForce.Produce_Force(Target)\n"
    "while not GlobalValue.Get('GO' .. key) do coroutine.yield(true) end\n"
    "local first = GlobalValue.Get('GO' .. key)\n"
    "local block = StructureForce.Move_To(FindPlanet(first))\n"
    "while not block.IsFinished() do coroutine.yield(true) end\n"
    "GlobalValue.Set(key, 'there')\n"
    "while GlobalValue.Get('GO' .. key) == first do coroutine.yield(true) end\n"
    "StructureForce.Set_Plan_Result(true)\n"
    "StructureForce.Land_Units()\n"
    "GlobalValue.Set(key, 'landed') ScriptExit() end\n";
}

TEST_CASE_NAMED(FGalacticAiWarDeathStar, "Unit::GalacticAiWar::A Death Star II in AI hands fires and can be hacked",
                "[EngineFilter]")
{
    Overlay kOverlay;
    QuietStore(kOverlay);
    kOverlay.Write("T_Case.lua", kpcCase, "Scripts\\AI");
    MagicPlan(kOverlay, "Tartan_Patrol_Cruiser = 1", kpcFire);
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uZann = PlayerOf("Underworld");
    PlanHost kHost(2);
    bool bBlocked = false;
    SUBCASE("an empty orbit") {}
    SUBCASE("a third player's fleet in the orbit")
    {
        bBlocked = true;
    }
    SUBCASE("hacked for nothing")
    {
        const unsigned int uAnaxes = PlanetOf("Anaxes");
        const unsigned int uWeapon = Place(uAnaxes, uEmpire, "Death_Star_II");
        const unsigned int uAgent = Agent(uAnaxes, uZann, "IG88_Team");
        SetCredits(uZann, 0.0f);
        CHECK(GalacticAbilities::OnDeployedToPlanet(uAgent, uAnaxes));
        CHECK(!GalacticSim::ObjectAt(uAgent).bAlive);
        CHECK(!GalacticSim::ObjectAt(uWeapon).bAlive);
        CHECK(GalacticSim::Planet(uAnaxes).bDestroyed);
        CHECK(GalacticProduction::Locked((int)uEmpire, TypeOf("Death_Star_II")));
        CHECK(Credits(uZann) == 0.0f);
        CHECK(OfferOf(uAgent) == 0);
        return;
    }
    const int iCase = CaseScript(uEmpire);
    const GalacticAiGoals::Goal& kGoal = AwaitForce((int)uEmpire);
    const unsigned int uTarget = (unsigned int)kGoal.iTarget;
    const unsigned int uFleet = (unsigned int)GalacticAiBuild::FleetOf(kGoal.uSerial, 0);
    const unsigned int uFrom = FleetAt(uFleet).uPlanet;
    const GalacticPaths::Link* pLinks = 0;
    REQUIRE(GalacticPaths::Links(uFrom, &pLinks) > 0);
    const unsigned int uTo = pLinks[0].uTo;
    Vacate(uTo, (int)uRebel);
    Send(iCase, uTarget, uTo);
    REQUIRE(PlayTo([&] { return FleetAt(uFleet).bOnLeg; }));
    Board(uFleet, "Tartan_Patrol_Cruiser");
    const unsigned int uStar = Board(uFleet, "Death_Star_II");
    CHECK(GalacticSim::ObjectAt(FleetAt(uFleet).uHead).uType != TypeOf("Death_Star_II"));
    REQUIRE(FleetAt(uFleet).uMembers == 3);
    REQUIRE(PlayTo([&] { return Heard(iCase, uTarget) == "there"; }));
    CHECK(!GalacticSim::Planet(uTo).bDestroyed);
    if (bBlocked)
    {
        Place(uTo, uZann, "Interceptor4_Frigate");
        CHECK_FALSE(GalacticAbilities::OnDeployedToPlanet(uStar, uTo));
        CHECK(!GalacticSim::Planet(uTo).bDestroyed);
        CHECK(GalacticSim::ObjectAt(uStar).bAlive);
        return;
    }
    const unsigned int uWins = FocLuaPlans::TallyOf((int)uEmpire).uSucceeded;
    Send(iCase, uTarget, uFrom);
    PlayTo([&] { return Heard(iCase, uTarget) == "landed" || GalacticSim::Planet(uTo).bDestroyed; });
    Play(2);
    CHECK(GalacticSim::Planet(uTo).bDestroyed);
    CHECK(FocLuaPlans::TallyOf((int)uEmpire).uSucceeded > uWins);
}

namespace
{
const char* const kapcStations[] = {"Rebel_Star_Base_1", "Rebel_Star_Base_2", "Rebel_Star_Base_3", "Rebel_Star_Base_4",
                                    "Rebel_Star_Base_5"};

void PutOver(unsigned int uFleet, unsigned int uPlanet, int iOwner)
{
    GalacticFleets::Fleet& kFleet = GalacticFleets::Edit(uFleet);
    kFleet.uPlanet = uPlanet;
    kFleet.iOwner = iOwner;
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        GalacticSim::EditObject(u).uPlanet = uPlanet;
        GalacticSim::EditObject(u).iOwner = iOwner;
    }
}

bool Orders(unsigned int uPlanet, GalacticProduction::Domain eDomain, unsigned int uSerial)
{
    unsigned int uCount = 0;
    const GalacticProduction::Entry* const pQueue = GalacticProduction::Queue(uPlanet, eDomain, &uCount);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (pQueue[i].uSerial == uSerial)
        {
            return true;
        }
    }
    return false;
}

unsigned int OrderStation(unsigned int uPlayer, unsigned int* puPlanet)
{
    unsigned int uSerial = 0;
    for (unsigned int i = 0; i < GalacticSim::Planets() * 5 && !uSerial; ++i)
    {
        *puPlanet = i / 5;
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(*puPlanet);
        if (kPlanet.iOwner == (int)uPlayer && kPlanet.iStationLevel == (int)(i % 5))
        {
            GalacticProduction::Buy((int)uPlayer, *puPlanet, GalacticProduction::kSpace, TypeOf(kapcStations[i % 5]),
                                    &uSerial);
        }
    }
    REQUIRE(uSerial);
    return uSerial;
}
}

TEST_CASE_NAMED(FGalacticAiWarStation, "Unit::GalacticAiWar::A foreign fleet stops only the station it may",
                "[EngineFilter]")
{
    const GalacticProduction::Domain kSpace = GalacticProduction::kSpace;
    bool bConjured = false;
    bool bWarship = false;
    bool bOwn = false;
    bool bHidden = false;
    SUBCASE("a plan that conjures its ships leaves the station alone")
    {
        bConjured = true;
    }
    SUBCASE("a warship of another player cancels it without a refund")
    {
        bWarship = true;
    }
    SUBCASE("its own warship does not")
    {
        bOwn = true;
    }
    SUBCASE("a hidden team does not")
    {
        bHidden = true;
    }
    SUBCASE("a battle that is still to come protects it") {}
    if (bConjured)
    {
        Overlay kOverlay;
        QuietStore(kOverlay);
        MagicPlan(kOverlay, "Tartan_Patrol_Cruiser = 1", kpcWaits);
        Conquest kConquest("Sandbox_Gateways_Rebel");
        kConquest.Begin();
        const unsigned int uRebel = PlayerOf("Rebel");
        const unsigned int uEmpire = PlayerOf("Empire");
        PlanHost kHost(2);
        const GalacticAiGoals::Goal& kGoal = AwaitForce((int)uEmpire);
        const unsigned int uFleet = (unsigned int)GalacticAiBuild::FleetOf(kGoal.uSerial, 0);
        CHECK(!FleetAt(uFleet).bPresenceCancelsStarbaseProduction);
        SetCredits(uRebel, 100000.0f);
        unsigned int uPlanet = 0;
        const unsigned int uSerial = OrderStation(uRebel, &uPlanet);
        PutOver(uFleet, uPlanet, (int)uEmpire);
        REQUIRE(!GalacticFleets::SkipsSpaceCombat(uFleet));
        GalacticProduction::Service(uPlanet);
        CHECK(Orders(uPlanet, kSpace, uSerial));
        GalacticFleets::Set_Presence_Cancels_Starbase_Production(uFleet, true);
        GalacticProduction::Service(uPlanet);
        CHECK(!Orders(uPlanet, kSpace, uSerial));
        return;
    }
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    SetCredits(uRebel, 100000.0f);
    unsigned int uPlanet = 0;
    const unsigned int uSerial = OrderStation(uRebel, &uPlanet);
    unsigned int uOrders = 0;
    const FocDatabase::Object uStation = GalacticProduction::Queue(uPlanet, kSpace, &uOrders)[0].uType;
    const float fAfter = Credits(uRebel);
    CHECK(fAfter < 100000.0f);
    unsigned int uBase = 0;
    while (uBase < GalacticSim::Planets() && GalacticSim::Planet(uBase).iOwner != (int)uEmpire)
    {
        ++uBase;
    }
    REQUIRE(uBase < GalacticSim::Planets());
    if (bWarship)
    {
        PutOver(Detach(Place(uBase, uEmpire, "Tartan_Patrol_Cruiser")), uPlanet, (int)uEmpire);
        REQUIRE(!GalacticConflicts::Queued(uPlanet));
        GalacticProduction::Service(uPlanet);
        CHECK(!Orders(uPlanet, kSpace, uSerial));
        CHECK(Credits(uRebel) == fAfter);
        CHECK(GalacticProduction::Admit((int)uRebel, uPlanet, uStation, kSpace) != GalacticProduction::kGateNone);
    }
    else if (bOwn)
    {
        Place(uPlanet, uRebel, "Corellian_Corvette");
        GalacticProduction::Service(uPlanet);
        CHECK(Orders(uPlanet, kSpace, uSerial));
    }
    else if (bHidden)
    {
        const unsigned int uFleet = Detach(Place(uBase, uEmpire, "Boba_Fett_Team"));
        PutOver(uFleet, uPlanet, (int)uEmpire);
        REQUIRE(GalacticFleets::SkipsSpaceCombat(uFleet));
        GalacticProduction::Service(uPlanet);
        CHECK(Orders(uPlanet, kSpace, uSerial));
    }
    else
    {
        for (unsigned int i = 0; i < 6; ++i)
        {
            Place(uPlanet, uRebel, "Calamari_Cruiser");
        }
        Place(uPlanet, uEmpire, "Tartan_Patrol_Cruiser");
        REQUIRE(GalacticConflicts::Queued(uPlanet));
        GalacticProduction::Service(uPlanet);
        CHECK(Orders(uPlanet, kSpace, uSerial));
        REQUIRE(PlayTo([] { return !GalacticConflicts::AnyOpen(); }));
        CHECK(GalacticFleets::Occupier(uPlanet) == (int)uRebel);
        CHECK(Orders(uPlanet, kSpace, uSerial));
    }
}

TEST_CASE_NAMED(FGalacticAiWarGround, "Unit::GalacticAiWar::A finished ground front waits under a foreign orbit",
                "[EngineFilter]")
{
    const GalacticProduction::Domain kGround = GalacticProduction::kGround;
    const char* const pcSquad = "Rebel_Infantry_Squad";
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    SetCredits(uRebel, 100000.0f);
    unsigned int uSerial = 0;
    unsigned int uPlanet = 0;
    for (unsigned int p = 0; p < GalacticSim::Planets() && !uSerial; ++p)
    {
        uPlanet = p;
        if (GalacticSim::Planet(p).iOwner == (int)uRebel && GalacticSim::Planet(p).iStationLevel > 0)
        {
            GalacticProduction::Buy((int)uRebel, p, kGround, TypeOf(pcSquad), &uSerial);
        }
    }
    REQUIRE(uSerial);
    unsigned int uBase = 0;
    while (uBase < GalacticSim::Planets() && GalacticSim::Planet(uBase).iOwner != (int)uEmpire)
    {
        ++uBase;
    }
    REQUIRE(uBase < GalacticSim::Planets());
    unsigned int uWanted = (unsigned int)FocCampaign::RuntimeGroundLimit();
    bool bStation = false;
    bool bHeld = false;
    SUBCASE("ten garrisons and no station of its own")
    {
        bHeld = true;
    }
    SUBCASE("its station holds the orbit")
    {
        bStation = true;
    }
    SUBCASE("room for one more garrison")
    {
        --uWanted;
    }
    while (GalacticFleets::Landed(uPlanet) < uWanted)
    {
        const unsigned int uBefore = GalacticFleets::Landed(uPlanet);
        const unsigned int uSquad = Place(uPlanet, uRebel, pcSquad);
        if (GalacticFleets::FleetOf(uSquad) >= 0)
        {
            REQUIRE(GalacticFleets::Land((int)uRebel, Detach(uSquad), uPlanet));
        }
        REQUIRE(GalacticFleets::Landed(uPlanet) == uBefore + 1);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects() && GalacticFleets::Landed(uPlanet) > uWanted; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceGarrison &&
            GalacticFleets::FleetOf(i) < 0)
        {
            Erase(i);
        }
    }
    REQUIRE(GalacticFleets::Landed(uPlanet) == uWanted);
    const unsigned int uFleet = Detach(Place(uBase, uEmpire, "Tartan_Patrol_Cruiser"));
    if (!bStation)
    {
        GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
        kPlanet.iStationLevel = 0;
        kPlanet.iStationOwner = -1;
        kPlanet.uStation = FocDatabase::kNone;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            if (GalacticSim::ObjectAt(i).bAlive && GalacticSim::ObjectAt(i).uPlanet == uPlanet &&
                GalacticFleets::FleetOf(i) >= 0)
            {
                Erase(i);
            }
        }
    }
    PutOver(uFleet, uPlanet, (int)uEmpire);
    REQUIRE(GalacticFleets::Occupier(uPlanet) == (int)(bStation ? uRebel : uEmpire));
    unsigned int uOrders = 0;
    Step((unsigned int)GalacticProduction::Queue(uPlanet, kGround, &uOrders)[0].iFull + 30);
    CHECK(Orders(uPlanet, kGround, uSerial) == bHeld);
    if (bHeld)
    {
        PutOver(uFleet, uBase, (int)uEmpire);
        Step(3);
        CHECK(!Orders(uPlanet, kGround, uSerial));
    }
    CHECK(GalacticFleets::Landed(uPlanet) + GalacticProduction::QueuedCount(uPlanet, kGround) >= uWanted);
}

TEST_CASE_NAMED(FGalacticAiWarOrders, "Unit::GalacticAiWar::A lost planet drops its orders and a finished ship joins a battle",
                "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    SetCredits(uRebel, 100000.0f);
    unsigned int uShip = 0;
    unsigned int uSquad = 0;
    unsigned int uPlanet = 0;
    for (unsigned int p = 0; p < GalacticSim::Planets() && !(uShip && uSquad); ++p)
    {
        uPlanet = p;
        if (GalacticSim::Planet(p).iOwner == (int)uRebel && GalacticSim::Planet(p).iStationLevel > 0)
        {
            uShip = 0;
            uSquad = 0;
            GalacticProduction::Buy((int)uRebel, p, GalacticProduction::kSpace, TypeOf("Corellian_Corvette"), &uShip);
            GalacticProduction::Buy((int)uRebel, p, GalacticProduction::kGround, TypeOf("Rebel_Infantry_Squad"), &uSquad);
        }
    }
    REQUIRE(uShip);
    REQUIRE(uSquad);
    SUBCASE("the planet changes hands")
    {
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            if (GalacticSim::ObjectAt(i).bAlive && GalacticSim::ObjectAt(i).uPlanet == uPlanet)
            {
                Erase(i);
            }
        }
        GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
        kPlanet.iBaseOwner = (int)uEmpire;
        kPlanet.fControl = 1.0f;
        const float fBefore = Credits(uRebel);
        REQUIRE(PlayTo([&] { return GalacticSim::Planet(uPlanet).fControl < 1.0f; }));
        CHECK(!Orders(uPlanet, GalacticProduction::kSpace, uShip));
        CHECK(!Orders(uPlanet, GalacticProduction::kGround, uSquad));
        CHECK(Credits(uRebel) == fBefore);
    }
    SUBCASE("an enemy waits over the planet when the ship is finished")
    {
        unsigned int uBase = 0;
        while (uBase < GalacticSim::Planets() && GalacticSim::Planet(uBase).iOwner != (int)uEmpire)
        {
            ++uBase;
        }
        REQUIRE(uBase < GalacticSim::Planets());
        PutOver(Detach(Place(uBase, uEmpire, "Tartan_Patrol_Cruiser")), uPlanet, (int)uEmpire);
        const unsigned int uRecords = GalacticConflicts::Records();
        REQUIRE(!GalacticConflicts::AnyOpen());
        REQUIRE(PlayTo([&] { return GalacticConflicts::Records() > uRecords; }));
        const GalacticConflicts::BattleRecord& kRecord = GalacticConflicts::RecordAt(uRecords);
        CHECK(kRecord.uAdmission == GalacticConflicts::kProduction);
        CHECK(kRecord.uPlanet == uPlanet);
        CHECK(!Orders(uPlanet, GalacticProduction::kSpace, uShip));
    }
}

TEST_CASE_NAMED(FGalacticAiWarCancel, "Unit::GalacticAiWar::Nobody cancels an order of a computer player",
                "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uZann = PlayerOf("Underworld");
    const GalacticProduction::Domain kSpace = GalacticProduction::kSpace;
    const char* const pcShip = "Tartan_Patrol_Cruiser";
    SetCredits(uEmpire, 100000.0f);
    SetCredits(uRebel, 5000.0f);
    SetCredits(uZann, 5000.0f);
    unsigned int uSerial = 0;
    unsigned int uPlanet = 0;
    for (unsigned int p = 0; p < GalacticSim::Planets() && !uSerial; ++p)
    {
        uPlanet = p;
        GalacticProduction::Buy((int)uEmpire, p, kSpace, TypeOf(pcShip), &uSerial);
    }
    REQUIRE(uSerial);
    float fEmpire = Credits(uEmpire);
    const int aiSenders[] = {(int)uRebel, (int)uZann, (int)uEmpire, -1, 64};
    for (int iSender : aiSenders)
    {
        CAPTURE(iSender);
        GalacticSim::Command kCommand = {};
        kCommand.uKind = GalacticSim::kCmdCancel;
        kCommand.aiArg[0] = (int)uPlanet;
        kCommand.aiArg[1] = kSpace;
        kCommand.aiArg[3] = iSender;
        strcpy_s(kCommand.acName, pcShip);
        GalacticSim::Push(kCommand);
        Step();
        CHECK(Orders(uPlanet, kSpace, uSerial));
        CHECK(Credits(uEmpire) <= fEmpire);
        fEmpire = Credits(uEmpire);
    }
    CHECK(Credits(uRebel) == 5000.0f);
    CHECK(Credits(uZann) == 5000.0f);
    CHECK(!GalacticProduction::Cancel((int)uRebel, uPlanet, kSpace, 0, TypeOf(pcShip)));
    CHECK(GalacticProduction::Cancel((int)uEmpire, uPlanet, kSpace, 0, TypeOf(pcShip)));
    CHECK(!Orders(uPlanet, kSpace, uSerial));
    CHECK(Credits(uEmpire) > fEmpire);
}

namespace
{
unsigned int suRefusedOrders;

void CountRefusedOrders(const char*, const char* pcLine)
{
    suRefusedOrders += strstr(pcLine, "its orders do not come as commands") ? 1 : 0;
}
}

TEST_CASE_NAMED(FGalacticAiWarSender, "Unit::GalacticAiWar::No command speaks as a computer player", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    const unsigned int uEmpire = PlayerOf("Empire");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    const unsigned int uNaboo = PlanetOf("Naboo");
    const unsigned int uFleet = Detach(Place(uAnaxes, uEmpire, "Tartan_Patrol_Cruiser"));
    const unsigned int uSold = Place(uAnaxes, uEmpire, "Tartan_Patrol_Cruiser");
    const unsigned int uAgent = Agent(uNaboo, uEmpire, "Emperor_Palpatine_Team");
    Step();
    const auto fnPush = [&](unsigned int uKind, int iFirst, int iSecond, int iThird, int iSender) {
        GalacticSim::Command kCommand = {};
        kCommand.uKind = uKind;
        kCommand.aiArg[0] = iFirst;
        kCommand.aiArg[1] = iSecond;
        kCommand.aiArg[2] = iThird;
        kCommand.aiArg[3] = iSender;
        REQUIRE(GalacticSim::Push(kCommand));
        Step();
    };
    fnPush(GalacticSim::kCmdMove, (int)uFleet, (int)PlanetOf("Coruscant"), -1, (int)uEmpire);
    CHECK(!FleetAt(uFleet).bOnLeg);
    fnPush(GalacticSim::kCmdSell, (int)uSold, 0, 0, (int)uEmpire);
    CHECK(GalacticSim::ObjectAt(uSold).bAlive);
    fnPush(GalacticSim::kCmdAbilityPrepare, (int)uAgent, (int)uNaboo, GalacticAbilities::kRemove, (int)uEmpire);
    CHECK(GalacticSim::ObjectAt(uAgent).bAlive);
    fnPush(GalacticSim::kCmdUserPause, 1, 0, 0, (int)uEmpire);
    CHECK(!GalacticClock::UserPaused());
    GalacticClock::SetUserPause(false);
    EawSetLogSink(CountRefusedOrders);
    const int aiSenders[] = {(int)uEmpire, -1, 64};
    for (const int iSender : aiSenders)
    {
        for (unsigned int uKind = 0; uKind < GalacticSim::kCmdKinds; ++uKind)
        {
            CAPTURE(iSender);
            CAPTURE(uKind);
            suRefusedOrders = 0;
            fnPush(uKind, -1, -1, -1, iSender);
            CHECK(suRefusedOrders == 1);
        }
    }
    EawSetLogSink(0);
    CHECK(GalacticFleets::Move((int)uEmpire, uFleet, PlanetOf("Coruscant"), -1));
    CHECK(FleetAt(uFleet).bOnLeg);
}

namespace
{
class ContrastHost
{
public:
    ContrastHost()
    {
        REQUIRE(FocLua::Open());
        FocLuaContrast::Load();
    }

    ~ContrastHost()
    {
        FocLua::Close();
    }
};

const char* const kpcKiller = "Rogue_Squadron_Space";

void DeathStarBattle(unsigned int uRebel, unsigned int uEmpire, bool bKiller)
{
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    Vacate(uAnaxes, (int)uEmpire);
    Place(uAnaxes, uEmpire, "Death_Star_II");
    for (unsigned int i = 0; i < 8; ++i)
    {
        Place(uAnaxes, uRebel, "Calamari_Cruiser");
    }
    if (bKiller)
    {
        const unsigned int uSquad = Place(uAnaxes, uRebel, kpcKiller);
        REQUIRE(GalacticSim::ObjectAt(uSquad).bAlive);
    }
    REQUIRE(GalacticConflicts::Queued(uAnaxes));
    const unsigned int uRecords = GalacticConflicts::Records();
    for (unsigned int i = 0; i < 600 && GalacticConflicts::Records() == uRecords; ++i)
    {
        Step();
    }
    REQUIRE(GalacticConflicts::Records() > uRecords);
}
}

TEST_CASE_NAMED(FGalacticAiWarWait, "Unit::GalacticAiWar::Victory waits behind an open summary", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    ContrastHost kHost;
    const unsigned int uRebel = PlayerOf("Rebel");
    DeathStarBattle(uRebel, PlayerOf("Empire"), true);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    REQUIRE(GalacticVictory::Pending());
    const int iLeft = GalacticVictory::PendingLeft();
    REQUIRE(iLeft > 0);
    Step(300);
    CHECK(!GalacticVictory::Found());
    CHECK(GalacticVictory::PendingLeft() == iLeft);
    const unsigned int uMode = GalacticClock::ModeFrame();
    const unsigned int uBattle = GalacticConflicts::SummaryAt(0).uSerial;
    GalacticConflicts::ReadLosses(uBattle);
    GalacticConflicts::SummaryClosed(uBattle);
    Step((unsigned int)iLeft + 1);
    CHECK(GalacticVictory::Found());
    CHECK(GalacticVictory::FoundFrame() <= uMode + (unsigned int)iLeft);
    CHECK(GalacticVictory::Winner() == (int)uRebel);
}

TEST_CASE_NAMED(FGalacticAiWarSuperweapon, "Unit::GalacticAiWar::Losing the superweapon wins the conquest",
                "[EngineFilter]")
{
    bool bKiller = true;
    SUBCASE("a pilot who can destroy it is there") {}
    SUBCASE("nobody can destroy it")
    {
        bKiller = false;
    }
    Conquest kConquest("Sandbox_Gateways_Rebel");
    kConquest.Begin();
    ContrastHost kHost;
    const unsigned int uRebel = PlayerOf("Rebel");
    DeathStarBattle(uRebel, PlayerOf("Empire"), bKiller);
    CHECK(GalacticVictory::Pending() == bKiller);
    Play(10);
    CHECK(GalacticVictory::Found() == bKiller);
    if (bKiller)
    {
        CHECK(GalacticVictory::Winner() == (int)uRebel);
        CHECK(GalacticVictory::Kind() == GalacticVictory::kSuperweaponDestruction);
    }
}
