#include <windows.h>

#include "UiSystem.h"

#include <process.h>
#include <stdlib.h>
#include <string.h>

#include "Battlefront2/Platform/Pc/pcMathStartup.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "RedEngineFL/Application/pc/pcFrameLimiter.h"
#include "RedEngineFL/Application/pc/pcMessageDrain.h"
#include "RedEngineFL/Application/pc/pcWindow.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Graphics/PC/pcRedAutoSettings.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Memory/RedMemory.h"
#include "RedEngineFL/Memory/RedMemoryMi.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Util/RedWarning.h"
#include "SoundFL/source/sndbus.h"
#include "SoundFL/source/win/sndengine.h"
#include "SoundFL/source/win/snddsbuffer.h"
#include "SoundFL/source/sndfile.h"
#include "SoundFL/source/sndglobals.h"
#include "SoundFL/source/sndsource3d.h"
#include "Steam/gfSteamAuth.h"
#include "Steam/galaxy_api.h"
#include "Steam/gfVendor.h"
#include "CommandLine.h"
#include "GalacticCensus.h"
#include "GalacticState.h"
#include "pcCrash.h"
#include "Battlefront2/Platform/Pc/pcProgress.h"
#include "RiderLink.h"
#include "GameLoop.h"
#include "GameMemory.h"
#include "GameSoundEngine.h"
#include "GameState.h"
#include "LoadDisplay.h"
#include "LoadUtil.h"
#include "PauseMenu.h"
#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "NetSetup.h"
#include "PlayerProfile.h"
#include "SettingsVm.h"

void __fastcall ParseAutoNetCommandLine(char* pCmdLine);
void InitializeMainCameraState();

void* DebugSystemAlloc(unsigned int uiSize);
void DebugSystemFree(void* pBlock);
LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam);

void CloseJournal();

extern bool sPauseMenuSoundEnabled;
extern unsigned short* SAVE_DIRECTORY;

// GLOBAL: SWBF2 0x007e8ef8
char appName[260] = "Star Wars Battlefront II";

// GLOBAL: SWBF2 0x007e8eeb
bool gAppActive = true;

// GLOBAL: SWBF2 0x01eaedd4
bool gAltMeleeHitEffects;

// GLOBAL: SWBF2 0x01eaedd7
// pcWindowed
bool pcWindowed;

static const UINT kWmDpiChanged = 0x02E0;
// GLOBAL: SWBF2 0x01eaedd8
// hGlobalWnd
HWND hGlobalWnd;
// GLOBAL: SWBF2 0x01eaede4
bool pcPostInstall;

// GLOBAL: SWBF2 0x01eaede5
bool gIsQuitting;
// GLOBAL: SWBF2 0x01eaede6
bool pcEnableLogging;
// GLOBAL: SWBF2 0x01eaede8
// hGlobalInstance
HINSTANCE hGlobalInstance;
// GLOBAL: SWBF2 0x01eaedec
// PCDebugHeap
int PCDebugHeap;

// GLOBAL: SWBF2 0x01eaeddc
int pcHeight;
// GLOBAL: SWBF2 0x01eaede0
int pcWidth;

// FUNCTION: SWBF2 0x006170f0
bool ToggleAltMeleeHitEffectsCheat()
{
    gAltMeleeHitEffects = !gAltMeleeHitEffects;
    return gAltMeleeHitEffects;
}

// FUNCTION: SWBF2 0x00617100
bool ToggleSoundEnabled()
{
    sPauseMenuSoundEnabled = !sPauseMenuSoundEnabled;
    return !sPauseMenuSoundEnabled;
}

// FUNCTION: SWBF2 0x00617120
bool ToggleSoundPitch()
{

    if (Snd::Source3D::sPitchMultiplier == 1.0f)
    {
        Snd::Source3D::sPitchMultiplier = 0.3f;
        return true;
    }
    Snd::Source3D::sPitchMultiplier = 1.0f;
    return false;
}

static bool sbMiPurgeArgRejected;

