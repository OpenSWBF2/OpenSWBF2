#include "EawFL/GalacticAiGoals.h"

#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"

using namespace GalacticAiGoals;
using JsMath::Fround;

namespace
{
typedef GalacticAiData::Goal GoalType;

const unsigned int kNone = GalacticAiData::kNone;
const unsigned int kMaxTypes = GalacticAiData::kMaxGoals;
const unsigned int kMaxPlans = GalacticAiData::kMaxPlans;
const unsigned int kMaxTemplates = GalacticAiData::kMaxTemplates;
const unsigned int kMaxFunctions = GalacticAiData::kMaxEntries;
const int kMaxExtension = 5;
const float kExtraBuildSeconds = 5.0f;

enum OutcomeKind
{
    kGoalOutcome,
    kPlanOutcome,
    kActivation
};

struct Outcome
{
    OutcomeKind eKind;
    unsigned int uKey;
    int iTarget;
    bool bResult;
    long long iExpiry;
};

struct Totals
{
    unsigned int uWins;
    unsigned int uTries;
};

struct List
{
    unsigned short ausGoals[kMaxGoals];
    unsigned int uCount;
};

struct Faction
{
    int iPlayer;
    Turn kTurn;
    unsigned int uFunction;
    unsigned int uTarget;
    bool bDue;
    int iBlocks;
    unsigned int auFunctions[kMaxFunctions];
    unsigned short ausTargets[FocCampaign::kMaxPlanets];
    Setting akGoals[kMaxTypes];
    Setting akPlans[kMaxPlans];
    unsigned int auExclusions[kMaxTypes];
    unsigned int auTemplates[kMaxTemplates];
    unsigned int uTemplates;
    bool abTemplates[kMaxTemplates];
    unsigned int auOrder[kMaxTemplates];
    unsigned int uOrder;
    unsigned int uCursor;
    Goal akPool[kMaxGoals];
    unsigned int auPumped[kMaxGoals];
    bool abUsed[kMaxGoals];
    unsigned int uRound;
    List kActive;
    List kProposed;
    List kKept;
    Outcome akOutcomes[kMaxOutcomes];
    unsigned int uOutcomes;
    Totals akPlanTotals[kMaxPlans];
    bool bFull;
};

struct State
{
    Faction* apFactions[FocCampaign::kMaxPlayers];
    unsigned int uSerial;
    bool abTypes[kMaxTypes];
};

State* spState;

Faction* Of(int iPlayer)
{
    return spState && iPlayer >= 0 && iPlayer < (int)FocCampaign::kMaxPlayers ? spState->apFactions[iPlayer] : 0;
}

Goal* FindGoal(unsigned int uSerial)
{
    for (unsigned int p = 0; spState && p < FocCampaign::kMaxPlayers; ++p)
    {
        Faction* const pFaction = spState->apFactions[p];
        for (unsigned int i = 0; pFaction && i < kMaxGoals; ++i)
        {
            if (pFaction->abUsed[i] && pFaction->akPool[i].uSerial == uSerial)
            {
                return &pFaction->akPool[i];
            }
        }
    }
    return 0;
}

const GoalType& TypeOf(const Goal& kGoal)
{
    return GalacticAiData::GoalAt(kGoal.uGoal);
}

float Get_Active_Desire(const Goal& kGoal)
{
    const float fDesire = kGoal.fDesire;
    return kGoal.bActive && fDesire > 0.01f && fDesire < 40.0f
               ? fDesire + (1.0f - (fDesire - 0.01f) / 39.99f) * 1.6f
               : fDesire;
}

void Push(List& kList, unsigned int uSlot)
{
    kList.ausGoals[kList.uCount++] = (unsigned short)uSlot;
}

void Sort(const Faction& kFaction, List& kList)
{
    std::stable_sort(kList.ausGoals, kList.ausGoals + kList.uCount, [&kFaction](unsigned short uA, unsigned short uB) {
        return Get_Active_Desire(kFaction.akPool[uA]) > Get_Active_Desire(kFaction.akPool[uB]);
    });
}

unsigned int CountIn(const Faction& kFaction, const List& kList, unsigned int uCategory)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < kList.uCount; ++i)
    {
        uCount += kFaction.akPool[kList.ausGoals[i]].uCategory == uCategory ? 1 : 0;
    }
    return uCount;
}

void Write(Setting& kSetting, bool bOn, int iPriority)
{
    if (iPriority >= kSetting.iPriority)
    {
        kSetting.bOn = bOn;
        kSetting.iPriority = iPriority;
    }
}

bool InMask(unsigned int uGoal, unsigned long long uMask)
{
    const unsigned int uCategory = GalacticAiData::GoalAt(uGoal).uCategory;
    return uCategory < GalacticAiData::kMaxCategories && (uMask >> uCategory & 1) != 0;
}

template <typename Fn>
void ForEachGoal(unsigned long long uMask, const GalacticAiData::Range& kTypes, Fn fnGoal)
{
    for (unsigned int i = 0; uMask && i < GalacticAiData::Goals(); ++i)
    {
        if (GalacticAiData::GoalAt(i).bGalactic && InMask(i, uMask))
        {
            fnGoal(i);
        }
    }
    for (unsigned int i = 0; i < kTypes.uCount; ++i)
    {
        const unsigned int uGoal = GalacticAiData::RefAt(kTypes.uFirst + i);
        if (GalacticAiData::GoalAt(uGoal).bGalactic)
        {
            fnGoal(uGoal);
        }
    }
}

template <typename Fn>
void ForEachPlan(unsigned long long uMask, const GalacticAiData::Range& kTypes, const GalacticAiData::Range& kNames,
                 Fn fnPlan)
{
    if (!uMask && !kTypes.uCount && !kNames.uCount)
    {
        return;
    }
    memset(spState->abTypes, 0, sizeof(spState->abTypes));
    for (unsigned int i = 0; i < kTypes.uCount; ++i)
    {
        spState->abTypes[GalacticAiData::RefAt(kTypes.uFirst + i)] = true;
    }
    for (unsigned int p = 0; p < GalacticAiData::Plans(); ++p)
    {
        const GalacticAiData::Plan& kPlan = GalacticAiData::PlanAt(p);
        bool bFits = false;
        for (unsigned int i = 0; !bFits && i < kPlan.kGoals.uCount; ++i)
        {
            const unsigned int uGoal = GalacticAiData::RefAt(kPlan.kGoals.uFirst + i);
            bFits = spState->abTypes[uGoal] || InMask(uGoal, uMask);
        }
        for (unsigned int i = 0; !bFits && i < kNames.uCount; ++i)
        {
            bFits = _stricmp(GalacticAiData::Text(GalacticAiData::RefAt(kNames.uFirst + i)), kPlan.acName) == 0;
        }
        if (bFits)
        {
            fnPlan(p);
        }
    }
}

