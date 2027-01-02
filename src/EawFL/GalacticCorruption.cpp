#include "EawFL/GalacticCorruption.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticAbilities.h"
#include "EawFL/GalacticAiData.h"
#include "EawFL/GalacticAutoResolve.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticPolitics.h"
#include "EawFL/GalacticProduction.h"
#include "EawFL/GalacticRandom.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticCorruption::Site;
using GalacticCorruption::Slot;
using GalacticSim::FactionOf;
using GalacticSim::HeldType;
using GalacticSim::PlanetName;
using GalacticSim::ValidPlayer;
using GalacticSim::PlayerName;

const char* const kapcTypeTags[GalacticCorruption::kTypes + 1] = {
    "CORRUPTION_NONE",           "CORRUPTION_INTIMIDATION", "CORRUPTION_PIRACY",
    "CORRUPTION_KIDNAPPING",     "CORRUPTION_RACKETEERING", "CORRUPTION_CORRUPT_MILITIA",
    "CORRUPTION_BRIBERY",        "CORRUPTION_BLACK_MARKET", "CORRUPTION_BONDED_CITIZENS"};
const char* const kapcTypeNames[GalacticCorruption::kTypes] = {
    "intimidation", "piracy", "kidnapping", "racketeering", "corrupt_militia", "bribery", "black_market",
    "bonded_citizens"};
const char* const kapcCauses[] = {"seed", "transition", "destroyed"};
const float kRemovalBaseCost = 2000.0f;
const long long kFixedScale = 1LL << 24;

struct State
{
    unsigned int uPlanets;
    unsigned int uPlayers;
    Site akSites[FocCampaign::kMaxPlanets];
    GalacticCorruption::TypeData akTypes[GalacticCorruption::kTypes];
    Object aauUpgrades[FocCampaign::kMaxPlayers][GalacticCorruption::kTypes];
    GalacticCorruption::Change akChanges[GalacticCorruption::kMaxChanges];
    unsigned int uChanges;
    unsigned int uRefused;
    unsigned int aauUses[FocCampaign::kMaxPlayers][GalacticCorruption::kTypes];
    GalacticCorruption::Offer akOffers[FocCampaign::kMaxPlayers];
    GalacticCorruption::Execution akExecutions[GalacticCorruption::kMaxExecutions];
    unsigned int uExecutions;
};

State* spState = 0;

const char* Name(int iType)
{
    return iType >= 0 && iType < GalacticCorruption::kTypes ? kapcTypeNames[iType] : "none";
}

const char* ObjectName(Object uObject)
{
    return uObject != kNone ? FocDatabase::Name(uObject) : "none";
}

Site* SiteAt(unsigned int uPlanet)
{
    return spState && uPlanet < spState->uPlanets ? &spState->akSites[uPlanet] : 0;
}

bool Active(const Site& kSite)
{
    return kSite.bIncreasing || kSite.bDecreasing;
}

bool ParseType(const char* pcText, int* piType)
{
    if (!pcText || FocNumbers::IsPlaceholder(pcText))
    {
        *piType = GalacticCorruption::kNone;
        return true;
    }
    char acWord[64];
    const char* p = FocNumbers::NextToken(pcText, " ,\t\r\n", acWord, sizeof(acWord));
    char acRest[64];
    if (!p || !acWord[0] || FocNumbers::NextToken(p, " ,\t\r\n", acRest, sizeof(acRest)) != 0)
    {
        return false;
    }
    for (int i = 0; i <= GalacticCorruption::kTypes; ++i)
    {
        if (_stricmp(acWord, kapcTypeTags[i]) == 0)
        {
            *piType = i - 1;
            return true;
        }
    }
    return false;
}

bool ParseAmount(const char* pcText, float* pfOut)
{
    if (!pcText || FocNumbers::IsPlaceholder(pcText))
    {
        *pfOut = 0.0f;
        return true;
    }
    return FocNumbers::ParseFloat(pcText, pfOut) && JsMath::Finite(*pfOut);
}

bool ParseCount(const char* pcText, unsigned int* puOut)
{
    float f = 0.0f;
    if (!ParseAmount(pcText, &f) || f < 0.0f || f != floorf(f) || f >= 4294967296.0f)
    {
        return false;
    }
    *puOut = (unsigned int)f;
    return true;
}

bool ReadTypes(const char* pcText, Object* puOut, unsigned int* puCount)
{
    *puCount = 0;
    if (!pcText || FocNumbers::IsPlaceholder(pcText))
    {
        return true;
    }
    char acName[256];
    const char* p = pcText;
    unsigned int uCut = 0;
    while ((p = FocNumbers::NextToken(p, " ,\t\r\n", acName, sizeof(acName))) != 0)
    {
        if (!acName[0])
        {
            continue;
        }
        const Object uType = FocDatabase::Find(FocDatabase::GameObjects, acName);
        if (uType == kNone)
        {
            return false;
        }
        if (*puCount < GalacticCorruption::kMaxRequired)
        {
            puOut[(*puCount)++] = uType;
        }
        else
        {
            ++uCut;
        }
    }
    if (uCut)
    {
        EawLog("galactic corruption: a requirement lists %u types past %u, cut", uCut, GalacticCorruption::kMaxRequired);
    }
    return true;
}

Object NamedObject(const char* pcText, bool* pbValid)
{
    char acName[256];
    FocNumbers::Trim(pcText ? pcText : "", acName, sizeof(acName));
    if (!acName[0])
    {
        return kNone;
    }
    const Object uObject = FocDatabase::Find(FocDatabase::GameObjects, acName);
    *pbValid = uObject != kNone;
    return uObject;
}

bool ReadSlot(Object uPlanetType, unsigned int uIndex, Slot& kSlot, const char** ppcBad)
{
    char acTag[96];
    const auto fnGet = [&](const char* pcSuffix) {
        sprintf_s(acTag, "Corruption_%u_%s", uIndex + 1, pcSuffix);
        *ppcBad = pcSuffix;
        return FocDatabase::Get(uPlanetType, acTag);
    };
    if (!ParseType(fnGet("Type"), &kSlot.iType) || !ParseType(fnGet("Required_Mission_Type"), &kSlot.iMission) ||
        !ParseAmount(fnGet("Credit_Cost"), &kSlot.fCost) || kSlot.fCost < 0.0f ||
        !ParseCount(fnGet("Required_Unit_Count"), &kSlot.uUnits) ||
        !ParseCount(fnGet("Required_Mission_Count"), &kSlot.uMissions) ||
        !ParseAmount(fnGet("Success_Credit_Bonus"), &kSlot.fBonus) ||
        !ReadTypes(fnGet("Required_Unit_Type"), kSlot.auUnits, &kSlot.uUnitTypes) ||
        !ReadTypes(fnGet("Required_Planets"), kSlot.auPlanets, &kSlot.uPlanetTypes))
    {
        return false;
    }
    char acMode[32];
    FocNumbers::Trim(fnGet("Tactical_Game_Mode") ? fnGet("Tactical_Game_Mode") : "", acMode, sizeof(acMode));
    if (acMode[0] && _stricmp(acMode, "Land") != 0 && _stricmp(acMode, "Space") != 0)
    {
        return false;
    }
    kSlot.uMode = !acMode[0] ? GalacticCorruption::kModeNone
                             : (_stricmp(acMode, "Land") == 0 ? GalacticCorruption::kModeLand
                                                              : GalacticCorruption::kModeSpace);
    bool bValid = true;
    kSlot.uTactical = NamedObject(fnGet("Success_Planet_Specific_Tactical_Upgrade"), &bValid);
    if (!bValid)
    {
        return false;
    }
    kSlot.uUnlock = NamedObject(fnGet("Success_Unlock_Unit_Type"), &bValid);
    if (!bValid)
    {
        return false;
    }
    if (kSlot.uUnlock != kNone)
    {
        const char* const pcCost = FocDatabase::Get(kSlot.uUnlock, "Build_Cost_Credits");
        if (!pcCost || !FocNumbers::ParseFloat(pcCost, &kSlot.fUnlockCost) || !(kSlot.fUnlockCost >= 0.0f))
        {
            EawLog("galactic corruption: %s Build_Cost_Credits '%s' is not a cost, the unlock cost is 0",
                   FocDatabase::Name(kSlot.uUnlock), pcCost ? pcCost : "");
            kSlot.fUnlockCost = 0.0f;
        }
    }
    return true;
}

