#include "EawFL/GalacticConflicts.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAiBuild.h"
#include "EawFL/GalacticAiMoves.h"
#include "EawFL/GalacticAiPerception.h"
#include "EawFL/GalacticAiSelect.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/GalacticVictory.h"
#include "EawFL/InvasionBlockStatus.h"

namespace
{
using GalacticAutoResolve::Battle;
using GalacticConflicts::BattleRecord;
using GalacticConflicts::Conflict;
using GalacticConflicts::kMaxConflicts;
using GalacticConflicts::kMaxSettled;

const char* const kapcLayers[] = {"space", "land"};
using GalacticTypes::kDefaultCorruption;
const char* const kapcAdmissions[] = {"arrival", "production", "liftoff", "landing", "raid", "readmit", "plan"};

struct Settled
{
    unsigned int uPlanet;
    int iLow;
    int iHigh;
};

const unsigned int kMaxClasses = 32;
const unsigned int kClassLength = 64;

struct ClassSet
{
    char aacName[kMaxClasses][kClassLength];
    unsigned int uCount;
    unsigned int uRefused;
};

struct State
{
    Conflict akConflicts[kMaxConflicts];
    bool bQuiet;
    bool bFighting;
    unsigned int uConflicts;
    unsigned int uNextSerial;
    unsigned int uPeak;
    unsigned int uRefused;
    Settled akSettled[kMaxSettled];
    unsigned int uSettled;
    unsigned int uSettledPeak;
    unsigned int uSettledRefused;
    int aaiAttackers[FocCampaign::kMaxPlanets][kMaxConflicts];
    unsigned int auAttackers[FocCampaign::kMaxPlanets];
    unsigned int uAttackersPeak;
    unsigned int uAttackersRefused;
    unsigned int auOrbit[GalacticFleets::kMaxFleets];
    unsigned int auScan[GalacticFleets::kMaxFleets];
    BattleRecord akRecords[GalacticConflicts::kMaxBattleRecords];
    unsigned int uRecordHead;
    unsigned int uRecords;
    unsigned int uBattles;
    unsigned int uDropped;
    bool bChanged;
    BattleRecord* pApplying;
    Battle kGather;
    float afBounty[FocCampaign::kMaxPlayers];
    ClassSet akClasses[2];
    unsigned int uRetreatFleets;
    unsigned int auInvaders[GalacticSim::kMaxObjects];
    unsigned int uInvaders;
    GalacticConflicts::Summary akSummaries[kMaxConflicts];
    unsigned int uSummaries;
    unsigned int uSummaryPeak;
    unsigned int uSummaryRefused;
};

State* spState;

unsigned int Live()
{
    unsigned int uLive = 0;
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        uLive += spState->akConflicts[i].bLive ? 1u : 0u;
    }
    return uLive;
}

void Compact()
{
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        if (spState->akConflicts[i].bLive)
        {
            spState->akConflicts[uKept++] = spState->akConflicts[i];
        }
    }
    spState->uConflicts = uKept;
}

void Pair(int iA, int iB, int& iLow, int& iHigh)
{
    iLow = iA < iB ? iA : iB;
    iHigh = iA < iB ? iB : iA;
}

bool IsSettled(unsigned int uPlanet, int iA, int iB)
{
    int iLow;
    int iHigh;
    Pair(iA, iB, iLow, iHigh);
    for (unsigned int i = 0; i < spState->uSettled; ++i)
    {
        const Settled& kSettled = spState->akSettled[i];
        if (kSettled.uPlanet == uPlanet && kSettled.iLow == iLow && kSettled.iHigh == iHigh)
        {
            return true;
        }
    }
    return false;
}

bool Watched(int iA, int iB)
{
    return GalacticSim::Local() >= 0 && (GalacticSim::Local() == iA || GalacticSim::Local() == iB);
}

template <typename... Args>
void Detail(const char* pcFormat, Args... kArgs)
{
    if (!spState->bQuiet)
    {
        EawLog(pcFormat, kArgs...);
    }
}

void Settle(unsigned int uPlanet, int iA, int iB)
{
    if (IsSettled(uPlanet, iA, iB))
    {
        return;
    }
    if (spState->uSettled >= kMaxSettled)
    {
        ++spState->uSettledRefused;
        EawLog("galactic conflict settled pair refused %s %s %s: the table is full (%u)",
               GalacticSim::PlanetName(uPlanet), GalacticSim::PlayerName(iA), GalacticSim::PlayerName(iB),
               kMaxSettled);
        return;
    }
    Settled& kSettled = spState->akSettled[spState->uSettled++];
    kSettled.uPlanet = uPlanet;
    Pair(iA, iB, kSettled.iLow, kSettled.iHigh);
    if (spState->uSettled > spState->uSettledPeak)
    {
        spState->uSettledPeak = spState->uSettled;
    }
}

void ClearSettled(unsigned int uPlanet, int iOwner)
{
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < spState->uSettled; ++i)
    {
        const Settled& kSettled = spState->akSettled[i];
        if (kSettled.uPlanet == uPlanet && (iOwner < 0 || kSettled.iLow == iOwner || kSettled.iHigh == iOwner))
        {
            if (Watched(kSettled.iLow, kSettled.iHigh))
            {
                EawLog("galactic conflict unsettle %s %s %s", GalacticSim::PlanetName(uPlanet),
                       GalacticSim::PlayerName(kSettled.iLow), GalacticSim::PlayerName(kSettled.iHigh));
            }
            continue;
        }
        spState->akSettled[uKept++] = kSettled;
    }
    spState->uSettled = uKept;
}

void PushAttacker(unsigned int uPlanet, int iOwner)
{
    unsigned int& uCount = spState->auAttackers[uPlanet];
    if (uCount >= kMaxConflicts)
    {
        ++spState->uAttackersRefused;
        EawLog("galactic conflict attacker refused %s %s: the attackers list is full (%u)",
               GalacticSim::PlanetName(uPlanet), GalacticSim::PlayerName(iOwner), kMaxConflicts);
        return;
    }
    spState->aaiAttackers[uPlanet][uCount++] = iOwner;
    if (uCount > spState->uAttackersPeak)
    {
        spState->uAttackersPeak = uCount;
    }
}

void RemoveAttacker(unsigned int uPlanet, unsigned int uAt)
{
    unsigned int& uCount = spState->auAttackers[uPlanet];
    int* const piList = spState->aaiAttackers[uPlanet];
    for (unsigned int i = uAt; i + 1 < uCount; ++i)
    {
        piList[i] = piList[i + 1];
    }
    --uCount;
}

void RemoveFirst(unsigned int uPlanet, int iOwner)
{
    for (unsigned int i = 0; i < spState->auAttackers[uPlanet]; ++i)
    {
        if (spState->aaiAttackers[uPlanet][i] == iOwner)
        {
            RemoveAttacker(uPlanet, i);
            return;
        }
    }
}

FocDatabase::Object FactionOf(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players() ? GalacticSim::Player((unsigned int)iPlayer).uFaction
                                                                           : FocDatabase::kNone;
}

bool Allied(int iA, int iB)
{
    return iA >= 0 && iB >= 0 && (iA == iB || GalacticTypes::Allied(FactionOf(iA), FactionOf(iB)));
}

bool GroundCapable(FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone || FocDatabase::GetBool(uType, "Stays_In_Transport", false))
    {
        return false;
    }
    bool bMembers = false;
    bool bCapable = false;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        const FocDatabase::Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        bMembers = bMembers || uMember != FocDatabase::kNone;
        bCapable = uMember != FocDatabase::kNone && GalacticAutoResolve::StrategicPower(uMember) > 0.0f &&
                   !FocDatabase::GetBool(uMember, "Stays_In_Transport", false);
        return !bCapable;
    });
    return bMembers ? bCapable : GalacticAutoResolve::StrategicPower(uType) > 0.0f;
}

bool Landed(const GalacticSim::SimObject& kObject, unsigned int uPlanet)
{
    return kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceGarrison &&
           kObject.uFleet == GalacticFleets::kNoFleet;
}

int LandDefender(unsigned int uPlanet, int iAttacker)
{
    const int iBase = GalacticSim::Planet(uPlanet).iBaseOwner;
    if (GalacticProduction::GroundBaseLevel(uPlanet, -1) > 0)
    {
        return iBase < 0 || Allied(iAttacker, iBase) ? -1 : iBase;
    }
    const int iFirst = GalacticFleets::FirstLanded(uPlanet, GroundCapable);
    const int iOwner = iFirst >= 0 ? GalacticSim::ObjectAt((unsigned int)iFirst).iOwner : -1;
    return Allied(iAttacker, iOwner) ? -1 : iOwner;
}

bool InvaderFightsOnLand(const Conflict& kConflict)
{
    for (unsigned int k = 0; k < spState->uInvaders; ++k)
    {
        if (GroundCapable(GalacticSim::ObjectAt(spState->auInvaders[k]).uCarries))
        {
            return true;
        }
    }
    const unsigned int uFleets =
        GalacticFleets::OrbitOrder(kConflict.uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        const unsigned int uFleet = spState->auOrbit[f];
        if (GalacticFleets::At(uFleet).iOwner != kConflict.iAttacker)
        {
            continue;
        }
        for (unsigned int u = GalacticFleets::First(uFleet); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
        {
            if (GalacticSim::ObjectAt(u).bAlive && GroundCapable(GalacticSim::ObjectAt(u).uCarries))
            {
                return true;
            }
        }
    }
    return false;
}

bool OnlyNonCombatHeroes(FocDatabase::Object uType)
{
    const GalacticAutoResolve::Mask uHero = GalacticAutoResolve::CategoryMask("NonCombatHero");
    bool bMembers = false;
    bool bOnly = true;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        const FocDatabase::Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        bMembers = bMembers || uMember != FocDatabase::kNone;
        bOnly = uMember == FocDatabase::kNone ||
                (GalacticAutoResolve::CategoryMask(GalacticTypes::Text(uMember, "CategoryMask")) & uHero) != 0;
        return bOnly;
    });
    return bMembers && bOnly;
}

