#include "EawFL/GalacticAiPerception.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocVfs.h"
#include "EawFL/FocXml.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAiForces.h"
#include "EawFL/GalacticAiReach.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticMarket.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

#include "pugixml.hpp"

namespace
{
using namespace GalacticAiPerception;
using FocDatabase::Object;
using GalacticTypes::SameName;
using JsMath::Fround;

const unsigned int kHeldRows = 65536;
const unsigned int kHeldProbes = 32;
const unsigned int kMaxNeighbours = 65536;
const unsigned int kMaxHintNames = 128;
const unsigned int kMaxHintRows = 8192;
const unsigned int kMaxAdvances = 256;
const unsigned int kMaxChildren = 65536;
const unsigned int kNameSize = 128;
const unsigned int kRowMask = 0xFFu;
const unsigned int kHuman = 0x100u;
const unsigned int kHostile = 0x200u;
const unsigned int kArgumentShift = 16;
const int kMaxBaseLevel = 5;
const int kDefaultSlots = 3;
const int kAnyPlanet = -1;
const double kLeastCost = 0.0001;
const double kNeverPaid = 9.999999843067494e17;
const double kNeverFought = 1e18f;
const double kNoPrice = 1e18;
const unsigned int kAbilityWork = 16;
const unsigned int kMaxBits = 32;
const Params kNoParams = {};
const double kMaskLimit = 18446744073709551616.0;

enum Scope
{
    kGame = 1,
    kSelf = 2,
    kOfHuman = 4,
    kTarget = 8,
    kFriendlyForce = 16,
    kEnemyForce = 32,
    kGameEnemy = 64,
    kGameFriend = 128,
    kOfBoth = kFriendlyForce | kEnemyForce,
    kOfPlanet = kTarget | kFriendlyForce | kEnemyForce
};

enum Token
{
    kTimeline,
    kIsStoryCampaign,
    kPlanetsCorrupted,
    kPlanetsCorruptedRaw,
    kPlanetsControlled,
    kPlanetsControlledRaw,
    kCredits,
    kTechLevel,
    kIsFaction,
    kIsDifficulty,
    kHomePlanet,
    kHasUnit,
    kHasTechToProduce,
    kCanAdvanceTech,
    kMaintenance,
    kBudgetFraction,
    kActiveGoals,
    kSpaceAge,
    kGroundAge,
    kMaxedStarbases,
    kMaxedGroundbases,
    kStructureTotal,
    kHasStructureSum,
    kHasStarbase,
    kNumStarbase,
    kNumGroundbase,
    kTypeToken,
    kStructureCount,
    kHasStructure,
    kStarbaseLevel,
    kStarbaseLevelRaw,
    kGroundbaseLevel,
    kGroundbaseLevelRaw,
    kMaxStarbaseLevel,
    kMaxGroundbaseLevel,
    kStructureSlots,
    kStructureSlotsRaw,
    kOpenStructureSlots,
    kOpenCompanySlots,
    kSurfaceAccessible,
    kHumanControlled,
    kBaseIncome,
    kBaseIncomeShare,
    kIncome,
    kTradeRoutes,
    kActiveTradeRoutes,
    kMarkupSum,
    kIsConnectedTo,
    kPlayerSpace,
    kPlayerGround,
    kGameSpace,
    kGameGround,
    kHasSpaceForce,
    kHasGroundForce,
    kSpaceRaw,
    kGroundRaw,
    kSpaceTotal,
    kGroundTotal,
    kSpaceOfSide,
    kGroundOfSide,
    kSpaceOfPlanet,
    kSpaceOfMost,
    kNearbySpace,
    kNearbyGround,
    kAge,
    kGameFriendSpace,
    kSpaceDefended,
    kGroundDefended,
    kNetIncome,
    kThreatened,
    kIslandShare,
    kConnectsByForce,
    kConnectsLargest,
    kTargetFaction,
    kTargetControl,
    kSpaceConflict,
    kGroundConflict,
    kHasSiphon,
    kCorrupted,
    kNearCorruption,
    kKeepsInfluence,
    kCorruptionMoves,
    kCorruptionAge,
    kMarketModifier,
    kMarketAvailable,
    kMarketPrice,
    kStarbaseRaw,
    kSpaceBits,
    kGroundBits,
    kSpaceSeen,
    kSpaceSeenRaw,
    kGroundSeen,
    kGroundSeenRaw,
    kAntiStealth,
    kHint,
    kTokens
};

struct TokenRow
{
    const char* pcName;
    unsigned int uScope;
    unsigned int uHold;
};

const TokenRow kakTokens[] = {
    {"TIMELINE", kGame, 0},
    {"ISSTORYCAMPAIGN", kGame, 0},
    {"PLANETSCORRUPTED", kGame, 0},
    {"PLANETSCORRUPTEDUNNORMALIZED", kGame, 0},
    {"PLANETSCONTROLLED", kSelf | kOfHuman, 0},
    {"PLANETSCONTROLLEDUNNORMALIZED", kSelf | kOfHuman, 0},
    {"CREDITSUNNORMALIZED", kSelf, 0},
    {"TECHLEVEL", kSelf | kOfHuman, 0},
    {"ISFACTION", kSelf, 0},
    {"ISDIFFICULTY", kSelf, 0},
    {"HOMEPLANET.TYPE.TOKEN", kSelf, 0},
    {"HASUNIT", kSelf, 0},
    {"HASTECHTOPRODUCE", kSelf, 0},
    {"CANADVANCETECH", kSelf, 0},
    {"MAINTENANCE", kSelf, 0},
    {"BUDGETFRACTIONTOBUILD", kSelf, 0},
    {"ACTIVEGOALS", kSelf, 0},
    {"AVERAGEAGEOFSPACEINTELLIGENCE", kSelf, 0},
    {"AVERAGEAGEOFGROUNDINTELLIGENCE", kSelf, 0},
    {"MAXEDSTARBASES", kSelf, 0},
    {"MAXEDGROUNDBASES", kSelf, 0},
    {"STRUCTURECOUNT", kSelf, 4},
    {"HASSTRUCTURE", kSelf, 3},
    {"HASSTARBASEOFLEVEL", kSelf, 3},
    {"NUMSTARBASEOFLEVEL", kSelf, 3},
    {"NUMGROUNDBASEOFLEVEL", kSelf, 3},
    {"TYPE.TOKEN", kTarget, 0},
    {"STRUCTURECOUNT", kTarget, 2},
    {"HASSTRUCTURE", kTarget, 0},
    {"STARBASELEVEL", kTarget, 0},
    {"STARBASELEVELUNNORMALIZED", kTarget, 0},
    {"GROUNDBASELEVEL", kTarget, 0},
    {"GROUNDBASELEVELUNNORMALIZED", kTarget, 0},
    {"MAXSTARBASELEVEL", kTarget, 0},
    {"MAXGROUNDBASELEVEL", kTarget, 0},
    {"MAXSTRUCTURESLOTS", kTarget, 0},
    {"MAXSTRUCTURESLOTSUNNORMALIZED", kTarget, 0},
    {"OPENSTRUCTURESLOTS", kTarget, 0},
    {"OPENGROUNDCOMPANYSLOTS", kTarget, 0},
    {"ISSURFACEACCESSIBLE", kTarget, 0},
    {"ISHUMANCONTROLLED", kTarget, 0},
    {"BASEINCOME", kTarget, 0},
    {"BASEINCOMENBTP", kTarget, 0},
    {"INCOMEUNNORMALIZED", kTarget, 0},
    {"TRADEROUTES", kTarget, 0},
    {"ACTIVETRADEROUTES", kTarget, 0},
    {"MARKUP", kTarget, 0},
    {"ISCONNECTEDTO", kTarget, 5},
    {"SPACETOTALUNNORMALIZED", kSelf | kOfHuman, 0},
    {"GROUNDTOTALUNNORMALIZED", kSelf, 0},
    {"SPACETOTALUNNORMALIZED", kGameEnemy, 0},
    {"GROUNDTOTALUNNORMALIZED", kGameEnemy, 0},
    {"HASSPACEFORCE", kOfBoth, 7},
    {"HASGROUNDFORCE", kOfBoth, 7},
    {"SPACETOTALUNNORMALIZED", kOfBoth, 15},
    {"GROUNDTOTALUNNORMALIZED", kOfBoth, 15},
    {"SPACETOTAL", kFriendlyForce, 15},
    {"GROUNDTOTAL", kFriendlyForce, 15},
    {"SPACETOTALNBTD", kFriendlyForce, 15},
    {"GROUNDTOTALNBTD", kFriendlyForce, 15},
    {"SPACETOTALNBTT", kEnemyForce, 15},
    {"SPACETOTALNBPTM", kEnemyForce, 15},
    {"NEARBYSPACETOTAL", kEnemyForce, 30},
    {"NEARBYGROUNDTOTAL", kEnemyForce, 30},
    {"AGE", kGame, 0},
    {"SPACETOTALUNNORMALIZED", kGameFriend, 0},
    {"SPACEDEFENDEDPLANETS", kSelf | kOfHuman, 0},
    {"GROUNDDEFENDEDPLANETS", kSelf | kOfHuman, 0},
    {"NETINCOMEUNNORMALIZED", kSelf, 0},
    {"ANYCURRENTTHREATS", kSelf, 0},
    {"WORSTISLANDFRACTIONOFLARGEST", kSelf, 0},
    {"CONNECTSISOLATEDPLANETSBYFORCE", kTarget, 0},
    {"CONNECTSLARGESTISLANDS", kTarget, 0},
    {"ISFACTION", kTarget, 0},
    {"TARGETPOLITICALCONTROL", kTarget, 0},
    {"TIMESINCESPACECONFLICT", kTarget, 0},
    {"TIMESINCEGROUNDCONFLICT", kTarget, 0},
    {"HASCREDITSIPHON", kTarget, 0},
    {"ISCORRUPTED", kTarget, 0},
    {"ISCONNECTEDTOCORRUPTION", kTarget, 0},
    {"RETAINSRESIDUALINFLUENCE", kTarget, 0},
    {"ISCORRUPTIONTRANSITIONACTIVE", kTarget, 0},
    {"TIMESINCECORRUPTIONCHANGE", kTarget, 0},
    {"BLACKMARKETPRICEMODIFIER", kTarget, 0},
    {"BLACKMARKETABILITIESAVAILABLE", kTarget, 0},
    {"BLACKMARKETMINIMUMABILITYPRICE", kTarget, 0},
    {"STARBASETOTALUNNORMALIZED", kOfBoth, 0},
    {"HASSPACEUNITSBITFIELD", kOfBoth, 13},
    {"HASGROUNDUNITSBITFIELD", kOfBoth, 13},
    {"SPACETOTAL.TIMELASTSEEN", kOfBoth, 0},
    {"SPACETOTAL.TIMELASTSEENUNNORMALIZED", kOfBoth, 0},
    {"GROUNDTOTAL.TIMELASTSEEN", kOfBoth, 0},
    {"GROUNDTOTAL.TIMELASTSEENUNNORMALIZED", kOfBoth, 0},
    {"ANTISTEALTHEFFECTIVENESS", kEnemyForce, 0},
    {"HINTS.", kTarget, 0},
};
static_assert(sizeof(kakTokens) / sizeof(kakTokens[0]) == kTokens, "one row per token");
static_assert(kTokens <= kRowMask, "a token fits its mask");

struct Held
{
    unsigned int uToken;
    unsigned int uParams;
    int iPlayer;
    int iPlanet;
    unsigned int uStamp;
    double dValue;
};

struct HintRow
{
    unsigned int uPlayer;
    int iPlanet;
    unsigned int uName;
    double dValue;
};

struct Advance
{
    Object uType;
    int iLevel;
};

struct Upkeep
{
    bool bKnown;
    float fMaintenance;
    float fSeconds;
    float fPrice;
    unsigned int uFirst;
    unsigned int uChildren;
};

struct State
{
    bool bFog;
    bool bNeighbours;
    double dMaxStation;
    double dMaxGround;
    double dMaxSlots;
    double dRange;
    double dLargestIncome;
    unsigned int uMostRoutes;
    unsigned int uPlanets;
    unsigned int uNames;
    unsigned int uHints;
    unsigned int uAdvances;
    unsigned int uNeighbours;
    unsigned int uChildren;
    unsigned int uHeldRefused;
    unsigned int auRoutes[FocCampaign::kMaxPlanets];
    unsigned int auNear[FocCampaign::kMaxPlanets + 1];
    unsigned int auIncomeFrame[FocCampaign::kMaxPlanets];
    bool aabFought[2][FocCampaign::kMaxPlanets];
    unsigned int aauFought[2][FocCampaign::kMaxPlanets];
    float afIncome[FocCampaign::kMaxPlanets];
    double aadMarkup[FocCampaign::kMaxPlayers][FocCampaign::kMaxPlanets + FocCampaign::kMaxPlayers];
    char aacNames[kMaxHintNames][kNameSize];
    HintRow akHints[kMaxHintRows];
    Advance akAdvances[kMaxAdvances];
    Neighbour akNeighbours[kMaxNeighbours];
    Object auChildren[kMaxChildren];
    Held akHeld[kHeldRows];
};

struct Query
{
    unsigned int uToken;
    unsigned int uParams;
    const Params& kParams;
    int iPlayer;
    int iOwner;
    int iPlanet;
};

State* spState;
Upkeep* spUpkeep;
const Sources* spSources;
unsigned int suWork;

bool Campaign(unsigned int uPlanet)
{
    return uPlanet < GalacticSim::Planets() && !GalacticSim::Planet(uPlanet).bBackground;
}

template <typename Fn>
void ForEachPlanet(Fn fnPlanet)
{
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        if (Campaign(i))
        {
            fnPlanet(i, GalacticSim::Planet(i));
        }
    }
}

