#!/usr/bin/env python3
"""Fix the remaining corrupted characters that have CP1252-undefined bytes (0x8D, 0x8F, 0x90)."""

filepath = r"d:\Github\LaserApp\main.cpp"

with open(filepath, "rb") as f:
    data = f.read()

original_size = len(data)

# Characters with bytes in the undefined CP1252 range (81, 8D, 8F, 90, 9D)
# These map to control codes C2 8x in the double-encoding
replacements = {
    # ═ (U+2550) = E2 95 90 → double-encoded via raw byte mapping (95→E2 80 A2, 90→C2 90)
    b'\xc3\xa2\xe2\x80\xa2\xc2\x90': b'\xe2\x95\x90',  # ═
    
    # ● (U+25CF) = E2 97 8F → (97→E2 80 94, 8F→C2 8F)
    b'\xc3\xa2\xe2\x80\x94\xc2\x8f': b'\xe2\x97\x8f',  # ●
    
    # ← (U+2190) = E2 86 90 → (86→E2 80 A0, 90→C2 90)
    b'\xc3\xa2\xe2\x80\xa0\xc2\x90': b'\xe2\x86\x90',  # ←
    
    # Variation Selector 16 (U+FE0F) = EF B8 8F → (EF→C3 AF, B8→C2 B8, 8F→C2 8F)
    b'\xc3\xaf\xc2\xb8\xc2\x8f': b'\xef\xb8\x8f',  # FE0F
    
    # 🏷 (U+1F3F7) = F0 9F 8F B7 → (F0→C3 B0, 9F→C5 B8, 8F→C2 8F, B7→C2 B7)
    b'\xc3\xb0\xc5\xb8\xc2\x8f\xc2\xb7': b'\xf0\x9f\x8f\xb7',  # 🏷
}

total = 0
for corrupted, correct in sorted(replacements.items(), key=lambda x: len(x[0]), reverse=True):
    count = data.count(corrupted)
    if count > 0:
        char = correct.decode('utf-8')
        print(f"  {char!r}: {count} occurrences")
        data = data.replace(corrupted, correct)
        total += count

print(f"\nFixed {total} additional occurrences")

new_size = len(data)
print(f"File size: {original_size} → {new_size} (diff: {new_size - original_size})")

# Quick verification
for label, pattern in [('═', b'\xe2\x95\x90'), ('●', b'\xe2\x97\x8f'), ('←', b'\xe2\x86\x90')]:
    print(f"  Correct {label} count: {data.count(pattern)}")

with open(filepath, "wb") as f:
    f.write(data)

print("Done!")
