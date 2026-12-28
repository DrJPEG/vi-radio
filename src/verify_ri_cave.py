#!/usr/bin/env python3
"""verify_ri_cave.py - build-integrity guard: generated cave headers must never silently lag the source.

Checks (exit 1 on any mismatch):
  1. src/game/01.002.001/ri_cave.h and src/game/01.003.001/ri_cave.h are both at least
     as new as src/radioinject/ri.c (gen_ri_cave_h.ps1 regenerates both from ri.c).
  2. src/cover_worker_cave.h is at least as new as src/radioinject/cover_worker.c.

Usage: python verify_ri_cave.py
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

VERSIONS = ("01.002.001", "01.003.001")

def die(msg):
    print("FAIL: " + msg)
    sys.exit(1)

def get_mtime(path):
    try:
        return os.path.getmtime(path)
    except OSError:
        return 0

def main():
    ri_c_src = os.path.join(HERE, "radioinject", "ri.c")

    ri_c_mtime = get_mtime(ri_c_src)
    if ri_c_mtime == 0:
        die(f"source not found: {ri_c_src}")

    # Check 1: each per-version ri_cave.h is fresh vs the shared ri.c source.
    for ver in VERSIONS:
        ri_cave_h = os.path.join(HERE, "game", ver, "ri_cave.h")
        ri_h_mtime = get_mtime(ri_cave_h)
        if ri_h_mtime == 0:
            die(f"generated header not found: {ri_cave_h}")
        if ri_h_mtime < ri_c_mtime:
            die(f"{ri_cave_h} is stale (generated {ri_h_mtime:.0f} < source {ri_c_mtime:.0f}); rebuild required")
        print(f"PASS: {os.path.relpath(ri_cave_h, HERE)} is fresh "
              f"(generated {ri_h_mtime:.0f} >= source {ri_c_mtime:.0f})")

    # Check 2: cover_worker_cave.h freshness vs cover_worker.c.
    cw_src = os.path.join(HERE, "radioinject", "cover_worker.c")
    cw_cave_h = os.path.join(HERE, "cover_worker_cave.h")
    cw_c_mtime = get_mtime(cw_src)
    if cw_c_mtime == 0:
        die(f"source not found: {cw_src}")
    cw_h_mtime = get_mtime(cw_cave_h)
    if cw_h_mtime == 0:
        die(f"generated header not found: {cw_cave_h}")
    if cw_h_mtime < cw_c_mtime:
        die(f"cover_worker_cave.h is stale (generated {cw_h_mtime:.0f} < source {cw_c_mtime:.0f}); rebuild required")
    print(f"PASS: cover_worker_cave.h is fresh (generated {cw_h_mtime:.0f} >= source {cw_c_mtime:.0f})")

    print("All freshness checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