// FUNCTION: SWBF2 0x006171b0
void Startup_InitApplicationMemory()
{
    pcCrash::ReserveLowAddressSpace();
#ifdef OPENSWBF2_TEST
    pcCrash::InitPerturbFromCommandLine();
#endif
    char* pArena = (char*)0x20;
    RedMiFailHeapCreate(pcCrash::SimulateAllocFailure("arenaoom"));
    GameMemory::InitApplicationMemory(pArena, pArena + GameMemory::kArenaSize);
    const int iHeap = GameMemory::ApplicationHeap;
    if (iHeap < 0)
    {
        pcCrash::FatalInit("application heap", kRedHeapObjBytes);
    }
}

// FUNCTION: SWBF2 0x006171d0
void Startup_DebugHeap()
{
    void* p = (void*)0x10;
    RedMiFailHeapCreate(pcCrash::SimulateAllocFailure("debugheapoom"));
    PCDebugHeap = RedCreateHeap(p, (char*)p + 0x300000, 0x10, "Debug");
    if (PCDebugHeap < 0)
    {
        pcCrash::FatalInit("debug heap", kRedHeapObjBytes);
    }
    RedSetDebugHeap(PCDebugHeap);
}

static void ReadHeapCapArgs(bool bReport)
{
    char const* pcLine = GetCommandLineA();
    int iPos = 0;
    char const* pcVal = 0;
    int iLen = 0;
    while (FindNextCommandLineArg(pcLine, "-heapcap", &iPos, &pcVal, &iLen, true))
    {
        int iKnob = -1;
        unsigned int uBytes = 0;
        bool bClamped = false;
        const bool bOk = RedParseHeapCapArg(pcVal, iLen, &iKnob, &uBytes, &bClamped);
        if (!bReport)
        {
            if (bOk)
            {
                RedNoteHeapCap(iKnob, uBytes);
            }
        }
        else if (!bOk)
        {
            LOG(LogMemory, Warning, "-heapcap needs <Name>=<bytes>[K|M], ignored: %.*s", iLen, pcVal);
        }
        else if (bClamped)
        {
            LOG(LogMemory, Warning, "-heapcap value clamped to %u: %.*s", uBytes, iLen, pcVal);
        }
    }
}

// FUNCTION: SWBF2 0x00617200

extern "C" void Startup_RedInitHeap(int, int)
{
    pcCrash::Install();
    PcMathStartup();
    pcCrash::EarlyCrashTest("heapinit");
    char const* pcVal = 0;
    int iLen = 0;
    pcCrash::FindCommandArg("-mipurge", &pcVal, &iLen);
    RedMiConfigure(RedParseMiPurgeArg(pcVal, iLen, &sbMiPurgeArgRejected));
    ReadHeapCapArgs(false);
    Startup_InitApplicationMemory();
    Startup_DebugHeap();
}

// FUNCTION: SWBF2 0x00617280
static void SoundEnable(bool bEnable)
{

    if (!Snd::EngineBase::smOpened)
    {
        return;
    }

    if (bEnable)
    {
        PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
        if (pProfile)
        {

            unsigned char ucGain = pProfile->mSoundOptions.mu8MasterVol;
            Snd::Bus::smRootBus.SetGain((float)ucGain / 10.0f, true);
        }
        else
        {
            Snd::Bus::smRootBus.SetGain(1.0f, true);
        }

        Snd::DSBuffer::ResetBuffers();
    }
    else
    {
        Snd::Bus::smRootBus.SetGain(0.0f, true);
    }
}

static bool sCloseDeferred;
static bool sDragSizing;
static bool sMaximized;
static bool sMaxRestored;
static bool sInGameUpdate;
static DWORD sDragFrameTick;
static const UINT_PTR kDragFrameTimer = 0x5753;
static const DWORD kDragFrameMs = 15;

static void RunDragFrame(HWND hWnd)
{
    if (!sDragSizing || sInGameUpdate || gLoading || IsIconic(hWnd) || !UiSystem::ReadyForWindowResize() ||
        !PlayerProfile::CanDragResize())
    {
        return;
    }
    const DWORD now = GetTickCount();
    if (now - sDragFrameTick < kDragFrameMs)
    {
        return;
    }
    sDragFrameTick = now;
    RECT client;
    if (GetClientRect(hWnd, &client) && client.right > 0 && client.bottom > 0)
    {
        RedRenderer::pcResizeWindowClient(client.right, client.bottom);
    }
    sInGameUpdate = true;
    const bool bRunning = GameState::Update();
    sInGameUpdate = false;
    if (!bRunning)
    {
        PostMessageA(hWnd, WM_CLOSE, 0, 0);
    }
}