Conflict* Add(unsigned int uPlanet, unsigned int uLayer, unsigned int uAdmission, int iAttacker, unsigned int uFleet)
{
    if (spState->uConflicts >= kMaxConflicts)
    {
        ++spState->uRefused;
        EawLog("galactic conflict refused %s: the queue is full (%u)", GalacticSim::PlanetName(uPlanet), kMaxConflicts);
        return 0;
    }
    Conflict& kConflict = spState->akConflicts[spState->uConflicts++];
    memset(&kConflict, 0, sizeof(kConflict));
    kConflict.uSerial = spState->uNextSerial++;
    kConflict.uPlanet = uPlanet;
    kConflict.uLayer = uLayer;
    kConflict.uAdmission = uAdmission;
    kConflict.uFrame = GalacticClock::ModeFrame();
    kConflict.iAttacker = iAttacker;
    kConflict.iDefender = uLayer == GalacticConflicts::kLand ? LandDefender(uPlanet, iAttacker)
                                                             : GalacticConflicts::DefenderOf(uPlanet, iAttacker);
    kConflict.iDefendingPlayer = GalacticConflicts::DefendingPlayer(uPlanet);
    kConflict.uFleet = uFleet;
    kConflict.uFleetSerial =
        uFleet < GalacticFleets::Count() ? GalacticFleets::At(uFleet).uSerial : GalacticConflicts::kNone;
    kConflict.bAnnounced = false;
    kConflict.bLive = true;
    const unsigned int uLive = Live();
    if (uLive > spState->uPeak)
    {
        spState->uPeak = uLive;
    }
    spState->bChanged = true;
    if (uLayer == GalacticConflicts::kSpace)
    {
        GalacticAiMoves::Engaged(uPlanet);
    }
    return &kConflict;
}

bool AttackerPresent(unsigned int uPlanet, int iAttacker)
{
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        if (GalacticFleets::At(spState->auOrbit[f]).iOwner == iAttacker &&
            GalacticFleets::FightsInSpace(spState->auOrbit[f]) && !GalacticFleets::Raiding(spState->auOrbit[f]))
        {
            return true;
        }
    }
    return false;
}

bool OtherSpaceQueued(unsigned int uPlanet)
{
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        const Conflict& kConflict = spState->akConflicts[i];
        if (kConflict.bLive && kConflict.uLayer == GalacticConflicts::kSpace && kConflict.uPlanet == uPlanet)
        {
            return true;
        }
    }
    return false;
}

bool RaidWaits(unsigned int uFleet)
{
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        const Conflict& kConflict = spState->akConflicts[i];
        if (kConflict.bLive && kConflict.uAdmission == GalacticConflicts::kRaid && kConflict.uFleet == uFleet)
        {
            return true;
        }
    }
    return false;
}

bool TryReadmit(unsigned int uPlanet, unsigned int uFleets, int iPreferred, bool bPreferred)
{
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        const unsigned int uFleet = spState->auScan[f];
        const int iOwner = GalacticFleets::At(uFleet).iOwner;
        if ((iOwner == iPreferred) != bPreferred || GalacticFleets::SkipsSpaceCombat(uFleet) ||
            GalacticFleets::Raiding(uFleet) || !GalacticFleets::PotentialConflict(uFleet, uPlanet))
        {
            continue;
        }
        const int iDefender = GalacticConflicts::DefenderOf(uPlanet, iOwner);
        if (iDefender < 0 || IsSettled(uPlanet, iOwner, iDefender))
        {
            continue;
        }
        const Conflict* pConflict = Add(uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kReadmit, iOwner, uFleet);
        if (pConflict && Watched(iOwner, iDefender))
        {
            EawLog("galactic conflict readmit %u %s attacker %s defender %s", pConflict->uSerial,
                   GalacticSim::PlanetName(uPlanet), GalacticSim::PlayerName(iOwner),
                   GalacticSim::PlayerName(iDefender));
        }
        return true;
    }
    return false;
}

void Rescan(unsigned int uPlanet)
{
    if (OtherSpaceQueued(uPlanet))
    {
        return;
    }
    int iPreferred = -1;
    const bool bPreferred = spState->auAttackers[uPlanet] > 0;
    if (bPreferred)
    {
        iPreferred = spState->aaiAttackers[uPlanet][0];
        RemoveAttacker(uPlanet, 0);
    }
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auScan, GalacticFleets::kMaxFleets);
    if ((bPreferred && TryReadmit(uPlanet, uFleets, iPreferred, true)) ||
        TryReadmit(uPlanet, uFleets, iPreferred, false))
    {
        return;
    }
    spState->auAttackers[uPlanet] = 0;
    ClearSettled(uPlanet, -1);
}

void Drop(Conflict& kConflict, const char* pcReason)
{
    kConflict.bLive = false;
    if (Watched(kConflict.iAttacker, kConflict.iDefender))
    {
        EawLog("galactic conflict drop %u: %s", kConflict.uSerial, pcReason);
    }
}

int Tech(int iOwner)
{
    return iOwner >= 0 && (unsigned int)iOwner < GalacticSim::Players() ? GalacticSim::Player((unsigned int)iOwner).iTech
                                                                         : 0;
}

unsigned int SideOf(const Battle& kBattle, int iOwner)
{
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
    {
        if (iOwner >= 0 && kBattle.aiOwner[s] == iOwner)
        {
            return s;
        }
    }
    return GalacticAutoResolve::kNoSide;
}

void AddFleet(Battle& kBattle, unsigned int uSide, unsigned int uFleet)
{
    const int iOwner = kBattle.aiOwner[uSide];
    for (unsigned int u = GalacticFleets::First(uFleet); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        const bool bTransport = kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType;
        if (!kObject.bAlive)
        {
            continue;
        }
        if (kBattle.bSpace)
        {
            if (FocDatabase::GetBool(kObject.uType, "Can_Participate_In_Space_Battle", true))
            {
                GalacticAutoResolve::AutoCombatant(kBattle, uSide, u, bTransport ? kObject.uCarries : kObject.uType,
                                                   kObject.uType, iOwner, false, bTransport, true, Tech(iOwner));
            }
        }
        else if (bTransport && !FocDatabase::GetBool(kObject.uType, "Stays_In_Transport", false) &&
                 GroundCapable(kObject.uCarries))
        {
            GalacticAutoResolve::AutoCombatant(kBattle, uSide, u, kObject.uCarries, kObject.uType, iOwner, false, false,
                                               false, Tech(iOwner));
        }
    }
}

void AddOrbit(Battle& kBattle, unsigned int uSide, unsigned int uFleets)
{
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        if (GalacticFleets::At(spState->auOrbit[f]).iOwner == kBattle.aiOwner[uSide])
        {
            AddFleet(kBattle, uSide, spState->auOrbit[f]);
        }
    }
}

void AddSurface(Battle& kBattle, unsigned int uKind)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        const unsigned int uSide = SideOf(kBattle, kObject.iOwner);
        if (kObject.bAlive && kObject.uPlanet == kBattle.uPlanet && kObject.uKind == uKind &&
            kObject.uFleet == GalacticFleets::kNoFleet && uSide != GalacticAutoResolve::kNoSide &&
            (uKind != FocCampaign::kForceGarrison || GroundCapable(kObject.uType)))
        {
            GalacticAutoResolve::AutoCombatant(kBattle, uSide, i, kObject.uType, kObject.uType, kObject.iOwner, false,
                                               false, false, Tech(kObject.iOwner));
        }
    }
}

