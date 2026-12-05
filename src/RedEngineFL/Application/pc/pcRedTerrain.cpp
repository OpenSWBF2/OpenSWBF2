#include "RedEngineFL/Application/Renderable.h"
#include "PebbleFL/Common/PblVector.h"
#include "RedEngineFL/Graphics/PC/pcRedAutoSettings.h"

#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedIndexBuffer.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexBuffer.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblFile.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcTerrainShader2.h"
#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Application/pc/pcRenderHelpers.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Application/RedTerrain.h"
#include "pcFLRender.h"

#include <math.h>

// VTABLE: SWBF2 0x00773070
class TerrainRenderable : public Renderable
{
public:
    struct Patch
    {
        pcRedPrimitive* pPrim;
        pcTerrainShader2* pShader2;
        short iHeightMin;
        short iHeightMax;
    };

    TerrainRenderable();
    virtual ~TerrainRenderable();

    void Activate();

    virtual void Deactivate();

    virtual void Render(unsigned int value) const;

    void Deinit();
    void Read(PblFileChunk& chunk);

    void _Reset();

    void Init();
    void _SetQuality();
    void _InitPixelLighting(bool bEnable);

    void SetFarTerrainMaxDistance(float fDist) { m_fFarTerrainMaxDistance = fDist; }

    void SetBumpDetailTexture(unsigned int uiHash, float fScale, float fStrength)
    {
        m_fBumpLuminosityScale = fScale;
        m_bBumpTextureAvailable = uiHash != 0;
        m_uiBumpLuminosityTextureHash = uiHash;
        m_fStaticBumpFactor = fStrength;
    }

    void SetFarTerrainTexture(unsigned int uiHash, float fA, unsigned int uiB, float fC);

    static int _CalcPatchX(float fX);
    static int _CalcPatchZ(float fZ);

    Patch* m_aPatches;
    pcRedIndexBuffer* m_pIBDefault;
    bool m_bEnableFarDetail;
    float m_fFarTerrainMaxDistance;
    float m_fDetailMaxDistance;
    bool m_bEnablePixelLighting;
    bool m_bBumpTextureAvailable;
    unsigned int m_uiBumpLuminosityTextureHash;
    float m_fBumpLuminosityScale;
    float m_fStaticBumpFactor;
    pcTerrainShader2* m_pPrePixelLightingShader2;
    QualityT m_eQuality;
    bool m_bEnableBumpMapping;
};





 extern TerrainRenderable _TerrainRenderable;

// FUNCTION: SWBF2 0x006d5d60
void RedTerrain::SetBumpDetailTexture(unsigned int uiHash, float fScale, float fStrength)
{
    _TerrainRenderable.SetBumpDetailTexture(uiHash, fScale, fStrength);
}

// FUNCTION: SWBF2 0x006d5d90
void RedTerrain::SetBumpSpecularTexture(unsigned int, float)
{
}

// GLOBAL: SWBF2 0x007df330
bool bTerrainEnable = true;

// SYNTHETIC: SWBF2 0x004081a0
// `dynamic initializer for '_TerrainRenderable''
// SYNTHETIC: SWBF2 0x00769980
// `dynamic atexit destructor for '_TerrainRenderable''

// GLOBAL: SWBF2 0x00998240
// _TerrainRenderable
TerrainRenderable _TerrainRenderable;

// FUNCTION: SWBF2 0x006d34f0
TerrainRenderable::TerrainRenderable()
{
    Init();
}

// FUNCTION: SWBF2 0x006d3510
TerrainRenderable::~TerrainRenderable()
{
    Deinit();
}

// SYNTHETIC: SWBF2 0x006d3570
// TerrainRenderable::`scalar deleting destructor'

// FUNCTION: SWBF2 0x006d35a0
void RedTerrain::Activate()
{
    if (RedTerrain::_bEnable)
    {
        _TerrainRenderable.Activate();
    }
}

