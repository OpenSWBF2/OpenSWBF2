#include "unit/galactic_testing.h"

#define NOMINMAX
#include <windows.h>

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <set>
#include <vector>

#include "Battlefront2/Platform/Pc/pcProgress.h"
#include "Battlefront2/Source/FocLua.h"
#include "Battlefront2/Source/FocLuaContrast.h"
#include "Battlefront2/Source/FocLuaFreeStore.h"
#include "Battlefront2/Source/FocLuaPlans.h"
#include "Battlefront2/Source/FocLuaScoring.h"
#include "Battlefront2/Source/FocLuaStory.h"
#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticVictory.h"

using namespace GalacticTesting;

namespace
{
typedef std::chrono::steady_clock Clock;

enum Part
{
    kPartClock,
    kPartRandom,
    kPartPlayers,
    kPartPlanets,
    kPartObjects,
    kPartFleets,
    kPartQueues,
    kPartGoals,
    kPartTasks,
    kPartBudgets,
    kPartScripts,
    kParts
};

const char* const kapcParts[kParts] = {"clock", "random", "players", "planets", "objects", "fleets",
                                       "queues", "goals",  "tasks",   "budgets", "scripts"};

class Hash
{
public:
    void Add(unsigned int uValue)
    {
        for (unsigned int i = 0; i < 4; ++i)
        {
            m_ulValue = (m_ulValue ^ ((uValue >> (8 * i)) & 0xFF)) * 1099511628211ull;
        }
    }

    void Add(int iValue)
    {
        Add((unsigned int)iValue);
    }

    void Add(bool bValue)
    {
        Add(bValue ? 1u : 0u);
    }

    void Add(float fValue)
    {
        unsigned int uBits = 0;
        static_assert(sizeof(uBits) == sizeof(fValue), "a float is 32 bits");
        memcpy(&uBits, &fValue, sizeof(uBits));
        Add(uBits);
    }

    void AddType(FocDatabase::Object uType)
    {
        for (const char* pc = uType != FocDatabase::kNone ? FocDatabase::Name(uType) : "-"; *pc; ++pc)
        {
            Add((unsigned int)(unsigned char)*pc);
        }
    }

    void Add(unsigned long long ulValue)
    {
        Add((unsigned int)ulValue);
        Add((unsigned int)(ulValue >> 32));
    }

    unsigned long long Value() const
    {
        return m_ulValue;
    }

private:
    unsigned long long m_ulValue = 14695981039346656037ull;
};

struct Print
{
    unsigned int uFrame;
    unsigned long long aulParts[kParts];

