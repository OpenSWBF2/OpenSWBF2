#include "common.hlsli"

PsSampler0 g_sNormal : register(s0) : register(ps_5_0, t0);
PsSampler1 g_sLight1 : register(s1) : register(ps_5_0, t1);
PsSampler2 g_sLight2 : register(s2) : register(ps_5_0, t2);
PsSampler3 g_sLight3 : register(s3) : register(ps_5_0, t3);
float4 g_avLightColor[3] : register(ps, c0);
#ifdef RED_SM5
static const float4 g_avLight[7] = { g_avDirectional[0], g_avDirectional[1], g_avDirectional[2], g_avDirectional[3], g_avPoint[0], g_avPoint[1], g_avPoint[2] };
#else
float4 g_avLight[7] : register(vs, c21);
#endif

struct PerPixelLightsT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct PerPixelProjectedT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float fFog : FOG;
};

struct PerPixelFrameT
{
    float4 vWorld;
    float3 vNormal;
    float3 vTangent;
    float3 vBinormal;
    float fUp;
    float4 vTex0;
    bool bTangentSpace;
};

float3 PerPixelWorldVector(float4 vCompressed, float4 vIndices)
{
    return VsWorldNormal(VsObjectNormal(vCompressed, vIndices));
}

PerPixelFrameT PerPixelWorldFrame(float4 vPosition, float4 vIndices, float4 vNormal)
{
    PerPixelFrameT kFrame;
    kFrame.vWorld = VsWorld(VsObject(vPosition, vIndices));
    kFrame.vNormal = PerPixelWorldVector(vNormal, vIndices);
    kFrame.vTangent = kFrame.vNormal;
    kFrame.vBinormal = kFrame.vNormal;
    kFrame.fUp = kFrame.vNormal.y * -g_vConst0.y + g_vConst0.y;
    kFrame.vTex0 = float4(kFrame.vNormal, g_vConst0.z);
    kFrame.bTangentSpace = false;
    return kFrame;
}

PerPixelFrameT PerPixelBumpFrame(float4 vPosition, float4 vIndices, float4 vNormal, float4 vTangent, float4 vBinormal,
                                 float4 vTexCoords)
{
    PerPixelFrameT kFrame = PerPixelWorldFrame(vPosition, vIndices, vNormal);
    kFrame.vTangent = PerPixelWorldVector(vTangent, vIndices);
    kFrame.vBinormal = PerPixelWorldVector(vBinormal, vIndices);
    kFrame.vTex0 = VsTexCoord(vTexCoords, 0);
    kFrame.bTangentSpace = true;
    return kFrame;
}

PerPixelFrameT PerPixelGeneratedFrame(float4 vPosition, float4 vIndices, float4 vNormal)
{
    PerPixelFrameT kFrame = PerPixelWorldFrame(vPosition, vIndices, vNormal);
    float3 vTangent = -kFrame.vNormal.x * kFrame.vNormal + g_vConst0.zxx;
    kFrame.vTangent = vTangent * rsqrt(vTangent.x);
    float3 vBinormal = -kFrame.vNormal.z * kFrame.vNormal + g_vConst0.xxz;
    kFrame.vBinormal = vBinormal * rsqrt(vBinormal.z);
    kFrame.vTex0 = float4(dot(kFrame.vWorld, g_avCustom[0].xzyw), dot(kFrame.vWorld, g_avCustom[1].xzyw),
                          g_vConst0.xz);
    kFrame.bTangentSpace = true;
    return kFrame;
}

float4 PerPixelAmbient(PerPixelFrameT kFrame, float4 vColor)
{
    float3 vAmbient = g_avAmbient[1].xyz * kFrame.fUp + (g_avAmbient[0].xyz * -kFrame.fUp + g_avAmbient[0].xyz);
    return VsColor(float4((vAmbient + VsStaticLighting(vColor).xyz) * g_avAmbient[0].w, 1.0));
}

