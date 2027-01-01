#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <algorithm>

#include "GalacticParticles.h"
#include "GalacticCamera.h"
#include "GalacticMaterial.h"
#include "GalacticRoutes.h"
#include "GalacticScene.h"
#include "NetSetup.h"

#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocNumbers.h"
#include "EawFL/GalacticCorruption.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticPaths.h"
#include "EawFL/GalacticSim.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

using GalacticMaterial::PrimVertex;

const float kTau = 6.28318530717958647692f;
const unsigned int kParticleCap = 30000;
const float kSustainedShare = 0.85f;
const unsigned int kHeldLimit = 1500;
const unsigned int kThrottleHeld = 24;
const float kMaxStep = 0.25f;
const unsigned int kPoolLimit = 5003;
const unsigned int kMaxSystems = 512;
const unsigned int kMaxEmitters = 8;
const unsigned int kMaxBatches = 16;
const unsigned int kMaxPairs = 1024;
const unsigned int kChunk = 1024;
const unsigned int kLayers = 4;
const unsigned int kGlowLayer = 1;
const unsigned int kLineLayer = 2;
const unsigned int kPathLayer = 3;
const unsigned int kGlow = 0;
const unsigned int kLine = 1;
const unsigned int kDefs = 2;
const unsigned int kNoSystem = 0xFFFFFFFFu;
const unsigned int kFixedSeed = 0x2545F491u;
const float kaCorner[4][2] = { { -1.0f, -1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f }, { -1.0f, 1.0f } };
const unsigned int kauCornerOrder[6] = { 0, 1, 2, 0, 2, 3 };

struct Particle
{
    float fLife;
    float fAge;
    float afPos[3];
    float afVel[3];
    float afRadial[3];
    float fSize;
    float fAngle;
    bool bFlip;
    int aiColor[4];
};

struct Frame
{
    float afPos[3];
    float fScale;
    float fBright;
    float fEnergy;
    float afDir[3];
    float fRadius;
    float fLength;
    float fGrowth;
};

struct Batch
{
    RedTexture* pTexture;
    bool bAdditive;
    bool bNoDepth;
};

struct Def
{
    FocAlo::Model kAlo;
    bool bLoaded;
    bool bReady;
    unsigned int uLayer;
    char acModel[64];
    unsigned int auBatch[kMaxEmitters];
};

struct EmitterState
{
    unsigned int uEmitter;
    double dTime;
    double dNext;
    bool bFrozen;
    unsigned int uFirst;
    unsigned int uCap;
    unsigned int uCount;
};

struct System
{
    unsigned int uSerial;
    unsigned int uDef;
    Frame kFrame;
    EmitterState akEmitters[kMaxEmitters];
    unsigned int uEmitters;
    unsigned int uFirst;
    unsigned int uReserved;
};

struct Path
{
    unsigned int uA;
    unsigned int uB;
    unsigned int uOwner;
    float afA[3];
    float afB[3];
    unsigned int uColor;
    bool bWanted;
};

struct Funnel
{
    unsigned int uA;
    unsigned int uB;
    float fGrowth;
    unsigned int uSystem;
    bool bWanted;
};

const FocCampaign::Start* spStart;
Def sakDefs[kDefs];
Batch sakBatches[kLayers][kMaxBatches];
unsigned int sauBatches[kLayers];
System* spSystems;
unsigned int suSystems;
unsigned int suSerial;
Particle* spPool;
unsigned int suLive;
unsigned int* spuGlow;
Path* spPaths;
unsigned int suPaths;
Funnel* spFunnels;
unsigned int suFunnels;
PrimVertex* spVertices;
RedTexture* spPathTexture;
unsigned int suRandom;
float safBright[2];
float safScale[2];
float safEnergy[2];
float sfRadius;
float sfOffset;
float sfGrow;
float safPathColor[4];
float sfPathWidth;
float safPathOffset[3];
unsigned int sauCounts[3];
bool sbCounted;
bool sbPoolFull;
bool sbSystemsFull;
bool sbPairsFull;
bool sbBatchesFull;
bool sabDrawLogged[kLayers];

float Random()
{
    suRandom = suRandom * 1664525u + 1013904223u;
    return (float)(suRandom >> 8) * (1.0f / 16777216.0f);
}

float Length3(const float af[3])
{
    return sqrtf(af[0] * af[0] + af[1] * af[1] + af[2] * af[2]);
}

float Lerp(float fA, float fB, float fT)
{
    return fA + (fB - fA) * fT;
}

float SampleTrack(const float* afTable, float fK)
{
    const float x = fK * (float)(FocAlo::kTrackSamples - 1);
    const int i = (int)x;
    if (i < 1)
    {
        return afTable[0];
    }
    if (i >= (int)FocAlo::kTrackSamples - 1)
    {
        return afTable[FocAlo::kTrackSamples - 1];
    }
    return afTable[i] + (afTable[i + 1] - afTable[i]) * (x - (float)i);
}

