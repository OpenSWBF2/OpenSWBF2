#include "EawFL/GalacticFog.h"

#include <math.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"

namespace
{
using FocCampaign::kMaxPlanets;
using FocCampaign::kMaxPlayers;

const unsigned int kFps = 30;
const unsigned int kMaxSpyDepth = 8;
using GalacticTypes::kBribery;
using GalacticTypes::kIntimidation;

enum SpyKind
{
    kSpyUnknown,
    kSpyNone,
    kSpyAutomatic
};

struct PlayerFacts
{
    bool bAi;
    bool bBenefits;
    unsigned int uDefault;
    int iMinimumLevel;
};

struct PlanetFacts
{
    bool bSpaceStealth;
    bool bGroundStealth;
    bool bAutoReveal;
};

struct State
{
    unsigned int uPlayers;
    unsigned int uPlanets;
    unsigned int uThreshold;
    unsigned int uSources;
    unsigned int uRefused;
    unsigned int uNeighbours;
    PlayerFacts akPlayers[kMaxPlayers];
    PlanetFacts akPlanets[kMaxPlanets];
    GalacticFog::Record akRecords[kMaxPlayers][kMaxPlanets];
    GalacticFog::Source akSources[GalacticFog::kMaxSources];
    unsigned int auNeighbourStart[kMaxPlanets + 1];
    unsigned short auNeighbours[GalacticFog::kMaxNeighbours];
    unsigned char aucSpies[GalacticSim::kMaxObjects];
    bool abTouched[kMaxPlanets];
    bool abExpired[kMaxPlayers][kMaxPlanets];
};

State* spState;

struct See
{
    const char* pcTag;
    unsigned int uBits;
};

const See kakSees[] = {
    {"See_Base_Levels", GalacticFog::kGroundLevel | GalacticFog::kSpaceLevel},
    {"See_Credit_Income", GalacticFog::kIncome},
    {"See_Credit_Income_Breakdown", GalacticFog::kIncomeBreakdown},
    {"See_Num_Fleets", GalacticFog::kFleetPresence | GalacticFog::kFleetCount},
    {"See_Most_Powerful_Ship", GalacticFog::kStrongestShip},
    {"See_Fleet_Contents", GalacticFog::kFleetContents},
    {"See_Num_Ground_Companies", GalacticFog::kGroundCount},
    {"See_Ground_Company_Contents", GalacticFog::kGroundContents},
    {"See_Special_Structures", GalacticFog::kStructures},
    {"See_Political_Control", GalacticFog::kPoliticalControl},
    {"See_Political_Control_Breakdown", GalacticFog::kPoliticalBreakdown},
    {"See_Current_Production", GalacticFog::kProduction},
    {"See_Minor_Stealth_Heroes", GalacticFog::kMinorStealth},
    {"See_Major_Stealth_Heroes", GalacticFog::kMajorStealth},
    {"See_Force_Sensitive_Heroes", GalacticFog::kForceSensitive},
    {"See_Super_Weapons", GalacticFog::kSuperweapon},
};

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
    unsigned int uMask = 0;
    for (unsigned int i = 0; i < sizeof(kakSees) / sizeof(kakSees[0]); ++i)
    {
        uMask |= Yes(GalacticTypes::NodeValue(uAbility, kakSees[i].pcTag)) ? kakSees[i].uBits : 0u;
    }
    return GalacticFog::ValidatedMask(uMask);
}

template <class Fn> void WalkSpies(FocDatabase::Object uType, unsigned int uDepth, unsigned int& uIndex, Fn fnSpy)
{
    if (uType == FocDatabase::kNone)
    {
        return;
    }
    const float fRange = FocDatabase::GetFloat(uType, "Galactic_Influence_Range", 0.0f);
    GalacticTypes::ForEachOwnAbility(uType, "System_Spy_Ability", [&](FocDatabase::Node uAbility) {
        ++uIndex;
        const char* const pcStyle = GalacticTypes::NodeValue(uAbility, "Activation_Style");
        if (!NotNo(GalacticTypes::NodeValue(uAbility, "Initially_Enabled")) || !pcStyle ||
            !GalacticTypes::SameName(pcStyle, "Galactic_Automatic"))
        {
            return;
        }
        const unsigned int uMask = AbilityMask(uAbility);
        if (uMask)
        {
            fnSpy(uIndex, uMask, fRange);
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
            WalkSpies(uChild, uDepth + 1, uIndex, fnSpy);
        }
        return true;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
}

FocDatabase::Object TrueType(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType;
}

FocDatabase::Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players() ? GalacticSim::Player(iPlayer).uFaction
                                                                           : FocDatabase::kNone;
}

bool Allied(int iPlayer, int iOther)
{
    if (iPlayer < 0 || iOther < 0)
    {
        return false;
    }
    return iPlayer == iOther || GalacticTypes::Allied(FactionOf(iPlayer), FactionOf(iOther));
}

bool Corrupted(unsigned int uPlanet)
{
    return GalacticCorruption::Corrupted(uPlanet);
}

const float* Position(unsigned int uPlanet)
{
    return GalacticSim::Start().akPlanets[uPlanet].afPos;
}

bool Nearby(const float* pfA, const float* pfB, float fRange)
{
    if (fRange == 0.0f)
    {
        return true;
    }
    double dSum = 0.0;
    for (unsigned int i = 0; i < 3; ++i)
    {
        const double dDelta = (double)pfA[i] - (double)pfB[i];
        dSum += dDelta * dDelta;
    }
    return dSum < (double)fRange * (double)fRange;
}

bool SpyReaches(unsigned int uCenter, unsigned int uTarget, float fRange)
{
    if (GalacticSim::Start().akPlanets[uTarget].bBackground)
    {
        return false;
    }
    return fRange <= 0.0f ? uTarget == uCenter : Nearby(Position(uCenter), Position(uTarget), fRange);
}

GalacticFog::Record& Rec(int iPlayer, unsigned int uPlanet)
{
    return spState->akRecords[iPlayer][uPlanet];
}

struct Presence
{
    bool bFleet;
    bool bReveal;
};

Presence PresenceOf(int iPlayer, unsigned int uPlanet)
{
    Presence kPresence = {false, false};
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.uPlanet != uPlanet || kFleet.iOwner != iPlayer)
        {
            continue;
        }
        kPresence.bFleet = true;
        kPresence.bReveal = kPresence.bReveal || (kFleet.uMembers > 0 && !GalacticFleets::SkipsSpaceCombat(i));
    }
    return kPresence;
}

