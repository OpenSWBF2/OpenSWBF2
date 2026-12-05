#include "common.hlsli"

sampler2D g_sStage0 : register(s0) : register(ps_5_0, t0);
PsSampler1 g_sLight1 : register(s1) : register(ps_5_0, t1);
PsSampler2 g_sLight2 : register(s2) : register(ps_5_0, t2);
PsSampler3 g_sLight3 : register(s3) : register(ps_5_0, t3);
samplerCUBE g_sSpecular : register(s3) : register(ps_5_0, t3);
float4 g_vSpecularColor : register(ps, c0);
float4 g_vSpecularWeights : register(ps, c1);
float4 g_avLightColor[3] : register(ps, c2);

struct SpecularVertexLitT
{
    float4 vPos : POSITION;
    float4 vColor1 : COLOR1;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct SpecularSpot3T
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct SpecularSpot2T
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float fFog : FOG;
};

struct SpecularSpot1T
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

struct SpecularBumpLightT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct SpecularBumpEnvT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct SpecularSpotT
{
    float4 vCoord;
    float fAmount;
};

float SpecularFog(float4 vWorld)
{
    return VsFog(dot(vWorld, g_avWorldProj[3]), vWorld);
}

float3 SpecularWorldVector(float4 vCompressed, float4 vIndices)
{
    return VsWorldNormal(VsObjectNormal(vCompressed, vIndices));
}

float3 SpecularToEye(float4 vWorld)
{
    float3 vToEye = g_vViewPos.xyz - vWorld.xyz;
    return vToEye * rsqrt(dot(vToEye, vToEye));
}

float4 SpecularLightVector(float4 vWorld, float4 vLight)
{
    float fPoint = g_vConst0.x < vLight.w ? 1.0 : 0.0;
    float3 vTo = vWorld.xyz * fPoint - vLight.xyz;
    return float4(vTo, max(-dot(vTo, vTo) * vLight.w + g_vConst0.z, g_vConst0.x));
}

float SpecularDirectional(float3 vWorldNormal, float3 vReflected, float4 vDirection)
{
    return VsLit(dot(vWorldNormal, -vDirection.xyz), dot(vReflected, -vDirection.xyz), g_avCustom[0].w).z;
}

float SpecularPoint(float3 vWorldNormal, float3 vReflected, float4 vWorld, float4 vPositionRange)
{
    float3 vTo = vWorld.xyz - vPositionRange.xyz;
    float fAttenuation = max(-dot(vTo, vTo) * vPositionRange.w + g_vConst0.z, g_vConst0.x);
    return VsLit(dot(vWorldNormal, -vTo), dot(vReflected, -vTo), g_avCustom[0].w).z * fAttenuation;
}

float SpecularVertexSum(float4 vWorld, float4 vNormal, float4 vIndices)
{
#if (SLOT & 0x1f) == 0
    return g_vNearSceneFade.w;
#else
    float3 vWorldNormal = SpecularWorldVector(vNormal, vIndices);
    float3 vToEye = SpecularToEye(vWorld);
    float fTwice = dot(vToEye, vWorldNormal);
    fTwice = fTwice + fTwice;
    float3 vReflected = fTwice * vWorldNormal - vToEye;
    float fSum = SpecularDirectional(vWorldNormal, vReflected, g_avDirectional[1]) + g_vConst0.x;
#if (SLOT & 0x1f) >= 0x11
    fSum = SpecularPoint(vWorldNormal, vReflected, vWorld, g_avPoint[1]) + fSum;
#endif
#if (SLOT & 0x1f) >= 0x12
    fSum = SpecularPoint(vWorldNormal, vReflected, vWorld, g_avPoint[3]) + fSum;
#endif
#if (SLOT & 0x1f) >= 0x13
    fSum = SpecularPoint(vWorldNormal, vReflected, vWorld, g_avPoint[5]) * g_avPoint[4].w + fSum;
    fSum = SpecularPoint(vWorldNormal, vReflected, vWorld, g_avPoint[7]) * g_avPoint[6].w + fSum;
#endif
    return fSum;
#endif
}

