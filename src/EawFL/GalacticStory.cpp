#include "EawFL/GalacticStory.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <charconv>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"

namespace
{
using GalacticStory::Event;
using GalacticStory::Flag;
using GalacticStory::Goal;
using GalacticStory::kNameSize;
using GalacticStory::kNone;
using GalacticStory::Notice;
using GalacticStory::Plot;
using GalacticStory::Slot;
using GalacticStory::Tables;
using GalacticStory::Text;
using GalacticStory::Token;

const char* const kapcWhys[GalacticStory::kWhys] = {"event", "reward", "prerequisite", "inactivity"};

Tables* spTables;
const GalacticStory::ScriptHooks* spScripts;
const int kNoScript = -1;

bool Alive(const Event& kEvent)
{
    return spTables->akPlots[kEvent.uPlot].bActive && kEvent.bActive && !kEvent.bTriggered && !kEvent.bDisabled;
}

void ResetCounters(Event& kEvent)
{
    kEvent.uElapsed = 0;
    kEvent.uLast = 0;
    kEvent.uIdle = 0;
    kEvent.iTech = 0;
    kEvent.bClock = false;
    kEvent.bIdle = false;
    kEvent.bTechKnown = false;
    kEvent.bCounted = false;
}

void Rearm(Event& kEvent)
{
    ResetCounters(kEvent);
    kEvent.bTriggered = false;
    kEvent.bActive = kEvent.uKind != GalacticStory::kEventTrigger;
}

void ResetEvent(Event& kEvent)
{
    ResetCounters(kEvent);
    kEvent.bTriggered = false;
    kEvent.bActive = kEvent.uLines == 0;
}

bool Met(const Slot& kLine)
{
    for (unsigned int i = 0; i < kLine.uCount; ++i)
    {
        if (!spTables->akEvents[spTables->auLinks[kLine.uFirst + i]].bTriggered)
        {
            return false;
        }
    }
    return true;
}

void Activate(unsigned int uEvent)
{
    Event& kEvent = spTables->akEvents[uEvent];
    if (kEvent.bActive || kEvent.bTriggered)
    {
        return;
    }
    for (unsigned int i = 0; i < kEvent.uLines; ++i)
    {
        if (!Met(kEvent.akLines[i]))
        {
            continue;
        }
        ResetCounters(kEvent);
        kEvent.bActive = true;
        kEvent.bClock = true;
        kEvent.uLast = GalacticClock::ModeFrame();
        if (kEvent.uKind == GalacticStory::kEventTrigger)
        {
            GalacticStory::Trigger(uEvent, GalacticStory::kWhyPrerequisite);
        }
        return;
    }
}

void Complain(const Event& kEvent, const char* pcWhat, const char* pcName)
{
    EawLog("galactic story %s: event %s %s %s %s", spTables->akPlots[kEvent.uPlot].acName, Text(kEvent.uName),
           GalacticStory::RewardName(kEvent.uReward), pcWhat, pcName);
}

int Leading(const Slot& kSlot)
{
    int iValue = 0;
    FocNumbers::ParseInt(Token(kSlot, 0), &iValue);
    return iValue;
}

template <typename Fn>
void WalkPlots(Fn fnPlot)
{
    unsigned int auPlots[GalacticStory::kMaxPlots];
    unsigned int auSerials[GalacticStory::kMaxPlots];
    const unsigned int uPlots = spTables->uWalk;
    for (unsigned int w = 0; w < uPlots; ++w)
    {
        auPlots[w] = spTables->auWalk[w];
        auSerials[w] = spTables->akPlots[auPlots[w]].uSerial;
    }
    for (unsigned int w = 0; w < uPlots; ++w)
    {
        if (spTables->akPlots[auPlots[w]].uSerial == auSerials[w])
        {
            fnPlot(spTables->akPlots[auPlots[w]]);
        }
    }
}

template <typename Fn>
void WalkEvents(unsigned int uPlot, Fn fnEvent)
{
    const Plot& kPlot = spTables->akPlots[uPlot];
    const unsigned int uSerial = kPlot.uSerial;
    const unsigned int uEnd = kPlot.uFirst + kPlot.uEvents;
    for (unsigned int e = kPlot.uFirst; e < uEnd && kPlot.uSerial == uSerial; ++e)
    {
        fnEvent(e);
    }
}

void TriggerNamed(const Event& kEvent)
{
    char pcName[kNameSize];
    strcpy_s(pcName, Token(kEvent.akRewards[0], 0));
    bool bFound = false;
    WalkPlots([&](const Plot& kPlot) {
        const unsigned int uFound = pcName[0] ? GalacticStory::FindEvent(kPlot, pcName) : kNone;
        if (uFound != kNone)
        {
            bFound = true;
            GalacticStory::Trigger(uFound, GalacticStory::kWhyReward);
        }
    });
    if (!bFound)
    {
        Complain(kEvent, "finds no event", pcName);
    }
}

void ResetNamed(const Event& kEvent)
{
    const Plot& kPlot = spTables->akPlots[kEvent.uPlot];
    const unsigned int uOwn = kEvent.akRewards[0].uCount ? 1 : 0;
    for (unsigned int i = 0; i < uOwn + kEvent.kRewardList.uCount; ++i)
    {
        const char* const pcName = i < uOwn ? Token(kEvent.akRewards[0], 0) : Token(kEvent.kRewardList, i - uOwn);
        const unsigned int uFound = GalacticStory::FindEvent(kPlot, pcName);
        if (uFound == kNone)
        {
            Complain(kEvent, "finds no event", pcName);
            continue;
        }
        ResetEvent(spTables->akEvents[uFound]);
    }
}

void DisableNamed(const Event& kEvent)
{
    const char* const pcName = Token(kEvent.akRewards[0], 0);
    if (!kEvent.akRewards[0].uCount || !kEvent.akRewards[1].uCount)
    {
        Complain(kEvent, "needs an event and a switch", pcName);
        return;
    }
    const bool bDisable = Leading(kEvent.akRewards[1]) != 0;
    const bool bEverywhere = Leading(kEvent.akRewards[2]) != 0;
    bool bFound = false;
    WalkPlots([&](const Plot& kPlot) {
        if (&kPlot != &spTables->akPlots[kEvent.uPlot] && !bEverywhere)
        {
            return;
        }
        const unsigned int uFound = GalacticStory::FindEvent(kPlot, pcName);
        if (uFound != kNone)
        {
            bFound = true;
            spTables->akEvents[uFound].bDisabled = bDisable;
        }
    });
    if (!bFound)
    {
        Complain(kEvent, "finds no event", pcName);
    }
}

template <typename Fn>
void WalkBranch(const Event& kEvent, Fn fnEvent)
{
    const char* const pcBranch = Token(kEvent.akRewards[0], 0);
    WalkEvents(kEvent.uPlot, [&](unsigned int uEvent) {
        if (strcmp(Text(spTables->akEvents[uEvent].uBranch), pcBranch) == 0)
        {
            fnEvent(uEvent);
        }
    });
}

void DisableBranch(const Event& kEvent)
{
    if (!kEvent.akRewards[0].uCount || !kEvent.akRewards[1].uCount)
    {
        Complain(kEvent, "needs a branch and a switch", "");
        return;
    }
    const bool bDisable = Leading(kEvent.akRewards[1]) != 0;
    WalkBranch(kEvent, [&](unsigned int uEvent) { spTables->akEvents[uEvent].bDisabled = bDisable; });
}

void ResetBranch(const Event& kEvent)
{
    if (!kEvent.akRewards[0].uCount)
    {
        Complain(kEvent, "names no branch", "");
        return;
    }
    if (spTables->uResetDepth >= GalacticStory::kMaxResetDepth)
    {
        Complain(kEvent, "is nested too deeply, refused at branch", Token(kEvent.akRewards[0], 0));
        return;
    }
    const Plot& kPlot = spTables->akPlots[kEvent.uPlot];
    const unsigned int uSerial = kPlot.uSerial;
    ++spTables->uResetDepth;
    WalkBranch(kEvent, [](unsigned int uEvent) { ResetEvent(spTables->akEvents[uEvent]); });
    WalkBranch(kEvent, [](unsigned int uEvent) { Activate(uEvent); });
    if (kPlot.uSerial == uSerial && kEvent.akRewards[1].uCount)
    {
        const char* const pcName = Token(kEvent.akRewards[1], 0);
        const unsigned int uFound = GalacticStory::FindEvent(kPlot, pcName);
        if (uFound != kNone)
        {
            GalacticStory::Trigger(uFound, GalacticStory::kWhyReward);
        }
        else
        {
            Complain(kEvent, "finds no event", pcName);
        }
    }
    --spTables->uResetDepth;
}

void ChangeFlag(const Event& kEvent)
{
    const char* const pcName = Token(kEvent.akRewards[0], 0);
    if (!kEvent.akRewards[0].uCount || !kEvent.akRewards[1].uCount)
    {
        Complain(kEvent, "needs a flag and a value", pcName);
        return;
    }
    const int iValue = Leading(kEvent.akRewards[1]);
    if (kEvent.uReward == GalacticStory::kRewardSetFlag)
    {
        GalacticStory::SetFlag(pcName, iValue);
        return;
    }
    const Flag* const pFlag = GalacticStory::FindFlag(pcName);
    if (!pFlag)
    {
        Complain(kEvent, "finds no flag", pcName);
        return;
    }
    const long long iSum = (long long)pFlag->iValue + iValue;
    const long long iHeld = iSum > INT_MAX ? INT_MAX : (iSum < INT_MIN ? INT_MIN : iSum);
    if (iHeld != iSum)
    {
        Complain(kEvent, "leaves the 32-bit range, held at its end", pcName);
    }
    GalacticStory::SetFlag(pcName, (int)iHeld);
}

void SwitchOn(const Event& kEvent)
{
    char acName[kNameSize + 4];
    snprintf(acName, sizeof(acName), "%s.xml", Token(kEvent.akRewards[0], 0));
    for (unsigned int i = 0; i < spTables->uPlots; ++i)
    {
        if (strcmp(spTables->akPlots[i].acName, acName) == 0)
        {
            spTables->akPlots[i].bActive = true;
            return;
        }
    }
    Complain(kEvent, "finds no plot", acName);
}

void RemoveGoalAt(unsigned int uGoal)
{
    --spTables->uGoals;
    memmove(spTables->akGoals + uGoal, spTables->akGoals + uGoal + 1, (spTables->uGoals - uGoal) * sizeof(Goal));
}

void EndGoal(const Event& kEvent)
{
    const char* const pcTag = Token(kEvent.akRewards[0], 0);
    const int iPlayer = spTables->akPlots[kEvent.uPlot].iPlayer;
    for (unsigned int i = 0; i < spTables->uGoals; ++i)
    {
        if (spTables->akGoals[i].iPlayer == iPlayer && strcmp(spTables->akGoals[i].acTag, pcTag) == 0)
        {
            if (kEvent.uReward == GalacticStory::kRewardGoalCompleted)
            {
                spTables->akGoals[i].bCompleted = true;
            }
            else
            {
                RemoveGoalAt(i);
            }
            return;
        }
    }
}

void AddObjective(const Event& kEvent, int iPlayer, const char* pcText)
{
    if (spTables->uObjectives >= GalacticStory::kMaxObjectives)
    {
        Complain(kEvent, "is refused, the objective table is full:", pcText);
        return;
    }
    GalacticStory::Objective& kObjective = spTables->akObjectives[spTables->uObjectives++];
    memset(&kObjective, 0, sizeof(kObjective));
    strcpy_s(kObjective.acText, pcText);
    kObjective.iPlayer = iPlayer;
    kObjective.uNumber = ++spTables->auObjectiveNumbers[iPlayer];
}

void RemoveObjectives(int iPlayer)
{
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < spTables->uObjectives; ++i)
    {
        if (spTables->akObjectives[i].iPlayer != iPlayer)
        {
            spTables->akObjectives[uKept++] = spTables->akObjectives[i];
        }
    }
    spTables->uObjectives = uKept;
}

