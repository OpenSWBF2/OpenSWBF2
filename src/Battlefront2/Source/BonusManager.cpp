#include "PebbleFL/pc/pcD3dxMath.h"
#include <string.h>

#include "BonusManager.h"

#include "Character.h"
#include "CommandPost.h"
#include "Controllable.h"
#include "Damageable.h"
#include "Entity.h"
#include "EntityDefenseGridTurret.h"
#include "GameLoop.h"
#include "GameObject.h"
#include "GameState.h"
#include "NetGame.h"
#include "Team.h"
#include "Trackable.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblMatrix.h"
#include "PebbleFL/Common/PblQuaternion.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "PebbleFL/Common/PblVector.h"
#include "RedEngineFL/Application/RedPath.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"


extern bool netHeroesEnabled;
extern int netHeroRuleTeam;
extern int netHeroRuleUnlock;
extern int netHeroRuleUnlockVal;
extern int netHeroRulePlayer;
extern int netHeroRuleRespawn;
extern int netHeroRuleRespawnVal;
extern bool netHeroUnlocked[3];
extern int netHeroPlayerID[3];
extern int netHeroAIID[3];
extern bool netHeroFirstUnlocked[3];

static Trackable* GetTrackable(Controllable* pControllable)
{
    return (Trackable*)pControllable;
}

static inline Damageable* GetDamageable(GameObject* pObject)
{
    return (Damageable*)pObject;
}

static float& CurHealth(Damageable* pDamageable)
{
    return pDamageable->mCurHealth;
}

static float& MaxHealth(Damageable* pDamageable)
{
    return pDamageable->mMaxHealth;
}



static inline int GetTeam(const GameObject* pGameObject)
{
    return pGameObject->GetTeam();
}

static void SetPerceivedTeam(GameObject* pGameObject, int iTeam)
{
    pGameObject->SetPerceivedTeam(iTeam);
}

static void SetTeam(GameObject* pGameObject, int iTeam)
{
    pGameObject->SetTeam(iTeam);
}

static inline Entity* AsEntity(EntityDefenseGridTurret* pTurret)
{
    return reinterpret_cast<Entity*>(pTurret);
}



static int GetSide(const Team* pTeam)
{
    return pTeam->mSide;
}

const float BonusManager::sTeamBonusLeaderUnlockTime = 120.0f;
const float BonusManager::sTeamBonusGarrisonThreshold = 0.2f;
const float BonusManager::sTeamBonusGarrisonExtraReinforcements = 0.2f;

// SYNTHETIC: SWBF2 0x00402350
// `dynamic initializer for 'BonusManager::sInstance''
// SYNTHETIC: SWBF2 0x00766db0
// `dynamic atexit destructor for 'BonusManager::sInstance''

// GLOBAL: SWBF2 0x01eb0630
// BonusManager::sInstance
BonusManager BonusManager::sInstance;

// FUNCTION: SWBF2 0x0044c5b0
BonusManager::BonusManager()
{
    mNumCPs = 0;
    mbIsBonusAutoturretsInitialized = false;
    mpCommandPostData = 0;
    ClearTeamBonuses();
    ClearIndividualBonuses();
}

// SYNTHETIC: SWBF2 0x0044c630
// BonusManager::`scalar deleting destructor'

// FUNCTION: SWBF2 0x0044c660
BonusManager::~BonusManager()
{
    if (IsThreadActive())
    {
        DeactivateThread();
    }
}

// FUNCTION: SWBF2 0x0044c5a0
void BonusManager::Reset()
{
    sInstance.ClearTeamBonuses();
    sInstance.ClearIndividualBonuses();
}

// FUNCTION: SWBF2 0x0044c580
bool BonusManager::Destroy()
{
    Reset();
    sInstance.DeactivateThread();
    return false;
}

// FUNCTION: SWBF2 0x0044c6c0
void BonusManager::InitialUpdate()
{
    ActivateThread(-10, PER_TURN);
    InitialUpdateTeamBonusAutoturrets();
}