void SampleGroup(const FocAlo::Group& g, float afOut[3])
{
    switch (g.uType)
    {
    case 1:
        for (int i = 0; i < 3; ++i)
        {
            afOut[i] = g.afMin[i] + Random() * (g.afMax[i] - g.afMin[i]);
        }
        break;
    case 2:
        for (int i = 0; i < 3; ++i)
        {
            afOut[i] = (Random() * 2.0f - 1.0f) * g.fCube;
        }
        break;
    case 3:
    {
        const float z = Random() * 2.0f - 1.0f;
        const float a = Random() * kTau;
        const float s = sqrtf(1.0f - z * z);
        const float fRad = g.bSphereEdge ? g.fSphereRadius : Random() * g.fSphereRadius;
        afOut[0] = cosf(a) * s * fRad;
        afOut[1] = sinf(a) * s * fRad;
        afOut[2] = z * fRad;
        break;
    }
    case 4:
    {
        const float a = Random() * kTau;
        const float fRad = g.bCylinderEdge ? g.fCylinderRadius : Random() * g.fCylinderRadius;
        afOut[0] = cosf(a) * fRad;
        afOut[1] = sinf(a) * fRad;
        afOut[2] = Random() * g.fCylinderHeight;
        break;
    }
    default:
        afOut[0] = g.afPoint[0];
        afOut[1] = g.afPoint[1];
        afOut[2] = g.afPoint[2];
    }
}

unsigned int PoolSize(const FocAlo::Emitter& e)
{
    const float fRate = (float)e.uPerSecond;
    const float fInterval = 1.0f / (std::max)(1e-6f, fRate);
    const double dSize = fInterval <= e.fLifetime ? ceil((double)fRate * (double)e.fLifetime) : (double)fRate;
    return dSize < (double)kPoolLimit ? (unsigned int)dSize : kPoolLimit;
}

const char* Unported(const FocAlo::Emitter& e)
{
    return e.bBurst                ? "bursts"
           : e.iTrail >= 0         ? "trails"
           : e.bWeather            ? "weather"
           : e.bStretch            ? "stretch"
           : e.fSkipTime > 0.0f    ? "skipTime"
           : e.bInherit            ? "inherit"
           : e.uEmitMode != 0      ? "mesh emission"
           : e.bObjectSpace        ? "objectSpace"
                                   : 0;
}

RedTexture* Texture(const char* pcFile)
{
    char acName[128];
    const int iLen = _snprintf(acName, sizeof(acName), "Data\\Art\\Textures\\%s", pcFile);
    if (iLen < 0 || (size_t)iLen >= sizeof(acName))
    {
        return 0;
    }
    RedTexture* const pTexture = GalacticMaterial::LoadTexture(acName);
    if (!pTexture)
    {
        LOG(LogEaw, Warning, "galactic particles: texture %s did not load, its particles are not drawn", acName);
    }
    return pTexture;
}

unsigned int BatchOf(unsigned int uLayer, RedTexture* pTexture, bool bAdditive, bool bNoDepth)
{
    for (unsigned int i = 0; i < sauBatches[uLayer]; ++i)
    {
        const Batch& b = sakBatches[uLayer][i];
        if (b.pTexture == pTexture && b.bAdditive == bAdditive && b.bNoDepth == bNoDepth)
        {
            return i;
        }
    }
    if (sauBatches[uLayer] == kMaxBatches)
    {
        if (!sbBatchesFull)
        {
            sbBatchesFull = true;
            LOG(LogEaw, Warning, "galactic particles: more than %u batches in layer %u, the rest are not drawn",
                kMaxBatches, uLayer);
        }
        return kMaxBatches;
    }
    const Batch kBatch = { pTexture, bAdditive, bNoDepth };
    sakBatches[uLayer][sauBatches[uLayer]] = kBatch;
    return sauBatches[uLayer]++;
}

bool LoadDef(const char* pcConstant, unsigned int uLayer, Def& d)
{
    memset(&d, 0, sizeof(d));
    d.uLayer = uLayer;
    char acType[64];
    FocNumbers::Trim(FocDatabase::Get(FocDatabase::TheConstants(), pcConstant), acType, sizeof(acType));
    const FocDatabase::Object uType =
        acType[0] ? FocDatabase::Find(FocDatabase::GameObjects, acType) : FocDatabase::kNone;
    FocNumbers::Trim(uType != FocDatabase::kNone ? FocDatabase::Get(uType, "Galactic_Model_Name") : 0, d.acModel,
                     sizeof(d.acModel));
    if (!d.acModel[0])
    {
        LOG(LogEaw, Warning, "galactic particles: %s names %s, which has no Galactic_Model_Name, not drawn",
            pcConstant, acType[0] ? acType : "nothing");
        return false;
    }
    char acKey[260];
    if (!FocAlo::Resolve(d.acModel, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &d.kAlo))
    {
        LOG(LogEaw, Warning, "galactic particles: %s %s did not load, not drawn", pcConstant, d.acModel);
        return false;
    }
    d.bLoaded = true;
    if (!d.kAlo.bParticle || !d.kAlo.uEmitters || d.kAlo.uEmitters > kMaxEmitters)
    {
        LOG(LogEaw, Warning, "galactic particles: %s has %u emitters (particle system %s, at most %u), not drawn",
            d.acModel, d.kAlo.uEmitters, d.kAlo.bParticle ? "yes" : "no", kMaxEmitters);
        return false;
    }
    for (unsigned int i = 0; i < d.kAlo.uEmitters; ++i)
    {
        const FocAlo::Emitter& e = d.kAlo.pEmitters[i];
        const char* const pcFeature = e.bHeat ? 0 : Unported(e);
        if (pcFeature)
        {
            LOG(LogEaw, Warning, "galactic particles: %s emitter %u uses %s, which is not ported, not drawn", d.acModel,
                i, pcFeature);
            return false;
        }
    }
    for (unsigned int i = 0; i < d.kAlo.uEmitters; ++i)
    {
        const FocAlo::Emitter& e = d.kAlo.pEmitters[i];
        if (e.bHeat)
        {
            d.auBatch[i] = kMaxBatches;
            continue;
        }
        char acTexture[96];
        FocAlo::Copy(e.kTexture, acTexture, sizeof(acTexture));
        d.auBatch[i] = BatchOf(uLayer, Texture(acTexture), e.uBlend == 1 || e.uBlend == 4, e.bNoDepth);
        LOG(LogEaw, Inform,
            "galactic particles: %s emitter %u blend %u %s%s, %u/s life %g, position group %u, velocity group %u, "
            "pool %u, grid %u, max speed %g",
            d.acModel, i, e.uBlend, e.uBlend == 1 || e.uBlend == 4 ? "additive" : "alpha",
            e.bNoDepth ? " no depth" : "", e.uPerSecond, e.fLifetime, e.kPosition.uType, e.kVelocity.uType,
            PoolSize(e), e.uGrid, e.fMaxSpeed);
    }
    d.bReady = true;
    return true;
}