bool Superweapon(FocDatabase::Object uType)
{
    static const GalacticAutoResolve::Mask suSuper = GalacticAutoResolve::CategoryMask("Super");
    const char* const pcList = uType != FocDatabase::kNone ? FocDatabase::Get(uType, "CategoryMask") : 0;
    return pcList && (GalacticAutoResolve::CategoryMask(pcList) & suSuper) != 0;
}

bool FleetSuperweapon(unsigned int uFleet)
{
    for (unsigned int u = GalacticFleets::First(uFleet); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.bAlive && (Superweapon(kObject.uType) || Superweapon(kObject.uCarries)))
        {
            return true;
        }
    }
    return false;
}

FocDatabase::Object StrongestShip(unsigned int uPlanet, int iViewer)
{
    FocDatabase::Object uBest = FocDatabase::kNone;
    float fBest = -1.0f;
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.uPlanet != uPlanet || Allied(iViewer, kFleet.iOwner) ||
            GalacticPaths::AllStealth(i))
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(i); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            const float fDamage = kObject.bAlive ? FocDatabase::GetFloat(kObject.uType, "Damage", 0.0f) : -1.0f;
            if (fDamage > fBest)
            {
                fBest = fDamage;
                uBest = TrueType(kObject);
            }
        }
    }
    return uBest;
}

bool SuperweaponAt(unsigned int uPlanet)
{
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (kFleet.bAlive && !kFleet.bOnLeg && kFleet.uPlanet == uPlanet && FleetSuperweapon(i))
        {
            return true;
        }
    }
    return false;
}

bool Landed(const GalacticSim::SimObject& kObject, unsigned int uPlanet)
{
    return kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uFleet == GalacticFleets::kNoFleet &&
           kObject.uPlanet == uPlanet;
}

unsigned int LandedCount(unsigned int uPlanet, int iOwner)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        uCount += Landed(kObject, uPlanet) && (iOwner < 0 || kObject.iOwner == iOwner) ? 1u : 0u;
    }
    return uCount;
}

bool Matches(const GalacticFog::Source& kSource, int iPlayer, unsigned int uPlanet)
{
    return kSource.iPlayer == iPlayer && kSource.uPlanet == uPlanet;
}

template <class Fn> unsigned int RemoveIf(Fn fnRemove)
{
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < spState->uSources; ++i)
    {
        const GalacticFog::Source& kSource = spState->akSources[i];
        if (fnRemove(kSource))
        {
            spState->abTouched[kSource.uPlanet] = true;
            continue;
        }
        spState->akSources[uKept++] = kSource;
    }
    const unsigned int uRemoved = spState->uSources - uKept;
    spState->uSources = uKept;
    return uRemoved;
}

bool Append(int iPlayer, unsigned int uPlanet, unsigned int uSource, unsigned int uAbility, unsigned int uMask,
            unsigned int uFinal)
{
    if (spState->uSources >= GalacticFog::kMaxSources)
    {
        ++spState->uRefused;
        EawLog("fog: the intelligence source table is full (%u), source %u ability %u for player %d at %s refused",
               GalacticFog::kMaxSources, uSource, uAbility, iPlayer, GalacticSim::PlanetName(uPlanet));
        return false;
    }
    GalacticFog::Source& kSource = spState->akSources[spState->uSources++];
    kSource.iPlayer = iPlayer;
    kSource.uPlanet = uPlanet;
    kSource.uSource = uSource;
    kSource.uAbility = uAbility;
    kSource.uMask = uMask;
    kSource.uFinal = uFinal;
    spState->abTouched[uPlanet] = true;
    return true;
}