double Fraction(double dA, double dB)
{
    return dB == 0.0 ? 0.0 : dA / dB;
}

bool Give(double dValue, double* pdOut)
{
    *pdOut = dValue;
    return true;
}

bool Rounded(double dValue, int* piOut)
{
    if (!JsMath::Finite(dValue) || dValue < -2147483648.0 || dValue > 2147483646.0)
    {
        return false;
    }
    *piOut = (int)(dValue + 0.5);
    return true;
}

double Given(const Params& kParams, unsigned int uGiven, double dValue, double dDefault)
{
    return (kParams.uGiven & uGiven) ? dValue : dDefault;
}

bool HasType(const Params& kParams, Object uType)
{
    return uType != FocDatabase::kNone &&
           std::find(kParams.puTypes, kParams.puTypes + kParams.uTypes, uType) != kParams.puTypes + kParams.uTypes;
}

bool HasFaction(const Params& kParams, int iPlayer)
{
    const Object uFaction = GalacticSim::FactionOf(iPlayer);
    return uFaction != FocDatabase::kNone &&
           std::find(kParams.puFactions, kParams.puFactions + kParams.uFactions, uFaction) !=
               kParams.puFactions + kParams.uFactions;
}

double QueuedAt(const Params& kParams, unsigned int uPlanet, int iPlayer)
{
    double dCount = 0.0;
    for (int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        unsigned int uEntries = 0;
        const GalacticProduction::Entry* const pQueue =
            GalacticProduction::Queue(uPlanet, (GalacticProduction::Domain)d, &uEntries);
        for (unsigned int i = 0; i < uEntries; ++i)
        {
            if (iPlayer < 0 || pQueue[i].iPlayer == iPlayer)
            {
                dCount += (double)std::count(kParams.puTypes, kParams.puTypes + kParams.uTypes, pQueue[i].uType);
            }
        }
    }
    return dCount;
}

int BuiltAt(unsigned int uPlanet, const Params* pParams, bool bGroundOnly)
{
    int iCount = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        const bool bStructure = kObject.uKind == FocCampaign::kForceGroundStructure ||
                                (!bGroundOnly && kObject.uKind == FocCampaign::kForceOrbitalStructure);
        iCount += kObject.bAlive && bStructure && kObject.uPlanet == uPlanet &&
                          (!pParams || HasType(*pParams, GalacticSim::HeldType(kObject)))
                      ? 1
                      : 0;
    }
    return iCount;
}

int SlotsOf(const GalacticSim::SimPlanet& kPlanet)
{
    return kPlanet.bDestroyed ? 0 : FocDatabase::GetInt(kPlanet.uType, "Special_Structures_Land", kDefaultSlots);
}

double StationShare(unsigned int uPlanet)
{
    return GalacticSim::Planet(uPlanet).iStationLevel / spState->dMaxStation;
}

double MostStationShare(unsigned int uPlanet)
{
    return FocDatabase::GetInt(GalacticSim::Planet(uPlanet).uType, "Max_Space_Base", kMaxBaseLevel) /
           spState->dMaxStation;
}

double GroundShare(unsigned int uPlanet)
{
    return GalacticProduction::GroundBaseLevel(uPlanet, -1) / spState->dMaxGround;
}

double MostGroundShare(unsigned int uPlanet)
{
    const int iSlots = SlotsOf(GalacticSim::Planet(uPlanet));
    return (iSlots < kMaxBaseLevel ? iSlots : kMaxBaseLevel) / spState->dMaxGround;
}

float IncomeOf(unsigned int uPlanet)
{
    const unsigned int uFrame = GalacticClock::SyncFrame() + 1;
    if (spState->auIncomeFrame[uPlanet] != uFrame)
    {
        spState->auIncomeFrame[uPlanet] = uFrame;
        spState->afIncome[uPlanet] = GalacticEconomy::PlanetIncome(uPlanet);
    }
    return spState->afIncome[uPlanet];
}

int CreditsOf(const GalacticSim::SimPlanet& kPlanet)
{
    return JsMath::ClampedInt(FocDatabase::GetFloat(
        kPlanet.uType, kPlanet.bDestroyed ? "Planet_Destroyed_Credit_Value" : "Planet_Credit_Value", 0.0f));
}

unsigned int Controlled(int iOwner)
{
    unsigned int uCount = 0;
    ForEachPlanet([&](unsigned int, const GalacticSim::SimPlanet& kPlanet) {
        uCount += kPlanet.iControlPlayer == iOwner ? 1 : 0;
    });
    return uCount;
}

bool HasTechToProduce(const Query& kQuery, double* pdOut)
{
    const int iTech = GalacticSim::Player((unsigned int)kQuery.iOwner).iTech;
    bool bFound = false;
    for (unsigned int i = 0; i < kQuery.kParams.uTypes && !bFound; ++i)
    {
        const Object uType = kQuery.kParams.puTypes[i];
        if (uType == FocDatabase::kNone || !GalacticProduction::IsAffiliated(uType, kQuery.iOwner))
        {
            continue;
        }
        bFound = FocDatabase::GetBool(uType, "Build_Initially_Locked", false)
                     ? GalacticProduction::Unlocked(kQuery.iOwner, uType)
                     : FocDatabase::GetInt(uType, "Tech_Level", 0) <= iTech;
    }
    return kQuery.kParams.uTypes != 0 && Give(bFound ? 1.0 : 0.0, pdOut);
}

