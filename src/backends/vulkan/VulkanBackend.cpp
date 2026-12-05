#include "VulkanBackend.h"
#include "core/GpuSelection.h"

#if !defined(_WIN32)
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#ifdef None
#undef None
#endif
#ifdef Bool
#undef Bool
#endif
#ifdef Status
#undef Status
#endif
#ifdef Success
#undef Success
#endif
#ifdef Always
#undef Always
#endif
#include <vulkan/vulkan_xlib.h>
#endif

#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
#include <wayland-client.h>
#include <vulkan/vulkan_wayland.h>
#endif

#if defined(_WIN32)
#include <windows.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>
#include <unordered_set>
#include <vector>

#include "core/Logger.h"
#include "core/Telemetry.h"
#include "core/TextureManager.h"

#if defined(_WIN32)
VULKAN_HPP_DEFAULT_DISPATCH_LOADER_DYNAMIC_STORAGE
#endif

namespace GlideWrapper {

namespace {
// Temporarily releases m_mutex across NativeSurfaceHost calls that may
// synchronously invoke a foreign Win32 WndProc (e.g. SetWindowPos triggering
// WM_ACTIVATE / WM_SIZE -> grSstPassthruMode()) so re-entrant Glide calls
// cannot self-deadlock on m_mutex.
struct ScopedMutexUnlock {
  std::unique_lock<std::mutex>& lock;
  explicit ScopedMutexUnlock(std::unique_lock<std::mutex>& l) : lock(l) {
    lock.unlock();
  }
  ~ScopedMutexUnlock() { lock.lock(); }
};
}  // namespace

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

// Authoritative Vulkan validation layer declarations
const std::vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"};

const bool enableValidationLayers = false;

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

uint32_t VulkanBackend::ResolveEffectiveMsaaSamples_Locked() const {
  const bool userOverride = (m_config.settingSources.count("msaaSamples") > 0);
  uint32_t desired = userOverride
                         ? m_config.msaaSamples
                         : ((m_requestedMsaaSamples > 0)
                                ? m_requestedMsaaSamples
                                : m_config.msaaSamples);
  if (desired < 1) desired = 1;
  if (!m_physicalDevice) return desired;

  const vk::PhysicalDeviceProperties props = m_physicalDevice.getProperties();
  const vk::SampleCountFlags counts = props.limits.framebufferColorSampleCounts &
                                      props.limits.framebufferDepthSampleCounts;

  uint32_t resolved = 1;
  if (desired >= 16 && (counts & vk::SampleCountFlagBits::e16))
    resolved = 16;
  else if (desired >= 8 && (counts & vk::SampleCountFlagBits::e8))
    resolved = 8;
  else if (desired >= 4 && (counts & vk::SampleCountFlagBits::e4))
    resolved = 4;
  else if (desired >= 2 && (counts & vk::SampleCountFlagBits::e2))
    resolved = 2;
  else if (desired >= 2 && (counts & vk::SampleCountFlagBits::e4))
    // Drivers like Mesa llvmpipe expose 4x MSAA without 2x MSAA; promote 2x
    // up to 4x rather than silently disabling Spatial AA to 1x.
    resolved = 4;

  if (resolved != desired) {
    GLIDE_LOG(WARN, "Vulkan",
              "Requested MSAA count " << desired
                                      << " clamped to hardware-supported "
                                      << resolved);
  }
  return resolved;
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

bool VulkanBackend::AttachWindow(void* nativeWindowHandle, uint32_t width,
                                 uint32_t height, bool windowed) {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_initialized) return false;
  if (m_windowAttached) DetachWindow_Locked(lock);

  GLIDE_LOG(INFO, "Vulkan",
            "Attaching Hybrid Vulkan window ("
                << width << "x" << height
                << "), Windowed=" << (windowed ? "Yes" : "No"));

  m_headlessWidth = width;
  m_headlessHeight = height;
  m_guestWidth = width;
  m_guestHeight = height;

  // Re-evaluate effective MSAA sample count (honors grSstWinOpenExt unless
  // overridden by explicit GLIDE_NG_MSAA / INI config) and rebuild render
  // passes + cached pipelines if the sample count changed.
  const uint32_t effectiveMsaa = ResolveEffectiveMsaaSamples_Locked();
  if (!m_renderPass || effectiveMsaa != m_msaaSamples) {
    m_msaaSamples = effectiveMsaa;
    m_pipelineCache.clear();
    DestroyMsaaCopyResources_Locked();
    for (auto& pipe : m_lfbOverlayPipelines) {
      pipe.reset();
    }
    if (!CreateRenderPass()) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "Failed to rebuild Vulkan render passes for MSAA="
                    << m_msaaSamples);
      return false;
    }
  }

  ResetState_Locked();
  m_msaaColorDirty[0] = m_msaaColorDirty[1] = false;
  m_singleSampleColorDirty[0] = m_singleSampleColorDirty[1] = false;
  m_clearColorPending[0] = m_clearColorPending[1] = false;
  m_clearDepthPending[0] = m_clearDepthPending[1] = false;
  m_clearDepthPendingSingle[0] = m_clearDepthPendingSingle[1] = false;
  m_clearStencilPending[0] = m_clearStencilPending[1] = false;
  m_clearStencilPendingSingle[0] = m_clearStencilPendingSingle[1] = false;
  m_activePassIsSingleSample = false;
  m_headlessMode = true;  // Headless-driven for visual regression

  if (!CreateHeadlessRenderTarget(width, height)) return false;

  // Phase 2: Compile Shaders & Graphics Pipelines
  if (!CreateShaderModules()) {
    GLIDE_LOG(CRITICAL, "Vulkan", "Failed to compile Vulkan shader modules!");
    return false;
  }

  // Pipelines compile on demand and persist across runs via .glide-ng-vkcache.bin.
  // Phase 2: Allocate dynamic ring Vertex Buffer (2 per-frame slots)
  try {
    vk::BufferCreateInfo bufferInfo({}, m_vertexBufferSize,
                                    vk::BufferUsageFlagBits::eVertexBuffer);
    m_vertexBuffer = m_device->createBufferUnique(bufferInfo);

    auto memReqs = m_device->getBufferMemoryRequirements(m_vertexBuffer.get());
    const auto cachedCoherentFlags =
        vk::MemoryPropertyFlagBits::eHostVisible |
        vk::MemoryPropertyFlagBits::eHostCoherent |
        vk::MemoryPropertyFlagBits::eHostCached;
    const auto memProps = m_physicalDevice.getMemoryProperties();
    uint32_t typeIndex = UINT32_MAX;
    bool vtxCached = false;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
      if ((memReqs.memoryTypeBits & (1u << i)) &&
          (memProps.memoryTypes[i].propertyFlags & cachedCoherentFlags) ==
              cachedCoherentFlags) {
        typeIndex = i;
        vtxCached = true;
        break;
      }
    }
    if (typeIndex == UINT32_MAX) {
      typeIndex = FindMemoryType(
          memReqs.memoryTypeBits, vk::MemoryPropertyFlagBits::eHostVisible |
                                      vk::MemoryPropertyFlagBits::eHostCoherent);
    }
    vk::MemoryAllocateInfo allocInfo(memReqs.size, typeIndex);

    m_vertexBufferMemory = m_device->allocateMemoryUnique(allocInfo);
    m_device->bindBufferMemory(m_vertexBuffer.get(), m_vertexBufferMemory.get(),
                               0);

    m_vertexBufferMap =
        m_device->mapMemory(m_vertexBufferMemory.get(), 0, m_vertexBufferSize);
    m_vertexBufferOffset = m_currentFrameSlot * kVertexSlotBytes;
    m_batchedPipeline = nullptr;
    m_batchedDescSet = nullptr;
    m_batchedVertexCount = 0;
    m_batchedFirstVertex = 0;
    m_pipelineStateDirty = true;
    m_descriptorStateDirty = true;
    m_cachedPipeline = vk::Pipeline{};
    m_cachedDescSet = vk::DescriptorSet{};
    GLIDE_LOG(
        INFO, "Vulkan",
        "Allocated "
            << ((m_vertexBufferSize + (512u * 1024u)) / (1024u * 1024u))
            << "MB host-visible dynamic ring vertex buffer ("
            << kVertexSlotCapacityVerts
            << " verts/slot, memoryType=" << typeIndex
            << ", cached=" << (vtxCached ? "yes" : "no")
            << ") and reset batching state.");
  } catch (const std::exception& e) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "Failed to allocate Vulkan vertex buffer: " << e.what());
    return false;
  }

  // Query GPU details
  auto props = m_physicalDevice.getProperties();
  std::string devName(props.deviceName);

  std::string depthStr = "D24S0";
  if (m_depthFormat == vk::Format::eD32Sfloat) {
    depthStr = "D32S0";
  } else if (m_depthFormat == vk::Format::eD24UnormS8Uint) {
    depthStr = "D24S8";
  } else if (m_depthFormat == vk::Format::eD32SfloatS8Uint) {
    depthStr = "D32S8";
  }
  uint32_t samplesVal = (m_msaaSamples > 1) ? m_msaaSamples : 0;

  std::cout << "Info: InitialiseVulkanWindow(wnd=" << nativeWindowHandle
            << ", res=" << width << "x" << height << ")\n";
  std::cout << "Info: Host Vulkan Adapter: " << devName << " (Vulkan API "
            << (props.apiVersion >> 22) << "."
            << ((props.apiVersion >> 12) & 0x3FF) << "."
            << (props.apiVersion & 0xFFF) << ")\n";
  std::cout << "Info: Pixel Format RGBA8888 " << depthStr << " nAux 0 nSamples "
            << samplesVal << " " << samplesVal << "\n";
  std::cout << "Info: Drawable Size: " << width << "x" << height << "\n"
            << std::flush;

  SetClipWindow_Locked(0, 0, width, height);

  // Configure M3 on-screen HUD before swapchain creation so swapchain
  // framebuffers can lazily build the HUD pass only when enabled.
  m_hudOverlay.Configure(m_config, {"VK", width, height});

  // Unconditionally render to offscreen guest targets and present via blit.
  m_headlessMode = true;

#if defined(_WIN32)
  const uint32_t extraHostFlags = 0u;
#else
  const uint32_t extraHostFlags = SDL_WINDOW_VULKAN;
