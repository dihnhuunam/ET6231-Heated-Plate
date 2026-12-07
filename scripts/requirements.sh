#!/usr/bin/env bash

# Run with: source scripts/requirements.sh
if [[ -n ${BASH_VERSION:-} && ${BASH_SOURCE[0]} == "$0" ]]; then
    printf 'Run "source scripts/requirements.sh" to activate the environment in your shell.\n' >&2
    exit 1
fi

setup_heated_plate_environment() {
    local script_dir venv_dir
    script_dir="$(cd -- "$(dirname -- "$1")" && pwd -P)" || return 1
    venv_dir="$(dirname -- "$script_dir")/.venv"

    if [[ ! -x "$venv_dir/bin/python" ]]; then
        python3 -m venv "$venv_dir" || return 1
    fi

    "$venv_dir/bin/python" -m pip install -r "$script_dir/requirements.txt" || return 1
    source "$venv_dir/bin/activate"
}

if [[ -n ${ZSH_VERSION:-} ]]; then
    setup_heated_plate_environment "${(%):-%x}"
else
    setup_heated_plate_environment "${BASH_SOURCE[0]}"
fi
