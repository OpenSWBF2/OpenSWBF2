#include "Combo.h"
#include "ComboArray.h"

#include <math.h>
#include "PebbleFL/Common/PblCrtTrig.h"
#include <string.h>

#include "PebbleFL/Common/PblConfig.h"
#include "SoldierAnimationBank.h"
#include "SoldierAnimationData.h"
#include "SoldierAnimType.h"
#include "PebbleFL/Common/PblVector.h"
#include "PebbleFL/Common/PblRandom.h"
#include "SoldierAnimatorClass.h"
#include "SoldierAnimation.h"
#include "WeaponMelee.h"
#include "WeaponMelee.h"
#include "Zephyr/Source/ZephyrAnim.h"
#include "Zephyr/Source/ZephyrSkeleton.h"
#include "Zephyr/Source/ZephyrSkeletonShared.h"
#include "Zephyr/Source/ZephyrPoseStatic.h"
#include "Zephyr/Source/ZephyrPoseDyn.h"
#include "PebbleFL/Common/PblBitVector.h"
#include "PebbleFL/Common/PblMatrix.h"
#include <float.h>
#include "PebbleFL/pc/pcD3dxMath.h"

// FUNCTION: SWBF2 0x00475640
const Combo* Combo::ResolveForWeapon(const WeaponMelee* pWeapon,
                                     const ZephyrSkeletonShared* pSkeleton) const
{
    const int eMap = pWeapon->mSoldierAnimationMap;
    if (m_eMap != -1 || m_pSkeleton)
    {
        return 0;
    }
    const unsigned int uiNameHash = Combo::GetNameHashForMap(m_uiNameHash, (SoldierAnimationBank::MAP)eMap);
    const Combo* pFound = Find(uiNameHash);
    if (pFound)
    {
        return pFound;
    }
    if (sMemoryPool.IsFull())
    {
        return 0;
    }
    Combo* pResolved = new Combo(*this);
    pResolved->m_uiNameHash = uiNameHash;
    pResolved->m_pSkeleton = pSkeleton;
    pResolved->m_eMap = eMap;
    if (pResolved->m_aState != m_aState)
    {
        for (unsigned int i = 0; i < pResolved->GetNumStates(); ++i)
        {
            float fDuration = 0.0f;
            float fVelocityZ = 0.0f;
            float fVelocityX = 0.0f;
            if (!pResolved->GetState(i)->IsDuration() ||
                pResolved->GetState(i)->IsVelocityZFromAnim() ||
                pResolved->GetState(i)->IsVelocityXFromAnim())
            {
                const unsigned char uiAnimIndex = pResolved->GetState(i)->GetAnimIndex();
                if (uiAnimIndex < 0xa4)
                {
                    SoldierAnimatorClass* pAnimator = SoldierAnimatorClass::Instance();
                    const SoldierAnimation* pAnim = pAnimator->GetUpperBodyAnimation(
                        (SoldierAnimationBank::MAP)pResolved->m_eMap, uiAnimIndex);
                    if (pAnim)
                    {
                        fDuration = pAnim->GetAnimationLength();
                        fVelocityZ = pAnim->GetVelocityZ();
                        fVelocityX = pAnim->GetVelocityX();
                    }
                }
                if (!pResolved->GetState(i)->IsDuration())
                {
                    pResolved->GetState(i)->SetDuration(fDuration);
                }
                if (pResolved->GetState(i)->IsVelocityZFromAnim())
                {
                    pResolved->GetState(i)->SetVelocityZ(pResolved->GetState(i)->GetVelocityZ() * fVelocityZ, false);
                }
                if (pResolved->GetState(i)->IsVelocityXFromAnim())
                {
                    pResolved->GetState(i)->SetVelocityX(pResolved->GetState(i)->GetVelocityX() * fVelocityX, false);
                }
            }
            if (!((const WeaponMeleeClass*)pWeapon->mClass)->m_uiNumDamageEdges)
            {
                continue;
            }
            for (unsigned int j = 0; j < pResolved->GetState(i)->GetNumAttacks(); ++j)
            {
                State* pState = pResolved->GetState(i);
                if (pState->GetAttack(j)->GetDamageEdge() >=
                    ((const WeaponMeleeClass*)pWeapon->mClass)->m_uiNumDamageEdges)
                {
                    continue;
                }
                unsigned int uiAttach;
                PblVector3 vBegin, vEnd;
                ((const WeaponMeleeClass*)pWeapon->mClass)->GetDamageEdgeRay(pState->GetAttack(j)->GetDamageEdge(), uiAttach, vBegin, vEnd);
                pState->GetAttack(j)->_ResolveDamageData(pResolved, pState, uiAttach, vBegin, vEnd);
            }
        }
    }
    s_ComboTable.Store(pResolved->m_uiNameHash, pResolved);
    return pResolved;
}

// FUNCTION: SWBF2 0x00473840
bool Combo::Deflect::TestDeflect(const PblMatrix& mSoldier, const PblVector3& vFacingDir,
                               const PblVector3& vDir, const PblVector3& vCollisionPoint,
                               unsigned char uiAnimIndexPrev, unsigned char& o_uiAnimIndex) const
{
    const int iMin = m_iDeflectAngleMin;
    const int iMax = m_iDeflectAngleMax;
    if (iMin != iMax)
    {
        const float fSide = -DotProduct(mSoldier.GetXAxis(), vDir);
        const float fFront = -DotProduct(mSoldier.GetZAxis(), vDir);
        const float fAngle = PblCrtAtan2F(fSide, fFront);
        const float fMin = iMin * 0.017453292f;
        const float fMax = iMax * 0.017453292f;
        if (iMin < iMax)
        {
            if (fAngle < fMin || fAngle > fMax)
            {
                return false;
            }
        }
        else if (fAngle <= fMin && fAngle >= fMax)
        {
            return false;
        }
    }
    const float fCosAngle = -DotProduct(vFacingDir, vDir);
    const bool bRight = vDir.z * vFacingDir.x - vFacingDir.z * vDir.x < 0.0f;
        unsigned char all = 0;
    for (unsigned int i = 0; i < m_uiNumDeflectAnimations; ++i)
    {
        all |= m_aDeflectAnim[i].uiDirections;
    }
    if (!all)
    {
        o_uiAnimIndex = uiAnimIndexPrev;
        return true;
    }
    unsigned char mask;
    if (fCosAngle > 0.92387998f)
    {
        mask = DEFLECT_FORWARD;
        if (!(mask & all))
        {
            mask |= bRight ? DEFLECT_RIGHT : DEFLECT_LEFT;
            if (!(mask & all))
            {
                mask |= bRight ? DEFLECT_BACK_RIGHT | DEFLECT_LEFT
                               : DEFLECT_BACK_LEFT | DEFLECT_RIGHT;
                if (!(mask & all))
                {
                    mask = DEFLECT_ALL;
                }
            }
        }
    }
    else if (fCosAngle > 0.38268f)
    {
        mask = bRight ? DEFLECT_RIGHT : DEFLECT_LEFT;
        if (!(mask & all))
        {
            mask |= bRight ? DEFLECT_BACK_RIGHT : DEFLECT_BACK_LEFT;
            if (!(mask & all))
            {
                mask |= DEFLECT_FORWARD;
                if (!(mask & all))
                {
                    mask = DEFLECT_ALL;
                }
            }
        }
    }
    else if (fCosAngle > -0.70710999f)
    {
        mask = bRight ? DEFLECT_BACK_RIGHT : DEFLECT_BACK_LEFT;
        if (!(mask & all))
        {
            mask |= bRight ? DEFLECT_RIGHT : DEFLECT_LEFT;
            if (!(mask & all))
            {
                mask |= DEFLECT_BACK;
                if (!(mask & all))
                {
                    mask = DEFLECT_ALL;
                }
            }
        }
    }
    else
    {
        mask = DEFLECT_BACK;
        if (!(mask & all))
        {
            mask |= bRight ? DEFLECT_BACK_RIGHT : DEFLECT_BACK_LEFT;
            if (!(mask & all))
            {
                mask |= bRight ? DEFLECT_BACK_LEFT | DEFLECT_RIGHT
                               : DEFLECT_BACK_RIGHT | DEFLECT_LEFT;
                if (!(mask & all))
                {
                    mask = DEFLECT_ALL;
                }
            }
        }
    }
    unsigned int matches = 0;
    unsigned int chosen = 0;
    for (unsigned int i = 0; i < m_uiNumDeflectAnimations; ++i)
    {
        if (m_aDeflectAnim[i].uiDirections & mask)
        {
            ++matches;
            chosen = i;
        }
    }
    if (!matches)
    {
        o_uiAnimIndex = uiAnimIndexPrev;
    }
    else if (matches > 1)
    {
        unsigned int pick = (unsigned int)(PblRandom::_Global.GetFloat() * matches);
        for (unsigned int i = 0; i < m_uiNumDeflectAnimations; ++i)
        {
            if (m_aDeflectAnim[i].uiDirections & mask)
            {
                o_uiAnimIndex = m_aDeflectAnim[i].uiAnimIndex;
                if (pick-- == 0)
                {
                    break;
                }
            }
        }
    }
    else
    {
        o_uiAnimIndex = m_aDeflectAnim[chosen].uiAnimIndex;
    }
    return true;
}

// FUNCTION: SWBF2 0x00475d60
Combo::DamageSample* Combo::_AllocDamageSample()
{
    if (DamageSample::sMemoryPool.IsFull())
    {
        return 0;
    }
    return new DamageSample;
}

// FUNCTION: SWBF2 0x00473280
void Combo::Attack::AddDamageSample(float fTime, const PblVector3& vBegin, const PblVector3& vEnd)
{
    if (m_uiNumDamageSamples >= 255)
    {
        Combo::_AllocDamageSample();
        return;
    }
    if (DamageSample::sMemoryPool.IsFull())
    {
        return;
    }
    DamageSample* pSample = ComboArrayAdd(DamageSample::sMemoryPool, m_aDamageSample, m_uiNumDamageSamples);
    if (!pSample)
    {
        return;
    }
    ++m_uiNumDamageSamples;
    pSample->fTime = fTime;
    pSample->vPos = vBegin;
    pSample->vDir = vEnd;
}

