#include <stdlib.h>

#include "ControllerManager.h"
#include "GameLoop.h"
#include "NetGame.h"
#include "PlayerController.h"
#include "Thread.h"
#include "UnitController.h"
#include "AIUtil.h"
#include "AIVisRegion.h"
#include "Adrenaline.h"
#include "Character.h"
#include "CollisionObject.h"
#include "Controllable.h"
#include "Entity.h"
#include "GameObject.h"
#include "Team.h"
#include "PathManager.h"
#include "Navigator.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "AIDifficulty.h"
#include "FlagItem.h"
#include "PlayerProfile.h"
#include "SpaceAssault.h"
#include "SpawnManager.h"
#include "CameraManager.h"
#include "EntityCarrier.h"
#include "EntitySoldier.h"
#include "WeaponCannon.h"
#include "Damageable.h"
#include "Ordnance.h"
#include "CombatUtil.h"
#include "VOHelper.h"
#include "SimCadence.h"

namespace ControllerManager
{
// GLOBAL: SWBF2 0x01e30930
PblList<PlayerController>* sPlayerCtrls;
// GLOBAL: SWBF2 0x01e30934
PblOrderedList<UnitController, float>* sAICtrls;
// GLOBAL: SWBF2 0x01e30928
int sFrameCount;
// GLOBAL: SWBF2 0x01e3093c
float sPeriodicUpdateTime;
// GLOBAL: SWBF2 0x01e30924
int sHostFrameCount;
// GLOBAL: SWBF2 0x01e30938
float sHostPeriodicUpdateTime;
// GLOBAL: SWBF2 0x01e30920
int sClientFrameCount;
// GLOBAL: SWBF2 0x01e3092c
float sClientPeriodicUpdateTime;
}

static SimCadence sPeriodicCadence;
static SimCadence sVehicleCadence;
static SimCadence sVisRegionCadence;

namespace ControllerManager
{
    // GLOBAL: SWBF2 0x0078e770
    extern const int UPDATES_PER_SECOND = 2;
}

// GLOBAL: SWBF2 0x01f9c290
PblList<PlayerController>* sHostPlayerCtrls;
// GLOBAL: SWBF2 0x01f9c284
PblOrderedList<UnitController, float>* sHostAICtrls;
// GLOBAL: SWBF2 0x01f9c288
PblList<PlayerController>* sClientPlayerCtrls;
// GLOBAL: SWBF2 0x01f9c28c
PblOrderedList<UnitController, float>* sClientAICtrls;

static void ForgetBarrierIn(PblOrderedList<UnitController, float>* pList, const Obstacle* pBarrier)
{
    if (!pList)
    {
        return;
    }
    for (PblOrderedList<UnitController, float>::Itor it(*pList); UnitController* pCtrl = it; ++it)
    {
        Navigator* pNav = pCtrl->GetLowLevel().mNavigator;
        if (pNav)
        {
            pNav->ForgetBarrier(pBarrier);
        }
    }
}

void ControllerManager::ForgetBarrier(const Obstacle* pBarrier)
{
    ForgetBarrierIn(sHostAICtrls, pBarrier);
    if (sClientAICtrls != sHostAICtrls)
    {
        ForgetBarrierIn(sClientAICtrls, pBarrier);
    }
    if (ControllerManager::sAICtrls != sHostAICtrls && ControllerManager::sAICtrls != sClientAICtrls)
    {
        ForgetBarrierIn(ControllerManager::sAICtrls, pBarrier);
    }
}

// FUNCTION: SWBF2 0x00485b30
void ControllerManager::EnterClient()
{
    sPlayerCtrls = sClientPlayerCtrls;
    sAICtrls = sClientAICtrls;
    sHostPeriodicUpdateTime = sPeriodicUpdateTime;
    sHostFrameCount = sFrameCount;
    sFrameCount = sClientFrameCount;
    sPeriodicUpdateTime = sClientPeriodicUpdateTime;
}

// FUNCTION: SWBF2 0x00485b80
void ControllerManager::LeaveClient()
{
    sPlayerCtrls = sHostPlayerCtrls;
    sAICtrls = sHostAICtrls;
    sClientPeriodicUpdateTime = sPeriodicUpdateTime;
    sClientFrameCount = sFrameCount;
    sFrameCount = sHostFrameCount;
    sPeriodicUpdateTime = sHostPeriodicUpdateTime;
}

