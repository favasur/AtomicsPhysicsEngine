// Vulkan, DirectX 12 or OpenGL: what the player wants, and what is used when the choice is left to the game.
//
// Left alone, the game takes Vulkan, which is the faster one, and changes to the next one once Vulkan has let it down: the card
// gave up (saves\crash.txt), or the last start ended without a word, as it does when a driver itself falls over. Then the
// next, and round again. The file saves\graphics.txt keeps the choice, and while a start is under way what is being tried.
#pragma once
#include "../platform/platform.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace graphics {

enum Api { AUTO, VULKAN, DX12, OPENGL };
#ifdef _WIN32
constexpr int APIS = 4;
inline const char* const NAME[APIS] = { "Automatic", "Vulkan", "DirectX 12", "OpenGL" };
#else
constexpr int APIS = 2;  // DirectX 12 and the OpenGL compatibility renderer are Windows only
inline const char* const NAME[APIS] = { "Automatic", "Vulkan" };
#endif

struct Choice {
  int want = AUTO;  // the player's
  int found = VULKAN;  // what automatic has come to
  int trying = 0;  // a start with this one is under way, or never came to an end
  int now = 0;  // what the game runs with
  std::string news;  // why automatic has changed its mind, for the player
  platform::Path file;

  void load(const platform::Path& saves) {
    file = saves / "graphics.txt";
    if (FILE* f = platform::fopen(file, "r")) {
      int a = 0, b = 0, c = 0;
      if (fscanf(f, "%d %d %d", &a, &b, &c) == 3 && a >= 0 && a < APIS && b >= 1 && b < APIS && c >= 0 && c < APIS)
        want = a, found = b, trying = c;
      fclose(f);
      return;
    }
    // the first start. A crash that an older version left behind, or an AMD card, where players
    // saw the game crash with Vulkan: DirectX 12
#ifdef _WIN32
    if (platform::exists(saves / "crash.txt") || amd()) found = DX12;
#endif
  }

#ifdef _WIN32
  static bool amd() {
    DISPLAY_DEVICEW d{ sizeof d };
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &d, 0); i++, d.cb = sizeof d)
      if (d.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)
        return wcsstr(d.DeviceString, L"AMD") || wcsstr(d.DeviceString, L"Radeon");
    return false;
  }
#endif

  void save() const {
    if (file.empty()) return;
    if (FILE* f = platform::fopen(file, "w")) {
      fprintf(f, "%d %d %d\nplayer's choice (0 automatic, 1 Vulkan, 2 DirectX 12, 3 OpenGL), what automatic uses, start under way\n", want,
              found, trying);
      fclose(f);
    }
  }

  // automatic goes on to the next one: Vulkan, DirectX 12, OpenGL, and round again
  void failed(int api) {
    if (found == api) {
      found = api % (APIS - 1) + 1;
      news = std::string(NAME[api]) + " did not hold last time, so this is " + NAME[found] + ". Settings, Picture: Graphics";
    }
    trying = 0;
    save();
  }

  // which one to start with. forced: from the command line, 0 for none
  int decide(int forced) {
    if (trying) failed(trying);
    if (forced || want) news.clear();
    return now = forced ? forced : want ? want : found;
  }

  void begin(int api) {
    trying = api;
    save();
  }

  void good() {
    if (!trying) return;
    trying = 0;
    save();
  }
};

inline Choice choice;

// "--dx12", "--opengl" or "--vulkan"
inline int fromCommandLine() {
  const std::wstring c = platform::commandLine();
  if (c.find(L"--vulkan") != std::wstring::npos) return VULKAN;
#ifdef _WIN32
  if (c.find(L"--dx12") != std::wstring::npos) return DX12;
  if (c.find(L"--opengl") != std::wstring::npos) return OPENGL;
#endif
  return 0;
}

}  // namespace graphics
