#include "EawFL/GalacticAiBuild.h"

#include <algorithm>
#include <math.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"

using GalacticAiBuild::kMaxTasks;
using GalacticAiBuild::State;
using GalacticAiBuild::Task;
using GalacticAiGoals::Goal;
using GalacticProduction::Domain;
using GalacticProduction::Entry;
using JsMath::Fround;

namespace
{
struct Ledger
{
    Task akTasks[kMaxTasks];
    unsigned int uTasks;
    unsigned int uSerial;
    unsigned int uOrder;
    bool bFull;
    GalacticAiBuild::Tally kTally;
};

struct Stamp
{
    bool bStarted;
    unsigned int uFrame;
};

struct Site
{
    float fBuild;
    float fTravel;
    float fLevel;
    float fPrice;
    bool bFull;
};

struct Salvage
{
    float fCost;
    float fPower;
    unsigned int uEntered;
    Task* pTask;
};

const unsigned int kTurnFrames = GalacticClock::kLogicFps;

Ledger* spLedgers;
Stamp saaStamps[FocCampaign::kMaxPlanets][GalacticProduction::kDomains];

Ledger* Of(int iPlayer)
{
    return spLedgers && iPlayer >= 0 && iPlayer < (int)FocCampaign::kMaxPlayers ? &spLedgers[iPlayer] : 0;
}

bool Ended(const Task& t)
{
    return t.eState == GalacticAiBuild::kDone || t.eState == GalacticAiBuild::kFailed;
}

void Enter(Task& t, State eState)
{
    t.eState = eState;
    t.uEntered = GalacticClock::SyncFrame();
}

void ToEnd(Ledger& l, Task& t)
{
    t.iPlanet = -1;
    t.fScore = 0.0f;
    t.uUntil = 0;
    t.uOrder = ++l.uOrder;
    Enter(t, GalacticAiBuild::kWaiting);
}

Domain DomainOf(const Task& t)
{
    return GalacticProduction::IsBuiltOnGround(t.uType) ? GalacticProduction::kGround : GalacticProduction::kSpace;
}

int ForcedPlanet(const Task& t, const Goal& kGoal)
{
    return GalacticAiSelect::Structure(t.uType) ? kGoal.iTarget : -1;
}

Task* FindEntry(Ledger& l, unsigned int uEntry)
{
    for (unsigned int i = 0; uEntry && i < l.uTasks; ++i)
    {
        if (l.akTasks[i].uEntry == uEntry)
        {
            return &l.akTasks[i];
        }
    }
    return 0;
}

const Entry* EntryOf(const Task& t, unsigned int* puIndex)
{
    unsigned int uCount = 0;
    const Entry* const pQueue =
        t.iPlanet >= 0 && t.uEntry ? GalacticProduction::Queue((unsigned int)t.iPlanet, DomainOf(t), &uCount) : 0;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (pQueue[i].uSerial == t.uEntry)
        {
            *puIndex = i;
            return &pQueue[i];
        }
    }
    return 0;
}

void Signal(unsigned int uGoal, unsigned int uForce, GalacticAiBuild::Event eEvent, FocDatabase::Object uType)
{
    EawLog("galactic ai goal %u force %u: %s %s", uGoal, uForce,
           eEvent == GalacticAiBuild::kProductionFailed ? "Production_Failed" : "No_Units_Remaining",
           uType != FocDatabase::kNone ? FocDatabase::Name(uType) : "");
    if (GalacticAi::ActiveHooks() && GalacticAi::ActiveHooks()->pfnSignal)
    {
        GalacticAi::ActiveHooks()->pfnSignal(uGoal, uForce, eEvent, uType);
    }
}

bool Lists(const Ledger& l, unsigned int uGoal, unsigned int uForce, bool bOrdinary)
{
    for (unsigned int i = 0; i < l.uTasks; ++i)
    {
        const Task& t = l.akTasks[i];
        if (t.bListed && t.uGoal == uGoal && t.uForce == uForce &&
            (!bOrdinary || GalacticAiSelect::Ordinary(t.uType)))
        {
            return true;
        }
    }
    return false;
}

void TakeOut(const Ledger& l, Task& t, bool bOrdinary)
{
    t.bListed = false;
    if (!Lists(l, t.uGoal, t.uForce, bOrdinary))
    {
        Signal(t.uGoal, t.uForce, GalacticAiBuild::kNoUnitsRemaining, FocDatabase::kNone);
    }
}

void Fail(Ledger& l, Task& t)
{
    ++l.kTally.uFailed;
    Enter(t, GalacticAiBuild::kFailed);
    t.uUntil = 0;
    Signal(t.uGoal, t.uForce, GalacticAiBuild::kProductionFailed, t.uType);
    TakeOut(l, t, false);
}

void Lose(Ledger& l, Task& t)
{
    if (GalacticAiSelect::HoldOf((unsigned int)t.iObject).uAssigned == t.uGoal)
    {
        GalacticAiSelect::Release((unsigned int)t.iObject);
    }
    t.iObject = -1;
    if (t.bJoined)
    {
        t.bJoined = false;
        TakeOut(l, t, true);
        return;
    }
    Fail(l, t);
}