void ChangeObjective(const Event& kEvent)
{
    const int iPlayer = spTables->akPlots[kEvent.uPlot].iPlayer;
    const char* const pcText = Token(kEvent.akRewards[0], 0);
    const char* const pcNew = Token(kEvent.akRewards[1], 0);
    EawLog("galactic story objective %u %s %s %s", GalacticClock::ModeFrame(), GalacticStory::RewardName(kEvent.uReward),
           pcText, pcNew);
    if (kEvent.uReward == GalacticStory::kRewardRemoveObjectives)
    {
        RemoveObjectives(iPlayer);
        return;
    }
    if (kEvent.uReward == GalacticStory::kRewardShowObjectives)
    {
        bool bShown = true;
        GalacticStory::ReadShown(spTables->acText, kEvent, &bShown);
        spTables->abObjectivesHidden[iPlayer] = !bShown;
        return;
    }
    if (!pcText[0] || (kEvent.uReward == GalacticStory::kRewardUpdateObjective && !pcNew[0]))
    {
        Complain(kEvent, "names no objective", "");
        return;
    }
    if (kEvent.uReward == GalacticStory::kRewardAddObjective)
    {
        AddObjective(kEvent, iPlayer, pcText);
        return;
    }
    unsigned int uAt = 0;
    while (uAt < spTables->uObjectives && (spTables->akObjectives[uAt].iPlayer != iPlayer ||
                                           strcmp(spTables->akObjectives[uAt].acText, pcText) != 0))
    {
        ++uAt;
    }
    if (uAt == spTables->uObjectives)
    {
        Complain(kEvent, "finds no objective", pcText);
        return;
    }
    GalacticStory::Objective& kObjective = spTables->akObjectives[uAt];
    switch (kEvent.uReward)
    {
    case GalacticStory::kRewardObjectiveComplete:
        kObjective.uStatus = GalacticStory::kObjectiveComplete;
        break;
    case GalacticStory::kRewardObjectiveFailed:
        kObjective.uStatus = GalacticStory::kObjectiveFailed;
        break;
    case GalacticStory::kRewardUpdateObjective:
        strcpy_s(kObjective.acText, pcNew);
        kObjective.uStatus = GalacticStory::kObjectiveOpen;
        break;
    default:
        --spTables->uObjectives;
        memmove(&kObjective, &kObjective + 1, (spTables->uObjectives - uAt) * sizeof(kObjective));
        break;
    }
}

void ShowText(const Event& kEvent)
{
    GalacticStory::TextRequest& kRequest =
        spTables->akTextRequests[spTables->uTextRequests % GalacticStory::kTextRequests];
    if (const char* const pcWhy = GalacticStory::ReadScreenText(spTables->acText, kEvent, &kRequest))
    {
        Complain(kEvent, "is refused,", pcWhy);
        return;
    }
    kRequest.uSerial = ++spTables->uTextRequests;
    EawLog("galactic story screen text %u %s %s %.9g", GalacticClock::ModeFrame(), kRequest.acText,
           kRequest.bRemove ? "goes" : "shows", kRequest.fSeconds);
}

bool Keeps(unsigned int uPlanet, int iOwner)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    return !kPlanet.bBackground && kPlanet.iOwner == iOwner && kPlanet.iControlPlayer == iOwner;
}

bool Contested(unsigned int uPlanet, int iOwner)
{
    const int iOccupier = GalacticFleets::Occupier(uPlanet);
    return iOccupier >= 0 && iOccupier != iOwner;
}

int NearestKept(unsigned int uFrom, int iOwner, bool bSafe)
{
    const float* const pfFrom = GalacticSim::Start().akPlanets[uFrom].afPos;
    int iBest = -1;
    double dBest = HUGE_VAL;
    for (unsigned int i = GalacticSim::Planets(); i-- > 0;)
    {
        if (!Keeps(i, iOwner) || (bSafe && Contested(i, iOwner)))
        {
            continue;
        }
        const float* const pfAt = GalacticSim::Start().akPlanets[i].afPos;
        double dDistance = 0.0;
        for (unsigned int k = 0; k < 3; ++k)
        {
            const double dAxis = (double)pfAt[k] - (double)pfFrom[k];
            dDistance += dAxis * dAxis;
        }
        if (dDistance < dBest)
        {
            dBest = dDistance;
            iBest = (int)i;
        }
    }
    return iBest;
}

int Destination(const char* pcPlanet, int iOwner)
{
    int iNamed = -1;
    int iOwned = -1;
    for (unsigned int i = GalacticSim::Planets(); i-- > 0;)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (kPlanet.bBackground)
        {
            continue;
        }
        iNamed = _stricmp(GalacticSim::PlanetName(i), pcPlanet) == 0 ? (int)i : iNamed;
        iOwned = kPlanet.iOwner == iOwner ? (int)i : iOwned;
    }
    const int iAnchor = iNamed >= 0 ? iNamed : iOwned;
    if (iAnchor < 0)
    {
        return -1;
    }
    const int iSite = Keeps((unsigned int)iAnchor, iOwner) ? iAnchor : NearestKept((unsigned int)iAnchor, iOwner, false);
    if (iSite < 0 || !Contested((unsigned int)iSite, iOwner))
    {
        return iSite;
    }
    const int iSafe = NearestKept((unsigned int)iAnchor, iOwner, true);
    return iSafe >= 0 ? iSafe : iSite;
}

void PlaceUnits(const Event& kEvent)
{
    const char* const pcType = Token(kEvent.akRewards[0], 0);
    const char* const pcPlanet = Token(kEvent.akRewards[1], 0);
    const FocDatabase::Object uType =
        pcType[0] ? FocDatabase::Find(FocDatabase::GameObjects, pcType) : FocDatabase::kNone;
    if (uType == FocDatabase::kNone)
    {
        Complain(kEvent, "finds no unit type", pcType);
        return;
    }
    if (!pcPlanet[0])
    {
        Complain(kEvent, "names no planet", "");
        return;
    }
    const int iCount = kEvent.akRewards[2].uCount ? Leading(kEvent.akRewards[2]) : 1;
    if (iCount > GalacticStory::kMaxArrivals ||
        iCount > (int)GalacticSim::ObjectRoom())
    {
        Complain(kEvent, "is refused, too many units or no room for them:", Token(kEvent.akRewards[2], 0));
        return;
    }
    const int iOwner = spTables->akPlots[kEvent.uPlot].iPlayer;
    const int iSite = Destination(pcPlanet, iOwner);
    if (iSite < 0)
    {
        Complain(kEvent, "finds no planet of its owner for", pcType);
        return;
    }
    EawLog("galactic story arrival %u %s %s x%d at %s", GalacticClock::ModeFrame(), Text(kEvent.uName),
           FocDatabase::Name(uType), iCount > 0 ? iCount : 0, GalacticSim::PlanetName((unsigned int)iSite));
    int iPlaced = 0;
    int iLast = -1;
    for (; iPlaced < iCount; ++iPlaced)
    {
        const int iObject = GalacticProduction::PlaceObject((unsigned int)iSite, iOwner, uType);
        if (iObject < 0)
        {
            break;
        }
        iLast = iObject;
    }
    if (iPlaced < iCount)
    {
        EawLog("galactic story arrival: %d of %d %s placed", iPlaced, iCount, FocDatabase::Name(uType));
    }
    GalacticFleets::Relink((unsigned int)iSite, iOwner);
    if (iLast >= 0)
    {
        GalacticStory::Arrival& kArrival = spTables->akArrivals[spTables->uArrivals++ % GalacticStory::kArrivals];
        kArrival.iPlayer = iOwner;
        kArrival.uPlanet = (unsigned int)iSite;
        kArrival.uObject = (unsigned int)iLast;
        kArrival.uObjectSerial = GalacticSim::ObjectAt(kArrival.uObject).uSerial;
    }
}

