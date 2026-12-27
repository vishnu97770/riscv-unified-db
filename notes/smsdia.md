<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Adding Smsdia to the RISC-V Unified Database

My notes on adding the `Smsdia` extension to UDB and showing it in the ISA
Explorer: what it does, what I added, how I tested it and what's still left.

- Issue: [riscv/riscv-unified-db#2507](https://github.com/riscv/riscv-unified-db/issues/2507)
- PR to the official repo: [#3100](https://github.com/riscv/riscv-unified-db/pull/3100) (draft)
- Extension PR in my fork: [riscv-unified-db #1](https://github.com/vishnu97770/riscv-unified-db/pull/1)
- Frontend PR in my fork: [riscv-isa-explorer #1](https://github.com/vishnu97770/riscv-isa-explorer/pull/1)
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

## Smsdia in the ISA Explorer

The [ISA Explorer](https://github.com/riscv/riscv-isa-explorer) is the website for
looking up RISC-V extensions and building a configuration from them. It takes its
state, version and dependency data from UDB, so I synced a local copy from my
branch to see how Smsdia would look.

**Before (live site):**

![Smsdia page before, showing Development](images/before-page.jpg)

**After (my local copy):**

![Smsdia page after, showing Frozen, version 0.9.0 and Requires Smsd](images/after-page.jpg)

### The problem I found

Smsd wasn't in the Explorer's list at all. If you picked Smsdia in the builder, you
got Smsdia alone, and the exported configuration failed UDB validation because Smsd
was missing.

![Builder before: only RV64I and Smsdia are selected, with a dependency warning](images/before-builder.png)

### How I fixed it

I added an entry for Smsd and connected Smsdia to it. The state, version and
requirements come from the UDB files through the Explorer's own sync scripts, so I
didn't type them in by hand. The Smsd definition is from
[#3035](https://github.com/riscv/riscv-unified-db/pull/3035) by Tuhin Mondal.

Now picking Smsdia also adds Smsd and Sm, and locks them because Smsdia needs them.

![Builder after: Smsd and Sm are added automatically and locked](images/after-builder.png)

This is the Smsdia panel with the new state and version:

![Smsdia details panel showing Frozen, v0.9.0](images/smsdia-details.png)

And this is the new Smsd entry, in the light theme:

![Smsd details panel showing Frozen, v0.9.0](images/smsd-details.png)

### How I tested the frontend

| Check | Result |
|---|---|
| Build, lint and `sync:check` | Pass |
| Full test suite, with both extension files in UDB | 1070 passed, 4 skipped |
| New test that Smsdia brings in Smsd and Sm | Fails without the change, passes with it |
| UDB validation of the exported RV64I and RV32I configurations | Pass |
| Chrome, dark and light themes | No console errors |

For RV32I I had to set the physical address width to 32. The default test value is
34, and plain Sm fails with it too, so that isn't caused by Smsdia.

Two Explorer tests compare its data with the official UDB. They fail until Smsd and
Smsdia are merged there, so for now this change is only in
[my fork](https://github.com/vishnu97770/riscv-isa-explorer/pull/1).

### Try it

```bash
git clone https://github.com/vishnu97770/riscv-isa-explorer.git
cd riscv-isa-explorer
npm ci
npm run dev
```

Open <http://localhost:8080/?cfg=1;a:RV64I>, search for `Smsdia` under "Add Extension
to Core" and click it. Smsd and Sm appear next to it with a lock.

## What is left

- [ ] Get answers on the Smsd and Smaia requirements
- [ ] Rebase after #3035 merges and run the checks again
- [x] Add Smsd to the ISA Explorer in my fork
- [ ] Open an issue for the missing Smsd entry in the official ISA Explorer
- [x] Add the `msideip`/`msideie` CSRs and MSDEI to UDB ([audit](smsdia-audit.md))
- [ ] Add `SIDN`, once UDB has the `msdcfg` CSR

## What I learned

- UDB is the source of truth. Fixing the data there also fixes the tools that use it.
- One CSR field is enough to make an extension depend on another one.
- Testing in the Explorer showed a problem that the UDB checks alone didn't.
- An extension isn't finished when its file is valid. Trying it the way a user would
  is how I found the missing dependency.
