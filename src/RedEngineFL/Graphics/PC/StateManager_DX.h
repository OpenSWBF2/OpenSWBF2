#pragma once

#ifndef SWBF2_GRAPHICS_PC_STATEMANAGER_DX_H
#define SWBF2_GRAPHICS_PC_STATEMANAGER_DX_H

#include <d3d9.h>
#include "PebbleFL/pc/pcD3dxMath.h"
#include <new>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "pcRedBackend.h"
#include "pcRenderTier.h"
#include "pcShaderFlush.h"
#include "pcShaderVariant.h"
#include "pcClearClip.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Util/ext/Globals.h"
#include "RedEngineFL/Util/ext/basevector.h"
#include "RedEngineFL/Util/ext/types.h"

namespace util
{

template <class ELEM, class KEY>
struct TKeyPair_
{
    TKeyPair_() : key_(0) {}
    TKeyPair_(ELEM const& elem, KEY key) : elem_(elem), key_(key) {}

    bool operator>=(TKeyPair_ const& rOther) const { return key_ >= rOther.key_; }

    ELEM elem_;
    KEY key_;
};

}

namespace dx
{

class NVStateID
{
public:
    NVStateID() : m_Type(0), m_dwValue0(0), m_dwValue1(0) {}

    NVStateID(unsigned long type, unsigned long value0, unsigned long value1)
        : m_Type(type), m_dwValue0(value0), m_dwValue1(value1) {}

    unsigned long m_Type;
    union
    {
        unsigned long m_FVF;
        unsigned long m_dwValue0;
        unsigned long m_dwStage;
        _D3DRENDERSTATETYPE m_RenderStateType;
        _D3DTRANSFORMSTATETYPE m_TransformStateType;
    };
    union
    {
        unsigned long m_dwValue1;
        _D3DTEXTURESTAGESTATETYPE m_TextureStageStateType;
        _D3DSAMPLERSTATETYPE m_SamplerStateType;
    };
};

class NVStreamData
{
public:
    NVStreamData() : m_pStreamData(0), m_Offset(0), m_Stride(0) {}

    RedGpuVertexBuffer* m_pStreamData;
    unsigned int m_Offset;
    unsigned int m_Stride;
};

class NVIndexData
{
public:
    NVIndexData() : m_pIndexData(0), m_BaseVertexIndex(0) {}

    void* m_pIndexData;
    unsigned int m_BaseVertexIndex;
};

class StateManagerState
{
public:

    StateManagerState();

    void ResetState();

    void CaptureDeviceState(RedBackend* pBackend);

    bool m_ValidRenderStates[256];
    unsigned long m_RenderStates[256];
    bool m_ValidTextureStates[128];

    unsigned long m_TextureStates[8][128];
    bool m_ValidSamplerStates[128];
    unsigned long m_SamplerStates[16][128];
    D3DXVECTOR4 m_VertexShaderConstants[1024];
    D3DXVECTOR4 m_PixelShaderConstants[1024];
    RedGpuBaseTexture* m_Textures[8];
    unsigned long m_FVF;
    RedGpuPixelShader* m_PixelShader;
    RedGpuVertexShader* m_VertexShader;
    RedGpuDecl* m_VertexShaderDecl;
    D3DXMATRIX m_Matrices[300];
    _D3DMATERIAL9 m_D3DMaterial;
    NVStreamData m_StreamData[16];
    NVIndexData m_IndexData;
};

// VTABLE: SWBF2 0x007857d0
class StateManager_DX
{
public:

    StateManager_DX(RedBackend* pBackend);

    virtual ~StateManager_DX();

    // SYNTHETIC: SWBF2 0x00715e10
    // dx::StateManager_DX::`scalar deleting destructor'

    static void ClearInstance();

    static void CreateInstance(RedBackend* pBackend);

    static StateManager_DX& GetInstance();

    static bool HasInstance();

    void ResetAndCaptureStates();

    void SetTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX* pMatrix);

