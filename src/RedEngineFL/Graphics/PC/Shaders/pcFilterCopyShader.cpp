#include "pcFilterCopyShader.h"

#include "PebbleFL/Common/PblChunk.h"
#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/RedMaterial.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexFormat.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include <string.h>
#include "PebbleFL/Common/PblMatrix.h"

#pragma init_seg(lib)

void __cdecl PblTraceP(const char* Format, ...);

class PblMatrix;

// GLOBAL: SWBF2 0x007e2110
unsigned int s_numSimultaneousTextures = 1;

// GLOBAL: SWBF2 0x009ca6d8
// pcFilterCopyShader::s_uiID
unsigned int pcFilterCopyShader::s_uiID;
// GLOBAL: SWBF2 0x009ca6dc
// pcFilterCopyShader::GetStateFuncArray
pcRedShader::GetStateFuncT pcFilterCopyShader::GetStateFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009ca6e8
// pcFilterCopyShader::BeginFuncArray
pcRedShader::BeginFuncT pcFilterCopyShader::BeginFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009ca6f4
// pcFilterCopyShader::EndFuncArray
pcRedShader::EndFuncT pcFilterCopyShader::EndFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009ca700
// pcFilterCopyShader::RenderFuncArray
pcRedShader::RenderFuncT pcFilterCopyShader::RenderFuncArray[MAX_PIPELINES];

// FUNCTION: SWBF2 0x0070f810
pcFilterCopyShader::pcFilterCopyShader()
{
    memset(GetStateFuncArray, 0, sizeof(GetStateFuncArray));
    memset(BeginFuncArray, 0, sizeof(BeginFuncArray));
    memset(EndFuncArray, 0, sizeof(EndFuncArray));
    memset(RenderFuncArray, 0, sizeof(RenderFuncArray));

    s_uiID = _Register(s_uiRenderTypeHash, this);

    _InitPipelineFuncArray();
}

// FUNCTION: SWBF2 0x0070f8d0
pcFilterCopyShader::pcFilterCopyShader(unsigned int uiFlags,
                                       const unsigned int* pParams,
                                       unsigned int uiNumParams,
                                       unsigned int uiMaterialFlags,
                                       const RedColor& color0,
                                       const RedColor& color1,
                                       float fArg7)
{
    _BindPipeline(GetStateFuncArray, BeginFuncArray, EndFuncArray, RenderFuncArray);
    _Init(uiFlags, pParams, uiNumParams, uiMaterialFlags, color0, color1, fArg7);
}

