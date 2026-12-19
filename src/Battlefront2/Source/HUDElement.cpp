#include <float.h>
#include "PebbleFL/Common/PblVector.h"
#include <math.h>
#include "PebbleFL/pc/pcD3dxMath.h"

#include "HUDElement.h"
#include "HUDElementGroup.h"
#include "CameraManager.h"
#include "HUDManager.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Interface/RedGroupElement.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedBitmapElement.h"
#include "RedEngineFL/Interface/RedBorderElement.h"
#include "RedEngineFL/Interface/Red3DModelElementLite.h"
#include "HUDElementTarget.h"
#include "RedEngineFL/Interface/RedTextElement.h"

// FUNCTION: SWBF2 0x00549110
PblMatrix HUD::Element::CalculateGroupMatrix(HUD::ElementGroupBase* const pGroup) const
{
    const HUD::Element* pElement = pGroup;
    PblMatrix result;
    HUD::ElementGroupBase* const pParent = pElement->mGroup;
    const PblMatrix local = pElement->mElement->GetMatrix();
    if (pParent)
    {
        result = CalculateGroupMatrix(pParent);
        result = local * result;
    }
    else
    {
        result = local;
    }
    return result;
}

// GLOBAL: SWBF2 0x007e6910

char* HUD::gRelativeModeStrings[4] =
{
    "Pixels", "Screen", "Viewport", "Frame"
};

// GLOBAL: SWBF2 0x007e6908

char* HUD::Element::Factory::sBlendModeStrings[2] =
{
    "Alpha", "Additive"
};

// GLOBAL: SWBF2 0x01e56c34

float HUD::Element::sViewportWidth;

// GLOBAL: SWBF2 0x01e56c30

float HUD::Element::sViewportHeight;

// SYNTHETIC: SWBF2 0x00403fb0
// `dynamic initializer for 'HUD::Element::sList''
// SYNTHETIC: SWBF2 0x00768b20
// `dynamic atexit destructor for 'HUD::Element::sList''

// GLOBAL: SWBF2 0x007eba18
// HUD::Element::sList
PblListDouble HUD::Element::sList;

// GLOBAL: SWBF2 0x007e6904
float HUD::Element::sRuntimeScale = 1.0f;

static const unsigned int kPosition = 0x934f4e0a /* "Position" */;
static const unsigned int kPositionRelative = 0xf9f41ffa /* "PositionRelative" */;
static const unsigned int kRotation = 0x21ac415f /* "Rotation" */;
static const unsigned int kScale = 0x82971c71 /* "Scale" */;
static const unsigned int kScaleUniform = 0x745450bf /* "ScaleUniform" */;
static const unsigned int kZOrder = 0xec9f263f /* "ZOrder" */;
static const unsigned int kAlpha = 0x5d8b6dab /* "Alpha" */;
static const unsigned int kColor = 0x3d7e6258 /* "Color" */;
static const unsigned int kColorChange = 0x3c656d30 /* "ColorChange" */;
static const unsigned int kColorChangeRate = 0xb4660872 /* "ColorChangeRate" */;
static const unsigned int kColorPulseRate = 0xe459101b /* "ColorPulseRate" */;
static const unsigned int kUseChangeColor = 0x849604eb /* "UseChangeColor" */;
static const unsigned int kFadeInTime = 0x5083ecd9 /* "FadeInTime" */;
static const unsigned int kFadeHoldTime = 0x8e3e2923 /* "FadeHoldTime" */;
static const unsigned int kFadeSustainTime = 0xff48a8f9 /* "FadeSustainTime" */;
static const unsigned int kFadeOutTime = 0x798dc484 /* "FadeOutTime" */;
static const unsigned int kBlendMode = 0xfa784eab /* "BlendMode" */;
static const unsigned int kViewport = 0xe4abbac3 /* "Viewport" */;
static const unsigned int kEventEnable = 0xd23096a8 /* "EventEnable" */;
static const unsigned int kEventDisable = 0x7b5f76b1 /* "EventDisable" */;
static const unsigned int kEventChanged = 0x0d1d42cd /* "EventChanged" */;
static const unsigned int kEventColor = 0x49f429ae /* "EventColor" */;
static const unsigned int kEventPulseRate = 0xccd945ca /* "EventPulseRate" */;
static const unsigned int kScalable = 0x0dd385e2 /* "Scalable" */;
static const unsigned int kScaleAll = 0x6db146a8 /* "ScaleAll" */;

static const unsigned int kEventFadeOut = 0xb8e23cbb /* "EventFadeOut" */;
static const unsigned int kEditOnly = 0xca0b9ccb /* "EditOnly" */;
static const unsigned int kAnimEnable = 0xbdbfd84f /* "AnimEnable" */;
static const unsigned int kAnimDisable = 0x6242102c /* "AnimDisable" */;
static const unsigned int kAnimChange = 0x3455b0a8 /* "AnimChange" */;



// FUNCTION: SWBF2 0x00547010
float HUD::ConvertRelativeToPixels(RelativeMode eMode, float fValue, float fFrameSize,
                                   float fViewSize, float fScreenSize)
{
    switch (eMode)
    {
    case relativeMode_Pixels:
        return fValue;
    case relativeMode_Viewport:
        return fValue * fViewSize;
    case relativeMode_Screen:
        return fValue * fScreenSize;
    case relativeMode_Frame:
        return fValue * fFrameSize;
    }
    return fValue;
}

// FUNCTION: SWBF2 0x00547050
float HUD::ConvertPixelsToRelative(RelativeMode eMode, float fValue, float fFrameSize,
                                   float fViewSize, float fScreenSize)
{
    switch (eMode)
    {
    case relativeMode_Viewport:
        return fViewSize != 0.0f ? fValue / fViewSize : 0.0f;
    case relativeMode_Screen:
        return fScreenSize != 0.0f ? fValue / fScreenSize : 0.0f;
    case relativeMode_Frame:
        return fFrameSize != 0.0f ? fValue / fFrameSize : 0.0f;
    case relativeMode_Pixels:
        return fValue;
    }
    return fValue;
}

// FUNCTION: SWBF2 0x005470c0
float HUD::ConvertXForWideScreen(float fX, float fWidth, float fHeight)
{
    float fInvAspect = 1.0f / RedInterfaceScreen::GetHudAspectRatio();
    float fCenter = fWidth * 0.5f;
    float fScale = RedInterfaceScreen::GetHudHeight() * fInvAspect
                 / RedInterfaceScreen::GetHudWidth();
    return fScale * (fX - fCenter) + fCenter;
}

// FUNCTION: SWBF2 0x00547150
float HUD::ConvertWideScreenX(float fX, float fWidth, float fHeight)
{
    float fInvAspect = 1.0f / RedInterfaceScreen::GetHudAspectRatio();
    float fCenter = Element::sViewportWidth * 0.5f;
    float fScale = RedInterfaceScreen::GetHudHeight() * fInvAspect
                 / RedInterfaceScreen::GetHudWidth();
    return (fX - fCenter) / fScale + fCenter;
}

// FUNCTION: SWBF2 0x005471e0
HUD::Matrix::Matrix()
    : mMatrix(0),
      mRelativeMode(relativeMode_Pixels)
{
    mScale.SetAll(1.0f);
    mRotation.SetAll(0.0f);
}

// FUNCTION: SWBF2 0x00547220
void HUD::Matrix::ApplyRelativeMode(float fFrameWidth, float fFrameHeight, float fViewWidth,
                                    float fViewHeight, bool bWideScreen)
{
    PblVector3 vPos;
    vPos = mMatrix->GetTranslation();
    vPos.x = ConvertRelativeToPixels(mRelativeMode, vPos.x, fFrameWidth, fViewWidth,
                                     RedInterfaceScreen::GetHudWidth());
    vPos.y = ConvertRelativeToPixels(mRelativeMode, vPos.y, fFrameHeight, fViewHeight,
                                     RedInterfaceScreen::GetHudHeight());
    if (bWideScreen && CameraManager::sInstance->m_iNumCam == 1)
    {
        vPos.x = ConvertXForWideScreen(vPos.x, fViewWidth, fViewHeight);
    }
    float* pRow = mMatrix->m[3];
    *(PblVector3*)pRow = vPos;
    pRow[3] = 1.0f;
}

