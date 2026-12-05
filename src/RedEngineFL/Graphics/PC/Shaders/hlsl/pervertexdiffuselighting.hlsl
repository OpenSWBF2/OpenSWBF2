#include "common.hlsli"

sampler2D g_sSpot : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sShadow : register(ps, s1) : register(ps_5_0, t1);
float4 g_vSpotColor : register(ps, c0);

struct PerVertexColorVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float fFog : FOG;
};

struct PerVertexTwoColorVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
#ifdef RED_SM5
    float fFog : FOG;
#endif
    float4 vColor1 : COLOR1;
#ifndef RED_SM5
    float fFog : FOG;
#endif
};

struct PerVertexSpotVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

float3 PerVertexAmbient(float3 vWorldNormal, float4 vColor)
{
    float fUp = vWorldNormal.y * -g_vConst0.y + g_vConst0.y;
    float3 vAmbient = g_avAmbient[1].xyz * fUp + (g_avAmbient[0].xyz * -fUp + g_avAmbient[0].xyz);
    return vAmbient + VsStaticLighting(vColor).xyz;
}

float3 PerVertexDirectional(float3 vSum, float3 vWorldNormal)
{
    float fFirst = max(dot(vWorldNormal, -g_avDirectional[1].xyz), g_vConst0.x);
    vSum = fFirst * g_avDirectional[0].xyz + vSum;
    float fSecond = max(dot(vWorldNormal, -g_avDirectional[3].xyz), g_vConst0.x);
    return fSecond * g_avDirectional[2].xyz + vSum;
}

float3 PerVertexPoints(float3 vSum, float3 vWorldNormal, float4 vWorld, int iFirst)
{
    vSum = VsPointLight(vWorldNormal, vWorld, g_avPoint[iFirst + 1]) * g_avPoint[iFirst].xyz + vSum;
    return VsPointLight(vWorldNormal, vWorld, g_avPoint[iFirst + 3]) * g_avPoint[iFirst + 2].xyz + vSum;
}

PerVertexColorVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES)
{
    PerVertexColorVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsObject(vPosition, vIndices)));
    kOut.vColor0 = VsColor(g_vConst0.zzzz);
    kOut.fFog = 0.0;
    return kOut;
}

PerVertexColorVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                               float4 vColor : COLOR0)
{
    PerVertexColorVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = VsWorldNormal(VsObjectNormal(vNormal, vIndices));
    float3 vSum = PerVertexDirectional(PerVertexAmbient(vWorldNormal, vColor), vWorldNormal);
    kOut.vPos = VsProject(vWorld);
    kOut.vColor0 = VsColor(float4(vSum, g_vConst0.z));
    kOut.fFog = 0.0;
    return kOut;
}

PerVertexColorVertexT vs_s2_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                               float4 vColor : COLOR0)
{
    PerVertexColorVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = VsWorldNormal(VsObjectNormal(vNormal, vIndices));
    float3 vSum = PerVertexDirectional(PerVertexAmbient(vWorldNormal, vColor), vWorldNormal);
    vSum = PerVertexPoints(vSum, vWorldNormal, vWorld, 0);
    kOut.vPos = VsProject(vWorld);
    kOut.vColor0 = VsColor(float4(vSum, 1.0));
    kOut.fFog = 0.0;
    return kOut;
}

PerVertexColorVertexT vs_s3_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                               float4 vColor : COLOR0)
{
    PerVertexColorVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = VsWorldNormal(VsObjectNormal(vNormal, vIndices));
    float3 vSum = PerVertexDirectional(PerVertexAmbient(vWorldNormal, vColor), vWorldNormal);
    vSum = PerVertexPoints(vSum, vWorldNormal, vWorld, 0);
    vSum = PerVertexPoints(vSum, vWorldNormal, vWorld, 4);
    kOut.vPos = VsProject(vWorld);
    kOut.vColor0 = VsColor(float4(vSum, 1.0));
    kOut.fFog = 0.0;
    return kOut;
}

PerVertexSpotVertexT vs_s4_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                              float4 vColor : COLOR0)
{
    PerVertexSpotVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = VsWorldNormal(VsObjectNormal(vNormal, vIndices));
    float3 vSum = PerVertexDirectional(PerVertexAmbient(vWorldNormal, vColor), vWorldNormal);
    kOut.vColor1 = VsColor(float4(vSum, 0.0));
    float fSpot = VsSpotLight(vWorldNormal, vWorld);
    kOut.vColor0 = VsColor(float4(fSpot, fSpot, fSpot, fSpot));
    kOut.vTex0 = float4(dot(vWorld, g_avProjected[2]), dot(vWorld, g_avProjected[3]), g_vConst0.x,
                        dot(vWorld, g_avProjected[4]));
    kOut.vTex1 = float4(dot(vWorld, g_avShadowMap[0]), dot(vWorld, g_avShadowMap[1]), g_vConst0.x,
                        dot(vWorld, g_avShadowMap[2]));
    kOut.vPos = VsProject(vWorld);
    kOut.fFog = 0.0;
    return kOut;
}

PerVertexTwoColorVertexT vs_s5_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES,
                                  float4 vNormal : NORMAL)
{
    PerVertexTwoColorVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = VsWorldNormal(VsObjectNormal(vNormal, vIndices));
    float3 vSum = PerVertexDirectional(g_vConst0.xxx, vWorldNormal);
    vSum = PerVertexPoints(vSum, vWorldNormal, vWorld, 0);
    kOut.vPos = VsProject(vWorld);
    kOut.vColor0 = float4(1.0, 1.0, 1.0, 1.0);
    kOut.vColor1 = VsColor(float4(vSum, 0.0));
    kOut.fFog = 0.0;
    return kOut;
}

PerVertexColorVertexT vs_s6_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES)
{
    PerVertexColorVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsObject(vPosition, vIndices)));
    kOut.vColor0 = float4(1.0, 1.0, 1.0, 1.0);
    kOut.fFog = 0.0;
    return kOut;
}

float4 ps_s4_p0(PerVertexSpotVertexT kIn) : COLOR
{
    float4 vSpot = PsTex2D(g_sSpot, kIn.vTex0, 0);
    float4 vShadow = PsTex2D(g_sShadow, kIn.vTex1, 1);
    float3 vLit = (Ps11Constant(g_vSpotColor).rgb * kIn.vColor0.rgb) * vShadow.a;
    vLit = vLit * vSpot.rgb + kIn.vColor1.rgb;
    float fShadow = kIn.vColor0.a * (1.0 - vShadow.a);
    return PsOutput(float4(vLit * (1.0 - fShadow), fShadow), kIn.fFog);
}
