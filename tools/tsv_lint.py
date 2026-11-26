#!/usr/bin/env python3
"""Check the Chinese TSV against the key/hash/placeholder baseline (and optional raw English TSV)."""
from __future__ import annotations

import argparse
import hashlib
import re
import sys
from collections import Counter
from dataclasses import dataclass
from pathlib import Path

PLACEHOLDER = re.compile(
    r"%(?:\d+\$)?[-+#0 ]*(?:\d+|\*)?(?:\.(?:\d+|\*))?[diuoxXfFeEgGaAcsp](?![A-Za-z])"
    r"|\{[A-Za-z_][A-Za-z0-9_]*\}"
)
CJK = re.compile(r"[\u3400-\u9fff\uf900-\ufaff]")
RISKY_WRAP = re.compile(r"(?<![\\])(?:\([^\n)]*\)|\d+\.\d+|\[[^\n\]]*\])")


@dataclass(frozen=True)
class BaselineEntry:
    row_hash: str
    placeholders: tuple[str, ...]


def row_digest(row: list[str]) -> str:
    return hashlib.sha256("\t".join(row).encode("utf-8")).hexdigest()[:16]


def load_tsv(path: Path) -> dict[str, list[str]]:
    rows: dict[str, list[str]] = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for line_number, line in enumerate(stream, 1):
            row = line.rstrip("\r\n").split("\t")
            if row == [""]:
                continue
            if len(row) < 2:
                raise ValueError(f"{path}:{line_number}: expected at least 2 TSV columns")
            key = row[0]
            if key in rows:
                raise ValueError(f"{path}:{line_number}: duplicate key {key!r}")
            rows[key] = row
    return rows


def load_baseline_meta(path: Path) -> dict[str, BaselineEntry]:
    entries: dict[str, BaselineEntry] = {}
    with path.open(encoding="utf-8-sig", newline="") as stream:
        for line_number, raw_line in enumerate(stream, 1):
            line = raw_line.rstrip("\r\n")
            if not line or line.startswith("#"):
                continue
            parts = line.split("\t")
            if len(parts) not in (2, 3):
                raise ValueError(f"{path}:{line_number}: expected 2 or 3 columns in baseline metadata")
            key = parts[0]
            digest = parts[1]
            tokens = tuple(parts[2].split(" ")) if len(parts) == 3 and parts[2] else ()
            if key in entries:
                raise ValueError(f"{path}:{line_number}: duplicate baseline key {key!r}")
            entries[key] = BaselineEntry(row_hash=digest, placeholders=tokens)
    return entries


def write_baseline_meta(english_rows: dict[str, list[str]], output_path: Path) -> None:
    lines = ["# key\tsha256_16\tplaceholders"]
    for key, row in english_rows.items():
        digest = row_digest(row)
        tokens = " ".join(PLACEHOLDER.findall(row[1]))
        lines.append(f"{key}\t{digest}\t{tokens}")
    output_path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--baseline", type=Path, default=Path("translations/en_baseline_meta.tsv"))
    parser.add_argument("--english", type=Path, default=None,
                        help="Optional path to the game's data/translations.tsv for update diffing")
    parser.add_argument("--localized", type=Path, default=Path("translations/translations_zh_CN.tsv"))
    parser.add_argument("--write-baseline", type=Path, default=None,
                        help="Write metadata baseline from --english to the given path and exit")
    args = parser.parse_args()

    try:
        if args.write_baseline is not None:
            if args.english is None:
                raise ValueError("--write-baseline requires --english <path/to/translations.tsv>")
            english_for_write = load_tsv(args.english)
            write_baseline_meta(english_for_write, args.write_baseline)
            print(f"Wrote baseline metadata ({len(english_for_write)} keys) to {args.write_baseline}")
            return 0

        baseline = load_baseline_meta(args.baseline)
        english = load_tsv(args.english) if args.english is not None else None
        localized = load_tsv(args.localized)
    except (OSError, ValueError, UnicodeError) as error:
        print(error, file=sys.stderr)
        return 2

    failed = False
    reference_keys = english.keys() if english is not None else baseline.keys()
    missing = sorted(reference_keys - localized.keys())
    extra = sorted(localized.keys() - reference_keys)
    if missing:
        failed = True
        print(f"ERROR: {len(missing)} missing keys: {', '.join(missing[:30])}")
    if extra:
        failed = True
        print(f"ERROR: {len(extra)} unknown keys: {', '.join(extra[:30])}")

    if english is not None:
        changed_source = {
            key for key in english.keys() & baseline.keys()
            if row_digest(english[key]) != baseline[key].row_hash
        }
        added_source = english.keys() - baseline.keys()
        removed_source = baseline.keys() - english.keys()
        if changed_source or added_source or removed_source:
            failed = True
            print(f"ERROR: English source differs from the pinned baseline: {len(changed_source)} changed, "
                  f"{len(added_source)} added, {len(removed_source)} removed")
            for key in sorted(changed_source | added_source | removed_source)[:20]:
                print(f"  {key}: current={english.get(key)!r}")

    placeholder_errors = []
    for key in reference_keys & localized.keys():
        source_tokens = (
            Counter(PLACEHOLDER.findall(english[key][1]))
            if english is not None
            else Counter(baseline[key].placeholders)
        )
        translated_tokens = Counter(PLACEHOLDER.findall(localized[key][1]))
        if source_tokens != translated_tokens:
            placeholder_errors.append((key, source_tokens, translated_tokens))
    if placeholder_errors:
        failed = True
        print(f"ERROR: placeholder mismatch in {len(placeholder_errors)} keys")
        for key, source_tokens, translated_tokens in placeholder_errors[:20]:
            print(f"  {key}: source={dict(source_tokens)} translation={dict(translated_tokens)}")

    wrap_warnings = [key for key, fields in localized.items()
                     if CJK.search(fields[1]) and RISKY_WRAP.search(fields[1])]
    for key in wrap_warnings:
        print(f"WARN: review half-width punctuation or decimal in wrapped CJK text: {key}")
    print(f"OK: {len(localized)} localized keys; {len(placeholder_errors)} placeholder errors; "
          f"{len(wrap_warnings)} line-break review warnings")
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
