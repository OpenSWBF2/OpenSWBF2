#include "common.hlsli"

float4 g_vClearViewport : register(vs, c96);

sampler2D g_sStage0 : register(s0) : register(ps_5_0, t0);
sampler2D g_sStage1 : register(s1) : register(ps_5_0, t1);

#ifndef CLEAR_SETS
#define CLEAR_SETS 0
#endif

struct ClearVertexT
{
    float4 vPos : POSITION;
    float2 vTex0 : TEXCOORD0;
    float2 vTex1 : TEXCOORD1;
    float fFog : FOG;
};

float4 ClearClip(float4 vScreen)
{
    float fW = 1.0 / vScreen.w;
    float fX = ((vScreen.x - g_vClearViewport.z) * g_vClearViewport.x - 1.0) * fW;
    float fY = (1.0 - (vScreen.y - g_vClearViewport.w) * g_vClearViewport.y) * fW;
    return float4(fX, fY, vScreen.z * fW, fW);
}

#if CLEAR_SETS == 0
ClearVertexT vs_clear(RED_POS4 vPosition : POSITION)
{
    ClearVertexT kOut;
    kOut.vPos = ClearClip(vPosition);
    kOut.vTex0 = float2(0.0, 0.0);
    kOut.vTex1 = float2(0.0, 0.0);
    kOut.fFog = 0.0;
    return kOut;
}
#elif CLEAR_SETS == 1
ClearVertexT vs_clear(RED_POS4 vPosition : POSITION, RED_TEX2 vTexCoord0 : TEXCOORD0)
{
    ClearVertexT kOut;
    kOut.vPos = ClearClip(vPosition);
    kOut.vTex0 = vTexCoord0;
    kOut.vTex1 = float2(0.0, 0.0);
    kOut.fFog = 0.0;
    return kOut;
}
#else
ClearVertexT vs_clear(RED_POS4 vPosition : POSITION, RED_TEX2 vTexCoord0 : TEXCOORD0, RED_TEX2 vTexCoord1 : TEXCOORD1)
{
    ClearVertexT kOut;
    kOut.vPos = ClearClip(vPosition);
    kOut.vTex0 = vTexCoord0;
    kOut.vTex1 = vTexCoord1;
    kOut.fFog = 0.0;
    return kOut;
}
#endif

float4 ps_clear_factor(ClearVertexT kIn) : COLOR
{
    return PsOutput(g_vPsTextureFactor, kIn.fFog);
}

float4 ps_clear_texture(ClearVertexT kIn) : COLOR
{
    return PsOutput(g_vPsTextureFactor * tex2D(g_sStage0, kIn.vTex0), kIn.fFog);
}

float4 ps_clear_texture_constant(ClearVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sStage0, kIn.vTex0);
    return PsOutput(float4(g_vPsTextureFactor.rgb * vTexel.rgb, g_vPsTextureFactor.a), kIn.fFog);
}

float4 ps_clear_mask(ClearVertexT kIn) : COLOR
{
    float4 vMask = tex2D(g_sStage1, kIn.vTex1);
    return PsOutput(float4(g_vPsTextureFactor.rgb, g_vPsTextureFactor.a * vMask.a), kIn.fFog);
}

float4 ps_clear_texture_mask(ClearVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sStage0, kIn.vTex0);
    float4 vMask = tex2D(g_sStage1, kIn.vTex1);
    return PsOutput(float4(g_vPsTextureFactor.rgb * vTexel.rgb, g_vPsTextureFactor.a * vMask.a), kIn.fFog);
}
