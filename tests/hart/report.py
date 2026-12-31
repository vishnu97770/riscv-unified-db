# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Report which hart tests ran, as Markdown: report.py <suite> <Catch2 JUnit file>.

Exits 1 when a test failed, or when no test ran on RV32 or on RV64.
"""

import re
import sys
import xml.etree.ElementTree as ET
from collections import Counter
from pathlib import Path


def outcome(case: ET.Element) -> str:
    failed = case.find("failure") is not None or case.find("error") is not None
    # Catch2 marks a test tagged !shouldfail as skipped, and adds the failure. When such a test
    # passes there is no failure, and the test program itself exits with an error.
    if case.find("skipped") is not None:
        return "known" if failed else "skipped"
    return "failed" if failed else "passed"


def report(suite: str, results: Path, unsupported: Path) -> tuple[str, bool]:
    """The report, and whether everything that should have run ran and passed."""
    lines = [f"## {suite}", ""]
    if not results.is_file():
        return "\n".join([*lines, "**No test ran**: the harts were not built."]), False

    counts: dict[str, Counter] = {}
    for case in ET.parse(results).getroot().iter("testcase"):
        # Catch2 names a templated test "<name> - <hart>", then "/<section>".
        match = re.search(r" - (Rv(?:32|64)\w+)(?:/|$)", case.get("name", ""))
        counts.setdefault(match[1] if match else "one hart only", Counter())[outcome(case)] += 1

    lines += ["| hart | passed | failed | skipped | known defect |", "|---|---|---|---|---|"]
    lines += [
        f"| {hart} | {count['passed']} | {count['failed']} | {count['skipped']} | {count['known']} |"
        for hart, count in sorted(counts.items())
    ]
    ran = {
        xlen: sum(c["passed"] + c["failed"] for h, c in counts.items() if h.startswith(f"Rv{xlen}"))
        for xlen in (32, 64)
    }
    missing = [f"RV{xlen}" for xlen, count in ran.items() if not count]
    if missing:
        lines += ["", f"**No test ran on {' and '.join(missing)}.**"]
    lines += ["", "Not tested, because UDB has no model of it:", ""]
    lines += [f"- {line}" for line in unsupported.read_text(encoding="utf-8").splitlines() if line]
    return "\n".join(lines), not missing and not any(c["failed"] for c in counts.values())


if __name__ == "__main__":
    name, file = sys.argv[1:]
    text, good = report(name, Path(file), Path(__file__).parent / name / "unsupported.txt")
    print(text)
    sys.exit(not good)
