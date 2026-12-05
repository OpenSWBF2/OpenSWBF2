#include "common.hlsli"

sampler2D g_sStage0 : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sStage1 : register(ps, s1) : register(ps_5_0, t1);
samplerCUBE g_sStage1Cube : register(ps, s1) : register(ps_5_0, t1);
sampler2D g_sStage2 : register(ps, s2) : register(ps_5_0, t2);
samplerCUBE g_sStage2Cube : register(ps, s2) : register(ps_5_0, t2);
sampler2D g_sStage3 : register(ps, s3) : register(ps_5_0, t3);
float4 g_vRefraction : register(ps, c0);
float4 g_vReflection : register(ps, c1);
float4 g_vFresnel : register(ps, c2);
float4 g_vBlend : register(ps, c3);
float4 g_vSpecularMaskBlend : register(ps, c4);

struct WaterDepthVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct WaterVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct WaterLowVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float3 vSpecular : COLOR1;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

float WaterFade(float fViewZ)
{
    return fViewZ * g_avCustom[1].z + g_avCustom[1].w;
}

float3 WaterEye(float4 vWorld)
{
    float3 vEye = g_vViewPos.xyz - vWorld.xyz;
    return vEye * rsqrt(dot(vEye, vEye));
}

float3 WaterHalf(float3 vEye)
{
    float3 vHalf = vEye + g_avCustom[2].xyz;
    return vHalf * rsqrt(dot(vHalf, vHalf));
}

float4 WaterHalfCoord(float3 vHalf)
{
    return float4(vHalf.xzy, g_vNearSceneFade.w) * g_vConst0.zzzx + g_vConst0.xxxz;
}

float4 WaterScreenCoord(float4 vProjected)
{
    return float4(dot(vProjected.xyw, g_avCustom[0].yxy), dot(vProjected.xyw, g_avCustom[0].xzy), g_vConst0.x,
                  vProjected.w);
}

float4 WaterMapCoord(float4 vTex, int iRow)
{
    return float4(dot(vTex, g_avCustom[iRow]), dot(vTex, g_avCustom[iRow + 1]), g_vConst0.xz);
}

WaterDepthVertexT vs_s0_p0(RED_POS4 vPosition : POSITION)
{
    WaterDepthVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    kOut.vPos = VsProject(vWorld);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.vTex0 = WaterFade(fViewZ);
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}

WaterVertexT vs_s0_p1(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    WaterVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float3 vEye = WaterEye(vWorld);
    float3 vHalf = WaterHalf(vEye);
    kOut.vTex1 = WaterHalfCoord(vHalf);
    float4 vProjected = VsProject(vWorld);
    kOut.vPos = vProjected;
    kOut.vTex0 = WaterScreenCoord(vProjected);
    kOut.vTex3 = WaterScreenCoord(vProjected);
    kOut.vTex2 = WaterMapCoord(vTexCoords * g_vNormalTexDecompress.zzzw, 3);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.vColor = VsColor(float4(vEye.xzy * g_vConst0.y + g_vConst0.y, VsClamp(WaterFade(fViewZ))));
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}

WaterVertexT vs_s4_p1(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    WaterVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float3 vEye = WaterEye(vWorld);
    float3 vHalf = WaterHalf(vEye);
    float4 vProjected = VsProject(vWorld);
    kOut.vPos = vProjected;
    kOut.vTex3 = WaterScreenCoord(vProjected);
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex0 = WaterMapCoord(vTex, 3);
    kOut.vTex1 = WaterMapCoord(vTex, 5);
    kOut.vTex2 = WaterHalfCoord(vHalf);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.vColor = VsColor(float4(vEye.xzy * g_vConst0.y + g_vConst0.y, VsClamp(WaterFade(fViewZ))));
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}

