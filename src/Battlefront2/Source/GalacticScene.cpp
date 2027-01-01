#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "GalacticScene.h"

#include "GalacticCamera.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticParticles.h"
#include "GalacticRoutes.h"

#include "EawFL/FocAla.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticClock.h"
#include "EawFL/GalacticFog.h"
#include "EawFL/GalacticSim.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
#include "RedEngineFL/Graphics/PC/pcRedTexture.h"
#include "RedEngineFL/Graphics/RedColor.h"
#include "RedEngineFL/Util/RedLog.h"

namespace
{

using GalacticMath::Matrix;

const float kPi = 3.14159265358979f;
const float kClockWrap = 28800.0f;
const unsigned int kLayers = 4;
const unsigned int kMainLayer = 3;
const unsigned int kAltStates = 3;
const unsigned int kExtraModels = 16;
const char kSelectionModel[] = "w_planet_select_neutral.alo";
const float kPlanetRadius = 4.92f;
const float kOverviewLight = 0.5f;

struct Bone
{
    Matrix kRest;
    int iParent;
    bool bVisible;
    float afPos[3];
    float afQuat[4];
    float afScale[3];
};

struct Mesh
{
    int iBone;
    int iAlt;
    bool bHidden;
    unsigned int uFirst;
    unsigned int uCount;
};

struct Model
{
    char acName[128];
    bool bLoaded;
    Bone* pBones;
    unsigned int uBones;
    Mesh* pMeshes;
    unsigned int uMeshes;
    GalacticMaterial::Sub* pSubs;
    unsigned int uSubs;
    float afHalf[3];
    float afBoxMin[3];
    float afBoxMax[3];
    bool abAlt[kAltStates];
    int iStationBone;
    bool bIdle;
    FocAla::Anim kIdle;
    int* aiTrackBones;
};

struct Instance
{
    int iPlanet;
    Model* pModel;
    unsigned int uLayer;
    Matrix kRoot;
    float fRadius;
    bool bFadeExcluded;
    bool bBackground;
    bool bDiscovered;
    bool bOwnerKnown;
    int iApparentOwner;
    bool bModelLogged;
    bool bMarker;
    bool bDestroyed;
    bool bAnimate;
    float fRate;
    float fTime;
    Matrix* pBoneWorld;
    bool* pbBoneVisible;
    unsigned char* pucDone;
};

struct Transparent
{
    float fDepth;
    unsigned int uOrder;
    const GalacticMaterial::Sub* pSub;
    const Matrix* pWorld;
    float fFade;
};

const unsigned int kMaxSkinBones = GalacticScene::kSkinBones;
Bone sakSkinRest[kMaxSkinBones];
Bone sakSkinPose[kMaxSkinBones];
Matrix sakSkinRestWorld[kMaxSkinBones];
Matrix sakSkinPoseWorld[kMaxSkinBones];

Model* spModels;
unsigned int suModels;
unsigned int suModelCap;
Instance* spExtra;
unsigned int suExtra;
unsigned int suScratch;
Instance* spInstances;
unsigned int suInstances;
Transparent* spTransparent;
unsigned int suTransparentCap;
Bone* spScratch;
GalacticMaterial::Frame skFrame;
float sfClock;
unsigned int suParticleFrame;
int siSelected = -1;
int siMarker = -1;
const FocCampaign::Start* spStart;
GalacticScene::Stats skStats;
bool sbBuilt;
bool sbLogged;
bool sbSynced;
float safLightOut[3];
float safLightIn[3];
float sfLightLevel;
float sfLightBlend = -1.0f;

struct Station
{
    int iPlanet;
    int iModel;
    char acType[64];
    Matrix kAt;
    bool bShown;
    bool bAlt1;
    unsigned int uAdvances;
};

Station skStation = { -1, -1 };

struct PortraitTarget
{
    int iPlanet;
    unsigned int uSize;
    RedTexture* pTexture;
    bool bDrawn;
    bool bLogged;
};

PortraitTarget* spPortraits;
unsigned int suPortraits;
unsigned int suPortraitCap;
const float kPortraitSpin = 2.6179938316345215f;
double sdStationClock;
float sfStationAngle;
float sfStationRate = 0.04f;
const double kStationFps = 30.0;

void Quat(const Matrix& kM, float afQ[4])
{
    const float* m = kM.m;
    const float m11 = m[0], m12 = m[1], m13 = m[2], m21 = m[4], m22 = m[5], m23 = m[6], m31 = m[8], m32 = m[9],
                m33 = m[10];
    const float fTrace = m11 + m22 + m33;
    if (fTrace > 0.0f)
    {
        const float s = 0.5f / sqrtf(fTrace + 1.0f);
        afQ[3] = 0.25f / s;
        afQ[0] = (m32 - m23) * s;
        afQ[1] = (m13 - m31) * s;
        afQ[2] = (m21 - m12) * s;
    }
    else if (m11 > m22 && m11 > m33)
    {
        const float s = 2.0f * sqrtf(1.0f + m11 - m22 - m33);
        afQ[3] = (m32 - m23) / s;
        afQ[0] = 0.25f * s;
        afQ[1] = (m12 + m21) / s;
        afQ[2] = (m13 + m31) / s;
    }
    else if (m22 > m33)
    {
        const float s = 2.0f * sqrtf(1.0f + m22 - m11 - m33);
        afQ[3] = (m13 - m31) / s;
        afQ[0] = (m12 + m21) / s;
        afQ[1] = 0.25f * s;
        afQ[2] = (m23 + m32) / s;
    }
    else
    {
        const float s = 2.0f * sqrtf(1.0f + m33 - m11 - m22);
        afQ[3] = (m21 - m12) / s;
        afQ[0] = (m13 + m31) / s;
        afQ[1] = (m23 + m32) / s;
        afQ[2] = 0.25f * s;
    }
}

void Decompose(const Matrix& kM, float afPos[3], float afQuat[4], float afScale[3])
{
    const float* m = kM.m;
    float sx = sqrtf(m[0] * m[0] + m[4] * m[4] + m[8] * m[8]);
    const float sy = sqrtf(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
    const float sz = sqrtf(m[2] * m[2] + m[6] * m[6] + m[10] * m[10]);
    const float fDet = m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) +
                       m[2] * (m[4] * m[9] - m[5] * m[8]);
    if (fDet < 0.0f)
    {
        sx = -sx;
    }
    afPos[0] = m[3];
    afPos[1] = m[7];
    afPos[2] = m[11];
    Matrix kR = kM;
    const float afInv[3] = { sx ? 1.0f / sx : 0.0f, sy ? 1.0f / sy : 0.0f, sz ? 1.0f / sz : 0.0f };
    for (int r = 0; r < 3; ++r)
    {
        for (int c = 0; c < 3; ++c)
        {
            kR.m[r * 4 + c] *= afInv[c];
        }
    }
    Quat(kR, afQuat);
    afScale[0] = sx;
    afScale[1] = sy;
    afScale[2] = sz;
}

void Compose(const float afPos[3], const float afQ[4], const float afScale[3], Matrix* pOut)
{
    const float x = afQ[0], y = afQ[1], z = afQ[2], w = afQ[3];
    const float x2 = x + x, y2 = y + y, z2 = z + z;
    const float xx = x * x2, xy = x * y2, xz = x * z2, yy = y * y2, yz = y * z2, zz = z * z2;
    const float wx = w * x2, wy = w * y2, wz = w * z2;
    float* m = pOut->m;
    m[0] = (1.0f - (yy + zz)) * afScale[0];
    m[4] = (xy + wz) * afScale[0];
    m[8] = (xz - wy) * afScale[0];
    m[1] = (xy - wz) * afScale[1];
    m[5] = (1.0f - (xx + zz)) * afScale[1];
    m[9] = (yz + wx) * afScale[1];
    m[2] = (xz + wy) * afScale[2];
    m[6] = (yz - wx) * afScale[2];
    m[10] = (1.0f - (xx + yy)) * afScale[2];
    m[3] = afPos[0];
    m[7] = afPos[1];
    m[11] = afPos[2];
    m[12] = m[13] = m[14] = 0.0f;
    m[15] = 1.0f;
}

void NormalizeQuat(float afQ[4])
{
    const float fLength = sqrtf(afQ[0] * afQ[0] + afQ[1] * afQ[1] + afQ[2] * afQ[2] + afQ[3] * afQ[3]);
    if (fLength == 0.0f)
    {
        afQ[0] = afQ[1] = afQ[2] = 0.0f;
        afQ[3] = 1.0f;
        return;
    }
    for (int i = 0; i < 4; ++i)
    {
        afQ[i] /= fLength;
    }
}

void Slerp(const float afA[4], const float afB[4], float t, float afOut[4])
{
    if (t == 0.0f)
    {
        memcpy(afOut, afA, 4 * sizeof(float));
        return;
    }
    if (t == 1.0f)
    {
        memcpy(afOut, afB, 4 * sizeof(float));
        return;
    }
    float afEnd[4];
    memcpy(afEnd, afB, sizeof(afEnd));
    float fCos = afA[0] * afB[0] + afA[1] * afB[1] + afA[2] * afB[2] + afA[3] * afB[3];
    if (fCos < 0.0f)
    {
        for (int i = 0; i < 4; ++i)
        {
            afEnd[i] = -afEnd[i];
        }
        fCos = -fCos;
    }
    if (fCos >= 1.0f)
    {
        memcpy(afOut, afA, 4 * sizeof(float));
        return;
    }
    const float fSqrSin = 1.0f - fCos * fCos;
    if (fSqrSin <= 1.1920929e-7f)
    {
        const float s = 1.0f - t;
        for (int i = 0; i < 4; ++i)
        {
            afOut[i] = s * afA[i] + t * afEnd[i];
        }
        NormalizeQuat(afOut);
        return;
    }
    const float fSin = sqrtf(fSqrSin);
    const float fHalf = atan2f(fSin, fCos);
    const float fRatioA = sinf((1.0f - t) * fHalf) / fSin;
    const float fRatioB = sinf(t * fHalf) / fSin;
    for (int i = 0; i < 4; ++i)
    {
        afOut[i] = afA[i] * fRatioA + afEnd[i] * fRatioB;
    }
}

unsigned short U16(const unsigned char* p, unsigned int uIndex)
{
    unsigned short us;
    memcpy(&us, p + (size_t)uIndex * 2, 2);
    return us;
}

void BindWorld(const Model& kModel, unsigned int uBone, Matrix* akWorld, unsigned char* pucDone)
{
    if (pucDone[uBone])
    {
        return;
    }
    const Bone& kBone = kModel.pBones[uBone];
    if (kBone.iParent >= 0 && (unsigned int)kBone.iParent < kModel.uBones)
    {
        BindWorld(kModel, (unsigned int)kBone.iParent, akWorld, pucDone);
        GalacticMath::Multiply(akWorld[kBone.iParent], kBone.kRest, &akWorld[uBone]);
    }
    else
    {
        akWorld[uBone] = kBone.kRest;
    }
    pucDone[uBone] = 1;
}

void BindPoseHalf(Model* pModel, const FocAlo::Model& kAlo)
{
    Matrix* const akWorld = new Matrix[pModel->uBones ? pModel->uBones : 1];
    unsigned char* const pucDone = new unsigned char[pModel->uBones ? pModel->uBones : 1];
    memset(pucDone, 0, pModel->uBones ? pModel->uBones : 1);
    float afMin[3] = { 0, 0, 0 };
    float afMax[3] = { 0, 0, 0 };
    bool bAny = false;
    for (unsigned int i = 0; i < kAlo.uMeshes; ++i)
    {
        const FocAlo::Mesh& kMesh = kAlo.pMeshes[i];
        Matrix kBind;
        GalacticMath::Identity(&kBind);
        if (kMesh.iBone >= 0 && (unsigned int)kMesh.iBone < pModel->uBones)
        {
            BindWorld(*pModel, (unsigned int)kMesh.iBone, akWorld, pucDone);
            kBind = akWorld[kMesh.iBone];
        }
        for (int k = 0; k < 8; ++k)
        {
            const float afCorner[3] = { kMesh.afBox[(k & 1) ? 3 : 0], kMesh.afBox[(k & 2) ? 4 : 1],
                                        kMesh.afBox[(k & 4) ? 5 : 2] };
            float afOut[3];
            GalacticMath::Transform(kBind, afCorner, afOut);
            for (int c = 0; c < 3; ++c)
            {
                afMin[c] = bAny && afMin[c] < afOut[c] ? afMin[c] : afOut[c];
                afMax[c] = bAny && afMax[c] > afOut[c] ? afMax[c] : afOut[c];
            }
            bAny = true;
        }
    }
    for (int c = 0; c < 3; ++c)
    {
        pModel->afHalf[c] = (afMax[c] - afMin[c]) * 0.5f;
        pModel->afBoxMin[c] = afMin[c];
        pModel->afBoxMax[c] = afMax[c];
    }
    delete[] akWorld;
    delete[] pucDone;
}

void LoadIdle(Model* pModel, const FocAlo::Model& kAlo)
{
    char acKey[260];
    if (!FocAla::Key(pModel->acName, "IDLE", 0, acKey, sizeof(acKey)) || !FocVfs::Exists(acKey) ||
        !FocAla::Load(acKey, &pModel->kIdle))
    {
        return;
    }
    if (pModel->kIdle.uFrames == 0 || !(pModel->kIdle.fFps > 0.0f))
    {
        FocAla::Free(&pModel->kIdle);
        return;
    }
    pModel->aiTrackBones = new int[pModel->kIdle.uTracks ? pModel->kIdle.uTracks : 1];
    FocAla::Bind(pModel->kIdle, kAlo, pModel->aiTrackBones);
    pModel->bIdle = true;
}

bool LoadModel(Model* pModel)
{
    char acKey[260];
    FocAlo::Model kAlo;
    if (!FocAlo::Resolve(pModel->acName, acKey, sizeof(acKey)) || !FocAlo::Load(acKey, &kAlo))
    {
        LOG(LogEaw, Warning, "galactic scene: model %s did not load", pModel->acName);
        return false;
    }
    pModel->uBones = kAlo.uBones;
    pModel->iStationBone = -1;
    pModel->pBones = new Bone[kAlo.uBones ? kAlo.uBones : 1];
    for (unsigned int i = 0; i < kAlo.uBones; ++i)
    {
        const FocAlo::Bone& kSource = kAlo.pBones[i];
        Bone& kBone = pModel->pBones[i];
        GalacticMath::Identity(&kBone.kRest);
        memcpy(kBone.kRest.m, kSource.afMatrix, sizeof(kSource.afMatrix));
        kBone.iParent = kSource.iParent;
        kBone.bVisible = kSource.bVisible;
        Decompose(kBone.kRest, kBone.afPos, kBone.afQuat, kBone.afScale);
        char acBone[64];
        FocAlo::Copy(kSource.kName, acBone, sizeof(acBone));
        pModel->iStationBone = pModel->iStationBone < 0 && _stricmp(acBone, "station_ALT1") == 0 ? (int)i
                                                                                                  : pModel->iStationBone;
    }
    pModel->uMeshes = kAlo.uMeshes;
    pModel->pMeshes = new Mesh[kAlo.uMeshes ? kAlo.uMeshes : 1];
    pModel->uSubs = kAlo.uSubs;
    pModel->pSubs = new GalacticMaterial::Sub[kAlo.uSubs ? kAlo.uSubs : 1];
    memset(pModel->pSubs, 0, sizeof(GalacticMaterial::Sub) * (kAlo.uSubs ? kAlo.uSubs : 1));
    unsigned int uSub = 0;
    for (unsigned int i = 0; i < kAlo.uMeshes; ++i)
    {
        const FocAlo::Mesh& kSource = kAlo.pMeshes[i];
        Mesh& kMesh = pModel->pMeshes[i];
        kMesh.iBone = kSource.iBone;
        kMesh.iAlt = FocAlo::MeshAlt(kAlo, i);
        kMesh.bHidden = kSource.bHidden;
        kMesh.uFirst = uSub;
        kMesh.uCount = 0;
        if (!FocAlo::LodKept(kAlo, i))
        {
            continue;
        }
        if (kMesh.iAlt >= 0 && kMesh.iAlt < (int)kAltStates)
        {
            pModel->abAlt[kMesh.iAlt] = true;
        }
        for (unsigned int s = 0;
             s < kSource.uSubs && kSource.uFirstSub + s < kAlo.uSubs && uSub + kMesh.uCount < kAlo.uSubs; ++s)
        {
            GalacticMaterial::Upload(kAlo, kAlo.pSubs[kSource.uFirstSub + s], &pModel->pSubs[uSub + kMesh.uCount]);
            ++kMesh.uCount;
        }
        uSub += kMesh.uCount;
    }
    BindPoseHalf(pModel, kAlo);
    LoadIdle(pModel, kAlo);
    FocAlo::Free(&kAlo);
    pModel->bLoaded = true;
    return true;
}

bool DestroyedModel(const char* pcModel)
{
    const unsigned int uCount = FocDatabase::Count(FocDatabase::GameObjects);
    for (unsigned int i = 0; i < uCount; ++i)
    {
        const FocDatabase::Object uObject = FocDatabase::At(FocDatabase::GameObjects, i);
        const char* const pcElement = FocDatabase::Element(uObject);
        const char* const pcDestroyed = FocDatabase::Get(uObject, "Destroyed_Galactic_Model_Name");
        if (pcElement && _stricmp(pcElement, "Planet") == 0 && pcDestroyed && _stricmp(pcDestroyed, pcModel) == 0)
        {
            return true;
        }
    }
    return false;
}

Model* FindModel(const char* pcName)
{
    for (unsigned int i = 0; i < suModels; ++i)
    {
        if (_stricmp(spModels[i].acName, pcName) == 0)
        {
            return spModels[i].bLoaded ? &spModels[i] : 0;
        }
    }
    if (suModels >= suModelCap)
    {
        LOG(LogEaw, Warning, "galactic scene: model %s not loaded, the model table is full", pcName);
        return 0;
    }
    Model& kModel = spModels[suModels++];
    memset(&kModel, 0, sizeof(kModel));
    strncpy(kModel.acName, pcName, sizeof(kModel.acName) - 1);
    return LoadModel(&kModel) ? &kModel : 0;
}

void Place(const float afPos[3], float fScale, Matrix* pOut)
{
    GalacticMath::Identity(pOut);
    pOut->m[0] = 0.0f;
    pOut->m[1] = -fScale;
    pOut->m[4] = fScale;
    pOut->m[5] = 0.0f;
    pOut->m[10] = fScale;
    pOut->m[3] = afPos[0];
    pOut->m[7] = afPos[1];
    pOut->m[11] = afPos[2];
}

float Radius(const Matrix& kRoot, const float afHalf[3])
{
    const float* e = kRoot.m;
    float afSum[3];
    for (int r = 0; r < 3; ++r)
    {
        afSum[r] = fabsf(e[r * 4] * afHalf[0]) + fabsf(e[r * 4 + 1] * afHalf[1]) + fabsf(e[r * 4 + 2] * afHalf[2]);
    }
    return sqrtf(afSum[0] * afSum[0] + afSum[1] * afSum[1] + afSum[2] * afSum[2]);
}

float DistanceFade(const Instance& kInstance, const float afEye[3])
{
    if (kInstance.bFadeExcluded)
    {
        return 1.0f;
    }
    const float* e = kInstance.kRoot.m;
    const float afD[3] = { e[3] - afEye[0], e[7] - afEye[1], e[11] - afEye[2] };
    const float d = sqrtf(afD[0] * afD[0] + afD[1] * afD[1] + afD[2] * afD[2]) - GalacticCamera::kNear;
    const float t = d <= 0.0f ? 0.0f : kInstance.fRadius <= 0.0f ? 1.0f : fminf(1.0f, d / (kInstance.fRadius * 0.5f));
    return 0.1f + 0.9f * t * t * (3.0f - 2.0f * t);
}

void SampleTrack(const FocAla::Track& t, unsigned int f0, unsigned int f1, float k, Bone& b)
{
    if (t.pTrans)
    {
        const unsigned int a0 = f0 * t.uTransStride + (unsigned int)t.iTransAt;
        const unsigned int a1 = f1 * t.uTransStride + (unsigned int)t.iTransAt;
        for (int c = 0; c < 3; ++c)
        {
            const float v0 = U16(t.pTrans, a0 + c), v1 = U16(t.pTrans, a1 + c);
            b.afPos[c] = t.afOffset[c] + t.afScale[c] * (v0 + (v1 - v0) * k);
        }
    }
    else
    {
        memcpy(b.afPos, t.afOffset, sizeof(b.afPos));
    }
    if (t.pRot)
    {
        const unsigned int a0 = f0 * t.uRotStride + (unsigned int)t.iRotAt;
        const unsigned int a1 = f1 * t.uRotStride + (unsigned int)t.iRotAt;
        float afQ0[4], afQ1[4];
        for (int c = 0; c < 4; ++c)
        {
            afQ0[c] = (float)(short)U16(t.pRot, a0 + c);
            afQ1[c] = (float)(short)U16(t.pRot, a1 + c);
        }
        NormalizeQuat(afQ0);
        NormalizeQuat(afQ1);
        Slerp(afQ0, afQ1, k, b.afQuat);
    }
    else if (t.bDefRot)
    {
        for (int c = 0; c < 4; ++c)
        {
            b.afQuat[c] = (float)t.asDefRot[c];
        }
        NormalizeQuat(b.afQuat);
    }
    if (t.pVis)
    {
        b.bVisible = ((t.pVis[f0 >> 3] >> (f0 & 7)) & 1) == 1;
    }
    Compose(b.afPos, b.afQuat, b.afScale, &b.kRest);
}

void InverseAffine(const Matrix& kM, Matrix* pOut)
{
    const float* m = kM.m;
    const float c00 = m[5] * m[10] - m[6] * m[9];
    const float c01 = m[6] * m[8] - m[4] * m[10];
    const float c02 = m[4] * m[9] - m[5] * m[8];
    const float fDet = m[0] * c00 + m[1] * c01 + m[2] * c02;
    GalacticMath::Identity(pOut);
    if (fDet == 0.0f)
    {
        return;
    }
    const float f = 1.0f / fDet;
    float* o = pOut->m;
    o[0] = c00 * f;
    o[1] = (m[2] * m[9] - m[1] * m[10]) * f;
    o[2] = (m[1] * m[6] - m[2] * m[5]) * f;
    o[4] = c01 * f;
    o[5] = (m[0] * m[10] - m[2] * m[8]) * f;
    o[6] = (m[2] * m[4] - m[0] * m[6]) * f;
    o[8] = c02 * f;
    o[9] = (m[1] * m[8] - m[0] * m[9]) * f;
    o[10] = (m[0] * m[5] - m[1] * m[4]) * f;
    for (int r = 0; r < 3; ++r)
    {
        o[r * 4 + 3] = -(o[r * 4] * m[3] + o[r * 4 + 1] * m[7] + o[r * 4 + 2] * m[11]);
    }
}

void Pose(Instance& kInstance)
{
    const Model& kModel = *kInstance.pModel;
    Bone* const pLocal = spScratch;
    for (unsigned int i = 0; i < kModel.uBones; ++i)
    {
        pLocal[i] = kModel.pBones[i];
    }
    if (kInstance.bAnimate && kModel.bIdle)
    {
        const FocAla::Anim& a = kModel.kIdle;
        const float f = kInstance.fTime * a.fFps > 0.0f ? kInstance.fTime * a.fFps : 0.0f;
        const unsigned int n = a.uFrames > 2 ? a.uFrames - 1 : 1;
        const unsigned int f0 = (unsigned int)fmodf(floorf(f), (float)n) % n;
        const unsigned int f1 = (f0 + 1) % n;
        const float k = f - floorf(f);
        for (unsigned int i = 0; i < a.uTracks; ++i)
        {
            const int iBone = kModel.aiTrackBones[i];
            if (iBone < 0 || (unsigned int)iBone >= kModel.uBones)
            {
                continue;
            }
            SampleTrack(a.pTracks[i], f0, f1, k, pLocal[iBone]);
        }
    }
    memset(kInstance.pucDone, 0, kModel.uBones ? kModel.uBones : 1);
    for (unsigned int i = 0; i < kModel.uBones; ++i)
    {
        unsigned int uAt = i;
        bool bVisible = true;
        for (unsigned int uDepth = 0; uDepth <= kModel.uBones; ++uDepth)
        {
            bVisible = bVisible && pLocal[uAt].bVisible;
            const int iParent = pLocal[uAt].iParent;
            if (iParent < 0 || (unsigned int)iParent >= kModel.uBones)
            {
                break;
            }
            uAt = (unsigned int)iParent;
        }
        kInstance.pbBoneVisible[i] = bVisible;
    }
    Model kPosed = kModel;
    kPosed.pBones = pLocal;
    for (unsigned int i = 0; i < kModel.uBones; ++i)
    {
        BindWorld(kPosed, i, kInstance.pBoneWorld, kInstance.pucDone);
    }
    for (unsigned int i = 0; i < kModel.uBones; ++i)
    {
        GalacticMath::Multiply(kInstance.kRoot, kInstance.pBoneWorld[i], &kInstance.pBoneWorld[i]);
    }
}

int AltState(const Instance& kInstance)
{
    const int iState = !kInstance.bDiscovered                                          ? 2
                       : GalacticCamera::GetState() != GalacticCamera::StateOverview ? 1
                                                                                       : 0;
    return kInstance.pModel->abAlt[iState] ? iState : 0;
}

float StationAdvance(double dSeconds)
{
    if (!(dSeconds > 0.0) || dSeconds > 1e30)
    {
        return 0.0f;
    }
    const double dInterval = floor(1000.0 / kStationFps) / 1000.0;
    sdStationClock += dSeconds;
    if (sdStationClock < dInterval)
    {
        return 0.0f;
    }
    sdStationClock -= dInterval;
    if (sdStationClock >= dInterval)
    {
        sdStationClock = 0.0;
    }
    return 1.0f;
}

const Instance* PlanetInstance(int iPlanet)
{
    for (unsigned int i = 0; i < suInstances; ++i)
    {
        if (spInstances[i].iPlanet == iPlanet && !spInstances[i].bMarker)
        {
            return &spInstances[i];
        }
    }
    return 0;
}

bool StationAnchor(const Instance& kInstance, Matrix* pOut)
{
    const Model& kModel = *kInstance.pModel;
    const int iBone = kModel.iStationBone;
    if (iBone < 0 || (unsigned int)iBone >= kModel.uBones)
    {
        return false;
    }
    Matrix* const akWorld = new Matrix[kModel.uBones];
    unsigned char* const pucDone = new unsigned char[kModel.uBones];
    memset(pucDone, 0, kModel.uBones);
    BindWorld(kModel, (unsigned int)iBone, akWorld, pucDone);
    Matrix kWorld;
    GalacticMath::Multiply(kInstance.kRoot, akWorld[iBone], &kWorld);
    delete[] akWorld;
    delete[] pucDone;
    GalacticMath::Identity(pOut);
    pOut->m[3] = kWorld.m[3];
    pOut->m[7] = kWorld.m[7];
    pOut->m[11] = kWorld.m[11];
    return true;
}

void StationType(const GalacticSim::SimPlanet& kPlanet, char* acOut, size_t uSize)
{
    const int iOwner = kPlanet.iStationOwner >= 0 ? kPlanet.iStationOwner : kPlanet.iOwner;
    const FocDatabase::Object uFaction = iOwner >= 0 && (unsigned int)iOwner < GalacticSim::Players()
                                             ? GalacticSim::Player((unsigned int)iOwner).uFaction
                                             : FocDatabase::kNone;
    const char* const pcFaction = uFaction != FocDatabase::kNone ? FocDatabase::Name(uFaction) : "";
    const int iLevel = kPlanet.iStationLevel < 5 ? kPlanet.iStationLevel : 5;
    if (_stricmp(pcFaction, "Empire") == 0 || _stricmp(pcFaction, "Rebel") == 0 || _stricmp(pcFaction, "Underworld") == 0)
    {
        _snprintf(acOut, uSize, "%s_Star_Base_%d", pcFaction, iLevel);
    }
    else
    {
        _snprintf(acOut, uSize, "Pirate_Asteroid_Base");
    }
    acOut[uSize - 1] = 0;
}

void HideStation()
{
    if (skStation.bShown)
    {
        LOG(LogEaw, Inform, "galactic closeup %s station hidden angle %.6f advances %u",
            FocDatabase::Name(spStart->akPlanets[skStation.iPlanet].uType), sfStationAngle, skStation.uAdvances);
    }
    skStation.bShown = false;
    skStation.iPlanet = -1;
    skStation.iModel = -1;
    skStation.acType[0] = 0;
}

void RefreshStation()
{
    const int iFocus = GalacticCamera::Focus();
    const bool bZoomed = GalacticCamera::GetState() != GalacticCamera::StateOverview && iFocus >= 0 &&
                         GalacticSim::Running() && (unsigned int)iFocus < GalacticSim::Planets() &&
                         (unsigned int)iFocus < spStart->uPlanets;
    const GalacticSim::SimPlanet* const pPlanet = bZoomed ? &GalacticSim::Planet((unsigned int)iFocus) : 0;
    const Instance* const pInstance = bZoomed ? PlanetInstance(iFocus) : 0;
    bool bSpace = false;
    bool bGround = false;
    if (pPlanet)
    {
        GalacticMarkers::LevelsKnown((unsigned int)iFocus, &bSpace, &bGround);
    }
    char acType[64] = "";
    if (pPlanet && pInstance && pInstance->bDiscovered && bSpace && pPlanet->uStation != FocDatabase::kNone &&
        pPlanet->iStationLevel > 0)
    {
        StationType(*pPlanet, acType, sizeof(acType));
    }
    if (skStation.bShown && skStation.iPlanet == iFocus && strcmp(skStation.acType, acType) == 0)
    {
        return;
    }
    HideStation();
    if (!pInstance)
    {
        return;
    }
    const bool bAlt1 = pInstance->pModel->abAlt[1] && pInstance->bDiscovered;
    const FocDatabase::Object uType = acType[0] ? FocDatabase::Find(FocDatabase::GameObjects, acType) : FocDatabase::kNone;
    const char* const pcModel = uType != FocDatabase::kNone ? FocDatabase::Get(uType, "Galactic_Model_Name") : 0;
    Matrix kAt;
    const bool bAnchor = acType[0] && StationAnchor(*pInstance, &kAt);
    const int iModel = pcModel && pcModel[0] && bAnchor ? GalacticScene::AddModel(pcModel) : -1;
    skStation.iPlanet = iFocus;
    strncpy(skStation.acType, acType, sizeof(skStation.acType) - 1);
    skStation.iModel = iModel;
    skStation.kAt = kAt;
    skStation.bShown = true;
    skStation.bAlt1 = bAlt1;
    skStation.uAdvances = 0;
    LOG(LogEaw, Inform, "galactic closeup %s %s station %s angle %.6f%s",
        FocDatabase::Name(spStart->akPlanets[iFocus].uType), bAlt1 ? "alt1" : "alt0",
        iModel >= 0 ? pcModel : acType[0] ? acType : "none", sfStationAngle,
        !acType[0] || iModel >= 0 ? "" : !uType ? " (no such type)" : !bAnchor ? " (no station_ALT1 bone)" : " (model not loaded)");
}

bool MeshShown(const Instance& kInstance, const Mesh& kMesh, int iState)
{
    if (kMesh.bHidden)
    {
        return false;
    }
    if (kMesh.iBone >= 0 && (unsigned int)kMesh.iBone < kInstance.pModel->uBones &&
        !kInstance.pbBoneVisible[kMesh.iBone])
    {
        return false;
    }
    if (kMesh.iAlt < 0)
    {
        return true;
    }
    if (kInstance.bBackground)
    {
        return kMesh.iAlt == 0;
    }
    return kMesh.iAlt == iState;
}

bool SelectionShown()
{
    return siMarker >= 0 && spStart && siSelected >= 0 && GalacticMarkers::Discovered((unsigned int)siSelected);
}

void SyncKnowledge()
{
    if (!GalacticFog::Running())
    {
        return;
    }
    bool bChanged = !sbSynced;
    for (unsigned int i = 0; i < suInstances; ++i)
    {
        Instance& kInstance = spInstances[i];
        if (kInstance.iPlanet < 0)
        {
            continue;
        }
        const unsigned int uPlanet = (unsigned int)kInstance.iPlanet;
        const char* const pcPlanet = FocDatabase::Name(spStart->akPlanets[uPlanet].uType);
        const bool bDiscovered = kInstance.bBackground || GalacticMarkers::Discovered(uPlanet);
        const bool bOwnerKnown = GalacticMarkers::OwnerKnown(uPlanet);
        const int iApparentOwner = GalacticMarkers::ApparentOwner(uPlanet);
        if (!kInstance.bModelLogged && !bDiscovered && kInstance.pModel->abAlt[2])
        {
            kInstance.bModelLogged = true;
            LOG(LogEaw, Inform, "scene: %s model alt2 %s", pcPlanet, kInstance.pModel->acName);
        }
        if (sbSynced && bDiscovered && !kInstance.bDiscovered)
        {
            LOG(LogEaw, Inform, "scene: %s model switch frame %u mode %u", pcPlanet, GalacticClock::SyncFrame(),
                GalacticClock::ModeFrame());
        }
        bChanged = bChanged || bDiscovered != kInstance.bDiscovered || bOwnerKnown != kInstance.bOwnerKnown ||
                   iApparentOwner != kInstance.iApparentOwner;
        kInstance.bDiscovered = bDiscovered;
        kInstance.bOwnerKnown = bOwnerKnown;
        kInstance.iApparentOwner = iApparentOwner;
    }
    sbSynced = true;
    if (siSelected >= 0 && !GalacticMarkers::Discovered((unsigned int)siSelected))
    {
        LOG(LogEaw, Inform, "galactic select none (%s is not discovered)",
            FocDatabase::Name(spStart->akPlanets[siSelected].uType));
        GalacticScene::SetSelected(-1);
    }
    if (bChanged)
    {
        LOG(LogEaw, Inform, "galactic knowledge changed (frame %u), refreshing the map colours",
            GalacticClock::SyncFrame());
        GalacticScene::RefreshOwners();
    }
}

void OrientSelection(Instance& kInstance)
{
    const float* const afPos = spStart->akPlanets[siSelected].afPos;
    float afEye[3];
    GalacticCamera::Eye(afEye);
    float afZ[3] = { afEye[0] - afPos[0], afEye[1] - afPos[1], afEye[2] - afPos[2] };
    GalacticMath::Normalize(afZ);
    float afX[3] = { -afZ[1], afZ[0], 0.0f };
    if (afX[0] * afX[0] + afX[1] * afX[1] >= 1e-12f)
    {
        GalacticMath::Normalize(afX);
        float afY[3] = { afZ[1] * afX[2] - afZ[2] * afX[1], afZ[2] * afX[0] - afZ[0] * afX[2],
                         afZ[0] * afX[1] - afZ[1] * afX[0] };
        GalacticMath::Normalize(afY);
        float* m = kInstance.kRoot.m;
        for (int r = 0; r < 3; ++r)
        {
            m[r * 4] = afX[r];
            m[r * 4 + 1] = afY[r];
            m[r * 4 + 2] = afZ[r];
        }
    }
    kInstance.kRoot.m[3] = afPos[0];
    kInstance.kRoot.m[7] = afPos[1];
    kInstance.kRoot.m[11] = afPos[2];
}

void TintSelection()
{
    if (siMarker < 0 || !spStart || siSelected < 0)
    {
        return;
    }
    float afRgb[3];
    GalacticMarkers::OwnerColor(*spStart, (unsigned int)siSelected, afRgb);
    Model& kModel = *spInstances[siMarker].pModel;
    for (unsigned int s = 0; s < kModel.uSubs; ++s)
    {
        float* const af = kModel.pSubs[s].afLightScale;
        af[0] = afRgb[0];
        af[1] = afRgb[1];
        af[2] = afRgb[2];
        af[3] = 1.0f;
    }
}

int CompareTransparent(const void* pA, const void* pB)
{
    const Transparent& a = *(const Transparent*)pA;
    const Transparent& b = *(const Transparent*)pB;
    if (a.uOrder != b.uOrder)
    {
        return a.uOrder < b.uOrder ? -1 : 1;
    }
    return a.fDepth > b.fDepth ? -1 : a.fDepth < b.fDepth ? 1 : 0;
}

void DrawLayer(unsigned int uLayer, unsigned int uWidth, unsigned int uHeight)
{
    GalacticCamera::ViewProjection(uWidth, uHeight, GalacticCamera::kNear,
                                   uLayer == kMainLayer ? GalacticCamera::kFar : GalacticCamera::kLayerFar,
                                   &skFrame.kViewProjection);
    const float* const pRow3 = &skFrame.kViewProjection.m[12];
    unsigned int uTransparent = 0;
    for (unsigned int i = 0; i < suInstances; ++i)
    {
        Instance& kInstance = spInstances[i];
        if (kInstance.uLayer != uLayer)
        {
            continue;
        }
        if (kInstance.bMarker)
        {
            if (!SelectionShown())
            {
                continue;
            }
            OrientSelection(kInstance);
        }
        Pose(kInstance);
        const float fFade = DistanceFade(kInstance, skFrame.afEye);
        const int iState = AltState(kInstance);
        const Model& kModel = *kInstance.pModel;
        bool bDrawn = false;
        for (unsigned int m = 0; m < kModel.uMeshes; ++m)
        {
            const Mesh& kMesh = kModel.pMeshes[m];
            if (!kMesh.uCount || !MeshShown(kInstance, kMesh, iState))
            {
                continue;
            }
            const Matrix* const pWorld = kMesh.iBone >= 0 && (unsigned int)kMesh.iBone < kModel.uBones
                                             ? &kInstance.pBoneWorld[kMesh.iBone]
                                             : &kInstance.kRoot;
            for (unsigned int s = 0; s < kMesh.uCount; ++s)
            {
                const GalacticMaterial::Sub& kSub = kModel.pSubs[kMesh.uFirst + s];
                if (kSub.eEffect >= GalacticMaterial::EffectCount)
                {
                    continue;
                }
                bDrawn = true;
                ++skStats.uSubsDrawn;
                if (GalacticMaterial::Opaque(kSub.eEffect))
                {
                    const bool bCull = kInstance.bBackground || kSub.eEffect == GalacticMaterial::EffectPlanet;
                    GalacticMaterial::Draw(kSub, *pWorld, fFade, bCull, skFrame);
                }
                else if (uTransparent < suTransparentCap)
                {
                    Transparent& t = spTransparent[uTransparent++];
                    t.fDepth = pRow3[0] * pWorld->m[3] + pRow3[1] * pWorld->m[7] + pRow3[2] * pWorld->m[11] + pRow3[3];
                    t.uOrder = GalacticMaterial::Additive(kSub.eEffect) ? 2 : 1;
                    t.pSub = &kSub;
                    t.pWorld = pWorld;
                    t.fFade = fFade;
                }
            }
        }
        if (bDrawn && kInstance.iPlanet >= 0 && !kInstance.bBackground)
        {
            ++skStats.uPlanetsDrawn;
        }
    }
    qsort(spTransparent, uTransparent, sizeof(Transparent), CompareTransparent);
    for (unsigned int i = 0; i < uTransparent; ++i)
    {
        GalacticMaterial::Draw(*spTransparent[i].pSub, *spTransparent[i].pWorld, spTransparent[i].fFade, true, skFrame);
    }
}

void RefreshDestroyed()
{
    for (unsigned int i = 0; GalacticSim::Running() && i < suInstances; ++i)
    {
        Instance& kInstance = spInstances[i];
        if (kInstance.iPlanet < 0 || (unsigned int)kInstance.iPlanet >= GalacticSim::Planets() || kInstance.bDestroyed ||
            !GalacticSim::Planet((unsigned int)kInstance.iPlanet).bDestroyed)
        {
            continue;
        }
        kInstance.bDestroyed = true;
        const FocDatabase::Object uType = spStart->akPlanets[kInstance.iPlanet].uType;
        const char* const pcModel = FocDatabase::Get(uType, "Destroyed_Galactic_Model_Name");
        Model* const pModel = pcModel && pcModel[0] ? FindModel(pcModel) : 0;
        if (!pModel)
        {
            LOG(LogEaw, Warning, "galactic scene: destroyed planet %s keeps its model, %s is not loaded",
                FocDatabase::Name(uType), pcModel && pcModel[0] ? pcModel : "no Destroyed_Galactic_Model_Name");
            continue;
        }
        const unsigned int uBones = pModel->uBones ? pModel->uBones : 1;
        delete[] kInstance.pBoneWorld;
        delete[] kInstance.pbBoneVisible;
        delete[] kInstance.pucDone;
        kInstance.pBoneWorld = new Matrix[uBones];
        kInstance.pbBoneVisible = new bool[uBones];
        kInstance.pucDone = new unsigned char[uBones];
        if (uBones > suScratch)
        {
            delete[] spScratch;
            spScratch = new Bone[uBones];
            suScratch = uBones;
        }
        const unsigned int uCap = suTransparentCap + pModel->uSubs;
        delete[] spTransparent;
        spTransparent = new Transparent[uCap];
        suTransparentCap = uCap;
        kInstance.pModel = pModel;
        kInstance.fTime = 0.0f;
        kInstance.bAnimate = FocDatabase::GetBool(uType, "Loop_Idle_Anim_00", false) && pModel->bIdle;
        kInstance.fRadius = Radius(kInstance.kRoot, pModel->afHalf);
        LOG(LogEaw, Inform, "galactic scene: planet %s destroyed, model %s subs %u", FocDatabase::Name(uType), pcModel,
            pModel->uSubs);
    }
}

void LookAt(const float afEye[3], const float afTarget[3], float fFov, float fAspect, float fNear, float fFar,
            Matrix* pOut)
{
    float afForward[3] = { afTarget[0] - afEye[0], afTarget[1] - afEye[1], afTarget[2] - afEye[2] };
    if (afForward[0] * afForward[0] + afForward[1] * afForward[1] + afForward[2] * afForward[2] == 0.0f)
    {
        afForward[2] = -1.0f;
    }
    GalacticMath::Normalize(afForward);
    float afSide[3] = { afForward[1], -afForward[0], 0.0f };
    if (afSide[0] * afSide[0] + afSide[1] * afSide[1] == 0.0f)
    {
        afForward[0] -= 0.0001f;
        GalacticMath::Normalize(afForward);
        afSide[0] = afForward[1];
        afSide[1] = -afForward[0];
    }
    GalacticMath::Normalize(afSide);
    const float afUp[3] = { afSide[1] * afForward[2] - afSide[2] * afForward[1],
                            afSide[2] * afForward[0] - afSide[0] * afForward[2],
                            afSide[0] * afForward[1] - afSide[1] * afForward[0] };
    Matrix kView;
    GalacticMath::Identity(&kView);
    for (int c = 0; c < 3; ++c)
    {
        kView.m[c] = afSide[c];
        kView.m[4 + c] = afUp[c];
        kView.m[8 + c] = -afForward[c];
    }
    kView.m[3] = -(afSide[0] * afEye[0] + afSide[1] * afEye[1] + afSide[2] * afEye[2]);
    kView.m[7] = -(afUp[0] * afEye[0] + afUp[1] * afEye[1] + afUp[2] * afEye[2]);
    kView.m[11] = afForward[0] * afEye[0] + afForward[1] * afEye[1] + afForward[2] * afEye[2];
    const float fY = 1.0f / tanf(fFov * 0.5f);
    Matrix kProjection;
    memset(&kProjection, 0, sizeof(kProjection));
    kProjection.m[0] = fY / fAspect;
    kProjection.m[5] = fY;
    kProjection.m[10] = fFar / (fNear - fFar);
    kProjection.m[11] = fNear * fFar / (fNear - fFar);
    kProjection.m[14] = -1.0f;
    GalacticMath::Multiply(kProjection, kView, pOut);
}

void PortraitViewport(unsigned int uSize, RedViewport* pOut)
{
    float afBounds[4] = { 0.0f, 1.0f, 1.0f, 0.0f };
    FocDatabase::GetFloatList(FocDatabase::TheConstants(), "Battle_Load_Planet_Viewport", afBounds, 4);
    const float fSize = (float)uSize;
    const int iX = (int)(fSize * afBounds[0]);
    const int iBottom = (int)(fSize * (1.0f - afBounds[2]));
    const int iTop = (int)(fSize * (1.0f - afBounds[3]));
    const int iY = (int)uSize - iTop;
    const int iW = (int)(fSize * afBounds[1]) - iX;
    const int iH = iTop - iBottom;
    pOut->fOffsetX = (float)iX / fSize;
    pOut->fOffsetY = (float)iY / fSize;
    pOut->fWidth = (float)(iW > 0 ? iW : 0) / fSize;
    pOut->fHeight = (float)(iH > 0 ? iH : 0) / fSize;
}

unsigned int PortraitPixels(RedTexture* pTexture, unsigned int uSize, unsigned int uClear, unsigned int* puCentre)
{
    RedBackend& rBackend = RedGetBackend();
    RedGpuSurface* pCopy = 0;
    RedGpuSurface* pLevel = 0;
    unsigned int uDrawn = ~0u;
    if (SUCCEEDED(rBackend.CreateOffscreenPlainSurface(uSize, uSize, RED_FMT_A8R8G8B8, RED_POOL_SYSTEMMEM, &pCopy)) &&
        SUCCEEDED(rBackend.GetSurfaceLevel((RedGpuTexture*)pTexture->pcGetD3DTexture(), 0, &pLevel)) &&
        SUCCEEDED(rBackend.LoadSurfaceFromSurface(pCopy, pLevel)))
    {
        RedGpuLockedRect kRect;
        if (SUCCEEDED(rBackend.LockRect(pCopy, &kRect, RED_LOCK_READONLY)))
        {
            uDrawn = 0;
            for (unsigned int y = 0; y < uSize; ++y)
            {
                const unsigned int* const puRow = (const unsigned int*)((const unsigned char*)kRect.pBits + y * kRect.Pitch);
                for (unsigned int x = 0; x < uSize; ++x)
                {
                    uDrawn += (puRow[x] & 0xFFFFFFu) != (uClear & 0xFFFFFFu) ? 1u : 0u;
                }
            }
            *puCentre = ((const unsigned int*)((const unsigned char*)kRect.pBits + (uSize / 2) * kRect.Pitch))[uSize / 2];
            rBackend.UnlockRect(pCopy);
        }
    }
    if (pLevel)
    {
        rBackend.Release(pLevel);
    }
    if (pCopy)
    {
        rBackend.Release(pCopy);
    }
    return uDrawn;
}

void RenderPortrait(PortraitTarget& kPortrait)
{
    const Instance* const pSource = PlanetInstance(kPortrait.iPlanet);
    if (!pSource)
    {
        return;
    }
    const bool bLoad = kPortrait.uSize == 512;
    const bool bCorrupt = kPortrait.uSize == 256;
    const bool bInfo = bLoad || bCorrupt;
    Instance kInstance = *pSource;
    kInstance.fTime = 0.0f;
    kInstance.bBackground = false;
    if (bInfo)
    {
        Matrix kSpin;
        GalacticMath::Identity(&kSpin);
        kSpin.m[0] = kSpin.m[5] = cosf(kPortraitSpin);
        kSpin.m[1] = -sinf(kPortraitSpin);
        kSpin.m[4] = sinf(kPortraitSpin);
        GalacticMath::Multiply(pSource->kRoot, kSpin, &kInstance.kRoot);
    }
    const Model& kModel = *kInstance.pModel;
    const float afTarget[3] = { kInstance.kRoot.m[3], kInstance.kRoot.m[7], kInstance.kRoot.m[11] };
    float afEye[3];
    float fFov;
    float fAspect;
    float fFar;
    float afAmbient[3];
    if (bCorrupt)
    {
        fFov = 45.0f * 3.14159265358979f / 180.0f;
        fAspect = 1.0f;
        fFar = 10000.0f;
        afEye[0] = afTarget[0];
        afEye[1] = afTarget[1] + 35.5f;
        afEye[2] = afTarget[2] + 15.0f;
        afAmbient[0] = afAmbient[1] = 0.05f;
        afAmbient[2] = 0.07f;
    }
    else if (bLoad)
    {
        float afMin[3] = { 0, 0, 0 };
        float afMax[3] = { 0, 0, 0 };
        for (int k = 0; k < 8; ++k)
        {
            const float afCorner[3] = { (k & 1) ? kModel.afBoxMax[0] : kModel.afBoxMin[0],
                                        (k & 2) ? kModel.afBoxMax[1] : kModel.afBoxMin[1],
                                        (k & 4) ? kModel.afBoxMax[2] : kModel.afBoxMin[2] };
            float afOut[3];
            GalacticMath::Transform(kInstance.kRoot, afCorner, afOut);
            for (int c = 0; c < 3; ++c)
            {
                afMin[c] = k && afMin[c] < afOut[c] ? afMin[c] : afOut[c];
                afMax[c] = k && afMax[c] > afOut[c] ? afMax[c] : afOut[c];
            }
        }
        float fLength = 0.0f;
        for (int c = 0; c < 3; ++c)
        {
            fLength += (afMax[c] - afMin[c]) * 0.5f * (afMax[c] - afMin[c]) * 0.5f;
        }
        fFov = atanf(0.5f);
        const float fDistance = 0.5f * sqrtf(fLength) / tanf(fFov * 0.5f);
        float afDirection[3] = { 0.0f, 0.75f, 0.55f };
        FocDatabase::GetFloatList(FocDatabase::TheConstants(), "Battle_Load_Planet_Direction", afDirection, 3);
        for (int c = 0; c < 3; ++c)
        {
            afEye[c] = afTarget[c] + afDirection[c] * fDistance;
        }
        fAspect = 1.0f;
        fFar = 10000.0f;
        afAmbient[0] = afAmbient[1] = 0.1f;
        afAmbient[2] = 0.13f;
        FocDatabase::GetFloatList(FocDatabase::TheConstants(), "Battle_Load_Planet_Ambient", afAmbient, 3);
    }
    else
    {
        fAspect = 4.0f / 3.0f;
        fFov = 2.0f * atanf(tanf(0.5f) / fAspect);
        fFar = 1000.0f;
        afEye[0] = afTarget[0];
        afEye[1] = afTarget[1] + 35.5f;
        afEye[2] = afTarget[2] + 15.0f;
        afAmbient[0] = afAmbient[1] = 0.05f;
        afAmbient[2] = 0.07f;
    }
    GalacticMaterial::Frame kFrame;
    memset(&kFrame, 0, sizeof(kFrame));
    LookAt(afEye, afTarget, fFov, fAspect, 1.0f, fFar, &kFrame.kViewProjection);
    memcpy(kFrame.afEye, afEye, sizeof(kFrame.afEye));
    kFrame.fTime = sfClock;
    const float afSun[3] = { -0.70710678f * 0.5f, -sqrtf(3.0f / 8.0f), 0.70710678f };
    GalacticMaterial::SetLight(&kFrame, afSun, 0.5f, afAmbient);

    RedDepthSurface* pDepth = 0;
    RedRenderer::pcCreateDepthSurface(kPortrait.uSize, kPortrait.uSize, &pDepth);
    if (!pDepth)
    {
        LOG(LogEaw, Error, "galactic portrait %s %u: no depth surface",
            FocDatabase::Name(spStart->akPlanets[kPortrait.iPlanet].uType), kPortrait.uSize);
        return;
    }
    RedViewport kOldViewport;
    RedRenderer::pcGetViewport(kOldViewport);
    RedTexture* const pOldTarget = RedRenderer::pcGetRenderTarget();
    RedDepthSurface* const pOldDepth = RedRenderer::pcGetDepthTarget();
    RedRenderer::pcSetRenderTarget(kPortrait.pTexture, pDepth);
    const RedColor kClear = bLoad      ? RedColor(157, 123, 49, 255)
                            : bCorrupt ? RedColor(126, 103, 44, 255)
                                       : RedColor(0, 0, 0, 255);
    RedRenderer::pcClear(7, kClear, 1.0f, 0);
    RedViewport kViewport = { 0.0f, 0.0f, 1.0f, 1.0f };
    if (bLoad)
    {
        PortraitViewport(kPortrait.uSize, &kViewport);
    }
    RedRenderer::pcSetViewport(kViewport);
    GalacticMaterial::Begin();
    RedRenderer::pcSetRenderState(D3DRS_COLORWRITEENABLE, 0x7);
    Pose(kInstance);
    const int iState = kModel.abAlt[1] ? 1 : 0;
    unsigned int uSubs = 0;
    for (unsigned int uPass = 0; uPass < 3; ++uPass)
    {
        for (unsigned int m = 0; m < kModel.uMeshes; ++m)
        {
            const Mesh& kMesh = kModel.pMeshes[m];
            if (!kMesh.uCount || !MeshShown(kInstance, kMesh, iState))
            {
                continue;
            }
            const Matrix* const pWorld = kMesh.iBone >= 0 && (unsigned int)kMesh.iBone < kModel.uBones
                                             ? &kInstance.pBoneWorld[kMesh.iBone]
                                             : &kInstance.kRoot;
            for (unsigned int u = 0; u < kMesh.uCount; ++u)
            {
                GalacticMaterial::Sub kSub = kModel.pSubs[kMesh.uFirst + u];
                if (kSub.eEffect >= GalacticMaterial::EffectCount)
                {
                    continue;
                }
                const unsigned int uOrder = GalacticMaterial::Opaque(kSub.eEffect)     ? 0
                                            : GalacticMaterial::Additive(kSub.eEffect) ? 2
                                                                                       : 1;
                if (uOrder != uPass)
                {
                    continue;
                }
                if (bInfo)
                {
                    kSub.afLightScale[0] = kSub.afLightScale[1] = kSub.afLightScale[2] = kSub.afLightScale[3] = 1.0f;
                }
                GalacticMaterial::Draw(kSub, *pWorld, 1.0f, uPass != 0 || kSub.eEffect == GalacticMaterial::EffectPlanet,
                                       kFrame);
                ++uSubs;
            }
        }
    }
    RedRenderer::pcSetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    GalacticMaterial::End();
    const bool bFirst = !kPortrait.bLogged;
    unsigned int uCentre = 0;
    const unsigned int uClear = ((unsigned int)kClear.r << 16) | ((unsigned int)kClear.g << 8) | kClear.b;
    const unsigned int uDrawn = bFirst ? PortraitPixels(kPortrait.pTexture, kPortrait.uSize, uClear, &uCentre) : 0;
    RedRenderer::pcSetRenderTarget(pOldTarget, pOldDepth);
    RedRenderer::pcSetViewport(kOldViewport);
    RedRenderer::pcReleaseDepthSurface(pDepth);
    kPortrait.bDrawn = true;
    const char* const pcPlanet = FocDatabase::Name(spStart->akPlanets[kPortrait.iPlanet].uType);
    if (!bFirst)
    {
        LOG(LogEaw, Inform, "galactic portrait %s %u redrawn after the render target was recreated", pcPlanet,
            kPortrait.uSize);
        return;
    }
    kPortrait.bLogged = true;
    if (uDrawn == ~0u)
    {
        LOG(LogEaw, Warning, "galactic portrait %s %u: %u submeshes drawn, the target could not be read back", pcPlanet,
            kPortrait.uSize, uSubs);
        return;
    }
    if (!uSubs || !uDrawn)
    {
        LOG(LogEaw, Warning, "galactic portrait %s %u empty: %u submeshes, %u pixels drawn", pcPlanet, kPortrait.uSize,
            uSubs, uDrawn);
        return;
    }
    LOG(LogEaw, Inform,
        "galactic portrait %s %u ok: %u submeshes, alt %d, eye %.3f %.3f %.3f, fov %.6f, %u of %u pixels drawn, "
        "centre %08x",
        pcPlanet, kPortrait.uSize, uSubs, iState, afEye[0], afEye[1], afEye[2], fFov, uDrawn,
        kPortrait.uSize * kPortrait.uSize, uCentre);
}

void __cdecl PortraitReset(ResetFlagsT eFlags)
{
    for (unsigned int i = 0; (eFlags & RESETFLAGS_CREATE_RESOURCES) && i < suPortraits; ++i)
    {
        spPortraits[i].bDrawn = false;
    }
}

void RenderPortraits()
{
    for (unsigned int i = 0; i < suPortraits; ++i)
    {
        PortraitTarget& k = spPortraits[i];
        if (!k.bDrawn && k.pTexture->pcGetD3DTexture())
        {
            RenderPortrait(k);
        }
    }
}

}

