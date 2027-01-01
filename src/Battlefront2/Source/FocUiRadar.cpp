#include <math.h>
#include <stdio.h>
#include <string.h>

#include "FocUi.h"
#include "FocUiMap.h"
#include "FocUiRadar.h"
#include "FocUiStyle.h"
#include "GalacticCamera.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticScene.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAla.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocCampaign.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticConflicts.h"
#include "EawFL/GalacticSim.h"
#include "EawFL/GalacticStory.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using FocUiStyle::Icon;
using FocUiRadar::Blip;
using GalacticMaterial::PrimVertex;

const float kWorldX = 380.0f;
const float kWorldY = 460.0f;
const float kFlashPeriod = 0.5f;
const float kArrivalSeconds = 1.5f;
const float kViewDrop = 10.0f;
const char kViewModel[] = "i_galactic_radar.alo";

struct ViewVertex
{
    float afPos[3];
    float afUv[2];
    int iBone;
};

FocUiStyle::Art skArt;
Icon sakArt[3];
Icon skFlash;
float sfBlipScale = 1.0f;
float safSize[2] = { 175.0f, 175.0f };
float safOrigin[2];
float safMapSize[2] = { 175.0f, 175.0f };
float safMapOrigin[2];
float safMapRect[4];
bool sbMapAnchor;
bool sbOnMap;
int siRadar = -1;
Blip saBlips[FocCampaign::kMaxPlanets];
unsigned int suBlips;
bool sbBuilt;
float safMouse[2] = { -1.0f, -1.0f };
int siHover = -1;
float sfScan;
struct ArrivalFlash
{
    float fTimer;
    int iCount;
    int iColor;
};
ArrivalFlash sakArrival[FocCampaign::kMaxPlanets];
unsigned int suArrivals;
int siFlashPlanet = -1;
float sfFlashTimer;
int siFlashColor;
unsigned int suDrawLogged = ~0u;
unsigned int suViewLogged = ~0u;
bool sbMapLogged;
unsigned int suPositions;
float safLast[2];

FocAlo::Model skViewModel;
FocAla::Anim sakAnims[3];
int* sapiTrackBones[3];
ViewVertex* spViewVertices;
PrimVertex* spViewScreen;
unsigned int suViewTriangles;
RedTexture* spViewTexture;
bool sbViewAdditive;
float safViewSize[2] = { 132.0f, 90.0f };
FocUiRadar::View skView;
GalacticMath::Matrix sakSkin[GalacticScene::kSkinBones];

void TokenIcon(const char* pcTag, Icon* pOut)
{
    char acName[96];
    pOut->bLoaded = false;
    if (FocUiStyle::ValueToken("g_radar_blip", pcTag, 0, acName, sizeof(acName)))
    {
        FocUiStyle::LoadArtIcon(skArt, acName, pOut);
    }
}

int PendingPlanet()
{
    const int iLocal = GalacticSim::Local();
    for (unsigned int i = 0; iLocal >= 0 && i < GalacticConflicts::Count(); ++i)
    {
        const GalacticConflicts::Conflict& k = GalacticConflicts::At(i);
        if (k.bLive && (k.iAttacker == iLocal || k.iDefender == iLocal))
        {
            return (int)k.uPlanet;
        }
    }
    return -1;
}

void AdvanceArrivals(float fSeconds)
{
    const unsigned int uSerial = GalacticStory::ArrivalSerial();
    for (; suArrivals < uSerial; ++suArrivals)
    {
        const GalacticStory::Arrival* const pArrival = GalacticStory::ArrivalAt(suArrivals + 1);
        if (pArrival && pArrival->iPlayer == GalacticSim::Local())
        {
            sakArrival[pArrival->uPlanet].fTimer = kArrivalSeconds;
            sakArrival[pArrival->uPlanet].iCount = 3;
        }
    }
    for (unsigned int p = 0; p < FocCampaign::kMaxPlanets; ++p)
    {
        ArrivalFlash& k = sakArrival[p];
        if (!k.iCount)
        {
            continue;
        }
        k.fTimer -= fSeconds;
        if (k.fTimer <= 0.0f)
        {
            k.fTimer = --k.iCount ? k.fTimer + kFlashPeriod : 0.0f;
        }
        k.iColor = k.fTimer > 0.0f ? (int)(k.fTimer * 255.0f / kFlashPeriod) & 255 : k.iColor;
    }
}

