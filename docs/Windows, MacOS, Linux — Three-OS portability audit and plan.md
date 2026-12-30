I will audit the build files, the engine shell and the CI workflow without changing anything.

Read-only audit. No files were edited.

Note: `native/beach/` no longer exists. The engine is now `native/engine/`. The working tree also has uncommitted rename and swimming edits; this audit covers the current tree. Line numbers below are from that tree.

## 0. Current build shape (context for every blocker)

- Root `CMakeLists.txt` builds **only** `native/sandbox` (headless library + 2 tests). It has no engine target, no shader step, no packaging, and no `CMakePresets.json`. Its comment says the game is built by `native/build.bat`.
- `native/build.bat` is the only engine build. It needs MSVC (`vcvars64.bat`), `rc.exe`, `glslc.exe`/`dxc.exe`/`spirv-cross.exe` from `%VULKAN_SDK%\Bin`, Python for `tools/dx12/translate.py` and `tools/opengl/translate.py`, the DLSS lib/DLL in `native/dlss`, and produces `native/bin/AtomicsEngine.exe`.
- `.github/workflows/build.yml` runs only on `windows-2022`: job `build` (engine, uploads `AtomicsPhysicsEngine-windows-x64`) and job `sandbox` (name `Headless sandbox tests`). Both job names are required status checks on `main`, so keep them.
- `native/sandbox/adapter.cpp:27` includes `../engine/planet.h`. That header still has `_wfopen` and `std::wstring` save/load code (`planet.h:1430,1768-1831`) outside any platform guard. `windows.h` in `adapter.cpp:22` is guarded by `_WIN32`, and `adapter.cpp` uses no Win32 call itself. Even so, the sandbox is **not yet confirmed** to compile on Linux/macOS because of `_wfopen` in inline code in `planet.h`.

## 1. Windows-only headers, APIs, paths

### Headers and linker directives

| Area | Files | Items |
|---|---|---|
| Engine | `engine/app.cpp`, `engine/dx12.cpp`, `engine/gl.cpp`, `engine/gl.h`, `engine/sound.h`, `engine/vk_barrier.h` | `windows.h`, `windowsx.h`, `mmsystem.h`, `psapi.h`, `shellapi.h`, `shobjidl.h`, `shlobj.h`; `<GL/gl.h>` |
| Front end | `src/main.cpp`, `src/glload.h/.cpp`, `src/ui.h`, `src/data_dir.h`, `src/graphics_api.h`, `src/shader_pack.h`, `src/menu_shots.h` | `windows.h`, `shellapi.h`, `winsock`-free but Win32 everywhere; `<GL/gl.h>`; GDI+ |
| MSVC-only | `engine/app.cpp:47-49`, `engine/sound.h:13`, `src/main.cpp:20-23`, `src/menu_shots.h:18-19` | `#pragma comment(lib, user32, vulkan-1, delayimp, winmm, opengl32, gdi32, shell32, gdiplus, shlwapi)`; also `/DELAYLOAD` and `.lib` names in `build.bat` |
| Warnings | `engine/planet.h:93-98`, `src/main.cpp:32` | `#pragma warning` (GCC/Clang warn on unknown pragmas) |

### Window, input, menu and UI (`src/main.cpp`, `src/ui.h`, `engine/app.cpp`)

- Entry point `wWinMain` at `src/main.cpp:474`; `WndProc` at `:156`; `createWindow` at `:211` with `RegisterClassW/ExW`, `CreateWindowExW`, `DefWindowProcW`, `PeekMessageW`, `TranslateMessage`, `DispatchMessageW` message loop.
- Input: raw input (`RegisterRawInputDevices`/`GetRawInputData`), `ClipCursor`, `ShowCursor`, `SetCapture`, `GetClientRect`, `MoveWindow`, `SetWindowPos`, `GetMonitorInfoW`, `MonitorFromWindow`, `GetDeviceCaps`, child terrain window, `mouseTo` (`app.cpp:132`).
- Menu rendering is a WGL context with `wglCreateContext`, `wglCreateContextAttribsARB`, `wglMakeCurrent`, `wglSwapIntervalEXT`, `wglGetProcAddress` (`main.cpp:208-247`, `glload.cpp`), and asks for **OpenGL 4.5** (`main.cpp:479`). Fonts/UI are rasterized with GDI (`GetDC`, `CreateCompatibleDC`, `CreateDIBSection`, `HFONT`, `BitBlt` in `src/ui.h`). Menu pictures use `FindResourceW` + `SHCreateMemStream` and GDI+ (`src/menu_shots.h:18,93`).
- `app.cpp` also uses `LoadLibraryW`, `GetModuleHandleW`, `SetWindowLongPtrW`, `GetWindowLongPtrW`, `RegisterWindowMessageW`, `SendMessageW`, `PostMessageW`, `SetTimer`, `KillTimer`, `SetWindowTextW`, `MessageBoxW`.
- `src/main.cpp` shell calls: `ShellExecuteW`, `MessageBoxA`, `CreateProcessW` (restart and warp), `ExitProcess`, `IsDebuggerPresent`, `QueryPerformanceCounter/Frequency`, `Sleep`, `GetTickCount64`, `GetCommandLineW` (test runner reads its whole command line).