bool GalacticScene::Build(const FocCampaign::Start& kStart)
{
    memset(&skStats, 0, sizeof(skStats));
    sbLogged = false;
    sfClock = 0.0f;
    siSelected = -1;
    siMarker = -1;
    sbSynced = false;
    spStart = &kStart;
    suModelCap = kStart.uPlanets + 1 + kExtraModels;
    spModels = new Model[suModelCap];
    suModels = 0;
    spExtra = new Instance[kExtraModels];
    suExtra = 0;
    spInstances = new Instance[kStart.uPlanets + 1];
    suInstances = 0;
    suPortraitCap = kStart.uPlanets * 3;
    spPortraits = new PortraitTarget[suPortraitCap ? suPortraitCap : 1];
    suPortraits = 0;
    RedRenderer::pcRegisterResetFunction(&PortraitReset);
    const FocCampaign::Player* const pLocal = kStart.uLocal < kStart.uPlayers ? &kStart.akPlayers[kStart.uLocal] : 0;
    unsigned int uSubs = 0;
    unsigned int uMaxBones = 1;
    unsigned int uNormal = 0;
    unsigned int uAsteroid = 0;
    for (unsigned int i = 0; i < kStart.uPlanets; ++i)
    {
        const FocCampaign::Planet& kPlanet = kStart.akPlanets[i];
        if (!kPlanet.bBackground)
        {
            ++skStats.uPlanets;
        }
        const char* const pcTag = kPlanet.bDestroyed ? "Destroyed_Galactic_Model_Name" : "Galactic_Model_Name";
        const char* const pcModel = FocDatabase::Get(kPlanet.uType, pcTag);
        if (!pcModel || !pcModel[0])
        {
            LOG(LogEaw, Warning, "galactic scene: planet %s has no %s", FocDatabase::Name(kPlanet.uType), pcTag);
            continue;
        }
        if (!kPlanet.bBackground)
        {
            ++(kPlanet.bDestroyed || DestroyedModel(pcModel) ? uAsteroid : uNormal);
        }
        Model* const pModel = FindModel(pcModel);
        if (!pModel)
        {
            continue;
        }
        Instance& kInstance = spInstances[suInstances++];
        memset(&kInstance, 0, sizeof(kInstance));
        kInstance.iPlanet = (int)i;
        kInstance.pModel = pModel;
        kInstance.bBackground = kPlanet.bBackground;
        kInstance.bDestroyed = kPlanet.bDestroyed;
        kInstance.uLayer = kPlanet.bBackground || FocDatabase::GetBool(kPlanet.uType, "In_Background", false) ? 0
                           : FocDatabase::GetBool(kPlanet.uType, "In_Midground", false)     ? 1
                           : FocDatabase::GetBool(kPlanet.uType, "In_Midforeground", false) ? 2
                                                                                          : kMainLayer;
        kInstance.bDiscovered = !pLocal || pLocal->abDiscovered[i];
        kInstance.bFadeExcluded = FocDatabase::GetBool(kPlanet.uType, "Exclude_From_Distance_Fade", false);
        kInstance.bAnimate = FocDatabase::GetBool(kPlanet.uType, "Loop_Idle_Anim_00", false) && pModel->bIdle;
        kInstance.fRate = FocDatabase::GetFloat(kPlanet.uType, "Idle_Anim_00_Rate_Mod", 1.0f);
        Place(kPlanet.afPos, FocDatabase::GetFloat(kPlanet.uType, "Scale_Factor", 1.0f), &kInstance.kRoot);
        kInstance.fRadius = Radius(kInstance.kRoot, pModel->afHalf);
        const unsigned int uBones = pModel->uBones ? pModel->uBones : 1;
        uMaxBones = uBones > uMaxBones ? uBones : uMaxBones;
        kInstance.pBoneWorld = new Matrix[uBones];
        kInstance.pbBoneVisible = new bool[uBones];
        kInstance.pucDone = new unsigned char[uBones];
        skStats.uIdle += kInstance.bAnimate ? 1 : 0;
        uSubs += pModel->uSubs;
    }
    Model* const pSelection = FindModel(kSelectionModel);
    if (pSelection)
    {
        siMarker = (int)suInstances;
        Instance& kInstance = spInstances[suInstances++];
        memset(&kInstance, 0, sizeof(kInstance));
        kInstance.iPlanet = -1;
        kInstance.pModel = pSelection;
        kInstance.uLayer = kMainLayer;
        kInstance.bDiscovered = true;
        kInstance.bMarker = true;
        kInstance.bFadeExcluded = true;
        kInstance.bAnimate = pSelection->bIdle;
        kInstance.fRate = 1.0f;
        GalacticMath::Identity(&kInstance.kRoot);
        const unsigned int uBones = pSelection->uBones ? pSelection->uBones : 1;
        uMaxBones = uBones > uMaxBones ? uBones : uMaxBones;
        kInstance.pBoneWorld = new Matrix[uBones];
        kInstance.pbBoneVisible = new bool[uBones];
        kInstance.pucDone = new unsigned char[uBones];
        uSubs += pSelection->uSubs;
    }
    const int iHome = pLocal ? pLocal->iHome : -1;
    SetSelected(iHome >= 0 && (unsigned int)iHome < kStart.uPlanets ? iHome : -1);
    skStats.uInstances = suInstances - (siMarker >= 0 ? 1 : 0);
    skStats.uModels = suModels;
    suTransparentCap = uSubs ? uSubs : 1;
    spTransparent = new Transparent[suTransparentCap];
    spScratch = new Bone[uMaxBones];
    suScratch = uMaxBones;

    const FocDatabase::Object uConstants = FocDatabase::TheConstants();
    float afAngle[3] = { 0.0f, 160.0f, 58.0f };
    FocDatabase::GetFloatList(uConstants, "Galactic_Zoom_Out_Light_Angle", afAngle, 3);
    memcpy(safLightOut, afAngle, sizeof(safLightOut));
    memcpy(safLightIn, afAngle, sizeof(safLightIn));
    FocDatabase::GetFloatList(uConstants, "Galactic_Zoom_In_Light_Angle", safLightIn, 3);
    sfLightLevel = kOverviewLight;
    FocDatabase::GetFloatList(uConstants, "Galactic_Zoom_Light_Level", &sfLightLevel, 1);
    sfStationRate = 0.04f;
    FocDatabase::GetFloatList(uConstants, "Galactic_Zoom_In_Station_Rotation", &sfStationRate, 1);
    sdStationClock = 0.0;
    sfStationAngle = 0.0f;
    skStation.bShown = false;
    skStation.iPlanet = skStation.iModel = -1;
    skStation.acType[0] = 0;
    sfLightBlend = -1.0f;
    sbBuilt = true;
    SetZoom(0.0f, 0.0f);
    const GalacticMaterial::Counts& kCounts = GalacticMaterial::GetCounts();
    LOG(LogEaw, Inform,
        "galactic scene: planets %u instances %u models %u idle %u subs %u skipped %u unknown shaders %u textures %u "
        "missing textures %u upload failures %u",
        skStats.uPlanets, skStats.uInstances, suModels, skStats.uIdle, kCounts.uSubs, kCounts.uSkipped, kCounts.uUnknown,
        kCounts.uTextures, kCounts.uMissingTextures, kCounts.uUploadFailures);
    LOG(LogEaw, Inform, "galactic planets: normal %u asteroid %u", uNormal, uAsteroid);
    GalacticRoutes::Build(kStart);
    GalacticParticles::Begin(kStart);
    suParticleFrame = GalacticClock::ModeFrame();
    GalacticMarkers::Build(kStart, RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    LOG(LogEaw, Inform, "galactic selection: model %s %s, selected %s at start", kSelectionModel,
        siMarker >= 0 ? "loaded" : "missing",
        siSelected >= 0 ? FocDatabase::Name(kStart.akPlanets[siSelected].uType) : "none");
    return true;
}

void GalacticScene::Release()
{
    GalacticRoutes::Release();
    GalacticParticles::End();
    GalacticMarkers::Release();
    for (unsigned int i = 0; i < suPortraits; ++i)
    {
        delete spPortraits[i].pTexture;
    }
    delete[] spPortraits;
    RedRenderer::pcUnregisterResetFunction(&PortraitReset);
    spPortraits = 0;
    suPortraits = suPortraitCap = 0;
    for (unsigned int i = 0; i < suInstances; ++i)
    {
        delete[] spInstances[i].pBoneWorld;
        delete[] spInstances[i].pbBoneVisible;
        delete[] spInstances[i].pucDone;
    }
    for (unsigned int i = 0; i < suExtra; ++i)
    {
        delete[] spExtra[i].pBoneWorld;
        delete[] spExtra[i].pbBoneVisible;
        delete[] spExtra[i].pucDone;
    }
    delete[] spExtra;
    spExtra = 0;
    suExtra = suScratch = 0;
    for (unsigned int i = 0; i < suModels; ++i)
    {
        Model& kModel = spModels[i];
        for (unsigned int s = 0; kModel.pSubs && s < kModel.uSubs; ++s)
        {
            GalacticMaterial::Release(&kModel.pSubs[s]);
        }
        delete[] kModel.pSubs;
        delete[] kModel.pMeshes;
        delete[] kModel.pBones;
        delete[] kModel.aiTrackBones;
        if (kModel.bIdle)
        {
            FocAla::Free(&kModel.kIdle);
        }
    }
    delete[] spModels;
    delete[] spInstances;
    delete[] spTransparent;
    delete[] spScratch;
    spScratch = 0;
    spModels = 0;
    spInstances = 0;
    spTransparent = 0;
    suModels = suModelCap = suInstances = suTransparentCap = 0;
    siMarker = -1;
    spStart = 0;
    sbBuilt = false;
}

void GalacticScene::Update(float fDeltaSeconds)
{
    if (!sbBuilt || !(fDeltaSeconds > 0.0f))
    {
        return;
    }
    SyncKnowledge();
    sfClock = fmodf(sfClock + fDeltaSeconds, kClockWrap);
    GalacticRoutes::Update(fDeltaSeconds);
    const unsigned int uModeFrame = GalacticClock::ModeFrame();
    const unsigned int uAdvanced = uModeFrame >= suParticleFrame ? uModeFrame - suParticleFrame : 0;
    suParticleFrame = uModeFrame;
    GalacticParticles::Update((float)uAdvanced / (float)GalacticClock::kLogicFps, GalacticClock::Paused());
    const float fAdvances = StationAdvance((double)fDeltaSeconds);
    RefreshStation();
    if (skStation.bShown && skStation.iModel >= 0 && fAdvances > 0.0f)
    {
        sfStationAngle += fAdvances * (float)kStationFps / 1000.0f * sfStationRate;
        ++skStation.uAdvances;
    }
    for (unsigned int i = 0; i < suInstances; ++i)
    {
        Instance& kInstance = spInstances[i];
        if (!kInstance.bAnimate)
        {
            continue;
        }
        const FocAla::Anim& a = kInstance.pModel->kIdle;
        const float fEnd = (float)(a.uFrames > 2 ? a.uFrames - 1 : 1) / a.fFps;
        kInstance.fTime = fmodf(kInstance.fTime + fDeltaSeconds * kInstance.fRate, fEnd);
    }
}

const GalacticMath::Matrix& GalacticScene::ViewProjection()
{
    return skFrame.kViewProjection;
}

void GalacticScene::Draw(unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt)
    {
        return;
    }
    skStats.uPlanetsDrawn = 0;
    skStats.uSubsDrawn = 0;
    RenderPortraits();
    GalacticCamera::Eye(skFrame.afEye);
    skFrame.fTime = sfClock;
    GalacticMaterial::Begin();
    for (unsigned int uLayer = 0; uLayer < kLayers; ++uLayer)
    {
        DrawLayer(uLayer, uWidth, uHeight);
        if (uLayer == 0)
        {
            RedRenderer::pcClear(RED_CLEAR_ZBUFFER, RedColor::BLACK, 1.0f, 0);
        }
        else if (uLayer != kMainLayer)
        {
            GalacticParticles::Draw(uLayer);
            GalacticMaterial::Begin();
        }
    }
    if (skStation.bShown && skStation.iModel >= 0)
    {
        const float c = cosf(sfStationAngle);
        const float s = sinf(sfStationAngle);
        Matrix kRoot = skStation.kAt;
        kRoot.m[0] = c;
        kRoot.m[1] = -s;
        kRoot.m[4] = s;
        kRoot.m[5] = c;
        const float afWhite[3] = { 1.0f, 1.0f, 1.0f };
        GalacticScene::DrawModel(skStation.iModel, kRoot, afWhite);
    }
    GalacticRoutes::Draw(skFrame.kViewProjection);
    GalacticParticles::Draw(kMainLayer);
    GalacticMarkers::Draw(skFrame.kViewProjection, uWidth, uHeight, siSelected, SelectionShown());
    GalacticMaterial::End();
    if (!sbLogged)
    {
        sbLogged = true;
        LOG(LogEaw, Inform, "galactic scene draw %ux%u: planets drawn %u of %u, submeshes %u", uWidth, uHeight,
            skStats.uPlanetsDrawn, skStats.uPlanets, skStats.uSubsDrawn);
    }
}