void Refresh(int iPlayer, unsigned int uPlanet, unsigned int uFrame, bool bClear)
{
    GalacticFog::Record& kRecord = Rec(iPlayer, uPlanet);
    const PlayerFacts& kFacts = spState->akPlayers[iPlayer];
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (bClear && !kFacts.bAi)
    {
        kRecord.uMask = 0;
        kRecord.fApparentControl = 0.0f;
        kRecord.iApparentOwner = -1;
    }
    const unsigned int uPrevious = kRecord.uMask;
    kRecord.uRefresh = uFrame;
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < spState->uSources; ++i)
    {
        const GalacticFog::Source& kSource = spState->akSources[i];
        if (Matches(kSource, iPlayer, uPlanet) && kSource.uFinal < uFrame)
        {
            continue;
        }
        spState->akSources[uKept++] = kSource;
    }
    spState->uSources = uKept;
    unsigned int uMask = kPlanet.iOwner == iPlayer
                             ? (kFacts.bAi ? GalacticFog::kAllIntelligence : GalacticFog::kOwnerIntelligence)
                             : kFacts.uDefault;
    if (kFacts.bAi && kPlanet.iOwner != iPlayer)
    {
        if (PresenceOf(iPlayer, uPlanet).bFleet)
        {
            uMask |= GalacticFog::kFleetPresence | GalacticFog::kFleetCount | GalacticFog::kFleetContents;
        }
        if (LandedCount(uPlanet, iPlayer))
        {
            uMask |= GalacticFog::kOwnership | GalacticFog::kFleetPresence | GalacticFog::kGroundCount |
                     GalacticFog::kGroundContents;
        }
    }
    for (unsigned int i = 0; i < spState->uSources; ++i)
    {
        const GalacticFog::Source& kSource = spState->akSources[i];
        uMask |= Matches(kSource, iPlayer, uPlanet) ? kSource.uMask : 0u;
    }
    kRecord.uMask = uMask;
    if ((uPrevious & GalacticFog::kOwnership) && !(uMask & GalacticFog::kOwnership))
    {
        kRecord.iApparentOwner = kPlanet.iControlPlayer;
    }
    if ((uPrevious & GalacticFog::kPoliticalControl) && !(uMask & GalacticFog::kPoliticalControl))
    {
        kRecord.fApparentControl = kPlanet.fControl;
    }
}

void RefreshTouched(unsigned int uFrame)
{
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        if (!spState->abTouched[p])
        {
            continue;
        }
        spState->abTouched[p] = false;
        for (unsigned int i = 0; i < spState->uPlayers; ++i)
        {
            Refresh((int)i, p, uFrame, true);
        }
    }
}

void ClearTouched()
{
    memset(spState->abTouched, 0, sizeof(spState->abTouched));
}

void PlanetSpyTransition(unsigned int uPlanet, int iOldOwner, int iNewOwner, unsigned int uFrame)
{
    ClearTouched();
    bool bChanged = false;
    unsigned int uIndex = 0;
    WalkSpies(GalacticSim::Start().akPlanets[uPlanet].uType, kMaxSpyDepth, uIndex,
              [&](unsigned int uAbility, unsigned int uMask, float fRange) {
                  for (unsigned int t = 0; t < spState->uPlanets; ++t)
                  {
                      if (!SpyReaches(uPlanet, t, fRange))
                      {
                          continue;
                      }
                      const unsigned int uSource = GalacticFog::kPlanetSource | uPlanet;
                      if (iOldOwner >= 0)
                      {
                          bChanged = RemoveIf([&](const GalacticFog::Source& k) {
                                         return k.iPlayer == iOldOwner && k.uPlanet == t && k.uSource == uSource &&
                                                k.uAbility == uAbility;
                                     }) != 0 ||
                                     bChanged;
                      }
                      if (iNewOwner >= 0)
                      {
                          bChanged = Append(iNewOwner, t, uSource, uAbility, uMask, GalacticFog::kForever) || bChanged;
                      }
                  }
              });
    if (bChanged)
    {
        EawLog("fog: planet spy %s moves from %s to %s frame %u", GalacticSim::PlanetName(uPlanet),
               GalacticSim::PlayerName(iOldOwner), GalacticSim::PlayerName(iNewOwner), GalacticClock::SyncFrame());
        RefreshTouched(uFrame);
    }
    ClearTouched();
}

void Reveal(int iPlayer, unsigned int uPlanet, unsigned int* puUndiscovered)
{
    GalacticFog::Record& kRecord = Rec(iPlayer, uPlanet);
    if (kRecord.bDiscovered)
    {
        return;
    }
    kRecord.bDiscovered = true;
    --puUndiscovered[iPlayer];
    Refresh(iPlayer, uPlanet, kRecord.uRefresh, true);
    EawLog("fog: player %d discovered %s frame %u mode %u", iPlayer, GalacticSim::PlanetName(uPlanet),
           GalacticClock::SyncFrame(), GalacticClock::ModeFrame());
}

void BuildNeighbours(const FocCampaign::Start& kStart)
{
    const float fRange = FocCampaign::MoveRange();
    unsigned int uRefused = 0;
    spState->uNeighbours = 0;
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        spState->auNeighbourStart[i] = spState->uNeighbours;
        for (unsigned int j = 0; j < spState->uPlanets && !kStart.akPlanets[i].bBackground; ++j)
        {
            if (i == j || kStart.akPlanets[j].bBackground)
            {
                continue;
            }
            bool bRoute = false;
            for (unsigned int r = 0; r < kStart.uRoutes && !bRoute; ++r)
            {
                const FocCampaign::Route& kRoute = kStart.akRoutes[r];
                bRoute = (kRoute.uA == i && kRoute.uB == j) || (kRoute.uA == j && kRoute.uB == i);
            }
            if (!bRoute && !Nearby(kStart.akPlanets[i].afPos, kStart.akPlanets[j].afPos, fRange))
            {
                continue;
            }
            if (spState->uNeighbours >= GalacticFog::kMaxNeighbours)
            {
                ++uRefused;
                continue;
            }
            spState->auNeighbours[spState->uNeighbours++] = (unsigned short)j;
        }
    }
    spState->auNeighbourStart[spState->uPlanets] = spState->uNeighbours;
    if (uRefused)
    {
        EawLog("fog: the neighbour table is full (%u), %u reveal targets refused", GalacticFog::kMaxNeighbours,
               uRefused);
    }
}

