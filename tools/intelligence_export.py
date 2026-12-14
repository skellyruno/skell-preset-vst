"""Export experimental seeds as native-schema .skellpreset ZIP archives."""
from __future__ import annotations
import argparse
import json
import math
from pathlib import Path
import zipfile

SUPPORTED = {1, 2, 3, 4, 5, 6, 7, 11, 16, 19, 20}

def number(value, low, high):
    return type(value) in (int, float) and math.isfinite(value) and low <= value <= high

def validate(candidate):
    if not isinstance(candidate, dict) or candidate.get("approval") != "experimental-unrendered" or candidate.get("requiresMeasuredRender") is not True:
        raise ValueError("Only experimental unrendered seeds are accepted")
    d = candidate.get("document")
    if not isinstance(d, dict) or d.get("schemaVersion") != 2 or d.get("bank") != "Intelligence Experiments":
        raise ValueError("Invalid experimental document")
    for key, limit in (("name", 96), ("author", 96), ("bank", 64)):
        value = d.get(key)
        if not isinstance(value, str) or not value or len(value) > limit or "\0" in value:
            raise ValueError("Invalid identity")
    count = d.get("activeSlotCount")
    if type(count) is not int or not 10 <= count <= 16:
        raise ValueError("Invalid rack size")
    g = d.get("globals")
    if not isinstance(g, dict) or type(g.get("mode")) is not int or g["mode"] != 1 or not number(g.get("inputDb"), -24, 24) or not number(g.get("outputDb"), -24, 0) or not number(g.get("mix"), 0, 1):
        raise ValueError("Invalid globals")
    if g.get("macros") != [.5] * 8:
        raise ValueError("Seeds require neutral macros")
    slots = d.get("chain")
    if not isinstance(slots, list) or len(slots) != 16:
        raise ValueError("Expected sixteen slots")
    used = set()
    empty_seen = False
    for i, s in enumerate(slots):
        if not isinstance(s, dict) or type(s.get("slotId")) is not int or s["slotId"] != i or type(s.get("type")) is not int or type(s.get("enabled")) is not bool:
            raise ValueError("Invalid slot identity")
        t = s["type"]
        if t == 0:
            empty_seen = True
            if s["enabled"]:
                raise ValueError("Empty slot enabled")
        else:
            if t not in SUPPORTED or t in used or empty_seen or i >= count or not s["enabled"]:
                raise ValueError("Unsupported, duplicate or inactive effect")
            used.add(t)
        p = s.get("params")
        if not number(s.get("wet"), 0, 1) or not isinstance(p, list) or len(p) != 16 or not all(number(x, 0, 1) for x in p):
            raise ValueError("Invalid normalized parameter")
    if not used:
        raise ValueError("Empty chain")
    return {"schemaVersion": 2, "name": d["name"], "author": d["author"], "bank": d["bank"],
            "activeSlotCount": count, "globals": {k: g[k] for k in ("mode","inputDb","mix","outputDb","macros")},
            "chain": [{k: s[k] for k in ("slotId","type","enabled","wet","params")} for s in slots]}

def export(candidate, target):
    d = validate(candidate)
    target = Path(target)
    if target.suffix != ".skellpreset":
        raise ValueError("Expected .skellpreset")
    raw = json.dumps(d, allow_nan=False, separators=(",", ":")).encode("utf-8")
    if len(raw) > 256 * 1024:
        raise ValueError("Document too large")
    with target.open("xb") as f:
        try:
            with zipfile.ZipFile(f, "w", compression=zipfile.ZIP_DEFLATED) as z:
                z.writestr("preset.json", raw)
        except Exception:
            f.close()
            target.unlink(missing_ok=True)
            raise
    return target

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("preview", type=Path)
    p.add_argument("candidate")
    p.add_argument("output", type=Path)
    p.add_argument("--experimental", action="store_true", required=True)
    a = p.parse_args()
    if a.preview.stat().st_size > 1_000_000:
        p.error("Preview too large")
    data = json.loads(a.preview.read_text(encoding="utf-8"))
    if not isinstance(data, dict) or data.get("coreCommit") != "24c93a408b3b7ff598fdcb2370fae8fef5d8867a" or data.get("ready") is not False or data.get("schema") != "skell.intelligence.preview":
        p.error("Expected pinned, unapproved preview")
    candidates = [c for c in data.get("parameterCandidates", []) if isinstance(c, dict) and c.get("id") == a.candidate]
    if len(candidates) != 1:
        p.error("Candidate not found or duplicate")
    print(export(candidates[0], a.output))

if __name__ == "__main__":
    main()
