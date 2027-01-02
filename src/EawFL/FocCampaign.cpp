#include "EawFL/FocCampaign.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticTypes.h"

#include <float.h>
#include <math.h>
#include <string.h>

#include <algorithm>

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;
using GalacticTypes::Allied;

const unsigned int kMaxTupleFields = 3;
const unsigned int kMaxEffectDepth = 8;
const unsigned int kMaxForceDepth = 32;
const int kMaxGroundLimit = 1024;
const int kMaxRuntimeGroundLimit = 1000000;
const size_t kTokenSize = 256;
const float kMaxCoordinate = 100000.0f;

enum TypeKind
{
    kKindNone,
    kKindSkip,
    kKindStation,
    kKindGroundStructure,
    kKindOrbitalStructure,
    kKindCompany,
    kKindSquadron,
    kKindStarship
};

struct Work
{
    float afSpaceLevel[FocCampaign::kMaxPlanets];
    unsigned char* pcStealth;
    unsigned int uStealth;
    unsigned int uGroundLimit;
    bool bRefused;
};

enum StealthState
{
    kStealthUnknown,
    kStealthOpen,
    kStealthNo,
    kStealthYes
};

struct Tuple
{
    char aacField[kMaxTupleFields][kTokenSize];
    unsigned int uCount;
};

struct Limits
{
    bool bLongItem;
    bool bBadTuple;
    bool bManyRoutes;
    bool bManyPlayers;
    bool bManySpecials;
};

Limits sLimits;

char Upper(char ch)
{
    return (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
}

bool SameNoCase(const char* a, const char* b)
{
    if (!a || !b)
    {
        return false;
    }
    while (*a && Upper(*a) == Upper(*b))
    {
        ++a;
        ++b;
    }
    return *a == 0 && *b == 0;
}

const char* Str(Object uObject, const char* pcTag)
{
    const char* const pcValue = FocDatabase::Get(uObject, pcTag);
    return pcValue ? pcValue : "";
}

template <typename Fn>
void ForEachListItem(Object uObject, const char* pcTag, Fn fnItem)
{
    const unsigned int uCount = FocDatabase::CountValues(uObject, pcTag);
    char acToken[kTokenSize];
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const char* p = FocDatabase::Value(uObject, pcTag, i);
        while ((p = FocNumbers::NextToken(p, " ,|", acToken, sizeof(acToken))) != 0)
        {
            if (!acToken[0])
            {
                sLimits.bLongItem = true;
            }
            else if (!fnItem(acToken))
            {
                return;
            }
        }
    }
}

bool ListHas(Object uObject, const char* pcTag, const char* pcWanted)
{
    bool bFound = false;
    ForEachListItem(uObject, pcTag, [&](const char* pcItem) {
        bFound = SameNoCase(pcItem, pcWanted);
        return !bFound;
    });
    return bFound;
}

template <typename Fn>
void ForEachTuple(Object uObject, const char* pcTag, unsigned int uFields, Fn fnTuple)
{
    const unsigned int uCount = FocDatabase::CountValues(uObject, pcTag);
    Tuple kTuple;
    char acToken[kTokenSize];
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const char* p = FocDatabase::Value(uObject, pcTag, i);
        kTuple.uCount = 0;
        bool bValid = true;
        while ((p = FocNumbers::NextToken(p, " ,", acToken, sizeof(acToken))) != 0)
        {
            if (!acToken[0])
            {
                sLimits.bLongItem = true;
                bValid = false;
            }
            else if (kTuple.uCount < kMaxTupleFields)
            {
                memcpy(kTuple.aacField[kTuple.uCount], acToken, sizeof(acToken));
            }
            ++kTuple.uCount;
        }
        if (!bValid || kTuple.uCount != uFields)
        {
            EawLog("campaign %s: %s '%s' needs %u fields, skipped", FocDatabase::Name(uObject), pcTag,
                   FocDatabase::Value(uObject, pcTag, i), uFields);
            sLimits.bBadTuple = true;
            continue;
        }
        fnTuple(kTuple);
    }
}

bool StrictNumber(const char* pcText, double* pdOut)
{
    if (!FocNumbers::ParseNumber(pcText, pdOut))
    {
        const char* p = pcText;
        while (FocNumbers::IsSpace(*p))
        {
            ++p;
        }
        *pdOut = 0.0;
        return *p == 0;
    }
    const char* p = pcText;
    while (FocNumbers::IsSpace(*p))
    {
        ++p;
    }
    if (*p == '+' || *p == '-')
    {
        ++p;
    }
    if (strncmp(p, "Infinity", 8) == 0)
    {
        p += 8;
    }
    else
    {
        while ((*p >= '0' && *p <= '9') || *p == '.')
        {
            ++p;
        }
        if (*p == 'e' || *p == 'E')
        {
            ++p;
            if (*p == '+' || *p == '-')
            {
                ++p;
            }
            while (*p >= '0' && *p <= '9')
            {
                ++p;
            }
        }
    }
    while (FocNumbers::IsSpace(*p))
    {
        ++p;
    }
    return *p == 0;
}

unsigned int Crc(const char* pcText)
{
    while (FocNumbers::IsSpace(*pcText))
    {
        ++pcText;
    }
    size_t uLen = strlen(pcText);
    while (uLen && FocNumbers::IsSpace(pcText[uLen - 1]))
    {
        --uLen;
    }
    unsigned int c = 0xFFFFFFFFu;
    for (size_t i = 0; i < uLen; ++i)
    {
        c ^= (unsigned char)Upper(pcText[i]);
        for (int k = 0; k < 8; ++k)
        {
            c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
        }
    }
    return c ^ 0xFFFFFFFFu;
}

Object Faction(const char* pcName)
{
    return FocDatabase::Find(FocDatabase::Factions, pcName);
}

Object Type(const char* pcName)
{
    return (pcName && pcName[0]) ? FocDatabase::Find(FocDatabase::GameObjects, pcName) : kNone;
}

bool FactionBool(Object uFaction, const char* pcTag)
{
    return uFaction != kNone && FocDatabase::GetBool(uFaction, pcTag, false);
}

Object Neutral()
{
    const unsigned int uCount = FocDatabase::Count(FocDatabase::Factions);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uFaction = FocDatabase::At(FocDatabase::Factions, i);
        if (FocDatabase::GetBool(uFaction, "Is_Neutral", false))
        {
            return uFaction;
        }
    }
    return kNone;
}

