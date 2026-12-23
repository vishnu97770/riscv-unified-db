<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Adding Smsdia to the RISC-V Unified Database

My notes on adding the `Smsdia` extension to UDB: what it does, what I added, how
I tested it and what's still left.

- Issue: [riscv/riscv-unified-db#2507](https://github.com/riscv/riscv-unified-db/issues/2507)
- PR: [#3100](https://github.com/riscv/riscv-unified-db/pull/3100) (draft)
- Branch: [`feat/smsdia`](https://github.com/vishnu97770/riscv-unified-db/tree/feat/smsdia)
- Spec: [Supervisor Domains v0.9 (frozen)](https://github.com/riscv/riscv-smmtt/releases/download/v0.9/supervisor-domains-v0.9-20261214.pdf)

## What Smsdia is

One RISC-V machine can be split into isolated areas called supervisor domains.
Each can run its own operating system. A trusted manager in M-mode controls them.

By default, interrupts go to that manager first, and it has to pass device
interrupts on to the right domain, which is slow. With Smsdia, a domain can have
its own part of the interrupt controller, so its interrupts reach it directly.

It adds three main things:

- **`SIDN`**, a 6-bit field in the `msdcfg` CSR. It selects which supervisor
  interrupt domain the hart is using.
- **`msideip` and `msideie`**, two CSRs. The first shows which domains have an
  external interrupt pending. The second chooses which of them to report.
- **MSDEI**, a new interrupt (bit 14). It tells the manager that one of those
  domains has an interrupt waiting, even if that domain isn't running now.

## What was missing

UDB had no definition for Smsdia. The ISA Explorer had a short handwritten entry,
but it showed "Development" with no version, while the spec is already frozen.

## What I added

One file, `spec/std/isa/ext/Smsdia.yaml`. The main choices were:

| Field | Value | Reason |
|---|---|---|
| `type` | `privileged` | It adds M-mode CSRs and an interrupt, no instructions |
| `version` | `0.9.0` | The spec is v0.9, and UDB uses three-part versions |
| `state` | `frozen` | The spec is marked Frozen |
| `requirements` | `Smsd` | `SIDN` is in `msdcfg`, which Smsd defines |

The spec doesn't directly say that Smsdia depends on Smsd. I worked that out from
`msdcfg`, so I asked the maintainers to confirm it.

I kept the CSRs and the interrupt out of this change because the maintainers asked
for small PRs, one extension at a time.

## How I tested it

Smsd isn't merged yet ([#3035](https://github.com/riscv/riscv-unified-db/pull/3035)),
so I added its file temporarily and ran:

| Command | Result |
|---|---|
| `mise run check` | Pass |
| `riscv-udb validate cfg` for `_`, `rv32` and `rv64` | Pass |
| `mise run test` | 2951 passed, 1 skipped |

Without Smsd, `mise run check:idl` fails with
`no version catalog for extension 'Smsd'`. That is why my PR has to wait for #3035.

## What changes in the ISA Explorer

The Explorer takes its state, version and dependency data from UDB. I synced a
local copy from my branch to see the result. The live site won't change until this
is merged.

**Before (live site):**

![Smsdia page before, showing Development](images/before-page.jpg)

**After (my local copy):**

![Smsdia page after, showing Frozen, version 0.9.0 and Requires Smsd](images/after-page.jpg)

I also found a gap. Smsd isn't in the Explorer's list, so a configuration exported
with Smsdia leaves Smsd out and fails UDB validation. In my test this affected
`rv32i-Smsdia` and `rv64i-Smsdia`.

## What is left

- [ ] Get answers on the Smsd and Smaia requirements
- [ ] Rebase after #3035 merges and run the checks again
- [ ] Report the missing Smsd entry to the ISA Explorer
- [ ] Add `SIDN`, the `msideip`/`msideie` CSRs and MSDEI to UDB

## What I learned

- UDB is the source of truth. Fixing the data there also fixes the tools that use it.
- One CSR field is enough to make an extension depend on another one.
- Testing in the Explorer showed a problem that the UDB checks alone didn't.
