# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""The report of the native hart tests must not hide a test that failed or did not run."""

from __future__ import annotations

import runpy
from pathlib import Path

import pytest
from ruamel.yaml import YAML

ROOT = Path(__file__).parents[2]
HART = ROOT / "tests/hart"
report = runpy.run_path(str(HART / "report.py"))["report"]


def _run(tmp_path, *cases):
    results = tmp_path / "results.xml"
    body = "".join(f'<testcase name="{name}">{result}</testcase>' for name, result in cases)
    results.write_text(f"<testsuites><testsuite>{body}</testsuite></testsuites>", encoding="utf-8")
    unsupported = tmp_path / "unsupported.txt"
    unsupported.write_text("a second domain\n", encoding="utf-8")
    return report("smfoo", results, unsupported)


def test_counts_each_hart_and_lists_what_is_unsupported(tmp_path):
    text, good = _run(
        tmp_path, ("a - Rv32M1", ""), ("b - Rv32M1", "<skipped/>"), ("a - Rv64M1", ""), ("c", "")
    )
    assert good
    assert "| Rv32M1 | 1 | 0 | 1 | 0 |" in text
    assert "| Rv64M1 | 1 | 0 | 0 | 0 |" in text
    assert "| one hart only | 1 | 0 | 0 | 0 |" in text
    assert "- a second domain" in text


@pytest.mark.parametrize("result", ["<failure/>", "<error/>"])
def test_a_failed_test_is_not_good(tmp_path, result):
    text, good = _run(tmp_path, ("a - Rv32M1", result), ("a - Rv64M1", ""))
    assert not good
    assert "| Rv32M1 | 0 | 1 | 0 | 0 |" in text


def test_a_known_defect_is_counted_apart(tmp_path):
    # How Catch2 writes a test tagged !shouldfail that failed.
    known = "<skipped message='TEST_CASE tagged with !mayfail'/><failure/>"
    text, good = _run(tmp_path, ("a - Rv32M1", known), ("b - Rv32M1", ""), ("a - Rv64M1", ""))
    assert good
    assert "| Rv32M1 | 1 | 0 | 0 | 1 |" in text


def test_a_known_defect_alone_is_not_a_test_that_ran(tmp_path):
    known = "<skipped/><failure/>"
    _, good = _run(tmp_path, ("a - Rv32M1", ""), ("a - Rv64M1", known))
    assert not good


@pytest.mark.parametrize("rv64", [[], [("a - Rv64M1", "<skipped/>")]])
def test_an_xlen_without_tests_is_not_good(tmp_path, rv64):
    text, good = _run(tmp_path, ("a - Rv32M1", ""), *rv64)
    assert not good
    assert "No test ran on RV64" in text


def test_missing_results_are_not_good(tmp_path):
    text, good = report("smfoo", tmp_path / "none.xml", tmp_path / "none.txt")
    assert not good
    assert "No test ran" in text


def test_ci_runs_every_suite():
    workflow = ROOT / ".github/workflows/extension-harts.yml"
    jobs = YAML(typ="safe").load(workflow.read_text(encoding="utf-8"))["jobs"]
    suites = sorted(path.parent.name for path in HART.glob("*/run.sh"))
    assert jobs["harts"]["strategy"]["matrix"]["suite"] == suites
    assert all((HART / suite / "unsupported.txt").is_file() for suite in suites)
