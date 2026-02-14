import re
from collections import defaultdict

path = r'D:/Github/LaserApp/test.gcode'
rows = defaultdict(list)

s_re = re.compile(r'\bS\s*=?\s*([0-9]+(?:\.[0-9]+)?)', re.IGNORECASE)
xy_re = re.compile(r'X\s*([\-0-9\.]+).*?Y\s*([\-0-9\.]+)', re.IGNORECASE)

with open(path, 'r', encoding='utf-8', errors='ignore') as f:
    for ln in f:
        ln = ln.strip()
        if not ln:
            continue
        if ln.startswith(';'):
            continue
        if ln.startswith('G1') or ln.startswith('G01'):
            s_match = s_re.search(ln)
            if not s_match:
                continue
            s_val = float(s_match.group(1))
            if s_val <= 0:
                continue
            xy = xy_re.search(ln)
            if not xy:
                continue
            x = float(xy.group(1))
            y = float(xy.group(2))
            yk = round(y, 3)
            rows[yk].append(x)

spans = []
for y, xs in rows.items():
    spans.append((y, min(xs), max(xs), max(xs) - min(xs), len(xs)))

spans.sort(key=lambda t: t[3], reverse=True)
rows_count = len(spans)
avg = sum(t[3] for t in spans) / rows_count if rows_count else 0

print(f'Rows with laser-on: {rows_count}')
print(f'Avg span (mm): {avg:.3f}')
print('\nTop 10 widest spans:')
for t in spans[:10]:
    print(f'Y={t[0]:.3f}  MinX={t[1]:.3f}  MaxX={t[2]:.3f}  Span={t[3]:.3f}  Hits={t[4]}')

# Simple travel stats: count G0 moves

g0 = 0
g1 = 0
with open(path, 'r', encoding='utf-8', errors='ignore') as f:
    for ln in f:
        ln = ln.strip()
        if ln.startswith('G0') or ln.startswith('G00'):
            g0 += 1
        if ln.startswith('G1') or ln.startswith('G01'):
            g1 += 1

print('\nMotion counts:')
print(f'G0 moves: {g0}')
print(f'G1 moves: {g1}')
