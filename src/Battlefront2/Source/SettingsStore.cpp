#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#include "SettingsStore.h"
#include "ColorControl.h"
#include "FLGuiManager.h"
#include "FLInputManager.h"
#include "GameLoop.h"
#include "GameSoundEngine.h"
#include "GameState.h"
#include "GameVoiceChat.h"
#include "NetGame.h"
#include "PauseMenu.h"
#include "PlayerProfile.h"
#include "ToolTips.h"
#include "VoiceChatNode.h"
#include "Battlefront2/Platform/Pc/pcSaveDevice.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "RedEngineFL/Graphics/PC/pcDisplayLogic.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Graphics/PC/pcRedAutoSettings.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Util/RedLog.h"
#include "SoundFL/source/sndenginebase.h"
#include "SoundFL/source/win/sndengine.h"

extern bool pcWindowed;

namespace Lua_Callbacks
{
extern bool sSoundEnabled;
}

namespace SaveGameManager
{
bool InMemoryMode();
}

namespace SettingsStore
{

void ReadDisplay(const DisplayCfg::DisplaySettings& rDisplay, const PlayerProfile::tPCOpt& rPC, bool bCliWindowed,
                 DisplayState& rOut)
{
    const DisplayLogic::DisplayMode eMode =
        DisplayLogic::ResolveMode(rDisplay.bBorderless, bCliWindowed, rPC.mWindowed != 0);
    const unsigned int uiVsync = DisplayLogic::EffectiveVsync(
        (rDisplay.uiSet & DisplayCfg::kVsync) != 0, rDisplay.uiVsync, rPC.mVSync != 0);
    const bool bAuto = (rDisplay.uiSet & DisplayCfg::kFps) == 0;
    rOut.iMode = (int)eMode + 1;
    rOut.iVsync = (int)uiVsync + 1;
    rOut.iFps = bAuto ? kFpsAuto : (int)rDisplay.uiFps;
    rOut.iFov = (int)rDisplay.uiFov;
    rOut.iHudScale = (int)rDisplay.uiHudScale;
    rOut.iHudWidth = (int)rDisplay.uiHudWidth;
    rOut.iAnisotropy = (int)rDisplay.uiAnisotropy;
    rOut.iFutureFrames = rDisplay.bNoWaitQuery ? 2 : 1;
}

unsigned int NextAdapter()
{
    unsigned int uiNextAdapter = RedRenderer::pcGetRunningAdapter();
    if (DisplayCfg::gCliDisplay.uiSet & DisplayCfg::kAdapter)
    {
        uiNextAdapter = DisplayCfg::gCliDisplay.uiAdapter;
    }
    else if (DisplayCfg::GetPendingAdapter().bSet)
    {
        uiNextAdapter = DisplayCfg::GetPendingAdapter().uiIndex;
    }
    else if (DisplayCfg::gIniDisplay.uiSet & DisplayCfg::kAdapter)
    {
        uiNextAdapter = DisplayCfg::gIniDisplay.uiAdapter;
    }
    return uiNextAdapter;
}

unsigned int AnisotropyShown()
{
    unsigned int uiAnisotropyMax = 0;
    return RedRenderer::pcAnisotropyLevel(DisplayCfg::gDisplay.uiAnisotropy, uiAnisotropyMax);
}

const char* FpsAutoFormat(int& riFps)
{
    const DisplayLogic::FpsCap kAuto = DisplayLogic::ResolveFpsCap(false, 0, RedRenderer::pcGetRefreshRead());
    const bool bAutoRate = kAuto.eSource == DisplayLogic::kCapAuto;
    riFps = (int)(bAutoRate ? kAuto.uiFps : DisplayLogic::kFallbackFps);
    return bAutoRate ? "Auto (%d Hz)" : "Auto (%d)";
}

void ReadVideo(float afOut[19])
{
    int iMasterQuality = 0;
    int iUnknown0038 = 0;
    int iTextureDetail = 0;
    int iTextureQuality = 0;
    float fUnknown0018 = 0.5f;
    float fUnknown001C = 0.5f;
    float fUnknown0024 = 0.5f;
    float fUnknown0020 = 0.5f;
    int iWaterQuality = 0;
    int iTerrainQuality = 0;
    int iParticleQuality = 0;
    int iShadowQuality = 0;
    int iSpecularQuality = 0;
    int iMotionBlur = 0;
    int iDistortion = 0;
    int iWindowed = 0;
    int iBumpMapping = 0;
    int iVSync = 0;
    int iUnknown0028 = 0;

    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile)
    {
        const PlayerProfile::tPCOpt& rPC = pProfile->mPCOptions;
        const RenderOptionsT& rOpts = rPC.renderOptions;
        iMasterQuality = rOpts.masterQuality;
        iUnknown0038 = rOpts.mGraphicsTier;
        iTextureDetail = rOpts.textureDetail;
        iTextureQuality = rOpts.textureQuality;
        fUnknown0018 = rOpts.mGammaBrightness;
        fUnknown001C = rOpts.mGammaContrast;
        fUnknown0024 = rOpts.mFarSceneRangeFactor;
        fUnknown0020 = rOpts.mNearSceneFadeFactor;
        iWaterQuality = rOpts.waterQuality;
        iTerrainQuality = rOpts.terrainQuality;
        iParticleQuality = rOpts.particleQuality;
        iShadowQuality = rOpts.shadowQuality;
        iSpecularQuality = rOpts.specularQuality;
        iBumpMapping = rOpts.bumpMapping;
        iMotionBlur = rOpts.motionBlur;
        iDistortion = rOpts.distortion;
        iWindowed = rPC.mWindowed;
        iVSync = rPC.mVSync;
        iUnknown0028 = rOpts.mEnableHDR;

        if (fUnknown0018 < 0.2f)
        {
            fUnknown0018 = 0.2f;
        }
        else if (fUnknown0018 > 0.8f)
        {
            fUnknown0018 = 0.8f;
        }
        if (fUnknown001C < 0.2f)
        {
            fUnknown001C = 0.2f;
        }
        else if (fUnknown001C > 0.8f)
        {
            fUnknown001C = 0.8f;
        }
        if (fUnknown0024 < 0.0f)
        {
            fUnknown0024 = 0.0f;
        }
        else if (fUnknown0024 > 1.0f)
        {
            fUnknown0024 = 1.0f;
        }
        if (fUnknown0020 < 0.0f)
        {
            fUnknown0020 = 0.0f;
        }
        else if (fUnknown0020 > 1.0f)
        {
            fUnknown0020 = 1.0f;
        }
    }

    afOut[0] = (float)(iMasterQuality + 1);
    afOut[1] = (float)(iUnknown0038 + 1);
    afOut[2] = (float)(iTextureDetail + 1);
    afOut[3] = (float)(iTextureQuality + 1);
    afOut[4] = fUnknown0018;
    afOut[5] = fUnknown001C;
    afOut[6] = fUnknown0024;
    afOut[7] = fUnknown0020;
    afOut[8] = (float)(iWaterQuality + 1);
    afOut[9] = (float)(iTerrainQuality + 1);
    afOut[10] = (float)(iParticleQuality + 1);
    afOut[11] = (float)(iShadowQuality + 1);
    afOut[12] = (float)(iSpecularQuality + 1);
    afOut[13] = (float)(iUnknown0028 + 1);
    afOut[14] = (float)(iBumpMapping + 1);
    afOut[15] = (float)(iMotionBlur + 1);
    afOut[16] = (float)(iDistortion + 1);
    afOut[17] = (float)(iWindowed + 1);
    afOut[18] = (float)(iVSync + 1);
}

RawControllerInputs* MenuJoystick()
{
    return FLInputManager::s_instance.GetPlayerJoystick(GuiManager::GetJoystickFromViewport(GuiManager::mCurViewport));
}

RawControllerInputs* PausingJoystick()
{
    return FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport());
}

float MouseSensitivity()
{
    float fSensitivity = 0.0f;
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile)
    {
        int iMode = MenuJoystick()->GetInputMode();
        fSensitivity = pProfile->mGameOptions.mMouseSensitivity[iMode];
    }
    return fSensitivity;
}

int JoySensitivity(int iAxis)
{
    int iSensitivity = 0;
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile)
    {
        int iMode = MenuJoystick()->GetInputMode();
        if (iAxis == 0)
        {
            iSensitivity = pProfile->mGameOptions.mJoystickSensitivityX[iMode];
        }
        else
        {
            iSensitivity = pProfile->mGameOptions.mJoystickSensitivityY[iMode];
        }
    }
    return iSensitivity;
}

int DeadZone()
{
    int iDeadZone = 5;
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile)
    {
        iDeadZone = pProfile->mGameOptions.mDeadZone;
    }
    return iDeadZone;
}

int YAxisFlip()
{
    return GameLoop::GetJoystickYFlip();
}

int MouseTurnAssist()
{
    RawControllerInputs* pJoystick = PausingJoystick();
    return pJoystick->GetMouseAssist();
}

int ControlScale(const PlayerProfile::tProfile* pProfile, int iAxis)
{
    int iScale = 0;
    if (pProfile)
    {
        RawControllerInputs* pJoystick = PausingJoystick();
        if (PblInBounds(pProfile->mGameOptions.mControllerScale, iAxis))
        {
            iScale = pProfile->mGameOptions.mControllerScale[iAxis][pJoystick->GetInputMode()];
        }
    }
    return iScale;
}

bool ReadGeneral(GeneralState& rOut)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile)
    {
        return false;
    }
    const PlayerProfile::tGameOpt& rGame = pProfile->mGameOptions;
    const PlayerProfile::tToolTipOpt& rTips = pProfile->mToolTipOptions;
    rOut.bFirstPerson = rGame.mCockpitCam;
    rOut.bFirstPersonFlyer = rGame.mCockpitCamFlyer;
    rOut.bRumble = rGame.mbRumble;
    rOut.bAutoAim = rGame.mbTargetAutoTracking;
    rOut.iFriendlyFire = (int)rGame.mFriendlyFire;
    rOut.bHeroes = rGame.mbHerosEnabled;
    rOut.iDifficulty = (int)rGame.mCurDiffLevel;
    rOut.bToolTips = rTips.mOn;
    rOut.bToolTipAuto = !rTips.mOn && !rTips.mOff;
    rOut.bAimAssist = rGame.mbAimAssist;
    rOut.bStickyReticule = rGame.mbStickyReticule;
    rOut.bFlyerRolling = rGame.mbFlyerRolling;
    rOut.bObjectiveDetails = rGame.mbObjectiveDetails;
    rOut.bMovieSubtitles = rGame.mu8MovieSubtitles != 0;
    rOut.bSoldierHints = rGame.mbSoldierHints;
    rOut.fReticuleAlpha = rGame.mReticuleAlpha;
    return true;
}

