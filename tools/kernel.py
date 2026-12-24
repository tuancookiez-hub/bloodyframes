"""Rebuilds gpu/gpu_ptx.h from gpu_kernel.c, and gpu_NAME_ptx.h from each gpu_NAME_kernel.c.
Needs a Clang with the NVPTX target: python tools/kernel.py [path/to/clang]"""
import pathlib
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parent.parent / "gpu"
clang = sys.argv[1] if len(sys.argv) > 1 else "clang"
for source in sorted(root.glob("gpu*_kernel.c")):
    name = source.stem[:-len("_kernel")]
    ptx = subprocess.run(
        [clang, "--target=nvptx64-nvidia-cuda", "-march=sm_75", "-O3", "-nogpulib", "-ffp-contract=fast", "-Wall",
         "-S", str(source), "-o", "-"],
        check=True, capture_output=True, text=True).stdout
    quoted = "".join('"' + line.replace("\\", "\\\\").replace('"', '\\"') + '\\n"\n' for line in ptx.splitlines() if line.strip())
    # gpu_ptx.h holds bf_ptx, gpu_filter_ptx.h holds bf_filter_ptx.
    (root / f"{name}_ptx.h").write_text(
        f"// Generated from {source.name} by tools/kernel.py.\nstatic const char {name.replace('gpu', 'bf')}_ptx[] =\n" + quoted + ";\n", newline="\n")
