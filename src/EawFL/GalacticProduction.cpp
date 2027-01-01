#include "EawFL/GalacticProduction.h"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "EawFL/EawCore.h"
#include "EawFL/GalacticAi.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticScoring.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "EawFL/GalacticTech.h"
#include "EawFL/GalacticTypes.h"
#include "EawFL/JsMath.h"

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticProduction::Domain;
using GalacticProduction::Entry;
using GalacticProduction::Gate;
using GalacticSim::PlanetName;
using GalacticSim::PlayerName;
using GalacticTypes::SameName;
using JsMath::Fround;

const unsigned int kMaxCategories = 64;
const unsigned int kMaxVisitDepth = 2;
const unsigned int kDefaultQueue = 5;
const unsigned int kFirstEntries = 8;
const unsigned int kMostEntries = 0x1000000;
const int kMaxBaseLevel = 5;
const unsigned int kMaxStealthDepth = 8;
const unsigned int kMaxPlaceDepth = 64;
const unsigned int kMaxStationOffers = 128;
using GalacticTypes::kIntimidation;

const char* const kapcGateNames[GalacticProduction::kGates] = {
    "none",
    "wgep18_content",
    "TEXT_PRODUCTION_INSUFFICIENT_FUNDS",
    "wgep19_tech",
    "wgep20_owner",
    "wgep21_required",
    "wgep22_level",
    "wgep23_slots",
    "wgep24_station",
    "wgep25_limits",
    "wgep26_placement",
    "TEXT_PRODUCTION_QUEUE_FULL",
    "TEXT_PRODUCTION_POP_CAP_REACHED",
};

const char* const kapcBuildTabs[] = {
    "Build_Tab_Land_Units",         "Build_Tab_Space_Units", "Build_Tab_Special_Structures",
    "Build_Tab_Heroes",             "Build_Tab_Outpost",     "Build_Tab_Space_Station",
};

enum Kind
{
    kKindUnit,
    kKindStructure,
    kKindStarbase,
    kKindTech
};

enum TypeFlag
{
    kFlagMember = 1,
    kFlagOverflowLogged = 2
};

enum InfoBit
{
    kInfoKnown = 1,
    kInfoSpace = 2,
    kInfoGround = 4,
    kInfoBuildTab = 8,
    kInfoDirect = 16,
    kInfoGroundBase = 32,
    kInfoCinematic = 64,
    kInfoReducer = 128
};

struct Settings
{
    bool bPayAsYouGo;
    unsigned int uMaxQueue;
    float fSpeedFactor;
    float afBaseVsTech[5];
};

struct Tables
{
    unsigned int uTypes;
    unsigned int uPlayers;
    unsigned char* pcFlags;
    unsigned char* pcInfo;
    unsigned char* pcKind;
    unsigned char* pcAffiliated;
    unsigned char* pcUnlocked;
    unsigned char* pcLocked;
    unsigned int uPlanets;
    int* piTechHolder;
};

struct Request
{
    int iPlayer;
    unsigned int uPlanet;
    Object uType;
    Domain eDomain;
    bool bMenu;
    bool bIgnoreQueue;
};

struct Required
{
    unsigned int uGroups;
    unsigned int auCount[GalacticProduction::kMaxRequiredGroups];
    Object aauType[GalacticProduction::kMaxRequiredGroups][GalacticProduction::kMaxRequiredAlternatives];
};

struct Queues
{
    unsigned int uPlanets;
    unsigned int uSerial;
    Entry** ppEntries;
    unsigned int* puCapacity;
    unsigned int* puLength;
    unsigned int* puBuilt;
};

Settings skSettings;
Tables skTables;
Queues skQueues;

bool ValidPlayer(int iPlayer)
{
    return iPlayer >= 0 && (unsigned int)iPlayer < GalacticSim::Players();
}

Object FactionOf(int iPlayer)
{
    return ValidPlayer(iPlayer) ? GalacticSim::Player((unsigned int)iPlayer).uFaction : kNone;
}

bool Human(int iPlayer)
{
    return ValidPlayer(iPlayer) && GalacticSim::Player((unsigned int)iPlayer).bHuman;
}

bool ListHas(Object uObject, const char* pcTag, const char* pcName)
{
    bool bFound = false;
    GalacticTypes::ForEachListItem(uObject, pcTag, [&](const char* pcItem) {
        bFound = SameName(pcItem, pcName);
        return !bFound;
    });
    return bFound;
}

bool HasBehavior(Object uType, const char* pcFlag)
{
    return ListHas(uType, "Behavior", pcFlag);
}

int Integer(Object uType, const char* pcTag, int iDefault)
{
    if (!FocDatabase::Has(uType, pcTag))
    {
        return iDefault;
    }
    const double d = JsMath::Trunc((double)FocDatabase::GetFloat(uType, pcTag, (float)iDefault));
    return d > 2147483647.0 ? 2147483647 : (d < -2147483647.0 ? -2147483647 : (int)d);
}

float Cost(Object uType)
{
    return FocDatabase::GetFloat(uType, "Build_Cost_Credits", 0.0f);
}

bool LevelFixup(Object uType)
{
    const float fCost = Cost(uType);
    return Integer(uType, "Base_Level", 0) == 0 && !FocDatabase::GetBool(uType, "Is_Named_Hero", false) &&
           (fCost > 0.0f || fCost == -1.0f) && !HasBehavior(uType, "DUMMY_GROUND_STRUCTURE");
}

void RequiredLevels(Object uType, int* piGround, int* piStar)
{
    int iGround = Integer(uType, "Required_Ground_Base_Level", 0);
    int iStar = Integer(uType, "Required_Star_Base_Level", 0);
    if (LevelFixup(uType))
    {
        if (iGround == 0 && iStar == 0)
        {
            iGround = 1;
        }
        if (iGround != 0 && iStar != 0)
        {
            iStar = 0;
        }
    }
    *piGround = iGround;
    *piStar = iStar;
}

bool BuiltOnGround(Object uType)
{
    int iGround = 0;
    int iStar = 0;
    RequiredLevels(uType, &iGround, &iStar);
    return Cost(uType) >= 1.0f && (iGround != 0 || HasBehavior(uType, "DUMMY_GROUND_STRUCTURE"));
}

bool BuiltInSpace(Object uType)
{
    int iGround = 0;
    int iStar = 0;
    RequiredLevels(uType, &iGround, &iStar);
    return Cost(uType) >= 1.0f &&
           (iStar != 0 || (HasBehavior(uType, "DUMMY_STAR_BASE") && Integer(uType, "Base_Level", 0) == 1));
}

int Advances(Object uType)
{
    return Integer(uType, "Build_Advances_Tech_Level", 0);
}

Kind KindOf(Object uType, Domain eDomain)
{
    if (Advances(uType) > 0)
    {
        return kKindTech;
    }
    const bool bStation = HasBehavior(uType, "DUMMY_STAR_BASE");
    if (bStation && eDomain == GalacticProduction::kSpace)
    {
        return kKindStarbase;
    }
    if (bStation || HasBehavior(uType, "DUMMY_GROUND_STRUCTURE") || HasBehavior(uType, "DUMMY_ORBITAL_STRUCTURE"))
    {
        return kKindStructure;
    }
    return kKindUnit;
}

bool Member(Object uType)
{
    return uType < skTables.uTypes && skTables.pcFlags && (skTables.pcFlags[uType] & kFlagMember) != 0;
}

bool DirectBuild(Object uType, Domain eDomain)
{
    bool bAllowed = HasBehavior(uType, "DUMMY_STAR_BASE") || HasBehavior(uType, "DUMMY_GROUND_STRUCTURE") ||
                    HasBehavior(uType, "DUMMY_ORBITAL_STRUCTURE") || HasBehavior(uType, "DUMMY_STARSHIP") ||
                    HasBehavior(uType, "DUMMY_GROUND_COMPANY") || HasBehavior(uType, "DUMMY_SPACE_FIGHTER_SQUADRON");
    if (HasBehavior(uType, "DUMMY_GROUND_BASE"))
    {
        bAllowed = false;
    }
    if (KindOf(uType, eDomain) == kKindTech)
    {
        bAllowed = true;
    }
    return bAllowed && !Member(uType) && !HasBehavior(uType, "TRANSPORT");
}

bool BuildTabUncached(Object uType)
{
    for (unsigned int i = 0; i < sizeof(kapcBuildTabs) / sizeof(kapcBuildTabs[0]); ++i)
    {
        if (FocDatabase::GetBool(uType, kapcBuildTabs[i], false))
        {
            return true;
        }
    }
    return false;
}

bool CarriesReductions(Object uType, unsigned int uDepth)
{
    bool bFound = false;
    const auto fnFound = [&](FocDatabase::Node) { bFound = true; };
    GalacticTypes::ForEachOwnAbility(uType, "Reduce_Production_Price_Ability", fnFound);
    GalacticTypes::ForEachOwnAbility(uType, "Reduce_Production_Time_Ability", fnFound);
    if (bFound || uDepth >= kMaxVisitDepth)
    {
        return bFound;
    }
    const auto fnMember = [&](const char* pcName) {
        const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        bFound = uMember != kNone && CarriesReductions(uMember, uDepth + 1);
        return !bFound;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    if (!bFound)
    {
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    }
    return bFound;
}

unsigned char Info(Object uType, Kind* peKind)
{
    const bool bCached = uType < skTables.uTypes && skTables.pcInfo;
    if (bCached && skTables.pcInfo[uType])
    {
        *peKind = (Kind)skTables.pcKind[uType];
        return skTables.pcInfo[uType];
    }
    unsigned char ucInfo = kInfoKnown;
    Domain eDomain = GalacticProduction::kSpace;
    if (BuiltOnGround(uType))
    {
        ucInfo |= kInfoGround;
        eDomain = GalacticProduction::kGround;
    }
    else if (BuiltInSpace(uType))
    {
        ucInfo |= kInfoSpace;
    }
    ucInfo |= BuildTabUncached(uType) ? kInfoBuildTab : 0;
    ucInfo |= DirectBuild(uType, eDomain) ? kInfoDirect : 0;
    ucInfo |= HasBehavior(uType, "DUMMY_GROUND_BASE") ? kInfoGroundBase : 0;
    ucInfo |= FocDatabase::GetBool(uType, "Cinematic_Object_Only", false) ? kInfoCinematic : 0;
    ucInfo |= CarriesReductions(uType, 0) ? kInfoReducer : 0;
    *peKind = KindOf(uType, eDomain);
    if (bCached)
    {
        skTables.pcInfo[uType] = ucInfo;
        skTables.pcKind[uType] = (unsigned char)*peKind;
    }
    return ucInfo;
}

Kind CachedKind(Object uType)
{
    Kind eKind = kKindUnit;
    Info(uType, &eKind);
    return eKind;
}

Object Shown(const GalacticSim::SimObject& kObject)
{
    return kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
}

bool Structure(const GalacticSim::SimObject& kObject)
{
    return kObject.uKind == FocCampaign::kForceGroundStructure || kObject.uKind == FocCampaign::kForceOrbitalStructure;
}

int StationOwner(const GalacticSim::SimPlanet& kPlanet)
{
    return kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
}

int StationLevelFor(unsigned int uPlanet, int iPlayer)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    return kPlanet.uStation != kNone && StationOwner(kPlanet) == iPlayer ? kPlanet.iStationLevel : 0;
}