// FUNCTION: SWBF2 0x006172a0
LRESULT CALLBACK WindowProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
    case WM_CLOSE:
        if (gLoading)
        {
            if (!sCloseDeferred)
            {
                sCloseDeferred = true;
                LOG(LogCore, Inform, "Close deferred until loading finishes");
            }
            gIsQuitting = false;
            return 0;
        }
        gIsQuitting = true;
        if (postLoadHostGame)
        {
            postLoadHostGame->Cancel();
        }
        else if (postLoadJoinGame)
        {
            postLoadJoinGame->Cancel();
        }

        if (GameSoundEngine::gDefaultSpeakerConfig)
        {
            Snd::Engine::SetSpeakerConfig(GameSoundEngine::gDefaultSpeakerConfig);
        }
        CloseJournal();
        if (GameState::GetState() == GameState::kGalacticStateHash)
        {
            GameState::GalacticCleanup();
        }
        else
        {
            GameLoop::Cleanup();
            GameState::PostStateCleanup(GameState::GetState() != 0x11E1FC01 /* "shell" */);
        }
        GameState::OneTimeCleanup();
        {

            HMENU hMenu = GetMenu(hGlobalWnd);
            if (hMenu)
            {
                DestroyMenu(hMenu);
            }
        }
        DestroyWindow(hGlobalWnd);
        PostQuitMessage(0);
        hGlobalWnd = 0;
        RedLog::LogEnsureSummary();
        HwCursor::ReleaseClip();
        pcCrash::Exit(GameLoop::EndRun());

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE)
        {
            HwCursor::ReleaseFocus();
        }
        return 0;

    case WM_KILLFOCUS:
        HwCursor::ReleaseFocus();
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_ERASEBKGND:
        return 1;

    case WM_ACTIVATEAPP:
        gAppActive = wParam != 0;
        if (!gAppActive)
        {
            HwCursor::ReleaseFocus();
        }
#ifdef OPENSWBF2_TEST
        if (wParam != 0)
        {
            LOG(LogCore, Inform, "Focus activated");
            if (pcCrash::HandsOffRequested())
            {
                LOG(LogCore, Error, "window activated under -handsoff");
            }
        }
