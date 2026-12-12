#!/usr/bin/env python3

import argparse
import csv
import re
from pathlib import Path


IMPLEMENTATIONS = {"serial": "Serial", "open_mp": "OpenMP", "open_cl": "OpenCL"}
PARALLEL_LABELS = {"open_mp": ("openmp", "Thread Count"), "open_cl": ("opencl", "Work-item Count")}
METRICS = {
    "execution_time": ("Execution Time", "Execution Time (s)"),
    "speedup": ("Speedup", "Speedup"),
    "efficiency": ("Efficiency", "Efficiency"),
}


def read_runs(path, fallback_count):
    configs = {}
    with path.open(newline="") as file:
        for row in csv.DictReader(file):
            requested = row.get("requested_work_item_count", row.get("requested_thread_count"))
            count = int(requested) if requested is not None else None
            if count is not None and count <= 0:
                raise ValueError("Requested count must be greater than zero.")
            rows = configs.setdefault(count, {})
            metric = row["metric"]
            if metric in rows:
                raise ValueError(f"Duplicate metric {metric!r} for requested count {count}.")
            rows[metric] = row
    if not configs:
        raise ValueError("No benchmark results.")
    return [read_metrics(rows, fallback_count, count) for count, rows in configs.items()]


def read_metrics(rows, fallback_count, requested_count):
    metrics = {}
    for implementation in IMPLEMENTATIONS:
        values = {}
        for metric in METRICS:
            value = (rows[metric].get(implementation) or "").strip()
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
        count_metric = "work_item_count" if implementation == "open_cl" and "work_item_count" in rows else "thread_count"
        recorded_count = (rows.get(count_metric, {}).get(implementation) or "").strip()
        count = int(recorded_count) if recorded_count else (1 if implementation == "serial" else fallback_count)
        if count is None:
            raise ValueError(f"Missing worker count for {implementation}. Pass --run PROCESSORS CSV for this older CSV.")
        if count <= 0:
            raise ValueError(f"Invalid worker count {count} for {implementation}.")
        values["thread_count"] = count
        key = count if implementation == "serial" or requested_count is None else requested_count
        metrics[implementation] = (key, values)
    size = (rows.get("array_size", {}).get("serial") or "").strip()
    return int(size) if size else None, metrics


def save_comparison_table(groups, output_dir, implementation):
    _, count_label = PARALLEL_LABELS[implementation]
    rows = []
    for size, (_, runs) in groups:
        grid = f"{size} × {size}" if size is not None else "Unknown"
        for count, values in sorted(runs[implementation].items()):
            error = values.get("maximum_absolute_error")
            equality = values.get("bitwise_equality")
            if error is not None or equality is not None:
                comparison = f"{IMPLEMENTATIONS[implementation]} vs Serial"
                actual = values["thread_count"]
                workers = str(actual) if actual == count else f"{actual} ({count} requested)"
                rows.append((grid, comparison, workers, str(error) if error is not None else "—",
                             str(equality) if equality is not None else "—"))

    if not rows:
        return

    from matplotlib.figure import Figure

    figure = Figure(figsize=(10, 0.36 * (len(rows) + 1)), facecolor="white")
    axes = figure.add_axes((0, 0, 1, 1))
    axes.set_axis_off()
    table = axes.table(
        cellText=rows,
        colLabels=("Grid Size", "Comparison", count_label, "Max Absolute Error", "Bitwise Equal"),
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


def plot_metric(axes, runs, implementation, metric):
    title, ylabel = METRICS[metric]
    count_label = PARALLEL_LABELS.get(implementation, (None, "Thread Count"))[1]
    series = runs[implementation]
    ticks = sorted(series)
    points = [(count, series[count][metric]) for count in ticks if metric in series[count]]
    if points:
        counts, values = zip(*points)
        color = {"open_mp": "tab:blue", "open_cl": "tab:orange", "serial": "gray"}[implementation]
        axes.plot(counts, values, marker="o", color=color, label=IMPLEMENTATIONS[implementation])
    if implementation != "serial":
        reference_points = [
            (count, series[count]["serial"][metric])
            for count in ticks
            if metric in series[count]["serial"]
        ]
        if reference_points:
            counts, values = zip(*reference_points)
            axes.plot(counts, values, marker=".", linestyle="--", color="gray", label="Serial")

    axes.set(title=title, xlabel=count_label, ylabel=ylabel)
    axes.set_xticks(ticks)
    if len(ticks) == 1:
        axes.set_xlim(ticks[0] - 0.5, ticks[0] + 0.5)
    axes.grid(alpha=0.25)
    if axes.lines:
        axes.legend()


def plot_metrics(runs, output_dir, grid_size=None):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    implementations = [implementation for implementation in PARALLEL_LABELS if runs[implementation]]
    size_label = f" ({grid_size} × {grid_size})" if grid_size is not None else ""
    output_dir.mkdir(parents=True, exist_ok=True)

    if len(implementations) == 2:
        figure, axes = plt.subplots(2, len(METRICS), sharey="col", figsize=(15, 8), layout="constrained")
        figure.suptitle(f"Benchmark{size_label}")
        for row, implementation in zip(axes, implementations):
            for panel, metric in zip(row, METRICS):
                plot_metric(panel, runs, implementation, metric)
                panel.set_title(f"{IMPLEMENTATIONS[implementation]} vs Serial · {METRICS[metric][0]}")
        for panel in axes[-1]:
            panel.set_ylim(bottom=0)
        figure.savefig(output_dir / "metrics.png", dpi=180)
        plt.close(figure)

        for metric, (title, _) in METRICS.items():
            figure, axes = plt.subplots(2, 1, sharey=True, figsize=(7, 8), layout="constrained")
            figure.suptitle(f"{title}{size_label}")
            for panel, implementation in zip(axes, implementations):
                plot_metric(panel, runs, implementation, metric)
                panel.set_title(f"{IMPLEMENTATIONS[implementation]} vs Serial")
            axes[-1].set_ylim(bottom=0)
            figure.savefig(output_dir / f"{metric}.png", dpi=180)
            plt.close(figure)
        return

    implementation = implementations[0] if implementations else "serial"
    if implementations:
        output_dir = output_dir / PARALLEL_LABELS[implementation][0]
        output_dir.mkdir(parents=True, exist_ok=True)
    for metric in METRICS:
        figure, axes = plt.subplots(figsize=(7, 4.5), layout="constrained")
        plot_metric(axes, runs, implementation, metric)
        axes.set_title(f"{METRICS[metric][0]}{size_label}")
        axes.set_ylim(bottom=0)
        figure.savefig(output_dir / f"{metric}.png", dpi=180)
        plt.close(figure)


def benchmark_csvs(directory):
    paths = [directory / name for name in ("results_openmp.csv", "results_opencl.csv", "results.csv")]
    return [path for path in paths if path.is_file()] or sorted(directory.glob("threads_*/results.csv"))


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
                if implementation != "serial":
                    if count in series:
                        parser.error(f"Duplicate {IMPLEMENTATIONS[implementation]} measurements for count {count}.")
                    values["serial"] = metrics.get("serial", (1, {}))[1]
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
    for implementation, (folder, _) in PARALLEL_LABELS.items():
        save_comparison_table(groups, (args.output_dir or input_dir) / folder, implementation)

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
