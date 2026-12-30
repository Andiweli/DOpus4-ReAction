#!/usr/bin/env python3
"""clang-format joins old-style (K&R) function headers of 'void' functions into one line:
       void setupdisplay(all) int all;
   This splits them back into
       void setupdisplay(all)
       int all;
   Run it after clang-format:  python3 tools/fix-knr-headers.py $(git ls-files 'src/*.c')"""
import re, sys
pat = re.compile(r'^((?:[A-Za-z_][^=;(]*\b)?[A-Za-z_]\w*\([A-Za-z_0-9, ]*\)) +([A-Za-z_][^()]*;\s*)$')
n = 0
for f in sys.argv[1:]:
    L = open(f, encoding='latin-1').read().split('\n')
    out = []
    for l in L:
        m = pat.match(l)
        if m:
            out += [m.group(1), m.group(2)]; n += 1
        else:
            out.append(l)
    if len(out) != len(L):
        open(f, 'w', encoding='latin-1').write('\n'.join(out))
print(n, "headers split")