System* FindSystem(unsigned int uSerial)
{
    for (unsigned int i = 0; uSerial != kNoSystem && i < suSystems; ++i)
    {
        if (spSystems[i].uSerial == uSerial)
        {
            return &spSystems[i];
        }
    }
    return 0;
}

bool Reserve(unsigned int uNeed, unsigned int* puFirst)
{
    unsigned int uAt = 0;
    for (bool bMoved = true; bMoved;)
    {
        bMoved = false;
        for (unsigned int i = 0; i < suSystems; ++i)
        {
            const System& s = spSystems[i];
            if (uAt < s.uFirst + s.uReserved && s.uFirst < uAt + uNeed)
            {
                uAt = s.uFirst + s.uReserved;
                bMoved = true;
            }
        }
    }
    *puFirst = uAt;
    return uAt + uNeed <= kParticleCap;
}

unsigned int StartSystem(unsigned int uDef, const Frame& kFrame)
{
    const Def& d = sakDefs[uDef];
    if (!d.bReady)
    {
        return kNoSystem;
    }
    if (suSystems == kMaxSystems)
    {
        if (!sbSystemsFull)
        {
            sbSystemsFull = true;
            LOG(LogEaw, Warning, "galactic particles: %u systems running, %s refused", kMaxSystems, d.acModel);
        }
        return kNoSystem;
    }
    System& s = spSystems[suSystems];
    memset(&s, 0, sizeof(s));
    s.uDef = uDef;
    s.kFrame = kFrame;
    for (unsigned int i = 0; i < d.kAlo.uEmitters; ++i)
    {
        const FocAlo::Emitter& e = d.kAlo.pEmitters[i];
        if (e.bHeat)
        {
            continue;
        }
        EmitterState& m = s.akEmitters[s.uEmitters++];
        m.uEmitter = i;
        m.dNext = e.fDelay;
        m.uCap = PoolSize(e) + 1;
        s.uReserved += m.uCap;
    }
    if (!Reserve(s.uReserved, &s.uFirst))
    {
        if (!sbPoolFull)
        {
            sbPoolFull = true;
            LOG(LogEaw, Warning, "galactic particles: pool of %u full, %s needing %u refused", kParticleCap, d.acModel,
                s.uReserved);
        }
        return kNoSystem;
    }
    unsigned int uAt = s.uFirst;
    for (unsigned int i = 0; i < s.uEmitters; ++i)
    {
        s.akEmitters[i].uFirst = uAt;
        uAt += s.akEmitters[i].uCap;
    }
    s.uSerial = ++suSerial;
    ++suSystems;
    return s.uSerial;
}

void RemoveAt(unsigned int uIndex)
{
    const System& s = spSystems[uIndex];
    for (unsigned int i = 0; i < s.uEmitters; ++i)
    {
        suLive -= s.akEmitters[i].uCount;
    }
    memmove(&spSystems[uIndex], &spSystems[uIndex + 1], (suSystems - uIndex - 1) * sizeof(System));
    --suSystems;
}

void Kill(unsigned int uSerial)
{
    for (unsigned int i = 0; uSerial != kNoSystem && i < suSystems; ++i)
    {
        if (spSystems[i].uSerial == uSerial)
        {
            RemoveAt(i);
            return;
        }
    }
}

void Reap(EmitterState& m, float fDt)
{
    unsigned int n = 0;
    for (unsigned int i = 0; i < m.uCount; ++i)
    {
        const Particle& p = spPool[m.uFirst + i];
        if (p.fAge + fDt >= p.fLife)
        {
            --suLive;
            continue;
        }
        spPool[m.uFirst + n++] = p;
    }
    m.uCount = n;
}