int AdvanceFlash(float fSeconds)
{
    sfFlashTimer -= fSeconds;
    if (sfFlashTimer <= 0.0f)
    {
        sfFlashTimer += kFlashPeriod;
    }
    return sfFlashTimer > 0.0f ? (int)(sfFlashTimer * 255.0f / kFlashPeriod) & 255 : siFlashColor;
}

float HostScale()
{
    return sbOnMap ? FocUi::PanelScale() : FocUi::Scale();
}

void ToScreen(const float afGui[2], unsigned int uWidth, unsigned int uHeight, float afOut[2])
{
    const float s = HostScale();
    if (sbOnMap)
    {
        afOut[0] = (float)uWidth * 0.5f + 0.5f * s + afGui[0] * s;
        afOut[1] = (float)uHeight * 0.5f - 0.5f * s - afGui[1] * s;
        return;
    }
    afOut[0] = afGui[0] * s;
    afOut[1] = (float)uHeight - afGui[1] * s;
}

void DrawCentred(const GalacticMath::Matrix& kScreen, const Icon& kIcon, const float afAt[2], unsigned int uColor)
{
    if (!kIcon.bLoaded)
    {
        return;
    }
    const float s = HostScale() * sfBlipScale;
    const float fW = kIcon.afSize[0] * s;
    const float fH = kIcon.afSize[1] * s;
    PrimVertex akQuad[6];
    GalacticMarkers::ScreenQuad(afAt[0] - fW * 0.5f, afAt[1] - fH * 0.5f, fW, fH, kIcon.afUv, uColor, akQuad);
    GalacticMaterial::DrawPrims(false, false, GalacticMaterial::PrimLinear, kScreen, skArt.pTexture, akQuad, 2);
}

bool Shown()
{
    if (!sbBuilt || siRadar < 0)
    {
        return false;
    }
    return sbOnMap ? sbMapAnchor : FocUi::At((unsigned int)siRadar).bVisible;
}

const float* HostOrigin()
{
    return sbOnMap ? safMapOrigin : safOrigin;
}

const float* HostSize()
{
    return sbOnMap ? safMapSize : safSize;
}

void HostRect(float afOut[4])
{
    if (!sbOnMap)
    {
        const int* const r = FocUi::At((unsigned int)siRadar).aiRect;
        for (int c = 0; c < 4; ++c)
        {
            afOut[c] = (float)r[c];
        }
        return;
    }
    const unsigned int uW = RedRenderer::m_d3dpp.BackBufferWidth;
    const unsigned int uH = RedRenderer::m_d3dpp.BackBufferHeight;
    const float afLow[2] = { safMapRect[0], safMapRect[1] + safMapRect[3] };
    const float afHigh[2] = { safMapRect[0] + safMapRect[2], safMapRect[1] };
    float afA[2];
    float afB[2];
    ToScreen(afLow, uW, uH, afA);
    ToScreen(afHigh, uW, uH, afB);
    afOut[0] = afA[0];
    afOut[1] = afA[1];
    afOut[2] = afB[0] - afA[0];
    afOut[3] = afB[1] - afA[1];
}

float NativeRound(float f)
{
    return f < 0.0f ? -floorf(-f + 0.5f) : floorf(f + 0.5f);
}

float ClampInside(float f, float fOuter, float fInner)
{
    if (f - fInner * 0.5f < -fOuter * 0.5f)
    {
        f = (fInner - fOuter) * 0.5f;
    }
    if (f + fInner * 0.5f > fOuter * 0.5f)
    {
        f = (fOuter - fInner) * 0.5f;
    }
    return f;
}

