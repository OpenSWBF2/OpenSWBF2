#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "FocUi.h"
#include "FocUiMap.h"
#include "FocUiStyle.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocDds.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticSim.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{
using GalacticMaterial::PrimVertex;
using FocUi::Widget;

const unsigned int kMaxDraws = 32;
const char kShellComponent[] = "i_main_commandbar";
const unsigned int kMaskCell = 4;
const unsigned int kMaskAlpha = 24;
const float kPlateMinW = 1080.0f;
const float kPlateMinH = 330.0f;

struct DrawSub
{
    RedTexture* pTexture;
    char acTexture[192];
    char acMesh[48];
    bool bPlate;
    bool bAdditive;
    float afScroll[2];
    unsigned int uFirst;
    unsigned int uTriangles;
    float fDepth;
    float fArea;
};

struct Gui
{
    float afRect[4];
    float afOrigin[2];
    bool bCentred;
    bool bScreen;
    bool bWanted;
    bool bAbove;
};

Widget* saWidgets;
Gui* saGui;
FocUi::Handler* sapfnHandler;
unsigned int suWidgets;
unsigned int suCap;
bool sbLayer;
unsigned int suLayerFirst;
unsigned int suLayerEnd;
unsigned int suDropped;
unsigned int suDroppedDraws;
DrawSub saDraws[kMaxDraws];
unsigned int suDraws;
PrimVertex* spGui;
PrimVertex* spScreen;
unsigned int suVertices;
unsigned int suWidth;
unsigned int suHeight;
float sfScale;
float sfPanelScale;
float sfContentW;
bool sbBuilt;
bool sbLogged;
double* spBones;
unsigned char* spBoneState;
unsigned int* spChain;
unsigned int suBones;
unsigned int suCycles;
unsigned int suHits;
int siLastHit = -1;
int siHovered = -1;
float safHelp[2];
bool sbHelp;
bool sbLastHandled;
unsigned char* spMask;
unsigned int suMaskW;
unsigned int suMaskH;
float sfPlateH;
float sfScrollClock;
Widget EmptyWidget()
{
    Widget k = {};
    k.uType = FocDatabase::kNone;
    k.iFleetSerial = -1;
    k.iOwner = -1;
    return k;
}

const Widget skEmpty = EmptyWidget();

int AltOf(const char* pcName)
{
    const char* pc = strrchr(pcName, '_');
    if (!pc || _strnicmp(pc, "_ALT", 4) != 0 || !isdigit((unsigned char)pc[4]))
    {
        return -1;
    }
    for (const char* p = pc + 4; *p; ++p)
    {
        if (!isdigit((unsigned char)*p))
        {
            return -1;
        }
    }
    return atoi(pc + 4);
}

bool ContainsNoCase(const char* pcText, const char* pcPart)
{
    const size_t uPart = strlen(pcPart);
    if (!uPart)
    {
        return false;
    }
    for (const char* pc = pcText; *pc; ++pc)
    {
        if (_strnicmp(pc, pcPart, uPart) == 0)
        {
            return true;
        }
    }
    return false;
}

