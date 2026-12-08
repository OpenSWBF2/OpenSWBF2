#include "PebbleFL/pc/pcD3dxMath.h"
#include <math.h>

#include <stdio.h>
#include <string.h>

#include "RedInterfaceScreen.h"
#include "RedBitmapElement.h"
#include "RedEngineFL/Util/RedLog.h"
#include "Red3DModelElementLite.h"
#include "RedHotSpot.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Graphics/RedDirectionalLight.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "PebbleFL/Common/PblMath.h"

// GLOBAL: SWBF2 0x00772a70
// __xmm@000000003f8000000000000000000000

class PblMatrix;
extern PblMatrix gMatrixIdentity;

// SYNTHETIC: SWBF2 0x00407b60
// `dynamic initializer for 'RedInterfaceScreen::s_screenFull''
// SYNTHETIC: SWBF2 0x007698d0
// `dynamic atexit destructor for 'RedInterfaceScreen::s_screenFull''

// GLOBAL: SWBF2 0x0093e4a4
// RedInterfaceScreen::s_screenFull
RedInterfaceScreen RedInterfaceScreen::s_screenFull;

// SYNTHETIC: SWBF2 0x00407aa0
// `dynamic initializer for 'RedInterfaceScreen::s_directionalLight''
// SYNTHETIC: SWBF2 0x00769890
// `dynamic atexit destructor for 'RedInterfaceScreen::s_directionalLight''

// GLOBAL: SWBF2 0x0093e4f0
// RedInterfaceScreen::s_directionalLight
RedDirectionalLight RedInterfaceScreen::s_directionalLight[2];

// SYNTHETIC: SWBF2 0x006c0a90
// RedDirectionalLight::`default constructor closure'

// SYNTHETIC: SWBF2 0x00407ad0
// `dynamic initializer for 'RedInterfaceScreen::s_lightingState''
// SYNTHETIC: SWBF2 0x007698b0
// `dynamic atexit destructor for 'RedInterfaceScreen::s_lightingState''

// GLOBAL: SWBF2 0x007decb8
// RedInterfaceScreen::s_lightingState
RedLightingState RedInterfaceScreen::s_lightingState;

// SYNTHETIC: SWBF2 0x00407a70
// `dynamic initializer for 'RedInterfaceScreen::sSQRT3''

// GLOBAL: SWBF2 0x0093e4d4
// RedInterfaceScreen::sSQRT3
float RedInterfaceScreen::sSQRT3 = (float)sqrt(3.0);

const float RedInterfaceScreen::sfNear = 1.0f;
const float RedInterfaceScreen::sfFar = 10000.0f;
// SYNTHETIC: SWBF2 0x00407ba0
// `dynamic initializer for 'RedInterfaceScreen::sfWidth''

// GLOBAL: SWBF2 0x0093e4e0
// RedInterfaceScreen::sfWidth
float RedInterfaceScreen::sfWidth = RedInterfaceScreen::sSQRT3 * (2.0f / 3.0f);
// SYNTHETIC: SWBF2 0x00407b80
// `dynamic initializer for 'RedInterfaceScreen::sfHeight''

// GLOBAL: SWBF2 0x0093e4d0
// RedInterfaceScreen::sfHeight
float RedInterfaceScreen::sfHeight = RedInterfaceScreen::sSQRT3 * 0.5f;

// GLOBAL: SWBF2 0x007dec90
float gRedInterfaceTranslateX = 1.0f;
// GLOBAL: SWBF2 0x007dec94
float gRedInterfaceTranslateY = 1.0f;
// GLOBAL: SWBF2 0x007dec98
float gRedInterfaceTranslateZ = 1.0f;
// GLOBAL: SWBF2 0x007dec9c
float gRedInterfaceScaleX = 1.0f;
// GLOBAL: SWBF2 0x007deca0
float gRedInterfaceScaleY = 1.0f;

