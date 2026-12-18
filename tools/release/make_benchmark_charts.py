# Orbitals PC Recomp, based on SwitchRecomp by MZ Labs. AGPL-3.0 with NOTICE.txt terms.
"""Draws the two README benchmark charts (docs/images/benchmark-fps.svg and benchmark-lows.svg) from the measured numbers below.

  python -B tools/release/make_benchmark_charts.py

Only measured results go in RESULTS. To add a machine (an RTX 5080, an RX 9070 XT), measure it with tools/bench/compare_versions.py
on both versions, add its rows here and run the script again. Colours are the validated categorical slots 1 (blue) and 2 (orange)
of the data-visualization reference palette on its light surface (CVD separation 24.7, contrast >= 3:1); each bar also carries its value.
"""
import os
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, '..', '..', 'docs', 'images'))

OLD, NEW = '#eb6834', '#2a78d6'
SURFACE, BORDER, INK, INK2, GRID = '#fcfcfb', '#dedcd6', '#0b0b0b', '#52514e', '#e9e8e3'

# (machine, conditions, average FPS (v0.1.7.5, v0.2.0, change in %), 1 % low (FPS of the mean of the slowest 1 % of frame intervals)).
# Sources: BENCHMARK-0.1.7.5-VS-0.2.md, 2026-12-17/18, both versions installed from scratch through their own launcher, runs alternated.
# The changes are computed from the unrounded run means (the bars show one decimal), so they are given here as measured; the laptop's
# 1 % low is +71.5 %, shown as +71 %.
RESULTS = [
    ('RTX 5070 Laptop', 'co-op, unlimited, 540p', (54.3, 63.7, 17), (29.5, 50.6, 71)),
    ('Steam Deck', 'co-op, unlimited, 15 W', (22.0, 28.5, 30), (9.4, 14.6, 54)),
    ('Steam Deck', 'co-op, 30 FPS cap, 15 W', (22.4, 27.5, 23), (9.3, 14.0, 51)),
    ('Steam Deck', 'Deep Matter Caves, 30 FPS cap, 15 W, 3 runs', (25.2, 29.2, 16), (9.5, 17.4, 84)),
]


def bar(x, y, w, h, r=4):
    """a bar anchored on its baseline at x, with a rounded data end"""
    r = min(r, w / 2, h / 2)
    return (f'M{x:.1f},{y:.1f} h{w - r:.1f} a{r},{r} 0 0 1 {r},{r} v{h - 2 * r:.1f} a{r},{r} 0 0 1 {-r},{r} h{-(w - r):.1f} z')


def chart(name, title, subtitle, index, unit_max, note):
    W, left, plot = 760, 24, 430
    row_h, bar_h, gap = 20, 20, 4
    top = 96
    group_h = 22 + 2 * bar_h + gap + 18
    H = top + len(RESULTS) * group_h + 62
    s = []
    s.append(f'<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{H}" viewBox="0 0 {W} {H}" role="img" aria-labelledby="t d" '
             f'font-family="Segoe UI, Helvetica, Arial, sans-serif">')
    s.append(f'<title id="t">{escape(title)}</title>')
    rows = '; '.join(f'{m} {c}: v0.1.7.5 {r[index][0]:.1f}, v0.2.0 {r[index][1]:.1f}, +{r[index][2]} %' for m, c, *r in RESULTS)
    s.append(f'<desc id="d">{escape(subtitle)}. {escape(rows)}.</desc>')
    s.append(f'<rect x="0.5" y="0.5" width="{W - 1}" height="{H - 1}" rx="10" fill="{SURFACE}" stroke="{BORDER}"/>')
    s.append(f'<text x="{left}" y="34" font-size="18" font-weight="600" fill="{INK}">{escape(title)}</text>')
    s.append(f'<text x="{left}" y="54" font-size="12.5" fill="{INK2}">{escape(subtitle)}</text>')
    # legend
    lx = left
    for color, label in ((OLD, 'v0.1.7.5'), (NEW, 'v0.2.0')):
        s.append(f'<rect x="{lx}" y="68" width="12" height="12" rx="3" fill="{color}"/>')
        s.append(f'<text x="{lx + 18}" y="78.5" font-size="12.5" fill="{INK}">{label}</text>')
        lx += 94
    s.append(f'<text x="{W - left}" y="78.5" font-size="12.5" fill="{INK2}" text-anchor="end">change</text>')
    # gridlines (recessive) every 10 or 20 units
    step = 10 if unit_max <= 70 else 20
    for v in range(0, int(unit_max) + 1, step):
        gx = left + plot * v / unit_max
        s.append(f'<line x1="{gx:.1f}" y1="{top - 6}" x2="{gx:.1f}" y2="{top + len(RESULTS) * group_h - 14}" stroke="{GRID}" stroke-width="1"/>')
        s.append(f'<text x="{gx:.1f}" y="{top + len(RESULTS) * group_h}" font-size="11" fill="{INK2}" text-anchor="middle">{v}</text>')
    for i, (machine, cond, avg, low) in enumerate(RESULTS):
        old, new, pct = (avg, low)[index]
        y0 = top + i * group_h
        s.append(f'<text x="{left}" y="{y0 + 10}" font-size="13" fill="{INK}"><tspan font-weight="600">{escape(machine)}</tspan>'
                 f'<tspan fill="{INK2}">&#160;&#160;· {escape(cond)}</tspan></text>')
        for k, (value, color) in enumerate(((old, OLD), (new, NEW))):
            y = y0 + 18 + k * (bar_h + gap)
            w = plot * value / unit_max
            s.append(f'<path d="{bar(left, y, w, bar_h)}" fill="{color}"/>')
            s.append(f'<text x="{left + w + 7:.1f}" y="{y + 14.5}" font-size="12.5" fill="{INK}" font-variant-numeric="tabular-nums">{value:.1f}</text>')
        s.append(f'<text x="{W - left}" y="{y0 + 18 + bar_h + 6}" font-size="17" font-weight="700" fill="{INK}" text-anchor="end">+{pct} %</text>')
    s.append(f'<text x="{left}" y="{H - 28}" font-size="11.5" fill="{INK2}">{escape(note[0])}</text>')
    s.append(f'<text x="{left}" y="{H - 12}" font-size="11.5" fill="{INK2}">{escape(note[1])}</text>')
    s.append('</svg>')
    path = os.path.join(OUT, name)
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(s) + '\n')
    print('wrote', path)


NOTE = ('Same two-player scenes on both versions, installed from scratch, runs alternated. Higher is better. Game update 1.0.5.',
        'The Deck runs at 15 W with automatic clocks. The laptop is an i7-14650HX at 540p internal 3D resolution.')

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    chart('benchmark-fps.svg', 'Average frame rate', 'Frames per second, v0.1.7.5 against v0.2.0', 0, 70, NOTE)
    chart('benchmark-lows.svg', '1 % low frame rate', 'FPS of the slowest 1 % of frames: fewer and shorter hitches', 1, 60, NOTE)
