#include "AmmoCounter.h"
#include "PopupText.h"
#include "PerformanceTimer.h"
#include "PebbleFL/Common/PblCrtTrig.h"
#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "GameLoop.h"
#include "HDREffect.h"
#include "SimCadence.h"
#include "AutomationTest.h"
#include "pcCrash.h"
#include "RiderLink.h"
#include "RedEngineFL/Application/pc/pcFrameLimiter.h"
#include "SkyManager.h"
#include "BootDisplay.h"
#include "RedEngineFL/Application/RedTerrain.h"
#include "RedEngineFL/Application/pc/pcRedShadowProxy.h"
#include "BoundaryManager.h"
#include "CameraManager.h"
#include "CaptureDisplay.h"
#include "ChangeClassDisplay.h"
#include "ChatMessageDisplay.h"
#include "EndDisplay.h"
#include "Entity.h"
#include "EntityDoor.h"
#include "EnergyBar.h"
#include "EntitySound.h"
#include "EntityTerrain.h"
#include "FirstPerson.h"
#include "FishEffect.h"
#include "EntityWater.h"
#include "BirdEffect.h"
#include "FlagItem.h"
#include "FLGuiManager.h"
#include "UiHud.h"
#include "UiSystem.h"
#include "FLInputManager.h"
#include "GameMemory.h"
#include "GameSound.h"
#include "Weapon.h"
#include "WeaponMelee.h"
#include "Ordnance.h"
#include "OrdnanceBeacon.h"
#include "OrdnanceBeam.h"
#include "OrdnanceBullet.h"
#include "OrdnanceFatRay.h"
#include "OrdnanceGrenade.h"
#include "OrdnanceHaywire.h"
#include "OrdnanceLaser.h"
#include "OrdnanceMeleeThrow.h"
#include "OrdnanceMissile.h"
#include "OrdnanceShell.h"
#include "OrdnanceSticky.h"
#include "WeaponAreaEffect.h"
#include "WeaponBinoculars.h"
#include "WeaponCannon.h"
#include "WeaponCatapult.h"
#include "WeaponDestruct.h"
#include "WeaponDetonator.h"
#include "WeaponDisguise.h"
#include "WeaponDispenser.h"
#include "WeaponGrapplingHook.h"
#include "WeaponGrenade.h"
#include "WeaponInvisibility.h"
#include "WeaponLaser.h"
#include "WeaponLauncher.h"
#include "WeaponMeleeThrow.h"
#include "WeaponRemote.h"
#include "WeaponRepair.h"
#include "WeaponShield.h"
#include "WeaponTowCable.h"
#include "GameState.h"
#include "HeroMessageDisplay.h"
#include "HUDEventQueue.h"
#include "HUDEditor.h"
#include "HUDElement.h"
#include "HUDManager.h"
#include "LockOnManager.h"
#include "MissionPlayList.h"
#include "BonusManager.h"
#include "SoldierAnimatorLowRes.h"
#include "VehicleSpawn.h"
#include "ItemTimerDisplay.h"
#include "LoadDisplay.h"
#include "LuaHelper.h"
#include "LuaMemory.h"
#include "MessageDisplay.h"
#include "NameDisplay.h"
#include "NetGame.h"
#include "OrdnanceGrapplingHook.h"
#include "OrdnanceTowCable.h"
#include "PauseMenu.h"
#include "NetSetup.h"
#include "PlayerProfile.h"
#include "QOSDisplay.h"
#include "ReticuleDisplay.h"
#include "ScopeDisplay.h"
#include "ShellLoop.h"
#include "SideNames.h"
#include "SoldierAnimationBank.h"
#include "SoldierAnimatorClass.h"
#include "SoundDebugDisplay.h"
#include "SpaceAssault.h"
#include "SpawnManager.h"
#include "SpectatorDisplay.h"
#include "StatIconDisplay.h"
#include "StatusDisplay.h"
#include "TargetManager.h"
#include "Team.h"
#include "NetComm.h"
#include "ToolTips.h"
#include "ProceduralAnimation.h"
#include "VoiceOverManager.h"
#include "Battlefront2/Platform/Pc/pcSpawnDisplay.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblRandom.h"
#include "RedEngineFL/input/RedKeyboard.h"
#include "RedEngineFL/movie/pc/pcRedMoviePlayer.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "PebbleFL/Common/PblTimeBase.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedIFScreen.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Memory/RedMemoryPool.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"
#include "RedEngineFL/Util/RedSceneManager.h"
#include "SoundFL/source/sndbus.h"
#include "SoundFL/source/sndsoundstream.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "RedEngineFL/Graphics/RedCamera.h"
#include "AIDifficulty.h"
#include "AIUtil.h"
#include "Character.h"
#include "CollisionObject.h"
#include "CommandFlyer.h"
#include "CommandLine.h"
#include "ControllerManager.h"
#include "FlashyTextElement.h"
#include "GameMusic.h"
#include "GameSoundEngine.h"
#include "LuaCallbacks.h"
#include "MedalsMgr.h"
#include "MotionBlurEffect.h"
#include "Music.h"
#include "ScreenTransition.h"
#include "Thread.h"

#include <stdio.h>
#include <time.h>
#include <windows.h>
#include "PauseMenu.h"
#include "PlayerStats.h"
#include "RedEngineFL/Util/RedWarning.h"
#include "RedEngineFL/Util/RedLog.h"
#include "SimDigest.h"
#include "CollisionDump.h"
#include "SoldierTrace.h"
#include "RedEngineFL/Memory/RedMemoryReport.h"
#include "ParticleEmitter.h"
#include "ParticleEmitterInfo.h"
#include "ParticleEmitterObject.h"
#include "ParticleTransformer.h"
#include "LetterboxEffect.h"
#include "VideoEffect.h"
#include "EntityDroid.h"
#include "EntityLight.h"
#include "EntityMine.h"
#include "EntityPortableTurret.h"
#include "EntitySoldier.h"
#include "EntitySoundStatic.h"
#include "EntitySoundStream.h"
#include "LightFlash.h"
#include "LightningBoltEffect.h"
#include "MountedTurret.h"
#include "PassengerSlot.h"
#include "PlayerController.h"
#include "PowerupItem.h"
#include "StickInfo.h"
#include "TeamAssist.h"
#include "Battlefront2/Platform/Pc/pcProgress.h"

namespace MissionTimer
{
    void Init();
}
namespace ObjectiveManager
{
    void Init(); void DestroyAll();
}
namespace EventManager
{
    void Init(); void Cleanup();
}

namespace Lua_Callbacks
{
    void Cleanup();
}
namespace RedMissionLog
{
    bool Enabled();
}


namespace AIDebug
{
    void Create();
}
namespace TeamManager
{
    void Init();
}

void InitMouseCursor();
extern float netSecondsPerTurn;
extern int netCurMaxPlayers;
extern HWND hGlobalWnd;
extern double gSoundClockTime;

// FUNCTION: SWBF2 0x005337a0
void UpdateDedicatedNoRender()
{
    HDC hDC = GetDC(hGlobalWnd);
    RECT rect;
    rect.bottom = RedInterfaceScreen::s_screenFull.m_uiHeightInPixels;
    rect.left = 0;
    rect.right = RedInterfaceScreen::s_screenFull.m_uiWidthInPixels;
    rect.top = 0;
    char acText[1024] = "";
    FillRect(hDC, &rect, (HBRUSH)GetStockObject(WHITE_BRUSH));
    HGDIOBJ hOldFont = SelectObject(hDC, GetStockObject(ANSI_FIXED_FONT));

    char acLine[512];
    _snprintf(acLine, sizeof(acLine) - 1, "Game: %s\n", NetSetup::GetHostName());
    acLine[sizeof(acLine) - 1] = 0;
    strlcat(acText, acLine, sizeof(acText));
    _snprintf(acLine, sizeof(acLine) - 1, "Mission: %s\n", GameLoop::mMissionScript);
    acLine[sizeof(acLine) - 1] = 0;
    strlcat(acText, acLine, sizeof(acText));

    Team* pFirstTeam = Team::sTeams[1];
    Team* pSecondTeam = Team::sTeams[2];
    const unsigned short* pTeam1 = pFirstTeam ? pFirstTeam->GetName() : 0;
    const unsigned short* pTeam2 = pSecondTeam ? pSecondTeam->GetName() : 0;
    if (pTeam1 && pTeam2)
    {
        char acTeam1[128];
        char acTeam2[128];
        PblUnicode::ustrncnv(acTeam1, pTeam1, sizeof(acTeam1) / sizeof(acTeam1[0]));
        PblUnicode::ustrncnv(acTeam2, pTeam2, sizeof(acTeam2) / sizeof(acTeam2[0]));
        _snprintf(acLine, sizeof(acLine) - 1, "Teams: %s vs %s\n", acTeam1, acTeam2);
        acLine[sizeof(acLine) - 1] = 0;
        strlcat(acText, acLine, sizeof(acText));
    }
    if (Team::sTeams[1] && Team::sTeams[2])
    {
        int iCount1, iCount2, iLimit1, iLimit2;
        bool bLimits, bPoints;
        NetGame::GetScore(&iCount1, &iCount2, &iLimit1, &iLimit2, &bLimits, &bPoints);
        _snprintf(acLine, sizeof(acLine) - 1, "Score: %d to %d\n", iCount1, iCount2);
        acLine[sizeof(acLine) - 1] = 0;
        strlcat(acText, acLine, sizeof(acText));
    }

    const int iSeconds = (int)((float)NetGame::GetTurnNumber() * netSecondsPerTurn);
    _snprintf(acLine, sizeof(acLine) - 1, "Time: %dm%ds\n", iSeconds / 60, iSeconds % 60);
    acLine[sizeof(acLine) - 1] = 0;
    strlcat(acText, acLine, sizeof(acText));

    _snprintf(acLine, sizeof(acLine) - 1, "Players: { ");
    acLine[sizeof(acLine) - 1] = 0;
    strlcat(acText, acLine, sizeof(acText));
    int iPlayers = 0;
    for (int i = 0; i < netCurMaxPlayers; ++i)
    {
        if (!NetComm::IsConnected(i))
        {
            continue;
        }
        ++iPlayers;
        _snprintf(acLine, sizeof(acLine) - 1, "'%s' ", NetGame::GetPlayerName(i));
        acLine[sizeof(acLine) - 1] = 0;
        strlcat(acText, acLine, sizeof(acText));
    }
    _snprintf(acLine, sizeof(acLine) - 1, "} (%d)\n", iPlayers);
    acLine[sizeof(acLine) - 1] = 0;
    strlcat(acText, acLine, sizeof(acText));

    DrawTextA(hDC, acText, (int)strlen(acText), &rect, DT_WORDBREAK);
    SelectObject(hDC, hOldFont);
    ReleaseDC(hGlobalWnd, hDC);
}

