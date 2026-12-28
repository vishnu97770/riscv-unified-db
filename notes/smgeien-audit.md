<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Smgeien: what the specification asks for, and what UDB has

An audit of `Smgeien` against the RISC-V Supervisor Domains specification v0.9 (frozen),
file `modules/ROOT/pages/smsdia.adoc` of riscv/riscv-smmtt at tag `v0.9`, commit `69b7da33`.
Line numbers below are in that file.

**UDB does not fully support `Smgeien`.** It has the `mgeien` register and the effect of `mgeien`
on `hgeip` and `hgeie`, for one supervisor interrupt domain. The rest is listed below.

## Coverage

| Requirement | Lines | Status | Where |
|---|---|---|---|
| Depends on `Smsdia`, `Smaia` and `H` | 336-338 | Done | `ext/Smgeien.yaml` |
| `mgeien` 0x74D: MXLEN bits, `A` is bit 0, `GIF` is the rest | 341-365 | Done | `csr/Smgeien/mgeien.yaml` |
| Bits `MGEILEN:1` writable, the others read-only zero | 376-379 | Done | the same |
| `MGEILEN` is the largest `GEILEN` of all domains | 376-378 | Done, as far as UDB knows `GEILEN` | `param/MGEILEN.yaml` |
| `hgeip` shows only the files enabled in `mgeien` | 387-389 | Done for one domain | `csr/H/hgeip.yaml` |
| `hgeie` reads and writes only those files | 391-393 | Done for one domain | `csr/H/hgeie.yaml` |
| `msideip` depends on `mgeien.A` and `mgeien.GIF` | 402-425 | **Text only** | `msideip.yaml`, `mgeien.yaml` |
| Bit 9 of `mvien` must be writable | 339 | **Not done** | UDB has no `mvien` |
| `vsiselect`, `vsireg` and `vstopei` depend on `mgeien` | 395-400 | **Not done** | see below |
| `msdcfg.SIDN` selects the domain `mgeien` applies to | 373-374 | **Not done** | UDB has no `msdcfg` |
| `Ssgeien`: guest interrupts may have gaps in `hgeip` and `hgeie` | 381-383, 427-439 | **Not done** | not in UDB |

## Parameters

- **`MGEILEN` is needed.** UDB has one `GEILEN`, `NUM_EXTERNAL_GUEST_INTERRUPTS`. With more than one
  domain, the largest `GEILEN` cannot be worked out from it.
- **Its rules.** A maximum is never below one of its values, and with one domain it is that value. UDB
  used to accept `MGEILEN` 0 with `GEILEN` 5. It is at most 31 when MXLEN is 32, because `GIF` has 31 bits.
- **No other parameter is needed** for what is here. `mvien` will need one, for its writable bits.

## Decisions that are not in the specification

- It gives no reset value for `mgeien`, so `A` and the writable bits of `GIF` are `UNDEFINED_LEGAL`.
- A write to `hgeie` keeps the enables that `mgeien` hides. The text says that the visible bits are
  aliases of an internal register, and that the others are read-only zero, so a write cannot reach them.
- `hip.SGEIP` uses the visible `hgeip` and `hgeie`. The H extension defines it from those two CSRs.
- UDB's one stored `hgeip` and `hgeie` stand for the internal pair of the current domain.

## Unclear in the specification

Lines 414-425 say when `msideip` bit _i_ is 1 if _i_ is the domain that `SIDN` selects. They do not
say what it is for the other domains. UDB's text keeps the `Smsdia` rule for those.

## Tests

| What | Command |
|---|---|
| `mgeien` fields; `MGEILEN` 0, 1, 31, 63 and values that are too large; `GEILEN`; each dependency | `mise exec -- uv run pytest tests/python/architecture/test_smgeien.py` |
| Write mask, `hgeip`, `hgeie` and SGEIP, in generated C++ harts with `MGEILEN` 1 and 31 (RV32), 0 and 63 (RV64) | `mise exec -- tests/hart/smgeien/run.sh` |

The hart tests reset only the registers they use. A generated hart with H cannot do a full reset when
SXLEN has one value: `hgatp` reads a parameter that exists only for the other width (upstream issue 2934).

`hgeie` has no defined reset value. In the generated C++, `$bits(CSR[...])` threw when a bit was undefined,
so the first write to `hgeie` after reset would have stopped the hart. It now keeps undefined bits undefined,
as reading a single field already did.

`hvip` has no defined reset value either, and `hip` compares its bits. A generated hart therefore stops if
software reads `hip` before it writes `hvip`. This was so before `Smgeien`; the SGEIP test writes `hvip` first.

The second needs a C++ compiler, GMP and network access, and takes several minutes. CI does not run it.

## Follow-ups, in order

1. **`mvien`**, in review upstream (PR 3086) with a parameter for its writable bits. Then `Smgeien` can
   require bit 9 to be writable.
2. **`vstopei`**, in review upstream (PR 2936).
3. **`msdcfg.SIDN`** with `Smsd`'s CSRs, and an internal `hgeip` and `hgeie` for each domain.
4. **`msideip`** computed from those, `mip.SEIP`, `mideleg` and `mgeien`.
5. **Guest interrupt files**, so that `vsiselect`, `vsireg` and `vstopei` can act on the one that
   `hstatus.VGEIN` selects, or on none if `mgeien` hides it. UDB has no model of an IMSIC.

Found on the way, and not part of `Smgeien`: `mip.SGEIP` is a stored bit that nothing sets, while
`hip.SGEIP` is computed.
