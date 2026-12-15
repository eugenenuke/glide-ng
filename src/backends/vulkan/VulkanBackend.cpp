#include "VulkanBackend.h"

#if defined(_WIN32)
#include <windows.h>
#endif

#include <algorithm>
#include <cstring>
#include <sstream>
#include <vector>

#include "core/Logger.h"
#include "core/TextureManager.h"

#if defined(_WIN32)
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE
#endif

namespace GlideWrapper {

#if defined(_WIN32)
namespace {
PFN_vkGetInstanceProcAddr LoadWin32VulkanProcAddr() {
  static std::mutex s_vkLoadMutex;
  static HMODULE s_vkModule = nullptr;
  static PFN_vkGetInstanceProcAddr s_gipa = nullptr;
  static bool s_attempted = false;

  std::lock_guard<std::mutex> lock(s_vkLoadMutex);
  if (!s_attempted) {
    s_attempted = true;
    s_vkModule = LoadLibraryA("vulkan-1.dll");
    if (s_vkModule) {
      s_gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
          reinterpret_cast<void*>(
              GetProcAddress(s_vkModule, "vkGetInstanceProcAddr")));
      if (s_gipa) {
        VULKAN_HPP_DEFAULT_DISPATCHER.init(s_gipa);
      }
    }
  }
  return s_gipa;
}
}  // namespace
#endif


void Logger::LogHostVulkanCapabilities() {
  if (GetLevel() < LogLevel::INFO) return;

  try {
#if defined(_WIN32)
    PFN_vkGetInstanceProcAddr gipa = LoadWin32VulkanProcAddr();
    if (!gipa) {
      Log(LogLevel::WARN, "Startup",
          "Vulkan Host Polling unavailable: vulkan-1.dll not found.");
      return;
    }
#if defined(VULKAN_HPP_DISPATCH_LOADER_DYNAMIC_TYPE)
    VULKAN_HPP_DISPATCH_LOADER_DYNAMIC_TYPE localDisp(gipa);
#else
    vk::DispatchLoaderDynamic localDisp(gipa);
#endif
    vk::ApplicationInfo appInfo("glide-ng", 1, "glide-ng", 1,
                                VK_API_VERSION_1_2);
    vk::InstanceCreateInfo createInfo({}, &appInfo);
    auto instance = vk::createInstanceUnique(createInfo, nullptr, localDisp);
    localDisp.init(*instance);
    std::vector<vk::PhysicalDevice> devices =
        instance->enumeratePhysicalDevices(localDisp);
#else
    vk::ApplicationInfo appInfo("glide-ng", 1, "glide-ng", 1,
                                VK_API_VERSION_1_2);
    vk::InstanceCreateInfo createInfo({}, &appInfo);

    vk::UniqueInstance instance = vk::createInstanceUnique(createInfo);
    std::vector<vk::PhysicalDevice> devices =
        instance->enumeratePhysicalDevices();
#endif

    std::ostringstream ss;
    ss << "\n--- Host Vulkan Execution Adapters Discovered ---\n";
    for (size_t i = 0; i < devices.size(); ++i) {
#if defined(_WIN32)
      vk::PhysicalDeviceProperties props = devices[i].getProperties(localDisp);
#else
      vk::PhysicalDeviceProperties props = devices[i].getProperties();
#endif
      ss << "  Adapter [" << i << "] : " << props.deviceName.data() << "\n"
         << "    API Version : " << VK_VERSION_MAJOR(props.apiVersion) << "."
         << VK_VERSION_MINOR(props.apiVersion) << "."
         << VK_VERSION_PATCH(props.apiVersion) << "\n"
         << "    Device Type : " << vk::to_string(props.deviceType) << "\n";
    }
    ss << "-------------------------------------------------";
    Log(LogLevel::INFO, "Startup", ss.str());
  } catch (const std::exception& e) {
    Log(LogLevel::WARN, "Startup",
        std::string("Vulkan Host Polling unavailable: ") + e.what());
  }
}


bool VulkanBackend::Initialize(const WrapperConfig& config) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_initialized) return true;

  GLIDE_LOG(INFO, "Vulkan",
            "Initializing Hybrid hardware Vulkan GPU context...");
  m_config = config;
  m_detachedDeadWaylandWsi = false;
  m_msaaSamples = config.msaaSamples;
  for (int i = 0; i < 256; ++i) {
    m_lutR[i] = static_cast<uint8_t>(i);
    m_lutG[i] = static_cast<uint8_t>(i);
    m_lutB[i] = static_cast<uint8_t>(i);
  }
  m_useGammaLut = false;
  m_gammaLutDirty = true;

#if defined(_WIN32)
  if (!LoadWin32VulkanProcAddr()) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "Failed to load vulkan-1.dll or vkGetInstanceProcAddr.");
    return false;
  }
