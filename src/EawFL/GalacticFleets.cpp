#include "EawFL/GalacticFleets.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticDestruction.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using GalacticFleets::Fleet;
using JsMath::Finite;
using GalacticFleets::kNoFleet;

struct Candidate
{
    unsigned int uObject;
    double dKey;
    unsigned int uOrder;
};

struct State
{
    unsigned int uFleets;
    unsigned int uAlive;
    unsigned int uPeak;
    unsigned int uOrbitSeq;
    unsigned int uNextSerial;
    Fleet akFleets[GalacticFleets::kMaxFleets];
    unsigned int auLive[GalacticFleets::kMaxFleets];
    float afOffset[FocCampaign::kMaxPlanets];
    float afHalf[FocCampaign::kMaxPlanets];
    Candidate akCandidates[GalacticSim::kMaxObjects];
    unsigned int auCarrier[GalacticSim::kMaxObjects];
    int aiRoom[GalacticSim::kMaxObjects];
    bool abLeft[GalacticSim::kMaxObjects];
    unsigned int auOrder[GalacticFleets::kMaxFleets];
    GalacticFleets::Arrival akArrivals[GalacticFleets::kMaxArrivals];
    unsigned int uArrivals;
    unsigned int auOrbit[GalacticFleets::kMaxFleets];
    unsigned int auOrbitHash[FocCampaign::kMaxPlanets];
    unsigned int uOrbitSerial;
    bool bOrbitsNoted;
    GalacticFleets::Bribe akBribes[GalacticFleets::kMaxBribes];
    unsigned int uBribes;
    unsigned int uOldestBribe;
};

State* spState;

bool Live(unsigned int uFleet)
{
    return spState && uFleet < spState->uFleets && spState->akFleets[uFleet].bAlive;
}

void Unlink(Fleet& kFleet, GalacticSim::SimObject& kObject)
{
    if (kObject.uPrevMember != kNoFleet)
    {
        GalacticSim::EditObject(kObject.uPrevMember).uNextMember = kObject.uNextMember;
    }
    else
    {
        kFleet.uHead = kObject.uNextMember;
    }
    if (kObject.uNextMember != kNoFleet)
    {
        GalacticSim::EditObject(kObject.uNextMember).uPrevMember = kObject.uPrevMember;
    }
    else
    {
        kFleet.uTail = kObject.uPrevMember;
    }
    kObject.uFleet = kNoFleet;
    kObject.uPrevMember = kNoFleet;
    kObject.uNextMember = kNoFleet;
    --kFleet.uMembers;
}

void Append(Fleet& kFleet, unsigned int uObject)
{
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    kObject.uFleet = (unsigned int)(&kFleet - spState->akFleets);
    kObject.uPrevMember = kFleet.uTail;
    kObject.uNextMember = kNoFleet;
    if (kFleet.uTail != kNoFleet)
    {
        GalacticSim::EditObject(kFleet.uTail).uNextMember = uObject;
    }
    else
    {
        kFleet.uHead = uObject;
    }
    kFleet.uTail = uObject;
    ++kFleet.uMembers;
}

void Kill(unsigned int uFleet)
{
    spState->akFleets[uFleet].bAlive = false;
    unsigned int k = 0;
    while (k < spState->uAlive && spState->auLive[k] != uFleet)
    {
        ++k;
    }
    if (k < spState->uAlive)
    {
        memmove(spState->auLive + k, spState->auLive + k + 1, (spState->uAlive - k - 1) * sizeof(spState->auLive[0]));
        --spState->uAlive;
    }
}

FocDatabase::Object TypeNamed(const char* pcName)
{
    return FocDatabase::Find(FocDatabase::GameObjects, pcName);
}

bool IsSquadron(FocDatabase::Object uType)
{
    return GalacticTypes::SameName(FocDatabase::Element(uType), "Squadron");
}

bool IsTransport(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType;
}

FocDatabase::Object FirstFighter(FocDatabase::Object uSquadron)
{
    FocDatabase::Object uFighter = FocDatabase::kNone;
    GalacticTypes::ForEachListItem(uSquadron, "Squadron_Units", [&](const char* pcName) {
        uFighter = TypeNamed(pcName);
        return false;
    });
    return uFighter;
}

double HyperspaceSpeedOf(FocDatabase::Object uType)
{
    if (!FocDatabase::Has(uType, "Hyperspace_Speed"))
    {
        return 1.0;
    }
    const double d = FocDatabase::GetFloat(uType, "Hyperspace_Speed", -1.0f);
    return Finite(d) && d >= 0.0 ? d : 0.0;
}

double DataFactor(FocDatabase::Object uObject, const char* pcTag, float fDefault)
{
    const double d = uObject != FocDatabase::kNone ? FocDatabase::GetFloat(uObject, pcTag, fDefault) : fDefault;
    return Finite(d) && d >= 0.0 ? d : 0.0;
}

void Take(FocDatabase::Object uType, double& dLo)
{
    if (uType != FocDatabase::kNone && FocDatabase::GetBool(uType, "Hyperspace", false))
    {
        dLo = std::min(dLo, HyperspaceSpeedOf(uType));
    }
}

FocDatabase::Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players() ? GalacticSim::Player((unsigned int)iPlayer).uFaction
                                                                          : FocDatabase::kNone;
}

void TakeMember(const GalacticSim::SimObject& kObject, double& dLo)
{
    if (IsSquadron(kObject.uType))
    {
        GalacticTypes::ForEachListItem(kObject.uType, "Squadron_Units", [&](const char* pcName) {
            Take(TypeNamed(pcName), dLo);
            return true;
        });
    }
    else
    {
        Take(kObject.uType, dLo);
    }
}

float SpeedFrom(double dLo, int iOwner)
{
    const double d = (dLo == HUGE_VAL ? 0.0 : dLo) *
                     DataFactor(FactionOf(iOwner), "Hyperspace_Speed_Factor", 0.07f) *
                     DataFactor(FocDatabase::TheConstants(), "Object_Max_Speed_Multiplier_Galactic", 1.0f);
    return Finite(d) && d > 0.0 && d <= FLT_MAX ? (float)d : 0.0f;
}

float Speed(const Fleet& kFleet)
{
    double dLo = HUGE_VAL;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.uHold == kNoFleet && !spState->abLeft[u])
        {
            TakeMember(kObject, dLo);
        }
    }
    return SpeedFrom(dLo, kFleet.iOwner);
}

bool LegEnds(unsigned int uA, unsigned int uB, float* afStart, float* afEnd, float* afDir)
{
    if (uA >= GalacticSim::Planets() || uB >= GalacticSim::Planets())
    {
        return false;
    }
    const float* const pfA = GalacticSim::Start().akPlanets[uA].afPos;
    const float* const pfB = GalacticSim::Start().akPlanets[uB].afPos;
    const float afD[3] = {pfB[0] - pfA[0], pfB[1] - pfA[1], pfB[2] - pfA[2]};
    const float fLen = sqrtf(afD[0] * afD[0] + afD[1] * afD[1] + afD[2] * afD[2]);
    bool bFinite = fLen > 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        afDir[i] = afD[i] / fLen;
        afStart[i] = pfA[i] + afDir[i] * spState->afOffset[uA];
        afEnd[i] = pfB[i] - afDir[i] * spState->afOffset[uB];
        bFinite = bFinite && Finite(afDir[i]) && Finite(afStart[i]) && Finite(afEnd[i]);
    }
    return bFinite;
}

bool PlanLeg(const Fleet& kFleet, unsigned int uA, unsigned int uB, float* afStart, float* afEnd, float* afDir,
             float* pfSpeed)
{
    const double dSpeed = (double)Speed(kFleet) * GalacticFleets::LegFactor(uA, uB, kFleet.iOwner);
    *pfSpeed = Finite(dSpeed) && dSpeed > 0.0 && dSpeed <= FLT_MAX ? (float)dSpeed : 0.0f;
    return LegEnds(uA, uB, afStart, afEnd, afDir) && *pfSpeed > 0.0f;
}

void SetMembersPlanet(const Fleet& kFleet, unsigned int uPlanet)
{
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        GalacticSim::SimObject& kObject = GalacticSim::EditObject(u);
        kObject.bWithdrawn = kObject.bWithdrawn && kObject.uPlanet == uPlanet;
        kObject.uPlanet = uPlanet;
    }
}

void ClearMarks(const Fleet& kFleet)
{
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        GalacticSim::EditObject(u).uHold = kNoFleet;
        spState->abLeft[u] = false;
    }
}

bool SlowFirst(const Candidate& kA, const Candidate& kB)
{
    return kA.dKey != kB.dKey ? kA.dKey > kB.dKey : kA.uOrder > kB.uOrder;
}

bool FastFirst(const Candidate& kA, const Candidate& kB)
{
    return kA.dKey != kB.dKey ? kA.dKey < kB.dKey : kA.uOrder < kB.uOrder;
}

unsigned int PackPlan(const Fleet& kFleet)
{
    unsigned int uCarriers = 0;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (IsSquadron(kObject.uType))
        {
            continue;
        }
        const double d = FocDatabase::GetFloat(kObject.uType, "Squadron_Capacity", 0.0f);
        if (Finite(d) && d >= 1.0)
        {
            spState->auCarrier[uCarriers] = u;
            spState->aiRoom[uCarriers++] = d > 2147483647.0 ? 2147483647 : (int)d;
        }
    }
    if (uCarriers == 0)
    {
        return 0;
    }
    Candidate* const akCandidates = spState->akCandidates;
    unsigned int uSlow = 0;
    unsigned int uFast = GalacticSim::kMaxObjects;
    unsigned int uOrder = 0;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (!IsSquadron(kObject.uType))
        {
            continue;
        }
        const FocDatabase::Object uFighter = FirstFighter(kObject.uType);
        const bool bHyperspace = uFighter != FocDatabase::kNone && FocDatabase::GetBool(uFighter, "Hyperspace", false);
        Candidate& kCandidate = bHyperspace ? akCandidates[--uFast] : akCandidates[uSlow++];
        kCandidate.uObject = u;
        kCandidate.uOrder = uOrder++;
        kCandidate.dKey = bHyperspace ? HyperspaceSpeedOf(kObject.uType)
                                      : FocDatabase::GetFloat(kObject.uType, "Build_Cost_Credits", 0.0f);
    }
    std::sort(akCandidates, akCandidates + uSlow, SlowFirst);
    std::sort(akCandidates + uFast, akCandidates + GalacticSim::kMaxObjects, FastFirst);
    unsigned int uCarrier = 0;
    unsigned int uPacked = 0;
    for (unsigned int i = 0; i < uSlow + (GalacticSim::kMaxObjects - uFast); ++i)
    {
        const bool bSlow = i < uSlow;
        const Candidate& kCandidate = bSlow ? akCandidates[i] : akCandidates[uFast + (i - uSlow)];
        while (uCarrier < uCarriers && spState->aiRoom[uCarrier] == 0)
        {
            ++uCarrier;
        }
        if (uCarrier < uCarriers)
        {
            --spState->aiRoom[uCarrier];
            GalacticSim::EditObject(kCandidate.uObject).uHold = spState->auCarrier[uCarrier];
            ++uPacked;
        }
        else if (bSlow)
        {
            spState->abLeft[kCandidate.uObject] = true;
        }
    }
    return uPacked;
}

int LeaveBehind(unsigned int uFleet)
{
    Fleet& kFleet = spState->akFleets[uFleet];
    unsigned int uLeft = 0;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        uLeft += spState->abLeft[u] ? 1 : 0;
    }
    if (uLeft == 0)
    {
        return -1;
    }
    const int iLeft = GalacticFleets::Create(kFleet.iOwner, kFleet.uPlanet, kFleet.uSlot);
    if (iLeft < 0)
    {
        return -2;
    }
    unsigned int u = kFleet.uHead;
    while (u != kNoFleet)
    {
        const unsigned int uNext = GalacticSim::ObjectAt(u).uNextMember;
        if (spState->abLeft[u])
        {
            spState->abLeft[u] = false;
            Unlink(kFleet, GalacticSim::EditObject(u));
            Append(spState->akFleets[iLeft], u);
        }
        u = uNext;
    }
    return iLeft;
}

void ComputeOffsets()
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const unsigned int uPlanets = std::min(GalacticSim::Planets(), FocCampaign::kMaxPlanets);
    for (unsigned int i = 0; i < uPlanets; ++i)
    {
        const FocDatabase::Object uType = kStart.akPlanets[i].uType;
        float fHalf = 1.0f;
        bool bKnown = false;
        for (unsigned int j = 0; j < i && !bKnown; ++j)
        {
            if (kStart.akPlanets[j].uType == uType)
            {
                fHalf = spState->afHalf[j];
                bKnown = true;
            }
        }
        if (!bKnown)
        {
            const char* const pcModel = FocDatabase::Get(uType, "Galactic_Model_Name");
            char acKey[260];
            FocAlo::Model kModel;
            memset(&kModel, 0, sizeof(kModel));
            if (pcModel && FocAlo::Resolve(pcModel, acKey, sizeof(acKey)) && FocAlo::Load(acKey, &kModel))
            {
                if (!FocAlo::CollisionHalfZ(kModel, &fHalf))
                {
                    fHalf = 1.0f;
                    EawLog("galactic leg offset: no collision mesh in %s for %s, using the default box", pcModel,
                           FocDatabase::Name(uType));
                }
                FocAlo::Free(&kModel);
            }
            else
            {
                EawLog("galactic leg offset: no model %s for %s, using the default box", pcModel ? pcModel : "(none)",
                       FocDatabase::Name(uType));
            }
        }
        spState->afHalf[i] = fHalf;
        spState->afOffset[i] = fHalf * FocDatabase::GetFloat(uType, "Scale_Factor", 1.0f);
        if (GalacticSim::Verbose())
        {
            EawLog("galactic leg offset %s %.9g", GalacticSim::PlanetName(i), spState->afOffset[i]);
        }
    }
}