void Allocate(int iPlayer, Task& t)
{
    if (!t.bAllocated)
    {
        t.bAllocated = true;
        GalacticAiBudget::Allocate(iPlayer, t.uGoal, GalacticAiSelect::PlainPrice(t.uType));
    }
}

void CountShips(const Ledger& l, const Goal& kGoal, Task& t, unsigned int* puPresent, unsigned int* puGone)
{
    *puPresent = 0;
    *puGone = 0;
    for (unsigned int i = 0; i < kGoal.kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kGoal.kEstimate.akUnits[i];
        bool bSeen = kUnit.iObject < 0 || kUnit.uType != t.uType;
        for (unsigned int j = 0; !bSeen && j < i; ++j)
        {
            bSeen = kGoal.kEstimate.akUnits[j].iObject == kUnit.iObject;
        }
        for (unsigned int j = 0; !bSeen && j < l.uTasks; ++j)
        {
            const Task& kOther = l.akTasks[j];
            bSeen = kOther.uGoal == t.uGoal && kOther.bArrived && kOther.iChosen == kUnit.iObject;
        }
        if (bSeen)
        {
            continue;
        }
        const unsigned int uObject = (unsigned int)kUnit.iObject;
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
        if (!kObject.bAlive || kObject.iOwner != kGoal.iPlayer)
        {
            ++*puGone;
        }
        else if (GalacticAiSelect::Free(kGoal.iPlayer, uObject) &&
                 GalacticAiSelect::HoldOf(uObject).uReserved == kGoal.uSerial)
        {
            ++*puPresent;
        }
    }
}

enum Offer
{
    kRefused,
    kWaits,
    kTaken
};

Offer Take(Ledger& l, const Goal& kGoal, Task& t)
{
    Offer eOffer = kRefused;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (!GalacticAiSelect::Free(kGoal.iPlayer, i) || GalacticAiSelect::HoldOf(i).uReserved != t.uGoal ||
            GalacticSim::HeldType(GalacticSim::ObjectAt(i)) != t.uType)
        {
            continue;
        }
        if (GalacticAiBuild::InTransit(i))
        {
            eOffer = kWaits;
            continue;
        }
        GalacticAiSelect::Assign(i, t.uGoal, t.uForce);
        t.iObject = (int)i;
        t.iChosen = (int)i;
        t.bArrived = true;
        t.bJoined = t.iStage < 0;
        Enter(t, GalacticAiBuild::kDone);
        for (unsigned int j = 0; j < l.uTasks; ++j)
        {
            Task& kOther = l.akTasks[j];
            if (kOther.eState == GalacticAiBuild::kLooking && kOther.uGoal == t.uGoal && kOther.uType == t.uType &&
                kOther.iChances > 0)
            {
                --kOther.iChances;
            }
        }
        return kTaken;
    }
    return eOffer;
}

void Look(Ledger& l, const Goal& kGoal, Task& t)
{
    const Offer eOffer = Take(l, kGoal, t);
    if (eOffer == kTaken)
    {
        return;
    }
    unsigned int uPresent = 0;
    unsigned int uGone = 0;
    CountShips(l, kGoal, t, &uPresent, &uGone);
    if (eOffer == kWaits || (t.iChances != 0 && uGone))
    {
        return;
    }
    t.iChosen = -1;
    Enter(t, GalacticAiBuild::kWaiting);
    Allocate(kGoal.iPlayer, t);
}

void Finish(Ledger& l, Task& t)
{
    if (t.iObject < 0 && !GalacticAiSelect::Structure(t.uType) && !GalacticProduction::IsTech(t.uType))
    {
        Fail(l, t);
        return;
    }
    ++l.kTally.uFinished;
    Enter(t, GalacticAiBuild::kDone);
    const unsigned int uObject = (unsigned int)t.iObject;
    const bool bClaimed = t.iObject >= 0 && GalacticAiSelect::HoldOf(uObject).uAssigned == t.uGoal;
    if (bClaimed && t.iStage < 0)
    {
        GalacticAiSelect::Release(uObject);
    }
    t.iObject = bClaimed && t.iStage >= 0 ? t.iObject : -1;
}

bool Reaches(int iPlayer, const Task& t, const Goal& kGoal, unsigned int uPlanet)
{
    const int iTo = t.iStage >= 0 ? t.iStage : kGoal.iTarget;
    if (iTo < 0)
    {
        return true;
    }
    GalacticAiData::Reach eReach =
        t.iStage >= 0 ? GalacticAiData::kReachFriendlyOnly : GalacticAiData::kReachEnemyDestination;
    eReach = t.bSynchronized ? GalacticAiData::kReachEnemyUndefended : eReach;
    eReach = GalacticProduction::IsStealth(t.uType) ? GalacticAiData::kReachAny : eReach;
    const unsigned short* pusSites = 0;
    const unsigned int uSites = GalacticAiReach::Sites(iPlayer, (unsigned int)iTo, eReach, &pusSites);
    return std::find(pusSites, pusSites + uSites, (unsigned short)uPlanet) != pusSites + uSites;
}