#endif

  Logger::GetInstance().LogHostVulkanCapabilities();

  if (!CreateInstance()) return false;
  if (!SelectPhysicalDevice()) return false;

  // Prefer full 32-bit float depth+stencil over packed D24S8: preserves 32-bit
  // precision across vendors and avoids ~8 ms vkCmdCopyImageToBuffer(eDepth)
  // driver conversion stalls on NVIDIA packed D24_UNORM_S8_UINT (~0.23 ms on D32S8).
  m_depthFormat = vk::Format::eD32Sfloat;
  for (vk::Format cand :
       {vk::Format::eD32SfloatS8Uint, vk::Format::eD24UnormS8Uint}) {
    auto fp = m_physicalDevice.getFormatProperties(cand);
    if (fp.optimalTilingFeatures &
        vk::FormatFeatureFlagBits::eDepthStencilAttachment) {
      m_depthFormat = cand;
      break;
    }
  }

  // Resolve and clamp MSAA sample count based on physical device limits
  m_msaaSamples = ResolveEffectiveMsaaSamples_Locked();

  if (!CreateLogicalDevice()) return false;
  m_texMemoryPool.Initialize(m_device.get());

  // Create descriptor set layout
  std::array<vk::DescriptorSetLayoutBinding, 2> bindings = {
      vk::DescriptorSetLayoutBinding(
          0, vk::DescriptorType::eCombinedImageSampler, 1,
          vk::ShaderStageFlagBits::eFragment, nullptr),
      vk::DescriptorSetLayoutBinding(
          1, vk::DescriptorType::eCombinedImageSampler, 1,
          vk::ShaderStageFlagBits::eFragment, nullptr)};
  vk::DescriptorSetLayoutCreateInfo layoutInfo(
      {}, static_cast<uint32_t>(bindings.size()), bindings.data());
  m_descriptorSetLayout = m_device->createDescriptorSetLayoutUnique(layoutInfo);

  // Create initial texture descriptor pool (overflow pools allocated on demand
  // inside GetOrCreateDescriptorSet so dual-TMU / long sessions never exhaust
  // pool capacity or throw uncaught vk::OutOfPoolMemoryError).
  m_descriptorPools.clear();
  m_activeDescriptorPoolIdx = CreateTextureDescriptorPool_Locked();
  vk::DescriptorPool initialDescPool =
      m_descriptorPools[m_activeDescriptorPoolIdx].pool.get();

  // Create 1x1 dummy white texture
  {
    uint32_t whitePixel = 0xFFFFFFFF;

    vk::ImageCreateInfo imgInfo(
        {}, vk::ImageType::e2D, vk::Format::eB8G8R8A8Unorm,
        vk::Extent3D(1, 1, 1), 1, 1, vk::SampleCountFlagBits::e1,
        vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eSampled |
            vk::ImageUsageFlagBits::eTransferDst);
    m_dummyTexture.image = m_device->createImageUnique(imgInfo);

    auto memReqs =
        m_device->getImageMemoryRequirements(m_dummyTexture.image.get());
    uint32_t typeIndex = FindMemoryType(
        memReqs.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal);
    m_dummyTexture.memory = m_texMemoryPool.Allocate(memReqs, typeIndex);
    m_device->bindImageMemory(m_dummyTexture.image.get(),
                              m_dummyTexture.memory.memory(),
                              m_dummyTexture.memory.offset());

    // Create staging buffer for 4 bytes
    vk::BufferCreateInfo stagingInfo({}, 4,
                                     vk::BufferUsageFlagBits::eTransferSrc);
    auto stagingBuffer = m_device->createBufferUnique(stagingInfo);
    auto stagingReqs =
        m_device->getBufferMemoryRequirements(stagingBuffer.get());
    uint32_t stagingTypeIndex =
        FindMemoryType(stagingReqs.memoryTypeBits,
                       vk::MemoryPropertyFlagBits::eHostVisible |
                           vk::MemoryPropertyFlagBits::eHostCoherent);
    vk::MemoryAllocateInfo stagingAlloc(stagingReqs.size, stagingTypeIndex);
    auto stagingMemory = m_device->allocateMemoryUnique(stagingAlloc);
    m_device->bindBufferMemory(stagingBuffer.get(), stagingMemory.get(), 0);

    void* mapped = m_device->mapMemory(stagingMemory.get(), 0, 4);
    std::memcpy(mapped, &whitePixel, 4);
    m_device->unmapMemory(stagingMemory.get());

    // Command buffer for one-time upload
    vk::CommandBufferAllocateInfo cmdAlloc(m_commandPools[0].get(),
                                           vk::CommandBufferLevel::ePrimary, 1);
    auto cmds = m_device->allocateCommandBuffersUnique(cmdAlloc);
    auto cmd = std::move(cmds[0]);

    cmd->begin(vk::CommandBufferBeginInfo(
        vk::CommandBufferUsageFlagBits::eOneTimeSubmit));

    vk::ImageSubresourceRange range(vk::ImageAspectFlagBits::eColor, 0, 1, 0,
                                    1);
    TransitionImageLayout(cmd.get(), m_dummyTexture.image.get(),
                          vk::ImageLayout::eUndefined,
                          vk::ImageLayout::eTransferDstOptimal, range);

    vk::BufferImageCopy region;
    region.imageSubresource =
        vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1);
    region.imageExtent = vk::Extent3D(1, 1, 1);
    cmd->copyBufferToImage(stagingBuffer.get(), m_dummyTexture.image.get(),
                           vk::ImageLayout::eTransferDstOptimal, 1, &region);

    TransitionImageLayout(cmd.get(), m_dummyTexture.image.get(),
                          vk::ImageLayout::eTransferDstOptimal,
                          vk::ImageLayout::eShaderReadOnlyOptimal, range);

    cmd->end();

    vk::SubmitInfo submit(0, nullptr, nullptr, 1, &cmd.get());
    m_graphicsQueue.submit(submit, {});
    m_device->waitIdle();

    // Image View
    vk::ImageViewCreateInfo viewInfo(
        {}, m_dummyTexture.image.get(), vk::ImageViewType::e2D,
        vk::Format::eB8G8R8A8Unorm, {},
        {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
    m_dummyTexture.imageView = m_device->createImageViewUnique(viewInfo);

    // Sampler
    vk::SamplerCreateInfo samplerInfo;
    samplerInfo.magFilter = vk::Filter::eNearest;
    samplerInfo.minFilter = vk::Filter::eNearest;
    samplerInfo.addressModeU = vk::SamplerAddressMode::eRepeat;
    samplerInfo.addressModeV = vk::SamplerAddressMode::eRepeat;
    samplerInfo.addressModeW = vk::SamplerAddressMode::eRepeat;
    samplerInfo.mipmapMode = vk::SamplerMipmapMode::eNearest;
    m_dummySampler = m_device->createSamplerUnique(samplerInfo);

    // Descriptor Set
    vk::DescriptorSetAllocateInfo setAlloc(initialDescPool, 1,
                                           &m_descriptorSetLayout.get());
    auto sets = m_device->allocateDescriptorSets(setAlloc);
    m_dummyDescriptorSet = sets[0];
    ++m_descriptorPools[m_activeDescriptorPoolIdx].allocatedSets;

    std::array<vk::DescriptorImageInfo, 2> imageInfos = {
        vk::DescriptorImageInfo(m_dummySampler.get(),
                                m_dummyTexture.imageView.get(),
                                vk::ImageLayout::eShaderReadOnlyOptimal),
        vk::DescriptorImageInfo(m_dummySampler.get(),
                                m_dummyTexture.imageView.get(),
                                vk::ImageLayout::eShaderReadOnlyOptimal)};
    std::array<vk::WriteDescriptorSet, 2> descriptorWrites = {
        vk::WriteDescriptorSet(m_dummyDescriptorSet, 0, 0, 1,
                               vk::DescriptorType::eCombinedImageSampler,
                               &imageInfos[0], nullptr, nullptr),
        vk::WriteDescriptorSet(m_dummyDescriptorSet, 1, 0, 1,
                               vk::DescriptorType::eCombinedImageSampler,
                               &imageInfos[1], nullptr, nullptr)};
    m_device->updateDescriptorSets(
        static_cast<uint32_t>(descriptorWrites.size()), descriptorWrites.data(),
        0, nullptr);

    GLIDE_LOG(INFO, "Vulkan", "Created 1x1 dummy white texture.");
  }

  if (!CreateRenderPass()) return false;

  m_initialized = true;
  GLIDE_LOG(INFO, "Vulkan", "Vulkan GPU context established successfully.");
  return true;
}

