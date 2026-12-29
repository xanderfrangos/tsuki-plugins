// overlay.h for Linux. Tsuki shows 8-bit streams with OpenGL, and PyroWave, 10-bit
// and 4:4:4 with Vulkan. Both lend an RGBA surface the size of the window. The
// image is only cleared and copied onto it, so neither needs a shader.
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <GL/glext.h>
#include <dlfcn.h>
#include <algorithm>
#include <memory>
#include "draw_vulkan.h"
#include "overlay.h"

namespace {
struct Part { int x, y, left, top, width, height; }; // in the window, and in the image
// What fits in the window
Part within(const StreamingDrawFrameV1 &f, int x, int y, int width, int height) {
  Part p{std::max(x, 0), std::max(y, 0), std::max(-x, 0), std::max(-y, 0), 0, 0};
  p.width = std::min(int(f.width) - p.x, width - p.left); p.height = std::min(int(f.height) - p.y, height - p.top);
  return p;
}
}

struct Overlay {
  int width = 0, height = 0;
  virtual ~Overlay() = default;
  virtual bool upload(const StreamingDrawFrameV1 &, const uint32_t *pixels, int w, int h) = 0;
  virtual void draw(const StreamingDrawFrameV1 &, int x, int y, float black) = 0;
};

namespace {
// Tsuki resets the state it documents after every plugin. The read framebuffer is
// the only other thing this touches.
struct OpenGl final : Overlay {
  GLuint texture = 0, framebuffer = 0;
  ~OpenGl() override { drop(); }
  void drop() {
    if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
    if (texture) glDeleteTextures(1, &texture);
    texture = framebuffer = 0; width = height = 0;
  }
  bool upload(const StreamingDrawFrameV1 &f, const uint32_t *pixels, int w, int h) override {
    if (w != width || h != height) {
      drop();
      glGenTextures(1, &texture);
      glBindTexture(GL_TEXTURE_2D, texture);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
      glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, nullptr);
      glGenFramebuffers(1, &framebuffer);
      glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
      glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
      const bool ok = glCheckFramebufferStatus(GL_READ_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
      glBindFramebuffer(GL_READ_FRAMEBUFFER, target(f));
      if (!ok) { drop(); return false; }
      width = w; height = h;
    }
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
  }
  void draw(const StreamingDrawFrameV1 &f, int x, int y, float black) override {
    const float under[4] = {0, 0, 0, black};
    glClearBufferfv(GL_COLOR, 0, under);
    const Part p = within(f, x, y, width, height);
    if (!framebuffer || p.width <= 0 || p.height <= 0) return;
    const int top = int(f.height) - p.y; // rows count from the bottom there, and from the top in our image
    glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer);
    glBlitFramebuffer(p.left, p.top, p.left + p.width, p.top + p.height, p.x, top, p.x + p.width, top - p.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, target(f));
  }
  static GLuint target(const StreamingDrawFrameV1 &f) { return GLuint(reinterpret_cast<uintptr_t>(f.target)); }
};

// Only records commands. Tsuki submits them, and says with the slot which of our
// buffers the graphics card is done with.
struct Vulkan final : Overlay {
  struct Slot { VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; void *mapped = nullptr; VkDeviceSize size = 0; } slots[STREAMING_VULKAN_DRAW_SLOTS];
  VkDevice device = VK_NULL_HANDLE;
  VkPhysicalDeviceMemoryProperties memory{};
  bool ready = false; // the image is in this frame's slot
#define COMMANDS(X) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) X(vkBindBufferMemory) \
  X(vkMapMemory) X(vkCmdClearColorImage) X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage)
#define X(name) PFN_##name name = nullptr;
  COMMANDS(X)