    unsigned long long Total() const
    {
        Hash kHash;
        for (unsigned int i = 0; i < kParts; ++i)
        {
            kHash.Add(aulParts[i]);
        }
        return kHash.Value();
    }
};

enum Goods
{
    kStructure,
    kStation,
    kUnit,
    kTech,
    kGoods
};

const char* const kapcGoods[kGoods] = {"structures", "station levels", "units", "tech"};

struct Evidence
{
    std::set<unsigned int> akBought[kGoods];
    unsigned int auFinished[kGoods];
    std::set<FocDatabase::Object> kTypes;
    std::set<unsigned int> kGoals;
    unsigned int uGoalChange;
    unsigned int uLongestStill;
    unsigned int uLastChange;
    int iFirstTech;
    int iTech;
    float fLeast;
    float fMost;
    std::set<unsigned int> kSeen;
    unsigned int uLastNew;
    unsigned int uLongestNew;
    unsigned int uLongestFrom;
    std::string sLongest;
};

struct Goals
{
    unsigned int uStarted;
    unsigned int uWon;
    unsigned int uLost;
};

struct Front
{
    unsigned int auWon[2];
    unsigned int auLost[2];
    unsigned int uUnits;
    std::map<std::string, unsigned int> kTaken;
    std::map<std::string, unsigned int> kGiven;
    std::map<std::string, unsigned int> kCovert;
    std::map<std::string, Goals> kGoals;
};

struct Stall
{
    unsigned int uFrame;
    double dWall;
    double dProcess;
    long long iStep;
    const char* pcStep;
};

struct Peak
{
    const char* pcName;
    unsigned int uPeak;
    unsigned int uLimit;
};

struct Slow
{
    unsigned int uFrame;
    long long iTotal;
    long long iStep;
    const char* pcStep;
};

struct Report
{
    std::vector<Print> kPrints;
    std::map<std::string, long long> kSteps;
    std::map<std::string, std::pair<unsigned int, long long>> kWorst;
    std::vector<Slow> kSlow;
    Slow kTick850;
    std::vector<long long> kCycles;
    std::vector<Peak> kPeaks;
    Evidence akPlayers[FocCampaign::kMaxPlayers];
    std::set<unsigned int> kObjects;
    int aiStation[FocCampaign::kMaxPlanets];
    unsigned int auClosed[FocLua::kShares];
    unsigned int uTicks;
    long long iTotal;
    std::map<std::string, Front> kFronts;
    std::vector<std::string> kEvents;
    std::vector<std::string> kFull;
    std::vector<Stall> kStalls;
    std::set<unsigned int> kBattles;
    unsigned int uStopped;
    int iHeldBefore;
};

Report* spReport;
bool sbRecorded;
const char* spcStep;
Clock::time_point skStepStart;
std::map<const char*, long long> skTick;

bool IsAi(int iPlayer)
{
    return GalacticAiData::TypeOf(iPlayer) != GalacticAiData::kNone;
}

Goods GoodsOf(FocDatabase::Object uType)
{
    GalacticProduction::Domain eDomain;
    if (GalacticProduction::IsTech(uType))
    {
        return kTech;
    }
    if (GalacticProduction::TypeDomain(uType, &eDomain) && eDomain == GalacticProduction::kSpace &&
        FocDatabase::GetInt(uType, "Base_Level", 0) > 0)
    {
        return kStation;
    }
    return GalacticAiSelect::Structure(uType) ? kStructure : kUnit;
}

void Top(const char* pcName, unsigned int uValue, unsigned int uLimit)
{
    for (Peak& kPeak : spReport->kPeaks)
    {
        if (strcmp(kPeak.pcName, pcName) == 0)
        {
            kPeak.uPeak = std::max(kPeak.uPeak, uValue);
            return;
        }
    }
    spReport->kPeaks.push_back({pcName, uValue, uLimit});
}

Print Fingerprint()
{
    Hash akHash[kParts];
    akHash[kPartClock].Add(GalacticClock::SyncFrame());
    akHash[kPartClock].Add(GalacticClock::ModeFrame());
    akHash[kPartRandom].Add(GalacticRandom::State());
    akHash[kPartRandom].Add(GalacticRandom::Draws());
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player(i);
        akHash[kPartPlayers].Add(kPlayer.fCredits);
        akHash[kPartPlayers].Add(kPlayer.iTech);
        akHash[kPartPlayers].Add(kPlayer.iMaxTech);
    }
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        Hash& kHash = akHash[kPartPlanets];
        kHash.Add(kPlanet.iOwner);
        kHash.Add(kPlanet.iControlPlayer);
        kHash.Add(kPlanet.fControl);
        kHash.Add(kPlanet.fGoal);
        kHash.Add(kPlanet.bDestroyed);
        kHash.Add(kPlanet.fBlackMarket);
        kHash.Add(kPlanet.fPolitical);
        kHash.AddType(kPlanet.uStation);
        kHash.Add(kPlanet.iStationOwner);
        kHash.Add(kPlanet.iStationLevel);
        kHash.Add(kPlanet.iBaseOwner);
        for (int d = 0; d < GalacticProduction::kDomains; ++d)
        {
            unsigned int uCount = 0;
            const GalacticProduction::Entry* const pQueue =
                GalacticProduction::Queue(i, (GalacticProduction::Domain)d, &uCount);
            akHash[kPartQueues].Add(uCount);
            for (unsigned int q = 0; q < uCount; ++q)
            {
                akHash[kPartQueues].Add(pQueue[q].uSerial);
                akHash[kPartQueues].AddType(pQueue[q].uType);
                akHash[kPartQueues].Add(pQueue[q].iPlayer);
                akHash[kPartQueues].Add(pQueue[q].fPrice);
                akHash[kPartQueues].Add(pQueue[q].iFull);
                akHash[kPartQueues].Add(pQueue[q].iRemaining);
                akHash[kPartQueues].Add(pQueue[q].bPayAsYouGo);
            }
        }
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive)
        {
            Hash& kHash = akHash[kPartObjects];
            kHash.Add(i);
            kHash.Add(kObject.uSerial);
            kHash.AddType(kObject.uType);
            kHash.AddType(kObject.uCarries);
            kHash.Add(kObject.iOwner);
            kHash.Add(kObject.uPlanet);
            kHash.Add(kObject.uKind);
            kHash.Add(kObject.uFleet);
        }
    }
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (kFleet.bAlive)
        {
            Hash& kHash = akHash[kPartFleets];
            kHash.Add(kFleet.uSerial);
            kHash.Add(kFleet.iOwner);
            kHash.Add(kFleet.uPlanet);
            kHash.Add(kFleet.uSlot);
            kHash.Add(kFleet.bOnLeg);
            kHash.Add(kFleet.uTo);
            kHash.Add(kFleet.iDest);
            kHash.Add(kFleet.uMembers);
            kHash.Add(kFleet.afPos[0]);
            kHash.Add(kFleet.afPos[1]);
            kHash.Add(kFleet.afPos[2]);
        }
    }
    for (int p = 0; p < (int)GalacticSim::Players(); ++p)
    {
        if (!IsAi(p))
        {
            continue;
        }
        for (unsigned int i = 0; i < GalacticAiGoals::Active(p); ++i)
        {
            const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt(p, i);
            Hash& kHash = akHash[kPartGoals];
            kHash.Add(kGoal.uSerial);
            kHash.Add(kGoal.uGoal);
            kHash.Add(kGoal.iTarget);
            kHash.Add(kGoal.uPlan);
            kHash.Add(kGoal.fDesire);
            kHash.Add(kGoal.bRunning);
            kHash.Add(kGoal.bFinished);
            kHash.Add(kGoal.bResult);
            kHash.Add(kGoal.kEstimate.fCost);
            kHash.Add(kGoal.kEstimate.fSeconds);
            kHash.Add(kGoal.kEstimate.uUnits);
        }
        for (unsigned int i = 0; i < GalacticAiBuild::Tasks(p); ++i)
        {
            const GalacticAiBuild::Task& kTask = GalacticAiBuild::TaskAt(p, i);
            Hash& kHash = akHash[kPartTasks];
            kHash.Add(kTask.uSerial);
            kHash.Add(kTask.uGoal);
            kHash.Add(kTask.uForce);
            kHash.AddType(kTask.uType);
            kHash.Add((int)kTask.eState);
            kHash.Add(kTask.iPlanet);
            kHash.Add(kTask.iObject);
            kHash.Add(kTask.fScore);
        }
        const GalacticAiBudget::Account& kAccount = GalacticAiBudget::AccountOf(p);
        Hash& kBudget = akHash[kPartBudgets];
        kBudget.Add(kAccount.fDead);
        for (unsigned int i = 0; i < GalacticAiData::kMaxCategories; ++i)
        {
            const GalacticAiBudget::Category& kCategory = kAccount.akCategories[i];
            if (kCategory.bExists)
            {
                kBudget.Add(i);
                kBudget.Add(kCategory.fCash);
                kBudget.Add(kCategory.fAvailableCash);
                kBudget.Add(kCategory.fIncome);
                kBudget.Add(kCategory.fAvailableIncome);
                kBudget.Add(kCategory.fShare);
            }
        }
        for (unsigned int i = 0; i < kAccount.uRows; ++i)
        {
            const GalacticAiBudget::Row& kRow = kAccount.akRows[i];
            kBudget.Add(kRow.uGoal);
            kBudget.Add(kRow.uCategory);
            kBudget.Add(kRow.fCost);
            kBudget.Add(kRow.fMarked);
            kBudget.Add(kRow.fCapital);
            kBudget.Add(kRow.fReservedIncome);
            kBudget.Add(kRow.fRemaining);
        }
        const FocLuaPlans::Tally& kPlans = FocLuaPlans::TallyOf(p);
        const FocLuaFreeStore::Tally& kStore = FocLuaFreeStore::TallyOf(p);
        Hash& kScripts = akHash[kPartScripts];
        kScripts.Add(kPlans.uStarted);
        kScripts.Add(kPlans.uSucceeded);
        kScripts.Add(kPlans.uFailed);
        kScripts.Add(kStore.uAdded);
        kScripts.Add(kStore.uMoved);
        kScripts.Add(kStore.uRefused);
    }
    Print kPrint;
    kPrint.uFrame = GalacticClock::SyncFrame();
    for (unsigned int i = 0; i < kParts; ++i)
    {
        kPrint.aulParts[i] = akHash[i].Value();
    }
    return kPrint;
}

