#include "PebbleFL/pc/pcD3dxMath.h"
#include "LuaCallbacks_IFace.h"
#include "StatsManager.h"
#include "LuaHelper.h"
#include "LuaWideString.h"
#include "LuaHandleArg.h"

#include <string.h>

#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblIndex.h"
#include "PebbleFL/Common/PblUnicode.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Interface/RedHotSpot.h"
#include "RedEngineFL/Interface/RedInterfaceElement.h"
#include "RedEngineFL/Interface/RedInterfaceScreen.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Interface/RedMaskedBitmapElement.h"
#include "RedEngineFL/movie/RedMovie.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"
#include "RedEngineFL/Util/RedLog.h"
#include "FLInputManager.h"
#include "FLJoystick.h"
#include "FlashyTextElement.h"
#include "FLGuiManager.h"
#include "GameMemory.h"
#include "GameMovie.h"
#include "LoadDisplay.h"
#include "LoadUtil.h"
#include "NetSetup.h"
#include "NetMatch.h"
#include "NetGame.h"
#include "PebbleFL/Common/PblFile.h"
#include "GameState.h"
#include "Mods.h"
#include "GameLoop.h"
#include "IFaceSoldierAnimator.h"
#include "PlayerProfile.h"
#include "Battlefront2/Platform/Pc/pcFLJoystick.h"
#include "RedEngineFL/input/RedKeyboard.h"
#include "RedEngineFL/Application/pc/pcFLRender.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/RedMaterial.h"
#include "RedEngineFL/Graphics/RedModel.h"
#include "RedEngineFL/Interface/Red3DModelElement.h"
#include "RedEngineFL/Interface/Red3DModelAnimator.h"
#include "RedEngineFL/Interface/RedBitmapElement.h"
#include "RedEngineFL/Interface/RedBorderElement.h"
#include "RedEngineFL/Interface/RedGroupElement.h"
#include "RedEngineFL/Interface/RedIFScreen.h"
#include "RedEngineFL/Interface/RedTextElement.h"
#include "RedEngineFL/Util/RedCommandConsole.h"
#include "RedEngineFL/Util/RedConsole.h"
#include "RedEngineFL/Graphics/RedLight.h"
#include "RedEngineFL/Graphics/RedDirectionalLight.h"
#include "SoundFL/source/sndqueue.h"
#include "Entity.h"
#include "EntityGeometry.h"
#include "GameModel.h"
#include "GameObject.h"
#include "GameSound.h"
#include "GameSoundEngine.h"
#include "PauseMenu.h"
#include "Weapon.h"

#include <ctype.h>
#include <io.h>
#include <math.h>
#include <stdio.h>
#include <time.h>
// GLOBAL: SWBF2 0x007b28d0
// __xmm@3f800000437f0000437f0000437f0000

#ifndef DIRECTINPUT_VERSION
#define DIRECTINPUT_VERSION 0x0800
#endif
#include <dinput.h>

#include "Steam/gfGalaxy.h"

extern int g_InGameMoviePlayerState;
extern Snd::Queue<unsigned int, 12> g_InGameMovieQueue;

// FUNCTION: SWBF2 0x005807b0
void Red3DModelElement::QueueAnimation(unsigned int uAnimHash)
{
    EnsureAnimatorExists();
    Red3DModelAnimator* pAnimator = mAnimator;
    if (pAnimator->mAnimHash)
    {
        pAnimator->mQueuedAnim = uAnimHash;
    }
    else
    {
        pAnimator->Close();
        pAnimator->mAnimHash = uAnimHash;
        pAnimator->mQueuedAnim = 0;
        pAnimator->mAnimTransitionTimeTotal = 0.0f;
        pAnimator->mAnimTransitionTime = 0.0f;
        pAnimator->Open();
    }
}

// FUNCTION: SWBF2 0x00580800
void IFaceSoldierAnimator::QueueUpperLowerAnimations(unsigned int uUpperAnimHash, unsigned int uLowerAnimHash)
{
    if (mAnimHash)
    {
        mQueuedAnim = uUpperAnimHash;
        mQueuedLowerAnim = uLowerAnimHash;
    }
    else
    {
        Close();
        mAnimHash = uUpperAnimHash;
        mLowerAnimHash = uLowerAnimHash;
        mQueuedAnim = 0;
        mQueuedLowerAnim = 0;
        mAnimTransitionTimeTotal = 0.0f;
        mAnimTransitionTime = 0.0f;
        Open();
    }
}


namespace PblUnicode
{
unsigned int ustrncnv(unsigned short* pDest, const unsigned char* pSrc, unsigned int uiCount);
}
namespace StatsManager
{
void Stop();
}
extern int netCurMaxPlayers;
extern bool netIsDedicated;

static const float DEG_TO_RAD = 0.017453292f;

namespace StatsManager
{
extern int m_state;
}

extern unsigned int sDefaultFont;

namespace Lua_Callbacks
{

// FUNCTION: SWBF2 0x00587ea0
void TableReadValWithDefault(const char* pcKey, float& fValue)
{
    LuaHelper::PushString(pcKey);
    LuaHelper::RawGetFromTable(-2);
    if (lua_type(LuaHelper::mState, -1) != LUA_TNIL)
    {
        fValue = LuaHelper::GetFloat(-1);
    }
    LuaHelper::Pop(1);
}
}

namespace Lua_Callbacks
{

// FUNCTION: SWBF2 0x00587f00
void TableReadColor(const char* pcKey, RedColorValue& color)
{
    LuaHelper::PushString(pcKey);
    LuaHelper::RawGetFromTable(-2);
    Lua_Callbacks::TableReadValWithDefault("red", color.r);
    Lua_Callbacks::TableReadValWithDefault("green", color.g);
    Lua_Callbacks::TableReadValWithDefault("blue", color.b);
    LuaHelper::Pop(1);
}
}

namespace Lua_Callbacks
{

// FUNCTION: SWBF2 0x00587f60
void TableReadDirection(const char* pcKey, PblVector3& direction)
{
    float x = direction.x;
    float y = direction.y;
    float z = direction.z;
    LuaHelper::PushString(pcKey);
    LuaHelper::RawGetFromTable(-2);
    Lua_Callbacks::TableReadValWithDefault("x", x);
    Lua_Callbacks::TableReadValWithDefault("y", y);
    Lua_Callbacks::TableReadValWithDefault("z", z);
    direction = PblVector3(x, y, z);
    LuaHelper::Pop(1);
}
}

extern char netGameName[64];


// GLOBAL: SWBF2 0x01fa88e0
unsigned __int64 netLocalGSID;

// FUNCTION: SWBF2 0x00585a10
static void fnErrorBoxOk(bool)
{
    return;
}

// FUNCTION: SWBF2 0x00617030
bool ToggleInvincibilityCheat()
{
    if (!(netInShell ? netEnabled : netEnabledNext))
    {
        GameLoop::gInvincible = !GameLoop::gInvincible;
    }
    return GameLoop::gInvincible;
}

namespace Lua_Callbacks
{

// FUNCTION: SWBF2 0x00586a00
bool GetServicePlayerID(const char* pcName, unsigned __int64* puId)
{
    if (!NetSetup::IsLoginSuccessful(0, false))
    {
        return false;
    }
    if (!pcName)
    {
        *puId = NetMatch::GetLocalGSID();
        return true;
    }
    for (int i = 0; i < Lua_Callbacks::GetLobbyPlayerCount(); ++i)
    {
        if (!strcmp(pcName, Lua_Callbacks::GetLobbyPlayer(i)))
        {
            *puId = NetGame::GetPlayerGSID(i);
            return true;
        }
    }
    for (unsigned int i = 0; i < gf::friends::friendCount(); ++i)
    {
        if (!strcmp(pcName, gf::friends::friendNameByIndex(i)))
        {
            *puId = gf::friends::friendByIndex(i).ToUint64();
            return true;
        }
    }
    return false;
}
}




extern bool gLowResModelsEnabled;

// FUNCTION: SWBF2 0x00617070
bool ToggleUnlimitedAmmoCheat()
{
    if (!(netInShell ? netEnabled : netEnabledNext))
    {
        GameLoop::gUnlimitedAmmo = !GameLoop::gUnlimitedAmmo;
    }
    return GameLoop::gUnlimitedAmmo;
}

// FUNCTION: SWBF2 0x006170b0
bool ToggleLowResModelsCheat()
{
    if (!(netInShell ? netEnabled : netEnabledNext))
    {
        gLowResModelsEnabled = !gLowResModelsEnabled;
    }
    return gLowResModelsEnabled;
}

bool ToggleAltMeleeHitEffectsCheat();

bool ToggleSoundEnabled();
bool ToggleSoundPitch();

// GLOBAL: SWBF2 0x007e9000

CheatToggleT gCheatToggles[6] =
{
    { ToggleInvincibilityCheat, 0xb9982cffu },
    { ToggleUnlimitedAmmoCheat, 0x18d38f73u },
    { ToggleLowResModelsCheat, 0x2ab3aa8cu },
    { ToggleAltMeleeHitEffectsCheat, 0x6afb1548u },
    { ToggleSoundEnabled, 0xb7584045u },
    { ToggleSoundPitch, 0x84bffe04u },
};

// FUNCTION: SWBF2 0x00616f20
bool EvaluateCheatCode(const char* pcName, char* pcResult)
{
    unsigned int uHash = PblHash(pcName);
    for (unsigned int i = 0; i < 6; ++i)
    {
        if (gCheatToggles[i].uNameHash != uHash || !gCheatToggles[i].pfnToggle)
        {
            continue;
        }

        GameSound sound;
        sound.SetID(0x6a942216u /* "shell_menu_accept" */, false, false);
        sound.Play(0, 0, false, true);
        bool bOn = gCheatToggles[i].pfnToggle();
        if (!pcResult)
        {
            continue;
        }

        switch (i)
        {
        case 0: _snprintf(pcResult, 49, "cheats.invincible"); break;
        case 1: _snprintf(pcResult, 49, "cheats.ammo"); break;
        case 2: _snprintf(pcResult, 49, "cheats.lowres"); break;
        case 3: _snprintf(pcResult, 49, "cheats.pow"); break;
        case 4: _snprintf(pcResult, 49, "cheats.nohud"); break;
        case 5: _snprintf(pcResult, 49, "cheats.slowmo"); break;
        default: _snprintf(pcResult, 49, ""); break;
        }
        strncat(pcResult, bOn ? "_on" : "_off", 49);
        return true;
    }
    return false;
}

inline void Red3DModelElement::SetAnimationBanks(const unsigned int* puBanks)
{
    EnsureAnimatorExists();
    mAnimator->SetAnimationBanks(puBanks);
}

inline void Red3DModelElement::SetAnimationTime(float fTime)
{
    EnsureAnimatorExists();
    mAnimator->SetAnimationTime(fTime);
}

inline void RedInterfaceScreen::GetDirectionalLight(int iIndex, PblVector3& vDirection, RedColorValue& color)
{
    vDirection = s_directionalLight[iIndex].m_vDirection;
    color = s_directionalLight[iIndex].m_color;
}

// FUNCTION: SWBF2 0x00583b60
static Red3DModelAnimator* GetNormalAnimator(Red3DModelElement* pModel)
{
    Red3DModelAnimator* pAnimator = pModel->GetAnimator();
    if (pAnimator && !pAnimator->IsRtti(IFaceSoldierAnimator::rttiHashIFaceSoldierAnimator))
    {
        return pAnimator;
    }

    Red3DModelAnimator* pNormal = new Red3DModelAnimator;
    pNormal->SetAnimationBanks(pAnimator->mAnimBankHash);
    pModel->SetAnimator(pNormal);
    delete pAnimator;
    return pNormal;
}

// FUNCTION: SWBF2 0x00583c40
static IFaceSoldierAnimator* GetIFaceSoldierAnimator(Red3DModelElement* pModel)
{
    Red3DModelAnimator* pAnimator = pModel->GetAnimator();
    if (pAnimator && pAnimator->IsRtti(IFaceSoldierAnimator::rttiHashIFaceSoldierAnimator))
    {
        return (IFaceSoldierAnimator*)pAnimator;
    }

    IFaceSoldierAnimator* pSoldier = new IFaceSoldierAnimator(pAnimator);
    pModel->SetAnimator(pSoldier);
    delete pAnimator;
    return pSoldier;
}

// GLOBAL: SWBF2 0x01faaab0

static unsigned int sAnimationBankHashes[5];




// GLOBAL: SWBF2 0x007e6cc0
// sIFaceCallbacks
// GLOBAL: SWBF2 0x00789de0
// sKeyboardCmdsPerMode
// GLOBAL: SWBF2 0x0078a148
// sIndexToButtonName
// GLOBAL: SWBF2 0x01faa694
// sMoviePlayingLastFrame

