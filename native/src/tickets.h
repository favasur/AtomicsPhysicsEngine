// F1 issue tickets: one folder beside the saves, a typed draft, and a reader for the PNGs this engine writes.
// Header-only so both the OpenGL start menu and the Vulkan game can use it. Included by main.cpp and beachmap.cpp.
#pragma once
#include "data_dir.h"
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <io.h>
#include <string>
#include <vector>

namespace tickets {

inline std::wstring dir() {
  const std::wstring d = DataDir::get().root + L"\\saves\\tickets";
  CreateDirectoryW(d.c_str(), nullptr);
  return d;
}

inline std::wstring shotPath(int id) {
  wchar_t b[32];
  swprintf(b, 32, L"T-%04d.png", id);
  return dir() + L"\\" + b;
}

inline std::wstring textPath(int id) {
  wchar_t b[32];
  swprintf(b, 32, L"T-%04d.txt", id);
  return dir() + L"\\" + b;
}

inline int nextId() {
  int most = 0;
  WIN32_FIND_DATAW f{};
  const HANDLE h = FindFirstFileW((dir() + L"\\T-????.txt").c_str(), &f);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      if (swscanf_s(f.cFileName, L"T-%d", &most) != 1) most = 0;
    } while (FindNextFileW(h, &f));
    FindClose(h);
  }
  const HANDLE p = FindFirstFileW((dir() + L"\\T-????.png").c_str(), &f);
  if (p != INVALID_HANDLE_VALUE) {
    int n = 0;
    do {
      if (swscanf_s(f.cFileName, L"T-%d", &n) == 1) most = std::max(most, n);
    } while (FindNextFileW(p, &f));
    FindClose(p);
  }
  return most + 1;
}

inline std::string narrow(const std::wstring& s) {
  const int n = WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0, nullptr, nullptr);
  std::string r(n, 0);
  if (n > 0) WideCharToMultiByte(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n, nullptr, nullptr);
  return r;
}

inline std::wstring widen(const std::string& s) {
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
  std::wstring r(n, 0);
  if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), r.data(), n);
  return r;
}

// What is being typed into the issue box. Ctrl+Enter (submit = true) files the ticket.
struct Draft {
  static constexpr size_t LIMIT = 600;
  bool open = false;
  int id = 0;
  std::string category = "Bug";
  std::string body;
  std::wstring shot;

  bool typeChar(wchar_t w, bool submit = false) {
    if (!open) return false;
    if (w == 27) {
      open = false;
      return false;
    }
    if (w == 13) {
      if (submit) {
        open = false;
        return true;
      }
      if (body.size() < LIMIT) body += '\n';
      return false;
    }
    if (w == 8) {
      if (!body.empty()) body.pop_back();
      return false;
    }
    if (w == 9 || w < 32) return false;
    if (body.size() >= LIMIT) return false;
    if (w < 127) body.push_back((char)w);
    else {
      const std::string u = narrow(std::wstring(1, w));
      if (body.size() + u.size() <= LIMIT) body += u;
    }
    return false;
  }
};

struct Entry {
  int id = 0;
  std::string when, meta, category, body;
  std::wstring shot;
};

inline bool save(const Draft& d, const std::string& meta) {
  if (d.id <= 0) return false;
  auto now = std::chrono::system_clock::now();
  const time_t t = std::chrono::system_clock::to_time_t(now);
  char when[64] = "";
  if (tm local{}; localtime_s(&local, &t)) {}
  else strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &local);
  FILE* f = _wfopen(textPath(d.id).c_str(), L"wb");
  if (!f) return false;
  fprintf(f, "id %d\nwhen %s\nmeta %s\ncategory %s\nshot %ls\nbody\n", d.id, when, meta.c_str(), d.category.c_str(),
          d.shot.c_str());
  fwrite(d.body.data(), 1, d.body.size(), f);
  fputc('\n', f);
  fclose(f);
  return true;
}

