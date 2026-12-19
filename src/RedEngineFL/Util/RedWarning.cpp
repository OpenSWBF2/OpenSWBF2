#include <windows.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "RedWarning.h"
#include "RedConsole.h"
#include "RedMissionLog.h"
#include "RedLogTap.h"

#include "PebbleFL/Common/PblFile.h"

extern HWND hGlobalWnd;

// GLOBAL: SWBF2 0x007e15cc
static char* kapcSEVERITYSHORT[6] = { "*", "?", "#", "$", "%", "!" };
// GLOBAL: SWBF2 0x007e15e4
static char* kapcSEVERITYLONG[6] = { "VERBOSE", "INFORM", "WARNING", "ERROR", "BUG", "FATAL" };

namespace RedWarning
{
// GLOBAL: SWBF2 0x007e15fc
// g_bOverwriteLogFile
bool g_bOverwriteLogFile = true;
}

// GLOBAL: SWBF2 0x0078403c
static char kpcNullFileName[7] = "[NULL]";
// GLOBAL: SWBF2 0x00784044
static char kpcNullDate[7] = "[NULL]";
// GLOBAL: SWBF2 0x0078404c
static char kpcNullTime[7] = "[NULL]";

namespace RedWarning
{

// GLOBAL: SWBF2 0x009c8448
RED_ERROR_SEVERITY g_eSeverityMin;
// GLOBAL: SWBF2 0x009c844c
// g_aeSeverityToDestination
RED_ERROR_SEVERITY g_aeSeverityToDestination[6];
// GLOBAL: SWBF2 0x009c8464
unsigned int g_auiFormatToDestination[5];
// GLOBAL: SWBF2 0x009c8478
// g_fnLogCallback
void(__cdecl* g_fnLogCallback)(char const*, ...);
#ifdef OPENSWBF2_RIDERLINK
void(__cdecl* g_fnLineTap)(char const* pcText);
#endif
// GLOBAL: SWBF2 0x009c847c
// g_eSeverity
RED_ERROR_SEVERITY g_eSeverity;
// GLOBAL: SWBF2 0x009c8480
char* g_pcFileName;
// GLOBAL: SWBF2 0x009c8484
char* g_pcCompileDate;
// GLOBAL: SWBF2 0x009c8488
char* g_pcCompileTime;
// GLOBAL: SWBF2 0x009c848c
int g_iLineNumber;
// GLOBAL: SWBF2 0x009c8490
// g_bFormatted
bool g_bFormatted;
// GLOBAL: SWBF2 0x009c8491
bool g_bValidLogFile;
// GLOBAL: SWBF2 0x009c8492
bool g_bInitialized;

// GLOBAL: SWBF2 0x009c8498
char g_pcLogFileName[260];
bool g_bSuppressDialogs;
HANDLE g_hLogFileClaim;
char g_acLogFileClaim[48];

static bool ClaimLogFile(char const* pcPath)
{
    HANDLE hFile = CreateFileA(pcPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    char acFinal[1024];
    const DWORD uLength = GetFinalPathNameByHandleA(hFile, acFinal, sizeof(acFinal), FILE_NAME_NORMALIZED);
    CloseHandle(hFile);
    if (uLength == 0 || uLength >= sizeof(acFinal))
    {
        return false;
    }
    CharLowerBuffA(acFinal, uLength);
    unsigned __int64 uHash = 14695981039346656037ULL;
    for (DWORD i = 0; i < uLength; ++i)
    {
        uHash = (uHash ^ (unsigned char)acFinal[i]) * 1099511628211ULL;
    }
    char acClaim[sizeof(g_acLogFileClaim)];
    _snprintf(acClaim, sizeof(acClaim), "Global\\OpenSWBF2Log-%016I64x", uHash);
    if (g_hLogFileClaim && strcmp(acClaim, g_acLogFileClaim) == 0)
    {
        return true;
    }
    HANDLE hClaim = CreateMutexA(0, FALSE, acClaim);
    if (!hClaim)
    {
        return false;
    }
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        CloseHandle(hClaim);
        return false;
    }
    if (g_hLogFileClaim)
    {
        CloseHandle(g_hLogFileClaim);
    }
    g_hLogFileClaim = hClaim;
    memcpy(g_acLogFileClaim, acClaim, sizeof(acClaim));
    return true;
}

static size_t LogFileStem(char const* pcPath)
{
    size_t uStem = strlen(pcPath);
    for (size_t i = uStem; i > 0; --i)
    {
        const char c = pcPath[i - 1];
        if (c == '\\' || c == '/')
        {
            break;
        }
        if (c == '.')
        {
            return i - 1;
        }
    }
    return uStem;
}

static int g_iLogKeep = 5;

static void RotateLogFile()
{
    WIN32_FILE_ATTRIBUTE_DATA kData;
    if (g_iLogKeep <= 0 || !GetFileAttributesExA(g_pcLogFileName, GetFileExInfoStandard, &kData)
        || (kData.nFileSizeHigh == 0 && kData.nFileSizeLow == 0))
    {
        return;
    }
    const size_t uStem = LogFileStem(g_pcLogFileName);
    char acFrom[sizeof(g_pcLogFileName) + 8];
    char acTo[sizeof(g_pcLogFileName) + 8];
    for (int i = g_iLogKeep; i >= 1; --i)
    {
        _snprintf(acTo, sizeof(acTo), "%.*s.%d%s", (int)uStem, g_pcLogFileName, i, g_pcLogFileName + uStem);
        acTo[sizeof(acTo) - 1] = '\0';
        if (i == 1)
        {
            _snprintf(acFrom, sizeof(acFrom), "%s", g_pcLogFileName);
        }
        else
        {
            _snprintf(acFrom, sizeof(acFrom), "%.*s.%d%s", (int)uStem, g_pcLogFileName, i - 1,
                      g_pcLogFileName + uStem);
        }
        acFrom[sizeof(acFrom) - 1] = '\0';
        MoveFileExA(acFrom, acTo, MOVEFILE_REPLACE_EXISTING);
    }
}

static void ClaimLogFileName()
{
    if (ClaimLogFile(g_pcLogFileName))
    {
        return;
    }
    const size_t uStem = LogFileStem(g_pcLogFileName);
    char acName[sizeof(g_pcLogFileName)];
    const int iLength = _snprintf(acName, sizeof(acName), "%.*s-%lu%s", (int)uStem, g_pcLogFileName,
                                  GetCurrentProcessId(), g_pcLogFileName + uStem);
    if (iLength > 0 && (size_t)iLength < sizeof(acName))
    {
        memcpy(g_pcLogFileName, acName, (size_t)iLength + 1);
        ClaimLogFile(g_pcLogFileName);
    }
    else
    {
        g_pcLogFileName[0] = '\0';
    }
}

}

