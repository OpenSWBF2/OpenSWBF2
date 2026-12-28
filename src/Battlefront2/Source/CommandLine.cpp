#include <windows.h>
#include <errno.h>
#include <stdarg.h>
#include <math.h>
#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "GameMovie.h"
#include "RedEngineFL/Graphics/PC/pcDisplaySettings.h"
#include "RedEngineFL/Graphics/PC/pcRenderTier.h"
#include "pcCrash.h"
#include "RedEngineFL/Util/RedLog.h"
#include "RedEngineFL/Util/RedWarning.h"

#include "CommandLine.h"
#include "RiderLink.h"
#include "LocalLimits.h"
#include "FLInputManager.h"
#include "GameLoop.h"
#include "GameSoundEngine.h"
#include "GameState.h"
#include "HUDManager.h"
#include "LuaCallbacks_Options.h"
#include "Mods.h"
#include "NetSetup.h"
#include "NetGame.h"
#include "NetDrag.h"
#include "ShellLoop.h"
#include "PebbleFL/Common/PblHashTable.h"
#include "PebbleFL/Common/PblUnicode.h"

#include "RedEngineFL/input/pc/pcRedInputManager.h"
#include "RedEngineFL/Interface/RedFont.h"
#include "RedEngineFL/Util/RedLocalizeDB.h"
#include "PebbleFL/Common/PblMath.h"
#include "CollisionDump.h"
#include "SoldierTrace.h"

// GLOBAL: SWBF2 0x01e3073c
// gGamespyAutoName
char gGamespyAutoName[32];
// GLOBAL: SWBF2 0x01e30760
char gGamespyAutoConnectAddr[64];
// GLOBAL: SWBF2 0x01e307a0
char gGamespyAutoPassStr[128];
// GLOBAL: SWBF2 0x01e30820
// gGamespyAutoEmail
char gGamespyAutoEmail[64];
// GLOBAL: SWBF2 0x01e30860
// gGamespyAutoPPass
char gGamespyAutoPPass[32];
// GLOBAL: SWBF2 0x01e30880
unsigned int gGamespyAutoPass;
// GLOBAL: SWBF2 0x01e30736
bool gBootLagger;
bool gShowLoadSpam;
// GLOBAL: SWBF2 0x01e3075c
bool gLogFinalScore;
bool gExitOnGameOver;
bool gNoVictory;
int gDigestTrace;
char SoldierTrace::gTracePath[SoldierTrace::kPathSize];
char SoldierTrace::gScriptPath[SoldierTrace::kPathSize];
char CollisionDump::gScanPath[CollisionDump::kPathSize];
char CollisionDump::gDumpPath[CollisionDump::kPathSize];
float CollisionDump::gDumpRect[4];
int gDigestDetail;
char gLayoutDumpPath[260];
char gLayoutDumpScreen[64];
int gLayoutDumpTurn;
char gUiDumpDir[260];
char gUiDumpList[1024];
char gUiDumpState[260];
bool gUiDumpShow;
bool gUiDumpFrame;
bool gUiDumpHidden;
unsigned int gUiDumpUpdates;
char* gUiDumpStateBuf;
unsigned int gUiDumpStateSize;
int gSoakTurns;
char gEawCampaign[128];
char gEawFaction[64];
int gEawSpeed = 2;
bool gMissionOnCommandLine;
bool gFactoryLog;
bool gNoFocusPause;
bool gAllowUploads = LocalLimits::kUploadsDefault;
bool gSeedSet;
unsigned int gSeed;
static bool sbNoVictoryNetLogged;
static unsigned int suTestOnlyIgnored;
static bool sbFixedFunctionIgnored;
int gSaveTestMode;
int gSaveTestType;
char gSaveTestName[16];
static char const* const sapcTestOnlyArgs[] = { "perturbheap", "repeatmission", "shellfirst", "exitonmovieclose",
    "digestdetail", "savetest", "handsoff", "movietest", "movieloops", "movielocal",
    "movieskip", "moviefault", "autotest" };
bool gAutoTestRequested;
char gAutoTestFilter[512];
#ifndef OPENSWBF2_RIDERLINK
bool gLinkSwitchIgnored;
#endif
// GLOBAL: SWBF2 0x007e6310
int gBootLaggerPing = 300;

// GLOBAL: SWBF2 0x007e69c9

bool sLoadNestedLevels = true;

// GLOBAL: SWBF2 0x007e666d
bool GameMovie::sUseMovies = true;

// GLOBAL: SWBF2 0x01e57a10
char Destination[16];

namespace PlayerPrefs
{
    // GLOBAL: SWBF2 0x007e9030
    int gDefaultDifficulty = 2;
}
namespace PlayerPrefs
{
    // GLOBAL: SWBF2 0x007e9034
    int gDefaultTeamNum = 1;
}

extern bool pcWindowed;
bool pcCliWindowed;
extern bool pcEnableLogging;
extern bool pcPostInstall;
extern int pcWidth;
extern int pcHeight;

extern int journalMode;

extern bool dragEnabled;
extern bool netAutoAim;
extern bool netHiRes;
extern bool gNoPregame;
extern bool netWaitLate;
extern bool netHeroesEnabled;
extern bool gShowAllSessions;
extern bool netFrameLock;
extern bool gAIOptionEnabled;
extern bool gNoAIRespawn;
extern bool gSoundWarningEnabled;
extern bool gProfileOptionEnabled;
extern bool netAutoAssignTeamsOriginalSetting;
namespace AIDifficulty
{
    extern bool gAutoBalanceEnabled;
}
extern bool gCentreSpeakerEnhancement;

extern bool netIsOneWorld;

extern bool netAutoAssignTeams;
extern bool gUseValues;

extern bool netTeamDamage;
extern bool netShowNames;
extern int dragLoss;
extern int dragLatency;
extern int dragJitter;
extern int netHeroRuleRespawnVal;
extern int netVoiceMode;
extern int netThrottle;
extern int gAutoNetPlayers;
extern int gSpawnInvicibility;
namespace GameSoundEngine
{
    extern int gSamplerate;
}
namespace GameSoundEngine
{
    extern int gMaxVoices;
}
namespace GameSoundEngine
{
    extern float gSoftMixerBufferSizeMs;
}

extern int dragBandwidth;
extern int netHeroRuleTeam;
extern int netHeroRuleUnlock;
extern int netHeroRuleUnlockVal;
extern int netHeroRulePlayer;
extern int netHeroRuleRespawn;
extern int netUpdateSize;
extern int netPlayerLimit;
extern int netHostedPlayerLimit;
extern int netNumBots;
extern int netDedicatedPlayerLimit;
extern int autoNetPlayers;
extern int netFPS;
extern float gGameSlice;

void AddAutoNetMission(char const* pcArg, int iA, int iB);
namespace PlayerProfile
{
    void SetSafeMode();
}
void SetNetAwardsEnabled(int);




static bool NextCommandToken(char const* pcLine, int* piPos, int* piStart, int* piLen, bool* pbQuoted)
{
    int i = *piPos;
    while (pcLine[i] == ' ' || pcLine[i] == ',')
    {
        ++i;
    }
    if (pcLine[i] == '\0')
    {
        *piPos = i;
        return false;
    }
    int iStart = i;
    int iLen = 0;
    const bool bQuoted = pcLine[i] == '"';
    if (bQuoted)
    {
        ++i;
        iStart = i;
        while ((pcLine[i] != '\0' && pcLine[i] != '"') || (pcLine[i] == '"' && pcLine[i - 1] == '\\'))
        {
            ++i;
        }
        iLen = i - iStart;
        if (pcLine[i] == '"')
        {
            ++i;
        }
    }
    else
    {
        while (pcLine[i] != '\0' && pcLine[i] != ' ' && pcLine[i] != ',')
        {
            ++i;
        }
        iLen = i - iStart;
    }
    if (pcLine[i] != '\0')
    {
        ++i;
    }
    *piPos = i;
    *piStart = iStart;
    *piLen = iLen;
    *pbQuoted = bQuoted;
    return true;
}

int CommandLineRepeatCount(char const* pcVal, int iLen)
{
    if (iLen <= 0)
    {
        return -1;
    }
    int iCount = 0;
    for (int i = 0; i < iLen; ++i)
    {
        if (pcVal[i] < '0' || pcVal[i] > '9')
        {
            return -1;
        }
        if (iCount < 17)
        {
            iCount = iCount * 10 + (pcVal[i] - '0');
        }
    }
    return iCount < 1 ? 1 : iCount > 16 ? 16 : iCount;
}