inline std::vector<Entry> list() {
  std::vector<Entry> all;
  WIN32_FIND_DATAW f{};
  const HANDLE h = FindFirstFileW((dir() + L"\\T-????.txt").c_str(), &f);
  if (h == INVALID_HANDLE_VALUE) return all;
  std::vector<std::wstring> names;
  do {
    names.push_back(f.cFileName);
  } while (FindNextFileW(h, &f));
  FindClose(h);
  std::sort(names.begin(), names.end());
  for (const std::wstring& name : names) {
    FILE* fp = _wfopen((dir() + L"\\" + name).c_str(), L"r");
    if (!fp) continue;
    Entry e;
    char line[4096];
    bool inBody = false;
    std::string body;
    while (fgets(line, sizeof line, fp)) {
      size_t n = std::strlen(line);
      while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
      if (!inBody) {
        if (!strcmp(line, "body")) {
          inBody = true;
          continue;
        }
        if (!strncmp(line, "id ", 3)) e.id = atoi(line + 3);
        else if (!strncmp(line, "when ", 5)) e.when = line + 5;
        else if (!strncmp(line, "meta ", 5)) e.meta = line + 5;
        else if (!strncmp(line, "category ", 9)) e.category = line + 9;
        else if (!strncmp(line, "shot ", 5)) e.shot = widen(line + 5);
      } else {
        if (!body.empty()) body += '\n';
        body += line;
      }
    }
    fclose(fp);
    e.body = body;
    all.push_back(e);
  }
  std::reverse(all.begin(), all.end());
  return all;
}

// Decodes only the uncompressed RGB8 PNGs that writePng / writePNG in this engine produce.
inline bool readPng(const std::wstring& path, int& w, int& h, std::vector<uint8_t>& rgba) {
  FILE* f = _wfopen(path.c_str(), L"rb");
  if (!f) return false;
  std::vector<uint8_t> data((std::vector<uint8_t>::size_type)(_filelengthi64(_fileno(f)) > 0 ? _filelengthi64(_fileno(f)) : 0));
  if (!data.empty() && fread(data.data(), 1, data.size(), f) != data.size()) {
    fclose(f);
    return false;
  }
  fclose(f);
  const uint8_t sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
  if (data.size() < 8 || memcmp(data.data(), sig, 8)) return false;
  auto be = [&](size_t at) -> uint32_t {
    return (uint32_t(data[at]) << 24) | (uint32_t(data[at + 1]) << 16) | (uint32_t(data[at + 2]) << 8) | data[at + 3];
  };
  bool haveHead = false, done = false;
  std::vector<uint8_t> z;
  for (size_t at = 8; at + 12 <= data.size();) {
    const uint32_t n = be(at);
    if (at + 12 + n > data.size()) return false;
    const char* id = (const char*)data.data() + at + 4;
    const uint8_t* p = data.data() + at + 8;
    if (!memcmp(id, "IHDR", 4)) {
      if (n != 13 || p[8] != 8 || p[9] != 2 || p[10] || p[11] || p[12]) return false;
      w = (int)be(at + 8);
      h = (int)be(at + 12);
      haveHead = w > 0 && h > 0 && w <= 8192 && h <= 8192;
      if (!haveHead) return false;
    } else if (!memcmp(id, "IDAT", 4)) {
      z.insert(z.end(), p, p + n);
    } else if (!memcmp(id, "IEND", 4)) {
      done = true;
      break;
    }
    at += 12 + n;
  }
  if (!haveHead || !done || z.size() < 6 || z[0] != 0x78 || z[1] != 0x01) return false;
  std::vector<uint8_t> raw;
  for (size_t at = 2; at < z.size();) {
    if (at + 5 > z.size()) return false;
    const uint8_t head = z[at], lo = z[at + 1], hi = z[at + 2], nlo = z[at + 3], nhi = z[at + 4];
    if ((head & 6) != 0) return false;  // only stored blocks, as our writer makes
    const size_t n = size_t(lo) | (size_t(hi) << 8);
    if (((nlo | (nhi << 8)) ^ 0xFFFF) != n || at + 5 + n > z.size()) return false;
    raw.insert(raw.end(), z.begin() + at + 5, z.begin() + at + 5 + n);
    at += 5 + n;
    if (head & 1) break;
  }
  const size_t stride = (size_t)w * 3 + 1;
  if (raw.size() != stride * (size_t)h) return false;
  rgba.resize((size_t)w * h * 4);
  for (int y = 0; y < h; y++) {
    const uint8_t* s = raw.data() + (size_t)y * stride;
    if (*s != 0) return false;  // only filter type 0
    for (int x = 0; x < w; x++) {
      uint8_t* d = rgba.data() + ((size_t)y * w + x) * 4;
      d[0] = s[1 + 3 * x];
      d[1] = s[2 + 3 * x];
      d[2] = s[3 + 3 * x];
      d[3] = 255;
    }
  }
  return true;
}

}  // namespace tickets
