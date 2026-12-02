#!/usr/bin/env python3
"""Report observed DRM client totals, never Android PSS or physical usage."""
import argparse
import json
import re
from pathlib import Path


def parse(text):
    fields = {}
    for line in text.splitlines():
        key, sep, value = line.partition(":")
        if sep and key.startswith("drm-"):
            if key in fields:
                raise ValueError("duplicate field: " + key)
            fields[key] = value.strip()
    if fields.get("drm-driver") != "panfrost":
        return None
    cid = fields.get("drm-client-id", "")
    if not re.fullmatch(r"[0-9]+", cid):
        raise ValueError("missing or invalid client id")
    values = {}
    for key, value in fields.items():
        if not key.startswith(("drm-total-", "drm-shared-", "drm-resident-",
                               "drm-purgeable-", "drm-active-", "drm-memory-")):
            continue
        m = re.fullmatch(r"([0-9]+)(?:\s+(KiB|MiB))?", value)
        if not m:
            raise ValueError("invalid byte count: " + key)
        values[key] = int(m[1]) * {None: 1, "KiB": 1024, "MiB": 1048576}[m[2]]
    return cid, values


def scan(directory):
    clients, errors = {}, []
    for path in sorted(directory.iterdir()):
        if not path.name.isdecimal():
            continue
        try:
            with path.open() as stream:
                text = stream.read(65537)
            if len(text) > 65536:
                raise ValueError("fdinfo too large")
            item = parse(text)
            if item is None:
                continue
            cid, values = item
            entry = clients.setdefault(cid, {"fds": [], "observations": []})
            entry["fds"].append(path.name)
            if values not in entry["observations"]:
                entry["observations"].append(values)
        except (OSError, ValueError) as exc:
            errors.append({"fd": path.name, "error": str(exc)})
    return {"clients": clients, "errors": errors,
            "scope": "diagnostic only; no cross-client aggregation, PSS or CPU-overlap correction"}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fdinfo", type=Path, help="captured /proc/PID/fdinfo directory")
    args = parser.parse_args()
    try:
        result = scan(args.fdinfo)
    except OSError as exc:
        parser.exit(1, str(exc) + "\n")
    print(json.dumps(result, indent=2, sort_keys=True))
    raise SystemExit(bool(result["errors"]))