char const* __cdecl RedWarning::GetLogFileName()
{
    return g_pcLogFileName;
}

void __cdecl RedWarning::SetLogFileName(char const* pcPath)
{
    if (!pcPath || strlen(pcPath) >= sizeof(g_pcLogFileName))
    {
        return;
    }

    _snprintf(g_pcLogFileName, sizeof(g_pcLogFileName), "%s", pcPath);
    g_pcLogFileName[sizeof(g_pcLogFileName) - 1] = '\0';
    g_bValidLogFile = false;
    ClaimLogFileName();
}

void __cdecl RedWarning::SetLogFileKeep(int iKeep)
{
    g_iLogKeep = iKeep < 0 ? 0 : (iKeep > 99 ? 99 : iKeep);
}

void __cdecl RedWarning::SetSuppressDialogs(bool bSuppress)
{
    g_bSuppressDialogs = bSuppress;
}

bool __cdecl RedWarning::DialogsSuppressed()
{
    return g_bSuppressDialogs;
}

// FUNCTION: SWBF2 0x006f6af0
void RedWarning::DialogBoxMessage(char const* pcFormat, ...)
{

    char* apcDialogText[2];
    char acMessage[1024] = "";
    va_list args;

    va_start(args, pcFormat);
    vsnprintf(acMessage, sizeof(acMessage), pcFormat, args);
    va_end(args);

    if (g_bSuppressDialogs)
    {
        return;
    }

    if (hGlobalWnd)
    {
        SetWindowPos(hGlobalWnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }

    apcDialogText[0] = kapcSEVERITYLONG[g_eSeverity];
    apcDialogText[1] = acMessage;

    DialogBoxParamA(0, MAKEINTRESOURCEA(101), 0, DlgProc, (LPARAM)apcDialogText);
}

// FUNCTION: SWBF2 0x006f6b80
INT_PTR CALLBACK RedWarning::DlgProc(HWND hDlg, UINT uiMessage, WPARAM uiWParam, LPARAM lParam)
{
    switch (uiMessage)
    {
    case WM_INITDIALOG:
        {
            char** apcDialogText = (char**)lParam;
            SetWindowTextA(hDlg, apcDialogText[0]);
            SetWindowTextA(GetDlgItem(hDlg, 1001), apcDialogText[1]);
            SetWindowPos(hDlg, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
            SetForegroundWindow(hDlg);
        }
        return 1;

    case WM_COMMAND:
        switch (LOWORD(uiWParam))
        {
        case IDOK:
            EndDialog(hDlg, uiWParam);
            return 1;
        }
        return 0;
    }

    return 0;
}

// FUNCTION: SWBF2 0x006f6bf0
unsigned int RedWarning::Format(char* pcBuffer, unsigned int uiSize, char* pcMessage,
                                unsigned int uiFormat, char cSeparator)
{
    char* pcStart = pcBuffer;
    char* pcEnd = pcBuffer + uiSize;

    if (uiFormat & 0x00010000)
    {
        pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "\n");

        if (uiFormat & 0x02)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "Message Severity: %d\n", g_eSeverity);
        }
        else if (uiFormat & 0x01)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "Message Severity: %s\n",
                              kapcSEVERITYLONG[g_eSeverity]);
        }

        if (uiFormat & 0x0C)
        {
            if (uiFormat & 0x04)
            {
                pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "%s", g_pcFileName);
            }
            if (uiFormat & 0x08)
            {
                pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "(%d)", g_iLineNumber);
            }
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "\n");
        }

        if (uiFormat & 0x30)
        {
            if (uiFormat & 0x10)
            {
                pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, g_pcCompileTime);
            }
            if (uiFormat & 0x20)
            {
                pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, g_pcCompileDate);
            }
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "\n");
        }

        if (uiFormat & 0x40)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "%s\n", pcMessage);
        }

        if (pcBuffer >= pcEnd)
        {
            pcBuffer = pcEnd - 2;
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "\n");
        }
    }
    else
    {

        if (uiFormat & 0x04)
        {
            unsigned int uiLength = (unsigned int)_snprintf(pcBuffer, pcEnd - pcBuffer, "%s", g_pcFileName);
            while (uiLength < 16 && pcBuffer + 1 + uiLength < pcEnd)
            {
                pcBuffer[uiLength++] = ' ';
            }
            pcBuffer += uiLength;
            *pcBuffer = '\0';
        }

        if (uiFormat & 0x08)
        {
            unsigned int uiLength =
                (unsigned int)_snprintf(pcBuffer, pcEnd - pcBuffer, "(%d) :", g_iLineNumber);
            while (uiLength < 9 && pcBuffer + 1 + uiLength < pcEnd)
            {
                pcBuffer[uiLength++] = ' ';
            }
            pcBuffer += uiLength;
            *pcBuffer = '\0';
        }

        if (uiFormat & 0x02)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "[%s]", kapcSEVERITYLONG[g_eSeverity]);
        }
        else if (uiFormat & 0x01)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "[%s]", kapcSEVERITYSHORT[g_eSeverity]);
        }

        if (uiFormat & 0x10)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "%c%s", cSeparator, g_pcCompileTime);
        }
        if (uiFormat & 0x20)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "%c%s", cSeparator, g_pcCompileDate);
        }
        if (uiFormat & 0x40)
        {
            pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "%c%s", cSeparator, pcMessage);
        }

        if (pcBuffer > pcEnd - 2)
        {
            pcBuffer = pcEnd - 2;
        }

        pcBuffer += _snprintf(pcBuffer, pcEnd - pcBuffer, "\n");
    }

    return (unsigned int)(pcBuffer - pcStart);
}

