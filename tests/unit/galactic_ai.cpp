#include "unit/galactic_testing.h"

#include <math.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticTypes.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Rebel";
const char* const kpcEquations = "XML\\AI\\PERCEPTUALEQUATIONS";

std::vector<std::string> skLines;

void KeepLine(const char*, const char* pcLine)
{
    skLines.push_back(pcLine);
}

struct AiLog
{
    AiLog()
    {
        skLines.clear();
        EawSetLogSink(KeepLine);
    }
    ~AiLog()
    {
        EawSetLogSink(0);
    }
};

unsigned int Logged(const std::string& sText)
{
    unsigned int uCount = 0;
    for (const std::string& sLine : skLines)
    {
        uCount += sLine.find(sText) != std::string::npos ? 1 : 0;
    }
    return uCount;
}

std::string Tag(const std::string& sName, const std::string& sValue)
{
    return "<" + sName + ">" + sValue + "</" + sName + ">\n";
}

void LoadAi()
{
    GalacticAutoResolve::BeginContrast();
    REQUIRE(GalacticAutoResolve::FreezeContrast());
    REQUIRE(GalacticAi::Load(&GalacticSim::Start()));
}

GalacticAiEquations::Value Ask(const char* pcName, int iPlayer = 0, int iTarget = -1)
{
    const unsigned int uEquation = GalacticAiEquations::Find(pcName);
    CAPTURE(pcName);
    REQUIRE(uEquation != GalacticAiEquations::kNone);
    return GalacticAiEquations::Evaluate(uEquation, iPlayer, iTarget);
}

double ValueOf(const char* pcName, int iPlayer = 0, int iTarget = -1)
{
    const GalacticAiEquations::Value kValue = Ask(pcName, iPlayer, iTarget);
    CAPTURE(pcName);
    REQUIRE(kValue.eAnswer == GalacticAi::kAnswerDone);
    return kValue.dValue;
}

bool Fails(const char* pcName, int iPlayer = 0, int iTarget = -1)
{
    return Ask(pcName, iPlayer, iTarget).eAnswer == GalacticAi::kAnswerFailed;
}

bool AddPlan(const char* pcName, const std::vector<const char*>& kEntries)
{
    const GalacticAiData::ForceText kForce = {"MainForce", kEntries.data(), (unsigned int)kEntries.size()};
    GalacticAiData::PlanText kText = {};
    kText.pcName = pcName;
    kText.pcCategory = "Conquer_Opponent | Build_Space_Forces";
    kText.pForces = &kForce;
    kText.uForces = 1;
    kText.bFreeStoreUnits = true;
    kText.bEngagedUnits = true;
    return GalacticAiData::AddPlan(kText);
}
}

TEST_CASE_NAMED(FGalacticAiRules, "Unit::GalacticAi::Equation rules follow the notes", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Zz_Rules.xml",
                   "<?xml version=\"1.0\"?><Equations>\n" + Tag("T_Order", "2 + 3 * 4 - 1") +
                       Tag("T_Left", "10 - 4 - 3") + Tag("T_Divide", "100 / 10 / 5") + Tag("T_Minus", "-2 * -3 - 1") +
                       Tag("T_Compare", "1 + 1 == 2") + Tag("T_Chained", "3 > 2 > 1") +
                       Tag("T_ZeroOver", "0 / 0") + Tag("T_OverZero", "1 / 0") + Tag("T_Reversed", "clamp(2, 3, 1)") +
                       Tag("T_Clamp", "clamp(5, 0, 1) + clamp(-5, 0, 1) + clamp(0.5, 0, 1)") +
                       Tag("T_FailZero", "0 * (1 / 0)") + Tag("T_Call", "Function_t_left.Evaluate * 2") +
                       Tag("T_Level", "DifficultyLevelType[Hard] + AIGoalCategoryType[Hero]") + Tag("RANDOM", "1 # 3") +
                       Tag("T_Left", "1") + "<!-- " + Tag("T_Hidden", "1") + "-->" + "</Equations>",
                   kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    CHECK(ValueOf("T_Order") == 13.0);
    CHECK(ValueOf("T_Left") == 3.0);
    CHECK(ValueOf("T_Divide") == 2.0);
    CHECK(ValueOf("T_Minus") == 5.0);
    CHECK(ValueOf("T_Compare") == 1.0);
    CHECK(ValueOf("T_Chained") == 0.0);
    CHECK(ValueOf("T_ZeroOver") == 0.0);
    CHECK(Fails("T_OverZero"));
    CHECK(Fails("T_Reversed"));
    CHECK(ValueOf("T_Clamp") == 1.5);
    CHECK(Fails("T_FailZero"));
    CHECK(ValueOf("T_Call") == 6.0);
    CHECK(ValueOf("T_Level") == 10.0);
    CHECK(ValueOf("RANDOM") == 2.548753261566162);
    CHECK(ValueOf("RANDOM") == 2.548753261566162);
    CHECK(GalacticAiEquations::Find("T_Hidden") == GalacticAiEquations::kNone);
}

TEST_CASE_NAMED(FGalacticAiHostile, "Unit::GalacticAi::Hostile equations are refused at load", "[EngineFilter]")
{
    AiLog kLog;
    std::string sText = "<Equations>\n" + Tag("T_A", "Function_T_B.Evaluate") + Tag("T_B", "Function_T_C.Evaluate + 1") +
                        Tag("T_C", "Function_T_A.Evaluate") + Tag("T_Self", "1 + Function_T_Self.Evaluate") +
                        Tag("T_Uses", "Function_T_A.Evaluate") +
                        Tag("T_Deep33", std::string(33, '(') + "1" + std::string(33, ')')) +
                        Tag("T_Deep32", std::string(32, '(') + "1" + std::string(32, ')')) +
                        Tag("T_Long", "1" + std::string(64 * 1024, ' ')) + Tag("T_Fits", "1" + std::string(65535, ' ')) +
                        Tag("T_Open", "(1 + 2") + Tag("T_Words", "1 2") + Tag("T_Call", "sqrt(4)") +
                        Tag("T_Infinite", "1e999") + Tag("T_Text", "\"Kuat\" + 1") +
                        Tag("T_Converter", "AIGoalCategoryType[Nothing]") +
                        Tag("T_Moving", "Variable_Self.StructureCount {Parameter_Count = Game.Age}") +
                        Tag("T_Unknown", "Variable_Self.NoSuchToken") + Tag("T_0", "1 + 1");
    for (int i = 1; i <= 20; ++i)
    {
        const std::string sCall = "Function_T_" + std::to_string(i - 1) + ".Evaluate";
        sText += Tag("T_" + std::to_string(i), sCall + " + " + sCall);
    }
    Overlay kOverlay;
    kOverlay.Write("Zz_Hostile.xml", sText + Tag("T_Next", "3") + "</Equations>", kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    for (const char* pcName : {"T_A", "T_B", "T_C", "T_Self", "T_Deep33", "T_Long", "T_Open", "T_Words", "T_Call",
                               "T_Infinite", "T_Text", "T_Converter", "T_Moving", "T_14"})
    {
        CAPTURE(pcName);
        CHECK(GalacticAiEquations::Find(pcName) == GalacticAiEquations::kNone);
        CHECK(Logged(std::string("galactic ai equation ") + pcName + ": refused") == 1);
    }
    CHECK(Logged("galactic ai equation T_") == 14);
    CHECK(ValueOf("T_Deep32") == 1.0);
    CHECK(ValueOf("T_Fits") == 1.0);
    CHECK(ValueOf("T_13") == 16384.0);
    CHECK(ValueOf("T_Next") == 3.0);
    CHECK(Fails("T_Uses"));
    CHECK(Fails("T_15"));
    CHECK(Fails("T_Unknown"));
    CHECK(Fails("T_Unknown"));
    CHECK(Logged("NOSUCHTOKEN is not ready") == 1);
}

TEST_CASE_NAMED(FGalacticAiStock, "Unit::GalacticAi::Stock AI data loads complete", "[EngineFilter]")
{
    AiLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    CHECK(GalacticAiEquations::Count() == 381);
    CHECK(GalacticAiData::Goals() == 194);
    CHECK(Logged("galactic ai") == 1);
    CHECK(GalacticAiData::AiPlayers() == 2);
    CHECK(!GalacticAi::Load(&GalacticSim::Start()));
    unsigned int uLargest = 0;
    for (unsigned int i = 0; i < GalacticAiEquations::Count(); ++i)
    {
        uLargest = GalacticAiEquations::Expanded(i) > GalacticAiEquations::Expanded(uLargest) ? i : uLargest;
    }
    MESSAGE("largest " << GalacticAiEquations::Name(uLargest) << " " << GalacticAiEquations::Expanded(uLargest));

    const struct
    {
        const char* pcName;
        unsigned int uSets;
    } kakTypes[] = {{"BasicEmpire", 10}, {"BasicRebel", 10}, {"AI_Player_Underworld", 9}};
    for (const auto& kType : kakTypes)
    {
        CAPTURE(kType.pcName);
        unsigned int uType = 0;
        while (uType < GalacticAiData::PlayerTypes() &&
               _stricmp(GalacticAiData::PlayerTypeAt(uType).acName, kType.pcName) != 0)
        {
            ++uType;
        }
        REQUIRE(uType < GalacticAiData::PlayerTypes());
        CHECK(GalacticAiData::PlayerTypeAt(uType).kSets.uCount == kType.uSets);
        CHECK(GalacticAiData::PlayerTypeAt(uType).kTemplates.uCount > 0);
    }

    REQUIRE(AddPlan("T_Plan", {"Fighter | Bomber = 2, 5", "Corvette = 30%", "TaskForceRequired", "DenyHeroAttach",
                               "MinimumTotalSize = 3", "X_Wing_Nothing = 1", "Kuat = 4, 0", "-Kuat"}));
    CHECK(!AddPlan("t_plan", {"Fighter = 1"}));
    const GalacticAiData::Plan& kPlan = GalacticAiData::PlanAt(0);
    CHECK(kPlan.kGoals.uCount == 2);
    CHECK(!kPlan.bHeroes);
    CHECK(kPlan.bSpecialWeapons);
    const GalacticAiData::Force& kForce = GalacticAiData::ForceAt(kPlan.kForces.uFirst);
    CHECK(kForce.bRequired);
    CHECK(kForce.iMinSize == 3);
    REQUIRE(kForce.kTeams.uCount == 3);
    const GalacticAiData::Team& kFirst = GalacticAiData::TeamAt(kForce.kTeams.uFirst);
    CHECK(kFirst.iMin == 2);
    CHECK(kFirst.iMax == 5);
    CHECK(kFirst.kTypes.uCount > 0);
    CHECK(GalacticAiData::TeamAt(kForce.kTeams.uFirst + 1).iPercent == 30);
    CHECK(GalacticAiData::TeamAt(kForce.kTeams.uFirst + 2).iMax == 4);
    CHECK(GalacticAiData::TeamAt(kForce.kTeams.uFirst + 2).kTypes.uCount == 0);
}

TEST_CASE_NAMED(FGalacticAiSeat, "Unit::GalacticAi::A switched seat is played by the AI", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    const int iHuman = GalacticSim::Local();
    REQUIRE(GalacticSim::Player((unsigned int)iHuman).bHuman);
    LoadAi();
    CHECK(!GalacticAiData::Plays(iHuman));
    CHECK(GalacticAiData::HumanSeat(iHuman));
    const unsigned int uPlayers = GalacticAiData::AiPlayers();
    unsigned int uHome = 0;
    while (uHome < GalacticSim::Planets() && GalacticSim::Planet(uHome).iOwner != iHuman)
    {
        ++uHome;
    }
    REQUIRE(uHome < GalacticSim::Planets());
    const FocDatabase::Object uSquad = GalacticTesting::TypeOf("Imperial_Stormtrooper_Squad");
    const float fSeconds = GalacticProduction::Seconds(iHuman, uHome, uSquad);
    REQUIRE(fSeconds > 0.0f);
    GalacticAi::End();

    GalacticAiData::SeatForTests(iHuman, "BasicRebel");
    LoadAi();
    CHECK(GalacticAiData::Plays(iHuman));
    CHECK(GalacticAiData::HumanSeat(iHuman));
    CHECK(!GalacticAiData::Is_AI_Player(iHuman));
    CHECK(GalacticAiData::Is_AI_Player((int)PlayerOf("Empire")));
    CHECK(GalacticSim::Player((unsigned int)iHuman).bHuman);
    CHECK(GalacticAiData::AiPlayers() == uPlayers + 1);
    const GalacticAiData::Row& kSeat = GalacticAiData::Get_Difficulty_Adjustment(iHuman);
    CHECK(kSeat.dContrast == 1.1);
    CHECK(kSeat.dBuildTime == 0.8);
    CHECK(kSeat.dGoalSleep == 0.0);
    CHECK(ValueOf("Blockade_Wait_Time", iHuman) == 0.0);
    const GalacticAiData::Row& kOther = GalacticAiData::Get_Difficulty_Adjustment((int)PlayerOf("Empire"));
    CHECK(kOther.dContrast == 1.1);
    CHECK(kOther.dBuildTime == 0.8);
    CHECK(kOther.dGoalSleep == 0.0);
    CHECK(GalacticProduction::Seconds(iHuman, uHome, uSquad) == fSeconds);
    SetCredits(iHuman, 100.0f);
    GalacticEconomy::AdjustCredits(iHuman, 10.0f, false);
    CHECK(Credits(iHuman) == 110.0f);
    const GalacticAi::Hooks kHooks = {};
    GalacticAi::SetHooks(&kHooks);
    for (int iPlayer : {iHuman, (int)PlayerOf("Empire")})
    {
        GalacticAiBudget::Initialize(iPlayer);
        GalacticAi::Fiscal(iPlayer, 450.0f, 45.0f);
        CHECK(GalacticAiBudget::AccountOf(iPlayer).fServiceIncome == (iPlayer == iHuman ? 0.0f : 10.0f));
    }
    GalacticAi::SetHooks(0);
    GalacticAi::End();

    LoadAi();
    CHECK(!GalacticAiData::Plays(iHuman));
    CHECK(GalacticAiData::AiPlayers() == uPlayers);
}

TEST_CASE_NAMED(FGalacticAiDifficulty, "Unit::GalacticAi::The chosen difficulty reaches the AI", "[EngineFilter]")
{
    const struct
    {
        int iLevel;
        double dContrast;
        double dBuildTime;
        double dCredits;
    } kakLevels[] = {{1, 0.67, 1.5, 0.5}, {2, 1.1, 0.8, 1.0}, {3, 1.15, 0.6, 1.2}};
    for (const auto& kLevel : kakLevels)
    {
        CAPTURE(kLevel.iLevel);
        const GalacticTesting::Difficulty kDifficulty(kLevel.iLevel);
        Conquest kConquest(kpcGateways);
        kConquest.Begin();
        LoadAi();
        const int iEmpire = (int)PlayerOf("Empire");
        const GalacticAiData::Row& kRow = GalacticAiData::Get_Difficulty_Adjustment(iEmpire);
        CHECK(kRow.dContrast == kLevel.dContrast);
        CHECK(kRow.dBuildTime == kLevel.dBuildTime);
        CHECK(kRow.dGoalSleep == 0.0);
        CHECK(kRow.dCredits == kLevel.dCredits);
        CHECK(ValueOf("Blockade_Wait_Time", iEmpire) == (kLevel.iLevel == 3 ? 20.0 : 90.0));
        GalacticAi::End();
    }
}

TEST_CASE_NAMED(FGalacticAiMembers, "Unit::GalacticAi::A hero in his team counts as a unit", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Heart_Of_The_Maw_Underworld");
    kConquest.Begin();
    const int iZann = (int)PlayerOf("Underworld");
    GalacticAiData::SeatForTests(iZann, "AI_Player_Underworld");
    LoadAi();
    CHECK(ValueOf("Should_Save_For_Corruption", iZann) == 0.0);
    GalacticAi::End();
    const FocDatabase::Object uTeam = TypeOf("Underworld_Saboteur_Team");
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        GalacticSim::SimObject& kObject = GalacticSim::EditObject(i);
        kObject.bAlive = kObject.bAlive && GalacticSim::HeldType(kObject) != uTeam;
    }
    LoadAi();
    CHECK(ValueOf("Should_Save_For_Corruption", iZann) == 1.0);
}

TEST_CASE_NAMED(FGalacticAiGoalOrder, "Unit::GalacticAi::Goals keep the table order", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    unsigned int uSet = 0;
    while (uSet < GalacticAiData::Sets() &&
           _stricmp(GalacticAiData::SetAt(uSet).acName, "BasicOffensiveSpaceSet") != 0)
    {
        ++uSet;
    }
    REQUIRE(uSet < GalacticAiData::Sets());
    const GalacticAiData::Range kEntries = GalacticAiData::SetAt(uSet).kEntries;
    std::vector<std::string> kNames;
    for (unsigned int i = 0; i < 5 && i < kEntries.uCount; ++i)
    {
        kNames.push_back(GalacticAiData::GoalAt(GalacticAiData::EntryAt(kEntries.uFirst + i).uGoal).acName);
    }
    CHECK(kNames == std::vector<std::string>(
                        {"Destroy_Unit", "Destroy_Unit_Minimal", "Sweep_Area", "Disable_Unit", "Bomb_Unit"}));
}

TEST_CASE_NAMED(FGalacticAiPlanOrder, "Unit::GalacticAi::Plans keep their own table order", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    for (const char* pcName : {"DESTROYUNIT", "SWEEPAREA", "BOMBUNIT", "DISABLEUNIT", "ESCORT", "HIDETRANSPORTS",
                               "SCOUT", "RETURNTOBASE", "TURBOATTACK", "ARTILLERY"})
    {
        REQUIRE(AddPlan(pcName, {"Fighter = 1"}));
    }
    REQUIRE(GalacticAiData::OrderPlans());
    std::vector<std::string> kNames;
    for (unsigned int i = 0; i < GalacticAiData::Plans(); ++i)
    {
        kNames.push_back(GalacticAiData::PlanAt(i).acName);
    }
    CHECK(kNames == std::vector<std::string>({"DESTROYUNIT", "SCOUT", "DISABLEUNIT", "RETURNTOBASE", "HIDETRANSPORTS",
                                              "SWEEPAREA", "BOMBUNIT", "ESCORT", "TURBOATTACK", "ARTILLERY"}));

    GalacticAi::End();
    LoadAi();
    std::vector<std::string> kExpected;
    for (int i = 0; i < 1024; ++i)
    {
        kExpected.push_back("PLAN_" + std::to_string(i));
        REQUIRE(AddPlan(kExpected.back().c_str(), {"Fighter = 1"}));
    }
    CHECK(!AddPlan("PLAN_LAST", {"Fighter = 1"}));
    REQUIRE(GalacticAiData::OrderPlans());
    kNames.clear();
    for (unsigned int i = 0; i < GalacticAiData::Plans(); ++i)
    {
        kNames.push_back(GalacticAiData::PlanAt(i).acName);
    }
    std::sort(kNames.begin(), kNames.end());
    std::sort(kExpected.begin(), kExpected.end());
    CHECK(kNames == kExpected);
}

