<!--
Copyright (c) V Vishnu
SPDX-License-Identifier: BSD-3-Clause-Clear
-->

# Adding Smijt to the RISC-V Unified Database

My notes on adding the `Smijt` extension to UDB and showing it in the ISA Explorer.
It is my third extension, after [Smsdia](smsdia.md) and [Smgeien](smgeien.md), and the
first one from a different spec.

- Extension PR in my fork: [riscv-unified-db #6](https://github.com/vishnu97770/riscv-unified-db/pull/6)
- Frontend PR in my fork: [riscv-isa-explorer #3](https://github.com/vishnu97770/riscv-isa-explorer/pull/3)
- Spec: [ACLIC v0.21](https://github.com/riscv/riscv-fast-interrupt/releases/download/v0.21/aclic-v0.21.pdf)

## What Smijt is

When an interrupt arrives, the hart has to find the code that handles it, called the
handler. Normally it jumps to a fixed place, and the code there has to jump again to
reach the real handler.

With Smijt, the addresses of the handlers are kept in a table in memory. The hart looks
up the interrupt in the table and jumps straight to its handler. Think of a phone book:
find the name, get the number, call it directly.

This saves a step, and a handler can be anywhere in memory.

## How it works

The table is described by one new register, `mijt`:

| Field | Bits | Meaning |
|---|---|---|
| `BASE` | 63:6 (31:6 on RV32) | Where the table starts. It is aligned to at least 64 bytes |
| `SHAMT` | 1:0 | Makes each table entry 1, 2, 4 or 8 times bigger, for example to keep extra data |

Software turns the table on by setting the `MODE` field of `mtvec` to 3.

The lowest bit of each entry is a switch. If it is 1, the hart jumps to the handler in
the entry. If it is 0, it goes to the common address in `mtvec` instead.

**Example on RV64:** the table starts at `0x80001000` and `SHAMT` is 0, so each entry is
8 bytes. External interrupt 5 arrives. Its entry is at `0x80001000 + 5 × 8 = 0x80001028`.
If the entry holds `0x80004001`, the lowest bit is 1, so the hart clears that bit and
jumps to `0x80004000`.

Other interrupts, such as the timer, use the space _before_ the table start. The machine
timer is interrupt 7, so its entry is at `0x80001000 - 7 × 8 = 0x80000FC8`.

## What I added

| File | What it is |
|---|---|
| `spec/std/isa/ext/Smijt.yaml` | The extension: v0.8.0, in development, no requirements |
| `spec/std/isa/csr/Smijt/mijt.yaml` | The register, at address `0x307` |
| `spec/std/isa/param/MIJT_BASE_ALIGNMENT.yaml` | How the table must be aligned |
| `spec/std/isa/param/MIJT_SHAMT_LEGAL_VALUES.yaml` | Which `SHAMT` values a chip supports |
| `spec/std/isa/param/MTVEC_MODES.yaml` | Changed: mode 3 is now possible |
| `spec/std/isa/csr/mtvec.yaml` | Changed: describes mode 3 |

### Two choices I made

- **Smijt and mode 3 go together.** Mode 3 is only allowed with Smijt, and a chip with
  Smijt must support mode 3. The spec says Smijt adds the mode, but doesn't state the
  second rule directly. I added it because Smijt can't be used without mode 3.
- **The version is `0.8.0`,** not `0.21.0`, the number of the spec release. The spec calls
  itself `stable`, and UDB records a stable spec as `0.8` (PR 2502). `Smidctrl`, from the
  same spec, uses the same number (PR 2921). I first used `0.21.0`, which was wrong.

There is also an older draft in the official repo, PR 2777, that covers Smijt from spec
v0.20. I wrote mine from v0.21, and added mode 3 and the two parameters. That draft has
more than mine: `sijt` with Ssijt, and Smehv and Ssehv. It was there first, so mine is a
study in my fork and not a replacement.

### Does Smijt need another extension?

No. The spec says so by what it leaves out: of the extensions in this document, it gives a
dependency to Smehv, which needs Smijt, and none to Smijt.

It does mention Smstateen: "If the Smstateen extension is implemented, then the bit 53
(ACLIC) in `mstateen0` is implemented." This is a condition, not a dependency. A chip can
have Smijt without Smstateen. The bit also isn't Smijt's own: the same sentence is in the
sections on the ACLIC itself, Smnip and Smcsps, so one bit covers all of them. And it
controls access to `sijt` from S-mode, not to `mijt`, which only M-mode can reach.

UDB's `mstateen0` doesn't have bit 53. It belongs with the first of these extensions that
has a register S-mode can use, such as Ssijt, so I didn't add it here.

## How I tested it

| Check | Result |
|---|---|
| Full UDB test suite | 2951 passed, 1 skipped, the same as without my change |
| 7 valid configurations | Accepted |
| 8 wrong ones, such as mode 3 without Smijt or an alignment of 32 | Rejected |
| Behavior in generated C++ harts, RV32 and RV64: `mise exec -- tests/hart/smijt/run.sh` | See below |

An earlier version of this table said that values written to `mijt` and `mtvec` "match the
spec". No test in the repository showed that. The hart tests now do, and they say what
UDB does not do yet:

| Behavior | Status |
|---|---|
| `mijt.BASE` keeps the bits from the alignment up, and the others read as zero | Tested in harts |
| `mijt.SHAMT` holds every legal value. After an illegal one UDB leaves the value open, as the spec does | Tested in harts |
| With one legal `SHAMT` value the field is read-only. An illegal write used to make it undefined; the hart tests found that | Fixed, tested in harts |
| A CSR instruction reads and writes `mijt`. Without Smijt it is an illegal instruction | Tested in harts |
| `mtvec.MODE` can be 3 with Smijt, and cannot without it | Tested in harts |
| An exception in mode 3 goes to `mtvec.BASE` | Tested in harts |
| **An interrupt in mode 3 jumps through the table** | **UDB does not do this.** A test that is expected to fail records it, and turns CI red once it works |
| The hart clears the pending bit, and handles a failed read of the table | Not in UDB, not tested |

## Smijt in the ISA Explorer

**Before:** the Explorer didn't know Smijt.

![Searching for Smijt finds nothing](images/smijt-before.png)

**After:** Smijt can be selected, and it needs no other extension.

![Smijt selected next to RV64I](images/smijt-after.png)

The rule about mode 3 works there too. With only modes 0 and 1, the Explorer says the
value breaks a UDB rule:

![MTVEC_MODES with 0 and 1 breaks a UDB rule](images/smijt-rule-broken.png)

With mode 3 added, it is valid:

![MTVEC_MODES with 0, 1 and 3 is valid](images/smijt-rule-ok.png)

I didn't write any code in the Explorer for this. The rule comes from the UDB file.

With my extension files in UDB, the Explorer tests give 1080 passed and 4 skipped. Three
tests that compare with the official UDB fail there, because my extensions aren't in it.

### Try it

```bash
git clone https://github.com/vishnu97770/riscv-isa-explorer.git
cd riscv-isa-explorer
npm ci
npm run dev
```

Open <http://localhost:8080/?cfg=1;a:RV64I,Smijt>, go to "Parameters" and search for
`MTVEC_MODES`.

## What is left

- [ ] Describe the jump itself in IDL: reading the table, checking the lowest bit, and
      what happens if the read fails. Until then, UDB's simulator can't use mode 3: an
      interrupt sets `mcause` and `mepc`, but the PC doesn't move
- [ ] Bit 53 of `mstateen0`, together with `sijt`
- [ ] Add `Smehv`, which uses the same register to speed up exceptions too

## What I learned

- An extension can change a register that already exists, not only add new ones.
- A rule written once in UDB also works in the tools that use its data.
- A spec doesn't always say everything directly. When I decide something myself, I
  should write down that it was my choice.
