float4 g_vFillDepth : register(vs, c97);
float4 g_vFillTex : register(vs, c17);
float4 g_vFillColor : register(ps, c16);

Texture2D g_tBlit : register(t0);
SamplerState g_sBlit : register(s0);

struct FillVertexT
{
    float4 vPos : SV_Position;
    float2 vTex : TEXCOORD0;
};

FillVertexT fill_vs(uint uiVertex : SV_VertexID)
{
    FillVertexT kOut;
    float2 vCorner = float2(uiVertex & 1, uiVertex >> 1);
    kOut.vPos = float4(vCorner.x * 2.0 - 1.0, 1.0 - vCorner.y * 2.0, g_vFillDepth.x, 1.0);
    kOut.vTex = vCorner * g_vFillTex.xy + g_vFillTex.zw;
    return kOut;
}

float4 fill_ps(FillVertexT kIn) : SV_Target
{
    return g_vFillColor;
}

float4 blit_ps(FillVertexT kIn) : SV_Target
{
    return g_tBlit.Sample(g_sBlit, kIn.vTex);
}

float4 g_vXyzrhwViewport : register(vs, c0);

Texture2D g_tGammaScene : register(t0);
SamplerState g_sGammaScene : register(s0);
Texture2D g_tGammaLut : register(t1);
SamplerState g_sGammaLut : register(s1);

FillVertexT xyzrhw_vs(float4 vPos : POSITIONT, float2 vTex : TEXCOORD0)
{
    FillVertexT kOut;
    float2 vClip = (vPos.xy - g_vXyzrhwViewport.xy) / g_vXyzrhwViewport.zw * float2(2.0, -2.0) +
                   float2(-1.0, 1.0);
    float fW = 1.0 / vPos.w;
    kOut.vPos = float4(vClip * fW, vPos.z * fW, fW);
    kOut.vTex = vTex;
    return kOut;
}

float4 gamma_ps(FillVertexT kIn) : SV_Target
{
    float4 vColor = g_tGammaScene.Sample(g_sGammaScene, kIn.vTex);
    float3 vIndex = vColor.rgb * (255.0 / 256.0) + (0.5 / 256.0);
    float fR = g_tGammaLut.Sample(g_sGammaLut, float2(vIndex.r, 0.5)).r;
    float fG = g_tGammaLut.Sample(g_sGammaLut, float2(vIndex.g, 0.5)).g;
    float fB = g_tGammaLut.Sample(g_sGammaLut, float2(vIndex.b, 0.5)).b;
    return float4(fR, fG, fB, vColor.a);
}
