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

To generate plots, install Python and set up a virtual environment for Matplotlib.

```sh
sudo apt install python3 python3-venv
python3 -m venv "$HOME/.venvs/et6231-heated-plate"
source "$HOME/.venvs/et6231-heated-plate/bin/activate"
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

The arguments are the solver, the grid side length (at least 3), and the worker count. Quote bracketed lists so the shell passes them through. To use the Debug build, replace `build/release` with `build/debug`.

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

Use one Serial reference for both solvers. At each count, run OpenCL first with that many work-items, then OpenMP with that many requested threads. Both sets of measurements appear in the same CSV.

```sh
./build/release/ET6231HeatedPlate '[opencl,openmp]' 256 '[1,2,4,8]'
```

### Results

Each run prints the path to `results.csv` in a timestamped directory under `build/release/results/` or `build/debug/results/`. The CSV records time in seconds, speedup relative to Serial, and efficiency (speedup divided by the recorded worker count). It also reports the largest temperature difference from Serial and whether the final grids match bit for bit. OpenCL timing includes data transfers and starts after kernel compilation.

## Plot the results

```sh
source "$HOME/.venvs/et6231-heated-plate/bin/activate"
python scripts/plot_metrics.py build/release/results/YYYYMMDD_HH_MM_SS
```

Use the directory that contains the `results.csv` printed by the benchmark. The script saves plots for execution time, speedup, and efficiency, plus `comparison.png` when parallel results are present. It also accepts a CSV path directly. Use `--output-dir` to save the images elsewhere.

## Debug benchmark results

The plots below show three metrics for the 256×256 and 512×512 grids.

- **Execution time** shows how many seconds each solver took.
- **Speedup** shows how many times as fast a solver was as Serial on the same grid. It is calculated by dividing the Serial time by the solver's time.
- **Efficiency** shows the speedup per thread or work-item. It helps show how much speedup the solver gets from the workers it uses.

### 256×256 grid

| Execution time | Speedup | Efficiency |
| --- | --- | --- |
| ![Execution time for the 256×256 grid](images/size_256/execution_time.png) | ![Speedup for the 256×256 grid](images/size_256/speedup.png) | ![Efficiency for the 256×256 grid](images/size_256/efficiency.png) |

### 512×512 grid

| Execution time | Speedup | Efficiency |
| --- | --- | --- |
| ![Execution time for the 512×512 grid](images/size_512/execution_time.png) | ![Speedup for the 512×512 grid](images/size_512/speedup.png) | ![Efficiency for the 512×512 grid](images/size_512/efficiency.png) |