const GalacticScene::Stats& GalacticScene::GetStats()
{
    return skStats;
}

bool GalacticScene::SetSelected(int iPlanet)
{
    if (iPlanet >= 0 && GalacticFog::Running() && !GalacticMarkers::Discovered((unsigned int)iPlanet))
    {
        return false;
    }
    if (iPlanet != siSelected && siMarker >= 0)
    {
        spInstances[siMarker].fTime = 0.0f;
    }
    siSelected = iPlanet;
    TintSelection();
    return true;
}

void GalacticScene::RefreshOwners()
{
    if (!spStart)
    {
        return;
    }
    RefreshDestroyed();
    GalacticMarkers::Refresh();
    GalacticRoutes::Refresh(*spStart);
    TintSelection();
}

bool GalacticScene::HasAlt(unsigned int uPlanet, int iAlt)
{
    for (unsigned int i = 0; i < suInstances; ++i)
    {
        if (spInstances[i].iPlanet == (int)uPlanet)
        {
            return iAlt >= 0 && (unsigned int)iAlt < kAltStates && spInstances[i].pModel->abAlt[iAlt];
        }
    }
    return false;
}

int GalacticScene::GetSelected()
{
    return siSelected;
}

bool GalacticScene::PlanetBounds(float afMin[2], float afMax[2])
{
    bool bAny = false;
    for (unsigned int i = 0; sbBuilt && i < suInstances; ++i)
    {
        const Instance& kInstance = spInstances[i];
        if (kInstance.iPlanet < 0 || kInstance.bBackground)
        {
            continue;
        }
        const Model& kModel = *kInstance.pModel;
        for (int k = 0; k < 8; ++k)
        {
            const float afCorner[3] = { (k & 1) ? kModel.afBoxMax[0] : kModel.afBoxMin[0],
                                        (k & 2) ? kModel.afBoxMax[1] : kModel.afBoxMin[1],
                                        (k & 4) ? kModel.afBoxMax[2] : kModel.afBoxMin[2] };
            float afOut[3];
            GalacticMath::Transform(kInstance.kRoot, afCorner, afOut);
            for (int c = 0; c < 2; ++c)
            {
                afMin[c] = bAny && afMin[c] < afOut[c] ? afMin[c] : afOut[c];
                afMax[c] = bAny && afMax[c] > afOut[c] ? afMax[c] : afOut[c];
            }
            bAny = true;
        }
    }
    return bAny;
}

