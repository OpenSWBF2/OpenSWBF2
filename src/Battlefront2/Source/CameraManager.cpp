#include "PebbleFL/pc/pcD3dxMath.h"
#include <string.h>
#include "PebbleFL/Common/PblCrtTrig.h"
#include "CameraManager.h"
#include "ChaseCamera.h"
#include "DeathCamera.h"
#include "FreeCamera.h"
#include "MapCamera.h"
#include "NetGame.h"
#include "Character.h"
#include "CollisionObject.h"
#include "Controllable.h"
#include "GameObject.h"
#include "RumbleRegion.h"
#include "ScopeDisplay.h"
#include "Team.h"
#include "Trackable.h"
#include "Tracker.h"
#include "TriggerSoundRegion.h"
#include "PebbleFL/Common/PblRandom.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"

#include <math.h>
#include "SoundFL/source/sndenginebase.h"
#include "SoundFL/source/sndglobals.h"
#include "SoundFL/source/sndspace.h"
#include "SoundFL/source/win/sndlistener.h"
#include "SoundFL/source/win/sndengine.h"
#include "PebbleFL/Common/PblMath.h"

// GLOBAL: SWBF2 0x007b27e0
// __xmm@3f0000003f8000000000000000000000
// GLOBAL: SWBF2 0x007b27f0
// __xmm@3f0000003f8000003f00000000000000
// GLOBAL: SWBF2 0x007b2850
// __xmm@3f8000003f8000000000000000000000

namespace FLRenderer
{
unsigned int AddView(const RedViewport& rViewport, RedCamera* pCamera);
void RemoveView(unsigned int uiView);
void SetSceneEnable(unsigned int uiView, bool bEnable);
}

class PblMatrix;
extern PblMatrix gMatrixIdentity;


extern bool netFrameLock;

float GetDefaultFOV();

extern bool gCentreSpeakerEnhancement;

typedef const PblVector3& (__fastcall *ObjectVelocityFn)(GameObject* pThis, void*);
typedef Controllable* (__fastcall *ObjectControllableFn)(GameObject* pThis, void*);
static CollisionObject* GetObjectCollision(GameObject* pObject)
{
    return (CollisionObject*)pObject;
}

// SYNTHETIC: SWBF2 0x00402370
// `dynamic initializer for 'cameraInterpolator''
// SYNTHETIC: SWBF2 0x00766dc0
// `dynamic atexit destructor for 'cameraInterpolator''

// GLOBAL: SWBF2 0x01eb0fd0
// cameraInterpolator
CameraInterpolator cameraInterpolator[1];

// GLOBAL: SWBF2 0x01e30324
CameraManager* CameraManager::sInstance;

struct ViewFovState
{
    bool bSet;
    CameraFovKind eKind;
    float fClassFov;
    float fZoom;
    bool bLogged;
    unsigned int uiSlider;
    float fAspect;
    float fTanW;
    float fTanH;
    float fHeldFov;
    bool bModel;
    float fCamW;
    float fCamH;
    float fModelW;
    float fModelH;
};

static ViewFovState sViewFov[2];

static const char* const sFovKindNames[] = { "base", "shot", "chase", "free", "map", "death" };

static void ResetViewFovState()
{
    memset(sViewFov, 0, sizeof(sViewFov));
    for (unsigned int i = 0; i < sizeof(sViewFov) / sizeof(sViewFov[0]); ++i)
    {
        sViewFov[i].fHeldFov = GetDefaultFOV();
    }
}

static float GetOwnedViewAspect()
{
    return RedRenderer::GetScreenAspectRatio()
           * ((float)FLRenderer::GetViewHeight(0) * (float)RedInterfaceScreen::GetScreenWidth())
           / ((float)FLRenderer::GetViewWidth(0) * (float)RedInterfaceScreen::GetScreenHeight());
}

// FUNCTION: SWBF2 0x0044e650
void CameraManager::Create(int iNumCameras)
{
    sInstance = new CameraManager;
    sInstance->SetNumCameras(iNumCameras);
}

