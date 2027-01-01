#include "EawFL/FocAlo.h"

#include "EawFL/EawCore.h"
#include "EawFL/FocChunk.h"
#include "EawFL/FocVfs.h"

#include <algorithm>
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace
{
using namespace FocChunk;

const char kModelFolder[] = "Data\\Art\\Models\\";
const char kDefaultTexture[] = "p_particle_master.tga";
const float kShortEffectSeconds = 5.0f;
const double kMaxEmitterSeconds = 3600.0;
const double kMaxEmitterValue = 1.0e6;
const double kMaxEmitterCount = 65536.0;

template <class T> struct Array
{
    T* p;
    unsigned int n;
    unsigned int uCap;

    T* Push()
    {
        if (n == uCap)
        {
            const unsigned int uNew = uCap ? uCap * 2 : 16;
            T* const pNew = (T*)EawAlloc((size_t)uNew * sizeof(T));
            if (!pNew)
            {
                return 0;
            }
            if (p)
            {
                memcpy(pNew, p, (size_t)n * sizeof(T));
                EawFree(p);
            }
            p = pNew;
            uCap = uNew;
        }
        T* const pItem = &p[n++];
        memset(pItem, 0, sizeof(T));
        return pItem;
    }

    void Release()
    {
        EawFree(p);
        p = 0;
        n = 0;
        uCap = 0;
    }
};

struct Build
{
    Reader r;
    Array<FocAlo::Bone> kBones;
    Array<FocAlo::Mesh> kMeshes;
    Array<FocAlo::SubMesh> kSubs;
    Array<FocAlo::Param> kParams;
    Array<FocAlo::Proxy> kProxies;
    Array<FocAlo::Emitter> kEmitters;
    Array<int> kObjects;
    bool bOom;
};

template <class T> T* Push(Build& b, Array<T>& kArray)
{
    T* const p = kArray.Push();
    if (!p && !b.bOom)
    {
        EawLog("alo %s: out of memory", b.r.pcName);
        b.bOom = true;
        b.r.bFailed = true;
    }
    return p;
}

void ParseBone(Build& b, const Chunk& c)
{
    FocAlo::Bone* const pBone = Push(b, b.kBones);
    if (!pBone)
    {
        return;
    }
    pBone->iParent = -1;
    pBone->bVisible = true;
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        if (k.uId == 0x203)
        {
            pBone->kName = MakeText(b.r, k.uStart, k.uEnd);
        }
        else if (k.uId == 0x205 || k.uId == 0x206)
        {
            const size_t uNeed = k.uId == 0x206 ? 60 : 56;
            if (!NeedChunk(b.r, k, uNeed))
            {
                return;
            }
            const unsigned char* p = b.r.p + k.uStart;
            pBone->iParent = I32(p);
            pBone->bVisible = U32(p + 4) != 0;
            p += 8;
            pBone->uBillboard = 0;
            if (k.uId == 0x206)
            {
                pBone->uBillboard = U32(p);
                p += 4;
            }
            Vec(p, pBone->afMatrix, 12);
        }
    }
}

void ParseMaterial(Build& b, const Chunk& c, FocAlo::SubMesh* pMaterial)
{
    memset(pMaterial, 0, sizeof(*pMaterial));
    pMaterial->bMaterial = true;
    pMaterial->uFirstParam = b.kParams.n;
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        if (k.uId == 0x10101)
        {
            pMaterial->kShader = MakeText(b.r, k.uStart, k.uEnd);
            continue;
        }
        FocAlo::Param kParam;
        memset(&kParam, 0, sizeof(kParam));
        kParam.uType = k.uId;
        Cursor kMinis = Children(k);
        Mini m;
        while (NextMini(b.r, kMinis, k, m))
        {
            if (m.uType == 1)
            {
                kParam.kName = MakeText(b.r, m.uStart, m.uStart + m.uSize);
            }
            else if (m.uType == 2)
            {
                const unsigned char* const p = b.r.p + m.uStart;
                if (k.uId == FocAlo::ParamInt && Need(b.r, k, m, 4))
                {
                    kParam.iValue = I32(p);
                }
                else if (k.uId == FocAlo::ParamFloat && Need(b.r, k, m, 4))
                {
                    kParam.afValue[0] = F32(p);
                }
                else if (k.uId == FocAlo::ParamFloat3 && Need(b.r, k, m, 12))
                {
                    Vec(p, kParam.afValue, 3);
                }
                else if (k.uId == FocAlo::ParamFloat4 && Need(b.r, k, m, 16))
                {
                    Vec(p, kParam.afValue, 4);
                }
                else if (k.uId == FocAlo::ParamTexture)
                {
                    kParam.kTexture = MakeText(b.r, m.uStart, m.uStart + m.uSize);
                }
            }
        }
        if (b.r.bFailed || kParam.kName.u == 0)
        {
            continue;
        }
        FocAlo::Param* pSlot = 0;
        for (unsigned int i = pMaterial->uFirstParam; i < b.kParams.n; ++i)
        {
            const FocAlo::Text& kName = b.kParams.p[i].kName;
            if (kName.u == kParam.kName.u && memcmp(kName.pc, kParam.kName.pc, kName.u) == 0)
            {
                pSlot = &b.kParams.p[i];
            }
        }
        if (!pSlot)
        {
            pSlot = Push(b, b.kParams);
        }
        if (pSlot)
        {
            *pSlot = kParam;
        }
    }
    pMaterial->uParams = b.kParams.n - pMaterial->uFirstParam;
}

