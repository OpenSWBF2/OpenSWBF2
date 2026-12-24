#include "pcRedSegment.h"
#include "pcRedShader.h"
#include "pcRedPrimitive.h"
#include "pcRedVertexFormat.h"
#include "pcRedRenderer.h"

#include "PebbleFL/Common/PblRef.h"

#include "RedEngineFL/Memory/engineAlloc.h"
#include <string.h>
#include "PebbleFL/pc/pcD3dxMath.h"
#include "pcRedVertexBuffer.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "RedEngineFL/Graphics/RedSegment.h"
#include "RedEngineFL/Graphics/RedModel.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblFile.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "pcRedIndexBuffer.h"


// FUNCTION: SWBF2 0x00717b50
RedShadingState* pcShaderSegment::CreateShadingState() const
{
    if (m_pShader)
    {
        return m_pShader->CreateShadingState();
    }
    return 0;
}

// FUNCTION: SWBF2 0x00717b80
void pcShaderSegment::Free()
{
    if (m_pPrimitive)
    {
        PblRef* p = (PblRef*)m_pPrimitive;
        p->Release();
        m_pPrimitive = 0;
    }
    if (m_pShader)
    {
        PblRef* p = (PblRef*)m_pShader;
        p->Release();
        m_pShader = 0;
    }
}

// FUNCTION: SWBF2 0x00717ca0
unsigned int pcShaderSegment::GetRenderTypeHash() const
{
    return m_pShader->GetRenderTypeHash();
}

// FUNCTION: SWBF2 0x00717cd0
bool pcShaderSegment::IsLit() const
{
    return (m_uiSegmentRenderFlags & 0x10) == 0;
}

// FUNCTION: SWBF2 0x00717d00
bool pcShaderSegment::IsTransparent() const
{
    if (m_pShader && m_pShader->IsTransparent())
    {
        return true;
    }
    return false;
}

// FUNCTION: SWBF2 0x00717d50
bool pcShaderSegment::IsVertexLit() const
{
    if (m_pPrimitive &&
        (m_pPrimitive->m_vertexFormat->m_uiVertexBufferRVF & 0x100))
    {
        return true;
    }
    return false;
}

// FUNCTION: SWBF2 0x00718890
void pcShaderSegment::Render(const PblMatrix* pWorld, const PblMatrix* pBoneMatrices,
                             int iNumBones, unsigned int uiFlags, const RedColor& color,
                             RedShadingState* pState)
{
    uiFlags |= m_uiSegmentRenderFlags;
    if (m_uiNumBones > 0)
    {
        RedRenderer::pcRenderPrimitive(m_pPrimitive, m_pShader, *pWorld, color, uiFlags,
                                       pBoneMatrices, iNumBones, pState);
    }
    else
    {
        RedRenderer::pcRenderPrimitive(m_pPrimitive, m_pShader, *pWorld, color, uiFlags,
                                       0, 0, pState);
    }
}

unsigned int pcShaderSegment::GetNumVertices() const
{
    return m_pPrimitive ? m_pPrimitive->m_numVertices : 0;
}