namespace Lua_Callbacks
{

static const CallbackEntryT sIFaceCallbacks[150] =
{
    { "ScriptCB_AddIFText", ScriptCB_AddIFText },
    { "ScriptCB_AddIFFlashyText", ScriptCB_AddIFFlashyText },
    { "ScriptCB_AddIFImage", ScriptCB_AddIFImage },
    { "ScriptCB_AddIFMaskImage", ScriptCB_AddIFMaskImage },
    { "ScriptCB_AddIFBorder", ScriptCB_AddIFBorder },
    { "ScriptCB_AddIFModel", ScriptCB_AddIFModel },
    { "ScriptCB_AddIFContainer", ScriptCB_AddIFContainer },
    { "ScriptCB_EndIFObj", ScriptCB_EndIFObj },
    { "ScriptCB_AddIFScreen", ScriptCB_AddIFScreen },
    { "ScriptCB_SetIFScreenViewport", ScriptCB_SetIFScreenViewport },
    { "ScriptCB_EndIFScreen", ScriptCB_EndIFScreen },
    { "ScriptCB_IsPAL", ScriptCB_IsPAL },
    { "ScriptCB_IsFileExist", ScriptCB_IsFileExist },
    { "ScriptCB_IFObj_GetCPointer", ScriptCB_IFObj_GetCPointer },
    { "ScriptCB_IFObj_SetPos", ScriptCB_IFObj_SetPos },
    { "ScriptCB_IFObj_SetAlpha", ScriptCB_IFObj_SetAlpha },
    { "ScriptCB_IFObj_SetColor", ScriptCB_IFObj_SetColor },
    { "ScriptCB_IFObj_SetZOrder", ScriptCB_IFObj_SetZOrder },
    { "ScriptCB_IFObj_SetVis", ScriptCB_IFObj_SetVis },
    { "ScriptCB_IFObj_SetEnabled", ScriptCB_IFObj_SetEnabled },
    { "ScriptCB_IFObj_SetWidthHeight", ScriptCB_IFObj_SetWidthHeight },
    { "ScriptCB_IFObj_SetPosition", ScriptCB_IFObj_SetPosition },
    { "ScriptCB_IFObj_SetBasicRotation", ScriptCB_IFObj_SetBasicRotation },
    { "ScriptCB_IFObj_SetRelativeRotation", ScriptCB_IFObj_SetRelativeRotation },
    { "ScriptCB_IFObj_SetRotation", ScriptCB_IFObj_SetRotation },
    { "ScriptCB_IFObj_GetPos", ScriptCB_IFObj_GetPos },
    { "ScriptCB_IFObj_GetAlpha", ScriptCB_IFObj_GetAlpha },
    { "ScriptCB_IFObj_GetColor", ScriptCB_IFObj_GetColor },
    { "ScriptCB_IFObj_GetZOrder", ScriptCB_IFObj_GetZOrder },
    { "ScriptCB_IFObj_GetVis", ScriptCB_IFObj_GetVis },
    { "ScriptCB_IFObj_GetWidthHeight", ScriptCB_IFObj_GetWidthHeight },
    { "ScriptCB_IFObj_GetPosition", ScriptCB_IFObj_GetPosition },
    { "ScriptCB_IFObj_BringToFront", ScriptCB_IFObj_BringToFront },
    { "ScriptCB_IFObj_SendToBack", ScriptCB_IFObj_SendToBack },
    { "ScriptCB_IFObj_Enable", ScriptCB_IFObj_Enable },
    { "ScriptCB_IFObj_IsEnabled", ScriptCB_IFObj_IsEnabled },
    { "ScriptCB_IFObj_IsGroup", ScriptCB_IFObj_IsGroup },
    { "ScriptCB_IFObj_MouseOver", ScriptCB_IFObj_MouseOver },
    { "ScriptCB_IFObj_TestHotSpot", ScriptCB_IFObj_TestHotSpot },
    { "ScriptCB_IFObj_CreateHotSpot", ScriptCB_IFObj_CreateHotSpot },
    { "ScriptCB_IFObj_RemoveHotSpot", ScriptCB_IFObj_RemoveHotSpot },
    { "ScriptCB_GetFontHeight", ScriptCB_GetFontHeight },
    { "ScriptCB_IFText_SetString", ScriptCB_IFText_SetString },
    { "ScriptCB_IFText_SetUString", ScriptCB_IFText_SetUString },
    { "ScriptCB_IFText_SetTextPosition", ScriptCB_IFText_SetTextPosition },
    { "ScriptCB_IFText_SetFont", ScriptCB_IFText_SetFont },
    { "ScriptCB_IFText_SetIntercharacterSpacing", ScriptCB_IFText_SetIntercharacterSpacing },
    { "ScriptCB_IFText_GetIntercharacterSpacing", ScriptCB_IFText_GetIntercharacterSpacing },
    { "ScriptCB_IFText_SetTextBox", ScriptCB_IFText_SetTextBox },
    { "ScriptCB_IFText_GetTextBox", ScriptCB_IFText_GetTextBox },
    { "ScriptCB_IFText_SetJustify", ScriptCB_IFText_SetJustify },
    { "ScriptCB_IFText_SetTextBreak", ScriptCB_IFText_SetTextBreak },
    { "ScriptCB_IFText_SetTextScale", ScriptCB_IFText_SetTextScale },
    { "ScriptCB_IFText_GetTextScaleX", ScriptCB_IFText_GetTextScaleX },
    { "ScriptCB_IFText_GetTextScaleY", ScriptCB_IFText_GetTextScaleY },
    { "ScriptCB_IFText_GetTextExtent", ScriptCB_IFText_GetTextExtent },
    { "ScriptCB_IFText_GetDisplayRect", ScriptCB_IFText_GetDisplayRect },
    { "ScriptCB_IFText_SetTextStyle", ScriptCB_IFText_SetTextStyle },
    { "ScriptCB_IFText_SetLeading", ScriptCB_IFText_SetLeading },
    { "ScriptCB_IFText_GetLeading", ScriptCB_IFText_GetLeading },
    { "ScriptCB_IFFlashyText_Setup", ScriptCB_IFFlashyText_Setup },
    { "ScriptCB_IFFlashyText_SetTextColor", ScriptCB_IFFlashyText_SetTextColor },
    { "ScriptCB_IFFlashyText_SetBackground", ScriptCB_IFFlashyText_SetBackground },
    { "ScriptCB_IFFlashyText_SetBackgroundSize", ScriptCB_IFFlashyText_SetBackgroundSize },
    { "ScriptCB_IFFlashyText_SetBackgroundRightJustify", ScriptCB_IFFlashyText_SetBackgroundRightJustify },
    { "ScriptCB_IFFlashyText_StartFlashiness", ScriptCB_IFFlashyText_StartFlashiness },
    { "ScriptCB_IFImage_SetTexture", ScriptCB_IFImage_SetTexture },
    { "ScriptCB_IFImage_GetRect", ScriptCB_IFImage_GetRect },
    { "ScriptCB_IFImage_SetRect", ScriptCB_IFImage_SetRect },
    { "ScriptCB_IFImage_GetTexCoords", ScriptCB_IFImage_GetTexCoords },
    { "ScriptCB_IFImage_SetTexCoords", ScriptCB_IFImage_SetTexCoords },
    { "ScriptCB_IFMaskImage_SetMaskTexture", ScriptCB_IFMaskImage_SetMaskTexture },
    { "ScriptCB_IFMaskImage_SetMaskTexCoords", ScriptCB_IFMaskImage_SetMaskTexCoords },
    { "ScriptCB_IFMaskImage_GetMaskTexCoords", ScriptCB_IFMaskImage_GetMaskTexCoords },
    { "ScriptCB_IFBorder_SetTexture", ScriptCB_IFBorder_SetTexture },
    { "ScriptCB_IFBorder_GetRect", ScriptCB_IFBorder_GetRect },
    { "ScriptCB_IFBorder_SetRect", ScriptCB_IFBorder_SetRect },
    { "ScriptCB_IFBorder_GetTexCoords", ScriptCB_IFBorder_GetTexCoords },
    { "ScriptCB_IFBorder_SetTexCoords", ScriptCB_IFBorder_SetTexCoords },
    { "ScriptCB_IFModel_SetModel", ScriptCB_IFModel_SetModel },
    { "ScriptCB_IFModel_SetAnimation", ScriptCB_IFModel_SetAnimation },
    { "ScriptCB_IFModel_QueueAnimation", ScriptCB_IFModel_QueueAnimation },
    { "ScriptCB_IFModel_SetAnimationBanks", ScriptCB_IFModel_SetAnimationBanks },
    { "ScriptCB_IFModel_SetAnimationTime", ScriptCB_IFModel_SetAnimationTime },
    { "ScriptCB_IFModel_AttachModel", ScriptCB_IFModel_AttachModel },
    { "ScriptCB_IFModel_SetScale", ScriptCB_IFModel_SetScale },
    { "ScriptCB_IFModel_GetScale", ScriptCB_IFModel_GetScale },
    { "ScriptCB_IFModel_SetRotation", ScriptCB_IFModel_SetRotation },
    { "ScriptCB_IFModel_GetRotation", ScriptCB_IFModel_GetRotation },
    { "ScriptCB_IFModel_SetTranslation", ScriptCB_IFModel_SetTranslation },
    { "ScriptCB_IFModel_GetTranslation", ScriptCB_IFModel_GetTranslation },
    { "ScriptCB_IFModel_SetDepth", ScriptCB_IFModel_SetDepth },
    { "ScriptCB_IFModel_GetDepth", ScriptCB_IFModel_GetDepth },
    { "ScriptCB_IFModel_SetOmegaY", ScriptCB_IFModel_SetOmegaY },
    { "ScriptCB_IFModel_UpdateAnimation", ScriptCB_IFModel_UpdateAnimation },
    { "ScriptCB_IFModel_SetAnimationLooping", ScriptCB_IFModel_SetAnimationLooping },
    { "ScriptCB_IFObj_SetScreenPosition", ScriptCB_IFObj_SetScreenPosition },
    { "ScriptCB_IFObj_SetUseSafezone", ScriptCB_IFObj_SetUseSafezone },
    { "ScriptCB_SetIFScreen", ScriptCB_SetIFScreen },
    { "ScriptCB_PushScreen", ScriptCB_PushScreen },
    { "ScriptCB_PopScreen", ScriptCB_PopScreen },
    { "ScriptCB_IsScreenInStack", ScriptCB_IsScreenInStack },
    { "ScriptCB_OpenPopup", ScriptCB_OpenPopup },
    { "ScriptCB_ClosePopup", ScriptCB_ClosePopup },
    { "ScriptCB_IsErrorBoxOpen", ScriptCB_IsErrorBoxOpen },
    { "ScriptCB_IsPopupOpen", ScriptCB_IsPopupOpen },
    { "ScriptCB_SetIgnoreInputs", ScriptCB_SetIgnoreInputs },
    { "ScriptCB_OpenMovie", ScriptCB_OpenMovie },
    { "ScriptCB_CloseMovie", ScriptCB_CloseMovie },
    { "ScriptCB_PlayMovie", ScriptCB_PlayMovie },
    { "ScriptCB_IsMoviePlaying", ScriptCB_IsMoviePlaying },
    { "ScriptCB_AreMoviePropertiesPlaying", ScriptCB_AreMoviePropertiesPlaying },
    { "ScriptCB_StopMovie", ScriptCB_StopMovie },
    { "ScriptCB_SetMovieAudioBus", ScriptCB_SetMovieAudioBus },
    { "ScriptCB_IsPropertyPlayingNow", ScriptCB_IsPropertyPlayingNow },
    { "ScriptCB_PlayInGameMovie", ScriptCB_PlayInGameMovie },
    { "ScriptCB_StopInGameMovie", ScriptCB_StopInGameMovie },
    { "ScriptCB_OpenErrorBox", ScriptCB_OpenErrorBox },
    { "ScriptCB_CloseErrorBox", ScriptCB_CloseErrorBox },
    { "ScriptCB_GetErrorLevel", ScriptCB_GetErrorLevel },
    { "ScriptCB_GetScreenInfo", ScriptCB_GetScreenInfo },
    { "ScriptCB_GetSafeScreenInfo", ScriptCB_GetSafeScreenInfo },
    { "ScriptCB_GetLeaderBoardPlayerData", ScriptCB_GetLeaderBoardPlayerData },
    { "ScriptCB_LeaderBoardDownloadDone", ScriptCB_LeaderBoardDownloadDone },
    { "ScriptCB_DownloadLeaderBoardData", ScriptCB_DownloadLeaderBoardData },
    { "ScriptCB_CancelLeaderBoardPlayerData", ScriptCB_CancelLeaderBoardPlayerData },
    { "ScriptCB_ResetLeaderBoardPlayerData", ScriptCB_ResetLeaderBoardPlayerData },
    { "ScriptCB_SetLeaderBoardID", ScriptCB_SetLeaderBoardID },
    { "ScriptCB_EnumerateLeaderBoard", ScriptCB_EnumerateLeaderBoard },
    { "ScriptCB_EnumerateLeaderBoardDone", ScriptCB_EnumerateLeaderBoardDone },
    { "ScriptCB_GetEnumerateLeaderBoardData", ScriptCB_GetEnumerateLeaderBoardData },
    { "ScriptCB_IsEnableLeaderBoard", ScriptCB_IsEnableLeaderBoard },
    { "ScriptCB_SetSunlight", ScriptCB_SetSunlight },
    { "ScriptCB_IFModel_SetLighting", ScriptCB_IFModel_SetLighting },
    { "ScriptCB_GetConsoleCmds", ScriptCB_GetConsoleCmds },
    { "ScriptCB_DoConsoleCmd", ScriptCB_DoConsoleCmd },
    { "ScriptCB_GetKeyBoardCmds", ScriptCB_GetKeyBoardCmds },
    { "ScriptCB_SetBinding", ScriptCB_SetBinding },
    { "ScriptCB_GetActionFromIdx", ScriptCB_GetActionFromIdx },
    { "ScriptCB_ResetControl", ScriptCB_ResetControl },
    { "ScriptCB_EnableCursor", ScriptCB_EnableCursor },
    { "ScriptCB_MrMrsEval", ScriptCB_MrMrsEval },
    { "ScriptCB_GetEntityMesh", ScriptCB_GetEntityMesh },
    { "ScriptCB_GetEntityWeaponMesh", ScriptCB_GetEntityWeaponMesh },
    { "ScriptCB_GetEntityLabel", ScriptCB_GetEntityLabel },
    { "ScriptCB_GetIFaceLighting", ScriptCB_GetIFaceLighting },
    { "ScriptCB_SetIFaceLighting", ScriptCB_SetIFaceLighting },
    { "ScriptCB_RemoveTexture", ScriptCB_RemoveTexture },
    { "ScriptCB_ShowLoadDisplay", ScriptCB_ShowLoadDisplay },
    { "ScriptCB_SetInputRepeat", ScriptCB_SetInputRepeat },
};

// GLOBAL: SWBF2 0x01e57714
RedInterfaceElement* pCurCreateObject;
// GLOBAL: SWBF2 0x01e57718
RedScreenGroupElement* pCurCreateScreenGroup;

static RedInterfaceElement* Util_GetLuaElement(int iArg)
{
    RedInterfaceElement* pElement = (RedInterfaceElement*)LuaHandleArg::Get(LuaHelper::mState, iArg);
    if (!RedInterfaceElement::sLuaHandles.Contains(pElement))
    {
        return 0;
    }
    return pElement;
}

extern unsigned short sTempReturnString16[256];

// FUNCTION: SWBF2 0x005808b0
bool Util_AddToHierarchy(RedInterfaceElement* pElement, const char* pcName)
{
    pCurCreateObject = pElement;
    pCurCreateScreenGroup = 0;
    const char* pcDot = strrchr(pcName, '.');
    if (!pcDot)
    {
        return false;
    }

    char acParent[260];
    unsigned int uiLen = pcDot - pcName;
    if (uiLen > 256)
    {
        uiLen = 256;
    }
    memcpy(acParent, pcName, uiLen);
    acParent[uiLen] = 0;

    IFScreen* pScreen = IFScreen::Find(acParent);
    if (pScreen)
    {
        RedScreenGroupElement* pGroup = new RedScreenGroupElement(pcName);
        pGroup->SetUseSafezone(true);
        pGroup->m_bReferenceLayout = true;
        pCurCreateScreenGroup = pGroup;
        pGroup->AddElement(pCurCreateObject);
        pScreen->AddToScreen(pCurCreateScreenGroup);
    }
    else
    {
        RedInterfaceElement* pParent = RedInterfaceElement::Find(acParent);
        if (!pParent)
        {
            return false;
        }
        if (!pParent->IsGroup())
        {
            return false;
        }
        ((RedGroupElement*)pParent)->AddElement(pCurCreateObject);
    }
    pCurCreateObject->AddToSearchList(pcName);
    return true;
}

// FUNCTION: SWBF2 0x00580a00
bool Util_CreateGroupInHierarchy(const char* pcName)
{
    pCurCreateObject = 0;
    pCurCreateScreenGroup = 0;
    const char* pcDot = strrchr(pcName, '.');
    if (!pcDot)
    {
        RedScreenGroupElement* pGroup = new RedScreenGroupElement(pcName);
        pGroup->SetUseSafezone(true);
        pGroup->m_bReferenceLayout = true;
        pCurCreateScreenGroup = pGroup;
        pCurCreateObject = pGroup;
        pGroup->AddToSearchList(pcName);
        return true;
    }
    else
    {
        char acParent[260];
        unsigned int uiLen = pcDot - pcName;
        if (uiLen > 256)
        {
            uiLen = 256;
        }
        memcpy(acParent, pcName, uiLen);
        acParent[uiLen] = 0;

        IFScreen* pScreen = IFScreen::Find(acParent);
        if (pScreen)
        {
            RedScreenGroupElement* pGroup = new RedScreenGroupElement(pcName);
            pGroup->SetUseSafezone(true);
            pGroup->m_bReferenceLayout = true;
            pCurCreateScreenGroup = pGroup;
            pCurCreateObject = pGroup;
            pScreen->AddToScreen(pGroup);
        }
        else
        {
            RedInterfaceElement* pParent = RedInterfaceElement::Find(acParent);
            if (!pParent)
            {
                return false;
            }
            if (!pParent->IsGroup())
            {
                return false;
            }
            pCurCreateScreenGroup = 0;
            RedGroupElement* pGroup = new RedGroupElement(pcName);
            pCurCreateObject = pGroup;
            ((RedGroupElement*)pParent)->AddElement(pGroup);
        }
    }
    pCurCreateObject->AddToSearchList(pcName);
    return true;
}

// FUNCTION: SWBF2 0x00580bc0
bool Util_GetRedInterfaceElement(int iNumArgs, RedInterfaceElement*& pElement,
                                 int& iArgStart, bool bExactArgs)
{
    int iTop = lua_gettop(LuaHelper::mState);
    if (iTop > iNumArgs && lua_type(LuaHelper::mState, 1) == LUA_TLIGHTUSERDATA)
    {
        iArgStart = 2;
        if (bExactArgs && iTop > iNumArgs + 1)
        {
            return false;
        }
        pElement = Util_GetLuaElement(1);
    }
    else
    {
        iArgStart = 1;
        if (iTop < iNumArgs || (bExactArgs && iTop > iNumArgs + 1))
        {
            return false;
        }
        pElement = pCurCreateObject;
    }
    return pElement != 0;
}

// FUNCTION: SWBF2 0x00580c60
bool Util_GetRedScreenGroupElement(int iNumArgs, RedScreenGroupElement*& pElement,
                                   int& iArgStart, bool bExactArgs)
{
    int iTop = lua_gettop(LuaHelper::mState);
    if (iTop > iNumArgs && lua_type(LuaHelper::mState, 1) == LUA_TLIGHTUSERDATA)
    {
        iArgStart = 2;
        if (bExactArgs && iTop > iNumArgs + 1)
        {
            return false;
        }
        RedInterfaceElement* pGroupElement = Util_GetLuaElement(1);
        if (!pGroupElement || !pGroupElement->IsScreenGroup())
        {
            return false;
        }
        pElement = static_cast<RedScreenGroupElement*>(pGroupElement);
    }
    else
    {
        iArgStart = 1;
        if (iTop < iNumArgs || (bExactArgs && iTop > iNumArgs + 1))
        {
            return false;
        }
        pElement = pCurCreateScreenGroup;
    }
    return pElement != 0;
}

// FUNCTION: SWBF2 0x00580d00
int ScriptCB_IFObj_SetPos(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(2, pElement, iArg, false))
    {
        return 0;
    }

    int iNumArgs = lua_gettop(LuaHelper::mState) - iArg + 1;
    float fX = 0.0f;
    float fY = 0.0f;
    if (lua_isnumber(LuaHelper::mState, iArg) && lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        fX = (float)luaL_checknumber(LuaHelper::mState, iArg);
        fY = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
    }
    if (iNumArgs != 2 && lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        float fZ = (float)luaL_checknumber(LuaHelper::mState, iArg + 2);
        pElement->SetPosition(fX, fY, fZ);
    }
    else
    {
        pElement->SetPosition(fX, fY);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00580e30
int ScriptCB_IFObj_GetPos(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, pElement->m_mLocal.m[3][0]);
    lua_pushnumber(LuaHelper::mState, pElement->m_mLocal.m[3][1]);
    return 2;
}

// FUNCTION: SWBF2 0x00580ea0
int ScriptCB_IFObj_SetBasicRotation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true) && lua_isnumber(LuaHelper::mState, iArg))
    {
        float fAngle = (float)luaL_checknumber(LuaHelper::mState, iArg);
        pElement->Rotate(fAngle);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00580f10
int ScriptCB_IFObj_SetRelativeRotation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, true))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        return 0;
    }
    float fX = (float)luaL_checknumber(LuaHelper::mState, iArg);
    float fY = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
    float fZ = (float)luaL_checknumber(LuaHelper::mState, iArg + 2);
    pElement->Rotate(fX, fY, fZ);
    return 0;
}

// FUNCTION: SWBF2 0x00580fe0
int ScriptCB_IFObj_SetRotation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, true))
    {
        return 0;
    }

    float fX = 0.0f;
    float fY = 0.0f;
    float fZ = 0.0f;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        fX = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    if (lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        fY = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
    }
    if (lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        fZ = (float)luaL_checknumber(LuaHelper::mState, iArg + 2);
    }

    PblMatrix mRot;
    PblMatrix mTemp;
    D3DXMatrixRotationY(reinterpret_cast<D3DXMATRIX*>(&mRot), fY * DEG_TO_RAD);
    D3DXMatrixMultiply(reinterpret_cast<D3DXMATRIX*>(&mRot), reinterpret_cast<const D3DXMATRIX*>(&mRot), D3DXMatrixRotationX(reinterpret_cast<D3DXMATRIX*>(&mTemp), fX * DEG_TO_RAD));
    D3DXMatrixMultiply(reinterpret_cast<D3DXMATRIX*>(&mRot), reinterpret_cast<const D3DXMATRIX*>(&mRot), D3DXMatrixRotationZ(reinterpret_cast<D3DXMATRIX*>(&mTemp), fZ * DEG_TO_RAD));
    D3DXMatrixMultiply(reinterpret_cast<D3DXMATRIX*>(&mTemp), reinterpret_cast<const D3DXMATRIX*>(&mRot), reinterpret_cast<const D3DXMATRIX*>(&pElement->m_mLocal));
    pElement->SetMatrix(mTemp);
    return 0;
}

// FUNCTION: SWBF2 0x00581160
int ScriptCB_IFObj_SetAlpha(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true) && lua_isnumber(LuaHelper::mState, iArg))
    {
        float fAlpha = (float)luaL_checknumber(LuaHelper::mState, iArg);
        if (fAlpha > 0.99f)
        {
            pElement->m_color.a = 0xff;
        }
        else
        {
            pElement->m_color.a = (unsigned char)(int)(fAlpha * 255.0f);
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x005811e0
int ScriptCB_IFObj_GetAlpha(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, (lua_Number)pElement->m_color.a);
    return 1;
}

// FUNCTION: SWBF2 0x00581240
int ScriptCB_IFObj_SetColor(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, true))
    {
        return 0;
    }
    if (lua_isnumber(LuaHelper::mState, iArg) && lua_isnumber(LuaHelper::mState, iArg + 1)
        && lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        float fR = (float)luaL_checknumber(LuaHelper::mState, iArg);
        float fG = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
        float fB = (float)luaL_checknumber(LuaHelper::mState, iArg + 2);
        pElement->SetColorOnly(RedColor((unsigned char)fR, (unsigned char)fG, (unsigned char)fB, 0));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581320
int ScriptCB_IFObj_GetColor(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    RedColor color = pElement->m_color;
    lua_pushnumber(LuaHelper::mState, (lua_Number)color.r);
    lua_pushnumber(LuaHelper::mState, (lua_Number)color.g);
    lua_pushnumber(LuaHelper::mState, (lua_Number)color.b);
    return 3;
}

// FUNCTION: SWBF2 0x005813c0
int ScriptCB_IFObj_SetZOrder(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    int iZOrder = (int)(float)luaL_checknumber(LuaHelper::mState, iArg);
    pElement->SetZOrder((unsigned char)iZOrder);
    if (pElement == pCurCreateObject && pCurCreateScreenGroup && pCurCreateScreenGroup != pCurCreateObject)
    {
        pCurCreateScreenGroup->SetZOrder((unsigned char)iZOrder);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581440
int ScriptCB_IFObj_GetZOrder(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, (lua_Number)(int)pElement->m_zorder);
    return 1;
}

// FUNCTION: SWBF2 0x005814a0
int ScriptCB_IFObj_BringToFront(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    pElement->BringToFront();
    if (pElement == pCurCreateObject && pCurCreateScreenGroup && pCurCreateScreenGroup != pCurCreateObject)
    {
        pCurCreateScreenGroup->BringToFront();
    }
    return 0;
}

// FUNCTION: SWBF2 0x005814f0
int ScriptCB_IFObj_SendToBack(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    pElement->SendToBack();
    if (pElement == pCurCreateObject && pCurCreateScreenGroup && pCurCreateScreenGroup != pCurCreateObject)
    {
        pCurCreateScreenGroup->SendToBack();
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581540
int ScriptCB_IFObj_Enable(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement
        || !lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    float fEnable = (float)luaL_checknumber(LuaHelper::mState, iArg);
    pElement->Enable((int)fEnable != 0);
    return 0;
}

// FUNCTION: SWBF2 0x005815b0
int ScriptCB_IFObj_IsEnabled(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, (lua_Number)pElement->IsEnabled());
    return 1;
}

// FUNCTION: SWBF2 0x00581610
int ScriptCB_IFObj_IsGroup(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, (lua_Number)(pElement->IsGroup() == true));
    return 1;
}

// FUNCTION: SWBF2 0x00581670
int ScriptCB_IFObj_SetVis(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        bool bEnable = lua_toboolean(LuaHelper::mState, iArg) != 0;
        pElement->Enable(bEnable);
    }
    return 0;
}

// FUNCTION: SWBF2 0x005816c0
int ScriptCB_IFObj_SetEnabled(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        bool bVisible = lua_toboolean(LuaHelper::mState, iArg) != 0;
        pElement->Visible(bVisible);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581710
int ScriptCB_IFObj_GetVis(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement)
    {
        return 0;
    }
    lua_pushboolean(LuaHelper::mState, pElement->IsEnabled());
    return 1;
}

// FUNCTION: SWBF2 0x00581760
int ScriptCB_IFObj_SetWidthHeight(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(2, pElement, iArg, true))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    int iHeightArg = iArg + 1;
    if (!lua_isnumber(LuaHelper::mState, iHeightArg))
    {
        return 0;
    }
    float fWidth = (float)luaL_checknumber(LuaHelper::mState, iArg);
    float fHeight = (float)luaL_checknumber(LuaHelper::mState, iHeightArg);
    pElement->Scale(fWidth, fHeight);
    return 0;
}