void FillSides(Battle& kBattle, const Conflict& kConflict)
{
    memset(&kBattle, 0, sizeof(kBattle));
    kBattle.aiOwner[0] = kConflict.iAttacker;
    kBattle.aiOwner[1] = kConflict.iDefender;
    kBattle.uFirstSide = GalacticAutoResolve::kNoSide;
    kBattle.uRows = GalacticAutoResolve::Contrasts();
    kBattle.bSpace = kConflict.uLayer == GalacticConflicts::kSpace;
    kBattle.uPlanet = kConflict.uPlanet;
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(kConflict.uPlanet);
    const unsigned int uFleets =
        GalacticFleets::OrbitOrder(kConflict.uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    if (kBattle.bSpace)
    {
        AddOrbit(kBattle, 1, uFleets);
        AddOrbit(kBattle, 0, uFleets);
        const int iStation = kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
        unsigned int uSide = SideOf(kBattle, iStation);
        if (uSide == GalacticAutoResolve::kNoSide)
        {
            uSide = 1;
        }
        if (kPlanet.iStationLevel > 0 && kPlanet.uStation != FocDatabase::kNone)
        {
            GalacticAutoResolve::AutoCombatant(kBattle, uSide, GalacticAutoResolve::kNoObject, kPlanet.uStation,
                                               kPlanet.uStation, iStation, true, false, true, Tech(iStation));
        }
    }
    else
    {
        const int iBase = kPlanet.iBaseOwner;
        const unsigned int uSide = SideOf(kBattle, iBase);
        if (uSide != GalacticAutoResolve::kNoSide && GalacticProduction::GroundBaseLevel(kConflict.uPlanet, -1) > 0 &&
            GalacticAutoResolve::AutoCombatant(kBattle, uSide, GalacticAutoResolve::kNoObject, kPlanet.uType,
                                               kPlanet.uType, iBase, false, false, false, -1))
        {
            GalacticAutoResolve::Combatant& kBase = kBattle.akAll[kBattle.uCount - 1];
            kBase.bBase = true;
            kBase.uParts = 0;
            kBase.fPower = 0.0f;
        }
        AddSurface(kBattle, FocCampaign::kForceGarrison);
        AddSurface(kBattle, FocCampaign::kForceGroundStructure);
        const unsigned int uRaider = SideOf(kBattle, kConflict.iAttacker);
        for (unsigned int k = 0; kConflict.uAdmission == GalacticConflicts::kRaid && uRaider != GalacticAutoResolve::kNoSide &&
                                 k < spState->uInvaders;
             ++k)
        {
            const unsigned int u = spState->auInvaders[k];
            GalacticAutoResolve::AutoCombatant(kBattle, uRaider, u, GalacticSim::ObjectAt(u).uCarries,
                                               GalacticSim::ObjectAt(u).uType, kConflict.iAttacker, false, false, false,
                                               Tech(kConflict.iAttacker));
        }
        for (unsigned int f = 0; kConflict.uAdmission != GalacticConflicts::kRaid && f < uFleets; ++f)
        {
            const unsigned int uOwnerSide = SideOf(kBattle, GalacticFleets::At(spState->auOrbit[f]).iOwner);
            if (uOwnerSide != GalacticAutoResolve::kNoSide)
            {
                AddFleet(kBattle, uOwnerSide, spState->auOrbit[f]);
            }
        }
    }
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
    {
        GalacticAutoResolve::Buckets(kBattle, s, kBattle.aadInitial[s]);
    }
}

BattleRecord& NextRecord()
{
    ++spState->uBattles;
    if (spState->uRecords < GalacticConflicts::kMaxBattleRecords)
    {
        return spState->akRecords[(spState->uRecordHead + spState->uRecords++) % GalacticConflicts::kMaxBattleRecords];
    }
    ++spState->uDropped;
    BattleRecord& kRecord = spState->akRecords[spState->uRecordHead];
    Detail("galactic battle record %u makes room for %u: the last %u are kept", kRecord.uSerial, spState->uBattles - 1,
           GalacticConflicts::kMaxBattleRecords);
    spState->uRecordHead = (spState->uRecordHead + 1) % GalacticConflicts::kMaxBattleRecords;
    return kRecord;
}

unsigned int CountSide(const Battle& kBattle, unsigned int uSide)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        uCount += kBattle.akAll[i].uSide == uSide ? 1u : 0u;
    }
    return uCount;
}

int StationLevel(FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone)
    {
        return 0;
    }
    const float fLevel = FocDatabase::GetFloat(uType, "Base_Level", 0.0f);
    return fLevel >= 0.0f && fLevel <= 5.0f ? (int)fLevel : (fLevel > 5.0f ? 5 : 0);
}

bool AtPlanet(const GalacticSim::SimObject& kObject, unsigned int uPlanet)
{
    if (kObject.uFleet == GalacticFleets::kNoFleet)
    {
        return kObject.uPlanet == uPlanet;
    }
    if (kObject.uFleet >= GalacticFleets::Count())
    {
        return false;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(kObject.uFleet);
    return kFleet.bAlive && !kFleet.bOnLeg && kFleet.uPlanet == uPlanet;
}

void Note(unsigned int uObject, int iKiller, unsigned int uPlanet, bool bRefused)
{
    BattleRecord* const pRecord = spState->pApplying;
    if (!pRecord)
    {
        return;
    }
    if (pRecord->uDeaths >= GalacticConflicts::kMaxDeaths)
    {
        ++pRecord->uDeathsRefused;
        EawLog("galactic battle %u death of object %u not recorded: the death list is full (%u)", pRecord->uSerial,
               uObject, GalacticConflicts::kMaxDeaths);
        return;
    }
    GalacticConflicts::Death& kDeath = pRecord->akDeaths[pRecord->uDeaths++];
    const bool bKnown = uObject < GalacticSim::Objects();
    kDeath.uObject = uObject;
    kDeath.uType = bKnown ? GalacticSim::ObjectAt(uObject).uType : FocDatabase::kNone;
    kDeath.iOwner = bKnown ? GalacticSim::ObjectAt(uObject).iOwner : -1;
    kDeath.iKiller = iKiller;
    kDeath.uPlanet = uPlanet;
    kDeath.bRefused = bRefused;
}

bool Benefits(FocDatabase::Object uFaction)
{
    return uFaction != FocDatabase::kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
}

bool OwnsNalHutta(int iPlayer)
{
    for (unsigned int i = 0; i < GalacticSim::Planets(); ++i)
    {
        const char* const pcName = GalacticSim::PlanetName(i);
        if (GalacticSim::Planet(i).iOwner == iPlayer &&
            (GalacticTypes::SameName(pcName, "NalHutta") || GalacticTypes::SameName(pcName, "NalHutta_Story")))
        {
            return true;
        }
    }
    return false;
}

float BountyValue(FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone)
    {
        return 0.0f;
    }
    float fValue = FocDatabase::GetFloat(uType, "Override_Bounty_SP", -1.0f);
    if (fValue >= 0.0f)
    {
        return fValue;
    }
    const GalacticAutoResolve::Mask uOwn = GalacticAutoResolve::CategoryMask(GalacticTypes::Text(uType, "CategoryMask"));
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    const unsigned int uRows = FocDatabase::CountValues(uConstants, "Default_Bounty_By_Category_SP");
    for (unsigned int i = 0; i < uRows; ++i)
    {
        char acCategory[128];
        char acValue[64];
        const char* p = FocNumbers::NextToken(FocDatabase::Value(uConstants, "Default_Bounty_By_Category_SP", i), " ,",
                                              acCategory, sizeof(acCategory));
        float fRow = 0.0f;
        if (p && FocNumbers::NextToken(p, " ,", acValue, sizeof(acValue)) && FocNumbers::ParseFloat(acValue, &fRow) &&
            (uOwn & GalacticAutoResolve::CategoryMask(acCategory)) != 0 && fRow > fValue)
        {
            fValue = fRow;
        }
    }
    return fValue > 0.0f ? fValue : 0.0f;
}

void PayOne(unsigned int uObject, FocDatabase::Object uType, int iKiller)
{
    const float fValue = (float)floor((double)BountyValue(uType) + 0.5);
    if (!(fValue > 0.0f))
    {
        return;
    }
    GalacticEconomy::AdjustCredits(iKiller, fValue);
    spState->afBounty[iKiller] += fValue;
    Detail("galactic bounty %s %u %s %.9g credits %.9g collected %.9g", GalacticSim::PlayerName(iKiller), uObject,
           FocDatabase::Name(uType), fValue, GalacticSim::Player((unsigned int)iKiller).fCredits,
           spState->afBounty[iKiller]);
    BattleRecord* const pRecord = spState->pApplying;
    if (!pRecord)
    {
        return;
    }
    if (pRecord->uBounty >= GalacticConflicts::kMaxPayments)
    {
        ++pRecord->uBountyRefused;
        EawLog("galactic battle %u bounty for object %u not recorded: the payment list is full (%u)", pRecord->uSerial,
               uObject, GalacticConflicts::kMaxPayments);
        return;
    }
    GalacticConflicts::Payment& kPayment = pRecord->akBounty[pRecord->uBounty++];
    kPayment.iPlayer = iKiller;
    kPayment.uObject = uObject;
    kPayment.uType = uType;
    kPayment.fValue = fValue;
}

void PayBounty(unsigned int uObject, int iKiller, unsigned int uPlanet)
{
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    const FocDatabase::Object uKiller = FactionOf(iKiller);
    const FocDatabase::Object uVictim = FactionOf(kObject.iOwner);
    if (uKiller == FocDatabase::kNone || iKiller >= (int)FocCampaign::kMaxPlayers || iKiller == kObject.iOwner ||
        GalacticTypes::Allied(uVictim, uKiller))
    {
        return;
    }
    const bool bPaid = Benefits(uKiller) ? GalacticCorruption::Current(uPlanet) == kDefaultCorruption
                                         : Benefits(uVictim) && OwnsNalHutta(iKiller);
    if (!bPaid)
    {
        return;
    }
    const bool bLand = spState->pApplying && spState->pApplying->uLayer == GalacticConflicts::kLand;
    const bool bTransport = kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType;
    const FocDatabase::Object uGroup = bLand && bTransport ? kObject.uCarries : kObject.uType;
    GalacticTypes::ForEachListItem(uGroup, bLand ? "Company_Units" : "Squadron_Units", [&](const char* pcName) {
        PayOne(uObject, FocDatabase::Find(FocDatabase::GameObjects, pcName), iKiller);
        return true;
    });
    PayOne(uObject, kObject.uType, iKiller);
}

