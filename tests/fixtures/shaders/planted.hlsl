float4 g_vA : register(c4);
float4 g_vB : register(c5);
float4 g_vStray : register(c20);
sampler2D g_sFirst : register(s0);
sampler2D g_sStray : register(s3);

struct InterpFullT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
    float4 vTex1 : TEXCOORD1;
};

struct InterpShortT
{
    float4 vPos : POSITION;
    float4 vTex0 : TEXCOORD0;
};

InterpFullT vs_interp_full(float4 vPosition : POSITION)
{
    InterpFullT kOut;
    kOut.vPos = vPosition;
    kOut.vTex0 = vPosition * g_vA;
    kOut.vTex1 = vPosition * g_vB;
    return kOut;
}

InterpShortT vs_interp_short(float4 vPosition : POSITION)
{
    InterpShortT kOut;
    kOut.vPos = vPosition;
    kOut.vTex0 = vPosition * g_vA;
    return kOut;
}

float4 ps_interp(float4 vTex0 : TEXCOORD0, float4 vTex1 : TEXCOORD1) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy) * vTex1.xyzz;
}

samplerCUBE g_sCube : register(s1);

struct InterpXyT
{
    float4 vPos : POSITION;
    float2 vTex0 : TEXCOORD0;
};

InterpXyT vs_interp_xy(float4 vPosition : POSITION)
{
    InterpXyT kOut;
    kOut.vPos = vPosition;
    kOut.vTex0 = vPosition.xy * g_vA.xy;
    return kOut;
}

float4 ps_interp_2d(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy);
}

float4 ps_interp_z(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy) * vTex0.z;
}

float4 ps_interp_divide(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy / vTex0.w);
}

float4 ps_interp_cube(float4 vTex0 : TEXCOORD0) : COLOR
{
    return texCUBE(g_sCube, vTex0.xyz);
}

float4 vs_position_left(float4 vPosition : POSITION) : POSITION
{
    return (vPosition + g_vA) + g_vB;
}

float4 vs_position_right(float4 vPosition : POSITION) : POSITION
{
    return vPosition + (g_vA + g_vB);
}

float4 vs_position_mad(float4 vPosition : POSITION) : POSITION
{
    return vPosition * g_vA + g_vB;
}

float4 ps_register_stray(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy) * g_vStray;
}

float4 ps_sampler_stray(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sStray, vTex0.xy) * g_vA;
}

float4 g_vPlantedFog : register(ps, c8);
float4 g_vPlantedSwitches : register(ps, c9);

struct ContractT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
    float4 vColor1 : COLOR1;
    float fFog : FOG;
};

struct NoFogT
{
    float4 vPos : POSITION;
    float4 vColor0 : COLOR0;
};

ContractT vs_contract_good(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut;
    kOut.vPos = vPosition;
    kOut.vColor0 = saturate(vColor * g_vA);
    kOut.vColor1 = float4(0.25, 0.5, 1.0, 0.0);
    kOut.fFog = dot(vPosition, g_vB);
    return kOut;
}

ContractT vs_contract_fog_zero(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    kOut.fFog = 0.0;
    return kOut;
}

ContractT vs_contract_fog_one(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    kOut.fFog = 1.0;
    return kOut;
}

ContractT vs_contract_fog_saturated(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    kOut.fFog = saturate(kOut.fFog);
    return kOut;
}

ContractT vs_contract_color_unsaturated(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    kOut.vColor0 = vColor * g_vA;
    return kOut;
}

ContractT vs_contract_color_one_sided(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    kOut.vColor1 = saturate(lit(dot(vPosition, g_vA), dot(vPosition, g_vB), g_vA.w).zzzz);
    return kOut;
}

ContractT vs_contract_color_min_only(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    kOut.vColor1 = min(vColor * g_vA, 1.0);
    return kOut;
}

ContractT vs_contract_color_explicit_lit(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    float fDiffuse = dot(vPosition, g_vA);
    float fSpecular = dot(vPosition, g_vB);
    float fPower = clamp(g_vA.w, -127.9961, 127.9961);
    float fLit = (fDiffuse > 0.0 && fSpecular > 0.0) ? pow(fSpecular, fPower) : 0.0;
    kOut.vColor1 = saturate(fLit.xxxx);
    return kOut;
}

ContractT vs_contract_color_wrong_guard(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    ContractT kOut = vs_contract_good(vPosition, vColor);
    float fDiffuse = dot(vPosition, g_vA);
    float fSpecular = dot(vPosition, g_vB);
    float fOther = dot(vColor, g_vB);
    float fPower = clamp(g_vA.w, -127.9961, 127.9961);
    float fLit = (fDiffuse > 0.0 && fOther > 0.0) ? pow(fSpecular, fPower) : 0.0;
    kOut.vColor1 = min(fLit.xxxx, 1.0);
    return kOut;
}

NoFogT vs_contract_no_fog(float4 vPosition : POSITION, float4 vColor : COLOR0)
{
    NoFogT kOut;
    kOut.vPos = vPosition;
    kOut.vColor0 = saturate(vColor * g_vA);
    return kOut;
}

