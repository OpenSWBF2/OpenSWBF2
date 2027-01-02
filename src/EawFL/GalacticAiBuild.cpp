#include "EawFL/GalacticAiBuild.h"

#include <algorithm>
#include <math.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAiRoutes.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/InvasionBlockStatus.h"
#include "EawFL/JsMath.h"

using GalacticAiBuild::Get_Production_Seconds_Left;
using GalacticAiBuild::kMaxTasks;
using GalacticAiBuild::State;
using GalacticAiBuild::Task;
using GalacticAiGoals::Goal;
using GalacticProduction::Domain;
using GalacticProduction::Entry;
using JsMath::Fround;

namespace
{
struct Force
{
    unsigned int uGoal;
    unsigned int uForce;
    unsigned int uFleet;
    unsigned int uSerial;
};

struct Ledger
{
    Task akTasks[kMaxTasks];
    unsigned int uTasks;
    Force akForces[kMaxTasks];
    unsigned int uForces;
    unsigned int uSerial;
    unsigned int uOrder;
    bool bFull;
    GalacticAiBuild::Tally kTally;
};

struct Stamp
{
    bool bStarted;
    unsigned int uFrame;
    float fQueued;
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
const float kServiceSeconds = 0.1f;

const char* const kapcEvents[GalacticAiBuild::kEvents] = {
    "Production_Failed",     "No_Units_Remaining",  "Space_Conflict_Begin", "Space_Conflict_End",
    "Ground_Conflict_Begin", "Ground_Conflict_End", "Unit_Destroyed",       "Fleet_Destoyed",
    "Original_Target_Destroyed", "Original_Target_Owner_Changed"};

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

bool Staging(const Task& t)
{
    return t.eState >= GalacticAiBuild::BUILD_STATE_WAIT_FOR_SYNC_MOVE &&
           t.eState <= GalacticAiBuild::BUILD_STATE_READY_TO_MERGE;
}

State FirstStage(const Task& t)
{
    return t.bSynchronized ? GalacticAiBuild::BUILD_STATE_WAIT_FOR_SYNC_MOVE
                           : GalacticAiBuild::BUILD_STATE_PRE_PATH_SEPERATE;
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

void TellNow(unsigned int uGoal, unsigned int uForce, GalacticAiBuild::Event eEvent, FocDatabase::Object uType)
{
    const GalacticAi::Signal kSignal = {uGoal, uForce, (unsigned int)eEvent, uType, -1, -1};
    GalacticAi::Tell(kSignal);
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

void TakeOut(const Ledger& l, Task& t)
{
    t.bListed = false;
    if (!Lists(l, t.uGoal, t.uForce, false))
    {
        TellNow(t.uGoal, t.uForce, GalacticAiBuild::kNoUnitsRemaining, FocDatabase::kNone);
    }
}

void Fail(Ledger& l, Task& t)
{
    ++l.kTally.uFailed;
    Enter(t, GalacticAiBuild::kFailed);
    t.uUntil = 0;
    TellNow(t.uGoal, t.uForce, GalacticAiBuild::kProductionFailed, t.uType);
    TakeOut(l, t);
}

unsigned int SerialOf(int iObject)
{
    return iObject >= 0 ? GalacticSim::ObjectAt((unsigned int)iObject).uSerial : 0;
}

void Attach(Task& t, int iObject)
{
    t.iObject = iObject;
    t.uObjectSerial = SerialOf(iObject);
}

bool Has(const Task& t)
{
    return t.iObject >= 0 && SerialOf(t.iObject) == t.uObjectSerial;
}

bool Lost(const Task& t, int iPlayer)
{
    return t.iObject >= 0 && (!Has(t) || !GalacticSim::ObjectAt((unsigned int)t.iObject).bAlive ||
                              GalacticSim::ObjectAt((unsigned int)t.iObject).iOwner != iPlayer);
}

void Lose(Task& t)
{
    if (Has(t) && GalacticAiSelect::HoldOf((unsigned int)t.iObject).uAssigned == t.uGoal)
    {
        GalacticAiSelect::Release((unsigned int)t.iObject);
    }
    t.iObject = -1;
}

bool Discharge(Ledger& l, unsigned int uGoal, unsigned int uForce)
{
    bool bMembers = false;
    for (unsigned int i = 0; i < l.uTasks; ++i)
    {
        Task& t = l.akTasks[i];
        if (t.uGoal == uGoal && t.uForce == uForce && t.bJoined)
        {
            if (Has(t))
            {
                GalacticAiSelect::Release((unsigned int)t.iObject);
            }
            GalacticAiGoals::Remove_Unit(t.uGoal, t.iObject, t.uObjectSerial);
            bMembers = true;
            t.iObject = -1;
            t.bJoined = false;
            t.bListed = false;
        }
    }
    return bMembers;
}

bool Sails(const Force& f)
{
    return f.uFleet < GalacticFleets::Count() && GalacticFleets::At(f.uFleet).bAlive &&
           GalacticFleets::At(f.uFleet).uSerial == f.uSerial;
}

void Join(Ledger& l, unsigned int uGoal, unsigned int uForce)
{
    Force* f = std::find_if(l.akForces, l.akForces + l.uForces,
                            [&](const Force& k) { return k.uGoal == uGoal && k.uForce == uForce; });
    if (f == l.akForces + l.uForces)
    {
        if (l.uForces == kMaxTasks)
        {
            return;
        }
        const Force kForce = {uGoal, uForce, GalacticFleets::kNoFleet, 0};
        *f = kForce;
        ++l.uForces;
    }
    int iFirst = -1;
    bool bKept = false;
    for (unsigned int i = 0; i < l.uTasks; ++i)
    {
        const Task& t = l.akTasks[i];
        const bool bHere = t.uGoal == uGoal && t.uForce == uForce && t.bJoined && Has(t);
        const int iFleet = bHere ? GalacticFleets::FleetOf((unsigned int)t.iObject) : -1;
        iFirst = iFirst < 0 ? iFleet : iFirst;
        bKept = bKept || (iFleet >= 0 && (unsigned int)iFleet == f->uFleet && Sails(*f));
    }
    if (!bKept)
    {
        f->uFleet = iFirst >= 0 ? (unsigned int)iFirst : GalacticFleets::kNoFleet;
        f->uSerial = iFirst >= 0 ? GalacticFleets::At((unsigned int)iFirst).uSerial : 0;
    }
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
            bSeen = kOther.uGoal == t.uGoal && kOther.bArrived && kOther.iChosen == kUnit.iObject &&
                    kOther.uChosenSerial == kUnit.uSerial;
        }
        if (bSeen)
        {
            continue;
        }
        const unsigned int uObject = (unsigned int)kUnit.iObject;
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
        if (!kObject.bAlive || kObject.uSerial != kUnit.uSerial || kObject.iOwner != kGoal.iPlayer)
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
        Attach(t, (int)i);
        t.iChosen = t.iObject;
        t.uChosenSerial = t.uObjectSerial;
        t.bArrived = true;
        Enter(t, t.iStage < 0 ? GalacticAiBuild::kDone : FirstStage(t));
        if (t.iStage < 0)
        {
            GalacticAiGoals::Remove_Unit(t.uGoal, t.iObject, t.uObjectSerial);
            GalacticAiSelect::Release_Single_Free_Store_Unit(i);
            t.iObject = -1;
        }
        else
        {
            GalacticAiSelect::Assign(i, t.uGoal, t.uForce);
        }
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
    const unsigned int uObject = (unsigned int)t.iObject;
    const bool bClaimed = t.iObject >= 0 && GalacticAiSelect::HoldOf(uObject).uAssigned == t.uGoal;
    Enter(t, bClaimed && t.iStage >= 0 ? FirstStage(t) : GalacticAiBuild::kDone);
    if (bClaimed && t.iStage < 0)
    {
        GalacticAiSelect::Release(uObject);
    }
    t.iObject = bClaimed && t.iStage >= 0 ? t.iObject : -1;
}

GalacticAiData::Reach ReachOf(const Task& t)
{
    const GalacticAiData::Reach ePlain =
        t.iStage >= 0 ? GalacticAiData::kReachFriendlyOnly : GalacticAiData::kReachEnemyDestination;
    return GalacticProduction::IsStealth(t.uType) ? GalacticAiData::kReachAny
           : t.bSynchronized                      ? GalacticAiData::kReachEnemyUndefended
                                                  : ePlain;
}

bool Reaches(int iPlayer, const Task& t, const Goal& kGoal, unsigned int uPlanet)
{
    const int iTo = t.iStage >= 0 ? t.iStage : kGoal.iTarget;
    if (iTo < 0)
    {
        return true;
    }
    const unsigned short* pusSites = 0;
    const unsigned int uSites = GalacticAiReach::Sites(iPlayer, (unsigned int)iTo, ReachOf(t), &pusSites);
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

float SpareSeconds(const Goal& kGoal, unsigned int uNow, float fBuild)
{
    const float fAge = Fround((double)(uNow - kGoal.uProposed) / GalacticClock::kLogicFps);
    return Fround((double)Fround((double)kGoal.kEstimate.fSeconds - fAge) - fBuild);
}

struct Turn
{
    Ledger& l;
    int iPlayer;
    unsigned int uPlanet;
    Domain eDomain;
    unsigned int uNow;
    unsigned int uMode;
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
        else if (!bSite || (!bForced && (t.uUntil <= r.uMode || r.Wait(t) < r.fQueued)))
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
    t.uUntil = r.uMode + std::max(uReserved, 1u);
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
        const float fSpare = SpareSeconds(*pGoal, r.uNow, kSite.fBuild);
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
    if (!GalacticSim::ObjectRoom() && NeedsObject(pBest->uType))
    {
        Fail(r.l, *pBest);
        return;
    }
    GalacticAiSelect::Remove_Potential_Queue_Item(r.uPlanet, r.eDomain, pBest->uType, pBest->uGoal);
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

float Get_Estimated_Queue_Time(Ledger& l, const Goal& kGoal, const Task& t, unsigned int uPlanet, float fBuild)
{
    const Domain eDomain = DomainOf(t);
    const unsigned int uNow = GalacticClock::SyncFrame();
    Turn kTurn = {l, kGoal.iPlayer, uPlanet, eDomain, uNow, GalacticClock::ModeFrame(),
                  Get_Production_Seconds_Left(uPlanet, eDomain)};
    const float fSpare = SpareSeconds(kGoal, uNow, fBuild);
    unsigned short aus[kMaxTasks];
    const unsigned int uCount = kTurn.Held(aus);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Task& kOther = l.akTasks[aus[i]];
        const Goal* const pGoal = GalacticAiGoals::Find(kOther.uGoal);
        Site kSite = {};
        kSite.fBuild = GalacticProduction::Seconds(kGoal.iPlayer, uPlanet, kOther.uType);
        if (pGoal && SpareSeconds(*pGoal, uNow, kSite.fBuild) <= fSpare)
        {
            kTurn.Add(kOther, kSite);
        }
    }
    return kTurn.fQueued;
}

void TakeTurn(Ledger& l, int iPlayer, unsigned int uPlanet, Domain eDomain)
{
    Stamp& kStamp = saaStamps[uPlanet][eDomain];
    const unsigned int uMode = GalacticClock::ModeFrame();
    if (!kStamp.bStarted)
    {
        kStamp.bStarted = true;
        kStamp.uFrame = uMode - (unsigned int)GalacticRandom::Integer(1, (int)kTurnFrames);
    }
    if (uMode - kStamp.uFrame <= kTurnFrames)
    {
        return;
    }
    kStamp.uFrame = uMode;
    Turn kTurn = {l, iPlayer, uPlanet, eDomain, GalacticClock::SyncFrame(), uMode,
                  Get_Production_Seconds_Left(uPlanet, eDomain)};
    ServiceHeld(kTurn);
    TakeIn(kTurn);
    kStamp.fQueued = kTurn.fQueued;
    Bid(kTurn);
    if (GalacticProduction::QueuedCount(uPlanet, eDomain) == 0)
    {
        StartBuild(kTurn);
    }
}

void ServiceTask(Ledger& l, int iPlayer, Task& t)
{
    if (Lost(t, iPlayer))
    {
        if (!t.bJoined)
        {
            Lose(t);
            Fail(l, t);
        }
        return;
    }
    const bool bOpen = !Ended(t) && !Staging(t) && t.eState != GalacticAiBuild::kListed;
    const Goal* const pGoal = bOpen ? GalacticAiGoals::Find(t.uGoal) : 0;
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

bool SameForce(const Task& a, const Task& b)
{
    return a.uGoal == b.uGoal && a.uForce == b.uForce;
}

bool Test_All_Tasks_Waiting(const Ledger& l, const Task& t, State eState)
{
    for (unsigned int i = 0; i < l.uTasks; ++i)
    {
        const Task& kOther = l.akTasks[i];
        if (SameForce(kOther, t) && kOther.eState != GalacticAiBuild::kListed && kOther.eState < eState)
        {
            return false;
        }
    }
    return true;
}

void Halt(Task& t)
{
    GalacticAiMoves::Drop(t.uMove);
    t.uMove = 0;
}

void FailStage(Ledger& l, Task& t)
{
    Halt(t);
    if (!t.bJoined)
    {
        Lose(t);
    }
    Fail(l, t);
}

bool Travels(const Task& t)
{
    const int iFleet = GalacticFleets::FleetOf((unsigned int)t.iObject);
    return iFleet >= 0 && GalacticFleets::At((unsigned int)iFleet).bOnLeg;
}

unsigned int PlaceOf(const Task& t)
{
    return Travels(t) ? GalacticFleets::At((unsigned int)GalacticFleets::FleetOf((unsigned int)t.iObject)).uTo
                      : GalacticSim::ObjectAt((unsigned int)t.iObject).uPlanet;
}

bool Calculate_Time_To_Stage(int iPlayer, const Task& t, float* pfSeconds)
{
    const unsigned int uFrom = PlaceOf(t);
    const float fSpeed = Fround((double)GalacticAiSelect::JumpSpeed(t.uType, iPlayer) *
                                FocDatabase::GetFloat(FocDatabase::TheConstants(), "Object_Max_Speed_Multiplier_Galactic", 1.0f));
    if (uFrom >= GalacticSim::Planets() || !JsMath::Finite(fSpeed) || fSpeed <= 0.0f)
    {
        return false;
    }
    *pfSeconds =
        Fround((double)GalacticAiRoutes::Find(iPlayer, uFrom, (unsigned int)t.iStage).fDistance / fSpeed);
    return true;
}

void Update_Max_All_Builds_Time_To_Stage(Ledger& l, int iPlayer, const Task& kFirst)
{
    const unsigned int uGoal = kFirst.uGoal;
    const unsigned int uForce = kFirst.uForce;
    const auto fnWaits = [&](const Task& t) {
        return t.uGoal == uGoal && t.uForce == uForce && t.iObject >= 0 &&
               t.eState == GalacticAiBuild::BUILD_STATE_WAIT_FOR_SYNC_MOVE;
    };
    float fLongest = 0.0f;
    for (unsigned int i = 0; i < l.uTasks; ++i)
    {
        Task& t = l.akTasks[i];
        if (!fnWaits(t))
        {
            continue;
        }
        if (Calculate_Time_To_Stage(iPlayer, t, &t.fTravel))
        {
            fLongest = std::max(fLongest, t.fTravel);
        }
        else
        {
            FailStage(l, t);
        }
    }
    for (unsigned int i = 0; i < l.uTasks; ++i)
    {
        Task& t = l.akTasks[i];
        if (fnWaits(t))
        {
            t.fRemaining = fLongest;
            Enter(t, GalacticAiBuild::BUILD_STATE_SYNC_MOVE_COUNTDOWN);
        }
    }
}

bool Lift(int iPlayer, const Task& t)
{
    const unsigned int uObject = (unsigned int)t.iObject;
    return (GalacticFleets::FleetOf(uObject) >= 0 || !GalacticFleets::Is_Planet_Under_Blockade(PlaceOf(t))) &&
           GalacticFleets::Single(iPlayer, uObject) >= 0;
}

bool Do_Pre_Path_Seperate(Ledger& l, int iPlayer, Task& t)
{
    const bool bLanded = GalacticFleets::FleetOf((unsigned int)t.iObject) < 0;
    if (Travels(t))
    {
        return false;
    }
    if (!(bLanded && PlaceOf(t) == (unsigned int)t.iStage) && !Lift(iPlayer, t))
    {
        FailStage(l, t);
        return false;
    }
    if (!t.bJoined)
    {
        t.bJoined = true;
        Join(l, t.uGoal, t.uForce);
    }
    Enter(t, GalacticAiBuild::BUILD_STATE_PATHING_DEST);
    return true;
}

void Settle(int iPlayer, const Task& t)
{
    const unsigned int uObject = (unsigned int)t.iObject;
    const unsigned int uStage = (unsigned int)t.iStage;
    const int iFleet = GalacticFleets::FleetOf(uObject);
    if (iFleet >= 0 && GalacticFleets::Transport(uObject) &&
        GalacticFleets::Allied(iPlayer, GalacticSim::Planet(uStage).iOwner) && GalacticFleets::SurfaceOpen(uStage) &&
        GalacticFleets::Landed(uStage) < GalacticFleets::GroundCapacity() &&
        GalacticFleets::LandObject((unsigned int)iFleet, uObject, uStage))
    {
        GalacticFleets::Sweep();
    }
}

bool Path_To_Dest(Ledger& l, int iPlayer, Task& t)
{
    const bool bLanded = GalacticFleets::FleetOf((unsigned int)t.iObject) < 0;
    if (!t.uMove)
    {
        if (Travels(t))
        {
            return false;
        }
        if (bLanded || PlaceOf(t) == (unsigned int)t.iStage)
        {
            Enter(t, PlaceOf(t) == (unsigned int)t.iStage ? GalacticAiBuild::BUILD_STATE_WAIT_FOR_ALL
                                                          : GalacticAiBuild::BUILD_STATE_PRE_PATH_SEPERATE);
            return true;
        }
        t.uMove = GalacticAiMoves::Order(iPlayer, (unsigned int)GalacticFleets::FleetOf((unsigned int)t.iObject),
                                         (unsigned int)t.iStage, ReachOf(t), t.uGoal, t.uForce, t.uSerial);
    }
    const GalacticAiMoves::Block* const pBlock = GalacticAiMoves::Find(t.uMove);
    if (pBlock && !pBlock->bFinished)
    {
        return false;
    }
    Halt(t);
    if (Travels(t) || PlaceOf(t) != (unsigned int)t.iStage)
    {
        t.bSynchronized ? Enter(t, GalacticAiBuild::kDone) : FailStage(l, t);
        return false;
    }
    Settle(iPlayer, t);
    Enter(t, GalacticAiBuild::BUILD_STATE_WAIT_FOR_ALL);
    return true;
}

bool States(Ledger& l, int iPlayer, Task& t)
{
    if (t.iObject < 0)
    {
        Halt(t);
        Enter(t, GalacticAiBuild::kDone);
        return false;
    }
    if (t.eState == GalacticAiBuild::BUILD_STATE_SYNC_MOVE_COUNTDOWN)
    {
        if (t.uEntered != GalacticClock::SyncFrame())
        {
            t.fRemaining = Fround((double)t.fRemaining - kServiceSeconds);
            t.eState = t.fTravel >= t.fRemaining ? GalacticAiBuild::BUILD_STATE_PRE_PATH_SEPERATE : t.eState;
        }
        return t.eState == GalacticAiBuild::BUILD_STATE_PRE_PATH_SEPERATE;
    }
    if (t.eState == GalacticAiBuild::BUILD_STATE_PRE_PATH_SEPERATE)
    {
        return Do_Pre_Path_Seperate(l, iPlayer, t);
    }
    if (t.eState == GalacticAiBuild::BUILD_STATE_PATHING_DEST)
    {
        return Path_To_Dest(l, iPlayer, t);
    }
    if (!Test_All_Tasks_Waiting(l, t, t.eState))
    {
        return false;
    }
    if (t.eState == GalacticAiBuild::BUILD_STATE_WAIT_FOR_SYNC_MOVE)
    {
        Update_Max_All_Builds_Time_To_Stage(l, iPlayer, t);
        return false;
    }
    if (t.eState == GalacticAiBuild::BUILD_STATE_READY_TO_MERGE)
    {
        GalacticAiBuild::Form_Units(t.uGoal, t.uForce);
        Enter(t, GalacticAiBuild::kDone);
        return false;
    }
    if (GalacticFleets::FleetOf((unsigned int)t.iObject) < 0 && !Lift(iPlayer, t))
    {
        FailStage(l, t);
        return false;
    }
    Enter(t, GalacticAiBuild::BUILD_STATE_READY_TO_MERGE);
    return true;
}

void Remove(Ledger& l, unsigned int uGoal)
{
    Task* const pEnd = std::remove_if(l.akTasks, l.akTasks + l.uTasks,
                                      [&](const Task& t) { return t.uGoal == uGoal && !t.uEntry; });
    l.uTasks = (unsigned int)(pEnd - l.akTasks);
    Force* const pLast =
        std::remove_if(l.akForces, l.akForces + l.uForces, [&](const Force& f) { return f.uGoal == uGoal; });
    l.uForces = (unsigned int)(pLast - l.akForces);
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

const char* GalacticAiBuild::EventName(unsigned int uEvent)
{
    return uEvent < kEvents ? kapcEvents[uEvent] : "";
}

void GalacticAiBuild::Losses()
{
    for (unsigned int p = 0; spLedgers && p < GalacticSim::Players(); ++p)
    {
        Ledger& l = spLedgers[p];
        for (unsigned int i = 0; i < l.uTasks; ++i)
        {
            Task& t = l.akTasks[i];
            if (!t.bJoined || !Lost(t, (int)p))
            {
                continue;
            }
            Lose(t);
            t.bJoined = false;
            t.bListed = false;
            TellNow(t.uGoal, t.uForce, kUnitDestroyed, t.uType);
            if (!Lists(l, t.uGoal, t.uForce, true))
            {
                TellNow(t.uGoal, t.uForce, kNoUnitsRemaining, FocDatabase::kNone);
            }
        }
        for (unsigned int i = 0; i < l.uForces; ++i)
        {
            const Force& f = l.akForces[i];
            if (f.uFleet != GalacticFleets::kNoFleet && !Sails(f))
            {
                TellNow(f.uGoal, f.uForce, kFleetDestroyed, FocDatabase::kNone);
                Join(l, f.uGoal, f.uForce);
            }
        }
    }
}

void GalacticAiBuild::Retreated(unsigned int uFleet)
{
    for (unsigned int p = 0; spLedgers && p < GalacticSim::Players(); ++p)
    {
        for (unsigned int i = 0; i < spLedgers[p].uForces; ++i)
        {
            const Force& f = spLedgers[p].akForces[i];
            if (f.uFleet == uFleet && Sails(f) && Discharge(spLedgers[p], f.uGoal, f.uForce))
            {
                TellNow(f.uGoal, f.uForce, kNoUnitsRemaining, FocDatabase::kNone);
            }
        }
        for (unsigned int i = 0; i < spLedgers[p].uTasks; ++i)
        {
            Task& t = spLedgers[p].akTasks[i];
            if (Staging(t) && !t.bJoined && t.iChosen < 0 && Has(t) &&
                GalacticFleets::FleetOf((unsigned int)t.iObject) == (int)uFleet)
            {
                FailStage(spLedgers[p], t);
            }
        }
    }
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
        t.uChosenSerial = kUnit.uSerial;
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
            if (Has(t) && !Ended(t))
            {
                GalacticAiSelect::Release((unsigned int)t.iObject);
            }
            t.bListed = false;
            t.iObject = -1;
            t.eState = Ended(t) ? t.eState : kDone;
        }
    }
    Remove(*pLedger, kGoal.uSerial);
    GalacticAiMoves::Close(kGoal.uSerial);
    InvasionBlockStatus::Close(kGoal.uSerial);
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

float GalacticAiBuild::Get_Production_Seconds_Left(unsigned int uPlanet, Domain eDomain)
{
    unsigned int uCount = 0;
    const Entry* const pQueue = GalacticProduction::Queue(uPlanet, eDomain, &uCount);
    float fSeconds = 0.0f;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        fSeconds = Fround((double)fSeconds + pQueue[i].fLast);
    }
    return fSeconds;
}

float GalacticAiBuild::Queue_Time(unsigned int uPlanet, Domain eDomain)
{
    return saaStamps[uPlanet][eDomain].fQueued;
}

float GalacticAiBuild::Estimate_Remaining_Build_Time(const Goal& kGoal)
{
    Ledger* const pLedger = Of(kGoal.iPlayer);
    float fPlaced = 0.0f;
    float fUnplaced = 0.0f;
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks; ++i)
    {
        const Task& t = pLedger->akTasks[i];
        if (t.uGoal != kGoal.uSerial || (t.eState != kLooking && t.eState != kWaiting && t.eState != kQueued))
        {
            continue;
        }
        const int iForced = ForcedPlanet(t, kGoal);
        const int iPlanet = iForced >= 0 ? iForced : t.iPlanet;
        if (iPlanet < 0)
        {
            fUnplaced = std::max(fUnplaced, GalacticProduction::PlainSeconds(t.uType));
            continue;
        }
        const float fBuild = GalacticProduction::Seconds(kGoal.iPlayer, (unsigned int)iPlanet, t.uType);
        const float fQueue = Get_Estimated_Queue_Time(*pLedger, kGoal, t, (unsigned int)iPlanet, fBuild);
        fPlaced = std::max(fPlaced, Fround((double)fQueue + fBuild));
    }
    return Fround((double)fUnplaced + fPlaced);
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
        const int iFleet = iObject >= 0 ? GalacticFleets::FleetOf((unsigned int)iObject) : -1;
        if (iFleet >= 0)
        {
            GalacticFleets::Set_Presence_Cancels_Starbase_Production((unsigned int)iFleet, false);
        }
        Enter(t, kDone);
        if (iObject >= 0 && GalacticAiSelect::Free(iPlayer, (unsigned int)iObject))
        {
            Attach(t, iObject);
            t.bArrived = true;
            t.bJoined = true;
            GalacticAiSelect::Assign((unsigned int)iObject, uGoal, uForce);
        }
    }
    if (bPlaced)
    {
        GalacticFleets::Relink(uPlanet, iPlayer);
        Join(*pLedger, uGoal, uForce);
    }
    return bPlaced;
}

unsigned int GalacticAiBuild::Members(unsigned int uGoal, unsigned int uForce, unsigned int* puOut, unsigned int uMax,
                                      bool bJoined)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    const Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    unsigned int uCount = 0;
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks && uCount < uMax; ++i)
    {
        const Task& t = pLedger->akTasks[i];
        if (t.uGoal == uGoal && t.uForce == uForce && t.bJoined == bJoined && Has(t) &&
            GalacticSim::ObjectAt((unsigned int)t.iObject).bAlive)
        {
            puOut[uCount++] = (unsigned int)t.iObject;
        }
    }
    return uCount;
}