int GroundLevelFor(unsigned int uPlanet, int iPlayer)
{
    int iCount = 0;
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        iCount += (kObject.bAlive && kObject.uPlanet == uPlanet &&
                   kObject.uKind == FocCampaign::kForceGroundStructure)
                      ? 1
                      : 0;
    }
    iCount = iCount < kMaxBaseLevel ? iCount : kMaxBaseLevel;
    return iPlayer < 0 || GalacticSim::Planet(uPlanet).iBaseOwner == iPlayer ? iCount : 0;
}

bool IsSeparator(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == ',';
}

bool ParseRequired(Object uType, Required& kOut)
{
    kOut.uGroups = 0;
    bool bAlternative = false;
    char acToken[256];
    const unsigned int uValues = FocDatabase::CountValues(uType, "Required_Special_Structures");
    for (unsigned int v = 0; v < uValues; ++v)
    {
        const char* p = FocDatabase::Value(uType, "Required_Special_Structures", v);
        while (p && *p)
        {
            if (IsSeparator(*p))
            {
                ++p;
                continue;
            }
            if (*p == '|')
            {
                bAlternative = true;
                ++p;
                continue;
            }
            size_t uLen = 0;
            while (*p && !IsSeparator(*p) && *p != '|')
            {
                if (uLen + 1 >= sizeof(acToken))
                {
                    return false;
                }
                acToken[uLen++] = *p++;
            }
            acToken[uLen] = 0;
            const Object uWanted = FocDatabase::Find(FocDatabase::GameObjects, acToken);
            if (bAlternative && kOut.uGroups)
            {
                const unsigned int g = kOut.uGroups - 1;
                if (kOut.auCount[g] >= GalacticProduction::kMaxRequiredAlternatives)
                {
                    return false;
                }
                kOut.aauType[g][kOut.auCount[g]++] = uWanted;
            }
            else
            {
                if (kOut.uGroups >= GalacticProduction::kMaxRequiredGroups)
                {
                    return false;
                }
                kOut.auCount[kOut.uGroups] = 1;
                kOut.aauType[kOut.uGroups++][0] = uWanted;
            }
            bAlternative = false;
        }
    }
    return true;
}

bool ReadRequired(Object uType, Required& kOut)
{
    if (ParseRequired(uType, kOut))
    {
        return true;
    }
    if (uType < skTables.uTypes && skTables.pcFlags && !(skTables.pcFlags[uType] & kFlagOverflowLogged))
    {
        skTables.pcFlags[uType] |= kFlagOverflowLogged;
        EawLog("galactic production: %s Required_Special_Structures has more than %u groups, %u alternatives or a "
               "255-character name, the type is refused",
               FocDatabase::Name(uType), GalacticProduction::kMaxRequiredGroups,
               GalacticProduction::kMaxRequiredAlternatives);
    }
    return false;
}

bool HasStructure(unsigned int uPlanet, Object uWanted)
{
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && Structure(kObject) && kObject.uType == uWanted)
        {
            return true;
        }
    }
    return false;
}

bool HasStructures(unsigned int uPlanet, const Required& kRequired)
{
    for (unsigned int g = 0; g < kRequired.uGroups; ++g)
    {
        bool bMet = false;
        for (unsigned int a = 0; a < kRequired.auCount[g] && !bMet; ++a)
        {
            const Object uWanted = kRequired.aauType[g][a];
            bMet = uWanted == kNone || HasStructure(uPlanet, uWanted);
        }
        if (!bMet)
        {
            return false;
        }
    }
    return true;
}

bool HasOrbiting(unsigned int uPlanet, Object uType)
{
    bool bAll = true;
    GalacticTypes::ForEachListItem(uType, "Required_Orbiting_Units", [&](const char* pcName) {
        const Object uWanted = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        if (uWanted == kNone)
        {
            return true;
        }
        bool bFound = false;
        const unsigned int uObjects = GalacticSim::Objects();
        for (unsigned int i = 0; i < uObjects && !bFound; ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            bFound = kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceFleet &&
                     (kObject.uType == uWanted || kObject.uCarries == uWanted);
        }
        bAll = bFound;
        return bAll;
    });
    return bAll;
}

bool Restricted(unsigned int uPlanet, Object uType)
{
    const Object uPlanetType = GalacticSim::Planet(uPlanet).uType;
    if (ListHas(uPlanetType, "Planet_Restricted_Unit_Types", FocDatabase::Name(uType)))
    {
        return true;
    }
    bool bRestricted = false;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcCategory) {
        bRestricted = ListHas(uPlanetType, "Planet_Restricted_Unit_Categories", pcCategory);
        return !bRestricted;
    });
    return bRestricted;
}

unsigned int QueuedMatching(unsigned int uPlanet, Domain eDomain, Object uType, int iKind)
{
    unsigned int uCount = 0;
    for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
    {
        const Domain eQueue = (Domain)d;
        unsigned int uLength = 0;
        const Entry* const pQueue = GalacticProduction::Queue(uPlanet, eQueue, &uLength);
        for (unsigned int i = 0; i < uLength; ++i)
        {
            const Entry& kEntry = pQueue[i];
            if (uType != kNone)
            {
                uCount += kEntry.uType == uType ? 1 : 0;
                continue;
            }
            Domain eEntry = eQueue;
            if (!GalacticProduction::TypeDomain(kEntry.uType, &eEntry))
            {
                continue;
            }
            uCount += (CachedKind(kEntry.uType) == iKind && eEntry == eDomain) ? 1 : 0;
        }
    }
    return uCount;
}

unsigned int QueuedOfPlayer(int iPlayer, Object uType)
{
    unsigned int uCount = 0;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
        {
            unsigned int uLength = 0;
            const Entry* const pQueue = GalacticProduction::Queue(p, (Domain)d, &uLength);
            for (unsigned int i = 0; i < uLength; ++i)
            {
                uCount += (pQueue[i].iPlayer == iPlayer && pQueue[i].uType == uType) ? 1 : 0;
            }
        }
    }
    return uCount;
}

unsigned int OwnedCount(int iPlayer, Object uType)
{
    unsigned int uCount = 0;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        uCount += (kPlanet.iOwner == iPlayer && kPlanet.uType == uType) ? 1 : 0;
        uCount += (kPlanet.uStation == uType && StationOwner(kPlanet) == iPlayer) ? 1 : 0;
    }
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        uCount += (kObject.bAlive && kObject.iOwner == iPlayer && Shown(kObject) == uType) ? 1 : 0;
    }
    return uCount;
}

unsigned int CurrentCount(int iPlayer, Object uType, Object* auSeen, unsigned int uDepth)
{
    if (uType == kNone || uDepth >= 8)
    {
        return 0;
    }
    for (unsigned int i = 0; i < uDepth; ++i)
    {
        if (auSeen[i] == uType)
        {
            return 0;
        }
    }
    auSeen[uDepth] = uType;
    unsigned int uMost = 0;
    const auto fnMember = [&](const char* pcName) {
        const unsigned int uCount =
            CurrentCount(iPlayer, FocDatabase::Find(FocDatabase::GameObjects, pcName), auSeen, uDepth + 1);
        uMost = uCount > uMost ? uCount : uMost;
        return true;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    bool bFirst = true;
    GalacticTypes::ForEachListItem(uType, "Company_Transport_Unit", [&](const char* pcName) {
        if (bFirst)
        {
            fnMember(pcName);
        }
        bFirst = false;
        return false;
    });
    GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    return OwnedCount(iPlayer, uType) + uMost;
}

bool InitiallyPlaced(unsigned int uPlanet, Object uType)
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    for (unsigned int i = 0; i < kStart.uSpecials; ++i)
    {
        if (kStart.akSpecials[i].uPlanet == uPlanet && kStart.akSpecials[i].uType == uType)
        {
            return true;
        }
    }
    return false;
}

int NextStarbaseLevel(unsigned int uPlanet, int iPlayer, bool bIgnoreQueue)
{
    if (!bIgnoreQueue && QueuedMatching(uPlanet, GalacticProduction::kSpace, kNone, kKindStarbase))
    {
        return 0;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iMax = Integer(kPlanet.uType, "Max_Space_Base", kMaxBaseLevel);
    const int iLevel = StationLevelFor(uPlanet, iPlayer);
    if (iLevel <= 0)
    {
        return iMax > 0 ? 1 : 0;
    }
    return iLevel + 1 <= iMax ? iLevel + 1 : 0;
}

bool StarbaseBlocked(unsigned int uPlanet, int iPlayer)
{
    static unsigned int auFleets[GalacticFleets::kMaxFleets];
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, auFleets, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets; ++f)
    {
        if (GalacticFleets::At(auFleets[f]).iOwner != iPlayer && !GalacticFleets::SkipsSpaceCombat(auFleets[f]))
        {
            return true;
        }
    }
    return false;
}

struct Categories
{
    unsigned int uCount;
    int aiCategory[kMaxCategories];
    float afValue[kMaxCategories];

    void Add(int iCategory, float fValue)
    {
        for (unsigned int i = 0; i < uCount; ++i)
        {
            if (aiCategory[i] == iCategory)
            {
                afValue[i] = fValue > afValue[i] ? fValue : afValue[i];
                return;
            }
        }
        if (uCount < kMaxCategories)
        {
            aiCategory[uCount] = iCategory;
            afValue[uCount++] = fValue;
        }
    }
};

bool NodeListHas(FocDatabase::Node uAbility, const char* pcTag, const char* pcName, bool bAll)
{
    const char* p = GalacticTypes::NodeValue(uAbility, pcTag);
    char acToken[256];
    while ((p = FocNumbers::NextToken(p, " ,|", acToken, sizeof(acToken))) != 0)
    {
        if (SameName(acToken, pcName) || (bAll && SameName(acToken, "ALL")))
        {
            return true;
        }
    }
    return false;
}

bool CategoryMatch(FocDatabase::Node uAbility, const char* pcTag, Object uType)
{
    if (NodeListHas(uAbility, pcTag, "ALL", false))
    {
        return true;
    }
    bool bFound = false;
    GalacticTypes::ForEachListItem(uType, "CategoryMask", [&](const char* pcCategory) {
        bFound = NodeListHas(uAbility, pcTag, pcCategory, false);
        return !bFound;
    });
    return bFound;
}

bool ReductionApplies(FocDatabase::Node uAbility, Object uType)
{
    const char* const pcName = FocDatabase::Name(uType);
    if (NodeListHas(uAbility, "Applicable_Unit_Types", pcName, false))
    {
        return true;
    }
    return CategoryMatch(uAbility, "Applicable_Unit_Categories", uType) &&
           !NodeListHas(uAbility, "Excluded_Unit_Types", pcName, false) &&
           !CategoryMatch(uAbility, "Excluded_Unit_Categories", uType);
}

bool Intimidated(unsigned int uPlanet)
{
    return GalacticCorruption::Current(uPlanet) == kIntimidation;
}

bool AbilityEnabled(FocDatabase::Node uAbility)
{
    return FocNumbers::ParseBool(GalacticTypes::NodeValue(uAbility, "Initially_Enabled"), true);
}