void LoadAnimation(unsigned int uAnimation, const char* pcKind)
{
    char acKey[260];
    if (!FocAla::Key(kViewModel, pcKind, 0, acKey, sizeof(acKey)) || !FocVfs::Exists(acKey) ||
        !FocAla::Load(acKey, &sakAnims[uAnimation]))
    {
        LOG(LogEaw, Warning, "focui radar: the %s animation of %s did not load", pcKind, kViewModel);
        return;
    }
    sapiTrackBones[uAnimation] =
        (int*)EawAlloc(sizeof(int) * (sakAnims[uAnimation].uTracks ? sakAnims[uAnimation].uTracks : 1));
    if (!sapiTrackBones[uAnimation])
    {
        FocAla::Free(&sakAnims[uAnimation]);
        return;
    }
    const unsigned int uBound = FocAla::Bind(sakAnims[uAnimation], skViewModel, sapiTrackBones[uAnimation]);
    LOG(LogEaw, Inform, "focui radar: %s animation %s frames %u fps %g tracks %u bound %u", kViewModel, pcKind,
        sakAnims[uAnimation].uFrames, sakAnims[uAnimation].fFps, sakAnims[uAnimation].uTracks, uBound);
}

void LoadView()
{
    char acKey[192];
    if (!FocAlo::Resolve(kViewModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &skViewModel))
    {
        LOG(LogEaw, Warning, "focui radar: %s was not loaded, no camera guide is drawn", kViewModel);
        return;
    }
    if (skViewModel.uBones > GalacticScene::kSkinBones)
    {
        LOG(LogEaw, Warning, "focui radar: %s has %u bones, more than %u, no camera guide is drawn", kViewModel,
            skViewModel.uBones, GalacticScene::kSkinBones);
        FocAlo::Free(&skViewModel);
        return;
    }
    const unsigned int uLayouts = skViewModel.uMeshes ? skViewModel.uMeshes : 1;
    FocUi::MeshLayout* const pLayout = (FocUi::MeshLayout*)EawAlloc(sizeof(FocUi::MeshLayout) * uLayouts);
    float* const pfBones = (float*)EawAlloc(sizeof(float) * 2 * (skViewModel.uBones ? skViewModel.uBones : 1));
    if (pLayout)
    {
        memset(pLayout, 0, sizeof(FocUi::MeshLayout) * uLayouts);
    }
    const bool bLaid = pLayout && pfBones && FocUi::Layout(skViewModel, pLayout, pfBones);
    unsigned int uIndices = 0;
    const FocAlo::SubMesh* pSub = 0;
    for (unsigned int i = 0; bLaid && i < skViewModel.uMeshes && !pSub; ++i)
    {
        const FocAlo::Mesh& kMesh = skViewModel.pMeshes[i];
        if (!pLayout[i].bArt || !pLayout[i].pTexture || !kMesh.uSubs || kMesh.uFirstSub >= skViewModel.uSubs)
        {
            continue;
        }
        pSub = &skViewModel.pSubs[kMesh.uFirstSub + kMesh.uSubs - 1];
        spViewTexture = pLayout[i].pTexture;
        sbViewAdditive = pLayout[i].bAdditive;
        uIndices = pSub->uIndices / 3 * 3;
    }
    for (unsigned int i = 0; pLayout && i < skViewModel.uMeshes; ++i)
    {
        EawFree(pLayout[i].pArt);
    }
    EawFree(pLayout);
    EawFree(pfBones);
    const unsigned int uSkinAt = pSub && pSub->uStride == 144 ? FocAlo::kVertexSkinIndex144
                                 : pSub && pSub->uStride == 128 ? FocAlo::kVertexSkinIndex128
                                                               : 0;
    if (!pSub || !uIndices || !uSkinAt)
    {
        LOG(LogEaw, Warning, "focui radar: %s has no skinned art mesh, no camera guide is drawn", kViewModel);
        FocAlo::Free(&skViewModel);
        spViewTexture = 0;
        return;
    }
    spViewVertices = (ViewVertex*)EawAlloc(sizeof(ViewVertex) * uIndices);
    spViewScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * uIndices);
    if (!spViewVertices || !spViewScreen)
    {
        LOG(LogEaw, Error, "focui radar: out of memory for the camera guide");
        FocAlo::Free(&skViewModel);
        spViewTexture = 0;
        return;
    }
    unsigned int uAt = 0;
    for (unsigned int t = 0; t + 2 < pSub->uIndices; t += 3)
    {
        unsigned short ausIndex[3];
        memcpy(ausIndex, pSub->pIndices + t * 2, sizeof(ausIndex));
        if (ausIndex[0] >= pSub->uVertices || ausIndex[1] >= pSub->uVertices || ausIndex[2] >= pSub->uVertices)
        {
            continue;
        }
        for (int c = 0; c < 3; ++c)
        {
            const unsigned char* const pV = pSub->pVertices + ausIndex[c] * pSub->uStride;
            ViewVertex& v = spViewVertices[uAt++];
            memcpy(v.afPos, pV + FocAlo::kVertexPosition, sizeof(v.afPos));
            memcpy(v.afUv, pV + FocAlo::kVertexUv, sizeof(v.afUv));
            unsigned int uLocal = 0;
            memcpy(&uLocal, pV + uSkinAt, sizeof(uLocal));
            unsigned int uBone = 0;
            if (uLocal < pSub->uBoneMap)
            {
                memcpy(&uBone, pSub->pBoneMap + uLocal * 4, sizeof(uBone));
            }
            v.iBone = uLocal < pSub->uBoneMap && uBone < skViewModel.uBones ? (int)uBone : -1;
        }
        ++suViewTriangles;
    }
    LoadAnimation(FocUiRadar::kAnimMove, "MOVE");
    LoadAnimation(FocUiRadar::kAnimAttack, "ATTACK");
    safViewSize[0] = 132.0f;
    safViewSize[1] = 90.0f;
    FocUiStyle::Floats("g_radar_view", "Size", safViewSize, 2);
    skView.bLoaded = true;
    LOG(LogEaw, Inform, "focui radar: camera guide %s, %u triangles, bones %u, view size %g %g, %s", kViewModel,
        suViewTriangles, skViewModel.uBones, safViewSize[0], safViewSize[1], sbViewAdditive ? "additive" : "alpha");
}

