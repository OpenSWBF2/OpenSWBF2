#include "PebbleFL/pc/pcD3dxMath.h"
#include <math.h>

#include <stdio.h>
#include <string.h>

#include "RedInterfaceScreen.h"
#include "RedBitmapElement.h"
#include "RedBorderElement.h"
#include "RedMaskedBitmapElement.h"
#include "RedTextElement.h"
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
    m_bCppHud = false;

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
    m_bCppHud = false;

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

static unsigned int Hud169Width(unsigned int uiHeight)
{
    return (uiHeight * 16u + 8u) / 9u;
}

static unsigned int GetHud169Width()
{
    return Hud169Width(RedInterfaceScreen::GetScreenHeight());
}

bool RedInterfaceScreen::IsWiderThan169(unsigned int uiWidth, unsigned int uiHeight)
{
    return uiWidth > Hud169Width(uiHeight);
}

bool RedInterfaceScreen::IsWiderThan169()
{
    return IsWiderThan169(GetScreenWidth(), GetScreenHeight());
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

unsigned int RedInterfaceScreen::s_uiHudWidth = 0;

void RedInterfaceScreen::FixHudWidth()
{
    s_uiHudWidth = DisplayCfg::gDisplay.uiHudWidth;
}

static float GetHudAnchorWidth()
{
    if (RedInterfaceScreen::IsWiderThan169())
    {
        const unsigned int uiExtra = RedInterfaceScreen::GetScreenWidth() - GetHud169Width();
        return (float)(GetHud169Width() + uiExtra * RedInterfaceScreen::GetHudWidthPercent() / 100u);
    }
    return GetHudScreenWidth();
}

static float GetHudAnchorLeft()
{
    return (float)(int)(((float)(int)RedInterfaceScreen::GetScreenWidth() - GetHudAnchorWidth()) * 0.5f);
}

static const unsigned int kHudReferenceHeight = 1080;
static const float kHudDesignWidth = 800.0f;
static const float kHudDesignHeight = 600.0f;
static const float kHudRowStretch = 0.75f * 1280.0f / 720.0f;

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
    return s_bReferenceLayoutActive ? GetHudScreenLeft() / (float)GetScreenWidth() : 0.0f;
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

float RedInterfaceScreen::ScreenToLayoutRelativeX(float fX)
{
    return (fX - GetLayoutLeftRelative()) * GetScreenToLayoutWidth();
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
    return ScreenToHudLayout(GetHudAnchorWidth());
}

float RedInterfaceScreen::GetHudLeft()
{
    return ScreenToHudLayout(GetHudAnchorLeft());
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

float RedInterfaceScreen::GetHudElementScale()
{
    const float fFit = GetHudAreaWidth() / kHudDesignWidth;
    return GetHudUserScale() * (fFit < 1.0f ? fFit : 1.0f);
}

float RedInterfaceScreen::GetHudLeftRelative()
{
    return GetHudAnchorLeft() / (float)GetScreenWidth();
}

float RedInterfaceScreen::GetHudAnchorShift()
{
    return 2.0f * (GetHudScreenLeft() - GetHudAnchorLeft()) / (float)GetScreenWidth();
}

float RedInterfaceScreen::GetHudRowScale()
{
    return kHudRowStretch * (2.0f - kHudRowStretch);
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

static float sfSnapPixelsPerUnit = 1.0f;

static void SnapToPixels(PblMatrix& rContext)
{
    rContext.m[3][0] = floorf(rContext.m[3][0] * sfSnapPixelsPerUnit + 0.5f) / sfSnapPixelsPerUnit;
    rContext.m[3][1] = floorf(rContext.m[3][1] * sfSnapPixelsPerUnit + 0.5f) / sfSnapPixelsPerUnit;
}

static void ProjectRectPoint(const PblMatrix& mContext, float fLocalX, float fLocalY, float& rfX,
                             float& rfY, float& rfInvZ)
{
    const float fX = fLocalX * mContext.m[0][0] + fLocalY * mContext.m[1][0] + mContext.m[3][0];
    const float fY = fLocalX * mContext.m[0][1] + fLocalY * mContext.m[1][1] + mContext.m[3][1];
    const float fZ = fLocalX * mContext.m[0][2] + fLocalY * mContext.m[1][2] + mContext.m[3][2];
    const float fInvZ = fZ != 0.0f ? -1.0f / fZ : 0.0f;
    const float fNX = fX * RedHotSpot::s_fCotHalfFOVx * fInvZ;
    const float fNY = fY * RedHotSpot::s_fCotHalfFOVy * fInvZ;
    rfX = (fNX + 1.0f) * (float)RedInterfaceScreen::GetScreenWidth() * 0.5f;
    rfY = (1.0f - fNY) * (float)RedInterfaceScreen::GetScreenHeight() * 0.5f;
    rfInvZ = fInvZ;
}

static void ProjectRectPoint(const PblMatrix& mContext, float fLocalX, float fLocalY, float& rfX,
                             float& rfY)
{
    float fInvZ;
    ProjectRectPoint(mContext, fLocalX, fLocalY, rfX, rfY, fInvZ);
}

void RedInterfaceScreen::ProjectRectBox(const PblMatrix& mContext, float fLeft, float fTop,
                                        float fRight, float fBottom, float& rfX0, float& rfY0,
                                        float& rfX1, float& rfY1)
{
    const float afLocal[4][2] = {
        { fLeft, fTop }, { fRight, fTop }, { fLeft, fBottom }, { fRight, fBottom }
    };
    float fX0 = 0.0f, fY0 = 0.0f, fX1 = 0.0f, fY1 = 0.0f;
    for (unsigned int i = 0; i < 4; ++i)
    {
        float fX, fY;
        ProjectRectPoint(mContext, afLocal[i][0], afLocal[i][1], fX, fY);
        fX0 = i && fX0 < fX ? fX0 : fX;
        fY0 = i && fY0 < fY ? fY0 : fY;
        fX1 = i && fX1 > fX ? fX1 : fX;
        fY1 = i && fY1 > fY ? fY1 : fY;
    }
    rfX0 = fX0;
    rfY0 = fY0;
    rfX1 = fX1;
    rfY1 = fY1;
}

void RedInterfaceScreen::ProjectDrawnBox(const PblMatrix& mContext, float fLeft, float fTop,
                                         float fRight, float fBottom, float* pfBox,
                                         float* pfShadow)
{
    const float afLocal[4][2] = {
        { fLeft, fTop }, { fRight, fTop }, { fLeft, fBottom }, { fRight, fBottom }
    };
    const float fW = (float)GetScreenWidth();
    const float fH = (float)GetScreenHeight();
    for (unsigned int i = 0; i < 4; ++i)
    {
        float fX, fY, fInvZ;
        ProjectRectPoint(mContext, afLocal[i][0], afLocal[i][1], fX, fY, fInvZ);
        const float fSX = fX + fW * fInvZ;
        const float fSY = fY + fH * fInvZ;
        pfBox[0] = i && pfBox[0] < fX ? pfBox[0] : fX;
        pfBox[1] = i && pfBox[1] < fY ? pfBox[1] : fY;
        pfBox[2] = i && pfBox[2] > fX ? pfBox[2] : fX;
        pfBox[3] = i && pfBox[3] > fY ? pfBox[3] : fY;
        pfShadow[0] = i && pfShadow[0] < fSX ? pfShadow[0] : fSX;
        pfShadow[1] = i && pfShadow[1] < fSY ? pfShadow[1] : fSY;
        pfShadow[2] = i && pfShadow[2] > fSX ? pfShadow[2] : fSX;
        pfShadow[3] = i && pfShadow[3] > fSY ? pfShadow[3] : fSY;
    }
}

void RedInterfaceScreen::ProjectPoint(const PblMatrix& mContext, float fLocalX, float fLocalY,
                                      float& rfX, float& rfY, float& rfShadowX, float& rfShadowY)
{
    float fInvZ;
    ProjectRectPoint(mContext, fLocalX, fLocalY, rfX, rfY, fInvZ);
    rfShadowX = rfX + (float)GetScreenWidth() * fInvZ;
    rfShadowY = rfY + (float)GetScreenHeight() * fInvZ;
}

bool RedInterfaceScreen::ProjectWorldPoint(const PblMatrix& mViewProj, const PblVector3& vWorld, float fShift,
                                           float& rfX, float& rfY)
{
    float afClip[4];
    for (unsigned int j = 0; j < 4; ++j)
    {
        afClip[j] = vWorld.x * mViewProj.m[0][j] + vWorld.y * mViewProj.m[1][j] + vWorld.z * mViewProj.m[2][j] +
                    mViewProj.m[3][j];
    }
    if (afClip[3] <= 0.0f)
    {
        return false;
    }
    rfX = (afClip[0] / afClip[3] + fShift + 1.0f) * (float)GetScreenWidth() * 0.5f;
    rfY = (1.0f - afClip[1] / afClip[3]) * (float)GetScreenHeight() * 0.5f;
    return true;
}

bool RedInterfaceScreen::ProjectModelBox(Red3DModelElementLite& rModel, const PblMatrix& mContext,
                                         float* pfBox)
{
    return ProjectModelBox(rModel, mContext, RedRenderer::m_mSceneViewProjection, pfBox);
}

static PblMatrix samDrawnViewProj[2];
static bool sabDrawnViewProj[2];

bool RedInterfaceScreen::DrawnViewProjection(bool bFull, PblMatrix& rViewProj)
{
    const unsigned int uiSlot = bFull ? 1 : 0;
    if (!sabDrawnViewProj[uiSlot])
    {
        return false;
    }
    rViewProj = samDrawnViewProj[uiSlot];
    return true;
}

bool RedInterfaceScreen::ProjectModelBox(Red3DModelElementLite& rModel, const PblMatrix& mContext,
                                         const PblMatrix& mViewProj, float* pfBox)
{
    const PblBox* pBounds = rModel.GetLocalBounds();
    if (!pBounds)
    {
        return false;
    }
    PblMatrix mWorld;
    rModel.GetDrawMatrix(mContext, mWorld);
    const float fShift = rModel.GetScreenShiftX();
    const float fW = (float)GetScreenWidth();
    const float fH = (float)GetScreenHeight();
    for (unsigned int i = 0; i < 8; ++i)
    {
        const PblVector3 vLocal((i & 1) ? pBounds->_vMax.x : pBounds->_vMin.x,
                                (i & 2) ? pBounds->_vMax.y : pBounds->_vMin.y,
                                (i & 4) ? pBounds->_vMax.z : pBounds->_vMin.z);
        float fX, fY;
        if (!ProjectWorldPoint(mViewProj, mWorld.ApplyTransform(vLocal), fShift, fX, fY))
        {
            pfBox[0] = 0.0f;
            pfBox[1] = 0.0f;
            pfBox[2] = fW;
            pfBox[3] = fH;
            return true;
        }
        pfBox[0] = i && pfBox[0] < fX ? pfBox[0] : fX;
        pfBox[1] = i && pfBox[1] < fY ? pfBox[1] : fY;
        pfBox[2] = i && pfBox[2] > fX ? pfBox[2] : fX;
        pfBox[3] = i && pfBox[3] > fY ? pfBox[3] : fY;
    }
    return true;
}

static void ProjectRectBox(const PblMatrix& mContext, float fLeft, float fTop, float fRight,
                           float fBottom, char* pcOut, size_t uiCap)
{
    float fX0, fY0, fX1, fY1;
    RedInterfaceScreen::ProjectRectBox(mContext, fLeft, fTop, fRight, fBottom, fX0, fY0, fX1, fY1);
    snprintf(pcOut, uiCap, "%.2f %.2f %.2f %.2f", fX0, fY0, fX1, fY1);
}

static void DumpRectLine(FILE* pDump, RedInterfaceElement* pElement, const PblMatrix& mContext,
                         const char* pcScreen, unsigned int uiGroup, const char* pcPath,
                         bool bVisible, unsigned char ucAlpha, float fSX, float fSY)
{
    const char* pcType = "other";
    char acRect[96] = "- - - -";
    char acText[96] = "- - - - - -";
    float fLeft, fTop, fRight, fBottom;
    if (pElement->IsGroup())
    {
        pcType = "group";
    }
    else if (pElement->IsModel())
    {
        pcType = "model";
    }
    else if (pElement->IsBitmap())
    {
        pcType = "bitmap";
        static_cast<RedBitmapElement*>(pElement)->GetRect(fLeft, fTop, fRight, fBottom);
        ProjectRectBox(mContext, fLeft, fTop, fRight, fBottom, acRect, sizeof(acRect));
    }
    else if (pElement->IsBorderElement())
    {
        pcType = "border";
        float fBorderX, fBorderY;
        static_cast<RedBorderElement*>(pElement)->GetBorderRect(fLeft, fTop, fRight, fBottom,
                                                                fBorderX, fBorderY);
        ProjectRectBox(mContext, fLeft, fTop, fRight, fBottom, acRect, sizeof(acRect));
    }
    else if (pElement->IsText())
    {
        pcType = "text";
        RedTextElement* pText = static_cast<RedTextElement*>(pElement);
        const RedFont* pFont = pText->GetFont();
        if (pFont)
        {
            unsigned int uiBoxW, uiBoxH;
            pText->GetTextBox(uiBoxW, uiBoxH);
            snprintf(acText, sizeof(acText), "0x%08X %u %.4f %.4f %u %u", pFont->m_crcName,
                     (unsigned int)pFont->GetHeight(), pText->m_fScaleX, pText->m_fScaleY, uiBoxW,
                     uiBoxH);
            if (bVisible && ucAlpha)
            {
                pText->GetRect(fLeft, fTop, fRight, fBottom);
                ProjectRectBox(mContext, fLeft, fTop, fRight, fBottom, acRect, sizeof(acRect));
            }
        }
    }
    fprintf(pDump, "el %s %u/%s %s 0x%08X %p %d %d %u %s %.4f %.4f %s\n", pcScreen, uiGroup, pcPath,
            pcType, pElement->m_crcName, (void*)pElement, (int)pElement->IsEnabled(), (int)bVisible,
            (unsigned int)ucAlpha, acRect, fSX, fSY, acText);
}

struct DumpFileVisitor : RedLayoutVisitor
{
    FILE* mFile;

    virtual void Visit(RedInterfaceElement* pElement, const char* pcScreen, unsigned int uiGroup,
                       const char* pcPath, const PblMatrix& mContext, float fSX, float fSY,
                       bool, bool bVisible, unsigned char ucAlpha, const RedColor&)
    {
        DumpRectLine(mFile, pElement, mContext, pcScreen, uiGroup, pcPath, bVisible, ucAlpha, fSX,
                     fSY);
    }
};

static void LogRectTree(RedInterfaceElement* pElement, const PblMatrix& mParent, const char* pcScreen,
                        unsigned int uiGroup, int iPersp, char* pcPath, size_t uiLen, size_t uiCap,
                        RedLayoutVisitor* pDump, bool bVisible, int iParentAlpha,
                        const RedColor& kParent)
{
    PblMatrix mContext = pElement->GetMatrix() * mParent;
    SnapToPixels(mContext);
    mContext.m[3][3] = 1.0f;

    PblMatrix mScale = mContext;
    if (pElement->IsModel())
    {
        const Red3DModelElementLite* pModel = static_cast<Red3DModelElementLite*>(pElement);
        if (pModel->GetScreenShiftX() != 0.0f)
        {
            mScale.m[3][0] -= pModel->GetContextShiftX();
        }
    }

    float fOX, fOY, fAX, fAY, fBX, fBY;
    ProjectRectPoint(mScale, 0.0f, 0.0f, fOX, fOY);
    ProjectRectPoint(mScale, 1.0f, 0.0f, fAX, fAY);
    ProjectRectPoint(mScale, 0.0f, 1.0f, fBX, fBY);
    const float fSX = sqrtf((fAX - fOX) * (fAX - fOX) + (fAY - fOY) * (fAY - fOY));
    const float fSY = sqrtf((fBX - fOX) * (fBX - fOX) + (fBY - fOY) * (fBY - fOY));
    ProjectRectPoint(mContext, 0.0f, 0.0f, fOX, fOY);

    bVisible = bVisible && (pElement->IsEnabled() || (pDump && pDump->HeldVisible() && pElement->IsHeld()));
    const unsigned char ucAlpha = iParentAlpha < 0
                                      ? pElement->m_color.a
                                      : (unsigned char)((iParentAlpha * pElement->m_color.a) / 255);
    RedColor kColor = pElement->m_color;
    kColor.a = ucAlpha;
    kColor *= kParent;
    char acRect[96] = "-";
    if (pDump)
    {
        pDump->Visit(pElement, pcScreen, uiGroup, uiLen ? pcPath : "root", mContext, fSX, fSY,
                     pElement->IsEnabled(), bVisible, ucAlpha, kColor);
    }
    else if (pElement->IsBitmap())
    {
        float fLeft, fTop, fRight, fBottom;
        static_cast<RedBitmapElement*>(pElement)->GetRect(fLeft, fTop, fRight, fBottom);
        float fX0, fY0, fX1, fY1;
        ProjectRectPoint(mContext, fLeft, fTop, fX0, fY0);
        ProjectRectPoint(mContext, fRight, fBottom, fX1, fY1);
        snprintf(acRect, sizeof(acRect), "%.1f,%.1f,%.1f,%.1f", fX0, fY0, fX1, fY1);
    }

    if (!pDump)
    {
        LOG(LogRender, Verbose,
            "Interface rect screen=%s group=%u path=%s on=%d persp=%d ox=%.1f oy=%.1f sx=%.4f "
            "sy=%.4f rect=%s",
            pcScreen, uiGroup, uiLen ? pcPath : "root", (int)pElement->IsEnabled(), iPersp, fOX,
            fOY, fSX, fSY, acRect);
    }

    if (!pElement->IsGroup())
    {
        return;
    }
    RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
    kColor.a = 0xFF;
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
        LogRectTree(it, mContext, pcScreen, uiGroup, iPersp, pcPath, uiNext, uiCap, pDump, bVisible,
                    pGroup->GetPropagateAlpha() ? (int)ucAlpha : -1, kColor);
        pcPath[uiLen] = '\0';
    }
}

bool RedInterfaceElement::sRenderHooksDone;

static const RedInterfaceElement* spMirrorGroup[RedInterfaceScreen::kMirrorPasses];
static RedMirrorVisitor* spMirrorVisitor[RedInterfaceScreen::kMirrorPasses];

void RedInterfaceScreen::SetMirror(unsigned int uiPass, const RedInterfaceElement* pGroup,
                                   RedMirrorVisitor* pVisitor)
{
    if (uiPass < kMirrorPasses)
    {
        spMirrorGroup[uiPass] = pGroup;
        spMirrorVisitor[uiPass] = pVisitor;
    }
}

static bool RunRenderHooks(RedInterfaceElement* pElement)
{
    if (pElement->IsBitmap())
    {
        if (!pElement->IsMaskedBitmap() ||
            static_cast<RedMaskedBitmapElement*>(pElement)->UsesBitmapPath())
        {
            static_cast<RedBitmapElement*>(pElement)->RunRenderHook();
        }
        return true;
    }
    if (pElement->IsBorderElement())
    {
        static_cast<RedBorderElement*>(pElement)->RunRenderHook();
        return true;
    }
    return false;
}

static void MirrorTree(RedInterfaceElement* pElement, const PblMatrix& mParent,
                       const RedColor& kParent, int iParentAlpha, RedMirrorVisitor& rVisitor,
                       const char* pcScreen, unsigned int uiGroup)
{
    if (!pElement->IsEnabled())
    {
        return;
    }
    PblMatrix mContext = pElement->GetMatrix() * mParent;
    SnapToPixels(mContext);
    mContext.m[3][3] = 1.0f;
    const unsigned char ucAlpha = iParentAlpha < 0
                                      ? pElement->m_color.a
                                      : (unsigned char)((iParentAlpha * pElement->m_color.a) / 255);
    RedColor kColor = pElement->m_color;
    kColor.a = ucAlpha;
    kColor *= kParent;
    if (!pElement->IsGroup() && !RunRenderHooks(pElement) && pElement->IsText())
    {
        static_cast<RedTextElement*>(pElement)->RunRenderHook(kColor.a);
    }
    rVisitor.Visit(pElement, pcScreen, uiGroup, "", mContext, 0.0f, 0.0f, true, true, ucAlpha,
                   kColor);
    if (!pElement->IsGroup())
    {
        return;
    }
    RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
    kColor.a = 0xFF;
    const int iChildAlpha = pGroup->GetPropagateAlpha() ? (int)ucAlpha : -1;
    for (PblList<RedInterfaceElement>::Itor it = pGroup->m_children.Begin();
         it != pGroup->m_children.End(); ++it)
    {
        MirrorTree(it, mContext, kColor, iChildAlpha, rVisitor, pcScreen, uiGroup);
    }
}

float RedInterfaceScreen::FrustumHeight() const
{
    return (float)m_uiHeightInPixels * sfWidth * sfHeight / ((float)m_uiWidthInPixels * sfHeight);
}

void RedInterfaceScreen::DumpLayout(FILE* pFile)
{
    DumpFileVisitor kVisitor;
    kVisitor.mFile = pFile;
    VisitLayout(kVisitor);
}

void RedInterfaceScreen::VisitLayout(RedLayoutVisitor& rVisitor)
{
    const float fCotX = RedHotSpot::s_fCotHalfFOVx;
    const float fCotY = RedHotSpot::s_fCotHalfFOVy;
    const float fScaleX = gRedInterfaceScaleX;
    const float fScaleY = gRedInterfaceScaleY;
    const float fTranslateZ = gRedInterfaceTranslateZ;
    const bool bPerspectiveHack = Red3DModelElementLite::sPerspectiveHackEnabled;
    const float fPerspectiveLayoutScale = Red3DModelElementLite::sPerspectiveLayoutScale;
    const RedInterfaceScreen* apScreen[2] = { FLRenderer::m_pViewInterfaceScreen[0],
                                              &s_screenFull };
    for (unsigned int i = 0; i < 2; ++i)
    {
        if (apScreen[i])
        {
            RedHotSpot::s_fCotHalfFOVx = sfNear * 2.0f / sfWidth;
            RedHotSpot::s_fCotHalfFOVy = sfNear * 2.0f / apScreen[i]->FrustumHeight();
            apScreen[i]->RenderGroups(&rVisitor, i ? "full" : "view0");
        }
    }
    RedHotSpot::s_fCotHalfFOVx = fCotX;
    RedHotSpot::s_fCotHalfFOVy = fCotY;
    gRedInterfaceScaleX = fScaleX;
    gRedInterfaceScaleY = fScaleY;
    gRedInterfaceTranslateZ = fTranslateZ;
    Red3DModelElementLite::SetPerspectiveHack(bPerspectiveHack);
    Red3DModelElementLite::SetPerspectiveLayoutScale(fPerspectiveLayoutScale);
}

void RedInterfaceScreen::RenderGroups(RedLayoutVisitor* pDump, const char* pcDumpScreen) const
{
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

    const bool bRectLog = !pDump && BeginRectLog(this);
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
        sfSnapPixelsPerUnit = bPerspective ? (float)GetScreenWidth() / 640.0f : 1.0f;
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
        if (bRectLog || pDump)
        {
            char acPath[128] = "";
            LogRectTree(pGroup, bPerspective ? mPerspective : mScreen,
                        pDump ? pcDumpScreen : acRectScreen, uiRectGroup, (int)bPerspective, acPath,
                        0, sizeof(acPath), pDump, true, -1, RedColor::WHITE);
        }
        ++uiRectGroup;
        if (pDump)
        {
            continue;
        }
        RedMirrorVisitor* pMirror = 0;
        unsigned int uiPass = 0;
        for (; uiPass < kMirrorPasses; ++uiPass)
        {
            if (spMirrorVisitor[uiPass] && (spMirrorGroup[uiPass] == pGroup ||
                (uiPass == kCppHudPass && pGroup->m_bCppHud)))
            {
                pMirror = spMirrorVisitor[uiPass];
                break;
            }
        }
        const PblMatrix& mGroup = it->m_bUsePerspectiveHack ? mPerspective : mScreen;
        if (!pMirror || !pGroup->IsEnabled())
        {
            it->Render(mGroup, RedColor::WHITE);
            continue;
        }
        MirrorTree(pGroup, mGroup, RedColor::WHITE, -1, *pMirror,
                   this == &s_screenFull ? "full" : "view0", uiRectGroup - 1);
        pMirror->Visited(uiPass);
        RedInterfaceElement::sRenderHooksDone = true;
        it->Render(mGroup, RedColor::WHITE);
        RedInterfaceElement::sRenderHooksDone = false;
        pMirror->Rendered(uiPass);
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

    SnapToPixels(mContext);

    mContext.m[3][3] = 1.0f;

    if (!IsMirrored())
    {
        RenderUsingContext(mContext, m_color * color);
    }
    else if (!sRenderHooksDone)
    {
        RunRenderHooks(this);
    }

    if (m_pHotSpot && !IsModel())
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
    camera.SetFrustum(sfNear, sfFar, sfWidth, FrustumHeight());
    RedRenderer::SetCamera(&camera);

    const float fNearSceneStart = RedRenderer::pcGetNearSceneStart();
    const float fNearSceneEnd = RedRenderer::pcGetNearSceneEnd();
    RedRenderer::pcSetNearSceneStart(0.0f);
    RedRenderer::pcSetNearSceneEnd(0.0f);
    RedRenderer::BeginScene();
    RedHotSpot::UpdateCamera();
    if (this == &s_screenFull || this == FLRenderer::m_pViewInterfaceScreen[0])
    {
        const unsigned int uiSlot = this == &s_screenFull ? 1 : 0;
        samDrawnViewProj[uiSlot] = RedRenderer::m_mSceneViewProjection;
        sabDrawnViewProj[uiSlot] = true;
    }

    RenderGroups(0, 0);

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
