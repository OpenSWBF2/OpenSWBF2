#include "common.hlsli"

sampler2D g_sDiffuse : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sBlur : register(ps, s1) : register(ps_5_0, t1);

struct ParticleVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct ParticleBlurVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

float4 ParticleTexCoords(float4 vTexCoords)
{
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    return vTex * g_avCustom[1].xyyy + g_avCustom[1].zwww;
}

ParticleVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    ParticleVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float4 vMaterial = VsMaterialColor(vColor);
    float4 vProjected = VsProject(vWorld);
    kOut.vPos = vProjected;
    float fParticleFade = VsClamp(vProjected.w * g_avCustom[0].x + g_avCustom[0].y);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    float fFade = VsClamp(VsNearSceneFade(fViewZ));
    fFade = fFade * fFade;
    fFade = fFade * fParticleFade;
    kOut.vColor = VsColor(float4(vMaterial.rgb * g_vNearSceneFade.z, vMaterial.a * fFade));
    kOut.vTex0 = ParticleTexCoords(vTexCoords);
    return kOut;
}

ParticleBlurVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, float4 vColor : COLOR0,
                             RED_TEX4 vTexCoords : TEXCOORD0)
{
    ParticleBlurVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float3 vBlurPos = VsDecompressNormal(vNormal);
    float4 vMaterial = VsMaterialColor(vColor);
    float4 vProjected = VsProject(vWorld);
    kOut.vPos = vProjected;
    float fParticleFade = VsClamp(vProjected.w * g_avCustom[0].x + g_avCustom[0].y);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    float fFade = VsClamp(VsNearSceneFade(fViewZ));
    fFade = fFade * fParticleFade;
    kOut.vColor = VsColor(float4(vMaterial.rgb, vMaterial.a * fFade));
    kOut.vTex0 = ParticleTexCoords(vTexCoords);
    float4 vBlur = vBlurPos.xyzz * g_vConst0.zzzx + g_vConst0.xxxz;
    kOut.vTex1 = float4(dot(vBlur, g_avCustom[2]), dot(vBlur, g_avCustom[3]), dot(vBlur, g_avCustom[4]),
                        dot(vBlur, g_avCustom[5]));
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    return PsOutput(tex2D(g_sDiffuse, vTex0.xy) * vColor, fFog);
}

float4 RED_PS_ENTRY(ps_s1_p0)(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1,
                              float fFog : FOG) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, vTex0.xy);
    float4 vBlur = PsTex2D(g_sBlur, vTex1, 1);
    return PsOutput(float4(vBlur.rgb * vColor.rgb, vColor.a * vDiffuse.a), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(ParticleVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vColor, kIn.vTex0, kIn.fFog);
}

float4 ps_s1_p0(ParticleBlurVertexT kIn) : COLOR
{
    return ps_s1_p0_body(kIn.vColor, kIn.vTex0, kIn.vTex1, kIn.fFog);
}
#endif