TEST_CASE_NAMED(FGalacticAiHolds, "Unit::GalacticAi::Held counts expire one frame late", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Zz_Holds.xml",
                   "<Equations>\n" +
                       Tag("T_Target", "Variable_Target.StructureCount {Parameter_Type = \"E_Ground_Barracks\"}") +
                       Tag("T_Player", "Variable_Self.StructureCount {Parameter_Type = \"E_Ground_Barracks\", "
                                       "Parameter_Type = \"T_Nothing\"}") +
                       Tag("T_Has", "Variable_Self.HasStructure {Parameter_Type = \"R_Ground_Barracks\"}") +
                       "</Equations>",
                   kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const unsigned int uEmpire = PlayerOf("Empire");
    unsigned int uPlanet = 0;
    while (uPlanet < GalacticSim::Planets() && GalacticSim::Planet(uPlanet).iControlPlayer != (int)uEmpire)
    {
        ++uPlanet;
    }
    REQUIRE(uPlanet < GalacticSim::Planets());
    const auto fnTarget = [&]() { return ValueOf("T_Target", (int)uEmpire, (int)uPlanet); };
    const auto fnPlayer = [&]() { return ValueOf("T_Player", (int)uEmpire); };
    const auto fnHas = [&]() { return ValueOf("T_Has", (int)uEmpire); };

    REQUIRE(GalacticClock::SyncFrame() == 0);
    const double dAtZero = fnTarget();
    Place(uPlanet, uEmpire, "E_Ground_Barracks");
    CHECK(fnTarget() == dAtZero + 1.0);

    Step();
    REQUIRE(GalacticClock::SyncFrame() > 0);
    const double dTarget = fnTarget();
    const double dPlayer = fnPlayer();
    REQUIRE(dTarget == dAtZero + 1.0);
    REQUIRE(fnHas() == 0.0);
    Place(uPlanet, uEmpire, "E_Ground_Barracks");
    Place(uPlanet, uEmpire, "R_Ground_Barracks");
    Step(60);
    CHECK(fnTarget() == dTarget);
    Step();
    CHECK(fnTarget() == dTarget + 1.0);
    Step(29);
    CHECK(fnHas() == 0.0);
    Step();
    CHECK(fnHas() == 1.0);
    Step(29);
    CHECK(fnPlayer() == dPlayer);
    Step();
    CHECK(fnPlayer() == dPlayer + 1.0);
}

TEST_CASE_NAMED(FGalacticAiCounts, "Unit::GalacticAi::Counts read a hand built galaxy", "[EngineFilter]")
{
    const char* const kpcFront = "R_Ground_Barracks";
    const char* const kpcBack = "R_Ground_Light_Vehicle_Factory";
    const auto fnToken = [](const std::string& sName, const std::string& sToken, const std::string& sType,
                            const std::string& sRest = "") {
        return Tag(sName, sToken + " {Parameter_Type = \"" + sType + "\"" + sRest + "}");
    };
    const std::string sComplete = ", Parameter_Only_Consider_Complete = 1";
    Overlay kOverlay;
    kOverlay.Write("Zz_Counts.xml",
                   "<Equations>\n" + fnToken("T_CountBack", "Variable_Target.StructureCount", kpcBack) +
                       fnToken("T_CountBuilt", "Variable_Target.StructureCount", kpcBack, sComplete) +
                       fnToken("T_HasFront", "Variable_Target.HasStructure", kpcFront) +
                       fnToken("T_HasBack", "Variable_Target.HasStructure", kpcBack) +
                       fnToken("T_HasBuilt", "Variable_Target.HasStructure", kpcFront, sComplete) +
                       fnToken("T_Unit", "Variable_Self.HasUnit", kpcBack) +
                       fnToken("T_UnitBuilt", "Variable_Self.HasUnit", kpcBack, sComplete) +
                       Tag("T_NoType", "Variable_Self.StructureCount") +
                       Tag("T_Bases", "Variable_Self.NumGroundbaseOfLevel") + "</Equations>",
                   kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const unsigned int uRebel = PlayerOf("Rebel");
    SetCredits(uRebel, 100000.0f);
    const auto fnBuys = [&](unsigned int uAt, const char* pcType) {
        return GalacticProduction::Buy((int)uRebel, uAt, GalacticProduction::kGround, TypeOf(pcType));
    };
    unsigned int uPlanet = 0;
    while (uPlanet < GalacticSim::Planets() &&
           !(GalacticSim::Planet(uPlanet).iControlPlayer == (int)uRebel && fnBuys(uPlanet, kpcFront) &&
             fnBuys(uPlanet, kpcBack)))
    {
        ++uPlanet;
    }
    REQUIRE(uPlanet < GalacticSim::Planets());
    Step();
    const int iRebel = (int)uRebel;
    const int iPlanet = (int)uPlanet;
    const double dBuilt = ValueOf("T_CountBuilt", iRebel, iPlanet);
    CHECK(ValueOf("T_CountBack", iRebel, iPlanet) == dBuilt + 1.0);
    CHECK(ValueOf("T_HasFront", iRebel, iPlanet) == 1.0);
    CHECK(ValueOf("T_HasBack", iRebel, iPlanet) == 0.0);
    CHECK(ValueOf("T_HasBuilt", iRebel, iPlanet) == 0.0);
    CHECK(ValueOf("T_Unit", iRebel) == 1.0);
    CHECK(ValueOf("T_UnitBuilt", iRebel) == (GalacticProduction::BuiltCount(iRebel, TypeOf(kpcBack)) ? 1.0 : 0.0));
    CHECK(Fails("T_CountBack", iRebel));
    CHECK(Fails("T_NoType", iRebel));
    unsigned int uEmpty = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        bool bOwns = false;
        for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
        {
            bOwns = bOwns || GalacticSim::Planet(p).iControlPlayer == (int)i;
        }
        CAPTURE(i);
        if (!bOwns)
        {
            ++uEmpty;
            CHECK(ValueOf("T_NoType", (int)i) == 0.0);
            CHECK(ValueOf("T_Bases", (int)i) == 0.0);
        }
    }
    CHECK(uEmpty > 0);
}

namespace
{
const char* const kapcReady[] = {
    "Allow_Blind_Ground_Production", "Allow_Blind_Space_Production", "BasicEmpireInformationBudgetAllocation",
    "BasicEmpireInfrastructureBudgetAllocation", "BasicEmpireMajorItemBudgetAllocation",
    "BasicEmpireOffensiveBudgetAllocation", "BasicRebelInformationBudgetAllocation",
    "BasicRebelInfrastructureBudgetAllocation", "BasicRebelOffensiveBudgetAllocation",
    "Can_Build_Offensive_Space", "Can_Park_Ground_Unit", "Can_Reclaim_Excess_MajorItem_Budget", "Defense_Level",
    "DefensiveValue", "EmpireTechUpgradeInformationAllocation", "EmpireTechUpgradeInfrastructureAllocation",
    "EmpireTechUpgradeMajorItemAllocation", "EmpireTechUpgradeOffensiveAllocation",
    "Empire_Should_Upgrade_Tech", "Empire_Tech_Trigger", "Empire_Tech_Untrigger",
    "Enemy_Global_Land_Unit_Raw_Total", "Enemy_Global_Space_Unit_Raw_Total", "Enemy_Present",
    "Friendly_Global_Land_Unit_Raw_Total", "Friendly_Global_Space_Unit_Raw_Total",
    "Friendly_Land_Unit_Raw_Total", "Friendly_Space_Unit_Raw_Total", "GenericPlanetValue", "Global_Scout_Need",
    "Ground_Priority_Defense_Score", "Has_Enough_Bases_For_Tech", "Has_Enough_Space_Force_Globally",
    "Is_Connected_To_Enemy", "Is_Connected_To_Me", "Is_Home_Planet", "Is_Neglected_By_My_Opponent_Space",
    "Land_Tactical_Budget", "Land_Tactical_Budget_Clamped", "Low_Ground_Defense_Score",
    "Low_Space_Defense_Score", "Needs_Base_Shield", "Needs_Better_Buying_Capability_Space", "Needs_Cantina",
    "Needs_Groundbase_Upgrade", "Needs_Ground_Infiltrator_Facility", "Needs_Hutt_Palace",
    "Needs_Initial_Groundbase", "Needs_Initial_Starbase", "Needs_Jamming_Station", "Needs_Magic_Ground_Defense",
    "Needs_Magic_Ground_Defense_Easy", "Needs_Magic_Ground_Defense_Hard", "Needs_Magic_Space_Defense",
    "Needs_Magic_Space_Defense_Easy", "Needs_Mining_Facility", "Needs_More_Space_Force_Globally",
    "Needs_Scanner", "Needs_Starbase_Upgrade", "Needs_Turbolasers", "Needs_Weapon",
    "Need_Advanced_Vehicle_Factory", "Need_Barracks", "Need_Comm_Array", "Need_First_Research_Facility",
    "Need_Heavy_Vehicle_Factory", "Need_Light_Vehicle_Factory", "Need_Officer_Academy",
    "Need_Research_Facility", "Need_Tech_Upgrade_Unblocked", "Need_To_Flush_MajorItem_Budget", "One",
    "Should_Build_Underworld_Barracks", "Should_Build_Underworld_Droid_Works", "Should_Build_Underworld_Palace",
    "Should_Build_Underworld_Vehicle_Factory", "Should_Save_For_Corruption",
    "Should_Save_For_Desirable_Structures", "Should_Shutdown_Offense_For_Story_Campaign",
    "Should_Underworld_Build_Starbase", "Should_Underworld_Save_For_Desirable_Structures",
    "Space_Priority_Defense_Score", "TechUpgradeBudgetRequirement",
    "Underworld_Infrastructure_Budget_Allocation", "Underworld_Offensive_Budget_Allocation", "Zero",
    "Can_Afford_Steal_Tech", "Can_Corrupt_Planet", "Can_Make_Black_Market_Purchase",
    "Can_Sabotage_Planet", "First_Attack_Allowed",
    "Ground_Force_Limit_For_Unrestricted_Grab", "Is_AI_And_Should_Be_Ignored",
    "Is_Good_Ground_Grab_Target", "Is_Good_Invasion_Target", "Is_Good_Raid_Target", "Is_Good_Slice_Target",
    "Is_Good_Weaken_Target", "Needs_Blockade_Lifted", "Needs_Scouting",
    "Needs_Smuggler_Removed", "Need_To_Reconnect_Islands", "Num_Enemy_Land_Territories",
    "Num_Enemy_Space_Territories", "Should_Conquer_Opponent_Planet",
    "Should_Conquer_Pirate_Planet", "Should_Corrupt_Planet", "Should_Hack_Super_Weapon",
    "Should_Make_Black_Market_Purchase", "Should_Perform_Unrestricted_Grab_Land",
    "Should_Perform_Unrestricted_Grab_Space", "Should_Remove_Corruption", "Should_Sabotage_Planet",
    "Space_Contrast", "Space_Force_Limit_For_Unrestricted_Grab", "Suitable_Smuggler_Target",
    "System_Recon_Relevance", "Want_To_Fire_DS",
};

std::string skModule;
std::string skParameter;
int siAskedPlayer;
int siAskedTarget;
GalacticAi::Answer seAnswer;

GalacticAi::Answer AnswerScript(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter, double* pdOut)
{
    skModule = pcModule;
    skParameter = pcParameter ? pcParameter : "";
    siAskedPlayer = iPlayer;
    siAskedTarget = iTarget;
    *pdOut = 2.5;
    return seAnswer;
}

struct ScriptHook
{
    GalacticAi::Hooks kHooks = {};

    ScriptHook()
    {
        kHooks.pfnEvaluate = AnswerScript;
        seAnswer = GalacticAi::kAnswerDone;
        GalacticAi::SetHooks(&kHooks);
    }
    ~ScriptHook()
    {
        GalacticAi::SetHooks(0);
    }
};
}

TEST_CASE_NAMED(FGalacticAiForces, "Unit::GalacticAi::Force shares add up", "[EngineFilter]")
{
    const std::string sFriend = "Variable_Target.FriendlyForce.";
    const std::string sEnemy = "Variable_Target.EnemyForce.";
    Overlay kOverlay;
    kOverlay.Write("Zz_Forces.xml",
                   "<Equations>\n" + Tag("T_Space", sFriend + "SpaceTotalUnnormalized") +
                       Tag("T_Ground", sFriend + "GroundTotalUnnormalized") +
                       Tag("T_SpaceShare", sFriend + "SpaceTotal") + Tag("T_GroundShare", sFriend + "GroundTotal") +
                       Tag("T_SpaceOfSide", sFriend + "SpaceTotalNBTD") +
                       Tag("T_Most", sEnemy + "SpaceTotalNBPTM") + Tag("T_Nearby", sEnemy + "NearbySpaceTotal") +
                       Tag("T_Flat", sEnemy + "NearbySpaceTotal {Parameter_Attenuator = 0}") +
                       Tag("T_Here", sEnemy + "HasSpaceForce") + Tag("T_EnemySum", "Game.EnemyForce.SpaceTotalUnnormalized") +
                       Tag("T_Held", "Variable_Target.EnemyForce.SpaceTotalUnnormalized") + "</Equations>",
                   kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(GalacticClock::SyncFrame() == 0);
    const int iRebel = (int)PlayerOf("Rebel");
    const int iEmpire = (int)PlayerOf("Empire");
    const int iHutt = (int)PlayerOf("Underworld");
    unsigned int uPlanet = 0;
    while (uPlanet < GalacticSim::Planets() && GalacticSim::Planet(uPlanet).iControlPlayer != iEmpire)
    {
        ++uPlanet;
    }
    REQUIRE(uPlanet < GalacticSim::Planets());
    const int iPlanet = (int)uPlanet;
    const double dSpace = ValueOf("T_Space", iEmpire, iPlanet);
    const double dGround = ValueOf("T_Ground", iEmpire, iPlanet);
    Place(uPlanet, (unsigned int)iEmpire, "TIE_Interceptor_Squadron");
    Place(uPlanet, (unsigned int)iEmpire, "TIE_Interceptor_Squadron");
    Place(uPlanet, (unsigned int)iEmpire, "Imperial_Stormtrooper_Squad");
    CHECK(ValueOf("T_Space", iEmpire, iPlanet) == dSpace + 2.0 * 420.0);
    CHECK(ValueOf("T_Ground", iEmpire, iPlanet) == dGround + 126.0);

    const FocCampaign::Start& kStart = GalacticSim::Start();
    double dEmpire = 0.0;
    double dRebel = 0.0;
    double dHutt = 0.0;
    double dMost = 0.0;
    double dNear = 0.0;
    double dFlat = 0.0;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        if (GalacticSim::Planet(p).bBackground)
        {
            continue;
        }
        const double dAt = ValueOf("T_Space", iEmpire, (int)p);
        const double dRebelAt = ValueOf("T_Space", iRebel, (int)p);
        const double dHuttAt = ValueOf("T_Space", iHutt, (int)p);
        dEmpire += dAt;
        dRebel += dRebelAt;
        dHutt += dHuttAt;
        dMost = std::max(dMost, dAt + dHuttAt);
        double dSum = 0.0;
        for (unsigned int i = 0; i < 3; ++i)
        {
            const double dStep = (double)kStart.akPlanets[p].afPos[i] - kStart.akPlanets[uPlanet].afPos[i];
            dSum += dStep * dStep;
        }
        bool bNear = sqrt(dSum) <= FocCampaign::MoveRange();
        for (unsigned int r = 0; r < kStart.uRoutes; ++r)
        {
            bNear = bNear || (kStart.akRoutes[r].uA == p && kStart.akRoutes[r].uB == uPlanet) ||
                    (kStart.akRoutes[r].uB == p && kStart.akRoutes[r].uA == uPlanet);
        }
        dNear += bNear ? dAt + dHuttAt : 0.0;
        dFlat += bNear ? (1.0 - sqrt(dSum) / FocCampaign::MoveRange()) * (dAt + dHuttAt) : 0.0;
    }
    const double dHere = ValueOf("T_Space", iEmpire, iPlanet);
    CHECK(ValueOf("T_EnemySum", iRebel) == doctest::Approx(dEmpire + dHutt));
    CHECK(ValueOf("T_SpaceOfSide", iEmpire, iPlanet) == doctest::Approx(dHere / dEmpire));
    CHECK(ValueOf("T_SpaceShare", iEmpire, iPlanet) == doctest::Approx(dHere / (dEmpire + dRebel + dHutt)));
    CHECK(ValueOf("T_Most", iRebel, iPlanet) == doctest::Approx((dHere + ValueOf("T_Space", iHutt, iPlanet)) / dMost));
    CHECK(ValueOf("T_Nearby", iRebel, iPlanet) == doctest::Approx(dNear / (dEmpire + dRebel + dHutt)));
    CHECK(ValueOf("T_Flat", iRebel, iPlanet) == doctest::Approx(dFlat / (dEmpire + dRebel + dHutt)));
    CHECK(ValueOf("T_Nearby", iRebel, iPlanet) >= dHere / (dEmpire + dRebel + dHutt));
    CHECK(ValueOf("T_Here", iRebel, iPlanet) == 1.0);
    CHECK(ValueOf("T_GroundShare", iEmpire, iPlanet) > 0.0);
    CHECK(ValueOf("T_Held", iRebel, iPlanet) == dHere + ValueOf("T_Space", iHutt, iPlanet));
    CHECK(ValueOf("T_Held", iEmpire, iPlanet) ==
          ValueOf("T_Space", iRebel, iPlanet) + ValueOf("T_Space", iHutt, iPlanet));

    const unsigned short* pusSites = 0;
    const unsigned int uSites = GalacticAiReach::Sites(iEmpire, uPlanet, GalacticAiData::kReachFriendlyOnly, &pusSites);
    REQUIRE(uSites > 0);
    CHECK(pusSites[0] == uPlanet);
    for (unsigned int i = 0; i < uSites; ++i)
    {
        CHECK(GalacticSim::Planet(pusSites[i]).iOwner == iEmpire);
    }
    CHECK(GalacticAiReach::Sites(iHutt, uPlanet, GalacticAiData::kReachFriendlyIgnoreThreat, &pusSites) == 0);
    CHECK(GalacticAiReach::Sites(iHutt, uPlanet, GalacticAiData::kReachAny, &pusSites) > 0);
}

TEST_CASE_NAMED(FGalacticAiReady, "Unit::GalacticAi::Every ready equation answers", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    Step();
    LoadAi();
    const ScriptHook kHook;
    const int iEmpire = (int)PlayerOf("Empire");
    unsigned int uPrinted = 0;
    while (uPrinted < GalacticSim::Planets() && GalacticSim::Planet(uPrinted).iControlPlayer != iEmpire)
    {
        ++uPrinted;
    }
    REQUIRE(uPrinted < GalacticSim::Planets());
    for (const char* pcName : kapcReady)
    {
        CAPTURE(pcName);
        CHECK(GalacticAiEquations::Ready(GalacticAiEquations::Find(pcName)));
        for (unsigned int i = 0; i < GalacticAiData::AiPlayers() + 1; ++i)
        {
            const int iPlayer = (int)PlayerOf(i == 0 ? "Empire" : i == 1 ? "Underworld" : "Rebel");
            for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
            {
                if (GalacticSim::Planet(p).bBackground)
                {
                    continue;
                }
                CHECK(isfinite(ValueOf(pcName, iPlayer, (int)p)));
            }
        }
    }
    REQUIRE(std::string(GalacticSim::PlanetName(uPrinted)) == "Abregado_Rae");
    const int iPrinted = (int)uPrinted;
    CHECK(ValueOf("GenericPlanetValue", iEmpire, iPrinted) == doctest::Approx(13.9625 / 30.0));
    CHECK(ValueOf("Needs_Initial_Starbase", iEmpire, iPrinted) == 0.0);
    CHECK(ValueOf("Needs_Initial_Groundbase", iEmpire, iPrinted) ==
          doctest::Approx(50.0 * (1.0 - (9.0 / 27.0 - 0.33))));
    CHECK(ValueOf("Friendly_Space_Unit_Raw_Total", iEmpire, iPrinted) == 2500.0 + 3.0 * (245.0 + 240.0));
    CHECK(ValueOf("Low_Space_Defense_Score", iEmpire, iPrinted) == doctest::Approx(1.0 - 3955.0 / 32425.0));
    CHECK(ValueOf("Needs_Scouting", iEmpire, iPrinted) == 0.0);
}

