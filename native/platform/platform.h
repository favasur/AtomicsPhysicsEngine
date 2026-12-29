// Thin platform layer: paths and files, clocks and sleep, thread priority, dynamic loading, and native handles.
// The Windows branch keeps the same Win32 calls the engine used before. The POSIX branch gives Linux and macOS
// builds standard C++/POSIX replacements. Keep this header free of engine types.
#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <windows.h>
#include <shellapi.h>
#if defined(_M_X64) || defined(_M_IX86) || defined(__SSE__)
#include <xmmintrin.h>
#endif
#else
#ifndef VK_USE_PLATFORM_XLIB_KHR
#ifdef __linux__
#define VK_USE_PLATFORM_XLIB_KHR
#endif
#endif
#ifndef VK_USE_PLATFORM_METAL_EXT
#ifdef __APPLE__
#define VK_USE_PLATFORM_METAL_EXT
#endif
#endif
#include <cerrno>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#if (defined(__x86_64__) || defined(__i386__)) && defined(__SSE__)
#include <xmmintrin.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#include <sys/sysctl.h>
#endif
#endif

namespace platform {

using Path = std::filesystem::path;

#ifdef _WIN32
using NativeInstance = HINSTANCE;
using NativeWindow = HWND;
#else
using NativeInstance = void*;
struct NativeWindow {
  void* display = nullptr;  // Linux: Display*; macOS: CAMetalLayer*
  unsigned long window = 0;  // Linux: X11 Window id
};
#endif

inline std::wstring wideAscii(const char* s) {
  std::wstring w;
  if (!s) return w;
  while (*s) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*s++)));
  return w;
}

inline Path withSuffix(const Path& p, const char* ascii) {
#ifdef _WIN32
  return Path(p.native() + wideAscii(ascii));
#else
  return Path(p.native() + std::string(ascii ? ascii : ""));
#endif
}

// ---- files and paths
inline FILE* fopen(const Path& p, const char* mode) {
#ifdef _WIN32
  const std::wstring wmode = wideAscii(mode);
  return _wfopen(p.c_str(), wmode.c_str());
#else
  return ::fopen(p.c_str(), mode);
#endif
}

inline bool exists(const Path& p) {
#ifdef _WIN32
  return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES;
#else
  std::error_code e;
  return std::filesystem::exists(p, e);
#endif
}

inline void createDirectory(const Path& p) {
#ifdef _WIN32
  CreateDirectoryW(p.c_str(), nullptr);
#else
  std::error_code e;
  std::filesystem::create_directory(p, e);
#endif
}

inline bool removeFile(const Path& p) {
#ifdef _WIN32
  return DeleteFileW(p.c_str()) != 0;
#else
  std::error_code e;
  return std::filesystem::remove(p, e);
#endif
}

inline bool replaceFile(const Path& from, const Path& to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
#else
  std::error_code e;
  std::filesystem::rename(from, to, e);
  return !e;
#endif
}

inline int64_t fileSize(FILE* f) {
#ifdef _WIN32
  _fseeki64(f, 0, SEEK_END);
  const int64_t n = _ftelli64(f);
  fseek(f, 0, SEEK_SET);
  return n;
#else
  fseeko(f, 0, SEEK_END);
  const int64_t n = static_cast<int64_t>(ftello(f));
  fseek(f, 0, SEEK_SET);
  return n;
#endif
}

inline Path absolute(const Path& p) {
#ifdef _WIN32
  const DWORD n = GetFullPathNameW(p.c_str(), 0, nullptr, nullptr);
  if (!n) return p;
  std::wstring out(n, L'\0');
  const DWORD got = GetFullPathNameW(p.c_str(), n, out.data(), nullptr);
  if (!got) return p;
  out.resize(got);
  return Path(out);
#else
  std::error_code e;
  const Path a = std::filesystem::absolute(p, e);
  return e ? p : a;
#endif
}

inline Path executablePath() {
#ifdef _WIN32
  std::wstring buf(MAX_PATH, L'\0');
  while (true) {
    const DWORD n = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (!n) return {};
    if (n < buf.size()) {
      buf.resize(n);
      return Path(buf);
    }
    buf.resize(buf.size() * 2);
  }
#elif defined(__APPLE__)
  uint32_t size = 0;
  _NSGetExecutablePath(nullptr, &size);
  std::string buf(size, '\0');
  if (_NSGetExecutablePath(buf.data(), &size) != 0) return {};
  buf.resize(std::strlen(buf.c_str()));
  return absolute(Path(buf));
#else
  std::error_code e;
  Path p = std::filesystem::read_symlink("/proc/self/exe", e);
  if (!e && !p.empty()) return p;
  return {};
#endif
}

