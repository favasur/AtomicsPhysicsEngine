// Which shader pack is used: packs for Iris and OptiFine lie in the folder shaderpacks, next to Play.bat, as they were
// downloaded. The settings pages of the start menu and of the Esc menu choose one; the game reads it (engine/pack/).
#pragma once
#include "../platform/platform.h"
#ifdef _WIN32
#include <shellapi.h>
#endif
#include <algorithm>
#include <cctype>
#include <cwctype>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#include "graphics_api.h"

namespace shaderpack {

#ifdef _WIN32
inline constexpr bool available = true;
#else
inline constexpr bool available = false;  // the pack compiler is Windows only in this build
#endif

struct Choice {
  std::string name;  // of the file or folder, UTF-8; empty: none
  std::string profile;  // one of the pack's own quality levels; empty: as it comes
  std::vector<std::string> there, profiles;  // packs in the folder; levels of the one in use
  std::string news;  // how it stands with it
  int turn = 0;  // goes up with every change
  std::filesystem::path folder, file;

  static std::string utf8(const std::filesystem::path& p) {
    const auto u = p.u8string();
    return std::string(u.begin(), u.end());
  }

  static std::wstring wide(const std::string& s) {
#ifdef _WIN32
    std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size());
    return w;
#else
    std::wstring w;
    for (unsigned char c : s) w.push_back(static_cast<wchar_t>(c));
    return w;
#endif
  }

  static bool zipExtension(const std::filesystem::path& p) {
#ifdef _WIN32
    std::wstring e = p.extension().wstring();
    for (wchar_t& c : e) c = static_cast<wchar_t>(std::towlower(c));
    return e == L".zip";
#else
    std::string e = p.extension().string();
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e == ".zip";
#endif
  }

  static bool endsZip(const std::string& n) {
    if (n.size() < 4) return false;
    std::string e = n.substr(n.size() - 4);
    for (char& c : e) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return e == ".zip";
  }

  std::filesystem::path path() const {
#ifdef _WIN32
    return folder / wide(name);
#else
    return folder / name;
#endif
  }

  void load(const std::filesystem::path& saves) {
    folder = saves / ".." / "shaderpacks";
    file = saves / "shaderpack.txt";
    std::error_code e;
    std::filesystem::create_directories(folder, e);
    if (FILE* f = platform::fopen(file, "rb")) {
      char b[1024];
      std::string* to[2] = { &name, &profile };
      for (std::string* s : to)
        if (fgets(b, sizeof b, f)) {
          *s = b;
          while (!s->empty() && (s->back() == '\n' || s->back() == '\r')) s->pop_back();
        }
      fclose(f);
    }
    look();
  }

  void look() {
    there.clear();
    std::error_code e;
    for (auto& x : std::filesystem::directory_iterator(folder, e)) {
      const bool zip = x.is_regular_file(e) && zipExtension(x.path());
      if (zip || std::filesystem::is_directory(x.path() / "shaders", e)) there.push_back(utf8(x.path().filename()));
      else if (x.is_directory(e))  // unpacked into a folder of its own name
        for (auto& y : std::filesystem::directory_iterator(x.path(), e))
          if (std::filesystem::is_directory(y.path() / "shaders", e))
            there.push_back(utf8(x.path().filename()) + "/" + utf8(y.path().filename()));
    }
    std::sort(there.begin(), there.end());
    if (!name.empty() && std::find(there.begin(), there.end(), name) == there.end()) take("", "");
  }

  void take(const std::string& n, const std::string& p) {
    if (n != name) profiles.clear();
    name = n;
    profile = p;
    news = "";
    turn++;
    save();
  }

  void save() const {
    if (file.empty()) return;
    if (FILE* f = platform::fopen(file, "wb")) {
      fprintf(f, "%s\n%s\n", name.c_str(), profile.c_str());
      fclose(f);
    }
  }
};

inline Choice choice;