void FreeView()
{
    for (unsigned int i = 0; i < 3; ++i)
    {
        if (sakAnims[i].pFile)
        {
            FocAla::Free(&sakAnims[i]);
        }
        EawFree(sapiTrackBones[i]);
        sapiTrackBones[i] = 0;
    }
    memset(sakAnims, 0, sizeof(sakAnims));
    if (skViewModel.pFile)
    {
        FocAlo::Free(&skViewModel);
    }
    memset(&skViewModel, 0, sizeof(skViewModel));
    EawFree(spViewVertices);
    EawFree(spViewScreen);
    spViewVertices = 0;
    spViewScreen = 0;
    suViewTriangles = 0;
    spViewTexture = 0;
    sbViewAdditive = false;
    memset(&skView, 0, sizeof(skView));
}

void UpdateView(float fSeconds)
{
    skView.bVisible = false;
    if (!skView.bLoaded)
    {
        return;
    }
    const FocAla::Anim& a = sakAnims[skView.uAnimation];
    if (skView.uAnimation != FocUiRadar::kAnimNone && a.uFrames && a.fFps > 0.0f)
    {
        const float fEnd = (float)(a.uFrames - 1) / a.fFps;
        skView.fTime = fminf(skView.fTime + (fSeconds > 0.0f ? fSeconds : 0.0f) * skView.fSpeed, fEnd);
    }
    float afWorld[2];
    skView.bAimed = GalacticCamera::ForwardPoint(afWorld);
    if (skView.bAimed)
    {
        const float* const afHost = HostSize();
        float afAt[2] = { afWorld[0] / kWorldX * afHost[0] * 0.5f, afWorld[1] / kWorldY * afHost[1] * 0.5f - kViewDrop };
        afAt[0] = ClampInside(afAt[0], afHost[0], safViewSize[0]);
        afAt[1] = ClampInside(afAt[1], afHost[1], safViewSize[1]);
        const float* const afOrigin = HostOrigin();
        skView.afCentre[0] = NativeRound(afOrigin[0] + afAt[0]) + 0.5f;
        skView.afCentre[1] = NativeRound(afOrigin[1] + afAt[1]) + 0.5f;
    }
    skView.bVisible = skView.bAimed && Shown() && !sbOnMap && !FocUiCorrupt::IsOpen() && !FocUiCovert::MarketOpen() &&
                      GalacticCamera::GetState() == GalacticCamera::StateOverview;
}

