#include "common.hlsli"

sampler2D g_sSource0 : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sSource1 : register(ps, s1) : register(ps_5_0, t1);
sampler2D g_sSource2 : register(ps, s2) : register(ps_5_0, t2);
sampler2D g_sSource3 : register(ps, s3) : register(ps_5_0, t3);
float4 g_avWeight[4] : register(ps, c0);

struct FilterCopyVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
#ifdef RED_SM5
    float fFog : FOG;
#endif
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
#ifndef RED_SM5
    float fFog : FOG;
#endif
};

FilterCopyVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    FilterCopyVertexT kOut;
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vPos = float4(vPosition.xy, g_vConst0.yz);
    kOut.vTex0 = vTex + g_avCustom[0];
    kOut.vTex1 = vTex + g_avCustom[1];
    kOut.vTex2 = vTex + g_avCustom[2];
    kOut.vTex3 = vTex + g_avCustom[3];
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float4 vTex2 : TEXCOORD2,
                              float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float4 vSum = tex2D(g_sSource0, vTex0.xy) * Ps11Constant(g_avWeight[0]);
    vSum = tex2D(g_sSource1, vTex1.xy) * Ps11Constant(g_avWeight[1]) + vSum;
    vSum = tex2D(g_sSource2, vTex2.xy) * Ps11Constant(g_avWeight[2]) + vSum;
    vSum = tex2D(g_sSource3, vTex3.xy) * Ps11Constant(g_avWeight[3]) + vSum;
    return PsOutput(vSum, fFog);
}

float4 RED_PS_ENTRY(ps_s2_p1)(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float fFog : FOG) : COLOR
{
    float4 vSum = tex2D(g_sSource0, vTex0.xy) * Ps11Constant(g_avWeight[0]);
    vSum = tex2D(g_sSource1, vTex1.xy) * Ps11Constant(g_avWeight[1]) + vSum;
    return PsOutput(vSum, fFog);
}

float4 RED_PS_ENTRY(ps_s3_p1)(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float4 vTex2 : TEXCOORD2,
                              float fFog : FOG) : COLOR
{
    float4 vSum = tex2D(g_sSource0, vTex0.xy) * Ps11Constant(g_avWeight[0]);
    vSum = tex2D(g_sSource1, vTex1.xy) * Ps11Constant(g_avWeight[1]) + vSum;
    vSum = tex2D(g_sSource2, vTex2.xy) * Ps11Constant(g_avWeight[2]) + vSum;
    return PsOutput(vSum, fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(FilterCopyVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.vTex3, kIn.fFog);
}

float4 ps_s2_p1(FilterCopyVertexT kIn) : COLOR
{
    return ps_s2_p1_body(kIn.vTex0, kIn.vTex1, kIn.fFog);
}

float4 ps_s3_p1(FilterCopyVertexT kIn) : COLOR
{
    return ps_s3_p1_body(kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.fFog);
}
#endif
