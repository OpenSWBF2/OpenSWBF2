#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FocUiCard.h"
#include "FocUiHeroBar.h"
#include "FocUiMap.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticFleets.h"
#include "EawFL/GalacticHeroes.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticTypes.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Util/RedLog.h"
#include "ZlibFL/zlib.h"

namespace
{
using FocDatabase::Object;
using FocUiStyle::Icon;
using GalacticMaterial::PrimVertex;
using FocUiHeroBar::Entry;

const Object kNone = FocDatabase::kNone;
const unsigned int kMaxSlots = 16;
const unsigned int kMaxVariants = 16;
const unsigned int kMaxEntries = kMaxSlots;
const unsigned int kMaxShown = 11;
const int kDefaultRank = 25;
const char kFrameComponent[] = "good_hero_frame";
const char kFrameFallback[] = "i_main_hero_frame_rebel.alo";
const char kIconComponent[] = "g_hero_icon";

struct Plate
{
    PrimVertex* pGui;
    PrimVertex* pScreen;
    unsigned int uTriangles;
    RedTexture* pTexture;
    bool bAdditive;
};

struct Slot
{
    int iWidget;
    float afRect[4];
    float afOrigin[2];
    float fScale;
    Icon kRing;
    Icon kOver;
};

struct Candidate
{
    Entry kEntry;
    unsigned int uCrc;
};

FocUiStyle::Art skArt;
Plate saPlates[kMaxVariants];
unsigned int suPlates;
Slot saSlots[kMaxSlots];
unsigned int suSlots;
Icon skBuild;
Icon saPortraits[kMaxEntries];
Object sauPortrait[kMaxEntries];
Entry saEntries[kMaxEntries];
unsigned int suEntries;
int siPlate = -1;
bool sbBuilt;
bool sbShown;
unsigned int suVariant;
FocUi::Handler spfnPress;
unsigned int suLoggedEntries = ~0u;
unsigned int suLoggedScheduled = ~0u;
unsigned int suLoggedVariant = ~0u;

void TokenIcon(const char* pcComponent, const char* pcTag, Icon* pOut)
{
    char acName[96];
    pOut->bLoaded = false;
    if (FocUiStyle::ValueToken(pcComponent, pcTag, 0, acName, sizeof(acName)))
    {
        FocUiStyle::LoadArtIcon(skArt, acName, pOut);
    }
}

bool Named(Object uType)
{
    return uType != kNone && FocDatabase::GetBool(uType, "Is_Named_Hero", false);
}

Object HeroType(const GalacticSim::SimObject& kObject)
{
    const Object uType = kObject.uCarries != kNone ? kObject.uCarries : kObject.uType;
    if (Named(uType))
    {
        return uType;
    }
    Object uHero = kNone;
    GalacticTypes::ForEachListItem(uType, "Company_Units", [&](const char* pcItem) {
        const Object uMember = FocDatabase::Find(FocDatabase::GameObjects, pcItem);
        uHero = Named(uMember) ? uMember : kNone;
        return uHero == kNone;
    });
    return uHero;
}

bool IconName(Object uType, char* acOut, size_t uSize)
{
    FocNumbers::Trim(FocDatabase::Get(uType, "Icon_Name"), acOut, uSize);
    return acOut[0] != 0;
}

bool InTransit(const GalacticSim::SimObject& kObject)
{
    return kObject.uFleet != GalacticFleets::kNoFleet && kObject.uFleet < GalacticFleets::Count() &&
           GalacticFleets::At(kObject.uFleet).bOnLeg;
}

unsigned int NameCrc(Object uType)
{
    char acUpper[256];
    const char* const pcName = FocDatabase::Name(uType);
    size_t u = 0;
    for (; pcName && pcName[u] && u + 1 < sizeof(acUpper); ++u)
    {
        acUpper[u] = (char)toupper((unsigned char)pcName[u]);
    }
    acUpper[u] = 0;
    return (unsigned int)crc32(0L, (const Bytef*)acUpper, (uInt)u);
}

bool RankOrder(const Candidate& kA, const Candidate& kB)
{
    if (kA.kEntry.iRank != kB.kEntry.iRank)
    {
        const bool bA = kA.kEntry.iRank > 0;
        const bool bB = kB.kEntry.iRank > 0;
        if (bA != bB)
        {
            return bA;
        }
        if (bA)
        {
            return kA.kEntry.iRank < kB.kEntry.iRank;
        }
    }
    return kA.uCrc != kB.uCrc ? kA.uCrc < kB.uCrc : kA.kEntry.uType < kB.kEntry.uType;
}

Candidate MakeCandidate(Object uType, unsigned int uPlanet)
{
    Candidate k;
    memset(&k, 0, sizeof(k));
    k.kEntry.uType = uType;
    k.kEntry.uPlanet = uPlanet;
    k.kEntry.fCompletion = 1.0f;
    k.kEntry.iRank = FocDatabase::GetInt(uType, "Ranking_In_Category", kDefaultRank);
    k.uCrc = NameCrc(uType);
    return k;
}

void Keep(Candidate* pOut, unsigned int* puCount, unsigned int uMax, const Candidate& k)
{
    unsigned int j = *puCount;
    while (j > 0 && RankOrder(k, pOut[j - 1]))
    {
        --j;
    }
    if (j >= uMax)
    {
        return;
    }
    const unsigned int uLast = *puCount < uMax ? *puCount : uMax - 1;
    for (unsigned int m = uLast; m > j; --m)
    {
        pOut[m] = pOut[m - 1];
    }
    pOut[j] = k;
    *puCount = *puCount < uMax ? *puCount + 1 : uMax;
}

unsigned int Collect(Candidate* pOut, unsigned int uMax)
{
    const int iLocal = GalacticSim::Local();
    unsigned int uCount = 0;
    if (iLocal < 0)
    {
        return 0;
    }
    char acIcon[96];
    for (unsigned int i = 0; i < GalacticSim::Objects(); ++i)
    {
        const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(i);
        if (!kObject.bAlive || kObject.iOwner != iLocal || kObject.uPlanet >= GalacticSim::Planets() ||
            InTransit(kObject))
        {
            continue;
        }
        const Object uHero = HeroType(kObject);
        if (uHero == kNone || !IconName(uHero, acIcon, sizeof(acIcon)))
        {
            continue;
        }
        bool bSeen = false;
        for (unsigned int c = 0; c < uCount && !bSeen; ++c)
        {
            bSeen = !pOut[c].kEntry.bScheduled && pOut[c].kEntry.uType == uHero;
        }
        if (!bSeen)
        {
            Keep(pOut, &uCount, uMax, MakeCandidate(uHero, kObject.uPlanet));
        }
    }
    const long long iFrame = (long long)GalacticClock::ModeFrame();
    for (unsigned int u = 0; u < GalacticHeroes::Count(); ++u)
    {
        const GalacticHeroes::Return& kReturn = GalacticHeroes::At(u);
        if (kReturn.iOwner != iLocal || !Named(kReturn.uType) || kReturn.iStartFrame > kReturn.iDueFrame ||
            !IconName(kReturn.uType, acIcon, sizeof(acIcon)))
        {
            continue;
        }
        Candidate k = MakeCandidate(kReturn.uType, kReturn.uFromPlanet);
        k.kEntry.bScheduled = true;
        k.kEntry.iStart = kReturn.iStartFrame;
        k.kEntry.iDue = kReturn.iDueFrame;
        k.kEntry.fCompletion = 0.0f;
        if (iFrame >= kReturn.iStartFrame && iFrame <= kReturn.iDueFrame)
        {
            k.kEntry.fCompletion = kReturn.iDueFrame == kReturn.iStartFrame
                                       ? 1.0f
                                       : (float)((double)(iFrame - kReturn.iStartFrame) /
                                                 (double)(kReturn.iDueFrame - kReturn.iStartFrame));
        }
        Keep(pOut, &uCount, uMax, k);
    }
    return uCount;
}

float Unit()
{
    return FocUi::PanelScale();
}

void ToScreen(float fGuiX, float fGuiY, unsigned int uWidth, float afOut[2])
{
    const float s = Unit();
    afOut[0] = (float)uWidth + fGuiX * s;
    afOut[1] = -fGuiY * s;
}

void RingBox(const Slot& kSlot, const Icon& kIcon, unsigned int uWidth, float afOut[4])
{
    const float s = Unit();
    float afCentre[2];
    ToScreen(kSlot.afOrigin[0], kSlot.afOrigin[1], uWidth, afCentre);
    const float fW = fminf(kSlot.afRect[2], kIcon.afSize[0] * kSlot.fScale) * s;
    const float fH = fminf(kSlot.afRect[3], kIcon.afSize[1] * kSlot.fScale) * s;
    afOut[0] = afCentre[0] - fW * 0.5f;
    afOut[1] = afCentre[1] - fH * 0.5f;
    afOut[2] = fW;
    afOut[3] = fH;
}

void FaceBox(const float afRing[4], const Icon& kRing, const Icon& kFace, float afOut[4])
{
    const float fW = kRing.afSize[0] > 0.0f ? afRing[2] * kFace.afSize[0] / kRing.afSize[0] : afRing[2];
    const float fH = kRing.afSize[1] > 0.0f ? afRing[3] * kFace.afSize[1] / kRing.afSize[1] : afRing[3];
    afOut[0] = afRing[0] + (afRing[2] - fW) * 0.5f;
    afOut[1] = afRing[1] + (afRing[3] - fH) * 0.5f;
    afOut[2] = fW;
    afOut[3] = fH;
}

void DrawIcon(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afBox[4], unsigned int uColor)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(afBox[0], afBox[1], afBox[2], afBox[3], kIcon.afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, skArt.pTexture, akQuad, 2);
}

