#include "pcLightBeamShader.h"

#include "PebbleFL/Common/PblChunk.h"
#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexFormat.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "PebbleFL/Common/PblMatrix.h"
#include <string.h>

#pragma init_seg(lib)

void __cdecl PblTraceP(const char* Format, ...);

// GLOBAL: SWBF2 0x009c995c
// pcLightBeamShader::s_uiID
unsigned int pcLightBeamShader::s_uiID;
// GLOBAL: SWBF2 0x009c9960
// pcLightBeamShader::GetStateFuncArray
pcRedShader::GetStateFuncT pcLightBeamShader::GetStateFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c996c
// pcLightBeamShader::BeginFuncArray
pcRedShader::BeginFuncT pcLightBeamShader::BeginFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9978
// pcLightBeamShader::EndFuncArray
pcRedShader::EndFuncT pcLightBeamShader::EndFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9984
// pcLightBeamShader::RenderFuncArray
pcRedShader::RenderFuncT pcLightBeamShader::RenderFuncArray[MAX_PIPELINES];

// FUNCTION: SWBF2 0x00704480
pcLightBeamShader::pcLightBeamShader()
{
    memset(GetStateFuncArray, 0, sizeof(GetStateFuncArray));
    memset(BeginFuncArray, 0, sizeof(BeginFuncArray));
    memset(EndFuncArray, 0, sizeof(EndFuncArray));
    memset(RenderFuncArray, 0, sizeof(RenderFuncArray));

    s_uiID = _Register(s_uiRenderTypeHash, this);

    _InitPipelineFuncArray();
}

// FUNCTION: SWBF2 0x00704540
pcLightBeamShader::pcLightBeamShader(unsigned int uiFlags,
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

// FUNCTION: SWBF2 0x00704810
void pcLightBeamShader::Begin_Prog1(unsigned int, unsigned int) const
{
    RedRenderer::pcSetCullMode(PCREDCULL_NONE);
    RedRenderer::pcSetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    RedRenderer::pcSetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    RedRenderer::pcSetTexture(0, 0);
}

// FUNCTION: SWBF2 0x00704880
void pcLightBeamShader::End_Prog1(unsigned int, unsigned int) const
{
}

// FUNCTION: SWBF2 0x007048b0
RenderPhaseT pcLightBeamShader::GetRenderPhase(const RenderItem*, unsigned int) const
{
    return RENDERPHASE_TRANSPARENT;
}

// FUNCTION: SWBF2 0x007048f0
unsigned int pcLightBeamShader::GetState_Prog1(const RenderItem*) const
{
    return 0;
}

// FUNCTION: SWBF2 0x00704990
void pcLightBeamShader::Render_Prog1(const RenderItem* pItem, unsigned int) const
{
    if (m_uiMaterialFlags & 0x40)
    {
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        RedRenderer::pcSetFogForBlendMode(RedRenderer::FOGFORBLEND_ADD);
    }
    else
    {
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        RedRenderer::pcSetFogForBlendMode(RedRenderer::FOGFORBLEND_NORMAL);
    }
    pcRedVertexShaderConstantRegister* pRegs = RedRenderer::pcLockVertexShaderConstants(39, 1);
    pRegs[39].SetColor(RedColorValue(pItem->tweakColor));
    RedRenderer::pcUnlockVertexShaderConstants(pRegs);
    RedRenderer::pcLoadFormat(m_pVertexFormat);
    pItem->pPrim->Draw();
}

// FUNCTION: SWBF2 0x00704a50
pcRedShader* pcLightBeamShader::_Create(unsigned int uiFlags,
                                        const unsigned int* pParams,
                                        unsigned int uiNumParams,
                                        unsigned int uiMaterialFlags,
                                        const RedColor& color0,
                                        const RedColor& color1,
                                        float fArg7) const
{
    return new pcLightBeamShader(uiFlags, pParams, uiNumParams, uiMaterialFlags,
                                 color0, color1, fArg7);
}

// FUNCTION: SWBF2 0x00704ae0
void pcLightBeamShader::_Init(unsigned int uiFlags,
                              const unsigned int*,
                              unsigned int,
                              unsigned int uiMaterialFlags,
                              const RedColor&,
                              const RedColor&,
                              float)
{
    m_pVertexFormat = pcRedVertexFormat::Create(uiFlags, (uiFlags & 0x180) | 2);
    m_uiMaterialFlags = uiMaterialFlags;
}

// FUNCTION: SWBF2 0x00704b10
void pcLightBeamShader::_InitPipelineFuncArray()
{
    GetStateFuncArray[PIPELINE_PROG1] =
        (GetStateFuncT)(&pcLightBeamShader::GetState_Prog1);
    BeginFuncArray[PIPELINE_PROG1] =
        (BeginFuncT)(&pcLightBeamShader::Begin_Prog1);
    EndFuncArray[PIPELINE_PROG1] =
        (EndFuncT)(&pcLightBeamShader::End_Prog1);
    RenderFuncArray[PIPELINE_PROG1] =
        (RenderFuncT)(&pcLightBeamShader::Render_Prog1);
}

// FUNCTION: SWBF2 0x00704b70
void pcLightBeamShader::_Read(PblFileChunk& chunk) const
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

// FUNCTION: SWBF2 0x00704c50
void pcLightBeamShader::_StaticInit() const
{
}

// SYNTHETIC: SWBF2 0x00409b60
// `dynamic initializer for 'pcLightBeamShader::s_uiRenderTypeHash''

// GLOBAL: SWBF2 0x009c9994
// pcLightBeamShader::s_uiRenderTypeHash
unsigned int pcLightBeamShader::s_uiRenderTypeHash = PblHash("LightBeam");

// SYNTHETIC: SWBF2 0x00409b20
// `dynamic initializer for 'pcLightBeamShader::s_Factory''
// SYNTHETIC: SWBF2 0x00769d20
// `dynamic atexit destructor for 'pcLightBeamShader::s_Factory''

// GLOBAL: SWBF2 0x009c99d0
// pcLightBeamShader::s_Factory
pcLightBeamShader pcLightBeamShader::s_Factory;

// SYNTHETIC: SWBF2 0x00409b40
// `dynamic initializer for 'pcLightBeamShader::s_shaderDef''
// SYNTHETIC: SWBF2 0x00769d40
// `dynamic atexit destructor for 'pcLightBeamShader::s_shaderDef''

// GLOBAL: SWBF2 0x009c999c
// pcLightBeamShader::s_shaderDef
pcRedShaderDef pcLightBeamShader::s_shaderDef("lightbeam_shader.xml");

// SYNTHETIC: SWBF2 0x00409bc0
// `dynamic initializer for 'kuiLinearRamp''

// GLOBAL: SWBF2 0x009c9998
// kuiLinearRamp
static unsigned int kuiLinearRamp = PblHash("linear_ramp");

// SYNTHETIC: SWBF2 0x00409b80
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x00409ba0
// PblMath::`dynamic initializer for 'fOneOverTwoPi''

// GLOBAL: SWBF2 0x009c9990
// g_pcLightBeamShader
unsigned int g_pcLightBeamShader;
