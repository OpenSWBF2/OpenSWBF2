#include <math.h>
#include <stdio.h>
#include <string.h>

#include "GalacticRoutes.h"
#include "GalacticMarkers.h"

#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticSim.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

using GalacticMaterial::PrimVertex;

const float kLift = 2.0f;
const unsigned int kSparks = 8;
const float kaSparkSeeds[kSparks] = { 0.15f, 0.4f, 0.55f, 0.89f, -0.45f, -0.7f, -0.5f, -0.89f };
const unsigned int kSparkPeriod = 50;
const unsigned int kSparkStepsPerUpdate = 2;
const float kSparkHalf = 1.75f;
const float kLogicFps = 30.0f;
const float kSparkScale = 0.7f;
const unsigned int kMaxGroups = 32;
const float kauQuadUv[4][2] = { { 1, 1 }, { 0, 1 }, { 1, 0 }, { 0, 0 } };
const unsigned int kauQuadOrder[6] = { 0, 1, 2, 1, 3, 2 };

struct Look
{
    bool bNeutral;
    bool bAdditive;
    bool bDrawable;
    float afOut[4];
    float afIn[4];
    float fWidth;
    char acTexture[64];
    char acSpark[64];
};

struct Route
{
    Look kLook;
    float afA[3];
    float afB[3];
    float afAcross[3];
    float afAlong[3];
    bool bVisible;
    unsigned int uSource;
    unsigned int uGroup;
    unsigned int uSparkGroup;
    unsigned int uTicks;
    float fClock;
};

struct Group
{
    RedTexture* pTexture;
    bool bAdditive;
    bool bSpark;
};

Route* spRoutes;
unsigned int suRoutes;
Group sakGroups[kMaxGroups];
unsigned int suGroups;
bool sbGroupsFull;
PrimVertex* spVertices;
unsigned int suVertexCap;
float sfZoom;
GalacticRoutes::Stats skStats;
bool sbLogged;

bool Same(const char* a, const char* b)
{
    return a && b && _stricmp(a, b) == 0;
}

const char* Child(FocDatabase::Node uBlock, const char* pcTag)
{
    if (uBlock == FocDatabase::kNone)
    {
        return 0;
    }
    const FocDatabase::Node uNode = FocDatabase::NodeChild(uBlock, pcTag);
    return uNode != FocDatabase::kNone ? FocDatabase::NodeText(uNode) : 0;
}

void Rgba(const char* pcText, float afOut[4])
{
    float af[8];
    const unsigned int uCount = pcText ? FocNumbers::ParseFloatList(pcText, af, 8) : 0;
    if (uCount < 3)
    {
        afOut[0] = afOut[1] = afOut[2] = 0.5f;
        afOut[3] = 1.0f;
        return;
    }
    for (unsigned int i = 0; i < 3; ++i)
    {
        afOut[i] = af[i] / 255.0f;
    }
    afOut[3] = uCount > 3 ? af[3] / 255.0f : 1.0f;
}

const char* Style(const char* pcA, const char* pcB, const char* pcViewer, bool bSimplified)
{
    const FocDatabase::Object uFaction = pcA ? FocDatabase::Find(FocDatabase::Factions, pcA) : FocDatabase::kNone;
    if (!pcA || !pcB || !Same(pcA, pcB) || uFaction == FocDatabase::kNone ||
        FocDatabase::GetBool(uFaction, "Is_Neutral", false))
    {
        return "Neutral";
    }
    if (bSimplified)
    {
        return Same(pcA, pcViewer) ? "Ally" : "Enemy";
    }
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    char acGood[64];
    char acEvil[64];
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Good_Side_Name"), acGood, sizeof(acGood));
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Evil_Side_Name"), acEvil, sizeof(acEvil));
    return Same(pcA, acGood) ? "Good" : Same(pcA, acEvil) ? "Evil" : "Corrupt";
}

FocDatabase::Node Block(FocDatabase::Object uLine, const char* pcStyle)
{
    const unsigned int uCount = FocDatabase::CountSubs(uLine, "Settings_For_Faction");
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const FocDatabase::Node uBlock = FocDatabase::Sub(uLine, "Settings_For_Faction", i);
        if (Same(FocDatabase::NodeName(uBlock), pcStyle))
        {
            return uBlock;
        }
    }
    return FocDatabase::kNone;
}