#endif
  bool hostAttached = false;
  {
    ScopedMutexUnlock unlock(lock);
    hostAttached = m_surfaceHost.Attach(
        nativeWindowHandle, width, height, windowed, m_config.forceNoWindow,
        "3dfx glide-ng Presentation Console (Vulkan)", extraHostFlags,
        m_config.windowScale, m_config.fullscreen,
        /*isolateWin32GpuSurface=*/m_config.win32Overlay,
        /*restoreWin32DisplayMode=*/m_config.win32RestoreDisplayMode);
  }
  if (!hostAttached) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "Failed to attach NativeSurfaceHost for Vulkan presentation.");
    return false;
  }

  // Create Vulkan WSI surface and swapchain when not in Headless mode.
  if (m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Headless) {
    if (!CreatePresentationSurface()) {
      ScopedMutexUnlock unlock(lock);
      m_surfaceHost.Detach();
      return false;
    }

    uint32_t surfW = width;
    uint32_t surfH = height;
    m_surfaceHost.GetDrawableSize(surfW, surfH);
    if (surfW == 0 || surfH == 0) {
      surfW = width;
      surfH = height;
    }

    if (!CreateSwapchain(surfW, surfH)) {
      GLIDE_LOG(CRITICAL, "Vulkan", "Failed to create Vulkan swapchain!");
      m_surface.reset();
      {
        ScopedMutexUnlock unlock(lock);
        m_surfaceHost.Detach();
      }
      return false;
    }
  }

  // Begin recording our persistent frame command buffer!
  m_commandBuffer->reset({});
  m_commandBuffer->begin(vk::CommandBufferBeginInfo(
      vk::CommandBufferUsageFlagBits::eOneTimeSubmit));

  // One-time layout transition and initial clear of color images to transparent
  // Black (0x00000000) to ensure a clean, deterministic initial state
  GLIDE_LOG(INFO, "Vulkan",
            "Performing one-time startup layout transitions and clearing "
            "render targets...");
  vk::ImageSubresourceRange colorRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0,
                                       1);
  vk::ClearColorValue clearZero(std::array<float, 4>{0.0f, 0.0f, 0.0f, 0.0f});
  for (int i = 0; i < 2; ++i) {
    TransitionImageLayout(*m_commandBuffer, m_headlessImages[i].get(),
                          vk::ImageLayout::eUndefined,
                          vk::ImageLayout::eTransferDstOptimal, colorRange);
    m_commandBuffer->clearColorImage(m_headlessImages[i].get(),
                                     vk::ImageLayout::eTransferDstOptimal,
                                     &clearZero, 1, &colorRange);
    TransitionImageLayout(*m_commandBuffer, m_headlessImages[i].get(),
                          vk::ImageLayout::eTransferDstOptimal,
                          vk::ImageLayout::eColorAttachmentOptimal, colorRange);
  }

  vk::ImageSubresourceRange depthRange(DepthStencilAspectMask(), 0, 1, 0, 1);
  vk::ClearDepthStencilValue clearDepthZero(1.0f, 0u);
  TransitionImageLayout(*m_commandBuffer, m_depthImage.get(),
                        vk::ImageLayout::eUndefined,
                        vk::ImageLayout::eTransferDstOptimal, depthRange);
  m_commandBuffer->clearDepthStencilImage(m_depthImage.get(),
                                          vk::ImageLayout::eTransferDstOptimal,
                                          &clearDepthZero, 1, &depthRange);
  TransitionImageLayout(*m_commandBuffer, m_depthImage.get(),
                        vk::ImageLayout::eTransferDstOptimal,
                        vk::ImageLayout::eDepthStencilAttachmentOptimal,
                        depthRange);

  if (m_msaaSamples > 1) {
    for (int i = 0; i < 2; ++i) {
      TransitionImageLayout(*m_commandBuffer, m_msaaColorImages[i].get(),
                            vk::ImageLayout::eUndefined,
                            vk::ImageLayout::eTransferDstOptimal, colorRange);
      m_commandBuffer->clearColorImage(m_msaaColorImages[i].get(),
                                       vk::ImageLayout::eTransferDstOptimal,
                                       &clearZero, 1, &colorRange);
      TransitionImageLayout(*m_commandBuffer, m_msaaColorImages[i].get(),
                            vk::ImageLayout::eTransferDstOptimal,
                            vk::ImageLayout::eColorAttachmentOptimal,
                            colorRange);
    }
    TransitionImageLayout(*m_commandBuffer, m_msaaDepthImage.get(),
                          vk::ImageLayout::eUndefined,
                          vk::ImageLayout::eTransferDstOptimal, depthRange);
    m_commandBuffer->clearDepthStencilImage(
        m_msaaDepthImage.get(), vk::ImageLayout::eTransferDstOptimal,
        &clearDepthZero, 1, &depthRange);
    TransitionImageLayout(*m_commandBuffer, m_msaaDepthImage.get(),
                          vk::ImageLayout::eTransferDstOptimal,
                          vk::ImageLayout::eDepthStencilAttachmentOptimal,
                          depthRange);
  }

  m_commandBuffer->end();
  vk::SubmitInfo submitInfo(0, nullptr, nullptr, 1, m_commandBuffer);
  m_graphicsQueue.submit(submitInfo, {});
  m_device->waitIdle();  // Block until transitions complete

  // Restart command buffer for frame recording
  m_commandBuffer->reset({});
  m_commandBuffer->begin(vk::CommandBufferBeginInfo(
      vk::CommandBufferUsageFlagBits::eOneTimeSubmit));

  m_frontPacer.Reset();
  m_frontFlushTimer.ResetForAttach();
  m_windowAttached = true;
  return true;
}

void VulkanBackend::DetachWindow() {
  std::unique_lock<std::mutex> lock(m_mutex);
  DetachWindow_Locked(lock);
}

void VulkanBackend::DetachWindow_Locked(std::unique_lock<std::mutex>& lock) {
  if (!m_windowAttached) return;
  // Clear m_windowAttached up front so any synchronous Win32 WndProc callback
  // (e.g. SetWindowPos inside m_surfaceHost.Detach() triggering
  // grSstPassthruMode) treats the window as detached and never rebuilds WSI.
  m_windowAttached = false;
  m_frontPacer.Reset();
  m_frontFlushTimer.Clear();
  if (m_frontFlushTimer.HasWorker()) {
    ScopedMutexUnlock unlockGuard(lock);
    m_frontFlushTimer.Stop();
  }
  GLIDE_LOG(INFO, "Vulkan", "Detaching Hybrid Vulkan window resources.");

  // Strict WSI teardown order:
  // 1. Flush any pending pre-frame texture uploads & wait for GPU idle
  // 2. Destroy swapchain
  // 3. Destroy VkSurfaceKHR
  // 4. Detach NativeSurfaceHost (destroys X11 child / wl_subsurface / SDL window)
  if (m_device) {
    if (m_primaryCmdHasTexUploads) {
      SubmitMidFrameAndWaitIdle_Locked(/*reopenDrawCmd=*/false);
    } else {
      SubmitPendingUploadsAndWaitIdle_Locked();
    }
    m_device->waitIdle();
    for (int i = 0; i < 2; ++i) {
      if (m_commandPools[i]) {
        m_device->resetCommandPool(m_commandPools[i].get());
      }
    }
  }
  m_uploadCmdHasWork[0] = false;
  m_uploadCmdHasWork[1] = false;
  m_uploadCmdNeedsReset[0] = false;
  m_uploadCmdNeedsReset[1] = false;
  m_primaryCmdHasTexUploads = false;
  m_inRenderPass = false;
  m_batchedVertexCount = 0;
  m_vertexBufferOffset = 0;
  m_clearColorPending[0] = m_clearColorPending[1] = false;
  m_clearDepthPending[0] = m_clearDepthPending[1] = false;
  m_clearDepthPendingSingle[0] = m_clearDepthPendingSingle[1] = false;
  m_clearStencilPending[0] = m_clearStencilPending[1] = false;
  m_clearStencilPendingSingle[0] = m_clearStencilPendingSingle[1] = false;
  m_msaaColorDirty[0] = m_msaaColorDirty[1] = false;
  m_singleSampleColorDirty[0] = m_singleSampleColorDirty[1] = false;
  m_activePassIsSingleSample = false;
  BumpAllLfbReadGens_Locked();

  const bool hostWaylandDisconnected =
      (m_surfaceHost.GetMode() == NativeSurfaceHost::Mode::WaylandSubsurface &&
       !m_surfaceHost.IsHostWaylandDisplayAlive());
  if (hostWaylandDisconnected) {
    // The host SDL video subsystem disconnected our borrowed wl_display*
    // before grGlideShutdown() ran; invoking vkDestroySwapchainKHR /
    // vkDestroySurfaceKHR into Mesa WSI would call wl_display_roundtrip_queue
    // on a freed wl_display* and SIGSEGV.
    GLIDE_LOG(WARN, "Vulkan",
              "Host Wayland display disconnected prior to Vulkan teardown; "
              "skipping WSI swapchain/surface destruction to avoid UAF.");
    m_detachedDeadWaylandWsi = true;
    DestroyHudSwapchainFramebuffers_Locked();
    DestroyCrtSwapchainFramebuffers_Locked();
    for (int i = 0; i < 2; ++i) {
      if (m_imageAvailableSemaphores[i]) m_imageAvailableSemaphores[i].reset();
    }
    m_renderFinishedSemaphores.clear();
    m_swapchainImageViews.clear();
    m_swapchainImages.clear();
    (void)m_swapchain.release();
    DestroyHudResources_Locked();
    DestroyCrtPresentResources_Locked();
    DestroyGammaPresentResources_Locked();
    DestroyLfbOverlayResources_Locked();
    DestroyMsaaCopyResources_Locked();
    ReclaimRetiredResources_Locked(0);
    ReclaimRetiredResources_Locked(1);
    m_pipelineStateDirty = true;
    m_descriptorStateDirty = true;
    m_cachedPipeline = vk::Pipeline{};
    m_cachedDescSet = vk::DescriptorSet{};
    m_hudOverlay.Reset();
    (void)m_surface.release();
  } else {
    DestroySwapchain_Locked();
    DestroyHudResources_Locked();
    DestroyCrtPresentResources_Locked();
    DestroyGammaPresentResources_Locked();
    DestroyLfbOverlayResources_Locked();
    DestroyMsaaCopyResources_Locked();
    ReclaimRetiredResources_Locked(0);
    ReclaimRetiredResources_Locked(1);
    m_pipelineStateDirty = true;
    m_descriptorStateDirty = true;
    m_cachedPipeline = vk::Pipeline{};
    m_cachedDescSet = vk::DescriptorSet{};
    m_hudOverlay.Reset();
    m_surface.reset();
  }
  {
    ScopedMutexUnlock unlock(lock);
    m_surfaceHost.Detach();
  }
  m_passthruSuspended = false;

  // Phase 2: Unmap and reset vertex buffer
  if (m_vertexBufferMap) {
    m_device->unmapMemory(m_vertexBufferMemory.get());
    m_vertexBufferMap = nullptr;
  }
  m_vertexBufferMemory.reset();
  m_vertexBuffer.reset();

  InvalidateLfbReadCache_Locked(0);
  InvalidateLfbReadCache_Locked(1);
  InvalidateAuxDepthShadow_Locked();
  m_cpuAuxShadow.Reset();
  for (uint32_t i = 0; i < 2; ++i) {
    if (m_gpuStagingMaps[i]) {
      m_device->unmapMemory(m_headlessPixelMemories[i].get());
      m_gpuStagingMaps[i] = nullptr;
    }
    m_headlessPixelBuffers[i].reset();
    m_headlessPixelMemories[i].reset();
    m_headlessPixelCached[i] = false;
    m_headlessPixelCoherent[i] = true;
  }
  m_lfbStaging.Release();
  m_gammaPresentBoundSrcView[0] = vk::ImageView{};
  m_gammaPresentBoundSrcView[1] = vk::ImageView{};
  for (int i = 0; i < 2; ++i) {
    m_singleSampleFramebuffers[i].reset();
    m_headlessFramebuffers[i].reset();
    m_headlessImageViews[i].reset();
    m_headlessImageMemories[i].reset();
    m_headlessImages[i].reset();
  }

  // Explicitly reset depth buffer resources to prevent leaks and shutdown
  // crashes!
  m_depthSampleView.reset();
  m_depthSampleable = false;
  m_auxDepthPackDescDirty = true;
  m_depthImageView.reset();
  m_depthImageMemory.reset();
  m_depthImage.reset();

  // Explicitly reset MSAA resources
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

  m_windowAttached = false;
  m_headlessMode = false;
}

unsigned long VulkanBackend::SelectPreferredX11Visual(
    const std::vector<X11VisualCandidate>& candidates) {
  auto pick = [&](auto pred) -> unsigned long {
    for (const auto& c : candidates) {
      if (c.visualId != 0 && pred(c)) {
        return c.visualId;
      }
    }
    return 0;
  };

  if (unsigned long id = pick([](const X11VisualCandidate& c) {
        return c.presentSupported && c.isTrueColor && c.isDefault &&
               c.depth == 24;
      })) {
    return id;
  }
  if (unsigned long id = pick([](const X11VisualCandidate& c) {
        return c.presentSupported && c.isTrueColor && c.depth == 24;
      })) {
    return id;
  }
  if (unsigned long id = pick([](const X11VisualCandidate& c) {
        return c.presentSupported && c.isTrueColor && c.isDefault;
      })) {
    return id;
  }
  if (unsigned long id = pick([](const X11VisualCandidate& c) {
        return c.presentSupported && c.isTrueColor && c.depth == 32;
      })) {
    return id;
  }
  if (unsigned long id = pick([](const X11VisualCandidate& c) {
        return c.presentSupported && c.isTrueColor;
      })) {
    return id;
  }
  return pick([](const X11VisualCandidate& c) { return c.presentSupported; });
}

