#include "common.hlsli"

sampler2D g_sDiffuse : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sDetail : register(ps, s1) : register(ps_5_0, t1);
float4 g_vMaterialFlags : register(ps, c0);

struct NormalVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

struct NormalTransparentShadowVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float2 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

struct NormalShadowVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float4 vTex2 : TEXCOORD2;
    float4 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

float4 NormalLight(float4 vWorld, float4 vNormal, float4 vIndices, float4 vColor, out float fShare)
{
    return VsLighting(VsWorldNormal(VsObjectNormal(vNormal, vIndices)), vWorld, VsStaticLighting(vColor), fShare);
}

float4 NormalProjectedCoord(float4 vWorld)
{
    return float4(dot(vWorld, g_avProjected[2]), dot(vWorld, g_avProjected[3]), dot(vWorld, g_avProjected[4]),
                  dot(vWorld, g_avProjected[5]));
}

float4 NormalProjectedColor(float fShare, float4 vMaterial, float4 vLight)
{
    float3 vProjected = g_avProjected[0].xyz * ((fShare * vMaterial.xyz) * g_vNearSceneFade.z);
    return float4(vProjected, vLight.w);
}

float3 NormalLitMaterial(float3 vLight, float4 vMaterial)
{
    return (vLight * g_avCustom[0].x + g_avCustom[0].y) * vMaterial.xyz;
}

float NormalOpaqueFade(float fViewZ)
{
    return VsNearSceneFade(fViewZ) * g_vConst1.y + g_vConst1.z;
}

float NormalTransparentFade(float fViewZ)
{
    float fFade = VsClamp(VsNearSceneFade(fViewZ));
    return fFade * fFade;
}

NormalVertexT NormalOpaque(float4 vPosition, float4 vIndices, float4 vNormal, float4 vColor, float4 vTexCoords)
{
    NormalVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float3 vLight = NormalLight(vWorld, vNormal, vIndices, vColor, fShare).xyz;
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 1);
    kOut.vTex1 = VsTexCoord(vTexCoords, 3);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor0 = VsColor(float4(NormalLitMaterial(vLight, vMaterial), NormalOpaqueFade(fViewZ)));
    return kOut;
}

NormalVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                       float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    return NormalOpaque(vPosition, vIndices, vNormal, vColor, vTexCoords);
}

NormalVertexT vs_s2_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                       float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    NormalVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float3 vLight = NormalLight(vWorld, vNormal, vIndices, vColor, fShare).xyz;
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 1);
    kOut.vTex1 = VsTexCoord(vTexCoords, 3);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor0 = VsColor(float4(NormalLitMaterial(vLight, vMaterial),
                                  vMaterial.w * NormalTransparentFade(fViewZ)));
    return kOut;
}

NormalVertexT vs_s4_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                       float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    return NormalOpaque(vPosition, vIndices, vNormal, vColor, vTexCoords);
}

NormalTransparentShadowVertexT vs_s6_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES,
                                        float4 vNormal : NORMAL, float4 vColor : COLOR0,
                                        RED_TEX4 vTexCoords : TEXCOORD0)
{
    NormalTransparentShadowVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float4 vLight = NormalLight(vWorld, vNormal, vIndices, vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 1).xy;
    kOut.vTex1 = VsTexCoord(vTexCoords, 3).xy;
    kOut.vTex2 = NormalProjectedCoord(vWorld);
    kOut.vColor1 = VsColor(NormalProjectedColor(fShare, vMaterial, vLight));
    float fShadowW = dot(vWorld, g_avShadowMap[2]);
    kOut.vTex3 = float4(dot(vWorld, g_avShadowMap[0]), dot(vWorld, g_avShadowMap[1]), fShadowW, fShadowW);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor0 = VsColor(float4(NormalLitMaterial(vLight.xyz, vMaterial),
                                  vMaterial.w * NormalTransparentFade(fViewZ)));
    return kOut;
}

NormalShadowVertexT vs_s8_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                             float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    NormalShadowVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float4 vLight = NormalLight(vWorld, vNormal, vIndices, vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 1);
    kOut.vTex1 = VsTexCoord(vTexCoords, 3);
    kOut.vTex2 = NormalProjectedCoord(vWorld);
    kOut.vColor1 = VsColor(NormalProjectedColor(fShare, vMaterial, vLight));
    kOut.vTex3 = float4(dot(vWorld, g_avShadowMap[0]), dot(vWorld, g_avShadowMap[1]), g_vConst0.x,
                        dot(vWorld, g_avShadowMap[2]));
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor0 = VsColor(float4(NormalLitMaterial(vLight.xyz, vMaterial), NormalOpaqueFade(fViewZ)));
    return kOut;
}