TypeKind KindOf(Object uType)
{
    static const struct
    {
        const char* pcFlag;
        TypeKind eKind;
    } kKinds[] = {
        {"DUMMY_GROUND_BASE", kKindSkip},
        {"DUMMY_STAR_BASE", kKindStation},
        {"DUMMY_GROUND_STRUCTURE", kKindGroundStructure},
        {"DUMMY_ORBITAL_STRUCTURE", kKindOrbitalStructure},
        {"DUMMY_GROUND_COMPANY", kKindCompany},
        {"DUMMY_SPACE_FIGHTER_SQUADRON", kKindSquadron},
        {"DUMMY_STARSHIP", kKindStarship},
    };
    for (unsigned int i = 0; i < sizeof(kKinds) / sizeof(kKinds[0]); ++i)
    {
        if (ListHas(uType, "Behavior", kKinds[i].pcFlag))
        {
            return kKinds[i].eKind;
        }
    }
    return kKindNone;
}

bool Yes(const char* pcValue)
{
    return FocNumbers::ParseBool(pcValue, true);
}

bool Stealth(Work& kWork, Object uType, unsigned int uDepth)
{
    unsigned char* const pcState = uType < kWork.uStealth ? &kWork.pcStealth[uType] : 0;
    if (pcState && *pcState != kStealthUnknown)
    {
        return *pcState == kStealthYes;
    }
    bool bStealth = FocDatabase::GetBool(uType, "Is_Stealth_Company", false);
    const unsigned int uSubs = FocDatabase::CountSubs(uType, "Abilities");
    for (unsigned int s = 0; s < uSubs; ++s)
    {
        for (FocDatabase::Node n = FocDatabase::FirstChild(FocDatabase::Sub(uType, "Abilities", s)); n != kNone;
             n = FocDatabase::NextSibling(n))
        {
            if (SameNoCase(FocDatabase::NodeTag(n), "Galactic_Stealth_Ability"))
            {
                const FocDatabase::Node uEnabled = FocDatabase::NodeChild(n, "Initially_Enabled");
                if (Yes(uEnabled != kNone ? FocDatabase::NodeText(uEnabled) : 0) && !bStealth)
                {
                    bStealth = true;
                }
            }
        }
    }
    if (!pcState)
    {
        return bStealth;
    }
    *pcState = bStealth ? kStealthYes : kStealthOpen;
    if (uDepth >= kMaxEffectDepth)
    {
        *pcState = bStealth ? kStealthYes : kStealthNo;
        return bStealth;
    }
    unsigned int uMembers = 0;
    bool bAll = true;
    const auto fnMember = [&](const char* pcName) {
        const Object uChild = Type(pcName);
        if (uChild != kNone && uChild != uType)
        {
            ++uMembers;
            bAll = Stealth(kWork, uChild, uDepth + 1) && bAll;
        }
        return true;
    };
    ForEachListItem(uType, "Company_Units", fnMember);
    ForEachListItem(uType, "Squadron_Units", fnMember);
    const bool bResult = bStealth || (uMembers > 0 && bAll);
    *pcState = bResult ? kStealthYes : kStealthNo;
    return bResult;
}

bool SurfaceReachable(const FocCampaign::Planet& kPlanet)
{
    return FocDatabase::GetBool(kPlanet.uType, "Planet_Surface_Accessible", true);
}

int AddForce(FocCampaign::Start& kStart, unsigned int uPlanet, unsigned int uKind, Object uType, Object uCarries,
             Object uOwner)
{
    if (kStart.uForces == FocCampaign::kMaxForces)
    {
        ++kStart.uForcesRefused;
        return -1;
    }
    const FocCampaign::Force kForce = {uPlanet, uKind, uType, uCarries, uOwner, -1, false};
    kStart.akForces[kStart.uForces] = kForce;
    return (int)kStart.uForces++;
}

Object Shown(const FocCampaign::Force& kForce)
{
    return kForce.uCarries != kNone ? kForce.uCarries : kForce.uType;
}

bool FleetSkips(Work& kWork, const FocCampaign::Force& kForce)
{
    if (kForce.uCarries == kNone && ListHas(kForce.uType, "Behavior", "TRANSPORT"))
    {
        return false;
    }
    return Stealth(kWork, Shown(kForce), 0);
}

void ClearSpaceStructures(FocCampaign::Start& kStart, unsigned int uPlanet)
{
    for (unsigned int f = 0; f < kStart.uForces; ++f)
    {
        FocCampaign::Force& kForce = kStart.akForces[f];
        if (kForce.uPlanet == uPlanet && kForce.uKind == FocCampaign::kForceOrbitalStructure)
        {
            EawLog("campaign %s: %s at %s cleared by a starbase below level 2", FocDatabase::Name(kStart.uCampaign),
                   FocDatabase::Name(kForce.uType), FocDatabase::Name(kStart.akPlanets[uPlanet].uType));
            kForce.uKind = FocCampaign::kForceKinds;
        }
    }
}

void Refuse(FocCampaign::Start& kStart, Work& kWork, Object uType, const char* pcWhy)
{
    EawLog("campaign %s: starting force %s refused: %s", FocDatabase::Name(kStart.uCampaign), FocDatabase::Name(uType),
           pcWhy);
    kWork.bRefused = true;
}

int StarbaseLimit(const FocCampaign::Planet& kPlanet)
{
    const int iMax = FocDatabase::GetInt(kPlanet.uType, "Max_Space_Base", FocCampaign::kMaxStationLevel);
    return iMax > FocCampaign::kMaxStationLevel ? iMax : FocCampaign::kMaxStationLevel;
}

bool BaseLevelFits(const FocCampaign::Planet& kPlanet, Object uType, int* piLevel)
{
    *piLevel = FocDatabase::GetInt(uType, "Base_Level", 0);
    return FocDatabase::Has(uType, "Base_Level") && *piLevel >= 1 && *piLevel <= StarbaseLimit(kPlanet);
}

bool AdmitRecord(FocCampaign::Start& kStart, unsigned int uPlanet, Object uType)
{
    int iLevel = 0;
    if (!ListHas(uType, "Behavior", "DUMMY_STAR_BASE") || BaseLevelFits(kStart.akPlanets[uPlanet], uType, &iLevel))
    {
        return true;
    }
    EawLog("campaign %s: %s at %s Base_Level '%s' outside 1..%d, record skipped", FocDatabase::Name(kStart.uCampaign),
           FocDatabase::Name(uType), FocDatabase::Name(kStart.akPlanets[uPlanet].uType), Str(uType, "Base_Level"),
           StarbaseLimit(kStart.akPlanets[uPlanet]));
    return false;
}