void ReadPlanet(unsigned int uPlanet, Site& kSite)
{
    const Object uType = GalacticSim::Planet(uPlanet).uType;
    for (unsigned int i = 0; i < GalacticCorruption::kSlots; ++i)
    {
        Slot& kSlot = kSite.akSlots[i];
        memset(&kSlot, 0, sizeof(kSlot));
        kSlot.iType = GalacticCorruption::kNone;
        kSlot.iMission = GalacticCorruption::kNone;
        kSlot.uTactical = kNone;
        kSlot.uUnlock = kNone;
        const char* pcBad = "";
        if (!ReadSlot(uType, i, kSlot, &pcBad))
        {
            EawLog("galactic corruption: %s Corruption_%u_%s is not valid, the slot is skipped", PlanetName(uPlanet),
                   i + 1, pcBad);
            memset(&kSlot, 0, sizeof(kSlot));
            kSlot.iType = GalacticCorruption::kNone;
            kSlot.iMission = GalacticCorruption::kNone;
            kSlot.uTactical = kNone;
            kSlot.uUnlock = kNone;
        }
    }
    kSite.fRemovalCost = kRemovalBaseCost;
    const char* const pcCost = FocDatabase::Get(uType, "Planet_Corruption_Removal_Base_Cost");
    if (pcCost && !FocNumbers::IsPlaceholder(pcCost) && !ParseAmount(pcCost, &kSite.fRemovalCost))
    {
        EawLog("galactic corruption: %s Planet_Corruption_Removal_Base_Cost '%s' is not a cost, %g used",
               PlanetName(uPlanet), pcCost, kRemovalBaseCost);
        kSite.fRemovalCost = kRemovalBaseCost;
    }
}

void ReadUpgrades(unsigned int uPlayer)
{
    Object* const puUpgrades = spState->aauUpgrades[uPlayer];
    for (int i = 0; i < GalacticCorruption::kTypes; ++i)
    {
        puUpgrades[i] = kNone;
    }
    const Object uFaction = GalacticSim::Player(uPlayer).uFaction;
    const char* const pcList = FocDatabase::Get(uFaction, "Automatic_Planetary_Corruption_Upgrade_Type");
    if (!pcList || FocNumbers::IsPlaceholder(pcList))
    {
        return;
    }
    char acName[256];
    const char* p = pcList;
    int iIndex = 0;
    while ((p = FocNumbers::NextToken(p, " ,\t\r\n", acName, sizeof(acName))) != 0)
    {
        if (!acName[0])
        {
            continue;
        }
        if (iIndex >= GalacticCorruption::kTypes)
        {
            EawLog("galactic corruption: %s Automatic_Planetary_Corruption_Upgrade_Type has more than %d entries, "
                   "the rest ignored",
                   FocDatabase::Name(uFaction), GalacticCorruption::kTypes);
            return;
        }
        if (!FocNumbers::IsPlaceholder(acName))
        {
            puUpgrades[iIndex] = FocDatabase::Find(FocDatabase::GameObjects, acName);
            if (puUpgrades[iIndex] == kNone)
            {
                EawLog("galactic corruption: %s automatic upgrade %s is not a type, entry %d stays empty",
                       FocDatabase::Name(uFaction), acName, iIndex);
            }
        }
        ++iIndex;
    }
}

void ReadTypes()
{
    float afIncome[GalacticCorruption::kTypes + 1] = {};
    const unsigned int uValues = FocDatabase::GetFloatList(FocDatabase::TheConstants(),
                                                           "Corruption_Choice_Income_Percentage", afIncome,
                                                           GalacticCorruption::kTypes + 1);
    if (uValues != (unsigned int)GalacticCorruption::kTypes)
    {
        EawLog("galactic corruption: Corruption_Choice_Income_Percentage has %u values (%d wanted), missing ones "
               "are 0",
               uValues, GalacticCorruption::kTypes);
    }
    for (int i = 0; i < GalacticCorruption::kTypes; ++i)
    {
        spState->akTypes[i].pcName = kapcTypeNames[i];
        const float f = (unsigned int)i < uValues ? afIncome[i] : 0.0f;
        spState->akTypes[i].fIncome = JsMath::Finite(f) ? f : 0.0f;
    }
}

const Slot* Reward(unsigned int uPlanet, int iType)
{
    if (iType == GalacticCorruption::kNone)
    {
        return 0;
    }
    for (unsigned int i = 0; i < GalacticCorruption::kSlots; ++i)
    {
        if (spState->akSites[uPlanet].akSlots[i].iType == iType)
        {
            return &spState->akSites[uPlanet].akSlots[i];
        }
    }
    return 0;
}

void AddChange(unsigned int uPlanet, int iOld, int iNew, unsigned int uCause, int iBeneficiary, float fReward,
               Object uUnlock)
{
    if (spState->uChanges >= GalacticCorruption::kMaxChanges)
    {
        ++spState->uRefused;
        EawLog("galactic corruption: the change log is full (%u), %s %s -> %s refused", GalacticCorruption::kMaxChanges,
               PlanetName(uPlanet), Name(iOld), Name(iNew));
        return;
    }
    GalacticCorruption::Change& kChange = spState->akChanges[spState->uChanges++];
    kChange.uFrame = GalacticClock::ModeFrame();
    kChange.uPlanet = uPlanet;
    kChange.iOld = iOld;
    kChange.iNew = iNew;
    kChange.uCause = uCause;
    kChange.iBeneficiary = iBeneficiary;
    kChange.fReward = fReward;
    kChange.uUnlock = uUnlock;
}

bool Grants(unsigned int uPlanet, int iPlayer, Object uType)
{
    const Site& kSite = spState->akSites[uPlanet];
    return kSite.uGrant != kNone && kSite.uGrant == uType && kSite.iGrantTo == iPlayer;
}

bool FirstGrant(unsigned int uPlanet, int iPlayer)
{
    const Object uType = spState->akSites[uPlanet].uGrant;
    unsigned int uFirst = 0;
    while (uFirst < uPlanet && !Grants(uFirst, iPlayer, uType))
    {
        ++uFirst;
    }
    return uFirst == uPlanet && Grants(uPlanet, iPlayer, uType);
}

void SetGrant(unsigned int uPlanet, int iPlayer, Object uType)
{
    Site& kSite = spState->akSites[uPlanet];
    const int iOldPlayer = kSite.iGrantTo;
    const Object uOld = kSite.uGrant;
    const bool bNew = uType != kNone && !GalacticCorruption::BuildUnlocked(iPlayer, uType);
    kSite.iGrantTo = iPlayer;
    kSite.uGrant = uType;
    if (bNew)
    {
        EawLog("galactic corruption unlock %s add %s", PlayerName(iPlayer), FocDatabase::Name(uType));
    }
    if (uOld != kNone && !GalacticCorruption::BuildUnlocked(iOldPlayer, uOld))
    {
        EawLog("galactic corruption unlock %s remove %s", PlayerName(iOldPlayer), FocDatabase::Name(uOld));
    }
}

