#include "EawFL/FocInstall.h"

#include "EawFL/EawCore.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace
{
const unsigned int kPathSize = MAX_PATH;
const unsigned int kTextMaxBytes = 1u << 20;
const char* const kLucasArtsKey = "SOFTWARE\\LucasArts\\Star Wars Empire at War Forces of Corruption\\1.0";
const char* const kSteamAppKey = "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 32470";

char sacRoot[kPathSize];
bool sbSearched;
bool sbFound;

bool IsFile(const char* pcPath)
{
    const DWORD uAttr = GetFileAttributesA(pcPath);
    return uAttr != INVALID_FILE_ATTRIBUTES && !(uAttr & FILE_ATTRIBUTE_DIRECTORY);
}

size_t TrimmedLength(const char* pcPath)
{
    size_t uLen = strlen(pcPath);
    while (uLen > 0 && (pcPath[uLen - 1] == '\\' || pcPath[uLen - 1] == '/'))
    {
        --uLen;
    }
    return uLen;
}

bool Join(char* acOut, unsigned int uSize, const char* pcA, const char* pcB)
{
    const size_t uA = TrimmedLength(pcA);
    const size_t uB = strlen(pcB);
    if (uA + 1 + uB >= uSize)
    {
        return false;
    }
    memmove(acOut, pcA, uA);
    acOut[uA] = '\\';
    memcpy(acOut + uA + 1, pcB, uB + 1);
    return true;
}

bool Accept(const char* pcSource, const char* pcPath, char* acRoot, unsigned int uSize)
{
    if (!pcPath[0])
    {
        EawLog("foc install: %s is empty", pcSource);
        return false;
    }
    char acCheck[kPathSize];
    if (!Join(acCheck, sizeof(acCheck), pcPath, "GameData\\Data\\megafiles.xml") || !IsFile(acCheck))
    {
        EawLog("foc install: %s %s has no GameData\\Data\\megafiles.xml", pcSource, pcPath);
        return false;
    }
    if (!Join(acCheck, sizeof(acCheck), pcPath, "corruption\\Data\\megafiles.xml") || !IsFile(acCheck))
    {
        EawLog("foc install: %s %s has no corruption\\Data\\megafiles.xml", pcSource, pcPath);
        return false;
    }
    const size_t uLen = TrimmedLength(pcPath);
    if (uLen >= uSize)
    {
        EawLog("foc install: %s path is too long", pcSource);
        return false;
    }
    memcpy(acRoot, pcPath, uLen);
    acRoot[uLen] = 0;
    EawLog("foc install: %s from %s", acRoot, pcSource);
    return true;
}

bool ReadRegString(HKEY hRoot, const char* pcKey, const char* pcValue, REGSAM uView, char* acOut,
                   unsigned int uSize)
{
    acOut[0] = 0;
    HKEY hKey = 0;
    if (RegOpenKeyExA(hRoot, pcKey, 0, KEY_QUERY_VALUE | uView, &hKey) != ERROR_SUCCESS)
    {
        return false;
    }
    DWORD uType = 0;
    DWORD uBytes = uSize - 1;
    const LONG lResult = RegQueryValueExA(hKey, pcValue, 0, &uType, (BYTE*)acOut, &uBytes);
    RegCloseKey(hKey);
    if (lResult != ERROR_SUCCESS || uType != REG_SZ || uBytes > uSize - 1)
    {
        acOut[0] = 0;
        return false;
    }
    acOut[uBytes] = 0;
    return true;
}

char* ReadText(const char* pcPath, unsigned int* puLen)
{
    HANDLE hFile = CreateFileA(pcPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return 0;
    }
    LARGE_INTEGER kSize;
    char* pcText = 0;
    if (GetFileSizeEx(hFile, &kSize) && kSize.QuadPart >= 0 && kSize.QuadPart <= kTextMaxBytes)
    {
        const DWORD uSize = (DWORD)kSize.QuadPart;
        pcText = (char*)EawAlloc(uSize + 1);
        DWORD uRead = 0;
        if (pcText && ReadFile(hFile, pcText, uSize, &uRead, 0) && uRead == uSize)
        {
            pcText[uSize] = 0;
            *puLen = uSize;
        }
        else
        {
            EawFree(pcText);
            pcText = 0;
        }
    }
    CloseHandle(hFile);
    return pcText;
}

const char* NextString(const char* p, const char* pEnd, char* acOut, unsigned int uSize, bool* pbFit)
{
    while (p < pEnd && *p != '"')
    {
        ++p;
    }
    if (p >= pEnd)
    {
        return 0;
    }
    ++p;
    unsigned int uLen = 0;
    bool bFit = true;
    while (p < pEnd && *p != '"')
    {
        char c = *p++;
        if (c == '\\' && p < pEnd)
        {
            c = *p++;
        }
        if (uLen + 1 < uSize)
        {
            acOut[uLen++] = c;
        }
        else
        {
            bFit = false;
        }
    }
    if (p >= pEnd)
    {
        return 0;
    }
    acOut[uLen] = 0;
    *pbFit = bFit;
    return p + 1;
}

bool FindValue(const char* pcText, unsigned int uLen, const char* pcKey, char* acOut, unsigned int uSize)
{
    const char* p = pcText;
    const char* const pEnd = pcText + uLen;
    char acToken[kPathSize];
    bool bFit = false;
    while ((p = NextString(p, pEnd, acToken, sizeof(acToken), &bFit)) != 0)
    {
        if (bFit && _stricmp(acToken, pcKey) == 0)
        {
            return NextString(p, pEnd, acOut, uSize, &bFit) != 0 && bFit;
        }
    }
    return false;
}

bool InstallDirOk(const char* pcDir)
{
    if (!pcDir[0] || strcmp(pcDir, ".") == 0 || strcmp(pcDir, "..") == 0)
    {
        return false;
    }
    return strpbrk(pcDir, "\\/:") == 0;
}

bool FromManifest(const char* pcLibrary, char* acRoot, unsigned int uSize, bool* pbManifest)
{
    char acManifest[kPathSize];
    if (!Join(acManifest, sizeof(acManifest), pcLibrary, "steamapps\\appmanifest_32470.acf") ||
        !IsFile(acManifest))
    {
        return false;
    }
    *pbManifest = true;
    char acSource[kPathSize + 32];
    _snprintf(acSource, sizeof(acSource) - 1, "Steam library %s", pcLibrary);
    acSource[sizeof(acSource) - 1] = 0;
    unsigned int uLen = 0;
    char* pcText = ReadText(acManifest, &uLen);
    if (!pcText)
    {
        EawLog("foc install: %s appmanifest_32470.acf cannot be read", acSource);
        return false;
    }
    char acDir[kPathSize];
    const bool bDir = FindValue(pcText, uLen, "installdir", acDir, sizeof(acDir));
    EawFree(pcText);
    if (!bDir || !InstallDirOk(acDir))
    {
        EawLog("foc install: %s appmanifest_32470.acf has no usable installdir", acSource);
        return false;
    }
    char acCommon[kPathSize];
    char acPath[kPathSize];
    if (!Join(acCommon, sizeof(acCommon), pcLibrary, "steamapps\\common") ||
        !Join(acPath, sizeof(acPath), acCommon, acDir))
    {
        EawLog("foc install: %s path is too long", acSource);
        return false;
    }
    return Accept(acSource, acPath, acRoot, uSize);
}

bool FromLibraries(char* acRoot, unsigned int uSize)
{
    char acSteam[kPathSize];
    if (!ReadRegString(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", 0, acSteam, sizeof(acSteam)) ||
        !acSteam[0])
    {
        EawLog("foc install: Steam SteamPath not found");
        return false;
    }
    char acVdf[kPathSize];
    unsigned int uLen = 0;
    char* pcText = Join(acVdf, sizeof(acVdf), acSteam, "steamapps\\libraryfolders.vdf") ? ReadText(acVdf, &uLen) : 0;
    if (!pcText)
    {
        EawLog("foc install: Steam libraryfolders.vdf under %s cannot be read", acSteam);
        return false;
    }
    const char* p = pcText;
    const char* const pEnd = pcText + uLen;
    char acToken[kPathSize];
    bool bFit = false;
    bool bFound = false;
    bool bManifest = false;
    while (!bFound && (p = NextString(p, pEnd, acToken, sizeof(acToken), &bFit)) != 0)
    {
        if (!bFit || _stricmp(acToken, "path") != 0)
        {
            continue;
        }
        char acLibrary[kPathSize];
        p = NextString(p, pEnd, acLibrary, sizeof(acLibrary), &bFit);
        if (!p)
        {
            break;
        }
        if (bFit)
        {
            bFound = FromManifest(acLibrary, acRoot, uSize, &bManifest);
        }
    }
    EawFree(pcText);
    if (!bFound && !bManifest)
    {
        EawLog("foc install: no Steam library in %s holds steamapps\\appmanifest_32470.acf", acVdf);
    }
    return bFound;
}
}

bool FocInstall::Find(char* acRoot, unsigned int uSize)
{
    if (!acRoot || uSize == 0)
    {
        return false;
    }
    acRoot[0] = 0;
    char acPath[kPathSize];
    SetLastError(ERROR_SUCCESS);
    const DWORD uEnv = GetEnvironmentVariableA("SWBF2_FOC", acPath, sizeof(acPath));
    if (uEnv != 0 || GetLastError() != ERROR_ENVVAR_NOT_FOUND)
    {
        if (uEnv >= sizeof(acPath))
        {
            EawLog("foc install: SWBF2_FOC is too long");
            return false;
        }
        acPath[uEnv] = 0;
        return Accept("SWBF2_FOC", acPath, acRoot, uSize);
    }
    if (ReadRegString(HKEY_LOCAL_MACHINE, kLucasArtsKey, "installpath", KEY_WOW64_32KEY, acPath, sizeof(acPath)))
    {
        if (Accept("LucasArts FoC installpath", acPath, acRoot, uSize))
        {
            return true;
        }
    }
    else
    {
        EawLog("foc install: LucasArts FoC installpath not found");
    }
    static const REGSAM kauViews[2] = { KEY_WOW64_64KEY, KEY_WOW64_32KEY };
    static const char* const kapcViews[2] = { "Steam App 32470 InstallLocation (64-bit view)",
                                              "Steam App 32470 InstallLocation (32-bit view)" };
    for (int i = 0; i < 2; ++i)
    {
        if (!ReadRegString(HKEY_LOCAL_MACHINE, kSteamAppKey, "InstallLocation", kauViews[i], acPath, sizeof(acPath)))
        {
            EawLog("foc install: %s not found", kapcViews[i]);
        }
        else if (Accept(kapcViews[i], acPath, acRoot, uSize))
        {
            return true;
        }
    }
    return FromLibraries(acRoot, uSize);
}

const char* FocInstall::Root()
{
    if (!sbSearched)
    {
        sbSearched = true;
        sbFound = Find(sacRoot, sizeof(sacRoot));
    }
    return sbFound ? sacRoot : 0;
}
