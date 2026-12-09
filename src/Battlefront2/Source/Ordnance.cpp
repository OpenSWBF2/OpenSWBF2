#include "PebbleFL/Common/PblMath.h"
#include <float.h>
#include <math.h>
#include <stdio.h>

#include "Ordnance.h"
#include "BonusManager.h"
#include "Character.h"
#include "PlayerStats.h"
#include "CollisionManager.h"
#include "Controllable.h"
#include "EntityLight.h"
#include "Explosion.h"
#include "FirstPerson.h"
#include "FLEffect.h"
#include "GameLoop.h"
#include "GameObject.h"
#include "NetGame.h"
#include "OdfValue.h"
#include "OrdnanceBeam.h"
#include "OrdnanceFatRay.h"
#include "OrdnanceLaser.h"
#include "OrdnanceMissile.h"
#include "OrdnanceShell.h"
#include "UnitController.h"
#include "VisionManager.h"
#include "WeaponCannon.h"
#include "PebbleFL/Common/PblChunk.h"
#include "PebbleFL/Common/PblFile.h"
#include "PebbleFL/Common/PblTime.h"
#include "RedEngineFL/Application/RedWater.h"
#include "RedEngineFL/Application/Renderable.h"
#include "RedEngineFL/Graphics/RedOmniLight.h"


namespace
{

    inline Controllable* GetControllable(GameObject* pObject)
    {
        typedef Controllable*(__thiscall * GetControllableFn)(GameObject*);
        return pObject->GetControllable();
    }

    void SignalFire(Weapon* pWeapon)
    {
        typedef void(__thiscall * SignalFireFn)(Weapon*);
        pWeapon->SignalFire();
    }
}

// SYNTHETIC: SWBF2 0x004059f0
// `dynamic initializer for 'Ordnance::rttiHashOrdnance''
// Ordnance::rttiHashOrdnance

// GLOBAL: SWBF2 0x01ef2578
// Ordnance::rttiHashOrdnance
PblHash Ordnance::rttiHashOrdnance("Ordnance");
// GLOBAL: SWBF2 0x0078a750
// Ordnance::rttiNameOrdnance
const char Ordnance::rttiNameOrdnance[] = "Ordnance";

// SYNTHETIC: SWBF2 0x00405a00
// `dynamic initializer for 'OrdnanceClass::rttiHashOrdnanceClass''
// OrdnanceClass::rttiHashOrdnanceClass

// GLOBAL: SWBF2 0x01ef2574
// OrdnanceClass::rttiHashOrdnanceClass
PblHash OrdnanceClass::rttiHashOrdnanceClass("OrdnanceClass");
// GLOBAL: SWBF2 0x0078a740
// OrdnanceClass::rttiNameOrdnanceClass
const char OrdnanceClass::rttiNameOrdnanceClass[] = "OrdnanceClass";

// SYNTHETIC: SWBF2 0x004059d0
// `dynamic initializer for 'Ordnance::sMemoryPool''
// SYNTHETIC: SWBF2 0x007691f0
// `dynamic atexit destructor for 'Ordnance::sMemoryPool''

// GLOBAL: SWBF2 0x01ef25c0
// Ordnance::sMemoryPool
MemoryPool Ordnance::sMemoryPool("Ordnance", sizeof(Ordnance));

namespace
{

const int kDrawSlotCount = 64;
const float kDrawRampTime = 0.15f;
const float kDrawMaxStep = 1.0f / 30.0f;

Ordnance* sOrdnanceDrawSlots[kDrawSlotCount];
unsigned __int64 sDrawTick;

class OrdnanceDrawPass : public Renderable
{
public:
    OrdnanceDrawPass() : Renderable(RENDERABLE_PREWORLD) {}

    virtual void Render(unsigned int) const;
    virtual bool IsReflected() { return false; }
};

class OrdnanceLightRestore : public Renderable
{
public:
    OrdnanceLightRestore() : Renderable(RENDERABLE_SCREENEFFECT) {}