Object NextTech(int iOwner)
{
    const int iWanted = GalacticSim::Player((unsigned int)iOwner).iTech + 1;
    for (unsigned int i = 0; i < spState->uAdvances; ++i)
    {
        if (spState->akAdvances[i].iLevel == iWanted &&
            GalacticProduction::IsAffiliated(spState->akAdvances[i].uType, iOwner))
        {
            return spState->akAdvances[i].uType;
        }
    }
    return FocDatabase::kNone;
}

bool AtHead(unsigned int uPlanet, GalacticProduction::Domain eDomain, Object uType, int iPlayer,
            const GalacticProduction::Entry** ppOut)
{
    unsigned int uEntries = 0;
    *ppOut = GalacticProduction::Queue(uPlanet, eDomain, &uEntries);
    return uEntries && (*ppOut)->uType == uType && (*ppOut)->iPlayer == iPlayer;
}

double CanAdvanceTech(int iOwner)
{
    const Object uNext = NextTech(iOwner);
    if (uNext == FocDatabase::kNone)
    {
        return 0.0;
    }
    GalacticProduction::Domain eDomain = GalacticProduction::kGround;
    const bool bBuildable = GalacticProduction::TypeDomain(uNext, &eDomain);
    bool bFound = false;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet&) {
        const GalacticProduction::Entry* pEntry = 0;
        bFound = bFound || AtHead(uPlanet, GalacticProduction::kGround, uNext, iOwner, &pEntry) ||
                 AtHead(uPlanet, GalacticProduction::kSpace, uNext, iOwner, &pEntry) ||
                 (bBuildable &&
                  GalacticProduction::Admit(iOwner, uPlanet, uNext, eDomain) == GalacticProduction::kGateNone);
    });
    return bFound ? 1.0 : 0.0;
}

Upkeep& UpkeepOf(Object uType)
{
    Upkeep& kUpkeep = spUpkeep[uType];
    if (kUpkeep.bKnown)
    {
        return kUpkeep;
    }
    kUpkeep.bKnown = true;
    kUpkeep.fMaintenance = FocDatabase::GetFloat(uType, "Maintenance_Cost", 0.0f);
    kUpkeep.fSeconds = FocDatabase::GetFloat(uType, "Build_Time_Seconds", 0.0f);
    kUpkeep.fPrice = (float)JsMath::ClampedInt(FocDatabase::GetFloat(uType, "Build_Cost_Credits", 0.0f));
    kUpkeep.uFirst = spState->uChildren;
    for (const char* pcTag : {"Company_Units", "Squadron_Units"})
    {
        GalacticTypes::ForEachListItem(uType, pcTag, [&](const char* pcName) {
            const Object uChild = FocDatabase::Find(FocDatabase::GameObjects, pcName);
            if (uChild != FocDatabase::kNone && spState->uChildren < kMaxChildren)
            {
                spState->auChildren[spState->uChildren++] = uChild;
                ++kUpkeep.uChildren;
            }
            return true;
        });
    }
    return kUpkeep;
}

bool HasUnit(const Query& kQuery, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    const double dCount = Given(kParams, kGivenCount, kParams.dCount, 1.0);
    if (!kParams.uTypes || !(dCount >= -2147483648.0 && dCount <= 2147483647.0))
    {
        return false;
    }
    double dLeft = JsMath::Trunc(dCount);
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.iOwner != kQuery.iOwner)
        {
            continue;
        }
        const Object uType = GalacticSim::HeldType(kObject);
        const Upkeep& kUpkeep = UpkeepOf(uType);
        dLeft -= HasType(kParams, uType) ? 1.0 : 0.0;
        for (unsigned int c = 0; c < kUpkeep.uChildren; ++c)
        {
            dLeft -= HasType(kParams, spState->auChildren[kUpkeep.uFirst + c]) ? 1.0 : 0.0;
        }
    }
    const bool bComplete = Given(kParams, kGivenComplete, kParams.dComplete, 0.0) > 0.0;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        dLeft -= kPlanet.iStationOwner == kQuery.iOwner && HasType(kParams, kPlanet.uStation) ? 1.0 : 0.0;
        dLeft -= bComplete ? 0.0 : QueuedAt(kParams, uPlanet, kQuery.iOwner);
    });
    return Give(dLeft <= 0.0 ? 1.0 : 0.0, pdOut);
}

double UpkeepRate(Object uType, float fFactor)
{
    const Upkeep& kUpkeep = UpkeepOf(uType);
    const float fCoefficient = Fround((double)kUpkeep.fMaintenance * fFactor);
    if (fCoefficient == 0.0f || kUpkeep.fSeconds == 0.0f)
    {
        return 0.0;
    }
    const float fRate = Fround(Fround((double)kUpkeep.fPrice / kUpkeep.fSeconds) / (double)GalacticClock::kLogicFps);
    return (double)fCoefficient * fRate;
}

double GrossOf(int iOwner)
{
    double dGross = 0.0;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        dGross += kPlanet.iControlPlayer == iOwner ? IncomeOf(uPlanet) : 0.0;
    });
    return dGross;
}

bool CostsOf(int iOwner, double* pdOut)
{
    const Object uFaction = GalacticSim::FactionOf(iOwner);
    const bool bNeutral = FocDatabase::GetBool(uFaction, "Is_Neutral", false);
    if (!bNeutral && !FocDatabase::Has(uFaction, "Maintenance_Cost"))
    {
        return false;
    }
    const float fFactor = bNeutral ? 0.0f : FocDatabase::GetFloat(uFaction, "Maintenance_Cost", 0.0f);
    double dTotal = 0.0;
    for (unsigned int f = 0; f < GalacticFleets::Alive() && fFactor != 0.0f; ++f)
    {
        const unsigned int uFleet = GalacticFleets::AliveAt(f);
        if (GalacticFleets::At(uFleet).iOwner != iOwner)
        {
            continue;
        }
        for (unsigned int o = GalacticFleets::First(uFleet); o != GalacticFleets::kNoFleet; o = GalacticFleets::Next(o))
        {
            const Object uType = GalacticSim::HeldType(GalacticSim::ObjectAt(o));
            dTotal += UpkeepRate(uType, fFactor);
            const Upkeep& kUpkeep = UpkeepOf(uType);
            for (unsigned int i = 0; i < kUpkeep.uChildren; ++i)
            {
                dTotal += UpkeepRate(spState->auChildren[kUpkeep.uFirst + i], fFactor);
            }
        }
    }
    return Give(dTotal, pdOut);
}

bool MaintenanceOf(int iOwner, double* pdOut)
{
    const double dGross = GrossOf(iOwner);
    if (dGross == 0.0)
    {
        return Give(0.0, pdOut);
    }
    double dCosts = 0.0;
    return CostsOf(iOwner, &dCosts) && Give(dCosts / dGross, pdOut);
}

bool NetIncomeOf(int iOwner, double* pdOut)
{
    double dCosts = 0.0;
    return CostsOf(iOwner, &dCosts) && Give(GrossOf(iOwner) - dCosts, pdOut);
}

bool BudgetFraction(const Query& kQuery, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    const Object uType = kParams.uTypes == 1 ? kParams.puTypes[0] : FocDatabase::kNone;
    if (uType == FocDatabase::kNone)
    {
        return false;
    }
    const Upkeep& kUpkeep = UpkeepOf(uType);
    const float fPrice = kUpkeep.fPrice;
    const GalacticProduction::Domain eDomain =
        GalacticProduction::IsBuiltOnGround(uType) ? GalacticProduction::kGround : GalacticProduction::kSpace;
    float fCost = fPrice;
    float fSeconds = kUpkeep.fSeconds;
    bool bActive = false;
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const GalacticProduction::Entry* pEntry = 0;
        if (!Campaign(p) || !AtHead(p, eDomain, uType, kQuery.iOwner, &pEntry))
        {
            continue;
        }
        Task kTask = {};
        if (!spSources || !spSources->pfnTask(kQuery.iOwner, p, *pEntry, &kTask))
        {
            return Give(0.0, pdOut);
        }
        if (kTask.bFinished)
        {
            continue;
        }
        if (!kTask.bGoal)
        {
            return Give(0.0, pdOut);
        }
        if (pEntry->fSeconds == 0.0f)
        {
            return false;
        }
        const float fLeft = std::min(1.0f, std::max(0.0f, Fround((double)pEntry->fLast / pEntry->fSeconds)));
        fCost = std::min(fCost, Fround((double)fLeft * fPrice));
        fCost = Fround((double)std::min(fCost, kTask.fCostToCompletion) - kTask.fSpendable);
        fSeconds = std::min(fSeconds, Fround((double)pEntry->iRemaining / (double)GalacticClock::kLogicFps));
        fSeconds = std::min(fSeconds, kTask.fBudgetSeconds);
        bActive = true;
    }
    Budget kBudget = {0.0f, GalacticSim::Player((unsigned int)kQuery.iOwner).fCredits};
    unsigned int uCategory = kAllCategories;
    if (kParams.uGiven & kGivenCategory)
    {
        if (kParams.dCategory < 0.0 || kParams.dCategory >= (double)kAllCategories)
        {
            return false;
        }
        uCategory = (unsigned int)kParams.dCategory;
        kBudget.fResources = 0.0f;
    }
    if (spSources)
    {
        spSources->pfnBudget(kQuery.iOwner, uCategory, &kBudget);
    }
    double dSupport = Fround((double)fSeconds * kBudget.fIncome);
    dSupport += bActive ? 0.0 : kBudget.fResources;
    if ((double)fCost < kLeastCost)
    {
        return Give(0.0, pdOut);
    }
    return Give(dSupport > 0.0 ? fCost / dSupport : kNeverPaid, pdOut);
}

