"""Add pending artist mains to a private catalog; never synthesize a native preset.

Shared with Skell Preset and SkellCore. This is build/publishing tooling only.
Photo links are research leads, not permission to fetch or distribute artwork.
"""
import argparse
import copy
import json
import re
from pathlib import Path
from urllib.parse import urlsplit

ID = re.compile(r"[a-z0-9][a-z0-9_-]{0,63}\Z")


def registry():
    obj = json.loads(Path(__file__).with_name("artist_main_registry.json").read_text(encoding="utf-8"))
    if obj.get("schema") != 1 or not isinstance(obj.get("entries"), list):
        raise ValueError("invalid artist registry")
    seen = set()
    for row in obj["entries"]:
        for field in ("id", "artist_id"):
            if not ID.fullmatch(row[field]):
                raise ValueError("invalid stable ID")
        if row["id"] in seen:
            raise ValueError("duplicate preset ID")
        seen.add(row["id"])
        for field in ("artist", "title", "reference"):
            if not row[field].strip() or len(row[field]) > 60 or any(ord(c) < 32 for c in row[field]):
                raise ValueError("invalid artist label")
        for url in row["profiles"] + ([row["artwork_candidate"]] if row["artwork_candidate"] else []):
            parsed = urlsplit(url)
            if parsed.scheme != "https" or not parsed.hostname or parsed.username or parsed.password:
                raise ValueError("invalid source URL")
    return obj["entries"]


def register(catalog):
    """Return a new catalog, or reject identity conflicts before any write."""
    if catalog.get("schema") != 1 or not all(isinstance(catalog.get(k), dict) for k in ("artists", "presets")):
        raise ValueError("unsupported private catalog")
    result = copy.deepcopy(catalog)
    for row in registry():
        aid, pid = row["artist_id"], row["id"]
        artist = result["artists"].setdefault(aid, {"name": row["artist"]})
        if artist.get("name") != row["artist"]:
            raise ValueError("artist identity conflict: " + aid)
        expected = {"artist_id": aid, "name": row["title"], "category": "main"}
        existing = result["presets"].setdefault(pid, {**expected, "pair": pid.removesuffix("_main"), "revisions": []})
        if any(existing.get(k) != v for k, v in expected.items()):
            raise ValueError("preset identity conflict: " + pid)
        if not isinstance(existing.get("revisions"), list):
            raise ValueError("invalid revision history: " + pid)
    return result


def ready_artist_ids(catalog):
    """Pending entries do not require artwork and cannot appear as playable presets."""
    return {entry["artist_id"] for entry in catalog["presets"].values() if entry.get("latest")}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("catalog", type=Path, help="Existing private catalog.json")
    parser.add_argument("output", type=Path, help="New catalog JSON; never overwrite")
    args = parser.parse_args()
    old = json.loads(args.catalog.read_text(encoding="utf-8"))
    new = register(old)
    with args.output.open("x", encoding="utf-8") as out:
        out.write(json.dumps(new, ensure_ascii=False, indent=2, allow_nan=False) + "\n")
    print(f"Registered {len(registry())} artist mains; native revisions unchanged")


if __name__ == "__main__":
    main()