int FirstBeneficiary()
{
    for (unsigned int i = 0; i < spState->uPlayers; ++i)
    {
        if (GalacticCorruption::Benefits((int)i))
        {
            return (int)i;
        }
    }
    return -1;
}

void RemoveStructure(unsigned int uObject, unsigned int uPlanet)
{
    GalacticSim::SimObject& kObject = GalacticSim::EditObject(uObject);
    GalacticSim::Retire(uObject);
    GalacticSim::DropLayout(uObject);
    if (kObject.uKind == FocCampaign::kForceGroundStructure)
    {
        GalacticSim::RefreshGroundBase(uPlanet);
    }
    EawLog("galactic corruption revolt remove %u %s owner %s planet %s", uObject, FocDatabase::Name(kObject.uType),
           PlayerName(kObject.iOwner), PlanetName(uPlanet));
}

bool LandedAt(const GalacticSim::SimObject& kObject, unsigned int uPlanet)
{
    return kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uFleet == GalacticFleets::kNoFleet &&
           kObject.uKind == FocCampaign::kForceGarrison;
}

void ClearSite(unsigned int uPlanet)
{
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uFleet == GalacticFleets::kNoFleet &&
            (kObject.uKind == FocCampaign::kForceGroundStructure ||
             kObject.uKind == FocCampaign::kForceOrbitalStructure))
        {
            RemoveStructure(i, uPlanet);
        }
    }
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    if (kPlanet.uStation != kNone || kPlanet.iStationLevel != 0)
    {
        EawLog("galactic corruption revolt station %s %s level %d cleared", PlanetName(uPlanet),
               ObjectName(kPlanet.uStation), kPlanet.iStationLevel);
        kPlanet.uStation = kNone;
        kPlanet.iStationLevel = 0;
        kPlanet.iStationOwner = -1;
        GalacticSim::OwnerChanged();
    }
}

void RetreatForces(unsigned int uPlanet)
{
    unsigned int auOrbit[GalacticFleets::kMaxFleets];
    const unsigned int uOrbit =
        GalacticFleets::OrbitOrder(uPlanet, auOrbit, (unsigned int)(sizeof(auOrbit) / sizeof(auOrbit[0])));
    int aiOwners[FocCampaign::kMaxPlayers];
    unsigned int uOwners = 0;
    const auto fnNote = [&](int iOwner) {
        if (iOwner < 0)
        {
            return;
        }
        for (unsigned int i = 0; i < uOwners; ++i)
        {
            if (aiOwners[i] == iOwner)
            {
                return;
            }
        }
        if (uOwners < FocCampaign::kMaxPlayers)
        {
            aiOwners[uOwners++] = iOwner;
        }
    };
    for (unsigned int f = 0; f < uOrbit; ++f)
    {
        fnNote(GalacticFleets::At(auOrbit[f]).iOwner);
    }
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        if (LandedAt(GalacticSim::ObjectAt(i), uPlanet))
        {
            fnNote(GalacticSim::ObjectAt(i).iOwner);
        }
    }
    for (unsigned int o = 0; o < uOwners; ++o)
    {
        const int iOwner = aiOwners[o];
        int iLifted = -1;
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            if (!LandedAt(GalacticSim::ObjectAt(i), uPlanet) || GalacticSim::ObjectAt(i).iOwner != iOwner)
            {
                continue;
            }
            if (iLifted < 0)
            {
                iLifted = GalacticFleets::Create(iOwner, uPlanet, 0);
            }
            if (iLifted < 0)
            {
                break;
            }
            GalacticFleets::LiftOff(i, (unsigned int)iLifted);
        }
        if (iLifted >= 0 && GalacticFleets::At((unsigned int)iLifted).uMembers > 0)
        {
            const int iTo = GalacticFleets::RetreatDestination(uPlanet, iOwner, true);
            GalacticFleets::Retreat((unsigned int)iLifted, iTo >= 0 ? (unsigned int)iTo : GalacticFleets::kNoPlanet);
        }
        const int iTo = GalacticFleets::RetreatDestination(uPlanet, iOwner, false);
        for (unsigned int f = uOrbit; f-- > 0;)
        {
            const GalacticFleets::Fleet& kFleet = GalacticFleets::At(auOrbit[f]);
            if (!kFleet.bAlive || kFleet.iOwner != iOwner || kFleet.bOnLeg || kFleet.uPlanet != uPlanet)
            {
                continue;
            }
            if (iTo < 0 || (unsigned int)iTo == uPlanet)
            {
                EawLog("galactic corruption revolt %s fleet %u of %s stays: no retreat destination",
                       PlanetName(uPlanet), auOrbit[f], PlayerName(iOwner));
                continue;
            }
            GalacticFleets::Retreat(auOrbit[f], (unsigned int)iTo);
        }
    }
}

void Revolt(unsigned int uPlanet)
{
    EawLog("galactic corruption revolt %s owner %s frame %u", PlanetName(uPlanet),
           PlayerName(GalacticSim::Planet(uPlanet).iOwner), GalacticClock::ModeFrame());
    ClearSite(uPlanet);
    RetreatForces(uPlanet);
    const int iNeutral = GalacticPolitics::NeutralPlayer();
    if (iNeutral < 0 || GalacticSim::Planet(uPlanet).bDestroyed)
    {
        return;
    }
    GalacticPolitics::ForceOwner(uPlanet, iNeutral, 1.0f);
}

void Complete(unsigned int uPlanet, int iOld, int iNext, int iRecipient, bool bRevolt, unsigned int uCause)
{
    Site& kSite = spState->akSites[uPlanet];
    kSite.iCurrent = iNext;
    EawLog("galactic corruption complete %s %s -> %s %s frame %u", PlanetName(uPlanet), Name(iOld), Name(iNext),
           kapcCauses[uCause], GalacticClock::ModeFrame());
    for (unsigned int p = 0; p < spState->uPlayers; ++p)
    {
        const Object uAdded = iNext != GalacticCorruption::kNone ? spState->aauUpgrades[p][iNext] : kNone;
        const Object uRemoved = iOld != GalacticCorruption::kNone ? spState->aauUpgrades[p][iOld] : kNone;
        if (uAdded != kNone)
        {
            EawLog("galactic corruption upgrade %s %s add %s", PlanetName(uPlanet), PlayerName((int)p),
                   FocDatabase::Name(uAdded));
        }
        if (uRemoved != kNone)
        {
            EawLog("galactic corruption upgrade %s %s remove %s", PlanetName(uPlanet), PlayerName((int)p),
                   FocDatabase::Name(uRemoved));
        }
    }
    const int iBeneficiary = uCause == GalacticCorruption::kCauseSeed ? iRecipient : FirstBeneficiary();
    float fReward = 0.0f;
    Object uUnlock = kNone;
    if (iBeneficiary >= 0 && (unsigned int)iBeneficiary < spState->uPlayers)
    {
        const Slot* const pAdded = Reward(uPlanet, iNext);
        if (pAdded && pAdded->fBonus > 0.0f)
        {
            const float fBefore = GalacticSim::Player((unsigned int)iBeneficiary).fCredits;
            GalacticEconomy::AdjustCredits(iBeneficiary, pAdded->fBonus);
            fReward = GalacticSim::Player((unsigned int)iBeneficiary).fCredits - fBefore;
            EawLog("galactic corruption reward %s %s %.9g credits %.9g", PlanetName(uPlanet),
                   PlayerName(iBeneficiary), pAdded->fBonus, GalacticSim::Player((unsigned int)iBeneficiary).fCredits);
        }
        if (pAdded && pAdded->uTactical != kNone)
        {
            EawLog("galactic corruption tactical upgrade %s %s %s held for tactical battles only", PlanetName(uPlanet),
                   PlayerName(iBeneficiary), FocDatabase::Name(pAdded->uTactical));
        }
        if (pAdded && pAdded->uUnlock != kNone && pAdded->fUnlockCost > 0.0f)
        {
            uUnlock = pAdded->uUnlock;
        }
    }
    SetGrant(uPlanet, iBeneficiary, uUnlock);
    if (iOld == GalacticCorruption::kIntimidation || iNext == GalacticCorruption::kIntimidation)
    {
        GalacticProduction::RefreshTechPrice(uPlanet, false, false);
    }
    AddChange(uPlanet, iOld, iNext, uCause, iBeneficiary, fReward, uUnlock);
    if (bRevolt && iOld == GalacticCorruption::kCorruptMilitia && iNext == GalacticCorruption::kNone)
    {
        Revolt(uPlanet);
    }
}