    virtual void Render(unsigned int) const;
    virtual bool IsReflected() { return false; }
};

OrdnanceDrawPass sOrdnanceDrawPass;
OrdnanceLightRestore sOrdnanceLightRestore;

bool IsBeam(const Ordnance* pOrdnance)
{
    return OrdnanceBeam::rttiHashOrdnanceBeam == pOrdnance->GetDerivedRtti();
}

bool IsLaser(const Ordnance* pOrdnance)
{
    return OrdnanceLaser::rttiHashOrdnanceLaser == pOrdnance->GetDerivedRtti();
}

bool IsDrawShiftClass(const Ordnance* pOrdnance)
{
    const unsigned int uRtti = pOrdnance->GetDerivedRtti();
    if (!(OrdnanceLaser::rttiHashOrdnanceLaser == uRtti ||
          OrdnanceBullet::rttiHashOrdnanceBullet == uRtti ||
          OrdnanceMissile::rttiHashOrdnanceMissile == uRtti ||
          OrdnanceShell::rttiHashOrdnanceShell == uRtti ||
          OrdnanceFatRay::rttiHashOrdnanceFatRay == uRtti) ||
        pOrdnance->mTrailEmitterObj)
    {
        return false;
    }
    const EntityLight* pLight = ((const OrdnanceBullet*)pOrdnance)->m_pLight;
    if (!pLight)
    {
        return true;
    }
    return pLight->_light->m_eType == RedLight::TYPE_POINT && pLight->_fBeamLength == 0.0f &&
           pLight->_fBeamWidthX == 0.0f && pLight->_fBeamWidthZ == 0.0f &&
           pLight->_LightBeam._fFlareIntensity == 0.0f;
}

bool HasHit(const Ordnance* pOrdnance)
{
    if (((const OrdnanceBullet*)pOrdnance)->mFinalCollisionOnNextUpdate)
    {
        return true;
    }
    return IsLaser(pOrdnance) && ((const OrdnanceLaser*)pOrdnance)->mDeadFlag;
}

void PlaceDrawLight(const Ordnance* pOrdnance, const PblVector3& vShift)
{
    if (IsBeam(pOrdnance))
    {
        return;
    }
    EntityLight* pLight = ((const OrdnanceBullet*)pOrdnance)->m_pLight;
    if (pLight)
    {
        ((RedOmniLight*)pLight->_light)
            ->SetPosition(pLight->m_mWorldMatrix.GetTranslation() + vShift);
    }
}

void ReleaseDrawSlot(Ordnance* pOrdnance)
{
    if (pOrdnance->mDrawSlot >= 0 && sOrdnanceDrawSlots[pOrdnance->mDrawSlot] == pOrdnance)
    {
        sOrdnanceDrawSlots[pOrdnance->mDrawSlot] = 0;
    }
    pOrdnance->mDrawSlot = -1;
    pOrdnance->mDrawWeight = 0.0f;
}

float DrawRampStep()
{
    const unsigned __int64 uNow = PblTime::GetTickCount();
    const unsigned __int64 uRate = PblTime::GetTicksPerSecond();
    float fStep = kDrawMaxStep;
    if (sDrawTick && uRate && uNow >= sDrawTick)
    {
        const float fElapsed = (float)((double)(uNow - sDrawTick) / (double)uRate);
        fStep = fElapsed < kDrawMaxStep ? fElapsed : kDrawMaxStep;
    }
    sDrawTick = uNow;
    return fStep / kDrawRampTime;
}

void UpdateBeamShift(Ordnance* pOrdnance, float fStep)
{
    PblVector3 vShift;
    const bool bView =
        FirstPerson::MuzzleShift(pOrdnance->GetOwner(), pOrdnance->mPosition, vShift);
    if (bView)
    {
        pOrdnance->mDrawShift = vShift;
    }
    if (!pOrdnance->mDrawDecided)
    {
        pOrdnance->mDrawDecided = true;
        pOrdnance->mDrawWeight = bView ? 1.0f : 0.0f;
        return;
    }
    const float fWeight = pOrdnance->mDrawWeight + (bView ? fStep : -fStep);
    pOrdnance->mDrawWeight = fWeight > 1.0f ? 1.0f : (fWeight > 0.0f ? fWeight : 0.0f);
}

void UpdateDrawShift(Ordnance* pOrdnance, float fStep)
{
    if (IsBeam(pOrdnance))
    {
        UpdateBeamShift(pOrdnance, fStep);
        return;
    }
    if (HasHit(pOrdnance))
    {
        PlaceDrawLight(pOrdnance, gVectorZero);
        ReleaseDrawSlot(pOrdnance);
        return;
    }
    const OrdnanceBullet* pBullet = (const OrdnanceBullet*)pOrdnance;
    pOrdnance->mDrawHead = IsLaser(pOrdnance) ? pOrdnance->mPosition : pBullet->DrawHead();
    PblVector3 vShift;
    const bool bView =
        FirstPerson::MuzzleShift(pOrdnance->GetOwner(), pOrdnance->mDrawStart, vShift);
    if (!pOrdnance->mDrawDecided)
    {
        pOrdnance->mDrawDecided = true;
        if (!bView)
        {
            ReleaseDrawSlot(pOrdnance);
            return;
        }
        pOrdnance->mDrawWeight = 1.0f;
    }
    if (bView && pOrdnance->mDrawWeight == 1.0f)
    {
        pOrdnance->mDrawShift = vShift;
    }
    else
    {
        const float fWeight = pOrdnance->mDrawWeight - fStep;
        pOrdnance->mDrawWeight = fWeight > 0.0f ? fWeight : 0.0f;
    }
    PlaceDrawLight(pOrdnance, pOrdnance->DrawShift(pOrdnance->mDrawHead));
    const float fTail = IsLaser(pOrdnance) ? ((const OrdnanceLaser*)pOrdnance)->mMaxLength : 1.0f;
    if (pOrdnance->mDrawWeight > 0.0f &&
        Length(pOrdnance->mDrawHead - pOrdnance->mDrawStart) < pOrdnance->mDrawFade + fTail)
    {
        return;
    }
    ReleaseDrawSlot(pOrdnance);
}

void OrdnanceDrawPass::Render(unsigned int) const
{
    const float fStep = DrawRampStep();
    for (int i = 0; i < kDrawSlotCount; ++i)
    {
        if (sOrdnanceDrawSlots[i])
        {
            UpdateDrawShift(sOrdnanceDrawSlots[i], fStep);
        }
    }
}

void OrdnanceLightRestore::Render(unsigned int) const
{
    for (int i = 0; i < kDrawSlotCount; ++i)
    {
        if (sOrdnanceDrawSlots[i])
        {
            PlaceDrawLight(sOrdnanceDrawSlots[i], gVectorZero);
        }
    }
}
}