// FUNCTION: SWBF2 0x0044e6f0
CameraManager::CameraManager()
{

    m_iNumCam = 0;
    mRedCamera[0] = new RedCamera;
    mRedCamera[0]->SetMatrix(gMatrixIdentity);
    ResetViewFovState();
    ApplyViewFov(mRedCamera[0], 0, CAMERA_FOV_BASE, GetDefaultFOV(), 1.0f, 0.0f, true);

    mChaseCamera[0] = new ChaseCamera(this, 0);
    mFreeCamera[0] = new FreeCamera(this, 0);
    mMapCamera[0] = new MapCamera(this, 0);
    mDeathCamera[0] = new DeathCamera(this, 0);
    mCurGameCamera[0] = mChaseCamera[0];

    mListener[0] = Snd::EngineBase::GetFreeListener();
    mListener[0]->Enable(true);
    mListener[0]->SetPositionOrientation(&Snd::Globals::smNullVector, &Snd::Globals::smFrontVector,
                                         &Snd::Globals::smUpVector, 0);
    mListener[0]->SetSpace(&Snd::Space::smDefaultSpace);
    m_hView[0] = (unsigned int)-1;
    mTrackDistance[0] = 1.0f;
    mListener[0]->Enable(true);

    mNumShots = 0;
    memset(mShotRotation, 0, sizeof(mShotRotation));
    memset(mShotPosition, 0, sizeof(mShotPosition));

    RedRenderer::SetCamera(mRedCamera[0]);

    if (NetGame::IsEnabled() && NetGame::IsOneWorld() && NetGame::IsHost())
    {
        ActivateThread(-99, PER_TURN);
        if (!netFrameLock)
        {
            cameraInterpolator[0].CreateClient();
        }
    }
    else
    {
        ActivateThread(1, PER_FRAME);
    }

    mUpdatedCameraId = 0;
}

// FUNCTION: SWBF2 0x0044eac0
void CameraManager::SetNumCameras(unsigned int uiNumCameras)
{
    if (uiNumCameras == m_iNumCam)
    {
        return;
    }

    mListener[0]->Enable(false);
    if (m_hView[0] != (unsigned int)-1)
    {
        FLRenderer::RemoveView(m_hView[0]);
    }
    m_hView[0] = (unsigned int)-1;

    m_iNumCam = uiNumCameras;
    for (unsigned int i = 0; i < m_iNumCam; i++)
    {
        mListener[i]->Enable(true);
    }

    switch (m_iNumCam)
    {
    case 1:
    {
        RedViewport full = { 0.0f, 0.0f, 1.0f, 1.0f };
        ApplyViewFov(mRedCamera[0], 0, CAMERA_FOV_BASE, GetDefaultFOV(), 1.0f, 0.0f, true);
        m_hView[0] = FLRenderer::AddView(full, mRedCamera[0]);
        FLRenderer::SetSceneEnable(m_hView[0], false);
        break;
    }
    case 2:
    {
        RedViewport top = { 0.0f, 0.0f, 1.0f, 0.5f };
        RedViewport bottom = { 0.0f, 0.5f, 1.0f, 0.5f };
        ApplyViewFov(mRedCamera[0], 0, CAMERA_FOV_BASE, GetDefaultFOV(), 1.0f, 0.0f, true);
        m_hView[0] = FLRenderer::AddView(top, mRedCamera[0]);
        FLRenderer::SetSceneEnable(m_hView[0], false);
        ApplyViewFov(mRedCamera[1], 1, CAMERA_FOV_BASE, GetDefaultFOV(), 1.0f, 0.0f, true);
        m_hView[1] = FLRenderer::AddView(bottom, mRedCamera[1]);
        FLRenderer::SetSceneEnable(m_hView[1], false);
        break;
    }
    }
}