float RevealRange(FocDatabase::Object uType)
{
    const float fRange =
        uType != FocDatabase::kNone ? FocDatabase::GetFloat(uType, "Hyperspace_Fleet_Reveal_Range", 0.0f) : 0.0f;
    return fRange > 0.0f ? fRange : 0.0f;
}

bool InRange(const float* pfA, const float* pfB, float fRange)
{
    return fRange > 0.0f && Nearby(pfA, pfB, fRange);
}

bool RangeReveals(const GalacticFleets::Fleet& kTarget, int iViewer)
{
    const float* const pfAt = kTarget.afPos;
    for (unsigned int i = 0; i < GalacticFleets::Count(); ++i)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(i);
        if (!kFleet.bAlive || kFleet.iOwner != iViewer)
        {
            continue;
        }
        const float* const pfFrom =
            kFleet.bOnLeg || kFleet.uPlanet >= GalacticSim::Planets() ? kFleet.afPos : Position(kFleet.uPlanet);
        for (unsigned int u = GalacticFleets::First(i); u < GalacticSim::Objects(); u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            if (InRange(pfFrom, pfAt, RevealRange(kObject.uType)) || InRange(pfFrom, pfAt, RevealRange(kObject.uCarries)))
            {
                return true;
            }
        }
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.iOwner == iViewer && kObject.uFleet == GalacticFleets::kNoFleet &&
            kObject.uPlanet < GalacticSim::Planets() && InRange(Position(kObject.uPlanet), pfAt, RevealRange(kObject.uType)))
        {
            return true;
        }
    }
    bool bCorruptPlayer = false;
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        bCorruptPlayer = bCorruptPlayer || spState->akPlayers[i].bBenefits;
    }
    const float fBribery = FocDatabase::GetFloat(FocDatabase::TheConstants(), "Bribery_Fleet_Reveal_Range", 0.0f);
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        const int iType = GalacticCorruption::Current(p);
        if (iType == kIntimidation)
        {
            continue;
        }
        if (GalacticSim::Planet(p).iOwner == iViewer &&
            InRange(Position(p), pfAt, RevealRange(GalacticSim::Start().akPlanets[p].uType)))
        {
            return true;
        }
        if (bCorruptPlayer && iType == kBribery && InRange(Position(p), pfAt, fBribery))
        {
            return true;
        }
    }
    return false;
}

bool PathKnown(const GalacticFleets::Fleet& kFleet, int iViewer)
{
    const bool bAi = kFleet.iOwner >= 0 && !GalacticSim::Player(kFleet.iOwner).bHuman;
    if (bAi)
    {
        return kFleet.uPath > 0 && GalacticFog::Discovered(kFleet.auPath[kFleet.uPath - 1], iViewer);
    }
    return GalacticFog::Discovered(kFleet.uFrom, iViewer) || GalacticFog::Discovered(kFleet.uTo, iViewer);
}

void LogBegin(float fDelay)
{
    EawLog("fog begin: reveal delay %.9g s threshold %u frames, reveal range %.9g, auto reveal %s, neighbours %u",
           fDelay, spState->uThreshold, FocCampaign::MoveRange(),
           spState->uPlanets && spState->akPlanets[0].bAutoReveal ? "on" : "off", spState->uNeighbours);
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        const PlayerFacts& kFacts = spState->akPlayers[i];
        unsigned int uDiscovered = 0;
        for (unsigned int p = 0; p < spState->uPlanets; ++p)
        {
            uDiscovered += Rec((int)i, p).bDiscovered ? 1u : 0u;
        }
        EawLog("fog player %u %s %s default %u minimum level %d benefits %d discovered %u", i,
               GalacticSim::PlayerName((int)i), kFacts.bAi ? "AI" : "human", kFacts.uDefault, kFacts.iMinimumLevel,
               kFacts.bBenefits ? 1 : 0, uDiscovered);
    }
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        const PlanetFacts& kFacts = spState->akPlanets[p];
        if (kFacts.bSpaceStealth || kFacts.bGroundStealth)
        {
            EawLog("fog planet %s starbase stealth %d groundbase stealth %d", GalacticSim::PlanetName(p),
                   kFacts.bSpaceStealth ? 1 : 0, kFacts.bGroundStealth ? 1 : 0);
        }
    }
}
}

unsigned int GalacticFog::ValidatedMask(unsigned int uMask)
{
    if (uMask & (kStrongestShip | kFleetContents))
    {
        uMask |= kFleetCount;
    }
    if (uMask & kFleetCount)
    {
        uMask |= kFleetPresence;
    }
    if (uMask & (kGroundLevel | kSpaceLevel))
    {
        uMask |= kGroundLevel | kSpaceLevel;
    }
    if (uMask & kGroundContents)
    {
        uMask |= kGroundCount;
    }
    if (uMask & kPoliticalBreakdown)
    {
        uMask |= kPoliticalControl;
    }
    if (uMask & kIncomeBreakdown)
    {
        uMask |= kIncome;
    }
    return uMask;
}