int PlaceOnce(FocCampaign::Start& kStart, Work& kWork, unsigned int uPlanet, Object uOwner, Object uType)
{
    FocCampaign::Planet& kPlanet = kStart.akPlanets[uPlanet];
    const TypeKind eKind = KindOf(uType);
    if (eKind == kKindSkip)
    {
        Refuse(kStart, kWork, uType, "a direct DUMMY_GROUND_BASE record");
        return -1;
    }
    if (eKind == kKindStation)
    {
        int iLevel = 0;
        if (!BaseLevelFits(kPlanet, uType, &iLevel))
        {
            Refuse(kStart, kWork, uType, "missing or invalid Base_Level");
            return -1;
        }
        if (iLevel < 2)
        {
            ClearSpaceStructures(kStart, uPlanet);
        }
        kPlanet.uStation = uType;
        kPlanet.uStationOwner = uOwner;
        kPlanet.iStationLevel = iLevel;
        kWork.afSpaceLevel[uPlanet] = (float)iLevel;
        return -1;
    }
    if (eKind == kKindGroundStructure)
    {
        return SurfaceReachable(kPlanet)
                   ? AddForce(kStart, uPlanet, FocCampaign::kForceGroundStructure, uType, kNone, uOwner)
                   : -1;
    }
    if (eKind == kKindOrbitalStructure)
    {
        return AddForce(kStart, uPlanet, FocCampaign::kForceOrbitalStructure, uType, kNone, uOwner);
    }
    if (eKind == kKindSquadron || eKind == kKindStarship)
    {
        return AddForce(kStart, uPlanet, FocCampaign::kForceFleet, uType, kNone, uOwner);
    }
    if (eKind != kKindCompany)
    {
        return -1;
    }
    Object uTransport = kNone;
    ForEachListItem(uType, "Company_Transport_Unit", [&](const char* pcName) {
        uTransport = Type(pcName);
        return false;
    });
    bool bHostile = false;
    unsigned int uLanded = 0;
    for (unsigned int f = 0; f < kStart.uForces; ++f)
    {
        const FocCampaign::Force& kForce = kStart.akForces[f];
        if (kForce.uPlanet != uPlanet)
        {
            continue;
        }
        if (kForce.uKind == FocCampaign::kForceFleet && !bHostile && GalacticTypes::Enemies(uOwner, kForce.uOwner) &&
            !FleetSkips(kWork, kForce))
        {
            bHostile = true;
        }
        if (kForce.uKind == FocCampaign::kForceGarrison)
        {
            ++uLanded;
        }
    }
    bool bLand = SurfaceReachable(kPlanet) && uLanded < kWork.uGroundLimit;
    bool bStealth = uTransport != kNone && Stealth(kWork, uTransport, 0);
    bool bGuard = false;
    ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
        const Object uUnit = Type(pcName);
        if (uUnit == kNone)
        {
            return true;
        }
        if (!bStealth && Stealth(kWork, uUnit, 0))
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
        return AddForce(kStart, uPlanet, FocCampaign::kForceGarrison, uType, kNone, uOwner);
    }
    const int iForce =
        AddForce(kStart, uPlanet, FocCampaign::kForceFleet, uTransport != kNone ? uTransport : uType, uType, uOwner);
    if (iForce >= 0)
    {
        kStart.akForces[iForce].bGuard = bGuard;
    }
    return iForce;
}

int PlaceForce(FocCampaign::Start& kStart, Work& kWork, unsigned int uPlanet, Object uOwner, Object uType)
{
    Object auSeen[kMaxForceDepth];
    int iPrimary = -1;
    for (unsigned int uDepth = 0; !kWork.bRefused; ++uDepth)
    {
        for (unsigned int i = 0; i < uDepth; ++i)
        {
            if (auSeen[i] == uType)
            {
                Refuse(kStart, kWork, uType, "a cyclic Create_Additional_Object chain");
                return iPrimary;
            }
        }
        if (uDepth >= kMaxForceDepth)
        {
            Refuse(kStart, kWork, uType, "a Create_Additional_Object chain over 32 objects");
            return iPrimary;
        }
        auSeen[uDepth] = uType;
        const int iRecord = PlaceOnce(kStart, kWork, uPlanet, uOwner, uType);
        if (uDepth == 0)
        {
            iPrimary = iRecord;
        }
        const char* const pcExtra = Str(uType, "Create_Additional_Object");
        if (!pcExtra[0])
        {
            break;
        }
        const Object uExtra = Type(pcExtra);
        if (uExtra == kNone)
        {
            Refuse(kStart, kWork, uType, "an unknown Create_Additional_Object type");
            break;
        }
        uType = uExtra;
    }
    return iPrimary;
}

Object Controller(const FocCampaign::Start& kStart, Work& kWork, unsigned int uPlanet, Object uNeutral,
                  unsigned int* puBy)
{
    const FocCampaign::Planet& kPlanet = kStart.akPlanets[uPlanet];
    for (unsigned int f = kStart.uForces; f-- > 0;)
    {
        if (kStart.akForces[f].uPlanet == uPlanet && kStart.akForces[f].uKind == FocCampaign::kForceGroundStructure)
        {
            *puBy = FocCampaign::kByBase;
            return kStart.akForces[f].uOwner;
        }
    }
    for (unsigned int f = 0; f < kStart.uForces; ++f)
    {
        if (kStart.akForces[f].uPlanet == uPlanet && kStart.akForces[f].uKind == FocCampaign::kForceGarrison)
        {
            *puBy = FocCampaign::kByTroops;
            return kStart.akForces[f].uOwner;
        }
    }
    const Object uOwner = Faction(kPlanet.pcOwner);
    if (kPlanet.uStation != kNone && kWork.afSpaceLevel[uPlanet] > 0.0f)
    {
        *puBy = FocCampaign::kByStarbase;
        return kPlanet.uStationOwner != kNone ? kPlanet.uStationOwner : uOwner;
    }
    if (!SurfaceReachable(kPlanet))
    {
        for (unsigned int f = 0; f < kStart.uForces; ++f)
        {
            const FocCampaign::Force& kForce = kStart.akForces[f];
            if (kForce.uPlanet == uPlanet && kForce.uKind == FocCampaign::kForceFleet && kForce.uOwner != kNone &&
                !FleetSkips(kWork, kForce))
            {
                *puBy = FocCampaign::kByOrbit;
                return kForce.uOwner;
            }
        }
    }
    if (FocDatabase::GetBool(kPlanet.uType, "Planet_Retains_Residual_Influence", true) && uOwner != kNone)
    {
        *puBy = uOwner == uNeutral ? FocCampaign::kByNeutral : FocCampaign::kByResidual;
        return uOwner;
    }
    float fLeaning = FocDatabase::GetFloat(kPlanet.uType, "Political_Control", 0.0f);
    fLeaning = fLeaning < 0.0f ? 0.0f : (fLeaning > 5.0f ? 5.0f : fLeaning);
    const Object uLeaning = Faction(Str(kPlanet.uType, "Political_Faction"));
    if (fLeaning > 0.0f && uLeaning != kNone)
    {
        *puBy = FocCampaign::kByLeaning;
        return uLeaning;
    }
    *puBy = FocCampaign::kByNeutral;
    return uNeutral;
}

