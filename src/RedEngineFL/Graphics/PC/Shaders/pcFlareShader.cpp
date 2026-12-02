#include <string.h>
#include "pcFlareShader.h"

#include "PebbleFL/Common/PblChunk.h"
#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexFormat.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"

#pragma init_seg(lib)

void __cdecl PblTraceP(const char* Format, ...);

// GLOBAL: SWBF2 0x009c9b50
// pcFlareShader::s_uiID
unsigned int pcFlareShader::s_uiID;
// GLOBAL: SWBF2 0x009c9b54
// pcFlareShader::GetStateFuncArray
pcRedShader::GetStateFuncT pcFlareShader::GetStateFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9b60
// pcFlareShader::BeginFuncArray
pcRedShader::BeginFuncT pcFlareShader::BeginFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9b6c
// pcFlareShader::EndFuncArray
pcRedShader::EndFuncT pcFlareShader::EndFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9b78
// pcFlareShader::RenderFuncArray
pcRedShader::RenderFuncT pcFlareShader::RenderFuncArray[MAX_PIPELINES];

// FUNCTION: SWBF2 0x00705ec0
pcFlareShader::pcFlareShader()
{
    memset(GetStateFuncArray, 0, sizeof(GetStateFuncArray));
    memset(BeginFuncArray, 0, sizeof(BeginFuncArray));
    memset(EndFuncArray, 0, sizeof(EndFuncArray));
    memset(RenderFuncArray, 0, sizeof(RenderFuncArray));

    s_uiID = _Register(s_uiRenderTypeHash, this);

    _InitPipelineFuncArray();
}

// FUNCTION: SWBF2 0x00705f80
pcFlareShader::pcFlareShader(unsigned int uiFlags,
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

// FUNCTION: SWBF2 0x00706160
void pcFlareShader::Begin_Prog1(unsigned int, unsigned int) const
{
    RedRenderer::pcSetCullMode(PCREDCULL_NONE);
    RedRenderer::pcSetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    RedRenderer::pcSetRenderState(D3DRS_ALPHATESTENABLE, TRUE);
    RedRenderer::pcSetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    RedRenderer::pcSetRenderState(D3DRS_ALPHAREF, 0);
    RedRenderer::pcSetRenderState(D3DRS_FOGENABLE, FALSE);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
}

// FUNCTION: SWBF2 0x00706200
void pcFlareShader::End_Prog1(unsigned int, unsigned int) const
{
}

// FUNCTION: SWBF2 0x00706230
RenderPhaseT pcFlareShader::GetRenderPhase(const RenderItem*, unsigned int) const
{
    return RENDERPHASE_TRANSPARENT;
}

// FUNCTION: SWBF2 0x00706270
unsigned int pcFlareShader::GetState_Prog1(const RenderItem*) const
{
    return m_texture == 0;
}

// FUNCTION: SWBF2 0x00706450
void pcFlareShader::Render_Prog1(const RenderItem* pItem, unsigned int) const
{
    RedColor colorDiffuse = pItem->tweakColor * m_colorDiffuse;

    if (m_uiMaterialFlags & 0x20000)
    {
        RedRenderer::pcSetRenderState(D3DRS_ZENABLE, FALSE);
    }
    else
    {
        RedRenderer::pcSetRenderState(D3DRS_ZENABLE, TRUE);
    }

    if (m_uiMaterialFlags & 0x100000)
    {
        RedRenderer::pcSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
        RedRenderer::pcSetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
        RedRenderer::pcSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    }
    else
    {
        RedRenderer::pcSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        RedRenderer::pcSetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        RedRenderer::pcSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    }

    if (m_uiMaterialFlags & 0x40)
    {
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
    }
    else
    {
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    }

    pcRedVertexShaderConstantRegister* pRegs = RedRenderer::pcLockVertexShaderConstants(39, 1);
    pRegs[39].SetColor(RedColorValue(colorDiffuse));
    RedRenderer::pcUnlockVertexShaderConstants(pRegs);

    RedRenderer::pcSetTexture(0, m_texture);
    RedRenderer::pcLoadFormat(m_pVertexFormat);
    pItem->pPrim->Draw();
}

// FUNCTION: SWBF2 0x00706630
pcRedShader* pcFlareShader::_Create(unsigned int uiFlags,
                                    const unsigned int* pParams,
                                    unsigned int uiNumParams,
                                    unsigned int uiMaterialFlags,
                                    const RedColor& color0,
                                    const RedColor& color1,
                                    float fArg7) const
{
    return new pcFlareShader(uiFlags, pParams, uiNumParams, uiMaterialFlags,
                             color0, color1, fArg7);
}

// FUNCTION: SWBF2 0x007066c0
void pcFlareShader::_Init(unsigned int uiFlags,
                          const unsigned int*,
                          unsigned int,
                          unsigned int uiMaterialFlags,
                          const RedColor& color0,
                          const RedColor&,
                          float)
{
    m_uiMaterialFlags = uiMaterialFlags;
    m_texture = 0;
    m_colorDiffuse = color0;
    m_pVertexFormat = pcRedVertexFormat::Create(uiFlags, uiFlags);
}

// FUNCTION: SWBF2 0x007066f0
void pcFlareShader::_InitPipelineFuncArray()
{
    GetStateFuncArray[PIPELINE_PROG1] =
        (GetStateFuncT)(&pcFlareShader::GetState_Prog1);
    BeginFuncArray[PIPELINE_PROG1] =
        (BeginFuncT)(&pcFlareShader::Begin_Prog1);
    EndFuncArray[PIPELINE_PROG1] =
        (EndFuncT)(&pcFlareShader::End_Prog1);
    RenderFuncArray[PIPELINE_PROG1] =
        (RenderFuncT)(&pcFlareShader::Render_Prog1);
}

// FUNCTION: SWBF2 0x00706750
void pcFlareShader::_Read(PblFileChunk& chunk) const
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

// FUNCTION: SWBF2 0x00706830
void pcFlareShader::_StaticInit() const
{
}

// SYNTHETIC: SWBF2 0x00409d60
// `dynamic initializer for 'pcFlareShader::s_uiRenderTypeHash''

// GLOBAL: SWBF2 0x009c9bbc
// pcFlareShader::s_uiRenderTypeHash
unsigned int pcFlareShader::s_uiRenderTypeHash = PblHash("flare");

// SYNTHETIC: SWBF2 0x00409d80
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x00409da0
// PblMath::`dynamic initializer for 'fOneOverTwoPi''

// SYNTHETIC: SWBF2 0x00409d20
// `dynamic initializer for 'pcFlareShader::s_Factory''
// SYNTHETIC: SWBF2 0x00769db0
// `dynamic atexit destructor for 'pcFlareShader::s_Factory''

// GLOBAL: SWBF2 0x009c9b90
// pcFlareShader::s_Factory
pcFlareShader pcFlareShader::s_Factory;

// SYNTHETIC: SWBF2 0x00409d40
// `dynamic initializer for 'pcFlareShader::s_shaderDef''
// SYNTHETIC: SWBF2 0x00769dd0
// `dynamic atexit destructor for 'pcFlareShader::s_shaderDef''

// GLOBAL: SWBF2 0x009c9bc0
// pcFlareShader::s_shaderDef
pcRedShaderDef pcFlareShader::s_shaderDef("flare_shader.xml");

// GLOBAL: SWBF2 0x009c9b84
unsigned int g_pcFlareShader;