void WatchQueues()
{
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        for (int d = 0; d < GalacticProduction::kDomains; ++d)
        {
            unsigned int uCount = 0;
            const GalacticProduction::Entry* const pQueue =
                GalacticProduction::Queue(i, (GalacticProduction::Domain)d, &uCount);
            for (unsigned int q = 0; q < uCount; ++q)
            {
                Evidence& kPlayer = spReport->akPlayers[pQueue[q].iPlayer];
                if (kPlayer.akBought[GoodsOf(pQueue[q].uType)].insert(pQueue[q].uSerial).second)
                {
                    kPlayer.kTypes.insert(pQueue[q].uType);
                }
            }
        }
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (kPlanet.iStationLevel > spReport->aiStation[i] && kPlanet.iStationOwner >= 0)
        {
            ++spReport->akPlayers[kPlanet.iStationOwner].auFinished[kStation];
        }
        spReport->aiStation[i] = kPlanet.iStationLevel;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.iOwner >= 0 && spReport->kObjects.insert(kObject.uSerial).second)
        {
            Evidence& kPlayer = spReport->akPlayers[kObject.iOwner];
            const FocDatabase::Object uType =
                kPlayer.kTypes.count(kObject.uType) ? kObject.uType : GalacticSim::HeldType(kObject);
            if (kPlayer.kTypes.count(uType))
            {
                ++kPlayer.auFinished[GoodsOf(uType)];
            }
        }
    }
}

void WatchPlayers()
{
    const unsigned int uFrame = GalacticClock::SyncFrame();
    for (int p = 0; p < (int)GalacticSim::Players(); ++p)
    {
        if (!IsAi(p))
        {
            continue;
        }
        Evidence& kPlayer = spReport->akPlayers[p];
        const GalacticSim::SimPlayer& kState = GalacticSim::Player((unsigned int)p);
        kPlayer.auFinished[kTech] += kState.iTech > kPlayer.iTech ? 1 : 0;
        kPlayer.iTech = kState.iTech;
        kPlayer.fLeast = std::min(kPlayer.fLeast, kState.fCredits);
        kPlayer.fMost = std::max(kPlayer.fMost, kState.fCredits);
        std::set<unsigned int> kGoals;
        for (unsigned int i = 0; i < GalacticAiGoals::Active(p); ++i)
        {
            const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt(p, i);
            kGoals.insert(kGoal.uSerial);
            Top("units of a goal", kGoal.kEstimate.uUnits, GalacticAi::kMaxUnits);
        }
        bool bOwns = false;
        for (unsigned int i = 0; i < GalacticSim::Planets() && !bOwns; ++i)
        {
            bOwns = GalacticSim::Planet(i).iOwner == p;
        }
        const size_t uSeen = kPlayer.kSeen.size();
        kPlayer.kSeen.insert(kGoals.begin(), kGoals.end());
        kPlayer.uLastNew = kPlayer.kSeen.size() > uSeen || !bOwns ? uFrame : kPlayer.uLastNew;
        if (uFrame - kPlayer.uLastNew > kPlayer.uLongestNew)
        {
            kPlayer.uLongestNew = uFrame - kPlayer.uLastNew;
            kPlayer.uLongestFrom = kPlayer.uLastNew;
            kPlayer.sLongest.clear();
            for (unsigned int i = 0; i < GalacticAiGoals::Active(p); ++i)
            {
                const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt(p, i);
                kPlayer.sLongest += std::string(" ") + GalacticAiData::GoalAt(kGoal.uGoal).acName +
                                    (kGoal.bRunning ? " runs" : " waits");
            }
        }
        if (kGoals != kPlayer.kGoals)
        {
            kPlayer.kGoals = kGoals;
            kPlayer.uLastChange = uFrame;
            ++kPlayer.uGoalChange;
        }
        kPlayer.uLongestStill = std::max(kPlayer.uLongestStill, uFrame - kPlayer.uLastChange);
        Top("goals", GalacticAiGoals::Active(p), GalacticAiGoals::kMaxGoals);
        Top("outcomes", GalacticAiGoals::Outcomes(p), GalacticAiGoals::kMaxOutcomes);
        Top("build tasks", GalacticAiBuild::Tasks(p), GalacticAiBuild::kMaxTasks);
        Top("budget rows", GalacticAiBudget::AccountOf(p).uRows, GalacticAiBudget::kMaxRows);
    }
}