// FUNCTION: SWBF2 0x005472e0
bool HUD::Matrix::ReadPosition(PblConfig::Data& data, unsigned int uHashID)
{
    if (uHashID == 0)
    {
        uHashID = data.GetId();
    }
    if (uHashID != kPosition)
    {
        return false;
    }

    int iMode;
    if (data.GetNumArgs() == 4)
    {
        if (data.IsStringArg(3))
        {
            iMode = (int)TranslateString((const char* const*)gRelativeModeStrings, 4,
                                    data.GetStringArg(3));
        }
        else
        {
            iMode = data.GetBoolArg(3) ? relativeMode_Viewport : relativeMode_Pixels;
        }
        iMode = iMode < 0 ? 0 : iMode;
    }
    else
    {
        iMode = relativeMode_Pixels;
    }
    const PblVector3 vPosition(data.GetFloatArg(0), data.GetFloatArg(1), data.GetFloatArg(2));
    mRelativeMode = (RelativeMode)iMode;

    PblMatrix& matrix = *mMatrix;
    matrix.SetTranslation(vPosition);
    return true;
}

// FUNCTION: SWBF2 0x005473b0
void HUD::Matrix::WritePosition(HUD::File& file, unsigned int uTabs, float fFrameWidth,
                                float fFrameHeight, float fViewWidth, float fViewHeight,
                                const char* const pName, bool bWideScreen)
{
    PblVector3 vPos;
    vPos = mMatrix->GetTranslation();
    if (vPos.x == 0.0f && vPos.y == 0.0f && vPos.z == 0.0f)
    {
        return;
    }

    if (bWideScreen)
    {
        vPos.x = ConvertWideScreenX(vPos.x, fViewWidth, fViewHeight);
    }
    file.WriteTabs(uTabs);
    file.WriteStringf("%s(%f, %f, %f, \"%s\")\n", pName ? pName : "Position",
                      ConvertPixelsToRelative(mRelativeMode, vPos.x, fFrameWidth, fViewWidth,
                                              RedInterfaceScreen::GetHudWidth()),
                      ConvertPixelsToRelative(mRelativeMode, vPos.y, fFrameHeight, fViewHeight,
                                              RedInterfaceScreen::GetHudHeight()),
                      vPos.z, gRelativeModeStrings[mRelativeMode]);
}

// FUNCTION: SWBF2 0x005474d0
bool HUD::Matrix::ReadRotation(PblConfig::Data& data, unsigned int)
{
    if (data.GetId() != kRotation)
    {
        return false;
    }
    SetRotation(data.GetFloatArg(0), data.GetFloatArg(1), data.GetFloatArg(2));
    return true;
}

// FUNCTION: SWBF2 0x00547500
void HUD::Matrix::WriteRotation(HUD::File& file, unsigned int uTabs, const char* const pName)
{
    file.WriteProperty("Rotation", uTabs, mRotation.x, mRotation.y, mRotation.z,
                       0.0f, 0.0f, 0.0f);
}

// FUNCTION: SWBF2 0x00547550
bool HUD::Matrix::ReadScale(PblConfig::Data& data, unsigned int)
{
    if (data.GetId() != kScale)
    {
        return false;
    }
    SetScale(data.GetFloatArg(0), data.GetFloatArg(1), data.GetFloatArg(2));
    return true;
}

// FUNCTION: SWBF2 0x00547580
void HUD::Matrix::WriteScale(HUD::File& file, unsigned int uTabs, const char* const pName)
{
    file.WriteProperty("Scale", uTabs, mScale.x, mScale.y, mScale.z, 1.0f, 1.0f, 1.0f);
}

// FUNCTION: SWBF2 0x005475d0
void HUD::Matrix::SetMatrix(PblMatrix* const pMatrix)
{
    mMatrix = pMatrix;
}

// FUNCTION: SWBF2 0x005475e0
const PblMatrix* HUD::Matrix::GetMatrix() const
{
    return mMatrix;
}

// FUNCTION: SWBF2 0x005475f0
void HUD::Matrix::SetRotation(float fX, float fY, float fZ)
{
    while (fX >= 360.0f)
    {
        fX -= 360.0f;
    }
    while (fX < 0.0f)
    {
        fX += 360.0f;
    }
    while (fY >= 360.0f)
    {
        fY -= 360.0f;
    }
    while (fY < 0.0f)
    {
        fY += 360.0f;
    }
    while (fZ >= 360.0f)
    {
        fZ -= 360.0f;
    }
    while (fZ < 0.0f)
    {
        fZ += 360.0f;
    }

    PblMatrix matrix = gMatrixIdentity;
    matrix.RotateX(fX * 0.017453292f);
    matrix.RotateY(fY * 0.017453292f);
    matrix.RotateZ(fZ * 0.017453292f);

    const PblVector3 vPosition = mMatrix->GetTranslation();
    *mMatrix = matrix;
    mMatrix->SetTranslation(vPosition);

    mRotation.x = fX;
    mRotation.y = fY;
    mRotation.z = fZ;
}

// FUNCTION: SWBF2 0x005477e0
void HUD::Matrix::ApplyRotation()
{
    SetRotation(mRotation.x, mRotation.y, mRotation.z);
}

// FUNCTION: SWBF2 0x00547800
void HUD::Matrix::SetScale(float fX, float fY, float fZ)
{
    mScale.x = fX;
    mScale.y = fY;
    mScale.z = fZ;
}

// FUNCTION: SWBF2 0x00547810
const PblVector3& HUD::Matrix::GetScale() const
{
    return mScale;
}

// FUNCTION: SWBF2 0x00547820
void HUD::Matrix::ApplyScale()
{
    const PblVector3 vPosition = mMatrix->GetTranslation();

    mMatrix->SetXAxis(Normalize(mMatrix->GetXAxis()));
    mMatrix->SetYAxis(Normalize(mMatrix->GetYAxis()));
    mMatrix->SetZAxis(Normalize(mMatrix->GetZAxis()));

    mMatrix->Scale(mScale.x, mScale.y, mScale.z);
    mMatrix->SetTranslation(vPosition);
}

// FUNCTION: SWBF2 0x00547930
HUD::Matrix& HUD::Matrix::operator=(const Matrix& other)
{
    mScale = other.mScale;
    mRelativeMode = other.mRelativeMode;
    mRotation = other.mRotation;
    return *this;
}

// FUNCTION: SWBF2 0x00547960
const PblVector3& HUD::Matrix::GetRotation() const
{
    return mRotation;
}

// FUNCTION: SWBF2 0x00547970
void HUD::Matrix::SetRelativeMode(RelativeMode eMode)
{
    mRelativeMode = eMode;
}

// FUNCTION: SWBF2 0x00547980
HUD::RelativeMode HUD::Matrix::GetRelativeMode() const
{
    return mRelativeMode;
}

// FUNCTION: SWBF2 0x00547990
HUD::Element::Factory::Factory(unsigned int uHashID)
    : HUD::Item::Factory(uHashID)
{
    mType = type_Element;
    mName = "Element";

    mPosition.Init("Position", mProperties, Property::type_Vector3);
    mRelative.Init("PositionRelative", mProperties, HUD::gRelativeModeStrings, 0, 3);
    mRotation.Init("Rotation", mProperties, Property::type_Vector3);
    mScale.Init("Scale", mProperties, Property::type_Vector3);
    mScaleUniform.Init("ScaleUniform", mProperties, 0.0f, FLT_MAX, 0.01f);
    mScale.InitVectorRange(Property::axis_X, 0.0f, FLT_MAX, 0.1f);
    mScale.InitVectorRange(Property::axis_Y, 0.0f, FLT_MAX, 0.1f);
    mScale.InitVectorRange(Property::axis_Z, 0.0f, FLT_MAX, 0.1f);
    mZOrder.Init("ZOrder", mProperties, 0, 255);
    mAlpha.Init("Alpha", mProperties, 0.0f, 1.0f, 0.01f);
    mColor.Init("Color", mProperties, Property::type_Color);
    mColorChange.Init("ColorChange", mProperties, Property::type_Color);
    mColorChangeRate.Init("ColorChangeRate", mProperties, 0.0f, FLT_MAX, 0.001f);
    mColorPulseRate.Init("ColorPulseRate", mProperties, 0.0f, FLT_MAX, 0.001f);
    mUseChangeColor.Init("UseChangeColor", mProperties, Property::type_Bool);
    mFadeInTime.Init("FadeInTime", mProperties, 0.0f, FLT_MAX, 0.01f);
    mFadeHoldTime.Init("FadeHoldTime", mProperties, 0.0f, FLT_MAX, 0.01f);
    mFadeSustainTime.Init("FadeSustainTime", mProperties, 0.0f, FLT_MAX, 0.01f);
    mFadeOutTime.Init("FadeOutTime", mProperties, 0.0f, FLT_MAX, 0.01f);
    mBlendMode.Init("BlendMode", mProperties, sBlendModeStrings, 0, 1);
    mViewport.Init("Viewport", mProperties, 0, 4);
    mEventEnable.Init("EventEnable", mProperties, Property::type_Event);
    mEventDisable.Init("EventDisable", mProperties, Property::type_Event);
    mEventChanged.Init("EventChanged", mProperties, Property::type_Event);
    mEventColor.Init("EventColor", mProperties, Property::type_Event);
    mEventPulseRate.Init("EventPulseRate", mProperties, Property::type_Event);
    mScalable.Init("Scalable", mProperties, Property::type_Bool);
    mScaleAll.Init("ScaleAll", mProperties, 0.001f, FLT_MAX, 0.01f);
}