// FUNCTION: SWBF2 0x006c0910
RedInterfaceScreen::RedInterfaceScreen()
    : m_uiWidthInPixels(0),
      m_uiHeightInPixels(0),
      m_fSafeZoneOffsetX(0.0f),
      m_fSafeZoneOffsetY(0.0f),
      m_fSafeZoneWidth(1.0f),
      m_fSafeZoneHeight(1.0f)
{
    s_directionalLight[0].SetShadowCaster(false);
    s_directionalLight[0].SetSpecularCaster(true);
    s_directionalLight[1].SetShadowCaster(false);
    s_directionalLight[1].SetSpecularCaster(false);

    memset(&s_lightingState, 0, sizeof(s_lightingState));
    s_lightingState.pDirectionalFactor[0] = 1.0f;
    s_lightingState.pDirectionalFactor[1] = 1.0f;
    s_lightingState.pDirectionalLights[0] = &s_directionalLight[0];
    s_lightingState.pDirectionalLights[1] = &s_directionalLight[1];
    s_lightingState.numDirectionalLights = 2;

    if (s_directionalLight[0].IsSpecularCaster())
    {
        ++s_lightingState.numSpecularLights;
    }
    if (s_directionalLight[1].IsSpecularCaster())
    {
        ++s_lightingState.numSpecularLights;
    }
}

// GLOBAL: SWBF2 0x007729b4
const float RedInterfaceScreen::LEFT = 0.0f;
// GLOBAL: SWBF2 0x007729bc
const float RedInterfaceScreen::TOP = 0.0f;
// GLOBAL: SWBF2 0x007729b8
const float RedInterfaceScreen::RIGHT = 1.0f;
// GLOBAL: SWBF2 0x007729c0
const float RedInterfaceScreen::BOTTOM = 1.0f;
// GLOBAL: SWBF2 0x007729c4
const float RedInterfaceScreen::CENTER = 0.5f;

// GLOBAL: SWBF2 0x007deca8 -- see the header for the two routes and why the

float RedInterfaceScreen::s_fScreenBottomV = 1.0f;

// FUNCTION: SWBF2 0x006c14c0
void RedInterfaceScreen::SetDimensions(unsigned int uiWidth, unsigned int uiHeight)
{
    m_uiWidthInPixels = uiWidth;
    m_uiHeightInPixels = uiHeight;
}

// FUNCTION: SWBF2 0x006c14e0
void RedInterfaceScreen::SetSafeZone(float fPercent)
{
    fPercent = Clamp(fPercent, 0.0f, 1.0f);

    m_fSafeZoneHeight = fPercent;
    m_fSafeZoneWidth = fPercent;

    float fMargin = (1.0f - fPercent) * 0.5f;
    m_fSafeZoneOffsetY = fMargin;
    m_fSafeZoneOffsetX = fMargin;
}

// FUNCTION: SWBF2 0x006c1530
void RedInterfaceScreen::SetSafeZone(float fWidth, float fHeight, float fOffsetX, float fOffsetY)
{
    float fRight = Clamp(fWidth + fOffsetX, 0.0f, 1.0f);
    float fBottom = Clamp(fHeight + fOffsetY, 0.0f, 1.0f);

    m_fSafeZoneOffsetX = Clamp(fOffsetX, 0.0f, 1.0f);
    m_fSafeZoneOffsetY = Clamp(fOffsetY, 0.0f, 1.0f);

    m_fSafeZoneWidth = Max(fRight - m_fSafeZoneOffsetX, 0.0f);
    m_fSafeZoneHeight = Max(fBottom - m_fSafeZoneOffsetY, 0.0f);
}

static const float kInv255 = 1.0f / 255.0f;

// FUNCTION: SWBF2 0x006c0a00
RedScreenGroupElement::RedScreenGroupElement(const char* pcName)
    : RedGroupElement(pcName)
{
    m_bUseSafeZone = false;
    m_bUsePerspectiveHack = false;
    m_bHudReferenceLayout = false;
    m_bReferenceLayout = false;

    m_fScreenRelativeY = 0.0f;
    m_fScreenRelativeX = 0.0f;
}