void ReadOnline(OnlineState& rOut)
{
    rOut.bAppearOffline = false;
    rOut.bVoiceMask = false;
    rOut.iTVVoiceVol = 10;
    rOut.iVoiceRecordVol = 10;
    rOut.iVoicePlayVol = 10;
    rOut.iPlayersSupported = 0;
    rOut.iTurnsPerSecond = 0;
    rOut.iOnlineIcon = 0;
    rOut.bAllRegions = false;

    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile)
    {
        const PlayerProfile::tOnlineOpt& rOnline = pProfile->mOnlineOptions;
        rOut.bAppearOffline = rOnline.mu8AppearOffline != 0;
        rOut.bVoiceMask = rOnline.mu8VoiceMask != 0;
        rOut.iTVVoiceVol = rOnline.mu8VoiceToTVVol;
        rOut.iVoiceRecordVol = rOnline.mu8VoiceRecordVol;
        rOut.iVoicePlayVol = rOnline.mu8VoicePlayVol;
        rOut.iPlayersSupported = rOnline.mu8PlayersSupported;
        rOut.iTurnsPerSecond = rOnline.mu8TurnsPerSecond;
        rOut.iOnlineIcon = rOnline.mOnlineIcon;
        rOut.bAllRegions = rOnline.mShowAllRegions != 0;
        if (rOut.iPlayersSupported >= 9)
        {
            rOut.iPlayersSupported = 8;
        }
    }
    if (rOut.iTurnsPerSecond == 0)
    {
        rOut.iTurnsPerSecond = 20;
    }
}

bool VoiceEnabled(unsigned int uiJoystick)
{
    int iPlayer = uiJoystick;
    if (GameState::GetState() != 0x11e1fc01)
    {
        iPlayer = NetGame::GetLocalIndex(PauseMenu::GetPausingViewport());
    }

    bool bEnabled = false;
    if (iPlayer >= 0)
    {
        VoiceChat::Node* pNode = (VoiceChat::Node*)GameVoiceChat::FindNodeByDeviceID(uiJoystick);
        bEnabled = pNode && pNode->GetID() != 0xFF;
    }
    return bEnabled;
}

void ReadVolumes(VolumeState& rOut)
{
    rOut.fMaster = 0.0f;
    rOut.fMusic = 0.0f;
    rOut.fSFX = 0.0f;
    rOut.fSpeech = 0.0f;
    rOut.fBattleSpeech = 0.0f;
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (pProfile)
    {
        const PlayerProfile::tSoundOpt& opt = pProfile->mSoundOptions;
        rOut.fMaster = (float)opt.mu8MasterVol;
        rOut.fMusic = (float)opt.mu8MusicVol;
        rOut.fSFX = (float)opt.mu8SFXVol;
        rOut.fSpeech = (float)opt.mu8SpeechVol;
        rOut.fBattleSpeech = (float)opt.mu8BattleSpeechVol;
    }
}

int OutputMode()
{
    return (int)Snd::EngineBase::smSpeakerConfig;
}

int MixConfig()
{
    return (int)Snd::Engine::GetMixConfig();
}

bool EffectsEnabled()
{
    return Snd::Engine::smSoftwareEffectsEnabled || Snd::Engine::smHardwareEffectsAvailable;
}

bool BassManagement()
{
    return Snd::Engine::GetBassManagement() != 0;
}

const char* MenuKeyName(int iKey)
{
    static const char* const sapcKeys[kMenuKeyCount] =
    {
        "mode", "refresh", "vsync", "fps", "futureframes", "fov", "hudscale", "hudwidth", "anisotropy",
    };
    return iKey >= 0 && iKey < kMenuKeyCount ? sapcKeys[iKey] : 0;
}

unsigned int CliRefresh()
{
    const DisplayCfg::DisplaySettings& rDisplay = DisplayCfg::gDisplay;
    return (rDisplay.uiCliMask & DisplayCfg::kRefresh) ? rDisplay.uiRefresh : 0;
}

bool CommitResolution(int iResX, int iResY)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile
        && (pProfile->mPCOptions.mResolutionX != iResX
            || pProfile->mPCOptions.mResolutionY != iResY))
    {
        pProfile->mPCOptions.mResolutionX = (unsigned short)iResX;
        pProfile->mPCOptions.mResolutionY = (unsigned short)iResY;
        pProfile->UpdateProfCRC();
    }
    return pProfile != 0;
}

bool CommitPcVideo(const float afArg[21])
{
    RenderOptionsT opts;
    opts.masterQuality = (int)afArg[0] - 1;
    opts.mGraphicsTier = (int)afArg[1] - 1;
    opts.textureDetail = (QualityT)((int)afArg[2] - 1);
    opts.textureQuality = (TextureQualityT)((int)afArg[3] - 1);
    RedMultiSampleType eMultiSample = (RedMultiSampleType)(int)afArg[4];
    unsigned long ulMultiSampleQuality = (int)afArg[5];
    opts.waterQuality = (QualityT)((int)afArg[6] - 1);
    opts.terrainQuality = (QualityT)((int)afArg[7] - 1);
    opts.particleQuality = (QualityT)((int)afArg[8] - 1);
    opts.shadowQuality = (Quality2T)((int)afArg[9] - 1);
    opts.specularQuality = (Quality2T)((int)afArg[10] - 1);
    opts.mEnableHDR = (int)afArg[11] - 1 != 0;
    opts.bumpMapping = (int)afArg[12] - 1 != 0;
    opts.motionBlur = (int)afArg[13] - 1 != 0;
    opts.distortion = (int)afArg[14] - 1 != 0;
    bool bWindowed = (int)afArg[15] - 1 != 0;
    opts.mGammaBrightness = afArg[16];
    opts.mGammaContrast = afArg[17];
    opts.mFarSceneRangeFactor = afArg[18];
    opts.mNearSceneFadeFactor = afArg[19];
    bool bVSync = (int)afArg[20] - 1 != 0;

    if (opts.mGammaBrightness < 0.2f)
    {
        opts.mGammaBrightness = 0.2f;
    }
    else if (opts.mGammaBrightness > 0.8f)
    {
        opts.mGammaBrightness = 0.8f;
    }
    if (opts.mGammaContrast < 0.2f)
    {
        opts.mGammaContrast = 0.2f;
    }
    else if (opts.mGammaContrast > 0.8f)
    {
        opts.mGammaContrast = 0.8f;
    }
    if (opts.mFarSceneRangeFactor < 0.0f)
    {
        opts.mFarSceneRangeFactor = 0.0f;
    }
    else if (opts.mFarSceneRangeFactor > 1.0f)
    {
        opts.mFarSceneRangeFactor = 1.0f;
    }
    if (opts.mNearSceneFadeFactor < 0.0f)
    {
        opts.mNearSceneFadeFactor = 0.0f;
    }
    else if (opts.mNearSceneFadeFactor > 1.0f)
    {
        opts.mNearSceneFadeFactor = 1.0f;
    }

    RedAutoSettings::_SetGeneration(&opts);

    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (!pProfile)
    {
        return false;
    }

    if (!RedVideoConfig::VidMode_Usable(pProfile->mPCOptions.mResolutionX, pProfile->mPCOptions.mResolutionY,
                                        eMultiSample, ulMultiSampleQuality))
    {
        eMultiSample = RED_MULTISAMPLE_NONE;
        ulMultiSampleQuality = 0;
    }

    bool bChanged = false;
    if (opts.masterQuality != pProfile->mPCOptions.renderOptions.masterQuality) { pProfile->mPCOptions.renderOptions.masterQuality = opts.masterQuality; bChanged = true; }
    if (opts.mGraphicsTier != pProfile->mPCOptions.renderOptions.mGraphicsTier) { pProfile->mPCOptions.renderOptions.mGraphicsTier = opts.mGraphicsTier; bChanged = true; }
    if (opts.textureDetail != pProfile->mPCOptions.renderOptions.textureDetail) { pProfile->mPCOptions.renderOptions.textureDetail = opts.textureDetail; bChanged = true; }
    if (opts.textureQuality != pProfile->mPCOptions.renderOptions.textureQuality) { pProfile->mPCOptions.renderOptions.textureQuality = opts.textureQuality; bChanged = true; }
    if (eMultiSample != pProfile->mPCOptions.mMultiSample) { pProfile->mPCOptions.mMultiSample = eMultiSample; bChanged = true; }
    if (ulMultiSampleQuality != pProfile->mPCOptions.mMultiSampleQuality) { pProfile->mPCOptions.mMultiSampleQuality = ulMultiSampleQuality; bChanged = true; }
    if (opts.waterQuality != pProfile->mPCOptions.renderOptions.waterQuality) { pProfile->mPCOptions.renderOptions.waterQuality = opts.waterQuality; bChanged = true; }
    if (opts.terrainQuality != pProfile->mPCOptions.renderOptions.terrainQuality) { pProfile->mPCOptions.renderOptions.terrainQuality = opts.terrainQuality; bChanged = true; }
    if (opts.particleQuality != pProfile->mPCOptions.renderOptions.particleQuality) { pProfile->mPCOptions.renderOptions.particleQuality = opts.particleQuality; bChanged = true; }
    if (opts.shadowQuality != pProfile->mPCOptions.renderOptions.shadowQuality) { pProfile->mPCOptions.renderOptions.shadowQuality = opts.shadowQuality; bChanged = true; }
    if (opts.specularQuality != pProfile->mPCOptions.renderOptions.specularQuality) { pProfile->mPCOptions.renderOptions.specularQuality = opts.specularQuality; bChanged = true; }
    if (opts.mEnableHDR != pProfile->mPCOptions.renderOptions.mEnableHDR) { pProfile->mPCOptions.renderOptions.mEnableHDR = opts.mEnableHDR; bChanged = true; }
    if (opts.bumpMapping != pProfile->mPCOptions.renderOptions.bumpMapping) { pProfile->mPCOptions.renderOptions.bumpMapping = opts.bumpMapping; bChanged = true; }
    if (opts.motionBlur != pProfile->mPCOptions.renderOptions.motionBlur) { pProfile->mPCOptions.renderOptions.motionBlur = opts.motionBlur; bChanged = true; }
    if (opts.distortion != pProfile->mPCOptions.renderOptions.distortion) { pProfile->mPCOptions.renderOptions.distortion = opts.distortion; bChanged = true; }
    if (bWindowed != pProfile->mPCOptions.mWindowed && bWindowed != PlayerProfile::SessionWindowed(pProfile->mPCOptions))
    {
        pProfile->mPCOptions.mWindowed = bWindowed;
        bChanged = true;
    }
    if (bVSync != pProfile->mPCOptions.mVSync) { pProfile->mPCOptions.mVSync = bVSync; bChanged = true; }
    if (opts.mGammaBrightness != pProfile->mPCOptions.renderOptions.mGammaBrightness) { pProfile->mPCOptions.renderOptions.mGammaBrightness = opts.mGammaBrightness; bChanged = true; }
    if (opts.mGammaContrast != pProfile->mPCOptions.renderOptions.mGammaContrast) { pProfile->mPCOptions.renderOptions.mGammaContrast = opts.mGammaContrast; bChanged = true; }
    if (opts.mFarSceneRangeFactor != pProfile->mPCOptions.renderOptions.mFarSceneRangeFactor) { pProfile->mPCOptions.renderOptions.mFarSceneRangeFactor = opts.mFarSceneRangeFactor; bChanged = true; }
    if (opts.mNearSceneFadeFactor != pProfile->mPCOptions.renderOptions.mNearSceneFadeFactor) { pProfile->mPCOptions.renderOptions.mNearSceneFadeFactor = opts.mNearSceneFadeFactor; bChanged = true; }

    if (bChanged)
    {
        pProfile->UpdateProfCRC();
        pProfile->mPCOptions.ApplyPostLoadSettings();
    }
    PlayerProfile::ApplyLiveDisplay();
    return true;
}

