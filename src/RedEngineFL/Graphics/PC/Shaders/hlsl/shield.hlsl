#include "common.hlsli"

sampler2D g_sDiffuse : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sSpecularSpot : register(ps, s1) : register(ps_5_0, t1);

struct ShieldVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float3 vSpecular : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

ShieldVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL, RED_TEX4 vTexCoords : TEXCOORD0)
{
    ShieldVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float3 vWorldNormal = VsWorldNormal(VsDecompressNormal(vNormal));
    float3 vLightDir = g_avDirectional[1].xyz;
    float3 vView = vWorld.xyz - g_vViewPos.xyz;
    float fFacing = dot(-vView, vWorldNormal);
    float3 vReflected = fFacing * vWorldNormal + vView;
    vReflected = fFacing * vWorldNormal + vReflected;
    float fDistanceSq = max(dot(vView, vView), g_avCustom[3].w);
    float fAngle = dot(vReflected, vView) / fDistanceSq;
    fAngle = fAngle * -g_vConst0.y + g_vConst0.y;
    fAngle = fAngle * g_avCustom[3].z;
    fAngle = -fAngle * g_vDiffuse.w + g_vDiffuse.w;
    float fSpotZ = dot(vReflected, -vLightDir);
    kOut.vTex1 = float4(dot(vReflected, g_avCustom[1].xyz), dot(vReflected, g_avCustom[2].xyz), fSpotZ, fSpotZ) +
                 fSpotZ;
    float fFront = fFacing >= g_vConst0.x ? 1.0 : 0.0;
    float3 vSpecular = (fFront * fFront) * g_avCustom[0].xyz;
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = (vTexCoords * g_vNormalTexDecompress.zzzw).xy + g_avCustom[3].xy;
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    float fFade = VsClamp(fViewZ * g_avCustom[4].x + g_avCustom[4].y) * fAngle;
    vSpecular = vSpecular * fFade;
    kOut.vSpecular = saturate(vSpecular * g_vNearSceneFade.z);
    kOut.vColor = VsColor(float4(g_vDiffuse.rgb * g_vNearSceneFade.z, g_vDiffuse.a * fFade));
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vColor : COLOR0, float3 vSpecular : COLOR1, float4 vTex0 : TEXCOORD0,
                              float4 vTex1 : TEXCOORD1, float fFog : FOG) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, vTex0.xy);
    float4 vSpot = PsTex2D(g_sSpecularSpot, vTex1, 1);
    float3 vSpecularColor = vDiffuse.a + 0.49 > 0.5 ? vSpot.rgb * vSpecular : 0.0;
    float4 vLit = vDiffuse * vColor;
    return PsOutput(float4(vLit.rgb * vLit.a + vSpecularColor, vDiffuse.a), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(ShieldVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vColor, kIn.vSpecular, float4(kIn.vTex0, 0.0, 1.0), kIn.vTex1, kIn.fFog);
}
#endif
