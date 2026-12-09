#pragma init_seg(lib)

#include "PebbleFL/pc/pcD3dxMath.h"
#include "RedEngineFL/Util/RedCommandConsole.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcStencilShadowShader.h"
#include "RedEngineFL/Application/RedTerrain.h"
#include "pcRedParticle.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include <string.h>
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Util/RedLodManager.h"
#include "RedEngineFL/Util/RedRegion.h"
#include "RedEngineFL/Util/RedSceneManager.h"
#include "RedEngineFL/Application/pc/pcRenderStateHelpers.h"
#include "pcShadowQuadRenderable.h"
#include <float.h>
#include "RedEngineFL/Interface/RedBitmapElement.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "pcFLRender.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/Graphics/PC/pcRedPrimitive.h"
#include "RedEngineFL/Graphics/PC/pcRedShader.h"
#include "RedEngineFL/Graphics/PC/pcRedStencilShadow.h"
#include "RedEngineFL/Graphics/PC/Shaders/pcClearShader.h"
#include "Battlefront2/Source/GameMovie.h"
#include "RedEngineFL/Application/pc/pcRenderHelpers.h"
#include <math.h>

// GLOBAL: SWBF2 0x007de9c0
bool enableReflection = true;

// GLOBAL: SWBF2 0x007de9c1
bool bReflectionsEnable = true;

// GLOBAL: SWBF2 0x007de9c2
bool gEnable = true;

namespace FLRenderer
{
extern bool m_bFarSceneEnable[1];
}

// GLOBAL: SWBF2 0x007de9c3
bool FLRenderer::m_bFarSceneEnable[1] = { true };

// GLOBAL: SWBF2 0x007de9c4
int FAR_SCENE_IMMEDIATE_MODE = 32;
// GLOBAL: SWBF2 0x007de9c8
int REFLECTION_SCENE_IMMEDIATE_MODE = 32;

// GLOBAL: SWBF2 0x008f6d98
bool bReflectionsDraw;

// GLOBAL: SWBF2 0x008f6ded
bool NearScenePushInf;

// SYNTHETIC: SWBF2 0x00407870
// `dynamic initializer for 'g_Enable''
static RedCommandConsole g_Enable("Interface.Enable", MultiVar(&gEnable));

// SYNTHETIC: SWBF2 0x00407840
// `dynamic initializer for 'cvReflectionsEnable''
static RedCommandConsole cvReflectionsEnable("Reflections.Enable", MultiVar(&bReflectionsEnable));

// SYNTHETIC: SWBF2 0x00407810
// `dynamic initializer for 'cvReflectionsDraw''
static RedCommandConsole cvReflectionsDraw("Reflections.Draw", MultiVar(&bReflectionsDraw));

// SYNTHETIC: SWBF2 0x00407950
// FLRenderer::`dynamic initializer for 'm_curFrameReflections''

// GLOBAL: SWBF2 0x008f70a0
// FLRenderer::m_curFrameReflections
FLRenderer::ReflectionT FLRenderer::m_curFrameReflections[255];

// SYNTHETIC: SWBF2 0x00407930
// FLRenderer::`dynamic initializer for 'mCursorImage''
// SYNTHETIC: SWBF2 0x00769880
// FLRenderer::`dynamic atexit destructor for 'mCursorImage''

// GLOBAL: SWBF2 0x008f6ef0
// FLRenderer::mCursorImage
RedBitmapElement FLRenderer::mCursorImage;

// SYNTHETIC: SWBF2 0x00407910
// FLRenderer::`dynamic initializer for 'mCursorGroup''
// SYNTHETIC: SWBF2 0x00769870
// FLRenderer::`dynamic atexit destructor for 'mCursorGroup''

// GLOBAL: SWBF2 0x008f7000
// FLRenderer::mCursorGroup
RedScreenGroupElement FLRenderer::mCursorGroup;
// SYNTHETIC: SWBF2 0x004078a0
// `dynamic initializer for 'cvarNearScenePushInf''
static RedCommandConsole cvarNearScenePushInf("nearScene.PushInfinite", MultiVar(&NearScenePushInf));

// SYNTHETIC: SWBF2 0x004077e0
// `dynamic initializer for 's_cvRenderFarScene''
static RedCommandConsole s_cvRenderFarScene("render.FarScene", MultiVar(&FLRenderer::m_bFarSceneEnable[0]));

// SYNTHETIC: SWBF2 0x004077b0
// `dynamic initializer for '_enableReflection''
static RedCommandConsole _enableReflection("render.Reflections", MultiVar(&enableReflection));

namespace FLRenderer
{
void AddInterfaceElement(RedScreenGroupElement* pElement, float fX, float fY,
                         bool bUseSafeZone);
}

// FUNCTION: SWBF2 0x006bb350
void FLRenderer::AddInterfaceElement(RedScreenGroupElement* pElement, float fX,
                                     float fY, bool bUseSafeZone)
{
    pElement->m_fScreenRelativeX = fX;
    pElement->m_fScreenRelativeY = fY;
    pElement->SetUseSafezone(bUseSafeZone);

    RedInterfaceScreen::s_screenFull.AddElement(pElement);
}

extern bool g_bNoRender;


// GLOBAL: SWBF2 0x007de9dc
PblList<ReflectionRegion> ReflectionRegion::s_List;

// GLOBAL: SWBF2 0x007dea30
PblList<ReflectionRegion> ReflectionRegion::s_VisibleList;

// GLOBAL: SWBF2 0x007dea48
FLRenderer::RenderableList FLRenderer::_RenderableLists[NUM_RENDERABLE_PHASES];

// GLOBAL: SWBF2 0x007deb38

FLRenderer::TransitionT sViewTransitions[2] = {
    { { 0, 0, 0, 0 }, { 0 }, 0.0f, { 0, 0, 0, 0 }, 0.0f, 0.0f, 1.0f, 1.0f },
    { { 0, 0, 0, 0 }, { 0 }, 0.0f, { 0, 0, 0, 0 }, 0.0f, 0.0f, 1.0f, 1.0f },
};

// GLOBAL: SWBF2 0x008f6d99
bool FLRenderer::m_bEnableFadeAdjustWithZoom;
// GLOBAL: SWBF2 0x008f6d9a
bool FLRenderer::m_bSceneEnable[1];
namespace FLRenderer
{

// GLOBAL: SWBF2 0x008f6d9b
bool m_bInterfaceEnable[1];
}
namespace FLRenderer
{
extern float m_fWorldFogStart;
}
namespace FLRenderer
{
extern float m_fWorldFogEnd;
}
namespace FLRenderer
{
extern RedColor m_colorReflectionFog;
}

// FUNCTION: SWBF2 0x006beac0
void FLRenderer::RenderableList::RenderReflections(unsigned int uiFlags) const
{
    for (Itor it(this); it; ++it)
    {
        if (it->IsReflected())
        {
            it->Render(uiFlags | 0x200000);
        }
    }
}

// FUNCTION: SWBF2 0x006bf020
void FLRenderer::SetFadeAdjustWithZoom(bool bEnable)
{
    m_bEnableFadeAdjustWithZoom = bEnable;
}

// FUNCTION: SWBF2 0x006bf110
void FLRenderer::SetInterfaceEnable(unsigned int uiView, bool bEnable)

{
    FLRenderer::m_bInterfaceEnable[uiView] = bEnable;
}

// FUNCTION: SWBF2 0x006bf220
void FLRenderer::SetReflectionFogColor(const RedColor& color)
{
    FLRenderer::m_colorReflectionFog = color;
}

// FUNCTION: SWBF2 0x006bf300
void FLRenderer::SetWorldFogRange(float fStart, float fEnd)
{
    FLRenderer::m_fWorldFogStart = fStart;
    FLRenderer::m_fWorldFogEnd = fEnd;
}

// FUNCTION: SWBF2 0x006bf840
RedTexture* FLRenderer::pcGetReflectionTexture(char)
{
    return m_reflectionRenderTarget;
}

static const unsigned int kReflectionW = 512;
static const unsigned int kReflectionH = 256;
static const unsigned int kPreviousFrameW = 512;
static const unsigned int kPreviousFrameH = 256;

void FLRenderer::pcGetEffectTargetSize(unsigned int uiRetailW, unsigned int uiRetailH,
                                       unsigned int& uiWidth, unsigned int& uiHeight)
{
    const DisplayLogic::BufferSize kSize = DisplayLogic::EffectTargetSize(
        uiRetailW, uiRetailH, RedRenderer::m_d3dpp.BackBufferHeight,
        RedRenderer::m_deviceCaps.MaxTextureWidth, RedRenderer::m_deviceCaps.MaxTextureHeight);
    uiWidth = kSize.uiW;
    uiHeight = kSize.uiH;
}

// FUNCTION: SWBF2 0x006bf690
void ReflectionRegion::_UpdateReflectionMatrix()
{
    m_reflectionMat = gMatrixIdentity;
    const float inverse = 1.0f / ((m_reflectionPlane.GetA() * m_reflectionPlane.GetA() +
                                   m_reflectionPlane.GetB() * m_reflectionPlane.GetB()) +
                                  m_reflectionPlane.GetC() * m_reflectionPlane.GetC());
    m_reflectionMat.m[0][0] = ((m_reflectionPlane.GetB() * m_reflectionPlane.GetB() -
                                m_reflectionPlane.GetA() * m_reflectionPlane.GetA()) +
                               m_reflectionPlane.GetC() * m_reflectionPlane.GetC()) * inverse;
    m_reflectionMat.m[0][1] = (inverse * -2.0f * m_reflectionPlane.GetA()) * m_reflectionPlane.GetB();
    m_reflectionMat.m[0][2] = (inverse * -2.0f * m_reflectionPlane.GetA()) * m_reflectionPlane.GetC();
    m_reflectionMat.m[1][0] = (inverse * -2.0f * m_reflectionPlane.GetA()) * m_reflectionPlane.GetB();
    m_reflectionMat.m[1][1] = ((m_reflectionPlane.GetA() * m_reflectionPlane.GetA() -
                                m_reflectionPlane.GetB() * m_reflectionPlane.GetB()) +
                               m_reflectionPlane.GetC() * m_reflectionPlane.GetC()) * inverse;
    m_reflectionMat.m[1][2] = (inverse * -2.0f * m_reflectionPlane.GetB()) * m_reflectionPlane.GetC();
    m_reflectionMat.m[2][0] = (inverse * -2.0f * m_reflectionPlane.GetA()) * m_reflectionPlane.GetC();
    m_reflectionMat.m[2][1] = (inverse * -2.0f * m_reflectionPlane.GetB()) * m_reflectionPlane.GetC();
    m_reflectionMat.m[2][2] = ((m_reflectionPlane.GetA() * m_reflectionPlane.GetA() +
                                m_reflectionPlane.GetB() * m_reflectionPlane.GetB()) -
                               m_reflectionPlane.GetC() * m_reflectionPlane.GetC()) * inverse;
    m_reflectionMat.m[3][0] = (inverse * -2.0f * m_reflectionPlane.GetA()) * m_reflectionPlane.GetD();
    m_reflectionMat.m[3][1] = (inverse * -2.0f * m_reflectionPlane.GetB()) * m_reflectionPlane.GetD();
    m_reflectionMat.m[3][2] = (inverse * -2.0f * m_reflectionPlane.GetC()) * m_reflectionPlane.GetD();
}

