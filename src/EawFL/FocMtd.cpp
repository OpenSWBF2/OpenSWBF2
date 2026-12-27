#include "EawFL/FocMtd.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocVfs.h"

#include <algorithm>
#include <string.h>

namespace
{
typedef unsigned __int64 u64;

const unsigned int kEntryBytes = 81;
const unsigned int kNameBytes = 64;

unsigned int U32(const unsigned char* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

bool EntryLess(const FocMtd::Entry& kA, const FocMtd::Entry& kB)
{
    const int iOrder = _stricmp(kA.acName, kB.acName);
    return iOrder != 0 ? iOrder < 0 : kA.uIndex < kB.uIndex;
}

bool IsSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
}
}

bool FocMtd::Load(const char* pcKey, Atlas* pAtlas)
{
    memset(pAtlas, 0, sizeof(*pAtlas));
    const size_t uKey = pcKey ? strlen(pcKey) : 0;
    const char* pcFile = pcKey;
    for (const char* p = pcKey; p && *p; ++p)
    {
        if (*p == '\\' || *p == '/')
        {
            pcFile = p + 1;
        }
    }
    const char* const pcDot = pcFile ? strrchr(pcFile, '.') : 0;
    const size_t uStem = pcDot ? (size_t)(pcDot - pcKey) : uKey;
    if (uKey == 0 || uStem + 5 > sizeof(pAtlas->acTexture))
    {
        EawLog("mtd %s: refused, bad name", pcKey ? pcKey : "");
        return false;
    }
    size_t uSize = 0;
    unsigned char* const pData = (unsigned char*)FocVfs::Read(pcKey, &uSize);
    if (!pData)
    {
        EawLog("mtd %s: not found", pcKey);
        return false;
    }
    const unsigned int uCount = uSize >= 4 ? U32(pData) : 0;
    if (uSize < 4 || (u64)4 + (u64)uCount * kEntryBytes > uSize)
    {
        EawLog("mtd %s: refused, %u entries do not fit in %Iu bytes", pcKey, uCount, uSize);
        FocVfs::Free(pData);
        return false;
    }
    const u64 uBytes = (u64)uCount * sizeof(Entry) + 1;
    Entry* const pEntries = uBytes > 0x7FFFFFFF ? 0 : (Entry*)EawAlloc((size_t)uBytes);
    if (!pEntries)
    {
        EawLog("mtd %s: out of memory", pcKey);
        FocVfs::Free(pData);
        return false;
    }
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const unsigned char* const o = pData + 4 + (size_t)i * kEntryBytes;
        Entry& kEntry = pEntries[i];
        unsigned int uName = 0;
        while (uName < kNameBytes && o[uName])
        {
            kEntry.acName[uName] = (char)o[uName];
            ++uName;
        }
        kEntry.acName[uName] = 0;
        kEntry.uX = U32(o + 64);
        kEntry.uY = U32(o + 68);
        kEntry.uWidth = U32(o + 72);
        kEntry.uHeight = U32(o + 76);
        kEntry.bAlpha = o[80] != 0;
        kEntry.uIndex = i;
    }
    FocVfs::Free(pData);
    std::sort(pEntries, pEntries + uCount, EntryLess);
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (i + 1 == uCount || _stricmp(pEntries[i].acName, pEntries[i + 1].acName) != 0)
        {
            pEntries[uKept++] = pEntries[i];
        }
    }
    pAtlas->pEntries = pEntries;
    pAtlas->uCount = uKept;
    pAtlas->uRecords = uCount;
    memcpy(pAtlas->acTexture, pcKey, uStem);
    memcpy(pAtlas->acTexture + uStem, ".TGA", 5);
    return true;
}

void FocMtd::Free(Atlas* pAtlas)
{
    if (pAtlas)
    {
        EawFree(pAtlas->pEntries);
        memset(pAtlas, 0, sizeof(*pAtlas));
    }
}

const FocMtd::Entry* FocMtd::Find(const Atlas& kAtlas, const char* pcName)
{
    if (!pcName)
    {
        return 0;
    }
    while (IsSpace(*pcName))
    {
        ++pcName;
    }
    char acName[kNameBytes + 1];
    size_t uLength = strlen(pcName);
    while (uLength > 0 && IsSpace(pcName[uLength - 1]))
    {
        --uLength;
    }
    if (uLength > kNameBytes)
    {
        return 0;
    }
    memcpy(acName, pcName, uLength);
    acName[uLength] = 0;
    unsigned int uLow = 0;
    unsigned int uHigh = kAtlas.uCount;
    while (uLow < uHigh)
    {
        const unsigned int uMid = uLow + (uHigh - uLow) / 2;
        const int iOrder = _stricmp(kAtlas.pEntries[uMid].acName, acName);
        if (iOrder == 0)
        {
            return &kAtlas.pEntries[uMid];
        }
        if (iOrder < 0)
        {
            uLow = uMid + 1;
        }
        else
        {
            uHigh = uMid;
        }
    }
    return 0;
}

void FocMtd::Uv(const Entry& kEntry, unsigned int uTextureWidth, unsigned int uTextureHeight, float afUv[4])
{
    const float fW = uTextureWidth ? (float)uTextureWidth : 1.0f;
    const float fH = uTextureHeight ? (float)uTextureHeight : 1.0f;
    afUv[0] = kEntry.uX / fW;
    afUv[1] = kEntry.uY / fH;
    afUv[2] = (float)((double)kEntry.uX + kEntry.uWidth) / fW;
    afUv[3] = (float)((double)kEntry.uY + kEntry.uHeight) / fH;
}
