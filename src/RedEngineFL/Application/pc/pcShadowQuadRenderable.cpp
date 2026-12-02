#include "pcShadowQuadRenderable.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "PebbleFL/Common/PblVector.h"

#include "RedEngineFL/Application/pc/pcRenderStateHelpers.h"

#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcRedStencilShadow.h"

#include "RedEngineFL/Memory/engineAlloc.h"
#include "PebbleFL/Common/PblRef.h"

#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/PC/pcRedAutoSettings.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcFilterCopyShader.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcClearShader.h"
#include "PebbleFL/Common/PblHashTable.h"

#include <stddef.h>
#include "PebbleFL/pc/pcD3dxMath.h"

#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/RedLight.h"

 
 
 

// GLOBAL: SWBF2 0x00784440
// __xmm@000000003f0000000000000000000000

// GLOBAL: SWBF2 0x009c893c
pcShadowQuadRenderable* pcShadowQuadRenderable::s_pInstance;

// SYNTHETIC: SWBF2 0x004094c0
// `dynamic initializer for 'kuiFilterShader''

// GLOBAL: SWBF2 0x009c8948
// kuiFilterShader
// STRING: SWBF2 0x00784420
static const unsigned int kuiFilterShader = PblHash("FilterCopy");

// SYNTHETIC: SWBF2 0x004094a0
// `dynamic initializer for 'kuiClearShader''

// GLOBAL: SWBF2 0x009c8944
// kuiClearShader
static const unsigned int kuiClearShader = PblHash("Clear");

static void __cdecl ShadowQuadReset(ResetFlagsT eFlags)
{
    pcShadowQuadRenderable* pQuad = pcShadowQuadRenderable::Instance();
    RedTexture* pSky = RedRenderer::pcGetBuffer(PC_BUFFER_SKY);
    if (!pQuad || !pSky)
    {
        return;
    }
    if (eFlags & RESETFLAGS_FREE_RESOURCES)
    {
        delete pQuad->m_pShadowTex;
        pQuad->m_pShadowTex = 0;
    }
    if (eFlags & RESETFLAGS_CREATE_RESOURCES)
    {
        RedSurfaceInfo present;
        RedRenderer::pcGetPresentInfo(present);
        if (!pQuad->m_pShadowTex &&
            !DisplayLogic::ShadowQuadSharesSky(present.uiWidth, present.uiHeight,
                                               (unsigned int)present.eMultiSample,
                                               RedVideoConfig::VidMode_IsDriverMultisampling(),
                                               pSky->m_uiWidth, pSky->m_uiHeight))
        {
            pQuad->m_pShadowTex = new RedTexture(pSky->m_uiWidth, pSky->m_uiHeight, pSky->m_format,
                                                 1, RED_USAGE_RENDERTARGET, RED_POOL_DEFAULT, 0);
        }
    }
}

// FUNCTION: SWBF2 0x006fbdf0
pcShadowQuadRenderable::pcShadowQuadRenderable()
    : Renderable(RENDERABLE_POSTSHADOW)
{
    m_pPrimitive = 0;
    m_pShadowShader = 0;
    m_pFilterShader = 0;
    m_pScreenShader = 0;
    m_pShadowTex = 0;
    m_blurEnable = false;
}

// FUNCTION: SWBF2 0x006fbe30
pcShadowQuadRenderable::~pcShadowQuadRenderable()
{
    if (m_pPrimitive)
    {
        PblRef* p = (PblRef*)m_pPrimitive;
        p->Release();
        m_pPrimitive = 0;
    }
    if (m_pShadowShader)
    {
        PblRef* p = (PblRef*)m_pShadowShader;
        p->Release();
        m_pShadowShader = 0;
    }
    if (m_pFilterShader)
    {
        PblRef* p = (PblRef*)m_pFilterShader;
        p->Release();
        m_pFilterShader = 0;
    }
    if (m_pScreenShader)
    {
        PblRef* p = (PblRef*)m_pScreenShader;
        p->Release();
        m_pScreenShader = 0;
    }
}