void Die(unsigned int uObject, int iKiller, unsigned int uPlanet, bool bPaid)
{
    if (uObject >= GalacticSim::Objects() || uPlanet >= GalacticSim::Planets() ||
        !GalacticSim::ObjectAt(uObject).bAlive || !AtPlanet(GalacticSim::ObjectAt(uObject), uPlanet))
    {
        EawLog("galactic kill refused %u at %s: %s", uObject, GalacticSim::PlanetName(uPlanet),
               uObject >= GalacticSim::Objects()          ? "no such object"
               : !GalacticSim::ObjectAt(uObject).bAlive ? "not alive"
                                                          : "not at the battle planet");
        Note(uObject, iKiller, uPlanet, true);
        return;
    }
    Note(uObject, iKiller, uPlanet, false);
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    const FocDatabase::Object uScoring = kObject.uCarries != FocDatabase::kNone ? kObject.uCarries : kObject.uType;
    if (bPaid)
    {
        PayBounty(uObject, iKiller, uPlanet);
    }
    if (GalacticAutoResolve::NamedHero(uScoring))
    {
        Detail("galactic hero killed %u %s", uObject, FocDatabase::Name(uScoring));
        GalacticHeroes::Schedule(uObject, uPlanet, 0.0f, iKiller);
    }
    GalacticSim::Retire(uObject);
    GalacticSim::DropLayout(uObject);
    if (kObject.uFleet != GalacticFleets::kNoFleet)
    {
        GalacticFleets::Remove(kObject.uFleet, uObject);
    }
    GalacticFog::RemoveSourcesOf(uObject);
    if (kObject.uKind == FocCampaign::kForceGroundStructure)
    {
        GalacticSim::RefreshGroundBase(kObject.uPlanet);
    }
    Detail("galactic kill %u %s owner %s killer %s planet %s", uObject, FocDatabase::Name(kObject.uType),
           GalacticSim::PlayerName(kObject.iOwner), GalacticSim::PlayerName(iKiller), GalacticSim::PlanetName(uPlanet));
    GalacticScoring::UnitDestroyed(uObject, kObject.uType, kObject.iOwner, iKiller, uPlanet);
    GalacticVictory::HeroKilled(uObject, iKiller);
    Detail("galactic event story_defeat %s %s planet %s", FocDatabase::Name(kObject.uType), FocDatabase::Name(uScoring),
           GalacticSim::PlanetName(uPlanet));
    GalacticStory::ObjectLost(uObject, uPlanet);
    spState->bChanged = true;
}

void ClearStructures(unsigned int uPlanet, int iKiller)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceOrbitalStructure &&
            kObject.uFleet == GalacticFleets::kNoFleet)
        {
            Die(i, iKiller, uPlanet, false);
        }
    }
}

void Apply(BattleRecord& kRecord)
{
    const Battle& kBattle = kRecord.kBattle;
    const GalacticAutoResolve::Result& kResult = kRecord.kResult;
    const unsigned int uA = kResult.kOutcome.uFirstSide < GalacticAutoResolve::kSides ? kResult.kOutcome.uFirstSide : 1;
    const unsigned int auOrder[GalacticAutoResolve::kSides] = {uA, 1 - uA};
    spState->pApplying = &kRecord;
    for (unsigned int o = 0; o < GalacticAutoResolve::kSides; ++o)
    {
        const unsigned int uSide = auOrder[o];
        const int iKiller = kBattle.aiOwner[1 - uSide];
        const bool bLoser = (int)uSide != kResult.kOutcome.iWinner;
        const GalacticAutoResolve::SideResult& kSide = kResult.akSide[uSide];
        for (unsigned int c = 0; c < kSide.uCount; ++c)
        {
            const GalacticAutoResolve::Casualty& kCasualty = kSide.akList[c];
            const GalacticAutoResolve::Combatant& kCombatant = kBattle.akAll[kCasualty.uCombatant];
            if (kCombatant.bStation)
            {
                const FocDatabase::Object uNew = kCasualty.bDies ? FocDatabase::kNone : kCasualty.uDowngrade;
                GalacticConflicts::SetStation(kRecord.uPlanet, uNew, iKiller);
                if (bLoser && StationLevel(uNew) == 0)
                {
                    ClearStructures(kRecord.uPlanet, iKiller);
                }
            }
            else if (kCasualty.bEscapes)
            {
                Detail("galactic battle %u escape %u %s", kRecord.uSerial, kCasualty.uObject,
                       FocDatabase::Name(kCombatant.uOriginal));
            }
            else if (kCasualty.bDies && !kCombatant.bBase)
            {
                Die(kCasualty.uObject, iKiller, kRecord.uPlanet, true);
            }
        }
    }
    spState->pApplying = 0;
    GalacticFleets::Sweep();
}

void Learn(const BattleRecord& kRecord)
{
    const Battle& kBattle = kRecord.kBattle;
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides && !kRecord.kResult.kOutcome.bShortcut; ++s)
    {
        const GalacticAutoResolve::SideResult& kSide = kRecord.kResult.akSide[s];
        for (unsigned int c = 0; c < kSide.uCount; ++c)
        {
            const GalacticAutoResolve::Combatant& kCombatant = kBattle.akAll[kSide.akList[c].uCombatant];
            if (!kBattle.bSpace || !kCombatant.bTransport)
            {
                GalacticAiSelect::Register_Unit_Survival(kCombatant.iOwner, kCombatant.uType, !kSide.akList[c].bFell);
            }
        }
    }
}

void AddClass(ClassSet& kSet, FocDatabase::Object uType)
{
    if (uType == FocDatabase::kNone)
    {
        return;
    }
    const char* pcClass = GalacticTypes::Text(uType, "Ship_Class");
    if (_strnicmp(pcClass, "CLASS_", 6) == 0)
    {
        pcClass += 6;
    }
    if (!*pcClass)
    {
        return;
    }
    for (unsigned int i = 0; i < kSet.uCount; ++i)
    {
        if (GalacticTypes::SameName(kSet.aacName[i], pcClass))
        {
            return;
        }
    }
    if (kSet.uCount >= kMaxClasses || strlen(pcClass) >= kClassLength)
    {
        ++kSet.uRefused;
        EawLog("galactic battle class %s not recorded: the class set is full (%u) or the name is too long", pcClass,
               kMaxClasses);
        return;
    }
    char* const pcOut = kSet.aacName[kSet.uCount++];
    for (unsigned int i = 0; i < kClassLength; ++i)
    {
        pcOut[i] = (char)toupper((unsigned char)pcClass[i]);
        if (!pcClass[i])
        {
            break;
        }
    }
}

void ClassSummary(const Conflict& kConflict)
{
    memset(spState->akClasses, 0, sizeof(spState->akClasses));
    const int iLocal = GalacticSim::Local();
    if (iLocal < 0 || kConflict.uLayer != GalacticConflicts::kSpace ||
        (kConflict.iAttacker != iLocal && kConflict.iDefender != iLocal))
    {
        return;
    }
    const unsigned int uFleets =
        GalacticFleets::OrbitOrder(kConflict.uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        const unsigned int uFleet = spState->auOrbit[f];
        ClassSet& kSet = spState->akClasses[GalacticFleets::At(uFleet).iOwner == iLocal ? 0 : 1];
        for (unsigned int u = GalacticFleets::First(uFleet); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            if (kObject.bAlive)
            {
                AddClass(kSet, kObject.uType);
                AddClass(kSet, kObject.uCarries);
            }
        }
    }
}

void JoinClasses(const ClassSet& kSet, char* pcOut, size_t uSize)
{
    size_t uUsed = 0;
    pcOut[0] = 0;
    for (unsigned int i = 0; i < kSet.uCount && uUsed + 1 < uSize; ++i)
    {
        const int iWrote = snprintf(pcOut + uUsed, uSize - uUsed, i ? ",%s" : "%s", kSet.aacName[i]);
        uUsed = iWrote < 0 ? uSize : uUsed + (size_t)iWrote;
    }
    if (kSet.uCount == 0)
    {
        snprintf(pcOut, uSize, "-");
    }
}

void StoryBattle(const char* pcKind, int iPlayer, unsigned int uPlanet, int iWinner)
{
    char acLocal[kMaxClasses * kClassLength];
    char acOther[kMaxClasses * kClassLength];
    JoinClasses(spState->akClasses[0], acLocal, sizeof(acLocal));
    JoinClasses(spState->akClasses[1], acOther, sizeof(acOther));
    Detail("galactic event story_battle %s %s planet %s winner %s local %s other %s", pcKind,
           GalacticSim::PlayerName(iPlayer), GalacticSim::PlanetName(uPlanet), GalacticSim::PlayerName(iWinner), acLocal,
           acOther);
}

void NoteRetreat(BattleRecord& kRecord, unsigned int uFleet, unsigned int uTo, bool bMoved)
{
    if (kRecord.uRetreats >= GalacticConflicts::kMaxRetreats)
    {
        ++kRecord.uRetreatsRefused;
        EawLog("galactic battle %u retreat of fleet %u not recorded: the retreat list is full (%u)", kRecord.uSerial,
               uFleet, GalacticConflicts::kMaxRetreats);
        return;
    }
    GalacticConflicts::Retreat& kRetreat = kRecord.akRetreats[kRecord.uRetreats++];
    kRetreat.uFleet = uFleet;
    kRetreat.uSerial = GalacticFleets::At(uFleet).uSerial;
    kRetreat.uFrom = kRecord.uPlanet;
    kRetreat.uTo = uTo;
    kRetreat.bMoved = bMoved;
}

void SpaceOutcome(BattleRecord& kRecord, unsigned int uIndex)
{
    const Battle& kBattle = kRecord.kBattle;
    const GalacticAutoResolve::Outcome& kOutcome = kRecord.kResult.kOutcome;
    const unsigned int uPlanet = kRecord.uPlanet;
    const int iWinner = kBattle.aiOwner[kOutcome.iWinner];
    const int iLoser = kBattle.aiOwner[1 - kOutcome.iWinner];
    unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        GalacticFleets::Fleet& kFleet = GalacticFleets::Edit(spState->auOrbit[f]);
        if (kFleet.iOwner == kRecord.iAttacker || kFleet.iOwner == kRecord.iDefender)
        {
            kFleet.uPath = 0;
            kFleet.uHop = 0;
            kFleet.iDest = -1;
            kFleet.iDestinationSlot = -1;
            kFleet.iPendingAbility = -1;
            kFleet.iPendingSpot = -1;
        }
    }
    kRecord.iRetreating = kOutcome.bRetreat ? iLoser : -1;
    kRecord.uRetreats = 0;
    kRecord.uRetreatsRefused = 0;
    if (kOutcome.bRetreat)
    {
        const int iTo = GalacticFleets::RetreatDestination(uPlanet, iLoser, false);
        const unsigned int uTo = iTo >= 0 ? (unsigned int)iTo : GalacticFleets::kNoPlanet;
        uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
        for (unsigned int f = uFleets; f-- > 0;)
        {
            const unsigned int uFleet = spState->auOrbit[f];
            if (GalacticFleets::At(uFleet).iOwner == iLoser)
            {
                ++spState->uRetreatFleets;
                NoteRetreat(kRecord, uFleet, uTo, GalacticFleets::Retreat(uFleet, uTo));
            }
        }
    }
    for (unsigned int i = uIndex + 1; i < spState->uConflicts; ++i)
    {
        Conflict& kLater = spState->akConflicts[i];
        if (kLater.bLive && kLater.uLayer == GalacticConflicts::kSpace && kLater.iDefender == iLoser)
        {
            kLater.iDefender = iWinner;
            Detail("galactic conflict %u defender %s -> %s", kLater.uSerial, GalacticSim::PlayerName(iLoser),
                   GalacticSim::PlayerName(iWinner));
        }
    }
    StoryBattle("win_space", iWinner, uPlanet, iWinner);
    StoryBattle("lose_space", iLoser, uPlanet, iWinner);
    GalacticStory::BattleWon(iWinner, uPlanet, true);
    spState->bChanged = true;
}

