#pragma once
// What the scaler does to a picture, without a graphics API: which passes to run
// and the numbers its shaders read. plugin.cpp runs it with D3D11, and linux.cpp
// with OpenGL or Vulkan. linux/CMakeLists.txt compiles the shaders for those and
// checks that these structs match them.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
#include "blue_noise.h"
#include "live.h"

enum class Up { Off, Fsr1, Mako, Ls1 };
enum class Dither { Off, Ordered, BlueNoise };

struct Settings {
  Up up = Up::Fsr1;
  Dither dither = Dither::Off;
  int fsr1Sharpness = 20, makoSharpness = 80, ls1Sharpness = 0;
  int deband = 0; // index into the presets below
  bool temporal = false;
  bool dithers() const { return dither != Dither::Off; }

  static Settings read(LiveSettings &live) {
    Settings o;
    const auto percent = [&](const char *key, int fallback) { return std::clamp(live.number(key, fallback), 0, 100); };
    o.up = Up(live.pick("upscaler", {"Off", "FSR1", "MAKO", "LS1"}, int(o.up)));
    o.dither = Dither(live.pick("dithering", {"Off", "Fast", "Balanced"}, int(o.dither)));
    o.deband = live.pick("debanding", {"Off", "Grain only", "Light", "Medium", "Strong"}, 0);
    o.fsr1Sharpness = percent("fsr1_sharpness", o.fsr1Sharpness);
    o.makoSharpness = percent("mako_sharpness", o.makoSharpness);
    o.ls1Sharpness = percent("ls1_sharpness", o.ls1Sharpness);
    o.temporal = live.on("temporal", false);
    return o;
  }
};
// The fork's presets, from debandpresets.h
struct Deband { uint32_t iterations; float threshold, radius, grain; };
constexpr Deband Debands[] = {{0, 0, 0, 0}, {0, 3, 16, 4}, {1, 2, 16, 2}, {1, 3, 16, 4}, {2, 4, 24, 6}};
constexpr float PhaseStep = 0.61803399f; // for temporal dithering

struct Area { int x, y, w, h; }; // of the window that the picture covers
struct Stream {
  uint32_t width, height;
  bool ten, leftChroma; // bits, and where the chroma samples sit
};

// Whether this picture is enlarged, and with what
struct Work {
  bool larger;
  Up up;
  bool nothing; // Tsuki's picture is already right
};
inline Work choose(const Settings &s, const Stream &in, const Area &a, bool hdr, bool ls1Ready) {
  Work c{};
  c.larger = int64_t(a.w) * a.h > int64_t(in.width) * in.height;
  c.up = c.larger && !(s.up == Up::Ls1 && (hdr || !ls1Ready || in.width > 8192 || in.height > 8192)) ? s.up : Up::Off;
  c.nothing = c.up == Up::Off && !s.deband && !s.dithers();
  return c;
}

// The shaders' constants, with their names from there. b0 to b3 are the slots.
struct ConvertConstants { // b0, convert.hlsl
  float chromaToRgb[4], sampleScale, lumaBlack, lumaRange, chromaRange, chromaNeutral, ditherLevels, chromaOffset[2];
  ConvertConstants(const Stream &in, bool hdr, bool full, float levels) {
    const float top = in.ten ? 1023.f : 255.f, unit = in.ten ? 4.f : 1.f; // 8-bit levels in sample values
    const float bt709[4] = {1.5748f, 0.187324f, 0.468124f, 1.8556f}, bt2020[4] = {1.4746f, 0.164553f, 0.571353f, 1.8814f};
    std::copy_n(hdr ? bt2020 : bt709, 4, chromaToRgb);
    sampleScale = in.ten ? 65535.f / 1023 : 1;
    lumaBlack = full ? 0 : 16 * unit / top;
    lumaRange = full ? 1 : 219 * unit / top;
    chromaRange = full ? 1 : 224 * unit / top;
    chromaNeutral = 128 * unit / top;
    ditherLevels = levels;
    chromaOffset[0] = in.leftChroma ? .5f / float(in.width) : 0;
    chromaOffset[1] = 0;
  }
};
struct DitherConstants { float ditherPhase; }; // b1, d3d11_dither.hlsli
struct DebandConstants { // b3, d3d11_deband.hlsli
  float debandNeutral[3]; uint32_t debandIterations;
  float debandLumaMax[2], debandRadius, debandThreshold, debandGrain;
  uint32_t debandFrameIndex;
  DebandConstants(const Settings &s, const ConvertConstants &c, bool hdr, uint32_t frame) {
    const Deband &b = Debands[s.deband];
    debandNeutral[0] = c.lumaBlack; debandNeutral[1] = debandNeutral[2] = c.chromaNeutral;
    debandIterations = b.iterations;
    debandLumaMax[0] = debandLumaMax[1] = 1;
    debandRadius = b.radius; debandThreshold = b.threshold / 1000; debandGrain = b.grain / 1000 / (hdr ? 10000.f / 203 : 1);
    debandFrameIndex = frame;
  }
};
struct Fsr1Constants { // b2 from here on, d3d11_fsr1_pixel.hlsl
  float easuCon0[4], easuCon1[4], easuCon2[4], easuCon3[4], rcasCon[4];
  int32_t dstOffset[2];
  float ditherLevels;
  Fsr1Constants(const Stream &in, const Area &a, int sharpness, float levels)
      : easuCon0{float(in.width) / float(a.w), float(in.height) / float(a.h), .5f * float(in.width) / float(a.w) - .5f, .5f * float(in.height) / float(a.h) - .5f},
        easuCon1{1 / float(in.width), 1 / float(in.height), 1 / float(in.width), -1 / float(in.height)},
        easuCon2{-1 / float(in.width), 2 / float(in.height), 1 / float(in.width), 2 / float(in.height)},
        easuCon3{0, 4 / float(in.height), 0, 0}, rcasCon{std::exp2(-(100 - float(sharpness)) / 50.f), 0, 0, 0}, dstOffset{a.x, a.y}, ditherLevels(levels) {}
};
struct MakoConstants { // d3d11_mako_scaler_pixel.hlsl
  float sizes[4], sharpness, ditherLevels;
  int32_t dstOffset[2];
  MakoConstants(const Stream &in, const Area &a, int percent, float levels)
      : sizes{float(in.width), float(in.height), float(a.w), float(a.h)}, sharpness(float(percent) / 100.f), ditherLevels(levels), dstOffset{a.x, a.y} {}
};
struct CopyConstants { int32_t dstOffset[2]; float ditherLevels; }; // d3d11_upscale_copy_pixel.hlsl
// The dithering patterns: 64x64 blue noise, and an 8x8 ordered one
inline std::vector<float> blueNoisePattern() {
  std::vector<float> noise(4096);
  for (size_t i = 0; i < noise.size(); ++i) noise[i] = (float(BlueNoise[i]) + .5f) / 4096;
  return noise;
}
inline std::vector<float> orderedPattern() {
  std::vector<float> ordered(64);
  for (int i = 0; i < 64; ++i) {
    const int x = i % 8, y = i / 8;
    int v = 0;
    for (int k = 0; k < 3; ++k) v |= (((x ^ y) >> k & 1) << (5 - 2 * k)) | ((y >> k & 1) << (4 - 2 * k));
    ordered[size_t(i)] = (float(v) + .5f) / 64;
  }
  return ordered;
}