int PlanetAt(const FocCampaign::Start& kStart, const char* pcName)
{
    const Object uType = Type(pcName);
    for (unsigned int i = 0; uType != kNone && i < kStart.uPlanets; ++i)
    {
        if (kStart.akPlanets[i].uType == uType)
        {
            return (int)i;
        }
    }
    return -1;
}

void AddPlayer(FocCampaign::Start& kStart, Object uFaction)
{
    if (uFaction == kNone)
    {
        return;
    }
    for (unsigned int i = 0; i < kStart.uPlayers; ++i)
    {
        if (kStart.akPlayers[i].uFaction == uFaction)
        {
            return;
        }
    }
    if (kStart.uPlayers < FocCampaign::kMaxPlayers)
    {
        FocCampaign::Player& kPlayer = kStart.akPlayers[kStart.uPlayers++];
        kPlayer.uFaction = uFaction;
        kPlayer.iHome = -1;
    }
    else
    {
        sLimits.bManyPlayers = true;
    }
}

void Discover(FocCampaign::Start& kStart, FocCampaign::Player& kPlayer)
{
    const Object uViewer = kPlayer.uFaction;
    const bool bBenefits = FactionBool(uViewer, "Benefits_From_Corruption");
    bool abQualified[FocCampaign::kMaxPlanets] = {};
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        const FocCampaign::Planet& kPlanet = kStart.akPlanets[i];
        kPlayer.abDiscovered[i] = false;
        if (kPlanet.bBackground)
        {
            kPlayer.abDiscovered[i] = true;
            continue;
        }
        const Object uOwner = Faction(kPlanet.pcOwner);
        const int iStrength = (uOwner != kNone && FactionBool(uOwner, "Is_Neutral")) ? 0 : 1;
        const bool bCorrupted = kPlanet.iCorruption != -1 && bBenefits;
        if ((iStrength > 0 && uOwner != kNone && uOwner == uViewer) || bCorrupted)
        {
            kPlayer.abDiscovered[i] = true;
            abQualified[i] = true;
        }
    }
    const Object uCampaign = kStart.uCampaign;
    if (FocDatabase::Has(uCampaign, "Planet_Auto_Reveal") && !FocDatabase::GetBool(uCampaign, "Planet_Auto_Reveal", false))
    {
        return;
    }
    const float fRange = FocCampaign::MoveRange();
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        for (unsigned int j = i + 1; j < kStart.uPlanets; ++j)
        {
            const FocCampaign::Planet& kA = kStart.akPlanets[i];
            const FocCampaign::Planet& kB = kStart.akPlanets[j];
            if (kA.bBackground || kB.bBackground)
            {
                continue;
            }
            float fDist = 0.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float d = kA.afPos[k] - kB.afPos[k];
                fDist += d * d;
            }
            if (fRange == 0.0f || fDist < fRange * fRange)
            {
                if (abQualified[i])
                {
                    kPlayer.abDiscovered[j] = true;
                }
                if (abQualified[j])
                {
                    kPlayer.abDiscovered[i] = true;
                }
            }
        }
    }
    for (unsigned int r = 0; r < kStart.uRoutes; ++r)
    {
        const FocCampaign::Route& kRoute = kStart.akRoutes[r];
        if (abQualified[kRoute.uA])
        {
            kPlayer.abDiscovered[kRoute.uB] = true;
        }
        if (abQualified[kRoute.uB])
        {
            kPlayer.abDiscovered[kRoute.uA] = true;
        }
    }
}

bool FactionText(Object uCampaign, const char* pcTag, Object uFaction, char* acOut, size_t uSize)
{
    bool bFound = false;
    acOut[0] = 0;
    ForEachTuple(uCampaign, pcTag, 2, [&](const Tuple& kTuple) {
        if (!bFound && SameNoCase(kTuple.aacField[0], FocDatabase::Name(uFaction)))
        {
            bFound = true;
            strncpy(acOut, kTuple.aacField[1], uSize - 1);
            acOut[uSize - 1] = 0;
        }
    });
    return bFound;
}

bool WholeNumber(Object uObject, const char* pcTag, const char* pcText, double* pdOut)
{
    double dValue = 0.0;
    if (!FocNumbers::ParseNumber(pcText, &dValue))
    {
        const char* p = pcText;
        while (FocNumbers::IsSpace(*p))
        {
            ++p;
        }
        const bool bNegative = *p == '-';
        p += (*p == '+' || *p == '-') ? 1 : 0;
        dValue = _strnicmp(p, "inf", 3) == 0 ? (bNegative ? -9.0e18 : 9.0e18) : 0.0;
    }
    if (dValue > 9.0e18 || dValue < -9.0e18)
    {
        dValue = dValue < 0.0 ? -9.0e18 : 9.0e18;
    }
    if (dValue != floor(dValue))
    {
        EawLog("campaign %s: %s value '%s' is not a whole number, record skipped", FocDatabase::Name(uObject), pcTag,
               pcText);
        sLimits.bBadTuple = true;
        return false;
    }
    *pdOut = dValue;
    return true;
}

int ToInt(double dValue)
{
    if (dValue >= 2147483647.0)
    {
        return 2147483647;
    }
    if (dValue <= -2147483648.0)
    {
        return (-2147483647 - 1);
    }
    return (int)dValue;
}

double FactionNumber(Object uCampaign, const char* pcTag, Object uFaction, double dDefault)
{
    bool bFound = false;
    double dResult = dDefault;
    ForEachTuple(uCampaign, pcTag, 2, [&](const Tuple& kTuple) {
        double dValue = 0.0;
        if (!bFound && WholeNumber(uCampaign, pcTag, kTuple.aacField[1], &dValue) &&
            SameNoCase(kTuple.aacField[0], FocDatabase::Name(uFaction)))
        {
            bFound = true;
            dResult = dValue;
        }
    });
    return dResult;
}

const char* const kDifficultyFile = "DATA\\XML\\DIFFICULTYADJUSTMENTS.XML";
const char* const kapcDifficulties[] = {"Easy_Default", "Normal_Default", "Hard_Default"};
int siDifficulty = 1;

float NodeNumber(FocDatabase::Node uNode, const char* pcTag)
{
    const FocDatabase::Node uChild = FocDatabase::NodeChild(uNode, pcTag);
    if (uChild == kNone)
    {
        return 1.0f;
    }
    double dValue = 0.0;
    if (!StrictNumber(FocDatabase::NodeText(uChild), &dValue) || !(dValue >= 0.0) || dValue > FLT_MAX)
    {
        EawLog("difficulty %s: %s '%s' is not a number from 0 to %g, using 1", FocDatabase::NodeName(uNode), pcTag,
               FocDatabase::NodeText(uChild), FLT_MAX);
        return 1.0f;
    }
    return (float)dValue;
}

