#!/usr/bin/env python3
"""Final fix script - handles double-spaced CRLF lines in main.cpp."""

filepath = r"d:\Github\LaserApp\main.cpp"

with open(filepath, "rb") as f:
    data = f.read()

original_size = len(data)

# ─── 1. Remove zoom block from view toolbar ───
# Find the opening brace before zoomBtn (the block starts with a standalone brace on its own line)
zoom_marker = b'auto *zoomBtn = new QToolButton(this);'
zoom_end_marker = b'viewToolbar->addWidget(zoomBtn);'

zb_pos = data.find(zoom_marker)
if zb_pos != -1:
    # Scan backwards to find the '{' that opens this block
    scan = zb_pos - 1
    while scan > 0 and data[scan:scan+1] in (b'\r', b'\n', b'\t', b' '):
        scan -= 1
    if data[scan:scan+1] == b'{':
        block_start = scan
        # Scan further back to include leading whitespace/newlines for the brace line
        while block_start > 0 and data[block_start-1:block_start] in (b'\t', b' '):
            block_start -= 1
        # Include preceding newline(s)
        while block_start > 0 and data[block_start-1:block_start] in (b'\r', b'\n'):
            block_start -= 1
    else:
        block_start = zb_pos

    # Find end: closing brace after viewToolbar->addWidget(zoomBtn);
    zb_end = data.find(zoom_end_marker, zb_pos)
    if zb_end != -1:
        zb_end += len(zoom_end_marker)
        # Skip to end of this line
        while zb_end < len(data) and data[zb_end:zb_end+1] in (b'\r', b'\n'):
            zb_end += 1
        # Find the closing '}'
        scan2 = zb_end
        while scan2 < len(data) and data[scan2:scan2+1] in (b'\r', b'\n', b'\t', b' '):
            scan2 += 1
        if data[scan2:scan2+1] == b'}':
            zb_end = scan2 + 1
            # Consume trailing newlines
            while zb_end < len(data) and data[zb_end:zb_end+1] in (b'\r', b'\n'):
                zb_end += 1

        removed = data[block_start:zb_end]
        print(f"  Removing zoom block: {len(removed)} bytes")
        data = data[:block_start] + data[zb_end:]
    else:
        print("  WARNING: zoom end not found")
else:
    print("  Zoom block already removed or not found")

# ─── 2. Remove panels block from view toolbar ───
panels_marker = b'auto *panelsButton = new QToolButton(this);'
panels_end_marker = b'viewToolbar->addWidget(panelsButton);'

pb_pos = data.find(panels_marker)
if pb_pos != -1:
    scan = pb_pos - 1
    while scan > 0 and data[scan:scan+1] in (b'\r', b'\n', b'\t', b' '):
        scan -= 1
    if data[scan:scan+1] == b'{':
        block_start = scan
        while block_start > 0 and data[block_start-1:block_start] in (b'\t', b' '):
            block_start -= 1
        while block_start > 0 and data[block_start-1:block_start] in (b'\r', b'\n'):
            block_start -= 1
    else:
        block_start = pb_pos

    pb_end = data.find(panels_end_marker, pb_pos)
    if pb_end != -1:
        pb_end += len(panels_end_marker)
        while pb_end < len(data) and data[pb_end:pb_end+1] in (b'\r', b'\n'):
            pb_end += 1
        scan2 = pb_end
        while scan2 < len(data) and data[scan2:scan2+1] in (b'\r', b'\n', b'\t', b' '):
            scan2 += 1
        if data[scan2:scan2+1] == b'}':
            pb_end = scan2 + 1
            while pb_end < len(data) and data[pb_end:pb_end+1] in (b'\r', b'\n'):
                pb_end += 1

        removed = data[block_start:pb_end]
        print(f"  Removing panels block: {len(removed)} bytes")
        data = data[:block_start] + data[pb_end:]
    else:
        print("  WARNING: panels end not found")
else:
    print("  Panels block already removed or not found")

