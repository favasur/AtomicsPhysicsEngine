#include "glload.h"
#ifndef _WIN32
#include <SDL.h>
#endif

#define GLDEF(ret, name, ...) PFN_##name name = nullptr;
GLFUNCS(GLDEF)
#undef GLDEF

static void* getProc(const char* n) {
#ifdef _WIN32
  void* p = (void*)wglGetProcAddress(n);
  if (p == nullptr || p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1) {
    static HMODULE gl = LoadLibraryA("opengl32.dll");
    p = (void*)GetProcAddress(gl, n);
  }
  return p;
#else
  return (void*)SDL_GL_GetProcAddress(n);
#endif
}

bool glLoadAll() {
  bool ok = true;
#ifdef _WIN32
#define GLLOAD(ret, name, ...) name = (PFN_##name)getProc(#name); if (!name) { OutputDebugStringA("missing " #name "\n"); ok = false; }
#else
#define GLLOAD(ret, name, ...) name = (PFN_##name)getProc(#name); if (!name) { SDL_Log("missing %s", #name); ok = false; }
#endif
  GLFUNCS(GLLOAD)
#undef GLLOAD
  return ok;
}
