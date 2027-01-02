#include "unit/galactic_testing.h"

#include <limits.h>
#include <string.h>

#include <string>
#include <vector>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTech.h"

using namespace GalacticTesting;

namespace
{
const char* const kpcGateways = "Sandbox_Gateways_Rebel";

std::vector<std::string> skLines;

void KeepLine(const char*, const char* pcLine)
{
    skLines.push_back(pcLine);
}

struct StoryLog
{
    StoryLog()
    {
        skLines.clear();
        EawSetLogSink(KeepLine);
    }
    ~StoryLog()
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
    return "<" + sName + ">" + sValue + "</" + sName + ">";
}

std::string Event(const std::string& sName, const std::string& sType, const std::string& sParam,
                  const std::string& sRest = "")
{
    return "<Event Name=\"" + sName + "\">" + Tag("Event_Type", sType) + Tag("Event_Param1", sParam) + sRest +
           "</Event>\n";
}

std::string After(const std::string& sName, const std::string& sPrereq, const std::string& sRest = "")
{
    return Event(sName, "STORY_TRIGGER", "", Tag("Prereq", sPrereq) + sRest);
}

std::string Reward(const std::string& sType, const std::string& sFirst = "", const std::string& sSecond = "")
{
    return Tag("Reward_Type", sType) + Tag("Reward_Param1", sFirst) + Tag("Reward_Param2", sSecond);
}

std::string Flag(const std::string& sName, const std::string& sFlag, const std::string& sValue,
                 const std::string& sComparison)
{
    return Event(sName, "STORY_FLAG", sFlag, Tag("Event_Param2", sValue) + Tag("Event_Param3", sComparison));
}

std::string Story(const std::string& sEvents)
{
    return "<?xml version=\"1.0\"?>\n<Story>\n" + sEvents + "</Story>\n";
}

void WriteOne(Overlay& kOverlay, const std::string& sEvents)
{
    kOverlay.Write("Test_Plots.xml", Story(Tag("Active_Plot", "Test.xml")));
    kOverlay.Write("Test.xml", Story(sEvents));
}

const GalacticStory::Event& Find(const char* pcPlot, const char* pcEvent)
{
    for (unsigned int i = 0; i < GalacticStory::Plots(); ++i)
    {
        const GalacticStory::Plot& kPlot = GalacticStory::PlotAt(i);
        if (strcmp(kPlot.acName, pcPlot) == 0)
        {
            const unsigned int uEvent = GalacticStory::FindEvent(kPlot, pcEvent);
            CAPTURE(pcEvent);
            REQUIRE(uEvent != GalacticStory::kNone);
            return GalacticStory::EventAt(uEvent);
        }
    }
    CAPTURE(pcPlot);
    REQUIRE(false);
    return GalacticStory::EventAt(0);
}

bool Done(const char* pcEvent)
{
    return Find("Test.xml", pcEvent).bTriggered;
}

int FrameOf(const char* pcEvent)
{
    for (unsigned int i = 1; i <= GalacticStory::TriggeredSerial(); ++i)
    {
        const GalacticStory::Triggered* const pRow = GalacticStory::TriggeredAt(i);
        if (pRow && strcmp(pRow->acEvent, pcEvent) == 0)
        {
            return (int)pRow->uFrame;
        }
    }
    return -1;
}

std::string RowsSince(unsigned int uSerial)
{
    std::string sRows;
    for (unsigned int i = uSerial + 1; i <= GalacticStory::TriggeredSerial(); ++i)
    {
        sRows += (sRows.empty() ? "" : " ") + std::string(GalacticStory::TriggeredAt(i)->acEvent);
    }
    return sRows;
}

int FlagValue(const char* pcName)
{
    const GalacticStory::Flag* const pFlag = GalacticStory::FindFlag(pcName);
    return pFlag ? pFlag->iValue : -999;
}

void Tell(int iLevel)
{
    GalacticStory::TechChanged((int)PlayerOf("Rebel"), iLevel);
}

std::string Arrived(unsigned int& uFrom, const char* pcFaction = "")
{
    std::string sRows;
    for (; uFrom < GalacticSim::Objects(); ++uFrom)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uFrom);
        if (!pcFaction[0] || (int)PlayerOf(pcFaction) == kObject.iOwner)
        {
            sRows += (sRows.empty() ? "" : " ") + std::string(FocDatabase::Name(GalacticSim::HeldType(kObject))) + "@" +
                     GalacticSim::PlanetName(kObject.uPlanet);
        }
    }
    return sRows;
}

int LineOf(const std::string& sText)
{
    for (size_t i = 0; i < skLines.size(); ++i)
    {
        if (skLines[i].find(sText) != std::string::npos)
        {
            return (int)i;
        }
    }
    return -1;
}

std::string At(int iLevel, const std::string& sType, const std::string& sFirst, const std::string& sSecond = "",
               const std::string& sThird = "")
{
    return Event("AT_" + std::to_string(iLevel), "STORY_TECH_LEVEL", std::to_string(iLevel),
                 Reward(sType, sFirst, sSecond) + Tag("Reward_Param3", sThird));
}

std::string On(const std::string& sName, const std::string& sType, const std::vector<std::string>& kParams,
               const std::string& sRest = "")
{
    std::string sParams;
    for (size_t i = 1; i < kParams.size(); ++i)
    {
        sParams += Tag("Event_Param" + std::to_string(i + 1), kParams[i]);
    }
    return Event(sName, sType, kParams[0], sParams + sRest);
}

unsigned int Times(const std::string& sEvent)
{
    unsigned int uCount = 0;
    for (unsigned int i = 1; i <= GalacticStory::TriggeredSerial(); ++i)
    {
        const GalacticStory::Triggered* const pRow = GalacticStory::TriggeredAt(i);
        uCount += pRow && sEvent == pRow->acEvent ? 1 : 0;
    }
    return uCount;
}

int PlaceOf(const std::string& sEvent)
{
    for (unsigned int i = 1; i <= GalacticStory::TriggeredSerial(); ++i)
    {
        const GalacticStory::Triggered* const pRow = GalacticStory::TriggeredAt(i);
        if (pRow && sEvent == pRow->acEvent)
        {
            return (int)i;
        }
    }
    return 0;
}

void PlaceBase(unsigned int uPlanet, unsigned int uPlayer, const char* pcType)
{
    GalacticProduction::PlaceObject(uPlanet, (int)uPlayer, TypeOf(pcType));
    REQUIRE(GalacticSim::Planet(uPlanet).uStation == TypeOf(pcType));
}

std::string Constants(const Overlay& kOverlay, const std::vector<std::pair<std::string, std::string>>& kChanges)
{
    std::string sText = kOverlay.Retail("GameConstants.xml");
    for (const auto& kChange : kChanges)
    {
        const std::string sOpen = "<Random_Story_" + kChange.first + ">";
        const size_t uFrom = sText.find(sOpen);
        REQUIRE(uFrom != std::string::npos);
        const size_t uTo = sText.find("</Random_Story_" + kChange.first + ">", uFrom);
        REQUIRE(uTo != std::string::npos);
        sText.replace(uFrom + sOpen.size(), uTo - uFrom - sOpen.size(), kChange.second);
    }
    return sText;
}

void WriteAsker(Overlay& kOverlay)
{
    WriteOne(kOverlay, Event("ASK", "STORY_FLAG", "GO",
                             Tag("Event_Param2", "1") + Tag("Event_Param3", "EQUAL_TO") + Reward("RANDOM_STORY") +
                                 Tag("Perpetual", "Yes")));
}

void Ask()
{
    REQUIRE(GalacticStory::SetFlag("GO", 1));
    Step(1);
    REQUIRE(GalacticStory::SetFlag("GO", 0));
}

const GalacticStory::Plot* RandomPlot(const std::string& sName)
{
    for (unsigned int i = 0; i < GalacticStory::Plots(); ++i)
    {
        if (sName == GalacticStory::PlotAt(i).acName)
        {
            return &GalacticStory::PlotAt(i);
        }
    }
    return 0;
}

const GalacticStory::Event& StepOf(const GalacticStory::Plot& kPlot, const std::string& sStep)
{
    const unsigned int uEvent = GalacticStory::FindEvent(kPlot, ("RANDOM_TRIGGER_" + sStep).c_str());
    CAPTURE(sStep);
    REQUIRE(uEvent != GalacticStory::kNone);
    return GalacticStory::EventAt(uEvent);
}

unsigned int CheckShape(const std::string& sName)
{
    CAPTURE(sName);
    const GalacticStory::Plot* const pPlot = RandomPlot(sName);
    REQUIRE(pPlot);
    CHECK(pPlot->iPlayer == GalacticSim::Local());
    const unsigned int uSteps = (pPlot->uEvents - 1) / 2;
    REQUIRE(pPlot->uEvents == 2 * uSteps + 1);
    CHECK(uSteps >= 1);
    CHECK(uSteps <= 3);
    for (unsigned int i = 0; i < uSteps; ++i)
    {
        const std::string sStep = std::to_string(i);
        const GalacticStory::Event& kStep = StepOf(*pPlot, sStep);
        CHECK(kStep.uKind >= GalacticStory::kEventEnter);
        CHECK(kStep.uKind < GalacticStory::kEventsBuilt);
        CHECK(kStep.bActive == (i == 0));
        CHECK(kStep.uLines == (i ? 1u : 0u));
        CHECK(kStep.kDependants.uCount == 2);
        CHECK(kStep.iChapter == (int)i);
        CHECK_FALSE(kStep.bPopup);
        CHECK(kStep.uReward == GalacticStory::kNone);
        CHECK(std::string(GalacticStory::Text(kStep.uVoice)).substr(0, 3) == "RC0");
        const std::string sTag = GalacticStory::Text(kStep.uTag);
        CHECK(sTag == sName + "RANDOM_TRIGGER_" + sStep);
        const GalacticStory::Event& kAfter = StepOf(*pPlot, sStep + "a");
        CHECK(kAfter.uKind == GalacticStory::kEventTrigger);
        CHECK(kAfter.uReward == GalacticStory::kRewardRemoveGoal);
        CHECK(sTag == GalacticStory::Token(kAfter.akRewards[0], 0));
        CHECK_FALSE(kAfter.bActive);
        const std::string sFirst = GalacticStory::Token(kStep.akParams[0], 0);
        const std::string sSecond = GalacticStory::Token(kStep.akParams[1], 0);
        if (kStep.uKind == GalacticStory::kEventConstructLevel)
        {
            CHECK(GalacticSim::Planet(PlanetOf(sFirst.c_str())).iOwner == GalacticSim::Local());
            CHECK(std::stoi(sSecond) >= 1);
            CHECK(std::stoi(sSecond) <= 5);
        }
        else if (kStep.uKind == GalacticStory::kEventAccumulate)
        {
            const int iWanted = std::stoi(sFirst) - (int)Credits((unsigned int)GalacticSim::Local());
            CHECK(iWanted % 1000 == 0);
            CHECK(iWanted >= 10000);
            CHECK(iWanted <= 30000);
        }
        else if (kStep.uKind == GalacticStory::kEventDestroy)
        {
            CHECK(sFirst == "Tartan_Patrol_Cruiser");
            CHECK(std::stoi(sSecond) >= 1);
            CHECK(std::stoi(sSecond) <= 3);
            CHECK(kStep.akParams[2].uCount == 0);
        }
        else if (kStep.uKind == GalacticStory::kEventDestroyBase)
        {
            CHECK(sFirst.empty());
            CHECK((sSecond == "GROUND" || sSecond == "SPACE"));
        }
        else if (kStep.uKind == GalacticStory::kEventEnter || kStep.uKind == GalacticStory::kEventLandOn ||
                 kStep.uKind == GalacticStory::kEventConquer)
        {
            const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(PlanetOf(sFirst.c_str()));
            CHECK_FALSE(kPlanet.bBackground);
            CHECK(kPlanet.iOwner != GalacticSim::Local());
        }
        else if (kStep.uKind == GalacticStory::kEventConstruct)
        {
            CHECK(sFirst == "Corellian_Corvette");
        }
    }
    const GalacticStory::Event& kLast = StepOf(*pPlot, std::to_string(uSteps));
    CHECK(kLast.uKind == GalacticStory::kEventTrigger);
    CHECK(kLast.iChapter == (int)uSteps);
    CHECK_FALSE(kLast.bActive);
    CHECK(std::string(GalacticStory::Text(kLast.uVoice)).empty());
    const std::string sReward = GalacticStory::Token(kLast.akRewards[0], 0);
    if (kLast.uReward == GalacticStory::kRewardCredits)
    {
        CHECK(kLast.fCredits == 10000.0f * (float)uSteps);
    }
    else
    {
        CHECK((kLast.uReward == GalacticStory::kRewardBuildable || kLast.uReward == GalacticStory::kRewardUniqueUnit));
        CHECK(sReward == "Calamari_Cruiser");
    }
    return kLast.uReward;
}

void StepToRecord(unsigned int uRecords)
{
    unsigned int uFrames = 0;
    while (GalacticConflicts::Records() < uRecords && uFrames < 3000)
    {
        Step();
        ++uFrames;
    }
    REQUIRE(GalacticConflicts::Records() == uRecords);
}
}

TEST_CASE_NAMED(FGalacticStoryWalk, "Unit::GalacticStory::table walk matches the original order", "[EngineFilter]")
{
    CHECK(GalacticStory::NameKey("123456789") == 0xCBF43926u);
    std::vector<unsigned int> kKeys;
    for (int i = 0; i < 70; ++i)
    {
        kKeys.push_back(GalacticStory::NameKey(((i < 10 ? "EVENT_0" : "EVENT_") + std::to_string(i)).c_str()));
    }
    const auto fnWalk = [&]() {
        std::vector<unsigned int> kOrder(kKeys.size());
        kOrder.resize(GalacticStory::WalkOrder(kKeys.data(), (unsigned int)kKeys.size(), kOrder.data()));
        return kOrder;
    };
    const std::vector<unsigned int> kSeventy = {
        0,  5,  9,  21, 7,  24, 6,  1,  63, 8,  60, 2,  50, 66, 3,  4,  23, 28, 10, 14, 44, 11, 13, 12,
        32, 15, 16, 26, 17, 18, 61, 19, 20, 53, 22, 25, 27, 55, 29, 30, 46, 31, 33, 34, 35, 39, 36, 37,
        38, 59, 49, 40, 41, 62, 42, 43, 45, 47, 48, 51, 52, 54, 56, 57, 58, 64, 65, 67, 68, 69};
    CHECK(fnWalk() == kSeventy);
    kKeys.resize(8);
    CHECK(fnWalk() == std::vector<unsigned int>({0, 5, 7, 6, 1, 2, 3, 4}));
    kKeys.clear();
    for (const char* pcName : {"ALPHA", "BRAVO", "CHARLIE", "DELTA", "ECHO", "FOXTROT", "GOLF", "HOTEL", "INDIA",
                               "JULIET", "BRAVO", "KILO"})
    {
        kKeys.push_back(GalacticStory::NameKey(pcName));
    }
    CHECK(fnWalk() == std::vector<unsigned int>({0, 1, 2, 4, 3, 5, 6, 7, 8, 9, 11}));
}

