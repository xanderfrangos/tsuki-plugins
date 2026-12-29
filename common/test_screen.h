#pragma once
// Only for tests: a screen that a drawing plugin can draw on the way it does in
// Tsuki. On Linux that is OpenGL, or Vulkan with TSUKI_TEST_VULKAN=1.
#include <SDL.h>
#include <cstdint>
#include <vector>
#include "check.h"
#ifdef _WIN32
#include <d3d11.h>
#include "draw_provider.h"
#else
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "draw_vulkan.h"
#endif

class TestScreen {
public:
  const int W, H;
  const bool ten; // bits per colour, which OpenGL never has in Tsuki
  std::vector<uint32_t> read() { // like Canvas::pixels()
    std::vector<uint32_t> all = raw();
    for (uint32_t &c : all) c = (c & 0xff00ff00) | (c & 255) << 16 | (c >> 16 & 255);
    return all;
  }
  std::vector<float> colours() { // red, green and blue from 0 to 1
    std::vector<float> all;
    all.reserve(size_t(W) * size_t(H) * 3);
    const uint32_t bits = ten ? 10 : 8, top = (1u << bits) - 1;
    for (const uint32_t c : raw()) for (uint32_t i = 0; i < 3; ++i) all.push_back(float(c >> (i * bits) & top) / float(top));
    return all;
  }
#ifdef _WIN32
  TestScreen(int w, int h, bool tenBits = false) : W(w), H(h), ten(tenBits) {
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) return;
    D3D11_TEXTURE2D_DESC d{}; d.Width = UINT(W); d.Height = UINT(H); d.MipLevels = d.ArraySize = 1; d.Format = ten ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1; d.BindFlags = D3D11_BIND_RENDER_TARGET;
    device->CreateTexture2D(&d, nullptr, &surface); device->CreateRenderTargetView(surface, nullptr, &target);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    device->CreateTexture2D(&d, nullptr, &copy);
  }
  ~TestScreen() {
    if (copy) copy->Release();
    if (target) target->Release();
    if (surface) surface->Release();
    if (context) context->Release();
    if (device) check(device->Release() == 0, "leaves nothing behind on the graphics card");
  }
  bool ready() const { return copy && target; }
  void lend(StreamingDrawOpenV1 &info) { info.base.size = sizeof(info); info.device = device; info.backend = STREAMING_DRAW_D3D11; }
  void lend(StreamingDrawFrameV1 &f) {
    f.size = sizeof(f); f.width = uint32_t(W); f.height = uint32_t(H); f.context = context; f.target = target;
    context->ClearState();
    context->OMSetRenderTargets(1, &target, nullptr);
    const D3D11_VIEWPORT port{0, 0, float(W), float(H), 0, 1};
    context->RSSetViewports(1, &port);
  }
  void finish() {} // before a plugin closes, as Tsuki does
  std::vector<uint32_t> raw() {
    std::vector<uint32_t> all(size_t(W) * H);
    context->CopyResource(copy, surface);
    D3D11_MAPPED_SUBRESOURCE map;
    if (FAILED(context->Map(copy, 0, D3D11_MAP_READ, 0, &map))) return all;
    for (int y = 0; y < H; ++y) memcpy(&all[size_t(y) * W], static_cast<const uint8_t *>(map.pData) + UINT(y) * map.RowPitch, size_t(W) * 4);
    context->Unmap(copy, 0);
    return all;
  }

private:
  ID3D11Device *device = nullptr;
  ID3D11DeviceContext *context = nullptr;
  ID3D11Texture2D *surface = nullptr, *copy = nullptr;
  ID3D11RenderTargetView *target = nullptr;
