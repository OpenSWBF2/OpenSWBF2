#include "common.hlsli"

sampler2D g_sSource0 : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sSource1 : register(ps, s1) : register(ps_5_0, t1);
sampler2D g_sSource2 : register(ps, s2) : register(ps_5_0, t2);
sampler2D g_sSource3 : register(ps, s3) : register(ps_5_0, t3);
float4 g_vLuminance : register(ps, c0);
float4 g_vGlow : register(ps, c1);
float4 g_vScale : register(ps, c2);

struct HdrVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct HdrBloomVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

float4 HdrPosition(float4 vPosition)
{
    float2 vPos = vPosition.xy - g_avCustom[1].zw;
    vPos = vPos + vPos;
    return float4(vPos * g_vConst0.zw + g_vConst0.wz, g_vConst0.yz);
}

HdrVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    HdrVertexT kOut;
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vPos = HdrPosition(vPosition);
    kOut.fFog = 0.0;
    return kOut;
}

HdrBloomVertexT vs_s2_p0(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    HdrBloomVertexT kOut;
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    float4 vOffset = g_avCustom[2];
    kOut.vTex0 = float4(vTex.xy * vOffset.xy + vOffset.zw, vTex.zw);
    kOut.vTex1 = float4(vTex.x * vOffset.x - vOffset.z, vTex.y * vOffset.y + vOffset.w, vTex.zw);
    kOut.vTex2 = float4(vTex.x * vOffset.x + vOffset.z, vTex.y * vOffset.y - vOffset.w, vTex.zw);
    kOut.vTex3 = float4(vTex.xy * vOffset.xy - vOffset.zw, vTex.zw);
    kOut.vPos = HdrPosition(vPosition);
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vLuminance = Ps11Constant(g_vLuminance);
    float4 vTexel = tex2D(g_sSource0, vTex0.xy);
    float3 vAbove = saturate(vTexel.rgb - vLuminance.a);
    float fTest = dot(vAbove, vLuminance.rgb) + 0.45;
    return PsOutput(float4(fTest > 0.5 ? vTexel.rgb : 0.0, fTest), fFog);
}

float4 RED_PS_ENTRY(ps_s1_p0)(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vTexel = tex2D(g_sSource0, vTex0.xy);
    float fLuminance = dot(vTexel.rgb, Ps11Constant(g_vLuminance).rgb);
    return PsOutput(fLuminance, fFog);
}

float4 RED_PS_ENTRY(ps_s2_p0)(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float4 vTex2 : TEXCOORD2,
                              float4 vTex3 : TEXCOORD3, float fFog : FOG) : COLOR
{
    float fWeight = Ps11Constant(g_vGlow).a;
    float4 vFirst = tex2D(g_sSource1, vTex1.xy) * fWeight + tex2D(g_sSource0, vTex0.xy) * fWeight;
    float4 vSecond = tex2D(g_sSource3, vTex3.xy) * fWeight + tex2D(g_sSource2, vTex2.xy) * fWeight;
    return PsOutput(vFirst + vSecond, fFog);
}

float4 RED_PS_ENTRY(ps_s3_p0)(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vScale = Ps11Constant(g_vScale);
    float4 vTexel = tex2D(g_sSource0, vTex0.xy);
    return PsOutput(float4(vTexel.rgb * vScale.rgb, vScale.a), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(HdrVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vTex0, kIn.fFog);
}

float4 ps_s1_p0(HdrVertexT kIn) : COLOR
{
    return ps_s1_p0_body(kIn.vTex0, kIn.fFog);
}

float4 ps_s2_p0(HdrBloomVertexT kIn) : COLOR
{
    return ps_s2_p0_body(kIn.vTex0, kIn.vTex1, kIn.vTex2, kIn.vTex3, kIn.fFog);
}

float4 ps_s3_p0(HdrVertexT kIn) : COLOR
{
    return ps_s3_p0_body(kIn.vTex0, kIn.fFog);
}
#endif
