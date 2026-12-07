#!/usr/bin/env bash
set -euo pipefail

# Use paths relative to the project root, starting with ./.
ignore_dirs=(
    './.git'
    './build'
    './thirdparty'
    './.venv'
)

ignore_files=(
    './*.generated.*'
)

cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.."

clang_format=clang-format-22
if ! command -v "$clang_format" >/dev/null 2>&1; then
    clang_format=clang-format
fi
if ! command -v "$clang_format" >/dev/null 2>&1; then
    echo "Install clang-format 22 to use this script." >&2
    exit 1
fi

ignored_dirs=(-false)
for path in "${ignore_dirs[@]}"; do
    ignored_dirs+=(-o -path "$path")
done

ignored_files=(-false)
for path in "${ignore_files[@]}"; do
    ignored_files+=(-o -path "$path")
done

printf 'Formatting C/C++ files...\n'
find . \
    \( -type d \( "${ignored_dirs[@]}" \) -prune \) -o \
    \( -type f ! \( "${ignored_files[@]}" \) \
        \( -name '*.c' -o -name '*.cc' -o -name '*.cpp' -o -name '*.cxx' \
           -o -name '*.h' -o -name '*.hh' -o -name '*.hpp' -o -name '*.hxx' \
           -o -name '*.ipp' -o -name '*.inl' -o -name '*.tpp' \) \
        -exec bash -c '
            formatter=$1
            shift
            "$formatter" --style=file -i -- "$@" || exit $?
            printf "Formatted: %s\n" "$@"
        ' bash "$clang_format" {} + \)
printf 'Formatting complete.\n'
