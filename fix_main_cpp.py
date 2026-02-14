#!/usr/bin/env python3
"""Fix all remaining issues in main.cpp:
1. Corrupted em-dash characters in setWindowTitle (3 locations)
2. Corrupted multiplication sign in updateWorkspaceStatus
3. Remove zoom button and panels button from View toolbar
4. Restyle makeChip to blue compartment style with fixed width
"""
import sys

filepath = r"d:\Github\LaserApp\main.cpp"

with open(filepath, "rb") as f:
    data = f.read()

original_size = len(data)

# ─── 1. Fix corrupted em-dash (UTF-8 bytes for "â€"" = 0xC3 0xA2 0xC2 0x80 0xC2 0x93) ───
# The em-dash U+2014 encoded in UTF-8 is E2 80 94
# When double-encoded through CP1252→UTF-8 it becomes: C3 A2 C2 80 C2 94
# But we saw "â€"" which in UTF-8 is: C3 A2 E2 80 9C E2 80 9D  -- no that's not right either.
# Let's just search for the actual byte patterns in the file.

# First, let's find what bytes are actually at those locations.
# "AxisGlam " is ASCII, then the corrupted chars, then " SVG Editor"
marker = b"AxisGlam "
positions = []
start = 0
while True:
    pos = data.find(marker, start)
    if pos == -1:
        break
    positions.append(pos)
    start = pos + 1

print(f"Found 'AxisGlam ' at {len(positions)} positions: {positions}")

# Let's examine the bytes after "AxisGlam " at each position
for pos in positions:
    end = min(pos + 60, len(data))
    chunk = data[pos:end]
    print(f"  At {pos}: {chunk}")
    print(f"  Hex: {chunk.hex(' ')}")

# Also find the multiplication sign issue
marker2 = b"%1 "
mpositions = []
start = 0
while True:
    pos = data.find(b"Workspace: %1", start)
    if pos == -1:
        break
    end = min(pos + 40, len(data))
    chunk = data[pos:end]
    print(f"  Workspace marker at {pos}: {chunk}")
    print(f"  Hex: {chunk.hex(' ')}")
    mpositions.append(pos)
    start = pos + 1

print(f"\nNow fixing...")

# Strategy: Fix by replacing exact byte sequences
# The corrupted em-dash "â€"" in Windows-1252→UTF-8 double-encoding:
# â = C3 A2, € = E2 82 AC (or could be the smart quote), " = E2 80 9C, — ... 
# Actually let me just look at the raw bytes and search for them.

# Let's try all known mojibake patterns for em-dash (U+2014):
# Pattern 1: UTF-8 of â€" = C3 A2  C2 80  C2 94  (CP1252 reinterpretation)
# Pattern 2: â = E2, \x80 = 80, \x94 = 94  → raw E2 80 94 (this IS the em-dash itself in UTF-8)
# Pattern 3: The display shows "â€"" which are three characters:
#   â (U+00E2) → C3 A2 in UTF-8
#   € (U+20AC) → E2 82 AC in UTF-8 ... no
#   Actually "â€"" is likely: â (C3 A2) + \x80 + \x94 but \x80 and \x94 are not valid UTF-8 by themselves
# 
# Most likely: the file contains the raw bytes E2 80 94 which is actual em-dash U+2014.
# OR the file has been corrupted to contain C3 A2 C2 80 C2 94 (double-encoded).
# 
# Let me just search for both patterns.

em_dash_utf8 = b'\xe2\x80\x94'  # Actual em-dash U+2014 in UTF-8
em_dash_double = b'\xc3\xa2\xc2\x80\xc2\x94'  # Double-encoded

count1 = data.count(em_dash_utf8)
count2 = data.count(em_dash_double)
print(f"  em-dash UTF-8 (E2 80 94) occurrences: {count1}")
print(f"  em-dash double-encoded occurrences: {count2}")

# Also search for the multiplication sign
mult_utf8 = b'\xc3\x97'  # × U+00D7 in UTF-8
mult_double = b'\xc3\x83\xc2\x97'  # Double-encoded
mult_ascii = b' x '  # ASCII x

count3 = data.count(mult_utf8)
count4 = data.count(mult_double)
print(f"  mult sign UTF-8 (C3 97) occurrences: {count3}")
print(f"  mult sign double-encoded occurrences: {count4}")

# Let's also look for the specific "Ã—" pattern (UTF-8 of Ã = C3 83, and — = see above)
# Actually "Ã—" as displayed is: Ã (U+00C3 → C3 83 in UTF-8) + — ... no
# "Ã×" ... Let me think.
# × (U+00D7) in UTF-8 is C3 97. If the file was written in UTF-8 and then the bytes C3 97
# were later reinterpreted as latin1/cp1252 they'd show as Ã (C3) × (97 = — but 97 in cp1252 is nothing weird)
# Actually C3 97 in latin1 = Ã (C3) + · (97 is not standard) 
# Let's just search for the byte pattern around "Workspace: %1"

