#include "common.hlsli"

struct StencilShadowVertexT
{
    float4 vPos : POSITION;
    float fFog : FOG;
};

float4 ShadowHardSkin(float4 vPosition, float fIndex)
{
    float4 vDecompressed = VsDecompress(vPosition);
    int iBone = (int)fIndex;
    return float4(dot(vDecompressed, g_avBone[iBone]), dot(vDecompressed, g_avBone[iBone + 1]),
                  dot(vDecompressed, g_avBone[iBone + 2]), g_vConst0.z);
}

float3 ShadowHardSkinNormal(float4 vNormal, float fIndex)
{
    float3 vDecompressed = VsDecompressNormal(vNormal);
    int iBone = (int)fIndex;
    return float3(dot(g_avBone[iBone].xyz, vDecompressed), dot(g_avBone[iBone + 1].xyz, vDecompressed),
                  dot(g_avBone[iBone + 2].xyz, vDecompressed));
}

void ShadowSoftRows(float4 vWeights, float4 vIndices, out float4 vRow0, out float4 vRow1, out float4 vRow2)
{
    float3 vScaled = vIndices.xyz * g_vConst1.w;
    int iFirst = (int)vScaled.x;
    int iSecond = (int)vScaled.y;
    int iThird = (int)vScaled.z;
    float fThird = dot(vWeights, g_vConst0.wwxz);
    vRow0 = vWeights.x * g_avBone[iFirst];
    vRow1 = vWeights.x * g_avBone[iFirst + 1];
    vRow2 = vWeights.x * g_avBone[iFirst + 2];
    vRow0 = vWeights.y * g_avBone[iSecond] + vRow0;
    vRow1 = vWeights.y * g_avBone[iSecond + 1] + vRow1;
    vRow2 = vWeights.y * g_avBone[iSecond + 2] + vRow2;
    vRow0 = fThird * g_avBone[iThird] + vRow0;
    vRow1 = fThird * g_avBone[iThird + 1] + vRow1;
    vRow2 = fThird * g_avBone[iThird + 2] + vRow2;
}

float4 ShadowSoftSkin(float4 vPosition, float4 vWeights, float4 vIndices)
{
    float4 vDecompressed = VsDecompress(vPosition);
    float4 vRow0;
    float4 vRow1;
    float4 vRow2;
    ShadowSoftRows(vWeights, vIndices, vRow0, vRow1, vRow2);
    return float4(dot(vDecompressed, vRow0), dot(vDecompressed, vRow1), dot(vDecompressed, vRow2), g_vConst0.z);
}

float3 ShadowSoftSkinNormal(float4 vNormal, float4 vWeights, float4 vIndices)
{
    float3 vDecompressed = VsDecompressNormal(vNormal);
    float4 vRow0;
    float4 vRow1;
    float4 vRow2;
    ShadowSoftRows(vWeights, vIndices, vRow0, vRow1, vRow2);
    return float3(dot(vRow0.xyz, vDecompressed), dot(vRow1.xyz, vDecompressed), dot(vRow2.xyz, vDecompressed));
}

float3 ShadowFaceNormal(float4 vFirst, float4 vSecond, float4 vThird)
{
    float3 vEdge0 = vFirst.xyz - vSecond.xyz;
    float3 vEdge1 = vThird.xyz - vSecond.xyz;
    return vEdge1.yzx * vEdge0.zxy - vEdge1.zxy * vEdge0.yzx;
}

float4 ShadowExtrudeDirectional(float4 vWorld, float3 vWorldNormal)
{
    float fFacing = dot(vWorldNormal, -g_avCustom[0].xyz) >= g_vConst0.x ? 1.0 : 0.0;
    float fAmount = fFacing * g_avCustom[1].x + g_avCustom[1].y;
    return float4(fAmount * g_avCustom[0].xyz + vWorld.xyz, vWorld.w);
}

float4 ShadowExtrudePoint(float4 vWorld, float3 vWorldNormal)
{
    float3 vTo = vWorld.xyz - g_avCustom[0].xyz;
    float fDistanceSq = dot(vTo, vTo);
    float fInverse = rsqrt(fDistanceSq);
    float3 vDirection = vTo * fInverse;
    float fDistance = fDistanceSq * fInverse;
    float fReach = max(g_avCustom[0].w - fDistance, g_vConst0.x);
    float fFacing = dot(vWorldNormal, -vDirection) >= g_vConst0.x ? 1.0 : 0.0;
    float fAmount = fFacing * fReach + g_avCustom[1].x;
    return float4(fAmount * vDirection + vWorld.xyz, vWorld.w);
}

float4 ShadowExtrude(float4 vWorld, float3 vObjectNormal, bool bPoint)
{
    float3 vWorldNormal = VsWorldNormal(vObjectNormal);
    if (bPoint)
    {
        return ShadowExtrudePoint(vWorld, vWorldNormal);
    }
    return ShadowExtrudeDirectional(vWorld, vWorldNormal);
}

StencilShadowVertexT ShadowOutput(float4 vWorld)
{
    StencilShadowVertexT kOut;
    kOut.vPos = VsProject(vWorld);
    kOut.fFog = 0.0;
    return kOut;
}

StencilShadowVertexT vs_s0_p0(RED_POS4 vPosition : POSITION)
{
    return ShadowOutput(VsWorld(VsDecompress(vPosition)));
}

StencilShadowVertexT ShadowNormalUnskinned(float4 vPosition, float4 vNormal, bool bPoint)
{
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    return ShadowOutput(ShadowExtrude(vWorld, VsDecompressNormal(vNormal), bPoint));
}

