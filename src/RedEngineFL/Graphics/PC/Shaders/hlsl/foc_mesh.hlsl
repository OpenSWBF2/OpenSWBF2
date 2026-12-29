sampler2D g_sBase : register(s0) : register(ps_5_0, t0);
sampler2D g_sNormal : register(s1) : register(ps_5_0, t1);

float3 FocSph(float4 avSph[12], float3 vWorldNormal)
{
    float4 vNormal = float4(vWorldNormal, 1.0);
    float3 vResult;
    for (int i = 0; i < 3; ++i)
    {
        float4 vRow = avSph[i * 4] * vNormal.x + avSph[i * 4 + 1] * vNormal.y;
        vRow = avSph[i * 4 + 2] * vNormal.z + vRow;
        vRow = vRow + avSph[i * 4 + 3];
        vResult[i] = dot(vNormal, vRow);
    }
    return vResult;
}

float FocFog(float4 vClip, float4 vFogVals)
{
    float fDistance = 1.0 / rsqrt(dot(vClip.xyz, vClip.xyz));
    return min(max(vFogVals.x * fDistance + vFogVals.y, 0.0), 1.0);
}

float4 FocProject(float4 vPosition, float4 avWorldViewProj[4])
{
    return float4(dot(vPosition, avWorldViewProj[0]), dot(vPosition, avWorldViewProj[1]),
                  dot(vPosition, avWorldViewProj[2]), dot(vPosition, avWorldViewProj[3]));
}

float3 FocWorldNormal(float3 vNormal, float4 avWorld[3])
{
    float3 vWorldNormal = float3(dot(vNormal, avWorld[0].xyz), dot(vNormal, avWorld[1].xyz),
                                 dot(vNormal, avWorld[2].xyz));
    return vWorldNormal * rsqrt(dot(vWorldNormal, vWorldNormal));
}

float3 FocWorldPos(float4 vPosition, float4 avWorld[3])
{
    return float3(dot(vPosition, avWorld[0]), dot(vPosition, avWorld[1]), dot(vPosition, avWorld[2]));
}

struct FocMeshVertexT
{
    float4 vPos : POSITION;
    float4 vDiffuse : COLOR0;
    float4 vSpecular : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

struct FocMeshBumpVertexT
{
    float4 vPos : POSITION;
    float4 vDiffuse : COLOR0;
    float4 vSpecular : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float2 vTex1 : TEXCOORD1;
    float3 vTex2 : TEXCOORD2;
    float3 vTex3 : TEXCOORD3;
    float fFog : FOG;
};

#if defined(FOC_MESHALPHA)
float4 g_avWorldViewProj[4] : register(vs, c12);
float4 g_avWorld[3] : register(vs, c16);
float4 g_vLightScale : register(vs, c22);
float4 g_vEmissive : register(vs, c24);
float4 g_vDiffuse : register(vs, c25);
float4 g_vGlobalAmbient : register(vs, c27);
float4 g_avLightDirection[3] : register(vs, c28);
float4 g_avLightDiffuse[3] : register(vs, c31);

FocMeshVertexT vs_meshalpha(float4 vPosition : POSITION, float3 vNormal : NORMAL, float2 vTexCoord : TEXCOORD0)
{
    FocMeshVertexT kOut;
    float3 vWorldNormal = FocWorldNormal(vNormal, g_avWorld);
    float4 vAmbientMaterial = g_vDiffuse;
    float4 vDiffuseMaterial = g_vDiffuse * g_vLightScale;
    float3 vDiffuse = float3(0.0, 0.0, 0.0);
    for (int i = 0; i < 3; ++i)
    {
        vDiffuse += g_avLightDiffuse[i].xyz * max(dot(vWorldNormal, g_avLightDirection[i].xyz), 0.0);
    }
    float3 vColor = g_vEmissive.xyz + vAmbientMaterial.xyz * g_vGlobalAmbient.xyz + vDiffuseMaterial.xyz * vDiffuse;
    kOut.vPos = FocProject(vPosition, g_avWorldViewProj);
    kOut.vDiffuse = saturate(float4(vColor, vDiffuseMaterial.w));
    kOut.vSpecular = float4(0.0, 0.0, 0.0, 0.0);
    kOut.vTex0 = vTexCoord;
    kOut.fFog = 1.0;
    return kOut;
}

float4 ps_meshalpha(FocMeshVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sBase, kIn.vTex0);
    return saturate(float4(2.0 * vTexel.xyz * kIn.vDiffuse.xyz, vTexel.w * kIn.vDiffuse.w));
}
#endif

