#!/usr/bin/env python3
"""Fix remaining issues in main.cpp - corrected version with proper CRLF and byte patterns."""

filepath = r"d:\Github\LaserApp\main.cpp"

with open(filepath, "rb") as f:
    data = f.read()

original_size = len(data)

# ─── 1. Fix corrupted em-dash ───
# The triple-encoded em-dash is: C3 A2 E2 82 AC E2 80 9D
corrupted_emdash = b'\xc3\xa2\xe2\x82\xac\xe2\x80\x9d'
count_emdash = data.count(corrupted_emdash)
print(f"Corrupted em-dash occurrences: {count_emdash}")

# Replace ALL occurrences with plain hyphen
data = data.replace(corrupted_emdash, b'-')
print(f"  Replaced {count_emdash} corrupted em-dash sequences with '-'")

# Verify the workspace fix from previous run (should already be fixed)
ws_check = data.find(b'Workspace: %1 ')
if ws_check != -1:
    after = data[ws_check+14:ws_check+30]
    print(f"  Workspace after fix: {after}")

# ─── 2. Fix View Toolbar: Remove zoom and panels blocks ───
# Use CRLF line endings since file uses them
zoom_start_marker = b'{\r\n\t\t\tauto *zoomBtn = new QToolButton(this);'
zoom_end_marker = b'viewToolbar->addWidget(zoomBtn);\r\n\t\t}'

zb_pos = data.find(zoom_start_marker)
if zb_pos != -1:
    # Go back to include the leading tab and brace
    actual_start = zb_pos  # the '{' character
    # Find end
    zb_end = data.find(zoom_end_marker, zb_pos)
    if zb_end != -1:
        zb_end += len(zoom_end_marker)
        # Consume trailing CRLF
        while zb_end < len(data) and data[zb_end:zb_end+1] in (b'\r', b'\n'):
            zb_end += 1
        print(f"  Removing zoom block: offset {actual_start} to {zb_end} ({zb_end - actual_start} bytes)")
        data = data[:actual_start] + data[zb_end:]
    else:
        print("  WARNING: Could not find zoom block end")
else:
    print("  Zoom block start not found")

panels_start_marker = b'{\r\n\t\t\tauto *panelsButton = new QToolButton(this);'
panels_end_marker = b'viewToolbar->addWidget(panelsButton);\r\n\t\t}'

pb_pos = data.find(panels_start_marker)
if pb_pos != -1:
    actual_start = pb_pos
    pb_end = data.find(panels_end_marker, pb_pos)
    if pb_end != -1:
        pb_end += len(panels_end_marker)
        while pb_end < len(data) and data[pb_end:pb_end+1] in (b'\r', b'\n'):
            pb_end += 1
        print(f"  Removing panels block: offset {actual_start} to {pb_end} ({pb_end - actual_start} bytes)")
        data = data[:actual_start] + data[pb_end:]
    else:
        print("  WARNING: Could not find panels block end")
else:
    print("  Panels block start not found")

# ─── 3. Fix makeChip styling ───
old_mc = (
    b'auto makeChip = [this](const QString &text, const QString &tooltip) {\r\n'
    b'\t\t\tauto *label = new QLabel(text, this);\r\n'
    b'\t\t\tlabel->setToolTip(tooltip);\r\n'
    b'\t\t\tlabel->setCursor(Qt::PointingHandCursor);\r\n'
    b'\t\t\tlabel->setMaximumWidth(180);\r\n'
    b'\t\t\tlabel->setAlignment(Qt::AlignCenter);\r\n'
    b'\t\t\tlabel->setStyleSheet(\r\n'
    b'\t\t\t\t"QLabel {"\r\n'
    b'\t\t\t\t" color: #e6edf3;"\r\n'
    b'\t\t\t\t" background-color: rgba(20, 24, 32, 200);"\r\n'
    b'\t\t\t\t" border: 1px solid rgba(148, 163, 184, 0.25);"\r\n'
    b'\t\t\t\t" border-radius: 9px;"\r\n'
    b'\t\t\t\t" padding: 2px 8px;"\r\n'
    b'\t\t\t\t" }"\r\n'
    b'\t\t\t);\r\n'
    b'\t\t\treturn label;\r\n'
    b'\t\t};'
)

