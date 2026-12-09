#pragma once

#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblRtti.h"

#include <stddef.h>

#include "CollisionObject.h"
#include "Damageable.h"
#include "Factory.h"
#include "FoleyFX.h"
#include "GameSound.h"
#include "GameObject.h"
#include "Thread.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "PebbleFL/Common/PblHandle.h"
#include "PebbleFL/Common/PblList.h"
#include "PebbleFL/Common/PblVector.h"

class ExplosionClass;
class FLEffectClass;
class FLEffectObject;
class GameObject;
class PblFileChunk;
class Weapon;

struct OrdnanceDesc
{
    // FUNCTION: SWBF2 0x005b40e0
    OrdnanceDesc()
        : mPosition(0.0f, 0.0f, 0.0f),
          mDirection(0.0f, 0.0f, 0.0f),
          mStrength(1.0f),
          mOwner(0),
          mDamageOwner(0, 0, 0, 0, 0, 1.0f),
          mTarget(0),
          mBodyID(-1),
          mFireWeapon(0)
    {
    }

    PblVector3 mPosition;
    PblVector3 mDirection;
    float mStrength;
    GameObject* mOwner;
    DamageOwner mDamageOwner;
    GameObject* mTarget;
    int mBodyID;
    Weapon* mFireWeapon;
};
 
 
 

// VTABLE: SWBF2 0x007ac44c
class OrdnanceClass : public Factory<Ordnance, OrdnanceClass, OrdnanceDesc>,
                      public FoleyFXColliderClass,
                      public FoleyFXCollideeClass
{
public:
    virtual ~OrdnanceClass();
    OrdnanceClass(unsigned int uHash);

    OrdnanceClass(OrdnanceClass* pBase, unsigned int uHash);

    static void Read(PblFileChunk& chunk);

    // FUNCTION: SWBF2 0x005f72a0
    // OrdnanceClass::IsRtti
    // FUNCTION: SWBF2 0x005f72c0
    // OrdnanceClass::GetDerivedRtti
    // FUNCTION: SWBF2 0x005f72d0
    // OrdnanceClass::GetDerivedRttiName
    PBL_DECLARE_ROOT_RTTI(OrdnanceClass)
    virtual void SetProperty(unsigned int uProperty, const char* pszValue);
    // FUNCTION: SWBF2 0x005f72e0
    virtual float GetVelocity() const
    {
        return 0.0f;
    }
    // FUNCTION: SWBF2 0x005f72f0
    virtual float GetGravity() const
    {
        return 0.0f;
    }
    // FUNCTION: SWBF2 0x005f7300
    virtual float GetRange() const
    {
        return 0.0f;
    }

    virtual DamageDesc GetDamage(const DamageOwner& owner, float fUnused, float fRatio,
                                 float fElapsed) const;

    DamageDesc GetDamage() const;

    float mStrengthLimit;
    OrdnanceClass* mNextCharge;
    float mLifeSpan;
    float mDamageTransitionDelay;
    float mDamageTransitionPeriod;
    float mDamageFinalDamage;
    float mBonusAmplification;
    RedColor mBonusColor;
    ExplosionClass* mExplosionExpire;
    ExplosionClass* mExplosionImpact;
    FLEffectClass* mImpactExplosionEffect;
    DamageDesc mDamage;
    FLEffectClass* mTrailEffect;
    GameSound mSoundOrdnance;
    GameSound mSoundCollision;
    GameSound mSoundCollisionWater;
    GameSound mSoundCollisionShield;

};
 
 
 
 
 
 
 
 
 
 
 
 
 
 
 
 
 
 

// VTABLE: SWBF2 0x007ac40c Thread
// VTABLE: SWBF2 0x007ac48c PblHandled
class Ordnance : public Thread, public PblHandled, public FoleyFXCollider, public FoleyFXCollidee
{
protected:
    Ordnance(OrdnanceClass* pClass, const OrdnanceDesc& desc);

public:
    virtual ~Ordnance();

    virtual bool Update(float fDeltaTime) = 0;

    // FUNCTION: SWBF2 0x005f71a0
    // Ordnance::IsRtti
    // FUNCTION: SWBF2 0x005f71c0
    // Ordnance::GetDerivedRtti
    // FUNCTION: SWBF2 0x005f71d0
    // Ordnance::GetDerivedRttiName
    PBL_DECLARE_ROOT_RTTI(Ordnance)
    virtual const PblVector3& GetPosition() const;
    virtual const PblVector3& GetOldPosition() const;
    virtual const PblVector3& GetVelocity() const;
    virtual void KillOrdnance();
    virtual bool CheckCollision();
    virtual bool Collide(CollisionObject* pObject, const PblVector3& vPos,
                         const PblVector3& vNormal, int iBodyId);
    virtual void CreateRicochet(const PblVector3& vPos, const PblVector3& vNormal,
                                GameObject* pObject) const;

    GameObject* GetOwner() const;
    DamageDesc GetDamage();
    void AddOrdnanceToCollisionManager();
    static void FiredFromWeapon(Ordnance* pOrdnance);
    PblVector3 DrawShift(const PblVector3& vPoint) const;
    bool DrawsShifted(unsigned int uiFlags) const
    {
        return mDrawWeight > 0.0f && !(uiFlags & 0x340000);
    }

    // SYNTHETIC: SWBF2 0x005f71e0
    // Ordnance::operator delete
    static void operator delete(void* pBlock) { sMemoryPool.Free(pBlock); }

    static void* operator new(size_t uSize) { return sMemoryPool.Allocate(uSize); }

    static void SetupMemoryPool(unsigned int uCount, unsigned int uSize, unsigned int uGrow)
    {
        sMemoryPool.Setup(uCount, uSize, uGrow);
    }
    static void UpdateMemoryPoolSize(unsigned int uSize)
    {
        if (sMemoryPool.GetSize() < uSize)
        {
            sMemoryPool.SetSize(uSize);
        }
    }

    OrdnanceClass* mClass;
    float mRatio;
    unsigned char mCheckStaticCollision;
    unsigned char mDecrementLifeTime;
    float mLifeTime;
    float mLifeElapsed;
    RedColor mRenderColor;
    PblVector3 mPosition;
    PblHandle<GameObject> mOwner;
    DamageOwner mDamageOwner;
    PblList<Ordnance>::Node mCollisionManagerNode;
    PblHandle<FLEffectObject> mTrailEmitterObj;
    GameSoundControllable mSoundOrdnance;
    int mInterpIndex;
    PblVector3 mDrawStart;
    PblVector3 mDrawShift;
    PblVector3 mDrawHead;
    float mDrawFade;
    float mDrawWeight;
    int mDrawSlot;
    bool mDrawDecided;

    static MemoryPool sMemoryPool;
};
 
 
 
 
 
 
 
 
 
 
 

// FUNCTION: SWBF2 0x005f7240
inline GameObject* Ordnance::GetOwner() const
{
    return (GameObject*)mOwner;
}



