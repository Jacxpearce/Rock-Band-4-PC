// The launcher's graphics on Linux (gfx.h): SDL's GPU API, on Vulkan (the SDK builds SDL3 with Vulkan and without
// SDL_render or OpenGL). gfx.cpp is the Windows build's, Direct3D 11.

#ifndef _WIN32

#include "ui/gfx.h"

#include <SDL3/SDL_gpu.h>
#include <SDL3/SDL_video.h>
#include <imgui_impl_sdlgpu3.h>

#include <cstring>

#include "launcher_log.h"

namespace ui::gfx {
namespace {

SDL_GPUDevice* g_device = nullptr;
SDL_Window* g_window = nullptr;

void Claim() {
  if (!SDL_ClaimWindowForGPUDevice(g_device, g_window)) {
    launcher::Log("SDL GPU: the window could not be claimed (%s)", SDL_GetError());
    return;
  }
  // V-Sync, as the Windows build presents (one frame each refresh).
  SDL_SetGPUSwapchainParameters(g_device, g_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC);
}

}  // namespace

bool Init(void* sdl_window) {
  g_window = static_cast<SDL_Window*>(sdl_window);
  g_device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, "vulkan");
  if (!g_device) {
    launcher::Log("SDL GPU: no device (%s)", SDL_GetError());
    return false;
  }
  launcher::Log("SDL GPU: %s", SDL_GetGPUDeviceDriver(g_device));
  if (!SDL_ClaimWindowForGPUDevice(g_device, g_window)) {
    launcher::Log("SDL GPU: the window could not be claimed (%s)", SDL_GetError());
    SDL_DestroyGPUDevice(g_device);
    g_device = nullptr;
    return false;
  }
  SDL_SetGPUSwapchainParameters(g_device, g_window, SDL_GPU_SWAPCHAINCOMPOSITION_SDR, SDL_GPU_PRESENTMODE_VSYNC);
  return true;
}

void Shutdown() {
  if (!g_device) return;
  SDL_WaitForGPUIdle(g_device);
  if (g_window) SDL_ReleaseWindowFromGPUDevice(g_device, g_window);
  SDL_DestroyGPUDevice(g_device);
  g_device = nullptr;
  g_window = nullptr;
}

SDL_GPUDevice* Device() { return g_device; }

int ColorTargetFormat() { return int(SDL_GetGPUSwapchainTextureFormat(g_device, g_window)); }

// The swap chain follows the window's size by itself.
void Resize(int, int) {}

void RecreateSwapChain(const char* why) {
  if (!g_device || !g_window) return;
  SDL_WaitForGPUIdle(g_device);
  SDL_ReleaseWindowFromGPUDevice(g_device, g_window);
  Claim();
  launcher::Log("SDL GPU: the swap chain made again (%s)", why);
}

void Render(ImDrawData* draw_data, ImU32 clear_color) {
  if (!g_device) return;
  SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(g_device);
  if (!commands) {
    launcher::Log("SDL GPU: no command buffer (%s)", SDL_GetError());
    return;
  }
  SDL_GPUTexture* target = nullptr;
  if (!SDL_WaitAndAcquireGPUSwapchainTexture(commands, g_window, &target, nullptr, nullptr)) {
    static bool logged = false;
    if (!logged) {
      logged = true;
      launcher::Log("SDL GPU: no swap chain texture (%s)", SDL_GetError());
    }
  }
  const bool minimized = !draw_data || draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f;
  if (target && !minimized) {
    ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, commands);
    ImVec4 c = ImGui::ColorConvertU32ToFloat4(clear_color);
    SDL_GPUColorTargetInfo color = {};
    color.texture = target;
    color.clear_color = SDL_FColor{c.x, c.y, c.z, c.w};
    color.load_op = SDL_GPU_LOADOP_CLEAR;
    color.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(commands, &color, 1, nullptr);
    ImGui_ImplSDLGPU3_RenderDrawData(draw_data, commands, pass);
    SDL_EndGPURenderPass(pass);
  }
  SDL_SubmitGPUCommandBuffer(commands);
}

ImTextureID CreateTexture(const uint8_t* rgba, int width, int height) {
  if (!g_device || !rgba || width <= 0 || height <= 0) return ImTextureID_Invalid;
  SDL_GPUTextureCreateInfo info = {};
  info.type = SDL_GPU_TEXTURETYPE_2D;
  info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
  info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
  info.width = uint32_t(width);
  info.height = uint32_t(height);
  info.layer_count_or_depth = 1;
  info.num_levels = 1;
  SDL_GPUTexture* texture = SDL_CreateGPUTexture(g_device, &info);
  if (!texture) return ImTextureID_Invalid;

  const uint32_t bytes = uint32_t(width) * uint32_t(height) * 4;
  SDL_GPUTransferBufferCreateInfo transfer_info = {};
  transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
  transfer_info.size = bytes;
  SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(g_device, &transfer_info);
  if (!transfer) {
    SDL_ReleaseGPUTexture(g_device, texture);
    return ImTextureID_Invalid;
  }
  if (void* mapped = SDL_MapGPUTransferBuffer(g_device, transfer, false)) {
    std::memcpy(mapped, rgba, bytes);
    SDL_UnmapGPUTransferBuffer(g_device, transfer);
  }
  SDL_GPUCommandBuffer* commands = SDL_AcquireGPUCommandBuffer(g_device);
  if (!commands) {
    SDL_ReleaseGPUTransferBuffer(g_device, transfer);
    SDL_ReleaseGPUTexture(g_device, texture);
    return ImTextureID_Invalid;
  }
  SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(commands);
  SDL_GPUTextureTransferInfo source = {};
  source.transfer_buffer = transfer;
  source.pixels_per_row = uint32_t(width);
  source.rows_per_layer = uint32_t(height);
  SDL_GPUTextureRegion region = {};
  region.texture = texture;
  region.w = uint32_t(width);
  region.h = uint32_t(height);
  region.d = 1;
  SDL_UploadToGPUTexture(copy, &source, &region, false);
  SDL_EndGPUCopyPass(copy);
  SDL_SubmitGPUCommandBuffer(commands);
  SDL_ReleaseGPUTransferBuffer(g_device, transfer);  // freed once the copy is done
  // ImGui's SDL_GPU backend takes the texture as the id.
  return ImTextureID(intptr_t(texture));
}

void DestroyTexture(ImTextureID texture) {
  if (g_device && texture != ImTextureID_Invalid) {
    // Released once no submitted frame uses it any more.
    SDL_ReleaseGPUTexture(g_device, reinterpret_cast<SDL_GPUTexture*>(intptr_t(texture)));
  }
}

}  // namespace ui::gfx

#endif  // _WIN32