void DrawView(const GalacticMath::Matrix& kScreen, unsigned int uWidth, unsigned int uHeight)
{
    if (!skView.bVisible || !spViewTexture)
    {
        return;
    }
    const unsigned int uAnim = skView.uAnimation;
    const FocAla::Anim* const pAnim = uAnim != FocUiRadar::kAnimNone && sakAnims[uAnim].uFrames ? &sakAnims[uAnim] : 0;
    if (!GalacticScene::SkinPose(skViewModel, pAnim, pAnim ? sapiTrackBones[uAnim] : 0, skView.fTime, sakSkin))
    {
        return;
    }
    const float fHalf = RedRenderer::pcHalfPixel();
    for (unsigned int v = 0; v < suViewTriangles * 3; ++v)
    {
        const ViewVertex& kIn = spViewVertices[v];
        float afPosed[3] = { kIn.afPos[0], kIn.afPos[1], kIn.afPos[2] };
        if (kIn.iBone >= 0)
        {
            GalacticMath::Transform(sakSkin[kIn.iBone], kIn.afPos, afPosed);
        }
        const float afGui[2] = { skView.afCentre[0] + afPosed[0], skView.afCentre[1] + afPosed[1] };
        PrimVertex& kOut = spViewScreen[v];
        ToScreen(afGui, uWidth, uHeight, kOut.afPos);
        kOut.afPos[0] -= fHalf;
        kOut.afPos[1] -= fHalf;
        kOut.afPos[2] = 0.0f;
        kOut.uColor = 0xFFFFFFFFu;
        kOut.afUv[0] = kIn.afUv[0];
        kOut.afUv[1] = kIn.afUv[1];
    }
    GalacticMaterial::DrawPrims(sbViewAdditive, false, GalacticMaterial::PrimLinear, kScreen, spViewTexture,
                                spViewScreen, suViewTriangles);
}

void PlaceBlips()
{
    const float* const afOrigin = HostOrigin();
    const float* const afSize = HostSize();
    const FocCampaign::Start& kStart = GalacticSim::Start();
    for (unsigned int i = 0; i < suBlips; ++i)
    {
        const float* const afPos = kStart.akPlanets[saBlips[i].uPlanet].afPos;
        saBlips[i].afLocal[0] = afPos[0] / kWorldX * afSize[0] * 0.5f;
        saBlips[i].afLocal[1] = afPos[1] / kWorldY * afSize[1] * 0.5f;
        saBlips[i].afGui[0] = afOrigin[0] + saBlips[i].afLocal[0];
        saBlips[i].afGui[1] = afOrigin[1] + saBlips[i].afLocal[1];
    }
}

void SwitchHost()
{
    const bool bMap = FocUiMap::IsOpen();
    if (bMap == sbOnMap)
    {
        return;
    }
    sbOnMap = bMap;
    if (sbOnMap)
    {
        sbMapAnchor = FocUiMap::RadarAnchor(safMapRect, safMapOrigin);
        safMapSize[0] = safMapSize[1] = 175.0f;
        FocUiStyle::Floats("radar_galactic_adv_map", "Size", safMapSize, 2);
        if (!sbMapLogged)
        {
            sbMapLogged = true;
            LOG(LogEaw, Inform, "focui radar: on radar_galactic_adv_map (%s) origin %g %g size %g %g scale %g",
                sbMapAnchor ? "anchored" : "absent", safMapOrigin[0], safMapOrigin[1], safMapSize[0], safMapSize[1],
                FocUi::PanelScale() * sfBlipScale);
        }
    }
    PlaceBlips();
    LOG(LogEaw, Inform, "focui radar: host %s", sbOnMap ? "radar_galactic_adv_map" : "radar_galactic");
}

int PickOnMap(float fX, float fY, bool bKnownOnly)
{
    const unsigned int uW = RedRenderer::m_d3dpp.BackBufferWidth;
    const unsigned int uH = RedRenderer::m_d3dpp.BackBufferHeight;
    const Icon& kIcon = sakArt[FocUiRadar::kArtIcon];
    const float s = HostScale() * sfBlipScale;
    for (unsigned int i = 0; i < suBlips; ++i)
    {
        if (bKnownOnly && !saBlips[i].bKnown)
        {
            continue;
        }
        float afAt[2];
        ToScreen(saBlips[i].afGui, uW, uH, afAt);
        if (fabsf(fX - afAt[0]) <= kIcon.afSize[0] * s * 0.5f && fabsf(fY - afAt[1]) <= kIcon.afSize[1] * s * 0.5f)
        {
            return (int)saBlips[i].uPlanet;
        }
    }
    return -1;
}