void VulkanBackend::Shutdown() {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_initialized) return;

  GLIDE_LOG(INFO, "Vulkan", "Shutting down Hybrid Vulkan context.");

  // 1. Force-detach window resources first (handles active frame command
  // buffer, SDL, etc.)
  if (m_device) {
    m_device->waitIdle();
  }
  DetachWindow_Locked(lock);
  DestroyHudResources_Locked();
  DestroyCrtPresentResources_Locked();
  DestroyGammaPresentResources_Locked();
  DestroyLfbOverlayResources_Locked();
  DestroyMsaaCopyResources_Locked();
  ReclaimRetiredResources_Locked(0);
  ReclaimRetiredResources_Locked(1);

  // Clear sampler and descriptor caches after GPU is idle
  m_samplerCache.clear();
  m_descriptorCache.clear();
  m_viewToDescriptorKeys.clear();

  // 2. Explicitly destroy all device-owned pipelines, shaders, and caches
  m_pipelineCache.clear();
  m_pipelineLayout.reset();
  m_vertShaderModule.reset();
  m_fragShaderModule.reset();
  m_fragShaderModuleDualSrc.reset();
  m_fragShaderModuleWBuf.reset();
  m_fragShaderModuleDualSrcWBuf.reset();

  // Reset descriptor layout, pool, and textures
  m_vulkanTextures[0].clear();
  m_vulkanTextures[1].clear();
  m_liveContentMap.clear();
  ClearTexturePool_Locked(/*evictDescriptors=*/false);
  m_dummyTexture.imageView.reset();
  m_dummySampler.reset();
  m_dummyTexture.memory.reset();
  m_dummyTexture.image.reset();
  m_texMemoryPool.Reset();
  m_dummyDescriptorSet = vk::DescriptorSet{};
  m_descriptorPools.clear();
  m_activeDescriptorPoolIdx = 0;
  m_descriptorSetLayout.reset();

  // 3. Explicitly destroy all device-owned buffers and memories
  m_vertexBuffer.reset();
  m_vertexBufferMemory.reset();
  InvalidateLfbReadCache_Locked(0);
  InvalidateLfbReadCache_Locked(1);
  InvalidateAuxDepthShadow_Locked();
  for (int i = 0; i < 2; ++i) {
    m_headlessPixelBuffers[i].reset();
    m_headlessPixelMemories[i].reset();
    m_headlessPixelCached[i] = false;
    m_headlessPixelCoherent[i] = true;
  }

  // 4. Explicitly destroy all device-owned image resources (Double-Buffered)
  m_gammaPresentBoundSrcView[0] = vk::ImageView{};
  m_gammaPresentBoundSrcView[1] = vk::ImageView{};
  for (int i = 0; i < 2; ++i) {
    m_singleSampleFramebuffers[i].reset();
    m_headlessFramebuffers[i].reset();
    m_headlessImageViews[i].reset();
    m_headlessImageMemories[i].reset();
    m_headlessImages[i].reset();
  }

  m_depthSampleView.reset();
  m_depthSampleable = false;
  m_auxDepthPackDescDirty = true;
  m_depthImageView.reset();
  m_depthImageMemory.reset();
  m_depthImage.reset();

  // Explicitly destroy MSAA resources
  for (int i = 0; i < 2; ++i) {
    m_msaaColorImageViews[i].reset();
    m_msaaColorImageMemories[i].reset();
    m_msaaColorImages[i].reset();
  }
  m_msaaDepthSampleView.reset();
  m_msaaDepthImageView.reset();
  m_msaaDepthImageMemory.reset();
  m_msaaDepthImage.reset();
  m_msaaDepthSampleable = false;
  m_msaaDepthDirty = false;

  m_rttSaveImage.reset();
  m_rttSaveImageMemory.reset();
  m_rttSaveWidth = 0;
  m_rttSaveHeight = 0;
  m_rttSaveImageInitialized = false;

  // Explicitly destroy Swapchain and Presentation Surface resources
  m_swapchainImageViews.clear();
  m_swapchain.reset();
  m_surface.reset();

  // Explicitly destroy presentation synchronization semaphores
  for (int i = 0; i < 2; ++i) {
    m_imageAvailableSemaphores[i].reset();
  }
  m_renderFinishedSemaphores.clear();

  // 2.5. Save persistent Vulkan pipeline cache back to disk!
  if (m_device && m_vkPipelineCache) {
    const std::string& cachePath =
        m_config.vkCachePath.empty() ? std::string(DEFAULT_VK_CACHE_FILE)
                                     : m_config.vkCachePath;

    try {
      auto data = m_device->getPipelineCacheData(m_vkPipelineCache.get());
      if (!data.empty()) {
        std::ofstream cacheFile(cachePath, std::ios::binary | std::ios::trunc);
        if (cacheFile.is_open()) {
          cacheFile.write(reinterpret_cast<const char*>(data.data()),
                          data.size());
          cacheFile.close();
          GLIDE_LOG(INFO, "Vulkan",
                    "Successfully serialized persistent pipeline cache binary ("
                        << data.size() << " bytes) to " << cachePath);
        } else {
          GLIDE_LOG(
              WARN, "Vulkan",
              "Failed to open pipeline cache file for writing: " << cachePath);
        }
      }
    } catch (const std::exception& e) {
      GLIDE_LOG(WARN, "Vulkan",
                "Failed to retrieve or save pipeline cache data: " << e.what());
    }
  }

  // 5. Reset command submission and render pass infrastructure
  // (Double-Buffered)
  m_commandBuffer = nullptr;
  m_primaryCmdHasTexUploads = false;
  for (int i = 0; i < 2; ++i) {
    m_uploadCmdHasWork[i] = false;
    m_uploadCmdNeedsReset[i] = false;
    m_uploadCommandBuffers[i].reset();
    m_commandBuffers[i].reset();
    m_commandPools[i].reset();
    m_fences[i].reset();
  }
  m_midFrameFence.reset();
  m_singleSampleRenderPass.reset();
  m_renderPass.reset();
  m_vkPipelineCache.reset();

  if (m_device && m_texStagingMap) {
    m_device->unmapMemory(m_texStagingMemory.get());
    m_texStagingMap = nullptr;
  }
  m_texStagingBuffer.reset();
  m_texStagingMemory.reset();

  // 6. Now it is 100% safe to destroy the logical device and instance!
  if (m_detachedDeadWaylandWsi) {
    // Mesa WSI binds a wl_proxy wrapper to the host wl_display* and tears it
    // down inside vkDestroyInstance(); skip calling vkDestroyInstance() when
    // SDL already called wl_display_disconnect() to avoid a UAF deadlock/crash.
    m_device.reset();
    (void)m_instance.release();
    m_detachedDeadWaylandWsi = false;
  } else {
    m_device.reset();
    m_instance.reset();
  }

  m_initialized = false;
}