void BeginLeg(Fleet& kFleet, unsigned int uA, unsigned int uB, const float* afStart, const float* afEnd,
              const float* afDir, float fSpeed)
{
    memcpy(kFleet.afPos, afStart, sizeof(kFleet.afPos));
    memcpy(kFleet.afDest, afEnd, sizeof(kFleet.afDest));
    memcpy(kFleet.afDesiredFacing, afDir, sizeof(kFleet.afDesiredFacing));
    kFleet.fSpeed = fSpeed;
    const float afLeg[3] = {afEnd[0] - afStart[0], afEnd[1] - afStart[1], afEnd[2] - afStart[2]};
    const float fLen = sqrtf(afLeg[0] * afLeg[0] + afLeg[1] * afLeg[1] + afLeg[2] * afLeg[2]);
    const float fFrames = floorf(fLen / kFleet.fSpeed - 2.0f) + 1.0f;
    const bool bTurn = afDir[0] != kFleet.afFacing[0] || afDir[1] != kFleet.afFacing[1] || afDir[2] != kFleet.afFacing[2];
    const unsigned int uFrames = !(fFrames > 1.0f) ? 1u : fFrames >= 4294967040.0f ? 0xFFFFFF00u : (unsigned int)fFrames;
    kFleet.uLegCheck = uFrames + (bTurn ? 1u : 0u);
    kFleet.uLegSteps = 0;
    kFleet.bOnLeg = true;
    kFleet.uFrom = uA;
    kFleet.uTo = uB;
    kFleet.uLegFrame = GalacticClock::SyncFrame();
    kFleet.uPlanet = GalacticFleets::kNoPlanet;
    SetMembersPlanet(kFleet, GalacticFleets::kNoPlanet);
}

bool Refuse(unsigned int uFleet, const char* pcWhy)
{
    EawLog("galactic move refused fleet %u: %s", uFleet, pcWhy);
    return false;
}

void NotifyApproach(unsigned int uFleet, unsigned int uTo)
{
    const int iLocal = GalacticSim::Planet(uTo).iControlPlayer;
    if (iLocal < 0 || !GalacticSim::Player((unsigned int)iLocal).bHuman)
    {
        return;
    }
    const int iOwner = spState->akFleets[uFleet].iOwner;
    if (!GalacticFleets::Enemies(iOwner, iLocal) || GalacticFleets::SkipsSpaceCombat(uFleet))
    {
        return;
    }
    bool bOwnOrbit = false;
    for (unsigned int i = 0; i < spState->uFleets && !bOwnOrbit; ++i)
    {
        const GalacticFleets::Fleet& kOther = spState->akFleets[i];
        bOwnOrbit = kOther.bAlive && kOther.iOwner == iLocal && kOther.uPlanet == uTo && !kOther.bOnLeg;
    }
    if (bOwnOrbit)
    {
        GalacticSim::Notice kNotice = {};
        kNotice.uKind = GalacticSim::kNoticeApproach;
        kNotice.uPlanet = uTo;
        kNotice.iPlayer = iLocal;
        GalacticSim::Notify(kNotice);
    }
}

bool CanWithoutAbility(FocDatabase::Object uType)
{
    return uType != FocDatabase::kNone && FocDatabase::GetBool(uType, "Can_Hyperspace_Without_Activating_Ability", true);
}

bool CarriedCanWithoutAbility(FocDatabase::Object uCarried)
{
    if (FocDatabase::CountValues(uCarried, "Company_Units") == 0)
    {
        return CanWithoutAbility(uCarried);
    }
    bool bCan = false;
    GalacticTypes::ForEachListItem(uCarried, "Company_Units", [&](const char* pcName) {
        bCan = CanWithoutAbility(FocDatabase::Find(FocDatabase::GameObjects, pcName));
        return !bCan;
    });
    return bCan;
}

bool MemberCanWithoutAbility(const GalacticSim::SimObject& kObject)
{
    if (IsTransport(kObject))
    {
        return CarriedCanWithoutAbility(kObject.uCarries);
    }
    if (!IsSquadron(kObject.uType))
    {
        return CanWithoutAbility(kObject.uType);
    }
    bool bCan = false;
    GalacticTypes::ForEachListItem(kObject.uType, "Squadron_Units", [&](const char* pcName) {
        bCan = CanWithoutAbility(TypeNamed(pcName));
        return !bCan;
    });
    return bCan;
}

unsigned int ArrivalSlot(const Fleet& kFleet, unsigned int uPlanet)
{
    const unsigned int auTry[4] = {kFleet.iDepartSlot >= 0 ? (unsigned int)kFleet.iDepartSlot : 0u, 1u, 2u, 0u};
    for (unsigned int i = 0; i < 4; ++i)
    {
        if (auTry[i] < GalacticFleets::kSlots && !GalacticFleets::SlotTaken(kFleet.iOwner, uPlanet, auTry[i]))
        {
            return auTry[i];
        }
    }
    return 0;
}

void Stop(unsigned int uFleet, unsigned int uPlanet, unsigned int uSlot, bool bTell = true)
{
    Fleet& kFleet = spState->akFleets[uFleet];
    kFleet.uPath = 0;
    kFleet.uHop = 0;
    kFleet.iDest = -1;
    kFleet.iDestinationSlot = -1;
    kFleet.iRaid = -1;
    kFleet.bShouldAiFleetPayBribe = false;
    kFleet.iPendingAbility = -1;
    kFleet.iPendingSpot = -1;
    GalacticFleets::LinkOrbit(uFleet, uPlanet, uSlot, bTell);
    SetMembersPlanet(kFleet, uPlanet);
    ClearMarks(kFleet);
    EawLog("galactic event movement_finished fleet %u", uFleet);
    GalacticAiMoves::Arrived(uFleet);
}

int SpaceOwner(unsigned int uPlanet);

float LeafBribe(FocDatabase::Object uType, bool bCheap)
{
    const double d =
        uType != FocDatabase::kNone ? FocDatabase::GetFloat(uType, bCheap ? "Cheap_Bribe_Cost" : "Expensive_Bribe_Cost", 0.0f)
                                    : 0.0;
    return Finite(d) ? (float)d : 0.0f;
}

float MemberBribe(const GalacticSim::SimObject& kObject, bool bCheap)
{
    float fCost = 0.0f;
    if (IsSquadron(kObject.uType))
    {
        GalacticTypes::ForEachListItem(kObject.uType, "Squadron_Units", [&](const char* pcName) {
            fCost = JsMath::Fround(fCost + LeafBribe(TypeNamed(pcName), bCheap));
            return true;
        });
        return fCost;
    }
    fCost = LeafBribe(kObject.uType, bCheap);
    if (IsTransport(kObject))
    {
        fCost = JsMath::Fround(fCost + LeafBribe(kObject.uCarries, bCheap));
    }
    return fCost;
}

float Calculate_Bribe_Cost(const Fleet& kFleet, unsigned int uPlanet)
{
    if (SpaceOwner(uPlanet) == kFleet.iOwner)
    {
        return 0.0f;
    }
    const FocDatabase::Object uFaction = FactionOf(GalacticSim::Planet(uPlanet).iOwner);
    const bool bCheap = uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Easily_Bribed", false);
    float fCost = 0.0f;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        if (!spState->abLeft[u])
        {
            fCost = JsMath::Fround(fCost + MemberBribe(GalacticSim::ObjectAt(u), bCheap));
        }
    }
    if (fCost > 0.0f && GalacticAiData::Is_AI_Player(kFleet.iOwner))
    {
        fCost = JsMath::Fround(
            JsMath::Trunc(JsMath::Trunc(fCost) * (double)GalacticSim::Start().kDifficulty.fBribeMultiplier));
    }
    return fCost;
}

float Quote(const Fleet& kFleet, const unsigned int* auPath, unsigned int uPath, GalacticFleets::Bribe* pOut)
{
    pOut->uRecipients = 0;
    pOut->fTotal = 0.0f;
    if (uPath < 3 || !GalacticCorruption::Benefits(kFleet.iOwner))
    {
        return 0.0f;
    }
    for (unsigned int i = 1; i + 1 < uPath; ++i)
    {
        const unsigned int uPlanet = auPath[i];
        const int iOwner = uPlanet < GalacticSim::Planets() ? GalacticSim::Planet(uPlanet).iOwner : -1;
        if (iOwner < 0 || (unsigned int)iOwner >= GalacticSim::Players())
        {
            continue;
        }
        const float fCost = Calculate_Bribe_Cost(kFleet, uPlanet);
        if (!(fCost > 0.0f))
        {
            continue;
        }
        unsigned int r = 0;
        while (r < pOut->uRecipients && pOut->aiRecipient[r] < iOwner)
        {
            ++r;
        }
        if (r == pOut->uRecipients || pOut->aiRecipient[r] != iOwner)
        {
            for (unsigned int m = pOut->uRecipients; m > r; --m)
            {
                pOut->aiRecipient[m] = pOut->aiRecipient[m - 1];
                pOut->afCredits[m] = pOut->afCredits[m - 1];
            }
            pOut->aiRecipient[r] = iOwner;
            pOut->afCredits[r] = 0.0f;
            ++pOut->uRecipients;
        }
        pOut->afCredits[r] = JsMath::Fround(pOut->afCredits[r] + fCost);
        pOut->fTotal = JsMath::Fround(pOut->fTotal + fCost);
    }
    return pOut->fTotal;
}

void Settle(unsigned int uFleet, const GalacticFleets::Bribe& kQuote)
{
    const Fleet& kFleet = spState->akFleets[uFleet];
    GalacticFleets::Bribe& kBribe =
        spState->akBribes[(spState->uOldestBribe + spState->uBribes) % GalacticFleets::kMaxBribes];
    kBribe = kQuote;
    kBribe.uFrame = GalacticClock::ModeFrame();
    kBribe.uFleet = uFleet;
    kBribe.iPayer = kFleet.iOwner;
    if (spState->uBribes < GalacticFleets::kMaxBribes)
    {
        ++spState->uBribes;
    }
    else
    {
        spState->uOldestBribe = (spState->uOldestBribe + 1) % GalacticFleets::kMaxBribes;
    }
    bool bLocal = kFleet.iOwner == GalacticSim::Local();
    GalacticEconomy::AdjustCredits(kFleet.iOwner, -kQuote.fTotal);
    const float fPaid = GalacticSim::Player((unsigned int)kFleet.iOwner).fCredits;
    char acTo[512] = " nobody";
    size_t uUsed = 0;
    for (unsigned int r = 0; r < kQuote.uRecipients; ++r)
    {
        GalacticEconomy::AdjustCredits(kQuote.aiRecipient[r], kQuote.afCredits[r]);
        bLocal = bLocal || kQuote.aiRecipient[r] == GalacticSim::Local();
        const int iWrote = snprintf(acTo + uUsed, sizeof(acTo) - uUsed, " [%s %.9g = %.9g]",
                                    GalacticSim::PlayerName(kQuote.aiRecipient[r]), kQuote.afCredits[r],
                                    GalacticSim::Player((unsigned int)kQuote.aiRecipient[r]).fCredits);
        uUsed = iWrote < 0 ? sizeof(acTo) - 1 : std::min(sizeof(acTo) - 1, uUsed + (size_t)iWrote);
    }
    if (bLocal)
    {
        EawLog("galactic bribe settled fleet %u %s paid %.9g = %.9g to%s", uFleet,
               GalacticSim::PlayerName(kFleet.iOwner), kQuote.fTotal, fPaid, acTo);
    }
}

bool Pay_Bribe(unsigned int uFleet, unsigned int uPlanet)
{
    const Fleet& kFleet = spState->akFleets[uFleet];
    if (!kFleet.bShouldAiFleetPayBribe || !GalacticAiData::Is_AI_Player(kFleet.iOwner) ||
        !GalacticCorruption::Benefits(kFleet.iOwner))
    {
        return false;
    }
    GalacticFleets::Bribe kQuote = {};
    kQuote.fTotal = Calculate_Bribe_Cost(kFleet, uPlanet);
    const float fCredits = GalacticSim::Player((unsigned int)kFleet.iOwner).fCredits;
    if (!(fCredits >= kQuote.fTotal))
    {
        EawLog("galactic bribe refused fleet %u %s: %.9g owed, %.9g held", uFleet, GalacticSim::PlayerName(kFleet.iOwner),
               kQuote.fTotal, fCredits);
        return false;
    }
    if (kQuote.fTotal > 0.0f)
    {
        Settle(uFleet, kQuote);
    }
    return true;
}

const char* Depart(unsigned int uFleet, const unsigned int* auPath, unsigned int uPath, unsigned int uTo, int iSlot,
                   unsigned int& uPacked, int& iLeft)
{
    Fleet& kFleet = spState->akFleets[uFleet];
    uPacked = PackPlan(kFleet);
    if (Speed(kFleet) <= 0.0f)
    {
        ClearMarks(kFleet);
        return "base speed 0";
    }
    float afStart[3];
    float afEnd[3];
    float afDir[3];
    float fSpeed;
    if (!PlanLeg(kFleet, auPath[0], auPath[1], afStart, afEnd, afDir, &fSpeed))
    {
        ClearMarks(kFleet);
        EawLog("galactic leg refused fleet %u %u -> %u: non-finite endpoint, direction or speed", uFleet, auPath[0],
               auPath[1]);
        return "no finite leg";
    }
    GalacticFleets::Bribe kQuote = {};
    if (!GalacticAiData::Is_AI_Player(kFleet.iOwner) && Quote(kFleet, auPath, uPath, &kQuote) > 0.0f &&
        !(GalacticSim::Player((unsigned int)kFleet.iOwner).fCredits >= kQuote.fTotal))
    {
        ClearMarks(kFleet);
        EawLog("galactic bribe refused fleet %u %s: %.9g owed, %.9g held", uFleet, GalacticSim::PlayerName(kFleet.iOwner),
               kQuote.fTotal, GalacticSim::Player((unsigned int)kFleet.iOwner).fCredits);
        return "the owner cannot pay the bribe";
    }
    iLeft = LeaveBehind(uFleet);
    if (iLeft == -2)
    {
        ClearMarks(kFleet);
        return "no room for the fleet left behind";
    }
    if (kQuote.fTotal > 0.0f)
    {
        Settle(uFleet, kQuote);
    }
    memcpy(kFleet.auPath, auPath, uPath * sizeof(auPath[0]));
    kFleet.uPath = uPath;
    kFleet.uHop = 0;
    kFleet.iDest = (int)uTo;
    kFleet.iDepartSlot = (int)kFleet.uSlot;
    kFleet.iDestinationSlot = iSlot;
    BeginLeg(kFleet, auPath[0], auPath[1], afStart, afEnd, afDir, fSpeed);
    return 0;
}