const double* BoneMatrix(const FocAlo::Model& kModel, int iBone)
{
    static const double adIdentity[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
    if (iBone < 0 || (unsigned int)iBone >= suBones)
    {
        return adIdentity;
    }
    unsigned int uChain = 0;
    int iAt = iBone;
    while (iAt >= 0 && (unsigned int)iAt < suBones && spBoneState[iAt] == 0)
    {
        spBoneState[iAt] = 1;
        spChain[uChain++] = (unsigned int)iAt;
        iAt = kModel.pBones[iAt].iParent;
    }
    const double* pParent = adIdentity;
    if (iAt >= 0 && (unsigned int)iAt < suBones)
    {
        if (spBoneState[iAt] == 2)
        {
            pParent = spBones + iAt * 12;
        }
        else
        {
            ++suCycles;
        }
    }
    while (uChain)
    {
        const unsigned int uBone = spChain[--uChain];
        double* const pOut = spBones + uBone * 12;
        const float* const pLocal = kModel.pBones[uBone].afMatrix;
        for (int iRow = 0; iRow < 3; ++iRow)
        {
            const int r = iRow * 4;
            for (int iCol = 0; iCol < 4; ++iCol)
            {
                pOut[r + iCol] = pParent[r] * pLocal[iCol] + pParent[r + 1] * pLocal[4 + iCol] +
                                 pParent[r + 2] * pLocal[8 + iCol] + (iCol == 3 ? pParent[r + 3] : 0.0);
            }
        }
        spBoneState[uBone] = 2;
        pParent = pOut;
    }
    return spBones + iBone * 12;
}

bool AllocBones(unsigned int uBones)
{
    suBones = uBones;
    const unsigned int uCount = uBones ? uBones : 1;
    spBones = (double*)EawAlloc(sizeof(double) * 12 * uCount);
    spBoneState = (unsigned char*)EawAlloc(uCount);
    spChain = (unsigned int*)EawAlloc(sizeof(unsigned int) * uCount);
    if (spBoneState)
    {
        memset(spBoneState, 0, uCount);
    }
    return spBones && spBoneState && spChain;
}

void FreeBones()
{
    EawFree(spBones);
    EawFree(spBoneState);
    EawFree(spChain);
    spBones = 0;
    spBoneState = 0;
    spChain = 0;
}

void Point(const double* m, const unsigned char* pVertex, float afOut[3])
{
    float af[3];
    memcpy(af, pVertex + FocAlo::kVertexPosition, sizeof(af));
    afOut[0] = (float)(m[3] + m[0] * af[0] + m[1] * af[1] + m[2] * af[2]);
    afOut[1] = (float)(m[7] + m[4] * af[0] + m[5] * af[1] + m[6] * af[2]);
    afOut[2] = (float)(m[11] + m[8] * af[0] + m[9] * af[1] + m[10] * af[2]);
}

bool SubUsable(const FocAlo::SubMesh& kSub)
{
    return kSub.pVertices && kSub.uVertices && kSub.uStride >= FocAlo::kVertexUv + 8 && kSub.pIndices &&
           kSub.uIndices >= 3;
}

const FocAlo::Param* SubParam(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, const char* pcName)
{
    for (unsigned int i = 0; i < kSub.uParams; ++i)
    {
        const unsigned int u = kSub.uFirstParam + i;
        if (u < kModel.uParams && FocAlo::EqualNoCase(kModel.pParams[u].kName, pcName))
        {
            return &kModel.pParams[u];
        }
    }
    return 0;
}

bool SubTextureName(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, char* acName, size_t uSize)
{
    acName[0] = 0;
    const FocAlo::Param* const p = SubParam(kModel, kSub, "BaseTexture");
    char acFile[128];
    if (!p || p->uType != FocAlo::ParamTexture || !FocAlo::Copy(p->kTexture, acFile, sizeof(acFile)) || !acFile[0])
    {
        return false;
    }
    const char* pcBase = acFile;
    for (const char* pc = acFile; *pc; ++pc)
    {
        if (*pc == '\\' || *pc == '/')
        {
            pcBase = pc + 1;
        }
    }
    const int iLen = _snprintf(acName, uSize, "Data\\Art\\Textures\\%s", pcBase);
    if (iLen < 0 || (size_t)iLen >= uSize)
    {
        acName[0] = 0;
        return false;
    }
    return true;
}

RedTexture* SubTexture(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub)
{
    char acName[192];
    return SubTextureName(kModel, kSub, acName, sizeof(acName)) ? GalacticMaterial::LoadTexture(acName) : 0;
}

const FocAlo::SubMesh* LastSub(const FocAlo::Model& kModel, const FocAlo::Mesh& kMesh)
{
    const FocAlo::SubMesh* pLast = 0;
    for (unsigned int s = 0; s < kMesh.uSubs; ++s)
    {
        const unsigned int u = kMesh.uFirstSub + s;
        if (u < kModel.uSubs && kModel.pSubs[u].pVertices && kModel.pSubs[u].uVertices &&
            kModel.pSubs[u].uStride >= FocAlo::kVertexPosition + 12)
        {
            pLast = &kModel.pSubs[u];
        }
    }
    return pLast;
}

bool IsArt(const FocAlo::Model& kModel, const FocAlo::Mesh& kMesh)
{
    const FocAlo::SubMesh* const pLast = LastSub(kModel, kMesh);
    return !kMesh.bHidden && pLast && SubUsable(*pLast) && SubParam(kModel, *pLast, "BaseTexture");
}

bool IsTrue(const char* pcValue)
{
    char ac[16];
    FocNumbers::Trim(pcValue, ac, sizeof(ac));
    return _stricmp(ac, "true") == 0 || _stricmp(ac, "yes") == 0 || strcmp(ac, "1") == 0;
}

bool StartsWith(const char* pcName, const char* pcPrefix)
{
    return _strnicmp(pcName, pcPrefix, strlen(pcPrefix)) == 0;
}

unsigned int KindOf(const char* pcName, FocDatabase::Node uComponent)
{
    if (StartsWith(pcName, "b_Create_"))
    {
        return FocUi::kSlot;
    }
    if (StartsWith(pcName, "queue"))
    {
        return FocUi::kQueue;
    }
    if (_stricmp(pcName, "b_space_tab") == 0 || _stricmp(pcName, "b_planet_tab") == 0)
    {
        return FocUi::kTab;
    }
    if (uComponent == FocDatabase::kNone)
    {
        return FocUi::kPanel;
    }
    char acType[32];
    FocNumbers::Trim(FocUiStyle::Value(pcName, "Type"), acType, sizeof(acType));
    if (IsTrue(FocUiStyle::Value(pcName, "Toggle")))
    {
        return FocUi::kToggle;
    }
    if (_stricmp(acType, "Icon") == 0)
    {
        return FocUi::kIcon;
    }
    if (_stricmp(acType, "TextButton") == 0 && StartsWith(pcName, "Text_"))
    {
        return FocUi::kText;
    }
    return FocUi::kButton;
}

bool UnderLayer(unsigned int u)
{
    return sbLayer && (u < suLayerFirst || u >= suLayerEnd) && !saGui[u].bAbove;
}

int AddWidget(const char* pcName, unsigned int uKind, const float afRect[4], const float afOrigin[2], bool bVisible,
              bool bCentred)
{
    if (suWidgets >= suCap)
    {
        ++suDropped;
        LOG(LogEaw, Error, "focui: widget %s was not reserved (%u of %u in use)", pcName, suWidgets, suCap);
        return -1;
    }
    const unsigned int u = suWidgets++;
    Widget& k = saWidgets[u];
    k = skEmpty;
    strncpy(k.acName, pcName, sizeof(k.acName) - 1);
    k.uKind = uKind;
    k.bEnabled = true;
    memcpy(saGui[u].afRect, afRect, sizeof(saGui[u].afRect));
    memcpy(saGui[u].afOrigin, afOrigin, sizeof(saGui[u].afOrigin));
    saGui[u].bCentred = bCentred;
    saGui[u].bScreen = false;
    saGui[u].bWanted = bVisible;
    saGui[u].bAbove = false;
    k.bVisible = bVisible && !UnderLayer(u);
    sapfnHandler[u] = 0;
    return (int)u;
}

void PlaceWidget(unsigned int i)
{
    const Gui& g = saGui[i];
    Widget& k = saWidgets[i];
    if (g.bScreen)
    {
        return;
    }
    const float s = g.bCentred ? sfPanelScale : sfScale;
    const float fAtX = g.bCentred ? (float)suWidth * 0.5f + 0.5f * s : 0.0f;
    const float fAtY = g.bCentred ? (float)suHeight * 0.5f - 0.5f * s : (float)suHeight;
    const float fX0 = fAtX + g.afRect[0] * s;
    const float fY0 = fAtY - (g.afRect[1] + g.afRect[3]) * s;
    k.aiRect[0] = (int)floorf(fX0 + 0.5f);
    k.aiRect[1] = (int)floorf(fY0 + 0.5f);
    k.aiRect[2] = (int)floorf(fX0 + g.afRect[2] * s + 0.5f) - k.aiRect[0];
    k.aiRect[3] = (int)floorf(fY0 + g.afRect[3] * s + 0.5f) - k.aiRect[1];
    k.afOrigin[0] = fAtX + g.afOrigin[0] * s;
    k.afOrigin[1] = fAtY - g.afOrigin[1] * s;
}

void PlaceWidgets(unsigned int uWidth, unsigned int uHeight)
{
    suWidth = uWidth;
    suHeight = uHeight;
    sfScale = fminf((float)uHeight / 768.0f, (float)uWidth / fmaxf(1024.0f, sfContentW));
    sfPanelScale = fminf((float)uHeight / 768.0f, (float)uWidth / 1024.0f);
    const float fH = (float)uHeight;
    for (unsigned int i = 0; i < suWidgets; ++i)
    {
        PlaceWidget(i);
    }
    const float fHalf = RedRenderer::pcHalfPixel();
    for (unsigned int i = 0; i < suVertices; ++i)
    {
        spScreen[i] = spGui[i];
        spScreen[i].afPos[0] = spGui[i].afPos[0] * sfScale - fHalf;
        spScreen[i].afPos[1] = fH - spGui[i].afPos[1] * sfScale - fHalf;
        spScreen[i].afPos[2] = 0.0f;
    }
}

void PlaceIfResized(unsigned int uWidth, unsigned int uHeight)
{
    if (uWidth != suWidth || uHeight != suHeight)
    {
        PlaceWidgets(uWidth, uHeight);
        LOG(LogEaw, Inform, "focui: placed again for %ux%u at scale %.4f", uWidth, uHeight, sfScale);
    }
}

void SortDraws()
{
    for (unsigned int i = 1; i < suDraws; ++i)
    {
        const DrawSub k = saDraws[i];
        unsigned int j = i;
        while (j > 0 && (saDraws[j - 1].fDepth > k.fDepth ||
                         (saDraws[j - 1].fDepth == k.fDepth && saDraws[j - 1].fArea < k.fArea)))
        {
            saDraws[j] = saDraws[j - 1];
            --j;
        }
        saDraws[j] = k;
    }
}

unsigned int MeshBounds(const FocAlo::Model& kModel, const FocAlo::Mesh& kMesh, const double* m, float afRect[4],
                        float* pfDepth)
{
    float afMin[2] = { 1e30f, 1e30f };
    float afMax[3] = { -1e30f, -1e30f, -1e30f };
    const FocAlo::SubMesh* const pSub = LastSub(kModel, kMesh);
    for (unsigned int v = 0; pSub && v < pSub->uVertices; ++v)
    {
        float af[3];
        Point(m, pSub->pVertices + v * pSub->uStride, af);
        afMin[0] = fminf(afMin[0], af[0]);
        afMin[1] = fminf(afMin[1], af[1]);
        afMax[0] = fmaxf(afMax[0], af[0]);
        afMax[1] = fmaxf(afMax[1], af[1]);
        afMax[2] = fmaxf(afMax[2], af[2]);
    }
    if (afMin[0] > afMax[0])
    {
        afMin[0] = afMax[0] = (float)m[3];
        afMin[1] = afMax[1] = (float)m[7];
        afMax[2] = (float)m[11];
    }
    afRect[0] = afMin[0];
    afRect[1] = afMin[1];
    afRect[2] = afMax[0] - afMin[0];
    afRect[3] = afMax[1] - afMin[1];
    *pfDepth = afMax[2];
    return pSub ? pSub->uVertices : 0;
}

unsigned int AddArt(const FocAlo::Model& kModel, const FocAlo::Mesh& kMesh, const char* pcMesh, const double* m,
                    float fDepth, float fArea, bool bPlate, unsigned int uAt)
{
    const FocAlo::SubMesh* const pLast = LastSub(kModel, kMesh);
    if (pLast && SubUsable(*pLast) && suDraws >= kMaxDraws)
    {
        ++suDroppedDraws;
    }
    else if (pLast && SubUsable(*pLast))
    {
        const FocAlo::SubMesh& kSub = *pLast;
        DrawSub& d = saDraws[suDraws];
        d.pTexture = SubTexture(kModel, kSub);
        SubTextureName(kModel, kSub, d.acTexture, sizeof(d.acTexture));
        strncpy(d.acMesh, pcMesh, sizeof(d.acMesh) - 1);
        d.acMesh[sizeof(d.acMesh) - 1] = 0;
        d.afScroll[0] = d.afScroll[1] = 0.0f;
        const FocAlo::Param* const pScroll = SubParam(kModel, kSub, "UVScrollRate");
        if (pScroll && pScroll->uType == FocAlo::ParamFloat4)
        {
            d.afScroll[0] = pScroll->afValue[0];
            d.afScroll[1] = pScroll->afValue[1];
        }
        d.bPlate = bPlate;
        d.bAdditive = GalacticMaterial::Additive(GalacticMaterial::Classify(kSub.kShader));
        d.uFirst = uAt;
        d.uTriangles = 0;
        d.fDepth = fDepth;
        d.fArea = fArea;
        for (unsigned int t = 0; t + 2 < kSub.uIndices && uAt + 3 <= suVertices; t += 3)
        {
            unsigned short ausIndex[3];
            memcpy(ausIndex, kSub.pIndices + t * 2, sizeof(ausIndex));
            if (ausIndex[0] >= kSub.uVertices || ausIndex[1] >= kSub.uVertices || ausIndex[2] >= kSub.uVertices)
            {
                continue;
            }
            for (int c = 0; c < 3; ++c)
            {
                const unsigned char* const pV = kSub.pVertices + ausIndex[c] * kSub.uStride;
                PrimVertex& v = spGui[uAt++];
                Point(m, pV, v.afPos);
                memcpy(v.afUv, pV + FocAlo::kVertexUv, sizeof(v.afUv));
                v.uColor = 0xFFFFFFFFu;
            }
            ++d.uTriangles;
        }
        if (d.uTriangles && d.pTexture)
        {
            ++suDraws;
        }
    }
    return uAt;
}

void ArtOf(const FocAlo::Model& kModel, const FocAlo::Mesh& kMesh, const double* m, FocUi::MeshLayout* pOut)
{
    const FocAlo::SubMesh* const pLast = LastSub(kModel, kMesh);
    if (kMesh.uSubs && kMesh.uFirstSub < kModel.uSubs)
    {
        const FocAlo::Param* const p = SubParam(kModel, kModel.pSubs[kMesh.uFirstSub], "Color");
        if (p && p->uType == FocAlo::ParamFloat4)
        {
            memcpy(pOut->afTint, p->afValue, sizeof(pOut->afTint));
        }
    }
    if (!pLast || !SubUsable(*pLast))
    {
        return;
    }
    const GalacticMaterial::Effect eEffect = GalacticMaterial::Classify(pLast->kShader);
    pOut->bAdditive = GalacticMaterial::Additive(eEffect);
    pOut->bOpaque = GalacticMaterial::Opaque(eEffect);
    const FocAlo::Param* const pScroll = SubParam(kModel, *pLast, "UVScrollRate");
    if (pScroll && pScroll->uType == FocAlo::ParamFloat4)
    {
        pOut->afScroll[0] = pScroll->afValue[0];
        pOut->afScroll[1] = pScroll->afValue[1];
    }
    pOut->pTexture = SubTexture(kModel, *pLast);
    pOut->pArt = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * (pLast->uIndices / 3 * 3 + 3));
    if (!pOut->pArt)
    {
        return;
    }
    unsigned int uAt = 0;
    for (unsigned int t = 0; t + 2 < pLast->uIndices; t += 3)
    {
        unsigned short ausIndex[3];
        memcpy(ausIndex, pLast->pIndices + t * 2, sizeof(ausIndex));
        if (ausIndex[0] >= pLast->uVertices || ausIndex[1] >= pLast->uVertices || ausIndex[2] >= pLast->uVertices)
        {
            continue;
        }
        for (int c = 0; c < 3; ++c)
        {
            const unsigned char* const pV = pLast->pVertices + ausIndex[c] * pLast->uStride;
            PrimVertex& v = pOut->pArt[uAt++];
            Point(m, pV, v.afPos);
            memcpy(v.afUv, pV + FocAlo::kVertexUv, sizeof(v.afUv));
            v.uColor = 0xFFFFFFFFu;
        }
        ++pOut->uArtTriangles;
    }
}

