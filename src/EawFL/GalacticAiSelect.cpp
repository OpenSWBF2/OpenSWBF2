#include "EawFL/GalacticAiSelect.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBudget.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

using namespace GalacticAiSelect;
using FocDatabase::Object;
using JsMath::Fround;

namespace
{
typedef GalacticAutoResolve::Mask Mask;
typedef GalacticAiData::Plan Plan;
typedef GalacticAiData::Force Force;
typedef GalacticAiData::Team Team;

const Object kNoType = FocDatabase::kNone;
const unsigned int kNone = 0xFFFFFFFFu;
using GalacticAi::kMaxContrastRows;
const unsigned int kSpawnLevels = 6;
const unsigned int kThreatUnit = 100;
const int kMaxTech = 5;
const float kRejected = 1.0e18f;
const float kUnknown = -1.0f;
const float kEvenSeconds = 0.0001f;
const float kSpreadSeconds = 120.0f;

enum Stage
{
    kFreeStage,
    kTechStage,
    kTeamStage,
    kProductionStage,
    kTerrainStage,
    kContrastStage,
    kStages
};

struct Facts
{
    bool bKnown;
    bool bStation;
    bool bBase;
    bool bStructure;
    bool bCompany;
    bool bGround;
    bool bFallbackGround;
    bool bSpecial;
    bool bHero;
    bool bLobs;
    bool bScript;
    bool bMagic;
    float fCost;
    float fBuild;
    float fSpeed;
    float fPower;
    int iTech;
    int iGround;
    int iStar;
    Object uCounted;
    Object uTransport;
};

struct Survival
{
    unsigned int uSurvived;
    unsigned int uTotal;
};

struct Carrier
{
    Object uSpawned;
    Object uCarrier;
    unsigned int uLevel;
};

struct Slot
{
    unsigned int uForce;
    unsigned int uTeam;
    int iCount;
    float fCost;
};

struct Entry
{
    unsigned short usProposal;
    unsigned short usSlot;
};

struct Producer
{
    unsigned int uPlanet;
    float fBuild;
    float fTravel;
    float fLevel;
};

struct Brought
{
    Object uType;
    unsigned int uRow;
    double dTerrain;
};

struct FreeUnit
{
    unsigned int uObject;
    float fCost;
    unsigned int uNext;
};

struct ContrastRow
{
    bool bGround;
    int iCategory;
    double dTarget;
    double dCurrent;
};

struct Pick
{
    Object uType;
    int iObject;
    bool bPlaced;
    unsigned int uRow;
    double dTerrain;
    unsigned int uSite;
};

struct Place
{
    unsigned int uSlot;
    unsigned int uPick;
};

struct Proposal
{
    Object uType;
    unsigned int uFirst;
    unsigned int uCount;
    unsigned int uStart;
    unsigned int uProducer;
    unsigned int uProducers;
    unsigned int uBrought;
    unsigned int uBroughtCount;
    unsigned int uFree;
    unsigned int uLastFree;
    unsigned int uSelected;
    unsigned int uSlot;
    unsigned int uRow;
    int iInstances;
    float fProduction;
    float fTargetCost;
    float fTargetBuild;
    float afStage[kStages];
    double dTerrain;
    bool bJoinsMain;
    bool bJoinsEscort;
    bool bTargetQuote;
    bool bTerrain;
    bool bErased;
    bool bRejected;
    bool abMatches[GalacticAiForces::kLayers];
};

struct Work
{
    Slot akSlots[kMaxSlots];
    Proposal akProposals[kMaxProposals];
    Entry akEntries[kMaxEntries];
    Producer akProducers[kMaxProducers];
    Brought akBrought[kMaxBrought];
    FreeUnit akFree[GalacticSim::kMaxObjects];
    ContrastRow akRows[kMaxContrastRows];
    Pick akPicks[GalacticAi::kMaxUnits];
    Place akPlaces[kMaxPlaces];
    int aiForceSize[GalacticAiData::kMaxForces];
    float afForcePower[GalacticAiData::kMaxForces];
    Mask auForceMask[GalacticAiData::kMaxForces];
    unsigned int auStages[GalacticAiData::kMaxForces];
    float aafRoute[GalacticAiData::kMaxForces][FocCampaign::kMaxPlanets];
    float aafQueue[FocCampaign::kMaxPlanets][GalacticProduction::kDomains];
    unsigned int uSlots;
    unsigned int uProposals;
    unsigned int uEntries;
    unsigned int uProducers;
    unsigned int uBrought;
    unsigned int uFree;
    unsigned int uRows;
    unsigned int uPicks;
    unsigned int uPlaces;
    int iPlayer;
    int iTarget;
    const Plan* pPlan;
    GalacticAiData::Reach eReach;
    bool bHeroes;
    bool bTwoSides;
    bool abAttempted[GalacticAiForces::kLayers];
    double adBrought[kMaxContrastRows];
    Brought akGarrison[kMaxBrought];
    unsigned int uGarrison;
    float afBonus[GalacticAutoResolve::kBonusBits];
    bool bBringing;
    float fThreshold;
    float fMaxPath;
    float fCash;
    float fIncome;
    float fLimit;
    float fBudget;
    float fSeconds;
    float fLongestQueue;
    float fStructures;
    float fCost;
    float fCurrentCost;
    float fTargetBudget;
    int aiStructureRoom[GalacticProduction::kDomains];
};

struct RouteQuery
{
    int iPlayer;
    unsigned int uExempt;
};

struct Planned
{
    Object uType;
    unsigned int uGoal;
    bool bIgnored;
};

struct PotentialQueue
{
    Planned* pItems;
    unsigned int uCount;
    unsigned int uRoom;
};

struct State
{
    unsigned int uTypes;
    Facts* pFacts;
    unsigned short* pusProposal;
    Survival* pSurvivals;
    Carrier* pCarriers;
    unsigned int uCarriers;
    Hold akHolds[GalacticSim::kMaxObjects];
    PotentialQueue aakPotential[FocCampaign::kMaxPlanets][GalacticProduction::kDomains];
    bool bLogged;
    GalacticAiSelect::Peaks kPeaks;
    Work kWork;
};

State* spState;

void Add_Potential_Queue_Item(PotentialQueue& q, Object uType, unsigned int uGoal)
{
    unsigned int i = 0;
    while (i < q.uCount && q.pItems[i].uType != kNoType)
    {
        ++i;
    }
    if (i == q.uRoom)
    {
        const unsigned int uRoom = q.uRoom ? q.uRoom * 2 : 16;
        Planned* const pItems = (Planned*)EawAlloc(uRoom * sizeof(Planned));
        if (!pItems)
        {
            return;
        }
        std::copy(q.pItems, q.pItems + q.uCount, pItems);
        EawFree(q.pItems);
        q.pItems = pItems;
        q.uRoom = uRoom;
    }
    const Planned kItem = {uType, uGoal, false};
    q.pItems[i] = kItem;
    q.uCount = std::max(q.uCount, i + 1);
}

float Get_Potential_Queue_Time(int iPlayer, unsigned int uPlanet, unsigned int uDomain)
{
    const PotentialQueue& q = spState->aakPotential[uPlanet][uDomain];
    float fSeconds = 0.0f;
    for (unsigned int i = 0; i < q.uCount; ++i)
    {
        if (q.pItems[i].uType != kNoType && !q.pItems[i].bIgnored)
        {
            fSeconds = Fround((double)fSeconds + GalacticProduction::Seconds(iPlayer, uPlanet, q.pItems[i].uType));
        }
    }
    return fSeconds;
}

template <typename Fn>
void ForEachPlanned(unsigned int uGoal, Fn fnItem)
{
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        for (PotentialQueue& q : spState->aakPotential[p])
        {
            for (unsigned int i = 0; i < q.uCount; ++i)
            {
                if (q.pItems[i].uType != kNoType && q.pItems[i].uGoal == uGoal)
                {
                    fnItem(q.pItems[i]);
                }
            }
        }
    }
}

Object TypeNamed(const char* pcName)
{
    return FocDatabase::Find(FocDatabase::GameObjects, pcName);
}

Object FirstNamed(Object uType, const char* pcTag)
{
    Object uFound = kNoType;
    GalacticTypes::ForEachListItem(uType, pcTag, [&](const char* pcName) {
        uFound = TypeNamed(pcName);
        return false;
    });
    return uFound;
}

bool Flag(Object uType, const char* pcTag)
{
    return FocDatabase::GetBool(uType, pcTag, false);
}

bool HeroScript(Object uType)
{
    return GalacticTypes::Text(uType, "Lua_Script")[0] && Flag(uType, "Execute_Script_On_Type") &&
           (Flag(uType, "Is_Named_Hero") || Flag(uType, "Is_Generic_Hero"));
}

float NumberOf(Object uType, const char* pcTag, float fDefault)
{
    const float fValue = FocDatabase::GetFloat(uType, pcTag, fDefault);
    return JsMath::Finite(fValue) ? std::max(fValue, 0.0f) : 0.0f;
}

bool Jumps(Object uType, bool bCompany)
{
    const Object uMover = FirstNamed(uType, bCompany ? "Company_Transport_Unit" : "Squadron_Units");
    return Flag(uType, "Hyperspace") || (uMover != kNoType && Flag(uMover, "Hyperspace"));
}

