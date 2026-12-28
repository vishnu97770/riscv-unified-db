# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Smijt against the ACLIC specification v0.21.

Quotations are from src/aclic.adoc in riscv/riscv-fast-interrupt at the v0.21 tag, section
"Support for interrupt jump table (Smijt, Ssijt)". These tests check the data and the legal
configurations. The model does not take an interrupt through the table, so that is not tested.
"""

from __future__ import annotations

from copy import deepcopy

import pytest

from riscv_udb import Configuration

from .test_smsdia import WIDTHS, csr_names, database
from .test_smsdia import configuration as smsdia_configuration

INTERRUPT_JUMP_TABLE = 3


def configuration(xlen, *, smijt=True, modes=None, alignment=64, shamts=(0,)):
    """The full riscv-tests configuration, with Smijt and its parameters chosen."""
    data = deepcopy(smsdia_configuration(xlen, smsdia=False).to_dict())
    params = data["params"]
    assert params["MTVEC_ACCESS"] == "rw"
    if modes is None:
        modes = [0, 1, INTERRUPT_JUMP_TABLE] if smijt else [0, 1]
    params["MTVEC_MODES"] = list(modes)
    # These two exist only when their mode does.
    for mode, name in enumerate(["MTVEC_BASE_ALIGNMENT_DIRECT", "MTVEC_BASE_ALIGNMENT_VECTORED"]):
        if mode not in modes:
            del params[name]
    if smijt:
        version = database().extension("Smijt").data["versions"][0]["version"]
        data["implemented_extensions"].append(["Smijt", version])
        params["MIJT_BASE_ALIGNMENT"] = alignment
        params["MIJT_SHAMT_LEGAL_VALUES"] = list(shamts)
    return Configuration(data)


def configure(xlen, **options):
    return database().configure(configuration(xlen, **options))


def rejects(xlen, parameter, **options):
    """Whether the configuration is invalid, and invalid because of this parameter."""
    result = configure(xlen, **options).check()
    return not result.valid and any(parameter in item.message for item in result.diagnostics)


# The specification says ":revnumber: stable", which UDB records as 0.8.0, in development:
# riscv/riscv-unified-db pull requests 2502 (the rule) and 2921 (Smidctrl, the same document).
def test_version_and_maturity():
    [version] = database().extension("Smijt").data["versions"]
    assert (version["version"], version["state"]) == ("0.8.0", "development")
    [smidctrl] = database().extension("Smidctrl").data["versions"]
    assert (version["version"], version["state"]) == (smidctrl["version"], smidctrl["state"])


# "0x307   mijt         M-mode Interrupt jump table base address"
# "The WARL XLEN-bit xijt CSR holds the base address of the interrupt jump table."
def test_mijt_identity():
    data = database().csr("mijt").data
    assert (data["address"], data["length"], data["writable"], data["priv_mode"]) == (
        0x307,
        "MXLEN",
        True,
        "M",
    )


# The figure has BASE from bit 6 up, 4 reserved bits, and SHAMT in bits 1:0.
def test_mijt_fields():
    fields = database().csr("mijt").data["fields"]
    assert set(fields) == {"BASE", "SHAMT"}
    assert fields["BASE"]["location_rv32"] == "31-6"
    assert fields["BASE"]["location_rv64"] == "63-6"
    assert fields["SHAMT"]["location"] == "1-0"


@WIDTHS
def test_mijt_exists_only_with_smijt(xlen):
    architecture = configure(xlen)
    assert architecture.check().valid
    assert "mijt" in csr_names(architecture)
    assert not architecture.csr_address_overlaps()
    without = configure(xlen, smijt=False)
    assert without.check().valid
    assert "mijt" not in csr_names(without)


# "Interrupt jump table mode is encoded as a new state in the existing xtvec WARL register,
# where xtvec.mode (the two least-significant bits) is `11`."
@WIDTHS
def test_mode_3_exists_exactly_with_smijt(xlen):
    assert configure(xlen, modes=[INTERRUPT_JUMP_TABLE]).check().valid
    assert rejects(xlen, "MTVEC_MODES", smijt=False, modes=[0, 1, INTERRUPT_JUMP_TABLE])
    # Our reading: the text does not say outright that Smijt must offer the mode it adds.
    assert rejects(xlen, "MTVEC_MODES", modes=[0, 1])
    # Mode 2 is not defined by this section.
    assert rejects(xlen, "MTVEC_MODES", modes=[0, 2, INTERRUPT_JUMP_TABLE])


# "The address held in xijt is aligned on a 64-byte or greater power-of-two boundary."
@pytest.mark.parametrize(
    "xlen, alignment", [(32, 64), (32, 4096), (32, 1 << 31), (64, 64), (64, 1 << 32), (64, 1 << 63)]
)
def test_legal_base_alignment(xlen, alignment):
    assert configure(xlen, alignment=alignment).check().valid


# 1 << 32 is not a boundary inside the 32-bit address that mijt holds on RV32.
@pytest.mark.parametrize(
    "xlen, alignment", [(32, 0), (32, 32), (32, 96), (32, 1 << 32), (64, 32), (64, 96)]
)
def test_illegal_base_alignment(xlen, alignment):
    assert rejects(xlen, "MIJT_BASE_ALIGNMENT", alignment=alignment)


# SHAMT is a 2-bit WARL field, so any non-empty set of 0 to 3 is a legal choice.
@pytest.mark.parametrize(
    "shamts, valid",
    [((0,), True), ((3,), True), ((0, 1, 2, 3), True), ((), False), ((4,), False), ((1, 1), False)],
)
def test_shamt_values(shamts, valid):
    if valid:
        assert configure(64, shamts=shamts).check().valid
    else:
        assert rejects(64, "MIJT_SHAMT_LEGAL_VALUES", shamts=shamts)


# Of the ACLIC extensions, the text gives a dependency only to Smehv ("depend upon the Smijt and
# Ssijt extensions"). The configuration above has none of these.
def test_smijt_requires_no_other_extension():
    assert "requirements" not in database().extension("Smijt").data
    names = {item["name"] for item in configuration(64).to_dict()["implemented_extensions"]}
    assert "Smijt" in names
    assert not names & {"Smidctrl", "Smaia", "Smcsrind"}