bool pcShaderSegment::ReadSkinVertices(PblVector3* pvPos, unsigned char* pucBone) const
{
    const pcRedPrimitive* pPrim = m_pPrimitive;
    const pcRedVertexBuffer* pBuffer = pPrim ? pPrim->m_vertexBuffer : 0;
    if (!pBuffer || !pBuffer->m_buffer || !pPrim->m_vertexFormat || !pPrim->m_numVertices)
    {
        return false;
    }
    const unsigned int uiBufRVF = pPrim->m_vertexFormat->m_uiVertexBufferRVF;
    const unsigned int uiInRVF = pPrim->m_vertexFormat->m_uiVertexInputRVF;
    const unsigned int uiSize = pBuffer->m_vertexSize;
    const unsigned int uiCount = pPrim->m_numVertices;
    const bool bCompressed = (uiBufRVF & 0x1000) != 0;
    const unsigned int uiInComponents = (uiInRVF & 3) + 1;
    unsigned int uiOffset = 0;
    if (uiBufRVF & 3)
    {
        uiOffset = bCompressed ? (uiInComponents > 2 ? 8u : 4u) : ((uiBufRVF & 3) + 1) * 4u;
    }
    const unsigned int uiBufPosBytes = uiOffset;
    unsigned int uiPosBytes = !(uiBufRVF & 3) ? 0u
                              : bCompressed ? (uiInComponents > 2 ? 3u : 2u) * sizeof(short)
                              : uiInComponents > 1 ? (uiInComponents > 3 ? 3u : uiInComponents) * sizeof(float)
                              : 0u;
    uiPosBytes = uiPosBytes > uiBufPosBytes ? uiBufPosBytes : uiPosBytes;
    bool bIndices = false;
    unsigned int uiIndexOffset = 0;
    if (uiBufRVF & 0x1C)
    {
        const unsigned int uiBufWeights = (uiBufRVF >> 2) & 7;
        unsigned int uiInWeights = (uiInRVF >> 2) & 7;
        uiInWeights = uiInWeights > uiBufWeights ? uiBufWeights : uiInWeights;
        if (uiBufWeights > 1)
        {
            uiOffset += (uiBufRVF & 0x2000) ? 4u : uiBufWeights * 4u - 4u;
        }
        bIndices = uiInWeights != 0;
        uiIndexOffset = uiOffset;
        uiOffset += 4;
    }
    if (uiSize == 0 || uiSize < uiOffset || uiCount > 0xFFFFFFFFu / uiSize ||
        pPrim->m_startVertex > (0xFFFFFFFFu - uiCount * uiSize) / uiSize)
    {
        return false;
    }
    unsigned char* pucData = new unsigned char[uiCount * uiSize];
    if (RedGetBackend().ReadBuffer(pBuffer->m_buffer, pPrim->m_startVertex * uiSize, uiCount * uiSize, pucData) !=
        RED_OK)
    {
        delete[] pucData;
        return false;
    }
    const PblBox& kBox = pPrim->m_bbox;
    const PblVector3 vScale =
        bCompressed ? (kBox._vMax - kBox._vMin) * (1.0f / 65534.0f) : PblVector3(1.0f, 1.0f, 1.0f);
    const PblVector3 vCentre = bCompressed ? (kBox._vMin + kBox._vMax) * 0.5f : PblVector3(0.0f, 0.0f, 0.0f);
    for (unsigned int i = 0; i < uiCount; ++i)
    {
        const unsigned char* pucVertex = pucData + i * uiSize;
        float afPos[3] = { 0.0f, 0.0f, 0.0f };
        if (bCompressed)
        {
            short asPos[3] = { 0, 0, 0 };
            memcpy(asPos, pucVertex, uiPosBytes);
            afPos[0] = asPos[0];
            afPos[1] = asPos[1];
            afPos[2] = asPos[2];
        }
        else
        {
            memcpy(afPos, pucVertex, uiPosBytes);
        }
        pvPos[i] = PblVector3(afPos[0] * vScale.x + vCentre.x, afPos[1] * vScale.y + vCentre.y,
                              afPos[2] * vScale.z + vCentre.z);
        pucBone[i] = bIndices ? pucVertex[uiIndexOffset + 2] : 0;
    }
    delete[] pucData;
    return true;
}

static const float kInv255 = 1.0f / 255.0f;

static const PblMatrix& _GetSkinMatrix(unsigned int uiNumBones, const unsigned char* puiWeights,
                                       const unsigned char* puiIndices, const PblMatrix* pMatrices);

// FUNCTION: SWBF2 0x00717b60
RedShadingState* pcSoftwareSkinnedShaderSegment::CreateShadingState() const
{
    if (m_pShader)
    {
        return m_pShader->CreateShadingState();
    }
    return 0;
}

// FUNCTION: SWBF2 0x00717c00
void pcSoftwareSkinnedShaderSegment::Free()
{
    if (m_pVertexData)
    {
        delete[] m_pVertexData;
        m_pVertexData = 0;
    }
    if (m_puiSkinData)
    {
        delete[] m_puiSkinData;
        m_puiSkinData = 0;
    }
    if (m_pIndexBuffer)
    {
        PblRef* p = m_pIndexBuffer;
        p->Release();
        m_pIndexBuffer = 0;
    }
    if (m_pShader)
    {
        PblRef* p = (PblRef*)m_pShader;
        p->Release();
        m_pShader = 0;
    }
}