TEST_CASE_NAMED(FGalacticStoryStock, "Unit::GalacticStory::stock gateways plots load in walk order", "[EngineFilter]")
{
    StoryLog kLog;
    Conquest kConquest(kpcGateways, true);
    kConquest.Begin();
    REQUIRE(GalacticStory::Plots() == 3);
    CHECK(std::string(GalacticStory::PlotAt(0).acName) == "Story_Underworld_AI_Heroes.xml");
    CHECK(std::string(GalacticStory::PlotAt(1).acName) == "Story_Sandbox_27_Rebel.XML");
    CHECK(std::string(GalacticStory::PlotAt(2).acName) == "Story_Empire_AI_Heroes_EXP.xml");
    CHECK(GalacticStory::PlotAt(0).iPlayer == (int)PlayerOf("Underworld"));
    CHECK(GalacticStory::PlotAt(1).iPlayer == (int)PlayerOf("Rebel"));
    CHECK(GalacticStory::PlotAt(2).iPlayer == (int)PlayerOf("Empire"));
    CHECK(Logged("galactic story Story_") == 3);
    CHECK(Logged("galactic story tables: plots 3/64") == 1);
    CHECK(Logged("galactic story") == 4);
    CHECK(Logged("story plot") == 0);
}

TEST_CASE_NAMED(FGalacticStoryElapsed, "Unit::GalacticStory::elapsed events record first and count after", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, Event("ZERO", "STORY_ELAPSED", "0") + Event("ONE", "STORY_ELAPSED", "1") +
                           Event("BEHIND", "STORY_ELAPSED", "1", Tag("Prereq", "ZERO")));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    CHECK(GalacticStory::TriggeredSerial() == 0);
    Step(39);
    CHECK(FrameOf("ZERO") == 1);
    CHECK(FrameOf("ONE") == 30);
    CHECK(FrameOf("BEHIND") == 31);
}

TEST_CASE_NAMED(FGalacticStoryPaused, "Unit::GalacticStory::paused plots still run with the clock stopped", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, Event("WAIT", "STORY_ELAPSED", "1") +
                           Event("TECH", "STORY_TECH_LEVEL", "4", Reward("SET_FLAG", "Paused", "3")) +
                           Flag("HEARD", "PAUSED", "2", ""));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(10);
    REQUIRE(GalacticClock::SetUserPause(true));
    Tell(4);
    CHECK(Done("TECH"));
    CHECK_FALSE(Done("HEARD"));
    Step(100);
    CHECK(Done("HEARD"));
    CHECK_FALSE(Done("WAIT"));
    GalacticClock::SetUserPause(false);
    Step(40);
    CHECK(FrameOf("WAIT") == 31);
}

TEST_CASE_NAMED(FGalacticStoryFlags, "Unit::GalacticStory::flag comparisons follow the notes", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay,
             Flag("ABSENT_2", "Count", "2", "") + Flag("ABSENT_3", "Count", "3", "") +
                 Flag("UNKNOWN_2", "Count", "2", "Less_Than") + Flag("UNKNOWN_4", "Count", "4", "Less_Than") +
                 Flag("GREATER_2", "Count", "2", "GREATER_THAN") + Flag("GREATER_3", "Count", "3", "GREATER_THAN") +
                 Flag("LESS_4", "Count", "4", "LESS_THAN") + Flag("LESS_3", "Count", "3", "LESS_THAN") +
                 Flag("EQUAL_3", "Count", "3", "EQUAL_TO") + Flag("EQUAL_2", "Count", "2", "EQUAL_TO") +
                 Flag("FROM_3", "Count", "3", "GREATER_THAN_EQUAL_TO") +
                 Flag("FROM_4", "Count", "4", "GREATER_THAN_EQUAL_TO") +
                 Flag("UPTO_3", "Count", "3", "LESS_THAN_EQUAL_TO") +
                 Flag("UPTO_2", "Count", "2", "LESS_THAN_EQUAL_TO") + Flag("OTHER_2", "Count", "2", "NOT_EQUAL_TO") +
                 Flag("OTHER_3", "Count", "3", "NOT_EQUAL_TO") + Flag("UNDEFINED", "Nothing", "-5", ""));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    CHECK(GalacticStory::TriggeredSerial() == 0);
    REQUIRE(GalacticStory::SetFlag("count", 3));
    Step(1);
    for (const char* pcName : {"ABSENT_2", "UNKNOWN_2", "GREATER_2", "LESS_4", "EQUAL_3", "FROM_3", "UPTO_3"})
    {
        CAPTURE(pcName);
        CHECK(Done(pcName));
    }
    for (const char* pcName : {"ABSENT_3", "UNKNOWN_4", "GREATER_3", "LESS_3", "EQUAL_2", "FROM_4", "UPTO_2", "OTHER_2",
                               "OTHER_3", "UNDEFINED"})
    {
        CAPTURE(pcName);
        CHECK_FALSE(Done(pcName));
    }
}

TEST_CASE_NAMED(FGalacticStoryGraph, "Unit::GalacticStory::graph rewards drive other events", "[EngineFilter]")
{
    Overlay kOverlay;
    const std::string sStart = Event("S0", "STORY_ELAPSED", "0");
    const auto fnTech = [](const std::string& sName, const std::string& sLevel, const std::string& sRest) {
        return Event(sName, "STORY_TECH_LEVEL", sLevel, sRest);
    };
    kOverlay.Write("Bare_Plots.xml", Story(Tag("Active_Plot", "Bare.xml")));
    kOverlay.Write("Bare.xml",
                   Story(sStart + After("SET_BARE", "S0", Reward("SET_FLAG", "Bare")) +
                         After("SET_TWO", "S0", Reward("SET_FLAG", "Two", "2x")) +
                         After("INC_BARE", "SET_TWO", Reward("INCREMENT_FLAG", "Two")) +
                         After("OFF_BARE", "S0", Reward("DISABLE_STORY_EVENT", "KEEP")) +
                         After("BRANCH_BARE", "S0", Reward("DISABLE_BRANCH", "BR")) +
                         fnTech("KEEP", "4", Tag("Branch", "BR")) +
                         fnTech("ADD", "4", Reward("INCREMENT_FLAG", "Two", "5")) +
                         fnTech("FULL", "5", Reward("INCREMENT_FLAG", "Two", "2147483647"))));
    kOverlay.Write("Shout_Plots.xml", Story(Tag("Active_Plot", "Caller.xml") + Tag("Active_Plot", "Act1.xml")));
    kOverlay.Write("Quiet_Plots.xml", Story(Tag("Suspended_Plot", "Act2.xml")));
    kOverlay.Write("Caller.xml", Story(fnTech("SHOUT", "4", Reward("TRIGGER_EVENT", "shared"))));
    const std::string sShared = After("SHARED", "NEVER") + fnTech("NEVER", "9", "");
    kOverlay.Write("Act1.xml", Story(sShared));
    kOverlay.Write("Act2.xml", Story(sShared));
    kOverlay.Write("Reset_Plots.xml", Story(Tag("Active_Plot", "Test.xml")));
    std::string sNested;
    for (int i = 1; i <= 5; ++i)
    {
        sNested += After("E" + std::to_string(i), i == 1 ? "NEST" : "NEVER",
                         Tag("Branch", "B" + std::to_string(i)) +
                             Reward("RESET_BRANCH", "B" + std::to_string(i + 1), "E" + std::to_string(i + 1)));
    }
    kOverlay.Write(
        "Test.xml",
        Story(sStart + After("ONE", "S0") + After("TWO", "S0") +
              fnTech("AGAIN", "4", Tag("Reward_Type", "RESET_EVENT") + Tag("Reward_Param_List", "ONE, two")) +
              After("ORPHAN", "NOSUCH", Tag("Branch", "LOST")) + fnTech("CHECK", "5", Reward("RESET_BRANCH", "LOST")) +
              fnTech("OFF", "4", Reward("DISABLE_BRANCH", "Side", "1")) + fnTech("EXACT", "5", Tag("Branch", "Side")) +
              fnTech("MIXED", "5", Tag("Branch", "SIDE")) +
              fnTech("STOP", "4", Reward("DISABLE_STORY_EVENT", "HALTED", "1")) + fnTech("HALTED", "5", "") +
              fnTech("NEST", "6", "") + fnTech("NEVER", "9", "") + sNested));
    kOverlay.Write("Branch_Plots.xml", Story(Tag("Active_Plot", "Branch.xml")));
    kOverlay.Write("Branch.xml",
                   Story(sStart + After("B1", "S0", Tag("Branch", "BR")) + After("B2", "B1", Tag("Branch", "BR")) +
                         After("B3", "S0", Tag("Branch", "br")) + fnTech("RESET", "4", Reward("RESET_BRANCH", "BR"))));
    kOverlay.Write("Every_Plots.xml", Story(Tag("Active_Plot", "Every.xml")));
    kOverlay.Write("Every.xml", Story(fnTech("SRC", "4", Tag("Perpetual", "Yes")) +
                                      After("EVERY", "SRC", Tag("Perpetual", "Yes")) + After("ONCE", "SRC")));
    const std::string sTag = Tag("Story_Tag", "Intro_Tag");
    kOverlay.Write("Goal_Plots.xml", Story(Tag("Active_Plot", "Goals.xml")));
    kOverlay.Write("Goals.xml",
                   Story(Event("FIRST", "STORY_ELAPSED", "0", Tag("Story_Dialog", "Dialog_A") + sTag) +
                         After("SECOND", "FIRST", Tag("Story_Dialog", "Dialog_B") + sTag) +
                         fnTech("WRONG", "4", Reward("REMOVE_STORY_GOAL", "intro_tag")) +
                         fnTech("RIGHT", "5", Reward("REMOVE_STORY_GOAL", "Intro_Tag")) +
                         fnTech("PLAIN", "6", Tag("Story_Dialog", "Dialog_C") + Tag("Story_Chapter", "3"))));
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Bare_Plots.xml");
        kConquest.Begin();
        Step(2);
        CHECK_FALSE(GalacticStory::FindFlag("BARE"));
        CHECK(FlagValue("TWO") == 2);
        Tell(4);
        CHECK(Find("Bare.xml", "KEEP").bTriggered);
        CHECK(FlagValue("TWO") == 7);
        Tell(5);
        CHECK(FlagValue("TWO") == 2147483647);
    }
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Shout_Plots.xml");
        kConquest.Story("Empire", "Quiet_Plots.xml");
        kConquest.Begin();
        Step(2);
        REQUIRE(GalacticStory::TriggeredSerial() == 0);
        Tell(4);
        REQUIRE(RowsSince(0) == "SHOUT SHARED SHARED");
        CHECK(std::string(GalacticStory::TriggeredAt(2)->acPlot) == "Act1.xml");
        CHECK(std::string(GalacticStory::TriggeredAt(3)->acPlot) == "Act2.xml");
    }
    {
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Reset_Plots.xml");
        kConquest.Begin();
        Step(2);
        CHECK(Done("ONE"));
        CHECK(Done("TWO"));
        CHECK_FALSE(Done("ORPHAN"));
        Tell(4);
        CHECK_FALSE(Done("ONE"));
        CHECK_FALSE(Done("TWO"));
        CHECK_FALSE(Find("Test.xml", "ONE").bActive);
        Tell(5);
        CHECK(Done("ORPHAN"));
        CHECK(Done("MIXED"));
        CHECK_FALSE(Done("EXACT"));
        CHECK_FALSE(Done("HALTED"));
        const unsigned int uSerial = GalacticStory::TriggeredSerial();
        Tell(6);
        CHECK(RowsSince(uSerial) == "NEST E1 E2 E3 E4");
        CHECK(Logged("nested too deeply") == 1);
    }
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Branch_Plots.xml");
        kConquest.Begin();
        Step(2);
        const unsigned int uSerial = GalacticStory::TriggeredSerial();
        Tell(4);
        CHECK(RowsSince(uSerial) == "RESET B1 B2");
        CHECK(Find("Branch.xml", "B3").bTriggered);
    }
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Every_Plots.xml");
        kConquest.Begin();
        Step(2);
        Tell(4);
        Tell(5);
        CHECK(RowsSince(0) == "SRC ONCE EVERY SRC EVERY");
    }
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Goal_Plots.xml");
        kConquest.Begin();
        Step(2);
        REQUIRE(GalacticStory::Goals() == 2);
        CHECK(std::string(GalacticStory::GoalAt(0).acDialog) == "Dialog_B");
        CHECK(std::string(GalacticStory::GoalAt(1).acDialog) == "Dialog_A");
        CHECK_FALSE(GalacticStory::GoalAt(0).bRemoveAfterRead);
        Tell(4);
        CHECK(GalacticStory::Goals() == 2);
        Tell(5);
        REQUIRE(GalacticStory::Goals() == 1);
        CHECK(std::string(GalacticStory::GoalAt(0).acDialog) == "Dialog_A");
        Tell(6);
        REQUIRE(GalacticStory::Goals() == 2);
        CHECK(std::string(GalacticStory::GoalAt(0).acTag) == "Dialog_C_3");
        CHECK(GalacticStory::GoalAt(0).bRemoveAfterRead);
    }
}

TEST_CASE_NAMED(FGalacticStoryDependants, "Unit::GalacticStory::dependants see the reward of their prerequisite", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, Event("SETS", "STORY_ELAPSED", "0", Reward("SET_FLAG", "Ready", "1")) +
                           Event("READS", "STORY_FLAG", "Ready", Tag("Prereq", "SETS")) +
                           Event("CALLS", "STORY_TECH_LEVEL", "4", Reward("TRIGGER_EVENT", "CALLED")) +
                           After("CALLED", "NEVER") + Event("NEVER", "STORY_TECH_LEVEL", "9") +
                           After("FOLLOWS", "CALLS"));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(2);
    CHECK(FrameOf("SETS") == 1);
    CHECK(FrameOf("READS") == 1);
    const unsigned int uSerial = GalacticStory::TriggeredSerial();
    Tell(4);
    CHECK(RowsSince(uSerial) == "CALLS CALLED FOLLOWS");
}

TEST_CASE_NAMED(FGalacticStoryTech, "Unit::GalacticStory::starting tech is told before elapsed events", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, Event("LATER", "STORY_ELAPSED", "0") + Event("START", "STORY_TECH_LEVEL", "1") +
                           Event("NEXT", "STORY_TECH_LEVEL", "-1") + Event("HIGH", "STORY_TECH_LEVEL", "3"));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const int iRebel = (int)PlayerOf("Rebel");
    REQUIRE(GalacticSim::Player((unsigned int)iRebel).iTech == 1);
    Step(1);
    CHECK(RowsSince(0) == "START");
    Step(1);
    CHECK(RowsSince(0) == "START LATER");
    Tell(1);
    CHECK_FALSE(Done("NEXT"));
    GalacticTech::SetTech(iRebel, 2, true, true, "test");
    CHECK(RowsSince(0) == "START LATER NEXT");
}

