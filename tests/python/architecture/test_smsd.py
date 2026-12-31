# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""`msdcfg` and its `SIDN` field against the Supervisor Domains specification v0.9.

Quotations are from modules/ROOT/pages in riscv/riscv-smmtt at the v0.9 tag, smsd.adoc
or smsdia.adoc. A test of something that text does not say is marked "Our choice".
"""

from __future__ import annotations

from functools import cache

import pytest

from riscv_udb.architecture.compiler.compile import ArchitectureCompiler

from .test_smsdia import WIDTHS, configure, csr_names, database, field_names

SMSD = ["Smsd", "0.9.0"]
# UDB's marker for an illegal write of a WLRL field (isa/globals.isa).
ILLEGAL_WLRL = 1 << 66


@cache
def compiler(xlen, domains):
    return ArchitectureCompiler(configure(xlen, domains=domains))


def sidn(xlen, domains):
    (field,) = compiler(xlen, domains).global_symbol_table.csr_hash["msdcfg"].fields
    assert field.name == "SIDN"
    return field


@cache
def write_rule(xlen, domains):
    return compiler(xlen, domains).compile_field(
        "msdcfg", "SIDN", "sw_write(csr_value)", effective_xlen=xlen
    )


def written(xlen, domains, value):
    """What a write of `value` to all of msdcfg gives SIDN."""
    rule = write_rule(xlen, domains)
    rule.symtab.get("csr_value").value = value
    return rule.return_value()


# smsd.adoc: "The `msdcfg` is a MXLEN wide machine-mode read/write register [...] The CSR
# number for `msdcfg` is 0x74E."
def test_msdcfg_identity():
    data = database().csr("msdcfg").data
    assert (data["address"], data["length"], data["writable"], data["priv_mode"]) == (
        0x74E,
        "MXLEN",
        True,
        "M",
    )
    # Bits 11:10 and 9:8 of a CSR number give its access and lowest privilege mode.
    assert data["address"] >> 10 != 0b11
    assert data["address"] >> 8 & 0b11 == 0b11


# smsd.adoc: "When `Smsd` is implemented, both CSRs must be implemented", and "If an
# extension is not implemented, the corresponding configuration bits in `msdcfg` are
# read-only zero." UDB reads bits without a field as zero.
@WIDTHS
def test_msdcfg_comes_with_smsd_and_sidn_with_smsdia(xlen):
    neither = configure(xlen, smsdia=False)
    assert "msdcfg" not in csr_names(neither)

    smsd = configure(xlen, smsdia=False, extensions=[SMSD])
    assert smsd.check().valid
    assert "msdcfg" in csr_names(smsd)
    assert field_names(smsd, "msdcfg") == set()

    both = configure(xlen)
    assert both.check().valid
    assert "msdcfg" in csr_names(both)
    assert field_names(both, "msdcfg") == {"SIDN"}
    assert not both.csr_address_overlaps()


# smsdia.adoc: "SIDN is a 6-bit field". smsd.adoc draws it as the lowest field, for both widths.
@WIDTHS
def test_sidn_is_bits_5_to_0(xlen):
    assert sidn(xlen, 33).location(xlen) == range(6)


# The register also holds SSRM, SSMM, SRL and SML of Smsdqosid, which UDB does not have.
def test_only_sidn_is_described():
    assert set(database().csr("msdcfg").data["fields"]) == {"SIDN"}


# smsdia.adoc: "the only legal values are between 0 and the maximum implemented _supervisor
# interrupt domain number_, inclusive."
@WIDTHS
@pytest.mark.parametrize("domains", [2, 33, 64])
def test_sidn_accepts_exactly_the_implemented_domains(xlen, domains):
    assert sidn(xlen, domains).type(xlen) == "RW-R"
    for number in range(64):
        expected = number if number < domains else ILLEGAL_WLRL
        assert written(xlen, domains, number) == expected, number


# The other bits of the register do not take part in choosing the domain.
@WIDTHS
def test_reserved_bits_do_not_change_sidn(xlen):
    others = (1 << xlen) - 64
    assert written(xlen, 33, others | 32) == 32
    assert written(xlen, 33, others | 33) == ILLEGAL_WLRL


# smsdia.adoc: "If there is only a single _supervisor interrupt domain_ connected to the
# hart, then `SIDN` may be read-only zero." Our choice: it always is.
@WIDTHS
def test_sidn_is_read_only_zero_with_one_domain(xlen):
    field = sidn(xlen, 1)
    assert (field.type(xlen), field.reset_value) == ("RO", 0)
    for number in (0, 1, 63):
        assert written(xlen, 1, number) == 0


# Our choice: the text gives no reset value, so with several domains any legal one may appear.
@WIDTHS
def test_sidn_reset_is_not_specified_with_several_domains(xlen):
    assert sidn(xlen, 2).reset_value == "UNDEFINED_LEGAL"