void Observe(const char*)
{
    sbRecorded = true;
}

void Mark(const char* pcStep)
{
    const Clock::time_point kNow = Clock::now();
    if (spcStep)
    {
        skTick[spcStep] += std::chrono::duration_cast<std::chrono::microseconds>(kNow - skStepStart).count();
    }
    spcStep = pcStep;
    skStepStart = Clock::now();
}

double ProcessMs()
{
    FILETIME kMade;
    FILETIME kEnded;
    FILETIME kKernel;
    FILETIME kUser;
    if (!GetProcessTimes(GetCurrentProcess(), &kMade, &kEnded, &kKernel, &kUser))
    {
        return 0.0;
    }
    const auto fnMs = [](const FILETIME& kTime) {
        return (((unsigned long long)kTime.dwHighDateTime << 32) | kTime.dwLowDateTime) / 10000.0;
    };
    return fnMs(kKernel) + fnMs(kUser);
}

long long Tick()
{
    skTick.clear();
    spcStep = 0;
    const double dProcess = ProcessMs();
    const Clock::time_point kStart = Clock::now();
    Step();
    const long long iTotal =
        std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - kStart).count();
    Mark(0);
    Slow kSlow = {GalacticClock::SyncFrame() - 1, iTotal, 0, "outside the steps"};
    long long iNamed = 0;
    for (const auto& kStep : skTick)
    {
        spReport->kSteps[kStep.first] += kStep.second;
        std::pair<unsigned int, long long>& kWorst = spReport->kWorst[kStep.first];
        if (kStep.second > kWorst.second)
        {
            kWorst = std::make_pair(kSlow.uFrame, kStep.second);
        }
        iNamed += kStep.second;
        if (kStep.second > kSlow.iStep)
        {
            kSlow.iStep = kStep.second;
            kSlow.pcStep = kStep.first;
        }
    }
    if (iTotal - iNamed > kSlow.iStep)
    {
        kSlow.iStep = iTotal - iNamed;
        kSlow.pcStep = "outside the steps";
    }
    if (iTotal > 200000)
    {
        spReport->kStalls.push_back(
            {kSlow.uFrame, iTotal / 1000.0, ProcessMs() - dProcess, kSlow.iStep, kSlow.pcStep});
    }
    if (kSlow.uFrame == 850)
    {
        spReport->kTick850 = kSlow;
    }
    std::vector<Slow>& kList = spReport->kSlow;
    kList.insert(std::find_if(kList.begin(), kList.end(), [&](const Slow& k) { return k.iTotal < iTotal; }), kSlow);
    kList.resize(std::min(kList.size(), (size_t)10));
    return iTotal;
}

const GalacticAi::Hooks* spGameHooks;

GalacticAi::Answer StartPlan(unsigned int uGoal)
{
    const GalacticAi::Answer eAnswer = spGameHooks->pfnStartPlan(uGoal);
    const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    if (eAnswer == GalacticAi::kAnswerDone && pGoal)
    {
        ++spReport->kFronts[GalacticSim::PlayerName(pGoal->iPlayer)]
              .kGoals[GalacticAiData::GoalAt(pGoal->uGoal).acName]
              .uStarted;
    }
    return eAnswer;
}

void ClosePlan(unsigned int uGoal)
{
    const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    if (pGoal)
    {
        Goals& kGoals = spReport->kFronts[GalacticSim::PlayerName(pGoal->iPlayer)]
                            .kGoals[GalacticAiData::GoalAt(pGoal->uGoal).acName];
        ++(pGoal->bResult ? kGoals.uWon : kGoals.uLost);
    }
    spGameHooks->pfnClosePlan(uGoal);
}

void Note(const char* pcLine)
{
    char acText[320];
    snprintf(acText, sizeof(acText), "%u (sync %u) %s", GalacticClock::ModeFrame(), GalacticClock::SyncFrame(), pcLine);
    spReport->kEvents.push_back(acText);
}

void NoteStop(const char* pcPlanet)
{
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        for (int d = 0; d < GalacticProduction::kDomains && strcmp(GalacticSim::PlanetName(i), pcPlanet) == 0; ++d)
        {
            unsigned int uCount = 0;
            const GalacticProduction::Entry* const pQueue =
                GalacticProduction::Queue(i, (GalacticProduction::Domain)d, &uCount);
            for (unsigned int q = 0; q < uCount; ++q)
            {
                char acText[256];
                snprintf(acText, sizeof(acText), "queue stop at %s drops %s of %s price %.9g left %d of %d", pcPlanet,
                         FocDatabase::Name(pQueue[q].uType), GalacticSim::PlayerName(pQueue[q].iPlayer),
                         pQueue[q].fPrice, pQueue[q].iRemaining, pQueue[q].iFull);
                Note(acText);
                ++spReport->uStopped;
            }
        }
    }
}