unsigned int GalacticFog::SpyMask(FocDatabase::Node uAbility)
{
    return AbilityMask(uAbility);
}

bool GalacticFog::ExpiryFrame(float fSeconds, unsigned int uFrame, unsigned int* puOut)
{
    if (fSeconds == -1.0f)
    {
        *puOut = kForever;
        return true;
    }
    if (!(fSeconds > 0.0f))
    {
        *puOut = 0;
        return true;
    }
    const double dWhole = floor((double)fSeconds);
    const double dFrames = dWhole * kFps + floor(((double)fSeconds - dWhole) * kFps + 0.5);
    if (dFrames >= (double)(kForever - uFrame))
    {
        EawLog("fog: intelligence expiry of %.9g s at frame %u overflows, refused", fSeconds, uFrame);
        return false;
    }
    *puOut = uFrame + (unsigned int)dFrames;
    return true;
}

bool GalacticFog::Begin()
{
    End();
    const FocCampaign::Start& kStart = GalacticSim::Start();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("fog: out of memory for the fog state (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uPlayers = GalacticSim::Players();
    spState->uPlanets = GalacticSim::Planets();
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    float fDelay = FocDatabase::GetFloat(uConstants, "Planet_Reveal_Delay_Time", 0.0f);
    if (!FocDatabase::Has(uConstants, "Planet_Reveal_Delay_Time") || !(fDelay >= 0.0f) || fDelay > 1.0e6f)
    {
        EawLog("fog: Planet_Reveal_Delay_Time is absent or out of range (%.9g), 0 is used", fDelay);
        fDelay = 0.0f;
    }
    spState->uThreshold = (unsigned int)floor((double)fDelay * kFps);
    const FocDatabase::Object uCampaign = kStart.uCampaign;
    const bool bAutoReveal =
        !(FocDatabase::Has(uCampaign, "Planet_Auto_Reveal") && !FocDatabase::GetBool(uCampaign, "Planet_Auto_Reveal", false));
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        const FocDatabase::Object uFaction = GalacticSim::Player(i).uFaction;
        const char* const pcFaction = FocDatabase::Name(uFaction);
        PlayerFacts& kFacts = spState->akPlayers[i];
        kFacts.bAi = !GalacticSim::Player(i).bHuman;
        kFacts.bBenefits = FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
        kFacts.uDefault =
            GalacticTypes::SameName(pcFaction, "Rebel") || GalacticTypes::SameName(pcFaction, "Underworld") ? 17u : 0u;
        const int iLevel = FocDatabase::GetInt(uFaction, "Minimum_Visible_Base_Level", 0);
        if (iLevel < 0)
        {
            EawLog("fog: %s Minimum_Visible_Base_Level %d is negative, 0 is used", pcFaction, iLevel);
        }
        kFacts.iMinimumLevel = iLevel < 0 ? 0 : iLevel;
        for (unsigned int p = 0; p < spState->uPlanets; ++p)
        {
            Record& kRecord = Rec((int)i, p);
            kRecord.bDiscovered = kStart.akPlayers[i].abDiscovered[p];
            kRecord.iApparentOwner = -1;
        }
    }
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        PlanetFacts& kFacts = spState->akPlanets[p];
        kFacts.bSpaceStealth = FocDatabase::GetBool(kStart.akPlanets[p].uType, "Planet_Starbase_Stealth", false);
        kFacts.bGroundStealth = FocDatabase::GetBool(kStart.akPlanets[p].uType, "Planet_Groundbase_Stealth", false);
        kFacts.bAutoReveal = bAutoReveal;
    }
    BuildNeighbours(kStart);
    const unsigned int uFrame = GalacticClock::ModeFrame();
    for (unsigned int p = 0; p < spState->uPlanets; ++p)
    {
        PlanetSpyTransition(p, -1, GalacticSim::Planet(p).iOwner, uFrame);
    }
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        for (unsigned int p = 0; p < spState->uPlanets; ++p)
        {
            if (Rec((int)i, p).bDiscovered)
            {
                Refresh((int)i, p, uFrame, true);
            }
        }
    }
    ServiceSpies();
    LogBegin(fDelay);
    return true;
}

void GalacticFog::End()
{
    if (!spState)
    {
        return;
    }
    EawLog("fog end: sources %u/%u refused %u", spState->uSources, kMaxSources, spState->uRefused);
    EawFree(spState);
    spState = 0;
}

bool GalacticFog::Running()
{
    return spState != 0;
}