void ParseGeometry(Build& b, const Chunk& c, FocAlo::SubMesh* pSub)
{
    Cursor kCursor = Children(c);
    Chunk k;
    size_t uVertexBytes = 0;
    while (Next(b.r, kCursor, k))
    {
        const unsigned char* const p = b.r.p + k.uStart;
        const size_t uSize = k.uEnd - k.uStart;
        switch (k.uId)
        {
        case 0x10001:
            if (!NeedChunk(b.r, k, 8))
            {
                return;
            }
            pSub->uVertices = U32(p);
            pSub->uPrimitives = U32(p + 4);
            break;
        case 0x10002:
            pSub->kFormat = MakeText(b.r, k.uStart, k.uEnd);
            break;
        case 0x10004:
            if (uSize % 2)
            {
                Fail(b.r, k.uId, k.uAt, "has an odd index byte count");
                return;
            }
            pSub->pIndices = p;
            pSub->uIndices = (unsigned int)(uSize / 2);
            break;
        case 0x10005:
        case 0x10007:
            pSub->uStride = k.uId == 0x10005 ? 128 : 144;
            pSub->pVertices = p;
            uVertexBytes = uSize;
            break;
        case 0x10006:
            if (uSize % 4)
            {
                Fail(b.r, k.uId, k.uAt, "has a bone map that is not whole u32 entries");
                return;
            }
            pSub->pBoneMap = p;
            pSub->uBoneMap = (unsigned int)(uSize / 4);
            break;
        }
    }
    if (b.r.bFailed)
    {
        return;
    }
    if ((u64)pSub->uPrimitives * 3 > pSub->uIndices)
    {
        Fail(b.r, c.uId, c.uAt, "has more primitives than its indices hold");
        return;
    }
    if (!pSub->uStride)
    {
        if (pSub->uIndices)
        {
            Fail(b.r, c.uId, c.uAt, "has indices but no vertex chunk");
        }
        return;
    }
    if ((u64)pSub->uVertices * pSub->uStride > uVertexBytes)
    {
        Fail(b.r, c.uId, c.uAt, "has more vertices than its vertex chunk holds");
        return;
    }
    for (unsigned int i = 0; i < pSub->uIndices; ++i)
    {
        if (U16(pSub->pIndices + (size_t)i * 2) >= pSub->uVertices)
        {
            Fail(b.r, c.uId, c.uAt, "has an index past its vertices");
            return;
        }
    }
}

void ParseMesh(Build& b, const Chunk& c)
{
    FocAlo::Mesh* pMesh = Push(b, b.kMeshes);
    if (!pMesh)
    {
        return;
    }
    const unsigned int uMesh = b.kMeshes.n - 1;
    pMesh->iBone = -1;
    pMesh->uFirstSub = b.kSubs.n;
    FocAlo::SubMesh kMaterial;
    memset(&kMaterial, 0, sizeof(kMaterial));
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        pMesh = &b.kMeshes.p[uMesh];
        if (k.uId == 0x401)
        {
            pMesh->kName = MakeText(b.r, k.uStart, k.uEnd);
        }
        else if (k.uId == 0x402)
        {
            if (!NeedChunk(b.r, k, 40))
            {
                return;
            }
            const unsigned char* const p = b.r.p + k.uStart;
            Vec(p + 4, pMesh->afBox, 6);
            pMesh->bHidden = U32(p + 32) != 0;
            pMesh->bCollision = U32(p + 36) != 0;
        }
        else if (k.uId == 0x10100)
        {
            ParseMaterial(b, k, &kMaterial);
        }
        else if (k.uId == 0x10000)
        {
            FocAlo::SubMesh* const pSub = Push(b, b.kSubs);
            if (!pSub)
            {
                return;
            }
            *pSub = kMaterial;
            ParseGeometry(b, k, pSub);
        }
    }
    b.kMeshes.p[uMesh].uSubs = b.kSubs.n - b.kMeshes.p[uMesh].uFirstSub;
}

void ParseConnections(Build& b, const Chunk& c)
{
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        Cursor kMinis = Children(k);
        Mini m;
        if (k.uId == 0x602)
        {
            unsigned int uObject = 0xFFFFFFFFu;
            unsigned int uBone = 0xFFFFFFFFu;
            while (NextMini(b.r, kMinis, k, m))
            {
                if (m.uType == 2 && Need(b.r, k, m, 4))
                {
                    uObject = U32(b.r.p + m.uStart);
                }
                else if (m.uType == 3 && Need(b.r, k, m, 4))
                {
                    uBone = U32(b.r.p + m.uStart);
                }
            }
            if (uObject < b.kObjects.n && b.kObjects.p[uObject] >= 0)
            {
                b.kMeshes.p[b.kObjects.p[uObject]].iBone = (int)uBone;
            }
        }
        else if (k.uId == 0x603)
        {
            FocAlo::Proxy* const pProxy = Push(b, b.kProxies);
            if (!pProxy)
            {
                return;
            }
            pProxy->iBone = -1;
            while (NextMini(b.r, kMinis, k, m))
            {
                const unsigned char* const p = b.r.p + m.uStart;
                if (m.uType == 5)
                {
                    pProxy->kName = MakeText(b.r, m.uStart, m.uStart + m.uSize);
                }
                else if (m.uType == 6 && Need(b.r, k, m, 4))
                {
                    pProxy->iBone = (int)U32(p);
                }
                else if (m.uType == 7 && Need(b.r, k, m, 4))
                {
                    pProxy->bHidden = U32(p) != 0;
                }
                else if (m.uType == 8 && Need(b.r, k, m, 4))
                {
                    pProxy->bAltDecreaseStayHidden = U32(p) != 0;
                }
            }
        }
    }
}

