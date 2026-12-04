#include <string.h>
#include "pcClearShader.h"
#include "PebbleFL/Common/PblMath.h"

#include "PebbleFL/Common/PblChunk.h"
#include "RedEngineFL/Memory/engineAlloc.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexFormat.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedPixelShader.h"
#include "RedEngineFL/Graphics/PC/pcRedVertexShader.h"
#include "RedEngineFL/Graphics/PC/pcShaderPrograms.h"

#pragma init_seg(lib)

void __cdecl PblTraceP(const char* Format, ...);

extern bool g_bNoRender;

namespace
{

enum ClearPixelT
{
    CLEAR_PIXEL_FACTOR,
    CLEAR_PIXEL_TEXTURE,
    CLEAR_PIXEL_TEXTURE_CONSTANT,
    CLEAR_PIXEL_MASK,
    CLEAR_PIXEL_TEXTURE_MASK,
    CLEAR_PIXEL_COUNT
};

enum
{
    CLEAR_VERTEX_COUNT = 3
};

const char* const kapcClearVertex[CLEAR_VERTEX_COUNT] = { "clear_vs0", "clear_vs1", "clear_vs2" };

const char* const kapcClearPixel[CLEAR_PIXEL_COUNT] = { "clear_ps_factor", "clear_ps_texture",
                                                        "clear_ps_texture_constant", "clear_ps_mask",
                                                        "clear_ps_texture_mask" };

}

// GLOBAL: SWBF2 0x009c9bec
// pcClearShader::s_uiID
unsigned int pcClearShader::s_uiID;
// GLOBAL: SWBF2 0x009c9bf0
// pcClearShader::GetStateFuncArray
pcRedShader::GetStateFuncT pcClearShader::GetStateFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9bfc
// pcClearShader::BeginFuncArray
pcRedShader::BeginFuncT pcClearShader::BeginFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9c08
// pcClearShader::EndFuncArray
pcRedShader::EndFuncT pcClearShader::EndFuncArray[MAX_PIPELINES];
// GLOBAL: SWBF2 0x009c9c14
// pcClearShader::RenderFuncArray
pcRedShader::RenderFuncT pcClearShader::RenderFuncArray[MAX_PIPELINES];

// FUNCTION: SWBF2 0x00706840
pcClearShader::pcClearShader()
{
    memset(GetStateFuncArray, 0, sizeof(GetStateFuncArray));
    memset(BeginFuncArray, 0, sizeof(BeginFuncArray));
    memset(EndFuncArray, 0, sizeof(EndFuncArray));
    memset(RenderFuncArray, 0, sizeof(RenderFuncArray));

    s_uiID = _Register(s_uiRenderTypeHash, this);

    _InitPipelineFuncArray();
}