extern bool gAttractMode;

namespace FLRenderer
{
void AddInterfaceElement(unsigned int hView, RedScreenGroupElement* pElement, float fX, float fY,
                         bool bFlag);
void AddInterfaceElement(RedScreenGroupElement* pElement, float fX, float fY, bool bFlag);

void RemoveInterfaceElement(unsigned int uiView, RedScreenGroupElement* pGroup);
void RemoveInterfaceElement(RedScreenGroupElement* pGroup);
}

extern bool netHeroUnlocked[3];
extern bool netHeroFirstUnlocked[3];

// GLOBAL: SWBF2 0x007e8ffc
int PlayerController::sEnabled = -1;



// GLOBAL: SWBF2 0x01e560e0
// GameLoop::mMissionScript
char GameLoop::mMissionScript[64];
// GLOBAL: SWBF2 0x01e56044
unsigned int GameLoop::mMissionScriptHash;
// GLOBAL: SWBF2 0x01e5605e
// GameLoop::sPauseMode
bool GameLoop::sPauseMode;

bool GameLoop::sFreeCameraPause;

// GLOBAL: SWBF2 0x01e5600b
bool GameLoop::sFreeMode;

// GLOBAL: SWBF2 0x01e56132
bool GameLoop::gInvincible;

// GLOBAL: SWBF2 0x01e56060
char GameLoop::mWorldFileName[64];
// GLOBAL: SWBF2 0x01e560a0
char GameLoop::mTerrainFileName[64];
// GLOBAL: SWBF2 0x01e5600a
bool GameLoop::sGameOver;

// GLOBAL: SWBF2 0x007e666c
bool GameLoop::_bFirstPersonEnabled = true;

// GLOBAL: SWBF2 0x007e668c
// GameLoop::mNumCameras
unsigned int GameLoop::mNumCameras = 1;

// GLOBAL: SWBF2 0x01ec1000
PblTimeBase::Stamp GameLoop::sMissionTime;

// GLOBAL: SWBF2 0x01e56040
float GameLoop::DedicatedMsgX;
// GLOBAL: SWBF2 0x01e5602c
float GameLoop::DedicatedMsgY;

float GameLoop::DedicatedMsgDX = 8.0f;
float GameLoop::DedicatedMsgDY = 8.0f;

// GLOBAL: SWBF2 0x01e56030
bool GameLoop::mShowTeamPoints[2];

// GLOBAL: SWBF2 0x01e56033
bool GameLoop::mbMetagameRules;

// SYNTHETIC: SWBF2 0x00403c70
// `dynamic initializer for 'GameLoop::mAttractGroup''
// SYNTHETIC: SWBF2 0x007689f0
// `dynamic atexit destructor for 'GameLoop::mAttractGroup''

// GLOBAL: SWBF2 0x01ec0ea0
// GameLoop::mAttractGroup
RedScreenGroupElement GameLoop::mAttractGroup;
// SYNTHETIC: SWBF2 0x00403c90
// `dynamic initializer for 'GameLoop::mAttractInfoText''
// SYNTHETIC: SWBF2 0x00768a00
// `dynamic atexit destructor for 'GameLoop::mAttractInfoText''

// GLOBAL: SWBF2 0x01ec10b0
// GameLoop::mAttractInfoText
RedTextElement GameLoop::mAttractInfoText;
// SYNTHETIC: SWBF2 0x00403cb0
// `dynamic initializer for 'GameLoop::mDedicatedGroup''
// SYNTHETIC: SWBF2 0x00768a10
// `dynamic atexit destructor for 'GameLoop::mDedicatedGroup''

// GLOBAL: SWBF2 0x01ec0d40
// GameLoop::mDedicatedGroup
RedScreenGroupElement GameLoop::mDedicatedGroup;
// SYNTHETIC: SWBF2 0x00403cd0
// `dynamic initializer for 'GameLoop::mDedicatedTitleText''
// SYNTHETIC: SWBF2 0x00768a20
// `dynamic atexit destructor for 'GameLoop::mDedicatedTitleText''

// GLOBAL: SWBF2 0x01ec0de0
// GameLoop::mDedicatedTitleText
RedTextElement GameLoop::mDedicatedTitleText;
// SYNTHETIC: SWBF2 0x00403cf0
// `dynamic initializer for 'GameLoop::mDedicatedTeam1Text''
// SYNTHETIC: SWBF2 0x00768a30
// `dynamic atexit destructor for 'GameLoop::mDedicatedTeam1Text''

// GLOBAL: SWBF2 0x01ec0c80
// GameLoop::mDedicatedTeam1Text
RedTextElement GameLoop::mDedicatedTeam1Text;
// SYNTHETIC: SWBF2 0x00403d10
// `dynamic initializer for 'GameLoop::mDedicatedTeam2Text''
// SYNTHETIC: SWBF2 0x00768a40
// `dynamic atexit destructor for 'GameLoop::mDedicatedTeam2Text''

// GLOBAL: SWBF2 0x01ec0f40
// GameLoop::mDedicatedTeam2Text
RedTextElement GameLoop::mDedicatedTeam2Text;
// SYNTHETIC: SWBF2 0x00403d30
// `dynamic initializer for 'GameLoop::mWaitMessageGroup''
// SYNTHETIC: SWBF2 0x00768a50
// `dynamic atexit destructor for 'GameLoop::mWaitMessageGroup''

// GLOBAL: SWBF2 0x01ec1010
// GameLoop::mWaitMessageGroup
RedScreenGroupElement GameLoop::mWaitMessageGroup;
// SYNTHETIC: SWBF2 0x00403d50
// `dynamic initializer for 'GameLoop::mWaitTextElement''
// SYNTHETIC: SWBF2 0x00768a60
// `dynamic atexit destructor for 'GameLoop::mWaitTextElement''

// GLOBAL: SWBF2 0x01ec1170
// GameLoop::mWaitTextElement
RedTextElement GameLoop::mWaitTextElement;

// GLOBAL: SWBF2 0x01e56050
float GameLoop::sSystemDeltaTime;
// GLOBAL: SWBF2 0x01e56038
float GameLoop::clientInputAcc;
// GLOBAL: SWBF2 0x01e56048
float GameLoop::clientTimePrev;
// GLOBAL: SWBF2 0x01e5603c
float GameLoop::mWaitTimer;



// GLOBAL: SWBF2 0x01e56130

bool sMissionTimeInitialized;
// GLOBAL: SWBF2 0x01e56134

bool sInitCompleteFlag;

// GLOBAL: SWBF2 0x01e56135

bool sLoadLowDetailModels;


    // GLOBAL: SWBF2 0x01e56133
    bool GameLoop::gUnlimitedAmmo;

// GLOBAL: SWBF2 0x01e57722

bool sMissionActive;

    // GLOBAL: SWBF2 0x01e5605c
    bool GameLoop::sShowStats;



    // GLOBAL: SWBF2 0x01e5605d
    bool GameLoop::mbHistoricalRules;


    // GLOBAL: SWBF2 0x01e56009
    bool GameLoop::sQuitRequested;


    // GLOBAL: SWBF2 0x01e56124
    unsigned int GameLoop::sQuitTurn;

// GLOBAL: SWBF2 0x01e56128

unsigned int sMissionTurnCounter;

    // GLOBAL: SWBF2 0x01e56024
    float GameLoop::sGameOverDelayTimer;

// GLOBAL: SWBF2 0x01e56028

unsigned int sPendingClientTurns;
// GLOBAL: SWBF2 0x01e56034

unsigned int sPendingHostTurns;


    // GLOBAL: SWBF2 0x01e56120
    float GameLoop::mAttractModeTime;


class EndTimer
{
public:
    void Start(float fTime) { timer = fTime; }
    void Update(float fDeltaTime) { timer -= fDeltaTime; }
    bool IsFinished() { return timer <= 0.0f; }

    float timer;
};
 

// GLOBAL: SWBF2 0x01e5604c
EndTimer endTimer;

// GLOBAL: SWBF2 0x01e5612c
float gPrevFrameTime;


    // GLOBAL: SWBF2 0x01e56054
    float GameLoop::sDeltaTime;


    


inline void SoldierAnimatorClass::PostLoad()
{
    if (sInstance)
    {
        sInstance->_PostLoad();
    }
}

void CaptureDisplay::InitAll()
{
    sInstance[0]->Init();
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}

void BootDisplay::InitAll()
{
    sInstance[0]->Init();
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}

void SpectatorDisplay::InitAll()
{
    sInstance[0]->Init();
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}

void ReticuleDisplay::BindAll()
{
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}

void HeroMessageDisplay::InitAll()
{
    sInstance[0]->Init();
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}

void ScopeDisplay::InitAll()
{
    sInstance[0]->Init();
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}

void StatusDisplay::InitAll()
{
    sInstance[0]->Init();
    for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        sInstance[i]->Bind(i);
    }
}


    


    

namespace TeamManager
{
    void UpdatePositions();
}
namespace HUD
{
namespace Manager
{
void Update(float fDeltaTime);
}
}
namespace PlayerPrefs
{
    int FindByViewport(int iValue);
}
namespace HUD
{
namespace GameEvents
{
void Update(float fDeltaTime);
}
}
namespace SaveGameManager
{
    void Update(float fDeltaTime);
}

    


extern int g_InGameMoviePlayerState;
void StopInGameMoviePlay();
extern PblPerformanceTimer frameTimer;
extern FlashyTextManager sFlashyTextManagerInstance;

extern float netSecondsPerTurn;
extern bool netFrameLock;
extern bool netIsClient;
extern int netMinPlayersToAutoLaunchDedicated;