// FUNCTION: SWBF2 0x006f6e90
RedWarning::RED_ERROR_SEVERITY RedWarning::GetSeverityToDestination(RED_LOG_DESTINATION_INDEX eIndex)
{
    return g_aeSeverityToDestination[eIndex];
}

// FUNCTION: SWBF2 0x006f6ea0
void RedWarning::Init(void)
{
    g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_FILE] = RED_SEVERITY_NONE;
    g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_CALLBACK] = RED_SEVERITY_NONE;
    g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_CONSOLE] = RED_SEVERITY_INFORM;
    g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_TRACE] = RED_SEVERITY_VERBOSE;
    g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_BREAK] = RED_SEVERITY_ERROR;
    g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_OPEN_CONSOLE] = RED_SEVERITY_WARNING;
    g_eSeverityMin = RED_SEVERITY_VERBOSE;

    g_auiFormatToDestination[RED_LOG_DESTINATION_INDEX_CONSOLE] = 0x0000004e;
    g_auiFormatToDestination[RED_LOG_DESTINATION_INDEX_TRACE] = 0x0000004e;
    g_auiFormatToDestination[RED_LOG_DESTINATION_INDEX_CALLBACK] = 0x0000004e;
    g_auiFormatToDestination[RED_LOG_DESTINATION_INDEX_BREAK] = 0x0000004e;
    g_auiFormatToDestination[RED_LOG_DESTINATION_INDEX_FILE] = 0x0001004e;

    g_fnLogCallback = 0;
    g_eSeverity = RED_SEVERITY_BUG;
    g_pcFileName = kpcNullFileName;
    g_pcCompileDate = kpcNullDate;
    g_pcCompileTime = kpcNullTime;
    g_iLineNumber = 0;
    g_bFormatted = true;

    if (!g_bOverwriteLogFile)
    {
        int i = 0;
        do
        {
            _snprintf(g_pcLogFileName, sizeof(g_pcLogFileName), "%s_%d.%s", "BFront2", i, "log");
            if (!PblFile::Exists(g_pcLogFileName))
            {
                break;
            }
            ++i;
        } while (i < 10);

        if (i >= 10)
        {
            _snprintf(g_pcLogFileName, sizeof(g_pcLogFileName), "%s.%s", "BFront2", "log");
        }
    }
    else
    {
        _snprintf(g_pcLogFileName, sizeof(g_pcLogFileName), "%s.%s", "BFront2", "log");
    }

    g_bInitialized = true;
}