#endif
        return 0;

    case kWmDpiChanged:
        PcWindow::OnDpiChanged(hWnd, wParam, lParam, RedRenderer::GetDisplayMode());
        return 0;

    case WM_DISPLAYCHANGE:
        RedRenderer::pcNoteMonitorChange(true);
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_MOVE:
        RedRenderer::pcNoteMonitorChange(false);
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_GETMINMAXINFO:
        if (UiSystem::ReadyForWindowResize() && RedRenderer::GetDisplayMode() == DisplayLogic::kModeWindowed)
        {
            DefWindowProcA(hWnd, Msg, wParam, lParam);
            MINMAXINFO* pBounds = (MINMAXINFO*)lParam;
            const DisplayLogic::Frame frame = PcWindow::MeasureFrame(GetWindowLongA(hWnd, GWL_STYLE),
                                                                       GetWindowLongA(hWnd, GWL_EXSTYLE), hWnd);
            const LONG minW = (LONG)DisplayLogic::kMinW + frame.r - frame.l;
            const LONG minH = (LONG)DisplayLogic::kMinH + frame.b - frame.t;
            if (pBounds->ptMinTrackSize.x < minW)
            {
                pBounds->ptMinTrackSize.x = minW;
            }
            if (pBounds->ptMinTrackSize.y < minH)
            {
                pBounds->ptMinTrackSize.y = minH;
            }
            return 0;
        }
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_ENTERSIZEMOVE:
        sDragSizing = true;
        sDragFrameTick = GetTickCount();
        SetTimer(hWnd, kDragFrameTimer, kDragFrameMs, 0);
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_TIMER:
        if (wParam == kDragFrameTimer)
        {
            RunDragFrame(hWnd);
            return 0;
        }
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_EXITSIZEMOVE:
        if (sDragSizing && UiSystem::ReadyForWindowResize() && PlayerProfile::CanDragResize() && !IsIconic(hWnd))
        {
            RECT client;
            if (GetClientRect(hWnd, &client))
            {
                RedRenderer::pcResizeWindowClient(client.right, client.bottom);
            }
        }
        KillTimer(hWnd, kDragFrameTimer);
        sDragSizing = false;
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED)
        {
            PcWindow::ApplyPending();
            const bool bWasMaximized = sMaximized;
            sMaximized = wParam == SIZE_MAXIMIZED;
            if (sMaxRestored && sMaximized != bWasMaximized && !PcWindow::IsApplying() &&
                RedRenderer::GetDisplayMode() == DisplayLogic::kModeWindowed)
            {
                DisplayCfg::SaveMaximized(sMaximized);
            }
            if ((sMaximized || bWasMaximized) && !sDragSizing && !PcWindow::IsApplying() &&
                UiSystem::ReadyForWindowResize() && PlayerProfile::CanDragResize())
            {
                RedRenderer::pcResizeWindowClient(LOWORD(lParam), HIWORD(lParam));
            }
            RunDragFrame(hWnd);
        }
        return DefWindowProcA(hWnd, Msg, wParam, lParam);

    case WM_SETCURSOR:
        if (LOWORD(lParam) != HTCLIENT)
        {
            return DefWindowProcA(hWnd, Msg, wParam, lParam);
        }
        if (!HwCursor::Software())
        {
            SetCursor(HwCursor::Current());
            return 1;
        }
        SetCursor(0);

        if (!g_bNoRender)
        {
            RedRenderer::SetCursorImage(
                RedTexture::s_textureHashTable.Find(0xA2BB0616 /* "mousecursor" */), 0, 0);
        }
        return 1;

    case WM_KEYDOWN:
        return 0;

    case WM_SYSCOMMAND:
        if (((wParam & 0xfff0) == SC_SIZE || (wParam & 0xfff0) == SC_MAXIMIZE ||
             ((wParam & 0xfff0) == SC_RESTORE && IsZoomed(hWnd))) &&
            UiSystem::ReadyForWindowResize() && !PlayerProfile::CanDragResize())
        {
            return 0;
        }
        if ((wParam & 0xfff0) == SC_KEYMENU && lParam != ' ')
        {
            return 0;
        }
        switch (wParam)
        {
        case SC_MINIMIZE:
            HwCursor::ReleaseClip();
            if (RedInputManager::GetMouse(0))
            {
                if (RedInputManager::GetMouse(0)->Exists())
                {
                    RedInputManager::GetMouse(0)->Remove();
                }
            }
            if (!PauseMenu::GetPaused(0))
            {
                SoundEnable(false);
            }
            return DefWindowProcA(hWnd, WM_SYSCOMMAND, SC_MINIMIZE, lParam);

        case SC_MAXIMIZE:
        case SC_RESTORE:
            if (!PauseMenu::GetPaused(0))
            {
                SoundEnable(true);
            }
            return DefWindowProcA(hWnd, WM_SYSCOMMAND, wParam, lParam);

        case SC_CLOSE:
            gIsQuitting = true;
            return DefWindowProcA(hWnd, WM_SYSCOMMAND, SC_CLOSE, lParam);

        case SC_TASKLIST:
        case SC_SCREENSAVE:
        case SC_MONITORPOWER:
            return 0;
        }
        return DefWindowProcA(hWnd, WM_SYSCOMMAND, wParam, lParam);
    }

    return DefWindowProcA(hWnd, Msg, wParam, lParam);
}

