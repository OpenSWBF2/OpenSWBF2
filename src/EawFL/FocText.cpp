#include "EawFL/FocText.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocVfs.h"
#include "PebbleFL/Common/PblBuildType.h"

#include <algorithm>
#include <stdio.h>
#include <string.h>

namespace
{
typedef unsigned __int64 u64;

const u64 kMaxBlock = 0x7FFFFFFF;

const char* const kLanguages[FocText::kLanguageCount] = {
    "ENGLISH", "GERMAN", "FRENCH", "SPANISH", "ITALIAN", "JAPANESE",
    "KOREAN", "CHINESE", "RUSSIAN", "POLISH", "THAI",
};

struct Entry
{
    const char* pcKey;
    const wchar_t* pcValue;
    unsigned int uKeyLength;
    unsigned int uLength;
    unsigned int uIndex;
};

void* spBlock;
Entry* spEntries;
unsigned int suCount;
unsigned int suRecords;
unsigned int suDuplicates;
unsigned int suLanguage;
bool sbFellBack;

unsigned int U32(const unsigned char* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

char Upper(char ch)
{
    return (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
}

int Compare(const char* pcA, unsigned int uA, const char* pcB, unsigned int uB)
{
    const unsigned int uMin = uA < uB ? uA : uB;
    for (unsigned int i = 0; i < uMin; ++i)
    {
        const unsigned char a = (unsigned char)Upper(pcA[i]);
        const unsigned char b = (unsigned char)Upper(pcB[i]);
        if (a != b)
        {
            return a < b ? -1 : 1;
        }
    }
    return uA == uB ? 0 : (uA < uB ? -1 : 1);
}

bool EntryLess(const Entry& kA, const Entry& kB)
{
    const int iOrder = Compare(kA.pcKey, kA.uKeyLength, kB.pcKey, kB.uKeyLength);
    return iOrder != 0 ? iOrder < 0 : kA.uIndex < kB.uIndex;
}

bool IsSpace(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\v' || ch == '\f';
}

bool Parse(const unsigned char* pData, size_t uSize, const char* pcKey)
{
    if (uSize < 4)
    {
        EawLog("text %s: refused, header check failed", pcKey);
        return false;
    }
    const unsigned int uCount = U32(pData);
    if (uCount > (uSize - 4) / 12)
    {
        EawLog("text %s: refused, index check failed (%u records)", pcKey, uCount);
        return false;
    }
    const u64 uIndexEnd = 4 + (u64)uCount * 12;
    u64 uEnd = uIndexEnd;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const unsigned char* p = pData + 4 + (size_t)i * 12;
        uEnd += (u64)U32(p + 4) * 2 + U32(p + 8);
        if (uEnd > uSize)
        {
            EawLog("text %s: refused, value check failed at record %u", pcKey, i);
            return false;
        }
    }
    const u64 uBlock = (u64)uCount * sizeof(Entry) + (uEnd - uIndexEnd) + (u64)uCount * 3 + 2;
    if (uBlock > kMaxBlock)
    {
        EawLog("text %s: refused, %u records too large", pcKey, uCount);
        return false;
    }
    char* const pcBlock = (char*)EawAlloc((size_t)uBlock);
    if (!pcBlock)
    {
        EawLog("text %s: out of memory", pcKey);
        return false;
    }
    Entry* const pEntries = (Entry*)pcBlock;
    wchar_t* pcValues = (wchar_t*)(pcBlock + (size_t)uCount * sizeof(Entry));
    size_t uAt = (size_t)uIndexEnd;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const unsigned int uLength = U32(pData + 8 + (size_t)i * 12);
        memcpy(pcValues, pData + uAt, (size_t)uLength * 2);
        pcValues[uLength] = 0;
        pEntries[i].pcValue = pcValues;
        pEntries[i].uLength = uLength;
        pEntries[i].uIndex = i;
        pcValues += uLength + 1;
        uAt += (size_t)uLength * 2;
    }
    char* pcKeys = (char*)pcValues;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const unsigned int uKeyLength = U32(pData + 12 + (size_t)i * 12);
        memcpy(pcKeys, pData + uAt, uKeyLength);
        pcKeys[uKeyLength] = 0;
        pEntries[i].pcKey = pcKeys;
        pEntries[i].uKeyLength = uKeyLength;
        pcKeys += uKeyLength + 1;
        uAt += uKeyLength;
    }
    std::sort(pEntries, pEntries + uCount, EntryLess);
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const bool bLastOfKey = i + 1 == uCount || Compare(pEntries[i].pcKey, pEntries[i].uKeyLength,
                                                           pEntries[i + 1].pcKey, pEntries[i + 1].uKeyLength) != 0;
        if (bLastOfKey)
        {
            pEntries[uKept++] = pEntries[i];
        }
    }
    spBlock = pcBlock;
    spEntries = pEntries;
    suCount = uKept;
    suRecords = uCount;
    suDuplicates = uCount - uKept;
    return true;
}
}