// FUNCTION: SWBF2 0x006f6ff0
void RedWarning::LogMessage(char const* pcFormat, ...)
{
#ifdef OPENSWBF2_RIDERLINK
    void(__cdecl* const fnTap)(char const*) = g_fnLineTap;
    if (g_eSeverity < g_eSeverityMin && !fnTap)
#else
    if (g_eSeverity < g_eSeverityMin)
#endif
    {
        return;
    }

    char acFormatted[512];
    char acMessage[1024] = "";
    va_list args;

    va_start(args, pcFormat);
    char* pcText = acFormatted;
    vsnprintf(acMessage, sizeof(acMessage), pcFormat, args);
    va_end(args);

#ifdef OPENSWBF2_RIDERLINK
    if (fnTap)
    {
        fnTap(acMessage);
    }
    if (g_eSeverity < g_eSeverityMin)
    {
        return;
    }
#endif

    if (IsDebuggerPresent())
    {
        OutputDebugStringA(acMessage);
        HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
        if (hOut != 0 && hOut != INVALID_HANDLE_VALUE && GetFileType(hOut) != FILE_TYPE_UNKNOWN)
        {
            DWORD uWritten = 0;
            WriteFile(hOut, acMessage, (DWORD)strlen(acMessage), &uWritten, 0);
        }
    }

    bool bBreak = false;

    for (int i = 0; i < RED_LOG_NUM_WRITE_DESTINATIONS; ++i)
    {
        if (g_eSeverity < g_aeSeverityToDestination[i])
        {
            continue;
        }

        if (g_bFormatted)
        {
            Format(acFormatted, sizeof(acFormatted), acMessage, g_auiFormatToDestination[i], '|');
        }
        else
        {
            pcText = acMessage;
        }

        RED_ERROR_SEVERITY eBreakAt = RED_SEVERITY_ERROR;
        if (RedMissionLog::GetWriteWarnings())
        {
            eBreakAt = RED_SEVERITY_WARNING;
        }
        if (g_bFormatted && !bBreak && g_eSeverity >= eBreakAt)
        {
            bBreak = true;
        }

        switch (i)
        {
        case RED_LOG_DESTINATION_INDEX_CONSOLE:
            if (RedConsole* pConsole = RedConsole::sInstance)
            {
                if (g_eSeverity >= g_aeSeverityToDestination[RED_LOG_DESTINATION_INDEX_OPEN_CONSOLE])
                {
                    pConsole->SetMode(1);
                    pConsole = RedConsole::sInstance;
                }
                pConsole->PrintMsg(pcText);
            }
            break;

        case RED_LOG_DESTINATION_INDEX_FILE:
            if (g_bValidLogFile)
            {
                FILE* pFile = fopen(g_pcLogFileName, "a");
                if (pFile)
                {
                    fputs(pcText, pFile);
                    fclose(pFile);
                }
            }
            break;

        case RED_LOG_DESTINATION_INDEX_CALLBACK:
            if (g_fnLogCallback)
            {
                g_fnLogCallback(pcText);
            }
            break;
        }
    }
}