namespace
{

bool MenuUInt(const MenuArg& rArg, unsigned int uiMax, unsigned int& uiOut)
{
    const double dValue = rArg.dValue;
    if (!rArg.bNumber || dValue != dValue || dValue < 0.0 || dValue > (double)uiMax
        || dValue != (double)(unsigned int)dValue)
    {
        return false;
    }
    uiOut = (unsigned int)dValue;
    return true;
}

bool MenuFps(const MenuArg& rArg, bool& bAuto, unsigned int& uiOut)
{
    if (rArg.bNumber && rArg.dValue == (double)kFpsAuto)
    {
        bAuto = true;
        uiOut = 0;
        return true;
    }
    bAuto = false;
    return MenuUInt(rArg, DisplayCfg::kFpsMax, uiOut);
}

bool MenuKeep(const MenuArg& rArg, unsigned int uiMax, unsigned int uiCurrent, unsigned int& uiOut)
{
    if (!rArg.bPresent)
    {
        uiOut = uiCurrent;
        return true;
    }
    return MenuUInt(rArg, uiMax, uiOut);
}

}

bool CommitDisplayMenu(const MenuArg akArgs[kMenuKeyCount], bool bDefaults)
{
    const bool bLiveOnly = !akArgs[kMenuMode].bPresent;
    unsigned int uiMode = 0;
    unsigned int uiRefresh = 0;
    unsigned int uiVsync = 0;
    unsigned int uiFps = 0;
    unsigned int uiFutureFrames = 0;
    bool bOk = bLiveOnly || (MenuUInt(akArgs[kMenuMode], DisplayCfg::kModeMax + 1, uiMode) && uiMode >= 1);
    bOk = bOk && (bLiveOnly || MenuUInt(akArgs[kMenuRefresh], DisplayCfg::kRefreshMax, uiRefresh));
    bOk = bOk && (bLiveOnly || (MenuUInt(akArgs[kMenuVsync], DisplayCfg::kVsyncMax + 1, uiVsync) && uiVsync >= 1));
    bool bFpsAuto = false;
    bOk = bOk && MenuFps(akArgs[kMenuFps], bFpsAuto, uiFps);
    bOk = bOk && (bLiveOnly || (MenuUInt(akArgs[kMenuFutureFrames], 2, uiFutureFrames) && uiFutureFrames >= 1));
    const DisplayCfg::DisplaySettings& rDisplay = DisplayCfg::gDisplay;
    unsigned int uiFov = rDisplay.uiFov;
    unsigned int uiHudScale = rDisplay.uiHudScale;
    unsigned int uiHudWidth = rDisplay.uiHudWidth;
    unsigned int uiAnisotropy = rDisplay.uiAnisotropy;
    bOk = bOk && MenuKeep(akArgs[kMenuFov], DisplayCfg::kFovMax, rDisplay.uiFov, uiFov);
    bOk = bOk && MenuKeep(akArgs[kMenuHudScale], DisplayCfg::kHudScaleMax, rDisplay.uiHudScale, uiHudScale);
    bOk = bOk && MenuKeep(akArgs[kMenuHudWidth], DisplayCfg::kHudWidthMax, rDisplay.uiHudWidth, uiHudWidth);
    bOk = bOk
        && MenuKeep(akArgs[kMenuAnisotropy], DisplayCfg::kAnisotropyMax, rDisplay.uiAnisotropy, uiAnisotropy);

    DisplayCfg::MenuFields kFields;
    DisplayCfg::MenuFieldsFrom(rDisplay, kFields);
    kFields.bLiveOnly = bLiveOnly;
    kFields.bDefaults = bDefaults;
    kFields.uiMode = bOk && !bLiveOnly ? uiMode - 1 : 0;
    kFields.uiRefresh = bLiveOnly ? kFields.uiRefresh : uiRefresh;
    kFields.uiVsync = bOk && !bLiveOnly ? uiVsync - 1 : 0;
    kFields.bFpsAuto = bFpsAuto;
    kFields.uiFps = uiFps;
    kFields.bWaitQuery = bLiveOnly ? kFields.bWaitQuery : uiFutureFrames == 1;
    kFields.uiFov = uiFov;
    kFields.uiHudScale = uiHudScale;
    kFields.uiHudWidth = uiHudWidth;
    kFields.uiAnisotropy = uiAnisotropy;
    bOk = bOk && DisplayCfg::ValidateMenu(kFields);

    if (!bOk)
    {
        LOG(LogRender, Warning, "Display menu options rejected");
        return false;
    }
    return PlayerProfile::ApplyMenuDisplay(kFields);
}

bool CommitAdapter(double dIndex)
{
    unsigned int uiIndex = 0xFFFFFFFFu;
    if (dIndex >= 0.0 && dIndex < 4096.0 && dIndex == (double)(unsigned int)dIndex)
    {
        uiIndex = (unsigned int)dIndex;
    }
    return RedRenderer::pcRequestAdapter(uiIndex);
}

bool CommitGamma(float fBrightness, float fContrast)
{
    if (ColorControl::s_pInstance)
    {
        ColorControl::s_pInstance->SetLevel(COLORCONTROL_GAMMA_CONTRAST, fContrast);
        ColorControl::s_pInstance->SetLevel(COLORCONTROL_GAMMA_BRIGHTNESS, fBrightness);
        ColorControl::s_pInstance->Update(0.0f);
    }
    return true;
}

bool CommitGeneral(const GeneralArgs& rArgs)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile)
    {
        return false;
    }

    PlayerProfile::tGameOpt& rGame = pProfile->mGameOptions;
    rGame.mCockpitCam = rArgs.bFirstPerson;
    rGame.mCockpitCamFlyer = rArgs.bFirstPersonFlyer;
    rGame.mbRumble = rArgs.bRumble;
    rGame.mbTargetAutoTracking = rArgs.bAutoAim;

    int iFriendlyFire = rArgs.iFriendlyFire;
    if (iFriendlyFire != 0 && iFriendlyFire != 100)
    {
        iFriendlyFire = 0;
    }
    rGame.mFriendlyFire = (unsigned char)iFriendlyFire;

    rGame.mbHerosEnabled = rArgs.bHeroes;
    rGame.mbAimAssist = rArgs.bAimAssist;
    rGame.mbStickyReticule = rArgs.bStickyReticule;
    rGame.mbFlyerRolling = rArgs.bFlyerRolling;
    rGame.mbObjectiveDetails = rArgs.bObjectiveDetails;
    rGame.mu8MovieSubtitles = rArgs.bMovieSubtitles;
    rGame.mbSoldierHints = rArgs.bSoldierHints;
    rGame.mReticuleAlpha = rArgs.fReticuleAlpha;

    int iDifficulty = rArgs.iDifficulty;
    if (iDifficulty < eDIFFICULTY_EASY || iDifficulty >= eDIFFICULTY_LAST)
    {
        iDifficulty = eDIFFICULTY_MEDIUM;
    }
    if (rGame.mCurDiffLevel != iDifficulty || PlayerPrefs::mAllUserPrefs[0].mDifficulty != iDifficulty)
    {
        PlayerPrefs::mAllUserPrefs[0].mDifficulty = (eGAME_DIFFICULTY)iDifficulty;
        rGame.mCurDiffLevel = (eGAME_DIFFICULTY)iDifficulty;
    }

    pProfile->ApplySettings();
    pProfile->UpdateProfCRC();
    return true;
}

int CommitToolTips(int iRequested)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile)
    {
        return 0;
    }

    int iState = 3;
    PlayerProfile::tToolTipOpt& rTips = pProfile->mToolTipOptions;
    if (iRequested == 1)
    {
        rTips.mOn = false;
        rTips.mOff = true;
        if (ToolTipsDisplay::sInstance)
        {
            ToolTipsDisplay::sInstance->SetAlwaysOff();
        }
        iState = 1;
    }
    else if (iRequested == 2)
    {
        rTips.mOn = false;
        rTips.mOff = false;
        if (ToolTipsDisplay::sInstance)
        {
            ToolTipsDisplay::sInstance->SetAuto();
        }
        iState = 2;
    }
    else
    {
        rTips.mOn = true;
        rTips.mOff = false;
        if (ToolTipsDisplay::sInstance)
        {
            ToolTipsDisplay::sInstance->SetAlwaysOn();
        }
    }
    pProfile->UpdateProfCRC();
    return iState;
}

bool CommitVolumes(const VolumeState& rVolumes)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile)
    {
        return false;
    }
    pProfile->mSoundOptions.mu8MusicVol = (unsigned char)(int)rVolumes.fMusic;
    pProfile->mSoundOptions.mu8SFXVol = (unsigned char)(int)rVolumes.fSFX;
    pProfile->mSoundOptions.mu8SpeechVol = (unsigned char)(int)rVolumes.fSpeech;
    pProfile->mSoundOptions.mu8MasterVol = (unsigned char)(int)rVolumes.fMaster;
    pProfile->mSoundOptions.mu8BattleSpeechVol = (unsigned char)(int)rVolumes.fBattleSpeech;
    pProfile->UpdateProfCRC();
    pProfile->mSoundOptions.ApplySettings();
    return true;
}

bool StoreSoundEngine()
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile)
    {
        return false;
    }
    PlayerProfile::tSoundOpt& opt = pProfile->mSoundOptions;
    opt.mEffectsEnabled = EffectsEnabled();
    opt.mMixerMode = (unsigned char)Snd::Engine::GetMixConfig();
    opt.mPlaybackMode = (unsigned char)Snd::EngineBase::smSpeakerConfig;
    pProfile->UpdateProfCRC();
    opt.ApplySettings();
    return true;
}

