import re
from math import hypot

import sys
from pathlib import Path

args = sys.argv[1:]
if args:
    files = [Path(a) for a in args]
else:
    files = [Path(r'D:/Github/LaserApp/exact.gcode'), Path(r'D:/Github/LaserApp/none.gcode'), Path(r'D:/Github/LaserApp/greed_fast.gcode'), Path(r'D:/Github/LaserApp/greedy_better.gcode'), Path(r'D:/Github/LaserApp/multistart.gcode')]
cur_x = None
cur_y = None
rapid_f = 3000.0
feed_f = 800.0

total_g0 = 0.0
count_g0 = 0
total_g1 = 0.0
count_g1 = 0

re_f = re.compile(r'F\s*([0-9]+(?:\.[0-9]+)?)')
re_x = re.compile(r'X\s*([\-0-9\.]+)')
re_y = re.compile(r'Y\s*([\-0-9\.]+)')

def analyze(path):
    cur_x = None
    cur_y = None
    rapid_f = 3000.0
    feed_f = 800.0
    total_g0 = 0.0
    count_g0 = 0
    total_g1 = 0.0
    count_g1 = 0
    try:
        with open(path, 'r', encoding='utf-8', errors='ignore') as f:
            for ln in f:
                ln = ln.strip()
                if not ln:
                    continue
                # update F if present and determine whether it applies to G0 or G1
                fmatch = re_f.search(ln)
                if fmatch:
                    fval = float(fmatch.group(1))
                    if ln.startswith(('G0','G00')):
                        rapid_f = fval
                    elif ln.startswith(('G1','G01')):
                        feed_f = fval
                if ln.startswith(('G0','G00')):
                    xm = re_x.search(ln); ym = re_y.search(ln)
                    if xm and ym:
                        x = float(xm.group(1)); y = float(ym.group(1))
                        if cur_x is not None and cur_y is not None:
                            d = hypot(x-cur_x, y-cur_y)
                            total_g0 += d; count_g0 += 1
                        cur_x, cur_y = x, y
                elif ln.startswith(('G1','G01')):
                    xm = re_x.search(ln); ym = re_y.search(ln)
                    if xm and ym:
                        x = float(xm.group(1)); y = float(ym.group(1))
                        if cur_x is not None and cur_y is not None:
                            d = hypot(x-cur_x, y-cur_y)
                            total_g1 += d; count_g1 += 1
                        cur_x, cur_y = x, y
                else:
                    pass
    except FileNotFoundError:
        print(f'File not found: {path}')
        return None

    # compute times (seconds)
    time_g0 = (total_g0 / rapid_f) * 60.0 if rapid_f > 0 else 0.0
    time_g1 = (total_g1 / feed_f) * 60.0 if feed_f > 0 else 0.0
    time_total = time_g0 + time_g1
    return {
        'file': str(path), 'g0_count': count_g0, 'g0_dist': total_g0, 'g0_time_s': time_g0,
        'g1_count': count_g1, 'g1_dist': total_g1, 'g1_time_s': time_g1,
        'total_time_s': time_total, 'rapid_f': rapid_f, 'feed_f': feed_f
    }

results = []
for p in files:
    r = analyze(p)
    if r:
        results.append(r)

if not results:
    print('No files analyzed.')
    sys.exit(1)

# Print comparison table
print(f"{'file':40} {'G0s':>6} {'G0_mm':>10} {'G0_s':>8} {'G1s':>7} {'G1_mm':>11} {'G1_s':>9} {'Total_s':>9}")
for r in results:
    name = Path(r['file']).name
    print(f"{name:40} {r['g0_count']:6d} {r['g0_dist']:10.3f} {r['g0_time_s']:8.2f} {r['g1_count']:7d} {r['g1_dist']:11.3f} {r['g1_time_s']:9.2f} {r['total_time_s']:9.2f}")
sys.exit(0)
        