#if defined(FOC_MESHADDITIVE) || defined(FOC_MESHADDITIVEVCOLOR)
float4 g_avWorldViewProj[4] : register(vs, c0);
float4 g_vLightScale : register(vs, c4);
float4 g_vTime : register(vs, c5);
float4 g_vUVScrollRate : register(vs, c6);
#endif

#if defined(FOC_MESHADDITIVE)
float4 g_vColor : register(vs, c7);

FocMeshVertexT vs_meshadditive(float4 vPosition : POSITION, float2 vTexCoord : TEXCOORD0)
{
    FocMeshVertexT kOut;
    kOut.vPos = FocProject(float4(vPosition.xyz, 1.0), g_avWorldViewProj);
    kOut.vTex0 = g_vTime.x * g_vUVScrollRate.xy + vTexCoord;
    kOut.vDiffuse = saturate(float4((g_vLightScale.xyz * g_vColor.xyz) * g_vLightScale.w, 1.0));
    kOut.vSpecular = float4(0.0, 0.0, 0.0, 0.0);
    kOut.fFog = 1.0;
    return kOut;
}

float4 ps_meshadditive(FocMeshVertexT kIn) : COLOR
{
    return saturate(tex2D(g_sBase, kIn.vTex0) * kIn.vDiffuse);
}
#endif

#if defined(FOC_MESHADDITIVEVCOLOR)
FocMeshVertexT vs_meshadditivevcolor(float4 vPosition : POSITION, float2 vTexCoord : TEXCOORD0,
                                     float4 vVertexColor : COLOR0)
{
    FocMeshVertexT kOut;
    kOut.vPos = FocProject(float4(vPosition.xyz, 1.0), g_avWorldViewProj);
    kOut.vTex0 = g_vTime.x * g_vUVScrollRate.xy + vTexCoord;
    kOut.vDiffuse = saturate(float4((vVertexColor.xyz * g_vLightScale.xyz) * g_vLightScale.w, 1.0));
    kOut.vSpecular = float4(0.0, 0.0, 0.0, 0.0);
    kOut.fFog = 1.0;
    return kOut;
}
#endif

#if defined(FOC_MESHGLOSS) || defined(FOC_MESHGLOSSCOLORIZE)
float4 g_avSphAll[12] : register(vs, c0);
float4 g_avWorldViewProj[4] : register(vs, c12);
float4 g_avWorld[3] : register(vs, c16);
float4 g_vEyePos : register(vs, c19);
float4 g_vLight0Vector : register(vs, c20);
float4 g_vLight0Specular : register(vs, c21);
float4 g_vLightScale : register(vs, c22);
float4 g_vFogVals : register(vs, c23);
float4 g_vEmissive : register(vs, c24);
float4 g_vDiffuse : register(vs, c25);
float4 g_vSpecular : register(vs, c26);

FocMeshVertexT vs_meshgloss(float4 vPosition : POSITION, float3 vNormal : NORMAL, float2 vTexCoord : TEXCOORD0)
{
    FocMeshVertexT kOut;
    float3 vWorldNormal = FocWorldNormal(vNormal, g_avWorld);
    float3 vSph = FocSph(g_avSphAll, vWorldNormal);
    float3 vToEye = g_vEyePos.xyz - FocWorldPos(vPosition, g_avWorld);
    float3 vHalf = vToEye * rsqrt(dot(vToEye, vToEye)) + g_vLight0Vector.xyz;
    vHalf = vHalf * rsqrt(dot(vHalf, vHalf));
    float fSpecular = max(dot(vWorldNormal, vHalf), 0.0);
    fSpecular = fSpecular * fSpecular;
    fSpecular = fSpecular * fSpecular;
    fSpecular = fSpecular * fSpecular;
    fSpecular = fSpecular * fSpecular;
    float4 vClip = FocProject(vPosition, g_avWorldViewProj);
    kOut.vPos = vClip;
    kOut.vDiffuse = saturate(float4((vSph * g_vDiffuse.xyz) * g_vLightScale.xyz + g_vEmissive.xyz, g_vLightScale.w));
    kOut.vSpecular = saturate(float4((fSpecular * g_vLight0Specular.xyz) * g_vSpecular.xyz, 1.0));
    kOut.vTex0 = vTexCoord;
    kOut.fFog = FocFog(vClip, g_vFogVals);
    return kOut;
}

float4 ps_meshgloss(FocMeshVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sBase, kIn.vTex0);
    float3 vColor = (vTexel.xyz * kIn.vDiffuse.xyz) * 2.0;
    vColor = vTexel.w * kIn.vSpecular.xyz + vColor;
    return saturate(float4(vColor, kIn.vDiffuse.w));
}
#endif

#if defined(FOC_MESHGLOSSCOLORIZE)
float4 g_vColorization : register(ps, c0);