void Apply(Faction& kFaction, unsigned int uTemplate)
{
    const GalacticAiData::Template& kTemplate = GalacticAiData::TemplateAt(uTemplate);
    const GalacticAiData::Range kNothing = {0, 0};
    for (unsigned int i = 0; i < GalacticAiData::kMaxCategories; ++i)
    {
        if (kTemplate.auBudget[i] != kNone)
        {
            GalacticAiBudget::SetEquation(kFaction.iPlayer, i, kTemplate.auBudget[i], kTemplate.iPriority);
        }
        if (kTemplate.uAllowances >> i & 1)
        {
            GalacticAiBudget::SetAllowance(kFaction.iPlayer, i, Fround(kTemplate.adAllowance[i]),
                                           kTemplate.iPriority);
        }
    }
    const GalacticAiData::Switch* const apSwitches[] = {&kTemplate.kOff, &kTemplate.kOn};
    bool bOn = false;
    const auto fnGoal = [&](unsigned int uGoal) { Write(kFaction.akGoals[uGoal], bOn, kTemplate.iPriority); };
    const auto fnPlan = [&](unsigned int uPlan) { Write(kFaction.akPlans[uPlan], bOn, kTemplate.iPriority); };
    for (unsigned int uPass = 0; uPass < 5; ++uPass)
    {
        for (unsigned int i = 0; i < 2; ++i)
        {
            const GalacticAiData::Switch& kSwitch = *apSwitches[i];
            bOn = i == 1;
            switch (uPass)
            {
            case 0:
                ForEachGoal(kSwitch.uGoalCategories, kNothing, fnGoal);
                break;
            case 1:
                ForEachGoal(0, kSwitch.kGoals, fnGoal);
                break;
            case 2:
                ForEachPlan(kSwitch.uPlanCategories, kNothing, kNothing, fnPlan);
                break;
            case 3:
                ForEachPlan(0, kSwitch.kPlanGoals, kNothing, fnPlan);
                break;
            default:
                ForEachPlan(0, kNothing, kSwitch.kPlans, fnPlan);
                break;
            }
        }
    }
}

void Reset(Faction& kFaction, unsigned int uTemplate)
{
    const GalacticAiData::Template& kTemplate = GalacticAiData::TemplateAt(uTemplate);
    const Setting kInitial = {false, 1};
    for (const GalacticAiData::Switch* pSwitch : {&kTemplate.kOff, &kTemplate.kOn})
    {
        ForEachGoal(pSwitch->uGoalCategories, pSwitch->kGoals,
                    [&](unsigned int uGoal) { kFaction.akGoals[uGoal] = kInitial; });
        ForEachPlan(pSwitch->uPlanCategories, pSwitch->kPlanGoals, pSwitch->kPlans,
                    [&](unsigned int uPlan) { kFaction.akPlans[uPlan] = kInitial; });
    }
}

bool Above(unsigned int uEquation, int iPlayer)
{
    const GalacticAiEquations::Value kValue = GalacticAiEquations::Evaluate(uEquation, iPlayer, -1);
    return kValue.eAnswer == GalacticAi::kAnswerDone && kValue.dValue > 0.0;
}

void Enter(Faction& kFaction, unsigned int uIndex)
{
    kFaction.abTemplates[uIndex] = true;
    kFaction.auOrder[kFaction.uOrder++] = uIndex;
    Apply(kFaction, kFaction.auTemplates[uIndex]);
}

void Learn(Faction& kFaction, OutcomeKind eKind, unsigned int uKey, int iTarget, bool bResult, double dSeconds)
{
    if (dSeconds == 0.0)
    {
        return;
    }
    if (kFaction.uOutcomes == kMaxOutcomes)
    {
        memmove(kFaction.akOutcomes, kFaction.akOutcomes + 1, (kMaxOutcomes - 1) * sizeof(Outcome));
        --kFaction.uOutcomes;
    }
    Outcome& kOutcome = kFaction.akOutcomes[kFaction.uOutcomes++];
    kOutcome.eKind = eKind;
    kOutcome.uKey = uKey;
    kOutcome.iTarget = iTarget;
    kOutcome.bResult = bResult;
    kOutcome.iExpiry = dSeconds < 0.0 ? -1
                                      : (long long)GalacticClock::SyncFrame() +
                                            JsMath::ClampedInt(Fround(dSeconds * GalacticClock::kLogicFps));
}

void LearnActivation(Faction& kFaction, const Goal& kGoal, bool bResult)
{
    Learn(kFaction, kActivation, kGoal.uGoal, kGoal.iTarget, bResult, TypeOf(kGoal).dActivationTracking);
}

unsigned int Failures(const Faction& kFaction, OutcomeKind eKind, unsigned int uKey, int iTarget)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < kFaction.uOutcomes; ++i)
    {
        const Outcome& kOutcome = kFaction.akOutcomes[i];
        const bool bSame = kOutcome.eKind == eKind && kOutcome.uKey == uKey && kOutcome.iTarget == iTarget;
        uCount += bSame && !kOutcome.bResult ? 1 : 0;
    }
    return uCount;
}

bool Proposable(const Faction& kFaction, unsigned int uGoal)
{
    return kFaction.iBlocks == 0 && kFaction.akGoals[uGoal].bOn && kFaction.auExclusions[uGoal] == 0;
}

bool Applies(const Faction& kFaction, const GoalType& kType, int iTarget)
{
    return (kType.uFlags & GalacticAiData::kGlobal) != 0 ||
           GalacticAiGoals::Matches(kFaction.iPlayer, kType.uFlags, iTarget);
}

bool Lists(const GalacticAiData::Range& kRange, unsigned int uRef)
{
    bool bFound = false;
    for (unsigned int i = 0; !bFound && i < kRange.uCount; ++i)
    {
        bFound = GalacticAiData::RefAt(kRange.uFirst + i) == uRef;
    }
    return bFound;
}

bool Like(const Goal& kGoal, unsigned int uGoal, int iTarget)
{
    return kGoal.iTarget == iTarget &&
           (kGoal.uGoal == uGoal || Lists(TypeOf(kGoal).kLike, uGoal) ||
            Lists(GalacticAiData::GoalAt(uGoal).kLike, kGoal.uGoal));
}