bool StartTransition(unsigned int uPlanet, int iTarget, float fSeconds)
{
    Site* const pSite = SiteAt(uPlanet);
    if (!pSite || GalacticSim::Planet(uPlanet).bDestroyed)
    {
        return false;
    }
    Site& kSite = *pSite;
    if (iTarget < GalacticCorruption::kNone || iTarget >= GalacticCorruption::kTypes || !(fSeconds >= 0.0f) ||
        fSeconds > 1.0e9f)
    {
        EawLog("galactic corruption begin %s %s refused: %.9g s is not a duration", PlanetName(uPlanet), Name(iTarget),
               fSeconds);
        return false;
    }
    const bool bIncreasing = iTarget != GalacticCorruption::kNone;
    if (Active(kSite) ||
        (bIncreasing ? kSite.iCurrent != GalacticCorruption::kNone : kSite.iCurrent == GalacticCorruption::kNone))
    {
        EawLog("galactic corruption begin %s %s refused: %s, current %s", PlanetName(uPlanet), Name(iTarget),
               Active(kSite) ? "a transition is active" : "the current type does not allow it", Name(kSite.iCurrent));
        return false;
    }
    const double dSeconds = !bIncreasing && fSeconds == 0.0f ? 0.1 : (double)fSeconds;
    const long long iRaw = (long long)floor(dSeconds * (double)kFixedScale + 0.5);
    const long long iFrames = (iRaw / kFixedScale) * (long long)GalacticClock::kLogicFps +
                              (iRaw % kFixedScale) * (long long)GalacticClock::kLogicFps / kFixedScale;
    const unsigned int uNow = GalacticClock::ModeFrame();
    if (iFrames > (long long)(0xFFFFFFFFu - uNow))
    {
        EawLog("galactic corruption begin %s %s refused: the deadline overflows", PlanetName(uPlanet), Name(iTarget));
        return false;
    }
    kSite.iTarget = iTarget;
    kSite.bIncreasing = bIncreasing;
    kSite.bDecreasing = !bIncreasing;
    kSite.uStart = uNow;
    kSite.uEnd = uNow + (unsigned int)iFrames;
    EawLog("galactic corruption begin %s %s -> %s frames %u to %u", PlanetName(uPlanet), Name(kSite.iCurrent),
           Name(iTarget), kSite.uStart, kSite.uEnd);
    GalacticSim::Emit("corruption");
    return true;
}
}

bool GalacticCorruption::Begin()
{
    End();
    spState = (State*)EawAlloc(sizeof(State));
    if (!spState)
    {
        EawLog("galactic corruption: out of memory for the corruption table (%u bytes)", (unsigned int)sizeof(State));
        return false;
    }
    memset(spState, 0, sizeof(State));
    spState->uPlanets = GalacticSim::Planets();
    spState->uPlayers = GalacticSim::Players();
    ReadTypes();
    for (unsigned int p = 0; p < spState->uPlayers; ++p)
    {
        ReadUpgrades(p);
    }
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        Site& kSite = spState->akSites[i];
        kSite.iCurrent = kNone;
        kSite.iTarget = kNone;
        kSite.iSiphonTo = -1;
        kSite.uSiphonType = FocDatabase::kNone;
        kSite.iGrantTo = -1;
        kSite.uGrant = FocDatabase::kNone;
        if (!GalacticSim::Planet(i).bBackground)
        {
            ReadPlanet(i, kSite);
        }
    }
    unsigned int uSeeded = 0;
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        const int iSeed = GalacticSim::Start().akPlanets[i].iCorruption;
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(i);
        if (iSeed == kNone || kPlanet.bBackground)
        {
            continue;
        }
        if (iSeed < kNone || iSeed >= kTypes || kPlanet.bDestroyed)
        {
            EawLog("galactic corruption: start corruption %d at %s is refused (%s)", iSeed, PlanetName(i),
                   kPlanet.bDestroyed ? "destroyed planet" : "not a type");
            continue;
        }
        Complete(i, kNone, iSeed, kPlanet.iOwner, false, kCauseSeed);
        spState->akSites[i].uLastChange = 0;
        ++uSeeded;
    }
    EawLog("galactic corruption begin: planets %u seeded %u table %u bytes", spState->uPlanets, uSeeded,
           (unsigned int)sizeof(State));
    return true;
}

void GalacticCorruption::End()
{
    if (!spState)
    {
        return;
    }
    EawFree(spState);
    spState = 0;
}

void GalacticCorruption::Service()
{
    if (!spState)
    {
        return;
    }
    const unsigned int uNow = GalacticClock::ModeFrame();
    for (unsigned int i = 0; i < spState->uPlanets; ++i)
    {
        Site& kSite = spState->akSites[i];
        if (!Active(kSite) || kSite.uEnd > uNow)
        {
            continue;
        }
        const int iOld = kSite.iCurrent;
        const int iNext = kSite.iTarget;
        kSite.iTarget = kNone;
        kSite.bIncreasing = false;
        kSite.bDecreasing = false;
        kSite.uStart = 0;
        kSite.uEnd = 0;
        kSite.uLastChange = uNow;
        Complete(i, iOld, iNext, -1, true, kCauseTransition);
        GalacticSim::Emit("corruption");
    }
}

int GalacticCorruption::Current(unsigned int uPlanet)
{
    const Site* const pSite = SiteAt(uPlanet);
    return pSite ? pSite->iCurrent : kNone;
}

int GalacticCorruption::Target(unsigned int uPlanet)
{
    const Site* const pSite = SiteAt(uPlanet);
    return pSite && Active(*pSite) ? pSite->iTarget : kNone;
}

bool GalacticCorruption::Corrupted(unsigned int uPlanet)
{
    return Current(uPlanet) != kNone;
}

bool GalacticCorruption::Transitioning(unsigned int uPlanet)
{
    const Site* const pSite = SiteAt(uPlanet);
    return pSite && Active(*pSite);
}

float GalacticCorruption::Progress(unsigned int uPlanet)
{
    const Site* const pSite = SiteAt(uPlanet);
    if (!pSite || !Active(*pSite) || pSite->uEnd <= pSite->uStart)
    {
        return 1.0f;
    }
    const unsigned int uNow = GalacticClock::ModeFrame();
    if (uNow <= pSite->uStart)
    {
        return 0.0f;
    }
    const float f = (float)(uNow - pSite->uStart) / (float)(pSite->uEnd - pSite->uStart);
    return f < 1.0f ? f : 1.0f;
}

