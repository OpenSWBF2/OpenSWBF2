float4 g_avSphFill[12] : register(vs, c0);
float4 g_avWorldViewProj[4] : register(vs, c12);
float4 g_avWorld[3] : register(vs, c16);
float4 g_vEyePos : register(vs, c19);
float4 g_vEyePosObj : register(vs, c20);
float4 g_vLight0ObjVector : register(vs, c21);
float4 g_vLightScale : register(vs, c22);
float4 g_vFogVals : register(vs, c23);
float4 g_vTime : register(vs, c24);
float4 g_vEmissive : register(vs, c25);
float4 g_vDiffuse : register(vs, c26);
float4 g_vAtmosphere : register(vs, c27);
float4 g_vAtmospherePower : register(vs, c28);
float4 g_vCloudScrollRate : register(vs, c29);

float4 g_vPsLight0Diffuse : register(ps, c0);
float4 g_vPsLight0Specular : register(ps, c1);
float4 g_vPsDiffuse : register(ps, c2);
float4 g_vPsSpecular : register(ps, c3);
float4 g_vPsAtmosphere : register(ps, c4);
float4 g_vPsCityColor : register(ps, c5);

sampler2D g_sBase : register(s0) : register(ps_5_0, t0);
sampler2D g_sNormal : register(s1) : register(ps_5_0, t1);
sampler2D g_sCloud : register(s2) : register(ps_5_0, t2);
sampler2D g_sCloudNormal : register(s3) : register(ps_5_0, t3);

struct FocPlanetVertexT
{
    float4 vPos : POSITION;
    float4 vDiffuse : COLOR0;
    float4 vSpecular : COLOR1;
    float2 vTex0 : TEXCOORD0;
    float2 vTex1 : TEXCOORD1;
    float2 vTex2 : TEXCOORD2;
    float3 vTex3 : TEXCOORD3;
    float3 vTex4 : TEXCOORD4;
    float2 vTex5 : TEXCOORD5;
    float fFog : FOG;
};

float FocSphChannel(float4 vNormal, int i)
{
    float4 vRow = g_avSphFill[i] * vNormal.x + g_avSphFill[i + 1] * vNormal.y;
    vRow = g_avSphFill[i + 2] * vNormal.z + vRow;
    vRow = vRow + g_avSphFill[i + 3];
    return dot(vNormal, vRow);
}

FocPlanetVertexT vs_planet(float4 vPosition : POSITION, float3 vNormal : NORMAL, float2 vTexCoord : TEXCOORD0,
                           float3 vTangent : TANGENT, float3 vBinormal : BINORMAL)
{
    FocPlanetVertexT kOut;
    float3 vLight = g_vLight0ObjVector.xyz;
    float3 vTangentLight = float3(dot(vLight, vTangent), dot(vLight, vBinormal), dot(vLight, vNormal));
    vTangentLight = vTangentLight * rsqrt(dot(vTangentLight, vTangentLight));
    float3 vEye = g_vEyePosObj.xyz - vPosition.xyz;
    float3 vHalf = vEye * rsqrt(dot(vEye, vEye)) + vLight;
    vHalf = vHalf * rsqrt(dot(vHalf, vHalf));
    float3 vTangentHalf = float3(dot(vHalf, vTangent), dot(vHalf, vBinormal), dot(vHalf, vNormal));
    vTangentHalf = vTangentHalf * rsqrt(dot(vTangentHalf, vTangentHalf));
    float3 vWorldNormal = float3(dot(vNormal, g_avWorld[0].xyz), dot(vNormal, g_avWorld[1].xyz),
                                 dot(vNormal, g_avWorld[2].xyz));
    float4 vSphNormal = float4(vWorldNormal * rsqrt(dot(vWorldNormal, vWorldNormal)), 1.0);
    float3 vSph = float3(FocSphChannel(vSphNormal, 0), FocSphChannel(vSphNormal, 4), FocSphChannel(vSphNormal, 8));
    float3 vWorldPos = float3(dot(vPosition, g_avWorld[0]), dot(vPosition, g_avWorld[1]), dot(vPosition, g_avWorld[2]));
    float3 vToEye = g_vEyePos.xyz - vWorldPos;
    vToEye = vToEye * rsqrt(dot(vToEye, vToEye));
    float fRim = exp2(log2(max(abs(1.0 - dot(vSphNormal.xyz, vToEye)), 1.175494351e-38)) * g_vAtmospherePower.x);
    float4 vClip = float4(dot(vPosition, g_avWorldViewProj[0]), dot(vPosition, g_avWorldViewProj[1]),
                          dot(vPosition, g_avWorldViewProj[2]), dot(vPosition, g_avWorldViewProj[3]));
    float fNight = dot(vNormal, -32.0 * vLight);
    float fDistance = 1.0 / rsqrt(dot(vClip.xyz, vClip.xyz));
    kOut.vPos = vClip;
    kOut.vDiffuse = saturate(float4((vSph * g_vDiffuse.xyz) * g_vLightScale.xyz + g_vEmissive.xyz, g_vLightScale.w));
    kOut.vSpecular = float4(0.0, 0.0, 0.0, 1.0);
    kOut.vTex0 = vTexCoord;
    kOut.vTex1 = vTexCoord;
    kOut.vTex2 = float2(g_vTime.x * g_vCloudScrollRate.x + vTexCoord.x, vTexCoord.y);
    kOut.vTex3 = vTangentLight * 0.5 + 0.5;
    kOut.vTex4 = vTangentHalf * 0.5 + 0.5;
    kOut.vTex5 = float2((fRim * g_vAtmosphere.w) * 2.0, min(max(fNight, 0.0), 1.0));
    kOut.fFog = min(max(g_vFogVals.x * fDistance + g_vFogVals.y, 0.0), 1.0);
    return kOut;
}

float4 ps_planet(FocPlanetVertexT kIn) : COLOR
{
    float4 vNormalTex = tex2D(g_sNormal, kIn.vTex1);
    float4 vBase = tex2D(g_sBase, kIn.vTex0);
    float4 vCloud = tex2D(g_sCloud, kIn.vTex2);
    float4 vCloudNormalTex = tex2D(g_sCloudNormal, kIn.vTex2);
    float3 vHalf = (kIn.vTex4 - 0.5) * 2.0;
    float3 vNormal = (vNormalTex.xyz - 0.5) * 2.0;
    float fGloss = pow(saturate(dot(vNormal, vHalf)), 16.0);
    float3 vGloss = fGloss * (g_vPsLight0Specular.xyz * g_vPsSpecular.xyz);
    float3 vLight = (kIn.vTex3 - 0.5) * 2.0;
    float3 vLit = (saturate(dot(vNormal, vLight)) * g_vPsDiffuse.xyz) * g_vPsLight0Diffuse.xyz + kIn.vDiffuse.xyz;
    float3 vSurface = g_vPsAtmosphere.xyz * kIn.vTex5.x + vBase.xyz;
    float fCity = (vBase.w * kIn.vTex5.y) * (1.0 - vCloud.w);
    vSurface = (vLit * vSurface) * 2.0;
    vSurface = fCity * g_vPsCityColor.xyz + vSurface;
    vSurface = vGloss * vNormalTex.w + vSurface;
    float3 vCloudNormal = (vCloudNormalTex.xyz - 0.5) * 2.0;
    float3 vClouds = (vCloud.xyz * saturate(dot(vCloudNormal, vLight))) * g_vPsLight0Diffuse.xyz + kIn.vDiffuse.xyz;
    vClouds = 2.0 * vClouds - vSurface;
    return float4(vCloud.w * vClouds + vSurface, kIn.vDiffuse.w);
}