// FUNCTION: SWBF2 0x005f7e70
OrdnanceClass::OrdnanceClass(unsigned int uHash)
    : Factory<Ordnance, OrdnanceClass, OrdnanceDesc>(uHash),
      mDamage(DamageOwner(0, 0, 0, 0, 0, 1.0f), 0.0f)
{
    mStrengthLimit = 0.0f;
    mNextCharge = this;
    mLifeSpan = FLT_MAX;
    mDamageTransitionDelay = 0.0f;
    mDamageTransitionPeriod = 0.0f;
    mDamageFinalDamage = -1.0f;
    mBonusAmplification = 0.0f;
    mBonusColor = RedColor::WHITE;
    mExplosionExpire = 0;
    mExplosionImpact = 0;
    mTrailEffect = 0;
    mImpactExplosionEffect = 0;
}







// FUNCTION: SWBF2 0x005f71f0
const PblVector3& Ordnance::GetPosition() const
{
    return mPosition;
}

// FUNCTION: SWBF2 0x005f7200
const PblVector3& Ordnance::GetOldPosition() const
{
    return mPosition;
}

// FUNCTION: SWBF2 0x005f7210
const PblVector3& Ordnance::GetVelocity() const
{
    return gMatrixIdentity.GetTranslation();
}

// FUNCTION: SWBF2 0x005f7220
void Ordnance::KillOrdnance()
{
    if (this)
    {
        delete this;
    }
}

// FUNCTION: SWBF2 0x005f7230
void Ordnance::CreateRicochet(const PblVector3& vPos, const PblVector3& vNormal,
                              GameObject* pObject) const
{
}



// SYNTHETIC: SWBF2 0x005f7270
// Ordnance::`scalar deleting destructor'







// FUNCTION: SWBF2 0x005f7310
DamageDesc OrdnanceClass::GetDamage() const
{
    return mDamage;
}