unsigned int Invaders(const Conflict& kConflict)
{
    spState->uInvaders = 0;
    const unsigned int uFleet = kConflict.uFleet;
    if (uFleet >= GalacticFleets::Count())
    {
        return 0;
    }
    const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
    if (!kFleet.bAlive || kFleet.bOnLeg || kFleet.uSerial != kConflict.uFleetSerial || kFleet.uPlanet != kConflict.uPlanet ||
        kFleet.iOwner != kConflict.iAttacker)
    {
        return 0;
    }
    for (unsigned int u = GalacticFleets::First(uFleet); u != GalacticFleets::kNoFleet; u = GalacticFleets::Next(u))
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        if (kObject.bAlive && kObject.uCarries != FocDatabase::kNone && kObject.uCarries != kObject.uType &&
            !GalacticProduction::PlanetRestricts(kConflict.uPlanet, kObject.uCarries) &&
            (kConflict.uAdmission != GalacticConflicts::kRaid || kObject.bRaiding) &&
            spState->uInvaders < GalacticSim::kMaxObjects)
        {
            spState->auInvaders[spState->uInvaders++] = u;
        }
    }
    return spState->uInvaders;
}

void NoteLanding(BattleRecord* pRecord, GalacticConflicts::Landing* pList, unsigned int& uCount, unsigned int uObject,
                 unsigned int uSlot, unsigned int uFleet)
{
    if (!pRecord)
    {
        return;
    }
    if (uCount >= GalacticConflicts::kMaxLandings)
    {
        ++pRecord->uLandingsRefused;
        EawLog("galactic battle %u landing of object %u not recorded: the landing list is full (%u)", pRecord->uSerial,
               uObject, GalacticConflicts::kMaxLandings);
        return;
    }
    GalacticConflicts::Landing& kLanding = pList[uCount++];
    kLanding.uObject = uObject;
    kLanding.uSlot = uSlot;
    kLanding.uFleet = uFleet;
}

void CaptureCleanup(unsigned int uPlanet, int iAttacker)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceGroundStructure &&
            kObject.uFleet == GalacticFleets::kNoFleet && kObject.iOwner != iAttacker)
        {
            Die(i, -1, uPlanet, false);
        }
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iStation = kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
    if (kPlanet.iStationLevel > 0 && kPlanet.uStation != FocDatabase::kNone && iStation != iAttacker)
    {
        GalacticConflicts::SetStation(uPlanet, FocDatabase::kNone, iAttacker);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceOrbitalStructure &&
            kObject.uFleet == GalacticFleets::kNoFleet && kObject.iOwner != iAttacker)
        {
            Die(i, iAttacker, uPlanet, false);
        }
    }
}

void LandInvaders(unsigned int uPlanet, BattleRecord* pRecord)
{
    const unsigned int uMax = GalacticFleets::GroundCapacity();
    for (unsigned int k = 0; k < spState->uInvaders; ++k)
    {
        const unsigned int u = spState->auInvaders[k];
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
        const unsigned int uFleet = kObject.uFleet;
        if (!kObject.bAlive || uFleet == GalacticFleets::kNoFleet)
        {
            continue;
        }
        if (GalacticFleets::Landed(uPlanet) >= uMax)
        {
            Detail("galactic invade %s surplus object %u stays in fleet %u: Max_Ground_Forces_On_Planet %u",
                   GalacticSim::PlanetName(uPlanet), u, uFleet, uMax);
            if (pRecord)
            {
                NoteLanding(pRecord, pRecord->akSurplus, pRecord->uSurplus, u, k, uFleet);
            }
            continue;
        }
        if (!GalacticFleets::LandObject(uFleet, u, uPlanet, false))
        {
            Detail("galactic invade rollback %u", u);
            if (pRecord)
            {
                NoteLanding(pRecord, pRecord->akRollback, pRecord->uRollback, u, k, uFleet);
            }
            continue;
        }
        if (pRecord)
        {
            NoteLanding(pRecord, pRecord->akLanded, pRecord->uLanded, u, k, uFleet);
        }
    }
    GalacticFleets::Sweep();
}

void Bump_Stealth_And_Non_Combat_Heroes_Into_Space(unsigned int uPlanet)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!Landed(kObject, uPlanet) || kObject.iOwner < 0 ||
            (!GalacticProduction::IsStealth(kObject.uType) && !OnlyNonCombatHeroes(kObject.uType)))
        {
            continue;
        }
        const int iFleet = GalacticFleets::Create(kObject.iOwner, uPlanet, 0);
        if (iFleet >= 0 && GalacticFleets::LiftOff(i, (unsigned int)iFleet))
        {
            Detail("galactic invade %s object %u %s to orbit fleet %d", GalacticSim::PlanetName(uPlanet), i,
                   FocDatabase::Name(GalacticSim::ObjectAt(i).uCarries), iFleet);
        }
    }
    GalacticFleets::Sweep();
}

void Uncontested(const Conflict& kConflict)
{
    const unsigned int uPlanet = kConflict.uPlanet;
    const int iAttacker = kConflict.iAttacker;
    spState->bQuiet = !Watched(iAttacker, GalacticSim::Planet(uPlanet).iOwner);
    Bump_Stealth_And_Non_Combat_Heroes_Into_Space(uPlanet);
    for (unsigned int i = GalacticSim::Objects(); i-- > 0;)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (Landed(kObject, uPlanet) && kObject.iOwner >= 0 && kObject.iOwner != kConflict.iDefendingPlayer)
        {
            Die(i, -1, uPlanet, false);
        }
    }
    CaptureCleanup(uPlanet, iAttacker);
    LandInvaders(uPlanet, 0);
    Detail("galactic invade %s fleet %u: uncontested", GalacticSim::PlanetName(uPlanet), kConflict.uFleetSerial);
    spState->bQuiet = false;
    spState->bChanged = true;
}

void LandOutcome(BattleRecord& kRecord)
{
    const Battle& kBattle = kRecord.kBattle;
    const GalacticAutoResolve::Outcome& kOutcome = kRecord.kResult.kOutcome;
    const unsigned int uPlanet = kRecord.uPlanet;
    const int iAttacker = kRecord.iAttacker;
    const int iWinner = kBattle.aiOwner[kOutcome.iWinner];
    const int iLoser = kBattle.aiOwner[1 - kOutcome.iWinner];
    spState->pApplying = &kRecord;
    kRecord.iRetreating = kOutcome.bRetreat ? iLoser : -1;
    if (kOutcome.bRetreat)
    {
        int iFleet = -1;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            if (!Landed(GalacticSim::ObjectAt(i), uPlanet) || GalacticSim::ObjectAt(i).iOwner != iLoser)
            {
                continue;
            }
            if (iFleet < 0)
            {
                iFleet = GalacticFleets::Create(iLoser, uPlanet, 0);
            }
            if (iFleet < 0)
            {
                break;
            }
            GalacticFleets::LiftOff(i, (unsigned int)iFleet);
        }
        if (iFleet >= 0 && GalacticFleets::At((unsigned int)iFleet).uMembers > 0)
        {
            const int iTo = GalacticFleets::RetreatDestination(uPlanet, iLoser, true);
            const unsigned int uTo = iTo >= 0 ? (unsigned int)iTo : GalacticFleets::kNoPlanet;
            ++spState->uRetreatFleets;
            NoteRetreat(kRecord, (unsigned int)iFleet, uTo, GalacticFleets::Retreat((unsigned int)iFleet, uTo));
        }
    }
    if (kRecord.uAdmission == GalacticConflicts::kRaid && iWinner != iAttacker)
    {
        kRecord.iRetreating = iAttacker;
        const int iTo = GalacticFleets::RetreatDestination(uPlanet, iAttacker, false);
        const unsigned int uTo = iTo >= 0 ? (unsigned int)iTo : GalacticFleets::kNoPlanet;
        const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
        Detail("galactic raid failed %s battle %u: orbit retreat to %s", GalacticSim::PlanetName(uPlanet),
               kRecord.uSerial, uTo != GalacticFleets::kNoPlanet ? GalacticSim::PlanetName(uTo) : "none");
        for (unsigned int f = uFleets; f-- > 0;)
        {
            const unsigned int uFleet = spState->auOrbit[f];
            if (GalacticFleets::At(uFleet).iOwner == iAttacker)
            {
                ++spState->uRetreatFleets;
                NoteRetreat(kRecord, uFleet, uTo, GalacticFleets::Retreat(uFleet, uTo));
            }
        }
    }
    InvasionBlockStatus::Receive_Signal(uPlanet, InvasionBlockStatus::kGroundConflictEnd);
    GalacticAi::Deliver();
    const bool bTaken = iWinner == iAttacker && GalacticFleets::SurfaceOpen(uPlanet);
    if (bTaken)
    {
        for (unsigned int i = GalacticSim::Objects(); i-- > 0;)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (Landed(kObject, uPlanet) && kObject.iOwner != iAttacker)
            {
                Die(i, iAttacker, uPlanet, true);
            }
        }
        CaptureCleanup(uPlanet, iAttacker);
        LandInvaders(uPlanet, &kRecord);
        GalacticProduction::StopQueues(uPlanet);
    }
    Detail("galactic invade %s battle %u: %s landed %u surplus %u rollback %u", GalacticSim::PlanetName(uPlanet),
           kRecord.uSerial, iWinner == iAttacker ? "won" : "lost", kRecord.uLanded, kRecord.uSurplus, kRecord.uRollback);
    spState->pApplying = 0;
    GalacticFleets::Sweep();
    StoryBattle("win_land", iWinner, uPlanet, iWinner);
    StoryBattle("lose_land", iLoser, uPlanet, iWinner);
    GalacticStory::BattleWon(iWinner, uPlanet, false);
    InvasionBlockStatus::Receive_Signal(uPlanet, InvasionBlockStatus::kActionCompleted, bTaken);
    spState->bChanged = true;
}