bool LikeAny(const Faction& kFaction, const List& kList, unsigned int uSerial, unsigned int uGoal, int iTarget)
{
    for (unsigned int i = 0; i < kList.uCount; ++i)
    {
        const Goal& kOther = kFaction.akPool[kList.ausGoals[i]];
        if (!kOther.bFinished && kOther.uSerial != uSerial && Like(kOther, uGoal, iTarget))
        {
            return true;
        }
    }
    return false;
}

bool Culled(const Faction& kFaction, unsigned int uGoal, int iTarget)
{
    if (LikeAny(kFaction, kFaction.kActive, 0, uGoal, iTarget))
    {
        return true;
    }
    const unsigned int uReach = GalacticAiData::GoalAt(uGoal).uReach;
    const unsigned short* pusSites = 0;
    return iTarget >= 0 && uReach != GalacticAiData::kReachSingleHop &&
           GalacticAiReach::Sites(kFaction.iPlayer, (unsigned int)iTarget, (GalacticAiData::Reach)uReach, &pusSites) ==
               0;
}

GalacticAi::Answer Desire(const Faction& kFaction, unsigned int uGoal, unsigned int uEquation, int iTarget,
                          float* pfOut)
{
    const GalacticAiEquations::Value kValue = GalacticAiEquations::Evaluate(uEquation, kFaction.iPlayer, iTarget);
    if (kValue.eAnswer != GalacticAi::kAnswerDone)
    {
        return kValue.eAnswer;
    }
    const GoalType& kType = GalacticAiData::GoalAt(uGoal);
    double dDesire = kValue.dValue;
    dDesire += Fround(kType.dFailureAdjust * Failures(kFaction, kGoalOutcome, uGoal, iTarget));
    dDesire += Fround(kType.dActivationFailureAdjust * Failures(kFaction, kActivation, uGoal, iTarget));
    const float fDesire = Fround(dDesire);
    if (!JsMath::Finite(fDesire))
    {
        return GalacticAi::kAnswerFailed;
    }
    *pfOut = std::min(std::max(fDesire, 0.0f), GalacticAiBudget::kMaxAmount);
    return GalacticAi::kAnswerDone;
}

GalacticAiBudget::Request RequestOf(const Goal& kGoal)
{
    GalacticAiBudget::Request kRequest;
    kRequest.uGoal = kGoal.uSerial;
    kRequest.uCategory = kGoal.uCategory;
    kRequest.fCost = kGoal.kEstimate.fCost;
    kRequest.fSeconds = kGoal.kEstimate.fSeconds;
    kRequest.fLimit = Fround(TypeOf(kGoal).dTimeLimit);
    kRequest.bRunning = kGoal.bRunning;
    return kRequest;
}

float Get_Build_Time_Limit(const Goal& kGoal, float fExtra)
{
    const float fSeconds = Fround((double)GalacticAiSelect::Get_Linear_Build_Time(kGoal) + fExtra);
    return Fround((double)fSeconds * Fround(TypeOf(kGoal).dDelayTolerance));
}

bool InTime(const Goal& kGoal)
{
    const float fLimit = Get_Build_Time_Limit(kGoal, 0.0f);
    return !(fLimit > 0.0f && fLimit < kGoal.kEstimate.fSeconds);
}

bool DrawPlan(const Faction& kFaction, Goal& kGoal)
{
    unsigned int auPlans[kMaxPlans];
    float afTotals[kMaxPlans];
    unsigned int uCount = 0;
    float fTotal = 0.0f;
    for (unsigned int p = 0; p < GalacticAiData::Plans(); ++p)
    {
        if (!kFaction.akPlans[p].bOn || !Lists(GalacticAiData::PlanAt(p).kGoals, kGoal.uGoal))
        {
            continue;
        }
        const Totals& kTotals = kFaction.akPlanTotals[p];
        const float fRate = kTotals.uTries ? (float)kTotals.uWins / (float)kTotals.uTries : 1.0f;
        fTotal += fRate + 1.0f;
        auPlans[uCount] = p;
        afTotals[uCount++] = fTotal;
    }
    if (uCount == 0)
    {
        return false;
    }
    const float fDraw = GalacticRandom::Float(0.0f, fTotal);
    unsigned int uChosen = 0;
    while (uChosen + 1 < uCount && afTotals[uChosen] < fDraw)
    {
        ++uChosen;
    }
    kGoal.uPlan = auPlans[uChosen];
    return true;
}

void ProposeGoal(Faction& kFaction, const GalacticAiData::Entry& kEntry, int iTarget, float fDesire)
{
    unsigned int uSlot = 0;
    while (uSlot < kMaxGoals && kFaction.abUsed[uSlot])
    {
        ++uSlot;
    }
    if (uSlot == kMaxGoals)
    {
        if (!kFaction.bFull)
        {
            EawLog("galactic ai: the goal table of %s is full at %u goals", GalacticSim::PlayerName(kFaction.iPlayer),
                   kMaxGoals);
            kFaction.bFull = true;
        }
        return;
    }
    Goal& kGoal = kFaction.akPool[uSlot];
    memset(&kGoal, 0, sizeof(kGoal));
    kGoal.uSerial = ++spState->uSerial;
    kGoal.iPlayer = kFaction.iPlayer;
    kGoal.uGoal = kEntry.uGoal;
    kGoal.uEquation = kEntry.uEquation;
    kGoal.iTarget = iTarget;
    kGoal.uCategory = TypeOf(kGoal).uCategory;
    kGoal.fDesire = fDesire;
    kGoal.bRemovable = true;
    kGoal.bTestContrast = true;
    kGoal.uProposed = GalacticClock::SyncFrame();
    kFaction.auPumped[uSlot] = 0;
    kFaction.abUsed[uSlot] = true;
    const bool bEstimated = DrawPlan(kFaction, kGoal) && GalacticAi::EstimateGoal(kGoal.uSerial, &kGoal.kEstimate);
    kGoal.bSelected = true;
    if (bEstimated && InTime(kGoal) &&
        GalacticAiBudget::Feasible(kFaction.iPlayer, RequestOf(kGoal), false))
    {
        Push(kFaction.kProposed, uSlot);
        return;
    }
    kFaction.abUsed[uSlot] = false;
}