static const float END_DISPLAY_TIME = 5.0f;

static unsigned int suFrameTick = 0;
static unsigned int suFrameTickFrame = 0;
static bool sbFrameTickSeeded = false;
static SimCadence sFrameTickCadence;

static void AdvanceFrameTick()
{
    const unsigned int uiFrame = (unsigned int)RedRenderer::GetFrameNumber();
    if (!sbFrameTickSeeded)
    {
        suFrameTick = uiFrame;
        suFrameTickFrame = uiFrame;
        sFrameTickCadence.Reset(SimCadence::Now());
        sbFrameTickSeeded = true;
        return;
    }
    const unsigned int uiGap = uiFrame - suFrameTickFrame;
    suFrameTickFrame = uiFrame;
    if (uiGap != 0)
    {
        const unsigned int n = sFrameTickCadence.Take(SimCadence::Turns(1, kSimCadenceRate), uiGap);
        suFrameTick += n;
        if (n != 0)
        {
            SimCadence::Note(FRAMESTAT_TICK, (float)n, 0.0f);
        }
    }
}

unsigned int GameLoop::GetFrameTick()
{
    if (sbFrameTickSeeded)
    {
        return suFrameTick;
    }
    return (unsigned int)RedRenderer::GetFrameNumber();
}



// FUNCTION: SWBF2 0x00530ea0
float GameLoop::GetMissionTime()
{
    if (sMissionTimeInitialized)
    {
        return sMissionTime.GetElapsed();
    }
    return 0.0f;
}

// FUNCTION: SWBF2 0x00530ed0
bool GameLoop::IsGameOver()
{
    return sGameOver;
}

// FUNCTION: SWBF2 0x005334d0
void GameLoop::Pause()
{
    sPauseMode = true;
}

// FUNCTION: SWBF2 0x005334e0
void GameLoop::Resume()
{
    sPauseMode = false;
    sFreeCameraPause = false;
}






static unsigned int sDisplayGeneration;

static void SyncDisplayLayout()
{
    unsigned int uiGeneration = RedRenderer::pcGetDisplayGeneration();
    if (uiGeneration == sDisplayGeneration)
    {
        return;
    }
    sDisplayGeneration = uiGeneration;
    FLRenderer::RefreshViewScreens();
    float fCamera = 0.0f;
    if (CameraManager::sInstance)
    {
        CameraManager::sInstance->RefreshAspect();
        RedCamera* pCamera = CameraManager::sInstance->GetNumCameras() > 0
                                 ? CameraManager::sInstance->GetCamera(0)
                                 : 0;
        if (pCamera && pCamera->_fUnzoomedTanHalfFOVWidth != 0.0f)
        {
            fCamera = pCamera->_fUnzoomedTanHalfFOVHeight / pCamera->_fUnzoomedTanHalfFOVWidth;
        }
    }
    HUD::Manager::RefreshViewport();
    unsigned int uiViewW = 0;
    unsigned int uiViewH = 0;
    if (FLRenderer::mViewCount > 0 && FLRenderer::m_pViewInterfaceScreen[0])
    {
        uiViewW = FLRenderer::m_pViewInterfaceScreen[0]->m_uiWidthInPixels;
        uiViewH = FLRenderer::m_pViewInterfaceScreen[0]->m_uiHeightInPixels;
    }
    LOG(LogRender, Inform,
        "Display relayout generation=%u screen=%ux%u view=%ux%u hud=%dx%d aspect=%.4f "
        "camera=%.4f",
        uiGeneration, RedInterfaceScreen::GetScreenWidth(), RedInterfaceScreen::GetScreenHeight(),
        uiViewW, uiViewH, (int)HUD::Element::GetViewportWidth(),
        (int)HUD::Element::GetViewportHeight(), RedRenderer::GetScreenAspectRatio(), fCamera);
    PCCRASH_TEST_ONLY(pcCrash::NoteRelayout(RedInterfaceScreen::GetScreenWidth(), RedInterfaceScreen::GetScreenHeight(),
                                            uiViewW, uiViewH, (int)HUD::Element::GetViewportWidth(),
                                            (int)HUD::Element::GetViewportHeight(), RedRenderer::GetScreenAspectRatio(),
                                            fCamera));
    RedInterfaceScreen::RequestRectLog();
}

static bool sbRunningLogged;
static unsigned int suDigestTurns;
static bool sbDigestLogged;
static bool sbExitPosted;
static bool sbRunComplete;
static int siRunExitCode;

extern int pcWidth;
extern int pcHeight;

static bool sbLayoutDumpWritten;
static unsigned int suLayoutDumpLastTurn;
static unsigned int suLayoutDumpIdleUpdates;
static const unsigned int kuLayoutDumpIdleLimit = 10000;

void GameLoop::RefuseLayoutDump(const char* pcWhy)
{
    if (gLayoutDumpTurn && !sbLayoutDumpWritten)
    {
        LOG(LogCore, Error, "Layout dump: %s", pcWhy);
        _exit(3);
    }
}

static void CheckLayoutDump()
{
    if (sbLayoutDumpWritten || sbExitPosted)
    {
        return;
    }
    if (NetGame::IsEnabled() && !NetGame::IsHost())
    {
        GameLoop::RefuseLayoutDump("a network client does not run the simulation turns");
    }
    if (suDigestTurns != suLayoutDumpLastTurn)
    {
        suLayoutDumpLastTurn = suDigestTurns;
        suLayoutDumpIdleUpdates = 0;
    }
    else if (++suLayoutDumpIdleUpdates >= kuLayoutDumpIdleLimit)
    {
        LOG(LogCore, Error, "Layout dump: no simulation turn in %u updates, stopped at turn %u",
            suLayoutDumpIdleUpdates, suDigestTurns);
        _exit(3);
    }
}

static void WriteLayoutDump()
{
    if (sbLayoutDumpWritten || sbExitPosted || suDigestTurns < (unsigned int)gLayoutDumpTurn)
    {
        return;
    }
    const IFScreen* pScreen = IFScreen::GetCurScreen(0);
    const char* pcScreen = pScreen && pScreen->GetNameStr()[0] ? pScreen->GetNameStr() : "-";
    if (gLayoutDumpScreen[0] && _stricmp(pcScreen, gLayoutDumpScreen) != 0)
    {
        if (suDigestTurns >= (unsigned int)gLayoutDumpTurn + 600)
        {
            LOG(LogCore, Error, "Layout dump: screen %s not current by turn %u, current screen %s",
                gLayoutDumpScreen, suDigestTurns, pcScreen);
            _exit(3);
        }
        return;
    }
    const unsigned int uiWidth = RedInterfaceScreen::GetScreenWidth();
    const unsigned int uiHeight = RedInterfaceScreen::GetScreenHeight();
    if (pcWidth && (uiWidth != (unsigned int)pcWidth || uiHeight != (unsigned int)pcHeight))
    {
        LOG(LogCore, Error, "Layout dump: screen is %ux%u, -resolution asked for %dx%d", uiWidth,
            uiHeight, pcWidth, pcHeight);
        _exit(3);
    }
    FILE* pFile = fopen(gLayoutDumpPath, "w");
    if (!pFile)
    {
        LOG(LogCore, Error, "Layout dump: cannot write %s", gLayoutDumpPath);
        _exit(3);
    }
    fprintf(pFile, "screen %u %u hudscale %u hudwidth %u mission %s turn %u ifscreen %s\n", uiWidth,
            uiHeight, DisplayCfg::gDisplay.uiHudScale, RedInterfaceScreen::GetHudWidthPercent(),
            GameLoop::mMissionScript[0] ? GameLoop::mMissionScript : "-", suDigestTurns, pcScreen);
    for (HUD::Element* pElement = HUD::Element::GetFirst(); pElement;
         pElement = HUD::Element::GetNext(pElement))
    {
        const HUD::Item::Factory* pFactory = pElement->GetFactory();
        const char* pcFactory = pFactory ? pFactory->GetName() : 0;
        const char* pcName = pElement->GetName();
        fprintf(pFile, "hud %p %s %s\n", (void*)&pElement->GetRedInterfaceElement(),
                pcFactory ? pcFactory : "-", pcName ? pcName : "-");
    }
    RedInterfaceScreen::DumpLayout(pFile);
    fclose(pFile);
    sbLayoutDumpWritten = true;
    LOG(LogCore, Inform, "Layout dump written turn=%u screen=%s file=%s", suDigestTurns, pcScreen,
        gLayoutDumpPath);
    GameLoop::PostRunComplete();
}

int GameLoop::EndRun()
{
    if (gLayoutDumpTurn && !sbLayoutDumpWritten)
    {
        LOG(LogCore, Error, "Layout dump: the run ended at turn %u before the dump was written",
            suDigestTurns);
        if (siRunExitCode == 0)
        {
            siRunExitCode = 3;
        }
    }
    if (sbRunComplete)
    {
        LOG(LogCore, Inform, "Frames count=%d", RedLog::gFrame);
        LOG(LogCore, Inform, "**** TEST COMPLETE. EXIT CODE: %d ****", siRunExitCode);
    }
#ifdef OPENSWBF2_RIDERLINK
    RiderLink::Stop();
#endif
    return siRunExitCode;
}

void GameLoop::SetRunExitCode(int iCode)
{
    if (siRunExitCode == 0)
    {
        siRunExitCode = iCode;
    }
}

void GameLoop::PostRunComplete()
{
    sbExitPosted = true;
    if (!sbRunComplete)
    {
        sbRunComplete = true;
#ifdef OPENSWBF2_TEST
        siRunExitCode = AutomationTest::RunRequested(siRunExitCode);
#endif
    }
    if (hGlobalWnd)
    {
        PostMessageA(hGlobalWnd, WM_CLOSE, 0, 0);
    }
    else
    {
        GameLoop::sQuitRequested = true;
    }
}

#ifdef OPENSWBF2_TEST
static int siRepeatsDone;
static bool sbRepeatStopped;
static bool sbRepeatPending;

bool GameLoop::TakeRepeatPending()
{
    const bool bPending = sbRepeatPending;
    sbRepeatPending = false;
    return bPending;
}
#endif

