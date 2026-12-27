#include "EawFL/FocAla.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocChunk.h"
#include "EawFL/FocVfs.h"

#include <stdio.h>
#include <string.h>

namespace
{
using namespace FocChunk;

struct Shared
{
    const unsigned char* p;
    unsigned int uCount;
};

bool Words(Reader& r, const Chunk& k, unsigned int* puCount)
{
    if ((k.uEnd - k.uStart) % 2)
    {
        Fail(r, k.uId, k.uAt, "is not whole 16-bit words");
        return false;
    }
    *puCount = (unsigned int)((k.uEnd - k.uStart) / 2);
    return true;
}

void ParseInfo(Reader& r, const Chunk& c, FocAla::Anim* pAnim, unsigned int* puRotBlock, unsigned int* puTransBlock)
{
    Cursor kMinis = Children(c);
    Mini m;
    while (NextMini(r, kMinis, c, m))
    {
        const unsigned char* const p = r.p + m.uStart;
        if (m.uType == 1 && Need(r, c, m, 4))
        {
            const unsigned int uFrames = U32(p);
            pAnim->uFrames = uFrames > 1 ? uFrames : 1;
        }
        else if (m.uType == 2 && Need(r, c, m, 4))
        {
            const float fFps = F32(p);
            pAnim->fFps = (fFps > 0.0f && fFps - fFps == 0.0f) ? fFps : 30.0f;
        }
        else if (m.uType == 11 && Need(r, c, m, 4))
        {
            *puRotBlock = U32(p);
        }
        else if (m.uType == 12 && Need(r, c, m, 4))
        {
            *puTransBlock = U32(p);
        }
    }
}

void ParseTrack(Reader& r, const Chunk& c, FocAla::Track* t, unsigned int* puTrans, unsigned int* puRot)
{
    memset(t, 0, sizeof(*t));
    t->uIndex = 0xFFFFFFFFu;
    t->iTransAt = -1;
    t->iRotAt = -1;
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(r, kCursor, k))
    {
        if (k.uId == 0x1003)
        {
            Cursor kMinis = Children(k);
            Mini m;
            while (NextMini(r, kMinis, k, m))
            {
                const unsigned char* const p = r.p + m.uStart;
                if (m.uType == 4)
                {
                    t->kName = MakeText(r, m.uStart, m.uStart + m.uSize);
                }
                else if (m.uType == 5 && Need(r, k, m, 4))
                {
                    t->uIndex = U32(p);
                }
                else if (m.uType == 6 && Need(r, k, m, 12))
                {
                    Vec(p, t->afOffset, 3);
                }
                else if (m.uType == 7 && Need(r, k, m, 12))
                {
                    Vec(p, t->afScale, 3);
                }
                else if (m.uType == 14 && Need(r, k, m, 2))
                {
                    t->iTransAt = (short)U16(p);
                }
                else if (m.uType == 16 && Need(r, k, m, 2))
                {
                    t->iRotAt = (short)U16(p);
                }
                else if (m.uType == 17 && Need(r, k, m, 8))
                {
                    t->bDefRot = true;
                    for (unsigned int i = 0; i < 4; ++i)
                    {
                        t->asDefRot[i] = (short)U16(p + i * 2);
                    }
                }
            }
        }
        else if (k.uId == 0x1004 && Words(r, k, puTrans))
        {
            t->pTrans = r.p + k.uStart;
        }
        else if (k.uId == 0x1006 && Words(r, k, puRot))
        {
            t->pRot = r.p + k.uStart;
        }
        else if (k.uId == 0x1007)
        {
            t->pVis = r.p + k.uStart;
            t->uVisBytes = (unsigned int)(k.uEnd - k.uStart);
        }
    }
}

bool Fits(int iAt, unsigned int uFrames, unsigned int uStride, unsigned int uWidth, unsigned int uCount)
{
    return iAt >= 0 && (u64)iAt + (u64)(uFrames - 1) * uStride + uWidth <= uCount;
}

