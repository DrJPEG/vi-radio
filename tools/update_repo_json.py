#!/usr/bin/env python3
"""Regenerate the release-specific fields of the repo-root repo.json catalog.

Updates the single payload with id "vi-radio" (filename, url, version,
last_update, checksum) for a new release, leaving every other field and the
file's formatting (UTF-8, LF, 2-space indent, trailing newline) untouched.

Usage:
    python tools/update_repo_json.py vi-radio-v1.1.0.elf v1.1.0
    python tools/update_repo_json.py vi-radio-v1.1.0.elf v1.1.0 --check

Exit codes: 0 ok, 1 --check mismatch, 2 usage/input error.
No third-party dependencies (stdlib only).
"""
from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import re
import sys
from pathlib import Path
from urllib.parse import quote

PAYLOAD_ID = "vi-radio"
DOWNLOAD_BASE = "https://github.com/DrJPEG/vi-radio/releases/download"
TAG_RE = re.compile(r"^v\d+\.\d+\.\d+([-.+][0-9A-Za-z.+-]+)?$")
DATE_RE = re.compile(r"^\d{4}-\d{2}-\d{2}$")
DEFAULT_REPO_JSON = Path(__file__).resolve().parent.parent / "repo.json"
FIELDS = ("filename", "url", "version", "last_update", "checksum")


def fail(msg: str) -> int:
    print(f"error: {msg}", file=sys.stderr)
    return 2


def main(argv):
    ap = argparse.ArgumentParser(description="Regenerate release fields in repo.json")
    ap.add_argument("elf", help="path to the built release ELF (basename is used)")
    ap.add_argument("tag", help="release tag, e.g. v1.1.0")
    ap.add_argument("--date", default=None, help="YYYY-MM-DD (default: today's UTC date)")
    ap.add_argument("--check", action="store_true", help="compare only; do not write")
    ap.add_argument("--repo-json", type=Path, default=DEFAULT_REPO_JSON,
                    help="path to repo.json (default: repo root, next to tools/)")
    args = ap.parse_args(argv)

    elf = Path(args.elf)
    if not elf.is_file():
        return fail(f"ELF not found or not a file: {elf}")
    if not TAG_RE.match(args.tag):
        return fail(f"bad tag {args.tag!r} (expected vMAJOR.MINOR.PATCH, e.g. v1.1.0)")
    date = args.date or datetime.datetime.now(datetime.timezone.utc).date().isoformat()
    if not DATE_RE.match(date):
        return fail(f"bad --date {date!r} (expected YYYY-MM-DD)")

    try:
        data = json.loads(args.repo_json.read_bytes().decode("utf-8"))
    except OSError as exc:
        return fail(f"cannot read {args.repo_json}: {exc}")
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        return fail(f"invalid JSON in {args.repo_json}: {exc}")

    payloads = data.get("payloads")
    matches = ([p for p in payloads if isinstance(p, dict) and p.get("id") == PAYLOAD_ID]
               if isinstance(payloads, list) else [])
    if len(matches) != 1:
        return fail(f"expected exactly one payload id {PAYLOAD_ID!r} in "
                    f"{args.repo_json}, found {len(matches)}")

    payload = matches[0]
    filename = elf.name
    values = {
        "filename": filename,
        "url": f"{DOWNLOAD_BASE}/{args.tag}/{quote(filename)}",
        "version": args.tag,
        "last_update": date,
        "checksum": hashlib.sha256(elf.read_bytes()).hexdigest(),
    }
    changes = [(k, payload.get(k), v) for k, v in values.items() if payload.get(k) != v]

    print(f"tag:      {args.tag}")
    print(f"filename: {filename}")
    print(f"url:      {values['url']}")
    print(f"checksum: {values['checksum']}")
    print(f"date:     {date}")

    if args.check:
        if not changes:
            print("--check: repo.json is up to date")
            return 0
        for key, old, new in changes:
            print(f"--check: {key}: {old!r} -> {new!r}")
        return 1

    payload.update(values)
    out = json.dumps(data, indent=2, ensure_ascii=False) + "\n"
    args.repo_json.write_bytes(out.encode("utf-8"))
    print("repo.json updated")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