bool VulkanBackend::CreatePresentationSurface() {
  m_surface.reset();
  switch (m_surfaceHost.GetMode()) {
    case NativeSurfaceHost::Mode::Detached:
    case NativeSurfaceHost::Mode::Headless:
      return true;

    case NativeSurfaceHost::Mode::X11Child: {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
      Display* x11Dpy = static_cast<Display*>(m_surfaceHost.GetX11Display());
      Window x11Win = static_cast<Window>(m_surfaceHost.GetX11Window());
      if (!x11Dpy || x11Win == 0) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "Missing X11 display or child window for VK_KHR_xlib_surface.");
        return false;
      }

      auto createXlibSurface = reinterpret_cast<PFN_vkCreateXlibSurfaceKHR>(
          m_instance->getProcAddr("vkCreateXlibSurfaceKHR"));
      if (!createXlibSurface) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "vkCreateXlibSurfaceKHR is unavailable on Vulkan instance.");
        return false;
      }

      // Ensure our X11Child uses a TrueColor visual supported by Vulkan Xlib
      // presentation. SDL1/SDL2 (sdl12-compat / sdl2-compat) frequently creates
      // parent windows with a DirectColor visual (class=5), which strict real-
      // GPU Vulkan drivers may reject during presentation support queries or
      // display with an unpopulated DirectColor LUT.
      {
        static std::mutex s_x11TrapMutex;
        static bool s_x11TrapHit = false;
        XWindowAttributes wa{};
        bool haveAttrs = false;
        {
          std::lock_guard<std::mutex> trapLock(s_x11TrapMutex);
          s_x11TrapHit = false;
          auto prevHandler = XSetErrorHandler(
              [](Display*, XErrorEvent*) -> int {
                s_x11TrapHit = true;
                return 0;
              });
          haveAttrs = (XGetWindowAttributes(x11Dpy, x11Win, &wa) != 0);
          XSync(x11Dpy, False);
          XSetErrorHandler(prevHandler);
          if (s_x11TrapHit) haveAttrs = false;
        }

        if (haveAttrs && wa.visual != nullptr) {
          const VisualID curVid = XVisualIDFromVisual(wa.visual);
          const int curClass = wa.visual->c_class;
          auto getXlibPresentSupport =
              reinterpret_cast<PFN_vkGetPhysicalDeviceXlibPresentationSupportKHR>(
                  m_instance->getProcAddr(
                      "vkGetPhysicalDeviceXlibPresentationSupportKHR"));
          const bool curSupported =
              !getXlibPresentSupport ||
              (getXlibPresentSupport(
                   static_cast<VkPhysicalDevice>(m_physicalDevice),
                   m_graphicsQueueFamilyIndex, x11Dpy, curVid) == VK_TRUE);

          if (curClass != TrueColor || !curSupported) {
            const int screen = wa.screen ? XScreenNumberOfScreen(wa.screen)
                                         : DefaultScreen(x11Dpy);
            Visual* defVis = DefaultVisual(x11Dpy, screen);
            const VisualID defVid = defVis ? XVisualIDFromVisual(defVis) : 0;

            XVisualInfo tmpl{};
            tmpl.screen = screen;
            int numVisuals = 0;
            XVisualInfo* visuals = XGetVisualInfo(
                x11Dpy, VisualScreenMask, &tmpl, &numVisuals);
            std::vector<X11VisualCandidate> candidates;
            if (visuals && numVisuals > 0) {
              candidates.reserve(static_cast<size_t>(numVisuals));
              for (int i = 0; i < numVisuals; ++i) {
                const XVisualInfo& vi = visuals[i];
                const bool supported =
                    !getXlibPresentSupport ||
                    (getXlibPresentSupport(
                         static_cast<VkPhysicalDevice>(m_physicalDevice),
                         m_graphicsQueueFamilyIndex, x11Dpy,
                         vi.visualid) == VK_TRUE);
                X11VisualCandidate cand{};
                cand.visualId = static_cast<unsigned long>(vi.visualid);
                cand.depth = vi.depth;
                cand.isTrueColor = (vi.c_class == TrueColor);
                cand.isDefault = (vi.visualid == defVid);
                cand.presentSupported = supported;
                candidates.push_back(cand);
              }
              XFree(visuals);
            } else if (visuals) {
              XFree(visuals);
            }

            const unsigned long targetVid =
                SelectPreferredX11Visual(candidates);
            if (targetVid != 0 &&
                targetVid != static_cast<unsigned long>(curVid)) {
              GLIDE_LOG(INFO, "Vulkan",
                        "X11Child inherited visual 0x"
                            << std::hex << curVid << std::dec
                            << " (class=" << curClass
                            << ", xlibPresent="
                            << (curSupported ? "yes" : "no")
                            << "); recreating X11Child with TrueColor visual "
                               "0x"
                            << std::hex << targetVid << std::dec << ".");
              if (m_surfaceHost.RecreateX11ChildForVisual(targetVid)) {
                x11Win = static_cast<Window>(m_surfaceHost.GetX11Window());
              }
            }
          }
        }
      }

      VkXlibSurfaceCreateInfoKHR info{};
      info.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
      info.dpy = x11Dpy;
      info.window = x11Win;

      VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
      VkResult res = createXlibSurface(
          static_cast<VkInstance>(m_instance.get()), &info, nullptr,
          &rawSurface);
      if (res != VK_SUCCESS || rawSurface == VK_NULL_HANDLE) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "vkCreateXlibSurfaceKHR failed with VkResult=" << res);
        return false;
      }
      m_surface = vk::UniqueSurfaceKHR(rawSurface, m_instance.get());
      GLIDE_LOG(INFO, "Vulkan",
                "Created VK_KHR_xlib_surface on X11 child window 0x"
                    << std::hex << x11Win << std::dec);
      return true;
#else
      GLIDE_LOG(CRITICAL, "Vulkan",
                "X11Child surface requested but HAVE_X11 is not compiled in.");
      return false;
#endif
    }

    case NativeSurfaceHost::Mode::WaylandSubsurface: {
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
      auto createWaylandSurface =
          reinterpret_cast<PFN_vkCreateWaylandSurfaceKHR>(
              m_instance->getProcAddr("vkCreateWaylandSurfaceKHR"));
      if (!createWaylandSurface) {
        GLIDE_LOG(
            CRITICAL, "Vulkan",
            "vkCreateWaylandSurfaceKHR is unavailable on Vulkan instance.");
        return false;
      }

      VkWaylandSurfaceCreateInfoKHR info{};
      info.sType = VK_STRUCTURE_TYPE_WAYLAND_SURFACE_CREATE_INFO_KHR;
      info.display = static_cast<wl_display*>(m_surfaceHost.GetWaylandDisplay());
      info.surface = static_cast<wl_surface*>(m_surfaceHost.GetWaylandSurface());

      VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
      VkResult res = createWaylandSurface(
          static_cast<VkInstance>(m_instance.get()), &info, nullptr,
          &rawSurface);
      if (res != VK_SUCCESS || rawSurface == VK_NULL_HANDLE) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "vkCreateWaylandSurfaceKHR failed with VkResult=" << res);
        return false;
      }
      m_surface = vk::UniqueSurfaceKHR(rawSurface, m_instance.get());
      GLIDE_LOG(INFO, "Vulkan",
                "Created VK_KHR_wayland_surface on Wayland subsurface "
                    << m_surfaceHost.GetWaylandSurface());
      return true;
#else
      GLIDE_LOG(
          CRITICAL, "Vulkan",
          "WaylandSubsurface requested but HAVE_WAYLAND is not compiled in.");
      return false;
#endif
    }

    case NativeSurfaceHost::Mode::StandaloneSDL2: {
#if !defined(_WIN32)
      VkSurfaceKHR rawSurface = VK_NULL_HANDLE;
      if (SDL_Vulkan_CreateSurface(m_surfaceHost.GetSDLWindow(),
                                   static_cast<VkInstance>(m_instance.get()),
                                   &rawSurface) != SDL_TRUE) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "SDL_Vulkan_CreateSurface failed for StandaloneSDL2: "
                      << SDL_GetError());
        return false;
      }
      m_surface = vk::UniqueSurfaceKHR(rawSurface, m_instance.get());
      GLIDE_LOG(INFO, "Vulkan",
                "Created Vulkan surface for StandaloneSDL2 window "
                    << m_surfaceHost.GetSDLWindow());
      return true;
#else
      return false;
#endif
    }

    case NativeSurfaceHost::Mode::Win32Window:
    case NativeSurfaceHost::Mode::Win32Embedded: {
#if defined(_WIN32)
      if (!VULKAN_HPP_DEFAULT_DISPATCHER.vkCreateWin32SurfaceKHR) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "vkCreateWin32SurfaceKHR is unavailable on Vulkan instance.");
        return false;
      }

      try {
        vk::Win32SurfaceCreateInfoKHR info(
            {},
            static_cast<HINSTANCE>(m_surfaceHost.GetWin32Hinstance()),
            static_cast<HWND>(m_surfaceHost.GetWin32Hwnd()));
        m_surface = m_instance->createWin32SurfaceKHRUnique(info);
        m_surfaceHost.RefreshWin32SurfaceFingerprint();
        GLIDE_LOG(INFO, "Vulkan",
                  "Created VK_KHR_win32_surface on HWND "
                      << m_surfaceHost.GetWin32Hwnd());
        return true;
      } catch (const std::exception& e) {
        GLIDE_LOG(CRITICAL, "Vulkan",
                  "createWin32SurfaceKHRUnique failed: " << e.what());
        return false;
      }
#else
      return false;
#endif
    }
  }
  return false;
}

vk::PresentModeKHR VulkanBackend::SelectPresentMode(
    const std::vector<vk::PresentModeKHR>& availableModes, bool vsyncEnabled,
    bool isWaylandSurface, bool forceStrictFifo) {
  bool foundMailbox = false;
  bool foundImmediate = false;
  for (const auto& pm : availableModes) {
    if (pm == vk::PresentModeKHR::eMailbox) {
      foundMailbox = true;
    } else if (pm == vk::PresentModeKHR::eImmediate) {
      foundImmediate = true;
    }
  }

  if (!vsyncEnabled) {
    if (foundMailbox) return vk::PresentModeKHR::eMailbox;
    if (foundImmediate) return vk::PresentModeKHR::eImmediate;
    return vk::PresentModeKHR::eFifo;
  }

  if (isWaylandSurface && !forceStrictFifo && foundMailbox) {
    return vk::PresentModeKHR::eMailbox;
  }

  return vk::PresentModeKHR::eFifo;
}

