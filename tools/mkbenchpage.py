#!/usr/bin/env python3
# mkbenchpage.py <data.json> <out.html>: the upscaler benchmark page (docs/compare/benchmarks) from the benchmark summary
# (inline SVG, hover, table, light and dark). Data only, no pictures.
import json, os, html, sys
S = json.load(open(sys.argv[1])); OUT = sys.argv[2]
R = {r['mode']: r for r in S['rows']}
# exact builds give AMD's picture byte for byte (verified at release): their accuracy is AMD's
for m, src in (('exact', 'amd411'), ('exactl', 'lite')):
    for k in ('1k_db_ref', '1k_dark', '1k_white', '4k_specks', '1k_change'): R[m][k] = R[src][k]
    R[m]['same_as'] = R[src]['name']
DROP = {'amdlite', 'amd412'}  # amdlite = lite's timing row; amd412 = same picture as 4.1.2, timing within 1%
def group(m):
    if m.startswith('b_'): return 'beta'
    if m in ('lossy', 'l3', 'exact', 'exactl'): return 'ours'
    if m in ('amd411', 'lite', 'fsr31'): return 'amd'
    return 'other'
NAMES = {'exact': 'Cyboman exact (AMD 4.1.2 picture)', 'exactl': 'Cyboman Lite exact (AMD Lite picture)', 'lossy': 'Cyboman lossy (dll-2026-11-22)',
         'l3': 'Cyboman Lite lossy (dll-2026-11-22)', 'lite': 'AMD FSR 4.1.2 Lite', 'amd411': 'AMD FSR 4.1.2', 'fsr31': 'AMD FSR 3.1.5',
         'dlss_K': 'NVIDIA DLSS K (d4r)', 'dlss_M': 'NVIDIA DLSS M (d4r)', 'dlss_E': 'NVIDIA DLSS E (d4r)', 'xess': 'Intel XeSS 2.0.2',
         'hlx_e': 'HelixSR 3.3.0 E', 'hlx_k': 'HelixSR 3.3.0 K'}
rows = []
for m, r in R.items():
    if m in DROP or r.get('ms_3840x2160') is None: continue
    rows.append(dict(m=m, g=group(m), name=NAMES.get(m, r['name']), t1=r['ms_1920x1080'], t2=r['ms_2560x1440'], t4=r['ms_3840x2160'],
                     db=r['1k_db_ref'], dark=r['1k_dark'], white=r['1k_white'], sp=r['4k_specks'], ch=r['1k_change'], same=r.get('same_as')))
GN = {'beta': 'Cyboman beta 4 settings', 'ours': 'Earlier Cyboman releases', 'amd': 'AMD FSR', 'other': 'Other upscalers'}
LABEL = {'amd411', 'lite', 'dlss_K', 'dlss_M', 'dlss_E', 'xess', 'hlx_e', 'hlx_k', 'b_L_a_0', 'b_F_a_0', 'b_L_5_0', 'b_L_4_0', 'lossy', 'exact', 'exactl', 'b_F_2.5_0', 'l3'}
esc = html.escape
def tip(r):
    s = f"{r['name']}: {r['t1']:.3f} / {r['t2']:.3f} / {r['t4']:.3f} ms (1080p / 1440p / 4K); 1080p accuracy {r['db']:.2f} dB"
    return s + (f" (picture identical to {r['same']})" if r['same'] else '')
def mark(g, x, y, t):
    a = f'class="pt g-{g}" tabindex="0"><title>{esc(t)}</title'
    if g == 'beta': return f'<circle cx="{x:.1f}" cy="{y:.1f}" r="5" {a}></circle>'
    if g == 'ours': return f'<circle cx="{x:.1f}" cy="{y:.1f}" r="4.5" fill="none" {a}></circle>'
    if g == 'amd': return f'<rect x="{x-4.5:.1f}" y="{y-4.5:.1f}" width="9" height="9" rx="1.5" {a}></rect>'
    return f'<path d="M{x:.1f},{y-6:.1f} L{x+5.5:.1f},{y+4:.1f} L{x-5.5:.1f},{y+4:.1f} Z" {a}></path>'