const Facts& FactsOf(Object uType)
{
    using GalacticAutoResolve::Behaves;
    Facts& kFacts = spState->pFacts[uType];
    if (kFacts.bKnown)
    {
        return kFacts;
    }
    const bool bCompany = FocDatabase::CountValues(uType, "Company_Units") != 0;
    const bool bNamed = Flag(uType, "Is_Named_Hero");
    const Object uTransport = bCompany ? FirstNamed(uType, "Company_Transport_Unit") : kNoType;
    const Object uMember = FirstNamed(uType, bCompany ? "Company_Units" : "Squadron_Units");
    kFacts.bKnown = true;
    kFacts.bCompany = bCompany;
    kFacts.uTransport = uTransport;
    kFacts.uCounted = bCompany && uMember != kNoType && !Flag(uMember, "Create_Team") ? uMember : uType;
    kFacts.bStation = Behaves(uType, "DUMMY_STAR_BASE");
    kFacts.bBase = kFacts.bStation || Behaves(uType, "DUMMY_GROUND_BASE");
    kFacts.bStructure = Behaves(uType, "DUMMY_GROUND_STRUCTURE") || Behaves(uType, "DUMMY_ORBITAL_STRUCTURE");
    kFacts.bGround = GalacticProduction::IsBuiltOnGround(uType);
    kFacts.bFallbackGround = bCompany || Behaves(uType, "DUMMY_GROUND_BASE");
    kFacts.bSpecial = Flag(uType, "Is_Special_Weapon_In_Space");
    kFacts.bHero = bNamed || Flag(uType, "Is_Generic_Hero") || kFacts.bSpecial;
    kFacts.bLobs = Behaves(uType, "LOBBING_SUPERWEAPON");
    kFacts.bScript = kFacts.bHero && HeroScript(uMember != kNoType ? uMember : uType);
    kFacts.fCost = NumberOf(uType, "Build_Cost_Credits", 0.0f);
    kFacts.fBuild = GalacticProduction::PlainSeconds(uType);
    kFacts.fSpeed = NumberOf(uTransport != kNoType ? uTransport : uType, "Hyperspace_Speed", 1.0f);
    kFacts.fPower = GalacticAutoResolve::StrategicPower(uType);
    kFacts.iTech = std::max(FocDatabase::GetInt(uType, "Tech_Level", 0), 0);
    GalacticProduction::RequiredBases(uType, &kFacts.iGround, &kFacts.iStar);
    kFacts.bMagic = !GalacticProduction::IsMember(uType) && !Behaves(uType, "SQUADRON_MEMBER") &&
                    !Behaves(uType, "TRANSPORT") && kFacts.iTech <= kMaxTech && !kFacts.bSpecial && !kFacts.bBase &&
                    (!bNamed || bCompany) && !FocDatabase::CountValues(uType, "Required_Planets") &&
                    !FocDatabase::CountValues(uType, "Required_Orbiting_Units") && Jumps(uType, bCompany);
    return kFacts;
}

Survival& SurvivalOf(int iPlayer, Object uType)
{
    return spState->pSurvivals[FactsOf(uType).uCounted * FocCampaign::kMaxPlayers + iPlayer];
}

GalacticProduction::Domain DomainOf(const Facts& kFacts)
{
    return kFacts.bGround ? GalacticProduction::kGround : GalacticProduction::kSpace;
}

GalacticAiForces::Layer LayerOf(bool bGround)
{
    return bGround ? GalacticAiForces::kGround : GalacticAiForces::kSpace;
}

int TechOf(int iPlayer)
{
    return GalacticSim::Player((unsigned int)iPlayer).iTech;
}

bool Overflow(const char* pcTable, unsigned int uLimit)
{
    if (!spState->bLogged)
    {
        spState->bLogged = true;
        EawLog("galactic ai: a unit selection of %s is refused, its table of %s is full at %u",
               GalacticSim::PlayerName(spState->kWork.iPlayer), pcTable, uLimit);
    }
    return false;
}

unsigned int ReadCarriers(Carrier* pOut, unsigned int uMax)
{
    unsigned int uCount = 0;
    for (unsigned int t = 0; t < FocDatabase::Count(FocDatabase::GameObjects); ++t)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, t);
        for (unsigned int uLevel = 0; uLevel < kSpawnLevels; ++uLevel)
        {
            char acTag[64];
            snprintf(acTag, sizeof(acTag), "Starting_Spawned_Units_Tech_%u", uLevel);
            if (!FocDatabase::CountValues(uType, acTag) || GalacticAutoResolve::Behaves(uType, "SQUADRON_MEMBER"))
            {
                continue;
            }
            const unsigned int uFirst = uCount;
            bool bName = true;
            GalacticTypes::ForEachListItem(uType, acTag, [&](const char* pcItem) {
                const Object uSpawned = bName ? TypeNamed(pcItem) : kNoType;
                bName = !bName;
                bool bNew = uSpawned != kNoType;
                for (unsigned int i = uFirst; pOut && bNew && i < uCount; ++i)
                {
                    bNew = pOut[i].uSpawned != uSpawned;
                }
                if (bNew && pOut && uCount < uMax)
                {
                    const Carrier kCarrier = {uSpawned, uType, uLevel};
                    pOut[uCount] = kCarrier;
                }
                uCount += bNew ? 1 : 0;
                return true;
            });
        }
    }
    return uCount;
}

bool MayCarry(Object uType)
{
    const Facts& kFacts = FactsOf(uType);
    return !kFacts.bBase && !kFacts.bStructure && !Flag(uType, "Cinematic_Object_Only");
}

bool Propose(Work& w, Object uType, unsigned int uSlot)
{
    unsigned short& rIndex = spState->pusProposal[uType];
    if (w.uEntries == kMaxEntries)
    {
        return Overflow("team entries", kMaxEntries);
    }
    if (!rIndex)
    {
        if (w.uProposals == kMaxProposals)
        {
            return Overflow("proposals", kMaxProposals);
        }
        Proposal& p = w.akProposals[w.uProposals++];
        memset(&p, 0, sizeof(p));
        p.uType = uType;
        p.uFree = p.uLastFree = kNone;
        rIndex = (unsigned short)w.uProposals;
    }
    const Entry kEntry = {(unsigned short)(rIndex - 1), (unsigned short)uSlot};
    w.akEntries[w.uEntries++] = kEntry;
    return true;
}

bool ProposeCarriers(Work& w, Object uType, unsigned int uSlot)
{
    const int iTech = std::min(std::max(TechOf(w.iPlayer), 0), kMaxTech);
    int iLevel = -1;
    for (unsigned int i = 0; i < spState->uCarriers; ++i)
    {
        const Carrier& c = spState->pCarriers[i];
        if (c.uSpawned == uType && (int)c.uLevel <= iTech)
        {
            iLevel = std::max(iLevel, (int)c.uLevel);
        }
    }
    for (unsigned int i = 0; iLevel >= 0 && i < spState->uCarriers; ++i)
    {
        const Carrier& c = spState->pCarriers[i];
        if (c.uSpawned == uType && (int)c.uLevel == iLevel && MayCarry(c.uCarrier) && !Propose(w, c.uCarrier, uSlot))
        {
            return false;
        }
    }
    return true;
}

const Force& ForceOf(const Work& w, unsigned int uSlot)
{
    return GalacticAiData::ForceAt(w.pPlan->kForces.uFirst + w.akSlots[uSlot].uForce);
}

const Team& TeamOf(const Work& w, unsigned int uSlot)
{
    return GalacticAiData::TeamAt(ForceOf(w, uSlot).kTeams.uFirst + w.akSlots[uSlot].uTeam);
}

bool Names(const Work& w, unsigned int uSlot, Object uType)
{
    const Team& kTeam = TeamOf(w, uSlot);
    for (unsigned int i = 0; i < kTeam.kTypes.uCount; ++i)
    {
        if (StationProposal(GalacticAiData::RefAt(kTeam.kTypes.uFirst + i), w.iTarget) == uType)
        {
            return true;
        }
    }
    return false;
}

bool ReadTeam(Work& w, unsigned int uSlot)
{
    const Team& kTeam = TeamOf(w, uSlot);
    for (unsigned int i = 0; i < kTeam.kTypes.uCount; ++i)
    {
        const Object uNamed = GalacticAiData::RefAt(kTeam.kTypes.uFirst + i);
        const Object uProposed = StationProposal(uNamed, w.iTarget);
        if (!GalacticProduction::IsAffiliated(uProposed, w.iPlayer))
        {
            continue;
        }
        if (!Propose(w, uProposed, uSlot) || !ProposeCarriers(w, uNamed, uSlot))
        {
            return false;
        }
    }
    return true;
}

bool ReadTeams(Work& w)
{
    bool bMain = false;
    bool bEscort = false;
    for (unsigned int f = 0; f < w.pPlan->kForces.uCount; ++f)
    {
        const Force& kForce = GalacticAiData::ForceAt(w.pPlan->kForces.uFirst + f);
        w.bHeroes = w.bHeroes || (kForce.kTeams.uCount && !kForce.bDenyHeroes);
        bMain = bMain || !kForce.bEscort;
        bEscort = bEscort || kForce.bEscort;
        for (unsigned int t = 0; t < kForce.kTeams.uCount; ++t)
        {
            if (w.uSlots == kMaxSlots)
            {
                return Overflow("teams", kMaxSlots);
            }
            const Slot kSlot = {f, t, 0, 0.0f};
            w.akSlots[w.uSlots++] = kSlot;
            if (!ReadTeam(w, w.uSlots - 1))
            {
                return false;
            }
        }
    }
    w.bTwoSides = bMain && bEscort;
    std::stable_sort(w.akEntries, w.akEntries + w.uEntries,
                     [](const Entry& kA, const Entry& kB) { return kA.usProposal < kB.usProposal; });
    for (unsigned int i = 0; i < w.uEntries; ++i)
    {
        Proposal& p = w.akProposals[w.akEntries[i].usProposal];
        p.uFirst = p.uCount ? p.uFirst : i;
        ++p.uCount;
        (ForceOf(w, w.akEntries[i].usSlot).bEscort ? p.bJoinsEscort : p.bJoinsMain) = true;
    }
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        p.uStart = p.uCount > 1 ? (unsigned int)GalacticRandom::Integer(0.0, p.uCount - 1.0) : 0;
    }
    return true;
}

bool Strength(const Work& w, bool bGround, Mask uMask, double* pdOut)
{
    const unsigned int uTarget = (unsigned int)w.iTarget;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uTarget);
    if (!GalacticAiForces::PlanetTotal(w.iPlayer, GalacticAiForces::kEnemy, LayerOf(bGround), uTarget, uMask, pdOut))
    {
        return false;
    }
    if (GalacticAiForces::Related(w.iPlayer, GalacticAiForces::kFriendly, kPlanet.iOwner))
    {
        return true;
    }
    const auto fnAdd = [&](Object uType) {
        *pdOut += uMask == ~0ull || (GalacticAutoResolve::TypeMask(uType) & uMask)
                      ? GalacticAutoResolve::StrategicPower(uType)
                      : 0.0f;
    };
    if (!bGround)
    {
        if (kPlanet.uStation != kNoType)
        {
            fnAdd(kPlanet.uStation);
        }
        return true;
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uTarget && kObject.uKind == FocCampaign::kForceGroundStructure)
        {
            fnAdd(kObject.uType);
        }
    }
    return true;
}

