#!/usr/bin/env python3
"""Builds resources/Anchor.json, where each map entrance puts the player, from the game's level data.

The rule is the client's: the entrance's own StartGroupID/StartAnchorID when it names one, otherwise
the floor's start group (GroupInstanceList[StartGroupIndex]) and StartAnchorID, otherwise the first
anchor on the floor. When the data cannot give the anchor the entrance names (its floor or group is
missing), the entry the old file had is kept, and only without one does the fallback stand.

Run it again after updating the data, e.g.
    py tools/gen_anchors.py --data <StarRailData> --excel resources/excel-4.6.51 --out resources/Anchor.json
"""
import argparse
import json
import os
import sys


def load(path):
    with open(path, encoding="utf-8") as fh:
        return json.load(fh)


def rows_of(doc):
    if isinstance(doc, list):
        return doc
    for value in doc.values():
        if isinstance(value, list):
            return value
    return []


def entrances(paths):
    out = {}
    for path in paths:
        if not os.path.exists(path):
            continue
        for row in rows_of(load(path)):
            if isinstance(row, dict) and row.get("ID"):
                out[row["ID"]] = row
    return out


def milli(value):
    return int(round((value or 0) * 1000))


def point(anchor):
    return {"ID": anchor.get("ID", 0),
            "pos": {"x": milli(anchor.get("PosX")), "y": milli(anchor.get("PosY")), "z": milli(anchor.get("PosZ"))},
            "rot": {"x": milli(anchor.get("RotX")), "y": milli(anchor.get("RotY")), "z": milli(anchor.get("RotZ"))}}


class Level:
    def __init__(self, root):
        self.root = root
        self.floors = {}
        self.groups = {}

    def floor(self, plane, floor):
        key = (plane, floor)
        if key not in self.floors:
            path = os.path.join(self.root, "Config", "LevelOutput", "RuntimeFloor", f"P{plane}_F{floor}.json")
            self.floors[key] = load(path) if os.path.exists(path) else None
        return self.floors[key]

    def anchors(self, info, group_id):
        for group in info.get("GroupInstanceList", []):
            if group.get("ID") != group_id:
                continue
            path = os.path.join(self.root, group.get("GroupPath", ""))
            if path not in self.groups:
                self.groups[path] = load(path).get("AnchorList", []) if os.path.exists(path) else []
            return self.groups[path]
        return []

    def start(self, entrance):
        """(anchor, exact): exact is False when the anchor is a fallback for one the data lacks"""
        info = self.floor(entrance.get("PlaneID"), entrance.get("FloorID"))
        if info is None:
            return None, False
        groups = info.get("GroupInstanceList", [])
        index = info.get("StartGroupIndex", 0)
        floor_group = groups[index].get("ID") if 0 <= index < len(groups) else None
        tries = []
        if entrance.get("StartAnchorID"):
            tries.append((entrance.get("StartGroupID"), entrance["StartAnchorID"]))
        tries.append((floor_group, info.get("StartAnchorID", 0)))
        for i, (group_id, anchor_id) in enumerate(tries):
            for anchor in self.anchors(info, group_id):
                if anchor.get("ID") == anchor_id:
                    return anchor, i == 0
        for group in groups:
            found = self.anchors(info, group.get("ID"))
            if found:
                return found[0], False
        return None, False


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", required=True, help="StarRailData root (has Config/LevelOutput and ExcelOutput)")
    ap.add_argument("--excel", action="append", default=[],
                    help="more folders with a MapEntrance.json; later ones win (newer builds)")
    ap.add_argument("--out", required=True)
    args = ap.parse_args()

    sources = [os.path.join(args.data, "ExcelOutput", "MapEntrance.json")]
    sources += [os.path.join(folder, "MapEntrance.json") for folder in args.excel]
    table = entrances(sources)
    if not table:
        sys.exit("no MapEntrance.json found")

    old = {}
    if os.path.exists(args.out):
        old = {row["entryID"]: row for row in rows_of(load(args.out)) if isinstance(row, dict) and "entryID" in row}

    level = Level(args.data)
    rows, resolved, kept, missing = [], 0, 0, []
    for entry_id in sorted(table):
        anchor, exact = level.start(table[entry_id])
        if not exact and entry_id in old:
            rows.append(old[entry_id])
            kept += 1
        elif anchor is not None:
            rows.append({"entryID": entry_id, "anchor": [point(anchor)]})
            resolved += 1
        elif entry_id in old:
            rows.append(old[entry_id])
            kept += 1
        else:
            missing.append(entry_id)

    with open(args.out, "w", encoding="utf-8", newline="\n") as fh:
        json.dump({"anchor_config": rows}, fh, indent=1)
        fh.write("\n")
    print(f"{resolved} entrances from the level data, {kept} kept from the old file, "
          f"{len(missing)} with no anchor anywhere")
    if missing:
        print("no anchor:", " ".join(map(str, missing)))


if __name__ == "__main__":
    main()