### Audio (`engine/sound.h`)

- `waveOutOpen`, `waveOutPrepareHeader`, `waveOutWrite`, `waveOutReset`, `waveOutClose`; `WAVEFORMATEX`, `WAVEHDR`, `WAVE_MAPPER`; `winmm.lib`.
- `CreateEventW`, `WaitForSingleObject`, `SetThreadPriority`, `GetCurrentThread`.
- Embedded sound tape: `FindResourceW(nullptr, 20, 10)`, `LoadResource`, `LockResource`, `SizeofResource` (`sound.h:35-36`), compiled into the exe by `native/menu/menu.rc` through `rc.exe`.
- Playback logic in `synth.h`/`real.h` is portable; only the output device and resource loading are Win32.

### Threading, timing, process, memory

- Mostly portable `std::thread` (`cave.h`, `pack/*.h`, `sound.h`, `vk_builder.h`, `survival*.inc`, `scan.h`, `menu_shots.h`), but:
  - `SetThreadPriority(GetCurrentThread(), ...)`: `engine/pack/run.h:38`, `engine/vk_builder.h:85`, `engine/sound.h:139`.
  - `YieldProcessor()`: `engine/app.cpp:584`.
  - `Sleep`, `GetTickCount64`, `QueryPerformanceCounter/Frequency`: `app.cpp`, `sound.h`, test `.inc` files.
  - Process and pipes: `CreateProcessW`, `CreatePipe`, `SetHandleInformation`, `CreateFileW`, `STARTUPINFOW`, `PROCESS_INFORMATION`, `CloseHandle`, `WaitForSingleObject` in `engine/recorder.h`; `CreateProcessW`/`ExitProcess` in `app.cpp` (`startAnew`).
  - Folder picker: `CoInitializeEx`, `CoCreateInstance(CLSID_FileOpenDialog)`, `SHBrowseForFolder`, `FOLDERID_Videos/Desktop`, `MultiByteToWideChar` in `engine/recorder.h`.
  - Memory/system: `GlobalMemoryStatusEx` (`engine/scan.h`, `engine/vk_builder.h`, `engine/gl.cpp`), `GetSystemInfo` (`gl.cpp`), `GetCurrentProcess`/`TerminateProcess` (`dx12.cpp` error path), `K32GetProcessMemoryInfo` (`psapi.h`, memory test).
- `std::atomic`, `std::mutex` and condition variables are used portably elsewhere; don't replace them.

### Dynamic loading

- `engine/app.cpp:218`: `LoadLibraryW(L"vulkan-1.dll")`; also links `vulkan-1.lib` with `/DELAYLOAD:vulkan-1.dll`.
- `src/glload.cpp:10`: `LoadLibraryA("opengl32.dll")` + `GetProcAddress`.
- `engine/pack/translate.h:86`: `LoadLibraryExW(shaderc_shared.dll)` for runtime shader-pack compilation; header includes `<shaderc/shaderc.h>`.
- `engine/dx12.cpp`: delay-load hook (`delayimp.h`, `__pfnDliFailureHook2`/`dl` hooks) redirecting Vulkan calls to D3D12; `GetModuleHandleW`, `GetProcAddress`.
- `src/main.cpp`: `__declspec(dllexport)` exports `NvOptimusEnablement` / `AmdPowerXpressRequestHighPerformance` (MSVC-only, x86-only intent).
- `build.bat` links `nvsdk_ngx_s.lib`, `d3d12.lib`, `dxgi.lib`, `d3dcompiler.lib`, `delayimp.lib` and copies `nvngx_dlss.dll`, `shaderc_shared.dll`, MSVC runtime DLLs.

### Backslash and wide-string file paths

