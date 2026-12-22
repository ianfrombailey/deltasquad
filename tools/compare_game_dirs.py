#!/usr/bin/env python3
"""Compares the data folders of the xbox game and the pc game, file by file.

usage: compare_game_dirs.py <xbox game folder> <pc GameData folder> [--nohash] [--all]

for each top level folder it reports the files of each game by type, how many files have the same name in both, and of those
how many are identical, how many only match in size, and how many differ. xbox LinearMaps is compared with pc Maps.
identical files need no work; differing files are the ones to look into.
"""
import hashlib
import os
import sys

ALIASES = {'linearmaps': 'maps'}
SHOW = 8


def walk(root):
    """{relative path in lower case: (real relative path, size)} for every file under root"""
    files = {}
    for base, _, names in os.walk(root):
        for name in names:
            path = os.path.join(base, name)
            rel = os.path.relpath(path, root).replace('\\', '/')
            try:
                files[rel.lower()] = (rel, os.path.getsize(path))
            except OSError:
                pass
    return files


def md5(path):
    h = hashlib.md5()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def ext(rel):
    e = os.path.splitext(rel)[1].lower()
    return e or '(none)'


def by_ext(files):
    out = {}
    for rel, size in files.values():
        n, total = out.get(ext(rel), (0, 0))
        out[ext(rel)] = (n + 1, total + size)
    return out


def mb(n):
    return f'{n / 1048576:.1f} MB'


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    do_hash = '--nohash' not in sys.argv
    show_all = '--all' in sys.argv
    if len(args) != 2:
        print(__doc__)
        return 2
    xbox_root, pc_root = args

    def top_folders(root):
        return {n.lower(): n for n in os.listdir(root) if os.path.isdir(os.path.join(root, n))}

    xf, pf = top_folders(xbox_root), top_folders(pc_root)
    pairs = []
    for low, name in sorted(xf.items()):
        target = ALIASES.get(low, low)
        pairs.append((name, pf.get(target) if target in pf else None))
    paired_pc = {p for _, p in pairs if p}
    pc_only = [name for low, name in sorted(pf.items()) if name not in paired_pc]

    print('folders only in the xbox game:', ', '.join(n for n, p in pairs if p is None) or 'none')
    print('folders only in the pc game:  ', ', '.join(pc_only) or 'none')
    print()

    grand = {'same': 0, 'size': 0, 'diff': 0, 'xonly': 0, 'ponly': 0}
    for xname, pname in pairs:
        if pname is None:
            continue
        label = xname if xname == pname else f'{xname} (xbox) / {pname} (pc)'
        x, p = walk(os.path.join(xbox_root, xname)), walk(os.path.join(pc_root, pname))
        shared = sorted(set(x) & set(p))
        same = size_only = diff = 0
        examples = {'diff': [], 'size': []}
        for key in shared:
            if x[key][1] != p[key][1]:
                diff += 1
                examples['diff'].append(f'{x[key][0]} (xbox {x[key][1]} bytes, pc {p[key][1]})')
                continue
            if not do_hash:
                size_only += 1
                continue
            if md5(os.path.join(xbox_root, xname, x[key][0])) == md5(os.path.join(pc_root, pname, p[key][0])):
                same += 1
            else:
                size_only += 1
                examples['size'].append(f'{x[key][0]} ({x[key][1]} bytes)')
        xonly = sorted(x[k][0] for k in x if k not in p)
        ponly = sorted(p[k][0] for k in p if k not in x)
        grand['same'] += same
        grand['size'] += size_only
        grand['diff'] += diff
        grand['xonly'] += len(xonly)
        grand['ponly'] += len(ponly)

        print(f'== {label}: xbox {len(x)} files ({mb(sum(s for _, s in x.values()))}), pc {len(p)} files ({mb(sum(s for _, s in p.values()))})')
        print(f'   same name in both: {len(shared)}: identical {same}, same size but different content {size_only}, different size {diff}; '
              f'only xbox {len(xonly)}, only pc {len(ponly)}')
        ex, ep = by_ext(x), by_ext(p)
        for e in sorted(set(ex) | set(ep)):
            xn, xs = ex.get(e, (0, 0))
            pn, ps = ep.get(e, (0, 0))
            print(f'   {e:<8} xbox {xn:>5} files {mb(xs):>11}   pc {pn:>5} files {mb(ps):>11}')
        for title, items in (('different size', examples['diff']), ('same size, different content', examples['size']),
                             ('only in the xbox game', xonly), ('only in the pc game', ponly)):
            if items:
                shown = items if show_all else items[:SHOW]
                print(f'   {title}: ' + '; '.join(shown) + ('' if show_all or len(items) <= SHOW else f'; ... and {len(items) - SHOW} more'))
        print()

    # files at the top level
    xtop = {n.lower(): n for n in os.listdir(xbox_root) if os.path.isfile(os.path.join(xbox_root, n))}
    ptop = {n.lower(): n for n in os.listdir(pc_root) if os.path.isfile(os.path.join(pc_root, n))}
    print('top level files only in the xbox game:', ', '.join(sorted(xtop[k] for k in xtop if k not in ptop)) or 'none')
    print('top level files only in the pc game:  ', ', '.join(sorted(ptop[k] for k in ptop if k not in xtop)) or 'none')
    print()
    print('SUMMARY (files with the same name in both games)')
    print(f'  identical: {grand["same"]}')
    print(f'  same size, different content: {grand["size"]}' + ('' if do_hash else '   (not hashed: --nohash)'))
    print(f'  different size: {grand["diff"]}')
    print(f'  only in the xbox game: {grand["xonly"]}, only in the pc game: {grand["ponly"]}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
