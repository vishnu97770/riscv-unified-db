# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Write the configurations that test_smsdia.cpp runs, into the directory given."""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).parents[3]
sys.path.insert(0, str(ROOT))

from tests.python.architecture.test_smsdia import MSDEI, configuration

SEI = 9
# The number of supervisor interrupt domains decides which enable bits are writable.
# 33 is the first that needs msideieh, and 64 is the most that SIDN can select.
CONFIGURATIONS = {
    "rv32-d33": (32, 33),
    "rv32-d64": (32, 64),
    "rv64-d1": (64, 1),
    "rv64-d64": (64, 64),
}

output = Path(sys.argv[1])
output.mkdir(parents=True, exist_ok=True)
CHOSEN = {
    name: configuration(xlen, domains=domains, delegatable={SEI, MSDEI})
    for name, (xlen, domains) in CONFIGURATIONS.items()
}
# Smsd alone: msdcfg is there, and SIDN is not.
CHOSEN["rv64-smsd"] = configuration(
    64, smsdia=False, delegatable={SEI}, extensions=[["Smsd", "0.9.0"]]
)
for name, chosen in CHOSEN.items():
    data = chosen.to_dict()
    data["name"] = name
    data["params"]["SEI_INTR_IMPL"] = True
    if name.startswith("rv32"):
        # The generated RV32 hart does not compile with the 34 bits this configuration has.
        data["params"]["PHYS_ADDR_WIDTH"] = 32
    (output / f"{name}.yaml").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
