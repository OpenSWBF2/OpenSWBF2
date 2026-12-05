#include "common.hlsli"

sampler2D g_sInput : register(ps, s0) : register(ps_5_0, t0);
float4 g_vScale : register(ps, c0);

struct SampleVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

SampleVertexT vs_s0_p0(RED_POS4 vPosition : POSITION)
{
    SampleVertexT kOut;
    float4 vPos = g_avPosDecompress[0] * vPosition + g_avPosDecompress[1];
    float2 vTex = (vPos.xy + g_avCustom[0].zw) * g_avCustom[0].xy;
    kOut.vTex0 = float4(vTex, g_vConst0.xz);
    kOut.vPos = g_avCustom[1];
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vTexel = tex2D(g_sInput, vTex0.xy);
    return PsOutput(vTexel.w * Ps11Constant(g_vScale), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(SampleVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vTex0, kIn.fFog);
}
#endif