void Propose(Faction& kFaction)
{
    Turn& kTurn = kFaction.kTurn;
    while (!kFaction.bDue && kTurn.uCounted < kTurn.uPerFrame)
    {
        if (kFaction.uFunction >= kTurn.uFunctions)
        {
            kFaction.uFunction = 0;
            kFaction.uTarget = 0;
            kFaction.bDue = true;
            return;
        }
        ++kTurn.uVisits;
        const GalacticAiData::Entry& kEntry = GalacticAiData::EntryAt(kFaction.auFunctions[kFaction.uFunction]);
        const GoalType& kType = GalacticAiData::GoalAt(kEntry.uGoal);
        const bool bGlobal = (kType.uFlags & GalacticAiData::kGlobal) != 0;
        if (!Proposable(kFaction, kEntry.uGoal) || (!bGlobal && kFaction.uTarget >= kTurn.uTargets))
        {
            ++kFaction.uFunction;
            kFaction.uTarget = 0;
            continue;
        }
        const int iTarget = bGlobal ? -1 : (int)kFaction.ausTargets[kFaction.uTarget];
        const bool bFree = !Applies(kFaction, kType, iTarget) || Culled(kFaction, kEntry.uGoal, iTarget);
        float fDesire = 0.0f;
        if (!bFree &&
            Desire(kFaction, kEntry.uGoal, kEntry.uEquation, iTarget, &fDesire) == GalacticAi::kAnswerLater)
        {
            return;
        }
        kFaction.uFunction += bGlobal ? 1 : 0;
        kFaction.uTarget += bGlobal ? 0 : 1;
        if (bFree)
        {
            continue;
        }
        ++kTurn.uCounted;
        ++kTurn.uNontrivial;
        if (fDesire > 0.0f)
        {
            ProposeGoal(kFaction, kEntry, iTarget, fDesire);
        }
    }
}

unsigned int PerFrame(unsigned int uPairs)
{
    unsigned int uOthers = 0;
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        uOthers += GalacticAiData::HumanSeat((int)i) ? 0 : 1;
    }
    const unsigned int uSpread = GalacticClock::kLogicFps * 5;
    const unsigned int uWanted = (uPairs + uSpread - 1) / uSpread;
    const unsigned int uCap = (unsigned int)(20.0f / (float)std::max(uOthers, 1u) + 0.5f);
    return std::max(1u, std::min(uWanted, uCap));
}

void Close(Faction& kFaction, Goal& kGoal)
{
    if (kGoal.bFinished)
    {
        return;
    }
    const GoalType& kType = TypeOf(kGoal);
    if (kGoal.bRunning)
    {
        kGoal.bRunning = false;
        Learn(kFaction, kGoalOutcome, kGoal.uGoal, kGoal.iTarget, kGoal.bResult, kType.dTracking);
        if (!kGoal.bPurged)
        {
            Totals& kTotals = kFaction.akPlanTotals[kGoal.uPlan];
            kTotals.uWins += kGoal.bResult ? 1 : 0;
            ++kTotals.uTries;
            Learn(kFaction, kPlanOutcome, kGoal.uPlan, kGoal.iTarget, kGoal.bResult, kType.dTracking);
        }
        if (GalacticAi::ActiveHooks()->pfnClosePlan)
        {
            GalacticAi::ActiveHooks()->pfnClosePlan(kGoal.uSerial);
        }
    }
    for (unsigned int i = 0; kGoal.bExcludes && i < kType.kExclusions.uCount; ++i)
    {
        --kFaction.auExclusions[GalacticAiData::RefAt(kType.kExclusions.uFirst + i)];
    }
    kGoal.bExcludes = false;
    GalacticAiBudget::Remove(kFaction.iPlayer, kGoal.uSerial, GalacticAiBuild::Close(kGoal));
    kGoal.bFinished = true;
}

bool ReserveGoal(Faction& kFaction, Goal& kGoal)
{
    if (!GalacticAiBudget::Reserve(kFaction.iPlayer, RequestOf(kGoal)))
    {
        return false;
    }
    GalacticAiSelect::Reserve(kFaction.iPlayer, kGoal.uSerial, kGoal.kEstimate);
    const GalacticAiData::Range& kExclusions = TypeOf(kGoal).kExclusions;
    for (unsigned int i = 0; !kGoal.bExcludes && i < kExclusions.uCount; ++i)
    {
        ++kFaction.auExclusions[GalacticAiData::RefAt(kExclusions.uFirst + i)];
    }
    kGoal.bExcludes = true;
    return true;
}

bool TestValid(const Faction& kFaction, Goal& kGoal)
{
    if (kGoal.bRunning)
    {
        return GalacticAiSelect::Test_Free_Store_Units(kGoal) &&
               GalacticAiBudget::Feasible(kFaction.iPlayer, RequestOf(kGoal), true);
    }
    GalacticAi::Estimate kEstimate = {};
    if (kGoal.bNoUnits || !GalacticAi::EstimateGoal(kGoal.uSerial, &kEstimate))
    {
        kGoal.bNoUnits = true;
        return false;
    }
    kGoal.kEstimate = kEstimate;
    return InTime(kGoal) && GalacticAiBudget::Feasible(kFaction.iPlayer, RequestOf(kGoal), true);
}

bool Cullable(const Goal& kGoal)
{
    return !kGoal.bRunning || kGoal.bRemovable || kGoal.bExited;
}

bool Test_Target_Contrast(Faction& kFaction, Goal& kGoal)
{
    const bool bUnits = !kGoal.bRunning || GalacticAiSelect::Test_Free_Store_Units(kGoal);
    if (!kGoal.bRunning || (bUnits && (!kGoal.bTestContrast || GalacticAiSelect::Holds(kGoal))))
    {
        return true;
    }
    EawLog("galactic ai player %d goal %u %s plan %u target %d: %s", kFaction.iPlayer, kGoal.uSerial,
           TypeOf(kGoal).acName, kGoal.uPlan, kGoal.iTarget,
           bUnits ? "the target is too strong" : "its units went to another goal");
    Close(kFaction, kGoal);
    return false;
}

bool Test_Build_Time(Faction& kFaction, Goal& kGoal)
{
    float fSeconds = kGoal.bRunning ? GalacticAiBuild::Estimate_Remaining_Build_Time(kGoal) : 0.0f;
    if (fSeconds > 0.0f)
    {
        fSeconds += (float)(GalacticClock::SyncFrame() - kGoal.uProposed) / (float)GalacticClock::kLogicFps;
    }
    const float fLimit = Get_Build_Time_Limit(kGoal, kExtraBuildSeconds);
    if (!kGoal.bRunning || !(fLimit < fSeconds) || !Cullable(kGoal))
    {
        return true;
    }
    EawLog("galactic ai player %d goal %u %s plan %u target %d: estimated build time %.2f, time limit %.2f",
           kFaction.iPlayer, kGoal.uSerial, TypeOf(kGoal).acName, kGoal.uPlan, kGoal.iTarget, fSeconds, fLimit);
    Close(kFaction, kGoal);
    return false;
}