// FUNCTION: SWBF2 0x00581800
int ScriptCB_IFObj_GetWidthHeight(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    Util_GetRedInterfaceElement(0, pElement, iArg, true);
    return 0;
}

// FUNCTION: SWBF2 0x00581820
int ScriptCB_IFObj_SetPosition(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, false))
    {
        lua_gettop(LuaHelper::mState);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581860
int ScriptCB_IFObj_GetPosition(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    Util_GetRedInterfaceElement(0, pElement, iArg, true);
    return 0;
}

// FUNCTION: SWBF2 0x00581880
int ScriptCB_IFObj_MouseOver(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) != 3 || lua_type(LuaHelper::mState, 1) != LUA_TLIGHTUSERDATA
        || !lua_isnumber(LuaHelper::mState, 2) || !lua_isnumber(LuaHelper::mState, 3))
    {
        return 0;
    }

    RedInterfaceElement* pElement = Util_GetLuaElement(1);
    if (!pElement)
    {
        return 0;
    }
    float fX = (float)luaL_checknumber(LuaHelper::mState, 2);
    float fY = (float)luaL_checknumber(LuaHelper::mState, 3);
    float fLocalX = 0.0f;
    float fLocalY = 0.0f;
    bool bOver = pElement->m_pHotSpot && pElement->m_pHotSpot->GetLocalScaledCoordinates(fX, fY, fLocalX, fLocalY);
    lua_pushboolean(LuaHelper::mState, bOver);
    lua_pushnumber(LuaHelper::mState, fLocalX);
    lua_pushnumber(LuaHelper::mState, fLocalY);
    return 3;
}

// FUNCTION: SWBF2 0x005819b0
int ScriptCB_IFObj_TestHotSpot(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) != 1)
    {
        return 0;
    }

    bool bHit = false;
    RedInterfaceElement* pElement = Util_GetLuaElement(1);
    if (pElement)
    {
        GUIInputs* pInputs = FLInputManager::s_instance.GetPlayerGuiInputs(0);
        bHit = pElement->m_pHotSpot
               && pElement->m_pHotSpot->IsPointInside((float)pInputs->mMouseCoords.mPosX,
                                                      (float)pInputs->mMouseCoords.mPosY);
    }
    lua_pushboolean(LuaHelper::mState, bHit);
    return 1;
}

// FUNCTION: SWBF2 0x00581a40
int ScriptCB_IFObj_CreateHotSpot(lua_State* L)
{
    int iTop = lua_gettop(LuaHelper::mState);
    if (iTop < 1 || (iTop > 3 && iTop != 5) || lua_type(LuaHelper::mState, 1) != LUA_TLIGHTUSERDATA)
    {
        return 0;
    }
    for (int i = 2; i <= iTop; ++i)
    {
        if (!lua_isnumber(LuaHelper::mState, i))
        {
            return 0;
        }
    }

    RedInterfaceElement* pElement = Util_GetLuaElement(1);
    if (!pElement)
    {
        return 0;
    }
    if (iTop == 1)
    {
        pElement->CreateHotSpot(0.0f);
    }
    else if (iTop == 2)
    {
        float fRadius = (float)luaL_checknumber(LuaHelper::mState, 2);
        pElement->CreateHotSpot(fRadius);
    }
    else if (iTop == 3)
    {
        float fRight = (float)luaL_checknumber(LuaHelper::mState, 2);
        float fBottom = (float)luaL_checknumber(LuaHelper::mState, 3);
        pElement->CreateHotSpot(0.0f, 0.0f, fRight, fBottom);
    }
    else if (iTop == 5)
    {
        float fLeft = (float)luaL_checknumber(LuaHelper::mState, 2);
        float fTop = (float)luaL_checknumber(LuaHelper::mState, 3);
        float fRight = (float)luaL_checknumber(LuaHelper::mState, 4);
        float fBottom = (float)luaL_checknumber(LuaHelper::mState, 5);
        pElement->CreateHotSpot(fLeft, fTop, fRight, fBottom);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581bf0
int ScriptCB_IFObj_RemoveHotSpot(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_type(LuaHelper::mState, 1) == LUA_TLIGHTUSERDATA)
    {
        RedInterfaceElement* pElement = Util_GetLuaElement(1);
        if (pElement)
        {
            pElement->RemoveHotSpot();
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581c50
int ScriptCB_GetFontHeight(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    RedFont* pFont = RedFont::Find(luaL_checklstring(LuaHelper::mState, 1, 0));
    if (pFont)
    {
        lua_pushnumber(LuaHelper::mState, (lua_Number)pFont->m_uiHeight);
    }
    else
    {
        lua_pushnumber(LuaHelper::mState, 16.0f);
    }
    return 1;
}

// FUNCTION: SWBF2 0x00581cc0
int ScriptCB_IFText_SetString(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, false))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    if (!lua_isstring(LuaHelper::mState, iArg))
    {
        return 0;
    }

    RedTextElement* pText = (RedTextElement*)pElement;
    const char* pcKey = luaL_checklstring(LuaHelper::mState, iArg, 0);
    const unsigned short* pusLocalized = RedLocalizeDB::Find(pcKey ? (unsigned int)PblHash(pcKey) : 0, true);
    if (pusLocalized)
    {
        int iCase = (int)(float)luaL_optnumber(LuaHelper::mState, iArg + 1, 0.0f);
        if (iCase)
        {
            unsigned short ausText[1024];
            PblUnicode::ustrlcpy(ausText, pusLocalized, 1024);
            if (iCase > 0)
            {
                PblUnicode::ustrupr(ausText);
            }
            else
            {
                PblUnicode::ustrlwr(ausText);
            }
            pText->SetText(ausText, true);
        }
        else
        {
            pText->SetText(pusLocalized, true);
        }
    }
    else
    {
        memset(Lua_Callbacks::sTempReturnString16, 0, sizeof(Lua_Callbacks::sTempReturnString16));
        PblUnicode::ustrncnv(Lua_Callbacks::sTempReturnString16, (const unsigned char*)pcKey, 255);
        int iCase = (int)(float)luaL_optnumber(LuaHelper::mState, iArg + 1, 0.0f);
        if (iCase > 0)
        {
            PblUnicode::ustrupr(Lua_Callbacks::sTempReturnString16);
        }
        else if (iCase < 0)
        {
            PblUnicode::ustrlwr(Lua_Callbacks::sTempReturnString16);
        }
        pText->SetText(Lua_Callbacks::sTempReturnString16, true);
    }
    DoPeriodicLuaGC(false);
    return 0;
}

// FUNCTION: SWBF2 0x00581e60
int ScriptCB_IFText_SetUString(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if ((pElement->IsText() || pElement->IsFlashyText()) && lua_isstring(LuaHelper::mState, iArg))
    {
        const unsigned short* pusText = LuaWideString::Check(LuaHelper::mState, iArg);
        ((RedTextElement*)pElement)->SetText(pusText, true);
        DoPeriodicLuaGC(false);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581ee0
int ScriptCB_IFText_SetTextPosition(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, false))
    {
        pElement->IsText();
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581f10
int ScriptCB_IFText_SetFont(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if ((pElement->IsText() || pElement->IsFlashyText()) && lua_isstring(LuaHelper::mState, iArg))
    {
        ((RedTextElement*)pElement)->SetFont(luaL_checklstring(LuaHelper::mState, iArg, 0));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00581f90
int ScriptCB_IFText_SetJustify(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, false))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }

    RedTextElement* pText = (RedTextElement*)pElement;
    RedTextElement::TextHAlignT eHAlign;
    RedTextElement::TextVAlignT eVAlign;
    pText->GetTextAlign(eHAlign, eVAlign);
    int iTop = lua_gettop(LuaHelper::mState);
    for (int i = iArg; i <= iTop; ++i)
    {
        if (!lua_isstring(LuaHelper::mState, i))
        {
            continue;
        }
        switch ((unsigned int)PblHash(luaL_checklstring(LuaHelper::mState, i, 0)))
        {
        case 0x124aec70: /* "Left" */ eHAlign = RedTextElement::TEXT_HALIGN_LEFT; break;
        case 0x78e32de5: /* "Right" */ eHAlign = RedTextElement::TEXT_HALIGN_RIGHT; break;
        case 0x931be59a: /* "hcenter" */ eHAlign = RedTextElement::TEXT_HALIGN_CENTER; break;
        case 0xa710dc3c: /* "top" */ eVAlign = RedTextElement::TEXT_VALIGN_TOP; break;
        case 0x4ea76b2a: /* "bottom" */ eVAlign = RedTextElement::TEXT_VALIGN_BOTTOM; break;
        case 0x36928608: /* "vcenter" */ eVAlign = RedTextElement::TEXT_VALIGN_CENTER; break;
        case 0xabf8de42: /* "baseline" */ eVAlign = RedTextElement::TEXT_VALIGN_BASELINE; break;
        }
    }
    pText->SetTextAlign(eHAlign, eVAlign);
    return 0;
}

// FUNCTION: SWBF2 0x005820d0
int ScriptCB_IFText_SetTextBreak(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    if (!lua_isstring(LuaHelper::mState, iArg))
    {
        return 0;
    }

    RedTextElement* pText = (RedTextElement*)pElement;
    switch ((unsigned int)PblHash(luaL_checklstring(LuaHelper::mState, iArg, 0)))
    {
    case 0xada7afdb: /* "none" */ pText->SetTextBreak(RedTextElement::TEXT_BREAK_NONE); break;
    case 0x6a98e9fd: /* "word" */ pText->SetTextBreak(RedTextElement::TEXT_BREAK_WORD); break;
    case 0x6317ba9a: /* "none_reformat" */ pText->SetTextBreak(RedTextElement::TEXT_BREAK_NONE_REFORMAT); break;
    case 0x30df2cc4: /* "word_reformat" */ pText->SetTextBreak(RedTextElement::TEXT_BREAK_WORD_REFORMAT); break;
    }
    return 0;
}

// FUNCTION: SWBF2 0x005821b0
int ScriptCB_IFText_SetTextScale(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(2, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    float fScaleX = (float)luaL_checknumber(LuaHelper::mState, iArg);
    float fScaleY = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
    ((RedTextElement*)pElement)->SetTextScale(fScaleX, fScaleY);
    return 0;
}

// FUNCTION: SWBF2 0x00582270
int ScriptCB_IFText_GetTextScaleX(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, ((RedTextElement*)pElement)->m_fScaleX);
    return 1;
}

// FUNCTION: SWBF2 0x005822e0
int ScriptCB_IFText_GetTextScaleY(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, ((RedTextElement*)pElement)->m_fScaleY);
    return 1;
}

// FUNCTION: SWBF2 0x00582350
int ScriptCB_IFText_GetTextExtent(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, (lua_Number)((RedTextElement*)pElement)->m_iTextExtent);
    return 1;
}

// FUNCTION: SWBF2 0x005823d0
int ScriptCB_IFText_GetDisplayRect(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    float fLeft, fTop, fRight, fBottom;
    ((RedTextElement*)pElement)->GetRect(fLeft, fTop, fRight, fBottom);
    lua_pushnumber(LuaHelper::mState, fLeft);
    lua_pushnumber(LuaHelper::mState, fTop);
    lua_pushnumber(LuaHelper::mState, fRight);
    lua_pushnumber(LuaHelper::mState, fBottom);
    return 4;
}

// FUNCTION: SWBF2 0x005825a0
int ScriptCB_IFText_SetTextBox(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(2, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    int iWidth = (int)(float)luaL_checknumber(LuaHelper::mState, iArg);
    int iHeight = (int)(float)luaL_checknumber(LuaHelper::mState, iArg + 1);
    ((RedTextElement*)pElement)->SetTextBox(iWidth, iHeight);
    return 0;
}

// FUNCTION: SWBF2 0x005826f0
int ScriptCB_IFText_SetTextStyle(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    if (!lua_isstring(LuaHelper::mState, iArg))
    {
        return 0;
    }

    RedTextElement* pText = (RedTextElement*)pElement;
    switch ((unsigned int)PblHash(luaL_checklstring(LuaHelper::mState, iArg, 0)))
    {
    case 0x3a43c561: /* "shadow" */
    case 0x5b02d9ef: /* "big_glow" */
    case 0x6a3827bc: /* "glow" */
        pText->SetTextStyle(RedGlyphCacheElement::TEXT_STYLE_SHADOW);
        break;
    case 0x4e0a1774: /* "selected" */
        pText->SetTextStyle(RedGlyphCacheElement::TEXT_STYLE_SELECTED);
        break;
    case 0xe68b9c52: /* "normal" */
        pText->SetTextStyle(RedGlyphCacheElement::TEXT_STYLE_NORMAL);
        break;
    }
    return 0;
}

// FUNCTION: SWBF2 0x005828c0
int ScriptCB_IFFlashyText_Setup(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, false))
    {
        return 0;
    }
    if (!pElement->IsFlashyText())
    {
        return 0;
    }

    FlashyTextElement* pFlashy = (FlashyTextElement*)pElement;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        pFlashy->mTimeDelay = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    ++iArg;
    if (!lua_toboolean(LuaHelper::mState, iArg))
    {
        pFlashy->mFlipped = 0;
    }
    else
    {
        pFlashy->mFlipped = 1;
    }
    ++iArg;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        pFlashy->mWidth = (unsigned short)luaL_checknumber(LuaHelper::mState, iArg);
    }
    ++iArg;
    if (iArg < lua_gettop(LuaHelper::mState))
    {
        if (!lua_toboolean(LuaHelper::mState, iArg))
        {
            pFlashy->mXFlipped = 0;
        }
        else
        {
            pFlashy->mXFlipped = 1;
        }
        ++iArg;
        if (iArg < lua_gettop(LuaHelper::mState) && lua_isnumber(LuaHelper::mState, iArg))
        {
            pFlashy->mTail = (unsigned char)(int)LuaHelper::GetFloat(iArg);
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582a10
int ScriptCB_IFFlashyText_SetTextColor(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, true))
    {
        return 0;
    }

    float fR = 255.0f;
    float fG = 255.0f;
    float fB = 255.0f;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        fR = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    if (lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        fG = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
    }
    if (lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        fB = (float)luaL_checknumber(LuaHelper::mState, iArg + 2);
    }

    if (pElement->IsFlashyText())
    {
        RedColor color;
        color.a = 0xff;
        color.b = (unsigned char)(int)fB;
        color.g = (unsigned char)(int)fG;
        color.r = (unsigned char)(int)fR;
        ((FlashyTextElement*)pElement)->mTextColor = color;
    }
    else if (pElement->IsText())
    {
        pElement->m_color.b = (unsigned char)(int)fB;
        pElement->m_color.g = (unsigned char)(int)fG;
        pElement->m_color.r = (unsigned char)(int)fR;
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582b50
int ScriptCB_IFFlashyText_SetBackground(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsFlashyText())
    {
        return 0;
    }

    unsigned int uHashLeft = 0;
    unsigned int uHashMid = 0;
    unsigned int uHashRight = 0;
    if (lua_isstring(LuaHelper::mState, iArg))
    {
        uHashLeft = PblHash(luaL_checklstring(LuaHelper::mState, iArg, 0));
    }
    ++iArg;
    if (lua_isstring(LuaHelper::mState, iArg))
    {
        uHashMid = PblHash(luaL_checklstring(LuaHelper::mState, iArg, 0));
    }
    ++iArg;
    if (lua_isstring(LuaHelper::mState, iArg))
    {
        uHashRight = PblHash(luaL_checklstring(LuaHelper::mState, iArg, 0));
    }
    ((FlashyTextElement*)pElement)->SetBackground(uHashLeft, uHashMid, uHashRight);
    return 0;
}

// FUNCTION: SWBF2 0x00582c40
int ScriptCB_IFFlashyText_SetBackgroundSize(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(4, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsFlashyText())
    {
        return 0;
    }

    float fOffsetX = 0.0f;
    float fOffsetY = 0.0f;
    float fExpandX = 0.0f;
    float fExpandY = 0.0f;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        fOffsetX = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    ++iArg;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        fOffsetY = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    ++iArg;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        fExpandX = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    ++iArg;
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        fExpandY = (float)luaL_checknumber(LuaHelper::mState, iArg);
    }
    ((FlashyTextElement*)pElement)->SetBackgroundSize((unsigned char)fOffsetX, (unsigned char)fOffsetY,
                                                      (unsigned char)fExpandX, (unsigned char)fExpandY);
    return 0;
}