void ChangeBuildable(const Event& kEvent)
{
    const int iPlayer = spTables->akPlots[kEvent.uPlot].iPlayer;
    FocDatabase::Object auTypes[2] = {FocDatabase::kNone, FocDatabase::kNone};
    for (unsigned int i = 0; i < 2; ++i)
    {
        const char* const pcType = Token(kEvent.akRewards[i], 0);
        if (!pcType[0])
        {
            continue;
        }
        auTypes[i] = FocDatabase::Find(FocDatabase::GameObjects, pcType);
        if (auTypes[i] == FocDatabase::kNone)
        {
            Complain(kEvent, "finds no unit type", pcType);
        }
    }
    if (auTypes[0] != FocDatabase::kNone)
    {
        GalacticProduction::SetLocked(iPlayer, auTypes[0], false);
        GalacticProduction::SetUnlocked(iPlayer, auTypes[0], true);
    }
    if (auTypes[1] != FocDatabase::kNone)
    {
        GalacticProduction::SetLocked(iPlayer, auTypes[1], true);
    }
    EawLog("galactic story buildable %u %s unlock %s lock %s", GalacticClock::ModeFrame(), Text(kEvent.uName),
           auTypes[0] != FocDatabase::kNone ? FocDatabase::Name(auTypes[0]) : "-",
           auTypes[1] != FocDatabase::kNone ? FocDatabase::Name(auTypes[1]) : "-");
    char acGood[kNameSize];
    FocNumbers::Trim(GalacticTypes::Text(FocDatabase::TheConstants(), "Good_Side_Name"), acGood, sizeof(acGood));
    if (_stricmp(acGood, GalacticSim::PlayerName(iPlayer)) == 0)
    {
        GalacticTech::IncrementWhenSliced(iPlayer, "story unlock");
    }
}

void GiveCredits(const Event& kEvent)
{
    const int iPlayer = spTables->akPlots[kEvent.uPlot].iPlayer;
    EawLog("galactic story credits %u %s %s %.9g", GalacticClock::ModeFrame(), Text(kEvent.uName),
           GalacticSim::PlayerName(iPlayer), kEvent.fCredits);
    GalacticEconomy::AdjustCredits(iPlayer, kEvent.fCredits);
}

void ChangeTech(const Event& kEvent)
{
    const bool bMaximum = kEvent.uReward == GalacticStory::kRewardSetMaxTech;
    const char* const pcFaction = Token(kEvent.akRewards[0], 0);
    const char* const pcLevel = Token(kEvent.akRewards[1], 0);
    if (!pcFaction[0] || !pcLevel[0])
    {
        Complain(kEvent, "needs a faction and a level", pcFaction);
        return;
    }
    unsigned int uPlayer = 0;
    while (uPlayer < GalacticSim::Players() && _stricmp(GalacticSim::PlayerName((int)uPlayer), pcFaction) != 0)
    {
        ++uPlayer;
    }
    if (uPlayer == GalacticSim::Players())
    {
        Complain(kEvent, "finds no player of", pcFaction);
        return;
    }
    const int iRead = Leading(kEvent.akRewards[1]);
    const int iLevel = iRead < 0 && !bMaximum ? 0 : iRead;
    if (iLevel < 0 || iLevel > GalacticTech::HighestLevel())
    {
        Complain(kEvent, "is refused, no possible level:", pcLevel);
        return;
    }
    GalacticSim::SimPlayer& kPlayer = GalacticSim::EditPlayer(uPlayer);
    if (bMaximum || iLevel > kPlayer.iMaxTech)
    {
        EawLog("galactic story max tech %s %d -> %d", GalacticSim::PlayerName((int)uPlayer), kPlayer.iMaxTech, iLevel);
        kPlayer.iMaxTech = iLevel;
    }
    if (!bMaximum)
    {
        GalacticTech::SetTech((int)uPlayer, iLevel, true, true, "story");
    }
}

unsigned int FindAiFlag(int iPlayer, int iPlanet, const char* pcName)
{
    unsigned int i = 0;
    while (i < spTables->uAiFlags &&
           (spTables->akAiFlags[i].iPlayer != iPlayer || spTables->akAiFlags[i].iPlanet != iPlanet ||
            _stricmp(spTables->akAiFlags[i].acName, pcName) != 0))
    {
        ++i;
    }
    return i;
}

void RaiseAiFlag(const Event& kEvent)
{
    const char* const pcName = Token(kEvent.akRewards[0], 0);
    const char* const pcFaction = Token(kEvent.akRewards[1], 0);
    const char* const pcPlanet = Token(kEvent.akRewards[2], 0);
    if (!pcName[0] || !pcFaction[0])
    {
        Complain(kEvent, "needs a name and a faction", pcName);
        return;
    }
    unsigned int uPlayer = 0;
    while (uPlayer < GalacticSim::Players() && _stricmp(GalacticSim::PlayerName((int)uPlayer), pcFaction) != 0)
    {
        ++uPlayer;
    }
    unsigned int uPlanet = 0;
    while (pcPlanet[0] && uPlanet < GalacticSim::Planets() &&
           _stricmp(GalacticSim::PlanetName(uPlanet), pcPlanet) != 0)
    {
        ++uPlanet;
    }
    if (uPlayer == GalacticSim::Players() || (pcPlanet[0] && uPlanet == GalacticSim::Planets()))
    {
        Complain(kEvent, "finds no player or planet", uPlayer == GalacticSim::Players() ? pcFaction : pcPlanet);
        return;
    }
    const int iPlanet = pcPlanet[0] ? (int)uPlanet : -1;
    const unsigned int uFlag = FindAiFlag((int)uPlayer, iPlanet, pcName);
    if (uFlag >= GalacticStory::kMaxAiFlags)
    {
        Complain(kEvent, "is refused, the flag table is full:", pcName);
        return;
    }
    GalacticStory::AiFlag& kFlag = spTables->akAiFlags[uFlag];
    strcpy_s(kFlag.acName, pcName);
    kFlag.iPlayer = (int)uPlayer;
    kFlag.iPlanet = iPlanet;
    spTables->uAiFlags += uFlag == spTables->uAiFlags ? 1 : 0;
}

void DropStaleGoal()
{
    for (unsigned int i = spTables->uGoals; i-- > 0;)
    {
        bool bStale = spTables->akGoals[i].bGenerated;
        for (unsigned int p = spTables->uFilePlots; p < spTables->uPlots; ++p)
        {
            bStale = bStale && strcmp(spTables->akPlots[p].acName, spTables->akGoals[i].acDialog) != 0;
        }
        if (bStale)
        {
            EawLog("galactic story: the goal table is full, the old goal %s goes", spTables->akGoals[i].acTag);
            RemoveGoalAt(i);
            return;
        }
    }
}

void ShowWindow()
{
    spTables->kWindow.uSerial = ++spTables->uSerial;
    spTables->kWindow.bOpen = true;
    EawLog("galactic story window %u opens at frame %u", spTables->kWindow.uSerial, GalacticClock::ModeFrame());
    GalacticClock::Hold();
}

bool AddGoal(const Event& kEvent, bool bOffered = false)
{
    const char* const pcDialog = Text(kEvent.uDialog);
    if (!pcDialog[0])
    {
        return false;
    }
    if (spTables->uGoals >= GalacticStory::kMaxGoals)
    {
        DropStaleGoal();
    }
    if (spTables->uGoals >= GalacticStory::kMaxGoals)
    {
        EawLog("galactic story: the goal table is full (%u), dialog %s refused", GalacticStory::kMaxGoals, pcDialog);
        return false;
    }
    memmove(spTables->akGoals + 1, spTables->akGoals, spTables->uGoals * sizeof(Goal));
    ++spTables->uGoals;
    Goal& kGoal = spTables->akGoals[0];
    memset(&kGoal, 0, sizeof(kGoal));
    strcpy_s(kGoal.acDialog, pcDialog);
    strcpy_s(kGoal.acVariable, Text(kEvent.uVariable));
    if (Text(kEvent.uTag)[0])
    {
        strcpy_s(kGoal.acTag, Text(kEvent.uTag));
    }
    else
    {
        snprintf(kGoal.acTag, sizeof(kGoal.acTag), "%s_%d", pcDialog, kEvent.iChapter);
    }
    kGoal.iChapter = kEvent.iChapter;
    kGoal.iPlayer = spTables->akPlots[kEvent.uPlot].iPlayer;
    kGoal.uSerial = ++spTables->uSerial;
    kGoal.bRemoveAfterRead = kEvent.bRemoveAfterRead;
    kGoal.bGenerated = spTables->akPlots[kEvent.uPlot].bGenerated;
    kGoal.bOffered = bOffered;
    strcpy_s(kGoal.acVoice, Text(kEvent.uVoice));
    if (bOffered || !GalacticStory::Sees(GalacticSim::Local(), kGoal) || spTables->kWindow.bOpen)
    {
        return true;
    }
    if (kEvent.bPopup && !spTables->bNoDialogs)
    {
        ShowWindow();
        return true;
    }
    ++spTables->uQuietGoals;
    EawLog("galactic story quiet goal %s at frame %u%s", kGoal.acTag, GalacticClock::ModeFrame(),
           kEvent.bSound ? ", event SFXEvent_Mission_Added (phase 89)" : "");
    return true;
}

unsigned int SlotOf(unsigned int uSerial)
{
    unsigned int uSlot = 0;
    while (uSlot < spTables->uPlots && spTables->akPlots[uSlot].uSerial != uSerial)
    {
        ++uSlot;
    }
    return uSlot < spTables->uPlots ? uSlot : kNone;
}

