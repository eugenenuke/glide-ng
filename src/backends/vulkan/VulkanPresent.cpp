#include "VulkanBackend.h"
#include "VulkanInternal.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

#include "core/Logger.h"
#include "core/Telemetry.h"

namespace GlideWrapper {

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