    void SetIndices(RedGpuIndexBuffer* pIndexData);
    void SetPixelShader(RedGpuPixelShader* pShader);
    void SetSamplerState(unsigned long ulSampler, D3DSAMPLERSTATETYPE eType,
                         unsigned long ulValue);
    void SetStreamSource(unsigned int uiStream, RedGpuVertexBuffer* pStreamData,
                         unsigned int uiOffset, unsigned int uiStride);
    bool SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture);
    void SetTextureStageState(unsigned long ulStage, D3DTEXTURESTAGESTATETYPE eType,
                              unsigned long ulValue);
    void SetVertexShader(RedGpuVertexShader* pShader);

    void FlushState();
    void FlushStateEx_();
    void FlushShaderState_();
    void SelectPixelVariant_();
    void FlushClearViewport_();

    void HoldViewport(const D3DVIEWPORT9& rViewport)
    {
        m_HeldViewport = rViewport;
    }

    void SetTextureType(unsigned long ulStage, unsigned int uiType)
    {
        if (ulStage < pcShaderVariant::NUM_STAGES)
        {
            m_uiTextureTypes = pcShaderVariant::WithStage(m_uiTextureTypes, ulStage, uiType);
        }
    }
    unsigned int GetTextureTypes() const
    {
        return m_uiTextureTypes;
    }

    void SetHlslPrograms(bool bHlsl)
    {
        m_bHlslPrograms = bHlsl;
    }
    bool GetHlslPrograms() const
    {
        return m_bHlslPrograms;
    }

    void SetAnisotropy(unsigned int uiLevel, unsigned int uiTypes)
    {
        if (uiLevel == m_uiAnisotropy && uiTypes == m_uiAnisotropicTypes)
        {
            return;
        }
        m_uiAnisotropy = uiLevel;
        m_uiAnisotropicTypes = uiTypes;
        m_uiFilterDirty = 0xFFFF;
        m_uiPromotedLogged = 0;
    }
    void SetPretransformed(bool bPretransformed)
    {
        if (bPretransformed == m_bPretransformed)
        {
            return;
        }
        m_bPretransformed = bPretransformed;
        m_uiFilterDirty = 0xFFFF;
    }
    void RefreshTextureLevels_();
    void FlushFilters_();

    long DrawPrimitive(RedPrimitiveType PrimitiveType, unsigned int StartVertex,
                       unsigned int PrimitiveCount)
    {
        FlushState();
        return m_pBackend->DrawPrimitive(PrimitiveType, StartVertex, PrimitiveCount);
    }
    long DrawIndexedPrimitive(RedPrimitiveType Type, unsigned int BaseVertexIndex,
                              unsigned int MinVertexIndex, unsigned int NumVertices,
                              unsigned int startIndex, unsigned int primCount)
    {
        FlushState();
        return m_pBackend->DrawIndexedPrimitive(Type, BaseVertexIndex, MinVertexIndex, NumVertices,
                                                startIndex, primCount);
    }

    HRESULT SetPixelShaderConstantF(UINT StartRegister, const float* pConstantData,
                                    UINT Vector4fCount)
    {
        if (StartRegister < pcShaderFlush::FIRST_CONSTANT + pcShaderFlush::NUM_CONSTANTS &&
            StartRegister + Vector4fCount > pcShaderFlush::FIRST_CONSTANT)
        {
            m_bShaderConstantsValid = false;
        }
        return m_pBackend->SetPixelShaderConstantF(StartRegister, pConstantData, Vector4fCount);
    }
    HRESULT SetVertexShaderConstantF(UINT StartRegister, const float* pConstantData,
                                     UINT Vector4fCount)
    {
        return m_pBackend->SetVertexShaderConstantF(StartRegister, pConstantData, Vector4fCount);
    }
    HRESULT SetVertexDeclaration(RedGpuDecl* pDecl)
    {
        return m_pBackend->SetVertexDeclaration(pDecl);
    }
    HRESULT SetViewport(const D3DVIEWPORT9* pViewport)
    {
        return m_pBackend->SetViewport(reinterpret_cast<const RedGpuViewport*>(pViewport));
    }
    HRESULT SetRenderTarget(DWORD RenderTargetIndex, RedGpuSurface* pRenderTarget)
    {
        return m_pBackend->SetRenderTarget(RenderTargetIndex, pRenderTarget);
    }
    HRESULT SetDepthStencilSurface(RedGpuSurface* pNewZStencil)
    {
        return m_pBackend->SetDepthStencilSurface(pNewZStencil);
    }
    HRESULT GetRenderTarget(DWORD RenderTargetIndex, RedGpuSurface** ppRenderTarget)
    {
        return m_pBackend->GetRenderTarget(RenderTargetIndex, ppRenderTarget);
    }
    HRESULT GetDepthStencilSurface(RedGpuSurface** ppZStencilSurface)
    {
        return m_pBackend->GetDepthStencilSurface(ppZStencilSurface);
    }
    HRESULT GetBackBuffer(UINT iSwapChain, UINT iBackBuffer, D3DBACKBUFFER_TYPE Type,
                          RedGpuSurface** ppBackBuffer)
    {
        return m_pBackend->GetBackBuffer(iSwapChain, iBackBuffer, Type, ppBackBuffer);
    }
    HRESULT StretchRect(RedGpuSurface* pSourceSurface, const RECT* pSourceRect,
                        RedGpuSurface* pDestSurface, const RECT* pDestRect,
                        D3DTEXTUREFILTERTYPE Filter)
    {
        const RedGpuRect* pSource = reinterpret_cast<const RedGpuRect*>(pSourceRect);
        const RedGpuRect* pDest = reinterpret_cast<const RedGpuRect*>(pDestRect);
        return m_pBackend->StretchRect(pSourceSurface, pSource, pDestSurface, pDest, Filter);
    }
    HRESULT ColorFill(RedGpuSurface* pSurface, const RECT* pRect, D3DCOLOR color)
    {
        return m_pBackend->ColorFill(pSurface, reinterpret_cast<const RedGpuRect*>(pRect), color);
    }
    HRESULT CreateQuery(D3DQUERYTYPE Type, RedGpuQuery** ppQuery)
    {
        return m_pBackend->CreateQuery(Type, ppQuery);
    }
    HRESULT IssueQuery(RedGpuQuery* pQuery, DWORD dwIssueFlags)
    {
        return m_pBackend->Issue(pQuery, dwIssueFlags);
    }
    HRESULT GetOcclusionCount(RedGpuQuery* pQuery, unsigned int& ruiCount, bool bFlush)
    {
        return m_pBackend->GetOcclusionCount(pQuery, ruiCount, bFlush);
    }
    HRESULT IsEventDone(RedGpuQuery* pQuery, bool bFlush)
    {
        return m_pBackend->IsEventDone(pQuery, bFlush);
    }
    HRESULT DirectSetRenderState(D3DRENDERSTATETYPE State, DWORD Value)
    {
        return m_pBackend->SetRenderState(State, Value);
    }
    HRESULT DirectSetSamplerState(DWORD Sampler, D3DSAMPLERSTATETYPE Type, DWORD Value)
    {
        return m_pBackend->SetSamplerState(Sampler, Type, Value);
    }
    HRESULT DirectSetTexture(DWORD Stage, RedGpuBaseTexture* pTexture)
    {
        return m_pBackend->SetTexture(Stage, pTexture);
    }
    HRESULT DirectSetTextureStageState(DWORD Stage, D3DTEXTURESTAGESTATETYPE Type, DWORD Value)
    {
        return m_pBackend->SetTextureStageState(Stage, Type, Value);
    }
    HRESULT DirectSetVertexShader(RedGpuVertexShader* pShader)
    {
        return m_pBackend->SetVertexShader(pShader);
    }
    HRESULT DirectSetPixelShader(RedGpuPixelShader* pShader)
    {
        return m_pBackend->SetPixelShader(pShader);
    }
    HRESULT DirectSetFVF(DWORD FVF)
    {
        return m_pBackend->SetFVF(FVF);
    }
    void DirectSetGammaRamp(UINT iSwapChain, DWORD Flags, const D3DGAMMARAMP* pRamp)
    {
        m_pBackend->SetGammaRamp(iSwapChain, Flags, reinterpret_cast<const RedGammaRamp*>(pRamp));
    }

    StateManagerState m_BackupState;
    StateManagerState m_ChipState;
    StateManagerState m_CurrentState;
    StateManagerState m_CopyState;

    util::Vector<NVStateID> m_DirtyStates;
    util::Vector<NVStateID> renderStates_;
    util::Vector<NVStateID> textureStageStates_;
    util::Vector<NVStateID> samplerStates_;
    util::Vector<NVStateID> textureStates_;
    bool m_bForce;
    bool caching_;
    char pad_40932[2];
    RedBackend* m_pBackend;
    bool m_bHlslPrograms;
    bool m_bShaderConstantsValid;
    bool m_bAlphaFunctionLogged;
    float m_afShaderConstants[pcShaderFlush::NUM_CONSTANTS][4];
    unsigned int m_uiTextureTypes;
    D3DVIEWPORT9 m_HeldViewport;
    float m_afClearConstant[4];
    bool m_bClearConstantValid;
    bool m_bClearStateLogged;
    bool m_bPretransformed;
    unsigned int m_uiAnisotropy;
    unsigned int m_uiAnisotropicTypes;
    unsigned int m_uiFilterDirty;
    unsigned int m_uiPromotedLogged;
    unsigned long m_aulTextureLevels[8];
    RedResourceType m_aeTextureTypes[8];
};