#undef X
  bool open(const StreamingVulkanDeviceV1 *lent) {
    if (!lent || lent->size < sizeof(*lent)) return false;
    device = lent->device;
#define X(name) if (!(name = reinterpret_cast<PFN_##name>(lent->get_proc(device, #name)))) return false;
    COMMANDS(X)
#undef X
    // Tsuki only lends the device's commands. This is one of the loader's, which it has open.
    void *loader = dlopen("libvulkan.so.1", RTLD_NOW);
    const auto ask = loader ? reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(dlsym(loader, "vkGetPhysicalDeviceMemoryProperties")) : nullptr;
    if (ask) ask(lent->physical, &memory);
    if (loader) dlclose(loader);
    return ask;
  }
  ~Vulkan() override { for (Slot &s : slots) drop(s); }
  void drop(Slot &s) {
    if (s.buffer) vkDestroyBuffer(device, s.buffer, nullptr);
    if (s.memory) vkFreeMemory(device, s.memory, nullptr); // which also unmaps it
    s = {};
  }
  bool make(Slot &s, VkDeviceSize size) {
    drop(s);
    VkBufferCreateInfo b{}; b.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; b.size = size; b.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    if (vkCreateBuffer(device, &b, nullptr, &s.buffer)) { s = {}; return false; }
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(device, s.buffer, &needs);
    constexpr VkMemoryPropertyFlags WRITABLE = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    uint32_t type = 0;
    while (type < memory.memoryTypeCount && !(needs.memoryTypeBits >> type & 1 && (memory.memoryTypes[type].propertyFlags & WRITABLE) == WRITABLE)) ++type;
    VkMemoryAllocateInfo a{}; a.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; a.allocationSize = needs.size; a.memoryTypeIndex = type;
    if (type == memory.memoryTypeCount || vkAllocateMemory(device, &a, nullptr, &s.memory)) { s.memory = VK_NULL_HANDLE; drop(s); return false; }
    if (vkBindBufferMemory(device, s.buffer, s.memory, 0) || vkMapMemory(device, s.memory, 0, VK_WHOLE_SIZE, 0, &s.mapped)) { drop(s); return false; }
    s.size = size;
    return true;
  }
  static const StreamingVulkanFrameV1 *recording(const StreamingDrawFrameV1 &f) {
    const auto *r = static_cast<const StreamingVulkanFrameV1 *>(f.context);
    const auto *to = static_cast<const StreamingVulkanImageV1 *>(f.target);
    return r && r->size >= sizeof(*r) && r->slot < STREAMING_VULKAN_DRAW_SLOTS && to && to->size >= sizeof(*to) ? r : nullptr;
  }
  bool upload(const StreamingDrawFrameV1 &f, const uint32_t *pixels, int w, int h) override {
    ready = false;
    const auto *r = recording(f);
    if (!r) return false;
    const VkFormat format = static_cast<const StreamingVulkanImageV1 *>(f.target)->format;
    if (format != VK_FORMAT_R8G8B8A8_UNORM && format != VK_FORMAT_B8G8R8A8_UNORM) return false;
    Slot &s = slots[r->slot];
    const size_t count = size_t(w) * size_t(h);
    if (s.size < count * 4 && !make(s, count * 4)) return false;
    auto *to = static_cast<uint32_t *>(s.mapped);
    if (format == VK_FORMAT_B8G8R8A8_UNORM) std::copy_n(pixels, count, to);
    else for (size_t i = 0; i < count; ++i) { const uint32_t c = pixels[i]; to[i] = (c & 0xff00ff00) | (c & 255) << 16 | (c >> 16 & 255); }
    width = w; height = h;
    return ready = true;
  }
  void draw(const StreamingDrawFrameV1 &f, int x, int y, float black) override {
    const auto *r = recording(f);
    if (!r) return;
    const VkImage image = static_cast<const StreamingVulkanImageV1 *>(f.target)->image;
    const VkClearColorValue under{{0, 0, 0, black}};
    const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(r->command, image, VK_IMAGE_LAYOUT_GENERAL, &under, 1, &all);
    const Part p = within(f, x, y, width, height);
    if (!ready || p.width <= 0 || p.height <= 0) return;
    VkMemoryBarrier after{}; after.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER; after.srcAccessMask = after.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(r->command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &after, 0, nullptr, 0, nullptr);
    VkBufferImageCopy copy{};
    copy.bufferOffset = (VkDeviceSize(p.top) * VkDeviceSize(width) + VkDeviceSize(p.left)) * 4;
    copy.bufferRowLength = uint32_t(width);
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageOffset = {p.x, p.y, 0};
    copy.imageExtent = {uint32_t(p.width), uint32_t(p.height), 1};
    vkCmdCopyBufferToImage(r->command, slots[r->slot].buffer, image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
  }
};
}

Overlay *overlay_open(const StreamingOpenV1 *info) {
  const auto *o = reinterpret_cast<const StreamingDrawOpenV1 *>(info);
  if (info->size < sizeof(*o) || !o->device) return nullptr;
  if (o->backend == STREAMING_DRAW_OPENGL) return new OpenGl;
  if (o->backend != STREAMING_DRAW_VULKAN) return nullptr;
  std::unique_ptr<Vulkan> v(new Vulkan);
  return v->open(static_cast<const StreamingVulkanDeviceV1 *>(o->device)) ? v.release() : nullptr;
}
void overlay_close(Overlay *o) { delete o; }
int overlay_upload(Overlay *o, const StreamingDrawFrameV1 *frame, const uint32_t *pixels, int width, int height) { return width > 0 && height > 0 && o->upload(*frame, pixels, width, height); }
void overlay_draw(Overlay *o, const StreamingDrawFrameV1 *frame, int x, int y) { o->draw(*frame, x, y, 0); }
void overlay_draw_over(Overlay *o, const StreamingDrawFrameV1 *frame, int x, int y, float black) { o->draw(*frame, x, y, black); }
