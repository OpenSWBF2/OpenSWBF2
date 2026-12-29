#include "EawFL/GalacticFleets.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using GalacticFleets::Fleet;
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
    GalacticFleets::Pending akPending[GalacticFleets::kMaxPending];
    unsigned int uPending;
    unsigned int auOrbit[GalacticFleets::kMaxFleets];
    unsigned int auOrbitHash[FocCampaign::kMaxPlanets];
    unsigned int uOrbitSerial;
    bool bOrbitsNoted;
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

void Append(Fleet& kFleet, GalacticSim::SimObject& kObject)
{
    kObject.uFleet = (unsigned int)(&kFleet - spState->akFleets);
    kObject.uPrevMember = kFleet.uTail;
    kObject.uNextMember = kNoFleet;
    if (kFleet.uTail != kNoFleet)
    {
        GalacticSim::EditObject(kFleet.uTail).uNextMember = kObject.uSerial;
    }
    else
    {
        kFleet.uHead = kObject.uSerial;
    }
    kFleet.uTail = kObject.uSerial;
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

bool Finite(double d)
{
    return d == d && d - d == 0.0;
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

float Speed(const Fleet& kFleet)
{
    double dLo = HUGE_VAL;
    for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.uHold != kNoFleet || spState->abLeft[u])
        {
            continue;
        }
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
    const double d = (dLo == HUGE_VAL ? 0.0 : dLo) *
                     DataFactor(FactionOf(kFleet.iOwner), "Hyperspace_Speed_Factor", 0.07f) *
                     DataFactor(FocDatabase::TheConstants(), "Object_Max_Speed_Multiplier_Galactic", 5.0f);
    return Finite(d) && d > 0.0 && d <= FLT_MAX ? (float)d : 0.0f;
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
        GalacticSim::EditObject(u).uPlanet = uPlanet;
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
            Append(spState->akFleets[iLeft], GalacticSim::EditObject(u));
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

bool CanWithoutAbility(FocDatabase::Object uType)
{
    return uType != FocDatabase::kNone && FocDatabase::GetBool(uType, "Can_Hyperspace_Without_Activating_Ability", true);
}

bool EnemyPlayers(int iA, int iB)
{
    const FocDatabase::Object uA = FactionOf(iA);
    const FocDatabase::Object uB = FactionOf(iB);
    if (uA == FocDatabase::kNone || uB == FocDatabase::kNone || uA == uB ||
        FocDatabase::GetBool(uA, "Is_Neutral", false) || FocDatabase::GetBool(uB, "Is_Neutral", false))
    {
        return false;
    }
    bool bFound = false;
    GalacticTypes::ForEachListItem(uA, "Enemies", [&](const char* pcItem) {
        bFound = GalacticTypes::SameName(pcItem, FocDatabase::Name(uB));
        return !bFound;
    });
    return bFound;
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

void Stop(unsigned int uFleet, unsigned int uPlanet, unsigned int uSlot)
{
    Fleet& kFleet = spState->akFleets[uFleet];
    kFleet.uPath = 0;
    kFleet.uHop = 0;
    kFleet.iDest = -1;
    kFleet.iDestinationSlot = -1;
    GalacticFleets::LinkOrbit(uFleet, uPlanet, uSlot);
    SetMembersPlanet(kFleet, uPlanet);
    ClearMarks(kFleet);
    EawLog("galactic event movement_finished fleet %u", uFleet);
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

int GalacticFleets::Create(int iOwner, unsigned int uPlanet, unsigned int uSlot)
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
    kFleet.uHead = kNoFleet;
    kFleet.uTail = kNoFleet;
    spState->auLive[spState->uAlive++] = uIndex;
    if (spState->uAlive > spState->uPeak)
    {
        spState->uPeak = spState->uAlive;
    }
    LinkOrbit(uIndex, uPlanet, uSlot);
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
    Append(spState->akFleets[uFleet], kObject);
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
        GalacticSim::SimObject& kObject = GalacticSim::EditObject(kFrom.uTail);
        Unlink(kFrom, kObject);
        Append(kInto, kObject);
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

int GalacticFleets::Created(unsigned int uObject)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return -1;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const int iFleet = Create(kObject.iOwner, kObject.uPlanet, (unsigned int)CreationSlot(kObject.iOwner, kObject.uPlanet));
    if (iFleet < 0)
    {
        return -1;
    }
    if (!Add((unsigned int)iFleet, uObject))
    {
        Sweep();
        return -1;
    }
    return iFleet;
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

int GalacticFleets::CreationSlot(int iOwner, unsigned int uPlanet)
{
    if (!SlotTaken(iOwner, uPlanet, 1))
    {
        return 1;
    }
    if (!SlotTaken(iOwner, uPlanet, 2))
    {
        return 2;
    }
    return 0;
}

void GalacticFleets::LinkOrbit(unsigned int uFleet, unsigned int uPlanet, unsigned int uSlot)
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
        GalacticSim::Start().akPlanets[uA].iCorruption != -1 && GalacticSim::Start().akPlanets[uB].iCorruption != -1)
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
            Stop(uFleet, uA, (unsigned int)CreationSlot(kFleet.iOwner, uA));
            GalacticSim::Emit("arrive");
        }
        return false;
    }
    BeginLeg(kFleet, uA, uB, afStart, afEnd, afDir, fSpeed);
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
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        bool bCan = false;
        if (IsTransport(kObject))
        {
            bCan = CanWithoutAbility(kObject.uCarries);
        }
        else if (IsSquadron(kObject.uType))
        {
            GalacticTypes::ForEachListItem(kObject.uType, "Squadron_Units", [&](const char* pcName) {
                bCan = CanWithoutAbility(TypeNamed(pcName));
                return !bCan;
            });
        }
        else
        {
            bCan = CanWithoutAbility(kObject.uType);
        }
        if (bCan)
        {
            return true;
        }
    }
    return false;
}