bool Resolve(Reader& r, FocAla::Anim* pAnim, FocAla::Track* t, unsigned int uTrans, unsigned int uRot,
             unsigned int uRotBlock, unsigned int uTransBlock, const Shared& kRot, const Shared& kTrans)
{
    const unsigned int uFrames = pAnim->uFrames;
    const char* pcWhy = 0;
    if (t->pTrans)
    {
        t->uTransStride = 3;
        t->iTransAt = 0;
        pcWhy = Fits(0, uFrames, 3, 3, uTrans) ? 0 : "translation is shorter than its frames";
    }
    else if (kTrans.p && t->iTransAt >= 0 && uTransBlock)
    {
        t->pTrans = kTrans.p;
        t->uTransStride = uTransBlock;
        pcWhy = Fits(t->iTransAt, uFrames, uTransBlock, 3, kTrans.uCount) ? 0 : "shared translation is out of range";
    }
    if (!pcWhy && t->pRot && (u64)uRot >= (u64)uFrames * 4)
    {
        t->uRotStride = 4;
        t->iRotAt = 0;
    }
    else if (!pcWhy && t->pRot)
    {
        if (uRot < 4)
        {
            pcWhy = "rotation holds less than one key";
        }
        else
        {
            t->bDefRot = true;
            for (unsigned int i = 0; i < 4; ++i)
            {
                t->asDefRot[i] = (short)U16(t->pRot + i * 2);
            }
            t->pRot = 0;
        }
    }
    else if (!pcWhy && kRot.p && t->iRotAt >= 0 && uRotBlock)
    {
        t->pRot = kRot.p;
        t->uRotStride = uRotBlock;
        pcWhy = Fits(t->iRotAt, uFrames, uRotBlock, 4, kRot.uCount) ? 0 : "shared rotation is out of range";
    }
    if (!pcWhy && t->pVis && (u64)t->uVisBytes * 8 < uFrames)
    {
        pcWhy = "visibility is shorter than its frames";
    }
    if (pcWhy)
    {
        EawLog("ala %s: refused, track %u %s", r.pcName, (unsigned int)(t - pAnim->pTracks), pcWhy);
        return false;
    }
    return true;
}
}

bool FocAla::Key(const char* pcModel, const char* pcKind, unsigned int uNumber, char* acKey, size_t uSize)
{
    if (!pcModel || !pcKind)
    {
        return false;
    }
    size_t uStem = strlen(pcModel);
    if (uStem >= 4 && _stricmp(pcModel + uStem - 4, ".alo") == 0)
    {
        uStem -= 4;
    }
    const int iLen = _snprintf(acKey, uSize, "Data\\Art\\Models\\%.*s_%s_%02u.ALA", (int)uStem, pcModel, pcKind, uNumber);
    if (iLen < 0 || (size_t)iLen >= uSize)
    {
        return false;
    }
    for (char* pc = acKey; *pc; ++pc)
    {
        *pc = Upper(*pc);
    }
    return true;
}

bool FocAla::Load(const char* pcKey, Anim* pAnim)
{
    memset(pAnim, 0, sizeof(*pAnim));
    size_t uSize = 0;
    void* const pFile = FocVfs::Read(pcKey, &uSize);
    if (!pFile)
    {
        EawLog("ala %s: not found", pcKey ? pcKey : "");
        return false;
    }
    return Parse(pFile, uSize, pcKey, pAnim);
}