bool ReadDifficulty(const char* pcName, FocCampaign::Difficulty* pOut)
{
    pOut->fCreditMultiplier = 1.0f;
    pOut->fBuildTimeMultiplier = 1.0f;
    pOut->fBribeMultiplier = 1.0f;
    const FocDatabase::Node uRoot = FocDatabase::FileRoot(kDifficultyFile);
    for (FocDatabase::Node n = FocDatabase::FirstChild(uRoot); uRoot != kNone && n != kNone;
         n = FocDatabase::NextSibling(n))
    {
        if (SameNoCase(FocDatabase::NodeTag(n), "Difficulty_Adjustment") && SameNoCase(FocDatabase::NodeName(n), pcName))
        {
            pOut->fCreditMultiplier = NodeNumber(n, "Credit_Multiplier");
            pOut->fBuildTimeMultiplier = NodeNumber(n, "Galactic_Build_Time_Multiplier");
            pOut->fBribeMultiplier = NodeNumber(n, "Bribe_Cost_Multiplier");
            return true;
        }
    }
    return false;
}

void SetupPlayer(FocCampaign::Start& kStart, FocCampaign::Player& kPlayer)
{
    const Object uCampaign = kStart.uCampaign;
    const Object uFaction = kPlayer.uFaction;
    kPlayer.bHuman = uFaction == kStart.uFaction;
    FactionText(uCampaign, "AI_Player_Control", uFaction, kPlayer.acAi, sizeof(kPlayer.acAi));
    const double dCredits = FactionNumber(uCampaign, "Starting_Credits", uFaction, 0.0);
    kPlayer.fCredits = dCredits < -FLT_MAX ? -FLT_MAX : (dCredits > FLT_MAX ? FLT_MAX : (float)dCredits);
    if (dCredits < -FLT_MAX || dCredits > FLT_MAX)
    {
        EawLog("campaign %s: %s Starting_Credits %g outside -%g..%g", FocDatabase::Name(uCampaign),
               FocDatabase::Name(uFaction), dCredits, FLT_MAX, FLT_MAX);
    }
    kPlayer.iTech = ToInt(FactionNumber(uCampaign, "Starting_Tech_Level", uFaction, 0.0));
    kPlayer.iMaxTech = ToInt(FactionNumber(uCampaign, "Max_Tech_Level", uFaction, 5.0));
    if (kPlayer.iTech < 0 || kPlayer.iTech > kPlayer.iMaxTech)
    {
        EawLog("campaign %s: %s Starting_Tech_Level %d outside 0..%d", FocDatabase::Name(uCampaign),
               FocDatabase::Name(uFaction), kPlayer.iTech, kPlayer.iMaxTech);
    }
}

void ReadSpecials(FocCampaign::Start& kStart)
{
    ForEachTuple(kStart.uCampaign, "Special_Case_Production", 3, [&](const Tuple& kTuple) {
        const Object uFaction = Faction(kTuple.aacField[0]);
        const int iPlanet = PlanetAt(kStart, kTuple.aacField[1]);
        const Object uType = Type(kTuple.aacField[2]);
        if (uFaction == kNone || iPlanet < 0 || uType == kNone ||
            !FocDatabase::GetBool(uType, "Build_Requires_Initial_Placement", false))
        {
            ++kStart.uSpecialsSkipped;
            return;
        }
        for (unsigned int i = 0; i < kStart.uSpecials; ++i)
        {
            if (kStart.akSpecials[i].uPlanet == (unsigned int)iPlanet && kStart.akSpecials[i].uType == uType)
            {
                return;
            }
        }
        if (kStart.uSpecials == FocCampaign::kMaxSpecials)
        {
            sLimits.bManySpecials = true;
            ++kStart.uSpecialsSkipped;
            return;
        }
        const FocCampaign::Special kSpecial = {(unsigned int)iPlanet, uFaction, uType};
        kStart.akSpecials[kStart.uSpecials++] = kSpecial;
    });
}

bool AddStory(FocCampaign::Start& kStart, const char* pcFaction, const char* pcFile)
{
    const char* const pcCampaign = FocDatabase::Name(kStart.uCampaign);
    const Object uFaction = Faction(pcFaction);
    unsigned int uPlayer = 0;
    while (uPlayer < kStart.uPlayers && kStart.akPlayers[uPlayer].uFaction != uFaction)
    {
        ++uPlayer;
    }
    if (uFaction == kNone || uPlayer == kStart.uPlayers)
    {
        EawLog("campaign %s: no active player %s, its story plot %s is not loaded", pcCampaign, pcFaction, pcFile);
        return false;
    }
    if (strlen(pcFile) >= FocCampaign::kStoryNameSize || kStart.uStories == FocCampaign::kMaxStories)
    {
        EawLog("campaign %s: story plot '%.127s' refused, the limits are %u plots and %u characters", pcCampaign, pcFile,
               FocCampaign::kMaxStories, FocCampaign::kStoryNameSize - 1);
        return true;
    }
    FocCampaign::Story& kStory = kStart.akStories[kStart.uStories++];
    kStory.uPlayer = uPlayer;
    strcpy_s(kStory.acFile, pcFile);
    return true;
}

void ReadStories(FocCampaign::Start& kStart)
{
    static const char* const kapcRoutes[][2] = {{"Good_Side_Name", "Rebel_Story_Name"},
                                                {"Evil_Side_Name", "Empire_Story_Name"},
                                                {"Corrupt_Side_Name", "Underworld_Story_Name"}};
    char acFile[kTokenSize];
    for (unsigned int i = 0; i < sizeof(kapcRoutes) / sizeof(kapcRoutes[0]); ++i)
    {
        FocNumbers::Trim(Str(kStart.uCampaign, kapcRoutes[i][1]), acFile, sizeof(acFile));
        if (!FocNumbers::IsPlaceholder(acFile))
        {
            char acFaction[kTokenSize];
            FocNumbers::Trim(Str(FocDatabase::TheConstants(), kapcRoutes[i][0]), acFaction, sizeof(acFaction));
            AddStory(kStart, acFaction, acFile);
        }
    }
    char acFaction[kTokenSize] = "";
    ForEachListItem(kStart.uCampaign, "Story_Name", [&](const char* pcItem) {
        if (!acFaction[0])
        {
            strcpy_s(acFaction, pcItem);
            return true;
        }
        const bool bActive = AddStory(kStart, acFaction, pcItem);
        acFaction[0] = 0;
        return bActive;
    });
    if (acFaction[0])
    {
        EawLog("campaign %s: Story_Name has no plot after %s", FocDatabase::Name(kStart.uCampaign), acFaction);
    }
}