// GLOBAL: SWBF2 0x008f6da0
RedViewport FLRenderer::m_Viewport[1];
// GLOBAL: SWBF2 0x008f6db0
RedCamera* FLRenderer::m_pViewCamera[1];
// GLOBAL: SWBF2 0x008f6db4
unsigned int FLRenderer::mView;
// GLOBAL: SWBF2 0x008f6db8
unsigned int FLRenderer::mViewCount;
// GLOBAL: SWBF2 0x008f6dbc
float fl_fog_start;
// GLOBAL: SWBF2 0x008f6dc0
float fl_fog_end;
namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6dc4
float m_fWorldFogStart;
}
namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6dc8
float m_fWorldFogEnd;
}
// GLOBAL: SWBF2 0x008f6dcc
float FLRenderer::m_fViewNearPlane;
// GLOBAL: SWBF2 0x008f6dd0
float FLRenderer::m_fViewNearSceneFadeStart[2];
// GLOBAL: SWBF2 0x008f6dd8
float FLRenderer::m_fViewNearSceneFadeEnd[2];
// GLOBAL: SWBF2 0x008f6de0
float FLRenderer::m_fViewFarPlane[2];
namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6de8
float m_fNearSceneRangeFactor;
}
// GLOBAL: SWBF2 0x008f6dec

bool sFarSceneRangeEnabled[1];
// GLOBAL: SWBF2 0x008f6df0
RedInterfaceScreen* FLRenderer::m_pViewInterfaceScreen[1];
// GLOBAL: SWBF2 0x008f6df4
ReflectionRegionFactory* FLRenderer::m_pReflectionRegionFactory;
// GLOBAL: SWBF2 0x008f6df8
RedTexture* FLRenderer::m_reflectionRenderTarget;
namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6dfc
RedDepthSurface* m_reflectionDepthBuffer;
}
namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6e00
RedDepthSurface* m_FarSceneDepthBuffer;
}
// GLOBAL: SWBF2 0x008f6ed0
unsigned int FLRenderer::m_numCurFrameReflections;
// GLOBAL: SWBF2 0x008f6ed4
RedTexture* FLRenderer::m_previousFrameTex;
// GLOBAL: SWBF2 0x008f6ed8
RedFormat FLRenderer::m_formatReflectionTarget_Medium;
// GLOBAL: SWBF2 0x008f6edc
RedFormat FLRenderer::m_formatReflectionDepth_Medium;
// GLOBAL: SWBF2 0x008f6ff0
RedColor FLRenderer::m_colorFog;
namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6ff4
RedColor m_colorReflectionFog;
}
// FUNCTION: SWBF2 0x006bb240
FLRenderer::ReflectionT::ReflectionT()
{
}

// TEMPLATE: SWBF2 0x006bb280
// PblOrderedList<Renderable,int>::Add
template void PblOrderedList<Renderable, int>::Add(PblOrderedList<Renderable, int>::Node*, Renderable*, int);

// FUNCTION: SWBF2 0x006bb2e0
void FLRenderer::RenderableList::Add(Renderable* pRenderable, int iOrder)
{
    PblOrderedList<Renderable, int>::Add(&pRenderable->_RenderableNode, pRenderable, iOrder);
}

bool FLRenderer::pcGetReflectionDepthSize(unsigned int& uiWidth, unsigned int& uiHeight)
{
    RedGpuSurfaceDesc kDesc;
    memset(&kDesc, 0, sizeof(kDesc));
    if (!m_reflectionDepthBuffer ||
        FAILED(RedGetBackend().GetDesc((RedGpuSurface*)m_reflectionDepthBuffer, &kDesc)))
    {
        return false;
    }
    uiWidth = kDesc.Width;
    uiHeight = kDesc.Height;
    return true;
}

static void LayoutViewScreen(unsigned int uiView)
{
    const RedViewport& rViewport = FLRenderer::m_Viewport[uiView];
    FLRenderer::m_pViewInterfaceScreen[uiView]->SetDimensions(
        (unsigned int)((float)RedInterfaceScreen::GetScreenWidth() * rViewport.fWidth),
        (unsigned int)((float)RedInterfaceScreen::GetScreenHeight() * rViewport.fHeight));

    float fMarginX = 0.5f - RedInterfaceScreen::s_screenFull.m_fSafeZoneWidth * 0.5f;
    float fMarginY = 0.5f - RedInterfaceScreen::s_screenFull.m_fSafeZoneHeight * 0.5f;
    float fLeft = (fMarginX >= rViewport.fOffsetX) ? fMarginX : rViewport.fOffsetX + 0.01f;
    float fTop = (fMarginY >= rViewport.fOffsetY) ? fMarginY : rViewport.fOffsetY + 0.01f;
    float fLimitX = 1.0f - fMarginX;
    float fLimitY = 1.0f - fMarginY;
    float fRight = rViewport.fOffsetX + rViewport.fWidth;
    fRight = (fRight >= fLimitX) ? fLimitX : fRight - 0.01f;
    float fBottom = rViewport.fOffsetY + rViewport.fHeight;
    fBottom = (fBottom >= fLimitY) ? fLimitY : fBottom - 0.01f;

    FLRenderer::m_pViewInterfaceScreen[uiView]->SetSafeZone(
        (fRight - fLeft) / rViewport.fWidth,
        (fBottom - fTop) / rViewport.fHeight,
        (fLeft - rViewport.fOffsetX) / rViewport.fWidth,
        (fTop - rViewport.fOffsetY) / rViewport.fHeight);
}

struct FirstPersonFov
{
    const RedCamera* pCamera;
    float fViewTanW;
    float fViewTanH;
    float fTanW;
    float fTanH;
};

static FirstPersonFov sFirstPersonFov[2];
static const FirstPersonFov* sFirstPersonPass;

static FirstPersonFov* FindFirstPersonFov(const RedCamera* pCamera)
{
    for (unsigned int i = 0; i < sizeof(sFirstPersonFov) / sizeof(sFirstPersonFov[0]); ++i)
    {
        if (sFirstPersonFov[i].pCamera == pCamera)
        {
            return &sFirstPersonFov[i];
        }
    }
    return 0;
}

void FLRenderer::SetFirstPersonTangents(const RedCamera* pCamera, float fViewTanW, float fViewTanH,
                                        float fTanW, float fTanH)
{
    FirstPersonFov* pFov = FindFirstPersonFov(pCamera);
    if (!pFov)
    {
        pFov = FindFirstPersonFov(0);
    }
    if (!pFov)
    {
        return;
    }
    pFov->pCamera = pCamera;
    pFov->fViewTanW = fViewTanW;
    pFov->fViewTanH = fViewTanH;
    pFov->fTanW = fTanW;
    pFov->fTanH = fTanH;
}

static const FirstPersonFov* RemappedFov(const RedCamera* pCamera)
{
    const FirstPersonFov* pFov = pCamera ? FindFirstPersonFov(pCamera) : 0;
    if (!pFov || pFov->fViewTanW != pCamera->_fUnzoomedTanHalfFOVWidth ||
        pFov->fViewTanH != pCamera->_fUnzoomedTanHalfFOVHeight ||
        (pFov->fTanW == pFov->fViewTanW && pFov->fTanH == pFov->fViewTanH))
    {
        return 0;
    }
    return pFov;
}

static PblVector3 RemapToView(const FirstPersonFov* pFov, const RedCamera* pCamera,
                              const PblVector3& vPoint)
{
    PblVector3 vCamera = pCamera->TransformWorldPointToCameraSpace(vPoint);
    vCamera.x *= pFov->fViewTanW / pFov->fTanW;
    vCamera.y *= pFov->fViewTanH / pFov->fTanH;
    return pCamera->GetMatrix().ApplyTransform(vCamera);
}

bool FLRenderer::FirstPersonPassRemapped()
{
    return sFirstPersonPass != 0;
}

PblVector3 FLRenderer::FirstPersonPassToView(const PblVector3& vPoint)
{
    if (!sFirstPersonPass)
    {
        return vPoint;
    }
    return RemapToView(sFirstPersonPass, m_pViewCamera[mView], vPoint);
}

bool FLRenderer::FirstPersonViewShift(const PblVector3& vPoint, PblVector3& vShift)
{
    const RedCamera* pCamera = mView < mViewCount ? m_pViewCamera[mView] : 0;
    const FirstPersonFov* pFov = RemappedFov(pCamera);
    if (!pFov || pCamera->GetZoom() != 1.0f)
    {
        return false;
    }
    vShift = RemapToView(pFov, pCamera, vPoint) - vPoint;
    return true;
}

// FUNCTION: SWBF2 0x006bb8c0
unsigned int FLRenderer::AddView(const RedViewport& rViewport, RedCamera* pCamera)
{
    unsigned int uiView;
    for (uiView = 0; uiView < mViewCount; uiView++)
    {
        if (!m_pViewCamera[uiView])
        {
            break;
        }
    }
    if (uiView >= 1)
    {
        return (unsigned int)-1;
    }
    if (mViewCount <= uiView)
    {
        mViewCount = uiView + 1;
    }

    m_Viewport[uiView] = rViewport;
    m_pViewCamera[uiView] = pCamera;
    m_pViewCamera[uiView]->SetNearFarPlane(GetNearPlane(), GetNearSceneFadeEnd());
    FLRenderer::m_bInterfaceEnable[uiView] = true;
    m_bSceneEnable[uiView] = true;

    LayoutViewScreen(uiView);
    return uiView;
}

void FLRenderer::RefreshViewScreens()
{
    for (unsigned int uiView = 0; uiView < mViewCount; uiView++)
    {
        if (m_pViewCamera[uiView] && m_pViewInterfaceScreen[uiView])
        {
            LayoutViewScreen(uiView);
        }
    }
}

// FUNCTION: SWBF2 0x006bc6b0
float FLRenderer::GetNearPlane()
{
    return m_fViewNearPlane;
}

static inline void ClampToUnit(float& f)
{
    if (0.0f > f)
    {
        f = 0.0f;
    }
    else if (f > 1.0f)
    {
        f = 1.0f;
    }
}

// FUNCTION: SWBF2 0x006bc6c0
float FLRenderer::GetNearSceneFadeEnd()
{
    float fFactor = RedRenderer::pcGetRenderOptions().mNearSceneFadeFactor;
    ClampToUnit(fFactor);
    return (m_fViewNearSceneFadeEnd[1] - m_fViewNearSceneFadeEnd[0]) * fFactor +
           m_fViewNearSceneFadeEnd[0];
}

// FUNCTION: SWBF2 0x006bc7a0
unsigned int FLRenderer::GetViewportCount()
{
    return mViewCount;
}

