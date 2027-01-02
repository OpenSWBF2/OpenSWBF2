#include "EawFL/GalacticAi.h"

#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiEquations.h"
#include "EawFL/GalacticAiGoals.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiRoutes.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/InvasionBlockStatus.h"

namespace
{
enum Step
{
    kPerception,
    kGoals,
    kPlanning,
    kExecution,
    kLearning,
    kTemplates,
    kSteps
};

const unsigned int kauIntervals[kSteps] = {300, 1, 3, 3, 300, 1};
const char* const kapcSteps[kSteps] = {"ai perception", "ai goals",    "ai planning",
                                       "ai execution",  "ai learning", "ai templates"};

struct Turns
{
    unsigned int auDue[FocCampaign::kMaxPlayers][kSteps];
    bool abStarted[FocCampaign::kMaxPlayers];
    unsigned int uFirst;
    unsigned int uOwners;
};

const GalacticAi::Hooks* spHooks;
GalacticAi::EstimateFn spfnEstimate;
bool sbLoaded;
Turns skTurns;
GalacticAi::Signal sakSignals[GalacticAi::kMaxSignals];
unsigned int suFirstSignal;
unsigned int suSignals;

void BudgetOf(int iPlayer, unsigned int uCategory, GalacticAiPerception::Budget* pOut)
{
    const GalacticAiBudget::Account& kAccount = GalacticAiBudget::AccountOf(iPlayer);
    if (uCategory == GalacticAiPerception::kAllCategories)
    {
        pOut->fIncome = kAccount.fServiceIncome;
    }
    else if (uCategory < GalacticAiData::kMaxCategories)
    {
        pOut->fIncome = kAccount.akCategories[uCategory].fIncome;
        pOut->fResources = kAccount.akCategories[uCategory].fCash;
    }
}

const GalacticAiPerception::Sources kSources = {BudgetOf, GalacticAiBuild::TaskOf, GalacticAiGoals::ActiveIn};

bool RunStep(int iPlayer, unsigned int uStep)
{
    switch (uStep)
    {
    case kGoals:
        return GalacticAiGoals::ServiceGoals(iPlayer);
    case kPlanning:
        return GalacticAiGoals::ServicePlans(iPlayer);
    case kExecution:
        if (!GalacticAi::Open())
        {
            return false;
        }
        GalacticAiRoutes::Service(iPlayer);
        GalacticAiBuild::Admit(iPlayer);
        GalacticAiMoves::Service(iPlayer);
        GalacticAiBuild::LandIdle(iPlayer);
        if (spHooks->pfnFreeStoreMain)
        {
            spHooks->pfnFreeStoreMain(iPlayer);
        }
        GalacticAiBuild::Service(iPlayer);
        return true;
    case kLearning:
        GalacticAiGoals::ServiceLearning(iPlayer);
        return true;
    case kTemplates:
        GalacticAiGoals::ServiceTemplates(iPlayer);
        return true;
    default:
        return true;
    }
}

void RunTurn(int iPlayer)
{
    if (!skTurns.abStarted[iPlayer])
    {
        skTurns.abStarted[iPlayer] = true;
        GalacticSim::EnterStep("ai start");
        GalacticAiGoals::Start(iPlayer);
        GalacticAiReach::Refresh(iPlayer);
        GalacticAiReach::Connect(iPlayer);
        GalacticAiRoutes::Start(iPlayer);
    }
    const unsigned int uFrame = GalacticClock::SyncFrame();
    for (unsigned int i = 0; i < kSteps; ++i)
    {
        GalacticSim::EnterStep(kapcSteps[i]);
        unsigned int& uDue = skTurns.auDue[iPlayer][i];
        if (uDue <= uFrame && RunStep(iPlayer, i))
        {
            uDue = uFrame + kauIntervals[i];
        }
    }
}
}

void GalacticAi::SetHooks(const Hooks* pHooks)
{
    spHooks = pHooks;
}