PsSampler2 g_sProjected : register(ps, s2) : register(ps_5_0, t2);
sampler2D g_sShadow : register(ps, s3) : register(ps_5_0, t3);
float4 g_vProjectedLight : register(ps, c1);

float3 NormalDetail(float3 vColor, float4 vDetail)
{
    return (vColor * vDetail.rgb) * 2.0;
}

float3 NormalBoost(float3 vColor, float fAmount)
{
    float3 vOnce = vColor * fAmount + vColor;
    return vOnce * fAmount + vColor;
}

bool NormalHardEdge(float4 vDiffuse)
{
    return ((vDiffuse.a - 0.5) + 0.5) > 0.5;
}

float NormalFadeAlpha(float4 vColor0)
{
    return (vColor0.a - 0.5) * 4.0;
}

float NormalHardEdgedFadeAlpha(float4 vDiffuse, float4 vColor0)
{
    return (NormalHardEdge(vDiffuse) ? vColor0.a - 0.5 : -0.01) * 4.0;
}

float4 ps_s0_p0(NormalVertexT kIn) : COLOR
{
    float4 vFlags = Ps11Constant(g_vMaterialFlags);
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float fAmount = lerp(vFlags.z, vDiffuse.a, vFlags.w);
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(NormalBoost(vResult, fAmount), NormalFadeAlpha(kIn.vColor0)), kIn.fFog);
}

float4 ps_s1_p0(NormalVertexT kIn) : COLOR
{
    float4 vFlags = Ps11Constant(g_vMaterialFlags);
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(NormalBoost(vResult, vFlags.w), NormalHardEdgedFadeAlpha(vDiffuse, kIn.vColor0)),
                    kIn.fFog);
}

float4 ps_s2_p0(NormalVertexT kIn) : COLOR
{
    float4 vFlags = Ps11Constant(g_vMaterialFlags);
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float4 vLit = vDiffuse * kIn.vColor0;
    float3 vResult = NormalDetail(vLit.rgb, vDetail);
    return PsOutput(float4(NormalBoost(vResult, vFlags.w), vLit.a), kIn.fFog);
}

float4 ps_s3_p0(NormalVertexT kIn) : COLOR
{
    float4 vFlags = Ps11Constant(g_vMaterialFlags);
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float fAlpha = NormalHardEdge(vDiffuse) ? vDiffuse.a * kIn.vColor0.a : 0.0;
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(NormalBoost(vResult, vFlags.w), fAlpha), kIn.fFog);
}

float4 ps_s4_p0(NormalVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(vResult, NormalFadeAlpha(kIn.vColor0)), kIn.fFog);
}

