#!/usr/bin/env python3
"""Repeatable benchmark harness: builds each sym benchmark natively and
the equivalent C program at -O2/-O3, runs warm-ups plus measured runs,
and reports median/min/stdev of wall time (execution only, no compile
time). Correctness is checked by comparing outputs."""
import json, os, statistics, subprocess, sys, tempfile, time

NAMES = ["fib", "loop_sum", "arithmetic", "local_access", "frequent_calls", "captures"]
RUNS = 30
WARM = 3

def run_timed(path):
    for _ in range(WARM):
        subprocess.run([path], stdout=subprocess.DEVNULL, check=True)
    times, out = [], None
    for _ in range(RUNS):
        t0 = time.perf_counter_ns()
        r = subprocess.run([path], capture_output=True, text=True, check=True)
        times.append((time.perf_counter_ns() - t0) / 1e6)
        out = r.stdout.strip()
    times.sort()
    return {"median_ms": statistics.median(times), "min_ms": times[0],
            "max_ms": times[-1], "stdev_ms": statistics.pstdev(times), "out": out}

def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    results = {}
    with tempfile.TemporaryDirectory() as tmp:
        for name in NAMES:
            sym_bin = os.path.join(tmp, name + ".sym")
            subprocess.run([os.path.join(root, "build/symc"),
                            os.path.join(root, "benchmarks", name + ".sym"),
                            "-o", sym_bin], check=True)
            bins = {"sym": sym_bin}
            for opt in ("O2", "O3"):
                b = os.path.join(tmp, f"{name}.c{opt[1]}")
                subprocess.run(["cc", f"-{opt}", os.path.join(root, "benchmarks", name + ".c"),
                                "-o", b, "-lm"], check=True)
                bins["c" + opt[1]] = b
            r = {k: run_timed(v) for k, v in bins.items()}
            assert r["sym"]["out"] == r["c2"]["out"] == r["c3"]["out"], (name, r)
            results[name] = r
            print(f"{name}: sym med={r['sym']['median_ms']:.3f}ms "
                  f"min={r['sym']['min_ms']:.3f} sd={r['sym']['stdev_ms']:.3f} | "
                  f"C-O2 med={r['c2']['median_ms']:.3f}ms ratio={r['sym']['median_ms']/r['c2']['median_ms']:.2f}x | "
                  f"C-O3 med={r['c3']['median_ms']:.3f}ms ratio={r['sym']['median_ms']/r['c3']['median_ms']:.2f}x")
    print(json.dumps(results, indent=1))

if __name__ == "__main__":
    main()