float4 PerPixelLightVector(PerPixelFrameT kFrame, int iLight)
{
    return kFrame.vWorld * g_avLight[iLight].w - g_avLight[iLight].xyzz;
}

float4 PerPixelLightCoord(PerPixelFrameT kFrame, float4 vTo, int iLight)
{
    float4 vScale = g_avLight[iLight + 1];
    if (kFrame.bTangentSpace)
    {
        vTo = float4(dot(vTo.xyz, kFrame.vTangent), dot(vTo.xyz, kFrame.vBinormal), dot(vTo.xyz, kFrame.vNormal),
                     kFrame.fUp);
    }
    return vTo * vScale.xxxz + vScale.yyyw;
}

float PerPixelFog(float4 vWorld)
{
    return VsFog(dot(vWorld, g_avWorldProj[3]), vWorld);
}

PerPixelLightsT PerPixelLights(PerPixelFrameT kFrame, float4 vColor)
{
    PerPixelLightsT kOut;
    kOut.vPos = VsProject(kFrame.vWorld);
    kOut.vColor0 = PerPixelAmbient(kFrame, vColor);
    kOut.vTex0 = kFrame.vTex0;
    kOut.vTex1 = PerPixelLightCoord(kFrame, PerPixelLightVector(kFrame, 0), 0);
    kOut.vTex2 = PerPixelLightCoord(kFrame, PerPixelLightVector(kFrame, 2), 2);
    kOut.vTex3 = PerPixelLightCoord(kFrame, PerPixelLightVector(kFrame, 4), 4);
    kOut.fFog = PerPixelFog(kFrame.vWorld);
    return kOut;
}

PerPixelProjectedT PerPixelProjected(PerPixelFrameT kFrame, float4 vColor)
{
    PerPixelProjectedT kOut;
    float4 vTo = PerPixelLightVector(kFrame, 0);
    vTo.w = dot(vTo.xyz, g_avLight[2].xyz) * g_avLight[2].w;
    float fFacing = vTo.w * g_vConst0.y + g_vConst0.y;
    kOut.vPos = VsProject(kFrame.vWorld);
    kOut.vColor0 = PerPixelAmbient(kFrame, vColor);
    kOut.vColor1 = VsColor(float4(fFacing, fFacing, fFacing, fFacing));
    kOut.vTex0 = kFrame.vTex0;
    kOut.vTex1 = PerPixelLightCoord(kFrame, vTo, 0);
    kOut.vTex2 = float4(dot(kFrame.vWorld, g_avLight[3]), dot(kFrame.vWorld, g_avLight[4]),
                        dot(kFrame.vWorld, g_avLight[5]), dot(kFrame.vWorld, g_avLight[6]));
    kOut.fFog = PerPixelFog(kFrame.vWorld);
    return kOut;
}

PerPixelLightsT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                         float4 vColor : COLOR0)
{
    return PerPixelLights(PerPixelWorldFrame(vPosition, vIndices, vNormal), vColor);
}

PerPixelProjectedT vs_s3_p1(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                            float4 vColor : COLOR0)
{
    return PerPixelProjected(PerPixelWorldFrame(vPosition, vIndices, vNormal), vColor);
}

PerPixelLightsT vs_s6_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                         float4 vTangent : TANGENT, float4 vBinormal : BINORMAL, float4 vColor : COLOR0,
                         RED_TEX4 vTexCoords : TEXCOORD0)
{
    return PerPixelLights(PerPixelBumpFrame(vPosition, vIndices, vNormal, vTangent, vBinormal, vTexCoords), vColor);
}

PerPixelProjectedT vs_s9_p1(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                            float4 vTangent : TANGENT, float4 vBinormal : BINORMAL, float4 vColor : COLOR0,
                            RED_TEX4 vTexCoords : TEXCOORD0)
{
    return PerPixelProjected(PerPixelBumpFrame(vPosition, vIndices, vNormal, vTangent, vBinormal, vTexCoords),
                             vColor);
}

PerPixelLightsT vs_s12_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                          float4 vColor : COLOR0)
{
    return PerPixelLights(PerPixelWorldFrame(vPosition, vIndices, vNormal), vColor);
}