void StartRandom(const Event& kEvent)
{
    if (spTables->bNoDialogs)
    {
        Complain(kEvent, "makes no plot,", "the story dialogs are off");
        return;
    }
    if (spTables->kOffer.uSerial)
    {
        Complain(kEvent, "makes no plot, an offer waits:", spTables->akPlots[SlotOf(spTables->kOffer.uSerial)].acName);
        return;
    }
    const int iPlot = GalacticStory::MakeRandomPlot(*spTables);
    if (iPlot < 0)
    {
        return;
    }
    const Plot& kPlot = spTables->akPlots[iPlot];
    if (!AddGoal(spTables->akEvents[GalacticStory::FindEvent(kPlot, "RANDOM_TRIGGER_0")], true))
    {
        GalacticStory::RemovePlot(*spTables, (unsigned int)iPlot);
        return;
    }
    spTables->kOffer.uSerial = kPlot.uSerial;
    spTables->kOffer.uGoal = spTables->akGoals[0].uSerial;
    spTables->kOffer.iPlayer = kPlot.iPlayer;
    GalacticClock::Hold();
}

void SweepPlots()
{
    for (unsigned int p = spTables->uFilePlots; p < spTables->uPlots; ++p)
    {
        const Plot& kPlot = spTables->akPlots[p];
        bool bDone = kPlot.uSerial && kPlot.uSerial != spTables->kOffer.uSerial;
        for (unsigned int e = kPlot.uFirst; bDone && e < kPlot.uFirst + kPlot.uEvents; ++e)
        {
            bDone = spTables->akEvents[e].bTriggered;
        }
        if (bDone)
        {
            EawLog("galactic story random plot %s is done", kPlot.acName);
            GalacticStory::RemovePlot(*spTables, p);
        }
    }
}

void ApplyReward(const Event& kEvent)
{
    switch (kEvent.uReward)
    {
    case kNone:
        break;
    case GalacticStory::kRewardTriggerEvent:
        TriggerNamed(kEvent);
        break;
    case GalacticStory::kRewardResetEvent:
        ResetNamed(kEvent);
        break;
    case GalacticStory::kRewardResetBranch:
        ResetBranch(kEvent);
        break;
    case GalacticStory::kRewardDisableBranch:
        DisableBranch(kEvent);
        break;
    case GalacticStory::kRewardDisableEvent:
        DisableNamed(kEvent);
        break;
    case GalacticStory::kRewardSetFlag:
    case GalacticStory::kRewardIncrementFlag:
        ChangeFlag(kEvent);
        break;
    case GalacticStory::kRewardElement:
        SwitchOn(kEvent);
        break;
    case GalacticStory::kRewardRemoveGoal:
    case GalacticStory::kRewardGoalCompleted:
        EndGoal(kEvent);
        break;
    case GalacticStory::kRewardAddObjective:
    case GalacticStory::kRewardRemoveObjective:
    case GalacticStory::kRewardObjectiveComplete:
    case GalacticStory::kRewardObjectiveFailed:
    case GalacticStory::kRewardUpdateObjective:
    case GalacticStory::kRewardRemoveObjectives:
    case GalacticStory::kRewardShowObjectives:
        ChangeObjective(kEvent);
        break;
    case GalacticStory::kRewardScreenText:
        ShowText(kEvent);
        break;
    case GalacticStory::kRewardSpawnHero:
    case GalacticStory::kRewardUniqueUnit:
        PlaceUnits(kEvent);
        break;
    case GalacticStory::kRewardBuildable:
        ChangeBuildable(kEvent);
        break;
    case GalacticStory::kRewardCredits:
        GiveCredits(kEvent);
        break;
    case GalacticStory::kRewardSetTech:
    case GalacticStory::kRewardSetMaxTech:
        ChangeTech(kEvent);
        break;
    case GalacticStory::kRewardRandomStory:
        StartRandom(kEvent);
        break;
    case GalacticStory::kRewardTriggerAi:
        RaiseAiFlag(kEvent);
        break;
    default:
        if (!spTables->abRewardLogged[kEvent.uReward])
        {
            spTables->abRewardLogged[kEvent.uReward] = true;
            EawLog("galactic story: reward %s is not built (%s)", GalacticStory::RewardName(kEvent.uReward),
                   GalacticStory::RewardOwner(kEvent.uReward));
        }
        break;
    }
}

void Remember(const Event& kEvent, GalacticStory::Why eWhy)
{
    GalacticStory::Triggered& kRow = spTables->akTriggered[spTables->uTriggered % GalacticStory::kHistory];
    kRow.uSerial = ++spTables->uTriggered;
    kRow.uFrame = GalacticClock::ModeFrame();
    strcpy_s(kRow.acPlot, spTables->akPlots[kEvent.uPlot].acName);
    strcpy_s(kRow.acEvent, Text(kEvent.uName));
    char acTimes[32] = "";
    if (kEvent.uFired > 1)
    {
        snprintf(acTimes, sizeof(acTimes), ", time %u", kEvent.uFired);
    }
    EawLog("galactic story trigger %u %s %s by %s%s", kRow.uFrame, kRow.acPlot, kRow.acEvent, kapcWhys[eWhy], acTimes);
    if (kEvent.uFired == GalacticStory::kShownRepeats)
    {
        EawLog("galactic story %s: event %s repeats, only its times 16, 32, 64 and so on are logged from here",
               kRow.acPlot, kRow.acEvent);
    }
}

bool Admitted(Event& kEvent)
{
    if (spTables->uDepth > GalacticStory::kMaxDepth)
    {
        if (!kEvent.bDeepLogged)
        {
            kEvent.bDeepLogged = true;
            EawLog("galactic story %s: event %s refused, the trigger chain is deeper than %u",
                   spTables->akPlots[kEvent.uPlot].acName, Text(kEvent.uName), GalacticStory::kMaxDepth);
        }
        return false;
    }
    if (spTables->uTriggers >= GalacticStory::kMaxTriggers)
    {
        if (!spTables->bBudgetLogged)
        {
            spTables->bBudgetLogged = true;
            if (GalacticStory::FirstOrDoubling(spTables->uBudgetRuns))
            {
                EawLog("galactic story %s: event %s refused, more than %u triggers in one frame, time %u",
                       spTables->akPlots[kEvent.uPlot].acName, Text(kEvent.uName), GalacticStory::kMaxTriggers,
                       spTables->uBudgetRuns);
            }
        }
        return false;
    }
    ++spTables->uTriggers;
    return true;
}

bool Compares(int iFlag, int iValue, const char* pcComparison)
{
    if (strcmp(pcComparison, "LESS_THAN") == 0)
    {
        return iFlag < iValue;
    }
    if (strcmp(pcComparison, "EQUAL_TO") == 0)
    {
        return iFlag == iValue;
    }
    if (strcmp(pcComparison, "GREATER_THAN_EQUAL_TO") == 0)
    {
        return iFlag >= iValue;
    }
    if (strcmp(pcComparison, "LESS_THAN_EQUAL_TO") == 0)
    {
        return iFlag <= iValue;
    }
    return strcmp(pcComparison, "NOT_EQUAL_TO") != 0 && iFlag > iValue;
}

void CheckElapsed(unsigned int uEvent)
{
    Event& kEvent = spTables->akEvents[uEvent];
    if (kEvent.uKind != GalacticStory::kEventElapsed || !Alive(kEvent))
    {
        return;
    }
    const unsigned int uNow = GalacticClock::ModeFrame();
    if (!kEvent.bClock)
    {
        kEvent.bClock = true;
        kEvent.uLast = uNow;
        return;
    }
    if (!GalacticClock::Paused() && uNow > kEvent.uLast)
    {
        kEvent.uElapsed += uNow - kEvent.uLast;
    }
    kEvent.uLast = uNow;
    if (kEvent.uElapsed >= kEvent.uDuration)
    {
        GalacticStory::Trigger(uEvent, GalacticStory::kWhyEvent);
    }
}

void CheckInactive(unsigned int uEvent)
{
    Event& kEvent = spTables->akEvents[uEvent];
    if (!kEvent.uInactiveDelay || !Alive(kEvent))
    {
        return;
    }
    const unsigned int uNow = GalacticClock::ModeFrame();
    if (!kEvent.bIdle)
    {
        kEvent.bIdle = true;
        kEvent.uIdle = uNow;
    }
    else if (uNow - kEvent.uIdle >= kEvent.uInactiveDelay)
    {
        GalacticStory::Trigger(uEvent, GalacticStory::kWhyInactive);
    }
}

void CheckFlags(unsigned int uEvent)
{
    const Event& kEvent = spTables->akEvents[uEvent];
    if (kEvent.uKind != GalacticStory::kEventFlag || !Alive(kEvent))
    {
        return;
    }
    const unsigned int uSerial = spTables->akPlots[kEvent.uPlot].uSerial;
    const Slot& kNames = kEvent.akParams[0];
    for (unsigned int i = 0; spTables->akPlots[kEvent.uPlot].uSerial == uSerial && i < kNames.uCount; ++i)
    {
        const Flag* const pFlag = GalacticStory::FindFlag(Token(kNames, i));
        if (pFlag && Compares(pFlag->iValue, kEvent.iValue, Token(kEvent.akParams[2], 0)))
        {
            GalacticStory::Trigger(uEvent, GalacticStory::kWhyEvent);
        }
    }
}

void CheckTech(unsigned int uEvent, int iLevel)
{
    Event& kEvent = spTables->akEvents[uEvent];
    if (kEvent.uKind != GalacticStory::kEventTech || !Alive(kEvent))
    {
        return;
    }
    if (kEvent.iValue == -1)
    {
        const bool bChanged = kEvent.bTechKnown && kEvent.iTech != iLevel;
        kEvent.bTechKnown = true;
        kEvent.iTech = iLevel;
        if (!bChanged)
        {
            return;
        }
    }
    else if (iLevel < kEvent.iValue)
    {
        return;
    }
    GalacticStory::Trigger(uEvent, GalacticStory::kWhyEvent);
}

template <typename Fn>
void WalkActive(Fn fnEvent)
{
    WalkPlots([&](const Plot& kPlot) {
        if (kPlot.bActive)
        {
            WalkEvents((unsigned int)(&kPlot - spTables->akPlots), fnEvent);
        }
    });
}
}

