#include <math.h>
#include <stdio.h>
#include <string.h>

#include "GalacticMaterial.h"

#include "EawFL/FocDds.h"
#include "RedEngineFL/Graphics/PC/StateManager_DX.h"
#include "RedEngineFL/Graphics/PC/pcRedPixelShader.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexShader.h"
#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"
#include "RedEngineFL/Util/RedLog.h"

void GalacticMath::Identity(Matrix* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    pOut->m[0] = pOut->m[5] = pOut->m[10] = pOut->m[15] = 1.0f;
}

void GalacticMath::Multiply(const Matrix& kA, const Matrix& kB, Matrix* pOut)
{
    Matrix kOut;
    for (int r = 0; r < 4; ++r)
    {
        for (int c = 0; c < 4; ++c)
        {
            kOut.m[r * 4 + c] = kA.m[r * 4] * kB.m[c] + kA.m[r * 4 + 1] * kB.m[4 + c] + kA.m[r * 4 + 2] * kB.m[8 + c] +
                                kA.m[r * 4 + 3] * kB.m[12 + c];
        }
    }
    *pOut = kOut;
}

void GalacticMath::Transform(const Matrix& kM, const float afIn[3], float afOut[3])
{
    float af[3];
    for (int r = 0; r < 3; ++r)
    {
        af[r] = kM.m[r * 4] * afIn[0] + kM.m[r * 4 + 1] * afIn[1] + kM.m[r * 4 + 2] * afIn[2] + kM.m[r * 4 + 3];
    }
    memcpy(afOut, af, sizeof(af));
}

void GalacticMath::Rotate(const Matrix& kM, const float afIn[3], float afOut[3])
{
    float af[3];
    for (int r = 0; r < 3; ++r)
    {
        af[r] = kM.m[r * 4] * afIn[0] + kM.m[r * 4 + 1] * afIn[1] + kM.m[r * 4 + 2] * afIn[2];
    }
    memcpy(afOut, af, sizeof(af));
}

bool GalacticMath::InverseRotate(const Matrix& kM, const float afIn[3], float afOut[3])
{
    const float* m = kM.m;
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float fA = e * i - f * h, fB = c * h - b * i, fC = b * f - c * e;
    const float fDet = a * fA + d * fB + g * fC;
    if (fabsf(fDet) < 1e-20f)
    {
        return false;
    }
    const float fInv = 1.0f / fDet;
    const float afRow[3][3] = { { fA, fB, fC },
                                { f * g - d * i, a * i - c * g, c * d - a * f },
                                { d * h - e * g, b * g - a * h, a * e - b * d } };
    float af[3];
    for (int r = 0; r < 3; ++r)
    {
        af[r] = (afRow[r][0] * afIn[0] + afRow[r][1] * afIn[1] + afRow[r][2] * afIn[2]) * fInv;
    }
    memcpy(afOut, af, sizeof(af));
    return true;
}

void GalacticMath::Normalize(float af[3])
{
    const float fLength = sqrtf(af[0] * af[0] + af[1] * af[1] + af[2] * af[2]);
    if (fLength > 0.0f)
    {
        af[0] /= fLength;
        af[1] /= fLength;
        af[2] /= fLength;
    }
}

