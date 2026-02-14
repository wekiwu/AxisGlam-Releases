#!/usr/bin/env python3
"""
Fix ALL double-encoded UTF-8 characters in main.cpp.
Root cause: UTF-8 bytes were read as CP1252 then re-encoded to UTF-8.
Fix: reverse the process by building a replacement table.
"""

filepath = r"d:\Github\LaserApp\main.cpp"

with open(filepath, "rb") as f:
    data = f.read()

original_size = len(data)

def double_encode(correct_bytes):
    """Given correct UTF-8 bytes, produce what double-encoding via CP1252 would create."""
    result = bytearray()
    for b in correct_bytes:
        char = bytes([b]).decode('cp1252')
        result.extend(char.encode('utf-8'))
    return bytes(result)

# All characters that need fixing (from the comprehensive scan)
chars_to_fix = [
    '…',  # HORIZONTAL ELLIPSIS U+2026
    '‑',  # NON-BREAKING HYPHEN U+2011
    '°',  # DEGREE SIGN U+00B0
    '×',  # MULTIPLICATION SIGN U+00D7
    'Ø',  # LATIN CAPITAL O WITH STROKE U+00D8
    '•',  # BULLET U+2022
    '→',  # RIGHTWARDS ARROW U+2192
    '═',  # BOX DRAWINGS DOUBLE HORIZONTAL U+2550
    '–',  # EN DASH U+2013
    '²',  # SUPERSCRIPT TWO U+00B2
    '▶',  # BLACK RIGHT-POINTING TRIANGLE U+25B6
    '−',  # MINUS SIGN U+2212
    '·',  # MIDDLE DOT U+00B7
    '◀',  # BLACK LEFT-POINTING TRIANGLE U+25C0
    '●',  # BLACK CIRCLE U+25CF
    '○',  # WHITE CIRCLE U+25CB
    '≤',  # LESS-THAN OR EQUAL U+2264
    '▼',  # BLACK DOWN-POINTING TRIANGLE U+25BC
    '▲',  # BLACK UP-POINTING TRIANGLE U+25B2
    '⌂',  # HOUSE U+2302
    '▷',  # WHITE RIGHT-POINTING TRIANGLE U+25B7
    '▾',  # SMALL DOWN-POINTING TRIANGLE U+25BE
    '↑',  # UPWARDS ARROW U+2191
    '↓',  # DOWNWARDS ARROW U+2193
    '←',  # LEFTWARDS ARROW U+2190
    'µ',  # MICRO SIGN U+00B5
    '⚙',  # GEAR U+2699
    '\uFE0F',  # VARIATION SELECTOR-16 (emoji modifier)
    '🔄', # U+1F504
    '📦', # U+1F4E6
    '🎄', # U+1F384
    '🧩', # U+1F9E9
    '🗺', # U+1F5FA
    '🎯', # U+1F3AF
    '📱', # U+1F4F1
    '📊', # U+1F4CA
    '🏷', # U+1F3F7
    '—',  # EM DASH U+2014 (in case any remain)
    '"',  # LEFT DOUBLE QUOTATION MARK U+201C
    '"',  # RIGHT DOUBLE QUOTATION MARK U+201D
    ''',  # LEFT SINGLE QUOTATION MARK U+2018
    ''',  # RIGHT SINGLE QUOTATION MARK U+2019
    '™',  # TRADE MARK U+2122
    '€',  # EURO SIGN U+20AC
    '‹',  # SINGLE LEFT-POINTING ANGLE QUOTATION U+2039
    '›',  # SINGLE RIGHT-POINTING ANGLE QUOTATION U+203A
    'ƒ',  # LATIN SMALL F WITH HOOK U+0192
    'ˆ',  # MODIFIER LETTER CIRCUMFLEX ACCENT U+02C6
    '˜',  # SMALL TILDE U+02DC
    'Š',  # U+0160
    'š',  # U+0161
    'Ž',  # U+017D
    'ž',  # U+017E
    'Œ',  # U+0152
    'œ',  # U+0153
    'Ÿ',  # U+0178
]

# Build the replacement table: corrupted bytes → correct bytes
replacements = {}
for char in chars_to_fix:
    correct = char.encode('utf-8')
    try:
        corrupted = double_encode(correct)
    except (UnicodeDecodeError, UnicodeEncodeError):
        print(f"  Skipping {char!r} (U+{ord(char):04X}) - can't double-encode via CP1252")
        continue
    if corrupted != correct:
        replacements[corrupted] = correct

# Sort by length (longest first) to avoid partial matches
sorted_replacements = sorted(replacements.items(), key=lambda x: len(x[0]), reverse=True)

print(f"Built {len(sorted_replacements)} replacement rules")
print()

total_fixes = 0
for corrupted, correct in sorted_replacements:
    count = data.count(corrupted)
    if count > 0:
        char_display = correct.decode('utf-8')
        print(f"  {char_display!r} (U+{ord(char_display):04X}): {count} occurrences, "
              f"corrupted={corrupted.hex(' ')}, correct={correct.hex(' ')}")
        data = data.replace(corrupted, correct)
        total_fixes += count

print(f"\nTotal replacements: {total_fixes}")

# ─── Verification: scan for any remaining double-encoded sequences ───
# Check for common double-encoding signatures
# C3 A2 followed by E2 xx xx (3-byte char starting with E2)
# C3 83 followed by E2 xx xx or C2 xx (2-byte char C3 xx)  
# C3 82 followed by C2 xx (2-byte char C2 xx)

import re
# Scan for Ã (C3 83) which is a strong indicator of double-encoding of C3 xx sequences
remaining_c383 = data.count(b'\xc3\x83')
# Scan for Â (C3 82) which indicates double-encoding of C2 xx sequences
remaining_c382 = data.count(b'\xc3\x82')
# Scan for â (C3 A2) followed by high bytes (double-encoding of E2 xx xx)
remaining_c3a2_high = 0
pos = 0
while True:
    pos = data.find(b'\xc3\xa2', pos)
    if pos == -1:
        break
    if pos + 2 < len(data) and data[pos+2] >= 0x80:
        remaining_c3a2_high += 1
    pos += 1

print(f"\nRemaining double-encoding indicators:")
print(f"  Ã (C3 83) occurrences: {remaining_c383}")
print(f"  Â (C3 82) occurrences: {remaining_c382}")
print(f"  â + high byte: {remaining_c3a2_high}")

if remaining_c383 + remaining_c382 + remaining_c3a2_high > 0:
    # Show first few remaining issues
    print("\n  Sample remaining issues:")
    count = 0
    for pattern, label in [(b'\xc3\x83', 'Ã'), (b'\xc3\x82', 'Â')]:
        pos = 0
        while count < 10:
            pos = data.find(pattern, pos)
            if pos == -1:
                break
            context_start = max(0, pos - 20)
            context_end = min(len(data), pos + 30)
            context = data[context_start:context_end]
            try:
                ctx_str = context.decode('utf-8', errors='replace')
            except:
                ctx_str = repr(context)
            print(f"    {label} at offset {pos}: ...{ctx_str}...")
            pos += 1
            count += 1

new_size = len(data)
print(f"\nFile size: {original_size} → {new_size} (diff: {new_size - original_size})")

with open(filepath, "wb") as f:
    f.write(data)

print("Done!")
