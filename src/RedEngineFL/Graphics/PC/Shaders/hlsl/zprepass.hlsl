#include "common.hlsli"

sampler2D g_sDiffuse : register(ps, s0);

struct ZPrepassVertexT
{
    float4 vPos : POSITION;
    float fFog : FOG;
};

struct ZPrepassHardEdgedVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

ZPrepassVertexT vs_s0_p0(float4 vPosition : POSITION, float4 vIndices : BLENDINDICES)
{
    ZPrepassVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsObject(vPosition, vIndices)));
    kOut.fFog = 0.0;
    return kOut;
}

ZPrepassHardEdgedVertexT vs_s1_p0(float4 vPosition : POSITION, float4 vIndices : BLENDINDICES,
                                  float4 vColor : COLOR0, float4 vTexCoords : TEXCOORD0)
{
    ZPrepassHardEdgedVertexT kOut;
    kOut.vPos = VsProject(VsWorld(VsObject(vPosition, vIndices)));
    float4 vTex = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex0 = float4(dot(vTex, g_avCustom[0]), dot(vTex, g_avCustom[1]), g_vConst0.xz);
    kOut.vColor = VsColor(VsMaterialColor(vColor));
    kOut.fFog = 0.0;
    return kOut;
}

float4 ps_s0_p0(float fFog : FOG) : COLOR
{
    return PsOutput(float4(0.0, 0.0, 0.0, 1.0), fFog);
}

float4 ps_s1_p0(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    return PsOutput(tex2D(g_sDiffuse, vTex0.xy) * vColor, fFog);
}