// FUNCTION: SWBF2 0x006c0a40
RedScreenGroupElement::RedScreenGroupElement()
{
    m_bUseSafeZone = false;
    m_bUsePerspectiveHack = false;
    m_bHudReferenceLayout = false;
    m_bReferenceLayout = false;

    m_fScreenRelativeY = 0.0f;
    m_fScreenRelativeX = 0.0f;
}

// FUNCTION: SWBF2 0x006c0b90
void RedScreenGroupElement::AddToRedScreen()
{
    RedInterfaceScreen::s_screenFull.AddElement(this);
}

// FUNCTION: SWBF2 0x006c0b20
bool RedInterfaceScreen::AddElement(RedScreenGroupElement* pElement)
{
    PblList<RedScreenGroupElement>::Node* pNode =
        (PblList<RedScreenGroupElement>::Node*)&pElement->m_groupNode;
    if (pNode->_pList)
    {
        return false;
    }

    const unsigned char uOrder = pElement->m_zorder;
    PblList<RedScreenGroupElement>::Itor it = m_children.Begin();
    while (it != m_children.End())
    {
        unsigned char uOther = it->m_zorder;
        if (uOrder > uOther)
        {
            break;
        }
        ++it;
    }

    m_children.AddBefore(it.GetNode(), pNode, pElement);
    return true;
}

float RedInterfaceScreen::GetScreenAspect()
{
    return RedRenderer::GetScreenAspectRatio();
}

float RedInterfaceScreen::GetAspectCorrection()
{
    return 0.75f / GetScreenAspect();
}

bool RedInterfaceScreen::IsWiderThan43()
{
    return GetScreenAspect() < 0.75f;
}

static unsigned int GetHud169Width()
{
    return (RedInterfaceScreen::GetScreenHeight() * 16u + 8u) / 9u;
}

bool RedInterfaceScreen::IsWiderThan169()
{
    return GetScreenWidth() > GetHud169Width();
}

static float GetHudScreenWidth()
{
    if (RedInterfaceScreen::IsWiderThan169())
    {
        return (float)GetHud169Width();
    }
    return (float)(int)RedInterfaceScreen::GetScreenWidth();
}

static float GetHudScreenLeft()
{
    if (RedInterfaceScreen::IsWiderThan169())
    {
        return (float)(int)(((float)RedInterfaceScreen::GetScreenWidth() - GetHudScreenWidth()) * 0.5f);
    }
    return 0.0f;
}

static const unsigned int kHudReferenceHeight = 1080;
static const float kHudDesignWidth = 800.0f;
static const float kHudDesignHeight = 600.0f;

static float GetReferenceScale()
{
    if (RedInterfaceScreen::GetScreenHeight() > kHudReferenceHeight)
    {
        return (float)RedInterfaceScreen::GetScreenHeight() / (float)kHudReferenceHeight;
    }
    return 1.0f;
}

static float ScreenToReference(float fPixels)
{
    if (RedInterfaceScreen::GetScreenHeight() > kHudReferenceHeight)
    {
        return fPixels * (float)kHudReferenceHeight / (float)RedInterfaceScreen::GetScreenHeight();
    }
    return fPixels;
}

static float GetScreenToAreaWidth()
{
    if (RedInterfaceScreen::IsWiderThan169())
    {
        return (float)(int)RedInterfaceScreen::GetScreenWidth() / GetHudScreenWidth();
    }
    return 1.0f;
}

static float GetAreaAspectRatio()
{
    if (RedInterfaceScreen::IsWiderThan169())
    {
        return (float)RedInterfaceScreen::GetScreenHeight() / GetHudScreenWidth();
    }
    return RedInterfaceScreen::GetScreenAspect();
}