// FUNCTION: SWBF2 0x006d35c0
void TerrainRenderable::Activate()
{
    QualityT eQuality = RedRenderer::pcGetRenderOptions().terrainQuality;
    bool bBumpMapping = RedRenderer::pcGetRenderOptions().bumpMapping;
    if (m_eQuality != eQuality || m_bEnableBumpMapping != bBumpMapping)
    {
        m_eQuality = eQuality;
        m_bEnableBumpMapping = bBumpMapping;
        RedTerrain::RenderDetail = eQuality > QUALITY_LOW;
        _InitPixelLighting(m_eQuality == QUALITY_HIGH);
    }
}

// FUNCTION: SWBF2 0x006d6480
void TerrainRenderable::_SetQuality()
{
    QualityT eQuality = RedRenderer::pcGetRenderOptions().terrainQuality;
    bool bBumpMapping = RedRenderer::pcGetRenderOptions().bumpMapping;
    if (m_eQuality != eQuality || m_bEnableBumpMapping != bBumpMapping)
    {
        m_eQuality = eQuality;
        m_bEnableBumpMapping = bBumpMapping;
        RedTerrain::RenderDetail = eQuality > QUALITY_LOW;
        _InitPixelLighting(m_eQuality == QUALITY_HIGH);
    }
}

// FUNCTION: SWBF2 0x006d3620
void RedTerrain::Deactivate()
{
    _TerrainRenderable.Deinit();
    _TerrainRenderable.Init();
}

// FUNCTION: SWBF2 0x006d3640
void TerrainRenderable::Deactivate()
{
}

// FUNCTION: SWBF2 0x006d3650
void TerrainRenderable::Deinit()
{
    if (m_aPatches)
    {
        for (int i = 0; i < RedTerrain::_iNumPatches; ++i)
        {
            if (m_aPatches[i].pPrim)
            {
                m_aPatches[i].pPrim->Release();
            }
            if (m_aPatches[i].pShader2)
            {
                m_aPatches[i].pShader2->Release();
            }
        }
        delete[] m_aPatches;
        m_aPatches = 0;
    }
    if (m_pIBDefault)
    {
        m_pIBDefault->Release();
        m_pIBDefault = 0;
    }
    if (m_pPrePixelLightingShader2)
    {
        m_pPrePixelLightingShader2->Release();
        m_pPrePixelLightingShader2 = 0;
    }
}

// FUNCTION: SWBF2 0x006d3910
void TerrainRenderable::Init()
{
    m_aPatches = 0;
    m_pIBDefault = 0;
    m_pPrePixelLightingShader2 = 0;
    m_fDetailMaxDistance = 32.0f;
    m_bEnablePixelLighting = false;
    m_bBumpTextureAvailable = false;
    m_bEnableFarDetail = false;
    m_fFarTerrainMaxDistance = 0.0f;
    m_uiBumpLuminosityTextureHash = 0;
    m_fBumpLuminosityScale = 1.0f;
    m_fStaticBumpFactor = 0.5f;
    m_eQuality = (QualityT)-1;
}

// FUNCTION: SWBF2 0x006d4ff0
void RedTerrain::Render(unsigned int uiFlags)
{
    if (bTerrainEnable)
    {
        _TerrainRenderable.Render((int)uiFlags);
    }
}

