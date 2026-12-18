#if defined(RMLUI_VERT_MAIN)
struct VS_Input
{
    float2 position : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

struct PS_INPUT
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

cbuffer SharedConstantBuffer : register(b0)
{
    float4x4 m_transform;
    float2 m_translate;
};

cbuffer TintConstantBuffer : register(b1)
{
    float4 m_tint;
};

PS_INPUT rmlui_vert_main(const VS_Input IN)
{
    PS_INPUT result = (PS_INPUT)0;

    float2 translatedPos = IN.position + m_translate;
    float4 resPos = mul(m_transform, float4(translatedPos.x, translatedPos.y, 0.0, 1.0));

    result.position = resPos;
    result.color = IN.color * m_tint;
    result.uv = IN.uv;

    return result;
}
#endif

#if defined(RMLUI_FRAG_TEXTURE)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

float4 rmlui_frag_texture(const PS_Input IN) : SV_TARGET
{
    return IN.color * g_InputTexture.Sample(g_SamplerLinear, IN.uv);
}
#endif

#if defined(RMLUI_FRAG_TEXTURE_STRAIGHT)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

float4 rmlui_frag_texture_straight(const PS_Input IN) : SV_TARGET
{
    float4 vTex = g_InputTexture.Sample(g_SamplerLinear, IN.uv);
    vTex.rgb *= vTex.a;
    return IN.color * vTex;
}
#endif

#if defined(RMLUI_FRAG_COLOR)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

float4 rmlui_frag_color(const PS_Input IN) : SV_TARGET
{
    return IN.color;
}
#endif

#if defined(RMLUI_FRAG_GRADIENT)
#define LINEAR 0
#define RADIAL 1
#define CONIC 2
#define REPEATING_LINEAR 3
#define REPEATING_RADIAL 4
#define REPEATING_CONIC 5
#define PI 3.14159265

cbuffer SharedConstantBuffer : register(b0)
{
    float4x4 m_transform;
    float2 m_translate;

    int m_func;
    int m_num_stops;
    float2 m_p;
    float2 m_v;
    float4 m_stop_colors[MAX_NUM_STOPS];
    float4 m_stop_positions[MAX_NUM_STOPS_PACKED];
};

#define GET_STOP_POS(i) (m_stop_positions[i >> 2][i & 3])

struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

#define glsl_mod(x,y) (((x)-(y)*floor((x)/(y))))

float4 lerp_stop_colors(float t)
{
    float4 color = m_stop_colors[0];

    for (int i = 1; i < m_num_stops; i++)
    {
        color = lerp(color, m_stop_colors[i], smoothstep(GET_STOP_POS(i-1), GET_STOP_POS(i), t));
    }

    return color;
}

float4 rmlui_frag_gradient(const PS_Input IN) : SV_TARGET
{
    float t = 0.0;

    if (m_func == LINEAR || m_func == REPEATING_LINEAR)
    {
        float dist_square = dot(m_v, m_v);
        float2 V = IN.uv.xy - m_p;
        t = dot(m_v, V) / dist_square;
    }
    else if (m_func == RADIAL || m_func == REPEATING_RADIAL)
    {
        float2 V = IN.uv.xy - m_p;
        t = length(m_v * V);
    }
    else if (m_func == CONIC || m_func == REPEATING_CONIC)
    {
        float2x2 R = float2x2(m_v.x, -m_v.y, m_v.y, m_v.x);
        float2 V = mul((IN.uv.xy - m_p), R);
        t = 0.5 + atan2(-V.x, V.y) / (2.0 * PI);
    }

    if (m_func == REPEATING_LINEAR || m_func == REPEATING_RADIAL || m_func == REPEATING_CONIC)
    {
        float t0 = GET_STOP_POS(0);
        float t1 = GET_STOP_POS(m_num_stops - 1);
        t = t0 + glsl_mod(t - t0, t1 - t0);
    }

    return IN.color * lerp_stop_colors(t);
}
#endif

#if defined(RMLUI_FRAG_CREATION)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

cbuffer SharedConstantBuffer : register(b0)
{
    float4x4 m_transform;
    float2 m_translate;
    float2 m_dimensions;
    float m_value;
};

#define glsl_mod(x,y) (((x)-(y)*floor((x)/(y))))

float4 rmlui_frag_creation(const PS_Input IN) : SV_TARGET
{
    float t = m_value;
    float3 c;
    float l;
    for (int i = 0; i < 3; i++)
    {
        float2 p = IN.uv;
        float2 uv = p;
        p -= .5;
        p.x *= m_dimensions.x / m_dimensions.y;
        float z = t + ((float)i) * .07;
        l = length(p);
        uv += p / l * (sin(z) + 1.) * abs(sin(l * 9. - z - z));
        c[i] = .01 / length(glsl_mod(uv, 1.) - .5);
    }
    return float4(c / l, IN.color.a);
}
#endif

#if defined(RMLUI_VERT_PASSTHROUGH)
struct VS_Input
{
    float2 position : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

cbuffer ConstantBuffer : register(b0)
{
    float4x4 m_transform;
    float2 m_translate;
};

PS_Input rmlui_vert_passthrough(const VS_Input IN)
{
    PS_Input result = (PS_Input)0;

    result.position = float4(IN.position.xy, 0.0f, 1.0f);
    result.uv = float2(IN.uv.x, 1.0f - IN.uv.y);

    return result;
}
#endif

#if defined(RMLUI_FRAG_PASSTHROUGH)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

float4 rmlui_frag_passthrough(const PS_Input IN) : SV_TARGET
{
    return g_InputTexture.Sample(g_SamplerLinear, IN.uv);
}
#endif

#if defined(RMLUI_FRAG_PREMULTIPLY)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

float4 rmlui_frag_premultiply(const PS_Input IN) : SV_TARGET
{
    float4 vTex = g_InputTexture.Sample(g_SamplerLinear, IN.uv);
    vTex.rgb *= vTex.a;
    return vTex;
}
#endif

#if defined(RMLUI_FRAG_PREMULTIPLY_CUBIC)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

Texture2D g_InputTexture : register(t0);

float4 CubicTexel(int2 p, int2 size)
{
    float4 vTex = g_InputTexture.Load(int3(clamp(p, int2(0, 0), size - 1), 0));
    vTex.rgb *= vTex.a;
    return vTex;
}

float4 CubicWeights(float f)
{
    float f2 = f * f;
    float f3 = f2 * f;
    float g = 1.0 - f;
    return float4(g * g * g, 4.0 - 6.0 * f2 + 3.0 * f3, 1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3, f3) / 6.0;
}

float4 rmlui_frag_premultiply_cubic(const PS_Input IN) : SV_TARGET
{
    uint uiW, uiH;
    g_InputTexture.GetDimensions(uiW, uiH);
    int2 size = int2(uiW, uiH);
    float2 coord = IN.uv * float2(size) - 0.5;
    float2 base = floor(coord);
    float2 f = coord - base;
    float4 wx = CubicWeights(f.x);
    float4 wy = CubicWeights(f.y);
    float4 acc = float4(0.0, 0.0, 0.0, 0.0);
    [unroll] for (int j = 0; j < 4; ++j)
    {
        [unroll] for (int i = 0; i < 4; ++i)
        {
            acc += CubicTexel(int2(base) + int2(i - 1, j - 1), size) * (wx[i] * wy[j]);
        }
    }
    return acc;
}
#endif

#if defined(RMLUI_FRAG_PASSTHROUGH_GAMMA)
struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);
Texture2D g_tGammaLut : register(t1);
SamplerState g_sGammaLut : register(s1);

float4 rmlui_frag_passthrough_gamma(const PS_Input IN) : SV_TARGET
{
    float4 vColor = g_InputTexture.Sample(g_SamplerLinear, IN.uv);
    float3 vStraight = vColor.a > 0.0 ? vColor.rgb / vColor.a : float3(0.0, 0.0, 0.0);
    float3 vIndex = saturate(vStraight) * (255.0 / 256.0) + (0.5 / 256.0);
    float fR = g_tGammaLut.Sample(g_sGammaLut, float2(vIndex.r, 0.5)).r;
    float fG = g_tGammaLut.Sample(g_sGammaLut, float2(vIndex.g, 0.5)).g;
    float fB = g_tGammaLut.Sample(g_sGammaLut, float2(vIndex.b, 0.5)).b;
    return float4(float3(fR, fG, fB) * vColor.a, vColor.a);
}
#endif

#if defined(RMLUI_FRAG_COLOR_MATRIX)
Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

cbuffer ConstantBuffer : register(b1)
{
    float4x4 m_color_matrix;
};

struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

float4 rmlui_frag_color_matrix(const PS_Input IN) : SV_TARGET
{
    float4 texColor = g_InputTexture.Sample(g_SamplerLinear, IN.uv);
    float3 transformedColor = mul(m_color_matrix, texColor).rgb;
    return float4(transformedColor, texColor.a);
}
#endif

#if defined(RMLUI_FRAG_BLEND_MASK)
Texture2D g_InputTexture : register(t0);
Texture2D g_MaskTexture : register(t1);
SamplerState g_SamplerLinear : register(s0);

struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

float4 rmlui_frag_blend_mask(const PS_Input IN) : SV_TARGET
{
    float4 texColor = g_InputTexture.Sample(g_SamplerLinear, IN.uv);
    float maskAlpha = g_MaskTexture.Sample(g_SamplerLinear, IN.uv).a;
    return texColor * maskAlpha;
}
#endif

#if defined(RMLUI_VERT_BLUR)
struct VS_Input
{
    float2 position : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

struct PS_INPUT
{
    float4 position : SV_Position;
    float2 uv[BLUR_SIZE] : TEXCOORD;
};

cbuffer SharedConstantBuffer : register(b0)
{
    float4x4 m_transform;
    float2 m_translate;
    float2 m_texelOffset;
    float4 m_weights;
    float2 m_texCoordMin;
    float2 m_texCoordMax;
};

PS_INPUT rmlui_vert_blur(const VS_Input IN)
{
    PS_INPUT result = (PS_INPUT)0;

    for (int i = 0; i < BLUR_SIZE; i++)
    {
        result.uv[i] = IN.uv - float(i - BLUR_NUM_WEIGHTS + 1) * m_texelOffset;
    }
    result.position = float4(IN.position.xy, 1.0, 1.0);

    return result;
}
#endif

#if defined(RMLUI_FRAG_BLUR)
Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

cbuffer SharedConstantBuffer : register(b0)
{
    float4x4 m_transform;
    float2 m_translate;
    float2 m_texelOffset;
    float4 m_weights;
    float2 m_texCoordMin;
    float2 m_texCoordMax;
};

struct PS_Input
{
    float4 position : SV_Position;
    float2 uv[BLUR_SIZE] : TEXCOORD;
};

float4 rmlui_frag_blur(const PS_Input IN) : SV_TARGET
{
    float4 color = float4(0.0, 0.0, 0.0, 0.0);
    for (int i = 0; i < BLUR_SIZE; i++)
    {
        float2 in_region = step(m_texCoordMin, IN.uv[i]) * step(IN.uv[i], m_texCoordMax);
        color += g_InputTexture.Sample(g_SamplerLinear, float2(IN.uv[i].x, 1.0f - IN.uv[i].y)) * in_region.x *
                 in_region.y * m_weights[abs(i - BLUR_NUM_WEIGHTS + 1)];
    }
    return color;
}
#endif

#if defined(RMLUI_FRAG_DROP_SHADOW)
Texture2D g_InputTexture : register(t0);
SamplerState g_SamplerLinear : register(s0);

cbuffer DropShadowBuffer : register(b1)
{
    float2 m_texCoordMin;
    float2 m_texCoordMax;
    float4 m_color;
};

struct PS_Input
{
    float4 position : SV_Position;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
};

float4 rmlui_frag_drop_shadow(const PS_Input IN) : SV_TARGET
{
    float2 in_region = step(m_texCoordMin, IN.uv) * step(IN.uv, m_texCoordMax);
    return g_InputTexture.Sample(g_SamplerLinear, IN.uv).a * in_region.x * in_region.y * m_color;
}
#endif