// FUNCTION: SWBF2 0x006174e0
void ActivateFrontline(bool bActivate)
{
    const bool bMinimize = DisplayLogic::MinimizeOnDeactivate(RedRenderer::GetDisplayMode());
    if (bActivate)
    {
        if (!PauseMenu::GetPaused(0))
        {
            SoundEnable(true);
        }
        SetCursor(HwCursor::Current());
        if (bMinimize && !g_bNoRender)
        {
            ShowWindow(hGlobalWnd, SW_RESTORE);
        }
        return;
    }

    if (gIsQuitting)
    {
        return;
    }

    if (GameState::GetState() != 0x11E1FC01 /* "shell" */ && PauseMenu::IsPauseAllowed())
    {
        LoadDisplay* pLoadDisplay = LoadDisplay::sInstance;

        if (pLoadDisplay &&
            pLoadDisplay->m_loadState ==
                LoadDisplay::LOAD_STATE_FINISHED)
        {
            PauseMenu::SetPaused(0, true);
            GameLoop::Pause();
        }
    }

    HwCursor::ReleaseClip();
    if (RedInputManager::GetMouse(0))
    {
        if (RedInputManager::GetMouse(0)->Exists())
        {
            RedInputManager::GetMouse(0)->Remove();
        }
    }

    SetCursor(LoadCursorA(hGlobalInstance, IDC_ARROW));
    if (bMinimize && !g_bNoRender)
    {
        ShowWindow(hGlobalWnd, SW_MINIMIZE);
    }
}

static bool DrainPeek(void*, MSG* pMsg)
{
    return PeekMessageA(pMsg, 0, 0, 0, PM_REMOVE) != 0;
}

static void DrainDispatch(void*, const MSG* pMsg)
{
    TranslateMessage(pMsg);
    DispatchMessageA(pMsg);
}

static __int64 DrainNow(void*)
{
    LARGE_INTEGER iNow;
    QueryPerformanceCounter(&iNow);
    return iNow.QuadPart;
}