// FUNCTION: SWBF2 0x00530ee0
int GameLoop::Init()
{
    sDisplayGeneration = RedRenderer::pcGetDisplayGeneration();
    sMissionTimeInitialized = false;
    SimCadence::ResetStats();
    sbFrameTickSeeded = false;
    for (int i = 0; i < 3; ++i)
    {
        netHeroUnlocked[i] = false;
        netHeroFirstUnlocked[i] = false;
    }
    SetLastGameWinner(-1);
    SimDigest::Reset();
    SoldierTrace::Init();
    sbRunningLogged = false;
    suDigestTurns = 0;
    suLayoutDumpLastTurn = 0;
    suLayoutDumpIdleUpdates = 0;
    pcProgress::MissionStart();
#ifdef OPENSWBF2_RIDERLINK
    RiderLink::NoteMissionStart();
#endif
    sbDigestLogged = false;
    sbExitPosted = false;
    sInitCompleteFlag = true;
    sMissionActive = false;

    SetWorldFilename(0);
    SetTerrainFilename(0);

    EventManager::Init();
    Team::CreateAll();
    CameraManager::Instance()->SetNumCameras(0);
    CameraManager::Instance()->SetNumCameras(mNumCameras);

    SpawnManager::Create();
    SpawnDisplay::Create();
    PAManager::Create();
    MissionTimer::Init();
    SpaceAssault::Create();

    NetGame::EnterClient();
    MissionTimer::Init();
    VideoEffect::Init();
    LetterboxEffect::Init();
    HUD::EventQueue::Create();
    TargetManager::Init();
    ObjectiveManager::Init();
    ReticuleDisplay::Create();
    HeroMessageDisplay::Create();
    ChangeClassDisplay::Create();
    StatIconDisplay::Create();
    StatusDisplay::Create();
    MessageDisplay::Create();
    BootDisplay::Create();
    ChatMessageDisplay::Create();
    SpectatorDisplay::Create();
    ToolTipsDisplay::Create();
    CaptureDisplay::Create();
    FlagItem::Create();
    ScopeDisplay::Create();
    EndDisplay::Create();
    NameDisplay::Create();
    ItemTimerDisplay::Create();
    QOSDisplay::Create();
    VoiceOverManager::Create();
    BoundaryManager::Create();
    new SoundDebugDisplay;
    AIDebug::Create();
    NetGame::LeaveClient();

    EntitySoldier::SetupMemoryPool(600, EntitySoldier::sMemoryPool.GetSize(), EntitySoldier::sMemoryPool.GetGrow());
    EntityDroid::SetupMemoryPool(16, EntityDroid::sMemoryPool.GetSize(), EntityDroid::sMemoryPool.GetGrow());
    MountedTurret::SetupMemoryPool(50, MountedTurret::sMemoryPool.GetSize(), MountedTurret::sMemoryPool.GetGrow());
    PassengerSlot::SetupMemoryPool(0, PassengerSlot::sMemoryPool.GetSize(), PassengerSlot::sMemoryPool.GetGrow());
    PowerupItem::SetupMemoryPool(25, PowerupItem::sMemoryPool.GetSize(), PowerupItem::sMemoryPool.GetGrow());
    EntityMine::SetupMemoryPool(40, EntityMine::sMemoryPool.GetSize(), EntityMine::sMemoryPool.GetGrow());
    EntityPortableTurret::SetupMemoryPool(6, EntityPortableTurret::sMemoryPool.GetSize(), EntityPortableTurret::sMemoryPool.GetGrow());
    CommandFlyer::SetupMemoryPool(0, CommandFlyer::sMemoryPool.GetSize(), CommandFlyer::sMemoryPool.GetGrow());
    Aimer::SetupMemoryPool(100, Aimer::sMemoryPool.GetSize(), Aimer::sMemoryPool.GetGrow());
    TreeGridStack::SetupMemoryPool(550, TreeGridStack::sMemoryPool.GetSize(), TreeGridStack::sMemoryPool.GetGrow());
    Weapon::SetupMemoryPool(2400, Weapon::sMemoryPool.GetSize(), Weapon::sMemoryPool.GetGrow());
    AmmoCounter::SetupMemoryPool(2400, AmmoCounter::sMemoryPool.GetSize(), AmmoCounter::sMemoryPool.GetGrow());
    EnergyBar::SetupMemoryPool(2400, EnergyBar::sMemoryPool.GetSize(), EnergyBar::sMemoryPool.GetGrow());

    Weapon::UpdateMemoryPoolSize(sizeof(WeaponAreaEffect));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponBinoculars));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponCannon));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponDestruct));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponDetonator));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponDisguise));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponDispenser));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponGrapplingHook));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponGrenade));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponInvisibility));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponLaser));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponLauncher));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponMelee));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponMeleeThrow));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponRemote));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponRepair));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponShield));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponTowCable));
    Weapon::UpdateMemoryPoolSize(sizeof(Weapon));
    Weapon::UpdateMemoryPoolSize(sizeof(WeaponCatapult));

    StickInfo::SetupMemoryPool(60, StickInfo::sMemoryPool.GetSize(), StickInfo::sMemoryPool.GetGrow());
    Ordnance::SetupMemoryPool(120, Ordnance::sMemoryPool.GetSize(), Ordnance::sMemoryPool.GetGrow());

    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceBeacon));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceBullet));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceFatRay));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceGrapplingHook));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceGrenade));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceHaywire));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceLaser));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceMeleeThrow));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceMissile));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceShell));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceSticky));
    Ordnance::UpdateMemoryPoolSize(sizeof(OrdnanceBeam));

    LightFlash::SetupMemoryPool(16, LightFlash::sMemoryPool.GetSize(), LightFlash::sMemoryPool.GetGrow());
    EntityLight::SetupMemoryPool(100, EntityLight::sMemoryPool.GetSize(), EntityLight::sMemoryPool.GetGrow());
    LightningBoltEffectObject::SetupMemoryPool(16, LightningBoltEffectObject::sMemoryPool.GetSize(), LightningBoltEffectObject::sMemoryPool.GetGrow());
    ParticleEmitterObject::SetupMemoryPool(192, ParticleEmitterObject::sMemoryPool.GetSize(), ParticleEmitterObject::sMemoryPool.GetGrow());
    ParticleEmitterInfoData::SetupMemoryPool(1024, ParticleEmitterInfoData::sMemoryPool.GetSize(), ParticleEmitterInfoData::sMemoryPool.GetGrow());
    ParticleEmitter::SetupMemoryPool(1024, ParticleEmitter::sMemoryPool.GetSize(), ParticleEmitter::sMemoryPool.GetGrow());
    ParticleTransformer::PositionTransformer::SetupMemoryPool(1024, ParticleTransformer::PositionTransformer::sMemoryPool.GetSize(), ParticleTransformer::PositionTransformer::sMemoryPool.GetGrow());
    ParticleTransformer::SizeTransformer::SetupMemoryPool(1024, ParticleTransformer::SizeTransformer::sMemoryPool.GetSize(), ParticleTransformer::SizeTransformer::sMemoryPool.GetGrow());
    ParticleTransformer::RotationTransformer::SetupMemoryPool(0, ParticleTransformer::RotationTransformer::sMemoryPool.GetSize(), ParticleTransformer::RotationTransformer::sMemoryPool.GetGrow());
    ParticleTransformer::ColorTransformer::SetupMemoryPool(1536, ParticleTransformer::ColorTransformer::sMemoryPool.GetSize(), ParticleTransformer::ColorTransformer::sMemoryPool.GetGrow());
    EntitySoundStatic::SetupMemoryPool(112, EntitySoundStatic::sMemoryPool.GetSize(), EntitySoundStatic::sMemoryPool.GetGrow());
    EntitySoundStream::SetupMemoryPool(30, EntitySoundStream::sMemoryPool.GetSize(), EntitySoundStream::sMemoryPool.GetGrow());
    SoundSpaceRegion::SetupMemoryPool(30, SoundSpaceRegion::sMemoryPool.GetSize(), SoundSpaceRegion::sMemoryPool.GetGrow());
    PlayerController::SetupMemoryPool(64, PlayerController::sMemoryPool.GetSize(), PlayerController::sMemoryPool.GetGrow());
    TeamAssist::SetupMemoryPool(64, TeamAssist::sMemoryPool.GetSize(), TeamAssist::sMemoryPool.GetGrow());

    EntityEx::InitFind();
    TeamManager::Init();
    SoldierAnimationBank::Reset();
    EntityDoor::ResetDoorList();

    if (Snd::Bus* pBus = Snd::Bus::FindByHashID(0x985c8f54 /* "ingame" */))
    {
        pBus->Fade(0.0f, 0.0f, -1.0f);
    }

    LuaHelper::InitState();
    LuaHelper::CallProc("ScriptInit");
    SpawnManager::Instance()->SetupSoldierMemoryPool();
    RedShadowProxy::CleanUp();
    RedTerrain::Activate();
    GuiManager::InitAll();
    new EntityTerrain;
    new EntityWater;
    GameSound::SetupDeferred();
    LoadDisplay::Instance()->End();
    WeaponMelee::PostLoad();
    SoldierAnimatorClass::PostLoad();
    FirstPerson::InitPlatform();
    GameMemory::ReleaseTempHeap();
    NetGame::CreateClient();

    bool bOneWorldHost = NetGame::IsEnabled() && NetGame::IsHost() && NetGame::IsOneWorld();
    if (!bOneWorldHost)
    {
        NetGame::EnterClient();
    }

    unsigned int i;

    CaptureDisplay::sInstance[0]->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        CaptureDisplay::sInstance[i]->Bind(i);
    }
    BootDisplay::sInstance[0]->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        BootDisplay::sInstance[i]->Bind(i);
    }
    ChatMessageDisplay::Instance()->Init();
    SpectatorDisplay::sInstance[0]->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        SpectatorDisplay::sInstance[i]->Bind(i);
    }
    ToolTipsDisplay::sInstance->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        ReticuleDisplay::sInstance[i]->Bind(i);
    }
    HeroMessageDisplay::sInstance[0]->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        HeroMessageDisplay::sInstance[i]->Bind(i);
    }
    ScopeDisplay::sInstance[0]->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        ScopeDisplay::sInstance[i]->Bind(i);
    }
    StatusDisplay::sInstance[0]->Init();
    for (i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
    {
        StatusDisplay::sInstance[i]->Bind(i);
    }
    EndDisplay::Instance()->Init();
    NameDisplay::Init();
    ItemTimerDisplay::Init();
    QOSDisplay::InitClient();
    BirdParticleManager::PlatformInit();
    FishParticleManager::PlatformInit();
    OrdnanceTowCable::PlatformInit();
    OrdnanceGrapplingHook::PlatformInit();
    SoundDebugDisplay::sInstance->Init();
    ChatMessageDisplay::Instance()->Show();
    SkyManager::Activate();

    if (!bOneWorldHost)
    {
        NetGame::LeaveClient();
    }

    QOSDisplay::InitHost();

    sMissionTimeInitialized = true;
    sMissionTime.Mark(&GameState::_TimeBase);
    GameLoop::sDeltaTime = 0.0f;
    sSystemDeltaTime = 0.0f;
    GameLoop::sClientDeltaTime = 0.0f;
    clientInputAcc = 0.0f;
    clientTimePrev = 0.0f;
    GameLoop::sGameOverDelayTimer = 5.0f;
    sGameOver = false;
    GameLoop::sShowStats = false;
    GameLoop::sQuitRequested = false;
    GameLoop::sQuitTurn = 0;
    sMissionTurnCounter = 0;

    EntitySound::PlayAll();

    FLInputManager::s_instance.SetHotController(-1);
    FLInputManager::s_instance.Update(0.0f);
    if (FLInputManager::s_instance.IsControllerBound(0))
    {
        FLInputManager::s_instance.GetPlayerJoystick(0)->SetInputMode(0);
        PlayerProfile::GetProfile(0)->ApplySettings();
    }
    FLInputManager::s_instance.RescanForMissing();

    endTimer.Start(0.0f);
    return 0;
}

