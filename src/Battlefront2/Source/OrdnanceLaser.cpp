#include "OrdnanceLaser.h"

#include <stdio.h>
#include <math.h>
#include "PebbleFL/pc/pcD3dxMath.h"

#include "Character.h"
#include "CollisionManager.h"
#include "RedEngineFL/Application/pc/pcRedParticle.h"
#include "PebbleFL/Common/PblVector.h"
#include "PebbleFL/Common/PblMath.h"

extern bool netIsLateTurn;

// SYNTHETIC: SWBF2 0x00405b10
// `dynamic initializer for 'OrdnanceLaserClass::rttiHashOrdnanceLaserClass''
// OrdnanceLaserClass::rttiHashOrdnanceLaserClass

// GLOBAL: SWBF2 0x01ef2648
// OrdnanceLaserClass::rttiHashOrdnanceLaserClass
PblHash OrdnanceLaserClass::rttiHashOrdnanceLaserClass("OrdnanceLaserClass");
// GLOBAL: SWBF2 0x0078a938
// OrdnanceLaserClass::rttiNameOrdnanceLaserClass
const char OrdnanceLaserClass::rttiNameOrdnanceLaserClass[] = "OrdnanceLaserClass";

// FUNCTION: SWBF2 0x00601b40
OrdnanceLaserClass::OrdnanceLaserClass(unsigned int uHash)
    : OrdnanceBulletClass(uHash)
{
    mLifeSpan = 2.0f;
    mModel = 0;
    mVelocity = 150.0f;

    mLaserWidth = 0.0f;
    mLaserLength = 0.0f;
    mTextureId = 0;
    mGlowColor = RedColor::WHITE;
    mEndGlowColor = RedColor::WHITE;
    mGlowLength = 0.0f;
    mBlurLength = 0.0f;
    mFadeOutSpeed = 0.0f;
}

// FUNCTION: SWBF2 0x00601c00
OrdnanceLaserClass::OrdnanceLaserClass(OrdnanceLaserClass* pBase, unsigned int uHash)
    : OrdnanceBulletClass(pBase, uHash)
{
    mLaserWidth = pBase->mLaserWidth;
    mLaserLength = pBase->mLaserLength;
    mTextureId = pBase->mTextureId;
    mGlowColor = pBase->mGlowColor;
    mEndGlowColor = pBase->mEndGlowColor;
    mGlowLength = pBase->mGlowLength;
    mBlurLength = pBase->mBlurLength;
    mFadeOutSpeed = pBase->mFadeOutSpeed;
}








static inline float ClampLength(float f)
{
    return f < 128.0f ? f : 128.0f;
}

