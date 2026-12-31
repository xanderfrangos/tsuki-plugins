// The finished plugin, asked the way Tsuki does
#define SDL_MAIN_HANDLED
#include <SDL.h>
#include "check.h"
#include "draw_provider.h"

int main() {
  void *dll = SDL_LoadObject(PLUGIN);
  const auto get = dll ? reinterpret_cast<const StreamingMediaV1 *(*)()>(SDL_LoadFunction(dll, "streaming_get_media_v1")) : nullptr;
  const auto set = dll ? reinterpret_cast<StreamingApplySettingV1>(SDL_LoadFunction(dll, "streaming_apply_setting_v1")) : nullptr;
  check(get && set, "the plugin loads");
  if (!get || !set) return finish("picture effects");
  const auto *table = reinterpret_cast<const StreamingDrawPlanV1 *>(get());
  check(table->draw.base.capabilities == STREAMING_DRAW_PLAN && table->draw.base.size == sizeof *table && !table->draw.effect && !table->draw.layer && !table->draw.viewport, "only makes a plan");
  const StreamingSettingV1 settings[] = {{"sharp", "true"}, {"debanding", "Medium"}, {"dithering", "something new"}, {nullptr, nullptr}};
  StreamingDrawOpenV1 info{};
  info.base.size = sizeof info; info.base.settings = settings; info.backend = STREAMING_DRAW_OPENGL;
  check(!table->draw.base.open(&info.base), "not where it would have to draw");
  info.backend = STREAMING_DRAW_PLANNING;
  void *p = table->draw.base.open(&info.base);
  check(p, "opens");
  if (!p) return finish("picture effects");
  auto is = [&](uint32_t scale, uint32_t deband, uint32_t dither) {
    StreamingEffectPlanV1 plan{}; plan.size = sizeof plan;
    return table->plan(p, &plan) == 0 && plan.scale == scale && plan.deband == deband && plan.dither == dither;
  };
  check(is(STREAMING_SCALE_SHARP_BILINEAR, 4, 0), "the settings, and nothing for one it doesn't know");
  check(set(p, "dithering", "Normal") == 1 && set(p, "sharp", "false") == 1 && set(p, "debanding", "Strong") == 1 && is(STREAMING_SCALE_LINEAR, 8, 2), "they can change during a stream");
  check(!set(p, "dithering", "Loud") && !set(p, "colour", "red") && !set(p, "sharp", nullptr) && is(STREAMING_SCALE_LINEAR, 8, 2), "but only to what there is");
  table->draw.base.close(p);
  return finish("picture effects");
}