inline void show(const std::wstring& what) {
#ifdef _WIN32
  ShellExecuteW(nullptr, L"open", what.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
  (void)what;
#endif
}

// the page of the settings, in the start menu and in the Esc menu, which draw with different kinds of UI
template <class U>
void page(U& ui, bool vulkan) {
#ifndef _WIN32
  (void)vulkan;
  const int layer = ui.cy;
  ui.round((float)ui.cx, (float)layer, (float)ui.cw, 58.f, U::SHELF);
  ui.text(ui.cx + 16.f, layer + (58 - ui.lineH + 3) / 2.f, "Shader packs are available on Windows only in this build.", U::WHITE);
  ui.cy = layer + 70;
  return;
#endif
  Choice& c = choice;
  static uint64_t looked = 0;
  if (platform::monotonicMilliseconds() - looked > 1000) {
    looked = platform::monotonicMilliseconds();
    c.look();
  }
  auto tell = [&](int y, const char* text) {
    if (ui.over(ui.cx0() - 10.f, (float)y, ui.cw + 20.f, float(ui.cy - y))) ui.tip = text;
  };
  if (!vulkan) {
    const int y = ui.cy, h = 58;
    ui.round((float)ui.cx, (float)y, (float)ui.cw, (float)h, U::SHELF);
    ui.text(ui.cx + 16.f, y + (h - ui.lineH + 3) / 2.f, "Shader packs work with Vulkan only.", U::WHITE);
    ui.cx += ui.cw - 156;
    ui.cy += 13;
    if (ui.button("Use Vulkan", true, 140)) {
      graphics::choice.want = graphics::VULKAN;
      graphics::choice.save();
    }
    ui.cx = ui.cx0();
    ui.cy = y + h + 12;
  }
  if (graphics::choice.now && graphics::choice.now != graphics::VULKAN && graphics::choice.want == graphics::VULKAN)
    ui.label("Vulkan is chosen. Close the game and start it again.", U::ACCENT);

  ui.heading("Get a pack");
  // text beside a number, with a button at its right end
  auto step = [&](const char* number, const char* text, const char* does, int sign) {
    const int y = ui.cy, bw = does ? 190 : 0,
              h = std::max(44, ui.paragraph(0, 0, ui.cw - 44 - (bw ? bw + 20 : 0), text, U::WHITE, 1, false) + 12);
    ui.ball(ui.cx + 14.f, y + 16.f, U::PILL, U::RAISED);
    ui.text(ui.cx + 14.f - ui.textW(number) / 2.f, y + 16 - (ui.lineH - 3) / 2.f, number, U::ACCENT);
    ui.paragraph(ui.cx + 44, y + 7, ui.cw - 44 - (bw ? bw + 20 : 0), text, U::mix(U::SOFT, U::WHITE, 0.6f));
    bool go = false;
    if (does) {
      ui.cx += ui.cw - bw;
      go = ui.button(does, false, bw, 34, sign);
      ui.cx = ui.cx0();
    }
    ui.cy = y + h;
    return go;
  };
  if (step("1", "Download a shader pack made for Iris or OptiFine. It comes as a .zip file.", "Find packs", U::LINK))
    show(L"https://modrinth.com/shaders");
  if (step("2", "Put the .zip into the packs folder. Leave it zipped.", "Open packs folder", U::FOLDER))
    show(c.folder.lexically_normal().wstring());
  step("3", "Click it in the list below. It shows up here by itself.", nullptr, 0);

  ui.heading("Your packs");
  auto entry = [&](const char* name, bool on) {
    const float x = (float)ui.cx, y = (float)ui.cy, w = (float)ui.cw, h = 42;
    const bool here = ui.over(x, y, w, h);
    ui.matter(x, y, w, h, on ? U::SAND : U::KEY, here ? 1.f : 0.f, 1, (int)strlen(name));
    ui.sign(on ? U::TICK : U::SPARK, x + 12, y + 9, on ? U::INK : U::SOFT);
    ui.text(x + 48, y + (h - ui.lineH + 3) / 2, name, on ? U::INK : U::WHITE);
    ui.cy += 48;
    return here && ui.mPressed;
  };
  if (entry("None: the light of the game itself", c.name.empty()) && !c.name.empty()) c.take("", "");
  for (size_t k = 0; k < c.there.size(); k++) {
    std::string n = c.there[k];
    if (Choice::endsZip(n)) n.resize(n.size() - 4);
    while (n.size() > 8 && ui.textW(n.c_str()) > ui.cw - 70) n.pop_back();
    if (entry(n.c_str(), c.there[k] == c.name) && c.there[k] != c.name) {
      const std::string all = c.there[k];
      c.take(all, "");
      break;
    }
  }
  if (c.there.empty()) ui.words("No pack in the folder yet. Follow the three steps above.");
  if (!c.name.empty() && vulkan) {
    if (!c.profiles.empty()) {
      std::vector<std::string> p{ "As it comes" };
      int at = 0;
      for (auto& n : c.profiles) {
        if (n == c.profile) at = (int)p.size();
        p.push_back(n);
      }
      ui.labelW = 236;
      ui.rowH = 40;
      const int y = ui.cy;
      if (ui.choice("Quality of the pack", at, p)) c.take(c.name, at ? c.profiles[at - 1] : "");
      tell(y, "The pack's own quality levels. Take a lower one if the game gets slow.");
      ui.labelW = 130;
      ui.rowH = 28;
    }
    if (!c.news.empty()) ui.words(c.news.c_str(), U::ACCENT);
  }
  ui.cy += 6;
  ui.words("Tried and working: Complementary Reimagined, Complementary Unbound, SEUS PTGI HRR. A pack costs frame rate.");
}

}  // namespace shaderpack