#else
  TestScreen(int w, int h, bool tenBits = false) : W(w), H(h), ten(tenBits), vulkan(std::getenv("TSUKI_TEST_VULKAN")) { if (vulkan) openVulkan(); else openGl(); }
  ~TestScreen() {
    if (vulkan) closeVulkan(); else closeGl();
  }
  bool ready() const { return works; }
  void lend(StreamingDrawOpenV1 &info) {
    info.base.size = sizeof(info);
    lentDevice = {sizeof(lentDevice), instance, physical, device, vkGetDeviceProcAddr};
    info.device = vulkan ? static_cast<void *>(&lentDevice) : context;
    info.backend = vulkan ? STREAMING_DRAW_VULKAN : STREAMING_DRAW_OPENGL;
  }
  void lend(StreamingDrawFrameV1 &f) {
    f.size = sizeof(f); f.width = uint32_t(W); f.height = uint32_t(H);
    if (vulkan) {
      submit();
      slot = (slot + 1) % STREAMING_VULKAN_DRAW_SLOTS;
      record();
      lentFrame = {sizeof(lentFrame), slot, commands[slot]};
      lentImage = {sizeof(lentImage), image, view, format()};
      f.context = &lentFrame; f.target = &lentImage;
      return;
    }
    glState();
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, W, H);
    f.context = context; f.target = reinterpret_cast<void *>(uintptr_t(framebuffer));
  }
  void finish() { if (vulkan) { submit(); vkDeviceWaitIdle(device); } else { glFinish(); glState(); } }
  std::vector<uint32_t> raw() {
    std::vector<uint32_t> all(size_t(W) * H), rows(all.size());
    if (vulkan) {
      submit();
      slot = (slot + 1) % STREAMING_VULKAN_DRAW_SLOTS;
      record();
      VkBufferImageCopy c{}; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageExtent = {uint32_t(W), uint32_t(H), 1};
      vkCmdCopyImageToBuffer(commands[slot], image, VK_IMAGE_LAYOUT_GENERAL, buffer, 1, &c);
      finish();
      std::memcpy(all.data(), mapped, all.size() * 4);
      return all;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, rows.data());
    for (int y = 0; y < H; ++y) std::copy_n(&rows[size_t(H - 1 - y) * W], W, &all[size_t(y) * W]); // the bottom row comes first
    return all;
  }