// FUNCTION: SWBF2 0x0044c6e0
bool BonusManager::Update(float fDeltaTime)
{
    if (!NetGame::IsEnabled() || !NetGame::IsClient())
    {
        UpdateTeamBonuses(fDeltaTime);
        UpdateIndividualBonuses(fDeltaTime);
    }
    return true;
}

void BonusManager::UpdateIndividualBonuses(float)
{
}

// FUNCTION: SWBF2 0x0044c720
void BonusManager::ClearTeamBonuses()
{
    mVOStartTimer = 5.0f;
    memset(mTeamBonuses, 0, sizeof(mTeamBonuses));
    memset(mUnlockHeroTimer, 0, sizeof(mUnlockHeroTimer));
    memset(mbDidUseGarrison, 0, sizeof(mbDidUseGarrison));
    CleanupTeamBonusAutoturrets();
}

// FUNCTION: SWBF2 0x0044c750
int BonusManager::GetTeamIndex(int iTeam)
{
    if (GameState::GetState() == 0x8FF60339 /* "mission" */ && GameLoop::AreMetagameRulesOn() &&
        Team::sTeams[1]->mSide > Team::sTeams[2]->mSide)
    {
        return 2 - iTeam;
    }
    return iTeam - 1;
}

// FUNCTION: SWBF2 0x0044c790
void BonusManager::SetTeamBonusActive(int iTeam, unsigned int uBonus, bool bActive)
{
    if (iTeam < 1 || iTeam > 2)
    {
        return;
    }
    int iIndex = GetTeamIndex(iTeam);
    if (bActive)
    {
        mTeamBonuses[iIndex] = uBonus;
        if (GameState::GetState() == 0x8FF60339 /* "mission" */ && mVOStartTimer < 0.0f)
        {
            PlayTeamBonusVO(uBonus, iTeam);
        }
    }
    else
    {
        mTeamBonuses[iIndex] = 0;
    }
}

// FUNCTION: SWBF2 0x0044c7e0
bool BonusManager::IsTeamBonusActive(int iTeam, unsigned int uBonus)
{
    return iTeam >= 1 && iTeam <= 2 && mTeamBonuses[GetTeamIndex(iTeam)] == uBonus;
}

// FUNCTION: SWBF2 0x0044c810
void BonusManager::ClearIndividualBonuses()
{
    memset(mIndividualBonuses, 0, sizeof(mIndividualBonuses));
}

// FUNCTION: SWBF2 0x0044c830
void BonusManager::UpdateTeamBonuses(float fDeltaTime)
{
    if (mVOStartTimer >= 0.0f)
    {
        mVOStartTimer -= fDeltaTime;
        if (mVOStartTimer < 0.0f)
        {
            for (int iTeam = 1; iTeam <= 2; ++iTeam)
            {
                unsigned int uBonus = mTeamBonuses[GetTeamIndex(iTeam)];
                if (uBonus)
                {
                    PlayTeamBonusVO(uBonus, iTeam);
                }
            }
        }
    }

    for (int iTeam = 1; iTeam < 3; ++iTeam)
    {
        UpdateTeamBonusBactaTanks(iTeam, fDeltaTime);
        UpdateTeamBonusAutoturrets(iTeam, fDeltaTime);
        UpdateTeamBonusLeader(iTeam, fDeltaTime);
        UpdateTeamBonusGarrison(iTeam, fDeltaTime);
    }
}