bool MaskOf(const Params& kParams, GalacticAutoResolve::Mask* puOut)
{
    *puOut = ~0ull;
    if (!(kParams.uGiven & kGivenCategory))
    {
        return true;
    }
    if (!(kParams.dCategory >= 0.0 && kParams.dCategory < kMaskLimit))
    {
        return false;
    }
    *puOut = (GalacticAutoResolve::Mask)kParams.dCategory;
    return true;
}

bool ActiveGoals(const Query& kQuery, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    GalacticAutoResolve::Mask uMask = 0;
    return kParams.uCategories == 1 && MaskOf(kParams, &uMask) &&
           Give(spSources ? spSources->pfnGoals(kQuery.iOwner, uMask) : 0.0, pdOut);
}

bool CountBases(const Query& kQuery, Token eToken, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    int iLevel = 0;
    int iCount = 0;
    const bool bLevel = Rounded(Given(kParams, kGivenLevel, kParams.dLevel, 1.0), &iLevel) && iLevel >= 1;
    const bool bCount = Rounded(Given(kParams, kGivenCount, kParams.dCount, 1.0), &iCount);
    bool bValid = eToken == kStructureTotal || bCount;
    double dFound = 0.0;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        if (!bValid || kPlanet.iControlPlayer != kQuery.iOwner)
        {
            return;
        }
        double dValue = 0.0;
        if (eToken == kStructureTotal || eToken == kHasStructureSum)
        {
            bValid = Read(eToken == kStructureTotal ? kStructureCount : kHasStructure, kQuery.uParams, kParams,
                          kQuery.iPlayer, (int)uPlanet, &dValue);
        }
        else
        {
            bValid = bLevel;
            dValue = (eToken == kNumGroundbase ? GalacticProduction::GroundBaseLevel(uPlanet, -1)
                                               : kPlanet.iStationLevel) >= iLevel
                         ? 1.0
                         : 0.0;
        }
        dFound += dValue;
    });
    if (!bValid || eToken == kStructureTotal)
    {
        return bValid && Give(dFound, pdOut);
    }
    const double dTotal = std::max(0.0, dFound - ((double)iCount - 1.0));
    const bool bNumber = eToken == kNumStarbase || eToken == kNumGroundbase;
    return Give(bNumber ? dTotal : std::min(1.0, dTotal), pdOut);
}

double Maxed(int iOwner, bool bStation)
{
    unsigned int uOwned = 0;
    unsigned int uMaxed = 0;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        if (kPlanet.iControlPlayer == iOwner)
        {
            ++uOwned;
            uMaxed += (bStation ? StationShare(uPlanet) == MostStationShare(uPlanet)
                                : GroundShare(uPlanet) == MostGroundShare(uPlanet))
                          ? 1
                          : 0;
        }
    });
    return Fraction(uMaxed, uOwned);
}

bool IsDifficulty(const Query& kQuery, double* pdOut)
{
    if (!GalacticAiData::Is_AI_Player(kQuery.iOwner))
    {
        return Give(0.0, pdOut);
    }
    return (kQuery.kParams.uGiven & kGivenDifficulty) &&
           Give(kQuery.kParams.dDifficulty == GalacticSim::Start().iDifficulty ? 1.0 : 0.0, pdOut);
}

bool SumRaw(int iPlayer, unsigned int uRaw, bool bMost, double* pdOut)
{
    double dTotal = 0.0;
    bool bRead = true;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet&) {
        double dValue = 0.0;
        bRead = bRead && Read(uRaw, 0, kNoParams, iPlayer, (int)uPlanet, &dValue);
        dTotal = bMost ? std::max(dTotal, dValue) : dTotal + dValue;
    });
    return Give(dTotal, pdOut) && bRead;
}

bool Defended(const Query& kQuery, bool bGround, double* pdOut)
{
    const unsigned int uToken =
        (bGround ? kHasGroundForce : kHasSpaceForce) | (kQuery.iOwner == kQuery.iPlayer ? 0 : kHostile);
    double dSum = 0.0;
    unsigned int uCount = 0;
    bool bRead = true;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        double dValue = 0.0;
        if (kPlanet.iControlPlayer == kQuery.iOwner)
        {
            bRead = bRead && Read(uToken, 0, kNoParams, kQuery.iPlayer, (int)uPlanet, &dValue);
            dSum += dValue;
            ++uCount;
        }
    });
    return bRead && Give(Fraction(dSum, uCount), pdOut);
}

bool Threatened(int iOwner, double* pdOut)
{
    if (GalacticAiData::HumanSeat(iOwner))
    {
        return Give(0.0, pdOut);
    }
    bool abFleet[FocCampaign::kMaxPlanets] = {};
    for (unsigned int f = 0; f < GalacticFleets::Alive(); ++f)
    {
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(GalacticFleets::AliveAt(f));
        if (!kFleet.bOnLeg && Campaign(kFleet.uPlanet) && GalacticAiData::HumanSeat(kFleet.iOwner))
        {
            abFleet[kFleet.uPlanet] = true;
        }
    }
    bool bFound = false;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        const Neighbour* pNear = 0;
        const unsigned int uNear = Neighbours(uPlanet, &pNear);
        const bool bHuman = abFleet[uPlanet] && GalacticAiData::HumanSeat(kPlanet.iOwner);
        for (unsigned int i = 0; bHuman && !bFound && i < uNear; ++i)
        {
            bFound = GalacticSim::Planet(pNear[i].uPlanet).iOwner == iOwner;
        }
    });
    return spState->bNeighbours && Give(bFound ? 1.0 : 0.0, pdOut);
}

bool Nearby(const Query& kQuery, unsigned int uRaw, double dAll, double* pdOut)
{
    const double dAttenuator = Given(kQuery.kParams, kGivenAttenuator, kQuery.kParams.dAttenuator, 1.0);
    const Neighbour* pNear = 0;
    const unsigned int uNear = Neighbours((unsigned int)kQuery.iPlanet, &pNear);
    double dTotal = 0.0;
    for (unsigned int i = 0; i < uNear; ++i)
    {
        double dValue = 0.0;
        if (!Read(uRaw, kQuery.uParams, kQuery.kParams, kQuery.iPlayer, (int)pNear[i].uPlanet, &dValue))
        {
            return false;
        }
        dTotal += (1.0 - (1.0 - dAttenuator) * (pNear[i].fDistance / spState->dRange)) * dValue;
    }
    if (dAll == 0.0)
    {
        return dTotal == 0.0 && Give(0.0, pdOut);
    }
    return spState->bNeighbours && Give(dTotal / dAll, pdOut);
}

template <typename Fn>
void ForEachUnitAt(unsigned int uPlanet, bool bSpace, bool bGround, Fn fnUnit)
{
    for (unsigned int i = 0; bGround && i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uKind == FocCampaign::kForceGarrison && kObject.uPlanet == uPlanet)
        {
            fnUnit(kObject.iOwner, GalacticSim::HeldType(kObject));
        }
    }
    for (unsigned int f = 0; bSpace && f < GalacticFleets::Alive(); ++f)
    {
        const unsigned int uFleet = GalacticFleets::AliveAt(f);
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
        for (unsigned int o = !kFleet.bOnLeg && kFleet.uPlanet == uPlanet ? GalacticFleets::First(uFleet)
                                                                        : GalacticFleets::kNoFleet;
             o != GalacticFleets::kNoFleet; o = GalacticFleets::Next(o))
        {
            fnUnit(kFleet.iOwner, GalacticSim::HeldType(GalacticSim::ObjectAt(o)));
        }
    }
}

bool UnitBits(const Query& kQuery, GalacticAiForces::Side eSide, bool bGround, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    GalacticAutoResolve::Mask uMask = 0;
    const unsigned int uSlots = kParams.uTypes + kParams.uCategories;
    if (!uSlots || uSlots > kMaxBits || kParams.uCategories > 1 || !MaskOf(kParams, &uMask))
    {
        return false;
    }
    unsigned int uBits = 0;
    ForEachUnitAt((unsigned int)kQuery.iPlanet, !bGround, bGround, [&](int iOwner, Object uType) {
        if (!GalacticAiForces::Related(kQuery.iPlayer, eSide, iOwner))
        {
            return;
        }
        for (unsigned int i = 0; i < kParams.uTypes; ++i)
        {
            if (uType != FocDatabase::kNone && kParams.puTypes[i] == uType)
            {
                uBits |= 1u << i;
                break;
            }
        }
        const bool bCategory = kParams.uCategories && (!uMask || (GalacticAutoResolve::TypeMask(uType) & uMask));
        uBits |= bCategory ? 1u << kParams.uTypes : 0;
    });
    return Give((int)uBits, pdOut);
}

