// The scaler's passes with OpenGL, for 8-bit streams. OpenGL counts rows from the
// bottom. Here the first row is the top one everywhere, and the finished picture is
// turned over when it is copied to Tsuki's.
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
extern "C" void (*glXGetProcAddressARB(const GLubyte *))(); // GL/glx.h needs X11
#include <cstdio>
#include <cstring>
#include <vector>
#include "gpu.h"

namespace {
struct Format { GLenum inside, layout, type; };
Format formatOf(Kind k) {
  switch (k) {
    case Kind::R8: return {GL_R8, GL_RED, GL_UNSIGNED_BYTE};
    case Kind::R16: return {GL_R16, GL_RED, GL_UNSIGNED_SHORT};
    case Kind::R32F: return {GL_R32F, GL_RED, GL_FLOAT};
    case Kind::RG32F: return {GL_RG32F, GL_RG, GL_FLOAT};
    case Kind::RGBA16: return {GL_RGBA16, GL_RGBA, GL_UNSIGNED_SHORT};
    case Kind::RGBA16F: return {GL_RGBA16F, GL_RGBA, GL_FLOAT};
    case Kind::RGBA8: return {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE};
    case Kind::R8S: return {GL_R8_SNORM, GL_RED, GL_BYTE};
    default: return {GL_RGBA32F, GL_RGBA, GL_FLOAT};
  }
}

struct OpenGl final : Gpu {
  struct Image { GLuint texture = 0, framebuffer = 0; int width = 0, height = 0; GLenum format = 0; } images[Pictures + 1];
  std::vector<uint8_t> frames[KeptFrames];
  GLuint programs[Programs]{}, stages[4]{}, array = 0, buffers[Slots]{};
  GLuint target = 0;
  int width = 0, height = 0;

  ~OpenGl() override {
    for (Image &i : images) drop(i);
    for (GLuint p : programs) if (p) glDeleteProgram(p);
    for (GLuint p : stages) if (p) glDeleteProgram(p);
    if (array) glDeleteVertexArrays(1, &array);
    if (buffers[0]) glDeleteBuffers(Slots, buffers);
  }
  static void drop(Image &i) {
    if (i.framebuffer) glDeleteFramebuffers(1, &i.framebuffer);
    if (i.texture) glDeleteTextures(1, &i.texture);
    i = {};
  }
  uint8_t *memory(size_t frame, size_t bytes) override { frames[frame].resize(bytes); return frames[frame].data(); }
  int bits() const override { return 8; }

  bool start(const M7DrawFrameV1 &f) override {
    target = GLuint(reinterpret_cast<uintptr_t>(f.target)); width = int(f.width); height = int(f.height);
    if (!array) { glGenVertexArrays(1, &array); glGenBuffers(Slots, buffers); }
    glBindVertexArray(array);
    for (GLuint i = 0; i < Slots; ++i) glBindBufferBase(GL_UNIFORM_BUFFER, 16 + i, buffers[i]);
    return make(images[Screen], width, height, {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}, nullptr);
  }
  // Tsuki resets the first three texture units and the rest of what it documents.
  void finish() override {
    for (GLuint i = 0; i < Slots; ++i) glBindBufferBase(GL_UNIFORM_BUFFER, 16 + i, 0);
    for (GLenum i = 5; i-- > 0;) { glActiveTexture(GL_TEXTURE0 + i); glBindTexture(GL_TEXTURE_2D, 0); }
    glBindFramebuffer(GL_FRAMEBUFFER, target);
  }

  bool make(Image &i, int w, int h, const Format &f, const void *pixels) {
    if (i.texture && i.width == w && i.height == h && i.format == f.inside) return true;
    drop(i);
    glActiveTexture(GL_TEXTURE0);
    glGenTextures(1, &i.texture);
    glBindTexture(GL_TEXTURE_2D, i.texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GLint(f.inside), w, h, 0, f.layout, f.type, pixels);
    for (GLenum side : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, side, GL_LINEAR);
    for (GLenum side : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTexParameteri(GL_TEXTURE_2D, side, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
    i.width = w; i.height = h; i.format = f.inside;
    return true;
  }
  bool size(Picture p, int w, int h, Kind k, const void *pixels) override { return make(images[p], w, h, formatOf(k), pixels); }
  bool planes(size_t frame, const PlaneSize (&sizes)[3], bool ten) override {
    const Format f = formatOf(ten ? Kind::R16 : Kind::R8);
    const uint8_t *from = frames[frame].data();
    for (int i = 0; i < 3; ++i) {
      const auto [w, h] = sizes[i];
      make(images[PlaneY + i], w, h, f, nullptr);
      glActiveTexture(GL_TEXTURE0);
      glBindTexture(GL_TEXTURE_2D, images[PlaneY + i].texture);
      glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
      glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, f.layout, f.type, from);
      from += size_t(w) * size_t(h) * (ten ? 2 : 1);
    }
    return true;
  }
  void constants(int slot, const void *data, size_t bytes) override {
    uint8_t all[128] = {}; // the shaders' blocks can end in padding
    std::memcpy(all, data, std::min(bytes, sizeof(all)));
    glBindBuffer(GL_UNIFORM_BUFFER, buffers[slot]);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(all), all, GL_STREAM_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);
  }