void VisitReductions(Object uSource, bool bPlanetSource, bool bIntimidated, bool bLocal, bool bOwnerBuilds, Object uType,
                     bool bPrice, Categories& kCategories, unsigned int uDepth)
{
    Kind eKind = kKindUnit;
    if (uDepth == 0 && !(Info(uSource, &eKind) & kInfoReducer))
    {
        return;
    }
    const char* const pcTag = bPrice ? "Reduce_Production_Price_Ability" : "Reduce_Production_Time_Ability";
    GalacticTypes::ForEachOwnAbility(uSource, pcTag, [&](FocDatabase::Node uAbility) {
        const bool bWide = FocNumbers::ParseBool(GalacticTypes::NodeValue(uAbility, "Galaxy_Wide"), false);
        const bool bApplies = (bPlanetSource && bWide) ? (!bIntimidated && bOwnerBuilds) : bLocal;
        if (!bApplies || !AbilityEnabled(uAbility) || !ReductionApplies(uAbility, uType))
        {
            return;
        }
        const float fCategory = GalacticTypes::NodeFloat(uAbility, "Stacking_Category", 0.0f);
        const float fAmount = GalacticTypes::NodeFloat(
            uAbility, bPrice ? "Price_Reduction_Percentage" : "Time_Reduction_Percentage", 0.0f);
        kCategories.Add((int)JsMath::Trunc(fCategory), bPrice && fAmount > 1.0f ? 1.0f : fAmount);
    });
    if (uDepth >= kMaxVisitDepth)
    {
        return;
    }
    const auto fnMember = [&](const char* pcName) {
        const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        if (uMember != kNone)
        {
            VisitReductions(uMember, false, false, bLocal, bOwnerBuilds, uType, bPrice, kCategories, uDepth + 1);
        }
        return true;
    };
    GalacticTypes::ForEachListItem(uSource, "Company_Units", fnMember);
    GalacticTypes::ForEachListItem(uSource, "Squadron_Units", fnMember);
}

float Combined(const Categories& kCategories, bool bPrice)
{
    float fSum = 0.0f;
    for (unsigned int i = 0; i < kCategories.uCount; ++i)
    {
        fSum = Fround(fSum + kCategories.afValue[i]);
    }
    if (bPrice && fSum >= 1.0f)
    {
        fSum = 0.999999f;
    }
    return Fround(1.0f - fSum);
}

float ReductionMultiplier(int iPlayer, unsigned int uPlanet, Object uType, bool bPrice)
{
    Categories kCategories = {};
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.bBackground || kPlanet.bDestroyed || kPlanet.iOwner < 0)
        {
            continue;
        }
        const bool bLocal = p == uPlanet;
        VisitReductions(kPlanet.uType, true, Intimidated(p), bLocal, kPlanet.iOwner == iPlayer, uType, bPrice, kCategories,
                        0);
        if (!bLocal)
        {
            continue;
        }
        if (kPlanet.uStation != kNone && StationOwner(kPlanet) == kPlanet.iOwner)
        {
            VisitReductions(kPlanet.uStation, false, false, true, false, uType, bPrice, kCategories, 0);
        }
        const unsigned int uObjects = GalacticSim::Objects();
        for (unsigned int i = 0; i < uObjects; ++i)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
            if (kObject.bAlive && kObject.uPlanet == p && kObject.iOwner == kPlanet.iOwner)
            {
                VisitReductions(Shown(kObject), false, false, true, false, uType, bPrice, kCategories, 0);
            }
        }
    }
    return Combined(kCategories, bPrice);
}

float CorruptionMultiplier(int iPlayer, unsigned int uPlanet, const char* pcTag)
{
    const Object uFaction = FactionOf(iPlayer);
    if (uFaction == kNone || FocDatabase::GetBool(uFaction, "Benefits_From_Corruption", false))
    {
        return 1.0f;
    }
    float afValues[2] = {1.0f, 1.0f};
    const unsigned int uValues = FocDatabase::GetFloatList(uFaction, pcTag, afValues, 2);
    const bool bCorrupted = GalacticCorruption::Corrupted(uPlanet);
    const unsigned int uIndex = bCorrupted ? 1u : 0u;
    const float fValue = uIndex < uValues ? afValues[uIndex] : 1.0f;
    return fValue == fValue ? fValue : 1.0f;
}

bool TechReduction(unsigned int uPlanet, float* pfReduction)
{
    bool bFound = false;
    float fReduction = 0.0f;
    GalacticTypes::ForEachOwnAbility(GalacticSim::Planet(uPlanet).uType, "Reduce_Technology_Price_Ability",
                                     [&](FocDatabase::Node uAbility) {
                                         if (!AbilityEnabled(uAbility))
                                         {
                                             return;
                                         }
                                         const float f =
                                             GalacticTypes::NodeFloat(uAbility, "Price_Reduction_Percentage", 0.0f);
                                         fReduction = Fround(fReduction + (f < 1.0f ? f : 1.0f));
                                         bFound = true;
                                     });
    *pfReduction = fReduction;
    return bFound;
}

float TechPurchaseMultiplier(int iPlayer)
{
    float fTotal = 1.0f;
    for (unsigned int p = 0; skTables.piTechHolder && p < skTables.uPlanets; ++p)
    {
        float fReduction = 0.0f;
        if (skTables.piTechHolder[p] == iPlayer && TechReduction(p, &fReduction))
        {
            fTotal = Fround(fTotal - fReduction);
        }
    }
    return fTotal > 0.0f ? fTotal : 0.0001f;
}

float PlanetFactor(Object uPlanetType, bool bPrice, bool* pbWide, bool* pbFound)
{
    Categories kCategories = {};
    const char* const pcTag = bPrice ? "Reduce_Production_Price_Ability" : "Reduce_Production_Time_Ability";
    GalacticTypes::ForEachOwnAbility(uPlanetType, pcTag, [&](FocDatabase::Node uAbility) {
        if (!AbilityEnabled(uAbility))
        {
            return;
        }
        *pbFound = true;
        *pbWide = *pbWide || FocNumbers::ParseBool(GalacticTypes::NodeValue(uAbility, "Galaxy_Wide"), false);
        const float fCategory = GalacticTypes::NodeFloat(uAbility, "Stacking_Category", 0.0f);
        const float fAmount = GalacticTypes::NodeFloat(
            uAbility, bPrice ? "Price_Reduction_Percentage" : "Time_Reduction_Percentage", 0.0f);
        kCategories.Add((int)JsMath::Trunc(fCategory), bPrice && fAmount > 1.0f ? 1.0f : fAmount);
    });
    return Combined(kCategories, bPrice);
}

void LogPlanetAbilities(unsigned int uPlanet)
{
    const Object uType = GalacticSim::Planet(uPlanet).uType;
    bool bWide = false;
    bool bFound = false;
    const float fPrice = PlanetFactor(uType, true, &bWide, &bFound);
    const float fTime = PlanetFactor(uType, false, &bWide, &bFound);
    float fTech = 0.0f;
    const bool bTech = TechReduction(uPlanet, &fTech);
    bool bIncome = false;
    const float fIncome = GalacticEconomy::PlanetSourceIncome(uPlanet, &bIncome);
    if (!bFound && !bTech && !bIncome)
    {
        return;
    }
    EawLog("ability: %s price %.9g time %.9g tech %.9g income %.9g galaxy_wide %d", GalacticSim::PlanetName(uPlanet),
           fPrice, fTime, Fround(1.0f - fTech), fIncome, bWide ? 1 : 0);
}

int TypePopulation(Object uType)
{
    return Integer(uType, "Population_Value", 0);
}

bool UsesCap(int iPlayer)
{
    return Human(iPlayer) ||
           FocDatabase::GetBool(GalacticSim::Player((unsigned int)iPlayer).uFaction, "AI_Uses_Galactic_Pop_Cap", false);
}

int OwnedPopulation(int iPlayer)
{
    int iUsed = 0;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.bBackground)
        {
            continue;
        }
        iUsed += kPlanet.iOwner == iPlayer ? TypePopulation(kPlanet.uType) : 0;
        iUsed += (kPlanet.uStation != kNone && StationOwner(kPlanet) == iPlayer) ? TypePopulation(kPlanet.uStation) : 0;
    }
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        iUsed += (kObject.bAlive && kObject.iOwner == iPlayer) ? TypePopulation(Shown(kObject)) : 0;
    }
    return iUsed;
}

int QueuedPopulation(int iPlayer)
{
    int iUsed = 0;
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        int iPlanet = 0;
        for (unsigned int d = 0; d < GalacticProduction::kDomains; ++d)
        {
            unsigned int uLength = 0;
            const Entry* const pQueue = GalacticProduction::Queue(p, (Domain)d, &uLength);
            for (unsigned int i = 0; i < uLength; ++i)
            {
                iPlanet += pQueue[i].iPlayer == iPlayer ? TypePopulation(pQueue[i].uType) : 0;
            }
        }
        iUsed += iPlanet;
    }
    return iUsed;
}

bool PopulationFits(int iPlayer, Object uType)
{
    if (!UsesCap(iPlayer))
    {
        return true;
    }
    const int iRoom = GalacticProduction::PopulationCap(iPlayer) - GalacticProduction::PopulationUsed(iPlayer);
    return TypePopulation(uType) <= (iRoom > 0 ? iRoom : 0);
}

bool Affiliated(Object uType, int iPlayer)
{
    const Object uFaction = FactionOf(iPlayer);
    if (uFaction == kNone)
    {
        return false;
    }
    unsigned char* const pc =
        (skTables.pcAffiliated && (unsigned int)iPlayer < skTables.uPlayers && uType < skTables.uTypes)
            ? &skTables.pcAffiliated[(size_t)iPlayer * skTables.uTypes + uType]
            : 0;
    if (pc && *pc)
    {
        return *pc == 2;
    }
    const bool bAffiliated = ListHas(uType, "Affiliation", FocDatabase::Name(uFaction));
    if (pc)
    {
        *pc = bAffiliated ? 2 : 1;
    }
    return bAffiliated;
}

unsigned int SlotsUsed(unsigned int uPlanet, bool bGround)
{
    unsigned int uUsed = 0;
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        uUsed += (kObject.bAlive && kObject.uPlanet == uPlanet &&
                  kObject.uKind == (bGround ? FocCampaign::kForceGroundStructure : FocCampaign::kForceOrbitalStructure))
                     ? 1
                     : 0;
    }
    return uUsed;
}

bool SlotsFull(unsigned int uPlanet, bool bGround, unsigned int uQueued)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iCapacity = bGround ? (kPlanet.bDestroyed ? 0 : Integer(kPlanet.uType, "Special_Structures_Land", 3))
                                  : Integer(kPlanet.uType, "Special_Structures_Space", 3);
    return iCapacity < 0 || uQueued + SlotsUsed(uPlanet, bGround) >= (unsigned int)iCapacity;
}

