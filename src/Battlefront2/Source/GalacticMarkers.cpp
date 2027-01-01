#include <windows.h>
#include <charconv>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "GalacticMarkers.h"

#include "GalacticText.h"
#include "FocUi.h"

#include "EawFL/FocDatabase.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticEconomy.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/JsMath.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

using GalacticMaterial::PrimVertex;

const unsigned int kMaxFonts = 4;
const unsigned int kMaxName = GalacticMarkers::kMaxPlanetName;
const char kComponentFiles[] = "DATA\\XML\\COMMANDBARCOMPONENTFILES.XML";
const char kComponentFallback[] = "CommandBarComponents.xml";
const char kAtlasKey[] = "Data\\Art\\Textures\\MT_COMMANDBAR.MTD";

struct NameStyle
{
    char acFont[64];
    char aacFonts[kMaxFonts][64];
    unsigned int uFonts;
    float fPoint;
    float fOffsetX;
    float afText[2];
    bool bCenter;
    float fScale;
    bool bOutline;
};

struct RingStyle
{
    char acTexture[64];
    float fScale;
    float fAlpha;
};

struct ValueStyle
{
    char acFont[64];
    float fPoint;
    float afOffset[2];
    bool bOutline;
    float fScale;
};

struct PipStyle
{
    char aacTextures[2][64];
    bool abHave[2];
    float aafUv[2][4];
    float aafSize[2][2];
    float afOffset[2];
    float fScale;
};

struct Mark
{
    float afPos[3];
    bool bShow;
    bool bLabel;
    GalacticText::Label kLabel;
    unsigned int uRingColor;
    bool bWeather;
    float afWeatherUv[4];
    float afWeatherSize[2];
    GalacticText::Label kValue;
    bool bValue;
    double dValue;
    bool bIncome;
    unsigned int uLevel;
    float afLabelRect[4];
    bool bLabelDrawn;
    float afWeatherRect[4];
    bool bWeatherDrawn;
    bool bAbility;
    char acAbility[64];
    float afAbilityUv[4];
    float afAbilitySize[2];
    float afAbilityRect[4];
    bool bAbilityDrawn;
    int iCorrupt;
    float afCorruptRect[4];
    bool bCorruptDrawn;
    float afSiphonAt[2];
    bool bSiphonDrawn;
    int iPercent;
    bool bPercent;
    GalacticText::Label kPercent;
};

struct CorruptIcon
{
    float afUv[4];
    float afSize[2];
    bool bHave;
};

const unsigned int kCorruptIcons = GalacticCorruption::kTypes + 1;

Mark* spMarks;
unsigned int suMarks;
RedTexture* spIcons;
RedTexture* spLabels;
float safRingUv[4];
float safRingSize[2];
bool sbRing;
NameStyle skName;
RingStyle skRing;
GalacticMarkers::Stats skStats;
bool sbLogged;
const FocCampaign::Start* spStart;
unsigned int suPixels;
float safWeatherOffset[2];
float sfWeatherScale;
unsigned int suWeatherLogged = ~0u;
float safAbilityOffset[2];
float sfAbilityScale;
unsigned int suAbilityLogged = ~0u;
ValueStyle skValue;
PipStyle skPips[2];
unsigned int suValuePixels;
unsigned int suValueLogged = ~0u;
unsigned int suPipsLogged = ~0u;
float safStatusStart[2];
float sfStatusValue;
float sfStatusGround;
float sfCorruptScale;
CorruptIcon sakCorrupt[kCorruptIcons];
CorruptIcon sakSiphon[2];
float safSiphonScale[2];
unsigned int suCorruptLogged = ~0u;
unsigned int suSiphonLogged;
unsigned int suPercentPixels;

FocDatabase::Node FindIn(const char* pcFile, const char* pcName, FocDatabase::Node uFound)
{
    char acKey[128];
    strcpy(acKey, "DATA\\XML\\");
    if (strlen(pcFile) + strlen(acKey) >= sizeof(acKey))
    {
        return uFound;
    }
    strcat(acKey, pcFile);
    _strupr(acKey);
    const FocDatabase::Node uRoot = FocDatabase::FileRoot(acKey);
    if (uRoot == FocDatabase::kNone)
    {
        return uFound;
    }
    for (FocDatabase::Node n = FocDatabase::FirstChild(uRoot); n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        if (_stricmp(FocDatabase::NodeName(n), pcName) == 0)
        {
            uFound = n;
        }
    }
    return uFound;
}

}

FocDatabase::Node GalacticMarkers::Component(const char* pcName)
{
    FocDatabase::Node uFound = FocDatabase::kNone;
    bool bListed = false;
    const FocDatabase::Node uList = FocDatabase::FileRoot(kComponentFiles);
    if (uList != FocDatabase::kNone)
    {
        for (FocDatabase::Node n = FocDatabase::FirstChild(uList); n != FocDatabase::kNone;
             n = FocDatabase::NextSibling(n))
        {
            if (_stricmp(FocDatabase::NodeTag(n), "File") != 0)
            {
                continue;
            }
            char acFile[96];
            FocNumbers::Trim(FocDatabase::NodeText(n), acFile, sizeof(acFile));
            if (acFile[0])
            {
                bListed = true;
                uFound = FindIn(acFile, pcName, uFound);
            }
        }
    }
    return bListed ? uFound : FindIn(kComponentFallback, pcName, uFound);
}

namespace
{

const char* Value(FocDatabase::Node uComponent, const char* pcTag)
{
    if (uComponent == FocDatabase::kNone)
    {
        return 0;
    }
    const FocDatabase::Node uNode = FocDatabase::NodeChild(uComponent, pcTag);
    return uNode != FocDatabase::kNone ? FocDatabase::NodeText(uNode) : 0;
}

void Pair(FocDatabase::Node uComponent, const char* pcTag, float fX, float fY, float afOut[2])
{
    float af[8];
    const char* const pcValue = Value(uComponent, pcTag);
    const unsigned int uCount = pcValue ? FocNumbers::ParseFloatList(pcValue, af, 8) : 0;
    bool bFinite = uCount >= 2;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        bFinite = bFinite && _finite(af[i]);
    }
    if (bFinite)
    {
        afOut[0] = af[0];
        afOut[1] = af[1];
        return;
    }
    afOut[0] = fX;
    afOut[1] = fY;
}

void LastPair(FocDatabase::Node uComponent, const char* pcTag, float fX, float fY, float afOut[2])
{
    afOut[0] = fX;
    afOut[1] = fY;
    const char* pcLast = 0;
    for (FocDatabase::Node n = uComponent != FocDatabase::kNone ? FocDatabase::FirstChild(uComponent) : FocDatabase::kNone;
         n != FocDatabase::kNone; n = FocDatabase::NextSibling(n))
    {
        char acText[64];
        if (_stricmp(FocDatabase::NodeTag(n), pcTag) == 0 &&
            (FocNumbers::Trim(FocDatabase::NodeText(n), acText, sizeof(acText)), acText[0]))
        {
            pcLast = FocDatabase::NodeText(n);
        }
    }
    float af[8];
    const unsigned int uCount = pcLast ? FocNumbers::ParseFloatList(pcLast, af, 8) : 0;
    bool bFinite = uCount >= 2;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        bFinite = bFinite && _finite(af[i]);
    }
    if (bFinite)
    {
        afOut[0] = af[0];
        afOut[1] = af[1];
    }
}

float Number(FocDatabase::Node uComponent, const char* pcTag, float fDefault)
{
    float f = 0.0f;
    const char* const pcValue = Value(uComponent, pcTag);
    return pcValue && FocNumbers::ParseFloat(pcValue, &f) && _finite(f) ? f : fDefault;
}

