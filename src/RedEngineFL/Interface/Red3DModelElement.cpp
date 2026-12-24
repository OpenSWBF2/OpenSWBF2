#include "PebbleFL/pc/pcD3dxMath.h"
#include "Red3DModelElement.h"
#include "Red3DModelAnimator.h"

#include <math.h>

#include "Battlefront2/Source/SimCadence.h"
#include "PebbleFL/Common/PblMath.h"
#include "PebbleFL/Common/PblTime.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/RedModel.h"
#include "RedEngineFL/Graphics/RedPose.h"


void __cdecl PblTraceP(const char* Format, ...);

PblPtrSet<256> Red3DModelElement::sAttachHosts;

namespace
{

inline PblQuaternion AxisAngle(const PblVector3& vAxis, float fAngle)
{
    const float fLen2 = vAxis.x * vAxis.x + vAxis.y * vAxis.y + vAxis.z * vAxis.z;
    if ((float)fabs(fLen2 - 1.0) > 0.0001f)
    {
        PblTraceP("axis ( %f, %f, %f ) is not of unit length!\n", vAxis.x, vAxis.y, vAxis.z);
    }

    return PblQuaternion(vAxis, fAngle);
}
}

// FUNCTION: SWBF2 0x006da8d0
Red3DModelElement::Red3DModelElement()
{

    PblMatrix mIdentity;
    mIdentity.Reset();
    m_DrawMatrix = mIdentity;
    m_PosedMatrix = mIdentity;

    m_bAmAttached = false;
    m_bHavePoseMatrix = false;
    m_bLightingEnabled = false;
    m_uiModelHash = 0;
    m_scale = 1.0f;
    m_uiHardpointHash = 0;
    m_AttachedObj = 0;
    m_Model = 0;
    m_OmegaY = 0.0f;
    m_Yaw = 0.0f;
    m_uiSpinStamp = 0;
    m_iSpinFrame = 0;
    m_translation = PblVector3(0.0f, 0.0f, 0.0f);
    m_rotation = AxisAngle(PblVector3(0.0f, 0.0f, 1.0f), 0.0f);
    m_bApplyRotationScale = true;
    mAnimator = 0;
}

// FUNCTION: SWBF2 0x006dab70
void Red3DModelElement::EnsureAnimatorExists()
{
    if (!mAnimator)
    {
        mAnimator = new Red3DModelAnimator;
    }
}

void Red3DModelElement::GetDrawMatrix(const PblMatrix& mContext, PblMatrix& rWorld) const
{
    if (m_bAmAttached && m_bHavePoseMatrix)
    {
        rWorld = m_PosedMatrix * m_DrawMatrix;
        return;
    }

    rWorld = mContext;
    LocalToWorld(rWorld);

    if (m_bApplyRotationScale)
    {
        PblMatrix mLocal(m_rotation, m_translation);
        if (m_OmegaY != 0.0f)
        {
            mLocal.RotateY(m_Yaw * 0.017453292f);
        }
        mLocal.Scale(m_scale);
        rWorld = mLocal * rWorld;
    }
}