const GalacticCorruption::Site* GalacticCorruption::SiteOf(unsigned int uPlanet)
{
    return SiteAt(uPlanet);
}

bool GalacticCorruption::BeginCorruption(unsigned int uPlanet, int iType, float fSeconds)
{
    if (iType == kNone)
    {
        return false;
    }
    return StartTransition(uPlanet, iType, fSeconds);
}

bool GalacticCorruption::BeginRemoval(unsigned int uPlanet, float fSeconds)
{
    return StartTransition(uPlanet, kNone, fSeconds);
}

void GalacticCorruption::Abort(unsigned int uPlanet)
{
    Site* const pSite = SiteAt(uPlanet);
    if (!pSite)
    {
        return;
    }
    if (Active(*pSite))
    {
        EawLog("galactic corruption abort %s %s -> %s frame %u", PlanetName(uPlanet), Name(pSite->iCurrent),
               Name(pSite->iTarget), GalacticClock::ModeFrame());
    }
    pSite->iTarget = kNone;
    pSite->bIncreasing = false;
    pSite->bDecreasing = false;
    pSite->uStart = 0;
    pSite->uEnd = 0;
}

void GalacticCorruption::Ruin(unsigned int uPlanet)
{
    Site* const pSite = SiteAt(uPlanet);
    if (!pSite)
    {
        return;
    }
    const int iOld = pSite->iCurrent;
    Abort(uPlanet);
    pSite->uLastChange = GalacticClock::ModeFrame();
    if (iOld != kNone)
    {
        Complete(uPlanet, iOld, kNone, -1, false, kCauseDestroyed);
    }
}

void GalacticCorruption::CaptureCorruption(unsigned int uPlanet, int iOldOwner, int iNewOwner)
{
    Site* const pSite = SiteAt(uPlanet);
    if (!pSite)
    {
        return;
    }
    if (pSite->iSiphonTo >= 0 && pSite->iSiphonTo == iNewOwner)
    {
        EawLog("galactic corruption siphon %s to %s ends: the recipient owns the planet", PlanetName(uPlanet),
               PlayerName(iNewOwner));
        ClearSiphon(uPlanet);
    }
    const bool bBefore = Benefits(iOldOwner);
    const bool bAfter = Benefits(iNewOwner);
    if (!bBefore && bAfter && !pSite->bIncreasing)
    {
        Abort(uPlanet);
        if (pSite->iCurrent == kNone)
        {
            StartTransition(uPlanet, kRacketeering, 10.0f);
        }
    }
    else if (bBefore && !bAfter)
    {
        Abort(uPlanet);
        if (pSite->iCurrent != kNone)
        {
            StartTransition(uPlanet, kNone, 10.0f);
        }
    }
}

bool GalacticCorruption::Benefits(int iPlayer)
{
    if (iPlayer < 0 || (unsigned int)iPlayer >= GalacticSim::Players())
    {
        return false;
    }
    const Object uFaction = GalacticSim::Player((unsigned int)iPlayer).uFaction;
    return uFaction != kNone && FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false);
}

bool GalacticCorruption::BuildUnlocked(int iPlayer, Object uType)
{
    for (unsigned int i = 0; spState && i < spState->uPlanets; ++i)
    {
        if (Grants(i, iPlayer, uType))
        {
            return true;
        }
    }
    return false;
}

Object GalacticCorruption::AutomaticUpgrade(unsigned int uPlanet, int iPlayer)
{
    const int iType = Current(uPlanet);
    if (!spState || iType == kNone || iPlayer < 0 || (unsigned int)iPlayer >= spState->uPlayers)
    {
        return kNone;
    }
    return spState->aauUpgrades[iPlayer][iType];
}

bool GalacticCorruption::ConsumedAsPrerequisite(Object uType)
{
    return uType != kNone && FocDatabase::GetBool(uType, "Destroy_When_Used_As_Corruption_Prereq", true);
}

void GalacticCorruption::AddPiracy(unsigned int uPlanet, float fCredits)
{
    Site* const pSite = SiteAt(uPlanet);
    if (!pSite || !(fCredits > 0.0f))
    {
        return;
    }
    const float fPool = JsMath::Fround(pSite->fPiracy + fCredits);
    if (!JsMath::Finite(fPool))
    {
        EawLog("galactic piracy refused %s: the pool would not be a finite sum", PlanetName(uPlanet));
        return;
    }
    pSite->fPiracy = fPool;
}

float GalacticCorruption::TakePiracy(unsigned int uPlanet)
{
    Site* const pSite = SiteAt(uPlanet);
    if (!pSite)
    {
        return 0.0f;
    }
    const float f = pSite->fPiracy;
    pSite->fPiracy = 0.0f;
    return f;
}

int GalacticCorruption::SiphonTo(unsigned int uPlanet)
{
    const Site* const pSite = SiteAt(uPlanet);
    return pSite ? pSite->iSiphonTo : -1;
}

void GalacticCorruption::SetSiphon(unsigned int uPlanet, int iPlayer, unsigned int uActor, float fFraction,
                                   unsigned int uEnd)
{
    Site* const pSite = SiteAt(uPlanet);
    if (pSite)
    {
        pSite->iSiphonTo = iPlayer;
        pSite->uSiphonType =
            uActor < GalacticSim::Objects() ? HeldType(GalacticSim::ObjectAt(uActor)) : FocDatabase::kNone;
        pSite->fSiphonFraction = fFraction;
        pSite->uSiphonEnd = uEnd;
        pSite->fSiphoned = 0.0f;
    }
}

void GalacticCorruption::StoreSiphoned(unsigned int uPlanet, float fCredits)
{
    Site* const pSite = SiteAt(uPlanet);
    if (pSite)
    {
        pSite->fSiphoned = fCredits;
    }
}

void GalacticCorruption::ClearSiphon(unsigned int uPlanet)
{
    SetSiphon(uPlanet, -1, kNoActor, 0.0f, 0);
}

const GalacticCorruption::TypeData& GalacticCorruption::Type(int iType)
{
    static const TypeData kEmpty = {"none", 0.0f};
    return spState && iType >= 0 && iType < kTypes ? spState->akTypes[iType] : kEmpty;
}

const char* GalacticCorruption::TypeName(int iType)
{
    return Name(iType);
}

const GalacticCorruption::Slot* GalacticCorruption::SlotOf(unsigned int uPlanet, unsigned int uSlot)
{
    const Site* const pSite = SiteAt(uPlanet);
    return pSite && uSlot < kSlots ? &pSite->akSlots[uSlot] : 0;
}

unsigned int GalacticCorruption::Changes()
{
    return spState ? spState->uChanges : 0;
}

const GalacticCorruption::Change& GalacticCorruption::ChangeAt(unsigned int uIndex)
{
    return spState->akChanges[uIndex];
}

unsigned int GalacticCorruption::Refused()
{
    return spState ? spState->uRefused : 0;
}

unsigned int GalacticCorruption::UnlockCount(int iPlayer)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; spState && i < spState->uPlanets; ++i)
    {
        uCount += FirstGrant(i, iPlayer) ? 1u : 0u;
    }
    return uCount;
}

Object GalacticCorruption::UnlockAt(int iPlayer, unsigned int uIndex)
{
    for (unsigned int i = 0; spState && i < spState->uPlanets; ++i)
    {
        if (FirstGrant(i, iPlayer) && uIndex-- == 0)
        {
            return spState->akSites[i].uGrant;
        }
    }
    return kNone;
}