bool VulkanBackend::CreateSwapchain(uint32_t width, uint32_t height) {
  if (!m_surface) {
    GLIDE_LOG(WARN, "Vulkan",
              "Cannot create swapchain: no presentation surface available.");
    return false;
  }

  try {
    // Verify that our graphics queue family supports presentation to the surface!
    vk::Bool32 presentSupport = false;
    vk::Result supportRes = m_physicalDevice.getSurfaceSupportKHR(
        m_graphicsQueueFamilyIndex, m_surface.get(), &presentSupport);
    if (supportRes != vk::Result::eSuccess || !presentSupport) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "Graphics queue family index "
                    << m_graphicsQueueFamilyIndex
                    << " does NOT support surface presentation! Res="
                    << vk::to_string(supportRes));
      return false;
    }

    // 1. Query surface capabilities, formats, and present modes
    vk::SurfaceCapabilitiesKHR capabilities =
        m_physicalDevice.getSurfaceCapabilitiesKHR(m_surface.get());
    std::vector<vk::SurfaceFormatKHR> formats =
        m_physicalDevice.getSurfaceFormatsKHR(m_surface.get());
    std::vector<vk::PresentModeKHR> presentModes =
        m_physicalDevice.getSurfacePresentModesKHR(m_surface.get());

    if (formats.empty()) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "No supported surface formats found for Vulkan presentation.");
      return false;
    }

    // 2. Select the best surface format (UNORM preferred for authentic retro
    // linear presentation without double gamma correction!)
    vk::SurfaceFormatKHR selectedFormat = formats[0];
    bool found_unorm = false;
    for (const auto& f : formats) {
      if ((f.format == vk::Format::eB8G8R8A8Unorm ||
           f.format == vk::Format::eR8G8B8A8Unorm) &&
          f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
        selectedFormat = f;
        found_unorm = true;
        break;
      }
    }
    if (!found_unorm) {
      for (const auto& f : formats) {
        if ((f.format == vk::Format::eB8G8R8A8Srgb ||
             f.format == vk::Format::eR8G8B8A8Srgb) &&
            f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear) {
          selectedFormat = f;
          break;
        }
      }
    }
    m_swapchainImageFormat = selectedFormat.format;
    GLIDE_LOG(
        INFO, "Vulkan",
        "Selected swapchain format: " << vk::to_string(m_swapchainImageFormat));

    // 3. Select the best present mode.
    // On Wayland, prefer Mailbox even with VSync enabled: Wayland compositors
    // always composite atomically (tear-free), while Mailbox avoids Mesa WSI's
    // wp_fifo_v1 / wp_commit_timer_v1 cadence stalls under Mutter/RDP. Users can
    // still opt into strict FIFO via GLIDE_NG_VSYNC=fifo.
    bool isWaylandSurface = m_surfaceHost.IsWaylandSurface();
    bool forceStrictFifo = m_config.vsyncStrictFifo;

    vk::PresentModeKHR presentMode = SelectPresentMode(
        presentModes, m_config.vsync, isWaylandSurface, forceStrictFifo);

    if (presentMode == vk::PresentModeKHR::eMailbox) {
      if (m_config.vsync && isWaylandSurface) {
        GLIDE_LOG(INFO, "Vulkan",
                  "Wayland surface detected with VSync enabled: using Mailbox "
                  "present mode (tear-free via Wayland compositor, avoids "
                  "wp_fifo_v1 stalls; set GLIDE_NG_VSYNC=fifo to force FIFO).");
      } else {
        GLIDE_LOG(
            INFO, "Vulkan",
            "VSync Disabled: Using Mailbox present mode (Uncapped, no tearing).");
      }
    } else if (presentMode == vk::PresentModeKHR::eImmediate) {
      GLIDE_LOG(INFO, "Vulkan",
                "VSync Disabled: Using Immediate present mode (Uncapped, "
                "screen tearing may occur).");
    } else if (!m_config.vsync) {
      GLIDE_LOG(WARN, "Vulkan",
                "VSync Disabled: Uncapped present modes not supported by GPU, "
                "falling back to FIFO.");
    } else {
      GLIDE_LOG(INFO, "Vulkan",
                "VSync Enabled: Using FIFO present mode (Sync to vertical "
                "blanking, locked to refresh rate).");
    }

    // 4. Determine swapchain extent (size)
    vk::Extent2D extent;
    if (capabilities.currentExtent.width != UINT32_MAX) {
      extent = capabilities.currentExtent;
    } else {
      extent.width = std::clamp(width, capabilities.minImageExtent.width,
                                capabilities.maxImageExtent.width);
      extent.height = std::clamp(height, capabilities.minImageExtent.height,
                                 capabilities.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) {
      GLIDE_LOG(WARN, "Vulkan",
                "Deferring swapchain creation for zero-sized surface extent.");
      return false;
    }
    m_swapchainExtent = extent;
    GLIDE_LOG(
        INFO, "Vulkan",
        "Selected swapchain extent: " << extent.width << "x" << extent.height);

    if (m_isCpuVulkanDevice && sizeof(void*) <= 4 &&
        static_cast<uint64_t>(extent.width) * extent.height >
            1920ull * 1080ull) {
      const unsigned int cores = std::thread::hardware_concurrency();
      const char* lpEnv = std::getenv("LP_NUM_THREADS");
      const int lpThreads = (lpEnv && lpEnv[0] != '\0') ? std::atoi(lpEnv) : 0;
      if (cores > 16u && (lpThreads <= 0 || lpThreads > 16)) {
        GLIDE_LOG(
            WARN, "Vulkan",
            "High-resolution (" << extent.width << "x" << extent.height
                                << ") swapchain on 32-bit CPU Vulkan adapter "
                                   "with "
                                << cores
                                << " CPU cores and uncapped LP_NUM_THREADS: "
                                   "Mesa llvmpipe may exhaust 32-bit virtual "
                                   "address space. Set LP_NUM_THREADS=4 (or "
                                   "GLIDE_NG_BACKEND=opengl_es / software) if "
                                   "presentation crashes.");
        Logger::GetInstance().Flush();
      }
    }

    // 5. Determine number of images (double or triple buffering).
    // On 32-bit CPU Vulkan adapters, stick to minImageCount to minimize VA use.
    uint32_t imageCount =
        (m_isCpuVulkanDevice && sizeof(void*) <= 4)
            ? std::max(2u, capabilities.minImageCount)
            : (capabilities.minImageCount + 1);
    if (capabilities.maxImageCount > 0 &&
        imageCount > capabilities.maxImageCount) {
      imageCount = capabilities.maxImageCount;
    }
    GLIDE_LOG(INFO, "Vulkan",
              "Creating swapchain with " << imageCount << " images.");

    // Pick a supported composite alpha mode (prefer opaque so letterbox bars
    // are solid black and Wayland compositors don't blend behind the subsurface).
    vk::CompositeAlphaFlagBitsKHR compositeAlpha =
        vk::CompositeAlphaFlagBitsKHR::eOpaque;
    if (!(capabilities.supportedCompositeAlpha &
          vk::CompositeAlphaFlagBitsKHR::eOpaque)) {
      if (capabilities.supportedCompositeAlpha &
          vk::CompositeAlphaFlagBitsKHR::ePreMultiplied) {
        compositeAlpha = vk::CompositeAlphaFlagBitsKHR::ePreMultiplied;
      } else if (capabilities.supportedCompositeAlpha &
                 vk::CompositeAlphaFlagBitsKHR::eInherit) {
        compositeAlpha = vk::CompositeAlphaFlagBitsKHR::eInherit;
      }
    }

    // 6. Create the Swapchain!
    vk::SwapchainCreateInfoKHR createInfo(
        {}, m_surface.get(), imageCount, m_swapchainImageFormat,
        selectedFormat.colorSpace, m_swapchainExtent,
        1,  // imageArrayLayers
        vk::ImageUsageFlagBits::eColorAttachment |
            vk::ImageUsageFlagBits::eTransferDst,  // We will clear/blit to it!
        vk::SharingMode::eExclusive, 0,
        nullptr,  // Queue family indices (exclusive mode doesn't need them)
        capabilities.currentTransform, compositeAlpha,
        presentMode,
        VK_TRUE,  // clipped
        {}        // oldSwapchain
    );

    m_swapchain = m_device->createSwapchainKHRUnique(createInfo);

    // 7. Retrieve swapchain images
    m_swapchainImages = m_device->getSwapchainImagesKHR(m_swapchain.get());

    // 8. Create Image Views for each swapchain image
    m_swapchainImageViews.clear();
    m_swapchainImageViews.reserve(m_swapchainImages.size());
    for (const auto& img : m_swapchainImages) {
      vk::ImageViewCreateInfo viewInfo(
          {}, img, vk::ImageViewType::e2D, m_swapchainImageFormat,
          {vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity,
           vk::ComponentSwizzle::eIdentity, vk::ComponentSwizzle::eIdentity},
          {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
      m_swapchainImageViews.push_back(m_device->createImageViewUnique(viewInfo));
    }

    // 9. Create synchronization semaphores for swapchain image acquisition &
    // presentation pacing (renderFinished is sized per swapchain image!)
    vk::SemaphoreCreateInfo semaphoreInfo;
    for (int i = 0; i < 2; ++i) {
      m_imageAvailableSemaphores[i] =
          m_device->createSemaphoreUnique(semaphoreInfo);
    }
    m_renderFinishedSemaphores.clear();
    m_renderFinishedSemaphores.reserve(m_swapchainImages.size());
    for (size_t i = 0; i < m_swapchainImages.size(); ++i) {
      m_renderFinishedSemaphores.push_back(
          m_device->createSemaphoreUnique(semaphoreInfo));
    }

    if (m_hudOverlay.IsEnabled()) {
      CreateHudSwapchainFramebuffers_Locked();
    }
    if (m_config.crtShader != CrtShaderMode::Off) {
      CreateCrtSwapchainFramebuffers_Locked();
    }

    GLIDE_LOG(INFO, "Vulkan",
              "Vulkan Swapchain and " << m_swapchainImageViews.size()
                                      << " image views successfully allocated.");
    return true;
  } catch (const std::exception& e) {
    GLIDE_LOG(WARN, "Vulkan",
              "CreateSwapchain(" << width << "x" << height
                                 << ") failed with Vulkan exception: "
                                 << e.what());
    Logger::GetInstance().Flush();
    DestroySwapchain_Locked();
    return false;
  }
}

void VulkanBackend::DestroySwapchain_Locked() {
  if (m_device) {
    m_device->waitIdle();
  }
  DestroyHudSwapchainFramebuffers_Locked();
  DestroyCrtSwapchainFramebuffers_Locked();
  for (int i = 0; i < 2; ++i) {
    if (m_imageAvailableSemaphores[i]) m_imageAvailableSemaphores[i].reset();
  }
  m_renderFinishedSemaphores.clear();
  m_swapchainImageViews.clear();
  m_swapchainImages.clear();
  if (m_swapchain) m_swapchain.reset();
  GLIDE_LOG(INFO, "Vulkan",
            "Vulkan Swapchain resources successfully released.");
}

void VulkanBackend::RecreateSwapchain(uint32_t width, uint32_t height) {
  if (!m_device || !m_surface || width == 0 || height == 0) return;
  m_device->waitIdle();
  GLIDE_LOG(INFO, "Vulkan",
            "Recreating swapchain with size: " << width << "x" << height);
  DestroySwapchain_Locked();
  if (!CreateSwapchain(width, height)) {
    GLIDE_LOG(WARN, "Vulkan",
              "Swapchain recreation failed on existing surface; recreating "
              "presentation surface and swapchain.");
    RecreateSurfaceAndSwapchain_Locked(width, height);
  }
}

void VulkanBackend::RecreateSurfaceAndSwapchain_Locked(uint32_t width,
                                                       uint32_t height) {
  if (!m_device || !m_surfaceHost.IsAttached() || width == 0 || height == 0) {
    return;
  }
  m_device->waitIdle();
  GLIDE_LOG(INFO, "Vulkan",
            "Recreating Vulkan presentation surface and swapchain ("
                << width << "x" << height << ")");
  DestroySwapchain_Locked();
  m_surface.reset();
  if (CreatePresentationSurface()) {
    if (!CreateSwapchain(width, height)) {
      m_surface.reset();
    }
  }
}

void VulkanBackend::SetPassthruMode(bool show3dfx) {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_windowAttached || !m_device ||
      m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Win32Embedded) {
    return;
  }
  if (!show3dfx) {
    if (!m_passthruSuspended) {
      SubmitPendingUploadsAndWaitIdle_Locked();
      DestroySwapchain_Locked();
      m_surface.reset();
      m_passthruSuspended = true;
      m_surfaceHost.SetWin32PassthruSuspended(true);
      GLIDE_LOG(INFO, "Vulkan",
                "Yielded Win32Embedded presentation surface for VGA "
                "pass-through (SHOW_VGA).");
    }
  } else {
    if (m_passthruSuspended || !m_surface) {
      m_passthruSuspended = false;
      m_surfaceHost.NotifyWin32PassthruReclaimed();
      uint32_t hostW = 0;
      uint32_t hostH = 0;
      {
        ScopedMutexUnlock unlock(lock);
        m_surfaceHost.SyncBounds(hostW, hostH);
      }
      if (!m_windowAttached || !m_device || m_passthruSuspended || m_surface) {
        return;
      }
      if (hostW > 0 && hostH > 0) {
        RecreateSurfaceAndSwapchain_Locked(hostW, hostH);
      }
      (void)m_surfaceHost.ConsumeSurfaceInvalidated();
      GLIDE_LOG(INFO, "Vulkan",
                "Reclaimed Win32Embedded presentation surface for 3dfx "
                "output (SHOW_SST1).");
    }
  }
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

void VulkanBackend::PresentGuestImageToSwapchain_Locked(uint32_t gpuIdx,
                                                        uint32_t imageIdx) {
  vk::ImageSubresourceRange colorRange(vk::ImageAspectFlagBits::eColor, 0, 1, 0,
                                       1);

  // Compute aspect-ratio-preserving presentation rectangle (black
  // letterbox/pillarbox bars when host aspect != guest aspect).
  const PresentRect dst = NativeSurfaceHost::ComputePresentRect(
      m_headlessWidth, m_headlessHeight, m_swapchainExtent.width,
      m_swapchainExtent.height, /*preserveAspect=*/true);

  // Optional Hyllian CRT swapchain presentation pass (combines RAMDAC Gamma
  // LUT + CRT scanlines/phosphor mask + black bars and leaves the swapchain
  // image in eTransferDstOptimal for the downstream HUD overlay pass).
  const bool crtRendered = RenderCrtToSwapchain_Locked(gpuIdx, imageIdx, dst);

  if (!crtRendered) {
    // Apply silicon-faithful 256-entry RAMDAC Gamma LUT at guest resolution
    // first (e.g. 640x480), then upscale to the swapchain via vkCmdBlitImage.
    vk::Image presentSrcImage = m_headlessImages[gpuIdx].get();
    bool gammaApplied = false;
    if (m_useGammaLut &&
        ApplyGammaToGuestImage_Locked(gpuIdx, presentSrcImage)) {
      gammaApplied = true;
    }

    // Transition swapchain image to TransferDstOptimal
    TransitionImageLayout(*m_commandBuffer, m_swapchainImages[imageIdx],
                          vk::ImageLayout::eUndefined,
                          vk::ImageLayout::eTransferDstOptimal, colorRange);

    // Transition offscreen source image to TransferSrcOptimal (when gamma was
    // applied, m_gammaResolvedImages[slot] already ended its render pass in
    // eTransferSrcOptimal).
    if (!gammaApplied) {
      TransitionImageLayout(*m_commandBuffer, presentSrcImage,
                            vk::ImageLayout::eColorAttachmentOptimal,
                            vk::ImageLayout::eTransferSrcOptimal, colorRange);
    }

    const bool needsBars =
        (dst.x > 0 || dst.y > 0 || dst.width < m_swapchainExtent.width ||
         dst.height < m_swapchainExtent.height);
    if (needsBars) {
      vk::ClearColorValue blackClear(
          std::array<float, 4>{0.0f, 0.0f, 0.0f, 1.0f});
      m_commandBuffer->clearColorImage(m_swapchainImages[imageIdx],
                                       vk::ImageLayout::eTransferDstOptimal,
                                       &blackClear, 1, &colorRange);

      vk::ImageMemoryBarrier clearToBlitBarrier;
      clearToBlitBarrier.oldLayout = vk::ImageLayout::eTransferDstOptimal;
      clearToBlitBarrier.newLayout = vk::ImageLayout::eTransferDstOptimal;
      clearToBlitBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      clearToBlitBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
      clearToBlitBarrier.image = m_swapchainImages[imageIdx];
      clearToBlitBarrier.subresourceRange = colorRange;
      clearToBlitBarrier.srcAccessMask = vk::AccessFlagBits::eTransferWrite;
      clearToBlitBarrier.dstAccessMask = vk::AccessFlagBits::eTransferWrite;
      m_commandBuffer->pipelineBarrier(
          vk::PipelineStageFlagBits::eTransfer,
          vk::PipelineStageFlagBits::eTransfer, {}, 0, nullptr, 0, nullptr, 1,
          &clearToBlitBarrier);
    }

    // Blit offscreen guest framebuffer into the centered destination rect
    if (dst.width > 0 && dst.height > 0) {
      vk::ImageBlit blitRegion;
      blitRegion.srcSubresource =
          vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1);
      blitRegion.srcOffsets[0] = vk::Offset3D(0, 0, 0);
      blitRegion.srcOffsets[1] =
          vk::Offset3D(static_cast<int32_t>(m_headlessWidth),
                       static_cast<int32_t>(m_headlessHeight), 1);
      blitRegion.dstSubresource =
          vk::ImageSubresourceLayers(vk::ImageAspectFlagBits::eColor, 0, 0, 1);
      blitRegion.dstOffsets[0] = vk::Offset3D(dst.x, dst.y, 0);
      blitRegion.dstOffsets[1] =
          vk::Offset3D(dst.x + static_cast<int32_t>(dst.width),
                       dst.y + static_cast<int32_t>(dst.height), 1);

      const vk::Filter presentFilter =
          (m_config.presentationFilter == 1) ? vk::Filter::eLinear
                                             : vk::Filter::eNearest;
      m_commandBuffer->blitImage(
          presentSrcImage, vk::ImageLayout::eTransferSrcOptimal,
          m_swapchainImages[imageIdx], vk::ImageLayout::eTransferDstOptimal, 1,
          &blitRegion, presentFilter);
    }

    // Transition offscreen guest framebuffer back to ColorAttachmentOptimal
    if (!gammaApplied) {
      TransitionImageLayout(*m_commandBuffer, presentSrcImage,
                            vk::ImageLayout::eTransferSrcOptimal,
                            vk::ImageLayout::eColorAttachmentOptimal,
                            colorRange);
    }
  }

  // Render M3 post-scene HUD directly onto the swapchain image (when
  // enabled); the HUD render pass transitions eTransferDstOptimal ->
  // ePresentSrcKHR. When disabled, do the layout transition directly.
  if (!RenderHudToSwapchain_Locked(imageIdx, dst)) {
    TransitionImageLayout(*m_commandBuffer, m_swapchainImages[imageIdx],
                          vk::ImageLayout::eTransferDstOptimal,
                          vk::ImageLayout::ePresentSrcKHR, colorRange);
  }
}