- `src/data_dir.h`: `GetModuleFileNameW`, `CreateDirectoryW`, `CreateFileW`, `LOCALAPPDATA`, builds `native\bin`, `saves` with `L"\\"`.
- `engine/app.cpp`: `docsDir + L"\\..\\saves"`, `saves + L"\\settings.txt"`, `L"\\picture.txt"`, `L"\\system.txt"`, planet save (`planet.h:1430` returns `planet_6_<radius>_5f3759df.bin`; actual current name pattern from code, not `planet_7_5f3759df.bin`), `graphics.txt`, `crash.txt`, `shaders.cache` / `shaders12.cache` / `shadersgl.cache` (`vk_pipelines.h:98`).
- `src/graphics_api.h:29-51`: `saves + L"\\graphics.txt"`, `GetFileAttributesW(saves + L"\\crash.txt")`.
- `src/shader_pack.h`: `_wfopen`, `_wcsicmp`, `PathFileExistsW`, `ShellExecuteW`; `saves / ".." / "shaderpacks"` via `std::filesystem` with wide names.
- `engine/planet.h:1430,1509,1768-1831`, `engine/settings.h:272-290`, `engine/picture.h:17-27`, `engine/png.h:12`, `engine/scan.h:73-89`, `engine/vk_pipelines.h:103,132-135`, `engine/vk_flight.h:27-92`: `_wfopen`, `CreateDirectoryW`, `MoveFileExW`; PNG files are written with `_wfopen`.
- `engine/recorder.h`: `GetFullPathNameW`, `recordings.txt`, `L"\\recordings"`, `L"\\Atomics recordings"`, `CreateFileW` for ffmpeg log.
- Test `.inc` files (about 40) build screenshot/log paths as `docs + L"\\name.png"`: `survival_test.inc` (30 `GetCommandLineW` uses), `terrain_test.inc`, `menu_test.inc`, `weather_test.inc`, `field_test.inc`, and similar. They are test-only; guard or exclude them on non-Windows at first.
- `src/ui.h`, `menu_shots.h`, `shader_pack.h` and `settings.h` use `std::wstring` and `wchar_t*` with Win32 W APIs throughout. On POSIX these must become `std::filesystem::path` with UTF-8 conversion. Replacing only `L"\\"` with `/` is not enough; `_wfopen` itself does not exist there.

### What `build.bat` and the workflow add on top

- `build.bat`: `%VULKAN_SDK%\Bin\glslc.exe` with Windows path and `.exe`, same for `dxc.exe`/`spirv-cross.exe` from Python tools; `rc.exe` resource compile; `cl /arch:AVX /fp:fast /Oi /GL /LTCG /MP /SUBSYSTEM:WINDOWS`; Windows-only libs listed above; copies DLLs and CRT.
- `.github/workflows/build.yml`: both jobs pinned to `windows-2022` because `windows-latest` ships VS 2026; DLSS SDK download to `native/dlss`; artifact upload `Play.bat`, `AtomicsEngine.exe`, `*.dll`.
- `native/menu/menu.rc` is a Windows resource script. It embeds the manifest, menu JPGs, `real.pack`, `DXIL` and `GLSPIRV` packs. Non-Windows builds cannot use it as-is; equivalent data must go into generated C++ or side files.

## 2. DLSS, DirectX 12, OpenGL 4.6 references and needed guards

### DLSS / `nvsdk_ngx`

- `engine/dlss.h`: full `nvsdk_ngx_helpers.h` / `nvsdk_ngx_helpers_vk.h` integration, `NVSDK_NGX_Parameter`, instance/device extension lists, evaluate call. Included unconditionally from `engine/vk_device.h:4`.
- `engine/vk_device.h:102-109,127,232`: `Dlss::wants(dlssInstance, dlssDevice)` called when `realVulkan()`; extensions added to instance/device.
- `engine/vk_pictures.h:32-50`: `Dlss dlss`, `startDlss()`, `useDlss`; `engine/vk_frame.h:53-54,330`; `engine/vk_pipelines.h` likely contains DLSS pipeline bits; `engine/shaders/upscale.comp` (check before porting).
- UI and settings: `engine/menu.inc:216-217`, `engine/settings_rows.h:43-126`, `engine/settings_about.inc`, `engine/settings.h`, `engine/picture.h`, `src/start_menu.h`, test `.inc` files (`menu_test.inc`, `weather_test.inc`).
- Build and packaging: `native/build.bat` (`/I dlss`, `/LIBPATH:dlss`, `nvsdk_ngx_s.lib`, copies `nvngx_dlss.dll`), workflow `DLSS_TAG` download, `native/dlss/` directory, README `Build it yourself`. `dlss.h` is **not** guarded by `_WIN32`; it is a Windows x64 + NVIDIA-only dependency.
- Guard: wrap `dlss.h` body, all `Dlss::wants`/init/eval call sites and UI strings with `#if defined(_WIN32) && defined(ATOMICS_ENABLE_DLSS)`, or compile a stub `dlss.h` on other targets that reports "needs Vulkan on Windows". The `vk_device.h` extension lists already accept arbitrary names; pass empty lists on non-Windows.