bool SiteAt(int iPlayer, const Task& t, const Goal& kGoal, unsigned int uPlanet, Site* pOut)
{
    const int iForced = ForcedPlanet(t, kGoal);
    const bool bCompany = GalacticAiSelect::Company(t.uType);
    const Domain eDomain = DomainOf(t);
    if ((iForced >= 0 && iForced != (int)uPlanet) ||
        (iForced < 0 && ((t.iStage >= 0 && !bCompany && !GalacticAiSelect::CanJump(t.uType)) ||
                         !Reaches(iPlayer, t, kGoal, uPlanet))) ||
        GalacticProduction::Admit(iPlayer, uPlanet, t.uType, eDomain) != GalacticProduction::kGateNone)
    {
        return false;
    }
    const float fSpeed = iForced < 0 && t.iStage >= 0 ? GalacticAiSelect::JumpSpeed(t.uType, iPlayer) : 0.0f;
    int iGround = 0;
    int iStar = 0;
    GalacticProduction::RequiredBases(t.uType, &iGround, &iStar);
    const int iLevels = iGround == 0 ? GalacticProduction::StationLevel(uPlanet, iPlayer) - iStar
                                     : GalacticProduction::GroundBaseLevel(uPlanet, -1) - iGround;
    pOut->fBuild = GalacticProduction::Seconds(iPlayer, uPlanet, t.uType);
    pOut->fPrice = GalacticProduction::Price(iPlayer, uPlanet, t.uType);
    pOut->fTravel =
        fSpeed > 0.0f ? Fround((double)GalacticAiSelect::Distance(uPlanet, (unsigned int)t.iStage) / fSpeed) : 0.0f;
    pOut->fLevel = Fround((double)Fround((double)iLevels * GalacticAiSelect::kLevelWeight) + 1.0);
    pOut->bFull = t.iStage < 0 && kGoal.iTarget < 0 && bCompany &&
                  GalacticFleets::Landed(uPlanet) >= GalacticFleets::GroundCapacity();
    return true;
}

struct Turn
{
    Ledger& l;
    int iPlayer;
    unsigned int uPlanet;
    Domain eDomain;
    unsigned int uNow;
    float fQueued;

    float Wait(const Task& t) const
    {
        return GalacticAiBudget::PurchaseWait(iPlayer, t.uGoal, GalacticAiSelect::PlainPrice(t.uType));
    }
    void Add(const Task& t, const Site& kSite)
    {
        fQueued = Fround((double)fQueued + std::max(kSite.fBuild, Wait(t)));
    }
    template <typename Fn>
    unsigned int Ordered(unsigned short* pusOut, Fn fnKeep) const
    {
        unsigned int uCount = 0;
        for (unsigned int i = 0; i < l.uTasks; ++i)
        {
            const Task& t = l.akTasks[i];
            if ((t.eState == GalacticAiBuild::kWaiting || t.eState == GalacticAiBuild::kQueued) && t.bAllocated &&
                DomainOf(t) == eDomain && fnKeep(t))
            {
                pusOut[uCount++] = (unsigned short)i;
            }
        }
        std::sort(pusOut, pusOut + uCount, [this](unsigned short a, unsigned short b) {
            return l.akTasks[a].uOrder < l.akTasks[b].uOrder;
        });
        return uCount;
    }
    unsigned int Held(unsigned short* pusOut) const
    {
        return Ordered(pusOut, [this](const Task& t) {
            return t.eState == GalacticAiBuild::kQueued && t.iPlanet == (int)uPlanet;
        });
    }
};

void ServiceHeld(Turn& r)
{
    unsigned short aus[kMaxTasks];
    const unsigned int uCount = r.Held(aus);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        Task& t = r.l.akTasks[aus[i]];
        const Goal* const pGoal = GalacticAiGoals::Find(t.uGoal);
        Site kSite;
        const bool bSite = pGoal && SiteAt(r.iPlayer, t, *pGoal, r.uPlanet, &kSite);
        const bool bForced = pGoal && ForcedPlanet(t, *pGoal) >= 0;
        if (bForced && !bSite)
        {
            Fail(r.l, t);
        }
        else if (!bSite || (!bForced && (t.uUntil <= r.uNow || r.Wait(t) < r.fQueued)))
        {
            ToEnd(r.l, t);
        }
        else
        {
            r.Add(t, kSite);
        }
    }
}

void TakeIn(Turn& r)
{
    unsigned short aus[kMaxTasks];
    const unsigned int uCount = r.Ordered(aus, [&](const Task& t) {
        const bool bOpen = t.eState == GalacticAiBuild::kWaiting && !t.bOffered;
        const Goal* const pGoal = bOpen ? GalacticAiGoals::Find(t.uGoal) : 0;
        const int iForced = pGoal ? ForcedPlanet(t, *pGoal) : -1;
        return pGoal && (iForced >= 0 ? iForced : t.iPlanet) == (int)r.uPlanet;
    });
    if (!uCount)
    {
        return;
    }
    Task& t = r.l.akTasks[aus[0]];
    Site kSite;
    const bool bSite = SiteAt(r.iPlayer, t, *GalacticAiGoals::Find(t.uGoal), r.uPlanet, &kSite);
    const unsigned int uReserved =
        (unsigned int)JsMath::ClampedInt(Fround(GalacticAiData::ReservationSeconds() * GalacticClock::kLogicFps));
    t.iPlanet = (int)r.uPlanet;
    t.uOrder = ++r.l.uOrder;
    t.uUntil = r.uNow + std::max(uReserved, 1u);
    Enter(t, GalacticAiBuild::kQueued);
    if (bSite)
    {
        r.Add(t, kSite);
    }
}