void GalacticFog::ServiceDiscovery()
{
    if (!spState)
    {
        return;
    }
    const bool bPaused = GalacticClock::Paused();
    static unsigned int sauCounter[kMaxPlayers][kMaxPlanets];
    static bool sabQualifies[kMaxPlayers][kMaxPlanets];
    unsigned int auUndiscovered[kMaxPlayers] = {};
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        for (unsigned int p = 0; p < spState->uPlanets; ++p)
        {
            const Record& kRecord = Rec((int)i, p);
            auUndiscovered[i] += kRecord.bDiscovered ? 0u : 1u;
            sauCounter[i][p] = kRecord.uCounter;
            sabQualifies[i][p] = false;
            if (spState->akPlayers[i].bAi || GalacticSim::Start().akPlanets[p].bBackground)
            {
                continue;
            }
            if (Allied((int)i, GalacticSim::Planet(p).iOwner))
            {
                sabQualifies[i][p] = true;
            }
            else if (!bPaused && PresenceOf((int)i, p).bReveal)
            {
                if (kRecord.uCounter <= spState->uThreshold)
                {
                    sauCounter[i][p] = kRecord.uCounter + 1;
                }
                else
                {
                    sabQualifies[i][p] = true;
                }
            }
            else
            {
                sauCounter[i][p] = 0;
            }
            sabQualifies[i][p] = sabQualifies[i][p] || (Corrupted(p) && spState->akPlayers[i].bBenefits);
        }
    }
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        for (unsigned int p = 0; p < spState->uPlanets; ++p)
        {
            Rec((int)i, p).uCounter = sauCounter[i][p];
            if (!sabQualifies[i][p])
            {
                continue;
            }
            Reveal((int)i, p, auUndiscovered);
            if (!spState->akPlanets[p].bAutoReveal || auUndiscovered[i] == 0)
            {
                continue;
            }
            for (unsigned int n = spState->auNeighbourStart[p]; n < spState->auNeighbourStart[p + 1]; ++n)
            {
                const unsigned int uTarget = spState->auNeighbours[n];
                if (GalacticSim::Planet(uTarget).iOwner == (int)i)
                {
                    continue;
                }
                Reveal((int)i, uTarget, auUndiscovered);
            }
        }
    }
}

void GalacticFog::ServiceExpiry()
{
    if (!spState)
    {
        return;
    }
    const unsigned int uFrame = GalacticClock::ModeFrame();
    bool bAny = false;
    memset(spState->abExpired, 0, sizeof(spState->abExpired));
    for (unsigned int i = 0; i < spState->uSources; ++i)
    {
        const Source& kSource = spState->akSources[i];
        if (kSource.uFinal < uFrame)
        {
            spState->abExpired[kSource.iPlayer][kSource.uPlanet] = true;
            bAny = true;
        }
    }
    for (unsigned int i = 0; bAny && i < spState->uPlayers; ++i)
    {
        for (unsigned int p = 0; p < spState->uPlanets; ++p)
        {
            if (spState->abExpired[i][p])
            {
                Refresh((int)i, p, uFrame, false);
                EawLog("fog: player %d intelligence at %s expired frame %u", (int)i, GalacticSim::PlanetName(p),
                       uFrame);
            }
        }
    }
}

namespace
{
void SpyObject(unsigned int o)
{
    bool abWanted[kMaxPlanets];
    bool abHas[kMaxPlanets];
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(o);
        unsigned char& ucKind = spState->aucSpies[o];
        if (ucKind == kSpyUnknown)
        {
            unsigned int uIndex = 0;
            bool bAny = false;
            WalkSpies(TrueType(kObject), 0, uIndex, [&](unsigned int, unsigned int, float) { bAny = true; });
            ucKind = bAny ? kSpyAutomatic : kSpyNone;
        }
        if (ucKind != kSpyAutomatic)
        {
            return;
        }
        unsigned int uCenter = GalacticFleets::kNoPlanet;
        if (kObject.bAlive && kObject.uPlanet < spState->uPlanets)
        {
            if (kObject.uFleet == GalacticFleets::kNoFleet)
            {
                uCenter = kObject.uPlanet;
            }
            else if (kObject.uFleet < GalacticFleets::Count())
            {
                const GalacticFleets::Fleet& kFleet = GalacticFleets::At(kObject.uFleet);
                uCenter = kFleet.bAlive && !kFleet.bOnLeg ? kFleet.uPlanet : GalacticFleets::kNoPlanet;
            }
        }
        unsigned int uIndex = 0;
        WalkSpies(TrueType(kObject), 0, uIndex, [&](unsigned int uAbility, unsigned int uMask, float fRange) {
            for (unsigned int t = 0; t < spState->uPlanets; ++t)
            {
                abWanted[t] = uCenter < spState->uPlanets && kObject.iOwner >= 0 && SpyReaches(uCenter, t, fRange);
                abHas[t] = false;
            }
            RemoveIf([&](const GalacticFog::Source& k) {
                if (k.uSource != o || k.uAbility != uAbility)
                {
                    return false;
                }
                if (abWanted[k.uPlanet] && k.iPlayer == kObject.iOwner && !abHas[k.uPlanet])
                {
                    abHas[k.uPlanet] = true;
                    return false;
                }
                return true;
            });
            for (unsigned int t = 0; t < spState->uPlanets; ++t)
            {
                if (abWanted[t] && !abHas[t])
                {
                    Append(kObject.iOwner, t, o, uAbility, uMask, GalacticFog::kForever);
                }
            }
        });
    }
}
}

void GalacticFog::ServiceSpies()
{
    if (!spState)
    {
        return;
    }
    const unsigned int uFrame = GalacticClock::ModeFrame();
    ClearTouched();
    for (unsigned int o = 0; o < GalacticSim::Objects(); ++o)
    {
        SpyObject(o);
    }
    RefreshTouched(uFrame);
}

void GalacticFog::RefreshFleetSpies(unsigned int uFleet)
{
    if (!spState || uFleet >= GalacticFleets::Count())
    {
        return;
    }
    const unsigned int uFrame = GalacticClock::ModeFrame();
    ClearTouched();
    for (unsigned int o = GalacticFleets::At(uFleet).uHead; o < GalacticSim::Objects();
         o = GalacticSim::ObjectAt(o).uNextMember)
    {
        SpyObject(o);
    }
    RefreshTouched(uFrame);
}