bool ReadContrast(Work& w, unsigned int uFailures)
{
    if (w.iTarget < 0 || w.pPlan->bIgnoreTarget)
    {
        return true;
    }
    const float fAdjust = Fround((double)uFailures * w.pPlan->fFailureAdjust);
    const float fMaximum = Fround((double)w.pPlan->fMaxContrast + fAdjust);
    const float fMinimum = Fround((double)w.pPlan->fMinContrast + fAdjust);
    w.fThreshold = fMaximum > 0.0f ? Fround(1.0 - (double)fMinimum / fMaximum) : 0.0f;
    const double dScale = ((double)w.pPlan->fMaxContrast + fAdjust) *
                          GalacticAiData::Get_Difficulty_Adjustment(w.iPlayer).dContrast;
    const unsigned int uCategories = GalacticAutoResolve::Contrasts();
    for (int c = -1; c < (int)uCategories; ++c)
    {
        const Mask uMask = c < 0 ? ~0ull : GalacticAutoResolve::ContrastMask((unsigned int)c);
        for (unsigned int d = 0; d < 2; ++d)
        {
            ContrastRow& r = w.akRows[c < 0 ? d : 2 + d * uCategories + (unsigned int)c];
            r.bGround = d == 0;
            r.iCategory = c;
            r.dTarget = 0.0;
            if ((c < 0 || w.akRows[d].dTarget > 0.0) && !Strength(w, r.bGround, uMask, &r.dTarget))
            {
                return false;
            }
            r.dTarget *= c < 0 ? 1.0 : dScale;
            r.dCurrent = r.dTarget;
        }
    }
    w.uRows = 2 + 2 * uCategories;
    return true;
}

bool Site(const Work& w, unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.bBackground || kPlanet.iOwner != w.iPlayer)
    {
        return false;
    }
    if (w.iTarget < 0)
    {
        return true;
    }
    const unsigned short* pusSites = 0;
    const unsigned int uSites = GalacticAiReach::Sites(w.iPlayer, (unsigned int)w.iTarget, w.eReach, &pusSites);
    return std::find(pusSites, pusSites + uSites, (unsigned short)uPlanet) != pusSites + uSites;
}

unsigned int Destination(const Work& w)
{
    unsigned int uPlanet = w.iTarget >= 0 ? (unsigned int)w.iTarget : 0;
    while (w.iTarget < 0 && uPlanet + 1 < GalacticSim::Planets() && GalacticSim::Planet(uPlanet).bBackground)
    {
        ++uPlanet;
    }
    return uPlanet;
}

bool ReadProposalProducers(Work& w, Proposal& p, const bool* abSites)
{
    const Facts& kFacts = FactsOf(p.uType);
    const float fSpeed = JumpSpeed(p.uType, w.iPlayer);
    p.uProducer = w.uProducers;
    for (unsigned int s = 0; s < GalacticSim::Planets(); ++s)
    {
        const GalacticProduction::Gate eGate =
            abSites[s] ? GalacticProduction::Admit(w.iPlayer, s, p.uType, DomainOf(kFacts))
                       : GalacticProduction::kGateOwner;
        if (eGate != GalacticProduction::kGateNone && eGate != GalacticProduction::kGatePopulation)
        {
            continue;
        }
        if (w.uProducers == kMaxProducers)
        {
            return Overflow("producers", kMaxProducers);
        }
        Producer& r = w.akProducers[w.uProducers++];
        ++p.uProducers;
        r.uPlanet = s;
        r.fBuild = GalacticProduction::Seconds(w.iPlayer, s, p.uType);
        r.fTravel = fSpeed > 0.0f ? Fround((double)Distance(s, Destination(w)) / fSpeed) : 0.0f;
        const int iLevels = kFacts.iGround ? GalacticProduction::GroundBaseLevel(s, -1) - kFacts.iGround
                                           : GalacticProduction::StationLevel(s, w.iPlayer) - kFacts.iStar;
        r.fLevel = Fround(1.0 + Fround((double)iLevels * GalacticAiSelect::kLevelWeight));
        if ((int)s == w.iTarget && (kFacts.bStructure || kFacts.bBase))
        {
            p.bTargetQuote = true;
            p.fTargetCost = GalacticProduction::Price(w.iPlayer, s, p.uType);
            p.fTargetBuild = r.fBuild;
        }
    }
    return true;
}

bool ReadProducers(Work& w, bool bInitial)
{
    bool abSites[FocCampaign::kMaxPlanets];
    bool bReachable = w.iTarget < 0;
    for (unsigned int s = 0; s < GalacticSim::Planets(); ++s)
    {
        abSites[s] = Site(w, s);
        bReachable = bReachable || abSites[s];
        for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
        {
            const GalacticProduction::Domain eDomain = (GalacticProduction::Domain)d;
            w.aafQueue[s][d] = !abSites[s] ? 0.0f
                               : bInitial  ? GalacticAiBuild::Get_Production_Seconds_Left(s, eDomain)
                                           : Fround((double)GalacticAiBuild::Queue_Time(s, eDomain) +
                                                    Get_Potential_Queue_Time(w.iPlayer, s, d));
        }
    }
    for (unsigned int i = 0; bReachable && !w.pPlan->bMagic && i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        if (GalacticProduction::IsAffiliated(p.uType, w.iPlayer) && !ReadProposalProducers(w, p, abSites))
        {
            return false;
        }
    }
    return bReachable;
}

bool AddBrought(Work& w, Proposal& p, Object uType)
{
    if (w.uBrought == kMaxBrought)
    {
        return Overflow("brought units", kMaxBrought);
    }
    Brought& b = w.akBrought[w.uBrought++];
    b.uType = uType;
    b.uRow = kNone;
    b.dTerrain = w.uRows ? GalacticAutoResolve::TerrainFactor(uType, (unsigned int)w.iTarget) : 1.0;
    ++p.uBroughtCount;
    return true;
}

bool ReadBrought(Work& w)
{
    const int iTech = std::min(std::max(TechOf(w.iPlayer), 0), kMaxTech);
    bool bRoom = true;
    for (unsigned int i = 0; bRoom && i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        p.uBrought = w.uBrought;
        GalacticAutoResolve::Spawn akSpawns[GalacticAutoResolve::kMaxSpawns];
        const unsigned int uSpawns =
            GalacticAutoResolve::StartingSpawns(p.uType, iTech, akSpawns, GalacticAutoResolve::kMaxSpawns, 0);
        if (uSpawns > GalacticAutoResolve::kMaxSpawns)
        {
            return Overflow("starting spawns", GalacticAutoResolve::kMaxSpawns);
        }
        for (unsigned int s = 0; s < uSpawns; ++s)
        {
            for (unsigned int n = 0; bRoom && n < akSpawns[s].uCount; ++n)
            {
                bRoom = AddBrought(w, p, akSpawns[s].uType);
            }
        }
        GalacticTypes::ForEachListItem(p.uType, "Space_Escort_Unit_Types", [&](const char* pcName) {
            const Object uEscort = TypeNamed(pcName);
            bRoom = bRoom && (uEscort == kNoType || AddBrought(w, p, uEscort));
            return bRoom;
        });
    }
    return bRoom;
}

void ReadPlaces(Work& w)
{
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        const int iLimit = FocDatabase::GetInt(p.uType, "Build_Max_Instances_Per_Planet", -1);
        p.iInstances = iLimit < 0 ? 0x7FFFFFFF : iLimit;
        p.bTerrain = w.iTarget < 0 || !GalacticProduction::PlanetRestricts((unsigned int)w.iTarget, p.uType);
        p.dTerrain = w.iTarget < 0 ? 1.0 : GalacticAutoResolve::TerrainFactor(p.uType, (unsigned int)w.iTarget);
    }
    if (w.iTarget < 0)
    {
        return;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet((unsigned int)w.iTarget);
    int& rGround = w.aiStructureRoom[GalacticProduction::kGround];
    int& rSpace = w.aiStructureRoom[GalacticProduction::kSpace];
    rGround = kPlanet.bDestroyed ? 0 : FocDatabase::GetInt(kPlanet.uType, "Special_Structures_Land", 3);
    rSpace = FocDatabase::GetInt(kPlanet.uType, "Special_Structures_Space", 3);
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.uPlanet != (unsigned int)w.iTarget)
        {
            continue;
        }
        rGround -= kObject.uKind == FocCampaign::kForceGroundStructure ? 1 : 0;
        rSpace -= kObject.uKind == FocCampaign::kForceOrbitalStructure ? 1 : 0;
        const unsigned short usProposal = spState->pusProposal[kObject.uType];
        if (usProposal)
        {
            --w.akProposals[usProposal - 1].iInstances;
        }
    }
}

