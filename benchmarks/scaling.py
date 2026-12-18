"""Measures how the analysis time and memory grow with project size.

Generates synthetic projects of increasing size (the same code as synthetic.hpp),
runs `scars analyze` on each several times, and reports the median of every stage.
The first run of each size is discarded as a warm-up, so the numbers are for warm
file caches. The scaling exponent is the slope of log(time) against log(functions):
about 1 means time grows in step with the size, 2 would mean quadratic growth.

usage: python scaling.py <scars executable> [--runs 5] [--files 20]
                         [--sizes 25 50 100 200 400] [--output results.json]
"""
import argparse
import json
import math
import os
import pathlib
import platform
import re
import shutil
import statistics
import subprocess
import sys
import tempfile
import time


def synthetic_module(functions, previous=""):
    text = ""
    if previous:
        text += f"import {{ f{functions - 1} as imported }} from './{previous}.js';\n"
    for i in range(functions):
        text += f"export function f{i}(a, b) {{\n"
        text += "  let total = 0;\n"
        text += f"  const unused{i} = a * 2 + b * 2;\n"
        text += "  for (let k = 0; k < a; k++) {\n"
        text += "    if (k % 2 === 0) { total += k * b; } else { total -= b; }\n"
        text += "  }\n"
        text += "  while (total > 100) { total = total / 2; }\n"
        if i > 0:
            text += f"  return f{i - 1}(total, b) + (a + b) * (a + b);\n"
        elif previous:
            text += "  return imported(total, b);\n"
        else:
            text += "  return total;\n"
        text += "}\n"
    return text


def write_project(directory, files, functions):
    directory.mkdir(parents=True)
    for m in range(files):
        previous = f"m{m - 1}" if m else ""
        (directory / f"m{m}.js").write_text(synthetic_module(functions, previous), encoding="ascii")


def first_line(command):
    try:
        done = subprocess.run(command, capture_output=True, text=True, timeout=30)
        return (done.stdout or done.stderr).strip().splitlines()[0]
    except (OSError, IndexError, subprocess.SubprocessError):
        return "unknown"


def cpu_name():
    if sys.platform == "win32":
        try:
            import winreg
            key = winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE,
                                 r"HARDWARE\DESCRIPTION\System\CentralProcessor\0")
            return winreg.QueryValueEx(key, "ProcessorNameString")[0].strip()
        except OSError:
            pass
    try:
        for line in open("/proc/cpuinfo", encoding="utf-8"):
            if line.startswith("model name"):
                return line.split(":", 1)[1].strip()
    except OSError:
        pass
    return platform.processor() or "unknown"


def memory_gib():
    if sys.platform == "win32":
        import ctypes

        class Status(ctypes.Structure):
            _fields_ = [("length", ctypes.c_ulong), ("load", ctypes.c_ulong),
                        ("total", ctypes.c_ulonglong), ("avail", ctypes.c_ulonglong),
                        ("page_total", ctypes.c_ulonglong), ("page_avail", ctypes.c_ulonglong),
                        ("virt_total", ctypes.c_ulonglong), ("virt_avail", ctypes.c_ulonglong),
                        ("ext", ctypes.c_ulonglong)]
        status = Status()
        status.length = ctypes.sizeof(Status)
        ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(status))
        return round(status.total / 2**30, 1)
    try:
        for line in open("/proc/meminfo", encoding="utf-8"):
            if line.startswith("MemTotal"):
                return round(int(line.split()[1]) / 2**20, 1)
    except OSError:
        pass
    return None


def build_info(executable):
    """Compiler and build type, read from the CMake cache of the build that made it."""
    for parent in executable.resolve().parents:
        cache = parent / "CMakeCache.txt"
        if cache.is_file():
            text = cache.read_text(encoding="utf-8", errors="replace")
            compiler = re.search(r"^CMAKE_CXX_COMPILER:\w+=(.+)$", text, re.M)
            build_type = re.search(r"^CMAKE_BUILD_TYPE:\w+=(.*)$", text, re.M)
            path = compiler.group(1) if compiler else ""
            return {"compiler": path, "compiler_version": first_line([path, "--version"]) if path else "unknown",
                    "build_type": build_type.group(1) if build_type else "unknown"}
    return {"compiler": "unknown", "compiler_version": "unknown", "build_type": "unknown"}


def git_state(repository):
    commit = first_line(["git", "-C", str(repository), "rev-parse", "HEAD"])
    dirty = subprocess.run(["git", "-C", str(repository), "status", "--porcelain"],
                           capture_output=True, text=True).stdout.strip() != ""
    return {"commit": commit, "uncommitted_changes": dirty}