static_assert(pcShaderFlush::COMPARE_GREATER == D3DCMP_GREATER && pcShaderFlush::COMPARE_ALWAYS == D3DCMP_ALWAYS,
              "pcShaderFlush names the Direct3D compare functions by value");

extern StateManager_DX* localInstance_;

}

// FUNCTION: SWBF2 0x006b3dc0
inline bool dx::StateManager_DX::SetTexture(unsigned long ulStage, RedGpuBaseTexture* pTexture)
{
    if (!m_bForce && m_CurrentState.m_Textures[ulStage] == pTexture)
    {
        return false;
    }
    textureStates_.Add(NVStateID(2, ulStage, 0));
    m_CurrentState.m_Textures[ulStage] = pTexture;
    m_aulTextureLevels[ulStage] = pTexture ? m_pBackend->GetLevelCount(pTexture) : 0;
    m_aeTextureTypes[ulStage] = pTexture ? m_pBackend->GetType(pTexture) : RED_RTYPE_TEXTURE;
    m_uiFilterDirty |= 1u << ulStage;
    return true;
}

// FUNCTION: SWBF2 0x006b3e30
inline void dx::StateManager_DX::SetTextureStageState(unsigned long ulStage, D3DTEXTURESTAGESTATETYPE eType,
                                               unsigned long ulValue)
{
    if (m_bForce || m_CurrentState.m_TextureStates[ulStage][eType] != ulValue)
    {
        textureStageStates_.Add(NVStateID(3, ulStage, eType));
        m_CurrentState.m_TextureStates[ulStage][eType] = ulValue;
    }
}

