// Stream-resolution YUV planes -> RGB, using the fork's own deband and dither code.
Texture2D<float> planeY : register(t0);
Texture2D<float> planeU : register(t1);
Texture2D<float> planeV : register(t2);
SamplerState theSampler : register(s0);
cbuffer C : register(b0) { float scale; float yBlack; float yRange; float cRange; float ditherLevels; float neutral; float2 pad; };
#include "../../moonlight-qt-cui/app/shaders/d3d11_dither.hlsli"
#include "../../moonlight-qt-cui/app/shaders/d3d11_deband.hlsli"
#define FY(p) (planeY.SampleLevel(theSampler, p, 0) * scale)
#define FC(p) (float2(planeU.SampleLevel(theSampler, p, 0), planeV.SampleLevel(theSampler, p, 0)) * scale)
#ifdef DEBAND_INPUT
DEFINE_DEBAND(dY, float, FY, DEBAND_RAND_TO_FLOAT)
DEFINE_DEBAND(dC, float2, FC, DEBAND_RAND_TO_FLOAT2)
#endif
float4 main(float4 pos : SV_POSITION, float2 tex : TEXCOORD0) : SV_TARGET {
#ifdef DEBAND_INPUT
  float2 ys, cs; planeY.GetDimensions(ys.x, ys.y); planeU.GetDimensions(cs.x, cs.y);
  uint3 rng = debandSeed(pos.xy);
  float y = dY(tex, 1 / ys, debandNeutral.x, rng); float2 c = dC(tex, 1 / cs, debandNeutral.yz, rng);
#else
  float y = FY(tex); float2 c = FC(tex);
#endif
  y = (y - yBlack) / yRange; c = (c - neutral) / cRange;
  float3 rgb = saturate(float3(y + 1.5748 * c.y, y - 0.187324 * c.x - 0.468124 * c.y, y + 1.8556 * c.x));
  rgb = rgb < 1e-5 ? 0 : rgb > 1 - 1e-5 ? 1 : rgb; // float rounding must not turn exact black or white into grain
#ifdef DITHER_OUTPUT
  return float4(orderedDither(min16float3(rgb), pos.xy, ditherLevels), 1);
#else
  return float4(rgb, 1);
#endif
}