// FUNCTION: SWBF2 0x005f7370
Ordnance::Ordnance(OrdnanceClass* pClass, const OrdnanceDesc& desc)
    : FoleyFXCollider(pClass),
      FoleyFXCollidee(pClass),
      mDamageOwner(0, 0, 0, 0, 0, 1.0f)
{
    mCheckStaticCollision = true;
    mDecrementLifeTime = true;
    mClass = pClass;
    while (desc.mStrength > mClass->mNextCharge->mStrengthLimit && mClass->mNextCharge != mClass)
    {
        mClass = mClass->mNextCharge;
    }

    const float fLow = mClass->mStrengthLimit;
    if (fLow > desc.mStrength || fLow >= mClass->mNextCharge->mStrengthLimit)
    {
        mRatio = 0.0f;
    }
    else
    {
        mRatio = (desc.mStrength - fLow) / (mClass->mNextCharge->mStrengthLimit - fLow);
    }

    mPosition = desc.mPosition;
    GameObject* pOwner = desc.mOwner;
    mOwner = pOwner;
    mDamageOwner = desc.mDamageOwner;
    mLifeTime = (mClass->mNextCharge->mLifeSpan - mClass->mLifeSpan) * mRatio + mClass->mLifeSpan;
    mLifeElapsed = 0.0f;

    const bool bBuildTrail =
        !NetGame::IsEnabled() || NetGame::IsClient() || (NetGame::IsOneWorld() && NetGame::IsHost());
    if (pClass->mTrailEffect && bBuildTrail)
    {
        mTrailEmitterObj = pClass->mTrailEffect->BuildEffect();
        if (mTrailEmitterObj)
        {
            mTrailEmitterObj->AttachEffectToVector(&mPosition, true);
            mTrailEmitterObj->SetOrientation(desc.mDirection);
        }
    }
    else
    {
        mTrailEmitterObj = 0;
    }

    if (!(NetGame::IsEnabled() && NetGame::IsClient()))
    {
        if (desc.mDamageOwner.mCharacter)
        {
            Character::GetPlayerStats(desc.mDamageOwner.mCharacter).AddShot();
        }
    }

    mSoundOrdnance.Play(&mClass->mSoundOrdnance, 0, 0, true);
    if (desc.mFireWeapon)
    {
        desc.mFireWeapon->SignalFire();
    }

    mInterpIndex = -1;
    mDrawStart = desc.mPosition;
    mDrawShift = gVectorZero;
    mDrawHead = desc.mPosition;
    mDrawFade = 0.0f;
    mDrawWeight = 0.0f;
    mDrawSlot = -1;
    mDrawDecided = false;
    mRenderColor = RedColor::WHITE;
    if (GetOwner() && GetControllable(GetOwner()))
    {
        Character* pCharacter = GetControllable(GetOwner())->mCharacter;
        if (pCharacter &&
            BonusManager::sInstance.IsTeamBonusActive(pCharacter->mTeamNumber, 0xBB03442E /* "team_bonus_advanced_blasters" */))
        {
            mRenderColor = mClass->mBonusColor;
        }
    }
}

// FUNCTION: SWBF2 0x005f7790
Ordnance::~Ordnance()
{
    CollisionManager::RemoveOrdnance(this);
    DeactivateThread();
    if (mTrailEmitterObj)
    {
        mTrailEmitterObj->DetachFromTarget();
        mTrailEmitterObj->DeactivateEffect();
    }
    mSoundOrdnance.Stop(true);
    ReleaseDrawSlot(this);
}

// SYNTHETIC: SWBF2 0x005f8ace
// ??_EOrdnance@@WBI@AEPAXI@Z

void Ordnance::FiredFromWeapon(Ordnance* pOrdnance)
{
    if (!pOrdnance || pOrdnance->mDrawSlot >= 0)
    {
        return;
    }
    GameObject* pOwner = pOrdnance->GetOwner();
    if (IsBeam(pOrdnance))
    {
        if (!FirstPerson::IsViewOwner(pOwner))
        {
            return;
        }
    }
    else
    {
        Controllable* pControllable = pOwner ? GetControllable(pOwner) : 0;
        if (!pControllable || !IsDrawShiftClass(pOrdnance) || !FirstPerson::DrawsMuzzle(pOwner))
        {
            return;
        }
        const PblVector3 vAim = pControllable->mTargetInfo.mAimPoint - pOrdnance->mDrawStart;
        const float fAim = Length(vAim) * 0.5f;
        const float fSpeed = Length(((const OrdnanceBullet*)pOrdnance)->mVelocity);
        const float fMax = Min(fSpeed * 0.5f, 30.0f);
        const float fFade = fAim < fMax ? fAim : fMax;
        pOrdnance->mDrawFade = fFade > 1.0f ? fFade : 1.0f;
    }
    if (!sOrdnanceDrawPass.IsActive())
    {
        for (int i = 0; i < kDrawSlotCount; ++i)
        {
            sOrdnanceDrawSlots[i] = 0;
        }
        sOrdnanceDrawPass.Activate(0);
        sOrdnanceLightRestore.Activate(0);
    }
    for (int i = 0; i < kDrawSlotCount; ++i)
    {
        if (!sOrdnanceDrawSlots[i])
        {
            sOrdnanceDrawSlots[i] = pOrdnance;
            pOrdnance->mDrawSlot = i;
            return;
        }
    }
}