float RedInterfaceScreen::GetHudResolutionScale()
{
    return (float)GetScreenHeight() / kHudDesignHeight;
}

float RedInterfaceScreen::s_fHudReferenceScale = 1.0f;

float RedInterfaceScreen::FixHudReferenceScale()
{
    s_fHudReferenceScale = GetHudResolutionScale();
    return s_fHudReferenceScale;
}

float RedInterfaceScreen::ScreenToHudLayout(float fPixels)
{
    return fPixels * kHudDesignHeight / (float)GetScreenHeight();
}

float RedInterfaceScreen::GetHudModelDepthMultiplier()
{
    return Red3DModelElementLite::GetLayoutDepthMultiplier(
        true, GetHudReferenceScale() * GetScreenToHudWidth());
}

bool RedInterfaceScreen::s_bReferenceLayoutActive = false;

float RedInterfaceScreen::GetLayoutScale()
{
    return s_bReferenceLayoutActive ? GetReferenceScale() : 1.0f;
}

float RedInterfaceScreen::GetLayoutWidth()
{
    return s_bReferenceLayoutActive ? ScreenToReference(GetHudScreenWidth())
                                    : (float)GetScreenWidth();
}

float RedInterfaceScreen::GetLayoutHeight()
{
    return s_bReferenceLayoutActive ? ScreenToReference((float)(int)GetScreenHeight())
                                    : (float)GetScreenHeight();
}

float RedInterfaceScreen::GetLayoutLeftRelative()
{
    return s_bReferenceLayoutActive ? GetHudLeftRelative() : 0.0f;
}

float RedInterfaceScreen::GetLayoutAspectCorrection()
{
    return s_bReferenceLayoutActive ? 0.75f / GetAreaAspectRatio() : GetAspectCorrection();
}

float RedInterfaceScreen::GetScreenToLayoutWidth()
{
    return s_bReferenceLayoutActive ? GetScreenToAreaWidth() : 1.0f;
}

float RedInterfaceScreen::ScreenToLayout(float fPixels)
{
    return s_bReferenceLayoutActive ? ScreenToReference(fPixels) : fPixels;
}

float RedInterfaceScreen::GetHudWidth()
{
    return kHudDesignWidth;
}

float RedInterfaceScreen::GetHudHeight()
{
    return kHudDesignHeight;
}

float RedInterfaceScreen::GetHudAreaWidth()
{
    return ScreenToHudLayout(GetHudScreenWidth());
}

float RedInterfaceScreen::GetHudLeft()
{
    return ScreenToHudLayout(GetHudScreenLeft());
}

float RedInterfaceScreen::GetScreenToHudWidth()
{
    return ScreenToHudLayout((float)(int)GetScreenWidth()) / kHudDesignWidth;
}

float RedInterfaceScreen::s_fScreenSafeZone = 1.0f;

void RedInterfaceScreen::SetScreenSafeZone(float fPercent)
{
    s_fScreenSafeZone = fPercent;
    if (!IsWiderThan169())
    {
        s_screenFull.SetSafeZone(fPercent);
        return;
    }
    const float fW = fPercent * GetHudScreenWidth() / (float)GetScreenWidth();
    s_screenFull.SetSafeZone(fW, fPercent, (1.0f - fW) * 0.5f, (1.0f - fPercent) * 0.5f);
}

float RedInterfaceScreen::GetHudUserScale()
{
    return (float)DisplayCfg::gDisplay.uiHudScale / 100.0f;
}

float RedInterfaceScreen::GetHudLeftRelative()
{
    return GetHudScreenLeft() / (float)GetScreenWidth();
}

float RedInterfaceScreen::GetHudAspectRatio()
{
    return kHudDesignHeight / kHudDesignWidth;
}

float RedInterfaceScreen::GetHudAspectCorrection()
{
    return 0.75f / GetHudAspectRatio();
}

static bool sbRectLogRequested;
static const RedInterfaceScreen* spRectLogged[8];
static unsigned int suRectLogged;

