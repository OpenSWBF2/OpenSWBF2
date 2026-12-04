#include "common.hlsli"

struct LightBeamVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float fFog : FOG;
};

LightBeamVertexT vs_s0_p0(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    LightBeamVertexT kOut;
    float4 vWorld = VsWorld(VsDecompress(vPosition));
    float4 vMaterial = VsMaterialColor(vColor);
    kOut.vPos = VsProject(vWorld);
    float fViewZ = dot(vWorld, g_avWorldProj[3]);
    float fFade = min(max(VsNearSceneFade(fViewZ), g_vConst0.x), g_vConst0.z);
    fFade = fFade * fFade;
    kOut.fFog = VsFog(fViewZ, vWorld);
    kOut.vColor = VsColor(float4(vMaterial.rgb * g_vNearSceneFade.z, vMaterial.a * fFade));
    return kOut;
}

float4 ps_s0_p0(float4 vColor : COLOR0, float fFog : FOG) : COLOR
{
    return PsOutput(vColor, fFog);
}