new_mc = (
    b'auto makeChip = [this](const QString &text, const QString &tooltip) {\r\n'
    b'\t\t\tauto *label = new QLabel(text, this);\r\n'
    b'\t\t\tlabel->setToolTip(tooltip);\r\n'
    b'\t\t\tlabel->setCursor(Qt::PointingHandCursor);\r\n'
    b'\t\t\tlabel->setFixedWidth(160);\r\n'
    b'\t\t\tlabel->setAlignment(Qt::AlignCenter);\r\n'
    b'\t\t\tlabel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);\r\n'
    b'\t\t\tlabel->setStyleSheet(\r\n'
    b'\t\t\t\t"QLabel {"\r\n'
    b'\t\t\t\t" color: #e6edf3;"\r\n'
    b'\t\t\t\t" background-color: rgba(30, 100, 200, 180);"\r\n'
    b'\t\t\t\t" border: 1px solid rgba(80, 160, 255, 0.35);"\r\n'
    b'\t\t\t\t" border-radius: 10px;"\r\n'
    b'\t\t\t\t" padding: 3px 10px;"\r\n'
    b'\t\t\t\t" font-size: 11px;"\r\n'
    b'\t\t\t\t" }"\r\n'
    b'\t\t\t);\r\n'
    b'\t\t\treturn label;\r\n'
    b'\t\t};'
)

if old_mc in data:
    data = data.replace(old_mc, new_mc, 1)
    print("  Replaced makeChip with blue compartment style + fixed width")
else:
    # Debug: find the actual makeChip content
    mc_pos = data.find(b'auto makeChip = [this]')
    if mc_pos != -1:
        chunk = data[mc_pos:mc_pos+600]
        print(f"  makeChip found at offset {mc_pos}")
        # Show raw bytes around it for debugging
        print(f"  First 200 bytes: {chunk[:200]}")
        
        # Try to find the end of the lambda
        end_marker = b'return label;\r\n\t\t};'
        end_pos = data.find(end_marker, mc_pos)
        if end_pos != -1:
            end_pos += len(end_marker)
            old_actual = data[mc_pos:end_pos]
            print(f"  Actual makeChip block ({len(old_actual)} bytes)")
            # Replace the entire block
            data = data[:mc_pos] + new_mc + data[end_pos:]
            print("  Replaced makeChip (using flexible match)")
        else:
            print("  Could not find makeChip end marker")
    else:
        print("  makeChip not found at all!")

# ─── Verification ───
new_size = len(data)
print(f"\nOriginal: {original_size}, New: {new_size}, Diff: {new_size - original_size}")

# Check for remaining corrupted em-dash
remaining = data.count(corrupted_emdash)
print(f"Remaining corrupted em-dashes: {remaining}")

# Check zoom/panels
if b'viewToolbar->addWidget(zoomBtn)' in data:
    print("WARNING: zoomBtn still in viewToolbar!")
else:
    print("OK: zoomBtn removed from viewToolbar")

if b'viewToolbar->addWidget(panelsButton)' in data:
    print("WARNING: panelsButton still in viewToolbar!")
else:
    print("OK: panelsButton removed from viewToolbar")

# Check makeChip style
if b'rgba(30, 100, 200, 180)' in data:
    print("OK: makeChip has blue compartment style")
else:
    print("WARNING: makeChip blue style not found")

if b'setFixedWidth(160)' in data:
    print("OK: makeChip has fixed width")
else:
    print("WARNING: setFixedWidth not found")

# Write
with open(filepath, "wb") as f:
    f.write(data)

print("\nDone!")