void CameraManager::ApplyViewFov(RedCamera* pCamera, unsigned int uiView, CameraFovKind eKind, float fClassFov,
                                 float fZoom, float fLerp, bool bPlanes)
{
    const bool bOwned = eKind == CAMERA_FOV_CHASE || eKind == CAMERA_FOV_FREE || eKind == CAMERA_FOV_MAP ||
                        eKind == CAMERA_FOV_DEATH;
    const bool bSlider = eKind == CAMERA_FOV_CHASE || eKind == CAMERA_FOV_FREE || eKind == CAMERA_FOV_DEATH;

    float fAspect;
    if (bOwned)
    {
        fAspect = GetOwnedViewAspect();
    }
    else
    {
        fAspect = RedRenderer::GetScreenAspectRatio();
        if (m_iNumCam == 2)
        {
            fAspect *= 0.5f;
        }
    }

    float fTanW = PblCrtTanF(fClassFov * 0.5f);
    float fModelTanW = fTanW;
    unsigned int uiSlider = 0;
    float fScale = 1.0f;
    if (bSlider)
    {
        uiSlider = DisplayCfg::gDisplay.uiFov;
        fScale = PblCrtTanF((float)uiSlider * 0.0087266462f) / PblCrtTanF(48.0f * 0.0087266462f);
        fTanW *= fScale;
    }
    if (m_iNumCam == 1 && (bOwned || fAspect < 0.75f))
    {
        fTanW *= 0.75f / fAspect;
        fModelTanW *= 0.75f / fAspect;
    }
    const float fTanCap = PblCrtTanF(1.0471976f);
    int iCapped = 0;
    if (fTanW > fTanCap)
    {
        fTanW = fTanCap;
        iCapped = 1;
    }
    if (fModelTanW > fTanCap)
    {
        fModelTanW = fTanCap;
    }
    const float fTanH = fTanW * fAspect;
    const float fModelTanH = fModelTanW * fAspect;

    const float fPrevW = pCamera->_fUnzoomedTanHalfFOVWidth;
    const float fPrevH = pCamera->_fUnzoomedTanHalfFOVHeight;
    float fPrevModelW = fPrevW;
    float fPrevModelH = fPrevH;
    const bool bView = uiView < sizeof(sViewFov) / sizeof(sViewFov[0]);
    if (bView && sViewFov[uiView].bModel && sViewFov[uiView].fCamW == fPrevW &&
        sViewFov[uiView].fCamH == fPrevH)
    {
        fPrevModelW = sViewFov[uiView].fModelW;
        fPrevModelH = sViewFov[uiView].fModelH;
    }

    float fNewW = fTanW;
    float fNewH = fTanH;
    float fModelW = fModelTanW;
    float fModelH = fModelTanH;
    if (fLerp > 0.0f)
    {
        fNewW = (fPrevW - fTanW) * fLerp + fTanW;
        fNewH = (fPrevH - fTanH) * fLerp + fTanH;
        fModelW = (fPrevModelW - fModelTanW) * fLerp + fModelTanW;
        fModelH = (fPrevModelH - fModelTanH) * fLerp + fModelTanH;
    }
    if (fScale == 1.0f && fLerp < 1.0f && fNewW == fPrevW && fNewH == fPrevH)
    {
        fModelW = fNewW;
        fModelH = fNewH;
    }
    if (bPlanes)
    {
        pCamera->SetPerspectiveTangents(0.7f, 120.0f, fNewW, fNewH);
    }
    else
    {
        pCamera->SetFOVTangents(fNewW, fNewH);
    }

    if (!bView)
    {
        return;
    }
    ViewFovState& rState = sViewFov[uiView];
    rState.bModel = true;
    rState.fCamW = fNewW;
    rState.fCamH = fNewH;
    rState.fModelW = fModelW;
    rState.fModelH = fModelH;
    FLRenderer::SetFirstPersonTangents(pCamera, fNewW, fNewH, fModelW, fModelH);
    if (eKind == CAMERA_FOV_BASE || eKind == CAMERA_FOV_CHASE)
    {
        rState.fHeldFov = fClassFov;
    }
    if (rState.bLogged && rState.eKind == eKind && rState.fClassFov == fClassFov && rState.fZoom == fZoom &&
        rState.uiSlider == uiSlider && rState.fAspect == fAspect && rState.fTanW == fTanW && rState.fTanH == fTanH)
    {
        return;
    }
    rState.bSet = true;
    rState.eKind = eKind;
    rState.fClassFov = fClassFov;
    rState.fZoom = fZoom;
    rState.bLogged = true;
    rState.uiSlider = uiSlider;
    rState.fAspect = fAspect;
    rState.fTanW = fTanW;
    rState.fTanH = fTanH;
    LOG(LogRender, Inform,
        "Camera fov view=%u kind=%s class=%.2f zoom=%.3f slider=%u scale=%.6f aspect=%.6f h=%.2f v=%.2f "
        "tanw=%.9g tanh=%.9g capped=%d",
        uiView, sFovKindNames[eKind], fClassFov * 57.29578f, fZoom, uiSlider, fScale, fAspect,
        2.0f * PblCrtAtanF(fTanW) * 57.29578f, 2.0f * PblCrtAtanF(fTanH) * 57.29578f, fTanW, fTanH, iCapped);
}