unsigned int MergeKills(int iOwner, FocDatabase::Object* puTypes, unsigned int* puCounts, unsigned int uCount)
{
    FocDatabase::Object auTypes[GalacticConflicts::kMaxSummaryKinds];
    unsigned int auCounts[GalacticConflicts::kMaxSummaryKinds];
    const unsigned int uRead = GalacticScoring::Kills(iOwner, auTypes, auCounts, GalacticConflicts::kMaxSummaryKinds);
    for (unsigned int i = 0; i < uRead; ++i)
    {
        unsigned int uAt = 0;
        while (uAt < uCount && puTypes[uAt] < auTypes[i])
        {
            ++uAt;
        }
        if (uAt < uCount && puTypes[uAt] == auTypes[i])
        {
            puCounts[uAt] += auCounts[i];
            continue;
        }
        if (uCount >= GalacticConflicts::kMaxSummaryKinds)
        {
            EawLog("galactic summary losses of %s: %s dropped, the list is full (%u)", GalacticSim::PlayerName(iOwner),
                   FocDatabase::Name(auTypes[i]), GalacticConflicts::kMaxSummaryKinds);
            continue;
        }
        for (unsigned int j = uCount; j > uAt; --j)
        {
            puTypes[j] = puTypes[j - 1];
            puCounts[j] = puCounts[j - 1];
        }
        puTypes[uAt] = auTypes[i];
        puCounts[uAt] = auCounts[i];
        ++uCount;
    }
    return uCount;
}

void FillLosses(GalacticConflicts::Summary& rSummary)
{
    const int iLocal = GalacticSim::Local();
    rSummary.auKinds[0] = MergeKills(iLocal, rSummary.aauTypes[0], rSummary.aauCounts[0], 0);
    for (unsigned int p = 0; p < GalacticSim::Players(); ++p)
    {
        if (!Allied(iLocal, (int)p))
        {
            rSummary.auKinds[1] = MergeKills((int)p, rSummary.aauTypes[1], rSummary.aauCounts[1], rSummary.auKinds[1]);
        }
    }
    rSummary.bWaiting = false;
}

void QueueSummary(const BattleRecord& kRecord)
{
    const int iLocal = GalacticSim::Local();
    if (iLocal < 0 || (kRecord.iAttacker != iLocal && kRecord.iDefender != iLocal))
    {
        return;
    }
    const GalacticAutoResolve::Outcome& kOutcome = kRecord.kResult.kOutcome;
    if (kOutcome.iOverrun >= 0)
    {
        EawLog("galactic summary skipped %u: the battle was an overrun", kRecord.uSerial);
        return;
    }
    if (spState->uSummaries >= kMaxConflicts)
    {
        ++spState->uSummaryRefused;
        EawLog("galactic summary refused %u planet %s: the queue is full (%u)", kRecord.uSerial,
               GalacticSim::PlanetName(kRecord.uPlanet), kMaxConflicts);
        return;
    }
    GalacticConflicts::Summary& kSummary = spState->akSummaries[spState->uSummaries++];
    memset(&kSummary, 0, sizeof(kSummary));
    kSummary.uSerial = kRecord.uSerial;
    kSummary.uPlanet = kRecord.uPlanet;
    kSummary.uLayer = kRecord.uLayer;
    kSummary.uFrame = GalacticClock::ModeFrame();
    kSummary.iWinner = kOutcome.iWinner >= 0 && kOutcome.iWinner < (int)GalacticAutoResolve::kSides
                           ? kRecord.kBattle.aiOwner[kOutcome.iWinner]
                           : -1;
    kSummary.bWon = Allied(iLocal, kSummary.iWinner);
    kSummary.fBounty = GalacticConflicts::Bounty(iLocal);
    kSummary.bWaiting = !GalacticScoring::LossesReady(kSummary.uSerial);
    if (!kSummary.bWaiting)
    {
        FillLosses(kSummary);
    }
    spState->uSummaryPeak = spState->uSummaries > spState->uSummaryPeak ? spState->uSummaries : spState->uSummaryPeak;
    EawLog("galactic summary queued %u planet %s frame %u winner %s won %d bounty %.9g kinds %u %u", kSummary.uSerial,
           GalacticSim::PlanetName(kSummary.uPlanet), kSummary.uFrame, GalacticSim::PlayerName(kSummary.iWinner),
           kSummary.bWon ? 1 : 0, kSummary.fBounty, kSummary.auKinds[0], kSummary.auKinds[1]);
    if (spState->uSummaries == 1)
    {
        GalacticClock::Hold();
    }
}

