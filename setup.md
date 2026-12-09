# Set up ET6231 Heated Plate

This guide assumes Ubuntu or Debian. Run the commands from the project root.

## 1. C++17 and OpenMP

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build python3 python3-venv

g++ --version
cmake --version
ninja --version
```

The project requires CMake **3.25 or later**. If your distribution provides an older version, create the Python virtual environment in step 3 and run `python -m pip install 'cmake>=3.25,<4'` inside it. Keep the environment active while running the build commands.

With GCC from `build-essential`, CMake detects OpenMP support for C++ and adds the required compiler and linker flags. [CMake FindOpenMP](https://cmake.org/cmake/help/latest/module/FindOpenMP.html)

## 2. OpenCL

Install the OpenCL headers, ICD loader, and PoCL to run OpenCL on the CPU.

```bash
sudo apt install ocl-icd-opencl-dev pocl-opencl-icd clinfo
clinfo -l
clinfo | grep -E 'Device Name|Double-precision Floating-point support|cl_khr_fp64'
```

`clinfo -l` should list at least one device. The solver requires double-precision floating-point support (FP64) and an OpenCL kernel compiler. To use a GPU, install the GPU vendor's OpenCL driver and check the device again with `clinfo`. [CMake FindOpenCL](https://cmake.org/cmake/help/latest/module/FindOpenCL.html) · [PoCL user guide](https://pocl.sourceforge.net/docs/html/using.html)

If you already have a local OpenCL/PoCL installation prepared for this project, place it in `.opencl/` at the project root. CMake looks for the SDK under `.opencl/usr/`. When the build uses the local loader on Linux, the program looks for ICD files in `.opencl/vendors/` and uses `.opencl/cache/` for the PoCL cache. Git ignores this machine-specific directory.

## 3. Python and Matplotlib

```bash
python3 -m venv "$HOME/.venvs/et6231-heated-plate"
source "$HOME/.venvs/et6231-heated-plate/bin/activate"
python -m pip install 'matplotlib>=3.6'
python -c 'import matplotlib; print(matplotlib.__version__)'
```

In a new terminal, run the `source` command again before plotting. [Matplotlib installation guide](https://matplotlib.org/stable/install/index.html)

## 4. Build

```bash
cmake --preset debug
cmake --build --preset debug

cmake --preset release
cmake --build --preset release
```

The Debug executable is at `build/debug/ET6231HeatedPlate`. Use the Release executable at `build/release/ET6231HeatedPlate` for benchmarks.

If the program reports `OpenCL support was not built` after you install the SDK, reconfigure the preset so that CMake detects the headers and loader again.

```bash
cmake --fresh --preset debug
cmake --build --preset debug
```

For a Release build, replace `debug` with `release` in both commands. If the program reports `No OpenCL platform found`, check the runtime or driver with `clinfo -l`.

## 5. Run benchmarks and generate plots

Pass the arguments in the order `compute_type array_size thread_counts`.

```bash
./build/release/ET6231HeatedPlate serial 256 1
./build/release/ET6231HeatedPlate openmp 512 '[1,2, 4, 8]'
./build/release/ET6231HeatedPlate opencl 1024 4
./build/release/ET6231HeatedPlate --help
```

- `compute_type` selects `serial`, `openmp`, or `opencl`.
- `array_size` is the side length of the square grid and must be an integer of at least 3.
- `thread_counts` accepts one positive integer or a quoted list of distinct positive integers, such as `'[1,2, 4, 8]'`. The benchmark runs counts in the order supplied. The count specifies requested threads for OpenMP and work-items for OpenCL. Serial always uses one thread.

Each invocation writes one `results.csv` in a timestamped directory next to the executable and prints its path. The `requested_thread_count` column identifies each configuration in the file. For an OpenMP or OpenCL sweep, every configuration uses the same Serial baseline.

The CSV compares each converged grid against Serial, including the boundary cells.

- `maximum_absolute_error` is the largest absolute temperature difference across corresponding cells.
- `bitwise_equality` is `true` only when every corresponding temperature has the same binary representation.

The Serial reference column reports `0` and `true`. Solver timings exclude these comparisons.

To plot a benchmark result or connect all thread-count measurements on the same axes, pass the timestamped directory to the plotting script.

```bash
python scripts/plot_metrics.py build/release/results/YYYYMMDD_HH_MM_SS
```

The script writes `execution_time.png`, `speedup.png`, and `efficiency.png` for each grid size. For previously recorded grid-size sweeps, it also reads `size_<n>/results.csv` or `size_<n>/threads_*/results.csv` and saves the plots in the corresponding `size_<n>/` directory. Pass a single size directory, such as `size_512/`, to plot just that grid. With `--output-dir`, the script places the size directories under the specified output root. For a batch without size directories, it saves the plots directly in the batch directory by default.

When the CSV contains OpenMP or OpenCL comparisons against Serial, the script saves one `comparison.png` table with five columns. The “Thread Count” column shows the recorded OpenMP thread count or OpenCL work-item count. The table is saved in the input directory, beside the first input CSV, or in the directory specified by `--output-dir`.