// FUNCTION: SWBF2 0x00601cb0
void OrdnanceLaserClass::SetProperty(unsigned int uProperty, const char* pszValue)
{
    switch (uProperty)
    {
    case 0x30580110: /* "LaserGlowColor" */
    {
        int r, g, b, a;
        sscanf(pszValue, "%i %i %i %i", &r, &g, &b, &a);
        RedColor color;
        color.b = (unsigned char)b;
        color.g = (unsigned char)g;
        color.r = (unsigned char)r;
        color.a = (unsigned char)a;
        mGlowColor = color;
        break;
    }
    case 0x266F54F7: /* "EndLaserGlowColor" */
    {
        int r, g, b, a;
        sscanf(pszValue, "%i %i %i %i", &r, &g, &b, &a);
        RedColor color;
        color.b = (unsigned char)b;
        color.g = (unsigned char)g;
        color.r = (unsigned char)r;
        color.a = (unsigned char)a;
        mEndGlowColor = color;
        break;
    }
    case 0x3F30370C: /* "OrdnanceEffect" */
        switch (PblHash(pszValue))
        {
        case 0xDD9D59EC: /* "red_blaster_bolt" */
            mLaserWidth = 0.35f;
            mLaserLength = 12.0f;
            mTextureId = 0x5AE97AEA /* "com_sfx_laser_red" */;
            mGlowColor = RedColor(0xff, 0x0a, 0x0a, 0x64);
            break;
        case 0x5BFD7D80: /* "red_blaster_bolt_small" */
            mLaserWidth = 0.1f;
            mLaserLength = 5.0f;
            mTextureId = 0x5AE97AEA /* "com_sfx_laser_red" */;
            mGlowColor = RedColor(0xff, 0x0a, 0x0a, 0x64);
            break;
        case 0x09D3224C: /* "green_blaster_bolt" */
            mLaserWidth = 0.35f;
            mLaserLength = 12.0f;
            mTextureId = 0xD89A2A5A /* "com_sfx_laser_green" */;
            mGlowColor = RedColor(0x64, 0xff, 0x64, 0x50);
            break;
        case 0x8AB31EE0: /* "green_blaster_bolt_small" */
            mLaserWidth = 0.2f;
            mLaserLength = 10.0f;
            mTextureId = 0xD89A2A5A /* "com_sfx_laser_green" */;
            mGlowColor = RedColor(0x64, 0xff, 0x64, 0x50);
            break;
        case 0xD6578027: /* "blue_blaster_bolt" */
            mLaserWidth = 0.35f;
            mLaserLength = 12.0f;
            mTextureId = 0xD89A2A5A /* "com_sfx_laser_green" */;
            mGlowColor = RedColor(0x0a, 0x0a, 0x7f, 0x64);
            break;
        case 0x4A4A69FF: /* "blue_blaster_bolt_small" */
            mLaserWidth = 0.2f;
            mLaserLength = 10.0f;
            mTextureId = 0xD89A2A5A /* "com_sfx_laser_green" */;
            mGlowColor = RedColor(0x0a, 0x0a, 0x7f, 0x64);
            break;
        }
        mGlowLength = ClampLength(mLaserLength * 3.0f);
        mBlurLength = ClampLength(mLaserLength * 15.0f);
        break;
    case 0x6F179AB8: /* "LaserWidth" */
        sscanf(pszValue, "%f", &mLaserWidth);
        break;
    case 0x798DC484: /* "FadeOutTime" */
        sscanf(pszValue, "%f", &mFadeOutSpeed);
        if (mFadeOutSpeed <= 0.0f)
        {
            mFadeOutSpeed = 0.0f;
        }
        else
        {
            mFadeOutSpeed = 1.0f / mFadeOutSpeed;
        }
        break;
    case 0xB709B5E7: /* "LaserTexture" */
        mTextureId = PblHash(pszValue);
        break;
    case 0x9D0FB7A4: /* "BlurLength" */
        sscanf(pszValue, "%f", &mBlurLength);
        mBlurLength = ClampLength(mBlurLength);
        break;
    case 0xBA858240: /* "LaserLength" */
        sscanf(pszValue, "%f", &mLaserLength);
        mLaserLength = ClampLength(mLaserLength);
        mGlowLength = ClampLength(mLaserLength * 3.0f);
        mBlurLength = ClampLength(mLaserLength * 15.0f);
        break;
    case 0xC3A8B510: /* "GlowLength" */
        sscanf(pszValue, "%f", &mGlowLength);
        mGlowLength = ClampLength(mGlowLength);
        break;
    default:
        OrdnanceBulletClass::SetProperty(uProperty, pszValue);
        break;
    }
}

// FUNCTION: SWBF2 0x00602040
OrdnanceClass* OrdnanceLaserClass::Derive(unsigned int uHash)
{
    return new OrdnanceLaserClass(this, uHash);
}

// FUNCTION: SWBF2 0x006020b0
Ordnance* OrdnanceLaserClass::Build(const OrdnanceDesc& desc)
{
    if (Ordnance::sMemoryPool.mUsed < Ordnance::sMemoryPool.mCount)
    {
        Character* pCharacter = desc.mDamageOwner.mCharacter;
        if ((pCharacter && pCharacter->mPlayerId >= 0) ||
            Ordnance::sMemoryPool.mUsed + 20 <= Ordnance::sMemoryPool.mCount)
        {
            OrdnanceLaser* pLaser = new OrdnanceLaser(this, desc);
            pLaser->ActivateThread(-40, PER_LOCAL_TURN);
            pLaser->AddOrdnanceToCollisionManager();
            return pLaser;
        }
    }
    return 0;
}

// SYNTHETIC: SWBF2 0x00405b00
// `dynamic initializer for 'OrdnanceLaser::rttiHashOrdnanceLaser''
// OrdnanceLaser::rttiHashOrdnanceLaser

// GLOBAL: SWBF2 0x01ef264c
// OrdnanceLaser::rttiHashOrdnanceLaser
PblHash OrdnanceLaser::rttiHashOrdnanceLaser("OrdnanceLaser");
// GLOBAL: SWBF2 0x0078a924
// OrdnanceLaser::rttiNameOrdnanceLaser
const char OrdnanceLaser::rttiNameOrdnanceLaser[] = "OrdnanceLaser";

static inline float ChargeLerp(float fValue, float fNext, float fRatio)
{
    return (fNext - fValue) * fRatio + fValue;
}

