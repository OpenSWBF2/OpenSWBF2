#include "Battlefront2/Source/HDREffect.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcHDRShader.h"
#include "RedEngineFL/Application/pc/pcRenderHelpers.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Battlefront2/Source/ScopeBlurEffect.h"
#include "Battlefront2/Source/SunFlare.h"
#include <stdio.h>

// GLOBAL: SWBF2 0x01f9ae34
RedTexture* s_glowTextures[2];

static float sfLoggedViewW;
static float sfLoggedViewH;
static float sfLoggedLevel;
static float sfLoggedRegionW;
static float sfLoggedRegionH;

static void PrintTargetSize(char* pcOut, size_t uiSize, const RedTexture* pTexture)
{
    if (pTexture)
    {
        _snprintf(pcOut, uiSize, "%ux%u", pTexture->m_uiWidth, pTexture->m_uiHeight);
    }
    else
    {
        _snprintf(pcOut, uiSize, "none");
    }
    pcOut[uiSize - 1] = 0;
}

void HDREffect::LogEffectTargets()
{
    RedSurfaceInfo kBack;
    RedRenderer::pcGetPresentInfo(kBack);
    char acTemp[32];
    char acSky[32];
    char acRefraction[32];
    char acGlow[32];
    char acPrev[32];
    char acReflection[32];
    char acScope[32];
    char acSun[32];
    PrintTargetSize(acTemp, sizeof(acTemp), RedRenderer::pcGetBuffer(PC_BUFFER_TEMP));
    PrintTargetSize(acSky, sizeof(acSky), RedRenderer::pcGetBuffer(PC_BUFFER_SKY));
    PrintTargetSize(acRefraction, sizeof(acRefraction),
                    RedRenderer::pcGetBuffer(PC_BUFFER_REFRACTION));
    PrintTargetSize(acGlow, sizeof(acGlow), s_glowTextures[0]);
    PrintTargetSize(acPrev, sizeof(acPrev), FLRenderer::pcGetPreviousFrameTexture());
    PrintTargetSize(acReflection, sizeof(acReflection), FLRenderer::pcGetReflectionTexture(0));
    PrintTargetSize(acScope, sizeof(acScope), ScopeBlurEffect::pcGetBlurTexture());
    const RedTexture* pSunTex = 0;
    const unsigned int uiSuns = SunFlareEffect::pcGetSunTextures(pSunTex);
    PrintTargetSize(acSun, sizeof(acSun), pSunTex);
    char acDepth[32];
    unsigned int uiDepthW = 0;
    unsigned int uiDepthH = 0;
    if (FLRenderer::pcGetReflectionDepthSize(uiDepthW, uiDepthH))
    {
        _snprintf(acDepth, sizeof(acDepth), "%ux%u", uiDepthW, uiDepthH);
    }
    else
    {
        _snprintf(acDepth, sizeof(acDepth), "none");
    }
    acDepth[sizeof(acDepth) - 1] = 0;
    LOG(LogRender, Inform,
        "Effect targets back=%ux%u temp=%s sky=%s refraction=%s glow=%s prevframe=%s "
        "reflection=%s reflectiondepth=%s scope=%s sun=%u@%s",
        kBack.uiWidth, kBack.uiHeight, acTemp, acSky, acRefraction, acGlow, acPrev, acReflection,
        acDepth, acScope, uiSuns, acSun);
}

static void __cdecl EffectTargetsReset(ResetFlagsT eFlags)
{
    if (eFlags & RESETFLAGS_CREATE_RESOURCES)
    {
        HDREffect::LogEffectTargets();
    }
}

static void __cdecl GlowReset(ResetFlagsT eFlags)
{
    if (!(eFlags & RESETFLAGS_FREE_RESOURCES) || !s_glowTextures[0])
    {
        return;
    }
    RedTexture* pSky = RedRenderer::pcGetBuffer(PC_BUFFER_SKY);
    if (!pSky)
    {
        return;
    }
    s_glowTextures[0]->m_uiWidth = pSky->m_uiWidth;
    s_glowTextures[0]->m_uiHeight = pSky->m_uiHeight;
}