// FUNCTION: SWBF2 0x006fbf90
void pcShadowQuadRenderable::Cleanup()
{
    Deactivate();
    RedRenderer::pcUnregisterResetFunction(&ShadowQuadReset);
    if (m_pPrimitive)
    {
        PblRef* p = (PblRef*)m_pPrimitive;
        p->Release();
        m_pPrimitive = 0;
    }
    if (m_pShadowShader)
    {
        PblRef* p = (PblRef*)m_pShadowShader;
        p->Release();
        m_pShadowShader = 0;
    }
    if (m_pFilterShader)
    {
        PblRef* p = (PblRef*)m_pFilterShader;
        p->Release();
        m_pFilterShader = 0;
    }
    if (m_pScreenShader)
    {
        PblRef* p = (PblRef*)m_pScreenShader;
        p->Release();
        m_pScreenShader = 0;
    }
    if (m_pShadowTex)
    {
        delete m_pShadowTex;
        m_pShadowTex = 0;
    }
}

// FUNCTION: SWBF2 0x006fc0a0
void pcShadowQuadRenderable::Init()
{
    m_pShadowShader = pcRedShader::Create(0x9296fc1a /* "ShadowQuad" */, 2, 0, 0, 0,
                                          RedColor::WHITE, RedColor::BLACK, 32.0f);
    m_pFilterShader = (pcFilterCopyShader*)pcRedShader::Create(
        kuiFilterShader, 0x202, 0, 0, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
    m_pScreenShader = (pcClearShader*)pcRedShader::Create(
        kuiClearShader, 3, 0, 0, 0x80000, RedColor::WHITE, RedColor::BLACK, 32.0f);

    m_pPrimitive = pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 2, 0xc, 4, 0, true);
    PblVector3* pVerts = (PblVector3*)m_pPrimitive->BeginVertexData();
    if (!pVerts)
    {
        return;
    }

    pVerts[0] = PblVector3(-1.0f, -1.0f, 1.0f);
    pVerts[1] = PblVector3(1.0f, -1.0f, 1.0f);
    pVerts[2] = PblVector3(-1.0f, 1.0f, 1.0f);
    pVerts[3] = PblVector3(1.0f, 1.0f, 1.0f);
    m_pPrimitive->EndVertexData();

    RedSurfaceInfo backInfo;
    RedSurfaceInfo bufferInfo;
    RedRenderer::pcGetSurfaceInfo(RedRenderer::pcGetBuffer(PC_BUFFER_SKY), backInfo, bufferInfo);

    if (DisplayLogic::ShadowQuadSharesSky(backInfo.uiWidth, backInfo.uiHeight,
                                          (unsigned int)backInfo.eMultiSample,
                                          RedVideoConfig::VidMode_IsDriverMultisampling(),
                                          bufferInfo.uiWidth, bufferInfo.uiHeight))
    {
        m_pShadowTex = 0;
    }
    else
    {
        m_pShadowTex = new RedTexture(bufferInfo.uiWidth, bufferInfo.uiHeight,
                                      bufferInfo.eFormat, 1, RED_USAGE_RENDERTARGET,
                                      RED_POOL_DEFAULT, 0);
    }
    RedRenderer::pcRegisterResetFunction(&ShadowQuadReset);

    Activate(-9997);
    m_blurEnable = false;
}

 
 
 
 
 
 
 
 