bool Calm(unsigned int uPlanet, void* pUser)
{
    const RouteQuery& kQuery = *(const RouteQuery*)pUser;
    double dThreat = 0.0;
    if (!GalacticAiReach::Usable(kQuery.iPlayer, uPlanet))
    {
        return false;
    }
    if (uPlanet == kQuery.uExempt)
    {
        return true;
    }
    if (!GalacticAiForces::PlanetTotal(kQuery.iPlayer, GalacticAiForces::kEnemy, GalacticAiForces::kSpace, uPlanet,
                                       ~0ull, &dThreat))
    {
        return false;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (kPlanet.uStation != kNoType &&
        !GalacticAiForces::Related(kQuery.iPlayer, GalacticAiForces::kFriendly, kPlanet.iOwner))
    {
        dThreat += GalacticAutoResolve::StrategicPower(kPlanet.uStation);
    }
    return dThreat < (double)kThreatUnit;
}

float RouteCost(Work& w, unsigned int uForce, unsigned int uFrom)
{
    float& rCost = w.aafRoute[uForce][uFrom];
    if (rCost != kUnknown)
    {
        return rCost;
    }
    const unsigned int uStage = w.auStages[uForce];
    unsigned int auPath[FocCampaign::kMaxPlanets];
    RouteQuery kQuery = {w.iPlayer, w.eReach == GalacticAiData::kReachSingleHop ? uStage : kNone};
    const unsigned int uPath =
        GalacticPaths::FindPath(uFrom, uStage, Calm, 0, &kQuery, auPath, FocCampaign::kMaxPlanets);
    float fLength = 0.0f;
    for (unsigned int i = 0; i + 1 < uPath; ++i)
    {
        const GalacticPaths::Link* pLinks = 0;
        const unsigned int uLinks = GalacticPaths::Links(auPath[i], &pLinks);
        unsigned int l = 0;
        while (l < uLinks && pLinks[l].uTo != auPath[i + 1])
        {
            ++l;
        }
        fLength = Fround(fLength + (l < uLinks ? JsMath::Trunc(pLinks[l].fCost * 10.0) / 10.0 : 0.0));
    }
    rCost = uPath ? fLength : kRejected;
    return rCost;
}

float UnitCost(Work& w, unsigned int uObject)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const int iFleet = GalacticFleets::FleetOf(uObject);
    if (w.iTarget < 0 || (iFleet >= 0 && GalacticFleets::SkipsSpaceCombat((unsigned int)iFleet)))
    {
        return 0.0f;
    }
    const GalacticFleets::Fleet* const pFleet = iFleet >= 0 ? &GalacticFleets::At((unsigned int)iFleet) : 0;
    const unsigned int uFrom = pFleet ? (pFleet->bOnLeg ? pFleet->uTo : pFleet->uPlanet) : kObject.uPlanet;
    if (uFrom >= GalacticSim::Planets() || !GalacticAiReach::Usable(w.iPlayer, uFrom))
    {
        return kRejected;
    }
    const float* const pfAt = pFleet ? pFleet->afPos : GalacticSim::Start().akPlanets[uFrom].afPos;
    float fSum = 0.0f;
    bool bFound = false;
    for (unsigned int f = 0; f < w.pPlan->kForces.uCount; ++f)
    {
        const float fRoute = RouteCost(w, f, uFrom);
        const float* const pfStage = GalacticSim::Start().akPlanets[w.auStages[f]].afPos;
        const float fX = Fround((double)pfAt[0] - pfStage[0]);
        const float fY = Fround((double)pfAt[1] - pfStage[1]);
        if (fRoute != kRejected)
        {
            bFound = true;
            fSum = Fround((double)fSum + Fround((double)fRoute * fRoute));
        }
        fSum = Fround((double)fSum + Fround((double)Fround((double)fX * fX) + Fround((double)fY * fY)));
    }
    return bFound ? Fround((double)fSum / w.pPlan->kForces.uCount) : kRejected;
}

void ReadStages(Work& w)
{
    const unsigned short* pusSites = 0;
    const unsigned int uSites = GalacticAiReach::Sites(w.iPlayer, (unsigned int)w.iTarget, w.eReach, &pusSites);
    for (unsigned int f = 0; f < w.pPlan->kForces.uCount; ++f)
    {
        const Force& kForce = GalacticAiData::ForceAt(w.pPlan->kForces.uFirst + f);
        w.auStages[f] = (unsigned int)w.iTarget;
        for (unsigned int i = 0; w.eReach != GalacticAiData::kReachSingleHop && i < uSites; ++i)
        {
            const bool bPrior = std::find(w.auStages, w.auStages + f, (unsigned int)pusSites[i]) != w.auStages + f;
            if (kForce.bUniqueStage ? !bPrior : !kForce.bMatchingStage || bPrior)
            {
                w.auStages[f] = pusSites[i];
                break;
            }
        }
        std::fill(w.aafRoute[f], w.aafRoute[f] + FocCampaign::kMaxPlanets, kUnknown);
    }
}

void ReadFree(Work& w, unsigned int uGoal, bool bInitial)
{
    if (!w.pPlan->bFreeStoreUnits || w.pPlan->bMagic)
    {
        return;
    }
    if (w.iTarget >= 0)
    {
        ReadStages(w);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const float fCost = Free(w.iPlayer, i) ? UnitCost(w, i) : kRejected;
        if (fCost == kRejected)
        {
            continue;
        }
        w.fMaxPath = std::max(w.fMaxPath, fCost);
        const unsigned int uHeld = spState->akHolds[i].uReserved;
        if (bInitial || uHeld == kNoGoal || uHeld == uGoal)
        {
            const FreeUnit kUnit = {i, fCost, kNone};
            w.akFree[w.uFree++] = kUnit;
        }
    }
    std::stable_sort(w.akFree, w.akFree + w.uFree,
                     [](const FreeUnit& kA, const FreeUnit& kB) { return kA.fCost < kB.fCost; });
    for (unsigned int i = 0; i < w.uFree; ++i)
    {
        const Object uType = GalacticSim::HeldType(GalacticSim::ObjectAt(w.akFree[i].uObject));
        const unsigned short usProposal = spState->pusProposal[uType];
        if (usProposal)
        {
            Proposal& p = w.akProposals[usProposal - 1];
            (p.uLastFree == kNone ? p.uFree : w.akFree[p.uLastFree].uNext) = i;
            p.uLastFree = i;
        }
    }
}

double Weight(Object uType, const ContrastRow& r)
{
    return r.iCategory < 0 ? 0.0 : GalacticAutoResolve::ContrastWeight(uType, (unsigned int)r.iCategory);
}

float Effect(Object uType, const ContrastRow& r, double dTerrain)
{
    return Fround((double)Fround(Weight(uType, r)) * Fround(dTerrain));
}

void Find_Contrast_Weight(Work& w)
{
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        for (unsigned int r = 2; r < w.uRows && p.bJoinsMain; ++r)
        {
            const ContrastRow& kRow = w.akRows[r];
            if (kRow.dTarget > 0.0 && Effect(p.uType, kRow, p.dTerrain) > 0.0f)
            {
                w.abAttempted[LayerOf(kRow.bGround)] = true;
                p.abMatches[LayerOf(kRow.bGround)] = true;
            }
        }
    }
}

bool BreakdownMet(const Work& w, bool bEscort, bool bGround)
{
    float fTotal = 0.0f;
    float fUnmatched = 0.0f;
    for (unsigned int r = 2; !bEscort && r < w.uRows; ++r)
    {
        fTotal = w.akRows[r].bGround == bGround ? Fround(fTotal + w.akRows[r].dTarget) : fTotal;
    }
    for (unsigned int r = 2; fTotal > 0.0f && r < w.uRows; ++r)
    {
        const ContrastRow& kRow = w.akRows[r];
        if (kRow.bGround == bGround && kRow.dTarget > 0.0 && kRow.dCurrent > 0.0)
        {
            const double dPart = (double)Fround(kRow.dCurrent / kRow.dTarget) * Fround(kRow.dTarget / fTotal);
            fUnmatched = Fround((double)fUnmatched + Fround(dPart));
        }
    }
    return !(w.fThreshold < fUnmatched);
}

bool SideMet(const Work& w, bool bEscort)
{
    return (!w.abAttempted[GalacticAiForces::kGround] || BreakdownMet(w, bEscort, true)) &&
           (!w.abAttempted[GalacticAiForces::kSpace] || BreakdownMet(w, bEscort, false));
}

bool ContrastMet(const Work& w)
{
    for (unsigned int d = 0; d < w.uRows && d < 2; ++d)
    {
        const ContrastRow& kTotal = w.akRows[d];
        if (w.abAttempted[LayerOf(kTotal.bGround)] && kTotal.dTarget > 0.0 &&
            w.fThreshold < Fround(kTotal.dCurrent / kTotal.dTarget))
        {
            return false;
        }
    }
    return SideMet(w, false) && SideMet(w, true);
}

float Resources(const Work& w, float fSeconds)
{
    const float fLimited = w.fLimit < 0.0f ? fSeconds : std::min(fSeconds, w.fLimit);
    const float fIncome = Fround((double)w.fIncome * std::max(fLimited, 0.0f));
    return std::max(Fround((double)w.fCash + fIncome), 0.0f);
}

const Producer* BestProducer(const Work& w, const Proposal& p)
{
    const unsigned int uDomain = DomainOf(FactsOf(p.uType));
    const Producer* pBest = 0;
    float fBest = kRejected;
    for (unsigned int i = 0; i < p.uProducers; ++i)
    {
        const Producer& r = w.akProducers[p.uProducer + i];
        const float fScore = Fround((double)Fround((double)w.aafQueue[r.uPlanet][uDomain] + r.fTravel) * r.fLevel);
        if (fScore < fBest)
        {
            fBest = fScore;
            pBest = &r;
        }
    }
    return pBest;
}

bool OnTarget(const Work& w, const Facts& kFacts)
{
    return kFacts.bBase || (kFacts.bStructure && w.iTarget >= 0);
}

float Get_Production_Time_Estimate(const Work& w, const Proposal& p)
{
    const Facts& kFacts = FactsOf(p.uType);
    if (OnTarget(w, kFacts))
    {
        return p.bTargetQuote ? 0.0f : kRejected;
    }
    float fTotal = 0.0f;
    for (unsigned int s = 0; s < p.uProducers; ++s)
    {
        const Producer& r = w.akProducers[p.uProducer + s];
        fTotal = Fround((double)fTotal + Fround((double)r.fBuild + w.aafQueue[r.uPlanet][DomainOf(kFacts)]));
    }
    return p.uProducers ? Fround((double)fTotal / p.uProducers) : kRejected;
}

