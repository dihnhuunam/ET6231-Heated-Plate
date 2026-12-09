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


def read_metrics(path):
    with path.open(newline="") as file:
        rows = {row["metric"]: row for row in csv.DictReader(file)}
    metrics = {}
    for metric in METRICS:
        values = {}
        for implementation in IMPLEMENTATIONS:
            value = (rows[metric][implementation] or "").strip()
            values[implementation] = float(value) if value else None
        metrics[metric] = values
    return metrics


def plot_metrics(runs, output_dir):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    output_dir.mkdir(parents=True, exist_ok=True)
    for metric, (title, ylabel) in METRICS.items():
        figure, axes = plt.subplots(figsize=(7, 4.5), layout="constrained")
        for implementation, label in IMPLEMENTATIONS.items():
            values = [
                runs[count][metric][implementation]
                if count in runs and (implementation != "serial" or count == 1)
                else None
                for count in PROCESSOR_COUNTS
            ]
            if any(value is not None for value in values):
                axes.plot(PROCESSOR_COUNTS, values, marker="o", label=label)

        axes.set(title=title, xlabel="The number of processors", ylabel=ylabel)
        axes.set_xticks(PROCESSOR_COUNTS)
        axes.set_xlim(0.5, 8.5)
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
    parser.add_argument("input", nargs="?", type=Path, help="results directory or CSV for one processor")
    parser.add_argument("--run", nargs=2, action="append", default=[], metavar=("PROCESSORS", "CSV"))
    parser.add_argument("--output-dir", type=Path, help="defaults to the input directory or first CSV directory")
    args = parser.parse_args()

    inputs = args.run
    if args.input is not None:
        csv_path = args.input / "results.csv" if args.input.is_dir() else args.input
        inputs = [("1", csv_path), *inputs]
    if not inputs:
        parser.error("Provide a results directory, a CSV, or at least one --run.")

    runs = {}
    for count_text, filename in inputs:
        if count_text not in {str(count) for count in PROCESSOR_COUNTS}:
            parser.error(f"Invalid processor count {count_text}. Expected one of {PROCESSOR_COUNTS}.")
        count = int(count_text)
        if count in runs:
            parser.error(f"Duplicate CSV for {count} processors.")
        try:
            runs[count] = read_metrics(Path(filename))
        except (OSError, ValueError, KeyError) as error:
            parser.error(f"Could not read {filename}: {error}")

    plot_metrics(runs, args.output_dir or Path(inputs[0][1]).parent)


if __name__ == "__main__":
    main()