void MakeLook(const FocCampaign::Start& kStart, const FocCampaign::Route& kRoute, Look* pLook)
{
    const int iA = GalacticMarkers::ApparentOwner(kRoute.uA);
    const int iB = GalacticMarkers::ApparentOwner(kRoute.uB);
    const char* const pcA = iA >= 0 ? GalacticSim::PlayerName(iA) : 0;
    const char* const pcB = iB >= 0 ? GalacticSim::PlayerName(iB) : 0;
    const char* const pcViewer =
        kStart.uLocal < kStart.uPlayers ? FocDatabase::Name(kStart.akPlayers[kStart.uLocal].uFaction) : 0;
    char acLine[64];
    FocNumbers::Trim(FocDatabase::Get(kRoute.uType, "Visible_Line_Name"), acLine, sizeof(acLine));
    FocDatabase::Object uLine = FocDatabase::Find(FocDatabase::TradeRouteLines, acLine[0] ? acLine : "Default");
    if (uLine == FocDatabase::kNone)
    {
        uLine = FocDatabase::Find(FocDatabase::TradeRouteLines, "DEFAULT");
    }
    const char* pcStyle = Style(pcA, pcB, pcViewer, false);
    FocDatabase::Node uBlock = uLine != FocDatabase::kNone ? Block(uLine, pcStyle) : FocDatabase::kNone;
    if (uBlock == FocDatabase::kNone)
    {
        pcStyle = Style(pcA, pcB, pcViewer, true);
        uBlock = uLine != FocDatabase::kNone ? Block(uLine, pcStyle) : FocDatabase::kNone;
    }
    pLook->bNeutral = Same(pcStyle, "Neutral");
    Rgba(Child(uBlock, "Color_Zoomed_Out"), pLook->afOut);
    Rgba(Child(uBlock, "Color_Zoomed_In"), pLook->afIn);
    float fWidth = 0.0f;
    const char* const pcWidth = Child(uBlock, "Width");
    pLook->fWidth = pcWidth && FocNumbers::ParseFloat(pcWidth, &fWidth) ? fWidth : 0.0f;
    char acMode[32];
    FocNumbers::Trim(Child(uBlock, "Render_Mode"), acMode, sizeof(acMode));
    if (!acMode[0])
    {
        strcpy(acMode, "ADDITIVE");
    }
    _strupr(acMode);
    const size_t uMode = strlen(acMode);
    pLook->bAdditive = uMode >= 8 && strcmp(acMode + uMode - 8, "ADDITIVE") == 0;
    pLook->bDrawable = pLook->bAdditive || strcmp(acMode, "ALPHA") == 0;
    FocNumbers::Trim(Child(uBlock, "Texture_Name"), pLook->acTexture, sizeof(pLook->acTexture));
    if (!pLook->acTexture[0])
    {
        strcpy(pLook->acTexture, "W_galaxy_line_alpha.tga");
    }
    FocNumbers::Trim(Child(uBlock, "Spark_Texture_Name"), pLook->acSpark, sizeof(pLook->acSpark));
    if (!pLook->acSpark[0])
    {
        strcpy(pLook->acSpark, "w_galaxy_dot.tga");
    }
}

RedTexture* Texture(const char* pcFile)
{
    char acName[128];
    const int iLen = _snprintf(acName, sizeof(acName), "Data\\Art\\Textures\\%s", pcFile);
    if (iLen < 0 || (size_t)iLen >= sizeof(acName))
    {
        return 0;
    }
    RedTexture* const pTexture = GalacticMaterial::LoadTexture(acName);
    if (!pTexture)
    {
        LOG(LogEaw, Warning, "galactic routes: texture %s did not load, its lanes are not drawn", acName);
    }
    return pTexture;
}

unsigned int GroupOf(RedTexture* pTexture, bool bAdditive, bool bSpark)
{
    for (unsigned int i = 0; i < suGroups; ++i)
    {
        if (sakGroups[i].pTexture == pTexture && sakGroups[i].bAdditive == bAdditive && sakGroups[i].bSpark == bSpark)
        {
            return i;
        }
    }
    if (suGroups == kMaxGroups)
    {
        if (!sbGroupsFull)
        {
            sbGroupsFull = true;
            LOG(LogEaw, Warning, "galactic routes: more than %u texture and blend batches, the rest are not drawn",
                kMaxGroups);
        }
        return kMaxGroups;
    }
    const Group kGroup = { pTexture, bAdditive, bSpark };
    sakGroups[suGroups] = kGroup;
    return suGroups++;
}

