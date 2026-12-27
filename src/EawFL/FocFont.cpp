#include "EawFL/FocFont.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocVfs.h"

#include <windows.h>
#include <stdio.h>
#include <string.h>

namespace
{
typedef unsigned __int64 u64;

const unsigned int kMaxFaces = 16;
const DWORD kMaxExeBytes = 0x10000000;
const char* const kRoots[] = {"corruption", "EAWX", "GameData"};
const char* const kExes[] = {"StarWarsG.exe", "swfoc.exe", "sweaw.exe"};
const char kPrefix[] = "EmpireAtWar-";

FocFont::Face sFaces[kMaxFaces];
unsigned int suFaces;
char sacExe[MAX_PATH];

bool Be16(const unsigned char* d, size_t uSize, u64 uAt, size_t* puValue)
{
    if (uAt + 2 > uSize)
    {
        return false;
    }
    *puValue = ((size_t)d[uAt] << 8) | d[uAt + 1];
    return true;
}

bool Be32(const unsigned char* d, size_t uSize, u64 uAt, u64* puValue)
{
    if (uAt + 4 > uSize)
    {
        return false;
    }
    *puValue = ((u64)d[uAt] << 24) | ((u64)d[uAt + 1] << 16) | ((u64)d[uAt + 2] << 8) | d[uAt + 3];
    return true;
}

unsigned char* ReadExe(const char* pcPath, size_t* puSize)
{
    HANDLE hFile = CreateFileA(pcPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return 0;
    }
    unsigned char* pData = 0;
    LARGE_INTEGER kSize;
    if (GetFileSizeEx(hFile, &kSize) && kSize.QuadPart > 0 && kSize.QuadPart <= kMaxExeBytes)
    {
        const DWORD uSize = (DWORD)kSize.QuadPart;
        pData = (unsigned char*)EawAlloc(uSize);
        DWORD uRead = 0;
        if (pData && ReadFile(hFile, pData, uSize, &uRead, 0) && uRead == uSize)
        {
            *puSize = uSize;
        }
        else
        {
            EawFree(pData);
            pData = 0;
        }
    }
    CloseHandle(hFile);
    if (!pData)
    {
        EawLog("font: read of %s failed", pcPath);
    }
    return pData;
}

bool PostScriptName(const unsigned char* d, size_t uSize, u64 uNameAt, char* acOut, size_t uOut)
{
    size_t uCount = 0;
    size_t uStrings = 0;
    if (!Be16(d, uSize, uNameAt + 2, &uCount) || !Be16(d, uSize, uNameAt + 4, &uStrings))
    {
        return false;
    }
    const u64 uStringsAt = uNameAt + uStrings;
    size_t uLength = 0;
    for (size_t k = 0; k < uCount && uLength == 0; ++k)
    {
        const u64 o = uNameAt + 6 + (u64)k * 12;
        size_t uId = 0;
        if (!Be16(d, uSize, o + 6, &uId) || uId != 6)
        {
            continue;
        }
        size_t uPlatform = 0;
        size_t uLen = 0;
        size_t uOff = 0;
        if (!Be16(d, uSize, o, &uPlatform) || !Be16(d, uSize, o + 8, &uLen) || !Be16(d, uSize, o + 10, &uOff))
        {
            continue;
        }
        const u64 uFrom = uStringsAt + uOff;
        if (uFrom + uLen > uSize)
        {
            continue;
        }
        for (size_t i = 0; i < uLen; ++i)
        {
            const unsigned char ch = d[uFrom + i];
            if (ch == 0 && uPlatform != 1)
            {
                continue;
            }
            if (uLength + 1 >= uOut)
            {
                return false;
            }
            acOut[uLength++] = ch ? (char)ch : '\x01';
        }
    }
    acOut[uLength] = 0;
    return uLength > 0;
}

bool GoodName(const char* pcName)
{
    if (strncmp(pcName, kPrefix, sizeof(kPrefix) - 1) != 0)
    {
        return false;
    }
    const char* p = pcName + sizeof(kPrefix) - 1;
    if (!*p)
    {
        return false;
    }
    for (; *p; ++p)
    {
        const char ch = *p;
        const bool bAlnum = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
        if (!bAlnum && ch != '_')
        {
            return false;
        }
    }
    return true;
}

void AddFace(const char* pcName, const unsigned char* pData, size_t uOffset, size_t uSize)
{
    if (suFaces >= kMaxFaces)
    {
        EawLog("font: more than %u faces in the exe, %s ignored", kMaxFaces, pcName);
        return;
    }
    FocFont::Face& kFace = sFaces[suFaces];
    memset(&kFace, 0, sizeof(kFace));
    strcpy(kFace.acName, pcName);
    kFace.uExeOffset = uOffset;
    char acKey[MAX_PATH];
    _snprintf(acKey, sizeof(acKey), "Data\\Fonts\\%s.ttf", pcName);
    acKey[sizeof(acKey) - 1] = 0;
    if (FocVfs::Exists(acKey))
    {
        size_t uVfsSize = 0;
        kFace.pData = (unsigned char*)FocVfs::Read(acKey, &uVfsSize);
        kFace.uSize = uVfsSize;
        kFace.bFromVfs = kFace.pData != 0;
    }
    if (!kFace.pData)
    {
        kFace.pData = (unsigned char*)EawAlloc(uSize);
        if (!kFace.pData)
        {
            EawLog("font: out of memory for %s", pcName);
            return;
        }
        memcpy(kFace.pData, pData + uOffset, uSize);
        kFace.uSize = uSize;
    }
    ++suFaces;
}

void Carve(const unsigned char* d, size_t uSize)
{
    size_t i = 0;
    while (i + 4 <= uSize)
    {
        const void* pHit = 0;
        for (size_t j = i; j + 4 <= uSize; ++j)
        {
            if (d[j] == 0 && d[j + 1] == 1 && d[j + 2] == 0 && d[j + 3] == 0)
            {
                pHit = d + j;
                break;
            }
        }
        if (!pHit)
        {
            break;
        }
        const size_t uStart = (const unsigned char*)pHit - d;
        i = uStart + 4;
        size_t uTables = 0;
        if (!Be16(d, uSize, (u64)uStart + 4, &uTables))
        {
            break;
        }
        if (uTables < 8 || uTables > 40 || (u64)uStart + 12 + (u64)uTables * 16 > uSize)
        {
            continue;
        }
        u64 uEnd = 0;
        u64 uNameAt = 0;
        bool bOk = true;
        for (size_t k = 0; k < uTables; ++k)
        {
            const u64 o = (u64)uStart + 12 + (u64)k * 16;
            const unsigned char* pTag = d + o;
            u64 uOff = 0;
            u64 uLen = 0;
            Be32(d, uSize, o + 8, &uOff);
            Be32(d, uSize, o + 12, &uLen);
            for (int c = 0; c < 4; ++c)
            {
                if (pTag[c] < ' ' || pTag[c] > '~')
                {
                    bOk = false;
                }
            }
            if (!bOk || (u64)uStart + uOff + uLen > uSize)
            {
                bOk = false;
                break;
            }
            if (memcmp(pTag, "name", 4) == 0)
            {
                uNameAt = uStart + uOff;
            }
            if (uOff + uLen > uEnd)
            {
                uEnd = uOff + uLen;
            }
        }
        if (!bOk || uNameAt == 0)
        {
            continue;
        }
        char acName[64];
        if (PostScriptName(d, uSize, uNameAt, acName, sizeof(acName)) && GoodName(acName))
        {
            AddFace(acName, d, uStart, (size_t)uEnd);
        }
    }
}
}