void RimPoint(float fStep, float afOut[2])
{
    float x;
    float y;
    if (fStep <= 1.0f)
    {
        x = fStep * 0.5f;
        y = 0.5f;
    }
    else if (fStep <= 3.0f)
    {
        x = 0.5f;
        y = (2.0f - fStep) * 0.5f;
    }
    else if (fStep <= 5.0f)
    {
        x = (4.0f - fStep) * 0.5f;
        y = -0.5f;
    }
    else if (fStep <= 7.0f)
    {
        x = -0.5f;
        y = (fStep - 6.0f) * 0.5f;
    }
    else
    {
        x = (fStep - 8.0f) * 0.5f;
        y = 0.5f;
    }
    afOut[0] = 0.5f + x;
    afOut[1] = 0.5f - y;
}

void SectorVertex(const float afBox[4], const Icon& kIcon, const float afAt[2], PrimVertex* pOut)
{
    pOut->afPos[0] = afBox[0] + afAt[0] * afBox[2];
    pOut->afPos[1] = afBox[1] + afAt[1] * afBox[3];
    pOut->afPos[2] = 0.0f;
    pOut->uColor = 0xFFFFFFFFu;
    pOut->afUv[0] = kIcon.afUv[0] + (kIcon.afUv[2] - kIcon.afUv[0]) * afAt[0];
    pOut->afUv[1] = kIcon.afUv[1] + (kIcon.afUv[3] - kIcon.afUv[1]) * afAt[1];
}

