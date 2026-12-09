# ET6231 Heated Plate

Jacobi solver for a square plate with fixed boundary temperatures. The benchmark runs a serial reference and compares it with the OpenMP and OpenCL implementations.

## Build on Ubuntu or Debian

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build
sudo apt install pocl-opencl-icd ocl-icd-opencl-dev clinfo
clinfo -l
```

Check that `clinfo -l` lists a PoCL CPU device.

```sh
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
```

For a debug build, use `build/debug` as the build directory and set `-DCMAKE_BUILD_TYPE=Debug`.

## Run a benchmark

```sh
./build/release/ET6231HeatedPlate '[opencl,openmp]' 256 '[1,2,4,8]'
```

The arguments are the solver, the grid side length (at least 3), and the worker count. Use `serial`, `openmp`, or `opencl` for a single solver. Quote bracketed lists so the shell passes them through. The order of the solver list controls which solver runs first at each count.

The example computes the serial reference once, then runs both parallel solvers at each count on a 256×256 grid. A count is the number of requested OpenMP threads or OpenCL work-items. Serial always uses one thread.

Each run prints the path to a timestamped `results.csv` under `build/release/results/`. The CSV records time in seconds, speedup relative to Serial, and efficiency (speedup divided by the recorded worker count). It also reports the largest temperature difference from Serial and whether the final grids match bit for bit. OpenCL timing includes data tranVsfers and starts after kernel compilation.

## Plot the results

```sh
sudo apt install python3 python3-venv
python3 -m venv "$HOME/.venvs/et6231-heated-plate"
source "$HOME/.venvs/et6231-heated-plate/bin/activate"
python -m pip install 'matplotlib>=3.6'
python scripts/plot_metrics.py build/release/results/YYYYMMDD_HH_MM_SS
```

Replace the timestamp with the directory printed by the benchmark. The script saves plots for execution time, speedup, and efficiency, plus `comparison.png` when parallel results are present. It also accepts a CSV path directly. Use `--output-dir` to save the images elsewhere.