bool CommitOutputMode(int iMode)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (iMode > 7)
    {
        iMode = 1;
    }
    if (iMode <= 4)
    {
        if (Snd::Engine::GetMixConfig() == Snd::Engine::mixConfig_DirectSoundSoftware)
        {
            GameSoundEngine::ChangeMixConfig(1, EffectsEnabled());
        }
    }
    else if (Snd::Engine::GetMixConfig() == Snd::Engine::mixConfig_Software)
    {
        if (pProfile)
        {
            pProfile->mSoundOptions.mPlaybackMode = (unsigned char)iMode;
        }
        if (!GameSoundEngine::ChangeMixConfig(2, false))
        {
            iMode = 1;
        }
    }
    Snd::Engine::SetSpeakerConfig((Snd::EngineBase::SpeakerConfig)iMode);
    return StoreSoundEngine();
}

bool CommitMixConfig(int iMix)
{
    if (!Lua_Callbacks::sSoundEnabled)
    {
        return false;
    }
    const bool bEffects = EffectsEnabled();
    if (!GameSoundEngine::ChangeMixConfig(iMix, bEffects))
    {
        GameSoundEngine::ChangeMixConfig(iMix, !bEffects);
    }
    return StoreSoundEngine();
}

bool CommitEffects(bool bEnable)
{
    GameSoundEngine::ChangeMixConfig(Snd::Engine::GetMixConfig(), bEnable);
    return StoreSoundEngine();
}

bool CommitBass(bool bEnable)
{
    Snd::Engine::SetBassManagement(bEnable);
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile)
    {
        return false;
    }
    pProfile->mSoundOptions.mBassManagement = Snd::Engine::GetBassManagement() != 0;
    pProfile->UpdateProfCRC();
    return true;
}

bool CommitOnline(const OnlineState& rState)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (!pProfile)
    {
        return false;
    }
    PlayerProfile::tOnlineOpt& rOnline = pProfile->mOnlineOptions;
    rOnline.mu8AppearOffline = rState.bAppearOffline;
    rOnline.mu8VoiceMask = rState.bVoiceMask;
    rOnline.mu8VoiceToTVVol = (unsigned char)rState.iTVVoiceVol;
    rOnline.mu8VoiceRecordVol = (unsigned char)rState.iVoiceRecordVol;
    rOnline.mu8VoicePlayVol = (unsigned char)rState.iVoicePlayVol;
    rOnline.mu8PlayersSupported = (unsigned char)rState.iPlayersSupported;
    rOnline.mu8TurnsPerSecond = (unsigned char)rState.iTurnsPerSecond;
    rOnline.mOnlineIcon = (unsigned char)rState.iOnlineIcon;
    rOnline.mShowAllRegions = rState.bAllRegions;
    pProfile->ApplySettings();
    pProfile->UpdateProfCRC();
    return true;
}

bool CommitMouseSensitivity(float fSensitivity)
{
    RawControllerInputs* pJoystick = MenuJoystick();
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile && pProfile->mGameOptions.mMouseSensitivity[pJoystick->GetInputMode()] != fSensitivity)
    {
        pProfile->mGameOptions.mMouseSensitivity[pJoystick->GetInputMode()] = fSensitivity;
        pProfile->UpdateProfCRC();
        pProfile->ApplySettings();
    }
    return pProfile != 0;
}

bool CommitJoySensitivity(int iSensitivity, int iAxis)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (!pProfile)
    {
        return false;
    }
    RawControllerInputs* pJoystick = MenuJoystick();
    bool bChanged = false;
    if (iAxis == 0)
    {
        unsigned char& rValue = pProfile->mGameOptions.mJoystickSensitivityX[pJoystick->GetInputMode()];
        if (rValue != (unsigned char)iSensitivity)
        {
            rValue = (unsigned char)iSensitivity;
            bChanged = true;
        }
    }
    else if (iAxis == 1)
    {
        unsigned char& rValue = pProfile->mGameOptions.mJoystickSensitivityY[pJoystick->GetInputMode()];
        if (rValue != iSensitivity)
        {
            rValue = (unsigned char)iSensitivity;
            bChanged = true;
        }
    }
    if (bChanged)
    {
        pProfile->UpdateProfCRC();
        pProfile->ApplySettings();
    }
    return true;
}

bool CommitDeadZone(unsigned char ucDeadZone)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (pProfile && pProfile->mGameOptions.mDeadZone != ucDeadZone)
    {
        pProfile->mGameOptions.mDeadZone = ucDeadZone;
        pProfile->UpdateProfCRC();
        pProfile->ApplySettings();
    }
    return pProfile != 0;
}

void NoteProfileBindingChange()
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (pProfile)
    {
        pProfile->NoteBindingChange();
        pProfile->UpdateProfCRC();
    }
}

bool CommitYAxisFlip(int iState)
{
    GameLoop::SetJoystickYFlip(iState);
    NoteProfileBindingChange();
    return true;
}

bool CommitMouseTurnAssist(int iAssist)
{
    RawControllerInputs* pJoystick = PausingJoystick();
    pJoystick->SetMouseAssist(iAssist == 1, pJoystick->GetInputMode());
    NoteProfileBindingChange();
    return true;
}

bool CommitControlScale(int iAxis, int iScale)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick());
    if (!pProfile || !PblInBounds(pProfile->mGameOptions.mControllerScale, iAxis))
    {
        return false;
    }
    int iMode = PausingJoystick()->GetInputMode();
    pProfile->mGameOptions.mControllerScale[iAxis][iMode] = (unsigned char)iScale;
    pProfile->ApplySettings();
    pProfile->UpdateProfCRC();
    return true;
}

namespace
{

float VideoAt(int i)
{
    float afVal[19];
    ReadVideo(afVal);
    return afVal[i];
}

float GetOverallQuality() { return VideoAt(0); }
float GetLightingQuality() { return VideoAt(1); }
float GetTextureDetail() { return VideoAt(2); }
float GetTextureQuality() { return VideoAt(3); }
float GetBrightness() { return VideoAt(4); }
float GetContrast() { return VideoAt(5); }
float GetViewDistance() { return VideoAt(6); }
float GetLodDistance() { return VideoAt(7); }
float GetWaterQuality() { return VideoAt(8); }
float GetTerrainQuality() { return VideoAt(9); }
float GetParticleQuality() { return VideoAt(10); }
float GetShadowQuality() { return VideoAt(11); }
float GetSpecularQuality() { return VideoAt(12); }
float GetLightBloom() { return VideoAt(13); }
float GetBumpMapping() { return VideoAt(14); }
float GetMotionBlur() { return VideoAt(15); }
float GetDistortion() { return VideoAt(16); }

float GetResolutionX()
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    return pProfile ? (float)pProfile->mPCOptions.mResolutionX : 0.0f;
}

float GetResolutionY()
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    return pProfile ? (float)pProfile->mPCOptions.mResolutionY : 0.0f;
}

float GetMultiSample()
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    return pProfile ? (float)(int)pProfile->mPCOptions.mMultiSample : 0.0f;
}

float GetMultiSampleQuality()
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    return pProfile ? (float)pProfile->mPCOptions.mMultiSampleQuality : 0.0f;
}

bool DisplayNow(DisplayState& rOut)
{
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (!pProfile)
    {
        return false;
    }
    ReadDisplay(DisplayCfg::gDisplay, pProfile->mPCOptions, pcWindowed, rOut);
    return true;
}

float GetDisplayMode()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iMode : 0.0f;
}

float GetVsync()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iVsync : 0.0f;
}

float GetFps()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iFps : 0.0f;
}

float GetFutureFrames()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iFutureFrames : 0.0f;
}

float GetFov()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iFov : 0.0f;
}

float GetHudScale()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iHudScale : 0.0f;
}

float GetHudWidth()
{
    DisplayState kState;
    return DisplayNow(kState) ? (float)kState.iHudWidth : 0.0f;
}

float GetAdapter()
{
    return PlayerProfile::GetCurProfile() ? (float)((int)NextAdapter() + 1) : 0.0f;
}

float GetAnisotropy()
{
    return PlayerProfile::GetCurProfile() ? (float)(int)AnisotropyShown() : 0.0f;
}

float GeneralField(int iField)
{
    GeneralState kState;
    if (!ReadGeneral(kState))
    {
        return 0.0f;
    }
    switch (iField)
    {
    case 0:
        return (float)kState.iDifficulty;
    case 1:
        return kState.bFirstPerson ? 1.0f : 0.0f;
    case 2:
        return kState.bFirstPersonFlyer ? 1.0f : 0.0f;
    case 3:
        return kState.bRumble ? 1.0f : 0.0f;
    case 4:
        return kState.bAutoAim ? 1.0f : 0.0f;
    case 5:
        return (float)kState.iFriendlyFire;
    case 6:
        return kState.bHeroes ? 1.0f : 0.0f;
    case 7:
        return kState.bAimAssist ? 1.0f : 0.0f;
    case 8:
        return kState.bStickyReticule ? 1.0f : 0.0f;
    case 9:
        return kState.bFlyerRolling ? 1.0f : 0.0f;
    case 10:
        return kState.bObjectiveDetails ? 1.0f : 0.0f;
    case 11:
        return kState.bMovieSubtitles ? 1.0f : 0.0f;
    case 12:
        return kState.bSoldierHints ? 1.0f : 0.0f;
    case 13:
        return kState.fReticuleAlpha;
    case 14:
        return kState.bToolTips ? 3.0f : (kState.bToolTipAuto ? 2.0f : 1.0f);
    }
    return 0.0f;
}

float GetDifficulty() { return GeneralField(0); }
float GetFirstPerson() { return GeneralField(1); }
float GetFirstPersonFlyer() { return GeneralField(2); }
float GetRumble() { return GeneralField(3); }
float GetAutoAim() { return GeneralField(4); }
float GetFriendlyFire() { return GeneralField(5); }
float GetHeroes() { return GeneralField(6); }
float GetAimAssist() { return GeneralField(7); }
float GetStickyReticule() { return GeneralField(8); }
float GetFlyerRolling() { return GeneralField(9); }
float GetObjectiveDetails() { return GeneralField(10); }
float GetMovieSubtitles() { return GeneralField(11); }
float GetSoldierHints() { return GeneralField(12); }
float GetReticuleAlpha() { return GeneralField(13); }
float GetToolTips() { return GeneralField(14); }

float GetMasterVolume()
{
    VolumeState kState;
    ReadVolumes(kState);
    return kState.fMaster;
}

float GetMusicVolume()
{
    VolumeState kState;
    ReadVolumes(kState);
    return kState.fMusic;
}

float GetSfxVolume()
{
    VolumeState kState;
    ReadVolumes(kState);
    return kState.fSFX;
}

float GetSpeechVolume()
{
    VolumeState kState;
    ReadVolumes(kState);
    return kState.fSpeech;
}

float GetBattleSpeechVolume()
{
    VolumeState kState;
    ReadVolumes(kState);
    return kState.fBattleSpeech;
}