PblVector3 Ordnance::DrawShift(const PblVector3& vPoint) const
{
    const float fGone = Length(vPoint - mDrawStart) / mDrawFade;
    if (!(fGone < 1.0f))
    {
        return gVectorZero;
    }
    return mDrawShift * ((1.0f - fGone * fGone * (3.0f - 2.0f * fGone)) * mDrawWeight);
}

// FUNCTION: SWBF2 0x005f7880
void Ordnance::AddOrdnanceToCollisionManager()
{
    CollisionManager::AddOrdnance(this);
}

// FUNCTION: SWBF2 0x005f7890
bool Ordnance::Collide(CollisionObject* pObject, const PblVector3& vPos,
                       const PblVector3& vNormal, int iBodyId)
{
    const CollisionObjectType eType = (CollisionObjectType)pObject->GetObjectData(0);
    if (eType == COLL_LEAFPATCH)
    {
        return false;
    }

    mPosition = vPos;

    if (mClass->mExplosionImpact)
    {
        GameObject* pHitObject = pObject->GetGameObject();
        PblVector3 vExplosionPos = mPosition + vNormal * 0.2f;
        mClass->mExplosionImpact->CreateExplosion(vExplosionPos, mDamageOwner, false,
                                                  pHitObject ? pHitObject->GetCollisionType() : eType);
    }

    if (mClass->mImpactExplosionEffect)
    {
        FLEffectObject* pEffect = mClass->mImpactExplosionEffect->BuildEffect();
        if (pEffect)
        {
            PblVector3 vEffectPos = mPosition + vNormal * 0.2f;
            pEffect->AttachEffectToVector(&vEffectPos, false);
        }
    }

    GameObject* pOwner = GetOwner();
    if (GetOwner())
    {
        UnitController* pOwnerController = pOwner ? UnitControllerPtr(GetControllable(pOwner)) : 0;
        if (eType == COLL_SOFT && mLifeElapsed < 0.4f)
        {
            GameObject* pVictim = pObject->GetGameObject();
            UnitController* pVictimController = pVictim ? UnitControllerPtr(GetControllable(pVictim)) : 0;
            if (pOwner && pVictim)
            {
                if (pOwnerController)
                {
                    VisionManager::AddFakeRayhitResult(pOwnerController, pVictim);
                }
                if (pVictimController)
                {
                    VisionManager::AddFakeRayhitResult(pVictimController, pOwner);
                }
            }
        }
        if (pOwnerController)
        {
            const PblVector3& vVelocity = GetVelocity();
            const float fX = vVelocity.x * mLifeElapsed;
            const float fY = vVelocity.y * mLifeElapsed;
            const float fZ = vVelocity.z * mLifeElapsed;
            const float fDistSq = fY * fY + fX * fX + fZ * fZ;
            if (eType != COLL_SOFT && fDistSq > 0.0f)
            {
                pOwnerController->SetLastShotDist(fDistSq);
            }
        }
    }

    if (eType == COLL_SHIELD && mClass->mSoundCollisionShield.GetProperties())
    {
        mClass->mSoundCollisionShield.Play(&mPosition, 0, false, true);
    }
    else
    {
        if (eType == COLL_WATER)
        {
            mClass->mSoundCollisionWater.Play(&mPosition, 0, false, true);
        }
        float fWaterHeight;
        RedWater::GetWaterHeight(mPosition, fWaterHeight);
        if (mPosition.y > fWaterHeight)
        {
            mClass->mSoundCollision.Play(&mPosition, 0, false, true);
        }
    }

    CollisionCallback((CollisionObjectType)pObject->GetObjectData(0), pObject, &vPos);
    pObject->FoleyFXCollider::CollisionCallback(COLL_ORDNANCE, this, &vPos);
    return true;
}

