#!/usr/bin/env python3
"""skim.py FILE [N]: each function definition with its first N body lines (default 14) - for reading big files quickly"""
import re, sys
f = sys.argv[1]; n = int(sys.argv[2]) if len(sys.argv) > 2 else 14
L = open(f, encoding='latin-1').read().split('\n')
pat = re.compile(r'^[A-Za-z_][\w \*]*?\b(\w+)\s*\(')
i = 0
while i < len(L):
    l = L[i]
    if pat.match(l) and not l.rstrip().endswith(';') and not l.startswith(('extern', 'typedef', '#')):
        # find the opening brace
        j = i
        while j < len(L) and not L[j].startswith('{'):
            j += 1
            if j - i > 12: break
        if j < len(L) and L[j].startswith('{'):
            print('%d: %s' % (i + 1, ' | '.join(x.strip() for x in L[i:j])))
            k = j + 1; shown = 0
            while k < len(L) and shown < n and not L[k].startswith('}'):
                if L[k].strip(): print('      ' + L[k]); shown += 1
                k += 1
            i = j
    i += 1
