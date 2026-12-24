#pragma once

#include <stddef.h>
#include <stdio.h>

#include "RedGroupElement.h"

class RedInterfaceScreen;

// VTABLE: SWBF2 0x00772a0c
class RedScreenGroupElement : public RedGroupElement
{
public:

    // FUNCTION: SWBF2 0x006c0a40
    RedScreenGroupElement();

    // FUNCTION: SWBF2 0x006c0a00
    RedScreenGroupElement(const char* pcName);

    // SYNTHETIC: SWBF2 0x005656e0
    // RedScreenGroupElement::`vector deleting destructor'

    // SYNTHETIC: SWBF2 0x004297b0
    // RedScreenGroupElement::~RedScreenGroupElement

    // FUNCTION: SWBF2 0x00543ec0
    virtual bool IsScreenGroup() const { return true; }

    // FUNCTION: SWBF2 0x006c0b90
    void AddToRedScreen();

    void RemoveFromRedScreen();

    bool GetUseSafezone() const { return m_bUseSafeZone; }
    void SetUseSafezone(bool bUseSafeZone) { m_bUseSafeZone = bUseSafeZone; }

    void SetUsePerspectiveHack(bool bUse) { m_bUsePerspectiveHack = bUse; }

    void SetScreenRelativePos(float fX, float fY)
    {
        m_fScreenRelativeX = fX;
        m_fScreenRelativeY = fY;
    }

    float m_fScreenRelativeX;
    float m_fScreenRelativeY;
    bool m_bUseSafeZone : 1;
    bool m_bUsePerspectiveHack : 1;
    bool m_bHudReferenceLayout : 1;
    bool m_bReferenceLayout : 1;
    bool m_bCppHud : 1;
};

 
 
 
 

class RedDirectionalLight;
class Red3DModelElementLite;
struct RedLightingState;

struct RedLayoutVisitor
{
    virtual void Visit(RedInterfaceElement* pElement, const char* pcScreen, unsigned int uiGroup,
                       const char* pcPath, const PblMatrix& mContext, float fSX, float fSY,
                       bool bEnabled, bool bVisible, unsigned char ucAlpha,
                       const RedColor& kColor) = 0;
    virtual bool HeldVisible() const { return false; }
};

struct RedMirrorVisitor : RedLayoutVisitor
{
    virtual void Visited(unsigned int uiPass) = 0;
    virtual void Rendered(unsigned int uiPass) = 0;
};

class RedInterfaceScreen
{
public:

    // FUNCTION: SWBF2 0x006c0910
    RedInterfaceScreen();

    ~RedInterfaceScreen();

    // FUNCTION: SWBF2 0x006c0b20
    bool AddElement(RedScreenGroupElement* pElement);

    bool RemoveElement(RedScreenGroupElement* pElement);
    void RemoveAllElements();

    void GetSafeZone(float& fWidth, float& fHeight, float& fOffsetX, float& fOffsetY) const;
    void GetSafeArea(float& fLeft, float& fTop, float& fRight, float& fBottom);
    void GetScale(float& fScaleX, float& fScaleY, float& fUnitX, float& fUnitY) const;

    void Render() const;

    static void DumpLayout(FILE* pFile);
    static void VisitLayout(RedLayoutVisitor& rVisitor);
    void RenderGroups(RedLayoutVisitor* pDump, const char* pcDumpScreen) const;
    static void ProjectRectBox(const PblMatrix& mContext, float fLeft, float fTop, float fRight,
                               float fBottom, float& rfX0, float& rfY0, float& rfX1, float& rfY1);
    static void ProjectDrawnBox(const PblMatrix& mContext, float fLeft, float fTop, float fRight,
                                float fBottom, float* pfBox, float* pfShadow);
    static void ProjectPoint(const PblMatrix& mContext, float fLocalX, float fLocalY, float& rfX,
                             float& rfY, float& rfShadowX, float& rfShadowY);
    static bool ProjectWorldPoint(const PblMatrix& mViewProj, const PblVector3& vWorld, float fShift, float& rfX,
                                  float& rfY);
    static bool ProjectModelBox(Red3DModelElementLite& rModel, const PblMatrix& mContext,
                                float* pfBox);
    static bool ProjectModelBox(Red3DModelElementLite& rModel, const PblMatrix& mContext,
                                const PblMatrix& mViewProj, float* pfBox);
    static bool DrawnViewProjection(bool bFull, PblMatrix& rViewProj);

