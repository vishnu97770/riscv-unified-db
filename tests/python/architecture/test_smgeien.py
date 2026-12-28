# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Smgeien against the Supervisor Domains specification v0.9.

Quotations are from modules/ROOT/pages/smsdia.adoc in riscv/riscv-smmtt at the v0.9 tag.
"""

from __future__ import annotations

import re
from copy import deepcopy
from functools import cache

import pytest

from riscv_udb import Configuration

from .test_smsdia import configuration as smsdia_configuration
from .test_smsdia import database

WIDTHS = pytest.mark.parametrize("xlen", [32, 64])
DEPENDENCIES = {"Smaia": "1.0.0", "H": "1.0.0"}


def hypervisor_values(xlen):
    """No address translation for guests, and the guests' XLEN is that of the hart."""
    return {
        "GSTAGE_MODE_BARE": True,
        "VSSTAGE_MODE_BARE": True,
        "VSTVEC_MODES": [0],
        "VSXLEN": [xlen],
        "VUXLEN": [xlen],
        "HCOUNTENABLE_EN": [False] * 32,
    }


def simplest_value(name):
    """A legal value of a parameter that these tests do not depend on."""
    schema = database().parameter(name).data["schema"]
    if schema.get("type") == "boolean":
        return False
    if name.startswith("HSTATEEN"):
        return "read-only-0"
    return schema["enum"][0] if "enum" in schema else schema.get("minimum", 0)


@cache
def _complete_configuration(xlen, without):
    """The Smsdia test configuration with Smgeien, less one of the extensions it needs."""
    data = smsdia_configuration(xlen, smsdia=without != "Smsdia").to_dict()
    # H needs version 1.12 of the privileged architecture.
    extensions = [
        {**extension, "version": "1.12.0"} if extension["name"] in ("Sm", "S") else extension
        for extension in data["implemented_extensions"]
    ]
    needed = {name: version for name, version in DEPENDENCIES.items() if name != without}
    for name, version in {**needed, "Smgeien": "0.9.0"}.items():
        extensions.append({"name": name, "version": version})
    data["implemented_extensions"] = extensions
    params = data["params"]
    params["MGEILEN"] = 0
    if without != "H":
        params.update(hypervisor_values(xlen))
        params["NUM_EXTERNAL_GUEST_INTERRUPTS"] = 0
        for bit in (2, 6, 10):
            params["MIDELEG_DELEGATABLE"][bit] = True
    while True:
        messages = " ".join(
            item.message for item in database().configure(Configuration(data)).check().diagnostics
        )
        missing = re.findall(r"Parameter `(\w+)` must have a value", messages)
        if not missing:
            return data
        params.update({name: simplest_value(name) for name in missing})


def configuration(xlen, *, mgeilen=0, geilen=0, domains=4, without=None):
    data = deepcopy(_complete_configuration(xlen, without))
    params = data["params"]
    params["MGEILEN"] = mgeilen
    if without != "Smsdia":
        params["NUM_SUPERVISOR_INTERRUPT_DOMAINS"] = domains
    if without != "H":
        params["NUM_EXTERNAL_GUEST_INTERRUPTS"] = geilen
        # Interrupt 12 is delegated exactly when there are guest external interrupts.
        params["MIDELEG_DELEGATABLE"][12] = geilen > 0
    return Configuration(data)


def check(xlen, **options):
    result = database().configure(configuration(xlen, **options)).check()
    return result.valid, " ".join(item.message for item in result.diagnostics)


# "an MXLEN read-write WARL register named `mgeien` [...] The CSR number is 0x74D."
def test_mgeien_identity_and_fields():
    data = database().csr("mgeien").data
    assert (data["address"], data["length"], data["writable"], data["priv_mode"]) == (
        0x74D,
        "MXLEN",
        True,
        "M",
    )
    fields = data["fields"]
    assert set(fields) == {"A", "GIF"}
    assert fields["A"]["location"] == 0
    assert (fields["GIF"]["location_rv32"], fields["GIF"]["location_rv64"]) == ("31-1", "63-1")


# "bits `MGEILEN:1` shall be writable": all 31 or 63 bits of GIF at most, or none.
@pytest.mark.parametrize(
    "xlen, mgeilen", [(32, 0), (32, 1), (32, 31), (64, 0), (64, 1), (64, 31), (64, 63)]
)
def test_legal_mgeilen(xlen, mgeilen):
    assert check(xlen, mgeilen=mgeilen, geilen=mgeilen) == (True, "")


@pytest.mark.parametrize("xlen, mgeilen", [(32, 32), (32, 63), (32, 64), (64, 64)])
def test_mgeilen_wider_than_gif_is_rejected(xlen, mgeilen):
    valid, reason = check(xlen, mgeilen=mgeilen, geilen=1)
    assert not valid
    assert "MGEILEN" in reason


# "the maximum `GEILEN` value across all supervisor interrupt domains"
@WIDTHS
@pytest.mark.parametrize("mgeilen, geilen", [(0, 1), (0, 5), (1, 5), (30, 31)])
def test_mgeilen_is_not_below_geilen(xlen, mgeilen, geilen):
    valid, reason = check(xlen, mgeilen=mgeilen, geilen=geilen)
    assert not valid
    assert "parameter MGEILEN requirements" in reason


@WIDTHS
@pytest.mark.parametrize(
    "domains, mgeilen, geilen, valid",
    [(1, 5, 5, True), (1, 0, 0, True), (1, 31, 5, False), (1, 1, 0, False), (2, 31, 5, True)],
)
def test_one_domain_has_the_maximum_geilen(xlen, domains, mgeilen, geilen, valid):
    assert check(xlen, domains=domains, mgeilen=mgeilen, geilen=geilen)[0] is valid


# "The `Smgeien` extension depends on the `Smsdia` extension." and "[...] depends on the
# `Smaia` and the H extension."
@WIDTHS
@pytest.mark.parametrize("dependency", ["Smsdia", "Smaia", "H"])
def test_each_dependency_is_required(xlen, dependency):
    valid, reason = check(xlen, without=dependency)
    assert not valid
    assert "extension Smgeien requirements" in reason