float GetSpeakerConfig() { return (float)OutputMode(); }
float GetMixConfig() { return (float)MixConfig(); }
float GetEffects() { return EffectsEnabled() ? 1.0f : 0.0f; }
float GetBassManagement() { return BassManagement() ? 1.0f : 0.0f; }

float OnlineField(int iField)
{
    OnlineState kState;
    ReadOnline(kState);
    switch (iField)
    {
    case 0:
        return kState.bAppearOffline ? 1.0f : 0.0f;
    case 1:
        return kState.bVoiceMask ? 1.0f : 0.0f;
    case 2:
        return (float)kState.iTVVoiceVol;
    case 3:
        return (float)kState.iVoiceRecordVol;
    case 4:
        return (float)kState.iVoicePlayVol;
    case 5:
        return (float)kState.iPlayersSupported;
    case 6:
        return (float)kState.iTurnsPerSecond;
    case 7:
        return kState.bAllRegions ? 1.0f : 0.0f;
    case 8:
        return (float)kState.iOnlineIcon;
    }
    return 0.0f;
}

float GetAppearOffline() { return OnlineField(0); }
float GetVoiceMask() { return OnlineField(1); }
float GetVoiceToTVVolume() { return OnlineField(2); }
float GetVoiceRecordVolume() { return OnlineField(3); }
float GetVoicePlayVolume() { return OnlineField(4); }
float GetPlayersSupported() { return OnlineField(5); }
float GetTurnsPerSecond() { return OnlineField(6); }
float GetAllRegions() { return OnlineField(7); }
float GetOnlineIcon() { return OnlineField(8); }

float GetVoiceEnable()
{
    return VoiceEnabled((unsigned int)PauseMenu::GetPausingJoystick()) ? 1.0f : 0.0f;
}

float GetMouseSensitivity() { return MouseSensitivity(); }
float GetJoySensitivityX() { return (float)JoySensitivity(0); }
float GetJoySensitivityY() { return (float)JoySensitivity(1); }
float GetDeadZone() { return (float)DeadZone(); }
float GetInvertY() { return (float)YAxisFlip(); }
float GetMouseTurnAssist() { return (float)MouseTurnAssist(); }

float GetControlScaleX()
{
    return (float)ControlScale(PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick()), 0);
}

float GetControlScaleY()
{
    return (float)ControlScale(PlayerProfile::GetProfile(PauseMenu::GetPausingJoystick()), 1);
}

const Binding sakBindings[] =
{
    { DisplayCfg::KeyName(DisplayCfg::kBorderless), Settings::kLocal, Settings::kChoice, GetDisplayMode, kGroupDisplayMenu },
    { DisplayCfg::KeyName(DisplayCfg::kAdapter), Settings::kLocal, Settings::kChoice, GetAdapter, kGroupDisplayAdapter },
    { DisplayCfg::KeyName(DisplayCfg::kVsync), Settings::kLocal, Settings::kChoice, GetVsync, kGroupDisplayMenu },
    { DisplayCfg::KeyName(DisplayCfg::kFps), Settings::kLocal, Settings::kChoice, GetFps, kGroupDisplayMenu },
    { DisplayCfg::KeyName(DisplayCfg::kNoWaitQuery), Settings::kLocal, Settings::kChoice, GetFutureFrames, kGroupDisplayMenu },
    { DisplayCfg::KeyName(DisplayCfg::kFov), Settings::kLocal, Settings::kSlider, GetFov, kGroupDisplayMenu,
      (float)DisplayCfg::kFovMin, (float)DisplayCfg::kFovMax },
    { DisplayCfg::KeyName(DisplayCfg::kHudScale), Settings::kLocal, Settings::kSlider, GetHudScale, kGroupDisplayMenu,
      (float)DisplayCfg::kHudScaleMin, (float)DisplayCfg::kHudScaleMax },
    { DisplayCfg::KeyName(DisplayCfg::kHudWidth), Settings::kLocal, Settings::kSlider, GetHudWidth, kGroupDisplayMenu,
      0.0f, (float)DisplayCfg::kHudWidthMax },
    { DisplayCfg::KeyName(DisplayCfg::kAnisotropy), Settings::kLocal, Settings::kChoice, GetAnisotropy, kGroupDisplayMenu },
    { "OverallQuality", Settings::kProfile, Settings::kChoice, GetOverallQuality, kGroupPcVideo },
    { "LightingQuality", Settings::kProfile, Settings::kChoice, GetLightingQuality, kGroupPcVideo },
    { "TextureDetail", Settings::kProfile, Settings::kChoice, GetTextureDetail, kGroupPcVideo },
    { "TextureQuality", Settings::kProfile, Settings::kChoice, GetTextureQuality, kGroupPcVideo },
    { "Brightness", Settings::kProfile, Settings::kSlider, GetBrightness, kGroupPcGamma },
    { "Contrast", Settings::kProfile, Settings::kSlider, GetContrast, kGroupPcGamma },
    { "ViewDistance", Settings::kProfile, Settings::kSlider, GetViewDistance, kGroupPcVideo },
    { "LodDistance", Settings::kProfile, Settings::kSlider, GetLodDistance, kGroupPcVideo },
    { "WaterQuality", Settings::kProfile, Settings::kChoice, GetWaterQuality, kGroupPcVideo },
    { "TerrainQuality", Settings::kProfile, Settings::kChoice, GetTerrainQuality, kGroupPcVideo },
    { "ParticleQuality", Settings::kProfile, Settings::kChoice, GetParticleQuality, kGroupPcVideo },
    { "ShadowQuality", Settings::kProfile, Settings::kChoice, GetShadowQuality, kGroupPcVideo },
    { "SpecularQuality", Settings::kProfile, Settings::kChoice, GetSpecularQuality, kGroupPcVideo },
    { "LightBloom", Settings::kProfile, Settings::kChoice, GetLightBloom, kGroupPcVideo },
    { "BumpMapping", Settings::kProfile, Settings::kChoice, GetBumpMapping, kGroupPcVideo },
    { "MotionBlur", Settings::kProfile, Settings::kChoice, GetMotionBlur, kGroupPcVideo },
    { "Distortion", Settings::kProfile, Settings::kChoice, GetDistortion, kGroupPcVideo },
    { "ResolutionX", Settings::kProfile, Settings::kSlider, GetResolutionX, kGroupPcResolution },
    { "ResolutionY", Settings::kProfile, Settings::kSlider, GetResolutionY, kGroupPcResolution },
    { "MultiSample", Settings::kProfile, Settings::kSlider, GetMultiSample, kGroupPcVideo },
    { "MultiSampleQuality", Settings::kProfile, Settings::kSlider, GetMultiSampleQuality, kGroupPcVideo },
    { "Difficulty", Settings::kProfile, Settings::kChoice, GetDifficulty, kGroupGameGeneral },
    { "FirstPerson", Settings::kProfile, Settings::kSwitch, GetFirstPerson, kGroupGameGeneral },
    { "FirstPersonFlyer", Settings::kProfile, Settings::kSwitch, GetFirstPersonFlyer, kGroupGameGeneral },
    { "Rumble", Settings::kProfile, Settings::kSwitch, GetRumble, kGroupGameGeneral },
    { "AutoAim", Settings::kProfile, Settings::kSwitch, GetAutoAim, kGroupGameGeneral },
    { "FriendlyFire", Settings::kProfile, Settings::kChoice, GetFriendlyFire, kGroupGameGeneral },
    { "Heroes", Settings::kProfile, Settings::kSwitch, GetHeroes, kGroupGameGeneral },
    { "AimAssist", Settings::kProfile, Settings::kSwitch, GetAimAssist, kGroupGameGeneral },
    { "StickyReticule", Settings::kProfile, Settings::kSwitch, GetStickyReticule, kGroupGameGeneral },
    { "FlyerRolling", Settings::kProfile, Settings::kSwitch, GetFlyerRolling, kGroupGameGeneral },
    { "ObjectiveDetails", Settings::kProfile, Settings::kSwitch, GetObjectiveDetails, kGroupGameGeneral },
    { "MovieSubtitles", Settings::kProfile, Settings::kSwitch, GetMovieSubtitles, kGroupGameGeneral },
    { "SoldierHints", Settings::kProfile, Settings::kSwitch, GetSoldierHints, kGroupGameGeneral },
    { "ReticuleAlpha", Settings::kProfile, Settings::kSlider, GetReticuleAlpha, kGroupGameGeneral },
    { "ToolTips", Settings::kProfile, Settings::kChoice, GetToolTips, kGroupGameTooltips },
    { "MasterVolume", Settings::kProfile, Settings::kSlider, GetMasterVolume, kGroupSoundVolumes },
    { "MusicVolume", Settings::kProfile, Settings::kSlider, GetMusicVolume, kGroupSoundVolumes },
    { "SfxVolume", Settings::kProfile, Settings::kSlider, GetSfxVolume, kGroupSoundVolumes },
    { "SpeechVolume", Settings::kProfile, Settings::kSlider, GetSpeechVolume, kGroupSoundVolumes },
    { "BattleSpeechVolume", Settings::kProfile, Settings::kSlider, GetBattleSpeechVolume, kGroupSoundVolumes },
    { "SpeakerConfig", Settings::kProfile, Settings::kChoice, GetSpeakerConfig, kGroupSoundOutput },
    { "MixConfig", Settings::kProfile, Settings::kChoice, GetMixConfig, kGroupSoundMix },
    { "Effects", Settings::kProfile, Settings::kSwitch, GetEffects, kGroupSoundEffects },
    { "BassManagement", Settings::kProfile, Settings::kSwitch, GetBassManagement, kGroupSoundBass },
    { "AppearOffline", Settings::kProfile, Settings::kSwitch, GetAppearOffline, kGroupOnline },
    { "VoiceMask", Settings::kProfile, Settings::kSwitch, GetVoiceMask, kGroupOnline },
    { "VoiceToTVVolume", Settings::kProfile, Settings::kSlider, GetVoiceToTVVolume, kGroupOnline },
    { "VoiceRecordVolume", Settings::kProfile, Settings::kSlider, GetVoiceRecordVolume, kGroupOnline },
    { "VoicePlayVolume", Settings::kProfile, Settings::kSlider, GetVoicePlayVolume, kGroupOnline },
    { "PlayersSupported", Settings::kProfile, Settings::kChoice, GetPlayersSupported, kGroupOnline },
    { "TurnsPerSecond", Settings::kProfile, Settings::kChoice, GetTurnsPerSecond, kGroupOnline },
    { "AllRegions", Settings::kProfile, Settings::kSwitch, GetAllRegions, kGroupOnline },
    { "OnlineIcon", Settings::kProfile, Settings::kSwitch, GetOnlineIcon, kGroupOnline },
    { "VoiceEnable", Settings::kProfile, Settings::kSwitch, GetVoiceEnable, kGroupOnlineVoice },
    { "MouseSensitivity", Settings::kProfile, Settings::kSlider, GetMouseSensitivity, kGroupInputMouse },
    { "JoySensitivityX", Settings::kProfile, Settings::kSlider, GetJoySensitivityX, kGroupInputJoy },
    { "JoySensitivityY", Settings::kProfile, Settings::kSlider, GetJoySensitivityY, kGroupInputJoy },
    { "DeadZone", Settings::kProfile, Settings::kSlider, GetDeadZone, kGroupInputDeadzone },
    { "InvertY", Settings::kProfile, Settings::kSwitch, GetInvertY, kGroupInputFlip },
    { "MouseTurnAssist", Settings::kProfile, Settings::kSwitch, GetMouseTurnAssist, kGroupInputAssist },
    { "ControlScaleX", Settings::kProfile, Settings::kSlider, GetControlScaleX, kGroupInputScale },
    { "ControlScaleY", Settings::kProfile, Settings::kSlider, GetControlScaleY, kGroupInputScale },
};