// FUNCTION: SWBF2 0x0070fba0
void pcFilterCopyShader::Begin_Prog1(unsigned int, unsigned int) const
{
    RedRenderer::pcSetCullMode(PCREDCULL_NONE);
    RedRenderer::pcSetRenderState(D3DRS_FOGENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_ZENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
    RedRenderer::pcSetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
    RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);

    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MAXMIPLEVEL, 0);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MAXMIPLEVEL, 0);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    RedRenderer::pcSetSamplerState(2, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(2, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(2, D3DSAMP_MAXMIPLEVEL, 0);
    RedRenderer::pcSetSamplerState(2, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(2, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(2, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    RedRenderer::pcSetSamplerState(3, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(3, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(3, D3DSAMP_MAXMIPLEVEL, 0);
    RedRenderer::pcSetSamplerState(3, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(3, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(3, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
}

// FUNCTION: SWBF2 0x0070fd30
void pcFilterCopyShader::End_Prog1(unsigned int, unsigned int) const
{
}

// FUNCTION: SWBF2 0x0070fd60
RenderPhaseT pcFilterCopyShader::GetRenderPhase(const RenderItem*, unsigned int) const
{
    return RENDERPHASE_TRANSPARENT;
}

// FUNCTION: SWBF2 0x0070fda0
unsigned int pcFilterCopyShader::GetState_Prog1(const RenderItem*) const
{
    m_curSample = 0;
    if (m_numSamples <= 4)
    {
        return 0;
    }
    return m_numSamples % 4;
}

// FUNCTION: SWBF2 0x007100a0
void pcFilterCopyShader::Render_Prog1(const RenderItem* pItem, unsigned int uiPass) const
{
    RedTexture* pOldTarget = RedRenderer::pcGetRenderTarget();
    RedDepthSurface* pOldDepth = RedRenderer::pcGetDepthTarget();
    RedViewport viewport;
    RedRenderer::pcGetViewport(viewport);

    RedRenderer::pcSetRenderTarget(m_destTex, 0);
    RedRenderer::pcLoadFormat(m_pVertexFormat);
    if (uiPass == 0)
    {
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    }
    else
    {
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    }

    while (m_curSample < m_numSamples)
    {
        pcRedVertexShaderConstantRegister* pRegs =
            RedRenderer::pcLockVertexShaderConstants(40, 4);
        for (unsigned int i = 0; i < 4; ++i, ++m_curSample)
        {
            if (m_curSample >= m_numSamples)
            {
                RedRenderer::pcSetTexture(i, 0);
                const RedColorValue coefficient(0.0f, 0.0f, 0.0f, 0.0f);
                dx::StateManager_DX::GetInstance().SetPixelShaderConstantF(i, &coefficient.r, 1);
                pRegs[40 + i].component[0] = 0.0f;
                pRegs[40 + i].component[1] = 0.0f;
            }
            else
            {
                RedRenderer::pcSetTexture(i, m_srcTex);
                const float fValue = m_samples[m_curSample].fValue;
                const RedColorValue coefficient(fValue, fValue, fValue, fValue);
                dx::StateManager_DX::GetInstance().SetPixelShaderConstantF(i, &coefficient.r, 1);
                const RedTexture* pSrc = m_srcTex;
                const float fOffsetU = m_samples[m_curSample].fOffsetX / (float)pSrc->m_uiWidth;
                const float fOffsetV = m_samples[m_curSample].fOffsetY / (float)pSrc->m_uiHeight;
                pRegs[40 + i].component[0] = fOffsetU;
                pRegs[40 + i].component[1] = fOffsetV;
            }
            pRegs[40 + i].component[3] = 0.0f;
            pRegs[40 + i].component[2] = 0.0f;
        }
        RedRenderer::pcUnlockVertexShaderConstants(pRegs);
        pItem->pPrim->Draw();
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);

        if (m_numSamples - m_curSample < 4)
        {
            break;
        }
    }

    RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
    RedRenderer::pcSetViewport(viewport);
}

// FUNCTION: SWBF2 0x00710300
pcRedShader* pcFilterCopyShader::_Create(unsigned int uiFlags,
                                         const unsigned int* pParams,
                                         unsigned int uiNumParams,
                                         unsigned int uiMaterialFlags,
                                         const RedColor& color0,
                                         const RedColor& color1,
                                         float fArg7) const
{
    return new pcFilterCopyShader(uiFlags, pParams, uiNumParams, uiMaterialFlags,
                                  color0, color1, fArg7);
}

// FUNCTION: SWBF2 0x00710390
void pcFilterCopyShader::_Init(unsigned int uiFlags,
                               const unsigned int*,
                               unsigned int,
                               unsigned int,
                               const RedColor&,
                               const RedColor&,
                               float)
{
    m_pVertexFormat = pcRedVertexFormat::Create(uiFlags, uiFlags);
    m_srcTex = 0;
    m_destTex = 0;
}

// FUNCTION: SWBF2 0x007103c0
void pcFilterCopyShader::_InitPipelineFuncArray()
{
    GetStateFuncArray[PIPELINE_PROG1] =
        (GetStateFuncT)(&pcFilterCopyShader::GetState_Prog1);
    BeginFuncArray[PIPELINE_PROG1] =
        (BeginFuncT)(&pcFilterCopyShader::Begin_Prog1);
    EndFuncArray[PIPELINE_PROG1] =
        (EndFuncT)(&pcFilterCopyShader::End_Prog1);
    RenderFuncArray[PIPELINE_PROG1] =
        (RenderFuncT)(&pcFilterCopyShader::Render_Prog1);
}

// FUNCTION: SWBF2 0x00710420
void pcFilterCopyShader::_Read(PblFileChunk& chunk) const
{
    while (!chunk.IsDone())
    {
        PblFileChunk child = chunk.ReadNextChild();
        if (child._iId != CHUNK_ID('N', 'A', 'M', 'E'))
        {
            continue;
        }

        char acName[256];
        child.ReadString(acName, 256);
        const unsigned int uiHash = PblHash(acName);
        PblTraceP("pcRedShaderDef [%s]\tHash 0x%08x\n", acName, uiHash);

        pcRedShaderDef* pDef = GetShaderDef();
        if (pDef)
        {
            pDef->Read(chunk);
        }
        else
        {
            PblTraceP("Error: pcRedShaderDef 0x%08x not found\n", uiHash);
        }
    }
}

// FUNCTION: SWBF2 0x00710500
void pcFilterCopyShader::_StaticInit() const
{
    s_numSimultaneousTextures = 1;
    if ((RedRenderer::pcGetDeviceCaps().PrimitiveMiscCaps & RED_PMISCCAPS_PERSTAGECONSTANT) &&
        (RedRenderer::pcGetDeviceCaps().TextureOpCaps & RED_TEXOPCAPS_MULTIPLYADD))
    {
        s_numSimultaneousTextures = RedRenderer::pcGetDeviceCaps().MaxSimultaneousTextures;
    }
    if (s_numSimultaneousTextures > 2)
    {
        s_numSimultaneousTextures = 2;
    }
}

// SYNTHETIC: SWBF2 0x0040a4b0
// `dynamic initializer for 'pcFilterCopyShader::s_uiRenderTypeHash''

// GLOBAL: SWBF2 0x009ca71c
// pcFilterCopyShader::s_uiRenderTypeHash
unsigned int pcFilterCopyShader::s_uiRenderTypeHash = PblHash("FilterCopy");

// SYNTHETIC: SWBF2 0x0040a4d0
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x0040a4f0
// PblMath::`dynamic initializer for 'fOneOverTwoPi''

// SYNTHETIC: SWBF2 0x0040a470
// `dynamic initializer for 'pcFilterCopyShader::s_Factory''
// SYNTHETIC: SWBF2 0x00769f90
// `dynamic atexit destructor for 'pcFilterCopyShader::s_Factory''

// GLOBAL: SWBF2 0x009ca750
// pcFilterCopyShader::s_Factory
pcFilterCopyShader pcFilterCopyShader::s_Factory;

// SYNTHETIC: SWBF2 0x0040a490
// `dynamic initializer for 'pcFilterCopyShader::s_shaderDef''
// SYNTHETIC: SWBF2 0x00769fb0
// `dynamic atexit destructor for 'pcFilterCopyShader::s_shaderDef''

// GLOBAL: SWBF2 0x009ca720
// pcFilterCopyShader::s_shaderDef
pcRedShaderDef pcFilterCopyShader::s_shaderDef("filtercopy_shader.xml");

// GLOBAL: SWBF2 0x009ca710
unsigned int g_pcFilterCopyShader;