void DrawSector(const GalacticMath::Matrix& kScreen, const float afBox[4], float fCompletion)
{
    if (!skBuild.bLoaded || !(fCompletion < 1.0f))
    {
        return;
    }
    const float fFrom = fmaxf(0.0f, fCompletion) * 8.0f;
    float afSteps[8];
    unsigned int uSteps = 0;
    afSteps[uSteps++] = fFrom;
    for (unsigned int c = 1; c < 8; c += 2)
    {
        if ((float)c > fFrom)
        {
            afSteps[uSteps++] = (float)c;
        }
    }
    afSteps[uSteps++] = 8.0f;
    PrimVertex akFan[18];
    unsigned int uTriangles = 0;
    const float afCentre[2] = { 0.5f, 0.5f };
    for (unsigned int i = 0; i + 1 < uSteps; ++i)
    {
        float afA[2];
        float afB[2];
        RimPoint(afSteps[i], afA);
        RimPoint(afSteps[i + 1], afB);
        SectorVertex(afBox, skBuild, afCentre, &akFan[uTriangles * 3]);
        SectorVertex(afBox, skBuild, afA, &akFan[uTriangles * 3 + 1]);
        SectorVertex(afBox, skBuild, afB, &akFan[uTriangles * 3 + 2]);
        ++uTriangles;
    }
    GalacticMaterial::DrawPrims(true, false, GalacticMaterial::PrimLinear, kScreen, skArt.pTexture, akFan, uTriangles);
}