const int kBindingCount = (int)(sizeof(sakBindings) / sizeof(sakBindings[0]));

int Row(Settings::Store eStore, const char* pcKey)
{
    return FindBinding(eStore, pcKey);
}

int LocalRow(unsigned int uiKey)
{
    return FindBinding(Settings::kLocal, DisplayCfg::KeyName(uiKey));
}

float StagedOr(const float* pfStaged, const bool* pbStaged, int iRow)
{
    return pbStaged[iRow] ? pfStaged[iRow] : sakBindings[iRow].pfnGet();
}

float ProfileOr(const float* pfStaged, const bool* pbStaged, const char* pcKey)
{
    return StagedOr(pfStaged, pbStaged, Row(Settings::kProfile, pcKey));
}

void SetMenuArg(MenuArg& rArg, float fValue)
{
    rArg.bPresent = true;
    rArg.bNumber = true;
    rArg.dValue = (double)fValue;
}

void StagedMenuArg(const float* pfStaged, const bool* pbStaged, int iRow, MenuArg& rArg)
{
    if (pbStaged[iRow])
    {
        SetMenuArg(rArg, pfStaged[iRow]);
    }
}

bool CommitPcResolutionGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitResolution((int)ProfileOr(pfStaged, pbStaged, "ResolutionX"),
                            (int)ProfileOr(pfStaged, pbStaged, "ResolutionY"));
}

bool CommitPcVideoGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    const int iMode = LocalRow(DisplayCfg::kBorderless);
    const int iVsync = LocalRow(DisplayCfg::kVsync);
    float afArg[21];
    afArg[0] = ProfileOr(pfStaged, pbStaged, "OverallQuality");
    afArg[1] = ProfileOr(pfStaged, pbStaged, "LightingQuality");
    afArg[2] = ProfileOr(pfStaged, pbStaged, "TextureDetail");
    afArg[3] = ProfileOr(pfStaged, pbStaged, "TextureQuality");
    afArg[4] = ProfileOr(pfStaged, pbStaged, "MultiSample");
    afArg[5] = ProfileOr(pfStaged, pbStaged, "MultiSampleQuality");
    afArg[6] = ProfileOr(pfStaged, pbStaged, "WaterQuality");
    afArg[7] = ProfileOr(pfStaged, pbStaged, "TerrainQuality");
    afArg[8] = ProfileOr(pfStaged, pbStaged, "ParticleQuality");
    afArg[9] = ProfileOr(pfStaged, pbStaged, "ShadowQuality");
    afArg[10] = ProfileOr(pfStaged, pbStaged, "SpecularQuality");
    afArg[11] = ProfileOr(pfStaged, pbStaged, "LightBloom");
    afArg[12] = ProfileOr(pfStaged, pbStaged, "BumpMapping");
    afArg[13] = ProfileOr(pfStaged, pbStaged, "MotionBlur");
    afArg[14] = ProfileOr(pfStaged, pbStaged, "Distortion");
    afArg[15] = pbStaged[iMode] ? (pfStaged[iMode] == 2.0f ? 2.0f : 1.0f) : VideoAt(17);
    afArg[16] = ProfileOr(pfStaged, pbStaged, "Brightness");
    afArg[17] = ProfileOr(pfStaged, pbStaged, "Contrast");
    afArg[18] = ProfileOr(pfStaged, pbStaged, "ViewDistance");
    afArg[19] = ProfileOr(pfStaged, pbStaged, "LodDistance");
    afArg[20] = pbStaged[iVsync] ? (pfStaged[iVsync] != 1.0f ? 2.0f : 1.0f) : VideoAt(18);
    return CommitPcVideo(afArg);
}

bool CommitDisplayMenuGroup(const float* pfStaged, const bool* pbStaged, bool bDefaults)
{
    MenuArg akArgs[kMenuKeyCount];
    memset(akArgs, 0, sizeof(akArgs));
    StagedMenuArg(pfStaged, pbStaged, LocalRow(DisplayCfg::kBorderless), akArgs[kMenuMode]);
    if (akArgs[kMenuMode].bPresent)
    {
        SetMenuArg(akArgs[kMenuRefresh], (float)CliRefresh());
        SetMenuArg(akArgs[kMenuVsync], StagedOr(pfStaged, pbStaged, LocalRow(DisplayCfg::kVsync)));
        SetMenuArg(akArgs[kMenuFutureFrames], StagedOr(pfStaged, pbStaged, LocalRow(DisplayCfg::kNoWaitQuery)));
    }
    SetMenuArg(akArgs[kMenuFps], StagedOr(pfStaged, pbStaged, LocalRow(DisplayCfg::kFps)));
    StagedMenuArg(pfStaged, pbStaged, LocalRow(DisplayCfg::kFov), akArgs[kMenuFov]);
    StagedMenuArg(pfStaged, pbStaged, LocalRow(DisplayCfg::kHudScale), akArgs[kMenuHudScale]);
    StagedMenuArg(pfStaged, pbStaged, LocalRow(DisplayCfg::kHudWidth), akArgs[kMenuHudWidth]);
    StagedMenuArg(pfStaged, pbStaged, LocalRow(DisplayCfg::kAnisotropy), akArgs[kMenuAnisotropy]);
    return CommitDisplayMenu(akArgs, bDefaults);
}

bool CommitDisplayAdapterGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitAdapter((double)StagedOr(pfStaged, pbStaged, LocalRow(DisplayCfg::kAdapter)) - 1.0);
}

bool CommitPcGammaGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitGamma(ProfileOr(pfStaged, pbStaged, "Brightness"), ProfileOr(pfStaged, pbStaged, "Contrast"));
}

bool ProfileFlag(const float* pfStaged, const bool* pbStaged, const char* pcKey)
{
    return ProfileOr(pfStaged, pbStaged, pcKey) != 0.0f;
}

bool CommitGameGeneralGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    GeneralArgs kArgs;
    kArgs.bFirstPerson = ProfileFlag(pfStaged, pbStaged, "FirstPerson");
    kArgs.bFirstPersonFlyer = ProfileFlag(pfStaged, pbStaged, "FirstPersonFlyer");
    kArgs.bRumble = ProfileFlag(pfStaged, pbStaged, "Rumble");
    kArgs.bAutoAim = ProfileFlag(pfStaged, pbStaged, "AutoAim");
    kArgs.iFriendlyFire = (int)ProfileOr(pfStaged, pbStaged, "FriendlyFire");
    kArgs.bHeroes = ProfileFlag(pfStaged, pbStaged, "Heroes");
    kArgs.bAimAssist = ProfileFlag(pfStaged, pbStaged, "AimAssist");
    kArgs.bStickyReticule = ProfileFlag(pfStaged, pbStaged, "StickyReticule");
    kArgs.bFlyerRolling = ProfileFlag(pfStaged, pbStaged, "FlyerRolling");
    kArgs.bObjectiveDetails = ProfileFlag(pfStaged, pbStaged, "ObjectiveDetails");
    kArgs.bMovieSubtitles = ProfileFlag(pfStaged, pbStaged, "MovieSubtitles");
    kArgs.bSoldierHints = ProfileFlag(pfStaged, pbStaged, "SoldierHints");
    kArgs.fReticuleAlpha = ProfileOr(pfStaged, pbStaged, "ReticuleAlpha");
    kArgs.iDifficulty = (int)ProfileOr(pfStaged, pbStaged, "Difficulty");
    return CommitGeneral(kArgs);
}

bool CommitGameTooltipsGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitToolTips((int)ProfileOr(pfStaged, pbStaged, "ToolTips")) != 0;
}

bool CommitSoundVolumesGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    VolumeState kVolumes;
    kVolumes.fMaster = ProfileOr(pfStaged, pbStaged, "MasterVolume");
    kVolumes.fMusic = ProfileOr(pfStaged, pbStaged, "MusicVolume");
    kVolumes.fSFX = ProfileOr(pfStaged, pbStaged, "SfxVolume");
    kVolumes.fSpeech = ProfileOr(pfStaged, pbStaged, "SpeechVolume");
    kVolumes.fBattleSpeech = ProfileOr(pfStaged, pbStaged, "BattleSpeechVolume");
    return CommitVolumes(kVolumes);
}

bool CommitSoundOutputGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitOutputMode((int)ProfileOr(pfStaged, pbStaged, "SpeakerConfig"));
}

bool CommitSoundMixGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitMixConfig((int)ProfileOr(pfStaged, pbStaged, "MixConfig"));
}

bool CommitSoundEffectsGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitEffects(ProfileFlag(pfStaged, pbStaged, "Effects"));
}

bool CommitSoundBassGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitBass(ProfileFlag(pfStaged, pbStaged, "BassManagement"));
}

bool ProfileStaged(const bool* pbStaged, const char* pcKey)
{
    return pbStaged[Row(Settings::kProfile, pcKey)];
}

bool CommitOnlineGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    OnlineState kState;
    kState.bAppearOffline = ProfileFlag(pfStaged, pbStaged, "AppearOffline");
    kState.bVoiceMask = ProfileFlag(pfStaged, pbStaged, "VoiceMask");
    kState.iTVVoiceVol = (int)ProfileOr(pfStaged, pbStaged, "VoiceToTVVolume");
    kState.iVoiceRecordVol = (int)ProfileOr(pfStaged, pbStaged, "VoiceRecordVolume");
    kState.iVoicePlayVol = (int)ProfileOr(pfStaged, pbStaged, "VoicePlayVolume");
    kState.iPlayersSupported = (int)ProfileOr(pfStaged, pbStaged, "PlayersSupported");
    kState.iTurnsPerSecond = (int)ProfileOr(pfStaged, pbStaged, "TurnsPerSecond");
    kState.iOnlineIcon = (int)ProfileOr(pfStaged, pbStaged, "OnlineIcon");
    kState.bAllRegions = ProfileFlag(pfStaged, pbStaged, "AllRegions");
    return CommitOnline(kState);
}