float4 ps_meshglosscolorize(FocMeshVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sBase, kIn.vTex0);
    float4 vGloss = tex2D(g_sNormal, kIn.vTex0);
    float3 vColor = lerp(vTexel.xyz, vTexel.xyz * g_vColorization.xyz, vTexel.w);
    vColor = (vColor * kIn.vDiffuse.xyz) * 2.0;
    vColor = vGloss.x * kIn.vSpecular.xyz + vColor;
    return saturate(float4(vColor, kIn.vDiffuse.w));
}
#endif

#if defined(FOC_MESHBUMPCOLORIZE)
float4 g_avSphFill[12] : register(vs, c0);
float4 g_avWorldViewProj[4] : register(vs, c12);
float4 g_avWorld[3] : register(vs, c16);
float4 g_vEyePosObj : register(vs, c19);
float4 g_vLight0ObjVector : register(vs, c20);
float4 g_vLightScale : register(vs, c21);
float4 g_vFogVals : register(vs, c22);
float4 g_vEmissive : register(vs, c23);
float4 g_vDiffuse : register(vs, c24);
float4 g_vUVOffset : register(vs, c25);

float4 g_vPsLight0Diffuse : register(ps, c0);
float4 g_vPsLight0Specular : register(ps, c1);
float4 g_vPsLightScale : register(ps, c2);
float4 g_vPsDiffuse : register(ps, c3);
float4 g_vPsSpecular : register(ps, c4);
float4 g_vPsColorization : register(ps, c5);

FocMeshBumpVertexT vs_meshbumpcolorize(float4 vPosition : POSITION, float3 vNormal : NORMAL,
                                       float2 vTexCoord : TEXCOORD0, float3 vTangent : TANGENT,
                                       float3 vBinormal : BINORMAL)
{
    FocMeshBumpVertexT kOut;
    float3 vLight = g_vLight0ObjVector.xyz;
    float3 vTangentLight = float3(dot(vLight, vTangent), dot(vLight, vBinormal), dot(vLight, vNormal));
    vTangentLight = vTangentLight * rsqrt(dot(vTangentLight, vTangentLight));
    float3 vEye = g_vEyePosObj.xyz - vPosition.xyz;
    float3 vHalf = vEye * rsqrt(dot(vEye, vEye)) + vLight;
    vHalf = vHalf * rsqrt(dot(vHalf, vHalf));
    float3 vTangentHalf = float3(dot(vHalf, vTangent), dot(vHalf, vBinormal), dot(vHalf, vNormal));
    vTangentHalf = vTangentHalf * rsqrt(dot(vTangentHalf, vTangentHalf));
    float3 vSph = FocSph(g_avSphFill, FocWorldNormal(vNormal, g_avWorld));
    float4 vClip = FocProject(vPosition, g_avWorldViewProj);
    float2 vTex = vTexCoord + g_vUVOffset.xy;
    kOut.vPos = vClip;
    kOut.vDiffuse = saturate(float4((vSph * g_vDiffuse.xyz) * g_vLightScale.xyz + g_vEmissive.xyz, g_vLightScale.w));
    kOut.vSpecular = float4(0.0, 0.0, 0.0, 1.0);
    kOut.vTex0 = vTex;
    kOut.vTex1 = vTex;
    kOut.vTex2 = vTangentLight * 0.5 + 0.5;
    kOut.vTex3 = vTangentHalf * 0.5 + 0.5;
    kOut.fFog = FocFog(vClip, g_vFogVals);
    return kOut;
}

float4 ps_meshbumpcolorize(FocMeshBumpVertexT kIn) : COLOR
{
    float4 vBase = tex2D(g_sBase, kIn.vTex0);
    float4 vNormalTex = tex2D(g_sNormal, kIn.vTex1);
    float3 vTinted = g_vPsColorization.xyz * vBase.xyz - vBase.xyz;
    vTinted = vBase.w * vTinted + vBase.xyz;
    float3 vLight = (kIn.vTex2 - 0.5) * 2.0;
    float3 vNormal = (vNormalTex.xyz - 0.5) * 2.0;
    float3 vLit = (saturate(dot(vNormal, vLight)) * g_vPsDiffuse.xyz) * g_vPsLight0Diffuse.xyz;
    vLit = vLit * g_vPsLightScale.xyz + kIn.vDiffuse.xyz;
    float3 vColor = (vTinted * vLit) * 2.0;
    float3 vHalf = (kIn.vTex3 - 0.5) * 2.0;
    float fGloss = pow(saturate(dot(vNormal, vHalf)), 16.0);
    float3 vGloss = fGloss * (g_vPsLight0Specular.xyz * g_vPsSpecular.xyz);
    return float4(vGloss * vNormalTex.w + vColor, kIn.vDiffuse.w);
}
#endif