// FUNCTION: SWBF2 0x00547e60
HUD::Element::Element(RedInterfaceElement& element, const char* const pName,
                      Factory::ItemCallback pCallback, void* const pUserData)
    : HUD::Item(pName, 0, 0),
      mEventFadeOut(0),
      mEnableState(enableState_Disabled),
      mAlpha(1.0f),
      mElement(&element),
      mColorDefault(RedColor::WHITE),
      mColorChanged(RedColor::WHITE)
{
    mColorIntRate = 0.3f;
    mPulseColorRate = FLT_MAX;
    mPulseTime = FLT_MAX;
    mViewport = 0;
    mGroup = 0;
    mRuntimeScale = 1.0f;
    mUseChangeColor = false;
    mFaderChanged = false;
    mAnimChanged = false;
    mHUDEditOnly = false;
    mDynamicAlloc = true;
    mScalable = false;
    mHudLayoutApplied = false;
    mHudLayoutDesign.SetAll(0.0f);
    mHudLayoutAnchor.SetAll(0.0f);
    mHudLayoutScale = 1.0f;
    mHudLayoutRowScale = 1.0f;
    mHudLayoutFits = 0;
    mHudLayoutShift = 0.0f;
    mHudLayoutRestored = false;

    mEventEnable.Init(EventEnable, this);
    mEventDisable.Init(EventDisable, this);
    mEventChanged.Init(EventChanged, this);
    mEventColor.Init(EventColor, this);
    mEventPulseRate.Init(EventPulseRate, this);

    sList.AddLast(&mNode);

    if (pCallback)
    {
        pCallback(this, pUserData);
    }
}

// FUNCTION: SWBF2 0x005480b0
HUD::Element::~Element()
{
    while (mHudLayoutFits)
    {
        LayoutFit* pFit = mHudLayoutFits;
        mHudLayoutFits = pFit->mNext;
        delete pFit;
    }
    if (mElement)
    {
        if (mGroup)
        {
            mGroup->RemoveElement(this);
        }
        else
        {
            RedGroupElement* pGroup = mElement->GetGroup();
            if (pGroup)
            {
                pGroup->RemoveElement(mElement);
            }
        }
    }
}

// FUNCTION: SWBF2 0x005481c0
void HUD::Element::SetViewport(unsigned char uViewport)
{
    if (mGroup)
    {
        mViewport = mGroup->GetViewport();
    }
    else
    {
        mViewport = uViewport;
    }
}

// FUNCTION: SWBF2 0x005481f0
unsigned char HUD::Element::GetViewport() const
{
    return mGroup ? mGroup->GetViewport() : mViewport;
}

// FUNCTION: SWBF2 0x00548210
void HUD::Element::Update(const float fTime)
{
    Envelope::Phase ePrevious = mFader.GetPhase();
    Envelope::Phase ePhase;
    if (mFaderChanged)
    {
        ePhase = ePrevious;
    }
    else
    {
        ePhase = mFader.Update(fTime);
    }
    mAnimChanged = mFaderChanged = mFaderChanged | (ePrevious != ePhase);

    if (mFaderChanged && mAnimChanged)
    {
        EnableState eState = enableState_Invalid;
        switch (ePhase)
        {
        case Envelope::phase_Inactive:
            eState = enableState_Disabled;
            break;
        case Envelope::phase_Attack:
            eState = enableState_Enabling;
            break;
        case Envelope::phase_Hold:
            eState = enableState_Enabled;
            break;
        case Envelope::phase_Sustain:
        case Envelope::phase_Release:
            eState = enableState_Disabling;
            break;
        }
        if (mEventFadeOut && (eState == enableState_Disabling || eState == enableState_Disabled))
        {
            HUD::Event event(mEventFadeOut, true);
            event.Send();
        }
        UpdateEnableState(eState);
    }

    if (mElement->IsEnabled())
    {
        const RedColor current = mElement->m_color;
        float fBlend = 1.0f;
        if (mColorIntRate != 0.0f)
        {
            fBlend = 1.0f / mColorIntRate * fTime;
            if (fBlend < 0.0f)
            {
                fBlend = 0.0f;
            }
            else if (fBlend > 1.0f)
            {
                fBlend = 1.0f;
            }
        }
        RedColor color;
        color.b = (unsigned char)(int)(mColorDefault.b * fBlend + current.b * (1.0f - fBlend) + 0.5f);
        color.g = (unsigned char)(int)(mColorDefault.g * fBlend + current.g * (1.0f - fBlend) + 0.5f);
        color.r = (unsigned char)(int)(mColorDefault.r * fBlend + current.r * (1.0f - fBlend) + 0.5f);
        color.a = (unsigned char)(int)(mColorDefault.a * fBlend + current.a * (1.0f - fBlend) + 0.5f);
        mElement->m_color = color;

        mPulseTime -= fTime;
        if (mPulseTime <= 0.0f)
        {
            mElement->SetColor(mColorChanged);
            mPulseTime = mPulseColorRate;
        }

        mElement->m_color.a = (unsigned char)(int)(mFader.CalculateValue() * 255.0f * mAlpha);
    }
}

// FUNCTION: SWBF2 0x005484a0
void HUD::Element::Enable(bool bEnable)
{
    UpdateEnableState(bEnable ? enableState_Enabling : enableState_Disabling);
    Update(0.001f);
}

// FUNCTION: SWBF2 0x005484d0
HUD::Element& HUD::Element::operator=(const Element& other)
{
    mAlpha = other.mAlpha;
    mColorDefault = other.mColorDefault;
    mColorChanged = other.mColorChanged;
    mColorIntRate = other.mColorIntRate;
    mPulseColorRate = other.mPulseColorRate;
    SetViewport(other.GetViewport());
    mUseChangeColor = other.mUseChangeColor;
    mFader = other.mFader;
    mElement->SetZOrder((unsigned char)other.mElement->m_zorder);
    mElement->SetBlendMode(other.mElement->GetBlendMode());
    mElement->SetColor(other.mElement->m_color);
    mElement->SetMatrix(other.mElement->m_mLocal);
    const bool bWasAnchored = mHudLayoutApplied && !mHudLayoutRestored;
    mHudLayoutDesign = other.mHudLayoutDesign;
    mHudLayoutAnchor = other.mHudLayoutAnchor;
    mHudLayoutScale = other.mHudLayoutScale;
    mHudLayoutRowScale = other.mHudLayoutRowScale;
    mHudLayoutApplied = other.mHudLayoutApplied;
    mHudLayoutRestored = other.mHudLayoutRestored;
    mHudLayoutShift = other.mHudLayoutShift;
    if (mHudLayoutApplied && !mHudLayoutRestored)
    {
        SetHudModelShift(mHudLayoutShift);
    }
    else if (bWasAnchored)
    {
        SetHudModelShift(0.0f);
    }
    mHUDEditOnly = other.mHUDEditOnly;
    return *this;
}