// FUNCTION: SWBF2 0x005f7bd0
bool Ordnance::Update(float fDeltaTime)
{
    mSoundOrdnance.Update(&mClass->mSoundOrdnance, &mPosition, &GetVelocity());
    if (mDecrementLifeTime)
    {
        mLifeTime -= fDeltaTime;
        if (mLifeTime <= 0.0f)
        {
            if (mClass->mExplosionExpire)
            {
                mClass->mExplosionExpire->CreateExplosion(mPosition, mDamageOwner, false, COLL_UNKNOWN);
            }
            mSoundOrdnance.Stop(true);
            return false;
        }
    }
    mLifeElapsed += fDeltaTime;
    if (mPosition.y < -2000.0f)
    {
        return false;
    }
    return true;
}

// FUNCTION: SWBF2 0x005f7c70
DamageDesc Ordnance::GetDamage()
{
    return mClass->GetDamage(mDamageOwner, 0.0f, mRatio, mLifeElapsed);
}

// FUNCTION: SWBF2 0x005f7cb0
bool Ordnance::CheckCollision()
{
    const PblVector3 vStart = GetOldPosition();
    const PblVector3& vEnd = GetPosition();
    const PblVector3 vDelta = vEnd - vStart;
    const float fDist = PblMath::Sqrt(vDelta.y * vDelta.y + vDelta.x * vDelta.x + vDelta.z * vDelta.z);
    if (fDist > 0.0f)
    {
        const float fInv = 1.0f / fDist;
        const PblVector3 vDir = vDelta * fInv;

        CollisionObject* pHitObject = 0;
        PblVector3 vNormal;
        const GameObject* pIgnore = GetOwner();
        const float fHit = CollisionManager::RayHit(vStart, vDir, fDist, pHitObject, &vNormal, &pIgnore, 1,
                                                    mCheckStaticCollision ? 0x13BE : 0x132E, true);
        if (fHit < 1.0f)
        {
            return !Collide(pHitObject, vDir * (fHit * fDist) + vStart, vNormal,
                            CollisionManager::GetLastRayHitBodyId());
        }
    }
    return true;
}

// SYNTHETIC: SWBF2 0x005f7fb0
// OrdnanceClass::`scalar deleting destructor'

// FUNCTION: SWBF2 0x005f7fe0
OrdnanceClass::OrdnanceClass(OrdnanceClass* pBase, unsigned int uHash)
    : Factory<Ordnance, OrdnanceClass, OrdnanceDesc>(pBase, uHash),
      mDamage(DamageOwner(0, 0, 0, 0, 0, 1.0f), 0.0f)
{
    mStrengthLimit = pBase->mStrengthLimit;
    mNextCharge = this;
    mLifeSpan = pBase->mLifeSpan;
    mDamageTransitionDelay = pBase->mDamageTransitionDelay;
    mDamageTransitionPeriod = pBase->mDamageTransitionPeriod;
    mDamageFinalDamage = pBase->mDamageFinalDamage;
    mBonusAmplification = pBase->mBonusAmplification;
    mBonusColor = pBase->mBonusColor;
    mExplosionExpire = pBase->mExplosionExpire;
    mExplosionImpact = pBase->mExplosionImpact;
    mDamage = pBase->mDamage;
    mTrailEffect = pBase->mTrailEffect;
    mImpactExplosionEffect = pBase->mImpactExplosionEffect;
    mSoundOrdnance = pBase->mSoundOrdnance;
    mSoundCollision = pBase->mSoundCollision;
}

// FUNCTION: SWBF2 0x005f8180
OrdnanceClass::~OrdnanceClass()
{
}

// FUNCTION: SWBF2 0x005f81c0
DamageDesc OrdnanceClass::GetDamage(const DamageOwner& owner, float fUnused, float fRatio,
                                    float fElapsed) const
{
    DamageDesc damage = GetDamage();
    damage.mDamageOwner = owner;

    if (fRatio > 0.0f)
    {
        damage.mBaseValue = (mNextCharge->mDamage.mBaseValue - damage.mBaseValue) * fRatio + damage.mBaseValue;
        for (int i = 0; i < 8; ++i)
        {
            damage.mHealthScale[i] = (mNextCharge->mDamage.mHealthScale[i] - damage.mHealthScale[i]) * fRatio + damage.mHealthScale[i];
        }
        damage.mShieldScale = (mNextCharge->mDamage.mShieldScale - damage.mShieldScale) * fRatio + damage.mShieldScale;
    }

    const float fTime = fElapsed - mDamageTransitionDelay;
    if (fTime > 0.0f)
    {
        float fT = 1.0f;
        if (mDamageTransitionPeriod > 0.0f)
        {
            const float fScaled = fTime / mDamageTransitionPeriod;
            if (fScaled < 0.0f)
            {
                fT = 0.0f;
            }
            else if (!(fScaled > 1.0f))
            {
                fT = fScaled;
            }
        }
        float fFinal = mDamageFinalDamage;
        if (fFinal < 0.0f)
        {
            fFinal = damage.mBaseValue;
        }
        damage.mBaseValue = (fFinal - damage.mBaseValue) * fT + damage.mBaseValue;
    }

    if (BonusManager::sInstance.IsTeamBonusActive(owner.mTeam, 0xBB03442E /* "team_bonus_advanced_blasters" */))
    {
        damage.mBaseValue = mBonusAmplification * damage.mBaseValue + damage.mBaseValue;
    }
    return damage;
}

