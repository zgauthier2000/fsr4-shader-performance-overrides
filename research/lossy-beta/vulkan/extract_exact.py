#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# extract_exact.py <4.1.2-exact DLL, RX 7000 build> <4.1.2l-exact DLL> <out dir>: copies the exact builds' shaders listed in exact_assets.tsv out of the two DLLs of
# release dll-2026-11-22, checked by SHA-256, so that none of them has to be in this repository. Exits 1 if any piece is missing.
import hashlib, os, struct, sys
if len(sys.argv) != 4: sys.exit('usage: extract_exact.py <4.1.2-exact RX 7000 DLL> <4.1.2l-exact DLL> <out dir>')
out, here, index = sys.argv[3], os.path.dirname(os.path.abspath(__file__)), {}
os.makedirs(out, exist_ok=True)
for k, p in (('full', sys.argv[1]), ('lite', sys.argv[2])):
    b = open(p, 'rb').read(); i = b.find(b'DXBC')
    while i >= 0:
        n = struct.unpack_from('<I', b, i + 24)[0] if i + 28 <= len(b) else 0
        if 100 < n < 4000000 and i + n <= len(b): index[hashlib.sha256(b[i:i + n]).hexdigest()] = b[i:i + n]
        i = b.find(b'DXBC', i + 4)
rows = [l.rstrip('\n').split('\t') for l in open(f'{here}/exact_assets.tsv') if l[0] != '#']; bad = 0
for k, name, size, sha in rows:
    if sha not in index: print('missing', name, 'from the', k, 'DLL'); bad += 1; continue
    open(f'{out}/{name}', 'wb').write(index[sha])
print(len(rows) - bad, 'of', len(rows), 'exact pieces extracted'); sys.exit(bad > 0)
