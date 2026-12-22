#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"

cmake -S . -B release_build -DCMAKE_BUILD_TYPE=Release
cmake --build release_build
ln -sfn release_build/compile_commands.json compile_commands.json