bool FindNextCommandLineArg(char const* pcLine, char const* pcName, int* piPos, char const** ppcVal, int* piLen,
                            bool bKeepSwitch)
{
    const int iNameLen = (int)strlen(pcName);
    int iPos = *piPos;
    int iStart = 0;
    int iLen = 0;
    bool bQuoted = false;
    *ppcVal = 0;
    *piLen = 0;
    while (NextCommandToken(pcLine, &iPos, &iStart, &iLen, &bQuoted))
    {
        const char c = pcLine[iStart];
        if ((c == '/' || c == '-' || c == '+') && iLen == iNameLen &&
            _strnicmp(pcLine + iStart + 1, pcName + 1, iNameLen - 1) == 0)
        {
            const int iBeforeValue = iPos;
            int iValStart = iPos;
            int iValLen = 0;
            bool bValQuoted = false;
            NextCommandToken(pcLine, &iPos, &iValStart, &iValLen, &bValQuoted);
            *ppcVal = pcLine + iValStart;
            *piLen = iValLen;
            *piPos = bKeepSwitch && iValLen > 0 && pcLine[iValStart] == '-' ? iBeforeValue : iPos;
            return true;
        }
    }
    return false;
}

bool FindCommandLineArg(char const* pcLine, char const* pcName, char const** ppcVal, int* piLen)
{
    int iPos = 0;
    return FindNextCommandLineArg(pcLine, pcName, &iPos, ppcVal, piLen);
}

// FUNCTION: SWBF2 0x004795a0
void ParseCommandLine(char const* pcAppName, char const* pcCmdLine)
{

    char* apcArgv[256];
    memset(apcArgv, 0, sizeof(apcArgv));
    char szCmdLine[0x800] = "";
    char szArgv0[0x100] = "";

    (void)pcAppName;
    strlcat(szArgv0, "", sizeof(szArgv0));
    strlcat(szCmdLine, pcCmdLine, sizeof(szCmdLine));

    int iArgc = 1;
    int iPos = 0;
    int iStart = 0;
    int iLen = 0;
    bool bQuoted = false;

    while (iArgc < 256 && NextCommandToken(szCmdLine, &iPos, &iStart, &iLen, &bQuoted))
    {
        apcArgv[iArgc++] = &szCmdLine[iStart];

        for (int j = iStart; bQuoted && j < iStart + iLen; ++j)
        {
            if (szCmdLine[j] == '"' && szCmdLine[j - 1] == '\\')
            {
                szCmdLine[j - 1] = '_';
                szCmdLine[j] = '_';
            }
        }

        szCmdLine[iStart + iLen] = '\0';
    }

    apcArgv[0] = szArgv0;

    ParseCommandLine(iArgc, apcArgv);
}

bool NoVictoryActive()
{
    if (!gNoVictory)
    {
        return false;
    }
    if (!NetGame::IsEnabled())
    {
        return true;
    }
    if (!sbNoVictoryNetLogged)
    {
        sbNoVictoryNetLogged = true;
        LOG(LogCore, Warning, "-novictory is ignored in a network game");
    }
    return false;
}

bool TestOnlyArgIgnored(int i, char const** ppcName)
{
    if (i < 0 || i >= (int)(sizeof(sapcTestOnlyArgs) / sizeof(sapcTestOnlyArgs[0])))
    {
        return false;
    }
    *ppcName = (suTestOnlyIgnored & (1u << i)) != 0 ? sapcTestOnlyArgs[i] : 0;
    return true;
}

bool FixedFunctionArgIgnored()
{
    return sbFixedFunctionIgnored;
}

static void NoteTestOnlyArg(int i)
{
#ifdef OPENSWBF2_TEST
    (void)i;
#else
    suTestOnlyIgnored |= 1u << i;
#endif
}

bool SaveTestNameOk(char const* pcName)
{
    const size_t uLen = strlen(pcName);
    if (uLen < 1 || uLen >= sizeof(gSaveTestName))
    {
        return false;
    }
    for (size_t i = 0; i < uLen; ++i)
    {
        const char c = pcName[i];
        const bool bOk = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
                         c == '-';
        if (!bOk)
        {
            return false;
        }
    }
    return true;
}

static int ParseSaveTestArgs(char** const apcArgs, int iCount)
{
    if (iCount >= 1 && _stricmp(apcArgs[0], "write") == 0)
    {
#ifdef OPENSWBF2_TEST
        gSaveTestMode = 1;
        gSaveTestType = 0;
        gSaveTestName[0] = 0;
#endif
        return 1;
    }
    if (iCount >= 1 && _stricmp(apcArgs[0], "load") == 0)
    {
        int iUsed = 1;
        while (iUsed < iCount && iUsed < 3 && apcArgs[iUsed][0] != '-')
        {
            ++iUsed;
        }
        if (iUsed == 3 && (strcmp(apcArgs[1], "1") == 0 || strcmp(apcArgs[1], "3") == 0) &&
            SaveTestNameOk(apcArgs[2]))
        {
#ifdef OPENSWBF2_TEST
            gSaveTestMode = 2;
            gSaveTestType = apcArgs[1][0] - '0';
            strcpy(gSaveTestName, apcArgs[2]);
#endif
            return iUsed;
        }
        LOG(LogCore, Warning, "-savetest load needs a type 1 or 3 and a name of 1 to 15 letters, digits, _ or -, ignored");
        return iUsed;
    }
    LOG(LogCore, Warning, "-savetest needs write or load, ignored");
    return 0;
}

static bool MovieNameChar(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
}

static bool ParseMovieTestArg(char const* pcValue)
{
    if (!pcValue)
    {
        return false;
    }
    char const* pcSeg = strchr(pcValue, ':');
    char const* pcFrames = pcSeg ? strchr(pcSeg + 1, ':') : 0;
    if (!pcFrames)
    {
        return false;
    }
    const size_t uFileLen = (size_t)(pcSeg - pcValue);
    if (uFileLen < 5 || uFileLen >= sizeof(gMovieTestFile) || _strnicmp(pcSeg - 4, ".mvs", 4) != 0)
    {
        return false;
    }
    for (size_t i = 0; i < uFileLen - 4; ++i)
    {
        if (!MovieNameChar(pcValue[i]))
        {
            return false;
        }
    }
    char acSeg[64];
    const size_t uSegLen = (size_t)(pcFrames - pcSeg - 1);
    if (uSegLen < 1 || uSegLen >= sizeof(acSeg))
    {
        return false;
    }
    memcpy(acSeg, pcSeg + 1, uSegLen);
    acSeg[uSegLen] = 0;
    unsigned int uSegment = 0;
    if (uSegLen >= 2 && acSeg[0] == '0' && (acSeg[1] == 'x' || acSeg[1] == 'X'))
    {
        if (uSegLen > 10)
        {
            return false;
        }
        char* pcEnd = 0;
        uSegment = (unsigned int)strtoul(acSeg + 2, &pcEnd, 16);
        if (*pcEnd || pcEnd == acSeg + 2)
        {
            return false;
        }
    }
    else
    {
        for (size_t i = 0; i < uSegLen; ++i)
        {
            if (!MovieNameChar(acSeg[i]))
            {
                return false;
            }
        }
        uSegment = PblHash(acSeg);
    }
    char* pcEnd = 0;
    const unsigned long ulFrames = strtoul(pcFrames + 1, &pcEnd, 10);
    if (pcEnd == pcFrames + 1 || *pcEnd || pcFrames[1] == '-' || pcFrames[1] == '+' || ulFrames < 1 ||
        ulFrames > 100000ul)
    {
        return false;
    }
#ifdef OPENSWBF2_TEST
    memcpy(gMovieTestFile, pcValue, uFileLen);
    gMovieTestFile[uFileLen] = 0;
    gMovieTestSegment = uSegment;
    gMovieTestFrames = (int)ulFrames;
#else
    (void)uSegment;
#endif
    return true;
}

static void ExitUiDump(int iCode, const char* pcFmt, ...)
{
    char acWhy[512];
    va_list kArgs;
    va_start(kArgs, pcFmt);
    _vsnprintf(acWhy, sizeof(acWhy) - 1, pcFmt, kArgs);
    va_end(kArgs);
    acWhy[sizeof(acWhy) - 1] = 0;
    if (pcEnableLogging)
    {
        RedWarning::SetLogFileOverwrite(false);
        RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_FILE,
                                             (RedWarning::RED_ERROR_SEVERITY)RedLog::MinVerbosity());
    }
    LOG(LogCore, Error, "%s", acWhy);
    _exit(iCode);
}

static void RefuseUiDump(const char* pcWhy)
{
    ExitUiDump(2, "%s", pcWhy);
}

bool UiDumpNameOk(const char* pcName, size_t uLen)
{
    if (uLen == 0 || uLen > 63)
    {
        return false;
    }
    for (size_t u = 0; u < uLen; ++u)
    {
        const char c = pcName[u];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'))
        {
            return false;
        }
    }
    return true;
}

