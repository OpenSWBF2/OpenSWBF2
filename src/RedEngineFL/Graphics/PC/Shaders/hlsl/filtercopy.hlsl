#include "common.hlsli"

sampler2D g_sSource0 : register(ps, s0);
sampler2D g_sSource1 : register(ps, s1);
sampler2D g_sSource2 : register(ps, s2);
sampler2D g_sSource3 : register(ps, s3);
float4 g_avWeight[4] : register(ps, c0);

struct FilterCopyVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

FilterCopyVertexT vs_s0_p0(float4 vPosition : POSITION, float4 vTexCoords : TEXCOORD0)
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

float4 ps_s0_p0(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float4 vTex2 : TEXCOORD2,
                float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float4 vSum = tex2D(g_sSource0, vTex0.xy) * Ps11Constant(g_avWeight[0]);
    vSum = tex2D(g_sSource1, vTex1.xy) * Ps11Constant(g_avWeight[1]) + vSum;
    vSum = tex2D(g_sSource2, vTex2.xy) * Ps11Constant(g_avWeight[2]) + vSum;
    vSum = tex2D(g_sSource3, vTex3.xy) * Ps11Constant(g_avWeight[3]) + vSum;
    return PsOutput(vSum, fFog);
}

float4 ps_s2_p1(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float fFog : FOG) : COLOR
{
    float4 vSum = tex2D(g_sSource0, vTex0.xy) * Ps11Constant(g_avWeight[0]);
    vSum = tex2D(g_sSource1, vTex1.xy) * Ps11Constant(g_avWeight[1]) + vSum;
    return PsOutput(vSum, fFog);
}

float4 ps_s3_p1(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float4 vTex2 : TEXCOORD2,
                float fFog : FOG) : COLOR
{
    float4 vSum = tex2D(g_sSource0, vTex0.xy) * Ps11Constant(g_avWeight[0]);
    vSum = tex2D(g_sSource1, vTex1.xy) * Ps11Constant(g_avWeight[1]) + vSum;
    vSum = tex2D(g_sSource2, vTex2.xy) * Ps11Constant(g_avWeight[2]) + vSum;
    return PsOutput(vSum, fFog);
}
