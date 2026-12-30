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
    unsigned int uCrc;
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

unsigned int Crc32(const char* pcKey, size_t uLength)
{
    unsigned int c = 0xFFFFFFFFu;
    for (size_t i = 0; i < uLength; ++i)
    {
        c ^= (unsigned char)pcKey[i];
        for (int k = 0; k < 8; ++k)
        {
            c = (c & 1) ? (c >> 1) ^ 0xEDB88320u : c >> 1;
        }
    }
    return c ^ 0xFFFFFFFFu;
}

bool EntryLess(const Entry& kA, const Entry& kB)
{
    return kA.uCrc != kB.uCrc ? kA.uCrc < kB.uCrc : kA.uIndex < kB.uIndex;
}

bool SameKey(const Entry& kEntry, const char* pcKey, size_t uLength)
{
    return kEntry.uKeyLength == uLength && memcmp(kEntry.pcKey, pcKey, uLength) == 0;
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
        pEntries[i].uCrc = U32(pData + 4 + (size_t)i * 12);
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
    unsigned int uDuplicates = 0;
    unsigned int uMismatched = 0;
    for (unsigned int i = 0; i < uCount; ++i)
    {
        if (Crc32(pEntries[i].pcKey, pEntries[i].uKeyLength) != pEntries[i].uCrc)
        {
            ++uMismatched;
        }
        for (unsigned int j = i; j-- > 0 && pEntries[j].uCrc == pEntries[i].uCrc;)
        {
            if (SameKey(pEntries[j], pEntries[i].pcKey, pEntries[i].uKeyLength))
            {
                ++uDuplicates;
                break;
            }
        }
    }
    if (uMismatched)
    {
        EawLog("text %s: %u records whose key does not match the stored CRC answer to the CRC", pcKey, uMismatched);
    }
    if (uDuplicates)
    {
        EawLog("text %s: %u duplicate keys, the first record wins", pcKey, uDuplicates);
    }
    spBlock = pcBlock;
    spEntries = pEntries;
    suCount = uCount - uDuplicates;
    suRecords = uCount;
    suDuplicates = uDuplicates;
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
    static const unsigned int kauAlphabetical[kLanguageCount] = {7, 0, 2, 1, 4, 5, 6, 9, 8, 3, 10};
    for (unsigned int i = 0; i < kLanguageCount; ++i)
    {
        auOrder[uOrder++] = kauAlphabetical[i];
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
    const size_t uLength = strlen(pcKey);
    const unsigned int uCrc = Crc32(pcKey, uLength);
    unsigned int uLow = 0;
    unsigned int uHigh = suRecords;
    while (uLow < uHigh)
    {
        const unsigned int uMid = uLow + (uHigh - uLow) / 2;
        if (spEntries[uMid].uCrc < uCrc)
        {
            uLow = uMid + 1;
        }
        else
        {
            uHigh = uMid;
        }
    }
    const Entry* pFound = 0;
    for (unsigned int i = uLow; i < suRecords && spEntries[i].uCrc == uCrc && !pFound; ++i)
    {
        pFound = SameKey(spEntries[i], pcKey, uLength) ? &spEntries[i] : 0;
    }
    for (unsigned int i = uLow; i < suRecords && spEntries[i].uCrc == uCrc && !pFound; ++i)
    {
        pFound = Crc32(spEntries[i].pcKey, spEntries[i].uKeyLength) != uCrc ? &spEntries[i] : 0;
    }
    if (pFound && puLength)
    {
        *puLength = pFound->uLength;
    }
    return pFound ? pFound->pcValue : 0;
}
