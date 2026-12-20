#!/usr/bin/env python3
"""Print the result of scripts/demo.sh as a terminal table, with a heat map of the plate.

Usage: demo_report.py RESULTS_DIR [--no-map] [--elapsed SECONDS] [--no-color]

RESULTS_DIR is the timestamped directory written by ET6231HeatedPlate. The heat map is drawn from the
temperature.csv in it, written by --save-temperatures. Only the Python standard library is used.
"""

import argparse
import csv
import os
import sys
from pathlib import Path

from temperature_view import read_grid

BAR_WIDTH = 28


def read_csv(path, column):
    """Return {requested_count: {metric: value}} for one parallel column and the Serial column."""
    rows = {}
    with path.open(newline="") as file:
        for row in csv.DictReader(file):
            count = int(row[next(key for key in row if key.startswith("requested_"))])
            entry = rows.setdefault(count, {})
            entry[row["metric"]] = (row["serial"], row[column])
    return rows


def collect(results_dir):
    serial_time = None
    size = None
    lines = []
    for name, column, label in (("results_openmp.csv", "open_mp", "OpenMP"), ("results_opencl.csv", "open_cl", "OpenCL")):
        path = results_dir / name
        if not path.exists():
            continue
        for count, metrics in read_csv(path, column).items():
            serial_time = float(metrics["execution_time"][0])
            size = int(metrics["array_size"][0])
            workers_metric = "work_item_count" if column == "open_cl" else "thread_count"
            lines.append(
                {
                    "solver": label,
                    "workers": int(metrics[workers_metric][1]),
                    "requested": count,
                    "time": float(metrics["execution_time"][1]),
                    "speedup": float(metrics["speedup"][1]),
                    "efficiency": float(metrics["efficiency"][1]),
                    "error": float(metrics["maximum_absolute_error"][1]),
                    "equal": metrics["bitwise_equality"][1].strip().lower() == "true",
                }
            )
    if serial_time is None:
        sys.exit(f"No results_openmp.csv or results_opencl.csv in {results_dir}")
    device_file = results_dir / "opencl_device.txt"
    device = device_file.read_text().strip() if device_file.exists() else None
    return serial_time, size, lines, device


class Style:
    def __init__(self, enabled):
        self.enabled = enabled

    def __call__(self, text, code):
        return f"\033[{code}m{text}\033[0m" if self.enabled else text


def print_table(serial_time, size, lines, device, elapsed, style):
    best = max(lines, key=lambda line: line["speedup"])
    max_speedup = max(1.0, best["speedup"])

    print()
    print(style(f" RESULTS: {size} × {size} grid, ε = 0.001 ", "1;7"))
    print()
    header = f" {'Solver':<8} {'Workers':>7} {'Time':>10} {'Speedup':>8} {'Efficiency':>10}  {'vs Serial':<11}  Speedup"
    print(style(header, "1"))
    print(" " + "─" * (len(header) + BAR_WIDTH - 8))

    def row(solver, workers, time, speedup, efficiency, check, colour):
        filled = round(BAR_WIDTH * speedup / max_speedup)
        bar = style("█" * filled, colour) + "·" * (BAR_WIDTH - filled)
        print(f" {solver:<8} {workers:>7} {time:>9.3f}s {speedup:>7.2f}× {efficiency:>10}  {check:<11}  {bar}")

    row("Serial", 1, serial_time, 1.0, "1.00", "reference", "37")
    for line in lines:
        ok = line["equal"] and line["error"] == 0.0
        check = style("✔ bit-exact", "32") if ok else style(f"✘ {line['error']:.2g}", "31")
        # Pad by the visible width because the colour codes are invisible.
        check += " " * (11 - len("✔ bit-exact" if ok else f"✘ {line['error']:.2g}"))
        colour = "36" if line["solver"] == "OpenMP" else "35"
        row(line["solver"], line["workers"], line["time"], line["speedup"], f"{line['efficiency']:.2f}", check, colour)
    print()

    unit = "threads" if best["solver"] == "OpenMP" else "work-items"
    winner = style(f"{best['solver']} {best['workers']} {unit}", "1")
    factor = style("{:.1f}×".format(best["speedup"]), "1;32")
    print(f" Fastest: {winner}, {serial_time:.2f}s → {best['time']:.2f}s, {factor} faster than Serial.")
    if all(line["equal"] for line in lines):
        print(f" Every parallel run produced a grid {style('bit-for-bit identical to Serial', '1;32')} (maximum error 0).")
    else:
        print(style(" At least one parallel run differs from Serial.", "1;31"))
    if device:
        print(f" OpenCL device: {device}")
    if elapsed is not None:
        print(f" Total demo time: {elapsed:.1f}s")


def colour_for(value):
    """Map 0..100 °C to a blue → cyan → yellow → red ramp, which reads well on a dark terminal."""
    stops = [(0, (30, 60, 200)), (35, (40, 190, 230)), (60, (240, 230, 70)), (80, (245, 140, 40)), (100, (210, 30, 30))]
    value = min(100.0, max(0.0, value))
    for (v0, c0), (v1, c1) in zip(stops, stops[1:]):
        if value <= v1:
            t = (value - v0) / (v1 - v0)
            return tuple(round(a + (b - a) * t) for a, b in zip(c0, c1))
    return stops[-1][1]


def print_heat_map(grid, colour, columns=64):
    size = len(grid)
    # Average square blocks so the map is at most `columns` cells wide, two grid rows per text line.
    step = max(1, size // columns)
    cells = size // step
    sample = [
        [
            sum(grid[r][c] for r in range(i * step, (i + 1) * step) for c in range(j * step, (j + 1) * step)) / step**2
            for j in range(cells)
        ]
        for i in range(cells)
    ]

    print()
    print(f" Converged temperature on the {size} × {size} plate: top edge 0 °C, other three edges 100 °C")
    print()
    shades = " .:-=+*#%@"
    for i in range(0, cells - 1, 2):
        if colour:
            line = "".join(
                "\033[38;2;{};{};{}m\033[48;2;{};{};{}m▀".format(*colour_for(sample[i][j]), *colour_for(sample[i + 1][j]))
                for j in range(cells)
            )
            print("   " + line + "\033[0m")
        else:
            print("   " + "".join(shades[min(9, int((sample[i][j] + sample[i + 1][j]) / 2 / 10))] for j in range(cells)))
    if colour:
        legend = "".join("\033[48;2;{};{};{}m ".format(*colour_for(v * 100 / 39)) for v in range(40))
        print(f"\n   0 °C {legend}\033[0m 100 °C")
    print(f"   Temperature at the centre: {grid[size // 2][size // 2]:.2f} °C (expected ≈ 75 °C)")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("results_dir", type=Path)
    parser.add_argument("--no-map", action="store_true", help="skip the heat map")
    parser.add_argument("--elapsed", type=float, help="total demo time in seconds")
    parser.add_argument("--no-color", action="store_true", help="plain text output")
    args = parser.parse_args()

    colour = not args.no_color and sys.stdout.isatty() and os.environ.get("NO_COLOR") is None
    serial_time, size, lines, device = collect(args.results_dir)
    temperature_csv = args.results_dir / "temperature.csv"
    if not args.no_map and temperature_csv.exists():
        print_heat_map(read_grid(temperature_csv), colour)
    print_table(serial_time, size, lines, device, args.elapsed, Style(colour))
    print()


if __name__ == "__main__":
    main()