void Hear(const char*, const char* pcLine)
{
    static const char* const kapcCovert[][2] = {{"galactic corruption execute ", "corruption"},
                                                {"galactic corruption removal ", "corruption removed"},
                                                {"galactic sabotage execute ", "sabotage"},
                                                {"galactic neutralize execute ", "neutralize"},
                                                {"galactic hack execute ", "hack"},
                                                {"galactic siphon installed ", "siphon"},
                                                {"galactic market buy ", "black market"},
                                                {"galactic slice ", "theft"}};
    char aacName[4][64] = {};
    unsigned int auCount[3] = {};
    if (sscanf_s(pcLine, "galactic battle %u %63s %63s %63s lost %u, %63s lost %u, ", &auCount[0], aacName[0], 64u,
                 aacName[1], 64u, aacName[2], 64u, &auCount[1], aacName[3], 64u, &auCount[2]) == 7)
    {
        const unsigned int uLayer = strncmp(aacName[1], "space", 5) == 0 ? 0 : 1;
        const std::string sWinner = std::string(aacName[2]) + " won";
        const size_t uTail = strlen(pcLine) - std::min(strlen(pcLine), sWinner.size());
        const bool bFirst = sWinner == pcLine + uTail;
        Front& kFirst = spReport->kFronts[aacName[2]];
        Front& kSecond = spReport->kFronts[aacName[3]];
        ++(bFirst ? kFirst.auWon : kFirst.auLost)[uLayer];
        ++(bFirst ? kSecond.auLost : kSecond.auWon)[uLayer];
        kFirst.uUnits += auCount[1];
        kSecond.uUnits += auCount[2];
        Note(pcLine);
        return;
    }
    if (sscanf_s(pcLine, "galactic owner %63s %63s -> %63s sync", aacName[0], 64u, aacName[1], 64u, aacName[2], 64u) == 3)
    {
        ++spReport->kFronts[aacName[2]].kTaken[aacName[1]];
        ++spReport->kFronts[aacName[1]].kGiven[aacName[2]];
        Note(pcLine);
        return;
    }
    if (sscanf_s(pcLine, "galactic control below 1 %u %u %63s", &auCount[0], &auCount[1], aacName[0], 64u) == 3)
    {
        NoteStop(aacName[0]);
        return;
    }
    for (const auto& kCovert : kapcCovert)
    {
        const size_t uLength = strlen(kCovert[0]);
        if (strncmp(pcLine, kCovert[0], uLength) == 0 &&
            sscanf_s(pcLine + uLength, "%63s %63s", aacName[0], 64u, aacName[1], 64u) == 2 &&
            (strcmp(aacName[1], "actor") == 0 || strcmp(aacName[1], "hero") == 0))
        {
            ++spReport->kFronts[aacName[0]].kCovert[kCovert[1]];
            Note(pcLine);
            return;
        }
    }
    if (strncmp(pcLine, "galactic tech ", 14) == 0 || strncmp(pcLine, "galactic victory pending", 24) == 0 ||
        strncmp(pcLine, "galactic destroy planet ", 24) == 0 || strncmp(pcLine, "galactic victory latch", 22) == 0)
    {
        Note(pcLine);
    }
    if (strstr(pcLine, "is full") || strstr(pcLine, "are full") || strstr(pcLine, "out of memory") ||
        strstr(pcLine, "stop at") || strstr(pcLine, "one is lost") || strstr(pcLine, "more are refused"))
    {
        spReport->kFull.push_back(pcLine);
    }
}

void WatchBattles()
{
    for (unsigned int i = 0; i < GalacticConflicts::Records(); ++i)
    {
        const GalacticConflicts::BattleRecord& kRecord = GalacticConflicts::RecordAt(i);
        if (spReport->kBattles.insert(kRecord.uSerial).second)
        {
            Top("combatants of a battle", kRecord.kBattle.uCount, GalacticAutoResolve::kMaxCombatants);
            if (kRecord.uAdmission == GalacticConflicts::kProduction)
            {
                char acText[256];
                snprintf(acText, sizeof(acText), "battle %u at %s began with a finished production of %s",
                         kRecord.uSerial, GalacticSim::PlanetName(kRecord.uPlanet),
                         GalacticSim::PlayerName(kRecord.iAttacker));
                Note(acText);
            }
        }
    }
    unsigned int uLiving = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        uLiving += GalacticSim::ObjectAt(i).bAlive ? 1 : 0;
    }
    Top("living units", uLiving, GalacticSim::kMaxObjects);
    Top("open battles", GalacticConflicts::Count(), GalacticConflicts::kMaxConflicts);
}

void ReadPeaks()
{
    const FocLua::Peaks& kLua = FocLua::GetPeaks();
    const FocLuaPlans::Peaks& kPlans = FocLuaPlans::GetPeaks();
    const GalacticAiSelect::Peaks& kSelect = GalacticAiSelect::GetPeaks();
    Top("objects", GalacticSim::Objects(), GalacticSim::kMaxObjects);
    Top("fleets", GalacticFleets::Peak(), GalacticFleets::kMaxFleets);
    Top("plans at once", kPlans.uLive, FocLuaPlans::kMaxLive);
    Top("evaluators", kPlans.uEvaluators, 64);
    Top("bonuses", kPlans.uBonuses, 256);
    Top("markups", kPlans.uMarkups, 1024);
    Top("teams in a selection", kSelect.uSlots, GalacticAiSelect::kMaxSlots);
    Top("proposals", kSelect.uProposals, GalacticAiSelect::kMaxProposals);
    Top("team entries", kSelect.uEntries, GalacticAiSelect::kMaxEntries);
    Top("producers", kSelect.uProducers, GalacticAiSelect::kMaxProducers);
    Top("brought units", kSelect.uBrought, GalacticAiSelect::kMaxBrought);
    Top("filled places", kSelect.uPlaces, GalacticAiSelect::kMaxPlaces);
    Top("script instances", kLua.uInstances, FocLua::kMaxInstances);
    Top("nested entries", kLua.uNested, FocLua::kMaxNested);
    Top("threads", kLua.uThreads, FocLua::kMaxThreads);
    Top("events", kLua.uEvents, FocLua::kMaxEvents);
    Top("shared keys", kLua.uSharedKeys, FocLua::kMaxSharedKeys);
    Top("shared depth", kLua.uSharedDepth, FocLua::kMaxSharedDepth);
    Top("shared entries", kLua.uSharedEntries, FocLua::kMaxSharedEntries);
    Top("shared bytes", (unsigned int)kLua.uSharedBytes, (unsigned int)FocLua::kMaxSharedBytes);
    Top("waiting scoring calls", kLua.uScoringCalls, FocLuaScoring::kMaxWaiting);
    Top("units per entry", (unsigned int)kLua.uEntry, (unsigned int)FocLua::kBudget);
    Top("units at load", (unsigned int)kLua.uLoad, (unsigned int)FocLua::kLoadBudget);
    Top("scoring units per frame", (unsigned int)kLua.auShare[FocLua::kShareScoring], (unsigned int)FocLua::kShareBudget);
    Top("story units per frame", (unsigned int)kLua.auShare[FocLua::kShareStory], (unsigned int)FocLua::kShareBudget);
    Top("ai units per frame", (unsigned int)kLua.auShare[FocLua::kShareAi], (unsigned int)FocLua::kShareBudget);
}