// FUNCTION: SWBF2 0x006bc7b0
void FLRenderer::Init(bool bUberMode)
{
    RedSceneManager::Init();

    RedLodManager::Init(4);
    const int iFactor = (int)RedLodManager::GetBudgetFactor();
    RedLodManager::SetClassMaxCost(2, 100, 18000, 0, 1000, 40000);
    RedLodManager::SetFadeSpeed(2, 10.0f);
    RedLodManager::SetClassLodHint(2, 100, 0, 0);
    RedLodManager::SetClassMaxCost(1, 600 * iFactor, 100000 * iFactor, 22000 * iFactor, 22000 * iFactor,
                                    40000 * iFactor);
    RedLodManager::SetFadeSpeed(1, 5.0f);
    RedLodManager::SetClassLodHint(1, 12000, 2000, 1000);
    if (bUberMode)
    {
        RedLodManager::SetClassMaxCost(3, 1500 * iFactor, 10000, 10000, 10000, 40000);
    }
    else
    {
        RedLodManager::SetClassMaxCost(3, 300 * iFactor, 1000, 1000, 1000, 40000);
    }
    RedLodManager::SetFadeSpeed(3, 10.0f);
    RedLodManager::SetClassMaxCost(0, 200, 50000, 3000, 3000, 40000);
    RedLodManager::SetFadeSpeed(0, 5.0f);
    RedLodManager::SetClassLodHint(0, 5000, 200, 100);

    RedRenderer::pcSetClearColor(RedColor::BLACK);
    RedLight::InitSys();

    m_fViewNearSceneFadeStart[0] = 72.0f;
    m_fViewNearSceneFadeEnd[0] = 120.0f;
    m_fViewNearSceneFadeStart[1] = 300.0f;
    m_fViewNearSceneFadeEnd[1] = 500.0f;
    m_fViewNearPlane = 0.69901854f;
    m_fViewFarPlane[0] = 1500.0f;
    m_fViewFarPlane[1] = 3000.0f;
    m_colorFog = RedColor::BLACK;
    FLRenderer::m_colorReflectionFog = RedColor::BLACK;
    fl_fog_start = 0.0f;
    fl_fog_end = 0.0f;
    FLRenderer::m_fWorldFogStart = 0.0f;
    FLRenderer::m_fWorldFogEnd = 0.0f;
    FLRenderer::m_fNearSceneRangeFactor = 1.0f;
    m_bEnableFadeAdjustWithZoom = true;
    m_Viewport[0].fOffsetY = 0.0f;
    m_Viewport[0].fOffsetX = 0.0f;
    m_Viewport[0].fWidth = 1.0f;
    m_Viewport[0].fHeight = 1.0f;
    m_pViewCamera[0] = 0;
    m_bSceneEnable[0] = true;
    FLRenderer::m_bInterfaceEnable[0] = true;
    sFarSceneRangeEnabled[0] = true;

    m_pViewInterfaceScreen[0] = new RedInterfaceScreen;
    m_reflectionRenderTarget = 0;
    FLRenderer::m_reflectionDepthBuffer = 0;
    FLRenderer::m_FarSceneDepthBuffer = 0;

    if (!g_bNoRender)
    {
        unsigned int uiPrevW = 0;
        unsigned int uiPrevH = 0;
        pcGetEffectTargetSize(kPreviousFrameW, kPreviousFrameH, uiPrevW, uiPrevH);
        m_previousFrameTex = new RedTexture(uiPrevW, uiPrevH, RED_FMT_A8R8G8B8, 1,
                                            RED_USAGE_RENDERTARGET, RED_POOL_DEFAULT, 0);

        if (RedRenderer::pcCheckDepthStencilMatch(RED_FMT_R5G6B5, RED_FMT_D24S8))
        {
            m_formatReflectionTarget_Medium = RED_FMT_R5G6B5;
            m_formatReflectionDepth_Medium = RED_FMT_D24S8;
        }
        else if (RedRenderer::pcCheckDepthStencilMatch(RED_FMT_R5G6B5, RED_FMT_D16))
        {
            m_formatReflectionTarget_Medium = RED_FMT_R5G6B5;
            m_formatReflectionDepth_Medium = RED_FMT_D16;
        }
        else
        {
            m_formatReflectionTarget_Medium = RED_FMT_A8R8G8B8;
            m_formatReflectionDepth_Medium = RED_FMT_D16;
        }
    }
    else
    {
        m_previousFrameTex = 0;
    }

    memset(FLRenderer::m_potentialReflections, 0, sizeof(FLRenderer::m_potentialReflections));
    memset(m_curFrameReflections, 0, sizeof(m_curFrameReflections));
    FLRenderer::m_numPotentialReflections = 0;
    m_numCurFrameReflections = 0;

    if (!g_bNoRender)
    {
        pcShadowQuadRenderable::Create();
    }

    mView = 0;
    mViewCount = 0;

    ReflectionRegion::Init();
    m_pReflectionRegionFactory = new ReflectionRegionFactory;

    RedRenderer::pcRegisterResetFunction(pcReset);
}

inline void pcShadowQuadRenderable::Create()
{
    s_pInstance = new pcShadowQuadRenderable;
    s_pInstance->Init();
}

inline void ReflectionRegion::Init()
{
    s_VisibleList.Clear();
    s_List.Clear();
}

inline void pcShadowQuadRenderable::Destroy()
{
    s_pInstance->Cleanup();
    delete s_pInstance;
    s_pInstance = 0;
}

inline void ReflectionRegion::Cleanup()
{
    s_VisibleList.Clear();
    s_List.Clear();
}

// FUNCTION: SWBF2 0x006bbc20
void FLRenderer::Cleanup()
{
    if (!g_bNoRender)
    {
        pcShadowQuadRenderable::Destroy();
    }

    RedSceneManager::Cleanup();
    RedLodManager::Cleanup();
    RedLight::DeinitSys();

    for (unsigned int i = 0; i < 10; i++)
    {
        _RenderableLists[i].Clear();
    }

    for (unsigned int i = 0; i < mViewCount; i++)
    {
        delete m_pViewInterfaceScreen[i];
        m_pViewInterfaceScreen[i] = 0;
        m_pViewCamera[i] = 0;
    }

    RedRenderer::pcUnregisterResetFunction(pcReset);

    delete m_reflectionRenderTarget;
    m_reflectionRenderTarget = 0;
    RedRenderer::pcReleaseDepthSurface(FLRenderer::m_reflectionDepthBuffer);
    RedRenderer::pcReleaseDepthSurface(FLRenderer::m_FarSceneDepthBuffer);
    delete m_previousFrameTex;
    m_previousFrameTex = 0;

    RemoveInterfaceElement(&mCursorGroup);
    mCursorGroup.RemoveElement(&mCursorImage);
    mCursorImage.Cleanup();
    HwCursor::Destroy();

    ReflectionRegion::Cleanup();
    delete m_pReflectionRegionFactory;
    m_pReflectionRegionFactory = 0;
}

// FUNCTION: SWBF2 0x006bcf50
void FLRenderer::RenderableList::Remove(Renderable* pRenderable)
{
    PblOrderedList<Renderable, int>::Remove(&pRenderable->_RenderableNode);
}

// FUNCTION: SWBF2 0x006bf030
void FLRenderer::SetFarSceneRange(float fStart, float fEnd)
{
    m_fViewFarPlane[0] = fStart;
    m_fViewFarPlane[1] = fEnd;
    for (unsigned int i = 0; i < mViewCount; ++i)
    {
        if (m_pViewCamera[i])
        {
            sFarSceneRangeEnabled[i] = fStart > 0.0f;
        }
    }
}

// FUNCTION: SWBF2 0x006bf0e0
void FLRenderer::SetFogColor(const RedColor& color)
{
    m_colorFog = color;
}

// FUNCTION: SWBF2 0x006bf0f0
void FLRenderer::SetFogRange(float fStart, float fEnd)
{
    fl_fog_start = fStart;
    fl_fog_end = fEnd;
}

// FUNCTION: SWBF2 0x006bf130
void FLRenderer::SetNearSceneRange(float fNearPlane, float fFadeStartLow, float fFadeStartHigh,
                                   float fFadeEndLow, float fFadeEndHigh)
{
    if (NearScenePushInf)
    {
        fFadeEndHigh = 100000.0f;
        fFadeEndLow = 100000.0f;
    }
    m_fViewNearPlane = fNearPlane;
    m_fViewNearSceneFadeStart[0] = fFadeStartLow > 0.0f ? fFadeStartLow : 0.0f;
    m_fViewNearSceneFadeStart[1] = fFadeStartHigh > 0.0f ? fFadeStartHigh : 0.0f;
    m_fViewNearSceneFadeEnd[0] = fFadeEndLow > 0.0f ? fFadeEndLow : 0.0f;
    m_fViewNearSceneFadeEnd[1] = fFadeEndHigh > 0.0f ? fFadeEndHigh : 0.0f;
    for (unsigned int i = 0; i < mViewCount; ++i)
    {
        if (m_pViewCamera[i])
        {
            m_pViewCamera[i]->SetNearFarPlane(GetNearPlane(), GetNearSceneFadeEnd());
        }
    }
    RedRenderer::pcSetNearSceneStart(GetNearSceneFadeStart());
    RedRenderer::pcSetNearSceneEnd(GetNearSceneFadeEnd());
}

// FUNCTION: SWBF2 0x006bf230
void FLRenderer::SetSceneEnable(unsigned int uiView, bool bEnable)
{
    m_bSceneEnable[uiView] = bEnable;
}

// FUNCTION: SWBF2 0x006bf250
void FLRenderer::SetTransitionBlurColor(int iView, RedColor const& rColor)
{
    sViewTransitions[iView].blurColor = rColor;
}

// FUNCTION: SWBF2 0x006bf270
void FLRenderer::SetTransitionBlurZoom(int iView, float fZoom)
{
    sViewTransitions[iView].blurZoom = fZoom;
}

// FUNCTION: SWBF2 0x006bf290
void FLRenderer::SetTransitionOverlayColor(int iView, RedColor const& rColor)
{
    sViewTransitions[iView].overlayColor = rColor;
}

// FUNCTION: SWBF2 0x006bf2b0
void FLRenderer::SetTransitionOverlayRect(int iView, float fX0, float fY0, float fX1, float fY1)
{
    sViewTransitions[iView].overlayX0 = fX0;
    sViewTransitions[iView].overlayY0 = fY0;
    sViewTransitions[iView].overlayX1 = fX1;
    sViewTransitions[iView].overlayY1 = fY1;
}

// FUNCTION: SWBF2 0x006bf320
void ReflectionRegion::UpdateAllVisibility(const RedCamera* pCamera)
{
    s_VisibleList.Clear();
    if (!pCamera)
    {
        return;
    }
    for (PblList<ReflectionRegion>::Itor it = s_List.Begin(); it != s_List.End(); ++it)
    {
        if (it->_IsVisible(pCamera))
        {
            s_VisibleList.AddLast(&it->m_VisibleNode, it);
        }
    }
}

// FUNCTION: SWBF2 0x006bf3a0
bool ReflectionRegion::_IsVisible(const RedCamera* pCamera) const
{
    const float fMargin = 25.0f;
    switch (mType)
    {
    case type_sphere:
        return pCamera->ClassifySphere(mMatrix.GetTranslation(),
                                       mSize.w + fMargin, -1.0f) != RedCamera::VISIBILITY_NONE;
    case type_box:
        return pCamera->ClassifyBox(mMatrix,
                     PblVector3(mSize.x + fMargin, mSize.y + fMargin, mSize.z + fMargin))
               != RedCamera::VISIBILITY_NONE;
    case type_box_aligned:
        return pCamera->ClassifyAABox(mMatrix.GetTranslation(),
                     PblVector3(mSize.x + fMargin, mSize.y + fMargin, mSize.z + fMargin))
               != RedCamera::VISIBILITY_NONE;
    case type_plane:
        return pCamera->ClassifyPlane(mMatrix.GetZAxis(), mSize.w + fMargin)
               != RedCamera::VISIBILITY_NONE;
    case type_cylinder:
        return pCamera->ClassifyBox(mMatrix,
                     PblVector3(mSize.x + fMargin, mSize.y + fMargin, mSize.z + fMargin))
               != RedCamera::VISIBILITY_NONE;
    case type_cylinder_yaligned:
        return pCamera->ClassifyAABox(mMatrix.GetTranslation(),
                     PblVector3(mSize.x + fMargin, mSize.y + fMargin, mSize.z + fMargin))
               != RedCamera::VISIBILITY_NONE;
    case type_cylinder_xaligned:
        return pCamera->ClassifyAABox(mMatrix.GetTranslation(),
                     PblVector3(mSize.y + fMargin, mSize.x + fMargin, mSize.x + fMargin))
               != RedCamera::VISIBILITY_NONE;
    case type_cylinder_zaligned:
        return pCamera->ClassifyAABox(mMatrix.GetTranslation(),
                     PblVector3(mSize.x + fMargin, mSize.x + fMargin, mSize.y + fMargin))
               != RedCamera::VISIBILITY_NONE;
    default:
        return false;
    }
}