bool Trim_To_Budget(Faction& kFaction, Goal& kGoal)
{
    const bool bFunded = !kGoal.bRunning || (GalacticAiBudget::RowOf(kFaction.iPlayer, kGoal.uSerial) &&
                                             GalacticAiBudget::Feasible(kFaction.iPlayer, RequestOf(kGoal), true));
    if (!bFunded || (!(Get_Active_Desire(kGoal) > 0.0f) && Cullable(kGoal)))
    {
        Close(kFaction, kGoal);
        return false;
    }
    if ((!GalacticAiData::PlanAt(kGoal.uPlan).bMagic && !Test_Target_Contrast(kFaction, kGoal)) ||
        !Test_Build_Time(kFaction, kGoal))
    {
        return false;
    }
    if (kGoal.bRunning)
    {
        GalacticAiSelect::Reserve(kFaction.iPlayer, kGoal.uSerial, kGoal.kEstimate);
        GalacticAiBudget::Reserve(kFaction.iPlayer, RequestOf(kGoal));
    }
    return true;
}

bool KeepWaiting(Faction& kFaction, Goal& kGoal)
{
    if (kGoal.bRunning)
    {
        if (!GalacticAiData::PlanAt(kGoal.uPlan).bMagic && !Test_Target_Contrast(kFaction, kGoal))
        {
            return false;
        }
        GalacticAiSelect::Reserve(kFaction.iPlayer, kGoal.uSerial, kGoal.kEstimate);
        return true;
    }
    if (TestValid(kFaction, kGoal) && ReserveGoal(kFaction, kGoal))
    {
        return true;
    }
    LearnActivation(kFaction, kGoal, false);
    Close(kFaction, kGoal);
    return false;
}

bool MayJoin(const Faction& kFaction, const List& kKeep, const Goal& kGoal)
{
    return Proposable(kFaction, kGoal.uGoal) &&
           !LikeAny(kFaction, kKeep, kGoal.uSerial, kGoal.uGoal, kGoal.iTarget) &&
           !LikeAny(kFaction, kFaction.kKept, kGoal.uSerial, kGoal.uGoal, kGoal.iTarget);
}

void Activate(Faction& kFaction, List& kKeep, unsigned int uSlot)
{
    Goal& kGoal = kFaction.akPool[uSlot];
    if (!ReserveGoal(kFaction, kGoal))
    {
        Close(kFaction, kGoal);
        return;
    }
    if (!kGoal.bActive)
    {
        kGoal.bActive = true;
        LearnActivation(kFaction, kGoal, true);
    }
    Push(kKeep, uSlot);
}

void Take(List& kPool, unsigned int uIndex)
{
    --kPool.uCount;
    memmove(kPool.ausGoals + uIndex, kPool.ausGoals + uIndex + 1,
            (kPool.uCount - uIndex) * sizeof(kPool.ausGoals[0]));
}

void TakeBest(Faction& kFaction, unsigned int uCategory, unsigned int uLimit, int iAbandoned, List& kKeep,
              List& kPool)
{
    const GalacticAiBudget::Account& kAccount = GalacticAiBudget::AccountOf(kFaction.iPlayer);
    while (kPool.uCount && kAccount.akCategories[uCategory].fAvailableCash > 0.0f)
    {
        const unsigned int uSlot = kPool.ausGoals[0];
        Goal& kGoal = kFaction.akPool[uSlot];
        if (!MayJoin(kFaction, kKeep, kGoal))
        {
            return;
        }
        if (!TestValid(kFaction, kGoal))
        {
            LearnActivation(kFaction, kGoal, false);
            return;
        }
        Take(kPool, 0);
        Activate(kFaction, kKeep, uSlot);
        if (kKeep.uCount >= uLimit ||
            (!kGoal.bFinished && iAbandoned >= 0 && Like(kFaction.akPool[iAbandoned], kGoal.uGoal, kGoal.iTarget)))
        {
            return;
        }
    }
}

void DrawRest(Faction& kFaction, unsigned int uLimit, List& kKeep, List& kPool)
{
    while (kKeep.uCount < uLimit)
    {
        unsigned int auIndex[kMaxGoals];
        unsigned int uCount = 0;
        float fTotal = 0.0f;
        for (unsigned int i = 0; i < kPool.uCount; ++i)
        {
            const Goal& kGoal = kFaction.akPool[kPool.ausGoals[i]];
            if (Get_Active_Desire(kGoal) > 0.0f && MayJoin(kFaction, kKeep, kGoal) &&
                GalacticAiBudget::Feasible(kFaction.iPlayer, RequestOf(kGoal), true))
            {
                auIndex[uCount++] = i;
                fTotal += Get_Active_Desire(kGoal);
            }
        }
        if (uCount == 0)
        {
            return;
        }
        const float fDraw = GalacticRandom::Float(0.0f, fTotal);
        unsigned int uChosen = 0;
        float fSum = Get_Active_Desire(kFaction.akPool[kPool.ausGoals[auIndex[0]]]);
        while (uChosen + 1 < uCount && fSum < fDraw)
        {
            fSum += Get_Active_Desire(kFaction.akPool[kPool.ausGoals[auIndex[++uChosen]]]);
        }
        const unsigned int uSlot = kPool.ausGoals[auIndex[uChosen]];
        Take(kPool, auIndex[uChosen]);
        if (TestValid(kFaction, kFaction.akPool[uSlot]))
        {
            Activate(kFaction, kKeep, uSlot);
            continue;
        }
        LearnActivation(kFaction, kFaction.akPool[uSlot], false);
        Close(kFaction, kFaction.akPool[uSlot]);
    }
}

unsigned int Extension(const Faction& kFaction)
{
    const int iExtension = GalacticAiData::PlayerTypeAt(GalacticAiData::TypeOf(kFaction.iPlayer)).iExtension;
    return (unsigned int)std::min(std::max(iExtension, 0), kMaxExtension);
}