void RedInterfaceScreen::RequestRectLog()
{
    sbRectLogRequested = true;
    suRectLogged = 0;
}

static bool BeginRectLog(const RedInterfaceScreen* pScreen)
{
    if (!sbRectLogRequested)
    {
        return false;
    }
    if (!RedLog::Enabled(RedLog::LogRender, RedLog::Verbose))
    {
        sbRectLogRequested = false;
        return false;
    }
    for (unsigned int i = 0; i < suRectLogged; ++i)
    {
        if (spRectLogged[i] == pScreen)
        {
            sbRectLogRequested = false;
            suRectLogged = 0;
            return false;
        }
    }
    if (suRectLogged >= sizeof(spRectLogged) / sizeof(spRectLogged[0]))
    {
        sbRectLogRequested = false;
        suRectLogged = 0;
        return false;
    }
    spRectLogged[suRectLogged++] = pScreen;
    return true;
}

static void ProjectRectPoint(const PblMatrix& mContext, float fLocalX, float fLocalY, float& rfX,
                             float& rfY)
{
    const float fX = fLocalX * mContext.m[0][0] + fLocalY * mContext.m[1][0] + mContext.m[3][0];
    const float fY = fLocalX * mContext.m[0][1] + fLocalY * mContext.m[1][1] + mContext.m[3][1];
    const float fZ = fLocalX * mContext.m[0][2] + fLocalY * mContext.m[1][2] + mContext.m[3][2];
    const float fInvZ = fZ != 0.0f ? -1.0f / fZ : 0.0f;
    const float fNX = fX * RedHotSpot::s_fCotHalfFOVx * fInvZ;
    const float fNY = fY * RedHotSpot::s_fCotHalfFOVy * fInvZ;
    rfX = (fNX + 1.0f) * (float)RedInterfaceScreen::GetScreenWidth() * 0.5f;
    rfY = (1.0f - fNY) * (float)RedInterfaceScreen::GetScreenHeight() * 0.5f;
}

static void LogRectTree(RedInterfaceElement* pElement, const PblMatrix& mParent, const char* pcScreen,
                        unsigned int uiGroup, int iPersp, char* pcPath, size_t uiLen, size_t uiCap)
{
    PblMatrix mContext = pElement->GetMatrix() * mParent;
    mContext.m[3][0] = floorf(mContext.m[3][0] + 0.5f);
    mContext.m[3][1] = floorf(mContext.m[3][1] + 0.5f);
    mContext.m[3][3] = 1.0f;

    float fOX, fOY, fAX, fAY, fBX, fBY;
    ProjectRectPoint(mContext, 0.0f, 0.0f, fOX, fOY);
    ProjectRectPoint(mContext, 1.0f, 0.0f, fAX, fAY);
    ProjectRectPoint(mContext, 0.0f, 1.0f, fBX, fBY);
    const float fSX = sqrtf((fAX - fOX) * (fAX - fOX) + (fAY - fOY) * (fAY - fOY));
    const float fSY = sqrtf((fBX - fOX) * (fBX - fOX) + (fBY - fOY) * (fBY - fOY));

    char acRect[96] = "-";
    if (pElement->IsBitmap())
    {
        float fLeft, fTop, fRight, fBottom;
        static_cast<RedBitmapElement*>(pElement)->GetRect(fLeft, fTop, fRight, fBottom);
        float fX0, fY0, fX1, fY1;
        ProjectRectPoint(mContext, fLeft, fTop, fX0, fY0);
        ProjectRectPoint(mContext, fRight, fBottom, fX1, fY1);
        snprintf(acRect, sizeof(acRect), "%.1f,%.1f,%.1f,%.1f", fX0, fY0, fX1, fY1);
    }

    LOG(LogRender, Verbose,
        "Interface rect screen=%s group=%u path=%s on=%d persp=%d ox=%.1f oy=%.1f sx=%.4f "
        "sy=%.4f rect=%s",
        pcScreen, uiGroup, uiLen ? pcPath : "root", (int)pElement->IsEnabled(), iPersp, fOX, fOY,
        fSX, fSY, acRect);

    if (!pElement->IsGroup())
    {
        return;
    }
    RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
    unsigned int uiChild = 0;
    for (PblList<RedInterfaceElement>::Itor it = pGroup->m_children.Begin();
         it != pGroup->m_children.End(); ++it, ++uiChild)
    {
        int iWritten = snprintf(pcPath + uiLen, uiCap - uiLen, uiLen ? ".%u" : "%u", uiChild);
        size_t uiNext = uiLen;
        if (iWritten > 0)
        {
            uiNext = uiLen + (size_t)iWritten;
            if (uiNext > uiCap - 1)
            {
                uiNext = uiCap - 1;
            }
        }
        LogRectTree(it, mContext, pcScreen, uiGroup, iPersp, pcPath, uiNext, uiCap);
        pcPath[uiLen] = '\0';
    }
}

