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


def read_runs(path, fallback_count):
    configs = {}
    with path.open(newline="") as file:
        for row in csv.DictReader(file):
            requested = row.get("requested_thread_count")
            count = int(requested) if requested is not None else None
            if count is not None and count <= 0:
                raise ValueError("Requested thread count must be greater than zero.")
            rows = configs.setdefault(count, {})
            metric = row["metric"]
            if metric in rows:
                raise ValueError(f"Duplicate metric {metric!r} for requested thread count {count}.")
            rows[metric] = row
    if not configs:
        raise ValueError("No benchmark results.")
    return [read_metrics(rows, fallback_count, count) for count, rows in configs.items()]


def read_metrics(rows, fallback_count, requested_count):
    metrics = {}
    for implementation in IMPLEMENTATIONS:
        values = {}
        for metric in METRICS:
            value = (rows[metric][implementation] or "").strip()
            if value:
                values[metric] = float(value)
        if implementation != "serial":
            error = (rows.get("maximum_absolute_error", {}).get(implementation) or "").strip()
            if error:
                values["maximum_absolute_error"] = float(error)

            equality = (rows.get("bitwise_equality", {}).get(implementation) or "").strip().lower()
            if equality:
                if equality not in ("true", "false"):
                    raise ValueError(f"Invalid bitwise equality for {implementation}: {equality!r}.")
                values["bitwise_equality"] = equality == "true"
        if not values:
            continue
        recorded_count = (rows.get("thread_count", {}).get(implementation) or "").strip()
        count = int(recorded_count) if recorded_count else (1 if implementation == "serial" else fallback_count)
        if count is None:
            raise ValueError(f"Missing thread count for {implementation}. Pass --run PROCESSORS CSV for this older CSV.")
        if count <= 0:
            raise ValueError(f"Invalid thread count {count} for {implementation}.")
        values["thread_count"] = count
        key = count if implementation == "serial" or requested_count is None else requested_count
        metrics[implementation] = (key, values)
    size = (rows.get("array_size", {}).get("serial") or "").strip()
    return int(size) if size else None, metrics


def save_comparison_table(groups, output_dir):
    rows = []
    for size, (_, runs) in groups:
        grid = f"{size} × {size}" if size is not None else "Unknown"
        for implementation in ("open_mp", "open_cl"):
            for count, values in sorted(runs[implementation].items()):
                error = values.get("maximum_absolute_error")
                equality = values.get("bitwise_equality")
                if error is not None or equality is not None:
                    comparison = f"{IMPLEMENTATIONS[implementation]} vs Serial"
                    actual = values["thread_count"]
                    threads = str(actual) if actual == count else f"{actual} ({count} requested)"
                    rows.append((grid, comparison, threads, str(error) if error is not None else "—",
                                 str(equality) if equality is not None else "—"))

    if not rows:
        return

    from matplotlib.figure import Figure

    figure = Figure(figsize=(10, 0.36 * (len(rows) + 1)), facecolor="white")
    axes = figure.add_axes((0, 0, 1, 1))
    axes.set_axis_off()
    table = axes.table(
        cellText=rows,
        colLabels=("Grid Size", "Comparison", "Thread Count", "Max Absolute Error", "Bitwise Equal"),
        colWidths=(0.15, 0.25, 0.19, 0.24, 0.17),
        cellLoc="center",
        bbox=(0.03, 0.02, 0.94, 0.96),
    )
    table.auto_set_font_size(False)
    table.set_fontsize(10)
    for (row, column), cell in table.get_celld().items():
        cell.set_edgecolor("#d0d7de")
        if row == 0:
            cell.set_facecolor("#243447")
            cell.get_text().set(color="white", weight="bold")
        else:
            cell.set_facecolor("#f3f6f9" if row % 2 == 0 else "white")
            if column == 1:
                cell.get_text().set_ha("left")

    output_dir.mkdir(parents=True, exist_ok=True)
    figure.savefig(output_dir / "comparison.png", dpi=180)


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
        axes.set(title=title, xlabel="Thread / work-item count", ylabel=ylabel)
        axes.set_xticks(ticks)
        axes.set_xlim(0.5, ticks[-1] + 0.5)
        axes.set_ylim(bottom=0)
        axes.grid(alpha=0.25)
        if axes.lines:
            axes.legend()

        path = output_dir / f"{metric}.png"
        figure.savefig(path, dpi=180)
        plt.close(figure)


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
    groups = {}
    for count_text, filename in inputs:
        try:
            count = int(count_text) if count_text is not None else None
            if count is not None and count <= 0:
                raise ValueError("Processor count must be greater than zero.")
            measurements = read_runs(filename, count)
        except (OSError, ValueError, KeyError) as error:
            parser.error(f"Could not read {filename}: {error}")
        directory = grid_directory(filename)
        for size, metrics in measurements:
            if size is None and directory is not None:
                size = int(directory.name.split("_", 1)[1])
            if size not in groups:
                groups[size] = (filename, {implementation: {} for implementation in IMPLEMENTATIONS})
            _, runs = groups[size]
            for implementation, (count, values) in metrics.items():
                series = runs[implementation]
                if implementation != "serial" and count in series:
                    parser.error(f"Duplicate {implementation} measurements for {count} processors.")
                series.setdefault(count, values)

    return sorted(groups.items(), key=lambda group: group[0] or 0)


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

    groups = collect_runs(inputs, parser)
    input_dir = args.input if args.input is not None and args.input.is_dir() else inputs[0][1].parent
    save_comparison_table(groups, args.output_dir or input_dir)

    for size, (first_csv, runs) in groups:
        directory = grid_directory(first_csv)
        group_dir = args.input if args.input is not None and args.input.is_dir() else first_csv.parent
        output_dir = args.output_dir or directory or group_dir
        if size is not None and (directory is not None or len(groups) > 1):
            if args.output_dir is not None or directory is None:
                output_dir = output_dir / f"size_{size}"
        plot_metrics(runs, output_dir, size)


if __name__ == "__main__":
    main()
