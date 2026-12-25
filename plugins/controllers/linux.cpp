// The controller half for Linux, in place of Tsuki's controller input. That is
// the only way in there, and it means going by Tsuki's name and without settings:
// one player each, in the order of the Gamepad UI's Controllers page. The Steam
// Controller (2026) is left to Steam, which is always running on SteamOS.
#define SDL_MAIN_HANDLED
#include "source.h"

extern "C" M7_MEDIA_EXPORT const M7MediaV1 *m7_get_provider_v1(const char *contract) {
  return std::strcmp(contract, "controller-source/1") ? nullptr : &source("core.sdl-gamepad")->controller.base;
}