### DirectX 12

- `engine/dx12.cpp` / `dx12.h`: the whole file is a D3D12-based Vulkan shim (`d3d12.h`, `dxgi1_6.h`, `d3dcompiler.h`, `delayimp.h`, `CreateWin32SurfaceKHR`, `VK_USE_PLATFORM_WIN32_KHR`). It is compiled unconditionally by `build.bat:41` and linked with D3D12/DXGI/D3DCompiler.
- Selection and UI: `engine/app.cpp` includes `dx12.h` (`VK_USE_PLATFORM_WIN32_KHR` at `app.cpp:36`), picks API; `engine/vk_device.h` checks `dx12::on`; `src/graphics_api.h` enum `DX12`, `NAME = { "Automatic", "Vulkan", "DirectX 12", "OpenGL" }`, saves choice in `graphics.txt` and uses `GetFileAttributesW(crash.txt)`/AMD heuristic (`graphics_api.h:38`); `engine/settings_rows.h`, `engine/vk_flight.h`, `engine/vk_pipelines.h`, `Play DirectX 12.bat`, README.
- Shaders/packaging: `tools/dx12/translate.py` emits DXIL with `glslc.exe`/`dxc.exe` from `%VULKAN_SDK%\Bin`; `native/menu/menu.rc:16` embeds `DXIL` resource; `engine/dx12.cpp:294` reads `FindResourceW(nullptr, L"DXIL", 10)`.
- Guard needed: compile `dx12.cpp` only on Windows; in `graphics_api.h`/settings, exclude `DX12` from `API` list on other OSes (so `APIS` and saved indices stay consistent); in `vk_device.h`/`vk.h`, make `realVulkan()` true when `!dx12::on && !opengl::on`, and define `opengl::on`/`dx12::on` as compile-time `false` stubs outside Windows. Ensure no `d3d12.h`/`dxgi.h` include or `.lib` is reachable on Unix.
- `VK_USE_PLATFORM_WIN32_KHR` is also defined in `engine/app.cpp:36`, `engine/dx12.cpp:30`, `engine/gl.cpp:25`, `engine/vk_barrier.h:3`. Those must become platform-conditional: `WIN32` set only for Win32, or use `VK_USE_PLATFORM_XLIB_KHR`/`XCB` on Linux and `VK_USE_PLATFORM_METAL_EXT` on macOS, with a `platform::createSurface` seam.

### OpenGL 4.6

- `engine/gl.cpp` / `gl.h`: Vulkan-on-OpenGL compatibility layer, explicitly "OpenGL 4.6", uses WGL (`wglCreateContext`, `wglCreateContextAttribsARB`, `wglMakeCurrent`, `wglGetProcAddress`), `#include <windows.h>`, `VK_USE_PLATFORM_WIN32_KHR`, `FindResourceW(GLSPIRV)` at `gl.cpp:813`. It is compiled unconditionally by `build.bat:41`.
- `src/glload.h/.cpp` and `src/main.cpp`: minimal OpenGL 4.5 loader for the Win32 menu (not the 4.6 renderer, but same blocker set).
- `tools/opengl/translate.py`: uses `%VULKAN_SDK%/Bin` `glslc.exe` and `spirv-cross.exe`, emits `GLSPIRV` resource (`menu.rc:17`).
- `src/graphics_api.h` `OPENGL` enum and `Play OpenGL.bat`.
- Guard: exclude `gl.cpp` and `src/glload.*`/WGL menu path on non-Windows, or keep OpenGL as a Windows-only API in the settings list. macOS cannot run this path anyway: OpenGL tops out at 4.1 there, and 4.6 is not available. Linux could use GLX/EGL, but the minimal plan is Vulkan 1.3 only for Linux/macOS and leave the OpenGL compatibility backend Windows-only.
- Existing `#ifdef _WIN32` guards are sparse: only `engine/vk_barrier.h:3` and `sandbox/adapter.cpp:15`. None of the DLSS/DX12/OpenGL call sites have platform guards.