// FUNCTION: SWBF2 0x00485bd0
void ControllerManager::Init()
{
    sPlayerCtrls = new PblList<PlayerController>;
    sAICtrls = new PblOrderedList<UnitController, float>;
    sFrameCount = 0;
    sPeriodicUpdateTime = 0.0f;
    sPeriodicCadence.Reset(SimCadence::Turns(15, kSimCadenceRate));
    sVehicleCadence.Reset(0);
    sVisRegionCadence.Reset(0);
    sHostPlayerCtrls = sPlayerCtrls;
    sHostAICtrls = sAICtrls;
    EnterClient();

    sPlayerCtrls = new PblList<PlayerController>;
    sAICtrls = new PblOrderedList<UnitController, float>;
    sClientPlayerCtrls = sPlayerCtrls;
    sClientAICtrls = sAICtrls;
    LeaveClient();
}

// FUNCTION: SWBF2 0x00485ce0
void ControllerManager::Reset()
{
    sPlayerCtrls = 0;
    sAICtrls = 0;
    sHostPlayerCtrls = 0;
    sHostAICtrls = 0;
    sClientPlayerCtrls = 0;
    sClientAICtrls = 0;
}

// FUNCTION: SWBF2 0x00485d00
void ControllerManager::AddController(Controller* pCtrl)
{
    if (pCtrl->IsRtti(PlayerController::rttiHashPlayerController))
    {
        PlayerController* pPlayer = (PlayerController*)pCtrl;
        sPlayerCtrls->AddLast(pPlayer->GetManagerNode(), pPlayer);
    }
    else if (pCtrl->IsRtti(UnitController::rttiHashUnitController))
    {
        UnitController* pUnit = (UnitController*)pCtrl;
        sAICtrls->Add(pUnit->GetManagerNode(), pUnit, 0.0f);
    }
}

// FUNCTION: SWBF2 0x00485d60
void ControllerManager::RemoveController(Controller* pCtrl)
{
    if (pCtrl->IsRtti(PlayerController::rttiHashPlayerController))
    {
        PlayerController* pPlayer = (PlayerController*)pCtrl;
        sPlayerCtrls->Remove(pPlayer->GetManagerNode());
    }
    else if (pCtrl->IsRtti(UnitController::rttiHashUnitController))
    {
        sAICtrls->Remove(((UnitController*)pCtrl)->GetManagerNode());
    }
}

// FUNCTION: SWBF2 0x004862f0
void ControllerManager::RequestControllerUpdateASAP(UnitController* pCtrl)
{
    const float fScheduledTime = pCtrl->mNextUpdateTime;
    const float fSoon = GameLoop::GetMissionTime() + 0.0001f;
    pCtrl->mNextUpdateTime = (fSoon > fScheduledTime) ? fScheduledTime : fSoon;

    sAICtrls->Move(pCtrl->GetManagerNode(), pCtrl, pCtrl->mNextUpdateTime);
}

// FUNCTION: SWBF2 0x004865a0
void ControllerManager::BroadcastEvent(AI::EventInfo* pInfo, int iMaxCount)
{
    if (NetGame::IsEnabled() && NetGame::IsClient())
    {
        return;
    }

    PblOrderedList<UnitController, float>::Itor it(*sAICtrls);
    while (UnitController* pCtrl = it)
    {
        ++it;
        if (pCtrl->SendEvent(pInfo) == 1 && --iMaxCount <= 0)
        {
            break;
        }
    }
}

namespace AI
{

enum AIAffil
{
    AFFIL_ENEMY = 1,
    AFFIL_NEUTRAL = 2,
    AFFIL_ALLY = 4,
    AFFIL_ALLYNEUTRAL = 6,
    AFFIL_ALL = 7
};
}

namespace VehicleManager
{

void Update();
}

namespace TeamManager
{

int GetObjectsInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                      int iMax, const GameObject* pIgnore, AI::AIAffil eAffil);
}

namespace AI
{
namespace VOHelper
{
void Update();
}
}
namespace AIDifficulty
{
void UpdateAutoBalance();
}
namespace VisionManager
{
bool RayTests(int i);
}

namespace ControllerManager
{
int GetPlayersInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                      int iMax, const Team* pTeam, AI::AIAffil eAffil);
int GetAIInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                 int iMax, const Team* pTeam, AI::AIAffil eAffil);
int GetUnitsInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                    int iMax, const Team* pTeam, AI::AIAffil eAffil);
void BroadcastEvent(AI::EventInfo* pInfo, const PblVector3& vPos, float fRadius,
                    const UnitController* pSender, const Team* pTeam, AI::AIAffil eAffil);

template <class T> void UpdateControllerAudibles(T* pCtrl);
}

namespace AudibleManager
{
void UpdateAudience(Controller* pController);
}

