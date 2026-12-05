#include "common.hlsli"

sampler2D g_sStage0 : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sStage1 : register(ps, s1) : register(ps_5_0, t1);
sampler2D g_sStage2 : register(ps, s2) : register(ps_5_0, t2);
sampler2D g_sStage3 : register(ps, s3) : register(ps_5_0, t3);
PsSampler2 g_sProjected : register(ps, s2) : register(ps_5_0, t2);

struct Terrain2BlendVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float2 vTex1 : TEXCOORD1;
    float2 vTex2 : TEXCOORD2;
    float2 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct Terrain2DetailVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float2 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

float2 Terrain2Coord(float4 vWorld, int iRow)
{
    return float2(dot(vWorld.xyzz, g_avCustom[iRow]), dot(vWorld.xyzz, g_avCustom[iRow + 1]));
}

#if SLOT & 0x80
float4 Terrain2Light(float4 vWorld, float4 vNormal, float4 vColor, out float fShare)
{
    return VsLighting(VsWorldNormal(VsDecompressNormal(vNormal)), vWorld, VsStaticLighting(vColor), fShare);
}

float Terrain2Fade(float fViewZ)
{
    return VsNearSceneFade(fViewZ) * g_vConst1.y + g_vConst1.z;
}

Terrain2BlendVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, float4 vColor : COLOR0)
{
    Terrain2BlendVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float fShare;
    float4 vLight = Terrain2Light(vWorld, vNormal, vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = Terrain2Coord(vWorld, 1);
    kOut.vTex1 = Terrain2Coord(vWorld, 3);
    kOut.vTex2 = Terrain2Coord(vWorld, 5);
    kOut.vTex3 = Terrain2Coord(vWorld, 7);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.vColor0 = VsColor(float4(vLight.w, vPosition.w * g_avCustom[0].w, vNormal.w, Terrain2Fade(fViewZ)));
    kOut.vColor1 = VsColor(float4(vLight.xyz * g_avCustom[0].x + g_avCustom[0].y, VsMaterialColor(vColor).w));
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}
#endif

float4 ps_s0_p0(Terrain2BlendVertexT kIn) : COLOR
{
    float4 vLayer0 = tex2D(g_sStage0, kIn.vTex0);
    float4 vLayer1 = tex2D(g_sStage1, kIn.vTex1);
    float4 vLayer2 = tex2D(g_sStage2, kIn.vTex2);
    float4 vDetail = tex2D(g_sStage3, kIn.vTex3);
    float fBlend2 = saturate(kIn.vColor0.g);
    float fBlend1 = kIn.vColor0.b;
    float3 vBlended = vLayer2.rgb * fBlend2;
    vBlended = vLayer1.rgb * fBlend1 + vBlended;
    vBlended = vLayer0.rgb * ((1.0 - fBlend2) - fBlend1) + vBlended;
    vBlended = vBlended * kIn.vColor1.rgb;
    vBlended = vBlended * vDetail.rgb * 2.0;
    return PsOutput(float4(vBlended, (kIn.vColor0.a - 0.5) * 4.0), kIn.fFog);
}

#if SLOT & 0x80
Terrain2DetailVertexT vs_s1_p1(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, float4 vColor : COLOR0)
{
    Terrain2DetailVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float fShare;
    float4 vLight = Terrain2Light(vWorld, vNormal, vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = Terrain2Coord(vWorld, 1);
    kOut.vTex1 = Terrain2Coord(vWorld, 3);
    kOut.vTex2 = float4(dot(vWorld, g_avProjected[2]), dot(vWorld, g_avProjected[3]),
                        dot(vWorld, g_avProjected[4]), dot(vWorld, g_avProjected[5]));
    float3 vProjected = g_avProjected[0].xyz * (fShare * VsMaterialColor(vColor).xyz);
    kOut.vColor1 = VsColor(float4(vProjected, 0.0));
    kOut.vTex3 = float4(dot(vWorld, g_avShadowMap[0]), dot(vWorld, g_avShadowMap[1]), g_vConst0.x,
                        dot(vWorld, g_avShadowMap[2]));
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.vColor0 = VsColor(float4(vLight.xyz, Terrain2Fade(fViewZ)));
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}
#endif

float4 ps_s1_p1(Terrain2DetailVertexT kIn) : COLOR
{
    float4 vDetail0 = tex2D(g_sStage0, kIn.vTex0);
    float4 vDetail1 = tex2D(g_sStage1, kIn.vTex1);
    float4 vProjected = PsTex2(g_sProjected, kIn.vTex2);
    float4 vShadow = PsTex2D(g_sStage3, kIn.vTex3, 3);
    float fLit = lerp(0.8, vShadow.a, 0.8);
    float3 vResult = (vProjected.rgb * kIn.vColor1.rgb) * fLit + kIn.vColor0.rgb;
    float fShadow = saturate(kIn.vColor0.a * (1.0 - vShadow.a));
    float3 vDetail = ((1.0 - fShadow) * vDetail0.rgb) * 2.0;
    vDetail = (vDetail * vDetail1.rgb) * 2.0;
    return PsOutput(float4(vResult * vDetail, 1.0), kIn.fFog);
}