inline Path executableDirectory() {
  const Path p = executablePath();
  return p.empty() ? Path{} : p.parent_path();
}

inline Path tempDirectory() {
#ifdef _WIN32
  std::wstring buf(MAX_PATH, L'\0');
  const DWORD n = GetTempPathW(static_cast<DWORD>(buf.size()), buf.data());
  if (!n || n >= buf.size()) return Path{};
  buf.resize(n);
  return Path(buf);
#else
  for (const char* name : { "TMPDIR", "TMP", "TEMP" }) {
    if (const char* v = std::getenv(name); v && *v) return Path(v);
  }
  return Path("/tmp");
#endif
}

inline Path environmentPath(const char* name) {
#ifdef _WIN32
  const std::wstring wname = wideAscii(name);
  std::wstring buf(MAX_PATH, L'\0');
  while (true) {
    const DWORD n = GetEnvironmentVariableW(wname.c_str(), buf.data(), static_cast<DWORD>(buf.size()));
    if (!n) return {};
    if (n < buf.size()) {
      buf.resize(n);
      return Path(buf);
    }
    buf.resize(n + 1);
  }
#else
  const char* v = std::getenv(name);
  return v && *v ? Path(v) : Path{};
#endif
}

inline void openExternal(const Path& p) {
#ifdef _WIN32
  ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
  (void)p;
#endif
}

inline bool canWriteDirectory(const Path& dir) {
#ifdef _WIN32
  const Path probe = dir / "can_write.tmp";
  const HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (h != INVALID_HANDLE_VALUE) {
    CloseHandle(h);
    return true;
  }
  return false;
#else
  return ::access(dir.c_str(), W_OK) == 0;
#endif
}

