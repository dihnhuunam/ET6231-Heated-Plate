# Release benchmark results (2026-12-14)

These are the measurements used in the report. They were taken on 2026-12-14 with a Release build, following the procedure that `scripts/run_benchmarks.sh` automates: grids of 256, 512, and 1024, 3 runs per grid, OpenCL on 32, 64, and 128 work-items, and OpenMP on 1, 2, 4, 8, and 16 threads. Each configuration reports the median of its 3 runs.

| Item | Value |
| --- | --- |
| CPU | AMD Ryzen 7 7435HS (8 cores, 16 threads, 16 MiB L3) |
| RAM | 15 GiB |
| OS | Ubuntu 22.04.5 LTS |
| Compiler | GCC 11.4.0, `release` preset (`-O3`) |
| OpenCL device | PoCL 1.8 on the same CPU, with the `tools/pocl_cpu_name.cpp` workaround (`znver2`) |

## Contents

| Path | Contents |
| --- | --- |
| `run.log` | Program output of all 9 runs (3 repetitions × 3 grids) |
| `raw/<timestamp>/` | CSVs written by each run |
| `size_<N>/results_openmp.csv`, `size_<N>/results_opencl.csv` | Medians of the 3 runs, in the program's CSV format |
| `size_<N>/*.png` | `metrics.png`, `execution_time.png`, `speedup.png`, and `efficiency.png` from `scripts/plot_metrics.py` |
| `openmp/comparison.png`, `opencl/comparison.png` | Comparison tables from `scripts/plot_metrics.py` |
| `summary.csv` | Every measurement, its median, speedup, and efficiency |
| `verification/size_512/`, `verification/size_1024/` | Correctness check of the 16 main configurations |
| `verification/edge_cases/size_<N>/` | Grids of 3, 4, and 10, with more threads or work-items than interior rows |
| `verification/iterations.txt` | Output of `tools/count_iterations.cpp` for each grid |

Every `bitwise_equality` row in these CSVs is `true`, and every maximum absolute error is 0.

## Speedup over Serial

| Solver | Workers | 256 | 512 | 1024 |
| --- | ---: | ---: | ---: | ---: |
| Serial time (s) | 1 | 0.560 | 4.00 | 30.86 |
| OpenMP | 1 | 0.95 | 1.07 | 1.28 |
| OpenMP | 2 | 1.82 | 2.04 | 2.10 |
| OpenMP | 4 | 3.72 | 3.98 | 3.20 |
| OpenMP | 8 | 6.61 | 7.28 | 3.99 |
| OpenMP | 16 | 5.32 | 7.16 | 3.79 |
| OpenCL | 32 | 0.94 | 2.07 | 3.82 |
| OpenCL | 64 | 0.98 | 2.16 | 4.00 |
| OpenCL | 128 | 0.91 | 2.21 | 4.17 |

## Regenerate the medians and plots

Run these from the repository root. The paths in `run.log` are relative to it.

```sh
python scripts/median_results.py benchmarks/release_20261214/run.log benchmarks/release_20261214
python scripts/plot_metrics.py benchmarks/release_20261214
```

The first command rewrites the `size_<N>/` CSVs and `summary.csv` with the same values.