float CameraManager::GetHeldFov(unsigned int uiView) const
{
    if (uiView >= sizeof(sViewFov) / sizeof(sViewFov[0]))
    {
        return GetDefaultFOV();
    }
    return sViewFov[uiView].fHeldFov;
}

void CameraManager::RefreshAspect()
{
    unsigned int uiCount = sizeof(mRedCamera) / sizeof(mRedCamera[0]);
    for (unsigned int i = 0; i < m_iNumCam && i < uiCount; i++)
    {
        const ViewFovState& rState = sViewFov[i];
        if (rState.bSet)
        {
            ApplyViewFov(mRedCamera[i], i, rState.eKind, rState.fClassFov, rState.fZoom, 0.0f, true);
        }
        else
        {
            ApplyViewFov(mRedCamera[i], i, CAMERA_FOV_BASE, GetDefaultFOV(), 1.0f, 0.0f, true);
        }
    }
}

// SYNTHETIC: SWBF2 0x0044e500
// CameraInterpolator::`scalar deleting destructor'

// FUNCTION: SWBF2 0x0044e6c0
void CameraManager::CreateClient()
{
    sInstance->DeactivateThread();
    sInstance->ActivateThread(-99, PER_LOCAL_TURN);
    cameraInterpolator[0].CreateClient();
}

// SYNTHETIC: SWBF2 0x0044e9d0
// CameraManager::`scalar deleting destructor'

// FUNCTION: SWBF2 0x0044ea00
CameraManager::~CameraManager()
{
    DeactivateThread();
    delete mRedCamera[0];
    delete mChaseCamera[0];
    delete mDeathCamera[0];
    delete mFreeCamera[0];
    delete mMapCamera[0];
    mListener[0]->Enable(false);
}

// FUNCTION: SWBF2 0x0044ec90
void CameraManager::EnableScene(bool bEnable)
{
    for (unsigned int i = 0; i < m_iNumCam; i++)
    {
        FLRenderer::SetSceneEnable(m_hView[i], bEnable);
    }
}

// FUNCTION: SWBF2 0x0044ecc0
void CameraManager::SetChaseCameraRandomShot(int iCam)
{

    // GLOBAL: SWBF2 0x01faa454

    static unsigned int sLastChaseShot;

    if (mNumShots == 0)
    {
        return;
    }

    unsigned int uiShot;
    if (mNumShots > 2)
    {
        uiShot = PblRandom::GetGlobalInt() % mNumShots;
    }
    else
    {
        uiShot = (sLastChaseShot + 1) % mNumShots;
    }
    if (mNumShots > 2)
    {
        if (uiShot == sLastChaseShot)
        {
            for (int i = 0; i < 16; i++)
            {
                if (uiShot != sLastChaseShot)
                {
                    break;
                }
                uiShot = PblRandom::GetGlobalInt() % mNumShots;
            }
        }
        if (uiShot == sLastChaseShot)
        {
            uiShot = (sLastChaseShot + 1) % mNumShots;
        }
    }

    ChaseCamera* pCamera = mChaseCamera[iCam];
    D3DXQUATERNION qUnit;
    PblMatrix mRot;
    D3DXMatrixRotationQuaternion(reinterpret_cast<D3DXMATRIX*>(&mRot), D3DXQuaternionNormalize(&qUnit, reinterpret_cast<const D3DXQUATERNION*>(&mShotRotation[uiShot])));
    mRot.m[3][0] = pCamera->mMatrix.m[3][0];
    mRot.m[3][1] = pCamera->mMatrix.m[3][1];
    mRot.m[3][2] = pCamera->mMatrix.m[3][2];
    mRot.m[3][3] = 1.0f;
    pCamera->mMatrix = mRot;
    sLastChaseShot = uiShot;
    mChaseCamera[iCam]->mMatrix.SetTranslation(mShotPosition[uiShot]);
}