void AccruePiracy(unsigned int uFleet, unsigned int uFrom)
{
    if (GalacticCorruption::Current(uFrom) != GalacticCorruption::kPiracy)
    {
        return;
    }
    int iBeneficiary = -1;
    for (unsigned int p = 0; p < GalacticSim::Players() && iBeneficiary < 0; ++p)
    {
        iBeneficiary = GalacticCorruption::Benefits((int)p) && GalacticEconomy::Earns((int)p) ? (int)p : -1;
    }
    if (iBeneficiary < 0)
    {
        return;
    }
    const Fleet& kFleet = spState->akFleets[uFleet];
    float fTotal = 0.0f;
    bool bPositive = false;
    const auto fnLeaf = [&](FocDatabase::Object uType) {
        const float f = uType != FocDatabase::kNone ? FocDatabase::GetFloat(uType, "Piracy_Value_Credits", 0.0f) : 0.0f;
        if (Finite(f))
        {
            fTotal = JsMath::Fround(fTotal + f);
            bPositive = bPositive || f > 0.0f;
        }
    };
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const FocDatabase::Object uType = GalacticSim::ObjectAt(u).uType;
        if (IsSquadron(uType))
        {
            GalacticTypes::ForEachListItem(uType, "Squadron_Units", [&](const char* pcName) {
                fnLeaf(TypeNamed(pcName));
                return true;
            });
        }
        else
        {
            fnLeaf(uType);
        }
    }
    if (!Finite(fTotal))
    {
        EawLog("galactic piracy refused %s fleet %u: the piracy values of its units have no finite sum",
               GalacticSim::PlanetName(uFrom), uFleet);
        return;
    }
    if (!bPositive || kFleet.iOwner == iBeneficiary ||
        GalacticTypes::Allied(FactionOf(kFleet.iOwner), FactionOf(iBeneficiary)) ||
        GalacticFleets::SkipsSpaceCombat(uFleet) || !(fTotal > 0.0f))
    {
        return;
    }
    GalacticCorruption::AddPiracy(uFrom, fTotal);
    EawLog("galactic piracy accrued %s fleet %u %s for %s %.9g pool %.9g", GalacticSim::PlanetName(uFrom), uFleet,
           GalacticSim::PlayerName(kFleet.iOwner), GalacticSim::PlayerName(iBeneficiary), fTotal,
           GalacticCorruption::SiteOf(uFrom) ? GalacticCorruption::SiteOf(uFrom)->fPiracy : 0.0f);
}

bool SameOwner(int iPlayer, int iOwner)
{
    return iPlayer >= 0 && iPlayer == iOwner;
}

int SpaceOwner(unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.iStationLevel > 0 && kPlanet.uStation != FocDatabase::kNone)
    {
        return kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
    }
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        if (!GalacticPaths::AllStealth(spState->auOrbit[f]))
        {
            return spState->akFleets[spState->auOrbit[f]].iOwner;
        }
    }
    return uFleets > 0 ? spState->akFleets[spState->auOrbit[0]].iOwner : -1;
}

bool RetreatTier(unsigned int uTier, unsigned int uPlanet, int iOwner)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (uTier == 0)
    {
        return SameOwner(SpaceOwner(uPlanet), iOwner);
    }
    if (uTier == 1)
    {
        const int iStation = kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
        return GalacticProduction::GroundBaseLevel(uPlanet, iOwner) > 0 ||
               (kPlanet.iStationLevel > 0 && SameOwner(iStation, iOwner));
    }
    if (uTier == 2)
    {
        const FocDatabase::Object uFaction = FactionOf(kPlanet.iOwner);
        return kPlanet.iOwner < 0 || (uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Is_Neutral", false));
    }
    return true;
}
}

bool GalacticFleets::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic fleets: out of memory for the fleet table (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    ComputeOffsets();
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        const FocDatabase::Object uFaction = GalacticSim::Player(i).uFaction;
        if (uFaction != FocDatabase::kNone && !FocDatabase::Has(uFaction, "Hyperspace_Speed_Factor"))
        {
            EawLog("galactic fleets: faction %s has no Hyperspace_Speed_Factor, using 0.07", FocDatabase::Name(uFaction));
        }
        if (uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false) &&
            !FocDatabase::Has(FocDatabase::TheConstants(), "Corruption_Hyperspace_Bonus"))
        {
            EawLog("galactic fleets: faction %s benefits from corruption but GameConstants has no "
                   "Corruption_Hyperspace_Bonus, using 1",
                   FocDatabase::Name(uFaction));
        }
    }
    return true;
}

void GalacticFleets::End()
{
    if (!spState)
    {
        return;
    }
    LogPeak();
    EawFree(spState);
    spState = 0;
}

void GalacticFleets::LogPeak()
{
    if (!spState)
    {
        return;
    }
    unsigned int uMembers = 0;
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        if (spState->akFleets[i].bAlive)
        {
            uMembers += spState->akFleets[i].uMembers;
        }
    }
    EawLog("galactic fleets: %u/%u peak %u, %u members", spState->uFleets, kMaxFleets, spState->uPeak, uMembers);
}

unsigned int GalacticFleets::Count()
{
    return spState ? spState->uFleets : 0;
}

const Fleet& GalacticFleets::At(unsigned int uFleet)
{
    return spState->akFleets[uFleet];
}

Fleet& GalacticFleets::Edit(unsigned int uFleet)
{
    return spState->akFleets[uFleet];
}

unsigned int GalacticFleets::Peak()
{
    return spState ? spState->uPeak : 0;
}

int GalacticFleets::Create(int iOwner, unsigned int uPlanet, unsigned int uSlot, bool bTell)
{
    if (!spState)
    {
        return -1;
    }
    unsigned int uIndex = spState->uFleets;
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        if (!spState->akFleets[i].bAlive)
        {
            uIndex = i;
            break;
        }
    }
    if (uIndex >= kMaxFleets)
    {
        EawLog("galactic fleets: the fleet table is full (%u)", kMaxFleets);
        return -1;
    }
    Fleet& kFleet = spState->akFleets[uIndex];
    memset(&kFleet, 0, sizeof(kFleet));
    kFleet.uSerial = spState->uNextSerial++;
    if (uIndex == spState->uFleets)
    {
        ++spState->uFleets;
    }
    kFleet.iOwner = iOwner;
    kFleet.bAlive = true;
    kFleet.uPlanet = kNoPlanet;
    kFleet.uFrom = kNoPlanet;
    kFleet.uTo = kNoPlanet;
    kFleet.afFacing[1] = 1.0f;
    kFleet.afDesiredFacing[1] = 1.0f;
    kFleet.iDest = -1;
    kFleet.iDepartSlot = -1;
    kFleet.iDestinationSlot = -1;
    kFleet.iRaid = -1;
    kFleet.iPendingAbility = -1;
    kFleet.iPendingSpot = -1;
    kFleet.bPresenceCancelsStarbaseProduction = true;
    kFleet.uHead = kNoFleet;
    kFleet.uTail = kNoFleet;
    spState->auLive[spState->uAlive++] = uIndex;
    if (spState->uAlive > spState->uPeak)
    {
        spState->uPeak = spState->uAlive;
    }
    LinkOrbit(uIndex, uPlanet, uSlot, bTell);
    return (int)uIndex;
}

bool GalacticFleets::Add(unsigned int uFleet, unsigned int uObject)
{
    if (!Live(uFleet) || uObject >= GalacticSim::Objects())
    {
        EawLog("galactic fleets: add of object %u to fleet %u refused, no such live fleet or object", uObject, uFleet);
        return false;
    }
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    if (!kObject.bAlive || kObject.uFleet != kNoFleet)
    {
        EawLog("galactic fleets: add of object %u to fleet %u refused, %s", uObject, uFleet,
               kObject.bAlive ? "already in a fleet" : "the object is dead");
        return false;
    }
    Append(spState->akFleets[uFleet], uObject);
    return true;
}

bool GalacticFleets::Remove(unsigned int uFleet, unsigned int uObject)
{
    if (!Live(uFleet) || uObject >= GalacticSim::Objects() || GalacticSim::ObjectAt(uObject).uFleet != uFleet)
    {
        EawLog("galactic fleets: remove of object %u from fleet %u refused, not a member", uObject, uFleet);
        return false;
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    Unlink(kFleet, kObject);
    kObject.uHold = kNoFleet;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        if (GalacticSim::ObjectAt(u).uHold == uObject)
        {
            GalacticSim::EditObject(u).uHold = kNoFleet;
        }
    }
    return true;
}

bool GalacticFleets::Merge(unsigned int uInto, unsigned int uFrom)
{
    if (!Live(uInto) || !Live(uFrom) || uInto == uFrom)
    {
        EawLog("galactic fleets: merge of fleet %u into %u refused, not two live fleets", uFrom, uInto);
        return false;
    }
    Fleet& kInto = spState->akFleets[uInto];
    Fleet& kFrom = spState->akFleets[uFrom];
    if (kInto.iOwner != kFrom.iOwner || kInto.bOnLeg || kFrom.bOnLeg || kInto.uPlanet != kFrom.uPlanet)
    {
        EawLog("galactic fleets: merge of fleet %u into %u refused, owners or orbits differ", uFrom, uInto);
        return false;
    }
    while (kFrom.uTail != kNoFleet)
    {
        const unsigned int uObject = kFrom.uTail;
        Unlink(kFrom, GalacticSim::EditObject(uObject));
        Append(kInto, uObject);
    }
    return true;
}

void GalacticFleets::Sweep()
{
    if (!spState)
    {
        return;
    }
    unsigned int uKept = 0;
    for (unsigned int k = 0; k < spState->uAlive; ++k)
    {
        const unsigned int i = spState->auLive[k];
        if (spState->akFleets[i].uMembers == 0)
        {
            spState->akFleets[i].bAlive = false;
        }
        else
        {
            spState->auLive[uKept++] = i;
        }
    }
    spState->uAlive = uKept;
}

unsigned int GalacticFleets::Alive()
{
    return spState ? spState->uAlive : 0;
}

unsigned int GalacticFleets::AliveAt(unsigned int uIndex)
{
    return spState && uIndex < spState->uAlive ? spState->auLive[uIndex] : kNoFleet;
}

int GalacticFleets::Created(unsigned int uObject, bool bGuard)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return -1;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    unsigned int uSlot = 0;
    for (unsigned int uTry = 1; bGuard && uSlot == 0 && uTry < kSlots; ++uTry)
    {
        bool bHeld = false;
        for (unsigned int k = 0; k < spState->uAlive && !bHeld; ++k)
        {
            const Fleet& kOther = spState->akFleets[spState->auLive[k]];
            bHeld = !kOther.bOnLeg && kOther.uPlanet == kObject.uPlanet && kOther.uSlot == uTry;
        }
        uSlot = bHeld ? 0 : uTry;
    }
    const bool bTransport = IsTransport(kObject);
    const int iFleet = Create(kObject.iOwner, kObject.uPlanet, uSlot, !bTransport);
    if (iFleet < 0)
    {
        return -1;
    }
    if (!Add((unsigned int)iFleet, uObject))
    {
        Sweep();
        return -1;
    }
    if (bTransport)
    {
        GalacticStory::FleetLinked((unsigned int)iFleet, kObject.uPlanet);
    }
    return iFleet;
}

void GalacticFleets::Set_Presence_Cancels_Starbase_Production(unsigned int uFleet, bool bCancels)
{
    if (Live(uFleet))
    {
        spState->akFleets[uFleet].bPresenceCancelsStarbaseProduction = bCancels;
    }
}

void GalacticFleets::Forget(unsigned int uObject)
{
    if (spState)
    {
        spState->abLeft[uObject] = false;
    }
}

int GalacticFleets::FleetOf(unsigned int uObject)
{
    if (uObject >= GalacticSim::Objects())
    {
        return -1;
    }
    const unsigned int uFleet = GalacticSim::ObjectAt(uObject).uFleet;
    return uFleet == kNoFleet ? -1 : (int)uFleet;
}

unsigned int GalacticFleets::First(unsigned int uFleet)
{
    return Live(uFleet) ? spState->akFleets[uFleet].uHead : kNoFleet;
}

unsigned int GalacticFleets::Next(unsigned int uObject)
{
    return uObject < GalacticSim::Objects() ? GalacticSim::ObjectAt(uObject).uNextMember : kNoFleet;
}

bool GalacticFleets::SlotTaken(int iOwner, unsigned int uPlanet, unsigned int uSlot)
{
    for (unsigned int i = 0; spState && i < spState->uFleets; ++i)
    {
        const Fleet& kFleet = spState->akFleets[i];
        if (kFleet.bAlive && kFleet.uMembers > 0 && !kFleet.bOnLeg && kFleet.iOwner == iOwner &&
            kFleet.uPlanet == uPlanet && kFleet.uSlot == uSlot)
        {
            return true;
        }
    }
    return false;
}