bool UiDumpItemOk(const char* pcItem, size_t uLen, size_t* puBase, unsigned int* puRepeat)
{
    const char* pcStar = (const char*)memchr(pcItem, '*', uLen);
    const size_t uBase = pcStar ? (size_t)(pcStar - pcItem) : uLen;
    unsigned int uRepeat = 1;
    if (pcStar)
    {
        const size_t uDigits = uLen - uBase - 1;
        if (uDigits < 1 || uDigits > 2 || pcStar[1] == '0')
        {
            return false;
        }
        uRepeat = 0;
        for (size_t u = 1; u <= uDigits; ++u)
        {
            if (pcStar[u] < '0' || pcStar[u] > '9')
            {
                return false;
            }
            uRepeat = uRepeat * 10 + (unsigned int)(pcStar[u] - '0');
        }
    }
    const char* pcDot = (const char*)memchr(pcItem, '.', uBase);
    const size_t uScreen = pcDot ? (size_t)(pcDot - pcItem) : uBase;
    if (!UiDumpNameOk(pcItem, uScreen) || (pcDot && !UiDumpNameOk(pcDot + 1, uBase - uScreen - 1)))
    {
        return false;
    }
    if (puBase)
    {
        *puBase = uBase;
    }
    if (puRepeat)
    {
        *puRepeat = uRepeat;
    }
    return true;
}

static void CheckUiDumpList(const char* pcList)
{
    if (strcmp(pcList, "all-shell") == 0 || strcmp(pcList, "all-mission") == 0)
    {
        return;
    }
    const char* pcItem = pcList;
    for (;;)
    {
        const char* pcItemEnd = strchr(pcItem, ',');
        const size_t uLen = pcItemEnd ? (size_t)(pcItemEnd - pcItem) : strlen(pcItem);
        size_t uBase = 0;
        if (!UiDumpItemOk(pcItem, uLen, &uBase, 0))
        {
            RefuseUiDump("-uidump needs <outdir> <screen[.Popup][*N][,screen...] | all-shell | all-mission>");
        }
        for (const char* pcPrev = pcList; pcPrev < pcItem;)
        {
            const char* pcPrevEnd = strchr(pcPrev, ',');
            size_t uPrevBase = 0;
            UiDumpItemOk(pcPrev, (size_t)(pcPrevEnd - pcPrev), &uPrevBase, 0);
            if (uPrevBase == uBase && _strnicmp(pcPrev, pcItem, uBase) == 0)
            {
                ExitUiDump(2, "-uidump: duplicate screen %.*s, use %.*s*N to repeat it", (int)uBase, pcItem,
                           (int)uBase, pcItem);
            }
            pcPrev = pcPrevEnd + 1;
        }
        if (!pcItemEnd)
        {
            return;
        }
        pcItem = pcItemEnd + 1;
    }
}

static bool UiDumpFinalPath(HANDLE hFile, wchar_t* pwcOut, DWORD uCount)
{
    const DWORD uLen = GetFinalPathNameByHandleW(hFile, pwcOut, uCount, FILE_NAME_NORMALIZED);
    return uLen > 0 && uLen < uCount;
}

static bool UiDumpUnderW(const wchar_t* pwcPath, const wchar_t* pwcDir)
{
    const size_t uLen = wcslen(pwcDir);
    return uLen > 0 && _wcsnicmp(pwcPath, pwcDir, uLen) == 0 && (pwcPath[uLen] == L'\\' || pwcPath[uLen] == L'/');
}

static bool UiDumpUnderA(const char* pcPath, const char* pcDir)
{
    const size_t uLen = strlen(pcDir);
    return uLen > 0 && _strnicmp(pcPath, pcDir, uLen) == 0 && (pcPath[uLen] == '\\' || pcPath[uLen] == '/');
}

static void CheckUiDumpState(const char* pcPath)
{
    const bool bDrive = ((pcPath[0] >= 'a' && pcPath[0] <= 'z') || (pcPath[0] >= 'A' && pcPath[0] <= 'Z')) &&
                        pcPath[1] == ':' && (pcPath[2] == '\\' || pcPath[2] == '/');
    const bool bUnc = (pcPath[0] == '\\' || pcPath[0] == '/') && (pcPath[1] == '\\' || pcPath[1] == '/');
    if (!bDrive && !bUnc)
    {
        RefuseUiDump("-uistate needs an absolute path");
    }
    HANDLE hFile = CreateFileA(pcPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        RefuseUiDump("-uistate file cannot be opened");
    }
    LARGE_INTEGER kSize;
    if (!GetFileSizeEx(hFile, &kSize))
    {
        RefuseUiDump("-uistate file size cannot be read");
    }
    if (kSize.QuadPart > (1 << 20))
    {
        RefuseUiDump("-uistate file is larger than 1 MiB");
    }
    BY_HANDLE_FILE_INFORMATION kInfo;
    if (!GetFileInformationByHandle(hFile, &kInfo))
    {
        RefuseUiDump("-uistate file information cannot be read");
    }
    if (kInfo.nNumberOfLinks != 1)
    {
        RefuseUiDump("-uistate file has more than one hard link");
    }
    wchar_t awcFinal[1024];
    if (!UiDumpFinalPath(hFile, awcFinal, 1024))
    {
        RefuseUiDump("-uistate path cannot be resolved");
    }
    const DWORD uSize = (DWORD)kSize.QuadPart;
    char* pcBuf = (char*)VirtualAlloc(0, (SIZE_T)uSize + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    DWORD uRead = 0;
    if (!pcBuf || (uSize && (!ReadFile(hFile, pcBuf, uSize, &uRead, 0) || uRead != uSize)))
    {
        RefuseUiDump("-uistate file cannot be read");
    }
    CloseHandle(hFile);
    gUiDumpStateBuf = pcBuf;
    gUiDumpStateSize = uSize;
    char acCwd[MAX_PATH];
    char acData[MAX_PATH + 8];
    char acFull[MAX_PATH];
    const DWORD uCwd = GetCurrentDirectoryA(MAX_PATH, acCwd);
    const DWORD uFull = GetFullPathNameA(pcPath, MAX_PATH, acFull, 0);
    if (uCwd == 0 || uCwd >= MAX_PATH || uFull == 0 || uFull >= MAX_PATH)
    {
        RefuseUiDump("-uistate path cannot be resolved");
    }
    _snprintf(acData, sizeof(acData), "%s\\data", acCwd);
    acData[sizeof(acData) - 1] = 0;
    wchar_t awcDataFinal[1024];
    awcDataFinal[0] = 0;
    HANDLE hData = CreateFileA(acData, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0, OPEN_EXISTING,
                               FILE_FLAG_BACKUP_SEMANTICS, 0);
    if (hData != INVALID_HANDLE_VALUE)
    {
        if (!UiDumpFinalPath(hData, awcDataFinal, 1024))
        {
            awcDataFinal[0] = 0;
        }
        CloseHandle(hData);
    }
    if (UiDumpUnderA(acFull, acData) || UiDumpUnderW(awcFinal, awcDataFinal))
    {
        RefuseUiDump("-uistate must not be under the data folder");
    }
}

static void OpenUiDumpDir(const char* pcDir)
{
    if (CreateDirectoryA(pcDir, 0))
    {
        return;
    }
    const DWORD uErr = GetLastError();
    const DWORD uAttr = GetFileAttributesA(pcDir);
    if (uErr != ERROR_ALREADY_EXISTS || uAttr == INVALID_FILE_ATTRIBUTES || !(uAttr & FILE_ATTRIBUTE_DIRECTORY))
    {
        ExitUiDump(3, "-uidump cannot create the output directory %s", pcDir);
    }
    char acFind[MAX_PATH + 4];
    _snprintf(acFind, sizeof(acFind), "%s\\*", pcDir);
    acFind[sizeof(acFind) - 1] = 0;
    WIN32_FIND_DATAA kFind;
    HANDLE hFind = FindFirstFileA(acFind, &kFind);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        ExitUiDump(3, "-uidump cannot read the output directory %s", pcDir);
    }
    bool bEmpty = true;
    do
    {
        if (strcmp(kFind.cFileName, ".") != 0 && strcmp(kFind.cFileName, "..") != 0)
        {
            bEmpty = false;
        }
    } while (bEmpty && FindNextFileA(hFind, &kFind));
    FindClose(hFind);
    if (!bEmpty)
    {
        RefuseUiDump("-uidump output directory is not empty");
    }
}

extern unsigned short* SAVE_DIRECTORY;

static void RedirectUiDumpSaves(const char* pcDir)
{
    static wchar_t sawcSaves[MAX_PATH];
    char acSaves[MAX_PATH];
    _snprintf(acSaves, sizeof(acSaves), "%s\\SaveGames", pcDir);
    acSaves[sizeof(acSaves) - 1] = 0;
    if (!CreateDirectoryA(acSaves, 0))
    {
        ExitUiDump(3, "-uidump cannot create %s", acSaves);
    }
    WIN32_FIND_DATAA kFind;
    HANDLE hFind = FindFirstFileA("SaveGames\\*", &kFind);
    if (hFind != INVALID_HANDLE_VALUE)
    {
        do
        {
            if (kFind.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))
            {
                continue;
            }
            char acFrom[MAX_PATH];
            char acTo[MAX_PATH];
            _snprintf(acFrom, sizeof(acFrom), "SaveGames\\%s", kFind.cFileName);
            acFrom[sizeof(acFrom) - 1] = 0;
            _snprintf(acTo, sizeof(acTo), "%s\\%s", acSaves, kFind.cFileName);
            acTo[sizeof(acTo) - 1] = 0;
            if (!CopyFileA(acFrom, acTo, TRUE) ||
                !SetFileAttributesA(acTo, GetFileAttributesA(acTo) & ~FILE_ATTRIBUTE_READONLY))
            {
                ExitUiDump(3, "-uidump cannot copy %s to %s", acFrom, acTo);
            }
        } while (FindNextFileA(hFind, &kFind));
        FindClose(hFind);
    }
    if (!MultiByteToWideChar(CP_ACP, 0, acSaves, -1, sawcSaves, MAX_PATH))
    {
        ExitUiDump(3, "-uidump cannot use %s", acSaves);
    }
    SAVE_DIRECTORY = (unsigned short*)sawcSaves;
}