PerPixelProjectedT vs_s15_p1(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                             float4 vColor : COLOR0)
{
    return PerPixelProjected(PerPixelWorldFrame(vPosition, vIndices, vNormal), vColor);
}

PerPixelLightsT vs_s18_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                          float4 vColor : COLOR0)
{
    return PerPixelLights(PerPixelGeneratedFrame(vPosition, vIndices, vNormal), vColor);
}

PerPixelProjectedT vs_s21_p1(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                             float4 vColor : COLOR0)
{
    return PerPixelProjected(PerPixelGeneratedFrame(vPosition, vIndices, vNormal), vColor);
}

float PerPixelLight(float3 vNormal, float4 vLight)
{
    return saturate(saturate(dot(vNormal, 2.0 * vLight.rgb - 1.0)) * vLight.a);
}

float4 ps_s0_p0(PerPixelLightsT kIn) : COLOR
{
    float3 vNormal = 2.0 * PsTex0(g_sNormal, kIn.vTex0).rgb - 1.0;
    float fFirst = PerPixelLight(vNormal, PsTex1(g_sLight1, kIn.vTex1));
    float fSecond = PerPixelLight(vNormal, PsTex2(g_sLight2, kIn.vTex2));
    float fThird = PerPixelLight(vNormal, PsTex3(g_sLight3, kIn.vTex3));
    float3 vSum = saturate(fFirst * Ps11Constant(g_avLightColor[0]).rgb + kIn.vColor0.rgb);
    vSum = saturate(fSecond * Ps11Constant(g_avLightColor[1]).rgb + vSum);
    vSum = saturate(fThird * Ps11Constant(g_avLightColor[2]).rgb + vSum);
    return PsOutput(float4(vSum, 1.0), kIn.fFog);
}

float4 ps_s1_p0(PerPixelLightsT kIn) : COLOR
{
    float3 vNormal = 2.0 * PsTex0(g_sNormal, kIn.vTex0).rgb - 1.0;
    float fFirst = PerPixelLight(vNormal, PsTex1(g_sLight1, kIn.vTex1));
    float fSecond = PerPixelLight(vNormal, PsTex2(g_sLight2, kIn.vTex2));
    float3 vSum = saturate(fFirst * Ps11Constant(g_avLightColor[0]).rgb + kIn.vColor0.rgb);
    vSum = saturate(fSecond * Ps11Constant(g_avLightColor[1]).rgb + vSum);
    return PsOutput(float4(vSum, 1.0), kIn.fFog);
}

float4 ps_s2_p0(PerPixelLightsT kIn) : COLOR
{
    float3 vNormal = 2.0 * PsTex0(g_sNormal, kIn.vTex0).rgb - 1.0;
    float fFirst = PerPixelLight(vNormal, PsTex1(g_sLight1, kIn.vTex1));
    float3 vSum = saturate(fFirst * Ps11Constant(g_avLightColor[0]).rgb + kIn.vColor0.rgb);
    return PsOutput(float4(vSum, 1.0), kIn.fFog);
}

float4 ps_s3_p1(PerPixelProjectedT kIn) : COLOR
{
    float3 vNormal = 2.0 * PsTex0(g_sNormal, kIn.vTex0).rgb - 1.0;
    float4 vLight = PsTex1(g_sLight1, kIn.vTex1);
    float4 vProjected = PsTex2(g_sLight2, kIn.vTex2);
    float4 vColor = Ps11Constant(g_avLightColor[0]);
    float fDiffuse = saturate(dot(vNormal, 2.0 * vLight.rgb - 1.0));
    float fFacing = (kIn.vColor1.b > 0.5 ? 1.0 : vColor.a) * vLight.a;
    float3 vLit = (vColor.rgb * vProjected.rgb) * fDiffuse;
    return PsOutput(float4(saturate(fFacing * vLit + kIn.vColor0.rgb), 1.0), kIn.fFog);
}
