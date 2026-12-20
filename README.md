# ET6231 Heated Plate

Jacobi solver for a square plate with fixed boundary temperatures. The benchmark runs a serial reference and compares it with the OpenMP and OpenCL implementations.

The project is currently developed on Ubuntu 22.04.

## Dependencies

Install the build tools and OpenCL packages on Ubuntu or Debian.

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build
sudo apt install pocl-opencl-icd ocl-icd-opencl-dev clinfo
clinfo -l
```

Check that `clinfo -l` lists a PoCL CPU device.

To generate plots, install Python and set up a virtual environment for Matplotlib from the repository root.

```sh
sudo apt install python3 python3-venv
python3 -m venv .venv
source .venv/bin/activate
python -m pip install 'matplotlib>=3.6'
```

## Build

The project requires CMake 3.19 or later. To use this repo's presets, use CMake 3.21 or later. For CMake 3.19 or 3.20, use the commands under “Without presets”.

### Release

```sh
cmake --preset release
cmake --build --preset release
```

Without presets, build into `build/release`.

```sh
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
```

### Debug

```sh
cmake --preset debug
cmake --build --preset debug
```

Without presets:

```sh
cmake -S . -B build/debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/debug
```

## Run a benchmark

The arguments are the solver, the grid side length (at least 3), and one count argument per solver. A count argument can be a positive integer or a bracketed list of distinct positive integers. Quote bracketed lists so the shell passes them through. To use the Debug build, replace `build/release` with `build/debug`.

### Serial

Solve a 256×256 grid on one thread.

```sh
./build/release/ET6231HeatedPlate serial 256 1
```

### OpenMP

Compute the Serial reference once, then run OpenMP with 1, 2, 4, and 8 requested threads on the same grid.

```sh
./build/release/ET6231HeatedPlate openmp 256 '[1,2,4,8]'
```

### OpenCL

Compute the Serial reference, then run OpenCL with 8 work-items.

```sh
./build/release/ET6231HeatedPlate opencl 256 8
```

### OpenCL and OpenMP

Use one Serial reference for both solvers. Pass the work-item counts for OpenCL first, then the thread counts for OpenMP. The lists can have different lengths. If you select `[openmp,opencl]`, pass the thread counts first.

```sh
./build/release/ET6231HeatedPlate '[opencl,openmp]' 256 '[32,64,128]' '[1,2,4,8]'
```

### Results

Each run prints the CSV paths in a timestamped directory under `build/release/results/` or `build/debug/results/`. OpenMP writes `results_openmp.csv`, OpenCL writes `results_opencl.csv`, and a Serial-only run writes `results.csv`. Each CSV includes the Serial measurements and records time in seconds, speedup relative to Serial, and efficiency (speedup divided by the recorded worker count). It also reports the largest temperature difference from Serial and whether the final grids match bit for bit. OpenCL timing includes data transfers and starts after kernel compilation.

## Live demo

`scripts/demo.sh` is a short version of the benchmark for a live presentation. It builds the program first, then solves one 512×512 grid with Serial, OpenMP on 1, 2, 4, and 8 threads, and OpenCL on 128 work-items. OpenCL runs on the CPU through PoCL, as in the report. The script then prints a table of time, speedup, efficiency, and the bit-for-bit check against Serial, with a heat map of the converged plate. The solvers take about 15 seconds on the Ryzen 7 7435HS and need only the Python standard library.

```sh
scripts/demo.sh
```

Before the timed part, the script solves a 3×3 grid with OpenCL. If PoCL fails with `unknown target CPU`, the script preloads the PoCL workaround described below. Pass `--pocl-workaround` or `--no-pocl-workaround` to skip this check. The demo also saves the converged temperature of every cell in its results directory:

| File | Contents |
| --- | --- |
| `temperature.csv` | One grid row per line, row 0 being the top edge, in °C with 6 decimals |
| `temperature.html` | Heat map with isotherms that shows the temperature of the cell under the mouse. It needs only a browser |
| `temperature.png` | The same heat map as an image, for slides. It is written only if Matplotlib is installed |

The CSV holds the Serial grid. Every parallel run is checked bit for bit against it. Pass `--open` to open `temperature.html` in the browser at the end. The main program writes `temperature.csv` when `--save-temperatures` comes before the solver, for example `./build/release/ET6231HeatedPlate --save-temperatures openmp 256 8`. `python3 scripts/temperature_view.py <results directory>` then makes the HTML page and the image.

Pass `--size 256` for a run of about 3 seconds, `--no-opencl` to skip OpenCL, `--plot` to also save `metrics.png` (requires Matplotlib), or `--help` for every option.

## Plot the results

```sh
source .venv/bin/activate
python scripts/plot_metrics.py build/release/results/YYYYMMDD_HH_MM_SS
```

Pass the timestamped results directory or a CSV path. For a run with both parallel solvers, the script saves `metrics.png` with OpenMP vs Serial on the top row and OpenCL vs Serial on the bottom row. The columns show execution time, speedup, and efficiency. The script also saves `execution_time.png`, `speedup.png`, and `efficiency.png` with the same two-row layout. The two rows share a Y-axis scale for each metric and have independent X-axes. When only one parallel solver is present, the script saves its three plots in that solver’s directory. Each parallel solver also has a `comparison.png` table in its directory. The OpenMP x-axis uses requested thread counts, and the OpenCL x-axis uses work-item counts. Use `--output-dir` to save the images elsewhere.

## Reproduce the report’s Release benchmarks

The report measures a Release build on grids of 256, 512, and 1024. Each grid runs 3 times, with OpenCL on 32, 64, and 128 work-items and OpenMP on 1, 2, 4, 8, and 16 threads. Each configuration reports the median of the 3 runs. `scripts/run_benchmarks.sh` runs this whole series and then combines the runs with `scripts/median_results.py`.

```sh
cmake --preset release
scripts/run_benchmarks.sh
```

The script builds the program, writes every run to `run.log`, and saves the median CSVs in `build/release/results/benchmark_YYYYMMDD_HH_MM_SS/`. That directory gets one `size_<N>/` directory per grid and a `summary.csv` with every measurement. The script exits with an error if any parallel grid differs from Serial. Plot all grids at once:

```sh
python scripts/plot_metrics.py build/release/results/benchmark_YYYYMMDD_HH_MM_SS
```

Run `scripts/run_benchmarks.sh --help` to change the grid sizes, repetitions, counts, or output directory. The full series takes about 8 minutes on an 8-core Ryzen 7 7435HS.

### PoCL on AMD Ryzen 7035 CPUs

PoCL 1.8 on Ubuntu 22.04 uses LLVM 11, which does not recognize some newer CPUs such as the Ryzen 7035 series. On those CPUs, OpenCL fails with `unknown target CPU 'generic'`. Pass `--pocl-workaround` to build `tools/pocl_cpu_name.cpp` and preload it. It tells LLVM to compile for Zen 2 (`znver2`) and does not change the project sources or the system packages.

```sh
scripts/run_benchmarks.sh --pocl-workaround
```

To use it with a single run:

```sh
cmake --build --preset release --target pocl_cpu_name
LD_PRELOAD=$PWD/build/release/libpocl_cpu_name.so ./build/release/ET6231HeatedPlate opencl 256 8
```

### Count iterations and check the solution

`tools/count_iterations.cpp` repeats the Serial loop with an iteration counter. It checks that its grid matches `HeatPlateSerial` bit for bit, and prints the interior minimum and maximum, the largest left-right asymmetry, and the temperature at (N/2, N/2), which should be close to 75°. It exits with an error if the grids differ.

```sh
cmake --build --preset release --target count_iterations
./build/release/count_iterations 500
```

With N = 500 and ε = 0.001, which are the parameters of the original OpenMP code, it reports 16955 iterations. The other grids report 10181 iterations for 256, 17103 for 512, and 18142 for 1024. Pass a second argument to save the converged grid as raw row-major doubles.

### Edge cases

The report also checks grids with more threads or work-items than interior rows. Each command writes its own results directory, and every `bitwise_equality` row should be `true`.

```sh
for n in 3 4 10; do
    ./build/release/ET6231HeatedPlate '[opencl,openmp]' "$n" '[1,4,32,128]' '[1,2,4,8,16]'
