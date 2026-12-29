"""Checks .recomp.json for recomp.fyi, from tools/check.py (step format) or alone:

    uv run --no-project python -I tools/check_recomp.py [<file>]

Rules from https://recomp.fyi/add and https://recomp.fyi/schema/v1.json (read on 2026-12-07). The board drops what it
cannot use without a word, so this says it.

Template: re-playbook/templates/tools/check_recomp.py (handbook 15), copied unchanged.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ALLOWED = set("""$schema game wikidata system type original project status targets toolchain approach started maintainers
    links mirrors launchers moved previously help tags notes""".split())
STATES = ("exploring", "in-progress", "playable", "released", "complete", "paused", "unknown")
LIMITS = {"game": 120, "project": 120, "approach": 200, "notes": 600}


def entries(value) -> list:
    """One entry or a list of them, without empty ones."""
    return [entry for entry in (value if isinstance(value, list) else [value]) if entry]


def problems(raw: bytes) -> list[str]:
    text = raw.decode("utf-8-sig")
    bad = []
    if len(raw) >= 8192:
        bad.append("8 KB or larger")
    # The board refuses the whole file when it names a ROM, an ISO or a source for them.
    if found := re.search(r"\b(roms?|isos?)\b", text, re.I):
        bad.append(f"mentions '{found[0]}': never ROM, ISO or where to get them")
    if found := re.search(r'<[A-Za-z][^>"]*>|SPIEL', text, re.I):
        bad.append(f"placeholder not replaced: {found[0]}")
    try:
        data = json.loads(text)
    except ValueError as error:
        return [*bad, f"not valid JSON: {error}"]
    if not isinstance(data, dict):
        return [*bad, "not a JSON object"]
    bad += [f"unknown field '{key}' (the board reads version, builds and lastCommit itself)"
            for key in data if key not in ALLOWED and not key.startswith("x-")]
    if not data.get("moved"):
        bad += [f"field '{key}' is missing" for key in ("game", "system", "type", "status") if not data.get(key)]
    bad += [f"type '{kind}' unknown (our rebuilds: port)"
            for kind in entries(data.get("type")) if kind not in ("recomp", "port", "decomp")]
    if data.get("status") and data["status"] not in STATES:
        bad.append(f"status '{data['status']}' unknown ({', '.join(STATES)})")
    if data.get("wikidata") and not re.fullmatch(r"Q[1-9][0-9]*", str(data["wikidata"])):
        bad.append("wikidata must be Q and a number")
    for person in entries(data.get("maintainers")):
        if not person.get("name"):
            bad.append("maintainers: name is missing")
        bad += [f"maintainers: no field '{key}' (link, not url)" for key in person if key not in ("name", "link")]
    for original in entries(data.get("original")):
        bad += [f"original: no field '{key}'" for key in original if key not in ("region", "revision", "serial", "sha1")]
        if original.get("sha1") and not re.fullmatch(r"[0-9a-fA-F]{40}", original["sha1"]):
            bad.append("original.sha1 is not a SHA1")
    bad += [f"{key} longer than {limit} characters (gets cut)"
            for key, limit in LIMITS.items() if len(str(data.get(key) or "")) > limit]
    return bad


def main(argv: list[str]) -> None:
    path = Path(argv[0]) if argv else Path(__file__).resolve().parent.parent / ".recomp.json"
    if not path.is_file():
        sys.exit(f"{path.name} is missing in the root folder (template re-playbook/templates/.recomp.json)")
    raw = path.read_bytes()
    if bad := problems(raw):
        sys.exit("\n  ".join([f"{path.name}:", *bad]))
    print(f"{path.name} is good (status {json.loads(raw.decode('utf-8-sig')).get('status')})")


if __name__ == "__main__":
    main(sys.argv[1:])
