#include "EawFL/FocCampaign.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocNumbers.h"

#include <string.h>

namespace
{
using FocDatabase::kNone;
using FocDatabase::Object;

const unsigned int kMaxRecords = 8192;
const unsigned int kMaxTupleFields = 8;
const unsigned int kMaxEffectDepth = 8;
const unsigned int kMaxForceDepth = 64;
const size_t kTokenSize = 256;

enum ForceKind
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

enum Holder
{
    kHolderGround,
    kHolderOrbital,
    kHolderGarrison
};

struct Held
{
    unsigned int uPlanet;
    unsigned int uHolder;
    Object uType;
    Object uOwner;
};

struct Fleet
{
    unsigned int uPlanet;
    Object uOwner;
    Object uType;
    Object uCarries;
};

struct Work
{
    Held akHeld[kMaxRecords];
    unsigned int uHeld;
    Fleet akFleets[kMaxRecords];
    unsigned int uFleets;
    Object auStation[FocCampaign::kMaxPlanets];
    Object auStationOwner[FocCampaign::kMaxPlanets];
    float afSpaceLevel[FocCampaign::kMaxPlanets];
    bool bFull;
    unsigned char* pcStealth;
    unsigned int uStealth;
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
    bool bManyFields;
    bool bManyRoutes;
    bool bManyPlayers;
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

void TrimInto(const char* pcBegin, const char* pcEnd, char* acOut)
{
    while (pcBegin < pcEnd && FocNumbers::IsSpace(*pcBegin))
    {
        ++pcBegin;
    }
    while (pcEnd > pcBegin && FocNumbers::IsSpace(pcEnd[-1]))
    {
        --pcEnd;
    }
    size_t uLen = (size_t)(pcEnd - pcBegin);
    if (uLen >= kTokenSize)
    {
        sLimits.bLongItem = true;
        uLen = 0;
    }
    memcpy(acOut, pcBegin, uLen);
    acOut[uLen] = 0;
}

template <typename Fn>
void ForEachTuple(Object uObject, const char* pcTag, Fn fnTuple)
{
    const unsigned int uCount = FocDatabase::CountValues(uObject, pcTag);
    Tuple kTuple;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const char* p = FocDatabase::Value(uObject, pcTag, i);
        kTuple.uCount = 0;
        for (;;)
        {
            const char* pcComma = strchr(p, ',');
            const char* const pcEnd = pcComma ? pcComma : p + strlen(p);
            if (kTuple.uCount < kMaxTupleFields)
            {
                TrimInto(p, pcEnd, kTuple.aacField[kTuple.uCount]);
                if (kTuple.aacField[kTuple.uCount][0])
                {
                    ++kTuple.uCount;
                }
            }
            else
            {
                for (const char* q = p; q < pcEnd; ++q)
                {
                    if (!FocNumbers::IsSpace(*q))
                    {
                        sLimits.bManyFields = true;
                        break;
                    }
                }
            }
            if (!pcComma)
            {
                break;
            }
            p = pcComma + 1;
        }
        if (kTuple.uCount)
        {
            fnTuple(kTuple);
        }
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

bool Allied(Object uA, Object uB)
{
    if (uA == uB)
    {
        return true;
    }
    return uA != kNone && uB != kNone && ListHas(uA, "Allies", FocDatabase::Name(uB));
}

ForceKind KindOf(Object uType)
{
    static const struct
    {
        const char* pcFlag;
        ForceKind eKind;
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
    const char* const pcText = pcValue ? pcValue : "Yes";
    return !(SameNoCase(pcText, "no") || SameNoCase(pcText, "false") || SameNoCase(pcText, "0"));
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
                if (Yes(uEnabled != kNone ? FocDatabase::NodeText(uEnabled) : "") && !bStealth)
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

bool AddHeld(Work& kWork, unsigned int uPlanet, unsigned int uHolder, Object uType, Object uOwner)
{
    if (kWork.uHeld == kMaxRecords)
    {
        kWork.bFull = true;
        return false;
    }
    const Held kHeld = {uPlanet, uHolder, uType, uOwner};
    kWork.akHeld[kWork.uHeld++] = kHeld;
    return true;
}

void AddFleet(Work& kWork, unsigned int uPlanet, Object uOwner, Object uType, Object uCarries)
{
    if (kWork.uFleets == kMaxRecords)
    {
        kWork.bFull = true;
        return;
    }
    const Fleet kFleet = {uPlanet, uOwner, uType, uCarries};
    kWork.akFleets[kWork.uFleets++] = kFleet;
}

void PlaceForce(Work& kWork, const FocCampaign::Planet& kPlanet, unsigned int uPlanet, Object uOwner, Object uType,
                Object* auSeen, unsigned int uDepth)
{
    const ForceKind eKind = KindOf(uType);
    const bool bOpen = SurfaceReachable(kPlanet);
    for (unsigned int i = 0; i < uDepth; ++i)
    {
        if (auSeen[i] == uType)
        {
            return;
        }
    }
    if ((!bOpen && (eKind == kKindSkip || eKind == kKindGroundStructure)) || uDepth >= kMaxForceDepth)
    {
        return;
    }
    auSeen[uDepth] = uType;
    if (eKind == kKindStation)
    {
        kWork.auStation[uPlanet] = uType;
        kWork.auStationOwner[uPlanet] = uOwner;
        kWork.afSpaceLevel[uPlanet] = FocDatabase::GetFloat(uType, "Base_Level", 0.0f);
    }
    else if (eKind == kKindGroundStructure)
    {
        AddHeld(kWork, uPlanet, kHolderGround, uType, uOwner);
    }
    else if (eKind == kKindOrbitalStructure)
    {
        if (!(kWork.afSpaceLevel[uPlanet] > 5.0f))
        {
            AddHeld(kWork, uPlanet, kHolderOrbital, uType, uOwner);
        }
    }
    else if (eKind == kKindCompany)
    {
        Object uTransport = kNone;
        ForEachListItem(uType, "Company_Transport_Unit", [&](const char* pcName) {
            uTransport = Type(pcName);
            return false;
        });
        bool bAlwaysOrbit = false;
        ForEachListItem(uType, "Company_Units", [&](const char* pcName) {
            const Object uUnit = Type(pcName);
            if (uUnit != kNone && FocDatabase::GetBool(uUnit, "Always_Spawn_In_Orbit", false))
            {
                bAlwaysOrbit = true;
            }
            return true;
        });
        bool bHostile = false;
        for (unsigned int f = 0; f < kWork.uFleets; ++f)
        {
            const Fleet& kFleet = kWork.akFleets[f];
            const Object uShown = kFleet.uCarries != kNone ? kFleet.uCarries : kFleet.uType;
            if (kFleet.uPlanet == uPlanet && !Allied(kFleet.uOwner, uOwner) && !Stealth(kWork, uShown, 0))
            {
                bHostile = true;
            }
        }
        const bool bOrbit = bAlwaysOrbit && (Stealth(kWork, uType, 0) || !bHostile);
        unsigned int uSurface = 0;
        for (unsigned int h = 0; h < kWork.uHeld; ++h)
        {
            const Held& kHeld = kWork.akHeld[h];
            if (kHeld.uPlanet == uPlanet && kHeld.uHolder == kHolderGarrison && !Stealth(kWork, kHeld.uType, 0))
            {
                ++uSurface;
            }
        }
        const float fMax = FocDatabase::GetFloat(FocDatabase::TheConstants(), "Max_Ground_Forces_On_Planet", 10.0f);
        if (bOpen && !bOrbit && (float)uSurface < fMax)
        {
            AddHeld(kWork, uPlanet, kHolderGarrison, uType, uOwner);
        }
        else
        {
            AddFleet(kWork, uPlanet, uOwner, uTransport != kNone ? uTransport : uType, uType);
        }
    }
    else if (eKind == kKindSquadron || eKind == kKindStarship)
    {
        AddFleet(kWork, uPlanet, uOwner, uType, kNone);
    }
    const Object uExtra = Type(Str(uType, "Create_Additional_Object"));
    if (uExtra != kNone)
    {
        PlaceForce(kWork, kPlanet, uPlanet, uOwner, uExtra, auSeen, uDepth + 1);
    }
}

Object Controller(Work& kWork, const FocCampaign::Planet& kPlanet, unsigned int uPlanet, Object uNeutral)
{
    for (unsigned int h = 0; h < kWork.uHeld; ++h)
    {
        if (kWork.akHeld[h].uPlanet == uPlanet && kWork.akHeld[h].uHolder == kHolderGround)
        {
            return kWork.akHeld[h].uOwner;
        }
    }
    for (unsigned int h = 0; h < kWork.uHeld; ++h)
    {
        if (kWork.akHeld[h].uPlanet == uPlanet && kWork.akHeld[h].uHolder == kHolderGarrison)
        {
            return kWork.akHeld[h].uOwner;
        }
    }
    const Object uOwner = Faction(kPlanet.pcOwner);
    if (kWork.auStation[uPlanet] != kNone && kWork.afSpaceLevel[uPlanet] > 0.0f)
    {
        return kWork.auStationOwner[uPlanet] != kNone ? kWork.auStationOwner[uPlanet] : uOwner;
    }
    if (!SurfaceReachable(kPlanet))
    {
        for (unsigned int f = 0; f < kWork.uFleets; ++f)
        {
            const Fleet& kFleet = kWork.akFleets[f];
            const Object uShown = kFleet.uCarries != kNone ? kFleet.uCarries : kFleet.uType;
            if (kFleet.uPlanet == uPlanet && kFleet.uOwner != kNone && !Stealth(kWork, uShown, 0))
            {
                return kFleet.uOwner;
            }
        }
    }
    if (FocDatabase::GetBool(kPlanet.uType, "Planet_Retains_Residual_Influence", true) && uOwner != kNone)
    {
        return uOwner;
    }
    float fLeaning = FocDatabase::GetFloat(kPlanet.uType, "Political_Control", 0.0f);
    fLeaning = fLeaning < 0.0f ? 0.0f : (fLeaning > 5.0f ? 5.0f : fLeaning);
    const Object uLeaning = Faction(Str(kPlanet.uType, "Political_Faction"));
    if (fLeaning > 0.0f && uLeaning != kNone)
    {
        return uLeaning;
    }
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
    const float fRange =
        FocDatabase::GetFloat(FocDatabase::TheConstants(), "MaximumFleetMovementDistance", 100.0f);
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
    for (unsigned int i = 0; i < kMaxPlanets; ++i)
    {
        pWork->auStation[i] = kNone;
        pWork->auStationOwner[i] = kNone;
    }
    Start& kStart = *pStart;
    kStart.uCampaign = uCampaign;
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
        float afPos[3] = {0.0f, 0.0f, 0.0f};
        const unsigned int uPos = FocDatabase::GetFloatList(uType, "Galactic_Position", afPos, 3);
        for (unsigned int k = 0; k < 3; ++k)
        {
            kPlanet.afPos[k] = (k < uPos && afPos[k] == afPos[k]) ? afPos[k] : 0.0f;
        }
        kPlanet.bBackground = FocDatabase::GetBool(uType, "In_Background", false) || !ListHas(uType, "Behavior", "PLANET");
        kPlanet.bSelectable = ListHas(uType, "Behavior", "SELECTABLE");
        kPlanet.iCorruption = -1;
        return true;
    });
    if (bTooMany)
    {
        EawLog("campaign %s: more than %u locations, the rest ignored", FocDatabase::Name(uCampaign), kMaxPlanets);
    }
    ForEachTuple(uCampaign, "Corruption_Level_Override", [&](const Tuple& kTuple) {
        const int iPlanet = PlanetAt(kStart, kTuple.aacField[0]);
        if (iPlanet >= 0)
        {
            double dValue = 0.0;
            const bool bNumber = kTuple.uCount > 1 && StrictNumber(kTuple.aacField[1], &dValue);
            kStart.akPlanets[iPlanet].iCorruption = (bNumber && dValue >= 1.0) ? 3 : -1;
        }
    });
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

    const Object uNeutral = Neutral();
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        kStart.akPlanets[i].pcOwner = uNeutral != kNone ? FocDatabase::Name(uNeutral) : 0;
    }
    bool abClaimed[kMaxPlanets] = {};
    Object auSeen[kMaxForceDepth];
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        ForEachTuple(uCampaign, "Starting_Forces", [&](const Tuple& kTuple) {
            if (kTuple.uCount < 3 || PlanetAt(kStart, kTuple.aacField[1]) != (int)i)
            {
                return;
            }
            const Object uType = Type(kTuple.aacField[2]);
            const Object uFaction = Faction(kTuple.aacField[0]);
            if (uType == kNone || uFaction == kNone)
            {
                return;
            }
            const ForceKind eKind = KindOf(uType);
            if (!abClaimed[i] && eKind != kKindStarship && eKind != kKindSquadron)
            {
                abClaimed[i] = true;
                kStart.akPlanets[i].pcOwner = FocDatabase::Name(uFaction);
            }
            PlaceForce(*pWork, kStart.akPlanets[i], i, uFaction, uType, auSeen, 0);
        });
    }
    if (pWork->bFull)
    {
        EawLog("campaign %s: more than %u starting records, the rest ignored", FocDatabase::Name(uCampaign),
               kMaxRecords);
    }
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        Planet& kPlanet = kStart.akPlanets[i];
        if (!kPlanet.bBackground)
        {
            const Object uOwner = Controller(*pWork, kPlanet, i, uNeutral);
            kPlanet.pcOwner = uOwner != kNone ? FocDatabase::Name(uOwner) : 0;
        }
        if (kPlanet.iCorruption == -1 && FactionBool(Faction(kPlanet.pcOwner), "Benefits_From_Corruption"))
        {
            kPlanet.iCorruption = 3;
        }
    }
    EawFree(pWork->pcStealth);
    EawFree(pWork);

