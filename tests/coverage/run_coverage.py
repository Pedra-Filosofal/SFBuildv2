"""Quantified line/branch coverage for the header across black-box suites.

Builds real header (implementation included) with GCC --coverage -O0 in isolated
temporary directories, runs the instrumented programs, runs gcov and unions the
per-line and per-branch coverage across programs. No external lcov needed.

Usage: python tests/coverage/run_coverage.py [--output summary.json]
Requires gcc and gcov on PATH.
"""
from pathlib import Path
import argparse, json, os, re, shutil, subprocess, sys, tempfile

ROOT = Path(__file__).resolve().parents[2]
SUFFIX = ".exe" if os.name == "nt" else ""

def run(cmd, cwd=None, **kw):
    r = subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, **kw)
    if r.returncode != 0:
        raise RuntimeError(f"command failed ({r.returncode}): {cmd}\nSTDOUT:\n{r.stdout[-2000:]}\nSTDERR:\n{r.stderr[-2000:]}")
    return r

def compile_cov(gcc, source, exe):
    run([gcc, "-std=c11", "-O0", "-g", "--coverage", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT), str(source), "-o", str(exe)])

def parse_header_gcov(path):
    lines = {}
    branches = {}
    current = None
    rx_line = re.compile(r"^\s*([^:]+):\s*(\d+):")
    rx_branch = re.compile(r"^branch\s+(\d+)\s+(.*)$")
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        m = rx_line.match(raw)
        if m:
            token = m.group(1).strip(); lineno = int(m.group(2))
            if lineno > 0 and token != "-":
                covered = token not in ("#####", "=====") and any(c.isdigit() for c in token)
                lines[lineno] = lines.get(lineno, False) or covered
            current = lineno
            continue
        b = rx_branch.match(raw)
        if b and current:
            idx = int(b.group(1)); rest = b.group(2)
            tm = re.search(r"taken\s+(\d+)", rest)
            taken = bool(tm and int(tm.group(1)) > 0)
            branches[(current, idx)] = branches.get((current, idx), False) or taken
    return lines, branches

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--output", default="")
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    gcc = shutil.which("gcc") or shutil.which("gcc.exe"); gcov = shutil.which("gcov") or shutil.which("gcov.exe")
    if not gcc or not gcov: raise SystemExit("gcc and gcov must be on PATH")
    temp = Path(tempfile.mkdtemp(prefix="sf-coverage-"))
    per_program = {}; union_lines = {}; union_branches = {}

    def collect(name, d):
        gcda = sorted(d.glob("*.gcda"))
        if not gcda: raise RuntimeError(f"no gcda generated for {name}")
        run([gcov, "-b", "-c", "-p", gcda[0].name], cwd=d)
        headers = [p for p in d.glob("*.gcov") if "sf_build_v2.h.gcov" in p.name]
        if not headers: raise RuntimeError(f"no header gcov for {name}: {[p.name for p in d.glob('*.gcov')]}")
        lines, branches = parse_header_gcov(headers[0])
        lc = sum(lines.values()); bc = sum(branches.values())
        per_program[name] = {"lines_total": len(lines), "lines_hit": lc, "line_pct": round(100*lc/len(lines), 2),
                             "branches_total": len(branches), "branches_taken": bc,
                             "branch_pct": round(100*bc/len(branches), 2) if branches else 0.0}
        for k, v in lines.items(): union_lines[k] = union_lines.get(k, False) or v
        for k, v in branches.items(): union_branches[k] = union_branches.get(k, False) or v
        print(f"{name:12s} lines {lc}/{len(lines)} ({per_program[name]['line_pct']}%) branches {bc}/{len(branches)} ({per_program[name]['branch_pct']}%)", flush=True)

    try:
        # 1. Legacy functional/incremental C suite (self-helper child processes included).
        d = temp / "legacy"; d.mkdir(); exe = d / ("tests" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/legacy/test_v2.c", exe)
        (d / "suite").mkdir()
        run([str(exe), str(d / "suite")], cwd=d)
        collect("legacy", d)

        # 2. Horizontal incremental oracle: deterministic extended + small seeded model.
        d = temp / "incremental"; d.mkdir(); exe = d / ("incremental_oracle" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/incremental/differential_oracle.c", exe)
        run([str(exe), "2", "4"], cwd=d)
        collect("incremental", d)

        # 3. Full persistence fault-injection and crash-recovery matrix.
        d = temp / "faults"; d.mkdir(); exe = d / ("fault_matrix" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/faults/fault_matrix.c", exe)
        run([str(exe)], cwd=d)
        collect("faults", d)

        # 4. Generic SF core conformance with ghost ownership.
        d = temp / "core"; d.mkdir(); exe = d / ("core_conformance" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/formal/core_conformance.c", exe)
        run([str(exe)], cwd=d)
        collect("core", d)

        # 5. Invalid-input contract probes for public API validation branches.
        d = temp / "guards"; d.mkdir(); exe = d / ("branch_guards" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/coverage/branch_guards.c", exe)
        run([str(exe)], cwd=d)
        collect("api_guards", d)

        # 5b. Early internal declaration/distribution validation guards.
        d = temp / "internal_guards"; d.mkdir(); exe = d / ("internal_guards" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/coverage/internal_guards.c", exe)
        run([str(exe)], cwd=d)
        collect("internal_guards", d)

        # 5c. Wire field decoder boundaries (lengths, overrun, NUL, reuse buffer).
        d = temp / "wire_guards"; d.mkdir(); exe = d / ("wire_guards" + SUFFIX)
        compile_cov(gcc, ROOT / "tests/coverage/wire_guards.c", exe)
        run([str(exe)], cwd=d)
        collect("wire_guards", d)

        # 6. Deterministic fuzz-corpus/random replay through the standalone drivers.
        helper = temp / ("payload_helper" + SUFFIX)
        run([gcc, "-std=c11", "-O2", str(ROOT / "tests/fuzz/payload_helper.c"), "-o", str(helper)])
        fuzz_runs = [
            ("fuzz_certificate", 500, False),
            ("fuzz_cache_manifest", 500, False),
            ("fuzz_dep_json", 2000, False),
            ("fuzz_depfile", 100, True),
            ("fuzz_msvc_json", 100, True),
            ("fuzz_checkpoint", 500, False),
            ("fuzz_cli", 5000, False),
        ]
        for name, iterations, needs_helper in fuzz_runs:
            d = temp / name; d.mkdir(); exe = d / (name + SUFFIX)
            run([gcc, "-std=c11", "-O0", "-g", "--coverage", "-DSF_FUZZ_STANDALONE",
                 "-I", str(ROOT), str(ROOT / "tests/fuzz" / (name + ".c")), "-o", str(exe)])
            env = os.environ.copy(); env["SF_FUZZ_SMOKE_ITERS"] = str(iterations)
            if needs_helper: env["SF_FUZZ_HELPER"] = str(helper)
            corpus_dir = ROOT / "tests/fuzz/corpus" / name.removeprefix("fuzz_")
            seeds = sorted(str(p) for p in corpus_dir.iterdir() if p.is_file())
            run([str(exe), str(d)] + seeds, cwd=d, env=env)
            collect(name, d)

        # 7. Instrumented CLI recipe: plan/build/graph/explain/rebuild/clean.
        d = temp / "recipe"; d.mkdir(); (d / "src").mkdir()
        header = str(ROOT / "sf_build_v2.h").replace("\\", "/")
        (d / "recipe.c").write_text('#define SF_BUILD_IMPLEMENTATION\n#include "' + header + '"\nint main(int argc, char **argv) { return sf_project_main(argc, argv, (SF_Project){.workers=2}); }\n', encoding="ascii")
        (d / "src/main.c").write_text('#include <stdio.h>\n#include "config.h"\nint main(void) { return VALUE; }\n', encoding="ascii")
        (d / "src/config.h").write_text("#define VALUE 0\n", encoding="ascii")
        exe = d / ("recipe" + SUFFIX); compile_cov(gcc, d / "recipe.c", exe)
        run([str(exe), "plan"], cwd=d); run([str(exe), "build", "-k", "--group-output"], cwd=d)
        run([str(exe), "graph", "--current", "--local"], cwd=d); run([str(exe), "build", "--explain"], cwd=d)
        (d / "src/config.h").write_text("#define VALUE 7\n", encoding="ascii")
        run([str(exe), "build", "-k", "--group-output"], cwd=d); run([str(exe), "clean"], cwd=d)
        invalid_cli = [
            ["help", "--", "x"],
            ["build", "--interval-ms=1"], ["build", "--rounds=1"],
            ["build", "--launcher=foo"], ["build", "--executor-id=x"],
            ["build", "--launcher=foo", "--executor-id=x", "--worker=local,1"],
            ["build", "--ssh=/x"], ["build", "--ssh-config=/x"],
            ["build", "--ssh=", "--worker=local,1"], ["build", "--ssh-config=", "--worker=local,1"],
            ["distributed"],
            ["help", "--launcher=foo", "--executor-id=x"],
            ["help", "--worker=local,1", "--executor-id=x"],
            ["help", "--cache-objects"],
            ["build", "--group-output", "--launcher=foo", "--executor-id=x"],
            ["build", "-k", "--worker=local,1", "--executor-id=x"],
            ["build", "--color=rainbow"],
        ]
        for args in invalid_cli:
            r = subprocess.run([str(exe)] + args, cwd=d, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if r.returncode != 1:
                raise RuntimeError(f"invalid CLI unexpectedly returned {r.returncode}: {args}")
        collect("cli_recipe", d)

        def pct(hit, total): return round(100.0 * hit / total, 2) if total else 0.0
        lt, lh = len(union_lines), sum(union_lines.values())
        bt, bh = len(union_branches), sum(union_branches.values())
        summary = {
            "toolchain": Path(gcc).name, "source": "sf_build_v2.h",
            "note": "Union across independent instrumented programs; lines hit if any program executes them. Windows conditional code is included on Windows.",
            "union": {"lines_total": lt, "lines_hit": lh, "line_pct": pct(lh, lt),
                      "branches_total": bt, "branches_taken": bh, "branch_pct": pct(bh, bt)},
            "programs": per_program,
        }
        print(json.dumps(summary["union"], ensure_ascii=False))
        if a.output:
            Path(a.output).parent.mkdir(parents=True, exist_ok=True)
            Path(a.output).write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
            print("wrote", a.output)
        return 0
    finally:
        if not a.keep: shutil.rmtree(temp, ignore_errors=True)
        else: print("kept", temp)

if __name__ == "__main__":
    sys.exit(main())