// FUNCTION: SWBF2 0x005485e0
void HUD::Element::SetRuntimeScale(float fScale)
{
    if (!mScalable)
    {
        return;
    }

    PblMatrix matrix = mElement->m_mLocal;
    const float fScaleX = Length(matrix.GetXAxis()) / mRuntimeScale * fScale;
    const float fScaleY = Length(matrix.GetYAxis()) / mRuntimeScale * fScale;
    const float fScaleZ = Length(matrix.GetZAxis()) / mRuntimeScale * fScale;
    mRuntimeScale = fScale;

    matrix.SetXAxis(Normalize(matrix.GetXAxis()) * fScaleX);
    matrix.SetYAxis(Normalize(matrix.GetYAxis()) * fScaleY);
    matrix.SetZAxis(Normalize(matrix.GetZAxis()) * fScaleZ);
    mElement->SetMatrix(matrix);
}

// FUNCTION: SWBF2 0x00548800
bool HUD::Element::SetProperty(const unsigned int uHashID, const void* pValue)
{
    const float* pfValue = (const float*)pValue;

    switch (uHashID)
    {
    case kScalable:
        mScalable = *(const bool*)pValue;
        return true;
    case kEventChanged:
        Item::SetEvent(*(const char* const*)pValue, mEventChanged);
        return true;
    case kRotation:
    {
        PblMatrix matrix(mElement->m_mLocal);
        mMatrix.SetMatrix(&matrix);
        mMatrix.SetRotation(pfValue[0], pfValue[1], pfValue[2]);
        mMatrix.ApplyScale();
        mElement->SetMatrix(matrix);
        mMatrix.SetMatrix(0);
        return true;
    }
    case kColorChange:
        mColorChanged = *(const RedColor*)pValue;
        return true;
    case kColor:
    {
        const RedColor* pColor = (const RedColor*)pValue;
        mElement->SetColor(RedColor(*pColor, 0xff));
        mColorDefault = RedColor(mElement->m_color);
        return true;
    }
    case kEventColor:
        Item::SetEvent(*(const char* const*)pValue, mEventColor);
        return true;
    case kAlpha:
        mAlpha = *pfValue;
        return true;
    case kFadeInTime:
        mFader.SetPhaseTime(Envelope::phase_Attack, *pfValue);
        return true;
    case kScaleAll:
        SetRuntimeScaleAll(*pfValue);
        return true;
    case kScaleUniform:
    {
        PblMatrix matrix(mElement->m_mLocal);
        mMatrix.SetMatrix(&matrix);
        mMatrix.ApplyRotation();
        mMatrix.SetScale(*pfValue, *pfValue, *pfValue);
        mMatrix.ApplyScale();
        mElement->SetMatrix(matrix);
        mMatrix.SetMatrix(0);
        return true;
    }
    case kFadeOutTime:
        mFader.SetPhaseTime(Envelope::phase_Release, *pfValue);
        return true;
    case kUseChangeColor:
        mUseChangeColor = *(const bool*)pValue;
        return true;
    case kScale:
    {
        PblMatrix matrix(mElement->m_mLocal);
        mMatrix.SetMatrix(&matrix);
        mMatrix.ApplyRotation();
        mMatrix.SetScale(pfValue[0], pfValue[1], pfValue[2]);
        mMatrix.ApplyScale();
        mElement->SetMatrix(matrix);
        mMatrix.SetMatrix(0);
        return true;
    }
    case kEventDisable:
        Item::SetEvent(*(const char* const*)pValue, mEventDisable);
        return true;
    case kFadeHoldTime:
        mFader.SetPhaseTime(Envelope::phase_Hold, *pfValue);
        return true;
    case kPosition:
        mElement->SetPosition(*(const PblVector3*)pValue);
        return true;
    case kColorChangeRate:
        mColorIntRate = *pfValue;
        return true;
    case kEventPulseRate:
        Item::SetEvent(*(const char* const*)pValue, mEventPulseRate);
        return true;
    case kEventEnable:
        Item::SetEvent(*(const char* const*)pValue, mEventEnable);
        return true;
    case kZOrder:
        mElement->SetZOrder(*(const unsigned char*)pValue);
        return true;
    case kColorPulseRate:
    {
        const float fRate = *pfValue;
        mPulseColorRate = fRate;
        mPulseTime = fRate;
        return true;
    }
    case kPositionRelative:
        mMatrix.SetRelativeMode(*(const RelativeMode*)pValue);
        return true;
    case kViewport:
        return true;
    case kBlendMode:
        mElement->SetBlendMode(*(const RedInterfaceElement::BlendModeT*)pValue);
        return true;
    case kFadeSustainTime:
        mFader.SetPhaseTime(Envelope::phase_Sustain, *pfValue);
        return true;
    default:
        return false;
    }
}

// FUNCTION: SWBF2 0x00548c50
bool HUD::Element::GetProperty(const unsigned int uHashID, void* pValue)
{
    switch (uHashID)
    {
    case kScalable:
        *(bool*)pValue = mScalable;
        return true;
    case kEventChanged:
        *(const char**)pValue = mEventChanged.GetRegisteredClassName(false);
        return true;
    case kRotation:
        *(PblVector3*)pValue = mMatrix.GetRotation();
        return true;
    case kColorChange:
        *(RedColor*)pValue = mColorChanged;
        return true;
    case kColor:
        *(RedColor*)pValue = mColorDefault;
        return true;
    case kEventColor:
        *(const char**)pValue = mEventColor.GetRegisteredClassName(false);
        return true;
    case kAlpha:
        *(float*)pValue = mAlpha;
        return true;
    case kFadeInTime:
        *(float*)pValue = mFader.GetPhaseTime(Envelope::phase_Attack);
        return true;
    case kScaleAll:
        *(float*)pValue = GetRuntimeScaleAll();
        return true;
    case kScaleUniform:
    {
        PblVector3 vScale = mMatrix.GetScale();
        float fMax = vScale.x > vScale.y ? vScale.x : vScale.y;
        *(float*)pValue = fMax > vScale.z ? fMax : vScale.z;
        return true;
    }
    case kFadeOutTime:
        *(float*)pValue = mFader.GetPhaseTime(Envelope::phase_Release);
        return true;
    case kEventDisable:
        *(const char**)pValue = mEventDisable.GetRegisteredClassName(false);
        return true;
    case kScale:
        *(PblVector3*)pValue = mMatrix.GetScale();
        return true;
    case kUseChangeColor:
        *(bool*)pValue = mUseChangeColor;
        return true;
    case kFadeHoldTime:
        *(float*)pValue = mFader.GetPhaseTime(Envelope::phase_Hold);
        return true;
    case kPosition:
        *(PblVector3*)pValue = GetHudLayoutPosition();
        return true;
    case kColorChangeRate:
        *(float*)pValue = mColorIntRate;
        return true;
    case kEventPulseRate:
        *(const char**)pValue = mEventPulseRate.GetRegisteredClassName(false);
        return true;
    case kEventEnable:
        *(const char**)pValue = mEventEnable.GetRegisteredClassName(false);
        return true;
    case kPositionRelative:
        *(RelativeMode*)pValue = mMatrix.GetRelativeMode();
        return true;
    case kColorPulseRate:
        *(float*)pValue = mPulseColorRate;
        return true;
    case kViewport:
        *(unsigned int*)pValue = mViewport;
        return true;
    case kZOrder:
        *(unsigned int*)pValue = mElement->m_zorder;
        return true;
    case kBlendMode:
        *(RedInterfaceElement::BlendModeT*)pValue = mElement->GetBlendMode();
        return true;
    case kFadeSustainTime:
        *(float*)pValue = mFader.GetPhaseTime(Envelope::phase_Sustain);
        return true;
    default:
        return false;
    }
}

// FUNCTION: SWBF2 0x00548f90
const char* HUD::Element::PropertyTranslateEnum(const unsigned int uHashID, const unsigned int uValue)
{
    switch (uHashID)
    {
    case kPositionRelative:
        return gRelativeModeStrings[uValue];
    case kBlendMode:
        return Factory::sBlendModeStrings[uValue];
    }
    return 0;
}

