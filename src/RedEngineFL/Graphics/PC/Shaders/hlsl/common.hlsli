#ifdef RED_SHORT_INPUTS
#define RED_POS4 int4
#define RED_TEX4 int4
#define RED_TEX2 int2
#elif defined(RED_SHORT_TEXCOORDS)
#define RED_POS4 float4
#define RED_TEX4 int4
#define RED_TEX2 int2
#else
#define RED_POS4 float4
#define RED_TEX4 float4
#define RED_TEX2 float2
#endif

#ifdef RED_SM5
#define RED_PS_ENTRY(name) name##_body
#else
#define RED_PS_ENTRY(name) name
#endif

float4 g_vConst0 : register(vs, c0);
float4 g_vConst1 : register(vs, c1);
float4 g_avWorldProj[4] : register(vs, c2);
float4 g_vViewPos : register(vs, c6);
float4 g_vFog : register(vs, c7);
float4 g_vNearSceneFade : register(vs, c8);
float4 g_avShadowMap[3] : register(vs, c9);
float4 g_vNormalTexDecompress : register(vs, c12);
float4 g_avPosDecompress[2] : register(vs, c13);
float4 g_vColorState : register(vs, c15);
float4 g_avObjWorld[3] : register(vs, c16);
float4 g_avAmbient[2] : register(vs, c19);
float4 g_avDirectional[4] : register(vs, c21);
float4 g_avPoint[8] : register(vs, c25);
float4 g_avProjected[6] : register(vs, c33);
float4 g_vDiffuse : register(vs, c39);
float4 g_avCustom[11] : register(vs, c40);
float4 g_avBone[45] : register(vs, c51);

float4 g_vPsFog : register(ps, c8);
float4 g_vPsSwitches : register(ps, c9);
float4 g_vPsProjected : register(ps, c10);
float4 g_avPsBumpMatrix[4] : register(ps, c11);
float4 g_vPsTextureFactor : register(ps, c15);

float4 Ps11Constant(float4 vConstant)
{
    return clamp(vConstant, -1.0, 1.0);
}

float4 PsOutput(float4 vResult, float fFog)
{
    float fAlpha = saturate(vResult.a);
    clip(fAlpha > g_vPsSwitches.y ? 1.0 : -1.0);
    float fFactor = saturate(fFog);
    float3 vClamped = saturate(vResult.rgb);
    float3 vFogThenClamp = saturate(lerp(g_vPsFog.rgb, vResult.rgb, fFactor));
    float3 vClampThenFog = lerp(g_vPsFog.rgb, vClamped, fFactor);
    float3 vFogged = g_vPsSwitches.x > 0.5 ? vFogThenClamp : vClampThenFog;
    return float4(g_vPsFog.a > 0.5 ? vFogged : vClamped, fAlpha);
}

float4 PsTex2D(sampler2D sStage, float4 vCoord, int iStage)
{
    return tex2D(sStage, g_vPsProjected[iStage] > 0.5 ? vCoord.xy / vCoord.w : vCoord.xy);
}

float4 PsTex3D(sampler3D sStage, float4 vCoord, int iStage)
{
    return tex3D(sStage, g_vPsProjected[iStage] > 0.5 ? vCoord.xyz / vCoord.w : vCoord.xyz);
}

float4 PsTexCube(samplerCUBE sStage, float4 vCoord)
{
    return texCUBE(sStage, vCoord.xyz);
}

float4 PsTexBem(sampler2D sStage, float4 vCoord, int iStage, float4 vEarlier)
{
    float4 vMatrix = g_avPsBumpMatrix[iStage];
    float2 vBase = g_vPsProjected[iStage] > 0.5 ? vCoord.xy / vCoord.w : vCoord.xy;
    float2 vOffset = float2(vMatrix.x * vEarlier.x + vMatrix.z * vEarlier.y,
                            vMatrix.y * vEarlier.x + vMatrix.w * vEarlier.y);
    return tex2D(sStage, vBase + vOffset);
}

float4 PsTexCubeStage(samplerCUBE sStage, float4 vCoord, int iStage)
{
    return PsTexCube(sStage, vCoord);
}

float4 PsTexVector2D(sampler2D sStage, float3 vVector)
{
    return tex2D(sStage, vVector.xy);
}

float4 PsTexVectorCube(samplerCUBE sStage, float3 vVector)
{
    return texCUBE(sStage, vVector);
}

#ifndef TEX0
#define TEX0 2D
#endif
#ifndef TEX1
#define TEX1 2D
#endif
#ifndef TEX2
#define TEX2 2D
#endif
#ifndef TEX3
#define TEX3 2D
#endif

#define PS_PASTE(a, b) a##b
#define PS_EXPAND(a, b) PS_PASTE(a, b)
#define PsSampler_2D sampler2D
#define PsSampler_CUBE samplerCUBE
#define PsSampler_VOLUME sampler3D
#define PsLookup_2D PsTex2D
#define PsLookup_CUBE PsTexCubeStage
#define PsLookup_VOLUME PsTex3D
#define PsVector_2D PsTexVector2D
#define PsVector_CUBE PsTexVectorCube

