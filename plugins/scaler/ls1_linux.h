#pragma once
// LS1 comes from the user's Lossless Scaling, as in ls1.h. Its shaders are read from
// the installed Lossless.dll and translated in memory when a stream needs them, and
// never copied or stored. The translator is vkd3d-shader, from Steam's Linux runtime.
#include <cstdint>
#include <vector>

struct Ls1Code { std::vector<uint32_t> stages[4]; }; // SPIR-V
// Where the shaders find things
constexpr uint32_t LS1_CONSTANTS = 0, LS1_SAMPLER = 16, LS1_INPUT = 32, LS1_OUTPUT = 48; // Vulkan
constexpr uint32_t LS1_GL_CONSTANTS = 20, LS1_GL_INPUT = 0, LS1_GL_OUTPUT = 0; // OpenGL, with a sampler in every texture
bool ls1Installed();
bool ls1Load(int variant, bool openGl, Ls1Code &); // variant: sharpness from 0 to 4