void RecordBattle(const Conflict& kConflict, unsigned int uIndex)
{
    FillSides(spState->kGather, kConflict);
    if (CountSide(spState->kGather, 0) == 0 || CountSide(spState->kGather, 1) == 0)
    {
        if (Watched(kConflict.iAttacker, kConflict.iDefender))
        {
            EawLog("galactic conflict drop %u: one side has no combatant", kConflict.uSerial);
        }
        if (kConflict.uLayer == GalacticConflicts::kLand)
        {
            InvasionBlockStatus::Receive_Signal(kConflict.uPlanet, InvasionBlockStatus::kActionCompleted);
        }
        return;
    }
    spState->bQuiet = !Watched(kConflict.iAttacker, kConflict.iDefender);
    GalacticScoring::BattleStart(kConflict.uPlanet);
    ClassSummary(kConflict);
    memset(spState->afBounty, 0, sizeof(spState->afBounty));
    BattleRecord& kRecord = NextRecord();
    kRecord.uSerial = kConflict.uSerial;
    kRecord.uPlanet = kConflict.uPlanet;
    kRecord.uLayer = kConflict.uLayer;
    kRecord.uAdmission = kConflict.uAdmission;
    kRecord.uFrame = kConflict.uFrame;
    kRecord.uArbitrated = GalacticClock::ModeFrame();
    kRecord.iAttacker = kConflict.iAttacker;
    kRecord.iDefender = kConflict.iDefender;
    Battle& kBattle = kRecord.kBattle;
    kBattle = spState->kGather;
    const unsigned int uA = kBattle.uFirstSide < GalacticAutoResolve::kSides ? kBattle.uFirstSide : 1;
    Detail("galactic battle %u %s side A %s %u side B %s %u", kRecord.uSerial, GalacticSim::PlanetName(kRecord.uPlanet),
           GalacticSim::PlayerName(kBattle.aiOwner[uA]), CountSide(kBattle, uA),
           GalacticSim::PlayerName(kBattle.aiOwner[1 - uA]), CountSide(kBattle, 1 - uA));
    for (unsigned int i = 0; i < kBattle.uCount; ++i)
    {
        const GalacticAutoResolve::Combatant& kCombatant = kBattle.akAll[i];
        Detail("galactic battle %u combatant %u side %u object %d %s as %s owner %s power %.9g spawns %u %.17g%s%s%s",
               kRecord.uSerial, i, kCombatant.uSide,
               kCombatant.uObject == GalacticAutoResolve::kNoObject ? -1 : (int)kCombatant.uObject,
               FocDatabase::Name(kCombatant.uOriginal), FocDatabase::Name(kCombatant.uType),
               GalacticSim::PlayerName(kCombatant.iOwner), kCombatant.fPower, kCombatant.uSpawns,
               kCombatant.dSpawnPower, kCombatant.bStation ? " station" : "", kCombatant.bTransport ? " transport" : "",
               kCombatant.uHero != FocDatabase::kNone ? " hero" : "");
    }
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
    {
        char acLine[1024];
        int iAt = sprintf(acLine, "galactic battle %u initial %u", kRecord.uSerial, s);
        for (unsigned int r = 0; r < GalacticAutoResolve::kFirstCategory + kBattle.uRows && iAt > 0 &&
                                 (unsigned int)iAt < sizeof(acLine) - 32;
             ++r)
        {
            iAt += sprintf(acLine + iAt, " %.17g", kBattle.aadInitial[s][r]);
        }
        Detail("%s", acLine);
    }
    GalacticAutoResolve::Result& kResult = kRecord.kResult;
    kRecord.uBomber =
        kBattle.bSpace ? FocDatabase::kNone : GalacticAutoResolve::LandBomber(kRecord.uPlanet, kRecord.iAttacker);
    if (kRecord.uBomber != FocDatabase::kNone)
    {
        Detail("galactic battle %u bomber %s for %s", kRecord.uSerial, FocDatabase::Name(kRecord.uBomber),
               GalacticSim::PlayerName(kRecord.iAttacker));
    }
    GalacticAutoResolve::Resolve(kBattle, GalacticAutoResolve::HumanBattle(kBattle), kRecord.uBomber, 1.0f, kResult);
    const GalacticAutoResolve::Outcome& kOutcome = kResult.kOutcome;
    double adTotal[GalacticAutoResolve::kSides] = {};
    unsigned int auLost[GalacticAutoResolve::kSides] = {};
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
    {
        char acLine[1024];
        int iAt = sprintf(acLine, "galactic battle %u remaining %u", kRecord.uSerial, s);
        for (unsigned int r = 0; r < GalacticAutoResolve::kFirstCategory + kBattle.uRows; ++r)
        {
            const double dValue = kOutcome.aadRemaining[s][r];
            adTotal[s] += dValue > 0.0 ? dValue : 0.0;
            if (iAt > 0 && (unsigned int)iAt < sizeof(acLine) - 32)
            {
                iAt += sprintf(acLine + iAt, " %.17g", dValue);
            }
        }
        Detail("%s", acLine);
    }
    const unsigned int uSideA = kOutcome.uFirstSide;
    Detail("galactic battle %u remaining A %.9g B %.9g winner %s overrun %d%s", kRecord.uSerial, adTotal[uSideA],
           adTotal[1 - uSideA], GalacticSim::PlayerName(kBattle.aiOwner[kOutcome.iWinner]), kOutcome.iOverrun,
           kOutcome.bShortcut ? " shortcut" : "");
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
    {
        Detail("galactic battle %u budget %u %.17g attrition %.9g", kRecord.uSerial, s, kResult.akSide[s].dBudget,
               kResult.akSide[s].fAttrition);
    }
    for (unsigned int d = 0; d < kResult.uDraws; ++d)
    {
        const GalacticAutoResolve::Draw& kDraw = kResult.akDraws[d];
        Detail("galactic battle %u draw %u of %u pick %u object %u", kRecord.uSerial, kDraw.uStream, kDraw.uCount,
               kDraw.uPick, kDraw.uObject);
    }
    for (unsigned int s = 0; s < GalacticAutoResolve::kSides; ++s)
    {
        const GalacticAutoResolve::SideResult& kSide = kResult.akSide[s];
        for (unsigned int c = 0; c < kSide.uCount; ++c)
        {
            const GalacticAutoResolve::Casualty& kCasualty = kSide.akList[c];
            if (kCasualty.bDies)
            {
                ++auLost[s];
                Detail("galactic battle %u loss %u %s", kRecord.uSerial, kCasualty.uObject,
                       FocDatabase::Name(kBattle.akAll[kCasualty.uCombatant].uOriginal));
            }
        }
    }
    if (kResult.uStation != GalacticAutoResolve::kNoObject && kResult.uStationNew != kResult.uStationOld)
    {
        Detail("galactic battle %u station %s to %s", kRecord.uSerial, FocDatabase::Name(kResult.uStationOld),
               kResult.uStationNew != FocDatabase::kNone ? FocDatabase::Name(kResult.uStationNew) : "none");
    }
    Detail("galactic battle %u retreat %d superweapon destroyed %d", kRecord.uSerial, kOutcome.bRetreat ? 1 : 0,
           kOutcome.bSuperweaponDestroyed ? 1 : 0);
    kRecord.uDeaths = 0;
    kRecord.uDeathsRefused = 0;
    kRecord.uBounty = 0;
    kRecord.uBountyRefused = 0;
    kRecord.iRetreating = -1;
    kRecord.uRetreats = 0;
    kRecord.uRetreatsRefused = 0;
    kRecord.uLanded = 0;
    kRecord.uSurplus = 0;
    kRecord.uRollback = 0;
    kRecord.uLandingsRefused = 0;
    Learn(kRecord);
    Apply(kRecord);
    GalacticAiBuild::Losses();
    GalacticAi::Deliver();
    if (kOutcome.bSuperweaponDestroyed)
    {
        GalacticVictory::Superweapon(kBattle.aiOwner[kOutcome.iWinner]);
    }
    if (kRecord.uLayer == GalacticConflicts::kSpace)
    {
        SpaceOutcome(kRecord, uIndex);
    }
    else
    {
        LandOutcome(kRecord);
    }
    GalacticAiPerception::ConflictEnded(kRecord.uPlanet, kRecord.uLayer != GalacticConflicts::kSpace);
    spState->bQuiet = false;
    EawLog("galactic battle %u %s %s: %s lost %u, %s lost %u, %s won", kRecord.uSerial,
           GalacticSim::PlanetName(kRecord.uPlanet), kapcLayers[kRecord.uLayer],
           GalacticSim::PlayerName(kBattle.aiOwner[0]), auLost[0], GalacticSim::PlayerName(kBattle.aiOwner[1]), auLost[1],
           GalacticSim::PlayerName(kBattle.aiOwner[kOutcome.iWinner]));
    QueueSummary(kRecord);
}

void Invade(Conflict& kConflict, unsigned int uIndex)
{
    const unsigned int uPlanet = kConflict.uPlanet;
    spState->bChanged = true;
    if (Invaders(kConflict) == 0)
    {
        Drop(kConflict, "no living invaders");
        if (kConflict.uFleet < GalacticFleets::Count() && GalacticFleets::At(kConflict.uFleet).bAlive &&
            GalacticFleets::At(kConflict.uFleet).uSerial == kConflict.uFleetSerial)
        {
            InvasionBlockStatus::Receive_Signal(uPlanet, InvasionBlockStatus::kActionCompleted);
        }
        return;
    }
    kConflict.bLive = false;
    kConflict.iDefender = InvaderFightsOnLand(kConflict) ? LandDefender(uPlanet, kConflict.iAttacker) : -1;
    const bool bRaid = kConflict.uAdmission == GalacticConflicts::kRaid;
    if (kConflict.iDefender < 0)
    {
        if (bRaid && Watched(kConflict.iAttacker, GalacticSim::Planet(uPlanet).iOwner))
        {
            EawLog("galactic raid land %s uncontested", GalacticSim::PlanetName(uPlanet));
        }
        Uncontested(kConflict);
        InvasionBlockStatus::Receive_Signal(uPlanet, InvasionBlockStatus::kActionCompleted, true);
        return;
    }
    if (Watched(kConflict.iAttacker, kConflict.iDefender))
    {
        if (bRaid)
        {
            EawLog("galactic raid land %s conflict invaders %u", GalacticSim::PlanetName(uPlanet), spState->uInvaders);
        }
        EawLog("galactic invade %s fleet %u: conflict", GalacticSim::PlanetName(uPlanet), kConflict.uFleetSerial);
        EawLog("galactic conflict arbitrate %u defender %s frame %u", kConflict.uSerial,
               GalacticSim::PlayerName(kConflict.iDefender), GalacticClock::ModeFrame());
    }
    InvasionBlockStatus::Receive_Signal(uPlanet, InvasionBlockStatus::kGroundConflictBegin);
    GalacticAi::Deliver();
    RecordBattle(kConflict, uIndex);
}

void Arbitrate(Conflict& kConflict)
{
    spState->bFighting = true;
    if (kConflict.uLayer == GalacticConflicts::kLand)
    {
        Invade(kConflict, (unsigned int)(&kConflict - spState->akConflicts));
        spState->bFighting = false;
        return;
    }
    const unsigned int uPlanet = kConflict.uPlanet;
    const int iAttacker = kConflict.iAttacker;
    RemoveFirst(uPlanet, iAttacker);
    spState->bChanged = true;
    if (!AttackerPresent(uPlanet, iAttacker))
    {
        Drop(kConflict, "the attacker has no capable fleet in orbit");
    }
    else
    {
        kConflict.iDefender = GalacticConflicts::DefenderOf(uPlanet, iAttacker);
        if (kConflict.iDefender < 0)
        {
            Drop(kConflict, "no defender");
        }
        else if (IsSettled(uPlanet, iAttacker, kConflict.iDefender))
        {
            kConflict.bLive = false;
            if (Watched(iAttacker, kConflict.iDefender))
            {
                EawLog("galactic conflict skip %u: %s and %s already fought at %s", kConflict.uSerial,
                       GalacticSim::PlayerName(iAttacker), GalacticSim::PlayerName(kConflict.iDefender),
                       GalacticSim::PlanetName(uPlanet));
            }
        }
        else
        {
            kConflict.bLive = false;
            Settle(uPlanet, iAttacker, kConflict.iDefender);
            if (Watched(iAttacker, kConflict.iDefender))
            {
                EawLog("galactic conflict arbitrate %u defender %s frame %u", kConflict.uSerial,
                       GalacticSim::PlayerName(kConflict.iDefender), GalacticClock::ModeFrame());
            }
            RecordBattle(kConflict, (unsigned int)(&kConflict - spState->akConflicts));
        }
    }
    if (!OtherSpaceQueued(uPlanet))
    {
        GalacticAiMoves::Disengaged(uPlanet);
        GalacticAi::Deliver();
    }
    spState->bFighting = false;
    Rescan(uPlanet);
}
}

bool GalacticConflicts::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic conflicts: out of memory for the conflict queue (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    LogPeak();
    return true;
}

void GalacticConflicts::End()
{
    if (!spState)
    {
        return;
    }
    LogPeak();
    EawFree(spState);
    spState = 0;
}

void GalacticConflicts::LogPeak()
{
    if (!spState)
    {
        return;
    }
    EawLog("galactic conflicts: queue %u/%u live %u peak %u refused %u, settled %u/%u peak %u refused %u, "
           "attackers peak %u/%u refused %u",
           spState->uConflicts, kMaxConflicts, Live(), spState->uPeak, spState->uRefused, spState->uSettled,
           kMaxSettled, spState->uSettledPeak, spState->uSettledRefused, spState->uAttackersPeak, kMaxConflicts,
           spState->uAttackersRefused);
    EawLog("galactic battles: records %u/%u total %u dropped %u retreating fleets %u", spState->uRecords,
           kMaxBattleRecords, spState->uBattles, spState->uDropped, spState->uRetreatFleets);
    EawLog("galactic summaries: queue %u/%u peak %u refused %u", spState->uSummaries, kMaxConflicts,
           spState->uSummaryPeak, spState->uSummaryRefused);
    GalacticAutoResolve::LogPeak();
}