    const char* const apcKeys[] = {"Starting_Credits", "AI_Player_Control", "Home_Location"};
    for (unsigned int k = 0; k < 3; ++k)
    {
        ForEachTuple(uCampaign, apcKeys[k], [&](const Tuple& kTuple) {
            AddPlayer(kStart, Faction(kTuple.aacField[0]));
        });
    }
    AddPlayer(kStart, kStart.uFaction);
    for (unsigned int p = 0; p < kStart.uPlayers; ++p)
    {
        Player& kPlayer = kStart.akPlayers[p];
        if (kPlayer.uFaction == kStart.uFaction)
        {
            kStart.uLocal = p;
        }
        Discover(kStart, kPlayer);
        ForEachTuple(uCampaign, "Home_Location", [&](const Tuple& kTuple) {
            if (kPlayer.iHome < 0 && kTuple.uCount > 1 && Faction(kTuple.aacField[0]) == kPlayer.uFaction)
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
    const char* const pcName = FocDatabase::Name(uCampaign);
    if (sLimits.bManyRoutes)
    {
        EawLog("campaign %s: more than %u routes, the rest ignored", pcName, kMaxRoutes);
    }
    if (sLimits.bManyPlayers)
    {
        EawLog("campaign %s: more than %u players, the rest ignored", pcName, kMaxPlayers);
    }
    if (sLimits.bManyFields)
    {
        EawLog("campaign %s: a tuple has more than %u fields, the rest ignored", pcName, kMaxTupleFields);
    }
    if (sLimits.bLongItem)
    {
        EawLog("campaign %s: a list item over %u characters ignored", pcName, (unsigned int)(kTokenSize - 1));
    }
    return true;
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
    float fFirstOrder = 0.0f;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const Object uCampaign = FocDatabase::At(FocDatabase::Campaigns, i);
        if (FocDatabase::GetBool(uCampaign, "Is_Multiplayer", false) ||
            !FocDatabase::GetBool(uCampaign, "Is_Listed", true) || FocDatabase::GetBool(uCampaign, "Tutorial", false))
        {
            continue;
        }
        const float fOrder = FocDatabase::GetFloat(uCampaign, "Sort_Order", 0.0f);
        if (uFirst == kNone || fOrder < fFirstOrder)
        {
            uFirst = uCampaign;
            fFirstOrder = fOrder;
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

bool FocCampaign::Discovered(const Start& kStart, unsigned int uPlanet)
{
    return uPlanet < kStart.uPlanets && kStart.uLocal < kStart.uPlayers &&
           kStart.akPlayers[kStart.uLocal].abDiscovered[uPlanet];
}

bool FocCampaign::OwnerKnown(const Start& kStart, unsigned int uPlanet)
{
    if (uPlanet >= kStart.uPlanets || kStart.uLocal >= kStart.uPlayers)
    {
        return false;
    }
    const Planet& kPlanet = kStart.akPlanets[uPlanet];
    const Object uViewer = kStart.akPlayers[kStart.uLocal].uFaction;
    const char* const pcViewer = FocDatabase::Name(uViewer);
    const Object uOwner = Faction(kPlanet.pcOwner);
    const bool bCorrupted = kPlanet.iCorruption != -1 && FactionBool(uViewer, "Benefits_From_Corruption");
    if (bCorrupted || (uOwner != kNone && uOwner == uViewer))
    {
        return true;
    }
    const bool bBaseline = SameNoCase(pcViewer, "Rebel") || SameNoCase(pcViewer, "Underworld");
    return bBaseline && !FocDatabase::GetBool(kPlanet.uType, "Planet_Groundbase_Stealth", false) &&
           !FocDatabase::GetBool(kPlanet.uType, "Planet_Starbase_Stealth", false);
}

const char* FocCampaign::DisplayOwner(const Start& kStart, unsigned int uPlanet)
{
    if (Discovered(kStart, uPlanet) && OwnerKnown(kStart, uPlanet))
    {
        return kStart.akPlanets[uPlanet].pcOwner;
    }
    const Object uNeutral = Neutral();
    return uNeutral != kNone ? FocDatabase::Name(uNeutral) : 0;
}

const char* FocCampaign::ConnectionOwner(const Start& kStart, unsigned int uPlanet)
{
    return OwnerKnown(kStart, uPlanet) ? kStart.akPlanets[uPlanet].pcOwner : 0;
}