### Vulkan/MoltenVK specific gaps (not Win32 headers, but platform blockers)

- `engine/vk_device.h:126`: instance extensions are always `VK_KHR_SURFACE_EXTENSION_NAME` + `VK_KHR_WIN32_SURFACE_EXTENSION_NAME`. `openDevice(HINSTANCE, HWND, ...)` (`:101`) and `makeSurface` (`:152-156`, `vkCreateWin32SurfaceKHR`) are hard-coded Win32. `vk_frame.h:47` also takes `HINSTANCE/HWND`.
- No `VK_KHR_portability_enumeration` / `VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR`, no `VK_KHR_portability_subset` handling, and no `VK_EXT_metal_surface`. On macOS with MoltenVK:
  - add `VK_KHR_portability_enumeration` at instance creation and set the enumerate-portability flag;
  - add `VK_KHR_portability_subset` to device extensions when the physical device lists it;
  - create the surface with `VK_EXT_metal_surface` (`vkCreateMetalSurfaceEXT` with a `CAMetalLayer`) instead of `vkCreateWin32SurfaceKHR`;
  - bundle/load the MoltenVK Vulkan loader (`libvulkan.dylib` / ICD JSON + `libMoltenVK.dylib`) instead of `LoadLibraryW(L"vulkan-1.dll")`.
- The device enables features unconditionally (`vk_device.h:246-271`): `VkPhysicalDeviceVulkan13Features` dynamicRendering/synchronization2/shaderDemoteToHelperInvocation; Vulkan12 bufferDeviceAddress/scalarBlockLayout/hostQueryReset/timelineSemaphore; `VkPhysicalDeviceFeatures` independentBlend, shaderStorageImageExtendedFormats, multiDrawIndirect, drawIndirectFirstInstance. The code requires Vulkan 1.3 (`vk_device.h` physical-device check). MoltenVK 1.3.x supports the 1.3 core set, but Metal/portability-subset support for some of these (for example `shaderStorageImageExtendedFormats`, `multiDrawIndirect`, `drawIndirectFirstInstance`, `shaderDemoteToHelperInvocation`, wide lines, separate blend) must be queried from `vkGetPhysicalDeviceFeatures2` and turned off or emulated when absent; otherwise `vkCreateDevice` fails. `VK_EXT_device_fault`, fragment shading rate and `VK_AMD_buffer_marker` are already optional via `has(have, ...)`, which is good.
- Shaders are compiled offline to SPIR-V for `vulkan1.3` with `glslc` and embedded as C arrays (`obj\*.inc`). That part ports cleanly once the shader compile step moves to CMake and uses `glslc` from the Linux/macOS Vulkan SDK.

## 3. Explicit AVX / SIMD and arm64 blockers

Only three places use x86 intrinsics, but the compiler flags affect every translation unit:

