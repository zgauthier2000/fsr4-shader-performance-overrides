#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""conv.py <assets dir> <out dir>: every DXIL piece -> SPIR-V with vkd3d's arithmetic options. Set 0; t# -> #, u# -> 128+#, b# -> 256+#, s# -> 320+#.
The entry point becomes "main" or "main_w<N>" when the DXIL asks for a wave size. Files keep their names (the host looks pieces up by name)."""
import os, re, subprocess, sys, tempfile, concurrent.futures as cf
H = os.path.expanduser
DS, DXC = os.environ['DXIL_SPIRV'], os.environ['DXC']      # the dxil-spirv program, the DirectX shader compiler's folder
OPTS = ['--enable-shader-i8-dot', '--ssbo-uav', '--ssbo-srv']
OPTS += os.environ.get('CONV_OPTS', '').split()
src, dst = sys.argv[1:3]; os.makedirs(dst, exist_ok=True)
run = lambda *a, **k: subprocess.run(a, capture_output=True, text=True, **k)

def kinds(t):
    types, ptrs, out = {}, {}, {}
    for m in re.finditer(r'^\s*(%\d+) = OpTypeImage %\d+ (\w+) \d+ \d+ \d+ (\d)', t, re.M): types[m[1]] = 'uav' if m[3] == '2' else 'srv'
    for m in re.finditer(r'^\s*(%\d+) = OpTypeSampler$', t, re.M): types[m[1]] = 'smp'
    for m in re.finditer(r'^\s*(%\d+) = OpTypePointer (\w+) (%\d+)', t, re.M): ptrs[m[1]] = (m[2], m[3])
    bind = {m[1]: int(m[2]) for m in re.finditer(r'OpDecorate (%\d+) Binding (\d+)', t)}
    for m in re.finditer(r'^\s*(%\d+) = OpVariable (%\d+) (\w+)', t, re.M):
        if m[1] not in bind: continue
        sc, p = ptrs[m[2]]; b = bind[m[1]]
        k = types.get(p, '?') if sc == 'UniformConstant' else 'cbv' if sc == 'Uniform' else {11: 'uav', 18: 'srv'}.get(b, '?') if sc == 'StorageBuffer' else '?'
        if k == '?': raise SystemExit(f'unknown resource {m[1]} binding {b} {sc}')
        out[m[1]] = (b, k)
    return out

def one(f):
    p = f'{src}/{f}'; tmp = tempfile.mkdtemp()
    d = run(f'{DXC}/bin/dxc', '-dumpbin', p, env={**os.environ, 'LD_LIBRARY_PATH': f'{DXC}/lib'}).stdout
    opt = list(OPTS)
    if os.environ.get('CONV_BDA'):      # the constant buffer as an address in push constants, as vkd3d passes root constant buffers: the driver orders float arithmetic differently for a uniform buffer (last-digit differences)
        for b in set(re.findall(r'^; .*? cbuffer .*? cb(\d+) ', d, re.M)): opt += ['--root-descriptor', 'cbv', '0', b]
    r = run(DS, p, '--output', f'{tmp}/a.spv', *opt)
    if r.returncode or not os.path.exists(f'{tmp}/a.spv'): return f, 'CONVERT ' + r.stderr[-300:], ''
    w = re.search(r'^; Wave Size[^\n]*?(\d+)|WaveSize=(\d+)', d, re.M | re.I); wave = 0
    ep = re.search(r'!dx\.entryPoints = !\{(!\d+)', d)      # entry properties: tag 11 = wave size, 23 = wave size range
    if ep:
        node = re.search(rf'^{ep[1]} = !\{{(.*)\}}$', d, re.M)[1].split(', ')[-1]
        pm = re.search(rf'^{re.escape(node)} = !\{{(.*)\}}$', d, re.M)
        if pm:
            it = pm[1].split(', ')
            for a, b in zip(it[::2], it[1::2]):
                if a in ('i32 11', 'i32 23'): wave = int(re.search(rf'^{re.escape(b)} = !\{{i32 (\d+)', d, re.M)[1])
    t = run('spirv-dis', '--raw-id', f'{tmp}/a.spv').stdout; ver = re.search(r'; Version: (\d\.\d)', t)[1]; k = kinds(t)
    for v, (b, c) in k.items(): t = re.sub(rf'(OpDecorate {v} Binding )\d+', rf'\g<1>{b + dict(srv=0, uav=128, cbv=256, smp=320)[c]}', t)
    t = re.sub(r'(OpEntryPoint GLCompute %\d+ )"[^"]+"', rf'\1"main{"_w%d" % wave if wave else ""}"', t)
    open(f'{tmp}/b.asm', 'w').write(t)
    a = run('spirv-as', '--preserve-numeric-ids', '--target-env', 'spv' + ver, f'{tmp}/b.asm', '-o', f'{dst}/{f}')
    if a.returncode: return f, 'ASSEMBLE ' + a.stderr[-300:], ''
    v = run('spirv-val', '--target-env', 'vulkan1.3', f'{dst}/{f}')
    caps = ' '.join(sorted(re.findall(r'OpCapability (\w+)', t)))
    return f, ('VALIDATE ' + v.stderr[-300:]) if v.returncode else 'ok', f'wave {wave} | {" ".join(f"{c}{b}" for b, c in sorted(k.values(), key=lambda x: (x[1], x[0])))} | {caps}'
bad = 0; rows = []
with cf.ThreadPoolExecutor(8) as ex:
    for f, s, i in ex.map(one, sorted(x for x in os.listdir(src) if x.endswith('.dxil'))):
        rows.append(f'{f}\t{s}\t{i}'); bad += s != 'ok'
        if s != 'ok': print(f, s)
for x in os.listdir(src):
    if x.endswith('.bin'): open(f'{dst}/{x}', 'wb').write(open(f'{src}/{x}', 'rb').read())
open(f'{dst}/conv.tsv', 'w').write('\n'.join(rows)); print(len(rows), 'shaders,', bad, 'failed'); sys.exit(bad > 0)