void VulkanBackend::ResetState() {
  std::lock_guard<std::mutex> lock(m_mutex);
  ResetState_Locked();
}

void VulkanBackend::ResetState_Locked() {
  GlideStateTracker::ResetState_Locked();
  m_gammaLutDirty = true;
  m_lfbStaging.ResetPendingAndDirty();
  InvalidateLfbReadCache_Locked(0);
  InvalidateLfbReadCache_Locked(1);
  InvalidateAuxDepthShadow_Locked();
  m_cpuAuxShadow.Reset();
  m_msaaDepthDirty = false;
  m_frontPacer.Reset();
  m_frontFlushTimer.Clear();
  m_pipelineStateDirty = true;
  m_descriptorStateDirty = true;
  m_cachedPipeline = vk::Pipeline{};
  m_cachedDescSet = vk::DescriptorSet{};
  m_boundPipelineInPass = vk::Pipeline{};
  m_boundDescSetInPass = vk::DescriptorSet{};
}


void VulkanBackend::SetDepthState(uint32_t depthMode, uint32_t compareOp,
                                  bool depthMask, int32_t biasLevel) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (depthMode != m_depthMode || compareOp != m_depthCompareOp ||
      depthMask != m_depthMask || biasLevel != m_depthBiasLevel) {
    FlushBatch(true);
    m_cpuAuxShadow.OnDepthModeChange(m_depthMode, depthMode);
    if (depthMode != m_depthMode) {
      InvalidateAuxDepthShadow_Locked();
    }
    if (depthMode != m_depthMode || compareOp != m_depthCompareOp ||
        depthMask != m_depthMask) {
      m_pipelineStateDirty = true;
    }
  }
  GlideStateTracker::SetDepthState_Locked(depthMode, compareOp, depthMask, biasLevel);
}

void VulkanBackend::SetBlendState(uint32_t rgbSrcFactor, uint32_t rgbDstFactor,
                                  uint32_t alphaSrcFactor,
                                  uint32_t alphaDstFactor) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (rgbSrcFactor != m_rgbSrcBlend || rgbDstFactor != m_rgbDstBlend ||
      m_rgbBlendOp != 0u || alphaSrcFactor != m_alphaSrcBlend ||
      alphaDstFactor != m_alphaDstBlend || m_alphaBlendOp != 0u) {
    FlushBatch(true);
    m_pipelineStateDirty = true;
  }
  GlideStateTracker::SetBlendState_Locked(rgbSrcFactor, rgbDstFactor,
                                          alphaSrcFactor, alphaDstFactor);
}

void VulkanBackend::SetBlendStateExt(uint32_t rgbSrcFactor,
                                     uint32_t rgbDstFactor, uint32_t rgbOp,
                                     uint32_t alphaSrcFactor,
                                     uint32_t alphaDstFactor,
                                     uint32_t alphaOp) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t rOp = (rgbOp <= 2u) ? rgbOp : 0u;
  const uint32_t aOp = (alphaOp <= 2u) ? alphaOp : 0u;
  if (rgbSrcFactor != m_rgbSrcBlend || rgbDstFactor != m_rgbDstBlend ||
      rOp != m_rgbBlendOp || alphaSrcFactor != m_alphaSrcBlend ||
      alphaDstFactor != m_alphaDstBlend || aOp != m_alphaBlendOp) {
    FlushBatch(true);
    m_pipelineStateDirty = true;
  }
  GlideStateTracker::SetBlendStateExt_Locked(rgbSrcFactor, rgbDstFactor, rOp,
                                             alphaSrcFactor, alphaDstFactor,
                                             aOp);
}

void VulkanBackend::SetColorCombineExt(uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (packed != m_extColorCombine) {
    FlushBatch(true);
  }
  GlideStateTracker::SetColorCombineExt_Locked(packed);
}

void VulkanBackend::SetAlphaCombineExt(uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (packed != m_extAlphaCombine) {
    FlushBatch(true);
  }
  GlideStateTracker::SetAlphaCombineExt_Locked(packed);
}

void VulkanBackend::SetTexColorCombineExt(uint32_t tmu, uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu < 2 && packed != m_extTexColorCombine[tmu]) {
    FlushBatch(true);
  }
  GlideStateTracker::SetTexColorCombineExt_Locked(tmu, packed);
}

void VulkanBackend::SetTexAlphaCombineExt(uint32_t tmu, uint32_t packed) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu < 2 && packed != m_extTexAlphaCombine[tmu]) {
    FlushBatch(true);
  }
  GlideStateTracker::SetTexAlphaCombineExt_Locked(tmu, packed);
}

void VulkanBackend::SetTmuConstantColor(uint32_t tmu, uint32_t color) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu < 2 && color != m_tmuConstantColor[tmu]) {
    FlushBatch(true);
  }
  GlideStateTracker::SetTmuConstantColor_Locked(tmu, color);
}

void VulkanBackend::SetCullState(uint32_t cullMode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (cullMode != m_cullMode) {
    FlushBatch(true);
    m_pipelineStateDirty = true;
  }
  GlideStateTracker::SetCullState_Locked(cullMode);
}