StencilShadowVertexT ShadowNormalHard(float4 vPosition, float4 vIndices,
                                      float4 vNormal, bool bPoint)
{
    float4 vWorld = VsWorld(ShadowHardSkin(vPosition, vIndices.x * g_vConst1.w));
    return ShadowOutput(ShadowExtrude(vWorld, ShadowHardSkinNormal(vNormal, vIndices.y), bPoint));
}

StencilShadowVertexT ShadowFaceHard(float4 vPosition, float4 vIndices,
                                    float4 vPosition1, float4 vPosition2, bool bPoint)
{
    float3 vScaled = vIndices.xyz * g_vConst1.w;
    float4 vFirst = ShadowHardSkin(vPosition, vScaled.x);
    float4 vSecond = ShadowHardSkin(vPosition1, vScaled.y);
    float4 vThird = ShadowHardSkin(vPosition2, vScaled.z);
    return ShadowOutput(ShadowExtrude(VsWorld(vFirst), ShadowFaceNormal(vFirst, vSecond, vThird), bPoint));
}

StencilShadowVertexT ShadowNormalSoft(float4 vPosition, float4 vWeights,
                                      float4 vIndices, float4 vNormal,
                                      float4 vWeights1, float4 vIndices1, bool bPoint)
{
    float4 vWorld = VsWorld(ShadowSoftSkin(vPosition, vWeights, vIndices));
    return ShadowOutput(ShadowExtrude(vWorld, ShadowSoftSkinNormal(vNormal, vWeights1, vIndices1), bPoint));
}

StencilShadowVertexT ShadowFaceSoft(float4 vPosition, float4 vWeights,
                                    float4 vIndices, float4 vPosition1,
                                    float4 vWeights1, float4 vIndices1,
                                    float4 vPosition2, float4 vWeights2,
                                    float4 vIndices2, bool bPoint)
{
    float4 vFirst = ShadowSoftSkin(vPosition, vWeights, vIndices);
    float4 vSecond = ShadowSoftSkin(vPosition1, vWeights1, vIndices1);
    float4 vThird = ShadowSoftSkin(vPosition2, vWeights2, vIndices2);
    return ShadowOutput(ShadowExtrude(VsWorld(vFirst), ShadowFaceNormal(vFirst, vSecond, vThird), bPoint));
}

StencilShadowVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL)
{
    return ShadowNormalUnskinned(vPosition, vNormal, false);
}

StencilShadowVertexT vs_s2_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL)
{
    return ShadowNormalHard(vPosition, vIndices, vNormal, false);
}

StencilShadowVertexT vs_s3_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES,
                              RED_POS4 vPosition1 : POSITION1, RED_POS4 vPosition2 : POSITION2)
{
    return ShadowFaceHard(vPosition, vIndices, vPosition1, vPosition2, false);
}

StencilShadowVertexT vs_s4_p0(RED_POS4 vPosition : POSITION, float4 vWeights : BLENDWEIGHT,
                              float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                              float4 vWeights1 : BLENDWEIGHT1, float4 vIndices1 : BLENDINDICES1)
{
    return ShadowNormalSoft(vPosition, vWeights, vIndices, vNormal, vWeights1, vIndices1, false);
}

StencilShadowVertexT vs_s5_p0(RED_POS4 vPosition : POSITION, float4 vWeights : BLENDWEIGHT,
                              float4 vIndices : BLENDINDICES, RED_POS4 vPosition1 : POSITION1,
                              float4 vWeights1 : BLENDWEIGHT1, float4 vIndices1 : BLENDINDICES1,
                              RED_POS4 vPosition2 : POSITION2, float4 vWeights2 : BLENDWEIGHT2,
                              float4 vIndices2 : BLENDINDICES2)
{
    return ShadowFaceSoft(vPosition, vWeights, vIndices, vPosition1, vWeights1, vIndices1, vPosition2, vWeights2,
                          vIndices2, false);
}

StencilShadowVertexT vs_s6_p0(RED_POS4 vPosition : POSITION, float4 vNormal : NORMAL)
{
    return ShadowNormalUnskinned(vPosition, vNormal, true);
}

StencilShadowVertexT vs_s7_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL)
{
    return ShadowNormalHard(vPosition, vIndices, vNormal, true);
}

StencilShadowVertexT vs_s8_p0(RED_POS4 vPosition : POSITION, float4 vIndices : BLENDINDICES,
                              RED_POS4 vPosition1 : POSITION1, RED_POS4 vPosition2 : POSITION2)
{
    return ShadowFaceHard(vPosition, vIndices, vPosition1, vPosition2, true);
}

StencilShadowVertexT vs_s9_p0(RED_POS4 vPosition : POSITION, float4 vWeights : BLENDWEIGHT,
                              float4 vIndices : BLENDINDICES, float4 vNormal : NORMAL,
                              float4 vWeights1 : BLENDWEIGHT1, float4 vIndices1 : BLENDINDICES1)
{
    return ShadowNormalSoft(vPosition, vWeights, vIndices, vNormal, vWeights1, vIndices1, true);
}

StencilShadowVertexT vs_s10_p0(RED_POS4 vPosition : POSITION, float4 vWeights : BLENDWEIGHT,
                               float4 vIndices : BLENDINDICES, RED_POS4 vPosition1 : POSITION1,
                               float4 vWeights1 : BLENDWEIGHT1, float4 vIndices1 : BLENDINDICES1,
                               RED_POS4 vPosition2 : POSITION2, float4 vWeights2 : BLENDWEIGHT2,
                               float4 vIndices2 : BLENDINDICES2)
{
    return ShadowFaceSoft(vPosition, vWeights, vIndices, vPosition1, vWeights1, vIndices1, vPosition2, vWeights2,
                          vIndices2, true);
}