// FUNCTION: SWBF2 0x006dabe0
void Red3DModelElement::RenderUsingContext(const PblMatrix& mContext,
                                           const RedColor& color)
{
    if (!FindModel())
    {
        UpdateHotSpot(mContext, 0);
        return;
    }

    unsigned int uiFlags = GetRenderFlags();

    if (m_bAmAttached)
    {
        if (m_bHavePoseMatrix)
        {
            PblMatrix mWorld = m_PosedMatrix * m_DrawMatrix;
            UpdateHotSpot(mWorld, 0);
            RedRenderer::SetClipShiftX(m_fScreenShiftX);
            m_Model->Render(&mWorld, 0, color, uiFlags, 0);
            RedRenderer::SetClipShiftX(0.0f);
        }
        else if (m_pHotSpot)
        {
            m_pHotSpot->ClearContext();
        }
        return;
    }

    RedPose pose;
    RedPose* pPose = 0;
    if (mAnimator)
    {
        pPose = mAnimator->UpdatePose();
    }

    PblMatrix mWorld;
    Red3DModelElement::GetDrawMatrix(mContext, mWorld);

    if (m_bApplyRotationScale && m_OmegaY != 0.0f)
    {
        unsigned __int64 uiNow = PblTime::GetTickCount();
        int iFrame = RedRenderer::GetFrameNumber();
        if (m_uiSpinStamp != 0 && (unsigned int)(iFrame - m_iSpinFrame) <= 1)
        {
            float fSeconds = (float)((double)(uiNow - m_uiSpinStamp) /
                                     (double)PblTime::GetTicksPerSecond());
            float fStep = m_OmegaY * (float)kSimCadenceRate * fSeconds;
            m_Yaw += fStep;
            SimCadence::Note(FRAMESTAT_IFACESPIN, fabsf(fStep), fSeconds);
        }
        m_uiSpinStamp = uiNow;
        m_iSpinFrame = iFrame;
    }

    if (!pPose)
    {
        pPose = &pose;
        pose.Clear();
        pose.BindToSkeleton(0);
    }

    m_Model->SetupPose(*pPose);
    UpdateHotSpot(mWorld, pPose);
    RedRenderer::SetClipShiftX(m_fScreenShiftX);
    m_Model->Render(&mWorld, pPose, color, uiFlags, 0);
    RedRenderer::SetClipShiftX(0.0f);

    if (m_AttachedObj && m_uiHardpointHash)
    {
        const PblMatrix* pHardpoint = pPose->Find(m_uiHardpointHash);
        if (pHardpoint)
        {
            m_AttachedObj->SetPosedMatrix(*pHardpoint);
            m_AttachedObj->SetDrawMatrix(mWorld);
        }
    }
}

// FUNCTION: SWBF2 0x006daee0
void Red3DModelElement::SetDrawMatrix(const PblMatrix& mDraw)
{
    m_DrawMatrix = mDraw;
}

// FUNCTION: SWBF2 0x006daf20
void Red3DModelElement::SetPosedMatrix(const PblMatrix& mPosed)
{
    m_PosedMatrix = mPosed;
    m_bHavePoseMatrix = true;
}

// FUNCTION: SWBF2 0x006da6d0
Red3DModelElement::Red3DModelElement(const char* pcName)
    : Red3DModelElementLite(pcName)
{

    PblMatrix mIdentity;
    mIdentity.Reset();
    m_DrawMatrix = mIdentity;
    m_PosedMatrix = mIdentity;

    m_bAmAttached = false;
    m_bHavePoseMatrix = false;
    m_bLightingEnabled = false;
    m_uiModelHash = 0;
    m_scale = 1.0f;
    m_uiHardpointHash = 0;
    m_AttachedObj = 0;
    m_Model = 0;
    m_OmegaY = 0.0f;
    m_Yaw = 0.0f;
    m_uiSpinStamp = 0;
    m_iSpinFrame = 0;
    m_translation = PblVector3(0.0f, 0.0f, 0.0f);
    m_rotation = AxisAngle(PblVector3(0.0f, 0.0f, 1.0f), 0.0f);
    m_bApplyRotationScale = true;
    mAnimator = 0;
}

// FUNCTION: SWBF2 0x006daad0
Red3DModelElement::~Red3DModelElement()
{
    sAttachHosts.Remove(this);
    if (m_bAmAttached)
    {
        for (int i = 0; i < 256; ++i)
        {
            Red3DModelElement* pHost = (Red3DModelElement*)sAttachHosts.mSlots[i];
            if (pHost && pHost->m_AttachedObj == this)
            {
                pHost->m_AttachedObj = 0;
                pHost->m_uiHardpointHash = 0;
            }
        }
    }
    delete mAnimator;
}

bool Red3DModelElement::AttachModel(Red3DModelElement* pAttached, unsigned int uiHardpointHash)
{
    if (!pAttached || !sAttachHosts.Insert(this))
    {
        return false;
    }
    m_AttachedObj = pAttached;
    m_uiHardpointHash = uiHardpointHash;
    pAttached->m_bAmAttached = true;
    return true;
}