// FUNCTION: SWBF2 0x00717cb0
unsigned int pcSoftwareSkinnedShaderSegment::GetRenderTypeHash() const
{
    return m_pShader->GetRenderTypeHash();
}

// FUNCTION: SWBF2 0x00717ce0
bool pcSoftwareSkinnedShaderSegment::IsLit() const
{
    return (m_uiSegmentRenderFlags & 0x10) == 0;
}

// FUNCTION: SWBF2 0x00717d20
bool pcSoftwareSkinnedShaderSegment::IsTransparent() const
{
    if (m_pShader && m_pShader->IsTransparent())
    {
        return true;
    }
    return false;
}

// FUNCTION: SWBF2 0x00717d70
bool pcSoftwareSkinnedShaderSegment::IsVertexLit() const
{
    return (m_uiVertexFormat & 0x100) != 0;
}

// FUNCTION: SWBF2 0x007188d0
void pcSoftwareSkinnedShaderSegment::Render(const PblMatrix* pWorld,
                                            const PblMatrix* pBoneMatrices, int iNumBones,
                                            unsigned int uiFlags, const RedColor& color,
                                            RedShadingState* pState)
{
    uiFlags |= m_uiSegmentRenderFlags;
    pcRedPrimitive* model =
        _CreateSkinnedPrimitive(pBoneMatrices, iNumBones, m_uiSkinNumBones);
    RedRenderer::pcRenderPrimitive(model, m_pShader, *pWorld, color, uiFlags,
                                   pBoneMatrices, iNumBones, pState);
    PblRef* p = (PblRef*)model;
    p->Release();
}

// FUNCTION: SWBF2 0x00718960
pcRedPrimitive*
pcSoftwareSkinnedShaderSegment::_CreateSkinnedPrimitive(
    const PblMatrix* pBoneMatrices, int iNumBones, unsigned int count) const
{
    if (count > m_uiSkinNumBones)
    {
        count = m_uiSkinNumBones;
    }

    unsigned int stride = m_uiVertexSize >> 2;
    int normalOffset = 0;
    int tangentOffset = 0;
    int binormalOffset = 0;

    int offset;
    if (m_uiVertexFormat & 0x1000)
    {
        CompressedPos::s_vMin = m_bbox._vMin;
        PblVector3 extent =
            (m_bbox._vMax - m_bbox._vMin) * (1.0f / 65535.0f);
        CompressedPos::s_vScale = extent;
        PblVector3 inverse;
        inverse.x = 1.0f / extent.x;
        inverse.y = 1.0f / extent.y;
        inverse.z = 1.0f / extent.z;
        CompressedPos::s_vScaleInv = inverse;
        offset = 2;
    }
    else
    {
        offset = 3;
    }

    if (m_uiVertexFormat & 0x20)
    {
        normalOffset = offset;
        if (m_uiVertexFormat & 0x4000)
        {
            offset += 1;
        }
        else
        {
            offset += 3;
        }
    }
    if (m_uiVertexFormat & 0x40)
    {
        tangentOffset = offset;
        if (m_uiVertexFormat & 0x4000)
        {
            offset += 1;
        }
        else
        {
            offset += 3;
        }
        binormalOffset = offset;
    }

    unsigned int lockOffset = 0;
    pcRedVertexBuffer* buffer =
        pcRedVertexBuffer::Create(m_uiNumVertices, m_uiVertexSize, false, true);
    float* vertex = (float*)buffer->Lock(m_uiNumVertices, lockOffset);
    memcpy(vertex, m_pVertexData, m_uiNumVertices * stride * 4);

    const unsigned char* bones = m_puiSkinData;
    const unsigned char* weights = bones + count - 1;

    switch (m_uiVertexFormat & 0x5060)
    {
    case 0:
        for (unsigned int i = 0; i < m_uiNumVertices; ++i)
        {
            const PblMatrix& matrix = _GetSkinMatrix(
                m_uiSkinNumBones, bones, weights, pBoneMatrices);
            PblVector3* position = (PblVector3*)vertex;
            *position = matrix.ApplyTransform(*position);
            vertex += stride;
            bones += count * 2 - 1;
            weights += count * 2 - 1;
        }
        break;

    case 0x20:
        for (unsigned int i = 0; i < m_uiNumVertices; ++i)
        {
            const PblMatrix& matrix = _GetSkinMatrix(
                m_uiSkinNumBones, bones, weights, pBoneMatrices);
            PblVector3* position = (PblVector3*)vertex;
            PblVector3* normal =
                (PblVector3*)(vertex + normalOffset);
            *position = matrix.ApplyTransform(*position);
            *normal = matrix.ApplyRotation(*normal);
            vertex += stride;
            bones += count * 2 - 1;
            weights += count * 2 - 1;
        }
        break;

    case 0x60:
        for (unsigned int i = 0; i < m_uiNumVertices; ++i)
        {
            const PblMatrix& matrix = _GetSkinMatrix(
                m_uiSkinNumBones, bones, weights, pBoneMatrices);
            PblVector3* position = (PblVector3*)vertex;
            PblVector3* normal =
                (PblVector3*)(vertex + normalOffset);
            PblVector3* tangent =
                (PblVector3*)(vertex + tangentOffset);
            PblVector3* binormal =
                (PblVector3*)(vertex + binormalOffset);
            *position = matrix.ApplyTransform(*position);
            *normal = matrix.ApplyRotation(*normal);
            *tangent = matrix.ApplyRotation(*tangent);
            *binormal = matrix.ApplyRotation(*binormal);
            vertex += stride;
            bones += count * 2 - 1;
            weights += count * 2 - 1;
        }
        break;
    }

    buffer->Unlock();
    pcRedPrimitive* model = pcRedPrimitive::Create(
        (RedPrimitiveType)m_PrimType, m_uiPrimCount, m_uiVertexFormat,
        m_uiNumVertices, lockOffset, buffer, m_uiStartIndex,
        (pcRedIndexBuffer*)m_pIndexBuffer);
    model->m_bbox = m_bbox;

    PblRef* p = (PblRef*)buffer;
    p->Release();

    return model;
}

