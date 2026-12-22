#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

cmake -S . -B debug_build -DCMAKE_BUILD_TYPE=Debug
cmake --build debug_build
ln -sfn debug_build/compile_commands.json compile_commands.json