int Pick(float fX, float fY, bool bKnownOnly)
{
    if (!FocUiRadar::Covers(fX, fY))
    {
        return -1;
    }
    if (sbOnMap)
    {
        return PickOnMap(fX, fY, bKnownOnly);
    }
    for (unsigned int i = 0; i < suBlips; ++i)
    {
        if (saBlips[i].iWidget < 0 || (bKnownOnly && !saBlips[i].bKnown))
        {
            continue;
        }
        const int* const r = FocUi::At((unsigned int)saBlips[i].iWidget).aiRect;
        if (fX >= (float)r[0] && fY >= (float)r[1] && fX < (float)(r[0] + r[2]) && fY < (float)(r[1] + r[3]))
        {
            return (int)saBlips[i].uPlanet;
        }
    }
    return -1;
}
}

void FocUiRadar::Build(FocUi::Handler pfnPress)
{
    Release();
    siRadar = FocUi::Find("radar_galactic");
    if (siRadar < 0)
    {
        LOG(LogEaw, Warning, "focui radar: the command bar has no radar_galactic widget, no radar is drawn");
        return;
    }
    FocUiStyle::LoadArt(&skArt);
    TokenIcon("Icon_Texture_Name", &sakArt[FocUiRadar::kArtIcon]);
    TokenIcon("Selected_Texture_Name", &sakArt[FocUiRadar::kArtSelected]);
    TokenIcon("Mouse_Over_Texture_Name", &sakArt[FocUiRadar::kArtOver]);
    TokenIcon("Flash_Texture_Name", &skFlash);
    sfBlipScale = FocUiStyle::Number("g_radar_blip", "Scale", 1.0f);
    safSize[0] = safSize[1] = 175.0f;
    FocUiStyle::Floats("radar_galactic", "Size", safSize, 2);
    safOrigin[0] = safOrigin[1] = 0.0f;
    FocUi::GuiOrigin(siRadar, safOrigin);
    const FocCampaign::Start& kStart = GalacticSim::Start();
    unsigned int uPlanets = 0;
    for (unsigned int p = 0; p < kStart.uPlanets; ++p)
    {
        uPlanets += kStart.akPlanets[p].bBackground ? 0 : 1;
    }
    if (!FocUi::Reserve(uPlanets))
    {
        LOG(LogEaw, Error, "focui radar: %u blip widgets could not be reserved", uPlanets);
        return;
    }
    FocUi::SetHandler(siRadar, pfnPress);
    const Icon& kIcon = sakArt[FocUiRadar::kArtIcon];
    const float afHalf[2] = { kIcon.afSize[0] * sfBlipScale * 0.5f, kIcon.afSize[1] * sfBlipScale * 0.5f };
    for (unsigned int p = 0; p < kStart.uPlanets; ++p)
    {
        const FocCampaign::Planet& kPlanet = kStart.akPlanets[p];
        if (kPlanet.bBackground)
        {
            continue;
        }
        Blip& b = saBlips[suBlips];
        memset(&b, 0, sizeof(b));
        b.uPlanet = p;
        b.afLocal[0] = kPlanet.afPos[0] / kWorldX * safSize[0] * 0.5f;
        b.afLocal[1] = kPlanet.afPos[1] / kWorldY * safSize[1] * 0.5f;
        b.afGui[0] = safOrigin[0] + b.afLocal[0];
        b.afGui[1] = safOrigin[1] + b.afLocal[1];
        b.iFlash = -1;
        char acName[96];
        _snprintf(acName, sizeof(acName), "radar_blip_%s", FocDatabase::Name(kPlanet.uType));
        acName[sizeof(acName) - 1] = 0;
        const float afRect[4] = { b.afGui[0] - afHalf[0], b.afGui[1] - afHalf[1], afHalf[0] * 2.0f, afHalf[1] * 2.0f };
        b.iWidget = FocUi::AddWidget(acName, FocUi::kIcon, afRect, b.afGui, true);
        FocUi::SetHandler(b.iWidget, pfnPress);
        ++suBlips;
    }
    sbBuilt = true;
    LoadView();
    Update(0.0f);
    LOG(LogEaw, Inform,
        "focui radar: widget %d origin %g %g size %g %g, blips %u, scale %g, art icon %s selected %s over %s flash %s",
        siRadar, safOrigin[0], safOrigin[1], safSize[0], safSize[1], suBlips, sfBlipScale,
        FocUiStyle::Value("g_radar_blip", "Icon_Texture_Name"), FocUiStyle::Value("g_radar_blip", "Selected_Texture_Name"),
        FocUiStyle::Value("g_radar_blip", "Mouse_Over_Texture_Name"),
        FocUiStyle::Value("g_radar_blip", "Flash_Texture_Name"));
}