// FUNCTION: SWBF2 0x00706900
pcClearShader::pcClearShader(unsigned int uiFlags,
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

// FUNCTION: SWBF2 0x007069c0
void pcClearShader::Begin_Fixed(unsigned int, unsigned int) const
{
    RedRenderer::pcSetCullMode(PCREDCULL_NONE);
    RedRenderer::pcSetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_ZENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_FOGENABLE, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_LIGHTING, FALSE);
    RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    RedRenderer::pcSetSamplerState(1, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    if (RedRenderer::pcGetRenderCaps().pipeline == PIPELINE_FIXED)
    {
        RedRenderer::pcSetTextureStageState(1, D3DTSS_TEXCOORDINDEX, 1);
    }
}

// FUNCTION: SWBF2 0x00706ac0
void pcClearShader::End_Fixed(unsigned int, unsigned int) const
{
}

// FUNCTION: SWBF2 0x00706af0
RenderPhaseT pcClearShader::GetRenderPhase(const RenderItem*, unsigned int) const
{
    return RENDERPHASE_OPAQUE;
}

// FUNCTION: SWBF2 0x00706b20
unsigned int pcClearShader::GetState_Fixed(const RenderItem*) const
{
    return 0;
}

// FUNCTION: SWBF2 0x00706b30
void pcClearShader::InitFixedFunctionShaderDef() const
{
    // GLOBAL: SWBF2 0x00784ca0
    static const pcRedShaderDef::FixedFunctionStateT aFFStates[1] =
    {
        { 1, { 0x11, 0x00, 0x00, 0x00 } },
    };

    GetShaderDef()->InitFixedFunction(0, 1, aFFStates);
    pcRedShaderDef* pDef = GetShaderDef();
    const pcShaderPrograms::ProgramT* apVertex[CLEAR_VERTEX_COUNT];
    const pcShaderPrograms::ProgramT* apPixel[CLEAR_PIXEL_COUNT];
    for (unsigned int i = 0; i < CLEAR_VERTEX_COUNT; ++i)
    {
        apVertex[i] = pcShaderPrograms::FindNamed(kapcClearVertex[i]);
    }
    for (unsigned int i = 0; i < CLEAR_PIXEL_COUNT; ++i)
    {
        apPixel[i] = pcShaderPrograms::FindNamed(kapcClearPixel[i]);
    }
    if (pDef->InitNamedPrograms(apVertex, CLEAR_VERTEX_COUNT, apPixel, CLEAR_PIXEL_COUNT))
    {
        for (unsigned int i = 0; i < CLEAR_VERTEX_COUNT; ++i)
        {
            pDef->m_vertexShaderPool[i]->m_ucClearSets = (unsigned char)(i + 1);
        }
    }
    else if (!g_bNoRender)
    {
        LOG(LogRender, Error, "the clear shader's programs were not created, it cannot draw");
    }
}

// FUNCTION: SWBF2 0x00706b50
void pcClearShader::Render_Fixed(const RenderItem* pItem, unsigned int) const
{
    if (!BindPrograms())
    {
        return;
    }

    const RedColor& c = pItem->tweakColor;
    RedRenderer::pcSetRenderState(D3DRS_TEXTUREFACTOR, D3DCOLOR_ARGB(c.a, c.r, c.g, c.b));

    if (m_pTex)
    {
        RedRenderer::pcSetTexture(0, m_pTex);
        RedRenderer::pcSetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        RedRenderer::pcSetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    }
    else
    {
        RedRenderer::pcSetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        RedRenderer::pcSetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    }
    RedRenderer::pcSetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
    RedRenderer::pcSetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_TEXTURE);
    RedRenderer::pcSetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TFACTOR);
    RedRenderer::pcSetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);

    if (m_pAlphaMaskTex)
    {
        RedRenderer::pcSetTexture(1, m_pAlphaMaskTex);
        RedRenderer::pcSetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
        RedRenderer::pcSetTextureStageState(1, D3DTSS_COLORARG1, D3DTA_CURRENT);
        RedRenderer::pcSetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        RedRenderer::pcSetTextureStageState(1, D3DTSS_ALPHAARG1, D3DTA_TFACTOR);
        RedRenderer::pcSetTextureStageState(1, D3DTSS_ALPHAARG2, D3DTA_TEXTURE);
        RedRenderer::pcSetTextureStageState(2, D3DTSS_COLOROP, D3DTOP_DISABLE);
        RedRenderer::pcSetTextureStageState(2, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    }
    else
    {
        RedRenderer::pcSetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        RedRenderer::pcSetTextureStageState(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    }

    switch (m_blendMode)
    {
    case BLENDMODE_NONE:
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
        break;
    case BLENDMODE_CONSTANT_BLEND:
        RedRenderer::pcSetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
        RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        break;
    case BLENDMODE_BLEND:
        RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        break;
    case BLENDMODE_ADD:
        RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        break;
    case BLENDMODE_MODULATE:
        RedRenderer::pcSetRenderState(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR);
        RedRenderer::pcSetRenderState(D3DRS_DESTBLEND, D3DBLEND_ZERO);
        RedRenderer::pcSetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        break;
    }

    if (m_uiMaterialFlags & 0x200000)
    {
        RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    }
    else
    {
        RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        RedRenderer::pcSetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    }

    RedRenderer::pcLoadFormat(m_pVertexFormat);
    if (m_uiMaterialFlags & 0x80000)
    {
        RedRenderer::pcSetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA);
    }
    else
    {
        RedRenderer::pcSetRenderState(D3DRS_COLORWRITEENABLE,
                                      D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                          D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);
    }
    pItem->pPrim->Draw();
}

bool pcClearShader::BindPrograms() const
{
    const pcRedShaderDef* pDef = GetShaderDef();
    if (!pDef->DrawsNamedPrograms())
    {
        return pDef->m_vertexShaderPool != 0 || g_bNoRender;
    }

    const unsigned int uiSets = (m_pVertexFormat->m_uiVertexInputRVF >> 9) & 3;
    const unsigned int uiVertex = uiSets < CLEAR_VERTEX_COUNT ? uiSets : CLEAR_VERTEX_COUNT - 1;
    ClearPixelT ePixel = CLEAR_PIXEL_FACTOR;
    if (m_pAlphaMaskTex)
    {
        ePixel = m_pTex ? CLEAR_PIXEL_TEXTURE_MASK : CLEAR_PIXEL_MASK;
    }
    else if (m_pTex)
    {
        ePixel = m_blendMode == BLENDMODE_CONSTANT_BLEND ? CLEAR_PIXEL_TEXTURE_CONSTANT : CLEAR_PIXEL_TEXTURE;
    }
    RedRenderer::pcLoadVertexShader(pDef->m_vertexShaderPool[uiVertex]);
    RedRenderer::pcLoadPixelShader(pDef->m_pixelShaderPool[ePixel]);
    dx::StateManager_DX::GetInstance().SetHlslPrograms(true);
#ifdef OPENSWBF2_TEST
    struct DrawT
    {
        unsigned int uiSets;
        unsigned int uiPixel;
        unsigned int uiBlend;
        unsigned int uiFlags;
        float fWidth;
        float fHeight;
    };
    static DrawT saLogged[32];
    static unsigned int suiLogged;
    static bool sbUnmeasuredLogged;
    float fLeft, fTop, fRight, fBottom;
    RedRenderer::pcGetViewportExtents(fLeft, fTop, fRight, fBottom);
    const DrawT kDraw = { uiSets, (unsigned int)ePixel, (unsigned int)m_blendMode, m_uiMaterialFlags, fRight - fLeft,
                          fBottom - fTop };
    bool bLogged = suiLogged >= 32;
    for (unsigned int i = 0; i < suiLogged && !bLogged; ++i)
    {
        bLogged = memcmp(&saLogged[i], &kDraw, sizeof(kDraw)) == 0;
    }
    if (!bLogged)
    {
        saLogged[suiLogged++] = kDraw;
        LOG(LogRender, Inform, "ClearShader draw sets=%u program=%s blend=%u flags=0x%x viewport=%gx%g", uiSets,
            kapcClearPixel[ePixel], kDraw.uiBlend, kDraw.uiFlags, kDraw.fWidth, kDraw.fHeight);
    }
    if ((uiSets == 0 || uiSets > 2) && (m_pTex || m_pAlphaMaskTex) && !sbUnmeasuredLogged)
    {
        sbUnmeasuredLogged = true;
        LOG(LogRender, Error, "clear shader: a texture is bound on a format with %u coordinate sets", uiSets);
    }
#endif
    return true;
}