namespace
{
bool Listed(const Slot& kNames, const char* pcName)
{
    const char* pcToken = Text(kNames.uFirst);
    for (unsigned int i = 0; i < kNames.uCount; ++i, pcToken += strlen(pcToken) + 1)
    {
        if (_stricmp(pcToken, pcName) == 0)
        {
            return true;
        }
    }
    return false;
}

int Whole(const Slot& kSlot, unsigned int uToken, int iFallback)
{
    const char* pcToken = Token(kSlot, uToken);
    pcToken += *pcToken == '+' ? 1 : 0;
    const char* const pcEnd = pcToken + strlen(pcToken);
    int iValue = 0;
    const std::from_chars_result kResult = std::from_chars(pcToken, pcEnd, iValue);
    return kResult.ec == std::errc() && kResult.ptr == pcEnd ? iValue : iFallback;
}

bool Passes(const Slot& kFilter, int iPlayer, int iOwner)
{
    const FocDatabase::Object uOwn = GalacticSim::Player((unsigned int)iPlayer).uFaction;
    const FocDatabase::Object uOther =
        GalacticSim::ValidPlayer(iOwner) ? GalacticSim::Player((unsigned int)iOwner).uFaction : FocDatabase::kNone;
    const bool bFriendly = iOwner == iPlayer || GalacticTypes::Allied(uOwn, uOther);
    const bool bEnemy = !bFriendly && GalacticTypes::Enemies(uOwn, uOther);
    const char* const pcFilter = Token(kFilter, 0);
    if (strcmp(pcFilter, "FILTER_FRIENDLY_ONLY") == 0)
    {
        return bFriendly;
    }
    if (strcmp(pcFilter, "FILTER_NEUTRAL_ONLY") == 0)
    {
        return !bFriendly && !bEnemy;
    }
    if (strcmp(pcFilter, "FILTER_ENEMY_ONLY") == 0)
    {
        return bEnemy;
    }
    if (strcmp(pcFilter, "FILTER_FRIENDLY_AND_NEUTRAL") == 0)
    {
        return !bEnemy;
    }
    if (strcmp(pcFilter, "FILTER_ENEMY_AND_NEUTRAL") == 0)
    {
        return !bFriendly;
    }
    return strcmp(pcFilter, "FILTER_FRIENDLY_AND_ENEMY") != 0 || bFriendly || bEnemy;
}

bool OfKind(const Slot& kDomain, bool bSpace)
{
    const char* const pcDomain = Token(kDomain, 0);
    return !kDomain.uCount || strcmp(pcDomain, "EITHER") == 0 || (strcmp(pcDomain, "SPACE") == 0) == bSpace;
}

bool CountDown(Event& kEvent, const Slot& kTypes, const Slot& kCounts, FocDatabase::Object uType)
{
    const char* const pcType = FocDatabase::Name(uType);
    for (unsigned int i = 0; i < kTypes.uCount; ++i)
    {
        if (_stricmp(Token(kTypes, i), pcType) != 0)
        {
            continue;
        }
        if (!kEvent.bCounted)
        {
            kEvent.bCounted = true;
            for (unsigned int t = 0; t < kTypes.uCount; ++t)
            {
                const int iCount = Whole(kCounts, t, 1);
                kEvent.aiLeft[t] = iCount > 1 ? iCount : 1;
            }
        }
        kEvent.aiLeft[i] -= kEvent.aiLeft[i] > 0 ? 1 : 0;
        return kEvent.aiLeft[i] == 0;
    }
    return false;
}

bool CountTo(Event& kEvent, int iWanted)
{
    if (!kEvent.bCounted)
    {
        kEvent.bCounted = true;
        kEvent.aiLeft[0] = iWanted > 1 ? iWanted : 1;
    }
    kEvent.aiLeft[0] -= kEvent.aiLeft[0] > 0 ? 1 : 0;
    return kEvent.aiLeft[0] == 0;
}

bool Holds(const Notice& kNotice, const char* pcType)
{
    for (unsigned int i = 0; i < kNotice.uTypes; ++i)
    {
        if (_stricmp(FocDatabase::Name(spTables->auNoticeTypes[kNotice.uFirstType + i]), pcType) == 0)
        {
            return true;
        }
    }
    return false;
}

bool Travelled(const Event& kEvent, int iPlayer, const Notice& kNotice)
{
    const Slot* const pkParams = kEvent.akParams;
    const bool bSeen = !kNotice.bStealth || Whole(pkParams[4], 0, 0) != 0;
    if (!pkParams[0].uCount)
    {
        return bSeen;
    }
    if (!Listed(pkParams[0], GalacticSim::PlanetName(kNotice.uPlanet)))
    {
        return false;
    }
    if (!kNotice.bFleet)
    {
        return true;
    }
    if (!Passes(pkParams[1], iPlayer, kNotice.iOwner))
    {
        return false;
    }
    for (unsigned int i = 0; i < pkParams[2].uCount; ++i)
    {
        if (!Holds(kNotice, Token(pkParams[2], i)))
        {
            return false;
        }
    }
    if (!pkParams[2].uCount)
    {
        return bSeen;
    }
    return Whole(pkParams[5], 0, 0) == 0 || kNotice.uMembers == pkParams[2].uCount;
}

bool Matches(Event& kEvent, int iPlayer, const Notice& kNotice)
{
    const Slot* const pkParams = kEvent.akParams;
    const char* const pcPlanet =
        kNotice.uPlanet < GalacticSim::Planets() ? GalacticSim::PlanetName(kNotice.uPlanet) : "";
    switch (kEvent.uKind)
    {
    case GalacticStory::kEventEnter:
    case GalacticStory::kEventLandOn:
        return Travelled(kEvent, iPlayer, kNotice);
    case GalacticStory::kEventMove:
    case GalacticStory::kEventDeploy:
        return Listed(pkParams[0], FocDatabase::Name(kNotice.uType)) && Listed(pkParams[1], pcPlanet);
    case GalacticStory::kEventConquer:
        return (!pkParams[0].uCount || Listed(pkParams[0], pcPlanet)) &&
               Passes(pkParams[2], iPlayer, kNotice.iOwner) && CountTo(kEvent, Whole(pkParams[1], 0, 1));
    case GalacticStory::kEventConstruct:
        return Passes(pkParams[2], iPlayer, kNotice.iOwner) &&
               CountDown(kEvent, pkParams[0], pkParams[1], kNotice.uType);
    case GalacticStory::kEventConstructLevel:
        return Listed(pkParams[0], pcPlanet) && OfKind(pkParams[2], kNotice.bSpace) &&
               kNotice.iValue >= Whole(pkParams[1], 0, 1);
    case GalacticStory::kEventAccumulate:
        return Compares(kNotice.iValue, Whole(pkParams[0], 0, 0), Token(pkParams[1], 0));
    case GalacticStory::kEventDestroy:
        return (!pkParams[1].uCount ||
                (Listed(pkParams[1], pcPlanet) && Passes(pkParams[3], iPlayer, kNotice.iOwner))) &&
               CountDown(kEvent, pkParams[0], pkParams[2], kNotice.uType);
    case GalacticStory::kEventDestroyBase:
        return (!pkParams[0].uCount || Listed(pkParams[0], pcPlanet)) && OfKind(pkParams[1], kNotice.bSpace) &&
               Passes(pkParams[2], iPlayer, kNotice.iOwner);
    case GalacticStory::kEventWinBattles:
        return OfKind(pkParams[1], kNotice.bSpace) && CountTo(kEvent, Whole(pkParams[0], 0, 1)) &&
               (!pkParams[3].uCount || Listed(pkParams[3], pcPlanet));
    case GalacticStory::kEventDefeatHero:
        return Passes(pkParams[2], iPlayer, kNotice.iOwner) &&
               CountDown(kEvent, pkParams[0], pkParams[1], kNotice.uType);
    default:
        return false;
    }
}

void Deliver(unsigned int uFrom, unsigned int uFromType)
{
    for (unsigned int i = uFrom; i < spTables->uNotices; ++i)
    {
        const Notice kNotice = spTables->akNotices[i];
        WalkActive([&](unsigned int uEvent) {
            Event& kEvent = spTables->akEvents[uEvent];
            const int iPlayer = spTables->akPlots[kEvent.uPlot].iPlayer;
            if (kEvent.uKind == kNotice.uKind && Alive(kEvent) &&
                (kNotice.iPlayer < 0 || kNotice.iPlayer == iPlayer) && Matches(kEvent, iPlayer, kNotice))
            {
                GalacticStory::Trigger(uEvent, GalacticStory::kWhyEvent);
            }
        });
    }
    spTables->uNotices = uFrom;
    spTables->uNoticeTypes = uFromType;
}

bool Hears(unsigned int uKind)
{
    return spTables && spTables->auHeard[uKind] != 0;
}

Notice NewNotice(unsigned int uKind, unsigned int uPlanet, int iOwner)
{
    Notice kNotice = {};
    kNotice.uKind = uKind;
    kNotice.iPlayer = -1;
    kNotice.uPlanet = uPlanet;
    kNotice.uType = FocDatabase::kNone;
    kNotice.iOwner = iOwner;
    return kNotice;
}

void Put(const Notice& kNotice)
{
    if (!Hears(kNotice.uKind))
    {
        return;
    }
    if (spTables->uNotices >= GalacticStory::kMaxNotices ||
        kNotice.uFirstType + kNotice.uTypes > GalacticStory::kMaxNoticeTypes)
    {
        if (!spTables->bRingLogged)
        {
            spTables->bRingLogged = true;
            if (GalacticStory::FirstOrDoubling(spTables->uRingRuns))
            {
                EawLog("galactic story: more than %u notices in one frame, the rest refused, time %u",
                       GalacticStory::kMaxNotices, spTables->uRingRuns);
            }
        }
        return;
    }
    spTables->akNotices[spTables->uNotices++] = kNotice;
}

void AddType(Notice& kNotice, FocDatabase::Object uType)
{
    if (spTables->uNoticeTypes >= GalacticStory::kMaxNoticeTypes)
    {
        kNotice.uFirstType = GalacticStory::kMaxNoticeTypes;
        kNotice.uTypes = 1;
        return;
    }
    FocDatabase::Object* const puTypes = spTables->auNoticeTypes + kNotice.uFirstType;
    unsigned int uAt = 0;
    while (uAt < kNotice.uTypes && puTypes[uAt] < uType)
    {
        ++uAt;
    }
    if (uType == FocDatabase::kNone || (uAt < kNotice.uTypes && puTypes[uAt] == uType))
    {
        return;
    }
    memmove(puTypes + uAt + 1, puTypes + uAt, (kNotice.uTypes - uAt) * sizeof(puTypes[0]));
    puTypes[uAt] = uType;
    ++kNotice.uTypes;
    ++spTables->uNoticeTypes;
}

Notice FleetNotice(unsigned int uKind, unsigned int uFleet, unsigned int uPlanet)
{
    Notice kNotice = NewNotice(uKind, uPlanet, GalacticFleets::At(uFleet).iOwner);
    kNotice.bFleet = true;
    kNotice.bStealth = GalacticPaths::AllStealth(uFleet);
    kNotice.uFirstType = spTables->uNoticeTypes;
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        ++kNotice.uMembers;
        AddType(kNotice, GalacticSim::ObjectAt(u).uType);
        AddType(kNotice, GalacticSim::ObjectAt(u).uCarries);
    }
    return kNotice;
}