bool GalacticFleets::Move(int iSender, unsigned int uFleet, unsigned int uTo, int iSlot)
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
    if (kFleet.bOnLeg || kFleet.uPlanet == kNoPlanet)
    {
        return Refuse(uFleet, "the fleet is on a leg");
    }
    if (uTo >= GalacticSim::Planets() || uTo == kFleet.uPlanet)
    {
        return Refuse(uFleet, "no such destination or the fleet's own planet");
    }
    if (iSlot < -1 || iSlot >= (int)kSlots)
    {
        return Refuse(uFleet, "no such slot");
    }
    if (!CanMoveWithoutAbility(uFleet))
    {
        return Refuse(uFleet, "no member can hyperspace without its ability");
    }
    if (GalacticPaths::Barred(uFleet, uTo))
    {
        return Refuse(uFleet, "the destination is barred");
    }
    unsigned int auPath[kMaxPath];
    const unsigned int uPath = GalacticPaths::HumanPath(uFleet, uTo, auPath, kMaxPath);
    if (uPath < 2)
    {
        return Refuse(uFleet, "no path");
    }
    const unsigned int uPacked = PackPlan(kFleet);
    if (Speed(kFleet) <= 0.0f)
    {
        ClearMarks(kFleet);
        return Refuse(uFleet, "base speed 0");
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
        return Refuse(uFleet, "no finite leg");
    }
    const unsigned int uFrom = kFleet.uPlanet;
    const int iLeft = LeaveBehind(uFleet);
    if (iLeft == -2)
    {
        ClearMarks(kFleet);
        return Refuse(uFleet, "no room for the fleet left behind");
    }
    memcpy(kFleet.auPath, auPath, uPath * sizeof(auPath[0]));
    kFleet.uPath = uPath;
    kFleet.uHop = 0;
    kFleet.iDest = (int)uTo;
    kFleet.iDepartSlot = (int)kFleet.uSlot;
    kFleet.iDestinationSlot = iSlot;
    BeginLeg(kFleet, auPath[0], auPath[1], afStart, afEnd, afDir, fSpeed);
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
    return true;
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
        LinkOrbit(uFleet, kFleet.uTo, (unsigned int)CreationSlot(kFleet.iOwner, kFleet.uTo));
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
    const FocDatabase::Object uFaction = FactionOf(kFleet.iOwner);
    const bool bBenefits =
        uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
    const bool bSkip = SkipsSpaceCombat(uFleet);
    if (PotentialConflict(uFleet, uPlanet) && !bSkip && (bFinal || !bBenefits))
    {
        Stop(uFleet, uPlanet, ArrivalSlot(kFleet, uPlanet));
        PullIn(uPlanet, uFleet);
        if (spState->uPending >= kMaxPending)
        {
            EawLog("galactic pending conflict refused %s fleet %u frame %u: the pending table is full (%u)",
                   GalacticSim::PlanetName(uPlanet), uFleet, uFrame, kMaxPending);
        }
        else
        {
            GalacticFleets::Pending& kPending = spState->akPending[spState->uPending++];
            kPending.uPlanet = uPlanet;
            kPending.uFleet = uFleet;
            kPending.uSerial = kFleet.uSerial;
            kPending.uFrame = uFrame;
            EawLog("galactic pending conflict %s fleet %u frame %u", GalacticSim::PlanetName(uPlanet), uFleet, uFrame);
        }
        GalacticSim::Emit("arrive");
        return;
    }
    if (!bFinal)
    {
        ++kFleet.uHop;
        StartLeg(uFleet, uPlanet, kFleet.auPath[kFleet.uHop + 1]);
        return;
    }
    const int iRequested = kFleet.iDestinationSlot;
    Stop(uFleet, uPlanet, iRequested >= 0 ? (unsigned int)iRequested : ArrivalSlot(kFleet, uPlanet));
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
    GalacticSim::Emit("arrive");
}