// FUNCTION: SWBF2 0x00531a70
int GameLoop::PostLoad()
{
    RedRenderer::PostLoad();
    InitMouseCursor();
    NetGame::CreateLast();
    FirstPerson::PostLoad();

    if (!NetGame::IsEnabled() || NetGame::IsHost() || !NetGame::IsOneWorld())
    {
        BonusManager::sInstance.InitialUpdate();
    }

    MemoryPool::CreateAll();

    if (!NetGame::IsEnabled() || NetGame::IsHost() || !NetGame::IsOneWorld())
    {
        Team::InitAll();
        SpawnManager::Instance()->InitialUpdate();
        Team::InitialUpdateAll();
    }
    if (NetGame::IsEnabled() && (!NetGame::IsHost() || !NetGame::IsOneWorld()))
    {
        NetGame::EnterClient();
        Team::InitAll();
        Team::CopyFromHost();
        SpawnManager::Instance()->InitialUpdate();
        Team::InitialUpdateAll();
        NetGame::LeaveClient();
    }

    for (PblList<VehicleSpawn>::Itor it(VehicleSpawn::GetVehicleSpawnList()); (VehicleSpawn*)it; ++it)
    {
        it->Update(0.0f);
    }

    NetGame::EnterClient();
    LockOnManager::CreateAll();
    if (!NetGame::IsEnabled() || !NetGame::IsDedicated())
    {
        const unsigned int uNumCameras = CameraManager::Instance()->GetNumCameras();
        for (unsigned int i = 0; i < uNumCameras; ++i)
        {
            if (i < 1 && PlayerPrefs::mAllUserPrefs[i].mJoystick >= 0)
            {
                PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PlayerPrefs::mAllUserPrefs[i].mJoystick);
                LockOnManager* pLockOn = LockOnManager::sLockOnManagers[i];
                if (pProfile && pLockOn)
                {
                    pLockOn->SetDisplayIconsOnEverything(
                        NetGame::IsEnabled() ? false : pProfile->mGameOptions.mbSoldierHints);
                }
            }
        }
    }
    SpawnDisplay::Init();
    PopupText::Init();
    TeamAssistManager::Create();
    NetGame::LeaveClient();

    sPendingHostTurns = 0;
    sPendingClientTurns = 0;
    if (gAttractMode)
    {
        GameLoop::mAttractModeTime = 115.0f;
        mAttractInfoText.SetFont(RedFont::GAMEFONT_LARGE);
        mAttractInfoText.SetTextAlign(RedTextElement::TEXT_HALIGN_CENTER, RedTextElement::TEXT_VALIGN_CENTER);
        mAttractInfoText.SetTextStyle(RedGlyphCacheElement::TEXT_STYLE_SHADOW);
        if (const unsigned short* pText = RedLocalizeDB::Find(0x74eca16f /* "game.attractmode.title" */, false))
        {
            mAttractInfoText.SetText(pText, true);
        }
        mAttractGroup.AddElement(&mAttractInfoText);
        mAttractGroup.m_bReferenceLayout = true;
        mAttractGroup.Enable(true);
        for (unsigned int i = 0; i < CameraManager::Instance()->GetNumCameras(); ++i)
        {
            FLRenderer::AddInterfaceElement(CameraManager::Instance()->m_hView[i], &mAttractGroup, 0.5f, 0.5f,
                                            true);
        }
    }
    else
    {
        CameraManager::Instance()->SetChaseCameraShot(0, 0);
        CameraManager::Instance()->QuickSetupCameras();
    }

    if (NetGame::IsDedicated())
    {
        mDedicatedTitleText.SetName("DedicatedTitleText");
        mDedicatedTitleText.SetFont(RedFont::GAMEFONT_MEDIUM);
        mDedicatedTitleText.SetTextAlign(RedTextElement::TEXT_HALIGN_CENTER, RedTextElement::TEXT_VALIGN_TOP);
        mDedicatedTitleText.SetTextStyle(RedGlyphCacheElement::TEXT_STYLE_SHADOW);
        mDedicatedTeam1Text.SetFont(RedFont::GAMEFONT_SMALL);
        mDedicatedTeam1Text.SetTextAlign(RedTextElement::TEXT_HALIGN_LEFT, RedTextElement::TEXT_VALIGN_BOTTOM);
        mDedicatedTeam1Text.SetColor(RedColor::GREEN);
        mDedicatedTeam2Text.SetFont(RedFont::GAMEFONT_SMALL);
        mDedicatedTeam2Text.SetTextAlign(RedTextElement::TEXT_HALIGN_RIGHT, RedTextElement::TEXT_VALIGN_BOTTOM);
        mDedicatedTeam2Text.SetColor(RedColor::RED);
        mDedicatedGroup.Enable(false);
        mDedicatedTitleText.SetText("", true);
        mDedicatedTeam1Text.SetText("", true);
        mDedicatedTeam2Text.SetText("", true);
        if (const unsigned short* pTitle = RedLocalizeDB::Find(0xd67ed788 /* "game.dedicatedserver.msg" */, false))
        {
            mDedicatedTitleText.SetText(pTitle, true);
            unsigned int uiTeam1Hash;
            unsigned int uiTeam2Hash;
            MissionPlayList::GetCurrentTeamNames(uiTeam1Hash, uiTeam2Hash);
            const unsigned short* pTeam1 = RedLocalizeDB::Find(uiTeam1Hash, true);
            const unsigned short* pTeam2 = RedLocalizeDB::Find(uiTeam2Hash, true);
            if (pTeam1 && pTeam2)
            {
                mDedicatedTeam1Text.SetText(pTeam1, true);
                mDedicatedTeam2Text.SetText(pTeam2, true);
            }
        }
        const float fScale = (float)RedInterfaceScreen::GetScreenWidth() / 800.0f;
        mDedicatedTitleText.SetPosition(0.0f, fScale * -180.0f);
        const float fTeamY = fScale * 178.0f;
        mDedicatedTeam1Text.SetPosition(-100.0f, fTeamY);
        mDedicatedTeam2Text.SetPosition(100.0f, fTeamY);
        mDedicatedGroup.AddElement(&mDedicatedTitleText);
        mDedicatedGroup.AddElement(&mDedicatedTeam1Text);
        mDedicatedGroup.AddElement(&mDedicatedTeam2Text);
        mDedicatedGroup.SetZOrder(100);
        FLRenderer::AddInterfaceElement(CameraManager::Instance()->m_hView[0], &mDedicatedGroup, RedInterfaceScreen::CENTER, RedInterfaceScreen::CENTER, false);
        DedicatedMsgY = 0.0f;
        DedicatedMsgX = 0.0f;
        mDedicatedGroup.SetPosition(PblVector3(0.0f, 0.0f, 0.0f));
    }

    SoldierAnimatorLowResClass::PostLoad();
    RedSceneManager::SetupStaticWorld();

    mWaitMessageGroup.SetPosition(0.0f, -30.0f);
    mWaitMessageGroup.m_bReferenceLayout = true;
    mWaitMessageGroup.Enable(false);
    mWaitTextElement.SetIntercharacterSpacing(0);
    mWaitTextElement.SetTextStyle(RedGlyphCacheElement::TEXT_STYLE_SHADOW);
    mWaitTextElement.SetTextAlign(RedTextElement::TEXT_HALIGN_CENTER, RedTextElement::TEXT_VALIGN_BASELINE);
    mWaitTextElement.Enable(true);
    mWaitMessageGroup.AddElement(&mWaitTextElement);
    mWaitTimer = 0.0f;
    FLRenderer::AddInterfaceElement(&mWaitMessageGroup, RedInterfaceScreen::CENTER, RedInterfaceScreen::CENTER, true);

    sMissionActive = true;
    LuaHelper::CallProc("ScriptPostLoad");
    LuaHelper::CloseScript();
    FLInputManager::s_instance.Update(0.0f);
    NetGame::CreateVeryLast();
    RedInterfaceScreen::RequestRectLog();
    HDREffect::LogEffectTargets();
    return 0;
}

