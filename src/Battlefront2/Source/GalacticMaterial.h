#pragma once

#include "EawFL/FocAlo.h"

class RedTexture;
struct RedGpuVertexBuffer;
struct RedGpuIndexBuffer;

namespace GalacticMath
{
struct Matrix
{
    float m[16];
};

void Identity(Matrix* pOut);
void Multiply(const Matrix& kA, const Matrix& kB, Matrix* pOut);
void Transform(const Matrix& kM, const float afIn[3], float afOut[3]);
void Rotate(const Matrix& kM, const float afIn[3], float afOut[3]);
bool InverseRotate(const Matrix& kM, const float afIn[3], float afOut[3]);
void Normalize(float af[3]);
}

namespace GalacticMaterial
{
enum Effect
{
    EffectPlanet,
    EffectMeshAlpha,
    EffectMeshAdditive,
    EffectMeshAdditiveVColor,
    EffectMeshGloss,
    EffectMeshBumpColorize,
    EffectMeshGlossColorize,
    EffectCount,
    EffectSkip,
    EffectUnknown
};

struct Sub
{
    Effect eEffect;
    RedGpuVertexBuffer* pVertices;
    RedGpuIndexBuffer* pIndices;
    unsigned int uStride;
    unsigned int uVertices;
    unsigned int uPrimitives;
    RedTexture* apTexture[4];
    float afEmissive[4];
    float afDiffuse[4];
    float afSpecular[4];
    float afAtmosphere[4];
    float afCityColor[4];
    float afColor[4];
    float afColorization[4];
    float afUvScroll[4];
    float afUvOffset[4];
    float afLightScale[4];
    float fAtmospherePower;
    float fCloudScroll;
};

struct Frame
{
    GalacticMath::Matrix kViewProjection;
    float afEye[3];
    float afSun[3];
    float fSunIntensity;
    float afAmbient[3];
    float fTime;
    float aafSphFill[12][4];
    float aafSphAll[12][4];
};

struct Counts
{
    unsigned int uSubs;
    unsigned int uSkipped;
    unsigned int uUnknown;
    unsigned int uTextures;
    unsigned int uMissingTextures;
    unsigned int uUploadFailures;
};

struct PrimVertex
{
    float afPos[3];
    unsigned int uColor;
    float afUv[2];
};

enum PrimFilter
{
    PrimLinear,
    PrimAnisotropic
};

bool Init();
void Shutdown();
const Counts& GetCounts();

RedTexture* LoadTexture(const char* pcName);
RedTexture* White();
unsigned int Color(float fR, float fG, float fB, float fA);
void ScreenProjection(unsigned int uWidth, unsigned int uHeight, GalacticMath::Matrix* pOut);
void DrawPrims(bool bAdditive, bool bDepthTest, PrimFilter eFilter, const GalacticMath::Matrix& kWvp,
               RedTexture* pTexture, const PrimVertex* pVertices, unsigned int uTriangles, bool bOpaque = false,
               bool bWrap = false);

Effect Classify(const FocAlo::Text& kShader);
bool Opaque(Effect eEffect);
bool Additive(Effect eEffect);
bool Upload(const FocAlo::Model& kModel, const FocAlo::SubMesh& kSub, Sub* pOut);
void Release(Sub* pSub);

void SetLight(Frame* pFrame, const float afSun[3], float fSunIntensity, float fAmbient);
void SetLight(Frame* pFrame, const float afSun[3], float fSunIntensity, const float afAmbient[3]);
void Begin();
void Draw(const Sub& kSub, const GalacticMath::Matrix& kWorld, float fFade, bool bCullBack, const Frame& kFrame);
void End();
}
