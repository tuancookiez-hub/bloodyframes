"""Builds the kernels in gpu/ that run on graphics cards: python tools/kernel.py [path/to/clang [path/to/glslc]]

gpu_kernel.glsl and gpu_NAME_kernel.glsl become PTX for CUDA, in gpu_ptx.h and gpu_NAME_ptx.h, and all together SPIR-V for Vulkan,
in gpu_spirv.h. gpu_NAME_kernel.c is for kernels in C that only CUDA needs.
Needs a Clang with the NVPTX target, and glslc and spirv-val of the Vulkan SDK (https://vulkan.lunarg.com)."""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile

root = pathlib.Path(__file__).resolve().parent.parent / "gpu"
clang = sys.argv[1] if len(sys.argv) > 1 else "clang"
glslc = shutil.which(sys.argv[2] if len(sys.argv) > 2 else "glslc") or sys.exit("There is no glslc. It comes with the Vulkan SDK.")


def run(*command, **more):
    return subprocess.run([str(c) for c in command], check=True, stdout=subprocess.PIPE, **more).stdout


def write(name, text):
    (root / name).write_text(text, encoding="utf-8", newline="\n")


# gpu_ptx.h holds bf_ptx, gpu_filter_ptx.h holds bf_filter_ptx.
for source in sorted([*root.glob("gpu*_kernel.glsl"), *root.glob("gpu*_kernel.c")]):
    name = source.stem[:-len("_kernel")]
    language = ["-x", "c++", "-std=c++20", "-Wno-unused-const-variable", "-include", root / "gpu_glsl.h"] if source.suffix == ".glsl" else []
    ptx = run(clang, "--target=nvptx64-nvidia-cuda", "-march=sm_75", "-O3", "-nogpulib", "-ffp-contract=fast", "-Wall", "-Wdouble-promotion",
              *language, "-S", source, "-o", "-", text=True)
    quoted = "".join('"' + line.replace("\\", "\\\\").replace('"', '\\"') + '\\n"\n' for line in ptx.splitlines() if line.strip())
    write(f"{name}_ptx.h", f"// Generated from {source.name} by tools/kernel.py.\nstatic const char {name.replace('gpu', 'bf')}_ptx[] =\n{quoted};\n")

# Vulkan starts a kernel at `main` and hands it a block of at most 128 bytes: here each argument, eight bytes apart. Groups of 64 items
# are the largest that every card takes.
MAIN = """#version 460
#include "{source}"
layout(local_size_x = 8, local_size_y = 8) in;
layout(push_constant, std430) uniform Arguments {{ {members} }} arguments;
void main() {{ {name}({names}); }}
"""
arrays, table = "", ""
with tempfile.TemporaryDirectory() as folder:
    built = pathlib.Path(folder) / "kernel.spv"
    for source in sorted(root.glob("gpu*_kernel.glsl")):
        for name, arguments in re.findall(r"^KERNEL (\w+)\((.*?)\)", source.read_text(encoding="utf-8"), re.M):
            each = [a.split() for a in arguments.split(",")]
            assert len(each) <= 14, f"{name} has more arguments than gpu.c passes on"
            text = MAIN.format(source=source.name, name=name, members=" ".join(f"layout(offset = {i * 8}) {kind} {a};" for i, (kind, a) in enumerate(each)),
                               names=", ".join("arguments." + a for _, a in each))
            run(glslc, "-O", "--target-env=vulkan1.2", "-fshader-stage=compute", "-Werror", "-I", root, "-", "-o", built, input=text.encode())
            run(pathlib.Path(glslc).with_name("spirv-val" + pathlib.Path(glslc).suffix), "--target-env", "vulkan1.2", built)
            code = built.read_bytes()
            words = [hex(int.from_bytes(code[i:i + 4], "little")) for i in range(0, len(code), 4)]
            arrays += f"static const uint32_t {name}_spirv[] = {{\n" + "".join(",".join(words[i:i + 16]) + ",\n" for i in range(0, len(words), 16)) + "};\n"
            table += f'    {{"{name}", {name}_spirv, sizeof {name}_spirv}},\n'
write("gpu_spirv.h", "// Generated from the kernels in GLSL by tools/kernel.py.\n" + arrays +
      "static const struct { const char *name; const uint32_t *words; size_t bytes; } bf_spirv[] = {\n" + table + "};\n")