WaterLowVertexT vs_s8_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, RED_TEX4 vTexCoords : TEXCOORD0)
{
    WaterLowVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float3 vWorldNormal = VsWorldNormal(VsDecompressNormal(vNormal));
    float3 vHalf = WaterHalf(WaterEye(vWorld));
    float4 vLit = VsLit(dot(vWorldNormal, g_avCustom[2].xyz), dot(vHalf, vWorldNormal), g_avCustom[2].w);
    kOut.vSpecular = saturate(vLit.zzz);
    kOut.vPos = VsProject(vWorld);
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex0 = WaterMapCoord(vTex, 3);
    kOut.vTex1 = WaterMapCoord(vTex, 5);
    kOut.vTex2 = WaterMapCoord(vTex, 7);
    kOut.vTex3 = WaterMapCoord(vTex, 9);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.vColor = VsColor(float4(g_vNearSceneFade.zzz, VsClamp(WaterFade(fViewZ))));
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}

float3 WaterPixelEye(float4 vColor)
{
    float3 vEye = 2.0 * vColor.rgb - 1.0;
    float fHalfLengthSq = dot(vEye, vEye) * 0.5;
    return -vEye * (fHalfLengthSq - 0.5) + vEye;
}

float WaterFresnel(float3 vNormal, float4 vColor)
{
    float fFacing = saturate(dot(vNormal, WaterPixelEye(vColor)));
    float fGrazing = (1.0 - fFacing) * (1.0 - fFacing);
    float4 vFresnel = Ps11Constant(g_vFresnel);
    return lerp(vFresnel.z, vFresnel.w, fGrazing) * vColor.a;
}

float WaterSpecular(float3 vNormal, float3 vHalf)
{
    float fSpecular = saturate(dot(vNormal, vHalf));
    fSpecular = fSpecular * fSpecular;
    fSpecular = fSpecular * fSpecular;
    return fSpecular * fSpecular;
}

float3 WaterBlendedNormal(float4 vTex0, float4 vTex1)
{
    float3 vFirst = 2.0 * PsTex2D(g_sStage0, vTex0, 0).rgb - 1.0;
    float3 vSecond = 2.0 * PsTex2D(g_sStage1, vTex1, 1).rgb - 1.0;
    return lerp(vFirst, vSecond, Ps11Constant(g_vBlend).a);
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vDepth = saturate(vTex0);
    return PsOutput(float4(saturate(Ps11Constant(g_vRefraction).rgb * vDepth.rgb), vDepth.z), fFog);
}