void ParseGroup(Build& b, const Chunk& c, FocAlo::Group* pGroup)
{
    memset(pGroup, 0, sizeof(*pGroup));
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        if (k.uId != 0x1101)
        {
            continue;
        }
        if (!NeedChunk(b.r, k, 64))
        {
            return;
        }
        const unsigned char* const p = b.r.p + k.uStart;
        pGroup->uType = U32(p);
        Vec(p + 4, pGroup->afMin, 3);
        Vec(p + 16, pGroup->afMax, 3);
        pGroup->fCube = F32(p + 28);
        pGroup->fSphereRadius = F32(p + 32);
        pGroup->bSphereEdge = p[36] != 0;
        pGroup->fCylinderRadius = F32(p + 40);
        pGroup->bCylinderEdge = p[44] != 0;
        pGroup->fCylinderHeight = F32(p + 48);
        Vec(p + 52, pGroup->afPoint, 3);
        return;
    }
}

float Hypot3(float fX, float fY, float fZ)
{
    return sqrtf(fX * fX + fY * fY + fZ * fZ);
}

float GroupSpeed(const FocAlo::Group& g)
{
    switch (g.uType)
    {
    case 1:
    {
        float af[3];
        for (int i = 0; i < 3; ++i)
        {
            af[i] = fabsf(g.afMin[i]) <= fabsf(g.afMax[i]) ? fabsf(g.afMax[i]) : fabsf(g.afMin[i]);
        }
        return Hypot3(af[0], af[1], af[2]);
    }
    case 2:
        return sqrtf(3.0f * g.fCube * g.fCube);
    case 3:
        return g.fSphereRadius;
    case 4:
    case 5:
        return Hypot3(g.fCylinderHeight, g.fCylinderRadius, 0.0f);
    default:
        return Hypot3(g.afPoint[0], g.afPoint[1], g.afPoint[2]);
    }
}

struct Key
{
    double dTime;
    double dValue;
};

bool KeyLess(const Key& kA, const Key& kB)
{
    return kA.dTime < kB.dTime;
}

void BakeTrack(double dStart, double dEnd, unsigned int uInterp, Key* pKeys, unsigned int uKeys, float* afTable)
{
    std::stable_sort(pKeys, pKeys + uKeys, KeyLess);
    const double dPi = 3.14159265358979323846;
    for (unsigned int i = 0; i < FocAlo::kTrackSamples; ++i)
    {
        const double dT = (double)i / FocAlo::kTrackSamples;
        unsigned int k = 0;
        while (k < uKeys && dT >= pKeys[k].dTime)
        {
            ++k;
        }
        const double dT0 = k == 0 ? 0.0 : pKeys[k - 1].dTime;
        const double dV0 = k == 0 ? dStart : pKeys[k - 1].dValue;
        const double dT1 = k == uKeys ? 1.0 : pKeys[k].dTime;
        const double dV1 = k == uKeys ? dEnd : pKeys[k].dValue;
        double dU = dT1 > dT0 ? std::min(1.0, std::max(0.0, (dT - dT0) / (dT1 - dT0))) : 0.0;
        if (uInterp == 2)
        {
            dU = 0.0;
        }
        else if (uInterp == 1)
        {
            dU = (1.0 - cos(dPi * dU)) / 2.0;
        }
        afTable[i] = (float)(dV0 + (dV1 - dV0) * dU);
    }
}

void Bound(Build& b, const char* pcWhat, double dValue, double dMin, double dMax)
{
    if (!b.r.bFailed && !(dValue >= dMin && dValue <= dMax))
    {
        EawLog("alo %s: refused, emitter %u has %s %g outside %g to %g", b.r.pcName, b.kEmitters.n - 1, pcWhat, dValue,
               dMin, dMax);
        b.r.bFailed = true;
    }
}

void BoundList(Build& b, const char* pcWhat, const float* af, unsigned int uCount)
{
    for (unsigned int i = 0; i < uCount; ++i)
    {
        Bound(b, pcWhat, af[i], -kMaxEmitterValue, kMaxEmitterValue);
    }
}

void CheckEmitter(Build& b, const FocAlo::Emitter& e)
{
    Bound(b, "delay", e.fDelay, 0.0, kMaxEmitterSeconds);
    Bound(b, "burst delay", e.fBurstDelay, 0.0, kMaxEmitterSeconds);
    Bound(b, "lifetime", e.fLifetime, 0.0, kMaxEmitterSeconds);
    Bound(b, "skip time", e.fSkipTime, 0.0, kMaxEmitterSeconds);
    Bound(b, "freeze time", e.fFreezeTime, 0.0, kMaxEmitterSeconds);
    Bound(b, "rate", e.uPerSecond, 0.0, kMaxEmitterCount);
    Bound(b, "burst size", e.uPerBurst, 0.0, kMaxEmitterCount);
    Bound(b, "burst count", e.uBursts, 0.0, kMaxEmitterCount);
    Bound(b, "texture count", e.uTextures, 0.0, kMaxEmitterCount);
    const float afValues[] = {e.fRadialSpeed, e.fRadialAccel, e.fGravity, e.fRandScale, e.fRandLife, e.fWeatherCube,
                              e.fWeatherFadeStart, e.fWeatherFadeLength, e.fWeatherOffset, e.fStretchFactor,
                              e.fInheritFraction};
    BoundList(b, "parameter", afValues, sizeof(afValues) / sizeof(afValues[0]));
    BoundList(b, "acceleration", e.afAccel, 3);
    BoundList(b, "random colour", e.afRandColor, 4);
    const FocAlo::Group* const apGroups[] = {&e.kVelocity, &e.kPosition};
    for (unsigned int i = 0; i < 2; ++i)
    {
        const FocAlo::Group& g = *apGroups[i];
        const float afSizes[] = {g.fCube, g.fSphereRadius, g.fCylinderRadius, g.fCylinderHeight};
        BoundList(b, "group size", afSizes, 4);
        BoundList(b, "group minimum", g.afMin, 3);
        BoundList(b, "group maximum", g.afMax, 3);
        BoundList(b, "group point", g.afPoint, 3);
    }
}