float GalacticScene::FocusRadius(int iPlanet)
{
    for (unsigned int i = 0; sbBuilt && i < suInstances; ++i)
    {
        if (spInstances[i].iPlanet == iPlanet)
        {
            return kPlanetRadius * FocDatabase::GetFloat(spStart->akPlanets[iPlanet].uType, "Scale_Factor", 1.0f);
        }
    }
    return 0.0f;
}

int GalacticScene::Pick(float fX, float fY, unsigned int uWidth, unsigned int uHeight)
{
    if (!sbBuilt || !spStart)
    {
        return -1;
    }
    float afOrigin[3];
    float afDir[3];
    GalacticCamera::Ray(fX, fY, uWidth, uHeight, afOrigin, afDir);
    int iBest = -1;
    float fBest = 0.0f;
    for (unsigned int i = 0; i < spStart->uPlanets; ++i)
    {
        const FocCampaign::Planet& kPlanet = spStart->akPlanets[i];
        if (kPlanet.bBackground || !kPlanet.bSelectable)
        {
            continue;
        }
        float fRadius = FocDatabase::GetFloat(kPlanet.uType, "Mouse_Collide_Override_Sphere_Radius", 0.0f);
        if (!(fRadius > 0.0f))
        {
            fRadius = FocDatabase::GetFloat(kPlanet.uType, "Scale_Factor", 1.0f) * kPlanetRadius;
        }
        const float afTo[3] = { kPlanet.afPos[0] - afOrigin[0], kPlanet.afPos[1] - afOrigin[1],
                                kPlanet.afPos[2] - afOrigin[2] };
        const float fAlong = afTo[0] * afDir[0] + afTo[1] * afDir[1] + afTo[2] * afDir[2];
        const float fMiss = afTo[0] * afTo[0] + afTo[1] * afTo[1] + afTo[2] * afTo[2] - fAlong * fAlong;
        const float fDisc = fRadius * fRadius - fMiss;
        if (fDisc < 0.0f)
        {
            continue;
        }
        const float fRoot = sqrtf(fDisc);
        const float fHit = fAlong - fRoot >= 0.0f ? fAlong - fRoot : fAlong + fRoot;
        if (fHit >= 0.0f && (iBest < 0 || fHit < fBest))
        {
            iBest = (int)i;
            fBest = fHit;
        }
    }
    return iBest;
}

