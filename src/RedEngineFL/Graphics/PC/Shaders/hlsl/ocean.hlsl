#include "common.hlsli"

sampler2D g_sBase : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sFoam : register(ps, s1) : register(ps_5_0, t1);
samplerCUBE g_sNormalization : register(ps, s2) : register(ps_5_0, t2);
float4 g_vLightDir : register(ps, c0);
float4 g_vLightColor : register(ps, c1);
float4 g_vAmbient : register(ps, c2);

struct OceanVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float fFog : FOG;
};

OceanVertexT OceanVertex(float4 vPosition, float4 vNormal, float4 vColor, float4 vTexCoords, out float fViewZ)
{
    OceanVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex0 = float4(dot(vTex, g_avCustom[0]), dot(vTex, g_avCustom[1]), g_vConst0.xz);
    kOut.vTex1 = float4(dot(vTex, g_avCustom[0]), dot(vTex, g_avCustom[1]), g_vConst0.xz);
    kOut.vTex2 = float4(VsWorldNormal(VsDecompressNormal(vNormal)), g_vConst0.z);
    kOut.vPos = VsProject(vWorld);
    kOut.vColor = VsMaterialColor(vColor);
    fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    return kOut;
}

OceanVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, float4 vColor : COLOR0,
                      RED_TEX4 vTexCoords : TEXCOORD0)
{
    float fViewZ;
    OceanVertexT kOut = OceanVertex(vPosition, vNormal, vColor, vTexCoords, fViewZ);
    kOut.vColor = VsColor(kOut.vColor);
    return kOut;
}

OceanVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, float4 vColor : COLOR0,
                      RED_TEX4 vTexCoords : TEXCOORD0)
{
    float fViewZ;
    OceanVertexT kOut = OceanVertex(vPosition, vNormal, vColor, vTexCoords, fViewZ);
    kOut.vColor = VsColor(float4(kOut.vColor.rgb, VsNearSceneFade(fViewZ) * g_vConst1.y + g_vConst1.z));
    return kOut;
}

float4 OceanColor(float4 vColor, float4 vTex0, float4 vTex1, float4 vTex2)
{
    float4 vBase = tex2D(g_sBase, vTex0.xy);
    float4 vFoam = tex2D(g_sFoam, vTex1.xy);
    float4 vNormal = texCUBE(g_sNormalization, vTex2.xyz);
    float3 vLight = saturate(dot(2.0 * vNormal.rgb - 1.0, Ps11Constant(g_vLightDir).rgb));
    float fFoam = vFoam.a * vColor.a;
    float3 vTinted = vBase.rgb * vColor.rgb;
    vLight = vLight * Ps11Constant(g_vLightColor).rgb + Ps11Constant(g_vAmbient).rgb;
    vLight = vLight * vTinted;
    return float4(lerp(vLight, vFoam.rgb, fFoam), fFoam);
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float fFog : FOG) : COLOR
{
    return PsOutput(OceanColor(vColor, vTex0, vTex1, vTex2), fFog);
}

float4 RED_PS_ENTRY(ps_s1_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float fFog : FOG) : COLOR
{
    float4 vResult = OceanColor(vColor, vTex0, vTex1, vTex2);
    return PsOutput(float4(vResult.rgb, 4.0 * (vColor.a - 0.5)), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(OceanVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.fFog);
}

float4 ps_s1_p0(OceanVertexT kIn) : COLOR
{
    return ps_s1_p0_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.fFog);
}
#endif
