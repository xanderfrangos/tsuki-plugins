// The scaler's numbers without a graphics card, and whether its constants are laid
// out the way the shaders read them. The files are what glslangValidator says about
// each compiled shader, see linux/CMakeLists.txt.
//   scaler-recipe-test <shader>.txt...
#include <cstddef>
#include <fstream>
#include <map>
#include <string>
#include "check.h"
#include "recipe.h"

LiveSettings live{"test"};

struct Member { const char *name; size_t at; };
#define AT(type, name) {#name, offsetof(type, name)}
static const struct { const char *block; size_t size; std::vector<Member> members; } Blocks[] = {
  {"CONVERT_CONST_BUF", sizeof(ConvertConstants), {AT(ConvertConstants, chromaToRgb), AT(ConvertConstants, sampleScale), AT(ConvertConstants, lumaBlack), AT(ConvertConstants, lumaRange),
    AT(ConvertConstants, chromaRange), AT(ConvertConstants, chromaNeutral), AT(ConvertConstants, ditherLevels), AT(ConvertConstants, chromaOffset)}},
  {"DITHER_FRAME_CONST_BUF", sizeof(DitherConstants), {AT(DitherConstants, ditherPhase), AT(DitherConstants, grainHigh), AT(DitherConstants, grainLow), AT(DitherConstants, grainLowBelow),
    AT(DitherConstants, grainPq), AT(DitherConstants, grainPeakScale), AT(DitherConstants, grainPanelMax)}},
  {"DEBAND_CONST_BUF", sizeof(DebandConstants), {AT(DebandConstants, debandNeutral), AT(DebandConstants, debandIterations), AT(DebandConstants, debandLumaMax), AT(DebandConstants, debandRadius),
    AT(DebandConstants, debandThreshold), AT(DebandConstants, debandGrain), AT(DebandConstants, debandFrameIndex)}},
  {"FSR_CONST_BUF", sizeof(Fsr1Constants), {AT(Fsr1Constants, easuCon0), AT(Fsr1Constants, easuCon1), AT(Fsr1Constants, easuCon2), AT(Fsr1Constants, easuCon3), AT(Fsr1Constants, rcasCon),
    AT(Fsr1Constants, dstOffset), AT(Fsr1Constants, ditherLevels)}},
  {"MAKO_CONST_BUF", sizeof(MakoConstants), {AT(MakoConstants, sizes), AT(MakoConstants, sharpness), AT(MakoConstants, ditherLevels), AT(MakoConstants, dstOffset)}},
  {"COPY_CONST_BUF", sizeof(CopyConstants), {AT(CopyConstants, dstOffset), AT(CopyConstants, ditherLevels)}},
  {"DOWNSCALE_CONST_BUF", sizeof(DownscaleConstants), {AT(DownscaleConstants, destinationOffset), AT(DownscaleConstants, vertical), AT(DownscaleConstants, transfer),
    AT(DownscaleConstants, ditherLevels), AT(DownscaleConstants, taps)}},
};

// Lines such as "lumaBlack: offset 20, type 1406, size 1, index 2, binding -1, stages 16"
static void layout(const char *file) {
  std::ifstream in(file);
  struct Entry { int offset, size, index; };
  std::map<std::string, Entry> all;
  for (std::string line; std::getline(in, line);) {
    const size_t colon = line.find(": offset ");
    Entry e{};
    if (colon != std::string::npos && std::sscanf(line.c_str() + colon, ": offset %d, type %*x, size %d, index %d", &e.offset, &e.size, &e.index) == 3) all[line.substr(0, colon)] = e;
  }
  int blocks = 0, found = 0;
  for (const auto &b : Blocks) {
    const auto block = all.find(b.block);
    if (block == all.end()) continue;
    ++blocks;
    check(b.size <= size_t(block->second.size), b.block);
    for (const Member &m : b.members) { // the ones this shader uses
      const auto at = all.find(m.name);
      if (at == all.end() || at->second.index != block->second.index || at->second.offset < 0) continue;
      ++found;
      if (size_t(at->second.offset) != m.at) std::printf("%s: %s is at %d, not %d\n", file, m.name, at->second.offset, int(m.at));
      check(size_t(at->second.offset) == m.at, "a constant is where the shader reads it");
    }
  }
  check(!all.empty() && (std::string(file).find("vertex") != std::string::npos || (blocks && found)), file);
}

