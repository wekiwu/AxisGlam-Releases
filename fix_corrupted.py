#!/usr/bin/env python3
# Fix corrupted UTF-8 sequences in main.cpp

with open('main.cpp', 'rb') as f:
    content = f.read()

# The corrupted em-dash appears to be mojibake from a UTF-8 to ASCII/Latin1 conversion
# Replace the corrupted patterns with proper simple dashes
replacements = [
    # Corrupted em-dash patterns
    (b'Workspace: \xc3\xa2\xe2\x82\xac\xe2\x80\x9d', b'Workspace: -'),  # "Ã¢â‚¬â€ -> -'"
    (b'Grid: -\xe2\x82\xac\xe2\x80\x9d', b'Grid: -'),  # "-â‚¬â€ -> -"
    (b'Zoom: \xc3\xa2\xe2\x82\xac\xe2\x80\x9d', b'Zoom: -'),  # Try for Zoom too
]

original_len = len(content)
for old, new in replacements:
    if old in content:
        print(f"Found and replacing corrupted pattern {len(old)} bytes")
        content = content.replace(old, new)
    else:
        print(f"Pattern not found in binary (trying display): {old}")

# Write back the file
with open('main.cpp', 'wb') as f:
    f.write(content)

new_len = len(content)
print(f'File size changed from {original_len} to {new_len} bytes')
print('Done fixing main.cpp')
