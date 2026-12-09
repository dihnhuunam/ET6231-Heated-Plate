#!/usr/bin/env python3

import argparse
import csv
import re
from pathlib import Path


PROCESSOR_COUNTS = (1, 2, 4, 6, 8)
IMPLEMENTATIONS = {"serial": "Serial", "open_mp": "OpenMP", "open_cl": "OpenCL"}
METRICS = {
    "execution_time": ("Execution Time", "Execution Time (s)"),
    "speedup": ("Speedup", "Speedup"),
    "efficiency": ("Efficiency", "Efficiency"),
}


def read_metrics(path, fallback_count):
    with path.open(newline="") as file:
        rows = {row["metric"]: row for row in csv.DictReader(file)}
    metrics = {}
    for implementation in IMPLEMENTATIONS:
        values = {}
        for metric in METRICS:
            value = (rows[metric][implementation] or "").strip()
            if value:
                values[metric] = float(value)
        if not values:
            continue
        recorded_count = (rows.get("thread_count", {}).get(implementation) or "").strip()
        count = int(recorded_count) if recorded_count else (1 if implementation == "serial" else fallback_count)
        if count is None:
            raise ValueError(f"Missing thread count for {implementation}. Pass --run PROCESSORS CSV for this older CSV.")
        if count <= 0:
            raise ValueError(f"Invalid thread count {count} for {implementation}.")
        metrics[implementation] = (count, values)
    return metrics


def plot_metrics(runs, output_dir, grid_size=None):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    output_dir.mkdir(parents=True, exist_ok=True)
    ticks = sorted(set(PROCESSOR_COUNTS) | {count for series in runs.values() for count in series})
    for metric, (title, ylabel) in METRICS.items():
        figure, axes = plt.subplots(figsize=(7, 4.5), layout="constrained")
        for implementation, label in IMPLEMENTATIONS.items():
            points = sorted((count, values[metric]) for count, values in runs[implementation].items() if metric in values)
            if points:
                counts, values = zip(*points)
                axes.plot(counts, values, marker="o", label=label)

        if grid_size is not None:
            title = f"{title} ({grid_size} × {grid_size})"
        axes.set(title=title, xlabel="The number of processors", ylabel=ylabel)
        axes.set_xticks(ticks)
        axes.set_xlim(0.5, ticks[-1] + 0.5)
        axes.set_ylim(bottom=0)
        axes.grid(alpha=0.25)
        if axes.lines:
            axes.legend()

        path = output_dir / f"{metric}.png"
        figure.savefig(path, dpi=180)
        plt.close(figure)
        print(path)


def benchmark_csvs(directory):
    csv_path = directory / "results.csv"
    if csv_path.is_file():
        return [csv_path]
    return sorted(directory.glob("threads_*/results.csv"))


def grid_directory(csv_path):
    # A benchmark CSV can sit directly under size_<n> or inside a thread-count directory.
    directory = csv_path.parent
    if directory.name.startswith("threads_"):
        directory = directory.parent
    if re.fullmatch(r"size_[0-9]+", directory.name):
        return directory
    return None


def collect_runs(inputs, parser):
    runs = {implementation: {} for implementation in IMPLEMENTATIONS}
    for count_text, filename in inputs:
        try:
            count = int(count_text) if count_text is not None else None
            if count is not None and count <= 0:
                raise ValueError("Processor count must be greater than zero.")
            metrics = read_metrics(Path(filename), count)
        except (OSError, ValueError, KeyError) as error:
            parser.error(f"Could not read {filename}: {error}")
        for implementation, (count, values) in metrics.items():
            series = runs[implementation]
            if implementation != "serial" and count in series:
                parser.error(f"Duplicate {implementation} measurements for {count} processors.")
            series.setdefault(count, values)

    return runs


def main():
    parser = argparse.ArgumentParser(description="Plot HeatedPlate metrics from benchmark CSV files.")
    parser.add_argument("input", nargs="?", type=Path, help="benchmark batch directory, size directory, or CSV")
    parser.add_argument("--run", nargs=2, action="append", default=[], metavar=("PROCESSORS", "CSV"))
    parser.add_argument("--output-dir", type=Path, help="root directory for generated plots")
    args = parser.parse_args()

    inputs = [(count, Path(path)) for count, path in args.run]
    if args.input is not None:
        if args.input.is_dir():
            paths = benchmark_csvs(args.input)
            for directory in args.input.glob("size_*"):
                if directory.is_dir() and re.fullmatch(r"size_[0-9]+", directory.name):
                    paths.extend(benchmark_csvs(directory))
            if not paths:
                parser.error(f"No benchmark CSV files found in {args.input}.")
        else:
            paths = [args.input]
        inputs = [(None, path) for path in paths] + inputs
    if not inputs:
        parser.error("Provide a results directory, a CSV, or at least one --run.")

    groups = {}
    for count, path in inputs:
        directory = grid_directory(path)
        size = int(directory.name.split("_", 1)[1]) if directory is not None else None
        groups.setdefault(size, []).append((count, path))

    for size in sorted(groups, key=lambda size: size if size is not None else 0):
        group = groups[size]
        first_csv = group[0][1]
        if size is not None:
            output_dir = args.output_dir / f"size_{size}" if args.output_dir else grid_directory(first_csv)
        else:
            output_dir = args.output_dir or first_csv.parent
            if args.output_dir is None and args.input is not None and args.input.is_dir():
                output_dir = args.input
        plot_metrics(collect_runs(group, parser), output_dir, size)


if __name__ == "__main__":
    main()