Gate Check(const Request& kRequest)
{
    const int iPlayer = kRequest.iPlayer;
    const unsigned int uPlanet = kRequest.uPlanet;
    const Object uType = kRequest.uType;
    if (!ValidPlayer(iPlayer) || uPlanet >= GalacticSim::Planets() || uType == kNone)
    {
        return GalacticProduction::kGateContent;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const GalacticSim::SimPlayer& kPlayer = GalacticSim::Player((unsigned int)iPlayer);
    const Domain eDomain = kRequest.eDomain;
    Kind eKind = kKindUnit;
    const unsigned char ucInfo = Info(uType, &eKind);
    const unsigned char ucDomain = eDomain == GalacticProduction::kGround ? kInfoGround : kInfoSpace;
    if (!(ucInfo & ucDomain) || !Affiliated(uType, iPlayer) || (ucInfo & kInfoCinematic) || !(ucInfo & kInfoDirect))
    {
        return GalacticProduction::kGateContent;
    }
    const float fPrice = GalacticProduction::Price(iPlayer, uPlanet, uType);
    if (!(fPrice >= 1.0f) || !(GalacticProduction::Seconds(iPlayer, uPlanet, uType) >= 0.0f))
    {
        return GalacticProduction::kGateContent;
    }
    if (!kRequest.bMenu && kPlayer.bHuman && !GalacticProduction::PayAsYouGo(iPlayer) &&
        JsMath::Trunc(kPlayer.fCredits) < (double)fPrice)
    {
        return GalacticProduction::kGateFunds;
    }
    const int iTechLevel = Integer(uType, "Tech_Level", 0);
    if (eKind == kKindTech && (kPlayer.iTech != iTechLevel || Advances(uType) > kPlayer.iMaxTech))
    {
        return GalacticProduction::kGateTech;
    }
    if (GalacticProduction::Locked(iPlayer, uType) ||
        (FocDatabase::GetBool(uType, "Build_Initially_Locked", false) && !GalacticProduction::Unlocked(iPlayer, uType) &&
         !GalacticCorruption::BuildUnlocked(iPlayer, uType)))
    {
        return GalacticProduction::kGateTech;
    }
    if (kPlanet.bBackground || kPlanet.iControlPlayer != iPlayer || kPlanet.iOwner != kPlanet.iControlPlayer ||
        Restricted(uPlanet, uType) ||
        (eDomain == GalacticProduction::kSpace && kPlanet.uStation != kNone && kPlanet.iStationOwner >= 0 &&
         kPlanet.iStationOwner != iPlayer))
    {
        return GalacticProduction::kGateOwner;
    }
    Required kRequired;
    if (!ReadRequired(uType, kRequired) || !HasStructures(uPlanet, kRequired) || !HasOrbiting(uPlanet, uType))
    {
        return GalacticProduction::kGateRequired;
    }
    int iGround = 0;
    int iStar = 0;
    RequiredLevels(uType, &iGround, &iStar);
    if (kPlayer.iTech < iTechLevel || (unsigned int)iGround > (unsigned int)GroundLevelFor(uPlanet, -1) ||
        (unsigned int)iStar > (unsigned int)StationLevelFor(uPlanet, iPlayer))
    {
        return GalacticProduction::kGateLevel;
    }
    const Object uPlanetType = kPlanet.uType;
    if (eKind == kKindStructure)
    {
        const bool bGround = eDomain == GalacticProduction::kGround;
        if (SlotsFull(uPlanet, bGround,
                      kRequest.bIgnoreQueue ? 0 : QueuedMatching(uPlanet, eDomain, kNone, kKindStructure)))
        {
            return GalacticProduction::kGateSlots;
        }
    }
    if (FocDatabase::CountValues(uType, "Required_Planets") &&
        !ListHas(uType, "Required_Planets", FocDatabase::Name(uPlanetType)))
    {
        return GalacticProduction::kGateSlots;
    }
    if (eKind == kKindStructure && eDomain == GalacticProduction::kSpace && StationLevelFor(uPlanet, iPlayer) < 1)
    {
        return GalacticProduction::kGateSlots;
    }
    if (eKind == kKindStarbase)
    {
        const int iNext = NextStarbaseLevel(uPlanet, iPlayer, kRequest.bIgnoreQueue);
        if (iNext == 0 || Integer(uType, "Base_Level", 0) != iNext || StarbaseBlocked(uPlanet, iPlayer))
        {
            return GalacticProduction::kGateStation;
        }
    }
    if (eKind == kKindStructure)
    {
        const int iLimit = Integer(uType, "Build_Max_Instances_Per_Planet", -1);
        if (iLimit >= 0)
        {
            unsigned int uCount = kRequest.bIgnoreQueue ? 0 : QueuedMatching(uPlanet, eDomain, uType, 0);
            const unsigned int uObjects = GalacticSim::Objects();
            for (unsigned int i = 0; i < uObjects; ++i)
            {
                const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
                uCount += (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uType == uType) ? 1 : 0;
            }
            if (uCount >= (unsigned int)iLimit)
            {
                return GalacticProduction::kGateLimits;
            }
        }
    }
    const int iLifetime = Integer(uType, "Build_Limit_Lifetime_Per_Player", -1);
    if (iLifetime >= 0 && GalacticProduction::BuiltCount(iPlayer, uType) >= (unsigned int)iLifetime)
    {
        return GalacticProduction::kGateLimits;
    }
    const int iCurrent = Integer(uType, "Build_Limit_Current_Per_Player", -1);
    if (iCurrent >= 0)
    {
        Object auSeen[8];
        const unsigned int uCount =
            CurrentCount(iPlayer, uType, auSeen, 0) + (kRequest.bIgnoreQueue ? 0 : QueuedOfPlayer(iPlayer, uType));
        if (uCount >= (unsigned int)iCurrent)
        {
            return GalacticProduction::kGateLimits;
        }
    }
    if ((eDomain == GalacticProduction::kGround &&
         (kPlanet.bDestroyed || !FocDatabase::GetBool(uPlanetType, "Planet_Surface_Accessible", true))) ||
        (FocDatabase::GetBool(uType, "Build_Requires_Initial_Placement", false) && !InitiallyPlaced(uPlanet, uType)))
    {
        return GalacticProduction::kGatePlacement;
    }
    if (kRequest.bMenu)
    {
        return GalacticProduction::kGateNone;
    }
    if (kPlayer.bHuman && GalacticProduction::QueuedCount(uPlanet, eDomain) >= skSettings.uMaxQueue)
    {
        return GalacticProduction::kGateQueueFull;
    }
    if (!PopulationFits(iPlayer, uType))
    {
        return GalacticProduction::kGatePopulation;
    }
    return GalacticProduction::kGateNone;
}

bool Candidate(Object uType, int iPlayer, Domain eDomain)
{
    Kind eKind = kKindUnit;
    const unsigned char ucInfo = Info(uType, &eKind);
    const unsigned char ucDomain = eDomain == GalacticProduction::kGround ? kInfoGround : kInfoSpace;
    return (ucInfo & ucDomain) && (ucInfo & kInfoBuildTab) && !(ucInfo & kInfoGroundBase) && Affiliated(uType, iPlayer);
}

Gate Capability(int iPlayer, unsigned int uPlanet, Object uType, Domain eDomain, bool bIgnoreQueue)
{
    const Request kRequest = {iPlayer, uPlanet, uType, eDomain, true, bIgnoreQueue};
    return Check(kRequest);
}

unsigned char* PlayerSet(unsigned char* pcSet, int iPlayer, Object uType)
{
    if (!pcSet || iPlayer < 0 || (unsigned int)iPlayer >= skTables.uPlayers || uType >= skTables.uTypes)
    {
        return 0;
    }
    return &pcSet[(size_t)iPlayer * skTables.uTypes + uType];
}

unsigned int* PlayerCount(int iPlayer, Object uType)
{
    if (!skQueues.puBuilt || iPlayer < 0 || (unsigned int)iPlayer >= skTables.uPlayers || uType >= skTables.uTypes)
    {
        return 0;
    }
    return &skQueues.puBuilt[(size_t)iPlayer * skTables.uTypes + uType];
}

void ReadSettings()
{
    const Object uConstants = FocDatabase::TheConstants();
    skSettings.bPayAsYouGo = FocDatabase::GetBool(uConstants, "Pay_As_You_Go", true);
    skSettings.fSpeedFactor = FocDatabase::GetFloat(uConstants, "Production_Speed_Factor", 1.0f);
    for (unsigned int i = 0; i < 5; ++i)
    {
        char acTag[64];
        snprintf(acTag, sizeof(acTag), "Production_Speed_Mod_Base_Vs_Tech_%u", i);
        skSettings.afBaseVsTech[i] = FocDatabase::GetFloat(uConstants, acTag, 1.0f);
    }
    skSettings.uMaxQueue = kDefaultQueue;
    if (FocDatabase::Has(uConstants, "Max_Build_Queue"))
    {
        const int iQueue = Integer(uConstants, "Max_Build_Queue", (int)kDefaultQueue);
        skSettings.uMaxQueue = iQueue > 0 ? (unsigned int)iQueue : 0u;
    }
    EawLog("galactic production: Pay_As_You_Go %s Max_Build_Queue %u%s "
           "Production_Speed_Factor %.9g Production_Speed_Mod_Base_Vs_Tech %.9g %.9g %.9g %.9g %.9g",
           skSettings.bPayAsYouGo ? "yes" : "no", skSettings.uMaxQueue,
           FocDatabase::Has(uConstants, "Max_Build_Queue") ? "" : " (absent, default)",
           skSettings.fSpeedFactor, skSettings.afBaseVsTech[0],
           skSettings.afBaseVsTech[1], skSettings.afBaseVsTech[2], skSettings.afBaseVsTech[3],
           skSettings.afBaseVsTech[4]);
}

void MarkMembers()
{
    unsigned int uMembers = 0;
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const auto fnMember = [&](const char* pcName) {
            const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcName);
            if (uMember < skTables.uTypes && !(skTables.pcFlags[uMember] & kFlagMember))
            {
                skTables.pcFlags[uMember] |= kFlagMember;
                ++uMembers;
            }
            return true;
        };
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
        GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    }
    EawLog("galactic production: %u types, %u direct company or squadron members, sets %u bytes", skTables.uTypes,
           uMembers, (unsigned int)(skTables.uTypes * (3 + 3 * skTables.uPlayers)));
}

const char* const kapcEventNames[GalacticProduction::kEvents] = {"build", "complete", "cancel", "station"};

Entry* QueueSlot(unsigned int uPlanet, Domain eDomain, unsigned int** ppuLength)
{
    if (!skQueues.ppEntries || uPlanet >= skQueues.uPlanets || (unsigned int)eDomain >= GalacticProduction::kDomains)
    {
        return 0;
    }
    const size_t uSlot = (size_t)uPlanet * GalacticProduction::kDomains + (size_t)eDomain;
    *ppuLength = &skQueues.puLength[uSlot];
    return skQueues.ppEntries[uSlot];
}

Entry* GrowQueue(unsigned int uPlanet, Domain eDomain)
{
    const size_t uSlot = (size_t)uPlanet * GalacticProduction::kDomains + (size_t)eDomain;
    const unsigned int uCapacity = skQueues.puCapacity[uSlot];
    if (uCapacity >= kMostEntries)
    {
        return 0;
    }
    Entry* const pGrown = (Entry*)EawAlloc((size_t)uCapacity * 2 * sizeof(Entry));
    if (!pGrown)
    {
        return 0;
    }
    memcpy(pGrown, skQueues.ppEntries[uSlot], (size_t)skQueues.puLength[uSlot] * sizeof(Entry));
    EawFree(skQueues.ppEntries[uSlot]);
    skQueues.ppEntries[uSlot] = pGrown;
    skQueues.puCapacity[uSlot] = uCapacity * 2;
    return pGrown;
}

void Tell(GalacticProduction::Event eEvent, unsigned int uPlanet, Domain eDomain, const Entry& kEntry,
          const char* pcDetail, unsigned int uObject = GalacticAutoResolve::kNoObject)
{
    EawLog("galactic %s %u %u %s %s %s %s price %.9g frames %d serial %u%s", kapcEventNames[eEvent],
           GalacticClock::SyncFrame(), GalacticClock::ModeFrame(), PlanetName(uPlanet),
           GalacticProduction::DomainName(eDomain), PlayerName(kEntry.iPlayer), FocDatabase::Name(kEntry.uType),
           kEntry.fPrice, kEntry.iFull, kEntry.uSerial, pcDetail);
    if (eEvent != GalacticProduction::kEventStation)
    {
        GalacticScoring::Production(eEvent, uPlanet, kEntry.uType, uObject);
        GalacticAi::Produced(eEvent, kEntry, uObject);
    }
    GalacticSim::Emit(kapcEventNames[eEvent]);
}

