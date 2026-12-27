#pragma once
// What the scaler needs from a graphics API on Linux. opengl.cpp and vulkan.cpp
// each have one. linux.cpp decides what to draw with it.
#include <initializer_list>
#include <memory>
#include "draw_provider.h"
#include "ls1_linux.h"
#include "recipe.h"
#include "shaders_linux.h"

// Every picture has its top row first
enum Picture { PlaneY, PlaneU, PlaneV, BlueNoisePicture, OrderedPicture, Rgb, Middle, Across, Along, First, Second, Feature, Result, Pictures, Screen = Pictures };
enum class Kind { R8, R16, R32F, RG32F, RGBA16, RGBA16F, RGBA32F, RGBA8, R8S };
enum { Slots = 5 }; // of constants: the shaders' b0 to b3, and LS1's
struct PlaneSize { int width, height; };
constexpr size_t KeptFrames = 8;

struct Gpu {
  virtual ~Gpu() = default;
  // Memory for a decoded frame, or nullptr while the graphics card still reads it.
  // Only this can be called outside of start and finish.
  virtual uint8_t *memory(size_t frame, size_t bytes) = 0;
  virtual bool start(const M7DrawFrameV1 &) = 0;
  virtual void finish() = 0;
  virtual int bits() const = 0; // per colour, of the screen's surface. Known after start
  // Makes a picture, unless it is there with this size already. pixels fill a new one.
  virtual bool size(Picture, int width, int height, Kind, const void *pixels = nullptr) = 0;
  virtual bool planes(size_t frame, const PlaneSize (&)[3], bool ten) = 0;
  // For the next pass or stage
  virtual void constants(int slot, const void *, size_t bytes) = 0;
  // Fills an area of a picture and makes the rest black
  virtual bool pass(Program, Picture to, const Area &, std::initializer_list<Picture> from) = 0;
  // LS1's shaders, which can be other ones later. False if this graphics card can't run them.
  virtual bool ls1(const Ls1Code &) = 0;
  // Runs one, over an area of this size
  virtual bool stage(int, Picture to, int width, int height, std::initializer_list<Picture> from) = 0;
  // The dithering patterns, for the passes after this
  Picture pattern = BlueNoisePicture;
  bool patterns = false;
};
std::unique_ptr<Gpu> openGl();
std::unique_ptr<Gpu> openVulkan(const M7DrawOpenV1 &);