void GalacticScene::SetZoom(float fBlend, float fLight)
{
    GalacticRoutes::SetZoom(fBlend);
    if (!sbBuilt || fLight == sfLightBlend)
    {
        return;
    }
    sfLightBlend = fLight;
    const float q = fLight < 0.0f ? 0.0f : fLight > 1.0f ? 1.0f : fLight;
    const float fHeading = (safLightOut[1] + (safLightIn[1] - safLightOut[1]) * q) * kPi / 180.0f;
    const float fElevation = (safLightOut[2] + (safLightIn[2] - safLightOut[2]) * q) * kPi / 180.0f;
    const float afSun[3] = { sinf(fHeading) * cosf(fElevation), -cosf(fHeading) * cosf(fElevation), sinf(fElevation) };
    GalacticMaterial::SetLight(&skFrame, afSun, kOverviewLight + (sfLightLevel - kOverviewLight) * q, 0.05f);
}

int GalacticScene::AddModel(const char* pcName)
{
    if (!sbBuilt || !pcName || !pcName[0])
    {
        return -1;
    }
    Model* const pModel = FindModel(pcName);
    if (!pModel)
    {
        return -1;
    }
    for (unsigned int i = 0; i < suExtra; ++i)
    {
        if (spExtra[i].pModel == pModel)
        {
            return (int)i;
        }
    }
    if (suExtra >= kExtraModels)
    {
        LOG(LogEaw, Warning, "galactic scene: model %s not added, %u extra models in use", pcName, suExtra);
        return -1;
    }
    Instance& kInstance = spExtra[suExtra];
    memset(&kInstance, 0, sizeof(kInstance));
    kInstance.iPlanet = -1;
    kInstance.pModel = pModel;
    kInstance.uLayer = kMainLayer;
    kInstance.bDiscovered = true;
    kInstance.fRate = 1.0f;
    GalacticMath::Identity(&kInstance.kRoot);
    const unsigned int uBones = pModel->uBones ? pModel->uBones : 1;
    kInstance.pBoneWorld = new Matrix[uBones];
    kInstance.pbBoneVisible = new bool[uBones];
    kInstance.pucDone = new unsigned char[uBones];
    if (uBones > suScratch)
    {
        delete[] spScratch;
        spScratch = new Bone[uBones];
        suScratch = uBones;
    }
    char acEffects[64];
    unsigned int uUsed = 0;
    acEffects[0] = 0;
    for (unsigned int s = 0; s < pModel->uSubs; ++s)
    {
        const int iWrote = _snprintf(acEffects + uUsed, sizeof(acEffects) - uUsed, s ? ",%d" : "%d",
                                     (int)pModel->pSubs[s].eEffect);
        if (iWrote < 0 || (unsigned int)iWrote >= sizeof(acEffects) - uUsed)
        {
            break;
        }
        uUsed += (unsigned int)iWrote;
    }
    acEffects[uUsed] = 0;
    LOG(LogEaw, Inform, "galactic scene: extra model %u %s subs %u effects %s half %.2f %.2f %.2f", suExtra, pcName,
        pModel->uSubs, acEffects, pModel->afHalf[0], pModel->afHalf[1], pModel->afHalf[2]);
    return (int)suExtra++;
}