// FUNCTION: SWBF2 0x0044ef30
void CameraManager::SetChaseCameraShot(int iCam, int iShot)
{
    if (mNumShots == 0)
    {
        return;
    }

    if (iShot > (int)mNumShots - 1)
    {
        iShot = mNumShots - 1;
    }

    SetChaseCameraRotation(mShotRotation[iShot], iCam);
    mChaseCamera[iCam]->mMatrix.SetTranslation(mShotPosition[iShot]);
}

// FUNCTION: SWBF2 0x0044ef90
void CameraManager::QuickSetupCameras()
{
    for (mUpdatedCameraId = 0; mUpdatedCameraId < m_iNumCam; mUpdatedCameraId++)
    {
        mCurGameCamera[mUpdatedCameraId]->SetupCamera(mRedCamera[mUpdatedCameraId], 0.0f);
    }
    mUpdatedCameraId = 0;
}

// FUNCTION: SWBF2 0x0044efd0
bool CameraManager::Update(float fDeltaTime)
{
    if (NetGame::IsLateTurn())
    {
        return true;
    }

    if (!mCurGameCamera)
    {
        if (NetGame::IsEnabled() && NetGame::IsLocalTurn())
        {
            for (mUpdatedCameraId = 0; mUpdatedCameraId < m_iNumCam; mUpdatedCameraId++)
            {
                cameraInterpolator[mUpdatedCameraId].SetNext(0, mRedCamera[mUpdatedCameraId]);
            }
        }
        mUpdatedCameraId = 0;
        return true;
    }

    RumbleRegionManager::Update(fDeltaTime);

    for (mUpdatedCameraId = 0; mUpdatedCameraId < m_iNumCam; mUpdatedCameraId++)
    {
        const bool bScope = ScopeDisplay::Instance(mUpdatedCameraId) &&
                            ScopeDisplay::Instance(mUpdatedCameraId)->IsActive();

        mCurGameCamera[mUpdatedCameraId]->Update(fDeltaTime);
        mCurGameCamera[mUpdatedCameraId]->SetupCamera(mRedCamera[mUpdatedCameraId], fDeltaTime);
        mCurGameCamera[mUpdatedCameraId]->SetupIconVisibility(mUpdatedCameraId);

        if (fDeltaTime == 0.0f)
        {
            continue;
        }

        const PblVector3* pTargetPos = 0;
        bool bTracked = false;
        float fForward = 2.0f;

        if (IsChaseMode(0))
        {
            Trackable* pOwner = mChaseCamera[mUpdatedCameraId]->GetOwner();
            if (pOwner)
            {
                GameObject* pObject = pOwner->GetGameObject();
                if (pObject)
                {
                    mListener[mUpdatedCameraId]->SetVelocity(&pObject->GetVelocity());
                    pTargetPos = &static_cast<CollisionObject*>(pObject)->GetMatrix().GetTranslation();

                    Controllable* pCtrl = pObject->GetControllable();
                    if (pCtrl)
                    {
                        Character* pCharacter = pCtrl->mCharacter;
                        pCtrl->GetControllableClass();
                        if (pCharacter)
                        {
                            const Team* pTeam = pCharacter->mTeamPtr;
                            TriggerSoundRegion::Update(
                                pTeam->GetSide(),
                                (float)pTeam->GetCurReinforcements() /
                                    (float)pTeam->GetMaxReinforcements(),
                                pTargetPos);
                        }
                    }

                    const int iLocal = NetGame::GetLocalIndex(mUpdatedCameraId);
                    if (iLocal >= 0)
                    {
                        const PblVector3 vPos = *pTargetPos;
                        RumbleRegionManager::CheckForRumble(iLocal, vPos,
                                                            mChaseCamera[mUpdatedCameraId], 0.0f);
                    }

                    if (bScope)
                    {
                        mListenerPos[mUpdatedCameraId] = *pTargetPos;
                    }
                    bTracked = true;
                }

                Tracker* pTracker = pOwner->GetTracker();
                if (pTracker && pTracker->IsFirstPersonView())
                {
                    fForward = 7.0f;
                    Snd::Engine::SetCentrePeakMode(false);
                }
                else
                {
                    Snd::Engine::SetCentrePeakMode(gCentreSpeakerEnhancement);
                }
            }
        }

        if (!bTracked)
        {
            mListener[mUpdatedCameraId]->SetVelocity(0);
        }

        const PblMatrix& rMatrix = mRedCamera[mUpdatedCameraId]->GetMatrix();
        if (!bScope)
        {
            mListenerPos[mUpdatedCameraId] = rMatrix.GetTranslation();
        }

        const PblVector3& rFront = rMatrix.GetZAxis();
        PblVector3& rPos = mListenerPos[mUpdatedCameraId];
        rPos.x = rFront.x * fForward + rPos.x;
        rPos.y = rPos.y + rFront.y * fForward;
        rPos.z = rPos.z + rFront.z * fForward;
        mListener[mUpdatedCameraId]->SetPositionOrientation(&rPos, &rFront, &rMatrix.GetYAxis(),
                                                           &rMatrix.GetXAxis());
        if (pTargetPos)
        {
            mListener[mUpdatedCameraId]->SetPositonSpace(pTargetPos);
        }
    }

    if (!netFrameLock && NetGame::IsEnabled() && NetGame::IsLocalTurn())
    {
        for (mUpdatedCameraId = 0; mUpdatedCameraId < m_iNumCam; mUpdatedCameraId++)
        {
            cameraInterpolator[mUpdatedCameraId].SetNext(mCurGameCamera[mUpdatedCameraId],
                                                        mRedCamera[mUpdatedCameraId]);
        }
    }

    mUpdatedCameraId = 0;
    return true;
}