float Paid(const Entry& kEntry)
{
    if (!kEntry.bPayAsYouGo)
    {
        return kEntry.fPrice;
    }
    if (!(kEntry.fSeconds > 0.0f))
    {
        return 0.0f;
    }
    float fDone = Fround(1.0f - Fround(kEntry.fLast / kEntry.fSeconds));
    fDone = fDone < 0.0f ? 0.0f : (fDone > 1.0f ? 1.0f : fDone);
    return Fround(kEntry.fPrice * fDone);
}

float FrameSeconds(int iFrames)
{
    return Fround((float)iFrames / (float)GalacticClock::kLogicFps);
}

void StartFront(Entry& kEntry)
{
    kEntry.uStart = GalacticClock::ModeFrame();
    kEntry.iCount = kEntry.iFull;
    kEntry.iRemaining = kEntry.iFull;
    kEntry.fLast = kEntry.fSeconds;
}

int Remaining(const Entry& kEntry)
{
    const unsigned int uMode = GalacticClock::ModeFrame();
    const unsigned int uElapsed = uMode > kEntry.uStart ? uMode - kEntry.uStart : 0;
    return uElapsed >= (unsigned int)kEntry.iCount ? 0 : kEntry.iCount - (int)uElapsed;
}

Entry RemoveAt(Entry* pQueue, unsigned int* puLength, unsigned int uIndex, bool bPromote)
{
    const Entry kRemoved = pQueue[uIndex];
    memmove(pQueue + uIndex, pQueue + uIndex + 1, (size_t)(*puLength - uIndex - 1) * sizeof(*pQueue));
    --*puLength;
    if (bPromote && uIndex == 0 && *puLength)
    {
        StartFront(pQueue[0]);
    }
    return kRemoved;
}

bool Enabled(const char* pcValue)
{
    const char* const pcText = pcValue ? pcValue : "";
    return !(SameName(pcText, "no") || SameName(pcText, "false") || SameName(pcText, "0"));
}

bool Stealth(Object uType, unsigned int uDepth)
{
    if (uType == kNone)
    {
        return false;
    }
    bool bStealth = FocDatabase::GetBool(uType, "Is_Stealth_Company", false);
    GalacticTypes::ForEachOwnAbility(uType, "Galactic_Stealth_Ability", [&](FocDatabase::Node uAbility) {
        bStealth = bStealth || Enabled(GalacticTypes::NodeValue(uAbility, "Initially_Enabled"));
    });
    if (bStealth || uDepth >= kMaxStealthDepth)
    {
        return bStealth;
    }
    unsigned int uMembers = 0;
    bool bAll = true;
    const auto fnMember = [&](const char* pcName) {
        const Object uChild = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        if (uChild != kNone && uChild != uType)
        {
            ++uMembers;
            bAll = Stealth(uChild, uDepth + 1) && bAll;
        }
        return true;
    };
    GalacticTypes::ForEachListItem(uType, "Company_Units", fnMember);
    GalacticTypes::ForEachListItem(uType, "Squadron_Units", fnMember);
    return uMembers > 0 && bAll;
}

float MaxGroundForces()
{
    return (float)FocCampaign::RuntimeGroundLimit();
}

bool GroundHeld(unsigned int uPlanet)
{
    unsigned int uLanded = 0;
    int iLanded = -1;
    bool bBase = false;
    int iOrbit = -1;
    int iStealthOrbit = -1;
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.uPlanet != uPlanet)
        {
            continue;
        }
        if (kObject.uKind == FocCampaign::kForceGarrison)
        {
            iLanded = uLanded++ == 0 ? kObject.iOwner : iLanded;
        }
        else if (kObject.uKind == FocCampaign::kForceGroundStructure)
        {
            bBase = true;
        }
    }
    static unsigned int auFleets[GalacticFleets::kMaxFleets];
    const unsigned int uFleets = GalacticFleets::OrbitOrder(uPlanet, auFleets, GalacticFleets::kMaxFleets);
    for (unsigned int f = 0; f < uFleets && iOrbit < 0; ++f)
    {
        for (unsigned int u = GalacticFleets::First(auFleets[f]); u < uObjects; u = GalacticFleets::Next(u))
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(u);
            if (!kObject.bAlive || kObject.uPlanet != uPlanet)
            {
                continue;
            }
            if (!Stealth(Shown(kObject), 0))
            {
                iOrbit = iOrbit < 0 ? kObject.iOwner : iOrbit;
            }
            else
            {
                iStealthOrbit = iStealthOrbit < 0 ? kObject.iOwner : iStealthOrbit;
            }
        }
    }
    const int iGround = bBase ? GalacticSim::Planet(uPlanet).iControlPlayer : iLanded;
    const int iOccupier = iOrbit >= 0 ? iOrbit : iStealthOrbit;
    return (float)uLanded >= MaxGroundForces() && iOccupier >= 0 && iOccupier != iGround;
}

int SpaceOwner(unsigned int uPlanet)
{
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    return kPlanet.uStation != kNone ? StationOwner(kPlanet) : -1;
}

bool StillAdmitted(unsigned int uPlanet, Domain eDomain, Object uType)
{
    int iGround = 0;
    int iStar = 0;
    RequiredLevels(uType, &iGround, &iStar);
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const int iSpaceLevel = kPlanet.uStation != kNone ? kPlanet.iStationLevel : 0;
    if (eDomain == GalacticProduction::kGround ? (unsigned int)iGround > (unsigned int)GroundLevelFor(uPlanet, -1)
                                               : (unsigned int)iStar > (unsigned int)iSpaceLevel)
    {
        return false;
    }
    Required kRequired;
    return ReadRequired(uType, kRequired) && HasStructures(uPlanet, kRequired) && HasOrbiting(uPlanet, uType);
}

bool PlacedElsewhere(Object uType)
{
    return HasBehavior(uType, "DUMMY_STAR_BASE") || HasBehavior(uType, "DUMMY_GROUND_BASE") ||
           HasBehavior(uType, "DUMMY_ORBITAL_STRUCTURE") || HasBehavior(uType, "DUMMY_GROUND_STRUCTURE");
}

void CreatedFleet(unsigned int uObject, bool bGuard = false)
{
    const int iFleet = GalacticFleets::Created(uObject, bGuard);
    const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(uObject);
    if (iFleet >= 0 && GalacticFleets::PotentialConflict((unsigned int)iFleet, kObject.uPlanet) &&
        !GalacticFleets::SkipsSpaceCombat((unsigned int)iFleet))
    {
        GalacticFleets::PullIn(kObject.uPlanet, (unsigned int)iFleet);
        if (!GalacticConflicts::Queued(kObject.uPlanet))
        {
            GalacticConflicts::Admit(kObject.uPlanet, GalacticConflicts::kSpace, GalacticConflicts::kProduction,
                                     kObject.iOwner, (unsigned int)iFleet);
        }
    }
}

int PlaceCompany(unsigned int uPlanet, int iOwner, Object uType, bool bOpen)
{
    Object uTransport = kNone;
    GalacticTypes::ForEachListItem(uType, "Company_Transport_Unit", [&](const char* pcName) {
        uTransport = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        return false;
    });
    bool bHostile = false;
    for (unsigned int k = 0; k < GalacticFleets::Alive() && !bHostile; ++k)
    {
        const unsigned int uFleet = GalacticFleets::AliveAt(k);
        const GalacticFleets::Fleet& kFleet = GalacticFleets::At(uFleet);
        bHostile = !kFleet.bOnLeg && kFleet.uPlanet == uPlanet && GalacticFleets::Enemies(iOwner, kFleet.iOwner) &&
                   !GalacticFleets::SkipsSpaceCombat(uFleet);
    }
    bool bLand = bOpen && GalacticFleets::Landed(uPlanet) < GalacticFleets::GroundCapacity();
    bool bStealth = Stealth(uTransport, 0);
    bool bGuard = false;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        const Object uUnit = FocDatabase::Find(FocDatabase::GameObjects, pcName);
        if (uUnit == kNone)
        {
            return true;
        }
        if (!bStealth && Stealth(uUnit, 0))
        {
            bStealth = true;
            bGuard = true;
        }
        if (FocDatabase::GetBool(uUnit, "Always_Spawn_In_Orbit", false) && (bStealth || !bHostile))
        {
            bLand = false;
        }
        return true;
    });
    if (bLand)
    {
        return GalacticSim::AddObject(uType, kNone, iOwner, uPlanet, FocCampaign::kForceGarrison);
    }
    const int iSerial = GalacticSim::AddObject(uTransport != kNone ? uTransport : uType, uType, iOwner, uPlanet,
                                               FocCampaign::kForceFleet);
    if (iSerial >= 0)
    {
        CreatedFleet((unsigned int)iSerial, bGuard);
    }
    return iSerial;
}

int Place(unsigned int uPlanet, int iOwner, Object uType, Object* auSeen, unsigned int uDepth)
{
    for (unsigned int i = 0; i < uDepth; ++i)
    {
        if (auSeen[i] == uType)
        {
            return -1;
        }
    }
    GalacticSim::SimPlanet& kPlanet = GalacticSim::EditPlanet(uPlanet);
    const bool bOpen = !kPlanet.bDestroyed && FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true);
    const bool bGroundStructure = HasBehavior(uType, "DUMMY_GROUND_STRUCTURE");
    if (HasBehavior(uType, "DUMMY_GROUND_BASE") || (!bOpen && bGroundStructure) || uDepth >= kMaxPlaceDepth)
    {
        return -1;
    }
    auSeen[uDepth] = uType;
    int iRecord = -1;
    if (HasBehavior(uType, "DUMMY_STAR_BASE"))
    {
        const int iLevel = Integer(uType, "Base_Level", 0);
        kPlanet.uStation = uType;
        kPlanet.iStationOwner = iOwner;
        kPlanet.iStationLevel = iLevel > 0 ? iLevel : 0;
        GalacticStory::Constructed(uPlanet, uType);
        GalacticStory::BaseRaised(uPlanet, kPlanet.iStationLevel, true);
    }
    else if (bGroundStructure)
    {
        iRecord = GalacticSim::AddObject(uType, kNone, iOwner, uPlanet, FocCampaign::kForceGroundStructure);
        GalacticSim::RefreshGroundBase(uPlanet);
    }
    else if (HasBehavior(uType, "DUMMY_ORBITAL_STRUCTURE"))
    {
        iRecord = GalacticSim::AddObject(uType, kNone, iOwner, uPlanet, FocCampaign::kForceOrbitalStructure);
    }
    else if (HasBehavior(uType, "DUMMY_GROUND_COMPANY"))
    {
        iRecord = PlaceCompany(uPlanet, iOwner, uType, bOpen);
    }
    else if (HasBehavior(uType, "DUMMY_SPACE_FIGHTER_SQUADRON") || HasBehavior(uType, "DUMMY_STARSHIP"))
    {
        iRecord = GalacticSim::AddObject(uType, kNone, iOwner, uPlanet, FocCampaign::kForceFleet);
        if (iRecord >= 0)
        {
            CreatedFleet((unsigned int)iRecord);
        }
    }
    if (iRecord >= 0)
    {
        GalacticStory::Constructed(uPlanet, uType);
        if (bGroundStructure)
        {
            GalacticStory::BaseRaised(uPlanet, GroundLevelFor(uPlanet, -1), false);
        }
    }
    const Object uExtra =
        FocDatabase::Find(FocDatabase::GameObjects, GalacticTypes::Text(uType, "Create_Additional_Object"));
    if (uExtra != kNone)
    {
        Place(uPlanet, iOwner, uExtra, auSeen, uDepth + 1);
    }
    return iRecord;
}