// FUNCTION: SWBF2 0x006011d0
OrdnanceLaser::OrdnanceLaser(OrdnanceLaserClass* pClass, const OrdnanceDesc& desc)
    : OrdnanceBullet(pClass, desc)
{
    mStartPos = desc.mPosition;
    mGrowLength = 0.0f;
    mFadeOutTime = 1.0f;
    mDeadFlag = false;

    const OrdnanceLaserClass* pLaser = (const OrdnanceLaserClass*)mClass;
    const OrdnanceLaserClass* pNext = (const OrdnanceLaserClass*)pLaser->mNextCharge;
    float fMax = pLaser->mLaserLength;
    float fGlow = pLaser->mGlowLength;
    float fBlur = pLaser->mBlurLength;
    fMax = (pNext->mLaserLength - fMax) * mRatio + fMax;
    fGlow = (pNext->mGlowLength - fGlow) * mRatio + fGlow;
    fMax = fMax > fGlow ? fMax : fGlow;
    fBlur = (pNext->mBlurLength - fBlur) * mRatio + fBlur;
    fMax = fMax > fBlur ? fMax : fBlur;
    mMaxLength = fMax;
    SetRenderRadius(mMaxLength * 2.0f);
}

// SYNTHETIC: SWBF2 0x00602165
// ??_EOrdnanceLaser@@WJI@AEPAXI@Z
// SYNTHETIC: SWBF2 0x00602170
// ??_EOrdnanceLaser@@WBI@AEPAXI@Z
// SYNTHETIC: SWBF2 0x00601150
// OrdnanceLaser::`scalar deleting destructor'

// FUNCTION: SWBF2 0x006012f0
OrdnanceLaser::~OrdnanceLaser()
{
}







// FUNCTION: SWBF2 0x00601310
void OrdnanceLaser::KillOrdnance()
{
    mDeadFlag = true;
    float fLength = Length(mPosition - mStartPos);
    mGrowLength = fLength < mMaxLength ? fLength : mMaxLength;
    CollisionManager::RemoveOrdnance(this);
}

// FUNCTION: SWBF2 0x006013a0
bool OrdnanceLaser::Update(float fDeltaTime)
{
    if (netIsLateTurn)
    {
        return true;
    }

    const OrdnanceLaserClass* pClass = (const OrdnanceLaserClass*)mClass;
    if (mDeadFlag)
    {
        if (pClass->mFadeOutSpeed <= 0.0f)
        {
            return false;
        }
        mFadeOutTime -= pClass->mFadeOutSpeed * fDeltaTime;
        return mFadeOutTime > 0.0f;
    }

    if (!OrdnanceBullet::Update(fDeltaTime))
    {
        KillOrdnance();
        return true;
    }

    float fLength;
    if (mFinalCollisionOnNextUpdate)
    {
        const float dx = mPosition.x - mStartPos.x;
        const float dy = mPosition.y - mStartPos.y;
        const float dz = mPosition.z - mStartPos.z;
        fLength = PblMath::Sqrt(dy * dy + dx * dx + dz * dz);
    }
    else
    {
        fLength = pClass->mVelocity * fDeltaTime + mGrowLength;
    }
    mGrowLength = fLength < mMaxLength ? fLength : mMaxLength;
    return true;
}