// FUNCTION: SWBF2 0x006175d0
int __stdcall GameWinMain(HINSTANCE hInstance, HINSTANCE, char* lpCmdLine, int)
{
    pcCrash::EarlyCrashTest("early");

    char szKey[64];
    strncpy(szKey, "952F41D039DB4507A84B40488E76932F 0123456789ABCDECAT0123456IPA", 0x3D);

    gf::vendor::Probe();
    bool bRestarting = false;
    if (!gf::_sap()->Init(0x17AC, bRestarting) && bRestarting)
    {
        return 0;
    }
    pcCrash::Reinstall();

    bool bDedicated = strstr(lpCmdLine, "/autonet") != 0 &&
                      strstr(lpCmdLine, "dedicated") != 0;
    RedWarning::Init();
    GameLoop::SetNextMission(0);

    g_bNoRender = false;
    g_bNoWait = false;
    g_bNoSound = false;
    g_fFixedRate = 0.0f;
    ParseAutoNetCommandLine(lpCmdLine);

    ParseCommandLine(0, lpCmdLine);
    pcProgress::NoVictory(gNoVictory);
    DisplayCfg::Init();
    if (gUiDumpDir[0])
    {
        DisplayCfg::gDisplay.bBorderless = false;
    }
    PcWindow::InitDpi(DisplayCfg::gDisplay.bNoDpi);

    if (g_bNoRender || bDedicated)
    {
        SetErrorMode(SEM_FAILCRITICALERRORS);
        RedWarning::SetSuppressDialogs(true);
        pcCrash::StartWatchdog();
    }
    else if (pcCrash::Supervised())
    {
        pcCrash::StartWatchdog();
    }
    if (gSeedSet)
    {
        srand(gSeed);
    }

    RedWarning::SetSeverityToDestination(
        RED_LOG_DESTINATION_CONSOLE | RED_LOG_DESTINATION_TRACE, RedWarning::RED_SEVERITY_NONE);
    if (pcEnableLogging)
    {
        RedWarning::SetLogFileOverwrite(false);
        RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_FILE,
                                             (RedWarning::RED_ERROR_SEVERITY)RedLog::MinVerbosity());
        RedLog::Apply(pcCrash::GetBuildId());
        uintptr_t uArena = 0;
        size_t uArenaSize = 0;
        RedMiFirstArena(&uArena, &uArenaSize);
        pcProgress::Arena((const void*)uArena);
        LOG(LogCore, Inform,
            "Address space arena=0x%08IX arena_end=0x%08IX laa=%d steam=%d steam_api=0x%08IX "
            "Galaxy=0x%08IX GalaxyPeer=0x%08IX ffmpeg=0x%08IX",
            uArena, uArena + uArenaSize,
            pcCrash::IsLargeAddressAware() ? 1 : 0, gf::_sap()->IsInitialized() ? 1 : 0,
            (uintptr_t)GetModuleHandleA(gf::vendor::DllName("steam_api.dll", "steam_api64.dll")),
            (uintptr_t)GetModuleHandleA(gf::vendor::DllName("Galaxy.dll", "Galaxy64.dll")),
            (uintptr_t)GetModuleHandleA(gf::vendor::DllName("GalaxyPeer.dll", "GalaxyPeer64.dll")),
            (uintptr_t)GetModuleHandleA("openswbf2-ffmpeg.dll"));
        char const* pcHogVal = 0;
        int iHogLen = 0;
        char const* pcHogFault =
            pcCrash::FindCommandArg("-hogaddrspace", &pcHogVal, &iHogLen) ? pcCrash::HogLayoutFault() : 0;
        if (pcHogFault)
        {
            LOG(LogCore, Error, "-hogaddrspace left a wrong address layout: %s", pcHogFault);
        }
        gf::vendor::WriteLog();
        RedMiRegisterOutput();
        char acMiOptions[256];
        RedMiFormatOptions(acMiOptions, sizeof(acMiOptions));
        LOG(LogCore, Inform, "%s", acMiOptions);
        if (sbMiPurgeArgRejected)
        {
            LOG(LogCore, Warning, "-mipurge needs milliseconds, using 1000");
        }
        ReadHeapCapArgs(true);
        if (gNoVictory)
        {
            LOG(LogCore, Inform, "No victory");
        }
        char const* pcIgnored = 0;
        for (int i = 0; TestOnlyArgIgnored(i, &pcIgnored); ++i)
        {
            if (pcIgnored)
            {
                LOG(LogCore, Warning, "-%s needs a Test or Asan build, ignored", pcIgnored);
            }
        }
#ifdef OPENSWBF2_TEST
        pcCrash::LogPerturbState();
        pcCrash::LogRepeatState();
#endif
    }

    GalacticCensus::Init();
    if (gEawCampaign[0])
    {
        GalacticCensus::Run(g_bNoRender);
    }

    if (gUiDumpDir[0])
    {
        LOG(LogCore, Inform, "UiDump mode dir=%s list=%s window=%s fixedrate=%g seed=%u displayini=%s saves=%ls",
            gUiDumpDir, gUiDumpList, gUiDumpHidden ? "hidden" : "shown", g_fFixedRate, gSeed,
            DisplayCfg::gCliDisplay.acDisplayIni, (const wchar_t*)SAVE_DIRECTORY);
    }

    if (FixedFunctionArgIgnored())
    {
        LOG(LogCore, Warning, "-fixedfunction was removed, using the programmable pipeline");
    }

    if (!SettingsVm::Start())
    {
        char acReason[0x200];
        _snprintf(acReason, sizeof(acReason) - 1,
                  "The built-in Core settings could not be loaded. See the log for the setting that failed.");
        acReason[sizeof(acReason) - 1] = '\0';
        LOG(LogCore, Fatal, "%s", acReason);
        pcCrash::FatalMessageExit(acReason);
    }

    char acFpsText[16];
    DisplayCfg::FpsText(DisplayCfg::gDisplay, acFpsText, sizeof(acFpsText));
    LOG(LogCore, Inform, "Display settings fps=%s fov=%u hudscale=%u anisotropy=%u hudwidth=%u",
        acFpsText, DisplayCfg::gDisplay.uiFov, DisplayCfg::gDisplay.uiHudScale,
        DisplayCfg::gDisplay.uiAnisotropy, DisplayCfg::gDisplay.uiHudWidth);

#ifdef OPENSWBF2_RIDERLINK
    RiderLink::Start(g_bNoRender);