bool IsNo(const char* pcValue)
{
    char ac[16];
    FocNumbers::Trim(pcValue, ac, sizeof(ac));
    return _stricmp(ac, "false") == 0 || _stricmp(ac, "no") == 0 || strcmp(ac, "0") == 0;
}

void ReadStyles()
{
    const FocDatabase::Node uName = GalacticMarkers::Component("g_planet_name");
    memset(&skName, 0, sizeof(skName));
    FocNumbers::Trim(Value(uName, "Font_Name"), skName.acFont, sizeof(skName.acFont));
    if (!skName.acFont[0])
    {
        strcpy(skName.acFont, "EmpireAtWar-Bold");
    }
    const char* pcFonts = Value(uName, "Alternate_Font_Name");
    char acToken[64];
    while (pcFonts && skName.uFonts < kMaxFonts)
    {
        pcFonts = FocNumbers::NextToken(pcFonts, ", \t\r\n", acToken, sizeof(acToken));
        if (pcFonts && acToken[0])
        {
            strcpy(skName.aacFonts[skName.uFonts++], acToken);
        }
    }
    skName.fPoint = Number(uName, "Font_Point_Size", 7.0f);
    float afOffset[2];
    Pair(uName, "Offset", 30.0f, 0.0f, afOffset);
    skName.fOffsetX = afOffset[0];
    Pair(uName, "Text_Offset", 0.0f, 0.0f, skName.afText);
    skName.bCenter = IsNo(Value(uName, "Left_Justified"));
    skName.fScale = Number(uName, "Scale", 1.0f);
    const char* const pcOutline = Value(uName, "Text_Outline");
    skName.bOutline = !(pcOutline && IsNo(pcOutline));

    const FocDatabase::Node uRing = GalacticMarkers::Component("g_planet_ring");
    memset(&skRing, 0, sizeof(skRing));
    if (uRing != FocDatabase::kNone)
    {
        FocNumbers::Trim(Value(uRing, "Icon_Texture_Name"), skRing.acTexture, sizeof(skRing.acTexture));
    }
    else
    {
        strcpy(skRing.acTexture, "planet_ring.tga");
    }
    skRing.fScale = Number(uRing, "Scale", 1.0f);
    float afColor[4];
    const char* const pcColor = Value(uRing, "Color");
    const float fRingAlpha =
        pcColor && FocNumbers::ParseFloatList(pcColor, afColor, 4) >= 4 ? afColor[3] / 255.0f : 1.0f;
    skRing.fAlpha = fRingAlpha >= 0.0f && fRingAlpha <= 1.0f ? fRingAlpha : 1.0f;

    const FocDatabase::Node uValue = GalacticMarkers::Component("g_planet_value");
    memset(&skValue, 0, sizeof(skValue));
    FocNumbers::Trim(Value(uValue, "Font_Name"), skValue.acFont, sizeof(skValue.acFont));
    if (!skValue.acFont[0])
    {
        strcpy(skValue.acFont, "EmpireAtWar-Medium");
    }
    skValue.fPoint = Number(uValue, "Font_Point_Size", 6.0f);
    Pair(uValue, "Offset", 30.0f, -11.0f, skValue.afOffset);
    const char* const pcValueOutline = Value(uValue, "Text_Outline");
    skValue.bOutline = !(pcValueOutline && IsNo(pcValueOutline));
    skValue.fScale = Number(uValue, "Scale", 1.0f);
    LOG(LogEaw, Inform, "galactic markers: value font %s %.1f pt offset %g %g outline %s scale %g", skValue.acFont,
        skValue.fPoint, skValue.afOffset[0], skValue.afOffset[1], skValue.bOutline ? "on" : "off", skValue.fScale);

    static const char* const kPipNames[2] = { "g_space_level_pips", "g_ground_level_pips" };
    for (unsigned int r = 0; r < 2; ++r)
    {
        PipStyle& k = skPips[r];
        memset(&k, 0, sizeof(k));
        const FocDatabase::Node uPip = GalacticMarkers::Component(kPipNames[r]);
        const char* pcList = Value(uPip, "Icon_Alternate_Texture_Name");
        for (unsigned int t = 0; t < 2 && pcList;)
        {
            pcList = FocNumbers::NextToken(pcList, " \t\r\n", k.aacTextures[t], sizeof(k.aacTextures[t]));
            t += pcList && k.aacTextures[t][0] ? 1 : 0;
        }
        Pair(uPip, "Default_Offset", 34.0f, r == 0 ? -13.0f : -26.0f, k.afOffset);
        k.fScale = Number(uPip, "Scale", 1.0f);
        LOG(LogEaw, Inform, "galactic markers: %s textures %s %s offset %g %g scale %g", kPipNames[r],
            k.aacTextures[0][0] ? k.aacTextures[0] : "-", k.aacTextures[1][0] ? k.aacTextures[1] : "-", k.afOffset[0],
            k.afOffset[1], k.fScale);
    }
    LOG(LogEaw, Inform,
        "galactic markers: name font %s (%u alternates, first %s) %.1f pt offset %.1f text %.1f %.1f %s outline %s "
        "scale %.2f; ring %s scale %.2f alpha %.3f",
        skName.acFont, skName.uFonts, skName.uFonts ? skName.aacFonts[0] : "-", skName.fPoint, skName.fOffsetX,
        skName.afText[0], skName.afText[1], skName.bCenter ? "centred" : "left", skName.bOutline ? "on" : "off",
        skName.fScale, skRing.acTexture[0] ? skRing.acTexture : "-", skRing.fScale, skRing.fAlpha);
}