static void RedirectUiDumpMods(const char* pcDir)
{
    char acMods[MAX_PATH];
    _snprintf(acMods, sizeof(acMods), "%s\\mods.ini", pcDir);
    acMods[sizeof(acMods) - 1] = 0;
    if (!CopyFileA("mods\\mods.ini", acMods, TRUE))
    {
        const DWORD uError = GetLastError();
        if (uError != ERROR_FILE_NOT_FOUND && uError != ERROR_PATH_NOT_FOUND)
        {
            ExitUiDump(3, "-uidump cannot copy mods\\mods.ini to %s", acMods);
        }
    }
    else if (!SetFileAttributesA(acMods, GetFileAttributesA(acMods) & ~FILE_ATTRIBUTE_READONLY))
    {
        ExitUiDump(3, "-uidump cannot use %s", acMods);
    }
    char acFull[MAX_PATH];
    wchar_t awcMods[MAX_PATH];
    const DWORD uFull = GetFullPathNameA(acMods, sizeof(acFull), acFull, 0);
    if (uFull == 0 || uFull >= sizeof(acFull) || !MultiByteToWideChar(CP_ACP, 0, acFull, -1, awcMods, MAX_PATH) ||
        !Mods::SetOverridesFile(awcMods))
    {
        ExitUiDump(3, "-uidump cannot use %s", acMods);
    }
}

static bool EawValueArg(int i, int iArgc, char** const apcArgv)
{
    return i + 1 < iArgc && apcArgv[i + 1][0] && apcArgv[i + 1][0] != '-' && apcArgv[i + 1][0] != '/' &&
           apcArgv[i + 1][0] != '+';
}

static void ApplyEaw(const char* pcCampaign, const char* pcFaction)
{
    if (!pcCampaign)
    {
        return;
    }
    if (!pcCampaign[0] || strlen(pcCampaign) >= sizeof(gEawCampaign) || strlen(pcFaction) >= sizeof(gEawFaction))
    {
        ExitUiDump(2, "-eawgc needs <campaign> [faction], campaign under %u and faction under %u characters",
                   (unsigned int)sizeof(gEawCampaign), (unsigned int)sizeof(gEawFaction));
    }
    strcpy(gEawCampaign, pcCampaign);
    strcpy(gEawFaction, pcFaction);
}

static void ApplyEawSpeed(const char* pcSpeed)
{
    if (!pcSpeed)
    {
        return;
    }
    if (pcSpeed[0] < '0' || pcSpeed[0] > '4' || pcSpeed[1])
    {
        ExitUiDump(2, "-eawspeed needs a speed index from 0 to 4");
    }
    gEawSpeed = pcSpeed[0] - '0';
}

static void ApplyUiDump(const char* pcDir, const char* pcList, const char* pcState, bool bShowGiven,
                        bool bFrameGiven)
{
    if (!pcDir)
    {
        if (bShowGiven || bFrameGiven || pcState)
        {
            RefuseUiDump("-uistate, -uidumpshow and -uidumpframe need -uidump");
        }
        return;
    }
    if (!pcDir[0] || strlen(pcDir) >= sizeof(gUiDumpDir) || !pcList[0] || strlen(pcList) >= sizeof(gUiDumpList))
    {
        RefuseUiDump("-uidump needs <outdir> <screen[.Popup][*N][,screen...] | all-shell | all-mission>");
    }
    if (strlen(pcDir) > MAX_PATH - 96)
    {
        RefuseUiDump("-uidump output directory path is too long");
    }
    CheckUiDumpList(pcList);
    if (pcWidth <= 0 || pcHeight <= 0)
    {
        RefuseUiDump("-uidump needs -resolution W H");
    }
    if (pcState && (!pcState[0] || strlen(pcState) >= sizeof(gUiDumpState)))
    {
        RefuseUiDump("-uistate needs <absolute path of a .lua file>");
    }
    if (!(DisplayCfg::gCliDisplay.uiSet & DisplayCfg::kDisplayIni))
    {
        RefuseUiDump("-uidump needs -displayini <run dir file>");
    }
    const bool bGalactic = strcmp(pcList, "galactic") == 0;
    if (bGalactic != (gEawCampaign[0] != 0))
    {
        RefuseUiDump("-uidump galactic and -eawgc need each other");
    }
    if (bGalactic && (bFrameGiven || !pcState))
    {
        RefuseUiDump("-uidump galactic needs -uistate <step file> and writes no frames");
    }
    if (g_bNoRender || (!bGalactic && RenderTier::GetRenderer() != RenderTier::PC_RENDERER_D3D11))
    {
        RefuseUiDump("-uidump needs the D3D11 renderer");
    }
    if (pcState)
    {
        CheckUiDumpState(pcState);
        strcpy(gUiDumpState, pcState);
    }
    OpenUiDumpDir(pcDir);
    RedirectUiDumpSaves(pcDir);
    RedirectUiDumpMods(pcDir);
    strcpy(gUiDumpDir, pcDir);
    strcpy(gUiDumpList, pcList);
    gUiDumpShow = bShowGiven;
    gUiDumpFrame = bFrameGiven;
    gUiDumpHidden = !bShowGiven;
    gUiDumpUpdates = 0;
    pcWindowed = true;
    pcCliWindowed = true;
    gNoFocusPause = true;
    if (!(g_fFixedRate > 0.0f))
    {
        g_fFixedRate = 30.0f;
    }
    if (!gSeedSet)
    {
        gSeedSet = true;
        gSeed = 1;
    }
}

