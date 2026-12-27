// Turns the decoded planes into RGB, with the fork's debanding and dithering.
Texture2D<float> planeY : register(t0);
Texture2D<float> planeU : register(t1);
Texture2D<float> planeV : register(t2);
SamplerState linearClamp : register(s0);

cbuffer CONVERT_CONST_BUF : register(b0)
{
    // red from V, green from U and V, blue from U
    float4 chromaToRgb;
    // From a texture read to a sample value from 0 to 1
    float sampleScale;
    float lumaBlack;
    float lumaRange;
    float chromaRange;
    float chromaNeutral;
    float ditherLevels;
    // Where the chroma samples sit, as an offset in picture coordinates
    float2 chromaOffset;
};

#include "fork/shaders/d3d11_dither.hlsli"
#include "fork/shaders/d3d11_deband.hlsli"

#define FETCH_LUMA(p) (planeY.SampleLevel(linearClamp, p, 0) * sampleScale)
#define FETCH_CHROMA(p) (float2(planeU.SampleLevel(linearClamp, p, 0), planeV.SampleLevel(linearClamp, p, 0)) * sampleScale)
#ifdef DEBAND_INPUT
DEFINE_DEBAND(debandLuma, float, FETCH_LUMA, DEBAND_RAND_TO_FLOAT)
DEFINE_DEBAND(debandChroma, float2, FETCH_CHROMA, DEBAND_RAND_TO_FLOAT2)
#endif

float4 main(float4 pos : SV_POSITION, float2 tex : TEXCOORD0) : SV_TARGET
{
#ifdef DEBAND_INPUT
    float2 lumaSize, chromaSize;
    planeY.GetDimensions(lumaSize.x, lumaSize.y);
    planeU.GetDimensions(chromaSize.x, chromaSize.y);
    uint3 rng = debandSeed(pos.xy);
    float y = debandLuma(tex, 1.0f / lumaSize, debandNeutral.x, rng);
    float2 c = debandChroma(tex + chromaOffset, 1.0f / chromaSize, debandNeutral.yz, rng);
#else
    float y = FETCH_LUMA(tex);
    float2 c = FETCH_CHROMA(tex + chromaOffset);
#endif
    y = (y - lumaBlack) / lumaRange;
    c = (c - chromaNeutral) / chromaRange;
    float3 rgb = saturate(y + float3(chromaToRgb.x * c.y, -chromaToRgb.y * c.x - chromaToRgb.z * c.y, chromaToRgb.w * c.x));
    // Rounding must not turn exact black or white into something dithering applies to
    rgb = rgb < 1e-5f ? 0.0f : rgb > 1.0f - 1e-5f ? 1.0f : rgb;
#ifdef DITHER_OUTPUT
    return float4(orderedDither(min16float3(rgb), pos.xy, ditherLevels), 1.0f);
#else
    return float4(rgb, 1.0f);
#endif
}