void ParseTracks(Build& b, const Chunk& c, FocAlo::Emitter* pEmitter, bool* abBaked)
{
    static const double kadDefaults[FocAlo::kTrackCount] = {255, 255, 255, 255, 5, 2, 0};
    Chunk akParts[FocAlo::kTrackCount * 2];
    unsigned int uParts = 0;
    Cursor kCursor = Children(c);
    Chunk k;
    while (uParts < FocAlo::kTrackCount * 2 && Next(b.r, kCursor, k))
    {
        akParts[uParts++] = k;
    }
    for (unsigned int t = 0; t * 2 + 1 < uParts && t < FocAlo::kTrackCount && !b.r.bFailed; ++t)
    {
        const bool bByte = t < 4;
        const unsigned int uRead = bByte ? 1 : 4;
        double dStart = kadDefaults[t];
        double dEnd = kadDefaults[t];
        unsigned int uInterp = t == 5 ? 2 : 0;
        Cursor kMinis = Children(akParts[t * 2]);
        Mini m;
        while (NextMini(b.r, kMinis, akParts[t * 2], m))
        {
            const unsigned char* const p = b.r.p + m.uStart;
            if (m.uType == 2 && Need(b.r, akParts[t * 2], m, uRead))
            {
                dStart = bByte ? p[0] : F32(p);
            }
            else if (m.uType == 3 && Need(b.r, akParts[t * 2], m, uRead))
            {
                dEnd = bByte ? p[0] : F32(p);
            }
            else if (m.uType == 4 && Need(b.r, akParts[t * 2], m, 4))
            {
                uInterp = U32(p);
            }
        }
        const Chunk& kKeys = akParts[t * 2 + 1];
        const size_t uMaxKeys = (kKeys.uEnd - kKeys.uStart) / 10 + 1;
        Key* const pKeys = (Key*)EawAlloc(uMaxKeys * sizeof(Key));
        if (!pKeys)
        {
            EawLog("alo %s: out of memory", b.r.pcName);
            b.r.bFailed = true;
            return;
        }
        unsigned int uKeys = 0;
        kMinis = Children(kKeys);
        while (NextMini(b.r, kMinis, kKeys, m))
        {
            if (m.uType == 5 && m.uSize == 8)
            {
                const unsigned char* const p = b.r.p + m.uStart;
                pKeys[uKeys].dTime = F32(p + 4);
                pKeys[uKeys].dValue = bByte ? p[0] : F32(p);
                Bound(b, "track time", pKeys[uKeys].dTime, -kMaxEmitterValue, kMaxEmitterValue);
                Bound(b, "track value", pKeys[uKeys].dValue, -kMaxEmitterValue, kMaxEmitterValue);
                ++uKeys;
            }
        }
        Bound(b, "track value", dStart, -kMaxEmitterValue, kMaxEmitterValue);
        Bound(b, "track value", dEnd, -kMaxEmitterValue, kMaxEmitterValue);
        if (b.r.bFailed)
        {
            EawFree(pKeys);
            return;
        }
        BakeTrack(dStart, dEnd, uInterp, pKeys, uKeys, pEmitter->aafTracks[t]);
        abBaked[t] = true;
        EawFree(pKeys);
    }
}

void ParseEmitterParams(Build& b, const Chunk& k, FocAlo::Emitter* e)
{
    Cursor kMinis = Children(k);
    Mini m;
    while (NextMini(b.r, kMinis, k, m))
    {
        const unsigned char* const p = b.r.p + m.uStart;
        switch (m.uType)
        {
#define EAW_BOOL(id, field)                                                                                            \
    case id:                                                                                                           \
        if (Need(b.r, k, m, 1))                                                                                        \
        {                                                                                                              \
            e->field = p[0] != 0;                                                                                      \
        }                                                                                                              \
        break;
#define EAW_U32(id, field)                                                                                             \
    case id:                                                                                                           \
        if (Need(b.r, k, m, 4))                                                                                        \
        {                                                                                                              \
            e->field = U32(p);                                                                                         \
        }                                                                                                              \
        break;
#define EAW_F32(id, field)                                                                                             \
    case id:                                                                                                           \
        if (Need(b.r, k, m, 4))                                                                                        \
        {                                                                                                              \
            e->field = F32(p);                                                                                         \
        }                                                                                                              \
        break;
            EAW_U32(0x04, uBlend)
            EAW_BOOL(0x07, bBurst)
            EAW_BOOL(0x08, bObjectSpace)
            EAW_F32(0x09, fRadialSpeed)
            EAW_F32(0x0b, fRadialAccel)
            EAW_F32(0x0c, fGravity)
            EAW_F32(0x0f, fLifetime)
            EAW_U32(0x10, uTextures)
            EAW_F32(0x12, fRandScale)
            EAW_F32(0x13, fRandLife)
            EAW_U32(0x14, uIndex)
            EAW_BOOL(0x23, bRandRotDir)
            EAW_F32(0x24, fDelay)
            EAW_F32(0x25, fBurstDelay)
            EAW_U32(0x26, uPerBurst)
            EAW_U32(0x27, uBursts)
            EAW_F32(0x28, fInheritFraction)
            EAW_U32(0x2a, uPerSecond)
            EAW_BOOL(0x2d, bGreyRand)
            EAW_BOOL(0x2e, bWorldOriented)
            EAW_F32(0x32, fFreezeTime)
            EAW_F32(0x33, fSkipTime)
            EAW_BOOL(0x31, bWind)
            EAW_U32(0x34, uEmitMode)
            EAW_BOOL(0x3b, bHeat)
            EAW_BOOL(0x3d, bWeather)
            EAW_F32(0x3e, fWeatherCube)
            EAW_F32(0x3f, fWeatherFadeStart)
            EAW_F32(0x40, fWeatherFadeLength)
            EAW_BOOL(0x41, bStretch)
            EAW_F32(0x42, fStretchFactor)
            EAW_F32(0x47, fWeatherOffset)
            EAW_BOOL(0x43, bInherit)
            EAW_BOOL(0x44, bWindDisturb)
            EAW_BOOL(0x46, bNoDepth)
            EAW_BOOL(0x48, bStaticRot)
#undef EAW_BOOL
#undef EAW_U32
#undef EAW_F32
        case 0x0a:
            if (Need(b.r, k, m, 12))
            {
                Vec(p, e->afAccel, 3);
            }
            break;
        case 0x17:
            if (Need(b.r, k, m, 4))
            {
                e->fRandRot = std::min(1.0f, std::max(0.0f, F32(p)));
            }
            break;
        case 0x2c:
            if (Need(b.r, k, m, 16))
            {
                Vec(p, e->afRandColor, 4);
            }
            break;
        }
    }
}