// FUNCTION: SWBF2 0x004727a0
bool Combo::Attack::_ResolveDamageData(const Combo* pCombo, const State* pState,
                                       unsigned int uiAttach, const PblVector3& vBegin,
                                       const PblVector3& vEnd)
{
    const float fFrameTime = 1.0f / 30.0f;
    static float fTimeStep = fFrameTime;
    static float fMinTimeStep = fFrameTime / 10.0f;
    const float fMaxMove = 0.5f;
    static float fMaxMoveSq = fMaxMove * fMaxMove;

    const int iJoint = pCombo->m_pSkeleton->GetJointIdxByCrc(uiAttach);
    if (iJoint < 0)
    {
        return false;
    }

    ZephyrSkeleton<32> kSkel;
    ZephyrPoseStatic<32> kPose;
    ZephyrPoseDyn<32> kUpperPose;
    ZephyrPoseDyn<32> kLowerPose;
    kSkel.Open(*pCombo->m_pSkeleton, kPose);
    kPose.Open(kSkel);
    kUpperPose.Open(kSkel);
    kLowerPose.Open(kSkel);

    PblBitVector<32> kUpperMask;
    PblBitVector<32> kLowerMask;
    SoldierAnimatorClass::SetupBodyMasks(pCombo->m_pSkeleton, kUpperMask, kLowerMask);
    bool bLowerAnim = true;
    kUpperMask.SetBit(iJoint);
    kLowerMask.ClearBit(iJoint);

    const SoldierAnimationBank::MAP eMap = (SoldierAnimationBank::MAP)pCombo->m_eMap;
    const unsigned char uiAnimIndex = pState->GetAnimIndex();
    const SoldierAnimation* pUpperAnim =
        SoldierAnimatorClass::Instance()->GetUpperBodyAnimation(eMap, uiAnimIndex);
    const SoldierAnimation* pLowerAnim;
    if (pState->IsAnimatedMove())
    {
        pLowerAnim = SoldierAnimatorClass::Instance()->GetLowerBodyAnimation(eMap, uiAnimIndex);
        if (!pLowerAnim)
        {
            pLowerAnim = SoldierAnimatorClass::Instance()->GetLowerBodyMovementAnimation(
                (SoldierAnimType::MovementAnimation)0, (SoldierAnimType::Posture)0, eMap, false);
            bLowerAnim = false;
        }
    }
    else
    {
        if (kLowerMask.IsBitSet(iJoint))
        {
            return false;
        }
        pLowerAnim = SoldierAnimatorClass::Instance()->GetLowerBodyMovementAnimation(
            (SoldierAnimType::MovementAnimation)0, (SoldierAnimType::Posture)0, eMap, false);
        bLowerAnim = false;
    }

    float fTimeStart = GetDamageTimeStart();
    float fTimeEnd = GetDamageTimeEnd();
    float fDuration = pState->GetDuration();
    bool bTimeEndFromAnim = false;
    if (fDuration > 0.0f)
    {
        if (IsDamageTimeEndFromAnim())
        {
            fTimeEnd = fDuration * fTimeEnd;
        }
        if (fTimeEnd > fDuration)
        {
            fTimeEnd = fDuration;
        }
    }
    else
    {
        fDuration = pUpperAnim->GetAnimationLength();
        if (IsDamageTimeEndFromAnim())
        {
            fTimeEnd = FLT_MAX;
            bTimeEndFromAnim = true;
        }
        else
        {
            if (fTimeEnd > fDuration)
            {
                fTimeEnd = fDuration;
            }
        }
    }
    SetDamageTimeEnd(bTimeEndFromAnim ? 1.0f : fTimeEnd, bTimeEndFromAnim);
    if (IsDamageTimeStartFromAnim())
    {
        fTimeStart = fDuration * fTimeStart;
    }
    if (fTimeStart > fDuration)
    {
        fTimeStart = fDuration;
    }
    SetDamageTimeStart(fTimeStart, false);

    if (fTimeStart > pUpperAnim->GetAnimationLength())
    {
        fTimeStart = pUpperAnim->GetAnimationLength();
    }
    if (fTimeEnd > pUpperAnim->GetAnimationLength())
    {
        fTimeEnd = pUpperAnim->GetAnimationLength();
    }

    kUpperPose.SetAnimation(pUpperAnim->m_pZephyrAnim, 30.0f);
    kUpperPose.SetCurTime(0.0f);
    kUpperPose.Update(fTimeStart);
    kUpperPose.SetLoop(false);
    kUpperPose.SetInterpolate(true);
    kLowerPose.SetAnimation(pLowerAnim->m_pZephyrAnim, 30.0f);
    kLowerPose.SetLoop(false);
    kLowerPose.SetCurTime(0.0f);
    if (bLowerAnim)
    {
        kLowerPose.SetInterpolate(true);
        kLowerPose.Update(fTimeStart);
    }
    else
    {
        kLowerPose.SetInterpolate(false);
    }

    kPose.Set(kUpperPose, kUpperMask, true);
    kPose.Set(kLowerPose, kLowerMask, true);
    kSkel.BuildWorldMatrices(gMatrixIdentity, iJoint);
    const PblMatrix* pJointMatrix = kSkel.GetWorldMatrix(iJoint);
    PblVector3 vPos = pJointMatrix->ApplyTransform(vBegin);
    PblVector3 vDir = pJointMatrix->ApplyRotation(vEnd);
    AddDamageSample(fTimeStart, vPos, vDir);

    float fTime = fTimeStart;
    while (fTime < fTimeEnd)
    {
        float fStep = fTimeStep;
        if (fStep + fTime > fTimeEnd)
        {
            fStep = fTimeEnd - fTime;
        }
        kUpperPose.Update(fStep);
        if (bLowerAnim)
        {
            kLowerPose.Update(fStep);
        }
        kPose.Set(kUpperPose, kUpperMask, true);
        kPose.Set(kLowerPose, kLowerMask, true);
        kSkel.BuildWorldMatrices(gMatrixIdentity, iJoint);
        PblVector3 vNewPos = pJointMatrix->ApplyTransform(vBegin);
        PblVector3 vNewDir = pJointMatrix->ApplyRotation(vEnd);
        float fBaseMoveSq = SquaredLength(vNewPos - vPos);
        float fTipMoveSq = SquaredLength(vNewDir + vNewPos - vPos - vDir);
        while (fBaseMoveSq > fMaxMoveSq || fTipMoveSq > fMaxMoveSq)
        {
            const float fMove = sqrtf(fBaseMoveSq > fTipMoveSq ? fBaseMoveSq : fTipMoveSq);
            const float fNewStep = fStep * 0.5f * 0.9f / fMove;
            if (fMinTimeStep > fNewStep)
            {
                break;
            }
            fStep = fNewStep;
            kUpperPose.SetCurTime(0.0f);
            kUpperPose.Update(fStep + fTime);
            if (bLowerAnim)
            {
                kLowerPose.SetCurTime(0.0f);
                kLowerPose.Update(fStep + fTime);
            }
            kPose.Set(kUpperPose, kUpperMask, true);
            kPose.Set(kLowerPose, kLowerMask, true);
            kSkel.BuildWorldMatrices(gMatrixIdentity, iJoint);
            vNewPos = pJointMatrix->ApplyTransform(vBegin);
            vNewDir = pJointMatrix->ApplyRotation(vEnd);
            fBaseMoveSq = SquaredLength(vNewPos - vPos);
            fTipMoveSq = SquaredLength(vNewDir + vNewPos - vPos - vDir);
        }

        fTime = fStep + fTime;
        AddDamageSample(fTime, vNewPos, vNewDir);
        vPos = vNewPos;
        vDir = vNewDir;
    }
    return true;
}

// FUNCTION: SWBF2 0x00473c20
const Combo::State& Combo::State::operator=(const State& other)
{
    m_uiNameHash = other.m_uiNameHash;
    m_sound = other.m_sound;
    m_aTransition = other.m_aTransition;
    m_aAttack = other.m_aAttack;
    m_pDeflect = other.m_pDeflect;
    m_aAnimatedMoveCondition = other.m_aAnimatedMoveCondition;
    memcpy(m_auiPackedData, other.m_auiPackedData, sizeof(m_auiPackedData));
    m_uiNumAttacks = 0;
    m_aAttack = 0;
    for (unsigned int i = 0; i < other.m_uiNumAttacks; ++i)
    {
        Attack* pAttack = AddAttack();
        if (!pAttack)
        {
            break;
        }
        const Attack& source = other.m_aAttack[i];
        memcpy(pAttack->m_auiPackedData, source.m_auiPackedData, sizeof(pAttack->m_auiPackedData));
        pAttack->m_aDamageSample = source.m_aDamageSample;
    }
    return *this;
}

// FUNCTION: SWBF2 0x00474fd0
const Combo& Combo::operator=(const Combo& other)
{
    m_uiNameHash = other.m_uiNameHash;
    m_eCombo = other.m_eCombo;
    m_eMap = other.m_eMap;
    m_pSkeleton = other.m_pSkeleton;
    memcpy(m_auiOffhandAnimIndex, other.m_auiOffhandAnimIndex, sizeof(m_auiOffhandAnimIndex));
    m_uiThrowAnimIndex = other.m_uiThrowAnimIndex;
    m_uiDeflectButton = other.m_uiDeflectButton;

    bool bDeepCopy = false;
    for (unsigned int i = 0; i < other.GetNumStates() && !bDeepCopy; ++i)
    {
        const State* pState = other.GetState(i);
        bDeepCopy = !pState->IsDuration() || pState->IsVelocityZFromAnim() || pState->IsVelocityXFromAnim();
        if (pState->GetNumAttacks())
        {
            bDeepCopy = true;
        }
    }
    if (bDeepCopy)
    {
        m_uiNumStates = 0;
        m_aState = 0;
        for (unsigned int i = 0; i < other.GetNumStates(); ++i)
        {
            State* pState = AddState(other.GetState(i)->m_uiNameHash);
            if (!pState)
            {
                break;
            }
            *pState = *other.GetState(i);
        }
    }
    else
    {
        m_aState = other.m_aState;
        m_pCatchState = other.m_pCatchState;
        m_pTakeKneeState = other.m_pTakeKneeState;
        m_uiNumStates = other.m_uiNumStates;
    }
    return *this;
}

// FUNCTION: SWBF2 0x00475b20
unsigned int __fastcall Combo::GetNameHashForMap(unsigned int uComboHash, SoldierAnimationBank::MAP eMap)
{
    uComboHash = PblHash(uComboHash, "_");
    uComboHash = PblHash(uComboHash, SoldierAnimationBank::GetBankName(SoldierAnimationBank::GetMapBank(eMap)));
    uComboHash = PblHash(uComboHash, "_");
    return PblHash(uComboHash, SoldierAnimationBank::GetWeaponName(SoldierAnimationBank::GetMapWeapon(eMap)));
}

// FUNCTION: SWBF2 0x00475a10
unsigned char Combo::GetOffhandAnimIndex(int eState) const
{
    switch (eState)
    {
    case 1: return m_auiOffhandAnimIndex[0];
    case 2: return m_auiOffhandAnimIndex[1];
    case 3: return m_auiOffhandAnimIndex[2];
    case 4: return m_auiOffhandAnimIndex[3];
    default: return (unsigned char)-1;
    }
}

// SYNTHETIC: SWBF2 0x00402520
// `dynamic initializer for 'Combo::s_ComboTable''

// GLOBAL: SWBF2 0x01eb9450
PblHashTable<const Combo, 32> Combo::s_ComboTable;

// SYNTHETIC: SWBF2 0x00402540
// `dynamic initializer for 'Combo::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e10
// `dynamic atexit destructor for 'Combo::sMemoryPool''

// GLOBAL: SWBF2 0x01eb9310
// Combo::sMemoryPool
MemoryPool Combo::sMemoryPool("Combo", sizeof(Combo));
// SYNTHETIC: SWBF2 0x00402560
// `dynamic initializer for 'Combo::State::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e20
// `dynamic atexit destructor for 'Combo::State::sMemoryPool''