float SampleAlpha(const FocDds::Image& kImage, float fU, float fV)
{
    const float fX = fminf(fmaxf(fU, 0.0f), 1.0f) * (float)kImage.uWidth - 0.5f;
    const float fY = fminf(fmaxf(fV, 0.0f), 1.0f) * (float)kImage.uHeight - 0.5f;
    const float fX0 = floorf(fX);
    const float fY0 = floorf(fY);
    const float fTx = fX - fX0;
    const float fTy = fY - fY0;
    const int iW = (int)kImage.uWidth - 1;
    const int iH = (int)kImage.uHeight - 1;
    const int x0 = fX0 < 0.0f ? 0 : (int)fX0 > iW ? iW : (int)fX0;
    const int y0 = fY0 < 0.0f ? 0 : (int)fY0 > iH ? iH : (int)fY0;
    const int x1 = x0 + 1 > iW ? iW : x0 + 1;
    const int y1 = y0 + 1 > iH ? iH : y0 + 1;
    const float a00 = (float)FocDds::Alpha(kImage, (unsigned int)x0, (unsigned int)y0);
    const float a10 = (float)FocDds::Alpha(kImage, (unsigned int)x1, (unsigned int)y0);
    const float a01 = (float)FocDds::Alpha(kImage, (unsigned int)x0, (unsigned int)y1);
    const float a11 = (float)FocDds::Alpha(kImage, (unsigned int)x1, (unsigned int)y1);
    const float fTop = a00 + (a10 - a00) * fTx;
    const float fBottom = a01 + (a11 - a01) * fTx;
    return (fTop + (fBottom - fTop) * fTy) / 255.0f;
}