// FUNCTION: SWBF2 0x00532100
void GameLoop::UpdateDedicatedMsg(float fDeltaTime)
{
    if (!g_bNoRender)
    {
        const float fSafeZone = RedInterfaceScreen::GetScreenSafeZone();
        const float fRangeX = (float)RedInterfaceScreen::GetScreenWidth() * fSafeZone - 360.0f;
        const float fRangeY = (float)RedInterfaceScreen::GetScreenHeight() * fSafeZone - 380.0f;
        DedicatedMsgX += fDeltaTime * DedicatedMsgDX;
        DedicatedMsgY += fDeltaTime * DedicatedMsgDY;

        float fX = PblCrtFmodF(DedicatedMsgX, fRangeX * 2.0f);
        float fY = PblCrtFmodF(DedicatedMsgY, fRangeY * 2.0f);
        if (fX > fRangeX)
        {
            fX = fRangeX * 2.0f - fX;
        }
        if (fY > fRangeY)
        {
            fY = fRangeY * 2.0f - fY;
        }
        PblVector3 vPosition;
        vPosition.x = fX - fRangeX * 0.5f;
        vPosition.y = fY - fRangeY * 0.5f - 10.0f;
        vPosition.z = 0.0f;
        mDedicatedGroup.SetPosition(vPosition);

        unsigned short acName[128];
        unsigned short acCount[128];

        Team* pTeam1 = Team::sTeams[1];
        const int iCount1 = mShowTeamPoints[0] ? pTeam1->mPoints : pTeam1->mCurReinforcements;
        if (pTeam1->mName)
        {
            PblUnicode::ustrlcpy(acName, pTeam1->mName, 128);
        }
        else
        {
            PblUnicode::ustrncnv(acName, "", 128);
        }
        PblUnicode::usnprintf(acCount, 128, " : %d", iCount1);
        PblUnicode::ustrlcat(acName, acCount, 128);
        mDedicatedTeam1Text.SetText(acName, true);

        Team* pTeam2 = Team::sTeams[2];
        const int iCount2 = mShowTeamPoints[1] ? pTeam2->mPoints : pTeam2->mCurReinforcements;
        if (pTeam2->mName)
        {
            PblUnicode::ustrlcpy(acName, pTeam2->mName, 128);
        }
        else
        {
            PblUnicode::ustrncnv(acName, "", 128);
        }
        PblUnicode::usnprintf(acCount, 128, " : %d", iCount2);
        PblUnicode::ustrlcat(acName, acCount, 128);
        mDedicatedTeam2Text.SetText(acName, true);

        mDedicatedGroup.Enable(!PauseMenu::GetPaused(0));
    }
    else
    {
        UpdateDedicatedNoRender();
    }
}