float4 SpecularReflectedView(float4 vWorld, float3 vWorldNormal)
{
    float3 vFromEye = vWorld.xyz - g_vViewPos.xyz;
    float fAlong = dot(vFromEye, vWorldNormal);
    float3 vReflected = -fAlong * vWorldNormal + vFromEye;
    vReflected = -fAlong * vWorldNormal + vReflected;
    return float4(vReflected, fAlong);
}

SpecularSpotT SpecularSpot(float4 vWorld, float3 vWorldNormal, float4 vReflected, float4 vLight, float fEnvironment,
                           bool bToward)
{
    SpecularSpotT kSpot;
    float4 vTo = SpecularLightVector(vWorld, vLight);
    float fFacing = g_vConst0.x < dot(vWorldNormal, -vTo.xyz) ? 1.0 : 0.0;
    float fToward = g_vConst0.x < dot(vReflected.xyz, -vTo.xyz) ? 1.0 : 0.0;
    kSpot.fAmount = vTo.w * (fFacing * (bToward ? fToward : fFacing)) + fEnvironment;
    float3 vAcross = vTo.zzx * g_vConst0.zxw;
    float fLengthSq = dot(vAcross, vAcross);
    vAcross = rsqrt(fLengthSq) * vAcross;
    float fUsable = g_vConst0.x < fLengthSq ? 1.0 : 0.0;
    vAcross = (vAcross - g_vConst0.zxx) * fUsable + g_vConst0.zxx;
    float3 vUp = vTo.yzx * vAcross.zxy - vTo.zxy * vAcross.yzx;
    float fDepth = dot(vReflected.xyz, vTo.xyz);
    float2 vOffset = float2(dot(vReflected.xyz, vAcross), dot(vReflected.xyz, vUp)) * g_avCustom[2].w;
    float4 vSpotCoord = float4(vOffset, fDepth, fDepth) + fDepth;
    kSpot.vCoord = (vReflected - vSpotCoord) * fEnvironment + vSpotCoord;
    return kSpot;
}

SpecularVertexLitT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                            RED_TEX4 vTexCoords : TEXCOORD0)
{
    SpecularVertexLitT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vColor1 = VsColor(float4(SpecularVertexSum(vWorld, vNormal, vIndices) * g_avCustom[2].xyz, 0.0));
    kOut.fFog = SpecularFog(vWorld);
    return kOut;
}

SpecularSpot3T vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                        RED_TEX4 vTexCoords : TEXCOORD0)
{
    SpecularSpot3T kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = SpecularWorldVector(vNormal, vIndices);
    float4 vReflected = SpecularReflectedView(vWorld, vWorldNormal);
    SpecularSpotT kFirst = SpecularSpot(vWorld, vWorldNormal, vReflected, g_avCustom[3], g_avCustom[2].x, true);
    SpecularSpotT kSecond = SpecularSpot(vWorld, vWorldNormal, vReflected, g_avCustom[4], g_avCustom[2].y, true);
    SpecularSpotT kThird = SpecularSpot(vWorld, vWorldNormal, vReflected, g_avCustom[5], g_avCustom[2].z, true);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vTex1 = kFirst.vCoord;
    kOut.vTex2 = kSecond.vCoord;
    kOut.vTex3 = kThird.vCoord;
    kOut.vColor0 = VsColor(float4(kFirst.fAmount, kFirst.fAmount, kFirst.fAmount, kSecond.fAmount));
    kOut.vColor1 = VsColor(float4(kThird.fAmount, kThird.fAmount, kThird.fAmount, kThird.fAmount));
    kOut.fFog = SpecularFog(vWorld);
    return kOut;
}

SpecularSpot2T vs_s2_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                        RED_TEX4 vTexCoords : TEXCOORD0)
{
    SpecularSpot2T kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = SpecularWorldVector(vNormal, vIndices);
    float4 vReflected = SpecularReflectedView(vWorld, vWorldNormal);
    SpecularSpotT kFirst = SpecularSpot(vWorld, vWorldNormal, vReflected, g_avCustom[3], g_avCustom[2].x, false);
    SpecularSpotT kSecond = SpecularSpot(vWorld, vWorldNormal, vReflected, g_avCustom[4], g_avCustom[2].y, false);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vTex1 = kFirst.vCoord;
    kOut.vTex2 = kSecond.vCoord;
    kOut.vColor0 = VsColor(float4(kFirst.fAmount, kFirst.fAmount, kFirst.fAmount, kSecond.fAmount));
    kOut.fFog = SpecularFog(vWorld);
    return kOut;
}