namespace ControllerManager
{
// FUNCTION: SWBF2 0x00485e00
static void sUpdateFriendlyFire()
{
    if (sPlayerCtrls->GetCount() > 8)
    {
        return;
    }

    for (PblOrderedList<UnitController, float>::Itor it(*sAICtrls); it; ++it)
    {
        it->ResetFriendlyList();
    }

    for (PblList<PlayerController>::Itor it(*sPlayerCtrls); (PlayerController*)it; ++it)
    {
        Controllable* pOwner = it->mOwner;
        if (!pOwner || !pOwner->GetGameObject())
        {
            continue;
        }

        GameObject* pPlayer = it->mOwner->GetGameObject();
        GameObject* apObjects[20];
        int iCount = TeamManager::GetObjectsInRange(
            pPlayer->GetMatrix().GetTranslation(),
            50.0f, apObjects, 20, pPlayer, AI::AFFIL_ALLYNEUTRAL);
        for (int i = 0; i < iCount; ++i)
        {
            GameObject* pObject = apObjects[i];
            if (!pObject->GetControllable() || !pObject->GetControllable()->mCtrl ||
                !pObject->GetControllable()->mCtrl->IsRtti(UnitController::rttiHashUnitController))
            {
                continue;
            }

            for (PblList<Controllable>::Itor itC(pObject->GetControllableList()); (Controllable*)itC; ++itC)
            {
                if (itC->mCtrl && itC->mCtrl->IsRtti(UnitController::rttiHashUnitController))
                {
                    ((UnitController*)itC->mCtrl)->AddFriendlyFire(pPlayer);
                }
            }
        }
    }
}
}

// FUNCTION: SWBF2 0x00485f60
void ControllerManager::UpdatePilotSelf()
{
    for (PblOrderedList<UnitController, float>::Itor it(*sAICtrls); it; ++it)
    {
        Controllable* pOwner = it->mOwner;
        if (!pOwner)
        {
            continue;
        }
        if (!pOwner->IsSelfPilotable() || pOwner->GetPilot())
        {
            continue;
        }
        if (pOwner->mCharacter || it->GetCurCmdType() || it->IsNewCommand())
        {
            continue;
        }

        UnitCmdInfo cmd(CMD_DEATHMATCH, NULL, PblVector3(0.0f, 0.0f, 0.0f), NULL);
        it->QueueCommand(cmd);
    }
}

// FUNCTION: SWBF2 0x00486040
void ControllerManager::UpdateCrowd(Controller* pCtrl)
{
    if (GameLoop::GetMissionTime() < pCtrl->mCrowdTestTimer + 1.0f)
    {
        return;
    }

    Controllable* pOwner = pCtrl->mOwner;
    pCtrl->mCrowdEnemies = 0;
    pCtrl->mCrowdAllies = 0;
    if (!pOwner || !pOwner->GetGameObject())
    {
        return;
    }

    const Team* pTeam = Team::sTeams[pOwner->GetGameObject()->GetTeam()];
    const PblVector3& vPos = pOwner->GetMatrix().GetTranslation();

    for (PblList<PlayerController>::Itor it(*sPlayerCtrls); it; ++it)
    {
        Controllable* pOtherOwner = it->mOwner;
        if (it == pCtrl || !pOtherOwner || !pOtherOwner->GetGameObject() ||
            !pOtherOwner->GetEntity()->IsRtti(EntitySoldier::rttiHashEntitySoldier))
        {
            continue;
        }
        if (SquaredLength(pOtherOwner->GetMatrix().GetTranslation() - vPos) < 81.0f)
        {
            if (pTeam->GetAffiliation(pOtherOwner->GetGameObject()->GetTeam()) < 0)
            {
                ++pCtrl->mCrowdEnemies;
            }
            else
            {
                ++pCtrl->mCrowdAllies;
            }
        }
    }

    for (PblOrderedList<UnitController, float>::Itor it(*sAICtrls); it; ++it)
    {
        Controllable* pOtherOwner = it->mOwner;
        if (it == pCtrl || !pOtherOwner || !pOtherOwner->GetGameObject() ||
            !pOtherOwner->GetEntity()->IsRtti(EntitySoldier::rttiHashEntitySoldier))
        {
            continue;
        }
        if (SquaredLength(pOtherOwner->GetMatrix().GetTranslation() - vPos) < 81.0f)
        {
            if (pTeam->GetAffiliation(pOtherOwner->GetGameObject()->GetTeam()) < 0)
            {
                ++pCtrl->mCrowdEnemies;
            }
            else
            {
                ++pCtrl->mCrowdAllies;
            }
        }
    }
}