// FUNCTION: SWBF2 0x0044c9c0
void BonusManager::UpdateTeamBonusBactaTanks(int iTeam, float fDeltaTime)
{
    if (!IsTeamBonusActive(iTeam, 0xc10b9cdc /* "team_bonus_bacta_tanks" */))
    {
        return;
    }

    Team* pTeam = Team::sTeams[iTeam];
    for (int i = 0; i < pTeam->mMemberCount; ++i)
    {
        Character* pCharacter = pTeam->GetMemberPtr(i);
        if (!pCharacter || !pCharacter->mUnit || !pCharacter->mUnit->GetGameObject())
        {
            continue;
        }

        GameObject* pObject = pCharacter->mUnit->GetGameObject();
        float fHealth = pObject->mCurHealth;
        if (fHealth > 0.0f)
        {
            float fMaxHealth = pObject->mMaxHealth;
            float fNewHealth = fHealth + fMaxHealth * 0.01f * fDeltaTime;
            if (!(fMaxHealth > fNewHealth))
            {
                fNewHealth = fMaxHealth;
            }
            pObject->SetCurHealth(fNewHealth, true, 0);
        }
    }
}

// FUNCTION: SWBF2 0x0044c8d0
void BonusManager::UpdateTeamBonusLeader(int iTeam, float fDeltaTime)
{
    if (!IsTeamBonusActive(iTeam, 0xeac1e9d4 /* "team_bonus_leader" */))
    {
        return;
    }

    if (!NetGame::IsEnabled() || !NetGame::IsClient())
    {
        netHeroesEnabled = true;
    }

    netHeroRuleUnlock = 7;
    netHeroRuleUnlockVal = 5;
    netHeroRulePlayer = 2;
    netHeroRuleTeam = 3;
    netHeroRuleRespawn = 2;
    netHeroRuleRespawnVal = 120;

    if (netHeroPlayerID[iTeam] == -1 && netHeroAIID[iTeam] == -1 && !netHeroFirstUnlocked[iTeam])
    {
        mUnlockHeroTimer[iTeam - 1] -= fDeltaTime;
        if (mUnlockHeroTimer[iTeam - 1] < 0.0f)
        {
            mUnlockHeroTimer[iTeam - 1] = sTeamBonusLeaderUnlockTime;
            netHeroUnlocked[iTeam] = true;
            netHeroFirstUnlocked[iTeam] = true;
        }
    }
}

// FUNCTION: SWBF2 0x0044cfe0
void BonusManager::UpdateTeamBonusGarrison(int iTeam, float fDeltaTime)
{
    if (!IsTeamBonusActive(iTeam, 0x96f36950 /* "team_bonus_garrison" */))
    {
        return;
    }

    Team* pTeam = Team::sTeams[iTeam];
    if (pTeam->mCurReinforcements <= (int)(pTeam->mMaxReinforcements * sTeamBonusGarrisonThreshold) &&
        !mbDidUseGarrison[iTeam - 1])
    {
        pTeam->AddReinforcements((int)(pTeam->mMaxReinforcements * sTeamBonusGarrisonExtraReinforcements));
        mbDidUseGarrison[iTeam - 1] = true;
        PlayTeamBonusVO(0xd6a6e644 /* "team_bonus_garrison_used_by" */, iTeam);
    }
}

// FUNCTION: SWBF2 0x0044ca80
void BonusManager::InitialUpdateTeamBonusAutoturrets()
{
    mNumCPs = CommandPost::GetCount();
    if (mNumCPs <= 0)
    {
        return;
    }

    if (EntityDefenseGridTurret::sMemoryPool.GetCount() < (unsigned int)mNumCPs)
    {
        EntityDefenseGridTurret::sMemoryPool.SetCount(mNumCPs);
    }

    mpCommandPostData = new CommandPostData[mNumCPs];
    for (int i = 0; i < mNumCPs; ++i)
    {
        CommandPostData& data = mpCommandPostData[i];
        data.pCommandPost = CommandPost::FindPostByIndex(i);
        const RedPath* pPath = data.pCommandPost->GetTurretPath();
        if (pPath)
        {
            int iNumPoints = pPath->GetNumPoints();
            data.ppTurrets = new EntityDefenseGridTurret*[iNumPoints];
            for (int j = 0; j < iNumPoints; ++j)
            {
                data.ppTurrets[j] = 0;
            }
        }
        else
        {
            data.ppTurrets = new EntityDefenseGridTurret*[1];
            data.ppTurrets[0] = 0;
        }
    }
}

