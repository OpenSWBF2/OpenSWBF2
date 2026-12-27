float4 g_avWorldViewProj[4] : register(vs, c0);

sampler2D g_sTexture : register(s0) : register(ps_5_0, t0);

struct FocPrimVertexT
{
    float4 vPos : POSITION;
    float4 vDiffuse : COLOR0;
    float2 vTex0 : TEXCOORD0;
    float fFog : FOG;
};

FocPrimVertexT vs_prim(float4 vPosition : POSITION, float4 vColor : COLOR0, float2 vTexCoord : TEXCOORD0)
{
    FocPrimVertexT kOut;
    kOut.vPos = float4(dot(vPosition, g_avWorldViewProj[0]), dot(vPosition, g_avWorldViewProj[1]),
                       dot(vPosition, g_avWorldViewProj[2]), dot(vPosition, g_avWorldViewProj[3]));
    kOut.vDiffuse = saturate(vColor);
    kOut.vTex0 = vTexCoord;
    kOut.fFog = 1.0;
    return kOut;
}

float4 ps_primadditive(FocPrimVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sTexture, kIn.vTex0);
    return saturate(float4(kIn.vDiffuse.xyz * vTexel.xyz, vTexel.w));
}

float4 ps_primalpha(FocPrimVertexT kIn) : COLOR
{
    float4 vTexel = tex2D(g_sTexture, kIn.vTex0);
    return saturate(kIn.vDiffuse * vTexel);
}