// FUNCTION: SWBF2 0x005f83c0
void OrdnanceClass::Read(PblFileChunk& chunk)
{
    typedef Factory<Ordnance, OrdnanceClass, OrdnanceDesc> OrdnanceFactory;
    char acBuffer[128];
    OrdnanceClass* pClass = 0;

    while (!chunk.IsDone())
    {
        PblFileChunk child = chunk.ReadNextChild();
        switch (child._iId)
        {
        case CHUNK_ID('T', 'Y', 'P', 'E'):
        {
            const unsigned int uType = PblHash(child.ReadString(acBuffer, sizeof(acBuffer)));
            OrdnanceClass* pExisting = 0;
            for (PblList<OrdnanceFactory>::Itor it(OrdnanceFactory::sList.GetFirst()); it; ++it)
            {
                if (it->mId == uType)
                {
                    pExisting = (OrdnanceClass*)(&*it);
                    break;
                }
            }
            if (pExisting)
            {
                return;
            }
            pClass = pClass->Derive(uType);
            break;
        }
        case CHUNK_ID('B', 'A', 'S', 'E'):
        {
            const unsigned int uBase = PblHash(child.ReadString(acBuffer, sizeof(acBuffer)));
            OrdnanceClass* pBase = 0;
            for (PblList<OrdnanceFactory>::Itor it(OrdnanceFactory::sList.GetFirst()); it; ++it)
            {
                if (it->mId == uBase)
                {
                    pBase = (OrdnanceClass*)(&*it);
                    break;
                }
            }
            pClass = pBase;
            break;
        }
        case CHUNK_ID('P', 'R', 'O', 'P'):
        {
            const unsigned int uProperty = child._pFile->Read32();
            char* pcValue = child.ReadString(acBuffer, sizeof(acBuffer));
            OdfValue::Sanitize(uProperty, pcValue);
            pClass->SetProperty(uProperty, pcValue);
            if (pClass != pClass->mNextCharge)
            {
                pClass = pClass->mNextCharge;
            }
            break;
        }
        }
    }
}

