<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Native tests of extensions

Each directory generates C++ harts with an extension, for RV32 and RV64, and tests how
its CSRs and interrupts behave in them.

```bash
mise exec -- tests/hart/smgeien/run.sh
mise exec -- tests/hart/smijt/run.sh
mise exec -- tests/hart/smsdia/run.sh "MSDEI*"   # arguments go to the Catch2 test program
```

They need a C++23 compiler, GMP and network access, and several GB of memory. `JOBS` sets
how many compilers run at once (default 4).

## Three layers

| layer | question | where | CI |
|---|---|---|---|
| Schema and metadata | Are the definitions and configurations valid? | `mise run check:data`, `check:idl`, `tests/python/architecture` | `regress.yml` |
| Native harts | Do the modeled CSRs and interrupts behave as specified? | here | `extension-harts.yml` |
| End to end | Does the data reach the ISA Explorer correctly? | the Explorer's `integration/` | the Explorer's own workflows |

A test in one layer says nothing about the next. A valid definition can still behave
wrongly, and most tests in `tests/python` never run a hart.

## What these tests prove, and what they bypass

They call the generated CSR code. They do not run a program, unless a test says so.

| what a test does | what it proves | what it bypasses |
|---|---|---|
| `write(csr)` and `read(csr)` call the CSR's `sw_write` and `sw_read` | the write mask, the legal values, and what software reads back | decoding the instruction, the privilege check, and what the hart does after a CSR write |
| `set_pending`, `set_pending_domains` set the pending bits that an interrupt controller would drive | how the hart combines them with its enables | the controller: that a real interrupt sets the right bit |
| `set_smode_ext_int` raises the hart's own external interrupt signal | the signal reaches `mip` | the controller |
| `taken_in(mode)` calls `refresh_pending_interrupts`, then `choose_interrupt` | which interrupt is taken, and in which mode | **that the hart looks for interrupts by itself** after the CSR write before it |
| `run(instruction)` and `run_next()` fetch and execute, and ask for nothing | what the hart does by itself: when it takes an interrupt, with which cause and return address | the interrupt controller |
| the Smgeien tests reset four CSRs, not the hart | those CSRs | the reset of the whole hart, which aborts with H for a reason outside Smgeien |

### Known defects these tests must not hide

Two defects of UDB's hart concern every interrupt, not only the ones of these extensions.
They are recorded here, and not fixed:

1. **The hart takes an interrupt, but does not run its handler.** `_fetch` calls
   `take_interrupt`, which sets the mode, `mcause`, `mepc` and the next PC. `_fetch` then
   reads the instruction at the old PC, and executing it overwrites the next PC. So the
   interrupted instruction runs in the handler's mode, and the jump is lost.
2. **The hart does not look for interrupts after a CSR write.** The ISA manual
   (`machine.adoc`, on `mip` and `mie`) requires it at once. The hart looks again only when
   the mode or an interrupt signal changes. Upstream knows this one (issue 3130).

`taken_in` would hide both. So two Smsdia tests run instructions and check for the right
result, with the tag `!shouldfail`. They count as passed while the defects are there, and
turn CI red once one is fixed. Another test shows the part that works: after a return to
U-mode, the hart finds the interrupt, and sets the mode, `mcause` and `mepc`.

The Smijt tests have one of their own: with `mtvec.MODE` 3, the hart does not read the
jump table. That test passes only once the hart reads the table and defect 1 is fixed.

## Does a test catch the bug it is for?

`before-fix.sh` puts `hgeip` and `hgeie` back as they were before guest interrupt files
above `GEILEN` were hidden, and requires the test of that to fail. In CI it runs when
the workflow is started by hand.

## The report

CI keeps the log, the JUnit results and a summary of each run as an artifact. The
summary counts the tests that ran on each hart, apart from skipped ones and known defects. It ends
with `unsupported.txt`: requirements that no test covers, because UDB cannot model them.
