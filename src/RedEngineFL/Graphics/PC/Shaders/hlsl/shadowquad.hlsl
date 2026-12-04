#include "common.hlsli"

float4 g_vColor : register(ps, c0);

struct ShadowQuadVertexT
{
    float4 vPos : POSITION;
    float fFog : FOG;
};

ShadowQuadVertexT vs_s0_p0(float4 vPosition : POSITION)
{
    ShadowQuadVertexT kOut;
    float4 vPos = g_avPosDecompress[0] * vPosition + g_avPosDecompress[1];
    kOut.vPos = float4(vPos.xy, g_vConst0.yz);
    kOut.fFog = 0.0;
    return kOut;
}

float4 ps_s0_p0(float fFog : FOG) : COLOR
{
    return PsOutput(Ps11Constant(g_vColor), fFog);
}