// FUNCTION: SWBF2 0x00582d90
int ScriptCB_IFFlashyText_SetBackgroundRightJustify(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (pElement->IsFlashyText())
    {
        bool bRightJustify = lua_toboolean(LuaHelper::mState, iArg) != 0;
        ((FlashyTextElement*)pElement)->mRightJustifyBG = bRightJustify;
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582e00
int ScriptCB_IFFlashyText_StartFlashiness(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (pElement->IsFlashyText())
    {
        ((FlashyTextElement*)pElement)->StartFlashiness();
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582e40
int ScriptCB_IFImage_SetTexture(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true) && pElement->IsBitmap()
        && lua_isstring(LuaHelper::mState, iArg))
    {
        const char* pcTexture = luaL_checklstring(LuaHelper::mState, iArg, 0);
        pElement->IsMaskedBitmap();
        ((RedBitmapElement*)pElement)->SetTexture(PblHash(pcTexture));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582f90
int ScriptCB_IFImage_SetRect(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(4, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsBitmap())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        return 0;
    }
    if (!LuaHelper::IsNumber(iArg + 3))
    {
        return 0;
    }
    float fLeft = LuaHelper::GetFloat(iArg);
    float fTop = LuaHelper::GetFloat(iArg + 1);
    float fRight = LuaHelper::GetFloat(iArg + 2);
    float fBottom = LuaHelper::GetFloat(iArg + 3);
    ((RedBitmapElement*)pElement)->SetRect(fLeft, fTop, fRight, fBottom);
    return 0;
}

// FUNCTION: SWBF2 0x00583160
int ScriptCB_IFImage_SetTexCoords(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(4, pElement, iArg, false))
    {
        return 0;
    }
    if (!pElement->IsBitmap())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        return 0;
    }
    if (!LuaHelper::IsNumber(iArg + 3))
    {
        return 0;
    }
    float fU0 = LuaHelper::GetFloat(iArg);
    float fV0 = LuaHelper::GetFloat(iArg + 1);
    float fU1 = LuaHelper::GetFloat(iArg + 2);
    float fV1 = LuaHelper::GetFloat(iArg + 3);
    bool bSwap = LuaHelper::GetBool(iArg + 4);
    ((RedBitmapElement*)pElement)->SetTexCoords(fU0, fV0, fU1, fV1, bSwap);
    return 0;
}

// FUNCTION: SWBF2 0x005834d0
int ScriptCB_IFBorder_SetTexture(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (pElement->IsBorderElement() && lua_isstring(LuaHelper::mState, iArg))
    {
        ((RedBorderElement*)pElement)->SetTextureHash(PblHash(luaL_checklstring(LuaHelper::mState, iArg, 0)));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00583650
int ScriptCB_IFBorder_SetRect(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(4, pElement, iArg, false) && pElement->IsBorderElement()
        && lua_isnumber(LuaHelper::mState, iArg) && lua_isnumber(LuaHelper::mState, iArg + 1)
        && lua_isnumber(LuaHelper::mState, iArg + 2) && LuaHelper::IsNumber(iArg + 3)
        && (LuaHelper::IsNoneOrNil(iArg + 4) || LuaHelper::IsNumber(iArg + 4))
        && (LuaHelper::IsNoneOrNil(iArg + 5) || LuaHelper::IsNumber(iArg + 5)))
    {
        float fLeft = LuaHelper::GetFloat(iArg);
        float fTop = LuaHelper::GetFloat(iArg + 1);
        float fRight = LuaHelper::GetFloat(iArg + 2);
        float fBottom = LuaHelper::GetFloat(iArg + 3);
        float fBorderX = LuaHelper::GetFloat(iArg + 4, 0.0f);
        float fBorderY = LuaHelper::GetFloat(iArg + 5, 0.0f);
        ((RedBorderElement*)pElement)->SetBorderRect(fLeft, fTop, fRight, fBottom, fBorderX, fBorderY);
    }
    return 0;
}

// FUNCTION: SWBF2 0x005838e0
int ScriptCB_IFBorder_SetTexCoords(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(4, pElement, iArg, false) && pElement->IsBorderElement()
        && lua_isnumber(LuaHelper::mState, iArg) && lua_isnumber(LuaHelper::mState, iArg + 1)
        && lua_isnumber(LuaHelper::mState, iArg + 2) && LuaHelper::IsNumber(iArg + 3)
        && (LuaHelper::IsNoneOrNil(iArg + 4) || LuaHelper::IsNumber(iArg + 4))
        && (LuaHelper::IsNoneOrNil(iArg + 5) || LuaHelper::IsNumber(iArg + 5)))
    {
        float fLeft = LuaHelper::GetFloat(iArg);
        float fTop = LuaHelper::GetFloat(iArg + 1);
        float fRight = LuaHelper::GetFloat(iArg + 2);
        float fBottom = LuaHelper::GetFloat(iArg + 3);
        float fBorderX = LuaHelper::GetFloat(iArg + 4, 0.0f);
        float fBorderY = LuaHelper::GetFloat(iArg + 5, 0.0f);
        bool bFlag = LuaHelper::IsBool(iArg + 6) && LuaHelper::GetBool(iArg + 6);
        ((RedBorderElement*)pElement)->SetBorderTexCoords(fLeft, fTop, fRight, fBottom, fBorderX, fBorderY, bFlag);
    }
    return 0;
}

// FUNCTION: SWBF2 0x005841b0
int ScriptCB_IFModel_SetScale(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    float fScale = (float)luaL_checknumber(LuaHelper::mState, iArg);
    if (fScale > 0.0f)
    {
        ((Red3DModelElement*)pElement)->SetDepth(0.0045f / fScale);
    }
    return 0;
}

// FUNCTION: SWBF2 0x005842a0
int ScriptCB_IFModel_SetRotation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(4, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        return 0;
    }
    if (!LuaHelper::IsNumber(iArg + 3))
    {
        return 0;
    }
    const float fS = LuaHelper::GetFloat(iArg);
    const float fX = LuaHelper::GetFloat(iArg + 1);
    const float fY = LuaHelper::GetFloat(iArg + 2);
    const float fZ = LuaHelper::GetFloat(iArg + 3);
    ((Red3DModelElement*)pElement)->m_rotation = PblQuaternion(fS, fX, fY, fZ);
    return 0;
}

// FUNCTION: SWBF2 0x00584440
int ScriptCB_IFModel_SetTranslation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(3, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        return 0;
    }
    float fX = LuaHelper::GetFloat(iArg);
    float fY = LuaHelper::GetFloat(iArg + 1);
    float fZ = LuaHelper::GetFloat(iArg + 2);
    ((Red3DModelElement*)pElement)->m_translation = PblVector3(fX, fY, fZ);
    return 0;
}