void FreePlates()
{
    for (unsigned int i = 0; i < kMaxVariants; ++i)
    {
        EawFree(saPlates[i].pGui);
        EawFree(saPlates[i].pScreen);
    }
    memset(saPlates, 0, sizeof(saPlates));
    suPlates = 0;
}

int PlateVariant(const char* pcName)
{
    char acUpper[64];
    size_t u = 0;
    for (; pcName[u] && u + 1 < sizeof(acUpper); ++u)
    {
        acUpper[u] = (char)toupper((unsigned char)pcName[u]);
    }
    acUpper[u] = 0;
    const char* const pcAlt = strstr(acUpper, "_HERO_FRAME_ALT");
    if (!pcAlt)
    {
        return -1;
    }
    const char* const pcDigits = pcAlt + 15;
    char* pcEnd = 0;
    const long iVariant = strtol(pcDigits, &pcEnd, 10);
    return pcEnd && *pcEnd == 0 && pcEnd != pcDigits && iVariant >= 0 ? (int)iVariant : -1;
}

bool LoadFrame(FocAlo::Model* pModel, FocUi::MeshLayout** ppLayout, float** ppfBones, char* acModel, size_t uSize)
{
    FocNumbers::Trim(FocUiStyle::Value(kFrameComponent, "Model_Name"), acModel, uSize);
    if (!acModel[0])
    {
        strncpy(acModel, kFrameFallback, uSize - 1);
        acModel[uSize - 1] = 0;
    }
    char acKey[192];
    if (!FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, pModel))
    {
        LOG(LogEaw, Error, "focui herobar: %s model '%s' was not loaded", kFrameComponent, acModel);
        return false;
    }
    const unsigned int uLayouts = pModel->uMeshes ? pModel->uMeshes : 1;
    *ppLayout = (FocUi::MeshLayout*)EawAlloc(sizeof(FocUi::MeshLayout) * uLayouts);
    *ppfBones = (float*)EawAlloc(sizeof(float) * 2 * (pModel->uBones ? pModel->uBones : 1));
    if (*ppLayout)
    {
        memset(*ppLayout, 0, sizeof(FocUi::MeshLayout) * uLayouts);
    }
    if (!*ppLayout || !*ppfBones || !FocUi::Layout(*pModel, *ppLayout, *ppfBones))
    {
        LOG(LogEaw, Error, "focui herobar: the %u meshes of '%s' were not laid out", pModel->uMeshes, acModel);
        return false;
    }
    return true;
}

