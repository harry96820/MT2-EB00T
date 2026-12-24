#!/usr/bin/env python3
"""
Scans a user's own legally obtained WMMT1 (Sega Chihiro) extracted game folder
and writes manifest.json listing file paths, sizes, extensions, and 4-byte headers.
Contains zero copyrighted data and does not bypass DRM.
"""
import argparse, json, os
from collections import Counter

def main():
    ap = argparse.ArgumentParser(description="Inspect a user's extracted WMMT1 game folder")
    ap.add_argument("game_dir", help="Path to your extracted WMMT1 folder")
    ap.add_argument("--out", default="manifest.json", help="Output JSON report path")
    args = ap.parse_args()

    if not os.path.isdir(args.game_dir):
        raise SystemExit(f"Folder not found: {args.game_dir}")

    files = []
    ext_counts = Counter()
    total_bytes = 0

    for root, _, fnames in os.walk(args.game_dir):
        for fn in sorted(fnames):
            full = os.path.join(root, fn)
            rel = os.path.relpath(full, args.game_dir).replace("\\", "/")
            sz = os.path.getsize(full)
            ext = os.path.splitext(fn)[1].lower() or "<none>"
            ext_counts[ext] += 1
            total_bytes += sz
            try:
                with open(full, "rb") as f:
                    magic = f.read(4).hex().upper()
            except OSError:
                magic = ""
            files.append({"path": rel, "size": sz, "ext": ext, "magic4": magic})

    report = {
        "source_dir": os.path.abspath(args.game_dir),
        "file_count": len(files),
        "total_bytes": total_bytes,
        "extensions": dict(ext_counts.most_common()),
        "files": files,
    }
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2)

    print(f"Scanned {len(files)} files ({total_bytes / (1024*1024):.1f} MB) -> {args.out}")
    print("Top extensions:", dict(ext_counts.most_common(10)))

if __name__ == "__main__":
    main()
