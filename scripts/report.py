#!/usr/bin/env python3

import argparse
import csv
from datetime import datetime, timezone
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt


RESULTS_DIRECTORY = Path(__file__).resolve().parents[1] / "results"


def create_report_directory():
    timestamp = datetime.now(timezone.utc).strftime("%M_%H_%d_%m_%y")
    directory = RESULTS_DIRECTORY / timestamp
    run = 1
    while True:
        try:
            directory.mkdir(parents=True)
            return directory
        except FileExistsError:
            run += 1
            directory = RESULTS_DIRECTORY / f"{timestamp}_{run:02d}"


def plot_report(summary_path):
    timestamp = summary_path.stem.removeprefix("results_")
    directory = summary_path.parent

    with summary_path.open(newline="") as file:
        summary = next(csv.DictReader(file))

    with (directory / f"temperature_{timestamp}.csv").open(newline="") as file:
        temperatures = [[float(value) for value in row] for row in csv.reader(file)]

    with (directory / f"convergence_{timestamp}.csv").open(newline="") as file:
        convergence = list(csv.DictReader(file))
    iterations = [int(row["iteration"]) for row in convergence]
    differences = [float(row["maximum_difference"]) for row in convergence]

    if len(temperatures) != int(summary["rows"]) or any(
        len(row) != int(summary["columns"]) for row in temperatures
    ):
        raise ValueError("Temperature grid dimensions do not match the run summary.")
    if not iterations or len(iterations) != int(summary["iterations"]):
        raise ValueError("Convergence history does not match the run summary.")

    output_directory = create_report_directory()

    figure, axes = plt.subplots(figsize=(7, 6), layout="constrained")
    heatmap = axes.imshow(temperatures, cmap="inferno", interpolation="nearest", origin="upper")
    axes.set(title="Temperature Distribution", xlabel="Column", ylabel="Row")
    figure.colorbar(heatmap, ax=axes, label="Temperature")
    heatmap_path = output_directory / f"temperature_distribution_{timestamp}.png"
    figure.savefig(heatmap_path, dpi=180)
    plt.close(figure)

    figure, axes = plt.subplots(figsize=(8, 5), layout="constrained")
    axes.plot(iterations, differences, label="Maximum difference")
    axes.axhline(float(summary["tolerance"]), color="tab:red", linestyle="--", label="Tolerance")
    if all(value > 0 for value in differences):
        axes.set_yscale("log")
    axes.set(title="Convergence Curve", xlabel="Iterations", ylabel="Maximum Difference")
    axes.grid(alpha=0.25)
    axes.legend()
    curve_path = output_directory / f"convergence_curve_{timestamp}.png"
    figure.savefig(curve_path, dpi=180)
    plt.close(figure)

    return heatmap_path, curve_path


def main():
    parser = argparse.ArgumentParser(description="Plot the temperature and convergence of a HeatedPlate run.")
    parser.add_argument(
        "results",
        nargs="?",
        type=Path,
        help="directory containing the CSV files or a results_<timestamp>.csv file (default: latest run in results/)",
    )
    args = parser.parse_args()

    summary_path = args.results
    if summary_path is None:
        summary_path = max(Path("results").glob("results_*.csv"), default=None)
        if summary_path is None:
            summary_path = max(RESULTS_DIRECTORY.glob("results_*.csv"), default=None)
    elif summary_path.is_dir():
        directory = summary_path
        candidates = (path for path in directory.glob("results_*.csv") if path.is_file())
        summary_path = max(candidates, default=None)
        if summary_path is None:
            parser.error(f"No results_<timestamp>.csv files found in {directory}. Pass the directory containing the CSV files.")

    if summary_path is None or summary_path.suffix != ".csv" or not summary_path.stem.startswith("results_"):
        parser.error("Expected a results_<timestamp>.csv file.")

    try:
        for path in plot_report(summary_path):
            print(path)
    except (OSError, ValueError, KeyError, StopIteration) as error:
        parser.exit(1, f"Could not create the report: {error}\n")


if __name__ == "__main__":
    main()
