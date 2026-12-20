#!/usr/bin/env python3
"""Turn temperature.csv into files that show the converged plate.

Usage: temperature_view.py PATH [--no-png] [--quiet]

PATH is a results directory written by `ET6231HeatedPlate --save-temperatures`, or the temperature.csv in it.
Writes next to the CSV:
  temperature.html  heat map that shows the temperature of the cell under the mouse (Python standard library)
  temperature.png   heat map with isotherms every 10 °C, for slides (only if Matplotlib is installed)
"""

import argparse
import base64
import csv
import json
import struct
import sys
from pathlib import Path

# One-hue sequential ramp, light (cold) to dark (hot), shared by the PNG and the HTML page.
RAMP = [(0.0, "#fff4eb"), (0.25, "#fbc9a4"), (0.5, "#f69a62"), (0.7, "#f47230"), (0.85, "#c9531a"), (1.0, "#6e2a07")]
T_MIN, T_MAX = 0.0, 100.0


def _rgb(hex_colour):
    return tuple(int(hex_colour[i : i + 2], 16) for i in (1, 3, 5))


def colour_for(value):
    """RGB tuple for a temperature in °C."""
    t = min(1.0, max(0.0, (value - T_MIN) / (T_MAX - T_MIN)))
    for (p0, c0), (p1, c1) in zip(RAMP, RAMP[1:]):
        if t <= p1:
            f = (t - p0) / (p1 - p0)
            return tuple(round(a + (b - a) * f) for a, b in zip(_rgb(c0), _rgb(c1)))
    return _rgb(RAMP[-1][1])


def find_csv(path):
    path = Path(path)
    csv_path = path / "temperature.csv" if path.is_dir() else path
    if not csv_path.exists():
        sys.exit(f"{csv_path} not found. Run ET6231HeatedPlate with --save-temperatures.")
    return csv_path


def read_grid(csv_path):
    with Path(csv_path).open(newline="") as file:
        return [[float(value) for value in row] for row in csv.reader(file) if row]


def bitwise_summary(results_dir):
    """Names of the parallel runs and whether all of them matched Serial bit for bit, from the results CSVs."""
    runs, all_equal = [], True
    for name, column, label, unit in (
        ("results_openmp.csv", "open_mp", "OpenMP", "threads"),
        ("results_opencl.csv", "open_cl", "OpenCL", "work-items"),
    ):
        path = results_dir / name
        if not path.exists():
            continue
        counts = []
        with path.open(newline="") as file:
            for row in csv.DictReader(file):
                if row["metric"] == "bitwise_equality":
                    all_equal &= row[column].strip().lower() == "true"
                    counts.append(row[next(key for key in row if key.startswith("requested_"))])
        runs.append(f"{label} ({', '.join(counts)} {unit})")
    return runs, all_equal


