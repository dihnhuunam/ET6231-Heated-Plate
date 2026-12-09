#!/usr/bin/env python3

import argparse
import csv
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


def plot_metrics(runs, output_dir):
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


def main():
    parser = argparse.ArgumentParser(description="Plot HeatedPlate metrics from benchmark CSV files.")
    parser.add_argument("input", nargs="?", type=Path, help="results directory, benchmark batch directory, or CSV")
    parser.add_argument("--run", nargs=2, action="append", default=[], metavar=("PROCESSORS", "CSV"))
    parser.add_argument("--output-dir", type=Path, help="defaults to the input directory or first CSV directory")
    args = parser.parse_args()

    inputs = args.run
    input_dir = None
    if args.input is not None:
        if args.input.is_dir():
            input_dir = args.input
            csv_path = input_dir / "results.csv"
            paths = [csv_path] if csv_path.is_file() else sorted(input_dir.glob("threads_*/results.csv"))
            if not paths:
                parser.error(f"No benchmark CSV files found in {input_dir}.")
            inputs = [(None, path) for path in paths] + inputs
        else:
            input_dir = args.input.parent
            inputs = [(None, args.input), *inputs]
    if not inputs:
        parser.error("Provide a results directory, a CSV, or at least one --run.")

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

    plot_metrics(runs, args.output_dir or input_dir or Path(inputs[0][1]).parent)


if __name__ == "__main__":
    main()
