#include "EawFL/FocVfs.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocMeg.h"

#include "pugixml.hpp"

#include <windows.h>
#include <algorithm>
#include <stdio.h>
#include <string.h>

namespace
{
const unsigned int kMaxRoots = 8;
const unsigned int kAllRoots = ~0u;
const unsigned int kMaxArchives = 128;
const size_t kKeySize = MAX_PATH;

const char* const kFixedArchives[] = {
    "Data\\Patch.meg",
    "Data\\Patch2.meg",
    "Data\\64Patch.meg",
    "Data\\Audio\\SFX\\sfx2d_non_localized.meg",
    "Data\\Audio\\SFX\\sfx3d_non_localized.meg",
    "Data\\Audio\\SFX\\sfx2d_english.meg",
};

struct Loose
{
    char* pcKey;
    unsigned int uSize;
};

struct Root
{
    char acPath[MAX_PATH];
    Loose* pLoose;
    unsigned int uLoose;
    unsigned int uCap;
    FocVfs::RootCounts kCounts;
};

struct Hit
{
    const FocMeg* pMeg;
    const FocMegEntry* pEntry;
    const Root* pRoot;
    const Loose* pLoose;
};

Root sRoots[kMaxRoots];
unsigned int suRoots;
FocMeg sArchives[kMaxArchives];
unsigned int suArchiveRoot[kMaxArchives];
unsigned int suArchives;

bool Normalise(const char* pcIn, char* acOut, size_t uSize)
{
    if (!pcIn || !pcIn[0] || pcIn[0] == '\\' || pcIn[0] == '/')
    {
        return false;
    }
    size_t uLen = 0;
    size_t uSegment = 0;
    for (const char* p = pcIn;; ++p)
    {
        char ch = *p;
        if (ch == '/')
        {
            ch = '\\';
        }
        if (ch == ':')
        {
            return false;
        }
        if (ch == '\\' || ch == 0)
        {
            if (uLen - uSegment == 2 && acOut[uSegment] == '.' && acOut[uSegment + 1] == '.')
            {
                return false;
            }
            uSegment = uLen + 1;
        }
        if (uLen + 1 >= uSize)
        {
            return false;
        }
        acOut[uLen++] = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
        if (ch == 0)
        {
            return true;
        }
    }
}

bool Join(char* acOut, size_t uSize, const char* pcA, const char* pcB)
{
    const int iLen = _snprintf(acOut, uSize, "%s\\%s", pcA, pcB);
    return iLen >= 0 && (size_t)iLen < uSize;
}

bool EndsWithNoCase(const char* pcText, const char* pcEnd)
{
    const size_t uText = strlen(pcText);
    const size_t uEnd = strlen(pcEnd);
    return uText >= uEnd && _stricmp(pcText + uText - uEnd, pcEnd) == 0;
}

const Loose* FindLoose(const Root& kRoot, const char* pcKey)
{
    unsigned int uLo = 0;
    unsigned int uHi = kRoot.uLoose;
    while (uLo < uHi)
    {
        const unsigned int uMid = uLo + (uHi - uLo) / 2;
        const int iCmp = strcmp(kRoot.pLoose[uMid].pcKey, pcKey);
        if (iCmp == 0)
        {
            return &kRoot.pLoose[uMid];
        }
        if (iCmp < 0)
        {
            uLo = uMid + 1;
        }
        else
        {
            uHi = uMid;
        }
    }
    return 0;
}

bool Resolve(const char* pcKey, Hit* pHit)
{
    memset(pHit, 0, sizeof(*pHit));
    const unsigned int uCurrentFirst = suRoots > 1 ? 1 : 0;
    for (unsigned int r = suRoots; r-- > uCurrentFirst;)
    {
        const Loose* pLoose = FindLoose(sRoots[r], pcKey);
        if (pLoose)
        {
            pHit->pRoot = &sRoots[r];
            pHit->pLoose = pLoose;
            return pLoose->uSize > 0;
        }
    }
    for (unsigned int a = suArchives; a-- > 0;)
    {
        const FocMegEntry* pEntry = sArchives[a].Find(pcKey);
        if (pEntry)
        {
            pHit->pMeg = &sArchives[a];
            pHit->pEntry = pEntry;
            pHit->pRoot = &sRoots[suArchiveRoot[a]];
            return true;
        }
    }
    if (suRoots > 1)
    {
        const Loose* pLoose = FindLoose(sRoots[0], pcKey);
        if (pLoose)
        {
            pHit->pRoot = &sRoots[0];
            pHit->pLoose = pLoose;
            return pLoose->uSize > 0;
        }
    }
    return false;
}

bool FindArchiveInRoot(unsigned int uRoot, const char* pcKey, Hit* pHit)
{
    for (unsigned int a = suArchives; a-- > 0;)
    {
        const FocMegEntry* pEntry = suArchiveRoot[a] == uRoot ? sArchives[a].Find(pcKey) : 0;
        if (pEntry)
        {
            pHit->pMeg = &sArchives[a];
            pHit->pEntry = pEntry;
            pHit->pRoot = &sRoots[uRoot];
            return true;
        }
    }
    return false;
}

bool ResolveInRoot(unsigned int uRoot, const char* pcKey, Hit* pHit)
{
    memset(pHit, 0, sizeof(*pHit));
    const bool bLooseFirst = uRoot > 0 || suRoots == 1;
    if (!bLooseFirst && FindArchiveInRoot(uRoot, pcKey, pHit))
    {
        return true;
    }
    const Loose* pLoose = FindLoose(sRoots[uRoot], pcKey);
    if (pLoose)
    {
        pHit->pRoot = &sRoots[uRoot];
        pHit->pLoose = pLoose;
        return pLoose->uSize > 0;
    }
    return bLooseFirst && FindArchiveInRoot(uRoot, pcKey, pHit);
}

bool ResolveIn(unsigned int uRoot, const char* pcKey, Hit* pHit)
{
    return uRoot == kAllRoots ? Resolve(pcKey, pHit) : uRoot < suRoots && ResolveInRoot(uRoot, pcKey, pHit);
}

bool Lookup(const char* pcKey, Hit* pHit)
{
    char acKey[kKeySize];
    if (!Normalise(pcKey, acKey, sizeof(acKey)))
    {
        EawLog("vfs refused key %s", pcKey ? pcKey : "(null)");
        return false;
    }
    return Resolve(acKey, pHit);
}

size_t HitSize(const Hit& kHit)
{
    return kHit.pEntry ? kHit.pEntry->uSize : kHit.pLoose->uSize;
}

void MountArchive(unsigned int uRoot, const char* pcRel)
{
    Root& kRoot = sRoots[uRoot];
    char acRel[kKeySize];
    char acPath[MAX_PATH];
    if (!Normalise(pcRel, acRel, sizeof(acRel)) || !Join(acPath, sizeof(acPath), kRoot.acPath, pcRel))
    {
        EawLog("vfs: %s: archive name %s refused", kRoot.acPath, pcRel);
        ++kRoot.kCounts.uRefused;
        return;
    }
    const DWORD uAttr = GetFileAttributesA(acPath);
    if (uAttr == INVALID_FILE_ATTRIBUTES || (uAttr & FILE_ATTRIBUTE_DIRECTORY))
    {
        ++kRoot.kCounts.uSkipped;
        return;
    }
    if (suArchives == kMaxArchives)
    {
        EawLog("vfs: %s: more than %u archives, %s refused", kRoot.acPath, kMaxArchives, pcRel);
        ++kRoot.kCounts.uRefused;
        return;
    }
    if (!sArchives[suArchives].Open(acPath))
    {
        ++kRoot.kCounts.uRefused;
        return;
    }
    suArchiveRoot[suArchives] = uRoot;
    ++suArchives;
    ++kRoot.kCounts.uArchives;
}

bool AddLoose(Root& kRoot, const char* pcKey, unsigned int uSize)
{
    if (kRoot.uLoose == kRoot.uCap)
    {
        const unsigned int uCap = kRoot.uCap ? kRoot.uCap * 2 : 64;
        Loose* pNew = (Loose*)EawAlloc(uCap * sizeof(Loose));
        if (!pNew)
        {
            return false;
        }
        if (kRoot.uLoose)
        {
            memcpy(pNew, kRoot.pLoose, kRoot.uLoose * sizeof(Loose));
        }
        EawFree(kRoot.pLoose);
        kRoot.pLoose = pNew;
        kRoot.uCap = uCap;
    }
    char* pcCopy = (char*)EawAlloc(strlen(pcKey) + 1);
    if (!pcCopy)
    {
        return false;
    }
    strcpy(pcCopy, pcKey);
    kRoot.pLoose[kRoot.uLoose].pcKey = pcCopy;
    kRoot.pLoose[kRoot.uLoose].uSize = uSize;
    ++kRoot.uLoose;
    return true;
}

void WalkLoose(Root& kRoot, const char* pcRel)
{
    char acPattern[MAX_PATH];
    if (!Join(acPattern, sizeof(acPattern), kRoot.acPath, pcRel) || strlen(acPattern) + 2 >= sizeof(acPattern))
    {
        EawLog("vfs: %s: path %s too long, skipped", kRoot.acPath, pcRel);
        return;
    }
    strcat(acPattern, "\\*");
    WIN32_FIND_DATAA kFind;
    HANDLE hFind = FindFirstFileA(acPattern, &kFind);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return;
    }
    do
    {
        const char* pcName = kFind.cFileName;
        if (strcmp(pcName, ".") == 0 || strcmp(pcName, "..") == 0)
        {
            continue;
        }
        char acRel[kKeySize];
        if (!Join(acRel, sizeof(acRel), pcRel, pcName))
        {
            EawLog("vfs: %s: path %s\\%s too long, skipped", kRoot.acPath, pcRel, pcName);
            continue;
        }
        if (kFind.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            if (!(kFind.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            {
                WalkLoose(kRoot, acRel);
            }
            continue;
        }
        if (EndsWithNoCase(pcName, ".meg"))
        {
            continue;
        }
        char acKey[kKeySize];
        if (kFind.nFileSizeHigh != 0 || !Normalise(acRel, acKey, sizeof(acKey)))
        {
            EawLog("vfs: %s: loose file %s refused", kRoot.acPath, acRel);
            ++kRoot.kCounts.uRefused;
            continue;
        }
        if (!AddLoose(kRoot, acKey, kFind.nFileSizeLow))
        {
            EawLog("vfs: %s: out of memory at loose file %s", kRoot.acPath, acRel);
            ++kRoot.kCounts.uRefused;
            continue;
        }
        ++kRoot.kCounts.uLoose;
    } while (FindNextFileA(hFind, &kFind));
    FindClose(hFind);
}

bool LooseLess(const Loose& kA, const Loose& kB)
{
    return strcmp(kA.pcKey, kB.pcKey) < 0;
}

unsigned int CountKeys(unsigned int uRoot)
{
    unsigned int uKeys = 0;
    for (unsigned int a = 0; a < suArchives; ++a)
    {
        if (suArchiveRoot[a] != uRoot)
        {
            continue;
        }
        for (unsigned int i = 0; i < sArchives[a].Count(); ++i)
        {
            const char* pcKey = sArchives[a].Entry(i).pcKey;
            bool bLater = false;
            for (unsigned int b = a + 1; b < suArchives && !bLater; ++b)
            {
                bLater = suArchiveRoot[b] == uRoot && sArchives[b].Find(pcKey) != 0;
            }
            uKeys += bLater ? 0 : 1;
        }
    }
    return uKeys;
}

void Visit(unsigned int uRoot, const char* pcKey, const char* pcPrefix, size_t uPrefix, const char* pcExt,
           const void* pSource, FocVfs::Visitor pfnVisit, void* pUser)
{
    if (strncmp(pcKey, pcPrefix, uPrefix) != 0 || (pcExt && !EndsWithNoCase(pcKey, pcExt)))
    {
        return;
    }
    Hit kHit;
    if (ResolveIn(uRoot, pcKey, &kHit) && (kHit.pEntry ? (const void*)kHit.pEntry : (const void*)kHit.pLoose) == pSource)
    {
        pfnVisit(pcKey, HitSize(kHit), pUser);
    }
}
}

bool FocVfs::Mount(const char* pcRoot)
{
    if (suRoots == kMaxRoots)
    {
        EawLog("vfs: more than %u roots, %s refused", kMaxRoots, pcRoot);
        return false;
    }
    Root& kRoot = sRoots[suRoots];
    memset(&kRoot, 0, sizeof(kRoot));
    const size_t uLen = strlen(pcRoot);
    if (uLen >= sizeof(kRoot.acPath))
    {
        EawLog("vfs: root path too long");
        return false;
    }
    memcpy(kRoot.acPath, pcRoot, uLen + 1);

    char acList[MAX_PATH];
    pugi::xml_document kDoc;
    if (!Join(acList, sizeof(acList), pcRoot, "Data\\megafiles.xml") || !kDoc.load_file(acList))
    {
        EawLog("vfs: %s has no readable Data\\megafiles.xml", pcRoot);
        return false;
    }
    const unsigned int uRoot = suRoots++;

    for (pugi::xml_node kFile = kDoc.child("Mega_Files").child("File"); kFile; kFile = kFile.next_sibling("File"))
    {
        const char* pcText = kFile.child_value();
        while (*pcText == ' ' || *pcText == '\t' || *pcText == '\r' || *pcText == '\n')
        {
            ++pcText;
        }
        char acRel[kKeySize];
        size_t uText = strlen(pcText);
        while (uText > 0 && (pcText[uText - 1] == ' ' || pcText[uText - 1] == '\t' || pcText[uText - 1] == '\r' ||
                             pcText[uText - 1] == '\n'))
        {
            --uText;
        }
        if (uText == 0)
        {
            continue;
        }
        if (uText >= sizeof(acRel))
        {
            EawLog("vfs: %s: archive name too long, refused", pcRoot);
            ++kRoot.kCounts.uRefused;
            continue;
        }
        memcpy(acRel, pcText, uText);
        acRel[uText] = 0;
        MountArchive(uRoot, acRel);
    }
    for (unsigned int i = 0; i < sizeof(kFixedArchives) / sizeof(kFixedArchives[0]); ++i)
    {
        MountArchive(uRoot, kFixedArchives[i]);
    }

    WalkLoose(kRoot, "Data");
    std::sort(kRoot.pLoose, kRoot.pLoose + kRoot.uLoose, LooseLess);
    kRoot.kCounts.uKeys = CountKeys(uRoot);
    return true;
}

bool FocVfs::MountUnder(const char* pcInstall, const char* pcName)
{
    char acRoot[MAX_PATH];
    if (!Join(acRoot, sizeof(acRoot), pcInstall, pcName))
    {
        EawLog("vfs: root %s\\%s is too long", pcInstall, pcName);
        return false;
    }
    return Mount(acRoot);
}

void FocVfs::Unmount()
{
    for (unsigned int a = 0; a < suArchives; ++a)
    {
        sArchives[a].Close();
    }
    suArchives = 0;
    for (unsigned int r = 0; r < suRoots; ++r)
    {
        for (unsigned int i = 0; i < sRoots[r].uLoose; ++i)
        {
            EawFree(sRoots[r].pLoose[i].pcKey);
        }
        EawFree(sRoots[r].pLoose);
        memset(&sRoots[r], 0, sizeof(sRoots[r]));
    }
    suRoots = 0;
}

unsigned int FocVfs::RootCount()
{
    return suRoots;
}

const FocVfs::RootCounts* FocVfs::Counts(unsigned int uRoot)
{
    return uRoot < suRoots ? &sRoots[uRoot].kCounts : 0;
}

bool FocVfs::ValidKey(const char* pcKey)
{
    char acKey[kKeySize];
    return Normalise(pcKey, acKey, sizeof(acKey));
}

bool FocVfs::Exists(const char* pcKey)
{
    Hit kHit;
    return Lookup(pcKey, &kHit);
}

size_t FocVfs::Size(const char* pcKey)
{
    Hit kHit;
    return Lookup(pcKey, &kHit) ? HitSize(kHit) : 0;
}

namespace
{
void* ReadHit(const Hit& kHit, const char* pcKey, size_t* puSize)
{
    if (kHit.pEntry)
    {
        const size_t uSize = kHit.pEntry->uSize;
        char* pcData = (char*)EawAlloc(uSize + 1);
        if (!pcData)
        {
            EawLog("vfs: out of memory reading %s", pcKey);
            return 0;
        }
        if (!kHit.pMeg->ReadRange(*kHit.pEntry, pcData))
        {
            EawLog("vfs: read of %s from %s failed", pcKey, kHit.pMeg->Path());
            EawFree(pcData);
            return 0;
        }
        pcData[uSize] = 0;
        if (puSize)
        {
            *puSize = uSize;
        }
        return pcData;
    }

    char acPath[MAX_PATH];
    if (!Join(acPath, sizeof(acPath), kHit.pRoot->acPath, kHit.pLoose->pcKey))
    {
        return 0;
    }
    HANDLE hFile = CreateFileA(acPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        EawLog("vfs: cannot open %s", acPath);
        return 0;
    }
    char* pcData = 0;
    LARGE_INTEGER kSize;
    if (GetFileSizeEx(hFile, &kSize) && kSize.QuadPart >= 0 && kSize.QuadPart <= 0x7FFFFFFF)
    {
        const DWORD uSize = (DWORD)kSize.QuadPart;
        pcData = (char*)EawAlloc((size_t)uSize + 1);
        DWORD uRead = 0;
        if (pcData && ReadFile(hFile, pcData, uSize, &uRead, 0) && uRead == uSize)
        {
            pcData[uSize] = 0;
            if (puSize)
            {
                *puSize = uSize;
            }
        }
        else
        {
            EawFree(pcData);
            pcData = 0;
        }
    }
    CloseHandle(hFile);
    if (!pcData)
    {
        EawLog("vfs: read of %s failed", acPath);
    }
    return pcData;
}
}

void* FocVfs::Read(const char* pcKey, size_t* puSize)
{
    if (puSize)
    {
        *puSize = 0;
    }
    Hit kHit;
    return Lookup(pcKey, &kHit) ? ReadHit(kHit, pcKey, puSize) : 0;
}

void FocVfs::Free(void* p)
{
    EawFree(p);
}

bool FocVfs::Where(const char* pcKey, char* acOut, size_t uSize)
{
    Hit kHit;
    if (!uSize || !Lookup(pcKey, &kHit))
    {
        return false;
    }
    int iLen = 0;
    if (kHit.pEntry)
    {
        iLen = _snprintf(acOut, uSize, "%s", kHit.pMeg->Path());
    }
    else
    {
        iLen = _snprintf(acOut, uSize, "%s\\%s", kHit.pRoot->acPath, kHit.pLoose->pcKey);
    }
    acOut[uSize - 1] = 0;
    return iLen >= 0 && (size_t)iLen < uSize;
}

void FocVfs::ForEach(const char* pcPrefix, const char* pcExt, Visitor pfnVisit, void* pUser)
{
    char acPrefix[kKeySize];
    acPrefix[0] = 0;
    if (pcPrefix && pcPrefix[0] && !Normalise(pcPrefix, acPrefix, sizeof(acPrefix)))
    {
        EawLog("vfs refused prefix %s", pcPrefix);
        return;
    }
    const size_t uPrefix = strlen(acPrefix);
    for (unsigned int r = 0; r < suRoots; ++r)
    {
        for (unsigned int i = 0; i < sRoots[r].uLoose; ++i)
        {
            const Loose& kLoose = sRoots[r].pLoose[i];
            Visit(kAllRoots, kLoose.pcKey, acPrefix, uPrefix, pcExt, &kLoose, pfnVisit, pUser);
        }
    }
    for (unsigned int a = 0; a < suArchives; ++a)
    {
        for (unsigned int i = 0; i < sArchives[a].Count(); ++i)
        {
            const FocMegEntry& kEntry = sArchives[a].Entry(i);
            Visit(kAllRoots, kEntry.pcKey, acPrefix, uPrefix, pcExt, &kEntry, pfnVisit, pUser);
        }
    }
}

const char* FocVfs::RootPath(unsigned int uRoot)
{
    return uRoot < suRoots ? sRoots[uRoot].acPath : 0;
}

void* FocVfs::ReadInRoot(unsigned int uRoot, const char* pcKey, size_t* puSize)
{
    if (puSize)
    {
        *puSize = 0;
    }
    char acKey[kKeySize];
    if (uRoot >= suRoots || !Normalise(pcKey, acKey, sizeof(acKey)))
    {
        EawLog("vfs refused key %s in root %u", pcKey ? pcKey : "(null)", uRoot);
        return 0;
    }
    Hit kHit;
    return ResolveInRoot(uRoot, acKey, &kHit) ? ReadHit(kHit, pcKey, puSize) : 0;
}

void FocVfs::ForEachInRoot(unsigned int uRoot, const char* pcPrefix, const char* pcExt, Visitor pfnVisit, void* pUser)
{
    char acPrefix[kKeySize];
    acPrefix[0] = 0;
    if (uRoot >= suRoots || (pcPrefix && pcPrefix[0] && !Normalise(pcPrefix, acPrefix, sizeof(acPrefix))))
    {
        EawLog("vfs refused prefix %s in root %u", pcPrefix ? pcPrefix : "(null)", uRoot);
        return;
    }
    const size_t uPrefix = strlen(acPrefix);
    for (unsigned int i = 0; i < sRoots[uRoot].uLoose; ++i)
    {
        const Loose& kLoose = sRoots[uRoot].pLoose[i];
        Visit(uRoot, kLoose.pcKey, acPrefix, uPrefix, pcExt, &kLoose, pfnVisit, pUser);
    }
    for (unsigned int a = 0; a < suArchives; ++a)
    {
        if (suArchiveRoot[a] != uRoot)
        {
            continue;
        }
        for (unsigned int i = 0; i < sArchives[a].Count(); ++i)
        {
            const FocMegEntry& kEntry = sArchives[a].Entry(i);
            Visit(uRoot, kEntry.pcKey, acPrefix, uPrefix, pcExt, &kEntry, pfnVisit, pUser);
        }
    }
}