SpecularSpot1T vs_s3_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                        RED_TEX4 vTexCoords : TEXCOORD0)
{
    SpecularSpot1T kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = SpecularWorldVector(vNormal, vIndices);
    float4 vReflected = SpecularReflectedView(vWorld, vWorldNormal);
    SpecularSpotT kFirst = SpecularSpot(vWorld, vWorldNormal, vReflected, g_avCustom[3], g_avCustom[2].x, false);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vTex1 = kFirst.vCoord;
    kOut.vColor0 = VsColor(float4(kFirst.fAmount, kFirst.fAmount, kFirst.fAmount, 1.0));
    kOut.fFog = SpecularFog(vWorld);
    return kOut;
}

SpecularBumpLightT vs_s4_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                            float4 vTangent : TANGENT, float4 vBinormal : BINORMAL,
                            RED_TEX4 vTexCoords : TEXCOORD0)
{
    SpecularBumpLightT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vWorldNormal = SpecularWorldVector(vNormal, vIndices);
    float3 vWorldTangent = SpecularWorldVector(vTangent, vIndices);
    float3 vWorldBinormal = SpecularWorldVector(vBinormal, vIndices);
    float4 vTo = SpecularLightVector(vWorld, g_avCustom[2]);
    float3 vHalf = SpecularToEye(vWorld) - vTo.xyz;
    vHalf = vHalf * rsqrt(dot(vHalf, vHalf));
    float fFacing = g_vConst0.x < dot(vWorldNormal, -vTo.xyz) ? 1.0 : 0.0;
    float fAmount = fFacing * vTo.w;
    float3 vDepth = vWorldTangent.yzx * vHalf.zxy - vWorldTangent.zxy * vHalf.yzx;
    vDepth = vDepth * rsqrt(dot(vDepth, vDepth));
    float3 vAcross = vHalf.yzx * vDepth.zxy - vHalf.zxy * vDepth.yzx;
    vAcross = vAcross * rsqrt(dot(vAcross, vAcross));
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vTex1 = float4(dot(vWorldTangent, vAcross), dot(vWorldBinormal, vAcross), dot(vWorldNormal, vAcross),
                        g_vConst0.z);
    kOut.vTex2 = float4(dot(vWorldTangent, vHalf), dot(vWorldBinormal, vHalf), dot(vWorldNormal, vHalf),
                        g_vConst0.z);
    kOut.vTex3 = float4(dot(vWorldTangent, vDepth), dot(vWorldBinormal, vDepth), dot(vWorldNormal, vDepth),
                        g_vConst0.z);
    kOut.vColor0 = VsColor(float4(fAmount, fAmount, fAmount, fAmount));
    kOut.fFog = SpecularFog(vWorld);
    return kOut;
}

SpecularBumpEnvT vs_s5_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                          float4 vTangent : TANGENT, float4 vBinormal : BINORMAL,
                          RED_TEX4 vTexCoords : TEXCOORD0)
{
    SpecularBumpEnvT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float3 vToEye = SpecularToEye(vWorld);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vTex1 = float4(SpecularWorldVector(vTangent, vIndices), vToEye.x);
    kOut.vTex2 = float4(SpecularWorldVector(vBinormal, vIndices), vToEye.y);
    kOut.vTex3 = float4(SpecularWorldVector(vNormal, vIndices), vToEye.z);
    kOut.fFog = SpecularFog(vWorld);
    return kOut;
}

float SpecularGloss(float fAlpha)
{
    return lerp(1.0, fAlpha, Ps11Constant(g_vSpecularColor).a);
}

float3 SpecularBumpVector(float4 vBumpMap, float4 vRow1, float4 vRow2, float4 vRow3)
{
    float3 vBump = 2.0 * vBumpMap.rgb - 1.0;
    return float3(dot(vRow1.xyz, vBump), dot(vRow2.xyz, vBump), dot(vRow3.xyz, vBump));
}

