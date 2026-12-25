#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "Mods.h"
#include "RedEngineFL/Util/RedLog.h"

#include <windows.h>

namespace Mods
{

namespace
{

const int kMaxMods = 64;
const size_t kNameChars = 64;

struct Mod
{
    wchar_t acName[kNameChars];
    char acNarrow[kNameChars];
    wchar_t acFolder[MAX_PATH];
    int iOrder;
};

Mod sakMods[kMaxMods + 1];
int siCount = 0;
wchar_t sacUi[MAX_PATH];
bool sbScanned = false;
Mod skShell;
char sacShellLvl[MAX_PATH];
wchar_t sacOverrides[MAX_PATH];

int CompareMods(const void* pA, const void* pB)
{
    const Mod& kA = *(const Mod*)pA;
    const Mod& kB = *(const Mod*)pB;
    if (kA.iOrder != kB.iOrder)
    {
        return kA.iOrder < kB.iOrder ? -1 : 1;
    }
    return _wcsicmp(kA.acName, kB.acName);
}

bool IsFolder(const wchar_t* pcPath)
{
    const DWORD uAttributes = GetFileAttributesW(pcPath);
    return uAttributes != INVALID_FILE_ATTRIBUTES && (uAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

void OverridesPath(const wchar_t* pcRoot, wchar_t* pcOut)
{
    if (sacOverrides[0])
    {
        wcscpy_s(pcOut, MAX_PATH, sacOverrides);
    }
    else
    {
        swprintf(pcOut, MAX_PATH, L"%lsmods.ini", pcRoot);
    }
}

bool NarrowName(const wchar_t* pcName, char* pcOut)
{
    size_t i = 0;
    for (; pcName[i]; ++i)
    {
        const wchar_t c = pcName[i];
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_'))
        {
            pcOut[0] = '\0';
            return false;
        }
        pcOut[i] = (char)c;
    }
    pcOut[i] = '\0';
    return i > 0;
}

void AddCore()
{
    Mod& kCore = sakMods[0];
    wcscpy_s(kCore.acName, L"Core");
    strcpy_s(kCore.acNarrow, "Core");
    kCore.acFolder[0] = L'\0';
    kCore.iOrder = 0;
    siCount = 1;
}

bool ModsRoot(wchar_t* pcRoot, bool bLog)
{
    const DWORD uRoot = GetFullPathNameW(L"mods\\", MAX_PATH, pcRoot, 0);
    if (uRoot == 0 || uRoot + kNameChars + 16 >= MAX_PATH)
    {
        if (bLog)
        {
            LOG(LogLoad, Warning, "Mods folder path is too long, no mods loaded");
        }
        return false;
    }
    if (!IsFolder(pcRoot))
    {
        if (bLog)
        {
            LOG(LogLoad, Inform, "No mods folder");
        }
        return false;
    }
    return true;
}

struct ModFolder
{
    const wchar_t* pcRoot;
    const wchar_t* pcName;
    const wchar_t* pcIni;
    bool bEnabled;
};

typedef void (*ModFolderVisit)(const ModFolder& kFolder, void* pUser);

void ForEachModFolder(bool bLog, ModFolderVisit pfnVisit, void* pUser)
{
    wchar_t acRoot[MAX_PATH];
    if (!ModsRoot(acRoot, bLog))
    {
        return;
    }
    wchar_t acOverrides[MAX_PATH];
    OverridesPath(acRoot, acOverrides);
    if (bLog && GetPrivateProfileIntW(L"Enabled", L"Core", 1, acOverrides) == 0)
    {
        LOG(LogLoad, Warning, "Mod Core cannot be disabled, [Enabled] Core=0 ignored");
    }
    wchar_t acFind[MAX_PATH];
    swprintf(acFind, MAX_PATH, L"%ls*", acRoot);

    WIN32_FIND_DATAW kFind;
    HANDLE hFind = FindFirstFileW(acFind, &kFind);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return;
    }
    do
    {
        if ((kFind.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 || kFind.cFileName[0] == L'.' ||
            wcslen(kFind.cFileName) >= kNameChars)
        {
            continue;
        }
        if (_wcsicmp(kFind.cFileName, L"Core") == 0)
        {
            if (bLog)
            {
                LOG(LogLoad, Warning, "Mod folder %ls ignored, Core is built in", kFind.cFileName);
            }
            continue;
        }
        wchar_t acIni[MAX_PATH];
        swprintf(acIni, MAX_PATH, L"%ls%ls\\mod.ini", acRoot, kFind.cFileName);
        if (GetFileAttributesW(acIni) == INVALID_FILE_ATTRIBUTES)
        {
            continue;
        }
        const UINT uDefault = GetPrivateProfileIntW(L"Mod", L"Enabled", 0, acIni);
        ModFolder kFolder;
        kFolder.pcRoot = acRoot;
        kFolder.pcName = kFind.cFileName;
        kFolder.pcIni = acIni;
        kFolder.bEnabled = GetPrivateProfileIntW(L"Enabled", kFind.cFileName, uDefault, acOverrides) != 0;
        pfnVisit(kFolder, pUser);
    } while (FindNextFileW(hFind, &kFind));
    FindClose(hFind);
}

void ScanVisit(const ModFolder& kFolder, void*)
{
    if (!kFolder.bEnabled)
    {
        LOG(LogLoad, Inform, "Mod %ls disabled", kFolder.pcName);
        return;
    }
    if (siCount == kMaxMods + 1)
    {
        LOG(LogLoad, Warning, "Mod %ls skipped, more than %d mods", kFolder.pcName, kMaxMods);
        return;
    }
    Mod& kMod = sakMods[siCount++];
    wcscpy_s(kMod.acName, kFolder.pcName);
    if (!NarrowName(kMod.acName, kMod.acNarrow))
    {
        LOG(LogLoad, Warning, "Mod %ls loads no settings, its folder name is not [A-Za-z0-9_]", kMod.acName);
    }
    swprintf(kMod.acFolder, MAX_PATH, L"%ls%ls", kFolder.pcRoot, kFolder.pcName);
    kMod.iOrder = (int)GetPrivateProfileIntW(L"Mod", L"Order", 0, kFolder.pcIni);
}

bool ReadShellKeys(const wchar_t* pcIni, wchar_t* pcPlatform, size_t uPlatform, wchar_t* pcLvl, size_t uLvl,
                   DWORD& uLvlLength)
{
    GetPrivateProfileStringW(L"Shell", L"Platform", L"", pcPlatform, (DWORD)uPlatform, pcIni);
    uLvlLength = GetPrivateProfileStringW(L"Shell", L"Lvl", L"", pcLvl, (DWORD)uLvl, pcIni);
    return pcPlatform[0] || pcLvl[0];
}

bool DeclaresShell(const wchar_t* pcFolder)
{
    wchar_t acIni[MAX_PATH];
    swprintf(acIni, MAX_PATH, L"%ls\\mod.ini", pcFolder);
    wchar_t acPlatform[16];
    wchar_t acLvl[kNameChars];
    DWORD uLvl = 0;
    return ReadShellKeys(acIni, acPlatform, _countof(acPlatform), acLvl, _countof(acLvl), uLvl);
}

void ScanFolder()
{
    ForEachModFolder(true, ScanVisit, 0);

    qsort(sakMods + 1, siCount - 1, sizeof(Mod), CompareMods);
    const wchar_t* pcUiMod = 0;
    for (int i = 1; i < siCount; ++i)
    {
        LOG(LogLoad, Inform, "Mod %ls enabled, order %d", sakMods[i].acName, sakMods[i].iOrder);
        wchar_t acUi[MAX_PATH];
        swprintf(acUi, MAX_PATH, L"%ls\\ui", sakMods[i].acFolder);
        if (IsFolder(acUi) && !DeclaresShell(sakMods[i].acFolder))
        {
            wcscpy_s(sacUi, acUi);
            pcUiMod = sakMods[i].acName;
        }
    }
    if (pcUiMod)
    {
        LOG(LogLoad, Inform, "Ui from mod %ls", pcUiMod);
    }
}

bool LvlName(const wchar_t* pcName, char* pcOut, size_t uOut)
{
    size_t i = 0;
    for (; pcName[i]; ++i)
    {
        const wchar_t c = pcName[i];
        if (i + 1 >= uOut ||
            !((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' ||
              (c == L'.' && i > 0)))
        {
            pcOut[0] = '\0';
            return false;
        }
        pcOut[i] = (char)c;
    }
    pcOut[i] = '\0';
    return i > 0;
}

void ShellVisit(const ModFolder& kFolder, void*)
{
    if (!kFolder.bEnabled)
    {
        return;
    }
    wchar_t acPlatform[16];
    wchar_t acLvl[kNameChars];
    DWORD uLvl = 0;
    if (!ReadShellKeys(kFolder.pcIni, acPlatform, _countof(acPlatform), acLvl, _countof(acLvl), uLvl))
    {
        return;
    }
    Mod kCandidate;
    wcscpy_s(kCandidate.acName, kFolder.pcName);
    kCandidate.iOrder = (int)GetPrivateProfileIntW(L"Mod", L"Order", 0, kFolder.pcIni);
    char acLvlNarrow[kNameChars];
    if (!acPlatform[0] || !acLvl[0])
    {
        LOG(LogLoad, Warning, "Mod %ls shell refused: %s", kCandidate.acName, "needs both Platform and Lvl");
        return;
    }
    if (wcscmp(acPlatform, L"PS2") != 0)
    {
        LOG(LogLoad, Warning, "Mod %ls shell refused: %s", kCandidate.acName, "Platform must be PS2");
        return;
    }
    if (!NarrowName(kCandidate.acName, kCandidate.acNarrow))
    {
        LOG(LogLoad, Warning, "Mod %ls shell refused: %s", kCandidate.acName,
            "folder name is not [A-Za-z0-9_]");
        return;
    }
    if (uLvl + 1 >= kNameChars || !LvlName(acLvl, acLvlNarrow, kNameChars))
    {
        LOG(LogLoad, Warning, "Mod %ls shell refused: %s", kCandidate.acName,
            "Lvl is not a plain [A-Za-z0-9_.] file name");
        return;
    }
    swprintf(kCandidate.acFolder, MAX_PATH, L"%ls%ls", kFolder.pcRoot, kCandidate.acName);
    wchar_t acLvlPath[MAX_PATH];
    swprintf(acLvlPath, MAX_PATH, L"%ls\\%ls", kCandidate.acFolder, acLvl);
    const DWORD uAttributes = GetFileAttributesW(acLvlPath);
    if (uAttributes == INVALID_FILE_ATTRIBUTES || (uAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
    {
        LOG(LogLoad, Warning, "Mod %ls shell refused: %s", kCandidate.acName, "Lvl file not found");
        return;
    }
    if (skShell.acName[0] && CompareMods(&kCandidate, &skShell) < 0)
    {
        return;
    }
    skShell = kCandidate;
    sprintf_s(sacShellLvl, "mods\\%s\\%s", kCandidate.acNarrow, acLvlNarrow);
}

}

void RescanShell()
{
    skShell.acName[0] = L'\0';
    skShell.acFolder[0] = L'\0';
    sacShellLvl[0] = '\0';
    ForEachModFolder(false, ShellVisit, 0);

    if (skShell.acName[0])
    {
        LOG(LogLoad, Inform, "Shell mod %ls platform %s lvl %s", skShell.acName, ShellPlatform(),
            strrchr(sacShellLvl, '\\') + 1);
    }
    else
    {
        LOG(LogLoad, Inform, "Shell mod none");
    }
}

const char* ShellPlatform()
{
    return skShell.acName[0] ? "PS2" : 0;
}

const char* ShellLvlPath()
{
    return sacShellLvl[0] ? sacShellLvl : 0;
}

const wchar_t* ShellFolder()
{
    return skShell.acFolder[0] ? skShell.acFolder : 0;
}

void Scan()
{
    if (sbScanned)
    {
        return;
    }
    sbScanned = true;
    AddCore();
    ScanFolder();
}

int Count()
{
    Scan();
    return siCount;
}

const char* Name(int i)
{
    if (i < 0 || i >= Count() || !sakMods[i].acNarrow[0])
    {
        return 0;
    }
    return sakMods[i].acNarrow;
}

const wchar_t* Folder(int i)
{
    if (i < 0 || i >= Count() || !sakMods[i].acFolder[0])
    {
        return 0;
    }
    return sakMods[i].acFolder;
}

const wchar_t* UiFolder()
{
    Scan();
    return sacUi[0] ? sacUi : 0;
}

namespace
{

struct ListedMod
{
    ModEntry kEntry;
    wchar_t acName[kNameChars];
    int iOrder;
};

int CompareListed(const void* pA, const void* pB)
{
    const ListedMod& kA = *(const ListedMod*)pA;
    const ListedMod& kB = *(const ListedMod*)pB;
    if (kA.iOrder != kB.iOrder)
    {
        return kA.iOrder < kB.iOrder ? -1 : 1;
    }
    return _wcsicmp(kA.acName, kB.acName);
}

ListedMod sakListed[kMaxMods];

struct ListVisitState
{
    int iMax;
    int iCount;
};

void ListVisit(const ModFolder& kFolder, void* pUser)
{
    ListVisitState& kState = *(ListVisitState*)pUser;
    if (kState.iCount == kState.iMax)
    {
        LOG(LogLoad, Warning, "Mod %ls not listed, more than %d mods", kFolder.pcName, kState.iMax);
        return;
    }
    ListedMod& kMod = sakListed[kState.iCount];
    if (!NarrowName(kFolder.pcName, kMod.kEntry.acName))
    {
        LOG(LogLoad, Warning, "Mod %ls not listed, its folder name is not [A-Za-z0-9_]", kFolder.pcName);
        return;
    }
    wcscpy_s(kMod.acName, kFolder.pcName);
    kMod.kEntry.bEnabled = kFolder.bEnabled;
    kMod.iOrder = (int)GetPrivateProfileIntW(L"Mod", L"Order", 0, kFolder.pcIni);
    ++kState.iCount;
}

}

bool SetOverridesFile(const wchar_t* pcPath)
{
    return pcPath && wcslen(pcPath) + 4 < MAX_PATH && wcscpy_s(sacOverrides, pcPath) == 0;
}

int ListAll(ModEntry* pEntries, int iMax)
{
    if (!pEntries || iMax <= 0)
    {
        return 0;
    }
    ListVisitState kState;
    kState.iMax = iMax > kMaxMods ? kMaxMods : iMax;
    kState.iCount = 0;
    ForEachModFolder(false, ListVisit, &kState);
    const int iCount = kState.iCount;

    qsort(sakListed, iCount, sizeof(ListedMod), CompareListed);
    for (int i = 0; i < iCount; ++i)
    {
        pEntries[i] = sakListed[i].kEntry;
    }
    return iCount;
}

bool WriteEnabled(const char* const* ppcNames, const bool* pbEnabled, int iCount)
{
    if (!ppcNames || !pbEnabled || iCount < 0 || iCount > kMaxMods)
    {
        LOG(LogLoad, Warning, "Mods enabled write refused: %s", "bad arguments");
        return false;
    }
    static ModEntry sakKnown[kMaxMods];
    const int iKnown = ListAll(sakKnown, kMaxMods);
    for (int i = 0; i < iCount; ++i)
    {
        if (!ppcNames[i] || _stricmp(ppcNames[i], "Core") == 0)
        {
            LOG(LogLoad, Warning, "Mods enabled write refused: %s", "Core cannot be switched");
            return false;
        }
        int iMatch = -1;
        for (int j = 0; j < iKnown && iMatch < 0; ++j)
        {
            if (strcmp(ppcNames[i], sakKnown[j].acName) == 0)
            {
                iMatch = j;
            }
        }
        if (iMatch < 0)
        {
            LOG(LogLoad, Warning, "Mods enabled write refused: %s", "name is not a mod folder");
            return false;
        }
    }
    if (iCount == 0)
    {
        return true;
    }
    wchar_t acRoot[MAX_PATH];
    if (!ModsRoot(acRoot, false))
    {
        return false;
    }
    wchar_t acPath[MAX_PATH];
    wchar_t acTemp[MAX_PATH];
    OverridesPath(acRoot, acPath);
    if (swprintf(acTemp, MAX_PATH, L"%ls.tmp", acPath) < 0)
    {
        return false;
    }
    SetFileAttributesW(acTemp, FILE_ATTRIBUTE_NORMAL);
    DeleteFileW(acTemp);
    if (!CopyFileW(acPath, acTemp, FALSE) && GetLastError() != ERROR_FILE_NOT_FOUND)
    {
        DeleteFileW(acTemp);
        LOG(LogLoad, Warning, "Mods enabled flags could not be written to %ls", acPath);
        return false;
    }
    SetFileAttributesW(acTemp, FILE_ATTRIBUTE_NORMAL);
    bool bOk = true;
    for (int i = 0; i < iCount; ++i)
    {
        wchar_t acKey[kNameChars];
        swprintf(acKey, kNameChars, L"%hs", ppcNames[i]);
        bOk = WritePrivateProfileStringW(L"Enabled", acKey, pbEnabled[i] ? L"1" : L"0", acTemp) != 0 && bOk;
    }
    WritePrivateProfileStringW(0, 0, 0, acTemp);
    if (bOk)
    {
        bOk = MoveFileExW(acTemp, acPath, MOVEFILE_REPLACE_EXISTING) != 0;
    }
    if (!bOk)
    {
        DeleteFileW(acTemp);
        LOG(LogLoad, Warning, "Mods enabled flags could not be written to %ls", acPath);
    }
    return bOk;
}

}