namespace AIDifficulty
{
float SpaceAssault_GetFlyerKillForPlayerTeam();
}
namespace AIDifficulty
{
float SpaceAssault_GetCritSysKillForPlayerTeam();
}

// FUNCTION: SWBF2 0x00486270
void ControllerManager::DoPeriodicUpdate(float fDeltaTime)
{
    UpdatePilotSelf();
    for (PblList<PlayerController>::Itor it(*sPlayerCtrls); it; ++it)
    {
        UpdateControllerAudibles<PlayerController>(it);
        it->UpdateFreeSpace();
        UpdateCrowd(it);
        Controllable* pOwner = it->mOwner;
        Character* pCharacter = pOwner->mCharacter;
        pCharacter->mAdrenaline.Update(fDeltaTime, pOwner->GetGameObject());
    }
    sUpdateFriendlyFire();
    AIDifficulty::UpdateAutoBalance();
}

// FUNCTION: SWBF2 0x00486370
void ControllerManager::Update(float fDeltaTime)
{
    for (PblList<PlayerController>::Itor it(*sPlayerCtrls); PlayerController* pCtrl = it; )
    {
        ++it;
        pCtrl->Update(fDeltaTime);
    }

    AI::VOHelper::Update();

    if (NetGame::IsEnabled() ? (++sFrameCount > 15) : (sPeriodicCadence.Take(SimCadence::Turns(15, kSimCadenceRate), 1) != 0))
    {
        sFrameCount = 1;
        float fTime = GameLoop::GetMissionTime();
        DoPeriodicUpdate(fTime - sPeriodicUpdateTime);
        sPeriodicUpdateTime = fTime;
        sPeriodicCadence.Count(SIMCADENCE_PERIODIC, 1);
    }

    unsigned int uiVehicleSteps = NetGame::IsEnabled() ? 1 : sVehicleCadence.Take(SimCadence::Turns(1, kSimCadenceRate), 31);
    for (unsigned int i = 0; i < uiVehicleSteps; ++i)
    {
        VehicleManager::Update();
    }
    sVehicleCadence.Count(SIMCADENCE_VEHICLE, uiVehicleSteps);
    unsigned int uiRegionSteps = NetGame::IsEnabled() ? 1 : sVisRegionCadence.Take(SimCadence::Turns(1, kSimCadenceRate), (unsigned int)AIVisRegionManager::sRegions.GetLength());
    for (unsigned int i = 0; i < uiRegionSteps; ++i)
    {
        AIVisRegionManager::UpdateNextRegion();
    }
    sVisRegionCadence.Count(SIMCADENCE_VISREGION, uiRegionSteps);

    int iMaxUpdates = AIUtil::IsUberMode() ? 100 : 10;
    float fTime = GameLoop::GetMissionTime();
    for (int i = 0; i < iMaxUpdates; ++i)
    {
        UnitController* pCtrl = sAICtrls->Begin();
        if (!pCtrl || pCtrl->GetUpdateTime() > fTime)
        {
            break;
        }
        pCtrl->UpdateHighLevel();
        UpdateCrowd(pCtrl);
        sAICtrls->Move(pCtrl->GetManagerNode(), pCtrl, pCtrl->mNextUpdateTime);
    }

    for (PblOrderedList<UnitController, float>::Itor it(*sAICtrls); UnitController* pCtrl = it; )
    {
        ++it;
        pCtrl->UpdateLowLevel(fDeltaTime);
    }

    int iScale = 1;
    if (!PathManager::IsDone())
    {
        if (AIUtil::IsUberMode())
        {
            PathManager::Update(10.0f);
        }
        else
        {
            PathManager::Update(1.0f);
        }
    }
    else
    {
        iScale = 2;
    }
    if (!VisionManager::RayTests((AIUtil::IsUberMode() ? 50 : 10) * iScale))
    {
        PathManager::Update(1.0f);
    }
}

// FUNCTION: SWBF2 0x00486730
void ControllerManager::LogVODeath(int iVictimTeam, int iKillerTeam, const PblVector3& vPos)
{
    for (PblList<PlayerController>::Itor it(*sPlayerCtrls); (PlayerController*)it; ++it)
    {
        PlayerController* pPlayer = it;
        Controllable* pOwner = pPlayer->mOwner;
        if (pOwner && SquaredLength(vPos - pOwner->GetMatrix().GetTranslation()) < 625.0f)
        {
            pPlayer->LogVODeath(iVictimTeam, iKillerTeam);
        }
    }
}