def scatter(key, title, ticks):
    import math
    W, H, L, Rt, T, Bm = 720, 520, 56, 20, 16, 64
    y0, y1 = 37.6, 39.25; lx0, lx1 = math.log(ticks[0] * 0.9), math.log(ticks[-1] * 1.08)
    X = lambda v: L + (math.log(v) - lx0) / (lx1 - lx0) * (W - L - Rt); Y = lambda v: T + (y1 - v) / (y1 - y0) * (H - T - Bm)
    o = [f'<svg viewBox="0 0 {W} {H}" role="img" aria-label="{esc(title)}">']
    for v in [37.75 + 0.25 * i for i in range(7)]:
        o.append(f'<line class="grid" x1="{L}" x2="{W-Rt}" y1="{Y(v):.1f}" y2="{Y(v):.1f}"/><text class="tick" x="{L-6}" y="{Y(v)+4:.1f}" text-anchor="end">{v:.2f}</text>')
    for v in ticks:
        o.append(f'<line class="axis" x1="{X(v):.1f}" x2="{X(v):.1f}" y1="{H-Bm}" y2="{H-Bm+4}"/><text class="tick" x="{X(v):.1f}" y="{H-Bm+18}" text-anchor="middle">{v:g}</text>')
    o.append(f'<line class="axis" x1="{L}" x2="{W-Rt}" y1="{H-Bm}" y2="{H-Bm}"/>')
    o.append(f'<text class="atitle" x="{(L+W-Rt)/2}" y="{H-26}" text-anchor="middle">Upscale time per frame (ms, log scale), lower is faster</text>')
    o.append(f'<text class="atitle" transform="translate(14 {(T+H-Bm)/2}) rotate(-90)" text-anchor="middle">Accuracy at 1080p (dB), higher is better</text>')
    placed = []
    def place(x, y, text):
        w, h = 6.0 * len(text) + 4, 13
        for dy in (0, -13, 13, -26, 26, -39, 39):
            for right in ((True, False) if x < W - 200 else (False, True)):
                bx = x + 9 if right else x - 9 - w; by = y - 9 + dy
                if bx < L or bx + w > W - Rt: continue
                if all(bx + w < a or bx > a + aw or by + h < b or by > b + bh for a, b, aw, bh in placed):
                    placed.append((bx, by, w, h))
                    lead = f'<line class="lead" x1="{x:.1f}" y1="{y:.1f}" x2="{(bx if right else bx + w):.1f}" y2="{by + 9:.1f}"/>' if dy else ''
                    return lead + f'<text class="lbl" x="{bx + (0 if right else w):.1f}" y="{by + 10:.1f}" text-anchor="{"start" if right else "end"}">{esc(text)}</text>'
        return ''
    lab = []
    for r in sorted(rows, key=lambda r: r['g'] == 'beta'):
        if r['db'] < y0:
            x = X(r[key]); o.append(mark(r['g'], x, H - Bm - 8, tip(r)).replace('class="pt', 'class="pt off'))
            lab.append((x, H - Bm - 8, f"{r['name']}: {r['db']:.2f} dB, below the chart"))
            continue
        x, y = X(r[key]), Y(r['db']); o.append(mark(r['g'], x, y, tip(r)))
        for (px, py) in [(x, y)]: placed.append((px - 6, py - 6, 12, 12))
        if r['m'] in LABEL: lab.append((x, y, r['name']))
    for x, y, t in sorted(lab, key=lambda a: a[1]): o.append(place(x, y, t))
    o.append('</svg>'); return '\n'.join(o)
