#!/usr/bin/env python3
"""Compares the script packages of two games, to see how far the pc game's data is from what this engine was built for.

usage: compare_game_packages.py <xbox layouts.json> <pc layouts.json> [--package NAME] [--all]

both files come from tools/layout-dump (see docs/pc-data.md). for every package it reports the classes only one game has,
the classes whose properties differ, and the classes whose size differs. a native class whose size differs
would not match its C++ struct, which here has the xbox's size. it also lists the native functions only one game has,
because script binds natives by name and a missing one is a fatal error.
"""
import importlib.util
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('gen_layouts', os.path.join(HERE, 'gen_layouts.py'))
gen = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(gen)

LIMIT = 40


def packages(dump):
    result = {}
    for package in dump:
        structs = {}
        for s in package['structs']:
            structs[((s['outer'] or '').lower(), s['name'])] = s
        natives = {}
        for n in package.get('natives', []):
            natives[(n['ownerClass'], n['name'])] = n
        result[package['name'].lower()] = {'name': package['name'], 'structs': structs, 'natives': natives}
    return result


def size_of(layouts, s):
    try:
        return layouts.layout(s)['aligned']
    except Exception:
        return None


def describe(p):
    return (p['name'], p['type'], p['arrayDim'], p.get('objectClass'), p.get('structName'))


def property_changes(a, b):
    """what a class has in the xbox that the pc lacks, what the pc added, and members of the same name that changed"""
    xa = {p['name']: p for p in a['properties']}
    xb = {p['name']: p for p in b['properties']}
    removed = [n for n in xa if n not in xb]
    added = [n for n in xb if n not in xa]
    changed = [n for n in xa if n in xb and describe(xa[n]) != describe(xb[n])]
    return removed, added, changed


def shown(items, show_all):
    items = sorted(items)
    if show_all or len(items) <= LIMIT:
        return items, ''
    return items[:LIMIT], f'    ... and {len(items) - LIMIT} more (--all lists them)'


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    show_all = '--all' in sys.argv
    only = None
    if '--package' in sys.argv:
        only = sys.argv[sys.argv.index('--package') + 1].lower()
        args = [a for a in args if a.lower() != only]
    if len(args) != 2:
        print(__doc__)
        return 2
    xbox_dump = json.load(open(args[0]))
    pc_dump = json.load(open(args[1]))
    xbox, pc = packages(xbox_dump), packages(pc_dump)
    xlayouts, playouts = gen.Layouts(xbox_dump), gen.Layouts(pc_dump)

    only_xbox = sorted(xbox[k]['name'] for k in xbox if k not in pc)
    only_pc = sorted(pc[k]['name'] for k in pc if k not in xbox)
    print('packages only in the xbox game:', ', '.join(only_xbox) or 'none')
    print('packages only in the pc game:  ', ', '.join(only_pc) or 'none')
    print()

    total = {'same': 0, 'props': 0, 'size': 0, 'missing': 0, 'extra': 0, 'nat_missing': 0, 'nat_extra': 0, 'nat_index': 0}
    for key in sorted(k for k in xbox if k in pc):
        if only and key != only:
            continue
        x, p = xbox[key], pc[key]
        lines = []
        same = 0
        only_x = sorted(f'{s["outer"]}.{s["name"]}' for k2, s in x['structs'].items() if k2 not in p['structs'])
        only_p = sorted(f'{s["outer"]}.{s["name"]}' for k2, s in p['structs'].items() if k2 not in x['structs'])
        differ = []
        for k2 in sorted(x['structs']):
            if k2 not in p['structs']:
                continue
            sx, sp = x['structs'][k2], p['structs'][k2]
            removed, added, changed = property_changes(sx, sp)
            size_x, size_p = size_of(xlayouts, sx), size_of(playouts, sp)
            super_changed = (sx.get('super'), sx.get('superOuter')) != (sp.get('super'), sp.get('superOuter'))
            if not (removed or added or changed or super_changed or size_x != size_p):
                same += 1
                continue
            differ.append((k2, sx, removed, added, changed, size_x, size_p, super_changed))
        total['same'] += same
        total['missing'] += len(only_x)
        total['extra'] += len(only_p)
        nat_missing = sorted(f'{o}.{n}' for (o, n) in x['natives'] if (o, n) not in p['natives'])
        nat_extra = sorted(f'{o}.{n}' for (o, n) in p['natives'] if (o, n) not in x['natives'])
        nat_index = sorted(f'{o}.{n} (xbox {x["natives"][(o, n)]["native"]}, pc {p["natives"][(o, n)]["native"]})'
                           for (o, n) in x['natives'] if (o, n) in p['natives'] and x['natives'][(o, n)]['native'] != p['natives'][(o, n)]['native'])
        total['nat_missing'] += len(nat_missing)
        total['nat_extra'] += len(nat_extra)
        total['nat_index'] += len(nat_index)
        for d in differ:
            if d[5] != d[6]:
                total['size'] += 1
            else:
                total['props'] += 1

        print(f'== {x["name"]}: {len(x["structs"])} classes and structs in the xbox game, {len(p["structs"])} in the pc game; '
              f'{same} identical, {len(differ)} different, {len(only_x)} only xbox, {len(only_p)} only pc; '
              f'natives: {len(nat_missing)} only xbox, {len(nat_extra)} only pc, {len(nat_index)} renumbered')
        if differ:
            print('  different:')
            by_name = {f'{d[1]["outer"]}.{d[1]["name"]}': d for d in differ}
            rows, more = shown(list(by_name), show_all)
            for name in rows:
                _, sx, removed, added, changed, size_x, size_p, super_changed = by_name[name]
                bits = []
                if size_x != size_p:
                    bits.append(f'SIZE xbox {size_x}, pc {size_p}')
                if super_changed:
                    bits.append('parent class differs')
                if removed:
                    bits.append('pc lacks ' + ', '.join(removed[:6]) + (' ...' if len(removed) > 6 else ''))
                if added:
                    bits.append('pc adds ' + ', '.join(added[:6]) + (' ...' if len(added) > 6 else ''))
                if changed:
                    bits.append('changed ' + ', '.join(changed[:6]) + (' ...' if len(changed) > 6 else ''))
                print(f'    {name}: ' + '; '.join(bits))
            if more:
                print(more)
        for title, items in (('only in the xbox game', only_x), ('only in the pc game', only_p),
                             ('natives only in the xbox game', nat_missing), ('natives only in the pc game', nat_extra),
                             ('natives with another number', nat_index)):
            if items:
                rows, more = shown(items, show_all)
                print(f'  {title}: ' + ', '.join(rows))
                if more:
                    print(more)
        print()

    print('SUMMARY')
    print(f'  identical classes: {total["same"]}')
    print(f'  classes with a different size: {total["size"]}   (the C++ here would not match them)')
    print(f'  classes with other differences: {total["props"]}')
    print(f'  classes only in the xbox game: {total["missing"]}, only in the pc game: {total["extra"]}')
    print(f'  natives only in the xbox game: {total["nat_missing"]}, only in the pc game: {total["nat_extra"]}, renumbered: {total["nat_index"]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
