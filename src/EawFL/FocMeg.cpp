#include "EawFL/FocMeg.h"

#include "EawFL/EawCore.h"

#include <windows.h>
#include <algorithm>
#include <string.h>

namespace
{
typedef unsigned __int64 u64;

const unsigned int kRecordBytes = 20;
const unsigned int kWindowBytes = 1u << 16;
const u64 kMaxTableBytes = 0x7FFFFFFF;
const unsigned int kMaxEntryBytes = 0x7FFFFFFF;

bool ReadAt(HANDLE hFile, u64 uOffset, void* pDst, u64 uSize)
{
    char* pcDst = (char*)pDst;
    while (uSize > 0)
    {
        const DWORD uChunk = uSize > (1u << 30) ? (1u << 30) : (DWORD)uSize;
        OVERLAPPED kAt = {};
        kAt.Offset = (DWORD)uOffset;
        kAt.OffsetHigh = (DWORD)(uOffset >> 32);
        DWORD uRead = 0;
        if (!ReadFile(hFile, pcDst, uChunk, &uRead, &kAt) || uRead == 0)
        {
            return false;
        }
        pcDst += uRead;
        uOffset += uRead;
        uSize -= uRead;
    }
    return true;
}

void* AllocBytes(u64 uBytes)
{
    return uBytes > kMaxTableBytes ? 0 : EawAlloc((size_t)uBytes);
}

struct Window
{
    HANDLE hFile;
    u64 uFileSize;
    u64 uStart;
    unsigned int uLen;
    unsigned char acBuf[kWindowBytes];