namespace
{
void WriteIslands(Overlay& kOverlay, const std::string& sExtra)
{
    const struct
    {
        const char* pcPlanet;
        const char* pcPosition;
    } kakPlaces[] = {{"Abregado_Rae", "0, 0, 0"},
                     {"AetenII", "80, 0, 0"},
                     {"Alderaan", "160, 0, 0"},
                     {"AlzocIII", "160, 50, 0"},
                     {"Anaxes", "240, 0, 0"}};
    std::string sPlanets = kOverlay.Retail("Planets.xml");
    std::string sLocations;
    const std::string sTag = "<Galactic_Position>";
    for (const auto& kPlace : kakPlaces)
    {
        const size_t uPlanet = sPlanets.find(std::string("<Planet Name=\"") + kPlace.pcPlanet + "\"");
        REQUIRE(uPlanet != std::string::npos);
        const size_t uFrom = sPlanets.find(sTag, uPlanet) + sTag.size();
        sPlanets.replace(uFrom, sPlanets.find('<', uFrom) - uFrom, kPlace.pcPosition);
        sLocations += std::string(kPlace.pcPlanet) + ", ";
    }
    kOverlay.Write("Zz_Islands.xml",
                   "<?xml version=\"1.0\"?><Equations>\n" +
                       Tag("T_Share", "Variable_Self.WorstIslandFractionOfLargest") +
                       Tag("T_Force", "Variable_Target.ConnectsIsolatedPlanetsByForce") +
                       Tag("T_Largest", "Variable_Target.ConnectsLargestIslands") +
                       Tag("T_Space", "Variable_Target.TimeSinceSpaceConflict") +
                       Tag("T_Ground", "Variable_Target.TimeSinceGroundConflict") +
                       Tag("T_Seen", "Variable_Target.EnemyForce.HasSpaceUnitsBitfield "
                                     "{Parameter_Type = \"Nebulon_B_Frigate\", Parameter_Type = \"Star_Destroyer\"}") +
                       "</Equations>",
                   kpcEquations);
    kOverlay.Write("Planets.xml", sPlanets);
    kOverlay.Write("Campaigns_Underworld_GC.xml",
              "<?xml version=\"1.0\"?><Campaigns>\n<Campaign Name=\"T_Islands\">\n" + Tag("Campaign_Set", "T_Islands") +
                  Tag("Locations", sLocations) + Tag("Home_Location", "Rebel, Alderaan") +
                  Tag("Home_Location", "Empire, Abregado_Rae") + Tag("Starting_Active_Player", "Rebel") +
                  Tag("AI_Player_Control", "Empire, BasicEmpire") + Tag("AI_Player_Control", "Rebel, SandboxHuman") +
                  Tag("Starting_Forces", "Empire, Abregado_Rae, Empire_Star_Base_1") +
                  Tag("Starting_Forces", "Empire, AetenII, Empire_Star_Base_1") +
                  Tag("Starting_Forces", "Empire, Anaxes, Empire_Star_Base_1") +
                  Tag("Starting_Forces", "Rebel, Alderaan, Rebel_Star_Base_1") + sExtra + "</Campaign>\n</Campaigns>");
}

void CheckConnectors(int iPlayer, bool bAlderaanByForce, bool bAlzocByForce)
{
    for (const char* pcName : {"Abregado_Rae", "AetenII", "Alderaan", "AlzocIII", "Anaxes"})
    {
        CAPTURE(pcName);
        const int iPlanet = (int)PlanetOf(pcName);
        const bool bAlderaan = std::string(pcName) == "Alderaan";
        const bool bAlzoc = std::string(pcName) == "AlzocIII";
        CHECK(ValueOf("T_Largest", iPlayer, iPlanet) == (bAlderaan ? 1.0 : 0.0));
        CHECK(ValueOf("T_Force", iPlayer, iPlanet) ==
              ((bAlderaan && bAlderaanByForce) || (bAlzoc && bAlzocByForce) ? 1.0 : 0.0));
    }
}
}

TEST_CASE_NAMED(FGalacticAiIslands, "Unit::GalacticAi::Conflict and island tokens follow the notes", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteIslands(kOverlay, "");
    Conquest kConquest("T_Islands");
    kConquest.Begin();
    LoadAi();
    const int iEmpire = (int)PlayerOf("Empire");
    const unsigned int uAlderaan = PlanetOf("Alderaan");
    CHECK(GalacticAiData::AiPlayers() == 1);
    CHECK(!GalacticAiData::Plays((int)PlayerOf("Rebel")));
    CHECK(ValueOf("T_Share", iEmpire) == 0.0);
    CHECK(ValueOf("T_Seen", iEmpire, (int)uAlderaan) == 0.0);
    GalacticAiReach::Refresh(iEmpire);
    GalacticAiReach::Connect(iEmpire);
    CHECK(ValueOf("T_Share", iEmpire) == 0.5);
    CheckConnectors(iEmpire, false, true);

    CHECK(ValueOf("T_Space", iEmpire, (int)uAlderaan) == (double)1e18f);
    CHECK(ValueOf("T_Ground", iEmpire, (int)uAlderaan) == (double)1e18f);
    Place(uAlderaan, PlayerOf("Rebel"), "Nebulon_B_Frigate");
    Step(14 * GalacticClock::kLogicFps);
    CHECK(ValueOf("T_Seen", iEmpire, (int)uAlderaan) == 1.0);
    const unsigned int uRecords = GalacticConflicts::Records();
    Move(Detach(Place(PlanetOf("Anaxes"), (unsigned int)iEmpire, "Star_Destroyer")), uAlderaan);
    for (unsigned int i = 0; i < 3000 && GalacticConflicts::Records() == uRecords; ++i)
    {
        Step();
    }
    REQUIRE(GalacticConflicts::Records() == uRecords + 1);
    REQUIRE(GalacticConflicts::Summaries() == 1);
    GalacticConflicts::SummaryClosed(GalacticConflicts::SummaryAt(0).uSerial);
    const double dFrame = (double)(1.0f / 30.0f);
    const double dEnded = ValueOf("T_Space", iEmpire, (int)uAlderaan);
    CHECK(dEnded <= dFrame);
    Step(45);
    CHECK(ValueOf("T_Space", iEmpire, (int)uAlderaan) == doctest::Approx(dEnded + 45.0 * dFrame).epsilon(1e-12));
    CHECK(ValueOf("T_Ground", iEmpire, (int)uAlderaan) == (double)1e18f);
    CHECK(ValueOf("T_Space", iEmpire, (int)PlanetOf("Anaxes")) == (double)1e18f);
}

TEST_CASE_NAMED(FGalacticAiQuietBattle, "Unit::GalacticAi::A battle between computers writes one line", "[EngineFilter]")
{
    const struct
    {
        const char* pcCampaign;
        bool bLocal;
    } kakRuns[] = {{"Sandbox_Gateways_Rebel", false}, {"Sandbox_Gateways_Underworld", true}};
    for (const auto& kRun : kakRuns)
    {
        CAPTURE(kRun.pcCampaign);
        AiLog kLog;
        Conquest kConquest(kRun.pcCampaign);
        kConquest.Begin();
        LoadAi();
        const unsigned int uCoruscant = PlanetOf("Coruscant");
        REQUIRE(GalacticSim::Planet(uCoruscant).iOwner == (int)PlayerOf("Empire"));
        const unsigned int uRecords = GalacticConflicts::Records();
        Place(uCoruscant, PlayerOf("Empire"), "Star_Destroyer");
        const unsigned int uFleet = Detach(Place(uCoruscant, PlayerOf("Underworld"), "Crusader_Gunship"));
        REQUIRE(GalacticConflicts::Admit(uCoruscant, GalacticConflicts::kSpace, GalacticConflicts::kArrival,
                                         (int)PlayerOf("Underworld"), uFleet));
        Step(2);
        REQUIRE(GalacticConflicts::Records() == uRecords + 1);
        CHECK(Logged(" lost ") == 1);
        CHECK((Logged("galactic battle ") > 1) == kRun.bLocal);
        CHECK((Logged("galactic conflict ") > 0) == kRun.bLocal);
    }
}

TEST_CASE_NAMED(FGalacticAiClosedHop, "Unit::GalacticAi::A closed connector hop stays in the queue", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteIslands(kOverlay, Tag("Planet_Auto_Reveal", "No"));
    Conquest kHidden("T_Islands");
    for (const char* pcName : {"Abregado_Rae", "AetenII", "Anaxes"})
    {
        kHidden.Discover("Rebel", pcName);
    }
    kHidden.Begin();
    LoadAi();
    const int iEmpire = (int)PlayerOf("Empire");
    GalacticAiReach::Refresh(iEmpire);
    GalacticAiReach::Connect(iEmpire);
    CHECK(!GalacticAiReach::Usable(iEmpire, PlanetOf("AlzocIII")));
    CHECK(ValueOf("T_Share", iEmpire) == 0.5);
    CheckConnectors(iEmpire, true, false);
}

TEST_CASE_NAMED(FGalacticAiScripts, "Unit::GalacticAi::An evaluator script answers through the hook", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Zz_Scripts.xml",
                   "<Equations>\n" +
                       Tag("T_Script", "Script_AnyFreeLandSlots.Evaluate {Parameter_Script_String = \"Slot\"} * 2") +
                       "</Equations>",
                   kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const int iEmpire = (int)PlayerOf("Empire");
    CHECK(Fails("T_Script", iEmpire, 3));
    {
        const ScriptHook kHook;
        CHECK(ValueOf("T_Script", iEmpire, 3) == 5.0);
        CHECK(skModule == "ANYFREELANDSLOTS");
        CHECK(skParameter == "SLOT");
        CHECK(siAskedPlayer == iEmpire);
        CHECK(siAskedTarget == 3);
        seAnswer = GalacticAi::kAnswerFailed;
        CHECK(Fails("T_Script", iEmpire, 3));
        seAnswer = GalacticAi::kAnswerLater;
        CHECK(Ask("T_Script", iEmpire, 3).eAnswer == GalacticAi::kAnswerLater);
    }
    CHECK(Fails("T_Script", iEmpire, 3));
}

namespace
{
struct Asked
{
    std::string sName;
    int iPlayer;
    int iTarget;
};

std::map<std::string, double> skValues;
std::vector<Asked> skAsked;
std::vector<int> skTurns;
std::vector<unsigned int> skEstimated;
std::map<std::string, float> skCosts;
std::string skClosing;
float sfSeconds;
unsigned int suStarted;
unsigned int suPumped;
unsigned int suClosed;
unsigned int suPlan;
GalacticAi::Answer seStart;
int siExits;
int siCloser;
bool sbOpen;

GalacticAi::Answer AnswerNamed(const char*, int iPlayer, int iTarget, const char* pcParameter, double* pdOut)
{
    if (!sbOpen)
    {
        return GalacticAi::kAnswerLater;
    }
    const std::string sName = pcParameter ? pcParameter : "";
    skAsked.push_back({sName, iPlayer, iTarget});
    if (skTurns.empty() || skTurns.back() != iPlayer)
    {
        skTurns.push_back(iPlayer);
    }
    if (sName == skClosing && iPlayer == siCloser)
    {
        sbOpen = false;
        return GalacticAi::kAnswerLater;
    }
    *pdOut = skValues[sName];
    return GalacticAi::kAnswerDone;
}

GalacticAi::Answer StartNamed(unsigned int uGoal)
{
    CHECK(GalacticAiGoals::Find(uGoal));
    suStarted += seStart == GalacticAi::kAnswerDone ? 1 : 0;
    return seStart;
}

void PumpNamed(unsigned int uGoal)
{
    ++suPumped;
    if (siExits > 0)
    {
        --siExits;
        CHECK(GalacticAiGoals::Exit(uGoal, false));
    }
}

void CloseNamed(unsigned int)
{
    ++suClosed;
}

bool IsOpen()
{
    return sbOpen;
}

template <typename Fn>
void StepUntil(Fn fnDone)
{
    for (unsigned int i = 0; i < 3000 && !fnDone(); ++i)
    {
        Step();
    }
    REQUIRE(fnDone());
}

std::vector<Asked> AskedBy(int iPlayer)
{
    std::vector<Asked> kOut;
    std::copy_if(skAsked.begin(), skAsked.end(), std::back_inserter(kOut),
                 [iPlayer](const Asked& kAsked) { return kAsked.iPlayer == iPlayer; });
    return kOut;
}

std::string GoalName(const GalacticAiGoals::Goal& kGoal)
{
    return GalacticAiData::GoalAt(kGoal.uGoal).acName;
}

bool EstimateNamed(unsigned int uGoal, GalacticAi::Estimate* pOut)
{
    const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    REQUIRE(pGoal);
    skEstimated.push_back(pGoal->uGoal);
    suPlan = pGoal->uPlan;
    const auto kFound = skCosts.find(GoalName(*pGoal));
    pOut->fCost = kFound != skCosts.end() ? kFound->second : 10.0f;
    pOut->fSeconds = sfSeconds;
    pOut->uUnits = 0;
    return true;
}

struct AiHooks
{
    GalacticAi::Hooks kHooks = {};

    AiHooks()
    {
        skValues.clear();
        skCosts.clear();
        skClosing = "-";
        sfSeconds = 10.0f;
        seStart = GalacticAi::kAnswerDone;
        siExits = 0;
        siCloser = -1;
        sbOpen = true;
        Forget();
        kHooks.pfnEvaluate = AnswerNamed;
        kHooks.pfnStartPlan = StartNamed;
        kHooks.pfnPumpPlan = PumpNamed;
        kHooks.pfnClosePlan = CloseNamed;
        kHooks.pfnOpen = IsOpen;
        GalacticAi::SetHooks(&kHooks);
        GalacticAi::SetEstimate(EstimateNamed);
    }
    ~AiHooks()
    {
        GalacticAi::SetEstimate(0);
        GalacticAi::SetHooks(0);
    }
    static void Forget()
    {
        skAsked.clear();
        skTurns.clear();
        skEstimated.clear();
        suStarted = suPumped = suClosed = 0;
    }
};

struct AiFiles
{
    std::string sGoals;
    std::string sSet;
    std::string sEquations;
    std::string sTemplates;

    void Function(const std::string& sGoal, const std::string& sEquation)
    {
        sSet += Tag("F_" + sGoal, Tag("Goal", sGoal) + Tag("Function", sEquation));
    }
    void Script(const std::string& sName)
    {
        sEquations += Tag(sName, "Script_Test.Evaluate {Parameter_Script_String = \"" + sName + "\"}");
    }
    void Goal(const std::string& sName, const std::string& sCategory, const std::string& sFlags,
              const std::string& sMore = "")
    {
        sGoals += Tag(sName, Tag("GameMode", "Galactic") + Tag("AIGoalApplicationFlags", sFlags) +
                                 Tag("Category", sCategory) + Tag("Reachability", "Any") + sMore);
        Function(sName, sName);
        Script(sName);
    }
    void Write(Overlay& kOverlay, const std::string& sTemplateNames, const std::string& sType = "BasicEmpire",
               const std::string& sFile = "BasicEmpirePlayer.xml") const
    {
        kOverlay.Write("Zz_Goals.xml", Tag("Goals", sGoals), "XML\\AI\\GOALS");
        kOverlay.Write("T_Set.xml", Tag("FunctionSet", sSet), "XML\\AI\\GOALFUNCTIONS");
        kOverlay.Write("Zz_Scripts.xml", Tag("Equations", sEquations), kpcEquations);
        kOverlay.Write("Zz_Templates.xml", Tag("AITemplates", sTemplates), "XML\\AI\\TEMPLATES");
        kOverlay.Write(sFile.c_str(),
                       Tag("AIPlayerType", Tag("Name", sType) + Tag("GoalProposalFunctionSets", "T_Set") +
                                               Tag("Templates", Tag("Galactic", sTemplateNames)) +
                                               Tag("Difficulty_Adjustments", Tag("Easy", "Easy_Default") +
                                                                                 Tag("Normal", "Normal_Default") +
                                                                                 Tag("Hard", "Hard_Default"))),
                       "XML\\AI\\PLAYERS");
    }
};

const std::string ksHeroOn = Tag("Turn_On", Tag("Goals", Tag("Category", "Hero")) +
                                                Tag("Plans", Tag("Goal_Category", "Hero")));
const std::string ksHeroTemplate =
    Tag("T_Base", Tag("Trigger", "One") + Tag("Priority", "1") + Tag("Budget", Tag("Hero", "One")) + ksHeroOn);

void StampQueues()
{
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        GalacticAi::ServicePlanet(p);
    }
}

bool AddPlanFor(const char* pcName, const char* pcGoals)
{
    const GalacticAiData::ForceText kForce = {"MainForce", 0, 0};
    GalacticAiData::PlanText kText = {};
    kText.pcName = pcName;
    kText.pcCategory = pcGoals;
    kText.pForces = &kForce;
    kText.uForces = 1;
    kText.bFreeStoreUnits = true;
    return GalacticAiData::AddPlan(kText);
}

std::vector<std::string> ActiveNames(int iPlayer)
{
    std::vector<std::string> kNames;
    for (unsigned int i = 0; i < GalacticAiGoals::Active(iPlayer); ++i)
    {
        kNames.push_back(GoalName(GalacticAiGoals::ActiveAt(iPlayer, i)));
    }
    return kNames;
}

const GalacticAiBudget::Category& CategoryOf(int iPlayer, const char* pcName)
{
    return GalacticAiBudget::AccountOf(iPlayer).akCategories[GalacticAiData::Category(pcName)];
}

void Weigh(int iPlayer, const char* pcCategory, const char* pcEquation)
{
    const unsigned int uEquation = GalacticAiEquations::Find(pcEquation);
    REQUIRE(uEquation != GalacticAiEquations::kNone);
    GalacticAiBudget::SetEquation(iPlayer, GalacticAiData::Category(pcCategory), uEquation, 1);
}

GalacticAiBudget::Request Ask(unsigned int uGoal, const char* pcCategory, float fCost, float fSeconds, float fLimit)
{
    return {uGoal, GalacticAiData::Category(pcCategory), fCost, fSeconds, fLimit, false};
}
}

TEST_CASE_NAMED(FGalacticAiShares, "Unit::GalacticAi::Budget shares follow the equations", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Zz_Budget.xml",
                   Tag("Equations", Tag("T_Two", "2") + Tag("T_Six", "6") + Tag("T_Minus", "0 - 4") +
                                        Tag("T_Zero", "0") + Tag("T_Fails", "1 / 0") + Tag("T_Huge", "1e300")),
                   kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const int iEmpire = (int)PlayerOf("Empire");
    SetCredits(iEmpire, 1000.0f);
    Weigh(iEmpire, "Offensive", "T_Two");
    Weigh(iEmpire, "Defensive", "T_Six");
    Weigh(iEmpire, "Hero", "T_Minus");
    GalacticAiBudget::Initialize(iEmpire);
    CHECK(CategoryOf(iEmpire, "Offensive").fShare == 0.25f);
    CHECK(CategoryOf(iEmpire, "Defensive").fShare == 0.75f);
    CHECK(CategoryOf(iEmpire, "Hero").fShare == 0.0f);
    CHECK(CategoryOf(iEmpire, "Offensive").fAvailableCash == 250.0f);
    CHECK(CategoryOf(iEmpire, "Defensive").fCash == 750.0f);

    Weigh(iEmpire, "Offensive", "T_Fails");
    GalacticAiBudget::Maintain(iEmpire);
    CHECK(CategoryOf(iEmpire, "Offensive").fShare == doctest::Approx(0.25 / 6.25));
    CHECK(CategoryOf(iEmpire, "Defensive").fShare == doctest::Approx(6.0 / 6.25));
    Weigh(iEmpire, "Offensive", "T_Two");
    Weigh(iEmpire, "Defensive", "T_Huge");
    GalacticAiBudget::Maintain(iEmpire);
    CHECK(CategoryOf(iEmpire, "Offensive").fShare == doctest::Approx(2.0 / (2.0 + 6.0 / 6.25)));

    Weigh(iEmpire, "Offensive", "T_Zero");
    Weigh(iEmpire, "Defensive", "T_Zero");
    GalacticAiBudget::Maintain(iEmpire);
    CHECK(CategoryOf(iEmpire, "Offensive").fShare == doctest::Approx(1.0 / 3.0));
    CHECK(CategoryOf(iEmpire, "Hero").fShare == doctest::Approx(1.0 / 3.0));

    GalacticAiBudget::ClearEquations(iEmpire);
    Weigh(iEmpire, "Hero", "T_Two");
    GalacticAiBudget::Maintain(iEmpire);
    CHECK(CategoryOf(iEmpire, "Hero").fShare == 1.0f);
    CHECK(CategoryOf(iEmpire, "Defensive").fShare == 0.0f);
}