TEST_CASE_NAMED(FGalacticStoryHostile, "Unit::GalacticStory::hostile plots are refused and the conquest starts", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Test_Plots.xml",
                   Story(Tag("Active_Plot", "..\\Evil.xml") + Tag("Active_Plot", "C:Evil.xml") +
                         Tag("Active_Plot", "\\Evil.xml") + Tag("Active_Plot", "Missing.xml") +
                         Tag("Active_Plot", "Broken.xml") + Tag("Active_Plot", "Huge.xml") +
                         Tag("Active_Plot", "Many.xml") + Tag("Active_Plot", "Flags.xml") + Tag("Unknown_Key", "x") +
                         Tag("Lua_Script", "Story_Test") + Tag("Active_Plot", "Test.xml")));
    kOverlay.Write("Broken.xml", "this is not <<< xml");
    kOverlay.Write("Huge.xml", Story(std::string(GalacticStory::kMaxFileSize, ' ')));
    std::string sMany;
    for (int i = 0; i < 513; ++i)
    {
        sMany += Event("M" + std::to_string(i), "STORY_TRIGGER", "", Tag("Prereq", "M0"));
    }
    kOverlay.Write("Many.xml", Story(sMany));
    std::string sFlags;
    for (int i = 0; i < 257; ++i)
    {
        sFlags += Event("F" + std::to_string(i), "STORY_ELAPSED", "0", Reward("SET_FLAG", "F" + std::to_string(i), "1"));
    }
    kOverlay.Write("Flags.xml", Story(sFlags));
    kOverlay.Write("Test.xml",
                   Story(Event("SELF", "STORY_ELAPSED", "0", Reward("TRIGGER_EVENT", "SELF")) +
                         Event(std::string(128, 'N'), "STORY_ELAPSED", "0") + Event("NAN_TIME", "STORY_ELAPSED", "NaN") +
                         Event("INF_TIME", "STORY_ELAPSED", "inf") + Event("MINUS_TIME", "STORY_ELAPSED", "-1") +
                         Event("LONG_TIME", "STORY_ELAPSED", "1e8") +
                         Event("BIG_LEVEL", "STORY_TECH_LEVEL", "99999999999") + Event("NO_TYPE", "STORY_NOTHING", "") +
                         Event("PATHS", "STORY_ELAPSED", "0", Tag("Story_Dialog", "..\\Evil")) +
                         Event(std::string(127, 'G'), "STORY_ELAPSED", "1")));
    kOverlay.Write("Fan_Plots.xml", Story(Tag("Active_Plot", "Fan_A.xml") + Tag("Active_Plot", "Fan_B.xml")));
    const std::string sFan = Story(Event("FAN", "STORY_ELAPSED", "0", Reward("TRIGGER_EVENT", "FAN")));
    kOverlay.Write("Fan_A.xml", sFan);
    kOverlay.Write("Fan_B.xml", sFan);
    {
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Missing_Plots.xml");
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        CHECK(Logged("Missing_Plots.xml: the file is missing") == 1);
        CHECK(Logged("file name '..\\Evil.xml' refused") == 1);
        CHECK(Logged("file name 'C:Evil.xml' refused") == 1);
        CHECK(Logged("file name '\\Evil.xml' refused") == 1);
        CHECK(Logged("Missing.xml: the file is missing") == 1);
        CHECK(Logged("xml: Broken.xml refused") == 1);
        CHECK(Logged("Huge.xml: the file is larger than") == 1);
        CHECK(Logged("Many.xml: the event table is full") == 1);
        CHECK(Logged("unexpected key 'Unknown_Key'") == 1);
        CHECK(std::string(GalacticStory::PlotNamed("Test.xml")->acScript) == "Story_Test");
        CHECK(Logged("its name is longer than 127 characters") == 1);
        CHECK(Logged("event NAN_TIME refused") == 1);
        CHECK(Logged("event INF_TIME refused") == 1);
        CHECK(Logged("event MINUS_TIME refused") == 1);
        CHECK(Logged("event LONG_TIME refused") == 1);
        CHECK(Logged("event BIG_LEVEL refused") == 1);
        CHECK(Logged("event NO_TYPE refused") == 1);
        CHECK(Logged("dialog name '..\\Evil' refused") == 1);
        REQUIRE(GalacticStory::Plots() == 3);
        unsigned int uMany = 0;
        while (std::string(GalacticStory::PlotAt(uMany).acName) != "Many.xml")
        {
            ++uMany;
            REQUIRE(uMany < GalacticStory::Plots());
        }
        CHECK(GalacticStory::PlotAt(uMany).uEvents == GalacticStory::kMaxPlotEvents);
        Step(60);
        CHECK(GalacticClock::ModeFrame() == 60);
        CHECK(Logged("Test.xml SELF by") == 12);
        CHECK(Logged("SELF by reward, time 128") == 1);
        CHECK(Logged("event SELF refused, the trigger chain is deeper than 128") == 1);
        CHECK(GalacticStory::Flags() == GalacticStory::kMaxFlags);
        CHECK(Logged("refused, 256 of 256 flags") == 1);
        CHECK(Done(std::string(127, 'G').c_str()));
        CHECK(GalacticStory::Goals() == 0);
    }
    {
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Fan_Plots.xml");
        kConquest.Begin();
        Step(60);
        CHECK(GalacticClock::ModeFrame() == 60);
        CHECK(GalacticStory::TriggeredSerial() == GalacticStory::kMaxTriggers);
        CHECK(Logged("more than 8192 triggers in one frame") == 1);
    }
}

TEST_CASE_NAMED(FGalacticStorySwitch, "Unit::GalacticStory::a sub-plot switched on starts its elapsed events", "[EngineFilter]")
{
    Overlay kOverlay;
    kOverlay.Write("Test_Plots.xml", Story(Tag("Active_Plot", "Caller.xml") + Tag("Suspended_Plot", "Act2.xml")));
    kOverlay.Write("Caller.xml", Story(Event("FORCES", "STORY_ELAPSED", "0", Reward("TRIGGER_EVENT", "P")) +
                                       Event("OPENS", "STORY_ELAPSED", "1", Reward("STORY_ELEMENT", "Act2"))));
    kOverlay.Write("Act2.xml", Story(Event("NEVER", "STORY_TECH_LEVEL", "9") + After("P", "NEVER") +
                                     Event("E", "STORY_ELAPSED", "2", Tag("Prereq", "P")) +
                                     Event("F", "STORY_ELAPSED", "0") + Event("G", "STORY_ELAPSED", "1")));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    REQUIRE(GalacticStory::Plots() == 2);
    REQUIRE(std::string(GalacticStory::PlotAt(0).acName) == "Caller.xml");
    Step(100);
    CHECK(FrameOf("P") == 1);
    CHECK(FrameOf("OPENS") == 30);
    CHECK(FrameOf("F") == 31);
    CHECK(FrameOf("G") == 60);
    CHECK(FrameOf("E") == 61);
}

TEST_CASE_NAMED(FGalacticStoryArrivals, "Unit::GalacticStory::gateways heroes arrive in the listed order", "[EngineFilter]")
{
    StoryLog kLog;
    Conquest kConquest(kpcGateways, true);
    kConquest.Begin();
    unsigned int uFrom = GalacticSim::Objects();
    Step(1);
    CHECK(Arrived(uFrom) == "Sundered_Heart@Hoth Han_Solo_Team@Hoth General_Veers_Team@Coruscant "
                            "Boba_Fett_Team@Coruscant");
    Step(1);
    CHECK(Arrived(uFrom) ==
          "Tyber_Zann_Team@Dathomir Bossk_Team@Dathomir Urai_Fen_Team@Dathomir IG88_Team@Dathomir Silri_Team@Dathomir "
          "Mon_Mothma_Team@Hoth Droids_Team@Hoth Grand_Moff_Tarkin_Team@Coruscant Emperor_Palpatine_Team@Coruscant");
    const int iRebel = (int)PlayerOf("Rebel");
    CHECK(GalacticProduction::Unlocked(iRebel, TypeOf("Rebel_X-Wing_Squadron")));
    CHECK(GalacticProduction::Locked(iRebel, TypeOf("Z95_Headhunter_Rebel_Squadron")));
    CHECK(GalacticProduction::Unlocked((int)PlayerOf("Empire"), TypeOf("E_Ground_Research_Facility")));
    const int iWings = LineOf("unlock Rebel_X-Wing_Squadron lock Z95_Headhunter_Rebel_Squadron");
    const int iResearch = LineOf("unlock E_Ground_Research_Facility lock -");
    REQUIRE(iWings >= 0);
    REQUIRE(iResearch >= 0);
    CHECK(iWings < LineOf("SPAWN_MON_MOTHMA Mon_Mothma_Team x1 at Hoth"));
    CHECK(iResearch < LineOf("EMPIRE_AI_HEROES_01 Grand_Moff_Tarkin_Team x1 at Coruscant"));
    CHECK(GalacticSim::Player((unsigned int)iRebel).iTech == 1);
}

TEST_CASE_NAMED(FGalacticStoryFallback, "Unit::GalacticStory::a missing anchor falls back to the first owned planet", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways, true);
    kConquest.Begin();
    unsigned int uFrom = GalacticSim::Objects();
    Step(2);
    CHECK(Arrived(uFrom, "Underworld") == "Tyber_Zann_Team@Dathomir Bossk_Team@Dathomir Urai_Fen_Team@Dathomir "
                                          "IG88_Team@Dathomir Silri_Team@Dathomir");
}

TEST_CASE_NAMED(FGalacticStoryNearest, "Unit::GalacticStory::an anchor held by an enemy sends the heroes to the nearest own planet", "[EngineFilter]")
{
    Conquest kConquest("Sandbox_Rim_Worlds_Rebel", true);
    kConquest.Begin();
    REQUIRE(GalacticSim::Planet(PlanetOf("Hoth")).iOwner == (int)PlayerOf("Empire"));
    const unsigned int uStart = GalacticSim::Objects();
    Step(2);
    unsigned int uHeroes = 0;
    for (unsigned int i = uStart; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticSim::ObjectAt(i).iOwner == (int)PlayerOf("Rebel"))
        {
            ++uHeroes;
            CHECK(std::string(GalacticSim::PlanetName(GalacticSim::ObjectAt(i).uPlanet)) == "Shola");
        }
    }
    CHECK(uHeroes == 4);
}

TEST_CASE_NAMED(FGalacticStoryTechUnits, "Unit::GalacticStory::one tech level brings exactly its own units", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways, true);
    kConquest.Begin();
    Step(2);
    unsigned int uFrom = GalacticSim::Objects();
    GalacticTech::SetTech((int)PlayerOf("Rebel"), 2, true, true, "test");
    const std::string sArrived = Arrived(uFrom);
    CAPTURE(sArrived);
    CHECK(sArrived == "Obi_Wan_Team@Hoth Rogue_Squadron_Space@Hoth");
}

TEST_CASE_NAMED(FGalacticStoryCounts, "Unit::GalacticStory::reward counts are bounded", "[EngineFilter]")
{
    Overlay kOverlay;
    const char* const pcType = "Corellian_Corvette";
    WriteOne(kOverlay, At(10, "UNIQUE_UNIT", pcType, "Hoth") + At(11, "SPAWN_HERO", pcType, "Hoth", "1025") +
                           At(12, "SPAWN_HERO", pcType, "Hoth", "99999999999") +
                           At(13, "SPAWN_HERO", pcType, "Hoth", "many") + At(14, "SPAWN_HERO", pcType, "Hoth", "0") +
                           At(15, "SPAWN_HERO", pcType, "Hoth", "-1") + At(16, "SPAWN_HERO", pcType, "Hoth", "1024") +
                           At(17, "SPAWN_HERO", pcType, "Hoth", "4") + At(18, "SPAWN_HERO", pcType, "Hoth", "3") +
                           At(19, "SPAWN_HERO", "No_Such_Unit", "Hoth") + At(20, "SPAWN_HERO", pcType, ""));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    const auto fnPlaced = [](int iLevel) {
        const unsigned int uBefore = GalacticSim::Objects();
        Tell(iLevel);
        return GalacticSim::Objects() - uBefore;
    };
    CHECK(fnPlaced(10) == 1);
    CHECK(Logged("galactic relink") == 1);
    CHECK(fnPlaced(11) == 0);
    CHECK(fnPlaced(12) == 0);
    CHECK(Logged("is refused, too many units") == 2);
    CHECK(Logged("galactic relink") == 1);
    CHECK(fnPlaced(13) == 0);
    CHECK(fnPlaced(14) == 0);
    CHECK(fnPlaced(15) == 0);
    CHECK(Logged("Corellian_Corvette x0 at Hoth") == 3);
    CHECK(Logged("galactic relink") == 4);
    CHECK(fnPlaced(16) == 1024);
    while (GalacticSim::Objects() < GalacticSim::kMaxObjects - 3)
    {
        REQUIRE(GalacticSim::AddObject(TypeOf("Rebel_Infantry_Squad"), FocDatabase::kNone, (int)PlayerOf("Rebel"),
                                       PlanetOf("Hoth"), FocCampaign::kForceGarrison) >= 0);
    }
    CHECK(fnPlaced(17) == 0);
    CHECK(Logged("is refused, too many units") == 3);
    CHECK(fnPlaced(18) == 3);
    CHECK(fnPlaced(19) == 0);
    CHECK(Logged("finds no unit type No_Such_Unit") == 1);
    CHECK(fnPlaced(20) == 0);
    CHECK(Logged("names no planet") == 1);
}

TEST_CASE_NAMED(FGalacticStoryContested, "Unit::GalacticStory::a spawn into a contested orbit starts the battle", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, At(10, "SPAWN_HERO", "Corellian_Corvette", "Polus", "0") +
                           At(11, "SPAWN_HERO", "Sundered_Heart", "Polus", "2"));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    const unsigned int uPolus = PlanetOf("Polus");
    const int iRebel = (int)PlayerOf("Rebel");
    const int iEmpire = (int)PlayerOf("Empire");
    const auto fnAdmitted = [&]() {
        unsigned int uCount = 0;
        for (unsigned int i = 0; i < GalacticConflicts::Count(); ++i)
        {
            const GalacticConflicts::Conflict& kConflict = GalacticConflicts::At(i);
            if (kConflict.bLive && kConflict.uPlanet == uPolus)
            {
                ++uCount;
                CHECK(kConflict.uLayer == GalacticConflicts::kSpace);
                CHECK(kConflict.iAttacker == iRebel);
                CHECK(kConflict.iDefender == iEmpire);
            }
        }
        return uCount;
    };
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        if (GalacticSim::Planet(i).iOwner == iRebel)
        {
            GalacticSim::EditPlanet(i).iControlPlayer = iEmpire;
        }
    }
    GalacticSim::EditPlanet(uPolus).iOwner = iRebel;
    GalacticSim::EditPlanet(uPolus).iControlPlayer = iRebel;
    unsigned int auOrbit[8];
    REQUIRE(GalacticFleets::OrbitOrder(uPolus, auOrbit, 8) == 1);
    const unsigned int uEnemy = auOrbit[0];
    REQUIRE(GalacticFleets::At(uEnemy).iOwner == iEmpire);
    const int iShip = GalacticSim::AddObject(TypeOf("Corellian_Corvette"), FocDatabase::kNone, iRebel, uPolus,
                                             FocCampaign::kForceFleet);
    REQUIRE(iShip >= 0);
    const int iOwn = GalacticFleets::Created((unsigned int)iShip);
    REQUIRE(iOwn >= 0);
    REQUIRE(fnAdmitted() == 0);
    Tell(10);
    CHECK(fnAdmitted() == 1);
    REQUIRE(GalacticFleets::OrbitOrder(uPolus, auOrbit, 8) == 2);
    CHECK(auOrbit[0] == (unsigned int)iOwn);
    CHECK(auOrbit[1] == uEnemy);
    unsigned int uFrom = GalacticSim::Objects();
    GalacticFleets::LinkOrbit((unsigned int)iOwn, uPolus, 0);
    Tell(11);
    CHECK(Arrived(uFrom) == "Sundered_Heart@Polus Sundered_Heart@Polus");
    CHECK(fnAdmitted() == 1);
    const unsigned int uBattles = GalacticConflicts::Records();
    Step(3);
    CHECK(GalacticConflicts::Records() == uBattles + 1);
}

