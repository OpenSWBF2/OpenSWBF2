#include <windows.h>
#include <math.h>
#include <string.h>

#include "GalacticMarkers.h"

#include "GalacticText.h"

#include "EawFL/FocDatabase.h"
#include "EawFL/FocMtd.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/FocText.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

using GalacticMaterial::PrimVertex;

const unsigned int kMaxFonts = 4;
const unsigned int kMaxName = 128;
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

struct Mark
{
    float afPos[3];
    bool bShow;
    bool bLabel;
    GalacticText::Label kLabel;
    unsigned int uRingColor;
};

Mark* spMarks;
unsigned int suMarks;
RedTexture* spIcons;
float safRingUv[4];
float safRingSize[2];
bool sbRing;
NameStyle skName;
RingStyle skRing;
GalacticMarkers::Stats skStats;
bool sbLogged;
const FocCampaign::Start* spStart;
unsigned int suPixels;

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

FocDatabase::Node Component(const char* pcName)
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
    if (pcValue && FocNumbers::ParseFloatList(pcValue, af, 8) >= 2)
    {
        afOut[0] = af[0];
        afOut[1] = af[1];
        return;
    }
    afOut[0] = fX;
    afOut[1] = fY;
}

float Number(FocDatabase::Node uComponent, const char* pcTag, float fDefault)
{
    float f = 0.0f;
    const char* const pcValue = Value(uComponent, pcTag);
    return pcValue && FocNumbers::ParseFloat(pcValue, &f) ? f : fDefault;
}

bool IsNo(const char* pcValue)
{
    char ac[16];
    FocNumbers::Trim(pcValue, ac, sizeof(ac));
    return _stricmp(ac, "false") == 0 || _stricmp(ac, "no") == 0 || strcmp(ac, "0") == 0;
}

void ReadStyles()
{
    const FocDatabase::Node uName = Component("g_planet_name");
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

    const FocDatabase::Node uRing = Component("g_planet_ring");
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
    skRing.fAlpha = pcColor && FocNumbers::ParseFloatList(pcColor, afColor, 4) >= 4 ? afColor[3] / 255.0f : 1.0f;
    LOG(LogEaw, Inform,
        "galactic markers: name font %s (%u alternates, first %s) %.1f pt offset %.1f text %.1f %.1f %s outline %s "
        "scale %.2f; ring %s scale %.2f alpha %.3f",
        skName.acFont, skName.uFonts, skName.uFonts ? skName.aacFonts[0] : "-", skName.fPoint, skName.fOffsetX,
        skName.afText[0], skName.afText[1], skName.bCenter ? "centred" : "left", skName.bOutline ? "on" : "off",
        skName.fScale, skRing.acTexture[0] ? skRing.acTexture : "-", skRing.fScale, skRing.fAlpha);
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
        uLength = uLength < kMaxName ? uLength : kMaxName;
        memcpy(acOut, pcText, uLength * sizeof(wchar_t));
    }
    else
    {
        const char* const pcName = FocDatabase::Name(kPlanet.uType);
        uLength = 0;
        while (pcName && pcName[uLength] && uLength < kMaxName)
        {
            acOut[uLength] = (wchar_t)(unsigned char)pcName[uLength];
            ++uLength;
        }
    }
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

const char* LabelFace()
{
    return skName.uFonts ? skName.aacFonts[0] : skName.acFont;
}

void BuildLabels(unsigned int uPixels)
{
    suPixels = uPixels;
    skStats.uLabels = 0;
    const char* const pcFace = LabelFace();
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
        kMark.bLabel = bText && GalacticText::Add(acName, uLength, pcFace, uPixels, skName.bOutline, afRgb, &kMark.kLabel);
        skStats.uLabels += kMark.bLabel ? 1 : 0;
    }
    if (bText)
    {
        GalacticText::End();
    }
}

}

bool GalacticMarkers::OwnerColor(const FocCampaign::Start& kStart, unsigned int uPlanet, float afRgb[3])
{
    afRgb[0] = afRgb[1] = afRgb[2] = 1.0f;
    const char* const pcOwner = FocCampaign::DisplayOwner(kStart, uPlanet);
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
    BuildLabels(uPixels);
    if (uNoColor)
    {
        LOG(LogEaw, Warning, "galactic markers: %u planets have an owner without a faction Color, drawn white", uNoColor);
    }
    LOG(LogEaw, Inform, "galactic markers: planets %u labels %u rings %u font %s %u px", skStats.uPlanets,
        skStats.uLabels, skStats.uRings, LabelFace(), uPixels);
    return true;
}

void GalacticMarkers::Release()
{
    GalacticText::Release();
    delete[] spMarks;
    spMarks = 0;
    suMarks = 0;
    spIcons = 0;
    sbRing = false;
    spStart = 0;
    suPixels = 0;
}

void GalacticMarkers::Draw(const GalacticMath::Matrix& kViewProjection, unsigned int uWidth, unsigned int uHeight,
                           int iSelected, bool bSelectionShown)
{
    if (!spMarks)
    {
        return;
    }
    const unsigned int uPixels = GalacticText::FontPixels(uWidth, uHeight, skName.fPoint);
    if (spStart && uPixels != suPixels)
    {
        BuildLabels(uPixels);
        LOG(LogEaw, Inform, "galactic markers: labels %u rebuilt at %u px for %ux%u", skStats.uLabels, uPixels, uWidth,
            uHeight);
    }
    skStats.uLabelsDrawn = 0;
    skStats.uRingsDrawn = 0;
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    const float fUi = fminf((float)uWidth / 1024.0f, (float)uHeight / 768.0f);
    RedTexture* const pText = GalacticText::Atlas();
    const float fAtlas = (float)GalacticText::kAtlasSize;
    for (unsigned int i = 0; i < suMarks; ++i)
    {
        const Mark& kMark = spMarks[i];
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
