#include "common.hlsli"

sampler2D g_sBump : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sRefraction : register(ps, s1) : register(ps_5_0, t1);
sampler2D g_sDiffuse : register(ps, s2) : register(ps_5_0, t2);
PsSampler3 g_sProjected : register(ps, s3) : register(ps_5_0, t3);
float4 g_vBlend : register(ps, c0);

struct RefractionFarVertexT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct RefractionNearVertexT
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

float3 RefractionLight(float4 vWorld, float3 vObjectNormal, float4 vColor, out float fShare)
{
    return VsLighting(VsWorldNormal(vObjectNormal), vWorld, VsStaticLighting(vColor), fShare).xyz;
}

float RefractionFade(float fViewZ)
{
    float fFade = VsClamp(VsNearSceneFade(fViewZ));
    return fFade * fFade;
}

RefractionFarVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                              float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    RefractionFarVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float3 vLight = RefractionLight(vWorld, VsObjectNormal(vNormal, vIndices), vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    kOut.vColor0 = VsColor(float4(vMaterial.xyz * vLight, vMaterial.w));
    kOut.fFog = VsFog(dot(vWorld, g_avWorldProj[3]), vWorld);
    return kOut;
}

RefractionFarVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                              float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    RefractionFarVertexT kOut;
    float4 vWorld = VsWorld(VsObject(vPosition, vIndices));
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float3 vLight = RefractionLight(vWorld, VsObjectNormal(vNormal, vIndices), vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    kOut.vTex0 = VsTexCoord(vTexCoords, 0);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor0 = VsColor(float4(vMaterial.xyz * vLight, vMaterial.w * RefractionFade(fViewZ)));
    return kOut;
}

RefractionNearVertexT vs_s2_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                               float4 vColor : COLOR0, RED_TEX4 vTexCoords : TEXCOORD0)
{
    RefractionNearVertexT kOut;
    float4 vObject = VsObject(vPosition, vIndices);
    float3 vObjectNormal = VsObjectNormal(vNormal, vIndices);
    float4 vWorld = VsWorld(vObject);
    float4 vMaterial = VsMaterialColor(vColor);
    float fShare;
    float3 vLight = RefractionLight(vWorld, vObjectNormal, vColor, fShare);
    kOut.vPos = VsProject(vWorld);
    float4 vDistorted = vObjectNormal.xyzz * g_avCustom[0].zzzw + vObject;
    float fDistortedW = dot(vDistorted, g_avCustom[4]);
    kOut.vTex1 = float4(dot(vDistorted, g_avCustom[1]), dot(vDistorted, g_avCustom[2]), fDistortedW, fDistortedW);
    float fProjectedW = dot(vWorld, g_avProjected[5]);
    kOut.vTex3 = float4(dot(vWorld, g_avProjected[2]), dot(vWorld, g_avProjected[3]), fProjectedW, fProjectedW);
    float3 vProjected = g_avProjected[0].xyz * ((fShare * vMaterial.xyz) * g_vNearSceneFade.z);
    kOut.vColor1 = VsColor(float4(vProjected, 0.0));
    kOut.vTex0 = VsTexCoord(vTexCoords, 5);
    kOut.vTex2 = VsTexCoord(vTexCoords, 7);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor0 = VsColor(float4(vMaterial.xyz * vLight, vMaterial.w * RefractionFade(fViewZ)));
    return kOut;
}

float3 RefractionLit(RefractionNearVertexT kIn)
{
    return PsTex3(g_sProjected, kIn.vTex3).rgb * kIn.vColor1.rgb + kIn.vColor0.rgb;
}

float4 ps_s2_p0(RefractionNearVertexT kIn) : COLOR
{
    float4 vRefraction = PsTex2D(g_sRefraction, kIn.vTex1, 1);
    float3 vLit = RefractionLit(kIn);
    return PsOutput(float4(lerp(vRefraction.rgb, vLit, Ps11Constant(g_vBlend).w), kIn.vColor0.a), kIn.fFog);
}

float4 ps_s3_p0(RefractionNearVertexT kIn) : COLOR
{
    float4 vBump = tex2D(g_sBump, kIn.vTex0.xy);
    float4 vRefraction = PsTexBem(g_sRefraction, kIn.vTex1, 1, vBump);
    float3 vLit = RefractionLit(kIn);
    return PsOutput(float4(lerp(vRefraction.rgb, vLit, Ps11Constant(g_vBlend).w), kIn.vColor0.a), kIn.fFog);
}

float4 ps_s4_p0(RefractionNearVertexT kIn) : COLOR
{
    float4 vRefraction = PsTex2D(g_sRefraction, kIn.vTex1, 1);
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex2.xy);
    float3 vLit = RefractionLit(kIn) * vDiffuse.rgb;
    float fBlend = -vDiffuse.a * Ps11Constant(g_vBlend).w + vDiffuse.a;
    return PsOutput(float4(lerp(vRefraction.rgb, vLit, fBlend), kIn.vColor0.a), kIn.fFog);
}

float4 ps_s5_p0(RefractionNearVertexT kIn) : COLOR
{
    float4 vBump = tex2D(g_sBump, kIn.vTex0.xy);
    float4 vRefraction = PsTexBem(g_sRefraction, kIn.vTex1, 1, vBump);
    float4 vDiffuse = tex2D(g_sDiffuse, kIn.vTex2.xy);
    float3 vLit = RefractionLit(kIn) * vDiffuse.rgb;
    float fBlend = -vDiffuse.a * Ps11Constant(g_vBlend).w + vDiffuse.a;
    return PsOutput(float4(lerp(vRefraction.rgb, vLit, fBlend), kIn.vColor0.a), kIn.fFog);
}