int GalacticAiBuild::FleetOf(unsigned int uGoal, unsigned int uForce)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    if (!pLedger)
    {
        return -1;
    }
    Join(*pLedger, uGoal, uForce);
    for (unsigned int i = 0; i < pLedger->uForces; ++i)
    {
        const Force& f = pLedger->akForces[i];
        if (f.uGoal == uGoal && f.uForce == uForce && f.uFleet != GalacticFleets::kNoFleet)
        {
            return (int)f.uFleet;
        }
    }
    return -1;
}

int GalacticAiBuild::Form_Units(unsigned int uGoal, unsigned int uForce)
{
    const int iFleet = FleetOf(uGoal, uForce);
    if (iFleet < 0)
    {
        return -1;
    }
    const GalacticFleets::Fleet& kInto = GalacticFleets::At((unsigned int)iFleet);
    const Ledger& l = *Of(kInto.iOwner);
    for (unsigned int i = 0; i < l.uTasks && !kInto.bOnLeg && !GalacticConflicts::Queued(kInto.uPlanet); ++i)
    {
        const Task& t = l.akTasks[i];
        const bool bMember = t.uGoal == uGoal && t.uForce == uForce && t.bJoined && Has(t);
        const int iFrom = bMember ? GalacticFleets::FleetOf((unsigned int)t.iObject) : -1;
        if (iFrom >= 0 && iFrom != iFleet && !GalacticFleets::At((unsigned int)iFrom).bOnLeg &&
            GalacticFleets::At((unsigned int)iFrom).uPlanet == kInto.uPlanet)
        {
            GalacticFleets::Merge((unsigned int)iFleet, (unsigned int)iFrom);
        }
    }
    GalacticFleets::Sweep();
    return iFleet;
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
        if (!Ended(t))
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
        if (t.iObject == (int)uObject && Has(t) && t.bJoined)
        {
            GalacticAiGoals::Remove_Unit(t.uGoal, t.iObject, t.uObjectSerial);
            t.iObject = -1;
            t.bJoined = false;
            GalacticAiSelect::Release(uObject);
            TakeOut(*pLedger, t);
            GalacticAi::Deliver();
            return true;
        }
    }
    return false;
}