void Regroup(const FocCampaign::Start& kStart, Route& kRoute)
{
    if (!kRoute.kLook.bDrawable)
    {
        LOG(LogEaw, Warning, "galactic routes: route %s has a render mode with no port, not drawn",
            FocDatabase::Name(kStart.akRoutes[kRoute.uSource].uType));
        kRoute.uGroup = kRoute.uSparkGroup = kMaxGroups;
        return;
    }
    RedTexture* const pLane = Texture(kRoute.kLook.acTexture);
    RedTexture* const pSpark = Texture(kRoute.kLook.acSpark);
    kRoute.uGroup = pLane ? GroupOf(pLane, kRoute.kLook.bAdditive, false) : kMaxGroups;
    kRoute.uSparkGroup = pSpark ? GroupOf(pSpark, true, true) : kMaxGroups;
}

void Axes(Route& kRoute)
{
    const float dx = kRoute.afB[0] - kRoute.afA[0];
    const float dy = kRoute.afB[1] - kRoute.afA[1];
    const float dz = kRoute.afB[2] - kRoute.afA[2];
    const float fFlat = sqrtf(dx * dx + dy * dy);
    float fLength = sqrtf(dx * dx + dy * dy + dz * dz);
    fLength = fLength > 0.0f ? fLength : 1.0f;
    if (fFlat > 0.0f)
    {
        kRoute.afAcross[0] = dy / fFlat;
        kRoute.afAcross[1] = -dx / fFlat;
    }
    else
    {
        kRoute.afAcross[0] = 0.0f;
        kRoute.afAcross[1] = -1.0f;
    }
    kRoute.afAcross[2] = 0.0f;
    kRoute.afAlong[0] = dx / fLength;
    kRoute.afAlong[1] = dy / fLength;
    kRoute.afAlong[2] = dz / fLength;
}

void Lerp(const Look& kLook, float afOut[4])
{
    for (int i = 0; i < 4; ++i)
    {
        afOut[i] = kLook.afOut[i] + (kLook.afIn[i] - kLook.afOut[i]) * sfZoom;
    }
}

float SparkFraction(float fSeed, unsigned int uTicks)
{
    const float t = fabsf(fSeed) + (fSeed < 0.0f ? -(float)uTicks : (float)uTicks) / (float)kSparkPeriod;
    return fmodf(fmodf(t, 1.0f) + 1.0f, 1.0f);
}

void Put(PrimVertex* pQuad, const float aafCorner[4][3], unsigned int uColor)
{
    for (unsigned int i = 0; i < 6; ++i)
    {
        const unsigned int c = kauQuadOrder[i];
        memcpy(pQuad[i].afPos, aafCorner[c], sizeof(pQuad[i].afPos));
        pQuad[i].uColor = uColor;
        pQuad[i].afUv[0] = kauQuadUv[c][0];
        pQuad[i].afUv[1] = kauQuadUv[c][1];
    }
}

unsigned int Lane(const Route& kRoute, PrimVertex* pOut)
{
    float af[4];
    Lerp(kRoute.kLook, af);
    float fWidth = kRoute.kLook.fWidth;
    if (!(fWidth > 0.0f))
    {
        const Group& kGroup = sakGroups[kRoute.uGroup];
        fWidth = kGroup.pTexture ? (float)kGroup.pTexture->GetHeight() : 1.0f;
    }
    const float h = fWidth * 0.5f;
    float aafCorner[4][3];
    for (int k = 0; k < 3; ++k)
    {
        aafCorner[0][k] = kRoute.afA[k] - kRoute.afAcross[k] * h;
        aafCorner[1][k] = kRoute.afA[k] + kRoute.afAcross[k] * h;
        aafCorner[2][k] = kRoute.afB[k] - kRoute.afAcross[k] * h;
        aafCorner[3][k] = kRoute.afB[k] + kRoute.afAcross[k] * h;
    }
    Put(pOut, aafCorner, GalacticMaterial::Color(af[0], af[1], af[2], af[3]));
    return 2;
}

