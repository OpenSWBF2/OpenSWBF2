#pragma once

#include "EawFL/EawCore.h"
#include "EawFL/FocAlo.h"

#include <string.h>

namespace FocChunk
{
typedef unsigned __int64 u64;

const unsigned int kMaxDepth = 16;
const unsigned int kChildren = 0x80000000u;

inline unsigned int U32(const unsigned char* p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned int)p[3] << 24);
}

inline int I32(const unsigned char* p)
{
    return (int)U32(p);
}

inline float F32(const unsigned char* p)
{
    float f;
    memcpy(&f, p, 4);
    return f;
}

inline unsigned int U16(const unsigned char* p)
{
    return p[0] | (p[1] << 8);
}

inline char Upper(char ch)
{
    return (ch >= 'a' && ch <= 'z') ? (char)(ch - 'a' + 'A') : ch;
}

struct Reader
{
    const unsigned char* p;
    size_t uSize;
    const char* pcKind;
    const char* pcName;
    bool bFailed;
};

inline void Fail(Reader& r, unsigned int uId, size_t uAt, const char* pcWhy)
{
    if (!r.bFailed)
    {
        EawLog("%s %s: refused, chunk 0x%x at 0x%Ix %s", r.pcKind, r.pcName, uId, uAt, pcWhy);
        r.bFailed = true;
    }
}

struct Chunk
{
    unsigned int uId;
    size_t uAt;
    size_t uStart;
    size_t uEnd;
};

struct Cursor
{
    size_t uPos;
    size_t uEnd;
};

inline Cursor Children(const Chunk& k)
{
    Cursor c = {k.uStart, k.uEnd};
    return c;
}

inline bool Next(Reader& r, Cursor& c, Chunk& k)
{
    if (r.bFailed || c.uPos >= c.uEnd || c.uEnd - c.uPos < 8)
    {
        return false;
    }
    const unsigned char* const h = r.p + c.uPos;
    k.uId = U32(h);
    const size_t uSize = U32(h + 4) & ~kChildren;
    if (uSize > c.uEnd - c.uPos - 8)
    {
        Fail(r, k.uId, c.uPos, "runs past its parent");
        return false;
    }
    k.uAt = c.uPos;
    k.uStart = c.uPos + 8;
    k.uEnd = k.uStart + uSize;
    c.uPos = k.uEnd;
    return true;
}

inline bool Validate(Reader& r, size_t uStart, size_t uEnd, unsigned int uDepth)
{
    size_t uPos = uStart;
    while (uPos < uEnd)
    {
        if (uEnd - uPos < 8)
        {
            Fail(r, 0, uPos, "has a truncated header");
            return false;
        }
        const unsigned int uId = U32(r.p + uPos);
        const unsigned int uRaw = U32(r.p + uPos + 4);
        const size_t uSize = uRaw & ~kChildren;
        if (uSize > uEnd - uPos - 8)
        {
            Fail(r, uId, uPos, "runs past its parent");
            return false;
        }
        if (uRaw & kChildren)
        {
            if (uDepth + 1 > kMaxDepth)
            {
                Fail(r, uId, uPos, "is nested deeper than 16");
                return false;
            }
            if (!Validate(r, uPos + 8, uPos + 8 + uSize, uDepth + 1))
            {
                return false;
            }
        }
        uPos += 8 + uSize;
    }
    return true;
}

struct Mini
{
    unsigned int uType;
    size_t uStart;
    unsigned int uSize;
};

inline bool NextMini(Reader& r, Cursor& c, const Chunk& k, Mini& m)
{
    if (r.bFailed || c.uPos >= c.uEnd || c.uEnd - c.uPos < 2)
    {
        return false;
    }
    m.uType = r.p[c.uPos];
    m.uSize = r.p[c.uPos + 1];
    m.uStart = c.uPos + 2;
    if (m.uSize > c.uEnd - m.uStart)
    {
        Fail(r, k.uId, c.uPos, "has a mini-chunk past its end");
        return false;
    }
    c.uPos = m.uStart + m.uSize;
    return true;
}

inline bool Need(Reader& r, const Chunk& k, const Mini& m, unsigned int uBytes)
{
    if (m.uSize < uBytes)
    {
        Fail(r, k.uId, m.uStart - 2, "has a mini-chunk too short for its value");
        return false;
    }
    return true;
}

inline bool NeedChunk(Reader& r, const Chunk& k, size_t uBytes)
{
    if (k.uEnd - k.uStart < uBytes)
    {
        Fail(r, k.uId, k.uAt, "is too short");
        return false;
    }
    return true;
}

inline FocAlo::Text MakeText(const Reader& r, size_t uStart, size_t uEnd)
{
    const char* const pc = (const char*)r.p + uStart;
    const void* const pNul = memchr(pc, 0, uEnd - uStart);
    FocAlo::Text kText = {pc, (unsigned int)(pNul ? (const char*)pNul - pc : uEnd - uStart)};
    return kText;
}

inline void Vec(const unsigned char* p, float* af, unsigned int uCount)
{
    for (unsigned int i = 0; i < uCount; ++i)
    {
        af[i] = F32(p + i * 4);
    }
}
}