// FUNCTION: SWBF2 0x006014c0
void OrdnanceLaser::Render(unsigned char, float, unsigned int uiFlags)
{
    const OrdnanceLaserClass* pClass = (const OrdnanceLaserClass*)mClass;
    const OrdnanceLaserClass* pNext = (const OrdnanceLaserClass*)pClass->mNextCharge;

    PblVector3 vDir;
    D3DXVec3Normalize((D3DXVECTOR3*)&vDir, (const D3DXVECTOR3*)&mVelocity);

    const float fRatio = mRatio;
    float fLaserLength = ChargeLerp(pClass->mLaserLength, pNext->mLaserLength, fRatio);
    float fGlowLength = ChargeLerp(pClass->mGlowLength, pNext->mGlowLength, fRatio);
    const float fLaserWidth = ChargeLerp(pClass->mLaserWidth, pNext->mLaserWidth, fRatio);

    RedColor color;
    color.b = (unsigned char)(int)(pClass->mGlowColor.b * (1.0f - fRatio) + pNext->mGlowColor.b * fRatio + 0.5f);
    color.g = (unsigned char)(int)(pClass->mGlowColor.g * (1.0f - fRatio) + pNext->mGlowColor.g * fRatio + 0.5f);
    color.r = (unsigned char)(int)(pClass->mGlowColor.r * (1.0f - fRatio) + pNext->mGlowColor.r * fRatio + 0.5f);
    color.a = (unsigned char)(int)(pClass->mGlowColor.a * (1.0f - fRatio) + pNext->mGlowColor.a * fRatio + 0.5f);

    if (pClass->mFadeColorLight)
    {
        const float fElapsed = mLifeElapsed - pClass->mDamageTransitionDelay;
        if (fElapsed > 0.0f)
        {
            float t = 1.0f;
            if (pClass->mDamageTransitionPeriod > 0.0f)
            {
                t = fElapsed / pClass->mDamageTransitionPeriod;
                t = Clamp(t, 0.0f, 1.0f);
            }
            RedColor fadedColor;
            fadedColor.b = (unsigned char)(int)(pClass->mEndGlowColor.b * t + color.b * (1.0f - t) + 0.5f);
            fadedColor.g = (unsigned char)(int)(pClass->mEndGlowColor.g * t + color.g * (1.0f - t) + 0.5f);
            fadedColor.r = (unsigned char)(int)(pClass->mEndGlowColor.r * t + color.r * (1.0f - t) + 0.5f);
            fadedColor.a = (unsigned char)(int)(pClass->mEndGlowColor.a * t + color.a * (1.0f - t) + 0.5f);
            color = fadedColor;
        }
    }

    if (mFadeOutTime < 1.0f)
    {
        color.r = (unsigned char)(int)(color.r * mFadeOutTime);
        color.g = (unsigned char)(int)(color.g * mFadeOutTime);
        color.b = (unsigned char)(int)(color.b * mFadeOutTime);
        color.a = (unsigned char)(int)(color.a * mFadeOutTime);
    }

    float fWidth = (mFadeOutTime * 0.9f + 0.1f) * fLaserWidth;
    fLaserLength = Min(fLaserLength, mGrowLength);
    fGlowLength = Min(fGlowLength, mGrowLength);

    PblVector3 vHead = mPosition;
    PblVector3 vLaserTail = mPosition - vDir * fLaserLength;
    PblVector3 vGlowTail = mPosition - vDir * fGlowLength;
    if (DrawsShifted(uiFlags))
    {
        vHead += DrawShift(vHead);
        vLaserTail += DrawShift(vLaserTail);
        vGlowTail += DrawShift(vGlowTail);
    }

    const float fRadius = (fWidth * 3.0f + mGrowLength) * 2.0f;
    const PblVector3 vExtent(fRadius, fRadius, fRadius);
    RedParticleRenderer::SubmitBounds(vHead - vExtent, vHead + vExtent);

    RedParticleRenderer::TexCoords texCoords;
    texCoords.u0 = 0;
    texCoords.v0 = 0;
    texCoords.u1 = 0xff;
    texCoords.v1 = 0xff;

    if (fLaserLength >= 0.0f)
    {
        RedColor laserColor = mRenderColor;
        laserColor.a = (unsigned char)(int)(mRenderColor.a * mFadeOutTime);
        RedParticleRenderer::SubmitTexture(pClass->mTextureId, BLEND_NORMAL, 0);
        RedParticleRenderer::SubmitParticle(PIT_LASER_START, vHead, laserColor, fWidth, 1.0f,
                                            texCoords, gVectorUnitX, gVectorUnitY);
        RedParticleRenderer::SubmitParticle(PIT_LASER_END, vLaserTail, laserColor, fWidth * 0.5f,
                                            1.0f, texCoords, gVectorUnitX, gVectorUnitY);
    }

    if (fGlowLength >= 0.0f)
    {

        const RedColor glowColor = color * mRenderColor;
        RedParticleRenderer::SubmitTexture(0x716BD81A /* "lightglow" */, BLEND_ADDITIVE, 0);
        fWidth *= 2.0f;
        RedParticleRenderer::SubmitParticle(PIT_LASER_START, vHead, glowColor, fWidth, 1.0f,
                                            texCoords, gVectorUnitX, gVectorUnitY);
        RedParticleRenderer::SubmitParticle(PIT_LASER_END, vGlowTail, glowColor, fWidth * 0.8f,
                                            1.0f, texCoords, gVectorUnitX, gVectorUnitY);
    }
}

// SYNTHETIC: SWBF2 0x00601bd0
// OrdnanceLaserClass::`scalar deleting destructor'

// FUNCTION: SWBF2 0x00601c90
OrdnanceLaserClass::~OrdnanceLaserClass()
{
}