void Bid(const Turn& r)
{
    unsigned short aus[kMaxTasks];
    const unsigned int uCount =
        r.Ordered(aus, [](const Task& t) { return t.eState == GalacticAiBuild::kWaiting && !t.bOffered; });
    for (unsigned int i = 0; i < uCount; ++i)
    {
        Task& t = r.l.akTasks[aus[i]];
        const Goal* const pGoal = GalacticAiGoals::Find(t.uGoal);
        if (!pGoal || ForcedPlanet(t, *pGoal) >= 0)
        {
            continue;
        }
        Site kSite;
        const bool bSite = SiteAt(r.iPlayer, t, *pGoal, r.uPlanet, &kSite) && !kSite.bFull && !(r.Wait(t) < r.fQueued);
        float fScore = NAN;
        if (bSite)
        {
            fScore = Fround((double)Fround((double)Fround((double)r.fQueued + kSite.fBuild) + kSite.fTravel) *
                            kSite.fLevel);
            const float fPlain = GalacticAiSelect::PlainPrice(t.uType);
            fScore = fPlain > 0.0f && kSite.fPrice > 0.0f
                         ? Fround((double)fScore * Fround((double)kSite.fPrice / fPlain))
                         : fScore;
        }
        if (!JsMath::Finite(fScore))
        {
            t.iPlanet = t.iPlanet == (int)r.uPlanet ? -1 : t.iPlanet;
        }
        else if (t.iPlanet < 0 || fScore < t.fScore || t.iPlanet == (int)r.uPlanet)
        {
            t.iPlanet = (int)r.uPlanet;
            t.fScore = fScore;
        }
    }
}

bool NeedsObject(FocDatabase::Object uType)
{
    return !GalacticProduction::IsTech(uType) && !GalacticAutoResolve::Behaves(uType, "DUMMY_STAR_BASE") &&
           !GalacticAutoResolve::Behaves(uType, "DUMMY_GROUND_BASE");
}

void StartBuild(Turn& r)
{
    unsigned short aus[kMaxTasks];
    const unsigned int uCount = r.Held(aus);
    Task* pBest = 0;
    float fBest = 0.0f;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        Task& t = r.l.akTasks[aus[i]];
        const Goal* const pGoal = GalacticAiGoals::Find(t.uGoal);
        Site kSite;
        if (!pGoal || !SiteAt(r.iPlayer, t, *pGoal, r.uPlanet, &kSite))
        {
            continue;
        }
        const float fAge = Fround((double)(r.uNow - pGoal->uProposed) / GalacticClock::kLogicFps);
        const float fSpare = Fround((double)Fround((double)pGoal->kEstimate.fSeconds - fAge) - kSite.fBuild);
        if (!pBest || fSpare < fBest)
        {
            pBest = &t;
            fBest = fSpare;
        }
    }
    unsigned int uEntry = 0;
    if (!pBest)
    {
        return;
    }
    if (GalacticSim::Objects() == GalacticSim::kMaxObjects && NeedsObject(pBest->uType))
    {
        Fail(r.l, *pBest);
        return;
    }
    if (!GalacticProduction::Buy(r.iPlayer, r.uPlanet, r.eDomain, pBest->uType, &uEntry))
    {
        ToEnd(r.l, *pBest);
        return;
    }
    ++r.l.kTally.uBought;
    pBest->uEntry = uEntry;
    pBest->uUntil = 0;
    Enter(*pBest, GalacticAiBuild::kBuilding);
    GalacticAiBudget::Mark(r.iPlayer, pBest->uGoal, GalacticAiSelect::PlainPrice(pBest->uType));
}

void TakeTurn(Ledger& l, int iPlayer, unsigned int uPlanet, Domain eDomain)
{
    Stamp& kStamp = saaStamps[uPlanet][eDomain];
    const unsigned int uNow = GalacticClock::SyncFrame();
    if (!kStamp.bStarted)
    {
        kStamp.bStarted = true;
        kStamp.uFrame = uNow - (unsigned int)GalacticRandom::Integer(1, (int)kTurnFrames);
    }
    if (uNow - kStamp.uFrame <= kTurnFrames)
    {
        return;
    }
    kStamp.uFrame = uNow;
    Turn kTurn = {l, iPlayer, uPlanet, eDomain, uNow, 0.0f};
    unsigned int uCount = 0;
    const Entry* const pQueue = GalacticProduction::Queue(uPlanet, eDomain, &uCount);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        kTurn.fQueued = Fround((double)kTurn.fQueued + pQueue[i].fLast);
    }
    ServiceHeld(kTurn);
    TakeIn(kTurn);
    Bid(kTurn);
    if (!uCount)
    {
        StartBuild(kTurn);
    }
}