void GalacticFog::OwnerChanged(unsigned int uPlanet, int iOldOwner, int iNewOwner)
{
    if (!spState || uPlanet >= spState->uPlanets)
    {
        return;
    }
    const unsigned int uFrame = GalacticClock::ModeFrame();
    if (iOldOwner != iNewOwner)
    {
        PlanetSpyTransition(uPlanet, iOldOwner, iNewOwner, uFrame);
    }
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        Refresh((int)i, uPlanet, uFrame, true);
    }
}

bool GalacticFog::AutoReveals(unsigned int uPlanet)
{
    return spState && uPlanet < spState->uPlanets && spState->akPlanets[uPlanet].bAutoReveal;
}

bool GalacticFog::Discovered(unsigned int uPlanet, int iPlayer)
{
    return spState && uPlanet < spState->uPlanets && iPlayer >= 0 && (unsigned int)iPlayer < spState->uPlayers &&
           Rec(iPlayer, uPlanet).bDiscovered;
}

GalacticFog::Knowledge GalacticFog::Know(unsigned int uPlanet, int iViewer)
{
    Knowledge k = {};
    if (!spState || uPlanet >= spState->uPlanets || iViewer < 0 || (unsigned int)iViewer >= spState->uPlayers)
    {
        return k;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const PlanetFacts& kPlanetFacts = spState->akPlanets[uPlanet];
    const unsigned int uMask = Rec(iViewer, uPlanet).uMask;
    const auto has = [&](unsigned int uBit) { return (uMask & uBit) != 0; };
    const int iSpaceOwner =
        kPlanet.iStationLevel > 0 ? (kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner) : -1;
    const int iGroundLevel = GalacticProduction::GroundBaseLevel(uPlanet, -1);
    const int iGroundOwner = iGroundLevel > 0 ? kPlanet.iBaseOwner : -1;
    const int iSpaceLevel = iSpaceOwner >= 0 ? kPlanet.iStationLevel : 0;
    const bool bAlliedSpace = Allied(iViewer, iSpaceOwner);
    const bool bAlliedGround = Allied(iViewer, iGroundOwner);
    const int iMinimum = spState->akPlayers[iViewer].iMinimumLevel;
    const bool bCorruption = Corrupted(uPlanet) && spState->akPlayers[iViewer].bBenefits;
    const bool bSpace = !kPlanetFacts.bSpaceStealth || iSpaceOwner < 0 || bAlliedSpace;
    const bool bGround = !kPlanetFacts.bGroundStealth || iGroundOwner < 0 || bAlliedGround;
    const bool bOwnOrbit = PresenceOf(iViewer, uPlanet).bFleet;
    k.bSpaceLevel = bCorruption || (bSpace && (has(kSpaceLevel) || bAlliedSpace || iSpaceLevel >= iMinimum));
    k.bGroundLevel = bCorruption || (bGround && (has(kGroundLevel) || bAlliedGround || iGroundLevel >= iMinimum));
    k.bGroundContents = bCorruption || (bGround && has(kGroundContents));
    k.bGroundCount = bCorruption || (bGround && (has(kGroundCount) || has(kGroundContents)));
    k.bOwnership = bCorruption || kPlanet.iOwner == GalacticSim::Local() ||
                   (!kPlanetFacts.bSpaceStealth && !kPlanetFacts.bGroundStealth && has(kOwnership)) ||
                   (!kPlanetFacts.bGroundStealth && bOwnOrbit) || (k.bSpaceLevel && iSpaceLevel != 0) ||
                   (k.bGroundLevel && iGroundLevel != 0) || (k.bGroundContents && LandedCount(uPlanet, -1) != 0);
    k.bIncome = has(kIncome) || has(kIncomeBreakdown);
    k.bIncomeBreakdown = has(kIncomeBreakdown);
    k.bStrongestShip = bSpace && has(kStrongestShip);
    k.bSuperweapon = true;
    k.bFleetContents = bCorruption || (bSpace && has(kFleetContents));
    k.bFleetCount =
        bCorruption || (bSpace && (has(kFleetCount) || k.bStrongestShip || SuperweaponAt(uPlanet) || k.bFleetContents));
    k.bFleetPresence = bCorruption || (bSpace && (has(kFleetPresence) || k.bFleetCount));
    k.bStructures = bCorruption || (bSpace && bGround && has(kStructures));
    k.bPoliticalControl = bCorruption || has(kPoliticalControl) || has(kPoliticalBreakdown);
    k.bPoliticalBreakdown = bCorruption || has(kPoliticalBreakdown);
    k.bProduction = bCorruption || has(kProduction);
    k.bMinorStealth = bCorruption || has(kMinorStealth);
    k.bMajorStealth = bCorruption || has(kMajorStealth);
    k.bForceSensitive = has(kForceSensitive);
    return k;
}

bool GalacticFog::ObjectDetailsKnown(unsigned int uObject, int iViewer)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (Allied(iViewer, kObject.iOwner))
    {
        return true;
    }
    unsigned int uPlanet = GalacticFleets::kNoPlanet;
    const bool bOrbit = kObject.uFleet != GalacticFleets::kNoFleet;
    if (bOrbit && kObject.uFleet < GalacticFleets::Count())
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(kObject.uFleet);
        uPlanet = kFleet.bAlive && !kFleet.bOnLeg ? kFleet.uPlanet : GalacticFleets::kNoPlanet;
    }
    else if (kObject.bAlive)
    {
        uPlanet = kObject.uPlanet;
    }
    if (uPlanet >= spState->uPlanets)
    {
        return false;
    }
    const Knowledge k = Know(uPlanet, iViewer);
    if (kObject.uKind == FocCampaign::kForceGroundStructure || kObject.uKind == FocCampaign::kForceOrbitalStructure)
    {
        return k.bStructures;
    }
    const FocDatabase::Object uType = TrueType(kObject);
    const bool bNamed = FocDatabase::GetBool(uType, "Is_Named_Hero", false);
    const bool bHero = bNamed || FocDatabase::GetBool(uType, "Is_Generic_Hero", false);
    if (bHero)
    {
        const bool bDetection = bNamed ? k.bMajorStealth : k.bMinorStealth;
        if (GalacticProduction::IsStealth(uType))
        {
            return bDetection;
        }
        if (bDetection)
        {
            return true;
        }
    }
    if (bOrbit)
    {
        return k.bFleetContents;
    }
    return kObject.uKind == FocCampaign::kForceGarrison ? k.bGroundContents : false;
}