// FUNCTION: SWBF2 0x005f8540
void OrdnanceClass::SetProperty(unsigned int uProperty, const char* pszValue)
{
    switch (uProperty)
    {
    case 0x8316F444: /* "NextCharge" */
        mNextCharge = Derive(mId);
        if (mNextCharge)
        {
            sscanf(pszValue, "%f", &mNextCharge->mStrengthLimit);
        }
        break;
    case 0x7C7C544B: /* "LifeSpan" */
        sscanf(pszValue, "%f", &mLifeSpan);
        break;
    case 0x338A07CD: /* "DroidScale" */
        sscanf(pszValue, "%f", &mDamage.mHealthScale[2]);
        break;
    case 0x21DE3FAB: /* "BonusColor" */
    {
        int r, g, b, a;
        sscanf(pszValue, "%i %i %i %i", &r, &g, &b, &a);
        RedColor color;
        color.b = (unsigned char)b;
        color.g = (unsigned char)g;
        color.r = (unsigned char)r;
        color.a = (unsigned char)a;
        mBonusColor = color;
        break;
    }
    case 0x02168F61: /* "BuildingScale" */
    {
        float fScale;
        sscanf(pszValue, "%f", &fScale);
        mDamage.mHealthScale[4] = fScale;
        mDamage.mHealthScale[5] = fScale;
        mDamage.mHealthScale[6] = fScale;
        break;
    }
    case 0x0BB94602: /* "PersonScale" */
        sscanf(pszValue, "%f", &mDamage.mHealthScale[0]);
        break;
    case 0x02BB1FE0: /* "Explosion" */
    case 0x61A8BB12: /* "ExplosionImpact" */
    case 0x9B30E763: /* "ExplosionName" */
        if (*pszValue)
        {
            mExplosionImpact = ExplosionClass::Find(PblHash(pszValue));
        }
        else
        {
            mExplosionImpact = 0;
        }
        break;
    case 0x2297E47D: /* "CollisionWaterSound" */
        mSoundCollisionWater.SetID(pszValue, false, false);
        break;
    case 0x2E51081F: /* "ExplosionExpire" */
        if (*pszValue)
        {
            mExplosionExpire = ExplosionClass::Find(PblHash(pszValue));
        }
        else
        {
            mExplosionExpire = 0;
        }
        break;
    case 0x6CCDC5EF: /* "VehicleScale" */
        sscanf(pszValue, "%f", &mDamage.mHealthScale[3]);
        break;
    case 0x756BCB2D: /* "CollisionShieldSound" */
        mSoundCollisionShield.SetID(pszValue, false, false);
        break;
    case 0x47D0E794: /* "MaxDamage" */
    case 0x59E94C40: /* "Damage" */
        sscanf(pszValue, "%f", &mDamage.mBaseValue);
        break;
    case 0xD0545C72: /* "ShieldScale" */
        sscanf(pszValue, "%f", &mDamage.mShieldScale);
        break;
    case 0xC28F0C96: /* "CollisionSound" */
        mSoundCollision.SetID(pszValue, false, false);
        break;
    case 0xC37970CF: /* "HealthScale" */
    {
        float fScale;
        sscanf(pszValue, "%f", &fScale);
        mDamage.mHealthScale[0] = fScale;
        mDamage.mHealthScale[1] = fScale;
        mDamage.mHealthScale[2] = fScale;
        break;
    }
    case 0xCCF9BE5C: /* "OrdnanceSound" */
        mSoundOrdnance.SetID(pszValue, false, false);
        break;
    case 0xD4E84271: /* "ExplosionEffect" */
        if (*pszValue)
        {
            mImpactExplosionEffect = FLEffect::Get(PblHash(pszValue));
        }
        else
        {
            mImpactExplosionEffect = 0;
        }
        break;
    case 0xEE08D1BA: /* "DamageTransitionPeriod" */
        sscanf(pszValue, "%f", &mDamageTransitionPeriod);
        break;
    case 0xA74561B2: /* "DamageTransitionDelay" */
        sscanf(pszValue, "%f", &mDamageTransitionDelay);
        break;
    case 0x9AA17A49: /* "AnimalScale" */
        sscanf(pszValue, "%f", &mDamage.mHealthScale[1]);
        break;
    case 0xA0BB60CE: /* "ArmorScale" */
    {
        float fScale;
        sscanf(pszValue, "%f", &fScale);
        mDamage.mHealthScale[3] = fScale;
        mDamage.mHealthScale[4] = fScale;
        mDamage.mHealthScale[5] = fScale;
        mDamage.mHealthScale[6] = fScale;
        break;
    }
    case 0x97481656: /* "BonusAmplification" */
        sscanf(pszValue, "%f", &mBonusAmplification);
        break;
    case 0x7E71E2C6: /* "TrailEffect" */
        if (*pszValue)
        {
            mTrailEffect = FLEffect::Get(PblHash(pszValue));
        }
        else
        {
            mTrailEffect = 0;
        }
        break;
    case 0x955F71E9: /* "DamageFinalDamage" */
        sscanf(pszValue, "%f", &mDamageFinalDamage);
        break;
    default:
        if (!FoleyFXColliderClass::SetProperty(uProperty, pszValue))
        {
            FoleyFXCollideeClass::SetProperty(uProperty, pszValue);
        }
        break;
    }
}

// TEMPLATE: SWBF2 0x005f89c0
// Factory<Ordnance,OrdnanceClass,OrdnanceDesc>::Factory<Ordnance,OrdnanceClass,OrdnanceDesc>
template Factory<Ordnance, OrdnanceClass, OrdnanceDesc>::Factory(OrdnanceClass*, unsigned int);

// SYNTHETIC: SWBF2 0x005f8a80
// Factory<Ordnance,OrdnanceClass,OrdnanceDesc>::`scalar deleting destructor'

// SYNTHETIC: SWBF2 0x005fa200
// OrdnanceBeamClass::`scalar deleting destructor'
