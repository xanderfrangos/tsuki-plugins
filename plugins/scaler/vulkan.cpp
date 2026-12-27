// The scaler's passes with Vulkan, for PyroWave, 10-bit and 4:4:4 streams. It only
// records commands. Tsuki submits them in order, and when it hands out one of its
// slots again, the graphics card is done with everything up to that slot's last frame.
#include <dlfcn.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>
#include "draw_vulkan.h"
#include "gpu.h"

namespace {
VkFormat formatOf(Kind k) {
  switch (k) {
    case Kind::R8: return VK_FORMAT_R8_UNORM;
    case Kind::R16: return VK_FORMAT_R16_UNORM;
    case Kind::R32F: return VK_FORMAT_R32_SFLOAT;
    case Kind::RG32F: return VK_FORMAT_R32G32_SFLOAT;
    case Kind::RGBA16: return VK_FORMAT_R16G16B16A16_UNORM;
    case Kind::RGBA16F: return VK_FORMAT_R16G16B16A16_SFLOAT;
    case Kind::RGBA8: return VK_FORMAT_R8G8B8A8_UNORM;
    case Kind::R8S: return VK_FORMAT_R8_SNORM;
    default: return VK_FORMAT_R32G32B32A32_SFLOAT;
  }
}
size_t bytesOf(Kind k) { return k == Kind::R8 ? 1 : k == Kind::R16 ? 2 : k == Kind::R32F ? 4 : k == Kind::RGBA32F ? 16 : 8; }
constexpr VkImageSubresourceRange Whole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

struct Vulkan final : Gpu {
  struct Buffer { VkBuffer buffer = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; uint8_t *mapped = nullptr; size_t size = 0; uint64_t used = 0; };
  struct Image { VkImage image = VK_NULL_HANDLE; VkDeviceMemory memory = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; int width = 0, height = 0; VkFormat format = VK_FORMAT_UNDEFINED; };
  struct Old { Buffer buffer; Image image; uint64_t used; VkPipeline pipeline = VK_NULL_HANDLE; }; // that the graphics card may still read
  struct Slot { Buffer constants; VkDescriptorPool pool = VK_NULL_HANDLE; uint64_t frame = 0; } slots[M7_VULKAN_DRAW_SLOTS];
  static constexpr uint32_t Passes = 8, Block = 256, Blocks = 32; // a frame has at most ten, and Vulkan's largest alignment is 256

  VkDevice device = VK_NULL_HANDLE;
  VkPhysicalDeviceMemoryProperties memoryTypes{};
  VkSampler sampler = VK_NULL_HANDLE;
  VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
  VkPipelineLayout layout = VK_NULL_HANDLE;
  std::map<std::pair<int, VkFormat>, VkPipeline> pipelines;
  VkDescriptorSetLayout stageSet = VK_NULL_HANDLE; // for LS1
  VkPipelineLayout stageLayout = VK_NULL_HANDLE;
  VkPipeline stages[4]{};
  bool ableLs1 = false;
  Image images[Pictures];
  Buffer frames[KeptFrames];
  std::vector<Old> old;
  uint64_t recorded = 0, done = 0; // frames
  Slot *slot = nullptr;
  VkCommandBuffer command = VK_NULL_HANDLE;
  M7VulkanImageV1 target{};
  VkExtent2D extent{};
  uint32_t blocks = 0, at[Slots]{}; // where the constants are in this slot's buffer

#define COMMANDS(X) X(vkCreateBuffer) X(vkDestroyBuffer) X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkCreateImage) X(vkDestroyImage) \
  X(vkGetImageMemoryRequirements) X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkAllocateMemory) X(vkFreeMemory) X(vkMapMemory) \
  X(vkCreateSampler) X(vkDestroySampler) X(vkCreateDescriptorSetLayout) X(vkDestroyDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkDestroyPipelineLayout) \
  X(vkCreateDescriptorPool) X(vkDestroyDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) X(vkCreateShaderModule) \
  X(vkDestroyShaderModule) X(vkCreateGraphicsPipelines) X(vkDestroyPipeline) X(vkCmdPipelineBarrier) X(vkCmdCopyBufferToImage) X(vkCmdBeginRendering) \
  X(vkCmdEndRendering) X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdDraw) X(vkCreateComputePipelines) X(vkCmdDispatch)