namespace
{
using GalacticCorruption::Check;
using GalacticCorruption::OfferRow;

const unsigned int kMaxCandidates = 256;

struct Candidate
{
    unsigned int uObject;
    unsigned int uHeld;
    unsigned int uWeight;
};

bool Listed(const Object* puTypes, unsigned int uTypes, Object uType)
{
    for (unsigned int i = 0; uType != kNone && i < uTypes; ++i)
    {
        if (puTypes[i] == uType)
        {
            return true;
        }
    }
    return false;
}

bool OnLeg(const GalacticSim::SimObject& kObject)
{
    return kObject.uFleet != GalacticFleets::kNoFleet && GalacticFleets::At(kObject.uFleet).bOnLeg;
}

unsigned int Holds(const GalacticSim::SimObject& kObject, const Object* puTypes, unsigned int uTypes, bool bCounted)
{
    const Object uHeld = HeldType(kObject);
    const auto fnCounts = [&](Object uType) {
        return Listed(puTypes, uTypes, uType) && !(bCounted && GalacticCorruption::ConsumedAsPrerequisite(uType) &&
                                                   OnLeg(kObject));
    };
    unsigned int uFighters = 0;
    GalacticTypes::ForEachListItem(uHeld, "Squadron_Units", [&](const char* pcName) {
        uFighters += fnCounts(FocDatabase::Find(FocDatabase::GameObjects, pcName)) ? 1u : 0u;
        return true;
    });
    bool bWhole = fnCounts(uHeld) || fnCounts(kObject.uType);
    GalacticTypes::ForEachListItem(uHeld, "Company_Units", [&](const char* pcName) {
        bWhole = bWhole || fnCounts(FocDatabase::Find(FocDatabase::GameObjects, pcName));
        return !bWhole;
    });
    return uFighters + (bWhole ? 1u : 0u);
}

unsigned int UnitCount(const Object* puTypes, unsigned int uTypes, int iPlayer)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.iOwner == iPlayer)
        {
            uCount += Holds(kObject, puTypes, uTypes, true);
        }
    }
    return uCount;
}

Object Representative(const Object* puTypes, unsigned int uTypes)
{
    for (unsigned int t = 0; t < uTypes; ++t)
    {
        for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.bAlive && Holds(kObject, &puTypes[t], 1, false))
            {
                return puTypes[t];
            }
        }
    }
    return uTypes ? puTypes[0] : kNone;
}

bool PlanetTypePresent(Object uType, int iOwner)
{
    for (unsigned int p = 0; p < GalacticSim::Planets(); ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.uType == uType && (iOwner < 0 || kPlanet.iOwner == iOwner))
        {
            return true;
        }
    }
    return false;
}

unsigned int NonSquadronMembers(unsigned int uFleet)
{
    unsigned int uCount = 0;
    for (unsigned int o = GalacticFleets::First(uFleet); o != GalacticFleets::kNoFleet; o = GalacticFleets::Next(o))
    {
        const Object uType = GalacticSim::ObjectAt(o).uType;
        unsigned int uLeaves = 0;
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", [&](const char*) {
            ++uLeaves;
            return true;
        });
        uCount += uLeaves ? uLeaves : 1u;
    }
    return uCount;
}

bool Reject(int iPlayer, unsigned int uActor, unsigned int uPlanet, const char* pcWhat, const char* pcWhy)
{
    EawLog("galactic corruption %s refused %s actor %u at %s: %s", pcWhat, PlayerName(iPlayer), uActor,
           uPlanet < GalacticSim::Planets() ? PlanetName(uPlanet) : "?", pcWhy);
    return false;
}

void Record(int iPlayer, unsigned int uActor, Object uActorType, unsigned int uPlanet, bool bRemoval, int iChoice,
            int iType, float fPrice, unsigned int uConsumed, const char* pcResult)
{
    if (spState->uExecutions >= GalacticCorruption::kMaxExecutions)
    {
        EawLog("galactic corruption: the execution log is full (%u), %s at %s not recorded",
               GalacticCorruption::kMaxExecutions, pcResult, PlanetName(uPlanet));
        return;
    }
    GalacticCorruption::Execution& k = spState->akExecutions[spState->uExecutions++];
    k.uFrame = GalacticClock::ModeFrame();
    k.iPlayer = iPlayer;
    k.uActor = uActor;
    k.uActorType = uActorType;
    k.uPlanet = uPlanet;
    k.bRemoval = bRemoval;
    k.iChoice = iChoice;
    k.iType = iType;
    k.fPrice = fPrice;
    k.fCredits = ValidPlayer(iPlayer) ? GalacticSim::Player((unsigned int)iPlayer).fCredits : 0.0f;
    k.uConsumed = uConsumed;
    k.pcResult = pcResult;
}

bool ConsumePrerequisites(const Slot& kSlot, int iPlayer, unsigned int uActor, unsigned int uPlanet,
                          unsigned int* puConsumed)
{
    *puConsumed = 0;
    const Object uType = Representative(kSlot.auUnits, kSlot.uUnitTypes);
    if (uType == kNone || !kSlot.uUnits)
    {
        return true;
    }
    const bool bConsume = GalacticCorruption::ConsumedAsPrerequisite(uType);
    const bool bNamed = GalacticAutoResolve::NamedHero(uType);
    Candidate akCandidates[kMaxCandidates];
    unsigned int uCandidates = 0;
    unsigned int uHeld = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        const unsigned int uHolds = kObject.bAlive && kObject.iOwner == iPlayer && i != uActor
                                        ? Holds(kObject, &uType, 1, true)
                                        : 0u;
        if (!uHolds)
        {
            continue;
        }
        if (uCandidates >= kMaxCandidates)
        {
            EawLog("galactic corruption: more than %u prerequisite holders of %s, the rest skipped", kMaxCandidates,
                   FocDatabase::Name(uType));
            break;
        }
        akCandidates[uCandidates++] = {i, uHolds, 0u};
        uHeld += uHolds;
    }
    if (!bConsume || !uCandidates)
    {
        return true;
    }
    if (bNamed && uCandidates != 1)
    {
        EawLog("galactic corruption: named prerequisite %s has %u holders", FocDatabase::Name(uType), uCandidates);
        return false;
    }
    if (!bNamed)
    {
        for (unsigned int c = 0; c < uCandidates; ++c)
        {
            akCandidates[c].uWeight = GalacticRandom::Index(32768u);
        }
        for (unsigned int c = 1; c < uCandidates; ++c)
        {
            const Candidate k = akCandidates[c];
            unsigned int j = c;
            while (j > 0 && (akCandidates[j - 1].uWeight < k.uWeight ||
                             (akCandidates[j - 1].uWeight == k.uWeight && akCandidates[j - 1].uObject < k.uObject)))
            {
                akCandidates[j] = akCandidates[j - 1];
                --j;
            }
            akCandidates[j] = k;
        }
    }
    const unsigned int uNeed = kSlot.uUnits < uHeld ? kSlot.uUnits : uHeld;
    for (unsigned int c = 0; c < uCandidates && *puConsumed < uNeed; ++c)
    {
        *puConsumed += akCandidates[c].uHeld;
        GalacticAbilities::Consume(akCandidates[c].uObject, uPlanet, 0.0f, -1, bNamed);
    }
    return true;
}

