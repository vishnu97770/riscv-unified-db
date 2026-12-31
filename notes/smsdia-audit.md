<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Smsdia: what the specification asks for, and what UDB has

An audit of `Smsdia` against the RISC-V Supervisor Domains specification v0.9 (frozen),
file `modules/ROOT/pages/smsdia.adoc` of riscv/riscv-smmtt at tag `v0.9`, commit `69b7da33`.
Line numbers below are in that file. The older release named `v0.9.0`, from August 2026,
is a different text.

Lines marked "smsd" are in `smsd.adoc` of the same commit. Questions marked "smmtt" are issues in
riscv/riscv-smmtt.

**UDB does not fully support `Smsdia`.** It has the interrupt, its CSRs, its delegation and
`msdcfg.SIDN`. It does not have anything that depends on which domain `SIDN` selects.

## Coverage

**Scope** says who needs a gap closed. "Mentorship" is what UDB and the ISA Explorer need to describe the
extension. "Modelling" is what a simulator needs to run it. See [Scope](#scope).

### 1. Extension metadata

| Requirement | Lines | Status | Where |
|---|---|---|---|
| The extension and its name; v0.9, frozen, from the release | 166-171 | Done | `ext/Smsdia.yaml` |
| Needs `Smsd` | smsd 9-12, 305-316 | Done, inferred | the same |
| Does not need `Smaia` | 208-210 | Done, by not listing it | the same |

### 2. CSR definitions

| Requirement | Lines | Status | Where, or scope |
|---|---|---|---|
| `msideip` 0xF4F: 64-bit, read-only, one bit for each domain | 230-250 | Done | `csr/Smsdia/msideip.yaml` |
| `msideiph` 0xF5F, only when MXLEN is 32 | 235-237 | Done | `csr/Smsdia/msideiph.yaml` |
| `msideie` 0x74F: 64-bit, WARL | 265-288 | Done | `csr/Smsdia/msideie.yaml` |
| `msideieh` 0x75F, only when MXLEN is 32 | 270-272 | Done | `csr/Smsdia/msideieh.yaml` |
| MSDEI is bit 14 of `mip`, `mie`, `sip` and `sie`, and of `mideleg` | 292-296 | Done | the five CSRs, `interrupt_code/` |
| No delegation to VS-mode; `hideleg` bit 14 is read-only zero | 296-298 | Done, by having no such field | tested |
| `msdcfg` 0x74E, with `SIDN` in bits 5:0 | 182-194, smsd 299-334 | Done, without the fields of `Smsdqosid` | `csr/Smsd/msdcfg.yaml` |

### 3. Configuration constraints

| Requirement | Lines | Status | Where, or scope |
|---|---|---|---|
| Domains are numbered from 0, and there are at most 64 | 41-43, 190-194 | Done | `NUM_SUPERVISOR_INTERRUPT_DOMAINS` |
| `mideleg` bit 14 is writable only with `Smsdia` | 295-296 | Done | `MIDELEG_DELEGATABLE.yaml` |
| `SIDN` is WLRL: 0 to the highest domain number | 190-192 | Done; a generated hart does not trap, see below | `csr/Smsd/msdcfg.yaml` |
| `SIDN` may be read-only zero when there is one domain | 193-194 | Done: it always is | the same |
| `GEILEN` may differ between domains | 376-378 | **Not done**: UDB has one value | Modelling |

### 4. Executable semantics

| Requirement | Lines | Status | Where, or scope |
|---|---|---|---|
| `mip.MSDEIP` is 1 if `msideip & msideie` is nonzero, and read-only | 300-301 | Done | `mip.yaml` `sw_read()` |
| `sip.MSDEIP` and `sie.MSDEIE` are zero unless delegated, else aliases | 303-305 | Done | `sip.yaml`, `sie.yaml` |
| Priority: MSDEI is after MTI and before SEI | 307-312 | Done | `isa/interrupts.idl` |
| Priority: the rest of the list | 307-312 | **Partly done**, see below | General UDB gap |
| One internal `hgeip` and `hgeie` for each domain | 222-228 | **Not done**: UDB has one pair | Modelling |
| The hart computes `msideip` | 249-263 | **Not done**: it is an input | Modelling |

UDB has no code for SGEI, VSEI, VSSI and VSTI in the priority order (it is commented out), and never
reaches LCOFI when S-mode is on. Neither came with `Smsdia`.

### 5. Blocked by something UDB does not have

| Requirement | Lines | What is missing | Scope |
|---|---|---|---|
| `SIDN` selects the source of `mip.SEIP` and `hgeip` | 196-204, 208-210 | The hart's interrupt input names a mode, not a domain | Modelling |
| `SIDN` and `VGEIN` select what `stopei` and `vstopei` act on | 201-206 | The two CSRs, in review upstream (PR 2936) | Modelling |
| `SIDN` and `VGEIN` select what `siselect` and `vsiselect` reach | 109-113, 201-206 | Arrays of indirect registers (upstream issue 2525) | Modelling |
| IMSIC address layout | 51-99 | A controller model; UDB's memory-mapped registers need one fixed address | Modelling |
| APLIC `smsiaddrcfgh` fields `DXS` and `DXW` | 126-161 | The same | Modelling |

## SIDN, the state of each domain, and `msideip`

- **`SIDN` can be written and read, and selects nothing yet.** Everything in part 5, and the pair of
  `hgeip` and `hgeie`, needs a model of more than one domain. With one domain there is nothing to select.
- **`msdcfg` belongs to `Smsd`.** It exists with `Smsd` alone, and is then read-only zero (smsd 9-12,
  312-316).
- **Each domain has its own `hgeip` and `hgeie`.** Software selects a domain with `SIDN` and then writes
  `hgeie`; the pairs are not saved and restored (a maintainer, in smmtt 319 and 244). With one domain,
  UDB's one pair is enough. With more, a generated hart would share it between them.
- **A bit of `msideip` shows its own domain, selected or not** (smmtt 319). It uses `hgeie` so that
  M-mode is not told about guest interrupt files that the domain ignores (smmtt 244).
- **In a generated hart, `msideip` can disagree with SEIP**, even with one domain. The interrupt
  controller signal sets `mip.SEIP`, but nothing sets `msideip` from it. A fix needs an input for each
  domain, and must know if an APLIC or an IMSIC implements it, because the two rules differ (252-263).

## What an illegal write of `SIDN` does

The specification says only that `SIDN` is WLRL. The ISA manual (`src/priv/csrs.adoc`, "Write/Read Only
Legal Values") lets an illegal write trap, but does not require it. Without a trap the field may read as
anything that depends only on the value written and the value before.

UDB has the parameter `TRAP_ON_ILLEGAL_WLRL` for this, and `SIDN` returns `ILLEGAL_WLRL` like `mcause.CODE`
does. **The generated C++ hart ignores both.** It cuts the 67-bit marker down to the width of the field,
so an illegal write stores 0, which for `SIDN` selects domain 0, and never traps. Storing 0 is allowed
if the hart does not trap. It is wrong when `TRAP_ON_ILLEGAL_WLRL` is true. The fix is in the generator and
changes every WLRL field, so it is not part of this.

## What `Smsd` still lacks

- **`mmpt`**, which must exist whenever `Smsd` does (smsd 9-12). `Smsd` is in review upstream (PR 3035)
  without its CSRs. `msdcfg` is a file of its own, so it does not touch that definition.
- **`SSRM`, `SSMM`, `SRL` and `SML`** in `msdcfg`, which `Smsdqosid` defines (smsd 309-310). UDB
  reads them as zero, also in a configuration that has `Smsdqosid`, where that is wrong. UDB's
  `Smsdqosid` is from the older `v0.9.0` release and does not require `Smsd`.

## Scope

The mentorship is "UDB and ISA Explorer coverage for missing supervisor and machine-level extensions"
(upstream issue 2507, 2026-12-24). Its full description was not published when this was written, so the
split is a judgment: coverage means the extension, its CSRs, fields and constraints.

- **Mentorship:** `msdcfg.SIDN` and its legal values. Done in UDB; the ISA Explorer is next.
- **Modelling, later:** everything in the tables with that scope.

## Dependencies

The specification states no dependency for `Smsdia`. It does for `Smgeien` (lines 336-338).

- **Smsd, inferred, listed.** `Smsd` requires `msdcfg`, which holds `SIDN`, and calls the extensions that
  define its fields "optional supervisor domain extensions" (smsd 9-12).
- **Smaia, not listed.** Lines 208-210 have rules for a hart whose interrupt controller is an APLIC.
  In 2024 a maintainer wrote that `Smsdia` does not require implementing AIA (smmtt 37), about a draft.
- **S, inferred, not listed.** See question 6.

## Open questions about the specification

1. **SEIP of a domain that is not selected** (line 260). `mip.SEIP` also includes a bit that software
   writes. Does "the SEIP signal" of a domain include it? smmtt 246 asked something close, and shows
   no written answer.
2. **`msideip` with `Smgeien`** (lines 402-425). The exact rule is only for the domain that `SIDN`
   selects. Does the rule in lines 256-263 stay for the others? UDB's text says so.
3. **Other interrupt controllers** (lines 39, 252-263). One that is not aware of supervisor domains may
   be used, but `msideip` is defined only for an APLIC and an IMSIC.
4. **Reset values.** None is given for `SIDN`, `msideie` or `mie.MSDEIE`.
5. **`msideie` bits of domains that do not exist** (line 280). The text says only WARL.
6. **S-mode.** The interrupts are supervisor-level, but no line says that S-mode is required.

## Decisions that are not in the specification

- `NUM_SUPERVISOR_INTERRUPT_DOMAINS` is a UDB parameter. The text speaks of "N implemented"
  domains (line 41) and 64 at most (line 192), but names no parameter.
- `msideie` bits of domains that do not exist are read-only zero. The text says only WARL.
- `SIDN` is read-only zero when there is one domain. The text allows that and does not require it.
- Bits 63:32 of `msdcfg` read as zero on RV64. The text says that it is MXLEN wide, but draws 32 bits.
- The specification gives no reset values. `SIDN`, with several domains, and the enables are `UNDEFINED_LEGAL`. `msideip` and
  `mip.MSDEIP` have 0, like `hgeip`, because they show signals and hold no state.
  `mideleg.MSDEI` has 0, like the other bits of `mideleg`.

## A bug this uncovered

`sip` was computed from the stored bits of `mip`, not from what software reads there. So
`sip.SEIP` never showed the signal from the interrupt controller, and `sip.MSDEIP` would
always have been 0. All of UDB's checks pass with that bug. `sip` now uses `mip.sw_read()`.

## Tests

| What | Command |
|---|---|
| Data: identity, RV32 and RV64, delegation rule, 0, 1, 32, 33, 64 and 65 domains | `mise exec -- uv run pytest tests/python/architecture/test_smsdia.py` |
| `msdcfg`: identity, presence, `SIDN` with 1, 2, 33 and 64 domains, legal and illegal values | `mise exec -- uv run pytest tests/python/architecture/test_smsd.py` |
| Behavior, in generated C++ harts: RV32 with 33 and 64 domains, RV64 with 1 and 64, and with `Smsd` alone | `mise exec -- tests/hart/smsdia/run.sh` |

The last needs a C++ compiler, GMP and network access, and takes several minutes the first
time. CI does not run it.

## Follow-ups, in order

1. **The ISA Explorer**, which gets `msdcfg` from UDB. It already has the four CSRs and the parameter.
2. **Traps for illegal WLRL writes** in the generated hart, for every WLRL field.
3. **An internal `hgeip` and `hgeie` for each domain**, and an interrupt input for each domain.
4. **`msideip`** computed from those, and then the `Smgeien` rule for it.
5. **IMSIC and APLIC**, which need a controller model first.

Found on the way, and not part of `Smsdia`:

- `highest_priority_interrupt` never returns LCOFI when S-mode is on: that test is in an `else` after it.
- The generated hart does not look for interrupts again after a CSR write, only when the mode or
  an interrupt signal changes.
- The generated hart lets software write read-only fields (upstream issue 2981). `mip.MSDEIP` is
  written so that it is not affected.
- The generated RV32 hart does not compile when `PHYS_ADDR_WIDTH` is 34, also in upstream UDB at
  `32b2577c`. The tests use 32.