double AntiStealth(int iPlayer, unsigned int uPlanet)
{
    double dMissed = 1.0;
    const auto fnDetects = [&](Object uType) {
        if (uType == FocDatabase::kNone)
        {
            return;
        }
        suWork += kAbilityWork;
        double dBest = 0.0;
        GalacticTypes::ForEachMemberAbility(uType, "Detect_Hero_Ability", true, [&](FocDatabase::Node uAbility) {
            if (FocNumbers::ParseBool(GalacticTypes::NodeValue(uAbility, "Initially_Enabled"), true))
            {
                dBest = std::max(dBest, (double)GalacticTypes::NodeFloat(uAbility, "Detection_Chance", 0.0f));
            }
        });
        dMissed *= 1.0 - std::min(1.0, dBest);
    };
    ForEachUnitAt(uPlanet, true, false, [&](int iOwner, Object uType) {
        if (GalacticAiForces::Related(iPlayer, GalacticAiForces::kEnemy, iOwner))
        {
            fnDetects(uType);
        }
    });
    ForEachUnitAt(uPlanet, false, true, [&](int, Object uType) { fnDetects(uType); });
    return 1.0 - dMissed;
}

bool ReadForce(const Query& kQuery, Token eToken, double* pdOut)
{
    using namespace GalacticAiForces;
    const Side eSide = (kQuery.uToken & kHostile) ? kEnemy : kFriendly;
    const unsigned int uPlanet = (unsigned int)kQuery.iPlanet;
    switch (eToken)
    {
    case kStarbaseRaw:
        return Give(StationPower(kQuery.iPlayer, eSide, uPlanet), pdOut);
    case kSpaceBits:
    case kGroundBits:
        return UnitBits(kQuery, eSide, eToken == kGroundBits, pdOut);
    case kSpaceSeen:
    case kSpaceSeenRaw:
    case kGroundSeen:
    case kGroundSeenRaw:
        return !spState->bFog && Give(0.0, pdOut);
    case kAntiStealth:
        return Give(AntiStealth(kQuery.iPlayer, uPlanet), pdOut);
    default:
        break;
    }
    if (eToken == kHasSpaceForce || eToken == kHasGroundForce)
    {
        const unsigned int uPresent = Presence(uPlanet, eToken == kHasSpaceForce ? kSpace : kGround);
        bool bFound = false;
        for (unsigned int i = 0; i < GalacticSim::Players() && !bFound; ++i)
        {
            bFound = (uPresent >> i & 1u) && Related(kQuery.iPlayer, eSide, (int)i) &&
                     (!kQuery.kParams.uFactions || HasFaction(kQuery.kParams, (int)i));
        }
        return Give(bFound ? 1.0 : 0.0, pdOut);
    }
    if (eToken == kSpaceRaw || eToken == kGroundRaw)
    {
        GalacticAutoResolve::Mask uMask = 0;
        return MaskOf(kQuery.kParams, &uMask) &&
               PlanetTotal(kQuery.iPlayer, eSide, eToken == kSpaceRaw ? kSpace : kGround, uPlanet, uMask, pdOut);
    }
    const bool bGround = eToken == kGroundTotal || eToken == kGroundOfSide || eToken == kNearbyGround;
    const bool bNearby = eToken == kNearbySpace || eToken == kNearbyGround;
    const unsigned int uRaw = (bGround ? kGroundRaw : kSpaceRaw) | (kQuery.uToken & kHostile);
    double dValue = 0.0;
    double dAll = 0.0;
    double dOther = 0.0;
    if (!Read(uRaw, kQuery.uParams, kQuery.kParams, kQuery.iPlayer, kQuery.iPlanet, &dValue) ||
        !(eToken == kSpaceOfPlanet ? Read(uRaw, 0, kNoParams, kQuery.iPlayer, kQuery.iPlanet, &dAll)
                                   : SumRaw(kQuery.iPlayer, uRaw, eToken == kSpaceOfMost, &dAll)))
    {
        return false;
    }
    if ((bNearby || eToken == kSpaceTotal || eToken == kGroundTotal) &&
        !SumRaw(kQuery.iPlayer, uRaw ^ kHostile, false, &dOther))
    {
        return false;
    }
    dAll += dOther;
    if (bNearby)
    {
        return Nearby(kQuery, uRaw, dAll, pdOut);
    }
    return Give(dValue == 0.0 ? 0.0 : dAll < dValue ? 1.0 : std::min(1.0, std::max(0.0, dValue / dAll)), pdOut);
}

bool ReadGame(const Query& kQuery, Token eToken, double* pdOut)
{
    if (eToken == kGameSpace || eToken == kGameGround)
    {
        return SumRaw(kQuery.iPlayer, (eToken == kGameSpace ? kSpaceRaw : kGroundRaw) | kHostile, false, pdOut);
    }
    if (eToken == kGameFriendSpace)
    {
        return SumRaw(kQuery.iPlayer, kSpaceRaw, false, pdOut);
    }
    if (eToken == kAge)
    {
        return Give(Fround((double)GalacticClock::ModeFrame() / GalacticClock::kLogicFps), pdOut);
    }
    if (eToken == kTimeline)
    {
        return Give(0.0, pdOut);
    }
    if (eToken == kIsStoryCampaign)
    {
        return Give(FocDatabase::GetBool(GalacticSim::Start().uCampaign, "Is_Story_Campaign", false) ? 1.0 : 0.0,
                    pdOut);
    }
    unsigned int uCorrupted = 0;
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet&) {
        uCorrupted += GalacticCorruption::Corrupted(uPlanet) ? 1 : 0;
    });
    return Give(eToken == kPlanetsCorrupted ? Fraction(uCorrupted, spState->uPlanets) : uCorrupted, pdOut);
}

bool ReadPlayer(const Query& kQuery, Token eToken, double* pdOut)
{
    const int iOwner = kQuery.iOwner;
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iOwner);
    switch (eToken)
    {
    case kPlanetsControlled:
        return Give(Fraction(Controlled(iOwner), spState->uPlanets), pdOut);
    case kPlanetsControlledRaw:
        return Give(Controlled(iOwner), pdOut);
    case kCredits:
        return Give(kPlayer.fCredits, pdOut);
    case kTechLevel:
        return Give(kPlayer.iTech, pdOut);
    case kIsFaction:
        return Give(HasFaction(kQuery.kParams, iOwner) ? 1.0 : 0.0, pdOut);
    case kIsDifficulty:
        return IsDifficulty(kQuery, pdOut);
    case kHomePlanet:
    {
        const int iHome = GalacticSim::Start().akPlayers[iOwner].iHome;
        return iHome >= 0 && Give(GalacticSim::Planet((unsigned int)iHome).uType + 1.0, pdOut);
    }
    case kHasUnit:
        return HasUnit(kQuery, pdOut);
    case kHasTechToProduce:
        return HasTechToProduce(kQuery, pdOut);
    case kCanAdvanceTech:
        return Give(CanAdvanceTech(iOwner), pdOut);
    case kMaintenance:
        return MaintenanceOf(iOwner, pdOut);
    case kBudgetFraction:
        return BudgetFraction(kQuery, pdOut);
    case kActiveGoals:
        return ActiveGoals(kQuery, pdOut);
    case kSpaceAge:
    case kGroundAge:
        return !spState->bFog && Give(0.0, pdOut);
    case kPlayerSpace:
    case kPlayerGround:
    {
        GalacticAutoResolve::Mask uMask = 0;
        return MaskOf(kQuery.kParams, &uMask) &&
               GalacticAiForces::PlayerTotal(
                   iOwner, eToken == kPlayerSpace ? GalacticAiForces::kSpace : GalacticAiForces::kGround, uMask, pdOut);
    }
    case kSpaceDefended:
    case kGroundDefended:
        return Defended(kQuery, eToken == kGroundDefended, pdOut);
    case kNetIncome:
        return NetIncomeOf(iOwner, pdOut);
    case kThreatened:
        return Threatened(iOwner, pdOut);
    case kIslandShare:
        return Give(GalacticAiReach::IslandShare(iOwner), pdOut);
    case kMaxedStarbases:
    case kMaxedGroundbases:
        return Give(Maxed(iOwner, eToken == kMaxedStarbases), pdOut);
    default:
        return CountBases(kQuery, eToken, pdOut);
    }
}

bool StructuresOf(const Query& kQuery, Token eToken, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    const unsigned int uPlanet = (unsigned int)kQuery.iPlanet;
    if (!kParams.uTypes)
    {
        return false;
    }
    const bool bComplete = Given(kParams, kGivenComplete, kParams.dComplete, 0.0) == 1.0;
    const int iBuilt = BuiltAt(uPlanet, &kParams, false);
    if (eToken == kStructureCount)
    {
        return Give(iBuilt + (bComplete ? 0.0 : QueuedAt(kParams, uPlanet, -1)), pdOut);
    }
    unsigned int uEntries = 0;
    const GalacticProduction::Entry* const pQueue =
        GalacticProduction::Queue(uPlanet, GalacticProduction::kGround, &uEntries);
    return Give(iBuilt || (!bComplete && uEntries && HasType(kParams, pQueue->uType)) ? 1.0 : 0.0, pdOut);
}

double IncomeShare(unsigned int uPlanet)
{
    const int iOwner = GalacticSim::Planet(uPlanet).iControlPlayer;
    int iMost = 0;
    ForEachPlanet([&](unsigned int, const GalacticSim::SimPlanet& kPlanet) {
        iMost = kPlanet.iControlPlayer == iOwner ? std::max(iMost, CreditsOf(kPlanet)) : iMost;
    });
    return std::min(1.0, std::max(0.0, Fraction(CreditsOf(GalacticSim::Planet(uPlanet)), iMost)));
}

