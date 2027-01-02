#include "EawFL/GalacticAiForces.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using namespace GalacticAiForces;
using FocDatabase::Object;
using GalacticAutoResolve::Behaves;
using GalacticAutoResolve::Mask;
using JsMath::Fround;

const unsigned int kMaxTerms = 65536;
const unsigned int kMaxSpawnTerms = 65536;
const unsigned int kMaxNatives = 4096;
const unsigned int kMaxRow = 64;
const unsigned int kTechs = 6;
const unsigned int kNoTerm = 0xFFFFFFFFu;
const unsigned int kNameSize = 128;

struct SpawnTerm
{
    Mask uMask;
    float fPower;
};

struct SpawnRow
{
    unsigned int uFirst;
    unsigned int uCount;
    bool bOwn;
};

struct Facts
{
    bool bKnown;
    bool bSpaceUnit;
    bool bGroundUnit;
    bool bSpaceBuilt;
    Mask uMask;
    Mask uGarrison;
    float fPower;
    SpawnRow akRows[kTechs];
};

struct Term
{
    int iOwner;
    Mask uMask;
    float fPower;
    unsigned int uNext;
};

struct Native
{
    unsigned int uPlanet;
    Mask uMask;
    float fPower;
    unsigned int uHostileTo;
};

struct State
{
    unsigned int auFriends[FocCampaign::kMaxPlayers];
    unsigned int auEnemies[FocCampaign::kMaxPlayers];
    unsigned int uNatives;
    unsigned int uSpawnTerms;
    unsigned int uTerms;
    unsigned int uFrame;
    bool bFull;
    bool bFullLogged;
    bool bSpawnsFull;
    unsigned int auPresence[FocCampaign::kMaxPlanets][kLayers];
    unsigned int auHead[FocCampaign::kMaxPlanets][kLayers];
    unsigned int auTail[FocCampaign::kMaxPlanets][kLayers];
    Native akNatives[kMaxNatives];
    SpawnTerm akSpawnTerms[kMaxSpawnTerms];
    Term akTerms[kMaxTerms];
};
static_assert(FocCampaign::kMaxPlayers <= 32, "a player is one bit");

State* spState;
Facts* spFacts;

void ReadSpawns(Object uType, Facts& kFacts)
{
    for (unsigned int i = 0; i < kTechs; ++i)
    {
        GalacticAutoResolve::Spawn akRow[kMaxRow];
        int iRow = -1;
        const unsigned int uFound = GalacticAutoResolve::StartingSpawns(uType, (int)i, akRow, kMaxRow, &iRow);
        SpawnRow& kRow = kFacts.akRows[i];
        kRow.uFirst = spState->uSpawnTerms;
        kRow.bOwn = iRow == (int)i;
        if (uFound > kMaxRow || uFound > kMaxSpawnTerms - spState->uSpawnTerms)
        {
            EawLog("galactic ai: %s starts with more units than the force table holds", FocDatabase::Name(uType));
            spState->bSpawnsFull = true;
            continue;
        }
        kRow.uCount = uFound;
        for (unsigned int s = 0; s < uFound; ++s)
        {
            const SpawnTerm kTerm = {GalacticAutoResolve::TypeMask(akRow[s].uType),
                                     Fround((double)GalacticAutoResolve::StrategicPower(akRow[s].uType) *
                                            akRow[s].uCount)};
            spState->akSpawnTerms[spState->uSpawnTerms++] = kTerm;
        }
    }
}

