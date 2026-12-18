#pragma once

#include "Settings.h"

namespace DisplayCfg
{
struct DisplaySettings;
}

namespace PlayerProfile
{
struct tPCOpt;
struct tProfile;
}

namespace SettingsStore
{

enum Group
{
    kGroupNone,
    kGroupPcResolution,
    kGroupPcVideo,
    kGroupDisplayMenu,
    kGroupDisplayAdapter,
    kGroupPcGamma,
    kGroupGameGeneral,
    kGroupGameTooltips,
    kGroupSoundVolumes,
    kGroupSoundOutput,
    kGroupSoundMix,
    kGroupSoundEffects,
    kGroupSoundBass,
    kGroupOnline,
    kGroupOnlineVoice,
    kGroupInputMouse,
    kGroupInputJoy,
    kGroupInputDeadzone,
    kGroupInputFlip,
    kGroupInputAssist,
    kGroupInputScale,
    kGroupCount
};

struct Binding
{
    const char* pcKey;
    Settings::Store eStore;
    Settings::Type eType;
    float (*pfnGet)();
    int iGroup;
    float fMin;
    float fMax;
};

struct GroupDef
{
    Group eGroup;
    bool (*pfnCommit)(const float* pfStaged, const bool* pbStaged, bool bDefaults);
    Group eAlso;
};

int FindBinding(Settings::Store eStore, const char* pcKey);
int BindingCount();
const Binding& BindingAt(int i);
const GroupDef& GroupAt(int i);

typedef void (*OptionSink)(void* pContext, int iIndex, const unsigned short* pusLabel, int iData);

bool ProviderExists(const char* pcName);
int ProviderOptions(const char* pcName, OptionSink pfnAdd, void* pContext);

struct DisplayState
{
    int iMode;
    int iVsync;
    int iFps;
    int iFov;
    int iHudScale;
    int iHudWidth;
    int iAnisotropy;
    int iFutureFrames;
};

struct GeneralState
{
    bool bFirstPerson;
    bool bFirstPersonFlyer;
    bool bRumble;
    bool bAutoAim;
    int iFriendlyFire;
    bool bHeroes;
    int iDifficulty;
    bool bToolTips;
    bool bToolTipAuto;
    bool bAimAssist;
    bool bStickyReticule;
    bool bFlyerRolling;
    bool bObjectiveDetails;
    bool bMovieSubtitles;
    bool bSoldierHints;
    float fReticuleAlpha;
};

struct OnlineState
{
    bool bAppearOffline;
    bool bVoiceMask;
    int iTVVoiceVol;
    int iVoiceRecordVol;
    int iVoicePlayVol;
    int iPlayersSupported;
    int iTurnsPerSecond;
    int iOnlineIcon;
    bool bAllRegions;
};

struct VolumeState
{
    float fMaster;
    float fMusic;
    float fSFX;
    float fSpeech;
    float fBattleSpeech;
};

const int kFpsAuto = -1;

enum MenuKey
{
    kMenuMode,
    kMenuRefresh,
    kMenuVsync,
    kMenuFps,
    kMenuFutureFrames,
    kMenuFov,
    kMenuHudScale,
    kMenuHudWidth,
    kMenuAnisotropy,
    kMenuKeyCount
};

struct MenuArg
{
    bool bPresent;
    bool bNumber;
    double dValue;
};

const char* MenuKeyName(int iKey);
unsigned int CliRefresh();
bool CommitResolution(int iResX, int iResY);
bool CommitPcVideo(const float afArg[21]);
bool CommitDisplayMenu(const MenuArg akArgs[kMenuKeyCount], bool bDefaults);
bool CommitAdapter(double dIndex);
bool CommitGamma(float fBrightness, float fContrast);

struct GeneralArgs
{
    bool bFirstPerson;
    bool bFirstPersonFlyer;
    bool bRumble;
    bool bAutoAim;
    int iFriendlyFire;
    bool bHeroes;
    bool bAimAssist;
    bool bStickyReticule;
    bool bFlyerRolling;
    bool bObjectiveDetails;
    bool bMovieSubtitles;
    bool bSoldierHints;
    float fReticuleAlpha;
    int iDifficulty;
};

bool CommitGeneral(const GeneralArgs& rArgs);
int CommitToolTips(int iRequested);
bool CommitVolumes(const VolumeState& rVolumes);
bool StoreSoundEngine();
bool CommitOutputMode(int iMode);
bool CommitMixConfig(int iMix);
bool CommitEffects(bool bEnable);
bool CommitBass(bool bEnable);
bool CommitOnline(const OnlineState& rState);
bool CommitVoiceEnable(bool bEnable, int iJoystick);
bool CommitMouseSensitivity(float fSensitivity);
bool CommitJoySensitivity(int iSensitivity, int iAxis);
bool CommitDeadZone(unsigned char ucDeadZone);
bool CommitYAxisFlip(int iState);
bool CommitMouseTurnAssist(int iAssist);
bool CommitControlScale(int iAxis, int iScale);

void ReadDisplay(const DisplayCfg::DisplaySettings& rDisplay, const PlayerProfile::tPCOpt& rPC, bool bCliWindowed,
                 DisplayState& rOut);
unsigned int NextAdapter();
unsigned int AnisotropyShown();
const char* FpsAutoFormat(int& riFps);
void ReadVideo(float afOut[19]);
float MouseSensitivity();
int JoySensitivity(int iAxis);
int DeadZone();
int YAxisFlip();
int MouseTurnAssist();
int ControlScale(const PlayerProfile::tProfile* pProfile, int iAxis);
bool ReadGeneral(GeneralState& rOut);
void ReadOnline(OnlineState& rOut);
bool VoiceEnabled(unsigned int uiJoystick);
void ReadVolumes(VolumeState& rOut);
int OutputMode();
int MixConfig();
bool EffectsEnabled();
bool BassManagement();

const int kMaxRowsPerMod = 64;
const int kMaxRows = 512;
const int kModKeyChars = 48;

int AddModRow(const Settings::Entry& rEntry, int iEntry, const Settings::Option* pkOptions, int iOptionCount);
int ModRowCount();
void TruncateModRows(int iCount);
bool ModRowUnsaved(int iRow);
float ModRowValue(int iRow);
void SetModRow(int iRow, float fValue);
void LoadLocalRows();
void LoadProfileRows();
bool SaveModRows(const int* piRows, int iCount);
void SavePendingProfileRows();
void DeleteSidecar(const unsigned short* pusName);

}