// FUNCTION: SWBF2 0x004867c0
int ControllerManager::GetPlayersInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                                         int iMax, const Team* pTeam, AI::AIAffil eAffil)
{
    if (iMax <= 0)
    {
        return 0;
    }

    float fRadiusSq = fRadius * fRadius;
    int iCount = 0;
    for (PblList<PlayerController>::Itor it(*sPlayerCtrls); (PlayerController*)it; ++it)
    {
        Controllable* pOwner = it->mOwner;
        if (!pOwner)
        {
            continue;
        }
        GameObject* pObject = pOwner->GetGameObject();
        if (!pObject)
        {
            continue;
        }
        int iAffil = pTeam ? pTeam->GetAffiliation(pObject->GetPerceivedTeam()) : 0;
        if (!(eAffil & (1 << (iAffil + 1))))
        {
            continue;
        }
        const PblVector3& vObject = pObject->GetPosition();
        if (SquaredLength(vPos - vObject) < fRadiusSq)
        {
            ppObjects[iCount++] = pObject;
            if (iCount >= iMax)
            {
                break;
            }
        }
    }
    return iCount;
}

// FUNCTION: SWBF2 0x004868c0
int ControllerManager::GetAIInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                                    int iMax, const Team* pTeam, AI::AIAffil eAffil)
{
    if (iMax <= 0)
    {
        return 0;
    }

    float fRadiusSq = fRadius * fRadius;
    int iCount = 0;
    for (PblOrderedList<UnitController, float>::Itor it(*sAICtrls); it; ++it)
    {
        Controllable* pOwner = it->mOwner;
        if (!pOwner)
        {
            continue;
        }
        GameObject* pObject = pOwner->GetGameObject();
        if (!pObject)
        {
            continue;
        }
        int iAffil = pTeam ? pTeam->GetAffiliation(pObject->GetPerceivedTeam()) : 0;
        if (!(eAffil & (1 << (iAffil + 1))))
        {
            continue;
        }
        const PblVector3& vObject = pObject->GetPosition();
        if (SquaredLength(vPos - vObject) < fRadiusSq)
        {
            ppObjects[iCount++] = pObject;
            if (iCount >= iMax)
            {
                break;
            }
        }
    }
    return iCount;
}

// FUNCTION: SWBF2 0x004869c0
int ControllerManager::GetUnitsInRange(const PblVector3& vPos, float fRadius, GameObject** const ppObjects,
                                       int iMax, const Team* pTeam, AI::AIAffil eAffil)
{
    int iPlayers = GetPlayersInRange(vPos, fRadius, ppObjects, iMax, pTeam, eAffil);
    return iPlayers + GetAIInRange(vPos, fRadius, ppObjects + iPlayers, iMax - iPlayers, pTeam, eAffil);
}

// FUNCTION: SWBF2 0x00486610
void ControllerManager::BroadcastEvent(AI::EventInfo* pInfo, const PblVector3& vPos, float fRadius,
                                      const UnitController* pSender, const Team* pTeam, AI::AIAffil eAffil)
{
    if (NetGame::IsEnabled() && NetGame::IsClient())
    {
        return;
    }

    float fRadiusSq = fRadius * fRadius;
    PblOrderedList<UnitController, float>::Itor it(*sAICtrls);
    while (UnitController* pCtrl = it)
    {
        ++it;
        if (!pCtrl->mOwner || !pCtrl->mOwner->GetGameObject())
        {
            continue;
        }
        GameObject* pObject = pCtrl->mOwner->GetGameObject();
        if (pTeam && !(eAffil & (1 << (pTeam->GetAffiliation(pObject->GetTeam()) + 1))))
        {
            continue;
        }
        if (!pCtrl->mOwner || pCtrl == pSender)
        {
            continue;
        }
        if (SquaredLength(pCtrl->mOwner->GetMatrix().GetTranslation() - vPos) < fRadiusSq)
        {
            pCtrl->SendEvent(pInfo);
        }
    }
}

// TEMPLATE: SWBF2 0x00486a10
// PblOrderedList<UnitController,float>::Add
template void PblOrderedList<UnitController, float>::Add(PblOrderedList<UnitController, float>::Node*, UnitController*, float);

namespace ControllerManager
{
template <class T> void UpdateControllerAudibles(T* pCtrl)
{
    AudibleManager::UpdateAudience(pCtrl);
}

// TEMPLATE: SWBF2 0x00486a80
// ControllerManager::UpdateControllerAudibles<PlayerController>
template void UpdateControllerAudibles<PlayerController>(PlayerController* pCtrl);
}