void ClearOrbitalStructures(unsigned int uPlanet)
{
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        GalacticSim::SimObject& kObject = GalacticSim::EditObject(i);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceOrbitalStructure)
        {
            kObject.bAlive = false;
            EawLog("galactic station %s clears %s object %u", PlanetName(uPlanet), FocDatabase::Name(kObject.uType),
                   kObject.uSerial);
        }
    }
}

void LogKindOffers(unsigned int uPlanet, int iPlayer, Domain eDomain, Kind eKind, const char* pcLabel)
{
    if (!GalacticSim::Verbose())
    {
        return;
    }
    GalacticProduction::Offer akOffers[kMaxStationOffers];
    const unsigned int uOffers = GalacticProduction::Offers(iPlayer, uPlanet, eDomain, akOffers, kMaxStationOffers);
    char acList[256];
    size_t uUsed = 0;
    acList[0] = 0;
    for (unsigned int i = 0; i < uOffers && uUsed < sizeof(acList); ++i)
    {
        if (CachedKind(akOffers[i].uType) == eKind)
        {
            const int iWritten = snprintf(acList + uUsed, sizeof(acList) - uUsed, " %s %s",
                                          FocDatabase::Name(akOffers[i].uType),
                                          GalacticProduction::GateName(akOffers[i].eGate));
            uUsed += iWritten > 0 ? (size_t)iWritten : 0;
        }
    }
    EawLog("galactic %s %s offers%s", pcLabel, PlanetName(uPlanet), acList[0] ? acList : " none");
}

const char* const kapcForceKinds[] = {"ground structure", "orbital structure", "garrison", "fleet"};

void Complete(unsigned int uPlanet, Domain eDomain, const Entry& kEntry)
{
    unsigned int* const puBuilt = PlayerCount(kEntry.iPlayer, kEntry.uType);
    char acDetail[160];
    const Kind eKind = CachedKind(kEntry.uType);
    if (eKind == kKindTech)
    {
        GalacticTech::SetTech(kEntry.iPlayer, Advances(kEntry.uType), true, true, FocDatabase::Name(kEntry.uType));
        if (puBuilt)
        {
            ++*puBuilt;
        }
        snprintf(acDetail, sizeof(acDetail), " tech target %d", Advances(kEntry.uType));
        Tell(GalacticProduction::kEventComplete, uPlanet, eDomain, kEntry, acDetail);
        LogKindOffers(uPlanet, kEntry.iPlayer, eDomain, kKindTech, "tech");
        return;
    }
    if (puBuilt)
    {
        ++*puBuilt;
    }
    Object auSeen[kMaxPlaceDepth];
    const int iRecord = Place(uPlanet, kEntry.iPlayer, kEntry.uType, auSeen, 0);
    if (eKind == kKindStarbase)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
        if (kPlanet.iStationLevel == 1)
        {
            ClearOrbitalStructures(uPlanet);
        }
        Tell(GalacticProduction::kEventComplete, uPlanet, eDomain, kEntry, "");
        snprintf(acDetail, sizeof(acDetail), " level %d owner %s", kPlanet.iStationLevel,
                 PlayerName(kPlanet.iStationOwner));
        Tell(GalacticProduction::kEventStation, uPlanet, eDomain, kEntry, acDetail);
        LogKindOffers(uPlanet, kEntry.iPlayer, GalacticProduction::kSpace, kKindStarbase, "station");
        return;
    }
    if (iRecord >= 0)
    {
        GalacticSim::EditObject((unsigned int)iRecord).fPaid = kEntry.fPrice;
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt((unsigned int)iRecord);
        snprintf(acDetail, sizeof(acDetail), " object %u %s %s%s%s", kObject.uSerial,
                 kapcForceKinds[kObject.uKind < 4 ? kObject.uKind : 3], FocDatabase::Name(kObject.uType),
                 kObject.uCarries != kNone ? " carries " : "",
                 kObject.uCarries != kNone ? FocDatabase::Name(kObject.uCarries) : "");
    }
    else if (PlacedElsewhere(kEntry.uType))
    {
        snprintf(acDetail, sizeof(acDetail), " placed elsewhere");
    }
    else
    {
        const float fRefund = Paid(kEntry);
        GalacticEconomy::AdjustCredits(kEntry.iPlayer, fRefund);
        snprintf(acDetail, sizeof(acDetail), " not placed, refund %.9g credits %.9g", fRefund,
                 GalacticSim::Player((unsigned int)kEntry.iPlayer).fCredits);
    }
    Tell(GalacticProduction::kEventComplete, uPlanet, eDomain, kEntry, acDetail,
         iRecord >= 0 ? (unsigned int)iRecord : GalacticAutoResolve::kNoObject);
}

bool ServiceFront(unsigned int uPlanet, Domain eDomain, bool bStarbaseBlocked)
{
    unsigned int* puLength = 0;
    Entry* const pQueue = QueueSlot(uPlanet, eDomain, &puLength);
    if (!pQueue || !*puLength)
    {
        return true;
    }
    Entry& kFront = pQueue[0];
    const Kind eKind = CachedKind(kFront.uType);
    if ((eDomain == GalacticProduction::kSpace && eKind != kKindStarbase && SpaceOwner(uPlanet) != kFront.iPlayer) ||
        (eKind == kKindStarbase && bStarbaseBlocked && !GalacticConflicts::Queued(uPlanet)))
    {
        const Entry kCancelled = RemoveAt(pQueue, puLength, 0, true);
        Tell(GalacticProduction::kEventCancel, uPlanet, eDomain, kCancelled,
             eKind == kKindStarbase ? " front blocked by a fleet in orbit" : " front without its station owner");
        if (eKind == kKindStarbase)
        {
            GalacticSim::Notice kNotice = {};
            kNotice.uKind = GalacticSim::kNoticeInterrupted;
            kNotice.uPlanet = uPlanet;
            kNotice.iPlayer = kCancelled.iPlayer;
            GalacticSim::Notify(kNotice);
        }
        return false;
    }
    const int iRemaining = Remaining(kFront);
    if (iRemaining == 0)
    {
        if (eDomain == GalacticProduction::kGround && GroundHeld(uPlanet))
        {
            return true;
        }
        const Entry kFinished = RemoveAt(pQueue, puLength, 0, false);
        Complete(uPlanet, eDomain, kFinished);
        if (*puLength)
        {
            StartFront(pQueue[0]);
        }
        return true;
    }
    const float fCurrent = FrameSeconds(iRemaining);
    if (kFront.bPayAsYouGo && kFront.fSeconds > 0.0f)
    {
        const float fElapsed = kFront.fLast > fCurrent ? Fround(kFront.fLast - fCurrent) : 0.0f;
        const float fDue = Fround(kFront.fPrice * Fround(fElapsed / kFront.fSeconds));
        float fPay = fDue;
        if (Human(kFront.iPlayer) ? !(GalacticSim::Player((unsigned int)kFront.iPlayer).fCredits >= fDue)
                                  : !GalacticAi::Bill(kFront, fDue, &fPay))
        {
            kFront.uStart = GalacticClock::ModeFrame();
            kFront.iCount = GalacticProduction::Frames(kFront.fLast);
            return true;
        }
        GalacticEconomy::AdjustCredits(kFront.iPlayer, -fPay, false);
    }
    kFront.fLast = fCurrent;
    kFront.iRemaining = iRemaining;
    return true;
}
}

void GalacticProduction::Begin()
{
    End();
    ReadSettings();
    skTables.uTypes = FocDatabase::ObjectCount();
    skTables.uPlayers = GalacticSim::Players();
    const size_t uSets = (size_t)skTables.uTypes * skTables.uPlayers;
    skTables.pcFlags = (unsigned char*)EawAlloc(skTables.uTypes ? skTables.uTypes : 1);
    skTables.pcInfo = (unsigned char*)EawAlloc(skTables.uTypes ? skTables.uTypes : 1);
    skTables.pcKind = (unsigned char*)EawAlloc(skTables.uTypes ? skTables.uTypes : 1);
    skTables.pcAffiliated = (unsigned char*)EawAlloc(uSets ? uSets : 1);
    skTables.pcUnlocked = (unsigned char*)EawAlloc(uSets ? uSets : 1);
    skTables.pcLocked = (unsigned char*)EawAlloc(uSets ? uSets : 1);
    skQueues.uPlanets = GalacticSim::Planets();
    const size_t uQueues = (size_t)skQueues.uPlanets * kDomains;
    skQueues.ppEntries = (Entry**)EawAlloc((uQueues ? uQueues : 1) * sizeof(Entry*));
    skQueues.puCapacity = (unsigned int*)EawAlloc((uQueues ? uQueues : 1) * sizeof(unsigned int));
    skQueues.puLength = (unsigned int*)EawAlloc((uQueues ? uQueues : 1) * sizeof(unsigned int));
    bool bEntries = skQueues.ppEntries && skQueues.puCapacity;
    if (skQueues.ppEntries)
    {
        memset(skQueues.ppEntries, 0, (uQueues ? uQueues : 1) * sizeof(Entry*));
    }
    for (size_t q = 0; bEntries && q < uQueues; ++q)
    {
        skQueues.ppEntries[q] = (Entry*)EawAlloc(kFirstEntries * sizeof(Entry));
        skQueues.puCapacity[q] = kFirstEntries;
        bEntries = skQueues.ppEntries[q] != 0;
    }
    skQueues.puBuilt = (unsigned int*)EawAlloc((uSets ? uSets : 1) * sizeof(unsigned int));
    skTables.uPlanets = GalacticSim::Planets();
    skTables.piTechHolder = (int*)EawAlloc((skTables.uPlanets ? skTables.uPlanets : 1) * sizeof(int));
    if (!skTables.pcFlags || !skTables.pcInfo || !skTables.pcKind || !skTables.pcAffiliated || !skTables.pcUnlocked ||
        !skTables.pcLocked || !bEntries || !skQueues.puLength || !skQueues.puBuilt || !skTables.piTechHolder)
    {
        EawLog("galactic production: out of memory for the type sets and queues (%u types, %u players, %u planets)",
               skTables.uTypes, skTables.uPlayers, skQueues.uPlanets);
        End();
        return;
    }
    memset(skQueues.puLength, 0, (uQueues ? uQueues : 1) * sizeof(unsigned int));
    memset(skQueues.puBuilt, 0, (uSets ? uSets : 1) * sizeof(unsigned int));
    EawLog("galactic production: queues %u planets x %u domains, %u entries each to start, growing as needed",
           skQueues.uPlanets, (unsigned int)kDomains, kFirstEntries);
    memset(skTables.pcFlags, 0, skTables.uTypes);
    memset(skTables.pcInfo, 0, skTables.uTypes);
    memset(skTables.pcKind, 0, skTables.uTypes);
    memset(skTables.pcAffiliated, 0, uSets);
    memset(skTables.pcUnlocked, 0, uSets);
    memset(skTables.pcLocked, 0, uSets);
    MarkMembers();
    for (unsigned int p = 0; p < skTables.uPlanets; ++p)
    {
        skTables.piTechHolder[p] = -1;
        if (!GalacticSim::Planet(p).bBackground)
        {
            GalacticProduction::RefreshTechPrice(p, false, false);
            LogPlanetAbilities(p);
        }
    }
}