void Adjust_Proposal_Units(Work& w)
{
    float fLow = kRejected;
    float fHigh = 0.0f;
    float fTotal = 0.0f;
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        p.fProduction = Get_Production_Time_Estimate(w, p);
        if (p.fProduction != kRejected)
        {
            p.fProduction = Fround((double)p.fProduction - FactsOf(p.uType).fBuild);
            fLow = std::min(p.fProduction, fLow);
            fHigh = std::max(p.fProduction, fHigh);
            fTotal = Fround((double)fTotal + p.fProduction);
            ++uCount;
        }
    }
    float fRange = fHigh > 0.0f && uCount ? Fround((double)fHigh - fLow) : 0.0f;
    fRange = fabsf(fRange) < kEvenSeconds ? 0.0f : fRange;
    const float fMean = uCount ? Fround((double)fTotal / uCount) : 0.0f;
    const float fBalance = fRange != 0.0f ? Fround((double)Fround((double)fMean - fLow) / fRange) : 0.0f;
    const float fScale = std::min(Fround((double)fRange / kSpreadSeconds), 2.0f);
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        if (p.fProduction != kRejected)
        {
            const float fShare =
                fRange != 0.0f ? Fround((double)Fround((double)p.fProduction - fLow) / fRange) : fBalance;
            const float fScaled = Fround((double)-Fround((double)fShare - fBalance) * fScale);
            p.fProduction = std::min(std::max(Fround(fScaled / 2.0), -0.5f), 0.5f);
        }
    }
}

bool MagicAllowed(const Work& w, Object uType)
{
    return FactsOf(uType).bMagic && !GalacticProduction::Locked(w.iPlayer, uType) &&
           (!Flag(uType, "Build_Initially_Locked") || GalacticProduction::Unlocked(w.iPlayer, uType) ||
            GalacticCorruption::BuildUnlocked(w.iPlayer, uType));
}

bool HasRoom(const Work& w, unsigned int uSlot)
{
    const Team& kTeam = TeamOf(w, uSlot);
    return kTeam.bPercent || w.akSlots[uSlot].iCount < kTeam.iMax;
}

bool Admits(const Work& w, const Facts& kFacts, unsigned int uSlot)
{
    return !kFacts.bSpecial || (!ForceOf(w, uSlot).bDenySpecialWeapons && w.pPlan->bSpecialWeapons);
}

template <typename Fn>
unsigned int FirstTeam(const Work& w, const Proposal& p, Fn fnTakes)
{
    for (unsigned int i = 0; i < p.uCount; ++i)
    {
        const unsigned int uSlot = w.akEntries[p.uFirst + (p.uStart + i) % p.uCount].usSlot;
        if (fnTakes(uSlot))
        {
            return uSlot;
        }
    }
    return kNone;
}

bool TeamWeight(const Work& w, const Proposal& p, const Facts& kFacts, float* pfOut)
{
    for (unsigned int i = 0; i < p.uCount; ++i)
    {
        const unsigned int uSlot = w.akEntries[p.uFirst + i].usSlot;
        const Slot& s = w.akSlots[uSlot];
        const Team& kTeam = TeamOf(w, uSlot);
        if (!Admits(w, kFacts, uSlot))
        {
            continue;
        }
        if (kTeam.bPercent)
        {
            const float fShare = Fround((double)w.fTargetBudget * Fround(kTeam.iPercent / 100.0));
            if (w.pPlan->bIgnoreTarget && !(Fround((double)s.fCost + kFacts.fCost) < fShare))
            {
                continue;
            }
            *pfOut = 1.0f;
            return true;
        }
        if (s.iCount < kTeam.iMax)
        {
            *pfOut = Fround(1.0 - (double)s.iCount / kTeam.iMax);
            return true;
        }
    }
    return false;
}

float MatchRow(const Work& w, Object uType, const ContrastRow& r, double dTerrain, bool bFree)
{
    const Facts& kFacts = FactsOf(uType);
    const float fDeficit = Fround(r.dCurrent);
    const float fLimit = Fround((double)Fround(r.dTarget) * w.fThreshold);
    if (!(fDeficit > 0.0f) || (!bFree && !(fLimit < fDeficit)))
    {
        return 0.0f;
    }
    const float fEffect = Effect(uType, r, dTerrain);
    const float fApplied = Fround((double)kFacts.fPower * fEffect);
    if (!(fEffect > 0.0f) || !(fApplied > 0.0f))
    {
        return 0.0f;
    }
    const float fLeft = std::max(Fround((double)fDeficit - fApplied), 0.0f);
    const float fRatio = Fround((double)fLeft / std::max(fDeficit, fApplied));
    return Fround((double)std::max(Fround(1.0 - Fround((double)fRatio * fRatio)), 0.0f) * fEffect);
}

bool MissingCategory(const Work& w, Mask uMask)
{
    Mask uHeld = 0;
    for (unsigned int f = 0; f < w.pPlan->kForces.uCount; ++f)
    {
        uHeld |= w.auForceMask[f];
    }
    for (unsigned int i = 0; i < w.pPlan->uRequired; ++i)
    {
        if ((uMask & w.pPlan->auRequired[i]) && !(uHeld & w.pPlan->auRequired[i]))
        {
            return true;
        }
    }
    return false;
}

bool BelowMinimum(const Work& w, unsigned int uSlot)
{
    const Slot& s = w.akSlots[uSlot];
    const Team& kTeam = TeamOf(w, uSlot);
    const Force& kForce = ForceOf(w, uSlot);
    return (!kTeam.bPercent && s.iCount < kTeam.iMin) || w.aiForceSize[s.uForce] < kForce.iMinSize ||
           w.afForcePower[s.uForce] < kForce.fMinForce;
}

float Minimum_Cost(const Work& w)
{
    return Fround((double)w.pPlan->fMinimumCost + w.pPlan->fAdditionalCost);
}

bool ZeroAllowed(const Work& w, const Proposal& p)
{
    const bool bMain = p.bJoinsMain && SideMet(w, false);
    if (!bMain && !(p.bJoinsEscort && SideMet(w, true)))
    {
        return false;
    }
    if (w.fCurrentCost < Minimum_Cost(w) || MissingCategory(w, GalacticAutoResolve::TypeMask(p.uType)))
    {
        return true;
    }
    for (unsigned int d = 0; bMain && d < w.uRows && d < 2; ++d)
    {
        if (p.abMatches[LayerOf(w.akRows[d].bGround)] && w.akRows[d].dCurrent > 0.0)
        {
            return true;
        }
    }
    for (unsigned int i = 0; i < p.uCount; ++i)
    {
        if (BelowMinimum(w, w.akEntries[p.uFirst + i].usSlot))
        {
            return true;
        }
    }
    return false;
}

bool ContrastScore(Work& w, Proposal& p, bool bFree, float* pfOut)
{
    float fTotal = 0.0f;
    for (unsigned int r = 2; p.bJoinsMain && r < w.uRows; ++r)
    {
        const float fWeight = MatchRow(w, p.uType, w.akRows[r], p.dTerrain, bFree);
        if (fTotal < fWeight)
        {
            fTotal = fWeight;
            p.uRow = r;
        }
    }
    for (unsigned int g = 0; g < p.uBroughtCount; ++g)
    {
        Brought& b = w.akBrought[p.uBrought + g];
        float fBest = 0.0f;
        for (unsigned int r = 2; r < w.uRows; ++r)
        {
            const float fWeight = MatchRow(w, b.uType, w.akRows[r], b.dTerrain, bFree);
            if (fBest < fWeight)
            {
                fBest = fWeight;
                b.uRow = r;
            }
        }
        fTotal = Fround((double)fTotal + fBest);
    }
    *pfOut = fTotal;
    return fTotal > 0.0f || ZeroAllowed(w, p);
}

bool Affordable(const Work& w, const Proposal& p, const Facts& kFacts, bool bTargeted)
{
    float fAvailable = w.fBudget;
    if (w.fSeconds == 0.0f)
    {
        float fHorizon = bTargeted ? p.fTargetBuild : Fround(kFacts.fBuild / 2.0);
        fHorizon = w.fLimit < 0.0f ? fHorizon : std::min(fHorizon, w.fLimit);
        fAvailable = Fround((double)fAvailable + Fround((double)w.fIncome * fHorizon));
    }
    return !(fAvailable < Fround((double)w.fCost + (bTargeted ? p.fTargetCost : kFacts.fCost)));
}

bool Reject(Proposal& p, bool bForever)
{
    p.bErased = bForever;
    return false;
}

bool Judge(Work& w, Proposal& p)
{
    if (p.bErased)
    {
        return false;
    }
    const Facts& kFacts = FactsOf(p.uType);
    const bool bFree = p.uFree != kNone;
    const bool bBuy = !bFree && !w.pPlan->bMagic;
    const bool bPlaced = kFacts.bStructure || kFacts.bBase;
    const bool bTargeted = bPlaced && w.iTarget >= 0;
    if (bFree)
    {
        const double dNear = w.fMaxPath != 0.0f ? 1.0 - (double)w.akFree[p.uFree].fCost / w.fMaxPath : 0.0;
        p.afStage[kFreeStage] = Fround(2.0 + Fround(dNear));
    }
    if (bBuy && bTargeted && !p.bTargetQuote)
    {
        return Reject(p, true);
    }
    if (bBuy && !Affordable(w, p, kFacts, bTargeted))
    {
        return false;
    }
    if (!bFree && kFacts.iTech > TechOf(w.iPlayer))
    {
        return Reject(p, true);
    }
    p.afStage[kTechStage] = Fround(2.0 * kFacts.iTech / 5.0);
    if (!TeamWeight(w, p, kFacts, &p.afStage[kTeamStage]))
    {
        return false;
    }
    p.uSlot = FirstTeam(w, p, [&](unsigned int uSlot) { return Admits(w, kFacts, uSlot) && HasRoom(w, uSlot); });
    if (bFree)
    {
        p.afStage[kProductionStage] = 0.5f;
    }
    else if (kFacts.bStructure &&
             (w.iTarget < 0 || p.iInstances <= 0 || w.aiStructureRoom[DomainOf(kFacts)] <= 0))
    {
        return Reject(p, true);
    }
    else if (w.pPlan->bMagic)
    {
        if (!MagicAllowed(w, p.uType))
        {
            return Reject(p, true);
        }
        p.afStage[kProductionStage] = GalacticRandom::Float(0.0f, 1.0f);
    }
    else
    {
        if (p.fProduction == kRejected)
        {
            return Reject(p, true);
        }
        p.afStage[kProductionStage] = p.fProduction;
    }
    if (kFacts.bSpecial || (w.bHeroes && kFacts.bScript) || !p.bTerrain)
    {
        return Reject(p, true);
    }
    p.afStage[kTerrainStage] = Fround(p.dTerrain);
    if (w.pPlan->bIgnoreTarget)
    {
        p.afStage[kContrastStage] = GalacticRandom::Float(0.0f, Fround(kFacts.fPower / 500.0));
        return true;
    }
    return ContrastScore(w, p, bFree, &p.afStage[kContrastStage]);
}