TEST_CASE_NAMED(FGalacticStoryUnify, "Unit::GalacticStory::unit rewards leave separate fleets in the slots of the notes", "[EngineFilter]")
{
    Overlay kOverlay;
    const char* const pcType = "Corellian_Corvette";
    WriteOne(kOverlay, At(10, "UNIQUE_UNIT", pcType, "Hoth") + At(11, "UNIQUE_UNIT", pcType, "Hoth") +
                           At(12, "UNIQUE_UNIT", pcType, "Hoth", "2"));
    kOverlay.Write("Other_Plots.xml", Story(Tag("Active_Plot", "Other.xml")));
    kOverlay.Write("Other.xml", Story(At(10, "UNIQUE_UNIT", "Tartan_Patrol_Cruiser", "Coruscant", "3")));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Story("Empire", "Other_Plots.xml");
    kConquest.Begin();
    Step(1);
    const int iRebel = (int)PlayerOf("Rebel");
    const int iEmpire = (int)PlayerOf("Empire");
    REQUIRE(GalacticSim::Player((unsigned int)iRebel).bHuman);
    REQUIRE_FALSE(GalacticSim::Player((unsigned int)iEmpire).bHuman);
    const auto fnSlots = [](int iOwner, const char* pcPlanet, unsigned int& uOwned) {
        unsigned int auOrbit[64];
        unsigned int auSlots[GalacticFleets::kSlots] = {};
        uOwned = 0;
        const unsigned int uFleets = GalacticFleets::OrbitOrder(PlanetOf(pcPlanet), auOrbit, 64);
        for (unsigned int i = 0; i < uFleets; ++i)
        {
            const GalacticFleets::Fleet& kFleet = GalacticFleets::At(auOrbit[i]);
            auSlots[kFleet.uSlot] += kFleet.iOwner == iOwner ? 1 : 0;
            uOwned += kFleet.iOwner == iOwner ? 1 : 0;
        }
        return std::to_string(auSlots[0]) + "/" + std::to_string(auSlots[1]) + "/" + std::to_string(auSlots[2]);
    };
    unsigned int uBefore = 0;
    unsigned int uAfter = 0;
    fnSlots(iRebel, "Hoth", uBefore);
    Tell(10);
    fnSlots(iRebel, "Hoth", uAfter);
    CHECK(uAfter == uBefore + 1);
    Tell(11);
    Tell(12);
    CHECK(fnSlots(iRebel, "Hoth", uAfter) == std::to_string(uBefore + 2) + "/1/1");
    CHECK(uAfter == uBefore + 4);
    unsigned int uEnemies = 0;
    const std::string sBefore = fnSlots(iEmpire, "Coruscant", uEnemies);
    GalacticStory::TechChanged(iEmpire, 10);
    const std::string sAfter = fnSlots(iEmpire, "Coruscant", uAfter);
    CAPTURE(sBefore);
    CAPTURE(sAfter);
    CHECK(uAfter == uEnemies + 3);
    CHECK(std::stoi(sAfter) == std::stoi(sBefore) + 2);
    REQUIRE(GalacticStory::ArrivalSerial() == 4);
    CHECK(GalacticStory::ArrivalAt(3)->uPlanet == PlanetOf("Hoth"));
    CHECK(GalacticStory::ArrivalAt(3)->uObject == GalacticSim::Objects() - 4);
    CHECK(GalacticStory::ArrivalAt(4)->iPlayer == iEmpire);
}

TEST_CASE_NAMED(FGalacticStoryPairs, "Unit::GalacticStory::campaign story pairs load and a later file replaces", "[EngineFilter]")
{
    Overlay kOverlay;
    std::string sCampaigns = kOverlay.Retail("Campaigns_Underworld_GC.xml");
    const std::string sHead = "<Campaign Name=\"Sandbox_Gateways_Rebel\">";
    const size_t uAt = sCampaigns.find(sHead);
    REQUIRE(uAt != std::string::npos);
    sCampaigns.insert(uAt + sHead.size(),
                      Tag("Story_Name", "Empire, Pair_Plots.xml, Nobody, Skipped_Plots.xml, Rebel, Late_Plots.xml"));
    kOverlay.Write("Campaigns_Underworld_GC.xml", sCampaigns);
    kOverlay.Write("Pair_Plots.xml",
                   Story(Tag("Active_Plot", "Pair.xml") + Tag("Suspended_Plot", "Story_Sandbox_27_Rebel.XML")));
    kOverlay.Write("Pair.xml", Story(Event("PAIR", "STORY_ELAPSED", "0")));
    kOverlay.Write("Late_Plots.xml", Story(Tag("Active_Plot", "Late.xml")));
    kOverlay.Write("Late.xml", Story(Event("LATE", "STORY_ELAPSED", "0")));
    StoryLog kLog;
    Conquest kConquest(kpcGateways, true);
    kConquest.Begin();
    REQUIRE(GalacticStory::Plots() == 4);
    CHECK(Find("Pair.xml", "PAIR").bActive);
    CHECK(Logged("no active player Nobody") == 1);
    CHECK(Logged("Story_Sandbox_27_Rebel.XML: loaded again") == 1);
    unsigned int uAgain = 0;
    for (unsigned int i = 0; i < GalacticStory::Plots(); ++i)
    {
        const GalacticStory::Plot& kPlot = GalacticStory::PlotAt(i);
        if (std::string(kPlot.acName) == "Story_Sandbox_27_Rebel.XML")
        {
            ++uAgain;
            CHECK(kPlot.iPlayer == (int)PlayerOf("Empire"));
            CHECK_FALSE(kPlot.bActive);
        }
    }
    CHECK(uAgain == 1);
}

TEST_CASE_NAMED(FGalacticStorySetTech, "Unit::GalacticStory::tech rewards raise and clamp as written", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, At(10, "SET_MAX_TECH_LEVEL", "Rebel", "2") + At(11, "SET_TECH_LEVEL", "rebel", "3") +
                           At(12, "SET_MAX_TECH_LEVEL", "Rebel", "1") + At(13, "SET_TECH_LEVEL", "Rebel") +
                           At(14, "SET_MAX_TECH_LEVEL", "", "4") + At(15, "SET_TECH_LEVEL", "Nobody", "4") +
                           Event("WAITS", "STORY_TECH_LEVEL", "3"));
    kOverlay.Write("Quick_Plots.xml", Story(Tag("Active_Plot", "Quick.xml")));
    kOverlay.Write("Quick.xml", Story(Event("RAISES", "STORY_ELAPSED", "0", Reward("SET_TECH_LEVEL", "Rebel", "3")) +
                                      Event("HEARS", "STORY_TECH_LEVEL", "3")));
    {
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        Step(1);
        const GalacticSim::SimPlayer& kRebel = GalacticSim::Player(PlayerOf("Rebel"));
        REQUIRE(kRebel.iTech == 1);
        REQUIRE(kRebel.iMaxTech == 4);
        Tell(10);
        CHECK(kRebel.iTech == 1);
        CHECK(kRebel.iMaxTech == 2);
        Tell(11);
        CHECK(kRebel.iTech == 3);
        CHECK(kRebel.iMaxTech == 3);
        Tell(12);
        CHECK(kRebel.iTech == 3);
        CHECK(kRebel.iMaxTech == 1);
        Tell(13);
        Tell(14);
        CHECK(Logged("needs a faction and a level") == 2);
        Tell(15);
        CHECK(Logged("finds no player of Nobody") == 1);
        CHECK(kRebel.iTech == 3);
        CHECK(kRebel.iMaxTech == 1);
    }
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Quick_Plots.xml");
        kConquest.Begin();
        Step(2);
        CHECK(FrameOf("RAISES") == 1);
        CHECK(FrameOf("HEARS") == 1);
        CHECK(RowsSince(0) == "RAISES HEARS");
    }
}

TEST_CASE_NAMED(FGalacticStoryCredits, "Unit::GalacticStory::credit rewards use the difficulty multiplier", "[EngineFilter]")
{
    Overlay kOverlay;
    const std::string sEvents = At(10, "CREDITS", "1000") + At(11, "CREDITS", "NaN") +
                                At(12, "CREDITS", "Infinity") + At(13, "CREDITS", "1e99") +
                                At(14, "CREDITS", "-250.5") + At(15, "CREDITS", "999999999");
    WriteOne(kOverlay, sEvents);
    const Difficulty kDifficulty(3);
    {
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        CHECK(Logged("refused, no reward") == 3);
        Step(1);
        const unsigned int uRebel = PlayerOf("Rebel");
        REQUIRE(GalacticSim::Player(uRebel).bHuman);
        SetCredits(uRebel, 500.0f);
        Tell(10);
        CHECK(Credits(uRebel) == 1500.0f);
        Tell(13);
        CHECK(Credits(uRebel) == 1500.0f);
        Tell(14);
        CHECK(Credits(uRebel) == 1249.5f);
        Tell(15);
        CHECK(Credits(uRebel) == GalacticEconomy::Cap((int)uRebel));
    }
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Empire", "Test_Plots.xml");
        kConquest.Begin();
        Step(1);
        const unsigned int uEmpire = PlayerOf("Empire");
        const float fMultiplier = GalacticSim::Start().kDifficulty.fCreditMultiplier;
        REQUIRE_FALSE(GalacticSim::Player(uEmpire).bHuman);
        REQUIRE(fMultiplier != 1.0f);
        SetCredits(uEmpire, 500.0f);
        GalacticStory::TechChanged((int)uEmpire, 10);
        CHECK(Credits(uEmpire) == 500.0f + 1000.0f * fMultiplier);
        GalacticStory::TechChanged((int)uEmpire, 14);
        CHECK(Credits(uEmpire) == 500.0f + 1000.0f * fMultiplier - 250.5f);
        GalacticStory::TechChanged((int)uEmpire, 15);
        CHECK(Credits(uEmpire) == GalacticEconomy::Cap((int)uEmpire));
    }
}

TEST_CASE_NAMED(FGalacticStoryLevels, "Unit::GalacticStory::tech levels are bounded", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay, At(10, "SET_MAX_TECH_LEVEL", "Rebel", "5") + At(11, "SET_TECH_LEVEL", "Rebel", "5") +
                           At(12, "SET_TECH_LEVEL", "Rebel", "6") + At(13, "SET_TECH_LEVEL", "Rebel", "2147483648") +
                           At(14, "SET_MAX_TECH_LEVEL", "Rebel", "6") +
                           At(15, "SET_MAX_TECH_LEVEL", "Rebel", "2147483648") +
                           At(16, "SET_MAX_TECH_LEVEL", "Rebel", "-1") + At(17, "SET_TECH_LEVEL", "Rebel", "-1") +
                           At(18, "SET_TECH_LEVEL", "Rebel", "2") + At(19, "SET_TECH_LEVEL", "Rebel", "high"));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    const GalacticSim::SimPlayer& kRebel = GalacticSim::Player(PlayerOf("Rebel"));
    Tell(10);
    CHECK(kRebel.iMaxTech == 5);
    CHECK(kRebel.iTech == 1);
    Tell(11);
    CHECK(kRebel.iTech == 5);
    for (int i = 12; i <= 16; ++i)
    {
        Tell(i);
        CAPTURE(i);
        CHECK(Logged("is refused, no possible level") == (unsigned int)(i - 11));
        CHECK(kRebel.iTech == 5);
        CHECK(kRebel.iMaxTech == 5);
    }
    Tell(17);
    CHECK(kRebel.iTech == 0);
    Tell(18);
    CHECK(kRebel.iTech == 2);
    Tell(19);
    CHECK(kRebel.iTech == 0);
    CHECK(kRebel.iMaxTech == 5);
}

TEST_CASE_NAMED(FGalacticStoryLinks, "Unit::GalacticStory::links tell entering and moving", "[EngineFilter]")
{
    const std::string sGo = Tag("Prereq", "AT_10");
    const std::string sBoth = "Sundered_Heart Field_Com_Rebel_Team";
    Overlay kOverlay;
    WriteOne(kOverlay,
             At(10, "", "") + On("IN_MID", "STORY_ENTER", {"Mandalore", "FILTER_FRIENDLY_ONLY", sBoth}, sGo) +
                 On("IN_END", "STORY_ENTER", {"Naboo", "", sBoth, "", "", "1"}, sGo) +
                 On("IN_FOE", "STORY_ENTER", {"Naboo", "FILTER_ENEMY_ONLY"}, sGo) +
                 On("IN_ALONE", "STORY_ENTER", {"Naboo", "", "Sundered_Heart", "", "", "1"}, sGo) +
                 On("SHIP_HOME", "STORY_MOVE", {"Sundered_Heart", "Utapau"}, sGo) +
                 On("SHIP_MID", "STORY_MOVE", {"sundered_heart", "mandalore"}, sGo) +
                 On("SHIP_END", "STORY_MOVE", {"Sundered_Heart", "Naboo"}, sGo) +
                 On("TEAM_MID", "STORY_MOVE", {"Field_Com_Rebel_Team", "Mandalore"}, sGo) +
                 On("TEAM_END", "STORY_MOVE", {"Field_Com_Rebel_Team", "Naboo"}, sGo) +
                 On("NO_PLANET", "STORY_MOVE", {"Sundered_Heart"}, sGo) +
                 On("NEW_ANY", "STORY_ENTER", {"Utapau"}, sGo) +
                 On("NEW_SHIP", "STORY_ENTER", {"Utapau", "", "Sundered_Heart"}, sGo) +
                 On("RAID", "STORY_ENTER", {"Utapau", "", "", "", "", "", "1"}) +
                 On("ORBIT", "STORY_LAND_ON", {"Utapau", "", "", "Death_Star"}));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    CHECK(Logged("event RAID refused") == 1);
    CHECK(Logged("event ORBIT refused") == 1);
    Step(1);
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uUtapau = PlanetOf("Utapau");
    REQUIRE(FocDatabase::GetBool(TypeOf("Field_Com_Rebel_Team"), "Is_Named_Hero", false) == false);
    REQUIRE_FALSE(GalacticAutoResolve::NamedHero(TypeOf("Field_Com_Rebel_Team")));
    Tell(10);
    const unsigned int uShip = Place(uUtapau, uRebel, "Sundered_Heart");
    const unsigned int uTeam = Place(uUtapau, uRebel, "Field_Com_Rebel_Team");
    const unsigned int uFleet = GalacticSim::ObjectAt(uShip).uFleet;
    REQUIRE(GalacticFleets::At(uFleet).uMembers == 1);
    REQUIRE(GalacticFleets::FleetOf(uTeam) < 0);
    REQUIRE(GalacticFleets::Embark((int)uRebel, uTeam, (int)uFleet, GalacticFleets::At(uFleet).uSlot));
    Step(1);
    CHECK(Done("NEW_ANY"));
    CHECK_FALSE(Done("NEW_SHIP"));
    CHECK_FALSE(Done("SHIP_HOME"));
    Move(uFleet, PlanetOf("Naboo"));
    REQUIRE(GalacticFleets::At(uFleet).uPath == 3);
    unsigned int uFrames = 0;
    while (GalacticFleets::At(uFleet).bOnLeg && uFrames < 3000)
    {
        Step();
        ++uFrames;
    }
    for (const char* pcPlanet : {"MID", "END"})
    {
        const std::string sPlanet = pcPlanet;
        CAPTURE(sPlanet);
        CHECK(Times("IN_" + sPlanet) == 1);
        CHECK(Times("SHIP_" + sPlanet) == 1);
        CHECK(Times("TEAM_" + sPlanet) == 1);
        CHECK(PlaceOf("IN_" + sPlanet) < PlaceOf("SHIP_" + sPlanet));
        CHECK(PlaceOf("IN_" + sPlanet) < PlaceOf("TEAM_" + sPlanet));
    }
    CHECK(FrameOf("IN_MID") < FrameOf("IN_END"));
    CHECK_FALSE(Done("IN_FOE"));
    CHECK_FALSE(Done("IN_ALONE"));
    CHECK_FALSE(Done("NO_PLANET"));
    CHECK_FALSE(Done("NEW_SHIP"));
}