bool GalacticFleets::SkipsSpaceCombat(unsigned int uFleet)
{
    return GalacticPaths::AllStealth(uFleet);
}

bool GalacticFleets::Enemies(int iA, int iB)
{
    return EnemyPlayers(iA, iB);
}

bool GalacticFleets::PotentialConflict(unsigned int uFleet, unsigned int uPlanet)
{
    if (!Live(uFleet) || uPlanet >= GalacticSim::Planets())
    {
        return false;
    }
    const int iOwner = spState->akFleets[uFleet].iOwner;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.iStationLevel > 0 &&
        EnemyPlayers(kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner, iOwner))
    {
        return true;
    }
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        const Fleet& kOther = spState->akFleets[i];
        if (i != uFleet && kOther.bAlive && kOther.uMembers > 0 && !kOther.bOnLeg && kOther.uPlanet == uPlanet &&
            !GalacticPaths::AllStealth(i) && EnemyPlayers(iOwner, kOther.iOwner))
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
            (kOther.iOwner != iAttacker && kOther.iOwner != iDefender) || kOther.auPath[kOther.uPath - 1] != uPlanet ||
            kOther.auPath[kOther.uHop + 1] != uPlanet)
        {
            continue;
        }
        EawLog("galactic pull in fleet %u %s by fleet %u frame %u", i, GalacticSim::PlanetName(uPlanet), uArriving,
               GalacticClock::ModeFrame());
        Stop(i, uPlanet, ArrivalSlot(kOther, uPlanet));
    }
}

unsigned int GalacticFleets::Pendings()
{
    return spState ? spState->uPending : 0;
}