namespace
{

using GalacticMaterial::Effect;

struct EffectDef
{
    const char* pcName;
    bool bOpaque;
    bool bAdditive;
};

const EffectDef kakEffects[GalacticMaterial::EffectCount] = {
    { "PLANET", true, false },        { "MESHALPHA", false, false }, { "MESHADDITIVE", false, true },
    { "MESHADDITIVEVCOLOR", false, true }, { "MESHGLOSS", true, false }, { "MESHBUMPCOLORIZE", true, false },
    { "MESHGLOSSCOLORIZE", true, false },
};

const char* const kapcSkip[] = { "COLLISION", "SHADOWVOLUME", "LIGHTVISUALIZE", "MESHHEAT" };

const unsigned int kMaxTextures = 1024;
const unsigned int kMaxUnknown = 64;
const unsigned int kKeySize = 128;

struct TextureEntry
{
    char acKey[kKeySize];
    RedTexture* pTexture;
};

pcRedVertexShader* sapVertex[GalacticMaterial::EffectCount];
pcRedPixelShader* sapPixel[GalacticMaterial::EffectCount];
pcRedVertexShader* spPrimVertex;
pcRedPixelShader* spPrimAdditive;
pcRedPixelShader* spPrimAlpha;
RedGpuDecl* spDecl;
RedGpuDecl* spPrimDecl;
RedTexture* spWhite;
RedTexture* spBlack;
TextureEntry* spTextures;
unsigned int suTextures;
char saacUnknown[kMaxUnknown][64];
unsigned int suUnknownNames;
GalacticMaterial::Counts skCounts;

bool NameIs(const FocAlo::Text& kText, const char* pcName)
{
    char acName[64];
    if (!FocAlo::Copy(kText, acName, sizeof(acName)))
    {
        return false;
    }
    size_t uLen = strlen(acName);
    if (uLen >= 3 && _stricmp(acName + uLen - 3, ".fx") == 0)
    {
        acName[uLen - 3] = 0;
    }
    return _stricmp(acName, pcName) == 0;
}

void NoteUnknown(const FocAlo::Text& kShader)
{
    char acName[64];
    if (!FocAlo::Copy(kShader, acName, sizeof(acName)))
    {
        strcpy(acName, "?");
    }
    for (unsigned int i = 0; i < suUnknownNames; ++i)
    {
        if (_stricmp(saacUnknown[i], acName) == 0)
        {
            return;
        }
    }
    if (suUnknownNames < kMaxUnknown)
    {
        strcpy(saacUnknown[suUnknownNames++], acName);
    }
    LOG(LogEaw, Warning, "galactic material: shader %s has no port, its meshes are not drawn", acName);
}

pcRedVertexShader* MakeVertex(const char* pcName)
{
    const pcShaderPrograms::ProgramT* const pRow = pcShaderPrograms::FindNamed(pcName);
    if (!pRow || pRow->eKind != pcShaderPrograms::KIND_VERTEX)
    {
        LOG(LogEaw, Error, "galactic material: program %s is not in the program table", pcName);
        return 0;
    }
    pcRedVertexShader* const pShader = new pcRedVertexShader;
    if (!pShader->Read(pRow->pBytes, pRow->uiSize))
    {
        LOG(LogEaw, Error, "galactic material: program %s was not created", pcName);
        delete pShader;
        return 0;
    }
    return pShader;
}

pcRedPixelShader* MakePixel(const char* pcName)
{
    const pcShaderPrograms::ProgramT* const pRow = pcShaderPrograms::FindNamed(pcName);
    if (!pRow || pRow->eKind != pcShaderPrograms::KIND_PIXEL)
    {
        LOG(LogEaw, Error, "galactic material: program %s is not in the program table", pcName);
        return 0;
    }
    pcRedPixelShader* const pShader = new pcRedPixelShader;
    if (!pShader->Read(pRow->pBytes, pRow->uiSize))
    {
        LOG(LogEaw, Error, "galactic material: program %s was not created", pcName);
        delete pShader;
        return 0;
    }
    return pShader;
}

RedTexture* MakeSolid(unsigned int uArgb)
{
    RedTexture* const pTexture = new RedTexture(1, 1, RED_FMT_A8R8G8B8, 1, 0, RED_POOL_MANAGED, 0);
    RedGpuLockedRect kRect;
    if (!pTexture->m_pTexture ||
        FAILED(RedGetBackend().LockRect((RedGpuTexture*)pTexture->m_pTexture, 0, &kRect, 0)) || !kRect.pBits)
    {
        delete pTexture;
        return 0;
    }
    memcpy(kRect.pBits, &uArgb, 4);
    RedGetBackend().UnlockRect((RedGpuTexture*)pTexture->m_pTexture, 0);
    return pTexture;
}

RedTexture* UploadImage(const FocDds::Image& kImage, const char* pcKey)
{
    const bool bBlock = kImage.uFormat == FocDds::kFormatDxt1 || kImage.uFormat == FocDds::kFormatDxt3 ||
                        kImage.uFormat == FocDds::kFormatDxt5;
    if (kImage.uFaces != 1 || kImage.uLevels == 0 || (bBlock && ((kImage.uWidth | kImage.uHeight) & 3) != 0) ||
        (!bBlock && kImage.uFormat != FocDds::kFormatA8R8G8B8))
    {
        LOG(LogEaw, Warning, "galactic material: texture %s (%ux%u, %u faces, format 0x%08x) cannot be uploaded",
            pcKey, kImage.uWidth, kImage.uHeight, kImage.uFaces, kImage.uFormat);
        return 0;
    }
    RedTexture* const pTexture =
        new RedTexture(kImage.uWidth, kImage.uHeight, (RedFormat)kImage.uFormat, kImage.uLevels, 0, RED_POOL_MANAGED, 0);
    RedGpuTexture* const pGpu = (RedGpuTexture*)pTexture->m_pTexture;
    if (!pGpu)
    {
        LOG(LogEaw, Warning, "galactic material: texture %s was not created", pcKey);
        delete pTexture;
        return 0;
    }
    for (unsigned int uLevel = 0; uLevel < kImage.uLevels; ++uLevel)
    {
        const FocDds::Level& kLevel = FocDds::At(kImage, 0, uLevel);
        const unsigned int uRows = bBlock ? (kLevel.uHeight + 3) >> 2 : kLevel.uHeight;
        RedGpuLockedRect kRect;
        if (FAILED(RedGetBackend().LockRect(pGpu, uLevel, &kRect, 0)) || !kRect.pBits ||
            (unsigned int)kRect.Pitch < kLevel.uPitch || (size_t)kLevel.uPitch * uRows > kLevel.uSize)
        {
            LOG(LogEaw, Warning, "galactic material: texture %s level %u was not written", pcKey, uLevel);
            delete pTexture;
            return 0;
        }
        for (unsigned int uRow = 0; uRow < uRows; ++uRow)
        {
            memcpy((unsigned char*)kRect.pBits + (size_t)uRow * kRect.Pitch, kLevel.pData + (size_t)uRow * kLevel.uPitch,
                   kLevel.uPitch);
        }
        RedGetBackend().UnlockRect(pGpu, uLevel);
    }
    return pTexture;
}

RedTexture* Texture(const FocAlo::Text& kName, RedTexture* pFallback)
{
    char acFile[kKeySize];
    if (!kName.u || !FocAlo::Copy(kName, acFile, sizeof(acFile)))
    {
        return pFallback;
    }
    const char* pcBase = acFile;
    for (const char* pc = acFile; *pc; ++pc)
    {
        if (*pc == '\\' || *pc == '/')
        {
            pcBase = pc + 1;
        }
    }
    char acName[kKeySize];
    const int iLen = _snprintf(acName, sizeof(acName), "Data\\Art\\Textures\\%s", pcBase);
    if (iLen < 0 || (size_t)iLen >= sizeof(acName))
    {
        return pFallback;
    }
    RedTexture* const pTexture = GalacticMaterial::LoadTexture(acName);
    return pTexture ? pTexture : pFallback;
}

const FocAlo::Param* FindParam(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, const char* pcName)
{
    for (unsigned int i = 0; i < kSub.uParams; ++i)
    {
        const unsigned int uIndex = kSub.uFirstParam + i;
        if (uIndex < kModel.uParams && FocAlo::EqualNoCase(kModel.pParams[uIndex].kName, pcName))
        {
            return &kModel.pParams[uIndex];
        }
    }
    return 0;
}

void Vector(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, const char* pcName, float fX, float fY,
            float fZ, float fW, float afOut[4])
{
    afOut[0] = fX;
    afOut[1] = fY;
    afOut[2] = fZ;
    afOut[3] = fW;
    const FocAlo::Param* const p = FindParam(kModel, kSub, pcName);
    if (!p)
    {
        return;
    }
    if (p->uType == FocAlo::ParamFloat)
    {
        afOut[0] = p->afValue[0];
    }
    else if (p->uType == FocAlo::ParamFloat3)
    {
        memcpy(afOut, p->afValue, 3 * sizeof(float));
    }
    else if (p->uType == FocAlo::ParamFloat4)
    {
        memcpy(afOut, p->afValue, 4 * sizeof(float));
    }
}

float Scalar(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, const char* pcName, float fDefault)
{
    const FocAlo::Param* const p = FindParam(kModel, kSub, pcName);
    return p && p->uType == FocAlo::ParamFloat ? p->afValue[0] : fDefault;
}

RedTexture* TextureParam(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, const char* pcName,
                         RedTexture* pFallback)
{
    const FocAlo::Param* const p = FindParam(kModel, kSub, pcName);
    return p && p->uType == FocAlo::ParamTexture ? Texture(p->kTexture, pFallback) : pFallback;
}

void Rows(const GalacticMath::Matrix& kM, unsigned int uRows, float afOut[][4])
{
    for (unsigned int r = 0; r < uRows; ++r)
    {
        memcpy(afOut[r], &kM.m[r * 4], 4 * sizeof(float));
    }
}

void Set4(float af[4], float fX, float fY, float fZ, float fW)
{
    af[0] = fX;
    af[1] = fY;
    af[2] = fZ;
    af[3] = fW;
}

void Coefficients(const float afDirection[3], float afOut[9])
{
    const float x = afDirection[0], y = afDirection[1], z = -afDirection[2];
    afOut[0] = 0.282094791773878f;
    afOut[1] = -0.488602511902920f * y;
    afOut[2] = 0.488602511902920f * z;
    afOut[3] = -0.488602511902920f * x;
    afOut[4] = 1.092548430592079f * x * y;
    afOut[5] = -1.092548430592079f * y * z;
    afOut[6] = 0.315391565252520f * (3.0f * z * z - 1.0f);
    afOut[7] = -1.092548430592079f * x * z;
    afOut[8] = 0.546274215296040f * (x * x - y * y);
}

void SetSymmetric(float afM[16], int r, int c, float f)
{
    afM[c * 4 + r] = f;
    afM[r * 4 + c] = f;
}

void Irradiance(const float afC[9], float fAmbient, float afOut[4][4])
{
    const float c1 = 0.429043f, c2 = 0.511664f, c3 = 0.743125f, c4 = 0.886227f, c5 = 0.247708f;
    float afM[16];
    memset(afM, 0, sizeof(afM));
    SetSymmetric(afM, 0, 0, c1 * afC[8]);
    SetSymmetric(afM, 0, 1, c1 * afC[4]);
    SetSymmetric(afM, 0, 2, c1 * afC[7]);
    SetSymmetric(afM, 0, 3, c2 * afC[3]);
    SetSymmetric(afM, 1, 1, -c1 * afC[8]);
    SetSymmetric(afM, 1, 2, c1 * afC[5]);
    SetSymmetric(afM, 1, 3, c2 * afC[1]);
    SetSymmetric(afM, 2, 2, c3 * afC[6]);
    SetSymmetric(afM, 2, 3, c2 * afC[2]);
    SetSymmetric(afM, 3, 3, c4 * afC[0] - c5 * afC[6]);
    afM[15] += fAmbient;
    memcpy(afOut, afM, sizeof(afM));
}

void SetRender(D3DRENDERSTATETYPE eState, unsigned long ulValue)
{
    RedRenderer::pcSetRenderState(eState, ulValue);
}

}

