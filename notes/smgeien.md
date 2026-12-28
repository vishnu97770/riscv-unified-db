<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Adding Smgeien to the RISC-V Unified Database

My notes on adding the `Smgeien` extension to UDB and showing it in the ISA
Explorer. It builds on [Smsdia](smsdia.md), so read those notes first.

- Extension PR in my fork: [riscv-unified-db #4](https://github.com/vishnu97770/riscv-unified-db/pull/4)
- Frontend PR in my fork: [riscv-isa-explorer #2](https://github.com/vishnu97770/riscv-isa-explorer/pull/2)
- Spec: [Supervisor Domains v0.9 (frozen)](https://github.com/riscv/riscv-smmtt/releases/download/v0.9/supervisor-domains-v0.9-20261214.pdf)

## What Smgeien is

A guest interrupt file is where interrupts for a virtual machine arrive. Think of
it as a doorbell: each guest gets its own.

Smsdia gives a supervisor domain its own group of doorbells. Sometimes two domains
have to share one group. Then something must decide which domain can use which
doorbell. Smgeien does that. The trusted manager in M-mode makes the choice using
one new register, `mgeien`.

## How `mgeien` works

| Field | Bits | Meaning |
|---|---|---|
| `GIF` | 63:1 (31:1 on RV32) | One switch per guest interrupt file. 1 means this domain can use it |
| `A` | 0 | Chooses which interrupts are reported to the manager through `msideip` |

When `A` is 1, all external interrupts of the group are reported. When it is 0, the
guest interrupts reported are the ones this domain can't use.

**Example:** there are 5 guest interrupt files, and the domain may use files 1 and 3.
The manager sets bits 1 and 3, so `mgeien` is `0xA` (binary `1010`). Files 2, 4 and 5
stay hidden from the domain.

## What I added

| File | What it is |
|---|---|
| `spec/std/isa/ext/Smgeien.yaml` | The extension: v0.9.0, frozen, requires `Smsdia`, `Smaia` and `H` |
| `spec/std/isa/csr/Smgeien/mgeien.yaml` | The register, at address `0x74D` |
| `spec/std/isa/param/MGEILEN.yaml` | How many `GIF` bits can be written |

### Why `MGEILEN` is needed

Each group can have a different number of guest interrupt files, but there is only
one `mgeien` register, so it has to fit the largest group. If one group has 3 files
and another has 5, `MGEILEN` is 5.

UDB already had `NUM_EXTERNAL_GUEST_INTERRUPTS`, but that is a single guest count,
not the largest one across all groups. That is why I added a new parameter.

## How I tested it

Smsdia needs `Smsd`, which isn't in the official UDB yet, so I added that file
temporarily.

| Check | Result |
|---|---|
| Full UDB test suite | 2951 passed, 1 skipped |
| 5 valid configurations | Accepted |
| 5 wrong ones, such as `Smaia` missing or `MGEILEN` = 40 on RV32 | Rejected |
| Writable `GIF` bits compared with the spec, for 4 sizes | Match |

Without `Smsd`, the IDL check fails with `no version catalog for extension 'Smsd'`.

## Smgeien in the ISA Explorer

**Before:** the Explorer didn't know Smgeien.

![Searching for Smgeien finds nothing](images/smgeien-before.png)

**After:** picking Smgeien also adds the 7 extensions it needs and locks them.

![Smgeien selected, with H, Smaia, Smsdia, S, Smsd, Sm and U locked](images/smgeien-after.png)

The details panel shows its status and its register:

![Smgeien details panel showing Frozen and the MGEIEN register](images/smgeien-details.png)

Its own page shows the three extensions it needs directly:

![Smgeien page showing Requires H, Smaia, Smsdia and mgeien at 0x74d](images/smgeien-page.png)

With my extension files in UDB, the Explorer tests give 1078 passed and 4 skipped.
Three tests that compare with the official UDB fail there, because Smsdia and Smgeien
aren't merged in it. The register's source link also won't open until then.

### Try it

```bash
git clone https://github.com/vishnu97770/riscv-isa-explorer.git
cd riscv-isa-explorer
npm ci
npm run dev
```

Open <http://localhost:8080/?ext=Smgeien>.

## What is left

- [x] Add the effect of `mgeien` on `hgeip` and `hgeie`, for one domain ([audit](smgeien-audit.md))
- [x] Add `msideip` and the MSDEI interrupt from Smsdia ([audit](smsdia-audit.md))
- [ ] Add its effect on `vsiselect`, `vsireg` and `vstopei`
- [ ] Make bit 9 of `mvien` writable, which the spec requires. UDB has no `mvien` yet
- [ ] Compute `msideip` from `mgeien`. For now only its description says how

## What I learned

- A register can depend on the whole system, not only on one hart's settings.
- Wrong configurations are worth testing too. They show that the rules really work.
- One extension can bring in many others, so its requirements have to be exact.