bool VulkanBackend::SwapBuffers() {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (!m_initialized || !m_windowAttached) return false;

  // Pump events ONLY in standalone mode (guaranteed no-op for embedded hosts /
  // Headless).
  m_surfaceHost.PollEvents(/*force=*/false);
  if (m_surfaceHost.IsStandaloneMode() && m_surfaceHost.WasQuitRequested()) {
    GLIDE_LOG(INFO, "Vulkan",
              "Standalone window close requested; exiting cleanly.");
    DetachWindow_Locked(lock);
    lock.unlock();
    std::exit(0);
  }

  GLIDE_PROFILE_SCOPE("Vulkan::SwapBuffers");

  // Disarm any previous frame's front-buffer timer before SyncBounds unlocks
  // m_mutex so a late timer tick cannot race ahead of SwapBuffers().
  m_frontPacer.ClearPending();
  m_frontFlushTimer.Clear();

  // Sync child/standalone surface bounds with host window and recreate
  // swapchain cleanly on resize or recovery from minimized/pass-through state.
  if (m_surface) {
    uint32_t hostW = 0;
    uint32_t hostH = 0;
    bool sizeChanged = false;
    {
      ScopedMutexUnlock unlock(lock);
      sizeChanged = m_surfaceHost.SyncBounds(hostW, hostH);
    }
    if (!m_initialized || !m_windowAttached) return false;
    const bool surfaceInvalidated = m_surfaceHost.ConsumeSurfaceInvalidated();
    if (m_surface) {
      if (surfaceInvalidated && hostW > 0 && hostH > 0) {
        RecreateSurfaceAndSwapchain_Locked(hostW, hostH);
      } else if (sizeChanged && hostW > 0 && hostH > 0) {
        RecreateSwapchain(hostW, hostH);
      } else if (!m_swapchain && hostW > 0 && hostH > 0) {
        CreateSwapchain(hostW, hostH);
      }
    }
  } else if (!m_passthruSuspended && m_surfaceHost.IsAttached() &&
             m_surfaceHost.GetMode() != NativeSurfaceHost::Mode::Headless) {
    uint32_t hostW = 0;
    uint32_t hostH = 0;
    {
      ScopedMutexUnlock unlock(lock);
      m_surfaceHost.SyncBounds(hostW, hostH);
    }
    if (!m_initialized || !m_windowAttached) return false;
    (void)m_surfaceHost.ConsumeSurfaceInvalidated();
    if (!m_passthruSuspended && !m_surface && hostW > 0 && hostH > 0) {
      RecreateSurfaceAndSwapchain_Locked(hostW, hostH);
    }
  }

  // 1. Flush any pending 3D batch draws FIRST so subsequent 2D LFB overlays
  // (e.g., persistent write-lock HUDs and grShamelessPlug) composite ON TOP OF
  // the 3D scene rather than underneath it!
  if (m_batchedVertexCount > 0) {
    FlushBatch();
  }

  // 2. Flush any pending CPU LFB writes / sparse overlays onto the GPU targets.
  FlushLFBToGPU_Locked();

  // Check if we have any pending LoadOp clears. If yes, execute them now.
  uint32_t activeIdx = GetActiveGpuBufferIdx();
  if (!m_inRenderPass &&
      (m_clearColorPending[activeIdx] || m_clearDepthPending[activeIdx] ||
       m_clearDepthPendingSingle[activeIdx] ||
       m_clearStencilPending[activeIdx] ||
       m_clearStencilPendingSingle[activeIdx])) {
    EnsureRenderPassActive();
  }

  if (m_inRenderPass) {
    m_commandBuffer->endRenderPass();
    m_inRenderPass = false;
  }

  // Resolve any pending MSAA draws into m_headlessImages[activeIdx] prior to
  // swapchain presentation or headless readback.
  ResolveMsaaToSingle_Locked(activeIdx);

  const auto presentStart = std::chrono::steady_clock::now();
  bool useSwapchain =
      (static_cast<VkSwapchainKHR>(m_swapchain.get()) != VK_NULL_HANDLE);
  const auto swapDecision = m_frontPacer.OnSwapBuffersDeferrable(
      presentStart, /*allowDefer=*/useSwapchain && !m_passthruSuspended);
  uint32_t imageIdx = 0;

  if (useSwapchain && !swapDecision.deferPresent) {
    GLIDE_PROFILE_SCOPE("Vulkan::SwapBuffers_NativePresent");

    vk::Result acquireRes = vk::Result::eTimeout;
    try {
      acquireRes = m_device->acquireNextImageKHR(
          m_swapchain.get(), UINT64_MAX,
          m_imageAvailableSemaphores[m_currentFrameSlot].get(), {}, &imageIdx);
    } catch (const vk::OutOfDateKHRError&) {
      acquireRes = vk::Result::eErrorOutOfDateKHR;
    } catch (const vk::SurfaceLostKHRError&) {
      acquireRes = vk::Result::eErrorSurfaceLostKHR;
    } catch (const vk::SystemError& e) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "acquireNextImageKHR failed with Vulkan error: " << e.what());
      Logger::GetInstance().Flush();
      try {
        if (m_primaryCmdHasTexUploads) {
          SubmitMidFrameAndWaitIdle_Locked(/*reopenDrawCmd=*/false);
        } else {
          SubmitPendingUploadsAndWaitIdle_Locked();
        }
      } catch (const std::exception&) {
        m_uploadCmdHasWork[m_currentFrameSlot] = false;
        m_uploadCmdNeedsReset[m_currentFrameSlot] = true;
        m_primaryCmdHasTexUploads = false;
      }
      ReopenCommandBuffer_Locked();
      return false;
    }

    if (acquireRes == vk::Result::eErrorOutOfDateKHR ||
        acquireRes == vk::Result::eErrorSurfaceLostKHR) {
      if (m_primaryCmdHasTexUploads) {
        SubmitMidFrameAndWaitIdle_Locked(/*reopenDrawCmd=*/false);
      } else {
        SubmitPendingUploadsAndWaitIdle_Locked();
      }
      uint32_t hostW = 0;
      uint32_t hostH = 0;
      {
        ScopedMutexUnlock unlock(lock);
        m_surfaceHost.SyncBounds(hostW, hostH);
      }
      if (!m_initialized || !m_windowAttached) return false;
      if (!m_passthruSuspended && hostW > 0 && hostH > 0) {
        if (acquireRes == vk::Result::eErrorSurfaceLostKHR) {
          RecreateSurfaceAndSwapchain_Locked(hostW, hostH);
        } else if (m_surface) {
          RecreateSwapchain(hostW, hostH);
        }
      } else if (acquireRes == vk::Result::eErrorSurfaceLostKHR) {
        DestroySwapchain_Locked();
        m_surface.reset();
      }
      m_commandBuffer = &m_commandBuffers[m_currentFrameSlot].get();
      m_commandBuffer->reset({});
      m_commandBuffer->begin(vk::CommandBufferBeginInfo(
          vk::CommandBufferUsageFlagBits::eOneTimeSubmit));
      m_primaryCmdHasTexUploads = false;
      return true;
    } else if (acquireRes != vk::Result::eSuccess &&
               acquireRes != vk::Result::eSuboptimalKHR) {
      GLIDE_LOG(
          CRITICAL, "Vulkan",
          "Failed to acquire swapchain image: " << vk::to_string(acquireRes));
      Logger::GetInstance().Flush();
      try {
        if (m_primaryCmdHasTexUploads) {
          SubmitMidFrameAndWaitIdle_Locked(/*reopenDrawCmd=*/false);
        } else {
          SubmitPendingUploadsAndWaitIdle_Locked();
        }
      } catch (const std::exception&) {
        m_uploadCmdHasWork[m_currentFrameSlot] = false;
        m_uploadCmdNeedsReset[m_currentFrameSlot] = true;
        m_primaryCmdHasTexUploads = false;
      }
      ReopenCommandBuffer_Locked();
      return false;
    }

    PresentGuestImageToSwapchain_Locked(activeIdx, imageIdx);

    m_commandBuffer->end();

    vk::CommandBuffer submitCmds[2];
    uint32_t submitCmdCount = 0;
    if (m_uploadCmdHasWork[m_currentFrameSlot]) {
      auto& uploadCmd = m_uploadCommandBuffers[m_currentFrameSlot].get();
      uploadCmd.end();
      submitCmds[submitCmdCount++] = uploadCmd;
      m_uploadCmdHasWork[m_currentFrameSlot] = false;
      m_uploadCmdNeedsReset[m_currentFrameSlot] = true;
    }
    submitCmds[submitCmdCount++] = *m_commandBuffer;
    m_primaryCmdHasTexUploads = false;

    (void)m_device->resetFences(1, &m_fences[m_currentFrameSlot].get());

    vk::PipelineStageFlags waitStages[] = {
        vk::PipelineStageFlagBits::eTransfer |
        vk::PipelineStageFlagBits::eColorAttachmentOutput};
    vk::Semaphore waitSemaphores[] = {
        m_imageAvailableSemaphores[m_currentFrameSlot].get()};
    vk::Semaphore signalSemaphores[] = {
        m_renderFinishedSemaphores[imageIdx].get()};

    vk::SubmitInfo submitInfo(1, waitSemaphores, waitStages, submitCmdCount,
                              submitCmds, 1, signalSemaphores);

    try {
      m_graphicsQueue.submit(submitInfo, m_fences[m_currentFrameSlot].get());
    } catch (const vk::SystemError& e) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "vkQueueSubmit failed with Vulkan error: " << e.what());
      Logger::GetInstance().Flush();
      // Keep the slot fence signaled and command buffer reopened so subsequent
      // SwapBuffers/draw calls never deadlock in waitForFences(..., UINT64_MAX)
      // or record into an ended command buffer.
      ResetFrameFenceSignaled_Locked(m_currentFrameSlot);
      ReopenCommandBuffer_Locked();
      return false;
    }

    vk::SwapchainKHR swapchains[] = {m_swapchain.get()};
    uint32_t indices[] = {imageIdx};
    vk::PresentInfoKHR presentInfo(1, signalSemaphores, 1, swapchains, indices,
                                   nullptr);

    vk::Result presentRes = vk::Result::eSuccess;
    try {
      presentRes = m_graphicsQueue.presentKHR(presentInfo);
    } catch (const vk::OutOfDateKHRError&) {
      presentRes = vk::Result::eErrorOutOfDateKHR;
    } catch (const vk::SurfaceLostKHRError&) {
      presentRes = vk::Result::eErrorSurfaceLostKHR;
    } catch (const vk::SystemError& e) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "vkQueuePresentKHR failed with Vulkan error: " << e.what());
      Logger::GetInstance().Flush();
      if (m_fences[m_currentFrameSlot]) {
        try {
          (void)m_device->waitForFences(1, &m_fences[m_currentFrameSlot].get(),
                                        VK_TRUE, UINT64_MAX);
        } catch (const std::exception&) {
        }
      }
      ReopenCommandBuffer_Locked();
      return false;
    }

    if (presentRes == vk::Result::eSuccess) {
      m_sameExtentSuboptimalCount = 0u;
    } else if (presentRes == vk::Result::eErrorOutOfDateKHR ||
               presentRes == vk::Result::eSuboptimalKHR ||
               presentRes == vk::Result::eErrorSurfaceLostKHR) {
      uint32_t hostW = 0;
      uint32_t hostH = 0;
      {
        ScopedMutexUnlock unlock(lock);
        m_surfaceHost.SyncBounds(hostW, hostH);
      }
      if (!m_initialized || !m_windowAttached) return false;
      if (!m_passthruSuspended && hostW > 0 && hostH > 0) {
        if (presentRes == vk::Result::eErrorSurfaceLostKHR) {
          m_sameExtentSuboptimalCount = 0u;
          RecreateSurfaceAndSwapchain_Locked(hostW, hostH);
        } else if (m_surface) {
          const bool shouldRecreate =
              (presentRes != vk::Result::eSuboptimalKHR) ||
              ShouldRecreateOnSuboptimal(m_swapchainExtent.width,
                                         m_swapchainExtent.height, hostW, hostH,
                                         m_sameExtentSuboptimalCount);
          if (shouldRecreate) {
            if (presentRes == vk::Result::eErrorOutOfDateKHR) {
              m_sameExtentSuboptimalCount = 0u;
            }
            RecreateSwapchain(hostW, hostH);
          }
        }
      } else if (presentRes == vk::Result::eErrorSurfaceLostKHR) {
        m_sameExtentSuboptimalCount = 0u;
        DestroySwapchain_Locked();
        m_surface.reset();
      }
    } else {
      GLIDE_LOG(
          CRITICAL, "Vulkan",
          "Failed to present swapchain image: " << vk::to_string(presentRes));
      Logger::GetInstance().Flush();
      if (m_fences[m_currentFrameSlot]) {
        try {
          (void)m_device->waitForFences(1, &m_fences[m_currentFrameSlot].get(),
                                        VK_TRUE, UINT64_MAX);
        } catch (const std::exception&) {
        }
      }
      ReopenCommandBuffer_Locked();
      return false;
    }

    uint32_t nextSlot = (m_currentFrameSlot + 1) % 2;
    if (m_device->waitForFences(1, &m_fences[nextSlot].get(), VK_TRUE,
                                UINT64_MAX) != vk::Result::eSuccess) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "Failed to wait for fence of next frame slot " << nextSlot);
    }
    m_currentFrameSlot = nextSlot;
    m_texStagingOffsets[m_currentFrameSlot] =
        m_currentFrameSlot * m_texStagingSlotSize;
    m_vertexBufferOffset = m_currentFrameSlot * kVertexSlotBytes;
    ReclaimRetiredResources_Locked(m_currentFrameSlot);

  } else {
    // Headless fallback: submit rendered work without an eager per-frame
    // copyImageToBuffer readback. m_headlessPixelBuffers is populated on demand
    // by VulkanLfb.cpp (ReadbackGpuToStaging_Locked, ReadAuxDepthLFB_Locked,
    // FlushLFBToGPU_Locked) whenever LFB readback or FX_GLIDE_SNAPSHOT occurs.
    GLIDE_PROFILE_SCOPE("Vulkan::SwapBuffers_HeadlessSubmit");

    m_commandBuffer->end();

    vk::CommandBuffer submitCmds[2];
    uint32_t submitCmdCount = 0;
    if (m_uploadCmdHasWork[m_currentFrameSlot]) {
      auto& uploadCmd = m_uploadCommandBuffers[m_currentFrameSlot].get();
      uploadCmd.end();
      submitCmds[submitCmdCount++] = uploadCmd;
      m_uploadCmdHasWork[m_currentFrameSlot] = false;
      m_uploadCmdNeedsReset[m_currentFrameSlot] = true;
    }
    submitCmds[submitCmdCount++] = *m_commandBuffer;
    m_primaryCmdHasTexUploads = false;

    (void)m_device->resetFences(1, &m_fences[m_currentFrameSlot].get());

    vk::SubmitInfo submitInfo(0, nullptr, nullptr, submitCmdCount, submitCmds);
    m_graphicsQueue.submit(submitInfo, m_fences[m_currentFrameSlot].get());

    uint32_t nextSlot = (m_currentFrameSlot + 1) % 2;
    if (m_device->waitForFences(1, &m_fences[nextSlot].get(), VK_TRUE,
                                UINT64_MAX) != vk::Result::eSuccess) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "Failed to wait for fence of next frame slot " << nextSlot);
    }

    m_currentFrameSlot = nextSlot;
    m_texStagingOffsets[m_currentFrameSlot] =
        m_currentFrameSlot * m_texStagingSlotSize;
    m_vertexBufferOffset = m_currentFrameSlot * kVertexSlotBytes;
    ReclaimRetiredResources_Locked(m_currentFrameSlot);
  }

  m_device->resetCommandPool(m_commandPools[m_currentFrameSlot].get());
  m_uploadCmdHasWork[m_currentFrameSlot] = false;
  m_uploadCmdNeedsReset[m_currentFrameSlot] = false;
  m_primaryCmdHasTexUploads = false;
  m_commandBuffer = &m_commandBuffers[m_currentFrameSlot].get();
  m_commandBuffer->begin(vk::CommandBufferBeginInfo(
      vk::CommandBufferUsageFlagBits::eOneTimeSubmit));

  // Swap CPU LFB staging indices for double-buffering (zero-cost when unused)
  m_lfbStaging.SwapBuffers();
  m_cpuAuxShadow.OnSwapBuffers();
  std::swap(m_lfbReadCacheValid[0], m_lfbReadCacheValid[1]);
  std::swap(m_lfbReadCacheGpuSlot[0], m_lfbReadCacheGpuSlot[1]);
  BumpLfbReadGen_Locked(0u);
  BumpLfbReadGen_Locked(1u);

  // Swap the GPU color targets for physical double-buffering
  std::swap(m_headlessImages[0], m_headlessImages[1]);
  std::swap(m_headlessImageMemories[0], m_headlessImageMemories[1]);
  std::swap(m_headlessImageViews[0], m_headlessImageViews[1]);
  std::swap(m_headlessFramebuffers[0], m_headlessFramebuffers[1]);
  std::swap(m_singleSampleFramebuffers[0], m_singleSampleFramebuffers[1]);
  std::swap(m_msaaColorImages[0], m_msaaColorImages[1]);
  std::swap(m_msaaColorImageMemories[0], m_msaaColorImageMemories[1]);
  std::swap(m_msaaColorImageViews[0], m_msaaColorImageViews[1]);
  std::swap(m_msaaColorDirty[0], m_msaaColorDirty[1]);
  std::swap(m_singleSampleColorDirty[0], m_singleSampleColorDirty[1]);
  std::swap(m_msaaCopyDescSets[0], m_msaaCopyDescSets[1]);
  std::swap(m_msaaCopyBoundView[0], m_msaaCopyBoundView[1]);
  std::swap(m_clearColorPending[0], m_clearColorPending[1]);
  std::swap(m_clearColorValue[0], m_clearColorValue[1]);
  std::swap(m_clearDepthPending[0], m_clearDepthPending[1]);
  std::swap(m_clearDepthPendingSingle[0], m_clearDepthPendingSingle[1]);
  std::swap(m_clearDepthValue[0], m_clearDepthValue[1]);
  std::swap(m_clearStencilPending[0], m_clearStencilPending[1]);
  std::swap(m_clearStencilPendingSingle[0], m_clearStencilPendingSingle[1]);
  std::swap(m_clearStencilValue[0], m_clearStencilValue[1]);

  if (swapDecision.deferPresent) {
    m_frontFlushTimer.ArmEarlier(swapDecision.deadline);
  }

  const auto presentUs = std::chrono::duration_cast<std::chrono::microseconds>(
                             std::chrono::steady_clock::now() - presentStart)
                             .count();
  const float maxFps = m_config.maxFps;
  if (m_surfaceHost.IsStandaloneMode()) {
    // Dispatch any post-commit window events (forced on initial frames,
    // throttled at 4ms during steady-state high-FPS rendering).
    m_surfaceHost.PollEvents(/*force=*/false);
  }
  lock.unlock();

  auto& telemetry = TelemetryManager::GetInstance();
  telemetry.RecordPresentTimeUs(presentUs);
  auto& tracker = telemetry.GetFrameTracker();
  tracker.MarkFrameEnd(maxFps);
  tracker.MarkFrameStart();

  return true;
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
bool VulkanBackend::CreateInstance() {
  vk::ApplicationInfo appInfo("glide-ng", VK_MAKE_VERSION(1, 0, 0), "No Engine",
                              VK_MAKE_VERSION(1, 0, 0), VK_API_VERSION_1_1);
  vk::InstanceCreateInfo createInfo({}, &appInfo);

  std::vector<const char*> requiredExtensions;

  // Load Vulkan instance extensions required by SDL2 for surface creation!
  bool shouldLoadExtensions = !m_config.forceNoWindow;
#if defined(__linux__)
  const char* display = std::getenv("DISPLAY");
  const char* waylandDisplay = std::getenv("WAYLAND_DISPLAY");
  if (!display && !waylandDisplay) {
    shouldLoadExtensions = false;
  }
#endif

  if (shouldLoadExtensions) {
    std::unordered_set<std::string> availableExtensions;
    try {
      for (const auto& ext : vk::enumerateInstanceExtensionProperties()) {
        availableExtensions.insert(ext.extensionName.data());
      }
    } catch (const std::exception& e) {
      GLIDE_LOG(WARN, "Vulkan",
                "Failed to enumerate Vulkan instance extensions: " << e.what());
    }

    auto enableIfAvailable = [&](const char* extName) {
      if (availableExtensions.count(extName) > 0) {
        requiredExtensions.push_back(extName);
        GLIDE_LOG(INFO, "Vulkan",
                  "Enabled Vulkan WSI instance extension: " << extName);
      }
    };

    enableIfAvailable(VK_KHR_SURFACE_EXTENSION_NAME);
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_X11)
    enableIfAvailable(VK_KHR_XLIB_SURFACE_EXTENSION_NAME);
    enableIfAvailable("VK_KHR_xcb_surface");
#endif
#if defined(__unix__) && !defined(__APPLE__) && defined(HAVE_WAYLAND)
    enableIfAvailable(VK_KHR_WAYLAND_SURFACE_EXTENSION_NAME);
#endif
#if defined(_WIN32)
    enableIfAvailable(VK_KHR_WIN32_SURFACE_EXTENSION_NAME);
#endif
  } else {
    GLIDE_LOG(INFO, "Vulkan",
              "No active display environment or forceNoWindow is set. "
              "Skipping Vulkan WSI instance extensions.");
  }

  createInfo.setEnabledExtensionCount(
      static_cast<uint32_t>(requiredExtensions.size()));
  createInfo.setPpEnabledExtensionNames(requiredExtensions.data());

  if (enableValidationLayers) {
    createInfo.setEnabledLayerCount(
        static_cast<uint32_t>(validationLayers.size()));
    createInfo.setPpEnabledLayerNames(validationLayers.data());
  } else {
    createInfo.setEnabledLayerCount(0);
  }

  m_instance = vk::createInstanceUnique(createInfo);
