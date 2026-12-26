#include "renderer.hpp"
#include "pine.hpp"
#include <imgui.h>
#include <backends/imgui_impl_glfw.h>
#include <backends/imgui_impl_vulkan.h>
#include <fstream>
#include <cstring>
#include <stdexcept>

namespace {
VkInstance instance;
VkPhysicalDevice gpu;
VkDevice device;
VkQueue queue;
uint32_t family;
ImGui_ImplVulkanH_Window swap;
VkPipelineLayout layout;
VkDescriptorSetLayout setLayout;
VkDescriptorPool pool;
VkDescriptorSet set, reflectedSet;
VkPipeline particles;
VkSampler sampler;
VkImage pine;
VkDeviceMemory pineMemory;
VkImageView pineView;
VkSampler pineSampler;
constexpr int resolution = 2048;
constexpr VkExtent2D mirrorSize{768, 432};
void check(VkResult r) {
    if (r < 0)
        throw std::runtime_error("Vulkan error " + std::to_string(r));
}
VkDeviceMemory allocate(VkMemoryRequirements req, VkMemoryPropertyFlags flags) {
    VkPhysicalDeviceMemoryProperties info;
    vkGetPhysicalDeviceMemoryProperties(gpu, &info);
    for (uint32_t i = 0; i < info.memoryTypeCount; i++)
        if ((req.memoryTypeBits & (1u << i)) && (info.memoryTypes[i].propertyFlags & flags) == flags) {
            VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, req.size, i};
            VkDeviceMemory mem;
            check(vkAllocateMemory(device, &ai, nullptr, &mem));
            return mem;
        }
    throw std::runtime_error("No compatible GPU memory");
}
VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
struct Target {
    VkImage depth{};
    VkImageView view{};
    VkDeviceMemory memory{};
    VkImage msColor{};
    VkImageView msView{};
    VkDeviceMemory msMemory{};
    VkRenderPass pass{};
    VkPipeline pipeline{};
    std::vector<VkFramebuffer> frames;
    void release() {
        for (auto fb : frames)
            vkDestroyFramebuffer(device, fb, nullptr);
        vkDestroyImageView(device, view, nullptr);
        vkDestroyImage(device, depth, nullptr);
        vkFreeMemory(device, memory, nullptr);
        vkDestroyImageView(device, msView, nullptr);
        vkDestroyImage(device, msColor, nullptr);
        vkFreeMemory(device, msMemory, nullptr);
    }
    void create(bool shadow, uint32_t w, uint32_t h, bool mirror = false) {
        VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        im.imageType = VK_IMAGE_TYPE_2D;
        im.format = VK_FORMAT_D32_SFLOAT;
        im.extent = {w, h, 1};
        bool multisample = !shadow && !mirror && samples != VK_SAMPLE_COUNT_1_BIT;
        uint32_t count = shadow ? 1 : multisample ? 3 : 2;
        im.mipLevels = im.arrayLayers = 1;
        im.samples = multisample ? samples : VK_SAMPLE_COUNT_1_BIT;
        im.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        if (shadow)
            im.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
        check(vkCreateImage(device, &im, nullptr, &depth));
        VkMemoryRequirements req;
        vkGetImageMemoryRequirements(device, depth, &req);
        memory = allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        check(vkBindImageMemory(device, depth, memory, 0));
        VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        iv.image = depth;
        iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        iv.format = im.format;
        iv.subresourceRange = {VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
        check(vkCreateImageView(device, &iv, nullptr, &view));
        if (multisample || mirror) {
            auto colorInfo = im;
            colorInfo.format = swap.SurfaceFormat.format;
            colorInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
            if (mirror)
                colorInfo.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
            check(vkCreateImage(device, &colorInfo, nullptr, &msColor));
            vkGetImageMemoryRequirements(device, msColor, &req);
            msMemory = allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
            check(vkBindImageMemory(device, msColor, msMemory, 0));
            iv.image = msColor;
            iv.format = colorInfo.format;
            iv.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            check(vkCreateImageView(device, &iv, nullptr, &msView));
        }
        if (!pass) {
            VkAttachmentDescription att[3]{};
            for (auto &a : att) {
                a.samples = im.samples;
                a.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                a.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                a.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
            }
            att[0].format = im.format;
            att[0].finalLayout = shadow ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                        : VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
            att[1].format = swap.SurfaceFormat.format;
            att[1].finalLayout =
                mirror ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
            VkAttachmentReference z{0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL},
                color{1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            VkAttachmentReference resolve{2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
            VkSubpassDescription sub{};
            sub.pDepthStencilAttachment = &z;
            if (!shadow) {
                sub.colorAttachmentCount = 1;
                sub.pColorAttachments = &color;
            }
            if (multisample) {
                att[2] = att[1];
                att[2].samples = VK_SAMPLE_COUNT_1_BIT;
                att[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
                att[1].finalLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
                att[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
                sub.pResolveAttachments = &resolve;
            }
            VkSubpassDependency dep{0,
                                    VK_SUBPASS_EXTERNAL,
                                    VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                                        VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                                    VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                                    VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                                    VK_ACCESS_SHADER_READ_BIT,
                                    0};
            VkRenderPassCreateInfo rp{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
            rp.attachmentCount = count;
            rp.pAttachments = att;
            rp.subpassCount = 1;
            rp.pSubpasses = &sub;
            if (mirror) {
                dep.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
                dep.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            }
            if (shadow || mirror) {
                rp.dependencyCount = 1;
                rp.pDependencies = &dep;
            }
            check(vkCreateRenderPass(device, &rp, nullptr, &pass));
        }
        frames.resize(shadow || mirror ? 1 : swap.ImageCount);
        for (size_t i = 0; i < frames.size(); ++i) {
            auto back = shadow ? VK_NULL_HANDLE : swap.Frames[i].BackbufferView;
            VkImageView views[] = {view, multisample || mirror ? msView : back, back};
            VkFramebufferCreateInfo fb{
                VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, nullptr, 0, pass, count, views, w, h, 1};
            check(vkCreateFramebuffer(device, &fb, nullptr, &frames[i]));
        }
    }
} scene, shadow, reflection;
VkBuffer buffer;
VkDeviceMemory memory;
Vertex *mapped;
uint32_t staticCount;
constexpr size_t spare = 40000 + meadowSize * meadowSize * grassClumpsPerCell * 6;
VkShaderModule shader(const char *file) {
    std::ifstream f(file, std::ios::binary | std::ios::ate);
    if (!f)
        throw std::runtime_error(file);
    std::vector<uint32_t> data(size_t(f.tellg()) / 4);
    f.seekg(0);
    f.read((char *)data.data(), data.size() * 4);
    VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, nullptr, 0, data.size() * 4,
                                  data.data()};
    VkShaderModule mod;
    check(vkCreateShaderModule(device, &info, nullptr, &mod));
    return mod;
}
void makePine() {
    constexpr int levels = 8;
    auto pixels = pinePixels();
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = pixels.size() * 8;
    bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    VkBuffer staging;
    check(vkCreateBuffer(device, &bi, nullptr, &staging));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, staging, &req);
    auto ram = allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    check(vkBindBufferMemory(device, staging, ram, 0));
    void *data;
    check(vkMapMemory(device, ram, 0, bi.size, 0, &data));
    VkBufferImageCopy regions[levels]{};
    size_t offset = 0;
    for (int i = 0; i < levels; i++) {
        uint32_t w = 512u >> i, h = 1024u >> i;
        regions[i].bufferOffset = offset;
        regions[i].imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, uint32_t(i), 0, 1};
        regions[i].imageExtent = {w, h, 1};
        memcpy(static_cast<char *>(data) + offset, pixels.data(), w * h * 4);
        offset += w * h * 4;
        for (unsigned y = 0; y < h; y += 2)
            for (unsigned x = 0; x < w; x += 2) {
                auto p = &pixels[y * w + x];
                pixels[y * w / 4 + x / 2] =
                    (glm::uvec4(p[0]) + glm::uvec4(p[1]) + glm::uvec4(p[w]) + glm::uvec4(p[w + 1])) / 4u;
            }
    }
    vkUnmapMemory(device, ram);
    VkImageCreateInfo im{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    im.imageType = VK_IMAGE_TYPE_2D;
    im.format = VK_FORMAT_R8G8B8A8_UNORM;
    im.extent = regions[0].imageExtent;
    im.mipLevels = levels;
    im.arrayLayers = 1;
    im.samples = VK_SAMPLE_COUNT_1_BIT;
    im.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    check(vkCreateImage(device, &im, nullptr, &pine));
    vkGetImageMemoryRequirements(device, pine, &req);
    pineMemory = allocate(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkBindImageMemory(device, pine, pineMemory, 0));
    auto cmd = swap.Frames[0].CommandBuffer;
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    check(vkBeginCommandBuffer(cmd, &begin));
    VkImageMemoryBarrier bar{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    bar.image = pine;
    bar.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, levels, 0, 1};
    bar.srcQueueFamilyIndex = bar.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    bar.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    bar.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &bar);
    vkCmdCopyBufferToImage(cmd, staging, pine, bar.newLayout, levels, regions);
    bar.oldLayout = bar.newLayout;
    bar.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    bar.srcAccessMask = bar.dstAccessMask;
    bar.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &bar);
    check(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
    check(vkQueueWaitIdle(queue));
    vkDestroyBuffer(device, staging, nullptr);
    vkFreeMemory(device, ram, nullptr);
    VkImageViewCreateInfo iv{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    iv.image = pine;
    iv.viewType = VK_IMAGE_VIEW_TYPE_2D;
    iv.format = im.format;
    iv.subresourceRange = bar.subresourceRange;
    check(vkCreateImageView(device, &iv, nullptr, &pineView));
    VkSamplerCreateInfo sm{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sm.minFilter = sm.magFilter = VK_FILTER_LINEAR;
    sm.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sm.maxLod = levels - 1;
    sm.addressModeU = sm.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    check(vkCreateSampler(device, &sm, nullptr, &pineSampler));
}
void pipelines() {
    makePine();
    VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr},
        {2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr}};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, nullptr, 0, 3,
                                       bindings};
    check(vkCreateDescriptorSetLayout(device, &dl, nullptr, &setLayout));
    VkDescriptorPoolSize size{bindings[0].descriptorType, 6};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, nullptr, 0, 2, 1, &size};
    check(vkCreateDescriptorPool(device, &dp, nullptr, &pool));
    VkDescriptorSetAllocateInfo sa{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, nullptr, pool, 1,
                                   &setLayout};
    check(vkAllocateDescriptorSets(device, &sa, &set));
    check(vkAllocateDescriptorSets(device, &sa, &reflectedSet));
    VkSamplerCreateInfo sm{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sm.minFilter = sm.magFilter = VK_FILTER_LINEAR;
    sm.compareEnable = true;
    sm.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    check(vkCreateSampler(device, &sm, nullptr, &sampler));
    VkDescriptorImageInfo images[] = {
        {sampler, shadow.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {pineSampler, pineView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
        {pineSampler, reflection.msView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
    VkWriteDescriptorSet write{
        VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, set, 0, 0, 3, bindings[0].descriptorType, images};
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    // Never sample the mirror while writing to it.
    images[2] = images[1];
    write.dstSet = reflectedSet;
    vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
    VkPushConstantRange range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Camera)};
    VkPipelineLayoutCreateInfo pl{
        VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, nullptr, 0, 1, &setLayout, 1, &range};
    check(vkCreatePipelineLayout(device, &pl, nullptr, &layout));
    VkPipelineShaderStageCreateInfo stages[] = {
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT,
         shader(SHADERS "scene.vert.spv"), "main"},
        {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT,
         shader(SHADERS "scene.frag.spv"), "main"}};
    VkVertexInputBindingDescription vb{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, 0},
                                                 {1, 0, VK_FORMAT_R32G32B32_SFLOAT, 12},
                                                 {2, 0, VK_FORMAT_R32G32B32_SFLOAT, 24},
                                                 {3, 0, VK_FORMAT_R32_SFLOAT, 36}};
    VkPipelineVertexInputStateCreateInfo vi{
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, nullptr, 0, 1, &vb, 4, attrs};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
                                              nullptr, 0, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST};
    VkPipelineViewportStateCreateInfo vs{
        VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, nullptr, 0, 1, nullptr, 1};
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
    ds.depthTestEnable = ds.depthWriteEnable = true;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VkPipelineColorBlendAttachmentState ba{};
    ba.colorWriteMask = 15;
    VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    blend.pAttachments = &ba;
    VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyn{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, nullptr, 0, 2,
                                         states};
    VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    info.pStages = stages;
    info.pVertexInputState = &vi;
    info.pInputAssemblyState = &ia;
    info.pViewportState = &vs;
    info.pRasterizationState = &rs;
    info.pMultisampleState = &ms;
    info.pDepthStencilState = &ds;
    info.pColorBlendState = &blend;
    info.pDynamicState = &dyn;
    info.layout = layout;
    for (auto target : {&scene, &reflection, &shadow}) {
        ms.rasterizationSamples = target == &scene ? samples : VK_SAMPLE_COUNT_1_BIT;
        blend.attachmentCount = target == &shadow ? 0 : 1;
        if (target == &shadow) {
            vkDestroyShaderModule(device, stages[1].module, nullptr);
            stages[1].module = shader(SHADERS "depth.frag.spv");
        }
        info.stageCount = 2;
        info.renderPass = target->pass;
        check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &target->pipeline));
        if (target == &scene) {
            ds.depthWriteEnable = false;
            ba.blendEnable = true;
            ba.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
            ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
            ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
            check(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &particles));
            ds.depthWriteEnable = true;
            ba.blendEnable = false;
        }
    }
    for (auto &s : stages)
        vkDestroyShaderModule(device, s.module, nullptr);
}
void resize(int w, int h) {
    check(vkDeviceWaitIdle(device));
    if (scene.depth)
        scene.release();
    ImGui_ImplVulkanH_CreateOrResizeWindow(instance, gpu, device, &swap, family, nullptr, w, h, 2);
    scene.create(false, swap.Width, swap.Height);
}
void freeBuffer() {
    if (!buffer)
        return;
    vkUnmapMemory(device, memory);
    vkDestroyBuffer(device, buffer, nullptr);
    vkFreeMemory(device, memory, nullptr);
}
} // namespace
Renderer::Renderer(bool hidden) {
    if (!glfwInit() || !glfwVulkanSupported())
        throw std::runtime_error("A Vulkan driver and desktop display are required");
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_VISIBLE, !hidden);
    window = glfwCreateWindow(1280, 720, "RIDGELINE  /  Alpine Circuit", nullptr, nullptr);
    if (!window)
        throw std::runtime_error("Cannot open window");
    VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.ppEnabledExtensionNames = glfwGetRequiredInstanceExtensions(&ci.enabledExtensionCount);
    check(vkCreateInstance(&ci, nullptr, &instance));
    check(glfwCreateWindowSurface(instance, window, nullptr, &swap.Surface));
    gpu = ImGui_ImplVulkanH_SelectPhysicalDevice(instance);
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(gpu, &properties);
    auto &limits = properties.limits;
    if (limits.framebufferDepthSampleCounts & limits.framebufferColorSampleCounts & VK_SAMPLE_COUNT_4_BIT)
        samples = VK_SAMPLE_COUNT_4_BIT;
    family = ImGui_ImplVulkanH_SelectQueueFamilyIndex(gpu);
    VkBool32 supported;
    check(vkGetPhysicalDeviceSurfaceSupportKHR(gpu, family, swap.Surface, &supported));
    if (!supported)
        throw std::runtime_error("GPU cannot present to this display");
    float priority = 1;
    VkDeviceQueueCreateInfo qi{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, nullptr, 0, family, 1, &priority};
    const char *ext = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    VkDeviceCreateInfo di{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
    di.queueCreateInfoCount = 1;
    di.pQueueCreateInfos = &qi;
    di.enabledExtensionCount = 1;
    di.ppEnabledExtensionNames = &ext;
    check(vkCreateDevice(gpu, &di, nullptr, &device));
    vkGetDeviceQueue(device, family, 0, &queue);
    VkFormat formats[] = {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM};
    swap.SurfaceFormat = ImGui_ImplVulkanH_SelectSurfaceFormat(gpu, swap.Surface, formats, 2,
                                                               VK_COLOR_SPACE_SRGB_NONLINEAR_KHR);
    swap.PresentMode = VK_PRESENT_MODE_FIFO_KHR;
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    resize(w, h);
    shadow.create(true, resolution, resolution);
    reflection.create(false, mirrorSize.width, mirrorSize.height, true);
    pipelines();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplGlfw_InitForVulkan(window, true);
    ImGui_ImplVulkan_InitInfo init{};
    init.Instance = instance;
    init.PhysicalDevice = gpu;
    init.Device = device;
    init.QueueFamily = family;
    init.Queue = queue;
    init.DescriptorPoolSize = 64;
    init.RenderPass = scene.pass;
    init.MinImageCount = 2;
    init.ImageCount = swap.ImageCount;
    init.MSAASamples = samples;
    init.CheckVkResultFn = check;
    ImGui_ImplVulkan_Init(&init);
}
void Renderer::upload(const Mesh &mesh) {
    freeBuffer();
    staticCount = mesh.size();
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    bi.size = (staticCount + spare) * sizeof(Vertex);
    bi.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    check(vkCreateBuffer(device, &bi, nullptr, &buffer));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buffer, &req);
    memory = allocate(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    check(vkBindBufferMemory(device, buffer, memory, 0));
    void *ptr;
    check(vkMapMemory(device, memory, 0, bi.size, 0, &ptr));
    mapped = static_cast<Vertex *>(ptr);
    std::copy(mesh.begin(), mesh.end(), mapped);
}
void Renderer::draw(const Camera &camera, const Mesh &car, bool showWorld, const Mesh &dust) {
    if (car.size() + dust.size() > spare)
        throw std::runtime_error("Dynamic mesh too large");
    std::copy(car.begin(), car.end(), mapped + staticCount);
    std::copy(dust.begin(), dust.end(), mapped + staticCount + car.size());
    int w, h;
    glfwGetFramebufferSize(window, &w, &h);
    if (!w || !h)
        return;
    if (w != swap.Width || h != swap.Height)
        resize(w, h);
    auto sem = swap.FrameSemaphores[swap.SemaphoreIndex];
    auto r = vkAcquireNextImageKHR(device, swap.Swapchain, UINT64_MAX, sem.ImageAcquiredSemaphore,
                                   VK_NULL_HANDLE, &swap.FrameIndex);
    if (r == VK_ERROR_OUT_OF_DATE_KHR) {
        resize(w, h);
        return;
    }
    check(r);
    auto &frame = swap.Frames[swap.FrameIndex];
    auto cmd = frame.CommandBuffer;
    check(vkResetCommandPool(device, frame.CommandPool, 0));
    VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
    check(vkBeginCommandBuffer(cmd, &begin));
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &offset);
    bool reflect = showWorld && camera.effects.y > 0;
    for (auto target : {&shadow, &reflection, &scene}) {
        bool depth = target == &shadow;
        bool mirror = target == &reflection;
        if ((depth && !showWorld) || (mirror && !reflect))
            continue;
        Camera cam = camera;
        cam.center.w = mirror ? -1 : depth;
        if (mirror) {
            cam.vp[1] *= -1;
            cam.eye.y *= -1;
        }
        VkClearValue clear[2]{};
        clear[0].depthStencil.depth = 1;
        VkExtent2D extent = depth    ? VkExtent2D{resolution, resolution}
                            : mirror ? mirrorSize
                                     : VkExtent2D{uint32_t(w), uint32_t(h)};
        VkRenderPassBeginInfo pass{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO,
                                   nullptr,
                                   target->pass,
                                   target->frames[depth || mirror ? 0 : swap.FrameIndex],
                                   {{0, 0}, extent},
                                   depth ? 1u : 2u,
                                   clear};
        vkCmdBeginRenderPass(cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport view{0, 0, float(extent.width), float(extent.height), 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &view);
        vkCmdSetScissor(cmd, 0, 1, &pass.renderArea);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, target->pipeline);
        auto descriptor = target == &scene && reflect ? set : reflectedSet;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptor, 0, nullptr);
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                           sizeof(cam), &cam);
        if (showWorld)
            vkCmdDraw(cmd, staticCount + car.size(), 1, 0, 0);
        if (target == &scene && showWorld && !dust.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particles);
            vkCmdDraw(cmd, dust.size(), 1, staticCount + car.size(), 0);
        }
        if (target == &scene)
            ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
        vkCmdEndRenderPass(cmd);
    }
    check(vkEndCommandBuffer(cmd));
    VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{
        VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 1, &sem.ImageAcquiredSemaphore, &wait, 1, &cmd, 1,
        &sem.RenderCompleteSemaphore};
    check(vkQueueSubmit(queue, 1, &submit, VK_NULL_HANDLE));
    VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR,
                             nullptr,
                             1,
                             &sem.RenderCompleteSemaphore,
                             1,
                             &swap.Swapchain,
                             &swap.FrameIndex};
    r = vkQueuePresentKHR(queue, &present);
    // A single frame owns the shared depth images and mapped vehicle vertices.
    check(vkQueueWaitIdle(queue));
    swap.SemaphoreIndex = (swap.SemaphoreIndex + 1) % swap.SemaphoreCount;
    if (r == VK_ERROR_OUT_OF_DATE_KHR)
        resize(w, h);
    else
        check(r);
}
Renderer::~Renderer() {
    vkDeviceWaitIdle(device);
    ImGui_ImplVulkan_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    freeBuffer();
    vkDestroyPipeline(device, particles, nullptr);
    for (auto target : {&scene, &reflection, &shadow}) {
        target->release();
        vkDestroyPipeline(device, target->pipeline, nullptr);
        vkDestroyRenderPass(device, target->pass, nullptr);
    }
    vkDestroyPipelineLayout(device, layout, nullptr);
    vkDestroyDescriptorPool(device, pool, nullptr);
    vkDestroyDescriptorSetLayout(device, setLayout, nullptr);
    vkDestroySampler(device, sampler, nullptr);
    vkDestroySampler(device, pineSampler, nullptr);
    vkDestroyImageView(device, pineView, nullptr);
    vkDestroyImage(device, pine, nullptr);
    vkFreeMemory(device, pineMemory, nullptr);
    ImGui_ImplVulkanH_DestroyWindow(instance, device, &swap, nullptr);
    vkDestroyDevice(device, nullptr);
    vkDestroyInstance(instance, nullptr);
    glfwDestroyWindow(window);
    glfwTerminate();
}
