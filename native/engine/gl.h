// The game speaks Vulkan. With opengl::on, gl.cpp answers in its place, with OpenGL 4.6.
#pragma once
#include "dx12.h"
#include <cstddef>
#include <string>
#ifdef _WIN32
#include <windows.h>

namespace opengl {
extern bool on;  // to be set before the first Vulkan call of the program, and not changed after it

// where in Globals the addresses of what the processor writes or reads stand
struct Places {
  size_t planet, ui, state, gear, out, in;
};

extern Places at;

FARPROC function(const char* vulkanName);  // called by the hook in dx12.cpp; nullptr: there is none
std::string why();  // after the card has given up: what OpenGL knows about it
}  // namespace opengl
#else
// The OpenGL compatibility renderer is Windows only.
namespace opengl {
inline constexpr bool on = false;
struct Places {
  size_t planet = 0, ui = 0, state = 0, gear = 0, out = 0, in = 0;
};
inline constexpr Places at{};
inline std::string why() { return "OpenGL is available on Windows only"; }
}  // namespace opengl
#endif

// nobody stands between the game and Vulkan
inline bool realVulkan() { return !dx12::on && !opengl::on; }
