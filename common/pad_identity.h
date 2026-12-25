#pragma once
// Names a controller, so that the Gamepad UI and the Controllers plugin mean the
// same one. They are different programs and SDL numbers controllers differently
// in each. Controllers without a serial number go by where they are plugged in,
// or by name on Linux, which numbers them anew each time.
#include <SDL.h>
#include <cstdio>
#include <cstring>
#include <string>

inline std::string padIdentity(SDL_GameController *pad) {
  char model[16];
  std::snprintf(model, sizeof(model), "%04x:%04x", SDL_GameControllerGetVendor(pad), SDL_GameControllerGetProduct(pad));
  const char *tell = SDL_GameControllerGetSerial(pad);
  if (!tell || !*tell) tell = SDL_GameControllerPath(pad);
  if (tell && !std::strncmp(tell, "/dev/", 5)) tell = nullptr;
  if (!tell || !*tell) tell = SDL_GameControllerName(pad);
  return std::string(model) + "/" + (tell ? tell : "");
}