float4 RED_PS_ENTRY(ps_s0_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float3 vNormal = 2.0 * PsTex2D(g_sStage0, vTex0, 0).rgb - 1.0;
    float3 vHalf = 2.0 * PsTexCube(g_sStage1Cube, vTex1).rgb - 1.0;
    float4 vBump = PsTex2D(g_sStage2, vTex2, 2);
    float4 vReflection = PsTexBem(g_sStage3, vTex3, 3, vBump);
    float fSpecular = WaterSpecular(vNormal, vHalf);
    float3 vResult = vReflection.rgb * Ps11Constant(g_vReflection).a + fSpecular;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s1_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex2 : TEXCOORD2,
                              float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float3 vNormal = 2.0 * PsTex2D(g_sStage0, vTex0, 0).rgb - 1.0;
    float4 vBump = PsTex2D(g_sStage2, vTex2, 2);
    float4 vReflection = PsTexBem(g_sStage3, vTex3, 3, vBump);
    float3 vResult = vReflection.rgb * Ps11Constant(g_vReflection).a;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s2_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float3 vNormal = 2.0 * PsTex2D(g_sStage0, vTex0, 0).rgb - 1.0;
    float3 vHalf = 2.0 * PsTexCube(g_sStage1Cube, vTex1).rgb - 1.0;
    float4 vReflection = PsTex2D(g_sStage3, vTex3, 3);
    float fSpecular = WaterSpecular(vNormal, vHalf);
    float3 vResult = Ps11Constant(g_vReflection).a * vReflection.rgb + fSpecular;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s3_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex3 : TEXCOORD3,
                              float fFog : FOG) : COLOR
{
    float3 vNormal = 2.0 * PsTex2D(g_sStage0, vTex0, 0).rgb - 1.0;
    float4 vReflection = PsTex2D(g_sStage3, vTex3, 3);
    float3 vResult = Ps11Constant(g_vReflection).a * vReflection.rgb;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s4_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float3 vNormal = WaterBlendedNormal(vTex0, vTex1);
    float3 vHalf = 2.0 * PsTexCube(g_sStage2Cube, vTex2).rgb - 1.0;
    float4 vReflection = PsTex2D(g_sStage3, vTex3, 3);
    float fSpecular = WaterSpecular(vNormal, vHalf);
    float3 vResult = vReflection.rgb * Ps11Constant(g_vReflection).a + fSpecular;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s5_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float3 vNormal = WaterBlendedNormal(vTex0, vTex1);
    float4 vReflection = PsTex2D(g_sStage3, vTex3, 3);
    float3 vResult = vReflection.rgb * Ps11Constant(g_vReflection).a;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s6_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float fFog : FOG) : COLOR
{
    float3 vNormal = WaterBlendedNormal(vTex0, vTex1);
    float3 vHalf = 2.0 * PsTexCube(g_sStage2Cube, vTex2).rgb - 1.0;
    float fSpecular = WaterSpecular(vNormal, vHalf);
    float3 vResult = Ps11Constant(g_vReflection).rgb + fSpecular;
    return PsOutput(float4(vResult, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s7_p1)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float fFog : FOG) : COLOR
{
    float3 vNormal = WaterBlendedNormal(vTex0, vTex1);
    return PsOutput(float4(Ps11Constant(g_vReflection).rgb, WaterFresnel(vNormal, vColor)), fFog);
}

float4 RED_PS_ENTRY(ps_s8_p0)(float4 vColor : COLOR0, float3 vSpecular : COLOR1, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float4 vDiffuse = Ps11Constant(g_vRefraction) * PsTex2D(g_sStage1, vTex1, 1);
    float3 vMask = lerp(PsTex2D(g_sStage2, vTex2, 2).rgb, PsTex2D(g_sStage3, vTex3, 3).rgb,
                        Ps11Constant(g_vSpecularMaskBlend).rgb);
    float3 vResult = vMask * vSpecular + vDiffuse.rgb;
    return PsOutput(float4(vResult * vColor.rgb, vDiffuse.a * vColor.a), fFog);
}

float4 RED_PS_ENTRY(ps_s9_p0)(float4 vColor : COLOR0, float4 vTex1 : TEXCOORD1, float fFog : FOG) : COLOR
{
    float4 vDiffuse = Ps11Constant(g_vRefraction) * PsTex2D(g_sStage1, vTex1, 1);
    return PsOutput(float4(vDiffuse.rgb * vColor.rgb, vDiffuse.a * vColor.a), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(WaterDepthVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vTex0, kIn.fFog);
}

float4 ps_s0_p1(WaterVertexT kIn) : COLOR
{
    return ps_s0_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.vTex3, kIn.fFog);
}

float4 ps_s1_p1(WaterVertexT kIn) : COLOR
{
    return ps_s1_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex2, kIn.vTex3, kIn.fFog);
}

float4 ps_s2_p1(WaterVertexT kIn) : COLOR
{
    return ps_s2_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex3, kIn.fFog);
}

float4 ps_s3_p1(WaterVertexT kIn) : COLOR
{
    return ps_s3_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex3, kIn.fFog);
}

float4 ps_s4_p1(WaterVertexT kIn) : COLOR
{
    return ps_s4_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.vTex3, kIn.fFog);
}

float4 ps_s5_p1(WaterVertexT kIn) : COLOR
{
    return ps_s5_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex3, kIn.fFog);
}

float4 ps_s6_p1(WaterVertexT kIn) : COLOR
{
    return ps_s6_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.fFog);
}

float4 ps_s7_p1(WaterVertexT kIn) : COLOR
{
    return ps_s7_p1_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.fFog);
}

float4 ps_s8_p0(WaterLowVertexT kIn) : COLOR
{
    return ps_s8_p0_body(kIn.vColor, kIn.vSpecular, kIn.vTex1, kIn.vTex2, kIn.vTex3, kIn.fFog);
}

float4 ps_s9_p0(WaterLowVertexT kIn) : COLOR
{
    return ps_s9_p0_body(kIn.vColor, kIn.vTex1, kIn.fFog);
}
#endif
