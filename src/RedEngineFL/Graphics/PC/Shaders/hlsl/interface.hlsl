#include "common.hlsli"

sampler2D g_sBitmap : register(ps, s0) : register(ps_5_0, t0);
sampler2D g_sMask : register(ps, s1) : register(ps_5_0, t1);
float4 g_vColor : register(ps, c0);

struct InterfaceMaskedVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

struct InterfaceVectorVertexT
{
    float4 vPos : POSITION;
    float4 vColor : COLOR0;
    float fFog : FOG;
};

struct InterfacePlainVertexT
{
    float4 vPos : POSITION;
    float fFog : FOG;
};

struct InterfaceBitmapVertexT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

float4 InterfacePosition(float4 vPosition)
{
    float4 vProjected = VsProject(VsWorld(vPosition));
    return float4(vProjected.xy * g_avCustom[0].xy + g_avCustom[0].zw, vProjected.zw);
}

InterfaceMaskedVertexT vs_s0_p0(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0,
                                RED_TEX4 vTexCoords2 : TEXCOORD1)
{
    InterfaceMaskedVertexT kOut;
    kOut.vPos = InterfacePosition(vPosition);
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.vTex1 = vTexCoords2 * g_vNormalTexDecompress.zzzw;
    kOut.fFog = 0.0;
    return kOut;
}

InterfaceVectorVertexT vs_s1_p0(RED_POS4 vPosition : POSITION, float4 vColor : COLOR0)
{
    InterfaceVectorVertexT kOut;
    kOut.vPos = InterfacePosition(vPosition);
    kOut.vColor = VsColor(vColor);
    kOut.fFog = 0.0;
    return kOut;
}

InterfacePlainVertexT vs_s2_p0(RED_POS4 vPosition : POSITION)
{
    InterfacePlainVertexT kOut;
    kOut.vPos = InterfacePosition(vPosition);
    kOut.fFog = 0.0;
    return kOut;
}

InterfaceBitmapVertexT vs_s3_p0(RED_POS4 vPosition : POSITION, RED_TEX4 vTexCoords : TEXCOORD0)
{
    InterfaceBitmapVertexT kOut;
    kOut.vPos = InterfacePosition(vPosition);
    kOut.vTex0 = vTexCoords * g_vNormalTexDecompress.zzzw;
    kOut.fFog = 0.0;
    return kOut;
}

float4 RED_PS_ENTRY(ps_s0_p0)(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1, float fFog : FOG) : COLOR
{
    float4 vBitmap = tex2D(g_sBitmap, vTex0.xy) * Ps11Constant(g_vColor);
    return PsOutput(tex2D(g_sMask, vTex1.xy) * vBitmap, fFog);
}

float4 RED_PS_ENTRY(ps_s1_p0)(float4 vColor : COLOR0, float fFog : FOG) : COLOR
{
    return PsOutput(vColor * Ps11Constant(g_vColor), fFog);
}

float4 RED_PS_ENTRY(ps_s3_p0)(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    return PsOutput(tex2D(g_sBitmap, vTex0.xy) * Ps11Constant(g_vColor), fFog);
}

#ifdef RED_SM5
float4 ps_s0_p0(InterfaceMaskedVertexT kIn) : COLOR
{
    return ps_s0_p0_body(kIn.vTex0, kIn.vTex1, kIn.fFog);
}

float4 ps_s1_p0(InterfaceVectorVertexT kIn) : COLOR
{
    return ps_s1_p0_body(kIn.vColor, kIn.fFog);
}

float4 ps_s3_p0(InterfaceBitmapVertexT kIn) : COLOR
{
    return ps_s3_p0_body(kIn.vTex0, kIn.fFog);
}
#endif