bool Spawn(System& s, EmitterState& m, float fAge, float fDt)
{
    const Def& d = sakDefs[s.uDef];
    const FocAlo::Emitter& e = d.kAlo.pEmitters[m.uEmitter];
    const Frame& f = s.kFrame;
    const float sc = f.fScale;
    const bool bShort = e.bShortEffect;
    const float fBudget = bShort ? (float)kParticleCap : (float)kParticleCap * kSustainedShare;
    const float fTotal = (float)suLive;
    if (m.uCount > kHeldLimit || fTotal > fBudget ||
        (!bShort && m.uCount >= kThrottleHeld && fTotal > fBudget * 0.75f &&
         Random() * fBudget * 0.25f < fTotal - fBudget * 0.75f))
    {
        return true;
    }
    if (m.uCount == m.uCap)
    {
        Reap(m, fDt);
        if (m.uCount == m.uCap)
        {
            if (!sbPoolFull)
            {
                sbPoolFull = true;
                LOG(LogEaw, Warning, "galactic particles: %s emitter %u holds its pool of %u, a particle is refused",
                    d.acModel, m.uEmitter, m.uCap);
            }
            return false;
        }
    }
    float afL[3];
    float afV[3];
    float afR[3] = { 0.0f, 0.0f, 0.0f };
    if (f.fLength > 0.0f)
    {
        const float u2 = Random();
        const float u3 = Random();
        const float a = Random() * kTau;
        float t = u2 * f.fGrowth / 2.0f;
        if (u3 < 0.5f)
        {
            t = 1.0f - t;
        }
        const float z = t * f.fLength;
        const float fPinch = 1.0f - 2.0f * t;
        const float r = fPinch * fPinch * f.fRadius * (e.kPosition.bCylinderEdge ? 1.0f : Random());
        const float ca = cosf(a) * r;
        const float sa = sinf(a) * r;
        const float dx = f.afDir[0];
        const float dy = f.afDir[1];
        const float dz = f.afDir[2];
        float hl = sqrtf(dx * dx + dy * dy);
        if (!(hl != 0.0f))
        {
            hl = 1.0f;
        }
        const float bx = hl > 1e-6f ? -dy / hl : 1.0f;
        const float by = hl > 1e-6f ? dx / hl : 0.0f;
        const float cx = -dz * by;
        const float cy = dz * bx;
        const float cz = dx * by - dy * bx;
        afL[0] = bx * ca + cx * sa + dx * z;
        afL[1] = by * ca + cy * sa + dy * z;
        afL[2] = cz * sa + dz * z;
        SampleGroup(e.kVelocity, afV);
        const float ol = Length3(afL);
        if (e.fRadialSpeed != 0.0f && ol > 1e-4f)
        {
            const float k = e.fRadialSpeed / ol;
            for (int i = 0; i < 3; ++i)
            {
                afR[i] = afL[i] * k;
            }
        }
    }
    else
    {
        SampleGroup(e.kPosition, afL);
        for (int i = 0; i < 3; ++i)
        {
            afL[i] *= sc;
        }
        SampleGroup(e.kVelocity, afV);
        for (int i = 0; i < 3; ++i)
        {
            afV[i] *= sc;
        }
        const float ol = Length3(afL);
        if (e.fRadialSpeed != 0.0f && ol > 1e-4f)
        {
            const float k = e.fRadialSpeed * sc / ol;
            for (int i = 0; i < 3; ++i)
            {
                afR[i] = afL[i] * k;
            }
        }
    }
    Particle& p = spPool[m.uFirst + m.uCount++];
    ++suLive;
    p.fLife = e.fLifetime * (1.0f - Random() * e.fRandLife);
    p.fAge = fAge;
    for (int i = 0; i < 3; ++i)
    {
        p.afPos[i] = f.afPos[i] + afL[i];
        p.afVel[i] = afV[i];
        p.afRadial[i] = afR[i];
    }
    p.fSize = 1.0f + (Random() * 2.0f - 1.0f) * e.fRandScale;
    p.fAngle = 0.0f;
    p.bFlip = e.bRandRotDir && Random() < 0.5f;
    p.aiColor[0] = (int)(Random() * e.afRandColor[0] * 100.0f);
    p.aiColor[3] = -(int)(Random() * e.afRandColor[3] * 100.0f);
    p.aiColor[1] = e.bGreyRand ? p.aiColor[0] : (int)(Random() * e.afRandColor[1] * 100.0f);
    p.aiColor[2] = e.bGreyRand ? p.aiColor[0] : (int)(Random() * e.afRandColor[2] * 100.0f);
    if (e.bStaticRot)
    {
        p.fAngle = e.aafTracks[6][0] * kTau * (1.0f + (Random() * 2.0f - 1.0f) * e.fRandRot);
    }
    return true;
}

void StepEmitter(System& s, EmitterState& m, float fDt)
{
    const FocAlo::Emitter& e = sakDefs[s.uDef].kAlo.pEmitters[m.uEmitter];
    const Frame& f = s.kFrame;
    if (m.bFrozen)
    {
        return;
    }
    if (e.fFreezeTime > 0.0f && m.dTime + fDt > e.fFreezeTime)
    {
        m.bFrozen = true;
    }
    m.dTime += fDt;
    if (!e.bSlave)
    {
        bool bRoom = true;
        for (unsigned int i = 0; bRoom && i < m.uCap && m.dTime + 1e-4 >= m.dNext; ++i)
        {
            const float fAge = (float)((std::min)(m.dTime - m.dNext, (double)e.fLifetime * 0.9) - fDt);
            bRoom = Spawn(s, m, fAge, fDt);
            m.dNext += e.fInterval;
        }
        const double dLate = m.dTime + 1e-4 - m.dNext;
        if (dLate >= 0.0)
        {
            m.dNext += (floor(dLate / e.fInterval) + 1.0) * e.fInterval;
        }
    }
    const float afAccel[3] = { e.afAccel[0], e.afAccel[1], e.afAccel[2] - e.fGravity };
    unsigned int n = 0;
    for (unsigned int i = 0; i < m.uCount; ++i)
    {
        Particle p = spPool[m.uFirst + i];
        p.fAge += fDt;
        if (p.fAge >= p.fLife)
        {
            --suLive;
            continue;
        }
        for (int k = 0; k < 3; ++k)
        {
            p.afVel[k] += afAccel[k] * fDt;
        }
        if (e.fRadialAccel != 0.0f)
        {
            const float afO[3] = { p.afPos[0] - f.afPos[0], p.afPos[1] - f.afPos[1], p.afPos[2] - f.afPos[2] };
            const float l = Length3(afO);
            if (l > 1e-3f)
            {
                const float k = e.fRadialAccel * fDt / l;
                for (int c = 0; c < 3; ++c)
                {
                    p.afVel[c] += afO[c] * k;
                }
            }
        }
        for (int k = 0; k < 3; ++k)
        {
            p.afPos[k] += (p.afVel[k] + p.afRadial[k]) * fDt;
        }
        if (!e.bStaticRot)
        {
            const float rs = SampleTrack(e.aafTracks[6], p.fAge / p.fLife);
            if (rs != 0.0f)
            {
                p.fAngle += rs * kTau * fDt * (1.0f + (Random() * 2.0f - 1.0f) * e.fRandRot);
            }
        }
        spPool[m.uFirst + n++] = p;
    }
    m.uCount = n;
}