def ranked(title):
    # one row per upscaler, sorted by accuracy: accuracy vs AMD FSR 4.1.2 (dB, 0 = AMD's), time at 1080p and at 4K (bars)
    base = next(r for r in rows if r['m'] == 'amd411')
    order = sorted(rows, key=lambda r: -r['db'])
    W, rowh, L = 800, 22, 236; A0, AW = L + 8, 190; T1, TW1 = A0 + AW + 26, 120; T4, TW4 = T1 + TW1 + 46, 120
    lo = min(r['db'] - base['db'] for r in order); lo = min(lo, -2.6)
    ax = lambda d: A0 + AW * (1 - d / lo)  # 0 at the right edge, lo at the left
    m1 = max(r['t1'] for r in order); m4 = max(r['t4'] for r in order)
    Hh = 44 + len(order) * rowh + 8
    o = [f'<svg viewBox="0 0 {W} {Hh}" role="img" aria-label="{esc(title)}">',
         f'<text class="colh" x="{A0 + AW}" y="14" text-anchor="end">Accuracy vs AMD FSR 4.1.2 (dB)</text>',
         f'<text class="colh" x="{T1}" y="14">Time at 1080p (ms)</text><text class="colh" x="{T4}" y="14">Time at 4K (ms)</text>']
    for d in (0, -1, -2):
        if d >= lo: o.append(f'<line class="grid" x1="{ax(d):.1f}" x2="{ax(d):.1f}" y1="22" y2="{Hh-6}"/><text class="tick" x="{ax(d):.1f}" y="34" text-anchor="middle">{d:g}</text>')
    for i, r in enumerate(order):
        y = 42 + i * rowh; cy = y + rowh / 2; d = r['db'] - base['db']; tip_ = esc(tip(r))
        o.append(f'<g class="row" tabindex="0"><title>{tip_}</title><rect class="hit" x="0" y="{y}" width="{W}" height="{rowh}"/>')
        o.append(f'<text class="rowlbl" x="{L-6}" y="{cy+4:.1f}" text-anchor="end">{esc(r["name"])}</text>')
        x = ax(d); x0 = ax(0)
        if abs(x0 - x) > 1: o.append(f'<line class="stem g-{r["g"]}" x1="{x0:.1f}" x2="{x:.1f}" y1="{cy:.1f}" y2="{cy:.1f}"/>')
        o.append(mark(r['g'], x, cy, '').replace(' tabindex="0"', '').replace('<title></title>', ''))
        o.append(f'<text class="val" x="{x-9:.1f}" y="{cy+4:.1f}" text-anchor="end">{"±0.00" if abs(d) < 0.005 else f"{d:+.2f}"}</text>' if x - A0 > 46 else f'<text class="val halo" x="{x+9:.1f}" y="{cy-6:.1f}">{d:+.2f}</text>')
        for (x0b, tw, v, mx) in ((T1, TW1, r['t1'], m1), (T4, TW4, r['t4'], m4)):
            w = max(3, v / mx * tw)
            o.append(f'<path class="bar g-{r["g"]}" d="M{x0b},{cy-6:.1f} h{w-3:.1f} a3,3 0 0 1 3,3 v6 a3,3 0 0 1 -3,3 h{-(w-3):.1f} Z"/><text class="val" x="{x0b + w + 5:.1f}" y="{cy+4:.1f}">{v:.2f}</text>')
        o.append('</g>')
    o.append(f'<line class="axis" x1="{ax(0):.1f}" x2="{ax(0):.1f}" y1="22" y2="{Hh-6}"/><line class="axis" x1="{T1}" x2="{T1}" y1="38" y2="{Hh-6}"/><line class="axis" x1="{T4}" x2="{T4}" y1="38" y2="{Hh-6}"/></svg>')
    return '\n'.join(o)
def bars(key, title, unit, fmt, order):
    W, rowh, L, Rt = 720, 20, 250, 60; Hh = len(order) * rowh + 30; vmax = max(r[key] for r in order)
    o = [f'<svg viewBox="0 0 {W} {Hh}" role="img" aria-label="{esc(title)}">']
    for i, r in enumerate(order):
        y = 6 + i * rowh; w = max(2, r[key] / vmax * (W - L - Rt))
        o.append(f'<text class="rowlbl" x="{L-8}" y="{y+13}" text-anchor="end">{esc(r["name"])}</text>')
        o.append(f'<path class="bar g-{r["g"]}" d="M{L},{y+3} h{w-4:.1f} a4,4 0 0 1 4,4 v6 a4,4 0 0 1 -4,4 h{-(w-4):.1f} Z"><title>{esc(r["name"])}: {fmt(r[key])} {unit}</title></path>')
        o.append(f'<text class="val" x="{L+w+6:.1f}" y="{y+13}">{fmt(r[key])}</text>')
    o.append(f'<line class="axis" x1="{L}" x2="{L}" y1="4" y2="{Hh-24}"/></svg>'); return '\n'.join(o)
