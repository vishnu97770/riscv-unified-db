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

## Requirement matrix

Every normative statement of the `Smgeien` section, in its order. "Hart" is a test in generated
C++ harts, in `tests/hart/smgeien/test_smgeien.cpp`. "Data" is a test of the definitions and of legal
configurations, in `tests/python/architecture/test_smgeien.py`; it says nothing about behavior.

| # | Requirement | Lines | Status | In UDB | Evidence |
|---|---|---|---|---|---|
| 1 | Depends on `Smsdia` | 336 | Done | `ext/Smgeien.yaml` | Data: `test_each_dependency_is_required` |
| 2 | Depends on `Smaia` and `H` | 338 | Done | the same | the same |
| 3 | Bit 9 of `mvien` must be writable | 339 | **Blocked** | no `mvien` | none. In review upstream, PR 3086 |
| 4 | `mgeien` is an MXLEN-bit WARL register at 0x74D; `A` is bit 0, `GIF` the rest | 341-365 | Done | `csr/Smgeien/mgeien.yaml` | Data: `test_mgeien_identity_and_fields` |
| 5 | `MGEILEN` is the largest `GEILEN` of all domains | 376-378 | Done, as far as UDB knows `GEILEN` | `param/MGEILEN.yaml` | Data: `test_mgeilen_is_not_below_geilen`, `test_one_domain_has_the_maximum_geilen` |
| 6 | Bits `MGEILEN:1` are writable, and the rest of `GIF` is read-only zero | 378-379 | Done | `mgeien.yaml` | Hart: "mgeien holds A and bits MGEILEN:1, and no other" |
| 7 | A bit of `GIF` enables a file of the domain that `msdcfg.SIDN` selects | 372-374 | **One domain only** | one pair of `hgeip` and `hgeie` | Hart, for the current domain. No test changes `SIDN` |
| 8 | `hgeip` shows bits `GEILEN:1` that `mgeien` enables, and zero elsewhere | 387-389 | Done for one domain | `csr/H/hgeip.yaml` | Hart: "hgeip shows only the files that mgeien gives access to", "guest interrupt files above GEILEN are not visible" |
| 9 | `hgeie` reads and writes those bits, and is read-only zero elsewhere | 391-393 | Done for one domain | `csr/H/hgeie.yaml` | Hart: "hgeie reads and writes only [...]", "hidden enables survive every change of mgeien" |
| 10 | `vsiselect`, `vsireg` and `vstopei` act on the file that `VGEIN` selects, if `mgeien` enables it | 395-400 | **Blocked** | no IMSIC; `vstopei` in review upstream, PR 2936 | none |
| 11 | `mgeien.A` and the complement of `mgeien` decide bit `SIDN` of `msideip` | 402-425 | **Text only** | `msideip.yaml`, `mgeien.yaml` | none. Hart tests set `msideip` from outside |
| 12 | The other bits of `msideip` follow their own domain | 409-411 | **Not done** | the state of other domains is not in UDB | none |
| 13 | `Ssgeien`: the supervisor-level part, where implemented files may have gaps | 381-383, 427-439 | **Not done** | not in UDB | none |

Two rules of the H extension (`hypervisor.adoc`) use the visible `hgeip`, so `mgeien` changes their result:

| # | Requirement | Status | In UDB | Evidence |
|---|---|---|---|---|
| H1 | `hip.SGEIP` is 1 if and only if `hgeip` AND `hgeie` is nonzero | Done | `csr/H/hip.yaml` | Hart: "a file that mgeien hides does not make SGEIP pending" |
| H2 | `hip.VSEIP` includes the bit of `hgeip` that `hstatus.VGEIN` selects | Done | `csr/H/hip.yaml` | Hart: "VSEIP includes the file that VGEIN selects, unless mgeien hides it" |

**None of this shows a guest interrupt being taken.** The tests read the pending bits. `mip.SGEIP` and
`mip.VSEIP` do not follow `hip`, and the hart decides from `mip`, so an interrupt from a guest interrupt
file never reaches the hart. Interrupts of more than one domain are not demonstrated at all.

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
- `hip.SGEIP` uses the visible `hgeip` and `hgeie`, and `hip.VSEIP` the visible `hgeip`. The H extension
  defines them from those CSRs.
