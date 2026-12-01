#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# BETA, NOT RECOMMENDED TO BUILD ON: developers, please do not base other projects on this. It may change or be removed without notice until it is out of beta.
#
# extract_assets.py <AMD FSR 4.1.1 amd_fidelityfx_upscaler_dx12.dll> <this project's 4.1.2l-exact DLL> <out dir>
# Copies the unmodified pieces listed in assets.tsv (AMD's compute shaders and network weights) out of the two DLLs, checked by SHA-256, so that none of them
# has to be in this repository. AMD's DLL: FidelityFX SDK 2.3.0, Kits/FidelityFX/signedbin, version 4.1.1.2740. The Lite DLL: 4.1.2l-exact of release
# dll-2026-11-22, archive for RDNA 3 built-in graphics and other cards. Exits 1 if any piece is missing.
import hashlib, os, struct, sys
if len(sys.argv) != 4:
    sys.exit('usage: extract_assets.py <AMD 4.1.1 DLL> <4.1.2l-exact DLL> <out dir>')
dlls = {'amd': open(sys.argv[1], 'rb').read(), 'lite': open(sys.argv[2], 'rb').read()}
out, here = sys.argv[3], os.path.dirname(os.path.abspath(__file__))
os.makedirs(out, exist_ok=True)
index = {}      # (dll, sha256) -> bytes of every DXIL container
for k, b in dlls.items():
    i = b.find(b'DXBC')
    while i >= 0:
        n = struct.unpack_from('<I', b, i + 24)[0] if i + 28 <= len(b) else 0
        if 100 < n < 400000 and i + n <= len(b):
            c = b[i:i + n]
            index[k, hashlib.sha256(c).hexdigest()] = c
        i = b.find(b'DXBC', i + 4)
bad = total = 0
for line in open(os.path.join(here, 'assets.tsv')):
    if line.startswith('#') or not line.strip():
        continue
    dll, name, size, sha, off = line.split()
    total += 1
    if off == '-':
        d = index.get((dll, sha))
    else:
        d = dlls[dll][int(off):int(off) + int(size)]
        d = d + bytes(131072 - len(d)) if hashlib.sha256(d).hexdigest() == sha else None      # weight buffers are 128 KiB, zero padded
    if d is None:
        print('missing:', name)
        bad += 1
        continue
    open(os.path.join(out, name), 'wb').write(d)
print(f'{total - bad} of {total} pieces extracted')
sys.exit(1 if bad else 0)
