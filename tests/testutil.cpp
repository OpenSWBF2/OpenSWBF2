#include <windows.h>
#include <string.h>
#include <io.h>
#include <sys/stat.h>

#include "testutil.h"
#include "gate/gate_readlist.h"
#include "RedEngineFL/Util/RedWarning.h"
#include "RedEngineFL/Util/RedLog.h"

std::vector<std::string> LogCapture::sLines;

LogCapture::LogCapture()
    : mpOldCallback(RedWarning::g_fnLogCallback)
    , meOldSeverity((int)RedWarning::GetSeverityToDestination(RED_LOG_DESTINATION_INDEX_CALLBACK))
{
    sLines.clear();
    RedWarning::g_fnLogCallback = &LogCapture::Sink;
    RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_INDEX_CALLBACK, RedWarning::RED_SEVERITY_VERBOSE);
}

LogCapture::~LogCapture()
{
    RedWarning::SetSeverityToDestination(RED_LOG_DESTINATION_INDEX_CALLBACK,
                                         (RedWarning::RED_ERROR_SEVERITY)meOldSeverity);
    RedWarning::g_fnLogCallback = mpOldCallback;
}

bool LogCapture::Contains(const char* pcText) const
{
    for (size_t i = 0; i < sLines.size(); ++i)
    {
        if (sLines[i].find(pcText) != std::string::npos)
        {
            return true;
        }
    }
    return false;
}

int LogCapture::Count(const char* pcText) const
{
    int iCount = 0;
    for (size_t i = 0; i < sLines.size(); ++i)
    {
        if (sLines[i].find(pcText) != std::string::npos)
        {
            ++iCount;
        }
    }
    return iCount;
}

int LogCapture::IndexOf(const char* pcText) const
{
    for (size_t i = 0; i < sLines.size(); ++i)
    {
        if (sLines[i].find(pcText) != std::string::npos)
        {
            return (int)i;
        }
    }
    return -1;
}

void __cdecl LogCapture::Sink(char const* pcLine, ...)
{
    sLines.push_back(pcLine);
}

static bool DirExists(const std::string& sPath)
{
    DWORD dwAttr = GetFileAttributesA(sPath.c_str());
    return dwAttr != INVALID_FILE_ATTRIBUTES && (dwAttr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static bool ReadInstallLocation(REGSAM samView, std::string& sOut)
{
    HKEY hKey = 0;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE,
                      "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 6060",
                      0, KEY_READ | samView, &hKey) != ERROR_SUCCESS)
    {
        return false;
    }
    char acBuf[MAX_PATH] = {0};
    DWORD dwSize = sizeof(acBuf) - 1;
    DWORD dwType = 0;
    LONG lResult = RegQueryValueExA(hKey, "InstallLocation", 0, &dwType, (LPBYTE)acBuf, &dwSize);
    RegCloseKey(hKey);
    if (lResult != ERROR_SUCCESS || dwType != REG_SZ)
    {
        return false;
    }
    acBuf[dwSize < sizeof(acBuf) ? dwSize : sizeof(acBuf) - 1] = 0;
    sOut = acBuf;
    return !sOut.empty();
}

const char* FindGameDataRoot()
{
    static std::string sRoot;
    static int iState = 0;
    if (iState == 0)
    {
        iState = 2;
        const char* pcEnv = getenv("SWBF2_GAMEDATA");
        std::string sCandidate;
        if (pcEnv && *pcEnv)
        {
            sCandidate = pcEnv;
        }
        else if (ReadInstallLocation(KEY_WOW64_64KEY, sCandidate) || ReadInstallLocation(KEY_WOW64_32KEY, sCandidate))
        {
            sCandidate += "\\GameData";
        }
        if (!sCandidate.empty() && DirExists(sCandidate + "\\data\\_lvl_pc"))
        {
            sRoot = sCandidate;
            iState = 1;
        }
    }
    return iState == 1 ? sRoot.c_str() : 0;
}

void SkipCase(const char* pcReason)
{
    printf("[SKIP] %s: %s\n", gCurrentCase, pcReason);
    fflush(stdout);
    _exit(77);
}

void HarnessError(const char* pcReason)
{
    printf("[HARNESS] %s: %s\n", gCurrentCase, pcReason);
    fflush(stdout);
    _exit(3);
}