bool pcSoftwareSkinnedShaderSegment::GetSkinnedPosition(unsigned int uiVertex, const PblMatrix* pBoneMatrices,
                                                        PblVector3& rPos) const
{
    const unsigned int uiFormat = m_uiVertexFormat & 0x5060;
    if (uiVertex >= m_uiNumVertices || !m_pVertexData || !m_puiSkinData || !m_uiSkinNumBones ||
        (uiFormat != 0 && uiFormat != 0x20 && uiFormat != 0x60))
    {
        return false;
    }
    const unsigned char* pucWeights = m_puiSkinData + uiVertex * (m_uiSkinNumBones * 2 - 1);
    const unsigned char* pucIndices = pucWeights + m_uiSkinNumBones - 1;
    const PblVector3* pvPos = (const PblVector3*)(m_pVertexData + uiVertex * (m_uiVertexSize >> 2) * 4);
    rPos = _GetSkinMatrix(m_uiSkinNumBones, pucWeights, pucIndices, pBoneMatrices).ApplyTransform(*pvPos);
    return true;
}

// FUNCTION: SWBF2 0x00718da0
static const PblMatrix& _GetSkinMatrix(unsigned int uiNumBones, const unsigned char* puiWeights,
                                       const unsigned char* puiIndices, const PblMatrix* pMatrices)
{
    // GLOBAL: SWBF2 0x009cab40
    static PblMatrix s_mSkin = gMatrixIdentity;

    if (uiNumBones == 1 || puiWeights[0] == 0xFF)
    {
        return pMatrices[puiIndices[0]];
    }

    unsigned int i = 1;
    float fWeight = puiWeights[0] * kInv255;
    const PblMatrix* pBone = &pMatrices[puiIndices[0]];
    s_mSkin[0] = (*pBone)[0] * fWeight;
    s_mSkin[1] = (*pBone)[1] * fWeight;
    s_mSkin[2] = (*pBone)[2] * fWeight;
    s_mSkin[3] = (*pBone)[3] * fWeight;

    for (unsigned int uiTotal = puiWeights[0]; uiTotal < 0xFF; uiTotal += puiWeights[i++])
    {
        pBone = &pMatrices[puiIndices[i]];
        fWeight = puiWeights[i] * kInv255;
        if (i >= uiNumBones - 1)
        {
            const float fScale = (1.0f - fWeight) / (uiTotal * kInv255);
            s_mSkin[0] = s_mSkin[0] * fScale + (*pBone)[0] * fWeight;
            s_mSkin[1] = s_mSkin[1] * fScale + (*pBone)[1] * fWeight;
            s_mSkin[2] = s_mSkin[2] * fScale + (*pBone)[2] * fWeight;
            s_mSkin[3] = s_mSkin[3] * fScale + (*pBone)[3] * fWeight;
            break;
        }
        s_mSkin[0] += (*pBone)[0] * fWeight;
        s_mSkin[1] += (*pBone)[1] * fWeight;
        s_mSkin[2] += (*pBone)[2] * fWeight;
        s_mSkin[3] += (*pBone)[3] * fWeight;
    }
    return s_mSkin;
}