// GLOBAL: SWBF2 0x01eb95f8
// Combo::State::sMemoryPool
MemoryPool Combo::State::sMemoryPool("Combo::State", sizeof(Combo::State));

// SYNTHETIC: SWBF2 0x00402580
// `dynamic initializer for 'Combo::Transition::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e30
// `dynamic atexit destructor for 'Combo::Transition::sMemoryPool''

// GLOBAL: SWBF2 0x01eb93b0
// Combo::Transition::sMemoryPool
MemoryPool Combo::Transition::sMemoryPool("Combo::Transition", sizeof(Combo::Transition));
// SYNTHETIC: SWBF2 0x004025a0
// `dynamic initializer for 'Combo::Condition::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e40
// `dynamic atexit destructor for 'Combo::Condition::sMemoryPool''

// GLOBAL: SWBF2 0x01eb9400
// Combo::Condition::sMemoryPool
MemoryPool Combo::Condition::sMemoryPool("Combo::Condition", sizeof(Combo::Condition));
// SYNTHETIC: SWBF2 0x004025c0
// `dynamic initializer for 'Combo::Attack::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e50
// `dynamic atexit destructor for 'Combo::Attack::sMemoryPool''

// GLOBAL: SWBF2 0x01eb95a8
// Combo::Attack::sMemoryPool
MemoryPool Combo::Attack::sMemoryPool("Combo::Attack", sizeof(Combo::Attack));
// SYNTHETIC: SWBF2 0x004025e0
// `dynamic initializer for 'Combo::DamageSample::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e60
// `dynamic atexit destructor for 'Combo::DamageSample::sMemoryPool''

// GLOBAL: SWBF2 0x01eb9558
// Combo::DamageSample::sMemoryPool
MemoryPool Combo::DamageSample::sMemoryPool("Combo::DamageSample", sizeof(Combo::DamageSample));
// SYNTHETIC: SWBF2 0x00402600
// `dynamic initializer for 'Combo::Deflect::sMemoryPool''
// SYNTHETIC: SWBF2 0x00766e70
// `dynamic atexit destructor for 'Combo::Deflect::sMemoryPool''

// GLOBAL: SWBF2 0x01eb9360
// Combo::Deflect::sMemoryPool
MemoryPool Combo::Deflect::sMemoryPool("Combo::Deflect", sizeof(Combo::Deflect));
const float Combo::Condition::TIME_SCALE_INV = 100.0f;
// GLOBAL: SWBF2 0x0078e014
const float Combo::Condition::TIME_SCALE = 1.0f / Combo::Condition::TIME_SCALE_INV;
const float Combo::Condition::ENERGY_SCALE_INV = 10.0f;
// GLOBAL: SWBF2 0x0078e008
const float Combo::Condition::ENERGY_SCALE = 1.0f / Combo::Condition::ENERGY_SCALE_INV;
const float Combo::Condition::INPUT_MAG_SCALE_INV = 100.0f;
// GLOBAL: SWBF2 0x0078e004
const float Combo::Condition::INPUT_MAG_SCALE = 1.0f / Combo::Condition::INPUT_MAG_SCALE_INV;
const float Combo::Condition::INPUT_DIR_SCALE_RAD = 0.017453292f;
const float Combo::Condition::VELOCITYY_MAG_SCALE_INV = 4.0f;
// GLOBAL: SWBF2 0x0078e080
const float Combo::Condition::VELOCITYY_MAG_SCALE = 1.0f / Combo::Condition::VELOCITYY_MAG_SCALE_INV;
const float Combo::Condition::VELOCITYY_VAL_SCALE_INV = 2.0f;
// GLOBAL: SWBF2 0x0078e0a4
const float Combo::Condition::VELOCITYY_VAL_SCALE = 1.0f / Combo::Condition::VELOCITYY_VAL_SCALE_INV;
const float Combo::Condition::VELOCITYY_VAL_OFFSET = -16.0f;
const float Combo::Condition::VELOCITYXZ_MAG_SCALE_INV = 100.0f;
// GLOBAL: SWBF2 0x0078e00c
const float Combo::Condition::VELOCITYXZ_MAG_SCALE = 1.0f / Combo::Condition::VELOCITYXZ_MAG_SCALE_INV;
const float Combo::Condition::VELOCITYXZ_DIR_SCALE_RAD = 0.017453292f;

const float Combo::State::TIME_SCALE_INV = 100.0f;
const float Combo::State::ENERGY_RATE_SCALE_INV = 5.0f;
const float Combo::State::INPUT_SCALE_INV = 20.0f;
const float Combo::State::VELOCITY_SCALE_INV = 50.0f;
const float Combo::State::GRAVITY_SCALE_INV = 10.0f;
const float Combo::State::VELOCITYY_SCALE_INV = 10.0f;
const float Combo::State::VELOCITYDELTA_SCALE_INV = 10.0f;

const float Combo::Transition::ENERGY_SCALE_INV = 10.0f;
// GLOBAL: SWBF2 0x0078e07c
const float Combo::Transition::ENERGY_SCALE = 1.0f / Combo::Transition::ENERGY_SCALE_INV;
const float Combo::Attack::WIDTH_SCALE_INV = 100.0f;
const float Combo::Attack::PUSH_SCALE_INV = 10.0f;
const float Combo::Attack::TIME_SCALE_INV = 100.0f;
const float Combo::Attack::LENGTH_SCALE_INV = 100.0f;
const float Combo::Deflect::ENERGY_SCALE_INV = 10.0f;
// GLOBAL: SWBF2 0x0078e094
const float Combo::Deflect::ENERGY_SCALE = 1.0f / Combo::Deflect::ENERGY_SCALE_INV;

static const float ANIM_FRAME_SPEED = 1.0f / 30.0f;

static const unsigned int SCOPE_ID = CHUNK_ID('S', 'C', 'O', 'P');

// FUNCTION: SWBF2 0x00470910
bool IsNextScopeChunk(const PblConfig& config)
{
    return config.m_pChunk->PeekNextChildId() == SCOPE_ID;
}





// FUNCTION: SWBF2 0x00470e00
void Combo::Attack::SetDamage(float fDamage)
{
    int iDamage = (int)fDamage;
    if (iDamage < 0)
    {
        iDamage = 0;
    }
    else if (iDamage > 4095)
    {
        iDamage = 4095;
    }
    m_uiDamage = iDamage;
}

// FUNCTION: SWBF2 0x00470e30
void Combo::Deflect::SetDeflectAngle(float fMin, float fMax)
{
    m_iDeflectAngleMin = (((int)fMin + 179) % 360 + 360) % 360 - 179;
    m_iDeflectAngleMax = (((int)fMax + 179) % 360 + 360) % 360 - 179;
}


// FUNCTION: SWBF2 0x00470f10
void Combo::State::SetSound(const char* pName, float fTime)
{
    m_sound.SetID(pName, true, false);
    int iTime = (int)(fTime * TIME_SCALE_INV);
    if (iTime < 0)
    {
        iTime = 0;
    }
    else if (iTime > SOUND_TIME_MAX)
    {
        iTime = SOUND_TIME_MAX;
    }
    m_uiSoundTime = iTime;
}





// FUNCTION: SWBF2 0x00471150
void Combo::State::SetGravity(float fGravity)
{
    int iGravity = (int)(fGravity * GRAVITY_SCALE_INV);
    if (iGravity < GRAVITY_MIN)
    {
        iGravity = GRAVITY_MIN;
    }
    else if (iGravity > GRAVITY_MAX)
    {
        iGravity = GRAVITY_MAX;
    }
    m_iGravity = iGravity;
}