1. `native/build.bat:51`: final `cl` line has `/arch:AVX` and `/fp:fast` for the whole engine/front-end build. `/arch:AVX` enables AVX (and FMA/AVX2-class codegen as MSVC chooses) in every compiled function; it does not exist on Apple Silicon and is a different ISA from ARM64. GCC/Clang equivalents (`-mavx`, `-mfma`) must not be used on arm64. Replace with a CMake option, for example `ATOMICS_SIMD` default `OFF` on non-x86 and only enabled per platform if profiling shows it helps. Do not rely on `/arch:AVX` for speed on arm64.
2. `engine/sound.h:6,140`: `<xmmintrin.h>` and `_mm_getcsr()` / `_mm_setcsr(_mm_getcsr() | 0x8040)`. `0x8040` is MXCSR flush-to-zero (bit 15) + denormals-are-zero (bit 6). Both header and intrinsics are x86-only and will fail on arm64. On aarch64, replace with `fesetenv(FE_DFL_DISABLE_DENORMS)`/`FPCR` bit `FZ` (and optionally `-ffast-math`-free `-fdenormal-fp-math=positive-zero`), and put the x86 path under `#if defined(_M_X64) || defined(__x86_64__)`.
3. `src/main.cpp:4,36-37` and likely `:32`: `<intrin.h>`, `__cpuid(r, 1)` and `_xgetbv(0)` to detect AVX and OS XSAVE support at startup. These are x86-only and fail to compile on arm64. Guard with `#if defined(_M_X64) || defined(__x86_64__)`; on arm64 there is no AVX check to run (or return "supported" for NEON).
4. MSVC-specific constructs around the same area: `__declspec(dllexport)` for `NvOptimusEnablement`/`AmdPowerXpressRequestHighPerformance` (`src/main.cpp`) — MSVC/Windows-only, guard with `_WIN32`/`_MSC_VER`; `#pragma comment(lib, ...)` and `#pragma warning` (no-ops or errors on GCC/Clang, as above).
5. Determinism side effect you will hit when moving to Clang/GCC: `engine/sound.h`'s MXCSR FTZ/DAZ setting changes floating-point results on Windows versus IEEE default on Linux/macOS; `build.bat` uses `/fp:fast` everywhere, while the CMake sandbox uses default flags. To match collision/physics output across the three targets:
   - use `/fp:precise` (MSVC) and `-ffp-model=precise -ffp-contract=off` (Clang/GCC) on the core/sandbox; `-ffp-model=precise` alone still enables contraction on some Clang versions, so add `-ffp-contract=off`;
   - decide on one FTZ/DAZ policy for all OSes or remove it from the engine path and use it only in audio mixing (recommended: only in audio, not in gameplay simulation);
   - on Apple arm64, avoid `-ffast-math`; Apple Clang's default is IEEE except contraction, which `-ffp-contract=off` handles;
   - the current `sandbox` has no `/fp:` flag, so Windows sandbox and engine already differ; align both.
6. No NEON intrinsics or SIMD code exist in `engine/shaders`, `tools/`, or `sandbox/`; `sandbox` CMake has no SIMD flags. GPU shaders are SPIR-V and are architecture-neutral once the compiler step works.

## 4. Minimal PR plan (Windows stays green throughout)

The pasted release design assumes a mostly headless `app` target. This game is not that: the whole front end (window, input, menu GL context, GDI UI, waveOut audio, resource-embedded assets) lives in `src/main.cpp`, `src/ui.h`, `engine/app.cpp`, `engine/sound.h`, and the Win32-specific compatibility renderers. The plan below isolates that work without breaking `native/build.bat` or the two existing Windows jobs.

### PR 0 — Three-OS sandbox CI + build presets (no engine behavior change)

- Add `CMakePresets.json` with `windows-x64`, `linux-x64`, `macos-arm64` configure/build/test presets. Keep root `CMakeLists.txt` building the sandbox only for now.
- Fix the portable core to compile with GCC/Clang: guard or move the `_wfopen`/`std::wstring` save/load in `engine/planet.h` (included by `sandbox/adapter.cpp`) behind portable path helpers; confirm `-Wall -Wextra -Wpedantic` is clean. Add strict FP flags for the sandbox (`/fp:precise` on MSVC; `-ffp-model=precise -ffp-contract=off` on Clang/GCC) so the core tests run with the intended deterministic mode.
- Extend `.github/workflows/build.yml` (or a new workflow triggered alongside it) with matrix runs of the sandbox build + `ctest` on `windows-2022`, `ubuntu-22.04`, and `macos-14`/`macos-latest`. Keep job `sandbox` (`name: Headless sandbox tests`) and job `build` exactly as they are on Windows; the required status checks stay intact.
- Optional smoke: on Ubuntu, install `mesa-vulkan-drivers` (lavapipe) later for GPU-less runtime tests; not needed for PR 0.
- Exit criteria: `sandbox_tests` and `universe_tests` pass on all three runners; Windows engine build unchanged.

### PR 1 — Platform seam and compile guards; keep Windows build.bat