// FUNCTION: SWBF2 0x006d5010
void TerrainRenderable::Render(unsigned int value) const
{
    unsigned int uiFlags = (unsigned int)value;
    if (!bTerrainEnable || !RedTerrain::_bEnable || !m_aPatches)
    {
        return;
    }

    const_cast<TerrainRenderable*>(this)->_SetQuality();
    const RedCamera* pCamera = RedRenderer::GetCamera();
    if (!RedRenderer::pcIsNearScene() || (uiFlags & 0x20000))
    {
        RedCamera farCamera(*pCamera);
        float fZoom = pCamera->GetZoom();
        float fFarDistance = m_fFarTerrainMaxDistance;
        farCamera.SetNearFarPlane(((uiFlags & 0x200000) ? FLRenderer::GetNearPlane() : FLRenderer::GetNearSceneFadeStart()) * fZoom,
                                  fFarDistance);
    }

    float fNear, fFar, fWidth, fHeight;
    pCamera->GetFrustum(fNear, fFar, fWidth, fHeight);
    const PblMatrix& mCamera = pCamera->GetMatrix();
    const PblVector3& vRight = mCamera.GetXAxis();
    const PblVector3& vUp = mCamera.GetYAxis();
    const PblVector3& vAt = mCamera.GetZAxis();
    PblVector3 vPos = mCamera.GetTranslation();

    float fHalfWidth = fFar * 0.5f * fWidth / fNear;
    float fHalfHeight = fFar * 0.5f * fHeight / fNear;

    const PblVector3 vFrustrumPoints[5] = {
        vPos - vAt * fFar + vRight * fHalfWidth + vUp * fHalfHeight,
        vPos,
        vPos,
        vPos,
        vPos
    };

    const PblVector3 vFrustrumPlanes[5] = {
        -vAt,
        vAt * fHalfWidth + vRight * fFar,
        vAt * fHalfWidth - vRight * fFar,
        vAt * fHalfHeight + vUp * fFar,
        vAt * fHalfHeight - vUp * fFar
    };

    const float fFrustrumPlaneDistances[5] = {
        DotProduct(vFrustrumPlanes[0], vFrustrumPoints[0]),
        DotProduct(vFrustrumPlanes[1], vFrustrumPoints[1]),
        DotProduct(vFrustrumPlanes[2], vFrustrumPoints[2]),
        DotProduct(vFrustrumPlanes[3], vFrustrumPoints[3]),
        DotProduct(vFrustrumPlanes[4], vFrustrumPoints[4])
    };

    const PblBox& box = pCamera->GetCameraBox();
    int iMinX = _CalcPatchX(box._vMin.x);
    int iMaxX = _CalcPatchX(box._vMax.x);
    int iMinZ = _CalcPatchZ(box._vMin.z);
    int iMaxZ = _CalcPatchZ(box._vMax.z);
    if (iMaxX < 0 || iMinX >= RedTerrain::_iPatchesPerDimension || iMaxZ < 0 ||
        iMinZ >= RedTerrain::_iPatchesPerDimension)
    {
        return;
    }
    if (iMinX < 0)
    {
        iMinX = 0;
    }
    if (iMaxX >= RedTerrain::_iPatchesPerDimension)
    {
        iMaxX = RedTerrain::_iPatchesPerDimension - 1;
    }
    if (iMinZ < 0)
    {
        iMinZ = 0;
    }
    if (iMaxZ >= RedTerrain::_iPatchesPerDimension)
    {
        iMaxZ = RedTerrain::_iPatchesPerDimension - 1;
    }

    int iStepX = 1;
    int iStepZ = 1;
    if (-pCamera->GetMatrix().GetZAxis().x < 0.0f)
    {
        int iTemp = iMinX;
        iMinX = iMaxX;
        iMaxX = iTemp;
        iStepX = -1;
    }
    iMaxX += iStepX;
    if (-pCamera->GetMatrix().GetZAxis().z < 0.0f)
    {
        int iTemp = iMinZ;
        iMinZ = iMaxZ;
        iMaxZ = iTemp;
        iStepZ = -1;
    }
    iMaxZ += iStepZ;

    if (RedShadowMap::IsShadowMapEnabled() && !(uiFlags & 0x10))
    {
        pcTerrainShader2::_InitShadowMap(RedShadowMap::GetShadowMapTexture(),
                                         RedShadowMap::GetShadowMapWrapMode(),
                                         RedShadowMap::_vShadowMapTransformU,
                                         RedShadowMap::_vShadowMapTransformV,
                                         RedShadowMap::_vShadowMapTransformW);
    }

    if (!m_bEnablePixelLighting)
    {
        RedRenderer::SetLightingState(*RedLight::GetLightingState(true));
    }

    float fHalfPatch = (float)RedTerrain::_iPatchPointsPerDimension * RedTerrain::_fMetersPerPoint * 0.5f;

    for (int iZ = iMinZ; iZ != iMaxZ; iZ += iStepZ)
    {
        float fZ = RedTerrain::_CalcWorldPosZ(
            (RedTerrain::_iPatchPointsPerDimension >> 1) + (iZ << RedTerrain::_iPatchPointsPerDimensionLog2));
        float afRowDist[5];
        for (int i = 0; i < 5; ++i)
        {
            afRowDist[i] = fFrustrumPlaneDistances[i] -
                           (vFrustrumPlanes[i].z * fZ - (float)fabs(vFrustrumPlanes[i].z * fHalfPatch) -
                            (float)fabs(vFrustrumPlanes[i].x * fHalfPatch));
        }

        int iLastPlane = 0;
        for (int iX = iMinX; iX != iMaxX; iX += iStepX)
        {
            Patch& patch = m_aPatches[iZ * RedTerrain::_iPatchesPerDimension + iX];
            float fX = RedTerrain::_CalcWorldPosX(
                (RedTerrain::_iPatchPointsPerDimension >> 1) + (iX << RedTerrain::_iPatchPointsPerDimensionLog2));
            if (!patch.pPrim)
            {
                continue;
            }

            float fCenterY = (float)(patch.iHeightMin + patch.iHeightMax) * 0.5f * RedTerrain::_fHeightScale;
            float fExtentY = (float)(patch.iHeightMax - patch.iHeightMin) * 0.5f * RedTerrain::_fHeightScale;

            const PblVector3& vLast = vFrustrumPlanes[iLastPlane];
            if (vLast.x * fX + vLast.y * fCenterY - (float)fabs(vLast.y) * fExtentY > afRowDist[iLastPlane])
            {
                continue;
            }
            int iPlane;
            for (iPlane = 0; iPlane < 5; ++iPlane)
            {
                const PblVector3& vNormal = vFrustrumPlanes[iPlane];
                if (iPlane != iLastPlane &&
                    vNormal.x * fX + fCenterY * vNormal.y - (float)fabs(vNormal.y) * fExtentY > afRowDist[iPlane])
                {
                    break;
                }
            }
            if (iPlane < 5)
            {
                iLastPlane = iPlane;
                continue;
            }

            if (m_bEnablePixelLighting)
            {
                RedRenderer::SetLightingState(
                    *RedLight::GetLightingState(patch.pPrim->m_bbox, 4, true, true, false));
            }

            RedRenderer::pcRenderPrimitive(patch.pPrim,
                                           patch.pShader2,
                                           gMatrixIdentity,
                                           RedColor::WHITE,
                                           uiFlags | 0x1000000, 0, 0, 0);
        }
    }
}