// FUNCTION: SWBF2 0x006bf850
void FLRenderer::pcReset(ResetFlagsT flags)
{
    if (flags & RESETFLAGS_FREE_RESOURCES)
    {
        RedRenderer::pcReleaseDepthSurface(FLRenderer::m_reflectionDepthBuffer);
        RedRenderer::pcReleaseDepthSurface(FLRenderer::m_FarSceneDepthBuffer);
        if (m_previousFrameTex)
        {
            pcGetEffectTargetSize(kPreviousFrameW, kPreviousFrameH, m_previousFrameTex->m_uiWidth,
                                  m_previousFrameTex->m_uiHeight);
        }
        if (m_reflectionRenderTarget)
        {
            pcGetEffectTargetSize(kReflectionW, kReflectionH, m_reflectionRenderTarget->m_uiWidth,
                                  m_reflectionRenderTarget->m_uiHeight);
        }
    }
}

// FUNCTION: SWBF2 0x006bb0f0
ReflectionRegion::ReflectionRegion(RedRegionDesc& desc) : RedRegion(desc)
{
    switch (mType)
    {
    case type_box:
    case type_cylinder:
    case type_box_aligned:
    case type_cylinder_xaligned:
    case type_cylinder_yaligned:
    case type_cylinder_zaligned:
    {
        const PblVector3 vPoint = mMatrix[3] - mMatrix[1] * mSize.y;
        m_reflectionPlane = PblPlane(mMatrix[1], vPoint);
        break;
    }
    default:
        break;
    }

    _UpdateReflectionMatrix();
    s_List.AddLast(&m_Node, this);
}

// SYNTHETIC: SWBF2 0x006bb250
// ReflectionRegionFactory::`scalar deleting destructor'

// FUNCTION: SWBF2 0x006bb300
void FLRenderer::AddInterfaceElement(unsigned int uiView, RedScreenGroupElement* pElement,
                                     float fX, float fY, bool bUseSafeZone)
{
    pElement->m_fScreenRelativeX = fX;
    pElement->m_fScreenRelativeY = fY;
    pElement->SetUseSafezone(bUseSafeZone);

    m_pViewInterfaceScreen[uiView]->AddElement(pElement);
}

// FUNCTION: SWBF2 0x006bb390
void FLRenderer::AddReflectionObject(char reflectionID, const PblBox& box, bool bVisible)
{
    PblBox& rScreenBox = m_curFrameReflections[reflectionID - 1].bbox;
    float fNear, fFar, fWidth, fHeight;
    RedRenderer::GetCamera()->GetFrustum(fNear, fFar, fWidth, fHeight);
    const PblMatrix& mView = RedRenderer::GetCamera()->GetMatrixInverse();

    PblVector3 aPoints[32];
    PblVector3* pPoints = aPoints;
    if (!bVisible)
    {
        return;
    }

    aPoints[0] = mView.ApplyTransform(box._vMin);
    const PblVector3 vCornerMaxX(box._vMax.x, box._vMin.y, box._vMin.z);
    aPoints[1] = mView.ApplyTransform(vCornerMaxX);
    const PblVector3 vCornerMaxXZ(box._vMax.x, box._vMin.y, box._vMax.z);
    aPoints[2] = mView.ApplyTransform(vCornerMaxXZ);
    const PblVector3 vCornerMaxZ(box._vMin.x, box._vMin.y, box._vMax.z);
    aPoints[3] = mView.ApplyTransform(vCornerMaxZ);
    aPoints[0].z = -aPoints[0].z;
    aPoints[1].z = -aPoints[1].z;
    aPoints[2].z = -aPoints[2].z;
    aPoints[3].z = -aPoints[3].z;

    int nPoints = 4;
    PblVector3* pClipped;
    int nClipped;

    pClipped = pPoints + nPoints;
    nClipped = 0;
    if (ClipLoopToZPlanes(pClipped, nClipped, pPoints, nPoints, fNear, fFar))
    {
        nPoints = nClipped;
        if (!nPoints)
        {
            return;
        }
        pPoints = pClipped;
    }

    const float fInvNear = 1.0f / fNear;

    pClipped = pPoints + nPoints;
    nClipped = 0;
    if (ClipLoopToFrustumPlanes(pClipped, nClipped, pPoints, nPoints, COMPONENT_X,
                                -(fInvNear * fWidth * 0.5f), fInvNear * fWidth * 0.5f))
    {
        nPoints = nClipped;
        if (!nPoints)
        {
            return;
        }
        pPoints = pClipped;
    }

    pClipped = pPoints + nPoints;
    nClipped = 0;
    if (ClipLoopToFrustumPlanes(pClipped, nClipped, pPoints, nPoints, COMPONENT_Y,
                                -(fInvNear * fHeight * 0.5f), fInvNear * fHeight * 0.5f))
    {
        nPoints = nClipped;
        if (!nPoints)
        {
            return;
        }
        pPoints = pClipped;
    }

    const float fScaleX = (fNear * 2.0f) / fWidth;
    const float fScaleY = (fNear * 2.0f) / fHeight;
    for (int i = 0; i < nPoints; i++)
    {
        const float fInvZ = 1.0f / pPoints[i].z;
        pPoints[i].y = fInvZ * fScaleY * pPoints[i].y;
        pPoints[i].x = fInvZ * fScaleX * pPoints[i].x;
        rScreenBox.AddPoint(pPoints[i]);
    }
}

// FUNCTION: SWBF2 0x006bba80
void FLRenderer::CaptureFrame(unsigned int uiView)
{
    if (!RedRenderer::pcCanStretchFromTextures())
    {
        return;
    }
    if (!RedRenderer::pcGetRenderOptions().motionBlur)
    {
        return;
    }

    float fMinX, fMinY, fMaxX, fMaxY;
    RedRenderer::pcGetViewportExtents(fMinX, fMinY, fMaxX, fMaxY);

    RECT rcSource;
    rcSource.left = (LONG)fMinX;
    rcSource.top = (LONG)fMinY;
    rcSource.right = (LONG)fMaxX;
    rcSource.bottom = (LONG)fMaxY;

    RECT rcDest;
    rcDest.left = (LONG)((float)m_previousFrameTex->m_uiWidth * m_Viewport[uiView].fOffsetX);
    rcDest.top = (LONG)((float)m_previousFrameTex->m_uiHeight * m_Viewport[uiView].fOffsetY);
    rcDest.right = (LONG)((m_Viewport[uiView].fWidth + m_Viewport[uiView].fOffsetX) *
                          (float)m_previousFrameTex->m_uiWidth);
    rcDest.bottom = (LONG)((m_Viewport[uiView].fHeight + m_Viewport[uiView].fOffsetY) *
                           (float)m_previousFrameTex->m_uiHeight);

    RedRenderer::pcCopyBackBuffer(&rcSource, m_previousFrameTex, &rcDest,
                                  "motion blur previous frame");
}

// TEMPLATE: SWBF2 0x006bbe40
// PblList<ReflectionRegion>::Clear
template void PblList<ReflectionRegion>::Clear();