void ParseEmitter(Build& b, const Chunk& c)
{
    FocAlo::Emitter* const e = Push(b, b.kEmitters);
    if (!e)
    {
        return;
    }
    const FocAlo::Text kDefault = {kDefaultTexture, sizeof(kDefaultTexture) - 1};
    e->kTexture = kDefault;
    e->uBlend = 1;
    e->fLifetime = 2;
    e->uTextures = 64;
    e->bRandRotDir = true;
    e->fBurstDelay = 1;
    e->uPerBurst = 10;
    e->uBursts = 1;
    e->uPerSecond = 5;
    e->fWeatherCube = 500;
    e->fWeatherFadeStart = 50;
    e->fWeatherFadeLength = 100;
    e->fStretchFactor = 50;
    e->fInheritFraction = 1;
    e->iLinkDeath = -1;
    e->iLinkLife = -1;
    bool abBaked[FocAlo::kTrackCount] = {};
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        if (k.uId == 0x03)
        {
            const FocAlo::Text kPath = MakeText(b.r, k.uStart, k.uEnd);
            unsigned int uCut = 0;
            for (unsigned int i = 0; i < kPath.u; ++i)
            {
                if (kPath.pc[i] == '\\' || kPath.pc[i] == '/')
                {
                    uCut = i + 1;
                }
            }
            if (uCut < kPath.u)
            {
                e->kTexture.pc = kPath.pc + uCut;
                e->kTexture.u = kPath.u - uCut;
            }
        }
        else if (k.uId == 0x16)
        {
            e->kName = MakeText(b.r, k.uStart, k.uEnd);
        }
        else if (k.uId == 0x02)
        {
            ParseEmitterParams(b, k, e);
        }
        else if (k.uId == 0x29)
        {
            unsigned int uGroup = 0;
            Cursor kGroups = Children(k);
            Chunk g;
            while (Next(b.r, kGroups, g))
            {
                if (g.uId != 0x1100)
                {
                    continue;
                }
                if (uGroup == 0)
                {
                    ParseGroup(b, g, &e->kVelocity);
                }
                else if (uGroup == 2)
                {
                    ParseGroup(b, g, &e->kPosition);
                }
                ++uGroup;
            }
        }
        else if (k.uId == 0x01)
        {
            ParseTracks(b, k, e, abBaked);
        }
        else if (k.uId == 0x36)
        {
            Cursor kMinis = Children(k);
            Mini m;
            while (NextMini(b.r, kMinis, k, m))
            {
                if (m.uType == 0x37 && Need(b.r, k, m, 4))
                {
                    e->iLinkDeath = I32(b.r.p + m.uStart);
                }
                else if (m.uType == 0x39 && Need(b.r, k, m, 4))
                {
                    e->iLinkLife = I32(b.r.p + m.uStart);
                }
            }
        }
    }
    CheckEmitter(b, *e);
    if (b.r.bFailed)
    {
        return;
    }
    static const float kafDefaults[FocAlo::kTrackCount] = {255, 255, 255, 255, 5, 2, 0};
    for (unsigned int t = 0; t < FocAlo::kTrackCount; ++t)
    {
        if (!abBaked[t])
        {
            for (unsigned int i = 0; i < FocAlo::kTrackSamples; ++i)
            {
                e->aafTracks[t][i] = kafDefaults[t];
            }
        }
    }
    if (e->bWeather)
    {
        memset(&e->kPosition, 0, sizeof(e->kPosition));
        e->kPosition.uType = 2;
        e->kPosition.fCube = e->fWeatherCube * 0.5f;
        memset(e->afAccel, 0, sizeof(e->afAccel));
        e->fGravity = 0;
        e->fRadialAccel = 0;
        e->bBurst = false;
        e->bInherit = false;
    }
    e->fMaxSpeed = e->bInherit ? 1000.0f
                               : Hypot3(e->afAccel[0], e->afAccel[1], e->afAccel[2]) + GroupSpeed(e->kVelocity) +
                                     e->fGravity;
    const unsigned int uGrid = (unsigned int)floor(sqrt((double)e->uTextures));
    e->uGrid = uGrid > 1 ? uGrid : 1;
    e->fInterval = e->bBurst ? std::max(0.001f, e->fBurstDelay) : 1.0f / (float)std::max(1u, e->uPerSecond);
    e->bShortEffect = e->bBurst && e->uBursts > 0 && e->fDelay + (float)e->uBursts * e->fBurstDelay <= kShortEffectSeconds;
    e->iTrail = -1;
}