double ActiveRoutes(unsigned int uPlanet)
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    unsigned int uActive = 0;
    for (unsigned int r = 0; r < kStart.uRoutes; ++r)
    {
        const FocCampaign::Route& kRoute = kStart.akRoutes[r];
        const int iOwner = GalacticSim::Planet(kRoute.uA).iOwner;
        uActive += (kRoute.uA == uPlanet || kRoute.uB == uPlanet) && iOwner >= 0 &&
                           GalacticTypes::Allied(GalacticSim::FactionOf(iOwner),
                                                 GalacticSim::FactionOf(GalacticSim::Planet(kRoute.uB).iOwner))
                       ? 1
                       : 0;
    }
    return Fraction(uActive, spState->auRoutes[uPlanet]);
}

bool IsConnectedTo(const Query& kQuery, double* pdOut)
{
    const Params& kParams = kQuery.kParams;
    if (!spState->bNeighbours || (!kParams.uTypes && !kParams.uFactions))
    {
        return false;
    }
    const double dAttenuator = Given(kParams, kGivenAttenuator, kParams.dAttenuator, 0.0);
    double dBest = 0.0;
    const Neighbour* pNear = 0;
    const unsigned int uNear = Neighbours((unsigned int)kQuery.iPlanet, &pNear);
    for (unsigned int i = 0; i < uNear; ++i)
    {
        const GalacticSim::SimPlanet& kOther = GalacticSim::Planet(pNear[i].uPlanet);
        if (pNear[i].uPlanet == (unsigned int)kQuery.iPlanet ||
            (!HasType(kParams, kOther.uType) && !HasFaction(kParams, kOther.iOwner)))
        {
            continue;
        }
        if (dAttenuator <= 0.0)
        {
            return Give(1.0, pdOut);
        }
        if (spState->dRange == 0.0)
        {
            return false;
        }
        const double dDistance = pNear[i].bRoute ? 0.0 : pNear[i].fDistance;
        dBest = std::max(dBest, 1.0 - dAttenuator * (dDistance / spState->dRange));
    }
    return Give(dBest, pdOut);
}

bool ReadHint(unsigned int uName, int iPlayer, int iPlanet, double* pdOut)
{
    bool bFound = false;
    for (unsigned int i = 0; i < spState->uHints; ++i)
    {
        const HintRow& kRow = spState->akHints[i];
        if (kRow.uPlayer != (unsigned int)iPlayer || kRow.uName != uName)
        {
            continue;
        }
        if (kRow.iPlanet == iPlanet)
        {
            return Give(kRow.dValue, pdOut);
        }
        if (kRow.iPlanet == kAnyPlanet && !bFound)
        {
            bFound = Give(kRow.dValue, pdOut);
        }
    }
    return bFound;
}

bool TargetControl(const Query& kQuery, double* pdOut)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet((unsigned int)kQuery.iPlanet);
    const double dMost = GalacticSim::TheConstants().fMaxControl;
    const double dControl = JsMath::Trunc(fabs((double)kPlanet.fControl));
    return dMost != 0.0 && Give((kPlanet.iControlPlayer == kQuery.iPlayer ? dControl : -dControl) / dMost, pdOut);
}

double SinceConflict(unsigned int uPlanet, bool bGround)
{
    if (!spState->aabFought[bGround][uPlanet])
    {
        return kNeverFought;
    }
    return ((double)GalacticClock::SyncFrame() - spState->aauFought[bGround][uPlanet]) *
           Fround(1.0 / GalacticClock::kLogicFps);
}

bool ReadCorruption(const Query& kQuery, Token eToken, double* pdOut)
{
    const unsigned int uPlanet = (unsigned int)kQuery.iPlanet;
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(uPlanet);
    if (!pSite)
    {
        return false;
    }
    if (eToken == kHasSiphon)
    {
        return Give(pSite->iSiphonTo >= 0 ? 1.0 : 0.0, pdOut);
    }
    if (eToken == kCorrupted)
    {
        return Give(GalacticCorruption::Corrupted(uPlanet) ? 1.0 : 0.0, pdOut);
    }
    if (eToken == kCorruptionMoves)
    {
        return Give(GalacticCorruption::Transitioning(uPlanet) ? 1.0 : 0.0, pdOut);
    }
    if (eToken == kCorruptionAge)
    {
        return Give(Fround(((double)GalacticClock::ModeFrame() - pSite->uLastChange) *
                           Fround(1.0 / GalacticClock::kLogicFps)),
                    pdOut);
    }
    const Neighbour* pNear = 0;
    const unsigned int uNear = Neighbours(uPlanet, &pNear);
    bool bFound = false;
    for (unsigned int i = 0; i < uNear && !bFound; ++i)
    {
        bFound = GalacticCorruption::Corrupted(pNear[i].uPlanet);
    }
    return spState->bNeighbours && Give(bFound ? 1.0 : 0.0, pdOut);
}

bool ReadMarket(const Query& kQuery, Token eToken, double* pdOut)
{
    const unsigned int uPlanet = (unsigned int)kQuery.iPlanet;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const double dModifier = FocDatabase::GetFloat(kPlanet.uType, "Planet_Black_Market_Modifier", 0.0f);
    if (eToken == kMarketModifier)
    {
        return JsMath::Finite(dModifier) && Give(dModifier, pdOut);
    }
    int iBuyer = 0;
    while (iBuyer < (int)GalacticSim::Players() && !HasFaction(kQuery.kParams, iBuyer))
    {
        ++iBuyer;
    }
    if (iBuyer == (int)GalacticSim::Players())
    {
        return false;
    }
    if (eToken == kMarketAvailable && GalacticCorruption::Current(uPlanet) != GalacticCorruption::kBlackMarket)
    {
        return Give(0.0, pdOut);
    }
    if (!GalacticSim::ValidPlayer(kPlanet.iOwner))
    {
        return false;
    }
    double dCheapest = kNoPrice;
    bool bFound = false;
    for (unsigned int i = 0; i < GalacticMarket::Items(); ++i)
    {
        const GalacticMarket::Item& kItem = GalacticMarket::ItemAt(i);
        if (kItem.uFaction != GalacticSim::FactionOf(kPlanet.iOwner) || GalacticMarket::Owned(iBuyer, i))
        {
            continue;
        }
        bFound = true;
        const bool bUncommon = GalacticTech::Displayed(kPlanet.iOwner) < kItem.iTech;
        dCheapest = std::min(dCheapest, (double)kItem.fCost * (bUncommon ? kItem.fUncommon : 1.0f));
    }
    const double dValue = eToken == kMarketAvailable ? (bFound ? 1.0 : 0.0) : dCheapest + dModifier;
    return JsMath::Finite(dValue) && Give(dValue, pdOut);
}

bool ReadTarget(const Query& kQuery, Token eToken, double* pdOut)
{
    const unsigned int uPlanet = (unsigned int)kQuery.iPlanet;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    switch (eToken)
    {
    case kTypeToken:
        return Give(kPlanet.uType + 1.0, pdOut);
    case kStructureCount:
    case kHasStructure:
        return StructuresOf(kQuery, eToken, pdOut);
    case kStarbaseLevel:
        return Give(StationShare(uPlanet), pdOut);
    case kStarbaseLevelRaw:
        return Give(kPlanet.iStationLevel, pdOut);
    case kGroundbaseLevel:
        return Give(GroundShare(uPlanet), pdOut);
    case kGroundbaseLevelRaw:
        return Give(GalacticProduction::GroundBaseLevel(uPlanet, -1), pdOut);
    case kMaxStarbaseLevel:
        return Give(MostStationShare(uPlanet), pdOut);
    case kMaxGroundbaseLevel:
        return Give(MostGroundShare(uPlanet), pdOut);
    case kStructureSlots:
        return FocDatabase::Has(kPlanet.uType, "Special_Structures_Land") &&
               Give(Fround(FocDatabase::GetInt(kPlanet.uType, "Special_Structures_Land", 0) / spState->dMaxSlots),
                    pdOut);
    case kStructureSlotsRaw:
        return Give(SlotsOf(kPlanet), pdOut);
    case kOpenStructureSlots:
    {
        const int iSlots = SlotsOf(kPlanet);
        return Give(iSlots ? Fround(1.0 - Fraction(BuiltAt(uPlanet, 0, true), iSlots)) : 0.0, pdOut);
    }
    case kOpenCompanySlots:
        return Give((double)GalacticFleets::GroundCapacity() - GalacticFleets::Landed(uPlanet), pdOut);
    case kSurfaceAccessible:
        return Give(!kPlanet.bDestroyed && FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true)
                        ? 1.0
                        : 0.0,
                    pdOut);
    case kHumanControlled:
        return Give(GalacticSim::ValidPlayer(kPlanet.iOwner) &&
                            GalacticSim::Player((unsigned int)kPlanet.iOwner).bHuman
                        ? 1.0
                        : 0.0,
                    pdOut);
    case kBaseIncome:
        return Give(spState->dLargestIncome > 0.0
                        ? Fround(std::max(0.0, FocDatabase::GetFloat(kPlanet.uType, "Planet_Credit_Value", 0.0f) /
                                                   spState->dLargestIncome))
                        : 0.0,
                    pdOut);
    case kBaseIncomeShare:
        return Give(IncomeShare(uPlanet), pdOut);
    case kIncome:
        return Give(IncomeOf(uPlanet), pdOut);
    case kTradeRoutes:
        return Give(Fraction(spState->auRoutes[uPlanet], spState->uMostRoutes), pdOut);
    case kActiveTradeRoutes:
        return Give(ActiveRoutes(uPlanet), pdOut);
    case kMarkupSum:
        return Give(spState->aadMarkup[kQuery.iPlayer][uPlanet], pdOut);
    case kIsConnectedTo:
        return IsConnectedTo(kQuery, pdOut);
    case kConnectsByForce:
    case kConnectsLargest:
        return Give(GalacticAiReach::Connects(kQuery.iPlayer, uPlanet, eToken == kConnectsLargest) ? 1.0 : 0.0, pdOut);
    case kTargetFaction:
        return GalacticSim::ValidPlayer(kPlanet.iOwner) &&
               Give(HasFaction(kQuery.kParams, kPlanet.iOwner) ? 1.0 : 0.0, pdOut);
    case kTargetControl:
        return TargetControl(kQuery, pdOut);
    case kSpaceConflict:
    case kGroundConflict:
        return Give(SinceConflict(uPlanet, eToken == kGroundConflict), pdOut);
    case kHasSiphon:
    case kCorrupted:
    case kNearCorruption:
    case kCorruptionMoves:
    case kCorruptionAge:
        return ReadCorruption(kQuery, eToken, pdOut);
    case kKeepsInfluence:
        return Give(FocDatabase::GetBool(kPlanet.uType, "Planet_Retains_Residual_Influence", true) ? 1.0 : 0.0, pdOut);
    case kMarketModifier:
    case kMarketAvailable:
    case kMarketPrice:
        return ReadMarket(kQuery, eToken, pdOut);
    case kHint:
        return ReadHint(kQuery.uToken >> kArgumentShift, kQuery.iPlayer, kQuery.iPlanet, pdOut);
    default:
        return ReadForce(kQuery, eToken, pdOut);
    }
}