void LoadWeather(const FocCampaign::Start& kStart)
{
    const FocDatabase::Node uWeather = GalacticMarkers::Component("g_weather");
    Pair(uWeather, "Offset", -20.0f, -31.0f, safWeatherOffset);
    sfWeatherScale = Number(uWeather, "Scale", 1.0f);
    const FocDatabase::Node uAbility = GalacticMarkers::Component("g_planet_ability");
    Pair(uAbility, "Offset", 0.0f, -34.0f, safAbilityOffset);
    sfAbilityScale = Number(uAbility, "Scale", 1.0f);
    float afValue[2];
    float afGround[2];
    LastPair(GalacticMarkers::Component("g_conflict"), "Offset", 30.0f, -16.0f, safStatusStart);
    LastPair(GalacticMarkers::Component("g_planet_value"), "Offset", 30.0f, -11.0f, afValue);
    LastPair(GalacticMarkers::Component("g_ground_icon"), "Default_Offset", 34.0f, -26.0f, afGround);
    sfStatusValue = afValue[1];
    sfStatusGround = afGround[1];
    sfCorruptScale = Number(GalacticMarkers::Component("g_corruption_icon"), "Scale", 1.0f);
    FocMtd::Atlas kAtlas;
    if (!spIcons || !FocMtd::Load(kAtlasKey, &kAtlas))
    {
        LOG(LogEaw, Error, "galactic markers: no icon atlas for the weather icons");
        return;
    }
    char acCorrupt[96];
    unsigned int uCorrupt = 0;
    const char* pcList = FocDatabase::Get(FocDatabase::TheConstants(), "Corruption_Planet_Icon");
    while (uCorrupt < kCorruptIcons &&
           (pcList = pcList ? FocNumbers::NextToken(pcList, " ,\t\r\n", acCorrupt, sizeof(acCorrupt)) : 0) != 0)
    {
        if (!acCorrupt[0])
        {
            continue;
        }
        CorruptIcon& k = sakCorrupt[uCorrupt++];
        const FocMtd::Entry* const pEntry = FocMtd::Find(kAtlas, acCorrupt);
        k.bHave = pEntry != 0;
        if (pEntry)
        {
            FocMtd::Uv(*pEntry, spIcons->GetWidth(), spIcons->GetHeight(), k.afUv);
            k.afSize[0] = (float)pEntry->uWidth;
            k.afSize[1] = (float)pEntry->uHeight;
        }
        else
        {
            LOG(LogEaw, Warning, "galactic markers: corruption icon %s is not in %s", acCorrupt, kAtlasKey);
        }
    }
    const char* const apcSiphon[2] = { "g_smuggler", "g_smuggled" };
    for (unsigned int i = 0; i < 2; ++i)
    {
        const FocDatabase::Node uSiphon = GalacticMarkers::Component(apcSiphon[i]);
        safSiphonScale[i] = Number(uSiphon, "Scale", 1.0f);
        sakSiphon[i].bHave = false;
        const FocDatabase::Node uIcon =
            uSiphon != FocDatabase::kNone ? FocDatabase::NodeChild(uSiphon, "Icon_Texture_Name") : FocDatabase::kNone;
        char acSiphon[96] = "";
        FocNumbers::Trim(uIcon != FocDatabase::kNone ? FocDatabase::NodeText(uIcon) : 0, acSiphon, sizeof(acSiphon));
        const FocMtd::Entry* const pEntry = acSiphon[0] ? FocMtd::Find(kAtlas, acSiphon) : 0;
        if (pEntry)
        {
            FocMtd::Uv(*pEntry, spIcons->GetWidth(), spIcons->GetHeight(), sakSiphon[i].afUv);
            sakSiphon[i].afSize[0] = (float)pEntry->uWidth;
            sakSiphon[i].afSize[1] = (float)pEntry->uHeight;
            sakSiphon[i].bHave = true;
        }
        else
        {
            LOG(LogEaw, Warning, "galactic markers: siphon icon '%s' of %s is not in %s", acSiphon, apcSiphon[i],
                kAtlasKey);
        }
    }
    LOG(LogEaw, Inform, "galactic markers: corruption icons %u, status row %g %g value %g ground %g scale %g", uCorrupt,
        safStatusStart[0], safStatusStart[1], sfStatusValue, sfStatusGround, sfCorruptScale);
    unsigned int uMissing = 0;
    unsigned int uAbilityMissing = 0;
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        Mark& kMark = spMarks[i];
        if (!kMark.bShow)
        {
            continue;
        }
        FocNumbers::Trim(FocDatabase::Get(kStart.akPlanets[i].uType, "Planet_Ability_Icon"), kMark.acAbility,
                         sizeof(kMark.acAbility));
        const FocMtd::Entry* const pAbility = kMark.acAbility[0] ? FocMtd::Find(kAtlas, kMark.acAbility) : 0;
        if (pAbility)
        {
            FocMtd::Uv(*pAbility, spIcons->GetWidth(), spIcons->GetHeight(), kMark.afAbilityUv);
            kMark.afAbilitySize[0] = (float)pAbility->uWidth;
            kMark.afAbilitySize[1] = (float)pAbility->uHeight;
            kMark.bAbility = true;
            ++skStats.uAbility;
        }
        else if (kMark.acAbility[0])
        {
            ++uAbilityMissing;
            LOG(LogEaw, Warning, "galactic markers: ability icon %s of %s is not in %s", kMark.acAbility,
                FocDatabase::Name(kStart.akPlanets[i].uType), kAtlasKey);
        }
        char acIcon[64];
        FocNumbers::Trim(FocDatabase::Get(kStart.akPlanets[i].uType, "Encyclopedia_Weather_Icon"), acIcon,
                         sizeof(acIcon));
        if (!acIcon[0])
        {
            continue;
        }
        const FocMtd::Entry* const pEntry = FocMtd::Find(kAtlas, acIcon);
        if (!pEntry)
        {
            ++uMissing;
            LOG(LogEaw, Warning, "galactic markers: weather icon %s of %s is not in %s", acIcon,
                FocDatabase::Name(kStart.akPlanets[i].uType), kAtlasKey);
            continue;
        }
        FocMtd::Uv(*pEntry, spIcons->GetWidth(), spIcons->GetHeight(), kMark.afWeatherUv);
        kMark.afWeatherSize[0] = (float)pEntry->uWidth;
        kMark.afWeatherSize[1] = (float)pEntry->uHeight;
        kMark.bWeather = true;
        ++skStats.uWeather;
    }
    FocMtd::Free(&kAtlas);
    LOG(LogEaw, Inform, "galactic markers: weather icons %u (missing %u) at offset %g %g scale %g",
        skStats.uWeather, uMissing, safWeatherOffset[0], safWeatherOffset[1], sfWeatherScale);
    LOG(LogEaw, Inform, "galactic markers: ability icons %u (missing %u) at offset %g %g scale %g", skStats.uAbility,
        uAbilityMissing, safAbilityOffset[0], safAbilityOffset[1], sfAbilityScale);
}

void LoadPips()
{
    FocMtd::Atlas kAtlas;
    if (!spIcons || !FocMtd::Load(kAtlasKey, &kAtlas))
    {
        LOG(LogEaw, Error, "galactic markers: no icon atlas for the level pips");
        return;
    }
    for (unsigned int r = 0; r < 2; ++r)
    {
        PipStyle& k = skPips[r];
        for (unsigned int t = 0; t < 2; ++t)
        {
            const FocMtd::Entry* const pEntry = k.aacTextures[t][0] ? FocMtd::Find(kAtlas, k.aacTextures[t]) : 0;
            k.abHave[t] = pEntry != 0;
            if (!pEntry)
            {
                LOG(LogEaw, Warning, "galactic markers: level pip %s is not in %s",
                    k.aacTextures[t][0] ? k.aacTextures[t] : "-", kAtlasKey);
                continue;
            }
            FocMtd::Uv(*pEntry, spIcons->GetWidth(), spIcons->GetHeight(), k.aafUv[t]);
            k.aafSize[t][0] = (float)pEntry->uWidth;
            k.aafSize[t][1] = (float)pEntry->uHeight;
        }
    }
    FocMtd::Free(&kAtlas);
}

double RoundAway(float f)
{
    const double d = JsMath::Trunc(f >= 0.0f ? (double)f + 0.5 : (double)f - 0.5);
    return d == 0.0 ? 0.0 : d;
}

void SignedText(double dValue, char* acOut, size_t uSize)
{
    acOut[0] = dValue < 0.0 ? 0 : '+';
    char* const pc = acOut + (dValue < 0.0 ? 0 : 1);
    char* const pcEnd = acOut + uSize - 1;
    if (fabs(dValue) < 1e21)
    {
        snprintf(pc, (size_t)(pcEnd - pc) + 1, "%.0f", dValue);
        return;
    }
    const std::to_chars_result kResult = std::to_chars(pc, pcEnd, dValue, std::chars_format::scientific);
    *(kResult.ec == std::errc() ? kResult.ptr : pc) = 0;
}