// FUNCTION: SWBF2 0x006b3be0
inline void dx::StateManager_DX::SetSamplerState(unsigned long ulSampler, D3DSAMPLERSTATETYPE eType,
                                          unsigned long ulValue)
{
    if (m_bForce || m_CurrentState.m_SamplerStates[ulSampler][eType] != ulValue)
    {
        samplerStates_.Add(NVStateID(4, ulSampler, eType));
        m_CurrentState.m_SamplerStates[ulSampler][eType] = ulValue;
        if (ulSampler < 16 && (eType == D3DSAMP_MINFILTER || eType == D3DSAMP_MIPFILTER ||
                               eType == D3DSAMP_ADDRESSU || eType == D3DSAMP_MAXANISOTROPY))
        {
            m_uiFilterDirty |= 1u << ulSampler;
        }
    }
}

// FUNCTION: SWBF2 0x006b3ec0
inline void dx::StateManager_DX::SetTransform(D3DTRANSFORMSTATETYPE State, const D3DMATRIX* pMatrix)
{
    if (pMatrix)
    {
        m_DirtyStates.Add(NVStateID(9, State, 0));
        const D3DMATRIX matrix = *pMatrix;
        memcpy(&m_CurrentState.m_Matrices[State], &matrix, sizeof(D3DMATRIX));
    }
}

#define COUNT_PERFRAME_VALUE(COUNTER, NAME)                                                              \
    {                                                                                            \
        static util::VariableSet<util::SingletonAllocator<util::DefaultStaticAllocator> >&       \
            vset = util::Globals::GetInstance().GetSet("perFrame");                        \
        static int& COUNTER = vset.GetInt(NAME);                                           \
        ++COUNTER;                                                                               \
    }