void GalacticFleets::LinkOrbit(unsigned int uFleet, unsigned int uPlanet, unsigned int uSlot, bool bTell)
{
    if (!Live(uFleet))
    {
        return;
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    kFleet.uPlanet = uPlanet;
    kFleet.uSlot = uSlot;
    kFleet.bOnLeg = false;
    const float* const pfPos = uPlanet < GalacticSim::Planets() ? GalacticSim::Start().akPlanets[uPlanet].afPos : 0;
    const float afOffset[3] = {18.0f, 10.0f, 0.0f};
    for (unsigned int i = 0; i < 3; ++i)
    {
        kFleet.afPos[i] = (pfPos ? pfPos[i] : 0.0f) + afOffset[i];
        kFleet.afDest[i] = kFleet.afPos[i];
        kFleet.afFacing[i] = i == 1 ? 1.0f : 0.0f;
        kFleet.afDesiredFacing[i] = kFleet.afFacing[i];
    }
    kFleet.fSpeed = 0.0f;
    kFleet.uOrbitSeq = ++spState->uOrbitSeq;
    if (bTell)
    {
        GalacticStory::FleetLinked(uFleet, uPlanet);
    }
}

float GalacticFleets::BaseSpeed(unsigned int uFleet)
{
    return Live(uFleet) ? Speed(spState->akFleets[uFleet]) : 0.0f;
}

float GalacticFleets::LegFactor(unsigned int uA, unsigned int uB, int iOwner)
{
    double dFactor = 1.0;
    if (uA >= GalacticSim::Planets() || uB >= GalacticSim::Planets())
    {
        return 1.0f;
    }
    const GalacticPaths::Link* pLinks = 0;
    const unsigned int uLinks = GalacticPaths::Links(uA, &pLinks);
    for (unsigned int i = 0; i < uLinks; ++i)
    {
        if (pLinks[i].uTo == uB)
        {
            dFactor = std::max(dFactor, (double)GalacticPaths::RouteFactor(pLinks[i].iRoute));
            break;
        }
    }
    const FocDatabase::Object uFaction = FactionOf(iOwner);
    if (uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false) &&
        GalacticCorruption::Corrupted(uA) && GalacticCorruption::Corrupted(uB))
    {
        dFactor = std::max(dFactor, DataFactor(FocDatabase::TheConstants(), "Corruption_Hyperspace_Bonus", 1.0f));
    }
    return (float)dFactor;
}

float GalacticFleets::LegOffset(unsigned int uPlanet)
{
    return spState && uPlanet < GalacticSim::Planets() && uPlanet < FocCampaign::kMaxPlanets ? spState->afOffset[uPlanet]
                                                                                               : 1.0f;
}

bool GalacticFleets::StartLeg(unsigned int uFleet, unsigned int uA, unsigned int uB)
{
    if (!Live(uFleet))
    {
        return false;
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    float afStart[3];
    float afEnd[3];
    float afDir[3];
    float fSpeed;
    if (!PlanLeg(kFleet, uA, uB, afStart, afEnd, afDir, &fSpeed))
    {
        EawLog("galactic leg refused fleet %u %u -> %u: non-finite endpoint, direction or speed", uFleet, uA, uB);
        if (kFleet.bOnLeg && uA < GalacticSim::Planets())
        {
            Stop(uFleet, uA, ArrivalSlot(kFleet, uA));
            GalacticSim::Emit("arrive");
        }
        return false;
    }
    BeginLeg(kFleet, uA, uB, afStart, afEnd, afDir, fSpeed);
    return true;
}

int GalacticFleets::RetreatDestination(unsigned int uFrom, int iOwner, bool bLand)
{
    if (!spState || uFrom >= GalacticSim::Planets())
    {
        return -1;
    }
    const unsigned int auOrbital[4] = {0, 1, 2, 3};
    const unsigned int auSurface[4] = {1, 0, 2, 3};
    const unsigned int* const puOrder = bLand ? auSurface : auOrbital;
    const float* const pfFrom = GalacticSim::Start().akPlanets[uFrom].afPos;
    for (unsigned int t = 0; t < 4; ++t)
    {
        int iBest = -1;
        double dBest = HUGE_VAL;
        for (unsigned int i = GalacticSim::Planets(); i-- > 0;)
        {
            const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
            if (i == uFrom || kPlanet.bDestroyed || kPlanet.bBackground || !RetreatTier(puOrder[t], i, iOwner))
            {
                continue;
            }
            const float* const pfAt = GalacticSim::Start().akPlanets[i].afPos;
            double d = 0.0;
            for (unsigned int k = 0; k < 3; ++k)
            {
                const double dAxis = (double)pfAt[k] - (double)pfFrom[k];
                d += dAxis * dAxis;
            }
            if (d < dBest)
            {
                dBest = d;
                iBest = (int)i;
            }
        }
        if (iBest >= 0)
        {
            EawLog("galactic retreat destination %s owner %s tier %u %s distance2 %.17g", GalacticSim::PlanetName(uFrom),
                   GalacticSim::PlayerName(iOwner), puOrder[t], GalacticSim::PlanetName((unsigned int)iBest), dBest);
            return iBest;
        }
    }
    return -1;
}

bool GalacticFleets::Retreat(unsigned int uFleet, unsigned int uTo)
{
    if (!Live(uFleet))
    {
        return false;
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    const unsigned int uFrom = kFleet.uPlanet;
    if (kFleet.bOnLeg || uFrom >= GalacticSim::Planets() || uTo >= GalacticSim::Planets() || uTo == uFrom)
    {
        EawLog("galactic retreat fleet %u %s: no destination", uFleet, GalacticSim::PlanetName(uFrom));
        EawLog("galactic event movement_canceled fleet %u", uFleet);
        return false;
    }
    const unsigned int auPath[2] = {uFrom, uTo};
    unsigned int uPacked = 0;
    int iLeft = -1;
    const char* const pcWhy = Depart(uFleet, auPath, 2, uTo, -1, uPacked, iLeft);
    if (pcWhy)
    {
        EawLog("galactic retreat fleet %u %s -> %s refused: %s", uFleet, GalacticSim::PlanetName(uFrom),
               GalacticSim::PlanetName(uTo), pcWhy);
        EawLog("galactic event movement_canceled fleet %u", uFleet);
        return false;
    }
    EawLog("galactic retreat fleet %u %s -> %s speed %.9g frame %u packed %u left %d", uFleet,
           GalacticSim::PlanetName(uFrom), GalacticSim::PlanetName(uTo), kFleet.fSpeed, kFleet.uLegFrame, uPacked,
           iLeft);
    EawLog("galactic event start_hyperspace fleet %u", uFleet);
    GalacticAiMoves::Retreated(uFleet);
    GalacticAiBuild::Retreated(uFleet);
    return true;
}

bool GalacticFleets::CanMoveWithoutAbility(unsigned int uFleet)
{
    if (!Live(uFleet))
    {
        return false;
    }
    const Fleet& kFleet = spState->akFleets[uFleet];
    if (kFleet.uMembers == 0)
    {
        return true;
    }
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        if (MemberCanWithoutAbility(GalacticSim::ObjectAt(u)))
        {
            return true;
        }
    }
    return false;
}

float GalacticFleets::BribeQuote(unsigned int uFleet, const unsigned int* auPath, unsigned int uPath)
{
    if (!Live(uFleet) || !auPath)
    {
        return 0.0f;
    }
    Bribe kQuote;
    return Quote(spState->akFleets[uFleet], auPath, uPath, &kQuote);
}

unsigned int GalacticFleets::Bribes()
{
    return spState ? spState->uBribes : 0;
}

const GalacticFleets::Bribe& GalacticFleets::BribeAt(unsigned int uIndex)
{
    static const Bribe skNone = {};
    if (uIndex >= Bribes())
    {
        return skNone;
    }
    return spState->akBribes[(spState->uOldestBribe + uIndex) % kMaxBribes];
}

namespace
{
bool Order(int iSender, unsigned int uFleet, unsigned int uTo, int iSlot, bool bAbility, const unsigned int* auGiven,
           unsigned int uGiven)
{
    if (GalacticClock::Paused())
    {
        return Refuse(uFleet, "paused");
    }
    if (!Live(uFleet))
    {
        return Refuse(uFleet, "no such live fleet");
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    if (iSender != kFleet.iOwner)
    {
        return Refuse(uFleet, "the sender does not own the fleet");
    }
    if (kFleet.bOnLeg || kFleet.uPlanet == GalacticFleets::kNoPlanet)
    {
        return Refuse(uFleet, "the fleet is on a leg");
    }
    if (uTo >= GalacticSim::Planets() || uTo == kFleet.uPlanet)
    {
        return Refuse(uFleet, "no such destination or the fleet's own planet");
    }
    if (iSlot < -1 || iSlot >= (int)GalacticFleets::kSlots)
    {
        return Refuse(uFleet, "no such slot");
    }
    if (!bAbility && !GalacticFleets::CanMoveWithoutAbility(uFleet))
    {
        return Refuse(uFleet, "no member can hyperspace without its ability");
    }
    if (GalacticPaths::Barred(uFleet, uTo))
    {
        return Refuse(uFleet, "the destination is barred");
    }
    unsigned int auPath[GalacticFleets::kMaxPath];
    unsigned int uPath = uGiven;
    if (!auGiven)
    {
        uPath = GalacticPaths::HumanPath(uFleet, uTo, auPath, GalacticFleets::kMaxPath);
    }
    else if (uGiven >= 2 && uGiven <= GalacticFleets::kMaxPath && auGiven[0] == kFleet.uPlanet)
    {
        memcpy(auPath, auGiven, uGiven * sizeof(auPath[0]));
    }
    else
    {
        uPath = 0;
    }
    if (uPath < 2)
    {
        return Refuse(uFleet, "no path");
    }
    const unsigned int uFrom = kFleet.uPlanet;
    unsigned int uPacked = 0;
    int iLeft = -1;
    const char* const pcWhy = Depart(uFleet, auPath, uPath, uTo, iSlot, uPacked, iLeft);
    if (pcWhy)
    {
        return Refuse(uFleet, pcWhy);
    }
    AccruePiracy(uFleet, uFrom);
    kFleet.iRaid = -1;
    kFleet.bShouldAiFleetPayBribe = false;
    kFleet.iPendingAbility = -1;
    kFleet.iPendingSpot = -1;
    char acPath[1024];
    acPath[0] = 0;
    size_t uUsed = 0;
    for (unsigned int i = 0; i < uPath && uUsed + 1 < sizeof(acPath); ++i)
    {
        const int iWrote = snprintf(acPath + uUsed, sizeof(acPath) - uUsed, i ? " %s" : "%s",
                                    GalacticSim::PlanetName(auPath[i]));
        uUsed = iWrote < 0 ? sizeof(acPath) : std::min(sizeof(acPath) - 1, uUsed + (size_t)iWrote);
    }
    EawLog("galactic move fleet %u %s -> %s path %s speed %.9g frame %u packed %u left %d", uFleet,
           GalacticSim::PlanetName(uFrom), GalacticSim::PlanetName(uTo), acPath, kFleet.fSpeed, kFleet.uLegFrame,
           uPacked, iLeft);
    EawLog("galactic event start_hyperspace fleet %u", uFleet);
    NotifyApproach(uFleet, uTo);
    return true;
}
}

bool GalacticFleets::Move(int iSender, unsigned int uFleet, unsigned int uTo, int iSlot, bool bAbility)
{
    return Order(iSender, uFleet, uTo, iSlot, bAbility, 0, 0);
}

bool GalacticFleets::MoveAlong(int iSender, unsigned int uFleet, const unsigned int* auPath, unsigned int uPath)
{
    return uPath && Order(iSender, uFleet, auPath[uPath - 1], -1, false, auPath, uPath);
}

void GalacticFleets::Set_Should_AI_Fleet_Pay_Bribe(unsigned int uFleet)
{
    if (Live(uFleet))
    {
        spState->akFleets[uFleet].bShouldAiFleetPayBribe = true;
    }
}

void GalacticFleets::Set_Raid_Destination_Planet(unsigned int uFleet, unsigned int uPlanet)
{
    if (Live(uFleet) && uPlanet < GalacticSim::Planets())
    {
        spState->akFleets[uFleet].iRaid = (int)uPlanet;
    }
}

bool GalacticFleets::Transport(unsigned int uObject)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    return IsTransport(kObject) || kObject.uKind == FocCampaign::kForceGarrison;
}

bool GalacticFleets::SurfaceOpen(unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    return !kPlanet.bBackground && !kPlanet.bDestroyed &&
           FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true);
}