void FocUiRadar::Release()
{
    FreeView();
    FocUiStyle::FreeArt(&skArt);
    memset(sakArt, 0, sizeof(sakArt));
    memset(&skFlash, 0, sizeof(skFlash));
    sbBuilt = false;
    siRadar = -1;
    suBlips = 0;
    siHover = -1;
    safMouse[0] = safMouse[1] = -1.0f;
    sfScan = 0.0f;
    siFlashPlanet = -1;
    sfFlashTimer = 0.0f;
    siFlashColor = 0;
    memset(sakArrival, 0, sizeof(sakArrival));
    suArrivals = 0;
    suDrawLogged = ~0u;
    suViewLogged = ~0u;
    sbOnMap = false;
    sbMapAnchor = false;
    sbMapLogged = false;
    suPositions = 0;
    safLast[0] = safLast[1] = 0.0f;
    FocUi::SetScrollClock(0.0f);
}

void FocUiRadar::Update(float fSeconds)
{
    if (!sbBuilt)
    {
        return;
    }
    SwitchHost();
    sfScan += fSeconds;
    FocUi::SetScrollClock(sfScan);
    const int iPending = PendingPlanet();
    if (iPending != siFlashPlanet)
    {
        siFlashPlanet = iPending;
        sfFlashTimer = 0.0f;
        siFlashColor = 0;
    }
    if (siFlashPlanet >= 0)
    {
        siFlashColor = AdvanceFlash(fSeconds);
    }
    AdvanceArrivals(fSeconds);
    const FocCampaign::Start& kStart = GalacticSim::Start();
    const int iSelected = GalacticScene::GetSelected();
    for (unsigned int i = 0; i < suBlips; ++i)
    {
        saBlips[i].bKnown = GalacticMarkers::Discovered(saBlips[i].uPlanet);
    }
    siHover = Shown() ? Pick(safMouse[0], safMouse[1], false) : -1;
    for (unsigned int i = 0; i < suBlips; ++i)
    {
        Blip& b = saBlips[i];
        GalacticMarkers::OwnerColor(kStart, b.uPlanet, b.afRgb);
        b.fAlpha = b.bKnown ? 1.0f : 128.0f / 255.0f;
        b.uArt = (int)b.uPlanet == iSelected ? kArtSelected
                 : b.bKnown && (int)b.uPlanet == siHover ? kArtOver
                                                         : kArtIcon;
        if (!sakArt[b.uArt].bLoaded)
        {
            b.uArt = kArtIcon;
        }
        b.iFlash = sakArrival[b.uPlanet].iCount ? sakArrival[b.uPlanet].iColor : -1;
        if ((int)b.uPlanet == siFlashPlanet && sfFlashTimer != 0.0f)
        {
            b.iFlash = siFlashColor;
        }
    }
    UpdateView(fSeconds);
}