#define PsSampler0 PS_EXPAND(PsSampler_, TEX0)
#define PsSampler1 PS_EXPAND(PsSampler_, TEX1)
#define PsSampler2 PS_EXPAND(PsSampler_, TEX2)
#define PsSampler3 PS_EXPAND(PsSampler_, TEX3)
#define PsTex0(sStage, vCoord) PS_EXPAND(PsLookup_, TEX0)(sStage, vCoord, 0)
#define PsTex1(sStage, vCoord) PS_EXPAND(PsLookup_, TEX1)(sStage, vCoord, 1)
#define PsTex2(sStage, vCoord) PS_EXPAND(PsLookup_, TEX2)(sStage, vCoord, 2)
#define PsTex3(sStage, vCoord) PS_EXPAND(PsLookup_, TEX3)(sStage, vCoord, 3)
#define PsVec0(sStage, vVector) PS_EXPAND(PsVector_, TEX0)(sStage, vVector)
#define PsVec1(sStage, vVector) PS_EXPAND(PsVector_, TEX1)(sStage, vVector)
#define PsVec2(sStage, vVector) PS_EXPAND(PsVector_, TEX2)(sStage, vVector)
#define PsVec3(sStage, vVector) PS_EXPAND(PsVector_, TEX3)(sStage, vVector)

float4 VsColor(float4 vColor)
{
    return saturate(vColor);
}

#ifndef SLOT
#define SLOT 0
#endif

float4 VsDecompress(float4 vPosition)
{
    return g_avPosDecompress[0] * vPosition + g_avPosDecompress[1];
}

float4 VsObject(float4 vPosition, float4 vIndices)
{
#if SLOT & 0x40
    float4 vDecompressed = VsDecompress(vPosition);
    int iBone = (int)(vIndices.x * g_vConst1.w);
    return float4(dot(vDecompressed, g_avBone[iBone]), dot(vDecompressed, g_avBone[iBone + 1]),
                  dot(vDecompressed, g_avBone[iBone + 2]), g_vConst0.z);
#else
    return VsDecompress(vPosition);
#endif
}

float3 VsDecompressNormal(float4 vNormal)
{
    return vNormal.xyz * g_vNormalTexDecompress.x + g_vNormalTexDecompress.y;
}

float3 VsWorldNormal(float3 vNormal)
{
    return float3(dot(vNormal, g_avObjWorld[0].xyz), dot(vNormal, g_avObjWorld[1].xyz),
                  dot(vNormal, g_avObjWorld[2].xyz));
}

float3 VsObjectNormal(float4 vNormal, float4 vIndices)
{
#if SLOT & 0x40
    float3 vDecompressed = VsDecompressNormal(vNormal);
    int iBone = (int)(vIndices.x * g_vConst1.w);
    return float3(dot(g_avBone[iBone].xyz, vDecompressed), dot(g_avBone[iBone + 1].xyz, vDecompressed),
                  dot(g_avBone[iBone + 2].xyz, vDecompressed));
#else
    return VsDecompressNormal(vNormal);
#endif
}

float4 VsTexCoord(float4 vTexCoords, int iRow)
{
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    return float4(dot(vTex, g_avCustom[iRow]), dot(vTex, g_avCustom[iRow + 1]), g_vConst0.xz);
}

float4 VsLit(float fDiffuse, float fSpecular, float fPower)
{
    float fClamped = clamp(fPower, -127.9961, 127.9961);
    return float4(1.0, max(fDiffuse, 0.0), (fDiffuse > 0.0 && fSpecular > 0.0) ? pow(fSpecular, fClamped) : 0.0, 1.0);
}

float VsClamp(float fValue)
{
    return min(max(fValue, g_vConst0.x), g_vConst0.z);
}

float4 VsWorld(float4 vObject)
{
    return float4(dot(vObject, g_avObjWorld[0]), dot(vObject, g_avObjWorld[1]),
                  dot(vObject, g_avObjWorld[2]), g_vConst0.z);
}

float4 VsProject(float4 vWorld)
{
    return float4(dot(vWorld, g_avWorldProj[0]), dot(vWorld, g_avWorldProj[1]),
                  dot(vWorld, g_avWorldProj[2]), dot(vWorld, g_avWorldProj[3]));
}

float4 VsMaterialColor(float4 vColor)
{
#if SLOT & 0x80
    return (vColor * g_vColorState.yyyw + g_vColorState.xxxz) * g_vDiffuse;
#else
    return g_vDiffuse;
#endif
}

#if SLOT & 0x80
float4 VsStaticLighting(float4 vColor)
{
    return vColor * g_vColorState.xxxz + g_vColorState.z;
}
#else
float4 VsStaticLighting(float4 vColor)
{
    return g_vConst0.xxxx;
}
#endif