- Introduce a thin platform layer (for example `native/platform/`) with interfaces: UTF-8/path file I/O, clock/sleep, thread priority, dynamic library load, surface creation, audio output, process spawn, window/message pump. Implement the Win32 version by moving current code; no logic changes.
- Replace `_wfopen`, `CreateDirectoryW`, `DeleteFileW`, `MoveFileExW`, `GetFileAttributesW`, `L"\\"` joins, and `std::wstring` paths in shared engine code with `platform::` helpers using `std::filesystem::path`. Keep Windows behavior byte-identical; save file names (`planet_6_<radius>_5f3759df.bin`, `settings.txt`, `picture.txt`, `graphics.txt`, `crash.txt`, caches) stay the same.
- Add compile guards:
  - `dlss.h` + call sites: `#if defined(_WIN32) && defined(ATOMICS_ENABLE_DLSS)`, stub otherwise;
  - `dx12.cpp` and `gl.cpp` (and `glload.*`/WGL menu) compiled only on Windows; on non-Windows provide `constexpr bool dx12::on = false; constexpr bool opengl::on = false;` stubs and trim `graphics::Api` list so `Automatic/Vulkan` remain valid;
  - `VK_USE_PLATFORM_*` and `openDevice/makeSurface` become platform functions (`platform::createVulkanSurface(instance, window)`); Windows keeps `VK_KHR_win32_surface`; Linux gets `VK_KHR_xlib_surface` or `xcb`; macOS gets `VK_EXT_metal_surface`;
  - `SetThreadPriority` → `platform::setThreadPriority`, `YieldProcessor` → `std::this_thread::yield`, timers/sleep → `std::chrono`, `GlobalMemoryStatusEx`/`GetSystemInfo` → platform query;
  - `xmmintrin.h`/MXCSR → platform denormal helper (no-op or `fesetenv` outside x86), `<intrin.h>`/`__cpuid`/`_xgetbv` and `__declspec(dllexport)` → x86/Windows guards;
  - embedded resources: replace `FindResourceW` reads for sounds/menu/packs with a small table abstraction (`platform::embeddedData(id)`) implemented by RC on Windows and generated arrays on other OSes.
- Keep `native/build.bat` invoking the same flags and libraries, and keep `engine/app.cpp`, `src/main.cpp` using the Win32 implementations. Windows CI artifact name and `Play*.bat` stay unchanged.
- Exit criteria: existing Windows CI (`build` + `Headless sandbox tests`) passes; no visible Windows behavior change; sandbox still passes on all three.

### PR 2 — Linux x86_64 executable (Vulkan 1.3, no DX12/OpenGL/DLSS)

- Add a CMake target for the engine (plus core library) while keeping root sandbox tests. Use `find_package(Vulkan REQUIRED)` / `glslc`; compile shaders with `glslc --target-env=vulkan1.3` into generated headers. Do not call `tools/dx12` or `tools/opengl` on non-Windows.
- Port the shell for Linux: X11/XWayland window + input (`VK_KHR_xlib_surface` or `xcb`), replace the WGL/GDI menu with a portable renderer/UI (this is the largest task; options are SDL3 + a portable UI/font path, or keep the existing menu draw code but supply a Vulkan/GLX context and FreeType-style font rasterizer; macOS will need the same UI path). Audio via a portable backend (for example SDL3 audio or ALSA/PulseAudio). CLI-based test runner reads `argv` instead of `GetCommandLineW`.
- Shader packs: either link `libshaderc_shared` on Linux (replace `LoadLibraryExW(shaderc_shared.dll)`) or disable custom shader packs on Linux/macOS in this PR and show them only on Windows.
- Linux CI job on `ubuntu-22.04` (glibc compatibility): install Vulkan SDK (or distro `glslc`, `libvulkan-dev`, `libx11-dev`/`xcb`, audio dev libs), build with CMake, run sandbox tests, optionally start the binary under `xvfb-run` with Mesa lavapipe for a launch smoke test. Keep `fail-fast: false`.
- Packaging: `engine-<tag>-linux-x64.tar.gz` containing the binary and any non-system shared libraries (bundle or link statically; do not assume `libvulkan.so` can be replaced by the user, document the Vulkan 1.3 driver requirement).
- Exit criteria: Linux job builds and sandbox passes; engine launches on lavapipe/Ubuntu runner (smoke) with Vulkan 1.3; Windows jobs untouched.

### PR 3 — macOS arm64 via MoltenVK