void FocUiRadar::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!Shown())
    {
        return;
    }
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    unsigned int uKnown = 0;
    for (unsigned int i = 0; i < suBlips; ++i)
    {
        const Blip& b = saBlips[i];
        float afAt[2];
        ToScreen(b.afGui, uWidth, uHeight, afAt);
        DrawCentred(kScreen, sakArt[b.uArt], afAt, GalacticMaterial::Color(b.afRgb[0], b.afRgb[1], b.afRgb[2], b.fAlpha));
        if (b.iFlash >= 0)
        {
            const float f = (float)b.iFlash / 255.0f;
            DrawCentred(kScreen, skFlash, afAt, GalacticMaterial::Color(f, f, f, 1.0f));
        }
        uKnown += b.bKnown ? 1 : 0;
    }
    DrawView(kScreen, uWidth, uHeight);
    const unsigned int uView = (skView.bVisible ? 1u : 0u) | (skView.uAnimation << 1) | (sbOnMap ? 8u : 0u);
    if (uKnown != suDrawLogged || uView != suViewLogged)
    {
        suDrawLogged = uKnown;
        suViewLogged = uView;
        float afOff[2] = { 0.0f, 0.0f };
        float afRate[2] = { 0.0f, 0.0f };
        ScanOffset(afOff, afRate);
        LOG(LogEaw, Inform,
            "focui radar draw: %u blips, %u discovered, scan %g %g at %g s (rate %g %g), host %s, view guide %s at %g %g "
            "animation %s",
            suBlips, uKnown, afOff[0], afOff[1], sfScan, afRate[0], afRate[1],
            sbOnMap ? "radar_galactic_adv_map" : "radar_galactic", skView.bVisible ? "shown" : "hidden",
            skView.afCentre[0], skView.afCentre[1], AnimationName(skView.uAnimation));
    }
}

void FocUiRadar::Pointer(float fX, float fY)
{
    safMouse[0] = fX;
    safMouse[1] = fY;
}

bool FocUiRadar::Covers(float fX, float fY)
{
    if (!Shown())
    {
        return false;
    }
    float r[4];
    HostRect(r);
    return fX >= r[0] && fY >= r[1] && fX < r[0] + r[2] && fY < r[1] + r[3];
}

int FocUiRadar::PickPlanet(float fX, float fY)
{
    return Pick(fX, fY, false);
}

bool FocUiRadar::Locate(float fX, float fY, int* piPlanet, float afWorld[2])
{
    *piPlanet = -1;
    if (!Covers(fX, fY))
    {
        return false;
    }
    *piPlanet = Pick(fX, fY, true);
    float afOrigin[2];
    ToScreen(HostOrigin(), RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight, afOrigin);
    const float* const afHost = HostSize();
    const float s = HostScale();
    const float fLocalX = (fX - afOrigin[0]) / s;
    const float fLocalY = (afOrigin[1] - fY) / s;
    afWorld[0] = fLocalX / (afHost[0] * 0.5f) * kWorldX;
    afWorld[1] = fLocalY / (afHost[1] * 0.5f) * kWorldY;
    return true;
}

void FocUiRadar::Positioned(const float afWorld[2])
{
    ++suPositions;
    safLast[0] = afWorld[0];
    safLast[1] = afWorld[1];
}

void FocUiRadar::Play(unsigned int uAnimation, float fSpeed)
{
    if (!skView.bLoaded || uAnimation > kAnimAttack || !sakAnims[uAnimation].uFrames)
    {
        return;
    }
    skView.uAnimation = uAnimation;
    skView.fTime = 0.0f;
    skView.fSpeed = fSpeed;
    LOG(LogEaw, Inform, "focui radar: camera guide plays %s at speed %g", AnimationName(uAnimation), fSpeed);
}

bool FocUiRadar::OnMap()
{
    return sbOnMap;
}

unsigned int FocUiRadar::Positions()
{
    return suPositions;
}

const float* FocUiRadar::LastPosition()
{
    return safLast;
}

const FocUiRadar::View& FocUiRadar::GetView()
{
    return skView;
}

const char* FocUiRadar::AnimationName(unsigned int uAnimation)
{
    return uAnimation == kAnimMove ? "move" : uAnimation == kAnimAttack ? "attack" : "none";
}

unsigned int FocUiRadar::Blips()
{
    return sbBuilt ? suBlips : 0;
}

const Blip& FocUiRadar::BlipAt(unsigned int uBlip)
{
    return saBlips[uBlip < suBlips ? uBlip : 0];
}

float FocUiRadar::ScanSeconds()
{
    return sfScan;
}

bool FocUiRadar::ScanOffset(float afOut[2], float afRate[2])
{
    return FocUi::ScrollOffset("RADAR_GALACTIC", afOut, afRate);
}