const char* FocText::LanguageName(unsigned int uLanguage)
{
    return uLanguage < kLanguageCount ? kLanguages[uLanguage] : kLanguages[0];
}

unsigned int FocText::FromGameLanguage(int iGameLanguage)
{
    switch (iGameLanguage)
    {
    case eLANG_SPANISH: return 3;
    case eLANG_ITALIAN: return 4;
    case eLANG_FRENCH: return 2;
    case eLANG_GERMAN: return 1;
    case eLANG_JAPANESE: return 5;
    case eLANG_THAI: return 10;
    case eLANG_POLISH: return 9;
    default: return 0;
    }
}

bool FocText::Load(unsigned int uLanguage)
{
    Unload();
    const unsigned int uRequested = uLanguage < kLanguageCount ? uLanguage : 0;
    unsigned int auOrder[kLanguageCount + 2];
    unsigned int uOrder = 0;
    auOrder[uOrder++] = uRequested;
    auOrder[uOrder++] = 0;
    for (unsigned int i = 0; i < kLanguageCount; ++i)
    {
        auOrder[uOrder++] = i;
    }
    bool abTried[kLanguageCount] = {};
    for (unsigned int i = 0; i < uOrder; ++i)
    {
        const unsigned int uTry = auOrder[i];
        if (abTried[uTry])
        {
            continue;
        }
        abTried[uTry] = true;
        char acKey[64];
        _snprintf(acKey, sizeof(acKey), "Data\\Text\\MasterTextFile_%s.dat", kLanguages[uTry]);
        acKey[sizeof(acKey) - 1] = 0;
        size_t uSize = 0;
        void* const pData = FocVfs::Read(acKey, &uSize);
        if (!pData)
        {
            continue;
        }
        const bool bParsed = Parse((const unsigned char*)pData, uSize, acKey);
        FocVfs::Free(pData);
        if (!bParsed)
        {
            return false;
        }
        suLanguage = uTry;
        sbFellBack = uTry != uRequested;
        if (sbFellBack)
        {
            EawLog("text: MasterTextFile_%s.dat missing, using %s", kLanguages[uRequested], kLanguages[uTry]);
        }
        return true;
    }
    EawLog("text: no MasterTextFile for any language");
    return false;
}

void FocText::Unload()
{
    EawFree(spBlock);
    spBlock = 0;
    spEntries = 0;
    suCount = 0;
    suRecords = 0;
    suDuplicates = 0;
    suLanguage = 0;
    sbFellBack = false;
}

unsigned int FocText::Count()
{
    return suCount;
}

unsigned int FocText::Records()
{
    return suRecords;
}

unsigned int FocText::Duplicates()
{
    return suDuplicates;
}

unsigned int FocText::Language()
{
    return suLanguage;
}

bool FocText::FellBack()
{
    return sbFellBack;
}

const wchar_t* FocText::Find(const char* pcKey, unsigned int* puLength)
{
    if (puLength)
    {
        *puLength = 0;
    }
    if (!pcKey)
    {
        return 0;
    }
    while (IsSpace(*pcKey))
    {
        ++pcKey;
    }
    size_t uLength = strlen(pcKey);
    while (uLength > 0 && IsSpace(pcKey[uLength - 1]))
    {
        --uLength;
    }
    if (uLength == 0)
    {
        return 0;
    }
    unsigned int uLow = 0;
    unsigned int uHigh = suCount;
    while (uLow < uHigh)
    {
        const unsigned int uMid = uLow + (uHigh - uLow) / 2;
        const int iOrder = Compare(spEntries[uMid].pcKey, spEntries[uMid].uKeyLength, pcKey, (unsigned int)uLength);
        if (iOrder == 0)
        {
            if (puLength)
            {
                *puLength = spEntries[uMid].uLength;
            }
            return spEntries[uMid].pcValue;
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