byt4 = sorted(rows, key=lambda r: r['t4'])
legend = ''.join(f'<span class="li"><svg width="16" height="16" viewBox="-8 -8 16 16">{mark(g, 0, 0, GN[g]).replace(" tabindex=\"0\"", "")}</svg>{GN[g]}</span>' for g in GN)
table = '<table><thead><tr><th>Upscaler</th><th>1080p ms</th><th>1440p ms</th><th>4K ms</th><th>1080p dB</th><th>dark specks</th><th>white specks</th><th>4K specks</th></tr></thead><tbody>' + \
    ''.join(f"<tr><td>{esc(r['name'])}</td><td>{r['t1']:.3f}</td><td>{r['t2']:.3f}</td><td>{r['t4']:.3f}</td><td>{r['db']:.2f}</td><td>{r['dark']:.0f}</td><td>{r['white']:.0f}</td><td>{r['sp']:.0f}</td></tr>" for r in sorted(rows, key=lambda r: -r['db'])) + '</tbody></table>'
CAVEAT = ('Measured on one machine: RX 7800 XT, Linux, Proton, Mesa RADV. Times: the timing kit, median of 3 rounds, moving scene. Accuracy: 14 captured game clips '
          '(Cyberpunk 2077, Elden Ring, Stellar Blade, Shadow of the Tomb Raider, Black Myth: Wukong benchmark), frames 54-59 after a reset, against a reference made from '
          'the 4K outputs of FSR 4.1.2, DLSS K and XeSS scaled down to 1080p; that reference leans toward its three members. NVIDIA DLSS runs through d4r on this AMD card, not on NVIDIA hardware; its times say nothing about RTX cards. '
          'Cyboman beta 4 is a prerelease (beta-lossy-2026-12-26): its accuracy and specks were measured with that build; its times are those of beta 3, which beta 4 matched within about 1% in a separate test.')
