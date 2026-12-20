"""Emit the C64 entries of the revice key table from vice-driver."""

from vice_driver.keys import MATRIX

for index, key in enumerate(MATRIX):
    row, column = divmod(index, 8)
    for name in key.names.split():
        print(f'    {{ "{name}", {row}, {column}, 0 }},')
