// The launcher's Direct3D 11 device and swap chain, and the textures its pictures use. Dear ImGui draws
// through its DX11 backend: the SDK builds SDL3 without SDL_render, and D3D11 is part of Windows (and of
// Proton, through DXVK, on the Steam Deck). On Linux, SDL's GPU API (Vulkan) in its place.

#pragma once

#include <imgui.h>

#include <cstdint>

#ifdef _WIN32
struct ID3D11Device;
struct ID3D11DeviceContext;
#else
struct SDL_GPUDevice;
struct ImDrawData;
#endif

namespace ui::gfx {

#ifdef _WIN32
// Creates the device and a flip-model swap chain for the window. False if Direct3D 11 is not available.
bool Init(void* hwnd);
void Shutdown();
ID3D11Device* Device();
ID3D11DeviceContext* Context();
#else
// Linux (gfx_sdlgpu.cpp): SDL's GPU API on Vulkan, the window (an SDL_Window) claimed for it, V-Sync. Dear ImGui draws
// through its SDL_GPU backend. False if no Vulkan device could be made.
bool Init(void* sdl_window);
void Shutdown();
SDL_GPUDevice* Device();
// The swap chain's texture format, for ImGui's backend.
int ColorTargetFormat();
// Clears the window to `clear_color`, draws what ImGui made and presents it (BeginFrame and Present in one: the
// backend uploads its vertices before the render pass).
void Render(ImDrawData* draw_data, ImU32 clear_color);
#endif

// After the window's size in pixels changed.
void Resize(int width, int height);

#ifdef _WIN32
// Clears the back buffer and binds it, then presents what ImGui drew (on the next vblank).
void BeginFrame(ImU32 clear_color);
void Present();
#endif
// The window's swap chain made again (a stuck flip, the game's exit): `why` for the log.
void RecreateSwapChain(const char* why);

// RGBA pixels (straight alpha) as a texture ImGui can draw; 0 if it could not be created.
ImTextureID CreateTexture(const uint8_t* rgba, int width, int height);
void DestroyTexture(ImTextureID texture);

}  // namespace ui::gfx
