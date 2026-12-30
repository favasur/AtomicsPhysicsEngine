#!/bin/sh
# Package the headless sandbox library for Android arm64-v8a (NDK, c++_static).
set -eu

tag=${1:?usage: package_android.sh <tag> [build dir] [dist dir]}
build=${2:-out/build/android-arm64-v8a}
dist=${3:-dist}
name="engine-${tag}-android-arm64-v8a"
root="$dist/$name"
library="$build/native/sandbox/libsandbox.a"

if [ ! -f "$library" ]; then
  echo "packaging: Android library not found at $library" >&2
  exit 1
fi

rm -rf "$root"
mkdir -p "$root/lib" "$root/include" "$root/data"
cp "$library" "$root/lib/libsandbox.a"
cp native/sandbox/*.h "$root/include/"
cp native/sandbox/recipes.txt "$root/data/"

cat > "$root/README-android.txt" <<'EOF'
Atomics Physics Engine sandbox library for Android arm64-v8a

Built with the Android NDK Clang toolchain, API 24, arm64-v8a, c++_static.
The library uses the same floating-point options as the Linux and macOS builds.

Contents
  lib/libsandbox.a   static C++20 library (namespace sandbox)
  include/*.h        public headers
  data/recipes.txt   recipe data for RecipeBook::loadFromFile

Use
  Add include/ to your include path and link lib/libsandbox.a.
  Build your app with ANDROID_STL=c++_static to match this archive.
  If your app ships an Android 15+ shared library or APK, link it with:
    -Wl,-z,max-page-size=16384
  NDK r28 and later does this by default.
EOF

tar -C "$dist" -czf "$dist/$name.tar.gz" "$name"
ls -l "$dist/$name.tar.gz"
