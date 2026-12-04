#include "common.hlsli"

sampler2D g_sSky : register(ps, s0);

struct SkyFogVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

SkyFogVertexT vs_s0_p0(float4 vPosition : POSITION, float4 vTexCoords : TEXCOORD0)
{
    SkyFogVertexT kOut;
    float4 vPos = VsDecompress(vPosition) * g_avCustom[0];
    kOut.vPos = float4(vPos.xy, dot(vPos, g_avCustom[1]), vPos.z);
    kOut.vTex0 = float4(vTexCoords.xy * g_avCustom[2].xy + g_avCustom[2].zw, g_vConst0.xz);
    kOut.fFog = 0.0;
    return kOut;
}

float4 ps_s0_p0(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vTexel = tex2D(g_sSky, vTex0.xy);
    return PsOutput(float4(vTexel.rgb, 1.0), fFog);
}
