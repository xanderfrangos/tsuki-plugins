// The controller half alone, in place of Tsuki's controller input on Linux. It goes
// by Tsuki's name and has no settings. See TSUKI_REPLACEMENTS in the top CMakeLists.txt.
#define SDL_MAIN_HANDLED
#include "source.h"

extern "C" STREAMING_MEDIA_EXPORT const StreamingMediaV1 *streaming_get_provider_v1(const char *contract) {
  return std::strcmp(contract, "controller-source/1") ? nullptr : &source("core.sdl-gamepad")->controller.base;
}