bool GalacticMaterial::Init()
{
    memset(&skCounts, 0, sizeof(skCounts));
    suUnknownNames = 0;
    suTextures = 0;
    spTextures = new TextureEntry[kMaxTextures];
    sapVertex[EffectPlanet] = MakeVertex("foc_planet_vs");
    sapPixel[EffectPlanet] = MakePixel("foc_planet_ps");
    sapVertex[EffectMeshAlpha] = MakeVertex("foc_meshalpha_vs");
    sapPixel[EffectMeshAlpha] = MakePixel("foc_meshalpha_ps");
    sapVertex[EffectMeshAdditive] = MakeVertex("foc_meshadditive_vs");
    sapPixel[EffectMeshAdditive] = MakePixel("foc_meshadditive_ps");
    sapVertex[EffectMeshAdditiveVColor] = MakeVertex("foc_meshadditivevcolor_vs");
    sapPixel[EffectMeshAdditiveVColor] = MakePixel("foc_meshadditive_ps");
    sapVertex[EffectMeshGloss] = MakeVertex("foc_meshgloss_vs");
    sapPixel[EffectMeshGloss] = MakePixel("foc_meshgloss_ps");
    sapVertex[EffectMeshBumpColorize] = MakeVertex("foc_meshbumpcolorize_vs");
    sapPixel[EffectMeshBumpColorize] = MakePixel("foc_meshbumpcolorize_ps");
    sapVertex[EffectMeshGlossColorize] = MakeVertex("foc_meshgloss_vs");
    sapPixel[EffectMeshGlossColorize] = MakePixel("foc_meshglosscolorize_ps");

    const RedGpuVertexElement akElements[] = {
        { 0, (unsigned short)FocAlo::kVertexPosition, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, (unsigned short)FocAlo::kVertexNormal, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_NORMAL, 0 },
        { 0, (unsigned short)FocAlo::kVertexUv, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        { 0, (unsigned short)FocAlo::kVertexTangent, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TANGENT, 0 },
        { 0, (unsigned short)FocAlo::kVertexBinormal, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_BINORMAL, 0 },
        { 0, (unsigned short)FocAlo::kVertexColor, D3DDECLTYPE_FLOAT4, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 },
        { 0xFF, 0, D3DDECLTYPE_UNUSED, 0, 0, 0 },
    };
    spDecl = 0;
    if (FAILED(RedGetBackend().CreateVertexDeclaration(akElements, &spDecl)))
    {
        spDecl = 0;
        LOG(LogEaw, Error, "galactic material: the vertex declaration was not created");
    }
    spPrimVertex = MakeVertex("foc_prim_vs");
    spPrimAdditive = MakePixel("foc_primadditive_ps");
    spPrimAlpha = MakePixel("foc_primalpha_ps");
    const RedGpuVertexElement akPrimElements[] = {
        { 0, 0, D3DDECLTYPE_FLOAT3, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_POSITION, 0 },
        { 0, 12, D3DDECLTYPE_D3DCOLOR, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_COLOR, 0 },
        { 0, 16, D3DDECLTYPE_FLOAT2, D3DDECLMETHOD_DEFAULT, D3DDECLUSAGE_TEXCOORD, 0 },
        { 0xFF, 0, D3DDECLTYPE_UNUSED, 0, 0, 0 },
    };
    spPrimDecl = 0;
    if (FAILED(RedGetBackend().CreateVertexDeclaration(akPrimElements, &spPrimDecl)))
    {
        spPrimDecl = 0;
        LOG(LogEaw, Error, "galactic material: the prim vertex declaration was not created");
    }
    spWhite = MakeSolid(0xFFFFFFFFu);
    spBlack = MakeSolid(0xFF000000u);
    bool bOk = spDecl && spPrimDecl && spPrimVertex && spPrimAdditive && spPrimAlpha && spWhite && spBlack;
    for (int i = 0; i < EffectCount; ++i)
    {
        bOk = bOk && sapVertex[i] && sapPixel[i];
    }
    return bOk;
}

void GalacticMaterial::Shutdown()
{
    for (int i = 0; i < EffectCount; ++i)
    {
        delete sapVertex[i];
        delete sapPixel[i];
        sapVertex[i] = 0;
        sapPixel[i] = 0;
    }
    delete spPrimVertex;
    delete spPrimAdditive;
    delete spPrimAlpha;
    spPrimVertex = 0;
    spPrimAdditive = spPrimAlpha = 0;
    if (spPrimDecl)
    {
        RedGetBackend().Release(spPrimDecl);
        spPrimDecl = 0;
    }
    for (unsigned int i = 0; spTextures && i < suTextures; ++i)
    {
        delete spTextures[i].pTexture;
    }
    delete[] spTextures;
    spTextures = 0;
    suTextures = 0;
    delete spWhite;
    delete spBlack;
    spWhite = spBlack = 0;
    if (spDecl)
    {
        RedGetBackend().Release(spDecl);
        spDecl = 0;
    }
}

const GalacticMaterial::Counts& GalacticMaterial::GetCounts()
{
    return skCounts;
}

RedTexture* GalacticMaterial::White()
{
    return spWhite;
}

RedTexture* GalacticMaterial::LoadTexture(const char* pcName)
{
    if (!spTextures || !pcName || !pcName[0] || strlen(pcName) >= kKeySize)
    {
        return 0;
    }
    char acKey[kKeySize];
    if (!FocDds::Resolve(pcName, acKey, sizeof(acKey)))
    {
        strcpy(acKey, pcName);
    }
    for (unsigned int i = 0; i < suTextures; ++i)
    {
        if (strcmp(spTextures[i].acKey, acKey) == 0)
        {
            return spTextures[i].pTexture;
        }
    }
    RedTexture* pTexture = 0;
    FocDds::Image* const pImage = new FocDds::Image;
    if (FocDds::Load(pcName, pImage, 0, 0))
    {
        pTexture = UploadImage(*pImage, acKey);
        FocDds::Free(pImage);
    }
    delete pImage;
    if (suTextures < kMaxTextures)
    {
        strcpy(spTextures[suTextures].acKey, acKey);
        spTextures[suTextures].pTexture = pTexture;
        ++suTextures;
    }
    else
    {
        LOG(LogEaw, Warning, "galactic material: texture table full, %s is not kept", acKey);
        delete pTexture;
        pTexture = 0;
    }
    ++(pTexture ? skCounts.uTextures : skCounts.uMissingTextures);
    return pTexture;
}

unsigned int GalacticMaterial::Color(float fR, float fG, float fB, float fA)
{
    const float af[4] = { fA, fR, fG, fB };
    unsigned int uColor = 0;
    for (int i = 0; i < 4; ++i)
    {
        const float f = !(af[i] > 0.0f) ? 0.0f : af[i] >= 1.0f ? 255.0f : af[i] * 255.0f;
        uColor = (uColor << 8) | (unsigned int)(f + 0.5f);
    }
    return uColor;
}

void GalacticMaterial::ScreenProjection(unsigned int uWidth, unsigned int uHeight, GalacticMath::Matrix* pOut)
{
    GalacticMath::Identity(pOut);
    pOut->m[0] = uWidth ? 2.0f / (float)uWidth : 0.0f;
    pOut->m[3] = -1.0f;
    pOut->m[5] = uHeight ? -2.0f / (float)uHeight : 0.0f;
    pOut->m[7] = 1.0f;
    pOut->m[10] = 0.0f;
}

void GalacticMaterial::DrawPrims(bool bAdditive, bool bDepthTest, PrimFilter eFilter, const GalacticMath::Matrix& kWvp,
                                 RedTexture* pTexture, const PrimVertex* pVertices, unsigned int uTriangles,
                                 bool bOpaque, bool bWrap)
{
    pcRedPixelShader* const pPixel = bAdditive ? spPrimAdditive : spPrimAlpha;
    if (!uTriangles || !pTexture || !pVertices || !spPrimDecl || !spPrimVertex || !pPixel)
    {
        return;
    }
    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    rSM.SetVertexDeclaration(spPrimDecl);
    SetRender(D3DRS_ZENABLE, bDepthTest ? D3DZB_TRUE : D3DZB_FALSE);
    SetRender(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    SetRender(D3DRS_ZWRITEENABLE, FALSE);
    SetRender(D3DRS_ALPHABLENDENABLE, bOpaque ? FALSE : TRUE);
    SetRender(D3DRS_SRCBLEND, bAdditive ? D3DBLEND_ONE : D3DBLEND_SRCALPHA);
    SetRender(D3DRS_DESTBLEND, bAdditive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
    SetRender(D3DRS_CULLMODE, D3DCULL_NONE);
    const unsigned long ulFilter = eFilter == PrimAnisotropic ? D3DTEXF_ANISOTROPIC : D3DTEXF_LINEAR;
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MINFILTER, ulFilter);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MAXANISOTROPY, eFilter == PrimAnisotropic ? 16 : 1);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, bWrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, bWrap ? D3DTADDRESS_WRAP : D3DTADDRESS_CLAMP);
    RedRenderer::pcLoadVertexShader(spPrimVertex);
    RedRenderer::pcLoadPixelShader(pPixel);
    RedRenderer::pcSetTexture(0, pTexture);
    float aafRows[4][4];
    Rows(kWvp, 4, aafRows);
    rSM.SetVertexShaderConstantF(0, &aafRows[0][0], 4);
    rSM.SetStreamSource(0, 0, 0, 0);
    rSM.FlushState();
    RedGetBackend().DrawPrimitiveUP(RED_PT_TRIANGLELIST, uTriangles, pVertices, sizeof(PrimVertex));
}