Proposal* Best(Work& w)
{
    unsigned int uEligible = 0;
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        memset(p.afStage, 0, sizeof(p.afStage));
        p.uSlot = p.uRow = kNone;
        p.bRejected = !Judge(w, p);
        uEligible += p.bRejected ? 0 : 1;
    }
    Proposal* pBest = 0;
    float fBest = 0.0f;
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        Proposal& p = w.akProposals[i];
        if (p.bRejected)
        {
            continue;
        }
        if (w.uPicks > 0 && uEligible > 1 && p.uSelected * 2 >= w.uPicks)
        {
            --uEligible;
            continue;
        }
        float fScore = 0.0f;
        for (float fStage : p.afStage)
        {
            fScore = Fround((double)fScore + fStage);
        }
        fScore = Fround((double)fScore + GalacticAiSelect::Get_Survival_Rate(w.iPlayer, p.uType));
        if (!pBest || fBest < fScore)
        {
            pBest = &p;
            fBest = fScore;
        }
    }
    return pBest;
}

bool Fill(Work& w, unsigned int uSlot)
{
    if (w.uPlaces == kMaxPlaces)
    {
        return Overflow("filled places", kMaxPlaces);
    }
    const Place kPlace = {uSlot, w.uPicks - 1};
    w.akPlaces[w.uPlaces++] = kPlace;
    w.akPicks[w.uPicks - 1].bPlaced = true;
    return true;
}

bool Join(Work& w, const Proposal& p, Object uMember, int iShortSide, bool* pbJoined)
{
    const auto fnOpen = [&](unsigned int uSlot) { return HasRoom(w, uSlot) && Names(w, uSlot, uMember); };
    unsigned int uSlot = kNone;
    if (iShortSide >= 0)
    {
        uSlot = FirstTeam(w, p, [&](unsigned int uOpen) {
            return ForceOf(w, uOpen).bEscort == (iShortSide == 1) && fnOpen(uOpen);
        });
    }
    uSlot = uSlot == kNone ? FirstTeam(w, p, fnOpen) : uSlot;
    *pbJoined = uSlot != kNone;
    if (uSlot == kNone)
    {
        return true;
    }
    const Facts& kFacts = FactsOf(uMember);
    Slot& s = w.akSlots[uSlot];
    ++s.iCount;
    s.fCost = Fround((double)s.fCost + kFacts.fCost);
    ++w.aiForceSize[s.uForce];
    w.afForcePower[s.uForce] = Fround((double)w.afForcePower[s.uForce] + kFacts.fPower);
    return Fill(w, uSlot);
}

void Take(Work& w, unsigned int uRow, float fPower)
{
    w.akRows[uRow].dCurrent -= fPower;
    w.adBrought[uRow] += w.bBringing ? fPower : 0.0f;
}

void TakeTotal(Work& w, bool bGround, float fPower)
{
    for (unsigned int d = 0; d < w.uRows && d < 2; ++d)
    {
        Take(w, d, w.akRows[d].bGround == bGround ? fPower : 0.0f);
    }
}

void TakeStrength(Work& w, Object uType, unsigned int uRow, double dTerrain)
{
    const Facts& kFacts = FactsOf(uType);
    const float fPower = Fround((double)kFacts.fPower * GalacticAutoResolve::BonusFactor(w.afBonus, uType));
    if (uRow == kNone)
    {
        TakeTotal(w, kFacts.bFallbackGround, fPower);
        return;
    }
    const ContrastRow& r = w.akRows[uRow];
    const float fEffect = Fround((double)Fround(Weight(uType, r)) * (r.bGround ? Fround(dTerrain) : 1.0f));
    Take(w, uRow, Fround((double)fPower * fEffect));
    TakeTotal(w, r.bGround, fPower);
}

void TakeUnit(Work& w, Object uType, unsigned int uRow, double dTerrain, bool bPlaced)
{
    TakeStrength(w, uType, uRow, dTerrain);
    const Object uTransport = bPlaced ? FactsOf(uType).uTransport : kNoType;
    if (uTransport != kNoType)
    {
        TakeStrength(w, uTransport, kNone, 1.0);
    }
}

bool Update_Current_Contrast(Work& w, const Proposal& p)
{
    if (w.uGarrison + p.uBroughtCount > kMaxBrought)
    {
        return Overflow("brought units", kMaxBrought);
    }
    for (unsigned int g = w.uGarrison; g-- > 0;)
    {
        w.akGarrison[g + p.uBroughtCount].uRow = w.akGarrison[g].uRow;
    }
    for (unsigned int g = 0; g < p.uBroughtCount; ++g)
    {
        const Brought& b = w.akBrought[p.uBrought + g];
        w.akGarrison[w.uGarrison + g].uType = b.uType;
        w.akGarrison[w.uGarrison + g].dTerrain = b.dTerrain;
        w.akGarrison[g].uRow = b.uRow;
    }
    w.uGarrison += p.uBroughtCount;
    memset(w.adBrought, 0, sizeof(w.adBrought));
    GalacticAutoResolve::AddBonuses(w.akPicks[w.uPicks - 1].uType, w.afBonus);
    for (unsigned int r = 0; r < w.uRows; ++r)
    {
        w.akRows[r].dCurrent = w.akRows[r].dTarget;
    }
    for (unsigned int i = 0; i < w.uPicks; ++i)
    {
        const Pick& kPick = w.akPicks[i];
        TakeUnit(w, kPick.uType, kPick.uRow, kPick.dTerrain, kPick.bPlaced);
    }
    w.bBringing = true;
    for (unsigned int g = 0; g < w.uGarrison; ++g)
    {
        TakeStrength(w, w.akGarrison[g].uType, w.akGarrison[g].uRow, w.akGarrison[g].dTerrain);
    }
    w.bBringing = false;
    return true;
}

void Commit(Work& w, Proposal& p, const Facts& kFacts)
{
    if (!w.pPlan->bMagic)
    {
        w.fCurrentCost = Fround((double)w.fCurrentCost + kFacts.fCost);
        w.fCost = Fround((double)w.fCost + kFacts.fCost);
    }
    if (p.uFree != kNone)
    {
        w.fCost = Fround((double)w.fCost - kFacts.fCost);
        p.uFree = w.akFree[p.uFree].uNext;
        return;
    }
    if (kFacts.bStructure)
    {
        --p.iInstances;
        --w.aiStructureRoom[DomainOf(kFacts)];
    }
    if (w.pPlan->bMagic)
    {
        return;
    }
    const bool bOnTarget = OnTarget(w, kFacts);
    const Producer* const pProducer = bOnTarget ? 0 : BestProducer(w, p);
    if (!bOnTarget && !pProducer)
    {
        return;
    }
    const unsigned int uSite = bOnTarget ? (unsigned int)w.iTarget : pProducer->uPlanet;
    float fBuild = bOnTarget ? p.fTargetBuild : pProducer->fBuild;
    w.akPicks[w.uPicks - 1].uSite = uSite + 1;
    if (bOnTarget)
    {
        const unsigned short* pusSites = 0;
        GalacticAiReach::Sites(w.iPlayer, uSite, w.eReach, &pusSites);
        fBuild = pusSites[0] == uSite ? fBuild : GalacticProduction::Seconds(w.iPlayer, pusSites[0], p.uType);
        w.fStructures = Fround((double)w.fStructures + fBuild);
        if (pusSites[0] != uSite)
        {
            return;
        }
    }
    float& rQueue = w.aafQueue[uSite][DomainOf(kFacts)];
    rQueue = Fround((double)rQueue + fBuild);
    w.fLongestQueue = std::max(w.fLongestQueue, rQueue);
}

bool Choose(Work& w, Proposal& p)
{
    if (w.uPicks == GalacticAi::kMaxUnits)
    {
        return Overflow("units", GalacticAi::kMaxUnits);
    }
    int iShortSide = -1;
    if (w.uRows && w.bTwoSides && SideMet(w, false) != SideMet(w, true))
    {
        iShortSide = SideMet(w, false) ? 1 : 0;
    }
    const Facts& kFacts = FactsOf(p.uType);
    const Pick kPick = {p.uType, p.uFree != kNone ? (int)w.akFree[p.uFree].uObject : -1, false, p.uRow, p.dTerrain,
                        GalacticAi::kNoSite};
    w.akPicks[w.uPicks++] = kPick;
    ++p.uSelected;
    bool bJoined = false;
    Mask& rMask = w.auForceMask[w.akSlots[p.uSlot].uForce];
    rMask |= GalacticAutoResolve::TypeMask(p.uType);
    if (!Join(w, p, p.uType, iShortSide, &bJoined))
    {
        return false;
    }
    if (!bJoined && w.bHeroes && kFacts.bHero && (kFacts.bSpecial || kFacts.bScript))
    {
        ++w.akSlots[p.uSlot].iCount;
        if (!Fill(w, p.uSlot))
        {
            return false;
        }
    }
    for (unsigned int g = 0; g < p.uBroughtCount; ++g)
    {
        const Object uBrought = w.akBrought[p.uBrought + g].uType;
        rMask |= GalacticAutoResolve::TypeMask(uBrought);
        if (!Join(w, p, uBrought, iShortSide, &bJoined))
        {
            return false;
        }
    }
    Commit(w, p, kFacts);
    w.fSeconds = std::max(w.fLongestQueue, w.fStructures);
    w.fBudget = w.fSeconds > 0.0f ? Resources(w, w.fSeconds) : w.fBudget;
    return !w.uRows || Update_Current_Contrast(w, p);
}