const Facts& FactsOf(Object uType)
{
    Facts& kFacts = spFacts[uType];
    if (!kFacts.bKnown)
    {
        kFacts.bKnown = true;
        kFacts.bSpaceUnit = Behaves(uType, "DUMMY_STARSHIP") || Behaves(uType, "DUMMY_SPACE_FIGHTER_SQUADRON");
        kFacts.bGroundUnit = Behaves(uType, "DUMMY_GROUND_COMPANY");
        kFacts.bSpaceBuilt = Behaves(uType, "DUMMY_ORBITAL_STRUCTURE") ||
                             FocDatabase::GetBool(uType, "Is_Special_Weapon_In_Space", false);
        kFacts.uMask = GalacticAutoResolve::TypeMask(uType);
        const char* const pcGarrison = GalacticTypes::Text(uType, "Garrison_Category");
        kFacts.uGarrison = GalacticAutoResolve::CategoryMask(pcGarrison && pcGarrison[0] ? pcGarrison : "Capital");
        kFacts.fPower = GalacticAutoResolve::StrategicPower(uType);
        ReadSpawns(uType, kFacts);
    }
    return kFacts;
}

bool Campaign(unsigned int uPlanet)
{
    return uPlanet < GalacticSim::Planets() && !GalacticSim::Planet(uPlanet).bBackground;
}

void Add(Layer eLayer, unsigned int uPlanet, int iOwner, Mask uMask, float fPower)
{
    if (!GalacticSim::ValidPlayer(iOwner))
    {
        return;
    }
    if (spState->uTerms == kMaxTerms)
    {
        spState->bFull = true;
        return;
    }
    const unsigned int uTerm = spState->uTerms++;
    const Term kTerm = {iOwner, uMask, fPower, kNoTerm};
    spState->akTerms[uTerm] = kTerm;
    unsigned int& uTail = spState->auTail[uPlanet][eLayer];
    (uTail == kNoTerm ? spState->auHead[uPlanet][eLayer] : spState->akTerms[uTail].uNext) = uTerm;
    uTail = uTerm;
}

void AddSpawns(Layer eLayer, unsigned int uPlanet, int iCredited, int iOwner, Object uType)
{
    if (!GalacticSim::ValidPlayer(iOwner))
    {
        return;
    }
    const int iTech = GalacticSim::Player((unsigned int)iOwner).iTech;
    const SpawnRow& kRow = FactsOf(uType).akRows[iTech < 0 ? 0 : iTech >= (int)kTechs ? kTechs - 1 : iTech];
    for (unsigned int i = 0; i < kRow.uCount; ++i)
    {
        const SpawnTerm& kTerm = spState->akSpawnTerms[kRow.uFirst + i];
        Add(eLayer, uPlanet, iCredited, kTerm.uMask, kTerm.fPower);
    }
}

void AddFleet(unsigned int uFleet)
{
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (kFleet.bOnLeg || !Campaign(kFleet.uPlanet) || !GalacticSim::ValidPlayer(kFleet.iOwner))
    {
        return;
    }
    if (!GalacticFleets::SkipsSpaceCombat(uFleet))
    {
        spState->auPresence[kFleet.uPlanet][kSpace] |= 1u << kFleet.iOwner;
    }
    for (unsigned int o = GalacticFleets::First(uFleet); o != GalacticFleets::kNoFleet; o = GalacticFleets::Next(o))
    {
        const Object uType = GalacticSim::ObjectAt(o).uType;
        Add(kSpace, kFleet.uPlanet, kFleet.iOwner, FactsOf(uType).uMask, FactsOf(uType).fPower);
        AddSpawns(kSpace, kFleet.uPlanet, kFleet.iOwner, kFleet.iOwner, uType);
    }
}

void AddStructure(const GalacticSim::SimObject& kObject)
{
    const Object uType = GalacticSim::HeldType(kObject);
    const Facts& kFacts = FactsOf(uType);
    const int iCredited = GalacticSim::Planet(kObject.uPlanet).iOwner;
    const bool bGround = kObject.uKind == FocCampaign::kForceGroundStructure;
    if (bGround)
    {
        AddSpawns(kGround, kObject.uPlanet, iCredited, kObject.iOwner, uType);
    }
    if (!bGround || kFacts.bSpaceBuilt)
    {
        Add(kSpace, kObject.uPlanet, iCredited, kFacts.uGarrison, kFacts.fPower);
    }
}