// FUNCTION: SWBF2 0x005845c0
int ScriptCB_IFModel_SetDepth(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (pElement->IsModel() && lua_isnumber(LuaHelper::mState, iArg))
    {
        ((Red3DModelElement*)pElement)->SetDepth((float)luaL_checknumber(LuaHelper::mState, iArg));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584690
int ScriptCB_IFModel_SetOmegaY(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    ((Red3DModelElement*)pElement)->SetOmegaY((float)luaL_checknumber(LuaHelper::mState, iArg));
    return 0;
}

// FUNCTION: SWBF2 0x00584700
int ScriptCB_IFModel_SetLighting(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    float fEnable = (float)luaL_checknumber(LuaHelper::mState, iArg);
    ((Red3DModelElement*)pElement)->EnableLighting((int)fEnable != 0);
    return 0;
}

// FUNCTION: SWBF2 0x00584880
int ScriptCB_AddIFScreen(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        IFScreen* pScreen = new IFScreen(pcName);
        IFScreen::SetCurScreen(GuiManager::mCurViewport, pScreen);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584920
int ScriptCB_SetIFScreenViewport(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 2 && lua_isstring(LuaHelper::mState, 1)
        && lua_isnumber(LuaHelper::mState, 2))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        IFScreen* pScreen = IFScreen::GetCurScreen(GuiManager::mCurViewport);
        unsigned int uiName = pcName ? (unsigned int)PblHash(pcName) : 0;
        (void)uiName;
        pScreen->SetViewport(LuaHelper::GetInt(2));
    }
    return 0;
}

// FUNCTION: SWBF2 0x005849c0
int ScriptCB_EndIFScreen(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        IFScreen* pScreen = IFScreen::GetCurScreen(GuiManager::mCurViewport);
        unsigned int uiName = pcName ? (unsigned int)PblHash(pcName) : 0;
        (void)uiName;
        pScreen->Visible(true);
        pScreen->Visible(false);
        IFScreen::SetCurScreen(GuiManager::mCurViewport, 0);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584b50
int ScriptCB_IFObj_GetCPointer(lua_State* L)
{
    if (!pCurCreateObject)
    {
        return 0;
    }
    (void)ensure(RedInterfaceElement::sLuaHandles.Insert(pCurCreateObject));
    lua_pushlightuserdata(LuaHelper::mState, pCurCreateObject);
    return 1;
}

// FUNCTION: SWBF2 0x00584b70
int ScriptCB_IFObj_SetScreenPosition(lua_State* L)
{
    RedScreenGroupElement* pGroup;
    int iArg;
    if (!Util_GetRedScreenGroupElement(2, pGroup, iArg, true))
    {
        return 0;
    }
    if (!pGroup)
    {
        return 0;
    }
    if (!pGroup->IsScreenGroup())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    float fX = LuaHelper::GetFloat(iArg);
    float fY = LuaHelper::GetFloat(iArg + 1);
    pGroup->SetScreenRelativePos(fX, fY);
    return 0;
}

// FUNCTION: SWBF2 0x00584c10
int ScriptCB_IFObj_SetUseSafezone(lua_State* L)
{
    RedScreenGroupElement* pGroup;
    int iArg;
    if (!Util_GetRedScreenGroupElement(1, pGroup, iArg, true))
    {
        return 0;
    }
    if (!pGroup || !pGroup->IsScreenGroup())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    float fUseSafezone = (float)luaL_checknumber(LuaHelper::mState, iArg);
    pGroup->SetUseSafezone(fUseSafezone >= 0.1f);
    return 0;
}

// FUNCTION: SWBF2 0x00584ca0
int ScriptCB_EndIFObj(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && pCurCreateObject)
    {
        if (lua_isstring(LuaHelper::mState, 1))
        {
            luaL_checklstring(LuaHelper::mState, 1, 0);
        }
        pCurCreateObject = 0;
        pCurCreateScreenGroup = 0;
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584d00
int ScriptCB_AddIFText(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        RedTextElement* pText = new RedTextElement(pcName);
        pText->Enable(true);
        pText->SetFont(::sDefaultFont);
        Util_AddToHierarchy(pText, pcName);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584dc0
int ScriptCB_AddIFFlashyText(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        FlashyTextElement* pFlashy = new FlashyTextElement(pcName);
        pFlashy->Enable(true);
        pFlashy->Init();
        Util_AddToHierarchy(pFlashy, pcName);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584e80
int ScriptCB_AddIFImage(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        RedBitmapElement* pBitmap = new RedBitmapElement(pcName);
        pBitmap->Enable(true);
        pBitmap->SetRect(0.0f, 0.0f, 100.0f, 100.0f);
        Util_AddToHierarchy(pBitmap, pcName);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585060
int ScriptCB_AddIFBorder(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        RedBorderElement* pBorder = new RedBorderElement(pcName);
        pBorder->Enable(true);
        pBorder->SetBorderRect(0.0f, 0.0f, 100.0f, 100.0f, 0.0f, 0.0f);
        Util_AddToHierarchy(pBorder, pcName);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585160
int ScriptCB_AddIFModel(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        Red3DModelElement* pModel = new Red3DModelElement(pcName);
        pModel->Enable(true);
        Util_AddToHierarchy(pModel, pcName);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585210
int ScriptCB_AddIFContainer(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        Util_CreateGroupInHierarchy(luaL_checklstring(LuaHelper::mState, 1, 0));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585260
int ScriptCB_SetIFScreen(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        GuiManager* pGui = GuiManager::Instance();
        if (pGui->IsPopupOpen())
        {
            ScriptCB_ClosePopup(0);
        }
        pGui->ChangeToScreen(pcName, false, false);
    }
    return 0;
}

// FUNCTION: SWBF2 0x005852e0
int ScriptCB_PushScreen(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        GuiManager* pGui = GuiManager::Instance();
        if (pGui->IsPopupOpen())
        {
            ScriptCB_ClosePopup(0);
        }
        pGui->PushScreen(pcName, -1, 0);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585360
int ScriptCB_PopScreen(lua_State* L)
{
    const char* pcName = 0;
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1))
    {
        pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
    }
    GuiManager::Instance()->PopScreen(pcName);
    return 0;
}

// FUNCTION: SWBF2 0x00585450
int ScriptCB_OpenPopup(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcPopup = luaL_checklstring(LuaHelper::mState, 1, 0);
        GuiManager::Instance()->OpenPopup(pcPopup);
    }
    return 0;
}

// FUNCTION: SWBF2 0x005854c0
int ScriptCB_ClosePopup(lua_State* L)
{
    GuiManager::Instance()->ClosePopup(false);
    return 0;
}

// FUNCTION: SWBF2 0x005854f0
int ScriptCB_IsPopupOpen(lua_State* L)
{
    lua_pushboolean(LuaHelper::mState, GuiManager::Instance()->IsPopupOpen());
    return 1;
}

static const unsigned int SHELL_STATE = 0x11e1fc01;

static bool sShellMovieMissingLogged;

static const char* ShellModMovie(const char* pcFile, char* pcOut, size_t uOut)
{
    const wchar_t* pcFolder = Mods::ShellFolder();
    const char* pcLvl = Mods::ShellLvlPath();
    if (GameState::GetState() != SHELL_STATE || !pcFolder || !pcLvl)
    {
        return 0;
    }
    const char* pcName = pcFile;
    for (const char* p = pcFile; *p; ++p)
    {
        if (*p == '\\' || *p == '/' || *p == ':')
        {
            pcName = p + 1;
        }
    }
    const char* pcLvlName = strrchr(pcLvl, '\\');
    if (!*pcName || *pcName == '.' || !pcLvlName)
    {
        return 0;
    }
    wchar_t acWide[MAX_PATH];
    if (_snwprintf_s(acWide, MAX_PATH, _TRUNCATE, L"%ls\\movies\\%hs", pcFolder, pcName) < 0)
    {
        return 0;
    }
    if (_waccess(acWide, 0) != 0)
    {
        if (!sShellMovieMissingLogged)
        {
            sShellMovieMissingLogged = true;
            LOG(LogLoad, Warning, "Shell mod movie missing: %ls", acWide);
        }
        return 0;
    }
    if (_snprintf_s(pcOut, uOut, _TRUNCATE, "..\\..\\%.*s\\movies\\%s", (int)(pcLvlName - pcLvl), pcLvl, pcName) < 0 ||
        strlen("data\\_lvl_pc\\") + strlen(pcOut) >= (size_t)GameMovie::kFullNameChars)
    {
        return 0;
    }
    return pcOut;
}

// FUNCTION: SWBF2 0x00585560
int ScriptCB_OpenMovie(lua_State* L)
{
    const char* pcSecond = luaL_checklstring(LuaHelper::mState, 2, 0);
    const char* pcFirst = luaL_checklstring(LuaHelper::mState, 1, 0);
    char acModMovie[MAX_PATH];
    const char* pcModMovie = ShellModMovie(pcFirst, acModMovie, sizeof(acModMovie));
    GameMovie::Open(pcModMovie ? pcModMovie : pcFirst, pcSecond, GameMemory::RunTimeHeap, GameMemory::RunTimeHeap);
    return 0;
}

// FUNCTION: SWBF2 0x005855a0
int ScriptCB_CloseMovie(lua_State* L)
{
    GameMovie::Close();
    return 0;
}

// FUNCTION: SWBF2 0x005855b0
int ScriptCB_PlayMovie(lua_State* L)
{
    const char* pcAtEnd = strlen(luaL_checklstring(LuaHelper::mState, 3, 0))
                              ? luaL_checklstring(LuaHelper::mState, 3, 0)
                              : 0;
    float fFlag = (float)luaL_checknumber(LuaHelper::mState, 2);
    const float fScale = RedInterfaceScreen::GetLayoutScale();
    const float fLeft =
        RedInterfaceScreen::GetLayoutLeftRelative() * (float)RedInterfaceScreen::GetScreenWidth();
    GameMovie::Play(luaL_checklstring(LuaHelper::mState, 1, 0), pcAtEnd,
                    (int)(fLeft + (float)LuaHelper::GetInt(4) * fScale),
                    (int)((float)LuaHelper::GetInt(5) * fScale),
                    (int)((float)LuaHelper::GetInt(6) * fScale),
                    (int)((float)LuaHelper::GetInt(7) * fScale),
                    (int)fFlag > 0);
    return 0;
}

static bool sMoviePlayingLastFrame;

// FUNCTION: SWBF2 0x005856a0
int ScriptCB_IsMoviePlaying(lua_State* L)
{
    bool bPlaying = GameMovie::IsPlaying();
    if (GameState::GetState() != 0x11e1fc01 /* "shell" */)
    {
        if (bPlaying || sMoviePlayingLastFrame)
        {
            FLRenderer::EnableCursor(!bPlaying);
            sMoviePlayingLastFrame = bPlaying;
        }
    }
    lua_pushboolean(LuaHelper::mState, bPlaying);
    return 1;
}

// FUNCTION: SWBF2 0x005856f0
int ScriptCB_AreMoviePropertiesPlaying(lua_State* L)
{
    lua_pushboolean(LuaHelper::mState, GameMovie::PropertiesPlaying(luaL_checklstring(LuaHelper::mState, 1, 0), false));
    return 1;
}

// FUNCTION: SWBF2 0x00585740
int ScriptCB_SetMovieAudioBus(lua_State* L)
{
    GameMovie::SetAudioBus(luaL_checklstring(LuaHelper::mState, 1, 0));
    return 0;
}

// FUNCTION: SWBF2 0x00585860
int ScriptCB_GetScreenInfo(lua_State* L)
{
    LuaHelper::GetTop();
    LuaHelper::PushFloat(RedInterfaceScreen::GetLayoutWidth());
    LuaHelper::PushFloat(RedInterfaceScreen::GetLayoutHeight());
    LuaHelper::PushFloat(RedInterfaceScreen::GetScreenBottomV());
    LuaHelper::PushFloat(RedInterfaceScreen::GetLayoutAspectCorrection());
    LuaHelper::PushFloat(RedInterfaceScreen::ScreenToLayout((float)RedInterfaceScreen::GetScreenWidth()));
    return 5;
}

// FUNCTION: SWBF2 0x00585920
int ScriptCB_GetSafeScreenInfo(lua_State* L)
{
    LuaHelper::GetTop();
    LuaHelper::PushFloat(RedInterfaceScreen::ScreenToLayout(
        (float)RedInterfaceScreen::GetScreenWidth() * RedInterfaceScreen::GetScreenSafeAreaWidth()));
    LuaHelper::PushFloat(RedInterfaceScreen::ScreenToLayout(
        (float)RedInterfaceScreen::GetScreenHeight() * RedInterfaceScreen::GetScreenSafeAreaHeight()));
    LuaHelper::PushFloat(1.0f);
    return 3;
}

// FUNCTION: SWBF2 0x005859d0
int ScriptCB_IsErrorBoxOpen(lua_State* L)
{
    lua_pushboolean(LuaHelper::mState, GuiManager::Instance()->IsErrorOpen());
    return 1;
}

static ePROCESSEDINPUT_TYPE sKeyboardCmdsPerMode[5][43] =
{
    {
        ePROCESSEDINPUT_primaryFireButtonDown,
        ePROCESSEDINPUT_primaryNextButtonPressed,
        ePROCESSEDINPUT_secondaryFireButtonDown,
        ePROCESSEDINPUT_secondaryNextButtonPressed,
        ePROCESSEDINPUT_lockTargetButtonPressed,
        ePROCESSEDINPUT_sprintButtonDown,
        ePROCESSEDINPUT_jumpButtonDown,
        ePROCESSEDINPUT_crouchButtonDown,
        ePROCESSEDINPUT_TakeScreenshot,
        ePROCESSEDINPUT_zoomButtonDown,
        ePROCESSEDINPUT_viewButtonDown,
        ePROCESSEDINPUT_reloadButtonDown,
        ePROCESSEDINPUT_useButtonPressed,
        ePROCESSEDINPUT_STRAFE_AXIS,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_MOVE_AXIS,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_TURN_AXIS,
        ePROCESSEDINPUT_PITCH_AXIS,
        ePROCESSEDINPUT_STRAFE_POS,
        ePROCESSEDINPUT_STRAFE_NEG,
        ePROCESSEDINPUT_MOVE_POS,
        ePROCESSEDINPUT_MOVE_NEG,
        ePROCESSEDINPUT_TURN_POS,
        ePROCESSEDINPUT_TURN_NEG,
        ePROCESSEDINPUT_PITCH_POS,
        ePROCESSEDINPUT_PITCH_NEG,
        ePROCESSEDINPUT_acceptHeroPressed,
        ePROCESSEDINPUT_declineHeroPressed,
        ePROCESSEDINPUT_playerList,
        ePROCESSEDINPUT_chat,
        ePROCESSEDINPUT_friendChat,
        ePROCESSEDINPUT_squadCommandButtonPressed,
        ePROCESSEDINPUT_Comm_Chat_0,
        ePROCESSEDINPUT_Comm_Chat_1,
        ePROCESSEDINPUT_Comm_Chat_2,
        ePROCESSEDINPUT_Comm_Chat_3,
        ePROCESSEDINPUT_Comm_Chat_4,
        ePROCESSEDINPUT_Comm_Chat_5,
        ePROCESSEDINPUT_Comm_Chat_6,
        ePROCESSEDINPUT_Comm_Chat_7,
        ePROCESSEDINPUT_Map,
        ePROCESSEDINPUT_MAX,
    },
    {
        ePROCESSEDINPUT_primaryFireButtonDown,
        ePROCESSEDINPUT_secondaryFireButtonDown,
        ePROCESSEDINPUT_lockTargetButtonPressed,
        ePROCESSEDINPUT_sprintButtonDown,
        ePROCESSEDINPUT_jumpButtonDown,
        ePROCESSEDINPUT_crouchButtonDown,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_zoomButtonDown,
        ePROCESSEDINPUT_viewButtonDown,
        ePROCESSEDINPUT_reloadButtonDown,
        ePROCESSEDINPUT_useButtonPressed,
        ePROCESSEDINPUT_primaryNextButtonPressed,
        ePROCESSEDINPUT_primaryPrevButtonPressed,
        ePROCESSEDINPUT_STRAFE_AXIS,
        ePROCESSEDINPUT_MOVE_AXIS,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_TURN_AXIS,
        ePROCESSEDINPUT_PITCH_AXIS,
        ePROCESSEDINPUT_STRAFE_POS,
        ePROCESSEDINPUT_STRAFE_NEG,
        ePROCESSEDINPUT_MOVE_POS,
        ePROCESSEDINPUT_MOVE_NEG,
        ePROCESSEDINPUT_TURN_POS,
        ePROCESSEDINPUT_TURN_NEG,
        ePROCESSEDINPUT_PITCH_POS,
        ePROCESSEDINPUT_PITCH_NEG,
        ePROCESSEDINPUT_acceptHeroPressed,
        ePROCESSEDINPUT_declineHeroPressed,
        ePROCESSEDINPUT_playerList,
        ePROCESSEDINPUT_chat,
        ePROCESSEDINPUT_friendChat,
        ePROCESSEDINPUT_squadCommandButtonPressed,
        ePROCESSEDINPUT_Comm_Chat_0,
        ePROCESSEDINPUT_Comm_Chat_1,
        ePROCESSEDINPUT_Comm_Chat_2,
        ePROCESSEDINPUT_Comm_Chat_3,
        ePROCESSEDINPUT_Comm_Chat_4,
        ePROCESSEDINPUT_Comm_Chat_5,
        ePROCESSEDINPUT_Comm_Chat_6,
        ePROCESSEDINPUT_Comm_Chat_7,
        ePROCESSEDINPUT_Map,
        ePROCESSEDINPUT_MAX,
    },
    {
        ePROCESSEDINPUT_primaryFireButtonDown,
        ePROCESSEDINPUT_secondaryFireButtonDown,
        ePROCESSEDINPUT_lockTargetButtonPressed,
        ePROCESSEDINPUT_sprintButtonDown,
        ePROCESSEDINPUT_jumpButtonDown,
        ePROCESSEDINPUT_crouchButtonDown,
        ePROCESSEDINPUT_TakeScreenshot,
        ePROCESSEDINPUT_zoomButtonDown,
        ePROCESSEDINPUT_viewButtonDown,
        ePROCESSEDINPUT_reloadButtonDown,
        ePROCESSEDINPUT_useButtonPressed,
        ePROCESSEDINPUT_primaryNextButtonPressed,
        ePROCESSEDINPUT_primaryPrevButtonPressed,
        ePROCESSEDINPUT_STRAFE_AXIS,
        ePROCESSEDINPUT_MOVE_AXIS,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_TURN_AXIS,
        ePROCESSEDINPUT_PITCH_AXIS,
        ePROCESSEDINPUT_STRAFE_POS,
        ePROCESSEDINPUT_STRAFE_NEG,
        ePROCESSEDINPUT_MOVE_POS,
        ePROCESSEDINPUT_MOVE_NEG,
        ePROCESSEDINPUT_TURN_POS,
        ePROCESSEDINPUT_TURN_NEG,
        ePROCESSEDINPUT_PITCH_POS,
        ePROCESSEDINPUT_PITCH_NEG,
        ePROCESSEDINPUT_acceptHeroPressed,
        ePROCESSEDINPUT_declineHeroPressed,
        ePROCESSEDINPUT_playerList,
        ePROCESSEDINPUT_chat,
        ePROCESSEDINPUT_friendChat,
        ePROCESSEDINPUT_squadCommandButtonPressed,
        ePROCESSEDINPUT_Comm_Chat_0,
        ePROCESSEDINPUT_Comm_Chat_1,
        ePROCESSEDINPUT_Comm_Chat_2,
        ePROCESSEDINPUT_Comm_Chat_3,
        ePROCESSEDINPUT_Comm_Chat_4,
        ePROCESSEDINPUT_Comm_Chat_5,
        ePROCESSEDINPUT_Comm_Chat_6,
        ePROCESSEDINPUT_Comm_Chat_7,
        ePROCESSEDINPUT_Map,
        ePROCESSEDINPUT_MAX,
    },
    {
        ePROCESSEDINPUT_primaryFireButtonDown,
        ePROCESSEDINPUT_secondaryFireButtonDown,
        ePROCESSEDINPUT_reloadButtonDown,
        ePROCESSEDINPUT_secondaryNextButtonPressed,
        ePROCESSEDINPUT_lockTargetButtonPressed,
        ePROCESSEDINPUT_sprintButtonDown,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_jumpButtonDown,
        ePROCESSEDINPUT_crouchButtonDown,
        ePROCESSEDINPUT_TakeScreenshot,
        ePROCESSEDINPUT_useButtonPressed,
        ePROCESSEDINPUT_STRAFE_AXIS,
        ePROCESSEDINPUT_MOVE_AXIS,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_TURN_AXIS,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_PITCH_AXIS,
        ePROCESSEDINPUT_STRAFE_POS,
        ePROCESSEDINPUT_STRAFE_NEG,
        ePROCESSEDINPUT_MOVE_POS,
        ePROCESSEDINPUT_MOVE_NEG,
        ePROCESSEDINPUT_TURN_POS,
        ePROCESSEDINPUT_TURN_NEG,
        ePROCESSEDINPUT_PITCH_POS,
        ePROCESSEDINPUT_PITCH_NEG,
        ePROCESSEDINPUT_acceptHeroPressed,
        ePROCESSEDINPUT_declineHeroPressed,
        ePROCESSEDINPUT_playerList,
        ePROCESSEDINPUT_chat,
        ePROCESSEDINPUT_friendChat,
        ePROCESSEDINPUT_squadCommandButtonPressed,
        ePROCESSEDINPUT_Comm_Chat_0,
        ePROCESSEDINPUT_Comm_Chat_1,
        ePROCESSEDINPUT_Comm_Chat_2,
        ePROCESSEDINPUT_Comm_Chat_3,
        ePROCESSEDINPUT_Comm_Chat_4,
        ePROCESSEDINPUT_Comm_Chat_5,
        ePROCESSEDINPUT_Comm_Chat_6,
        ePROCESSEDINPUT_Comm_Chat_7,
        ePROCESSEDINPUT_Map,
        ePROCESSEDINPUT_MAX,
    },
    {
        ePROCESSEDINPUT_primaryFireButtonDown,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_lockTargetButtonPressed,
        ePROCESSEDINPUT_zoomButtonDown,
        ePROCESSEDINPUT_MOVE_AXIS,
        ePROCESSEDINPUT_MOVE_POS,
        ePROCESSEDINPUT_MOVE_NEG,
        ePROCESSEDINPUT_useButtonPressed,
        ePROCESSEDINPUT_primaryNextButtonPressed,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_primaryPrevButtonPressed,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_TURN_AXIS,
        ePROCESSEDINPUT_PITCH_AXIS,
        ePROCESSEDINPUT_TURN_POS,
        ePROCESSEDINPUT_TURN_NEG,
        ePROCESSEDINPUT_PITCH_POS,
        ePROCESSEDINPUT_PITCH_NEG,
        ePROCESSEDINPUT_acceptHeroPressed,
        ePROCESSEDINPUT_declineHeroPressed,
        ePROCESSEDINPUT_playerList,
        ePROCESSEDINPUT_chat,
        ePROCESSEDINPUT_friendChat,
        ePROCESSEDINPUT_squadCommandButtonPressed,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_Comm_Chat_0,
        ePROCESSEDINPUT_Comm_Chat_1,
        ePROCESSEDINPUT_Comm_Chat_2,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_NONE,
        ePROCESSEDINPUT_Comm_Chat_3,
        ePROCESSEDINPUT_Comm_Chat_4,
        ePROCESSEDINPUT_Comm_Chat_5,
        ePROCESSEDINPUT_Comm_Chat_6,
        ePROCESSEDINPUT_Comm_Chat_7,
        ePROCESSEDINPUT_Map,
        ePROCESSEDINPUT_MAX,
    },
};

static unsigned int sIndexToButtonName[76] =
{
    0xe7f720c1u /* "ifs.controls.btn0" */, 0xe6f71f2eu /* "ifs.controls.btn1" */, 0xe5f71d9bu /* "ifs.controls.btn2" */, 0xe4f71c08u /* "ifs.controls.btn3" */,
    0xebf7270du /* "ifs.controls.btn4" */, 0xeaf7257au /* "ifs.controls.btn5" */, 0xe9f723e7u /* "ifs.controls.btn6" */, 0xe8f72254u /* "ifs.controls.btn7" */,
    0xdff71429u /* "ifs.controls.btn8" */, 0xdef71296u /* "ifs.controls.btn9" */, 0xb505fc3au /* "ifs.controls.btn10" */, 0xb605fdcdu /* "ifs.controls.btn11" */,
    0xb305f914u /* "ifs.controls.btn12" */, 0xb405faa7u /* "ifs.controls.btn13" */, 0xb105f5eeu /* "ifs.controls.btn14" */, 0xb205f781u /* "ifs.controls.btn15" */,
    0xaf05f2c8u /* "ifs.controls.btn16" */, 0xb005f45bu /* "ifs.controls.btn17" */, 0xad05efa2u /* "ifs.controls.btn18" */, 0xae05f135u /* "ifs.controls.btn19" */,
    0xaf03b431u /* "ifs.controls.btn20" */, 0xae03b29eu /* "ifs.controls.btn21" */, 0xad03b10bu /* "ifs.controls.btn22" */, 0xac03af78u /* "ifs.controls.btn23" */,
    0xb303ba7du /* "ifs.controls.btn24" */, 0xb203b8eau /* "ifs.controls.btn25" */, 0xb103b757u /* "ifs.controls.btn26" */, 0xb003b5c4u /* "ifs.controls.btn27" */,
    0xa703a799u /* "ifs.controls.btn28" */, 0xa603a606u /* "ifs.controls.btn29" */, 0xa9016c28u /* "ifs.controls.btn30" */, 0xaa016dbbu /* "ifs.controls.btn31" */,
    0xb186059fu /* "ifs.controls.pov0up" */, 0xbe97c2e0u /* "ifs.controls.pov0right" */, 0xf454413au /* "ifs.controls.pov0down" */, 0xcd39a9efu /* "ifs.controls.pov0left" */,
    0x14053ad0u /* "ifs.controls.pov1up" */, 0x74c623f5u /* "ifs.controls.pov1right" */, 0x88e98c65u /* "ifs.controls.pov1down" */, 0xd20096c0u /* "ifs.controls.pov1left" */,
    0xe4921c01u /* "ifs.controls.pov2up" */, 0xac4516e6u /* "ifs.controls.pov2right" */, 0x82045768u /* "ifs.controls.pov2down" */, 0x8d72f1adu /* "ifs.controls.pov2left" */,
    0x5724f21au /* "ifs.controls.pov3up" */, 0x3aec917bu /* "ifs.controls.pov3right" */, 0xd70e04dbu /* "ifs.controls.pov3down" */, 0xe7af60c6u /* "ifs.controls.pov3left" */,
    0x9deab321u /* "ifs.controls.joyaxisx+" */, 0x9feab647u /* "ifs.controls.joyaxisx-" */, 0x7decbf58u /* "ifs.controls.joyaxisy+" */, 0x83ecc8cau /* "ifs.controls.joyaxisy-" */,
    0xa5ef3ce7u /* "ifs.controls.joyaxisz+" */, 0xa3ef39c1u /* "ifs.controls.joyaxisz-" */, 0x6412664bu /* "ifs.controls.joyaxisrx+" */, 0x6a126fbdu /* "ifs.controls.joyaxisrx-" */,
    0x8c14e3dau /* "ifs.controls.joyaxisry+" */, 0x8614da68u /* "ifs.controls.joyaxisry-" */, 0x0c0d5e95u /* "ifs.controls.joyaxisrz+" */, 0x060d5523u /* "ifs.controls.joyaxisrz-" */,
    0x66c23ee9u /* "ifs.controls.joyslider0+" */, 0x68c2420fu /* "ifs.controls.joyslider0-" */, 0xc6c514a0u /* "ifs.controls.joyslider1+" */, 0xccc51e12u /* "ifs.controls.joyslider1-" */,
    0xad968f70u /* "ifs.controls.mousex" */, 0xae969103u /* "ifs.controls.mousey" */, 0xe4b75d5cu /* "ifs.controls.mbtn0" */, 0xe5b75eefu /* "ifs.controls.mbtn1" */,
    0xe6b76082u /* "ifs.controls.mbtn2" */, 0xe7b76215u /* "ifs.controls.mbtn3" */, 0xe0b75710u /* "ifs.controls.mbtn4" */, 0xe1b758a3u /* "ifs.controls.mbtn5" */,
    0xe2b75a36u /* "ifs.controls.mbtn6" */, 0xe3b75bc9u /* "ifs.controls.mbtn7" */, 0x414699eeu /* "ifs.controls.mwheelup" */, 0x2d715b79u /* "ifs.controls.mwheeldn" */,
};

// FUNCTION: SWBF2 0x00587330
int ScriptCB_GetKeyBoardCmds(lua_State* L)
{
    lua_newtable(LuaHelper::mState);

    unsigned short usColon[16];
    unsigned short usNum[16];
    unsigned short usComma[16];
    unsigned short usHash[16];
    unsigned short usButton[256];
    unsigned short usAction[256];
    unsigned short usKeys[256];
    unsigned short usKey[256];

    usColon[0] = ':';
    usColon[1] = ' ';
    usColon[2] = 0;
    usComma[0] = ',';
    usComma[1] = ' ';
    usComma[2] = 0;
    usHash[0] = '#';
    usHash[1] = 0;

    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    RawControllerInputs* pJoystick = FLInputManager::s_instance.GetPlayerJoystick(0);
    int iMode = pJoystick->GetInputMode();
    int iIndex = 1;

    for (int i = 0; i < 43; ++i)
    {
        memset(usAction, 0, sizeof(usAction));
        memset(usKey, 0, sizeof(usKey));
        memset(usKeys, 0, sizeof(usKeys));
        char acKeys[256] = { 0 };

        int iAction = sKeyboardCmdsPerMode[iMode][i];
        if (iAction == ePROCESSEDINPUT_NONE || iAction == ePROCESSEDINPUT_MAX)
        {
            continue;
        }

        RedLocalizeDB::GetLocalizedString(usAction, sizeof(usAction) / sizeof(usAction[0]), GetActionName(iAction, iMode));
        PblUnicode::ustrlcat(usAction, usColon, 256);

        for (int j = 0; j < 2; ++j)
        {
            char acKey[128] = { 0 };
            unsigned short usRaw = pProfile->mGameOptions.mKeyboardBindings[iMode][iAction].mKey[j];
            if (!usRaw)
            {
                continue;
            }

            if (usRaw > 0xFF)
            {
                RedLocalizeDB::GetLocalizedString(usButton, sizeof(usButton) / sizeof(usButton[0]),
                                                  GetButtonName(ActionKeyToRawInput(usRaw)));
                const unsigned char* pucMods = (const unsigned char*)&pProfile->mGameOptions.mKeyboardBindings[iMode][iAction].mKey[2];
                unsigned char ucMod = pucMods[j];
                if (ucMod)
                {
                    PblUnicode::ustrlcpy(usKey, usHash, 256);
                    usNum[0] = (unsigned short)(ucMod + '1');
                    usNum[1] = ' ';
                    usNum[2] = 0;
                    PblUnicode::ustrlcat(usKey, usNum, 256);
                    PblUnicode::ustrlcat(usKey, usButton, 256);
                }
                else
                {
                    PblUnicode::ustrlcpy(usKey, usButton, 256);
                }
            }
            else
            {
                pJoystick->GetKeyboard()->pcGetKeyName((unsigned char)pProfile->mGameOptions.mKeyboardBindings[iMode][iAction].mKey[j], usKey, 256);
                _wcsupr((wchar_t*)usKey);
            }

            if (PblUnicode::ustrlen(usKeys))
            {
                PblUnicode::ustrlcat(usKeys, usComma, 256);
            }
            strlcat(acKeys, acKey, 256);
            PblUnicode::ustrlcat(usKeys, usKey, 256);
        }

        if (!usKeys[0])
        {

            RedLocalizeDB::GetLocalizedString(usKey, sizeof(usKey) / sizeof(usKey[0]), 0x6054a42du /* "ifs.controls.General.None" */);
            PblUnicode::ustrlcat(usKeys, usKey, 256);
        }

        lua_newtable(LuaHelper::mState);
        LuaHelper::TableWriteVal("actionStr", usAction);
        memset(usAction, 0, sizeof(usAction));
        _strupr(acKeys);
        LuaHelper::TableWriteVal("keyStr", usKeys);
        lua_rawseti(LuaHelper::mState, -2, iIndex);
        ++iIndex;
    }

    lua_pushstring(LuaHelper::mState, "ifs_opt_pckeyboard_listbox_contents");
    lua_insert(LuaHelper::mState, -2);
    lua_settable(LuaHelper::mState, LUA_GLOBALSINDEX);
    DoPeriodicLuaGC(false);
    return 0;
}

// FUNCTION: SWBF2 0x005876e0
unsigned int GetButtonName(int iButton)
{
    if (iButton >= 0 && iButton < 76)
    {
        return sIndexToButtonName[iButton];
    }
    return 0;
}

// FUNCTION: SWBF2 0x005876f0
unsigned int GetActionName(int iAction, int iMode)
{
    switch (iAction)
    {
    case ePROCESSEDINPUT_primaryFireButtonDown:
        switch (iMode)
        {
        case 3:
            return 0xce22c384u /* "ifs.controls.LightsaberAttack" */;
        case 4:
            return 0x4813f4c9u /* "ifs.controls.Attack" */;
        default:
            return 0x21ecf289u /* "ifs.controls.primaryfire" */;
        }
    case ePROCESSEDINPUT_secondaryFireButtonDown:
        return iMode != 3 ? 0x95067ca9u /* "ifs.controls.secondaryfire" */ : 0x47d420e9u /* "ifs.controls.LightsaberBlock" */;
    case ePROCESSEDINPUT_jumpButtonDown:
        switch (iMode)
        {
        case 2:
            return 0xd97027fdu /* "ifs.controls.General.Land_Takeoff" */;
        case 3:
            return 0x5fb1e4fcu /* "ifs.controls.ForceJump" */;
        default:
            return 0xa9f6dc69u /* "ifs.controls.Jump" */;
        }
    case ePROCESSEDINPUT_sprintButtonDown:
        if (iMode > 0)
        {
            if (iMode > 2)
            {
                if (iMode == 3)
                {
                    return 0xeb047957u /* "ifs.controls.JediSprint" */;
                }
            }
            else
            {
                return 0x9468cb58u /* "ifs.controls.boost" */;
            }
        }
        return 0x7efc5a41u /* "ifs.controls.sprint" */;
    case ePROCESSEDINPUT_crouchButtonDown:
        switch (iMode)
        {
        case 1:
            return 0xbdb6f1f3u /* "ifs.controls.DroidekaDeploy" */;
        case 2:
            return 0xc34823b0u /* "ifs.controls.trick" */;
        default:
            return 0x4f860e97u /* "ifs.controls.Crouch" */;
        }
    case ePROCESSEDINPUT_zoomButtonDown:
        switch (iMode)
        {
        case 2:
            return 0xfce0ab1du /* "ifs.controls.RollLock" */;
        default:
            return 0x01808c66u;
        }
    case ePROCESSEDINPUT_viewButtonDown:
        switch (iMode)
        {
        case 1:
            return 0x494c4741u /* "ifs.controls.DroidekaView" */;
        default:
            return 0x04c5f38cu /* "ifs.controls.view" */;
        }
    case ePROCESSEDINPUT_reloadButtonDown:
        return iMode != 3 ? 0x05f51058u /* "ifs.controls.Reload" */ : 0xd05bcadcu /* "ifs.controls.UseForcePower" */;
    case ePROCESSEDINPUT_useButtonPressed:
        switch (iMode)
        {
        case 1:
            return 0x96520d93u /* "ifs.controls.ExitVehicle" */;
        case 2:
            return 0x36cda1c2u /* "ifs.controls.ExitStarfighter" */;
        case 4:
            return 0xbb01e263u /* "ifs.controls.ExitTurret" */;
        default:
            return 0x58f98b3fu /* "ifs.controls.General.Enter" */;
        }
    case ePROCESSEDINPUT_lockTargetButtonPressed:   return 0x2968b3afu /* "ifs.controls.locktarget" */;
    case ePROCESSEDINPUT_STRAFE_AXIS:
        switch (iMode)
        {
        case 2:
            return 0x10241b37u /* "ifs.controls.RollAxis" */;
        default:
            return 0x72deaafau /* "ifs.controls.lraxis" */;
        }
    case ePROCESSEDINPUT_MOVE_AXIS:
        switch (iMode)
        {
        case 2:
            return 0x37c51c28u /* "ifs.controls.ThrottleAxis" */;
        case 4:
            return 0x72189cdbu /* "ifs.controls.zoomaxis" */;
        default:
            return 0x96139f99u /* "ifs.controls.udaxis" */;
        }
    case ePROCESSEDINPUT_TURN_AXIS:
        switch (iMode)
        {
        case 2:
            return 0x8928fdf3u /* "ifs.controls.TurnAxis" */;
        default:
            return 0xa2d9a4d1u /* "ifs.controls.looklraxis" */;
        }
    case ePROCESSEDINPUT_PITCH_AXIS:
        switch (iMode)
        {
        case 2:
            return 0x0378be5cu /* "ifs.controls.PitchAxis" */;
        default:
            return 0xca189fa6u /* "ifs.controls.lookudaxis" */;
        }
    case ePROCESSEDINPUT_primaryNextButtonPressed:
        return (iMode > 0 && (iMode <= 2 || iMode == 4)) ? 0x60f5b57fu /* "ifs.controls.NextPosition" */ : 0xcff83738u /* "ifs.controls.PrimaryNext" */;
    case ePROCESSEDINPUT_primaryPrevButtonPressed:
        return (iMode > 0 && (iMode <= 2 || iMode == 4)) ? 0xadf4d65fu /* "ifs.controls.PrevPosition" */ : 0x5de79e60u /* "ifs.controls.PrimaryPrev" */;
    case ePROCESSEDINPUT_secondaryNextButtonPressed:
        return iMode != 3 ? 0x4311c158u /* "ifs.controls.SecondaryNext" */ : 0xda9424a5u /* "ifs.controls.SwitchForcePower" */;
    case ePROCESSEDINPUT_secondaryPrevButtonPressed: return 0xba2edc80u /* "ifs.controls.SecondaryPrev" */;
    case ePROCESSEDINPUT_STRAFE_POS:
        switch (iMode)
        {
        case 2:
            return 0x6790dafcu /* "ifs.controls.RollCW" */;
        default:
            return 0x1b620c12u /* "ifs.controls.moveright" */;
        }
    case ePROCESSEDINPUT_STRAFE_NEG:
        switch (iMode)
        {
        case 2:
            return 0x83d7e5d5u /* "ifs.controls.RollCCW" */;
        default:
            return 0xd152a071u /* "ifs.controls.moveleft" */;
        }
    case ePROCESSEDINPUT_MOVE_POS:
        switch (iMode)
        {
        case 2:
            return 0x335b2dcbu /* "ifs.controls.ThrottleInc" */;
        case 4:
            return 0x88971f89u /* "ifs.controls.zoomin" */;
        default:
            return 0xdaadd13du /* "ifs.controls.moveforward" */;
        }
    case ePROCESSEDINPUT_MOVE_NEG:
        switch (iMode)
        {
        case 2:
            return 0xd381684fu /* "ifs.controls.ThrottleDec" */;
        case 4:
            return 0x77270a8au /* "ifs.controls.zoomout" */;
        default:
            return 0x92ebb24bu /* "ifs.controls.moveback" */;
        }
    case ePROCESSEDINPUT_TURN_POS:
        switch (iMode)
        {
        case 2:
            return 0xce820494u /* "ifs.controls.TurnRight" */;
        default:
            return 0x50a56d68u /* "ifs.controls.lookright" */;
        }
    case ePROCESSEDINPUT_TURN_NEG:
        switch (iMode)
        {
        case 2:
            return 0x7ac3d78bu /* "ifs.controls.TurnLeft" */;
        default:
            return 0x05718b77u /* "ifs.controls.lookleft" */;
        }
    case ePROCESSEDINPUT_PITCH_POS:
        switch (iMode)
        {
        case 2:
            return 0xbd3f9428u /* "ifs.controls.PitchUp" */;
        default:
            return 0xaf1aa3f7u /* "ifs.controls.lookup" */;
        }
    case ePROCESSEDINPUT_PITCH_NEG:
        switch (iMode)
        {
        case 2:
            return 0xf032a54eu /* "ifs.controls.PitchDwn" */;
        default:
            return 0x7ded0392u /* "ifs.controls.lookdown" */;
        }
    case ePROCESSEDINPUT_chat:           return 0xfd43d7cfu /* "ifs.controls.chat" */;
    case ePROCESSEDINPUT_friendChat:     return 0x4c1553e6u /* "ifs.controls.teamchat" */;
    case ePROCESSEDINPUT_playerList:     return 0x5625eba4u /* "ifs.controls.playerlist" */;
    case ePROCESSEDINPUT_Comm_Chat_0:    return 0x1b12d399u /* "ifs.controls.commchat0" */;
    case ePROCESSEDINPUT_Comm_Chat_1:    return 0x1a12d206u /* "ifs.controls.commchat1" */;
    case ePROCESSEDINPUT_Comm_Chat_2:    return 0x1912d073u /* "ifs.controls.commchat2" */;
    case ePROCESSEDINPUT_Comm_Chat_3:    return 0x1812cee0u /* "ifs.controls.commchat3" */;
    case ePROCESSEDINPUT_Comm_Chat_4:    return 0x1f12d9e5u /* "ifs.controls.commchat4" */;
    case ePROCESSEDINPUT_Comm_Chat_5:    return 0x1e12d852u /* "ifs.controls.commchat5" */;
    case ePROCESSEDINPUT_Comm_Chat_6:    return 0x1d12d6bfu /* "ifs.controls.commchat6" */;
    case ePROCESSEDINPUT_Comm_Chat_7:    return 0x1c12d52cu /* "ifs.controls.commchat7" */;
    case ePROCESSEDINPUT_Map:            return 0xf5b9358du /* "ifs.controls.map" */;
    case ePROCESSEDINPUT_TakeScreenshot:
        switch (iMode)
        {
        case 2:
            return 0x502ce55du /* "ifs.controls.immelmann" */;
        default:
            return 0x98aef712u /* "ifs.controls.Roll" */;
        }
    case ePROCESSEDINPUT_squadCommandButtonPressed: return 0x510446aeu /* "ifs.controls.squadcom" */;
    case ePROCESSEDINPUT_acceptHeroPressed:         return 0x1f1d54b5u /* "ifs.controls.Accept" */;
    case ePROCESSEDINPUT_declineHeroPressed:        return 0xc22f1315u /* "ifs.controls.Decline" */;
    }
    return 0;
}

// FUNCTION: SWBF2 0x00588220
int ScriptCB_RemoveTexture(lua_State* L)
{
    RedTexture::Remove(PblHash(luaL_checklstring(LuaHelper::mState, 1, 0)));
    return 0;
}

// FUNCTION: SWBF2 0x00588280
void InitIFace()
{
    for (unsigned int i = 0; i < 150; ++i)
    {
        LuaHelper::Register(sIFaceCallbacks[i].pcName, sIFaceCallbacks[i].pfnCallback, 0);
    }
}

// FUNCTION: SWBF2 0x00583aa0
int ScriptCB_IFModel_SetModel(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true) && pElement->IsModel())
    {
        Red3DModelElementLite* pModel = (Red3DModelElementLite*)pElement;
        if (lua_type(LuaHelper::mState, iArg) == LUA_TLIGHTUSERDATA)
        {
            const RedModel* pRedModel = (const RedModel*)LuaHandleArg::Get(LuaHelper::mState, iArg);
            if (!RedModel::_HashTable.HasValue(pRedModel))
            {
                pRedModel = 0;
            }
            pModel->SetModel(pRedModel);
        }
        else if (lua_isstring(LuaHelper::mState, iArg))
        {
            pModel->SetModel(luaL_checkstring(LuaHelper::mState, iArg));
        }
        else if (lua_type(LuaHelper::mState, iArg) == LUA_TNIL)
        {
            pModel->SetModel((const RedModel*)0);
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x005824a0
int ScriptCB_IFText_SetIntercharacterSpacing(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if ((pElement->IsText() || pElement->IsFlashyText()) && lua_isnumber(LuaHelper::mState, iArg))
    {
        float fSpacing = (float)luaL_checknumber(LuaHelper::mState, iArg);
        ((RedTextElement*)pElement)->SetIntercharacterSpacing((int)fSpacing);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582520
int ScriptCB_IFText_GetIntercharacterSpacing(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, ((RedTextElement*)pElement)->m_iSpacing);
    return 1;
}

// FUNCTION: SWBF2 0x00582650
int ScriptCB_IFText_GetTextBox(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    unsigned int uiWidth, uiHeight;
    ((RedTextElement*)pElement)->GetTextBox(uiWidth, uiHeight);
    lua_pushnumber(LuaHelper::mState, (float)(int)uiWidth);
    lua_pushnumber(LuaHelper::mState, (float)(int)uiHeight);
    return 2;
}

// FUNCTION: SWBF2 0x005827c0
int ScriptCB_IFText_SetLeading(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    if (lua_isnumber(LuaHelper::mState, iArg))
    {
        ((RedTextElement*)pElement)->m_leading =
            (short)(int)luaL_checknumber(LuaHelper::mState, iArg);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00582840
int ScriptCB_IFText_GetLeading(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsText() && !pElement->IsFlashyText())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, ((RedTextElement*)pElement)->m_leading);
    return 1;
}

// FUNCTION: SWBF2 0x00582ec0
int ScriptCB_IFImage_GetRect(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true)
        || !pElement || !pElement->IsBitmap())
    {
        return 0;
    }
    float fLeft, fTop, fRight, fBottom;
    ((RedBitmapElement*)pElement)->GetRect(fLeft, fTop, fRight, fBottom);
    lua_pushnumber(LuaHelper::mState, fLeft);
    lua_pushnumber(LuaHelper::mState, fTop);
    lua_pushnumber(LuaHelper::mState, fRight);
    lua_pushnumber(LuaHelper::mState, fBottom);
    return 4;
}

// FUNCTION: SWBF2 0x00583090
int ScriptCB_IFImage_GetTexCoords(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true)
        || !pElement || !pElement->IsBitmap())
    {
        return 0;
    }
    float fU0, fV0, fU1, fV1;
    ((RedBitmapElement*)pElement)->GetTexCoords(fU0, fV0, fU1, fV1);
    lua_pushnumber(LuaHelper::mState, fU0);
    lua_pushnumber(LuaHelper::mState, fV0);
    lua_pushnumber(LuaHelper::mState, fU1);
    lua_pushnumber(LuaHelper::mState, fV1);
    return 4;
}

// FUNCTION: SWBF2 0x00583280
int ScriptCB_IFMaskImage_SetMaskTexture(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (pElement->IsMaskedBitmap() && lua_isstring(LuaHelper::mState, iArg))
    {
        ((RedMaskedBitmapElement*)pElement)->SetMaskTexture(
            PblHash(luaL_checkstring(LuaHelper::mState, iArg)));
    }
    return 0;
}

// FUNCTION: SWBF2 0x00583300
int ScriptCB_IFMaskImage_SetMaskTexCoords(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(4, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsMaskedBitmap())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg + 2))
    {
        return 0;
    }
    if (!LuaHelper::IsNumber(iArg + 3))
    {
        return 0;
    }
    float fU0 = LuaHelper::GetFloat(iArg);
    float fV0 = LuaHelper::GetFloat(iArg + 1);
    float fU1 = LuaHelper::GetFloat(iArg + 2);
    float fV1 = LuaHelper::GetFloat(iArg + 3);
    ((RedBitmapElement*)pElement)->SetTexCoords(fU0, fV0, fU1, fV1, false);
    return 0;
}

// FUNCTION: SWBF2 0x00583400
int ScriptCB_IFMaskImage_GetMaskTexCoords(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true)
        || !pElement || !pElement->IsMaskedBitmap())
    {
        return 0;
    }
    float fU0, fU1, fV0, fV1;
    ((RedMaskedBitmapElement*)pElement)->GetMaskTexCoords(fU0, fU1, fV0, fV1);
    lua_pushnumber(LuaHelper::mState, fU0);
    lua_pushnumber(LuaHelper::mState, fU1);
    lua_pushnumber(LuaHelper::mState, fV0);
    lua_pushnumber(LuaHelper::mState, fV1);
    return 4;
}

