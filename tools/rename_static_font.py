from __future__ import annotations

import argparse
from pathlib import Path

from fontTools.ttLib import TTFont

NAMES = {
    1: "Primordialis Sans",
    2: "Semibold",
    3: "Primordialis Sans; modified from Adobe Source Han Sans SC VF",
    4: "Primordialis Sans Semibold",
    6: "PrimordialisSans-Semibold",
    16: "Primordialis Sans",
    17: "Semibold",
    18: "Primordialis Sans Semibold",
    21: "Primordialis Sans",
    22: "Semibold",
}


def main() -> None:
    parser = argparse.ArgumentParser(description="Rename the modified static font's primary family names.")
    parser.add_argument("font", type=Path)
    path = parser.parse_args().font
    font = TTFont(path)
    name_table = font["name"]
    for name_id, value in NAMES.items():
        name_table.names = [record for record in name_table.names if record.nameID != name_id]
        name_table.setName(value, name_id, 3, 1, 0x409)
    font.save(path)


if __name__ == "__main__":
    main()
