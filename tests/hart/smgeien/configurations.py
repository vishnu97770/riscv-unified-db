# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Write the configurations that test_smgeien.cpp runs, into the directory given."""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).parents[3]
sys.path.insert(0, str(ROOT))

from tests.python.architecture.test_smgeien import configuration

# MGEILEN decides which bits of mgeien are writable, and GEILEN which bits of hgeip and hgeie
# are implemented. MGEILEN is larger when another supervisor interrupt domain has more files.
CONFIGURATIONS = {
    "rv32-m1": (32, 1, 1),
    "rv32-m31": (32, 31, 5),
    "rv64-m0": (64, 0, 0),
    "rv64-m31": (64, 31, 0),
    "rv64-m63": (64, 63, 63),
    # H without Smgeien
    "rv32-h5": (32, None, 5),
}

output = Path(sys.argv[1])
output.mkdir(parents=True, exist_ok=True)
for name, (xlen, mgeilen, geilen) in CONFIGURATIONS.items():
    data = configuration(xlen, mgeilen=mgeilen or 0, geilen=geilen).to_dict()
    if mgeilen is None:
        data["implemented_extensions"] = [
            extension
            for extension in data["implemented_extensions"]
            if extension["name"] != "Smgeien"
        ]
        del data["params"]["MGEILEN"]
    data["name"] = name
    # The generated hart does not compile when this is 0.
    data["params"]["VMID_WIDTH"] = 1
    if xlen == 32:
        # The generated RV32 hart does not compile with the 34 bits this configuration has.
        data["params"]["PHYS_ADDR_WIDTH"] = 32
    (output / f"{name}.yaml").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