void GalacticScene::DrawModel(int iModel, const GalacticMath::Matrix& kRoot, const float afTeam[3])
{
    if (!sbBuilt || iModel < 0 || (unsigned int)iModel >= suExtra)
    {
        return;
    }
    Instance& kInstance = spExtra[iModel];
    Model& kModel = *kInstance.pModel;
    kInstance.kRoot = kRoot;
    kInstance.fRadius = Radius(kRoot, kModel.afHalf);
    Pose(kInstance);
    const float fFade = DistanceFade(kInstance, skFrame.afEye);
    for (unsigned int uPass = 0; uPass < 3; ++uPass)
    {
        for (unsigned int m = 0; m < kModel.uMeshes; ++m)
        {
            const Mesh& kMesh = kModel.pMeshes[m];
            if (!kMesh.uCount || !MeshShown(kInstance, kMesh, 0))
            {
                continue;
            }
            const Matrix* const pWorld = kMesh.iBone >= 0 && (unsigned int)kMesh.iBone < kModel.uBones
                                             ? &kInstance.pBoneWorld[kMesh.iBone]
                                             : &kInstance.kRoot;
            for (unsigned int s = 0; s < kMesh.uCount; ++s)
            {
                const GalacticMaterial::Sub& kSub = kModel.pSubs[kMesh.uFirst + s];
                if (kSub.eEffect >= GalacticMaterial::EffectCount)
                {
                    continue;
                }
                const unsigned int uOrder = GalacticMaterial::Opaque(kSub.eEffect)     ? 0
                                            : GalacticMaterial::Additive(kSub.eEffect) ? 2
                                                                                       : 1;
                if (uOrder == uPass)
                {
                    GalacticMaterial::Sub kTeamSub = kSub;
                    kTeamSub.afColorization[0] = afTeam[0];
                    kTeamSub.afColorization[1] = afTeam[1];
                    kTeamSub.afColorization[2] = afTeam[2];
                    kTeamSub.afColorization[3] = 1.0f;
                    GalacticMaterial::Draw(kTeamSub, *pWorld, fFade, uPass != 0, skFrame);
                }
            }
        }
    }
}