// FUNCTION: SWBF2 0x00549070
float HUD::Element::GetContainerFrameWidth() const
{
    if (mGroup)
    {
        return mGroup->GetWidthPixelsFloat();
    }
    return GetContainerViewWidth();
}

// FUNCTION: SWBF2 0x00549090
float HUD::Element::GetContainerFrameHeight() const
{
    if (mGroup)
    {
        return mGroup->GetHeightPixelsFloat();
    }
    return GetContainerViewHeight();
}

// FUNCTION: SWBF2 0x005490b0
float HUD::Element::GetContainerViewWidth() const
{
    if (GetViewport())
    {
        return sViewportWidth;
    }
    return RedInterfaceScreen::GetHudWidth();
}

// FUNCTION: SWBF2 0x005490e0
float HUD::Element::GetContainerViewHeight() const
{
    if (GetViewport())
    {
        return sViewportHeight;
    }
    return RedInterfaceScreen::GetHudHeight();
}

// FUNCTION: SWBF2 0x00549250
bool HUD::Element::ReadData(PblConfig&, PblConfig::Data& data)
{
    switch (data.GetId())
    {
    case kScalable:
        mScalable = data.GetBoolArg(0);
        return true;
    case kEventChanged:
        return Item::ReadEvent(data, mEventChanged);
    case kColorChange:
    {
        const RedColor color(data.GetUint8Arg(0), data.GetUint8Arg(1), data.GetUint8Arg(2), 0xff);
        mColorChanged = color;
        return true;
    }
    case kColor:
    {
        const RedColor color(data.GetUint8Arg(0), data.GetUint8Arg(1), data.GetUint8Arg(2), 0xff);
        mElement->SetColor(color);
        mColorDefault = RedColor(mElement->m_color);
        return true;
    }
    case kFadeInTime:
        mFader.SetPhaseTime(Envelope::phase_Attack, data.GetFloatArg(0));
        return true;
    case kEventColor:
        return Item::ReadEvent(data, mEventColor);
    case kAlpha:
        mAlpha = data.GetFloatArg(0);
        return true;
    case kAnimEnable:
    case kAnimDisable:
    case kAnimChange:
        return true;
    case kFadeOutTime:
        mFader.SetPhaseTime(Envelope::phase_Release, data.GetFloatArg(0));
        return true;
    case kFadeHoldTime:
        mFader.SetPhaseTime(Envelope::phase_Hold, data.GetFloatArg(0));
        return true;
    case kFadeSustainTime:
        mFader.SetPhaseTime(Envelope::phase_Sustain, data.GetFloatArg(0));
        return true;
    case kEventDisable:
        return Item::ReadEvent(data, mEventDisable);
    case kUseChangeColor:
        mUseChangeColor = data.GetBoolArg(0);
        return true;
    case kColorChangeRate:
        mColorIntRate = data.GetFloatArg(0);
        return true;
    case kEventFadeOut:
        mEventFadeOut = Item::CreateEventA(data.GetStringArg(0), EventClass::type_Bool);
        return true;
    case kEditOnly:
        mHUDEditOnly = data.GetBoolArg(0);
        return true;
    case kEventPulseRate:
        return Item::ReadEvent(data, mEventPulseRate);
    case kZOrder:
        mElement->SetZOrder(data.GetUint8Arg(0));
        return true;
    case kEventEnable:
        return Item::ReadEvent(data, mEventEnable);
    case kColorPulseRate:
    {
        const float fRate = data.GetFloatArg(0);
        mPulseColorRate = fRate;
        mPulseTime = fRate;
        return true;
    }
    case kViewport:
    {
        int iViewport = data.GetUint8Arg(0);
        if (iViewport < 0)
        {
            iViewport = 0;
        }
        else if (iViewport > 4)
        {
            iViewport = 4;
        }
        SetViewport((unsigned char)iViewport);
        return true;
    }
    case kBlendMode:
    {
        unsigned int uMode = TranslateString((const char* const*)Factory::sBlendModeStrings, 2,
                                        data.GetStringArg(0));
        if (uMode < 2)
        {
            mElement->SetBlendMode((RedInterfaceElement::BlendModeT)uMode);
        }
        return true;
    }
    default:
    {
        PblMatrix matrix = mElement->m_mLocal;
        mMatrix.SetMatrix(&matrix);
        bool bRead = mMatrix.ReadScale(data, 0);
        bRead = mMatrix.ReadRotation(data, 0) | bRead;
        bRead = mMatrix.ReadPosition(data, 0) | bRead;
        if (bRead)
        {
            mElement->SetMatrix(matrix);
        }
        mMatrix.SetMatrix(0);
        return bRead;
    }
    }
}

// FUNCTION: SWBF2 0x00549700
void HUD::Element::PostReadSetup()
{
    PblMatrix matrix = mElement->m_mLocal;
    mMatrix.SetMatrix(&matrix);
    mMatrix.ApplyScale();
    mMatrix.ApplyRelativeMode(GetContainerFrameWidth(), GetContainerFrameHeight(),
                              GetContainerViewWidth(), GetContainerViewHeight(), InScreenGroup());
    PblMatrix result = *mMatrix.GetMatrix();
    mElement->SetMatrix(result);
}

// FUNCTION: SWBF2 0x00549800
void HUD::Element::WriteData(HUD::File& file, unsigned int uTabs)
{
    PblMatrix matrix = mElement->m_mLocal;
    matrix.SetTranslation(GetHudLayoutPosition());
    mMatrix.SetMatrix(&matrix);
    file.WriteProperty("EditOnly", uTabs, (int)mHUDEditOnly, 0);
    file.WriteProperty("Viewport", uTabs, (int)GetViewport(), 0);
    mMatrix.WritePosition(file, uTabs, GetContainerFrameWidth(), GetContainerFrameHeight(),
                          GetContainerViewWidth(), GetContainerViewHeight(), 0, InScreenGroup());
    mMatrix.WriteRotation(file, uTabs, 0);
    mMatrix.WriteScale(file, uTabs, 0);
    file.WriteProperty("ZOrder", uTabs, (int)mElement->m_zorder, 128);
    file.WriteProperty("Alpha", uTabs, mAlpha, 1.0f);
    file.WriteProperty("Color", uTabs, mColorDefault.r, mColorDefault.g, mColorDefault.b,
                       255, 255, 255);
    file.WriteProperty("ColorChange", uTabs, mColorChanged.r, mColorChanged.g, mColorChanged.b,
                       255, 255, 255);
    file.WriteProperty("ColorChangeRate", uTabs, mColorIntRate, 0.3f);
    file.WriteProperty("ColorPulseRate", uTabs, mPulseColorRate, FLT_MAX);
    file.WriteProperty("UseChangeColor", uTabs, (int)mUseChangeColor, 0);
    file.WriteProperty("FadeInTime", uTabs, mFader.GetPhaseTime(Envelope::phase_Attack), 0.0f);
    file.WriteProperty("FadeHoldTime", uTabs, mFader.GetPhaseTime(Envelope::phase_Hold), FLT_MAX);
    file.WriteProperty("FadeSustainTime", uTabs, mFader.GetPhaseTime(Envelope::phase_Sustain), 0.0f);
    file.WriteProperty("FadeOutTime", uTabs, mFader.GetPhaseTime(Envelope::phase_Release), 0.0f);
    file.WriteProperty("BlendMode", uTabs, Factory::sBlendModeStrings[mElement->GetBlendMode()],
                       Factory::sBlendModeStrings[0]);
    file.WriteProperty("EventEnable", uTabs, mEventEnable.GetRegisteredClassName(true), "");
    file.WriteProperty("EventDisable", uTabs, mEventDisable.GetRegisteredClassName(true), "");
    file.WriteProperty("EventChanged", uTabs, mEventChanged.GetRegisteredClassName(true), "");
    file.WriteProperty("EventColor", uTabs, mEventColor.GetRegisteredClassName(true), "");
    file.WriteProperty("EventPulseRate", uTabs, mEventPulseRate.GetRegisteredClassName(true), "");
    if (mEventFadeOut)
    {
        file.WriteProperty("EventFadeOut", uTabs, mEventFadeOut->GetName(), "");
    }
    file.WriteProperty("Scalable", uTabs, (int)mScalable, 0);
    mMatrix.SetMatrix(0);
}

