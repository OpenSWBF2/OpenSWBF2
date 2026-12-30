#include "EawFL/FocTed.h"

#include <stdio.h>
#include <string.h>

#include "EawFL/EawCore.h"
#include "EawFL/FocChunk.h"
#include "EawFL/FocVfs.h"

namespace
{
const unsigned int kRootHeader = 0;
const unsigned int kRootBody = 1;
const unsigned int kRootMarkers = 2;
const unsigned int kRootPlayers = 3;
const unsigned int kRecord = 0xB;
const unsigned int kBodyInfo = 0x101;

bool Word(FocChunk::Reader& r, const FocChunk::Chunk& k, const FocChunk::Mini& m, unsigned int* puOut)
{
    if (m.uSize != 4 || m.uStart > r.uSize || r.uSize - m.uStart < 4 || m.uStart + 4 > k.uEnd)
    {
        return false;
    }
    *puOut = FocChunk::U32(r.p + m.uStart);
    return true;
}

float AsFloat(unsigned int u)
{
    float f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

bool ReadRecord(FocChunk::Reader& r, const FocChunk::Chunk& k, FocTed::Marker* pOut)
{
    unsigned int uSeen = 0;
    FocChunk::Cursor c = FocChunk::Children(k);
    FocChunk::Mini m;
    while (FocChunk::NextMini(r, c, k, m))
    {
        unsigned int uWord = 0;
        if (!Word(r, k, m, &uWord))
        {
            continue;
        }
        if (m.uType == 0xC)
        {
            pOut->uObjectId = uWord;
            uSeen |= 1;
        }
        else if (m.uType == 0xD)
        {
            pOut->uTypeCrc = uWord;
            uSeen |= 2;
        }
        else if (m.uType == 0xE)
        {
            pOut->fX = AsFloat(uWord);
            uSeen |= 4;
        }
        else if (m.uType == 0xF)
        {
            pOut->fY = AsFloat(uWord);
            uSeen |= 8;
        }
    }
    return !r.bFailed && uSeen == 15 && pOut->fX >= 0.0f && pOut->fY >= 0.0f && pOut->fX <= 1.0f &&
           pOut->fY <= 1.0f;
}

void ReadExtent(FocChunk::Reader& r, const FocChunk::Chunk& kBody, float afExtent[2])
{
    FocChunk::Cursor c = FocChunk::Children(kBody);
    FocChunk::Chunk k;
    while (FocChunk::Next(r, c, k))
    {
        if (k.uId != kBodyInfo || !(FocChunk::U32(r.p + k.uAt + 4) & FocChunk::kChildren))
        {
            continue;
        }
        FocChunk::Cursor cInfo = FocChunk::Children(k);
        FocChunk::Chunk kChild;
        while (FocChunk::Next(r, cInfo, kChild))
        {
            if (kChild.uId != 0 || (FocChunk::U32(r.p + kChild.uAt + 4) & FocChunk::kChildren))
            {
                continue;
            }
            FocChunk::Cursor cMini = FocChunk::Children(kChild);
            FocChunk::Mini m;
            while (FocChunk::NextMini(r, cMini, kChild, m))
            {
                unsigned int uWord = 0;
                if (m.uType == 0 && Word(r, kChild, m, &uWord))
                {
                    afExtent[0] = afExtent[1] = (float)uWord * 20.0f;
                }
            }
            break;
        }
    }
}
}

bool FocTed::ReadMarkers(const char* pcMap, Marker* pOut, unsigned int uMax, unsigned int* puCount, float afExtent[2],
                         unsigned int* puDropped)
{
    *puCount = 0;
    afExtent[0] = afExtent[1] = 0.0f;
    if (puDropped)
    {
        *puDropped = 0;
    }
    char acKey[256];
    const bool bPrefixed = _strnicmp(pcMap, "Data\\Art\\Maps\\", 14) == 0 || _strnicmp(pcMap, "Data/Art/Maps/", 14) == 0;
    const int iLen = _snprintf(acKey, sizeof(acKey), "%s%s", bPrefixed ? "" : "Data\\Art\\Maps\\", pcMap);
    if (iLen < 0 || (size_t)iLen >= sizeof(acKey))
    {
        EawLog("ted %s: refused, the name is too long", pcMap);
        return false;
    }
    size_t uSize = 0;
    unsigned char* const p = (unsigned char*)FocVfs::Read(acKey, &uSize);
    if (!p)
    {
        EawLog("ted %s: refused, not found", acKey);
        return false;
    }
    FocChunk::Reader r = { p, uSize, "ted", acKey, false };
    FocChunk::Cursor c = { 0, uSize };
    FocChunk::Chunk k;
    unsigned int uDropped = 0;
    bool bFull = false;
    bool bMarkers = true;
    while (FocChunk::Next(r, c, k))
    {
        const bool bContainer = (FocChunk::U32(p + k.uAt + 4) & FocChunk::kChildren) != 0;
        if (k.uId == kRootMarkers && bContainer && bMarkers)
        {
            FocChunk::Cursor cRecords = FocChunk::Children(k);
            FocChunk::Chunk kRecordChunk;
            while (FocChunk::Next(r, cRecords, kRecordChunk))
            {
                if (kRecordChunk.uId != kRecord)
                {
                    continue;
                }
                Marker kMarker = {};
                if (!ReadRecord(r, kRecordChunk, &kMarker))
                {
                    ++uDropped;
                    continue;
                }
                if (*puCount >= uMax)
                {
                    bFull = true;
                    continue;
                }
                pOut[(*puCount)++] = kMarker;
            }
        }
        else if (k.uId == kRootBody && bContainer)
        {
            bMarkers = false;
            ReadExtent(r, k, afExtent);
        }
        else if (k.uId != kRootHeader && k.uId != kRootPlayers)
        {
            bMarkers = false;
        }
    }
    FocVfs::Free(p);
    if (puDropped)
    {
        *puDropped = uDropped;
    }
    if (r.bFailed)
    {
        *puCount = 0;
        return false;
    }
    if (bFull)
    {
        EawLog("ted %s: refused, more than %u markers", acKey, uMax);
        *puCount = 0;
        return false;
    }
    return true;
}