void PutMoves(const Notice& kLink)
{
    const bool bHeld = kLink.uFirstType + kLink.uTypes <= GalacticStory::kMaxNoticeTypes;
    for (unsigned int i = 0; bHeld && Hears(GalacticStory::kEventMove) && i < kLink.uTypes; ++i)
    {
        const FocDatabase::Object uType = spTables->auNoticeTypes[kLink.uFirstType + i];
        if (GalacticAbilities::IsHero(uType))
        {
            Notice kMove = NewNotice(GalacticStory::kEventMove, kLink.uPlanet, kLink.iOwner);
            kMove.uType = uType;
            Put(kMove);
        }
    }
}

void PutBuilt(unsigned int uPlanet, int iOwner, FocDatabase::Object uType)
{
    Notice kNotice = NewNotice(GalacticStory::kEventConstruct, uPlanet, iOwner);
    kNotice.uType = uType;
    Put(kNotice);
}

void TellStart()
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const unsigned int uNotices = spTables->uNotices;
    const unsigned int uNoticeTypes = spTables->uNoticeTypes;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const FocCampaign::Planet& kPlanet = kStart.akPlanets[p];
        if (kPlanet.uStation != FocDatabase::kNone)
        {
            PutBuilt(p, -1, kPlanet.uStation);
            GalacticStory::BaseRaised(p, kPlanet.iStationLevel, true);
            Deliver(uNotices, uNoticeTypes);
        }
        int iGround = 0;
        for (unsigned int f = 0; f < kStart.uForces; ++f)
        {
            const FocCampaign::Force& kForce = kStart.akForces[f];
            if (kForce.uPlanet != p)
            {
                continue;
            }
            const bool bCarries = kForce.uCarries != FocDatabase::kNone;
            if (kForce.uKind == FocCampaign::kForceFleet)
            {
                int iOwner = -1;
                for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
                {
                    iOwner = GalacticSim::Player(i).uFaction == kForce.uOwner ? (int)i : iOwner;
                }
                Notice kLink = NewNotice(GalacticStory::kEventEnter, p, iOwner);
                kLink.bFleet = true;
                kLink.uFirstType = spTables->uNoticeTypes;
                if (bCarries && kForce.uCarries != kForce.uType)
                {
                    kLink.uMembers = 1;
                    kLink.bStealth = GalacticProduction::IsStealth(kForce.uCarries);
                    AddType(kLink, kForce.uType);
                    AddType(kLink, kForce.uCarries);
                }
                Put(kLink);
                PutMoves(kLink);
            }
            PutBuilt(p, -1, bCarries ? kForce.uCarries : kForce.uType);
            if (kForce.uKind == FocCampaign::kForceGroundStructure)
            {
                iGround += iGround < FocCampaign::kMaxStationLevel ? 1 : 0;
                GalacticStory::BaseRaised(p, iGround, false);
            }
            Deliver(uNotices, uNoticeTypes);
        }
    }
}

void NoticeBases()
{
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (spTables->aiStationLevel[i] > 0 && kPlanet.iStationLevel <= 0)
        {
            Notice kNotice = NewNotice(GalacticStory::kEventDestroyBase, i, spTables->aiStationOwner[i]);
            kNotice.bSpace = true;
            Put(kNotice);
        }
        spTables->aiStationLevel[i] = kPlanet.iStationLevel;
        spTables->aiStationOwner[i] = kPlanet.iStationOwner;
    }
}
}

namespace
{
void DropCalls(const Plot& kPlot)
{
    for (unsigned int e = kPlot.uFirst; e < kPlot.uFirst + kPlot.uEvents; ++e)
    {
        spTables->uCallsWaiting -= spTables->akEvents[e].bCallWaits ? 1 : 0;
        spTables->akEvents[e].bCallWaits = false;
    }
}

void EndCalls(Plot& kPlot)
{
    kPlot.iScript = kNoScript;
    DropCalls(kPlot);
}

void MakeCallWait(Event& kEvent, unsigned int uOrder)
{
    if (!kEvent.bCallWaits)
    {
        kEvent.bCallWaits = true;
        kEvent.uCallOrder = uOrder;
        ++spTables->uCallsWaiting;
    }
}

bool CallEvent(Event& kEvent, unsigned int uOrder)
{
    Plot& kPlot = spTables->akPlots[kEvent.uPlot];
    switch (spScripts->pfnTrigger(kPlot.iScript, Text(kEvent.uName)))
    {
    case GalacticStory::kScriptWaits:
        MakeCallWait(kEvent, uOrder);
        return false;
    case GalacticStory::kScriptEnded:
        EndCalls(kPlot);
        break;
    default:
        break;
    }
    return true;
}

void RunCalls()
{
    if (!spScripts || !spTables->uCallsWaiting || spTables->bCalling)
    {
        return;
    }
    static unsigned int sauCalls[GalacticStory::kMaxEvents];
    unsigned int uCalls = 0;
    for (unsigned int w = 0; w < spTables->uWalk; ++w)
    {
        const Plot& kPlot = spTables->akPlots[spTables->auWalk[w]];
        for (unsigned int e = kPlot.uFirst; kPlot.iScript > 0 && e < kPlot.uFirst + kPlot.uEvents; ++e)
        {
            if (spTables->akEvents[e].bCallWaits)
            {
                sauCalls[uCalls++] = e;
            }
        }
    }
    std::sort(sauCalls, sauCalls + uCalls, [](unsigned int uLeft, unsigned int uRight) {
        return spTables->akEvents[uLeft].uCallOrder < spTables->akEvents[uRight].uCallOrder;
    });
    spTables->bCalling = true;
    for (unsigned int i = 0; i < uCalls; ++i)
    {
        Event& kEvent = spTables->akEvents[sauCalls[i]];
        if (!kEvent.bCallWaits)
        {
            continue;
        }
        kEvent.bCallWaits = false;
        --spTables->uCallsWaiting;
        if (!CallEvent(kEvent, kEvent.uCallOrder))
        {
            break;
        }
    }
    spTables->bCalling = false;
}

void TellScript(Event& kEvent)
{
    const Plot& kPlot = spTables->akPlots[kEvent.uPlot];
    if (!spScripts || !kPlot.acScript[0] || kPlot.iScript == kNoScript)
    {
        return;
    }
    const unsigned int uOrder = ++spTables->uCalls;
    if (spTables->uCallsWaiting || !kPlot.iScript)
    {
        MakeCallWait(kEvent, uOrder);
        return;
    }
    if (CallEvent(kEvent, uOrder))
    {
        RunCalls();
    }
}

bool HasCall(const Plot& kPlot)
{
    bool bFound = false;
    for (unsigned int e = kPlot.uFirst; spTables->uCallsWaiting && !bFound && e < kPlot.uFirst + kPlot.uEvents; ++e)
    {
        bFound = spTables->akEvents[e].bCallWaits;
    }
    return bFound;
}

void Attach(Plot& kPlot)
{
    if (kPlot.acScript[0] && !kPlot.iScript)
    {
        kPlot.iScript = spScripts->pfnAttach(kPlot.acName, kPlot.acScript);
        if (kPlot.iScript == kNoScript)
        {
            DropCalls(kPlot);
        }
    }
}

void ServiceScript(Plot& kPlot)
{
    if (!spScripts)
    {
        return;
    }
    Attach(kPlot);
    if (kPlot.iScript <= 0 || HasCall(kPlot))
    {
        return;
    }
    if (spScripts->pfnPump(kPlot.iScript) == GalacticStory::kScriptEnded)
    {
        EndCalls(kPlot);
    }
    RunCalls();
}

bool Notified(const Event& kEvent, const char* pcName)
{
    bool bFound = false;
    for (unsigned int i = 1; i < GalacticStory::kEventParams && !bFound; ++i)
    {
        bFound = Listed(kEvent.akParams[i], pcName);
    }
    return bFound;
}
}

bool GalacticStory::Begin(const FocCampaign::Start& kStart)
{
    End();
    spTables = (Tables*)EawAlloc(sizeof(Tables));
    if (!spTables)
    {
        EawLog("galactic story: out of memory for its tables (%u bytes)", (unsigned int)sizeof(Tables));
        return false;
    }
    memset(spTables, 0, sizeof(Tables));
    LoadPlots(*spTables, kStart);
    CheckRandom(*spTables);
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        spTables->aiStationLevel[i] = GalacticSim::Planet(i).iStationLevel;
        spTables->aiStationOwner[i] = GalacticSim::Planet(i).iStationOwner;
    }
    EawLog("galactic story tables: plots %u/%u events %u/%u text %u/%u links %u/%u, %u bytes", spTables->uPlots,
           kMaxPlots, spTables->uEvents, kMaxEvents, spTables->uText, kTextSize, spTables->uLinks, kMaxLinks,
           (unsigned int)sizeof(Tables));
    return true;
}

