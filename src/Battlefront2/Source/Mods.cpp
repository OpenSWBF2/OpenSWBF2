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

void ScanFolder()
{
    wchar_t acRoot[MAX_PATH];
    const DWORD uRoot = GetFullPathNameW(L"mods\\", MAX_PATH, acRoot, 0);
    if (uRoot == 0 || uRoot + kNameChars + 16 >= MAX_PATH)
    {
        LOG(LogLoad, Warning, "Mods folder path is too long, no mods loaded");
        return;
    }
    if (!IsFolder(acRoot))
    {
        LOG(LogLoad, Inform, "No mods folder");
        return;
    }

    wchar_t acOverrides[MAX_PATH];
    swprintf(acOverrides, MAX_PATH, L"%lsmods.ini", acRoot);
    if (GetPrivateProfileIntW(L"Enabled", L"Core", 1, acOverrides) == 0)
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
            LOG(LogLoad, Warning, "Mod folder %ls ignored, Core is built in", kFind.cFileName);
            continue;
        }
        wchar_t acIni[MAX_PATH];
        swprintf(acIni, MAX_PATH, L"%ls%ls\\mod.ini", acRoot, kFind.cFileName);
        if (GetFileAttributesW(acIni) == INVALID_FILE_ATTRIBUTES)
        {
            continue;
        }
        const UINT uDefault = GetPrivateProfileIntW(L"Mod", L"Enabled", 0, acIni);
        if (!GetPrivateProfileIntW(L"Enabled", kFind.cFileName, uDefault, acOverrides))
        {
            LOG(LogLoad, Inform, "Mod %ls disabled", kFind.cFileName);
            continue;
        }
        if (siCount == kMaxMods + 1)
        {
            LOG(LogLoad, Warning, "Mod %ls skipped, more than %d mods", kFind.cFileName, kMaxMods);
            continue;
        }
        Mod& kMod = sakMods[siCount++];
        wcscpy_s(kMod.acName, kFind.cFileName);
        if (!NarrowName(kMod.acName, kMod.acNarrow))
        {
            LOG(LogLoad, Warning, "Mod %ls loads no settings, its folder name is not [A-Za-z0-9_]", kMod.acName);
        }
        swprintf(kMod.acFolder, MAX_PATH, L"%ls%ls", acRoot, kFind.cFileName);
        kMod.iOrder = (int)GetPrivateProfileIntW(L"Mod", L"Order", 0, acIni);
    } while (FindNextFileW(hFind, &kFind));
    FindClose(hFind);

    qsort(sakMods + 1, siCount - 1, sizeof(Mod), CompareMods);
    const wchar_t* pcUiMod = 0;
    for (int i = 1; i < siCount; ++i)
    {
        LOG(LogLoad, Inform, "Mod %ls enabled, order %d", sakMods[i].acName, sakMods[i].iOrder);
        wchar_t acUi[MAX_PATH];
        swprintf(acUi, MAX_PATH, L"%ls\\ui", sakMods[i].acFolder);
        if (IsFolder(acUi))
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

}