bool FocAla::Parse(void* pFile, size_t uSize, const char* pcName, Anim* pAnim)
{
    memset(pAnim, 0, sizeof(*pAnim));
    Reader r = {(const unsigned char*)pFile, uSize, "ala", pcName ? pcName : "", false};
    pAnim->uFrames = 1;
    pAnim->fFps = 30.0f;
    unsigned int uTracks = 0;
    if (Validate(r, 0, uSize, 0))
    {
        Cursor kTop = {0, uSize};
        Chunk c;
        while (Next(r, kTop, c))
        {
            Cursor kGroup = Children(c);
            Chunk k;
            while (c.uId == 0x1000 && Next(r, kGroup, k))
            {
                uTracks += k.uId == 0x1002 ? 1 : 0;
            }
        }
    }
    Track* const pTracks = r.bFailed ? 0 : (Track*)EawAlloc((size_t)uTracks * sizeof(Track) + 1);
    if (!r.bFailed && !pTracks)
    {
        EawLog("ala %s: out of memory", r.pcName);
    }
    unsigned int* const puCounts = pTracks ? (unsigned int*)EawAlloc((size_t)uTracks * 2 * sizeof(unsigned int) + 1) : 0;
    if (pTracks && !puCounts)
    {
        EawLog("ala %s: out of memory", r.pcName);
    }
    bool bOk = puCounts != 0;
    unsigned int uRotBlock = 0;
    unsigned int uTransBlock = 0;
    Shared kRot = {0, 0};
    Shared kTrans = {0, 0};
    unsigned int uTrack = 0;
    Cursor kTop = {0, uSize};
    Chunk c;
    while (bOk && Next(r, kTop, c))
    {
        if (c.uId != 0x1000)
        {
            continue;
        }
        Cursor kGroup = Children(c);
        Chunk k;
        while (Next(r, kGroup, k))
        {
            if (k.uId == 0x1001)
            {
                ParseInfo(r, k, pAnim, &uRotBlock, &uTransBlock);
            }
            else if (k.uId == 0x1002)
            {
                puCounts[uTrack * 2] = 0;
                puCounts[uTrack * 2 + 1] = 0;
                ParseTrack(r, k, &pTracks[uTrack], &puCounts[uTrack * 2], &puCounts[uTrack * 2 + 1]);
                ++uTrack;
            }
            else if (k.uId == 0x1009 && Words(r, k, &kRot.uCount))
            {
                kRot.p = r.p + k.uStart;
            }
            else if (k.uId == 0x100a && Words(r, k, &kTrans.uCount))
            {
                kTrans.p = r.p + k.uStart;
            }
        }
    }
    bOk = bOk && !r.bFailed;
    pAnim->pTracks = pTracks;
    pAnim->uTracks = uTrack;
    for (unsigned int i = 0; bOk && i < uTrack; ++i)
    {
        bOk = Resolve(r, pAnim, &pTracks[i], puCounts[i * 2], puCounts[i * 2 + 1], uRotBlock, uTransBlock, kRot,
                      kTrans);
    }
    EawFree(puCounts);
    if (!bOk)
    {
        EawFree(pTracks);
        FocVfs::Free(pFile);
        memset(pAnim, 0, sizeof(*pAnim));
        return false;
    }
    pAnim->pFile = pFile;
    pAnim->uSize = uSize;
    pAnim->fDuration = pAnim->uFrames / pAnim->fFps;
    return true;
}

void FocAla::Free(Anim* pAnim)
{
    if (!pAnim)
    {
        return;
    }
    EawFree(pAnim->pTracks);
    FocVfs::Free(pAnim->pFile);
    memset(pAnim, 0, sizeof(*pAnim));
}

unsigned int FocAla::Bind(const Anim& kAnim, const FocAlo::Model& kModel, int* aiBones)
{
    unsigned int uBound = 0;
    for (unsigned int i = 0; i < kAnim.uTracks; ++i)
    {
        const Track& t = kAnim.pTracks[i];
        int iBone = -1;
        if (t.uIndex < kModel.uBones)
        {
            const FocAlo::Text& kBone = kModel.pBones[t.uIndex].kName;
            if (kBone.u == t.kName.u && memcmp(kBone.pc, t.kName.pc, kBone.u) == 0)
            {
                iBone = (int)t.uIndex;
            }
        }
        if (iBone < 0)
        {
            iBone = FocAlo::BoneByName(kModel, t.kName);
        }
        if (iBone < 0 && t.kName.u == 0 && t.uIndex < kModel.uBones)
        {
            iBone = (int)t.uIndex;
        }
        aiBones[i] = iBone;
        uBound += iBone >= 0 ? 1 : 0;
    }
    return uBound;
}