bool GalacticFog::ShipNamed(unsigned int uObject, int iViewer)
{
    if (!spState || uObject >= GalacticSim::Objects())
    {
        return false;
    }
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (Allied(iViewer, kObject.iOwner))
    {
        return true;
    }
    if (kObject.uFleet >= GalacticFleets::Count() || GalacticFleets::At(kObject.uFleet).bOnLeg)
    {
        return false;
    }
    const unsigned int uPlanet = GalacticFleets::At(kObject.uFleet).uPlanet;
    const Knowledge k = Know(uPlanet, iViewer);
    return k.bFleetContents ||
           (k.bFleetCount && (Superweapon(kObject.uType) || Superweapon(kObject.uCarries) ||
                              (k.bStrongestShip && StrongestShip(uPlanet, iViewer) == TrueType(kObject))));
}

bool GalacticFog::FleetVisible(unsigned int uFleet, int iViewer)
{
    if (!spState || uFleet >= GalacticFleets::Count())
    {
        return false;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (!kFleet.bAlive || kFleet.uMembers == 0)
    {
        return false;
    }
    const bool bNonstealth = !GalacticFleets::SkipsSpaceCombat(uFleet);
    if (!kFleet.bOnLeg)
    {
        if (kFleet.uPlanet >= spState->uPlanets)
        {
            return false;
        }
        return Allied(iViewer, kFleet.iOwner) || (bNonstealth && Know(kFleet.uPlanet, iViewer).bFleetPresence);
    }
    if (iViewer != GalacticSim::Local())
    {
        return false;
    }
    if (kFleet.iOwner == iViewer)
    {
        return true;
    }
    if (bNonstealth && kFleet.uTo < spState->uPlanets && GalacticSim::Planet(kFleet.uTo).iOwner == iViewer)
    {
        return true;
    }
    if (FleetSuperweapon(uFleet))
    {
        return true;
    }
    return bNonstealth && PathKnown(kFleet, iViewer) && RangeReveals(kFleet, iViewer);
}

bool GalacticFog::AddSource(int iPlayer, unsigned int uPlanet, unsigned int uMask, unsigned int uExpiryFrame,
                            unsigned int uObject, unsigned int uAbility)
{
    if (!spState || iPlayer < 0 || (unsigned int)iPlayer >= spState->uPlayers || uPlanet >= spState->uPlanets ||
        (uMask & ~kAllIntelligence) != 0)
    {
        return false;
    }
    ClearTouched();
    const bool bAdded = Append(iPlayer, uPlanet, uObject, uAbility, ValidatedMask(uMask), uExpiryFrame);
    RefreshTouched(GalacticClock::ModeFrame());
    return bAdded;
}

void GalacticFog::RemoveSourcesOf(unsigned int uObject)
{
    if (!spState)
    {
        return;
    }
    ClearTouched();
    if (RemoveIf([&](const Source& k) { return k.uSource == uObject; }))
    {
        RefreshTouched(GalacticClock::ModeFrame());
    }
    ClearTouched();
}

void GalacticFog::Forget(unsigned int uObject)
{
    if (!spState)
    {
        return;
    }
    ClearTouched();
    SpyObject(uObject);
    RefreshTouched(GalacticClock::ModeFrame());
    spState->aucSpies[uObject] = kSpyUnknown;
    for (unsigned int i = 0; i < spState->uSources; ++i)
    {
        Source& kSource = spState->akSources[i];
        kSource.uSource = kSource.uSource == uObject ? kNoSource : kSource.uSource;
    }
}

unsigned int GalacticFog::Threshold()
{
    return spState ? spState->uThreshold : 0;
}

const GalacticFog::Record& GalacticFog::RecordAt(int iPlayer, unsigned int uPlanet)
{
    static const Record kNone = {false, 0u, 0u, 0u, -1, 0.0f};
    return spState && uPlanet < spState->uPlanets && iPlayer >= 0 && (unsigned int)iPlayer < spState->uPlayers
               ? Rec(iPlayer, uPlanet)
               : kNone;
}

unsigned int GalacticFog::Sources()
{
    return spState ? spState->uSources : 0;
}

const GalacticFog::Source& GalacticFog::SourceAt(unsigned int uIndex)
{
    static const Source kNone = {};
    return spState && uIndex < spState->uSources ? spState->akSources[uIndex] : kNone;
}