bool Barycentric(float fX, float fY, const PrimVertex* p, float afOut[3])
{
    const float* a = p[0].afPos;
    const float* b = p[1].afPos;
    const float* c = p[2].afPos;
    const float fDet = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1]);
    if (fDet == 0.0f)
    {
        return false;
    }
    afOut[0] = ((b[1] - c[1]) * (fX - c[0]) + (c[0] - b[0]) * (fY - c[1])) / fDet;
    afOut[1] = ((c[1] - a[1]) * (fX - c[0]) + (a[0] - c[0]) * (fY - c[1])) / fDet;
    afOut[2] = 1.0f - afOut[0] - afOut[1];
    return afOut[0] >= 0.0f && afOut[1] >= 0.0f && afOut[2] >= 0.0f;
}

void BuildMask(float fPlateW, float fPlateH)
{
    EawFree(spMask);
    spMask = 0;
    sfPlateH = fPlateH;
    suMaskW = (unsigned int)ceilf(fPlateW / (float)kMaskCell);
    suMaskH = (unsigned int)ceilf(fPlateH / (float)kMaskCell);
    float* const pfAlpha = (float*)EawAlloc(sizeof(float) * suMaskW * suMaskH);
    spMask = (unsigned char*)EawAlloc(suMaskW * suMaskH);
    if (!pfAlpha || !spMask)
    {
        LOG(LogEaw, Error, "focui: out of memory for the %ux%u faceplate mask", suMaskW, suMaskH);
        EawFree(pfAlpha);
        EawFree(spMask);
        spMask = 0;
        suMaskW = suMaskH = 0;
        return;
    }
    memset(pfAlpha, 0, sizeof(float) * suMaskW * suMaskH);
    unsigned int uPainted = 0;
    for (unsigned int i = 0; i < suDraws; ++i)
    {
        const DrawSub& d = saDraws[i];
        FocDds::Image* const pImage = d.bPlate && d.acTexture[0] ? new FocDds::Image : 0;
        if (!pImage || !FocDds::Load(d.acTexture, pImage, 0, 0) || !pImage->uWidth || !pImage->uHeight)
        {
            delete pImage;
            continue;
        }
        ++uPainted;
        for (unsigned int y = 0; y < suMaskH; ++y)
        {
            const float fY = fPlateH - ((float)y + 0.5f) * (float)kMaskCell;
            for (unsigned int x = 0; x < suMaskW; ++x)
            {
                const float fX = ((float)x + 0.5f) * (float)kMaskCell;
                for (unsigned int t = 0; t < d.uTriangles; ++t)
                {
                    const PrimVertex* const p = spGui + d.uFirst + t * 3;
                    float afW[3];
                    if (!Barycentric(fX, fY, p, afW))
                    {
                        continue;
                    }
                    const float fU = afW[0] * p[0].afUv[0] + afW[1] * p[1].afUv[0] + afW[2] * p[2].afUv[0];
                    const float fV = afW[0] * p[0].afUv[1] + afW[1] * p[1].afUv[1] + afW[2] * p[2].afUv[1];
                    const float fSource = SampleAlpha(*pImage, fU, fV);
                    float& fAlpha = pfAlpha[y * suMaskW + x];
                    fAlpha = d.bAdditive ? fminf(1.0f, fAlpha + fSource) : fSource + fAlpha * (1.0f - fSource);
                    break;
                }
            }
        }
        FocDds::Free(pImage);
        delete pImage;
    }
    unsigned int uSolid = 0;
    for (unsigned int i = 0; i < suMaskW * suMaskH; ++i)
    {
        spMask[i] = pfAlpha[i] * 255.0f > (float)kMaskAlpha ? 1 : 0;
        uSolid += spMask[i];
    }
    EawFree(pfAlpha);
    LOG(LogEaw, Inform, "focui: faceplate mask %ux%u cells of %u for a %gx%g plate, %u textures painted, %u solid",
        suMaskW, suMaskH, kMaskCell, fPlateW, fPlateH, uPainted, uSolid);
}

bool SolidAt(int iX, int iY)
{
    if (!spMask || sfScale <= 0.0f)
    {
        return false;
    }
    const float fX = (float)iX / sfScale;
    const float fY = sfPlateH - ((float)suHeight - (float)iY) / sfScale;
    if (fX < 0.0f || fY < 0.0f)
    {
        return false;
    }
    const unsigned int uX = (unsigned int)(fX / (float)kMaskCell);
    const unsigned int uY = (unsigned int)(fY / (float)kMaskCell);
    return uX < suMaskW && uY < suMaskH && spMask[uY * suMaskW + uX] != 0;
}