// FUNCTION: SWBF2 0x00584230
int ScriptCB_IFModel_GetScale(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, ((Red3DModelElement*)pElement)->m_scale);
    return 1;
}

// FUNCTION: SWBF2 0x00584380
int ScriptCB_IFModel_GetRotation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement->IsModel())
    {
        return 0;
    }
    const PblQuaternion rRotation = ((Red3DModelElement*)pElement)->m_rotation;
    lua_pushnumber(LuaHelper::mState, rRotation._fS);
    lua_pushnumber(LuaHelper::mState, rRotation._fX);
    lua_pushnumber(LuaHelper::mState, rRotation._fY);
    lua_pushnumber(LuaHelper::mState, rRotation._fZ);
    return 4;
}

// FUNCTION: SWBF2 0x00584510
int ScriptCB_IFModel_GetTranslation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    PblVector3 rTranslation;
    rTranslation = ((Red3DModelElement*)pElement)->m_translation;
    lua_pushnumber(LuaHelper::mState, rTranslation.x);
    lua_pushnumber(LuaHelper::mState, rTranslation.y);
    lua_pushnumber(LuaHelper::mState, rTranslation.z);
    return 3;
}

// FUNCTION: SWBF2 0x00584630
int ScriptCB_IFModel_GetDepth(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, ((Red3DModelElementLite*)pElement)->GetDepth());
    return 1;
}

// FUNCTION: SWBF2 0x00584800
int ScriptCB_IFModel_SetAnimationLooping(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    float fLoop = (float)luaL_checknumber(LuaHelper::mState, iArg);
    ((Red3DModelElement*)pElement)->mAnimator->mLooping = (int)fLoop != 0;
    return 0;
}

// FUNCTION: SWBF2 0x00584780
int ScriptCB_IFModel_UpdateAnimation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    float fElapsed = (float)luaL_checknumber(LuaHelper::mState, iArg);
    ((Red3DModelElement*)pElement)->mAnimator->Update(fElapsed);
    return 0;
}