done
```

Add the `LD_PRELOAD` prefix above if your CPU needs the PoCL workaround.

## Release benchmark results

The measurements used in the report are in [`benchmarks/release_20261214/`](benchmarks/release_20261214/). They come from a Release build on an AMD Ryzen 7 7435HS with PoCL 1.8 on the same CPU. That directory holds the raw CSVs of every run, the median CSVs and plots for each grid, the correctness checks, and the iteration counts. Its README lists the machine and a speedup table.

### 256×256 grid

![OpenMP and OpenCL Release benchmark metrics for the 256×256 grid](benchmarks/release_20261214/size_256/metrics.png)

### 512×512 grid

![OpenMP and OpenCL Release benchmark metrics for the 512×512 grid](benchmarks/release_20261214/size_512/metrics.png)

### 1024×1024 grid

![OpenMP and OpenCL Release benchmark metrics for the 1024×1024 grid](benchmarks/release_20261214/size_1024/metrics.png)

## Debug benchmark results

These plots come from an earlier Debug build on a different machine. In a Debug build, the Serial and OpenMP code is not optimized, but PoCL still optimizes the OpenCL kernel, so these plots overstate the OpenCL speedup. Use a Release build to compare the solvers.

The plots below show three metrics for the 512×512 and 1024×1024 grids.

- **Execution time** shows how many seconds each solver took.
- **Speedup** shows how many times as fast a solver was as Serial on the same grid. It is calculated by dividing the Serial time by the solver's time.
- **Efficiency** shows the speedup per thread or work-item. It helps show how much speedup the solver gets from the workers it uses.

### 512×512 grid

![OpenMP and OpenCL benchmark metrics for the 512×512 grid](images/size_512/metrics.png)

### 1024×1024 grid

![OpenMP and OpenCL benchmark metrics for the 1024×1024 grid](images/size_1024/metrics.png)