// FUNCTION: SWBF2 0x006fc2e0
void pcShadowQuadRenderable::Render(unsigned int value) const
{
    if (!RedStencilShadow::GetShadowEnable())
    {
        RedDropShadowManager::Render(value);
        return;
    }

    if (RedRenderer::pcGetRenderCaps().pipeline == PIPELINE_FIXED)
    {
        RedRenderer::pcRenderPrimitive(m_pPrimitive,
                                       m_pShadowShader,
                                       gMatrixIdentity,
                                       RedColor(RedColor::BLACK, 0x80), 0x200,
                                       0, 0, 0);
        RedDropShadowManager::Render(value | 0x200);
        return;
    }

    RedViewport viewport;
    RedRenderer::pcGetViewport(viewport);
    RedTexture* pSavedTarget = RedRenderer::pcGetRenderTarget();
    RedDepthSurface* pSavedDepth = RedRenderer::pcGetDepthTarget();

    RedTexture* target = (RedTexture*)m_pShadowTex;

    if (!target)
    {
        target = RedRenderer::pcGetBuffer(PC_BUFFER_SKY);
        RedRenderer::pcSetRenderTarget(target, pSavedDepth);
    }

    float left;
    float top;
    float right;
    float bottom;
    RedRenderer::pcGetViewportExtents(left, top, right, bottom);

    PblMatrix scaleOffset(
        PblVector4{ viewport.fWidth * 0.5f, 0.0f, 0.0f, 0.0f },
        PblVector4{ 0.0f, viewport.fHeight * 0.5f, 0.0f, 0.0f },
        PblVector4{ 0.0f, 0.0f, 0.5f, 0.0f },
        PblVector4{ viewport.fWidth * 0.5f + viewport.fOffsetX +
                         RedRenderer::pcHalfPixel() / (float)target->m_uiWidth,
                     viewport.fHeight * 0.5f + viewport.fOffsetY +
                         RedRenderer::pcHalfPixel() / (float)target->m_uiHeight,
                     0.0f, 1.0f });

    const RedCamera* camera = RedRenderer::GetCamera();
    PblMatrix shadowMatrix = camera->_MatrixInverse * RedRenderer::GetProjectionMatrix() * scaleOffset;
    RedShadowMap::SetScreenSpaceShadowMap((RedTexture*)target, shadowMatrix);

    RedShadowMap::_uiShadowMapWrapMode = 3;

    pcRedPrimitive* mesh =
        pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 3, 0x10, 4, 0, false);
    PblVector4* vertex = (PblVector4*)mesh->BeginVertexData();
    if (!vertex)
    {
        return;
    }

    vertex[0].Set(left, top, 0.0f, 1.0f);
    vertex[1].Set(left, bottom, 0.0f, 1.0f);
    vertex[2].Set(right, top, 0.0f, 1.0f);
    vertex[3].Set(right, bottom, 0.0f, 1.0f);
    mesh->EndVertexData();

    RedRenderer::pcFlush(0);
    RedRenderer::pcSetRenderState(RED_RS_COLORWRITEENABLE, RED_COLORWRITEENABLE_ALPHA);

    RedRenderer::pcRenderPrimitive(mesh, m_pScreenShader,
                                   gMatrixIdentity,
                                   RedColor(0, 0, 0, 0xff), 0x200, 0,
                                   0, 0);

    float alpha = RedRenderer::GetShadowIntensity() * 255.0f;
    RedRenderer::pcRenderPrimitive(m_pPrimitive,
                                   m_pShadowShader,
                                   gMatrixIdentity,
                                   RedColor(RedColor::BLACK, (unsigned char)(int)alpha), 0x200, 0,
                                   0, 0);
    RedDropShadowManager::Render(value | 0x200);

    if (target == (RedTexture*)m_pShadowTex)
    {
        RECT source = { (int)left, (int)top, (int)right, (int)bottom };
        RECT dest = { 0, 0, (int)target->m_uiWidth, (int)target->m_uiHeight };

        RedRenderer::pcCopyBackBuffer(&source, target, &dest);

        RedRenderer::pcRenderPrimitive(mesh,
                                       m_pScreenShader,
                                       gMatrixIdentity,
                                       RedColor(0, 0, 0, 0), 0x200,
                                       0, 0, 0);
    }

    mesh->Release();
    RedRenderer::pcSetRenderTarget(pSavedTarget, pSavedDepth);
    RedRenderer::pcSetViewport(viewport);
    RedRenderer::pcFlush(0);
    RedRenderer::pcSetRenderState(RED_RS_COLORWRITEENABLE, 0xf);
}