bool SparksOn(const Route& kRoute)
{
    return kRoute.bVisible && !kRoute.kLook.bNeutral && sfZoom < 1.0f;
}

unsigned int Sparks(const Route& kRoute, PrimVertex* pOut)
{
    float af[4];
    Lerp(kRoute.kLook, af);
    for (int i = 0; i < 4; ++i)
    {
        af[i] = floorf(af[i] * kSparkScale * 255.0f) / 255.0f;
    }
    const unsigned int uColor = GalacticMaterial::Color(af[0], af[1], af[2], af[3]);
    for (unsigned int s = 0; s < kSparks; ++s)
    {
        const float t = SparkFraction(kaSparkSeeds[s], kRoute.uTicks);
        float aafCorner[4][3];
        for (unsigned int j = 0; j < 4; ++j)
        {
            const float sx = (j & 1 ? 1.0f : -1.0f) * kSparkHalf;
            const float sz = (j & 2 ? 1.0f : -1.0f) * kSparkHalf;
            for (int k = 0; k < 3; ++k)
            {
                aafCorner[j][k] = kRoute.afA[k] + (kRoute.afB[k] - kRoute.afA[k]) * t + kRoute.afAcross[k] * sx +
                                  kRoute.afAlong[k] * sz;
            }
        }
        Put(pOut + s * 6, aafCorner, uColor);
    }
    return kSparks * 2;
}

}

bool GalacticRoutes::Build(const FocCampaign::Start& kStart)
{
    memset(&skStats, 0, sizeof(skStats));
    sbLogged = false;
    sfZoom = 0.0f;
    suGroups = 0;
    sbGroupsFull = false;
    suRoutes = kStart.uRoutes;
    spRoutes = new Route[kStart.uRoutes ? kStart.uRoutes : 1];
    unsigned int uDrawable = 0;
    for (unsigned int r = 0; r < kStart.uRoutes; ++r)
    {
        const FocCampaign::Route& kSource = kStart.akRoutes[r];
        Route& kRoute = spRoutes[r];
        memset(&kRoute, 0, sizeof(kRoute));
        kRoute.uSource = r;
        MakeLook(kStart, kSource, &kRoute.kLook);
        for (int k = 0; k < 3; ++k)
        {
            kRoute.afA[k] = kStart.akPlanets[kSource.uA].afPos[k];
            kRoute.afB[k] = kStart.akPlanets[kSource.uB].afPos[k];
        }
        kRoute.afA[2] += kLift;
        kRoute.afB[2] += kLift;
        Axes(kRoute);
        kRoute.bVisible = kStart.uLocal < kStart.uPlayers && kStart.akPlayers[kStart.uLocal].abDiscovered[kSource.uA] &&
                          kStart.akPlayers[kStart.uLocal].abDiscovered[kSource.uB];
        skStats.uGated += kRoute.bVisible ? 1 : 0;
        Regroup(kStart, kRoute);
        uDrawable += kRoute.kLook.bDrawable ? 1 : 0;
    }
    skStats.uRoutes = kStart.uRoutes;
    suVertexCap = (suRoutes ? suRoutes : 1) * kSparks * 6;
    spVertices = new PrimVertex[suVertexCap];
    LOG(LogEaw, Inform, "galactic routes: %u routes, %u with both ends discovered, %u drawable, %u batches",
        kStart.uRoutes, skStats.uGated, uDrawable, suGroups);
    return true;
}

void GalacticRoutes::Refresh(const FocCampaign::Start& kStart)
{
    unsigned int uDrawable = 0;
    unsigned int uGated = 0;
    suGroups = 0;
    sbGroupsFull = false;
    for (unsigned int i = 0; i < suRoutes; ++i)
    {
        Route& kRoute = spRoutes[i];
        const FocCampaign::Route& kSource = kStart.akRoutes[kRoute.uSource];
        kRoute.bVisible = GalacticMarkers::Discovered(kSource.uA) && GalacticMarkers::Discovered(kSource.uB);
        uGated += kRoute.bVisible ? 1 : 0;
        MakeLook(kStart, kSource, &kRoute.kLook);
        Regroup(kStart, kRoute);
        uDrawable += kRoute.kLook.bDrawable ? 1 : 0;
    }
    LOG(LogEaw, Inform,
        "galactic routes: owner styles refreshed, %u routes, %u with both ends discovered, %u drawable, %u batches",
        suRoutes, uGated, uDrawable, suGroups);
}