void FreeFrame(FocAlo::Model* pModel, FocUi::MeshLayout* pLayout, float* pfBones)
{
    for (unsigned int i = 0; pLayout && i < pModel->uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    FocAlo::Free(pModel);
}

void TakePlates(const FocAlo::Model& kModel, FocUi::MeshLayout* pLayout)
{
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[64] = "";
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        const int iVariant = PlateVariant(acName);
        FocUi::MeshLayout& l = pLayout[i];
        if (iVariant < 0 || (unsigned int)iVariant >= kMaxVariants || !l.pArt || !l.uArtTriangles || !l.pTexture)
        {
            continue;
        }
        Plate& p = saPlates[iVariant];
        if (p.pGui)
        {
            continue;
        }
        p.pScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * l.uArtTriangles * 3);
        if (!p.pScreen)
        {
            LOG(LogEaw, Error, "focui herobar: out of memory for the plate %s", acName);
            continue;
        }
        p.pGui = l.pArt;
        l.pArt = 0;
        p.uTriangles = l.uArtTriangles;
        p.pTexture = l.pTexture;
        p.bAdditive = l.bAdditive;
        suPlates = (unsigned int)iVariant + 1 > suPlates ? (unsigned int)iVariant + 1 : suPlates;
    }
}

int FindMesh(const FocAlo::Model& kModel, const char* pcName)
{
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        if (FocAlo::EqualNoCase(kModel.pMeshes[i].kName, pcName))
        {
            return (int)i;
        }
    }
    return -1;
}

bool Authored(const char* pcComponent)
{
    const char* const pc = FocUiStyle::Value(pcComponent, "Type");
    return pc && pc[0];
}

void Place(unsigned int uWidth)
{
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        const Slot& k = saSlots[i];
        const float s = Unit();
        float afCentre[2];
        ToScreen(k.afOrigin[0], k.afOrigin[1], uWidth, afCentre);
        const float afRect[4] = { afCentre[0] - k.afRect[2] * 0.5f * s, afCentre[1] - k.afRect[3] * 0.5f * s,
                                  k.afRect[2] * s, k.afRect[3] * s };
        FocUi::SetScreenRect(k.iWidget, afRect);
    }
}
}

void FocUiHeroBar::Build(FocUi::Handler pfnPress)
{
    Release();
    spfnPress = pfnPress;
    FocAlo::Model kModel;
    memset(&kModel, 0, sizeof(kModel));
    FocUi::MeshLayout* pLayout = 0;
    float* pfBones = 0;
    char acModel[96];
    if (!LoadFrame(&kModel, &pLayout, &pfBones, acModel, sizeof(acModel)))
    {
        FreeFrame(&kModel, pLayout, pfBones);
        return;
    }
    FocUiStyle::LoadArt(&skArt);
    TakePlates(kModel, pLayout);
    for (unsigned int i = 0; i < kMaxSlots; ++i)
    {
        char acName[32];
        _snprintf(acName, sizeof(acName), "hero_slot_good%02u", i);
        acName[sizeof(acName) - 1] = 0;
        const int iMesh = FindMesh(kModel, acName);
        if (iMesh < 0 || !Authored(acName))
        {
            break;
        }
        Slot& k = saSlots[suSlots++];
        memset(&k, 0, sizeof(k));
        k.iWidget = -1;
        memcpy(k.afRect, pLayout[iMesh].afRect, sizeof(k.afRect));
        memcpy(k.afOrigin, pLayout[iMesh].afOrigin, sizeof(k.afOrigin));
        k.fScale = FocUiStyle::Number(acName, "Scale", 0.8f);
        TokenIcon(acName, "Blank_Texture_Name", &k.kRing);
        TokenIcon(acName, "Mouse_Over_Texture_Name", &k.kOver);
    }
    TokenIcon(kIconComponent, "Build_Texture_Name", &skBuild);
    FreeFrame(&kModel, pLayout, pfBones);
    if (!FocUi::Reserve(suSlots + 1))
    {
        LOG(LogEaw, Error, "focui herobar: %u widgets could not be reserved", suSlots + 1);
        FreePlates();
        FocUiStyle::FreeArt(&skArt);
        suSlots = 0;
        return;
    }
    const float afNone[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    siPlate = FocUi::AddWidget(kFrameComponent, FocUi::kPanel, afNone, afNone, false);
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        char acName[32];
        _snprintf(acName, sizeof(acName), "hero_slot_good%02u", i);
        acName[sizeof(acName) - 1] = 0;
        saSlots[i].iWidget = FocUi::AddWidget(acName, FocUi::kButton, afNone, afNone, false);
        FocUi::SetHandler(saSlots[i].iWidget, spfnPress);
    }
    sbBuilt = true;
    Place(RedRenderer::m_d3dpp.BackBufferWidth);
    LOG(LogEaw, Inform,
        "focui herobar: %s (%s) plates %u, slots %u, ring %s %gx%g scale %g, over %s, build %s %s, slot 0 at %g %g",
        kFrameComponent, acModel, suPlates, suSlots, FocUiStyle::Value("hero_slot_good00", "Blank_Texture_Name"),
        suSlots ? saSlots[0].kRing.afSize[0] : 0.0f, suSlots ? saSlots[0].kRing.afSize[1] : 0.0f,
        suSlots ? saSlots[0].fScale : 0.0f, FocUiStyle::Value("hero_slot_good00", "Mouse_Over_Texture_Name"),
        FocUiStyle::Value(kIconComponent, "Build_Texture_Name"), skBuild.bLoaded ? "loaded" : "missing",
        suSlots ? saSlots[0].afOrigin[0] : 0.0f, suSlots ? saSlots[0].afOrigin[1] : 0.0f);
}