void PrintPlayers(const Report& kReport)
{
    for (int p = 0; p < (int)GalacticSim::Players(); ++p)
    {
        if (!IsAi(p))
        {
            continue;
        }
        const Evidence& kPlayer = kReport.akPlayers[p];
        const FocLuaPlans::Tally& kPlans = FocLuaPlans::TallyOf(p);
        const FocLuaFreeStore::Tally& kStore = FocLuaFreeStore::TallyOf(p);
        const std::string sPlayer = GalacticSim::PlayerName(p);
        printf("airun %s: credits %.9g (%.9g to %.9g) tech %d to %d, plans started %u succeeded %u failed %u "
               "refused %u stopped %u errors %u, goal changes %u longest still %u frames, free store added %u moved %u "
               "refused %u errors %u\n",
               sPlayer.c_str(), Credits((unsigned int)p), kPlayer.fLeast, kPlayer.fMost, kPlayer.iFirstTech,
               kPlayer.iTech, kPlans.uStarted, kPlans.uSucceeded, kPlans.uFailed, kPlans.uRefused, kPlans.uStopped,
               kPlans.uErrors, kPlayer.uGoalChange, kPlayer.uLongestStill, kStore.uAdded, kStore.uMoved,
               kStore.uRefused, kStore.uErrors);
        for (unsigned int i = 0; i < kGoods; ++i)
        {
            printf("airun %s: %s bought %u finished %u\n", sPlayer.c_str(), kapcGoods[i],
                   (unsigned int)kPlayer.akBought[i].size(), kPlayer.auFinished[i]);
        }
        printf("airun %s: longest without a new goal %u frames from sync frame %u, goals %u, then open:%s\n", sPlayer.c_str(),
               kPlayer.uLongestNew, kPlayer.uLongestFrom, (unsigned int)kPlayer.kSeen.size(), kPlayer.sLongest.c_str());
    }
}

void CheckPlayers(const Report& kReport)
{
    PrintPlayers(kReport);
    for (int p = 0; p < (int)GalacticSim::Players(); ++p)
    {
        if (!IsAi(p))
        {
            continue;
        }
        const Evidence& kPlayer = kReport.akPlayers[p];
        const FocLuaPlans::Tally& kPlans = FocLuaPlans::TallyOf(p);
        const FocLuaFreeStore::Tally& kStore = FocLuaFreeStore::TallyOf(p);
        const std::string sPlayer = GalacticSim::PlayerName(p);
        CAPTURE(sPlayer);
        CHECK(kPlayer.akBought[kStructure].size() > 0);
        CHECK(kPlayer.auFinished[kStructure] > 0);
        CHECK(kPlayer.akBought[kUnit].size() > 0);
        CHECK(kPlayer.auFinished[kUnit] > 0);
        if (_stricmp(sPlayer.c_str(), "Underworld") != 0)
        {
            CHECK(kPlayer.akBought[kStation].size() > 0);
            CHECK(kPlayer.auFinished[kStation] > 0);
        }
        if (_stricmp(sPlayer.c_str(), "Empire") == 0)
        {
            CHECK(kPlayer.iTech > kPlayer.iFirstTech);
        }
        CHECK(kStore.uMoved > 0);
        CHECK(kPlans.uErrors == 0);
        CHECK(kPlans.uStopped == 0);
        CHECK(kStore.uErrors == 0);
        CHECK(kPlayer.uLongestStill <= 2 * GalacticEconomy::CycleFrames());
    }
}

unsigned int Sum(const std::map<std::string, unsigned int>& kCounts)
{
    unsigned int uSum = 0;
    for (const auto& kCount : kCounts)
    {
        uSum += kCount.second;
    }
    return uSum;
}

void CheckWar(const Report& kReport)
{
    PrintPlayers(kReport);
    for (int p = 0; p < (int)GalacticSim::Players(); ++p)
    {
        if (!IsAi(p))
        {
            continue;
        }
        const Evidence& kPlayer = kReport.akPlayers[p];
        const std::string sPlayer = GalacticSim::PlayerName(p);
        const Front& kFront = kReport.kFronts.count(sPlayer) ? kReport.kFronts.at(sPlayer) : Front();
        size_t uBought = 0;
        for (const std::set<unsigned int>& kGoods : kPlayer.akBought)
        {
            uBought += kGoods.size();
        }
        const unsigned int uBattles = kFront.auWon[0] + kFront.auWon[1] + kFront.auLost[0] + kFront.auLost[1];
        CAPTURE(sPlayer);
        CHECK(uBought > 0);
        CHECK(uBattles > 0);
        CHECK(Sum(kFront.kTaken) > 0);
        CHECK(FocLuaPlans::TallyOf(p).uErrors == 0);
        CHECK(FocLuaPlans::TallyOf(p).uStopped == 0);
        CHECK(FocLuaFreeStore::TallyOf(p).uErrors == 0);
        CHECK(kPlayer.uLongestNew <= 2 * GalacticEconomy::CycleFrames());
    }
    CHECK(kReport.kFull.empty());
    CHECK(GalacticVictory::Found());
    CHECK(kReport.iHeldBefore == 0);
    CHECK(GalacticClock::PauseCount() == 1);
}