const GalacticFleets::Pending& GalacticFleets::PendingAt(unsigned int uIndex)
{
    return spState->akPending[uIndex < kMaxPending ? uIndex : 0];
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
        return spState->akFleets[uA].uSerial > spState->akFleets[uB].uSerial;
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

bool AlliedPlayers(int iA, int iB)
{
    if (iA < 0 || iB < 0 || (unsigned int)iA >= GalacticSim::Players() || (unsigned int)iB >= GalacticSim::Players())
    {
        return false;
    }
    return iA == iB || GalacticTypes::Allied(FactionOf(iA), FactionOf(iB));
}

bool HostilePlayers(int iA, int iB)
{
    return iB >= 0 && !AlliedPlayers(iA, iB);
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
        LinkOrbit(uFrom, kFrom.uPlanet, uSlot);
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
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || !AlliedPlayers(kFleet.iOwner, kPlanet.iOwner) ||
        !FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true) || !InOrbit(kFleet) ||
        kFleet.uPlanet != uPlanet)
    {
        return false;
    }
    bool bCompany = false;
    for (unsigned int u = kFleet.uHead; u != kNoFleet && !bCompany; u = GalacticSim::ObjectAt(u).uNextMember)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        bCompany = IsTransport(kObject) && !GalacticProduction::PlanetRestricts(uPlanet, kObject.uCarries);
    }
    if (!bCompany)
    {
        return false;
    }
    if (GalacticPaths::AllStealth(uFleet))
    {
        return true;
    }
    if (kPlanet.iStationLevel > 0 && kPlanet.uStation != FocDatabase::kNone &&
        HostilePlayers(kFleet.iOwner, kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner))
    {
        return false;
    }
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        const Fleet& kOther = spState->akFleets[i];
        if (i != uFleet && kOther.bAlive && kOther.uMembers > 0 && InOrbit(kOther) && kOther.uPlanet == uPlanet &&
            !GalacticPaths::AllStealth(i) && HostilePlayers(kFleet.iOwner, kOther.iOwner))
        {
            return false;
        }
    }
    return true;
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
    if (!AlliedPlayers(iSender, GalacticSim::Planet(uPlanet).iOwner))
    {
        return Refused("land", "hostile landing is Phase 84");
    }
    if (!CanLand(uFleet, uPlanet))
    {
        return Refused("land", "the fleet cannot land there");
    }
    const float fMax = FocDatabase::GetFloat(FocDatabase::TheConstants(), "Max_Ground_Forces_On_Planet", 10.0f);
    const unsigned int uMax = !(fMax > 0.0f) ? 0u : fMax >= 4294967040.0f ? 0xFFFFFFFFu : (unsigned int)fMax;
    const unsigned int uLanded = Garrisons(uPlanet);
    unsigned int uRoom = uMax > uLanded ? uMax - uLanded : 0;
    unsigned int u = spState->akFleets[uFleet].uHead;
    while (u != kNoFleet && uRoom > 0)
    {
        const unsigned int uNext = GalacticSim::ObjectAt(u).uNextMember;
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (IsTransport(kObject) && !GalacticProduction::PlanetRestricts(uPlanet, kObject.uCarries))
        {
            Remove(uFleet, u);
            GalacticSim::SimObject& kLanded = GalacticSim::EditObject(u);
            kLanded.uType = kLanded.uCarries;
            kLanded.uCarries = FocDatabase::kNone;
            kLanded.uKind = FocCampaign::kForceGarrison;
            kLanded.uPlanet = uPlanet;
            kLanded.uHold = kNoFleet;
            --uRoom;
            EawLog("galactic land object %u %s fleet %u planet %u", u, FocDatabase::Name(kLanded.uType), uFleet,
                   uPlanet);
        }
        u = uNext;
    }
    Sweep();
    return true;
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
        }
        if (iInto < 0)
        {
            return Refused("embark", "no new fleet");
        }
    }
    GalacticSim::SimObject& kLift = GalacticSim::EditObject(uObject);
    kLift.uCarries = kLift.uType;
    kLift.uType = uTransport;
    kLift.uKind = FocCampaign::kForceFleet;
    kLift.uHold = kNoFleet;
    Add((unsigned int)iInto, uObject);
    Sweep();
    EawLog("galactic embark object %u %s fleet %d planet %u", uObject, FocDatabase::Name(kLift.uCarries), iInto,
           uPlanet);
    return true;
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
    kSold.bAlive = false;
    kSold.uHold = kNoFleet;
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
struct See
{
    const char* pcTag;
    unsigned int uBits;
};

const See kakSees[] = {
    {"See_Base_Levels", 0x6u},
    {"See_Credit_Income", 0x8u},
    {"See_Credit_Income_Breakdown", 0x8000u},
    {"See_Num_Fleets", 0x30u},
    {"See_Most_Powerful_Ship", 0x10000u},
    {"See_Fleet_Contents", 0x40u},
    {"See_Num_Ground_Companies", 0x80u},
    {"See_Ground_Company_Contents", 0x100u},
    {"See_Special_Structures", 0x200u},
    {"See_Political_Control", 0x400u},
    {"See_Political_Control_Breakdown", 0x800u},
    {"See_Current_Production", 0x1000u},
    {"See_Minor_Stealth_Heroes", 0x2000u},
    {"See_Major_Stealth_Heroes", 0x4000u},
    {"See_Force_Sensitive_Heroes", 0x20000u},
    {"See_Super_Weapons", 0x40000u},
};

const unsigned int kSees = sizeof(kakSees) / sizeof(kakSees[0]);
const unsigned int kaauNeeds[][2] = {{4, 3}, {5, 3}, {7, 6}, {10, 9}, {2, 1}};
const unsigned int kMaxSpyDepth = 8;

bool Yes(const char* pcValue)
{
    return pcValue && (GalacticTypes::SameName(pcValue, "yes") || GalacticTypes::SameName(pcValue, "true") ||
                       GalacticTypes::SameName(pcValue, "1"));
}

bool NotNo(const char* pcValue)
{
    const char* const pcText = pcValue ? pcValue : "";
    return !(GalacticTypes::SameName(pcText, "no") || GalacticTypes::SameName(pcText, "false") ||
             GalacticTypes::SameName(pcText, "0"));
}