void GalacticProduction::End()
{
    EawFree(skTables.pcFlags);
    EawFree(skTables.pcInfo);
    EawFree(skTables.pcKind);
    EawFree(skTables.pcAffiliated);
    EawFree(skTables.pcUnlocked);
    EawFree(skTables.pcLocked);
    for (size_t q = 0; skQueues.ppEntries && q < (size_t)skQueues.uPlanets * kDomains; ++q)
    {
        EawFree(skQueues.ppEntries[q]);
    }
    EawFree(skQueues.ppEntries);
    EawFree(skQueues.puCapacity);
    EawFree(skQueues.puLength);
    EawFree(skQueues.puBuilt);
    EawFree(skTables.piTechHolder);
    memset(&skTables, 0, sizeof(skTables));
    memset(&skQueues, 0, sizeof(skQueues));
}

const char* GalacticProduction::GateName(Gate eGate)
{
    return (unsigned int)eGate < kGates ? kapcGateNames[eGate] : "?";
}

const char* GalacticProduction::DomainName(Domain eDomain)
{
    return eDomain == kGround ? "ground" : "space";
}

bool GalacticProduction::TypeDomain(FocDatabase::Object uType, Domain* peDomain)
{
    if (uType == kNone)
    {
        return false;
    }
    Kind eKind = kKindUnit;
    const unsigned char ucInfo = Info(uType, &eKind);
    if (ucInfo & (kInfoGround | kInfoSpace))
    {
        *peDomain = (ucInfo & kInfoGround) ? kGround : kSpace;
        return true;
    }
    return false;
}

GalacticProduction::Gate GalacticProduction::Admit(int iPlayer, unsigned int uPlanet, FocDatabase::Object uType,
                                                   Domain eDomain)
{
    const Request kRequest = {iPlayer, uPlanet, uType, eDomain, false, false};
    return Check(kRequest);
}

float GalacticProduction::Price(int iPlayer, unsigned int uPlanet, FocDatabase::Object uType)
{
    if (!ValidPlayer(iPlayer) || uPlanet >= GalacticSim::Planets() || uType == kNone)
    {
        return 0.0f;
    }
    float fPrice = Fround(Cost(uType) * ReductionMultiplier(iPlayer, uPlanet, uType, true));
    fPrice = Fround(fPrice *
                    CorruptionMultiplier(iPlayer, uPlanet, "Corruption_Galactic_Production_Price_Multipliers"));
    if (Advances(uType) > 0)
    {
        fPrice = Fround(fPrice * TechPurchaseMultiplier(iPlayer));
    }
    if (fPrice > 0.0f && fPrice < 1.0f)
    {
        fPrice = 1.0f;
    }
    return Fround(JsMath::RoundHalfAway(fPrice));
}

float GalacticProduction::Seconds(int iPlayer, unsigned int uPlanet, FocDatabase::Object uType)
{
    if (!ValidPlayer(iPlayer) || uPlanet >= GalacticSim::Planets() || uType == kNone)
    {
        return 0.0f;
    }
    float fSeconds = Fround(FocDatabase::GetFloat(uType, "Build_Time_Seconds", 0.0f) * skSettings.fSpeedFactor);
    fSeconds = Fround(fSeconds * ReductionMultiplier(iPlayer, uPlanet, uType, false));
    Domain eDomain = kGround;
    const int iLevel = StationLevelFor(uPlanet, iPlayer);
    if (TypeDomain(uType, &eDomain) && eDomain == kSpace && iLevel >= 1)
    {
        const long long iDifference = (long long)iLevel - Integer(uType, "Tech_Level", 0) - 1;
        if (iDifference >= 0)
        {
            fSeconds = Fround(fSeconds * skSettings.afBaseVsTech[iDifference < 4 ? (int)iDifference : 4]);
        }
    }
    if (!Human(iPlayer))
    {
        fSeconds = Fround(fSeconds * GalacticSim::Start().kDifficulty.fBuildTimeMultiplier);
    }
    fSeconds =
        Fround(fSeconds * CorruptionMultiplier(iPlayer, uPlanet, "Corruption_Galactic_Production_Time_Multipliers"));
    if (FocDatabase::GetBool(uType, "Build_Time_Reduced_By_Multiple_Factories", false))
    {
        Required kRequired;
        unsigned int uFactories = 0;
        if (ParseRequired(uType, kRequired))
        {
            const unsigned int uObjects = GalacticSim::Objects();
            for (unsigned int i = 0; i < uObjects; ++i)
            {
                const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
                if (!kObject.bAlive || kObject.uPlanet != uPlanet || !Structure(kObject))
                {
                    continue;
                }
                for (unsigned int g = 0; g < kRequired.uGroups; ++g)
                {
                    for (unsigned int a = 0; a < kRequired.auCount[g]; ++a)
                    {
                        uFactories += kRequired.aauType[g][a] == kObject.uType ? 1 : 0;
                    }
                }
            }
        }
        fSeconds = Fround(fSeconds / (float)(uFactories > 1 ? uFactories : 1));
    }
    return fSeconds;
}

int GalacticProduction::PlaceObject(unsigned int uPlanet, int iOwner, Object uType)
{
    if (uPlanet >= GalacticSim::Planets() || uType == kNone)
    {
        return -1;
    }
    Object auSeen[kMaxPlaceDepth];
    return Place(uPlanet, iOwner, uType, auSeen, 0);
}

int GalacticProduction::Frames(float fSeconds)
{
    const float fFrames = Fround(fSeconds * (float)GalacticClock::kLogicFps);
    if (!(fFrames > 0.0f))
    {
        return 0;
    }
    return fFrames >= 2147483520.0f ? 2147483520 : (int)fFrames;
}

int GalacticProduction::PopulationCap(int iPlayer)
{
    if (!ValidPlayer(iPlayer) || !UsesCap(iPlayer))
    {
        return 0;
    }
    int iCap = Integer(FactionOf(iPlayer), "Base_Population_Capacity", 0);
    const unsigned int uPlanets = GalacticSim::Planets();
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        if (kPlanet.bBackground)
        {
            continue;
        }
        iCap += kPlanet.iOwner == iPlayer ? Integer(kPlanet.uType, "Additional_Population_Capacity", 0) : 0;
        iCap += (kPlanet.uStation != kNone && StationOwner(kPlanet) == iPlayer)
                    ? Integer(kPlanet.uStation, "Additional_Population_Capacity", 0)
                    : 0;
    }
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int i = 0; i < uObjects; ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        iCap += (kObject.bAlive && kObject.iOwner == iPlayer)
                    ? Integer(Shown(kObject), "Additional_Population_Capacity", 0)
                    : 0;
    }
    return iCap;
}

int GalacticProduction::PopulationUsed(int iPlayer)
{
    if (!ValidPlayer(iPlayer) || !UsesCap(iPlayer))
    {
        return 0;
    }
    return OwnedPopulation(iPlayer) + QueuedPopulation(iPlayer);
}

bool GalacticProduction::PopulationRoom(int iPlayer, int* piRoom)
{
    *piRoom = 0;
    if (!ValidPlayer(iPlayer) || !UsesCap(iPlayer))
    {
        return false;
    }
    *piRoom = PopulationCap(iPlayer) - OwnedPopulation(iPlayer);
    return true;
}

bool GalacticProduction::StillFits(int iPlayer, int iPlanet, FocDatabase::Object uType)
{
    int iRoom = 0;
    Domain eDomain = kSpace;
    if (!TypeDomain(uType, &eDomain) ||
        (PopulationRoom(iPlayer, &iRoom) && TypePopulation(uType) > (iRoom > 0 ? iRoom : 0)))
    {
        return false;
    }
    return iPlanet < 0 || CachedKind(uType) != kKindStructure ||
           !SlotsFull((unsigned int)iPlanet, eDomain == kGround, 0);
}

bool GalacticProduction::IsTech(FocDatabase::Object uType)
{
    return Advances(uType) > 0;
}

unsigned int GalacticProduction::Offers(int iPlayer, unsigned int uPlanet, Domain eDomain, Offer* pOut,
                                        unsigned int uMax)
{
    if (!ValidPlayer(iPlayer) || uPlanet >= GalacticSim::Planets() || !pOut)
    {
        return 0;
    }
    unsigned int uWritten = 0;
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount && uWritten < uMax; ++i)
    {
        const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
        if (!Candidate(uType, iPlayer, eDomain))
        {
            continue;
        }
        const Gate eCapability = Capability(iPlayer, uPlanet, uType, eDomain, false);
        bool bLocked = false;
        if (eCapability != kGateNone)
        {
            if (Capability(iPlayer, uPlanet, uType, eDomain, true) != kGateNone)
            {
                continue;
            }
            bLocked = true;
        }
        Offer& kOffer = pOut[uWritten++];
        kOffer.uType = uType;
        kOffer.eGate = bLocked ? eCapability : Admit(iPlayer, uPlanet, uType, eDomain);
        kOffer.fPrice = Price(iPlayer, uPlanet, uType);
        kOffer.bLocked = bLocked;
        kOffer.bTop = Integer(uType, "GUI_Row", -1) == 0;
    }
    std::stable_partition(pOut, pOut + uWritten, [](const Offer& kOffer) { return kOffer.bTop; });
    return uWritten;
}

void GalacticProduction::LogOffers()
{
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const unsigned int uPlanets = GalacticSim::Planets();
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int p = 0; p < uPlanets; ++p)
    {
        const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(p);
        const int iPlayer = kPlanet.iOwner;
        if (kPlanet.bBackground || !ValidPlayer(iPlayer) || kStart.akPlayers[iPlayer].iHome < 0)
        {
            continue;
        }
        const char* const pcPlanet = FocDatabase::Name(kPlanet.uType);
        const char* const pcFaction = FocDatabase::Name(FactionOf(iPlayer));
        for (unsigned int d = 0; d < kDomains; ++d)
        {
            const Domain eDomain = (Domain)d;
            unsigned int uListed = 0;
            for (unsigned int i = 0; i < uCount; ++i)
            {
                const Object uType = FocDatabase::At(FocDatabase::GameObjects, i);
                if (!Candidate(uType, iPlayer, eDomain))
                {
                    continue;
                }
                const Gate eCapability = Capability(iPlayer, p, uType, eDomain, false);
                const bool bLocked =
                    eCapability != kGateNone && Capability(iPlayer, p, uType, eDomain, true) == kGateNone;
                const float fPrice = Price(iPlayer, p, uType);
                if (eCapability != kGateNone && !bLocked)
                {
                    EawLog("galactic refused %s %s %s %s %.9g %s", pcPlanet, DomainName(eDomain), pcFaction,
                           FocDatabase::Name(uType), fPrice, GateName(eCapability));
                    continue;
                }
                ++uListed;
                const float fSeconds = Seconds(iPlayer, p, uType);
                EawLog("galactic offer %s %s %s %s %.9g %s row %s seconds %.9g frames %d%s", pcPlanet,
                       DomainName(eDomain), pcFaction, FocDatabase::Name(uType), fPrice,
                       GateName(bLocked ? eCapability : Admit(iPlayer, p, uType, eDomain)),
                       Integer(uType, "GUI_Row", -1) == 0 ? "top" : "bottom", fSeconds, Frames(fSeconds),
                       bLocked ? " in production" : "");
            }
            EawLog("galactic offers %s %s %s: %u listed", pcPlanet, DomainName(eDomain), pcFaction, uListed);
        }
    }
    for (unsigned int i = 0; i < GalacticSim::Players(); ++i)
    {
        if (kStart.akPlayers[i].iHome >= 0)
        {
            EawLog("galactic population %s cap %d used %d", FocDatabase::Name(FactionOf((int)i)),
                   PopulationCap((int)i), PopulationUsed((int)i));
        }
    }
}