void ServiceTask(Ledger& l, int iPlayer, Task& t)
{
    if (t.iObject >= 0)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt((unsigned int)t.iObject);
        if (!kObject.bAlive || kObject.iOwner != iPlayer)
        {
            Lose(l, t);
            return;
        }
    }
    const Goal* const pGoal = Ended(t) || t.eState == GalacticAiBuild::kListed ? 0 : GalacticAiGoals::Find(t.uGoal);
    if (!pGoal)
    {
        return;
    }
    if (t.eState == GalacticAiBuild::kLooking)
    {
        Look(l, *pGoal, t);
        return;
    }
    if (t.eState == GalacticAiBuild::kBuilding && !t.uEntry)
    {
        t.bArrived ? Finish(l, t) : Fail(l, t);
        return;
    }
    if (t.bOffered && t.eState != GalacticAiBuild::kBuilding)
    {
        const Offer eOffer = Take(l, *pGoal, t);
        t.bOffered = eOffer == kWaits;
        if (eOffer == kTaken)
        {
            if (t.bAllocated)
            {
                GalacticAiBudget::Release(iPlayer, t.uGoal, GalacticAiSelect::PlainPrice(t.uType));
            }
            t.bAllocated = false;
            return;
        }
    }
    Allocate(iPlayer, t);
    const int iForced = ForcedPlanet(t, *pGoal);
    const bool bBuilding = t.eState == GalacticAiBuild::kBuilding;
    const int iSite = bBuilding ? t.iPlanet : iForced;
    if (!GalacticProduction::StillFits(iPlayer, iSite, t.uType) ||
        (!bBuilding && iForced >= 0 && GalacticSim::Planet((unsigned int)iForced).iOwner != iPlayer))
    {
        Fail(l, t);
    }
    else if (!bBuilding && iForced < 0 && t.iPlanet >= 0 &&
             GalacticSim::Planet((unsigned int)t.iPlanet).iOwner != iPlayer)
    {
        ToEnd(l, t);
    }
}

void Remove(Ledger& l, unsigned int uGoal)
{
    Task* const pEnd = std::remove_if(l.akTasks, l.akTasks + l.uTasks,
                                      [&](const Task& t) { return t.uGoal == uGoal && !t.uEntry; });
    l.uTasks = (unsigned int)(pEnd - l.akTasks);
}

float PickSalvage(Ledger& l, const Goal& kGoal)
{
    const GalacticAiBudget::Row* const pRow = GalacticAiBudget::RowOf(kGoal.iPlayer, kGoal.uSerial);
    float fPool = pRow ? pRow->fCapital + pRow->fAccumulated : 0.0f;
    Salvage akFound[GalacticAi::kMaxUnits];
    unsigned int uFound = 0;
    for (unsigned int i = 0; i < l.uTasks && uFound < GalacticAi::kMaxUnits; ++i)
    {
        Task& t = l.akTasks[i];
        unsigned int uIndex = 0;
        const Entry* const pEntry = t.uGoal == kGoal.uSerial ? EntryOf(t, &uIndex) : 0;
        const float fCost = pEntry ? Fround(pEntry->fPrice * Fround(1.0f - GalacticProduction::Progress(*pEntry))) : 0.0f;
        if (fCost > 0.0f && fCost <= fPool)
        {
            const Salvage kSalvage = {fCost, GalacticAutoResolve::StrategicPower(t.uType), t.uEntered, &t};
            akFound[uFound++] = kSalvage;
        }
    }
    std::stable_sort(akFound, akFound + uFound, [](const Salvage& kA, const Salvage& kB) {
        return kA.uEntered != kB.uEntered ? kA.uEntered < kB.uEntered : kA.fPower > kB.fPower;
    });
    float fKept = 0.0f;
    for (unsigned int i = 0; i < uFound; ++i)
    {
        if (akFound[i].fCost <= fPool)
        {
            fPool -= akFound[i].fCost;
            fKept += akFound[i].fCost;
            akFound[i].pTask->uEntry = 0;
        }
    }
    return fKept;
}
}

bool GalacticAiBuild::Begin()
{
    End();
    spLedgers = (Ledger*)EawAlloc(sizeof(Ledger) * FocCampaign::kMaxPlayers);
    if (spLedgers)
    {
        memset(spLedgers, 0, sizeof(Ledger) * FocCampaign::kMaxPlayers);
        memset(saaStamps, 0, sizeof(saaStamps));
    }
    return spLedgers != 0;
}

void GalacticAiBuild::End()
{
    EawFree(spLedgers);
    spLedgers = 0;
}

bool GalacticAiBuild::Open(const Goal& kGoal)
{
    Ledger* const pLedger = Of(kGoal.iPlayer);
    if (!pLedger)
    {
        return false;
    }
    Remove(*pLedger, kGoal.uSerial);
    for (unsigned int i = 0; i < kGoal.kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kGoal.kEstimate.akUnits[i];
        if (kUnit.uForce == GalacticAi::kNoForce)
        {
            continue;
        }
        if (pLedger->uTasks == kMaxTasks)
        {
            if (!pLedger->bFull)
            {
                EawLog("galactic ai player %d: over %u build tasks, no plan starts until there is room", kGoal.iPlayer,
                       kMaxTasks);
            }
            pLedger->bFull = true;
            Remove(*pLedger, kGoal.uSerial);
            return false;
        }
        Task& t = pLedger->akTasks[pLedger->uTasks++];
        memset(&t, 0, sizeof(t));
        t.uSerial = ++pLedger->uSerial;
        t.uGoal = kGoal.uSerial;
        t.uForce = kUnit.uForce;
        t.uType = kUnit.uType;
        t.bListed = true;
        t.iChosen = kUnit.iObject;
        t.iChances = -1;
        t.iStage = -1;
        t.iPlanet = -1;
        t.iObject = -1;
    }
    return true;
}