# ─── 3. Fix makeChip ───
mc_marker = b'auto makeChip = [this](const QString &text, const QString &tooltip) {'
mc_pos = data.find(mc_marker)
if mc_pos != -1:
    # Find the end of the lambda: "return label;" followed eventually by "};"
    return_pos = data.find(b'return label;', mc_pos)
    if return_pos != -1:
        # Find "};" after "return label;"
        closing = data.find(b'};', return_pos)
        if closing != -1:
            end_pos = closing + 2  # include "};"
            old_block = data[mc_pos:end_pos]
            print(f"  Found makeChip block: {len(old_block)} bytes")
            
            # Detect line ending pattern (are lines separated by \r\n\r\n or \r\n?)
            if b'\r\n\r\n' in old_block:
                NL = b'\r\n\r\n'
            else:
                NL = b'\r\n'
            
            new_block = (
                b'auto makeChip = [this](const QString &text, const QString &tooltip) {' + NL +
                b'\t\t\tauto *label = new QLabel(text, this);' + NL +
                b'\t\t\tlabel->setToolTip(tooltip);' + NL +
                b'\t\t\tlabel->setCursor(Qt::PointingHandCursor);' + NL +
                b'\t\t\tlabel->setFixedWidth(160);' + NL +
                b'\t\t\tlabel->setAlignment(Qt::AlignCenter);' + NL +
                b'\t\t\tlabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);' + NL +
                b'\t\t\tlabel->setStyleSheet(' + NL +
                b'\t\t\t\t"QLabel {"' + NL +
                b'\t\t\t\t" color: #e6edf3;"' + NL +
                b'\t\t\t\t" background-color: rgba(30, 100, 200, 180);"' + NL +
                b'\t\t\t\t" border: 1px solid rgba(80, 160, 255, 0.35);"' + NL +
                b'\t\t\t\t" border-radius: 10px;"' + NL +
                b'\t\t\t\t" padding: 3px 10px;"' + NL +
                b'\t\t\t\t" font-size: 11px;"' + NL +
                b'\t\t\t\t" }"' + NL +
                b'\t\t\t);' + NL +
                b'\t\t\treturn label;' + NL +
                b'\t\t};'
            )
            
            data = data[:mc_pos] + new_block + data[end_pos:]
            print("  Replaced makeChip with blue compartment style + fixed width")
        else:
            print("  WARNING: Could not find closing }; for makeChip")
    else:
        print("  WARNING: Could not find 'return label;' in makeChip")
else:
    print("  makeChip not found!")

# ─── Verification ───
new_size = len(data)
print(f"\nOriginal: {original_size}, New: {new_size}, Diff: {new_size - original_size}")

if b'viewToolbar->addWidget(zoomBtn)' in data:
    print("FAIL: zoomBtn still in viewToolbar!")
else:
    print("OK: zoomBtn removed")

if b'viewToolbar->addWidget(panelsButton)' in data:
    print("FAIL: panelsButton still in viewToolbar!")
else:
    print("OK: panelsButton removed")

if b'rgba(30, 100, 200, 180)' in data:
    print("OK: blue compartment style applied")
else:
    print("FAIL: blue style not found")

if b'setFixedWidth(160)' in data:
    print("OK: fixed width set")
else:
    print("FAIL: fixed width not found")

# Check title bar
title_check = data.find(b'AxisGlam - SVG Editor')
if title_check != -1:
    print("OK: title bar has clean dash")
else:
    print("INFO: title bar not found with 'AxisGlam - SVG Editor'")
    # Check what's there
    pos = data.find(b'AxisGlam ')
    while pos != -1 and pos < len(data):
        after = data[pos:pos+50]
        if b'SVG' in after or b'%1%2' in after or b'Recovered' in after:
            print(f"  Title at offset {pos}: {after}")
        pos = data.find(b'AxisGlam ', pos+1)

with open(filepath, "wb") as f:
    f.write(data)

print("\nDone!")