void GalacticStory::End()
{
    EawFree(spTables);
    spTables = 0;
}

void GalacticStory::Service()
{
    if (!spTables)
    {
        return;
    }
    if (!spTables->bStarted)
    {
        spTables->bStarted = true;
        TellStart();
        for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
        {
            TechChanged((int)i, GalacticSim::Player(i).iTech);
        }
    }
    RunCalls();
    NoticeBases();
    Deliver(0, 0);
    spTables->bRingLogged = false;
    WalkActive(CheckElapsed);
    WalkPlots([](Plot& kPlot) {
        ServiceScript(kPlot);
        if (kPlot.bActive)
        {
            const unsigned int uPlot = (unsigned int)(&kPlot - spTables->akPlots);
            WalkEvents(uPlot, CheckInactive);
            WalkEvents(uPlot, CheckFlags);
        }
    });
    SweepPlots();
    spTables->uTriggers = 0;
    spTables->bBudgetLogged = false;
}

void GalacticStory::TechChanged(int iPlayer, int iLevel)
{
    if (!spTables || !spTables->bStarted)
    {
        return;
    }
    WalkActive([&](unsigned int uEvent) {
        if (spTables->akPlots[spTables->akEvents[uEvent].uPlot].iPlayer == iPlayer)
        {
            CheckTech(uEvent, iLevel);
        }
    });
}

void GalacticStory::Trigger(unsigned int uEvent, Why eWhy)
{
    if (!spTables || uEvent >= kMaxEvents)
    {
        return;
    }
    Event& kEvent = spTables->akEvents[uEvent];
    if (kEvent.bDisabled)
    {
        return;
    }
    if (kEvent.uInactiveDelay && eWhy != kWhyInactive)
    {
        kEvent.bIdle = true;
        kEvent.uIdle = GalacticClock::ModeFrame();
        return;
    }
    const bool bMuted = EawMuteLog(false);
    if (!Admitted(kEvent))
    {
        EawMuteLog(bMuted);
        return;
    }
    const Plot& kPlot = spTables->akPlots[kEvent.uPlot];
    const unsigned int uSerial = kPlot.uSerial;
    ++spTables->uDepth;
    TellScript(kEvent);
    if (kPlot.uSerial != uSerial)
    {
        --spTables->uDepth;
        EawMuteLog(bMuted);
        return;
    }
    kEvent.bTriggered = true;
    EawMuteLog(!FirstOrDoubling(kEvent.uFired));
    Remember(kEvent, eWhy);
    const unsigned int uNotices = spTables->uNotices;
    const unsigned int uNoticeTypes = spTables->uNoticeTypes;
    ApplyReward(kEvent);
    Deliver(uNotices, uNoticeTypes);
    if (kPlot.uSerial == uSerial)
    {
        AddGoal(kEvent);
    }
    for (unsigned int i = 0; kPlot.uSerial == uSerial && i < kEvent.kDependants.uCount; ++i)
    {
        Activate(spTables->auDependants[kEvent.kDependants.uFirst + i]);
    }
    if (kPlot.uSerial == uSerial && kEvent.bPerpetual)
    {
        Rearm(kEvent);
    }
    --spTables->uDepth;
    EawMuteLog(bMuted);
}

bool GalacticStory::FirstOrDoubling(unsigned int& uCount, unsigned int uFirst)
{
    ++uCount;
    return uCount <= uFirst || (uCount & (uCount - 1)) == 0;
}

int GalacticStory::WholeCredits(float fCredits)
{
    if (!(fCredits > -2147483648.0f))
    {
        return INT_MIN;
    }
    return fCredits < 2147483648.0f ? (int)fCredits : INT_MAX;
}

void GalacticStory::FleetLinked(unsigned int uFleet, unsigned int uPlanet)
{
    if (Hears(kEventEnter) || Hears(kEventMove))
    {
        const Notice kLink = FleetNotice(kEventEnter, uFleet, uPlanet);
        Put(kLink);
        PutMoves(kLink);
    }
}

void GalacticStory::TransportLanded(unsigned int uFleet, unsigned int uObject, unsigned int uPlanet)
{
    if (Hears(kEventLandOn))
    {
        Put(FleetNotice(kEventLandOn, uFleet, uPlanet));
    }
    const FocDatabase::Object uCarries = GalacticSim::ObjectAt(uObject).uCarries;
    if (Hears(kEventDeploy) && GalacticAbilities::IsHero(uCarries))
    {
        Notice kNotice = NewNotice(kEventDeploy, uPlanet, GalacticSim::ObjectAt(uObject).iOwner);
        kNotice.uType = uCarries;
        Put(kNotice);
    }
}

void GalacticStory::LandingOrdered(unsigned int uFleet, unsigned int uPlanet)
{
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType &&
            !GalacticProduction::PlanetRestricts(uPlanet, kObject.uCarries))
        {
            TransportLanded(uFleet, u, uPlanet);
        }
    }
}

void GalacticStory::HeroLanded(unsigned int uActor, unsigned int uPlanet)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uActor);
    Notice kNotice = NewNotice(kEventLandOn, uPlanet, kObject.iOwner);
    Put(kNotice);
    kNotice.uKind = kEventDeploy;
    kNotice.uType = GalacticSim::HeldType(kObject);
    Put(kNotice);
}

void GalacticStory::Constructed(unsigned int uPlanet, FocDatabase::Object uType)
{
    PutBuilt(uPlanet, GalacticSim::Planet(uPlanet).iOwner, uType);
}

void GalacticStory::BaseRaised(unsigned int uPlanet, int iLevel, bool bSpace)
{
    if (iLevel > 0)
    {
        Notice kNotice = NewNotice(kEventConstructLevel, uPlanet, -1);
        kNotice.iValue = iLevel;
        kNotice.bSpace = bSpace;
        Put(kNotice);
    }
}

void GalacticStory::Conquered(unsigned int uPlanet)
{
    Put(NewNotice(kEventConquer, uPlanet, GalacticSim::Planet(uPlanet).iOwner));
}

void GalacticStory::ObjectLost(unsigned int uObject, unsigned int uPlanet)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const FocDatabase::Object uOriginal = GalacticSim::HeldType(kObject);
    Notice kNotice = NewNotice(kEventDestroy, uPlanet, kObject.iOwner);
    kNotice.uType = kObject.uType;
    Put(kNotice);
    kNotice.uType = uOriginal;
    if (uOriginal != kObject.uType)
    {
        Put(kNotice);
    }
    if (GalacticAutoResolve::NamedHero(uOriginal))
    {
        kNotice.uKind = kEventDefeatHero;
        Put(kNotice);
    }
}

void GalacticStory::BattleWon(int iPlayer, unsigned int uPlanet, bool bSpace)
{
    if (GalacticSim::ValidPlayer(iPlayer))
    {
        Notice kNotice = NewNotice(kEventWinBattles, uPlanet, iPlayer);
        kNotice.iPlayer = iPlayer;
        kNotice.bSpace = bSpace;
        Put(kNotice);
    }
}

void GalacticStory::CreditsChanged(int iPlayer)
{
    const float fCredits = GalacticSim::Player((unsigned int)iPlayer).fCredits;
    Notice kNotice = NewNotice(kEventAccumulate, GalacticFleets::kNoPlanet, iPlayer);
    kNotice.iPlayer = iPlayer;
    kNotice.iValue = WholeCredits(fCredits);
    Put(kNotice);
}

bool GalacticStory::SetFlag(const char* pcName, int iValue)
{
    if (!spTables)
    {
        return false;
    }
    Flag* pFlag = const_cast<Flag*>(FindFlag(pcName));
    if (!pFlag)
    {
        if (!pcName[0] || strlen(pcName) >= kNameSize || spTables->uFlags >= kMaxFlags)
        {
            EawLog("galactic story: flag '%.127s' refused, %u of %u flags", pcName, spTables->uFlags, kMaxFlags);
            return false;
        }
        pFlag = &spTables->akFlags[spTables->uFlags++];
        Upper(pcName, pFlag->acName, sizeof(pFlag->acName));
    }
    pFlag->iValue = iValue;
    return true;
}

const GalacticStory::Flag* GalacticStory::FindFlag(const char* pcName)
{
    char acName[kNameSize];
    Upper(pcName, acName, sizeof(acName));
    for (unsigned int i = 0; i < Flags(); ++i)
    {
        if (strcmp(spTables->akFlags[i].acName, acName) == 0)
        {
            return &spTables->akFlags[i];
        }
    }
    return 0;
}

void GalacticStory::SetScripts(const ScriptHooks* pHooks)
{
    for (unsigned int p = 0; spTables && p < spTables->uPlots; ++p)
    {
        Plot& kPlot = spTables->akPlots[p];
        if (spScripts && kPlot.iScript > 0)
        {
            spScripts->pfnDetach(kPlot.iScript);
        }
        DropCalls(kPlot);
        kPlot.iScript = 0;
    }
    spScripts = pHooks;
    for (unsigned int p = 0; spTables && spScripts && p < spTables->uPlots; ++p)
    {
        Attach(spTables->akPlots[p]);
    }
}

void GalacticStory::AiNotice(const char* pcName)
{
    if (!Hears(kEventAiNotification))
    {
        return;
    }
    WalkActive([&](unsigned int uEvent) {
        const Event& kEvent = spTables->akEvents[uEvent];
        if (kEvent.uKind == kEventAiNotification && Alive(kEvent) && Notified(kEvent, pcName))
        {
            Trigger(uEvent, kWhyEvent);
        }
    });
}