#else
    if (gLinkSwitchIgnored)
    {
        LOG(LogCore, Warning, "-riderlink is not in this build");
    }
#endif
    if (gEawCampaign[0])
    {
        GameState::SetState(GameState::kGalacticStateHash);
    }
    else if (GameLoop::mMissionScript[0])
    {
        GameState::SetState(0x8FF60339 /* "mission" */);
    }
    else
    {
        GameState::SetState(0x11E1FC01 /* "shell" */);
    }
#ifdef OPENSWBF2_TEST
    if (GameLoop::mMissionScript[0] && pcCrash::ShellFirstRequested())
    {
        GameState::SetState(0x11E1FC01);
    }
#endif

    if (g_bNoRender || bDedicated)
    {
        strcat(appName, " Dedicated");
    }

    MSG msg;
    WNDCLASSA wc;
    wc.style = CS_BYTEALIGNCLIENT | CS_OWNDC | CS_DBLCLKS | CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WindowProc;
    wc.cbClsExtra = 0;
    wc.cbWndExtra = 0;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconA(hInstance, MAKEINTRESOURCEA(101));
    wc.hCursor = 0;
    wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    wc.lpszMenuName = 0;
    wc.lpszClassName = appName;
    if (!RegisterClassA(&wc))
    {
        return 0;
    }

    const PlayerProfile::tPCOpt* pRemembered =
        PlayerProfile::LoadRemembered(GameLoop::mMissionScript[0] == 0);
    const DisplayLogic::DisplayMode eMode =
        DisplayLogic::ResolveMode(DisplayCfg::gDisplay.bBorderless, pcWindowed,
                                  pRemembered && pRemembered->mWindowed);
    DisplayLogic::WinStyle ws =
        DisplayLogic::WindowStyleFor(eMode, eMode != DisplayLogic::kModeWindowed && !g_bNoRender);
    if (g_bNoRender)
    {
        ws.style &= ~WS_VISIBLE;
        ws.exStyle = 0;
    }
    if (gUiDumpHidden)
    {
        ws.style &= ~WS_VISIBLE;
    }

    const bool bRememberedSize =
        pRemembered && !(pcWidth > 0 && pcHeight > 0) &&
        DisplayLogic::SizeInBounds(pRemembered->mResolutionX, pRemembered->mResolutionY);
    const unsigned long ulClientW = bRememberedSize ? pRemembered->mResolutionX : (pcWidth ? pcWidth : 800);
    const unsigned long ulClientH = bRememberedSize ? pRemembered->mResolutionY : (pcHeight ? pcHeight : 600);

    DisplayLogic::Rect monitor = {0, 0, 0, 0};
    DisplayLogic::Rect work = {0, 0, 0, 0};
    DisplayLogic::Rect rc;
    if (!g_bNoRender && PcWindow::PrimaryMonitorRects(monitor, work))
    {
        DisplayLogic::Frame frame = PcWindow::MeasureFrame(ws.style, ws.exStyle, 0);
        rc = DisplayLogic::PlaceWindow(eMode, monitor, work, ulClientW, ulClientH, frame);
    }
    else
    {
        RECT rcAdj;
        SetRect(&rcAdj, 0, 0, ulClientW, ulClientH);
        AdjustWindowRect(&rcAdj, ws.style, FALSE);
        rc.l = 0;
        rc.t = 0;
        rc.r = rcAdj.right - rcAdj.left;
        rc.b = rcAdj.bottom - rcAdj.top;
    }

    char szTitle[264];
    strcpy(szTitle, "Star Wars Battlefront II");
    if (strcmp(autoNetSession, "") != 0)
    {
        strcat(szTitle, " : ");
        strcat(szTitle, autoNetSession);
    }

    hGlobalInstance = hInstance;
    hGlobalWnd = CreateWindowExA(ws.exStyle, appName, "Star Wars Battlefront II", ws.style,
                                 rc.l, rc.t, rc.r - rc.l, rc.b - rc.t,
                                 g_bNoRender ? HWND_MESSAGE : 0, 0, hInstance, 0);
    RedRenderer::pcSeedDisplayMode(eMode);

    if (pcEnableLogging)
    {
        LOG(LogCore, Inform, "Process DPI awareness=%s dpi=%u",
            DisplayLogic::DpiLevelName(PcWindow::GetDpiLevel()), PcWindow::QueryDpi(hGlobalWnd));
    }

    if (pcPostInstall)
    {
        Snd::File::SystemOpen(0x7FFFFFFF);
        Snd::Globals::smAlloc = malloc;
        Snd::Globals::smFree = free;
        RedVideoConfig::VidMode_InitProbe();
        Snd::File::SystemClose();
        return 0;
    }

    FrameLimiter::Init(g_bNoRender);

    if (!g_bNoRender)
    {
        SetICMMode(GetDC(hGlobalWnd), ICM_OFF);
    }

    bool bActive = true;
    msg.message = 0;
    PeekMessageA(&msg, 0, 0, 0, PM_NOREMOVE);
    if (msg.message != WM_QUIT)
    {
        MessageDrain::DrainOps ops;
        ops.Peek = DrainPeek;
        ops.Dispatch = DrainDispatch;
        ops.Now = DrainNow;
        ops.pCtx = 0;
        LARGE_INTEGER iFreq;
        QueryPerformanceFrequency(&iFreq);
        const __int64 iDrainTicks = iFreq.QuadPart * MessageDrain::kMaxMsPerPass / 1000;

        for (;;)
        {
            MessageDrain::DrainResult r =
                MessageDrain::DrainMessages(ops, MessageDrain::kMaxMsgsPerPass, iDrainTicks);
            if (r.bQuit)
            {
                break;
            }

            if (bActive != gAppActive && !gNoFocusPause)
            {
                bActive = gAppActive;

                ActivateFrontline(bActive);
            }

            if (!bActive)
            {
                Sleep(10);
            }
            sInGameUpdate = true;
            const bool bRunning = GameState::Update();
            sInGameUpdate = false;
            if (!sMaxRestored && !gLoading && !gUiDumpDir[0] && UiSystem::ReadyForWindowResize() &&
                PlayerProfile::CanDragResize() && !IsIconic(hGlobalWnd))
            {
                sMaxRestored = true;
                if (RedRenderer::GetDisplayMode() == DisplayLogic::kModeWindowed && DisplayCfg::LoadMaximized())
                {
                    ShowWindow(hGlobalWnd, SW_MAXIMIZE);
                }
            }
            if (!bRunning)
            {
                SendMessageA(hGlobalWnd, WM_CLOSE, 0, 0);
            }
            if (sCloseDeferred && !gLoading)
            {
                sCloseDeferred = false;
                PostMessageA(hGlobalWnd, WM_CLOSE, 0, 0);
            }
        }
    }

    InitializeMainCameraState();
    FrameLimiter::Shutdown();
    return 0;
}