double CreditValue(const FocCampaign::Start& kStart, unsigned int uPlanet, bool* pbIncome)
{
    *pbIncome = false;
    if (!GalacticSim::Running() || uPlanet >= GalacticSim::Planets())
    {
        return RoundAway(FocDatabase::GetFloat(kStart.akPlanets[uPlanet].uType, "Planet_Credit_Value", 0.0f));
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    *pbIncome = GalacticFog::Know(uPlanet, GalacticSim::Local()).bIncome;
    if (*pbIncome)
    {
        return RoundAway(GalacticEconomy::PlanetIncome(uPlanet));
    }
    return RoundAway(FocDatabase::GetFloat(
        kPlanet.uType, kPlanet.bDestroyed ? "Planet_Destroyed_Credit_Value" : "Planet_Credit_Value", 0.0f));
}

int PipCap(float fAuthored, float fMax)
{
    const float fCap = fAuthored < fMax ? fAuthored : fMax;
    return fCap > 0.0f ? (int)ceilf(fCap) : 0;
}

void PipCounts(const FocCampaign::Start& kStart, unsigned int uPlanet, int aiCounts[2], int aiCaps[2],
               bool abKnown[2] = 0)
{
    const FocDatabase::Object uType = kStart.akPlanets[uPlanet].uType;
    aiCaps[0] = PipCap(FocDatabase::GetFloat(uType, "Max_Space_Base", 5.0f), 5.0f);
    aiCaps[1] = PipCap(FocDatabase::GetFloat(uType, "Special_Structures_Land", 3.0f), 9.0f);
    aiCounts[0] = aiCounts[1] = 0;
    if (abKnown)
    {
        abKnown[0] = abKnown[1] = false;
    }
    if (!GalacticSim::Running() || uPlanet >= GalacticSim::Planets())
    {
        return;
    }
    const GalacticSim::SimPlanet& kPlanet = GalacticSim::Planet(uPlanet);
    const GalacticFog::Knowledge kKnow = GalacticFog::Know(uPlanet, GalacticSim::Local());
    int iGroundCount = 0;
    const unsigned int uObjects = GalacticSim::Objects();
    for (unsigned int o = 0; o < uObjects; ++o)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(o);
        if (kObject.bAlive && kObject.uPlanet == uPlanet && kObject.uKind == FocCampaign::kForceGroundStructure)
        {
            ++iGroundCount;
        }
    }
    const bool bSpace = kKnow.bSpaceLevel;
    const bool bGround = kKnow.bGroundLevel;
    const int iSpaceLevel = kPlanet.iStationLevel;
    aiCounts[0] = bSpace ? iSpaceLevel : 0;
    aiCounts[1] = bGround ? iGroundCount : 0;
    if (abKnown)
    {
        abKnown[0] = bSpace;
        abKnown[1] = bGround;
    }
}

void LoadRing()
{
    sbRing = false;
    if (!skRing.acTexture[0])
    {
        return;
    }
    FocMtd::Atlas kAtlas;
    if (!FocMtd::Load(kAtlasKey, &kAtlas))
    {
        LOG(LogEaw, Error, "galactic markers: %s did not load", kAtlasKey);
        return;
    }
    const FocMtd::Entry* const pEntry = FocMtd::Find(kAtlas, skRing.acTexture);
    spIcons = pEntry ? GalacticMaterial::LoadTexture(kAtlas.acTexture) : 0;
    if (!pEntry || !spIcons)
    {
        LOG(LogEaw, Error, "galactic markers: icon %s is not in %s or its texture %s did not load", skRing.acTexture,
            kAtlasKey, kAtlas.acTexture);
    }
    else
    {
        FocMtd::Uv(*pEntry, spIcons->GetWidth(), spIcons->GetHeight(), safRingUv);
        safRingSize[0] = (float)pEntry->uWidth;
        safRingSize[1] = (float)pEntry->uHeight;
        sbRing = true;
    }
    FocMtd::Free(&kAtlas);
}

unsigned int Name(const FocCampaign::Planet& kPlanet, wchar_t* acOut)
{
    char acId[96];
    FocNumbers::Trim(FocDatabase::Get(kPlanet.uType, "Text_ID"), acId, sizeof(acId));
    unsigned int uLength = 0;
    const wchar_t* const pcText = acId[0] ? FocText::Find(acId, &uLength) : 0;
    if (pcText && uLength)
    {
        uLength = uLength < kMaxName - 1 ? uLength : kMaxName - 1;
        memcpy(acOut, pcText, uLength * sizeof(wchar_t));
    }
    else
    {
        const char* const pcName = FocDatabase::Name(kPlanet.uType);
        uLength = 0;
        while (pcName && pcName[uLength] && uLength < kMaxName - 1)
        {
            acOut[uLength] = (wchar_t)(unsigned char)pcName[uLength];
            ++uLength;
        }
    }
    acOut[uLength] = 0;
    CharUpperBuffW(acOut, uLength);
    return uLength;
}

bool Project(const GalacticMath::Matrix& kVp, const float afPos[3], unsigned int uWidth, unsigned int uHeight,
             float afOut[2])
{
    const float* m = kVp.m;
    float afClip[4];
    for (int r = 0; r < 4; ++r)
    {
        afClip[r] = m[r * 4] * afPos[0] + m[r * 4 + 1] * afPos[1] + m[r * 4 + 2] * afPos[2] + m[r * 4 + 3];
    }
    if (!(afClip[3] > 0.0f))
    {
        return false;
    }
    const float x = afClip[0] / afClip[3];
    const float y = afClip[1] / afClip[3];
    const float z = afClip[2] / afClip[3];
    if (z < 0.0f || z > 1.0f || fabsf(x) > 1.3f || fabsf(y) > 1.3f)
    {
        return false;
    }
    afOut[0] = truncf((x * 0.5f + 0.5f) * (float)uWidth);
    afOut[1] = truncf((-y * 0.5f + 0.5f) * (float)uHeight);
    return true;
}

void Quad(float fX, float fY, float fW, float fH, const float afUv[4], unsigned int uColor, PrimVertex* pOut)
{
    const float fHalf = RedRenderer::pcHalfPixel();
    const float afX[2] = { fX - fHalf, fX + fW - fHalf };
    const float afY[2] = { fY - fHalf, fY + fH - fHalf };
    const unsigned int auCorner[6] = { 0, 1, 2, 1, 3, 2 };
    for (unsigned int i = 0; i < 6; ++i)
    {
        const unsigned int c = auCorner[i];
        PrimVertex& v = pOut[i];
        v.afPos[0] = afX[c & 1];
        v.afPos[1] = afY[c >> 1];
        v.afPos[2] = 0.0f;
        v.uColor = uColor;
        v.afUv[0] = afUv[c & 1 ? 2 : 0];
        v.afUv[1] = afUv[c >> 1 ? 3 : 1];
    }
}

unsigned int LabelLevel(unsigned int uPlanet)
{
    int aiCounts[2];
    int aiCaps[2];
    PipCounts(*spStart, uPlanet, aiCounts, aiCaps);
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    const float fCount = (float)aiCounts[1];
    return fCount < FocDatabase::GetFloat(uConstants, "Num_Structures_For_Medium_Planet_Name", 3.0f)  ? 0
           : fCount < FocDatabase::GetFloat(uConstants, "Num_Structures_For_Large_Planet_Name", 5.0f) ? 1
                                                                                                      : 2;
}

const char* LabelFace(unsigned int uLevel)
{
    return uLevel < skName.uFonts && skName.aacFonts[uLevel][0] ? skName.aacFonts[uLevel] : skName.acFont;
}

int Percent(unsigned int uPlanet)
{
    if (!GalacticSim::Running() || !GalacticCorruption::Transitioning(uPlanet) || !GalacticMarkers::Discovered(uPlanet))
    {
        return -1;
    }
    const float f = GalacticCorruption::Progress(uPlanet);
    return (int)(f < 0.0f ? 0.0f : f > 1.0f ? 100.0f : f * 100.0f);
}