Held* HeldRow(const Query& kQuery)
{
    const unsigned int uKey = (kQuery.uToken * 31u + kQuery.uParams) * 0x9E3779B1u +
                              ((unsigned int)kQuery.iPlayer * 1024u + (unsigned int)kQuery.iPlanet + 1u) * 0x85EBCA6Bu;
    unsigned int uRow = (uKey ^ (uKey >> 15)) % kHeldRows;
    for (unsigned int i = 0; i < kHeldProbes; ++i, uRow = (uRow + 1) % kHeldRows)
    {
        Held& kHeld = spState->akHeld[uRow];
        if (!kHeld.uStamp || (kHeld.uToken == kQuery.uToken && kHeld.uParams == kQuery.uParams &&
                              kHeld.iPlayer == kQuery.iPlayer && kHeld.iPlanet == kQuery.iPlanet))
        {
            return &kHeld;
        }
    }
    if (!spState->uHeldRefused++)
    {
        EawLog("galactic ai: the table of held values is full, the rest is read every time");
    }
    return 0;
}

int HumanPlayer()
{
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (GalacticSim::Player(i).bHuman)
        {
            return (int)i;
        }
    }
    return -1;
}

unsigned int HintName(const char* pcName)
{
    unsigned int i = 0;
    while (i < spState->uNames && !SameName(spState->aacNames[i], pcName))
    {
        ++i;
    }
    if (i == spState->uNames)
    {
        if (i == kMaxHintNames || strlen(pcName) >= kNameSize)
        {
            EawLog("galactic ai: the hint %s is refused, its table holds %u", pcName, kMaxHintNames);
            return kNotReady;
        }
        strcpy_s(spState->aacNames[spState->uNames++], pcName);
    }
    return i;
}

void AddHint(unsigned int uPlayer, int iPlanet, const char* pcName, const char* pcValue)
{
    double dValue = 0.0;
    const unsigned int uName = HintName(pcName);
    if (uName == kNotReady || !FocNumbers::ParseNumber(pcValue, &dValue) || !JsMath::Finite(dValue) ||
        spState->uHints == kMaxHintRows)
    {
        EawLog("galactic ai: the hint %s is refused, it has no number or its table is full", pcName);
        return;
    }
    for (unsigned int i = 0; i < spState->uHints; ++i)
    {
        const HintRow& kRow = spState->akHints[i];
        if (kRow.uPlayer == uPlayer && kRow.iPlanet == iPlanet && kRow.uName == uName)
        {
            EawLog("galactic ai: the hint %s is given twice, the first stays", pcName);
            return;
        }
    }
    const HintRow kRow = {uPlayer, iPlanet, uName, dValue};
    spState->akHints[spState->uHints++] = kRow;
}

void AddHintSet(unsigned int uPlayer, const char* pcSet)
{
    bool bFound = false;
    const auto fnFile = [&](const char* pcKey) {
        const FocDatabase::Node uRoot = FocDatabase::FileRoot(pcKey);
        const FocDatabase::Node uSet = uRoot != FocDatabase::kNone ? FocDatabase::NodeChild(uRoot, pcSet) : uRoot;
        if (bFound || uSet == FocDatabase::kNone)
        {
            return;
        }
        bFound = true;
        for (FocDatabase::Node n = FocDatabase::FirstChild(uSet); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
        {
            AddHint(uPlayer, kAnyPlanet, FocDatabase::NodeTag(n), FocDatabase::NodeText(n));
        }
    };
    FocVfs::ForEach(
        "DATA\\XML\\AI\\HINTSETS\\", ".XML",
        [](const char* pcKey, size_t, void* pUser) { (*(decltype(fnFile)*)pUser)(pcKey); }, (void*)&fnFile);
    if (!bFound)
    {
        EawLog("galactic ai: the hint set %s is unknown", pcSet);
    }
}

bool KnownHint(const char* pcName)
{
    const FocDatabase::Node uNames = FocDatabase::FileRoot("DATA\\XML\\ENUM\\PERCEPTIONTOKENTYPE.XML");
    if (uNames != FocDatabase::kNone && FocDatabase::NodeChild(uNames, pcName) != FocDatabase::kNone)
    {
        return true;
    }
    for (unsigned int i = 0; i < spState->uNames; ++i)
    {
        if (SameName(spState->aacNames[i], pcName))
        {
            return true;
        }
    }
    return false;
}

void ReadMarkup(unsigned int uPlayer, const pugi::xml_node& kPlanets)
{
    const char* pcSet = "";
    for (const pugi::xml_attribute& kAttribute : kPlanets.attributes())
    {
        pcSet = SameName(kAttribute.name(), "HintSet") ? kAttribute.value() : pcSet;
    }
    if (!pcSet[0])
    {
        EawLog("galactic ai: the galactic markup of %s names no hint set", GalacticSim::PlayerName((int)uPlayer));
        return;
    }
    AddHintSet(uPlayer, pcSet);
    bool abKnown[FocCampaign::kMaxPlanets] = {};
    for (const pugi::xml_node& kPlanet : kPlanets.children())
    {
        unsigned int uPlanet = 0;
        while (uPlanet < GalacticSim::Planets() && !SameName(GalacticSim::PlanetName(uPlanet), kPlanet.name()))
        {
            ++uPlanet;
        }
        if (kPlanet.type() != pugi::node_element || uPlanet == GalacticSim::Planets() || abKnown[uPlanet])
        {
            continue;
        }
        abKnown[uPlanet] = true;
        for (const pugi::xml_node& kHint : kPlanet.children())
        {
            if (kHint.type() == pugi::node_element && KnownHint(kHint.name()))
            {
                AddHint(uPlayer, (int)uPlanet, kHint.name(), kHint.child_value());
            }
            else if (kHint.type() == pugi::node_element)
            {
                EawLog("galactic ai: the markup hint %s is unknown", kHint.name());
            }
        }
    }
}

void LoadMarkup(unsigned int uPlayer, const char* pcName)
{
    char acKey[260];
    size_t uSize = 0;
    sprintf_s(acKey, "DATA\\XML\\AI\\GALACTICMARKUP\\%s.XML", pcName);
    char* const pcData = (char*)FocVfs::Read(acKey, &uSize);
    if (!pcData)
    {
        EawLog("galactic ai: the galactic markup %s is missing", acKey);
        return;
    }
    pugi::xml_document kDoc;
    const FocXml::Result eResult = FocXml::Parse(acKey, pcData, uSize, kDoc);
    FocVfs::Free(pcData);
    for (const pugi::xml_node& kNode : kDoc.document_element().children())
    {
        if (eResult != FocXml::Refused && SameName(kNode.name(), "Planets"))
        {
            ReadMarkup(uPlayer, kNode);
            return;
        }
    }
    EawLog("galactic ai: the galactic markup %s has no planets", acKey);
}

void ReadHints(const FocCampaign::Start& kStart)
{
    bool abKnown[FocCampaign::kMaxPlayers] = {};
    for (unsigned int i = 0; i < FocDatabase::CountValues(kStart.uCampaign, "Markup_Filename"); ++i)
    {
        char acFaction[kNameSize];
        char acName[kNameSize] = "";
        const char* const pcRest = FocNumbers::NextToken(FocDatabase::Value(kStart.uCampaign, "Markup_Filename", i),
                                                         " ,", acFaction, sizeof(acFaction));
        FocNumbers::NextToken(pcRest, " ,", acName, sizeof(acName));
        for (unsigned int p = 0; p < kStart.uPlayers && acName[0]; ++p)
        {
            if (!abKnown[p] && SameName(FocDatabase::Name(kStart.akPlayers[p].uFaction), acFaction))
            {
                abKnown[p] = true;
                LoadMarkup(p, acName);
            }
        }
    }
}

double Constant(const char* pcTag, double dDefault)
{
    const float fValue = FocDatabase::GetFloat(FocDatabase::TheConstants(), pcTag, (float)dDefault);
    if (fValue > 0.0f && JsMath::Finite(fValue))
    {
        return fValue;
    }
    EawLog("galactic ai: the constant %s is not a positive number, using %g", pcTag, dDefault);
    return dDefault;
}

float Distance(const float* pfA, const float* pfB)
{
    const float fX = Fround((double)pfA[0] - pfB[0]);
    const float fY = Fround((double)pfA[1] - pfB[1]);
    const float fZ = Fround((double)pfA[2] - pfB[2]);
    const float fFlat = Fround((double)Fround((double)fX * fX) + Fround((double)fY * fY));
    return Fround(sqrt((double)Fround((double)fFlat + Fround((double)fZ * fZ))));
}

void BuildNeighbours(const FocCampaign::Start& kStart)
{
    spState->bNeighbours = true;
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        spState->auNear[i] = spState->uNeighbours;
        for (unsigned int j = 0; j < GalacticSim::Planets(); ++j)
        {
            if (!Campaign(i) || !Campaign(j))
            {
                continue;
            }
            bool bRoute = false;
            for (unsigned int r = 0; r < kStart.uRoutes && !bRoute; ++r)
            {
                const FocCampaign::Route& kRoute = kStart.akRoutes[r];
                bRoute = (kRoute.uA == i && kRoute.uB == j) || (kRoute.uA == j && kRoute.uB == i);
            }
            const float fDistance = Distance(kStart.akPlanets[i].afPos, kStart.akPlanets[j].afPos);
            if (!bRoute && !(fDistance <= spState->dRange))
            {
                continue;
            }
            if (spState->uNeighbours == kMaxNeighbours)
            {
                spState->bNeighbours = false;
                continue;
            }
            const Neighbour kNear = {j, fDistance, bRoute};
            spState->akNeighbours[spState->uNeighbours++] = kNear;
        }
    }
    spState->auNear[GalacticSim::Planets()] = spState->uNeighbours;
    if (!spState->bNeighbours)
    {
        EawLog("galactic ai: more than %u neighbour pairs, tokens that read neighbours fail", kMaxNeighbours);
    }
}