float GalacticAiBuild::Close(const Goal& kGoal)
{
    Ledger* const pLedger = Of(kGoal.iPlayer);
    if (!pLedger)
    {
        return 0.0f;
    }
    const float fKept = PickSalvage(*pLedger, kGoal);
    for (unsigned int i = 0; i < pLedger->uTasks; ++i)
    {
        Task& t = pLedger->akTasks[i];
        if (t.uGoal == kGoal.uSerial)
        {
            if (t.iObject >= 0 && !Ended(t))
            {
                GalacticAiSelect::Release((unsigned int)t.iObject);
            }
            t.bListed = false;
            t.iObject = -1;
            t.eState = Ended(t) ? t.eState : kDone;
        }
    }
    Remove(*pLedger, kGoal.uSerial);
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticAiSelect::HoldOf(i).uAssigned == kGoal.uSerial)
        {
            GalacticAiSelect::Release(i);
        }
    }
    GalacticAiSelect::ReleaseGoal(kGoal.uSerial);
    return fKept;
}

bool GalacticAiBuild::Produce(unsigned int uGoal, unsigned int uForce, int iStage, bool bSynchronized)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    if (!pLedger || GalacticAiData::PlanAt(pGoal->uPlan).bMagic || iStage >= (int)GalacticSim::Planets())
    {
        return false;
    }
    Ledger& l = *pLedger;
    Task* const pEnd = l.akTasks + l.uTasks;
    Task* const pFirst = std::stable_partition(l.akTasks, pEnd, [&](const Task& t) {
        return t.uGoal != uGoal || t.uForce != uForce || t.eState != kListed;
    });
    for (Task* p = pFirst; p != pEnd; ++p)
    {
        p->iStage = iStage;
        p->bSynchronized = bSynchronized;
        p->uOrder = ++l.uOrder;
        Enter(*p, kWaiting);
        unsigned int uPresent = 0;
        unsigned int uGone = 0;
        if (p->iChosen >= 0)
        {
            CountShips(l, *pGoal, *p, &uPresent, &uGone);
            p->iChances = uPresent ? (int)uPresent : -1;
            p->eState = uPresent || !uGone ? kLooking : kWaiting;
            p->iChosen = p->eState == kLooking ? p->iChosen : -1;
        }
    }
    return pFirst != pEnd;
}

bool GalacticAiBuild::Conjure(unsigned int uGoal, unsigned int uForce, unsigned int uPlanet)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    if (!pLedger || !GalacticAiData::PlanAt(pGoal->uPlan).bMagic || uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const int iPlayer = pGoal->iPlayer;
    bool bPlaced = false;
    for (unsigned int i = 0; i < pLedger->uTasks; ++i)
    {
        Task& t = pLedger->akTasks[i];
        if (t.uGoal != uGoal || t.uForce != uForce || t.eState != kListed)
        {
            continue;
        }
        t.iPlanet = (int)uPlanet;
        const int iObject = GalacticProduction::PlaceObject(uPlanet, iPlayer, t.uType);
        if (iObject < 0 && !GalacticAiSelect::Structure(t.uType))
        {
            Fail(*pLedger, t);
            continue;
        }
        bPlaced = true;
        Enter(t, kDone);
        if (iObject >= 0 && GalacticAiSelect::Free(iPlayer, (unsigned int)iObject))
        {
            t.iObject = iObject;
            t.bArrived = true;
            t.bJoined = true;
            GalacticAiSelect::Assign((unsigned int)iObject, uGoal, uForce);
        }
    }
    if (bPlaced)
    {
        GalacticFleets::Relink(uPlanet, iPlayer);
    }
    return bPlaced;
}

unsigned int GalacticAiBuild::Members(unsigned int uGoal, unsigned int uForce, unsigned int* puOut, unsigned int uMax)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    const Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    unsigned int uCount = 0;
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks && uCount < uMax; ++i)
    {
        const Task& t = pLedger->akTasks[i];
        if (t.uGoal == uGoal && t.uForce == uForce && t.bJoined && t.iObject >= 0 &&
            GalacticSim::ObjectAt((unsigned int)t.iObject).bAlive)
        {
            puOut[uCount++] = (unsigned int)t.iObject;
        }
    }
    return uCount;
}

GalacticAi::Answer GalacticAiBuild::Produced(unsigned int uGoal, unsigned int uForce)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    const Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    bool bFailed = !pLedger;
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks; ++i)
    {
        const Task& t = pLedger->akTasks[i];
        if (t.uGoal != uGoal || t.uForce != uForce || t.eState == kListed)
        {
            continue;
        }
        if (!Ended(t) || (t.iObject >= 0 && !t.bJoined))
        {
            return GalacticAi::kAnswerLater;
        }
        bFailed = bFailed || t.eState == kFailed;
    }
    return bFailed ? GalacticAi::kAnswerFailed : GalacticAi::kAnswerDone;
}

unsigned int GalacticAiBuild::Tasks(int iPlayer)
{
    const Ledger* const pLedger = Of(iPlayer);
    return pLedger ? pLedger->uTasks : 0;
}