float VsPointLight(float3 vWorldNormal, float4 vWorld, float4 vPositionRange)
{
    float3 vTo = vWorld.xyz - vPositionRange.xyz;
    float fDistanceSq = dot(vTo, vTo);
    float3 vDirection = vTo * rsqrt(fDistanceSq);
    float fAttenuation = max(-fDistanceSq * vPositionRange.w + g_vConst0.z, g_vConst0.x);
    float fDiffuse = max(dot(vWorldNormal, -vDirection), g_vConst0.x);
    return fDiffuse * fAttenuation;
}

float VsSpotLight(float3 vWorldNormal, float4 vWorld)
{
    float3 vTo = vWorld.xyz - g_avPoint[5].xyz;
    float fDistanceSq = dot(vTo, vTo);
    float3 vDirection = vTo * rsqrt(fDistanceSq);
    float fCone = dot(vDirection, g_avPoint[6].xyz);
    float fBehind = fCone < g_vConst0.x ? 1.0 : 0.0;
    fCone = max(fCone * (g_avPoint[6].w * -fBehind + g_vConst0.z), g_vConst0.x);
    float fAttenuation = max(-fDistanceSq * g_avPoint[5].w + g_vConst0.z, g_vConst0.x);
    float fInside = fCone >= g_avPoint[7].x ? 1.0 : 0.0;
    float fOuter = fCone < g_avPoint[7].y ? 1.0 : 0.0;
    fAttenuation = fAttenuation * fInside;
    float fEdge = (fCone - g_avPoint[7].x) * g_avPoint[7].z;
    float fDiffuse = dot(vWorldNormal, -vDirection);
    float4 vLit = VsLit(fDiffuse, fEdge, g_avPoint[7].w * fOuter);
    return (max(fAttenuation, g_vConst0.x) * vLit.z) * max(fDiffuse, g_vConst0.x);
}

float4 VsLighting(float3 vWorldNormal, float4 vWorld, float4 vStatic, out float fProjectedShare)
{
#if (SLOT & 0x1f) == 0
    fProjectedShare = vStatic.w;
    return g_vNearSceneFade.zzzw;
#else
    float fUp = vWorldNormal.y * -g_vConst0.y + g_vConst0.y;
    float3 vAmbient = g_avAmbient[1].xyz * fUp + (g_avAmbient[0].xyz * -fUp + g_avAmbient[0].xyz);
    float4 vLight = float4(vAmbient + vStatic.xyz, g_vConst0.x);
    float4 vIntensity = float4(g_vConst0.x, vAmbient.y, vAmbient.z, g_vConst0.x);
    vIntensity.x = max(dot(vWorldNormal, -g_avDirectional[1].xyz), g_vConst0.x);
    vLight = vIntensity.x * g_avDirectional[0] + vLight;
    vIntensity.w = max(dot(vWorldNormal, -g_avDirectional[3].xyz), g_vConst0.x);
    vLight = vIntensity.w * g_avDirectional[2] + vLight;
#if (SLOT & 0x1f) == 0x11 || (SLOT & 0x1f) == 0x12 || (SLOT & 0x1f) == 0x13 || (SLOT & 0x1f) == 0x15 || (SLOT & 0x1f) == 0x16
    vIntensity.y = VsPointLight(vWorldNormal, vWorld, g_avPoint[1]);
    vLight = vIntensity.y * g_avPoint[0] + vLight;
#endif
#if (SLOT & 0x1f) == 0x12 || (SLOT & 0x1f) == 0x13 || (SLOT & 0x1f) == 0x16
    vIntensity.w = VsPointLight(vWorldNormal, vWorld, g_avPoint[3]);
    vLight = vIntensity.w * g_avPoint[2] + vLight;
#endif
#if (SLOT & 0x1f) == 0x13
    vIntensity.w = VsPointLight(vWorldNormal, vWorld, g_avPoint[5]);
    vLight = vIntensity.w * g_avPoint[4] + vLight;
    vIntensity.w = VsPointLight(vWorldNormal, vWorld, g_avPoint[7]);
    vLight = vIntensity.w * g_avPoint[6] + vLight;
#endif
#if (SLOT & 0x1f) == 0x14 || (SLOT & 0x1f) == 0x15 || (SLOT & 0x1f) == 0x16
    vIntensity.z = VsSpotLight(vWorldNormal, vWorld);
    vLight = vIntensity.z * g_avPoint[4] + vLight;
#endif
    fProjectedShare = dot(g_avProjected[1], vIntensity);
    vLight.xyz = -g_avProjected[0].xyz * fProjectedShare + vLight.xyz;
    float fPeak = max(max(max(vLight.x, vLight.y), vLight.z), g_vConst0.z);
    vLight.xyz = vLight.xyz * (1.0 / fPeak);
    vLight.xyz = vLight.xyz * g_vNearSceneFade.z;
    return vLight;
#endif
}

float VsNearSceneFade(float fViewZ)
{
    return fViewZ * g_vNearSceneFade.x + g_vNearSceneFade.y;
}

float VsFog(float fViewZ, float4 vWorld)
{
    return min(fViewZ * g_vFog.x + g_vFog.y, vWorld.y * g_vFog.z + g_vFog.w);
}