TEST_CASE_NAMED(FGalacticAiIncome, "Unit::GalacticAi::Income is split after the fiscal step", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Zz_Budget.xml", Tag("Equations", Tag("T_Two", "2") + Tag("T_Six", "6")), kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    SetCredits(iEmpire, 1000.0f);
    Weigh(iEmpire, "Offensive", "T_Two");
    Weigh(iEmpire, "Defensive", "T_Six");
    GalacticAiBudget::Initialize(iEmpire);
    GalacticAiBudget::Maintain(iEmpire);
    const GalacticAiBudget::Category& kOffensive = CategoryOf(iEmpire, "Offensive");
    const GalacticAiBudget::Category& kDefensive = CategoryOf(iEmpire, "Defensive");

    CHECK(!GalacticAiBudget::Feasible(iEmpire, Ask(1, "Defensive", 751.0f, 90.0f, 45.0f), true));
    CHECK(!GalacticAiBudget::Reserve(iEmpire, Ask(1, "Defensive", NAN, 90.0f, 45.0f)));
    REQUIRE(GalacticAiBudget::Reserve(iEmpire, Ask(1, "Defensive", 400.0f, 90.0f, 45.0f)));
    const GalacticAiBudget::Row* const pRow = GalacticAiBudget::RowOf(iEmpire, 1);
    REQUIRE(pRow);
    CHECK(pRow->fRemaining == 45.0f);
    CHECK(pRow->fUnallocated == 400.0f);
    CHECK(pRow->fCost == 0.0f);
    CHECK(pRow->fCapital == 400.0f);
    CHECK(kDefensive.fAvailableCash == 350.0f);
    REQUIRE(GalacticAiBudget::Reserve(iEmpire, Ask(1, "Defensive", 400.0f, 90.0f, 45.0f)));
    CHECK(kDefensive.fAvailableCash == 350.0f);

    SetCredits(iEmpire, 1800.0f);
    GalacticAiBudget::Fiscal(iEmpire, 800.0f, 45.0f);
    CHECK(pRow->fAccumulated == doctest::Approx(400.0));
    CHECK(pRow->fRemaining == 0.0f);
    CHECK(kOffensive.fCash == doctest::Approx(250.0 + 800.0 * 0.25));
    CHECK(kDefensive.fCash == doctest::Approx(750.0 + 800.0 * 0.75));
    CHECK(kDefensive.fIncome == doctest::Approx(600.0 / 45.0));
    CHECK(GalacticAiBudget::AccountOf(iEmpire).fServiceIncome == doctest::Approx(800.0 / 45.0));

    GalacticAiBudget::Maintain(iEmpire);
    CHECK(kDefensive.fAvailableCash == doctest::Approx(950.0));
    GalacticAiBudget::Request kRunning = Ask(1, "Defensive", 0.0f, 0.0f, 45.0f);
    kRunning.bRunning = true;
    REQUIRE(GalacticAiBudget::Reserve(iEmpire, kRunning));
    CHECK(pRow->fCapital == doctest::Approx(0.0));
    REQUIRE(GalacticAiBudget::Allocate(iEmpire, 1, 300.0f));
    CHECK(pRow->fUnallocated == 100.0f);
    CHECK(pRow->fCost == 300.0f);
    REQUIRE(GalacticAiBudget::Mark(iEmpire, 1, 300.0f));
    REQUIRE(GalacticAiBudget::Spend(iEmpire, 1, 300.0f));
    CHECK(pRow->fMarked == 0.0f);
    CHECK(pRow->fCost == 0.0f);
    CHECK(pRow->fAccumulated == doctest::Approx(100.0));
    CHECK(kDefensive.fCash == doctest::Approx(1050.0));
    REQUIRE(GalacticAiBudget::Allocate(iEmpire, 1, 50.0f));
    REQUIRE(GalacticAiBudget::Release(iEmpire, 1, 80.0f));
    CHECK(pRow->fCost == 0.0f);
    CHECK(pRow->fUnallocated == 50.0f);
    REQUIRE(GalacticAiBudget::Remove(iEmpire, 1, 30.0f));
    CHECK(kDefensive.fAvailableCash == doctest::Approx(950.0 + 70.0));
    CHECK(kDefensive.fCash == doctest::Approx(1050.0 - 30.0));
    CHECK(GalacticAiBudget::Spend(iEmpire, 1, 10.0f));
    CHECK(GalacticAiBudget::AccountOf(iEmpire).fDead == 20.0f);

    CHECK(!GalacticAiBudget::Feasible(iEmpire, Ask(2, "Offensive", 1000.0f, 90.0f, -1.0f), true));
    REQUIRE(GalacticAiBudget::Reserve(iEmpire, Ask(2, "Offensive", 1000.0f, 180.0f, -1.0f)));
    CHECK(GalacticAiBudget::RowOf(iEmpire, 2)->fCapital == doctest::Approx(450.0));
    CHECK(GalacticAiBudget::RowOf(iEmpire, 2)->fReservedIncome == doctest::Approx(550.0 / 180.0));
    CHECK(kOffensive.fAvailableIncome == doctest::Approx(200.0 / 45.0 - 550.0 / 180.0));
    REQUIRE(GalacticAiBudget::Flush(iEmpire, GalacticAiData::Category("Defensive")));
    CHECK(!GalacticAiBudget::Feasible(iEmpire, Ask(3, "Defensive", 1000.0f, 45.0f, -1.0f), true));
    CHECK(GalacticAiBudget::Feasible(iEmpire, Ask(3, "Defensive", 1000.0f, 45.0f, -1.0f), false));

    const float fBefore = kOffensive.fCash;
    GalacticEconomy::AdjustCredits(iEmpire, -100.0f);
    CHECK(kOffensive.fCash == doctest::Approx(fBefore - 25.0));
    GalacticEconomy::AdjustCredits(iEmpire, -100.0f, false);
    CHECK(kOffensive.fCash == doctest::Approx(fBefore - 25.0));

    const int iHutt = (int)PlayerOf("Underworld");
    Step();
    StepCycle();
    float fSum = GalacticAiBudget::AccountOf(iHutt).fDead;
    for (const GalacticAiBudget::Category& kCategory : GalacticAiBudget::AccountOf(iHutt).akCategories)
    {
        fSum += kCategory.fCash;
    }
    CHECK(GalacticAiBudget::AccountOf(iHutt).fServiceIncome > 0.0f);
    CHECK(fSum == doctest::Approx(Credits(iHutt)));
}

TEST_CASE_NAMED(FGalacticAiWait, "Unit::GalacticAi::A purchase waits by its shortage", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const int iEmpire = (int)PlayerOf("Empire");
    SetCredits(iEmpire, 100.0f);
    Weigh(iEmpire, "Hero", "One");
    GalacticAiBudget::Initialize(iEmpire);
    REQUIRE(GalacticAiBudget::Reserve(iEmpire, Ask(7, "Hero", 64.0f, 30.0f, -1.0f)));
    REQUIRE(GalacticAiBudget::Allocate(iEmpire, 7, 64.0f));
    CHECK(GalacticAiBudget::PurchaseWait(iEmpire, 7, 64.0f) == 0.0f);
    CHECK(GalacticAiBudget::PurchaseWait(iEmpire, 7, 64.9f) == 0.0f);
    CHECK(GalacticAiBudget::PurchaseWait(iEmpire, 7, 65.0f) == doctest::Approx(30.0));
    REQUIRE(GalacticAiBudget::Mark(iEmpire, 7, 10.0f));
    CHECK(GalacticAiBudget::PurchaseWait(iEmpire, 7, 54.9f) == 0.0f);
    CHECK(GalacticAiBudget::PurchaseWait(iEmpire, 7, 55.0f) > 0.0f);
    CHECK(GalacticAiBudget::PurchaseWait(iEmpire, 8, 1.0f) == -1.0f);
}

TEST_CASE_NAMED(FGalacticAiTemplates, "Unit::GalacticAi::Templates switch on and off", "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Goal", "Hero", "Global");
    kFiles.Script("T_High");
    kFiles.Script("T_Low");
    kFiles.Script("T_Equal");
    const std::string sGoal = Tag("Goals", Tag("Goal_Type", "T_Goal"));
    kFiles.sTemplates =
        ksHeroTemplate +
        Tag("T_HighOff", Tag("Trigger", "T_High") + Tag("Priority", "3") + Tag("Turn_Off", sGoal) +
                             Tag("Tactical_Budget_Allowance", Tag("Hero", "0.5"))) +
        Tag("T_LowOn", Tag("Trigger", "T_Low") + Tag("Priority", "2") + Tag("Turn_On", sGoal)) +
        Tag("T_EqualOn", Tag("Trigger", "T_Equal") + Tag("Priority", "3") + Tag("Turn_On", sGoal));
    kFiles.sEquations += Tag("Empire_Tech_Trigger", "Script_Test.Evaluate {Parameter_Script_String = \"Tech\"}") +
                         Tag("Empire_Tech_Untrigger", "Script_Test.Evaluate {Parameter_Script_String = \"TechEnd\"}");
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base T_HighOff T_LowOn T_EqualOn", "AI_Player_Underworld", "AI_Player_Underworld.xml");
    std::string sStock = kOverlay.Retail("AI\\PERCEPTUALEQUATIONS\\InfrastructureGalacticEquations.xml");
    for (const char* pcName : {"Empire_Tech_Trigger>", "Empire_Tech_Untrigger>"})
    {
        size_t uAt = sStock.find(pcName);
        REQUIRE(uAt != std::string::npos);
        while (uAt != std::string::npos)
        {
            sStock.replace(uAt, 6, "Stocks");
            uAt = sStock.find(pcName);
        }
    }
    kOverlay.Write("InfrastructureGalacticEquations.xml", sStock, kpcEquations);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    const AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    const unsigned int uFlush = GalacticAiData::FindGoal("Flush_MajorItem_Budget");
    const unsigned int uTech = GalacticAiData::FindGoal("Advance_Tech_Empire");
    REQUIRE(uFlush != GalacticAiData::kNone);
    REQUIRE(uTech != GalacticAiData::kNone);
    const auto fnSetting = [](int iPlayer, unsigned int uGoal, bool bOn, int iPriority) {
        const GalacticAiGoals::Setting& kSetting = GalacticAiGoals::GoalSetting(iPlayer, uGoal);
        CHECK(kSetting.bOn == bOn);
        CHECK(kSetting.iPriority == iPriority);
    };
    Step();
    fnSetting(iEmpire, uFlush, true, 1);
    fnSetting(iEmpire, uTech, false, 1);
    skValues["TECH"] = 1.0;
    Step(3);
    fnSetting(iEmpire, uFlush, false, 4);
    fnSetting(iEmpire, uTech, true, 4);
    skValues["TECH"] = 0.0;
    Step(3);
    fnSetting(iEmpire, uTech, true, 4);
    skValues["TECHEND"] = 1.0;
    Step();
    fnSetting(iEmpire, uFlush, true, 1);
    fnSetting(iEmpire, uTech, false, 1);

    const int iHutt = (int)PlayerOf("Underworld");
    const unsigned int uGoal = GalacticAiData::FindGoal("T_Goal");
    fnSetting(iHutt, uGoal, true, 1);
    skValues["T_HIGH"] = 1.0;
    Step(4);
    fnSetting(iHutt, uGoal, false, 3);
    skValues["T_LOW"] = 1.0;
    Step(4);
    fnSetting(iHutt, uGoal, false, 3);
    skValues["T_EQUAL"] = 1.0;
    Step(4);
    fnSetting(iHutt, uGoal, true, 3);
    CHECK(CategoryOf(iHutt, "Hero").fAllowance == 0.5f);
    skValues["T_EQUAL"] = 0.0;
    Step();
    fnSetting(iHutt, uGoal, false, 3);
    skValues["T_HIGH"] = 0.0;
    Step();
    fnSetting(iHutt, uGoal, true, 2);
    CHECK(CategoryOf(iHutt, "Hero").fAllowance == 0.5f);
    CHECK(CategoryOf(iHutt, "Hero").uEquation == GalacticAiEquations::Find("One"));
}

TEST_CASE_NAMED(FGalacticAiPaused, "Unit::GalacticAi::A paused galaxy makes no AI turn", "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Goal", "Hero", "Global");
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_Plan", "T_Goal"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    skValues["T_GOAL"] = 1.0;
    REQUIRE(GalacticClock::SetUserPause(true));
    const unsigned int uDraws = GalacticRandom::Draws();
    Step(30);
    CHECK(skAsked.empty());
    CHECK(skEstimated.empty());
    CHECK(GalacticRandom::Draws() == uDraws);
    REQUIRE(GalacticClock::SetUserPause(false));
    Step(3);
    CHECK(!skAsked.empty());
    CHECK(suStarted == 1);
}

TEST_CASE_NAMED(FGalacticAiGreedy, "Unit::GalacticAi::A greedy player cannot shut out the next", "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Goal", "Hero", "Global");
    kFiles.Script("T_Never");
    kFiles.sTemplates = ksHeroTemplate + Tag("T_Other", Tag("Trigger", "One") + Tag("Un_Trigger", "T_Never"));
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base T_Other");
    kFiles.Write(kOverlay, "T_Base T_Other", "AI_Player_Underworld", "AI_Player_Underworld.xml");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_Plan", "T_Goal"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    skValues["T_GOAL"] = 1.0;
    unsigned int uFirst = 0;
    while (GalacticAiData::TypeOf((int)uFirst) == GalacticAiData::kNone)
    {
        ++uFirst;
    }
    const int iSecond = (int)PlayerOf("Empire") + (int)PlayerOf("Underworld") - (int)uFirst;
    REQUIRE(iSecond > (int)uFirst);
    siCloser = (int)uFirst;
    for (unsigned int i = 0; i < 12; ++i)
    {
        sbOpen = true;
        skTurns.clear();
        Step();
        CHECK(std::is_sorted(skTurns.begin(), skTurns.end()));
    }
    CHECK(GalacticAiGoals::TurnOf((int)uFirst).uPasses > 0);
    const unsigned int uPasses = GalacticAiGoals::TurnOf(iSecond).uPasses;
    const unsigned int uOwn = GalacticAiGoals::TurnOf((int)uFirst).uPasses;
    skClosing = "T_NEVER";
    sbOpen = true;
    Step();
    CHECK(!sbOpen);
    suPumped = 0;
    for (unsigned int i = 0; i < 12; ++i)
    {
        sbOpen = true;
        skTurns.clear();
        Step();
        CHECK(skTurns.front() == iSecond);
        CHECK(!sbOpen);
    }
    CHECK(GalacticAiGoals::TurnOf(iSecond).uPasses >= uPasses + 12);
    CHECK(GalacticAiGoals::TurnOf((int)uFirst).uPasses >= uOwn + 12);
    CHECK(suPumped >= 4);
}

TEST_CASE_NAMED(FGalacticAiCap, "Unit::GalacticAi::Proposals per frame stay within the cap", "[EngineFilter]")
{
    AiFiles kFiles;
    for (unsigned int i = 10; i < 50; ++i)
    {
        kFiles.Goal("T_Goal" + std::to_string(i), "Hero", "Friendly | Enemy | Neutral");
    }
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    unsigned int uOthers = GalacticAiData::AiPlayers();
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer(i);
        kPlayer.bHuman = kPlayer.bHuman || (!GalacticAiData::Plays((int)i) && uOthers == 3);
        uOthers += kPlayer.bHuman || GalacticAiData::Plays((int)i) ? 0 : 1;
    }
    REQUIRE(uOthers == 3);
    const AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    const GalacticAiGoals::Turn& kTurn = GalacticAiGoals::TurnOf(iEmpire);
    unsigned int uFrames = 0;
    unsigned int uSmaller = 0;
    while (kTurn.uPasses == 0 && uFrames < 1000)
    {
        const size_t uAsked = AskedBy(iEmpire).size();
        Step();
        ++uFrames;
        CHECK(AskedBy(iEmpire).size() - uAsked == kTurn.uCounted);
        CHECK(kTurn.uCounted <= 7);
        uSmaller += kTurn.uCounted < 7 ? 1 : 0;
    }
    REQUIRE(kTurn.uPasses == 1);
    CHECK(uSmaller <= 1);
    const std::vector<Asked> kAsked = AskedBy(iEmpire);
    CHECK(kAsked.size() == 40 * kTurn.uTargets);
    for (size_t i = 1; i < kAsked.size(); ++i)
    {
        const bool bNext = kAsked[i].sName != kAsked[i - 1].sName;
        CHECK((bNext || kAsked[i].iTarget > kAsked[i - 1].iTarget));
    }
    CHECK(GalacticAiGoals::Active(iEmpire) == 0);
}

TEST_CASE_NAMED(FGalacticAiBest, "Unit::GalacticAi::The best goals are kept", "[EngineFilter]")
{
    AiFiles kFiles;
    for (const char* pcName : {"T_Five", "T_Nine", "T_Zero", "T_NotNumber", "T_Seven", "T_NineAgain", "T_Costly"})
    {
        kFiles.Goal(pcName, "Hero", "Global");
    }
    kFiles.Goal("T_Alike", "Hero", "Global", Tag("Is_Like", "T_Nine"));
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_Plan", "T_Five | T_Nine | T_Zero | T_NotNumber | T_Seven | T_NineAgain | T_Costly | T_Alike"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    SetCredits(iEmpire, 1000.0f);
    skValues = {{"T_FIVE", 5.0}, {"T_NINE", 9.0}, {"T_ZERO", 0.0}, {"T_NOTNUMBER", NAN},
                {"T_SEVEN", 7.0}, {"T_NINEAGAIN", 9.0}, {"T_COSTLY", 50.0}, {"T_ALIKE", 1.0}};
    skCosts["T_Costly"] = 5000.0f;
    seStart = GalacticAi::kAnswerLater;
    const GalacticAiGoals::Turn& kTurn = GalacticAiGoals::TurnOf(iEmpire);
    StepUntil([&] { return kTurn.uPasses > 0; });
    std::vector<std::string> kProposed;
    for (unsigned int uGoal : skEstimated)
    {
        kProposed.push_back(GalacticAiData::GoalAt(uGoal).acName);
    }
    CHECK(std::find(kProposed.begin(), kProposed.end(), "T_Zero") == kProposed.end());
    CHECK(std::find(kProposed.begin(), kProposed.end(), "T_NotNumber") == kProposed.end());
    const unsigned int uNine = GalacticAiData::FindGoal("T_Nine");
    const unsigned int uAgain = GalacticAiData::FindGoal("T_NineAgain");
    const bool bNineFirst = std::find(skEstimated.begin(), skEstimated.end(), uNine) <
                            std::find(skEstimated.begin(), skEstimated.end(), uAgain);
    const std::vector<std::string> kBest = {bNineFirst ? "T_Nine" : "T_NineAgain", bNineFirst ? "T_NineAgain" : "T_Nine"};
    CHECK(ActiveNames(iEmpire) == kBest);
    REQUIRE(GalacticAiGoals::Active(iEmpire) == 2);
    CHECK(!GalacticAiGoals::ActiveAt(iEmpire, 0).bRunning);
    CHECK(GalacticAiBudget::RowOf(iEmpire, GalacticAiGoals::ActiveAt(iEmpire, 0).uSerial)->fCapital == 10.0f);
    seStart = GalacticAi::kAnswerDone;
    Step();
    CHECK(GalacticAiGoals::ActiveAt(iEmpire, 0).bRunning);
    CHECK(suStarted == 2);
    CHECK(GalacticAiGoals::ActiveIn(iEmpire, GalacticAiData::Category("Hero")) == 2);
    CHECK(GalacticAiGoals::ActiveIn(iEmpire, GalacticAiData::Category("Offensive")) == 0);
    CHECK(GalacticAiBudget::RowOf(iEmpire, GalacticAiGoals::ActiveAt(iEmpire, 0).uSerial)->fUnallocated == 10.0f);

    AiHooks::Forget();
    skValues["T_ALIKE"] = 100.0;
    const unsigned int uPasses = kTurn.uPasses;
    StepUntil([&] { return kTurn.uPasses >= uPasses + 2; });
    for (const Asked& kAsked : skAsked)
    {
        CHECK(kAsked.sName != "T_ALIKE");
    }
    const std::vector<std::string> kNames = ActiveNames(iEmpire);
    CHECK(std::find(kNames.begin(), kNames.end(), "T_Alike") == kNames.end());
    CHECK(std::find(kNames.begin(), kNames.end(), "T_Costly") == kNames.end());
    CHECK(std::find(kNames.begin(), kNames.end(), "T_Nine") != kNames.end());

    const int iRebel = (int)PlayerOf("Rebel");
    unsigned int auOrder[GalacticAiData::kMaxCategories];
    Weigh(iRebel, "Hero", "One");
    Weigh(iRebel, "Infrastructure", "One");
    Weigh(iRebel, "Defensive", "Zero");
    GalacticAiBudget::Maintain(iRebel);
    REQUIRE(GalacticAiBudget::Order(iRebel, auOrder) == 3);
    CHECK(auOrder[0] == GalacticAiData::Category("Infrastructure"));
    CHECK(auOrder[1] == GalacticAiData::Category("Hero"));
    CHECK(auOrder[2] == GalacticAiData::Category("Defensive"));
}