TEST_CASE_NAMED(FGalacticStoryLandings, "Unit::GalacticStory::landings tell land and deploy but a rollback does not", "[EngineFilter]")
{
    const std::string sAgain = Tag("Perpetual", "Yes");
    Overlay kOverlay;
    WriteOne(kOverlay,
             On("LAND", "STORY_LAND_ON", {"Utapau", "FILTER_FRIENDLY_ONLY", "Field_Com_Rebel_Team"}, sAgain) +
                 On("DEPLOY", "STORY_DEPLOY", {"Field_Com_Rebel_Team", "Utapau"}, sAgain) +
                 On("SPY_LAND", "STORY_LAND_ON", {"Hoth", "FILTER_FRIENDLY_ONLY", "Sundered_Heart"}, sAgain) +
                 On("SPY_DEPLOY", "STORY_DEPLOY", {"Mon_Mothma_Team", "Hoth"}, sAgain));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const int iRebel = (int)PlayerOf("Rebel");
    const unsigned int uUtapau = PlanetOf("Utapau");
    const unsigned int uTeam = Place(uUtapau, (unsigned int)iRebel, "Field_Com_Rebel_Team");
    Step(1);
    const auto fnEmbark = [&]() {
        REQUIRE(GalacticFleets::FleetOf(uTeam) < 0);
        const unsigned int uFleet = Detach(uTeam);
        Step(1);
        return uFleet;
    };
    unsigned int uFleet = fnEmbark();
    CHECK(Times("LAND") == 0);
    CHECK(Times("DEPLOY") == 0);
    REQUIRE(GalacticFleets::Land(iRebel, uFleet, uUtapau));
    Step(2);
    CHECK(Times("LAND") == 1);
    CHECK(Times("DEPLOY") == 1);
    uFleet = fnEmbark();
    REQUIRE(GalacticFleets::LandObject(uFleet, uTeam, uUtapau, false));
    GalacticFleets::Sweep();
    Step(1);
    CHECK(Times("LAND") == 1);
    CHECK(Times("DEPLOY") == 1);
    uFleet = fnEmbark();
    GalacticSim::EditPlanet(uUtapau).iOwner = (int)PlayerOf("Empire");
    GalacticSim::EditPlanet(uUtapau).iBaseOwner = (int)PlayerOf("Empire");
    REQUIRE(GalacticFleets::Land(iRebel, uFleet, uUtapau));
    Step(5);
    CHECK(Times("LAND") == 2);
    CHECK(Times("DEPLOY") == 2);
    const unsigned int uHoth = PlanetOf("Hoth");
    GalacticStory::HeroLanded(Place(uHoth, (unsigned int)iRebel, "Mon_Mothma_Team"), uHoth);
    Step(1);
    CHECK(Times("SPY_LAND") == 1);
    CHECK(Times("SPY_DEPLOY") == 1);
}

TEST_CASE_NAMED(FGalacticStoryBuilds, "Unit::GalacticStory::builds tell construct and base levels", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteOne(kOverlay,
             On("START_8", "STORY_CONSTRUCT", {"Corellian_Corvette", "8", "FILTER_NEUTRAL_ONLY"}) +
                 On("START_9", "STORY_CONSTRUCT", {"Corellian_Corvette", "9", "FILTER_NEUTRAL_ONLY"}) +
                 On("START_OWN", "STORY_CONSTRUCT", {"Corellian_Corvette", "1", "FILTER_FRIENDLY_ONLY"}) +
                 On("BUILT", "STORY_CONSTRUCT", {"Z95_Headhunter_Rebel_Squadron", "", "FILTER_FRIENDLY_ONLY"}) +
                 At(10, "UNIQUE_UNIT", "Sundered_Heart", "Hoth") +
                 On("REWARDED", "STORY_CONSTRUCT", {"Sundered_Heart", "1", "FILTER_FRIENDLY_ONLY"}) +
                 On("RETURNED", "STORY_CONSTRUCT", {"Mon_Mothma_Team", "2"}) +
                 On("STAR_1", "STORY_CONSTRUCT_LEVEL", {"Mandalore", "1", "SPACE"}) +
                 On("STAR_3", "STORY_CONSTRUCT_LEVEL", {"Mandalore", "3", "SPACE"}) +
                 On("GROUND_2", "STORY_CONSTRUCT_LEVEL", {"Mandalore", "2", "GROUND"}) +
                 On("GROUND_3", "STORY_CONSTRUCT_LEVEL", {"Mandalore", "3", "GROUND"}) +
                 On("NOWHERE", "STORY_CONSTRUCT_LEVEL", {"", "1"}));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uHoth = PlanetOf("Hoth");
    const unsigned int uMandalore = PlanetOf("Mandalore");
    Step(1);
    CHECK(Done("START_8"));
    CHECK_FALSE(Done("START_9"));
    CHECK_FALSE(Done("START_OWN"));
    Tell(10);
    CHECK(PlaceOf("REWARDED") == PlaceOf("AT_10") + 1);
    CHECK_FALSE(Done("STAR_1"));
    PlaceBase(uMandalore, uRebel, "Rebel_Star_Base_2");
    CHECK_FALSE(Done("GROUND_2"));
    Place(uMandalore, uRebel, "R_Ground_Barracks");
    const unsigned int uHero = Place(uHoth, uRebel, "Mon_Mothma_Team");
    Step(1);
    CHECK(Done("STAR_1"));
    CHECK_FALSE(Done("STAR_3"));
    CHECK(Done("GROUND_2"));
    CHECK_FALSE(Done("GROUND_3"));
    CHECK_FALSE(Done("RETURNED"));
    REQUIRE(GalacticAbilities::Consume(uHero, uHoth, 1.0f));
    REQUIRE(GalacticProduction::Buy((int)uRebel, uHoth, GalacticProduction::kSpace,
                                    TypeOf("Z95_Headhunter_Rebel_Squadron")));
    CHECK_FALSE(Done("BUILT"));
    Step(3000);
    CHECK(Done("RETURNED"));
    CHECK(Done("BUILT"));
    CHECK_FALSE(Done("NOWHERE"));
}

TEST_CASE_NAMED(FGalacticStoryLosses, "Unit::GalacticStory::losses tell destroy and defeat", "[EngineFilter]")
{
    Overlay kOverlay;
    const std::string sBoth = "Y-Wing_Squadron Rebel_X-Wing_Squadron";
    WriteOne(kOverlay,
             On("SECOND", "STORY_DESTROY", {"Y-Wing_Squadron Tartan_Patrol_Cruiser", "", "2 1"}) +
                 On("OTHER", "STORY_DESTROY", {sBoth, "", "9 1"}) +
                 On("THIRD", "STORY_DESTROY", {"Y-Wing_Squadron", "", "3"}) +
                 On("HERE", "STORY_DESTROY", {sBoth, "Mustafar", "", "FILTER_FRIENDLY_ONLY"}) +
                 On("THERE", "STORY_DESTROY", {sBoth, "Hoth"}) +
                 On("HERE_FOE", "STORY_DESTROY", {sBoth, "Mustafar", "", "FILTER_ENEMY_ONLY"}) +
                 On("ANY_FOE", "STORY_DESTROY", {sBoth, "", "", "FILTER_ENEMY_ONLY"}) +
                 On("SHUTTLE", "STORY_DESTROY", {"Alliance_Shuttle"}) +
                 On("SHUTTLES", "STORY_DESTROY", {"Alliance_Shuttle", "", "3"}) +
                 On("COMPANY", "STORY_DESTROY", {"Mon_Mothma_Team"}) +
                 On("COMPANIES", "STORY_DESTROY", {"Mon_Mothma_Team", "", "2"}) +
                 On("HERO", "STORY_DEFEAT_HERO", {"Mon_Mothma_Team", "", "FILTER_FRIENDLY_ONLY"}) +
                 On("GENERIC", "STORY_DEFEAT_HERO", {"Field_Com_Rebel_Team"}) +
                 On("GENERIC_LOST", "STORY_DESTROY", {"Field_Com_Rebel_Team"}) +
                 On("USED", "STORY_DESTROY", {"Han_Solo_Team"}) +
                 On("USED_HERO", "STORY_DEFEAT_HERO", {"Han_Solo_Team"}) +
                 On("BASE", "STORY_DESTROY_BASE", {"Mustafar", "SPACE", "FILTER_FRIENDLY_ONLY"}) +
                 On("BASE_GROUND", "STORY_DESTROY_BASE", {"Mustafar", "GROUND"}) +
                 On("REVOLT", "STORY_DESTROY_BASE", {"Anaxes", "SPACE", "FILTER_ENEMY_ONLY"}) +
                 On("REVOLT_GROUND", "STORY_DESTROY_BASE", {"Anaxes", "GROUND"}));
    Conquest kConquest(kpcGateways);
    GalacticAutoResolve::BeginContrast();
    REQUIRE(GalacticAutoResolve::AddContrast("Capital", false, 0, 1.0));
    REQUIRE(GalacticAutoResolve::FreezeContrast());
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    const unsigned int uMustafar = PlanetOf("Mustafar");
    const unsigned int uAnaxes = PlanetOf("Anaxes");
    const unsigned int uHan = Place(PlanetOf("Hoth"), uRebel, "Han_Solo_Team");
    Step(1);
    GalacticAbilities::Consume(uHan, PlanetOf("Hoth"));
    Step(1);
    CHECK_FALSE(Done("USED"));
    CHECK_FALSE(Done("USED_HERO"));
    PlaceBase(uMustafar, uRebel, "Rebel_Star_Base_1");
    const unsigned int uTeam = Place(uMustafar, uRebel, "Field_Com_Rebel_Team");
    Detach(uTeam);
    REQUIRE(std::string(FocDatabase::Name(GalacticSim::ObjectAt(uTeam).uType)) == "Alliance_Shuttle");
    Step(1);
    CHECK_FALSE(Done("SECOND"));
    const unsigned int uRecords = GalacticConflicts::Records();
    for (unsigned int i = 0; i < 12; ++i)
    {
        Place(uMustafar, PlayerOf("Empire"), "Star_Destroyer");
    }
    StepToRecord(uRecords + 1);
    Step(1);
    REQUIRE_FALSE(GalacticSim::ObjectAt(uTeam).bAlive);
    REQUIRE(GalacticSim::Planet(uMustafar).iStationLevel == 0);
    for (const char* pcName : {"SECOND", "OTHER", "HERE", "ANY_FOE", "SHUTTLE", "GENERIC_LOST", "BASE"})
    {
        CAPTURE(pcName);
        CHECK(Done(pcName));
    }
    for (const char* pcName : {"THIRD", "THERE", "HERE_FOE", "COMPANY", "HERO", "GENERIC", "BASE_GROUND", "REVOLT"})
    {
        CAPTURE(pcName);
        CHECK_FALSE(Done(pcName));
    }
    REQUIRE(GalacticSim::Planet(uAnaxes).iStationLevel == 1);
    REQUIRE(GalacticProduction::GroundBaseLevel(uAnaxes, -1) == 1);
    while (GalacticConflicts::Summaries())
    {
        GalacticConflicts::SummaryClosed(GalacticConflicts::SummaryAt(0).uSerial);
    }
    const unsigned int uMothma = Place(PlanetOf("Bothawui"), uRebel, "Mon_Mothma_Team");
    const unsigned int uFleet = Detach(uMothma);
    for (unsigned int i = 0; i < 4; ++i)
    {
        Place(PlanetOf("Kuat"), PlayerOf("Underworld"), "Kedalbe_Battleship");
    }
    Move(uFleet, PlanetOf("Kuat"));
    StepToRecord(uRecords + 2);
    Step(1);
    REQUIRE_FALSE(GalacticSim::ObjectAt(uMothma).bAlive);
    CHECK(Done("HERO"));
    CHECK(Done("COMPANY"));
    CHECK_FALSE(Done("COMPANIES"));
    CHECK_FALSE(Done("SHUTTLES"));
    CHECK_FALSE(Done("GENERIC"));
    while (GalacticConflicts::Summaries())
    {
        GalacticConflicts::SummaryClosed(GalacticConflicts::SummaryAt(0).uSerial);
    }
    Corrupt(uAnaxes, GalacticCorruption::kCorruptMilitia);
    REQUIRE(GalacticCorruption::BeginRemoval(uAnaxes, 0.0f));
    Step(4);
    REQUIRE(GalacticSim::Planet(uAnaxes).iStationLevel == 0);
    REQUIRE(GalacticProduction::GroundBaseLevel(uAnaxes, -1) == 0);
    CHECK(Done("REVOLT"));
    CHECK_FALSE(Done("REVOLT_GROUND"));
}

TEST_CASE_NAMED(FGalacticStoryBalance, "Unit::GalacticStory::battles and credits tell their events", "[EngineFilter]")
{
    const std::string sGo = Tag("Prereq", "AT_10");
    Overlay kOverlay;
    WriteOne(kOverlay,
             At(10, "", "") + On("TWICE", "STORY_CONQUER", {"", "2", "FILTER_FRIENDLY_ONLY"}) +
                 On("ONCE", "STORY_CONQUER", {"Polus"}) + On("FOE", "STORY_CONQUER", {"", "1", "FILTER_ENEMY_ONLY"}) +
                 On("LOST", "STORY_WIN_BATTLES", {"1", "EITHER"}) +
                 On("PLUS_400", "STORY_ACCUMULATE", {"5400"}, sGo) +
                 On("PLUS_500", "STORY_ACCUMULATE", {"5500"}, sGo) +
                 On("DOWN", "STORY_ACCUMULATE", {"5001", "LESS_THAN"}, sGo) +
                 On("FULL", "STORY_ACCUMULATE", {"1", "GREATER_THAN"}, Tag("Prereq", "AT_11")) + At(11, "", "") +
                 On("HUGE", "STORY_ACCUMULATE", {"99999999999"}));
    kOverlay.Write("Wins_Plots.xml", Story(Tag("Active_Plot", "Wins.xml")));
    kOverlay.Write("Wins.xml", Story(On("SPACE_1", "STORY_WIN_BATTLES", {"1", "SPACE"}) +
                                     On("SPACE_2", "STORY_WIN_BATTLES", {"2", "SPACE"}) +
                                     On("GROUND_1", "STORY_WIN_BATTLES", {"1", "GROUND"}) +
                                     On("LAND_1", "STORY_WIN_BATTLES", {"1", "Land"}) +
                                     On("RICH", "STORY_ACCUMULATE", {"1"}, Tag("Perpetual", "Yes"))));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Story("Empire", "Wins_Plots.xml");
    kConquest.Begin();
    CHECK(Logged("event HUGE refused") == 1);
    const unsigned int uRebel = PlayerOf("Rebel");
    Step(2);
    CHECK(GalacticStory::TriggeredSerial() == 0);
    GalacticPolitics::ForceOwner(PlanetOf("Polus"), (int)uRebel, 5.0f);
    Step(1);
    CHECK(Done("ONCE"));
    CHECK_FALSE(Done("TWICE"));
    REQUIRE(GalacticSim::Planet(PlanetOf("Polus")).iOwner == (int)PlayerOf("Empire"));
    CHECK(Done("FOE"));
    CHECK(PlaceOf("ONCE") < PlaceOf("FOE"));
    GalacticPolitics::ForceOwner(PlanetOf("Thyferra"), (int)uRebel, 5.0f);
    Step(1);
    CHECK(Done("TWICE"));
    SetCredits(uRebel, 5000.0f);
    Step(1);
    CHECK_FALSE(Done("PLUS_400"));
    Tell(10);
    const unsigned int uRich = Times("RICH");
    GalacticEconomy::AdjustCredits((int)uRebel, 500.0f);
    GalacticEconomy::AdjustCredits((int)uRebel, -500.0f);
    Step(1);
    CHECK(Credits(uRebel) == 5000.0f);
    CHECK(Done("PLUS_400"));
    CHECK_FALSE(Done("PLUS_500"));
    CHECK(Done("DOWN"));
    CHECK(PlaceOf("PLUS_400") < PlaceOf("DOWN"));
    CHECK(uRich > 0);
    CHECK(Times("RICH") == uRich);
    GalacticSim::EditPlayer(uRebel).fCredits = GalacticEconomy::Cap((int)uRebel);
    Tell(11);
    GalacticEconomy::AdjustCredits((int)uRebel, 0.0f);
    Step(1);
    CHECK_FALSE(Done("FULL"));
    GalacticEconomy::AdjustCredits((int)uRebel, 10.0f);
    Step(1);
    CHECK(Credits(uRebel) == GalacticEconomy::Cap((int)uRebel));
    CHECK(Done("FULL"));
    const unsigned int uRecords = GalacticConflicts::Records();
    for (unsigned int i = 0; i < 12; ++i)
    {
        Place(PlanetOf("Mustafar"), PlayerOf("Empire"), "Star_Destroyer");
    }
    StepToRecord(uRecords + 1);
    Step(1);
    CHECK(Find("Wins.xml", "SPACE_1").bTriggered);
    CHECK_FALSE(Find("Wins.xml", "SPACE_2").bTriggered);
    CHECK_FALSE(Find("Wins.xml", "GROUND_1").bTriggered);
    CHECK_FALSE(Find("Wins.xml", "LAND_1").bTriggered);
    CHECK_FALSE(Done("LOST"));
}