void LogOffer(const GalacticCorruption::Offer& kOffer, int iPlayer)
{
    char acRows[512];
    size_t uUsed = 0;
    acRows[0] = 0;
    for (unsigned int r = 0; r < kOffer.uRows && uUsed < sizeof(acRows); ++r)
    {
        Check k;
        GalacticCorruption::Evaluate(iPlayer, kOffer.uPlanet, kOffer.akRows[r], &k);
        const int iWritten = snprintf(acRows + uUsed, sizeof(acRows) - uUsed, " [%u %s %.9g %s]", kOffer.akRows[r].uSlot,
                                      Name(kOffer.akRows[r].iType), kOffer.akRows[r].fPrice,
                                      k.bEnabled ? "enabled" : k.pcReason);
        uUsed += iWritten > 0 ? (size_t)iWritten : 0;
    }
    EawLog("galactic corruption offer %u %s actor %u %s %s rows %u:%s", kOffer.uSerial, PlayerName(iPlayer),
           kOffer.uActor, ObjectName(kOffer.uActorType), PlanetName(kOffer.uPlanet), kOffer.uRows, acRows);
}

float GetAiScoreForCorruptionType(int iPlayer, int iType)
{
    const float fShare = 1.0f / (float)(GalacticCorruption::Uses(iPlayer, iType) + 1);
    switch (iType)
    {
    case GalacticCorruption::kIntimidation:
        return fShare + fShare;
    case GalacticCorruption::kPiracy:
        return fShare + 1.0f;
    case GalacticCorruption::kKidnapping:
    case GalacticCorruption::kBondedCitizens:
        return 0.75f;
    case GalacticCorruption::kRacketeering:
        return 1.5f;
    case GalacticCorruption::kCorruptMilitia:
        return fShare + 0.5f;
    case GalacticCorruption::kBribery:
        return 0.25f;
    case GalacticCorruption::kBlackMarket:
        return 2.5f;
    default:
        return 0.0f;
    }
}
}

unsigned int GalacticCorruption::Uses(int iPlayer, int iType)
{
    return ValidPlayer(iPlayer) && iType >= 0 && iType < kTypes ? spState->aauUses[iPlayer][iType] : 0;
}

bool GalacticCorruption::Evaluate(int iPlayer, unsigned int uPlanet, const OfferRow& kRow, Check* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    pOut->uUnitIcon = kNone;
    pOut->uPlanetType = kNone;
    pOut->pcReason = "no such slot";
    const Slot* const pSlot = SlotOf(uPlanet, kRow.uSlot);
    if (!ValidPlayer(iPlayer) || !pSlot || pSlot->iType != kRow.iType)
    {
        return false;
    }
    const Slot& kSlot = *pSlot;
    pOut->bCredits = GalacticSim::Player((unsigned int)iPlayer).fCredits >= kRow.fPrice;
    pOut->bMissionShown = kSlot.iMission != kNone && kSlot.uMissions > 0;
    pOut->uNeedMissions = kSlot.uMissions;
    pOut->uHaveMissions = kSlot.iMission != kNone ? Uses(iPlayer, kSlot.iMission) : 0;
    pOut->bMissions = kSlot.iMission == kNone || pOut->uHaveMissions >= kSlot.uMissions;
    pOut->bUnitShown = kSlot.uUnitTypes > 0;
    pOut->uNeedUnits = kSlot.uUnits;
    pOut->uHaveUnits = kSlot.uUnitTypes ? UnitCount(kSlot.auUnits, kSlot.uUnitTypes, iPlayer) : 0;
    pOut->uUnitIcon = Representative(kSlot.auUnits, kSlot.uUnitTypes);
    pOut->bUnits = !kSlot.uUnits || !kSlot.uUnitTypes || pOut->uHaveUnits >= kSlot.uUnits;
    Object auPresent[kMaxRequired];
    unsigned int uPresent = 0;
    for (unsigned int i = 0; i < kSlot.uPlanetTypes; ++i)
    {
        if (PlanetTypePresent(kSlot.auPlanets[i], -1))
        {
            auPresent[uPresent++] = kSlot.auPlanets[i];
        }
    }
    const unsigned int uGroups = (pOut->bMissionShown ? 1u : 0u) + (pOut->bUnitShown ? 1u : 0u);
    pOut->bPlanetShown = uGroups < 2 && uPresent > 0;
    pOut->uPlanetType = uPresent ? auPresent[0] : kNone;
    pOut->bPlanets = !pOut->bPlanetShown;
    for (unsigned int i = 0; !pOut->bPlanets && i < uPresent; ++i)
    {
        pOut->bPlanets = PlanetTypePresent(auPresent[i], iPlayer);
    }
    pOut->bEnabled = pOut->bCredits && pOut->bMissions && pOut->bUnits && pOut->bPlanets;
    pOut->pcReason = !pOut->bCredits ? "credits" : !pOut->bMissions ? "missions" : !pOut->bUnits ? "units"
                                                                 : !pOut->bPlanets ? "planets" : "";
    return true;
}

bool GalacticCorruption::PrepareCorruption(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "prepare";
    const Site* const pSite = SiteAt(uPlanet);
    if (!pSite || !ValidPlayer(iSender) || uActor >= GalacticSim::Objects() || !GalacticSim::ObjectAt(uActor).bAlive ||
        GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such planet or live actor of the sender");
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const GalacticSim::SimObject& kActor = GalacticSim::ObjectAt(uActor);
    const Object uActorType = HeldType(kActor);
    if (kPlanet.bBackground || kPlanet.bDestroyed)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the planet is destroyed");
    }
    if (pSite->iCurrent != kNone || Active(*pSite))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the planet is corrupted or in transition");
    }
    if (!FocDatabase::GetBool(kPlanet.uType, "Planet_Retains_Residual_Influence", true))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the planet keeps no residual influence");
    }
    if (!GalacticAbilities::ProfileOf(uActorType, GalacticAbilities::kCorrupt))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated corruption ability");
    }
    const Object uOwnerFaction = FactionOf(kPlanet.iOwner);
    if (uOwnerFaction == kNone || FocDatabase::GetBool(uOwnerFaction, "Is_Neutral", false) || kPlanet.iOwner == iSender ||
        GalacticTypes::Allied(FactionOf(iSender), uOwnerFaction))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the owner is neutral, own or allied");
    }
    if (kActor.uFleet != GalacticFleets::kNoFleet && NonSquadronMembers(kActor.uFleet) > 1)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the actor's fleet holds more than one non-squadron unit");
    }
    Offer kOffer;
    memset(&kOffer, 0, sizeof(kOffer));
    for (unsigned int i = 0; i < kSlots; ++i)
    {
        if (pSite->akSlots[i].iType != kNone)
        {
            OfferRow& kRow = kOffer.akRows[kOffer.uRows++];
            kRow.uSlot = i;
            kRow.iType = pSite->akSlots[i].iType;
            kRow.fPrice = pSite->akSlots[i].fCost;
        }
    }
    if (!kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the planet has no corruption choice");
    }
    kOffer.bOpen = true;
    kOffer.uFrame = GalacticClock::ModeFrame();
    kOffer.uActor = uActor;
    kOffer.uActorSerial = kActor.uSerial;
    kOffer.uActorType = uActorType;
    kOffer.uPlanet = uPlanet;
    if (!GalacticAiData::HumanSeat(iSender))
    {
        float afWeights[kSlots] = {};
        for (unsigned int r = 0; r < kOffer.uRows; ++r)
        {
            Check kCheck;
            if (Evaluate(iSender, uPlanet, kOffer.akRows[r], &kCheck) && kCheck.bEnabled)
            {
                afWeights[r] = GetAiScoreForCorruptionType(iSender, kOffer.akRows[r].iType);
            }
        }
        const int iChoice = GalacticRandom::Sample(afWeights, kOffer.uRows);
        if (iChoice < 0)
        {
            return Reject(iSender, uActor, uPlanet, pcWhat, "the computer can take no corruption choice");
        }
        spState->akOffers[iSender] = kOffer;
        const bool bDone = ExecuteCorruption(iSender, uActor, uPlanet, iChoice);
        spState->akOffers[iSender].bOpen = false;
        return bDone;
    }
    kOffer.uSerial = GalacticAbilities::NextOffer();
    spState->akOffers[iSender] = kOffer;
    LogOffer(kOffer, iSender);
    GalacticSim::Emit("corruption_offer");
    return true;
}