// FUNCTION: SWBF2 0x0044cb80
void BonusManager::CleanupTeamBonusAutoturrets()
{
    if (mpCommandPostData)
    {
        for (int i = 0; i < mNumCPs; ++i)
        {
            CommandPostData& data = mpCommandPostData[i];
            if (data.pCommandPost && data.ppTurrets)
            {
                RemoveTurretsFromCP(data);
            }
            if (data.ppTurrets)
            {
                delete[] data.ppTurrets;
                data.ppTurrets = 0;
            }
        }
        delete[] mpCommandPostData;
        mpCommandPostData = 0;
    }
    mNumCPs = 0;
    mbIsBonusAutoturretsInitialized = false;
}

// FUNCTION: SWBF2 0x0044cc10
void BonusManager::UpdateTeamBonusAutoturrets(int iTeam, float fDeltaTime)
{
    bool bActive = IsTeamBonusActive(iTeam, 0xde68cb69 /* "team_bonus_autoturrets" */);
    for (int i = 0; i < mNumCPs; ++i)
    {
        CommandPostData& data = mpCommandPostData[i];
        if (bActive)
        {
            if (data.pCommandPost->GetGameObject()->IsAlive() &&
                GetTeam(data.pCommandPost->GetGameObject()) == iTeam)
            {
                AddTurretsToCP(data, iTeam);
            }
        }
        else
        {
            if (data.pCommandPost->GetGameObject() &&
                GetTeam(data.pCommandPost->GetGameObject()) == iTeam)
            {
                RemoveTurretsFromCP(data);
            }
        }
    }
}

// FUNCTION: SWBF2 0x0044cd40
void BonusManager::AddTurretsToCP(CommandPostData& data, int iTeam)
{
    const RedPath* pPath = data.pCommandPost->GetTurretPath();
    if (pPath)
    {
        for (int i = 0; i < pPath->GetNumPoints(); ++i)
        {
            EntityDefenseGridTurret* pTurret = data.ppTurrets[i];
            if (!pTurret)
            {
                const PblVector3& vPosition = pPath->GetPointPosition(i);
                D3DXQUATERNION qRotation;
                PblMatrix matrix;
                D3DXMatrixRotationQuaternion(reinterpret_cast<D3DXMATRIX*>(&matrix),
                                             D3DXQuaternionNormalize(&qRotation, reinterpret_cast<const D3DXQUATERNION*>(&pPath->GetPointRotation(i))));
                matrix.m[3][0] = vPosition.x;
                matrix.m[3][1] = vPosition.y;
                matrix.m[3][2] = vPosition.z;
                matrix.m[3][3] = 1.0f;
                data.ppTurrets[i] = MakeNewAutoturret(matrix, iTeam);
            }
            else if (GetTeam(pTurret) != iTeam)
            {
                delete AsEntity(pTurret);
                data.ppTurrets[i] = 0;
            }
        }
    }
    else
    {
        EntityDefenseGridTurret* pTurret = data.ppTurrets[0];
        if (!pTurret)
        {
            data.ppTurrets[0] = MakeNewAutoturret(data.pCommandPost->GetMatrix(), iTeam);
        }
        else if (GetTeam(pTurret) != iTeam)
        {
            delete AsEntity(pTurret);
            data.ppTurrets[0] = 0;
        }
    }
}

// FUNCTION: SWBF2 0x0044ce90
void BonusManager::RemoveTurretsFromCP(CommandPostData& data)
{
    const RedPath* pPath = data.pCommandPost->GetTurretPath();
    if (pPath)
    {
        for (int i = 0; i < pPath->GetNumPoints(); ++i)
        {
            if (data.ppTurrets[i])
            {
                delete AsEntity(data.ppTurrets[i]);
                data.ppTurrets[i] = 0;
            }
        }
    }
    else if (data.ppTurrets[0])
    {
        delete AsEntity(data.ppTurrets[0]);
        data.ppTurrets[0] = 0;
    }
}