const GalacticAiBuild::Tally& GalacticAiBuild::TallyOf(int iPlayer)
{
    static const Tally skNone = {};
    const Ledger* const pLedger = Of(iPlayer);
    return pLedger ? pLedger->kTally : skNone;
}

const Task& GalacticAiBuild::TaskAt(int iPlayer, unsigned int uIndex)
{
    return spLedgers[iPlayer].akTasks[uIndex];
}

bool GalacticAiBuild::ReleaseUnit(unsigned int uObject)
{
    Ledger* const pLedger = uObject < GalacticSim::Objects() ? Of(GalacticSim::ObjectAt(uObject).iOwner) : 0;
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks; ++i)
    {
        Task& t = pLedger->akTasks[i];
        if (t.iObject == (int)uObject && t.bJoined)
        {
            t.iObject = -1;
            t.bJoined = false;
            GalacticAiSelect::Release(uObject);
            TakeOut(*pLedger, t, false);
            return true;
        }
    }
    return false;
}

void GalacticAiBuild::ReleaseForce(unsigned int uGoal, unsigned int uForce)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    bool bMembers = false;
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks; ++i)
    {
        Task& t = pLedger->akTasks[i];
        if (t.uGoal == uGoal && t.uForce == uForce && t.bJoined)
        {
            const unsigned int uObject = (unsigned int)t.iObject;
            bMembers = true;
            t.iObject = -1;
            t.bJoined = false;
            t.bListed = false;
            GalacticAiSelect::Release(uObject);
        }
    }
    if (bMembers)
    {
        Signal(uGoal, uForce, kNoUnitsRemaining, FocDatabase::kNone);
    }
}

void GalacticAiBuild::Admit(int iPlayer)
{
    Ledger* const pLedger = Of(iPlayer);
    for (unsigned int i = 0; pLedger && i < GalacticSim::Objects(); ++i)
    {
        if (!GalacticAiSelect::Admit(iPlayer, i))
        {
            continue;
        }
        const FocDatabase::Object uType = GalacticSim::HeldType(GalacticSim::ObjectAt(i));
        for (unsigned int j = 0; j < pLedger->uTasks; ++j)
        {
            Task& t = pLedger->akTasks[j];
            const Goal* const pGoal =
                t.uType == uType && (t.eState == kWaiting || t.eState == kQueued) ? GalacticAiGoals::Find(t.uGoal) : 0;
            t.bOffered = t.bOffered || (pGoal && GalacticAiData::PlanAt(pGoal->uPlan).bFreeStoreUnits);
        }
        if (GalacticAi::ActiveHooks() && GalacticAi::ActiveHooks()->pfnFreeStoreAdded)
        {
            GalacticAi::ActiveHooks()->pfnFreeStoreAdded(iPlayer, i);
        }
    }
}

bool GalacticAiBuild::InTransit(unsigned int uObject)
{
    const int iFleet = GalacticFleets::FleetOf(uObject);
    return iFleet >= 0 ? GalacticFleets::At((unsigned int)iFleet).bOnLeg
                       : GalacticSim::ObjectAt(uObject).uPlanet >= GalacticSim::Planets();
}

bool GalacticAiBuild::Safe(unsigned int uObject)
{
    const unsigned int uPlanet = GalacticSim::ObjectAt(uObject).uPlanet;
    if (InTransit(uObject) || GalacticFleets::FleetOf(uObject) < 0 || !GalacticFleets::Transport(uObject))
    {
        return true;
    }
    const int iOwner = GalacticSim::ObjectAt(uObject).iOwner;
    if (!GalacticFleets::Allied(iOwner, GalacticSim::Planet(uPlanet).iOwner) || !GalacticFleets::SurfaceOpen(uPlanet) ||
        GalacticFleets::Landed(uPlanet) >= GalacticFleets::GroundCapacity())
    {
        return false;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uPlanet == uPlanet &&
            !GalacticFleets::Allied(iOwner, kObject.iOwner))
        {
            return false;
        }
    }
    return true;
}

void GalacticAiBuild::LandIdle(int iPlayer)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (GalacticAiSelect::Pooled(iPlayer, i) && GalacticFleets::FleetOf(i) >= 0 && GalacticFleets::Transport(i) &&
            !InTransit(i) && Safe(i) &&
            !GalacticProduction::PlanetRestricts(kObject.uPlanet, GalacticSim::HeldType(kObject)))
        {
            GalacticFleets::LandUnit(iPlayer, i, kObject.uPlanet, -1);
        }
    }
}

bool GalacticAiBuild::Redeploy(int iPlayer, unsigned int uObject, unsigned int uPlanet)
{
    if (GalacticClock::Paused() || GalacticConflicts::LocalQueued() || !GalacticAiSelect::Pooled(iPlayer, uObject) ||
        InTransit(uObject))
    {
        return false;
    }
    const unsigned int uFrom = GalacticSim::ObjectAt(uObject).uPlanet;
    if (uFrom == uPlanet)
    {
        return GalacticAiReach::Usable(iPlayer, uFrom);
    }
    if (!GalacticFleets::FriendlyWay(iPlayer, uFrom, uPlanet) || !GalacticFleets::UnitCanMove(uObject))
    {
        return false;
    }
    const int iFleet = GalacticFleets::Single(iPlayer, uObject);
    return iFleet >= 0 && GalacticFleets::MoveFriendly(iPlayer, (unsigned int)iFleet, uPlanet);
}

