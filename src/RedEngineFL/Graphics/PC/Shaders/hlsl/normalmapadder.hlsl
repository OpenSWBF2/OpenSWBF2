#include "common.hlsli"

sampler2D g_sNormalMap1 : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sNormalMap2 : register(ps, s1) : register(ps_5_0, t1);
sampler2D g_sHemisphere : register(ps, s2) : register(ps_5_0, t2);
float4 g_vBlend : register(ps, c3);

struct NormalMapAdderVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

struct NormalMapAdderTangentVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float fFog : FOG;
};

NormalMapAdderVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    NormalMapAdderVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition)));
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex0 = float4(dot(vTex, g_avCustom[0]), dot(vTex, g_avCustom[1]), g_vConst0.xz);
    kOut.vTex1 = float4(dot(vTex, g_avCustom[2]), dot(vTex, g_avCustom[3]), g_vConst0.xz);
    kOut.fFog = 0.0;
    return kOut;
}

NormalMapAdderTangentVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vTangent : TANGENT,
                                      float4 vBinormal : BINORMAL, float4 vColor : COLOR0,
                                      RED_TEX4 vTexCoords : TEXCOORD0)
{
    NormalMapAdderTangentVertexT kOut;
    float3 vBinormalS = VsDecompressNormal(vTangent);
    float3 vBinormalT = VsDecompressNormal(vBinormal);
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition)));
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    float3 vRowX = float3(dot(g_avObjWorld[0].xyz, vBinormalS), dot(g_avObjWorld[0].xyz, vBinormalT), g_vConst0.y);
    float3 vRowZ = float3(dot(g_avObjWorld[2].xyz, vBinormalS), dot(g_avObjWorld[2].xyz, vBinormalT), g_vConst0.y);
    kOut.vTex1 = float4(vRowX * g_vConst0.y, g_vConst0.z);
    kOut.vTex2 = float4(vRowZ * g_vConst0.y, g_vConst0.z);
    kOut.vColor = VsColor(float4(0.0, 0.0, 0.0, VsMaterialColor(vColor).w));
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float fFog : FOG) : COLOR
{
    float4 vFirst = 2.0 * PsTex2D(g_sNormalMap1, vTex0, 0) - 1.0;
    float4 vSecond = 2.0 * PsTex2D(g_sNormalMap2, vTex1, 1) - 1.0;
    float4 vNormal = lerp(vFirst, vSecond, Ps11Constant(g_vBlend).a);
    float fHalfLengthSq = dot(vNormal.rgb, vNormal.rgb) * 0.5;
    vNormal.rgb = -vNormal.rgb * (fHalfLengthSq - 0.5) + vNormal.rgb;
    return PsOutput((vNormal + 1.0) * 0.5, fFog);
}

float4 RED_PS_ENTRY(ps_s1_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float4 vTex2 : TEXCOORD2, float fFog : FOG) : COLOR
{
    float4 vTexel = PsTex2D(g_sNormalMap1, vTex0, 0);
    float3 vNormal = 2.0 * vTexel.rgb - 1.0;
    float4 vLookup = tex2D(g_sHemisphere, float2(dot(vTex1.xyz, vNormal), dot(vTex2.xyz, vNormal)));
    return PsOutput(float4(vLookup.rgb, saturate(vColor.a * vTexel.a)), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(NormalMapAdderVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vTex0, kIn.vTex1, kIn.fFog);
}

float4 ps_s1_p0(NormalMapAdderTangentVertexT kIn) : COLOR
{
    return ps_s1_p0_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.fFog);
}
#endif