// FUNCTION: SWBF2 0x005323e0
void GameLoop::Update(float fDeltaTime, float fSystemDeltaTime)
{
    if (gLayoutDumpTurn)
    {
        CheckLayoutDump();
    }
    SyncDisplayLayout();
    if (g_InGameMoviePlayerState)
    {
        if (g_bNoRender)
        {
            StopInGameMoviePlay();
        }
        FLInputManager::Instance()->Update(fSystemDeltaTime);
        UiHud::Frame();
        FLRenderer::Render();
        return;
    }

    Lua_Callbacks::DoPeriodicLuaGC(false);

    if (NetGame::IsEnabled())
    {
        if (NetGame::DoesHostKnowILoaded())
        {
            if (!NetGame::IsReadyToPlay())
            {
                if (!mWaitMessageGroup.IsEnabled())
                {
                    mWaitTextElement.SetFont(RedFont::GAMEFONT_SMALL);
                }
                mWaitTextElement.SetText(RedLocalizeDB::Find(0xcf273b03 /* "common.wait" */, false), true);
                mWaitTextElement.Enable(!PauseMenu::GetPaused(PauseMenu::GetPausingViewport()));
                PauseMenu::UpdateAllInstances(fSystemDeltaTime);
            }
            mWaitMessageGroup.Enable(!NetGame::IsReadyToPlay() && netMinPlayersToAutoLaunchDedicated != 0);
        }
        else
        {
            if (!mWaitMessageGroup.IsEnabled())
            {
                const unsigned int uiWaitHash = PblHash("common.waitforhost");
                mWaitTextElement.SetFont(RedFont::GAMEFONT_SMALL);
                mWaitTextElement.SetText(RedLocalizeDB::Find(uiWaitHash, false), true);
            }
            mWaitMessageGroup.Enable(true);
        }

        const float fAlpha = Clamp((1.0f - (float)fabs((double)((mWaitTimer - (float)(int)mWaitTimer) * 2.0f - 1.0f))) * 255.0f, 0.0f, 255.0f);
        mWaitTimer += fDeltaTime;
        mWaitTextElement.m_color.a = (unsigned char)(int)fAlpha;
    }

    if (GameLoop::sShowStats && !GameLoop::sQuitRequested && (NetGame::IsEnabled() || !PauseMenu::GetPaused(0)))
    {
        UpdateStats(fDeltaTime, fSystemDeltaTime);
        return;
    }

    if (gExitOnGameOver && !sbRunningLogged)
    {
        sbRunningLogged = true;
        LOG(LogSim, Inform, "Mission running %s", mMissionScript);
    }
    if (sbRunningLogged)
    {
        pcCrash::RunMissionCrashTest();
    }
#ifdef OPENSWBF2_TEST
    if (sbRunningLogged && !sbExitPosted && gRedMovieCloses != 0 && pcCrash::ExitOnMovieCloseRequested())
    {
        PostRunComplete();
    }
#endif
    SimDigest::LogFactories();

    ScreenTransition::sInstance->ScreenTransition::Update(fSystemDeltaTime);
    sSystemDeltaTime = fSystemDeltaTime;

    if (gAttractMode)
    {
        GameLoop::mAttractModeTime -= fDeltaTime;
        if (GameLoop::mAttractModeTime < 0.0f)
        {
            GameSoundEngine::StopAll();
            ShellLoop::SetDemoOver(true);
            sGameOver = true;
            GameState::SetState(0x11e1fc01 /* "shell" */);
        }
    }

    if (NetGame::IsDedicated())
    {
        UpdateDedicatedMsg(fSystemDeltaTime);
    }

    frameTimer.Start();

    MotionBlurEffect::Stop(0, 0);
    GameLoop::sDeltaTime = fDeltaTime;
    GameLoop::sClientDeltaTime = fDeltaTime;
    AdvanceFrameTick();
    GameSoundEngine::Update(fDeltaTime);
    if (PopupText::IsEnabled())
    {
        PopupText::Update(fSystemDeltaTime);
    }

    bool bGameOverNow = false;
    if ((sPauseMode || IsGameOver()) && !NetGame::IsEnabled())
    {
        if (IsGameOver())
        {
            ItemTimerDisplay::HideAll();
        }
        CameraManager::Instance()->ClearShake();
        FLInputManager::Instance()->Update(fSystemDeltaTime);
        GameLoop::CheckToggleDisplay();
        GameLoop::CheckScreenShots();
        if (CameraManager::Instance()->IsFreeLook(0))
        {
            CameraManager::Instance()->Update(fSystemDeltaTime);
        }
        if (HUD::gEditMode != HUD::Editor::mode_Disabled)
        {
            NetGame::LeaveTurn();
            HUD::Manager::Update(fSystemDeltaTime);
            NetGame::EnterTurn();
        }
        UiHud::Frame();
        FLRenderer::Render();
        PauseMenu::DoUpdate(fSystemDeltaTime);
        ((Thread&)sFlashyTextManagerInstance).Update(fSystemDeltaTime);
    }
    else
    {
        if (NetGame::FinishedTimeScale())
        {
            clientInputAcc = 0.0f;
        }
        clientInputAcc += NetGame::GetTimeScale() * GameLoop::sDeltaTime + NetGame::GetTimeAdjust();

        if (netIsClient)
        {
            if (!NetGame::IsEnabled())
            {
                FLInputManager::Instance()->Update(clientInputAcc);
                clientInputAcc = 0.0f;
                NetGame::SubmitMove(1);
                NetGame::SetTurnRatio(0.0f);
            }
            else
            {
                int iTurns = 0;
                const float fThreshold = netFrameLock ? netSecondsPerTurn * 0.85f : netSecondsPerTurn * 0.95f;
                while (clientInputAcc >= fThreshold && iTurns < 64)
                {
                    clientInputAcc -= netSecondsPerTurn;
                    ++iTurns;
                }
                if (iTurns > 0)
                {
                    FLInputManager::Instance()->Update((float)iTurns * netSecondsPerTurn);
                    NetGame::SubmitMove(iTurns);
                    NetGame::EnterClient();
                    NetGame::ReceiveClient();
                    NetGame::LeaveClient();
                }
                NetGame::SetTurnRatio((netSecondsPerTurn - fThreshold + clientInputAcc) / netSecondsPerTurn);
            }
            NetGame::SendClient();
            GameLoop::CheckToggleDisplay();
            GameLoop::CheckScreenShots();
        }
        else if (NetGame::IsDedicated())
        {
            const float fStep = netSecondsPerTurn;
            int iTurns = 0;
            while (clientInputAcc >= fStep)
            {
                clientInputAcc -= netSecondsPerTurn;
                ++iTurns;
            }
            if (iTurns > 0)
            {
                FLInputManager::Instance()->Update((float)iTurns * netSecondsPerTurn);
                NetGame::SubmitMove(iTurns);
            }
        }

        if (NetGame::IsHost())
        {
            const float fSavedDelta = GameLoop::sDeltaTime;
            NetGame::ReceiveHost();
            NetGame::ApplyLateMoves();
            int iTurnsRun = 0;
            for (int i = NetGame::GetMaxSimTurns(); i != 0; ++iTurnsRun)
            {
                --i;
                if (!NetGame::IsTurnReady())
                {
                    break;
                }
                GameLoop::sDeltaTime = NetGame::GetTurnStep();
                NetGame::SaveLateState();
                TeamManager::UpdatePositions();
                ControllerManager::Update(GameLoop::sDeltaTime);
                if (!g_InGameMoviePlayerState)
                {
                    Thread::UpdateAll(GameLoop::sDeltaTime, false, false);
                }
                NetGame::FinishTurn();
                NetGame::ReceiveHost();
                NetGame::HostChangeSpectator();
                NetGame::HostChangePregame();
                SimDigest::TraceTurn();
                if (SoldierTrace::OnTurn(GameLoop::sDeltaTime) && !sbExitPosted)
                {
                    PostRunComplete();
                }
                if (CollisionDump::OnTurn() && !sbExitPosted)
                {
                    PostRunComplete();
                }
                pcProgress::Turn();
            }
            NetGame::UpdatePreGame();
            suDigestTurns += iTurnsRun;
            if (suDigestTurns != 0 && suDigestTurns == (unsigned int)iTurnsRun)
            {
                LOG(LogSim, Inform, "Mission x87 0x%08x", _controlfp(0, 0));
            }
            pcProgress::SimTurns(suDigestTurns);
            if (gExitOnGameOver && !sbDigestLogged && suDigestTurns >= 1500)
            {
                sbDigestLogged = true;
                LOG(LogSim, Inform, "Sim digest turns=%u time=%.3f rand=%u/%u snd=%.3f state=0x%08X",
                    suDigestTurns, GameLoop::GetMissionTime(), PblRandom::_Global._uiSeed, PblRandom::_Sim._uiSeed,
                    gSoundClockTime, SimDigest::StateHash());
                SimDigest::LogFactoryCounts();
                RedMemoryReport::LogMemReport("turn1500");
#ifdef OPENSWBF2_TEST
                LuaMemory::LogMemReportLines();
                CollisionObject::LogSerialTies(false);
                if (!sbRepeatStopped && siRepeatsDone < pcCrash::RepeatMissionCount())
                {
                    ++siRepeatsDone;
                    sbRepeatPending = true;
                    LOG(LogSim, Inform, "Repeat to_shell mission=%s", mMissionScript);
                    GameState::SetState(0x11E1FC01);
                }
#endif
            }
            if (gSoakTurns > 0 && !sbExitPosted && suDigestTurns >= (unsigned int)gSoakTurns)
            {
                LOG(LogSim, Inform, "Soak turns=%u", suDigestTurns);
                SimCadence::LogAll();
                PostRunComplete();
            }
            if (iTurnsRun && !sGameOver && Team::sWinningTeams)
            {
                bGameOverNow = true;
                sGameOver = true;
            }
            NetGame::SendHost();
            GameLoop::sDeltaTime = fSavedDelta;
            if (NetGame::IsEnabled())
            {
                Thread::UpdateAll(GameLoop::sDeltaTime, true, false);
            }
        }
        else
        {
            NetGame::EnterClient();
            if (!sGameOver && Team::sWinningTeams)
            {
                sGameOver = true;
                bGameOverNow = true;
            }
            NetGame::LeaveClient();
        }

        if (netIsClient)
        {
            const float fFrameDelta = GameLoop::sDeltaTime;
            const bool bOneWorldHost = NetGame::IsEnabled() && NetGame::IsHost() && NetGame::IsOneWorld();
            bool bRender = true;
            if (!bOneWorldHost)
            {
                if (NetGame::IsEnabled())
                {
                    const float fTime = NetGame::GetLocalTime();
                    GameLoop::sClientDeltaTime = fTime - clientTimePrev;
                    if (GameLoop::sClientDeltaTime < 0.0f)
                    {
                        GameLoop::sClientDeltaTime = 0.0f;
                    }
                    clientTimePrev = fTime;
                }
                NetGame::EnterClient();
                bRender = NetGame::Predict();
                GameLoop::sDeltaTime = fFrameDelta;
                NetGame::LeaveTurn();
                Thread::UpdateAll(GameLoop::sDeltaTime, true, false);
                NetGame::EnterTurn();
            }
            if (bRender)
            {
                NetGame::LeaveTurn();
                LockOnManager::UpdateAll(GameLoop::sDeltaTime);
                HUD::Manager::Update(fSystemDeltaTime);
                if (!sPauseMode)
                {
                    HUD::GameEvents::Update(fDeltaTime);
                }
                UiHud::Frame();
                FLRenderer::Render();
                NetGame::EnterTurn();
            }
            if (!bOneWorldHost)
            {
                NetGame::LeaveClient();
            }
        }
        else if (NetGame::IsDedicated())
        {
            NetGame::LeaveTurn();
            HUD::Manager::Update(fSystemDeltaTime);
            if (!sPauseMode)
            {
                HUD::GameEvents::Update(fDeltaTime);
            }
            const unsigned int hView = CameraManager::Instance()->m_hView[0];
            FLRenderer::SetSceneEnable(hView, false);
            UiHud::Frame();
            FLRenderer::Render();
            FLRenderer::SetSceneEnable(hView, true);
            NetGame::EnterTurn();
        }

        if (NetGame::IsDedicated())
        {
            PauseMenu::DoUpdate(fSystemDeltaTime);
            ((Thread&)sFlashyTextManagerInstance).Update(fSystemDeltaTime);
        }
    }

    SaveGameManager::Update(GameLoop::sDeltaTime);
    NetGame::EnterClient();
    UiSystem::BeginFrame();
    GuiManager::UpdateAll(fSystemDeltaTime);
    UiSystem::Update(fSystemDeltaTime);
    NetGame::LeaveClient();
    if (gLayoutDumpTurn)
    {
        WriteLayoutDump();
    }
    SaveGameManager::Update(GameLoop::sDeltaTime);

    gPrevFrameTime = frameTimer.GetTime();
    frameTimer.Reset();

    if (NetGame::DetectError() && NetGame::ErrorDismissed())
    {
        if (postLoadHostGame)
        {
            postLoadHostGame->Cancel();
        }
        else if (postLoadJoinGame)
        {
            postLoadJoinGame->Cancel();
        }
        GameState::SetState(0x11e1fc01 /* "shell" */);
    }

    if (GameLoop::sQuitRequested && NetGame::CanQuit())
    {
        if (postLoadHostGame)
        {
            postLoadHostGame->Cancel();
        }
        else if (postLoadJoinGame)
        {
            postLoadJoinGame->Cancel();
        }
        GameState::SetState(0x11e1fc01 /* "shell" */);

        const Character* pPlayer = Character::FindPlayer(PlayerPrefs::FindByViewport(PauseMenu::GetPausingViewport()));
        if (pPlayer && AreMetagameRulesOn() && GetLastGameWinner() < 0)
        {
            SetLastGameWinner(3 - pPlayer->mTeamNumber);
        }

        if (GameLoop::sShowStats && !NetGame::IsEnabled())
        {
            for (int i = 0; i < Character::sCharacterLimit; ++i)
            {
                Character* pCharacter = Character::GetPtr(i);
                if (pCharacter && pCharacter->mMedalsMgr)
                {
                    pCharacter->mMedalsMgr->SaveMedals();
                }
            }
        }
    }

    bool bLeaveClient = true;
    if (NetGame::IsEnabled() && NetGame::IsHost() && NetGame::IsDedicated())
    {
        bLeaveClient = false;
    }
    else
    {
        NetGame::EnterClient();
    }

    if (bGameOverNow && !EndDisplay::Instance()->HasBeenDisplayed())
    {
        SimCadence::LogAll();
        EndDisplay::Instance()->Show(Team::sWinningTeams, END_DISPLAY_TIME);
        SpawnDisplay::Instance(0)->Hide(0);
    }

    if (sGameOver)
    {
        if (!EndDisplay::Instance()->IsFinished())
        {
            EndDisplay::Instance()->Update(fSystemDeltaTime);
        }

        if (sGameOver && EndDisplay::Instance()->IsFinished())
        {
            if (!NetGame::IsEnabled() || netIsClient)
            {
                ScopeDisplay::HideAll();
            }

            if (gLogFinalScore)
            {
                FILE* pFile = fopen("finalscore.log", "a+");
                if (pFile)
                {
                    char acDate[16];
                    char acTime[16];
                    _strdate(acDate);
                    _strtime(acTime);
                    fprintf(pFile, "%s %s\t%s\t%4ds", acDate, acTime, mMissionScript, (int)GetMissionTime());
                    for (int iTeam = 1; iTeam <= 2; ++iTeam)
                    {
                        const Team* pTeam = Team::sTeams[iTeam];
                        const bool bPlayerTeam = AIUtil::IsPlayerTeam(iTeam);
                        const int iReinforcements = pTeam->mMaxReinforcements < 0x7fffffff ? pTeam->mCurReinforcements : -1;
                        const int iWinningTeams = Team::sWinningTeams;
                        const int iMembers = pTeam->mMemberCount;
                        const int iSide = pTeam->mSide;
                        fprintf(pFile, "\t%c=%s\t%du@%d%c\t%3dr\t%2dp",
                                (iWinningTeams & (1 << iTeam)) ? 'W' : 'L',
                                SideNamePrefix(iSide),
                                iMembers,
                                AIDifficulty::GetIntSkill((const UnitController*)bPlayerTeam, false),
                                bPlayerTeam ? 'P' : ' ',
                                iReinforcements,
                                pTeam->mPoints);
                    }
                    fprintf(pFile, "\n");
                    fflush(pFile);
                    fclose(pFile);
                }
            }

            bool bExitOwed = gExitOnGameOver && !sbExitPosted;
#ifdef OPENSWBF2_TEST
            if (!sbRepeatStopped && !sbRepeatPending && siRepeatsDone < pcCrash::RepeatMissionCount())
            {
                sbRepeatStopped = true;
                LOG(LogSim, Warning, "Repeat skipped mission=%s reason=game over before turn 1500", mMissionScript);
            }
            if (sbRepeatPending)
            {
                bExitOwed = false;
            }
#endif
            if (bExitOwed)
            {
                PostRunComplete();
            }

            sGameOver = true;
            if (gAttractMode)
            {
                GameState::SetState(0x11e1fc01 /* "shell" */);
            }
            endTimer.Update(fSystemDeltaTime);
            if (!NetGame::IsEnabled() || NetGame::IsGameOver())
            {
                const bool bEndDisplayFinished = EndDisplay::Instance()->IsFinished();
                if ((endTimer.IsFinished() || bEndDisplayFinished) && !GameLoop::sShowStats &&
                    (NetGame::IsEnabled() || !PauseMenu::GetPaused(0)))
                {
                    EndDisplay::Instance()->Hide();
                    PauseMenu::SetPaused(0, false);
                    GameLoop::sShowStats = true;
                    if (!NetGame::IsEnabled())
                    {
                        PlayerStats::AddGameStatsToProfile();
                    }
                    PauseMenu::SetStatVisible();
                    GameSoundEngine::StopAll();
                    if (Music* pMusic = VoiceOverManager::sInstance->GetAmbientMusic().GetMusic())
                    {
                        Snd::SoundStream::Properties* pProps =
                            const_cast<Snd::SoundStream::Properties*>(pMusic->GetProperties(false));
                        if (pProps)
                        {
                            pProps->SetLooping(true);
                            Snd::SoundStream::Play(pProps, true);
                        }
                    }
                }
            }
        }
    }

    if (bLeaveClient)
    {
        NetGame::LeaveClient();
    }
}

