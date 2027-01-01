#pragma once

#include <stddef.h>

namespace FocAlo
{
struct Text
{
    const char* pc;
    unsigned int u;
};

enum ParamType
{
    ParamInt = 0x10102,
    ParamFloat = 0x10103,
    ParamFloat3 = 0x10104,
    ParamTexture = 0x10105,
    ParamFloat4 = 0x10106
};

const unsigned int kVertexPosition = 0;
const unsigned int kVertexNormal = 12;
const unsigned int kVertexUv = 24;
const unsigned int kVertexTangent = 56;
const unsigned int kVertexBinormal = 68;
const unsigned int kVertexColor = 80;
const unsigned int kVertexSkinIndex128 = 96;
const unsigned int kVertexSkinIndex144 = 112;
const unsigned int kVertexSkinWeightAfterIndex = 16;

const unsigned int kTrackCount = 7;
const unsigned int kTrackSamples = 32;

struct Param
{
    Text kName;
    unsigned int uType;
    int iValue;
    float afValue[4];
    Text kTexture;
};

struct Bone
{
    Text kName;
    int iParent;
    bool bVisible;
    unsigned int uBillboard;
    float afMatrix[12];
};

struct SubMesh
{
    bool bMaterial;
    Text kShader;
    unsigned int uFirstParam;
    unsigned int uParams;
    Text kFormat;
    unsigned int uVertices;
    unsigned int uPrimitives;
    unsigned int uStride;
    const unsigned char* pVertices;
    const unsigned char* pIndices;
    unsigned int uIndices;
    const unsigned char* pBoneMap;
    unsigned int uBoneMap;
};

struct Mesh
{
    Text kName;
    bool bHidden;
    bool bCollision;
    float afBox[6];
    int iBone;
    unsigned int uFirstSub;
    unsigned int uSubs;
};

struct Proxy
{
    Text kName;
    int iBone;
    bool bHidden;
    bool bAltDecreaseStayHidden;
};

struct Group
{
    unsigned int uType;
    float afMin[3];
    float afMax[3];
    float fCube;
    float fSphereRadius;
    bool bSphereEdge;
    float fCylinderRadius;
    bool bCylinderEdge;
    float fCylinderHeight;
    float afPoint[3];
};

struct Emitter
{
    Text kName;
    Text kTexture;
    unsigned int uBlend;
    bool bBurst;
    bool bObjectSpace;
    float fRadialSpeed;
    float afAccel[3];
    float fRadialAccel;
    float fGravity;
    float fLifetime;
    unsigned int uTextures;
    float fRandScale;
    float fRandLife;
    unsigned int uIndex;
    float fRandRot;
    bool bRandRotDir;
    float fDelay;
    float fBurstDelay;
    unsigned int uPerBurst;
    unsigned int uBursts;
    unsigned int uPerSecond;
    float afRandColor[4];
    bool bGreyRand;
    bool bWorldOriented;
    float fSkipTime;
    float fFreezeTime;
    unsigned int uEmitMode;
    bool bHeat;
    bool bWeather;
    float fWeatherCube;
    float fWeatherFadeStart;
    float fWeatherFadeLength;
    float fWeatherOffset;
    bool bStretch;
    float fStretchFactor;
    bool bWind;
    bool bWindDisturb;
    bool bNoDepth;
    bool bStaticRot;
    bool bInherit;
    float fInheritFraction;
    int iLinkDeath;
    int iLinkLife;
    Group kVelocity;
    Group kPosition;
    float aafTracks[kTrackCount][kTrackSamples];
    bool bSlave;
    float fMaxSpeed;
    unsigned int uGrid;
    float fInterval;
    bool bShortEffect;
    int iTrail;
};

struct Model
{
    void* pFile;
    size_t uSize;
    Bone* pBones;
    unsigned int uBones;
    Mesh* pMeshes;
    unsigned int uMeshes;
    SubMesh* pSubs;
    unsigned int uSubs;
    Param* pParams;
    unsigned int uParams;
    Proxy* pProxies;
    unsigned int uProxies;
    unsigned int uLights;
    bool bParticle;
    Text kParticleName;
    bool bParticleLeave;
    Emitter* pEmitters;
    unsigned int uEmitters;
};

bool Resolve(const char* pcName, char* acKey, size_t uSize);
bool Load(const char* pcKey, Model* pModel);
bool Parse(void* pFile, size_t uSize, const char* pcName, Model* pModel);
void Free(Model* pModel);

bool Equal(const Text& kText, const char* pcString);
bool EqualNoCase(const Text& kText, const char* pcString);
bool Copy(const Text& kText, char* acOut, size_t uSize);
int BoneByName(const Model& kModel, const Text& kName);
int MeshAlt(const Model& kModel, unsigned int uMesh);
bool LodKept(const Model& kModel, unsigned int uMesh);
bool CollisionHalfZ(const Model& kModel, float* pfOut);
}
