#!/usr/bin/env python3
import argparse
import glob
import json
import os
import re


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True, help="StarRailData root (has Config/LevelOutput)")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    floors, maps = {}, {}
    for path in sorted(glob.glob(os.path.join(args.data, "Config", "LevelOutput", "RuntimeFloor", "P*_F*.json"))):
        match = re.search(r"P\d+_F(\d+)\.json$", path)
        if not match:
            continue
        with open(path, encoding="utf-8") as fh:
            navmap = json.load(fh).get("NavmapConfigPath", "")
        map_path = os.path.join(args.data, navmap)
        if not navmap or not os.path.isfile(map_path):
            continue
        if map_path not in maps:
            with open(map_path, encoding="utf-8") as fh:
                info = json.load(fh)
            maps[map_path] = sorted({section.get("ID", 0)
                                     for area in info.get("AreaList", [])
                                     for section in area.get("MinimapVolume", {}).get("Sections", [])})
        if maps[map_path]:
            floors[match.group(1)] = maps[map_path]

    with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
        json.dump({"floors": floors}, fh, indent=1, sort_keys=True)
        fh.write("\n")
    print(f"{sum(len(v) for v in floors.values())} sections for {len(floors)} floors")


if __name__ == "__main__":
    main()
