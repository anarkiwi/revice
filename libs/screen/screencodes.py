"""Emit the ASCII of each screen code in the capitals and graphics set, from retrochipformat."""

import json

from retrochipformat.petscii import SCREEN, ascii_table

TABLE = ascii_table(SCREEN["upper"])
for start in range(0, 128, 32):
    print(f"    {json.dumps(TABLE[start : start + 32])}")