void GalacticAiBuild::Service(int iPlayer)
{
    Ledger* const pLedger = Of(iPlayer);
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks; ++i)
    {
        ServiceTask(*pLedger, iPlayer, pLedger->akTasks[i]);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const unsigned int uReserved = GalacticAiSelect::HoldOf(i).uReserved;
        const Goal* const pGoal = uReserved != GalacticAiSelect::kNoGoal ? GalacticAiGoals::Find(uReserved) : 0;
        if (pGoal && pGoal->iPlayer == iPlayer && !GalacticAiSelect::Free(iPlayer, i))
        {
            GalacticAiSelect::Release(i);
        }
    }
}

void GalacticAiBuild::Tell(GalacticProduction::Event eEvent, const Entry& kEntry, unsigned int uObject)
{
    Ledger* const pLedger = Of(kEntry.iPlayer);
    Task* const pTask = pLedger ? FindEntry(*pLedger, kEntry.uSerial) : 0;
    if (!pTask || (eEvent != GalacticProduction::kEventComplete && eEvent != GalacticProduction::kEventCancel))
    {
        return;
    }
    pTask->uEntry = 0;
    if (Ended(*pTask))
    {
        if (!GalacticAiGoals::Find(pTask->uGoal) || GalacticAiGoals::Find(pTask->uGoal)->bFinished)
        {
            Remove(*pLedger, pTask->uGoal);
        }
        return;
    }
    pTask->bArrived = eEvent == GalacticProduction::kEventComplete;
    pTask->iObject = pTask->bArrived && uObject < GalacticSim::Objects() ? (int)uObject : -1;
    if (pTask->iObject >= 0 && GalacticAiSelect::Free(kEntry.iPlayer, uObject))
    {
        GalacticAiSelect::Assign(uObject, pTask->uGoal, pTask->uForce);
    }
}

bool GalacticAiBuild::Bill(const Entry& kEntry, float fDue, float* pfPay)
{
    Ledger* const pLedger = Of(kEntry.iPlayer);
    const Task* const pTask = pLedger ? FindEntry(*pLedger, kEntry.uSerial) : 0;
    const GalacticAiBudget::Row* const pRow =
        pTask && !Ended(*pTask) ? GalacticAiBudget::RowOf(kEntry.iPlayer, pTask->uGoal) : 0;
    *pfPay = fDue;
    if (!pRow)
    {
        return GalacticAiBudget::Spend(kEntry.iPlayer, GalacticAiSelect::kNoGoal, fDue);
    }
    const float fSpendable = std::min(pRow->fCapital + pRow->fAccumulated, pRow->fCost);
    if (JsMath::Trunc(fSpendable - fDue) < 0.0)
    {
        if (pRow->fCost < fDue)
        {
            GalacticAiBudget::Mark(kEntry.iPlayer, pTask->uGoal, fDue - pRow->fCost);
        }
        return false;
    }
    *pfPay = std::min(fDue, fSpendable);
    return GalacticAiBudget::Spend(kEntry.iPlayer, pTask->uGoal, *pfPay);
}

bool GalacticAiBuild::TaskOf(int iPlayer, unsigned int, const Entry& kEntry, GalacticAiPerception::Task* pOut)
{
    Ledger* const pLedger = Of(iPlayer);
    const Task* const pTask = pLedger ? FindEntry(*pLedger, kEntry.uSerial) : 0;
    if (!pTask)
    {
        return false;
    }
    const GalacticAiBudget::Row* const pRow = GalacticAiBudget::RowOf(iPlayer, pTask->uGoal);
    pOut->bFinished = Ended(*pTask);
    pOut->bGoal = pRow != 0;
    if (pRow)
    {
        pOut->fCostToCompletion = pRow->fCost;
        pOut->fSpendable = std::min(pRow->fCapital + pRow->fAccumulated, pRow->fCost);
        pOut->fBudgetSeconds = pRow->fRemaining;
    }
    return true;
}

void GalacticAiBuild::ServicePlanet(int iPlayer, unsigned int uPlanet)
{
    Ledger* const pLedger = Of(iPlayer);
    for (unsigned int d = 0; pLedger && d < GalacticProduction::kDomains; ++d)
    {
        unsigned int uCount = 0;
        const Entry* const pQueue = GalacticProduction::Queue(uPlanet, (Domain)d, &uCount);
        for (unsigned int n = uCount; n > 0; --n)
        {
            const Task* const pTask = pQueue[n - 1].iPlayer == iPlayer ? FindEntry(*pLedger, pQueue[n - 1].uSerial) : 0;
            if (pTask && Ended(*pTask))
            {
                GalacticProduction::Cancel(iPlayer, uPlanet, (Domain)d, n - 1, pQueue[n - 1].uType);
            }
        }
    }
    if (pLedger)
    {
        TakeTurn(*pLedger, iPlayer, uPlanet, GalacticProduction::kGround);
        TakeTurn(*pLedger, iPlayer, uPlanet, GalacticProduction::kSpace);
    }
}