Object Variant(const char* pcSet, Object uFaction)
{
    Object uBest = kNone;
    unsigned int uBestCrc = 0;
    const unsigned int uCount = FocDatabase::Count(FocDatabase::Campaigns);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uCampaign = FocDatabase::At(FocDatabase::Campaigns, i);
        if (SameNoCase(Str(uCampaign, "Campaign_Set"), pcSet) &&
            SameNoCase(Str(uCampaign, "Starting_Active_Player"), FocDatabase::Name(uFaction)))
        {
            const unsigned int uCrc = Crc(FocDatabase::Name(uCampaign));
            if (uBest == kNone || uCrc < uBestCrc)
            {
                uBest = uCampaign;
                uBestCrc = uCrc;
            }
        }
    }
    return uBest;
}
}

bool FocCampaign::Build(FocDatabase::Object uCampaign, Start* pStart)
{
    Work* const pWork = (Work*)EawAlloc(sizeof(Work));
    if (!pWork)
    {
        EawLog("campaign %s: out of memory", FocDatabase::Name(uCampaign));
        return false;
    }
    memset(pStart, 0, sizeof(*pStart));
    memset(pWork, 0, sizeof(*pWork));
    memset(&sLimits, 0, sizeof(sLimits));
    pWork->uStealth = FocDatabase::ObjectCount();
    pWork->pcStealth = (unsigned char*)EawAlloc((size_t)pWork->uStealth + 1);
    if (!pWork->pcStealth)
    {
        EawLog("campaign %s: out of memory", FocDatabase::Name(uCampaign));
        EawFree(pWork);
        return false;
    }
    memset(pWork->pcStealth, kStealthUnknown, (size_t)pWork->uStealth + 1);
    Start& kStart = *pStart;
    kStart.uCampaign = uCampaign;
    pWork->uGroundLimit = GroundLimit(kMaxGroundLimit);
    if (!FocDatabase::Has(FocDatabase::TheConstants(), "MaximumFleetMovementDistance"))
    {
        EawLog("campaign %s: GameConstants has no MaximumFleetMovementDistance, using 1", FocDatabase::Name(uCampaign));
    }
    kStart.uFaction = Faction(Str(uCampaign, "Starting_Active_Player"));
    kStart.uLocal = kNone;
    bool bTooMany = false;
    ForEachListItem(uCampaign, "Locations", [&](const char* pcName) {
        const Object uType = Type(pcName);
        if (uType == kNone || PlanetAt(kStart, FocDatabase::Name(uType)) >= 0)
        {
            return true;
        }
        if (kStart.uPlanets == kMaxPlanets)
        {
            bTooMany = true;
            return false;
        }
        Planet& kPlanet = kStart.akPlanets[kStart.uPlanets++];
        kPlanet.uType = uType;
        kPlanet.bBackground = !ListHas(uType, "Behavior", "PLANET") && !ListHas(uType, "GalacticBehavior", "PLANET");
        float afPos[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        const unsigned int uPos = FocDatabase::GetFloatList(uType, "Galactic_Position", afPos, 4);
        if (uPos != 3 && !kPlanet.bBackground)
        {
            EawLog("campaign %s: planet %s Galactic_Position '%s' is not x, y, z", FocDatabase::Name(uCampaign),
                   FocDatabase::Name(uType), Str(uType, "Galactic_Position"));
            pWork->bRefused = true;
        }
        for (unsigned int k = 0; k < 3; ++k)
        {
            kPlanet.afPos[k] = (uPos == 3 && afPos[k] == afPos[k])
                                   ? std::max(-kMaxCoordinate, std::min(afPos[k], kMaxCoordinate))
                                   : 0.0f;
        }
        kPlanet.bSelectable = ListHas(uType, "Behavior", "SELECTABLE");
        kPlanet.iCorruption = -1;
        kPlanet.uStation = kNone;
        kPlanet.uStationOwner = kNone;
        kPlanet.uControlBy = kByNone;
        return true;
    });
    if (bTooMany)
    {
        EawLog("campaign %s: more than %u locations, the rest ignored", FocDatabase::Name(uCampaign), kMaxPlanets);
    }
    ForEachListItem(uCampaign, "Trade_Routes", [&](const char* pcName) {
        const Object uRoute = FocDatabase::Find(FocDatabase::TradeRoutes, pcName);
        if (uRoute == kNone)
        {
            return true;
        }
        const int iA = PlanetAt(kStart, Str(uRoute, "Point_A"));
        const int iB = PlanetAt(kStart, Str(uRoute, "Point_B"));
        if (iA < 0 || iB < 0)
        {
            return true;
        }
        if (kStart.uRoutes == kMaxRoutes)
        {
            sLimits.bManyRoutes = true;
            return false;
        }
        const Route kRoute = {uRoute, (unsigned int)iA, (unsigned int)iB};
        kStart.akRoutes[kStart.uRoutes++] = kRoute;
        return true;
    });

    ReadSpecials(kStart);
    kStart.iDifficulty = siDifficulty;
    kStart.pcDifficulty = kapcDifficulties[siDifficulty];
    if (!ReadDifficulty(kStart.pcDifficulty, &kStart.kDifficulty))
    {
        EawLog("campaign difficulty %s is not in DifficultyAdjustments.xml, its multipliers are 1", kStart.pcDifficulty);
    }
    const Object uNeutral = Neutral();
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        kStart.akPlanets[i].pcOwner = uNeutral != kNone ? FocDatabase::Name(uNeutral) : 0;
    }
    for (unsigned int i = 0; i < kStart.uPlanets && !pWork->bRefused; ++i)
    {
        int iOrder = -1;
        ForEachTuple(uCampaign, "Starting_Forces", 3, [&](const Tuple& kTuple) {
            ++iOrder;
            if (pWork->bRefused || PlanetAt(kStart, kTuple.aacField[1]) != (int)i)
            {
                return;
            }
            const Object uType = Type(kTuple.aacField[2]);
            const Object uFaction = Faction(kTuple.aacField[0]);
            if (uType == kNone || uFaction == kNone || !AdmitRecord(kStart, i, uType))
            {
                return;
            }
            const int iRecord = PlaceForce(kStart, *pWork, i, uFaction, uType);
            if (iRecord >= 0)
            {
                kStart.akForces[iRecord].iBorn = iOrder;
            }
        });
    }
    unsigned int uKept = 0;
    for (unsigned int f = 0; f < kStart.uForces; ++f)
    {
        if (kStart.akForces[f].uKind != kForceKinds)
        {
            kStart.akForces[uKept++] = kStart.akForces[f];
        }
    }
    kStart.uForces = uKept;
    if (pWork->bRefused)
    {
        EawLog("campaign %s: refused", FocDatabase::Name(uCampaign));
        EawFree(pWork->pcStealth);
        EawFree(pWork);
        return false;
    }
    if (kStart.uForcesRefused)
    {
        EawLog("campaign %s: more than %u starting records, %u ignored", FocDatabase::Name(uCampaign), kMaxForces,
               kStart.uForcesRefused);
    }
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        Planet& kPlanet = kStart.akPlanets[i];
        if (!kPlanet.bBackground)
        {
            const Object uOwner = Controller(kStart, *pWork, i, uNeutral, &kPlanet.uControlBy);
            kPlanet.pcOwner = uOwner != kNone ? FocDatabase::Name(uOwner) : 0;
        }
        if (kPlanet.iCorruption == -1 && FactionBool(Faction(kPlanet.pcOwner), "Benefits_From_Corruption"))
        {
            kPlanet.iCorruption = 3;
        }
    }
    ForEachTuple(uCampaign, "Corruption_Level_Override", 2, [&](const Tuple& kTuple) {
        const int iPlanet = PlanetAt(kStart, kTuple.aacField[0]);
        double dValue = 0.0;
        if (iPlanet >= 0 && WholeNumber(uCampaign, "Corruption_Level_Override", kTuple.aacField[1], &dValue))
        {
            kStart.akPlanets[iPlanet].iCorruption = dValue >= 1.0 ? 3 : -1;
        }
    });
    EawFree(pWork->pcStealth);
    EawFree(pWork);

    const unsigned int uFactions = FocDatabase::Count(FocDatabase::Factions);
    for (unsigned int f = 0; f < uFactions; ++f)
    {
        AddPlayer(kStart, FocDatabase::At(FocDatabase::Factions, f));
    }
    for (unsigned int p = 0; p < kStart.uPlayers; ++p)
    {
        Player& kPlayer = kStart.akPlayers[p];
        if (kPlayer.uFaction == kStart.uFaction)
        {
            kStart.uLocal = p;
        }
        SetupPlayer(kStart, kPlayer);
        Discover(kStart, kPlayer);
        ForEachTuple(uCampaign, "Home_Location", 2, [&](const Tuple& kTuple) {
            if (kPlayer.iHome < 0 && Faction(kTuple.aacField[0]) == kPlayer.uFaction)
            {
                kPlayer.iHome = PlanetAt(kStart, kTuple.aacField[1]);
                if (kPlayer.iHome < 0)
                {
                    kPlayer.iHome = -2;
                }
            }
        });
        if (kPlayer.iHome == -2)
        {
            kPlayer.iHome = -1;
        }
        if (kPlayer.iHome >= 0)
        {
            kPlayer.abDiscovered[kPlayer.iHome] = true;
        }
    }
    ReadStories(kStart);
    const char* const pcName = FocDatabase::Name(uCampaign);
    if (kStart.uFaction != kNone && kStart.uLocal == kNone)
    {
        EawLog("campaign %s: the active faction %s is past the %u-player limit", pcName,
               FocDatabase::Name(kStart.uFaction), kMaxPlayers);
        return false;
    }
    if (sLimits.bManyRoutes)
    {
        EawLog("campaign %s: more than %u routes, the rest ignored", pcName, kMaxRoutes);
    }
    if (sLimits.bManyPlayers)
    {
        EawLog("campaign %s: more than %u players, the rest ignored", pcName, kMaxPlayers);
    }
    if (sLimits.bManySpecials)
    {
        EawLog("campaign %s: more than %u special-case production entries, the rest ignored", pcName, kMaxSpecials);
    }
    if (sLimits.bBadTuple)
    {
        EawLog("campaign %s: malformed records skipped", pcName);
    }
    if (sLimits.bLongItem)
    {
        EawLog("campaign %s: a list item over %u characters ignored", pcName, (unsigned int)(kTokenSize - 1));
    }
    return true;
}