int PickWidget(int iX, int iY, unsigned int uFirst, unsigned int uEnd)
{
    for (unsigned int i = uEnd; i-- > uFirst;)
    {
        const Widget& k = saWidgets[i];
        const bool bPassive = k.uKind == FocUi::kPanel || k.uKind == FocUi::kText || k.uKind == FocUi::kIcon ||
                              k.uKind == FocUi::kPip;
        if (k.bVisible && !(bPassive && !sapfnHandler[i]) && iX >= k.aiRect[0] && iY >= k.aiRect[1] &&
            iX < k.aiRect[0] + k.aiRect[2] && iY < k.aiRect[1] + k.aiRect[3])
        {
            return (int)i;
        }
    }
    return -1;
}

void ScrollOf(const DrawSub& d, float afOut[2])
{
    const float afShift[2] = { d.afScroll[0] * sfScrollClock, d.afScroll[1] * sfScrollClock };
    afOut[0] = afShift[0] - floorf(afShift[0]);
    afOut[1] = afShift[1] - floorf(afShift[1]);
}

bool HitWidgets(int iX, int iY, int iButton, unsigned int uFirst, unsigned int uEnd)
{
    const int iHit = PickWidget(iX, iY, uFirst, uEnd);
    if (iHit < 0)
    {
        return false;
    }
    const Widget& k = saWidgets[iHit];
    LOG(LogEaw, Inform, "focui: button %d on %s (%s)", iButton, k.acName, FocUi::KindName(k.uKind));
    siLastHit = iHit;
    sbLastHandled = sapfnHandler[iHit] && k.bEnabled;
    if (sbLastHandled)
    {
        sapfnHandler[iHit](iHit, iButton);
    }
    return true;
}

unsigned int CountArtVertices(const FocAlo::Model& kModel)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        const FocAlo::SubMesh* const pLast = LastSub(kModel, kModel.pMeshes[i]);
        if (!kModel.pMeshes[i].bHidden && pLast && SubUsable(*pLast))
        {
            uCount += pLast->uIndices / 3 * 3;
        }
    }
    return uCount;
}

}

bool FocUi::Build(unsigned int uWidth, unsigned int uHeight, int iLocalPlayer)
{
    Release();
    char acModel[96];
    FocNumbers::Trim(FocUiStyle::Value(kShellComponent, "Model_Name"), acModel, sizeof(acModel));
    char acKey[192];
    FocAlo::Model kModel;
    memset(&kModel, 0, sizeof(kModel));
    if (!acModel[0] || !FocAlo::Resolve(acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kModel))
    {
        LOG(LogEaw, Error, "focui: %s model '%s' was not loaded", kShellComponent, acModel);
        return false;
    }
    const char* pcFaction = "";
    if (iLocalPlayer >= 0 && (unsigned int)iLocalPlayer < GalacticSim::Players())
    {
        const char* const pc = FocDatabase::Name(GalacticSim::Player((unsigned int)iLocalPlayer).uFaction);
        pcFaction = pc ? pc : "";
    }
    suVertices = CountArtVertices(kModel);
    const bool bBones = AllocBones(kModel.uBones);
    spGui = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * (suVertices ? suVertices : 1));
    spScreen = (PrimVertex*)EawAlloc(sizeof(PrimVertex) * (suVertices ? suVertices : 1));
    if (!bBones || !spGui || !spScreen)
    {
        LOG(LogEaw, Error, "focui: out of memory for %u bones and %u vertices", suBones, suVertices);
        FocAlo::Free(&kModel);
        Release();
        return false;
    }
    char acShown[48] = "";
    int iShown = 0;
    for (unsigned int i = 0; i < kModel.uMeshes && !acShown[0]; ++i)
    {
        char acName[48];
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        if (AltOf(acName) >= 0 && IsArt(kModel, kModel.pMeshes[i]) && ContainsNoCase(acName, pcFaction))
        {
            iShown = AltOf(acName);
            strcpy(acShown, acName);
        }
    }
    unsigned int uReserve = 1;
    bool bFightBar = false;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        char acName[48];
        FocAlo::Copy(kModel.pMeshes[i].kName, acName, sizeof(acName));
        const int iAlt = AltOf(acName);
        if ((iAlt >= 0 && iAlt != iShown) ||
            (IsArt(kModel, kModel.pMeshes[i]) && GalacticMarkers::Component(acName) == FocDatabase::kNone))
        {
            continue;
        }
        ++uReserve;
        bFightBar = bFightBar || _stricmp(acName, "fight_bar_g") == 0;
    }
    if (!Reserve(uReserve + (bFightBar ? 1 : 0)))
    {
        FocAlo::Free(&kModel);
        Release();
        return false;
    }
    float afLike[2] = { 24.0f, 24.0f };
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        if (FocAlo::EqualNoCase(kModel.pMeshes[i].kName, "B_STORY_ARC_T"))
        {
            float afRect[4];
            float fDepth;
            MeshBounds(kModel, kModel.pMeshes[i], BoneMatrix(kModel, kModel.pMeshes[i].iBone), afRect, &fDepth);
            afLike[0] = afRect[2];
            afLike[1] = afRect[3];
        }
    }
    const float afNone[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const int iShellWidget = AddWidget(kShellComponent, kShell, afNone, afNone, true);
    float afShellMin[2] = { 1e30f, 1e30f };
    float afShellMax[2] = { -1e30f, -1e30f };
    unsigned int uAt = 0;
    int iFightBar = -1;
    sfContentW = 0.0f;
    float afPlate[2] = { kPlateMinW, kPlateMinH };
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        const FocAlo::Mesh& kMesh = kModel.pMeshes[i];
        char acName[48];
        FocAlo::Copy(kMesh.kName, acName, sizeof(acName));
        const int iAlt = AltOf(acName);
        if (iAlt >= 0 && iAlt != iShown)
        {
            continue;
        }
        const double* const m = BoneMatrix(kModel, kMesh.iBone);
        float afRect[4];
        float fDepth;
        const unsigned int uMeshVertices = MeshBounds(kModel, kMesh, m, afRect, &fDepth);
        const bool bArt = IsArt(kModel, kMesh);
        const bool bPlate = bArt && _stricmp(acName, "RADAR_GALACTIC") != 0;
        if (bPlate)
        {
            sfContentW = fmaxf(sfContentW, afRect[0] + afRect[2]);
            afPlate[0] = fmaxf(afPlate[0], ceilf(afRect[0] + afRect[2]));
            afPlate[1] = fmaxf(afPlate[1], ceilf(afRect[1] + afRect[3]));
        }
        if (bArt)
        {
            const unsigned int uFirstDraw = suDraws;
            uAt = AddArt(kModel, kMesh, acName, m, fDepth, afRect[2] * afRect[3], bPlate, uAt);
            if (suDraws > uFirstDraw)
            {
                afShellMin[0] = fminf(afShellMin[0], afRect[0]);
                afShellMin[1] = fminf(afShellMin[1], afRect[1]);
                afShellMax[0] = fmaxf(afShellMax[0], afRect[0] + afRect[2]);
                afShellMax[1] = fmaxf(afShellMax[1], afRect[1] + afRect[3]);
            }
        }
        const FocDatabase::Node uComponent = GalacticMarkers::Component(acName);
        if (bArt && uComponent == FocDatabase::kNone)
        {
            continue;
        }
        const bool bRootButton =
            kMesh.bHidden && !(kMesh.iBone >= 0 && (unsigned int)kMesh.iBone < kModel.uBones &&
                               kModel.pBones[kMesh.iBone].iParent >= 0);
        const float afOrigin[2] = { bRootButton ? afRect[0] + afRect[2] * 0.5f : (float)m[3],
                                    bRootButton ? afRect[1] + afRect[3] * 0.5f : (float)m[7] };
        if (uMeshVertices != 4)
        {
            afRect[0] = afOrigin[0] - afLike[0] * 0.5f;
            afRect[1] = afOrigin[1] - afLike[1] * 0.5f;
            afRect[2] = afLike[0];
            afRect[3] = afLike[1];
        }
        const unsigned int uKind = KindOf(acName, uComponent);
        const bool bTray = uKind == kSlot || uKind == kQueue || uKind == kTab;
        const int iWidget = AddWidget(acName, uKind, afRect, afOrigin, !bTray);
        if (iWidget >= 0 && _stricmp(acName, "fight_bar_g") == 0)
        {
            iFightBar = iWidget;
        }
    }
    if (iFightBar >= 0)
    {
        AddWidget("balance_pip", kPip, saGui[iFightBar].afRect, saGui[iFightBar].afOrigin, true);
    }
    if (iShellWidget >= 0 && afShellMin[0] <= afShellMax[0])
    {
        const float afRect[4] = { afShellMin[0], afShellMin[1], afShellMax[0] - afShellMin[0],
                                  afShellMax[1] - afShellMin[1] };
        memcpy(saGui[iShellWidget].afRect, afRect, sizeof(afRect));
    }
    suVertices = uAt;
    SortDraws();
    BuildMask(afPlate[0], afPlate[1]);
    sbHelp = false;
    for (unsigned int b = 0; b < kModel.uBones && !sbHelp; ++b)
    {
        if (FocAlo::EqualNoCase(kModel.pBones[b].kName, "TEXT_GALACTIC_HELP"))
        {
            const double* const m = BoneMatrix(kModel, (int)b);
            safHelp[0] = (float)m[3];
            safHelp[1] = (float)m[7];
            sbHelp = true;
        }
    }
    const unsigned int uMeshes = kModel.uMeshes;
    FocAlo::Free(&kModel);
    FreeBones();
    sbBuilt = true;
    sbLogged = false;
    siHovered = -1;
    PlaceWidgets(uWidth, uHeight);
    LOG(LogEaw, Inform,
        "focui: shell %s (%s) meshes %u bones %u, faceplate %s ALT%d for %s, draws %u (dropped %u) triangles %u, "
        "widgets %u (dropped %u, bone cycles %u), content width %.4g",
        kShellComponent, acModel, uMeshes, suBones, acShown[0] ? acShown : "default", iShown, pcFaction, suDraws,
        suDroppedDraws, suVertices / 3, suWidgets, suDropped, suCycles, sfContentW);
    return true;
}