float GalacticScene::PlanetExtentX(unsigned int uPlanet)
{
    for (unsigned int i = 0; sbBuilt && i < suInstances; ++i)
    {
        if (spInstances[i].iPlanet == (int)uPlanet)
        {
            return spInstances[i].pModel->afHalf[0] *
                   FocDatabase::GetFloat(spStart->akPlanets[uPlanet].uType, "Scale_Factor", 1.0f);
        }
    }
    return 0.0f;
}

RedTexture* GalacticScene::Portrait(unsigned int uPlanet, unsigned int uSize)
{
    if (!sbBuilt || (uSize != 512 && uSize != 256 && uSize != 128) || !PlanetInstance((int)uPlanet))
    {
        return 0;
    }
    for (unsigned int i = 0; i < suPortraits; ++i)
    {
        if (spPortraits[i].iPlanet == (int)uPlanet && spPortraits[i].uSize == uSize)
        {
            return spPortraits[i].pTexture;
        }
    }
    const char* const pcPlanet = FocDatabase::Name(spStart->akPlanets[uPlanet].uType);
    if (suPortraits >= suPortraitCap)
    {
        LOG(LogEaw, Warning, "galactic portrait %s %u refused, %u portraits in use", pcPlanet, uSize, suPortraits);
        return 0;
    }
    RedTexture* const pTexture =
        new RedTexture(uSize, uSize, RED_FMT_A8R8G8B8, 1, RED_USAGE_RENDERTARGET, RED_POOL_DEFAULT, 0);
    if (!pTexture->pcGetD3DTexture())
    {
        LOG(LogEaw, Error, "galactic portrait %s %u: the render target was not created", pcPlanet, uSize);
        delete pTexture;
        return 0;
    }
    PortraitTarget& k = spPortraits[suPortraits++];
    k.iPlanet = (int)uPlanet;
    k.uSize = uSize;
    k.pTexture = pTexture;
    k.bDrawn = false;
    k.bLogged = false;
    return pTexture;
}

