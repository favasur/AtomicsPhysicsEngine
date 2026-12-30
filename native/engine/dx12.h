// The game speaks Vulkan. With dx12::on, dx12.cpp answers in its place, with DirectX 12.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace dx12 {
// which SPIR-V is which shader (made by tools/dx12/translate.py); ends with an empty one
struct Name {
  const uint32_t* code;
  const char* name;
};

#ifdef _WIN32
extern bool on;  // to be set before the first Vulkan call of the program, and not changed after it
extern const Name* names;
extern size_t planetAt;  // where in Globals the address of the planet's numbers stands
std::string why();  // after the card has given up: what Windows knows about it
#else
// DirectX 12 is Windows only. These stubs keep the Vulkan path selected everywhere else.
inline constexpr bool on = false;
inline constexpr const Name* names = nullptr;
inline constexpr size_t planetAt = 0;
inline std::string why() { return "DirectX 12 is available on Windows only"; }
#endif
}  // namespace dx12