bool GalacticFleets::Step(unsigned int uFleet)
{
    if (!Live(uFleet) || !spState->akFleets[uFleet].bOnLeg)
    {
        return false;
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    ++kFleet.uLegSteps;
    const float afDelta[3] = {kFleet.afDest[0] - kFleet.afPos[0], kFleet.afDest[1] - kFleet.afPos[1],
                              kFleet.afDest[2] - kFleet.afPos[2]};
    const float fLength = sqrtf(afDelta[0] * afDelta[0] + afDelta[1] * afDelta[1] + afDelta[2] * afDelta[2]);
    float afDirection[3];
    for (int i = 0; i < 3; ++i)
    {
        afDirection[i] = fLength == 0.0f ? kFleet.afFacing[i] : afDelta[i] / fLength;
    }
    if (kFleet.afDesiredFacing[0] != kFleet.afFacing[0] || kFleet.afDesiredFacing[1] != kFleet.afFacing[1] ||
        kFleet.afDesiredFacing[2] != kFleet.afFacing[2])
    {
        memcpy(kFleet.afFacing, kFleet.afDesiredFacing, sizeof(kFleet.afFacing));
        return false;
    }
    float afVelocity[3];
    for (int i = 0; i < 3; ++i)
    {
        afVelocity[i] = afDirection[i] * kFleet.fSpeed;
        kFleet.afPos[i] = kFleet.afPos[i] + afVelocity[i];
    }
    const float afLeft[3] = {kFleet.afDest[0] - kFleet.afPos[0], kFleet.afDest[1] - kFleet.afPos[1],
                             kFleet.afDest[2] - kFleet.afPos[2]};
    const float fRemaining = sqrtf(afLeft[0] * afLeft[0] + afLeft[1] * afLeft[1] + afLeft[2] * afLeft[2]);
    const float fThreshold =
        sqrtf(afVelocity[0] * afVelocity[0] + afVelocity[1] * afVelocity[1] + afVelocity[2] * afVelocity[2]) * 2.0f;
    if (fRemaining < fThreshold)
    {
        memcpy(kFleet.afPos, kFleet.afDest, sizeof(kFleet.afPos));
        return true;
    }
    return false;
}

void GalacticFleets::Arrive(unsigned int uFleet)
{
    if (!Live(uFleet) || !spState->akFleets[uFleet].bOnLeg)
    {
        return;
    }
    Fleet& kFleet = spState->akFleets[uFleet];
    if (kFleet.uHop + 1 >= kFleet.uPath)
    {
        EawLog("galactic arrive refused fleet %u: no hop %u in a path of %u", uFleet, kFleet.uHop + 1, kFleet.uPath);
        kFleet.uHop = 0;
        kFleet.uPath = 0;
        kFleet.iDest = -1;
        kFleet.iDestinationSlot = -1;
        SetMembersPlanet(kFleet, kFleet.uTo);
        ClearMarks(kFleet);
        LinkOrbit(uFleet, kFleet.uTo, ArrivalSlot(kFleet, kFleet.uTo));
        return;
    }
    const unsigned int uPlanet = kFleet.auPath[kFleet.uHop + 1];
    const bool bFinal = kFleet.uHop + 2 == kFleet.uPath;
    const unsigned int uFrame = GalacticClock::ModeFrame();
    EawLog("galactic arrive fleet %u %s frame %u leg %u check %u", uFleet, GalacticSim::PlanetName(uPlanet), uFrame,
           kFleet.uLegSteps, kFleet.uLegCheck);
    if (kFleet.uLegSteps != kFleet.uLegCheck)
    {
        EawLog("galactic leg frames differ fleet %u leg %u check %u", uFleet, kFleet.uLegSteps, kFleet.uLegCheck);
    }
    GalacticFleets::Arrival& kArrival = spState->akArrivals[spState->uArrivals % kMaxArrivals];
    kArrival.uFleet = uFleet;
    kArrival.uSerial = kFleet.uSerial;
    kArrival.uPlanet = uPlanet;
    kArrival.uFrame = uFrame;
    ++spState->uArrivals;
    if (GalacticPaths::Barred(uFleet, uPlanet))
    {
        if (bFinal)
        {
            const unsigned int uBack = kFleet.auPath[kFleet.uHop];
            kFleet.auPath[0] = uPlanet;
            kFleet.auPath[1] = uBack;
            kFleet.uPath = 2;
            kFleet.uHop = 0;
            kFleet.iDest = (int)uBack;
            kFleet.iDestinationSlot = -1;
            kFleet.iRaid = -1;
            kFleet.iPendingAbility = -1;
            kFleet.iPendingSpot = -1;
            EawLog("galactic bounce fleet %u %s -> %s frame %u", uFleet, GalacticSim::PlanetName(uPlanet),
                   GalacticSim::PlanetName(uBack), uFrame);
            EawLog("galactic event movement_bounced fleet %u", uFleet);
        }
        else
        {
            ++kFleet.uHop;
            EawLog("galactic skip fleet %u %s frame %u", uFleet, GalacticSim::PlanetName(uPlanet), uFrame);
        }
        StartLeg(uFleet, kFleet.auPath[kFleet.uHop], kFleet.auPath[kFleet.uHop + 1]);
        return;
    }
    if (bFinal && kFleet.iRaid == (int)uPlanet)
    {
        const int iRequested = kFleet.iDestinationSlot;
        if (IsRaidForce(uFleet))
        {
            Stop(uFleet, uPlanet, iRequested >= 0 ? (unsigned int)iRequested : ArrivalSlot(kFleet, uPlanet));
            kFleet.bLandOnArrival = false;
            for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
            {
                GalacticSim::EditObject(u).bRaiding = true;
            }
            EawLog("galactic raid arrive fleet %u %s frame %u", uFleet, GalacticSim::PlanetName(uPlanet), uFrame);
            GalacticSim::Emit("raid");
            if (!RaidLanding(uFleet, uPlanet) && PotentialConflict(uFleet, uPlanet) && !SkipsSpaceCombat(uFleet))
            {
                PullIn(uPlanet, uFleet);
                GalacticConflicts::Admit(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kArrival, kFleet.iOwner,
                                         uFleet);
            }
            GalacticSim::Emit("arrive");
            return;
        }
        kFleet.iRaid = -1;
        EawLog("galactic raid cleared fleet %u %s: no longer a raid force", uFleet, GalacticSim::PlanetName(uPlanet));
    }
    const FocDatabase::Object uFaction = FactionOf(kFleet.iOwner);
    const bool bBenefits =
        uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
    const bool bSkip = SkipsSpaceCombat(uFleet);
    const int iPending = bFinal ? kFleet.iPendingAbility : -1;
    const int iSpot = bFinal ? kFleet.iPendingSpot : -1;
    if (bFinal)
    {
        kFleet.iPendingAbility = -1;
        kFleet.iPendingSpot = -1;
    }
    if (PotentialConflict(uFleet, uPlanet) && !bSkip && (bFinal ? !Pay_Bribe(uFleet, uPlanet) : !bBenefits))
    {
        kFleet.bLandOnArrival = false;
        Stop(uFleet, uPlanet, ArrivalSlot(kFleet, uPlanet));
        PullIn(uPlanet, uFleet);
        GalacticConflicts::Admit(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kArrival, kFleet.iOwner, uFleet);
        GalacticDestruction::Arrived(uFleet, uPlanet, iPending);
        GalacticAbilities::Dropped(uFleet, uPlanet, iSpot, "the arrival is contested");
        GalacticSim::Emit("arrive");
        return;
    }
    if (!bFinal)
    {
        GalacticStory::FleetLinked(uFleet, uPlanet);
        ++kFleet.uHop;
        StartLeg(uFleet, uPlanet, kFleet.auPath[kFleet.uHop + 1]);
        return;
    }
    const int iRequested = kFleet.iDestinationSlot;
    Stop(uFleet, uPlanet, iRequested >= 0 ? (unsigned int)iRequested : ArrivalSlot(kFleet, uPlanet));
    unsigned int uThere = uFleet;
    if (iRequested > 0)
    {
        unsigned int uTarget = kNoFleet;
        unsigned int uFirst = 0xFFFFFFFFu;
        for (unsigned int i = 0; i < spState->uFleets; ++i)
        {
            const Fleet& kOther = spState->akFleets[i];
            if (i != uFleet && kOther.bAlive && kOther.uMembers > 0 && !kOther.bOnLeg && kOther.uPlanet == uPlanet &&
                kOther.uSlot == (unsigned int)iRequested && kOther.uOrbitSeq < uFirst)
            {
                uTarget = i;
                uFirst = kOther.uOrbitSeq;
            }
        }
        if (uTarget != kNoFleet && spState->akFleets[uTarget].iOwner == kFleet.iOwner && Merge(uTarget, uFleet))
        {
            Kill(uFleet);
            uThere = uTarget;
            EawLog("galactic slot merge fleet %u into %u slot %d", uFleet, uTarget, iRequested);
        }
        else
        {
            EawLog("galactic slot merge none fleet %u slot %d first %d", uFleet, iRequested,
                   uTarget == kNoFleet ? -1 : (int)uTarget);
        }
    }
    else if (iRequested == 0)
    {
        EawLog("galactic slot merge none fleet %u slot 0: slot 0 never auto-merges", uFleet);
    }
    GalacticDestruction::Arrived(uThere, uPlanet, iPending);
    GalacticAbilities::Arrived(uFleet, uThere, uPlanet, iSpot);
    if (uThere == uFleet && Live(uFleet) && spState->akFleets[uFleet].bLandOnArrival)
    {
        spState->akFleets[uFleet].bLandOnArrival = false;
        EawLog("galactic land on arrival fleet %u %s", uFleet, GalacticSim::PlanetName(uPlanet));
        Land(spState->akFleets[uFleet].iOwner, uFleet, uPlanet);
    }
    GalacticSim::Emit("arrive");
}

bool GalacticFleets::SkipsSpaceCombat(unsigned int uFleet)
{
    return GalacticPaths::AllStealth(uFleet);
}

bool GalacticFleets::FightsInSpace(unsigned int uFleet)
{
    if (!Live(uFleet) || SkipsSpaceCombat(uFleet))
    {
        return false;
    }
    for (unsigned int u = spState->akFleets[uFleet].uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        if (GalacticSim::ObjectAt(u).bAlive &&
            FocDatabase::GetBool(GalacticSim::ObjectAt(u).uType, "Can_Participate_In_Space_Battle", true))
        {
            return true;
        }
    }
    return false;
}

bool GalacticFleets::Enemies(int iA, int iB)
{
    return GalacticTypes::Enemies(FactionOf(iA), FactionOf(iB));
}

bool GalacticFleets::PotentialConflict(unsigned int uFleet, unsigned int uPlanet)
{
    if (uPlanet >= GalacticSim::Planets() || !FightsInSpace(uFleet))
    {
        return false;
    }
    const int iOwner = spState->akFleets[uFleet].iOwner;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.iStationLevel > 0 &&
        GalacticFleets::Enemies(kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner, iOwner))
    {
        return true;
    }
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        const Fleet& kOther = spState->akFleets[i];
        if (i != uFleet && kOther.bAlive && kOther.uMembers > 0 && !kOther.bOnLeg && kOther.uPlanet == uPlanet &&
            GalacticFleets::Enemies(iOwner, kOther.iOwner) && FightsInSpace(i))
        {
            return true;
        }
    }
    return false;
}

void GalacticFleets::PullIn(unsigned int uPlanet, unsigned int uArriving)
{
    if (!Live(uArriving) || uPlanet >= GalacticSim::Planets())
    {
        return;
    }
    const int iAttacker = spState->akFleets[uArriving].iOwner;
    const int iDefender = GalacticSim::Planet(uPlanet).iOwner;
    for (unsigned int k = 0; k < spState->uAlive; ++k)
    {
        const unsigned int i = spState->auLive[k];
        const Fleet& kOther = spState->akFleets[i];
        if (i == uArriving || !kOther.bAlive || !kOther.bOnLeg || kOther.uPath < 2 || kOther.uHop + 1 >= kOther.uPath ||
            kOther.iRaid == (int)uPlanet || (kOther.iOwner != iAttacker && kOther.iOwner != iDefender) ||
            kOther.auPath[kOther.uPath - 1] != uPlanet ||
            kOther.auPath[kOther.uHop + 1] != uPlanet)
        {
            continue;
        }
        EawLog("galactic pull in fleet %u %s by fleet %u frame %u", i, GalacticSim::PlanetName(uPlanet), uArriving,
               GalacticClock::ModeFrame());
        Stop(i, uPlanet, ArrivalSlot(kOther, uPlanet), SkipsSpaceCombat(i));
    }
}

int GalacticFleets::Occupier(unsigned int uPlanet)
{
    return spState && uPlanet < GalacticSim::Planets() ? SpaceOwner(uPlanet) : -1;
}

namespace
{
bool LinkAgain(unsigned int uFleet)
{
    Fleet& kFleet = spState->akFleets[uFleet];
    const unsigned int uPlanet = kFleet.uPlanet;
    const bool bConflict = GalacticFleets::PotentialConflict(uFleet, uPlanet);
    Fleet kUnlinked = kFleet;
    kUnlinked.iDepartSlot = (int)kFleet.uSlot;
    kFleet.uPlanet = GalacticFleets::kNoPlanet;
    GalacticFleets::LinkOrbit(uFleet, uPlanet, ArrivalSlot(kUnlinked, uPlanet));
    EawLog("galactic relink fleet %u %s slot %u -> %u", uFleet, GalacticSim::PlanetName(uPlanet), kUnlinked.uSlot,
           kFleet.uSlot);
    if (bConflict)
    {
        GalacticFleets::PullIn(uPlanet, uFleet);
    }
    return bConflict;
}
}

void GalacticFleets::Relink(unsigned int uPlanet, int iInvader)
{
    const unsigned int uFleets = spState ? OrbitOrder(uPlanet, spState->auOrbit, kMaxFleets) : 0;
    unsigned int uFirst = 0;
    while (uFirst < uFleets && SkipsSpaceCombat(spState->auOrbit[uFirst]))
    {
        ++uFirst;
    }
    if (uFirst == uFleets || Raiding(spState->auOrbit[uFirst]))
    {
        return;
    }
    const unsigned int uFleet = spState->auOrbit[uFirst];
    if (LinkAgain(uFleet) && !GalacticConflicts::Queued(uPlanet))
    {
        GalacticConflicts::Admit(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kProduction, iInvader, uFleet);
    }
}

void GalacticFleets::Recheck(unsigned int uFleet)
{
    const unsigned int uPlanet = Live(uFleet) ? spState->akFleets[uFleet].uPlanet : kNoPlanet;
    if (uPlanet >= GalacticSim::Planets() || SkipsSpaceCombat(uFleet) || Raiding(uFleet))
    {
        return;
    }
    const int iOwner = spState->akFleets[uFleet].iOwner;
    if (LinkAgain(uFleet) && !GalacticConflicts::Queued(uPlanet))
    {
        GalacticConflicts::Admit(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kProduction, iOwner, uFleet);
    }
}