// FUNCTION: SWBF2 0x00549be0
void HUD::Element::ResetFlags()
{
    mFaderChanged = false;
    mAnimChanged = false;
}

// FUNCTION: SWBF2 0x00549bf0
void HUD::Element::UpdateEnableState(EnableState eState)
{
    RedScreenGroupElement* pScreen;
    if (mHUDEditOnly)
    {
        pScreen = &gScreenGroupEdit[GetViewport()];
    }
    else
    {
        pScreen = &gScreenGroup[GetViewport()];
    }

    bool bSetState = true;
    switch (eState)
    {
    case enableState_Enabling:
        if (mEnableState != enableState_Enabling && mEnableState != enableState_Enabled)
        {
            if (mElement->GetGroup() || pScreen->AddElement(mElement))
            {
                mElement->Enable(true);
            }
        }
        mFader.Start();
        break;
    case enableState_Disabling:
        if (mEnableState != enableState_Disabling && mEnableState != enableState_Disabled)
        {
            mFader.Stop();
        }
        else
        {
            bSetState = false;
        }
        break;
    case enableState_Disabled:
        if (mElement->m_bEnabled)
        {
            mElement->SetColorOnly(mColorDefault);
            mElement->Enable(false);
            if (pScreen == mElement->GetGroup())
            {
                pScreen->RemoveElement(mElement);
            }
        }
        break;
    }
    ResetFlags();
    if (bSetState)
    {
        mEnableState = eState;
    }
}

// FUNCTION: SWBF2 0x00549e50
void HUD::Element::SetRuntimeScaleAll(float fScale)
{
    for (PblListDouble::Itor itor(&sList); itor.GetNode() != sList.GetTerminator(); ++itor)
    {
        Element* pElement = (Element*)itor.GetNode()->GetObjectA(&sList, offsetof(Element, mNode));
        pElement->SetRuntimeScale(fScale);
    }
    sRuntimeScale = fScale;
}

// FUNCTION: SWBF2 0x00549ea0
float HUD::Element::GetRuntimeScaleAll()
{
    return sRuntimeScale;
}

// FUNCTION: SWBF2 0x00549eb0
void HUD::Element::UpdateAll(float fDeltaTime)
{
    for (PblListDouble::Node* pNode = HUD::Element::sList.mTerminator.mNext;
         pNode != &HUD::Element::sList.mTerminator; pNode = pNode->mNext)
    {
        HUD::Element* pElement = (HUD::Element*)((char*)pNode - offsetof(HUD::Element, mNode));
        pElement->Update(fDeltaTime);
    }
}

float HUD::Element::GetFadeInTime() const
{
    return mFader.GetPhaseTime(Envelope::phase_Attack);
}

float HUD::Element::GetFadeHoldTime() const
{
    return mFader.GetPhaseTime(Envelope::phase_Hold);
}

float HUD::Element::GetFadeSustainTime() const
{
    return mFader.GetPhaseTime(Envelope::phase_Sustain);
}

float HUD::Element::GetFadeOutTime() const
{
    return mFader.GetPhaseTime(Envelope::phase_Release);
}