// FUNCTION: SWBF2 0x006ae270
inline void dx::StateManager_DX::FlushStateEx_()
{
    if (m_bForce)
    {
        for (int i = 0; i < renderStates_.GetSize(); ++i)
        {
            const NVStateID& rId = renderStates_[i];
            if (rId.m_RenderStateType == D3DRS_ALPHATESTENABLE)
            {
                continue;
            }
            m_pBackend->SetRenderState(rId.m_RenderStateType,
                                       m_CurrentState.m_RenderStates[rId.m_RenderStateType]);
            m_ChipState.m_RenderStates[rId.m_RenderStateType] =
                m_CurrentState.m_RenderStates[rId.m_RenderStateType];
        }
        for (int i = 0; i < textureStageStates_.GetSize(); ++i)
        {
            const NVStateID& rId = textureStageStates_[i];
            m_pBackend->SetTextureStageState(rId.m_dwStage, rId.m_TextureStageStateType,
                                             m_CurrentState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType]);
            m_ChipState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType] =
                m_CurrentState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType];
        }
        for (int i = 0; i < samplerStates_.GetSize(); ++i)
        {
            const NVStateID& rId = samplerStates_[i];
            m_pBackend->SetSamplerState(rId.m_dwStage, rId.m_SamplerStateType,
                                        m_CurrentState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType]);
            m_ChipState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType] =
                m_CurrentState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType];
        }
        for (int i = 0; i < textureStates_.GetSize(); ++i)
        {
            COUNT_PERFRAME_VALUE(numSetTex, "numSetTex");
            const NVStateID& rId = textureStates_[i];
            m_pBackend->SetTexture(rId.m_dwStage, m_CurrentState.m_Textures[rId.m_dwStage]);
            m_ChipState.m_Textures[rId.m_dwStage] = m_CurrentState.m_Textures[rId.m_dwStage];
        }
    }
    else
    {
        for (int i = 0; i < renderStates_.GetSize(); ++i)
        {
            const NVStateID& rId = renderStates_[i];
            if (rId.m_RenderStateType != D3DRS_ALPHATESTENABLE &&
                m_ChipState.m_RenderStates[rId.m_RenderStateType] !=
                    m_CurrentState.m_RenderStates[rId.m_RenderStateType])
            {
                m_pBackend->SetRenderState(rId.m_RenderStateType,
                                           m_CurrentState.m_RenderStates[rId.m_RenderStateType]);
                m_ChipState.m_RenderStates[rId.m_RenderStateType] =
                    m_CurrentState.m_RenderStates[rId.m_RenderStateType];
            }
        }
        for (int i = 0; i < textureStageStates_.GetSize(); ++i)
        {
            const NVStateID& rId = textureStageStates_[i];
            const unsigned long ulValue =
                m_CurrentState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType];
            if (m_ChipState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType] != ulValue)
            {
                m_pBackend->SetTextureStageState(rId.m_dwStage, rId.m_TextureStageStateType, ulValue);
                m_ChipState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType] =
                    m_CurrentState.m_TextureStates[rId.m_dwStage][rId.m_TextureStageStateType];
            }
        }
        for (int i = 0; i < samplerStates_.GetSize(); ++i)
        {
            const NVStateID& rId = samplerStates_[i];
            if (rId.m_SamplerStateType == D3DSAMP_MINFILTER || rId.m_SamplerStateType == D3DSAMP_MAXANISOTROPY)
            {
                continue;
            }
            const unsigned long ulValue =
                m_CurrentState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType];
            if (m_ChipState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType] != ulValue)
            {
                m_pBackend->SetSamplerState(rId.m_dwStage, rId.m_SamplerStateType, ulValue);
                m_ChipState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType] =
                    m_CurrentState.m_SamplerStates[rId.m_dwStage][rId.m_SamplerStateType];
            }
        }
        for (int i = 0; i < textureStates_.GetSize(); ++i)
        {
            const NVStateID& rId = textureStates_[i];
            if (m_ChipState.m_Textures[rId.m_dwStage] != m_CurrentState.m_Textures[rId.m_dwStage])
            {
                COUNT_PERFRAME_VALUE(numSetTex, "numSetTex");
                m_pBackend->SetTexture(rId.m_dwStage, m_CurrentState.m_Textures[rId.m_dwStage]);
                m_ChipState.m_Textures[rId.m_dwStage] = m_CurrentState.m_Textures[rId.m_dwStage];
            }
        }
    }
    FlushFilters_();
}