void GalacticRoutes::Segment(const float afA[3], const float afB[3], float fWidth, unsigned int uColor,
                             GalacticMaterial::PrimVertex* pOut)
{
    Route kRoute;
    memcpy(kRoute.afA, afA, sizeof(kRoute.afA));
    memcpy(kRoute.afB, afB, sizeof(kRoute.afB));
    Axes(kRoute);
    const float h = fWidth * 0.5f;
    float aafCorner[4][3];
    for (int k = 0; k < 3; ++k)
    {
        aafCorner[0][k] = afA[k] - kRoute.afAcross[k] * h;
        aafCorner[1][k] = afA[k] + kRoute.afAcross[k] * h;
        aafCorner[2][k] = afB[k] - kRoute.afAcross[k] * h;
        aafCorner[3][k] = afB[k] + kRoute.afAcross[k] * h;
    }
    Put(pOut, aafCorner, uColor);
}

void GalacticRoutes::Release()
{
    delete[] spRoutes;
    delete[] spVertices;
    spRoutes = 0;
    spVertices = 0;
    suRoutes = suVertexCap = suGroups = 0;
}

void GalacticRoutes::Update(float fDeltaSeconds)
{
    if (!(fDeltaSeconds > 0.0f))
    {
        return;
    }
    for (unsigned int i = 0; i < suRoutes; ++i)
    {
        Route& kRoute = spRoutes[i];
        if (!SparksOn(kRoute))
        {
            continue;
        }
        kRoute.fClock += fDeltaSeconds * kLogicFps;
        const float fWhole = floorf(kRoute.fClock);
        kRoute.fClock -= fWhole;
        const unsigned int uSteps = (unsigned int)fmodf(fWhole, (float)kSparkPeriod) * kSparkStepsPerUpdate;
        kRoute.uTicks = (kRoute.uTicks + uSteps) % kSparkPeriod;
    }
}

void GalacticRoutes::SetZoom(float fZoom)
{
    if (fZoom == sfZoom)
    {
        return;
    }
    sfZoom = fZoom;
    for (unsigned int i = 0; i < suRoutes; ++i)
    {
        spRoutes[i].uTicks = 0;
        spRoutes[i].fClock = 0.0f;
    }
}

void GalacticRoutes::Draw(const GalacticMath::Matrix& kViewProjection)
{
    if (!spRoutes || !spVertices)
    {
        return;
    }
    skStats.uDrawn = 0;
    skStats.uSparkRoutes = 0;
    for (unsigned int g = 0; g < suGroups; ++g)
    {
        const Group& kGroup = sakGroups[g];
        unsigned int uTriangles = 0;
        for (unsigned int i = 0; i < suRoutes; ++i)
        {
            const Route& kRoute = spRoutes[i];
            if (kGroup.bSpark ? kRoute.uSparkGroup != g || !SparksOn(kRoute) : kRoute.uGroup != g || !kRoute.bVisible)
            {
                continue;
            }
            if (uTriangles * 3 + kSparks * 6 > suVertexCap)
            {
                break;
            }
            uTriangles += kGroup.bSpark ? Sparks(kRoute, spVertices + uTriangles * 3) : Lane(kRoute, spVertices + uTriangles * 3);
            ++(kGroup.bSpark ? skStats.uSparkRoutes : skStats.uDrawn);
        }
        for (unsigned int uPass = 0; uPass < 2; ++uPass)
        {
            GalacticMaterial::DrawPrims(kGroup.bAdditive, true,
                                        kGroup.bSpark ? GalacticMaterial::PrimLinear : GalacticMaterial::PrimAnisotropic,
                                        kViewProjection, kGroup.pTexture, spVertices, uTriangles);
        }
    }
    if (!sbLogged)
    {
        sbLogged = true;
        LOG(LogEaw, Inform, "galactic routes drawn %u of %u, gated %u, with sparks %u", skStats.uDrawn,
            skStats.uRoutes, skStats.uGated, skStats.uSparkRoutes);
    }
}

const GalacticRoutes::Stats& GalacticRoutes::GetStats()
{
    return skStats;
}