// FUNCTION: SWBF2 0x0044cf00
EntityDefenseGridTurret* BonusManager::MakeNewAutoturret(const PblMatrix& matrix, int iTeam)
{
    EntityClass* pClass = EntityClass::Find(0x07673219 /* "com_bldg_inf_defenseturret" */);
    if (!pClass || !pClass->IsRtti(EntityDefenseGridTurretClass::GetRtti()))
    {
        return 0;
    }

    EntityDesc desc;
    desc.mMatrix = matrix;
    Entity* pEntity = pClass->Build(desc);
    if (pEntity)
    {
        GameObject* pObject = (EntityDefenseGridTurret*)pEntity;
        pObject->SetTeam(iTeam);
        pObject->SetPerceivedTeam(iTeam);
        pEntity->Init();
    }
    return reinterpret_cast<EntityDefenseGridTurret*>(pEntity);
}

// FUNCTION: SWBF2 0x0044d050
void BonusManager::PlayTeamBonusVO(unsigned int uBonus, int iTeam)
{
    char acName[128] = "team_bonus_";

    switch (uBonus)
    {
    case 0x85ad826d: /* "team_bonus_energy_boost" */ strlcat(acName, "energy_boost", sizeof(acName)); break;
    case 0x56e2ce71: /* "team_bonus_sensor_array" */ strlcat(acName, "sensor_array", sizeof(acName)); break;
    case 0x96f36950: /* "team_bonus_garrison" */ strlcat(acName, "garrison", sizeof(acName)); break;
    case 0xbb03442e: /* "team_bonus_advanced_blasters" */ strlcat(acName, "advanced_blasters", sizeof(acName)); break;
    case 0xc10b9cdc: /* "team_bonus_bacta_tanks" */ strlcat(acName, "bacta_tanks", sizeof(acName)); break;
    case 0xc81956e6: /* "team_bonus_supplies" */ strlcat(acName, "supplies", sizeof(acName)); break;
    case 0xd265e905: /* "team_bonus_sabotage" */ strlcat(acName, "sabotage", sizeof(acName)); break;
    case 0xd6a6e644: /* "team_bonus_garrison_used_by" */ strlcat(acName, "garrison_used_by", sizeof(acName)); break;
    case 0xddb212e1: /* "team_bonus_combat_shielding" */ strlcat(acName, "combat_shielding", sizeof(acName)); break;
    case 0xde68cb69: /* "team_bonus_autoturrets" */ strlcat(acName, "autoturrets", sizeof(acName)); break;
    case 0xeac1e9d4: /* "team_bonus_leader" */ strlcat(acName, "leader", sizeof(acName)); break;
    default: return;
    }

    for (int i = 1; i <= 2; ++i)
    {
        Team* pTeam = Team::sTeams[i];
        if (!Team::sTeams[iTeam] || !pTeam)
        {
            continue;
        }

        if (i == iTeam)
        {
            strlcat(acName, "_us_", sizeof(acName));
        }
        else
        {
            strlcat(acName, "_them_", sizeof(acName));
        }
        switch (pTeam->mSide)
        {
        case 2: strlcat(acName, "imp", sizeof(acName)); break;
        case 3: strlcat(acName, "rep", sizeof(acName)); break;
        case 4: strlcat(acName, "cis", sizeof(acName)); break;
        default: strlcat(acName, "all", sizeof(acName)); break;
        }

        NetGame::CreateEvent_PlayVoiceOver(PblHash(acName), 1 << i);

        if (i == iTeam)
        {
            acName[strlen(acName) - 7] = '\0';
        }
        else
        {
            acName[strlen(acName) - 9] = '\0';
        }
    }
}