void ReadPlanets(const FocCampaign::Start& kStart)
{
    for (unsigned int r = 0; r < kStart.uRoutes; ++r)
    {
        ++spState->auRoutes[kStart.akRoutes[r].uA];
        ++spState->auRoutes[kStart.akRoutes[r].uB];
    }
    ForEachPlanet([&](unsigned int uPlanet, const GalacticSim::SimPlanet& kPlanet) {
        ++spState->uPlanets;
        spState->uMostRoutes = std::max(spState->uMostRoutes, spState->auRoutes[uPlanet]);
        spState->dLargestIncome = std::max(spState->dLargestIncome,
                                           (double)FocDatabase::GetFloat(kPlanet.uType, "Planet_Credit_Value", 0.0f));
    });
}

void ReadAdvances()
{
    for (unsigned int i = 0; i < FocDatabase::Count(FocDatabase::GameObjects); ++i)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        const Advance kAdvance = {uType, FocDatabase::GetInt(uType, "Build_Advances_Tech_Level", 0)};
        if (kAdvance.iLevel <= 0)
        {
            continue;
        }
        if (spState->uAdvances == kMaxAdvances)
        {
            EawLog("galactic ai: more than %u types advance a tech level, the rest is ignored", kMaxAdvances);
            return;
        }
        spState->akAdvances[spState->uAdvances++] = kAdvance;
    }
}
}

bool GalacticAiPerception::Begin(const FocCampaign::Start& kStart)
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    const unsigned int uUpkeep = FocDatabase::ObjectCount() * sizeof(Upkeep);
    spUpkeep = spState ? (Upkeep*)EawAlloc(uUpkeep) : 0;
    if (!spUpkeep || !GalacticAiForces::Begin(kStart))
    {
        return false;
    }
    memset(spState, 0, sizeof(State));
    memset(spUpkeep, 0, uUpkeep);
    spState->bFog = FocDatabase::GetBool(FocDatabase::TheConstants(), "AIUsesFogOfWarGalactic", false);
    if (spState->bFog)
    {
        EawLog("galactic ai: AIUsesFogOfWarGalactic is on, the AI still reads every planet as visible");
    }
    spState->dMaxStation = Constant("MaximumStarbaseLevel", 1.0);
    spState->dMaxGround = Constant("MaximumGroundbaseLevel", 1.0);
    spState->dMaxSlots = Constant("MaximumSpecialStructures", 1.0);
    spState->dRange = FocCampaign::MoveRange();
    ReadPlanets(kStart);
    BuildNeighbours(kStart);
    ReadAdvances();
    ReadHints(kStart);
    return true;
}

void GalacticAiPerception::End()
{
    GalacticAiForces::End();
    EawFree(spUpkeep);
    EawFree(spState);
    spUpkeep = 0;
    spState = 0;
}

void GalacticAiPerception::SetSources(const Sources* pSources)
{
    spSources = pSources;
}

unsigned int GalacticAiPerception::Work()
{
    return suWork;
}

unsigned int GalacticAiPerception::Neighbours(unsigned int uPlanet, const Neighbour** ppOut)
{
    *ppOut = spState->akNeighbours + spState->auNear[uPlanet];
    return spState->auNear[uPlanet + 1] - spState->auNear[uPlanet];
}

void GalacticAiPerception::Mark(int iPlayer, unsigned int uTarget, double dValue)
{
    spState->aadMarkup[iPlayer][uTarget] += dValue;
}

double GalacticAiPerception::Markup(int iPlayer, unsigned int uTarget)
{
    return spState->aadMarkup[iPlayer][uTarget];
}

void GalacticAiPerception::ConflictEnded(unsigned int uPlanet, bool bGround)
{
    if (spState && uPlanet < GalacticSim::Planets())
    {
        spState->aabFought[bGround][uPlanet] = true;
        spState->aauFought[bGround][uPlanet] = GalacticClock::SyncFrame();
    }
}

unsigned int GalacticAiPerception::Find(const char* pcToken)
{
    const struct
    {
        const char* pcRoot;
        unsigned int uScope;
        unsigned int uFlag;
    } kakRoots[] = {{"GAME.ENEMYFORCE.", kGameEnemy, 0},
                    {"GAME.FRIENDLYFORCE.", kGameFriend, 0},
                    {"GAME.", kGame, 0},
                    {"VARIABLE_SELF.", kSelf, 0},
                    {"VARIABLE_HUMAN.", kOfHuman, kHuman},
                    {"VARIABLE_TARGET.FRIENDLYFORCE.", kFriendlyForce, 0},
                    {"VARIABLE_TARGET.ENEMYFORCE.", kEnemyForce, kHostile},
                    {"VARIABLE_TARGET.", kTarget, 0}};
    for (const auto& kRoot : kakRoots)
    {
        const size_t uRoot = strlen(kRoot.pcRoot);
        if (strncmp(pcToken, kRoot.pcRoot, uRoot) != 0)
        {
            continue;
        }
        const char* const pcName = pcToken + uRoot;
        const size_t uHints = strlen(kakTokens[kHint].pcName);
        if (kRoot.uScope == kTarget && strncmp(pcName, kakTokens[kHint].pcName, uHints) == 0)
        {
            const unsigned int uName = HintName(pcName + uHints);
            return uName != kNotReady ? kHint | (uName << kArgumentShift) : kNotReady;
        }
        for (unsigned int i = 0; i < kHint; ++i)
        {
            if ((kakTokens[i].uScope & kRoot.uScope) && strcmp(kakTokens[i].pcName, pcName) == 0)
            {
                return i | kRoot.uFlag;
            }
        }
    }
    return kNotReady;
}

bool GalacticAiPerception::Read(unsigned int uToken, unsigned int uParams, const Params& kParams, int iPlayer,
                                int iTarget, double* pdOut)
{
    const Token eToken = (Token)(uToken & kRowMask);
    const TokenRow& kRow = kakTokens[eToken];
    const bool bTarget = (kRow.uScope & kOfPlanet) != 0;
    const Query kQuery = {uToken,  uParams, kParams, iPlayer, (uToken & kHuman) ? HumanPlayer() : iPlayer,
                          bTarget ? iTarget : -1};
    if (kQuery.iOwner < 0 || (bTarget && (iTarget < 0 || !Campaign((unsigned int)iTarget))))
    {
        return false;
    }
    const unsigned int uFrame = GalacticClock::SyncFrame();
    Held* const pHeld = kRow.uHold && uFrame ? HeldRow(kQuery) : 0;
    if (pHeld && pHeld->uStamp && pHeld->uStamp + kRow.uHold * GalacticClock::kLogicFps >= uFrame)
    {
        return Give(pHeld->dValue, pdOut);
    }
    const unsigned int uWalks = eToken == kMaxedGroundbases || eToken == kNumGroundbase ? GalacticSim::Planets() : 1;
    suWork += 1 + uWalks * ((GalacticSim::Objects() + GalacticSim::Planets()) / 8 + 1) +
              (eToken == kThreatened ? spState->uNeighbours / 8 : 0);
    const bool bRead = (kRow.uScope & (kGame | kGameEnemy | kGameFriend)) ? ReadGame(kQuery, eToken, pdOut)
                       : bTarget ? ReadTarget(kQuery, eToken, pdOut)
                                 : ReadPlayer(kQuery, eToken, pdOut);
    if (bRead && pHeld)
    {
        const Held kHeld = {uToken, uParams, iPlayer, kQuery.iPlanet, uFrame, *pdOut};
        *pHeld = kHeld;
    }
    return bRead;
}