// FUNCTION: SWBF2 0x00584100
int ScriptCB_IFModel_AttachModel(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(2, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (lua_type(LuaHelper::mState, iArg) != LUA_TLIGHTUSERDATA)
    {
        return 0;
    }
    if (!lua_isstring(LuaHelper::mState, iArg + 1))
    {
        return 0;
    }
    RedInterfaceElement* pAttachedElement = Util_GetLuaElement(iArg);
    if (pAttachedElement && pAttachedElement->IsModel())
    {
        Red3DModelElement* pAttached = (Red3DModelElement*)pAttachedElement;
        Red3DModelElement* pModel = (Red3DModelElement*)pElement;
        const unsigned int uiHash = PblTEMPHash(luaL_checkstring(LuaHelper::mState, iArg + 1));
        pModel->AttachModel(pAttached, uiHash);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584a50
int ScriptCB_IsPAL(lua_State* L)
{
    lua_pushnumber(LuaHelper::mState, 0.0);
    return 1;
}

// FUNCTION: SWBF2 0x00586900
int ScriptCB_IsEnableLeaderBoard(lua_State* L)
{
    lua_pushboolean(LuaHelper::mState, 0);
    return 1;
}

// FUNCTION: SWBF2 0x00586610
int ScriptCB_LeaderBoardDownloadDone(lua_State* L)
{
    int iResult;
    switch (StatsManager::GetState())
    {
    case 0:
    case 6:
        iResult = -1;
        break;
    case 2:
        iResult = 1;
        break;
    default:
        iResult = 0;
        break;
    }
    lua_pushnumber(LuaHelper::mState, (float)iResult);
    return 1;
}

// FUNCTION: SWBF2 0x00586670
int ScriptCB_SetLeaderBoardID(lua_State* L)
{
    luaL_checknumber(LuaHelper::mState, 1);
    luaL_checknumber(LuaHelper::mState, 2);
    return 0;
}

// FUNCTION: SWBF2 0x005867a0
int ScriptCB_EnumerateLeaderBoardDone(lua_State* L)
{
    int iResult;
    switch (StatsManager::GetState())
    {
    case 0:
    case 6:
        iResult = -1;
        break;
    case 2:
        iResult = 1;
        break;
    default:
        iResult = 0;
        break;
    }
    lua_pushnumber(LuaHelper::mState, (float)iResult);
    return 1;
}

// FUNCTION: SWBF2 0x005882c0
int ScriptCB_SetInputRepeat(lua_State* L)
{
    GuiManager::SetInputRepeat(lua_toboolean(LuaHelper::mState, 1) != 0);
    return 0;
}

// FUNCTION: SWBF2 0x00585530
int ScriptCB_SetIgnoreInputs(lua_State* L)
{
    float fDelay = (float)luaL_checknumber(LuaHelper::mState, 1);
    GuiManager::sStartupDelay = (int)fDelay;
    return 0;
}

// FUNCTION: SWBF2 0x00585b10
int ScriptCB_GetErrorLevel(lua_State* L)
{
    lua_pushnumber(LuaHelper::mState, (float)(int)GuiManager::Instance()->mErrorLevel);
    return 1;
}

// FUNCTION: SWBF2 0x00588250
int ScriptCB_ShowLoadDisplay(lua_State* L)
{
    int iBegin = lua_toboolean(LuaHelper::mState, 1);
    LoadDisplay* pDisplay = LoadDisplay::sInstance;
    if (iBegin)
    {
        pDisplay->Begin();
    }
    else
    {
        pDisplay->End();
    }
    return 0;
}

// FUNCTION: SWBF2 0x00584a70
int ScriptCB_IsFileExist(lua_State* L)
{
    PblFile file;
    if (lua_gettop(LuaHelper::mState) != 1)
    {
        return 0;
    }
    if (lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checkstring(LuaHelper::mState, 1);
        char acFileName[256];
        LoadUtil::MakeFullName(pcName, LoadUtil::FILE_TYPE_NONE, acFileName, sizeof(acFileName), false);
        if (PblFile::Exists(acFileName))
        {
            lua_pushnumber(LuaHelper::mState, 1.0f);
        }
        else
        {
            lua_pushnumber(LuaHelper::mState, 0.0f);
        }
    }
    return 1;
}

// FUNCTION: SWBF2 0x005853d0
int ScriptCB_IsScreenInStack(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) != 1)
    {
        return 0;
    }
    if (!lua_isstring(LuaHelper::mState, 1))
    {
        return 0;
    }
    const char* pcScreen = luaL_checkstring(LuaHelper::mState, 1);
    lua_pushboolean(LuaHelper::mState, GuiManager::Instance()->IsScreenInStack(pcScreen));
    return 1;
}

// FUNCTION: SWBF2 0x00585760
int ScriptCB_IsPropertyPlayingNow(lua_State* L)
{
    const char* pcProperty = luaL_checkstring(LuaHelper::mState, 1);
    lua_pushboolean(LuaHelper::mState, GameMovie::PropertiesPlaying(pcProperty, true));
    return 1;
}

// FUNCTION: SWBF2 0x00585720
int ScriptCB_StopMovie(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    GameMovie::Stop();
    return 0;
}

// FUNCTION: SWBF2 0x00585ac0
int ScriptCB_CloseErrorBox(lua_State* L)
{
    bool bOk = lua_toboolean(LuaHelper::mState, 1) != 0;
    GuiManager* pGui = GuiManager::Instance();
    pGui->CloseError(bOk, false);
    NetSetup::HandleError(bOk);
    return 0;
}

// FUNCTION: SWBF2 0x00585a20
int ScriptCB_OpenErrorBox(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 2
        && lua_isnumber(LuaHelper::mState, 1)
        && lua_isstring(LuaHelper::mState, 2))
    {
        GuiManager::eErrorSeverity eSeverity = (GuiManager::eErrorSeverity)(int)(float)luaL_checknumber(LuaHelper::mState, 1);
        const unsigned short* pusMessage = LuaWideString::Check(LuaHelper::mState, 2);
        GuiManager::Instance()->OpenError(eSeverity,
            pusMessage, 0, fnErrorBoxOk);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00587cc0
void TableWriteColor(const char* pcName, const RedColorValue& color)
{
    lua_pushstring(LuaHelper::mState, pcName);
    lua_newtable(LuaHelper::mState);
    LuaHelper::TableWriteVal("red", color.r);
    LuaHelper::TableWriteVal("green", color.g);
    LuaHelper::TableWriteVal("blue", color.b);
    lua_rawset(LuaHelper::mState, -3);
}

// FUNCTION: SWBF2 0x00587d20
void TableWriteDirection(const char* pcName, const PblVector3& direction)
{
    lua_pushstring(LuaHelper::mState, "direction");
    lua_newtable(LuaHelper::mState);
    LuaHelper::TableWriteVal("x", direction.x);
    LuaHelper::TableWriteVal("y", direction.y);
    LuaHelper::TableWriteVal("z", direction.z);
    lua_rawset(LuaHelper::mState, -3);
}

// FUNCTION: SWBF2 0x00587a30
int ScriptCB_EnableCursor(lua_State* L)
{
    float fVisible = (float)luaL_checknumber(LuaHelper::mState, 1);
    FLRenderer::EnableCursor((int)fVisible != 0);
    return 0;
}

// FUNCTION: SWBF2 0x00586660
int ScriptCB_CancelLeaderBoardPlayerData(lua_State* L)
{
    StatsManager::Stop();
    return 0;
}

// FUNCTION: SWBF2 0x00583550
int ScriptCB_IFBorder_GetRect(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement || !pElement->IsBorderElement())
    {
        return 0;
    }
    float fLeft, fTop, fRight, fBottom, fBorderX, fBorderY;
    ((RedBorderElement*)pElement)->GetBorderRect(fLeft, fTop, fRight, fBottom, fBorderX, fBorderY);
    lua_pushnumber(LuaHelper::mState, fLeft);
    lua_pushnumber(LuaHelper::mState, fTop);
    lua_pushnumber(LuaHelper::mState, fRight);
    lua_pushnumber(LuaHelper::mState, fBottom);
    lua_pushnumber(LuaHelper::mState, fBorderX);
    lua_pushnumber(LuaHelper::mState, fBorderY);
    return 4;
}

// FUNCTION: SWBF2 0x005837e0
int ScriptCB_IFBorder_GetTexCoords(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(0, pElement, iArg, true) || !pElement || !pElement->IsBorderElement())
    {
        return 0;
    }
    float fU0, fV0, fU1, fV1, fBorderU, fBorderV;
    ((RedBorderElement*)pElement)->GetBorderTexCoords(fU0, fV0, fU1, fV1, fBorderU, fBorderV);
    lua_pushnumber(LuaHelper::mState, fU0);
    lua_pushnumber(LuaHelper::mState, fV0);
    lua_pushnumber(LuaHelper::mState, fU1);
    lua_pushnumber(LuaHelper::mState, fV1);
    lua_pushnumber(LuaHelper::mState, fBorderU);
    lua_pushnumber(LuaHelper::mState, fBorderV);
    return 4;
}

// FUNCTION: SWBF2 0x00583cf0
int ScriptCB_IFModel_SetAnimation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(2, pElement, iArg, true) && pElement->IsModel())
    {
        Red3DModelElement* pModel = (Red3DModelElement*)pElement;

        float fTransitionTime = 0.0f;
        if (lua_isnumber(LuaHelper::mState, iArg + 1))
        {
            fTransitionTime = (float)luaL_checknumber(LuaHelper::mState, iArg + 1);
        }

        if (lua_isstring(LuaHelper::mState, iArg))
        {
            const char* pcAnim = luaL_checklstring(LuaHelper::mState, iArg, 0);
            Red3DModelAnimator* pAnimator = GetNormalAnimator(pModel);
            pAnimator->SetAnimation(PblTEMPHash(pcAnim), fTransitionTime);
        }
        else if (lua_type(LuaHelper::mState, iArg) == LUA_TTABLE)
        {
            char acUpper[80];
            char acLower[80];
            lua_pushvalue(LuaHelper::mState, iArg);
            LuaHelper::TableReadVal("upper", acUpper, sizeof(acUpper), false);
            LuaHelper::TableReadVal("lower", acLower, sizeof(acLower), false);
            lua_settop(LuaHelper::mState, -2);
            IFaceSoldierAnimator* pAnimator = GetIFaceSoldierAnimator(pModel);
            pAnimator->SetUpperLowerAnimations(PblTEMPHash(acUpper), PblTEMPHash(acLower), fTransitionTime);
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00583e70
int ScriptCB_IFModel_QueueAnimation(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (Util_GetRedInterfaceElement(1, pElement, iArg, true) && pElement->IsModel())
    {
        Red3DModelElement* pModel = (Red3DModelElement*)pElement;

        if (lua_isstring(LuaHelper::mState, iArg))
        {
            pModel->QueueAnimation(PblTEMPHash(luaL_checklstring(LuaHelper::mState, iArg, 0)));
        }
        else if (lua_type(LuaHelper::mState, iArg) == LUA_TTABLE)
        {
            char acUpper[80];
            char acLower[80];
            lua_pushvalue(LuaHelper::mState, iArg);
            LuaHelper::TableReadVal("upper", acUpper, sizeof(acUpper), false);
            LuaHelper::TableReadVal("lower", acLower, sizeof(acLower), false);
            lua_settop(LuaHelper::mState, -2);
            IFaceSoldierAnimator* pAnimator = GetIFaceSoldierAnimator(pModel);
            pAnimator->QueueUpperLowerAnimations(PblTEMPHash(acUpper), PblTEMPHash(acLower));
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00583f90
int ScriptCB_IFModel_SetAnimationBanks(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, false))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }

    memset(sAnimationBankHashes, 0, sizeof(sAnimationBankHashes));
    int iNumArgs = lua_gettop(LuaHelper::mState);
    if (iArg < iNumArgs + 1)
    {
        int i = 0;
        unsigned int* pHash = sAnimationBankHashes;
        for (; iArg < iNumArgs + 1; ++iArg, ++i)
        {
            if (i >= 5)
            {
                return 0;
            }
            *pHash++ = PblHash(luaL_optlstring(LuaHelper::mState, iArg, "", 0));
        }
    }
    ((Red3DModelElement*)pElement)->SetAnimationBanks(sAnimationBankHashes);
    return 0;
}

// FUNCTION: SWBF2 0x00584080
int ScriptCB_IFModel_SetAnimationTime(lua_State* L)
{
    RedInterfaceElement* pElement;
    int iArg;
    if (!Util_GetRedInterfaceElement(1, pElement, iArg, true))
    {
        return 0;
    }
    if (!pElement->IsModel())
    {
        return 0;
    }
    if (!lua_isnumber(LuaHelper::mState, iArg))
    {
        return 0;
    }
    ((Red3DModelElement*)pElement)->SetAnimationTime((float)luaL_checknumber(LuaHelper::mState, iArg));
    return 0;
}

// FUNCTION: SWBF2 0x00584f70
int ScriptCB_AddIFMaskImage(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && !pCurCreateObject && lua_isstring(LuaHelper::mState, 1))
    {
        const char* pcName = luaL_checklstring(LuaHelper::mState, 1, 0);
        RedMaskedBitmapElement* pBitmap = new RedMaskedBitmapElement(pcName);
        pBitmap->Enable(true);
        pBitmap->SetRect(0.0f, 0.0f, 100.0f, 100.0f);
        Util_AddToHierarchy(pBitmap, pcName);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585790
int ScriptCB_PlayInGameMovie(lua_State* L)
{
    GameSoundEngine::StopAll();
    GameSoundEngine::Update(0.0001f);
    FLInputManager::s_instance.StopAllRumble();
    if (g_InGameMoviePlayerState)
    {
        g_InGameMovieQueue.Add(PblHash(luaL_checklstring(LuaHelper::mState, 2, 0)));
        return 0;
    }

    const char* pcFile;
    switch (RedLocalizeDB::GetLanguageID())
    {
    case eLANG_FRENCH: pcFile = "ingamefr.mvs"; break;
    case eLANG_GERMAN: pcFile = "ingamegr.mvs"; break;
    case eLANG_ENGLISH:
    case eLANG_SPANISH:
    case eLANG_ITALIAN:
    case eLANG_JAPANESE:
    case eLANG_UK: pcFile = "ingame.mvs"; break;
    default: pcFile = "ingame.mvs"; break;
    }
    StartInGameMoviePlay(pcFile, luaL_checklstring(LuaHelper::mState, 2, 0));
    return 0;
}

// FUNCTION: SWBF2 0x00585850
int ScriptCB_StopInGameMovie(lua_State* L)
{
    StopInGameMoviePlay();
    return 0;
}

// FUNCTION: SWBF2 0x00585b50
int ScriptCB_GetConsoleCmds(lua_State* L)
{
    lua_newtable(LuaHelper::mState);
    const RedCommandConsole::Group* pGroup = RedCommandConsole::FindGroup("debugmenu");
    if (pGroup)
    {
        int iIndex = 0;
        for (PblList<RedCommandConsole::Command>::Itor it(pGroup->GetCommandList()); it; ++it)
        {
            lua_newtable(LuaHelper::mState);
            LuaHelper::TableWriteVal("ShowStr", it->GetName());
            lua_rawseti(LuaHelper::mState, -2, ++iIndex);
        }
    }
    LuaHelper::SetGlobal("gConsoleCmdList");
    DoPeriodicLuaGC(false);
    return 0;
}

// FUNCTION: SWBF2 0x00585c00
int ScriptCB_DoConsoleCmd(lua_State* L)
{
    if (lua_gettop(LuaHelper::mState) == 1 && lua_isstring(LuaHelper::mState, 1) && !NetSetup::InNetGame())
    {
        const char* pcCmd = luaL_checklstring(LuaHelper::mState, 1, 0);
        char acLine[64];
        strlcpy(acLine, "debugmenu", 62);
        strlcat(acLine, ".", 62);
        strlcat(acLine, pcCmd, 62);
        RedCommandConsole::Process(RedConsole::Instance(), acLine);
    }
    return 0;
}

// FUNCTION: SWBF2 0x00585c90
void LeaderBoard_FilloutTableData(LeaderBoardStatsT& stats)
{
    char acBuffer[256];
    unsigned short usBuffer[256];

    const float fAccuracy = stats.shotsFired == 0 ? 0.0f : (float)stats.shotsHit / (float)stats.shotsFired;
    _snprintf(acBuffer, 256, "%d %%%%", (int)(fAccuracy * 100.0f));
    PblUnicode::ustrncnv(usBuffer, acBuffer, 256);
    LuaHelper::TableWriteVal("accuracy", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.criticalshots);
    LuaHelper::TableWriteVal("headShots", usBuffer);

    int iTime = stats.livingStreak;
    int iMinutes = iTime % 3600 / 60;
    _snprintf(acBuffer, 256, "%02d:%02d:%02d", iTime / 3600, iMinutes, iTime - iMinutes * 60);
    PblUnicode::ustrncnv(usBuffer, acBuffer, 256);
    LuaHelper::TableWriteVal("livingStreak", usBuffer);

    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.narrowEscapes);
    LuaHelper::TableWriteVal("narrowEscapes", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.kills);
    LuaHelper::TableWriteVal("kills", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.deaths);
    LuaHelper::TableWriteVal("deaths", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.captures);
    LuaHelper::TableWriteVal("captures", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.vehiclesDestroyed);
    LuaHelper::TableWriteVal("vehiclesDestroyed", usBuffer);

    __time64_t lastPlayed = stats.lastPlayed;
    const struct tm* pTime = _localtime64(&lastPlayed);
    if (pTime && lastPlayed > 0)
    {
        _snprintf(acBuffer, 256, "%04d-%02d-%02d %02d:%02d:%02d", pTime->tm_year + 1900, pTime->tm_mon + 1,
                  pTime->tm_mday, pTime->tm_hour, pTime->tm_min, pTime->tm_sec);
        PblUnicode::ustrncnv(usBuffer, acBuffer, 256);
        LuaHelper::TableWriteVal("lastGamePlayed", usBuffer);
    }

    iTime = stats.totalPlayingTime;
    iMinutes = iTime % 3600 / 60;
    _snprintf(acBuffer, 256, "%02d:%02d:%02d", iTime / 3600, iMinutes, iTime - iMinutes * 60);
    PblUnicode::ustrncnv(usBuffer, acBuffer, 256);
    LuaHelper::TableWriteVal("totalTimePlayed", usBuffer);

    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.wins);
    LuaHelper::TableWriteVal("wins", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.losses);
    LuaHelper::TableWriteVal("losses", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.tankBuster);
    LuaHelper::TableWriteVal("tankBuster", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.killingSpree);
    LuaHelper::TableWriteVal("killingSpree", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.camper);
    LuaHelper::TableWriteVal("camper", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.survivalist);
    LuaHelper::TableWriteVal("survivalist", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.traitor);
    LuaHelper::TableWriteVal("traitor", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.publicEnemy);
    LuaHelper::TableWriteVal("publicEnemy", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.meat);
    LuaHelper::TableWriteVal("meat", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.deadEye);
    LuaHelper::TableWriteVal("deadEye", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.pointman);
    LuaHelper::TableWriteVal("pointMan", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.points);
    LuaHelper::TableWriteVal("points", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.hero_points);
    LuaHelper::TableWriteVal("hero_points", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.game_start);
    LuaHelper::TableWriteVal("game_start", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.game_finish);
    LuaHelper::TableWriteVal("game_finish", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.game_rank);
    LuaHelper::TableWriteVal("game_rank", usBuffer);

    _snprintf(acBuffer, 256, "%I64d", stats.rating);
    PblUnicode::ustrncnv(usBuffer, acBuffer, 256);
    LuaHelper::TableWriteVal("experience", usBuffer);
    double dSkill = 0.0;
    if (stats.totalPlayingTime > 0)
    {
        dSkill = (double)stats.rating / (double)stats.totalPlayingTime;
    }
    _snprintf(acBuffer, 256, "%0.2f", dSkill);
    PblUnicode::ustrncnv(usBuffer, acBuffer, 256);
    LuaHelper::TableWriteVal("skill", usBuffer);

    if (RedLocalizeDB::Find(stats.favoriteClassHash, false))
    {
        LuaHelper::TableWriteVal("favoriteClass", RedLocalizeDB::Find(stats.favoriteClassHash, false));
    }
    if (RedLocalizeDB::Find(stats.favoriteVehicleHash, false))
    {
        LuaHelper::TableWriteVal("favoriteVehicle", RedLocalizeDB::Find(stats.favoriteVehicleHash, false));
    }
    if (RedLocalizeDB::Find(stats.favoriteWeaponHash, false))
    {
        LuaHelper::TableWriteVal("favoriteWeapon", RedLocalizeDB::Find(stats.favoriteWeaponHash, false));
    }

    PblUnicode::ustrncnv(usBuffer, stats.nemesis, 256);
    LuaHelper::TableWriteVal("nemesis", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.nemesisDeaths);
    LuaHelper::TableWriteVal("nemesisDeaths", usBuffer);
    PblUnicode::ustrncnv(usBuffer, stats.bait, 256);
    LuaHelper::TableWriteVal("bait", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.baitKills);
    LuaHelper::TableWriteVal("baitKills", usBuffer);
}

// FUNCTION: SWBF2 0x00586410
int ScriptCB_GetLeaderBoardPlayerData(lua_State* L)
{
    DoPeriodicLuaGC(true);
    LeaderBoardPlayerStatsT stats;
    StatsManager::ReadStatsGetResults(0, &stats);
    lua_gettop(LuaHelper::mState);
    lua_pushnil(LuaHelper::mState);
    LuaHelper::SetGlobal("leaderboarddetails_data");
    DoPeriodicLuaGC(false);

    lua_newtable(LuaHelper::mState);
    unsigned short usBuffer[256];
    PblUnicode::ustrncnv(usBuffer, stats.username, 256);
    LuaHelper::TableWriteVal("name", usBuffer);
    PblUnicode::usnprintf(usBuffer, 256, "%d", stats.level, 256);
    LuaHelper::TableWriteVal("level", usBuffer);
    if (RedLocalizeDB::Find(stats.titleHash, false))
    {
        LuaHelper::TableWriteVal("title", RedLocalizeDB::Find(stats.titleHash, false));
    }

    lua_pushstring(LuaHelper::mState, "overall");
    lua_newtable(LuaHelper::mState);
    LeaderBoard_FilloutTableData(stats.overallStats);
    lua_rawset(LuaHelper::mState, -3);
    LuaHelper::SetGlobal("leaderboarddetails_data");
    DoPeriodicLuaGC(false);
    return 0;
}

// FUNCTION: SWBF2 0x00586590
int ScriptCB_DownloadLeaderBoardData(lua_State* L)
{
    const char* pcName = luaL_optlstring(LuaHelper::mState, 1, 0, 0);
    const int iSelectedIdx = (int)luaL_checknumber(LuaHelper::mState, 2) - 1;
    unsigned __int64 uId;
    if (Lua_Callbacks::GetServicePlayerID(pcName, &uId) || StatsManager::FindServicePlayerID(pcName, iSelectedIdx, uId))
    {
        StatsManager::Stop();
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, -1.0f);
    return 1;
}

// FUNCTION: SWBF2 0x005866a0
int ScriptCB_ResetLeaderBoardPlayerData(lua_State* L)
{
    unsigned __int64 uId;
    if (Lua_Callbacks::GetServicePlayerID(luaL_optlstring(LuaHelper::mState, 1, 0, 0), &uId) && StatsManager::ResetPlayer(uId))
    {
        return 0;
    }
    lua_pushnumber(LuaHelper::mState, -1.0f);
    return 1;
}

// FUNCTION: SWBF2 0x00586700
int ScriptCB_EnumerateLeaderBoard(lua_State* L)
{
    unsigned __int64 uId;
    if (!Lua_Callbacks::GetServicePlayerID(luaL_optlstring(LuaHelper::mState, 1, 0, 0), &uId))
    {
        lua_pushnumber(LuaHelper::mState, -1.0f);
        return 1;
    }
    luaL_checknumber(LuaHelper::mState, 2);
    luaL_checknumber(LuaHelper::mState, 3);
    luaL_checknumber(LuaHelper::mState, 4);
    luaL_checknumber(LuaHelper::mState, 5);
    luaL_checknumber(LuaHelper::mState, 6);
    StatsManager::Stop();
    return 0;
}

// FUNCTION: SWBF2 0x005867f0
int ScriptCB_GetEnumerateLeaderBoardData(lua_State* L)
{
    const char* pcScreen = GuiManager::Instance()->GetCurrentScreen();
    if (!*pcScreen)
    {
        return 0;
    }

    DoPeriodicLuaGC(true);
    lua_gettop(LuaHelper::mState);
    lua_pushnil(LuaHelper::mState);
    LuaHelper::SetGlobal("leaderboard_listbox_contents");
    DoPeriodicLuaGC(false);
    lua_newtable(LuaHelper::mState);
    LuaHelper::SetGlobal("leaderboard_listbox_contents");
    DoPeriodicLuaGC(false);
    LuaHelper::CallTableProcWThis(pcScreen, "RepaintListbox");
    lua_pushnumber(LuaHelper::mState, 0.0f);
    lua_pushnumber(LuaHelper::mState, (float)StatsManager::GetLeaderBoardId());
    return 2;
}

// FUNCTION: SWBF2 0x00586920
int ScriptCB_SetSunlight(lua_State* L)
{
    PblVector3 restoreSunDirection(1.0f, -1.0f, -1.0f);
    RedColorValue restoreSunColor(255.0f, 255.0f, 255.0f, 1.0f);
    RedAmbientLight& rAmbient = RedInterfaceScreen::s_lightingState.ambientLight;
    const RedColorValue& rTop = RedColorValue::BLACK;
    const RedColorValue& rBottom = RedColorValue::BLACK;
    rAmbient.SetTopColor(rTop);
    rAmbient.SetBottomColor(rBottom);
    RedColorValue mean = (rTop + rBottom) * 0.5f;
    rAmbient.SetColor(mean);

    RedInterfaceScreen::s_directionalLight[0].SetDirection(restoreSunDirection);
    RedInterfaceScreen::s_directionalLight[0].SetColor(restoreSunColor);
    return 1;
}

// FUNCTION: SWBF2 0x00586b20
int ScriptCB_ResetControl(lua_State* L)
{
    RawControllerInputs* pJoystick =
        FLInputManager::s_instance.GetPlayerJoystick(GuiManager::GetJoystickFromViewport(GuiManager::mCurViewport));
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    pProfile->mGameOptions.ResetBindings(pJoystick->GetInputMode());
    pProfile->mGameOptions.mFlip[pJoystick->GetInputMode()] = pJoystick->GetInputMode() == 2;
    pProfile->ApplySettings();
    pProfile->UpdateProfCRC();
    return 0;
}

// GLOBAL: SWBF2 0x01e5771c

float gEscapeHoldTime;
// GLOBAL: SWBF2 0x01faaa7c

bool gBindingSlotToggle[43];

namespace
{

inline unsigned char* KeyDevices(ActionKey& key)
{
    return (unsigned char*)&key.mKey[2];
}

inline int PickBindingSlot(const ActionKey& key, int iAction)
{
    if (!key.mKey[0])
    {
        return 0;
    }
    if (!key.mKey[1])
    {
        return 1;
    }
    const int iSlot = gBindingSlotToggle[iAction] != 0;
    gBindingSlotToggle[iAction] = !gBindingSlotToggle[iAction];
    return iSlot;
}
}

// FUNCTION: SWBF2 0x00586b70
int ScriptCB_SetBinding(lua_State* L)
{
    RawControllerInputs* pJoystick = FLInputManager::s_instance.GetPlayerJoystick(GuiManager::mCurViewport);
    PlayerProfile::tProfile* pProfile = PlayerProfile::GetCurProfile();
    const unsigned int uiMode = pJoystick->GetInputMode();
    int iIndex = (int)(float)luaL_checknumber(LuaHelper::mState, 1) - 1;
    const float fDeltaTime = (float)luaL_checknumber(LuaHelper::mState, 2);
    if (iIndex < 0)
    {
        return 0;
    }
    for (int i = 0; i <= iIndex && PblInBounds(sKeyboardCmdsPerMode[uiMode], i); ++i)
    {
        const int iCmd = sKeyboardCmdsPerMode[uiMode][i];
        if (iCmd == ePROCESSEDINPUT_NONE || iCmd == ePROCESSEDINPUT_MAX)
        {
            ++iIndex;
        }
    }
    if (!PblInBounds(sKeyboardCmdsPerMode[uiMode], iIndex))
    {
        return 0;
    }
    const int iAction = sKeyboardCmdsPerMode[uiMode][iIndex];

    for (unsigned int i = 0; i < 144; ++i)
    {
        const unsigned char ucKey = (unsigned char)RawControllerInputs::IndexToRedKey(i);
        if (!ucKey)
        {
            continue;
        }
        if (pJoystick->GetKeyboard()->IsKeyDown(ucKey))
        {
            lua_pushnumber(LuaHelper::mState, 1.0f);
            for (int iSlot = 0; iSlot < 2; ++iSlot)
            {
                if (pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[iSlot] == ucKey)
                {
                    gEscapeHoldTime = 0.0f;
                    return 1;
                }
            }
            if (ucKey == DIK_ESCAPE)
            {
                float fHeld = gEscapeHoldTime;
                if (fHeld == 0.0f)
                {
                    fHeld = 0.0001f;
                }
                gEscapeHoldTime = fHeld + fDeltaTime;
                if (gEscapeHoldTime < 1.0f)
                {
                    lua_settop(LuaHelper::mState, -2);
                    return 0;
                }
                for (int iSlot = 0; iSlot < 2; ++iSlot)
                {
                    pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[iSlot] = 0;
                    KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction])[iSlot] = 0;
                }
                gEscapeHoldTime = 0.0f;
                FLInputManager::s_instance.GetPlayerJoystick(GuiManager::mCurViewport)
                    ->SetKeyBindingsFromMode(pProfile->mGameOptions.mKeyboardBindings[uiMode], uiMode);
                return 1;
            }

            for (int iOther = 0; iOther < 43; ++iOther)
            {
                if (iOther == iAction)
                {
                    continue;
                }
                for (int iSlot = 0; iSlot < 2; ++iSlot)
                {
                    if (pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther].mKey[iSlot] == ucKey)
                    {
                        pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther].mKey[iSlot] = 0;
                    }
                }
            }
            pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[PickBindingSlot(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction], iAction)] = ucKey;
            FLInputManager::s_instance.GetPlayerJoystick(GuiManager::mCurViewport)
                ->SetKeyBindingsFromMode(pProfile->mGameOptions.mKeyboardBindings[uiMode], uiMode);
            pProfile->NoteBindingChange();
            pProfile->ApplySettings();
            pProfile->UpdateProfCRC();
            gEscapeHoldTime = 0.0f;
            return 1;
        }
        if (ucKey == DIK_ESCAPE && gEscapeHoldTime > 0.0f)
        {
            lua_pushnumber(LuaHelper::mState, 1.0f);
            gEscapeHoldTime = 0.0f;
            return 1;
        }
    }

    for (unsigned char ucDevice = 0; ucDevice < 10; ++ucDevice)
    {
        if (ucDevice && !pJoystick->mAttachedJoysticks[ucDevice])
        {
            continue;
        }
        const int iEnd = ucDevice == 0 ? 76 : 64;

        for (int iInput = pJoystick->mAttachedJoysticks[ucDevice] ? 0 : 64; iInput < iEnd; ++iInput)
        {
            unsigned short usOpposite = 0;
            switch (iInput)
            {
            case 48: case 49: case 50: case 51: case 52: case 53: case 54: case 55:
            case 56: case 57: case 58: case 59: case 60: case 61: case 62: case 63:

                if (!(pJoystick->mRawInputFloat[ucDevice][iInput] > 0.4f && pJoystick->mRawInputFloat[ucDevice][iInput] - pJoystick->mLastRawInputFloat[ucDevice][iInput] > 0.03f))
                {
                    continue;
                }
                float fStep;
                switch (iInput)
                {
                case 48: case 50: case 52: case 54: case 56: case 58: case 60: case 62:
                    fStep = 1.0f;
                    break;
                default:
                    fStep = -1.0f;
                    break;
                }
                usOpposite = RawInputToActionKey((unsigned char)(int)((float)iInput + fStep));
                break;
            case 64:
            case 65:
                if (!((pJoystick->mRawInputFloat[ucDevice][iInput] < 0.0f ? -pJoystick->mRawInputFloat[ucDevice][iInput] : pJoystick->mRawInputFloat[ucDevice][iInput]) > 0.5f))
                {
                    continue;
                }
                break;
            default:
                if (!(pJoystick->mRawInputFloat[ucDevice][iInput] > 0.4f && pJoystick->mRawInputFloat[ucDevice][iInput] - pJoystick->mLastRawInputFloat[ucDevice][iInput] > 0.03f))
                {
                    continue;
                }
                break;
            }

            lua_pushnumber(LuaHelper::mState, 1.0f);
            unsigned short usKey = RawInputToActionKey((unsigned char)iInput);
            unsigned short usOther = usOpposite;
            if (pJoystick->GetFlipForMode(uiMode) && usOpposite && iAction == ePROCESSEDINPUT_PITCH_AXIS)
            {
                usOther = usKey;
                usKey = usOpposite;
            }

            for (int iSlot = 0; iSlot < 2; ++iSlot)
            {
                if (pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[iSlot] == usKey && KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction])[iSlot] == ucDevice)
                {
                    gEscapeHoldTime = 0.0f;
                    return 1;
                }
            }
            for (int iOther = 0; iOther < 43; ++iOther)
            {
                if (iOther == iAction)
                {
                    continue;
                }
                for (int iSlot = 0; iSlot < 2; ++iSlot)
                {
                    const unsigned short usBound = pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther].mKey[iSlot];
                    if ((usBound == usKey ||
                         (usOther && usBound == usOther &&
                          (iOther == ePROCESSEDINPUT_PITCH_AXIS || iOther == ePROCESSEDINPUT_TURN_AXIS ||
                           iOther == ePROCESSEDINPUT_MOVE_AXIS || iOther == ePROCESSEDINPUT_STRAFE_AXIS))) &&
                        KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther])[iSlot] == ucDevice)
                    {
                        pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther].mKey[iSlot] = 0;
                        KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther])[iSlot] = 0;
                    }
                }
            }
            if (usOther)
            {
                if (iAction == ePROCESSEDINPUT_PITCH_AXIS || iAction == ePROCESSEDINPUT_TURN_AXIS ||
                    iAction == ePROCESSEDINPUT_MOVE_AXIS || iAction == ePROCESSEDINPUT_STRAFE_AXIS)
                {
                    for (int iOther = 0; iOther < 43; ++iOther)
                    {
                        if (iOther == iAction)
                        {
                            continue;
                        }
                        for (int iSlot = 0; iSlot < 2; ++iSlot)
                        {
                            if (pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther].mKey[iSlot] == usOther && KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther])[iSlot] == ucDevice)
                            {
                                pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther].mKey[iSlot] = 0;
                                KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iOther])[iSlot] = 0;
                            }
                        }
                    }
                }
                for (int iSlot = 0; iSlot < 2; ++iSlot)
                {
                    if (pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[iSlot] == usOther && KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction])[iSlot] == ucDevice)
                    {
                        pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[iSlot] = 0;
                        KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction])[iSlot] = 0;
                    }
                }
            }

            const int iSlot = PickBindingSlot(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction], iAction);
            pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction].mKey[iSlot] = usKey;
            KeyDevices(pProfile->mGameOptions.mKeyboardBindings[uiMode][iAction])[iSlot] = ucDevice;
            FLInputManager::s_instance.GetPlayerJoystick(GuiManager::mCurViewport)
                ->SetKeyBindingsFromMode(pProfile->mGameOptions.mKeyboardBindings[uiMode], uiMode);
            pProfile->NoteBindingChange();
            pProfile->ApplySettings();
            pProfile->UpdateProfCRC();
            gEscapeHoldTime = 0.0f;
            return 1;
        }
    }
    return 0;
}