void MaintainCategory(Faction& kFaction, unsigned int uCategory)
{
    List kCandidates = {};
    float fThreshold = -1.0f;
    for (unsigned int i = 0; i < kFaction.kProposed.uCount; ++i)
    {
        const Goal& kGoal = kFaction.akPool[kFaction.kProposed.ausGoals[i]];
        if (kGoal.uCategory == uCategory && Applies(kFaction, TypeOf(kGoal), kGoal.iTarget))
        {
            Push(kCandidates, kFaction.kProposed.ausGoals[i]);
            fThreshold = std::max(fThreshold, Get_Active_Desire(kGoal));
        }
    }
    List kKeep = {};
    List kHeld = {};
    List kPool = {};
    for (unsigned int i = 0; i < kFaction.kActive.uCount; ++i)
    {
        const unsigned int uSlot = kFaction.kActive.ausGoals[i];
        Goal& kGoal = kFaction.akPool[uSlot];
        if (kGoal.uCategory != uCategory || kGoal.bFinished)
        {
            continue;
        }
        if (!kCandidates.uCount)
        {
            if ((kGoal.bRunning || KeepWaiting(kFaction, kGoal)) && Trim_To_Budget(kFaction, kGoal))
            {
                Push(kKeep, uSlot);
            }
        }
        else if (Get_Active_Desire(kGoal) < fThreshold && Cullable(kGoal))
        {
            if (Test_Target_Contrast(kFaction, kGoal))
            {
                Push(kPool, uSlot);
            }
        }
        else if (KeepWaiting(kFaction, kGoal))
        {
            Push(kHeld, uSlot);
        }
    }
    for (unsigned int i = 0; i < kHeld.uCount; ++i)
    {
        if (Trim_To_Budget(kFaction, kFaction.akPool[kHeld.ausGoals[i]]))
        {
            Push(kKeep, kHeld.ausGoals[i]);
        }
    }
    if (kCandidates.uCount)
    {
        const int iAbandoned = kPool.uCount ? kPool.ausGoals[kPool.uCount - 1] : -1;
        for (unsigned int i = 0; i < kCandidates.uCount; ++i)
        {
            Push(kPool, kCandidates.ausGoals[i]);
        }
        Sort(kFaction, kPool);
        const unsigned int uLimit = CountIn(kFaction, kFaction.kActive, uCategory) + Extension(kFaction);
        TakeBest(kFaction, uCategory, uLimit, iAbandoned, kKeep, kPool);
        DrawRest(kFaction, uLimit, kKeep, kPool);
        for (unsigned int i = 0; i < kPool.uCount; ++i)
        {
            Close(kFaction, kFaction.akPool[kPool.ausGoals[i]]);
        }
    }
    for (unsigned int i = 0; i < kKeep.uCount; ++i)
    {
        Push(kFaction.kKept, kKeep.ausGoals[i]);
    }
}

void CullProposals(Faction& kFaction)
{
    const unsigned int uExtension = Extension(kFaction);
    unsigned int auRoom[GalacticAiData::kMaxCategories];
    for (unsigned int i = 0; i < GalacticAiData::kMaxCategories; ++i)
    {
        auRoom[i] = CountIn(kFaction, kFaction.kActive, i) + uExtension;
    }
    Sort(kFaction, kFaction.kProposed);
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < kFaction.kProposed.uCount; ++i)
    {
        const unsigned short usSlot = kFaction.kProposed.ausGoals[i];
        unsigned int& uRoom = auRoom[kFaction.akPool[usSlot].uCategory];
        if (uRoom)
        {
            --uRoom;
            kFaction.kProposed.ausGoals[uCount++] = usSlot;
        }
    }
    kFaction.kProposed.uCount = uCount;
}

void Maintain(Faction& kFaction)
{
    GalacticAiBudget::Maintain(kFaction.iPlayer);
    for (unsigned int i = 0; i < kFaction.kActive.uCount; ++i)
    {
        Goal& kGoal = kFaction.akPool[kFaction.kActive.ausGoals[i]];
        kGoal.bNoUnits = false;
        GalacticAiSelect::Ignore_Reservations(kGoal.uSerial);
        if (Applies(kFaction, TypeOf(kGoal), kGoal.iTarget))
        {
            Desire(kFaction, kGoal.uGoal, kGoal.uEquation, kGoal.iTarget, &kGoal.fDesire);
        }
    }
    Sort(kFaction, kFaction.kActive);
    CullProposals(kFaction);
    unsigned int auOrder[GalacticAiData::kMaxCategories];
    const unsigned int uCategories = GalacticAiBudget::Order(kFaction.iPlayer, auOrder);
    kFaction.kKept.uCount = 0;
    for (unsigned int i = 0; i < uCategories; ++i)
    {
        MaintainCategory(kFaction, auOrder[i]);
    }
    kFaction.kActive = kFaction.kKept;
    kFaction.kProposed.uCount = 0;
    memset(kFaction.abUsed, 0, sizeof(kFaction.abUsed));
    for (unsigned int i = 0; i < kFaction.kActive.uCount; ++i)
    {
        kFaction.abUsed[kFaction.kActive.ausGoals[i]] = true;
    }
}

void StartPlans(Faction& kFaction)
{
    const GalacticAi::Hooks& kHooks = *GalacticAi::ActiveHooks();
    for (unsigned int i = 0; kHooks.pfnStartPlan && i < kFaction.kActive.uCount; ++i)
    {
        Goal& kGoal = kFaction.akPool[kFaction.kActive.ausGoals[i]];
        if (kGoal.bRunning || kGoal.bFinished)
        {
            continue;
        }
        if (!GalacticAi::Open())
        {
            return;
        }
        const GalacticAi::Answer eAnswer =
            GalacticAiBuild::Open(kGoal) ? kHooks.pfnStartPlan(kGoal.uSerial) : GalacticAi::kAnswerFailed;
        if (eAnswer == GalacticAi::kAnswerLater)
        {
            return;
        }
        kGoal.bRunning = eAnswer == GalacticAi::kAnswerDone;
        if (!kGoal.bRunning)
        {
            LearnActivation(kFaction, kGoal, false);
            Close(kFaction, kGoal);
        }
    }
}
}

bool GalacticAiGoals::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        if (GalacticAiData::TypeOf((int)p) == kNone)
        {
            continue;
        }
        Faction* const pFaction = (Faction*)EawAlloc(sizeof(Faction));
        if (!pFaction)
        {
            return false;
        }
        memset(pFaction, 0, sizeof(Faction));
        pFaction->iPlayer = (int)p;
        pFaction->uRound = 1;
        spState->apFactions[p] = pFaction;
    }
    return true;
}

void GalacticAiGoals::End()
{
    for (unsigned int p = 0; spState && p < FocCampaign::kMaxPlayers; ++p)
    {
        EawFree(spState->apFactions[p]);
    }
    EawFree(spState);
    spState = 0;
}