bool FocFont::Load(const char* pcInstall)
{
    Unload();
    for (unsigned int r = 0; r < sizeof(kRoots) / sizeof(kRoots[0]); ++r)
    {
        for (unsigned int e = 0; e < sizeof(kExes) / sizeof(kExes[0]); ++e)
        {
            char acPath[MAX_PATH];
            const int iLen = _snprintf(acPath, sizeof(acPath), "%s\\%s\\%s", pcInstall, kRoots[r], kExes[e]);
            if (iLen < 0 || (size_t)iLen >= sizeof(acPath) ||
                GetFileAttributesA(acPath) == INVALID_FILE_ATTRIBUTES)
            {
                continue;
            }
            size_t uSize = 0;
            unsigned char* const pData = ReadExe(acPath, &uSize);
            if (!pData)
            {
                return false;
            }
            strcpy(sacExe, acPath);
            Carve(pData, uSize);
            EawFree(pData);
            if (suFaces == 0)
            {
                EawLog("font: no EmpireAtWar faces in %s", acPath);
                return false;
            }
            return true;
        }
    }
    EawLog("font: no game exe under %s", pcInstall);
    return false;
}

void FocFont::Unload()
{
    for (unsigned int i = 0; i < suFaces; ++i)
    {
        if (sFaces[i].bFromVfs)
        {
            FocVfs::Free(sFaces[i].pData);
        }
        else
        {
            EawFree(sFaces[i].pData);
        }
    }
    memset(sFaces, 0, sizeof(sFaces));
    suFaces = 0;
    sacExe[0] = 0;
}

const char* FocFont::Exe()
{
    return sacExe;
}

unsigned int FocFont::Count()
{
    return suFaces;
}

const FocFont::Face& FocFont::At(unsigned int uIndex)
{
    return sFaces[uIndex < suFaces ? uIndex : 0];
}

const FocFont::Face* FocFont::Find(const char* pcName)
{
    for (unsigned int i = 0; pcName && i < suFaces; ++i)
    {
        if (_stricmp(sFaces[i].acName, pcName) == 0)
        {
            return &sFaces[i];
        }
    }
    return 0;
}