bool GalacticScene::SkinPose(const FocAlo::Model& kAlo, const FocAla::Anim* pAnim, const int* aiTrackBones,
                             float fSeconds, GalacticMath::Matrix* akSkin)
{
    if (kAlo.uBones > kMaxSkinBones)
    {
        return false;
    }
    for (unsigned int i = 0; i < kAlo.uBones; ++i)
    {
        Bone& b = sakSkinRest[i];
        GalacticMath::Identity(&b.kRest);
        memcpy(b.kRest.m, kAlo.pBones[i].afMatrix, sizeof(kAlo.pBones[i].afMatrix));
        b.iParent = kAlo.pBones[i].iParent;
        b.bVisible = kAlo.pBones[i].bVisible;
        Decompose(b.kRest, b.afPos, b.afQuat, b.afScale);
        sakSkinPose[i] = b;
    }
    if (pAnim && aiTrackBones && pAnim->uFrames && pAnim->fFps > 0.0f)
    {
        const float fLast = (float)(pAnim->uFrames - 1);
        const float f = fminf(fmaxf(fSeconds * pAnim->fFps, 0.0f), fLast);
        const unsigned int f0 = (unsigned int)floorf(f);
        const unsigned int f1 = f0 + 1 < pAnim->uFrames ? f0 + 1 : f0;
        const float k = f - floorf(f);
        for (unsigned int i = 0; i < pAnim->uTracks; ++i)
        {
            const int iBone = aiTrackBones[i];
            if (iBone >= 0 && (unsigned int)iBone < kAlo.uBones)
            {
                SampleTrack(pAnim->pTracks[i], f0, f1, k, sakSkinPose[iBone]);
            }
        }
    }
    Model kRest;
    memset(&kRest, 0, sizeof(kRest));
    kRest.uBones = kAlo.uBones;
    Model kPosed = kRest;
    kRest.pBones = sakSkinRest;
    kPosed.pBones = sakSkinPose;
    unsigned char aucRest[kMaxSkinBones] = {};
    unsigned char aucPose[kMaxSkinBones] = {};
    for (unsigned int i = 0; i < kAlo.uBones; ++i)
    {
        BindWorld(kRest, i, sakSkinRestWorld, aucRest);
        BindWorld(kPosed, i, sakSkinPoseWorld, aucPose);
    }
    for (unsigned int i = 0; i < kAlo.uBones; ++i)
    {
        Matrix kInverse;
        InverseAffine(sakSkinRestWorld[i], &kInverse);
        GalacticMath::Multiply(sakSkinPoseWorld[i], kInverse, &akSkin[i]);
    }
    return true;
}