// FUNCTION: SWBF2 0x00479740
void ParseCommandLine(int iArgc, char** const apcArgv)
{

    char acBuf[0x80];
    memset(acBuf, 0, sizeof(acBuf));
    _snprintf(acBuf, 0x7F, "%i Arguments Found\n", iArgc - 1);

    HUD::gScreenGroupEditEnabled = false;
    gNoVictory = false;
    gSoakTurns = 0;
    gDigestDetail = 0;
    gSaveTestMode = 0;
    gSaveTestType = 0;
    gSaveTestName[0] = 0;
    gMovieTestFile[0] = 0;
    gMovieTestSegment = 0;
    gMovieTestFrames = 0;
    gMovieLoops = 0;
    gMovieLocal = false;
    gMovieSkip = 0;
    gMovieFault = 0;
    gAutoTestRequested = false;
    gAutoTestFilter[0] = 0;
    RenderTier::SetFogOrder(RenderTier::kePcFogOrderDefault);
    RenderTier::SetRenderer(RenderTier::kePcRendererDefault);
    RenderTier::SetD3D11Debug(false);
    RenderTier::SetRendererRefused(false);
#ifdef OPENSWBF2_TEST
    RenderTier::SetRetailShaders(false);
#endif
    gMissionOnCommandLine = false;
    sbNoVictoryNetLogged = false;
    suTestOnlyIgnored = 0;
    sbFixedFunctionIgnored = false;
#ifndef OPENSWBF2_RIDERLINK
    gLinkSwitchIgnored = false;
#endif
    gUiDumpDir[0] = 0;
    gUiDumpList[0] = 0;
    gUiDumpState[0] = 0;
    gUiDumpShow = false;
    gUiDumpFrame = false;
    gUiDumpHidden = false;
    const char* pcUiDumpDir = 0;
    const char* pcUiDumpList = 0;
    const char* pcUiDumpState = 0;
    bool bUiDumpShow = false;
    bool bUiDumpFrame = false;
    bool bNamed = false;
    gEawCampaign[0] = 0;
    gEawFaction[0] = 0;
    const char* pcEawCampaign = 0;
    const char* pcEawFaction = "";
    const char* pcEawSpeed = 0;
    gEawSpeed = 2;

    for (int i = 1; i < iArgc; ++i)
    {
        _snprintf(acBuf, 0x7F, "Arg %i: %s\n", i, apcArgv[i]);

        char* pcArg = apcArgv[i];
        if (pcArg[0] != '/' && pcArg[0] != '-' && pcArg[0] != '+')
        {
            gMissionOnCommandLine = true;

            if (autoNetEnabled)
            {
                int iA = 0;
                int iB = 0;
                if (++i < iArgc)
                {
                    iA = atoi(apcArgv[i]);
                    if (iA)
                    {
                        iB = atoi(apcArgv[++i]);
                    }
                    else
                    {
                        --i;
                    }
                }
                AddAutoNetMission(pcArg, iA, iB);
            }
            else
            {
                GameLoop::SetNextMission(pcArg);
                FLInputManager::Instance()->SetAutoAcquire(true);
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "DecompCONMinutes") == 0)
        {
            if (i + 1 < iArgc)
            {
                const char* value = apcArgv[++i];
                const int slot = (int)Lua_Callbacks::gCurRules;
                if (strcmp(value, "5") == 0 && slot >= 0 && slot <= 4)
                {
                    Lua_Callbacks::gCONMaxTimeLimit[slot] = 5;
                }
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "log") == 0)
        {
            if (i + 1 < iArgc)
            {
                const char* pcPath = apcArgv[++i];
                if (strlen(pcPath) >= MAX_PATH)
                {
                    LOG(LogCore, Warning, "-log path too long, ignored");
                }
                else
                {
                    RedWarning::SetLogFileName(pcPath);
                    pcCrash::SetLogPath(RedWarning::GetLogFileName());
                    pcEnableLogging = true;
                }
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "logkeep") == 0)
        {
            if (i + 1 < iArgc)
            {
                RedWarning::SetLogFileKeep(Clamp(atoi(apcArgv[++i]), 0, 99));
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "seed") == 0)
        {
            if (i + 1 < iArgc)
            {
                gSeed = strtoul(apcArgv[++i], 0, 10);
                gSeedSet = true;
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "exitongameover") == 0)
        {
            gExitOnGameOver = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "novictory") == 0)
        {
            gNoVictory = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "digesttrace") == 0)
        {
            const char* pcValue = i + 1 < iArgc ? apcArgv[i + 1] : 0;
            char* pcEnd = 0;
            unsigned long ulValue = pcValue ? strtoul(pcValue, &pcEnd, 10) : 0;
            if (!pcValue || pcValue[0] == '-' || pcEnd == pcValue || *pcEnd)
            {
                LOG(LogCore, Warning, "-digesttrace needs a number, ignored");
            }
            else
            {
                ++i;
                gDigestTrace = ulValue > 100000ul ? 100000 : (int)ulValue;
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "soldiertrace") == 0)
        {
            if (i + 1 < iArgc)
            {
                strlcpy(SoldierTrace::gTracePath, apcArgv[++i], sizeof(SoldierTrace::gTracePath));
            }
            else
            {
                LOG(LogCore, Warning, "-soldiertrace needs a file, ignored");
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "collisionscan") == 0)
        {
            if (i + 1 < iArgc)
            {
                strlcpy(CollisionDump::gScanPath, apcArgv[++i], sizeof(CollisionDump::gScanPath));
            }
            else
            {
                LOG(LogCore, Warning, "-collisionscan needs a file, ignored");
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "collisiondump") == 0)
        {
            float afRect[4];
            bool bValid = i + 5 < iArgc;
            for (int j = 0; bValid && j < 4; ++j)
            {
                char* pcEnd = 0;
                afRect[j] = (float)strtod(apcArgv[i + 2 + j], &pcEnd);
                bValid = pcEnd != apcArgv[i + 2 + j] && !*pcEnd && afRect[j] == afRect[j] && fabsf(afRect[j]) < 1.0e7f;
            }
            if (bValid)
            {
                bValid = afRect[0] < afRect[2] && afRect[1] < afRect[3] && afRect[2] - afRect[0] <= 1024.0f &&
                         afRect[3] - afRect[1] <= 1024.0f;
            }
            if (!bValid)
            {
                LOG(LogCore, Error, "-collisiondump needs <file> <x0> <z0> <x1> <z1>, x0 < x1, z0 < z1, each side at most 1024 m");
                _exit(2);
            }
            strlcpy(CollisionDump::gDumpPath, apcArgv[i + 1], sizeof(CollisionDump::gDumpPath));
            memcpy(CollisionDump::gDumpRect, afRect, sizeof(afRect));
            i += 5;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "layoutdump") == 0)
        {
            const bool bArgs = i + 3 < iArgc;
            const char* pcFile = bArgs ? apcArgv[i + 1] : "";
            const char* pcTurn = bArgs ? apcArgv[i + 2] : "";
            const char* pcScreen = bArgs ? apcArgv[i + 3] : "";
            char* pcEnd = 0;
            const unsigned long ulTurn = strtoul(pcTurn, &pcEnd, 10);
            if (!bArgs || pcTurn[0] < '0' || pcTurn[0] > '9' || *pcEnd || ulTurn == 0 ||
                ulTurn > 100000ul || !pcFile[0] || strlen(pcFile) >= sizeof(gLayoutDumpPath) ||
                !pcScreen[0] || (pcScreen[0] == '-' && pcScreen[1]) ||
                strlen(pcScreen) >= sizeof(gLayoutDumpScreen))
            {
                LOG(LogCore, Error,
                    "-layoutdump needs <file> <turn from 1 to 100000> <screen name, or - for any>");
                _exit(2);
            }
            if (remove(pcFile) != 0 && errno != ENOENT)
            {
                LOG(LogCore, Error, "Layout dump: cannot remove the old %s", pcFile);
                _exit(3);
            }
            strcpy(gLayoutDumpPath, pcFile);
            gLayoutDumpTurn = (int)ulTurn;
            strcpy(gLayoutDumpScreen, strcmp(pcScreen, "-") == 0 ? "" : pcScreen);
            i += 3;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "uidump") == 0)
        {
            const bool bArgs = i + 2 < iArgc;
            pcUiDumpDir = bArgs ? apcArgv[i + 1] : "";
            pcUiDumpList = bArgs ? apcArgv[i + 2] : "";
            i += bArgs ? 2 : 0;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "eawgc") == 0)
        {
            pcEawCampaign = EawValueArg(i, iArgc, apcArgv) ? apcArgv[++i] : "";
            pcEawFaction = pcEawCampaign[0] && EawValueArg(i, iArgc, apcArgv) ? apcArgv[++i] : "";
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "eawspeed") == 0)
        {
            pcEawSpeed = i + 1 < iArgc ? apcArgv[++i] : "";
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "uistate") == 0)
        {
            pcUiDumpState = i + 1 < iArgc ? apcArgv[++i] : "";
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "uidumpshow") == 0)
        {
            bUiDumpShow = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "uidumpframe") == 0)
        {
            bUiDumpFrame = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "inputscript") == 0)
        {
            if (i + 1 < iArgc)
            {
                strlcpy(SoldierTrace::gScriptPath, apcArgv[++i], sizeof(SoldierTrace::gScriptPath));
            }
            else
            {
                LOG(LogCore, Warning, "-inputscript needs a file, ignored");
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "digestdetail") == 0)
        {
            const char* pcValue = i + 1 < iArgc ? apcArgv[i + 1] : 0;
            char* pcEnd = 0;
            unsigned long ulValue = pcValue ? strtoul(pcValue, &pcEnd, 10) : 0;
            if (!pcValue || pcValue[0] == '-' || pcEnd == pcValue || *pcEnd)
            {
                LOG(LogCore, Warning, "-digestdetail needs a number, ignored");
            }
            else
            {
                ++i;
#ifdef OPENSWBF2_TEST
                gDigestDetail = ulValue > 100000ul ? 100000 : (int)ulValue;
#endif
            }
            NoteTestOnlyArg(4);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "soakturns") == 0)
        {
            const char* pcValue = i + 1 < iArgc ? apcArgv[i + 1] : 0;
            char* pcEnd = 0;
            errno = 0;
            unsigned long ulValue = pcValue ? strtoul(pcValue, &pcEnd, 10) : 0;
            bool bNumber = pcValue && pcValue[0] != '-' && pcEnd != pcValue && !*pcEnd;
            if (bNumber)
            {
                ++i;
            }
            if (!bNumber || errno == ERANGE || ulValue > 0x7ffffffful || ulValue == 0ul)
            {
                LOG(LogCore, Warning, "-soakturns needs a positive turn count, ignored");
            }
            else
            {
                gSoakTurns = (int)ulValue;
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "riderlink") == 0)
        {
#ifdef OPENSWBF2_RIDERLINK
            RiderLink::NoteSwitch();
#else
            gLinkSwitchIgnored = true;
#endif
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "riderlinkdir") == 0)
        {
            if (i + 1 < iArgc)
            {
                ++i;
#ifdef OPENSWBF2_RIDERLINK
                RiderLink::SetPublishDir(apcArgv[i]);
#endif
            }
#ifndef OPENSWBF2_RIDERLINK
            gLinkSwitchIgnored = true;
#endif
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "riderlinkhold") == 0 || _stricmp(apcArgv[i] + 1, "riderlinkpause") == 0)
        {
#ifdef OPENSWBF2_RIDERLINK
            RiderLink::NoteHold(_stricmp(apcArgv[i] + 1, "riderlinkpause") == 0);
#else
            gLinkSwitchIgnored = true;
#endif
            continue;
        }
        if (_stricmp(apcArgv[i] + 1, "factorylog") == 0)
        {
            gFactoryLog = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "nofocuspause") == 0)
        {
            gNoFocusPause = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "allowuploads") == 0)
        {
            gAllowUploads = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "logcmds") == 0)
        {
            if (i + 1 < iArgc)
            {
                RedLog::ParseCmds(apcArgv[++i]);
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "NOLOGTIMES") == 0)
        {
            RedLog::gNoLogTimes = true;
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "hangtimeout") == 0)
        {
            bool bAccepted = false;
            if (i + 1 < iArgc)
            {
                const char* pcValue = apcArgv[++i];
                char* pcEnd = 0;
                const long lValue = strtol(pcValue, &pcEnd, 10);
                if (pcEnd != pcValue && *pcEnd == 0)
                {
                    bAccepted = pcCrash::SetHangTimeout((int)lValue);
                }
            }
            if (!bAccepted)
            {
                LOG(LogCore, Warning, "-hangtimeout needs 0 or a whole number of seconds from 1 to 3600, ignored");
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "hogaddrspace") == 0)
        {
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "simorder") == 0 || _stricmp(apcArgv[i] + 1, "allocator") == 0)
        {
            LOG(LogCore, Warning, "-%s was removed, ignored", apcArgv[i] + 1);
            if (i + 1 < iArgc && apcArgv[i + 1][0] != '-')
            {
                ++i;
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "mipurge") == 0)
        {
            if (i + 1 < iArgc && apcArgv[i + 1][0] != '-')
            {
                ++i;
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "heapcap") == 0)
        {
            if (i + 1 < iArgc && apcArgv[i + 1][0] != '-')
            {
                ++i;
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "perturbheap") == 0)
        {
            if (i + 1 < iArgc && apcArgv[i + 1][0] != '-')
            {
                ++i;
                while (i + 1 < iArgc &&
                       (_stricmp(apcArgv[i + 1], "pad") == 0 ||
                        _stricmp(apcArgv[i + 1], "fill") == 0 || _stricmp(apcArgv[i + 1], "pool") == 0))
                {
                    ++i;
                }
            }
            NoteTestOnlyArg(0);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "repeatmission") == 0)
        {
            if (i + 1 < iArgc && CommandLineRepeatCount(apcArgv[i + 1], (int)strlen(apcArgv[i + 1])) >= 0)
            {
                ++i;
            }
            NoteTestOnlyArg(1);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "shellfirst") == 0)
        {
            NoteTestOnlyArg(2);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "exitonmovieclose") == 0)
        {
            NoteTestOnlyArg(3);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "fogorder") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            if (pcValue)
            {
                ++i;
            }
            if (pcValue && _stricmp(pcValue, "fogthenclamp") == 0)
            {
                RenderTier::SetFogOrder(RenderTier::PC_FOG_THEN_CLAMP);
            }
            else if (pcValue && _stricmp(pcValue, "clampthenfog") == 0)
            {
                RenderTier::SetFogOrder(RenderTier::PC_CLAMP_THEN_FOG);
            }
            else
            {
                LOG(LogCore, Warning, "-fogorder needs fogthenclamp or clampthenfog, ignored");
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "renderer") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            if (pcValue)
            {
                ++i;
            }
            if (pcValue && _stricmp(pcValue, "d3d11") == 0)
            {
                RenderTier::SetRenderer(RenderTier::PC_RENDERER_D3D11);
            }
            else if (pcValue && _stricmp(pcValue, "d3d9") == 0)
            {
                RenderTier::SetRenderer(RenderTier::PC_RENDERER_D3D9);
            }
            else
            {
                RenderTier::SetRenderer(RenderTier::kePcRendererDefault);
                RenderTier::SetRendererRefused(true);
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "d3d11debug") == 0)
        {
            RenderTier::SetD3D11Debug(true);
            continue;
        }