void FocCampaign::SetDifficulty(int iLevel)
{
    siDifficulty = iLevel <= 1 ? 0 : (iLevel >= 3 ? 2 : 1);
}

bool FocCampaign::Find(const char* pcName, const char* pcFaction, Start* pStart)
{
    Object uCampaign = FocDatabase::Find(FocDatabase::Campaigns, pcName);
    if (uCampaign == kNone)
    {
        EawLog("campaign %s: not in CampaignFiles.xml", pcName);
        return false;
    }
    if (pcFaction && pcFaction[0])
    {
        const Object uFaction = Faction(pcFaction);
        const Object uVariant = uFaction != kNone ? Variant(Str(uCampaign, "Campaign_Set"), uFaction) : kNone;
        if (uVariant == kNone)
        {
            EawLog("campaign %s: faction %s does not play it", FocDatabase::Name(uCampaign), pcFaction);
            return false;
        }
        uCampaign = uVariant;
    }
    return Build(uCampaign, pStart);
}

bool FocCampaign::FirstConquest(Start* pStart)
{
    const unsigned int uCount = FocDatabase::Count(FocDatabase::Campaigns);
    Object uFirst = kNone;
    int iFirstOrder = 0;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uCampaign = FocDatabase::At(FocDatabase::Campaigns, i);
        if (FocDatabase::GetBool(uCampaign, "Is_Multiplayer", false) ||
            !FocDatabase::GetBool(uCampaign, "Is_Listed", true) || FocDatabase::GetBool(uCampaign, "Tutorial", false))
        {
            continue;
        }
        const int iOrder = FocDatabase::GetInt(uCampaign, "Sort_Order", 0);
        if (uFirst == kNone || iOrder < iFirstOrder)
        {
            uFirst = uCampaign;
            iFirstOrder = iOrder;
        }
    }
    if (uFirst == kNone)
    {
        EawLog("campaign: no conquest campaign in CampaignFiles.xml");
        return false;
    }
    Object uPlayable = kNone;
    Object uStarter = kNone;
    const unsigned int uFactions = FocDatabase::Count(FocDatabase::Factions);
    for (unsigned int f = 0; f < uFactions && uStarter == kNone; ++f)
    {
        const Object uFaction = FocDatabase::At(FocDatabase::Factions, f);
        if (!FocDatabase::GetBool(uFaction, "Is_Playable", false))
        {
            continue;
        }
        if (uPlayable == kNone)
        {
            uPlayable = uFaction;
        }
        for (unsigned int i = 0; i < uCount && uStarter == kNone; ++i)
        {
            const Object uCampaign = FocDatabase::At(FocDatabase::Campaigns, i);
            if (!FocDatabase::GetBool(uCampaign, "Is_Multiplayer", false) &&
                FocDatabase::GetBool(uCampaign, "Is_Listed", true) &&
                !FocDatabase::GetBool(uCampaign, "Tutorial", false) &&
                SameNoCase(Str(uCampaign, "Starting_Active_Player"), FocDatabase::Name(uFaction)))
            {
                uStarter = uFaction;
            }
        }
    }
    const Object uFaction = uStarter != kNone ? uStarter : uPlayable;
    const Object uVariant = uFaction != kNone ? Variant(Str(uFirst, "Campaign_Set"), uFaction) : kNone;
    return Build(uVariant != kNone ? uVariant : uFirst, pStart);
}