void GalacticAiBuild::ReleaseForce(unsigned int uGoal, unsigned int uForce)
{
    const Goal* const pGoal = GalacticAiGoals::Find(uGoal);
    Ledger* const pLedger = pGoal ? Of(pGoal->iPlayer) : 0;
    if (pLedger && Discharge(*pLedger, uGoal, uForce))
    {
        TellNow(uGoal, uForce, kNoUnitsRemaining, FocDatabase::kNone);
        GalacticAi::Deliver();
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
    return iFleet >= 0 ? GalacticFleets::At((unsigned int)iFleet).bOnLeg || GalacticAiMoves::Tracks((unsigned int)iFleet)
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
    for (unsigned int i = 0; GalacticAiData::Is_AI_Player(iPlayer) && i < GalacticSim::Objects(); ++i)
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
        uPlanet >= GalacticSim::Planets() || InTransit(uObject))
    {
        return false;
    }
    const unsigned int uFrom = GalacticSim::ObjectAt(uObject).uPlanet;
    if (uFrom == uPlanet)
    {
        return GalacticAiReach::Usable(iPlayer, uFrom);
    }
    if (!GalacticAiReach::Usable(iPlayer, uFrom) || !GalacticFleets::UnitCanMove(uObject) ||
        (GalacticFleets::FleetOf(uObject) < 0 && GalacticFleets::Is_Planet_Under_Blockade(uFrom)))
    {
        return false;
    }
    const int iFleet = GalacticFleets::Single(iPlayer, uObject);
    return iFleet >= 0 && GalacticAiMoves::OrderIdle(iPlayer, (unsigned int)iFleet, uPlanet) != 0;
}

void GalacticAiBuild::Service(int iPlayer)
{
    Ledger* const pLedger = Of(iPlayer);
    for (unsigned int i = 0; pLedger && i < pLedger->uTasks; ++i)
    {
        Task& t = pLedger->akTasks[i];
        ServiceTask(*pLedger, iPlayer, t);
        while (Staging(t) && !Lost(t, iPlayer) && !GalacticConflicts::AnyOpen() && States(*pLedger, iPlayer, t))
        {
        }
    }
    GalacticAi::Deliver();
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
    Attach(*pTask, pTask->bArrived && uObject < GalacticSim::Objects() ? (int)uObject : -1);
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
