"""Compare the real C sfz_* kernel decisions against BuildKernel.lean output.

Usage: python run_build_kernel_conformance.py <conformance.exe> [path/to/lean]
Requires a compiled build_kernel_conformance executable; Lean is found via PATH
or the optional second argument. Exit 0 only when all canonical lines match.
"""
from pathlib import Path
import os, shutil, subprocess, sys, tempfile

def main():
    if len(sys.argv) < 2:
        raise SystemExit("usage: run_build_kernel_conformance.py <conformance.exe> [lean]")
    here = Path(__file__).resolve().parent
    c_exe = Path(sys.argv[1])
    lean = sys.argv[2] if len(sys.argv) > 2 else (shutil.which("lean") or shutil.which("lean.exe"))
    if not lean:
        raise SystemExit("lean executable not found")
    c = subprocess.run([str(c_exe)], capture_output=True, text=True)
    if c.returncode != 0:
        print("C conformance runner failed", c.returncode, c.stderr); return 1
    with tempfile.TemporaryDirectory(prefix="sf-build-kernel-") as td:
        env = dict(os.environ)
        r = subprocess.run([lean, "-o", str(Path(td) / "BuildKernel.olean"), "BuildKernel.lean"],
                           cwd=here, capture_output=True, text=True)
        if r.returncode != 0:
            print("Lean BuildKernel compile failed", r.stdout, r.stderr); return 1
        env["LEAN_PATH"] = td + os.pathsep + env.get("LEAN_PATH", "")
        r = subprocess.run([lean, "--run", "BuildKernelExport.lean"], cwd=here,
                           capture_output=True, text=True, env=env)
        if r.returncode != 0:
            print("Lean exporter failed", r.stdout, r.stderr); return 1
    c_lines = sorted(c.stdout.splitlines()); l_lines = sorted(r.stdout.splitlines())
    if c_lines != l_lines:
        cset, lset = set(c_lines), set(l_lines)
        print("mismatches:", len(cset - lset) + len(lset - cset))
        for x in sorted(cset - lset)[:8]: print("  C-only:", x)
        for x in sorted(lset - cset)[:8]: print("  Lean-only:", x)
        return 1
    reuse = sum(line.startswith("REUSE ") for line in l_lines)
    proj = sum(line.startswith("PROJ ") for line in l_lines)
    print(f"BUILD KERNEL CONFORMANCE OK reuse_cases={reuse} projection_cases={proj} lines={len(l_lines)} mismatches=0")
    return 0

if __name__ == "__main__":
    sys.exit(main())