void FocUiHeroBar::Release()
{
    FreePlates();
    FocUiStyle::FreeArt(&skArt);
    memset(saSlots, 0, sizeof(saSlots));
    suSlots = 0;
    memset(&skBuild, 0, sizeof(skBuild));
    memset(saPortraits, 0, sizeof(saPortraits));
    for (unsigned int i = 0; i < kMaxEntries; ++i)
    {
        sauPortrait[i] = kNone;
    }
    suEntries = 0;
    siPlate = -1;
    sbBuilt = false;
    sbShown = false;
    suVariant = 0;
    spfnPress = 0;
    suLoggedEntries = suLoggedScheduled = suLoggedVariant = ~0u;
}

void FocUiHeroBar::Update(float)
{
    if (!sbBuilt)
    {
        return;
    }
    Candidate akAll[kMaxEntries + GalacticHeroes::kMaxReturns];
    const unsigned int uAll = Collect(akAll, sizeof(akAll) / sizeof(akAll[0]));
    const unsigned int uShown = suSlots < kMaxShown ? suSlots : kMaxShown;
    suEntries = uAll < uShown ? uAll : uShown;
    char acIcon[96];
    for (unsigned int i = 0; i < suEntries; ++i)
    {
        saEntries[i] = akAll[i].kEntry;
        saEntries[i].uSlot = i;
        if (sauPortrait[i] != saEntries[i].uType)
        {
            sauPortrait[i] = saEntries[i].uType;
            IconName(saEntries[i].uType, acIcon, sizeof(acIcon));
            FocUiStyle::LoadArtIcon(skArt, acIcon, &saPortraits[i]);
        }
    }
    suVariant = suEntries && suPlates ? (suEntries < suPlates ? suEntries : suPlates) - 1 : 0;
    sbShown = suEntries > 0 && !FocUiMap::IsOpen();
    Place(RedRenderer::m_d3dpp.BackBufferWidth);
    FocUi::SetVisible(siPlate, sbShown);
    for (unsigned int i = 0; i < suSlots; ++i)
    {
        FocUi::SetVisible(saSlots[i].iWidget, sbShown && i < suEntries);
        FocUi::SetRecord(saSlots[i].iWidget, i < suEntries ? saEntries[i].uType : kNone, 0.0f, 0,
                         i < suEntries ? saEntries[i].fCompletion : 0.0f, 0);
    }
}

