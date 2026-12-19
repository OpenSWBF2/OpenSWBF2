#pragma once

namespace DisplayCfg
{

const unsigned int kBorderless = 1;
const unsigned int kAdapter = 2;
const unsigned int kRefresh = 4;
const unsigned int kVsync = 8;
const unsigned int kFps = 16;
const unsigned int kNoWaitQuery = 32;
const unsigned int kNoDpi = 64;
const unsigned int kDisplayIni = 128;
const unsigned int kAdapterName = 256;
const unsigned int kSoftwareCursor = 512;
const unsigned int kFov = 1024;
const unsigned int kHudScale = 2048;
const unsigned int kAnisotropy = 4096;
const unsigned int kHudWidth = 8192;

const unsigned int kAdapterMax = 15;
const unsigned int kRefreshMax = 1000;
const unsigned int kFpsMax = 1000;
const unsigned int kVsyncMax = 2;
const unsigned int kModeMax = 2;
const unsigned int kFovMin = 40;
const unsigned int kFovMax = 100;
const unsigned int kFovDefault = 48;
const unsigned int kHudScaleMin = 50;
const unsigned int kHudScaleMax = 200;
const unsigned int kHudScaleDefault = 100;
const unsigned int kHudWidthMax = 100;
const unsigned int kAnisotropyMax = 16;

const unsigned int kMenuKeys =
    kBorderless | kRefresh | kVsync | kFps | kNoWaitQuery | kFov | kHudScale | kAnisotropy |
    kHudWidth;

enum SaveResult
{
    kSaveOk = 0,
    kSaveDeferred = 1,
    kSaveFailed = 2
};

const unsigned int kHashBorderless = 0x49DA825A;
const unsigned int kHashAdapter = 0xE7CAE794;
const unsigned int kHashRefresh = 0xD4F26634;
const unsigned int kHashVsync = 0x06F8F066;
const unsigned int kHashFps = 0xBDD34AA8;
const unsigned int kHashNoWaitQuery = 0xFF222165;
const unsigned int kHashNoDpi = 0x5B1931B5;
const unsigned int kHashDisplayIni = 0x8CDD8845;
const unsigned int kHashSwCursor = 0x21567C6D;
const unsigned int kHashFov = 0xB0F389DC;
const unsigned int kHashHudScale = 0x04B77BC4;
const unsigned int kHashAnisotropy = 0xC20AEDFD;
const unsigned int kHashHudWidth = 0xAC0F44F2;

struct DisplaySettings
{
    bool bBorderless;
    unsigned int uiAdapter;
    char acAdapterName[64];
    unsigned int uiRefresh;
    unsigned int uiVsync;
    unsigned int uiFps;
    unsigned int uiFov;
    unsigned int uiHudScale;
    unsigned int uiHudWidth;
    unsigned int uiAnisotropy;
    bool bNoWaitQuery;
    bool bNoDpi;
    bool bSoftwareCursor;
    char acDisplayIni[260];
    unsigned int uiSet;
    unsigned int uiCliMask;
    unsigned int uiClear;
};

struct MenuFields
{
    unsigned int uiMode;
    unsigned int uiRefresh;
    unsigned int uiVsync;
    bool bFpsAuto;
    unsigned int uiFps;
    bool bWaitQuery;
    unsigned int uiFov;
    unsigned int uiHudScale;
    unsigned int uiHudWidth;
    unsigned int uiAnisotropy;
    bool bLiveOnly;
    bool bDefaults;
};

struct PendingAdapter
{
    bool bSet;
    unsigned int uiIndex;
    char acName[64];
};

void SetDefaults(DisplaySettings& kSettings);
bool ParseUInt(const char* pcText, unsigned int uiLo, unsigned int uiHi, unsigned int& uiOut);
bool ParseBool(const char* pcText, bool& bOut);
bool ParseVsync(const char* pcText, unsigned int& uiOut);
bool SetFromText(DisplaySettings& kSettings, unsigned int uiKey, const char* pcValue, const char* pcSource);
void SetFlag(DisplaySettings& kSettings, unsigned int uiKey);
void Merge(DisplaySettings& dst, const DisplaySettings& cli);
void LoadIni(DisplaySettings& kSettings, const char* pcPath);
bool SaveIni(const DisplaySettings& kSettings, const char* pcPath, bool bGoodFrame);
bool DisplayIniPath(char* pcPath, unsigned int uiSize);
bool SaveAdapter(unsigned int uiIndex, const char* pcName);
bool LoadMaximized();
void SaveMaximized(bool bMaximized);
void SetPendingAdapter(unsigned int uiIndex, const char* pcName);
void ClearPendingAdapter();
const PendingAdapter& GetPendingAdapter();
const char* KeyName(unsigned int uiKey);
bool ValidAnisotropy(unsigned int uiValue);
const char* FpsText(const DisplaySettings& kSettings, char* pcBuf, unsigned int uiSize);
bool ValidateMenu(const MenuFields& kFields);
unsigned int MenuDiff(const DisplaySettings& kMark, const DisplaySettings& kNow);
void MenuFieldsFrom(const DisplaySettings& kSettings, MenuFields& kFields);
SaveResult SaveMenu(const DisplaySettings& kMark, const DisplaySettings& kNow, const char* pcPath, bool bGoodFrame, unsigned int& uiWritten);
void Init();

extern DisplaySettings gCliDisplay;
extern DisplaySettings gIniDisplay;
extern DisplaySettings gDisplay;

}