unsigned int PercentText(unsigned int uPlanet, int iPercent, wchar_t* acOut, unsigned int uMax)
{
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(uPlanet);
    unsigned int uLength = 0;
    const wchar_t* const pc =
        FocText::Find(pSite && pSite->bDecreasing ? "TEXT_CORRUPTION_REMOVE_PERCENT" : "TEXT_CORRUPTION_PERCENT",
                      &uLength);
    wchar_t acNumber[16];
    const unsigned int uNumber = (unsigned int)swprintf(acNumber, 16, L"%d", iPercent);
    unsigned int uOut = 0;
    bool bDone = false;
    for (unsigned int i = 0; pc && i < uLength && uOut + 1 < uMax; ++i)
    {
        if (!bDone && pc[i] == L'%' && i + 1 < uLength && pc[i + 1] == L'd')
        {
            for (unsigned int c = 0; c < uNumber && uOut + 1 < uMax; ++c)
            {
                acOut[uOut++] = acNumber[c];
            }
            bDone = true;
            ++i;
            if (i + 2 < uLength && pc[i + 1] == L'%' && pc[i + 2] == L'%' && uOut + 1 < uMax)
            {
                acOut[uOut++] = L'%';
                i += 2;
            }
            continue;
        }
        acOut[uOut++] = pc[i];
    }
    acOut[uOut] = 0;
    return uOut;
}

int CorruptItem(unsigned int uPlanet, bool bStatus)
{
    if (!GalacticSim::Running() || !GalacticMarkers::Discovered(uPlanet))
    {
        return -2;
    }
    const int iType = GalacticCorruption::Current(uPlanet);
    if (iType == GalacticCorruption::kNone)
    {
        return GalacticCorruption::Benefits(GalacticSim::Local()) && sakCorrupt[kCorruptIcons - 1].bHave ? -1 : -2;
    }
    return bStatus && iType >= 0 && iType < GalacticCorruption::kTypes && sakCorrupt[iType].bHave ? iType : -2;
}

void BuildLabels(unsigned int uPixels, unsigned int uValuePixels)
{
    suPixels = uPixels;
    suValuePixels = uValuePixels;
    skStats.uLabels = 0;
    skStats.uValues = 0;
    const bool bText = GalacticText::Begin();
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        Mark& kMark = spMarks[i];
        kMark.bLabel = false;
        if (!kMark.bShow)
        {
            continue;
        }
        float afRgb[3];
        GalacticMarkers::OwnerColor(*spStart, i, afRgb);
        wchar_t acName[kMaxName];
        const unsigned int uLength = Name(spStart->akPlanets[i], acName);
        kMark.uLevel = LabelLevel(i);
        kMark.bLabel = bText && GalacticText::Add(acName, uLength, LabelFace(kMark.uLevel), uPixels, skName.bOutline,
                                                  afRgb, &kMark.kLabel);
        skStats.uLabels += kMark.bLabel ? 1 : 0;
        kMark.dValue = CreditValue(*spStart, i, &kMark.bIncome);
        char acValue[48];
        SignedText(kMark.dValue, acValue, sizeof(acValue));
        wchar_t acWide[48];
        unsigned int uValue = 0;
        for (; acValue[uValue]; ++uValue)
        {
            acWide[uValue] = (wchar_t)acValue[uValue];
        }
        kMark.bValue = bText && GalacticText::Add(acWide, uValue, skValue.acFont, uValuePixels, skValue.bOutline, afRgb,
                                                  &kMark.kValue);
        skStats.uValues += kMark.bValue ? 1 : 0;
        kMark.iPercent = Percent(i);
        kMark.bPercent = false;
        if (bText && kMark.iPercent >= 0)
        {
            wchar_t acPercent[128];
            const unsigned int uPercent = PercentText(i, kMark.iPercent, acPercent, 128);
            const float afYellow[3] = { 1.0f, 242.0f / 255.0f, 0.0f };
            kMark.bPercent = uPercent && GalacticText::Add(acPercent, uPercent, "EmpireAtWar-Medium", suPercentPixels,
                                                           true, afYellow, &kMark.kPercent);
        }
    }
    if (bText)
    {
        delete spLabels;
        spLabels = GalacticText::End();
    }
}

}

bool GalacticMarkers::OwnerColor(const FocCampaign::Start& kStart, unsigned int uPlanet, float afRgb[3])
{
    afRgb[0] = afRgb[1] = afRgb[2] = 1.0f;
    const char* const pcOwner = DisplayOwner(kStart, uPlanet);
    const FocDatabase::Object uFaction =
        pcOwner ? FocDatabase::Find(FocDatabase::Factions, pcOwner) : FocDatabase::kNone;
    float af[4];
    if (uFaction == FocDatabase::kNone || FocDatabase::GetFloatList(uFaction, "Color", af, 4) < 3)
    {
        return false;
    }
    for (int i = 0; i < 3; ++i)
    {
        afRgb[i] = af[i] / 255.0f;
    }
    return true;
}

unsigned int GalacticMarkers::PlanetName(const FocCampaign::Planet& kPlanet, wchar_t acOut[kMaxPlanetName])
{
    return Name(kPlanet, acOut);
}

bool GalacticMarkers::ScreenPoint(const GalacticMath::Matrix& kViewProjection, const float afPos[3], unsigned int uWidth,
                                  unsigned int uHeight, float afOut[2])
{
    return Project(kViewProjection, afPos, uWidth, uHeight, afOut);
}

void GalacticMarkers::ScreenQuad(float fX, float fY, float fW, float fH, const float afUv[4], unsigned int uColor,
                                 PrimVertex* pOut)
{
    Quad(fX, fY, fW, fH, afUv, uColor, pOut);
}

int GalacticMarkers::PickLabel(float fX, float fY)
{
    for (unsigned int i = suMarks; i-- > 0;)
    {
        const float* const r = spMarks[i].afLabelRect;
        if (spMarks[i].bLabelDrawn && fX >= r[0] && fY >= r[1] && fX < r[0] + r[2] && fY < r[1] + r[3])
        {
            return (int)i;
        }
    }
    return -1;
}

int GalacticMarkers::PickAbility(float fX, float fY)
{
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        const float* const r = spMarks[i].afAbilityRect;
        if (spMarks[i].bAbilityDrawn && fabsf(r[0] + r[2] * 0.5f - fX) <= r[2] * 0.5f &&
            fabsf(r[1] + r[3] * 0.5f - fY) <= r[3] * 0.5f)
        {
            return (int)i;
        }
    }
    return -1;
}

int GalacticMarkers::PickCorruption(float fX, float fY, int* piType)
{
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        const float* const r = spMarks[i].afCorruptRect;
        if (spMarks[i].bCorruptDrawn && fabsf(r[0] + r[2] * 0.5f - fX) <= r[2] * 0.5f &&
            fabsf(r[1] + r[3] * 0.5f - fY) <= r[3] * 0.5f)
        {
            *piType = spMarks[i].iCorrupt;
            return (int)i;
        }
    }
    return -1;
}

const char* GalacticMarkers::AbilityIcon(unsigned int uPlanet, bool* pbDrawn)
{
    *pbDrawn = false;
    if (!spMarks || uPlanet >= suMarks || !spMarks[uPlanet].bAbility)
    {
        return 0;
    }
    *pbDrawn = spMarks[uPlanet].bAbilityDrawn;
    return spMarks[uPlanet].acAbility;
}

int GalacticMarkers::PickWeather(float fX, float fY)
{
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        const float* const r = spMarks[i].afWeatherRect;
        if (spMarks[i].bWeatherDrawn && fabsf(r[0] + r[2] * 0.5f - fX) <= r[2] * 0.5f &&
            fabsf(r[1] + r[3] * 0.5f - fY) <= r[3] * 0.5f)
        {
            return (int)i;
        }
    }
    return -1;
}

void GalacticMarkers::Pips(unsigned int uPlanet, int aiCounts[2], int aiCaps[2])
{
    aiCounts[0] = aiCounts[1] = aiCaps[0] = aiCaps[1] = 0;
    if (spStart && uPlanet < suMarks)
    {
        PipCounts(*spStart, uPlanet, aiCounts, aiCaps);
    }
}

