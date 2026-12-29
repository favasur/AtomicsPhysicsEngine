#!/bin/sh
# Package the macOS arm64 engine with bundled dylibs, MoltenVK and an ad-hoc signature.
# MOLTENVK_LIB should point to the installed libMoltenVK.dylib.
set -eu

tag=${1:?usage: package_macos.sh <tag> [binary] [dist dir]}
binary=${2:-out/build/macos-arm64/native/engine/AtomicsEngine}
dist=${3:-dist}
name="engine-${tag}-macos-arm64"
root="$dist/$name"

rm -rf "$root"
mkdir -p "$root/lib"
cp "$binary" "$root/AtomicsEngine"
cp native/sound/real.pack "$root/"

if [ -n "${MOLTENVK_LIB:-}" ] && [ -f "$MOLTENVK_LIB" ]; then
  cp -L "$MOLTENVK_LIB" "$root/lib/libMoltenVK.dylib"
  chmod u+w "$root/lib/libMoltenVK.dylib"
  install_name_tool -id "@rpath/libMoltenVK.dylib" "$root/lib/libMoltenVK.dylib" 2>/dev/null || true
fi

# Copy the non-system libraries that the program and the copied libraries need,
# and rewrite their absolute install names to @rpath.
changed=1
while [ "$changed" -eq 1 ]; do
  changed=0
  for file in "$root/AtomicsEngine" "$root"/lib/*.dylib; do
    [ -f "$file" ] || continue
    deps=$(otool -L "$file" | tail -n +2 | awk '{print $1}')
    for dep in $deps; do
      case "$dep" in
        /usr/lib/*|/System/Library/*|@executable_path/*|@loader_path/*|@rpath/*) continue ;;
      esac
      base=$(basename "$dep")
      if [ ! -f "$root/lib/$base" ]; then
        cp -L "$dep" "$root/lib/$base"
        chmod u+w "$root/lib/$base"
        install_name_tool -id "@rpath/$base" "$root/lib/$base" 2>/dev/null || true
        changed=1
      fi
      install_name_tool -change "$dep" "@rpath/$base" "$file" 2>/dev/null || true
    done
  done
done

# Check that every @rpath dependency is in lib/ and that no absolute build path is left.
for file in "$root/AtomicsEngine" "$root"/lib/*.dylib; do
  [ -f "$file" ] || continue
  deps=$(otool -L "$file" | tail -n +2 | awk '{print $1}')
  for dep in $deps; do
    case "$dep" in
      /usr/lib/*|/System/Library/*|@executable_path/*|@loader_path/*) ;;
      @rpath/*)
        base=$(basename "$dep")
        if [ ! -f "$root/lib/$base" ]; then
          echo "packaging: missing @rpath dependency $base needed by $file" >&2
          exit 1
        fi
        ;;
      *)
        echo "packaging: unresolved library path $dep in $file" >&2
        exit 1
        ;;
    esac
  done
done

install_name_tool -add_rpath "@executable_path/lib" "$root/AtomicsEngine" 2>/dev/null || true
for lib in "$root"/lib/*.dylib; do
  install_name_tool -add_rpath "@loader_path" "$lib" 2>/dev/null || true
done

# Ad-hoc sign the modified Mach-O files.
for file in "$root"/lib/*.dylib "$root/AtomicsEngine"; do
  codesign --force --sign - "$file"
done

cat > "$root/Run.command" <<'EOF'
#!/bin/sh
DIR="$(cd "$(dirname "$0")" && pwd)"
ICD="$DIR/MoltenVK_icd.json"
if ! cat > "$ICD" 2>/dev/null <<JSON
{
  "file_format_version": "1.0.0",
  "ICD": {
    "library_path": "$DIR/lib/libMoltenVK.dylib",
    "api_version": "1.3.0",
    "is_portability_driver": true
  }
}
JSON
then
  ICD="${TMPDIR:-/tmp}/AtomicsMoltenVK_icd.json"
  cat > "$ICD" <<JSON
{
  "file_format_version": "1.0.0",
  "ICD": {
    "library_path": "$DIR/lib/libMoltenVK.dylib",
    "api_version": "1.3.0",
    "is_portability_driver": true
  }
}
JSON
fi
export VK_ICD_FILENAMES="$ICD"
export VK_DRIVER_FILES="$ICD"
exec "$DIR/AtomicsEngine" "$@"
EOF
chmod +x "$root/Run.command"

cat > "$root/README-macos.txt" <<'EOF'
Atomics Physics Engine for macOS arm64

Needs macOS 13 or later on Apple Silicon.
Start the game with ./Run.command (or double-click it).
MoltenVK and the other needed libraries are in lib/.

If macOS says the app is damaged or from an unidentified developer, remove the
download quarantine flag once:
  xattr -dr com.apple.quarantine .
Then start Run.command again.

Saves, docs and shader packs are kept beside the program.
EOF

tar -C "$dist" -czf "$dist/$name.tar.gz" "$name"
ls -l "$dist/$name.tar.gz"