// FUNCTION: SWBF2 0x00419110
void HDREffect::PlatformInit()
{
    m_pHDRShader = (pcHDRShader*)pcRedShader::Create(
        kuiHDRShader, 0x201, 0, 0, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
    m_downSizeFactor = 0.25f;
    m_numBloomPasses = 5;
    m_maxTotalWeight = 1.2f;
    m_glowThreshold = 0.5f;
    m_glowFactor = 1.0f;
    sfLoggedViewW = -1.0f;
    sfLoggedViewH = -1.0f;
    sfLoggedLevel = -1.0f;
    sfLoggedRegionW = -1.0f;
    sfLoggedRegionH = -1.0f;

    RedSurfaceInfo backInfo;
    RedSurfaceInfo bufferInfo;
    RedRenderer::pcGetSurfaceInfo(RedRenderer::pcGetBuffer(PC_BUFFER_SKY), backInfo, bufferInfo);

    s_glowTextures[0] = new RedTexture(bufferInfo.uiWidth, bufferInfo.uiHeight, bufferInfo.eFormat,
                                       1, RED_USAGE_RENDERTARGET, RED_POOL_DEFAULT, 0);
    s_glowTextures[1] = RedRenderer::pcGetBuffer(PC_BUFFER_SKY);
    RedRenderer::pcRegisterResetFunction(&GlowReset);
    RedRenderer::pcRegisterResetFunction(&EffectTargetsReset);
}

// FUNCTION: SWBF2 0x00419260
void HDREffect::PlatformCleanup()
{
    if (m_pHDRShader)
    {
        m_pHDRShader->Release();
        m_pHDRShader = 0;
    }
    RedRenderer::pcUnregisterResetFunction(&GlowReset);
    RedRenderer::pcUnregisterResetFunction(&EffectTargetsReset);
    delete s_glowTextures[0];
    s_glowTextures[0] = 0;
}

// FUNCTION: SWBF2 0x004192c0
void HDREffect::Render(unsigned int value) const
{
    if ((unsigned int)value & 0x200000)
    {
        return;
    }

    RedViewport viewport;
    RedRenderer::pcGetViewport(viewport);

    float fExtMinX;
    float fExtMinY;
    float fExtMaxX;
    float fExtMaxY;
    RedRenderer::pcGetViewportExtents(fExtMinX, fExtMinY, fExtMaxX, fExtMaxY);
    const float fViewW = fExtMaxX - fExtMinX;
    const float fViewH = fExtMaxY - fExtMinY;
    const float fDownSize = DisplayLogic::BloomDownSizeFactor(m_downSizeFactor, fViewH);
    float fOffset = (1.0f - fDownSize) * 0.5f;
    float fSpread = (float)m_numBloomPasses * 0.015f * (1.0f - fDownSize);
    const float fRegionW = fDownSize * viewport.fWidth * (float)s_glowTextures[0]->m_uiWidth;
    const float fRegionH = fDownSize * viewport.fHeight * (float)s_glowTextures[0]->m_uiHeight;
    if (fViewW != sfLoggedViewW || fViewH != sfLoggedViewH || m_downSizeFactor != sfLoggedLevel ||
        fRegionW != sfLoggedRegionW || fRegionH != sfLoggedRegionH)
    {
        sfLoggedViewW = fViewW;
        sfLoggedViewH = fViewH;
        sfLoggedLevel = m_downSizeFactor;
        sfLoggedRegionW = fRegionW;
        sfLoggedRegionH = fRegionH;
        LOG(LogRender, Inform,
            "Bloom region viewport=%.0fx%.0f level=%f factor=%f region=%.0fx%.0f fraction=%f",
            fViewW, fViewH, m_downSizeFactor, fDownSize, fRegionW, fRegionH, fDownSize);
    }

    RedColor black;
    black.b = 0;
    black.g = 0;
    black.r = 0;
    black.a = 0xff;

    RedTexture* pOldTarget = RedRenderer::pcGetRenderTarget();
    RedDepthSurface* pOldDepth = RedRenderer::pcGetDepthTarget();
    RedViewport oldViewport;
    RedRenderer::pcGetViewport(oldViewport);
    RedRenderer::pcSetRenderTarget(s_glowTextures[0], 0);
    RedRenderer::pcClear(RED_CLEAR_TARGET, black, 1.0f, 0);
    RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
    RedRenderer::pcSetViewport(oldViewport);

    pcCopyBackBuffer(s_glowTextures[1]);

    pcRedPrimitive* pPrimitive =
        pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x201, 16, 4, 0, false);
    float* pVerts = (float*)pPrimitive->BeginVertexData();
    if (!pVerts)
    {
        return;
    }
    pVerts[0] = fOffset;
    pVerts[1] = fOffset;
    pVerts[2] = viewport.fOffsetX;
    pVerts[3] = viewport.fOffsetY;
    pVerts[4] = fDownSize * viewport.fWidth + fOffset;
    pVerts[5] = fOffset;
    pVerts[6] = viewport.fWidth + viewport.fOffsetX;
    pVerts[7] = viewport.fOffsetY;
    pVerts[8] = fOffset;
    pVerts[9] = fDownSize * viewport.fHeight + fOffset;
    pVerts[10] = viewport.fOffsetX;
    pVerts[11] = viewport.fHeight + viewport.fOffsetY;
    pVerts[12] = fDownSize * viewport.fWidth + fOffset;
    pVerts[13] = fDownSize * viewport.fHeight + fOffset;
    pVerts[14] = viewport.fWidth + viewport.fOffsetX;
    pVerts[15] = viewport.fHeight + viewport.fOffsetY;
    pPrimitive->EndVertexData();

    m_pHDRShader->SetTextures(s_glowTextures[1], s_glowTextures[0]);
    m_pHDRShader->SetGlowThreshold(m_glowThreshold);
    m_pHDRShader->SetMode(pcHDRShader::HDR_MODE_CREATEGLOWMASK);
    RedRenderer::pcRenderPrimitive(pPrimitive, m_pHDRShader, gMatrixIdentity,
                                   RedColor::WHITE, 0x200, 0, 0, 0);
    pPrimitive->Release();

    pOldTarget = RedRenderer::pcGetRenderTarget();
    pOldDepth = RedRenderer::pcGetDepthTarget();
    RedRenderer::pcGetViewport(oldViewport);
    RedRenderer::pcSetRenderTarget(s_glowTextures[1], 0);
    RedRenderer::pcClear(RED_CLEAR_TARGET, black, 1.0f, 0);
    RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
    RedRenderer::pcSetViewport(oldViewport);

    pcRedPrimitive* pBloom =
        pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x201, 16, 4, 0, false);
    pVerts = (float*)pBloom->BeginVertexData();
    if (!pVerts)
    {
        return;
    }
    float fLo = fOffset - fSpread;
    float fHi = fSpread + fOffset;
    pVerts[0] = fLo;
    pVerts[1] = fLo;
    pVerts[2] = fLo;
    pVerts[3] = fLo;
    pVerts[4] = fDownSize * viewport.fWidth + fHi;
    pVerts[5] = fLo;
    pVerts[6] = fDownSize * viewport.fWidth + fHi;
    pVerts[7] = fLo;
    pVerts[8] = fLo;
    pVerts[9] = fDownSize * viewport.fHeight + fHi;
    pVerts[10] = fLo;
    pVerts[11] = fDownSize * viewport.fHeight + fHi;
    pVerts[12] = fDownSize * viewport.fWidth + fHi;
    pVerts[13] = fDownSize * viewport.fHeight + fHi;
    pVerts[14] = fDownSize * viewport.fWidth + fHi;
    pVerts[15] = fDownSize * viewport.fHeight + fHi;
    pBloom->EndVertexData();

    RedTexture* pSource = s_glowTextures[0];
    RedTexture* pDest = s_glowTextures[1];
    m_pHDRShader->SetMode(pcHDRShader::HDR_MODE_BLOOMFILTER);
    for (unsigned int i = 0; i < m_numBloomPasses; ++i)
    {
        m_pHDRShader->SetTextures(pSource, pDest);
        m_pHDRShader->SetBloomParameters(
            (float)i + 0.5f,
            (m_maxTotalWeight - 1.0f) * (float)i / (float)m_numBloomPasses + 0.25f);
        RedRenderer::pcRenderPrimitive(pBloom, m_pHDRShader, gMatrixIdentity,
                                       RedColor::WHITE, 0x200, 0, 0, 0);
        if (i < m_numBloomPasses - 1)
        {
            RedTexture* pTemp = pSource;
            pSource = pDest;
            pDest = pTemp;
        }
    }
    pBloom->Release();

    pPrimitive = pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x201, 16, 4, 0, false);
    pVerts = (float*)pPrimitive->BeginVertexData();
    if (!pVerts)
    {
        return;
    }
    pVerts[0] = viewport.fOffsetX;
    pVerts[1] = viewport.fOffsetY;
    pVerts[2] = fOffset;
    pVerts[3] = fOffset;
    pVerts[4] = viewport.fWidth + viewport.fOffsetX;
    pVerts[5] = viewport.fOffsetY;
    pVerts[6] = fDownSize * viewport.fWidth + fOffset;
    pVerts[7] = fOffset;
    pVerts[8] = viewport.fOffsetX;
    pVerts[9] = viewport.fHeight + viewport.fOffsetY;
    pVerts[10] = fOffset;
    pVerts[11] = fDownSize * viewport.fHeight + fOffset;
    pVerts[12] = viewport.fWidth + viewport.fOffsetX;
    pVerts[13] = viewport.fHeight + viewport.fOffsetY;
    pVerts[14] = fDownSize * viewport.fWidth + fOffset;
    pVerts[15] = fDownSize * viewport.fHeight + fOffset;
    pPrimitive->EndVertexData();

    m_pHDRShader->SetTextures(pDest, 0);
    m_pHDRShader->SetMode(pcHDRShader::HDR_MODE_SCALEANDBLOOM);
    m_pHDRShader->SetGlowFactor(m_glowFactor);
    RedRenderer::pcRenderPrimitive(pPrimitive, m_pHDRShader, gMatrixIdentity,
                                   RedColor::WHITE, 0x200, 0, 0, 0);
    pPrimitive->Release();
}

// FUNCTION: SWBF2 0x00419950
void HDREffect::pcCopyBackBuffer(const RedTexture* pTexture) const
{
    float left, top, right, bottom;
    RedRenderer::pcGetViewportExtents(left, top, right, bottom);
    RedRenderer::pcCopyBackBuffer(0, pTexture, 0, "hdr sky");
}