bool CommitOnlineVoiceGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitVoiceEnable(ProfileFlag(pfStaged, pbStaged, "VoiceEnable"), PauseMenu::GetPausingJoystick());
}

bool CommitInputMouseGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitMouseSensitivity(ProfileOr(pfStaged, pbStaged, "MouseSensitivity"));
}

bool CommitInputJoyGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    bool bOk = true;
    if (ProfileStaged(pbStaged, "JoySensitivityX"))
    {
        bOk = CommitJoySensitivity((int)ProfileOr(pfStaged, pbStaged, "JoySensitivityX"), 0) && bOk;
    }
    if (ProfileStaged(pbStaged, "JoySensitivityY"))
    {
        bOk = CommitJoySensitivity((int)ProfileOr(pfStaged, pbStaged, "JoySensitivityY"), 1) && bOk;
    }
    return bOk;
}

bool CommitInputDeadzoneGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitDeadZone((unsigned char)(int)ProfileOr(pfStaged, pbStaged, "DeadZone"));
}

bool CommitInputFlipGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitYAxisFlip((int)ProfileOr(pfStaged, pbStaged, "InvertY"));
}

bool CommitInputAssistGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    return CommitMouseTurnAssist((int)ProfileOr(pfStaged, pbStaged, "MouseTurnAssist"));
}

bool CommitInputScaleGroup(const float* pfStaged, const bool* pbStaged, bool)
{
    bool bOk = true;
    if (ProfileStaged(pbStaged, "ControlScaleX"))
    {
        bOk = CommitControlScale(0, (int)ProfileOr(pfStaged, pbStaged, "ControlScaleX")) && bOk;
    }
    if (ProfileStaged(pbStaged, "ControlScaleY"))
    {
        bOk = CommitControlScale(1, (int)ProfileOr(pfStaged, pbStaged, "ControlScaleY")) && bOk;
    }
    return bOk;
}

const GroupDef sakGroups[kGroupCount] =
{
    { kGroupNone, 0 },
    { kGroupPcResolution, CommitPcResolutionGroup },
    { kGroupPcVideo, CommitPcVideoGroup },
    { kGroupDisplayMenu, CommitDisplayMenuGroup },
    { kGroupDisplayAdapter, CommitDisplayAdapterGroup },
    { kGroupPcGamma, CommitPcGammaGroup, kGroupPcVideo },
    { kGroupGameGeneral, CommitGameGeneralGroup },
    { kGroupGameTooltips, CommitGameTooltipsGroup },
    { kGroupSoundVolumes, CommitSoundVolumesGroup },
    { kGroupSoundOutput, CommitSoundOutputGroup },
    { kGroupSoundMix, CommitSoundMixGroup },
    { kGroupSoundEffects, CommitSoundEffectsGroup },
    { kGroupSoundBass, CommitSoundBassGroup },
    { kGroupOnline, CommitOnlineGroup },
    { kGroupOnlineVoice, CommitOnlineVoiceGroup },
    { kGroupInputMouse, CommitInputMouseGroup },
    { kGroupInputJoy, CommitInputJoyGroup },
    { kGroupInputDeadzone, CommitInputDeadzoneGroup },
    { kGroupInputFlip, CommitInputFlipGroup },
    { kGroupInputAssist, CommitInputAssistGroup },
    { kGroupInputScale, CommitInputScaleGroup },
};

void AddLabel(OptionSink pfnAdd, void* pContext, int iIndex, const char* pcLabel, int iData)
{
    unsigned short usLabel[256];
    PblUnicode::usnprintf(usLabel, 255, pcLabel);
    usLabel[255] = 0;
    pfnAdd(pContext, iIndex, usLabel, iData);
}

int ProvideModes(OptionSink pfnAdd, void* pContext)
{
    AddLabel(pfnAdd, pContext, 1, "Fullscreen", (int)DisplayLogic::kModeFullscreen + 1);
    AddLabel(pfnAdd, pContext, 2, "Windowed", (int)DisplayLogic::kModeWindowed + 1);
    AddLabel(pfnAdd, pContext, 3, "Borderless", (int)DisplayLogic::kModeBorderless + 1);
    return 3;
}

int ProvideAdapters(OptionSink pfnAdd, void* pContext)
{
    unsigned short usLabel[256];
    const unsigned int uiAdapters = RedRenderer::pcGetAdapterCount();
    if (uiAdapters == 0)
    {
        PblUnicode::usnprintf(usLabel, 255, "Monitor 1");
        usLabel[255] = 0;
        pfnAdd(pContext, 1, usLabel, 0);
        return 1;
    }
    for (unsigned int i = 0; i < uiAdapters; ++i)
    {
        char acName[128];
        if (!RedRenderer::pcGetAdapterLabel(i, acName, sizeof(acName)))
        {
            _snprintf(acName, sizeof(acName), "Monitor %d", (int)i + 1);
        }
        acName[sizeof(acName) - 1] = '\0';
        unsigned int uiLen = 0;
        while (uiLen < 255 && acName[uiLen] != '\0')
        {
            usLabel[uiLen] = (unsigned char)acName[uiLen];
            ++uiLen;
        }
        usLabel[uiLen] = 0;
        pfnAdd(pContext, (int)i + 1, usLabel, (int)i);
    }
    return (int)uiAdapters;
}

int ProvideFpsCaps(OptionSink pfnAdd, void* pContext)
{
    const DisplayCfg::DisplaySettings& rDisplay = DisplayCfg::gDisplay;
    const bool bAuto = (rDisplay.uiSet & DisplayCfg::kFps) == 0;
    unsigned int auiCaps[16];
    unsigned int uiCaps = DisplayLogic::FrameCapList(bAuto ? 0 : rDisplay.uiFps, auiCaps, 16);
    if (uiCaps > 16)
    {
        uiCaps = 16;
    }

    int iAutoFps = 0;
    const char* pcAutoFormat = FpsAutoFormat(iAutoFps);
    unsigned short usLabel[256];
    PblUnicode::usnprintf(usLabel, 255, pcAutoFormat, iAutoFps);
    usLabel[255] = 0;
    pfnAdd(pContext, 1, usLabel, kFpsAuto);
    for (unsigned int i = 0; i < uiCaps; ++i)
    {
        if (auiCaps[i] == 0)
        {
            PblUnicode::usnprintf(usLabel, 255, "Off");
        }
        else
        {
            PblUnicode::usnprintf(usLabel, 255, "%d", (int)auiCaps[i]);
        }
        usLabel[255] = 0;
        pfnAdd(pContext, (int)i + 2, usLabel, (int)auiCaps[i]);
    }
    return (int)uiCaps + 1;
}

int ProvideAnisotropies(OptionSink pfnAdd, void* pContext)
{
    unsigned int uiAnisotropyMax = 0;
    RedRenderer::pcAnisotropyLevel(DisplayCfg::gDisplay.uiAnisotropy, uiAnisotropyMax);
    unsigned short usLabel[256];
    PblUnicode::usnprintf(usLabel, 255, "Off");
    usLabel[255] = 0;
    pfnAdd(pContext, 1, usLabel, 0);
    int iRow = 2;
    for (unsigned int uiLevel = 2; uiLevel <= DisplayCfg::kAnisotropyMax && uiLevel <= uiAnisotropyMax; uiLevel *= 2)
    {
        PblUnicode::usnprintf(usLabel, 255, "%dx", (int)uiLevel);
        usLabel[255] = 0;
        pfnAdd(pContext, iRow++, usLabel, (int)uiLevel);
    }
    return iRow - 1;
}

const struct
{
    const char* pcName;
    int (*pfnProvide)(OptionSink pfnAdd, void* pContext);
} sakProviders[] =
{
    { "display.modes", ProvideModes },
    { "display.adapters", ProvideAdapters },
    { "display.fpscaps", ProvideFpsCaps },
    { "display.anisotropies", ProvideAnisotropies },
};

int FindProvider(const char* pcName)
{
    if (!pcName)
    {
        return -1;
    }
    for (int i = 0; i < (int)(sizeof(sakProviders) / sizeof(sakProviders[0])); ++i)
    {
        if (strcmp(sakProviders[i].pcName, pcName) == 0)
        {
            return i;
        }
    }
    return -1;
}

}

int FindBinding(Settings::Store eStore, const char* pcKey)
{
    if (!pcKey)
    {
        return -1;
    }
    for (int i = 0; i < kBindingCount; ++i)
    {
        if (sakBindings[i].eStore == eStore && strcmp(sakBindings[i].pcKey, pcKey) == 0)
        {
            return i;
        }
    }
    return -1;
}

int BindingCount()
{
    return kBindingCount;
}

const Binding& BindingAt(int i)
{
    return sakBindings[i];
}

const GroupDef& GroupAt(int i)
{
    return sakGroups[i];
}

bool ProviderExists(const char* pcName)
{
    return FindProvider(pcName) >= 0;
}

int ProviderOptions(const char* pcName, OptionSink pfnAdd, void* pContext)
{
    const int i = FindProvider(pcName);
    if (i < 0 || !pfnAdd)
    {
        return 0;
    }
    return sakProviders[i].pfnProvide(pfnAdd, pContext);
}