bool GalacticAi::Load(const FocCampaign::Start* pStart)
{
    if (sbLoaded || !pStart || GalacticSim::Players() == 0)
    {
        EawLog("galactic ai: load refused, %s", sbLoaded ? "the data is already loaded" : "no conquest runs");
        return false;
    }
    sbLoaded = true;
    memset(&skTurns, 0, sizeof(skTurns));
    suFirstSignal = 0;
    suSignals = 0;
    if (!GalacticAiEquations::Begin() || !GalacticAiPerception::Begin(*pStart) ||
        !GalacticAiData::Begin(*pStart) || !GalacticAiReach::Begin() || !GalacticAiRoutes::Begin() ||
        !GalacticAiBudget::Begin() || !GalacticAiSelect::Begin() ||
        !GalacticAiMoves::Begin() || !InvasionBlockStatus::Begin() || !GalacticAiBuild::Begin() || !GalacticAiGoals::Begin())
    {
        EawLog("galactic ai: out of memory, the AI stays off");
        End();
        return false;
    }
    GalacticAiPerception::SetSources(&kSources);
    return true;
}

void GalacticAi::End()
{
    GalacticAiPerception::SetSources(0);
    GalacticAiGoals::End();
    GalacticAiBuild::End();
    InvasionBlockStatus::End();
    GalacticAiMoves::End();
    GalacticAiSelect::End();
    GalacticAiBudget::End();
    GalacticAiRoutes::End();
    GalacticAiReach::End();
    GalacticAiData::End();
    GalacticAiPerception::End();
    GalacticAiEquations::End();
    suSignals = 0;
    sbLoaded = false;
}

bool GalacticAi::Active()
{
    return sbLoaded && spHooks && GalacticAiData::AiPlayers() != 0;
}

bool GalacticAi::Open()
{
    return !spHooks || !spHooks->pfnOpen || spHooks->pfnOpen();
}

const GalacticAi::Hooks* GalacticAi::ActiveHooks()
{
    return spHooks;
}

void GalacticAi::SetEstimate(EstimateFn pfnEstimate)
{
    spfnEstimate = pfnEstimate;
}

bool GalacticAi::EstimateGoal(unsigned int uGoal, Estimate* pOut)
{
    if (spfnEstimate)
    {
        return spfnEstimate(uGoal, pOut) && pOut->uUnits <= kMaxUnits;
    }
    const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    return pGoal && GalacticAiSelect::Select(*pGoal, !pGoal->bSelected, pOut);
}

void GalacticAi::Tell(const Signal& kSignal)
{
    EawLog("galactic ai goal %u force %u: %s %s", kSignal.uGoal, kSignal.uForce,
           GalacticAiBuild::EventName(kSignal.uEvent),
           kSignal.uType != FocDatabase::kNone ? FocDatabase::Name(kSignal.uType) : "");
    if (suSignals == kMaxSignals)
    {
        EawLog("galactic ai: %u events wait, one is lost and its goal ends", kMaxSignals);
        const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(kSignal.uGoal);
        if (pGoal && !pGoal->bExited)
        {
            GalacticAiGoals::Exit(kSignal.uGoal, false);
        }
        return;
    }
    sakSignals[(suFirstSignal + suSignals++) % kMaxSignals] = kSignal;
}

void GalacticAi::Deliver()
{
    while (suSignals && Open())
    {
        const Signal kSignal = sakSignals[suFirstSignal];
        const GalacticAiGoals::Goal* const pGoal = GalacticAiGoals::Find(kSignal.uGoal);
        if (pGoal && pGoal->bRunning && !pGoal->bExited && !pGoal->bFinished && spHooks && spHooks->pfnTell &&
            !spHooks->pfnTell(kSignal))
        {
            return;
        }
        suFirstSignal = (suFirstSignal + 1) % kMaxSignals;
        --suSignals;
    }
}

void GalacticAi::TargetChanged(unsigned int uPlanet, unsigned int uEvent, int iFrom, int iTo)
{
    for (unsigned int p = 0; Active() && p < GalacticSim::Players(); ++p)
    {
        for (unsigned int i = 0; i < GalacticAiGoals::Active((int)p); ++i)
        {
            const GalacticAiGoals::Goal& kGoal = GalacticAiGoals::ActiveAt((int)p, i);
            const unsigned int uForces =
                kGoal.bRunning && kGoal.iTarget == (int)uPlanet ? GalacticAiData::PlanAt(kGoal.uPlan).kForces.uCount : 0;
            for (unsigned int f = 0; f < uForces; ++f)
            {
                const Signal kSignal = {kGoal.uSerial, f, uEvent, FocDatabase::kNone, iFrom, iTo};
                Tell(kSignal);
            }
        }
    }
}