// FUNCTION: SWBF2 0x006d5da0
void RedTerrain::SetFarTerrainMaxDistance(float fDist)
{
    _TerrainRenderable.SetFarTerrainMaxDistance(fDist);
}

// FUNCTION: SWBF2 0x006d5dc0
void RedTerrain::SetFarTerrainTexture(unsigned int uiHash, float fA, unsigned int uiB, float fC)
{
    _TerrainRenderable.SetFarTerrainTexture(uiHash, fA, uiB, fC);
}

// FUNCTION: SWBF2 0x006d5df0
void TerrainRenderable::SetFarTerrainTexture(unsigned int uiHash, float fA, unsigned int uiB, float fC)
{
    bool bEnableDetail = uiB != 0;
    m_bEnableFarDetail = bEnableDetail;
}

// FUNCTION: SWBF2 0x006d5f10
int TerrainRenderable::_CalcPatchX(float fX)
{
    return (int)((RedTerrain::_fTerrainCenterX + fX) * RedTerrain::_fPointsPerMeter) >>
           RedTerrain::_iPatchPointsPerDimensionLog2;
}

// FUNCTION: SWBF2 0x006d5f40
int TerrainRenderable::_CalcPatchZ(float fZ)
{
    return (int)((RedTerrain::_fTerrainCenterZ + fZ) * RedTerrain::_fPointsPerMeter) >>
           RedTerrain::_iPatchPointsPerDimensionLog2;
}

