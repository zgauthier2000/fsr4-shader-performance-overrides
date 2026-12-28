#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# dot4_dyn_dxil.py [--literals-only] < shader.ll > out.ll
#
# Workaround for AMD's Windows D3D12 compiler (amdxc64.dll) miscompiling
# dx.op.dot4AddPacked.i32 (opcode 163, signed int8 DP4a) on GPUs without native
# v_dot4_i32_i8 (Vega: gfx900/gfx902/gfx904/gfx90c; RDNA 1 Navi 10: gfx1010).
#
# When a packed int8 operand of Dot4AddI8Packed is a compile-time constant
# (either a bare DXIL literal, as in FSR 4's postpass, or folded into a constant
# by amdxc64.dll's SROA / loop unroller from `alloca` + `phi`/`load` weight
# tables, as in FSR 4's model passes 1..12), amdxc64.dll's software-emulation
# lowering zero-extends each constant byte (0x80 -> +128) instead of
# sign-extending it (-128).
#
# Wrapping potentially-constant operands right before the call with
# `xor i32 <op>, %__vega_zero`, where `%__vega_zero = lshr i32 (groupId.x), 31`
# (always 0 at runtime since D3D12 max dispatch per dimension is 65535), forces
# amdxc64.dll onto the dynamic `v_mul_i32_i24_sdwa sext(BYTE_k)` path while
# keeping uniform weights in SGPRs and requiring zero root-signature / CBV
# changes. Output stays bit-exact.
#
# By default, wraps any `a`/`b` operand that is a literal or not directly
# sourced from a hardware resource load (`rawBufferLoad`, `bufferLoad`,
# `cbufferLoadLegacy`, `cbufferLoad`, `textureLoad`) or `pack4x8`.
# Pass `--literals-only` to wrap bare DXIL integer literals only.
#
#   dxc -dumpbin <shader.dxil> | dot4_dyn_dxil.py > out.ll      (then dxilasm)
import re
import sys

DOT = re.compile(
    r'^(\s*)(%[\w.]+ = (?:tail )?call i32 @dx\.op\.dot4AddPacked\.i32\('
    r'i32 163, i32 [^,]+, )i32 ([^,]+), i32 ([^)]+)(\).*)$'
)
LIT = re.compile(r'^-?\d+$')
DEF_RE = re.compile(r'^\s*(%[\w.]+)\s*=\s*(.+)$')
DYNAMIC_LOAD_OPS = (
    '@dx.op.rawBufferLoad.',
    '@dx.op.bufferLoad.',
    '@dx.op.cbufferLoadLegacy.',
    '@dx.op.cbufferLoad.',
    '@dx.op.textureLoad.',
)


def find_known_dynamic(lines):
    """Identify SSA values directly produced by hardware memory loads or pack4x8,
    which amdxc64.dll cannot constant-fold into immediates."""
    res_loads = set()
    dyn_vals = set()
    for line in lines:
        m = DEF_RE.match(line)
        if not m:
            continue
        name, rhs = m.group(1), m.group(2)
        if any(op in rhs for op in DYNAMIC_LOAD_OPS):
            res_loads.add(name)
        elif rhs.startswith('extractvalue '):
            em = re.search(r'(%[\w.]+),', rhs)
            if em and em.group(1) in res_loads:
                dyn_vals.add(name)
        elif '@dx.op.pack4x8.' in rhs:
            dyn_vals.add(name)
    return dyn_vals