// FUNCTION: SWBF2 0x00471240
bool Combo::Condition::TestSoldierState(int iState, float fTime) const
{
    if (m_uiSoldierStates && !(m_uiSoldierStates & (1 << iState)))
    {
        return false;
    }
    if (m_uiSoldierStateTimeCnd)
    {
        float fRef = m_uiSoldierStateTimeRef * TIME_SCALE;
        if (m_bSoldierStateTimeLess)
        {
            if (fTime > fRef)
            {
                return false;
            }
        }
        else if (fRef > fTime)
        {
            return false;
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x004712b0
bool Combo::Condition::TestEnergy(float fEnergy) const
{
    if (m_uiEnergyCnd)
    {
        float fRef = m_uiEnergyRef * ENERGY_SCALE;
        if (m_bEnergyLess)
        {
            if (fEnergy > fRef)
            {
                return false;
            }
        }
        else if (fRef > fEnergy)
        {
            return false;
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x00471300
bool Combo::Condition::TestInputThrust(float fThrust, float fStrafe) const
{
    if (m_uiInputMagCnd)
    {
        float fMagSq = fThrust * fThrust + fStrafe * fStrafe;
        float fRef = GetInputMagRef();
        fRef *= fRef;
        if (m_bInputMagLess)
        {
            if (fMagSq > fRef)
            {
                return false;
            }
        }
        else if (fRef > fMagSq)
        {
            return false;
        }
    }
    int iDirMin = m_iInputDirMin;
    int iDirMax = m_iInputDirMax;
    if (iDirMin != iDirMax)
    {
        float fDir = PblCrtAtan2F(fStrafe, fThrust);
        if (iDirMin < iDirMax)
        {
            if (fDir < GetInputDirMinRad())
            {
                return false;
            }
            if (fDir > GetInputDirMaxRad())
            {
                return false;
            }
        }
        else if (fDir <= GetInputDirMinRad() && fDir >= GetInputDirMaxRad())
        {
            return false;
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x00471400
bool Combo::Condition::TestVelocity(float fX, float fY, float fZ) const
{
    if (m_uiVelocityYCnd)
    {
        float fRef;
        if (m_bVelocityYSigned)
        {
            fRef = GetVelocityYRef();
            if (m_bVelocityYLess)
            {
                if (fY > fRef)
                {
                    return false;
                }
            }
            else if (fRef > fY)
            {
                return false;
            }
        }
        else
        {
            fRef = GetVelocityYRef();
            fY *= fY;
            fRef *= fRef;
            if (m_bVelocityYLess)
            {
                if (fY > fRef)
                {
                    return false;
                }
            }
            else if (fRef > fY)
            {
                return false;
            }
        }
    }
    if (m_uiVelocityXZMagCnd)
    {
        float fMagSq = fX * fX + fZ * fZ;
        float fRef = m_uiVelocityXZMagRef * VELOCITYXZ_MAG_SCALE;
        fRef *= fRef;
        if (m_bVelocityXZMagLess)
        {
            if (fMagSq > fRef)
            {
                return false;
            }
        }
        else if (fRef > fMagSq)
        {
            return false;
        }
    }
    int iDirMin = m_iVelocityXZDirMin;
    int iDirMax = m_iVelocityXZDirMax;
    if (iDirMin != iDirMax)
    {
        float fDir = PblCrtAtan2F(fX, fZ);
        if (iDirMin < iDirMax)
        {
            if (fDir < GetVelocityXZDirMinRad())
            {
                return false;
            }
            if (fDir > GetVelocityXZDirMaxRad())
            {
                return false;
            }
        }
        else if (fDir <= GetVelocityXZDirMinRad() && fDir >= GetVelocityXZDirMaxRad())
        {
            return false;
        }
    }
    return true;
}

// FUNCTION: SWBF2 0x00471590
void Combo::Condition::_ReadConfig(PblConfig& config, const char* pszComboName, const char* pszStateName)
{
    while (!config.IsDone())
    {
        if (config.m_pChunk->PeekNextChildId() == SCOPE_ID)
        {
            PblConfig scope(config.ReadNextScope(), true);
            continue;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x3e693899: /* "TimeEnd" */
            if (data.GetNumArgs())
            {
                float fTime = data.GetFloatArg(0);
                bool bFromEnd = false;
                bool bSyncIfOvertime = false;
                for (unsigned int i = 1; i < data.GetNumArgs(); ++i)
                {
                    if (!data.IsStringArg(i))
                    {
                        continue;
                    }
                    switch (PblHash(data.GetStringArg(i)))
                    {
                    case 0x3a7dcd06: /* "SyncIfOvertime" */
                        bSyncIfOvertime = true;
                        break;
                    case 0x7b71324f: /* "Frames" */
                        fTime *= ANIM_FRAME_SPEED;
                        break;
                    case 0xfa9122ba: /* "FromEnd" */
                        bFromEnd = true;
                        break;
                    }
                }
                SetTimeEnd(fTime, bFromEnd, bSyncIfOvertime);
            }
            break;

        case 0x2be29e1f: /* "VelocityYAbs" */
            if (data.GetNumArgs() >= 2 && data.IsStringArg(0) && data.IsFloatArg(1))
            {
                SetVelocityY(data.GetFloatArg(1), false, data.GetStringArg(0)[0] == '<');
            }
            break;

        case 0x29cc5095: /* "Energy" */
            if (data.GetNumArgs() >= 2 && data.IsStringArg(0) && data.IsFloatArg(1))
            {
                SetEnergy(data.GetFloatArg(1), data.GetStringArg(0)[0] == '<');
            }
            break;

        case 0x43b27471: /* "Button" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                BUTTON eButton = BUTTON_NONE;
                BUTTON_ACTION eAction = ACTION_PRESS;
                switch (PblHash(data.GetStringArg(0)))
                {
                case 0x8eab16d9: /* "Fire" */ eButton = BUTTON_FIRE; break;
                case 0xa70c98dd: /* "FireSecondary" */ eButton = BUTTON_FIRE_SECONDARY; break;
                case 0xa73f5c0d: /* "Jump" */ eButton = BUTTON_JUMP; break;
                case 0x76f15155: /* "Sprint" */ eButton = BUTTON_SPRINT; break;
                case 0x4e4fa58b: /* "Crouch" */ eButton = BUTTON_CROUCH; break;
                case 0xed7cdd8c: /* "Reload" */ eButton = BUTTON_RELOAD; break;
                case 0x986b9eb6: /* "FireBoth" */ eButton = BUTTON_FIRE_BOTH; break;
                }
                if (data.GetNumArgs() > 1 && data.IsStringArg(1))
                {
                    switch (PblHash(data.GetStringArg(1)))
                    {
                    case 0xaaf74aa2: /* "Tap" */ eAction = ACTION_TAP; break;
                    case 0xadc649b8: /* "Hold" */ eAction = ACTION_HOLD; break;
                    case 0x389c8f75: /* "HoldRelease" */ eAction = ACTION_HOLD_RELEASE; break;
                    case 0x46d056a1: /* "TapPress" */ eAction = ACTION_TAP_PRESS; break;
                    case 0x486aebad: /* "DoubleTap" */ eAction = ACTION_DOUBLETAP; break;
                    case 0x0c1f28db: /* "TapHold" */ eAction = ACTION_TAP_HOLD; break;
                    case 0x25bef6e8: /* "TapHoldRelease" */ eAction = ACTION_TAP_HOLD_RELEASE; break;
                    case 0x43430b20: /* "Up" */ eAction = ACTION_UP; break;
                    case 0x1036ae7e: /* "Release" */ eAction = ACTION_RELEASE; break;
                    case 0x3db9b915: /* "Down" */ eAction = ACTION_DOWN; break;
                    }
                }
                SetButton(eButton, eAction);
            }
            break;

        case 0xbfd3c98c: /* "ButtonsPressed" */
        case 0x802b3931: /* "ButtonsReleased" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                unsigned int uiButtons = 0;
                for (unsigned int i = 0; i < data.GetNumArgs(); ++i)
                {
                    switch (PblHash(data.GetStringArg(0)))
                    {
                    case 0x8eab16d9: /* "Fire" */ uiButtons |= 0x02; break;
                    case 0x19d9d4a0: /* "!Fire" */ uiButtons &= ~0x02; break;
                    case 0xa70c98dd: /* "FireSecondary" */ uiButtons |= 0x04; break;
                    case 0x01850be2: /* "!FireSecondary" */ uiButtons &= ~0x04; break;
                    case 0xa73f5c0d: /* "Jump" */ uiButtons |= 0x08; break;
                    case 0x2739df58: /* "!Jump" */ uiButtons &= ~0x08; break;
                    case 0x76f15155: /* "Sprint" */ uiButtons |= 0x10; break;
                    case 0x6e55a4e0: /* "!Sprint" */ uiButtons &= ~0x10; break;
                    case 0x4e4fa58b: /* "Crouch" */ uiButtons |= 0x20; break;
                    case 0x4f92add2: /* "!Crouch" */ uiButtons &= ~0x20; break;
                    case 0xed7cdd8c: /* "Reload" */ uiButtons |= 0x40; break;
                    case 0x53a68851: /* "!Reload" */ uiButtons &= ~0x40; break;
                    case 0x2c29f04d: /* "Any" */
                    case 0x13254bc4: /* "All" */ uiButtons |= 0x3f; break;
                    }
                }
                if (data.GetId() == 0xbfd3c98c /* "ButtonsPressed" */)
                {
                    SetInputButtonsPressed(uiButtons);
                }
                else
                {
                    SetInputButtonsReleased(uiButtons);
                }
            }
            break;

        case 0x70a3cdf2: /* "ThrustAngle" */
            if (data.GetNumArgs() >= 2 && data.IsFloatArg(0) && data.IsFloatArg(1))
            {
                SetInputDir(data.GetFloatArg(0), data.GetFloatArg(1));
            }
            break;

        case 0x82a306b7: /* "VelocityXZAngle" */
            if (data.GetNumArgs() >= 2 && data.IsFloatArg(0) && data.IsFloatArg(1))
            {
                SetVelocityXZDir(data.GetFloatArg(0), data.GetFloatArg(1));
            }
            break;

        case 0x8f04cb51: /* "TimeInPosture" */
            if (data.GetNumArgs() >= 2 && data.IsStringArg(0) && data.IsFloatArg(1))
            {
                float fTime = data.GetFloatArg(1);
                if (data.GetNumArgs() >= 3 && data.IsStringArg(2) &&
                    PblHash(data.GetStringArg(2)) == 0x7b71324f /* "Frames" */)
                {
                    fTime *= ANIM_FRAME_SPEED;
                }
                SetSoldierStateTime(fTime, data.GetStringArg(0)[0] == '<');
            }
            break;

        case 0xb7c88a11: /* "VelocityY" */
            if (data.GetNumArgs() >= 2 && data.IsStringArg(0) && data.IsFloatArg(1))
            {
                SetVelocityY(data.GetFloatArg(1), true, data.GetStringArg(0)[0] == '<');
            }
            break;

        case 0xc44b98e8: /* "TimeStart" */
            if (data.GetNumArgs())
            {
                float fTime = data.GetFloatArg(0);
                bool bFromEnd = false;
                for (unsigned int i = 1; i < data.GetNumArgs(); ++i)
                {
                    if (!data.IsStringArg(i))
                    {
                        continue;
                    }
                    switch (PblHash(data.GetStringArg(i)))
                    {
                    case 0x7b71324f: /* "Frames" */
                        fTime *= ANIM_FRAME_SPEED;
                        break;
                    case 0xfa9122ba: /* "FromEnd" */
                        bFromEnd = true;
                        break;
                    }
                }
                SetTimeStart(fTime, bFromEnd);
            }
            break;

        case 0xc1ae1e4c: /* "VelocityXZ" */
            if (data.GetNumArgs() >= 2 && data.IsStringArg(0) && data.IsFloatArg(1))
            {
                SetVelocityXZMag(data.GetFloatArg(1), data.GetStringArg(0)[0] == '<');
            }
            break;

        case 0xc9648178: /* "Break" */
        {
            float fTime = data.GetNumArgs() ? data.GetFloatArg(0) : 0.0f;
            if (data.GetNumArgs() >= 2 && data.IsStringArg(1) &&
                PblHash(data.GetStringArg(1)) == 0x7b71324f /* "Frames" */)
            {
                fTime *= ANIM_FRAME_SPEED;
            }
            SetBreak(fTime);
            break;
        }

        case 0xd0624e33: /* "Thrust" */
            if (data.GetNumArgs() >= 2 && data.IsStringArg(0) && data.IsFloatArg(1))
            {
                SetInputMag(data.GetFloatArg(1), data.GetStringArg(0)[0] == '<');
            }
            break;

        case 0xf0f686cb: /* "Posture" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                unsigned int uiStates = 0;
                for (unsigned int i = 0; i < data.GetNumArgs(); ++i)
                {
                    if (!data.IsStringArg(i))
                    {
                        continue;
                    }
                    switch (PblHash(data.GetStringArg(i)))
                    {
                    case 0x75493323: /* "Stand" */ uiStates |= 0x01; break;
                    case 0xb837312c: /* "!Stand" */ uiStates &= ~0x01; break;
                    case 0x4e4fa58b: /* "Crouch" */ uiStates |= 0x02; break;
                    case 0x4f92add2: /* "!Crouch" */ uiStates &= ~0x02; break;
                    case 0x76f15155: /* "Sprint" */ uiStates |= 0x08; break;
                    case 0x6e55a4e0: /* "!Sprint" */ uiStates &= ~0x08; break;
                    case 0xa73f5c0d: /* "Jump" */ uiStates |= 0x10; break;
                    case 0x2739df58: /* "!Jump" */ uiStates &= ~0x10; break;
                    case 0x16ff3d1e: /* "Roll" */ uiStates |= 0x20; break;
                    case 0xa8bfb92f: /* "!Roll" */ uiStates &= ~0x20; break;
                    case 0xd7e330f4: /* "Jet" */ uiStates |= 0x40; break;
                    case 0x7a24b7d3: /* "!Jet" */ uiStates &= ~0x40; break;
                    case 0x2c29f04d: /* "Any" */
                    case 0x13254bc4: /* "All" */ uiStates |= 0x7f; break;
                    }
                }
                SetSoldierStates(uiStates);
            }
            break;
        }
    }
}

// FUNCTION: SWBF2 0x00472000
void Combo::Transition::_ReadConfig(PblConfig& config, const char* pszComboName, const char* pszStateName)
{
    for (;;)
    {
        while (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
        {
            PblConfig scope(config.ReadNextScope(), true);
        }
        if (config.IsDone())
        {
            break;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x39386e06: /* "If" */
        case 0x5d342984: /* "Or" */
            if (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
            {
                PblConfig scope(config.ReadNextScope(), true);
                Condition* pCondition = AddCondition();
                if (pCondition)
                {
                    pCondition->_ReadConfig(scope, pszComboName, pszStateName);
                }
            }
            break;

        case 0x495b1788: /* "EnergyCost" */
            if (data.GetNumArgs())
            {
                SetEnergyCost(data.GetFloatArg(0));
            }
            break;
        }
    }
}

// FUNCTION: SWBF2 0x00472170
Combo::Condition* Combo::Transition::AddCondition()
{
    if (m_uiNumConditions >= 63)
    {
        return 0;
    }
    Condition* pCondition = ComboArrayAdd(Condition::sMemoryPool, m_aCondition, m_uiNumConditions);
    if (!pCondition)
    {
        return 0;
    }
    pCondition->_Init();
    ++m_uiNumConditions;
    return pCondition;
}

// FUNCTION: SWBF2 0x004721c0
void Combo::Attack::_Init()
{
    memset(m_auiPackedData, 0, sizeof(m_auiPackedData));
    SetDamage();
    SetDamageTimeStart(0.0f, false);
    SetDamageTimeEnd(0.16f, false);
    m_aDamageSample = 0;
    m_uiNumDamageSamples = 0;
    SetDamageLength(1.0f, true);
    SetDamageWidth(1.0f, true);
}

// FUNCTION: SWBF2 0x00472210
void Combo::Attack::_ReadConfig(PblConfig& config, const char* pszStateName)
{
    while (!config.IsDone())
    {
        if (config.IsScopeNext())
        {
            PblConfig scope(config.ReadNextScope(), true);
            continue;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x56f6d83c: /* "Edge" */
            if (data.GetNumArgs())
            {
                SetDamageEdge(data.GetUint32Arg(0));
            }
            break;

        case 0x13fb99f9: /* "DamageTime" */
            if (data.GetNumArgs() >= 2 && data.IsFloatArg(0) && data.IsFloatArg(1))
            {
                float fStart = data.GetFloatArg(0);
                float fEnd = data.GetFloatArg(1);
                if (data.GetNumArgs() > 2)
                {
                    if (data.IsStringArg(2))
                    {
                        switch (PblHash(data.GetStringArg(2)))
                        {
                        case 0x65db4ec0: /* "FromAnim" */
                            if (fStart > 0.0f)
                            {
                                fStart = -fStart;
                            }
                            if (fStart < -1.0f)
                            {
                                fStart = -1.0f;
                            }
                            if (fEnd > 0.0f)
                            {
                                fEnd = -fEnd;
                            }
                            if (fEnd < -1.0f)
                            {
                                fEnd = -1.0f;
                            }
                            break;
                        case 0x66b6cdea: /* "Seconds" */
                            if (fStart < 0.0f)
                            {
                                fStart = 0.0f;
                            }
                            if (fEnd < 0.0f)
                            {
                                fEnd = 0.0f;
                            }
                            break;
                        case 0x7b71324f: /* "Frames" */
                            if (fStart < 0.0f)
                            {
                                fStart = 0.0f;
                            }
                            else
                            {
                                fStart *= ANIM_FRAME_SPEED;
                            }
                            if (fEnd < 0.0f)
                            {
                                fEnd = 0.0f;
                            }
                            else
                            {
                                fEnd *= ANIM_FRAME_SPEED;
                            }
                            break;
                        }
                    }
                }
                else
                {
                    if (fStart < -1.0f)
                    {
                        fStart = -1.0f;
                    }
                    if (fEnd < -1.0f)
                    {
                        fEnd = -1.0f;
                    }
                }
                if (fStart < 0.0f || fEnd < 0.0f)
                {
                    SetDamageTimeStart(-fStart, true);
                    SetDamageTimeEnd(-fEnd, true);
                }
                else
                {
                    SetDamageTimeStart(fStart, false);
                    SetDamageTimeEnd(fEnd, false);
                }
            }
            break;

        case 0x59e94c40: /* "Damage" */
            if (!data.GetNumArgs())
            {
                SetDamage();
            }
            else if (data.IsStringArg(0))
            {
                if (PblHash(data.GetStringArg(0)) == 0x933b5bde /* "Default" */)
                {
                    SetDamage();
                }
            }
            else
            {
                int iDamage = (int)data.GetFloatArg(0);
                if (iDamage < 0)
                {
                    iDamage = 0;
                }
                else if (iDamage > 0xfff)
                {
                    iDamage = 0xfff;
                }
                m_uiDamage = iDamage;
            }
            break;

        case 0x876fffdd: /* "Push" */
            if (data.GetNumArgs())
            {
                SetPushStrength(data.GetFloatArg(0));
            }
            break;

        case 0xc3b311dc: /* "DamageLength" */
        case 0xf081f01b: /* "DamageDistance" */
            if (data.GetNumArgs())
            {
                float fLength = data.GetFloatArg(0);
                bool bFromEdge = false;
                if (data.GetNumArgs() >= 2 && data.IsStringArg(1) &&
                    PblHash(data.GetStringArg(1)) == 0xdda74cac /* "FromEdge" */)
                {
                    bFromEdge = true;
                }
                else if (fLength < 0.0f)
                {
                    fLength = -fLength;
                    bFromEdge = true;
                }
                SetDamageLength(fLength, bFromEdge);
            }
            break;

        case 0xe4b667ac: /* "DamageWidth" */
            if (data.GetNumArgs())
            {
                float fWidth = data.GetFloatArg(0);
                bool bFromEdge = false;
                if (data.GetNumArgs() >= 2 && data.IsStringArg(1) &&
                    PblHash(data.GetStringArg(1)) == 0xdda74cac /* "FromEdge" */)
                {
                    bFromEdge = true;
                }
                else if (fWidth < 0.0f)
                {
                    fWidth = -fWidth;
                    bFromEdge = true;
                }
                SetDamageWidth(fWidth, bFromEdge);
            }
            break;

        case 0xe9869f48: /* "AttackId" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                SetAttackId(PblHash(data.GetStringArg(0)));
            }
            break;
        }
    }
}

// FUNCTION: SWBF2 0x004732e0
void Combo::Deflect::_ReadConfig(PblConfig& config, const Combo& combo, const char* pszStateName)
{
    for (;;)
    {
        while (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
        {
            PblConfig scope(config.ReadNextScope(), true);
        }
        if (config.IsDone())
        {
            break;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x495b1788: /* "EnergyCost" */
            if (data.GetNumArgs())
            {
                SetEnergyCost(data.GetFloatArg(0));
            }
            break;

        case 0xd9ae70ee: /* "DeflectAnimation" */
            if (data.IsStringArg(0))
            {
                const char* pcName = data.GetStringArg(0);
                const char* pcScope = strrchr(pcName, '_');
                SoldierAnimType::Scope eScope = SoldierAnimType::UPPER;
                char acName[32];
                if (pcScope)
                {
                    if (!_stricmp(pcScope, "_lower"))
                    {
                        eScope = SoldierAnimType::LOWER;
                    }
                    else if (_stricmp(pcScope, "_upper"))
                    {
                        pcScope = 0;
                    }
                    if (pcScope)
                    {
                        unsigned int uiLen = pcScope - pcName;
                        if (uiLen > 31)
                        {
                            uiLen = 31;
                        }
                        strncpy(acName, pcName, uiLen);
                        acName[uiLen] = 0;
                        pcName = acName;
                    }
                }
                unsigned int uiHash = PblHash(pcName);
                if (!pcScope)
                {
                    uiHash = PblHash(uiHash, "_upper");
                }

                SoldierAnimationBank::COMBO_ANIMATION eAnimation;
                SoldierAnimationData* pAnimData = SoldierAnimationData::Find(uiHash);
                if (pAnimData)
                {
                    eAnimation = pAnimData->GetComboAnimation();
                    if (eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        SoldierAnimationBank::AddComboAnimation((SoldierAnimationBank::COMBO)combo.m_eCombo,
                                                                eAnimation);
                    }
                    else
                    {
                        pAnimData = 0;
                    }
                }
                else
                {
                    eAnimation = SoldierAnimationBank::AddComboAnimation(
                        (SoldierAnimationBank::COMBO)combo.m_eCombo, pcName);
                    if (eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        pAnimData = SoldierAnimationData::Find(eAnimation, eScope);
                    }
                }

                if (pAnimData)
                {
                    unsigned char uiWeapon = 0;
                    unsigned char uiDirections;
                    if (data.GetNumArgs() >= 2)
                    {
                        uiDirections = 0;
                        for (unsigned int i = 1; i < data.GetNumArgs(); ++i)
                        {
                            if (!data.IsStringArg(i))
                            {
                                continue;
                            }
                            switch (PblHash(data.GetStringArg(i)))
                            {
                            case 0xb45fa81a: /* "Forward" */ uiDirections |= 0x01; break;
                            case 0x936e62b1: /* "!Forward" */ uiDirections &= ~0x01; break;
                            case 0x78e32de5: /* "Right" */ uiDirections |= 0x02; break;
                            case 0xee304d76: /* "!Right" */ uiDirections &= ~0x02; break;
                            case 0x1c73b020: /* "BackRight" */ uiDirections |= 0x04; break;
                            case 0xf6d88fc3: /* "!BackRight" */ uiDirections &= ~0x04; break;
                            case 0x124aec70: /* "Left" */ uiDirections |= 0x08; break;
                            case 0x4daf96fd: /* "!Left" */ uiDirections &= ~0x08; break;
                            case 0xdf68e22f: /* "BackLeft" */ uiDirections |= 0x10; break;
                            case 0x679544ee: /* "!BackLeft" */ uiDirections &= ~0x10; break;
                            case 0x5bb421a2: /* "Back" */ uiDirections |= 0x20; break;
                            case 0xd191b387: /* "!Back" */ uiDirections &= ~0x20; break;
                            case 0x2c29f04d: /* "Any" */
                            case 0x13254bc4: /* "All" */ uiDirections |= 0x3f; break;
                            case 0x18fa636f: /* "Offhand" */ uiWeapon = 1; break;
                            case 0xaf2a6b67: /* "Offhand2" */ uiWeapon = 2; break;
                            case 0xae2a69d4: /* "Offhand3" */ uiWeapon = 3; break;
                            }
                        }
                        if (!uiDirections)
                        {
                            uiDirections = 0x3f;
                        }
                    }
                    else
                    {
                        uiDirections = 0x3f;
                    }
                    AddDeflectAnimation(pAnimData->GetAnimIndex(), uiDirections, uiWeapon);
                }

                if (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    if (pAnimData && eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        const bool bReadFromConfig = pAnimData->m_bReadFromConfig;
                        if (!bReadFromConfig)
                        {
                            pAnimData->ReadConfig(scope, pcName);
                        }
                        if (!pcScope)
                        {
                            SoldierAnimationData* pLower =
                                SoldierAnimationData::Find(eAnimation, SoldierAnimType::LOWER);
                            if (pLower)
                            {
                                const bool bLowerReadFromConfig = pLower->m_bReadFromConfig;
                                if (!bLowerReadFromConfig)
                                {
                                    pLower->ConvertScope(*pAnimData);
                                }
                            }
                        }
                    }
                }
            }
            else if (config.IsScopeNext())
            {
                config.ReadNextScope();
            }
            break;

        case 0xe46f6ff3: /* "DeflectAngle" */
            if (data.GetNumArgs() >= 2 && data.IsFloatArg(0) && data.IsFloatArg(1))
            {
                SetDeflectAngle(data.GetFloatArg(0), data.GetFloatArg(1));
            }
            break;
        }
    }
}

// FUNCTION: SWBF2 0x004737d0
unsigned int Combo::Deflect::AddDeflectAnimation(unsigned char uiAnimIndex, unsigned char uiDirections,
                                                 unsigned char uiWeapon)
{

    if (uiAnimIndex >= 164)
    {
        return 0;
    }
    if (m_uiNumDeflectAnimations >= 15)
    {
        return 0;
    }
    m_aDeflectAnim[m_uiNumDeflectAnimations].uiAnimIndex = uiAnimIndex;
    m_aDeflectAnim[m_uiNumDeflectAnimations].uiDirections = uiDirections;
    m_aDeflectAnim[m_uiNumDeflectAnimations].uiWeapon = uiWeapon;
    return m_uiNumDeflectAnimations++;
}

// FUNCTION: SWBF2 0x00473cd0
void Combo::State::_ReadConfig(PblConfig& config, const Combo& combo, const char* pszComboName)
{
    for (;;)
    {
        while (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
        {
            PblConfig scope(config.ReadNextScope(), true);
        }
        if (config.IsDone())
        {
            break;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x0e0d9594: /* "Sound" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                float fTime = 0.0f;
                if (data.GetNumArgs() >= 2 && data.IsFloatArg(1))
                {
                    fTime = data.GetFloatArg(1);
                    if (data.GetNumArgs() >= 3 && data.IsStringArg(2) &&
                        PblHash(data.GetStringArg(2)) == 0x7b71324f /* "Frames" */)
                    {
                        fTime *= ANIM_FRAME_SPEED;
                    }
                }
                SetSound(data.GetStringArg(0), fTime);
            }
            break;

        case 0x024630ca: /* "PitchFactor" */
            if (data.GetNumArgs())
            {
                SetPitchFactor(data.GetFloatArg(0));
            }
            break;

        case 0x0ec601dc: /* "ThrustFactor" */
            if (data.GetNumArgs())
            {
                SetThrustFactor(data.GetFloatArg(0));
            }
            break;

        case 0xadd895e9: /* "StrafeFactor" */
            if (data.GetNumArgs())
            {
                SetStrafeFactor(data.GetFloatArg(0));
            }
            break;

        case 0x6307b6ad: /* "TurnFactor" */
            if (data.GetNumArgs())
            {
                SetTurnFactor(data.GetFloatArg(0));
            }
            break;

        case 0x11b79e53: /* "EnergyRestoreRate" */
            if (!data.GetNumArgs())
            {
                SetEnergyRestoreRate();
            }
            else
            {
                float fRate = data.GetFloatArg(0);
                bool bFromSoldier = false;
                if (data.GetNumArgs() >= 2 && data.IsStringArg(1) &&
                    PblHash(data.GetStringArg(1)) == 0xa3d53205 /* "FromSoldier" */)
                {
                    bFromSoldier = true;
                }
                SetEnergyRestoreRate(fRate, bFromSoldier);
            }
            break;

        case 0x1baf6514: /* "AlignedToThrust" */
        {
            bool bAligned = true;
            bool bInitial = false;
            if (data.GetNumArgs())
            {
                if (data.IsStringArg(0))
                {
                    if (PblHash(data.GetStringArg(0)) == 0x2b251de3 /* "Initial" */)
                    {
                        bInitial = true;
                    }
                }
                else
                {
                    bAligned = data.GetBoolArg(0);
                }
            }
            SetAlignedToThrust(bAligned, bInitial);
            break;
        }

        case 0x2b43d2e9: /* "AnimatedMove" */
        {
            bool bAnimatedMove = true;
            if (data.GetNumArgs())
            {
                bAnimatedMove = data.GetBoolArg(0);
            }
            SetAnimatedMove(bAnimatedMove);
            if (bAnimatedMove)
            {
                SetVelocityX(1.0f, true);
                SetVelocityZ(1.0f, true);
                m_uiVelocityFromThrust = 0;
                m_uiVelocityFromStrafe = 0;
            }
            if (config.m_pChunk->PeekNextChildId() == SCOPE_ID)
            {
                PblConfig scope(config.ReadNextScope(), true);
                if (bAnimatedMove)
                {
                    _ReadAnimatedMoveScope(scope, pszComboName);
                }
            }
            break;
        }

        case 0x2fa0fd0d: /* "Duration" */
            if (data.GetNumArgs())
            {
                float fDuration = data.GetFloatArg(0);
                if (data.GetNumArgs() > 1)
                {
                    if (data.IsStringArg(1))
                    {
                        switch (PblHash(data.GetStringArg(1)))
                        {
                        case 0x65db4ec0: /* "FromAnim" */
                            fDuration = -1.0f;
                            break;
                        case 0x66b6cdea: /* "Seconds" */
                            if (fDuration < 0.0f)
                            {
                                fDuration = 0.0f;
                            }
                            break;
                        case 0x7b71324f: /* "Frames" */
                            if (fDuration < 0.0f)
                            {
                                fDuration = 0.0f;
                            }
                            else
                            {
                                fDuration *= ANIM_FRAME_SPEED;
                            }
                            break;
                        }
                    }
                }
                else if (fDuration < 0.0f)
                {
                    fDuration = -1.0f;
                }
                SetDuration(fDuration);
            }
            break;

        case 0x4595b8fd: /* "Attack" */
        {
            Attack* pAttack = AddAttack();
            if (!config.IsDone() && IsNextScopeChunk(config))
            {
                PblConfig scope(config.ReadNextScope(), true);
                if (pAttack)
                {
                    pAttack->_ReadConfig(scope, 0);
                }
            }
            break;
        }

        case 0xa62782e2: /* "Transition" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                Transition* pTransition = AddTransition(PblHash(data.GetStringArg(0)));
                if (!config.IsDone() && IsNextScopeChunk(config))
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    if (pTransition)
                    {
                        pTransition->_ReadConfig(scope, pszComboName, 0);
                    }
                }
            }
            else if (!config.IsDone() && IsNextScopeChunk(config))
            {
                config.ReadNextScope();
            }
            break;

        case 0xe1e901c0: /* "Deflect" */
            if (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
            {
                PblConfig scope(config.ReadNextScope(), true);
                Deflect* pDeflect = AddDeflect();
                if (pDeflect)
                {
                    pDeflect->_ReadConfig(scope, combo, 0);
                }
            }
            break;

        case 0x66a4c1b6: /* "TurnOffLightsaber" */
            if (!data.GetNumArgs())
            {
                SetLightsaberOff(true);
            }
            else
            {
                for (unsigned int i = 0; i < data.GetNumArgs(); ++i)
                {
                    if (data.IsFloatArg(i))
                    {
                        SetLightsaberOff(data.GetUint32Arg(i), true);
                    }
                }
            }
            break;

        case 0xa23a54ca: /* "RestartAnimation" */
            SetRestartAnimationOnEnter(true);
            break;

        case 0xd45f29ea: /* "PlayExplosion" */
            SetPlayExplosionOnEnter(true);
            break;

        case 0xd59694f0: /* "MustShowOneFrame" */
            SetMustShowOneFrame(true);
            break;

        case 0xd209ff45: /* "Gravity" */
            if (data.GetNumArgs())
            {
                SetGravity(data.GetFloatArg(0));
            }
            break;

        case 0xae8dc6b3: /* "GravityVelocityTarget" */
            if (data.GetNumArgs())
            {
                float fVelocity = data.GetFloatArg(0);
                bool bImpulse = false;
                bool bZeroGravity = false;
                for (unsigned int i = 1; i < data.GetNumArgs(); ++i)
                {
                    if (!data.IsStringArg(i))
                    {
                        continue;
                    }
                    switch (PblHash(data.GetStringArg(1)))
                    {
                    case 0x4cbb5054: /* "Impulse" */
                        bImpulse = true;
                        break;
                    case 0xf79d3b9b: /* "ZeroGravity" */
                        bZeroGravity = true;
                        break;
                    }
                }
                if (bImpulse)
                {
                    SetVelocityYImpulse(fVelocity, bZeroGravity);
                }
                else
                {
                    SetGravityVelocityYTarget(fVelocity, bZeroGravity);
                }
            }
            break;

        case 0xe145ee5d: /* "Animation" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                const char* pcName = data.GetStringArg(0);
                const char* pcScope = strrchr(pcName, '_');
                SoldierAnimType::Scope eScope = SoldierAnimType::UPPER;
                char acName[32];
                if (pcScope)
                {
                    if (!_stricmp(pcScope, "_lower"))
                    {
                        eScope = SoldierAnimType::LOWER;
                    }
                    else if (_stricmp(pcScope, "_upper"))
                    {
                        pcScope = 0;
                    }
                    if (pcScope)
                    {
                        unsigned int uiLen = pcScope - pcName;
                        if (uiLen > 31)
                        {
                            uiLen = 31;
                        }
                        strncpy(acName, pcName, uiLen);
                        acName[uiLen] = 0;
                        pcName = acName;
                    }
                }
                unsigned int uiHash = PblHash(pcName);
                if (!pcScope)
                {
                    uiHash = PblHash(uiHash, "_upper");
                }

                SoldierAnimationBank::COMBO_ANIMATION eAnimation;
                SoldierAnimationData* pAnimData = SoldierAnimationData::Find(uiHash);
                if (pAnimData)
                {
                    eAnimation = pAnimData->GetComboAnimation();
                    if (eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        SoldierAnimationBank::AddComboAnimation((SoldierAnimationBank::COMBO)combo.m_eCombo,
                                                                eAnimation);
                    }
                    else if (SoldierAnimType::IsWeaponAnimIndex(pAnimData->GetAnimIndex()))
                    {
                        pAnimData = 0;
                    }
                }
                else
                {
                    eAnimation = SoldierAnimationBank::AddComboAnimation(
                        (SoldierAnimationBank::COMBO)combo.m_eCombo, pcName);
                    if (eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        pAnimData = SoldierAnimationData::Find(eAnimation, eScope);
                    }
                }
                unsigned char uiAnimIndex = 0xff;
                if (pAnimData)
                {
                    uiAnimIndex = pAnimData->GetAnimIndex();
                }
                m_uiAnimIndex = uiAnimIndex;

                if (!config.IsDone() && IsNextScopeChunk(config))
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    if (pAnimData && eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        if (!pAnimData->m_bReadFromConfig)
                        {
                            pAnimData->ReadConfig(scope, pcName);
                        }
                        if (!pcScope)
                        {
                            SoldierAnimationData* pLower =
                                SoldierAnimationData::Find(eAnimation, SoldierAnimType::LOWER);
                            if (pLower && !pLower->m_bReadFromConfig)
                            {
                                pLower->ConvertScope(*pAnimData);
                            }
                        }
                    }
                }
            }
            else if (!config.IsDone() && IsNextScopeChunk(config))
            {
                config.ReadNextScope();
            }
            break;

        case 0xf0f686cb: /* "Posture" */
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                unsigned int uiStates = 0;
                for (unsigned int i = 0; i < data.GetNumArgs(); ++i)
                {
                    if (!data.IsStringArg(i))
                    {
                        continue;
                    }
                    switch (PblHash(data.GetStringArg(i)))
                    {
                    case 0x75493323: /* "Stand" */ uiStates |= 0x01; break;
                    case 0xb837312c: /* "!Stand" */ uiStates &= ~0x01; break;
                    case 0x4e4fa58b: /* "Crouch" */ uiStates |= 0x02; break;
                    case 0x4f92add2: /* "!Crouch" */ uiStates &= ~0x02; break;
                    case 0x76f15155: /* "Sprint" */ uiStates |= 0x08; break;
                    case 0x6e55a4e0: /* "!Sprint" */ uiStates &= ~0x08; break;
                    case 0xa73f5c0d: /* "Jump" */ uiStates |= 0x10; break;
                    case 0x2739df58: /* "!Jump" */ uiStates &= ~0x10; break;
                    case 0x16ff3d1e: /* "Roll" */ uiStates |= 0x20; break;
                    case 0xa8bfb92f: /* "!Roll" */ uiStates &= ~0x20; break;
                    case 0xd7e330f4: /* "Jet" */ uiStates |= 0x40; break;
                    case 0x7a24b7d3: /* "!Jet" */ uiStates &= ~0x40; break;
                    case 0x2c29f04d: /* "Any" */
                    case 0x13254bc4: /* "All" */ uiStates |= 0x7f; break;
                    }
                }
                SetSoldierStates(uiStates);
            }
            break;

        case 0xf94f0054: /* "InputLock" */
        {

            unsigned int uiInputLock = 0x7f;
            float fDuration = 0.0f;
            if (data.GetNumArgs())
            {
                unsigned int i = 0;
                if (!data.IsStringArg(0))
                {
                    fDuration = data.GetFloatArg(0);
                    i = 1;
                }
                uiInputLock = 0;
                for (; i < data.GetNumArgs(); ++i)
                {
                    if (!data.IsStringArg(i))
                    {
                        continue;
                    }
                    switch (PblHash(data.GetStringArg(i)))
                    {
                    case 0x7b71324f: /* "Frames" */ fDuration *= ANIM_FRAME_SPEED; break;
                    case 0xd0624e33: /* "Thrust" */ uiInputLock |= 0x01; break;
                    case 0xa37fa49e: /* "!Thrust" */ uiInputLock &= ~0x01; break;
                    case 0x8eab16d9: /* "Fire" */ uiInputLock |= 0x02; break;
                    case 0x19d9d4a0: /* "!Fire" */ uiInputLock &= ~0x02; break;
                    case 0xa70c98dd: /* "FireSecondary" */ uiInputLock |= 0x04; break;
                    case 0x01850be2: /* "!FireSecondary" */ uiInputLock &= ~0x04; break;
                    case 0xa73f5c0d: /* "Jump" */ uiInputLock |= 0x08; break;
                    case 0x2739df58: /* "!Jump" */ uiInputLock &= ~0x08; break;
                    case 0x76f15155: /* "Sprint" */ uiInputLock |= 0x10; break;
                    case 0x6e55a4e0: /* "!Sprint" */ uiInputLock &= ~0x10; break;
                    case 0x4e4fa58b: /* "Crouch" */ uiInputLock |= 0x20; break;
                    case 0x4f92add2: /* "!Crouch" */ uiInputLock &= ~0x20; break;
                    case 0xed7cdd8c: /* "Reload" */ uiInputLock |= 0x40; break;
                    case 0x53a68851: /* "!Reload" */ uiInputLock &= ~0x40; break;
                    case 0x2c29f04d: /* "Any" */
                    case 0x13254bc4: /* "All" */ uiInputLock |= 0x7f; break;
                    }
                }
            }
            SetInputLock(uiInputLock, fDuration);
            break;
        }
        }
    }
}

// FUNCTION: SWBF2 0x00474a60
void Combo::State::_ReadAnimatedMoveScope(PblConfig& config, const char* pszComboName)
{
    for (;;)
    {
        while (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
        {
            PblConfig scope(config.ReadNextScope(), true);
        }
        if (config.IsDone())
        {
            break;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x1aa5cb38: /* "VelocityFromThrust" */
            if (data.GetNumArgs())
            {
                SetVelocityFromThrust(data.GetFloatArg(0));
            }
            break;

        case 0x8a5c043d: /* "VelocityFromStrafe" */
            if (data.GetNumArgs())
            {
                SetVelocityFromStrafe(data.GetFloatArg(0));
            }
            break;

        case 0xb4c88558: /* "VelocityZ" */
            if (data.GetNumArgs())
            {
                float fVelocity = data.GetFloatArg(0);
                bool bFromAnim = false;
                if (data.GetNumArgs() >= 2 && data.IsStringArg(1) &&
                    PblHash(data.GetStringArg(1)) == 0x65db4ec0 /* "FromAnim" */)
                {
                    bFromAnim = true;
                }
                SetVelocityZ(fVelocity, bFromAnim);
            }
            break;

        case 0xb6c8887e: /* "VelocityX" */
            if (data.GetNumArgs())
            {
                float fVelocity = data.GetFloatArg(0);
                bool bFromAnim = false;
                if (data.GetNumArgs() >= 2 && data.IsStringArg(1) &&
                    PblHash(data.GetStringArg(1)) == 0x65db4ec0 /* "FromAnim" */)
                {
                    bFromAnim = true;
                }
                SetVelocityX(fVelocity, bFromAnim);
            }
            break;

        case 0x39386e06: /* "If" */
        case 0x5d342984: /* "Or" */
        case 0xbab5214f: /* "Until" */
            if (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
            {
                PblConfig scope(config.ReadNextScope(), true);
                Condition* pCondition = AddAnimatedMoveCondition();
                if (pCondition)
                {
                    pCondition->_ReadConfig(scope, pszComboName, 0);
                    if (!pCondition->IsBreak())
                    {
                        pCondition->SetBreak(true);
                    }
                }
            }
            break;
        }
    }
}

// FUNCTION: SWBF2 0x00474d80
void Combo::State::_Init(unsigned int uiNameHash)
{
    m_uiNameHash = uiNameHash;
    m_aTransition = 0;
    m_aAttack = 0;
    m_pDeflect = 0;
    m_aAnimatedMoveCondition = 0;
    memset(m_auiPackedData, 0, sizeof(m_auiPackedData));
    m_iGravity = 10;
    SetAnimIndex(ANIMATION_INVALID);
    SetThrustFactor(1.0f);
    SetStrafeFactor(1.0f);
    SetTurnFactor(1.0f);
    SetPitchFactor(1.0f);
    m_iGravityVelocityYTarget = -2048;
    m_bRestartAnimation = 0;
    m_bPlayExplosion = 0;
    SetDuration(-1.0f);
    m_bMustShowOneFrame = 0;
}

// FUNCTION: SWBF2 0x00474df0
Combo::Transition* Combo::State::AddTransition(unsigned int uiTargetState)
{
    for (unsigned int i = 0; i < m_uiNumTransitions; ++i)
    {
        if (m_aTransition[i].m_uiTargetState == uiTargetState)
        {
            return &m_aTransition[i];
        }
    }
    if (m_uiNumTransitions >= 63)
    {
        return 0;
    }
    Transition* pTransition = ComboArrayAdd(Transition::sMemoryPool, m_aTransition, m_uiNumTransitions);
    if (!pTransition)
    {
        return 0;
    }
    pTransition->_Init(uiTargetState);
    ++m_uiNumTransitions;
    return pTransition;
}

// FUNCTION: SWBF2 0x00474e90
Combo::Attack* Combo::State::AddAttack()
{
    if (m_uiNumAttacks >= 15)
    {
        return 0;
    }
    Attack* pAttack = ComboArrayAdd(Attack::sMemoryPool, m_aAttack, m_uiNumAttacks);
    if (!pAttack)
    {
        return 0;
    }
    pAttack->_Init();
    ++m_uiNumAttacks;
    return pAttack;
}

// FUNCTION: SWBF2 0x00474ee0
Combo::Deflect* Combo::State::AddDeflect()
{
    if (m_pDeflect)
    {
        return 0;
    }
    Deflect* pDeflect = _AllocDeflect();
    if (!pDeflect)
    {
        return 0;
    }
    pDeflect->_Init();
    m_pDeflect = pDeflect;
    return pDeflect;
}

// FUNCTION: SWBF2 0x00474f10
Combo::Condition* Combo::State::AddAnimatedMoveCondition()
{
    if (m_uiNumAnimatedMoveConditions >= 63)
    {
        return 0;
    }
    Condition* pCondition = ComboArrayAdd(Condition::sMemoryPool, m_aAnimatedMoveCondition, m_uiNumAnimatedMoveConditions);
    if (!pCondition)
    {
        return 0;
    }
    pCondition->_Init();
    pCondition->SetBreak(true);
    ++m_uiNumAnimatedMoveConditions;
    return pCondition;
}

// FUNCTION: SWBF2 0x00474f80
Combo::Combo()
{
    m_uiNumStates = 0;
    m_uiNameHash = 0;
    m_eCombo = -1;
    m_eMap = -1;
    m_aState = 0;
    m_pCatchState = 0;
    m_pTakeKneeState = 0;
    m_auiOffhandAnimIndex[0] = 0xff;
    m_auiOffhandAnimIndex[1] = 0xff;
    m_auiOffhandAnimIndex[2] = 0xff;
    m_auiOffhandAnimIndex[3] = 0xff;
    m_uiThrowAnimIndex = 0xff;
    m_uiDeflectButton = 0;
}

// FUNCTION: SWBF2 0x00475100
void Combo::ReadConfig(PblConfig& config)
{
    m_uiNameHash = config.GetNameHash();
    m_eCombo = SoldierAnimationBank::AddCombo(m_uiNameHash);
    m_eMap = -1;
    m_pSkeleton = 0;

    State* pIdle = AddState(0xc301cf93 /* "IDLE" */);
    if (!pIdle)
    {
        return;
    }
    pIdle->SetEnergyRestoreRate();

    for (;;)
    {
        while (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
        {
            PblConfig scope(config.ReadNextScope(), true);
        }
        if (config.IsDone())
        {
            break;
        }

        PblConfig::Data data = config.ReadNextData();
        switch (data.GetId())
        {
        case 0x783132f6: /* "State" */
            if (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
            {
                if (data.GetNumArgs() && data.IsStringArg(0))
                {
                    unsigned int uiStateHash = PblHash(data.GetStringArg(0));
                    PblConfig scope(config.ReadNextScope(), true);
                    State* pState = AddState(uiStateHash);
                    if (pState)
                    {
                        pState->_ReadConfig(scope, *this, 0);
                    }
                }
                else
                {
                    config.ReadNextScope();
                }
            }
            break;

        case 0xe145ee5d: /* "Animation" */
        case 0x27d0b9e7: /* "OffhandAnimation" */
        case 0x5dcbeca7: /* "ThrowAnimation" */
        {
            bool bOffhand = data.GetId() == 0x27d0b9e7 /* "OffhandAnimation" */;
            bool bThrow = data.GetId() == 0x5dcbeca7 /* "ThrowAnimation" */;
            if (data.GetNumArgs() && data.IsStringArg(0))
            {
                const char* pcName = data.GetStringArg(0);
                const char* pcScope = strrchr(pcName, '_');
                SoldierAnimType::Scope eScope = SoldierAnimType::UPPER;
                char acName[32];
                if (pcScope)
                {
                    if (!_stricmp(pcScope, "_lower"))
                    {
                        eScope = SoldierAnimType::LOWER;
                    }
                    else if (_stricmp(pcScope, "_upper"))
                    {
                        pcScope = 0;
                    }
                    if (pcScope)
                    {
                        unsigned int uiLen = pcScope - pcName;
                        if (uiLen > 31)
                        {
                            uiLen = 31;
                        }
                        strncpy(acName, pcName, uiLen);
                        acName[uiLen] = 0;
                        pcName = acName;
                    }
                }
                unsigned int uiHash = PblHash(pcName);
                if (!pcScope)
                {
                    uiHash = PblHash(uiHash, "_upper");
                }

                SoldierAnimationBank::COMBO_ANIMATION eAnimation;
                SoldierAnimationData* pAnimData = SoldierAnimationData::Find(uiHash);
                if (pAnimData)
                {
                    eAnimation = pAnimData->GetComboAnimation();
                    if (eAnimation == SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        break;
                    }
                    unsigned int uiIndex = SoldierAnimationBank::AddComboAnimation(
                        (SoldierAnimationBank::COMBO)m_eCombo, eAnimation);
                    if (uiIndex >= SoldierAnimationBank::GetComboNumAnimations((SoldierAnimationBank::COMBO)m_eCombo))
                    {
                        break;
                    }
                }
                else
                {
                    eAnimation = SoldierAnimationBank::AddComboAnimation(
                        (SoldierAnimationBank::COMBO)m_eCombo, pcName);
                    if (eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        pAnimData = SoldierAnimationData::Find(eAnimation, eScope);
                    }
                }

                if (pAnimData)
                {
                    if (bOffhand)
                    {

                        int eState = 1;
                        if (data.GetNumArgs() >= 2 && data.IsStringArg(1))
                        {
                            switch (PblHash(data.GetStringArg(1)))
                            {
                            case 0x825513f1: /* "FIRE2" */ eState = 2; break;
                            case 0xc0ca2371: /* "CHARGE" */ eState = 3; break;
                            case 0xed7cdd8c: /* "Reload" */ eState = 4; break;
                            }
                        }
                        SetOffhandAnimIndex(eState, pAnimData->GetAnimIndex());
                    }
                    else if (bThrow)
                    {
                        SetThrowAnimIndex(pAnimData->GetAnimIndex());
                    }
                }

                if (!config.IsDone() && config.m_pChunk->PeekNextChildId() == SCOPE_ID)
                {
                    PblConfig scope(config.ReadNextScope(), true);
                    if (pAnimData && eAnimation != SoldierAnimationBank::INVALID_COMBO_ANIMATION)
                    {
                        const bool bReadFromConfig = pAnimData->m_bReadFromConfig;
                        if (!bReadFromConfig)
                        {
                            pAnimData->ReadConfig(scope, pcName);
                        }
                        if (!pcScope)
                        {
                            SoldierAnimationData* pLower =
                                SoldierAnimationData::Find(eAnimation, SoldierAnimType::LOWER);
                            if (pLower)
                            {
                                const bool bLowerReadFromConfig = pLower->m_bReadFromConfig;
                                if (!bLowerReadFromConfig)
                                {
                                    pLower->ConvertScope(*pAnimData);
                                }
                            }
                        }
                    }
                }
            }
            else if (config.IsScopeNext())
            {
                config.ReadNextScope();
            }
            break;
        }
        }
    }

    for (unsigned int i = 0; i < m_uiNumStates; ++i)
    {
        for (unsigned int j = 0; j < m_aState[i].m_uiNumTransitions; ++j)
        {
            unsigned int k;
            for (k = 0; k < m_uiNumStates; ++k)
            {
                if (m_aState[k].m_uiNameHash == m_aState[i].m_aTransition[j].m_uiTargetState && k != i)
                {
                    m_aState[i].m_aTransition[j].m_uiTargetState = k;
                    break;
                }
            }
            if (k >= m_uiNumStates)
            {
                m_aState[i].m_aTransition[j].m_uiTargetState = 0;
            }
        }
    }

    s_ComboTable.Store(m_uiNameHash, this);
}

// FUNCTION: SWBF2 0x00475980
void Combo::_PostLoad()
{
    m_uiDeflectButton = _GetDeflectButton();
}

// FUNCTION: SWBF2 0x00475990
unsigned int Combo::_GetDeflectButton() const
{
    unsigned int uiState;
    for (uiState = 0; uiState < m_uiNumStates; ++uiState)
    {
        if (m_aState[uiState].m_pDeflect)
        {
            break;
        }
    }
    if (uiState >= m_uiNumStates || !uiState)
    {
        return 0;
    }

    const State& idle = m_aState[0];
    const Transition* pTransition = 0;
    for (unsigned int i = 0; i < idle.m_uiNumTransitions; ++i)
    {
        pTransition = &idle.m_aTransition[i];
        if (pTransition->m_uiTargetState == uiState)
        {
            break;
        }
    }
    if (!pTransition)
    {
        return 0;
    }
    for (unsigned int i = 0; i < pTransition->m_uiNumConditions; ++i)
    {
        unsigned int uiButton = pTransition->m_aCondition[i].m_uiButton;
        if (uiButton)
        {
            return uiButton;
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00475a60
void Combo::SetOffhandAnimIndex(int eState, unsigned char uiAnimIndex)
{
    switch (eState)
    {
    case 1:
        m_auiOffhandAnimIndex[0] = uiAnimIndex;
    case 2:
        m_auiOffhandAnimIndex[1] = uiAnimIndex;
    case 3:
        m_auiOffhandAnimIndex[2] = uiAnimIndex;
    case 4:
        m_auiOffhandAnimIndex[3] = uiAnimIndex;
        break;
    }
}

// FUNCTION: SWBF2 0x00475aa0
Combo::State* Combo::AddState(unsigned int uiNameHash)
{
    for (unsigned int i = 0; i < m_uiNumStates; ++i)
    {
        if (m_aState[i].m_uiNameHash == uiNameHash)
        {
            return &m_aState[i];
        }
    }
    State* pOld = m_aState;
    const unsigned int uiCount = m_uiNumStates;
    State* pState = ComboArrayAdd(State::sMemoryPool, m_aState, uiCount);
    if (!pState)
    {
        return 0;
    }
    if (uiCount && m_aState != pOld)
    {
        if (m_pCatchState >= pOld && m_pCatchState < pOld + uiCount)
        {
            m_pCatchState = m_aState + (m_pCatchState - pOld);
        }
        if (m_pTakeKneeState >= pOld && m_pTakeKneeState < pOld + uiCount)
        {
            m_pTakeKneeState = m_aState + (m_pTakeKneeState - pOld);
        }
    }
    pState->_Init(uiNameHash);
    if (uiNameHash == 0x8718d358 /* "CATCH_SABRE" */)
    {
        m_pCatchState = pState;
    }
    else if (uiNameHash == 0xd7e2ce48)
    {
        m_pTakeKneeState = pState;
    }
    ++m_uiNumStates;
    return pState;
}

// FUNCTION: SWBF2 0x00475b80
void Combo::Init()
{
    s_ComboTable.Clear();

    sMemoryPool.Setup(0x20, sMemoryPool.mSize, sMemoryPool.mGrow);
    State::sMemoryPool.Setup(0x64, State::sMemoryPool.mSize, State::sMemoryPool.mGrow);
    Transition::sMemoryPool.Setup(0x55, Transition::sMemoryPool.mSize,
                                  Transition::sMemoryPool.mGrow);
    Condition::sMemoryPool.Setup(0x46, Condition::sMemoryPool.mSize,
                                 Condition::sMemoryPool.mGrow);
    Attack::sMemoryPool.Setup(0x78, Attack::sMemoryPool.mSize, Attack::sMemoryPool.mGrow);
    DamageSample::sMemoryPool.Setup(0x4b0, DamageSample::sMemoryPool.mSize,
                                    DamageSample::sMemoryPool.mGrow);
    Deflect::sMemoryPool.Setup(8, Deflect::sMemoryPool.mSize, Deflect::sMemoryPool.mGrow);
}

// FUNCTION: SWBF2 0x00475c50
void Combo::PostLoad()
{
    for (PblHashTable<const Combo, 32>::Itor itor = s_ComboTable.Begin();
         (const Combo*)itor != (const Combo*)s_ComboTable.End(); ++itor)
    {
        const_cast<Combo*>((const Combo*)itor)->_PostLoad();
    }
}

// FUNCTION: SWBF2 0x00475cc0
Combo::State* Combo::_AllocState()
{
    if (State::sMemoryPool.mUsed >= State::sMemoryPool.GetCount())
    {
        return 0;
    }
    return new State;
}

// FUNCTION: SWBF2 0x00475d00
Combo::Transition* Combo::_AllocTransition()
{
    if (Transition::sMemoryPool.mUsed >= Transition::sMemoryPool.GetCount())
    {
        return 0;
    }
    return new Transition;
}

// FUNCTION: SWBF2 0x00475d20
Combo::Condition* Combo::_AllocCondition()
{
    if (Condition::sMemoryPool.mUsed >= Condition::sMemoryPool.GetCount())
    {
        return 0;
    }
    return new Condition;
}

// FUNCTION: SWBF2 0x00475d40
Combo::Attack* Combo::_AllocAttack()
{
    if (Attack::sMemoryPool.mUsed >= Attack::sMemoryPool.GetCount())
    {
        return 0;
    }
    return new Attack;
}

// FUNCTION: SWBF2 0x00475d80
Combo::Deflect* Combo::_AllocDeflect()
{
    if (Deflect::sMemoryPool.mUsed >= Deflect::sMemoryPool.GetCount())
    {
        return 0;
    }
    return new Deflect;
}
