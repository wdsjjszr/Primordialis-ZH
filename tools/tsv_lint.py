#!/usr/bin/env python3
"""Check the Chinese TSV against the pinned English game table."""
from __future__ import annotations

import argparse
import re
import sys
from collections import Counter
from pathlib import Path

PLACEHOLDER = re.compile(r"%(?:\d+\$)?[-+#0 ]*(?:\d+|\*)?(?:\.(?:\d+|\*))?[diuoxXfFeEgGaAcsp](?![A-Za-z])|\{[A-Za-z_][A-Za-z0-9_]*\}")
CJK = re.compile(r"[\u3400-\u9fff\uf900-\ufaff]")
RISKY_WRAP = re.compile(r"(?<![\\])(?:\([^\n)]*\)|\d+\.\d+|\[[^\n\]]*\])")


def load(path: Path) -> dict[str, list[str]]:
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


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--english", type=Path, default=Path("translations/translations_en_source.tsv"))
    parser.add_argument("--baseline", type=Path, default=Path("translations/translations_en_source.tsv"))
    parser.add_argument("--localized", type=Path, default=Path("translations/translations_zh_CN.tsv"))
    args = parser.parse_args()

    try:
        english = load(args.english)
        baseline = load(args.baseline)
        localized = load(args.localized)
    except (OSError, ValueError, UnicodeError) as error:
        print(error, file=sys.stderr)
        return 2

    failed = False
    missing = sorted(english.keys() - localized.keys())
    extra = sorted(localized.keys() - english.keys())
    if missing:
        failed = True
        print(f"ERROR: {len(missing)} missing keys: {', '.join(missing[:30])}")
    if extra:
        failed = True
        print(f"ERROR: {len(extra)} unknown keys: {', '.join(extra[:30])}")

    changed_source = {key for key in english.keys() & baseline.keys() if english[key] != baseline[key]}
    added_source = english.keys() - baseline.keys()
    removed_source = baseline.keys() - english.keys()
    if changed_source or added_source or removed_source:
        failed = True
        print(f"ERROR: English source differs from the pinned baseline: {len(changed_source)} changed, "
              f"{len(added_source)} added, {len(removed_source)} removed")
        for key in sorted(changed_source | added_source | removed_source)[:20]:
            print(f"  {key}: baseline={baseline.get(key)!r}; current={english.get(key)!r}")

    placeholder_errors = []
    for key in english.keys() & localized.keys():
        source_tokens = Counter(PLACEHOLDER.findall(english[key][1]))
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
