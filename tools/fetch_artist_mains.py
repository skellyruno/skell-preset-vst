"""Acquire only the four curated artist-profile reference images into a local cache.
Run on a publishing workstation or isolated artwork acquisition runner.
Never add the output to Git or treat public profile URLs as a release license.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
from artist_artwork import prepare_artwork, atomic
from artist_main_registry import registry

def acquire(output):
    if output.exists():
        raise ValueError("use a new output directory")
    rows = registry()
    artists = {r["artist_id"]: {"name": r["artist"]} for r in rows}
    output.mkdir(parents=True)
    art = prepare_artwork(output, {"artists": artists}, output / "cache", required=False)
    manifest = []
    for row in art:
        data = base64.b64decode(row["payload"], validate=True)
        if hashlib.sha256(data).hexdigest() != row["sha256"]:
            raise ValueError("artwork hash mismatch")
        atomic(output / (row["artistId"] + ".png"), data)
        manifest.append({k: v for k, v in row.items() if k != "payload"})
        print(row["artistId"], row["sha256"], len(data), flush=True)
    missing = sorted(set(artists) - {r["artistId"] for r in art})
    atomic(output / "manifest.json", (json.dumps({"schema": 1, "reference_only": True, "artwork": manifest, "missing": missing}, indent=2) + "\n").encode())
    print("Missing:", missing, flush=True)
    return len(art)

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("output", type=Path)
    args = p.parse_args()
    acquire(args.output)