static bool about(double a, double b) { return std::fabs(a - b) < 1e-4; }
static void numbers() {
  const Stream small{1280, 720, true, true}, large{3840, 2160, false, false};
  const Area screen{0, 0, 1920, 1080};
  Settings s;
  Work w = choose(s, small, screen, false, false);
  check(w.larger && !w.smaller && w.up == Up::Fsr1 && w.down == Down::Off && !w.nothing, "enlarges");
  w = choose(s, large, screen, false, false);
  check(w.smaller && w.up == Up::Off && w.nothing, "leaves shrinking to Tsuki by default");
  s.down = Down::Lanczos;
  check(choose(s, large, screen, false, false).down == Down::Lanczos, "or not");
  check(choose(s, {1920, 1080, false, true}, screen, false, false).nothing, "nothing to do at the same size");
  s.deband = 2;
  check(!choose(s, {1920, 1080, false, true}, screen, false, false).nothing, "except for effects");
  s.up = Up::Ls1;
  check(choose(s, small, screen, false, true).up == Up::Ls1 && choose(s, small, screen, true, true).up == Up::Off && choose(s, small, screen, false, false).up == Up::Off, "LS1 only for SDR, and if it is there");

  const ConvertConstants c(small, false, false, 1023);
  check(about(c.lumaBlack, 64 / 1023.) && about(c.lumaRange, 876 / 1023.) && about(c.chromaRange, 896 / 1023.) && about(c.chromaNeutral, 512 / 1023.) && about(c.sampleScale, 65535 / 1023.), "10-bit video range");
  const ConvertConstants full(large, true, true, 255);
  check(full.lumaBlack == 0 && full.lumaRange == 1 && about(full.chromaToRgb[0], 1.4746) && full.chromaOffset[0] == 0, "full range and BT.2020");
  const Fsr1Constants f(small, screen, 100, 1023);
  check(about(f.easuCon0[0], 2 / 3.) && about(f.easuCon0[2], -1 / 6.) && about(f.rcasCon[0], 1) && about(Fsr1Constants(small, screen, 0, 1023).rcasCon[0], .25), "FSR1");

  for (const Down filter : {Down::Bicubic, Down::Mitchell, Down::Lanczos}) for (const int out : {1920, 1283, 3840}) {
    const int taps = tapsFor(filter, 3840, out);
    const auto all = weights(filter, 3840, out);
    bool whole = all.size() == size_t(taps) * size_t(out) * 2, inside = true, even = true;
    for (int o = 0; whole && o < out; ++o) {
      double sum = 0, centre = 0;
      for (int t = 0; t < taps; ++t) {
        const float *one = &all[(size_t(o) * size_t(taps) + size_t(t)) * 2];
        sum += one[0]; centre += double(one[0]) * one[1];
        inside &= one[1] >= 0 && one[1] < 3840;
      }
      whole = std::fabs(sum - 1) < 1e-5;
      if (o > 20 && o < out - 20) even &= std::fabs(centre - ((o + .5) * 3840 / out - .5)) < 0.05;
    }
    check(whole && inside && even, "weights add up to one, around the right pixel");
  }
  std::vector<int> seen(64);
  for (const float v : orderedPattern()) ++seen[size_t(v * 64)];
  check(std::count(seen.begin(), seen.end(), 1) == 64, "every step of the ordered pattern once");
}

int main(int count, char **v) {
  numbers();
  for (int i = 1; i < count; ++i) layout(v[i]);
  return finish("scaler recipe");
}