// FUNCTION: SWBF2 0x006c0de0
void RedInterfaceElement::Render(const PblMatrix& mParent, const RedColor& color)
{
    if (!m_bEnabled)
    {
        return;
    }

    PblMatrix mContext = m_mLocal * mParent;

    mContext.m[3][0] = floorf(mContext.m[3][0] + 0.5f);
    mContext.m[3][1] = floorf(mContext.m[3][1] + 0.5f);

    mContext.m[3][3] = 1.0f;

    RenderUsingContext(mContext, m_color * color);

    if (m_pHotSpot)
    {
        m_pHotSpot->SetContext(mContext);
    }
}

// FUNCTION: SWBF2 0x006c0f70
void RedInterfaceScreen::Render() const
{
    const bool bShadowMap = RedShadowMap::IsShadowMapEnabled();
    if (bShadowMap)
    {
        RedShadowMap::_bShadowMapEnable = false;
    }
    const bool bFog = RedRenderer::GetFogEnable();
    RedRenderer::SetFogEnable(false);
    const RedCamera* pOldCamera = RedRenderer::GetCamera();

    // GLOBAL: SWBF2 0x0093e750
    static RedCamera camera;
    camera.SetMatrix(gMatrixIdentity);
    camera.SetFrustum(sfNear, sfFar, sfWidth,
                      (float)m_uiHeightInPixels * sfWidth * sfHeight /
                          ((float)m_uiWidthInPixels * sfHeight));
    RedRenderer::SetCamera(&camera);

    const float fNearSceneStart = RedRenderer::pcGetNearSceneStart();
    const float fNearSceneEnd = RedRenderer::pcGetNearSceneEnd();
    RedRenderer::pcSetNearSceneStart(0.0f);
    RedRenderer::pcSetNearSceneEnd(0.0f);
    RedRenderer::BeginScene();
    RedHotSpot::UpdateCamera();

    gRedInterfaceScaleX = gRedInterfaceTranslateZ = 640.0f / (float)GetScreenWidth();
    gRedInterfaceScaleY = 480.0f / (float)GetScreenHeight();
    const float fDepth = (float)m_uiWidthInPixels / sfWidth;

    float fScaleX, fScaleY, fUnitX, fUnitY;
    GetScale(fScaleX, fScaleY, fUnitX, fUnitY);

    PblMatrix mScreen;
    PblMatrix mPerspective;

    mPerspective.m[1][1] = gRedInterfaceScaleY * fUnitY;
    mPerspective.m[0][0] = gRedInterfaceScaleX * fUnitX;
    mPerspective.m[0][1] = 0.0f;
    mPerspective.m[0][2] = 0.0f;
    mPerspective.m[0][3] = 0.0f;
    mPerspective.m[1][0] = 0.0f;
    mPerspective.m[1][2] = 0.0f;
    mPerspective.m[1][3] = 0.0f;
    mPerspective.m[2][0] = 0.0f;
    mPerspective.m[2][1] = 0.0f;
    mPerspective.m[2][2] = 1.0f;
    mPerspective.m[2][3] = 0.0f;
    mPerspective.m[3][0] = 0.0f;
    mPerspective.m[3][1] = 0.0f;
    mPerspective.m[3][2] = 0.0f;
    mPerspective.m[3][3] = 1.0f;

    mScreen.m[0][0] = fUnitX;
    mScreen.m[0][1] = 0.0f;
    mScreen.m[0][2] = 0.0f;
    mScreen.m[0][3] = 0.0f;
    mScreen.m[1][0] = 0.0f;
    mScreen.m[1][1] = fUnitY;
    mScreen.m[1][2] = 0.0f;
    mScreen.m[1][3] = 0.0f;
    mScreen.m[2][0] = 0.0f;
    mScreen.m[2][1] = 0.0f;
    mScreen.m[2][2] = 1.0f;
    mScreen.m[2][3] = 0.0f;
    mScreen.m[3][0] = 0.0f;
    mScreen.m[3][1] = 0.0f;
    mScreen.m[3][2] = 0.0f;
    mScreen.m[3][3] = 1.0f;

    const bool bRectLog = BeginRectLog(this);
    char acRectScreen[16] = "full";
    if (bRectLog && this != &s_screenFull)
    {
        snprintf(acRectScreen, sizeof(acRectScreen), "view%u", FLRenderer::mView);
    }
    unsigned int uiRectGroup = 0;
    for (PblList<RedScreenGroupElement>::Itor it = m_children.Begin(); it != m_children.End(); ++it)
    {
        RedScreenGroupElement* pGroup = it;
        const bool bReference = pGroup->m_bReferenceLayout && s_bReferenceLayoutActive;
        float fX, fY;
        if (pGroup->m_bUseSafeZone)
        {
            fX = m_fSafeZoneWidth * pGroup->m_fScreenRelativeX + m_fSafeZoneOffsetX;
            fY = m_fSafeZoneHeight * pGroup->m_fScreenRelativeY + m_fSafeZoneOffsetY;
        }
        else
        {
            fX = pGroup->m_fScreenRelativeX;
            fY = pGroup->m_fScreenRelativeY;
            if (bReference)
            {
                fX = GetLayoutLeftRelative() + fX / GetScreenToLayoutWidth();
            }
        }

        const bool bPerspective = pGroup->m_bUsePerspectiveHack;
        const float fLayout = bReference ? GetLayoutScale() : 1.0f;
        Red3DModelElementLite::SetPerspectiveHack(bPerspective);
        Red3DModelElementLite::SetPerspectiveLayoutScale(
            pGroup->m_bHudReferenceLayout ? GetHudReferenceScale() * GetScreenToHudWidth() : 1.0f);
        if (bPerspective)
        {
            mPerspective[3] = PblVector3(
                gRedInterfaceScaleX * fScaleX * (fX - 0.5f) * gRedInterfaceTranslateX,
                gRedInterfaceScaleY * fScaleY * (fY - 0.5f) * gRedInterfaceTranslateY,
                -(gRedInterfaceTranslateZ * fDepth));
            mPerspective.m[3][3] = 1.0f;
        }
        else
        {
            mScreen.m[0][0] = fUnitX * fLayout;
            mScreen.m[1][1] = fUnitY * fLayout;
            mScreen[3] = PblVector3((fX - 0.5f) * fScaleX, (fY - 0.5f) * fScaleY, -fDepth);
            mScreen.m[3][3] = 1.0f;
        }
        if (bRectLog)
        {
            char acPath[128] = "";
            LogRectTree(pGroup, bPerspective ? mPerspective : mScreen, acRectScreen, uiRectGroup,
                        (int)bPerspective, acPath, 0, sizeof(acPath));
        }
        ++uiRectGroup;
        it->Render(it->m_bUsePerspectiveHack ? mPerspective : mScreen, RedColor::WHITE);
    }

    RedRenderer::EndScene();
    RedRenderer::SetCamera(pOldCamera);
    RedRenderer::pcSetNearSceneStart(fNearSceneStart);
    RedRenderer::pcSetNearSceneEnd(fNearSceneEnd);
    RedRenderer::SetFogEnable(bFog);
    if (bShadowMap)
    {
        RedShadowMap::_bShadowMapEnable = true;
    }
}