TEST_CASE_NAMED(FGalacticAiDraw, "Unit::GalacticAi::The plan draw weighs success", "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Goal", "Hero", "Global");
    kFiles.Goal("T_Idle", "Hero", "Global");
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_First", "T_Goal"));
    REQUIRE(AddPlanFor("T_Second", "T_Goal"));
    REQUIRE(AddPlanFor("T_Unused", "T_Idle"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    skValues["T_GOAL"] = 1.0;
    const GalacticAiGoals::Turn& kTurn = GalacticAiGoals::TurnOf((int)PlayerOf("Empire"));
    std::vector<unsigned int> kPlans;
    for (unsigned int p = 0; p < GalacticAiData::Plans(); ++p)
    {
        if (std::string(GalacticAiData::PlanAt(p).acName) != "T_Unused")
        {
            kPlans.push_back(p);
        }
    }
    REQUIRE(kPlans.size() == 2);
    unsigned int auTries[2] = {};
    unsigned int auDrawn[2] = {};
    siExits = 1000;
    StampQueues();
    for (unsigned int i = 0; i < 400; ++i)
    {
        AiHooks::Forget();
        const unsigned int uSeed = 7919 * (i + 1);
        GalacticRandom::Seed(uSeed);
        const unsigned int uClosed = suClosed;
        Step();
        if (!skEstimated.empty() && kTurn.uCounted == 1)
        {
            CHECK(GalacticRandom::Draws() == 1);
            const unsigned int uState = GalacticRandom::State();
            const float fFirst = auTries[0] ? 1.0f : 2.0f;
            const float fSecond = auTries[1] ? 1.0f : 2.0f;
            GalacticRandom::Seed(uSeed);
            const unsigned int uExpected = GalacticRandom::Float(0.0f, fFirst + fSecond) <= fFirst ? 0 : 1;
            GalacticRandom::Restore(uState, 1);
            CHECK(suPlan == kPlans[uExpected]);
            ++auDrawn[uExpected];
        }
        if (suClosed > uClosed)
        {
            ++auTries[suPlan == kPlans[0] ? 0 : 1];
        }
    }
    CHECK(auDrawn[0] > 10);
    CHECK(auDrawn[1] > 10);
}

TEST_CASE_NAMED(FGalacticAiLearning, "Unit::GalacticAi::Learning forgets old results", "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Goal", "Hero", "Global",
                Tag("Tracking_Duration", "10") + Tag("Per_Failure_Desire_Adjust", "-3.0"));
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_Plan", "T_Goal"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    skValues["T_GOAL"] = 5.0;
    siExits = 1;
    const unsigned int uStart = GalacticClock::SyncFrame();
    StepUntil([&] { return suClosed > 0; });
    const unsigned int uFailed = GalacticClock::SyncFrame();
    CHECK(GalacticAiGoals::PlanFailures(iEmpire, 0, -1) == 1);
    StepUntil([&] { return suStarted >= 2; });
    REQUIRE(GalacticAiGoals::Active(iEmpire) == 1);
    CHECK(GalacticAiGoals::ActiveAt(iEmpire, 0).fDesire == 2.0f);
    REQUIRE(uFailed - uStart < 20);
    StepUntil([&] { return GalacticClock::SyncFrame() >= uStart + 590; });
    CHECK(GalacticAiGoals::ActiveAt(iEmpire, 0).fDesire == 2.0f);
    Step(20);
    CHECK(GalacticAiGoals::ActiveAt(iEmpire, 0).fDesire == 5.0f);
    CHECK(GalacticAiGoals::PlanFailures(iEmpire, 0, -1) == 0);
}

TEST_CASE_NAMED(FGalacticAiFailedStart, "Unit::GalacticAi::A failed start counts as a failed activation",
                "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Goal", "Hero", "Global",
                Tag("Tracking_Duration", "100") + Tag("Per_Failure_Desire_Adjust", "-3.0") +
                    Tag("Activation_Tracking_Duration", "100") + Tag("Per_Activation_Failure_Desire_Adjust", "-1.0"));
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_Plan", "T_Goal"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    skValues["T_GOAL"] = 5.0;
    seStart = GalacticAi::kAnswerFailed;
    StepUntil([&] { return GalacticAiGoals::Active(iEmpire) && GalacticAiGoals::ActiveAt(iEmpire, 0).bFinished; });
    seStart = GalacticAi::kAnswerDone;
    StepUntil([&] { return suStarted == 1; });
    CHECK(GalacticAiGoals::ActiveAt(iEmpire, 0).fDesire == 4.0f);
    CHECK(GalacticAiGoals::PlanFailures(iEmpire, 0, -1) == 0);
    CHECK(suClosed == 0);
    siExits = 1;
    StepUntil([&] { return suStarted == 2; });
    CHECK(GalacticAiGoals::ActiveAt(iEmpire, 0).fDesire == 1.0f);
    CHECK(GalacticAiGoals::PlanFailures(iEmpire, 0, -1) == 1);
}

TEST_CASE_NAMED(FGalacticAiHostileGoals, "Unit::GalacticAi::Hostile goal data stays bounded", "[EngineFilter]")
{
    AiFiles kFiles;
    for (unsigned int i = 0; i < 20; ++i)
    {
        kFiles.Goal("T_Many" + std::to_string(i), "Hero", "Friendly | Enemy | Neutral");
    }
    for (unsigned int i = 0; i < 1024; ++i)
    {
        const std::string sName = "T_Goal" + std::to_string(i);
        kFiles.sGoals += Tag(sName, Tag("GameMode", "Galactic") + Tag("AIGoalApplicationFlags", "Friendly") +
                                        Tag("Category", "Offensive") + Tag("Reachability", "Any"));
    }
    std::string sTemplates = "T_Base";
    kFiles.sTemplates = ksHeroTemplate;
    for (unsigned int i = 0; i < 256; ++i)
    {
        const std::string sName = "T_Switch" + std::to_string(i);
        const std::string sSwitch = Tag("Goals", Tag("Category", "Infrastructure"));
        kFiles.sTemplates += Tag(sName, Tag("Trigger", "One") + Tag("Un_Trigger", "One") +
                                            Tag("Priority", std::to_string(i)) +
                                            Tag(i % 2 ? "Turn_On" : "Turn_Off", sSwitch));
        sTemplates += " " + sName;
    }
    Overlay kOverlay;
    const AiLog kLog;
    for (unsigned int i = 0; i < 1024; ++i)
    {
        kFiles.Function("T_Goal" + std::to_string(i), "One");
    }
    kFiles.Write(kOverlay, sTemplates);
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    CHECK(GalacticAiData::Goals() == GalacticAiData::kMaxGoals);
    CHECK(GalacticAiData::Templates() == GalacticAiData::kMaxTemplates);
    REQUIRE(AddPlanFor("T_Plan", "T_Many0 | T_Many1 | T_Many2 | T_Many3 | T_Many4 | T_Many5 | T_Many6 | T_Many7 | "
                                 "T_Many8 | T_Many9 | T_Many10 | T_Many11 | T_Many12 | T_Many13 | T_Many14 | "
                                 "T_Many15 | T_Many16 | T_Many17 | T_Many18 | T_Many19"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    const GalacticAiGoals::Turn& kTurn = GalacticAiGoals::TurnOf(iEmpire);
    Step(3);
    CHECK(kTurn.uFunctions > 800);
    for (unsigned int i = 0; i < 30; ++i)
    {
        Step();
        CHECK(kTurn.uVisits <= kTurn.uFunctions + 20 * kTurn.uTargets);
        CHECK(kTurn.uCounted <= 3);
    }
    const unsigned int uPasses = kTurn.uPasses;
    StepUntil([&] { return kTurn.uPasses > uPasses; });
    CHECK(Logged("the goal table of") == 0);
    for (unsigned int i = 0; i < 20; ++i)
    {
        skValues["T_MANY" + std::to_string(i)] = 1.0;
        skCosts["T_Many" + std::to_string(i)] = 0.0f;
    }
    StepUntil([&] { return kTurn.uPasses > uPasses + 1; });
    StepUntil([&] { return kTurn.uPasses > uPasses + 2; });
    CHECK(Logged("the goal table of") == 1);
    CHECK(GalacticAiGoals::Active(iEmpire) > 0);
    CHECK(GalacticAiGoals::Active(iEmpire) <= 4);
}

namespace
{
bool AddForce(const char* pcName, const char* pcTeam, bool bIgnoreTarget, double dMinimum = 1.0, double dMaximum = 1.0,
              double dAdditionalCost = 0.0, double dMinimumCost = 0.0)
{
    const GalacticAiData::ForceText kForce = {"MainForce", &pcTeam, 1};
    GalacticAiData::PlanText kText = {};
    kText.pcName = pcName;
    kText.pcCategory = "T_Goal";
    kText.pForces = &kForce;
    kText.uForces = 1;
    kText.bIgnoreTarget = bIgnoreTarget;
    kText.bFreeStoreUnits = true;
    kText.dMinContrast = dMinimum;
    kText.dMaxContrast = dMaximum;
    kText.dAdditionalCost = dAdditionalCost;
    kText.dMinimumCost = dMinimumCost;
    return GalacticAiData::AddPlan(kText);
}

unsigned int PlanOf(const char* pcName)
{
    unsigned int uPlan = 0;
    while (uPlan < GalacticAiData::Plans() && std::string(GalacticAiData::PlanAt(uPlan).acName) != pcName)
    {
        ++uPlan;
    }
    REQUIRE(uPlan < GalacticAiData::Plans());
    return uPlan;
}

GalacticAiGoals::Goal GoalOf(int iPlayer, const char* pcPlan, int iTarget)
{
    static unsigned int suSerial = 900000;
    GalacticAiGoals::Goal kGoal = {};
    kGoal.uSerial = ++suSerial;
    kGoal.iPlayer = iPlayer;
    kGoal.uGoal = GalacticAiData::FindGoal("T_Goal");
    kGoal.iTarget = iTarget;
    kGoal.uCategory = GalacticAiData::Category("Hero");
    kGoal.uPlan = PlanOf(pcPlan);
    return kGoal;
}

struct BuyerFiles
{
    Overlay kOverlay;

    explicit BuyerFiles(const std::string& sFlags)
    {
        AiFiles kFiles;
        kFiles.Goal("T_Goal", "Hero", sFlags);
        kFiles.sTemplates = ksHeroTemplate;
        kFiles.Write(kOverlay, "T_Base");
        std::string sFactions = kOverlay.Retail("Factions.xml");
        const size_t uEmpire = sFactions.find("<Faction Name=\"Empire\">");
        REQUIRE(uEmpire != std::string::npos);
        sFactions.insert(sFactions.find('>', uEmpire) + 1, Tag("AI_Uses_Galactic_Pop_Cap", "Yes"));
        kOverlay.Write("Factions.xml", sFactions);
        kOverlay.Strengthen("Units_Hero_Rebel_Gargantuan.xml", "Shield_Flare_Vehicle", "LandHero | Infantry");
    }
};

struct Buyers
{
    BuyerFiles kFiles;
    Conquest kConquest;
    AiHooks kHooks;
    int iEmpire;
    int iRebel;

    explicit Buyers(const std::string& sFlags = "Global | Enemy | Friendly") : kFiles(sFlags), kConquest(kpcGateways)
    {
        kConquest.Begin();
        GalacticAi::SetEstimate(0);
        iEmpire = (int)PlayerOf("Empire");
        iRebel = (int)PlayerOf("Rebel");
        SetCredits((unsigned int)iEmpire, 100000.0f);
        GalacticSim::EditPlayer((unsigned int)iEmpire).iTech = 2;
    }
    void Fund()
    {
        Weigh(iEmpire, "Hero", "One");
        GalacticAiBudget::Initialize(iEmpire);
        GalacticAiBudget::Maintain(iEmpire);
    }
    void HideFree()
    {
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            if (GalacticAiSelect::Free(iEmpire, i))
            {
                GalacticAiSelect::Assign(i, 1, 0);
            }
        }
    }
};

std::vector<unsigned int> SitesOf(int iPlayer, const char* pcType)
{
    GalacticProduction::Domain eDomain = GalacticProduction::kSpace;
    REQUIRE(GalacticProduction::TypeDomain(TypeOf(pcType), &eDomain));
    std::vector<unsigned int> kSites;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        if (GalacticProduction::Admit(iPlayer, p, TypeOf(pcType), eDomain) == GalacticProduction::kGateNone)
        {
            kSites.push_back(p);
        }
    }
    return kSites;
}

std::vector<std::string> Picked(const GalacticAi::Estimate& kEstimate)
{
    std::vector<std::string> kNames;
    for (unsigned int i = 0; i < kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kEstimate.akUnits[i];
        kNames.push_back(std::string(kUnit.iObject >= 0 ? "free " : "") + FocDatabase::Name(kUnit.uType));
    }
    return kNames;
}
}

TEST_CASE_NAMED(FGalacticAiFreeFirst, "Unit::GalacticAi::Selection takes free units first", "[EngineFilter]")
{
    Buyers kBuyers;
    LoadAi();
    REQUIRE(AddForce("T_Four", "Tartan_Patrol_Cruiser | Acclamator_Assault_Ship | Broadside_Class_Cruiser = 4", false));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    const int iEmpire = kBuyers.iEmpire;
    const std::vector<unsigned int> kSites = SitesOf(iEmpire, "Broadside_Class_Cruiser");
    REQUIRE(!kSites.empty());
    kBuyers.HideFree();
    const unsigned int uFree = Place(kSites[0], (unsigned int)iEmpire, "Tartan_Patrol_Cruiser");
    REQUIRE(GalacticAiSelect::Free(iEmpire, uFree));
    const GalacticAiGoals::Goal kGoal = GoalOf(iEmpire, "T_Four", -1);
    GalacticAi::Estimate kEstimate = {};
    const unsigned int uDraws = GalacticRandom::Draws();
    REQUIRE(GalacticAiSelect::Select(kGoal, true, &kEstimate));
    CHECK(GalacticRandom::Draws() == uDraws);
    const std::vector<std::string> kWithFree = {"free Tartan_Patrol_Cruiser", "Broadside_Class_Cruiser",
                                                "Acclamator_Assault_Ship", "Broadside_Class_Cruiser"};
    CHECK(Picked(kEstimate) == kWithFree);
    CHECK(kEstimate.akUnits[0].iObject == (int)uFree);
    CHECK(kEstimate.akUnits[0].uForce == 0);

    const GalacticAiGoals::Goal kOther = GoalOf(iEmpire, "T_Four", -1);
    GalacticAiSelect::Reserve(iEmpire, kGoal.uSerial, kEstimate);
    REQUIRE(GalacticAiSelect::Select(kOther, true, &kEstimate));
    CHECK(Picked(kEstimate) == kWithFree);
    REQUIRE(GalacticAiSelect::Select(kGoal, false, &kEstimate));
    CHECK(Picked(kEstimate) == kWithFree);
    REQUIRE(GalacticAiSelect::Select(kOther, false, &kEstimate));
    std::vector<std::string> kBought = Picked(kEstimate);
    REQUIRE(kBought.size() == 4);
    CHECK(kBought[0] == "Broadside_Class_Cruiser");
    CHECK(kBought[3] == "Broadside_Class_Cruiser");
    std::sort(kBought.begin(), kBought.end());
    CHECK(kBought == std::vector<std::string>{"Acclamator_Assault_Ship", "Broadside_Class_Cruiser",
                                              "Broadside_Class_Cruiser", "Tartan_Patrol_Cruiser"});
    GalacticAiSelect::ReleaseGoal(kGoal.uSerial);
    REQUIRE(GalacticAiSelect::Select(kOther, false, &kEstimate));
    CHECK(Picked(kEstimate) == kWithFree);
}

TEST_CASE_NAMED(FGalacticAiLastType, "Unit::GalacticAi::The last of two common types stays in the choice", "[EngineFilter]")
{
    Buyers kBuyers;
    LoadAi();
    REQUIRE(AddForce("T_Pair", "Tartan_Patrol_Cruiser | Broadside_Class_Cruiser = 4", false));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    kBuyers.HideFree();
    GalacticAi::Estimate kEstimate = {};
    REQUIRE(GalacticAiSelect::Select(GoalOf(kBuyers.iEmpire, "T_Pair", -1), true, &kEstimate));
    std::vector<std::string> kPicked = Picked(kEstimate);
    std::sort(kPicked.begin(), kPicked.end());
    CHECK(kPicked == std::vector<std::string>{"Broadside_Class_Cruiser", "Broadside_Class_Cruiser",
                                              "Tartan_Patrol_Cruiser", "Tartan_Patrol_Cruiser"});
}

TEST_CASE_NAMED(FGalacticAiSurvival, "Unit::GalacticAi::A type that always falls is chosen less", "[EngineFilter]")
{
    Buyers kBuyers;
    LoadAi();
    REQUIRE(AddForce("T_Either", "Tartan_Patrol_Cruiser | Broadside_Class_Cruiser = 1", false));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    kBuyers.HideFree();
    const int iEmpire = kBuyers.iEmpire;
    GalacticAi::Estimate kEstimate = {};
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Either", -1), true, &kEstimate));
    REQUIRE(Picked(kEstimate).size() == 1);
    const std::string sFirst = Picked(kEstimate)[0];
    const FocDatabase::Object uFirst = TypeOf(sFirst.c_str());
    CHECK(GalacticAiSelect::Get_Survival_Rate(iEmpire, uFirst) == 1.0f);
    GalacticAiSelect::Register_Unit_Survival(iEmpire, uFirst, false);
    CHECK(GalacticAiSelect::Get_Survival_Rate(iEmpire, uFirst) == 0.0f);
    CHECK(GalacticAiSelect::Get_Survival_Rate(kBuyers.iRebel, uFirst) == 1.0f);
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Either", -1), true, &kEstimate));
    REQUIRE(Picked(kEstimate).size() == 1);
    CHECK(Picked(kEstimate)[0] != sFirst);
    GalacticAiSelect::Register_Unit_Survival(iEmpire, uFirst, true);
    CHECK(GalacticAiSelect::Get_Survival_Rate(iEmpire, uFirst) == 0.5f);
    GalacticAiSelect::Register_Unit_Survival(iEmpire, TypeOf("AT_ST_Walker"), false);
    CHECK(GalacticAiSelect::Get_Survival_Rate(iEmpire, TypeOf("Imperial_Heavy_Scout_Squad")) == 0.0f);
}