void Build()
{
    const unsigned int uFrame = GalacticClock::SyncFrame();
    if (uFrame && spState->uFrame == uFrame)
    {
        return;
    }
    spState->uFrame = uFrame;
    spState->uTerms = 0;
    spState->bFull = false;
    memset(spState->auPresence, 0, sizeof(spState->auPresence));
    memset(spState->auHead, 0xFF, sizeof(spState->auHead));
    memset(spState->auTail, 0xFF, sizeof(spState->auTail));
    for (unsigned int i = 0; i < GalacticFleets::Alive(); ++i)
    {
        AddFleet(GalacticFleets::AliveAt(i));
    }
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (Campaign(p) && kPlanet.uStation != FocDatabase::kNone)
        {
            AddSpawns(kSpace, p, kPlanet.iOwner, kPlanet.iStationOwner, kPlanet.uStation);
        }
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && Campaign(kObject.uPlanet) &&
            GalacticSim::ValidPlayer(kObject.iOwner))
        {
            const Facts& kFacts = FactsOf(GalacticSim::HeldType(kObject));
            Add(kGround, kObject.uPlanet, kObject.iOwner, kFacts.uMask, kFacts.fPower);
            spState->auPresence[kObject.uPlanet][kGround] |= 1u << kObject.iOwner;
        }
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && Campaign(kObject.uPlanet) &&
            (kObject.uKind == FocCampaign::kForceGroundStructure ||
             kObject.uKind == FocCampaign::kForceOrbitalStructure))
        {
            AddStructure(kObject);
        }
    }
    if (spState->bFull && !spState->bFullLogged)
    {
        spState->bFullLogged = true;
        EawLog("galactic ai: the force table is full (%u), force tokens fail", kMaxTerms);
    }
}

void ReadNatives()
{
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const Object uPlanetType = GalacticSim::Planet(p).uType;
        const unsigned int uRows =
            Campaign(p) ? FocDatabase::CountValues(uPlanetType, "Potential_Indigenous_Power") : 0;
        for (unsigned int i = 0; i < uRows; ++i)
        {
            char acType[kNameSize] = "";
            char acPower[kNameSize] = "";
            const char* const pcRest =
                FocNumbers::NextToken(FocDatabase::Value(uPlanetType, "Potential_Indigenous_Power", i), " ,\t\r\n",
                                      acType, sizeof(acType));
            if (!FocNumbers::NextToken(pcRest, " ,\t\r\n", acPower, sizeof(acPower)))
            {
                continue;
            }
            const Object uType = FocDatabase::Find(FocDatabase::GameObjects, acType);
            const long lPower = strtol(acPower, 0, 10);
            if (uType == FocDatabase::kNone || lPower == LONG_MAX || lPower == LONG_MIN ||
                spState->uNatives == kMaxNatives)
            {
                EawLog("galactic ai: the native power %s of %s is refused", acType, GalacticSim::PlanetName(p));
                continue;
            }
            Native& kNative = spState->akNatives[spState->uNatives++];
            kNative.uPlanet = p;
            kNative.uMask = GalacticAutoResolve::TypeMask(uType);
            kNative.fPower = (float)lPower;
            for (unsigned int a = 0; a < GalacticSim::Players(); ++a)
            {
                for (unsigned int b = 0; b < GalacticSim::Players(); ++b)
                {
                    const bool bHostile = (spState->auEnemies[a] >> b & 1u) != 0 &&
                                          GalacticProduction::IsAffiliated(uType, (int)b);
                    kNative.uHostileTo |= bHostile ? 1u << a : 0;
                }
            }
        }
    }
}
}

bool GalacticAiForces::Begin(const FocCampaign::Start& kStart)
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    const unsigned int uFacts = FocDatabase::ObjectCount() * sizeof(Facts);
    spFacts = spState ? (Facts*)EawAlloc(uFacts) : 0;
    if (!spFacts)
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    memset(spFacts, 0, uFacts);
    for (unsigned int a = 0; a < kStart.uPlayers; ++a)
    {
        for (unsigned int b = 0; b < kStart.uPlayers; ++b)
        {
            const Object uA = GalacticSim::FactionOf((int)a);
            const Object uB = GalacticSim::FactionOf((int)b);
            spState->auFriends[a] |= GalacticTypes::Allied(uA, uB) ? 1u << b : 0;
            spState->auEnemies[a] |= GalacticTypes::Enemies(uA, uB) ? 1u << b : 0;
        }
    }
    ReadNatives();
    return true;
}