// FUNCTION: SWBF2 0x0044f3a0
void CameraManager::Chase(Trackable* pTrackable, int iCam)
{
    if (mChaseCamera[iCam]->GetOwner() != pTrackable)
    {
        mTrackDistance[iCam] = 1.0f;
    }
    mChaseCamera[iCam]->SetOwner(pTrackable);
    if (mCurGameCamera[iCam] == mDeathCamera[iCam])
    {
        mDeathCamera[iCam]->mOwner = pTrackable;
        mCurGameCamera[iCam] = mChaseCamera[iCam];
    }
}

// FUNCTION: SWBF2 0x0044f3f0
void CameraManager::TrackDeath(Trackable* pTrackable, int iCam, Character* pKiller)
{
    if (mCurGameCamera[iCam] == mChaseCamera[iCam])
    {
        mDeathCamera[iCam]->SetInfo(pTrackable, pKiller, mChaseCamera[iCam]->GetMatrix());
        mCurGameCamera[iCam] = mDeathCamera[iCam];
    }
}

// FUNCTION: SWBF2 0x0044f430
void CameraManager::ChaseMode(int iCam)
{
    mCurGameCamera[iCam] = mChaseCamera[iCam];
}

// FUNCTION: SWBF2 0x0044f440
void CameraManager::FreeLook(int iCam)
{
    mFreeCamera[iCam]->SetMatrix(mRedCamera[iCam]->_Matrix);
    mCurGameCamera[iCam] = mFreeCamera[iCam];
}

// FUNCTION: SWBF2 0x0044f460
void CameraManager::MapMode(int iCam)
{
    mMapCamera[iCam]->SetMatrix(gMatrixIdentity);
    mCurGameCamera[iCam] = mMapCamera[iCam];
}

// FUNCTION: SWBF2 0x0044f480
bool CameraManager::IsChaseMode(int iCam) const
{
    return mCurGameCamera[iCam] == mChaseCamera[iCam];
}

// FUNCTION: SWBF2 0x0044f4a0
bool CameraManager::IsFreeLook(int iCam) const
{
    return mCurGameCamera[iCam] == mFreeCamera[iCam];
}

// FUNCTION: SWBF2 0x0044f4c0
void CameraManager::ApplyShake(float fAmount, float fLength)
{
    mChaseCamera[0]->ApplyShake(fAmount, fLength);
}

// FUNCTION: SWBF2 0x0044f500
void CameraManager::ClearShake()
{
    mChaseCamera[0]->ClearShake();
}