// FUNCTION: SWBF2 0x00587290
int ScriptCB_GetActionFromIdx(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    int iIndex = (int)(float)luaL_checknumber(LuaHelper::mState, 1);
    int iMode = FLInputManager::s_instance.GetPlayerJoystick(PauseMenu::GetPausingViewport())->GetInputMode();
    --iIndex;
    if (iIndex < 0)
    {
        lua_pushnumber(LuaHelper::mState, (float)ePROCESSEDINPUT_NONE);
        return 1;
    }
    for (int i = 0; i <= iIndex && PblInBounds(sKeyboardCmdsPerMode[iMode], i); ++i)
    {
        int iAction = sKeyboardCmdsPerMode[iMode][i];
        if (iAction == ePROCESSEDINPUT_NONE || iAction == ePROCESSEDINPUT_MAX)
        {
            ++iIndex;
        }
    }
    if (!PblInBounds(sKeyboardCmdsPerMode[iMode], iIndex))
    {
        lua_pushnumber(LuaHelper::mState, (float)ePROCESSEDINPUT_NONE);
        return 1;
    }
    lua_pushnumber(LuaHelper::mState, (float)sKeyboardCmdsPerMode[iMode][iIndex]);
    return 1;
}

// FUNCTION: SWBF2 0x00587a60
int ScriptCB_MrMrsEval(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    char acResult[52];
    if (EvaluateCheatCode(luaL_checklstring(LuaHelper::mState, 1, 0), acResult))
    {
        lua_pushstring(LuaHelper::mState, acResult);
        return 1;
    }
    lua_pushnil(LuaHelper::mState);
    return 1;
}

// FUNCTION: SWBF2 0x00587ad0
int ScriptCB_GetEntityMesh(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    EntityClass* pClass = EntityClass::Find(PblHash(luaL_checklstring(LuaHelper::mState, 1, 0)));
    if (pClass && pClass->IsRtti(EntityGeometryClass::rttiHashEntityGeometryClass))
    {
        const GameModel* pModel = ((EntityGeometryClass*)pClass)->GetModel();
        if (pModel && pModel->GetRedModel(0))
        {
            lua_pushlightuserdata(LuaHelper::mState, (void*)pModel->GetRedModel(0));
            return 1;
        }
    }
    lua_pushnil(LuaHelper::mState);
    return 1;
}

// FUNCTION: SWBF2 0x00587b80
int ScriptCB_GetEntityWeaponMesh(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    EntityClass* pClass = EntityClass::Find(PblHash(luaL_checklstring(LuaHelper::mState, 1, 0)));
    if (pClass && pClass->IsRtti(GameObjectClass::GetRtti()))
    {
        GameObjectClass* pObjectClass = (GameObjectClass*)pClass;
        if (pObjectClass->GetWeaponCount() > 0)
        {
            const WeaponClass* pWeapon = pObjectClass->GetWeaponClass(0);
            if (pWeapon && pWeapon->mModel)
            {
                lua_pushlightuserdata(LuaHelper::mState, const_cast<RedModel*>(pWeapon->mModel));
                return 1;
            }
        }
    }
    lua_pushnil(LuaHelper::mState);
    return 1;
}

// FUNCTION: SWBF2 0x00587c40
int ScriptCB_GetEntityLabel(lua_State* L)
{
    lua_gettop(LuaHelper::mState);
    EntityClass* pClass = EntityClass::Find(PblHash(luaL_checklstring(LuaHelper::mState, 1, 0)));
    if (!pClass)
    {
        lua_pushnil(LuaHelper::mState);
        return 1;
    }
    LuaHelper::PushString(pClass->mLabel);
    return 1;
}

// FUNCTION: SWBF2 0x00587d80
int ScriptCB_GetIFaceLighting(lua_State* L)
{
    const RedAmbientLight& rAmbient =
        RedInterfaceScreen::s_lightingState.ambientLight;
    RedColorValue top;
    RedColorValue bottom;
    top = rAmbient.GetTopColor();
    bottom = rAmbient.GetBottomColor();
    lua_newtable(LuaHelper::mState);
    lua_pushstring(LuaHelper::mState, "ambient");
    lua_newtable(LuaHelper::mState);
    TableWriteColor("top", top);
    TableWriteColor("bottom", bottom);
    lua_rawset(LuaHelper::mState, -3);

    lua_pushstring(LuaHelper::mState, "directional");
    lua_newtable(LuaHelper::mState);
    for (int i = 0; i < 2; ++i)
    {
        PblVector3 direction;
        RedColorValue color;
        RedInterfaceScreen::GetDirectionalLight(i, direction, color);
        lua_newtable(LuaHelper::mState);
        TableWriteDirection("direction", direction);
        TableWriteColor("color", color);
        lua_rawseti(LuaHelper::mState, -2, i + 1);
    }
    lua_rawset(LuaHelper::mState, -3);
    return 1;
}

// FUNCTION: SWBF2 0x00588000
int ScriptCB_SetIFaceLighting(lua_State* L)
{
    if (lua_isnil(LuaHelper::mState, -1))
    {
        return 0;
    }

    lua_pushstring(LuaHelper::mState, "ambient");
    lua_rawget(LuaHelper::mState, -2);
    if (!lua_isnil(LuaHelper::mState, -1))
    {
        RedAmbientLight& rAmbient = RedInterfaceScreen::s_lightingState.ambientLight;
        RedColorValue top;
        RedColorValue bottom;
        top = rAmbient.GetTopColor();
        bottom = rAmbient.GetBottomColor();
        Lua_Callbacks::TableReadColor("top", top);
        Lua_Callbacks::TableReadColor("bottom", bottom);
        rAmbient.SetTopColor(top);
        rAmbient.SetBottomColor(bottom);
        RedColorValue mean = (top + bottom) * 0.5f;
        rAmbient.SetColor(mean);
    }
    lua_settop(LuaHelper::mState, -2);

    lua_pushstring(LuaHelper::mState, "directional");
    lua_rawget(LuaHelper::mState, -2);
    if (!lua_isnil(LuaHelper::mState, -1))
    {
        for (int i = 0; i < 2; ++i)
        {
            lua_rawgeti(LuaHelper::mState, -1, i + 1);
            if (!lua_isnil(LuaHelper::mState, -1))
            {
                PblVector3 direction;
                RedColorValue color;
                RedInterfaceScreen::GetDirectionalLight(i, direction, color);
                Lua_Callbacks::TableReadDirection("direction", direction);
                Lua_Callbacks::TableReadColor("color", color);
                RedInterfaceScreen::s_directionalLight[i].SetDirection(direction);
                RedInterfaceScreen::s_directionalLight[i].SetColor(color);
            }
            lua_settop(LuaHelper::mState, -2);
        }
    }
    lua_settop(LuaHelper::mState, -2);
    return 0;
}

// TEMPLATE: SWBF2 0x005882e0
// Snd::Queue<unsigned int,12>::Add

}

// SYNTHETIC: SWBF2 0x004041d0
// `dynamic initializer for 'sDefaultFont''

// GLOBAL: SWBF2 0x01ec610c
// sDefaultFont
unsigned int sDefaultFont = RedFont::GAMEFONT_SMALL;