bool GalacticConflicts::Admit(unsigned int uPlanet, unsigned int uLayer, unsigned int uAdmission, int iAttacker,
                              unsigned int uFleet)
{
    if (!spState || uPlanet >= GalacticSim::Planets() || uPlanet >= FocCampaign::kMaxPlanets || uLayer > kLand ||
        uAdmission > kPlan)
    {
        return false;
    }
    if (uLayer == kLand && DefendingPlayer(uPlanet) == iAttacker)
    {
        EawLog("galactic conflict refused %s land: %s is the defending player itself", GalacticSim::PlanetName(uPlanet),
               GalacticSim::PlayerName(iAttacker));
        return false;
    }
    if (uAdmission == kArrival || uAdmission == kLiftOff)
    {
        ClearSettled(uPlanet, iAttacker);
        PushAttacker(uPlanet, iAttacker);
    }
    const Conflict* pConflict = Add(uPlanet, uLayer, uAdmission, iAttacker, uFleet);
    if (!pConflict)
    {
        return false;
    }
    if (Watched(iAttacker, pConflict->iDefender))
    {
        EawLog("galactic conflict admit %u %s %s %s attacker %s fleet %u frame %u", pConflict->uSerial,
               GalacticSim::PlanetName(uPlanet), kapcLayers[uLayer], kapcAdmissions[uAdmission],
               GalacticSim::PlayerName(iAttacker), pConflict->uFleetSerial, pConflict->uFrame);
    }
    return true;
}

void GalacticConflicts::Service()
{
    if (!spState)
    {
        return;
    }
    Compact();
    GalacticAi::Deliver();
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        Conflict& kConflict = spState->akConflicts[i];
        if (!kConflict.bLive || kConflict.uLayer != kSpace)
        {
            continue;
        }
        if (!kConflict.bAnnounced)
        {
            kConflict.bAnnounced = true;
            spState->bChanged = true;
            if (Watched(kConflict.iAttacker, kConflict.iDefender))
            {
                EawLog("galactic conflict announce %u frame %u", kConflict.uSerial, GalacticClock::ModeFrame());
            }
            continue;
        }
        Arbitrate(kConflict);
    }
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        Conflict& kConflict = spState->akConflicts[i];
        if (kConflict.bLive && kConflict.uLayer == kLand)
        {
            Arbitrate(kConflict);
            break;
        }
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (GalacticSim::ObjectAt(i).bRaiding && !RaidWaits(GalacticSim::ObjectAt(i).uFleet))
        {
            GalacticSim::EditObject(i).bRaiding = false;
            spState->bChanged = true;
        }
    }
    GalacticClock::SetPauseInputs(LocalQueued(), false, false);
    if (spState->bChanged)
    {
        spState->bChanged = false;
        GalacticSim::Emit("conflict");
    }
}

unsigned int GalacticConflicts::Count()
{
    return spState ? spState->uConflicts : 0;
}

const GalacticConflicts::Conflict& GalacticConflicts::At(unsigned int uIndex)
{
    return spState->akConflicts[uIndex < kMaxConflicts ? uIndex : 0];
}

bool GalacticConflicts::Queued(unsigned int uPlanet)
{
    return spState && OtherSpaceQueued(uPlanet);
}

bool GalacticConflicts::AnyOpen()
{
    return spState && (spState->bFighting || Live() != 0);
}

bool GalacticConflicts::LocalQueued()
{
    if (!spState)
    {
        return false;
    }
    const int iLocal = GalacticSim::Local();
    for (unsigned int i = 0; i < spState->uConflicts; ++i)
    {
        const Conflict& kConflict = spState->akConflicts[i];
        if (kConflict.bLive && iLocal >= 0 && (kConflict.iAttacker == iLocal || kConflict.iDefender == iLocal))
        {
            return true;
        }
    }
    return false;
}

int GalacticConflicts::DefendingPlayer(unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    if (GalacticProduction::GroundBaseLevel(uPlanet, -1) > 0)
    {
        return kPlanet.iBaseOwner;
    }
    const int iFirst = GalacticFleets::FirstLanded(uPlanet);
    const bool bOwned = kPlanet.iOwner >= 0 && kPlanet.iOwner != GalacticPolitics::NeutralPlayer();
    return bOwned || iFirst < 0 ? kPlanet.iOwner : GalacticSim::ObjectAt((unsigned int)iFirst).iOwner;
}

int GalacticConflicts::DefenderOf(unsigned int uPlanet, int iAttacker)
{
    if (!spState || uPlanet >= GalacticSim::Planets())
    {
        return -1;
    }
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, spState->auOrbit, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        const int iOwner = GalacticFleets::At(spState->auOrbit[f]).iOwner;
        if (iOwner != iAttacker && GalacticFleets::FightsInSpace(spState->auOrbit[f]) &&
            !GalacticFleets::Raiding(spState->auOrbit[f]))
        {
            return iOwner;
        }
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iStation = kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
    if (kPlanet.iStationLevel > 0 && iStation >= 0 && iStation != iAttacker)
    {
        return iStation;
    }
    return -1;
}

unsigned int GalacticConflicts::Records()
{
    return spState ? spState->uRecords : 0;
}

const GalacticConflicts::BattleRecord& GalacticConflicts::RecordAt(unsigned int uIndex)
{
    return spState->akRecords[(spState->uRecordHead + (uIndex < spState->uRecords ? uIndex : 0)) % kMaxBattleRecords];
}

const char* GalacticConflicts::LayerName(unsigned int uLayer)
{
    return uLayer <= kLand ? kapcLayers[uLayer] : "-";
}

const char* GalacticConflicts::AdmissionName(unsigned int uAdmission)
{
    return uAdmission <= kPlan ? kapcAdmissions[uAdmission] : "-";
}

void GalacticConflicts::SetStation(unsigned int uPlanet, FocDatabase::Object uNew, int iKiller)
{
    if (!spState || uPlanet >= GalacticSim::Planets())
    {
        return;
    }
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    const FocDatabase::Object uOld = kPlanet.uStation;
    const int iOld = kPlanet.iStationLevel;
    const int iNew = StationLevel(uNew);
    if (uOld == uNew)
    {
        return;
    }
    if (iNew > iOld)
    {
        EawLog("galactic station %s refused %s to %s: combat cannot raise the level (%d to %d)",
               GalacticSim::PlanetName(uPlanet), FocDatabase::Name(uOld), FocDatabase::Name(uNew), iOld, iNew);
        return;
    }
    if (iOld > 0 && iNew == 0)
    {
        Detail("galactic event story_base_destroyed %s", GalacticSim::PlanetName(uPlanet));
    }
    GalacticScoring::StarbaseLevelChange(uPlanet, uOld, uNew, iKiller);
    kPlanet.uStation = uNew;
    kPlanet.iStationLevel = iNew;
    Detail("galactic station %s %s to %s level %d to %d killer %s", GalacticSim::PlanetName(uPlanet),
           uOld != FocDatabase::kNone ? FocDatabase::Name(uOld) : "none",
           uNew != FocDatabase::kNone ? FocDatabase::Name(uNew) : "none", iOld, iNew, GalacticSim::PlayerName(iKiller));
    if (iNew == 0)
    {
        kPlanet.iStationOwner = -1;
        GalacticSim::OwnerChanged();
    }
    spState->bChanged = true;
}

float GalacticConflicts::Bounty(int iPlayer)
{
    return spState && iPlayer >= 0 && (unsigned int)iPlayer < FocCampaign::kMaxPlayers ? spState->afBounty[iPlayer] : 0.0f;
}

unsigned int GalacticConflicts::Summaries()
{
    return spState ? spState->uSummaries : 0;
}

const GalacticConflicts::Summary& GalacticConflicts::SummaryAt(unsigned int uIndex)
{
    return spState->akSummaries[uIndex < spState->uSummaries ? uIndex : 0];
}

void GalacticConflicts::ReadLosses(unsigned int uBattle)
{
    for (unsigned int i = 0; spState && i < spState->uSummaries; ++i)
    {
        Summary& rSummary = spState->akSummaries[i];
        if (rSummary.uSerial == uBattle && rSummary.bWaiting)
        {
            FillLosses(rSummary);
            EawLog("galactic summary losses %u kinds %u %u", uBattle, rSummary.auKinds[0], rSummary.auKinds[1]);
        }
    }
}

void GalacticConflicts::SummaryClosed(unsigned int uBattle)
{
    if (!spState)
    {
        return;
    }
    if (!spState->uSummaries || spState->akSummaries[0].uSerial != uBattle)
    {
        EawLog("galactic summary close %u ignored: the queue head is %d", uBattle,
               spState->uSummaries ? (int)spState->akSummaries[0].uSerial : -1);
        return;
    }
    if (spState->akSummaries[0].bWaiting)
    {
        EawLog("galactic summary close %u ignored: its losses are not read yet", uBattle);
        return;
    }
    const unsigned int uPlanet = spState->akSummaries[0].uPlanet;
    --spState->uSummaries;
    memmove(spState->akSummaries, spState->akSummaries + 1, sizeof(Summary) * spState->uSummaries);
    EawLog("galactic summary closed %u frame %u", uBattle, GalacticClock::ModeFrame());
    Detail("galactic event story_battle_end_closed planet %s", GalacticSim::PlanetName(uPlanet));
    if (!spState->uSummaries)
    {
        GalacticClock::Release();
    }
}
