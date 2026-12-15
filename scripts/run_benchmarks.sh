#!/usr/bin/env bash
# Run the benchmark several times on several grid sizes, then combine the runs into median CSVs.
# The defaults reproduce the Release measurements in the report: grids 256, 512 and 1024, three
# repetitions, OpenCL with 32, 64 and 128 work-items, and OpenMP with 1, 2, 4, 8 and 16 threads.
set -euo pipefail

usage() {
    cat <<EOF
Usage: scripts/run_benchmarks.sh [options]

Options:
  --build-dir DIR      CMake build directory (default: build/release)
  --sizes "N ..."      grid side lengths (default: "256 512 1024")
  --repetitions R      runs per grid size (default: 3)
  --opencl COUNTS      OpenCL work-item counts (default: [32,64,128])
  --openmp COUNTS      OpenMP thread counts (default: [1,2,4,8,16])
  --pause SECONDS      idle time between runs (default: 5)
  --output-dir DIR     where to write run.log and the median CSVs
                       (default: <build-dir>/results/benchmark_<timestamp>)
  --pocl-workaround    build tools/pocl_cpu_name.cpp and preload it, for PoCL 1.8
                       on CPUs that LLVM 11 does not know (e.g. AMD Ryzen 7035)
  -h, --help           show this help
EOF
}

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

build_dir=build/release
sizes="256 512 1024"
repetitions=3
opencl_counts='[32,64,128]'
openmp_counts='[1,2,4,8,16]'
pause=5
output_dir=
pocl_workaround=false

while (($# > 0)); do
    case $1 in
    --build-dir) build_dir=$2; shift 2 ;;
    --sizes) sizes=$2; shift 2 ;;
    --repetitions) repetitions=$2; shift 2 ;;
    --opencl) opencl_counts=$2; shift 2 ;;
    --openmp) openmp_counts=$2; shift 2 ;;
    --pause) pause=$2; shift 2 ;;
    --output-dir) output_dir=$2; shift 2 ;;
    --pocl-workaround) pocl_workaround=true; shift ;;
    -h | --help) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage >&2; exit 1 ;;
    esac
done

if [[ ! -f $build_dir/CMakeCache.txt ]]; then
    echo "No CMake build in $build_dir. Run: cmake --preset release" >&2
    exit 1
fi
if ! [[ $repetitions =~ ^[1-9][0-9]*$ ]]; then
    echo "--repetitions must be a positive integer." >&2
    exit 1
fi

if ! grep -q '^CMAKE_BUILD_TYPE:STRING=Release$' "$build_dir/CMakeCache.txt"; then
    echo "Warning: $build_dir is not a Release build; timings will not match the report." >&2
fi

targets=(ET6231HeatedPlate)
if $pocl_workaround; then
    targets+=(pocl_cpu_name)
fi
cmake --build "$build_dir" --target "${targets[@]}"

program=$build_dir/ET6231HeatedPlate
preload=()
if $pocl_workaround; then
    preload=(env "LD_PRELOAD=$(realpath "$build_dir/libpocl_cpu_name.so")")
fi

output_dir=${output_dir:-$build_dir/results/benchmark_$(date +%Y%m%d_%H_%M_%S)}
mkdir -p "$output_dir"
log=$output_dir/run.log
: >"$log"

for ((rep = 1; rep <= repetitions; rep++)); do
    for size in $sizes; do
        echo "=== rep=$rep N=$size start $(date +%H:%M:%S)" | tee -a "$log"
        "${preload[@]}" "$program" '[opencl,openmp]' "$size" "$opencl_counts" "$openmp_counts" 2>&1 | tee -a "$log"
        echo "=== rep=$rep N=$size end $(date +%H:%M:%S)" | tee -a "$log"
        sleep "$pause"
    done
done

python3 scripts/median_results.py "$log" "$output_dir"
echo "Median CSVs written to $output_dir"
echo "Plot them with: python scripts/plot_metrics.py $output_dir"