void PrintWar(const char* pcName, const Report& kReport)
{
    for (const auto& kSide : kReport.kFronts)
    {
        const Front& kFront = kSide.second;
        printf("airun %s: %s space won %u lost %u, ground won %u lost %u, units lost %u, planets taken %u lost %u\n",
               pcName, kSide.first.c_str(), kFront.auWon[0], kFront.auLost[0], kFront.auWon[1], kFront.auLost[1],
               kFront.uUnits, Sum(kFront.kTaken), Sum(kFront.kGiven));
        for (const auto& kFrom : kFront.kTaken)
        {
            printf("airun %s: %s took %u from %s\n", pcName, kSide.first.c_str(), kFrom.second, kFrom.first.c_str());
        }
        for (const auto& kCovert : kFront.kCovert)
        {
            printf("airun %s: %s %s %u\n", pcName, kSide.first.c_str(), kCovert.first.c_str(), kCovert.second);
        }
        for (const auto& kGoal : kFront.kGoals)
        {
            printf("airun %s: %s goal %s started %u won %u lost %u\n", pcName, kSide.first.c_str(),
                   kGoal.first.c_str(), kGoal.second.uStarted, kGoal.second.uWon, kGoal.second.uLost);
        }
    }
    for (const std::string& sEvent : kReport.kEvents)
    {
        printf("airun %s: at %s\n", pcName, sEvent.c_str());
    }
    for (const std::string& sFull : kReport.kFull)
    {
        printf("airun %s: a limit was met: %s\n", pcName, sFull.c_str());
    }
    for (const Stall& kStall : kReport.kStalls)
    {
        printf("airun %s: stall at %u, wall %.1f ms, process CPU %.1f ms, %.1f ms in %s\n", pcName, kStall.uFrame,
               kStall.dWall, kStall.dProcess, kStall.iStep / 1000.0, kStall.pcStep);
    }
    printf("airun %s: %u queued orders dropped without control\n", pcName, kReport.uStopped);
    if (GalacticVictory::Found())
    {
        printf("airun %s: victory of %s kind %u at mode frame %u, sync frame %u, cycle %u\n", pcName,
               GalacticSim::PlayerName(GalacticVictory::Winner()), GalacticVictory::Kind(),
               GalacticVictory::FoundFrame(), GalacticClock::SyncFrame(), GalacticEconomy::Cycle());
    }
}

void PrintReport(const char* pcName, const Report& kReport)
{
    printf("airun %s: final fingerprint %016llx at frame %u, %u records, %u draws\n", pcName,
           kReport.kPrints.back().Total(), kReport.kPrints.back().uFrame, (unsigned int)kReport.kPrints.size(),
           GalacticRandom::Draws());
    for (unsigned int i = 0; i < kParts; ++i)
    {
        printf("airun %s: part %s %016llx\n", pcName, kapcParts[i], kReport.kPrints.back().aulParts[i]);
    }
    printf("airun %s: %u ticks, mean %lld us\n", pcName, kReport.uTicks, kReport.iTotal / kReport.uTicks);
    for (const Slow& kSlow : kReport.kSlow)
    {
        printf("airun %s: slow tick %u took %lld us, %lld us in %s\n", pcName, kSlow.uFrame, kSlow.iTotal, kSlow.iStep,
               kSlow.pcStep);
    }
    printf("airun %s: tick 850 took %lld us, %lld us in %s\n", pcName, kReport.kTick850.iTotal, kReport.kTick850.iStep,
           kReport.kTick850.pcStep);
    for (const auto& kStep : kReport.kSteps)
    {
        const std::pair<unsigned int, long long>& kWorst = kReport.kWorst.at(kStep.first);
        printf("airun %s: step %s mean %.1f us, longest %lld us at tick %u\n", pcName, kStep.first.c_str(),
               (double)kStep.second / kReport.uTicks, kWorst.second, kWorst.first);
    }
    for (size_t i = 0; i < kReport.kCycles.size(); ++i)
    {
        printf("airun %s: cycle %u took %lld ms\n", pcName, (unsigned int)i + 1, kReport.kCycles[i] / 1000);
    }
    for (const Peak& kPeak : kReport.kPeaks)
    {
        printf("airun %s: peak %s %u of %u\n", pcName, kPeak.pcName, kPeak.uPeak, kPeak.uLimit);
    }
    printf("airun %s: closed shares, scoring %u story %u ai %u\n", pcName, kReport.auClosed[FocLua::kShareScoring],
           kReport.auClosed[FocLua::kShareStory], kReport.auClosed[FocLua::kShareAi]);
    fflush(stdout);
}

class RunHost
{
public:
    explicit RunHost(const char* pcCampaign)
    {
        REQUIRE(FocLuaScoring::Open(pcCampaign));
        FocLuaStory::Open();
        REQUIRE(FocLuaPlans::Open(&GalacticSim::Start()));
    }

    ~RunHost()
    {
        EawSetLogSink(0);
        FocLuaPlans::Close();
        FocLuaStory::Close();
        FocLuaScoring::Close();
        GalacticSim::End();
        GalacticAutoResolve::EndContrast();
        spReport = 0;
    }
};

class LuaHost
{
public:
    LuaHost()
    {
        REQUIRE(FocLua::Open());
        FocLuaContrast::Load();
    }

    ~LuaHost()
    {
        FocLua::Close();
    }
};

const unsigned int kVictoryFrames = 30;
const unsigned int kSpareFrames = 10;
const unsigned int kMaxTicks = 200000;
const unsigned int kWarSeed = 8;