inline void dx::StateManager_DX::RefreshTextureLevels_()
{
    for (unsigned long ulStage = 0; ulStage < 8; ++ulStage)
    {
        RedGpuBaseTexture* pTexture = m_CurrentState.m_Textures[ulStage];
        m_aulTextureLevels[ulStage] = pTexture ? m_pBackend->GetLevelCount(pTexture) : 0;
        m_aeTextureTypes[ulStage] = pTexture ? m_pBackend->GetType(pTexture) : RED_RTYPE_TEXTURE;
    }
    m_uiFilterDirty = 0xFFFF;
}

inline void dx::StateManager_DX::FlushFilters_()
{
    unsigned int uiDirty = m_uiFilterDirty;
    m_uiFilterDirty = 0;
    for (unsigned long ulStage = 0; uiDirty != 0; ++ulStage, uiDirty >>= 1)
    {
        if (!(uiDirty & 1))
        {
            continue;
        }
        const unsigned long* pulWanted = m_CurrentState.m_SamplerStates[ulStage];
        unsigned long* pulChip = m_ChipState.m_SamplerStates[ulStage];
        const unsigned long ulLevels = ulStage < 8 ? m_aulTextureLevels[ulStage] : 0;
        const bool bTypeFiltered = ulStage < 8 && ((m_uiAnisotropicTypes >> m_aeTextureTypes[ulStage]) & 1) != 0;
        unsigned long ulMin = pulWanted[D3DSAMP_MINFILTER];
        unsigned long ulMaxAnisotropy = pulWanted[D3DSAMP_MAXANISOTROPY];
        const bool bPromote = m_uiAnisotropy >= 2 && bTypeFiltered && !m_bPretransformed &&
                              (ulMin == D3DTEXF_LINEAR || ulMin == D3DTEXF_ANISOTROPIC) &&
                              pulWanted[D3DSAMP_MIPFILTER] != D3DTEXF_NONE && ulLevels > 1 &&
                              pulWanted[D3DSAMP_ADDRESSU] == D3DTADDRESS_WRAP;
        if (bPromote)
        {
            ulMin = D3DTEXF_ANISOTROPIC;
            ulMaxAnisotropy = m_uiAnisotropy;
        }
        bool bSent = false;
        if (pulChip[D3DSAMP_MINFILTER] != ulMin)
        {
            m_pBackend->SetSamplerState(ulStage, D3DSAMP_MINFILTER, ulMin);
            pulChip[D3DSAMP_MINFILTER] = ulMin;
            bSent = true;
        }
        if (pulChip[D3DSAMP_MAXANISOTROPY] != ulMaxAnisotropy)
        {
            m_pBackend->SetSamplerState(ulStage, D3DSAMP_MAXANISOTROPY, ulMaxAnisotropy);
            pulChip[D3DSAMP_MAXANISOTROPY] = ulMaxAnisotropy;
            bSent = true;
        }
        if (bPromote && bSent && m_uiPromotedLogged < 64 && RedLog::Enabled(RedLog::LogRender, RedLog::Verbose))
        {
            ++m_uiPromotedLogged;
            LOG(LogRender, Verbose, "Anisotropy promoted stage=%lu min=%lu mip=%lu addressu=%lu levels=%lu level=%u",
                ulStage, pulWanted[D3DSAMP_MINFILTER], pulWanted[D3DSAMP_MIPFILTER], pulWanted[D3DSAMP_ADDRESSU],
                ulLevels, m_uiAnisotropy);
        }
    }
}