void VulkanBackend::SetAlphaTestState(uint32_t compareOp, uint32_t refVal) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (compareOp != m_alphaTestOp || refVal != m_alphaTestRefVal) {
    FlushBatch(true);
  }
  GlideStateTracker::SetAlphaTestState_Locked(compareOp, refVal);
  // Note: Emulated in fragment shader via push constants. No pipeline
  // recompilation needed!
}

void VulkanBackend::SetSstOrigin(uint32_t origin) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (origin != m_sstOrigin) {
    FlushBatch(true);
    m_pipelineStateDirty = true;
  }
  GlideStateTracker::SetSstOrigin_Locked(origin);
}

void VulkanBackend::SetClipWindow(uint32_t minX, uint32_t minY, uint32_t maxX,
                                  uint32_t maxY) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (minX != m_clipMinX || minY != m_clipMinY || maxX != m_clipMaxX ||
      maxY != m_clipMaxY) {
    FlushBatch(true);
  }
  GlideStateTracker::SetClipWindow_Locked(minX, minY, maxX, maxY);

  if (m_initialized && m_device && m_inRenderPass) {
    vk::Rect2D scissor = GetScissorRectVulkan_Locked();
    m_commandBuffer->setScissor(0, 1, &scissor);
  }
}

void VulkanBackend::SetColorMask(bool rgb, bool alpha) {
  SetColorMaskExt(rgb, rgb, rgb, alpha);
}

void VulkanBackend::SetColorMaskExt(bool r, bool g, bool b, bool a) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (r != m_colorMaskR || g != m_colorMaskG || b != m_colorMaskB ||
      a != m_colorMaskAlpha) {
    FlushBatch(true);
    m_pipelineStateDirty = true;
  }
  GlideStateTracker::SetColorMaskExt_Locked(r, g, b, a);
}

void VulkanBackend::SetAAMultiSample(bool enabled) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (enabled == m_aaMultiSample) return;
  const bool oldSingle = ShouldUseSingleSamplePass_Locked();
  FlushBatch(true);
  GlideStateTracker::SetAAMultiSample_Locked(enabled);
  const bool newSingle = ShouldUseSingleSamplePass_Locked();
  if (m_inRenderPass && oldSingle != newSingle) {
    m_commandBuffer->endRenderPass();
    m_inRenderPass = false;
  }
  m_pipelineStateDirty = true;
}

void VulkanBackend::SetTBufferWriteMask(uint32_t mask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (mask == m_tbufferWriteMask) return;
  const bool oldSingle = ShouldUseSingleSamplePass_Locked();
  FlushBatch(true);
  GlideStateTracker::SetTBufferWriteMask_Locked(mask);
  const bool newSingle = ShouldUseSingleSamplePass_Locked();
  if (m_inRenderPass && oldSingle != newSingle) {
    m_commandBuffer->endRenderPass();
    m_inRenderPass = false;
  }
  m_pipelineStateDirty = true;
}

void VulkanBackend::SetStencilMode(bool enabled) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (enabled == m_stencilEnabled) return;
  FlushBatch(true);
  GlideStateTracker::SetStencilMode_Locked(enabled);
  m_pipelineStateDirty = true;
}

void VulkanBackend::SetStencilFunc(uint32_t compareOp, uint8_t refVal,
                                   uint8_t readMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t op = compareOp & 0x7u;
  if (op == m_stencilCompareOp && refVal == m_stencilRef &&
      readMask == m_stencilReadMask) {
    return;
  }
  FlushBatch(true);
  const bool opChanged = (op != m_stencilCompareOp);
  GlideStateTracker::SetStencilFunc_Locked(op, refVal, readMask);
  if (opChanged) {
    m_pipelineStateDirty = true;
  }
}

void VulkanBackend::SetStencilMask(uint8_t writeMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (writeMask == m_stencilWriteMask) return;
  FlushBatch(true);
  GlideStateTracker::SetStencilMask_Locked(writeMask);
}

void VulkanBackend::SetStencilOp(uint32_t failOp, uint32_t zFailOp,
                                 uint32_t zPassOp) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t f = failOp & 0x7u;
  const uint32_t zf = zFailOp & 0x7u;
  const uint32_t zp = zPassOp & 0x7u;
  if (f == m_stencilFailOp && zf == m_stencilZFailOp &&
      zp == m_stencilZPassOp) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetStencilOp_Locked(f, zf, zp);
  m_pipelineStateDirty = true;
}

void VulkanBackend::SetDepthRange(float nearVal, float farVal) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (nearVal != m_depthNear || farVal != m_depthFar) {
    FlushBatch(true);
    InvalidateAuxDepthShadow_Locked();
  }
  GlideStateTracker::SetDepthRange_Locked(nearVal, farVal);
}

void VulkanBackend::SetDitherMode(uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (mode != m_ditherMode) {
    FlushBatch(true);
  }
  GlideStateTracker::SetDitherMode_Locked(mode);
}

void VulkanBackend::SetStippleState(uint32_t mode, uint32_t pattern) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (mode != m_stippleMode || pattern != m_stipplePattern) {
    FlushBatch(true);
  }
  GlideStateTracker::SetStippleState_Locked(mode, pattern);
}

void VulkanBackend::SetConstantColor(uint32_t color) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (color != m_constantColor) {
    FlushBatch(true);
  }
  GlideStateTracker::SetConstantColor_Locked(color);
}

void VulkanBackend::SetRenderBuffer(uint32_t target) {
  std::lock_guard<std::mutex> lock(m_mutex);
  const uint32_t prevTarget = m_activeRenderBuffer;
  if (target != m_activeRenderBuffer) {
    FlushBatch(true);
    if (m_inRenderPass) {
      m_commandBuffer->endRenderPass();
      m_inRenderPass = false;
    }
  }
  GlideStateTracker::SetRenderBuffer_Locked(target);
  if (prevTarget == 0u && target != 0u && m_swapchain && !m_passthruSuspended &&
      m_windowAttached) {
    const auto d = m_frontPacer.OnFrontBufferPassEnd(
        std::chrono::steady_clock::now(), /*canUseAsyncThread=*/true);
    if (d.presentNow) {
      PresentFrontBuffer_Locked(/*fromTimer=*/false);
    } else if (d.armTimer) {
      m_frontFlushTimer.ArmEarlier(d.deadline);
    }
  }
}

void VulkanBackend::SetPixelFormat(uint32_t format) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (format != m_pixelFormatOverride) {
    FlushBatch(true);
  }
  GlideStateTracker::SetPixelFormat_Locked(format);
}

