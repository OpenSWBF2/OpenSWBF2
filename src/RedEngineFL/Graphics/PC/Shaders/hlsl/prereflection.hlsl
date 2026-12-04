#include "common.hlsli"

struct PreReflectionVertexT
{
    float4 vPos : POSITION;
    float fFog : FOG;
};

PreReflectionVertexT vs_s0_p0(float4 vPosition : POSITION)
{
    PreReflectionVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition)));
    kOut.fFog = 0.0;
    return kOut;
}

PreReflectionVertexT vs_s1_p0(float4 vPosition : POSITION)
{
    PreReflectionVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition))).xyww;
    kOut.fFog = 0.0;
    return kOut;
}

float4 ps_s0_p0(float fFog : FOG) : COLOR
{
    return PsOutput(float4(0.0, 0.0, 0.0, 0.0), fFog);
}
