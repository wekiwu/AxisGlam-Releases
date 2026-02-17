#!/usr/bin/env python3
"""
extract_batch4.py  -  Extract functions from main.cpp and append them
to the appropriate mainwindow_*.cpp target files.

For each function we:
  1. Find the definition line by searching for the function name
  2. Extract the full body using brace counting
  3. Strip one level of leading tab indentation
  4. Fix the signature:
       - remove leading 'static' keyword
       - add 'MainWindow::' prefix before the function name
       - remove default parameter values (keep in header only)
  5. Append the result to the designated target file
"""

import re, os, sys

MAIN_CPP = r"D:\Github\LaserApp\main.cpp"
BASE_DIR = r"D:\Github\LaserApp"

# ---------------------------------------------------------------------------
# Function definitions: (func_name, approx_line_hint, target_file)
#   approx_line_hint is used to disambiguate if there are multiple matches.
#   For investigated functions that may not exist we use line_hint=0.
# ---------------------------------------------------------------------------
FUNCTIONS = [
    # --- mainwindow_generators.cpp ---
    ("positionGeneratorDialog",       70666, "mainwindow_generators.cpp"),
    ("mmPerDocumentUnit",             70912, "mainwindow_generators.cpp"),
    ("generateOrnamentShapes",        87968, "mainwindow_generators.cpp"),
    ("generatorAccent",                   0, "mainwindow_generators.cpp"),       # investigate
    ("generatorNeutral",                  0, "mainwindow_generators.cpp"),       # investigate
    ("ensureStructuredForGenerator",      0, "mainwindow_generators.cpp"),       # investigate

    # --- mainwindow_preview.cpp ---
    ("guessMaterialTypeFromName",     25444, "mainwindow_preview.cpp"),
    ("applyTint",                     26064, "mainwindow_preview.cpp"),
    ("applyGrayscale",                26098, "mainwindow_preview.cpp"),

    # --- mainwindow_init.cpp ---
    ("applyDarkThemeToWizard",        28175, "mainwindow_init.cpp"),
    ("buildMaterialSetFromDocLayers", 27378, "mainwindow_init.cpp"),

    # --- mainwindow_transform.cpp ---
    ("ensureTraceLayerInDoc",         28635, "mainwindow_transform.cpp"),
    ("applyTransformToShape",             0, "mainwindow_transform.cpp"),        # investigate

    # --- mainwindow_docks_materials.cpp ---
    ("addImportedMaterialFromImage",      25932, "mainwindow_docks_materials.cpp"),
    ("applyMaterialProfileToAllLayers",   27843, "mainwindow_docks_materials.cpp"),
    ("autoAssignLayerOpsFromShapes",      27875, "mainwindow_docks_materials.cpp"),
    ("materialSetLookup",                 27330, "mainwindow_docks_materials.cpp"),
    ("easySetTryImportMaterialParaIntoLibrary", 0, "mainwindow_docks_materials.cpp"),  # investigate
]

# ---------------------------------------------------------------------------
# Read main.cpp once
# ---------------------------------------------------------------------------
print(f"Reading {MAIN_CPP} ...")
with open(MAIN_CPP, "r", encoding="utf-8", errors="replace") as f:
    lines = f.readlines()
print(f"  {len(lines)} lines read.")

# ---------------------------------------------------------------------------
# Helper: find the definition line for a function name.
# A definition is a line that starts with a tab, contains the function name
# followed by '(', and either contains '{' on the same line or a subsequent line.
# We use the approx_line_hint to pick the best match when there are multiple hits.
# ---------------------------------------------------------------------------
def find_definition_line(func_name, hint_line):
    """Return 0-based line index of the function definition, or -1 if not found."""
    # Pattern: start of line is a tab, then return type tokens, then func_name(
    # We look for lines where the function name is followed by '(' and it looks
    # like a definition (has '{' on same line or on a nearby subsequent line).
    candidates = []
    pat = re.compile(r"^\t(?:static\s+)?\S.*\b" + re.escape(func_name) + r"\s*\(")
    for i, line in enumerate(lines):
        if pat.match(line):
            # Verify it is a definition (not just a call): look for '{' nearby
            # Scan from this line forward to find the opening '{'
            found_brace = False
            for j in range(i, min(i + 20, len(lines))):
                if '{' in lines[j]:
                    found_brace = True
                    break
                # If we hit a ';' before '{', it is a declaration, not definition
                stripped = lines[j].strip()
                if stripped.endswith(';'):
                    break
            if found_brace:
                candidates.append(i)
    if not candidates:
        return -1
    if len(candidates) == 1:
        return candidates[0]
    # Pick the candidate closest to hint_line (1-based hint, 0-based index)
    if hint_line > 0:
        best = min(candidates, key=lambda c: abs(c - (hint_line - 1)))
        return best
    return candidates[0]

# ---------------------------------------------------------------------------
# Helper: extract function body starting at def_line (0-based).
# Returns list of raw lines (including the signature line).
# ---------------------------------------------------------------------------
def extract_function(def_line):
    """Extract lines from def_line to the closing '}' using brace counting."""
    result = []
    brace_count = 0
    started = False
    i = def_line
    while i < len(lines):
        line = lines[i]
        result.append(line)
        for ch in line:
            if ch == '{':
                brace_count += 1
                started = True
            elif ch == '}':
                brace_count -= 1
        if started and brace_count <= 0:
            break
        i += 1
    return result

# ---------------------------------------------------------------------------
# Helper: strip one level of tab indentation from each line.
# ---------------------------------------------------------------------------
def strip_one_tab(raw_lines):
    out = []
    for line in raw_lines:
        if line.startswith('\t'):
            out.append(line[1:])
        else:
            out.append(line)
    return out