bool Valid(const Work& w)
{
    bool bRequired = false;
    for (unsigned int i = 0; i < w.uSlots; ++i)
    {
        if (w.akSlots[i].iCount < TeamOf(w, i).iMin)
        {
            return false;
        }
    }
    for (unsigned int f = 0; f < w.pPlan->kForces.uCount; ++f)
    {
        const Force& kForce = GalacticAiData::ForceAt(w.pPlan->kForces.uFirst + f);
        bRequired = bRequired || kForce.bRequired;
        if (w.aiForceSize[f] < kForce.iMinSize || w.afForcePower[f] < kForce.fMinForce)
        {
            return false;
        }
    }
    return w.fCurrentCost >= Minimum_Cost(w) && !MissingCategory(w, ~0ull) &&
           (w.pPlan->bIgnoreTarget || ContrastMet(w)) && (w.uPicks || bRequired);
}

bool Publish(const Work& w, GalacticAi::Estimate* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    pOut->fCost = w.fCost;
    pOut->fSeconds = w.fSeconds;
    memcpy(pOut->abAttempted, w.abAttempted, sizeof(pOut->abAttempted));
    memcpy(pOut->adBrought, w.adBrought, sizeof(pOut->adBrought));
    const auto fnAdd = [&](unsigned int uPick, unsigned int uForce) {
        if (pOut->uUnits == GalacticAi::kMaxUnits)
        {
            return Overflow("units", GalacticAi::kMaxUnits);
        }
        const Pick& kPick = w.akPicks[uPick];
        const unsigned int uSerial =
            kPick.iObject >= 0 ? GalacticSim::ObjectAt((unsigned int)kPick.iObject).uSerial : 0;
        const GalacticAi::Unit kUnit = {kPick.uType, uForce, kPick.iObject, uPick, uSerial, kPick.uRow,
                                        kPick.uSite};
        pOut->akUnits[pOut->uUnits++] = kUnit;
        return true;
    };
    unsigned int uForce = kNone;
    bool abTaken[GalacticAi::kMaxUnits];
    for (unsigned int s = 0; s < w.uSlots; ++s)
    {
        if (w.akSlots[s].uForce != uForce)
        {
            uForce = w.akSlots[s].uForce;
            memset(abTaken, 0, sizeof(abTaken));
        }
        for (unsigned int i = 0; i < w.uPlaces; ++i)
        {
            const Place& kPlace = w.akPlaces[i];
            if (kPlace.uSlot != s || abTaken[kPlace.uPick])
            {
                continue;
            }
            abTaken[kPlace.uPick] = true;
            if (!fnAdd(kPlace.uPick, uForce))
            {
                return false;
            }
        }
    }
    for (unsigned int i = 0; i < w.uPicks; ++i)
    {
        if (!w.akPicks[i].bPlaced && !fnAdd(i, GalacticAi::kNoForce))
        {
            return false;
        }
    }
    return true;
}

bool Run(Work& w, const GalacticAiGoals::Goal& kGoal, bool bInitial)
{
    const GalacticAiData::Goal& kType = GalacticAiData::GoalAt(kGoal.uGoal);
    const GalacticAiBudget::Account& kAccount = GalacticAiBudget::AccountOf(kGoal.iPlayer);
    w.iPlayer = kGoal.iPlayer;
    w.iTarget = kGoal.iTarget;
    w.pPlan = &GalacticAiData::PlanAt(kGoal.uPlan);
    w.eReach = (GalacticAiData::Reach)kType.uReach;
    w.fCash = kAccount.akCategories[kGoal.uCategory].fAvailableCash;
    w.fIncome = kAccount.akCategories[kGoal.uCategory].fAvailableIncome;
    w.fLimit = Fround(kType.dTimeLimit);
    w.fBudget = Resources(w, 0.0f);
    w.fCost = w.pPlan->fAdditionalCost;
    w.fCurrentCost = w.fCost;
    w.fTargetBudget = std::max(Minimum_Cost(w), Resources(w, std::max(w.fLimit, 0.0f)));
    if (!w.pPlan->kForces.uCount || !kAccount.akCategories[kGoal.uCategory].bExists || !ReadTeams(w) ||
        !ReadContrast(w, GalacticAiGoals::PlanFailures(w.iPlayer, kGoal.uPlan, w.iTarget)) || !ReadProducers(w, bInitial) ||
        !ReadBrought(w))
    {
        return false;
    }
    Adjust_Proposal_Units(w);
    ReadPlaces(w);
    ReadFree(w, kGoal.uSerial, bInitial);
    Find_Contrast_Weight(w);
    Proposal* pBest = Best(w);
    while (pBest && pBest->uSlot != kNone)
    {
        if (!Choose(w, *pBest))
        {
            return false;
        }
        pBest = Best(w);
    }
    return Valid(w);
}
}

bool GalacticAiSelect::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uTypes = FocDatabase::ObjectCount();
    spState->uCarriers = ReadCarriers(0, 0);
    spState->pFacts = (Facts*)EawAlloc((spState->uTypes + 1) * sizeof(Facts));
    spState->pusProposal = (unsigned short*)EawAlloc((spState->uTypes + 1) * sizeof(unsigned short));
    spState->pCarriers = (Carrier*)EawAlloc((spState->uCarriers + 1) * sizeof(Carrier));
    const size_t uSurvivals = (spState->uTypes + 1) * FocCampaign::kMaxPlayers * sizeof(Survival);
    spState->pSurvivals = (Survival*)EawAlloc(uSurvivals);
    if (!spState->pFacts || !spState->pusProposal || !spState->pCarriers || !spState->pSurvivals)
    {
        return false;
    }
    memset(spState->pFacts, 0, (spState->uTypes + 1) * sizeof(Facts));
    memset(spState->pusProposal, 0, (spState->uTypes + 1) * sizeof(unsigned short));
    memset(spState->pSurvivals, 0, uSurvivals);
    spState->uCarriers = ReadCarriers(spState->pCarriers, spState->uCarriers);
    return true;
}

void GalacticAiSelect::End()
{
    if (spState)
    {
        for (auto& akQueues : spState->aakPotential)
        {
            for (PotentialQueue& q : akQueues)
            {
                EawFree(q.pItems);
            }
        }
        EawFree(spState->pFacts);
        EawFree(spState->pusProposal);
        EawFree(spState->pCarriers);
        EawFree(spState->pSurvivals);
    }
    EawFree(spState);
    spState = 0;
}

bool GalacticAiSelect::Select(const GalacticAiGoals::Goal& kGoal, bool bInitial, GalacticAi::Estimate* pOut)
{
    Work& w = spState->kWork;
    memset(&w, 0, sizeof(w));
    static_assert(GalacticAiData::kMaxForces == GalacticAi::kMaxStages, "one stage per task force");
    std::fill(w.auStages, w.auStages + GalacticAi::kMaxStages, GalacticAi::kNoStage);
    const bool bValid = Run(w, kGoal, bInitial) && Publish(w, pOut);
    memcpy(pOut->auStages, w.auStages, sizeof(pOut->auStages));
    Peaks& kPeaks = spState->kPeaks;
    kPeaks.uSlots = std::max(kPeaks.uSlots, w.uSlots);
    kPeaks.uProposals = std::max(kPeaks.uProposals, w.uProposals);
    kPeaks.uEntries = std::max(kPeaks.uEntries, w.uEntries);
    kPeaks.uProducers = std::max(kPeaks.uProducers, w.uProducers);
    kPeaks.uBrought = std::max(kPeaks.uBrought, w.uBrought);
    kPeaks.uPlaces = std::max(kPeaks.uPlaces, w.uPlaces);
    for (unsigned int i = 0; i < w.uProposals; ++i)
    {
        spState->pusProposal[w.akProposals[i].uType] = 0;
    }
    return bValid;
}

bool GalacticAiSelect::Holds(const GalacticAiGoals::Goal& kGoal)
{
    Work& w = spState->kWork;
    const GalacticAi::Estimate& kEstimate = kGoal.kEstimate;
    w.iPlayer = kGoal.iPlayer;
    w.iTarget = kGoal.iTarget;
    w.pPlan = &GalacticAiData::PlanAt(kGoal.uPlan);
    w.uRows = 0;
    w.bBringing = false;
    memcpy(w.abAttempted, kEstimate.abAttempted, sizeof(w.abAttempted));
    if (w.iTarget < 0 || w.pPlan->bIgnoreTarget ||
        !ReadContrast(w, GalacticAiGoals::PlanFailures(w.iPlayer, kGoal.uPlan, w.iTarget)))
    {
        return true;
    }
    Object auTypes[GalacticAi::kMaxUnits];
    memset(w.afBonus, 0, sizeof(w.afBonus));
    for (unsigned int i = 0; i < kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kEstimate.akUnits[i];
        auTypes[i] = kUnit.uType;
        if (kUnit.iObject >= 0 && GalacticSim::ObjectAt((unsigned int)kUnit.iObject).uSerial == kUnit.uSerial)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt((unsigned int)kUnit.iObject);
            auTypes[i] = !kObject.bAlive || kObject.iOwner != w.iPlayer ? auTypes[i]
                         : kObject.uCarries != kNoType                  ? kObject.uCarries
                                                                        : kObject.uType;
        }
        GalacticAutoResolve::AddBonuses(auTypes[i], w.afBonus);
    }
    bool abTaken[GalacticAi::kMaxUnits] = {};
    for (unsigned int i = 0; i < kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kEstimate.akUnits[i];
        if (kUnit.uPick >= GalacticAi::kMaxUnits || abTaken[kUnit.uPick])
        {
            continue;
        }
        abTaken[kUnit.uPick] = true;
        TakeUnit(w, auTypes[i], kUnit.uRow, GalacticAutoResolve::TerrainFactor(auTypes[i], (unsigned int)w.iTarget),
                 kUnit.uForce != GalacticAi::kNoForce);
    }
    for (unsigned int r = 0; r < w.uRows; ++r)
    {
        w.akRows[r].dCurrent -= kEstimate.adBrought[r];
    }
    return ContrastMet(w);
}