def transform(text: str, literals_only: bool = False):
    lines = text.split('\n')
    known_dyn = set() if literals_only else find_known_dynamic(lines)

    out = []
    n_ops = 0
    n_calls = 0
    for line in lines:
        m = DOT.match(line)
        if m:
            indent, prefix, a_op, b_op, suffix = m.groups()
            a_s, b_s = a_op.strip(), b_op.strip()
            if literals_only:
                wrap_a = LIT.match(a_s) is not None
                wrap_b = LIT.match(b_s) is not None
            else:
                wrap_a = (LIT.match(a_s) is not None) or (a_s not in known_dyn)
                wrap_b = (LIT.match(b_s) is not None) or (b_s not in known_dyn)
            if wrap_a or wrap_b:
                n_calls += 1
                if wrap_a:
                    n_ops += 1
                    a_name = f'%__vd.{n_ops}'
                    out.append(f'{indent}{a_name} = xor i32 {a_s}, %__vega_zero')
                    a_s = a_name
                if wrap_b:
                    n_ops += 1
                    b_name = f'%__vd.{n_ops}'
                    out.append(f'{indent}{b_name} = xor i32 {b_s}, %__vega_zero')
                    b_s = b_name
                out.append(f'{indent}{prefix}i32 {a_s}, i32 {b_s}{suffix}')
                continue
        out.append(line)

    if n_ops == 0:
        return text, 0, 0

    def_idx = None
    for i, line in enumerate(out):
        if re.match(r'^define\s+void\s+@', line) and line.rstrip().endswith('{'):
            def_idx = i
            break
    if def_idx is None:
        sys.exit('dot4_dyn_dxil: could not locate entry function definition')

    insert_at = def_idx + 1
    while insert_at < len(out):
        stripped = out[insert_at].strip()
        if not stripped or stripped.startswith(';') or stripped.endswith(':'):
            insert_at += 1
            continue
        break
    while insert_at < len(out) and '= alloca ' in out[insert_at]:
        insert_at += 1

    out[insert_at:insert_at] = [
        '  %__vega_gid = call i32 @dx.op.groupId.i32(i32 94, i32 0)',
        '  %__vega_zero = lshr i32 %__vega_gid, 31',
    ]

    if not any(l.startswith('declare i32 @dx.op.groupId.i32(') for l in out):
        rn_attr = None
        max_attr = -1
        last_attr_idx = None
        last_decl_idx = None
        for i, line in enumerate(out):
            am = re.match(r'^attributes #(\d+) = \{(.+)\}', line)
            if am:
                num = int(am.group(1))
                if num > max_attr:
                    max_attr = num
                last_attr_idx = i
                if set(am.group(2).split()) == {'nounwind', 'readnone'}:
                    rn_attr = num
            if line.startswith('declare '):
                last_decl_idx = i

        need_new_attr = rn_attr is None
        if need_new_attr:
            rn_attr = max_attr + 1

        decl_lines = [
            '; Function Attrs: nounwind readnone',
            f'declare i32 @dx.op.groupId.i32(i32, i32) #{rn_attr}',
        ]
        if last_decl_idx is not None:
            out[last_decl_idx + 1:last_decl_idx + 1] = decl_lines
            if last_attr_idx is not None and last_attr_idx > last_decl_idx:
                last_attr_idx += len(decl_lines)
        else:
            close_idx = next(i for i in range(insert_at, len(out)) if out[i].strip() == '}')
            out[close_idx + 1:close_idx + 1] = [''] + decl_lines
            if last_attr_idx is not None and last_attr_idx > close_idx:
                last_attr_idx += len(decl_lines) + 1

        if need_new_attr:
            attr_line = f'attributes #{rn_attr} = {{ nounwind readnone }}'
            if last_attr_idx is not None:
                out.insert(last_attr_idx + 1, attr_line)
            else:
                out.append(attr_line)

    return '\n'.join(out), n_calls, n_ops


def main():
    literals_only = '--literals-only' in sys.argv[1:]
    src = sys.stdin.read()
    dst, n_calls, n_ops = transform(src, literals_only=literals_only)
    sys.stdout.write(dst)
    print(f'dot4_dyn_dxil: wrapped {n_ops} operand(s) across {n_calls} dot4AddPacked call(s)',
          file=sys.stderr)


if __name__ == '__main__':
    main()