// FUNCTION: SWBF2 0x00706d70
pcRedShader* pcClearShader::_Create(unsigned int uiFlags,
                                    const unsigned int* pParams,
                                    unsigned int uiNumParams,
                                    unsigned int uiMaterialFlags,
                                    const RedColor& color0,
                                    const RedColor& color1,
                                    float fArg7) const
{
    return new pcClearShader(uiFlags, pParams, uiNumParams, uiMaterialFlags,
                             color0, color1, fArg7);
}

// FUNCTION: SWBF2 0x00706e00
void pcClearShader::_Init(unsigned int uiFlags,
                          const unsigned int*,
                          unsigned int,
                          unsigned int uiMaterialFlags,
                          const RedColor&,
                          const RedColor&,
                          float)
{
    m_uiMaterialFlags = uiMaterialFlags;
    m_pVertexFormat = pcRedVertexFormat::Create(uiFlags, uiFlags);
    m_pTex = 0;
    m_pAlphaMaskTex = 0;
    if (m_uiMaterialFlags & 4)
    {
        m_blendMode = BLENDMODE_BLEND;
    }
    else
    {
        m_blendMode = BLENDMODE_NONE;
    }
}

// FUNCTION: SWBF2 0x00706e40
void pcClearShader::_InitPipelineFuncArray()
{
    GetStateFuncArray[PIPELINE_FIXED] =
        (GetStateFuncT)(&pcClearShader::GetState_Fixed);
    BeginFuncArray[PIPELINE_FIXED] =
        (BeginFuncT)(&pcClearShader::Begin_Fixed);
    EndFuncArray[PIPELINE_FIXED] =
        (EndFuncT)(&pcClearShader::End_Fixed);
    RenderFuncArray[PIPELINE_FIXED] =
        (RenderFuncT)(&pcClearShader::Render_Fixed);
}

// FUNCTION: SWBF2 0x00706e70
void pcClearShader::_Read(PblFileChunk& chunk) const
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

// FUNCTION: SWBF2 0x00706f50
void pcClearShader::_StaticInit() const
{
}

// SYNTHETIC: SWBF2 0x00409e00
// `dynamic initializer for 'pcClearShader::s_uiRenderTypeHash''

// GLOBAL: SWBF2 0x009c9c88
// pcClearShader::s_uiRenderTypeHash
unsigned int pcClearShader::s_uiRenderTypeHash = PblHash("clear");

// SYNTHETIC: SWBF2 0x00409dc0
// `dynamic initializer for 'pcClearShader::s_Factory''
// SYNTHETIC: SWBF2 0x00769de0
// `dynamic atexit destructor for 'pcClearShader::s_Factory''

// GLOBAL: SWBF2 0x009c9c24
// pcClearShader::s_Factory
pcClearShader pcClearShader::s_Factory;

// SYNTHETIC: SWBF2 0x00409de0
// `dynamic initializer for 'pcClearShader::s_shaderDef''
// SYNTHETIC: SWBF2 0x00769e00
// `dynamic atexit destructor for 'pcClearShader::s_shaderDef''

// GLOBAL: SWBF2 0x009c9c5c
// pcClearShader::s_shaderDef
pcRedShaderDef pcClearShader::s_shaderDef;

// SYNTHETIC: SWBF2 0x00409e20
// PblMath::`dynamic initializer for 'fOneOverHalfPi''

// SYNTHETIC: SWBF2 0x00409e40
// PblMath::`dynamic initializer for 'fOneOverTwoPi''

// GLOBAL: SWBF2 0x009c9c20
// g_pcClearShader
unsigned int g_pcClearShader;