void GalacticFleets::Service()
{
    if (!spState)
    {
        return;
    }
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        if (spState->akFleets[i].bAlive && spState->akFleets[i].bOnLeg)
        {
            spState->auOrder[uCount++] = i;
        }
    }
    std::sort(spState->auOrder, spState->auOrder + uCount, [](unsigned int uA, unsigned int uB) {
        return spState->akFleets[uA].uSerial < spState->akFleets[uB].uSerial;
    });
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (Step(spState->auOrder[i]))
        {
            Arrive(spState->auOrder[i]);
        }
    }
}

unsigned int GalacticFleets::Arrivals()
{
    return spState ? std::min(spState->uArrivals, kMaxArrivals) : 0;
}

const GalacticFleets::Arrival& GalacticFleets::ArrivalAt(unsigned int uIndex)
{
    const unsigned int uFirst = spState->uArrivals > kMaxArrivals ? spState->uArrivals - kMaxArrivals : 0;
    return spState->akArrivals[(uFirst + uIndex) % kMaxArrivals];
}

void GalacticFleets::LogSpeeds()
{
    for (unsigned int k = 0; spState && GalacticSim::Verbose() && k < spState->uAlive; ++k)
    {
        const unsigned int i = spState->auLive[k];
        EawLog("galactic speed fleet %u base %.9g", i, Speed(spState->akFleets[i]));
    }
}

namespace
{
bool Refused(const char* pcVerb, const char* pcWhy)
{
    EawLog("galactic %s refused: %s", pcVerb, pcWhy);
    return false;
}

bool InOrbit(const Fleet& kFleet)
{
    return !kFleet.bOnLeg && kFleet.uPlanet != GalacticFleets::kNoPlanet;
}

int OrbitalFleet(int iOwner, unsigned int uPlanet, unsigned int uSlot)
{
    for (unsigned int k = 0; k < spState->uAlive; ++k)
    {
        const unsigned int i = spState->auLive[k];
        const Fleet& kFleet = spState->akFleets[i];
        if (kFleet.bAlive && kFleet.uMembers > 0 && InOrbit(kFleet) && kFleet.iOwner == iOwner &&
            kFleet.uPlanet == uPlanet && kFleet.uSlot == uSlot)
        {
            return (int)i;
        }
    }
    return -1;
}

unsigned int Garrisons(unsigned int uPlanet)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uPlanet == uPlanet)
        {
            ++uCount;
        }
    }
    return uCount;
}

bool LandFriendly(unsigned int uFleet, unsigned int uPlanet)
{
    const unsigned int uLanded = Garrisons(uPlanet);
    const unsigned int uMax = GalacticFleets::GroundCapacity();
    unsigned int uRoom = uMax > uLanded ? uMax - uLanded : 0;
    bool bLanded = false;
    unsigned int u = spState->akFleets[uFleet].uHead;
    while (u != GalacticFleets::kNoFleet && uRoom > 0)
    {
        const unsigned int uNext = GalacticSim::ObjectAt(u).uNextMember;
        if (GalacticFleets::LandObject(uFleet, u, uPlanet))
        {
            --uRoom;
            bLanded = true;
        }
        u = uNext;
    }
    GalacticFleets::Sweep();
    return bLanded;
}

FocDatabase::Object CompanyTransport(FocDatabase::Object uCompany)
{
    FocDatabase::Object uTransport = FocDatabase::kNone;
    GalacticTypes::ForEachListItem(uCompany, "Company_Transport_Unit", [&](const char* pcName) {
        uTransport = TypeNamed(pcName);
        return false;
    });
    return uTransport;
}
}

bool GalacticFleets::Allied(int iA, int iB)
{
    if (iA < 0 || iB < 0 || (unsigned int)iA >= GalacticSim::Players() || (unsigned int)iB >= GalacticSim::Players())
    {
        return false;
    }
    return iA == iB || GalacticTypes::Allied(FactionOf(iA), FactionOf(iB));
}

bool GalacticFleets::MergeCmd(int iSender, int iInto, unsigned int uFrom, unsigned int uSlot)
{
    if (GalacticClock::Paused())
    {
        return Refused("merge", "paused");
    }
    if (!Live(uFrom))
    {
        return Refused("merge", "no such live source fleet");
    }
    Fleet& kFrom = spState->akFleets[uFrom];
    if (kFrom.iOwner != iSender)
    {
        return Refused("merge", "the sender does not own the source fleet");
    }
    if (!InOrbit(kFrom))
    {
        return Refused("merge", "the source fleet is not in orbit");
    }
    if (iInto < 0)
    {
        if (iInto != -1 || uSlot >= kSlots)
        {
            return Refused("merge", "no such slot");
        }
        const int iSlotFleet = OrbitalFleet(iSender, kFrom.uPlanet, uSlot);
        if (iSlotFleet == (int)uFrom)
        {
            return true;
        }
        if (iSlotFleet >= 0)
        {
            if (!Merge((unsigned int)iSlotFleet, uFrom))
            {
                return false;
            }
            Sweep();
            EawLog("galactic merge %u <- %u", (unsigned int)iSlotFleet, uFrom);
            return true;
        }
        if (!CanMoveWithoutAbility(uFrom))
        {
            return Refused("merge", "no member can move without its ability");
        }
        kFrom.uSlot = uSlot;
        EawLog("galactic merge %u -> slot %u", uFrom, uSlot);
        return true;
    }
    if (!Live((unsigned int)iInto) || (unsigned int)iInto == uFrom)
    {
        return Refused("merge", "no such live target fleet");
    }
    const Fleet& kInto = spState->akFleets[iInto];
    if (kInto.iOwner != iSender)
    {
        return Refused("merge", "the sender does not own the target fleet");
    }
    if (!InOrbit(kInto) || kInto.uPlanet != kFrom.uPlanet)
    {
        return Refused("merge", "the fleets are not in the same orbit");
    }
    if (!Merge((unsigned int)iInto, uFrom))
    {
        return false;
    }
    Sweep();
    EawLog("galactic merge %u <- %u", (unsigned int)iInto, uFrom);
    return true;
}

bool GalacticFleets::Transfer(int iSender, unsigned int uObject, int iTarget, unsigned int uSlot)
{
    if (GalacticClock::Paused())
    {
        return Refused("transfer", "paused");
    }
    if (uObject >= GalacticSim::Objects() || !GalacticSim::ObjectAt(uObject).bAlive)
    {
        return Refused("transfer", "no such live object");
    }
    if (GalacticSim::ObjectAt(uObject).iOwner != iSender)
    {
        return Refused("transfer", "the sender does not own the object");
    }
    const int iSource = FleetOf(uObject);
    if (iSource < 0 || !Live((unsigned int)iSource))
    {
        return Refused("transfer", "the object is not in a fleet");
    }
    const Fleet& kSource = spState->akFleets[iSource];
    if (kSource.iOwner != iSender)
    {
        return Refused("transfer", "the sender does not own the source fleet");
    }
    if (!InOrbit(kSource))
    {
        return Refused("transfer", "the source fleet is not in orbit");
    }
    int iInto = iTarget;
    if (iTarget >= 0)
    {
        if (!Live((unsigned int)iTarget) || iTarget == iSource)
        {
            return Refused("transfer", "no such live target fleet");
        }
        const Fleet& kTarget = spState->akFleets[iTarget];
        if (kTarget.iOwner != iSender)
        {
            return Refused("transfer", "the sender does not own the target fleet");
        }
        if (!InOrbit(kTarget) || kTarget.uPlanet != kSource.uPlanet)
        {
            return Refused("transfer", "the fleets are not in the same orbit");
        }
    }
    else
    {
        if (iTarget != -1 || uSlot >= kSlots)
        {
            return Refused("transfer", "no such slot");
        }
        iInto = OrbitalFleet(iSender, kSource.uPlanet, uSlot);
        if (iInto == iSource)
        {
            return true;
        }
        if (iInto < 0)
        {
            iInto = Create(iSender, kSource.uPlanet, uSlot);
        }
        if (iInto < 0)
        {
            return Refused("transfer", "no new fleet");
        }
    }
    Remove((unsigned int)iSource, uObject);
    Add((unsigned int)iInto, uObject);
    Sweep();
    EawLog("galactic transfer object %u fleet %d -> %d", uObject, iSource, iInto);
    return true;
}

bool GalacticFleets::ZoomMerge(int iSender, unsigned int uPlanet)
{
    if (GalacticClock::Paused())
    {
        return Refused("zoommerge", "paused");
    }
    if (!spState || uPlanet >= GalacticSim::Planets())
    {
        return Refused("zoommerge", "no such planet");
    }
    int iInto = -1;
    unsigned int uLastSeq = 0;
    for (;;)
    {
        int iNext = -1;
        for (unsigned int i = 0; i < spState->uFleets; ++i)
        {
            const Fleet& kFleet = spState->akFleets[i];
            if (kFleet.bAlive && InOrbit(kFleet) && kFleet.uPlanet == uPlanet && kFleet.iOwner == iSender &&
                kFleet.uSlot == 0 && (iInto < 0 || kFleet.uOrbitSeq > uLastSeq) &&
                (iNext < 0 || kFleet.uOrbitSeq < spState->akFleets[iNext].uOrbitSeq))
            {
                iNext = (int)i;
            }
        }
        if (iNext < 0)
        {
            break;
        }
        uLastSeq = spState->akFleets[iNext].uOrbitSeq;
        if (iInto < 0)
        {
            iInto = iNext;
        }
        else if (Merge((unsigned int)iInto, (unsigned int)iNext))
        {
            EawLog("galactic merge %u <- %u", (unsigned int)iInto, (unsigned int)iNext);
        }
    }
    Sweep();
    return true;
}

bool GalacticFleets::CanLand(unsigned int uFleet, unsigned int uPlanet)
{
    if (!Live(uFleet) || uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const Fleet& kFleet = spState->akFleets[uFleet];
    if (!SurfaceOpen(uPlanet) || !InOrbit(kFleet) || kFleet.uPlanet != uPlanet)
    {
        return false;
    }
    bool bCompany = false;
    for (unsigned int u = kFleet.uHead; u != kNoFleet && !bCompany; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        bCompany = IsTransport(kObject) && !GalacticProduction::PlanetRestricts(uPlanet, kObject.uCarries);
    }
    return bCompany;
}

bool GalacticFleets::LandObject(unsigned int uFleet, unsigned int uObject, unsigned int uPlanet, bool bTell)
{
    if (!Live(uFleet) || uObject >= GalacticSim::Objects() || uPlanet >= GalacticSim::Planets() ||
        !InOrbit(spState->akFleets[uFleet]) || spState->akFleets[uFleet].uPlanet != uPlanet ||
        FleetOf(uObject) != (int)uFleet || !GalacticSim::ObjectAt(uObject).bAlive ||
        !IsTransport(GalacticSim::ObjectAt(uObject)) ||
        GalacticProduction::PlanetRestricts(uPlanet, GalacticSim::ObjectAt(uObject).uCarries))
    {
        return false;
    }
    if (bTell)
    {
        GalacticStory::TransportLanded(uFleet, uObject, uPlanet);
    }
    Remove(uFleet, uObject);
    GalacticSim::SimObject& kLanded = GalacticSim::EditObject(uObject);
    kLanded.uType = kLanded.uCarries;
    kLanded.uCarries = FocDatabase::kNone;
    kLanded.uKind = FocCampaign::kForceGarrison;
    kLanded.uLanding = GalacticSim::NextLanding();
    kLanded.uPlanet = uPlanet;
    kLanded.uHold = kNoFleet;
    EawLog("galactic land object %u %s fleet %u planet %u", uObject, FocDatabase::Name(kLanded.uType), uFleet, uPlanet);
    return true;
}

bool GalacticFleets::LiftOff(unsigned int uObject, unsigned int uFleet)
{
    if (!Live(uFleet) || uObject >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const FocDatabase::Object uTransport = CompanyTransport(kObject.uType);
    if (!kObject.bAlive || kObject.uKind != FocCampaign::kForceGarrison || kObject.uFleet != kNoFleet ||
        kObject.uPlanet != spState->akFleets[uFleet].uPlanet || uTransport == FocDatabase::kNone)
    {
        return false;
    }
    GalacticSim::SimObject& kLift = GalacticSim::EditObject(uObject);
    kLift.uCarries = kLift.uType;
    kLift.uType = uTransport;
    kLift.uKind = FocCampaign::kForceFleet;
    kLift.uHold = kNoFleet;
    GalacticSim::DropLayout(uObject);
    Add(uFleet, uObject);
    EawLog("galactic embark object %u %s fleet %d planet %u", uObject, FocDatabase::Name(kLift.uCarries), (int)uFleet,
           kLift.uPlanet);
    return true;
}

unsigned int GalacticFleets::GroundCapacity()
{
    return FocCampaign::RuntimeGroundLimit();
}

unsigned int GalacticFleets::Landed(unsigned int uPlanet)
{
    return Garrisons(uPlanet);
}

int GalacticFleets::FirstLanded(unsigned int uPlanet, bool (*pfnCounts)(FocDatabase::Object))
{
    int iFirst = -1;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uPlanet == uPlanet &&
            kObject.uFleet == kNoFleet && kObject.iOwner >= 0 && (!pfnCounts || pfnCounts(kObject.uType)) &&
            (iFirst < 0 || kObject.uLanding < GalacticSim::ObjectAt((unsigned int)iFirst).uLanding))
        {
            iFirst = (int)i;
        }
    }
    return iFirst;
}