#if defined(_WIN32)
  VULKAN_HPP_DEFAULT_DISPATCHER.init(*m_instance);
#endif
  return true;
}

bool VulkanBackend::SelectPhysicalDevice() {
  auto devices = m_instance->enumeratePhysicalDevices();
  if (devices.empty()) {
    GLIDE_LOG(
        CRITICAL, "Vulkan",
        "Zero Vulkan compatible hardware/software devices found on host.");
    return false;
  }

  auto mapDeviceKind = [](vk::PhysicalDeviceType t) -> VulkanDeviceKind {
    switch (t) {
      case vk::PhysicalDeviceType::eIntegratedGpu:
        return VulkanDeviceKind::IntegratedGpu;
      case vk::PhysicalDeviceType::eDiscreteGpu:
        return VulkanDeviceKind::DiscreteGpu;
      case vk::PhysicalDeviceType::eVirtualGpu:
        return VulkanDeviceKind::VirtualGpu;
      case vk::PhysicalDeviceType::eCpu:
        return VulkanDeviceKind::Cpu;
      default:
        return VulkanDeviceKind::Other;
    }
  };

  std::vector<VulkanDeviceCandidate> candidates;
  candidates.reserve(devices.size());
  for (size_t i = 0; i < devices.size(); ++i) {
    const auto props = devices[i].getProperties();
    bool hasGraphics = false;
    for (const auto& q : devices[i].getQueueFamilyProperties()) {
      if (q.queueFlags & vk::QueueFlagBits::eGraphics) {
        hasGraphics = true;
        break;
      }
    }
    VulkanDeviceCandidate cand;
    cand.name = props.deviceName.data();
    cand.kind = mapDeviceKind(props.deviceType);
    cand.hasGraphicsQueue = hasGraphics;
    GLIDE_LOG(DEBUG, "Vulkan",
              "Enumerated Adapter [" << i << "] : " << cand.name << " ("
                  << vk::to_string(props.deviceType)
                  << ", graphics=" << (hasGraphics ? "yes" : "no") << ")");
    candidates.push_back(std::move(cand));
  }

  const int chosenIdx = SelectVulkanDeviceCandidate(
      candidates, m_config.gpuPreference, m_config.gpuNameMatch);
  if (chosenIdx < 0 || static_cast<size_t>(chosenIdx) >= devices.size()) {
    std::ostringstream availSs;
    for (size_t i = 0; i < candidates.size(); ++i) {
      if (i > 0) availSs << "; ";
      availSs << "[" << i << "] " << candidates[i].name << " ("
              << vk::to_string(devices[i].getProperties().deviceType) << ")";
    }
    GLIDE_LOG(WARN, "Vulkan",
              "No graphics-capable Vulkan adapter matches gpu='"
                  << FormatGpuPreferenceFull(m_config.gpuPreference,
                                             m_config.gpuNameMatch)
                  << "' (enumerated: " << availSs.str()
                  << "). Hint: check VK_DRIVER_FILES / MESA_VK_DEVICE_SELECT "
                     "or use gpu=default.");
    return false;
  }

  m_physicalDevice = devices[static_cast<size_t>(chosenIdx)];
  vk::PhysicalDeviceProperties props = m_physicalDevice.getProperties();
  m_isCpuVulkanDevice = (props.deviceType == vk::PhysicalDeviceType::eCpu);

  std::ostringstream logStream;
  logStream << "\n--- Active Vulkan Execution Adapter ---\n"
            << "  Adapter     : [" << chosenIdx << "] "
            << props.deviceName.data() << "\n"
            << "    API Ver   : " << VK_VERSION_MAJOR(props.apiVersion) << "."
            << VK_VERSION_MINOR(props.apiVersion) << "."
            << VK_VERSION_PATCH(props.apiVersion) << "\n"
            << "    Dev Type  : " << vk::to_string(props.deviceType) << "\n"
            << "    Policy    : "
            << FormatGpuPreferenceFull(m_config.gpuPreference,
                                       m_config.gpuNameMatch)
            << "\n"
            << "----------------------------------------";
  GLIDE_LOG(INFO, "Vulkan", logStream.str());

  if (m_isCpuVulkanDevice && sizeof(void*) <= 4) {
    GLIDE_LOG(INFO, "Vulkan",
              "32-bit CPU Vulkan adapter detected ("
                  << props.deviceName.data()
                  << "): using lean staging/vertex buffers to preserve 32-bit "
                     "VA space (hint: set LP_NUM_THREADS=4 or "
                     "backend=software if a high-core-count host runs low on "
                     "32-bit memory).");
  }

  return true;
}