void VulkanBackend::SetCombinerMode(uint32_t colorFunc, uint32_t colorFactor,
                                    uint32_t colorLocal, uint32_t colorOther,
                                    bool colorInvert, uint32_t alphaFunc,
                                    uint32_t alphaFactor, uint32_t alphaLocal,
                                    uint32_t alphaOther, bool alphaInvert) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (colorFunc != m_colorCombinerFunc ||
      colorFactor != m_colorCombinerFactor ||
      colorLocal != m_colorCombinerLocal ||
      colorOther != m_colorCombinerOther ||
      colorInvert != m_colorCombinerInvert ||
      alphaFunc != m_alphaCombinerFunc ||
      alphaFactor != m_alphaCombinerFactor ||
      alphaLocal != m_alphaCombinerLocal ||
      alphaOther != m_alphaCombinerOther ||
      alphaInvert != m_alphaCombinerInvert) {
    FlushBatch(true);
  }
  GlideStateTracker::SetCombinerMode_Locked(colorFunc, colorFactor, colorLocal,
                                     colorOther, colorInvert, alphaFunc,
                                     alphaFactor, alphaLocal, alphaOther,
                                     alphaInvert);
}

void VulkanBackend::SetTexCombinerMode(uint32_t tmu, uint32_t rgbFunc,
                                       uint32_t rgbFactor, uint32_t alphaFunc,
                                       uint32_t alphaFactor, bool rgbInvert,
                                       bool alphaInvert) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu < 2 && (rgbFunc != m_texCombinerRgbFunc[tmu] ||
                  rgbFactor != m_texCombinerRgbFactor[tmu] ||
                  alphaFunc != m_texCombinerAlphaFunc[tmu] ||
                  alphaFactor != m_texCombinerAlphaFactor[tmu] ||
                  rgbInvert != m_texCombinerRgbInvert[tmu] ||
                  alphaInvert != m_texCombinerAlphaInvert[tmu])) {
    FlushBatch(true);
  }
  GlideStateTracker::SetTexCombinerMode_Locked(tmu, rgbFunc, rgbFactor, alphaFunc,
                                        alphaFactor, rgbInvert, alphaInvert);
}

void VulkanBackend::SetSTWHintState(uint32_t hintMask) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (hintMask != m_stwHintMask) {
    FlushBatch(true);
  }
  GlideStateTracker::SetSTWHintState_Locked(hintMask);
}

void VulkanBackend::SetChromakeyMode(uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (mode != m_chromakeyMode) {
    FlushBatch(true);
  }
  GlideStateTracker::SetChromakeyMode_Locked(mode);
}

void VulkanBackend::SetChromakeyValue(uint32_t value) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (value != m_chromakeyValue) {
    FlushBatch(true);
  }
  GlideStateTracker::SetChromakeyValue_Locked(value);
}

void VulkanBackend::SetChromakeyRange(uint32_t minColor, uint32_t maxColor,
                                      uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (minColor != m_chromakeyRangeMin || maxColor != m_chromakeyRangeMax ||
      mode != m_chromakeyRangeMode) {
    FlushBatch(true);
  }
  GlideStateTracker::SetChromakeyRange_Locked(minColor, maxColor, mode);
}

void VulkanBackend::SetTexChromakeyMode(uint32_t tmu, uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2u || m_texChromaMode[tmu] == mode) return;
  FlushBatch(true);
  GlideStateTracker::SetTexChromakeyMode_Locked(tmu, mode);
}

void VulkanBackend::SetTexChromakeyRange(uint32_t tmu, uint32_t minColor,
                                         uint32_t maxColor, uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (tmu >= 2u) return;
  if (m_texChromaMin[tmu] == minColor && m_texChromaMax[tmu] == maxColor &&
      m_texChromaRangeMode[tmu] == mode) {
    return;
  }
  FlushBatch(true);
  GlideStateTracker::SetTexChromakeyRange_Locked(tmu, minColor, maxColor, mode);
}

void VulkanBackend::SetFogMode(uint32_t mode) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (mode != m_fogMode) {
    FlushBatch(true);
  }
  GlideStateTracker::SetFogMode_Locked(mode);
}

void VulkanBackend::SetFogColor(uint32_t color) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (color != m_fogColor) {
    FlushBatch(true);
  }
  GlideStateTracker::SetFogColor_Locked(color);
}

void VulkanBackend::SetFogTable(const uint8_t* table) {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (table && std::memcmp(table, m_fogTable, 64) != 0) {
    FlushBatch(true);
  }
  GlideStateTracker::SetFogTable_Locked(table);
}


void VulkanBackend::PollEvents() {
  std::lock_guard<std::mutex> lock(m_mutex);
  // Safe no-op in Headless, X11Child, and WaylandSubsurface modes; throttled
  // SDL event pumping in StandaloneSDL2 mode.
  m_surfaceHost.PollEvents(/*force=*/false);
}

void VulkanBackend::SstIdle() {
  std::lock_guard<std::mutex> lock(m_mutex);
  if (m_device) {
    // Blocks the host CPU until all submitted GPU commands in all queues have
    // finished execution!
    m_device->waitIdle();
  }
}

// Private Vulkan Setup Helpers (Identical to before)

uint32_t VulkanBackend::FindMemoryType(uint32_t typeFilter,
                                       vk::MemoryPropertyFlags properties) {
  auto memProps = m_physicalDevice.getMemoryProperties();
  for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
    if ((typeFilter & (1 << i)) &&
        (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
      return i;
    }
  }
  GLIDE_LOG(CRITICAL, "Vulkan",
            "No matching physical memory heap type filter found!");
  return 0;
}

