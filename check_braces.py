#!/usr/bin/env python3
import re
import sys

fname = sys.argv[1]
with open(fname, 'r', encoding='utf-8', errors='ignore') as f:
    lines = f.readlines()

brace_count = 0
func_start = None
func_name = None

for i, line in enumerate(lines, 1):
    if re.match(r'^(void|bool|int|QRectF|QString|QIcon|SvgDocument|double|QPointF) MainWindow::', line):
        if func_start and brace_count != 0:
            print(f'{fname}:{func_start}: {func_name} - Brace mismatch: {brace_count}')
        func_start = i
        func_name = line.strip()
        brace_count = 0

    brace_count += line.count('{') - line.count('}')

if func_start and brace_count != 0:
    print(f'{fname}:{func_start}: {func_name} - Brace mismatch: {brace_count}')