void GalacticAiGoals::Start(int iPlayer)
{
    Faction& kFaction = *Of(iPlayer);
    Turn& kTurn = kFaction.kTurn;
    const GalacticAiData::PlayerType& kType = GalacticAiData::PlayerTypeAt(GalacticAiData::TypeOf(iPlayer));
    for (unsigned int s = 0; s < kType.kSets.uCount; ++s)
    {
        const GalacticAiData::Range kEntries =
            GalacticAiData::SetAt(GalacticAiData::RefAt(kType.kSets.uFirst + s)).kEntries;
        for (unsigned int i = 0; i < kEntries.uCount && kTurn.uFunctions < kMaxFunctions; ++i)
        {
            if (GalacticAiData::GoalAt(GalacticAiData::EntryAt(kEntries.uFirst + i).uGoal).bGalactic)
            {
                kFaction.auFunctions[kTurn.uFunctions++] = kEntries.uFirst + i;
            }
        }
    }
    if (kTurn.uFunctions == kMaxFunctions)
    {
        EawLog("galactic ai: the goal functions of %s stop at %u", GalacticSim::PlayerName(iPlayer), kMaxFunctions);
    }
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        if (!GalacticSim::Planet(i).bBackground)
        {
            kFaction.ausTargets[kTurn.uTargets++] = (unsigned short)i;
        }
    }
    kTurn.uNontrivial = std::max(1u, kTurn.uTargets) * kTurn.uFunctions;
    kTurn.uPerFrame = PerFrame(kTurn.uNontrivial);
    for (Setting& kSetting : kFaction.akGoals)
    {
        kSetting.iPriority = 1;
    }
    for (Setting& kSetting : kFaction.akPlans)
    {
        kSetting.iPriority = 1;
    }
    kFaction.uTemplates = std::min(kType.kTemplates.uCount, kMaxTemplates);
    if (kFaction.uTemplates < kType.kTemplates.uCount)
    {
        EawLog("galactic ai: the templates of %s stop at %u", GalacticSim::PlayerName(iPlayer), kMaxTemplates);
    }
    for (unsigned int i = 0; i < kFaction.uTemplates; ++i)
    {
        kFaction.auTemplates[i] = GalacticAiData::RefAt(kType.kTemplates.uFirst + i);
        if (i == 0 || Above(GalacticAiData::TemplateAt(kFaction.auTemplates[i]).uTrigger, iPlayer))
        {
            Enter(kFaction, i);
        }
    }
    GalacticAiBudget::Initialize(iPlayer);
}

bool GalacticAiGoals::ServiceGoals(int iPlayer)
{
    Faction& kFaction = *Of(iPlayer);
    Turn& kTurn = kFaction.kTurn;
    kTurn.uVisits = 0;
    kTurn.uCounted = 0;
    StartPlans(kFaction);
    if (kTurn.iSleep >= 1)
    {
        --kTurn.iSleep;
        return true;
    }
    Propose(kFaction);
    if (!kFaction.bDue)
    {
        return true;
    }
    if (!GalacticAi::Open())
    {
        return false;
    }
    Maintain(kFaction);
    StartPlans(kFaction);
    kFaction.bDue = false;
    ++kTurn.uPasses;
    kTurn.uPerFrame = PerFrame(kTurn.uNontrivial);
    kTurn.uNontrivial = 0;
    const GalacticAiData::Row& kRow = GalacticAiData::Get_Difficulty_Adjustment(iPlayer);
    kTurn.iSleep = JsMath::ClampedInt(Fround(GalacticClock::kLogicFps * kRow.dGoalSleep));
    return true;
}

bool GalacticAiGoals::ServicePlans(int iPlayer)
{
    Faction& kFaction = *Of(iPlayer);
    const GalacticAi::Hooks& kHooks = *GalacticAi::ActiveHooks();
    for (unsigned int i = 0; i < kFaction.kActive.uCount; ++i)
    {
        const unsigned int uSlot = kFaction.kActive.ausGoals[i];
        Goal& kGoal = kFaction.akPool[uSlot];
        if (!kGoal.bRunning || kFaction.auPumped[uSlot] == kFaction.uRound)
        {
            continue;
        }
        if (!GalacticAi::Open())
        {
            return false;
        }
        kFaction.auPumped[uSlot] = kFaction.uRound;
        GalacticAi::Deliver();
        if (kHooks.pfnPumpPlan && !kGoal.bExited)
        {
            kHooks.pfnPumpPlan(kGoal.uSerial);
            GalacticAi::Deliver();
        }
        if (kGoal.bExited)
        {
            Close(kFaction, kGoal);
        }
    }
    ++kFaction.uRound;
    return true;
}

void GalacticAiGoals::ServiceTemplates(int iPlayer)
{
    Faction& kFaction = *Of(iPlayer);
    if (!kFaction.uTemplates)
    {
        return;
    }
    const unsigned int uVisits = std::max(kFaction.uTemplates / (GalacticClock::kLogicFps * 10), 1u);
    for (unsigned int i = 0; i < uVisits; ++i)
    {
        const unsigned int uIndex = kFaction.uCursor;
        kFaction.uCursor = (uIndex + 1) % kFaction.uTemplates;
        if (!kFaction.abTemplates[uIndex] &&
            Above(GalacticAiData::TemplateAt(kFaction.auTemplates[uIndex]).uTrigger, iPlayer))
        {
            Enter(kFaction, uIndex);
        }
    }
    unsigned int uLeft = 0;
    for (unsigned int i = 0; i < kFaction.uOrder; ++i)
    {
        const unsigned int uIndex = kFaction.auOrder[i];
        const GalacticAiData::Template& kTemplate = GalacticAiData::TemplateAt(kFaction.auTemplates[uIndex]);
        const bool bLeaves = uIndex != 0 && (kTemplate.uUntrigger != kNone ? Above(kTemplate.uUntrigger, iPlayer)
                                                                          : !Above(kTemplate.uTrigger, iPlayer));
        if (bLeaves)
        {
            kFaction.abTemplates[uIndex] = false;
            Reset(kFaction, kFaction.auTemplates[uIndex]);
            continue;
        }
        kFaction.auOrder[uLeft++] = uIndex;
    }
    if (uLeft == kFaction.uOrder)
    {
        return;
    }
    kFaction.uOrder = uLeft;
    GalacticAiBudget::ClearEquations(iPlayer);
    for (unsigned int i = 0; i < uLeft; ++i)
    {
        Apply(kFaction, kFaction.auTemplates[kFaction.auOrder[i]]);
    }
}