def run_once(executable, project, output, extra=()):
    started = time.perf_counter()
    done = subprocess.run([str(executable), "analyze", str(project), "--format", "json",
                           "--output", str(output), *extra], capture_output=True, text=True)
    wall = (time.perf_counter() - started) * 1000
    if done.returncode != 0:
        raise SystemExit(f"scars failed: {done.stderr}")
    report = json.loads(output.read_text(encoding="utf-8"))
    return report, wall


def median_of(values):
    return statistics.median(values)


def measure(executable, project, output, runs, extra=()):
    run_once(executable, project, output, extra)  # Warm-up.
    reports, walls = zip(*(run_once(executable, project, output, extra) for _ in range(runs)))
    stages = {key: median_of([r["timings_ms"][key] for r in reports]) for key in reports[0]["timings_ms"]}
    return {
        "stages_ms": {key: round(value, 2) for key, value in stages.items()},
        "wall_ms": round(median_of(walls), 2),
        "peak_memory_mib": round(median_of([r["resources"]["peak_memory_bytes"] for r in reports]) / 2**20, 1),
        "findings": reports[0]["findings_count"],
        "cache": reports[-1].get("cache"),
    }


def exponent(points):
    """Slope of log(time) against log(size), by least squares."""
    xs = [math.log(size) for size, _ in points]
    ys = [math.log(time_ms) for _, time_ms in points]
    mean_x, mean_y = statistics.fmean(xs), statistics.fmean(ys)
    return sum((x - mean_x) * (y - mean_y) for x, y in zip(xs, ys)) / sum((x - mean_x) ** 2 for x in xs)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("executable", type=pathlib.Path)
    parser.add_argument("--runs", type=int, default=5, help="timed runs per size (default 5)")
    parser.add_argument("--files", type=int, default=20, help="modules per project (default 20)")
    parser.add_argument("--sizes", type=int, nargs="+", default=[25, 50, 100, 200, 400],
                        help="functions per module (default 25 50 100 200 400)")
    parser.add_argument("--output", type=pathlib.Path, help="write the results as JSON")
    args = parser.parse_args()
    if not args.executable.is_file():
        raise SystemExit(f"no such executable: {args.executable}")

    repository = pathlib.Path(__file__).resolve().parent.parent
    if first_line([str(args.executable), "--help"]) == "unknown":
        raise SystemExit(f"cannot run {args.executable}")
    work = pathlib.Path(tempfile.mkdtemp(prefix="scars-scaling-"))
    results = []
    try:
        cache = work / "cache"
        for functions in args.sizes:
            project = work / f"project-{functions}"
            write_project(project, args.files, functions)
            output = work / "report.json"
            row = {"files": args.files, "functions": args.files * functions,
                   "source_kib": round(sum(f.stat().st_size for f in project.iterdir()) / 1024)}
            row["cold"] = measure(args.executable, project, output, args.runs)
            shutil.rmtree(cache, ignore_errors=True)
            run_once(args.executable, project, output, ("--cache", str(cache)))  # Fill the cache.
            row["warm_cache"] = measure(args.executable, project, output, args.runs, ("--cache", str(cache)))
            results.append(row)
            print(f"{row['functions']:>7} functions: total {row['cold']['stages_ms']['total']:>8.1f} ms, "
                  f"with warm cache {row['warm_cache']['stages_ms']['total']:>7.1f} ms, "
                  f"peak {row['cold']['peak_memory_mib']} MiB", flush=True)
    finally:
        shutil.rmtree(work, ignore_errors=True)

    points = [(r["functions"], r["cold"]["stages_ms"]["total"]) for r in results]
    memory_points = [(r["functions"], r["cold"]["peak_memory_mib"]) for r in results]
    summary = {
        "date_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "machine": {"os": platform.platform(), "cpu": cpu_name(), "logical_cpus": os.cpu_count(),
                    "memory_gib": memory_gib()},
        "build": build_info(args.executable),
        "source": git_state(repository),
        "method": {"runs_per_size": args.runs, "statistic": "median", "warm_up_runs": 1,
                   "files_per_project": args.files, "functions_per_file": args.sizes},
        "scaling_exponent_time": round(exponent(points), 2),
        "scaling_exponent_memory": round(exponent(memory_points), 2),
        "results": results,
    }
    print(f"\nscaling exponent (time): {summary['scaling_exponent_time']}  "
          f"(memory: {summary['scaling_exponent_memory']}); 1.0 is linear")
    print(f"{summary['machine']['cpu']}, {summary['machine']['memory_gib']} GiB, "
          f"{summary['build']['compiler_version']}, {summary['build']['build_type']}, "
          f"commit {summary['source']['commit'][:10]}"
          f"{' (with uncommitted changes)' if summary['source']['uncommitted_changes'] else ''}")
    if args.output:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(json.dumps(summary, indent=2), encoding="utf-8")
        print(f"written to {args.output}")


if __name__ == "__main__":
    main()