void GalacticMarkers::LevelsKnown(unsigned int uPlanet, bool* pbSpace, bool* pbGround)
{
    bool abKnown[2] = {false, false};
    if (spStart && uPlanet < suMarks)
    {
        int aiCounts[2];
        int aiCaps[2];
        PipCounts(*spStart, uPlanet, aiCounts, aiCaps, abKnown);
    }
    *pbSpace = abKnown[0];
    *pbGround = abKnown[1];
}

double GalacticMarkers::VisibleIncome(unsigned int uPlanet, bool* pbKnown)
{
    *pbKnown = false;
    return spStart && uPlanet < suMarks ? CreditValue(*spStart, uPlanet, pbKnown) : 0.0;
}

const char* GalacticMarkers::Owner(const FocCampaign::Start& kStart, unsigned int uPlanet)
{
    return GalacticSim::Running() ? GalacticSim::OwnerName(uPlanet) : kStart.akPlanets[uPlanet].pcOwner;
}

bool GalacticMarkers::Discovered(unsigned int uPlanet)
{
    return GalacticFog::Discovered(uPlanet, GalacticSim::Local());
}

bool GalacticMarkers::OwnerKnown(unsigned int uPlanet)
{
    return GalacticFog::Know(uPlanet, GalacticSim::Local()).bOwnership;
}

int GalacticMarkers::ApparentOwner(unsigned int uPlanet)
{
    if (!GalacticSim::Running() || uPlanet >= GalacticSim::Planets())
    {
        return -1;
    }
    if (OwnerKnown(uPlanet))
    {
        return GalacticSim::Planet(uPlanet).iOwner;
    }
    return GalacticFog::RecordAt(GalacticSim::Local(), uPlanet).iApparentOwner;
}

const char* GalacticMarkers::DisplayOwner(const FocCampaign::Start& kStart, unsigned int uPlanet)
{
    if (Discovered(uPlanet) && OwnerKnown(uPlanet))
    {
        return Owner(kStart, uPlanet);
    }
    const unsigned int uCount = FocDatabase::Count(FocDatabase::Factions);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const FocDatabase::Object uFaction = FocDatabase::At(FocDatabase::Factions, i);
        if (FocDatabase::GetBool(uFaction, "Is_Neutral", false))
        {
            return FocDatabase::Name(uFaction);
        }
    }
    return 0;
}

void GalacticMarkers::Refresh()
{
    if (!spMarks || !spStart)
    {
        return;
    }
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        Mark& kMark = spMarks[i];
        if (!kMark.bShow)
        {
            continue;
        }
        float afRgb[3];
        OwnerColor(*spStart, i, afRgb);
        kMark.uRingColor = GalacticMaterial::Color(afRgb[0], afRgb[1], afRgb[2], skRing.fAlpha);
    }
    BuildLabels(suPixels, suValuePixels);
    LOG(LogEaw, Inform, "galactic markers: owner colours refreshed, rings %u labels %u", skStats.uPlanets,
        skStats.uLabels);
}

bool GalacticMarkers::Build(const FocCampaign::Start& kStart, unsigned int uWidth, unsigned int uHeight)
{
    memset(&skStats, 0, sizeof(skStats));
    sbLogged = false;
    ReadStyles();
    LoadRing();
    suMarks = kStart.uPlanets;
    spMarks = new Mark[suMarks ? suMarks : 1];
    memset(spMarks, 0, sizeof(Mark) * (suMarks ? suMarks : 1));
    spStart = &kStart;
    const unsigned int uPixels = GalacticText::FontPixels(uWidth, uHeight, skName.fPoint);
    unsigned int uNoColor = 0;
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        const FocCampaign::Planet& kPlanet = kStart.akPlanets[i];
        Mark& kMark = spMarks[i];
        memcpy(kMark.afPos, kPlanet.afPos, sizeof(kMark.afPos));
        kMark.bShow = !kPlanet.bBackground;
        if (!kMark.bShow)
        {
            continue;
        }
        ++skStats.uPlanets;
        float afRgb[3];
        uNoColor += OwnerColor(kStart, i, afRgb) ? 0 : 1;
        kMark.uRingColor = GalacticMaterial::Color(afRgb[0], afRgb[1], afRgb[2], skRing.fAlpha);
        skStats.uRings += sbRing ? 1 : 0;
    }
    BuildLabels(uPixels, GalacticText::FontPixels(uWidth, uHeight, skValue.fPoint));
    LoadWeather(kStart);
    LoadPips();
    suWeatherLogged = ~0u;
    suAbilityLogged = ~0u;
    suValueLogged = ~0u;
    suPipsLogged = ~0u;
    if (uNoColor)
    {
        LOG(LogEaw, Warning, "galactic markers: %u planets have an owner without a faction Color, drawn white", uNoColor);
    }
    LOG(LogEaw, Inform, "galactic markers: planets %u labels %u rings %u font %s %u px", skStats.uPlanets,
        skStats.uLabels, skStats.uRings, LabelFace(0), uPixels);
    return true;
}

void GalacticMarkers::Release()
{
    GalacticText::Release();
    delete spLabels;
    spLabels = 0;
    delete[] spMarks;
    spMarks = 0;
    suMarks = 0;
    spIcons = 0;
    sbRing = false;
    spStart = 0;
    suPixels = 0;
    suValuePixels = 0;
}