void ParseParticles(Build& b, const Chunk& c, FocAlo::Model* pModel)
{
    Cursor kCursor = Children(c);
    Chunk k;
    while (Next(b.r, kCursor, k))
    {
        if (k.uId == 0)
        {
            pModel->kParticleName = MakeText(b.r, k.uStart, k.uEnd);
        }
        else if (k.uId == 2 && k.uEnd > k.uStart)
        {
            pModel->bParticleLeave = b.r.p[k.uStart] != 0;
        }
        else if (k.uId == 0x800)
        {
            Cursor kEmitters = Children(k);
            Chunk e;
            while (Next(b.r, kEmitters, e))
            {
                if (e.uId == 0x700)
                {
                    ParseEmitter(b, e);
                }
            }
        }
    }
}

int ByIndex(const Array<FocAlo::Emitter>& kEmitters, int iIndex)
{
    for (unsigned int i = kEmitters.n; i-- > 0;)
    {
        if ((int)kEmitters.p[i].uIndex == iIndex)
        {
            return (int)i;
        }
    }
    return -1;
}

void LinkEmitters(Array<FocAlo::Emitter>& kEmitters)
{
    for (unsigned int i = 0; i < kEmitters.n; ++i)
    {
        const FocAlo::Emitter& e = kEmitters.p[i];
        const int iTrail = e.iLinkLife >= 0 ? ByIndex(kEmitters, e.iLinkLife) : -1;
        kEmitters.p[i].iTrail = iTrail;
        if (iTrail >= 0)
        {
            kEmitters.p[iTrail].bSlave = true;
        }
        const int iDeath = e.iLinkDeath >= 0 ? ByIndex(kEmitters, e.iLinkDeath) : -1;
        if (iDeath >= 0)
        {
            kEmitters.p[iDeath].bSlave = true;
        }
    }
    bool bAllWeather = true;
    for (unsigned int i = 0; i < kEmitters.n; ++i)
    {
        bAllWeather = bAllWeather && kEmitters.p[i].bWeather;
    }
    if (bAllWeather)
    {
        return;
    }
    for (unsigned int i = 0; i < kEmitters.n; ++i)
    {
        FocAlo::Emitter& e = kEmitters.p[i];
        if (e.iTrail < 0)
        {
            continue;
        }
        if (kEmitters.p[e.iTrail].bWeather)
        {
            e.iTrail = -1;
            continue;
        }
        int iKeptBefore = 0;
        for (int j = 0; j < e.iTrail; ++j)
        {
            iKeptBefore += kEmitters.p[j].bWeather ? 0 : 1;
        }
        e.iTrail = iKeptBefore;
    }
    unsigned int uKept = 0;
    for (unsigned int i = 0; i < kEmitters.n; ++i)
    {
        if (!kEmitters.p[i].bWeather)
        {
            kEmitters.p[uKept++] = kEmitters.p[i];
        }
    }
    kEmitters.n = uKept;
}

bool CheckBones(Build& b)
{
    const unsigned int uBones = b.kBones.n;
    for (unsigned int i = 0; i < uBones; ++i)
    {
        int iAt = b.kBones.p[i].iParent;
        if (iAt < -1 || iAt >= (int)uBones)
        {
            EawLog("alo %s: refused, bone %u has parent %d of %u bones", b.r.pcName, i, iAt, uBones);
            return false;
        }
        for (unsigned int uSteps = 0; iAt >= 0; ++uSteps)
        {
            if (uSteps >= uBones)
            {
                EawLog("alo %s: refused, bone %u has a parent cycle", b.r.pcName, i);
                return false;
            }
            iAt = b.kBones.p[iAt].iParent;
        }
    }
    for (unsigned int i = 0; i < b.kMeshes.n; ++i)
    {
        int& iBone = b.kMeshes.p[i].iBone;
        iBone = (iBone >= 0 && iBone < (int)uBones) ? iBone : -1;
    }
    for (unsigned int i = 0; i < b.kProxies.n; ++i)
    {
        int& iBone = b.kProxies.p[i].iBone;
        iBone = (iBone >= 0 && iBone < (int)uBones) ? iBone : -1;
    }
    return true;
}

void ReleaseBuild(Build& b)
{
    b.kBones.Release();
    b.kMeshes.Release();
    b.kSubs.Release();
    b.kParams.Release();
    b.kProxies.Release();
    b.kEmitters.Release();
    b.kObjects.Release();
}

bool HasAltAt(const FocAlo::Text& kName, unsigned int i)
{
    return i + 4 < kName.u && kName.pc[i] == '_' && Upper(kName.pc[i + 1]) == 'A' && Upper(kName.pc[i + 2]) == 'L' &&
           Upper(kName.pc[i + 3]) == 'T' && kName.pc[i + 4] >= '0' && kName.pc[i + 4] <= '9';
}

