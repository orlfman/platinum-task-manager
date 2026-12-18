#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 orlfman
# SPDX-License-Identifier: GPL-3.0-or-later

"""User-run precise clock measurements. Never changes counter policy."""

import argparse
import json
import os
import re
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

BINARY = Path(__file__).resolve().parents[1] / "build/release/ptm-clock-bench"


def number(path):
    try:
        return int(path.read_text())
    except (OSError, ValueError):
        return None


def cal():
    try:
        lines = Path("/proc/interrupts").read_text().splitlines()
        row = next(line.split()[1:] for line in lines if line.strip().startswith("CAL:"))
        return {name: int(value) for name, value in zip(lines[0].split(), row)}
    except (OSError, ValueError, StopIteration, IndexError):
        return {}


def observe():
    residency = {}
    for path in sorted(Path("/sys/devices/system/cpu").glob("cpu[0-9]*/cpuidle/state*/time")):
        value = number(path)
        if value is not None:
            residency[f"{path.parents[2].name}/{path.parent.name}"] = value
    energy = {}
    # Package zones of one prefix only, as the app selects them: the MMIO
    # alias reports the same energy, so summing both would double it (#360).
    def packages(prefix):
        found = []
        for path in sorted(Path("/sys/class/powercap").glob(prefix + ":*")):
            if not re.fullmatch(re.escape(prefix) + r":[0-9a-f]{1,8}", path.name):
                continue
            try:
                if (path / "name").read_text().startswith("package-"):
                    found.append(path)
            except OSError:
                continue
        return found

    for path in packages("intel-rapl") or packages("intel-rapl-mmio"):
        try:
            if not (path / "name").read_text().startswith("package-"):
                continue
        except OSError:
            continue
        limit = number(path / "max_energy_range_uj")
        begin = time.monotonic_ns()
        value = number(path / "energy_uj")
        stamp = (begin + time.monotonic_ns()) / 2
        if value is not None and limit:
            energy[path.name] = stamp, value, limit
    return residency, energy, cal(), time.monotonic_ns()


def delta(before, after):
    def changes(a, b):
        if a.keys() != b.keys() or not a or any(b[k] < v for k, v in a.items()):
            return None
        return {k: b[k] - v for k, v in a.items()}

    packages = {}
    for key, (t, uj, limit) in before[1].items():
        if key in after[1] and after[1][key][2] == limit:
            end, value, _ = after[1][key]
            packages[key] = {"seconds": (end - t) / 1e9, "joules": ((value - uj) % limit) / 1e6}
    calls = changes(before[2], after[2])
    return {"seconds": (after[3] - before[3]) / 1e9, "CAL": calls,
            "sum_CAL": sum(calls.values()) if calls else None, "packages": packages or None,
            "residency_us": changes(before[0], after[0])}


def reference(worker):
    # Bracket a single interval of an already warm worker. Only the tiny
    # handshake runs inside turbostat's command window. Keep these trials
    # separate from the CAL, energy and residency measurements.
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "bzy.txt"
        subprocess.run(["turbostat", "--no-msr", "--quiet", "--show", "CPU,Busy%,Bzy_MHz",
                        "--out", str(path), "--", "sh", "-c",
                        'printf g && read -r result && test "$result" = done'],
                       stdin=worker.stdout, stdout=worker.stdin, check=True, timeout=15,
                       env={**os.environ, "LC_ALL": "C"})
        raw = path.read_text()
    values = {}
    cpu = mhz = None
    for line in raw.splitlines():
        fields = line.split()
        if "CPU" in fields and "Bzy_MHz" in fields:
            cpu, mhz = fields.index("CPU"), fields.index("Bzy_MHz")
        elif cpu is not None and len(fields) > max(cpu, mhz) and fields[cpu].isdigit():
            try:
                values[int(fields[cpu])] = float(fields[mhz])
            except ValueError:
                continue  # turbostat prints "-" for a CPU with no busy time (#360)
    if not values:
        raise RuntimeError(f"No per-CPU Bzy_MHz readings in {raw!r}")
    return values


def parse_samples(lines, ref):
    samples = []
    for line in lines:
        kind, *parts = line.split()
        if kind == "sample":
            stamp, precise, reason, speed = parts
            samples.append({"boot_ms": int(stamp), "precise": bool(int(precise)), "reason": int(reason),
                            "speed_MHz": float(speed), "cpus": {}})
        elif kind == "cpu":
            cpu, busy, mhz, measured = map(int, parts)
            row = {"ticks": busy, "MHz": mhz, "precise": bool(measured)}
            if cpu in ref:
                row["Bzy_MHz"] = ref[cpu]
                if measured:
                    row["difference_MHz"] = mhz - ref[cpu]
            samples[-1]["cpus"][cpu] = row
    for sample in samples:
        busy = [row for row in sample["cpus"].values() if row["ticks"] > 0]
        if sample["precise"] and busy:
            total = sum(row["ticks"] for row in busy)
            for key in ("MHz", "Bzy_MHz"):
                if all(key in row for row in busy):
                    sample["weighted_" + key] = sum(row["ticks"] * row[key] for row in busy) / total
            if abs(sample["weighted_MHz"] - sample["speed_MHz"]) > 0.001:
                raise RuntimeError("Speed reconstruction mismatch")
    return samples


def window(mode, interval, count, compare=False):
    cmd = [BINARY, "--" + mode, str(interval), str(count)]
    with subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as worker:
        try:
            if worker.stdout.readline() != b"ready\n":
                raise RuntimeError("Worker unavailable. Check counter access and the Release build.")
            row = {"mode": mode, "interval_ms": interval, "comparison": compare}
            ref = {}
            if compare:
                ref = reference(worker)
            else:
                before = observe()
                worker.stdin.write(b"g")
                worker.stdin.flush()
                if worker.stdout.readline() != b"done\n":
                    raise RuntimeError("Incomplete worker window")
                row.update(delta(before, observe()))
            data, _ = worker.communicate(b"q", timeout=5)
            if worker.returncode:
                raise RuntimeError("Worker failed")
        finally:
            if worker.poll() is None:
                worker.kill()
    head, *lines = data.decode().splitlines()
    row["worker_cpu_us_wall_us_allocations_max"] = head
    row["samples"] = parse_samples(lines, ref)
    if len(row["samples"]) != count:
        raise RuntimeError("Missing worker samples")
    print(json.dumps(row), flush=True)
    return row


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--control-only", action="store_true", help="smoke test without counter access")
    args = parser.parse_args()
    if os.geteuid() == 0:
        parser.error("Run as the desktop user")
    if args.control_only:
        window("control", 500, 1)
        return
    for interval in (500, 2000):
        modes = ("control", "live")
        calls = {mode: [] for mode in modes}
        for pair in range(6):
            for mode in (modes if pair % 2 == 0 else reversed(modes)):
                row = window(mode, interval, 4000 // interval)
                if row["sum_CAL"] is not None:
                    calls[mode].append(row["sum_CAL"])
        for mode, series in calls.items():
            print(json.dumps({"interval_ms": interval, "mode": mode, "CAL_min_median_max":
                              [min(series), statistics.median(series), max(series)] if series else None}))
        for _ in range(3):
            window("live", interval, 1, compare=True)


if __name__ == "__main__":
    main()