void GalacticAiForces::End()
{
    EawFree(spFacts);
    EawFree(spState);
    spFacts = 0;
    spState = 0;
}

bool GalacticAiForces::Related(int iPlayer, Side eSide, int iOwner)
{
    return GalacticSim::ValidPlayer(iPlayer) && GalacticSim::ValidPlayer(iOwner) &&
           ((eSide == kFriendly ? spState->auFriends : spState->auEnemies)[iPlayer] >> iOwner & 1u) != 0;
}

unsigned int GalacticAiForces::Presence(unsigned int uPlanet, Layer eLayer)
{
    Build();
    return spState->auPresence[uPlanet][eLayer];
}

bool GalacticAiForces::PlanetTotal(int iPlayer, Side eSide, Layer eLayer, unsigned int uPlanet, Mask uMask,
                                   double* pdOut)
{
    Build();
    if (spState->bFull || spState->bSpawnsFull)
    {
        return false;
    }
    double dTotal = 0.0;
    for (unsigned int t = spState->auHead[uPlanet][eLayer]; t != kNoTerm; t = spState->akTerms[t].uNext)
    {
        const Term& kTerm = spState->akTerms[t];
        dTotal += (kTerm.uMask & uMask) && Related(iPlayer, eSide, kTerm.iOwner) ? kTerm.fPower : 0.0;
    }
    const bool bNatives = eSide == kEnemy && eLayer == kGround && dTotal > 0.0;
    for (unsigned int i = 0; bNatives && i < spState->uNatives; ++i)
    {
        const Native& kNative = spState->akNatives[i];
        dTotal += kNative.uPlanet == uPlanet && (kNative.uMask & uMask) && (kNative.uHostileTo >> iPlayer & 1u)
                      ? kNative.fPower
                      : 0.0;
    }
    *pdOut = dTotal;
    return true;
}

double GalacticAiForces::StationPower(int iPlayer, Side eSide, unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const bool bCounts = kPlanet.uStation != FocDatabase::kNone && Related(iPlayer, eSide, kPlanet.iOwner);
    return bCounts ? FactsOf(kPlanet.uStation).fPower : 0.0;
}

bool GalacticAiForces::PlayerTotal(int iOwner, Layer eLayer, Mask uMask, double* pdOut)
{
    const int iTech = GalacticSim::Player((unsigned int)iOwner).iTech;
    double dTotal = 0.0;
    const auto fnType = [&](Object uType) {
        const Facts& kFacts = FactsOf(uType);
        const bool bUnit = eLayer == kSpace ? kFacts.bSpaceUnit : kFacts.bGroundUnit;
        const bool bBuilt = eLayer == kSpace && !bUnit && kFacts.bSpaceBuilt;
        dTotal += (bUnit && (kFacts.uMask & uMask)) || (bBuilt && (kFacts.uGarrison & uMask)) ? kFacts.fPower : 0.0;
        if (iTech < 0 || iTech >= (int)kTechs || !kFacts.akRows[iTech].bOwn)
        {
            return;
        }
        const SpawnRow& kRow = kFacts.akRows[iTech];
        for (unsigned int i = 0; i < kRow.uCount; ++i)
        {
            const SpawnTerm& kTerm = spState->akSpawnTerms[kRow.uFirst + i];
            dTotal += (kTerm.uMask & uMask) ? kTerm.fPower : 0.0;
        }
    };
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.iOwner == iOwner)
        {
            fnType(GalacticSim::HeldType(kObject));
        }
    }
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.iStationOwner == iOwner && kPlanet.uStation != FocDatabase::kNone)
        {
            fnType(kPlanet.uStation);
        }
    }
    *pdOut = dTotal;
    return !spState->bSpawnsFull;
}