bool VulkanBackend::CreateLogicalDevice() {
  auto queueFamilies = m_physicalDevice.getQueueFamilyProperties();
  int index = 0;
  bool found = false;
  m_graphicsQueueSupportsCompute = false;
  for (const auto& q : queueFamilies) {
    if (q.queueFlags & vk::QueueFlagBits::eGraphics) {
      m_graphicsQueueFamilyIndex = index;
      m_graphicsQueueSupportsCompute =
          static_cast<bool>(q.queueFlags & vk::QueueFlagBits::eCompute);
      found = true;
      break;
    }
    index++;
  }

  if (!found) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "Vulkan adapter lacks graphics command submission queue.");
    return false;
  }

  float priority = 1.0f;
  vk::DeviceQueueCreateInfo queueInfo({}, m_graphicsQueueFamilyIndex, 1,
                                      &priority);

  // Query and enable dynamic depth clamping to prevent out-of-bounds Z clipping
  vk::PhysicalDeviceFeatures deviceFeatures;
  auto supportedFeatures = m_physicalDevice.getFeatures();
  if (supportedFeatures.depthClamp) {
    deviceFeatures.depthClamp = true;
    m_depthClampEnabled = true;
    GLIDE_LOG(INFO, "Vulkan",
              "Vulkan Depth Clamping physical device feature enabled.");
  } else {
    m_depthClampEnabled = false;
    GLIDE_LOG(WARN, "Vulkan",
              "Vulkan Depth Clamping NOT supported on host device!");
  }

  if (supportedFeatures.dualSrcBlend) {
    deviceFeatures.dualSrcBlend = true;
    GLIDE_LOG(INFO, "Vulkan",
              "Vulkan Dual-Source Blending physical device feature enabled.");
  } else {
    GLIDE_LOG(WARN, "Vulkan",
              "Vulkan Dual-Source Blending NOT supported by host GPU! Pre-fog "
              "blending will be degraded.");
  }

  m_textureCompressionBcEnabled = false;
  if (supportedFeatures.textureCompressionBC) {
    const auto reqFlags = vk::FormatFeatureFlagBits::eSampledImage |
                          vk::FormatFeatureFlagBits::eTransferDst;
    const auto p1 = m_physicalDevice.getFormatProperties(
        vk::Format::eBc1RgbaUnormBlock);
    const auto p2 =
        m_physicalDevice.getFormatProperties(vk::Format::eBc2UnormBlock);
    const auto p3 =
        m_physicalDevice.getFormatProperties(vk::Format::eBc3UnormBlock);
    if ((p1.optimalTilingFeatures & reqFlags) == reqFlags &&
        (p2.optimalTilingFeatures & reqFlags) == reqFlags &&
        (p3.optimalTilingFeatures & reqFlags) == reqFlags) {
      deviceFeatures.textureCompressionBC = true;
      m_textureCompressionBcEnabled = true;
      GLIDE_LOG(INFO, "Vulkan",
                "Vulkan BC1/BC2/BC3 (DXT1/DXT3/DXT5) hardware texture "
                "compression enabled.");
    }
  }

  std::vector<const char*> deviceExtensions;
  auto availableExtensions =
      m_physicalDevice.enumerateDeviceExtensionProperties();
  bool swapchainSupported = false;
  for (const auto& ext : availableExtensions) {
    if (std::strcmp(ext.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
      swapchainSupported = true;
      break;
    }
  }

  if (swapchainSupported) {
    deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    GLIDE_LOG(
        INFO, "Vulkan",
        "VK_KHR_swapchain logical device extension supported and enabled.");
  } else if (!m_config.forceNoWindow) {
    GLIDE_LOG(CRITICAL, "Vulkan",
              "VK_KHR_swapchain extension is required for windowed "
              "presentation but not supported by host GPU.");
    return false;
  }

  vk::DeviceCreateInfo deviceInfo({}, 1, &queueInfo);
  deviceInfo.setPEnabledFeatures(&deviceFeatures);
  deviceInfo.setEnabledExtensionCount(
      static_cast<uint32_t>(deviceExtensions.size()));
  deviceInfo.setPpEnabledExtensionNames(deviceExtensions.data());

  m_device = m_physicalDevice.createDeviceUnique(deviceInfo);
#if defined(_WIN32)
  VULKAN_HPP_DEFAULT_DISPATCHER.init(*m_device);
#endif
  m_graphicsQueue = m_device->getQueue(m_graphicsQueueFamilyIndex, 0);

  // 2.5. Initialize persistent Vulkan pipeline cache from disk!
  const std::string& cachePath =
      m_config.vkCachePath.empty() ? std::string(DEFAULT_VK_CACHE_FILE)
                                   : m_config.vkCachePath;

  std::vector<char> cacheData;
  std::ifstream cacheFile(cachePath, std::ios::binary | std::ios::ate);
  if (cacheFile.is_open()) {
    std::streamsize size = cacheFile.tellg();
    cacheFile.seekg(0, std::ios::beg);
    cacheData.resize(size);
    if (cacheFile.read(cacheData.data(), size)) {
      GLIDE_LOG(INFO, "Vulkan",
                "Successfully loaded persistent pipeline cache binary ("
                    << size << " bytes) from " << cachePath);
    } else {
      cacheData.clear();
      GLIDE_LOG(WARN, "Vulkan",
                "Failed to read pipeline cache file: " << cachePath);
    }
    cacheFile.close();
  } else {
    GLIDE_LOG(INFO, "Vulkan",
              "No pre-existing pipeline cache file found at "
                  << cachePath << ". Starting with a fresh cache.");
  }

  vk::PipelineCacheCreateInfo cacheInfo;
  if (!cacheData.empty()) {
    cacheInfo.initialDataSize = cacheData.size();
    cacheInfo.pInitialData = cacheData.data();
  }
  m_vkPipelineCache = m_device->createPipelineCacheUnique(cacheInfo);

  vk::CommandPoolCreateInfo poolInfo(
      vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
      m_graphicsQueueFamilyIndex);
  vk::FenceCreateInfo fenceInfo(
      vk::FenceCreateFlagBits::eSignaled);  // Start signaled so first wait
                                            // succeeds immediately!

  for (uint32_t i = 0; i < 2; ++i) {
    m_commandPools[i] = m_device->createCommandPoolUnique(poolInfo);

    vk::CommandBufferAllocateInfo allocInfo(
        m_commandPools[i].get(), vk::CommandBufferLevel::ePrimary, 2);
    auto bufs = m_device->allocateCommandBuffersUnique(allocInfo);
    m_commandBuffers[i] = std::move(bufs[0]);
    m_uploadCommandBuffers[i] = std::move(bufs[1]);
    m_uploadCmdHasWork[i] = false;
    m_uploadCmdNeedsReset[i] = false;

    m_fences[i] = m_device->createFenceUnique(fenceInfo);
  }
  m_midFrameFence = m_device->createFenceUnique(vk::FenceCreateInfo{});

  m_currentFrameSlot = 0;
  m_primaryCmdHasTexUploads = false;
  m_commandBuffer = &m_commandBuffers[0].get();

  // 2.6. Pre-allocate and permanently map persistent Texture Staging Buffer
  // (dynamically sized based on m_texStagingSlotSize * 2)
  const uint32_t stagingSize = m_texStagingSlotSize * 2;
  vk::BufferCreateInfo texStagingInfo({}, stagingSize,
                                      vk::BufferUsageFlagBits::eTransferSrc);
  m_texStagingBuffer = m_device->createBufferUnique(texStagingInfo);

  auto texStagingReqs =
      m_device->getBufferMemoryRequirements(m_texStagingBuffer.get());
  uint32_t texStagingTypeIndex =
      FindMemoryType(texStagingReqs.memoryTypeBits,
                     vk::MemoryPropertyFlagBits::eHostVisible |
                         vk::MemoryPropertyFlagBits::eHostCoherent);
  vk::MemoryAllocateInfo texStagingAlloc(texStagingReqs.size,
                                         texStagingTypeIndex);
  m_texStagingMemory = m_device->allocateMemoryUnique(texStagingAlloc);
  m_device->bindBufferMemory(m_texStagingBuffer.get(), m_texStagingMemory.get(),
                             0);

  m_texStagingMap =
      m_device->mapMemory(m_texStagingMemory.get(), 0, stagingSize);

  // Initialize double-buffered offsets
  m_texStagingOffsets[0] = 0;
  m_texStagingOffsets[1] = m_texStagingSlotSize;

  return true;
}