  static_assert(LS1_GL_CONSTANTS == 16 + Slots - 1);
  bool ls1(const Ls1Code &code) override {
    const auto specialize = reinterpret_cast<PFNGLSPECIALIZESHADERPROC>(glXGetProcAddressARB(reinterpret_cast<const GLubyte *>("glSpecializeShaderARB")));
    GLint count = 0;
    bool able = false;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) able |= !std::strcmp(reinterpret_cast<const char *>(glGetStringi(GL_EXTENSIONS, GLuint(i))), "GL_ARB_gl_spirv");
    GLint major = 0, minor = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major); glGetIntegerv(GL_MINOR_VERSION, &minor);
    if (!able || !specialize || major * 10 + minor < 43) { std::fprintf(stderr, "[scaler] this graphics driver can't run LS1\n"); return false; }
    for (int i = 0; i < 4; ++i) {
      if (stages[i]) glDeleteProgram(stages[i]);
      stages[i] = 0;
      const GLuint s = glCreateShader(GL_COMPUTE_SHADER);
      glShaderBinary(1, &s, GL_SHADER_BINARY_FORMAT_SPIR_V, code.stages[i].data(), GLsizei(code.stages[i].size() * 4));
      specialize(s, "main", 0, nullptr, nullptr);
      stages[i] = link({s});
      if (!stages[i]) return false;
    }
    return true;
  }
  bool stage(int which, Picture to, int w, int h, std::initializer_list<Picture> from) override {
    glUseProgram(stages[which]);
    GLenum unit = GL_TEXTURE0 + LS1_GL_INPUT;
    for (Picture i : from) { glActiveTexture(unit++); glBindTexture(GL_TEXTURE_2D, images[i].texture); }
    glBindImageTexture(LS1_GL_OUTPUT, images[to].texture, 0, GL_FALSE, 0, GL_WRITE_ONLY, images[to].format);
    glDispatchCompute(GLuint(w + 15) / 16, GLuint(h + 15) / 16, 1);
    glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
    glBindImageTexture(LS1_GL_OUTPUT, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_R8);
    glUseProgram(0); // or Mesa keeps the last one after it is deleted
    return true;
  }

  // Leaves the shaders to the program
  static GLuint link(std::initializer_list<GLuint> shaders) {
    const GLuint made = glCreateProgram();
    for (GLuint s : shaders) glAttachShader(made, s);
    glLinkProgram(made);
    for (GLuint s : shaders) { glDetachShader(made, s); glDeleteShader(s); }
    GLint ok = 0;
    glGetProgramiv(made, GL_LINK_STATUS, &ok);
    if (ok) return made;
    char why[512] = "";
    glGetProgramInfoLog(made, sizeof(why), nullptr, why);
    std::fprintf(stderr, "[scaler] OpenGL could not link a shader: %s\n", why);
    glDeleteProgram(made);
    return 0;
  }
  static GLuint compile(GLenum kind, const char *text) {
    const GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &text, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (ok) return s;
    char why[512] = "";
    glGetShaderInfoLog(s, sizeof(why), nullptr, why);
    std::fprintf(stderr, "[scaler] OpenGL refused a shader: %s\n", why);
    glDeleteShader(s);
    return 0;
  }
  bool use(Program p) {
    if (!programs[p]) {
      const GLuint vertex = compile(GL_VERTEX_SHADER, Codes[P_vertex].glsl), pixel = compile(GL_FRAGMENT_SHADER, Codes[p].glsl);
      programs[p] = link({vertex, pixel});
      if (!programs[p]) return false;
    }
    glUseProgram(programs[p]);
    return true;
  }
  bool pass(Program p, Picture to, const Area &a, std::initializer_list<Picture> from) override {
    Image &out = images[to];
    if (!out.framebuffer) {
      glGenFramebuffers(1, &out.framebuffer);
      glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out.framebuffer);
      glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, out.texture, 0);
      if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    }
    if (!use(p)) return false;
    GLenum unit = GL_TEXTURE0;
    for (Picture i : from) { glActiveTexture(unit++); glBindTexture(GL_TEXTURE_2D, images[i].texture); }
    if (patterns) {
      glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, images[pattern].texture);
      glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, images[BlueNoisePicture].texture);
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, out.framebuffer);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport(a.x, a.y, a.w, a.h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (to != Screen) return true;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, out.framebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
    glBlitFramebuffer(0, 0, width, height, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    return true;
  }
};
}

std::unique_ptr<Gpu> openGl() {
  GLint major = 0, minor = 0;
  glGetIntegerv(GL_MAJOR_VERSION, &major); glGetIntegerv(GL_MINOR_VERSION, &minor);
  if (major * 10 + minor < 42) { std::fprintf(stderr, "[scaler] needs OpenGL 4.2, and this is %d.%d\n", major, minor); return nullptr; }
  return std::make_unique<OpenGl>();
}
