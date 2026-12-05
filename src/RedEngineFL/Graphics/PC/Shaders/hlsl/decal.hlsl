#include "common.hlsli"

sampler2D g_sStage0 : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sStage1 : register(ps, s1) : register(ps_5_0, t1);
float4 g_vNeutral : register(ps, c0);
float4 g_vLight : register(ps, c1);

struct DecalVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct DecalBumpVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

float DecalFade(float4 vWorld)
{
    return g_vDiffuse.w * VsNearSceneFade(dot(vWorld, g_avWorldProj[3]));
}

DecalVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    DecalVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    float3 vTinted = vColor.rgb * g_vDiffuse.rgb;
    kOut.vColor = VsColor(float4(vTinted * g_vNearSceneFade.z, DecalFade(vWorld)));
    kOut.fFog = 0.0;
    return kOut;
}

DecalBumpVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    DecalBumpVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex1 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vColor = VsColor(float4(vColor.rgb * g_vNearSceneFade.z, DecalFade(vWorld)));
    kOut.fFog = 0.0;
    return kOut;
}

DecalVertexT vs_s2_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    DecalVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vColor = VsColor(float4(vColor.rgb * g_vNearSceneFade.z, DecalFade(vWorld)));
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vNeutral = Ps11Constant(g_vNeutral);
    float4 vTexel = tex2D(g_sStage0, vTex0.xy);
    float3 vDecal = saturate(vTexel.rgb * vColor.rgb);
    float fBlend = vTexel.a * vColor.a;
    return PsOutput(float4(lerp(vNeutral.rgb, vDecal, fBlend), vNeutral.a), fFog);
}

float4 RED_PS_ENTRY(ps_s1_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float fFog : FOG) : COLOR
{
    float4 vNeutral = Ps11Constant(g_vNeutral);
    float4 vTexel = tex2D(g_sStage0, vTex0.xy);
    float4 vBump = tex2D(g_sStage1, vTex1.xy);
    float3 vLit = saturate(dot(2.0 * vBump.rgb - 1.0, 2.0 * vColor.rgb - 1.0));
    vLit = saturate(vLit * Ps11Constant(g_vLight).rgb);
    float fBlend = vBump.a * vColor.a;
    vLit = saturate(vLit * vTexel.rgb);
    fBlend = saturate(fBlend * vTexel.a);
    return PsOutput(float4(lerp(vNeutral.rgb, vLit, fBlend), fBlend), fFog);
}

float4 RED_PS_ENTRY(ps_s2_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vNeutral = Ps11Constant(g_vNeutral);
    float4 vBump = tex2D(g_sStage0, vTex0.xy);
    float3 vLit = saturate(dot(2.0 * vBump.rgb - 1.0, 2.0 * vColor.rgb - 1.0));
    vLit = saturate(vLit * Ps11Constant(g_vLight).rgb);
    float fBlend = saturate(vBump.a * vColor.a);
    return PsOutput(float4(lerp(vNeutral.rgb, vLit, fBlend), vNeutral.a), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(DecalVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vColor, kIn.vTex0, kIn.fFog);
}

float4 ps_s1_p0(DecalBumpVertexT kIn) : COLOR
{
    return ps_s1_p0_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.fFog);
}

float4 ps_s2_p0(DecalVertexT kIn) : COLOR
{
    return ps_s2_p0_body(kIn.vColor, kIn.vTex0, kIn.fFog);
}
#endif