std::string RepoRoot()
{
    char acExe[MAX_PATH];
    DWORD uLen = GetModuleFileNameA(0, acExe, sizeof(acExe));
    if (uLen == 0 || uLen >= sizeof(acExe))
    {
        return std::string();
    }
    std::string sPath(acExe, uLen);
    for (int i = 0; i < 5; ++i)
    {
        size_t uiSlash = sPath.find_last_of("\\/");
        if (uiSlash == std::string::npos)
        {
            return std::string();
        }
        sPath.erase(uiSlash);
    }
    return sPath;
}

std::string RepoPath(const std::string& sRelPath)
{
    const std::string sRoot = RepoRoot();
    return sRoot.empty() ? std::string() : sRoot + "\\" + sRelPath;
}

FILE* OpenRepoFile(const std::string& sRelPath)
{
    const std::string sPath = RepoPath(sRelPath);
    if (sPath.empty())
    {
        return 0;
    }
    Gate::ReadListNote(sPath);
    return fopen(sPath.c_str(), "rb");
}

bool ReadRepoBytes(const std::string& sRelPath, std::string& sOut)
{
    FILE* pFile = OpenRepoFile(sRelPath);
    if (!pFile)
    {
        return false;
    }
    sOut.clear();
    char acBuf[4096];
    size_t uiRead;
    while ((uiRead = fread(acBuf, 1, sizeof(acBuf), pFile)) > 0)
    {
        sOut.append(acBuf, uiRead);
    }
    const bool bOk = ferror(pFile) == 0;
    fclose(pFile);
    return bOk;
}

bool ReadRepoText(const char* pcRelPath, std::string& sOut)
{
    FILE* pFile = OpenRepoFile(pcRelPath);
    if (!pFile)
    {
        return false;
    }
    sOut.clear();
    char acBuf[4096];
    size_t uiRead;
    while ((uiRead = fread(acBuf, 1, sizeof(acBuf), pFile)) > 0)
    {
        for (size_t i = 0; i < uiRead; ++i)
        {
            if (acBuf[i] != '\r')
            {
                sOut += acBuf[i];
            }
        }
    }
    fclose(pFile);
    return true;
}

bool ListRepoFolder(const std::string& sRelDir, const char* pcPattern, std::vector<RepoEntry>& kOut)
{
    kOut.clear();
    const std::string sDir = RepoPath(sRelDir);
    if (sDir.empty())
    {
        return false;
    }
    Gate::ReadListNote(sDir);
    WIN32_FIND_DATAA kFind;
    HANDLE hFind = FindFirstFileA((sDir + "\\" + pcPattern).c_str(), &kFind);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    do
    {
        if (strcmp(kFind.cFileName, ".") == 0 || strcmp(kFind.cFileName, "..") == 0)
        {
            continue;
        }
        RepoEntry kEntry;
        kEntry.sName = kFind.cFileName;
        kEntry.bDir = (kFind.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        kOut.push_back(kEntry);
    } while (FindNextFileA(hFind, &kFind));
    FindClose(hFind);
    return true;
}

static std::string ChildFail(const char* pcPrefix, const std::string& sExe, const std::string& sReason)
{
    return std::string(pcPrefix) + ": " + sExe + ": " + sReason;
}

static std::string ChildLogText(const std::string& sPath)
{
    std::string sText;
    FILE* pFile = fopen(sPath.c_str(), "rb");
    if (!pFile)
    {
        return sText;
    }
    char acBuf[4096];
    size_t uRead;
    while (sText.size() < 4096 && (uRead = fread(acBuf, 1, sizeof(acBuf), pFile)) > 0)
    {
        sText.append(acBuf, uRead);
    }
    fclose(pFile);
    while (!sText.empty() && (sText[sText.size() - 1] == '\n' || sText[sText.size() - 1] == '\r'))
    {
        sText.erase(sText.size() - 1);
    }
    return sText;
}

static unsigned long long FileBytes(const std::string& sPath)
{
    WIN32_FILE_ATTRIBUTE_DATA kData;
    if (!GetFileAttributesExA(sPath.c_str(), GetFileExInfoStandard, &kData))
    {
        return 0;
    }
    return ((unsigned long long)kData.nFileSizeHigh << 32) | kData.nFileSizeLow;
}