bool FocUi::PanelOpen()
{
    return FocUiSlice::IsOpen() || FocUiCorrupt::IsOpen() || FocUiCovert::IsOpen();
}

bool FocUi::PanelBlocked()
{
    return PanelOpen() || FocUiMap::IsOpen();
}

void FocUi::AnswerOffer(unsigned int uCommand, unsigned int uActor, unsigned int uOffer, unsigned int uChoice)
{
    GalacticSim::Command kCommand = {};
    kCommand.uKind = uCommand;
    kCommand.aiArg[0] = (int)uActor;
    kCommand.aiArg[1] = (int)uOffer;
    kCommand.aiArg[2] = (int)uChoice;
    kCommand.aiArg[3] = GalacticSim::Local();
    if (!GalacticSim::Push(kCommand))
    {
        LOG(LogEaw, Warning, "focui: the command queue refused the answer to offer %u of actor %u", uOffer, uActor);
    }
}

void FocUi::Release()
{
    FreeBones();
    EawFree(spGui);
    EawFree(spScreen);
    EawFree(spMask);
    spMask = 0;
    suMaskW = suMaskH = 0;
    spGui = 0;
    spScreen = 0;
    suBones = 0;
    suVertices = 0;
    EawFree(saWidgets);
    EawFree(saGui);
    EawFree(sapfnHandler);
    saWidgets = 0;
    saGui = 0;
    sbLayer = false;
    sapfnHandler = 0;
    suWidgets = 0;
    suCap = 0;
    suDropped = 0;
    suDroppedDraws = 0;
    suDraws = 0;
    suCycles = 0;
    siHovered = -1;
    sbHelp = false;
    sbBuilt = false;
    FocUiSlice::Release();
    FocUiCorrupt::Release();
    FocUiCovert::Release();
}

void FocUi::Place(unsigned int uWidth, unsigned int uHeight)
{
    PlaceWidgets(uWidth, uHeight);
}

void FocUi::SetGuiRect(int iWidget, const float afRect[4], const float afOrigin[2])
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        memcpy(saGui[iWidget].afRect, afRect, sizeof(saGui[iWidget].afRect));
        memcpy(saGui[iWidget].afOrigin, afOrigin, sizeof(saGui[iWidget].afOrigin));
        saGui[iWidget].bScreen = false;
        PlaceWidget((unsigned int)iWidget);
    }
}

void FocUi::SetRecord(int iWidget, FocDatabase::Object uType, float fPrice, const char* pcReason, float fProgress,
                      unsigned int uEntries)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        Widget& k = saWidgets[iWidget];
        k.uType = uType;
        k.fPrice = fPrice;
        k.pcReason = pcReason;
        k.fProgress = fProgress;
        k.uEntries = uEntries;
    }
}