bool IsLodAt(const FocAlo::Text& kName, unsigned int i)
{
    return i + 3 < kName.u && kName.pc[i] == '_' && Upper(kName.pc[i + 1]) == 'L' && Upper(kName.pc[i + 2]) == 'O' &&
           Upper(kName.pc[i + 3]) == 'D';
}

const unsigned int kChainSize = 256;

bool ChainOf(const FocAlo::Text& kName, char* acChain)
{
    const unsigned int n = kName.u;
    if (n < 5 || n >= kChainSize || !IsLodAt(kName, n - 5) || kName.pc[n - 1] < '0' || kName.pc[n - 1] > '9')
    {
        return false;
    }
    unsigned int uOut = 0;
    for (unsigned int i = 0; i < n;)
    {
        if (IsLodAt(kName, i))
        {
            i += 4;
            if (i < n && kName.pc[i] >= '0' && kName.pc[i] <= '9')
            {
                ++i;
            }
            continue;
        }
        acChain[uOut++] = Upper(kName.pc[i++]);
    }
    acChain[uOut] = 0;
    return true;
}

unsigned int Triangles(const FocAlo::Model& kModel, const FocAlo::Mesh& kMesh)
{
    unsigned int uCount = 0;
    for (unsigned int i = 0; i < kMesh.uSubs; ++i)
    {
        uCount += kModel.pSubs[kMesh.uFirstSub + i].uIndices;
    }
    return uCount;
}
}

bool FocAlo::Resolve(const char* pcName, char* acKey, size_t uSize)
{
    if (!pcName || !pcName[0])
    {
        return false;
    }
    char acPath[260];
    const int iLen = _snprintf(acPath, sizeof(acPath), "%s%s", kModelFolder, pcName);
    if (iLen < 0 || (size_t)iLen >= sizeof(acPath))
    {
        return false;
    }
    const char* pcBase = pcName;
    for (const char* pc = pcName; *pc; ++pc)
    {
        if (*pc == '\\' || *pc == '/')
        {
            pcBase = pc + 1;
        }
    }
    char acStem[260];
    size_t uStem = 0;
    while (pcBase[uStem] && pcBase[uStem] != '.' && uStem + 5 < sizeof(acStem))
    {
        acStem[uStem] = Upper(pcBase[uStem]);
        ++uStem;
    }
    memcpy(acStem + uStem, ".ALO", 5);
    const char* pcKey = 0;
    if (FocVfs::Exists(acPath))
    {
        pcKey = acPath;
    }
    else
    {
        bool bSame = strlen(pcName) == uStem + 4;
        for (size_t i = 0; bSame && pcName[i]; ++i)
        {
            bSame = Upper(pcName[i]) == acStem[i];
        }
        char acAlt[260];
        if (!bSame && _snprintf(acAlt, sizeof(acAlt), "%s%s", kModelFolder, acStem) > 0 && FocVfs::Exists(acAlt))
        {
            memcpy(acPath, acAlt, sizeof(acAlt));
            pcKey = acPath;
        }
    }
    if (!pcKey || strlen(pcKey) >= uSize)
    {
        return false;
    }
    memcpy(acKey, pcKey, strlen(pcKey) + 1);
    return true;
}

bool FocAlo::Load(const char* pcKey, Model* pModel)
{
    memset(pModel, 0, sizeof(*pModel));
    size_t uSize = 0;
    void* const pFile = FocVfs::Read(pcKey, &uSize);
    if (!pFile)
    {
        EawLog("alo %s: not found", pcKey ? pcKey : "");
        return false;
    }
    return Parse(pFile, uSize, pcKey, pModel);
}

bool FocAlo::Parse(void* pFile, size_t uSize, const char* pcName, Model* pModel)
{
    memset(pModel, 0, sizeof(*pModel));
    Build b;
    memset(&b, 0, sizeof(b));
    b.r.p = (const unsigned char*)pFile;
    b.r.uSize = uSize;
    b.r.pcKind = "alo";
    b.r.pcName = pcName ? pcName : "";
    if (Validate(b.r, 0, uSize, 0))
    {
        Cursor kCursor = {0, uSize};
        Chunk c;
        while (Next(b.r, kCursor, c))
        {
            if (c.uId == 0x200)
            {
                Cursor kBones = Children(c);
                Chunk k;
                while (Next(b.r, kBones, k))
                {
                    if (k.uId == 0x202)
                    {
                        ParseBone(b, k);
                    }
                }
            }
            else if (c.uId == 0x400)
            {
                int* const piObject = Push(b, b.kObjects);
                if (piObject)
                {
                    *piObject = (int)b.kMeshes.n;
                    ParseMesh(b, c);
                }
            }
            else if (c.uId == 0x1300)
            {
                int* const piObject = Push(b, b.kObjects);
                if (piObject)
                {
                    *piObject = -1;
                    ++pModel->uLights;
                }
            }
            else if (c.uId == 0x600)
            {
                ParseConnections(b, c);
            }
            else if (c.uId == 0x900)
            {
                pModel->bParticle = true;
                ParseParticles(b, c, pModel);
            }
        }
    }
    if (b.r.bFailed || !CheckBones(b))
    {
        ReleaseBuild(b);
        FocVfs::Free(pFile);
        memset(pModel, 0, sizeof(*pModel));
        return false;
    }
    LinkEmitters(b.kEmitters);
    b.kObjects.Release();
    pModel->pFile = pFile;
    pModel->uSize = uSize;
    pModel->pBones = b.kBones.p;
    pModel->uBones = b.kBones.n;
    pModel->pMeshes = b.kMeshes.p;
    pModel->uMeshes = b.kMeshes.n;
    pModel->pSubs = b.kSubs.p;
    pModel->uSubs = b.kSubs.n;
    pModel->pParams = b.kParams.p;
    pModel->uParams = b.kParams.n;
    pModel->pProxies = b.kProxies.p;
    pModel->uProxies = b.kProxies.n;
    pModel->pEmitters = b.kEmitters.p;
    pModel->uEmitters = b.kEmitters.n;
    return true;
}

