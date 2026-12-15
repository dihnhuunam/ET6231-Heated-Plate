#!/usr/bin/env python3
"""Combine repeated benchmark runs into median CSVs in the program's own format.

run_benchmarks.sh writes a log with "=== rep=R N=N start ..." markers, each followed by the
program's 'Results written to "<csv>"' lines. For each grid size and configuration, this
script takes the median execution time across repetitions for the parallel solver and for
the Serial reference of the same runs, then recomputes speedup and efficiency from those
medians. The output directory gets one size_<N>/ directory per grid, which
scripts/plot_metrics.py accepts directly, and a summary.csv with every measurement.
"""

import argparse
import csv
import re
import statistics
import sys
from collections import defaultdict
from pathlib import Path


def read_log(log_path):
    runs = defaultdict(list)  # (size, file name) -> [csv paths]
    size = None
    for line in log_path.read_text().splitlines():
        marker = re.match(r"=== rep=\d+ N=(\d+) start", line)
        if marker:
            size = int(marker.group(1))
            continue
        written = re.match(r'Results written to "(.+)"', line)
        if written:
            if size is None:
                raise ValueError(f"{log_path}: results listed before any '=== rep=... start' marker.")
            path = Path(written.group(1))
            runs[(size, path.name)].append(path)
    if not runs:
        raise ValueError(f"{log_path}: no 'Results written to' lines.")
    return runs


def combine(size, name, paths, out_root):
    per_count = defaultdict(lambda: defaultdict(list))
    header = None
    for path in paths:
        with path.open(newline="") as file:
            reader = csv.reader(file)
            header = next(reader)
            if len(header) != 4:
                raise ValueError(f"{path}: expected one Serial and one parallel column, got {header}.")
            for row in reader:
                count, metric, serial_value, parallel_value = int(row[0]), row[1], row[2], row[3]
                per_count[count][metric].append((serial_value, parallel_value))

    out_dir = out_root / f"size_{size}"
    out_dir.mkdir(parents=True, exist_ok=True)
    count_metric = "thread_count" if "thread" in header[0] else "work_item_count"
    summary = []
    with (out_dir / name).open("w", newline="") as file:
        writer = csv.writer(file)
        writer.writerow(header)
        for count in sorted(per_count):
            metrics = per_count[count]
            serial_times = [float(s) for s, _ in metrics["execution_time"]]
            parallel_times = [float(p) for _, p in metrics["execution_time"]]
            serial_median = statistics.median(serial_times)
            parallel_median = statistics.median(parallel_times)
            workers = {int(p) for _, p in metrics[count_metric]}
            if len(workers) != 1:
                raise ValueError(f"N={size} {name} count={count}: worker counts differ across runs: {workers}.")
            worker_count = workers.pop()
            error = max(float(p) for _, p in metrics["maximum_absolute_error"])
            equal = all(p == "true" for _, p in metrics["bitwise_equality"])
            speedup = serial_median / parallel_median

            writer.writerow([count, "execution_time", repr(serial_median), repr(parallel_median)])
            writer.writerow([count, "speedup", 1, repr(speedup)])
            writer.writerow([count, "efficiency", 1, repr(speedup / worker_count)])
            writer.writerow([count, count_metric, 1, worker_count])
            writer.writerow([count, "array_size", size, size])
            writer.writerow([count, "maximum_absolute_error", 0, repr(error)])
            writer.writerow([count, "bitwise_equality", "true", "true" if equal else "false"])
            summary.append(
                {
                    "size": size,
                    "file": name,
                    "count": count,
                    "repetitions": len(serial_times),
                    "serial_times": " ".join(f"{t:.4f}" for t in serial_times),
                    "parallel_times": " ".join(f"{t:.4f}" for t in parallel_times),
                    "serial_median": f"{serial_median:.4f}",
                    "parallel_median": f"{parallel_median:.4f}",
                    "speedup": f"{speedup:.2f}",
                    "efficiency": f"{speedup / worker_count:.2f}",
                    "maximum_absolute_error": repr(error),
                    "bitwise_equality": "true" if equal else "false",
                }
            )
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("log", type=Path, help="log written by scripts/run_benchmarks.sh")
    parser.add_argument("output_dir", type=Path, help="directory for size_<N>/ median CSVs and summary.csv")
    args = parser.parse_args()

    try:
        runs = read_log(args.log)
        summary = []
        for (size, name), paths in sorted(runs.items()):
            summary.extend(combine(size, name, paths, args.output_dir))
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"{parser.prog}: {error}\n")

    args.output_dir.mkdir(parents=True, exist_ok=True)
    with (args.output_dir / "summary.csv").open("w", newline="") as file:
        writer = csv.DictWriter(file, fieldnames=list(summary[0]))
        writer.writeheader()
        writer.writerows(summary)

    writer = csv.DictWriter(sys.stdout, fieldnames=list(summary[0]), lineterminator="\n")
    writer.writeheader()
    writer.writerows(summary)

    mismatches = [row for row in summary if row["bitwise_equality"] != "true"]
    if mismatches:
        print(f"Warning: {len(mismatches)} configuration(s) differ from Serial.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