CSS = '''
.viz-root{color-scheme:light;--surface-1:#fff;--page:#f9f9f9;--text-primary:#191919;--text-secondary:#666;--grid:#e7e7e7;--axis:#c2c2c2;--s1:#257de0;--s2:#f47230;--s3:#00b894;
 font-family:system-ui,-apple-system,"Segoe UI",sans-serif;background:var(--page);color:var(--text-primary);margin:0;padding:24px}
@media (prefers-color-scheme:dark){:root:where(:not([data-theme="light"])) .viz-root{color-scheme:dark;--surface-1:#191919;--page:#0b0b0b;--text-primary:#efefef;--text-secondary:#9c9c9c;--grid:#303030;--axis:#474747;--s1:#338ced;--s2:#e76624;--s3:#00a888}}
:root[data-theme="dark"] .viz-root{color-scheme:dark;--surface-1:#191919;--page:#0b0b0b;--text-primary:#efefef;--text-secondary:#9c9c9c;--grid:#303030;--axis:#474747;--s1:#338ced;--s2:#e76624;--s3:#00a888}
.card{background:var(--surface-1);border-radius:8px;padding:16px 20px;margin:0 auto 20px;max-width:820px;box-shadow:0 0 0 1px rgba(11,11,11,.08)}
h1{font-size:20px;margin:0 auto 6px;max-width:800px}h2{font-size:15px;margin:0 0 4px}p.sub,p.cav{color:var(--text-secondary);font-size:12.5px;margin:2px 0 10px;line-height:1.45}
svg{width:100%;height:auto;display:block}.grid{stroke:var(--grid);stroke-width:1}.axis{stroke:var(--axis);stroke-width:1}
.halo{paint-order:stroke;stroke:var(--surface-1);stroke-width:3px}.colh{fill:var(--text-primary);font-size:11.5px;font-weight:600}.stem{stroke-width:2}.stem.g-beta,.stem.g-ours{stroke:var(--s1)}.stem.g-amd{stroke:var(--s2)}.stem.g-other{stroke:var(--s3)}.hit{fill:transparent}.row:hover .hit,.row:focus .hit{fill:var(--grid)}.row:focus{outline:none}
.tick,.val{fill:var(--text-secondary);font-size:11px;font-variant-numeric:tabular-nums}.atitle{fill:var(--text-secondary);font-size:12px}
.lbl{fill:var(--text-primary);font-size:11px;paint-order:stroke;stroke:var(--surface-1);stroke-width:3px}.rowlbl{fill:var(--text-primary);font-size:11.5px}
.g-beta{fill:var(--s1)}.g-ours{stroke:var(--s1);stroke-width:2}.g-ours.bar{fill:var(--s1);fill-opacity:.45;stroke:none}.g-amd{fill:var(--s2)}.g-other{fill:var(--s3)}
.pt{stroke:var(--surface-1);stroke-width:2}.lead{stroke:var(--axis);stroke-width:1}.pt.g-ours{stroke:var(--s1)}.pt:hover,.pt:focus{stroke:var(--text-primary);outline:none}
.legend{font-size:12px;color:var(--text-secondary);display:flex;gap:16px;flex-wrap:wrap;margin:4px 0 8px}.li{display:inline-flex;gap:6px;align-items:center}
.li svg{width:16px;height:16px}details{max-width:820px;margin:0 auto}table{border-collapse:collapse;font-size:12px;width:100%;font-variant-numeric:tabular-nums}
td,th{padding:3px 6px;border-bottom:1px solid var(--grid);text-align:right}td:first-child,th:first-child{text-align:left}
'''
P = [f'<!DOCTYPE html><html><head><meta charset="utf-8"><title>Upscaler benchmarks: speed and accuracy</title><meta name="viewport" content="width=device-width, initial-scale=1"><style>{CSS}</style></head><body class="viz-root">',
     '<h1>Upscaler benchmarks: speed and accuracy</h1>',
     f'<div class="card"><h2>Every upscaler: accuracy and speed</h2><p class="sub">Sorted from most to least accurate. Left: accuracy at 1080p relative to AMD FSR 4.1.2 (0 = the same, below 0 = less accurate). Right: upscale time per frame at 1080p and 4K output, shorter is faster.</p><div class="legend">{legend}</div>{ranked("Accuracy and speed of every upscaler")}<p class="cav">{CAVEAT}</p></div>']
for key, lab in (('t1', '1080p'), ('t2', '1440p'), ('t4', '4K')):
    P.append(f'<div class="card"><h2>Upscale time per frame at {lab} output (ms)</h2><p class="sub">Lower is faster. Same order in every size: by 4K time.</p><div class="legend">{legend}</div>{bars(key, f"Upscale time at {lab}", "ms", lambda v: f"{v:.2f}", byt4)}</div>')
P.append(f'<div class="card"><h2>Specks (fireflies) per frame at 4K</h2><p class="sub">Isolated bright or dark pixels (fireflies) per 4K frame, mean over 14 clips. Lower is steadier. Count, not compared with a reference.</p><div class="legend">{legend}</div>{bars("sp", "Specks per 4K frame", "specks", lambda v: f"{v:.0f}", sorted(rows, key=lambda r: r["sp"]))}</div>')
P.append(f'<div class="card"><h2>Dark specks vs the reference at 1080p</h2><p class="sub">Pixels much darker than the reference, per frame, mean over 14 clips. Lower is better.</p><div class="legend">{legend}</div>{bars("dark", "Dark specks vs reference", "px", lambda v: f"{v:.0f}", sorted(rows, key=lambda r: r["dark"]))}</div>')
P.append(f'<div class="card"><h2>Bright specks vs the reference at 1080p</h2><p class="sub">Pixels much brighter than the reference, per frame, mean over 14 clips. Lower is better.</p><div class="legend">{legend}</div>{bars("white", "Bright specks vs reference", "px", lambda v: f"{v:.0f}", sorted(rows, key=lambda r: r["white"]))}</div>')
P.append(f'<details><summary>All figures as a table</summary><div class="card">{table}</div></details></body></html>')
open(OUT, 'w').write('\n'.join(P)); print('ok', len(rows), 'rows')