namespace
{

struct ModRow
{
    char acOwner[Settings::kOwnerChars];
    char acKey[kModKeyChars + 1];
    Settings::Store eStore;
    Settings::Type eType;
    float fValue;
    float fSaved;
    int iEntry;
    bool bPending;
};

ModRow sakRows[kMaxRows];
int siRows = 0;
wchar_t sacLoadedProfile[_MAX_PATH];
const int kValueChars = 64;

bool ParseNumber(const wchar_t* pcText, float& rfOut)
{
    if (!pcText[0])
    {
        return false;
    }
    for (const wchar_t* pc = pcText; *pc; ++pc)
    {
        const wchar_t c = *pc;
        if (!((c >= L'0' && c <= L'9') || c == L'-' || c == L'+' || c == L'.' || c == L'e' || c == L'E'))
        {
            return false;
        }
    }
    wchar_t* pcEnd = 0;
    const double dValue = wcstod(pcText, &pcEnd);
    if (!pcEnd || *pcEnd || dValue != dValue || dValue > 3.0e38 || dValue < -3.0e38)
    {
        return false;
    }
    rfOut = (float)dValue;
    return true;
}

void Section(const ModRow& rRow, wchar_t* pcSection, wchar_t* pcKey)
{
    _snwprintf(pcSection, 80, L"Settings.%hs", rRow.acOwner);
    pcSection[79] = L'\0';
    _snwprintf(pcKey, kModKeyChars + 1, L"%hs", rRow.acKey);
    pcKey[kModKeyChars] = L'\0';
}

void LoadRows(Settings::Store eStore, const wchar_t* pcPath, const char* pcFile)
{
    for (int i = 0; i < siRows; ++i)
    {
        ModRow& rRow = sakRows[i];
        if (rRow.eStore != eStore)
        {
            continue;
        }
        const Settings::Entry& rEntry = Settings::At(rRow.iEntry);
        rRow.fValue = rEntry.fDefault;
        rRow.fSaved = rEntry.fDefault;
        rRow.bPending = false;
        if (!pcPath)
        {
            continue;
        }
        wchar_t acSection[80];
        wchar_t acKey[kModKeyChars + 1];
        wchar_t acValue[kValueChars];
        Section(rRow, acSection, acKey);
        const DWORD uLength = GetPrivateProfileStringW(acSection, acKey, L"\x7f", acValue, kValueChars, pcPath);
        if (wcscmp(acValue, L"\x7f") == 0)
        {
            continue;
        }
        float fValue = 0.0f;
        const char* pcWhy = 0;
        if (uLength >= (DWORD)kValueChars - 1)
        {
            pcWhy = "the value is too long";
        }
        else if (!ParseNumber(acValue, fValue))
        {
            pcWhy = "the value is not a number";
        }
        else
        {
            pcWhy = Settings::CheckValue(rEntry, fValue);
        }
        if (pcWhy)
        {
            LOG(LogLoad, Warning, "Settings %s.%s value %.32ls in %s reset to default: %s", rRow.acOwner, rRow.acKey,
                acValue, pcFile, pcWhy);
            continue;
        }
        rRow.fValue = fValue;
        rRow.fSaved = fValue;
    }
}

bool LocalPath(wchar_t* pcPath)
{
    const DWORD uLength = GetFullPathNameW(L"mods\\mods.ini", MAX_PATH, pcPath, 0);
    return uLength != 0 && uLength < MAX_PATH - 8;
}

bool SidecarPath(const unsigned short* pusName, wchar_t* pcPath, const wchar_t* pcExt)
{
    return pusName && SaveDevice::ModSettingsPath(pusName, pcPath, pcExt);
}

const unsigned short* CurrentProfileName()
{
    static unsigned short sausName[17];
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    if (!pProfile)
    {
        return 0;
    }
    memcpy(sausName, pProfile->GetTrueProfileName(), 16 * sizeof(unsigned short));
    sausName[16] = 0;
    return sausName;
}

bool WriteRows(Settings::Store eStore, const int* piRows, int iCount, const wchar_t* pcPath, const wchar_t* pcTemp)
{
    bool bAny = false;
    for (int i = 0; i < iCount; ++i)
    {
        bAny = bAny || sakRows[piRows[i]].eStore == eStore;
    }
    if (!bAny)
    {
        return true;
    }
    SetFileAttributesW(pcTemp, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(pcTemp);
    CopyFileW(pcPath, pcTemp, FALSE);
    SetFileAttributesW(pcTemp, FILE_ATTRIBUTE_NORMAL);
    bool bOk = true;
    for (int i = 0; i < iCount; ++i)
    {
        const ModRow& rRow = sakRows[piRows[i]];
        if (rRow.eStore != eStore)
        {
            continue;
        }
        wchar_t acSection[80];
        wchar_t acKey[kModKeyChars + 1];
        wchar_t acValue[kValueChars];
        Section(rRow, acSection, acKey);
        _snwprintf(acValue, kValueChars - 1, L"%.9g", (double)rRow.fValue);
        acValue[kValueChars - 1] = L'\0';
        bOk = WritePrivateProfileStringW(acSection, acKey, acValue, pcTemp) != 0 && bOk;
    }
    WritePrivateProfileStringW(0, 0, 0, pcTemp);
    if (bOk)
    {
        bOk = MoveFileExW(pcTemp, pcPath, MOVEFILE_REPLACE_EXISTING) != 0;
    }
    for (int i = 0; bOk && i < iCount; ++i)
    {
        ModRow& rRow = sakRows[piRows[i]];
        if (rRow.eStore == eStore)
        {
            rRow.fSaved = rRow.fValue;
            rRow.bPending = false;
        }
    }
    if (!bOk)
    {
        DeleteFileW(pcTemp);
        LOG(LogLoad, Warning, "Settings mod values could not be written to %ls", pcPath);
    }
    return bOk;
}

bool SameValues(const Settings::Entry& rFirst, const Settings::Entry& rEntry, const Settings::Option* pkOptions,
                int iOptionCount)
{
    if (rFirst.fMin != rEntry.fMin || rFirst.fMax != rEntry.fMax || strcmp(rFirst.acProvider, rEntry.acProvider) != 0 ||
        rFirst.iOptionCount != iOptionCount)
    {
        return false;
    }
    for (int i = 0; i < iOptionCount; ++i)
    {
        if (Settings::OptionAt(rFirst.iFirstOption + i).fValue != pkOptions[i].fValue)
        {
            return false;
        }
    }
    return true;
}

}

int AddModRow(const Settings::Entry& rEntry, int iEntry, const Settings::Option* pkOptions, int iOptionCount)
{
    const size_t uKey = strlen(rEntry.acKey);
    if (uKey > (size_t)kModKeyChars)
    {
        LOG(LogLua, Warning, "Settings %s.%.63s rejected: key is longer than %d characters", rEntry.acOwner,
            rEntry.acKey, kModKeyChars);
        return -1;
    }
    int iOwned = 0;
    for (int i = 0; i < siRows; ++i)
    {
        const ModRow& rRow = sakRows[i];
        if (strcmp(rRow.acOwner, rEntry.acOwner) != 0)
        {
            continue;
        }
        ++iOwned;
        if (rRow.eStore == rEntry.eStore && strcmp(rRow.acKey, rEntry.acKey) == 0)
        {
            if (rRow.eType != rEntry.eType)
            {
                LOG(LogLua, Warning, "Settings %s.%s rejected: key %s is already used by another type", rEntry.acOwner,
                    rEntry.acKey, rEntry.acKey);
                return -1;
            }
            if (!SameValues(Settings::At(rRow.iEntry), rEntry, pkOptions, iOptionCount))
            {
                LOG(LogLua, Warning, "Settings %s.%s rejected: key %s is already used with another range or options",
                    rEntry.acOwner, rEntry.acKey, rEntry.acKey);
                return -1;
            }
            return i;
        }
    }
    if (iOwned >= kMaxRowsPerMod || siRows >= kMaxRows)
    {
        LOG(LogLua, Warning, "Settings %s.%s rejected: more than %d values for this mod or %d in total", rEntry.acOwner,
            rEntry.acKey, kMaxRowsPerMod, kMaxRows);
        return -1;
    }
    ModRow& rRow = sakRows[siRows];
    _snprintf(rRow.acOwner, sizeof(rRow.acOwner) - 1, "%s", rEntry.acOwner);
    rRow.acOwner[sizeof(rRow.acOwner) - 1] = '\0';
    memcpy(rRow.acKey, rEntry.acKey, uKey + 1);
    rRow.eStore = rEntry.eStore;
    rRow.eType = rEntry.eType;
    rRow.fValue = rEntry.fDefault;
    rRow.fSaved = rEntry.fDefault;
    rRow.iEntry = iEntry;
    rRow.bPending = false;
    return siRows++;
}

int ModRowCount()
{
    return siRows;
}

void TruncateModRows(int iCount)
{
    if (iCount >= 0 && iCount < siRows)
    {
        siRows = iCount;
    }
}

bool ModRowUnsaved(int iRow)
{
    return iRow >= 0 && iRow < siRows && sakRows[iRow].fValue != sakRows[iRow].fSaved;
}

float ModRowValue(int iRow)
{
    return iRow >= 0 && iRow < siRows ? sakRows[iRow].fValue : 0.0f;
}

void SetModRow(int iRow, float fValue)
{
    if (iRow >= 0 && iRow < siRows)
    {
        sakRows[iRow].fValue = fValue;
    }
}

void LoadLocalRows()
{
    wchar_t acPath[MAX_PATH];
    const bool bPath = LocalPath(acPath) && GetFileAttributesW(acPath) != INVALID_FILE_ATTRIBUTES;
    LoadRows(Settings::kLocal, bPath ? acPath : 0, "mods.ini");
}

void LoadProfileRows()
{
    wchar_t acPath[_MAX_PATH];
    if (!SidecarPath(CurrentProfileName(), acPath, L"modsettings"))
    {
        acPath[0] = L'\0';
    }
    if (siRows == 0 || wcscmp(acPath, sacLoadedProfile) == 0)
    {
        return;
    }
    wcscpy_s(sacLoadedProfile, acPath);
    const bool bPath = acPath[0] && GetFileAttributesW(acPath) != INVALID_FILE_ATTRIBUTES;
    LoadRows(Settings::kProfile, bPath ? acPath : 0, "the profile sidecar");
}

bool SaveModRows(const int* piRows, int iCount)
{
    bool bOk = true;
    wchar_t acPath[_MAX_PATH];
    wchar_t acTemp[_MAX_PATH];
    if (LocalPath(acPath))
    {
        _snwprintf(acTemp, _MAX_PATH - 1, L"%ls.tmp", acPath);
        acTemp[_MAX_PATH - 1] = L'\0';
        bOk = WriteRows(Settings::kLocal, piRows, iCount, acPath, acTemp) && bOk;
    }
    const unsigned short* pusName = CurrentProfileName();
    const bool bProfileSaved = !SaveGameManager::InMemoryMode() && SidecarPath(pusName, acPath, L"profile") &&
                               GetFileAttributesW(acPath) != INVALID_FILE_ATTRIBUTES;
    if (!bProfileSaved)
    {
        for (int i = 0; i < iCount; ++i)
        {
            ModRow& rRow = sakRows[piRows[i]];
            rRow.bPending = rRow.bPending || rRow.eStore == Settings::kProfile;
        }
    }
    else if (SidecarPath(pusName, acPath, L"modsettings") && SidecarPath(pusName, acTemp, L"modsettingstmp"))
    {
        bOk = WriteRows(Settings::kProfile, piRows, iCount, acPath, acTemp) && bOk;
    }
    return bOk;
}

void SavePendingProfileRows()
{
    int aiRows[kMaxRows];
    int iCount = 0;
    for (int i = 0; i < siRows; ++i)
    {
        if (sakRows[i].bPending)
        {
            aiRows[iCount++] = i;
        }
    }
    if (iCount)
    {
        SaveModRows(aiRows, iCount);
    }
}

void DeleteSidecar(const unsigned short* pusName)
{
    wchar_t acPath[_MAX_PATH];
    if (SidecarPath(pusName, acPath, L"modsettings") && wcscmp(acPath, sacLoadedProfile) == 0)
    {
        sacLoadedProfile[0] = L'\0';
    }
    if (SidecarPath(pusName, acPath, L"modsettings") && DeleteFileW(acPath))
    {
        LOG(LogLoad, Inform, "Settings sidecar %ls deleted with its profile", acPath);
    }
}

}