bool GalacticFleets::Land(int iSender, unsigned int uFleet, unsigned int uPlanet)
{
    if (GalacticClock::Paused())
    {
        return Refused("land", "paused");
    }
    if (!Live(uFleet) || uPlanet >= GalacticSim::Planets())
    {
        return Refused("land", "no such live fleet or planet");
    }
    if (spState->akFleets[uFleet].iOwner != iSender)
    {
        return Refused("land", "the sender does not own the fleet");
    }
    if (!CanLand(uFleet, uPlanet))
    {
        return Refused("land", "the fleet cannot land there");
    }
    if (!GalacticFleets::Allied(iSender, GalacticSim::Planet(uPlanet).iOwner))
    {
        if (!GalacticConflicts::Admit(uPlanet, GalacticConflicts::kLand, GalacticConflicts::kLanding, iSender, uFleet))
        {
            return Refused("land", "the invasion was not admitted");
        }
        GalacticStory::LandingOrdered(uFleet, uPlanet);
        return true;
    }
    LandFriendly(uFleet, uPlanet);
    return true;
}

bool GalacticFleets::UnitCanMove(unsigned int uObject)
{
    GalacticSim::SimObject kObject = GalacticSim::ObjectAt(uObject);
    if (kObject.uKind == FocCampaign::kForceGarrison)
    {
        kObject.uCarries = kObject.uType;
        kObject.uType = CompanyTransport(kObject.uType);
    }
    if (kObject.uType == FocDatabase::kNone)
    {
        return false;
    }
    double dLo = HUGE_VAL;
    TakeMember(kObject, dLo);
    return MemberCanWithoutAbility(kObject) && SpeedFrom(dLo, kObject.iOwner) > 0.0f;
}

int GalacticFleets::Single(int iSender, unsigned int uObject)
{
    if (!spState || uObject >= GalacticSim::Objects() || !GalacticSim::ObjectAt(uObject).bAlive ||
        GalacticSim::ObjectAt(uObject).iOwner != iSender || GalacticSim::ObjectAt(uObject).uPlanet == kNoPlanet)
    {
        return -1;
    }
    const int iSource = FleetOf(uObject);
    if (iSource >= 0 && (spState->akFleets[iSource].uMembers == 1 || !InOrbit(spState->akFleets[iSource])))
    {
        return InOrbit(spState->akFleets[iSource]) ? iSource : -1;
    }
    const int iNew = Create(iSender, GalacticSim::ObjectAt(uObject).uPlanet, 0);
    bool bPlaced = iNew >= 0;
    if (bPlaced && iSource >= 0)
    {
        Remove((unsigned int)iSource, uObject);
        Add((unsigned int)iNew, uObject);
    }
    else if (bPlaced)
    {
        bPlaced = LiftOff(uObject, (unsigned int)iNew);
    }
    Sweep();
    return bPlaced ? iNew : -1;
}

bool GalacticFleets::LandUnit(int iSender, unsigned int uObject, unsigned int uPlanet, int iLead)
{
    if (GalacticClock::Paused())
    {
        return Refused("land unit", "paused");
    }
    if (uObject >= GalacticSim::Objects() || !GalacticSim::ObjectAt(uObject).bAlive ||
        GalacticSim::ObjectAt(uObject).iOwner != iSender || uPlanet >= GalacticSim::Planets())
    {
        return Refused("land unit", "no such live object of the sender or no such planet");
    }
    const int iSource = FleetOf(uObject);
    if (iSource < 0 || !Live((unsigned int)iSource) || spState->akFleets[iSource].iOwner != iSender ||
        !InOrbit(spState->akFleets[iSource]) || spState->akFleets[iSource].uPlanet != uPlanet)
    {
        return Refused("land unit", "the object is not in an orbit fleet of the sender at the planet");
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (!CanLand((unsigned int)iSource, uPlanet) || !IsTransport(kObject) ||
        GalacticProduction::PlanetRestricts(uPlanet, kObject.uCarries))
    {
        return Refused("land unit", "the object cannot land there");
    }
    if (GalacticFleets::Allied(iSender, GalacticSim::Planet(uPlanet).iOwner))
    {
        if (Garrisons(uPlanet) >= GroundCapacity())
        {
            return Refused("land unit", "the surface is full");
        }
        LandObject((unsigned int)iSource, uObject, uPlanet);
        Sweep();
        return true;
    }
    const int iLeadFleet = iLead >= 0 && (unsigned int)iLead != uObject ? FleetOf((unsigned int)iLead) : -1;
    int iInto = -1;
    if (iLeadFleet >= 0 && iLeadFleet != iSource && Live((unsigned int)iLeadFleet) &&
        spState->akFleets[iLeadFleet].iOwner == iSender && InOrbit(spState->akFleets[iLeadFleet]) &&
        spState->akFleets[iLeadFleet].uPlanet == uPlanet)
    {
        iInto = iLeadFleet;
    }
    const bool bLead = iInto < 0;
    if (bLead)
    {
        iInto = Create(iSender, uPlanet, spState->akFleets[iSource].uSlot);
        if (iInto < 0)
        {
            return Refused("land unit", "no new fleet");
        }
    }
    Remove((unsigned int)iSource, uObject);
    Add((unsigned int)iInto, uObject);
    Sweep();
    EawLog("galactic land unit object %u fleet %d -> %d planet %u", uObject, iSource, iInto, uPlanet);
    return !bLead || Land(iSender, (unsigned int)iInto, uPlanet);
}

bool GalacticFleets::Raiding(unsigned int uFleet)
{
    if (!Live(uFleet) || spState->akFleets[uFleet].uMembers == 0)
    {
        return false;
    }
    for (unsigned int u = spState->akFleets[uFleet].uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        if (!GalacticSim::ObjectAt(u).bRaiding)
        {
            return false;
        }
    }
    return true;
}

bool GalacticFleets::RaidLanding(unsigned int uFleet, unsigned int uPlanet)
{
    const char* pcWhy = 0;
    if (!CanLand(uFleet, uPlanet))
    {
        pcWhy = "the fleet cannot land there";
    }
    else if (GalacticFleets::Allied(spState->akFleets[uFleet].iOwner, GalacticSim::Planet(uPlanet).iOwner))
    {
        if (LandFriendly(uFleet, uPlanet))
        {
            EawLog("galactic raid land %s friendly", GalacticSim::PlanetName(uPlanet));
            return true;
        }
        pcWhy = "no company landed";
    }
    else if (GalacticConflicts::Admit(uPlanet, GalacticConflicts::kLand, GalacticConflicts::kRaid,
                                      spState->akFleets[uFleet].iOwner, uFleet))
    {
        GalacticStory::LandingOrdered(uFleet, uPlanet);
        return true;
    }
    else
    {
        pcWhy = "the raid was not admitted";
    }
    EawLog("galactic raid land refused fleet %u %s: %s", uFleet, GalacticSim::PlanetName(uPlanet), pcWhy);
    if (Live(uFleet))
    {
        for (unsigned int u = spState->akFleets[uFleet].uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
        {
            GalacticSim::EditObject(u).bRaiding = false;
        }
    }
    return false;
}

bool GalacticFleets::Embark(int iSender, unsigned int uObject, int iTarget, unsigned int uSlot)
{
    if (GalacticClock::Paused())
    {
        return Refused("embark", "paused");
    }
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return Refused("embark", "no such object");
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (!kObject.bAlive || kObject.uKind != FocCampaign::kForceGarrison || kObject.uFleet != kNoFleet ||
        kObject.uPlanet >= GalacticSim::Planets())
    {
        return Refused("embark", "the object is not a landed company");
    }
    if (kObject.iOwner != iSender)
    {
        return Refused("embark", "the sender does not own the object");
    }
    const FocDatabase::Object uTransport = CompanyTransport(kObject.uType);
    if (uTransport == FocDatabase::kNone)
    {
        return Refused("embark", "the company has no transport");
    }
    const unsigned int uPlanet = kObject.uPlanet;
    int iInto = iTarget;
    bool bCreated = false;
    if (iTarget >= 0)
    {
        if (!Live((unsigned int)iTarget))
        {
            return Refused("embark", "no such live target fleet");
        }
        const Fleet& kTarget = spState->akFleets[iTarget];
        if (kTarget.iOwner != iSender)
        {
            return Refused("embark", "the sender does not own the target fleet");
        }
        if (!InOrbit(kTarget) || kTarget.uPlanet != uPlanet)
        {
            return Refused("embark", "the target fleet is not in this orbit");
        }
    }
    else
    {
        if (iTarget != -1 || uSlot >= kSlots)
        {
            return Refused("embark", "no such slot");
        }
        iInto = OrbitalFleet(iSender, uPlanet, uSlot);
        if (iInto < 0)
        {
            iInto = Create(iSender, uPlanet, uSlot);
            bCreated = iInto >= 0;
        }
        if (iInto < 0)
        {
            return Refused("embark", "no new fleet");
        }
    }
    LiftOff(uObject, (unsigned int)iInto);
    Sweep();
    if (bCreated && PotentialConflict((unsigned int)iInto, uPlanet) && !SkipsSpaceCombat((unsigned int)iInto))
    {
        PullIn(uPlanet, (unsigned int)iInto);
        GalacticConflicts::Admit(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kLiftOff, iSender,
                                 (unsigned int)iInto);
    }
    return true;
}

bool GalacticFleets::LaunchHere(int iSender, unsigned int uPlanet, int iTarget, unsigned int uSlot)
{
    if (GalacticClock::Paused())
    {
        return Refused("surface launch", "paused");
    }
    if (!spState || uPlanet >= GalacticSim::Planets() || (iTarget < 0 && (iTarget != -1 || uSlot >= kSlots)))
    {
        return Refused("surface launch", "no such planet, fleet or slot");
    }
    if (iTarget >= 0)
    {
        if (!Live((unsigned int)iTarget))
        {
            return Refused("surface launch", "no such live target fleet");
        }
        const Fleet& kTarget = spState->akFleets[iTarget];
        if (kTarget.iOwner != iSender || !InOrbit(kTarget) || kTarget.uPlanet != uPlanet)
        {
            return Refused("surface launch", "the target fleet is not the sender's fleet in this orbit");
        }
    }
    unsigned int uUnits = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uFleet == kNoFleet &&
            kObject.uPlanet == uPlanet && kObject.iOwner == iSender)
        {
            if (CompanyTransport(kObject.uType) == FocDatabase::kNone)
            {
                return Refused("surface launch", "a landed company has no transport");
            }
            ++uUnits;
        }
    }
    if (uUnits == 0)
    {
        return Refused("surface launch", "the sender has no landed company there");
    }
    const int iInto = iTarget >= 0 ? iTarget : Create(iSender, uPlanet, uSlot);
    if (iInto < 0)
    {
        return Refused("surface launch", "no new fleet");
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uFleet == kNoFleet &&
            kObject.uPlanet == uPlanet && kObject.iOwner == iSender)
        {
            LiftOff(i, (unsigned int)iInto);
        }
    }
    Sweep();
    EawLog("galactic surface launch fleet %d %s slot %u units %u%s", iInto, GalacticSim::PlanetName(uPlanet),
           spState->akFleets[iInto].uSlot, uUnits, iTarget >= 0 ? " into the fleet" : "");
    if (iTarget < 0 && PotentialConflict((unsigned int)iInto, uPlanet) && !SkipsSpaceCombat((unsigned int)iInto))
    {
        PullIn(uPlanet, (unsigned int)iInto);
        GalacticConflicts::Admit(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kLiftOff, iSender,
                                 (unsigned int)iInto);
    }
    return true;
}

bool GalacticFleets::Launch(int iSender, unsigned int uFrom, unsigned int uTo, int iSlot)
{
    if (GalacticClock::Paused())
    {
        return Refused("launch", "paused");
    }
    if (!spState || uFrom >= GalacticSim::Planets() || uTo >= GalacticSim::Planets() || uFrom == uTo ||
        iSlot < -2 || iSlot >= (int)kSlots)
    {
        return Refused("launch", "no such source, destination or slot");
    }
    const bool bLand = iSlot == -2;
    const GalacticSim::SimPlanet& kTo = GalacticSim::Planet(uTo);
    if (bLand && (kTo.bBackground || kTo.bDestroyed || !FocDatabase::GetBool(kTo.uType, "Planet_Surface_Accessible", true)))
    {
        return Refused("launch", "the destination surface is not accessible");
    }
    unsigned int uUnits = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        uUnits += kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uFleet == kNoFleet &&
                          kObject.uPlanet == uFrom && kObject.iOwner == iSender &&
                          CompanyTransport(kObject.uType) != FocDatabase::kNone
                      ? 1
                      : 0;
    }
    if (uUnits == 0)
    {
        return Refused("launch", "the sender has no landed company with a transport there");
    }
    const unsigned int uSlot = !SlotTaken(iSender, uFrom, 2) ? 2u : !SlotTaken(iSender, uFrom, 1) ? 1u : 0u;
    const int iInto = Create(iSender, uFrom, uSlot);
    if (iInto < 0)
    {
        return Refused("launch", "no new fleet");
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uFleet == kNoFleet &&
            kObject.uPlanet == uFrom && kObject.iOwner == iSender)
        {
            LiftOff(i, (unsigned int)iInto);
        }
    }
    EawLog("galactic launch fleet %d %s -> %s slot %u units %u%s", iInto, GalacticSim::PlanetName(uFrom),
           GalacticSim::PlanetName(uTo), uSlot, spState->akFleets[iInto].uMembers, bLand ? " land" : "");
    if (PotentialConflict((unsigned int)iInto, uFrom) && !SkipsSpaceCombat((unsigned int)iInto))
    {
        PullIn(uFrom, (unsigned int)iInto);
        GalacticConflicts::Admit(uFrom, GalacticConflicts::kSpace, GalacticConflicts::kLiftOff, iSender,
                                 (unsigned int)iInto);
        return true;
    }
    spState->akFleets[iInto].bLandOnArrival = bLand;
    if (GalacticPaths::Barred((unsigned int)iInto, uTo))
    {
        unsigned int u = spState->akFleets[iInto].uHead;
        while (u != kNoFleet)
        {
            const unsigned int uNext = GalacticSim::ObjectAt(u).uNextMember;
            LandObject((unsigned int)iInto, u, uFrom, false);
            u = uNext;
        }
        Sweep();
        return Refused("launch", "the destination is barred, the units land again");
    }
    return Move(iSender, (unsigned int)iInto, uTo, iSlot >= 0 ? iSlot : -1);
}

