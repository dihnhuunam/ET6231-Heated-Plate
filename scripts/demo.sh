#!/usr/bin/env bash
# Short live demo for the presentation: one grid, Serial vs OpenMP vs OpenCL, in about 15-20 seconds.
# It builds everything first, so the timed part only runs the solvers. The defaults run a 512 x 512 grid,
# OpenMP with 1, 2, 4 and 8 threads, and OpenCL with 128 work-items on the CPU through PoCL, as in the report.
set -euo pipefail

usage() {
    cat <<EOF
Usage: scripts/demo.sh [options]

Options:
  --size N             grid side length (default: 512; 256 takes about 3 s, 1024 about 2 minutes)
  --openmp COUNTS      OpenMP thread counts (default: [1,2,4,8])
  --opencl COUNTS      OpenCL work-item counts (default: 128)
  --no-opencl          run Serial and OpenMP only
  --pocl-workaround    always preload tools/pocl_cpu_name.cpp (PoCL 1.8 on AMD Ryzen 7035 CPUs)
  --no-pocl-workaround never preload it
                       (default: try OpenCL on a 3 x 3 grid first, and preload it only if PoCL
                       reports an unknown target CPU)
  --no-map             skip the heat map of the plate in the terminal
  --open               open temperature.html in the browser at the end
  --plot               also save metrics.png with scripts/plot_metrics.py (needs matplotlib)
  --no-color           plain text output
  -h, --help           show this help
EOF
}

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

build_dir=build/release
size=512
openmp_counts='[1,2,4,8]'
opencl_counts=128
use_opencl=true
pocl_workaround=auto
open_page=false
plot=false
report_flags=()

while (($# > 0)); do
    case $1 in
    --size) size=$2; shift 2 ;;
    --openmp) openmp_counts=$2; shift 2 ;;
    --opencl) opencl_counts=$2; shift 2 ;;
    --no-opencl) use_opencl=false; shift ;;
    --pocl-workaround) pocl_workaround=on; shift ;;
    --no-pocl-workaround) pocl_workaround=off; shift ;;
    --no-map) report_flags+=(--no-map); shift ;;
    --open) open_page=true; shift ;;
    --plot) plot=true; shift ;;
    --no-color) report_flags+=(--no-color); shift ;;
    -h | --help) usage; exit 0 ;;
    *) echo "Unknown option: $1" >&2; usage >&2; exit 1 ;;
    esac
done

# 1. Build before the demo starts, so compilation is not part of what the audience waits for.
if [[ ! -f $build_dir/CMakeCache.txt ]]; then
    cmake --preset release >/dev/null
fi
targets=(ET6231HeatedPlate pocl_cpu_name)
cmake --build "$build_dir" --target "${targets[@]}" >/dev/null

env_prefix=()
if $use_opencl; then
    pocl_icd=/etc/OpenCL/vendors/pocl.icd
    if [[ -f $pocl_icd ]]; then
        env_prefix+=("OCL_ICD_VENDORS=$pocl_icd")
    else
        echo "Warning: $pocl_icd not found; OpenCL will use whatever device it finds." >&2
    fi
fi
preload="LD_PRELOAD=$(realpath "$build_dir/libpocl_cpu_name.so")"

# Solve a 3 x 3 grid with OpenCL and print its output. Returns the program's exit status. The program
# always creates a results directory, so remove the ones this check adds.
probe_opencl() {
    local results_root=$build_dir/results before status=0
    before=$(ls -1 "$results_root" 2>/dev/null || true)
    env "${env_prefix[@]}" "$@" "$build_dir/ET6231HeatedPlate" opencl 3 1 2>&1 || status=$?
    comm -13 <(echo "$before" | sort) <(ls -1 "$results_root" 2>/dev/null | sort) |
        while read -r name; do [[ -n $name ]] && rm -rf -- "${results_root:?}/$name"; done
    return "$status"
}

# 2. Check that OpenCL works before the demo starts. PoCL 1.8 (LLVM 11) does not know newer CPUs such as
# the Ryzen 7035 series and fails with "unknown target CPU"; preload the workaround only in that case.
if $use_opencl; then
    if [[ $pocl_workaround == on ]]; then
        env_prefix+=("$preload")
    elif [[ $pocl_workaround == auto ]]; then
        if ! probe_log=$(probe_opencl); then
            if grep -q 'unknown target CPU' <<<"$probe_log" && probe_opencl "$preload" >/dev/null; then
                echo "PoCL does not recognize this CPU: using the znver2 workaround (tools/pocl_cpu_name.cpp)."
                env_prefix+=("$preload")
            else
                echo "OpenCL does not work on this machine:" >&2
                echo "$probe_log" >&2
                echo "Run with --no-opencl to skip OpenCL." >&2
                exit 1
            fi
        fi
    fi
fi

if $use_opencl; then
    args=(--save-temperatures '[openmp,opencl]' "$size" "$openmp_counts" "$opencl_counts")
else
    args=(--save-temperatures openmp "$size" "$openmp_counts")
fi

echo
echo "════════════════════════════════════════════════════════════════════"
echo "  Heated plate: Jacobi iteration on a ${size} × ${size} grid"
echo "  Serial  →  OpenMP ${openmp_counts} threads$($use_opencl && echo "  →  OpenCL ${opencl_counts} work-items")"
echo "════════════════════════════════════════════════════════════════════"

# 3. Run the solvers. The program prints each step as it starts it.
start=$(date +%s.%N)
log=$(mktemp)
trap 'rm -f "$log"' EXIT
env "${env_prefix[@]}" "$build_dir/ET6231HeatedPlate" "${args[@]}" 2>&1 | tee "$log" | grep --line-buffered -v '^Results written to'
results_dir=$(sed -n 's/^Results written to "\(.*\)\/[^/]*"$/\1/p' "$log" | head -n 1)
if [[ -z $results_dir ]]; then
    echo "The solver did not write any results." >&2
    exit 1
fi

# 4. Save the converged temperatures as an interactive page and, with Matplotlib, an image.
python3 scripts/temperature_view.py "$results_dir" --quiet
elapsed=$(awk -v a="$start" -v b="$(date +%s.%N)" 'BEGIN { printf "%.2f", b - a }')

python3 scripts/demo_report.py "$results_dir" --elapsed "$elapsed" "${report_flags[@]}"

if $plot; then
    if python3 -c 'import matplotlib' 2>/dev/null; then
        python3 scripts/plot_metrics.py "$results_dir" >/dev/null
        echo " Plots: $results_dir/metrics.png"
    else
        echo " Skipping --plot: matplotlib is not installed." >&2
    fi
fi
echo " Temperature of every cell:"
echo "   $results_dir/temperature.csv   (one grid row per line, row 0 = top edge)"
echo "   $results_dir/temperature.html  (open in a browser, hover to read each cell)"
[[ -f $results_dir/temperature.png ]] && echo "   $results_dir/temperature.png   (image with isotherms, for slides)"
echo " Timing CSV files: $results_dir"
if $open_page; then
    xdg-open "$results_dir/temperature.html" >/dev/null 2>&1 &
fi