#define X(name) PFN_##name name = nullptr;
  COMMANDS(X)
#undef X

  bool open(const M7VulkanDeviceV1 *lent) {
    if (!lent || lent->size < sizeof(*lent)) return false;
#define X(name) if (!(name = reinterpret_cast<PFN_##name>(lent->get_proc(lent->device, #name)))) return false;
    COMMANDS(X)
#undef X
    device = lent->device;
    // Tsuki only lends the device's commands. These are the loader's, which it has open.
    void *loader = dlopen("libvulkan.so.1", RTLD_NOW);
    if (!loader) return false;
    const auto askMemory = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(dlsym(loader, "vkGetPhysicalDeviceMemoryProperties"));
    const auto askFormat = reinterpret_cast<PFN_vkGetPhysicalDeviceFormatProperties>(dlsym(loader, "vkGetPhysicalDeviceFormatProperties"));
    const auto askFeatures = reinterpret_cast<PFN_vkGetPhysicalDeviceFeatures>(dlsym(loader, "vkGetPhysicalDeviceFeatures"));
    bool able = askMemory && askFormat && askFeatures;
    if (able) {
      askMemory(lent->physical, &memoryTypes);
      constexpr VkFormatFeatureFlags read = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT, write = VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
      const struct { VkFormat format; VkFormatFeatureFlags needs; } all[] = {{VK_FORMAT_R16_UNORM, read}, {VK_FORMAT_R16G16B16A16_UNORM, read | write}, {VK_FORMAT_R32G32B32A32_SFLOAT, write}};
      for (const auto &f : all) { VkFormatProperties has{}; askFormat(lent->physical, f.format, &has); able &= (has.optimalTilingFeatures & f.needs) == f.needs; }
      // Tsuki turns on everything that there is.
      VkPhysicalDeviceFeatures features{}; VkFormatProperties has{};
      constexpr VkFormatFeatureFlags needs = VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
      askFeatures(lent->physical, &features); askFormat(lent->physical, VK_FORMAT_R8_SNORM, &has);
      ableLs1 = features.shaderStorageImageExtendedFormats && (has.optimalTilingFeatures & needs) == needs;
    }
    dlclose(loader);
    if (!able) { std::fprintf(stderr, "[scaler] this graphics card has no 16-bit pictures\n"); return false; }

    VkSamplerCreateInfo s{}; s.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO; s.magFilter = s.minFilter = VK_FILTER_LINEAR;
    s.addressModeU = s.addressModeV = s.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler(device, &s, nullptr, &sampler)) return false;
    // As the shaders are compiled, see linux/CMakeLists.txt
    std::vector<VkDescriptorSetLayoutBinding> b;
    for (uint32_t i = 0; i < 5; ++i) b.push_back({i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    b.push_back({8, VK_DESCRIPTOR_TYPE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, &sampler});
    for (uint32_t i = 0; i < 4; ++i) b.push_back({16 + i, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
    VkDescriptorSetLayoutCreateInfo d{}; d.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO; d.bindingCount = uint32_t(b.size()); d.pBindings = b.data();
    if (vkCreateDescriptorSetLayout(device, &d, nullptr, &setLayout)) return false;
    VkPipelineLayoutCreateInfo l{}; l.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO; l.setLayoutCount = 1; l.pSetLayouts = &setLayout;
    if (vkCreatePipelineLayout(device, &l, nullptr, &layout)) return false;
    constexpr VkShaderStageFlags on = VK_SHADER_STAGE_COMPUTE_BIT;
    const VkDescriptorSetLayoutBinding c[] = {{LS1_CONSTANTS, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, on, nullptr}, {LS1_SAMPLER, VK_DESCRIPTOR_TYPE_SAMPLER, 1, on, &sampler},
      {LS1_INPUT, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, on, nullptr}, {LS1_INPUT + 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, on, nullptr}, {LS1_OUTPUT, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, on, nullptr}};
    d.bindingCount = 5; d.pBindings = c; l.pSetLayouts = &stageSet;
    if (vkCreateDescriptorSetLayout(device, &d, nullptr, &stageSet) || vkCreatePipelineLayout(device, &l, nullptr, &stageLayout)) return false;
    const VkDescriptorPoolSize sizes[] = {{VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 5 * Passes}, {VK_DESCRIPTOR_TYPE_SAMPLER, Passes}, {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 4 * Passes}, {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, Passes}};
    VkDescriptorPoolCreateInfo p{}; p.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO; p.maxSets = Passes; p.poolSizeCount = 4; p.pPoolSizes = sizes;
    for (Slot &one : slots) if (vkCreateDescriptorPool(device, &p, nullptr, &one.pool) || !make(one.constants, Block * Blocks, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT)) return false;
    return true;
  }
  // Tsuki has waited for everything by then.
  ~Vulkan() override {
    if (!device) return;
    for (Old &o : old) drop(o);
    for (VkPipeline p : stages) if (p) vkDestroyPipeline(device, p, nullptr);
    if (stageLayout) vkDestroyPipelineLayout(device, stageLayout, nullptr);
    if (stageSet) vkDestroyDescriptorSetLayout(device, stageSet, nullptr);
    for (Image &i : images) drop(i);
    for (Buffer &f : frames) drop(f);
    for (Slot &s : slots) { drop(s.constants); if (s.pool) vkDestroyDescriptorPool(device, s.pool, nullptr); }
    for (auto &p : pipelines) vkDestroyPipeline(device, p.second, nullptr);
    if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
    if (setLayout) vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
    if (sampler) vkDestroySampler(device, sampler, nullptr);
  }
  void drop(Old &o) { drop(o.buffer); drop(o.image); if (o.pipeline) vkDestroyPipeline(device, o.pipeline, nullptr); }
  void drop(Buffer &b) {
    if (b.buffer) vkDestroyBuffer(device, b.buffer, nullptr);
    if (b.memory) vkFreeMemory(device, b.memory, nullptr); // which also unmaps it
    b = {};
  }
  void drop(Image &i) {
    if (i.view) vkDestroyImageView(device, i.view, nullptr);
    if (i.image) vkDestroyImage(device, i.image, nullptr);
    if (i.memory) vkFreeMemory(device, i.memory, nullptr);
    i = {};
  }
  bool allocate(const VkMemoryRequirements &needs, VkMemoryPropertyFlags wants, VkDeviceMemory &out) {
    for (uint32_t t = 0; t < memoryTypes.memoryTypeCount; ++t) {
      if (!(needs.memoryTypeBits >> t & 1) || (memoryTypes.memoryTypes[t].propertyFlags & wants) != wants) continue;
      VkMemoryAllocateInfo a{}; a.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO; a.allocationSize = needs.size; a.memoryTypeIndex = t;
      if (!vkAllocateMemory(device, &a, nullptr, &out)) return true;
    }
    out = VK_NULL_HANDLE;
    return false;
  }
  bool make(Buffer &b, size_t bytes, VkBufferUsageFlags usage) {
    VkBufferCreateInfo c{}; c.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO; c.size = bytes; c.usage = usage;
    if (vkCreateBuffer(device, &c, nullptr, &b.buffer)) { b = {}; return false; }
    VkMemoryRequirements needs;
    vkGetBufferMemoryRequirements(device, b.buffer, &needs);
    void *mapped = nullptr;
    if (!allocate(needs, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, b.memory) ||
        vkBindBufferMemory(device, b.buffer, b.memory, 0) || vkMapMemory(device, b.memory, 0, VK_WHOLE_SIZE, 0, &mapped)) { drop(b); return false; }
    b.mapped = static_cast<uint8_t *>(mapped); b.size = bytes;
    return true;
  }

  uint8_t *memory(size_t frame, size_t bytes) override {
    Buffer &b = frames[frame];
    if (b.used > done) return nullptr;
    if (b.size != bytes) { drop(b); if (!make(b, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) return nullptr; }
    return b.mapped;
  }
  int bits() const override { return target.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || target.format == VK_FORMAT_A2R10G10B10_UNORM_PACK32 ? 10 : 8; }

  bool start(const M7DrawFrameV1 &f) override {
    const auto *r = static_cast<const M7VulkanFrameV1 *>(f.context);
    const auto *to = static_cast<const M7VulkanImageV1 *>(f.target);
    if (!r || r->size < sizeof(*r) || r->slot >= M7_VULKAN_DRAW_SLOTS || !to || to->size < sizeof(*to)) return false;
    slot = &slots[r->slot]; command = r->command; target = *to; extent = {f.width, f.height};
    done = std::max(done, slot->frame);
    slot->frame = ++recorded;
    const auto kept = std::partition(old.begin(), old.end(), [&](const Old &o) { return o.used > done; });
    for (auto i = kept; i != old.end(); ++i) drop(*i);
    old.erase(kept, old.end());
    blocks = 0;
    if (vkResetDescriptorPool(device, slot->pool, 0)) return false;
    // Our pictures are the same ones as in the frame before, which may still be drawing.
    order(Ours, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    return true;
  }
  void finish() override { command = VK_NULL_HANDLE; slot = nullptr; }
  static constexpr VkPipelineStageFlags Ours = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
  // What comes next waits for this
  void order(VkPipelineStageFlags after, VkAccessFlags wrote) {
    VkMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER; b.srcAccessMask = wrote;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(command, after, Ours, 0, 1, &b, 0, nullptr, 0, nullptr);
  }

  bool size(Picture p, int w, int h, Kind k, const void *pixels) override {
    Image &i = images[p];
    const VkFormat format = formatOf(k);
    if (i.image && i.width == w && i.height == h && i.format == format) return true;
    if (i.image) old.push_back({{}, i, recorded});
    i = {};
    struct Use { VkImageUsageFlagBits usage; VkAccessFlags access; VkPipelineStageFlags stage; };
    const Use use = p == Rgb || p == Middle ? Use{VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT}
      : p >= First ? Use{VK_IMAGE_USAGE_STORAGE_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT} : Use{VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT};
    VkImageCreateInfo c{}; c.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; c.imageType = VK_IMAGE_TYPE_2D; c.format = format; c.extent = {uint32_t(w), uint32_t(h), 1};
    c.mipLevels = c.arrayLayers = 1; c.samples = VK_SAMPLE_COUNT_1_BIT;
    c.usage = VkImageUsageFlags(VK_IMAGE_USAGE_SAMPLED_BIT) | use.usage;
    if (vkCreateImage(device, &c, nullptr, &i.image)) { i = {}; return false; }
    VkMemoryRequirements needs;
    vkGetImageMemoryRequirements(device, i.image, &needs);
    VkImageViewCreateInfo v{}; v.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO; v.image = i.image; v.viewType = VK_IMAGE_VIEW_TYPE_2D; v.format = format; v.subresourceRange = Whole;
    if ((!allocate(needs, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, i.memory) && !allocate(needs, 0, i.memory)) ||
        vkBindImageMemory(device, i.image, i.memory, 0) || vkCreateImageView(device, &v, nullptr, &i.view)) { drop(i); return false; }
    i.width = w; i.height = h; i.format = format;
    VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER; b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.dstAccessMask = use.access;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.image = i.image; b.subresourceRange = Whole;
    vkCmdPipelineBarrier(command, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, use.stage, 0, 0, nullptr, 0, nullptr, 1, &b);
    if (!pixels) return true;
    Buffer from;
    const size_t bytes = size_t(w) * size_t(h) * bytesOf(k);
    if (!make(from, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT)) { old.push_back({{}, i, recorded}); i = {}; return false; }
    std::memcpy(from.mapped, pixels, bytes);
    copy(from, 0, i);
    old.push_back({from, {}, recorded});
    order(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    return true;
  }
  void copy(const Buffer &from, size_t offset, const Image &to) {
    VkBufferImageCopy c{}; c.bufferOffset = offset; c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; c.imageExtent = {uint32_t(to.width), uint32_t(to.height), 1};
    vkCmdCopyBufferToImage(command, from.buffer, to.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
  }
  bool planes(size_t frame, const PlaneSize (&sizes)[3], bool ten) override {
    Buffer &from = frames[frame];
    size_t offset = 0;
    for (int i = 0; i < 3; ++i) {
      const auto [w, h] = sizes[i];
      if (!size(Picture(PlaneY + i), w, h, ten ? Kind::R16 : Kind::R8, nullptr)) return false;
      copy(from, offset, images[PlaneY + i]);
      offset += size_t(w) * size_t(h) * (ten ? 2 : 1);
    }
    from.used = recorded;
    order(VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    return true;
  }
  void constants(int which, const void *data, size_t bytes) override {
    at[which] = blocks++ % Blocks * Block;
    std::memset(slot->constants.mapped + at[which], 0, Block);
    std::memcpy(slot->constants.mapped + at[which], data, std::min(bytes, size_t(Block)));
  }

  VkShaderModule load(const uint32_t *code, size_t bytes) {
    VkShaderModuleCreateInfo c{}; c.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO; c.codeSize = bytes; c.pCode = code;
    VkShaderModule m = VK_NULL_HANDLE;
    return vkCreateShaderModule(device, &c, nullptr, &m) ? VK_NULL_HANDLE : m;
  }
  VkPipeline pipeline(Program p, VkFormat format) {
    VkPipeline &made = pipelines[{p, format}];
    if (made) return made;
    VkPipelineShaderStageCreateInfo stages[2]{};
    for (int i = 0; i < 2; ++i) {
      stages[i].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; stages[i].pName = "main";
      stages[i].stage = i ? VK_SHADER_STAGE_FRAGMENT_BIT : VK_SHADER_STAGE_VERTEX_BIT;
      const Code &code = Codes[i ? p : P_vertex];
      stages[i].module = load(code.spirv, code.bytes);
    }
    VkPipelineVertexInputStateCreateInfo input{}; input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    VkPipelineInputAssemblyStateCreateInfo shape{}; shape.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO; shape.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    VkPipelineViewportStateCreateInfo view{}; view.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO; view.viewportCount = view.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo raster{}; raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO; raster.cullMode = VK_CULL_MODE_NONE; raster.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo samples{}; samples.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO; samples.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState all{}; all.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo blend{}; blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO; blend.attachmentCount = 1; blend.pAttachments = &all;
    const VkDynamicState changes[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dynamic{}; dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO; dynamic.dynamicStateCount = 2; dynamic.pDynamicStates = changes;
    VkPipelineRenderingCreateInfo onto{}; onto.sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO; onto.colorAttachmentCount = 1; onto.pColorAttachmentFormats = &format;
    VkGraphicsPipelineCreateInfo c{}; c.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO; c.pNext = &onto; c.stageCount = 2; c.pStages = stages;
    c.pVertexInputState = &input; c.pInputAssemblyState = &shape; c.pViewportState = &view; c.pRasterizationState = &raster; c.pMultisampleState = &samples;
    c.pColorBlendState = &blend; c.pDynamicState = &dynamic; c.layout = layout;
    if (!stages[0].module || !stages[1].module || vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &c, nullptr, &made)) made = VK_NULL_HANDLE;
    for (auto &s : stages) if (s.module) vkDestroyShaderModule(device, s.module, nullptr);
    if (!made) std::fprintf(stderr, "[scaler] Vulkan refused a shader\n");
    return made;
  }
  bool ls1(const Ls1Code &code) override {
    if (!ableLs1) { std::fprintf(stderr, "[scaler] this graphics card can't run LS1\n"); return false; }
    for (int i = 0; i < 4; ++i) {
      if (stages[i]) old.push_back({{}, {}, recorded, stages[i]});
      stages[i] = VK_NULL_HANDLE;
      VkComputePipelineCreateInfo c{}; c.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO; c.layout = stageLayout;
      c.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO; c.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT; c.stage.pName = "main";
      c.stage.module = load(code.stages[i].data(), code.stages[i].size() * 4);
      if (!c.stage.module || vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &c, nullptr, &stages[i])) stages[i] = VK_NULL_HANDLE;
      if (c.stage.module) vkDestroyShaderModule(device, c.stage.module, nullptr);
      if (!stages[i]) { std::fprintf(stderr, "[scaler] Vulkan refused LS1's shader\n"); return false; }
    }
    return true;
  }
  bool stage(int which, Picture to, int w, int h, std::initializer_list<Picture> from) override {
    VkDescriptorSetAllocateInfo s{}; s.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO; s.descriptorPool = slot->pool; s.descriptorSetCount = 1; s.pSetLayouts = &stageSet;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (vkAllocateDescriptorSets(device, &s, &set)) return false;
    const VkDescriptorBufferInfo numbers{slot->constants.buffer, at[Slots - 1], Block};
    VkDescriptorImageInfo pictures[3]{};
    VkWriteDescriptorSet writes[4]{};
    uint32_t count = 0;
    const auto add = [&](uint32_t binding, VkDescriptorType type, Picture i) {
      VkWriteDescriptorSet &d = writes[count]; d.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; d.dstSet = set; d.dstBinding = binding; d.descriptorCount = 1; d.descriptorType = type;
      pictures[count] = {VK_NULL_HANDLE, images[i].view, VK_IMAGE_LAYOUT_GENERAL};
      d.pImageInfo = &pictures[count++];
    };
    uint32_t binding = LS1_INPUT;
    for (Picture i : from) add(binding++, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, i);
    add(LS1_OUTPUT, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, to);
    VkWriteDescriptorSet &c = writes[count++]; c.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; c.dstSet = set; c.dstBinding = LS1_CONSTANTS; c.descriptorCount = 1; c.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; c.pBufferInfo = &numbers;
    vkUpdateDescriptorSets(device, count, writes, 0, nullptr);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_COMPUTE, stages[which]);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_COMPUTE, stageLayout, 0, 1, &set, 0, nullptr);
    vkCmdDispatch(command, uint32_t(w + 15) / 16, uint32_t(h + 15) / 16, 1);
    order(VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    return true;
  }
  bool pass(Program p, Picture to, const Area &a, std::initializer_list<Picture> from) override {
    const VkImageView view = to == Screen ? target.view : images[to].view;
    const VkExtent2D whole = to == Screen ? extent : VkExtent2D{uint32_t(images[to].width), uint32_t(images[to].height)};
    const VkPipeline with = pipeline(p, to == Screen ? target.format : images[to].format);
    VkDescriptorSetAllocateInfo s{}; s.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO; s.descriptorPool = slot->pool; s.descriptorSetCount = 1; s.pSetLayouts = &setLayout;
    VkDescriptorSet set = VK_NULL_HANDLE;
    if (!with || vkAllocateDescriptorSets(device, &s, &set)) return false;

    VkDescriptorImageInfo pictures[5]{};
    VkDescriptorBufferInfo numbers[4]{};
    VkWriteDescriptorSet writes[9]{};
    uint32_t count = 0;
    const auto add = [&](uint32_t binding, VkDescriptorType type) -> VkWriteDescriptorSet & {
      VkWriteDescriptorSet &w = writes[count++]; w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET; w.dstSet = set; w.dstBinding = binding; w.descriptorCount = 1; w.descriptorType = type;
      return w;
    };
    const auto read = [&](uint32_t binding, Picture i) {
      pictures[binding] = {VK_NULL_HANDLE, images[i].view, VK_IMAGE_LAYOUT_GENERAL};
      add(binding, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE).pImageInfo = &pictures[binding];
    };
    uint32_t binding = 0;
    for (Picture i : from) read(binding++, i);
    if (patterns) { read(3, pattern); read(4, BlueNoisePicture); }
    for (uint32_t i = 0; i < 4; ++i) {
      numbers[i] = {slot->constants.buffer, at[i], Block};
      add(16 + i, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &numbers[i];
    }
    vkUpdateDescriptorSets(device, count, writes, 0, nullptr);

    VkRenderingAttachmentInfo onto{}; onto.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO; onto.imageView = view; onto.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
    onto.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; onto.storeOp = VK_ATTACHMENT_STORE_OP_STORE; onto.clearValue.color = {{0, 0, 0, 1}};
    VkRenderingInfo r{}; r.sType = VK_STRUCTURE_TYPE_RENDERING_INFO; r.renderArea.extent = whole; r.layerCount = 1; r.colorAttachmentCount = 1; r.pColorAttachments = &onto;
    vkCmdBeginRendering(command, &r);
    vkCmdBindPipeline(command, VK_PIPELINE_BIND_POINT_GRAPHICS, with);
    vkCmdBindDescriptorSets(command, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &set, 0, nullptr);
    // The vertex shader is written for Direct3D, where up is positive. A negative height turns it over.
    const VkViewport port{float(a.x), float(a.y + a.h), float(a.w), -float(a.h), 0, 1};
    const VkRect2D scissor{{0, 0}, whole};
    vkCmdSetViewport(command, 0, 1, &port);
    vkCmdSetScissor(command, 0, 1, &scissor);
    vkCmdDraw(command, 3, 1, 0, 0);
    vkCmdEndRendering(command);
    order(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
    return true;
  }
};
}

std::unique_ptr<Gpu> openVulkan(const M7DrawOpenV1 &o) {
  auto v = std::make_unique<Vulkan>();
  if (!v->open(static_cast<const M7VulkanDeviceV1 *>(o.device))) return nullptr;
  return v;
}
