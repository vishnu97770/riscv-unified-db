<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Roadblocks for Smsd, Smsdia, Smgeien and Smijt

What stood or stands in the way of these four extensions in UDB and the ISA Explorer, as of
2026-12-31. All work named here is in two forks, vishnu97770/riscv-unified-db (**U**) and
vishnu97770/riscv-isa-explorer (**E**). "Upstream" numbers belong to the official repositories,
and others are working on them.

- Supervisor Domains is v0.9, riscv/riscv-smmtt at `69b7da33`; line numbers are in `smsdia.adoc`.
- ACLIC is v0.21, riscv/riscv-fast-interrupt, `src/aclic.adoc`.

**Status:** _resolved_ means fixed and tested in the forks. _Open_ means that it is not done.

## 1. Smsdia needs Smsd

| | |
|---|---|
| Specification | `smsd.adoc` 299-334 defines `msdcfg`; `smsdia.adoc` 182-194 puts `SIDN` in it. The dependency is our reading, not a sentence in the text |
| Expected | UDB loads Smsdia and Smgeien |
| Observed | `Error: no version catalog for extension 'Smsd'` when Smsd is missing |
| Commit | U `6de1ba31` adds Smsd. Its author is Tuhin Mondal, from upstream PR 3035 |
| Evidence | The step `missing-smsd-is-refused` in E `integration/reproduce.sh` |
| Status | Resolved in the forks. **Upstream PR 3035 is still open**, and official UDB cannot take Smsdia before it |
| Mentorship | Depends on that review. Nothing to redo |

## 2. `msdcfg.SIDN`

| | |
|---|---|
| Specification | 182-194: `SIDN` is WLRL, from 0 to the highest domain number |
| Expected | Legal values are stored. An illegal one may trap; if it does not, the value read depends only on the value written and the one before (ISA manual, `csrs.adoc`, WLRL) |
| Observed | UDB had no `msdcfg`. The hart then accepted an illegal write as if it were legal |
| Commit | U `06bb6fab` (PR 14) adds it; U `c493fc4b` (PR 15) raises the exception |
| Evidence | `tests/hart/smsdia` with 1, 33 and 64 domains; the hart's own `test_wlrl.cpp` |
| Status | The field is resolved. **Open: `SIDN` selects nothing.** UDB has the state of one domain |
| Mentorship | The state of each domain, and what `SIDN` selects |

## 3. Data that named the wrong source

| | |
|---|---|
| Specification | None. The Explorer links each fact to the file it came from |
| Expected | The link opens a file with that data |
| Observed | Data from the UDB fork was credited to official UDB, at a commit that lacks it |
| Commit | E `b29a5f2` (PR 8), E `945185d` (PR 23) |
| Evidence | E `tests/source-provenance.test.mjs` |
| Status | Resolved |
| Mentorship | None. Once the extensions are in official UDB, the links follow by a sync |

## 4. CSRs that exist only on RV32

| | |
|---|---|
| Specification | `msideiph` and `msideieh` exist only when MXLEN is 32 |
| Expected | The Explorer shows no RV64 layout for them |
| Observed | 119 registers, such as `pmpcfg1`, had one |
| Commit | E `73d15fb` (PR 12), replaced by upstream PR 895 in E PR 27 |
| Evidence | E `tests/csr-layout.test.mjs`, `tests/render-views.test.mjs` |
| Status | Resolved upstream. E PR 27 brings that version in and waits for a decision |
| Mentorship | None |

## 5. Interrupts with Smgeien

| | |
|---|---|
| Specification | 336-439; H extension, `hypervisor.adoc`, on `hip` |
| Expected | A pending guest interrupt file that `mgeien` opens reaches `hgeip`, `hip` and `msideip`, and can be taken |
| Observed | `hgeip`, `hgeie`, `hip.SGEIP` and `hip.VSEIP` follow it for one domain. `mip` does not, so the interrupt is never taken. `msideip` is text only |
| Commit | U `8285bd18` (PR 9), U `15ca377b` (PR 12), and U PR 18 (`hip.VSEIP`) |
| Evidence | The requirement matrix in [smgeien-audit.md](smgeien-audit.md); `tests/hart/smgeien` |
| Status | **Open.** Bit 9 of `mvien` waits for upstream PR 3086, `vstopei` for upstream PR 2936. Neither is copied here |
| Mentorship | `mvien`, `msideip` from `mgeien.A`, more than one domain, Ssgeien |

## 6. Interrupts in the generated hart

| | |
|---|---|
| Specification | ISA manual, `machine.adoc`, on `mip` and `mie`: interrupts are evaluated immediately after an xRET or a write to a CSR they depend on. `mtvec`: an interrupt jumps to the handler |
| Expected | After such a write, a pending interrupt is taken and its handler runs |
| Observed | The hart does not look again after a CSR write. When it takes an interrupt, it sets `mcause` and `mepc`, then runs the interrupted instruction and loses the jump |
| Commit | Recorded, not fixed, by U `f044b6df` (PR 16) |
| Evidence | Two tests in `tests/hart/smsdia` that are expected to fail |
| Status | **Open.** It concerns every interrupt. Upstream issue 3130 covers part of the first; no report of the second was found on 2026-12-31. Upstream PR 3103 changes the same functions |
| Mentorship | Needed before any of the four can be shown end to end in a hart |

## 7. Smijt was not tested in a hart

| | |
|---|---|
| Specification | "Support for interrupt jump table (Smijt, Ssijt)" |
| Expected | `mijt` and mode 3 of `mtvec` behave as written, and an interrupt jumps through the table |
| Observed | The notes said that values "match the spec", but no test showed it. An illegal write made a read-only `mijt.SHAMT` undefined. The hart does not read the table |
| Commit | U `969ddb61` (PR 6) and U `d2cba2be` (PR 10) add it; U PR 17 tests it and fixes `SHAMT` |
| Evidence | `tests/hart/smijt`; the table test is expected to fail |
| Status | The CSRs are resolved. **Open: the jump.** Bit 53 of `mstateen0` belongs with `sijt`, and is not a dependency of Smijt |
| Mentorship | The jump in IDL, Ssijt. Upstream PR 2777 is an earlier draft that has `sijt`, Smehv and Ssehv |

## 8. Extensions that change or leave after import

| | |
|---|---|
| Specification | None |
| Expected | A sync notices when UDB drops, renames or breaks an approved extension, and never leaves half the files changed |
| Observed | Approved extensions were checked only when they were first added. A killed sync left `src/` changed |
| Commit | E `8e336d2` (PR 4), E `d8a8246` (PR 22), E `465c681` (PR 25), E `abe0983` (PR 26) |
| Evidence | E `tests/udb-lifecycle.test.mjs`, `tests/staged-syncs.test.mjs`; `integration/demo-target-extensions.mjs` imports the four from nothing in CI |
| Status | Resolved |
| Mentorship | The same pipeline can take the next extensions |

## 9. The history workflow needed AWS

| | |
|---|---|
| Specification | None |
| Expected | A fork without AWS credentials can still collect the upstream history |
| Observed | The weekly run failed at the AWS sign-in |
| Commit | E `71a82e0` (PR 24) |
| Evidence | E Actions run 52909164172, started by hand after the merge |
| Status | Resolved: the run succeeded without AWS, without the AI summaries, and opened E PR 28 with new data |
| Mentorship | None. The official repository's run is unchanged |