- UDB's one stored `hgeip` and `hgeie` stand for the internal pair of the current domain.

## Files above GEILEN

`MGEILEN` is the largest `GEILEN` of all domains, so `mgeien` can enable files that the current domain
does not have. Those bits of `hgeip` and `hgeie` are zero (lines 387-393, and the H extension in
`hypervisor.adoc`, "Hypervisor Guest External Interrupt Registers").

**The hart's input does not ensure that.** The platform writes `hgeip` through a field of 31 or 63 bits,
and nothing compares it with `GEILEN`. UDB used to hide bits only with `mgeien`. With `MGEILEN` 31 and
`GEILEN` 5 on RV32, `hgeip` could read `0xfffffffe`; the most it should show is `0x3e`. The same happened
with H alone. The upper bits of `hgeie` were undefined between reset and the first write, not zero.

Both registers now read as zero above `GEILEN`. The values they store are not changed.

## Unclear in the specification

Lines 414-425 say when `msideip` bit _i_ is 1 if _i_ is the domain that `SIDN` selects. They do not
say what it is for the other domains. UDB's text keeps the `Smsdia` rule for those.

## Tests

| What | Command |
|---|---|
| `mgeien` fields; `MGEILEN` 0, 1, 31, 63 and values that are too large; `GEILEN`; each dependency | `mise exec -- uv run pytest tests/python/architecture/test_smgeien.py` |
| Write mask, `hgeip`, `hgeie` and SGEIP, in generated C++ harts: see below | `mise exec -- tests/hart/smgeien/run.sh` |

| Hart | `MGEILEN` | `GEILEN` | What it is for |
|---|---|---|---|
| RV32 | 1 | 1 | the smallest number of files |
| RV32 | 31 | 5 | another domain has more files |
| RV32 | no `Smgeien` | 5 | H alone |
| RV64 | 0 | 0 | no files |
| RV64 | 31 | 0 | no files in this domain, but in another |
| RV64 | 63 | 63 | the largest number of files |

The hart tests reset only the registers they use. A generated hart with H cannot do a full reset when
SXLEN has one value: `hgatp` reads a parameter that exists only for the other width (upstream issue 2934).

`hgeie` has no defined reset value. In the generated C++, `$bits(CSR[...])` threw when a bit was undefined,
so the first write to `hgeie` after reset would have stopped the hart. It now keeps undefined bits undefined,
as reading a single field already did.

`hvip` has no defined reset value either, and `hip` compares its bits. A generated hart therefore stops if
software reads `hip` before it writes `hvip`. This was so before `Smgeien`; the SGEIP test writes `hvip` first.
`hstatus.VGEIN` has no defined reset value either. `hip` reads it only while a guest interrupt is pending.

The hart tests need a C++ compiler, GMP and network access, and take several minutes. CI runs them in
`extension-harts.yml`. `tests/hart/README.md` says what they prove and what they bypass.

## Follow-ups, in order

1. **`mvien`**, in review upstream (PR 3086) with a parameter for its writable bits. Then `Smgeien` can
   require bit 9 to be writable.
2. **`vstopei`**, in review upstream (PR 2936).
3. **An internal `hgeip` and `hgeie` for each domain**, selected by `msdcfg.SIDN`.
4. **`msideip`** computed from those, `mip.SEIP`, `mideleg` and `mgeien`.
5. **Guest interrupt files**, so that `vsiselect`, `vsireg` and `vstopei` can act on the one that
   `hstatus.VGEIN` selects, or on none if `mgeien` hides it. UDB has no model of an IMSIC.

Until 2, 3 and 5, UDB also has one `GEILEN` for all domains, and `vsireg` finds no register for any guest
interrupt file, hidden or not.

Found on the way, and not part of `Smgeien`:

- `mip.SGEIP` is a stored bit that nothing sets, while `hip.SGEIP` is computed.
- `mip.VSEIP` is stored too, and `vsip.SEIP` reads the stored `hip.VSEIP`, which is always 0. Neither
  follows the computed `hip.VSEIP`. Upstream PR 2919 is changing these fields.