void FocUi::SetRecord(int iWidget, int iFleetSerial, int iOwner, unsigned int uSlot, const char* pcFleets,
                      const char* pcGroups)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        Widget& k = saWidgets[iWidget];
        k.bSpot = true;
        k.iFleetSerial = iFleetSerial;
        k.iOwner = iOwner;
        k.uSlot = uSlot;
        strncpy(k.acFleets, pcFleets ? pcFleets : "", sizeof(k.acFleets) - 1);
        k.acFleets[sizeof(k.acFleets) - 1] = 0;
        strncpy(k.acGroups, pcGroups ? pcGroups : "", sizeof(k.acGroups) - 1);
        k.acGroups[sizeof(k.acGroups) - 1] = 0;
    }
}

void FocUi::SetAbility(int iWidget, unsigned int uAbility, int iActor, bool bEnabled, const char* pcReason)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        Widget& k = saWidgets[iWidget];
        k.bAbility = true;
        k.uAbility = uAbility;
        k.iActor = iActor;
        k.bAbilityEnabled = bEnabled;
        k.pcAbilityReason = pcReason;
    }
}

void FocUi::SetObjects(int iWidget, const char* pcObjects)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        Widget& k = saWidgets[iWidget];
        strncpy(k.acObjects, pcObjects ? pcObjects : "", sizeof(k.acObjects) - 1);
        k.acObjects[sizeof(k.acObjects) - 1] = 0;
    }
}

void FocUi::SetScreenRect(int iWidget, const float afRect[4])
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        Widget& k = saWidgets[iWidget];
        saGui[iWidget].bScreen = true;
        k.aiRect[0] = (int)floorf(afRect[0] + 0.5f);
        k.aiRect[1] = (int)floorf(afRect[1] + 0.5f);
        k.aiRect[2] = (int)floorf(afRect[0] + afRect[2] + 0.5f) - k.aiRect[0];
        k.aiRect[3] = (int)floorf(afRect[1] + afRect[3] + 0.5f) - k.aiRect[1];
        k.afOrigin[0] = afRect[0] + afRect[2] * 0.5f;
        k.afOrigin[1] = afRect[1] + afRect[3] * 0.5f;
    }
}

bool FocUi::Reserve(unsigned int uMore)
{
    if (uMore > suCap || suWidgets > suCap - uMore)
    {
        const unsigned int uNeed = suWidgets + uMore;
        Widget* const pWidgets = (Widget*)EawAlloc(sizeof(Widget) * uNeed);
        Gui* const pGui = (Gui*)EawAlloc(sizeof(Gui) * uNeed);
        Handler* const pHandlers = (Handler*)EawAlloc(sizeof(Handler) * uNeed);
        if (!pWidgets || !pGui || !pHandlers)
        {
            EawFree(pWidgets);
            EawFree(pGui);
            EawFree(pHandlers);
            LOG(LogEaw, Error, "focui: out of memory for %u widgets", uNeed);
            return false;
        }
        if (suWidgets)
        {
            memcpy(pWidgets, saWidgets, sizeof(Widget) * suWidgets);
            memcpy(pGui, saGui, sizeof(Gui) * suWidgets);
            memcpy(pHandlers, sapfnHandler, sizeof(Handler) * suWidgets);
        }
        EawFree(saWidgets);
        EawFree(saGui);
        EawFree(sapfnHandler);
        saWidgets = pWidgets;
        saGui = pGui;
        sapfnHandler = pHandlers;
        suCap = uNeed;
    }
    return true;
}

int FocUi::Pick(int iX, int iY, unsigned int uFirst, unsigned int uEnd)
{
    return PickWidget(iX, iY, uFirst, uEnd < suWidgets ? uEnd : suWidgets);
}

int FocUi::AddWidget(const char* pcName, unsigned int uKind, const float afRect[4], const float afOrigin[2],
                     bool bVisible, bool bCentred)
{
    return ::AddWidget(pcName, uKind, afRect, afOrigin, bVisible, bCentred);
}

bool FocUi::Layout(const FocAlo::Model& kModel, MeshLayout* pOut, float* pfBoneOrigins)
{
    const bool bOk = AllocBones(kModel.uBones);
    if (bOk)
    {
        for (unsigned int i = 0; i < kModel.uMeshes; ++i)
        {
            const FocAlo::Mesh& kMesh = kModel.pMeshes[i];
            const double* const m = BoneMatrix(kModel, kMesh.iBone);
            float fDepth;
            MeshBounds(kModel, kMesh, m, pOut[i].afRect, &fDepth);
            pOut[i].afOrigin[0] = (float)m[3];
            pOut[i].afOrigin[1] = (float)m[7];
            pOut[i].bArt = IsArt(kModel, kMesh);
            pOut[i].pArt = 0;
            pOut[i].uArtTriangles = 0;
            pOut[i].pTexture = 0;
            pOut[i].bAdditive = false;
            pOut[i].bOpaque = false;
            pOut[i].afScroll[0] = pOut[i].afScroll[1] = 0.0f;
            for (int c = 0; c < 4; ++c)
            {
                pOut[i].afTint[c] = 1.0f;
            }
            if (pOut[i].bArt)
            {
                ArtOf(kModel, kMesh, m, &pOut[i]);
            }
        }
        for (unsigned int b = 0; b < kModel.uBones; ++b)
        {
            const double* const m = BoneMatrix(kModel, (int)b);
            pfBoneOrigins[b * 2] = (float)m[3];
            pfBoneOrigins[b * 2 + 1] = (float)m[7];
        }
    }
    FreeBones();
    suBones = 0;
    return bOk;
}

void FocUi::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt)
    {
        return;
    }
    PlaceIfResized(uWidth, uHeight);
    GalacticMath::Matrix kScreen;
    GalacticMaterial::ScreenProjection(uWidth, uHeight, &kScreen);
    for (unsigned int i = 0; i < suDraws; ++i)
    {
        const DrawSub& d = saDraws[i];
        const bool bScroll = d.afScroll[0] != 0.0f || d.afScroll[1] != 0.0f;
        if (bScroll)
        {
            float afOff[2];
            ScrollOf(d, afOff);
            for (unsigned int v = d.uFirst; v < d.uFirst + d.uTriangles * 3; ++v)
            {
                spScreen[v].afUv[0] = spGui[v].afUv[0] + afOff[0];
                spScreen[v].afUv[1] = spGui[v].afUv[1] + afOff[1];
            }
        }
        GalacticMaterial::DrawPrims(d.bAdditive, false, GalacticMaterial::PrimLinear, kScreen, d.pTexture,
                                    spScreen + d.uFirst, d.uTriangles, false, bScroll);
    }
    if (!sbLogged)
    {
        sbLogged = true;
        const Widget& k = saWidgets[0];
        LOG(LogEaw, Inform, "focui draw %ux%u scale %.4f panel scale %.4f: subs %u, shell rect %d %d %d %d", uWidth,
            uHeight, sfScale, sfPanelScale, suDraws, k.aiRect[0], k.aiRect[1], k.aiRect[2], k.aiRect[3]);
    }
}