- Add a `macos-arm64` preset/job on `macos-14`/`macos-latest` (Apple Silicon). Install/build MoltenVK and Vulkan headers/loader (`libvulkan.dylib` + `MoltenVK_icd.json` + `libMoltenVK.dylib`, or link the MoltenVK static library), `glslc`/SPIR-V tools.
- Implement the macOS shell with the portable window/UI/audio layer from PR 2 and Metal layer `VK_EXT_metal_surface`.
- Add `VK_KHR_portability_enumeration` + `VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR`, enable `VK_KHR_portability_subset` when advertised, and query unsupported device features instead of setting them unconditionally; make `openDevice` fail with a clear message if Vulkan 1.3 is missing.
- Exclude DX12, OpenGL 4.6/4.5, DLSS, and (initially) custom shader packs on macOS. The OpenGL compatibility renderer cannot run there (OpenGL 4.1 cap).
- Apple Silicon FP: compile with `-ffp-model=precise -ffp-contract=off`, no `-ffast-math`, no x86 intrinsics; the denormal helper uses `fesetenv`/FPCR or is audio-only. Verify sandbox physics tests match expected tolerance/results across OSes.
- Bundle shared libs into `AtomicsEngine.app/Contents/Frameworks` or next to the executable; ad-hoc sign: `codesign --force --deep --sign - Atom...app` (or the binary + bundled dylibs), then `tar -czf engine-<tag>-macos-arm64.tar.gz` (or `.dmg` later). Note Gatekeeper: ad-hoc signed apps downloaded from a browser may still need right-click Open or `xattr -d com.apple.quarantine`; document this.
- Exit criteria: macOS job compiles, sandbox tests pass, packaged archive launches on Apple Silicon with MoltenVK; Windows CI untouched.

### PR 4 — Tag-triggered three-OS release

- Add `.github/workflows/release.yml` (or extend `build.yml` on tags): trigger on `push: tags: v*`; `strategy.fail-fast: false`; matrix:

  | Target | Runner | Archive | Contents |
  |---|---|---|---|
  | `windows-x64` | `windows-2022` (same as current engine job, VS 2022) | `engine-<tag>-windows-x64.zip` | `AtomicsEngine.exe`, `Play*.bat` if kept, required DLLs (Vulkan SDK/runtime, DLSS, shaderc/CRT as required) |
  | `linux-x64` | `ubuntu-22.04` | `engine-<tag>-linux-x64.tar.gz` | binary + bundled non-system `.so` files + launcher script if needed |
  | `macos-arm64` | `macos-14` / `macos-latest` | `engine-<tag>-macos-arm64.tar.gz` | ad-hoc signed app/binary + bundled `libvulkan`/MoltenVK dylibs |

- Build jobs upload per-target workflow artifacts (`actions/upload-artifact@v4`, names `build-<target>`); the `release` job has `needs: build`, `runs-on: ubuntu-latest`, `permissions: contents: write` (job-level), downloads all artifacts with `merge-multiple: true`, creates `SHA256SUMS.txt`, and publishes once with `gh release create "${{ github.ref_name }}" artifacts/* --title ... --generate-notes`.
- Preserve the Windows release job by reusing `native/build.bat` plus the existing CRT/DLL copy steps, or by a CMake wrapper that invokes the same steps. Do not replace `build.bat` in this PR. Keep `.github/workflows/build.yml` and its job names `build`/`Headless sandbox tests` for PR/main CI.
- Decisions to make before implementing: `<tag>` with or without the leading `v` (use `github.ref_name` as-is, or strip `v`); keep `build.yml` on tag pushes (it will run in parallel with release; optionally add `if: !startsWith(github.ref, 'refs/tags/')` to the CI workflow or accept duplicate runs); macOS archive `.tar.gz` vs `.dmg`; whether Windows archive includes `Play*.bat`/`shaderpacks`.

## Summary of highest-risk blockers, in order

1. The front end is a Win32/WGL/GDI application: `src/main.cpp`, `src/ui.h`, and the WGL menu context must be replaced by a portable window/UI layer before Linux or macOS can show anything. Vulkan itself is the easier part.
2. `engine/vk_device.h` hard-codes `VK_KHR_win32_surface`, `VkWin32SurfaceCreateInfoKHR`, `vkCreateWin32SurfaceKHR`, and `VK_USE_PLATFORM_WIN32_KHR`; MoltenVK needs portability enumeration/subset and `VK_EXT_metal_surface`, plus feature queries where features are set unconditionally.
3. DLSS, DX12 and OpenGL 4.6 compatibility layers are compiled unconditionally and have no `_WIN32` guards.
4. `build.bat` `/arch:AVX` and `<xmmintrin.h>`/MXCSR, `<intrin.h>`/`__cpuid`/`_xgetbv`, and `__declspec` are x86/MSVC-only; `/fp:fast` and FTZ/DAZ also threaten cross-OS numerical parity.
5. Wide-string backslash paths and `_wfopen`/`CreateDirectoryW`/`MoveFileExW` are spread through shared headers, including `engine/planet.h` used by the sandbox.
6. Root CMake builds only the sandbox; the engine, shader translation, resource embedding, and packaging all need CMake targets before a release matrix is possible.

No files were changed. I can start with PR 0 (CI/presets) or PR 1 (platform seam/guards) on your word.