float GalacticAiSelect::Get_Linear_Build_Time(const GalacticAiGoals::Goal& kGoal)
{
    Object auTypes[GalacticAi::kMaxUnits];
    std::fill(auTypes, auTypes + GalacticAi::kMaxUnits, kNoType);
    for (unsigned int i = 0; i < kGoal.kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kGoal.kEstimate.akUnits[i];
        if (kUnit.uPick < GalacticAi::kMaxUnits)
        {
            auTypes[kUnit.uPick] = kUnit.uType;
        }
    }
    float fTotal = 0.0f;
    for (Object uType : auTypes)
    {
        fTotal = uType != kNoType ? Fround((double)fTotal + FactsOf(uType).fBuild) : fTotal;
    }
    return Fround((double)fTotal *
                  Fround(GalacticAiData::Get_Difficulty_Adjustment(kGoal.iPlayer).dBuildTime));
}

void GalacticAiSelect::Register_Unit_Survival(int iPlayer, Object uType, bool bSurvived)
{
    if (spState && uType < spState->uTypes && GalacticAiData::Plays(iPlayer))
    {
        Survival& kSurvival = SurvivalOf(iPlayer, uType);
        kSurvival.uSurvived += bSurvived ? 1 : 0;
        ++kSurvival.uTotal;
    }
}

float GalacticAiSelect::Get_Survival_Rate(int iPlayer, Object uType)
{
    const Survival& kSurvival = SurvivalOf(iPlayer, uType);
    return kSurvival.uTotal ? Fround((double)kSurvival.uSurvived / kSurvival.uTotal) : 1.0f;
}

const GalacticAiSelect::Peaks& GalacticAiSelect::GetPeaks()
{
    return spState->kPeaks;
}

Object GalacticAiSelect::StationProposal(Object uType, int iTarget)
{
    if (iTarget < 0 || !FactsOf(uType).bStation)
    {
        return uType;
    }
    const unsigned int uTarget = (unsigned int)iTarget;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uTarget);
    Object uNext = kNoType;
    if (kPlanet.uStation != kNoType)
    {
        uNext = FirstNamed(kPlanet.uStation, "Next_Level_Base");
    }
    else if (kPlanet.iControlPlayer >= 0)
    {
        const char* const pcFaction = FocDatabase::Name(GalacticSim::FactionOf(kPlanet.iControlPlayer));
        uNext = GalacticTypes::SameName(pcFaction, "Rebel")    ? TypeNamed("Rebel_Star_Base_1")
                : GalacticTypes::SameName(pcFaction, "Empire") ? TypeNamed("Empire_Star_Base_1")
                                                               : kNoType;
    }
    if (uNext == kNoType)
    {
        return uType;
    }
    const int iMost = FocDatabase::GetInt(kPlanet.uType, "Max_Space_Base", 5);
    const int iCurrent = kPlanet.uStation != kNoType ? kPlanet.iStationLevel : 0;
    int iLevel = kPlanet.iControlPlayer >= 0 && iCurrent < std::max(iMost, 5) ? iCurrent + 1 : 0;
    iLevel = std::min(iLevel, iMost);
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        unsigned int uQueued = 0;
        const GalacticProduction::Entry* const pQueue =
            GalacticProduction::Queue(uTarget, (GalacticProduction::Domain)d, &uQueued);
        for (unsigned int i = 0; i < uQueued; ++i)
        {
            iLevel = FactsOf(pQueue[i].uType).bStation ? 0 : iLevel;
        }
    }
    return FocDatabase::GetInt(uNext, "Base_Level", 0) <= iLevel ? uNext : uType;
}

bool GalacticAiSelect::Structure(Object uType)
{
    return FactsOf(uType).bStructure || FactsOf(uType).bBase;
}

bool GalacticAiSelect::Company(Object uType)
{
    return FactsOf(uType).bCompany;
}

bool GalacticAiSelect::Ordinary(Object uType)
{
    return !FactsOf(uType).bHero && !FactsOf(uType).bLobs;
}

float GalacticAiSelect::PlainPrice(Object uType)
{
    return (float)JsMath::Trunc(FactsOf(uType).fCost);
}

bool GalacticAiSelect::CanJump(Object uType)
{
    return Jumps(uType, FactsOf(uType).bCompany);
}

float GalacticAiSelect::JumpSpeed(Object uType, int iPlayer)
{
    const float fFactor = NumberOf(GalacticSim::FactionOf(iPlayer), "Hyperspace_Speed_Factor", 0.07f);
    return Fround((double)Fround((double)FactsOf(uType).fSpeed * fFactor) * GalacticClock::kLogicFps);
}

float GalacticAiSelect::Distance(unsigned int uFrom, unsigned int uTo)
{
    const float* const pfFrom = GalacticSim::Start().akPlanets[uFrom].afPos;
    const float* const pfTo = GalacticSim::Start().akPlanets[uTo].afPos;
    float fSum = 0.0f;
    for (unsigned int i = 0; i < 3; ++i)
    {
        const float fDelta = Fround((double)pfFrom[i] - pfTo[i]);
        fSum = Fround((double)fSum + Fround((double)fDelta * fDelta));
    }
    return Fround(sqrt((double)fSum));
}

bool GalacticAiSelect::Free(int iPlayer, unsigned int uObject)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    return kObject.bAlive && kObject.iOwner == iPlayer && spState->akHolds[uObject].uAssigned == kNoGoal &&
           (kObject.uKind == FocCampaign::kForceFleet || kObject.uKind == FocCampaign::kForceGarrison);
}

const GalacticAiSelect::Hold& GalacticAiSelect::HoldOf(unsigned int uObject)
{
    return spState->akHolds[uObject];
}

void GalacticAiSelect::Ignore_Reservations(unsigned int uGoal)
{
    for (Hold& kHold : spState->akHolds)
    {
        kHold.uReserved = kHold.uReserved == uGoal ? kNoGoal : kHold.uReserved;
    }
    ForEachPlanned(uGoal, [](Planned& kItem) { kItem.bIgnored = true; });
}

void GalacticAiSelect::Release_Single_Free_Store_Unit(unsigned int uObject)
{
    spState->akHolds[uObject].uReserved = kNoGoal;
}

bool GalacticAiSelect::Test_Free_Store_Units(const GalacticAiGoals::Goal& kGoal)
{
    for (unsigned int i = 0; i < kGoal.kEstimate.uUnits; ++i)
    {
        const GalacticAi::Unit& kUnit = kGoal.kEstimate.akUnits[i];
        if (kUnit.iObject < 0 || !Free(kGoal.iPlayer, (unsigned int)kUnit.iObject) ||
            GalacticSim::ObjectAt((unsigned int)kUnit.iObject).uSerial != kUnit.uSerial)
        {
            continue;
        }
        const unsigned int uReserved = spState->akHolds[kUnit.iObject].uReserved;
        if (uReserved != kNoGoal && uReserved != kGoal.uSerial)
        {
            return false;
        }
    }
    return true;
}

void GalacticAiSelect::Remove_Potential_Queue_Item(unsigned int uPlanet, GalacticProduction::Domain eDomain,
                                                   Object uType, unsigned int uGoal)
{
    PotentialQueue& q = spState->aakPotential[uPlanet][eDomain];
    for (unsigned int i = 0; i < q.uCount; ++i)
    {
        if (q.pItems[i].uType == uType && q.pItems[i].uGoal == uGoal)
        {
            q.pItems[i].uType = kNoType;
            return;
        }
    }
}

void GalacticAiSelect::Reserve(int iPlayer, unsigned int uGoal, GalacticAi::Estimate& kEstimate)
{
    Ignore_Reservations(uGoal);
    ForEachPlanned(uGoal, [&kEstimate](Planned& kItem) {
        kItem.bIgnored = false;
        kItem.uType = kEstimate.bReserved ? kItem.uType : kNoType;
    });
    for (unsigned int uPick = 0; !kEstimate.bReserved && uPick < GalacticAi::kMaxUnits; ++uPick)
    {
        const GalacticAi::Unit* const pUnits = kEstimate.akUnits;
        const GalacticAi::Unit* const pEnd = pUnits + kEstimate.uUnits;
        const GalacticAi::Unit* const pUnit = std::find_if(
            pUnits, pEnd, [uPick](const GalacticAi::Unit& kUnit) { return kUnit.uPick == uPick; });
        if (pUnit != pEnd && pUnit->uSite != GalacticAi::kNoSite)
        {
            Add_Potential_Queue_Item(
                spState->aakPotential[pUnit->uSite - 1][DomainOf(FactsOf(pUnit->uType))], pUnit->uType, uGoal);
        }
    }
    kEstimate.bReserved = true;
    for (unsigned int i = 0; i < kEstimate.uUnits; ++i)
    {
        const int iObject = kEstimate.akUnits[i].iObject;
        if (iObject >= 0 && Free(iPlayer, (unsigned int)iObject) &&
            GalacticSim::ObjectAt((unsigned int)iObject).uSerial == kEstimate.akUnits[i].uSerial &&
            spState->akHolds[iObject].uReserved == kNoGoal)
        {
            spState->akHolds[iObject].uReserved = uGoal;
        }
    }
}

void GalacticAiSelect::Assign(unsigned int uObject, unsigned int uGoal, unsigned int uForce)
{
    const Hold kHold = {kNoGoal, uGoal, uForce, kNoPool};
    spState->akHolds[uObject] = kHold;
}

void GalacticAiSelect::Release(unsigned int uObject)
{
    if (!spState)
    {
        return;
    }
    const Hold kHold = {kNoGoal, kNoGoal, 0, kNoPool};
    spState->akHolds[uObject] = kHold;
}

bool GalacticAiSelect::Admit(int iPlayer, unsigned int uObject)
{
    if (!Free(iPlayer, uObject) || spState->akHolds[uObject].iPool == iPlayer + 1)
    {
        return false;
    }
    spState->akHolds[uObject].iPool = iPlayer + 1;
    return true;
}

bool GalacticAiSelect::Pooled(int iPlayer, unsigned int uObject)
{
    return Free(iPlayer, uObject) && spState->akHolds[uObject].iPool == iPlayer + 1;
}

void GalacticAiSelect::ReleaseGoal(unsigned int uGoal)
{
    ForEachPlanned(uGoal, [](Planned& kItem) { kItem.uType = kNoType; });
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (spState->akHolds[i].uReserved == uGoal || spState->akHolds[i].uAssigned == uGoal)
        {
            Release(i);
        }
    }
}