unsigned int GalacticProduction::MaxQueue()
{
    return skSettings.uMaxQueue;
}

bool GalacticProduction::PayAsYouGo(int iPlayer)
{
    return !Human(iPlayer) || skSettings.bPayAsYouGo;
}

unsigned int GalacticProduction::QueuedCount(unsigned int uPlanet, Domain eDomain)
{
    unsigned int uCount = 0;
    Queue(uPlanet, eDomain, &uCount);
    return uCount;
}

unsigned int GalacticProduction::BuiltCount(int iPlayer, FocDatabase::Object uType)
{
    const unsigned int* const puBuilt = PlayerCount(iPlayer, uType);
    return puBuilt ? *puBuilt : 0;
}

const GalacticProduction::Entry* GalacticProduction::Queue(unsigned int uPlanet, Domain eDomain, unsigned int* pCount)
{
    unsigned int* puLength = 0;
    const Entry* const pQueue = QueueSlot(uPlanet, eDomain, &puLength);
    *pCount = pQueue ? *puLength : 0;
    return pQueue;
}

float GalacticProduction::Progress(const Entry& kEntry)
{
    if (!(kEntry.fSeconds > 0.0f))
    {
        return 1.0f;
    }
    const float fDone = Fround(1.0f - Fround(kEntry.fLast / kEntry.fSeconds));
    return fDone < 0.0f ? 0.0f : (fDone > 1.0f ? 1.0f : fDone);
}

const char* GalacticProduction::EventName(Event eEvent)
{
    return (unsigned int)eEvent < kEvents ? kapcEventNames[eEvent] : "?";
}

bool GalacticProduction::Buy(int iPlayer, unsigned int uPlanet, Domain eDomain, FocDatabase::Object uType,
                             unsigned int* puSerial)
{
    unsigned int* puLength = 0;
    Entry* pQueue = ValidPlayer(iPlayer) && uType != kNone ? QueueSlot(uPlanet, eDomain, &puLength) : 0;
    if (!pQueue)
    {
        EawLog("galactic refuse: buy needs a player, a planet, a domain and a type (player %d planet %u domain %d)",
               iPlayer, uPlanet, (int)eDomain);
        return false;
    }
    const Gate eGate = Admit(iPlayer, uPlanet, uType, eDomain);
    if (eGate != kGateNone)
    {
        EawLog("galactic refuse %s %s %s", PlanetName(uPlanet), FocDatabase::Name(uType), GateName(eGate));
        return false;
    }
    if (*puLength == skQueues.puCapacity[(size_t)uPlanet * kDomains + (size_t)eDomain])
    {
        pQueue = GrowQueue(uPlanet, eDomain);
        if (!pQueue)
        {
            EawLog("galactic refuse %s %s: out of memory for a queue of %u entries", PlanetName(uPlanet),
                   FocDatabase::Name(uType), *puLength + 1);
            return false;
        }
    }
    Entry& kEntry = pQueue[*puLength];
    kEntry.uType = uType;
    kEntry.fPrice = Price(iPlayer, uPlanet, uType);
    kEntry.fSeconds = Seconds(iPlayer, uPlanet, uType);
    kEntry.iFull = Frames(kEntry.fSeconds);
    kEntry.iPlayer = iPlayer;
    kEntry.uSerial = ++skQueues.uSerial;
    kEntry.bPayAsYouGo = PayAsYouGo(iPlayer);
    StartFront(kEntry);
    if (!kEntry.bPayAsYouGo)
    {
        GalacticEconomy::AdjustCredits(iPlayer, -kEntry.fPrice, false);
    }
    ++*puLength;
    char acDetail[96];
    snprintf(acDetail, sizeof(acDetail), " index %u seconds %.9g credits %.9g", *puLength - 1, kEntry.fSeconds,
             GalacticSim::Player((unsigned int)iPlayer).fCredits);
    if (puSerial)
    {
        *puSerial = kEntry.uSerial;
    }
    Tell(kEventBuild, uPlanet, eDomain, kEntry, acDetail);
    return true;
}

bool GalacticProduction::Cancel(int iPlayer, unsigned int uPlanet, Domain eDomain, unsigned int uIndex,
                                FocDatabase::Object uType)
{
    unsigned int* puLength = 0;
    Entry* const pQueue = ValidPlayer(iPlayer) ? QueueSlot(uPlanet, eDomain, &puLength) : 0;
    if (!pQueue || uIndex >= *puLength || uType == kNone || pQueue[uIndex].uType != uType ||
        GalacticSim::Planet(uPlanet).iOwner != iPlayer || pQueue[uIndex].iPlayer != iPlayer)
    {
        EawLog("galactic cancel refused: player %d planet %u domain %d index %u of %u type %s", iPlayer, uPlanet,
               (int)eDomain, uIndex, pQueue ? *puLength : 0u, uType != kNone ? FocDatabase::Name(uType) : "-");
        return false;
    }
    const float fRefund = Paid(pQueue[uIndex]);
    GalacticEconomy::AdjustCredits(iPlayer, fRefund);
    const Entry kCancelled = RemoveAt(pQueue, puLength, uIndex, true);
    char acDetail[96];
    snprintf(acDetail, sizeof(acDetail), " index %u refund %.9g credits %.9g", uIndex, fRefund,
             GalacticSim::Player((unsigned int)iPlayer).fCredits);
    Tell(kEventCancel, uPlanet, eDomain, kCancelled, acDetail);
    return true;
}

void GalacticProduction::Service(unsigned int uPlanet)
{
    if (uPlanet >= skQueues.uPlanets)
    {
        return;
    }
    const Domain aeOrder[kDomains] = {kGround, kSpace};
    for (unsigned int d = 0; d < kDomains; ++d)
    {
        unsigned int* puLength = 0;
        Entry* const pQueue = QueueSlot(uPlanet, aeOrder[d], &puLength);
        for (unsigned int n = *puLength; n > 0; --n)
        {
            if (!StillAdmitted(uPlanet, aeOrder[d], pQueue[n - 1].uType))
            {
                const Entry kCancelled = RemoveAt(pQueue, puLength, n - 1, true);
                Tell(kEventCancel, uPlanet, aeOrder[d], kCancelled, " revalidation");
            }
        }
    }
    bool bStarbaseBlocked = false;
    unsigned int uSpace = 0;
    const Entry* const pSpace = Queue(uPlanet, kSpace, &uSpace);
    if (uSpace && CachedKind(pSpace[0].uType) == kKindStarbase)
    {
        bStarbaseBlocked = StarbaseBlocked(uPlanet, pSpace[0].iPlayer);
    }
    for (unsigned int d = 0; d < kDomains; ++d)
    {
        if (!ServiceFront(uPlanet, aeOrder[d], bStarbaseBlocked))
        {
            return;
        }
    }
}

void GalacticProduction::StopQueues(unsigned int uPlanet)
{
    const Domain aeOrder[kDomains] = {kGround, kSpace};
    for (unsigned int d = 0; d < kDomains; ++d)
    {
        unsigned int* puLength = 0;
        Entry* const pQueue = QueueSlot(uPlanet, aeOrder[d], &puLength);
        if (!pQueue)
        {
            return;
        }
        const unsigned int uCount = *puLength;
        *puLength = 0;
        for (unsigned int i = 0; i < uCount; ++i)
        {
            Tell(kEventCancel, uPlanet, aeOrder[d], pQueue[i], " stopped");
        }
    }
}

bool GalacticProduction::PlanetRestricts(unsigned int uPlanet, FocDatabase::Object uType)
{
    return uPlanet < GalacticSim::Planets() && Restricted(uPlanet, uType);
}

bool GalacticProduction::IsAffiliated(FocDatabase::Object uType, int iPlayer)
{
    return Affiliated(uType, iPlayer);
}

bool GalacticProduction::IsStealth(FocDatabase::Object uType)
{
    return Stealth(uType, 0);
}

bool GalacticProduction::IsBuiltOnGround(FocDatabase::Object uType)
{
    return BuiltOnGround(uType);
}

float GalacticProduction::TechPriceMultiplier(int iPlayer)
{
    return TechPurchaseMultiplier(iPlayer);
}

void GalacticProduction::RefreshTechPrice(unsigned int uPlanet, bool bOwnership, bool bRemove)
{
    float fReduction = 0.0f;
    if (!skTables.piTechHolder || uPlanet >= skTables.uPlanets || !TechReduction(uPlanet, &fReduction))
    {
        return;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const bool bEnabled = !bRemove && !kPlanet.bDestroyed && (bOwnership || !Intimidated(uPlanet));
    const int iHolder = bEnabled ? kPlanet.iOwner : -1;
    if (iHolder == skTables.piTechHolder[uPlanet])
    {
        return;
    }
    EawLog("galactic tech price %s reduction %.9g holder %s -> %s (ownership %d remove %d)",
           GalacticSim::PlanetName(uPlanet), fReduction, GalacticSim::PlayerName(skTables.piTechHolder[uPlanet]),
           GalacticSim::PlayerName(iHolder), bOwnership ? 1 : 0, bRemove ? 1 : 0);
    skTables.piTechHolder[uPlanet] = iHolder;
}

int GalacticProduction::GroundBaseLevel(unsigned int uPlanet, int iPlayer)
{
    return uPlanet < GalacticSim::Planets() ? GroundLevelFor(uPlanet, iPlayer) : 0;
}

int GalacticProduction::StationLevel(unsigned int uPlanet, int iPlayer)
{
    return uPlanet < GalacticSim::Planets() ? StationLevelFor(uPlanet, iPlayer) : 0;
}

void GalacticProduction::RequiredBases(FocDatabase::Object uType, int* piGround, int* piStar)
{
    RequiredLevels(uType, piGround, piStar);
}

bool GalacticProduction::IsMember(FocDatabase::Object uType)
{
    return Member(uType);
}

bool GalacticProduction::Unlocked(int iPlayer, FocDatabase::Object uType)
{
    const unsigned char* const pc = PlayerSet(skTables.pcUnlocked, iPlayer, uType);
    return pc && *pc;
}

void GalacticProduction::SetUnlocked(int iPlayer, FocDatabase::Object uType, bool bUnlocked)
{
    unsigned char* const pc = PlayerSet(skTables.pcUnlocked, iPlayer, uType);
    if (pc)
    {
        *pc = bUnlocked ? 1 : 0;
    }
}

bool GalacticProduction::Locked(int iPlayer, FocDatabase::Object uType)
{
    const unsigned char* const pc = PlayerSet(skTables.pcLocked, iPlayer, uType);
    return pc && *pc;
}

void GalacticProduction::SetLocked(int iPlayer, FocDatabase::Object uType, bool bLocked)
{
    unsigned char* const pc = PlayerSet(skTables.pcLocked, iPlayer, uType);
    if (pc)
    {
        *pc = bLocked ? 1 : 0;
    }
}