bool FocUi::HitTest(int iX, int iY, int iButton)
{
    if (!sbBuilt)
    {
        return false;
    }
    PlaceIfResized(RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    ++suHits;
    siLastHit = -1;
    sbLastHandled = false;
    if (FocUiSlice::HitTest(iX, iY, iButton, &siLastHit, &sbLastHandled) ||
        FocUiCorrupt::HitTest(iX, iY, iButton, &siLastHit, &sbLastHandled) ||
        FocUiCovert::HitTest(iX, iY, iButton, &siLastHit, &sbLastHandled))
    {
        for (unsigned int i = suWidgets; i-- > 1 && siLastHit < 0;)
        {
            const Widget& k = saWidgets[i];
            if (k.bVisible && iX >= k.aiRect[0] && iY >= k.aiRect[1] && iX < k.aiRect[0] + k.aiRect[2] &&
                iY < k.aiRect[1] + k.aiRect[3])
            {
                siLastHit = (int)i;
            }
        }
        return true;
    }
    if (HitWidgets(iX, iY, iButton, 1, suWidgets))
    {
        return true;
    }
    if (SolidAt(iX, iY))
    {
        siLastHit = 0;
        LOG(LogEaw, Inform, "focui: button %d on the %s faceplate", iButton, kShellComponent);
        return true;
    }
    return false;
}

bool FocUi::HitTestRange(int iX, int iY, int iButton, unsigned int uFirst, unsigned int uEnd)
{
    ++suHits;
    siLastHit = -1;
    sbLastHandled = false;
    return HitWidgets(iX, iY, iButton, uFirst, uEnd < suWidgets ? uEnd : suWidgets);
}

unsigned int FocUi::Count()
{
    return suWidgets;
}

const Widget& FocUi::At(unsigned int uWidget)
{
    return uWidget < suWidgets ? saWidgets[uWidget] : skEmpty;
}

const char* FocUi::KindName(unsigned int uKind)
{
    static const char* const apc[] = { "shell", "text", "button", "toggle", "tab",  "slot",
                                       "queue", "pip",  "icon",   "panel",  "list", "scroll" };
    return uKind < sizeof(apc) / sizeof(apc[0]) ? apc[uKind] : "unknown";
}

int FocUi::Find(const char* pcName)
{
    for (unsigned int i = 0; pcName && i < suWidgets; ++i)
    {
        if (_stricmp(saWidgets[i].acName, pcName) == 0)
        {
            return (int)i;
        }
    }
    return -1;
}

void FocUi::SetText(int iWidget, const wchar_t* pcText)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        wchar_t* const p = saWidgets[iWidget].acText;
        const size_t uMax = sizeof(saWidgets[iWidget].acText) / sizeof(p[0]);
        wcsncpy(p, pcText ? pcText : L"", uMax - 1);
        p[uMax - 1] = 0;
    }
}

void FocUi::SetVisible(int iWidget, bool bVisible)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        saGui[iWidget].bWanted = bVisible;
        saWidgets[iWidget].bVisible = bVisible && !UnderLayer((unsigned int)iWidget);
    }
}

void FocUi::SetAbove(int iWidget)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        saGui[iWidget].bAbove = true;
        saWidgets[iWidget].bVisible = saGui[iWidget].bWanted;
    }
}

void FocUi::SetLayer(unsigned int uFirst, unsigned int uEnd)
{
    sbLayer = true;
    suLayerFirst = uFirst;
    suLayerEnd = uEnd;
    for (unsigned int u = 0; u < suWidgets; ++u)
    {
        saWidgets[u].bVisible = saGui[u].bWanted && !UnderLayer(u);
    }
}

void FocUi::ClearLayer()
{
    sbLayer = false;
    for (unsigned int u = 0; u < suWidgets; ++u)
    {
        saWidgets[u].bVisible = saGui[u].bWanted;
    }
}

void FocUi::SetEnabled(int iWidget, bool bEnabled)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        saWidgets[iWidget].bEnabled = bEnabled;
    }
}

void FocUi::SetSelected(int iWidget, bool bSelected)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        saWidgets[iWidget].bSelected = bSelected;
    }
}

void FocUi::SetHovered(int iWidget)
{
    if (siHovered >= 0 && (unsigned int)siHovered < suWidgets)
    {
        saWidgets[siHovered].bHovered = false;
    }
    siHovered = iWidget >= 0 && (unsigned int)iWidget < suWidgets ? iWidget : -1;
    if (siHovered >= 0)
    {
        saWidgets[siHovered].bHovered = true;
    }
}

int FocUi::Hovered()
{
    return siHovered;
}

bool FocUi::HelpOrigin(float afOut[2])
{
    afOut[0] = sbHelp ? safHelp[0] : 0.0f;
    afOut[1] = sbHelp ? safHelp[1] : 0.0f;
    return sbHelp;
}

bool FocUi::Covers(int iX, int iY)
{
    return sbBuilt && (PickWidget(iX, iY, 1, suWidgets) >= 0 || SolidAt(iX, iY));
}

void FocUi::SetScrollClock(float fSeconds)
{
    sfScrollClock = fSeconds;
}

bool FocUi::ScrollOffset(const char* pcMesh, float afOut[2], float afRate[2])
{
    for (unsigned int i = 0; i < suDraws; ++i)
    {
        const DrawSub& d = saDraws[i];
        if (_stricmp(d.acMesh, pcMesh) == 0)
        {
            ScrollOf(d, afOut);
            afRate[0] = d.afScroll[0];
            afRate[1] = d.afScroll[1];
            return true;
        }
    }
    return false;
}

float FocUi::Scale()
{
    return sfScale;
}

float FocUi::PanelScale()
{
    return sfPanelScale;
}

bool FocUi::GuiOrigin(int iWidget, float afOut[2])
{
    if (iWidget < 0 || (unsigned int)iWidget >= suWidgets)
    {
        return false;
    }
    afOut[0] = saGui[iWidget].afOrigin[0];
    afOut[1] = saGui[iWidget].afOrigin[1];
    return true;
}

unsigned int FocUi::Hits()
{
    return suHits;
}

int FocUi::LastHit(bool* pbHandled)
{
    *pbHandled = sbLastHandled;
    return siLastHit;
}

void FocUi::SetHandler(int iWidget, Handler pfnHandler)
{
    if (iWidget >= 0 && (unsigned int)iWidget < suWidgets)
    {
        sapfnHandler[iWidget] = pfnHandler;
    }
}