// FUNCTION: SWBF2 0x00549200
bool HUD::Element::InScreenGroup() const
{
    if (mElement->GetGroup())
    {
        const RedScreenGroupElement* pScreen = &gScreenGroup[GetViewport()];
        if (mElement->GetGroup() != pScreen)
        {
            return false;
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x00549fe0
void HUD::Element::EventEnable(const HUD::Event& event, void* const pData)
{
    Element* pElement = (Element*)pData;
    pElement->UpdateEnableState(enableState_Enabling);
    pElement->Update(0.001f);
}

// FUNCTION: SWBF2 0x0054a010
void HUD::Element::EventDisable(const HUD::Event& event, void* const pData)
{
    Element* pElement = (Element*)pData;
    pElement->UpdateEnableState(enableState_Disabling);
    pElement->Update(0.001f);
}

// FUNCTION: SWBF2 0x0054a040
void HUD::Element::Changed()
{
    if (mUseChangeColor)
    {
        mElement->SetColorOnly(mColorChanged);
    }
}

// FUNCTION: SWBF2 0x0054a070
void HUD::Element::EventChanged(const HUD::Event& event, void* const pData)
{
    ((Element*)pData)->Changed();
}

// FUNCTION: SWBF2 0x0054a080
void HUD::Element::EventColor(const HUD::Event& event, void* const pData)
{
    if (event.GetClass()->GetType() == EventClass::type_Color)
    {
        ((Element*)pData)->mColorDefault = *event.GetData().color;
    }
}

// FUNCTION: SWBF2 0x0054a0c0
void HUD::Element::EventPulseRate(const HUD::Event& event, void* const pData)
{
    Element* pElement = (Element*)pData;
    switch (event.GetClass()->GetType())
    {
    case EventClass::type_Int:
    case EventClass::type_Uint:
    case EventClass::type_Float:
    {
        if (fabs(event.GetDataFloat() - pElement->mPulseColorRate) > 0.0001f)
        {
            pElement->mPulseTime = event.GetDataFloat();
        }
        pElement->mPulseColorRate = event.GetDataFloat();
        break;
    }
    default:
        break;
    }
}

// FUNCTION: SWBF2 0x00548fd0
PblMatrix HUD::Element::CalculateScreenMatrix() const
{
    PblMatrix result = mElement->GetMatrix();
    if (mGroup)
    {
        const PblMatrix parent = CalculateGroupMatrix(mGroup);
        PblMatrix combined = parent * result;
        result = combined;
    }
    return result;
}

// FUNCTION: SWBF2 0x00549d20
HUD::Element* HUD::Element::GetFirst()
{
    PblListDouble::Node* node = sList.mTerminator.mNext;
    return node == &sList.mTerminator ? 0 : reinterpret_cast<Element*>(reinterpret_cast<char*>(node) - offsetof(Element, mNode));
}

// FUNCTION: SWBF2 0x00549d40
HUD::Element* HUD::Element::GetLast()
{
    if (sList.mTerminator.mNext == &sList.mTerminator)
    {
        return 0;
    }
    PblListDouble::Node* node = sList.mTerminator.mPrev;
    return node == &sList.mTerminator ? 0 : reinterpret_cast<Element*>(reinterpret_cast<char*>(node) - offsetof(Element, mNode));
}

// FUNCTION: SWBF2 0x00549d70
HUD::Element* HUD::Element::GetNext(Element* const pElement)
{
    PblListDouble::Node* node = pElement->mNode.mNext;
    return node == &sList.mTerminator ? 0 : reinterpret_cast<Element*>(reinterpret_cast<char*>(node) - offsetof(Element, mNode));
}

// FUNCTION: SWBF2 0x00549d90
HUD::Element* HUD::Element::GetPrevious(Element* const pElement)
{
    PblListDouble::Node* node = pElement->mNode.mPrev;
    return node == &sList.mTerminator ? 0 : reinterpret_cast<Element*>(reinterpret_cast<char*>(node) - offsetof(Element, mNode));
}

// FUNCTION: SWBF2 0x00549db0
HUD::Element* HUD::Element::FindByHashID(unsigned int uHashID)
{
    for (Element* pElement = GetFirst(); pElement; pElement = GetNext(pElement))
    {
        if (pElement->GetNameHash() == uHashID)
        {
            return pElement;
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00549de0
void HUD::Element::SetupViewportDimensions(unsigned int uNumViewports, bool bVerticalSplit)
{
    sViewportHeight = RedInterfaceScreen::GetHudHeight();
    sViewportWidth = RedInterfaceScreen::GetHudWidth();
    switch (uNumViewports)
    {
    case 2:
        if (bVerticalSplit)
        {
            sViewportWidth *= 0.5f;
        }
        else
        {
            sViewportHeight *= 0.5f;
        }
        break;
    case 3:
    case 4:
        sViewportWidth *= 0.5f;
        sViewportHeight *= 0.5f;
        break;
    }
}

// FUNCTION: SWBF2 0x00549f00
void HUD::Element::DestroyAll()
{
    PblListDouble dynamicList;

    PblListDouble::Node* pNode = sList.mTerminator.mNext;
    while (pNode != &sList.mTerminator)
    {
        Element* pElement = (Element*)((char*)pNode - offsetof(Element, mNode));
        pNode = pNode->mNext;
        if (pElement->mDynamicAlloc)
        {
            pElement->mNode.Remove();
            dynamicList.AddLast(&pElement->mNode);
        }
    }

    while (dynamicList.mTerminator.mNext != &dynamicList.mTerminator)
    {
        PblListDouble::Node* pFirst = dynamicList.mTerminator.mNext;
        Element* pElement = pFirst == &dynamicList.mTerminator
                                ? 0
                                : (Element*)((char*)pFirst - offsetof(Element, mNode));
        delete pElement;
    }

    sList.Clear();
}

static bool GetLayerRect(RedInterfaceElement* pElement, float& rfLeft, float& rfTop, float& rfRight,
                         float& rfBottom, float& rfBorderX, float& rfBorderY)
{
    rfBorderX = 0.0f;
    rfBorderY = 0.0f;
    if (pElement->IsBitmap())
    {
        static_cast<RedBitmapElement*>(pElement)->GetRect(rfLeft, rfTop, rfRight, rfBottom);
        return true;
    }
    if (pElement->IsBorderElement())
    {
        static_cast<RedBorderElement*>(pElement)->GetBorderRect(rfLeft, rfTop, rfRight, rfBottom,
                                                                rfBorderX, rfBorderY);
        return true;
    }
    return false;
}

static bool CoversHudArea(RedInterfaceElement* pElement, const PblMatrix& mContext, float fWidth,
                          float fHeight)
{
    float afX[2], afY[2], fBorderX, fBorderY;
    if (mContext.m[1][0] != 0.0f || mContext.m[0][1] != 0.0f ||
        !GetLayerRect(pElement, afX[0], afY[0], afX[1], afY[1], fBorderX, fBorderY))
    {
        return false;
    }
    float fMinX = FLT_MAX;
    float fMaxX = -FLT_MAX;
    float fMinY = FLT_MAX;
    float fMaxY = -FLT_MAX;
    for (unsigned int i = 0; i < 2; ++i)
    {
        for (unsigned int j = 0; j < 2; ++j)
        {
            const float fX = afX[i] * mContext.m[0][0] + afY[j] * mContext.m[1][0] + mContext.m[3][0];
            const float fY = afX[i] * mContext.m[0][1] + afY[j] * mContext.m[1][1] + mContext.m[3][1];
            fMinX = fX < fMinX ? fX : fMinX;
            fMaxX = fX > fMaxX ? fX : fMaxX;
            fMinY = fY < fMinY ? fY : fMinY;
            fMaxY = fY > fMaxY ? fY : fMaxY;
        }
    }
    return fMinX <= 0.0f && fMaxX >= fWidth && fMinY <= 0.0f && fMaxY >= fHeight;
}

static float GetScreenEdge(float fPos, float fSize, float fScreenMin, float fScreenMax)
{
    return fPos <= 0.0f ? fScreenMin + fPos : fScreenMax + (fPos - fSize);
}

static void FitToScreen(RedInterfaceElement* pElement, const PblMatrix& mLayout,
                        const PblMatrix& mContext, float fWidth, float fHeight,
                        HUD::Element::LayoutFit*& rpFits)
{
    if (mContext.m[0][0] == 0.0f || mContext.m[1][1] == 0.0f || mContext.m[1][0] != 0.0f ||
        mContext.m[0][1] != 0.0f || mLayout.m[1][0] != 0.0f || mLayout.m[0][1] != 0.0f)
    {
        return;
    }
    float afX[2], afY[2], fBorderX, fBorderY;
    GetLayerRect(pElement, afX[0], afY[0], afX[1], afY[1], fBorderX, fBorderY);
    HUD::Element::LayoutFit* pFit = new HUD::Element::LayoutFit;
    pFit->mNext = rpFits;
    pFit->mElement = pElement;
    pFit->mLeft = afX[0];
    pFit->mTop = afY[0];
    pFit->mRight = afX[1];
    pFit->mBottom = afY[1];
    pFit->mBorderX = fBorderX;
    pFit->mBorderY = fBorderY;
    rpFits = pFit;
    const float fViewShare = fWidth / RedInterfaceScreen::GetHudWidth();
    const float fScreenLeft = -RedInterfaceScreen::GetHudLeft() * fViewShare;
    const float fScreenRight = fScreenLeft + RedInterfaceScreen::GetScreenToHudWidth() * fWidth;
    for (unsigned int i = 0; i < 2; ++i)
    {
        const float fX = GetScreenEdge(afX[i] * mLayout.m[0][0] + mLayout.m[3][0], fWidth,
                                       fScreenLeft, fScreenRight);
        const float fY = GetScreenEdge(afY[i] * mLayout.m[1][1] + mLayout.m[3][1], fHeight, 0.0f,
                                       fHeight);
        afX[i] = (fX - mContext.m[3][0]) / mContext.m[0][0];
        afY[i] = (fY - mContext.m[3][1]) / mContext.m[1][1];
    }
    if (pElement->IsBitmap())
    {
        static_cast<RedBitmapElement*>(pElement)->SetRect(afX[0], afY[0], afX[1], afY[1]);
    }
    else
    {
        static_cast<RedBorderElement*>(pElement)->SetBorderRect(afX[0], afY[0], afX[1], afY[1],
                                                                fBorderX, fBorderY);
    }
}

static void FitFullScreenLayers(RedInterfaceElement* pElement, const PblMatrix& mLayout,
                                const PblMatrix& mContext, float fWidth, float fHeight,
                                HUD::Element::LayoutFit*& rpFits)
{
    if (CoversHudArea(pElement, mLayout, fWidth, fHeight))
    {
        FitToScreen(pElement, mLayout, mContext, fWidth, fHeight, rpFits);
    }
    if (pElement->IsGroup())
    {
        RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
        for (PblList<RedInterfaceElement>::Itor it = pGroup->GetChildrenList().Begin();
             it != pGroup->GetChildrenList().End(); ++it)
        {
            RedInterfaceElement* pChild = it;
            FitFullScreenLayers(pChild, pChild->GetMatrix() * mLayout,
                                pChild->GetMatrix() * mContext, fWidth, fHeight, rpFits);
        }
    }
}

static void AddContentBox(const PblMatrix& mContext, const float afX[2], const float afY[2],
                          float afMin[2], float afMax[2])
{
    for (unsigned int i = 0; i < 2; ++i)
    {
        for (unsigned int j = 0; j < 2; ++j)
        {
            const float afPoint[2] = {
                afX[i] * mContext.m[0][0] + afY[j] * mContext.m[1][0] + mContext.m[3][0],
                afX[i] * mContext.m[0][1] + afY[j] * mContext.m[1][1] + mContext.m[3][1]
            };
            for (unsigned int k = 0; k < 2; ++k)
            {
                afMin[k] = afPoint[k] < afMin[k] ? afPoint[k] : afMin[k];
                afMax[k] = afPoint[k] > afMax[k] ? afPoint[k] : afMax[k];
            }
        }
    }
}

static bool MeasureContent(RedInterfaceElement* pElement, const PblMatrix& mContext, float fWidth,
                           float fHeight, float afMin[2], float afMax[2])
{
    float afContentMin[2] = { FLT_MAX, FLT_MAX };
    float afContentMax[2] = { -FLT_MAX, -FLT_MAX };
    bool bFullScreen = false;
    if (pElement->IsGroup())
    {
        RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
        for (PblList<RedInterfaceElement>::Itor it = pGroup->GetChildrenList().Begin();
             it != pGroup->GetChildrenList().End(); ++it)
        {
            RedInterfaceElement* pChild = it;
            if (MeasureContent(pChild, pChild->GetMatrix() * mContext, fWidth, fHeight,
                               afContentMin, afContentMax))
            {
                bFullScreen = true;
            }
        }
    }
    float afX[2] = { 0.0f, 0.0f };
    float afY[2] = { 0.0f, 0.0f };
    float fBorderX, fBorderY;
    bool bBox = GetLayerRect(pElement, afX[0], afY[0], afX[1], afY[1], fBorderX, fBorderY);
    if (!bBox && pElement->IsText())
    {
        unsigned int uiBoxWidth, uiBoxHeight;
        static_cast<RedTextElement*>(pElement)->GetTextBox(uiBoxWidth, uiBoxHeight);
        afX[1] = (float)uiBoxWidth;
        afY[1] = (float)uiBoxHeight;
        bBox = true;
    }
    if (bBox && CoversHudArea(pElement, mContext, fWidth, fHeight))
    {
        bFullScreen = true;
    }
    else if (bBox || afContentMin[0] > afContentMax[0])
    {
        AddContentBox(mContext, afX, afY, afContentMin, afContentMax);
    }
    for (unsigned int k = 0; k < 2; ++k)
    {
        afMin[k] = afContentMin[k] < afMin[k] ? afContentMin[k] : afMin[k];
        afMax[k] = afContentMax[k] > afMax[k] ? afContentMax[k] : afMax[k];
    }
    return bFullScreen;
}

bool HUD::Element::IsWorldPlaced() const
{
    return dynamic_cast<const HUD::ElementTarget*>(this) != 0;
}

static float GetAnchor(float fPos, float fSize)
{
    if (fPos < fSize / 3.0f)
    {
        return 0.0f;
    }
    if (fPos > fSize * 2.0f / 3.0f)
    {
        return fSize;
    }
    return fSize * 0.5f;
}

float HUD::Element::AnchorHudPosition(float& rfX, float& rfY, float fCenterX, float fCenterY,
                                      float fScale, bool bRowOrigin, float& rfRowScale) const
{
    const float fArea = RedInterfaceScreen::GetHudAreaWidth() / RedInterfaceScreen::GetHudWidth();
    const float fAnchorX = GetAnchor(fCenterX, GetContainerViewWidth());
    const float fAnchorY = GetAnchor(fCenterY, GetContainerViewHeight());
    const float fRowCenter = GetContainerViewHeight() * 0.5f;
    const float fRowScale = RedInterfaceScreen::GetHudRowScale();
    const float fContentY = fAnchorY + (fCenterY - fAnchorY) * fScale;
    rfX = fAnchorX * fArea + (rfX - fAnchorX) * fScale;
    rfY = fAnchorY + (rfY - fAnchorY) * fScale;
    if (bRowOrigin)
    {
        rfY = fRowCenter + (rfY - fRowCenter) * fRowScale;
    }
    else
    {
        rfY += (fRowCenter - fContentY) * (1.0f - fRowScale);
    }
    rfRowScale = fScale * fRowScale;
    return (fAnchorX / GetContainerViewWidth() * 2.0f - 1.0f) *
           RedInterfaceScreen::GetHudAnchorShift();
}

static void SetModelScreenShift(RedInterfaceElement* pElement, float fShift)
{
    if (pElement->IsModel())
    {
        static_cast<Red3DModelElementLite*>(pElement)->SetScreenShiftX(fShift);
    }
    if (pElement->IsGroup())
    {
        RedGroupElement* pGroup = static_cast<RedGroupElement*>(pElement);
        for (PblList<RedInterfaceElement>::Itor it = pGroup->GetChildrenList().Begin();
             it != pGroup->GetChildrenList().End(); ++it)
        {
            SetModelScreenShift(it, fShift);
        }
    }
}

void HUD::Element::SetHudModelShift(float fShift)
{
    mHudLayoutShift = fShift;
    SetModelScreenShift(mElement, fShift);
}

float HUD::Element::AnchorHudMatrix(PblMatrix& rMatrix, float fBoxWidth, float fBoxHeight)
{
    float afMin[2] = { FLT_MAX, FLT_MAX };
    float afMax[2] = { -FLT_MAX, -FLT_MAX };
    const bool bFullScreen = MeasureContent(mElement, rMatrix, GetContainerViewWidth(),
                                            GetContainerViewHeight(), afMin, afMax);
    const float fScale = bFullScreen ? 1.0f : RedInterfaceScreen::GetHudElementScale();
    if (fBoxWidth > 0.0f && fBoxHeight > 0.0f)
    {
        const float afX[2] = { 0.0f, fBoxWidth };
        const float afY[2] = { 0.0f, fBoxHeight };
        AddContentBox(rMatrix, afX, afY, afMin, afMax);
    }
    mHudLayoutRowScale = 1.0f;
    if (afMin[0] <= afMax[0])
    {
        mHudLayoutShift =
            AnchorHudPosition(rMatrix.m[3][0], rMatrix.m[3][1], (afMin[0] + afMax[0]) * 0.5f,
                              (afMin[1] + afMax[1]) * 0.5f, fScale, !bFullScreen,
                              mHudLayoutRowScale);
    }
    ScaleHudMatrix(rMatrix, fScale);
    return fScale;
}

void HUD::Element::ScaleHudMatrix(PblMatrix& rMatrix, float fScale)
{
    for (unsigned int i = 0; i < 3; ++i)
    {
        rMatrix.m[0][i] *= fScale;
        rMatrix.m[1][i] *= fScale;
    }
}

float HUD::Element::AnchorHudLayout(PblMatrix& rMatrix)
{
    return AnchorHudMatrix(rMatrix);
}

void HUD::Element::ApplyHudLayout()
{
    if (IsWorldPlaced())
    {
        return;
    }
    AnchorHudElement();
}

void HUD::Element::AnchorHudElement()
{
    const PblMatrix mLayout = mElement->m_mLocal;
    PblMatrix matrix = mLayout;
    mHudLayoutShift = 0.0f;
    mHudLayoutScale = AnchorHudLayout(matrix);
    mHudLayoutDesign = mLayout.GetTranslation();
    mHudLayoutAnchor = matrix.GetTranslation();
    mHudLayoutApplied = true;
    mHudLayoutRestored = false;
    mElement->SetMatrix(matrix);
    SetHudModelShift(mHudLayoutShift);
    FitFullScreenLayers(mElement, mLayout, matrix, GetContainerViewWidth(),
                        GetContainerViewHeight(), mHudLayoutFits);
}

PblVector3 HUD::Element::GetHudLayoutPosition() const
{
    const PblVector3 vPosition = mElement->GetPosition();
    if (!mHudLayoutApplied || mHudLayoutRestored)
    {
        return vPosition;
    }
    const PblVector3 vMoved = vPosition - mHudLayoutAnchor;
    PblVector3 vLayout = mHudLayoutDesign;
    vLayout.x += vMoved.x / mHudLayoutScale;
    vLayout.y += vMoved.y / mHudLayoutRowScale;
    vLayout.z += vMoved.z;
    return vLayout;
}

void HUD::Element::RestoreHudLayout()
{
    if (!mHudLayoutApplied || mHudLayoutRestored)
    {
        return;
    }
    PblMatrix matrix = mElement->m_mLocal;
    matrix.SetTranslation(GetHudLayoutPosition());
    ScaleHudMatrix(matrix, 1.0f / mHudLayoutScale);
    mElement->SetMatrix(matrix);
    mHudLayoutScale = 1.0f;
    mHudLayoutRowScale = 1.0f;
    mHudLayoutRestored = true;
    SetHudModelShift(0.0f);
    while (mHudLayoutFits)
    {
        LayoutFit* pFit = mHudLayoutFits;
        mHudLayoutFits = pFit->mNext;
        if (pFit->mElement->IsBitmap())
        {
            static_cast<RedBitmapElement*>(pFit->mElement)
                ->SetRect(pFit->mLeft, pFit->mTop, pFit->mRight, pFit->mBottom);
        }
        else
        {
            static_cast<RedBorderElement*>(pFit->mElement)
                ->SetBorderRect(pFit->mLeft, pFit->mTop, pFit->mRight, pFit->mBottom,
                                pFit->mBorderX, pFit->mBorderY);
        }
        delete pFit;
    }
}

void HUD::Element::ReapplyHudLayout()
{
    if (mHudLayoutApplied && mHudLayoutRestored)
    {
        AnchorHudElement();
    }
}

HUD::Element* HUD::Element::GetHudLayoutOwner()
{
    for (RedInterfaceElement* pAncestor = mElement; pAncestor; pAncestor = pAncestor->GetGroup())
    {
        for (Element* pElement = GetFirst(); pElement; pElement = GetNext(pElement))
        {
            if (pElement->mElement == pAncestor && pElement->mHudLayoutApplied)
            {
                return pElement;
            }
        }
    }
    return this;
}