uint32_t VulkanBackend::FindHostReadbackMemoryType(uint32_t typeFilter,
                                                   bool& outIsCoherent,
                                                   bool& outIsCached) {
  auto memProps = m_physicalDevice.getMemoryProperties();
  const auto tryFind = [&](vk::MemoryPropertyFlags req,
                           uint32_t& outIdx) -> bool {
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
      if ((typeFilter & (1u << i)) &&
          (memProps.memoryTypes[i].propertyFlags & req) == req) {
        outIdx = i;
        return true;
      }
    }
    return false;
  };

  uint32_t idx = 0;
  if (tryFind(vk::MemoryPropertyFlagBits::eHostVisible |
                  vk::MemoryPropertyFlagBits::eHostCoherent |
                  vk::MemoryPropertyFlagBits::eHostCached,
              idx)) {
    outIsCoherent = true;
    outIsCached = true;
    return idx;
  }
  if (tryFind(vk::MemoryPropertyFlagBits::eHostVisible |
                  vk::MemoryPropertyFlagBits::eHostCached,
              idx)) {
    outIsCoherent = false;
    outIsCached = true;
    return idx;
  }
  outIsCoherent = true;
  outIsCached = false;
  return FindMemoryType(typeFilter, vk::MemoryPropertyFlagBits::eHostVisible |
                                        vk::MemoryPropertyFlagBits::eHostCoherent);
}

void VulkanBackend::TransitionImageLayout(vk::CommandBuffer cmd,
                                          vk::Image image,
                                          vk::ImageLayout oldLayout,
                                          vk::ImageLayout newLayout,
                                          vk::ImageSubresourceRange range) {
  GLIDE_LOG(DEBUG, "Vulkan",
            "TransitionImageLayout: [TRACE] cmd = "
                << (VkCommandBuffer)cmd << ", image = " << (VkImage)image
                << ", oldLayout = " << (int)oldLayout
                << ", newLayout = " << (int)newLayout);
  vk::ImageMemoryBarrier barrier;
  barrier.oldLayout = oldLayout;
  barrier.newLayout = newLayout;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image;
  barrier.subresourceRange = range;

  vk::PipelineStageFlags sourceStage;
  vk::PipelineStageFlags destinationStage;

  if (oldLayout == vk::ImageLayout::eUndefined &&
      newLayout == vk::ImageLayout::eTransferDstOptimal) {
    barrier.srcAccessMask = {};
    barrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
    sourceStage = vk::PipelineStageFlagBits::eTopOfPipe;
    destinationStage = vk::PipelineStageFlagBits::eTransfer;
  } else if (oldLayout == vk::ImageLayout::eTransferDstOptimal &&
             newLayout == vk::ImageLayout::eShaderReadOnlyOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
    barrier.dstAccessMask = vk::AccessFlagBits::eShaderRead;
    sourceStage = vk::PipelineStageFlagBits::eTransfer;
    destinationStage = vk::PipelineStageFlagBits::eFragmentShader;
  } else if (oldLayout == vk::ImageLayout::eShaderReadOnlyOptimal &&
             newLayout == vk::ImageLayout::eTransferDstOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eShaderRead;
    barrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
    sourceStage = vk::PipelineStageFlagBits::eFragmentShader;
    destinationStage = vk::PipelineStageFlagBits::eTransfer;
  } else if (oldLayout == vk::ImageLayout::eTransferDstOptimal &&
             newLayout == vk::ImageLayout::eTransferSrcOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
    barrier.dstAccessMask = vk::AccessFlagBits::eTransferRead;
    sourceStage = vk::PipelineStageFlagBits::eTransfer;
    destinationStage = vk::PipelineStageFlagBits::eTransfer;
  } else if (oldLayout == vk::ImageLayout::eColorAttachmentOptimal &&
             newLayout == vk::ImageLayout::eTransferSrcOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite;
    barrier.dstAccessMask = vk::AccessFlagBits::eTransferRead;
    sourceStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    destinationStage = vk::PipelineStageFlagBits::eTransfer;
  } else if (oldLayout == vk::ImageLayout::eTransferSrcOptimal &&
             newLayout == vk::ImageLayout::eColorAttachmentOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eTransferRead;
    barrier.dstAccessMask = vk::AccessFlagBits::eColorAttachmentWrite |
                            vk::AccessFlagBits::eColorAttachmentRead;
    sourceStage = vk::PipelineStageFlagBits::eTransfer;
    destinationStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
  } else if (oldLayout == vk::ImageLayout::eColorAttachmentOptimal &&
             newLayout == vk::ImageLayout::eTransferDstOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite;
    barrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
    sourceStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    destinationStage = vk::PipelineStageFlagBits::eTransfer;
  } else if (oldLayout == vk::ImageLayout::eTransferDstOptimal &&
             newLayout == vk::ImageLayout::eColorAttachmentOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
    barrier.dstAccessMask = vk::AccessFlagBits::eColorAttachmentWrite |
                            vk::AccessFlagBits::eColorAttachmentRead;
    sourceStage = vk::PipelineStageFlagBits::eTransfer;
    destinationStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
  } else if (oldLayout == vk::ImageLayout::eColorAttachmentOptimal &&
             newLayout == vk::ImageLayout::eShaderReadOnlyOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eColorAttachmentWrite;
    barrier.dstAccessMask = vk::AccessFlagBits::eShaderRead;
    sourceStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    destinationStage = vk::PipelineStageFlagBits::eFragmentShader;
  } else if (oldLayout == vk::ImageLayout::eShaderReadOnlyOptimal &&
             newLayout == vk::ImageLayout::eColorAttachmentOptimal) {
    barrier.srcAccessMask = vk::AccessFlagBits::eShaderRead;
    barrier.dstAccessMask = vk::AccessFlagBits::eColorAttachmentWrite |
                            vk::AccessFlagBits::eColorAttachmentRead;
    sourceStage = vk::PipelineStageFlagBits::eFragmentShader;
    destinationStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
  } else if (oldLayout == vk::ImageLayout::eTransferDstOptimal &&
             newLayout == vk::ImageLayout::ePresentSrcKHR) {
    barrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
    barrier.dstAccessMask = {};
    sourceStage = vk::PipelineStageFlagBits::eTransfer;
    destinationStage = vk::PipelineStageFlagBits::eBottomOfPipe;
  } else if (oldLayout == vk::ImageLayout::eUndefined &&
             newLayout == vk::ImageLayout::ePresentSrcKHR) {
    barrier.srcAccessMask = {};
    barrier.dstAccessMask = {};
    sourceStage = vk::PipelineStageFlagBits::eTopOfPipe;
    destinationStage = vk::PipelineStageFlagBits::eBottomOfPipe;
  } else {
    barrier.srcAccessMask =
        vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
    barrier.dstAccessMask =
        vk::AccessFlagBits::eMemoryRead | vk::AccessFlagBits::eMemoryWrite;
    sourceStage = vk::PipelineStageFlagBits::eAllCommands;
    destinationStage = vk::PipelineStageFlagBits::eAllCommands;
  }

  cmd.pipelineBarrier(sourceStage, destinationStage, {}, 0, nullptr, 0, nullptr,
                      1, &barrier);
}