bool VulkanBackend::CreateHeadlessRenderTarget(uint32_t width,
                                               uint32_t height) {
  vk::SampleCountFlagBits samples =
      static_cast<vk::SampleCountFlagBits>(m_msaaSamples);

  // 1. Allocate depth image for hardware depth-testing support (Shared!)
  const auto depthFmtProps = m_physicalDevice.getFormatProperties(m_depthFormat);
  const bool canSampleDepth = static_cast<bool>(
      depthFmtProps.optimalTilingFeatures &
      vk::FormatFeatureFlagBits::eSampledImage);
  vk::ImageUsageFlags depthUsage =
      vk::ImageUsageFlagBits::eDepthStencilAttachment |
      vk::ImageUsageFlagBits::eTransferSrc |
      vk::ImageUsageFlagBits::eTransferDst;
  if (canSampleDepth) {
    depthUsage |= vk::ImageUsageFlagBits::eSampled;
  }
  vk::ImageCreateInfo depthImageInfo(
      {}, vk::ImageType::e2D, m_depthFormat, vk::Extent3D(width, height, 1), 1,
      1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal, depthUsage);
  m_depthImage = m_device->createImageUnique(depthImageInfo);

  auto depthMemReqs = m_device->getImageMemoryRequirements(m_depthImage.get());
  uint32_t depthTypeIndex = FindMemoryType(
      depthMemReqs.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal);
  vk::MemoryAllocateInfo depthAllocInfo(depthMemReqs.size, depthTypeIndex);
  m_depthImageMemory = m_device->allocateMemoryUnique(depthAllocInfo);
  m_device->bindImageMemory(m_depthImage.get(), m_depthImageMemory.get(), 0);

  vk::ImageViewCreateInfo depthViewInfo(
      {}, m_depthImage.get(), vk::ImageViewType::e2D, m_depthFormat, {},
      {DepthStencilAspectMask(), 0, 1, 0, 1});
  m_depthImageView = m_device->createImageViewUnique(depthViewInfo);

  m_depthSampleView.reset();
  m_depthSampleable = false;
  m_auxDepthPackDescDirty = true;
  if (canSampleDepth) {
    // Single-aspect depth view required by Vulkan spec for sampler2D.
    vk::ImageViewCreateInfo depthSampleInfo(
        {}, m_depthImage.get(), vk::ImageViewType::e2D, m_depthFormat, {},
        {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});
    m_depthSampleView = m_device->createImageViewUnique(depthSampleInfo);
    m_depthSampleable = true;
  }

  // 1.1 Allocate Multi-sampled Depth image if MSAA is enabled
  m_msaaDepthSampleable = false;
  m_msaaDepthSampleView.reset();
  m_msaaDepthDirty = false;
  if (m_msaaSamples > 1) {
    const auto devProps = m_physicalDevice.getProperties();
    const bool canSampleMsaaDepth =
        canSampleDepth &&
        static_cast<bool>(devProps.limits.sampledImageDepthSampleCounts &
                          samples);
    vk::ImageUsageFlags msaaDepthUsage =
        vk::ImageUsageFlagBits::eDepthStencilAttachment |
        vk::ImageUsageFlagBits::eTransferDst;
    if (canSampleMsaaDepth) {
      msaaDepthUsage |= vk::ImageUsageFlagBits::eSampled;
    }
    vk::ImageCreateInfo msaaDepthInfo(
        {}, vk::ImageType::e2D, m_depthFormat, vk::Extent3D(width, height, 1),
        1, 1, samples, vk::ImageTiling::eOptimal, msaaDepthUsage);
    m_msaaDepthImage = m_device->createImageUnique(msaaDepthInfo);

    auto msaaDepthMemReqs =
        m_device->getImageMemoryRequirements(m_msaaDepthImage.get());
    uint32_t msaaDepthTypeIndex =
        FindMemoryType(msaaDepthMemReqs.memoryTypeBits,
                       vk::MemoryPropertyFlagBits::eDeviceLocal);
    vk::MemoryAllocateInfo msaaDepthAlloc(msaaDepthMemReqs.size,
                                          msaaDepthTypeIndex);
    m_msaaDepthImageMemory = m_device->allocateMemoryUnique(msaaDepthAlloc);
    m_device->bindImageMemory(m_msaaDepthImage.get(),
                              m_msaaDepthImageMemory.get(), 0);

    vk::ImageViewCreateInfo msaaDepthViewInfo(
        {}, m_msaaDepthImage.get(), vk::ImageViewType::e2D, m_depthFormat, {},
        {DepthStencilAspectMask(), 0, 1, 0, 1});
    m_msaaDepthImageView = m_device->createImageViewUnique(msaaDepthViewInfo);

    if (canSampleMsaaDepth) {
      // Single-aspect depth view required by Vulkan spec for sampler2DMS.
      vk::ImageViewCreateInfo sampleViewInfo(
          {}, m_msaaDepthImage.get(), vk::ImageViewType::e2D, m_depthFormat, {},
          {vk::ImageAspectFlagBits::eDepth, 0, 1, 0, 1});
      m_msaaDepthSampleView = m_device->createImageViewUnique(sampleViewInfo);
      m_msaaDepthSampleable = true;
    }
  }

  // 2. Allocate Double-Buffered Color Images and Framebuffers (i=0 for BACK,
  // i=1 for FRONT)
  for (int i = 0; i < 2; ++i) {
    // 2.1 Allocate Single-sampled Resolve/Present Target
    vk::ImageCreateInfo imageInfo(
        {}, vk::ImageType::e2D, m_colorFormat, vk::Extent3D(width, height, 1),
        1, 1, vk::SampleCountFlagBits::e1, vk::ImageTiling::eOptimal,
        vk::ImageUsageFlagBits::eColorAttachment |
            vk::ImageUsageFlagBits::eSampled |
            vk::ImageUsageFlagBits::eTransferSrc |
            vk::ImageUsageFlagBits::eTransferDst);

    m_headlessImages[i] = m_device->createImageUnique(imageInfo);

    auto memReqs =
        m_device->getImageMemoryRequirements(m_headlessImages[i].get());
    uint32_t typeIndex = FindMemoryType(
        memReqs.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal);
    vk::MemoryAllocateInfo allocInfo(memReqs.size, typeIndex);

    m_headlessImageMemories[i] = m_device->allocateMemoryUnique(allocInfo);
    m_device->bindImageMemory(m_headlessImages[i].get(),
                              m_headlessImageMemories[i].get(), 0);

    vk::ImageViewCreateInfo viewInfo(
        {}, m_headlessImages[i].get(), vk::ImageViewType::e2D, m_colorFormat,
        {}, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
    m_headlessImageViews[i] = m_device->createImageViewUnique(viewInfo);

    // 2.2 Allocate persistent Multi-sampled Color target if MSAA is enabled
    // (explicit vkCmdResolveImage resolves into m_headlessImages[i] on demand)
    if (m_msaaSamples > 1) {
      vk::ImageCreateInfo msaaColorInfo(
          {}, vk::ImageType::e2D, m_colorFormat, vk::Extent3D(width, height, 1),
          1, 1, samples, vk::ImageTiling::eOptimal,
          vk::ImageUsageFlagBits::eColorAttachment |
              vk::ImageUsageFlagBits::eTransferSrc |
              vk::ImageUsageFlagBits::eTransferDst);
      m_msaaColorImages[i] = m_device->createImageUnique(msaaColorInfo);

      auto msaaMemReqs =
          m_device->getImageMemoryRequirements(m_msaaColorImages[i].get());
      uint32_t msaaTypeIndex = FindMemoryType(
          msaaMemReqs.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal);
      vk::MemoryAllocateInfo msaaAllocInfo(msaaMemReqs.size, msaaTypeIndex);

      m_msaaColorImageMemories[i] =
          m_device->allocateMemoryUnique(msaaAllocInfo);
      m_device->bindImageMemory(m_msaaColorImages[i].get(),
                                m_msaaColorImageMemories[i].get(), 0);

      vk::ImageViewCreateInfo msaaViewInfo(
          {}, m_msaaColorImages[i].get(), vk::ImageViewType::e2D, m_colorFormat,
          {}, {vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1});
      m_msaaColorImageViews[i] = m_device->createImageViewUnique(msaaViewInfo);
    }

    // 2.3 Create Framebuffers (2 attachments each: color + depth)
    if (m_msaaSamples > 1) {
      std::array<vk::ImageView, 2> msaaAttachments = {
          m_msaaColorImageViews[i].get(), m_msaaDepthImageView.get()};
      vk::FramebufferCreateInfo msaaFbInfo(
          {}, m_renderPass.get(), static_cast<uint32_t>(msaaAttachments.size()),
          msaaAttachments.data(), width, height, 1);
      m_headlessFramebuffers[i] = m_device->createFramebufferUnique(msaaFbInfo);

      std::array<vk::ImageView, 2> singleAttachments = {
          m_headlessImageViews[i].get(), m_depthImageView.get()};
      vk::FramebufferCreateInfo singleFbInfo(
          {}, m_singleSampleRenderPass.get(),
          static_cast<uint32_t>(singleAttachments.size()),
          singleAttachments.data(), width, height, 1);
      m_singleSampleFramebuffers[i] =
          m_device->createFramebufferUnique(singleFbInfo);
    } else {
      std::array<vk::ImageView, 2> fboAttachments = {
          m_headlessImageViews[i].get(), m_depthImageView.get()};
      vk::FramebufferCreateInfo fbInfo(
          {}, m_renderPass.get(), static_cast<uint32_t>(fboAttachments.size()),
          fboAttachments.data(), width, height, 1);
      m_headlessFramebuffers[i] = m_device->createFramebufferUnique(fbInfo);
      m_singleSampleFramebuffers[i].reset();
    }
  }

  // Create the CPU staging buffers (Double-Buffered)
  vk::BufferCreateInfo bufInfo({}, width * height * 4,
                               vk::BufferUsageFlagBits::eTransferDst |
                                   vk::BufferUsageFlagBits::eTransferSrc |
                                   vk::BufferUsageFlagBits::eStorageBuffer);

  for (uint32_t i = 0; i < 2; ++i) {
    m_headlessPixelBuffers[i] = m_device->createBufferUnique(bufInfo);

    auto bufReqs =
        m_device->getBufferMemoryRequirements(m_headlessPixelBuffers[i].get());
    bool isCached = false;
    uint32_t bufTypeIndex = FindHostReadbackMemoryType(
        bufReqs.memoryTypeBits, m_headlessPixelCoherent[i], isCached);
    m_headlessPixelCached[i] = isCached;
    if (i == 0) {
      GLIDE_LOG(DEBUG, "Vulkan",
                "Headless LFB staging buffer memoryType="
                    << bufTypeIndex
                    << " (cached=" << (isCached ? "yes" : "no")
                    << ", coherent="
                    << (m_headlessPixelCoherent[i] ? "yes" : "no") << ")");
    }
    vk::MemoryAllocateInfo bufAlloc(bufReqs.size, bufTypeIndex);

    m_headlessPixelMemories[i] = m_device->allocateMemoryUnique(bufAlloc);
    m_device->bindBufferMemory(m_headlessPixelBuffers[i].get(),
                               m_headlessPixelMemories[i].get(), 0);

    m_gpuStagingMaps[i] = m_device->mapMemory(m_headlessPixelMemories[i].get(),
                                              0, width * height * 4);
    if (!m_gpuStagingMaps[i]) {
      GLIDE_LOG(CRITICAL, "Vulkan",
                "Failed to map headless host memory map for slot " << i << "!");
      return false;
    }

    // Pre-initialize GPU staging buffer to opaque black
    std::memset(m_gpuStagingMaps[i], 0xFF, width * height * 4);
    if (!m_headlessPixelCoherent[i]) {
      vk::MappedMemoryRange initRange(m_headlessPixelMemories[i].get(), 0,
                                      VK_WHOLE_SIZE);
      m_device->flushMappedMemoryRanges(initRange);
    }
  }

  // Configure lazily-allocated CPU LFB staging (0 bytes until LFB is touched)
  m_lfbStaging.Configure(width, height, /*allocateEagerly=*/false);
  InvalidateLfbReadCache_Locked(0);
  InvalidateLfbReadCache_Locked(1);
  InvalidateAuxDepthShadow_Locked();
  m_activeRenderBuffer = 1;  // GR_BUFFER_BACKBUFFER

  return true;
}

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

void VulkanBackend::SetGamma(float gamma) {
  std::lock_guard<std::mutex> lock(m_mutex);
  GLIDE_LOG(INFO, "Vulkan", "SetGamma: value=" << gamma);
  m_gammaCorrectionValue = gamma;
  if (gamma <= 0.0f) gamma = 1.0f;
  for (int i = 0; i < 256; i++) {
    m_lutR[i] = static_cast<uint8_t>(
        std::pow(i / 255.0f, 1.0f / gamma) * 255.0f + 0.5f);
    m_lutG[i] = m_lutR[i];
    m_lutB[i] = m_lutR[i];
  }
  m_useGammaLut = (gamma != 1.0f);
  m_gammaLutDirty = true;
}

void VulkanBackend::LoadGammaTable(uint32_t nentries, const uint32_t* rTable,
                                   const uint32_t* gTable,
                                   const uint32_t* bTable) {
  std::lock_guard<std::mutex> lock(m_mutex);
  GLIDE_LOG(DEBUG, "Vulkan", "LoadGammaTable: nentries=" << nentries);
  if (nentries == 0 || (!rTable && !gTable && !bTable)) return;
  const uint32_t count = std::min(nentries, 256u);
  for (uint32_t i = 0; i < count; i++) {
    if (rTable) m_lutR[i] = static_cast<uint8_t>(rTable[i] & 0xFFu);
    if (gTable) m_lutG[i] = static_cast<uint8_t>(gTable[i] & 0xFFu);
    if (bTable) m_lutB[i] = static_cast<uint8_t>(bTable[i] & 0xFFu);
  }
  m_useGammaLut = true;
  m_gammaLutDirty = true;
}

}  // namespace GlideWrapper