#ifdef OPENSWBF2_TEST
        if (_stricmp(apcArgv[i] + 1, "retailshaders") == 0)
        {
            RenderTier::SetRetailShaders(true);
            continue;
        }
#endif

        if (_stricmp(apcArgv[i] + 1, "handsoff") == 0)
        {
            NoteTestOnlyArg(6);
#ifdef OPENSWBF2_RIDERLINK
            RiderLink::NoteHandsOff();
#endif
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "crashtest") == 0)
        {
            if (i + 1 < iArgc)
            {
                pcCrash::SetCrashTest(apcArgv[++i]);
            }
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "savetest") == 0)
        {
            i += ParseSaveTestArgs(apcArgv + i + 1, iArgc - i - 1);
            NoteTestOnlyArg(5);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "movietest") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            if (pcValue)
            {
                ++i;
            }
            if (!ParseMovieTestArg(pcValue))
            {
                LOG(LogCore, Warning, "-movietest needs <name>.mvs:<segment>:<frames from 1 to 100000>, ignored");
            }
            NoteTestOnlyArg(7);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "movieloops") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            char* pcEnd = 0;
            const unsigned long ulValue = pcValue ? strtoul(pcValue, &pcEnd, 10) : 0;
            if (pcValue)
            {
                ++i;
            }
            if (!pcValue || pcEnd == pcValue || *pcEnd || pcValue[0] == '+' || ulValue < 1 || ulValue > 1000ul)
            {
                LOG(LogCore, Warning, "-movieloops needs a count from 1 to 1000, ignored");
            }
            else
            {
#ifdef OPENSWBF2_TEST
                gMovieLoops = (int)ulValue;
#endif
            }
            NoteTestOnlyArg(8);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "movielocal") == 0)
        {
#ifdef OPENSWBF2_TEST
            gMovieLocal = true;
#endif
            NoteTestOnlyArg(9);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "movieskip") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            char* pcEnd = 0;
            const unsigned long ulValue = pcValue ? strtoul(pcValue, &pcEnd, 10) : 0;
            if (pcValue)
            {
                ++i;
            }
            if (!pcValue || pcEnd == pcValue || *pcEnd || pcValue[0] == '+' || ulValue < 1 || ulValue > 100000ul)
            {
                LOG(LogCore, Warning, "-movieskip needs a frame from 1 to 100000, ignored");
            }
            else
            {
#ifdef OPENSWBF2_TEST
                gMovieSkip = (int)ulValue;
#endif
            }
            NoteTestOnlyArg(10);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "moviefault") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            if (pcValue)
            {
                ++i;
            }
            const int iFault = !pcValue                             ? 0
                               : _stricmp(pcValue, "texture") == 0 ? kMovieFaultTexture
                               : _stricmp(pcValue, "surface") == 0 ? kMovieFaultSurface
                               : _stricmp(pcValue, "hold") == 0    ? kMovieFaultHold
                                                                   : 0;
            if (iFault == 0)
            {
                LOG(LogCore, Warning, "-moviefault needs texture, surface or hold, ignored");
            }
            else
            {
#ifdef OPENSWBF2_TEST
                gMovieFault = iFault;
#endif
            }
            NoteTestOnlyArg(11);
            continue;
        }

        if (_stricmp(apcArgv[i] + 1, "autotest") == 0)
        {
            const char* pcValue = i + 1 < iArgc && apcArgv[i + 1][0] != '-' ? apcArgv[i + 1] : 0;
            if (pcValue)
            {
                ++i;
            }
            if (!pcValue || strlen(pcValue) >= sizeof(gAutoTestFilter))
            {
                LOG(LogCore, Warning, "-autotest needs a test filter shorter than %u characters",
                    (unsigned int)sizeof(gAutoTestFilter));
            }
#ifdef OPENSWBF2_TEST
            gAutoTestRequested = true;
            if (pcValue && strlen(pcValue) < sizeof(gAutoTestFilter))
            {
                strcpy(gAutoTestFilter, pcValue);
            }
#endif
            NoteTestOnlyArg(12);
            continue;
        }

        switch (PblHash(apcArgv[i] + 1))
        {
        case DisplayCfg::kHashBorderless:
            DisplayCfg::SetFlag(DisplayCfg::gCliDisplay, DisplayCfg::kBorderless);
            break;
        case DisplayCfg::kHashAdapter:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kAdapter, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-adapter needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashRefresh:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kRefresh, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-refresh needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashVsync:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kVsync, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-vsync needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashFps:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kFps, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-fps needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashFov:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kFov, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-fov needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashHudScale:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kHudScale, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-hudscale needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashHudWidth:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kHudWidth, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-hudwidth needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashAnisotropy:
            if (i + 1 < iArgc)
            {
                DisplayCfg::SetFromText(DisplayCfg::gCliDisplay, DisplayCfg::kAnisotropy, apcArgv[++i], "command line");
            }
            else
            {
                LOG(LogCore, Warning, "-anisotropy needs a value, ignored");
            }
            break;
        case DisplayCfg::kHashNoWaitQuery:
            DisplayCfg::SetFlag(DisplayCfg::gCliDisplay, DisplayCfg::kNoWaitQuery);
            break;
        case DisplayCfg::kHashNoDpi:
            DisplayCfg::SetFlag(DisplayCfg::gCliDisplay, DisplayCfg::kNoDpi);
            break;
        case DisplayCfg::kHashSwCursor:
            DisplayCfg::SetFlag(DisplayCfg::gCliDisplay, DisplayCfg::kSoftwareCursor);
            break;
        case DisplayCfg::kHashDisplayIni:
            if (i + 1 < iArgc)
            {
                const char* pcIni = apcArgv[++i];
                if (strlen(pcIni) >= sizeof(DisplayCfg::gCliDisplay.acDisplayIni))
                {
                    LOG(LogCore, Warning, "-displayini path too long, ignored");
                }
                else
                {
                    strcpy(DisplayCfg::gCliDisplay.acDisplayIni, pcIni);
                    DisplayCfg::gCliDisplay.uiSet |= DisplayCfg::kDisplayIni;
                }
            }
            else
            {
                LOG(LogCore, Warning, "-displayini needs a value, ignored");
            }
            break;
        case 0x02049853: /* "jitter" */
            dragEnabled = true;
            dragJitter = atoi(apcArgv[++i]);
            break;
        case 0x03D17781: /* "adminpw" */
            strncpy(Destination, apcArgv[++i], 16);
            Destination[15] = '\0';
            break;
        case 0x0451542B: /* "safemode" */
            PlayerProfile::SetSafeMode();
            GameMovie::sUseMovies = false;
            break;
        case 0x0481D555: /* "showlegal" */
        case 0xA5CD594E: /* "showintro" */
            ShellLoop::SetLegalShowtype(ShellLoop::eLEGALSCREENS_SHOW);
            break;
        case 0x0652936B: /* "audiomixbuffer" */
            sscanf(apcArgv[++i], "%f", &GameSoundEngine::gSoftMixerBufferSizeMs);
            if (GameSoundEngine::gSoftMixerBufferSizeMs < 20.0f)
            {
                GameSoundEngine::gSoftMixerBufferSizeMs = 20.0f;
            }
            break;
        case 0x09C3E0FF: /* "logfinalscore" */
            gLogFinalScore = true;
            break;
        case 0x09CFDCF0: /* "difficulty" */
            netDifficulty = atoi(apcArgv[++i]);
            break;
        case 0x0BF7CB59: /* "win" */
            pcWindowed = true;
            pcCliWindowed = true;
            break;
        case 0x0D3D814F: /* "noaim" */
            netAutoAim = false;
            break;
        case 0x124E8FBB: /* "netHiRes" */
            netHiRes = true;
            break;
        case 0x1503F968: /* "netUpdateSize" */
            netUpdateSize = atoi(apcArgv[++i]);
            break;
        case 0x1D215C8F: /* "resolution" */
            pcWidth = atoi(apcArgv[++i]);
            pcHeight = atoi(apcArgv[++i]);
            break;
        case 0x1DEBAE35:
        case 0xA563005A: /* "hrrespawnvalue" */
        {
            int iValue = atoi(apcArgv[++i]);
            netHeroRuleRespawnVal = iValue;
            Lua_Callbacks::gHeroRuleRespawnVal[0] = iValue;
            Lua_Callbacks::gHeroRuleRespawnVal[1] = iValue;
            break;
        }
        case 0x202DB217: /* "heroruleunlock" */
        case 0xCD0D5437: /* "hrunlock" */
        {
            int iValue = atoi(apcArgv[++i]);
            netHeroRuleUnlock = iValue;
            Lua_Callbacks::gHeroRuleUnlock[0] = iValue;
            Lua_Callbacks::gHeroRuleUnlock[1] = iValue;
            break;
        }
        case 0x204F0D0D: /* "nojournal" */
            break;
        case 0x2264B8ED: /* "oneworld" */
            netIsOneWorld = true;
            break;
        case 0x26D94B4E: /* "multiworld" */
            netIsOneWorld = false;
            break;
        case 0x2E325FB4:
            SetNetAwardsEnabled(0);
            break;
        case 0x31694A02: /* "nostartupmusic" */
            GameSoundEngine::DisableStartupMusic();
            break;
        case 0x331843BC: /* "randomize" */
            autoNetRandomize = true;
            break;
        case 0x351FC388: /* "PoolErrors" */
            gMemoryPoolErrors = true;
            break;
        case 0x364B5F18: /* "password" */
            strlcpy(gGamespyAutoPassStr, apcArgv[++i], sizeof(gGamespyAutoPassStr));
            if (gGamespyAutoPassStr[0])
            {
                unsigned int uiHash = NetSetup::CalcPassword(gGamespyAutoPassStr);
                gGamespyAutoPass = uiHash;
                netPasswordHash = uiHash;
            }
            bNamed = true;
            break;
        case 0x371E360D: /* "pregametime" */
        {
            int iSeconds = atoi(apcArgv[++i]);
            NetGame::SetMaxPreGameTime(iSeconds);
            if (iSeconds <= 0)
            {
                gNoPregame = true;
            }
            break;
        }
        case 0x378F32DD: /* "throttle" */
            netThrottle = atoi(apcArgv[++i]);
            break;
        case 0x3A00D703: /* "playerlimit" */
        {
            int iLimit = atoi(apcArgv[++i]);
            netPlayerLimit = iLimit;
            netHostedPlayerLimit = iLimit;
            netDedicatedPlayerLimit = iLimit;
            break;
        }
        case 0x3A224D98: /* "spawn" */
            gSpawnInvicibility = atoi(apcArgv[++i]);
            break;
        case 0x3C3F5C38: /* "audionoenhance" */
            gCentreSpeakerEnhancement = false;
            break;
        case 0x3EC8DA95: /* "herorulerespawn" */
        case 0xD0CFBC35: /* "hrrespawn" */
        {
            int iValue = atoi(apcArgv[++i]);
            netHeroRuleRespawn = iValue;
            Lua_Callbacks::gHeroRuleRespawn[0] = iValue;
            Lua_Callbacks::gHeroRuleRespawn[1] = iValue;
            break;
        }
        case 0x3F0ECDEB:
        case 0x77E5E744: /* "nointro" */
        case 0xBBB3B003:
            ShellLoop::SetLegalShowtype(ShellLoop::eLEGALSCREENS_SKIP);
            break;
        case 0x42EACCDD: /* "ShowAllServers" */
        case 0x4EAE0006: /* "ShowAllSessions" */
            gShowAllSessions = true;
            break;
        case 0x4424F79F: /* "ai" */
            gAIOptionEnabled = true;
            break;
        case 0x4674CAEE: /* "profile" */
            gProfileOptionEnabled = true;
            break;
        case 0x4BE2EE33: /* "nowaitlate" */
            netWaitLate = false;
            break;
        case 0x4F0C4904: /* "gamename" */
            strlcpy(autoNetSession, apcArgv[++i], sizeof(autoNetSession));
            break;
        case 0x56608010: /* "lan" */
            autoNetLan = true;
            break;
        case 0x593058CC: /* "record" */
            journalMode = 1;
            GameMovie::sUseMovies = false;
            break;
        case 0x5D62BEB3: /* "bootlagger" */
        {
            gBootLagger = true;
            int iPing = atoi(apcArgv[++i]);
            if (iPing > gBootLaggerPing)
            {
                gBootLaggerPing = iPing;
            }
            break;
        }
        case 0x6363D774: /* "firstperson" */
            GameLoop::EnableFirstPerson(true);
            break;
        case 0x68F63ADB: /* "autoaim" */
            netAutoAim = true;
            break;
        case 0x69F6C31E: /* "hrteam" */
        case 0xF546DAFE: /* "heroruleteam" */
        {
            int iValue = atoi(apcArgv[++i]);
            netHeroRuleTeam = iValue;
            Lua_Callbacks::gHeroRuleTeam[0] = iValue;
            Lua_Callbacks::gHeroRuleTeam[1] = iValue;
            break;
        }
        case 0x70EA3B55: /* "lang" */
            RedLocalizeDB::ForceLanguageID(static_cast<eGAMELANGUAGE>(atoi(apcArgv[++i])));
            break;
        case 0x718E7AD4: /* "nodrag" */
            dragEnabled = false;
            break;
        case 0x75E8450E: /* "norender" */
            g_bNoRender = true;
            GameMovie::sUseMovies = false;
            break;
        case 0x7AC8BB2B: /* "fixedrate" */
            g_fFixedRate = (float)atof(apcArgv[++i]);
            break;
        case 0x81BA46B8: /* "noai" */
            gNoAIRespawn = true;
            break;
        case 0x8463E1A0: /* "install" */
            pcPostInstall = true;
            break;
        case 0x8A8753C7: /* "email" */
            strlcpy(gGamespyAutoEmail, apcArgv[++i], sizeof(gGamespyAutoEmail));
            bNamed = true;
            break;
        case 0x8CEAC9BD: /* "audiomaxchannels" */
            sscanf(apcArgv[++i], "%d", &GameSoundEngine::gMaxVoices);
            GameSoundEngine::gMaxVoices = Clamp(GameSoundEngine::gMaxVoices, 8, 32);
            break;
        case 0x8D39BDE6: /* "name" */
            strlcpy(gGamespyAutoName, apcArgv[++i], sizeof(gGamespyAutoName));
            bNamed = true;
            break;
        case 0x8DE05C06: /* "configdir" */
        case 0xE91814A3: /* "recorddir" */
            ++i;
            break;
        case 0x90B89FFA: /* "netplayers" */
            gAutoNetPlayers = atoi(apcArgv[++i]);
            break;
        case 0x91739772: /* "bandwidth" */
            dragEnabled = true;
            dragBandwidth = atoi(apcArgv[++i]);
            break;
        case 0x98BF5C17: /* "gameslice" */
            gGameSlice = (float)atof(apcArgv[++i]);
            break;
        case 0x99317EA6: /* "sideselect" */
            netAutoAssignTeams = false;
            netAutoAssignTeamsOriginalSetting = false;
            break;
        case 0x996359B2: /* "DisableAIAutoBalance" */
            AIDifficulty::gAutoBalanceEnabled = false;
            break;
        case 0x99B7123E: /* "hrplayer" */
        case 0xECD7701E: /* "heroruleplayer" */
        {
            int iValue = atoi(apcArgv[++i]);
            netHeroRulePlayer = iValue;
            Lua_Callbacks::gHeroRulePlayer[0] = iValue;
            Lua_Callbacks::gHeroRulePlayer[1] = iValue;
            break;
        }
        case 0xA2FD7D0C: /* "team" */
            PlayerPrefs::gDefaultTeamNum = atoi(apcArgv[++i]);
            break;
        case 0xA8C4C105: /* "heroes" */
        {
            bool bHeroes = atoi(apcArgv[++i]) != 0;
            netHeroesEnabled = bHeroes;
            Lua_Callbacks::gHeroesEnabled[0] = bHeroes;
            Lua_Callbacks::gHeroesEnabled[1] = bHeroes;
            break;
        }
        case 0xAAE0CCF9: /* "connect" */
            strlcpy(gGamespyAutoConnectAddr, apcArgv[++i], sizeof(gGamespyAutoConnectAddr));
            bNamed = true;
            break;
        case 0xAC16C90C: /* "heroruleunlockvalue" */
        case 0xB418A0AC: /* "hrunlockvalue" */
        {
            int iValue = atoi(apcArgv[++i]);
            netHeroRuleUnlockVal = iValue;
            Lua_Callbacks::gHeroRuleUnlockVal[0] = iValue;
            Lua_Callbacks::gHeroRuleUnlockVal[1] = iValue;
            break;
        }
        case 0xB08CEC40: /* "notvalues" */
            gUseValues = false;
            break;
        case 0xB22236AE: /* "tps" */
            netFPS = atoi(apcArgv[++i]);
            if (!netFPS)
            {
                __debugbreak();
            }
            break;
        case 0xBA0ECD59: /* "crashed" */
            netCrashAddr = atoi(apcArgv[++i]);
            break;
        case 0xBC494AFF: /* "nowait" */
            g_bNoWait = true;
            break;
        case 0xC01E4E25:
            gDisableLCD = true;
            break;
        case 0xC11F80F6: /* "nonames" */
            netShowNames = false;
            break;
        case 0xC16650C8: /* "soundwarning" */
            gSoundWarningEnabled = true;
            break;
        case 0xC23937B9: /* "autonet" */
            autoNetEnabled = true;
            strlcpy(autoNetScript, apcArgv[++i], sizeof(autoNetScript));
            break;
        case 0xC53B7844: /* "loadspam" */
            gShowLoadSpam = true;
            break;
        case 0xC707B50F: /* "playercount" */
            autoNetPlayers = atoi(apcArgv[++i]);
            break;
        case 0xCA15D036: /* "skill" */
            PlayerPrefs::gDefaultDifficulty = Clamp(atoi(apcArgv[++i]), 1, 3);
            break;
        case 0xCD154944: /* "noframelock" */
            netFrameLock = false;
            break;
        case 0xCF8A43EC: /* "playback" */
            GameMovie::sUseMovies = false;
            journalMode = 2;
            break;
        case 0xD0BD1109: /* "audiosamplerate" */
        {

            static const int aiRates[9] = { 8000, 11025, 16000, 22050, 32000, 44100, 48000, 96000, 192000 };
            sscanf(apcArgv[++i], "%d", &GameSoundEngine::gSamplerate);
            unsigned int uiBest = 0xFFFFFFFF;
            int iBest = 0;
            for (int j = 0; j < 9; ++j)
            {
                unsigned int uiDiff = abs(aiRates[j] - GameSoundEngine::gSamplerate);
                if (uiDiff < uiBest)
                {
                    uiBest = uiDiff;
                    iBest = j;
                }
            }
            GameSoundEngine::gSamplerate = aiRates[iBest];
            break;
        }
        case 0xD43981B7: /* "NoPoolErrors" */
            gMemoryPoolErrors = false;
            break;
        case 0xD5C0B6F5: /* "spaceassaultscorelimit" */
            Lua_Callbacks::gSpaceAssaultScoreLimit[0] = Lua_Callbacks::gSpaceAssaultScoreLimit[1] = atoi(apcArgv[++i]);
            break;
        case 0xDABA84C3: /* "nomovies" */
            GameMovie::sUseMovies = false;
            break;
        case 0xDADFA856: /* "voicemode" */
            netVoiceMode = atoi(apcArgv[++i]);
            break;
        case 0xE0EBCA12: /* "ppass" */
            strlcpy(gGamespyAutoPPass, apcArgv[++i], sizeof(gGamespyAutoPPass));
            bNamed = true;
            break;
        case 0xE181E077: /* "bots" */
            netNumBots =
                Lua_Callbacks::gASSNumBots[0] =
                Lua_Callbacks::gASSNumBots[1] =
                Lua_Callbacks::gASSNumBots[2] =
                Lua_Callbacks::gASSNumBots[3] =
                Lua_Callbacks::gELINumBots[0] =
                Lua_Callbacks::gELINumBots[1] =
                Lua_Callbacks::gELINumBots[2] =
                Lua_Callbacks::gELINumBots[3] =
                Lua_Callbacks::gCTFNumBots[0] =
                Lua_Callbacks::gCTFNumBots[1] =
                Lua_Callbacks::gCTFNumBots[2] =
                Lua_Callbacks::gCTFNumBots[3] =
                Lua_Callbacks::gCONNumBots[0] =
                Lua_Callbacks::gCONNumBots[1] =
                Lua_Callbacks::gCONNumBots[2] =
                Lua_Callbacks::gCONNumBots[3] = atoi(apcArgv[++i]);
            break;
        case 0xE3D8AB51: /* "framelock" */
            netFrameLock = true;
            break;
        case 0xE51023BA: /* "noteamdamage" */
            netTeamDamage = false;
            break;
        case 0xE7347B1A: /* "loss" */
            dragEnabled = true;
            dragLoss = atoi(apcArgv[++i]);
            break;
        case 0xF2FB8359: /* "latency" */
            dragEnabled = true;
            dragLatency = atoi(apcArgv[++i]);
            break;
        case 0xF4553EF1: /* "nosound" */
            g_bNoSound = true;
            break;
        case 0xF5DD1FBD: /* "fixedfunction" */
            sbFixedFunctionIgnored = true;
            break;
        case 0xF6976B61: /* "nopregame" */
            gNoPregame = true;
            break;
        }
    }

    if (bNamed)
    {
        ShellLoop::SetLegalShowtype(ShellLoop::GetLegalShowtype() == ShellLoop::eLEGALSCREENS_SKIP
                                        ? ShellLoop::eLEGALSCREENS_SKIP
                                        : ShellLoop::eLEGALSCREENS_SHOWFAST);
    }
    ApplyEaw(pcEawCampaign, pcEawFaction);
    ApplyEawSpeed(pcEawSpeed);
    ApplyUiDump(pcUiDumpDir, pcUiDumpList, pcUiDumpState, bUiDumpShow, bUiDumpFrame);
}



// GLOBAL: SWBF2 0x01e2fdbb

bool gAIOptionEnabled = false;

// GLOBAL: SWBF2 0x01e56281

bool gSoundWarningEnabled = false;

// GLOBAL: SWBF2 0x01e65033

bool gShowAllSessions = false;

// GLOBAL: SWBF2 0x01eaefc5

bool gProfileOptionEnabled = false;

// GLOBAL: SWBF2 0x007e802e

bool gUseValues = true;

char gMovieTestFile[32];
unsigned int gMovieTestSegment;
int gMovieTestFrames;
int gMovieLoops;
bool gMovieLocal;
int gMovieSkip;
int gMovieFault;