// FUNCTION: SWBF2 0x00617ac0
int __stdcall WinMain(HINSTANCE hInstance, HINSTANCE, char* lpCmdLine, int)
{
    pcCrash::Install();
    __try
    {
        return GameWinMain(hInstance, 0, lpCmdLine, 0);
    }
    __except (pcCrash::Filter(GetExceptionInformation()))
    {
        pcCrash::Exit(3);
    }
}

// FUNCTION: SWBF2 0x00617b50
void PumpWaitingMessages()
{
    MSG msg;
    while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
}

// FUNCTION: SWBF2 0x00617bb0
galaxy::api::INetworking* GetGalaxyNetworking()
{
    if (!gf::vendor::GalaxyGetInstance())
    {
        return 0;
    }
    galaxy::api::IGalaxy* pGalaxy = gf::vendor::GalaxyGetInstance();
    return pGalaxy->Networking();
}

// FUNCTION: SWBF2 0x00617bd0
galaxy::api::INetworking* GetGalaxyHostNetworking()
{
    if (!gf::vendor::GalaxyGetInstance())
    {
        return 0;
    }
    galaxy::api::IGalaxy* pGalaxy = gf::vendor::GalaxyGetInstance();
    return pGalaxy->ServerNetworking();
}

// FUNCTION: SWBF2 0x006ccc90
void InitializeMainCameraState()
{
}