TEST_CASE_NAMED(FGalacticAiFaction, "Unit::GalacticAi::Team types pass the faction test", "[EngineFilter]")
{
    Buyers kBuyers;
    LoadAi();
    const int iEmpire = kBuyers.iEmpire;
    const char* pcCarried = 0;
    const char* pcCarrier = 0;
    int iTech = 0;
    const unsigned int uTypes = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int t = 0; t < 6 * uTypes && !pcCarrier; ++t)
    {
        const FocDatabase::Object uShip = FocDatabase::At(FocDatabase::GameObjects, t % uTypes);
        iTech = (int)(t / uTypes);
        if (GalacticProduction::IsAffiliated(uShip, iEmpire) || GalacticAiSelect::Structure(uShip) ||
            FocDatabase::GetBool(uShip, "Cinematic_Object_Only", false))
        {
            continue;
        }
        const std::string sTag = "Starting_Spawned_Units_Tech_" + std::to_string(iTech);
        bool bName = true;
        GalacticTypes::ForEachListItem(uShip, sTag.c_str(), [&](const char* pcItem) {
            const FocDatabase::Object uSpawned =
                bName ? FocDatabase::Find(FocDatabase::GameObjects, pcItem) : FocDatabase::kNone;
            bName = !bName;
            if (uSpawned != FocDatabase::kNone && GalacticProduction::IsAffiliated(uSpawned, iEmpire) &&
                FocDatabase::GetInt(uSpawned, "Tech_Level", 0) < 90)
            {
                pcCarried = FocDatabase::Name(uSpawned);
                pcCarrier = FocDatabase::Name(uShip);
            }
            return !pcCarrier;
        });
    }
    REQUIRE(pcCarrier);
    REQUIRE(AddForce("T_Carried", (std::string(pcCarried) + " = 1").c_str(), false));
    REQUIRE(AddForce("T_Foreign", (std::string(pcCarrier) + " = 1").c_str(), false));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    kBuyers.HideFree();
    GalacticSim::EditPlayer((unsigned int)iEmpire).iTech = iTech;
    INFO(pcCarried << " in " << pcCarrier << " at " << iTech);
    const unsigned int uCarrier = Place(SitesOf(iEmpire, "Tartan_Patrol_Cruiser")[0], (unsigned int)iEmpire, pcCarrier);
    GalacticAi::Estimate kEstimate = {};
    CHECK(!GalacticAiSelect::Select(GoalOf(iEmpire, "T_Foreign", -1), true, &kEstimate));
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Carried", -1), true, &kEstimate));
    CHECK(Picked(kEstimate) == std::vector<std::string>{std::string("free ") + pcCarrier});
    CHECK(kEstimate.akUnits[0].iObject == (int)uCarrier);
}

TEST_CASE_NAMED(FGalacticAiStation, "Unit::GalacticAi::A station type means the next level", "[EngineFilter]")
{
    Buyers kBuyers;
    LoadAi();
    REQUIRE(AddForce("T_Station", "Rebel_Star_Base_1 = 1", true));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    const int iEmpire = kBuyers.iEmpire;
    const std::vector<unsigned int> kSites = SitesOf(iEmpire, "Tartan_Patrol_Cruiser");
    REQUIRE(!kSites.empty());
    const int iTarget = (int)kSites[0];
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(kSites[0]);
    const auto fnLevel = [&](int iLevel) {
        kPlanet.iStationLevel = iLevel;
        kPlanet.iStationOwner = iLevel ? iEmpire : -1;
        kPlanet.uStation = iLevel ? TypeOf(("Empire_Star_Base_" + std::to_string(iLevel)).c_str()) : FocDatabase::kNone;
    };
    const GalacticAiGoals::Goal kGoal = GoalOf(iEmpire, "T_Station", iTarget);
    const FocDatabase::Object uMarker = TypeOf("Rebel_Star_Base_1");
    GalacticAi::Estimate kEstimate = {};
    fnLevel(0);
    CHECK(GalacticAiSelect::StationProposal(uMarker, iTarget) == TypeOf("Empire_Star_Base_1"));
    fnLevel(1);
    CHECK(GalacticAiSelect::StationProposal(uMarker, iTarget) == TypeOf("Empire_Star_Base_2"));
    REQUIRE(GalacticAiSelect::Select(kGoal, true, &kEstimate));
    CHECK(Picked(kEstimate) == std::vector<std::string>{"Empire_Star_Base_2"});
    CHECK(kEstimate.fCost == 1200.0f);
    CHECK(kEstimate.fSeconds == GalacticProduction::Seconds(iEmpire, kSites[0], TypeOf("Empire_Star_Base_2")));
    fnLevel(FocDatabase::GetInt(kPlanet.uType, "Max_Space_Base", 5));
    CHECK(GalacticAiSelect::StationProposal(uMarker, iTarget) == uMarker);
    CHECK(!GalacticAiSelect::Select(kGoal, true, &kEstimate));
    CHECK(GalacticAiSelect::StationProposal(TypeOf("Tartan_Patrol_Cruiser"), iTarget) == TypeOf("Tartan_Patrol_Cruiser"));
}

TEST_CASE_NAMED(FGalacticAiPlanCosts, "Unit::GalacticAi::A plan may cost more and ask a least price", "[EngineFilter]")
{
    Buyers kBuyers;
    LoadAi();
    REQUIRE(AddForce("T_Extra", "Tartan_Patrol_Cruiser = 1", true, 1.0, 1.0, 100.0, 1250.0));
    REQUIRE(AddForce("T_Small", "Tartan_Patrol_Cruiser = 1", true, 1.0, 1.0, 100.0, 1251.0));
    REQUIRE(!AddForce("T_Endless", "Tartan_Patrol_Cruiser = 1", true, 1.0, 1.0, 0.0, 1.0e300));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    const int iEmpire = kBuyers.iEmpire;
    kBuyers.HideFree();
    GalacticAi::Estimate kEstimate = {};
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Extra", -1), true, &kEstimate));
    CHECK(kEstimate.fCost == 1350.0f);
    CHECK(!GalacticAiSelect::Select(GoalOf(iEmpire, "T_Small", -1), true, &kEstimate));
    Place(SitesOf(iEmpire, "Tartan_Patrol_Cruiser")[0], (unsigned int)iEmpire, "Tartan_Patrol_Cruiser");
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Extra", -1), true, &kEstimate));
    CHECK(Picked(kEstimate) == std::vector<std::string>{"free Tartan_Patrol_Cruiser"});
    CHECK(kEstimate.fCost == 100.0f);
}

TEST_CASE_NAMED(FGalacticAiEstimate, "Unit::GalacticAi::An estimate gives cost and time", "[EngineFilter]")
{
    Buyers kBuyers;
    GalacticAutoResolve::BeginContrast();
    REQUIRE(GalacticAutoResolve::AddContrast("Corvette", false, 0, 0.0));
    REQUIRE(GalacticAutoResolve::AddContrast("Corvette", false, "Corvette", 1.0));
    REQUIRE(GalacticAutoResolve::FreezeContrast());
    REQUIRE(GalacticAi::Load(&GalacticSim::Start()));
    REQUIRE(AddForce("T_Two", "Acclamator_Assault_Ship | Broadside_Class_Cruiser = 2", false));
    REQUIRE(AddForce("T_Weak", "Tartan_Patrol_Cruiser = 1", false));
    REQUIRE(AddForce("T_Strong", "Tartan_Patrol_Cruiser = 1, 40", false));
    REQUIRE(AddForce("T_Ignore", "Tartan_Patrol_Cruiser = 1", true));
    REQUIRE(GalacticAiData::OrderPlans());
    kBuyers.Fund();
    const int iEmpire = kBuyers.iEmpire;
    kBuyers.HideFree();
    const std::vector<unsigned int> kSites = SitesOf(iEmpire, "Broadside_Class_Cruiser");
    REQUIRE(kSites.size() >= 2);
    GalacticAi::Estimate kEstimate = {};
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Two", -1), true, &kEstimate));
    CHECK(Picked(kEstimate) == std::vector<std::string>{"Broadside_Class_Cruiser", "Acclamator_Assault_Ship"});
    CHECK(kEstimate.fCost == 1800.0f + 2500.0f);
    const float fBroadside = GalacticProduction::Seconds(iEmpire, kSites[0], TypeOf("Broadside_Class_Cruiser"));
    const float fAcclamator = GalacticProduction::Seconds(iEmpire, kSites[1], TypeOf("Acclamator_Assault_Ship"));
    CHECK(kEstimate.fSeconds == std::max(fBroadside, fAcclamator));
    GalacticAiGoals::Goal kBought = GoalOf(iEmpire, "T_Two", -1);
    kBought.kEstimate = kEstimate;
    CHECK(GalacticAiSelect::Get_Linear_Build_Time(kBought) == doctest::Approx(45.0 * 0.8));

    unsigned int uEnemy = 0;
    while (uEnemy < GalacticSim::Planets() && GalacticSim::Planet(uEnemy).iOwner != kBuyers.iRebel)
    {
        ++uEnemy;
    }
    REQUIRE(uEnemy < GalacticSim::Planets());
    GalacticSim::EditPlanet(uEnemy).uStation = FocDatabase::kNone;
    GalacticSim::EditPlanet(uEnemy).iStationLevel = 0;
    for (unsigned int i = 0; i < 3; ++i)
    {
        Place(uEnemy, (unsigned int)kBuyers.iRebel, "Corellian_Corvette");
    }
    double dTotal = 0.0;
    REQUIRE(GalacticAiForces::PlanetTotal(iEmpire, GalacticAiForces::kEnemy, GalacticAiForces::kSpace, uEnemy, ~0ull,
                                          &dTotal));
    REQUIRE(dTotal > 1250.0);
    CHECK(!GalacticAiSelect::Select(GoalOf(iEmpire, "T_Weak", (int)uEnemy), true, &kEstimate));
    CHECK(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Ignore", (int)uEnemy), true, &kEstimate));
    REQUIRE(GalacticAiSelect::Select(GoalOf(iEmpire, "T_Strong", (int)uEnemy), true, &kEstimate));
    CHECK(kEstimate.uUnits >= (unsigned int)ceil(dTotal / 1250.0));
    CHECK(kEstimate.fCost == 1250.0f * kEstimate.uUnits);
}

TEST_CASE_NAMED(FGalacticAiCommander, "Unit::GalacticAi::A commander in the plan makes his troops count more", "[EngineFilter]")
{
    Buyers kBuyers;
    GalacticAutoResolve::BeginContrast();
    REQUIRE(GalacticAutoResolve::AddContrast("Infantry", false, 0, 0.0));
    REQUIRE(GalacticAutoResolve::AddContrast("Infantry", false, "Infantry", 1.0));
    REQUIRE(GalacticAutoResolve::AddContrast("Infantry", false, "LandHero", 0.01));
    REQUIRE(GalacticAutoResolve::FreezeContrast());
    GalacticAiData::SeatForTests(kBuyers.iRebel, "BasicRebel");
    REQUIRE(GalacticAi::Load(&GalacticSim::Start()));
    REQUIRE(AddForce("T_Squads", "Garm_Bel_Iblis_Team | Rebel_Infantry_Squad = 1, 40", false));
    REQUIRE(AddForce("T_Near", "Rebel_Infantry_Squad = 1", true));
    REQUIRE(GalacticAiData::OrderPlans());
    const int iRebel = kBuyers.iRebel;
    SetCredits((unsigned int)iRebel, 100000.0f);
    GalacticSim::EditPlayer((unsigned int)iRebel).iTech = 2;
    Weigh(iRebel, "Hero", "One");
    GalacticAiBudget::Initialize(iRebel);
    GalacticAiBudget::Maintain(iRebel);
    GalacticAi::Estimate kEstimate = {};
    unsigned int uEnemy = 0;
    while (uEnemy < GalacticSim::Planets() &&
           (GalacticSim::Planet(uEnemy).iOwner == iRebel ||
            !GalacticAiSelect::Select(GoalOf(iRebel, "T_Near", (int)uEnemy), true, &kEstimate)))
    {
        ++uEnemy;
    }
    REQUIRE(uEnemy < GalacticSim::Planets());
    GalacticSim::EditPlanet(uEnemy).iOwner = kBuyers.iEmpire;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        GalacticSim::SimObject& kObject = GalacticSim::EditObject(i);
        kObject.bAlive = kObject.bAlive && kObject.uPlanet != uEnemy;
    }
    for (unsigned int i = 0; i < 8; ++i)
    {
        Place(uEnemy, (unsigned int)kBuyers.iEmpire, "Imperial_Stormtrooper_Squad");
    }
    const auto fnSquads = [&kEstimate] {
        const std::vector<std::string> kPicked = Picked(kEstimate);
        return std::count(kPicked.begin(), kPicked.end(), "Rebel_Infantry_Squad");
    };
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticAiSelect::Free(iRebel, i))
        {
            GalacticAiSelect::Assign(i, 1, 0);
        }
    }
    double dEnemy = 0.0;
    REQUIRE(GalacticAiForces::PlanetTotal(iRebel, GalacticAiForces::kEnemy, GalacticAiForces::kGround, uEnemy, ~0ull,
                                          &dEnemy));
    const double dNeeded = dEnemy * GalacticAiData::Get_Difficulty_Adjustment(iRebel).dContrast;
    const double dSquad = GalacticAutoResolve::StrategicPower(TypeOf("Rebel_Infantry_Squad"));
    REQUIRE(GalacticAiSelect::Select(GoalOf(iRebel, "T_Squads", (int)uEnemy), true, &kEstimate));
    CHECK(fnSquads() == (long long)ceil(dNeeded / dSquad));
    const std::vector<unsigned int> kSites = SitesOf(iRebel, "Rebel_Infantry_Squad");
    REQUIRE(!kSites.empty());
    REQUIRE(GalacticAiSelect::Free(iRebel, Place(kSites[0], (unsigned int)iRebel, "Garm_Bel_Iblis_Team")));
    REQUIRE(GalacticAiSelect::Select(GoalOf(iRebel, "T_Squads", (int)uEnemy), true, &kEstimate));
    const FocDatabase::Object uGarm = TypeOf("Garm_Bel_Iblis_Team");
    const double dGarm = GalacticAutoResolve::StrategicPower(uGarm) * GalacticAutoResolve::ContrastWeight(uGarm, 0);
    REQUIRE(dGarm > 0.0);
    CHECK(Picked(kEstimate)[0] == "free Garm_Bel_Iblis_Team");
    CHECK(fnSquads() == (long long)ceil((dNeeded - 2.0 * dGarm) / (2.0 * dSquad)));
}

namespace
{
typedef std::vector<std::string> Names;

GalacticAi::Estimate skRoster;
Names skSignals;
unsigned int suGoal;
int siStage;
bool sbSynchronized;

void AddPick(const char* pcType, int iObject = -1, unsigned int uForce = 0)
{
    const unsigned int uSerial = iObject >= 0 ? GalacticSim::ObjectAt((unsigned int)iObject).uSerial : 0;
    skRoster.akUnits[skRoster.uUnits++] = {TypeOf(pcType), uForce, iObject, skRoster.uUnits, uSerial};
}

bool EstimateRoster(unsigned int, GalacticAi::Estimate* pOut)
{
    *pOut = skRoster;
    return true;
}

GalacticAi::Answer StartRoster(unsigned int uGoal)
{
    if (suGoal)
    {
        return GalacticAi::kAnswerFailed;
    }
    suGoal = uGoal;
    GalacticAiGoals::SetRemovable(uGoal, false);
    skValues["T_GOAL"] = 0.0;
    GalacticAiBuild::Produce(uGoal, 0, siStage, sbSynchronized);
    GalacticAiBuild::Produce(uGoal, 1, siStage, sbSynchronized);
    return GalacticAi::kAnswerDone;
}

bool KeepTold(const GalacticAi::Signal& kSignal)
{
    const bool bFailed = kSignal.uEvent == GalacticAiBuild::kProductionFailed;
    if (bFailed || kSignal.uEvent == GalacticAiBuild::kNoUnitsRemaining)
    {
        CHECK(kSignal.uGoal == suGoal);
        CHECK(kSignal.uForce == 0);
        skSignals.push_back(bFailed ? std::string("Production_Failed ") + FocDatabase::Name(kSignal.uType)
                                    : "No_Units_Remaining");
    }
    return true;
}

struct Runner : Buyers
{
    explicit Runner(const std::string& sFlags = "Global") : Buyers(sFlags)
    {
        LoadAi();
        REQUIRE(AddPlanFor("T_Plan", "T_Goal"));
        REQUIRE(GalacticAiData::OrderPlans());
        kHooks.kHooks.pfnStartPlan = StartRoster;
        kHooks.kHooks.pfnTell = KeepTold;
        GalacticAi::SetEstimate(EstimateRoster);
        suGoal = 0;
        Clear();
    }
    void Clear()
    {
        skRoster = GalacticAi::Estimate();
        skRoster.fSeconds = 10.0f;
        skSignals.clear();
        siStage = -1;
        sbSynchronized = false;
    }
    void Start()
    {
        skValues["T_GOAL"] = 1.0;
        StepUntil([] { return suGoal != 0; });
        Step(4);
    }
    void Stop()
    {
        REQUIRE(GalacticAiGoals::Exit(suGoal, false));
        StepUntil([] { return !GalacticAiGoals::Find(suGoal); });
        suGoal = 0;
        Clear();
    }
    unsigned int Base() const
    {
        const std::vector<unsigned int> kSites = SitesOf(iEmpire, "Tartan_Patrol_Cruiser");
        REQUIRE(!kSites.empty());
        return kSites[0];
    }
    unsigned int Free(const char* pcType)
    {
        const unsigned int uObject = Place(Base(), (unsigned int)iEmpire, pcType);
        AddPick(pcType, (int)uObject);
        return uObject;
    }
    void Kill(unsigned int uObject)
    {
        GalacticSim::EditObject(uObject).bAlive = false;
        Step(4);
    }
    Names Listed() const
    {
        Names kNames;
        for (unsigned int i = 0; i < GalacticAiBuild::Tasks(iEmpire); ++i)
        {
            const GalacticAiBuild::Task& kTask = GalacticAiBuild::TaskAt(iEmpire, i);
            if (kTask.uGoal == suGoal && kTask.bListed)
            {
                kNames.push_back(FocDatabase::Name(kTask.uType));
            }
        }
        return kNames;
    }
};

const char* const kpcShip = "Tartan_Patrol_Cruiser";
const char* const kpcLarge = "Acclamator_Assault_Ship";
const char* const kpcBarracks = "E_Ground_Barracks";
const std::string ksShipFailed = "Production_Failed Tartan_Patrol_Cruiser";
const std::string ksNoUnits = "No_Units_Remaining";
}

namespace
{
unsigned int SourcesOf(unsigned int uSource)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticFog::Sources(); ++i)
    {
        uCount += GalacticFog::SourceAt(i).uSource == uSource ? 1 : 0;
    }
    return uCount;
}
}

