#!/usr/bin/env bash
# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

# Show that the Smgeien tests catch the bug they were written for: put hgeip and hgeie
# back as they were before the GEILEN fix, and require the test of it to fail.
#
# Changes two files under spec/, and restores them. Needs the history of main.
set -euo pipefail

cd "$(dirname "$0")/../.."
fix=15ca377bf36c6d348096739d0d26ba882d259c2c
files=(spec/std/isa/csr/H/hgeie.yaml spec/std/isa/csr/H/hgeip.yaml)
log=gen/hart-results/before-fix.log

git diff --quiet HEAD -- "${files[@]}" || {
  echo "commit your changes to ${files[*]} first" >&2; exit 2
}
trap 'git checkout -q HEAD -- "${files[@]}"' EXIT
git diff "$fix" "$fix~1" -- "${files[@]}" | git apply

mkdir -p "$(dirname "$log")"
status=0
tests/hart/smgeien/run.sh 2>&1 | tee "$log" || status=$?
# A build that fails proves nothing, so look for the test's own result.
if [ "$status" -ne 0 ] && grep -q '^guest interrupt files above GEILEN are not visible' "$log" &&
  grep -qE '^test cases: .* failed' "$log"; then
  echo "as expected, the tests fail without the fix"
else
  echo "the tests did not fail as expected without the fix (exit $status)" >&2
  exit 1
fi