float4 ps_s0_p0(SpecularVertexLitT kIn) : COLOR
{
    float4 vDiffuse = PsTex2D(g_sStage0, kIn.vTex0, 0);
    return PsOutput(float4(SpecularGloss(vDiffuse.a) * kIn.vColor1.rgb, vDiffuse.a), kIn.fFog);
}

float4 ps_s1_p0(SpecularSpot3T kIn) : COLOR
{
    float4 vDiffuse = PsTex2D(g_sStage0, kIn.vTex0, 0);
    float3 vSum = (kIn.vColor0.rgb * PsTex1(g_sLight1, kIn.vTex1).rgb) * Ps11Constant(g_avLightColor[0]).rgb;
    vSum = (kIn.vColor0.a * PsTex2(g_sLight2, kIn.vTex2).rgb) * Ps11Constant(g_avLightColor[1]).rgb + vSum;
    vSum = (kIn.vColor1.a * PsTex3(g_sLight3, kIn.vTex3).rgb) * Ps11Constant(g_avLightColor[2]).rgb + vSum;
    float3 vSpecular = Ps11Constant(g_vSpecularColor).rgb * SpecularGloss(vDiffuse.a);
    return PsOutput(float4(vSum * vSpecular, vDiffuse.a), kIn.fFog);
}

float4 ps_s2_p0(SpecularSpot2T kIn) : COLOR
{
    float4 vDiffuse = PsTex2D(g_sStage0, kIn.vTex0, 0);
    float3 vSum = (kIn.vColor0.rgb * PsTex1(g_sLight1, kIn.vTex1).rgb) * Ps11Constant(g_avLightColor[0]).rgb;
    vSum = (kIn.vColor0.a * PsTex2(g_sLight2, kIn.vTex2).rgb) * Ps11Constant(g_avLightColor[1]).rgb + vSum;
    float3 vSpecular = Ps11Constant(g_vSpecularColor).rgb * SpecularGloss(vDiffuse.a);
    return PsOutput(float4(vSum * vSpecular, vDiffuse.a), kIn.fFog);
}

float4 ps_s3_p0(SpecularSpot1T kIn) : COLOR
{
    float4 vDiffuse = PsTex2D(g_sStage0, kIn.vTex0, 0);
    float3 vSum = (kIn.vColor0.rgb * PsTex1(g_sLight1, kIn.vTex1).rgb) * Ps11Constant(g_avLightColor[0]).rgb;
    float3 vSpecular = Ps11Constant(g_vSpecularColor).rgb * SpecularGloss(vDiffuse.a);
    return PsOutput(float4(vSum * vSpecular, vDiffuse.a), kIn.fFog);
}

float4 ps_s4_p0(SpecularBumpLightT kIn) : COLOR
{
    float4 vBumpMap = PsTex2D(g_sStage0, kIn.vTex0, 0);
    float4 vLobes = texCUBE(g_sSpecular, SpecularBumpVector(vBumpMap, kIn.vTex1, kIn.vTex2, kIn.vTex3));
    float4 vWeights = Ps11Constant(g_vSpecularWeights);
    float fLobe = vLobes.a * vWeights.a + dot(vLobes.rgb, vWeights.rgb);
    float fScale = kIn.vColor0.a * SpecularGloss(vBumpMap.a);
    float3 vResult = (fLobe * Ps11Constant(g_vSpecularColor).rgb) * Ps11Constant(g_avLightColor[0]).rgb;
    return PsOutput(float4(vResult * fScale, vBumpMap.a), kIn.fFog);
}

float4 ps_s5_p0(SpecularBumpEnvT kIn) : COLOR
{
    float4 vBumpMap = PsTex2D(g_sStage0, kIn.vTex0, 0);
    float3 vBumped = SpecularBumpVector(vBumpMap, kIn.vTex1, kIn.vTex2, kIn.vTex3);
    float3 vEye = float3(kIn.vTex1.w, kIn.vTex2.w, kIn.vTex3.w);
    float3 vReflected = 2.0 * dot(vBumped, vEye) / dot(vBumped, vBumped) * vBumped - vEye;
    float3 vResult = Ps11Constant(g_avLightColor[0]).rgb * PsVec3(g_sLight3, vReflected).rgb;
    return PsOutput(float4(vResult * SpecularGloss(vBumpMap.a), vBumpMap.a), kIn.fFog);
}