bool StepSystem(System& s, float fDt)
{
    const Def& d = sakDefs[s.uDef];
    unsigned int uLive = 0;
    bool bPending = false;
    for (unsigned int i = 0; i < s.uEmitters; ++i)
    {
        StepEmitter(s, s.akEmitters[i], fDt);
        uLive += s.akEmitters[i].uCount;
        bPending = bPending || !d.kAlo.pEmitters[s.akEmitters[i].uEmitter].bSlave;
    }
    return uLive != 0 || bPending;
}

void ReadList(const char* pcTag, float af[2])
{
    float afRead[2] = { 1.0f, 1.0f };
    const unsigned int uCount = FocDatabase::GetFloatList(FocDatabase::TheConstants(), pcTag, afRead, 2);
    af[0] = uCount ? afRead[0] : 1.0f;
    af[1] = uCount > 1 ? afRead[1] : af[0];
}

float Pick(const float af[2], int iType)
{
    return af[iType == GalacticCorruption::kNone ? 0 : 1];
}

const float* PlanetPos(unsigned int uPlanet)
{
    return spStart->akPlanets[uPlanet].afPos;
}

bool Active(unsigned int uPlanet)
{
    return !spStart->akPlanets[uPlanet].bBackground && GalacticFog::Discovered(uPlanet, GalacticSim::Local()) &&
           (GalacticCorruption::Current(uPlanet) != GalacticCorruption::kNone ||
            GalacticCorruption::Transitioning(uPlanet));
}

void GlowFrame(unsigned int uPlanet, Frame* pFrame)
{
    const int iNow = GalacticCorruption::Current(uPlanet);
    const int iTarget = GalacticCorruption::Transitioning(uPlanet) ? GalacticCorruption::Target(uPlanet) : iNow;
    const float t = GalacticCorruption::Progress(uPlanet);
    memset(pFrame, 0, sizeof(*pFrame));
    memcpy(pFrame->afPos, PlanetPos(uPlanet), sizeof(pFrame->afPos));
    pFrame->fBright = Lerp(Pick(safBright, iNow), Pick(safBright, iTarget), t);
    pFrame->fScale = Lerp(Pick(safScale, iNow), Pick(safScale, iTarget), t);
    pFrame->fEnergy = Lerp(Pick(safEnergy, iNow), Pick(safEnergy, iTarget), t);
}

void UpdateGlows()
{
    for (unsigned int u = 0; u < spStart->uPlanets; ++u)
    {
        if (spStart->akPlanets[u].bBackground)
        {
            continue;
        }
        System* const pHave = FindSystem(spuGlow[u]);
        if (!Active(u))
        {
            if (pHave)
            {
                Kill(spuGlow[u]);
            }
            spuGlow[u] = kNoSystem;
            continue;
        }
        if (pHave)
        {
            GlowFrame(u, &pHave->kFrame);
            continue;
        }
        Frame kFrame;
        GlowFrame(u, &kFrame);
        spuGlow[u] = StartSystem(kGlow, kFrame);
    }
}

unsigned int PathColor(const Path& kPath)
{
    const unsigned int u = kPath.uOwner;
    const GalacticCorruption::Site* const pSite = GalacticCorruption::SiteOf(u);
    const int iNow = GalacticCorruption::Current(u);
    float fFade = 1.0f;
    if (pSite && pSite->bIncreasing && iNow == GalacticCorruption::kNone)
    {
        fFade = GalacticCorruption::Progress(u);
    }
    else if (pSite && pSite->bDecreasing && iNow != GalacticCorruption::kNone)
    {
        fFade = 1.0f - GalacticCorruption::Progress(u);
    }
    return GalacticMaterial::Color(safPathColor[0] / 255.0f * fFade, safPathColor[1] / 255.0f * fFade,
                                   safPathColor[2] / 255.0f * fFade, 1.0f);
}

void WantPath(unsigned int uA, unsigned int uB)
{
    for (unsigned int i = 0; i < suPaths; ++i)
    {
        Path& kPath = spPaths[i];
        if (kPath.uA == uA && kPath.uB == uB)
        {
            kPath.bWanted = true;
            kPath.uColor = PathColor(kPath);
            return;
        }
    }
    if (suPaths == kMaxPairs)
    {
        if (!sbPairsFull)
        {
            sbPairsFull = true;
            LOG(LogEaw, Warning, "galactic particles: %u corruption paths, the rest are not drawn", kMaxPairs);
        }
        return;
    }
    Path& kPath = spPaths[suPaths++];
    kPath.uA = uA;
    kPath.uB = uB;
    kPath.uOwner = GalacticCorruption::Transitioning(uA) ? uA : GalacticCorruption::Transitioning(uB) ? uB : uA;
    for (int k = 0; k < 3; ++k)
    {
        kPath.afA[k] = PlanetPos(uA)[k] + safPathOffset[k];
        kPath.afB[k] = PlanetPos(uB)[k] + safPathOffset[k];
    }
    kPath.bWanted = true;
    kPath.uColor = PathColor(kPath);
}

