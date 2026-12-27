#!/usr/bin/env bash
# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

# Generate C++ harts with Smsdia, and check its behavior in them.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
cd "$here/../../.."
out=gen/cpp-hart/smsdia

uv run python "$here/configurations.py" "$out/configurations"
configs=()
for file in "$out"/configurations/*.yaml; do configs+=(-c "$file"); done
uv run riscv-udb generate cpp-hart "${configs[@]}" \
  --build-name smsdia -o "$out/hart"
cmake -S "$out/hart" -B "$out/build" \
  -DCMAKE_PROJECT_udb_INCLUDE="$here/smsdia.cmake" -DSMSDIA_TEST_SOURCE="$here/test_smsdia.cpp"
cmake --build "$out/build" --parallel "${JOBS:-4}" --target test_smsdia
"$out/build/test_smsdia" "$@"