// FUNCTION: SWBF2 0x0044f520
bool CameraManager::IsInsideAnyCamera(const PblVector3& vPos, float fRadius, float fDistance)
{
    for (unsigned int i = 0; i < m_iNumCam; i++)
    {
        RedCamera* pCamera = mRedCamera[i];
        if (pCamera)
        {
            float fMaxDistance = pCamera->GetZoom() * 8.0f + fDistance;
            float fNear, fFar, fWidth, fHeight;
            pCamera->GetFrustum(fNear, fFar, fWidth, fHeight);
            fMaxDistance = Min(fMaxDistance, fFar);

            RedCamera::VisibilityT eVisibility;
            if (fRadius > 0.0f)
            {
                eVisibility = pCamera->ClassifySphere(vPos, fRadius, fMaxDistance);
            }
            else
            {
                eVisibility = pCamera->ClassifyPoint(vPos, fMaxDistance);
            }
            if (eVisibility != RedCamera::VISIBILITY_NONE)
            {
                return true;
            }
        }
    }
    return false;
}

// FUNCTION: SWBF2 0x0044f610
int CameraManager::GetCameraIdForView(unsigned int uiView) const
{
    for (unsigned int i = 0; i < 1; i++)
    {
        if (m_hView[i] == uiView)
        {
            return i;
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x0044f640
float CameraManager::UpdateTrackDistance(int iCam, float fDistance, float fDeltaTime)
{
    if (mTrackDistance[iCam] > fDistance)
    {
        mTrackDistance[iCam] = fDistance;
    }
    else if (fDistance == 1.0f || fDistance > mTrackDistance[iCam] + 0.15f)
    {
        mTrackDistance[iCam] = Min(fDeltaTime * 0.75f + mTrackDistance[iCam], fDistance);
    }
    return mTrackDistance[iCam];
}

// FUNCTION: SWBF2 0x0044f6b0
void CameraInterpolator::CreateClient()
{
    count = 0;
    mCamera = 0;
    mGameCamera = 0;
    if (!netFrameLock)
    {
        ActivateThread(0, PER_FRAME);
    }
}

// FUNCTION: SWBF2 0x0044f6e0
bool CameraInterpolator::Update(float)
{
    if (count >= 2)
    {
        float fT = NetGame::GetTurnRatio();
        PblMatrix mNew = mat[count & 1];
        PblMatrix mOld = mat[(count - 1) & 1];
        PblQuaternion qNew = PblQuaternion(mNew);
        PblQuaternion qOld = PblQuaternion(mOld);
        PblVector3 vPos((mOld.m[3][0] - mNew.m[3][0]) * fT + mNew.m[3][0],
                        (mOld.m[3][1] - mNew.m[3][1]) * fT + mNew.m[3][1],
                        (mOld.m[3][2] - mNew.m[3][2]) * fT + mNew.m[3][2]);

        D3DXQUATERNION qUnit;
        PblMatrix mBlend;
        D3DXMatrixRotationQuaternion(reinterpret_cast<D3DXMATRIX*>(&mBlend), D3DXQuaternionNormalize(&qUnit, reinterpret_cast<const D3DXQUATERNION*>(&Interpolate(qNew, qOld, fT))));
        mBlend.m[3][0] = vPos.x;
        mBlend.m[3][1] = vPos.y;
        mBlend.m[3][2] = vPos.z;
        mBlend.m[3][3] = 1.0f;
        mCamera->SetMatrix(mBlend);
        mGameCamera->SetupInterpolatedCamera(mCamera);
    }
    return true;
}

// FUNCTION: SWBF2 0x0044f8b0
void CameraInterpolator::SetNext(GameCamera* pGameCamera, RedCamera* pCamera)
{
    mGameCamera = pGameCamera;
    mCamera = pCamera;
    if (pCamera)
    {
        mat[count & 1] = pCamera->_Matrix;
        count++;
    }
    else
    {
        count = 0;
    }
}

// FUNCTION: SWBF2 0x0044e530
float GetDefaultFOV()
{
    return 0.83775806f;
}

// FUNCTION: SWBF2 0x0044e540
float GetWidescreenFOVAdjustment(float fFOV)
{
    const unsigned int uScreenWidth = RedInterfaceScreen::GetScreenWidth();
    const unsigned int uScreenHeight = RedInterfaceScreen::GetScreenHeight();
    const float fAspect =
        RedRenderer::GetScreenAspectRatio() *
        ((float)FLRenderer::GetViewHeight(0) * (float)uScreenWidth) /
        ((float)FLRenderer::GetViewWidth(0) * (float)uScreenHeight);
    const float fScale = 0.75f / fAspect;
    return PblCrtAtanF(fScale * PblCrtTanF(fFOV * 0.5f)) * 2.0f;
}