Funnel* FindFunnel(unsigned int uA, unsigned int uB)
{
    for (unsigned int i = 0; i < suFunnels; ++i)
    {
        if (spFunnels[i].uA == uA && spFunnels[i].uB == uB)
        {
            return &spFunnels[i];
        }
    }
    return 0;
}

void WantFunnel(unsigned int uA, unsigned int uB, float fDt)
{
    Funnel* pFunnel = FindFunnel(uA, uB);
    if (!pFunnel)
    {
        if (suFunnels == kMaxPairs)
        {
            if (!sbPairsFull)
            {
                sbPairsFull = true;
                LOG(LogEaw, Warning, "galactic particles: %u corruption funnels, the rest are not drawn", kMaxPairs);
            }
            return;
        }
        pFunnel = &spFunnels[suFunnels++];
        pFunnel->uA = uA;
        pFunnel->uB = uB;
        pFunnel->fGrowth = 0.0f;
        pFunnel->uSystem = kNoSystem;
    }
    pFunnel->bWanted = true;
    pFunnel->fGrowth = (std::min)(1.0f, pFunnel->fGrowth + fDt / (std::max)(0.001f, sfGrow));
    System* const pSystem = FindSystem(pFunnel->uSystem);
    if (pSystem)
    {
        pSystem->kFrame.fGrowth = pFunnel->fGrowth;
        return;
    }
    const float* const afA = PlanetPos(uA);
    const float* const afB = PlanetPos(uB);
    const float afD[3] = { afB[0] - afA[0], afB[1] - afA[1], afB[2] - afA[2] };
    float fDist = Length3(afD);
    if (!(fDist != 0.0f))
    {
        fDist = 1.0f;
    }
    Frame kFrame;
    memset(&kFrame, 0, sizeof(kFrame));
    for (int k = 0; k < 3; ++k)
    {
        kFrame.afDir[k] = afD[k] / fDist;
        kFrame.afPos[k] = afA[k] + kFrame.afDir[k] * sfOffset;
    }
    kFrame.fScale = 1.0f;
    kFrame.fBright = 1.0f;
    kFrame.fEnergy = 1.0f;
    kFrame.fRadius = sfRadius;
    kFrame.fLength = (std::max)(0.0f, fDist - 2.0f * sfOffset);
    kFrame.fGrowth = pFunnel->fGrowth;
    pFunnel->uSystem = StartSystem(kLine, kFrame);
}

void UpdateLanes(float fDt)
{
    for (unsigned int i = 0; i < suPaths; ++i)
    {
        spPaths[i].bWanted = false;
    }
    for (unsigned int i = 0; i < suFunnels; ++i)
    {
        spFunnels[i].bWanted = false;
    }
    for (unsigned int a = 0; a < spStart->uPlanets; ++a)
    {
        if (!Active(a))
        {
            continue;
        }
        const GalacticPaths::Link* pLinks = 0;
        const unsigned int uLinks = GalacticPaths::Links(a, &pLinks);
        for (unsigned int l = 0; l < uLinks; ++l)
        {
            const unsigned int b = pLinks[l].uTo;
            if (b < a || b >= spStart->uPlanets || !Active(b))
            {
                continue;
            }
            WantPath(a, b);
            if (GalacticCorruption::Current(a) != GalacticCorruption::kNone &&
                GalacticCorruption::Current(b) != GalacticCorruption::kNone &&
                (FindFunnel(a, b) ||
                 (!GalacticCorruption::Transitioning(a) && !GalacticCorruption::Transitioning(b))))
            {
                WantFunnel(a, b, fDt);
            }
        }
    }
    unsigned int n = 0;
    for (unsigned int i = 0; i < suFunnels; ++i)
    {
        if (!spFunnels[i].bWanted)
        {
            Kill(spFunnels[i].uSystem);
            continue;
        }
        spFunnels[n++] = spFunnels[i];
    }
    suFunnels = n;
    n = 0;
    for (unsigned int i = 0; i < suPaths; ++i)
    {
        if (spPaths[i].bWanted)
        {
            spPaths[n++] = spPaths[i];
        }
    }
    suPaths = n;
}

void LogCounts()
{
    unsigned int auCounts[3] = { 0, suPaths, 0 };
    for (unsigned int u = 0; u < spStart->uPlanets; ++u)
    {
        auCounts[0] += FindSystem(spuGlow[u]) ? 1 : 0;
    }
    for (unsigned int i = 0; i < suFunnels; ++i)
    {
        auCounts[2] += FindSystem(spFunnels[i].uSystem) ? 1 : 0;
    }
    if (sbCounted && memcmp(auCounts, sauCounts, sizeof(auCounts)) == 0)
    {
        return;
    }
    sbCounted = true;
    memcpy(sauCounts, auCounts, sizeof(sauCounts));
    LOG(LogEaw, Inform, "corrupt: draw glows %u paths %u funnels %u", auCounts[0], auCounts[1], auCounts[2]);
}

void CameraAxes(float afSide[3], float afUp[3])
{
    float afTarget[3];
    float fPitch = 0.0f;
    float fPullback = 0.0f;
    float afEye[3];
    GalacticCamera::GetPose(afTarget, &fPitch, &fPullback);
    GalacticCamera::Eye(afEye);
    float afForward[3] = { afTarget[0] - afEye[0], afTarget[1] - afEye[1], afTarget[2] - afEye[2] };
    GalacticMath::Normalize(afForward);
    afSide[0] = afForward[1];
    afSide[1] = -afForward[0];
    afSide[2] = 0.0f;
    GalacticMath::Normalize(afSide);
    afUp[0] = afSide[1] * afForward[2] - afSide[2] * afForward[1];
    afUp[1] = afSide[2] * afForward[0] - afSide[0] * afForward[2];
    afUp[2] = afSide[0] * afForward[1] - afSide[1] * afForward[0];
}