// FUNCTION: SWBF2 0x006f7180
void RedWarning::SetLogData(RED_ERROR_SEVERITY eSeverity)
{
    g_eSeverity = eSeverity;
    g_bFormatted = false;
}

// FUNCTION: SWBF2 0x006f71a0
void RedWarning::SetLogData(RED_ERROR_SEVERITY eSeverity, char const* pcFileName, int iLineNumber,
                            char const* pcCompileDate, char const* pcCompileTime)
{
    g_eSeverity = eSeverity;
    g_bFormatted = true;

    if (pcFileName)
    {
        g_pcFileName = (char*)pcFileName;
        g_pcCompileDate = (char*)pcCompileDate;
        g_pcCompileTime = (char*)pcCompileTime;
        g_iLineNumber = iLineNumber;
    }
    else
    {
        g_pcFileName = kpcNullFileName;
        g_pcCompileDate = kpcNullDate;
        g_pcCompileTime = kpcNullTime;
        g_iLineNumber = 0;
    }
}

// FUNCTION: SWBF2 0x006f7210
void RedWarning::SetLogFileOverwrite(bool bOverwrite)
{
    g_bOverwriteLogFile = bOverwrite;
}

// FUNCTION: SWBF2 0x006f7220
void RedWarning::SetSeverityToDestination(unsigned int uiDestinationMask, RED_ERROR_SEVERITY eSeverity)
{
    g_eSeverityMin = RED_SEVERITY_NONE;

    for (int i = 0; i < RED_LOG_NUM_DESTINATIONS; ++i)
    {
        if (uiDestinationMask & (1u << i))
        {
            SetSeverityToDestination((RED_LOG_DESTINATION_INDEX)i, eSeverity);
        }

        RED_ERROR_SEVERITY eDestination = g_aeSeverityToDestination[i];
        if (g_eSeverityMin > eDestination)
        {
            g_eSeverityMin = eDestination;
        }
    }
}

// FUNCTION: SWBF2 0x006f7280
void RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_INDEX eIndex,
                                          RED_ERROR_SEVERITY eSeverity)
{
    if (g_eSeverityMin > eSeverity)
    {
        g_eSeverityMin = eSeverity;
    }
    else if (g_eSeverityMin == g_aeSeverityToDestination[eIndex])
    {

        g_eSeverityMin = eSeverity;
        for (int i = 0; i < RED_LOG_NUM_DESTINATIONS; ++i)
        {
            if (i == eIndex)
            {
                continue;
            }
            if (g_eSeverityMin > g_aeSeverityToDestination[i])
            {
                g_eSeverityMin = g_aeSeverityToDestination[i];
            }
        }
    }

    g_aeSeverityToDestination[eIndex] = eSeverity;

    if (!g_bValidLogFile && g_pcLogFileName[0] != '\0'
        && eIndex == RED_LOG_DESTINATION_INDEX_FILE && eSeverity < RED_SEVERITY_NONE)
    {
        RotateLogFile();
        FILE* pFile = fopen(g_pcLogFileName, "w");
        g_bValidLogFile = (pFile != 0);

        if (g_bValidLogFile)
        {
            char acTime[256];
            memset(acTime, 0, sizeof(acTime));

            __time64_t tNow = _time64(0);
            strftime(acTime, sizeof(acTime) - 2, " %Y-%m-%d %H%M", _localtime64(&tNow));

            fprintf(pFile, "Opened logfile %s %s\n", g_pcLogFileName, acTime);
            fclose(pFile);
        }
    }
}
