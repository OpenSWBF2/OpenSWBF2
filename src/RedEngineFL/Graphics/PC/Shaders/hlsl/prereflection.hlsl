#include "common.hlsli"

struct PreReflectionVertexT
{
    float4 vPos : POSITION;
    float fFog : FOG;
};

PreReflectionVertexT vs_s0_p0(RED_POS4 vPosition : POSITION)
{
    PreReflectionVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition)));
    kOut.fFog = 0.0;
    return kOut;
}

PreReflectionVertexT vs_s1_p0(RED_POS4 vPosition : POSITION)
{
    PreReflectionVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsDecompress(vPosition))).xyww;
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float fFog : FOG) : COLOR
{
    return PsOutput(float4(0.0, 0.0, 0.0, 0.0), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(PreReflectionVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.fFog);
}
#endif
