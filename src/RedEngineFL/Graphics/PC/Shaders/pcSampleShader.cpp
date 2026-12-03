#include "pcSampleShader.h"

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

class PblMatrix;

static const float kInv255 = 1.0f / 255.0f;

// GLOBAL: SWBF2 0x009c9a98
// pcSampleShader::s_uiID
unsigned int pcSampleShader::s_uiID;
// GLOBAL: SWBF2 0x009c9a9c
// pcSampleShader::GetStateFuncArray
pcRedShader::GetStateFuncT pcSampleShader::GetStateFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9aa8
// pcSampleShader::BeginFuncArray
pcRedShader::BeginFuncT pcSampleShader::BeginFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9ab4
// pcSampleShader::EndFuncArray
pcRedShader::EndFuncT pcSampleShader::EndFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9ac0
// pcSampleShader::RenderFuncArray
pcRedShader::RenderFuncT pcSampleShader::RenderFuncArray[MAX_PIPELINES];

// FUNCTION: SWBF2 0x00705510
pcSampleShader::pcSampleShader()
{
    memset(GetStateFuncArray, 0, sizeof(GetStateFuncArray));
    memset(BeginFuncArray, 0, sizeof(BeginFuncArray));
    memset(EndFuncArray, 0, sizeof(EndFuncArray));
    memset(RenderFuncArray, 0, sizeof(RenderFuncArray));

    s_uiID = _Register(s_uiRenderTypeHash, this);

    _InitPipelineFuncArray();
}

// FUNCTION: SWBF2 0x007055d0
pcSampleShader::pcSampleShader(unsigned int uiFlags,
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

// FUNCTION: SWBF2 0x00705790
void pcSampleShader::Begin_Prog1(unsigned int, unsigned int) const
{
    RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
    RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
    RedRenderer::pcSetCullMode(PCREDCULL_NONE);
    RedRenderer::pcSetRenderState(D3DRS_ZENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_FOGENABLE, FALSE);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
}

// FUNCTION: SWBF2 0x00705840
void pcSampleShader::End_Prog1(unsigned int, unsigned int) const
{
}

// FUNCTION: SWBF2 0x00705870
RenderPhaseT pcSampleShader::GetRenderPhase(const RenderItem*, unsigned int) const
{
    return RENDERPHASE_TRANSPARENT;
}

// FUNCTION: SWBF2 0x007058b0
unsigned int pcSampleShader::GetState_Prog1(const RenderItem*) const
{
    return 0;
}

// FUNCTION: SWBF2 0x00705b20
void pcSampleShader::Render_Prog1(const RenderItem* pItem, unsigned int) const
{
    float fMinX, fMinY, fMaxX, fMaxY;
    RedRenderer::pcGetViewportExtents(fMinX, fMinY, fMaxX, fMaxY);
    const float fScaleX = 2.0f / (fMaxX - fMinX);
    const float fScaleY = 2.0f / (fMaxY - fMinY);
    const unsigned int uiWidth = m_inputTexture->m_uiWidth;
    const unsigned int uiHeight = m_inputTexture->m_uiHeight;

    pcRedVertexShaderConstantRegister* pRegs =
        RedRenderer::pcLockVertexShaderConstants(40, 2);
    pRegs[40].SetFloats(1.0f / (float)(uiWidth - 1), 1.0f / (float)(uiHeight - 1),
                        m_inputOffsetX, m_inputOffsetY);
    pRegs[41].SetFloats(m_outputX * fScaleX - 1.0f, -(m_outputY * fScaleY - 1.0f),
                        0.0f, 1.0f);
    RedRenderer::pcUnlockVertexShaderConstants(pRegs);

    dx::StateManager_DX::GetInstance().SetPixelShaderConstantF(0, &m_scale.r, 1);
    RedRenderer::pcSetTexture(0, m_inputTexture);
    RedRenderer::pcLoadFormat(m_pVertexFormat);
    pItem->pPrim->Draw();
}

// FUNCTION: SWBF2 0x00705c90
pcRedShader* pcSampleShader::_Create(unsigned int uiFlags,
                                     const unsigned int* pParams,
                                     unsigned int uiNumParams,
                                     unsigned int uiMaterialFlags,
                                     const RedColor& color0,
                                     const RedColor& color1,
                                     float fArg7) const
{
    return new pcSampleShader(uiFlags, pParams, uiNumParams, uiMaterialFlags,
                              color0, color1, fArg7);
}

// FUNCTION: SWBF2 0x00705d20
void pcSampleShader::_Init(unsigned int uiFlags,
                           const unsigned int*,
                           unsigned int,
                           unsigned int uiMaterialFlags,
                           const RedColor&,
                           const RedColor&,
                           float)
{
    m_uiMaterialFlags = uiMaterialFlags;
    m_pVertexFormat = pcRedVertexFormat::Create(uiFlags, uiFlags);
    m_inputTexture = 0;
    m_scale = RedColorValue(kInv255, kInv255, kInv255, kInv255);
    m_outputX = 0.0f;
    m_outputY = 0.0f;
    m_inputOffsetX = 0.0f;
    m_inputOffsetY = 0.0f;
}

// FUNCTION: SWBF2 0x00705d70
void pcSampleShader::_InitPipelineFuncArray()
{
    GetStateFuncArray[PIPELINE_PROG1] =
        (GetStateFuncT)(&pcSampleShader::GetState_Prog1);
    BeginFuncArray[PIPELINE_PROG1] =
        (BeginFuncT)(&pcSampleShader::Begin_Prog1);
    EndFuncArray[PIPELINE_PROG1] =
        (EndFuncT)(&pcSampleShader::End_Prog1);
    RenderFuncArray[PIPELINE_PROG1] =
        (RenderFuncT)(&pcSampleShader::Render_Prog1);
}

// FUNCTION: SWBF2 0x00705dd0
void pcSampleShader::_Read(PblFileChunk& chunk) const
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

// FUNCTION: SWBF2 0x00705eb0
void pcSampleShader::_StaticInit() const
{
}

// SYNTHETIC: SWBF2 0x00409cc0
// `dynamic initializer for 'pcSampleShader::s_uiRenderTypeHash''

// GLOBAL: SWBF2 0x009c9b20
// pcSampleShader::s_uiRenderTypeHash
unsigned int pcSampleShader::s_uiRenderTypeHash = PblHash("sample");

// SYNTHETIC: SWBF2 0x00409ce0
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x00409d00
// PblMath::`dynamic initializer for 'fOneOverTwoPi''

// SYNTHETIC: SWBF2 0x00409c80
// `dynamic initializer for 'pcSampleShader::s_Factory''
// SYNTHETIC: SWBF2 0x00769d80
// `dynamic atexit destructor for 'pcSampleShader::s_Factory''

// GLOBAL: SWBF2 0x009c9ad0
// pcSampleShader::s_Factory
pcSampleShader pcSampleShader::s_Factory;

// SYNTHETIC: SWBF2 0x00409ca0
// `dynamic initializer for 'pcSampleShader::s_shaderDef''
// SYNTHETIC: SWBF2 0x00769da0
// `dynamic atexit destructor for 'pcSampleShader::s_shaderDef''

// GLOBAL: SWBF2 0x009c9b24
// pcSampleShader::s_shaderDef
pcRedShaderDef pcSampleShader::s_shaderDef("sample_shader.xml");

// GLOBAL: SWBF2 0x009c9acc
unsigned int g_pcSampleShader;
