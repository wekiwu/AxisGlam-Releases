#!/usr/bin/env python3

with open('main.cpp', 'r', encoding='utf-8') as f:
    lines = f.readlines()

# Process lines to fix triple-argument makeChip calls
new_lines = []
i = 0
while i < len(lines):
    line = lines[i]
    
    # Check if this line has a status label with makeChip and contains commas
    if '= makeChip(' in line and 'StatusLabel_' in line or 'cameraStatusChip_' in line:
        # Check for multiple commas in make Chip call (indicating 3+ arguments)
        open_paren = line.find('makeChip(')
        if open_paren >= 0:
            # Collect full function call
            full_call = line[open_paren:]
            j = i
            paren_count = 0
            call_complete = False
            
            while not call_complete and j < len(lines):
                for ch in full_call:
                    if ch == '(':
                        paren_count += 1
                    elif ch == ')':
                        paren_count -= 1
                        if paren_count == 0:
                            call_complete = True
                            break
                if not call_complete:
                    j += 1
                    if j < len(lines):
                        full_call += lines[j]
            
            # Count commas in the call
            comma_count = full_call[0:full_call.rfind(')')].count(',')
            
            if comma_count >= 2:
                # This has 3+ arguments, need to remove the last "tooltip"
                # Find the position of the last comma
                partial = full_call[:full_call.rfind(')')]
                last_comma = partial.rfind(',')
                
                # Find the matching quote before this last arg
                before_last = partial[:last_comma]
                last_quote = before_last.rfind('"')
                
                if last_quote >= 0:
                    # Remove from second-to-last comma to last )
                    fixed_call = before_last[:before_last.rfind(',')] + full_call[full_call.rfind(')'):]
                    
                    # Replace in lines
                    indent = line[:open_paren]
                    new_lines.append(indent + fixed_call)
                    
                    # Skip the lines that were part of the old call
                    i = j + 1
                    continue
    
    new_lines.append(line)
    i += 1

with open('main.cpp', 'w', encoding='utf-8') as f:
    f.writelines(new_lines)

print('Removed duplicate tooltip arguments from makeChip calls')