// FUNCTION: SWBF2 0x00533370
int GameLoop::Cleanup()
{
    sbFrameTickSeeded = false;
    if (RedMissionLog::Enabled())
    {
        FrameLimiter::Shutdown();
        _exit(0);
    }

    TeamAssistManager::Destroy();

    if (mbMetagameRules && mLastGameWinner > 0 && Team::sTeams[1]->GetSide() > Team::sTeams[2]->GetSide())
    {
        mLastGameWinner = 3 - mLastGameWinner;
    }

    Lua_Callbacks::Cleanup();
    sPauseMode = false;
    sFreeCameraPause = false;
    sGameOver = false;
    PlayerController::sEnabled = -1;

    if (NetGame::IsDedicated())
    {
        FLRenderer::RemoveInterfaceElement(CameraManager::Instance()->m_hView[0], &mDedicatedGroup);
    }

    mWaitMessageGroup.Enable(false);
    mWaitMessageGroup.RemoveAllElements();
    mWaitTextElement.Cleanup();
    FLRenderer::RemoveInterfaceElement(&mWaitMessageGroup);
    RedTerrain::Deactivate();

    sPauseMode = false;
    mAttractGroup.Enable(false);
    mAttractGroup.RemoveAllElements();
    mAttractInfoText.Cleanup();

    mDedicatedGroup.Enable(false);
    mDedicatedGroup.RemoveAllElements();
    mDedicatedTitleText.Cleanup();
    mDedicatedTeam1Text.Cleanup();
    mDedicatedTeam2Text.Cleanup();

    SpawnManager::Destroy();
    Team::DestroyAll();
    ObjectiveManager::DestroyAll();
    PAManager::Destroy();
    EventManager::Cleanup();
    HUD::EventQueue::Destroy();
    SpaceAssault::Destroy();
    NetGame::DestroyClient();

    if (ShellLoop::GetNetCableErrorOnEnter())
    {
        netEnabled = false;
        netEnabledNext = false;
        NetSetup::SetInNetGame(false);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00533740
void GameLoop::SetWorldFilename(char const* pcName)
{
    if (!pcName)
    {
        memset(mWorldFileName, 0, sizeof(mWorldFileName));
        return;
    }
    if (!mWorldFileName[0])
    {
        strlcpy(mWorldFileName, pcName, sizeof(mWorldFileName));
    }
}

// FUNCTION: SWBF2 0x00533770
void GameLoop::SetTerrainFilename(char const* pcName)
{
    if (!pcName)
    {
        memset(mTerrainFileName, 0, sizeof(mTerrainFileName));
        return;
    }
    if (!mTerrainFileName[0])
    {
        strlcpy(mTerrainFileName, pcName, sizeof(mTerrainFileName));
    }
}

// FUNCTION: SWBF2 0x00533600
void GameLoop::SetFreeMode(bool bFreeCamera)
{
    if (sFreeMode == bFreeCamera)
    {
        return;
    }
    sFreeMode = bFreeCamera;
    if (bFreeCamera)
    {
        CameraManager::Instance()->FreeLook(0);
    }
    else
    {
        CameraManager::Instance()->ChaseMode(0);
    }
}

// FUNCTION: SWBF2 0x00533630
void GameLoop::SetFunctionIdForButtonId(int iButton, int iFunction)
{
    RawControllerInputs* pInputs = FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport());
    if (pInputs)
    {
        pInputs->mCurBindings[pInputs->GetInputMode()][iButton].mDest = iFunction;
    }
}




// FUNCTION: SWBF2 0x00533660
int GameLoop::GetFunctionIdForButtonId(int iButton)
{
    RawControllerInputs* pInputs = FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport());
    if (pInputs)
    {
        return pInputs->mCurBindings[pInputs->GetInputMode()][iButton].mDest;
    }
    return -1;
}




// FUNCTION: SWBF2 0x00533690
int GameLoop::GetFunctionIdForAnalog(int analogStick, int mode)
{
    if (RawControllerInputs* pInputs = FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport()))
    {
        return pInputs->GetFunctionForAnalog(analogStick, mode);
    }
    return 0;
}


// FUNCTION: SWBF2 0x005336b0
void GameLoop::SetJoystickYFlip(int iFlip)
{
    RawControllerInputs* pJoystick = FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport());
    if (pJoystick)
    {
        pJoystick->SetFlip(iFlip != 0);
    }
}

// FUNCTION: SWBF2 0x005336e0
int GameLoop::GetJoystickYFlip()
{
    RawControllerInputs* pJoystick = FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport());
    if (pJoystick)
    {
        return pJoystick->GetFlipForMode(pJoystick->GetInputMode());
    }
    return 0;
}

// FUNCTION: SWBF2 0x00533700
void GameLoop::SetNextMission(char const* pcName)
{

    if (pcName)
    {
        strlcpy(mMissionScript, pcName, sizeof(mMissionScript));
    }
    else
    {
        memset(mMissionScript, 0, sizeof(mMissionScript));
    }

    mMissionScriptHash = PblHash(mMissionScript);
}




    // GLOBAL: SWBF2 0x007e651f
    bool GameLoop::mbCanSwitchSides = true;


extern bool netAutoAssignTeams;

extern bool netAutoAssignTeamsOriginalSetting;



// FUNCTION: SWBF2 0x005335b0
void GameLoop::SetCanSwitchSides(bool bFlag)
{
    GameLoop::mbCanSwitchSides = bFlag;
    if (NetGame::IsEnabled())
    {
        netAutoAssignTeams = !bFlag;
        if (netInShell)
        {
            netAutoAssignTeamsOriginalSetting = !bFlag;
        }
    }
}


namespace RedScreenShot
{
    bool TakeScreenShot();
}



// FUNCTION: SWBF2 0x005334f0
void GameLoop::CheckScreenShots()
{
    RawControllerInputs* pInputs = FLInputManager::Instance()->GetPlayerJoystick(0);
    if (pInputs->mScreenshotButtonState[1])
    {
        const float fSaved = GameLoop::sClientDeltaTime;
        GameLoop::sClientDeltaTime = 0.0f;
        RedScreenShot::TakeScreenShot();
        GameLoop::sClientDeltaTime = fSaved;
    }
}




// FUNCTION: SWBF2 0x00533540
void GameLoop::CheckToggleDisplay()
{
    FLInputManager::Instance()->GetPlayerJoystick(0)->GetKeyboard()->IsKeyDown(0x46);
}




// FUNCTION: SWBF2 0x00533560
bool GameLoop::GetCanSwitchSides()
{
    if (!NetGame::IsEnabled())
    {
        return GameLoop::mbCanSwitchSides && !GameLoop::mbMetagameRules;
    }
    return !netAutoAssignTeams;
}


extern bool netIsDedicated;

// FUNCTION: SWBF2 0x00533110
void GameLoop::UpdateStats(float fDeltaTime, float fSystemDeltaTime)
{
    if (gAttractMode)
    {
        return;
    }
    if (g_bNoRender || PauseMenu::AllStatsDone())
    {
        GameLoop::sShowStats = false;
        if (!NetGame::IsEnabled())
        {
            for (int i = 0; i < Character::sCharacterLimit; ++i)
            {
                Character* character = Character::GetPtr(i);
                if (character && character->mMedalsMgr)
                {
                    character->mMedalsMgr->SaveMedals();
                }
            }
        }
        if (NetGame::IsEnabled() && !netIsDedicated)
        {
            NetGame::EnterClient();
            NetGame::LeaveClient();
        }
        if (MissionPlayList::SelectNextEntry())
        {
            GameState::SetState(0x8ff60339 /* "mission" */);
        }
        else
        {
            if (postLoadHostGame)
            {
                postLoadHostGame->Cancel();
            }
            else if (postLoadJoinGame)
            {
                postLoadJoinGame->Cancel();
            }
            GameState::SetState(0x11e1fc01 /* "shell" */);
        }
        return;
    }

    FLInputManager::Instance()->Update(GameLoop::sDeltaTime);
    if (FLInputManager::s_instance.AnyMissing() && NetGame::IsEnabled())
    {
        LuaHelper::CallTableProcWThis(GuiManager::Instance()->mCurrentScope, "Update", fSystemDeltaTime);
    }
    NetGame::SubmitMove(1);
    NetGame::SendClient();
    if (NetGame::IsHost())
    {
        while (NetGame::IsTurnReady())
        {
            NetGame::FinishTurn();
        }
        NetGame::SendHost();
    }
    NetGame::EnterClient();
    CameraManager::Instance()->Update(GameLoop::sDeltaTime);
    FLRenderer::SetSceneEnable(0, false);
    UiHud::Frame();
    FLRenderer::Render();
    PauseMenu::DoUpdate(fSystemDeltaTime);
    ((Thread&)sFlashyTextManagerInstance).Update(fSystemDeltaTime);
    GameSoundEngine::Update(fSystemDeltaTime);
    UiSystem::BeginFrame();
    GuiManager::UpdateAll(fSystemDeltaTime);
    UiSystem::Update(fSystemDeltaTime);
    ScreenTransition::sInstance->ScreenTransition::Update(fSystemDeltaTime);
    NetGame::ReceiveClient();
    NetGame::LeaveClient();
    if (NetGame::IsHost())
    {
        NetGame::ReceiveHost();
    }
}

// GLOBAL: SWBF2 0x01e2fde5
bool gNoAIRespawn;

// SYNTHETIC: SWBF2 0x00403d70
// `dynamic initializer for 'frameTimer''
// SYNTHETIC: SWBF2 0x00768a70
// `dynamic atexit destructor for 'frameTimer''

// GLOBAL: SWBF2 0x007eb948
// frameTimer
PblPerformanceTimer frameTimer;