TEST_CASE_NAMED(FGalacticStoryFlood, "Unit::GalacticStory::a flood of triggers logs little and ends with its frame", "[EngineFilter]")
{
    const std::string sGo = Tag("Event_Param2", "1") + Tag("Event_Param3", "EQUAL_TO") + Tag("Perpetual", "Yes");
    Overlay kOverlay;
    WriteOne(kOverlay, Event("PAYS", "STORY_FLAG", "PAY", sGo + Reward("CREDITS", "1")) +
                           Event("ASKS", "STORY_FLAG", "GO", sGo + Reward("TRIGGER_EVENT", "FAN")) +
                           At(12, "SET_FLAG", "HEARD", "1"));
    kOverlay.Write("Fan_Plots.xml", Story(Tag("Active_Plot", "Fan_A.xml") + Tag("Active_Plot", "Fan_B.xml")));
    const std::string sFan = Story(After("FAN", "NEVER", Reward("TRIGGER_EVENT", "FAN")) + After("NEVER", "FAN"));
    kOverlay.Write("Fan_A.xml", sFan);
    kOverlay.Write("Fan_B.xml", sFan);
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Story("Empire", "Fan_Plots.xml");
    kConquest.Begin();
    Step(1);
    const unsigned int uRebel = PlayerOf("Rebel");
    SetCredits(uRebel, 1000.0f);
    REQUIRE(GalacticStory::SetFlag("PAY", 1));
    Step(100);
    REQUIRE(GalacticStory::SetFlag("PAY", 0));
    CHECK(Credits(uRebel) == 1100.0f);
    CHECK(Logged("Test.xml PAYS by") == 11);
    CHECK(Logged("PAYS Rebel 1") == 11);
    CHECK(Logged(", time 64") == 1);
    CHECK(Logged("event PAYS repeats, only its times 16, 32, 64") == 1);
    skLines.clear();
    REQUIRE(GalacticStory::SetFlag("GO", 1));
    Step(1);
    CHECK(Logged("more than 8192 triggers in one frame, time 1") == 1);
    const unsigned int uTriggered = GalacticStory::TriggeredSerial();
    CHECK(uTriggered >= GalacticStory::kMaxTriggers);
    Tell(12);
    CHECK(Done("AT_12"));
    CHECK(FlagValue("HEARD") == 1);
    Step(19);
    CHECK(GalacticStory::TriggeredSerial() > uTriggered + 19 * GalacticStory::kMaxTriggers - 19);
    CHECK(Logged("more than 8192 triggers in one frame") == 9);
    CHECK(Logged("more than 8192 triggers in one frame, time 16") == 1);
    CHECK(skLines.size() < 200);
}

TEST_CASE_NAMED(FGalacticStoryNoticeRoom, "Unit::GalacticStory::the largest unit reward is counted whole", "[EngineFilter]")
{
    Overlay kOverlay;
    const char* const pcType = "Corellian_Corvette";
    WriteOne(kOverlay, At(10, "SPAWN_HERO", pcType, "Hoth", "1024") +
                           On("BUILT", "STORY_CONSTRUCT", {pcType, "1024", "FILTER_FRIENDLY_ONLY"}) +
                           On("ENTERED", "STORY_ENTER", {"Naboo", pcType}) + On("MOVED", "STORY_MOVE", {"Han_Solo"}));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    REQUIRE_FALSE(Done("BUILT"));
    Tell(10);
    CHECK(Logged("notices in one frame") == 0);
    CHECK(Done("BUILT"));
}

TEST_CASE_NAMED(FGalacticStoryOversized, "Unit::GalacticStory::an oversized plot is refused and the others run", "[EngineFilter]")
{
    std::string sLine;
    for (int i = 0; i < 16; ++i)
    {
        sLine += "E" + std::to_string(i) + " ";
    }
    std::string sLines;
    for (int i = 0; i < 16; ++i)
    {
        sLines += Tag("Prereq", sLine);
    }
    std::string sLinked;
    for (int i = 0; i < 65; ++i)
    {
        sLinked += Event("E" + std::to_string(i), "STORY_TRIGGER", "", sLines);
    }
    std::string sWords;
    for (int i = 0; i < 64; ++i)
    {
        sWords += std::string(99, 'W') + " ";
    }
    std::string sWordy;
    for (int i = 0; i < 100; ++i)
    {
        sWordy += Event("W" + std::to_string(i), "STORY_FLAG", sWords);
    }
    Overlay kOverlay;
    kOverlay.Write("Test_Plots.xml", Story(Tag("Active_Plot", "Linked.xml") + Tag("Active_Plot", "Test.xml") +
                                           Tag("Active_Plot", "Wordy.xml")));
    kOverlay.Write("Linked.xml", Story(sLinked));
    kOverlay.Write("Wordy.xml", Story(sWordy));
    kOverlay.Write("Test.xml", Story(Event("RUNS", "STORY_ELAPSED", "0") + After("FOLLOWS", "RUNS")));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    CHECK(Logged("Linked.xml: no room for its events and prerequisites, the plot is refused") == 1);
    CHECK_FALSE(RandomPlot("Linked.xml"));
    REQUIRE(RandomPlot("Wordy.xml"));
    const unsigned int uKept = RandomPlot("Wordy.xml")->uEvents;
    CHECK(uKept > 70);
    CHECK(uKept < 85);
    CHECK(Logged("galactic story Wordy.xml: event W") == 100 - uKept);
    Step(5);
    CHECK(Done("RUNS"));
    CHECK(Done("FOLLOWS"));
}

TEST_CASE_NAMED(FGalacticStoryTwoHolds, "Unit::GalacticStory::window and offer hold the clock apart", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteAsker(kOverlay);
    kOverlay.Write("Goal_Plots.xml", Story(Tag("Active_Plot", "Goal.xml")));
    kOverlay.Write("Goal.xml", Story(Event("GOAL", "STORY_TECH_LEVEL", "10",
                                           Tag("Story_Dialog", "Dialog_Expansion_GC_Solo") + Tag("Story_Chapter", "8"))));
    for (const bool bWindowFirst : {false, true})
    {
        CAPTURE(bWindowFirst);
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Story("Rebel", "Goal_Plots.xml");
        kConquest.Begin();
        const int iRebel = (int)PlayerOf("Rebel");
        Step(1);
        Ask();
        Tell(10);
        REQUIRE(GalacticStory::PendingOffer());
        REQUIRE(GalacticStory::OpenedWindow());
        CHECK(GalacticClock::PauseCount() == 2);
        const unsigned int uOffer = GalacticStory::PendingOffer()->uSerial;
        const unsigned int uWindow = GalacticStory::OpenedWindow()->uSerial;
        const unsigned int uFrame = GalacticClock::ModeFrame();
        for (const bool bWindow : {bWindowFirst, !bWindowFirst})
        {
            CHECK(GalacticClock::Paused());
            if (bWindow)
            {
                REQUIRE(GalacticStory::CloseWindow(iRebel, uWindow));
                CHECK_FALSE(GalacticStory::CloseWindow(iRebel, uWindow));
            }
            else
            {
                REQUIRE(GalacticStory::AnswerOffer(iRebel, uOffer, false));
                CHECK_FALSE(GalacticStory::AnswerOffer(iRebel, uOffer, false));
            }
        }
        CHECK(GalacticClock::PauseCount() == 0);
        Step(3);
        CHECK(GalacticClock::ModeFrame() == uFrame + 3);
    }
}

TEST_CASE_NAMED(FGalacticStoryRunaway, "Unit::GalacticStory::credit rewards do not run away", "[EngineFilter]")
{
    Overlay kOverlay;
    std::string sMany;
    for (int i = 0; i < 130; ++i)
    {
        sMany += On("C" + std::to_string(i), "STORY_ACCUMULATE", {"100"}, Reward("CREDITS", "1"));
    }
    WriteOne(kOverlay, On("AGAIN", "STORY_ACCUMULATE", {"100"}, Reward("CREDITS", "1") + Tag("Perpetual", "Yes")));
    kOverlay.Write("Chain_Plots.xml", Story(Tag("Active_Plot", "Chain.xml")));
    kOverlay.Write("Chain.xml", Story(sMany));
    {
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        const unsigned int uRebel = PlayerOf("Rebel");
        SetCredits(uRebel, 1000.0f);
        Step(2);
        CHECK(Credits(uRebel) == 1000.0f);
        for (unsigned int i = 1; i <= 3; ++i)
        {
            GalacticEconomy::AdjustCredits((int)uRebel, 50.0f);
            Step(1);
            CHECK(Credits(uRebel) == 1000.0f + 51.0f * (float)i);
            CHECK(Times("AGAIN") == i);
        }
    }
    {
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Chain_Plots.xml");
        kConquest.Begin();
        const unsigned int uRebel = PlayerOf("Rebel");
        SetCredits(uRebel, 1000.0f);
        Step(1);
        GalacticEconomy::AdjustCredits((int)uRebel, 1.0f);
        Step(1);
        const unsigned int uTriggered = GalacticStory::TriggeredSerial();
        CHECK(uTriggered > GalacticStory::kMaxDepth);
        CHECK(uTriggered <= 130);
        for (int i = 0; i < 130; ++i)
        {
            CHECK(Times("C" + std::to_string(i)) <= 1);
        }
        CHECK(Credits(uRebel) == 1001.0f + (float)uTriggered);
        CHECK(Logged("the trigger chain is deeper than 128") >= 1);
        const unsigned int uFrame = GalacticClock::ModeFrame();
        Step(10);
        CHECK(GalacticClock::ModeFrame() == uFrame + 10);
    }
}

TEST_CASE_NAMED(FGalacticStoryRandomShape, "Unit::GalacticStory::a random plot has the generated shape", "[EngineFilter]")
{
    const unsigned int uRounds = 150;
    Overlay kOverlay;
    WriteAsker(kOverlay);
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    const unsigned int uPlots = GalacticStory::Plots();
    Ask();
    CheckShape("Random_Plot_0");
    REQUIRE(GalacticStory::Goals() == 1);
    CHECK(std::string(GalacticStory::GoalAt(0).acTag) == "Random_Plot_0RANDOM_TRIGGER_0");
    CHECK(std::string(GalacticStory::GoalAt(0).acDialog) == "Random_Plot_0");
    CHECK(GalacticStory::GoalAt(0).iChapter == 0);
    CHECK(GalacticStory::GoalAt(0).bOffered);
    CHECK_FALSE(GalacticStory::GoalAt(0).bRemoveAfterRead);
    unsigned int uBuildable = 0;
    for (unsigned int i = 0; i < uRounds; ++i)
    {
        if (i)
        {
            Ask();
            uBuildable += CheckShape("Random_Plot_" + std::to_string(i)) == GalacticStory::kRewardBuildable ? 1 : 0;
        }
        REQUIRE(GalacticStory::PendingOffer());
        AnswerStory(GalacticStory::PendingOffer()->uSerial, false, GalacticSim::Local());
        REQUIRE(GalacticStory::Plots() == uPlots);
        REQUIRE(std::string(GalacticStory::GoalAt(0).acDialog) == "Random_Plot_" + std::to_string(i));
    }
    CHECK(uBuildable <= 1);
    CHECK(GalacticStory::Goals() == GalacticStory::kMaxGoals);
    CHECK(Logged("no room for the random plot") == 0);
    CHECK(Logged("is not whole") == 0);
    CHECK_FALSE(GalacticClock::Paused());
}

TEST_CASE_NAMED(FGalacticStoryRandomAccepted, "Unit::GalacticStory::an accepted plot runs to its reward", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteAsker(kOverlay);
    kOverlay.Write("GameConstants.xml", Constants(kOverlay, {{"Triggers", "STORY_ACCUMULATE"}, {"Rewards", "CREDITS"}}));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const unsigned int uRebel = PlayerOf("Rebel");
    Step(1);
    bool abSeen[4] = {};
    for (unsigned int uRound = 0; uRound < 6; ++uRound)
    {
        const std::string sName = "Random_Plot_" + std::to_string(uRound);
        CAPTURE(sName);
        SetCredits(uRebel, 1000.0f);
        const unsigned int uGoals = GalacticStory::Goals();
        const unsigned int uPlots = GalacticStory::Plots();
        Ask();
        CHECK(CheckShape(sName) == GalacticStory::kRewardCredits);
        const unsigned int uSteps = (RandomPlot(sName)->uEvents - 1) / 2;
        abSeen[uSteps] = true;
        REQUIRE(GalacticStory::PendingOffer());
        AnswerStory(GalacticStory::PendingOffer()->uSerial, true, (int)uRebel);
        REQUIRE_FALSE(GalacticClock::Paused());
        float fBalance = 1000.0f;
        for (unsigned int i = 0; i < uSteps; ++i)
        {
            REQUIRE(RandomPlot(sName));
            CHECK(StepOf(*RandomPlot(sName), std::to_string(i)).bActive);
            CHECK(GalacticStory::Goals() == uGoals + 1);
            CHECK(Credits(uRebel) == fBalance);
            const float fRaise = i ? 1.0f : 30001.0f;
            GalacticEconomy::AdjustCredits((int)uRebel, fRaise);
            fBalance += fRaise;
            Step(1);
        }
        CHECK(Credits(uRebel) == fBalance + 10000.0f * (float)uSteps);
        REQUIRE(GalacticStory::Goals() == uGoals + 2);
        CHECK(std::string(GalacticStory::GoalAt(0).acTag) == sName + "RANDOM_TRIGGER_" + std::to_string(uSteps));
        CHECK_FALSE(GalacticStory::GoalAt(0).bOffered);
        CHECK(std::string(GalacticStory::GoalAt(1).acTag) == sName + "RANDOM_TRIGGER_0");
        CHECK(GalacticStory::GoalAt(1).bOffered);
        CHECK_FALSE(RandomPlot(sName));
        CHECK(GalacticStory::Plots() == uPlots);
    }
    CHECK((abSeen[2] || abSeen[3]));
}