// ---- clocks, sleep and threads
inline uint64_t monotonicMilliseconds() {
#ifdef _WIN32
  return static_cast<uint64_t>(GetTickCount64());
#else
  using namespace std::chrono;
  return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

inline uint64_t performanceCounter() {
#ifdef _WIN32
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return static_cast<uint64_t>(t.QuadPart);
#else
  using namespace std::chrono;
  return static_cast<uint64_t>(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

inline uint64_t performanceCounterFrequency() {
#ifdef _WIN32
  LARGE_INTEGER hz;
  QueryPerformanceFrequency(&hz);
  return static_cast<uint64_t>(hz.QuadPart);
#else
  return 1000000000ull;
#endif
}

inline void sleepMilliseconds(unsigned ms) {
#ifdef _WIN32
  Sleep(ms);
#else
  std::this_thread::sleep_for(std::chrono::milliseconds(ms));
#endif
}

inline void yieldProcessor() {
#ifdef _WIN32
  YieldProcessor();
#else
  std::this_thread::yield();
#endif
}

enum class ThreadPriority { Lowest, BelowNormal, TimeCritical };

inline void setCurrentThreadPriority(ThreadPriority p) {
#ifdef _WIN32
  const int which = p == ThreadPriority::Lowest        ? THREAD_PRIORITY_LOWEST
                    : p == ThreadPriority::BelowNormal ? THREAD_PRIORITY_BELOW_NORMAL
                                                       : THREAD_PRIORITY_TIME_CRITICAL;
  SetThreadPriority(GetCurrentThread(), which);
#else
  (void)p;
#endif
}

// The audio mixer wants denormals treated as zero. This is the same MXCSR change as before on x86.
inline void enableAudioDenormalFlush() {
#if defined(_WIN32) && (defined(_M_X64) || defined(_M_IX86))
  _mm_setcsr(_mm_getcsr() | 0x8040);
#elif !defined(_WIN32) && (defined(__x86_64__) || defined(__i386__)) && defined(__SSE__)
  _mm_setcsr(_mm_getcsr() | 0x8040);
#endif
}

inline uint64_t totalPhysicalMemoryBytes() {
#ifdef _WIN32
  MEMORYSTATUSEX m{ sizeof m };
  return GlobalMemoryStatusEx(&m) ? static_cast<uint64_t>(m.ullTotalPhys) : 0;
#elif defined(__APPLE__)
  uint64_t v = 0;
  size_t s = sizeof v;
  return sysctlbyname("hw.memsize", &v, &s, nullptr, 0) == 0 ? v : 0;
#else
  const long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGE_SIZE);
  return pages > 0 && page > 0 ? static_cast<uint64_t>(pages) * static_cast<uint64_t>(page) : 0;
#endif
}

inline uint64_t availablePhysicalMemoryBytes() {
#ifdef _WIN32
  MEMORYSTATUSEX m{ sizeof m };
  return GlobalMemoryStatusEx(&m) ? static_cast<uint64_t>(m.ullAvailPhys) : 0;
#elif defined(__APPLE__)
  return totalPhysicalMemoryBytes() / 2;
#else
  const long pages = sysconf(_SC_AVPHYS_PAGES), page = sysconf(_SC_PAGE_SIZE);
  return pages > 0 && page > 0 ? static_cast<uint64_t>(pages) * static_cast<uint64_t>(page) : 0;
#endif
}

// ---- command line and native handles
inline std::wstring commandLine() {
#ifdef _WIN32
  return GetCommandLineW();
#else
#ifdef __linux__
  FILE* f = std::fopen("/proc/self/cmdline", "rb");
  if (!f) return L"";
  std::string raw;
  char buf[512];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) raw.append(buf, n);
  std::fclose(f);
  for (char& c : raw)
    if (c == '\0') c = ' ';
  std::wstring out;
  out.reserve(raw.size());
  for (unsigned char c : raw) out.push_back(static_cast<wchar_t>(c));
  return out;
#else
  return L"";
#endif
#endif
}

inline const wchar_t* commandLineC() {
#ifdef _WIN32
  return GetCommandLineW();
#else
  static const std::wstring s = commandLine();
  return s.c_str();
#endif
}

inline NativeInstance currentInstance() {
#ifdef _WIN32
  return GetModuleHandleW(nullptr);
#else
  return nullptr;
#endif
}

// ---- dynamic loading
class Library {
 public:
  Library() = default;
  Library(const Library&) = delete;
  Library& operator=(const Library&) = delete;

  bool open(const Path& file, bool alteredSearchPath = false) {
#ifdef _WIN32
    h_ = LoadLibraryExW(file.c_str(), nullptr, alteredSearchPath ? LOAD_WITH_ALTERED_SEARCH_PATH : 0);
    return h_ != nullptr;
#else
    (void)alteredSearchPath;
    h_ = dlopen(file.c_str(), RTLD_NOW | RTLD_LOCAL);
    return h_ != nullptr;
#endif
  }

  template <class T>
  T symbol(const char* name) const {
    if (!h_) return nullptr;
#ifdef _WIN32
    return reinterpret_cast<T>(GetProcAddress(h_, name));
#else
    return reinterpret_cast<T>(dlsym(h_, name));
#endif
  }

  bool valid() const { return h_ != nullptr; }

 private:
#ifdef _WIN32
  HMODULE h_ = nullptr;
#else
  void* h_ = nullptr;
#endif
};

inline std::string sharedLibraryName(const char* base) {
#ifdef _WIN32
  return std::string(base) + ".dll";
#elif defined(__APPLE__)
  return "lib" + std::string(base) + ".dylib";
#else
  return "lib" + std::string(base) + ".so";
#endif
}

// The game loads Vulkan itself before the delay-loaded imports are resolved.
inline bool loadVulkanRuntime() {
#ifdef _WIN32
  static HMODULE h = LoadLibraryW(L"vulkan-1.dll");
  return h != nullptr;
#elif defined(__APPLE__)
  static void* h = nullptr;
  if (!h) h = dlopen("libvulkan.dylib", RTLD_NOW | RTLD_LOCAL);
  if (!h) h = dlopen("libvulkan.1.dylib", RTLD_NOW | RTLD_LOCAL);
  if (!h) h = dlopen("libMoltenVK.dylib", RTLD_NOW | RTLD_LOCAL);
  return h != nullptr;
#else
  static void* h = nullptr;
  if (!h) h = dlopen("libvulkan.so.1", RTLD_NOW | RTLD_LOCAL);
  if (!h) h = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
  return h != nullptr;
#endif
}

}  // namespace platform