unsigned int AbilityMask(FocDatabase::Node uAbility)
{
    bool abOn[kSees];
    for (unsigned int i = 0; i < kSees; ++i)
    {
        abOn[i] = Yes(GalacticTypes::NodeValue(uAbility, kakSees[i].pcTag));
    }
    for (unsigned int i = 0; i < sizeof(kaauNeeds) / sizeof(kaauNeeds[0]); ++i)
    {
        abOn[kaauNeeds[i][1]] = abOn[kaauNeeds[i][1]] || abOn[kaauNeeds[i][0]];
    }
    unsigned int uMask = 0;
    for (unsigned int i = 0; i < kSees; ++i)
    {
        uMask |= abOn[i] ? kakSees[i].uBits : 0u;
    }
    return uMask;
}

bool Reaches(unsigned int uOrigin, unsigned int uPlanet, float fRange)
{
    if (fRange <= 0.0f)
    {
        return uOrigin == uPlanet;
    }
    const FocCampaign::Planet& kTarget = GalacticSim::Start().akPlanets[uPlanet];
    const FocCampaign::Planet& kFrom = GalacticSim::Start().akPlanets[uOrigin];
    double dSum = 0.0;
    for (unsigned int i = 0; i < 3; ++i)
    {
        const double dDelta = (double)kTarget.afPos[i] - (double)kFrom.afPos[i];
        dSum += dDelta * dDelta;
    }
    return !kTarget.bBackground && dSum < (double)fRange * (double)fRange;
}

void GrantSpies(FocDatabase::Object uType, unsigned int uOrigin, unsigned int uPlanet, unsigned int uDepth,
                unsigned int& uMask)
{
    if (uType == FocDatabase::kNone)
    {
        return;
    }
    const float fRange = FocDatabase::GetFloat(uType, "Galactic_Influence_Range", 0.0f);
    GalacticTypes::ForEachOwnAbility(uType, "System_Spy_Ability", [&](FocDatabase::Node uAbility) {
        const char* const pcStyle = GalacticTypes::NodeValue(uAbility, "Activation_Style");
        if (!NotNo(GalacticTypes::NodeValue(uAbility, "Initially_Enabled")) || !pcStyle ||
            !GalacticTypes::SameName(pcStyle, "Galactic_Automatic") ||
            GalacticTypes::NodeFloat(uAbility, "Duration_In_Secs", 30.0f) >= 0.0f)
        {
            return;
        }
        const unsigned int uBits = AbilityMask(uAbility);
        if (uBits && Reaches(uOrigin, uPlanet, fRange))
        {
            uMask |= uBits;
        }
    });
    if (uDepth >= kMaxSpyDepth)
    {
        return;
    }
    const auto fnMember = [&](const char* pcName) {
        const FocDatabase::Object uChild = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        if (uChild != FocDatabase::kNone && uChild != uType)
        {
            GrantSpies(uChild, uOrigin, uPlanet, uDepth + 1, uMask);
        }
        return true;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
}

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

bool GalacticFleets::OwnerKnown(const FocCampaign::Start& kStart, unsigned int uPlanet, int iViewer,
                                const char* pcOwner)
{
    if (FocCampaign::OwnerKnown(kStart, uPlanet, pcOwner))
    {
        return true;
    }
    if (!spState || iViewer < 0 || uPlanet >= kStart.uPlanets ||
        FocDatabase::GetBool(kStart.akPlanets[uPlanet].uType, "Planet_Groundbase_Stealth", false))
    {
        return false;
    }
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        const Fleet& kFleet = spState->akFleets[i];
        if (Orbiting(kFleet) && kFleet.uPlanet == uPlanet && kFleet.iOwner == iViewer)
        {
            return true;
        }
    }
    return false;
}

unsigned int GalacticFleets::SpyMask(unsigned int uPlanet, int iViewer)
{
    unsigned int uMask = 0;
    if (!spState || iViewer < 0 || uPlanet >= GalacticSim::Planets())
    {
        return 0;
    }
    for (unsigned int i = 0; i < spState->uFleets; ++i)
    {
        const Fleet& kFleet = spState->akFleets[i];
        if (!Orbiting(kFleet) || kFleet.iOwner != iViewer || kFleet.uPlanet >= GalacticSim::Planets())
        {
            continue;
        }
        for (unsigned int u = kFleet.uHead; u != kNoFleet; u = GalacticSim::ObjectAt(u).uNextMember)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            if (kObject.bAlive)
            {
                GrantSpies(kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType, kFleet.uPlanet,
                           uPlanet, 0, uMask);
            }
        }
    }
    return uMask;
}