vk::CommandBuffer& VulkanBackend::BeginUploadCommandBuffer_Locked() {
  auto& uploadCmd = m_uploadCommandBuffers[m_currentFrameSlot].get();
  if (!m_uploadCmdHasWork[m_currentFrameSlot]) {
    if (m_uploadCmdNeedsReset[m_currentFrameSlot]) {
      uploadCmd.reset({});
      m_uploadCmdNeedsReset[m_currentFrameSlot] = false;
    }
    uploadCmd.begin(vk::CommandBufferBeginInfo(
        vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
    m_uploadCmdHasWork[m_currentFrameSlot] = true;
  }
  return uploadCmd;
}

void VulkanBackend::SubmitPendingUploadsAndWaitIdle_Locked() {
  if (!m_device || !m_uploadCmdHasWork[m_currentFrameSlot]) return;
  auto& uploadCmd = m_uploadCommandBuffers[m_currentFrameSlot].get();
  uploadCmd.end();
  vk::SubmitInfo submitInfo(0, nullptr, nullptr, 1, &uploadCmd);
  m_graphicsQueue.submit(submitInfo, {});
  m_device->waitIdle();
  m_uploadCmdHasWork[m_currentFrameSlot] = false;
  m_uploadCmdNeedsReset[m_currentFrameSlot] = true;
}

void VulkanBackend::SubmitMidFrameAndWaitIdle_Locked(bool reopenDrawCmd) {
  if (!m_device || !m_commandBuffer) return;
  if (m_inRenderPass) {
    FlushBatch();
    m_commandBuffer->endRenderPass();
    m_inRenderPass = false;
  }
  m_commandBuffer->end();

  vk::CommandBuffer submitCmds[2];
  uint32_t submitCmdCount = 0;
  if (m_uploadCmdHasWork[m_currentFrameSlot]) {
    auto& uploadCmd = m_uploadCommandBuffers[m_currentFrameSlot].get();
    uploadCmd.end();
    submitCmds[submitCmdCount++] = uploadCmd;
    m_uploadCmdHasWork[m_currentFrameSlot] = false;
  }
  submitCmds[submitCmdCount++] = *m_commandBuffer;
  m_primaryCmdHasTexUploads = false;

  vk::SubmitInfo submitInfo(0, nullptr, nullptr, submitCmdCount, submitCmds);
  if (m_midFrameFence) {
    const vk::Fence fence = m_midFrameFence.get();
    m_graphicsQueue.submit(submitInfo, fence);
    if (m_device->waitForFences(1, &fence, VK_TRUE, UINT64_MAX) !=
        vk::Result::eSuccess) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "Failed to wait for mid-frame fence on slot "
                    << m_currentFrameSlot);
    }
    (void)m_device->resetFences(1, &fence);
    ReclaimRetiredResources_Locked(m_currentFrameSlot);
    const uint32_t otherSlot = (m_currentFrameSlot + 1u) % 2u;
    if (m_fences[otherSlot] &&
        m_device->getFenceStatus(m_fences[otherSlot].get()) ==
            vk::Result::eSuccess) {
      ReclaimRetiredResources_Locked(otherSlot);
    }
  } else {
    m_graphicsQueue.submit(submitInfo, {});
    m_device->waitIdle();

    // The entire GPU queue is now idle across both frame slots; immediately
    // reclaim retired textures and descriptor sets and reset the active command
    // pool in one bulk call so mid-frame upload bursts do not hold pool slots
    // captive until the next SwapBuffers().
    ReclaimRetiredResources_Locked(0);
    ReclaimRetiredResources_Locked(1);
  }
  m_device->resetCommandPool(m_commandPools[m_currentFrameSlot].get());
  m_uploadCmdHasWork[m_currentFrameSlot] = false;
  m_uploadCmdNeedsReset[m_currentFrameSlot] = false;

  if (reopenDrawCmd) {
    m_commandBuffer->begin(vk::CommandBufferBeginInfo(
        vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
  }
}

size_t VulkanBackend::CreateTextureDescriptorPool_Locked() {
  std::array<vk::DescriptorPoolSize, 1> poolSizes = {
      vk::DescriptorPoolSize(vk::DescriptorType::eCombinedImageSampler,
                             kDescriptorPoolChunkSets * 2u)};
  vk::DescriptorPoolCreateInfo poolInfo(
      vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
      kDescriptorPoolChunkSets, static_cast<uint32_t>(poolSizes.size()),
      poolSizes.data());
  DescriptorPoolChunk chunk;
  chunk.pool = m_device->createDescriptorPoolUnique(poolInfo);
  chunk.allocatedSets = 0;
  m_descriptorPools.push_back(std::move(chunk));
  return m_descriptorPools.size() - 1;
}

void VulkanBackend::ReleaseDescriptorSet_Locked(TrackedDescriptorSet& entry) {
  if (!entry.set) return;
  const size_t poolIdx = entry.poolIdx;
  entry.set.reset();
  if (poolIdx < m_descriptorPools.size() &&
      m_descriptorPools[poolIdx].allocatedSets > 0u) {
    --m_descriptorPools[poolIdx].allocatedSets;
  }
}

void VulkanBackend::ResetFrameFenceSignaled_Locked(uint32_t slot) {
  if (!m_device || slot >= 2) return;
  try {
    m_device->waitIdle();
  } catch (const std::exception&) {
  }
  try {
    m_fences[slot] = m_device->createFenceUnique(
        vk::FenceCreateInfo(vk::FenceCreateFlagBits::eSignaled));
  } catch (const std::exception& e) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "Failed to recreate signaled fence for slot " << slot << ": "
                                                            << e.what());
  }
}

void VulkanBackend::ReopenCommandBuffer_Locked() {
  if (!m_device || !m_commandBuffer) return;
  try {
    m_commandBuffer = &m_commandBuffers[m_currentFrameSlot].get();
    m_commandBuffer->reset({});
    m_commandBuffer->begin(vk::CommandBufferBeginInfo(
        vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
    m_inRenderPass = false;
    m_primaryCmdHasTexUploads = false;
  } catch (const std::exception& e) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "Failed to reopen Vulkan command buffer: " << e.what());
  }
}


}  // namespace GlideWrapper