// SYNTHETIC: SWBF2 0x007698e0
// `RedInterfaceScreen::Render'::`5'::`dynamic atexit destructor for 'camera''

// SYNTHETIC: SWBF2 0x006c0ae0
// RedDirectionalLight::`scalar deleting destructor'

// FUNCTION: SWBF2 0x006c0b10
bool RedDirectionalLight::AABBIntersect(const PblVector3& vMin, const PblVector3& vMax) const
{
    return true;
}

// FUNCTION: SWBF2 0x006c0ba0
const PblMatrix& RedDirectionalLight::GetProjectionMatrix() const
{
    if (m_bProjectionDirty)
    {
        _RecalculateProjectionMatrix();
    }
    return (const PblMatrix&)m_mProjection;
}

// FUNCTION: SWBF2 0x006c0bc0
void RedInterfaceScreen::GetSafeArea(float& fLeft, float& fTop, float& fRight, float& fBottom)
{
    float fWidth, fHeight, fOffsetX, fOffsetY;
    GetSafeZone(fWidth, fHeight, fOffsetX, fOffsetY);

    fLeft = (float)GetScreenWidth() * fOffsetX;
    fRight = (fWidth + fOffsetX) * (float)GetScreenWidth();
    fTop = (float)GetScreenHeight() * fOffsetY;
    fBottom = (fHeight + fOffsetY) * (float)GetScreenHeight();
}

