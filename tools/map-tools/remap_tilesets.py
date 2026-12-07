"""Keeps maps pointing at the same tiles after the tileset exporter re-packs its sheets.

`tilegen gametilesets` writes a game's generated sheets and `tilesets.index.json` (tile, prop and autotile name -> sheet
position). Adding a material, a variant or tone copies can move tiles that maps already use. Save the index before you
export, then run this with the old and the new index: every tile reference in the given JSON files (any object with
`tilesetId`, `srcTileX` and `srcTileY`, so map palettes and generator settings alike) that sat on an exporter-owned sheet
is looked up by name in the old index and moved to that name's place in the new one. References to sheets the exporter
does not own are left alone. Nothing is regenerated: only positions change, and only in files you name.

    copy game/tilesets.index.json build/tilesets.index.old.json      # before exporting
    ... export ...
    python remap_tilesets.py build/tilesets.index.old.json game/tilesets.index.json game/data/maps/*.json          # dry run
    python remap_tilesets.py build/tilesets.index.old.json game/tilesets.index.json game/data/maps/*.json --write

Exits 1 (and writes nothing) if a reference cannot be resolved: a position the old index does not name, or a name the
new index no longer has.
"""
import argparse
import glob
import json
import sys


def positions(index):
    """(tilesetId, x, y) -> key, where key is ('tile', name), ('prop', name, dx, dy) or ('auto', name, mask)."""
    out = {}
    for name, p in index.get('autotiles', {}).items():
        for mask, (x, y) in p['cells'].items():
            out.setdefault((p['tilesetId'], x, y), ('auto', name, mask))
    for name, p in index.get('props', {}).items():
        for dy in range(p.get('h', 1)):
            for dx in range(p.get('w', 1)):
                out.setdefault((p['tilesetId'], p['x'] + dx, p['y'] + dy), ('prop', name, dx, dy))
    for name, p in index.get('tiles', {}).items():
        out[(p['tilesetId'], p['x'], p['y'])] = ('tile', name)  # a plain tile name wins over a 1x1 prop at the same place
    return out


def place(index, key):
    kind, name = key[0], key[1]
    if kind == 'tile':
        p = index.get('tiles', {}).get(name)
        return None if p is None else (p['tilesetId'], p['x'], p['y'])
    if kind == 'prop':
        p = index.get('props', {}).get(name)
        if p is None or key[2] >= p.get('w', 1) or key[3] >= p.get('h', 1):
            return None
        return p['tilesetId'], p['x'] + key[2], p['y'] + key[3]
    p = index.get('autotiles', {}).get(name)
    if p is None or key[2] not in p['cells']:
        return None
    x, y = p['cells'][key[2]]
    return p['tilesetId'], x, y


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('old_index')
    ap.add_argument('new_index')
    ap.add_argument('files', nargs='+')
    ap.add_argument('--write', action='store_true', help='write the files (default: report only)')
    a = ap.parse_args()
    old = json.load(open(a.old_index, encoding='utf-8'))
    new = json.load(open(a.new_index, encoding='utf-8'))
    owned = set(old.get('ownedIds', []))
    old_at = positions(old)
    files = [f for pattern in a.files for f in (glob.glob(pattern) or [pattern])]
    problems, changed = [], {}
    for path in files:
        doc = json.load(open(path, encoding='utf-8'))
        moved = 0

        def walk(o, where):
            nonlocal moved
            if isinstance(o, dict):
                if {'tilesetId', 'srcTileX', 'srcTileY'} <= o.keys() and o['tilesetId'] in owned:
                    at = (o['tilesetId'], o['srcTileX'], o['srcTileY'])
                    key = old_at.get(at)
                    if key is None:
                        problems.append(f'{path} {where}: {at} is not named in the old index')
                    else:
                        to = place(new, key)
                        if to is None:
                            problems.append(f'{path} {where}: {key} is gone from the new index')
                        elif to != at:
                            o['tilesetId'], o['srcTileX'], o['srcTileY'] = to
                            moved += 1
                for k, v in o.items():
                    walk(v, f'{where}/{k}')
            elif isinstance(o, list):
                for i, v in enumerate(o):
                    walk(v, f'{where}/{i}')

        walk(doc, '')
        if moved:
            changed[path] = (doc, moved)
    for p in problems:
        print('error:', p)
    for path, (_, moved) in changed.items():
        print(f'{path}: {moved} reference(s) moved')
    if not changed and not problems:
        print('nothing to move')
    if problems:
        sys.exit(1)
    if a.write:
        for path, (doc, _) in changed.items():
            with open(path, 'w', encoding='utf-8', newline='\n') as f:
                f.write(json.dumps(doc, indent=4, ensure_ascii=False) + '\n')
    elif changed:
        print('dry run: add --write to save')


if __name__ == '__main__':
    main()
