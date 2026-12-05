float4 g_vFillDepth : register(vs, c97);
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
    kOut.vTex = vCorner;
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