void GalacticAi::Service()
{
    if (!Active() || GalacticClock::Paused())
    {
        return;
    }
    GalacticAiBuild::Losses();
    Deliver();
    const unsigned int uPlayers = GalacticSim::Players();
    const unsigned int uFirst = skTurns.uFirst;
    bool bClosed = false;
    skTurns.uFirst = 0;
    if (skTurns.uOwners != GalacticSim::OwnerSerial())
    {
        skTurns.uOwners = GalacticSim::OwnerSerial();
        GalacticSim::EnterStep("ai start");
        for (unsigned int i = 0; i < uPlayers; ++i)
        {
            if (skTurns.abStarted[i])
            {
                GalacticAiReach::Connect((int)i);
            }
        }
    }
    for (unsigned int i = 0; i < uPlayers; ++i)
    {
        const unsigned int uPlayer = (uFirst + i) % uPlayers;
        if (GalacticAiData::TypeOf((int)uPlayer) == GalacticAiData::kNone)
        {
            continue;
        }
        RunTurn((int)uPlayer);
        if (!bClosed && !Open())
        {
            bClosed = true;
            skTurns.uFirst = (uPlayer + 1) % uPlayers;
        }
    }
}

void GalacticAi::Fiscal(int iPlayer, float fIncome, float fSeconds)
{
    if (Active() && GalacticAiData::Is_AI_Player(iPlayer))
    {
        GalacticAiBudget::Fiscal(iPlayer, fIncome, fSeconds);
    }
    if (Active() && GalacticAiData::TypeOf(iPlayer) != GalacticAiData::kNone)
    {
        const GalacticAiBuild::Tally& kTally = GalacticAiBuild::TallyOf(iPlayer);
        const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iPlayer);
        EawLog("galactic ai cycle: %s credits %.9g income %.9g tech %d goals %u builds started %u finished %u failed %u",
               GalacticSim::PlayerName(iPlayer), kPlayer.fCredits, fIncome, kPlayer.iTech,
               GalacticAiGoals::Active(iPlayer), kTally.uBought, kTally.uFinished, kTally.uFailed);
    }
}

void GalacticAi::Windfall(int iPlayer, float fAmount)
{
    if (Active() && fAmount != 0.0f)
    {
        GalacticAiBudget::Windfall(iPlayer, fAmount);
    }
}

void GalacticAi::Produced(GalacticProduction::Event eEvent, const GalacticProduction::Entry& kEntry,
                          unsigned int uObject)
{
    GalacticAiBuild::Tell(eEvent, kEntry, uObject);
}

bool GalacticAi::Bill(const GalacticProduction::Entry& kEntry, float fDue, float* pfPay)
{
    *pfPay = fDue;
    return Active() && GalacticAiData::TypeOf(kEntry.iPlayer) != GalacticAiData::kNone
               ? GalacticAiBuild::Bill(kEntry, fDue, pfPay)
               : GalacticSim::Player((unsigned int)kEntry.iPlayer).fCredits >= fDue;
}

void GalacticAi::ServicePlanet(unsigned int uPlanet)
{
    const int iOwner = Active() ? GalacticSim::Planet(uPlanet).iOwner : -1;
    if (iOwner >= 0 && GalacticAiData::TypeOf(iOwner) != GalacticAiData::kNone)
    {
        GalacticAiBuild::ServicePlanet(iOwner, uPlanet);
    }
}

GalacticAi::Answer GalacticAi::Evaluate(const char* pcModule, int iPlayer, int iTarget, const char* pcParameter,
                                        double* pdOut)
{
    return spHooks && spHooks->pfnEvaluate ? spHooks->pfnEvaluate(pcModule, iPlayer, iTarget, pcParameter, pdOut)
                                           : kAnswerFailed;
}
