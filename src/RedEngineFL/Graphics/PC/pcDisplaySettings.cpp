#include <windows.h>
#include <string.h>
#include <stdio.h>

#include "pcDisplaySettings.h"

#include "RedEngineFL/Util/RedLog.h"

namespace DisplayCfg
{

DisplaySettings gCliDisplay;
DisplaySettings gIniDisplay;
DisplaySettings gDisplay;

const char* KeyName(unsigned int uiKey)
{
    switch (uiKey)
    {
    case kBorderless:
        return "Borderless";
    case kAdapter:
        return "Adapter";
    case kRefresh:
        return "Refresh";
    case kVsync:
        return "Vsync";
    case kFps:
        return "Fps";
    case kNoWaitQuery:
        return "NoWaitQuery";
    case kNoDpi:
        return "NoDpi";
    case kDisplayIni:
        return "DisplayIni";
    case kAdapterName:
        return "AdapterName";
    case kSoftwareCursor:
        return "SoftwareCursor";
    case kFov:
        return "Fov";
    case kHudScale:
        return "HudScale";
    case kHudWidth:
        return "HudWidth";
    case kAnisotropy:
        return "Anisotropy";
    }
    return "?";
}

static bool ShouldWrite(const DisplaySettings& s, unsigned int uiKey)
{
    return (s.uiSet & uiKey) != 0 && (s.uiCliMask & uiKey) == 0;
}

static bool FullPath(const char* pcPath, char* pcOut)
{
    if (pcPath == 0 || pcPath[0] == '\0' || strlen(pcPath) >= MAX_PATH)
    {
        return false;
    }
    DWORD dwLen = GetFullPathNameA(pcPath, MAX_PATH, pcOut, 0);
    return dwLen > 0 && dwLen < MAX_PATH;
}

static bool PutKey(const char* pcKey, const char* pcValue, const char* pcFile)
{
    return WritePrivateProfileStringA("Display", pcKey, pcValue, pcFile) != 0;
}

void SetDefaults(DisplaySettings& kSettings)
{
    memset(&kSettings, 0, sizeof(kSettings));
    kSettings.uiVsync = 1;
    kSettings.bNoWaitQuery = true;
    kSettings.uiFov = kFovDefault;
    kSettings.uiHudScale = kHudScaleDefault;
}

bool ValidAnisotropy(unsigned int uiValue)
{
    return uiValue == 0 || uiValue == 2 || uiValue == 4 || uiValue == 8 || uiValue == 16;
}

const char* FpsText(const DisplaySettings& kSettings, char* pcBuf, unsigned int uiSize)
{
    if (kSettings.uiSet & kFps)
    {
        _snprintf(pcBuf, uiSize, "%u", kSettings.uiFps);
        pcBuf[uiSize - 1] = '\0';
    }
    else
    {
        strncpy(pcBuf, "auto", uiSize);
        pcBuf[uiSize - 1] = '\0';
    }
    return pcBuf;
}

bool ParseUInt(const char* pcText, unsigned int uiLo, unsigned int uiHi, unsigned int& uiOut)
{
    if (pcText == 0 || pcText[0] == '\0')
    {
        return false;
    }
    unsigned int uiValue = 0;
    for (const char* pc = pcText; *pc != '\0'; ++pc)
    {
        if (*pc < '0' || *pc > '9')
        {
            return false;
        }
        unsigned int uiDigit = (unsigned int)(*pc - '0');
        if (uiValue > (0xFFFFFFFFu - uiDigit) / 10)
        {
            return false;
        }
        uiValue = uiValue * 10 + uiDigit;
    }
    if (uiValue < uiLo || uiValue > uiHi)
    {
        return false;
    }
    uiOut = uiValue;
    return true;
}

bool ParseBool(const char* pcText, bool& bOut)
{
    if (pcText == 0)
    {
        return false;
    }
    if (strcmp(pcText, "1") == 0 || _stricmp(pcText, "on") == 0 || _stricmp(pcText, "true") == 0)
    {
        bOut = true;
        return true;
    }
    if (strcmp(pcText, "0") == 0 || _stricmp(pcText, "off") == 0 || _stricmp(pcText, "false") == 0)
    {
        bOut = false;
        return true;
    }
    return false;
}

bool ParseVsync(const char* pcText, unsigned int& uiOut)
{
    if (pcText == 0)
    {
        return false;
    }
    if (strcmp(pcText, "0") == 0 || _stricmp(pcText, "off") == 0)
    {
        uiOut = 0;
        return true;
    }
    if (strcmp(pcText, "1") == 0 || _stricmp(pcText, "on") == 0)
    {
        uiOut = 1;
        return true;
    }
    if (strcmp(pcText, "2") == 0 || _stricmp(pcText, "half") == 0)
    {
        uiOut = 2;
        return true;
    }
    return false;
}

bool SetFromText(DisplaySettings& kSettings, unsigned int uiKey, const char* pcValue, const char* pcSource)
{
    bool bValid = false;
    bool bBool = false;
    unsigned int uiValue = 0;
    switch (uiKey)
    {
    case kBorderless:
        bValid = ParseBool(pcValue, bBool);
        if (bValid)
        {
            kSettings.bBorderless = bBool;
        }
        break;
    case kAdapter:
        bValid = ParseUInt(pcValue, 0, kAdapterMax, uiValue);
        if (bValid)
        {
            kSettings.uiAdapter = uiValue;
        }
        break;
    case kRefresh:
        bValid = ParseUInt(pcValue, 0, kRefreshMax, uiValue);
        if (bValid)
        {
            kSettings.uiRefresh = uiValue;
        }
        break;
    case kVsync:
        bValid = ParseVsync(pcValue, uiValue);
        if (bValid)
        {
            kSettings.uiVsync = uiValue;
        }
        break;
    case kFps:
        bValid = ParseUInt(pcValue, 0, kFpsMax, uiValue);
        if (bValid)
        {
            kSettings.uiFps = uiValue;
        }
        break;
    case kFov:
        bValid = ParseUInt(pcValue, kFovMin, kFovMax, uiValue);
        if (bValid)
        {
            kSettings.uiFov = uiValue;
        }
        break;
    case kHudScale:
        bValid = ParseUInt(pcValue, kHudScaleMin, kHudScaleMax, uiValue);
        if (bValid)
        {
            kSettings.uiHudScale = uiValue;
        }
        break;
    case kHudWidth:
        bValid = ParseUInt(pcValue, 0, kHudWidthMax, uiValue);
        if (bValid)
        {
            kSettings.uiHudWidth = uiValue;
        }
        break;
    case kAnisotropy:
        bValid = ParseUInt(pcValue, 0, kAnisotropyMax, uiValue) && ValidAnisotropy(uiValue);
        if (bValid)
        {
            kSettings.uiAnisotropy = uiValue;
        }
        break;
    case kNoWaitQuery:
        bValid = ParseBool(pcValue, bBool);
        if (bValid)
        {
            kSettings.bNoWaitQuery = bBool;
        }
        break;
    case kNoDpi:
        bValid = ParseBool(pcValue, bBool);
        if (bValid)
        {
            kSettings.bNoDpi = bBool;
        }
        break;
    case kSoftwareCursor:
        bValid = ParseBool(pcValue, bBool);
        if (bValid)
        {
            kSettings.bSoftwareCursor = bBool;
        }
        break;
    case kDisplayIni:
        bValid = pcValue != 0 && pcValue[0] != '\0' && strlen(pcValue) < sizeof(kSettings.acDisplayIni);
        if (bValid)
        {
            strcpy(kSettings.acDisplayIni, pcValue);
        }
        break;
    case kAdapterName:
        bValid = pcValue != 0 && strlen(pcValue) < sizeof(kSettings.acAdapterName);
        if (bValid)
        {
            strcpy(kSettings.acAdapterName, pcValue);
        }
        break;
    }
    if (!bValid)
    {
        LOG(LogRender, Warning, "display: bad %s '%.64s' from %s, using default", KeyName(uiKey),
            pcValue ? pcValue : "", pcSource ? pcSource : "?");
        return false;
    }
    kSettings.uiSet |= uiKey;
    return true;
}

void SetFlag(DisplaySettings& kSettings, unsigned int uiKey)
{
    switch (uiKey)
    {
    case kBorderless:
        kSettings.bBorderless = true;
        break;
    case kNoWaitQuery:
        kSettings.bNoWaitQuery = true;
        break;
    case kNoDpi:
        kSettings.bNoDpi = true;
        break;
    case kSoftwareCursor:
        kSettings.bSoftwareCursor = true;
        break;
    default:
        return;
    }
    kSettings.uiSet |= uiKey;
}

void Merge(DisplaySettings& dst, const DisplaySettings& cli)
{
    if (cli.uiSet & kBorderless)
    {
        dst.bBorderless = cli.bBorderless;
    }
    if (cli.uiSet & kAdapter)
    {
        dst.uiAdapter = cli.uiAdapter;
    }
    if (cli.uiSet & kAdapterName)
    {
        strcpy(dst.acAdapterName, cli.acAdapterName);
    }
    if (cli.uiSet & kRefresh)
    {
        dst.uiRefresh = cli.uiRefresh;
    }
    if (cli.uiSet & kVsync)
    {
        dst.uiVsync = cli.uiVsync;
    }
    if (cli.uiSet & kFps)
    {
        dst.uiFps = cli.uiFps;
    }
    if (cli.uiSet & kFov)
    {
        dst.uiFov = cli.uiFov;
    }
    if (cli.uiSet & kHudScale)
    {
        dst.uiHudScale = cli.uiHudScale;
    }
    if (cli.uiSet & kHudWidth)
    {
        dst.uiHudWidth = cli.uiHudWidth;
    }
    if (cli.uiSet & kAnisotropy)
    {
        dst.uiAnisotropy = cli.uiAnisotropy;
    }
    if (cli.uiSet & kNoWaitQuery)
    {
        dst.bNoWaitQuery = cli.bNoWaitQuery;
    }
    if (cli.uiSet & kNoDpi)
    {
        dst.bNoDpi = cli.bNoDpi;
    }
    if (cli.uiSet & kSoftwareCursor)
    {
        dst.bSoftwareCursor = cli.bSoftwareCursor;
    }
    if (cli.uiSet & kDisplayIni)
    {
        strcpy(dst.acDisplayIni, cli.acDisplayIni);
    }
    dst.uiSet |= cli.uiSet;
    dst.uiCliMask |= cli.uiSet;
}

void LoadIni(DisplaySettings& kSettings, const char* pcPath)
{
    char acFull[MAX_PATH];
    if (!FullPath(pcPath, acFull) || GetFileAttributesA(acFull) == INVALID_FILE_ATTRIBUTES)
    {
        return;
    }
    static const unsigned int auiKeys[] = {kAdapter, kAdapterName, kBorderless, kRefresh,
                                           kVsync,   kFps,         kNoWaitQuery, kNoDpi,
                                           kSoftwareCursor, kFov, kHudScale, kAnisotropy,
                                           kHudWidth};
    for (unsigned int i = 0; i < sizeof(auiKeys) / sizeof(auiKeys[0]); ++i)
    {
        char acValue[256];
        GetPrivateProfileStringA("Display", KeyName(auiKeys[i]), "\x7f", acValue, sizeof(acValue), acFull);
        acValue[sizeof(acValue) - 1] = '\0';
        if (strcmp(acValue, "\x7f") == 0)
        {
            continue;
        }
        SetFromText(kSettings, auiKeys[i], acValue, "display.ini");
    }
}

bool SaveIni(const DisplaySettings& kSettings, const char* pcPath, bool bGoodFrame)
{
    if (!bGoodFrame)
    {
        return false;
    }
    char acFull[MAX_PATH];
    char acTemp[MAX_PATH + 8];
    if (!FullPath(pcPath, acFull) || strlen(acFull) + 4 >= sizeof(acTemp))
    {
        return false;
    }
    sprintf(acTemp, "%s.tmp", acFull);
    SetFileAttributesA(acTemp, FILE_ATTRIBUTE_NORMAL);
    DeleteFileA(acTemp);
    CopyFileA(acFull, acTemp, FALSE);
    SetFileAttributesA(acTemp, FILE_ATTRIBUTE_NORMAL);
    bool bOk = true;
    char acValue[32];
    if (ShouldWrite(kSettings, kAdapter))
    {
        sprintf(acValue, "%u", kSettings.uiAdapter);
        bOk = PutKey("Adapter", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kAdapterName))
    {
        bOk = PutKey("AdapterName", kSettings.acAdapterName, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kBorderless))
    {
        bOk = PutKey("Borderless", kSettings.bBorderless ? "1" : "0", acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kRefresh))
    {
        sprintf(acValue, "%u", kSettings.uiRefresh);
        bOk = PutKey("Refresh", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kVsync))
    {
        sprintf(acValue, "%u", kSettings.uiVsync);
        bOk = PutKey("Vsync", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kFps))
    {
        sprintf(acValue, "%u", kSettings.uiFps);
        bOk = PutKey("Fps", acValue, acTemp) && bOk;
    }
    if ((kSettings.uiClear & kFps) != 0 && (kSettings.uiCliMask & kFps) == 0)
    {
        bOk = PutKey("Fps", 0, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kFov))
    {
        sprintf(acValue, "%u", kSettings.uiFov);
        bOk = PutKey("Fov", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kHudScale))
    {
        sprintf(acValue, "%u", kSettings.uiHudScale);
        bOk = PutKey("HudScale", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kHudWidth))
    {
        sprintf(acValue, "%u", kSettings.uiHudWidth);
        bOk = PutKey("HudWidth", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kAnisotropy))
    {
        sprintf(acValue, "%u", kSettings.uiAnisotropy);
        bOk = PutKey("Anisotropy", acValue, acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kNoWaitQuery))
    {
        bOk = PutKey("NoWaitQuery", kSettings.bNoWaitQuery ? "1" : "0", acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kNoDpi))
    {
        bOk = PutKey("NoDpi", kSettings.bNoDpi ? "1" : "0", acTemp) && bOk;
    }
    if (ShouldWrite(kSettings, kSoftwareCursor))
    {
        bOk = PutKey("SoftwareCursor", kSettings.bSoftwareCursor ? "1" : "0", acTemp) && bOk;
    }
    WritePrivateProfileStringA(0, 0, 0, acTemp);
    if (bOk)
    {
        bOk = MoveFileExA(acTemp, acFull, MOVEFILE_REPLACE_EXISTING) != 0;
    }
    if (!bOk)
    {
        DeleteFileA(acTemp);
    }
    return bOk;
}

bool DisplayIniPath(char* pcPath, unsigned int uiSize)
{
    if (uiSize < MAX_PATH)
    {
        return false;
    }
    if (gCliDisplay.acDisplayIni[0] != '\0')
    {
        return FullPath(gCliDisplay.acDisplayIni, pcPath);
    }
    DWORD dwLen = GetModuleFileNameA(0, pcPath, MAX_PATH);
    if (dwLen > 0 && dwLen < MAX_PATH)
    {
        char* pcSlash = strrchr(pcPath, '\\');
        if (pcSlash != 0 && strlen(pcPath) + 11 < MAX_PATH)
        {
            strcpy(pcSlash + 1, "display.ini");
            return true;
        }
    }
    return false;
}

bool SaveAdapter(unsigned int uiIndex, const char* pcName)
{
    char acPath[MAX_PATH];
    if (!DisplayIniPath(acPath, sizeof(acPath)))
    {
        return false;
    }
    DisplaySettings kSave;
    SetDefaults(kSave);
    char acValue[16];
    sprintf(acValue, "%u", uiIndex);
    if (!SetFromText(kSave, kAdapter, acValue, "lua"))
    {
        return false;
    }
    if (pcName == 0 || !SetFromText(kSave, kAdapterName, pcName, "lua"))
    {
        SetFromText(kSave, kAdapterName, "", "lua");
    }

    char acDiskAdapter[16];
    const unsigned int kDiskNameChars = sizeof(kSave.acAdapterName) + 1;
    char acDiskName[kDiskNameChars];
    GetPrivateProfileStringA("Display", "Adapter", "\x7f", acDiskAdapter, sizeof(acDiskAdapter),
                             acPath);
    GetPrivateProfileStringA("Display", "AdapterName", "\x7f", acDiskName, sizeof(acDiskName),
                             acPath);
    const bool bSame =
        strcmp(acDiskAdapter, acValue) == 0 && strcmp(acDiskName, kSave.acAdapterName) == 0;
    if (!bSame && !SaveIni(kSave, acPath, true))
    {
        return false;
    }

    gIniDisplay.uiAdapter = kSave.uiAdapter;
    strcpy(gIniDisplay.acAdapterName, kSave.acAdapterName);
    gIniDisplay.uiSet |= kAdapter | kAdapterName;
    return true;
}

bool LoadMaximized()
{
    char acPath[MAX_PATH];
    if (!DisplayIniPath(acPath, sizeof(acPath)))
    {
        return false;
    }
    char acValue[16];
    GetPrivateProfileStringA("Display", "Maximized", "0", acValue, sizeof(acValue), acPath);
    bool bMaximized = false;
    return ParseBool(acValue, bMaximized) && bMaximized;
}

void SaveMaximized(bool bMaximized)
{
    char acPath[MAX_PATH];
    if (DisplayIniPath(acPath, sizeof(acPath)))
    {
        PutKey("Maximized", bMaximized ? "1" : "0", acPath);
    }
}

static PendingAdapter sPendingAdapter;

void SetPendingAdapter(unsigned int uiIndex, const char* pcName)
{
    sPendingAdapter.uiIndex = uiIndex;
    sPendingAdapter.acName[0] = '\0';
    if (pcName != 0)
    {
        strncpy(sPendingAdapter.acName, pcName, sizeof(sPendingAdapter.acName) - 1);
        sPendingAdapter.acName[sizeof(sPendingAdapter.acName) - 1] = '\0';
    }
    sPendingAdapter.bSet = true;
}

void ClearPendingAdapter()
{
    sPendingAdapter.bSet = false;
    sPendingAdapter.uiIndex = 0;
    sPendingAdapter.acName[0] = '\0';
}

const PendingAdapter& GetPendingAdapter()
{
    return sPendingAdapter;
}

bool ValidateMenu(const MenuFields& kFields)
{
    return kFields.uiMode <= kModeMax && kFields.uiRefresh <= kRefreshMax &&
           kFields.uiVsync <= kVsyncMax && kFields.uiFps <= kFpsMax &&
           kFields.uiFov >= kFovMin && kFields.uiFov <= kFovMax &&
           kFields.uiHudScale >= kHudScaleMin && kFields.uiHudScale <= kHudScaleMax &&
           kFields.uiHudWidth <= kHudWidthMax &&
           ValidAnisotropy(kFields.uiAnisotropy);
}

void MenuFieldsFrom(const DisplaySettings& kSettings, MenuFields& kFields)
{
    kFields.uiMode = 0;
    kFields.uiRefresh = kSettings.uiRefresh;
    kFields.uiVsync = 0;
    kFields.bFpsAuto = (kSettings.uiSet & kFps) == 0;
    kFields.uiFps = kSettings.uiFps;
    kFields.bWaitQuery = !kSettings.bNoWaitQuery;
    kFields.uiFov = kSettings.uiFov;
    kFields.uiHudScale = kSettings.uiHudScale;
    kFields.uiHudWidth = kSettings.uiHudWidth;
    kFields.uiAnisotropy = kSettings.uiAnisotropy;
    kFields.bLiveOnly = false;
    kFields.bDefaults = false;
}

unsigned int MenuDiff(const DisplaySettings& kMark, const DisplaySettings& kNow)
{
    unsigned int uiMask = 0;
    if (kMark.bBorderless != kNow.bBorderless)
    {
        uiMask |= kBorderless;
    }
    if (kMark.uiRefresh != kNow.uiRefresh)
    {
        uiMask |= kRefresh;
    }
    if ((kMark.uiSet & kVsync) != (kNow.uiSet & kVsync) || kMark.uiVsync != kNow.uiVsync)
    {
        uiMask |= kVsync;
    }
    if ((kMark.uiSet & kFps) != (kNow.uiSet & kFps) || kMark.uiFps != kNow.uiFps)
    {
        uiMask |= kFps;
    }
    if (kMark.bNoWaitQuery != kNow.bNoWaitQuery)
    {
        uiMask |= kNoWaitQuery;
    }
    if (kMark.uiFov != kNow.uiFov)
    {
        uiMask |= kFov;
    }
    if (kMark.uiHudScale != kNow.uiHudScale)
    {
        uiMask |= kHudScale;
    }
    if (kMark.uiHudWidth != kNow.uiHudWidth)
    {
        uiMask |= kHudWidth;
    }
    if (kMark.uiAnisotropy != kNow.uiAnisotropy)
    {
        uiMask |= kAnisotropy;
    }
    return uiMask;
}

SaveResult SaveMenu(const DisplaySettings& kMark, const DisplaySettings& kNow, const char* pcPath, bool bGoodFrame, unsigned int& uiWritten)
{
    uiWritten = 0;
    const unsigned int uiMask = MenuDiff(kMark, kNow);
    if (uiMask != 0 && !bGoodFrame)
    {
        return kSaveDeferred;
    }
    if (uiMask == 0)
    {
        return kSaveOk;
    }
    DisplaySettings kSave;
    SetDefaults(kSave);
    char acValue[16];
    bool bOk = true;
    if (uiMask & kBorderless)
    {
        bOk = SetFromText(kSave, kBorderless, kNow.bBorderless ? "1" : "0", "menu") && bOk;
    }
    if (uiMask & kRefresh)
    {
        sprintf(acValue, "%u", kNow.uiRefresh);
        bOk = SetFromText(kSave, kRefresh, acValue, "menu") && bOk;
    }
    if (uiMask & kVsync)
    {
        sprintf(acValue, "%u", kNow.uiVsync);
        bOk = SetFromText(kSave, kVsync, acValue, "menu") && bOk;
    }
    if (uiMask & kFps)
    {
        if (kNow.uiSet & kFps)
        {
            sprintf(acValue, "%u", kNow.uiFps);
            bOk = SetFromText(kSave, kFps, acValue, "menu") && bOk;
        }
        else
        {
            kSave.uiClear |= kFps;
        }
    }
    if (uiMask & kNoWaitQuery)
    {
        bOk = SetFromText(kSave, kNoWaitQuery, kNow.bNoWaitQuery ? "1" : "0", "menu") && bOk;
    }
    if (uiMask & kFov)
    {
        sprintf(acValue, "%u", kNow.uiFov);
        bOk = SetFromText(kSave, kFov, acValue, "menu") && bOk;
    }
    if (uiMask & kHudScale)
    {
        sprintf(acValue, "%u", kNow.uiHudScale);
        bOk = SetFromText(kSave, kHudScale, acValue, "menu") && bOk;
    }
    if (uiMask & kHudWidth)
    {
        sprintf(acValue, "%u", kNow.uiHudWidth);
        bOk = SetFromText(kSave, kHudWidth, acValue, "menu") && bOk;
    }
    if (uiMask & kAnisotropy)
    {
        sprintf(acValue, "%u", kNow.uiAnisotropy);
        bOk = SetFromText(kSave, kAnisotropy, acValue, "menu") && bOk;
    }
    if (!bOk || !SaveIni(kSave, pcPath, bGoodFrame))
    {
        return kSaveFailed;
    }
    if (uiMask & kBorderless)
    {
        gIniDisplay.bBorderless = kSave.bBorderless;
    }
    if (uiMask & kRefresh)
    {
        gIniDisplay.uiRefresh = kSave.uiRefresh;
    }
    if (uiMask & kVsync)
    {
        gIniDisplay.uiVsync = kSave.uiVsync;
    }
    if (uiMask & kFps)
    {
        gIniDisplay.uiFps = (kNow.uiSet & kFps) ? kSave.uiFps : 0;
    }
    if (uiMask & kNoWaitQuery)
    {
        gIniDisplay.bNoWaitQuery = kSave.bNoWaitQuery;
    }
    if (uiMask & kFov)
    {
        gIniDisplay.uiFov = kSave.uiFov;
    }
    if (uiMask & kHudScale)
    {
        gIniDisplay.uiHudScale = kSave.uiHudScale;
    }
    if (uiMask & kHudWidth)
    {
        gIniDisplay.uiHudWidth = kSave.uiHudWidth;
    }
    if (uiMask & kAnisotropy)
    {
        gIniDisplay.uiAnisotropy = kSave.uiAnisotropy;
    }
    gIniDisplay.uiSet |= uiMask;
    gIniDisplay.uiSet &= ~kSave.uiClear;
    uiWritten = uiMask;
    return kSaveOk;
}

void Init()
{
    SetDefaults(gIniDisplay);
    char acPath[MAX_PATH];
    if (DisplayIniPath(acPath, sizeof(acPath)))
    {
        LoadIni(gIniDisplay, acPath);
    }
    gDisplay = gIniDisplay;
    Merge(gDisplay, gCliDisplay);
}

}
