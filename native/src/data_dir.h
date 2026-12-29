// Where the game keeps what it writes: beside the program, or, when that folder may not be written to (Program Files),
// in the folder the OS keeps for the player's own data.
#pragma once
#include "../platform/platform.h"

struct DataDir {
  // root holds saves, docs and shaderpacks; cache what the drivers made of the shaders
  platform::Path root, cache;

  DataDir() {
    const platform::Path exeDir = platform::executableDirectory();
    cache = exeDir;
#ifdef _WIN32
    root = exeDir.parent_path().parent_path();  // native/bin -> project root
#else
    root = exeDir;  // beside the program: docs, saves and shaderpacks
#endif
    if (platform::canWriteDirectory(cache)) return;
#ifdef _WIN32
    const platform::Path local = platform::environmentPath("LOCALAPPDATA");
    if (local.empty()) return;
    root = local / "AtomicsPhysicsEngine";
#else
    platform::Path local = platform::environmentPath("XDG_DATA_HOME");
    if (local.empty()) {
      const platform::Path home = platform::environmentPath("HOME");
      if (home.empty()) return;
      local = home / ".local" / "share";
    }
    root = local / "AtomicsPhysicsEngine";
#endif
    platform::createDirectory(root);
    platform::createDirectory(root / "saves");
    cache = root;
  }

  static const DataDir& get() {
    static const DataDir d;
    return d;
  }
};