TEST_CASE_NAMED(FGalacticStoryRandomRich, "Unit::GalacticStory::a credits goal stays a whole number at any balance", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteAsker(kOverlay);
    kOverlay.Write("GameConstants.xml", Constants(kOverlay, {{"Triggers", "STORY_ACCUMULATE"}, {"Rewards", "CREDITS"}}));
    for (const float fBalance : {2147480000.0f, 1.0e30f, -1.0e30f})
    {
        CAPTURE(fBalance);
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        Step(1);
        GalacticSim::EditPlayer(PlayerOf("Rebel")).fCredits = fBalance;
        Ask();
        REQUIRE(RandomPlot("Random_Plot_0"));
        const std::string sTarget = GalacticStory::Token(StepOf(*RandomPlot("Random_Plot_0"), "0").akParams[0], 0);
        const int iRaise = std::stoi(sTarget) - (fBalance > 0.0f ? 2147000000 : INT_MIN);
        CHECK(iRaise >= 10000);
        CHECK(iRaise <= 30000);
    }
}

TEST_CASE_NAMED(FGalacticStoryRandomOffer, "Unit::GalacticStory::offers wait and can be cancelled", "[EngineFilter]")
{
    Overlay kOverlay;
    WriteAsker(kOverlay);
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const int iRebel = (int)PlayerOf("Rebel");
    Step(1);
    const unsigned int uPlots = GalacticStory::Plots();
    REQUIRE(GalacticClock::PauseCount() == 0);
    Ask();
    REQUIRE(GalacticStory::PendingOffer());
    const unsigned int uSerial = GalacticStory::PendingOffer()->uSerial;
    CHECK(GalacticClock::PauseCount() == 1);
    CHECK_FALSE(GalacticStory::OpenedWindow());
    CHECK(GalacticStory::QuietGoals() == 0);
    Ask();
    CHECK(Logged("makes no plot, an offer waits: Random_Plot_0") == 1);
    CHECK(GalacticStory::Plots() == uPlots + 1);
    CHECK(GalacticStory::Goals() == 1);
    CHECK(GalacticClock::PauseCount() == 1);
    const unsigned int uFrame = GalacticClock::ModeFrame();
    const unsigned int uDraws = GalacticRandom::Draws();
    AnswerStory(uSerial + 1, true, iRebel);
    AnswerStory(uSerial, false, (int)PlayerOf("Empire"));
    AnswerStory(uSerial, false, -1);
    CHECK(Logged("refused, no such offer") == 1);
    CHECK(Logged("its orders do not come as commands") == 2);
    CHECK(GalacticStory::PendingOffer());
    CHECK(GalacticClock::PauseCount() == 1);
    CHECK(GalacticClock::ModeFrame() == uFrame);
    CHECK(GalacticRandom::Draws() == uDraws);
    REQUIRE(GalacticStory::AnswerOffer(iRebel, uSerial, false));
    CHECK(GalacticRandom::Draws() > uDraws);
    CHECK_FALSE(GalacticStory::PendingOffer());
    CHECK_FALSE(GalacticStory::OpenedWindow());
    CHECK(GalacticClock::PauseCount() == 0);
    CHECK_FALSE(RandomPlot("Random_Plot_0"));
    CHECK(GalacticStory::Plots() == uPlots);
    CHECK(GalacticStory::Goals() == 1);
    Step(5);
    CHECK(GalacticClock::ModeFrame() == uFrame + 5);
    AnswerStory(uSerial, true, iRebel);
    CHECK(Logged("refused, no such offer") == 2);
    CHECK(GalacticClock::PauseCount() == 0);
}

void CheckOffers(unsigned int uFilePlots)
{
    REQUIRE(GalacticStory::Plots() == uFilePlots);
    unsigned int uMoved = 0;
    for (unsigned int i = 0; i < 4; ++i)
    {
        const std::string sName = "Random_Plot_" + std::to_string(i);
        CAPTURE(sName);
        Ask();
        REQUIRE(GalacticStory::PendingOffer());
        uMoved += sName == GalacticStory::PlotAt(uFilePlots).acName ? 0 : 1;
        const GalacticStory::Goal* const pGoal = GalacticStory::FindGoal(GalacticStory::PendingOffer()->uGoal);
        REQUIRE(pGoal);
        CHECK(sName == pGoal->acDialog);
        CHECK(pGoal->bGenerated);
        CHECK(pGoal->iChapter == 0);
        REQUIRE(GalacticStory::AnswerOffer(GalacticSim::Local(), GalacticStory::PendingOffer()->uSerial, false));
        CHECK(Logged("galactic story offer: " + sName + " cancelled") == 1);
        CHECK_FALSE(RandomPlot(sName));
        CHECK(GalacticStory::Plots() == uFilePlots);
    }
    CHECK(uMoved > 0);
}

TEST_CASE_NAMED(FGalacticStoryOfferGoal, "Unit::GalacticStory::an offer finds its goal beside other plots", "[EngineFilter]")
{
    {
        Overlay kOverlay;
        WriteAsker(kOverlay);
        StoryLog kLog;
        Conquest kConquest(kpcGateways, true);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        CheckOffers(4);
    }
    Overlay kOverlay;
    const std::vector<std::string> kFactions = {"Rebel", "Empire", "Underworld"};
    for (const std::string& sFaction : kFactions)
    {
        const std::string sPlot = "Story_Test_" + sFaction + ".xml";
        kOverlay.Write((sFaction + ".xml").c_str(), Story(Tag("Active_Plot", sPlot)));
        kOverlay.Write(sPlot.c_str(), Story(Event("ASK", "STORY_FLAG", sFaction == "Rebel" ? "GO" : "NEVER",
                                                  Tag("Event_Param2", "1") + Tag("Event_Param3", "EQUAL_TO") +
                                                      Reward("RANDOM_STORY") + Tag("Perpetual", "Yes"))));
    }
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    for (const std::string& sFaction : kFactions)
    {
        kConquest.Story(sFaction.c_str(), (sFaction + ".xml").c_str());
    }
    kConquest.Begin();
    CheckOffers(3);
}

TEST_CASE_NAMED(FGalacticStoryNoDialogs, "Unit::GalacticStory::stopped dialogs never hold the clock again", "[EngineFilter]")
{
    for (const bool bOffer : {true, false})
    {
        CAPTURE(bOffer);
        Overlay kOverlay;
        WriteOne(kOverlay, Event("ASK", "STORY_FLAG", "GO",
                                 Tag("Event_Param2", "1") + Tag("Event_Param3", "EQUAL_TO") + Reward("RANDOM_STORY") +
                                     Tag("Perpetual", "Yes")) +
                               Event("TELL", "STORY_FLAG", "TALK",
                                     Tag("Event_Param2", "1") + Tag("Event_Param3", "EQUAL_TO") +
                                         Tag("Story_Dialog", "Nothing") + Tag("Story_Chapter", "1") +
                                         Tag("Perpetual", "Yes")));
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        const int iRebel = (int)PlayerOf("Rebel");
        Step(1);
        REQUIRE(GalacticStory::SetFlag(bOffer ? "GO" : "TALK", 1));
        Step(1);
        REQUIRE((bOffer ? GalacticStory::PendingOffer() != 0 : GalacticStory::OpenedWindow() != 0));
        REQUIRE(GalacticClock::PauseCount() == 1);
        Command(GalacticSim::kCmdStoryNoDialogs, 0, (int)PlayerOf("Empire"));
        CHECK(GalacticClock::PauseCount() == 1);
        Command(GalacticSim::kCmdStoryNoDialogs, 0, iRebel);
        CHECK(GalacticClock::PauseCount() == 0);
        REQUIRE(GalacticStory::SetFlag("GO", 1));
        REQUIRE(GalacticStory::SetFlag("TALK", 1));
        const unsigned int uFrame = GalacticClock::ModeFrame();
        const size_t uLines = skLines.size();
        Step(300);
        CHECK(GalacticClock::ModeFrame() == uFrame + 300);
        CHECK(GalacticClock::PauseCount() == 0);
        CHECK_FALSE(GalacticStory::PendingOffer());
        CHECK_FALSE(GalacticStory::OpenedWindow());
        CHECK(GalacticStory::HasGoal(iRebel));
        CHECK_FALSE(GalacticStory::OpenWindow(iRebel));
        CHECK(skLines.size() - uLines < 200);
    }
}

TEST_CASE_NAMED(FGalacticStoryRandomBad, "Unit::GalacticStory::bad random constants drop the plot", "[EngineFilter]")
{
    const std::vector<std::pair<std::string, std::string>> kBad = {
        {"Triggers", ""},          {"Triggers", "STORY_ENTER STORY_NONSENSE"},
        {"Rewards", ""},           {"Rebel_Construction", ""},
        {"Rebel_Destroy", "No_Such_Type"}, {"Max_Triggers", "0"},
        {"Max_Triggers", "17"},    {"Max_Triggers", "many"}};
    for (const auto& kChange : kBad)
    {
        CAPTURE(kChange.first);
        CAPTURE(kChange.second);
        Overlay kOverlay;
        WriteAsker(kOverlay);
        kOverlay.Write("GameConstants.xml", Constants(kOverlay, {kChange}));
        StoryLog kLog;
        Conquest kConquest(kpcGateways);
        kConquest.Story("Rebel", "Test_Plots.xml");
        kConquest.Begin();
        CHECK(Logged("no random plots") == 1);
        const unsigned int uPlots = GalacticStory::Plots();
        Ask();
        CHECK(Logged("its constants were refused") == 1);
        CHECK(GalacticStory::Plots() == uPlots);
        CHECK(GalacticStory::Goals() == 0);
        const unsigned int uFrame = GalacticClock::ModeFrame();
        Step(5);
        CHECK(GalacticClock::ModeFrame() == uFrame + 5);
    }
    Overlay kOverlay;
    WriteAsker(kOverlay);
    kOverlay.Write("GameConstants.xml", Constants(kOverlay, {{"Triggers", "STORY_ACCUMULATE"}, {"Rewards", "BUILDABLE_UNIT"}}));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    const unsigned int uPlots = GalacticStory::Plots();
    Ask();
    CHECK(CheckShape("Random_Plot_0") == GalacticStory::kRewardBuildable);
    AnswerStory(GalacticStory::PendingOffer()->uSerial, false, GalacticSim::Local());
    Ask();
    CHECK(Logged("random plot Random_Plot_1: no reward in 100 tries, dropped") == 1);
    CHECK_FALSE(GalacticStory::PendingOffer());
    CHECK(GalacticStory::Plots() == uPlots);
    CHECK_FALSE(GalacticClock::Paused());
}

TEST_CASE_NAMED(FGalacticStoryIntro, "Unit::GalacticStory::the intro holds the clock once and gives it back", "[EngineFilter]")
{
    Conquest kConquest(kpcGateways, true);
    kConquest.Begin();
    const int iRebel = (int)PlayerOf("Rebel");
    Step(1);
    CHECK_FALSE(GalacticStory::OpenedWindow());
    Step(1);
    REQUIRE(GalacticStory::OpenedWindow());
    const unsigned int uSerial = GalacticStory::OpenedWindow()->uSerial;
    CHECK(GalacticClock::PauseCount() == 1);
    CHECK_FALSE(GalacticClock::UserPaused());
    REQUIRE(GalacticStory::Goals() == 1);
    CHECK(std::string(GalacticStory::GoalAt(0).acTag) == "Intro_Tag");
    CHECK(GalacticStory::GoalAt(0).iChapter == 8);
    const unsigned int uFrame = GalacticClock::ModeFrame();
    Step(10);
    CHECK(GalacticClock::ModeFrame() == uFrame);
    Command(GalacticSim::kCmdStoryClosed, uSerial + 1, iRebel);
    Command(GalacticSim::kCmdStoryClosed, uSerial, (int)PlayerOf("Empire"));
    Command(GalacticSim::kCmdStoryOpen, 0, iRebel);
    REQUIRE(GalacticStory::OpenedWindow());
    CHECK(GalacticStory::OpenedWindow()->uSerial == uSerial);
    CHECK(GalacticClock::PauseCount() == 1);
    CHECK(GalacticClock::ModeFrame() == uFrame);
    Command(GalacticSim::kCmdStoryClosed, uSerial, iRebel);
    CHECK_FALSE(GalacticStory::OpenedWindow());
    CHECK(GalacticClock::PauseCount() == 0);
    const unsigned int uReleased = GalacticClock::ModeFrame();
    Step(10);
    CHECK(GalacticClock::ModeFrame() == uReleased + 10);
}

TEST_CASE_NAMED(FGalacticStoryRead, "Unit::GalacticStory::read goals leave the list only with an empty authored tag", "[EngineFilter]")
{
    Overlay kOverlay;
    const std::string sDialog = Tag("Story_Dialog", "Dialog_Expansion_GC_Solo") + Tag("Story_Chapter", "8");
    WriteOne(kOverlay, Event("TAGGED", "STORY_TECH_LEVEL", "12", sDialog + Tag("Story_Tag", "Intro_Tag")) +
                           Event("PLAIN", "STORY_TECH_LEVEL", "13", sDialog) +
                           Event("QUIET", "STORY_TECH_LEVEL", "11", sDialog + Tag("Story_Dialog_Popup", "False")));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    const int iRebel = (int)PlayerOf("Rebel");
    Step(1);
    Command(GalacticSim::kCmdStoryOpen, 0, iRebel);
    CHECK_FALSE(GalacticStory::OpenedWindow());
    Tell(11);
    CHECK_FALSE(GalacticStory::OpenedWindow());
    CHECK(GalacticStory::QuietGoals() == 1);
    Command(GalacticSim::kCmdStoryRead, GalacticStory::GoalAt(0).uSerial, iRebel);
    CHECK_FALSE(GalacticStory::GoalAt(0).bRead);
    Tell(12);
    REQUIRE(GalacticStory::OpenedWindow());
    const unsigned int uWindow = GalacticStory::OpenedWindow()->uSerial;
    Tell(13);
    CHECK(GalacticStory::OpenedWindow()->uSerial == uWindow);
    CHECK(GalacticClock::PauseCount() == 1);
    REQUIRE(GalacticStory::Goals() == 3);
    CHECK(std::string(GalacticStory::GoalAt(0).acTag) == "Dialog_Expansion_GC_Solo_8");
    Command(GalacticSim::kCmdStoryRead, GalacticStory::GoalAt(0).uSerial, iRebel);
    Command(GalacticSim::kCmdStoryRead, GalacticStory::GoalAt(1).uSerial, iRebel);
    Command(GalacticSim::kCmdStoryClosed, uWindow, iRebel);
    REQUIRE(GalacticStory::Goals() == 2);
    CHECK(std::string(GalacticStory::GoalAt(0).acTag) == "Intro_Tag");
    CHECK(GalacticStory::GoalAt(0).bRead);
    CHECK_FALSE(GalacticStory::GoalAt(1).bRead);
    Command(GalacticSim::kCmdStoryOpen, 0, iRebel);
    REQUIRE(GalacticStory::OpenedWindow());
    Command(GalacticSim::kCmdStoryRead, GalacticStory::GoalAt(1).uSerial, iRebel);
    Command(GalacticSim::kCmdStoryClosed, GalacticStory::OpenedWindow()->uSerial, iRebel);
    REQUIRE(GalacticStory::Goals() == 1);
    CHECK(std::string(GalacticStory::GoalAt(0).acTag) == "Intro_Tag");
}