void FocAlo::Free(Model* pModel)
{
    if (!pModel)
    {
        return;
    }
    EawFree(pModel->pBones);
    EawFree(pModel->pMeshes);
    EawFree(pModel->pSubs);
    EawFree(pModel->pParams);
    EawFree(pModel->pProxies);
    EawFree(pModel->pEmitters);
    FocVfs::Free(pModel->pFile);
    memset(pModel, 0, sizeof(*pModel));
}

bool FocAlo::Equal(const Text& kText, const char* pcString)
{
    return pcString && strlen(pcString) == kText.u && memcmp(kText.pc, pcString, kText.u) == 0;
}

bool FocAlo::EqualNoCase(const Text& kText, const char* pcString)
{
    if (!pcString || strlen(pcString) != kText.u)
    {
        return false;
    }
    for (unsigned int i = 0; i < kText.u; ++i)
    {
        if (Upper(kText.pc[i]) != Upper(pcString[i]))
        {
            return false;
        }
    }
    return true;
}

bool FocAlo::Copy(const Text& kText, char* acOut, size_t uSize)
{
    if (!uSize || kText.u >= uSize)
    {
        return false;
    }
    memcpy(acOut, kText.pc, kText.u);
    acOut[kText.u] = 0;
    return true;
}

int FocAlo::BoneByName(const Model& kModel, const Text& kName)
{
    for (unsigned int i = 0; i < kModel.uBones; ++i)
    {
        const Text& kBone = kModel.pBones[i].kName;
        bool bSame = kBone.u == kName.u;
        for (unsigned int c = 0; bSame && c < kName.u; ++c)
        {
            bSame = Upper(kBone.pc[c]) == Upper(kName.pc[c]);
        }
        if (bSame)
        {
            return (int)i;
        }
    }
    return -1;
}

int FocAlo::MeshAlt(const Model& kModel, unsigned int uMesh)
{
    if (uMesh >= kModel.uMeshes)
    {
        return -1;
    }
    const Text& kName = kModel.pMeshes[uMesh].kName;
    for (unsigned int i = 0; i < kName.u; ++i)
    {
        if (HasAltAt(kName, i))
        {
            int iAlt = 0;
            for (unsigned int c = i + 4; c < kName.u && kName.pc[c] >= '0' && kName.pc[c] <= '9'; ++c)
            {
                iAlt = iAlt < 100000000 ? iAlt * 10 + (kName.pc[c] - '0') : iAlt;
            }
            return iAlt;
        }
    }
    return -1;
}

bool FocAlo::LodKept(const Model& kModel, unsigned int uMesh)
{
    char acChain[kChainSize];
    if (uMesh >= kModel.uMeshes || !ChainOf(kModel.pMeshes[uMesh].kName, acChain))
    {
        return true;
    }
    int iBest = -1;
    unsigned int uBest = 0;
    char acOther[kChainSize];
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        if (!ChainOf(kModel.pMeshes[i].kName, acOther) || strcmp(acChain, acOther) != 0)
        {
            continue;
        }
        const unsigned int uTris = Triangles(kModel, kModel.pMeshes[i]);
        if (iBest < 0 || uTris > uBest)
        {
            iBest = (int)i;
            uBest = uTris;
        }
    }
    return iBest == (int)uMesh;
}

bool FocAlo::CollisionHalfZ(const Model& kModel, float* pfOut)
{
    float fMin = -1.0f;
    float fMax = 1.0f;
    bool bAny = false;
    for (unsigned int i = 0; i < kModel.uMeshes; ++i)
    {
        const Mesh& kMesh = kModel.pMeshes[i];
        if (!kMesh.bCollision)
        {
            continue;
        }
        int aiChain[256];
        unsigned int uChain = 0;
        for (int b = kMesh.iBone; b >= 0 && (unsigned int)b < kModel.uBones && uChain < 256 && uChain <= kModel.uBones;
             b = kModel.pBones[b].iParent)
        {
            aiChain[uChain++] = b;
        }
        float afWorld[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
        while (uChain > 0)
        {
            const float* const m = kModel.pBones[aiChain[--uChain]].afMatrix;
            float afOut[12];
            for (int r = 0; r < 3; ++r)
            {
                for (int c = 0; c < 4; ++c)
                {
                    afOut[r * 4 + c] = afWorld[r * 4] * m[c] + afWorld[r * 4 + 1] * m[4 + c] + afWorld[r * 4 + 2] * m[8 + c] +
                                       (c == 3 ? afWorld[r * 4 + 3] : 0.0f);
                }
            }
            memcpy(afWorld, afOut, sizeof(afWorld));
        }
        for (int k = 0; k < 8; ++k)
        {
            const float fZ = afWorld[8] * kMesh.afBox[(k & 1) ? 3 : 0] + afWorld[9] * kMesh.afBox[(k & 2) ? 4 : 1] +
                             afWorld[10] * kMesh.afBox[(k & 4) ? 5 : 2] + afWorld[11];
            fMin = bAny && fMin < fZ ? fMin : fZ;
            fMax = bAny && fMax > fZ ? fMax : fZ;
            bAny = true;
        }
    }
    *pfOut = (fMax - fMin) * 0.5f;
    return bAny;
}
