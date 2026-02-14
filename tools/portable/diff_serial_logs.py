#!/usr/bin/env python3
"""
diff_serial_logs.py
Copied to tools/portable for easy transfer.
Usage:
  python diff_serial_logs.py vendor.log laserapp.log
"""
import sys
import re
import difflib

CMD_RE = re.compile(r"^[ \t]*([GM]\d+).*", re.IGNORECASE)

def extract_commands(log_path):
    cmds = []
    try:
        with open(log_path, 'r', encoding='utf-8', errors='replace') as f:
            lines = [l.rstrip('\n') for l in f]
    except Exception as e:
        print(f"Failed to open {log_path}: {e}")
        return cmds
    i = 0
    while i < len(lines):
        line = lines[i]
        if 'bytes' in line and (i + 1) < len(lines):
            payload = lines[i+1].strip()
            for pl in payload.splitlines():
                m = CMD_RE.match(pl)
                if m:
                    cmd = ' '.join(pl.split())
                    cmds.append(cmd)
            i += 2
            continue
        m = CMD_RE.match(line)
        if m:
            cmds.append(' '.join(line.split()))
        i += 1
    return cmds

def main():
    if len(sys.argv) != 3:
        print("Usage: python diff_serial_logs.py vendor.log laserapp.log")
        sys.exit(2)
    a = extract_commands(sys.argv[1])
    b = extract_commands(sys.argv[2])
    print(f"{len(a)} commands in {sys.argv[1]}, {len(b)} commands in {sys.argv[2]}")
    diff = difflib.unified_diff(a, b, fromfile=sys.argv[1], tofile=sys.argv[2], lineterm='')
    any_diff = False
    for l in diff:
        any_diff = True
        print(l)
    if not any_diff:
        print("No differences in extracted G/M commands.")

if __name__ == '__main__':
    main()