def statistics(grid):
    rows, columns = len(grid), len(grid[0])
    interior = [value for row in grid[1:-1] for value in row[1:-1]]
    asymmetry = max(
        (abs(grid[i][j] - grid[i][columns - 1 - j]) for i in range(1, rows - 1) for j in range(1, columns - 1)),
        default=0.0,
    )
    return {
        "Interior minimum": min(interior),
        "Interior maximum": max(interior),
        "Interior mean": sum(interior) / len(interior),
        "Centre": grid[rows // 2][columns // 2],
        "Largest left-right difference": asymmetry,
    }


def write_png(grid, path):
    try:
        import matplotlib

        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        from matplotlib.colors import LinearSegmentedColormap
    except ImportError:
        return False

    size = len(grid)
    cmap = LinearSegmentedColormap.from_list("plate", [(p, c) for p, c in RAMP])
    fig, ax = plt.subplots(figsize=(7.2, 6.2), dpi=150)
    image = ax.imshow(grid, cmap=cmap, vmin=T_MIN, vmax=T_MAX, origin="upper", interpolation="nearest")
    levels = list(range(10, 100, 10))
    contours = ax.contour(grid, levels=levels, colors="#2b2b2b", linewidths=0.6, alpha=0.55)
    # Label each isotherm where it crosses the vertical centre line, so the labels form one tidy column.
    centre = size // 2
    positions = []
    for level in levels:
        row = next((i for i in range(size) if grid[i][centre] >= level), None)
        if row is not None:
            positions.append((centre, row))
    ax.clabel(contours, fmt="%d °C", fontsize=7, inline=True, manual=positions)
    ax.set_title(f"Heated plate after convergence ({size} × {size} grid)", fontsize=11, pad=10)
    ax.set_xlabel("Column j")
    ax.set_ylabel("Row i")
    for side in ax.spines.values():
        side.set_visible(False)
    bar = fig.colorbar(image, ax=ax, fraction=0.046, pad=0.03)
    bar.set_label("Temperature (°C)")
    bar.outline.set_visible(False)
    fig.text(0.5, 0.01, "Top edge 0 °C, left, right and bottom edges 100 °C. Lines: isotherms every 10 °C.",
             ha="center", fontsize=8, color="#555555")
    fig.tight_layout(rect=(0, 0.03, 1, 1))
    fig.savefig(path)
    plt.close(fig)
    return True


HTML = """<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Heated plate after convergence</title>
<style>
  :root {
    --surface: #ffffff; --ink: #1f1f1f; --ink-2: #5c5c5c; --rule: #e4e4e4; --panel: #f7f7f7;
    font-family: system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
  }
  @media (prefers-color-scheme: dark) {
    :root { --surface: #191919; --ink: #ececec; --ink-2: #a8a8a8; --rule: #333333; --panel: #222222; }
  }
  body { margin: 0; background: var(--surface); color: var(--ink); }
  main { max-width: 1120px; margin: 0 auto; padding: 28px 24px 40px; }
  h1 { font-size: 1.5rem; margin: 0 0 6px; font-weight: 650; }
  .sub { color: var(--ink-2); margin: 0 0 22px; line-height: 1.5; }
  .layout { display: flex; gap: 28px; flex-wrap: wrap; align-items: flex-start; }
  .plate { position: relative; flex: 0 1 auto; }
  canvas { display: block; width: min(640px, 92vw); height: auto; aspect-ratio: 1; image-rendering: pixelated;
           cursor: crosshair; border-radius: 4px; }
  #overlay { position: absolute; inset: 0; pointer-events: none; image-rendering: auto; }
  .edge { position: absolute; font-size: 0.75rem; color: var(--ink-2); white-space: nowrap; }
  .edge.top { top: -20px; left: 50%; transform: translateX(-50%); }
  .edge.bottom { bottom: -20px; left: 50%; transform: translateX(-50%); }
  #tip { position: absolute; pointer-events: none; background: var(--ink); color: var(--surface); padding: 6px 9px;
         border-radius: 6px; font-size: 0.82rem; line-height: 1.35; white-space: nowrap; display: none;
         box-shadow: 0 2px 8px rgba(0,0,0,.18); font-variant-numeric: tabular-nums; }
  aside { flex: 1 1 300px; min-width: 280px; }
  .card { background: var(--panel); border-radius: 8px; padding: 14px 16px; margin-bottom: 16px; }
  .card h2 { font-size: 0.8rem; text-transform: uppercase; letter-spacing: .05em; color: var(--ink-2);
             margin: 0 0 10px; font-weight: 600; }
  .readout { font-size: 2rem; font-weight: 650; font-variant-numeric: tabular-nums; }
  .readout-where { color: var(--ink-2); font-size: 0.9rem; font-variant-numeric: tabular-nums; min-height: 1.3em; }
  table { width: 100%; border-collapse: collapse; font-size: 0.9rem; font-variant-numeric: tabular-nums; }
  td { padding: 5px 0; border-bottom: 1px solid var(--rule); }
  td:last-child { text-align: right; }
  tr:last-child td { border-bottom: none; }
  .scale { height: 12px; border-radius: 3px; background: linear-gradient(to right, GRADIENT); }
  .ticks { display: flex; justify-content: space-between; font-size: 0.75rem; color: var(--ink-2); margin-top: 4px; }
  label { font-size: 0.9rem; display: flex; gap: 8px; align-items: center; cursor: pointer; }
  .check { font-size: 0.9rem; line-height: 1.45; }
  .ok { color: #008a17; font-weight: 600; }
  @media (prefers-color-scheme: dark) { .ok { color: #0aac23; } }
</style>
</head>
<body>
<main>
  <h1>Heated plate after convergence</h1>
  <p class="sub" id="sub"></p>
  <div class="layout">
    <div class="plate" id="plate">
      <span class="edge top">Top edge: 0 °C</span>
      <canvas id="map" aria-label="Heat map of the plate temperature"></canvas>
      <canvas id="overlay" aria-hidden="true"></canvas>
      <span class="edge bottom">Bottom edge: 100 °C (left and right edges: 100 °C)</span>
      <div id="tip"></div>
    </div>
    <aside>
      <div class="card">
        <h2>Under the cursor</h2>
        <div class="readout" id="value">–</div>
        <div class="readout-where" id="where">Move the mouse over the plate</div>
      </div>
      <div class="card">
        <h2>Temperature scale</h2>
        <div class="scale"></div>
        <div class="ticks"><span>0 °C</span><span>25</span><span>50</span><span>75</span><span>100 °C</span></div>
        <p style="margin:12px 0 0"><label><input type="checkbox" id="iso" checked> Isotherms every 10 °C</label></p>
      </div>
      <div class="card">
        <h2>Summary</h2>
        <table id="stats"></table>
      </div>
      <div class="card check" id="check" hidden>
        <h2>Correctness</h2>
        <span id="check-text"></span>
      </div>
    </aside>
  </div>
</main>
<script>
const META = META_JSON;
const bytes = Uint8Array.from(atob(META.data), c => c.charCodeAt(0));
const T = new Float32Array(bytes.buffer);
const N = META.size;
const ramp = META.ramp;  // [[position, "#rrggbb"], ...]

document.getElementById("sub").textContent =
  `${N} × ${N} grid, Jacobi iteration until the largest change is below ε = 0.001. ` +
  `Each cell holds the temperature in °C; the full table is in temperature.csv.`;

function hex(c) { return [1, 3, 5].map(i => parseInt(c.slice(i, i + 2), 16)); }
const lut = new Uint8ClampedArray(256 * 3);
for (let k = 0; k < 256; k++) {
  const t = k / 255;
  let s = 0;
  while (s < ramp.length - 2 && t > ramp[s + 1][0]) s++;
  const [p0, c0] = ramp[s], [p1, c1] = ramp[s + 1];
  const f = (t - p0) / (p1 - p0), a = hex(c0), b = hex(c1);
  for (let ch = 0; ch < 3; ch++) lut[k * 3 + ch] = a[ch] + (b[ch] - a[ch]) * f;
}
const level = v => Math.max(0, Math.min(255, Math.round(v / 100 * 255)));

const map = document.getElementById("map");
map.width = N; map.height = N;
const ctx = map.getContext("2d");
const image = ctx.createImageData(N, N);
for (let i = 0; i < N * N; i++) {
  const k = level(T[i]) * 3;
  image.data.set([lut[k], lut[k + 1], lut[k + 2], 255], i * 4);
}
ctx.putImageData(image, 0, 0);

// Isotherms: a pixel lies on a line where its 10 °C band differs from the cell to its right or below.
const iso = document.createElement("canvas");
iso.width = N; iso.height = N;
const isoCtx = iso.getContext("2d");
const isoImage = isoCtx.createImageData(N, N);
const band = v => Math.min(9, Math.floor(v / 10));
for (let r = 1; r < N - 1; r++) {
  for (let c = 1; c < N - 1; c++) {
    const b = band(T[r * N + c]);
    if (band(T[r * N + c + 1]) !== b || band(T[(r + 1) * N + c]) !== b) {
      isoImage.data.set([30, 30, 30, 150], (r * N + c) * 4);
    }
  }
}
isoCtx.putImageData(isoImage, 0, 0);

const overlay = document.getElementById("overlay");
const octx = overlay.getContext("2d");
let hover = null;
function draw() {
  const w = map.clientWidth, dpr = window.devicePixelRatio || 1;
  overlay.width = Math.round(w * dpr); overlay.height = Math.round(w * dpr);
  overlay.style.width = w + "px"; overlay.style.height = w + "px";
  octx.setTransform(dpr, 0, 0, dpr, 0, 0);
  octx.clearRect(0, 0, w, w);
  if (document.getElementById("iso").checked) {
    octx.imageSmoothingEnabled = false;
    octx.drawImage(iso, 0, 0, w, w);
    // Label each isotherm where it crosses the vertical centre line.
    const centre = N >> 1, s = w / N;
    octx.font = "600 11px system-ui, sans-serif"; octx.textAlign = "center"; octx.textBaseline = "middle";
    for (let t = 10; t < 100; t += 10) {
      let r = 0;
      while (r < N && T[r * N + centre] < t) r++;
      if (r === N) continue;
      const label = t + " °C", y = (r + 0.5) * s, half = octx.measureText(label).width / 2 + 4;
      octx.fillStyle = "rgba(255,255,255,.85)";
      octx.beginPath(); octx.roundRect(w / 2 - half, y - 8, 2 * half, 16, 4); octx.fill();
      octx.fillStyle = "#1f1f1f"; octx.fillText(label, w / 2, y + 0.5);
    }
  }
  if (hover) {
    const s = w / N, x = (hover.c + 0.5) * s, y = (hover.r + 0.5) * s;
    octx.strokeStyle = "rgba(0,0,0,.55)"; octx.lineWidth = 1;
    octx.beginPath(); octx.moveTo(x, 0); octx.lineTo(x, w); octx.moveTo(0, y); octx.lineTo(w, y); octx.stroke();
    octx.fillStyle = "#ffffff"; octx.strokeStyle = "#1f1f1f"; octx.lineWidth = 2;
    octx.beginPath(); octx.arc(x, y, 5, 0, 2 * Math.PI); octx.fill(); octx.stroke();
  }
}
document.getElementById("iso").addEventListener("change", draw);
window.addEventListener("resize", draw);

const tip = document.getElementById("tip");
const fmt = v => v.toFixed(4) + " °C";
map.addEventListener("pointermove", e => {
  const rect = map.getBoundingClientRect();
  const c = Math.min(N - 1, Math.max(0, Math.floor((e.clientX - rect.left) / rect.width * N)));
  const r = Math.min(N - 1, Math.max(0, Math.floor((e.clientY - rect.top) / rect.height * N)));
  hover = { r, c };
  const v = T[r * N + c];
  document.getElementById("value").textContent = fmt(v);
  document.getElementById("where").textContent = `Row ${r}, column ${c}`;
  tip.innerHTML = `<b>${fmt(v)}</b><br>Row ${r}, column ${c}`;
  tip.style.display = "block";
  const px = e.clientX - rect.left, py = e.clientY - rect.top;
  tip.style.left = (px + 14 + tip.offsetWidth > rect.width ? px - tip.offsetWidth - 14 : px + 14) + "px";
  tip.style.top = (py + 14 + tip.offsetHeight > rect.height ? py - tip.offsetHeight - 14 : py + 14) + "px";
  draw();
});
map.addEventListener("pointerleave", () => {
  hover = null; tip.style.display = "none";
  document.getElementById("value").textContent = "–";
  document.getElementById("where").textContent = "Move the mouse over the plate";
  draw();
});

const stats = document.getElementById("stats");
for (const [name, value] of Object.entries(META.stats)) {
  const row = stats.insertRow();
  row.insertCell().textContent = name;
  row.insertCell().textContent = !name.startsWith("Largest") ? fmt(value)
    : value === 0 ? "0 °C (exactly symmetric)" : value.toExponential(1) + " °C";
}
if (META.runs.length) {
  document.getElementById("check").hidden = false;
  document.getElementById("check-text").innerHTML = META.allEqual
    ? `<span class="ok">✔ Bit-for-bit identical</span> grids from Serial and ${META.runs.join(", ")}. ` +
      `The map shows the Serial grid, which every parallel run reproduced exactly.`
    : `At least one parallel run differs from Serial. The map shows the Serial grid.`;
}
draw();
</script>
</body>
</html>
"""


def write_html(grid, path, runs, all_equal):
    size = len(grid)
    flat = [value for row in grid for value in row]
    meta = {
        "size": size,
        "data": base64.b64encode(struct.pack(f"<{len(flat)}f", *flat)).decode("ascii"),
        "ramp": RAMP,
        "stats": statistics(grid),
        "runs": runs,
        "allEqual": all_equal,
    }
    gradient = ", ".join(f"{colour} {position * 100:g}%" for position, colour in RAMP)
    page = HTML.replace("GRADIENT", gradient).replace("META_JSON", json.dumps(meta))
    path.write_text(page, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("path", help="results directory or temperature.csv")
    parser.add_argument("--no-png", action="store_true", help="do not write temperature.png")
    parser.add_argument("--quiet", action="store_true", help="do not print the paths of the files written")
    args = parser.parse_args()

    csv_path = find_csv(args.path)
    grid = read_grid(csv_path)
    if len(grid) < 3 or any(len(row) != len(grid) for row in grid):
        sys.exit(f"{csv_path} does not hold a square grid of at least 3 × 3.")
    runs, all_equal = bitwise_summary(csv_path.parent)

    written = [csv_path]
    html_path = csv_path.with_suffix(".html")
    write_html(grid, html_path, runs, all_equal)
    written.append(html_path)
    if not args.no_png:
        png_path = csv_path.with_suffix(".png")
        if write_png(grid, png_path):
            written.append(png_path)
        elif not args.quiet:
            print("Matplotlib is not installed: skipping temperature.png.", file=sys.stderr)
    if not args.quiet:
        for path in written:
            print(path)


if __name__ == "__main__":
    main()