void Play(const char* pcName, const char* pcCampaign, unsigned int uCycles, Report& kReport, bool bWar = false)
{
    Conquest kConquest(pcCampaign, true);
    LuaHost kLua;
    bWar ? kConquest.Begin(kWarSeed) : kConquest.Begin();
    if (bWar)
    {
        GalacticAiData::SeatForTests((int)PlayerOf("Underworld"), "AI_Player_Underworld");
    }
    RunHost kHost(pcCampaign);
    spReport = &kReport;
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        Evidence& kPlayer = kReport.akPlayers[p];
        kPlayer.iFirstTech = kPlayer.iTech = GalacticSim::Player(p).iTech;
        kPlayer.fLeast = kPlayer.fMost = Credits(p);
    }
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        kReport.aiStation[i] = GalacticSim::Planet(i).iStationLevel;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        kReport.kObjects.insert(GalacticSim::ObjectAt(i).uSerial);
    }
    GalacticSim::SetObserver(Observe);
    GalacticSim::SetStepObserver(Mark);
    const unsigned int uFrames = uCycles * GalacticEconomy::CycleFrames();
    static GalacticAi::Hooks kHooks;
    if (bWar)
    {
        spGameHooks = GalacticAi::ActiveHooks();
        kHooks = *spGameHooks;
        kHooks.pfnStartPlan = StartPlan;
        kHooks.pfnClosePlan = ClosePlan;
        GalacticAi::SetHooks(&kHooks);
        EawSetLogSink(Hear);
    }
    unsigned int uClosed = 0;
    sbRecorded = false;
    const unsigned int uTicks = bWar ? kMaxTicks : uFrames;
    const unsigned int uLastFrame = bWar ? uFrames + kVictoryFrames + kSpareFrames : kMaxTicks;
    for (unsigned int i = 0; i < uTicks && GalacticClock::ModeFrame() < uLastFrame && !GalacticVictory::Found(); ++i)
    {
        const GalacticStory::Window* const pWindow = GalacticStory::OpenedWindow();
        if (pWindow && pWindow->uSerial != uClosed)
        {
            uClosed = pWindow->uSerial;
            GalacticSim::Command kCommand = {};
            kCommand.uKind = GalacticSim::kCmdStoryClosed;
            kCommand.aiArg[0] = (int)uClosed;
            kCommand.aiArg[3] = GalacticSim::Local();
            REQUIRE(GalacticSim::Push(kCommand));
        }
        while (GalacticConflicts::Summaries())
        {
            const unsigned int uBattle = GalacticConflicts::SummaryAt(0).uSerial;
            GalacticConflicts::ReadLosses(uBattle);
            GalacticConflicts::SummaryClosed(uBattle);
        }
        kReport.iHeldBefore = (int)GalacticClock::PauseCount();
        const long long iTotal = Tick();
        kReport.iTotal += iTotal;
        ++kReport.uTicks;
        if (i % GalacticEconomy::CycleFrames() == 0)
        {
            kReport.kCycles.push_back(0);
        }
        kReport.kCycles.back() += iTotal;
        if (sbRecorded)
        {
            sbRecorded = false;
            kReport.kPrints.push_back(Fingerprint());
        }
        for (int s = 0; s < FocLua::kShares; ++s)
        {
            kReport.auClosed[s] += FocLua::FrameOpen((FocLua::Share)s) ? 0 : 1;
        }
        WatchQueues();
        WatchPlayers();
        WatchBattles();
        if (i % 30 == 0)
        {
            pcProgress::Step();
        }
    }
    ReadPeaks();
    PrintReport(pcName, kReport);
    if (bWar)
    {
        PrintWar(pcName, kReport);
        CheckWar(kReport);
        GalacticAi::SetHooks(spGameHooks);
        const unsigned int uPlayed = kReport.uTicks;
        CAPTURE(uPlayed);
        CHECK_MESSAGE(uPlayed < kMaxTicks, "the clock was held and nobody released it");
    }
    else
    {
        CheckPlayers(kReport);
        CHECK_FALSE(GalacticClock::Paused());
    }
    CHECK(kReport.auClosed[FocLua::kShareScoring] == 0);
    CHECK(kReport.auClosed[FocLua::kShareStory] == 0);
    CHECK(kReport.auClosed[FocLua::kShareAi] == 0);
}
}

namespace
{
void Compare(const Report& kFirst, const Report& kSecond)
{
    REQUIRE(kFirst.kPrints.size() == kSecond.kPrints.size());
    for (size_t i = 0; i < kFirst.kPrints.size(); ++i)
    {
        for (unsigned int k = 0; k < kParts; ++k)
        {
            const std::string sPart = kapcParts[k];
            CAPTURE(i);
            CAPTURE(kFirst.kPrints[i].uFrame);
            CAPTURE(sPart);
            REQUIRE(kFirst.kPrints[i].aulParts[k] == kSecond.kPrints[i].aulParts[k]);
        }
    }
}
}

TEST_CASE_NAMED(FGalacticAiRunRepeats, "Unit::GalacticAiRun::The same seed gives the same conquest", "[EngineFilter]")
{
    static Report skFirst;
    static Report skSecond;
    Play("first", "Sandbox_Gateways_Rebel", 40, skFirst);
    Play("second", "Sandbox_Gateways_Rebel", 40, skSecond);
    Compare(skFirst, skSecond);
}

TEST_CASE_NAMED(FGalacticAiRunRebel, "Unit::GalacticAiRun::The Rebel faction plays its part", "[EngineFilter]")
{
    static Report skReport;
    Play("rebel", "Sandbox_Gateways_Empire", 10, skReport);
}

TEST_CASE_NAMED(FGalacticAiRunWar, "Unit::GalacticAiRun::Three computer factions fight to a victory", "[EngineFilter]")
{
    static Report skFirst;
    static Report skSecond;
    Play("war one", "Sandbox_Heart_Of_The_Maw_Underworld", 60, skFirst, true);
    Play("war two", "Sandbox_Heart_Of_The_Maw_Underworld", 60, skSecond, true);
    Compare(skFirst, skSecond);
}
