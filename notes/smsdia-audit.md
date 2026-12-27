<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Smsdia: what the specification asks for, and what UDB has

An audit of `Smsdia` against the RISC-V Supervisor Domains specification v0.9 (frozen),
file `modules/ROOT/pages/smsdia.adoc` of riscv/riscv-smmtt at tag `v0.9`, commit `69b7da33`.
Line numbers below are in that file. The older release named `v0.9.0`, from August 2026,
is a different text.

Before this change UDB had only the extension's name, version, state and requirement.

## Coverage

| Requirement | Lines | Status | Where |
|---|---|---|---|
| `msideip` 0xF4F: 64-bit, read-only, one bit for each domain | 230-263 | Done | `csr/Smsdia/msideip.yaml` |
| `msideiph` 0xF5F, only when MXLEN is 32 | 235-237 | Done | `csr/Smsdia/msideiph.yaml` |
| `msideie` 0x74F: 64-bit, WARL | 265-288 | Done | `csr/Smsdia/msideie.yaml` |
| `msideieh` 0x75F, only when MXLEN is 32 | 270-272 | Done | `csr/Smsdia/msideieh.yaml` |
| MSDEI is bit 14 of `mip`, `mie`, `sip` and `sie` | 292-295 | Done | the four CSRs, `interrupt_code/` |
| `mip.MSDEIP` is 1 if `msideip & msideie` is nonzero, and read-only | 300-301 | Done | `mip.yaml` `sw_read()` |
| `mideleg` bit 14 delegates MSDEI to S-mode | 295-296 | Done | `mideleg.yaml`, `MIDELEG_DELEGATABLE.yaml` |
| `sip.MSDEIP` and `sie.MSDEIE` are zero unless delegated, else aliases | 303-305 | Done | `sip.yaml`, `sie.yaml` |
| No delegation to VS-mode; `hideleg` bit 14 is read-only zero | 296-298 | Done, by having no such field | tested |
| Priority: MEI, MSI, MTI, MSDEI, SEI, ... | 307-312 | Done | `isa/interrupts.idl` |
| `msdcfg.SIDN`: WLRL, 6 bits, 0 to the highest domain number | 182-194 | **Not done** | needs `msdcfg` |
| One internal `hgeip` and `hgeie` for each domain | 222-228 | **Not done** | needs `SIDN` |
| `SIDN` selects the source of SEIP, `hgeip`, `siselect`, `stopei`, ... | 196-210 | **Not done** | needs `SIDN` |
| The hart computes `msideip` from its interrupt controllers | 249-263 | **Not done** | described only; it is an input |
| IMSIC address layout | 51-113 | **Not done** | no controller model |
| APLIC `smsiaddrcfgh` fields DXS and DXW | 126-161 | **Not done** | see below |

## Dependencies

The specification states no dependency for `Smsdia`. It does for `Smgeien` (lines 336-338).

- **Smsd, inferred, listed.** `SIDN` is a field of `msdcfg`, and `Smsd` defines `msdcfg`.
- **Smaia, not listed.** Lines 208-210 have rules for a hart whose interrupt controller is an APLIC.
- **S, inferred, not listed.** The interrupts are supervisor-level, but the text never says so
  as a requirement. A question for the maintainers.

## Decisions that are not in the specification

- `NUM_SUPERVISOR_INTERRUPT_DOMAINS` is a UDB parameter. The text speaks of "N implemented"
  domains (line 41) and 64 at most (line 192), but names no parameter.
- `msideie` bits of domains that do not exist are read-only zero. The text says only WARL.
- The specification gives no reset values. The enables are `UNDEFINED_LEGAL`. `msideip` and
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
| Behavior, in generated C++ harts: RV32 with 33 and 64 domains, RV64 with 1 and 64 | `mise exec -- tests/hart/smsdia/run.sh` |

The second needs a C++ compiler, GMP and network access, and takes several minutes the first
time. CI does not run it.

## Left for follow-ups

1. **`msdcfg` with `SIDN`.** The register belongs to `Smsd`, and `Smsdqosid` has fields in it too, so it
   should come with `Smsd`'s own CSRs, not from here.
2. **`hgeip` and `hgeie` for each domain**, and the registers `SIDN` selects. They need item 1 and
   the AIA CSRs, some of which are in review upstream.
3. **IMSIC and APLIC.** UDB's memory-mapped register schema needs one fixed physical address, and
   these have a platform-dependent base. No register uses that schema yet.
4. **`Smgeien`** changes what `msideip` shows. Its `mgeien` CSR describes that in text only.
5. **ISA Explorer.** Its catalogue has the extension, but not these CSRs or the new parameter.

Found on the way, and not part of `Smsdia`:

- `highest_priority_interrupt` never returns LCOFI when S-mode is on: that test is in an `else` after it.
- The generated hart does not look for interrupts again after a CSR write, only when the mode or
  an interrupt signal changes.
- The generated hart lets software write read-only fields (upstream issue 2981). `mip.MSDEIP` is
  written so that it is not affected.
- The generated RV32 hart does not compile when `PHYS_ADDR_WIDTH` is 34, also in upstream UDB at
  `32b2577c`. The tests use 32.