float Channel(float fValue)
{
    return fValue < 0.0f ? 0.0f : fValue > 255.0f ? 1.0f : fValue / 255.0f;
}

void PutParticle(const FocAlo::Emitter& e, const Frame& f, const Particle& p, const float afSide[3],
                 const float afUp[3], PrimVertex* pOut)
{
    const float (*T)[FocAlo::kTrackSamples] = e.aafTracks;
    const float k = p.fAge / p.fLife;
    const int iIndex = (int)SampleTrack(T[5], k);
    const int iGrid = (int)e.uGrid;
    const float fCell = 1.0f / (float)iGrid;
    const float fCol = (float)(iIndex % iGrid);
    const float fRow = (float)((iIndex / iGrid) % iGrid);
    const float fHalf = 0.5f * SampleTrack(T[4], k) * p.fSize * f.fScale;
    const float fLit = f.fBright;
    const unsigned int uColor = GalacticMaterial::Color(
        Channel(SampleTrack(T[0], k) + (float)p.aiColor[0]) * fLit,
        Channel(SampleTrack(T[1], k) + (float)p.aiColor[1]) * fLit,
        Channel(SampleTrack(T[2], k) + (float)p.aiColor[2]) * fLit,
        Channel(SampleTrack(T[3], k) + (float)p.aiColor[3]) * fLit);
    const float fAngle = p.bFlip ? -p.fAngle : p.fAngle;
    const float c = cosf(fAngle);
    const float s = sinf(fAngle);
    for (unsigned int v = 0; v < 6; ++v)
    {
        const unsigned int q = kauCornerOrder[v];
        const float px = kaCorner[q][0];
        const float py = kaCorner[q][1];
        const float ox = (px * c - py * s) * fHalf;
        const float oy = (px * s + py * c) * fHalf;
        for (int i = 0; i < 3; ++i)
        {
            pOut[v].afPos[i] = p.afPos[i] + afSide[i] * ox + afUp[i] * oy;
        }
        pOut[v].uColor = uColor;
        pOut[v].afUv[0] = (fCol + px * 0.5f + 0.5f) * fCell;
        pOut[v].afUv[1] = (fRow + 0.5f - py * 0.5f) * fCell;
    }
}

void DrawBatch(unsigned int uDef, unsigned int uBatch, const Batch& b, const GalacticMath::Matrix& kVp,
               const float afSide[3], const float afUp[3], unsigned int* puDrawn)
{
    const Def& d = sakDefs[uDef];
    unsigned int uQuads = 0;
    for (unsigned int i = 0; i < suSystems; ++i)
    {
        const System& s = spSystems[i];
        if (s.uDef != uDef)
        {
            continue;
        }
        for (unsigned int m = 0; m < s.uEmitters; ++m)
        {
            const EmitterState& kState = s.akEmitters[m];
            if (d.auBatch[kState.uEmitter] != uBatch)
            {
                continue;
            }
            const FocAlo::Emitter& e = d.kAlo.pEmitters[kState.uEmitter];
            for (unsigned int p = 0; p < kState.uCount; ++p)
            {
                if (uQuads == kChunk)
                {
                    GalacticMaterial::DrawPrims(b.bAdditive, !b.bNoDepth, GalacticMaterial::PrimLinear, kVp,
                                                b.pTexture, spVertices, uQuads * 2);
                    uQuads = 0;
                }
                PutParticle(e, s.kFrame, spPool[kState.uFirst + p], afSide, afUp, spVertices + uQuads * 6);
                ++uQuads;
                ++*puDrawn;
            }
        }
    }
    GalacticMaterial::DrawPrims(b.bAdditive, !b.bNoDepth, GalacticMaterial::PrimLinear, kVp, b.pTexture, spVertices,
                                uQuads * 2);
}

void DrawPaths(const GalacticMath::Matrix& kVp)
{
    unsigned int uQuads = 0;
    for (unsigned int i = 0; i < suPaths; ++i)
    {
        if (uQuads == kChunk)
        {
            GalacticMaterial::DrawPrims(true, true, GalacticMaterial::PrimAnisotropic, kVp, spPathTexture, spVertices,
                                        uQuads * 2);
            uQuads = 0;
        }
        GalacticRoutes::Segment(spPaths[i].afA, spPaths[i].afB, sfPathWidth, spPaths[i].uColor,
                                spVertices + uQuads * 6);
        ++uQuads;
    }
    GalacticMaterial::DrawPrims(true, true, GalacticMaterial::PrimAnisotropic, kVp, spPathTexture, spVertices,
                                uQuads * 2);
    if (suPaths && !sabDrawLogged[kPathLayer])
    {
        sabDrawLogged[kPathLayer] = true;
        LOG(LogEaw, Inform, "galactic particles: first corruption path draw, %u paths, texture %s", suPaths,
            spPathTexture ? "loaded" : "missing");
    }
}

}