inline void dx::StateManager_DX::FlushShaderState_()
{
    const unsigned long* pulStates = m_CurrentState.m_RenderStates;
    const pcShaderFlush::AlphaTestT kAlpha =
        pcShaderFlush::AlphaTest(m_bHlslPrograms, pulStates[D3DRS_ALPHATESTENABLE], pulStates[D3DRS_ALPHAREF],
                                 pulStates[D3DRS_ALPHAFUNC]);
    if (m_bForce || m_ChipState.m_RenderStates[D3DRS_ALPHATESTENABLE] != kAlpha.ulDeviceEnable)
    {
        m_pBackend->SetRenderState(D3DRS_ALPHATESTENABLE, kAlpha.ulDeviceEnable);
        m_ChipState.m_RenderStates[D3DRS_ALPHATESTENABLE] = kAlpha.ulDeviceEnable;
    }
    if (!m_bHlslPrograms)
    {
        return;
    }
    if (!kAlpha.bFunctionKnown && !m_bAlphaFunctionLogged)
    {
        m_bAlphaFunctionLogged = true;
        LOG(LogRender, Error,
            "alpha test function %lu is neither GREATER nor ALWAYS, the device tests alpha for HLSL programs",
            pulStates[D3DRS_ALPHAFUNC]);
    }

    pcShaderFlush::StateT kState;
    kState.ulFogColor = pulStates[D3DRS_FOGCOLOR];
    kState.ulFogEnable = pulStates[D3DRS_FOGENABLE];
    kState.bFogThenClamp = RenderTier::GetFogOrder() == RenderTier::PC_FOG_THEN_CLAMP;
    kState.ulTextureFactor = pulStates[D3DRS_TEXTUREFACTOR];
    for (unsigned int i = 0; i < pcShaderFlush::NUM_STAGES; ++i)
    {
        const unsigned long* pulStage = m_CurrentState.m_TextureStates[i];
        kState.abProjected[i] = (pulStage[D3DTSS_TEXTURETRANSFORMFLAGS] & D3DTTFF_PROJECTED) != 0;
        kState.aulBumpMatrix[i][0] = pulStage[D3DTSS_BUMPENVMAT00];
        kState.aulBumpMatrix[i][1] = pulStage[D3DTSS_BUMPENVMAT01];
        kState.aulBumpMatrix[i][2] = pulStage[D3DTSS_BUMPENVMAT10];
        kState.aulBumpMatrix[i][3] = pulStage[D3DTSS_BUMPENVMAT11];
    }
    float afConstants[pcShaderFlush::NUM_CONSTANTS][4];
    pcShaderFlush::Constants(kState, kAlpha.fReference, afConstants);
    for (unsigned int i = 0; i < pcShaderFlush::NUM_CONSTANTS; ++i)
    {
        if (m_bForce || !m_bShaderConstantsValid ||
            memcmp(m_afShaderConstants[i], afConstants[i], sizeof(afConstants[i])) != 0)
        {
            m_pBackend->SetPixelShaderConstantF(pcShaderFlush::FIRST_CONSTANT + i, afConstants[i], 1);
            memcpy(m_afShaderConstants[i], afConstants[i], sizeof(afConstants[i]));
        }
    }
    m_bShaderConstantsValid = true;
}

