#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "GalacticScene.h"

#include "GalacticCamera.h"
#include "GalacticMarkers.h"
#include "GalacticMaterial.h"
#include "GalacticRoutes.h"

#include "EawFL/FocAla.h"
#include "EawFL/FocAlo.h"
#include "EawFL/FocDatabase.h"
#include "EawFL/FocVfs.h"
#include "EawFL/GalacticSim.h"
#include "RedEngineFL/Graphics/PC/pcRedRenderer.h"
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
int siSelected = -1;
int siMarker = -1;
const FocCampaign::Start* spStart;
GalacticScene::Stats skStats;
bool sbBuilt;
bool sbLogged;
float safLightOut[3];
float safLightIn[3];
float sfLightLevel;
float sfLightBlend = -1.0f;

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
            const FocAla::Track& t = a.pTracks[i];
            Bone& b = pLocal[iBone];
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
    const int iState = kInstance.bDiscovered ? 0 : 2;
    return kInstance.pModel->abAlt[iState] ? iState : 0;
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
    return siMarker >= 0 && spStart && siSelected >= 0 && FocCampaign::Discovered(*spStart, (unsigned int)siSelected);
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

}

bool GalacticScene::Build(const FocCampaign::Start& kStart)
{
    memset(&skStats, 0, sizeof(skStats));
    sbLogged = false;
    sfClock = 0.0f;
    siSelected = -1;
    siMarker = -1;
    spStart = &kStart;
    suModelCap = kStart.uPlanets + 1 + kExtraModels;
    spModels = new Model[suModelCap];
    suModels = 0;
    spExtra = new Instance[kExtraModels];
    suExtra = 0;
    spInstances = new Instance[kStart.uPlanets + 1];
    suInstances = 0;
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
    GalacticMarkers::Build(kStart, RedRenderer::m_d3dpp.BackBufferWidth, RedRenderer::m_d3dpp.BackBufferHeight);
    LOG(LogEaw, Inform, "galactic selection: model %s %s, selected %s at start", kSelectionModel,
        siMarker >= 0 ? "loaded" : "missing",
        siSelected >= 0 ? FocDatabase::Name(kStart.akPlanets[siSelected].uType) : "none");
    return true;
}

void GalacticScene::Release()
{
    GalacticRoutes::Release();
    GalacticMarkers::Release();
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
    sfClock = fmodf(sfClock + fDeltaSeconds, kClockWrap);
    GalacticRoutes::Update(fDeltaSeconds);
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
    }
    GalacticRoutes::Draw(skFrame.kViewProjection);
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

void GalacticScene::SetSelected(int iPlanet)
{
    if (iPlanet != siSelected && siMarker >= 0)
    {
        spInstances[siMarker].fTime = 0.0f;
    }
    siSelected = iPlanet;
    TintSelection();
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