// FUNCTION: SWBF2 0x006bbe80
bool ClipLoopToFrustumPlanes(PblVector3* pOut, int& nOut, const PblVector3* pIn,
                             const int nIn, const COMPONENT eComponent,
                             const float fMin, const float fMax)
{
    unsigned int auiClipped[32];
    unsigned int uiAnyClipped = 0;
    for (int i = 0; i < nIn; i++)
    {
        const float fC = pIn[i][eComponent];
        if (pIn[i].z * fMin > fC)
        {
            auiClipped[i] = 1;
            uiAnyClipped |= 1;
        }
        else if (fC > pIn[i].z * fMax)
        {
            auiClipped[i] = 2;
            uiAnyClipped |= 2;
        }
        else
        {
            auiClipped[i] = 0;
        }
    }
    if (!uiAnyClipped)
    {
        return false;
    }

    const int iOther = 1 - eComponent;
    nOut = 0;
    for (int i = 0; i < nIn; i++)
    {
        const int iNext = (i + 1) % nIn;
        if (!auiClipped[i])
        {
            pOut[nOut++] = pIn[i];
        }

        const unsigned int uiClippedDelta = auiClipped[i] ^ auiClipped[iNext];
        if (!uiClippedDelta)
        {
            continue;
        }

        const float fDC = pIn[i][eComponent] - pIn[iNext][eComponent];
        const float fDZ = pIn[i].z - pIn[iNext].z;
        float fT;
        if (fDC >= 0.0f)
        {
            if (uiClippedDelta & 2)
            {
                fT = (pIn[i][eComponent] - pIn[i].z * fMax) / (fDC - fDZ * fMax);
                pOut[nOut].z = pIn[iNext].z * fT + (1.0f - fT) * pIn[i].z;
                pOut[nOut][eComponent] = pOut[nOut].z * fMax;
                pOut[nOut][iOther] = pIn[iNext][iOther] * fT + (1.0f - fT) * pIn[i][iOther];
                nOut++;
            }
            if (uiClippedDelta & 1)
            {
                fT = (pIn[i][eComponent] - pIn[i].z * fMin) / (fDC - fDZ * fMin);
                pOut[nOut].z = (1.0f - fT) * pIn[i].z + pIn[iNext].z * fT;
                pOut[nOut][eComponent] = pOut[nOut].z * fMin;
                pOut[nOut][iOther] = pIn[iNext][iOther] * fT + (1.0f - fT) * pIn[i][iOther];
                nOut++;
            }
        }
        else
        {
            if (uiClippedDelta & 1)
            {
                fT = (pIn[i][eComponent] - pIn[i].z * fMin) / (fDC - fDZ * fMin);
                pOut[nOut].z = pIn[iNext].z * fT + (1.0f - fT) * pIn[i].z;
                pOut[nOut][eComponent] = pOut[nOut].z * fMin;
                pOut[nOut][iOther] = pIn[iNext][iOther] * fT + (1.0f - fT) * pIn[i][iOther];
                nOut++;
            }
            if (uiClippedDelta & 2)
            {
                fT = (pIn[i][eComponent] - pIn[i].z * fMax) / (fDC - fDZ * fMax);
                pOut[nOut].z = pIn[iNext].z * fT + (1.0f - fT) * pIn[i].z;
                pOut[nOut][eComponent] = pOut[nOut].z * fMax;
                pOut[nOut][iOther] = pIn[iNext][iOther] * fT + (1.0f - fT) * pIn[i][iOther];
                nOut++;
            }
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x006bc2f0
bool ClipLoopToZPlanes(PblVector3* pOut, int& nOut, const PblVector3* pIn,
                       const int nIn, const float fNear, const float fFar)
{
    int aiCode[32];
    int iAll = 0;
    for (int i = 0; i < nIn; i++)
    {
        if (fNear > pIn[i].z)
        {
            aiCode[i] = 1;
            iAll |= 1;
        }
        else if (pIn[i].z > fFar)
        {
            aiCode[i] = 2;
            iAll |= 2;
        }
        else
        {
            aiCode[i] = 0;
        }
    }
    if (!iAll)
    {
        return false;
    }

    nOut = 0;
    for (int i = 0; i < nIn; i++)
    {
        const int iNext = (i + 1) % nIn;
        if (!aiCode[i])
        {
            pOut[nOut++] = pIn[i];
        }

        const int iCross = aiCode[i] ^ aiCode[iNext];
        if (!iCross)
        {
            continue;
        }

        const float fInvDZ = 1.0f / (pIn[i].z - pIn[iNext].z);
        float fT;
        if (0.0f > fInvDZ)
        {
            if (iCross & 1)
            {
                fT = (pIn[i].z - fNear) * fInvDZ;
                pOut[nOut].z = fNear;
                pOut[nOut].x = pIn[i].x * (1.0f - fT) + pIn[iNext].x * fT;
                pOut[nOut].y = pIn[i].y * (1.0f - fT) + pIn[iNext].y * fT;
                nOut++;
            }
            if (iCross & 2)
            {
                fT = (pIn[i].z - fFar) * fInvDZ;
                pOut[nOut].z = fFar;
                pOut[nOut].x = pIn[i].x * (1.0f - fT) + pIn[iNext].x * fT;
                pOut[nOut].y = pIn[i].y * (1.0f - fT) + pIn[iNext].y * fT;
                nOut++;
            }
        }
        else
        {
            if (iCross & 2)
            {
                fT = (pIn[i].z - fFar) * fInvDZ;
                pOut[nOut].z = fFar;
                pOut[nOut].x = pIn[i].x * (1.0f - fT) + pIn[iNext].x * fT;
                pOut[nOut].y = pIn[i].y * (1.0f - fT) + pIn[iNext].y * fT;
                nOut++;
            }
            if (iCross & 1)
            {
                fT = (pIn[i].z - fNear) * fInvDZ;
                pOut[nOut].z = fNear;
                pOut[nOut].x = pIn[i].x * (1.0f - fT) + pIn[iNext].x * fT;
                pOut[nOut].y = pIn[i].y * (1.0f - fT) + pIn[iNext].y * fT;
                nOut++;
            }
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x006bc5a0
void* ReflectionRegionFactory::CreateRegion(RedRegionDesc& desc, const char* pcName) const
{
    return new ReflectionRegion(desc);
}

// FUNCTION: SWBF2 0x006bc610
void FLRenderer::EnableCursor(bool bEnable)
{
    mCursorGroup.Enable(bEnable);
}

// FUNCTION: SWBF2 0x006bc630
unsigned int FLRenderer::GetCurrentViewport()
{
    return mView;
}

// FUNCTION: SWBF2 0x006bc640
bool FLRenderer::GetFadeAdjustWithZoom()
{
    return m_bEnableFadeAdjustWithZoom;
}

// FUNCTION: SWBF2 0x006bc650
float FLRenderer::GetFarSceneRange()
{
    float fFactor = RedRenderer::pcGetRenderOptions().mFarSceneRangeFactor;
    ClampToUnit(fFactor);
    return (m_fViewFarPlane[1] - m_fViewFarPlane[0]) * fFactor + m_fViewFarPlane[0];
}

// FUNCTION: SWBF2 0x006bc6a0
RedInterfaceScreen* FLRenderer::GetInterfaceView(int iView)
{
    return m_pViewInterfaceScreen[iView];
}

// FUNCTION: SWBF2 0x006bc710
float FLRenderer::GetNearSceneFadeStart()
{
    float fFactor = RedRenderer::pcGetRenderOptions().mNearSceneFadeFactor;
    ClampToUnit(fFactor);
    return (m_fViewNearSceneFadeStart[1] - m_fViewNearSceneFadeStart[0]) * fFactor +
           m_fViewNearSceneFadeStart[0];
}

// FUNCTION: SWBF2 0x006bc760
unsigned int FLRenderer::GetViewHeight(unsigned int uiView)
{
    return m_pViewInterfaceScreen[uiView]->m_uiHeightInPixels;
}

// FUNCTION: SWBF2 0x006bc780
unsigned int FLRenderer::GetViewWidth(unsigned int uiView)
{
    return m_pViewInterfaceScreen[uiView]->m_uiWidthInPixels;
}

static void SizeCursorImage()
{
    const RedTexture* pTexture = FLRenderer::mCursorImage.GetTexture();
    const float fScale = RedInterfaceScreen::GetLayoutScale();
    if (pTexture)
    {
        FLRenderer::mCursorImage.SetRect(0.0f, 0.0f, (float)pTexture->m_uiWidth * fScale,
                                         (float)pTexture->m_uiHeight * fScale);
    }
    else
    {
        FLRenderer::mCursorImage.SetRect(0.0f, 0.0f, 32.0f * fScale, 32.0f * fScale);
    }
}

// FUNCTION: SWBF2 0x006bcc40
void FLRenderer::InitCursor(unsigned int uiTextureHash, bool bInit)
{
    if (bInit)
    {
        mCursorImage.Init();
    }

    mCursorImage.SetBlendMode(RedInterfaceElement::BLEND_ALPHA);
    mCursorImage.m_color.a = 0xff;
    mCursorImage.SetTexture(uiTextureHash);
    mCursorImage.SetTexCoords(0.0f, 0.0f, 1.0f, 1.0f, false);

    SizeCursorImage();
    mCursorImage.Enable(true);

    mCursorGroup.AddElement(&mCursorImage);
    mCursorGroup.BringToFront();
    AddInterfaceElement(&mCursorGroup, 0.0f, 0.0f, false);
}

// FUNCTION: SWBF2 0x006befd0
void FLRenderer::SetCursorPos(float fX, float fY)
{
    SizeCursorImage();
    mCursorImage.SetPosition(fX, fY);
    RedColor white;
    white.b = white.g = white.r = white.a = 0xff;
    mCursorImage.SetColor(white);
    mCursorGroup.SetColor(white);
}

// FUNCTION: SWBF2 0x006bcd70
bool FLRenderer::IsReflected(const PblVector3& vPoint, float fRadius, PblMatrix& mReflection,
                             bool bAllRegions)
{
    return ReflectionRegion::IsReflected(vPoint, fRadius, mReflection, bAllRegions);
}

// FUNCTION: SWBF2 0x006bcda0
bool ReflectionRegion::IsReflected(const PblVector3& vPoint, float fRadius,
                                   PblMatrix& mReflection, bool bAllRegions)
{
    if (!bReflectionsEnable)
    {
        return false;
    }

    if (bAllRegions)
    {
        for (PblList<ReflectionRegion>::Node* pNode = s_List._head._pNext;
             pNode->_pObject != s_List._head._pObject; pNode = pNode->_pNext)
        {
            if (pNode->_pObject->IsPointInside(vPoint))
            {
                mReflection = pNode->_pObject->m_reflectionMat;
                return true;
            }
        }
    }
    else
    {
        for (PblList<ReflectionRegion>::Node* pNode = s_VisibleList._head._pNext;
             pNode->_pObject != s_VisibleList._head._pObject; pNode = pNode->_pNext)
        {
            if (pNode->_pObject->IsPointInside(vPoint))
            {
                mReflection = pNode->_pObject->m_reflectionMat;
                return true;
            }
        }
    }
    return false;
}

// FUNCTION: SWBF2 0x006bce90
void InitMouseCursor()
{
    FLRenderer::InitCursor(PblHash("mousecursor"), true);
    HwCursor::Build(PblHash("mousecursor"));
}

// FUNCTION: SWBF2 0x006bcec0
char FLRenderer::RegisterReflection(Renderable* pRenderable, const PblPlane& plane,
                                    unsigned int uiRenderFlags)
{
    if (m_numCurFrameReflections >= 255)
    {
        return -1;
    }

    const unsigned int uiIndex = m_numCurFrameReflections;
    m_curFrameReflections[uiIndex].renderable = pRenderable;
    m_curFrameReflections[uiIndex].reflectionPlane = plane;
    m_curFrameReflections[uiIndex].reflectionID = (char)(uiIndex + 1);
    m_curFrameReflections[uiIndex].bbox.SetEmpty();
    m_curFrameReflections[uiIndex].renderFlags = uiRenderFlags;
    m_numCurFrameReflections = uiIndex + 1;
    return m_curFrameReflections[m_numCurFrameReflections - 1].reflectionID;
}

// FUNCTION: SWBF2 0x006bcf80
void FLRenderer::RemoveInterfaceElement(unsigned int uiView, RedScreenGroupElement* pElement)
{
    m_pViewInterfaceScreen[uiView]->RemoveElement(pElement);
}

// FUNCTION: SWBF2 0x006bcfa0
void FLRenderer::RemoveInterfaceElement(RedScreenGroupElement* pElement)
{
    RedInterfaceScreen::s_screenFull.RemoveElement(pElement);
}

// FUNCTION: SWBF2 0x006bd040
void FLRenderer::RemoveView(unsigned int uiView)
{
    FirstPersonFov* pFov = m_pViewCamera[uiView] ? FindFirstPersonFov(m_pViewCamera[uiView]) : 0;
    if (pFov)
    {
        pFov->pCamera = 0;
    }
    m_pViewCamera[uiView] = 0;
    while (mViewCount && !m_pViewCamera[mViewCount - 1])
    {
        mViewCount--;
    }
}

// GLOBAL: SWBF2 0x008f6d90
int ZPREPASS_SCENE_IMMEDIATE_MODE;
// GLOBAL: SWBF2 0x008f6d94
int NEAR_SCENE_IMMEDIATE_MODE;

// GLOBAL: SWBF2 0x00772890

static const RedViewport sFullScreenViewport = { 0.0f, 0.0f, 1.0f, 1.0f };

extern bool g_InGameMoviePlayerUpdateEnable;

// FUNCTION: SWBF2 0x006bd080
void FLRenderer::Render()
{
    if (!RedRenderer::BeginFrame())
    {
        return;
    }
    if (!g_bNoRender)
    {
        RedRenderer::pcClear(RED_CLEAR_TARGET, RedColor(RedRenderer::pcGetClearColor(), 0), 1.0f, 0);
        RedRenderer::SetFogColor(m_colorFog);
        RedRenderer::SetFogRange(fl_fog_start, fl_fog_end);
        RedRenderer::SetWorldFogRange(FLRenderer::m_fWorldFogStart, FLRenderer::m_fWorldFogEnd);
        RedRenderer::SetFogEnable(FLRenderer::m_fWorldFogStart > FLRenderer::m_fWorldFogEnd || fl_fog_end > fl_fog_start);

        for (mView = 0; mView < mViewCount; mView++)
        {
            RedCamera* pCamera = m_pViewCamera[mView];
            if (!pCamera)
            {
                continue;
            }

            if (m_bSceneEnable[mView])
            {
                float fZoom = 1.0f;
                if (GetFadeAdjustWithZoom())
                {
                    fZoom = pCamera->GetZoom();
                }

                PblMatrix mSaved;
                if (fZoom != 1.0f)
                {
                    mSaved = pCamera->GetMatrix();
                    PblMatrix mPushed = mSaved;
                    float fPush = GetNearPlane() * (fZoom - 1.0f);
                    mPushed.SetTranslation(mSaved.GetTranslation() + mSaved.GetZAxis() * fPush);
                    pCamera->SetMatrix(mPushed);
                    m_pViewCamera[mView]->SetNearFarPlane(GetNearPlane() * fZoom,
                                                          GetNearSceneFadeEnd() * fZoom);
                    RedRenderer::pcSetNearSceneStart(GetNearSceneFadeStart() * fZoom);
                    RedRenderer::pcSetNearSceneEnd(GetNearSceneFadeEnd() * fZoom);
                }

                RedRenderer::pcSetViewport(m_Viewport[mView]);
                RedRenderer::SetCamera(m_pViewCamera[mView]);
                RedSceneManager::GetInstance().Update(*m_pViewCamera[mView]);
                RedLight::UpdateAllVisibility(0, mView);
                RenderReflections();
                RenderFarScene(mView);
                _RenderableLists[RENDERABLE_PREWORLD].Render();
                RedRenderer::pcClear(RED_CLEAR_ZBUFFER | RED_CLEAR_STENCIL, RedColor::BLACK, 1.0f,
                                     pcStencilShadowShader::s_stencilRef);
                RedRenderer::BeginScene();
                RedRenderer::pcSetNearScene(true);
                RedLight::UpdateAllVisibility(m_pViewCamera[mView], mView);
                ReflectionRegion::UpdateAllVisibility(m_pViewCamera[mView]);
                RedStencilShadow::SetVisibilityTestCamera(m_pViewCamera[mView]);

                bool bShadowMap;
                if (RedShadowMap::IsShadowMapEnabled() && RedStencilShadow::GetShadowEnable())
                {
                    bShadowMap = true;
                    RedRenderer::pcEnableScreenSpaceShadow(true);
                    RedRenderer::pcSetImmediateMode(ZPREPASS_SCENE_IMMEDIATE_MODE);
                }
                else
                {
                    bShadowMap = false;
                    RedRenderer::pcSetImmediateMode(NEAR_SCENE_IMMEDIATE_MODE);
                }
                RedTerrain::Render(0);
                if (!bShadowMap)
                {
                    RedRenderer::pcFlush(1);
                }
                RedSceneManager::Render(0, 0);
                _RenderableLists[RENDERABLE_POSTWORLD].Render();
                RedRenderer::pcEnableScreenSpaceShadow(false);
                RedRenderer::pcSetImmediateMode(0);
                RedRenderer::pcFlush(7);
                _RenderableLists[RENDERABLE_POSTSHADOW].Render();
                RedRenderer::pcFlush(8);
                _RenderableLists[RENDERABLE_PRETRANSPARENT].Render();
                pcUpdateRefractionBuffer();
                RedRenderer::FlushOcclusionQueries();
                RedRenderer::pcFlush(0x10);
                RedRenderer::pcFlush(0x20);
                _RenderableLists[RENDERABLE_POSTTRANSPARENT].Render();
                _RenderableLists[RENDERABLE_PREFIRSTPERSON].Render();
                RedRenderer::Flush();
                RedRenderer::pcClear(RED_CLEAR_ZBUFFER | RED_CLEAR_STENCIL, RedColor::BLACK, 1.0f,
                                     pcStencilShadowShader::s_stencilRef);

                if (fZoom != 1.0f)
                {
                    m_pViewCamera[mView]->SetMatrix(mSaved);
                }
                const float fViewTanW = m_pViewCamera[mView]->_fUnzoomedTanHalfFOVWidth;
                const float fViewTanH = m_pViewCamera[mView]->_fUnzoomedTanHalfFOVHeight;
                const FirstPersonFov* pFov = RemappedFov(m_pViewCamera[mView]);
                const bool bFirstPersonFov = pFov != 0;
                if (bFirstPersonFov)
                {
                    m_pViewCamera[mView]->SetFOVTangents(pFov->fTanW, pFov->fTanH);
                }
                m_pViewCamera[mView]->SetNearFarPlane(0.3f, GetNearSceneFadeEnd());
                RedRenderer::SetCamera(m_pViewCamera[mView]);

                bool bShadowMapEnabled = RedShadowMap::IsShadowMapEnabled();
                if (bShadowMap)
                {
                    RedRenderer::pcEnableScreenSpaceShadow(false);
                    if (bShadowMapEnabled)
                    {
                        RedShadowMap::_bShadowMapEnable = false;
                    }
                }
                sFirstPersonPass = bFirstPersonFov ? pFov : 0;
                _RenderableLists[RENDERABLE_FIRSTPERSON].Render();
                RedRenderer::Flush();
                sFirstPersonPass = 0;
                if (bFirstPersonFov)
                {
                    m_pViewCamera[mView]->SetFOVTangents(fViewTanW, fViewTanH);
                    RedRenderer::SetCamera(m_pViewCamera[mView]);
                }
                if (bShadowMap)
                {
                    RedRenderer::pcEnableScreenSpaceShadow(false);
                    if (bShadowMapEnabled)
                    {
                        RedShadowMap::_bShadowMapEnable = true;
                    }
                }

                m_pViewCamera[mView]->SetNearFarPlane(GetNearPlane(), GetNearSceneFadeEnd());
                RedRenderer::pcSetNearSceneStart(GetNearSceneFadeStart());
                RedRenderer::pcSetNearSceneEnd(GetNearSceneFadeEnd());
                _RenderableLists[RENDERABLE_SCREENEFFECT].Render();
                RedRenderer::Flush();
                RedRenderer::pcSetNearScene(false);
                CaptureFrame(mView);
                RedRenderer::Flush();
                RedRenderer::EndScene();
            }
            else
            {
                RedRenderer::pcSetViewport(m_Viewport[mView]);
                RedRenderer::SetCamera(m_pViewCamera[mView]);
                RedRenderer::pcClear(RED_CLEAR_ZBUFFER | RED_CLEAR_STENCIL, RedColor::BLACK, 1.0f,
                                     pcStencilShadowShader::s_stencilRef);
            }

            float fLightingScale = RedRenderer::GetLightingScale();
            bool bFogEnable = RedRenderer::GetFogEnable();
            RedRenderer::SetLightingScale(1.0f);
            RedRenderer::SetFogEnable(false);
            RedRenderer::pcSetNearSceneStart(0.0f);
            RedRenderer::pcSetNearSceneEnd(0.0f);
            RedRenderer::BeginScene();
            if (g_InGameMoviePlayerUpdateEnable)
            {
                UpdatInGameMovie();
            }
            GameMovie::Render();
            GameMovie::EndFrame();
            RedRenderer::EndScene();
            if (gEnable && FLRenderer::m_bInterfaceEnable[mView])
            {
                RedRenderer::pcSetNearScene(true);
                m_pViewInterfaceScreen[mView]->Render();
                RedRenderer::pcSetNearScene(false);
            }
            RedRenderer::BeginScene();
            RenderViewTransition(mView);
            RedRenderer::EndScene();
            RedRenderer::SetLightingScale(fLightingScale);
            RedRenderer::SetFogEnable(bFogEnable);
            RedRenderer::pcSetNearSceneStart(GetNearSceneFadeStart());
            RedRenderer::pcSetNearSceneEnd(GetNearSceneFadeEnd());
        }

        RedRenderer::pcSetViewport(sFullScreenViewport);
        mCursorGroup.BringToFront();
        RedRenderer::pcSetNearScene(true);
        float fLightingScale = RedRenderer::GetLightingScale();
        bool bFogEnable = RedRenderer::GetFogEnable();
        RedRenderer::SetLightingScale(1.0f);
        RedRenderer::SetFogEnable(false);
        RedRenderer::pcSetNearSceneStart(0.0f);
        RedRenderer::pcSetNearSceneEnd(0.0f);
        if (gEnable)
        {
            RedInterfaceScreen::s_screenFull.Render();
        }
        RedRenderer::Flush();
        RenderViewTransition(1);
        RedRenderer::SetLightingScale(fLightingScale);
        RedRenderer::SetFogEnable(bFogEnable);
        RedRenderer::pcSetNearSceneStart(GetNearSceneFadeStart());
        RedRenderer::pcSetNearSceneEnd(GetNearSceneFadeEnd());
        RedRenderer::pcSetNearScene(false);
    }
    RedRenderer::EndFrame();
}


static inline void Vec3Cross_(PblVector3& rOut, const PblVector3& a, const PblVector3& b)
{
    rOut.x = a.y * b.z - a.z * b.y;
    rOut.y = a.z * b.x - a.x * b.z;
    rOut.z = a.x * b.y - a.y * b.x;
}

// FUNCTION: SWBF2 0x006bd910
void FLRenderer::RenderableList::Render() const
{
    const Node* pNode = _head._pNext;
    while (Renderable* pRenderable = pNode->_pObject)
    {
        pRenderable->Render(0);
        pNode = pNode->_pNext;
    }
}

// FUNCTION: SWBF2 0x006bd940
void FLRenderer::RenderFarScene(unsigned int uiView)
{
    if (!_RenderableLists[RENDERABLE_SKY]._iCount)
    {
        return;
    }

    RedViewport oldViewport;
    RedRenderer::pcGetViewport(oldViewport);
    RedTexture* pOldTarget = RedRenderer::pcGetRenderTarget();
    RedDepthSurface* pOldDepth = RedRenderer::pcGetDepthTarget();

    RedTexture* pSky = RedRenderer::pcGetBuffer(PC_BUFFER_SKY);
    if (!FLRenderer::m_FarSceneDepthBuffer)
    {
        RedRenderer::pcCreateDepthSurface(pSky->m_uiWidth, pSky->m_uiHeight,
                                          &FLRenderer::m_FarSceneDepthBuffer);
    }
    RedRenderer::pcSetRenderTarget(pSky, FLRenderer::m_FarSceneDepthBuffer);
    RedRenderer::pcSetViewport(oldViewport);
    RedRenderer::pcClear(RED_CLEAR_TARGET | RED_CLEAR_ZBUFFER | RED_CLEAR_STENCIL, RedColor::BLACK,
                         1.0f, pcStencilShadowShader::s_stencilRef);

    float fFogStart, fFogEnd;
    RedRenderer::GetFogRange(fFogStart, fFogEnd);
    float fWorldFogStart, fWorldFogEnd;
    RedRenderer::GetWorldFogRange(fWorldFogStart, fWorldFogEnd);
    bool bFogEnable = RedRenderer::GetFogEnable();
    RedColor fogColor = RedRenderer::GetFogColor();
    bool bDistort = RedParticleRenderer::s_blurEnable;
    RedParticleRenderer::s_blurEnable = false;

    RedRenderer::SetFogColor(m_colorFog);
    RedRenderer::SetFogRange(fl_fog_start, fl_fog_end);
    RedRenderer::SetWorldFogRange(FLRenderer::m_fWorldFogStart, FLRenderer::m_fWorldFogEnd);
    RedRenderer::SetFogEnable(FLRenderer::m_fWorldFogStart > FLRenderer::m_fWorldFogEnd || fl_fog_end > fl_fog_start);

    float fNearSceneStart = RedRenderer::pcGetNearSceneStart();
    float fNearSceneEnd = RedRenderer::pcGetNearSceneEnd();
    RedRenderer::pcSetNearSceneStart(0.0f);
    RedRenderer::pcSetNearSceneEnd(0.0f);

    float fZoom = 1.0f;
    if (GetFadeAdjustWithZoom())
    {
        fZoom = m_pViewCamera[mView]->GetZoom();
    }
    if (sFarSceneRangeEnabled[uiView])
    {
        m_pViewCamera[uiView]->SetNearFarPlane(2.0f, GetFarSceneRange());
    }

    RedRenderer::SetCamera(m_pViewCamera[uiView]);
    RedRenderer::pcSetImmediateMode(FAR_SCENE_IMMEDIATE_MODE);
    RedRenderer::BeginScene();
    _RenderableLists[RENDERABLE_SKY].Render();
    RedRenderer::Flush();
    if (m_bFarSceneEnable[0] && sFarSceneRangeEnabled[uiView])
    {
        RedSceneManager::Render(0x60000, 0);
    }
    RedRenderer::Flush();
    _RenderableLists[RENDERABLE_SKY_POSTWORLD].Render();
    RedRenderer::EndScene();
    RedRenderer::pcSetImmediateMode(0);

    RedRenderer::SetFogEnable(bFogEnable);
    RedParticleRenderer::s_blurEnable = bDistort;
    RedRenderer::SetFogColor(fogColor);
    RedRenderer::SetFogRange(fFogStart, fFogEnd);
    RedRenderer::SetWorldFogRange(fWorldFogStart, fWorldFogEnd);
    RedRenderer::pcSetNearSceneStart(fNearSceneStart);
    RedRenderer::pcSetNearSceneEnd(fNearSceneEnd);
    m_pViewCamera[uiView]->SetNearFarPlane(GetNearPlane() * fZoom, GetNearSceneFadeEnd() * fZoom);
    RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
    RedRenderer::pcSetViewport(oldViewport);
}

// FUNCTION: SWBF2 0x006bdc90
void FLRenderer::RenderReflections()
{
    if (!enableReflection || FLRenderer::m_numPotentialReflections <= 0)
    {
        return;
    }

    if (m_reflectionRenderTarget && m_reflectionRenderTarget->m_format != RED_FMT_A8R8G8B8)
    {
        delete m_reflectionRenderTarget;
        m_reflectionRenderTarget = 0;
        RedRenderer::pcReleaseDepthSurface(FLRenderer::m_reflectionDepthBuffer);
    }
    if (!m_reflectionRenderTarget)
    {
        unsigned int uiReflectionW = 0;
        unsigned int uiReflectionH = 0;
        pcGetEffectTargetSize(kReflectionW, kReflectionH, uiReflectionW, uiReflectionH);
        m_reflectionRenderTarget = new RedTexture(uiReflectionW, uiReflectionH, RED_FMT_A8R8G8B8, 1,
                                                  RED_USAGE_RENDERTARGET, RED_POOL_DEFAULT, 0);
    }
    if (!FLRenderer::m_reflectionDepthBuffer)
    {
        RedRenderer::pcCreateDepthSurface(m_reflectionRenderTarget->m_uiWidth,
                                          m_reflectionRenderTarget->m_uiHeight,
                                          &FLRenderer::m_reflectionDepthBuffer);
    }

    bool bShadowMap = RedShadowMap::IsShadowMapEnabled();
    bool bDistort = RedParticleRenderer::s_blurEnable;
    if (bShadowMap)
    {
        RedShadowMap::_bShadowMapEnable = false;
    }
    RedParticleRenderer::s_blurEnable = false;

    RedViewport oldViewport;
    RedRenderer::pcGetViewport(oldViewport);
    RedTexture* pOldTarget = RedRenderer::pcGetRenderTarget();
    RedDepthSurface* pOldDepth = RedRenderer::pcGetDepthTarget();
    RedRenderer::pcSetRenderTarget(m_reflectionRenderTarget, FLRenderer::m_reflectionDepthBuffer);
    RedRenderer::pcClear(RED_CLEAR_ZBUFFER | RED_CLEAR_STENCIL, RedColor::BLACK, 0.0f,
                         pcStencilShadowShader::s_stencilRef);

    const RedCamera* pCamera = RedRenderer::GetCamera();
    RedCamera reflectCamera(*pCamera);

    float fZoom = 1.0f;
    if (GetFadeAdjustWithZoom())
    {
        fZoom = pCamera->GetZoom();
    }

    float fNear, fFar, fWidth, fHeight;
    pCamera->GetFrustum(fNear, fFar, fWidth, fHeight);
    float fTanX = fWidth / (fNear * 2.0f);
    float fTanY = fHeight / (fNear * 2.0f);
    if (GetFarSceneRange() > fFar)
    {
        fFar = GetFarSceneRange();
    }
    reflectCamera.SetNearFarPlane(fNear, fFar);
    RedRenderer::SetCamera(&reflectCamera);

    m_numCurFrameReflections = 0;
    RedRenderer::pcSetImmediateMode(1);
    RedRenderer::BeginScene();
    for (unsigned int i = 0; i < FLRenderer::m_numPotentialReflections; ++i)
    {
        FLRenderer::m_potentialReflections[i]->Render(0x100000);
    }
    RedRenderer::EndScene();
    RedRenderer::pcSetImmediateMode(0);

    bool bAnyVisible = false;
    for (unsigned int i = 0; i < m_numCurFrameReflections; ++i)
    {
        ReflectionT& r = m_curFrameReflections[i];
        if (r.bbox._vMin.x < 1.0f && r.bbox._vMax.x > -1.0f &&
            r.bbox._vMin.y < 1.0f && r.bbox._vMax.y > -1.0f &&
            r.bbox._vMin.z < fFar && r.bbox._vMax.z > fNear)
        {
            bAnyVisible = true;
        }
        else
        {
            r.reflectionID = 0;
        }
    }

    if (!bAnyVisible)
    {
        RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
        RedRenderer::pcSetViewport(oldViewport);
        if (bShadowMap)
        {
            RedShadowMap::_bShadowMapEnable = true;
        }
        RedParticleRenderer::s_blurEnable = bDistort;
        return;
    }

    RedCamera clipCamera;
    for (unsigned int i = 0; i < m_numCurFrameReflections; ++i)
    {
        ReflectionT& r = m_curFrameReflections[i];
        if (!r.reflectionID)
        {
            continue;
        }

        const PblPlane& plane = r.reflectionPlane;
        const PblMatrix& mCamera = pCamera->GetMatrix();
        const RedCamera* pSceneCamera = 0;
        bool bClipPlane;
        if (plane.Distance(mCamera.GetTranslation()) > 0.0f)
        {
            RedRenderer::pcSetFrontFace(PCREDFRONT_CW);

            PblMatrix mReflect = gMatrixIdentity;
            float fInvLenSq = 1.0f / (plane.GetA() * plane.GetA() + plane.GetB() * plane.GetB() + plane.GetC() * plane.GetC());
            float fScale = fInvLenSq * -2.0f;
            mReflect.m[0][0] = (plane.GetB() * plane.GetB() - plane.GetA() * plane.GetA() + plane.GetC() * plane.GetC()) * fInvLenSq;
            mReflect.m[0][1] = fScale * plane.GetA() * plane.GetB();
            mReflect.m[0][2] = fScale * plane.GetA() * plane.GetC();
            mReflect.m[1][0] = fScale * plane.GetA() * plane.GetB();
            mReflect.m[1][1] = (plane.GetA() * plane.GetA() - plane.GetB() * plane.GetB() + plane.GetC() * plane.GetC()) * fInvLenSq;
            mReflect.m[1][2] = plane.GetB() * fScale * plane.GetC();
            mReflect.m[2][0] = plane.GetA() * fScale * plane.GetC();
            mReflect.m[2][1] = plane.GetB() * fScale * plane.GetC();
            mReflect.m[2][2] = (plane.GetA() * plane.GetA() + plane.GetB() * plane.GetB() - plane.GetC() * plane.GetC()) * fInvLenSq;
            mReflect.m[3][0] = plane.GetA() * fScale * plane.GetD();
            mReflect.m[3][1] = plane.GetB() * fScale * plane.GetD();
            mReflect.m[3][2] = plane.GetC() * fScale * plane.GetD();
            bClipPlane = true;

            PblMatrix mReflected = mCamera * mReflect;
            reflectCamera.SetMatrix(mReflected);

            float fFadeEnd = GetNearSceneFadeEnd() * fZoom;
            const PblVector3& vMin = r.bbox._vMin;
            const PblVector3& vMax = r.bbox._vMax;
            if (vMin.x > -0.9f || 0.9f > vMax.x || vMin.y > -0.9f || 0.9f > vMax.y)
            {

                float fHalfX = (vMax.x - vMin.x) * 0.5f * fTanX;
                float fHalfY = (vMax.y - vMin.y) * 0.5f * fTanY;
                PblVector3 vCentre;
                vCentre.x = -((vMin.x + vMax.x) * 0.5f * fTanX);
                vCentre.y = -((vMin.y + vMax.y) * 0.5f * fTanY);
                vCentre.z = 1.0f;

                PblMatrix mBasis;
                mBasis.m[3][0] = 0.0f;
                mBasis.m[3][1] = 0.0f;
                mBasis.m[3][2] = 0.0f;
                mBasis.m[3][3] = 1.0f;
                PblVector3 vDir;
                D3DXVec3Normalize(&vDir, &vCentre);
                mBasis[2] = vDir;
                mBasis.m[2][3] = 0.0f;

                if (fHalfX > fHalfY)
                {
                    PblVector3 vCross;
                    D3DXVec3Cross(&vCross, &vDir, &gVectorUnitX);
                    PblVector3 vUp;
                    D3DXVec3Normalize(&vUp, &vCross);
                    mBasis[1] = vUp;
                    D3DXVec3Cross(&mBasis[0], &vUp, &mBasis[2]);
                }
                else
                {
                    PblVector3 vCross;
                    D3DXVec3Cross(&vCross, &gVectorUnitY, &vDir);
                    PblVector3 vRight;
                    D3DXVec3Normalize(&vRight, &vCross);
                    mBasis[0] = vRight;
                    D3DXVec3Cross(&mBasis[1], &mBasis[2], &vRight);
                }
                mBasis.m[0][3] = 0.0f;
                mBasis.m[1][3] = 0.0f;

                float fEdgeY = fabs(vMax.y) > fabs(vMin.y) ? vMax.y : vMin.y;
                float fNearPlane = vMin.z;
                float fCos = (mBasis.m[2][1] * -0.0f - fEdgeY * fTanY * mBasis.m[2][0]) + mBasis.m[2][2];

                PblMatrix mClip = mBasis * reflectCamera.GetMatrix();
                clipCamera.SetMatrix(mClip);
                clipCamera.SetFrustum(fNearPlane, fCos * fFadeEnd, fHalfX * 2.0f * fNearPlane,
                                      fHalfY * 2.0f * fNearPlane);
            }
            else
            {
                float fNearPlane = vMin.z;
                clipCamera.SetMatrix(reflectCamera.GetMatrix());
                clipCamera.SetFrustum(vMin.z, fFadeEnd, fWidth, fHeight);
                clipCamera.SetFrustum(fNearPlane, fFadeEnd, fTanX * 2.0f * fNearPlane,
                                      fTanY * 2.0f * fNearPlane);
            }
            pSceneCamera = &clipCamera;
        }
        else
        {
            RedRenderer::pcSetFrontFace(PCREDFRONT_CCW);
            bClipPlane = false;
            reflectCamera.SetMatrix(mCamera);
        }

        _RenderableLists[RENDERABLE_PREWORLD].RenderReflections(0);
        RedRenderer::pcFlush(0);

        bool bStencilShadows = RedStencilShadow::GetShadowEnable();
        bool bShadowMapOff;
        if (bStencilShadows && RedShadowMap::IsShadowMapEnabled())
        {
            bShadowMapOff = true;
            RedShadowMap::_bShadowMapEnable = false;
        }
        else
        {
            bShadowMapOff = false;
        }
        if (bStencilShadows)
        {
            RedStencilShadow::s_bShadowsEnabled = false;
        }

        RedRenderer::pcSetUserNearClipPlane(r.reflectionPlane);
        RedRenderer::pcSetUserNearClipPlaneEnable(bClipPlane);

        bool bFarScene = GetFarSceneRange() > GetNearSceneFadeStart();
        bool bFogEnable = RedRenderer::GetFogEnable();
        float fFogStart, fFogEnd;
        RedRenderer::GetFogRange(fFogStart, fFogEnd);
        float fWorldFogEnd, fWorldFogStart;
        RedRenderer::GetWorldFogRange(fWorldFogStart, fWorldFogEnd);
        RedColor fogColor = RedRenderer::GetFogColor();
        if (!bFarScene)
        {
            RedRenderer::SetFogEnable(true);
            RedRenderer::SetFogRange(GetNearSceneFadeStart() * fZoom, GetNearSceneFadeEnd() * fZoom);
            RedRenderer::SetWorldFogRange(0.0f, 0.0f);
            RedRenderer::SetFogColor(FLRenderer::m_colorReflectionFog);
        }

        RedRenderer::pcSetImmediateMode(REFLECTION_SCENE_IMMEDIATE_MODE);
        RedRenderer::BeginScene();
        _RenderableLists[RENDERABLE_SKY].RenderReflections(r.renderFlags);
        if (!(r.renderFlags & 0x400000))
        {
            RedRenderer::pcSetNearScene(true);
            if (bFarScene)
            {
                RedSceneManager::Render(0x20200000, pSceneCamera);
            }
            else
            {
                RedTerrain::Render(0x200000);
                RedSceneManager::Render(0x200000, pSceneCamera);
            }
            _RenderableLists[RENDERABLE_POSTWORLD].RenderReflections(0);
        }
        RedRenderer::EndScene();
        RedRenderer::pcSetNearScene(false);
        RedRenderer::pcSetImmediateMode(0);

        if (!bFarScene)
        {
            RedRenderer::SetFogEnable(bFogEnable);
            RedRenderer::SetFogRange(fFogStart, fFogEnd);
            RedRenderer::SetWorldFogRange(fWorldFogStart, fWorldFogEnd);
            RedRenderer::SetFogColor(fogColor);
        }
        if (bShadowMapOff)
        {
            RedShadowMap::_bShadowMapEnable = true;
        }
        if (bStencilShadows)
        {
            RedStencilShadow::s_bShadowsEnabled = true;
        }
        RedRenderer::pcSetUserNearClipPlaneEnable(false);
    }

    RedRenderer::pcSetFrontFace(PCREDFRONT_CCW);
    RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
    RedRenderer::SetCamera(pCamera);
    RedRenderer::pcSetViewport(oldViewport);
    if (bShadowMap)
    {
        RedShadowMap::_bShadowMapEnable = true;
    }
    RedParticleRenderer::s_blurEnable = bDistort;
}

// FUNCTION: SWBF2 0x006beb00
void RenderViewTransition(int iView)
{
    RedViewport viewport;
    RedRenderer::pcGetViewport(viewport);
    float fMinX, fMinY, fMaxX, fMaxY;
    RedRenderer::pcGetViewportExtents(fMinX, fMinY, fMaxX, fMaxY);
    float fHeight = fMaxY - fMinY;
    float fWidth = fMaxX - fMinX;

    if (sViewTransitions[iView].overlayColor.a > 0)
    {
        pcRedPrimitive* pPrimitive =
            pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x203, 24, 4, 0, false);
        float* pVerts = (float*)pPrimitive->BeginVertexData();
        if (!pVerts)
        {
            return;
        }
        pVerts[0] = sViewTransitions[iView].overlayX0 * fWidth;
        pVerts[1] = sViewTransitions[iView].overlayY0 * fHeight;
        pVerts[2] = 0.0f;
        pVerts[3] = 1.0f;
        pVerts[4] = viewport.fOffsetX;
        pVerts[5] = viewport.fOffsetY;
        pVerts[6] = sViewTransitions[iView].overlayX0 * fWidth;
        pVerts[7] = sViewTransitions[iView].overlayY1 * fHeight;
        pVerts[8] = 0.0f;
        pVerts[9] = 1.0f;
        pVerts[10] = viewport.fOffsetX;
        pVerts[11] = viewport.fHeight + viewport.fOffsetY;
        pVerts[12] = sViewTransitions[iView].overlayX1 * fWidth;
        pVerts[13] = sViewTransitions[iView].overlayY0 * fHeight;
        pVerts[14] = 0.0f;
        pVerts[15] = 1.0f;
        pVerts[16] = viewport.fWidth + viewport.fOffsetX;
        pVerts[17] = viewport.fOffsetY;
        pVerts[18] = sViewTransitions[iView].overlayX1 * fWidth;
        pVerts[19] = sViewTransitions[iView].overlayY1 * fHeight;
        pVerts[20] = 0.0f;
        pVerts[21] = 1.0f;
        pVerts[22] = viewport.fWidth + viewport.fOffsetX;
        pVerts[23] = viewport.fHeight + viewport.fOffsetY;
        pPrimitive->EndVertexData();

        pcClearShader* pShader = (pcClearShader*)pcRedShader::Create(
            0x5C6E1222 /* "clear" */, 0x203, 0, 0, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
        pShader->m_pTex = RedTexture::Find(0xEA24E62E /* "whitecircle" */);
        pShader->m_pAlphaMaskTex = RedTexture::Find(0xEA24E62E /* "whitecircle" */);
        pShader->m_blendMode = pcClearShader::BLENDMODE_BLEND;
        RedRenderer::pcRenderPrimitive(pPrimitive, pShader, gMatrixIdentity,
                                       sViewTransitions[iView].overlayColor, 0x200, 0, 0, 0);
        pPrimitive->Release();
        pShader->Release();
    }

    if (sViewTransitions[iView].blurColor.a > 0 &&
        RedRenderer::pcCanStretchFromTextures() &&
        RedRenderer::pcGetRenderOptions().motionBlur)
    {
        pcRedPrimitive* pPrimitive =
            pcRedPrimitive::Create(RED_PT_TRIANGLESTRIP, 0x403, 32, 4, 0, false);
        float* pVerts = (float*)pPrimitive->BeginVertexData();
        if (!pVerts)
        {
            return;
        }
        float fZoom = sViewTransitions[iView].blurZoom;
        pVerts[0] = fMinX;
        pVerts[1] = fMinY;
        pVerts[2] = 0.0f;
        pVerts[3] = 1.0f;
        pVerts[4] = fZoom + viewport.fOffsetX;
        pVerts[5] = fZoom + viewport.fOffsetY;
        pVerts[6] = 0.0f;
        pVerts[7] = 0.0f;
        pVerts[8] = fMinX;
        pVerts[9] = fMaxY;
        pVerts[10] = 0.0f;
        pVerts[11] = 1.0f;
        pVerts[12] = fZoom + viewport.fOffsetX;
        pVerts[13] = (viewport.fHeight + viewport.fOffsetY) - fZoom;
        pVerts[14] = 0.0f;
        pVerts[15] = 1.0f;
        pVerts[16] = fMaxX;
        pVerts[17] = fMinY;
        pVerts[18] = 0.0f;
        pVerts[19] = 1.0f;
        pVerts[20] = (viewport.fWidth + viewport.fOffsetX) - fZoom;
        pVerts[21] = fZoom + viewport.fOffsetY;
        pVerts[22] = 1.0f;
        pVerts[23] = 0.0f;
        pVerts[24] = fMaxX;
        pVerts[25] = fMaxY;
        pVerts[26] = 0.0f;
        pVerts[27] = 1.0f;
        pVerts[28] = (viewport.fWidth + viewport.fOffsetX) - fZoom;
        pVerts[29] = (viewport.fHeight + viewport.fOffsetY) - fZoom;
        pVerts[30] = 1.0f;
        pVerts[31] = 1.0f;
        pPrimitive->EndVertexData();

        pcClearShader* pShader = (pcClearShader*)pcRedShader::Create(
            0x5C6E1222 /* "clear" */, 0x403, 0, 0, 0, RedColor::WHITE, RedColor::BLACK, 32.0f);
        pShader->m_pTex = FLRenderer::pcGetPreviousFrameTexture();
        pShader->m_pAlphaMaskTex = RedTexture::Find(0xEA24E62E /* "whitecircle" */);
        pShader->m_blendMode = pcClearShader::BLENDMODE_BLEND;
        RedRenderer::pcRenderPrimitive(pPrimitive, pShader, gMatrixIdentity,
                                       sViewTransitions[iView].blurColor, 0x200, 0, 0, 0);
        pPrimitive->Release();
        pShader->Release();
    }
}

// FUNCTION: SWBF2 0x006bf830
RedTexture* FLRenderer::pcGetPreviousFrameTexture()
{
    return m_previousFrameTex;
}

// FUNCTION: SWBF2 0x006bf890
void FLRenderer::pcUpdateRefractionBuffer()
{
    if (!RedRenderer::pcCanStretchFromTextures())
    {
        return;
    }
    if (!RedRenderer::pcGetRenderOptions().distortion)
    {
        return;
    }

    float fMinX, fMinY, fMaxX, fMaxY;
    RedRenderer::pcGetViewportExtents(fMinX, fMinY, fMaxX, fMaxY);
    RECT srcRect;
    RECT destRect;
    destRect.left = 0;
    destRect.top = 0;
    srcRect.left = (int)fMinX;
    srcRect.top = (int)fMinY;
    srcRect.right = (int)fMaxX;
    srcRect.bottom = (int)fMaxY;
    destRect.right = RedRenderer::pcGetBuffer(PC_BUFFER_REFRACTION)->m_uiWidth;
    destRect.bottom = RedRenderer::pcGetBuffer(PC_BUFFER_REFRACTION)->m_uiHeight;

    RedRenderer::pcCopyBackBuffer(&srcRect, RedRenderer::pcGetBuffer(PC_BUFFER_REFRACTION),
                                  &destRect, "refraction");
}

namespace FLRenderer
{
// GLOBAL: SWBF2 0x008f6e04
// m_numPotentialReflections
unsigned int m_numPotentialReflections;
// GLOBAL: SWBF2 0x008f6e08
// m_potentialReflections
Renderable* m_potentialReflections[50];
}

// FUNCTION: SWBF2 0x006bb840
void FLRenderer::AddRenderable(Renderable* renderable, RENDERABLE_PHASE phase, int value)
{
    FLRenderer::RenderableList* bucket = &FLRenderer::_RenderableLists[phase];
    PblOrderedList<Renderable, int>* list = renderable->_RenderableNode._pList;
    if (list == bucket)
    {
        if (value != renderable->_RenderableNode._iOrder)
        {
            bucket->Remove(renderable);
            bucket->Add(renderable, value);
        }
    }
    else if (!list)
    {
        bucket->Add(renderable, value);
        if (renderable->HasReflection())
        {
            unsigned int count = FLRenderer::m_numPotentialReflections;
            FLRenderer::m_potentialReflections[count] = renderable;
            FLRenderer::m_numPotentialReflections = count + 1;
        }
    }
}

// FUNCTION: SWBF2 0x006bce60
bool FLRenderer::IsRenderableActive(const Renderable* renderable, RENDERABLE_PHASE index)
{
    if (index < 10)
    {
        return renderable->_RenderableNode._pList == &FLRenderer::_RenderableLists[index];
    }
    return renderable->_RenderableNode._pList != 0;
}

// FUNCTION: SWBF2 0x006bcfc0
void FLRenderer::RemoveRenderable(Renderable* renderable)
{

    if (!renderable->_RenderableNode._pList)
    {
        return;
    }

    renderable->_RenderableNode._pList->Remove(&renderable->_RenderableNode);

    if (!renderable->HasReflection())
    {
        return;
    }

    unsigned int count = FLRenderer::m_numPotentialReflections;
    for (unsigned int i = 0; i < count; ++i)
    {
        if (FLRenderer::m_potentialReflections[i] == renderable)
        {
            FLRenderer::m_potentialReflections[i] =
                FLRenderer::m_potentialReflections[--count];
            FLRenderer::m_numPotentialReflections = count;
            return;
        }
    }
}