// FUNCTION: SWBF2 0x006adb60
inline void dx::StateManager_DX::FlushState()
{
    if (m_bHlslPrograms)
    {
        SelectPixelVariant_();
    }
    FlushStateEx_();

    for (NVStateID* pState = m_DirtyStates.Begin(); pState != m_DirtyStates.End(); ++pState)
    {
        switch (pState->m_Type)
        {
        case 0:
            m_pBackend->SetMaterial(
                reinterpret_cast<const RedGpuMaterial*>(&m_CurrentState.m_D3DMaterial));
            m_ChipState.m_D3DMaterial = m_CurrentState.m_D3DMaterial;
            break;
        case 7:
            m_pBackend->SetFVF(m_CurrentState.m_FVF);
            m_ChipState.m_FVF = m_CurrentState.m_FVF;
            break;
        case 5:
            if (m_bForce || m_ChipState.m_VertexShader != m_CurrentState.m_VertexShader)
            {
                COUNT_PERFRAME_VALUE(numcalls, "numSetVShader");
                m_pBackend->SetVertexShader(m_CurrentState.m_VertexShader);
                m_ChipState.m_VertexShader = m_CurrentState.m_VertexShader;
            }
            break;
        case 6:
            m_pBackend->SetVertexDeclaration(m_CurrentState.m_VertexShaderDecl);
            m_ChipState.m_VertexShaderDecl = m_CurrentState.m_VertexShaderDecl;
            break;
        case 8:
            if (m_bForce || m_ChipState.m_PixelShader != m_CurrentState.m_PixelShader)
            {
                COUNT_PERFRAME_VALUE(numcalls, "numSetPShader");
                m_pBackend->SetPixelShader(m_CurrentState.m_PixelShader);
                m_ChipState.m_PixelShader = m_CurrentState.m_PixelShader;
            }
            break;
        case 9:
        {
            m_pBackend->SetTransform(pState->m_dwValue0,
                                     reinterpret_cast<const RedGpuMatrix*>(
                                         &m_CurrentState.m_Matrices[pState->m_dwValue0]));
            const D3DMATRIX matrix = m_CurrentState.m_Matrices[pState->m_dwValue0];
            memcpy(&m_ChipState.m_Matrices[pState->m_dwValue0], &matrix, sizeof(D3DMATRIX));
            break;
        }
        case 10:
            if (!m_bForce)
            {
                if (m_ChipState.m_VertexShaderConstants[pState->m_dwValue0] == m_CurrentState.m_VertexShaderConstants[pState->m_dwValue0])
                {
                    break;
                }
            }
            m_pBackend->SetVertexShaderConstantF(pState->m_dwValue0, m_CurrentState.m_VertexShaderConstants[pState->m_dwValue0], 1);
            m_ChipState.m_VertexShaderConstants[pState->m_dwValue0] = m_CurrentState.m_VertexShaderConstants[pState->m_dwValue0];
            break;
        case 11:
            if (!m_bForce)
            {
                if (m_ChipState.m_PixelShaderConstants[pState->m_dwValue0] == m_CurrentState.m_PixelShaderConstants[pState->m_dwValue0])
                {
                    break;
                }
            }
            m_pBackend->SetPixelShaderConstantF(pState->m_dwValue0, m_CurrentState.m_PixelShaderConstants[pState->m_dwValue0], 1);
            m_ChipState.m_PixelShaderConstants[pState->m_dwValue0] = m_CurrentState.m_PixelShaderConstants[pState->m_dwValue0];
            break;
        case 12:
            if (m_bForce
                || m_ChipState.m_StreamData[pState->m_dwStage].m_pStreamData
                       != m_CurrentState.m_StreamData[pState->m_dwStage].m_pStreamData
                || m_ChipState.m_StreamData[pState->m_dwStage].m_Stride
                       != m_CurrentState.m_StreamData[pState->m_dwStage].m_Stride)
            {
                COUNT_PERFRAME_VALUE(numSetStream, "numSetStream");
                m_pBackend->SetStreamSource(pState->m_dwStage,
                                            m_CurrentState.m_StreamData[pState->m_dwStage].m_pStreamData,
                                            m_CurrentState.m_StreamData[pState->m_dwStage].m_Offset,
                                            m_CurrentState.m_StreamData[pState->m_dwStage].m_Stride);
                m_ChipState.m_StreamData[pState->m_dwStage] = m_CurrentState.m_StreamData[pState->m_dwStage];
            }
            break;
        case 13:
            if (m_bForce
                || m_ChipState.m_IndexData.m_pIndexData != m_CurrentState.m_IndexData.m_pIndexData
                || m_ChipState.m_IndexData.m_BaseVertexIndex != m_CurrentState.m_IndexData.m_BaseVertexIndex)
            {
                COUNT_PERFRAME_VALUE(numSetIndices, "numSetIndices");
                m_pBackend->SetIndices((RedGpuIndexBuffer*)m_CurrentState.m_IndexData.m_pIndexData);
                m_ChipState.m_IndexData = m_CurrentState.m_IndexData;
            }
            break;
        default:
            break;
        }
    }

    FlushShaderState_();
    FlushClearViewport_();

    m_DirtyStates.SetSize(0);
    renderStates_.SetSize(0);
    textureStageStates_.SetSize(0);
    samplerStates_.SetSize(0);
    textureStates_.SetSize(0);
}

#undef COUNT_PERFRAME_VALUE

#endif