TEST_CASE_NAMED(FGalacticAiDeadRows, "Unit::GalacticAi::A full unit table gives back dead rows", "[EngineFilter]")
{
    const char* const pcSpy = "Boba_Fett_Team";
    const char* const pcSquad = "Imperial_Stormtrooper_Squad";
    const unsigned int uPaid = 77;
    Runner kRunner;
    AiLog kLog;
    const unsigned int uEmpire = (unsigned int)kRunner.iEmpire;
    const unsigned int uPlanet = kRunner.Base();
    const auto fnAdd = [&](const char* pcType) {
        return GalacticSim::AddObject(TypeOf(pcType), FocDatabase::kNone, kRunner.iEmpire, uPlanet,
                                      FocCampaign::kForceGarrison);
    };
    const int iSpy = fnAdd(pcSpy);
    const int iSquad = fnAdd(pcSquad);
    REQUIRE(iSpy >= 0);
    REQUIRE(iSquad == iSpy + 1);
    while (GalacticSim::Objects() < GalacticSim::kMaxObjects - 1)
    {
        REQUIRE(fnAdd(pcSquad) >= 0);
    }
    Step(2);
    const unsigned int uSpy = (unsigned int)iSpy;
    const unsigned int uSquad = (unsigned int)iSquad;
    REQUIRE(SourcesOf(uSpy) > 0);
    REQUIRE(SourcesOf(uSquad) == 0);

    GalacticCorruption::SetSiphon(uPlanet, kRunner.iEmpire, uSpy, 0.5f, 0xFFFFFFFFu);
    REQUIRE(GalacticHeroes::Schedule(uSpy, uPlanet, 1000.0f, -1));
    REQUIRE(GalacticFog::AddSource(kRunner.iEmpire, uPlanet, GalacticFog::kFleetCount, GalacticFog::kForever, uSpy,
                                   uPaid));
    GalacticAiSelect::Assign(uSpy, 41, 1);
    GalacticAiSelect::Assign(uSquad, 41, 1);
    GalacticSim::Retire(uSpy);
    GalacticSim::Retire(uSquad);
    CHECK(GalacticSim::ObjectRoom() == 1);
    Step();
    CHECK(GalacticSim::ObjectRoom() == 3);

    REQUIRE(GalacticSim::Objects() == GalacticSim::kMaxObjects - 1);
    CHECK(fnAdd(pcSquad) == (int)GalacticSim::kMaxObjects - 1);
    CHECK(Logged("is used again") == 0);
    const unsigned int uLast = GalacticSim::ObjectAt(GalacticSim::kMaxObjects - 1).uSerial;

    CHECK(fnAdd(pcSquad) == iSpy);
    CHECK(fnAdd(pcSpy) == iSquad);
    CHECK(Logged("is used again") == 2);
    CHECK(GalacticSim::Objects() == GalacticSim::kMaxObjects);
    CHECK(GalacticSim::ObjectAt(uSpy).uSerial == uLast + 1);
    CHECK(GalacticSim::ObjectAt(uSquad).uSerial == uLast + 2);
    for (const unsigned int uRow : {uSpy, uSquad})
    {
        const GalacticAiSelect::Hold& kHold = GalacticAiSelect::HoldOf(uRow);
        CHECK(GalacticSim::ObjectAt(uRow).bAlive);
        CHECK(kHold.uAssigned == GalacticAiSelect::kNoGoal);
        CHECK(kHold.uReserved == GalacticAiSelect::kNoGoal);
        CHECK(kHold.iPool == GalacticAiSelect::kNoPool);
        CHECK(SourcesOf(uRow) == 0);
    }
    REQUIRE(GalacticCorruption::SiteOf(uPlanet));
    CHECK(GalacticCorruption::SiteOf(uPlanet)->uSiphonType == TypeOf(pcSpy));
    REQUIRE(GalacticHeroes::Count() == 1);
    CHECK(GalacticHeroes::At(0).uObjectType == TypeOf(pcSpy));
    CHECK(GalacticHeroes::At(0).uType == TypeOf(pcSpy));

    Step(2);
    CHECK(SourcesOf(uSpy) == 0);
    CHECK(SourcesOf(uSquad) > 0);
    CHECK(SourcesOf(GalacticFog::kNoSource) == 1);

    GalacticSim::Retire(uSpy);
    const std::string sRefused = " at planet " + std::to_string(uPlanet) + " refused";
    CHECK(Logged(sRefused) == 0);
    CHECK(GalacticSim::ObjectRoom() == 0);
    CHECK(fnAdd(pcSquad) == -1);
    CHECK(Logged(sRefused) == 1);
    Step();
    CHECK(fnAdd(pcSquad) == iSpy);
    CHECK(GalacticSim::ObjectAt(uSpy).uSerial == uLast + 3);
}

TEST_CASE_NAMED(FGalacticAiNoRoom, "Unit::GalacticAi::No room fails the purchase at once", "[EngineFilter]")
{
    Runner kRunner("Friendly");
    const unsigned int uEmpire = (unsigned int)kRunner.iEmpire;
    SUBCASE("no place for another object")
    {
        const unsigned int uPlanet = kRunner.Base();
        while (GalacticSim::Objects() < GalacticSim::kMaxObjects)
        {
            Place(uPlanet, uEmpire, kpcBarracks);
        }
        AddPick(kpcShip);
        kRunner.Start();
        StepUntil([] { return !skSignals.empty(); });
        Step(30);
        CHECK(skSignals == Names{ksShipFailed, ksNoUnits});
        CHECK(GalacticAiBuild::TallyOf(kRunner.iEmpire).uBought == 0);
        return;
    }
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        for (int i = 0; GalacticSim::Planet(p).iOwner == kRunner.iEmpire &&
                        i < FocDatabase::GetInt(GalacticSim::Planet(p).uType, "Special_Structures_Land", 3);
             ++i)
        {
            Place(p, uEmpire, kpcBarracks);
        }
    }
    AddPick(kpcBarracks);
    AddPick(kpcShip);
    kRunner.Start();
    CHECK(skSignals == Names{"Production_Failed E_Ground_Barracks"});
    REQUIRE(GalacticAiBuild::Tasks(kRunner.iEmpire) == 2);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).eState == GalacticAiBuild::kFailed);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 1).eState == GalacticAiBuild::kWaiting);
    CHECK(GalacticAiBuild::Produced(suGoal, 0) == GalacticAi::kAnswerLater);
    CHECK(kRunner.Listed() == Names{kpcShip});

    int iRoom = 0;
    REQUIRE(GalacticProduction::PopulationRoom(kRunner.iEmpire, &iRoom));
    const unsigned int uBase = kRunner.Base();
    for (; iRoom >= 2; iRoom -= 2)
    {
        Place(uBase, uEmpire, kpcShip);
    }
    Step(4);
    CHECK(skSignals == Names{"Production_Failed E_Ground_Barracks", ksShipFailed, ksNoUnits});
    CHECK(GalacticAiBuild::Produced(suGoal, 0) == GalacticAi::kAnswerFailed);
    Step(30);
    CHECK(skSignals.size() == 3);
}

TEST_CASE_NAMED(FGalacticAiFailedType, "Unit::GalacticAi::A failed type leaves the list", "[EngineFilter]")
{
    Runner kRunner;
    siStage = (int)kRunner.Base();
    sbSynchronized = true;
    const unsigned int uOne = kRunner.Free(kpcShip);
    const unsigned int uTwo = kRunner.Free(kpcShip);
    const unsigned int uLarge = kRunner.Free(kpcLarge);
    AddPick(kpcLarge);
    kRunner.Start();
    CHECK(kRunner.Listed() == Names{kpcShip, kpcShip, kpcLarge, kpcLarge});
    CHECK(GalacticAiSelect::HoldOf(uOne).uAssigned == suGoal);
    kRunner.Kill(uOne);
    CHECK(kRunner.Listed() == Names{kpcShip, kpcLarge, kpcLarge});
    CHECK(skSignals == Names{ksShipFailed});
    kRunner.Kill(uLarge);
    CHECK(skSignals == Names{ksShipFailed, std::string("Production_Failed ") + kpcLarge});
    kRunner.Kill(uTwo);
    CHECK(skSignals == Names{ksShipFailed, std::string("Production_Failed ") + kpcLarge, ksShipFailed});
    CHECK(kRunner.Listed() == Names{kpcLarge});
    kRunner.Stop();

    siStage = (int)kRunner.Base();
    const unsigned int uJoined = kRunner.Free(kpcShip);
    AddPick(kpcShip);
    kRunner.Start();
    StepUntil([&] { return GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).bJoined; });
    int iRoom = 0;
    REQUIRE(GalacticProduction::PopulationRoom(kRunner.iEmpire, &iRoom));
    std::vector<unsigned int> kFill;
    for (; iRoom >= 2; iRoom -= 2)
    {
        kFill.push_back(Place(kRunner.Base(), (unsigned int)kRunner.iEmpire, kpcShip));
    }
    Step(4);
    CHECK(skSignals == Names{ksShipFailed});
    CHECK(kRunner.Listed() == Names{kpcShip});
    kRunner.Kill(uJoined);
    CHECK(skSignals == Names{ksShipFailed, ksNoUnits});
    for (unsigned int uObject : kFill)
    {
        GalacticSim::EditObject(uObject).bAlive = false;
    }
    kRunner.Stop();

    const auto fnJoined = [&] {
        return GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).bJoined && GalacticAiBuild::TaskAt(kRunner.iEmpire, 1).bJoined;
    };
    siStage = (int)kRunner.Base();
    const unsigned int uShip = kRunner.Free(kpcShip);
    const unsigned int uOther = kRunner.Free(kpcShip);
    kRunner.Free("Darth_Team");
    kRunner.Start();
    StepUntil(fnJoined);
    kRunner.Kill(uShip);
    CHECK(skSignals.empty());
    kRunner.Kill(uOther);
    CHECK(skSignals == Names{ksNoUnits});
    CHECK(kRunner.Listed() == Names{"Darth_Team"});
    kRunner.Stop();

    siStage = (int)kRunner.Base();
    const unsigned int uLeaves = kRunner.Free(kpcShip);
    const unsigned int uLast = kRunner.Free(kpcShip);
    kRunner.Start();
    StepUntil(fnJoined);
    REQUIRE(GalacticAiBuild::ReleaseUnit(uLeaves));
    CHECK(GalacticAiSelect::Free(kRunner.iEmpire, uLeaves));
    CHECK(skSignals.empty());
    REQUIRE(GalacticAiBuild::ReleaseUnit(uLast));
    CHECK(skSignals == Names{ksNoUnits});
    kRunner.Stop();

    siStage = (int)kRunner.Base();
    kRunner.Free(kpcShip);
    AddPick(kpcShip);
    kRunner.Start();
    StepUntil([&] { return GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).bJoined; });
    GalacticAiBuild::ReleaseForce(suGoal, 0);
    CHECK(skSignals == Names{ksNoUnits});
    CHECK(kRunner.Listed() == Names{kpcShip});
}

TEST_CASE_NAMED(FGalacticAiLimitUnits, "Unit::GalacticAi::The build time limit counts free units and a release lowers it",
                "[EngineFilter]")
{
    Runner kRunner;
    siStage = (int)kRunner.Base();
    const unsigned int uLost = kRunner.Free(kpcShip);
    const unsigned int uReleased = kRunner.Free(kpcLarge);
    kRunner.Free("Darth_Team");
    AddPick(kpcShip);
    kRunner.Start();
    const auto fnLimit = [] { return GalacticAiSelect::Get_Linear_Build_Time(*GalacticAiGoals::Find(suGoal)); };
    const auto fnSeconds = [](const char* pcType) { return GalacticProduction::PlainSeconds(TypeOf(pcType)); };
    const double dFactor = GalacticAiData::Get_Difficulty_Adjustment(kRunner.iEmpire).dBuildTime;
    const float fStays = 2.0f * fnSeconds(kpcShip) + fnSeconds("Darth_Team");
    REQUIRE(fnSeconds(kpcShip) > 0.0f);
    REQUIRE(fnSeconds(kpcLarge) > 0.0f);
    CHECK(fnLimit() == doctest::Approx((fStays + fnSeconds(kpcLarge)) * dFactor));
    StepUntil([&] {
        return GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).bJoined && GalacticAiBuild::TaskAt(kRunner.iEmpire, 1).bJoined;
    });
    kRunner.Kill(uLost);
    CHECK(fnLimit() == doctest::Approx((fStays + fnSeconds(kpcLarge)) * dFactor));
    REQUIRE(GalacticAiBuild::ReleaseUnit(uReleased));
    CHECK(fnLimit() == doctest::Approx(fStays * dFactor));
}

TEST_CASE_NAMED(FGalacticAiOpenRequests, "Unit::GalacticAi::Open requests allocate their price once", "[EngineFilter]")
{
    Runner kRunner("Friendly");
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        for (int i = 0; GalacticSim::Planet(p).iOwner == kRunner.iEmpire &&
                        i < FocDatabase::GetInt(GalacticSim::Planet(p).uType, "Special_Structures_Land", 3);
             ++i)
        {
            Place(p, (unsigned int)kRunner.iEmpire, kpcBarracks);
        }
    }
    AddPick(kpcShip);
    AddPick(kpcBarracks);
    skRoster.fCost = 2000.0f;
    kRunner.Start();
    const GalacticAiBudget::Row* const pRow = GalacticAiBudget::RowOf(kRunner.iEmpire, suGoal);
    REQUIRE(pRow);
    CHECK(skSignals == Names{"Production_Failed E_Ground_Barracks"});
    CHECK(pRow->fCost == 1250.0f + 500.0f);
    CHECK(pRow->fUnallocated == 2000.0f - 1750.0f);
    Step(9);
    CHECK(GalacticAiBudget::RowOf(kRunner.iEmpire, suGoal)->fCost == 1750.0f);
    kRunner.Stop();

    const unsigned int uShared = kRunner.Free(kpcShip);
    AddPick(kpcShip, (int)uShared, 1);
    kRunner.Start();
    REQUIRE(GalacticAiBuild::Tasks(kRunner.iEmpire) == 2);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).eState == GalacticAiBuild::kDone);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).iChosen == (int)uShared);
    CHECK(GalacticAiSelect::Free(kRunner.iEmpire, uShared));
    CHECK(GalacticAiSelect::HoldOf(uShared).uReserved == GalacticAiSelect::kNoGoal);
    CHECK(GalacticAiGoals::Find(suGoal)->kEstimate.uUnits == 0);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 1).eState == GalacticAiBuild::kWaiting);
    CHECK(GalacticAiBudget::RowOf(kRunner.iEmpire, suGoal)->fCost == 1250.0f);
    CHECK(GalacticAiBudget::RowOf(kRunner.iEmpire, suGoal)->fUnallocated == -1250.0f);
}

namespace
{
std::vector<unsigned int> skAdded;

void KeepAdded(int, unsigned int uObject)
{
    skAdded.push_back(uObject);
}
}

TEST_CASE_NAMED(FGalacticAiOffer, "Unit::GalacticAi::An open purchase looks at a new free ship", "[EngineFilter]")
{
    Runner kRunner;
    const unsigned int uEmpire = (unsigned int)kRunner.iEmpire;
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    kRunner.Start();
    REQUIRE(GalacticAiBuild::Tasks(kRunner.iEmpire) == 1);
    CHECK(GalacticAiBudget::RowOf(kRunner.iEmpire, suGoal)->fCost == 1250.0f);
    skAdded.clear();
    kRunner.kHooks.kHooks.pfnFreeStoreAdded = KeepAdded;
    const unsigned int uStranger = Place(kRunner.Base(), uEmpire, kpcShip);
    Step(7);
    CHECK(skAdded == std::vector<unsigned int>{uStranger});
    CHECK(GalacticAiSelect::Free(kRunner.iEmpire, uStranger));
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).eState < GalacticAiBuild::kBuilding);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).iObject == -1);

    const unsigned int uOwn = Place(kRunner.Base(), uEmpire, kpcShip);
    GalacticAi::Estimate kOwn = {};
    kOwn.uUnits = 1;
    kOwn.akUnits[0] = {TypeOf(kpcShip), 0, (int)uOwn, 0, GalacticSim::ObjectAt(uOwn).uSerial};
    const_cast<GalacticAiGoals::Goal*>(GalacticAiGoals::Find(suGoal))->kEstimate = kOwn;
    GalacticAiSelect::Reserve(kRunner.iEmpire, suGoal, kOwn);
    Step(4);
    CHECK(skAdded == std::vector<unsigned int>{uStranger, uOwn});
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).eState == GalacticAiBuild::kDone);
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).iChosen == (int)uOwn);
    CHECK(GalacticAiSelect::Free(kRunner.iEmpire, uOwn));
    CHECK(GalacticAiBudget::RowOf(kRunner.iEmpire, suGoal)->fCost == 0.0f);
    CHECK(!GalacticAiBuild::ReleaseUnit(uOwn));
    Step(4);
    CHECK(skAdded == std::vector<unsigned int>{uStranger, uOwn});
    kRunner.Stop();
}

TEST_CASE_NAMED(FGalacticAiUnstaged, "Unit::GalacticAi::An unstaged purchase enters the free store once",
                "[EngineFilter]")
{
    Runner kRunner;
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    kRunner.kHooks.kHooks.pfnFreeStoreAdded = KeepAdded;
    kRunner.Start();
    skAdded.clear();
    StepUntil([&] { return GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).eState == GalacticAiBuild::kDone; });
    CHECK(GalacticAiBuild::TaskAt(kRunner.iEmpire, 0).iObject == -1);
    Step(30);
    REQUIRE(skAdded.size() == 1);
    CHECK(GalacticSim::ObjectAt(skAdded[0]).uType == TypeOf(kpcShip));
    CHECK(GalacticAiSelect::Free(kRunner.iEmpire, skAdded[0]));
}

TEST_CASE_NAMED(FGalacticAiOwnerChecks, "Unit::GalacticAi::Orders keep the owner checks", "[EngineFilter]")
{
    Runner kRunner;
    const unsigned int uBase = kRunner.Base();
    const int iEmpire = kRunner.iEmpire;
    unsigned int uForeign = 0;
    while (uForeign < GalacticSim::Planets() && GalacticSim::Planet(uForeign).iOwner != kRunner.iRebel)
    {
        ++uForeign;
    }
    REQUIRE(uForeign < GalacticSim::Planets());
    unsigned int uSerial = 0;
    const auto fnBuys = [&](unsigned int uPlanet, unsigned int uDomain, const char* pcType) {
        return GalacticProduction::Buy(iEmpire, uPlanet, (GalacticProduction::Domain)uDomain, TypeOf(pcType), &uSerial);
    };
    CHECK(!fnBuys(uForeign, GalacticProduction::kSpace, kpcShip));
    CHECK(!fnBuys(uBase, GalacticProduction::kSpace, "Corellian_Corvette"));
    CHECK(!fnBuys(uBase, GalacticProduction::kGround, kpcShip));
    CHECK(!fnBuys(uBase, 7, kpcShip));
    CHECK(!fnBuys(GalacticSim::Planets(), GalacticProduction::kSpace, kpcShip));
    CHECK(!fnBuys(0xFFFFFFFFu, GalacticProduction::kSpace, kpcShip));
    CHECK(uSerial == 0);
    const auto fnOrder = [&](int iSender) {
        GalacticSim::Command kCommand = {};
        kCommand.uKind = GalacticSim::kCmdBuy;
        kCommand.aiArg[0] = (int)uBase;
        kCommand.aiArg[1] = GalacticProduction::kSpace;
        kCommand.aiArg[3] = iSender;
        strcpy_s(kCommand.acName, kpcShip);
        REQUIRE(GalacticSim::Push(kCommand));
        Step();
        return GalacticProduction::QueuedCount(uBase, GalacticProduction::kSpace);
    };
    CHECK(fnOrder(kRunner.iRebel) == 0);
    CHECK(fnOrder(iEmpire) == 0);
    CHECK(fnBuys(uBase, GalacticProduction::kSpace, kpcShip));
    unsigned int uCount = 0;
    const GalacticProduction::Entry* const pQueue =
        GalacticProduction::Queue(uBase, GalacticProduction::kSpace, &uCount);
    REQUIRE(uCount == 1);
    CHECK(pQueue[0].uSerial == uSerial);
    CHECK(pQueue[0].iPlayer == iEmpire);
}

TEST_CASE_NAMED(FGalacticAiTaskLimit, "Unit::GalacticAi::Build tasks stop at their limit", "[EngineFilter]")
{
    Runner kRunner;
    AiLog kLog;
    GalacticAiGoals::Goal kGoal = GoalOf(kRunner.iEmpire, "T_Plan", -1);
    kGoal.kEstimate.uUnits = GalacticAi::kMaxUnits;
    for (GalacticAi::Unit& kUnit : kGoal.kEstimate.akUnits)
    {
        kUnit = {TypeOf(kpcShip), 0, -1, 0};
    }
    for (unsigned int i = 0; i < GalacticAiBuild::kMaxTasks / GalacticAi::kMaxUnits; ++i)
    {
        ++kGoal.uSerial;
        REQUIRE(GalacticAiBuild::Open(kGoal));
    }
    CHECK(GalacticAiBuild::Tasks(kRunner.iEmpire) == 1024);
    const unsigned int uFirst = kGoal.uSerial;
    ++kGoal.uSerial;
    kGoal.kEstimate.uUnits = 1;
    CHECK(!GalacticAiBuild::Open(kGoal));
    CHECK(!GalacticAiBuild::Open(kGoal));
    CHECK(Logged("build tasks") == 1);
    CHECK(GalacticAiBuild::Tasks(kRunner.iEmpire) == 1024);
    GalacticAiGoals::Goal kFirst = kGoal;
    kFirst.uSerial = uFirst;
    GalacticAiBuild::Close(kFirst);
    CHECK(GalacticAiBuild::Tasks(kRunner.iEmpire) == 1024 - GalacticAi::kMaxUnits);
    CHECK(GalacticAiBuild::Open(kGoal));
}

