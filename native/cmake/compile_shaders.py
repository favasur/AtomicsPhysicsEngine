#!/usr/bin/env python3
"""Compile the engine shaders to SPIR-V C arrays for the Linux build.

Same output as native/build.bat: every shader in engine/shaders, then the
pack variants built with -DPACK.
"""
import os
import subprocess
import sys

PACK = [
    "surface", "surffar", "body", "tree", "prop", "gear", "gear_build",
    "gear_metal", "gear_beast", "gear_home", "block", "blockfar",
]


def run(glslc, shader_dir, src, out, extra):
    cmd = [glslc, "--target-env=vulkan1.3", "-O0", "-I", shader_dir, "-mfmt=c", *extra, src, "-o", out]
    r = subprocess.run(cmd)
    if r.returncode != 0:
        sys.exit("glslc failed for " + src)


def main():
    if len(sys.argv) != 4:
        sys.exit("usage: compile_shaders.py <glslc> <shader dir> <out dir>")
    glslc, shader_dir, out_dir = sys.argv[1:4]
    os.makedirs(out_dir, exist_ok=True)
    names = sorted(
        n for n in os.listdir(shader_dir)
        if n.endswith((".comp", ".vert", ".frag"))
    )
    lines = ["#pragma once", "#include <cstdint>", "namespace spv {"]
    for name in names:
        var = name.replace(".", "_")
        run(glslc, shader_dir, os.path.join(shader_dir, name),
            os.path.join(out_dir, name + ".inc"), [])
        lines.append(f"inline constexpr uint32_t {var}[] =")
        lines.append(f'#include "{name}.inc"')
        lines.append(";")
    for name in PACK:
        src = os.path.join(shader_dir, name + ".frag")
        if not os.path.isfile(src):
            sys.exit("missing pack shader source " + src)
        run(glslc, shader_dir, src, os.path.join(out_dir, f"pack_{name}.frag.inc"), ["-DPACK"])
        lines.append(f"inline constexpr uint32_t pack_{name}_frag[] =")
        lines.append(f'#include "pack_{name}.frag.inc"')
        lines.append(";")
    lines.append("}")
    with open(os.path.join(out_dir, "shaders.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    # the look of the menus, as a string for the start menu
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
    import uimatter
    uimatter.write(out_dir)


if __name__ == "__main__":
    main()