# ---------------------------------------------------------------------------
# Helper: remove default parameter values from a signature.
# e.g. "bool setActive = true" -> "bool setActive"
# Works on the text between the first '(' and its matching ')'.
# ---------------------------------------------------------------------------
def remove_default_params(sig_text):
    # Find the first '(' and its matching ')'
    start = sig_text.find('(')
    if start == -1:
        return sig_text
    depth = 0
    end = -1
    for i in range(start, len(sig_text)):
        if sig_text[i] == '(':
            depth += 1
        elif sig_text[i] == ')':
            depth -= 1
            if depth == 0:
                end = i
                break
    if end == -1:
        return sig_text
    params_str = sig_text[start+1:end]
    # Remove defaults: anything like " = value" before the next ',' or end
    # We need to be careful with nested templates/parens
    cleaned = _remove_defaults(params_str)
    return sig_text[:start+1] + cleaned + sig_text[end:]

def _remove_defaults(params_str):
    """Remove default values from parameter list string."""
    result = []
    depth = 0  # track <>, (), {}
    i = 0
    current_param = []
    while i < len(params_str):
        ch = params_str[i]
        if ch in ('(', '<', '{'):
            depth += 1
            current_param.append(ch)
        elif ch in (')', '>', '}'):
            depth -= 1
            current_param.append(ch)
        elif ch == ',' and depth == 0:
            result.append(_strip_default(''.join(current_param)))
            current_param = []
        else:
            current_param.append(ch)
        i += 1
    if current_param:
        result.append(_strip_default(''.join(current_param)))
    return ', '.join(result)

def _strip_default(param):
    """Strip ' = ...' from a single parameter."""
    # Find '=' that is not inside <> or ()
    depth = 0
    for i, ch in enumerate(param):
        if ch in ('(', '<', '{'):
            depth += 1
        elif ch in (')', '>', '}'):
            depth -= 1
        elif ch == '=' and depth == 0:
            return param[:i].rstrip()
    return param

# ---------------------------------------------------------------------------
# Helper: fix the signature block.
#   - Collect lines from the definition start up to and including the line with '{'
#   - Remove 'static ' prefix
#   - Add 'MainWindow::' before the function name
#   - Remove default parameter values
# ---------------------------------------------------------------------------
def fix_signature(func_lines, func_name):
    """Modify the function lines in-place to fix the signature.
    Returns the modified lines list."""
    # First, figure out which lines form the signature (up to and including '{')
    sig_end = 0
    for i, line in enumerate(func_lines):
        if '{' in line:
            sig_end = i
            break

    # Join signature lines into one string for manipulation
    sig_lines = func_lines[:sig_end + 1]
    sig_text = ''.join(sig_lines)

    # Remove 'static ' at the start (after any leading whitespace)
    sig_text = re.sub(r'^(\s*)static\s+', r'\1', sig_text)

    # Add 'MainWindow::' before the function name
    # Pattern: find the function name that is followed by '('
    # We need to be careful not to match inside other words
    sig_text = re.sub(
        r'\b' + re.escape(func_name) + r'\s*\(',
        'MainWindow::' + func_name + '(',
        sig_text,
        count=1
    )

    # Remove default parameter values
    sig_text = remove_default_params(sig_text)

    # Split back into lines
    new_sig_lines = sig_text.splitlines(keepends=True)
    # Make sure last line ends with newline
    if new_sig_lines and not new_sig_lines[-1].endswith('\n'):
        new_sig_lines[-1] += '\n'

    func_lines[:sig_end + 1] = new_sig_lines
    return func_lines

# ---------------------------------------------------------------------------
# Main extraction loop
# ---------------------------------------------------------------------------
results = {}  # func_name -> "extracted" | "skipped (reason)"
appended = {}  # target_file -> list of func_names

for func_name, hint_line, target_file in FUNCTIONS:
    print(f"\n--- {func_name} ---")

    def_idx = find_definition_line(func_name, hint_line)
    if def_idx < 0:
        print(f"  NOT FOUND - skipping")
        results[func_name] = "skipped (no definition found in main.cpp)"
        continue

    print(f"  Found definition at line {def_idx + 1}")

    # Extract
    raw = extract_function(def_idx)
    print(f"  Extracted {len(raw)} lines")

    # Strip one tab
    stripped = strip_one_tab(raw)

    # Fix signature
    fixed = fix_signature(stripped, func_name)

    # Build output text
    body_text = ''.join(fixed)
    # Ensure it ends with a newline
    if not body_text.endswith('\n'):
        body_text += '\n'

    # Append to target file
    target_path = os.path.join(BASE_DIR, target_file)
    with open(target_path, "a", encoding="utf-8") as tf:
        tf.write("\n")  # blank line separator
        tf.write(body_text)

    results[func_name] = f"extracted ({len(raw)} lines) -> {target_file}"
    appended.setdefault(target_file, []).append(func_name)
    print(f"  Appended to {target_file}")

# ---------------------------------------------------------------------------
# Summary
# ---------------------------------------------------------------------------
print("\n" + "=" * 70)
print("EXTRACTION SUMMARY")
print("=" * 70)
extracted_count = 0
skipped_count = 0
for func_name, hint_line, target_file in FUNCTIONS:
    status = results[func_name]
    tag = "OK" if status.startswith("extracted") else "SKIP"
    if tag == "OK":
        extracted_count += 1
    else:
        skipped_count += 1
    print(f"  [{tag:4s}] {func_name:45s} {status}")

print(f"\nTotal: {extracted_count} extracted, {skipped_count} skipped")
print("\nFiles modified:")
for tf, funcs in appended.items():
    print(f"  {tf}: {', '.join(funcs)}")

print("\nDone.")