void FocCampaign::LogStart(const Start& kStart)
{
    static const char* const kKinds[kForceKinds] = {"ground", "orbital", "garrison", "fleet"};
    const char* const pcCampaign = FocDatabase::Name(kStart.uCampaign);
    EawLog("campaign start %s: active %s local %u players %u", pcCampaign,
           kStart.uFaction != kNone ? FocDatabase::Name(kStart.uFaction) : "-", kStart.uLocal, kStart.uPlayers);
    for (unsigned int p = 0; p < kStart.uPlayers; ++p)
    {
        const Player& kPlayer = kStart.akPlayers[p];
        EawLog("campaign player %u %s %s ai %s credits %.9g tech %d max %d home %s", p,
               FocDatabase::Name(kPlayer.uFaction), kPlayer.bHuman ? "human" : "AI",
               kPlayer.acAi[0] ? kPlayer.acAi : "-", kPlayer.fCredits, kPlayer.iTech, kPlayer.iMaxTech,
               kPlayer.iHome >= 0 ? FocDatabase::Name(kStart.akPlanets[kPlayer.iHome].uType) : "-");
    }
    for (unsigned int r = 0; r < sizeof(kapcDifficulties) / sizeof(kapcDifficulties[0]); ++r)
    {
        Difficulty kRow;
        const bool bFound = ReadDifficulty(kapcDifficulties[r], &kRow);
        EawLog("campaign difficulty %s: credit %.9g build time %.9g%s", kapcDifficulties[r], kRow.fCreditMultiplier,
               kRow.fBuildTimeMultiplier, bFound ? "" : " (not in DifficultyAdjustments.xml)");
    }
    EawLog("campaign difficulty in use %s: credit %.9g build time %.9g for AI players, 1 for humans",
           kStart.pcDifficulty, kStart.kDifficulty.fCreditMultiplier, kStart.kDifficulty.fBuildTimeMultiplier);
    unsigned int auTotal[kForceKinds] = {};
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        const Planet& kPlanet = kStart.akPlanets[i];
        unsigned int auCount[kForceKinds] = {};
        for (unsigned int f = 0; f < kStart.uForces; ++f)
        {
            if (kStart.akForces[f].uPlanet == i)
            {
                ++auCount[kStart.akForces[f].uKind];
            }
        }
        if (kPlanet.uStation == kNone && !auCount[0] && !auCount[1] && !auCount[2] && !auCount[3])
        {
            continue;
        }
        for (unsigned int k = 0; k < kForceKinds; ++k)
        {
            auTotal[k] += auCount[k];
        }
        EawLog("campaign planet %s: owner %s station %s owner %s level %d ground %u orbital %u garrison %u fleet %u",
               FocDatabase::Name(kPlanet.uType), kPlanet.pcOwner ? kPlanet.pcOwner : "-",
               kPlanet.uStation != kNone ? FocDatabase::Name(kPlanet.uStation) : "-",
               kPlanet.uStationOwner != kNone ? FocDatabase::Name(kPlanet.uStationOwner) : "-",
               kPlanet.uStation != kNone ? kPlanet.iStationLevel : 0, auCount[0], auCount[1], auCount[2],
               auCount[3]);
    }
    for (unsigned int f = 0; f < kStart.uForces; ++f)
    {
        const Force& kForce = kStart.akForces[f];
        EawLog("campaign force %u %s %s %s%s%s owner %s born %d", f,
               FocDatabase::Name(kStart.akPlanets[kForce.uPlanet].uType), kKinds[kForce.uKind],
               FocDatabase::Name(kForce.uType), kForce.uCarries != kNone ? " carries " : "",
               kForce.uCarries != kNone ? FocDatabase::Name(kForce.uCarries) : "", FocDatabase::Name(kForce.uOwner),
               kForce.iBorn);
    }
    for (unsigned int s = 0; s < kStart.uSpecials; ++s)
    {
        const Special& kSpecial = kStart.akSpecials[s];
        EawLog("campaign special %s %s %s", FocDatabase::Name(kSpecial.uFaction),
               FocDatabase::Name(kStart.akPlanets[kSpecial.uPlanet].uType), FocDatabase::Name(kSpecial.uType));
    }
    EawLog("campaign forces ground %u orbital %u garrison %u fleet %u", auTotal[0], auTotal[1], auTotal[2],
           auTotal[3]);
    EawLog("campaign tables: planets %u/%u routes %u/%u players %u/%u forces %u/%u refused %u specials %u/%u "
           "skipped %u, start %u bytes",
           kStart.uPlanets, kMaxPlanets, kStart.uRoutes, kMaxRoutes, kStart.uPlayers, kMaxPlayers, kStart.uForces,
           kMaxForces, kStart.uForcesRefused, kStart.uSpecials, kMaxSpecials, kStart.uSpecialsSkipped,
           (unsigned int)sizeof(Start));
}

unsigned int FocCampaign::GroundLimit(int iMax)
{
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    static bool sbLogged = false;
    if (!FocDatabase::Has(uConstants, "Max_Ground_Forces_On_Planet") && !sbLogged)
    {
        sbLogged = true;
        EawLog("campaign: GameConstants has no Max_Ground_Forces_On_Planet, 1 used");
    }
    const double dLimit = FocDatabase::Has(uConstants, "Max_Ground_Forces_On_Planet")
                              ? (double)FocDatabase::GetFloat(uConstants, "Max_Ground_Forces_On_Planet", 1.0f)
                              : 1.0;
    const double dWhole = dLimit < 0.0 ? ceil(dLimit) : floor(dLimit);
    return (unsigned int)(dWhole < 1.0 ? 1.0 : (dWhole > (double)iMax ? (double)iMax : dWhole));
}

unsigned int FocCampaign::RuntimeGroundLimit()
{
    return GroundLimit(kMaxRuntimeGroundLimit);
}

float FocCampaign::MoveRange()
{
    return FocDatabase::GetFloat(FocDatabase::TheConstants(), "MaximumFleetMovementDistance", 1.0f);
}