void GalacticMarkers::Draw(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight,
                           int iSelected, bool bSelectionShown)
{
    if (!spMarks)
    {
        return;
    }
    const unsigned int uPixels = GalacticText::FontPixels(uWidth, uHeight, skName.fPoint);
    const unsigned int uValuePixels = GalacticText::FontPixels(uWidth, uHeight, skValue.fPoint);
    const unsigned int uFilters = FocUi::Filters();
    const bool bCredits = (uFilters & FocUi::kFilterCredits) != 0;
    const bool bLevels = (uFilters & FocUi::kFilterLevels) != 0;
    const bool bWeather = (uFilters & FocUi::kFilterStatus) != 0;
    bool bStale = false;
    for (unsigned int i = 0; spStart && !bStale && i < suMarks; ++i)
    {
        bool bIncome = false;
        bStale = spMarks[i].bShow && ((bCredits && CreditValue(*spStart, i, &bIncome) != spMarks[i].dValue) ||
                                      LabelLevel(i) != spMarks[i].uLevel || Percent(i) != spMarks[i].iPercent);
    }
    const unsigned int uPercentPixels = GalacticText::FontPixels(uWidth, uHeight, 6.0f);
    const bool bResized = uPixels != suPixels || uValuePixels != suValuePixels || uPercentPixels != suPercentPixels;
    if (spStart && (bResized || bStale))
    {
        suPercentPixels = uPercentPixels;
        BuildLabels(uPixels, uValuePixels);
        if (bResized)
        {
            LOG(LogEaw, Inform, "galactic markers: labels %u values %u rebuilt at %u/%u px for %ux%u", skStats.uLabels,
                skStats.uValues, uPixels, uValuePixels, uWidth, uHeight);
        }
    }
    skStats.uLabelsDrawn = 0;
    skStats.uRingsDrawn = 0;
    skStats.uWeatherDrawn = 0;
    skStats.uAbilityDrawn = 0;
    skStats.uValuesDrawn = 0;
    skStats.uPipPlanetsDrawn = 0;
    skStats.uPipsDrawn = 0;
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    const float fUi = fminf((float)uWidth / 1024.0f, (float)uHeight / 768.0f);
    RedTexture* const pText = spLabels;
    const float fAtlas = (float)GalacticText::kAtlasSize;
    unsigned int uCorruptDrawn = 0;
    unsigned int uPercentDrawn = 0;
    unsigned int uSiphonDrawn = 0;
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        Mark& kMark = spMarks[i];
        kMark.bLabelDrawn = false;
        kMark.bWeatherDrawn = false;
        kMark.bAbilityDrawn = false;
        kMark.bCorruptDrawn = false;
        kMark.bSiphonDrawn = false;
        float afPoint[2];
        if (!kMark.bShow || !Project(kViewProjection, kMark.afPos, uWidth, uHeight, afPoint))
        {
            continue;
        }
        PrimVertex akQuad[6];
        if (sbRing && (int)i != iSelected)
        {
            const float z = fUi * skRing.fScale;
            const float fW = safRingSize[0] * z;
            const float fH = safRingSize[1] * z;
            Quad(afPoint[0] - fW * 0.5f, afPoint[1] - fH * 0.5f, fW, fH, safRingUv, kMark.uRingColor, akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spIcons, akQuad, 2);
            ++skStats.uRingsDrawn;
        }
        if (kMark.bLabel && pText)
        {
            const GalacticText::Label& k = kMark.kLabel;
            const float fW = (float)k.uWidth * skName.fScale;
            const float fH = (float)k.uHeight * skName.fScale;
            float px = afPoint[0] + (skName.fOffsetX + skName.afText[0]) * fUi;
            const float py = afPoint[1] - skName.afText[1] * fUi;
            if (skName.bCenter)
            {
                px -= fW * 0.5f;
            }
            const float fX = floorf(px + 0.5f) + (float)(uWidth % 2) * 0.5f;
            const float fY = floorf(py - fH * 0.5f + 0.5f) + (float)(uHeight % 2) * 0.5f;
            const float afUv[4] = { k.uX / fAtlas, k.uY / fAtlas, (k.uX + k.uWidth) / fAtlas,
                                    (k.uY + k.uHeight) / fAtlas };
            Quad(fX, fY, fW, fH, afUv, 0xFFFFFFFFu, akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pText, akQuad, 2);
            ++skStats.uLabelsDrawn;
            kMark.afLabelRect[0] = fX;
            kMark.afLabelRect[1] = fY;
            kMark.afLabelRect[2] = fW;
            kMark.afLabelRect[3] = fH;
            kMark.bLabelDrawn = true;
        }
        if (bCredits && kMark.bValue && pText)
        {
            const GalacticText::Label& k = kMark.kValue;
            const float fW = (float)k.uWidth * skValue.fScale;
            const float fH = (float)k.uHeight * skValue.fScale;
            const float px = afPoint[0] + skValue.afOffset[0] * fUi;
            const float py = afPoint[1] - skValue.afOffset[1] * fUi;
            const float fX = floorf(px + 0.5f) + (float)(uWidth % 2) * 0.5f;
            const float fY = floorf(py - fH * 0.5f + 0.5f) + (float)(uHeight % 2) * 0.5f;
            const float afUv[4] = { k.uX / fAtlas, k.uY / fAtlas, (k.uX + k.uWidth) / fAtlas,
                                    (k.uY + k.uHeight) / fAtlas };
            Quad(fX, fY, fW, fH, afUv, 0xFFFFFFFFu, akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pText, akQuad, 2);
            ++skStats.uValuesDrawn;
        }
        if (bLevels && spIcons && GalacticMarkers::Discovered(i))
        {
            int aiCounts[2];
            int aiCaps[2];
            PipCounts(*spStart, i, aiCounts, aiCaps);
            float afRgb[3];
            GalacticMarkers::OwnerColor(*spStart, i, afRgb);
            float afDim[3];
            for (unsigned int c = 0; c < 3; ++c)
            {
                afDim[c] = (float)((int)floorf(afRgb[c] * 255.0f) >> 1) / 255.0f;
            }
            const unsigned int auTint[2] = { GalacticMaterial::Color(afRgb[0], afRgb[1], afRgb[2], 1.0f),
                                             GalacticMaterial::Color(afDim[0], afDim[1], afDim[2], 1.0f) };
            unsigned int uDrawn = 0;
            for (unsigned int r = 0; r < 2; ++r)
            {
                const PipStyle& s = skPips[r];
                const float z = fUi * s.fScale;
                float dx = 0.0f;
                for (int p = 0; p < aiCaps[r]; ++p)
                {
                    const unsigned int t = p < aiCounts[r] ? 0 : 1;
                    if (!s.abHave[t])
                    {
                        continue;
                    }
                    const float fW = s.aafSize[t][0] * z;
                    const float fH = s.aafSize[t][1] * z;
                    const float px = afPoint[0] + s.afOffset[0] * fUi + dx;
                    const float py = afPoint[1] - (s.afOffset[1] - (bCredits ? 11.0f : 0.0f)) * fUi;
                    Quad(px - fW * 0.5f, py - fH * 0.5f, fW, fH, s.aafUv[t], auTint[t], akQuad);
                    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spIcons, akQuad, 2);
                    dx += fW;
                    ++uDrawn;
                }
            }
            skStats.uPipsDrawn += uDrawn;
            skStats.uPipPlanetsDrawn += uDrawn ? 1 : 0;
        }
        if (bWeather && kMark.bWeather && spIcons && GalacticMarkers::Discovered(i))
        {
            const float z = fUi * sfWeatherScale;
            const float fW = kMark.afWeatherSize[0] * z;
            const float fH = kMark.afWeatherSize[1] * z;
            const float cx = afPoint[0] + safWeatherOffset[0] * fUi;
            const float cy = afPoint[1] - safWeatherOffset[1] * fUi;
            Quad(cx - fW * 0.5f, cy - fH * 0.5f, fW, fH, kMark.afWeatherUv, 0xFFFFFFFFu, akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spIcons, akQuad, 2);
            ++skStats.uWeatherDrawn;
            kMark.afWeatherRect[0] = cx - fW * 0.5f;
            kMark.afWeatherRect[1] = cy - fH * 0.5f;
            kMark.afWeatherRect[2] = fW;
            kMark.afWeatherRect[3] = fH;
            kMark.bWeatherDrawn = true;
        }
        if (bWeather && kMark.bAbility && spIcons && GalacticMarkers::Discovered(i))
        {
            float afRgb[3];
            GalacticMarkers::OwnerColor(*spStart, i, afRgb);
            const float z = fUi * sfAbilityScale;
            const float fW = kMark.afAbilitySize[0] * z;
            const float fH = kMark.afAbilitySize[1] * z;
            const float cx = afPoint[0] + safAbilityOffset[0] * fUi;
            const float cy = afPoint[1] - safAbilityOffset[1] * fUi;
            Quad(cx - fW * 0.5f, cy - fH * 0.5f, fW, fH, kMark.afAbilityUv,
                 GalacticMaterial::Color(afRgb[0], afRgb[1], afRgb[2], 1.0f), akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spIcons, akQuad, 2);
            ++skStats.uAbilityDrawn;
            kMark.afAbilityRect[0] = cx - fW * 0.5f;
            kMark.afAbilityRect[1] = cy - fH * 0.5f;
            kMark.afAbilityRect[2] = fW;
            kMark.afAbilityRect[3] = fH;
            kMark.bAbilityDrawn = true;
        }
        const float fRow = safStatusStart[1] + (bCredits ? sfStatusValue : 0.0f) + (bLevels ? sfStatusGround : 0.0f);
        const float cy = afPoint[1] - fRow * fUi;
        float fStatusX = afPoint[0] + safStatusStart[0] * fUi;
        const int iSiphon =
            spIcons && GalacticSim::Running() && GalacticMarkers::Discovered(i) ? GalacticCorruption::SiphonTo(i) : -1;
        const unsigned int uSiphon = iSiphon == GalacticSim::Local() ? 0 : 1;
        if (iSiphon >= 0 && sakSiphon[uSiphon].bHave && safSiphonScale[uSiphon] > 0.0f)
        {
            const CorruptIcon& k = sakSiphon[uSiphon];
            const float fW = k.afSize[0] * fUi * safSiphonScale[uSiphon];
            const float fH = k.afSize[1] * fUi * safSiphonScale[uSiphon];
            Quad(fStatusX, cy - fH * 0.5f, fW, fH, k.afUv, 0xFFFFFFFFu, akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spIcons, akQuad, 2);
            kMark.afSiphonAt[0] = fStatusX + fW * 0.5f;
            kMark.afSiphonAt[1] = cy;
            kMark.bSiphonDrawn = true;
            fStatusX += fW;
            ++uSiphonDrawn;
        }
        const int iCorrupt = spIcons ? CorruptItem(i, bWeather) : -2;
        if (iCorrupt >= -1)
        {
            const CorruptIcon& k = sakCorrupt[iCorrupt < 0 ? kCorruptIcons - 1 : (unsigned int)iCorrupt];
            const float z = fUi * sfCorruptScale;
            const float fW = k.afSize[0] * z;
            const float fH = k.afSize[1] * z;
            const float cx = fStatusX + fW * 0.5f;
            if (z > 0.0f)
            {
                Quad(cx - fW * 0.5f, cy - fH * 0.5f, fW, fH, k.afUv, 0xFFFFFFFFu, akQuad);
                GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, spIcons, akQuad, 2);
                ++uCorruptDrawn;
                kMark.iCorrupt = iCorrupt;
                kMark.afCorruptRect[0] = cx - fW * 0.5f;
                kMark.afCorruptRect[1] = cy - fH * 0.5f;
                kMark.afCorruptRect[2] = fW;
                kMark.afCorruptRect[3] = fH;
                kMark.bCorruptDrawn = true;
            }
        }
        if (kMark.bPercent && pText)
        {
            const GalacticText::Label& k = kMark.kPercent;
            const float fW = (float)k.uWidth;
            const float fH = (float)k.uHeight;
            const float fX = floorf(afPoint[0] + 30.0f * fUi + 0.5f) + (float)(uWidth % 2) * 0.5f;
            const float fY = floorf(afPoint[1] - 15.0f * fUi - fH * 0.5f + 0.5f) + (float)(uHeight % 2) * 0.5f;
            const float afUv[4] = { k.uX / fAtlas, k.uY / fAtlas, (k.uX + k.uWidth) / fAtlas,
                                    (k.uY + k.uHeight) / fAtlas };
            Quad(fX, fY, fW, fH, afUv, 0xFFFFFFFFu, akQuad);
            GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, pText, akQuad, 2);
            ++uPercentDrawn;
        }
    }
    if (uCorruptDrawn + (uPercentDrawn << 16) != suCorruptLogged)
    {
        suCorruptLogged = uCorruptDrawn + (uPercentDrawn << 16);
        char acList[1024];
        size_t uUsed = 0;
        acList[0] = 0;
        for (unsigned int i = 0; i < suMarks && uUsed < sizeof(acList); ++i)
        {
            if (spMarks[i].bCorruptDrawn)
            {
                const float* const r = spMarks[i].afCorruptRect;
                const int iWritten = snprintf(acList + uUsed, sizeof(acList) - uUsed, " %s:%s@%.0f,%.0f",
                                              FocDatabase::Name(spStart->akPlanets[i].uType),
                                              spMarks[i].iCorrupt < 0 ? "info"
                                                                      : GalacticCorruption::TypeName(spMarks[i].iCorrupt),
                                              r[0] + r[2] * 0.5f, r[1] + r[3] * 0.5f);
                uUsed += iWritten > 0 ? (size_t)iWritten : 0;
            }
        }
        LOG(LogEaw, Inform, "corrupt: icons %u percent %u (filters %u):%s", uCorruptDrawn, uPercentDrawn, uFilters,
            acList);
    }
    if (uSiphonDrawn != suSiphonLogged)
    {
        suSiphonLogged = uSiphonDrawn;
        LOG(LogEaw, Inform, "siphon: icons %u", uSiphonDrawn);
        for (unsigned int i = 0; i < suMarks; ++i)
        {
            if (spMarks[i].bSiphonDrawn)
            {
                LOG(LogEaw, Inform, "siphon: %s at %.0f,%.0f, corruption icon %s",
                    FocDatabase::Name(spStart->akPlanets[i].uType), spMarks[i].afSiphonAt[0], spMarks[i].afSiphonAt[1],
                    spMarks[i].bCorruptDrawn ? "after it" : "none");
            }
        }
    }
    if (skStats.uAbilityDrawn != suAbilityLogged)
    {
        suAbilityLogged = skStats.uAbilityDrawn;
        LOG(LogEaw, Inform, "icons: ability %u drawn (of %u, filters %u)", skStats.uAbilityDrawn, skStats.uAbility,
            uFilters);
    }
    if (skStats.uWeatherDrawn != suWeatherLogged)
    {
        suWeatherLogged = skStats.uWeatherDrawn;
        LOG(LogEaw, Inform, "galactic markers: weather icons drawn %u of %u (filters %u)", skStats.uWeatherDrawn,
            skStats.uWeather, uFilters);
    }
    if (skStats.uValuesDrawn != suValueLogged)
    {
        suValueLogged = skStats.uValuesDrawn;
        LOG(LogEaw, Inform, "galactic markers: credit text drawn %u of %u (filters %u)", skStats.uValuesDrawn,
            skStats.uValues, uFilters);
        for (unsigned int i = 0; bCredits && i < suMarks; ++i)
        {
            float afPoint[2];
            if (spMarks[i].bValue && Project(kViewProjection, spMarks[i].afPos, uWidth, uHeight, afPoint))
            {
                char acValue[48];
                SignedText(spMarks[i].dValue, acValue, sizeof(acValue));
                LOG(LogEaw, Inform, "galactic markers: credit text %s %s (%s, income %.9g)",
                    FocDatabase::Name(spStart->akPlanets[i].uType), acValue,
                    spMarks[i].bIncome ? "income" : "credit value",
                    GalacticSim::Running() ? GalacticEconomy::PlanetIncome(i) : 0.0f);
            }
        }
    }
    if (skStats.uPipsDrawn != suPipsLogged)
    {
        suPipsLogged = skStats.uPipsDrawn;
        LOG(LogEaw, Inform, "galactic markers: level pips drawn %u on %u of %u planets (filters %u)",
            skStats.uPipsDrawn, skStats.uPipPlanetsDrawn, skStats.uPlanets, uFilters);
        for (unsigned int i = 0; bLevels && i < suMarks; ++i)
        {
            float afPoint[2];
            if (spMarks[i].bShow && GalacticMarkers::Discovered(i) &&
                Project(kViewProjection, spMarks[i].afPos, uWidth, uHeight, afPoint))
            {
                int aiCounts[2];
                int aiCaps[2];
                PipCounts(*spStart, i, aiCounts, aiCaps);
                LOG(LogEaw, Inform, "galactic markers: level pips %s space %d of %d ground %d of %d",
                    FocDatabase::Name(spStart->akPlanets[i].uType), aiCounts[0], aiCaps[0], aiCounts[1], aiCaps[1]);
            }
        }
    }
    if (!sbLogged)
    {
        sbLogged = true;
        LOG(LogEaw, Inform,
            "galactic markers draw %ux%u: labels %u of planets %u, on screen labels %u rings %u, selected %d ring %s",
            uWidth, uHeight, skStats.uLabels, skStats.uPlanets, skStats.uLabelsDrawn, skStats.uRingsDrawn, iSelected,
            bSelectionShown ? "shown" : "hidden");
    }
}

const GalacticMarkers::Stats& GalacticMarkers::GetStats()
{
    return skStats;
}