GalacticMaterial::Effect GalacticMaterial::Classify(const FocAlo::Text& kShader)
{
    for (int i = 0; i < EffectCount; ++i)
    {
        if (NameIs(kShader, kakEffects[i].pcName))
        {
            return (Effect)i;
        }
    }
    char acName[64];
    if (FocAlo::Copy(kShader, acName, sizeof(acName)))
    {
        _strupr(acName);
        for (size_t i = 0; i < sizeof(kapcSkip) / sizeof(kapcSkip[0]); ++i)
        {
            if (strstr(acName, kapcSkip[i]))
            {
                return EffectSkip;
            }
        }
    }
    return EffectUnknown;
}

bool GalacticMaterial::Opaque(Effect eEffect)
{
    return eEffect < EffectCount && kakEffects[eEffect].bOpaque;
}

bool GalacticMaterial::Additive(Effect eEffect)
{
    return eEffect < EffectCount && kakEffects[eEffect].bAdditive;
}

bool GalacticMaterial::Upload(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, Sub* pOut)
{
    memset(pOut, 0, sizeof(*pOut));
    pOut->eEffect = kSub.bMaterial ? Classify(kSub.kShader) : EffectSkip;
    if (pOut->eEffect == EffectSkip || !kSub.pIndices || !kSub.uIndices || !kSub.uStride || !kSub.uVertices)
    {
        pOut->eEffect = EffectSkip;
        ++skCounts.uSkipped;
        return false;
    }
    if (pOut->eEffect == EffectUnknown)
    {
        NoteUnknown(kSub.kShader);
        ++skCounts.uUnknown;
        return false;
    }
    const unsigned int uVertexBytes = kSub.uVertices * kSub.uStride;
    const unsigned int uIndexCount = kSub.uPrimitives * 3 <= kSub.uIndices ? kSub.uPrimitives * 3 : 0;
    if (!uIndexCount || uVertexBytes / kSub.uStride != kSub.uVertices)
    {
        ++skCounts.uUploadFailures;
        pOut->eEffect = EffectSkip;
        return false;
    }
    for (unsigned int i = 0; i < uIndexCount; ++i)
    {
        unsigned short usIndex;
        memcpy(&usIndex, kSub.pIndices + i * 2, 2);
        if (usIndex >= kSub.uVertices)
        {
            LOG(LogEaw, Warning, "galactic material: index %u of a submesh names vertex %u of %u, not drawn", i,
                (unsigned int)usIndex, kSub.uVertices);
            ++skCounts.uUploadFailures;
            pOut->eEffect = EffectSkip;
            return false;
        }
    }
    RedBackend& rBackend = RedGetBackend();
    void* pData = 0;
    if (FAILED(rBackend.CreateVertexBuffer(uVertexBytes, RED_USAGE_WRITEONLY, 0, RED_POOL_MANAGED, &pOut->pVertices)) ||
        !pOut->pVertices || FAILED(rBackend.Lock(pOut->pVertices, 0, 0, &pData, 0)) || !pData)
    {
        Release(pOut);
        ++skCounts.uUploadFailures;
        return false;
    }
    memcpy(pData, kSub.pVertices, uVertexBytes);
    rBackend.Unlock(pOut->pVertices);
    pData = 0;
    if (FAILED(rBackend.CreateIndexBuffer(uIndexCount * 2, RED_USAGE_WRITEONLY, RED_FMT_INDEX16, RED_POOL_MANAGED,
                                          &pOut->pIndices)) ||
        !pOut->pIndices || FAILED(rBackend.Lock(pOut->pIndices, 0, 0, &pData, 0)) || !pData)
    {
        Release(pOut);
        ++skCounts.uUploadFailures;
        return false;
    }
    memcpy(pData, kSub.pIndices, uIndexCount * 2);
    rBackend.Unlock(pOut->pIndices);
    pOut->uStride = kSub.uStride;
    pOut->uVertices = kSub.uVertices;
    pOut->uPrimitives = uIndexCount / 3;

    const Effect e = pOut->eEffect;
    RedTexture* const pBaseFallback = Additive(e) ? spBlack : spWhite;
    pOut->apTexture[0] = TextureParam(kModel, kSub, "BaseTexture", pBaseFallback);
    pOut->apTexture[1] = e == EffectMeshGlossColorize ? TextureParam(kModel, kSub, "GlossTexture", spWhite)
                                                      : TextureParam(kModel, kSub, "NormalTexture", spWhite);
    pOut->apTexture[2] = e == EffectPlanet ? TextureParam(kModel, kSub, "CloudTexture", spWhite) : spWhite;
    pOut->apTexture[3] = e == EffectPlanet ? TextureParam(kModel, kSub, "CloudNormalTexture", spWhite) : spWhite;
    Vector(kModel, kSub, "Emissive", 0.0f, 0.0f, 0.0f, 0.0f, pOut->afEmissive);
    Vector(kModel, kSub, "Diffuse", 1.0f, 1.0f, 1.0f, 1.0f, pOut->afDiffuse);
    Vector(kModel, kSub, "Specular", 1.0f, 1.0f, 1.0f, 1.0f, pOut->afSpecular);
    Vector(kModel, kSub, "Atmosphere", 0.0f, 0.0f, 0.0f, 1.0f, pOut->afAtmosphere);
    Vector(kModel, kSub, "CityColor", 1.0f, 1.0f, 1.0f, 1.0f, pOut->afCityColor);
    Vector(kModel, kSub, "Color", 1.0f, 1.0f, 1.0f, 1.0f, pOut->afColor);
    Vector(kModel, kSub, "UVScrollRate", 0.0f, 0.0f, 0.0f, 0.0f, pOut->afUvScroll);
    Vector(kModel, kSub, "UVOffset", 0.0f, 0.0f, 0.0f, 0.0f, pOut->afUvOffset);
    Vector(kModel, kSub, "LightScale", 1.0f, 1.0f, 1.0f, 1.0f, pOut->afLightScale);
    Set4(pOut->afColorization, 1.0f, 1.0f, 1.0f, 1.0f);
    pOut->fAtmospherePower = Scalar(kModel, kSub, "AtmospherePower", 4.5f);
    pOut->fCloudScroll = Scalar(kModel, kSub, "CloudScrollRate", 0.0025f);
    ++skCounts.uSubs;
    return true;
}