private:
  const bool vulkan;
  bool works = false;
  // OpenGL without a window
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLContext context = EGL_NO_CONTEXT;
  GLuint texture = 0, framebuffer = 0;
  void openGl() {
    const auto open = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    display = open ? open(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
    if (!eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API)) return;
    const EGLint wants[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    context = eglCreateContext(display, EGLConfig(nullptr), EGL_NO_CONTEXT, wants);
    if (!context || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, context)) return;
    glGenTextures(1, &texture); glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &framebuffer); glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT);
    works = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
  }
  // What a plugin may use, and Tsuki doesn't reset
  static bool leftBound() {
    GLint active = 0, bound = 0;
    bool left = false;
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    for (GLenum i = 3; i < 8; ++i) { glActiveTexture(GL_TEXTURE0 + i); glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound); left |= bound != 0; }
    glActiveTexture(GLenum(active));
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &bound); left |= bound != 0;
    for (GLuint i = 0; i < 24; ++i) { glGetIntegeri_v(GL_UNIFORM_BUFFER_BINDING, i, &bound); left |= bound != 0; }
    return left;
  }
  void glState() { // after a plugin
    glUseProgram(0); glBindVertexArray(0); // as Tsuki does
    GLint reads = 0, draws = 0, unpack = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &reads); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draws); glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
    if (glGetError() || GLuint(reads) != framebuffer || GLuint(draws) != framebuffer || unpack || leftBound()) check(false, "OpenGL is left as it was, without errors");
  }
  void closeGl() {
    if (works) {
      glState();
      glDeleteFramebuffers(1, &framebuffer); glDeleteTextures(1, &texture);
      GLuint left = 0; // names are handed out from 1, so anything alive now was left behind
      for (GLuint n = 1; n < 64; ++n) left += glIsTexture(n) + glIsFramebuffer(n) + glIsProgram(n) + glIsShader(n) + glIsBuffer(n) + glIsVertexArray(n);
      check(!left, "leaves nothing behind on the graphics card");
    }
    if (display) { eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT); if (context) eglDestroyContext(display, context); }
  }
  // Vulkan as Tsuki lends it, with commands that are still waiting while the next are recorded
  VkInstance instance = VK_NULL_HANDLE;
  VkDebugUtilsMessengerEXT messenger = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;
  VkQueue queue = VK_NULL_HANDLE;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer commands[STREAMING_VULKAN_DRAW_SLOTS]{};
  VkFence fences[STREAMING_VULKAN_DRAW_SLOTS]{};
  VkImage image = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VkFormat format() const { return ten ? VK_FORMAT_A2B10G10R10_UNORM_PACK32 : VK_FORMAT_R8G8B8A8_UNORM; }
  VkBuffer buffer = VK_NULL_HANDLE;
  VkDeviceMemory imageMemory = VK_NULL_HANDLE, bufferMemory = VK_NULL_HANDLE;
  void *mapped = nullptr;
  uint32_t slot = 0;
  bool recording = false, fresh = true;
  StreamingVulkanDeviceV1 lentDevice{};
  StreamingVulkanFrameV1 lentFrame{};
  StreamingVulkanImageV1 lentImage{};
  static VKAPI_ATTR VkBool32 VKAPI_CALL complain(VkDebugUtilsMessageSeverityFlagBitsEXT, VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *d, void *) {
    std::printf("%s\n", d->pMessage);
    check(false, "Vulkan is used by its rules");
    return VK_FALSE;
  }
  VkDeviceMemory memory(const VkMemoryRequirements &needs, VkMemoryPropertyFlags wants) {
    VkPhysicalDeviceMemoryProperties all;
    vkGetPhysicalDeviceMemoryProperties(physical, &all);
    VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, needs.size, 0};
    while (a.memoryTypeIndex < all.memoryTypeCount && !(needs.memoryTypeBits >> a.memoryTypeIndex & 1 && (all.memoryTypes[a.memoryTypeIndex].propertyFlags & wants) == wants)) ++a.memoryTypeIndex;
    VkDeviceMemory m = VK_NULL_HANDLE;
    vkAllocateMemory(device, &a, nullptr, &m);
    return m;
  }
  static void missing(const char *what) { std::printf("SKIPPED, there is no Vulkan %s\n", what); std::fflush(stdout); std::_Exit(77); } // which ctest shows as skipped
  void openVulkan() {
    const bool checked = std::strcmp(std::getenv("TSUKI_TEST_VULKAN"), "unchecked") != 0; // for a device without the layer
    VkApplicationInfo app{}; app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO; app.apiVersion = VK_API_VERSION_1_3;
    const char *layer = "VK_LAYER_KHRONOS_validation", *extension = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
    VkDebugUtilsMessengerCreateInfoEXT listen{}; listen.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    listen.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    listen.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT; listen.pfnUserCallback = complain;
    const VkValidationFeatureEnableEXT more[] = {VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT};
    VkValidationFeaturesEXT features{}; features.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT; features.enabledValidationFeatureCount = 1; features.pEnabledValidationFeatures = more;
    VkInstanceCreateInfo i{}; i.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO; i.pApplicationInfo = &app;
    if (checked) { i.pNext = &features; i.enabledLayerCount = 1; i.ppEnabledLayerNames = &layer; i.enabledExtensionCount = 1; i.ppEnabledExtensionNames = &extension; }
    if (vkCreateInstance(&i, nullptr, &instance)) missing("validation layer");
    if (checked) reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT"))(instance, &listen, nullptr, &messenger);
    uint32_t one = 1;
    if (vkEnumeratePhysicalDevices(instance, &one, &physical) < 0 || !one) missing("driver");
    const float priority = 1;
    VkDeviceQueueCreateInfo q{}; q.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO; q.queueCount = 1; q.pQueuePriorities = &priority;
    VkDeviceCreateInfo d{}; d.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO; d.queueCreateInfoCount = 1; d.pQueueCreateInfos = &q;
    VkPhysicalDeviceVulkan13Features on{}; on.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES; on.dynamicRendering = on.synchronization2 = VK_TRUE;
    d.pNext = &on;
    VkPhysicalDeviceFeatures all; vkGetPhysicalDeviceFeatures(physical, &all); d.pEnabledFeatures = &all; // as Tsuki does
    if (vkCreateDevice(physical, &d, nullptr, &device)) return;
    vkGetDeviceQueue(device, 0, 0, &queue);
    VkCommandPoolCreateInfo p{}; p.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO; p.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    vkCreateCommandPool(device, &p, nullptr, &pool);
    VkCommandBufferAllocateInfo c{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, nullptr, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, STREAMING_VULKAN_DRAW_SLOTS};
    vkAllocateCommandBuffers(device, &c, commands);
    for (VkFence &f : fences) { VkFenceCreateInfo n{}; n.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO; n.flags = VK_FENCE_CREATE_SIGNALED_BIT; vkCreateFence(device, &n, nullptr, &f); }
    VkImageCreateInfo m{}; m.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; m.imageType = VK_IMAGE_TYPE_2D; m.format = format(); m.extent = {uint32_t(W), uint32_t(H), 1};
    m.mipLevels = m.arrayLayers = 1; m.samples = VK_SAMPLE_COUNT_1_BIT;
    m.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    VkMemoryRequirements needs;
    vkCreateImage(device, &m, nullptr, &image); vkGetImageMemoryRequirements(device, image, &needs);
    imageMemory = memory(needs, 0); vkBindImageMemory(device, image, imageMemory, 0);
    VkImageViewCreateInfo v{}; v.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO; v.image = image; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = format(); v.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCreateImageView(device, &v, nullptr, &view);
    VkBufferCreateInfo b{}; b.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; b.size = VkDeviceSize(W) * VkDeviceSize(H) * 4; b.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    vkCreateBuffer(device, &b, nullptr, &buffer); vkGetBufferMemoryRequirements(device, buffer, &needs);
    bufferMemory = memory(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT); vkBindBufferMemory(device, buffer, bufferMemory, 0);
    works = !vkMapMemory(device, bufferMemory, 0, VK_WHOLE_SIZE, 0, &mapped);
  }
  void barrier(VkImageLayout from) {
    VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER; b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT; b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from; b.newLayout = VK_IMAGE_LAYOUT_GENERAL; b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = image; b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(commands[slot], VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
  }
  void record() {
    vkWaitForFences(device, 1, &fences[slot], VK_TRUE, UINT64_MAX); vkResetFences(device, 1, &fences[slot]);
    VkCommandBufferBeginInfo b{}; b.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO; b.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(commands[slot], &b);
    barrier(fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL);
    if (fresh) {
      const VkClearColorValue none{}; const VkImageSubresourceRange all{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
      vkCmdClearColorImage(commands[slot], image, VK_IMAGE_LAYOUT_GENERAL, &none, 1, &all);
      barrier(VK_IMAGE_LAYOUT_GENERAL);
    }
    fresh = false; recording = true;
  }
  void submit() {
    if (!recording) return;
    vkEndCommandBuffer(commands[slot]);
    VkSubmitInfo s{}; s.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO; s.commandBufferCount = 1; s.pCommandBuffers = &commands[slot];
    vkQueueSubmit(queue, 1, &s, fences[slot]);
    recording = false;
  }
  void closeVulkan() {
    if (device) {
      finish();
      vkDestroyBuffer(device, buffer, nullptr); vkDestroyImageView(device, view, nullptr); vkDestroyImage(device, image, nullptr);
      vkFreeMemory(device, bufferMemory, nullptr); vkFreeMemory(device, imageMemory, nullptr);
      for (VkFence f : fences) vkDestroyFence(device, f, nullptr);
      vkDestroyCommandPool(device, pool, nullptr);
      vkDestroyDevice(device, nullptr); // complains about anything left behind
    }
    if (messenger) reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"))(instance, messenger, nullptr);
    if (instance) vkDestroyInstance(instance, nullptr);
  }
#endif
public:
  TestScreen(const TestScreen &) = delete;
};
inline double testMs() { return double(SDL_GetPerformanceCounter()) * 1000 / double(SDL_GetPerformanceFrequency()); }