# Replace em-dashes with plain hyphen
if count1 > 0:
    data = data.replace(b'AxisGlam ' + em_dash_utf8 + b' SVG Editor', b'AxisGlam - SVG Editor')
    data = data.replace(b'AxisGlam ' + em_dash_utf8 + b' %1%2', b'AxisGlam - %1%2')
    print("  Replaced em-dash (UTF-8) patterns")
elif count2 > 0:
    data = data.replace(b'AxisGlam ' + em_dash_double + b' SVG Editor', b'AxisGlam - SVG Editor')
    data = data.replace(b'AxisGlam ' + em_dash_double + b' %1%2', b'AxisGlam - %1%2')
    print("  Replaced em-dash (double-encoded) patterns")

# Now check for any remaining "AxisGlam" lines that might still have issues
for pos in positions:
    end = min(pos + 60, len(data))
    chunk = data[pos:end]

# Fix multiplication sign in workspace status
# Search for the pattern "%1 <something> %2 %3" near "Workspace:"
workspace_marker = b'Workspace: %1 '
ws_pos = data.find(workspace_marker)
if ws_pos != -1:
    # Look at bytes right after "%1 "
    after = data[ws_pos + len(workspace_marker):ws_pos + len(workspace_marker) + 10]
    print(f"  After 'Workspace: %1 ': {after.hex(' ')}  repr={after}")
    # Try to find and replace: "%1 × %2" or "%1 Ã— %2" etc
    if mult_utf8 in after:
        old_pat = workspace_marker + mult_utf8 + b' %2 %3'
        new_pat = b'Workspace: %1 x %2 %3'
        data = data.replace(old_pat, new_pat)
        print("  Fixed multiplication sign (UTF-8 C3 97 -> 'x')")
    elif mult_double in after:
        old_pat = workspace_marker + mult_double + b' %2 %3'
        new_pat = b'Workspace: %1 x %2 %3'
        data = data.replace(old_pat, new_pat)
        print("  Fixed multiplication sign (double-encoded -> 'x')")
    else:
        # Try generic approach - replace whatever is between %1 and %2
        print(f"  WARNING: Unexpected bytes after Workspace marker, trying generic fix")
        # Find "%2" after the marker
        pct2 = data.find(b'%2', ws_pos + len(workspace_marker))
        if pct2 != -1 and pct2 - (ws_pos + len(workspace_marker)) < 10:
            old_segment = data[ws_pos:pct2 + 6]  # include "%2 %3"
            new_segment = b'Workspace: %1 x %2 %3'
            data = data.replace(old_segment, new_segment, 1)
            print(f"  Fixed workspace marker generically")

# ─── 2. Fix View Toolbar: Remove zoom button block and panels button block ───
# Find the zoom block: starts with "{" after configureToolbar, contains "zoomBtn"
# We need to remove from the "{" before "auto *zoomBtn" to the "}" after "viewToolbar->addWidget(zoomBtn)"
# And also remove the panels block

zoom_block_start = b'\t\t{\n\t\t\tauto *zoomBtn = new QToolButton(this);'
zoom_block_end = b'viewToolbar->addWidget(zoomBtn);\n\t\t}'

panels_block_start = b'\t\t{\n\t\t\tauto *panelsButton = new QToolButton(this);'
panels_block_end = b'viewToolbar->addWidget(panelsButton);\n\t\t}'

# Find and remove zoom block
zb_start = data.find(zoom_block_start)
if zb_start != -1:
    zb_end = data.find(zoom_block_end, zb_start)
    if zb_end != -1:
        zb_end += len(zoom_block_end)
        # Also consume trailing newline
        while zb_end < len(data) and data[zb_end:zb_end+1] in (b'\r', b'\n'):
            zb_end += 1
        removed = data[zb_start:zb_end]
        print(f"  Removing zoom block: {len(removed)} bytes at offset {zb_start}")
        data = data[:zb_start] + data[zb_end:]
    else:
        print("  WARNING: Could not find end of zoom block")
else:
    print("  Zoom block not found (may already be removed)")

# Find and remove panels block
pb_start = data.find(panels_block_start)
if pb_start != -1:
    pb_end = data.find(panels_block_end, pb_start)
    if pb_end != -1:
        pb_end += len(panels_block_end)
        while pb_end < len(data) and data[pb_end:pb_end+1] in (b'\r', b'\n'):
            pb_end += 1
        removed = data[pb_start:pb_end]
        print(f"  Removing panels block: {len(removed)} bytes at offset {pb_start}")
        data = data[:pb_start] + data[pb_end:]
    else:
        print("  WARNING: Could not find end of panels block")
else:
    print("  Panels block not found (may already be removed)")