void GalacticMaterial::Release(Sub* pSub)
{
    if (pSub->pVertices)
    {
        RedGetBackend().Release(pSub->pVertices);
        pSub->pVertices = 0;
    }
    if (pSub->pIndices)
    {
        RedGetBackend().Release(pSub->pIndices);
        pSub->pIndices = 0;
    }
}

void GalacticMaterial::SetLight(Frame* pFrame, const float afSun[3], float fSunIntensity, float fAmbient)
{
    const float afAmbient[3] = { fAmbient, fAmbient, fAmbient };
    SetLight(pFrame, afSun, fSunIntensity, afAmbient);
}

void GalacticMaterial::SetLight(Frame* pFrame, const float afSun[3], float fSunIntensity, const float afAmbient[3])
{
    memcpy(pFrame->afSun, afSun, sizeof(pFrame->afSun));
    pFrame->fSunIntensity = fSunIntensity;
    memcpy(pFrame->afAmbient, afAmbient, sizeof(pFrame->afAmbient));
    const float afZero[9] = { 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    float afSunC[9];
    const float afTravel[3] = { -afSun[0], -afSun[1], -afSun[2] };
    Coefficients(afTravel, afSunC);
    for (int i = 0; i < 9; ++i)
    {
        afSunC[i] *= fSunIntensity;
    }
    for (int c = 0; c < 3; ++c)
    {
        Irradiance(afZero, afAmbient[c], (float(*)[4])pFrame->aafSphFill[c * 4]);
        Irradiance(afSunC, afAmbient[c], (float(*)[4])pFrame->aafSphAll[c * 4]);
    }
}

void GalacticMaterial::Begin()
{
    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    rSM.SetHlslPrograms(true);
    rSM.SetVertexDeclaration(spDecl);
    SetRender(D3DRS_ZENABLE, D3DZB_TRUE);
    SetRender(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    SetRender(D3DRS_ALPHATESTENABLE, FALSE);
    SetRender(D3DRS_FOGENABLE, FALSE);
    SetRender(D3DRS_STENCILENABLE, FALSE);
    SetRender(D3DRS_COLORWRITEENABLE, 0xF);
    for (unsigned int s = 0; s < 4; ++s)
    {
        RedRenderer::pcSetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        RedRenderer::pcSetSamplerState(s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        RedRenderer::pcSetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
        RedRenderer::pcSetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        RedRenderer::pcSetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    }
}

void GalacticMaterial::Draw(const Sub& kSub, const GalacticMath::Matrix& kWorld, float fFade, bool bCullBack,
                            const Frame& kFrame)
{
    const Effect e = kSub.eEffect;
    if (e >= EffectCount || !kSub.pVertices || !kSub.pIndices)
    {
        return;
    }
    GalacticMath::Matrix kWvp;
    GalacticMath::Multiply(kFrame.kViewProjection, kWorld, &kWvp);
    float afLightScale[4];
    memcpy(afLightScale, kSub.afLightScale, sizeof(afLightScale));
    afLightScale[3] *= fFade;
    float afEyeObj[3] = { 0, 0, 0 };
    const float afEyeRel[3] = { kFrame.afEye[0] - kWorld.m[3], kFrame.afEye[1] - kWorld.m[7],
                                kFrame.afEye[2] - kWorld.m[11] };
    GalacticMath::InverseRotate(kWorld, afEyeRel, afEyeObj);
    float afLightObj[3] = { 0, 0, 1 };
    GalacticMath::InverseRotate(kWorld, kFrame.afSun, afLightObj);
    GalacticMath::Normalize(afLightObj);
    const float fSun = kFrame.fSunIntensity;
    const float fSpecular = 2.0f * fSun;

    float aafVs[34][4];
    float aafPs[6][4];
    memset(aafVs, 0, sizeof(aafVs));
    memset(aafPs, 0, sizeof(aafPs));
    unsigned int uVs = 0;
    unsigned int uPs = 0;
    const float afFog[4] = { 0.0f, 1.0f, 0.0f, 0.0f };
    const float afTime[4] = { kFrame.fTime, 0.0f, 0.0f, 0.0f };
    switch (e)
    {
    case EffectPlanet:
        memcpy(aafVs[0], kFrame.aafSphFill, sizeof(kFrame.aafSphFill));
        Rows(kWvp, 4, &aafVs[12]);
        Rows(kWorld, 3, &aafVs[16]);
        Set4(aafVs[19], kFrame.afEye[0], kFrame.afEye[1], kFrame.afEye[2], 1.0f);
        Set4(aafVs[20], afEyeObj[0], afEyeObj[1], afEyeObj[2], 1.0f);
        Set4(aafVs[21], afLightObj[0], afLightObj[1], afLightObj[2], 0.0f);
        memcpy(aafVs[22], afLightScale, sizeof(afLightScale));
        memcpy(aafVs[23], afFog, sizeof(afFog));
        memcpy(aafVs[24], afTime, sizeof(afTime));
        memcpy(aafVs[25], kSub.afEmissive, sizeof(kSub.afEmissive));
        memcpy(aafVs[26], kSub.afDiffuse, sizeof(kSub.afDiffuse));
        memcpy(aafVs[27], kSub.afAtmosphere, sizeof(kSub.afAtmosphere));
        Set4(aafVs[28], kSub.fAtmospherePower, 0.0f, 0.0f, 0.0f);
        Set4(aafVs[29], kSub.fCloudScroll, 0.0f, 0.0f, 0.0f);
        uVs = 30;
        Set4(aafPs[0], fSun, fSun, fSun, 1.0f);
        Set4(aafPs[1], fSpecular, fSpecular, fSpecular, 1.0f);
        memcpy(aafPs[2], kSub.afDiffuse, sizeof(kSub.afDiffuse));
        memcpy(aafPs[3], kSub.afSpecular, sizeof(kSub.afSpecular));
        memcpy(aafPs[4], kSub.afAtmosphere, sizeof(kSub.afAtmosphere));
        memcpy(aafPs[5], kSub.afCityColor, sizeof(kSub.afCityColor));
        uPs = 6;
        break;
    case EffectMeshAlpha:
        Rows(kWvp, 4, &aafVs[12]);
        Rows(kWorld, 3, &aafVs[16]);
        memcpy(aafVs[22], afLightScale, sizeof(afLightScale));
        memcpy(aafVs[24], kSub.afEmissive, sizeof(kSub.afEmissive));
        memcpy(aafVs[25], kSub.afDiffuse, sizeof(kSub.afDiffuse));
        Set4(aafVs[27], kFrame.afAmbient[0], kFrame.afAmbient[1], kFrame.afAmbient[2], 1.0f);
        Set4(aafVs[28], kFrame.afSun[0], kFrame.afSun[1], kFrame.afSun[2], 0.0f);
        Set4(aafVs[31], fSun, fSun, fSun, 1.0f);
        uVs = 34;
        break;
    case EffectMeshAdditive:
    case EffectMeshAdditiveVColor:
        Rows(kWvp, 4, &aafVs[0]);
        memcpy(aafVs[4], afLightScale, sizeof(afLightScale));
        memcpy(aafVs[5], afTime, sizeof(afTime));
        memcpy(aafVs[6], kSub.afUvScroll, sizeof(kSub.afUvScroll));
        memcpy(aafVs[7], kSub.afColor, sizeof(kSub.afColor));
        uVs = 8;
        break;
    case EffectMeshGloss:
    case EffectMeshGlossColorize:
        memcpy(aafVs[0], kFrame.aafSphAll, sizeof(kFrame.aafSphAll));
        Rows(kWvp, 4, &aafVs[12]);
        Rows(kWorld, 3, &aafVs[16]);
        Set4(aafVs[19], kFrame.afEye[0], kFrame.afEye[1], kFrame.afEye[2], 1.0f);
        Set4(aafVs[20], kFrame.afSun[0], kFrame.afSun[1], kFrame.afSun[2], 0.0f);
        Set4(aafVs[21], fSpecular, fSpecular, fSpecular, 1.0f);
        memcpy(aafVs[22], afLightScale, sizeof(afLightScale));
        memcpy(aafVs[23], afFog, sizeof(afFog));
        memcpy(aafVs[24], kSub.afEmissive, sizeof(kSub.afEmissive));
        memcpy(aafVs[25], kSub.afDiffuse, sizeof(kSub.afDiffuse));
        memcpy(aafVs[26], kSub.afSpecular, sizeof(kSub.afSpecular));
        uVs = 27;
        if (e == EffectMeshGlossColorize)
        {
            memcpy(aafPs[0], kSub.afColorization, sizeof(kSub.afColorization));
            uPs = 1;
        }
        break;
    case EffectMeshBumpColorize:
        memcpy(aafVs[0], kFrame.aafSphFill, sizeof(kFrame.aafSphFill));
        Rows(kWvp, 4, &aafVs[12]);
        Rows(kWorld, 3, &aafVs[16]);
        Set4(aafVs[19], afEyeObj[0], afEyeObj[1], afEyeObj[2], 1.0f);
        Set4(aafVs[20], afLightObj[0], afLightObj[1], afLightObj[2], 0.0f);
        memcpy(aafVs[21], afLightScale, sizeof(afLightScale));
        memcpy(aafVs[22], afFog, sizeof(afFog));
        memcpy(aafVs[23], kSub.afEmissive, sizeof(kSub.afEmissive));
        memcpy(aafVs[24], kSub.afDiffuse, sizeof(kSub.afDiffuse));
        memcpy(aafVs[25], kSub.afUvOffset, sizeof(kSub.afUvOffset));
        uVs = 26;
        Set4(aafPs[0], fSun, fSun, fSun, 1.0f);
        Set4(aafPs[1], fSpecular, fSpecular, fSpecular, 1.0f);
        memcpy(aafPs[2], afLightScale, sizeof(afLightScale));
        memcpy(aafPs[3], kSub.afDiffuse, sizeof(kSub.afDiffuse));
        memcpy(aafPs[4], kSub.afSpecular, sizeof(kSub.afSpecular));
        memcpy(aafPs[5], kSub.afColorization, sizeof(kSub.afColorization));
        uPs = 6;
        break;
    default:
        return;
    }

    const bool bOpaque = Opaque(e);
    SetRender(D3DRS_ZWRITEENABLE, bOpaque ? TRUE : FALSE);
    SetRender(D3DRS_ALPHABLENDENABLE, !bOpaque || afLightScale[3] < 1.0f ? TRUE : FALSE);
    SetRender(D3DRS_SRCBLEND, Additive(e) ? D3DBLEND_ONE : D3DBLEND_SRCALPHA);
    SetRender(D3DRS_DESTBLEND, Additive(e) ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
    SetRender(D3DRS_CULLMODE, bCullBack ? D3DCULL_CW : D3DCULL_NONE);
    RedRenderer::pcLoadVertexShader(sapVertex[e]);
    RedRenderer::pcLoadPixelShader(sapPixel[e]);
    for (unsigned int s = 0; s < 4; ++s)
    {
        RedRenderer::pcSetTexture(s, kSub.apTexture[s]);
    }
    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    rSM.SetVertexShaderConstantF(0, &aafVs[0][0], uVs);
    if (uPs)
    {
        rSM.SetPixelShaderConstantF(0, &aafPs[0][0], uPs);
    }
    rSM.SetStreamSource(0, kSub.pVertices, 0, kSub.uStride);
    rSM.SetIndices(kSub.pIndices);
    rSM.DrawIndexedPrimitive(RED_PT_TRIANGLELIST, 0, 0, kSub.uVertices, 0, kSub.uPrimitives);
}

void GalacticMaterial::End()
{
    for (unsigned int s = 0; s < 4; ++s)
    {
        RedRenderer::pcSetTexture(s, 0);
    }
    RedRenderer::pcLoadVertexShader(0);
    RedRenderer::pcLoadPixelShader(0);
    dx::StateManager_DX& rSM = dx::StateManager_DX::GetInstance();
    rSM.SetStreamSource(0, 0, 0, 0);
    rSM.SetIndices(0);
    SetRender(D3DRS_ALPHABLENDENABLE, FALSE);
    SetRender(D3DRS_ZWRITEENABLE, TRUE);
}