namespace
{
const char* const kpcFactory = "E_Ground_Light_Vehicle_Factory";

void SetTolerance(double dTolerance)
{
    const_cast<GalacticAiData::Goal&>(GalacticAiData::GoalAt(GalacticAiData::FindGoal("T_Goal"))).dDelayTolerance =
        dTolerance;
}

struct Queues : Runner
{
    std::vector<unsigned int> kBases;

    explicit Queues(unsigned int uBases, const std::string& sFlags = "Global") : Runner(sFlags)
    {
        const std::vector<unsigned int> kGround = SitesOf(iEmpire, kpcBarracks);
        for (unsigned int uPlanet : SitesOf(iEmpire, kpcShip))
        {
            if (kBases.size() < uBases && std::count(kGround.begin(), kGround.end(), uPlanet) &&
                FocDatabase::GetInt(GalacticSim::Planet(uPlanet).uType, "Special_Structures_Land", 3) >= 3)
            {
                kBases.push_back(uPlanet);
            }
        }
        REQUIRE(kBases.size() == uBases);
        for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
        {
            if (GalacticSim::Planet(p).iOwner == iEmpire && !std::count(kBases.begin(), kBases.end(), p))
            {
                Abandon(p);
            }
        }
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            GalacticSim::SimObject& kObject = GalacticSim::EditObject(i);
            kObject.bAlive = kObject.bAlive && (kObject.iOwner != iEmpire ||
                                                kObject.uKind != FocCampaign::kForceGroundStructure);
        }
    }
    void Abandon(unsigned int uPlanet) const
    {
        GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
        kPlanet.iOwner = iRebel;
        kPlanet.iControlPlayer = iRebel;
        kPlanet.iBaseOwner = -1;
        kPlanet.uStation = FocDatabase::kNone;
        kPlanet.iStationLevel = 0;
        kPlanet.iStationOwner = -1;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            GalacticSim::SimObject& kObject = GalacticSim::EditObject(i);
            kObject.bAlive = kObject.bAlive && kObject.uPlanet != uPlanet;
        }
    }
    const GalacticAiBuild::Task& Task(unsigned int uIndex) const
    {
        REQUIRE(uIndex < GalacticAiBuild::Tasks(iEmpire));
        return GalacticAiBuild::TaskAt(iEmpire, uIndex);
    }
    unsigned int UntilState(unsigned int uIndex, GalacticAiBuild::State eState)
    {
        StepUntil([&] { return Task(uIndex).eState == eState; });
        return GalacticClock::SyncFrame();
    }
    void Buy(unsigned int uPlanet, GalacticProduction::Domain eDomain, const char* pcType)
    {
        REQUIRE(GalacticProduction::Buy(iEmpire, uPlanet, eDomain, TypeOf(pcType)));
    }
    bool Stands(const char* pcType, unsigned int uPlanet) const
    {
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uType == TypeOf(pcType))
            {
                return true;
            }
        }
        return false;
    }
};
}

TEST_CASE_NAMED(FGalacticAiTurns, "Unit::GalacticAi::Queues take turns after thirty frames", "[EngineFilter]")
{
    Queues kQueues(1);
    const unsigned int uBase = kQueues.kBases[0];
    const unsigned int uState = GalacticRandom::State();
    const unsigned int uDraws = GalacticRandom::Draws();
    const unsigned int uGround = (unsigned int)GalacticRandom::Integer(1, 30);
    const unsigned int uSpace = (unsigned int)GalacticRandom::Integer(1, 30);
    const unsigned int uStamped = GalacticRandom::Draws();
    GalacticRandom::Restore(uState, uDraws);
    const unsigned int uFirst = GalacticClock::ModeFrame();
    GalacticAi::ServicePlanet(uBase);
    CHECK(GalacticRandom::Draws() == uStamped);
    GalacticAi::ServicePlanet(uBase);
    CHECK(GalacticRandom::Draws() == uStamped);

    AddPick(kpcBarracks);
    AddPick(kpcShip);
    skRoster.fCost = 1750.0f;
    skValues["T_GOAL"] = 1.0;
    StepUntil([] { return suGoal != 0; });
    unsigned int auBid[2] = {};
    unsigned int auBuild[2] = {};
    for (unsigned int n = 0; n < 130; ++n)
    {
        if (n == 10)
        {
            GalacticClock::Hold();
        }
        if (n == 30)
        {
            GalacticClock::Release();
        }
        const unsigned int uMode = GalacticClock::ModeFrame();
        Step();
        for (unsigned int i = 0; i < 2; ++i)
        {
            const GalacticAiBuild::Task& kTask = kQueues.Task(i);
            auBid[i] = !auBid[i] && kTask.iPlanet == (int)uBase ? uMode : auBid[i];
            auBuild[i] = !auBuild[i] && kTask.eState == GalacticAiBuild::kBuilding ? uMode : auBuild[i];
        }
    }
    REQUIRE(auBid[0]);
    REQUIRE(auBid[1]);
    CHECK((auBid[0] - (uFirst - uGround)) % 31 == 0);
    CHECK((auBid[1] - (uFirst - uSpace)) % 31 == 0);
    CHECK(auBuild[0] == auBid[0] + 31);
    CHECK(auBuild[1] == auBid[1] + 31);

    const float fBefore = Credits((unsigned int)kQueues.iEmpire);
    StepUntil([] { return GalacticAiBuild::Produced(suGoal, 0) != GalacticAi::kAnswerLater; });
    CHECK(GalacticAiBuild::Produced(suGoal, 0) == GalacticAi::kAnswerDone);
    CHECK(kQueues.Stands(kpcBarracks, uBase));
    CHECK(Credits((unsigned int)kQueues.iEmpire) < fBefore);
    CHECK(skSignals.empty());
    CHECK(kQueues.Listed() == Names{kpcBarracks, kpcShip});
}

TEST_CASE_NAMED(FGalacticAiBids, "Unit::GalacticAi::The best planet gets the order", "[EngineFilter]")
{
    Queues kQueues(2);
    const unsigned int uOne = kQueues.kBases[0];
    const unsigned int uTwo = kQueues.kBases[1];
    const int iEmpire = kQueues.iEmpire;
    GalacticSim::EditPlanet(uOne).iStationLevel = 2;
    GalacticSim::EditPlanet(uTwo).iStationLevel = 4;
    const double dScore = (double)GalacticProduction::Seconds(iEmpire, uOne, TypeOf(kpcShip)) *
                          GalacticProduction::Price(iEmpire, uOne, TypeOf(kpcShip)) / 1250.0;
    const unsigned int uBest = uOne;
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    kQueues.Start();
    kQueues.UntilState(0, GalacticAiBuild::kBuilding);
    CHECK(kQueues.Task(0).iPlanet == (int)uBest);
    CHECK(kQueues.Task(0).fScore == doctest::Approx(dScore));

    Step(60);
    int iRoom = 0;
    REQUIRE(GalacticProduction::PopulationRoom(iEmpire, &iRoom));
    std::vector<unsigned int> kFill;
    for (; iRoom >= 2; iRoom -= 2)
    {
        kFill.push_back(Place(uOne, (unsigned int)iEmpire, kpcShip));
    }
    const float fBefore = Credits((unsigned int)iEmpire);
    Step(4);
    CHECK(skSignals == Names{ksShipFailed, ksNoUnits});
    CHECK(GalacticProduction::QueuedCount(uBest, GalacticProduction::kSpace) == 0);
    CHECK(Credits((unsigned int)iEmpire) > fBefore);
    for (unsigned int uObject : kFill)
    {
        GalacticSim::EditObject(uObject).bAlive = false;
    }
    kQueues.Stop();

    kQueues.Buy(uBest, GalacticProduction::kSpace, kpcShip);
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    kQueues.Start();
    kQueues.UntilState(0, GalacticAiBuild::kBuilding);
    CHECK(kQueues.Task(0).iPlanet == (int)(uBest == uOne ? uTwo : uOne));
}

TEST_CASE_NAMED(FGalacticAiUrgency, "Unit::GalacticAi::Held purchases start by urgency", "[EngineFilter]")
{
    Queues kQueues(1, "Friendly");
    const unsigned int uBase = kQueues.kBases[0];
    const int iEmpire = kQueues.iEmpire;
    REQUIRE(GalacticProduction::Seconds(iEmpire, uBase, TypeOf(kpcFactory)) >
            GalacticProduction::Seconds(iEmpire, uBase, TypeOf(kpcBarracks)));
    Place(uBase, (unsigned int)iEmpire, kpcBarracks);
    kQueues.Buy(uBase, GalacticProduction::kGround, "Imperial_Stormtrooper_Squad");
    AddPick(kpcBarracks);
    AddPick(kpcFactory);
    skRoster.fCost = 1000.0f;
    kQueues.Start();
    kQueues.UntilState(0, GalacticAiBuild::kQueued);
    kQueues.UntilState(1, GalacticAiBuild::kQueued);
    CHECK(kQueues.Task(0).uOrder < kQueues.Task(1).uOrder);
    kQueues.UntilState(1, GalacticAiBuild::kBuilding);
    CHECK(kQueues.Task(0).eState == GalacticAiBuild::kQueued);

    Step(60);
    REQUIRE(GalacticAiGoals::Exit(suGoal, false));
    StepUntil([] { return !GalacticAiGoals::Find(suGoal); });
    Step(31);
    CHECK(GalacticAiBuild::Tasks(iEmpire) == 0);
    CHECK(GalacticProduction::QueuedCount(uBase, GalacticProduction::kGround) == 0);
    CHECK(GalacticAiBudget::AccountOf(iEmpire).fDead == 0.0f);
    CHECK(!kQueues.Stands(kpcFactory, uBase));
}

TEST_CASE_NAMED(FGalacticAiOwnPlanet, "Unit::GalacticAi::Structures wait at their own planet", "[EngineFilter]")
{
    Queues kQueues(2, "Friendly");
    const int iEmpire = kQueues.iEmpire;
    AddPick(kpcBarracks);
    AddPick(kpcFactory);
    skRoster.fCost = 1000.0f;
    for (unsigned int uPlanet : kQueues.kBases)
    {
        kQueues.Buy(uPlanet, GalacticProduction::kGround, kpcFactory);
        kQueues.Buy(uPlanet, GalacticProduction::kGround, kpcBarracks);
    }
    kQueues.Start();
    const int iTarget = GalacticAiGoals::Find(suGoal)->iTarget;
    REQUIRE(iTarget >= 0);
    CHECK(skSignals.empty());
    const unsigned int uOther = kQueues.kBases[(int)kQueues.kBases[0] == iTarget ? 1 : 0];
    CHECK(GalacticProduction::Cancel(iEmpire, uOther, GalacticProduction::kGround, 1, TypeOf(kpcBarracks)));
    CHECK(GalacticProduction::Cancel(iEmpire, uOther, GalacticProduction::kGround, 0, TypeOf(kpcFactory)));
    CHECK(GalacticProduction::Cancel(iEmpire, (unsigned int)iTarget, GalacticProduction::kGround, 1,
                                     TypeOf(kpcBarracks)));
    const unsigned int uFirst = kQueues.UntilState(0, GalacticAiBuild::kQueued);
    const unsigned int uSecond = kQueues.UntilState(1, GalacticAiBuild::kQueued);
    CHECK(uSecond == uFirst + 31);
    Step(480);
    CHECK(GalacticClock::SyncFrame() > kQueues.Task(0).uUntil);
    CHECK(kQueues.Task(0).eState == GalacticAiBuild::kQueued);
    CHECK(kQueues.Task(0).iPlanet == iTarget);
    CHECK(GalacticProduction::QueuedCount(uOther, GalacticProduction::kGround) == 0);
    kQueues.Abandon((unsigned int)iTarget);
    Place((unsigned int)iTarget, (unsigned int)kQueues.iRebel, "Rebel_Infantry_Squad");
    Step(4);
    CHECK(skSignals == Names{"Production_Failed E_Ground_Barracks",
                             std::string("Production_Failed ") + kpcFactory, ksNoUnits});
}

TEST_CASE_NAMED(FGalacticAiReservation, "Unit::GalacticAi::Places in a queue run out", "[EngineFilter]")
{
    Queues kQueues(2);
    const int iEmpire = kQueues.iEmpire;
    const unsigned int uOne = kQueues.kBases[0];
    const unsigned int uTwo = kQueues.kBases[1];
    kQueues.Buy(uOne, GalacticProduction::kGround, kpcFactory);
    AddPick(kpcBarracks);
    skRoster.fCost = 500.0f;
    kQueues.Start();
    kQueues.UntilState(0, GalacticAiBuild::kBuilding);
    CHECK(kQueues.Task(0).iPlanet == (int)uTwo);
    kQueues.Stop();

    kQueues.Abandon(uTwo);
    kQueues.Buy(uOne, GalacticProduction::kSpace, kpcLarge);
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    skRoster.fSeconds = 600.0f;
    SetTolerance(100.0);
    kQueues.Start();
    REQUIRE(GalacticAiBudget::Mark(iEmpire, suGoal, 5000.0f));
    const unsigned int uHeld = kQueues.UntilState(0, GalacticAiBuild::kQueued);
    REQUIRE(GalacticClock::ModeFrame() == uHeld);
    CHECK(kQueues.Task(0).uUntil == uHeld - 1 + 15 * 30);
    CHECK(GalacticProduction::QueuedCount(uOne, GalacticProduction::kSpace) == 1);
    CHECK(kQueues.UntilState(0, GalacticAiBuild::kWaiting) == uHeld + 15 * 31);
}

TEST_CASE_NAMED(FGalacticAiBuildTime, "Unit::GalacticAi::A plan that builds too long is given up", "[EngineFilter]")
{
    AiLog kLog;
    Queues kQueues(1);
    const int iEmpire = kQueues.iEmpire;
    const unsigned int uBase = kQueues.kBases[0];
    const auto fnEstimate = [] {
        return GalacticAiBuild::Estimate_Remaining_Build_Time(*GalacticAiGoals::Find(suGoal));
    };
    kQueues.Buy(uBase, GalacticProduction::kSpace, kpcLarge);
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    skRoster.fSeconds = 600.0f;
    SetTolerance(100.0);
    kQueues.Start();
    REQUIRE(GalacticAiBudget::Mark(iEmpire, suGoal, 5000.0f));
    kQueues.UntilState(0, GalacticAiBuild::kQueued);
    unsigned int uCount = 0;
    const float fLeft = GalacticProduction::Queue(uBase, GalacticProduction::kSpace, &uCount)[0].fLast;
    REQUIRE(uCount == 1);
    const float fBuild = GalacticProduction::Seconds(iEmpire, uBase, TypeOf(kpcShip));
    const float fWait = GalacticAiBudget::PurchaseWait(iEmpire, suGoal, 1250.0f);
    CHECK(fnEstimate() == doctest::Approx(fLeft + std::max(fBuild, fWait) + fBuild));
    kQueues.Stop();

    SetTolerance(2.0);
    kQueues.Abandon(uBase);
    const float fPlain = FocDatabase::GetFloat(TypeOf(kpcShip), "Build_Time_Seconds", 0.0f);
    const GalacticAiGoals::Turn& kTurn = GalacticAiGoals::TurnOf(iEmpire);
    const auto fnSeconds = [fPlain] {
        return fPlain + (GalacticClock::SyncFrame() - GalacticAiGoals::Find(suGoal)->uProposed) / 30.0f;
    };
    REQUIRE(fPlain > 0.0f);
    const float fLimit =
        (fPlain * (float)GalacticAiData::Get_Difficulty_Adjustment(iEmpire).dBuildTime + 5.0f) * 2.0f;
    REQUIRE(fPlain < fLimit);
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    skRoster.fSeconds = 15.0f;
    kQueues.Start();
    skValues["T_GOAL"] = 1.0;
    CHECK(kQueues.Task(0).eState == GalacticAiBuild::kWaiting);
    CHECK(fnEstimate() == fPlain);
    StepUntil([&] { return fnSeconds() > fLimit + 20.0f; });
    CHECK(Logged("estimated build time") == 0);
    const unsigned int uKept = suGoal;
    REQUIRE(GalacticAiGoals::SetRemovable(uKept, true));
    const unsigned int uPasses = kTurn.uPasses;
    StepUntil([&] { return !GalacticAiGoals::Find(uKept); });
    CHECK(kTurn.uPasses == uPasses + 1);
    CHECK(Logged("estimated build time") == 1);

    suGoal = 0;
    kQueues.Start();
    skValues["T_GOAL"] = 1.0;
    REQUIRE(GalacticAiGoals::SetRemovable(suGoal, true));
    const unsigned int uProposed = GalacticAiGoals::Find(suGoal)->uProposed;
    StepUntil([&] { return !GalacticAiGoals::Find(suGoal); });
    const float fClosed = fPlain + (GalacticClock::SyncFrame() - uProposed) / 30.0f;
    CHECK(fClosed > fLimit);
    CHECK(fClosed < fLimit + 0.1f);
    CHECK(Logged("estimated build time") == 2);
}

TEST_CASE_NAMED(FGalacticAiActiveDesire, "Unit::GalacticAi::A running goal is wanted a little more", "[EngineFilter]")
{
    AiFiles kFiles;
    kFiles.Goal("T_Old", "Hero", "Global");
    kFiles.Goal("T_New", "Hero", "Global");
    kFiles.sTemplates = ksHeroTemplate;
    Overlay kOverlay;
    kFiles.Write(kOverlay, "T_Base");
    Conquest kConquest(kpcGateways);
    kConquest.Begin();
    LoadAi();
    REQUIRE(AddPlanFor("T_Plan", "T_Old | T_New"));
    REQUIRE(GalacticAiData::OrderPlans());
    AiHooks kHooks;
    const int iEmpire = (int)PlayerOf("Empire");
    const GalacticAiGoals::Turn& kTurn = GalacticAiGoals::TurnOf(iEmpire);
    SetCredits(iEmpire, 15.0f);
    skValues = {{"T_OLD", 5.0}, {"T_NEW", 0.0}};
    StepUntil([&] { return suStarted == 1; });
    REQUIRE(ActiveNames(iEmpire) == std::vector<std::string>{"T_Old"});
    const auto fnAfter = [&](double dOld, double dNew) {
        skValues = {{"T_OLD", dOld}, {"T_NEW", dNew}};
        const unsigned int uPasses = kTurn.uPasses;
        StepUntil([&] { return kTurn.uPasses >= uPasses + 2; });
        return ActiveNames(iEmpire);
    };
    const std::vector<std::string> kOld = {"T_Old"};
    const std::vector<std::string> kNew = {"T_New"};
    CHECK(fnAfter(5.0, 6.0) == kOld);
    CHECK(fnAfter(5.0, 6.40) == kOld);
    CHECK(fnAfter(39.0, 39.03) == kOld);
    CHECK(fnAfter(40.0, 40.01) == kNew);
    CHECK(fnAfter(6.41, 5.0) == kOld);
}

TEST_CASE_NAMED(FGalacticAiLostEvent, "Unit::GalacticAi::A goal ends when its event is lost", "[EngineFilter]")
{
    Queues kQueues(1);
    AddPick(kpcShip);
    skRoster.fCost = 1250.0f;
    kQueues.Start();
    const unsigned int uGoal = suGoal;
    const GalacticAi::Signal kOther = {0, 0, GalacticAiBuild::kUnitDestroyed, FocDatabase::kNone, -1, -1};
    const GalacticAi::Signal kSignal = {uGoal, 0, GalacticAiBuild::kUnitDestroyed, FocDatabase::kNone, -1, -1};
    for (unsigned int i = 0; i < 1024; ++i)
    {
        GalacticAi::Tell(kOther);
    }
    CHECK(!GalacticAiGoals::Find(uGoal)->bExited);
    GalacticAi::Tell(kSignal);
    CHECK(GalacticAiGoals::Find(uGoal)->bExited);
    Step(2);
    CHECK(GalacticAiGoals::Active(kQueues.iEmpire) == 0);
}