# ─── 3. Fix makeChip styling ───
old_makechip = (
    b'auto makeChip = [this](const QString &text, const QString &tooltip) {\n'
    b'\t\t\tauto *label = new QLabel(text, this);\n'
    b'\t\t\tlabel->setToolTip(tooltip);\n'
    b'\t\t\tlabel->setCursor(Qt::PointingHandCursor);\n'
    b'\t\t\tlabel->setMaximumWidth(180);\n'
    b'\t\t\tlabel->setAlignment(Qt::AlignCenter);\n'
    b'\t\t\tlabel->setStyleSheet(\n'
    b'\t\t\t\t"QLabel {"\n'
    b'\t\t\t\t" color: #e6edf3;"\n'
    b'\t\t\t\t" background-color: rgba(20, 24, 32, 200);"\n'
    b'\t\t\t\t" border: 1px solid rgba(148, 163, 184, 0.25);"\n'
    b'\t\t\t\t" border-radius: 9px;"\n'
    b'\t\t\t\t" padding: 2px 8px;"\n'
    b'\t\t\t\t" }"\n'
    b'\t\t\t);\n'
    b'\t\t\treturn label;\n'
    b'\t\t};'
)

new_makechip = (
    b'auto makeChip = [this](const QString &text, const QString &tooltip) {\n'
    b'\t\t\tauto *label = new QLabel(text, this);\n'
    b'\t\t\tlabel->setToolTip(tooltip);\n'
    b'\t\t\tlabel->setCursor(Qt::PointingHandCursor);\n'
    b'\t\t\tlabel->setFixedWidth(160);\n'
    b'\t\t\tlabel->setAlignment(Qt::AlignCenter);\n'
    b'\t\t\tlabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);\n'
    b'\t\t\tlabel->setStyleSheet(\n'
    b'\t\t\t\t"QLabel {"\n'
    b'\t\t\t\t" color: #e6edf3;"\n'
    b'\t\t\t\t" background-color: rgba(30, 100, 200, 180);"\n'
    b'\t\t\t\t" border: 1px solid rgba(80, 160, 255, 0.35);"\n'
    b'\t\t\t\t" border-radius: 10px;"\n'
    b'\t\t\t\t" padding: 3px 10px;"\n'
    b'\t\t\t\t" font-size: 11px;"\n'
    b'\t\t\t\t" }"\n'
    b'\t\t\t);\n'
    b'\t\t\treturn label;\n'
    b'\t\t};'
)

if old_makechip in data:
    data = data.replace(old_makechip, new_makechip, 1)
    print("  Replaced makeChip styling with blue compartment style + fixed width")
else:
    print("  WARNING: Could not find makeChip old pattern, trying flexible approach")
    # Try with \r\n line endings
    old_mc_crlf = old_makechip.replace(b'\n', b'\r\n')
    new_mc_crlf = new_makechip.replace(b'\n', b'\r\n')
    if old_mc_crlf in data:
        data = data.replace(old_mc_crlf, new_mc_crlf, 1)
        print("  Replaced makeChip (CRLF) styling with blue compartment style + fixed width")
    else:
        print("  WARNING: Could not match makeChip at all!")

# ─── 4. Remove redundant setMaximumWidth(180) on individual chips ───
# Since makeChip now sets setFixedWidth(160), the extra setMaximumWidth calls are redundant
for chip_name in [b'machineStatusLabel_', b'materialLibraryStatusLabel_', b'rasterToolsStatusLabel_', b'cameraStatusChip_']:
    pattern = chip_name + b'->setMaximumWidth(180);'
    if pattern in data:
        # Remove the line (and surrounding whitespace/newline)
        pos = data.find(pattern)
        # Find start of line
        line_start = data.rfind(b'\n', 0, pos) + 1
        # Find end of line
        line_end = data.find(b'\n', pos)
        if line_end != -1:
            line_end += 1  # include the newline
        data = data[:line_start] + data[line_end:]
        print(f"  Removed redundant setMaximumWidth for {chip_name.decode()}")

# ─── Verification ───
new_size = len(data)
print(f"\nOriginal size: {original_size}, New size: {new_size}, Diff: {new_size - original_size}")

# Verify no more corrupted chars
remaining_emdash = data.count(em_dash_utf8)
remaining_mult = data.count(mult_utf8)
print(f"Remaining em-dash occurrences: {remaining_emdash}")
print(f"Remaining mult-sign occurrences: {remaining_mult}")

# Verify zoom and panels blocks are gone
if b'zoomBtn' in data:
    # Check if it's in the viewToolbar section
    if b'viewToolbar->addWidget(zoomBtn)' in data:
        print("WARNING: zoomBtn still in viewToolbar!")
    else:
        print("zoomBtn references exist but not in viewToolbar (OK if in menu bar)")
else:
    print("zoomBtn completely removed")

if b'panelsButton' in data:
    if b'viewToolbar->addWidget(panelsButton)' in data:
        print("WARNING: panelsButton still in viewToolbar!")
    else:
        print("panelsButton references exist but not in viewToolbar (OK)")
else:
    print("panelsButton completely removed")

# Write the fixed file
with open(filepath, "wb") as f:
    f.write(data)

print(f"\nDone! File written successfully.")
