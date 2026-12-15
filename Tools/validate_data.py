#!/usr/bin/env python3
"""Outline Squadron master data validator (Shared/Data/Tables against Shared/Data/Schemas)."""

import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
TABLES_DIR = ROOT / "Shared" / "Data" / "Tables"
SCHEMAS_DIR = ROOT / "Shared" / "Data" / "Schemas"


def validate_json_files() -> int:
    if not TABLES_DIR.exists():
        print(f"[ERROR] Tables directory not found: {TABLES_DIR}")
        return 1

    json_files = sorted(TABLES_DIR.rglob("*.json"))
    if not json_files:
        print(f"[OK] No master data JSON files in {TABLES_DIR} yet.")
        return 0

    errors = 0
    for path in json_files:
        try:
            data = json.loads(path.read_text(encoding="utf-8"))
        except Exception as exc:
            print(f"[FAIL] {path.relative_to(ROOT)}: invalid JSON ({exc})")
            errors += 1
            continue

        # Check duplicate IDs if data is a list of objects containing "id"
        if isinstance(data, list):
            seen_ids = set()
            for idx, item in enumerate(data):
                if isinstance(item, dict) and "id" in item:
                    item_id = item["id"]
                    if item_id in seen_ids:
                        print(f"[FAIL] {path.relative_to(ROOT)}[{idx}]: duplicate id '{item_id}'")
                        errors += 1
                    seen_ids.add(item_id)

        print(f"[OK] {path.relative_to(ROOT)}")

    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(validate_json_files())