    enum
    {
        kCppHudPass = 2,
        kMirrorPasses = 3
    };

    static void SetMirror(unsigned int uiPass, const RedInterfaceElement* pGroup,
                          RedMirrorVisitor* pVisitor);
    float FrustumHeight() const;

    // FUNCTION: SWBF2 0x006c14c0
    void SetDimensions(unsigned int uiWidth, unsigned int uiHeight);

    // FUNCTION: SWBF2 0x006c14e0
    void SetSafeZone(float fPercent);

    // FUNCTION: SWBF2 0x006c1530
    void SetSafeZone(float fWidth, float fHeight, float fOffsetX, float fOffsetY);

    // FUNCTION: SWBF2 0x00429240
    static unsigned int GetScreenWidth() { return s_screenFull.m_uiWidthInPixels; }
    // FUNCTION: SWBF2 0x0044d270
    static unsigned int GetScreenHeight() { return s_screenFull.m_uiHeightInPixels; }

    static float GetScreenSafeZone() { return s_fScreenSafeZone; }
    static void SetScreenSafeZone(float fPercent);
    static float GetScreenSafeAreaWidth() { return s_screenFull.m_fSafeZoneWidth; }
    static float GetScreenSafeAreaHeight() { return s_screenFull.m_fSafeZoneHeight; }

    static float GetScreenBottomV() { return s_fScreenBottomV; }

    static void RequestRectLog();

    static float GetScreenAspect();
    static float GetAspectCorrection();
    static bool IsWiderThan43();
    static bool IsWiderThan169();
    static bool IsWiderThan169(unsigned int uiWidth, unsigned int uiHeight);

    static float GetHudWidth();
    static float GetHudHeight();
    static float GetHudAreaWidth();
    static float GetHudLeft();
    static float GetHudLeftRelative();
    static float GetHudAnchorShift();
    static float GetHudRowScale();
    static float GetHudAspectRatio();
    static float GetHudAspectCorrection();
    static float GetScreenToHudWidth();
    static float GetHudUserScale();
    static float GetHudElementScale();
    static float GetHudResolutionScale();
    static float GetHudReferenceScale() { return s_fHudReferenceScale; }
    static float FixHudReferenceScale();
    static unsigned int GetHudWidthPercent() { return s_uiHudWidth; }
    static void FixHudWidth();
    static float ScreenToHudLayout(float fPixels);
    static float GetHudModelDepthMultiplier();

    static void SetReferenceLayoutActive(bool bActive) { s_bReferenceLayoutActive = bActive; }
    static float GetLayoutScale();
    static float GetLayoutWidth();
    static float GetLayoutHeight();
    static float GetLayoutLeftRelative();
    static float GetLayoutAspectCorrection();
    static float GetScreenToLayoutWidth();
    static float ScreenToLayout(float fPixels);
    static float ScreenToLayoutRelativeX(float fX);

    unsigned int m_uiWidthInPixels;
    unsigned int m_uiHeightInPixels;
    float m_fSafeZoneOffsetX;
    float m_fSafeZoneOffsetY;
    float m_fSafeZoneWidth;
    float m_fSafeZoneHeight;
    PblList<RedScreenGroupElement> m_children;

    static RedInterfaceScreen s_screenFull;

    static RedLightingState s_lightingState;
    static RedDirectionalLight s_directionalLight[2];

    static void GetDirectionalLight(int iIndex, PblVector3& vDirection, class RedColorValue& color);

    static const float LEFT;
    static const float TOP;

    static const float CENTER;

    static const float RIGHT;
    static const float BOTTOM;

    static float s_fScreenBottomV;
    static float s_fScreenSafeZone;
    static float s_fHudReferenceScale;
    static unsigned int s_uiHudWidth;
    static bool s_bReferenceLayoutActive;

    static float sSQRT3;
    static const float sfNear;
    static const float sfFar;
    static float sfWidth;
    static float sfHeight;
};

extern float gRedInterfaceTranslateX;
extern float gRedInterfaceTranslateY;
extern float gRedInterfaceTranslateZ;
extern float gRedInterfaceScaleX;
extern float gRedInterfaceScaleY;

 
 