bool GalacticParticles::Begin(const FocCampaign::Start& kStart)
{
    End();
    spStart = &kStart;
    suRandom = g_fFixedRate > 0.0f ? kFixedSeed : (unsigned int)time(0);
    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    ReadList("Particle_Brightness_Per_Corruption_Level", safBright);
    ReadList("Particle_Scale_Per_Corruption_Level", safScale);
    ReadList("Particle_Energy_Per_Corruption_Level", safEnergy);
    sfRadius = FocDatabase::GetFloat(uConstants, "Corruption_Line_Radius", 12.5f);
    sfOffset = FocDatabase::GetFloat(uConstants, "Corruption_Line_Start_End_Offset", 18.0f);
    sfGrow = FocDatabase::GetFloat(uConstants, "Corruption_Line_Grow_Seconds", 7.0f);
    const float afColor[4] = { 36.0f, 36.0f, 0.0f, 255.0f };
    memcpy(safPathColor, afColor, sizeof(safPathColor));
    FocDatabase::GetFloatList(uConstants, "Corruption_Path_Color", safPathColor, 4);
    sfPathWidth = FocDatabase::GetFloat(uConstants, "Corruption_Path_Width", 16.0f);
    memset(safPathOffset, 0, sizeof(safPathOffset));
    FocDatabase::GetFloatList(uConstants, "Corruption_Path_Offset", safPathOffset, 3);
    char acBand[64];
    FocNumbers::Trim(FocDatabase::Get(uConstants, "Fleet_Hyperspace_Band_Texture_Name"), acBand, sizeof(acBand));
    spPathTexture = Texture(acBand[0] ? acBand : "w_galaxy_line.tga");
    LoadDef("Corruption_Particle_Name", kGlowLayer, sakDefs[kGlow]);
    LoadDef("Corruption_Particle_Line_Name", kLineLayer, sakDefs[kLine]);
    spSystems = new System[kMaxSystems];
    spPool = new Particle[kParticleCap];
    spuGlow = new unsigned int[kStart.uPlanets ? kStart.uPlanets : 1];
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        spuGlow[i] = kNoSystem;
    }
    spPaths = new Path[kMaxPairs];
    spFunnels = new Funnel[kMaxPairs];
    spVertices = new PrimVertex[kChunk * 6];
    LOG(LogEaw, Inform,
        "galactic particles: glow %s %s, line %s %s, brightness %g %g, scale %g %g, energy %g %g, line radius %g "
        "offset %g grow %g, path %g %g %g width %g, pool %u, seed %s",
        sakDefs[kGlow].acModel, sakDefs[kGlow].bReady ? "ready" : "not drawn", sakDefs[kLine].acModel,
        sakDefs[kLine].bReady ? "ready" : "not drawn", safBright[0], safBright[1], safScale[0], safScale[1],
        safEnergy[0], safEnergy[1], sfRadius, sfOffset, sfGrow, safPathColor[0], safPathColor[1], safPathColor[2],
        sfPathWidth, kParticleCap, g_fFixedRate > 0.0f ? "fixed" : "clock");
    return true;
}

void GalacticParticles::End()
{
    for (unsigned int i = 0; i < kDefs; ++i)
    {
        if (sakDefs[i].bLoaded)
        {
            FocAlo::Free(&sakDefs[i].kAlo);
        }
    }
    memset(sakDefs, 0, sizeof(sakDefs));
    delete[] spSystems;
    delete[] spPool;
    delete[] spuGlow;
    delete[] spPaths;
    delete[] spFunnels;
    delete[] spVertices;
    spSystems = 0;
    spPool = 0;
    spuGlow = 0;
    spPaths = 0;
    spFunnels = 0;
    spVertices = 0;
    spStart = 0;
    spPathTexture = 0;
    suSystems = suSerial = suLive = suPaths = suFunnels = 0;
    memset(sauBatches, 0, sizeof(sauBatches));
    sbCounted = sbPoolFull = sbSystemsFull = sbPairsFull = sbBatchesFull = false;
    memset(sabDrawLogged, 0, sizeof(sabDrawLogged));
}

void GalacticParticles::Update(float fGameSeconds, bool bPaused)
{
    if (!spStart || !spSystems || !GalacticSim::Running())
    {
        return;
    }
    const float fDt = bPaused || !(fGameSeconds > 0.0f) ? 0.0f : (std::min)(kMaxStep, fGameSeconds);
    UpdateGlows();
    UpdateLanes(fDt);
    LogCounts();
    if (!(fDt > 0.0f))
    {
        return;
    }
    for (unsigned int uDef = 0; uDef < kDefs; ++uDef)
    {
        for (unsigned int i = 0; i < suSystems;)
        {
            if (spSystems[i].uDef == uDef && !StepSystem(spSystems[i], fDt))
            {
                RemoveAt(i);
                continue;
            }
            ++i;
        }
    }
}

void GalacticParticles::Draw(unsigned int uLayer)
{
    if (!spStart || !spSystems || uLayer >= kLayers)
    {
        return;
    }
    const GalacticMath::Matrix& kVp = GalacticScene::ViewProjection();
    if (uLayer == kPathLayer)
    {
        DrawPaths(kVp);
        return;
    }
    float afSide[3];
    float afUp[3];
    CameraAxes(afSide, afUp);
    unsigned int uDrawn = 0;
    for (unsigned int uDef = 0; uDef < kDefs; ++uDef)
    {
        if (sakDefs[uDef].uLayer != uLayer || !sakDefs[uDef].bReady)
        {
            continue;
        }
        for (unsigned int uPass = 0; uPass < 2; ++uPass)
        {
            for (unsigned int b = 0; b < sauBatches[uLayer]; ++b)
            {
                const Batch& kBatch = sakBatches[uLayer][b];
                if (kBatch.bAdditive == (uPass != 0))
                {
                    DrawBatch(uDef, b, kBatch, kVp, afSide, afUp, &uDrawn);
                }
            }
        }
    }
    if (uDrawn && !sabDrawLogged[uLayer])
    {
        sabDrawLogged[uLayer] = true;
        LOG(LogEaw, Inform, "galactic particles: first draw in layer %u, %u particles, %u batches, %u live", uLayer,
            uDrawn, sauBatches[uLayer], suLive);
    }
}

unsigned int GalacticParticles::Live()
{
    return suLive;
}
