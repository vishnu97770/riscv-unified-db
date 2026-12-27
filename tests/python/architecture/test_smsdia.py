# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Smsdia against the Supervisor Domains specification v0.9.

Quotations are from modules/ROOT/pages/smsdia.adoc in riscv/riscv-smmtt at the v0.9 tag.
"""

from __future__ import annotations

from copy import deepcopy
from functools import cache
from pathlib import Path

import pytest

from riscv_udb import Configuration, Database

ROOT = Path(__file__).parents[3]
MSDEI = 14
WIDTHS = pytest.mark.parametrize("xlen", [32, 64])


@cache
def database():
    return Database.bundled()


def configuration(xlen, *, smsdia=True, domains=4, delegatable=(), extensions=()):
    """The full riscv-tests configuration, with Smsdia and delegatable interrupts chosen."""
    data = deepcopy(Configuration.load(ROOT / f"cfgs/rv{xlen}-riscv-tests.yaml").to_dict())
    data["implemented_extensions"] = [*data["implemented_extensions"], *extensions]
    data["params"]["MIDELEG_DELEGATABLE"] = [bit in delegatable for bit in range(64)]
    if smsdia:
        data["implemented_extensions"] += [["Smsd", "0.9.0"], ["Smsdia", "0.9.0"]]
        if domains is not None:
            data["params"]["NUM_SUPERVISOR_INTERRUPT_DOMAINS"] = domains
    return Configuration(data)


def configure(xlen, **options):
    return database().configure(configuration(xlen, **options))


def is_valid(xlen, **options):
    return configure(xlen, **options).check().valid


def csr_names(architecture):
    return {csr.name for csr in architecture.possible_csrs}


def field_names(architecture, csr):
    return {field.name for field in architecture.possible_csr_fields(csr)}


# "The CSR number for `msideip` is 0xF4F", "for `msideiph` is 0xF5F", "for `msideie` is
# 0x74F", "for `msideieh` is 0x75F".
@pytest.mark.parametrize(
    "name, address, length, writable",
    [
        ("msideip", 0xF4F, 64, False),
        ("msideiph", 0xF5F, 32, False),
        ("msideie", 0x74F, 64, True),
        ("msideieh", 0x75F, 32, True),
    ],
)
def test_csr_identity(name, address, length, writable):
    data = database().csr(name).data
    assert (data["address"], data["length"], data["writable"], data["priv_mode"]) == (
        address,
        length,
        writable,
        "M",
    )
    # Bits 11:10 and 9:8 of a CSR number give its access and lowest privilege mode.
    assert (address >> 10 == 0b11) is not writable
    assert address >> 8 & 0b11 == 0b11


# "When MXLEN=64, `msideiph` does not exist."
def test_high_half_csrs_exist_only_on_rv32():
    high = {"msideiph", "msideieh"}
    assert {"msideip", "msideie"} | high <= csr_names(configure(32))
    assert {"msideip", "msideie"} <= csr_names(configure(64))
    assert not high & csr_names(configure(64))


@WIDTHS
def test_nothing_is_added_without_smsdia(xlen):
    architecture = configure(xlen, smsdia=False)
    assert not {"msideip", "msideiph", "msideie", "msideieh"} & csr_names(architecture)
    for csr in ("mip", "mie", "sip", "sie", "mideleg"):
        assert not {"MSDEIP", "MSDEIE", "MSDEI"} & field_names(architecture, csr)
    assert MSDEI not in {code.data["num"] for code in architecture.possible_interrupt_codes}


@WIDTHS
def test_new_csrs_do_not_overlap_others(xlen):
    assert not configure(xlen).csr_address_overlaps()


# "This interrupt is assigned to bit 14 in the `mip`, `mie`, `sip`, and `sie` registers."
@WIDTHS
def test_msdei_is_interrupt_14(xlen):
    architecture = configure(xlen)
    codes = {code.data["num"]: code.name for code in architecture.possible_interrupt_codes}
    assert codes[MSDEI] == "MachineSupervisorDomainExternal"
    for csr, field in [
        ("mip", "MSDEIP"),
        ("mie", "MSDEIE"),
        ("sip", "MSDEIP"),
        ("sie", "MSDEIE"),
        ("mideleg", "MSDEI"),
    ]:
        assert field in field_names(architecture, csr)
        assert database().csr(csr).data["fields"][field]["location"] == MSDEI


# "This interrupt cannot be delegated to VS-mode and bit 14 of `hideleg` is read-only zero."
@pytest.mark.parametrize("csr", ["hideleg", "hip", "hie", "hvip", "vsip", "vsie"])
def test_msdei_never_reaches_vs_mode(csr):
    locations = {str(field["location"]) for field in database().csr(csr).data["fields"].values()}
    assert str(MSDEI) not in locations


# "The `mideleg` register controls the delegation of `MSDEI` to S-mode."
@WIDTHS
def test_msdei_may_be_delegated_with_smsdia(xlen):
    assert is_valid(xlen, delegatable={MSDEI})
    assert is_valid(xlen, delegatable=())


@WIDTHS
def test_bit_14_stays_reserved_without_smsdia(xlen):
    assert is_valid(xlen, smsdia=False)
    assert not is_valid(xlen, smsdia=False, delegatable={MSDEI})


@WIDTHS
@pytest.mark.parametrize("bit", [0, 4, 8, 15])
def test_other_reserved_bits_stay_reserved(xlen, bit):
    assert not is_valid(xlen, delegatable={bit})


# "SIDN is a 6-bit field and hence supports up to 64 supervisor interrupt domains."
@WIDTHS
@pytest.mark.parametrize(
    "domains, valid", [(0, False), (1, True), (32, True), (33, True), (64, True), (65, False)]
)
def test_number_of_domains(xlen, domains, valid):
    assert is_valid(xlen, domains=domains) is valid


# The dependency is inferred, not stated: `SIDN` is a field of `msdcfg`, which Smsd defines.
# Smaia is not required: the text also has rules for "the harts's interrupt controller is an APLIC".
@WIDTHS
def test_smsdia_needs_smsd_but_not_smaia(xlen):
    data = configuration(xlen).to_dict()
    names = [extension["name"] for extension in data["implemented_extensions"]]
    assert "Smaia" not in names
    assert database().configure(Configuration(data)).check().valid
    del data["implemented_extensions"][names.index("Smsd")]
    assert not database().configure(Configuration(data)).check().valid