TEST_CASE_NAMED(FGalacticStoryOthers, "Unit::GalacticStory::goals of computer players reach the local player", "[EngineFilter]")
{
    Overlay kOverlay;
    const std::string sDialog = Tag("Story_Dialog", "Dialog_Expansion_GC_Solo") + Tag("Story_Chapter", "8");
    WriteOne(kOverlay, Event("QUIET", "STORY_TECH_LEVEL", "11", sDialog + Tag("Story_Dialog_Popup", "False")) +
                           Event("POPUP", "STORY_TECH_LEVEL", "12", sDialog));
    Conquest kConquest(kpcGateways);
    kConquest.Story("Empire", "Test_Plots.xml");
    kConquest.Begin();
    const int iRebel = (int)PlayerOf("Rebel");
    const int iEmpire = (int)PlayerOf("Empire");
    REQUIRE(GalacticSim::Local() == iRebel);
    Step(1);
    CHECK_FALSE(GalacticStory::HasGoal(iRebel));
    GalacticStory::TechChanged(iEmpire, 11);
    CHECK(GalacticStory::QuietGoals() == 1);
    CHECK(GalacticStory::HasGoal(iRebel));
    CHECK_FALSE(GalacticStory::OpenedWindow());
    GalacticStory::TechChanged(iEmpire, 12);
    REQUIRE(GalacticStory::OpenedWindow());
    REQUIRE(GalacticStory::Goals() == 2);
    CHECK(GalacticStory::GoalAt(0).iPlayer == iEmpire);
    Command(GalacticSim::kCmdStoryRead, GalacticStory::GoalAt(0).uSerial, iRebel);
    CHECK(GalacticStory::GoalAt(0).bRead);
    Command(GalacticSim::kCmdStoryClosed, GalacticStory::OpenedWindow()->uSerial, iRebel);
    CHECK_FALSE(GalacticStory::OpenedWindow());
    CHECK(GalacticStory::Goals() == 1);
}

TEST_CASE_NAMED(FGalacticStoryObjectives, "Unit::GalacticStory::objectives follow the first match rules", "[EngineFilter]")
{
    Overlay kOverlay;
    std::string sMany;
    for (int i = 0; i < 65; ++i)
    {
        sMany += Event("MANY_" + std::to_string(i), "STORY_TECH_LEVEL", "40", Reward("ADD_OBJECTIVE", "FULL"));
    }
    const std::string sGoal = Tag("Story_Dialog", "Dialog_Expansion_GC_Solo") + Tag("Story_Chapter", "8") +
                              Tag("Story_Dialog_Popup", "False");
    WriteOne(kOverlay,
             At(10, "ADD_OBJECTIVE", "ONE") + At(11, "ADD_OBJECTIVE", "TWO") + At(12, "ADD_OBJECTIVE", "ONE") +
                 At(13, "OBJECTIVE_COMPLETE", "ONE") + At(14, "OBJECTIVE_FAILED", "ONE") +
                 At(15, "UPDATE_OBJECTIVE", "ONE", "NEW") + At(16, "OBJECTIVE_COMPLETE", "ONE") +
                 At(17, "OBJECTIVE_FAILED", "two") + At(18, "REMOVE_OBJECTIVE", "GONE") + At(19, "ADD_OBJECTIVE", "") +
                 At(20, "UPDATE_OBJECTIVE", "NEW") + At(21, "REMOVE_OBJECTIVE", "ONE") + At(22, "ADD_OBJECTIVE", "FOUR") +
                 At(23, "ENABLE_OBJECTIVE_DISPLAY", "0") + At(24, "ENABLE_OBJECTIVE_DISPLAY", "") +
                 At(25, "ENABLE_OBJECTIVE_DISPLAY", "off") + At(26, "REMOVE_ALL_OBJECTIVES", "") +
                 At(27, "ADD_OBJECTIVE", "FIVE") + sMany +
                 Event("OLD", "STORY_TECH_LEVEL", "30", sGoal + Tag("Story_Tag", "Same")) +
                 Event("NEWER", "STORY_TECH_LEVEL", "31", sGoal + Tag("Story_Tag", "Same")) +
                 At(32, "STORY_GOAL_COMPLETED", "same") + At(33, "STORY_GOAL_COMPLETED", "Same"));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    const int iRebel = (int)PlayerOf("Rebel");
    const auto fnList = []() {
        std::string sList;
        for (unsigned int i = 0; i < GalacticStory::Objectives(); ++i)
        {
            const GalacticStory::Objective& k = GalacticStory::ObjectiveAt(i);
            sList += std::string(i ? " " : "") + k.acText + std::to_string(k.uNumber) + "ocf"[k.uStatus];
        }
        return sList;
    };
    int iNext = 10;
    const auto fnTold = [&](int iLevel) {
        for (; iNext <= iLevel; ++iNext)
        {
            Tell(iNext);
        }
        return fnList();
    };
    CHECK(fnTold(12) == "ONE1o TWO2o ONE3o");
    CHECK(fnTold(13) == "ONE1c TWO2o ONE3o");
    CHECK(fnTold(14) == "ONE1f TWO2o ONE3o");
    CHECK(fnTold(15) == "NEW1o TWO2o ONE3o");
    CHECK(fnTold(16) == "NEW1o TWO2o ONE3c");
    CHECK(fnTold(20) == "NEW1o TWO2o ONE3c");
    CHECK(Logged("finds no objective two") == 1);
    CHECK(Logged("finds no objective GONE") == 1);
    CHECK(Logged("names no objective") == 2);
    CHECK(fnTold(21) == "NEW1o TWO2o");
    CHECK(fnTold(22) == "NEW1o TWO2o FOUR4o");
    CHECK(GalacticStory::ObjectiveAt(0).iPlayer == iRebel);
    fnTold(23);
    CHECK(GalacticStory::ObjectivesHidden(iRebel));
    CHECK_FALSE(GalacticStory::ObjectivesHidden((int)PlayerOf("Empire")));
    fnTold(24);
    CHECK_FALSE(GalacticStory::ObjectivesHidden(iRebel));
    fnTold(25);
    CHECK_FALSE(GalacticStory::ObjectivesHidden(iRebel));
    CHECK(Logged("objective display refused") == 1);
    CHECK(fnTold(26) == "");
    CHECK(fnTold(27) == "FIVE5o");
    fnTold(33);
    REQUIRE(GalacticStory::Goals() == 2);
    CHECK(GalacticStory::GoalAt(0).bCompleted);
    CHECK_FALSE(GalacticStory::GoalAt(1).bCompleted);
    Tell(40);
    CHECK(GalacticStory::Objectives() == GalacticStory::kMaxObjectives);
    CHECK(GalacticStory::ObjectiveAt(63).uNumber == 68);
    CHECK(Logged("the objective table is full") == 2);
    CHECK_FALSE(GalacticClock::Paused());
}

TEST_CASE_NAMED(FGalacticStoryTexts, "Unit::GalacticStory::screen text requests are checked at load", "[EngineFilter]")
{
    Overlay kOverlay;
    std::string sEvents;
    const auto fnAdd = [&](int iLevel, const std::vector<std::string>& kParams) {
        std::string sParams;
        for (size_t i = 0; i < kParams.size(); ++i)
        {
            sParams += Tag("Reward_Param" + std::to_string(i + 1), kParams[i]);
        }
        sEvents += Event("AT_" + std::to_string(iLevel), "STORY_TECH_LEVEL", std::to_string(iLevel),
                         Tag("Reward_Type", "SCREEN_TEXT") + sParams);
    };
    fnAdd(10, {"PLAIN"});
    fnAdd(11, {"STAYS", "-1", "Corellian_Corvette", "", "0", "300 -5 7.9", "hint"});
    fnAdd(12, {"ZERO", "0", "", "", "", "", "SYSTEM"});
    fnAdd(13, {"MINUS", "-2", "", "", "", "1 2", "Task"});
    fnAdd(14, {"STAYS", "3.5", "", "0", "", "", "Other"});
    fnAdd(15, {"NAN", "NaN"});
    fnAdd(16, {"LONG", "1e9"});
    fnAdd(17, {"ENDLESS", "inf"});
    fnAdd(18, {""});
    fnAdd(19, {"WORD", "nil"});
    WriteOne(kOverlay, sEvents);
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    CHECK(Logged("its seconds are out of range") == 3);
    CHECK(Logged("it names no text") == 1);
    CHECK(Logged("colour ignored") == 1);
    const auto fnTold = [](int iLevel) -> const GalacticStory::TextRequest& {
        const unsigned int uSerial = GalacticStory::TextSerial();
        Tell(iLevel);
        REQUIRE(GalacticStory::TextSerial() == uSerial + 1);
        return *GalacticStory::TextAt(uSerial + 1);
    };
    const GalacticStory::TextRequest& kPlain = fnTold(10);
    CHECK(std::string(kPlain.acText) == "PLAIN");
    CHECK(kPlain.fSeconds == 5.0f);
    CHECK(kPlain.bTeletype);
    CHECK_FALSE(kPlain.bStays);
    CHECK_FALSE(kPlain.bRemove);
    CHECK_FALSE(kPlain.bColour);
    CHECK(kPlain.uStyle == GalacticStory::kTextSpeech);
    const GalacticStory::TextRequest& kStays = fnTold(11);
    CHECK(kStays.bStays);
    CHECK_FALSE(kStays.bRemove);
    CHECK_FALSE(kStays.bTeletype);
    CHECK(std::string(kStays.acVariable) == "Corellian_Corvette");
    CHECK(kStays.uRgba == 0x2CFB07FFu);
    CHECK(kStays.uStyle == GalacticStory::kTextHint);
    const GalacticStory::TextRequest& kZero = fnTold(12);
    CHECK(kZero.bRemove);
    CHECK(kZero.uStyle == GalacticStory::kTextSystem);
    const GalacticStory::TextRequest& kMinus = fnTold(13);
    CHECK(kMinus.bRemove);
    CHECK_FALSE(kMinus.bColour);
    CHECK(kMinus.uStyle == GalacticStory::kTextTask);
    const GalacticStory::TextRequest& kFourth = fnTold(14);
    CHECK(kFourth.bRemove);
    CHECK(kFourth.fSeconds == 3.5f);
    CHECK(kFourth.uStyle == GalacticStory::kTextSpeech);
    Tell(18);
    CHECK(GalacticStory::TextSerial() == 5);
    CHECK(fnTold(19).bRemove);
}

TEST_CASE_NAMED(FGalacticStoryScripts, "Unit::GalacticStory::dialog scripts are read within their limits", "[EngineFilter]")
{
    Overlay kOverlay;
    const std::string sDialog = Tag("Story_Dialog", "Broken") + Tag("Story_Chapter", "1") + Tag("Story_Tag", "Broken_Tag");
    kOverlay.Write("Broken.txt", "[CHAPTER 1]\nTITLE A\nTEXT B\n[CHAPTER 2]\nTEXT C\nSHOUT D\n", "Scripts/Story");
    WriteOne(kOverlay, Event("BROKEN", "STORY_TECH_LEVEL", "10", sDialog));
    StoryLog kLog;
    Conquest kConquest(kpcGateways);
    kConquest.Story("Rebel", "Test_Plots.xml");
    kConquest.Begin();
    Step(1);
    std::vector<GalacticStory::Chapter> kChapters(1);
    GalacticStory::Chapter& kRead = kChapters[0];
    const auto fnParse = [&](const std::string& sText, int iChapter) {
        return GalacticStory::ParseDialog("memory", sText.data(), sText.size(), iChapter, &kRead);
    };

    REQUIRE(GalacticStory::LoadDialog("Dialog_Expansion_GC_Solo", 8, &kRead));
    REQUIRE(kRead.uSteps == 15);
    CHECK(kRead.akSteps[0].uKind == GalacticStory::kStepTitle);
    CHECK(std::string(kRead.akSteps[0].acName) == "TEXT_STORY_TRANSMISSION_17");
    CHECK(kRead.akSteps[1].uKind == GalacticStory::kStepWait);
    CHECK(kRead.akSteps[1].iValue == 500);
    CHECK(kRead.akSteps[3].uRgba == 0xFFFFFFB0u);
    CHECK(std::string(kRead.akSteps[4].acName) == "TEXT_CAMPAIGN_SINGLE_27");
    CHECK(std::string(kRead.akSteps[5].acName) == "TEXT_CAMPAIGN_SINGLE_27_INTRO_U");
    CHECK(kRead.akSteps[7].uRgba == 0xFF1827FFu);
    CHECK(kRead.akSteps[14].uKind == GalacticStory::kStepExtraText);

    std::string sChapters;
    for (int i = 0; i < 129; ++i)
    {
        sChapters += "[CHAPTER " + std::to_string(i) + "]\nTEXT T" + std::to_string(i) + "\n";
    }
    CHECK(fnParse(sChapters, 127));
    CHECK(std::string(kRead.akSteps[0].acName) == "T127");
    CHECK_FALSE(fnParse(sChapters, 128));
    CHECK_FALSE(kRead.bFailed);
    CHECK(Logged("more than 128 chapters") == 2);
    CHECK(Logged("chapter 128 is missing") == 1);

    std::string sSteps = "[CHAPTER 0]\n";
    for (int i = 0; i < 258; ++i)
    {
        sSteps += "TEXT T" + std::to_string(i) + "\n";
    }
    CHECK(fnParse(sSteps, 0));
    CHECK(kRead.uSteps == 256);
    CHECK(std::string(kRead.akSteps[255].acName) == "T255");
    CHECK(Logged("more than 256 steps") == 1);

    CHECK(fnParse("[CHAPTER 3] TEXTCOLOR 300 -5 7\nNEWLINE 33 WAIT 700000 WAIT SPEECH # SHOUT\nTEXTCOLOR 1 2 3 4\n", 3));
    REQUIRE(kRead.uSteps == 5);
    CHECK(kRead.akSteps[0].uRgba == 0xFF0007FFu);
    CHECK(kRead.akSteps[1].iValue == 32);
    CHECK(kRead.akSteps[2].iValue == 600000);
    CHECK(kRead.akSteps[3].iValue == 0);
    CHECK(kRead.akSteps[4].uRgba == 0x01020304u);

    CHECK(fnParse("[CHAPTER 0]\nPAUSE 1\nANIM 2\nLOADCINEMATIC Name\nHIDECINEMATIC 1\nWAIT_SPEECH\nTEXT LAST\n", 0));
    REQUIRE(kRead.uSteps == 6);
    CHECK(kRead.akSteps[0].uKind == GalacticStory::kStepPause);
    CHECK(kRead.akSteps[1].iValue == 2);
    CHECK(std::string(kRead.akSteps[2].acName) == "Name");
    CHECK(kRead.akSteps[4].uKind == GalacticStory::kStepWaitSpeech);
    CHECK(std::string(kRead.akSteps[5].acName) == "LAST");

    const int iRebel = (int)PlayerOf("Rebel");
    Tell(10);
    REQUIRE(GalacticStory::OpenedWindow());
    REQUIRE(GalacticStory::Goals() == 1);
    const GalacticStory::Goal& kGoal = GalacticStory::GoalAt(0);
    CHECK_FALSE(GalacticStory::LoadDialog(kGoal.acDialog, kGoal.iChapter, &kRead));
    CHECK(kRead.bFailed);
    CHECK(kRead.uSteps == 0);
    CHECK(Logged("Broken.txt: unknown word SHOUT in row 6, the whole script fails") == 1);
    CHECK(std::string(GalacticStory::GoalLine(kGoal, kRead)) == "Broken_Tag");
    CHECK(GalacticClock::PauseCount() == 1);
    Command(GalacticSim::kCmdStoryClosed, GalacticStory::OpenedWindow()->uSerial, iRebel);
    CHECK(GalacticClock::PauseCount() == 0);
    CHECK_FALSE(GalacticStory::LoadDialog("No_Such_Dialog", 0, &kRead));
    CHECK(Logged("No_Such_Dialog.txt: the file is missing") == 1);
    CHECK_FALSE(GalacticStory::LoadDialog("..\\..\\Secret", 0, &kRead));
}