void FocUiHeroBar::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt)
    {
        return;
    }
    unsigned int uScheduled = 0;
    for (unsigned int i = 0; i < suEntries; ++i)
    {
        uScheduled += saEntries[i].bScheduled ? 1 : 0;
    }
    if (suEntries != suLoggedEntries || uScheduled != suLoggedScheduled || suVariant != suLoggedVariant)
    {
        suLoggedEntries = suEntries;
        suLoggedScheduled = uScheduled;
        suLoggedVariant = suVariant;
        LOG(LogEaw, Inform, "focui herobar draw: %u entries, %u scheduled, variant %u%s", suEntries, uScheduled,
            suVariant, sbShown ? "" : " (hidden)");
    }
    if (!sbShown)
    {
        return;
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    Plate& p = saPlates[suVariant];
    if (p.pGui)
    {
        const float fHalf = RedRenderer::pcHalfPixel();
        for (unsigned int v = 0; v < p.uTriangles * 3; ++v)
        {
            p.pScreen[v] = p.pGui[v];
            ToScreen(p.pGui[v].afPos[0], p.pGui[v].afPos[1], uWidth, p.pScreen[v].afPos);
            p.pScreen[v].afPos[0] -= fHalf;
            p.pScreen[v].afPos[1] -= fHalf;
            p.pScreen[v].afPos[2] = 0.0f;
        }
        GalacticMaterial::DrawPrims(p.bAdditive, false, GalacticMaterial::PrimLinear, kScreen, p.pTexture, p.pScreen,
                                    p.uTriangles);
    }
    for (unsigned int i = 0; i < suEntries; ++i)
    {
        const Slot& k = saSlots[i];
        const Entry& e = saEntries[i];
        if (!k.kRing.bLoaded)
        {
            continue;
        }
        float afRing[4];
        float afFace[4];
        RingBox(k, k.kRing, uWidth, afRing);
        FaceBox(afRing, k.kRing, saPortraits[i], afFace);
        DrawIcon(kScreen, k.kRing, afRing, 0xFFFFFFFFu);
        DrawIcon(kScreen, saPortraits[i], afFace, 0xFFFFFFFFu);
        if (e.bScheduled)
        {
            DrawSector(kScreen, afFace, e.fCompletion);
        }
        if (FocUi::At((unsigned int)k.iWidget).bHovered)
        {
            DrawIcon(kScreen, k.kOver, afRing, 0xFFFFFFFFu);
        }
    }
}

void FocUiHeroBar::Hover(int iWidget)
{
    for (unsigned int i = 0; sbShown && i < suEntries; ++i)
    {
        if (saSlots[i].iWidget == iWidget)
        {
            FocUiCard::Offer(FocUiCard::kOverview, (unsigned int)iWidget, saEntries[i].uType);
            return;
        }
    }
}

bool FocUiHeroBar::Shown()
{
    return sbShown;
}

unsigned int FocUiHeroBar::Variant()
{
    return suVariant;
}

unsigned int FocUiHeroBar::Slots()
{
    return suSlots;
}

unsigned int FocUiHeroBar::Entries()
{
    return sbBuilt ? suEntries : 0;
}

const Entry& FocUiHeroBar::EntryAt(unsigned int uEntry)
{
    return saEntries[uEntry < suEntries ? uEntry : 0];
}

int FocUiHeroBar::PressPlanet(int iWidget, bool* pbScheduled, Object* puType)
{
    *pbScheduled = false;
    *puType = kNone;
    for (unsigned int i = 0; i < suEntries; ++i)
    {
        if (saSlots[i].iWidget != iWidget)
        {
            continue;
        }
        *puType = saEntries[i].uType;
        if (saEntries[i].bScheduled)
        {
            *pbScheduled = true;
            return -1;
        }
        for (unsigned int o = 0; o < GalacticSim::Objects(); ++o)
        {
            const GalacticSim::SimObject& kObject = GalacticSim::ObjectAt(o);
            if (kObject.bAlive && kObject.iOwner == GalacticSim::Local() && HeroType(kObject) == saEntries[i].uType)
            {
                return kObject.uPlanet < GalacticSim::Planets() && !InTransit(kObject) ? (int)kObject.uPlanet : -1;
            }
        }
        return -1;
    }
    return -1;
}
