#include "common.hlsli"

sampler2D g_sDiffuse : register(ps, s0) : register(ps_5_0, t0);

struct FlareTexturedVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct FlarePlainVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float fFog : FOG;
};

FlareTexturedVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0,
                              RED_TEX4 vTexCoords : TEXCOORD0)
{
    FlareTexturedVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition)));
    kOut.vColor = VsColor(VsMaterialColor(vColor) * g_vNearSceneFade.zzzw);
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.fFog = 0.0;
    return kOut;
}

FlarePlainVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0)
{
    FlarePlainVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition)));
    kOut.vColor = VsColor(VsMaterialColor(vColor) * g_vNearSceneFade.zzzw);
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vTexel = tex2D(g_sDiffuse, vTex0.xy);
    return PsOutput(float4(vColor.rgb, vColor.a * vTexel.a), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(FlareTexturedVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vColor, kIn.vTex0, kIn.fFog);
}
#endif
