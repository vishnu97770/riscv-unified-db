#!/usr/bin/env bash
# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

# Generate C++ harts with Smgeien, and check its behavior in them.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../.."
out=gen/cpp-hart/smgeien

uv run python "$here/configurations.py" "$out/configurations"
configs=()
for file in "$out"/configurations/*.yaml; do configs+=(-c "$file"); done
uv run riscv-udb generate cpp-hart "${configs[@]}" \
  --build-name smgeien -o "$out/hart"
cmake -S "$out/hart" -B "$out/build" \
  -DCMAKE_PROJECT_udb_INCLUDE="$here/smgeien.cmake" -DSMGEIEN_TEST_SOURCE="$here/test_smgeien.cpp"
cmake --build "$out/build" --parallel "${JOBS:-4}" --target test_smgeien
"$out/build/test_smgeien" "$@"