void GalacticAiGoals::ServiceLearning(int iPlayer)
{
    Faction& kFaction = *Of(iPlayer);
    const long long iFrame = GalacticClock::SyncFrame();
    unsigned int uLeft = 0;
    for (unsigned int i = 0; i < kFaction.uOutcomes; ++i)
    {
        const Outcome kOutcome = kFaction.akOutcomes[i];
        bool bStays = kOutcome.iExpiry > iFrame;
        for (unsigned int j = 0; !bStays && j < uLeft; ++j)
        {
            const Outcome& kOlder = kFaction.akOutcomes[j];
            bStays = kOlder.eKind == kOutcome.eKind && kOlder.uKey == kOutcome.uKey &&
                     kOlder.iTarget == kOutcome.iTarget;
        }
        if (bStays)
        {
            kFaction.akOutcomes[uLeft++] = kOutcome;
        }
    }
    kFaction.uOutcomes = uLeft;
}

const Goal* GalacticAiGoals::Find(unsigned int uSerial)
{
    return FindGoal(uSerial);
}

unsigned int GalacticAiGoals::Active(int iPlayer)
{
    const Faction* const pFaction = Of(iPlayer);
    return pFaction ? pFaction->kActive.uCount : 0;
}

const Goal& GalacticAiGoals::ActiveAt(int iPlayer, unsigned int uIndex)
{
    const Faction& kFaction = *Of(iPlayer);
    return kFaction.akPool[kFaction.kActive.ausGoals[uIndex]];
}

unsigned int GalacticAiGoals::ActiveIn(int iPlayer, unsigned long long uCategory)
{
    const Faction* const pFaction = Of(iPlayer);
    return pFaction && uCategory < GalacticAiData::kMaxCategories
               ? CountIn(*pFaction, pFaction->kActive, (unsigned int)uCategory)
               : 0;
}

unsigned int GalacticAiGoals::PlanFailures(int iPlayer, unsigned int uPlan, int iTarget)
{
    const Faction* const pFaction = Of(iPlayer);
    return pFaction ? Failures(*pFaction, kPlanOutcome, uPlan, iTarget) : 0;
}

unsigned int GalacticAiGoals::Outcomes(int iPlayer)
{
    const Faction* const pFaction = Of(iPlayer);
    return pFaction ? pFaction->uOutcomes : 0;
}

const Turn& GalacticAiGoals::TurnOf(int iPlayer)
{
    return Of(iPlayer)->kTurn;
}

const Setting& GalacticAiGoals::GoalSetting(int iPlayer, unsigned int uGoal)
{
    return Of(iPlayer)->akGoals[uGoal];
}

const Setting& GalacticAiGoals::PlanSetting(int iPlayer, unsigned int uPlan)
{
    return Of(iPlayer)->akPlans[uPlan];
}

void GalacticAiGoals::BlockProposals(int iPlayer, bool bBlock)
{
    Faction* const pFaction = Of(iPlayer);
    if (pFaction)
    {
        pFaction->iBlocks = bBlock ? pFaction->iBlocks + 1 : std::max(pFaction->iBlocks - 1, 0);
    }
}

bool GalacticAiGoals::SetRemovable(unsigned int uSerial, bool bRemovable)
{
    Goal* const pGoal = FindGoal(uSerial);
    if (pGoal)
    {
        pGoal->bRemovable = bRemovable;
    }
    return pGoal != 0;
}

bool GalacticAiGoals::Set_Test_Target_Contrast(unsigned int uSerial, bool bTest)
{
    Goal* const pGoal = FindGoal(uSerial);
    if (pGoal)
    {
        pGoal->bTestContrast = bTest;
    }
    return pGoal != 0;
}

void GalacticAiGoals::Remove_Unit(unsigned int uSerial, int iObject, unsigned int uObjectSerial)
{
    Goal* const pGoal = iObject >= 0 ? FindGoal(uSerial) : 0;
    if (!pGoal)
    {
        return;
    }
    GalacticAi::Unit* const pUnits = pGoal->kEstimate.akUnits;
    GalacticAi::Unit* const pEnd =
        std::remove_if(pUnits, pUnits + pGoal->kEstimate.uUnits, [&](const GalacticAi::Unit& kUnit) {
            return kUnit.iObject == iObject && kUnit.uSerial == uObjectSerial;
        });
    pGoal->kEstimate.uUnits = (unsigned int)(pEnd - pUnits);
}

bool GalacticAiGoals::Exit(unsigned int uSerial, bool bResult)
{
    Goal* const pGoal = FindGoal(uSerial);
    if (pGoal)
    {
        pGoal->bExited = true;
        pGoal->bResult = bResult;
    }
    return pGoal != 0;
}

void GalacticAiGoals::Purge(int iPlayer, unsigned int uKeep)
{
    Faction* const pFaction = Of(iPlayer);
    for (unsigned int i = 0; pFaction && i < pFaction->kActive.uCount; ++i)
    {
        Goal& kGoal = pFaction->akPool[pFaction->kActive.ausGoals[i]];
        if (kGoal.bRunning && kGoal.bRemovable && !kGoal.bExited && kGoal.uSerial != uKeep)
        {
            kGoal.bExited = true;
            kGoal.bPurged = true;
        }
    }
}

bool GalacticAiGoals::GiveBonus(int iPlayer, unsigned int uGoal, int iTarget, float fBonus)
{
    Faction* const pFaction = Of(iPlayer);
    for (unsigned int i = 0; pFaction && i < pFaction->kProposed.uCount; ++i)
    {
        Goal& kGoal = pFaction->akPool[pFaction->kProposed.ausGoals[i]];
        if (kGoal.uGoal == uGoal && kGoal.iTarget == iTarget)
        {
            const float fDesire = Fround((double)kGoal.fDesire + fBonus);
            kGoal.fDesire = std::min(std::max(fDesire, 0.0f), GalacticAiBudget::kMaxAmount);
            return true;
        }
    }
    return false;
}

bool GalacticAiGoals::Matches(int iPlayer, unsigned int uFlags, int iTarget)
{
    if (iTarget < 0 || !GalacticAiReach::Usable(iPlayer, (unsigned int)iTarget))
    {
        return false;
    }
    const int iOwner = GalacticSim::Planet((unsigned int)iTarget).iControlPlayer;
    if (iOwner == iPlayer)
    {
        return (uFlags & GalacticAiData::kFriendly) != 0;
    }
    if (iOwner < 0 || iOwner == GalacticPolitics::NeutralPlayer())
    {
        return (uFlags & GalacticAiData::kNeutral) != 0;
    }
    return (uFlags & GalacticAiData::kEnemy) != 0 &&
           !GalacticAiForces::Related(iPlayer, GalacticAiForces::kFriendly, iOwner);
}