const GalacticStory::Plot* GalacticStory::PlotNamed(const char* pcName)
{
    for (unsigned int p = 0; spTables && p < spTables->uPlots; ++p)
    {
        if (spTables->akPlots[p].uSerial && strcmp(spTables->akPlots[p].acName, pcName) == 0)
        {
            return &spTables->akPlots[p];
        }
    }
    return 0;
}

const GalacticStory::Plot* GalacticStory::PlotOf(unsigned int uSerial)
{
    const unsigned int uSlot = spTables && uSerial ? SlotOf(uSerial) : kNone;
    return uSlot != kNone ? &spTables->akPlots[uSlot] : 0;
}

void GalacticStory::SwitchPlot(unsigned int uSerial, bool bActive)
{
    if (const Plot* const pPlot = PlotOf(uSerial))
    {
        spTables->akPlots[pPlot - spTables->akPlots].bActive = bActive;
    }
}

void GalacticStory::ResetPlot(unsigned int uSerial)
{
    if (const Plot* const pPlot = PlotOf(uSerial))
    {
        WalkEvents((unsigned int)(pPlot - spTables->akPlots),
                   [](unsigned int uEvent) { ResetEvent(spTables->akEvents[uEvent]); });
    }
}

const char* GalacticStory::SetParameter(unsigned int uEvent, bool bReward, unsigned int uParam, const char* pcTokens,
                                        unsigned int uTokens, unsigned int uSize)
{
    return EditParameter(*spTables, uEvent, bReward, uParam, pcTokens, uTokens, uSize);
}

bool GalacticStory::SetReward(unsigned int uEvent, const char* pcReward)
{
    return EditReward(*spTables, uEvent, pcReward);
}

bool GalacticStory::TakeAiFlag(int iPlayer, int iPlanet, const char* pcName, bool bClear)
{
    const unsigned int uFlag = spTables ? FindAiFlag(iPlayer, iPlanet, pcName) : 0;
    if (!spTables || uFlag == spTables->uAiFlags)
    {
        return false;
    }
    if (bClear)
    {
        spTables->akAiFlags[uFlag] = spTables->akAiFlags[--spTables->uAiFlags];
    }
    return true;
}

unsigned int GalacticStory::Plots()
{
    return spTables ? spTables->uWalk : 0;
}

const GalacticStory::Plot& GalacticStory::PlotAt(unsigned int uWalk)
{
    return spTables->akPlots[spTables->auWalk[uWalk]];
}

unsigned int GalacticStory::Events()
{
    return spTables ? spTables->uEvents : 0;
}

const GalacticStory::Event& GalacticStory::EventAt(unsigned int uEvent)
{
    return spTables->akEvents[uEvent];
}

unsigned int GalacticStory::FindEvent(const Plot& kPlot, const char* pcName)
{
    return FindIn(*spTables, kPlot.uFirst, kPlot.uEvents, pcName);
}

const char* GalacticStory::Text(unsigned int uText)
{
    return spTables->acText + uText;
}

const char* GalacticStory::Token(const Slot& kSlot, unsigned int uToken)
{
    if (uToken >= kSlot.uCount)
    {
        return "";
    }
    const char* pcToken = spTables->acText + kSlot.uFirst;
    for (unsigned int i = 0; i < uToken; ++i)
    {
        pcToken += strlen(pcToken) + 1;
    }
    return pcToken;
}

unsigned int GalacticStory::Flags()
{
    return spTables ? spTables->uFlags : 0;
}

const GalacticStory::Flag& GalacticStory::FlagAt(unsigned int uFlag)
{
    return spTables->akFlags[uFlag];
}

unsigned int GalacticStory::Goals()
{
    return spTables ? spTables->uGoals : 0;
}

const GalacticStory::Goal& GalacticStory::GoalAt(unsigned int uGoal)
{
    return spTables->akGoals[uGoal];
}

unsigned int GalacticStory::TriggeredSerial()
{
    return spTables ? spTables->uTriggered : 0;
}

const GalacticStory::Offer* GalacticStory::PendingOffer()
{
    return spTables && spTables->kOffer.uSerial ? &spTables->kOffer : 0;
}

bool GalacticStory::AnswerOffer(int iSender, unsigned int uSerial, bool bAccept)
{
    const Offer* const pOffer = PendingOffer();
    if (!pOffer || pOffer->uSerial != uSerial || pOffer->iPlayer != iSender)
    {
        EawLog("galactic story offer: answer %u of player %d refused, no such offer", uSerial, iSender);
        return false;
    }
    const unsigned int uPlot = SlotOf(uSerial);
    EawLog("galactic story offer: %s %s", spTables->akPlots[uPlot].acName, bAccept ? "accepted" : "cancelled");
    if (!bAccept)
    {
        RemovePlot(*spTables, uPlot);
    }
    DrawBetween(1, bAccept ? 3 : 2);
    memset(&spTables->kOffer, 0, sizeof(spTables->kOffer));
    GalacticClock::Release();
    return true;
}

const GalacticStory::Goal* GalacticStory::FindGoal(unsigned int uSerial)
{
    for (unsigned int i = 0; i < Goals(); ++i)
    {
        if (spTables->akGoals[i].uSerial == uSerial)
        {
            return &spTables->akGoals[i];
        }
    }
    return 0;
}

bool GalacticStory::StopDialogs(int iSender)
{
    if (!spTables || spTables->bNoDialogs || iSender != GalacticSim::Local())
    {
        EawLog("galactic story dialogs: stopping them for player %d refused", iSender);
        return false;
    }
    spTables->bNoDialogs = true;
    if (const Window* const pWindow = OpenedWindow())
    {
        CloseWindow(iSender, pWindow->uSerial);
    }
    if (const Offer* const pOffer = PendingOffer())
    {
        AnswerOffer(pOffer->iPlayer, pOffer->uSerial, false);
    }
    EawLog("galactic story dialogs: off for the rest of this conquest");
    return true;
}

const GalacticStory::Window* GalacticStory::OpenedWindow()
{
    return spTables && spTables->kWindow.bOpen ? &spTables->kWindow : 0;
}

unsigned int GalacticStory::QuietGoals()
{
    return spTables ? spTables->uQuietGoals : 0;
}

bool GalacticStory::Sees(int iPlayer, const Goal& kGoal)
{
    return kGoal.iPlayer == iPlayer || !GalacticSim::Player((unsigned int)kGoal.iPlayer).bHuman;
}

bool GalacticStory::HasGoal(int iPlayer)
{
    for (unsigned int i = 0; i < Goals(); ++i)
    {
        if (Sees(iPlayer, spTables->akGoals[i]))
        {
            return true;
        }
    }
    return false;
}

bool GalacticStory::OpenWindow(int iSender)
{
    if (iSender != GalacticSim::Local() || !HasGoal(iSender) || OpenedWindow() || spTables->bNoDialogs)
    {
        EawLog("galactic story window: opening for player %d refused", iSender);
        return false;
    }
    ShowWindow();
    return true;
}

bool GalacticStory::ReadGoal(int iSender, unsigned int uSerial)
{
    for (unsigned int i = 0; iSender == GalacticSim::Local() && OpenedWindow() && i < spTables->uGoals; ++i)
    {
        if (spTables->akGoals[i].uSerial == uSerial && Sees(iSender, spTables->akGoals[i]))
        {
            spTables->akGoals[i].bRead = true;
            return true;
        }
    }
    EawLog("galactic story window: reading goal %u by player %d refused", uSerial, iSender);
    return false;
}

bool GalacticStory::CloseWindow(int iSender, unsigned int uSerial)
{
    const Window* const pWindow = OpenedWindow();
    if (!pWindow || pWindow->uSerial != uSerial || iSender != GalacticSim::Local())
    {
        EawLog("galactic story window: closing %u by player %d refused", uSerial, iSender);
        return false;
    }
    spTables->kWindow.bOpen = false;
    for (unsigned int i = spTables->uGoals; i-- > 0;)
    {
        const Goal& kGoal = spTables->akGoals[i];
        if (Sees(iSender, kGoal) && kGoal.bRead && kGoal.bRemoveAfterRead)
        {
            RemoveGoalAt(i);
        }
    }
    EawLog("galactic story window %u closed, %u goals stay", uSerial, spTables->uGoals);
    GalacticClock::Release();
    return true;
}

const GalacticStory::Triggered* GalacticStory::TriggeredAt(unsigned int uSerial)
{
    if (!uSerial || uSerial > TriggeredSerial() || TriggeredSerial() - uSerial >= kHistory)
    {
        return 0;
    }
    return &spTables->akTriggered[(uSerial - 1) % kHistory];
}

unsigned int GalacticStory::Objectives()
{
    return spTables ? spTables->uObjectives : 0;
}

const GalacticStory::Objective& GalacticStory::ObjectiveAt(unsigned int uObjective)
{
    return spTables->akObjectives[uObjective];
}

bool GalacticStory::ObjectivesHidden(int iPlayer)
{
    return spTables && spTables->abObjectivesHidden[iPlayer];
}

unsigned int GalacticStory::TextSerial()
{
    return spTables ? spTables->uTextRequests : 0;
}

const GalacticStory::TextRequest* GalacticStory::TextAt(unsigned int uSerial)
{
    if (!uSerial || uSerial > TextSerial() || TextSerial() - uSerial >= kTextRequests)
    {
        return 0;
    }
    return &spTables->akTextRequests[(uSerial - 1) % kTextRequests];
}

unsigned int GalacticStory::ArrivalSerial()
{
    return spTables ? spTables->uArrivals : 0;
}

const GalacticStory::Arrival* GalacticStory::ArrivalAt(unsigned int uSerial)
{
    if (!uSerial || uSerial > ArrivalSerial() || ArrivalSerial() - uSerial >= kArrivals)
    {
        return 0;
    }
    return &spTables->akArrivals[(uSerial - 1) % kArrivals];
}