// FUNCTION: SWBF2 0x006d5f70
void TerrainRenderable::_InitPixelLighting(bool bEnable)
{
    m_bEnablePixelLighting = bEnable;
    if (m_bBumpTextureAvailable && m_bEnableBumpMapping)
    {
        float fScale = m_fBumpLuminosityScale * RedTerrain::_fPointsPerMeter;
        PblVector4 vScale1 = { 0.0f, 0.0f, fScale, 0.0f };
        PblVector4 vScale0 = { fScale, 0.0f, 0.0f, 0.0f };
        pcTerrainShader2::_InitBumpLuminosityPixelLighting(0x785887DA /* "attenuation_volume" */, m_uiBumpLuminosityTextureHash,
                                                           vScale0, vScale1, m_fStaticBumpFactor);
    }
    else
    {
        pcTerrainShader2::_InitPixelLighting(0x785887DA /* "attenuation_volume" */, 0x63DD533C /* "cube_normalizationmap" */);
    }

    if (!m_pPrePixelLightingShader2)
    {
        unsigned int uiFlags = RedRenderer::pcGetGeometryMode() == GEOMETRYMODE_COMPRESSED ? 0x5122 : 0x122;
        m_pPrePixelLightingShader2 = (pcTerrainShader2*)pcRedShader::Create(
            PblHash("Terrain2"), uiFlags, 0, 0, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
    }
}

// FUNCTION: SWBF2 0x006d60c0
void RedTerrain::_ReadPatchInfo(PblFileChunk& chunk)
{
    _TerrainRenderable.Read(chunk);
}

// FUNCTION: SWBF2 0x006d6440
void TerrainRenderable::_Reset()
{
    Deinit();
    m_fDetailMaxDistance = 32.0f;
    m_bEnablePixelLighting = false;
    m_bEnableFarDetail = false;
    m_eQuality = (QualityT)-1;
}

// FUNCTION: SWBF2 0x006d3990
void TerrainRenderable::Read(PblFileChunk& chunk)
{
    _Reset();
    pcTerrainShader2::_InitMaps((float)RedTerrain::_iPointsPerDimension * RedTerrain::_fMetersPerPoint);

    m_aPatches = new Patch[RedTerrain::_iNumPatches]();
    RedTerrain::AdjustTerrainMemoryUsage(RedTerrain::_iNumPatches * sizeof(Patch));

    for (int i = 0; i < RedTerrain::_iNumLayers; ++i)
    {
        float s = 1.0f / RedTerrain::_fLayerMetersPerTexture[i];
        switch (RedTerrain::_uiLayerTextureOrientation[i])
        {
        case 1:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(s, 0.0f, 0.0f, 0.0f),
                                         PblVector4(0.0f, s, 0.0f, 0.0f));
            break;
        case 2:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, s, 0.0f, 0.0f),
                                         PblVector4(0.0f, 0.0f, s, 0.0f));
            break;
        case 3:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, 0.0f, s, 0.0f),
                                         PblVector4(s, 0.0f, 0.0f, 0.0f));
            break;
        case 4:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, s, 0.0f, 0.0f),
                                         PblVector4(s, 0.0f, 0.0f, 0.0f));
            break;
        case 5:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, 0.0f, s, 0.0f),
                                         PblVector4(0.0f, s, 0.0f, 0.0f));
            break;
        case 6:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(-s, 0.0f, 0.0f, 0.0f),
                                         PblVector4(0.0f, 0.0f, s, 0.0f));
            break;
        case 7:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(-s, 0.0f, 0.0f, 0.0f),
                                         PblVector4(0.0f, s, 0.0f, 0.0f));
            break;
        case 8:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, -s, 0.0f, 0.0f),
                                         PblVector4(0.0f, 0.0f, s, 0.0f));
            break;
        case 9:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, 0.0f, -s, 0.0f),
                                         PblVector4(s, 0.0f, 0.0f, 0.0f));
            break;
        case 10:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, -s, 0.0f, 0.0f),
                                         PblVector4(s, 0.0f, 0.0f, 0.0f));
            break;
        case 11:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(0.0f, 0.0f, -s, 0.0f),
                                         PblVector4(0.0f, s, 0.0f, 0.0f));
            break;
        default:
            pcTerrainShader2::_InitLayer(i, RedTerrain::_uiLayerTextureHash[i], PblVector4(s, 0.0f, 0.0f, 0.0f),
                                         PblVector4(0.0f, 0.0f, s, 0.0f));
            break;
        }
    }

    m_fDetailMaxDistance = (float)RedTerrain::_iPatchPointsPerDimension * RedTerrain::_fMetersPerPoint;
    if (m_fDetailMaxDistance > 48.0f)
    {
        m_fDetailMaxDistance = 48.0f;
    }
    else if (m_fDetailMaxDistance < 16.0f)
    {
        m_fDetailMaxDistance = 16.0f;
    }
    pcTerrainShader2::_InitDetail(RedTerrain::_uiDetailTextureHash,
                                  PblVector4(RedTerrain::_fPointsPerMeter, 0.0f, 0.0f, 0.0f),
                                  PblVector4(0.0f, 0.0f, RedTerrain::_fPointsPerMeter, 0.0f), m_fDetailMaxDistance);

    int iPatch = 0;
    unsigned int uiDefaultStartIndex = 0;
    unsigned int uiDefaultNumIndices = 0;
    const char* pcRefusal = 0;

    while (!pcRefusal && !chunk.IsDone())
    {
        PblFileChunk child = chunk.ReadNextChild();

        switch (child._iId)
        {
        case CHUNK_ID('C', 'O', 'M', 'N'):
        {
            while (!child.IsDone())
            {
                PblFileChunk leaf = child.ReadNextChild();
                if (leaf._iId == CHUNK_ID('I', 'B', 'U', 'F'))
                {
                    uiDefaultNumIndices = leaf.Read32();
                    m_pIBDefault = pcRedIndexBuffer::Create(uiDefaultNumIndices, true, true);
                    leaf.ReadData(m_pIBDefault->Lock(uiDefaultNumIndices, uiDefaultStartIndex),
                                  uiDefaultNumIndices * sizeof(unsigned short));
                    m_pIBDefault->Unlock();
                }
            }
            break;
        }
        case CHUNK_ID('P', 'T', 'C', 'H'):
        {
            if (iPatch >= RedTerrain::_iNumPatches)
            {
                pcRefusal = "more patches than the terrain has";
                break;
            }

            unsigned int auiLayer[4] = { 0, 0, 0, 0 };
            unsigned int uiFormat = 0;
            unsigned int uiNumVertices = 0;
            unsigned int uiStartVertex = 0;
            pcRedVertexBuffer* pVB = 0;
            unsigned int uiNumIndices = 0;
            pcRedIndexBuffer* pIB = 0;
            unsigned int uiStartIndex = 0;
            unsigned int uiNumLayers = 0;
            bool bInfo = false;
            int iNumVB = 0;
            int iNumUncompressedVB = 0;
            int iHeightShift = 0;
            Patch& patch = m_aPatches[iPatch];

            while (!pcRefusal && !child.IsDone())
            {
                PblFileChunk leaf = child.ReadNextChild();
                switch (leaf._iId)
                {
                case CHUNK_ID('I', 'N', 'F', 'O'):
                {
                    uiNumLayers = leaf.Read8();
                    if (uiNumLayers > sizeof(auiLayer) / sizeof(auiLayer[0]))
                    {
                        pcRefusal = "patch with more than 4 layers";
                        break;
                    }
                    for (unsigned char j = 0; j < uiNumLayers; ++j)
                    {
                        unsigned char uiLayer = leaf.Read8();
                        if (uiLayer < 16)
                        {
                            auiLayer[j] = uiLayer;
                        }
                    }
                    bInfo = true;
                    RedTerrain::AdjustTerrainMemoryUsage(sizeof(pcRedPrimitive));
                    patch.iHeightMin = leaf.Read16();
                    patch.iHeightMax = leaf.Read16();
                    iHeightShift = leaf.Read16();
                    break;
                }
                case CHUNK_ID('V', 'B', 'U', 'F'):
                {
                    unsigned int uiLeafVertices = leaf.Read32();
                    unsigned int uiVertexSize = leaf.Read32();
                    unsigned int uiLeafFormat = leaf.Read32();
                    bool bUncompressed = (uiLeafFormat & 0xF000) == 0;
                    if (bUncompressed)
                    {
                        ++iNumUncompressedVB;
                    }
                    if ((RedRenderer::pcGetGeometryMode() == GEOMETRYMODE_UNCOMPRESSED) == bUncompressed)
                    {
                        if (iNumVB == 0)
                        {
                            uiNumVertices = uiLeafVertices;
                            uiFormat = uiLeafFormat;
                            if (uiNumVertices)
                            {
                                pVB = pcRedVertexBuffer::Create(uiNumVertices, uiVertexSize, true, true);
                                leaf.ReadData(pVB->Lock(uiNumVertices, uiStartVertex), uiNumVertices * uiVertexSize);
                                pVB->Unlock();
                            }
                        }
                        ++iNumVB;
                    }
                    break;
                }
                case CHUNK_ID('I', 'B', 'U', 'F'):
                {
                    if (iNumVB == iNumUncompressedVB)
                    {
                        if (iNumVB == 0)
                        {
                            pcRefusal = "index buffer before its vertex buffer";
                            break;
                        }
                        if (iNumVB == 1)
                        {
                            if (pIB)
                            {
                                pcRefusal = "two index buffers for one vertex buffer";
                                break;
                            }
                            uiNumIndices = leaf.Read32();
                            if (uiNumIndices)
                            {
                                pIB = pcRedIndexBuffer::Create(uiNumIndices, true, true);
                                leaf.ReadData(pIB->Lock(uiNumIndices, uiStartIndex),
                                              uiNumIndices * sizeof(unsigned short));
                                pIB->Unlock();
                            }
                        }
                    }
                    break;
                }
                }
            }

            const unsigned int uiStripIndices = pIB ? uiNumIndices : uiDefaultNumIndices;
            if (!pcRefusal && bInfo && pVB && uiStripIndices < 3)
            {
                pcRefusal = "patch strip with fewer than 3 indices";
            }
            if (!pcRefusal && bInfo && pVB)
            {
                float fSize = (float)RedTerrain::_iPatchPointsPerDimension * RedTerrain::_fMetersPerPoint;
                float fX = RedTerrain::_CalcWorldPosX(
                    (iPatch & RedTerrain::_iPatchesPerDimensionMask) * RedTerrain::_iPatchPointsPerDimension);
                float fZ = RedTerrain::_CalcWorldPosZ(
                    (iPatch >> RedTerrain::_iPatchesPerDimensionLog2) * RedTerrain::_iPatchPointsPerDimension);
                float fHeightMin = (float)patch.iHeightMin;
                PblVector3 vMin(fX, fHeightMin * RedTerrain::_fHeightScale, fZ);
                PblVector3 vMax(vMin.x + fSize,
                                (65535.0f / (float)(1 << iHeightShift) + fHeightMin) * RedTerrain::_fHeightScale,
                                vMin.z + fSize);
                PblBox box(vMin, vMax);

                patch.pPrim = pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, uiStripIndices - 2, uiFormat, uiNumVertices,
                                                     uiStartVertex, pVB, pIB ? uiStartIndex : uiDefaultStartIndex,
                                                     pIB ? pIB : m_pIBDefault);
                patch.pPrim->SetBoundingBox(box);
                patch.pShader2 = (pcTerrainShader2*)pcRedShader::Create(
                    PblHash("Terrain2"), uiFormat, auiLayer, uiNumLayers, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
            }
            if (pVB)
            {
                pVB->Release();
            }
            if (pIB)
            {
                pIB->Release();
            }
            if (!pcRefusal)
            {
                ++iPatch;
            }
            break;
        }
        }
    }

    if (pcRefusal)
    {
        LOG(LogRender, Warning, "Terrain refused at patch %d: %s", iPatch, pcRefusal);
        Deinit();
    }
}
