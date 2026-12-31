# Copyright (c) V Vishnu
# SPDX-License-Identifier: BSD-3-Clause-Clear

"""Write the configurations that test_smijt.cpp runs, into the directory given."""

import json
import sys
from pathlib import Path

ROOT = Path(__file__).parents[3]
sys.path.insert(0, str(ROOT))

from tests.python.architecture.test_smijt import configuration

# The least alignment, a larger one, and a SHAMT with one legal value, which is read-only.
CONFIGURATIONS = {
    "rv32-a64": (32, {"alignment": 64, "shamts": (0, 1, 2, 3)}),
    "rv64-a4096": (64, {"alignment": 4096, "shamts": (0, 3)}),
    "rv64-s2": (64, {"alignment": 64, "shamts": (2,)}),
    "rv64-none": (64, {"smijt": False}),
}

output = Path(sys.argv[1])
output.mkdir(parents=True, exist_ok=True)
for name, (xlen, options) in CONFIGURATIONS.items():
    data = configuration(xlen, **options).to_dict()
    data["name"] = name
    # An illegal write of mtvec keeps the old value, so the tests can tell that it was illegal.
    data["params"]["MTVEC_ILLEGAL_WRITE_BEHAVIOR"] = "retain"
    if xlen == 32:
        # The generated RV32 hart does not compile with the 34 bits this configuration has.
        data["params"]["PHYS_ADDR_WIDTH"] = 32
    (output / f"{name}.yaml").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