    bool U16(u64 uPos, unsigned int* puValue)
    {
        if (uPos < uStart || uPos + 2 > uStart + uLen)
        {
            const u64 uLeft = uFileSize - uPos;
            uLen = uLeft < kWindowBytes ? (unsigned int)uLeft : kWindowBytes;
            uStart = uPos;
            if (!ReadAt(hFile, uStart, acBuf, uLen))
            {
                uLen = 0;
                return false;
            }
        }
        const unsigned char* p = acBuf + (uPos - uStart);
        *puValue = p[0] | (p[1] << 8);
        return true;
    }
};

unsigned int U32At(const unsigned char* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

struct Scratch
{
    void* p[5];

    ~Scratch()
    {
        for (unsigned int i = 0; i < 5; ++i)
        {
            EawFree(p[i]);
        }
    }
};

struct KeyOrder
{
    const char** ppcKeys;

    bool operator()(unsigned int uA, unsigned int uB) const
    {
        const int iCmp = strcmp(ppcKeys[uA], ppcKeys[uB]);
        return iCmp < 0 || (iCmp == 0 && uA < uB);
    }
};
}

FocMeg::FocMeg() : mhFile(INVALID_HANDLE_VALUE), mpcPath(0), mpcPool(0), mpEntries(0), muCount(0)
{
}

FocMeg::~FocMeg()
{
    Close();
}

void FocMeg::Close()
{
    if (mhFile != INVALID_HANDLE_VALUE)
    {
        CloseHandle((HANDLE)mhFile);
        mhFile = INVALID_HANDLE_VALUE;
    }
    EawFree(mpcPath);
    EawFree(mpcPool);
    EawFree(mpEntries);
    mpcPath = 0;
    mpcPool = 0;
    mpEntries = 0;
    muCount = 0;
}

bool FocMeg::Open(const char* pcPath)
{
    Close();
    HANDLE hFile = CreateFileA(pcPath, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        EawLog("meg refused: %s: cannot open", pcPath);
        return false;
    }
    mhFile = hFile;

    Scratch kScratch = {};
    auto Refuse = [&](const char* pcCheck, u64 uRecord) {
        EawLog("meg refused: %s: %s check failed at record %I64u", pcPath, pcCheck, uRecord);
        Close();
        return false;
    };

    LARGE_INTEGER kSize;
    if (!GetFileSizeEx(hFile, &kSize) || kSize.QuadPart < 0)
    {
        return Refuse("file size", 0);
    }
    const u64 uFileSize = (u64)kSize.QuadPart;
    unsigned char acHead[8];
    if (uFileSize < 8 || !ReadAt(hFile, 0, acHead, 8))
    {
        return Refuse("header", 0);
    }
    const unsigned int uNames = U32At(acHead);
    const unsigned int uFiles = U32At(acHead + 4);
    if (8 + 2 * (u64)uNames + kRecordBytes * (u64)uFiles > uFileSize)
    {
        return Refuse("counts", 0);
    }

    Window* pWindow = (Window*)EawAlloc(sizeof(Window));
    kScratch.p[0] = pWindow;
    if (!pWindow)
    {
        return Refuse("memory", 0);
    }
    pWindow->hFile = hFile;
    pWindow->uFileSize = uFileSize;
    pWindow->uStart = 0;
    pWindow->uLen = 0;
    u64 uNameEnd = 8;
    for (unsigned int i = 0; i < uNames; ++i)
    {
        unsigned int uLen = 0;
        if (uNameEnd + 2 > uFileSize || !pWindow->U16(uNameEnd, &uLen))
        {
            return Refuse("name length", i);
        }
        uNameEnd += 2 + uLen;
        if (uNameEnd > uFileSize)
        {
            return Refuse("name bytes", i);
        }
    }

    const u64 uNameBytes = uNameEnd - 8;
    const u64 uTableBytes = uNameBytes + kRecordBytes * (u64)uFiles;
    if (uNameEnd + kRecordBytes * (u64)uFiles > uFileSize || uTableBytes > kMaxTableBytes)
    {
        return Refuse("record table", 0);
    }
    unsigned char* pcTable = (unsigned char*)AllocBytes(uTableBytes + 1);
    char** ppcKeys = (char**)AllocBytes(((u64)uNames + 1) * sizeof(char*));
    const char** ppcRecordKeys = (const char**)AllocBytes(((u64)uFiles + 1) * sizeof(char*));
    unsigned int* puOrder = (unsigned int*)AllocBytes(((u64)uFiles + 1) * sizeof(unsigned int));
    kScratch.p[1] = pcTable;
    kScratch.p[2] = ppcKeys;
    kScratch.p[3] = (void*)ppcRecordKeys;
    kScratch.p[4] = puOrder;
    mpcPool = (char*)AllocBytes(uNameBytes - uNames + 1);
    mpEntries = (FocMegEntry*)AllocBytes(((u64)uFiles + 1) * sizeof(FocMegEntry));
    mpcPath = (char*)EawAlloc(strlen(pcPath) + 1);
    if (!pcTable || !ppcKeys || !ppcRecordKeys || !puOrder || !mpcPool || !mpEntries || !mpcPath)
    {
        return Refuse("memory", 0);
    }
    if (!ReadAt(hFile, 8, pcTable, uTableBytes))
    {
        return Refuse("table read", 0);
    }

    const unsigned char* p = pcTable;
    char* pcOut = mpcPool;
    for (unsigned int i = 0; i < uNames; ++i)
    {
        const unsigned int uLen = p[0] | (p[1] << 8);
        p += 2;
        ppcKeys[i] = pcOut;
        for (unsigned int c = 0; c < uLen; ++c)
        {
            const char ch = (char)p[c];
            *pcOut++ = (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
        }
        *pcOut++ = 0;
        p += uLen;
    }

    const unsigned char* const pRecords = p;
    for (unsigned int i = 0; i < uFiles; ++i)
    {
        const unsigned char* pRec = pRecords + (size_t)i * kRecordBytes;
        const unsigned int uSize = U32At(pRec + 8);
        const unsigned int uOffset = U32At(pRec + 12);
        const unsigned int uName = U32At(pRec + 16);
        if (uName >= uNames)
        {
            return Refuse("name index", i);
        }
        if ((u64)uOffset + (u64)uSize > uFileSize)
        {
            return Refuse("offset + size", i);
        }
        if (uSize > kMaxEntryBytes)
        {
            return Refuse("entry size", i);
        }
        ppcRecordKeys[i] = ppcKeys[uName];
        puOrder[i] = i;
    }

    const KeyOrder kOrder = {ppcRecordKeys};
    std::sort(puOrder, puOrder + uFiles, kOrder);
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < uFiles; ++i)
    {
        const unsigned int uRec = puOrder[i];
        if (i + 1 < uFiles && strcmp(ppcRecordKeys[uRec], ppcRecordKeys[puOrder[i + 1]]) == 0)
        {
            continue;
        }
        const unsigned char* pRec = pRecords + (size_t)uRec * kRecordBytes;
        mpEntries[uCount].pcKey = ppcRecordKeys[uRec];
        mpEntries[uCount].uSize = U32At(pRec + 8);
        mpEntries[uCount].uOffset = U32At(pRec + 12);
        ++uCount;
    }
    muCount = uCount;
    strcpy(mpcPath, pcPath);
    return true;
}

const FocMegEntry* FocMeg::Find(const char* pcKey) const
{
    unsigned int uLo = 0;
    unsigned int uHi = muCount;
    while (uLo < uHi)
    {
        const unsigned int uMid = uLo + (uHi - uLo) / 2;
        const int iCmp = strcmp(mpEntries[uMid].pcKey, pcKey);
        if (iCmp == 0)
        {
            return &mpEntries[uMid];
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

bool FocMeg::ReadRange(const FocMegEntry& kEntry, void* pDst) const
{
    if (mhFile == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    return ReadAt((HANDLE)mhFile, kEntry.uOffset, pDst, kEntry.uSize);
}