// FUNCTION: SWBF2 0x006c0ca0
void RedInterfaceScreen::GetSafeZone(float& fWidth, float& fHeight, float& fOffsetX, float& fOffsetY) const
{
    fOffsetX = m_fSafeZoneOffsetX;
    fOffsetY = m_fSafeZoneOffsetY;
    fWidth = m_fSafeZoneWidth;
    fHeight = m_fSafeZoneHeight;
}

// FUNCTION: SWBF2 0x006c0cd0
void RedInterfaceScreen::GetScale(float& fScaleX, float& fScaleY, float& fUnitX, float& fUnitY) const
{
    fScaleX = (float)m_uiWidthInPixels;
    fScaleY = -(float)m_uiHeightInPixels;
    fUnitX = 1.0f;
    fUnitY = -1.0f;
}

// FUNCTION: SWBF2 0x006c0a80
RedInterfaceScreen::~RedInterfaceScreen()
{
    RemoveAllElements();
}

// FUNCTION: SWBF2 0x006c0d40
void RedInterfaceScreen::RemoveAllElements()
{
    while (m_children.GetCount())
    {
        m_children.GetFirst()->_pObject->Cleanup();
        m_children.Remove(m_children.GetFirst());
    }
}

// FUNCTION: SWBF2 0x006c0d90
bool RedInterfaceScreen::RemoveElement(RedScreenGroupElement* pElement)
{
    PblList<RedScreenGroupElement>::Node* pNode =
        (PblList<RedScreenGroupElement>::Node*)&pElement->m_groupNode;
    if (pNode->_pList != &m_children)
    {
        return false;
    }

    m_children.Remove(pNode);
    return true;
}

// FUNCTION: SWBF2 0x006c0dd0
void RedScreenGroupElement::RemoveFromRedScreen()
{
    RedInterfaceScreen::s_screenFull.RemoveElement(this);
}

// FUNCTION: SWBF2 0x006c15e0
bool RedDirectionalLight::SphereIntersect(const PblVector3& vCenter, float fRadius) const
{
    return true;
}