namespace
{
enum SellRule
{
    kSellDefault,
    kSellAlways,
    kSellNever
};

SellRule RuleOf(FocDatabase::Object uType)
{
    const char* pcRule = GalacticTypes::Text(uType, "Is_Sellable");
    while (*pcRule == ' ' || *pcRule == '\t')
    {
        ++pcRule;
    }
    size_t uLen = strlen(pcRule);
    while (uLen > 0 && (pcRule[uLen - 1] == ' ' || pcRule[uLen - 1] == '\t'))
    {
        --uLen;
    }
    if (uLen == 15 && _strnicmp(pcRule, "Sellable_Always", uLen) == 0)
    {
        return kSellAlways;
    }
    if (uLen == 14 && _strnicmp(pcRule, "Sellable_Never", uLen) == 0)
    {
        return kSellNever;
    }
    return kSellDefault;
}

bool NamedHero(FocDatabase::Object uType)
{
    if (FocDatabase::GetBool(uType, "Is_Named_Hero", false))
    {
        return true;
    }
    bool bHero = false;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        const FocDatabase::Object uMember = TypeNamed(pcName);
        bHero = uMember != FocDatabase::kNone && FocDatabase::GetBool(uMember, "Is_Named_Hero", false);
        return !bHero;
    });
    return bHero;
}

bool SuperCategory(FocDatabase::Object uType)
{
    bool bSuper = false;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcCategory) {
        bSuper = GalacticTypes::SameName(pcCategory, "Super");
        return !bSuper;
    });
    return bSuper;
}

bool SellPlaced(int iPlayer, const GalacticSim::SimObject& kObject)
{
    if (kObject.uFleet != kNoFleet)
    {
        return Live(kObject.uFleet) && spState->akFleets[kObject.uFleet].iOwner == iPlayer &&
               InOrbit(spState->akFleets[kObject.uFleet]);
    }
    return kObject.uKind == FocCampaign::kForceGarrison && kObject.uPlanet < GalacticSim::Planets();
}
}

bool GalacticFleets::CanSell(int iPlayer, unsigned int uObject)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (!kObject.bAlive || kObject.iOwner != iPlayer || !SellPlaced(iPlayer, kObject))
    {
        return false;
    }
    const SellRule eRule = RuleOf(kObject.uType);
    if (eRule == kSellNever ||
        (eRule == kSellDefault && (NamedHero(kObject.uType) || SuperCategory(kObject.uType))))
    {
        return false;
    }
    if (IsTransport(kObject))
    {
        const SellRule eCargo = RuleOf(kObject.uCarries);
        if (eCargo == kSellNever || (eCargo == kSellDefault && NamedHero(kObject.uCarries)))
        {
            return false;
        }
    }
    return true;
}

float GalacticFleets::SaleRefund(unsigned int uObject)
{
    if (uObject >= GalacticSim::Objects())
    {
        return 0.0f;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (kObject.fPaid > 1.0f)
    {
        return floorf(kObject.fPaid * 0.5f + 0.5f);
    }
    if (kObject.fPaid > 0.0f)
    {
        return 0.0f;
    }
    const FocDatabase::Object uPriced = IsTransport(kObject) ? kObject.uCarries : kObject.uType;
    return (float)JsMath::Trunc((double)FocDatabase::GetFloat(uPriced, "Build_Cost_Credits", 0.0f) / 2.0);
}

bool GalacticFleets::Sell(int iSender, unsigned int uObject)
{
    if (GalacticClock::Paused())
    {
        return Refused("sell", "paused");
    }
    if (!spState || uObject >= GalacticSim::Objects() || !GalacticSim::ObjectAt(uObject).bAlive)
    {
        return Refused("sell", "no such live object");
    }
    if (GalacticSim::ObjectAt(uObject).iOwner != iSender)
    {
        return Refused("sell", "the sender does not own the object");
    }
    if (!CanSell(iSender, uObject))
    {
        return Refused("sell", "the object is not sellable");
    }
    const float fRefund = SaleRefund(uObject);
    const unsigned int uFleet = GalacticSim::ObjectAt(uObject).uFleet;
    if (uFleet != kNoFleet)
    {
        Remove(uFleet, uObject);
    }
    GalacticSim::SimObject& kSold = GalacticSim::EditObject(uObject);
    GalacticSim::Retire(uObject);
    kSold.uHold = kNoFleet;
    GalacticSim::DropLayout(uObject);
    if (kSold.uKind == FocCampaign::kForceGroundStructure)
    {
        GalacticSim::RefreshGroundBase(kSold.uPlanet);
    }
    if (fRefund > 0.0f)
    {
        GalacticEconomy::AdjustCredits(iSender, fRefund);
    }
    Sweep();
    EawLog("galactic sell %u %s refund %.9g", uObject, FocDatabase::Name(kSold.uType), (double)fRefund);
    return true;
}

namespace
{
bool Orbiting(const Fleet& kFleet)
{
    return kFleet.bAlive && kFleet.uMembers > 0 && InOrbit(kFleet);
}
}

unsigned int GalacticFleets::OrbitOrder(unsigned int uPlanet, unsigned int* puOut, unsigned int uMax)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; spState && i < spState->uFleets && uCount < uMax; ++i)
    {
        if (Orbiting(spState->akFleets[i]) && spState->akFleets[i].uPlanet == uPlanet)
        {
            puOut[uCount++] = i;
        }
    }
    std::stable_sort(puOut, puOut + uCount, [](unsigned int uA, unsigned int uB) {
        return spState->akFleets[uA].uOrbitSeq < spState->akFleets[uB].uOrbitSeq;
    });
    return uCount;
}

bool GalacticFleets::Is_Planet_Under_Blockade(unsigned int uPlanet)
{
    const unsigned int uFleets =
        spState && uPlanet < GalacticSim::Planets() ? OrbitOrder(uPlanet, spState->auOrbit, kMaxFleets) : 0;
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        if (!SkipsSpaceCombat(spState->auOrbit[f]))
        {
            return !Allied(At(spState->auOrbit[f]).iOwner, GalacticSim::Planet(uPlanet).iOwner);
        }
    }
    return false;
}

void GalacticFleets::NoteOrbits()
{
    if (!spState)
    {
        return;
    }
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets && p < FocCampaign::kMaxPlanets; ++p)
    {
        const unsigned int uCount = OrbitOrder(p, spState->auOrbit, kMaxFleets);
        unsigned int uHash = 2166136261u ^ uCount;
        for (unsigned int i = 0; i < uCount; ++i)
        {
            uHash = (uHash ^ spState->auOrbit[i]) * 16777619u;
            uHash = (uHash ^ spState->akFleets[spState->auOrbit[i]].uMembers) * 16777619u;
        }
        if (spState->bOrbitsNoted && spState->auOrbitHash[p] == uHash)
        {
            continue;
        }
        spState->auOrbitHash[p] = uHash;
        spState->uOrbitSerial += spState->bOrbitsNoted ? 1u : 0u;
        if (!GalacticSim::Verbose())
        {
            continue;
        }
        char acList[512];
        unsigned int uUsed = 0;
        unsigned int uShown = 0;
        acList[0] = 0;
        for (; uShown < uCount && uUsed + 12 < sizeof(acList); ++uShown)
        {
            uUsed += (unsigned int)snprintf(acList + uUsed, sizeof(acList) - uUsed, " %u", spState->auOrbit[uShown]);
        }
        EawLog("galactic orbit %s frame %u:%s%s", GalacticSim::PlanetName(p), GalacticClock::ModeFrame(),
               uCount ? acList : " none", uShown < uCount ? " ..." : "");
    }
    spState->bOrbitsNoted = true;
}

unsigned int GalacticFleets::OrbitSerial()
{
    return spState ? spState->uOrbitSerial : 0;
}

namespace
{
GalacticAutoResolve::Mask ConstantMask(const char* pcTag)
{
    GalacticAutoResolve::Mask uMask = 0;
    char acToken[256];
    const char* p = FocDatabase::Get(FocDatabase::TheConstants(), pcTag);
    while (p && (p = FocNumbers::NextToken(p, " \t\r\n,|", acToken, sizeof(acToken))) != 0)
    {
        uMask |= acToken[0] ? GalacticAutoResolve::CategoryMask(acToken) : 0;
    }
    return uMask;
}

bool OwnCategories(FocDatabase::Object uType, GalacticAutoResolve::Mask* puMask)
{
    bool bNamed = false;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcName) {
        bNamed = true;
        *puMask |= GalacticAutoResolve::CategoryMask(pcName);
        return true;
    });
    return bNamed;
}

bool AnyHero(FocDatabase::Object uType)
{
    return FocDatabase::GetBool(uType, "Is_Named_Hero", false) || FocDatabase::GetBool(uType, "Is_Generic_Hero", false);
}

void Describe(FocDatabase::Object uCompany, GalacticAutoResolve::Mask* puMask, bool* pbHero)
{
    *puMask = 0;
    const bool bNamed = OwnCategories(uCompany, puMask);
    bool bFirst = true;
    bool bHero = AnyHero(uCompany);
    GalacticTypes::ForEachListItem(uCompany, "Company_Units", [&](const char* pcName) {
        const FocDatabase::Object uMember = TypeNamed(pcName);
        if (uMember == FocDatabase::kNone)
        {
            return true;
        }
        if (bFirst && !bNamed)
        {
            OwnCategories(uMember, puMask);
        }
        bFirst = false;
        bHero = bHero || AnyHero(uMember);
        return true;
    });
    *pbHero = bHero;
}
}

bool GalacticFleets::IsRaidForce(unsigned int uFleet)
{
    if (!Live(uFleet))
    {
        return false;
    }
    const Fleet& kFleet = spState->akFleets[uFleet];
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    char acRequired[64];
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Raid_Force_Required_Faction"), acRequired, sizeof(acRequired));
    const FocDatabase::Object uFaction = FactionOf(kFleet.iOwner);
    if (acRequired[0] && (uFaction == FocDatabase::kNone || !GalacticTypes::SameName(FocDatabase::Name(uFaction), acRequired)))
    {
        return false;
    }
    const GalacticAutoResolve::Mask uLimited = ConstantMask("Raid_Force_Limited_Object_Category_Mask");
    const GalacticAutoResolve::Mask uFree = ConstantMask("Raid_Force_Free_Object_Category_Mask");
    const float fMaxLimited = FocDatabase::GetFloat(uConstants, "Raid_Force_Max_Limited_Objects", 0.0f);
    const float fMaxHeroes = FocDatabase::GetFloat(uConstants, "Raid_Force_Max_Heros", 0.0f);
    unsigned int uUnits = 0;
    unsigned int uHeroes = 0;
    unsigned int uCount = 0;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (!kObject.bAlive)
        {
            continue;
        }
        ++uUnits;
        if (!IsTransport(kObject))
        {
            return false;
        }
        GalacticAutoResolve::Mask uMask = 0;
        bool bHero = false;
        Describe(kObject.uCarries, &uMask, &bHero);
        if (bHero && (float)++uHeroes > fMaxHeroes)
        {
            return false;
        }
        if ((uMask & uFree) != 0)
        {
            continue;
        }
        if ((uMask & uLimited) == 0 || (float)++uCount > fMaxLimited)
        {
            return false;
        }
    }
    return uUnits != 0 && uCount != 0;
}

bool GalacticFleets::RaidCapable(unsigned int uFleet, unsigned int uPlanet)
{
    if (!Live(uFleet) || uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const Fleet& kFleet = spState->akFleets[uFleet];
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.bDestroyed ||
        !FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true) || kFleet.uPlanet == uPlanet ||
        !IsRaidForce(uFleet))
    {
        return false;
    }
    if (kPlanet.iOwner >= 0 && GalacticFleets::Allied(kFleet.iOwner, kPlanet.iOwner))
    {
        return false;
    }
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.bAlive && IsTransport(kObject) && GalacticProduction::PlanetRestricts(uPlanet, kObject.uCarries))
        {
            return false;
        }
    }
    return true;
}

bool GalacticFleets::Raid(int iSender, unsigned int uFleet, unsigned int uPlanet)
{
    const char* pcWhy = 0;
    if (GalacticClock::Paused())
    {
        pcWhy = "paused";
    }
    else if (!Live(uFleet))
    {
        pcWhy = "no such live fleet";
    }
    else if (iSender != spState->akFleets[uFleet].iOwner)
    {
        pcWhy = "the sender does not own the fleet";
    }
    else if (!IsRaidForce(uFleet))
    {
        pcWhy = "not a raid force";
    }
    else if (!RaidCapable(uFleet, uPlanet))
    {
        pcWhy = "the planet cannot be raided";
    }
    if (pcWhy)
    {
        EawLog("galactic raid refused fleet %u: %s", uFleet, pcWhy);
        return false;
    }
    if (!Move(iSender, uFleet, uPlanet, -1))
    {
        EawLog("galactic raid refused fleet %u: the move was refused", uFleet);
        return false;
    }
    Set_Raid_Destination_Planet(uFleet, uPlanet);
    EawLog("galactic raid order fleet %u %s", uFleet, GalacticSim::PlanetName(uPlanet));
    return true;
}