void __cdecl PblTraceP(const char* Format, ...);

static inline const PblBox& _GetModelBox(const RedModel* pModel)
{
    return pModel->_BoundingBox;
}

// FUNCTION: SWBF2 0x00717d80
RedSegment* __cdecl RedSegment::Read(PblFileChunk& chunk, const RedModel* pModel)
{
    float fSpecularPower = 10.0f;
    PblBox bbox = _GetModelBox(pModel);
    RedColor diffuse = RedColor::WHITE;
    RedColor specular = RedColor::BLACK;
    bool bHaveVertices = false;
    bool bSoftwareSkinned = false;
    unsigned int uiPrimType = 0;
    unsigned int uiNumVertices = 0;
    unsigned int uiPrimCount = 0;
    unsigned int uiStartVertex = 0;
    unsigned int uiStartIndex = 0;
    unsigned int uiNumIndices = 0;
    unsigned int uiVertexFormat = 0;
    unsigned int uiVertexSize = 0;
    pcRedVertexBuffer* pVertexBuffer = 0;
    pcRedIndexBuffer* pIndexBuffer = 0;
    unsigned int uiNumBones = 0;
    unsigned char* puiBoneIndexMap = 0;
    unsigned int uiBoneIndex = 0;
    void* pVertexData = 0;
    unsigned char* puiSkinData = 0;
    unsigned int uiSkinNumBones = 0;
    unsigned int uiRenderType = 0;
    unsigned int auiTextures[4] = { 0, 0, 0, 0 };
    unsigned int uiMaterialFlags = 0;
    unsigned int uiMaterialName = 0;
    RedShaderData shaderData = {};
    char acRenderType[256];
    char acName[256];

    const bool bForceFlags = pModel && pModel->_uiNameHash == 0x33B99965 /* "REP_LA_AT_Gunship" */;

    while (!chunk.IsDone())
    {
        PblFileChunk child = chunk.ReadNextChild();
        switch (child._iId)
        {
        case CHUNK_ID('M', 'T', 'R', 'L'):
        {
            uiMaterialFlags = child._pFile->Read32();
            if (bForceFlags && (uiMaterialFlags & 4))
            {
                uiMaterialFlags |= 0xC000;
            }
            unsigned int uiColor = child._pFile->Read32();
            diffuse.a = (unsigned char)(uiColor >> 24);
            diffuse.b = (unsigned char)(uiColor >> 16);
            diffuse.g = (unsigned char)(uiColor >> 8);
            diffuse.r = (unsigned char)uiColor;
            uiColor = child._pFile->Read32();
            specular.a = (unsigned char)(uiColor >> 24);
            specular.b = (unsigned char)(uiColor >> 16);
            specular.g = (unsigned char)(uiColor >> 8);
            specular.r = (unsigned char)uiColor;
            fSpecularPower = (float)child._pFile->Read32();
            shaderData.uiData0 = (unsigned char)child._pFile->Read32();
            shaderData.uiData1 = (unsigned char)child._pFile->Read32();
            child.ReadString(acName, 256);
            shaderData.attachedLightName = PblHash(acName);
            break;
        }
        case CHUNK_ID('R', 'T', 'Y', 'P'):
            child.ReadString(acRenderType, 256);
            uiRenderType = PblHash(acRenderType);
            break;
        case CHUNK_ID('T', 'N', 'A', 'M'):
        {
            unsigned int uiIndex = child._pFile->Read32();
            child.ReadString(acName, 256);
            if (uiIndex <= 3)
            {
                auiTextures[uiIndex] = PblHash(acName);
            }
            else
            {
                PblTraceP("ERROR: Model has out of range texture index [%d]!\n", uiIndex);
            }
            break;
        }
        case CHUNK_ID('V', 'D', 'A', 'T'):
        {
            unsigned int uiCount = child._pFile->Read32();
            unsigned int uiSize = child._pFile->Read32();
            unsigned int uiFormat = child._pFile->Read32();
            if (!bHaveVertices &&
                (!(uiFormat & 0xF000) ||
                 RedRenderer::pcGetGeometryMode() == GEOMETRYMODE_COMPRESSED))
            {
                uiVertexSize = uiSize;
                uiVertexFormat = uiFormat;
                bSoftwareSkinned = true;
                bHaveVertices = true;
                pVertexData = new unsigned char[uiCount * uiSize];
                child._pFile->ReadData(pVertexData, uiCount * uiSize);
            }
            break;
        }
        case CHUNK_ID('V', 'B', 'U', 'F'):
        {
            unsigned int uiCount = child._pFile->Read32();
            unsigned int uiSize = child._pFile->Read32();
            unsigned int uiFormat = child._pFile->Read32();
            if ((uiFormat & 0x1C) &&
                RedRenderer::pcGetRenderCaps().skinning == SKINNING_SOFTWARE)
            {
                break;
            }
            if (uiFormat & 0xF000)
            {
                if (RedRenderer::pcGetRenderCaps().geometry == GEOMETRYMODE_COMPRESSED)
                {
                    uiVertexSize = uiSize;
                    uiVertexFormat = uiFormat;
                    bHaveVertices = true;
                    pVertexBuffer = pcRedVertexBuffer::Create(
                        uiCount, uiSize, true, RedModel::pcGetShareBufferEnable());
                    void* pData = pVertexBuffer->Lock(uiCount, uiStartVertex);
                    child._pFile->ReadData(pData, uiCount * uiSize);
                    pVertexBuffer->Unlock();
                }
            }
            else if (!bHaveVertices)
            {
                uiVertexSize = uiSize;
                uiVertexFormat = uiFormat;
                bHaveVertices = true;
                pVertexBuffer = pcRedVertexBuffer::Create(
                    uiCount, uiSize, true, RedModel::pcGetShareBufferEnable());
                void* pData = pVertexBuffer->Lock(uiCount, uiStartVertex);
                child._pFile->ReadData(pData, uiCount * uiSize);
                pVertexBuffer->Unlock();
            }
            break;
        }
        case CHUNK_ID('I', 'B', 'U', 'F'):
        {
            uiNumIndices = child._pFile->Read32();
            pIndexBuffer = pcRedIndexBuffer::Create(
                uiNumIndices, true, RedModel::pcGetShareBufferEnable());
            void* pData = pIndexBuffer->Lock(uiNumIndices, uiStartIndex);
            child._pFile->ReadData(pData, uiNumIndices * 2);
            pIndexBuffer->Unlock();
            break;
        }
        case CHUNK_ID('I', 'N', 'F', 'O'):
            uiPrimType = child._pFile->Read32();
            uiNumVertices = child._pFile->Read32();
            uiPrimCount = child._pFile->Read32();
            break;
        case CHUNK_ID('S', 'K', 'I', 'N'):
        {
            unsigned int uiCount = child._pFile->Read32();
            uiSkinNumBones = child._pFile->Read32();
            if (bSoftwareSkinned)
            {
                const unsigned int uiSize = uiCount * (uiSkinNumBones * 2 - 1);
                puiSkinData = new unsigned char[uiSize];
                child._pFile->ReadData(puiSkinData, uiSize);
            }
            break;
        }
        case CHUNK_ID('B', 'M', 'A', 'P'):
            uiNumBones = child._pFile->Read32();
            if (uiNumBones)
            {
                puiBoneIndexMap = new unsigned char[uiNumBones];
                child._pFile->ReadData(puiBoneIndexMap, uiNumBones);
            }
            break;
        case CHUNK_ID('B', 'N', 'A', 'M'):
            child.ReadString(acName, 256);
            uiBoneIndex = pModel->GetBoneIndex(acName);
            break;
        case CHUNK_ID('M', 'N', 'A', 'M'):
            child.ReadString(acName, 256);
            uiMaterialName = PblHash(acName);
            break;
        case CHUNK_ID('B', 'B', 'O', 'X'):
        {
            const float fMinX = child._pFile->ReadFloat();
            const float fMinY = child._pFile->ReadFloat();
            const float fMinZ = child._pFile->ReadFloat();
            const float fMaxX = child._pFile->ReadFloat();
            bbox._vMin = PblVector3(fMinX, fMinY, fMinZ);
            bbox._vMax.x = fMaxX;
            bbox._vMax.y = child._pFile->ReadFloat();
            bbox._vMax.z = child._pFile->ReadFloat();
            break;
        }
        }
    }

    unsigned int uiRenderFlags = 0;
    if (uiMaterialFlags & 0x1000)
    {
        uiRenderFlags = 0x8000000;
    }
    else if (uiMaterialFlags & 0x2000)
    {
        uiRenderFlags = 0x10000000;
    }
    if (!(uiMaterialFlags & 1))
    {
        uiRenderFlags |= 0x10;
    }

    pcRedShader::Create(uiRenderType, uiVertexFormat, auiTextures, 4,
                        uiMaterialFlags, diffuse, specular, fSpecularPower);
    pcRedShader* pShader =
        pcRedShader::Create(uiRenderType, uiVertexFormat, auiTextures, 4,
                            uiMaterialFlags, diffuse, specular, 32.0f);
    if (!pShader)
    {
        pShader = pcRedShader::Create(0xE68B9C52 /* "normal" */, uiVertexFormat, auiTextures, 4,
                                      uiMaterialFlags, RedColor::WHITE,
                                      RedColor::BLACK, 32.0f);
    }
    pShader->SetData(shaderData);

    if (pVertexData && puiSkinData)
    {
        pcSoftwareSkinnedShaderSegment* pSegment = new pcSoftwareSkinnedShaderSegment;
        pSegment->m_uiMaterialNameHash = uiMaterialName;
        pSegment->m_uiBoneIndex = uiBoneIndex;
        pSegment->m_uiNumBones = uiNumBones;
        pSegment->m_puiBoneIndexMap = puiBoneIndexMap;
        pSegment->m_pVertexData = (unsigned char*)pVertexData;
        pSegment->m_puiSkinData = puiSkinData;
        pSegment->m_uiVertexSize = uiVertexSize;
        pSegment->m_uiSkinNumBones = uiSkinNumBones;
        pSegment->m_pIndexBuffer = (PblRef*)pIndexBuffer;
        pSegment->mBox = bbox;
        pSegment->m_PrimType = uiPrimType;
        pSegment->m_uiStartIndex = uiStartIndex;
        pSegment->m_uiPrimCount = uiPrimCount;
        pSegment->m_uiNumVertices = uiNumVertices;
        pSegment->m_uiNumIndices = uiNumIndices;
        pSegment->m_uiVertexFormat = uiVertexFormat;
        memcpy(&pSegment->m_bbox, &_GetModelBox(pModel), sizeof(PblBox));
        pSegment->m_uiSegmentRenderFlags = uiRenderFlags;
        pSegment->m_pShader = pShader;
        return pSegment;
    }

    pcShaderSegment* pSegment = new pcShaderSegment;
    pSegment->m_uiMaterialNameHash = uiMaterialName;
    pSegment->m_uiBoneIndex = uiBoneIndex;
    pSegment->m_uiNumBones = uiNumBones;
    pSegment->m_puiBoneIndexMap = puiBoneIndexMap;
    pSegment->mBox = bbox;
    pcRedPrimitive* pPrimitive = pcRedPrimitive::Create(
        (RedPrimitiveType)uiPrimType, uiPrimCount, uiVertexFormat, uiNumVertices,
        uiStartVertex, pVertexBuffer, uiStartIndex, pIndexBuffer);
    pSegment->m_pPrimitive = pPrimitive;
    pPrimitive->m_bbox = _GetModelBox(pModel);
    pVertexBuffer->Release();
    if (pIndexBuffer)
    {
        pIndexBuffer->Release();
    }
    pSegment->m_uiSegmentRenderFlags = uiRenderFlags;
    pSegment->m_pShader = pShader;
    return pSegment;
}

