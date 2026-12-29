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
  GLFUNCS(GLLOAD)
#undef GLLOAD
#elif defined(__APPLE__)
  // macOS OpenGL 4.1 has no compute or 4.3+ buffer calls; the menu only needs the 4.1 subset.
#define GLLOAD(ret, name, ...) name = (PFN_##name)getProc(#name); if (!name) SDL_Log("missing %s", #name);
  GLFUNCS(GLLOAD)
#undef GLLOAD
  ok = glGenBuffers && glBindBuffer && glBufferData && glGenVertexArrays && glBindVertexArray &&
       glEnableVertexAttribArray && glVertexAttribPointer && glCreateShader && glShaderSource && glCompileShader &&
       glGetShaderiv && glGetShaderInfoLog && glCreateProgram && glAttachShader && glLinkProgram && glGetProgramiv &&
       glGetProgramInfoLog && glUseProgram && glDeleteShader && glDeleteProgram && glGetUniformLocation && glUniform1i &&
       glUniform2f && glActiveTexture;
#else
#define GLLOAD(ret, name, ...) name = (PFN_##name)getProc(#name); if (!name) { SDL_Log("missing %s", #name); ok = false; }
  GLFUNCS(GLLOAD)
#undef GLLOAD
#endif
  return ok;
}