float4 ps_discard_good(float4 vColor : COLOR0, float fFog : FOG) : COLOR
{
    float fAlpha = saturate(vColor.a);
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(lerp(g_vPlantedFog.rgb, saturate(vColor.rgb), saturate(fFog)), fAlpha);
}

float4 ps_discard_constant_alpha(float4 vColor : COLOR0) : COLOR
{
    float fAlpha = 1.0;
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vColor.rgb), fAlpha);
}

float4 ps_discard_none(float4 vColor : COLOR0, float fFog : FOG) : COLOR
{
    float fAlpha = saturate(vColor.a);
    return float4(lerp(g_vPlantedFog.rgb, saturate(vColor.rgb), saturate(fFog)), fAlpha);
}

float4 ps_discard_keeps_equal(float4 vColor : COLOR0) : COLOR
{
    float fAlpha = saturate(vColor.a);
    clip(fAlpha - g_vPlantedSwitches.y);
    return float4(saturate(vColor.rgb), fAlpha);
}

float4 ps_discard_unclamped_alpha(float4 vColor : COLOR0) : COLOR
{
    float fAlpha = vColor.a * g_vA.a;
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vColor.rgb), fAlpha);
}

float4 ps_discard_zero_alpha(float4 vColor : COLOR0) : COLOR
{
    float fAlpha = 0.0;
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vColor.rgb), fAlpha);
}

float4 ps_discard_bare_constant(float4 vColor : COLOR0) : COLOR
{
    clip(0.0 > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vColor.rgb), 0.5);
}

float4 ps_discard_bare_sampled(float4 vTex0 : TEXCOORD0) : COLOR
{
    float4 vTexel = tex2D(g_sFirst, vTex0.xy);
    clip(0.0 > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vTexel.rgb), saturate(vTexel.a));
}

float4 ps_discard_select(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0) : COLOR
{
    float4 vTexel = tex2D(g_sFirst, vTex0.xy);
    float fAlpha = saturate((vTexel.a > 0.5 ? vColor.a - 0.5 : -0.01) * 4.0);
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vTexel.rgb), fAlpha);
}

float4 ps_discard_select_unsaturated(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0) : COLOR
{
    float4 vTexel = tex2D(g_sFirst, vTex0.xy);
    float fAlpha = vTexel.a > 0.5 ? saturate(vColor.a) : vColor.a * g_vA.a;
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vTexel.rgb), fAlpha);
}

float4 ps_discard_select_constant(float4 vColor : COLOR0, float4 vTex0 : TEXCOORD0) : COLOR
{
    float4 vTexel = tex2D(g_sFirst, vTex0.xy);
    float fAlpha = vTexel.a > 0.5 ? saturate(vColor.a) : -0.01;
    clip(fAlpha > g_vPlantedSwitches.y ? 1.0 : -1.0);
    return float4(saturate(vTexel.rgb), fAlpha);
}

float4 g_avPlantedLight[4] : register(c21);

float4 vs_light_two(float4 vPosition : POSITION) : POSITION
{
    return vPosition * g_avPlantedLight[0] + g_avPlantedLight[1];
}

float4 g_vPlantedViewport : register(c96);

float4 vs_clear_no_offset(float4 vPosition : POSITION) : POSITION
{
    float fW = 1.0 / vPosition.w;
    float fX = (vPosition.x * g_vPlantedViewport.x - 1.0) * fW;
    float fY = (1.0 - (vPosition.y - g_vPlantedViewport.w) * g_vPlantedViewport.y) * fW;
    return float4(fX, fY, vPosition.z * fW, fW);
}

float4 g_vPlantedNear : register(vs, c8);

struct DepsT
{
    float4 vPos : POSITION;
    float4 vColor1 : COLOR1;
};

DepsT vs_deps_good(float4 vPosition : POSITION)
{
    DepsT kOut;
    kOut.vPos = vPosition;
    kOut.vColor1 = saturate(g_vB * dot(vPosition, g_vA));
    return kOut;
}

DepsT vs_deps_dropped(float4 vPosition : POSITION)
{
    DepsT kOut;
    kOut.vPos = vPosition;
    kOut.vColor1 = saturate(g_vB * g_vA.w);
    return kOut;
}

DepsT vs_deps_window(float4 vPosition : POSITION)
{
    DepsT kOut;
    kOut.vPos = vPosition;
    kOut.vColor1 = saturate(g_vB * dot(vPosition, g_vA) + g_vPlantedNear);
    return kOut;
}

float4 ps_deps_retail(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy) * g_vA;
}

float4 ps_deps_fogged(float4 vTex0 : TEXCOORD0, float fFog : FOG) : COLOR
{
    float4 vResult = tex2D(g_sFirst, vTex0.xy) * g_vA;
    return float4(lerp(g_vPlantedFog.rgb, vResult.rgb, fFog), vResult.a);
}

float4 ps_deps_stray(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy) * g_vA * g_vStray;
}

float4 g_vPlantedProjected : register(ps, c10);

float4 ps_projected_follows(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, g_vPlantedProjected.x > 0.5 ? vTex0.xy / vTex0.w : vTex0.xy);
}

float4 ps_projected_no_flag(float4 vTex0 : TEXCOORD0) : COLOR
{
    return tex2D(g_sFirst, vTex0.xy / vTex0.w);
}