bool GalacticCorruption::ExecuteCorruption(int iSender, unsigned int uActor, unsigned int uPlanet, int iChoice)
{
    const char* const pcWhat = "execute";
    if (!ValidPlayer(iSender))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such player");
    }
    Offer& kOffer = spState->akOffers[iSender];
    if (!kOffer.bOpen || kOffer.uActor != uActor || kOffer.uPlanet != uPlanet || iChoice < 0 ||
        (unsigned int)iChoice >= kOffer.uRows)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no open offer for that actor, planet and choice");
    }
    const GalacticSim::SimObject& kActor = GalacticSim::ObjectAt(uActor);
    if (!kActor.bAlive || kActor.uSerial != kOffer.uActorSerial || kActor.iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the actor is gone or changed owner");
    }
    const OfferRow kRow = kOffer.akRows[iChoice];
    const Site& kSite = spState->akSites[uPlanet];
    const Object uActorType = HeldType(kActor);
    if (GalacticSim::Planet(uPlanet).bDestroyed || Active(kSite) || kSite.iCurrent != kNone || kRow.uSlot >= kSlots ||
        GalacticSim::Player((unsigned int)iSender).fCredits < kRow.fPrice)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the planet changed or the credits are short");
    }
    const Slot& kSlot = kSite.akSlots[kRow.uSlot];
    if (kSlot.iType != kRow.iType)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the slot changed");
    }
    if (kRow.fPrice > 0.0f)
    {
        GalacticEconomy::AdjustCredits(iSender, -kRow.fPrice);
    }
    if (kSlot.uUnits && kSlot.uUnitTypes && UnitCount(kSlot.auUnits, kSlot.uUnitTypes, iSender) < kSlot.uUnits)
    {
        Record(iSender, uActor, uActorType, uPlanet, false, iChoice, kRow.iType, kRow.fPrice, 0, "units_short");
        return Reject(iSender, uActor, uPlanet, pcWhat, "the required units are gone (no refund)");
    }
    unsigned int uConsumed = 0;
    if (!ConsumePrerequisites(kSlot, iSender, uActor, uPlanet, &uConsumed))
    {
        Record(iSender, uActor, uActorType, uPlanet, false, iChoice, kRow.iType, kRow.fPrice, 0, "named_ambiguous");
        return Reject(iSender, uActor, uPlanet, pcWhat, "the named prerequisite is ambiguous (no refund)");
    }
    unsigned int& uUses = spState->aauUses[iSender][kRow.iType];
    if (uUses == 0xFFFFFFFFu || !BeginCorruption(uPlanet, kRow.iType, 5.0f))
    {
        Record(iSender, uActor, uActorType, uPlanet, false, iChoice, kRow.iType, kRow.fPrice, uConsumed, "not_begun");
        return Reject(iSender, uActor, uPlanet, pcWhat, "the transition did not begin (no refund)");
    }
    ++uUses;
    if (kSlot.uMode == kModeNone || !GalacticAiData::HumanSeat(iSender))
    {
        GalacticStory::HeroLanded(uActor, uPlanet);
    }
    GalacticAbilities::Consume(uActor, uPlanet);
    kOffer.bOpen = false;
    Record(iSender, uActor, uActorType, uPlanet, false, iChoice, kRow.iType, kRow.fPrice, uConsumed, "begun");
    EawLog("galactic corruption execute %s actor %u %s %s slot %u %s price %.9g credits %.9g consumed %u uses %u",
           PlayerName(iSender), uActor, ObjectName(uActorType), PlanetName(uPlanet), kRow.uSlot, Name(kRow.iType),
           kRow.fPrice, GalacticSim::Player((unsigned int)iSender).fCredits, uConsumed, uUses);
    GalacticSim::Emit("corruption");
    return true;
}

bool GalacticCorruption::ExecuteRemoval(int iSender, unsigned int uActor, unsigned int uPlanet)
{
    const char* const pcWhat = "removal";
    const Site* const pSite = SiteAt(uPlanet);
    if (!pSite || !ValidPlayer(iSender) || uActor >= GalacticSim::Objects() || !GalacticSim::ObjectAt(uActor).bAlive ||
        GalacticSim::ObjectAt(uActor).iOwner != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no such planet or live actor of the sender");
    }
    const Object uActorType = HeldType(GalacticSim::ObjectAt(uActor));
    const GalacticAbilities::Profile* const pProfile = GalacticAbilities::ProfileOf(uActorType, GalacticAbilities::kRemove);
    if (!pProfile)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "no activated removal ability");
    }
    unsigned int uBy = 0;
    if (GalacticPolitics::Controller(uPlanet, &uBy) != iSender)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the sender is not the planet's target allegiance");
    }
    float fMultiplier = GalacticTypes::NodeFloat(pProfile->uNode, "Corruption_Removal_Cost_Multiplier", 1.0f);
    fMultiplier = fMultiplier < 0.0f ? 1.0f : fMultiplier;
    float fSeconds = GalacticTypes::NodeFloat(pProfile->uNode, "Corruption_Removal_Time_In_Secs", 10.0f);
    fSeconds = fSeconds <= 0.0f ? 10.0f : fSeconds;
    const float fCost = JsMath::Fround(pSite->fRemovalCost * fMultiplier);
    if (!JsMath::Finite(fCost))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the removal cost is not a finite number");
    }
    const float fPrice = fCost > 0.0f ? fCost : 0.0f;
    if (fPrice > 0.0f && GalacticSim::Player((unsigned int)iSender).fCredits < fPrice)
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the credits are short");
    }
    const int iOld = pSite->iCurrent;
    if (!BeginRemoval(uPlanet, fSeconds))
    {
        return Reject(iSender, uActor, uPlanet, pcWhat, "the removal did not begin");
    }
    if (fPrice > 0.0f)
    {
        GalacticEconomy::AdjustCredits(iSender, -fPrice);
    }
    GalacticStory::HeroLanded(uActor, uPlanet);
    if (pProfile->bDespawn)
    {
        GalacticAbilities::Consume(uActor, uPlanet);
    }
    Record(iSender, uActor, uActorType, uPlanet, true, -1, iOld, fPrice, 0, "begun");
    EawLog("galactic corruption removal %s actor %u %s %s %s price %.9g seconds %.9g credits %.9g", PlayerName(iSender),
           uActor, ObjectName(uActorType), PlanetName(uPlanet), Name(iOld), fPrice, fSeconds,
           GalacticSim::Player((unsigned int)iSender).fCredits);
    GalacticSim::Emit("corruption");
    return true;
}

const GalacticCorruption::Offer* GalacticCorruption::OfferOf(int iPlayer)
{
    return ValidPlayer(iPlayer) && spState->akOffers[iPlayer].bOpen ? &spState->akOffers[iPlayer] : 0;
}

void GalacticCorruption::CloseOffer(int iPlayer)
{
    if (ValidPlayer(iPlayer))
    {
        spState->akOffers[iPlayer].bOpen = false;
    }
}

unsigned int GalacticCorruption::Executions()
{
    return spState ? spState->uExecutions : 0;
}

const GalacticCorruption::Execution& GalacticCorruption::ExecutionAt(unsigned int uIndex)
{
    return spState->akExecutions[uIndex];
}
