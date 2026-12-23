"""Rebuilds gpu_ptx.h from gpu_kernel.c. Needs a Clang with the NVPTX target: python tools/kernel.py [path/to/clang]"""
import pathlib
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parent.parent
clang = sys.argv[1] if len(sys.argv) > 1 else "clang"
ptx = subprocess.run(
    [clang, "--target=nvptx64-nvidia-cuda", "-march=sm_75", "-O3", "-nogpulib", "-ffp-contract=fast", "-Wall",
     "-S", str(root / "gpu_kernel.c"), "-o", "-"],
    check=True, capture_output=True, text=True).stdout
quoted = "".join('"' + line.replace("\\", "\\\\").replace('"', '\\"') + '\\n"\n' for line in ptx.splitlines() if line.strip())
(root / "gpu_ptx.h").write_text(
    "// Generated from gpu_kernel.c by tools/kernel.py.\nstatic const char bf_ptx[] =\n" + quoted + ";\n", newline="\n")