float4 ps_s5_p0(NormalVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(vResult, NormalHardEdgedFadeAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float NormalTransparentAlpha(float4 vDiffuse, float4 vColor0)
{
    return lerp(1.0, vDiffuse.a, Ps11Constant(g_vMaterialFlags).z) * vColor0.a;
}

float NormalHardEdgedAlpha(float4 vDiffuse, float4 vColor0)
{
    return NormalHardEdge(vDiffuse) ? vDiffuse.a * vColor0.a : 0.0;
}

float3 NormalProjected(NormalShadowVertexT kIn)
{
    return PsTex2(g_sProjected, kIn.vTex2).rgb * kIn.vColor1.rgb + kIn.vColor0.rgb;
}

float NormalShadow(NormalShadowVertexT kIn)
{
    return kIn.vColor1.a * (1.0 - PsTex2D(g_sShadow, kIn.vTex3, 3).a);
}

float3 NormalProjectedShadowed(NormalShadowVertexT kIn, float4 vDiffuse)
{
    float4 vShadow = PsTex2D(g_sShadow, kIn.vTex3, 3);
    float fCaster = lerp(1.0, vShadow.a, Ps11Constant(g_vProjectedLight).w);
    float3 vLit = (PsTex2(g_sProjected, kIn.vTex2).rgb * kIn.vColor1.rgb) * fCaster + kIn.vColor0.rgb;
    float fShadow = saturate(kIn.vColor1.a * (1.0 - vShadow.a));
    return (vLit * vDiffuse.rgb) * (1.0 - fShadow);
}

float4 RED_PS_ENTRY(ps_s6_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(vResult, NormalTransparentAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s7_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(vDiffuse.rgb * kIn.vColor0.rgb, vDetail);
    return PsOutput(float4(vResult, NormalHardEdgedAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 ps_s8_p0(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(NormalProjected(kIn) * vDiffuse.rgb, vDetail);
    return PsOutput(float4(vResult, NormalFadeAlpha(kIn.vColor0)), kIn.fFog);
}

float4 ps_s9_p0(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(NormalProjected(kIn) * vDiffuse.rgb, vDetail);
    return PsOutput(float4(vResult, NormalHardEdgedFadeAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s10_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(NormalProjected(kIn) * vDiffuse.rgb, vDetail);
    return PsOutput(float4(vResult, NormalTransparentAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s11_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vResult = NormalDetail(NormalProjected(kIn) * vDiffuse.rgb, vDetail);
    return PsOutput(float4(vResult, NormalHardEdgedAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 ps_s12_p0(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = (vDiffuse.rgb * kIn.vColor0.rgb) * (1.0 - NormalShadow(kIn));
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalFadeAlpha(kIn.vColor0)), kIn.fFog);
}

float4 ps_s13_p0(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = (vDiffuse.rgb * kIn.vColor0.rgb) * (1.0 - NormalShadow(kIn));
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalHardEdgedFadeAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 ps_s14_p0(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = NormalProjectedShadowed(kIn, vDiffuse);
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalFadeAlpha(kIn.vColor0)), kIn.fFog);
}

float4 ps_s15_p0(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = NormalProjectedShadowed(kIn, vDiffuse);
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalHardEdgedFadeAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s16_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = (vDiffuse.rgb * kIn.vColor0.rgb) * (1.0 - NormalShadow(kIn));
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalTransparentAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s17_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = (vDiffuse.rgb * kIn.vColor0.rgb) * (1.0 - NormalShadow(kIn));
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalHardEdgedAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s18_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = (NormalProjected(kIn) * vDiffuse.rgb) * (1.0 - NormalShadow(kIn));
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalTransparentAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

float4 RED_PS_ENTRY(ps_s19_p0)(NormalShadowVertexT kIn) : COLOR
{
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex0.xy);
    float4 vDetail = tex2D(g_sDetail, kIn.vTex1.xy);
    float3 vLit = (NormalProjected(kIn) * vDiffuse.rgb) * (1.0 - NormalShadow(kIn));
    return PsOutput(float4(NormalDetail(vLit, vDetail), NormalHardEdgedAlpha(vDiffuse, kIn.vColor0)), kIn.fFog);
}

#ifdef RED_SM5
NormalShadowVertexT NormalShadowInput(NormalTransparentShadowVertexT kIn)
{
    NormalShadowVertexT kOut;
    kOut.vPos = kIn.vPos;
    kOut.vColor0 = kIn.vColor0;
    kOut.vColor1 = kIn.vColor1;
    kOut.vTex0 = float4(kIn.vTex0, 0.0, 1.0);
    kOut.vTex1 = float4(kIn.vTex1, 0.0, 1.0);
    kOut.vTex2 = kIn.vTex2;
    kOut.vTex3 = kIn.vTex3;
    kOut.fFog = kIn.fFog;
    return kOut;
}

float4 ps_s6_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s6_p0_body(NormalShadowInput(kIn));
}

float4 ps_s7_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s7_p0_body(NormalShadowInput(kIn));
}

float4 ps_s10_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s10_p0_body(NormalShadowInput(kIn));
}

float4 ps_s11_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s11_p0_body(NormalShadowInput(kIn));
}

float4 ps_s16_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s16_p0_body(NormalShadowInput(kIn));
}

float4 ps_s17_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s17_p0_body(NormalShadowInput(kIn));
}

float4 ps_s18_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s18_p0_body(NormalShadowInput(kIn));
}

float4 ps_s19_p0(NormalTransparentShadowVertexT kIn) : COLOR
{
    return ps_s19_p0_body(NormalShadowInput(kIn));
}
#endif
