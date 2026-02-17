"""
extract_batch3.py
Extracts 6 functions from main.cpp and appends them to mainwindow_generators.cpp.
"""

import os

BASE = r"D:\Github\LaserApp"
MAIN_CPP = os.path.join(BASE, "main.cpp")
TARGET = os.path.join(BASE, "mainwindow_generators.cpp")

# (start_line, end_line, signature_fix_type)
# signature_fix_type:
#   "static_void"  -> replace "static void funcName(" with "void MainWindow::funcName("
#   "qvector"      -> replace "QVector<laserapp::SvgShape> funcName(" with "QVector<laserapp::SvgShape> MainWindow::funcName("
#   "void_member"  -> replace "void funcName(" with "void MainWindow::funcName("

functions = [
    (71936, 71990, "static_void",  "applyBoreShapeToGear"),
    (71994, 72092, "static_void",  "appendGearKeyway"),
    (72096, 72144, "static_void",  "appendGearHubCircle"),
    (72148, 72260, "static_void",  "appendGearLighteningHoles"),
    (72264, 72398, "qvector",      "makeRackShapes"),
    (87856, 87964, "void_member",  "showLayerShapeDialog"),
]

# Read all lines of main.cpp
with open(MAIN_CPP, "r", encoding="utf-8") as f:
    all_lines = f.readlines()

output_blocks = []

for start, end, fix_type, func_name in functions:
    # Extract lines (1-indexed inclusive)
    extracted = all_lines[start - 1 : end]

    # Remove one level of tab indentation from ALL lines
    dedented = []
    for line in extracted:
        if line.startswith("\t"):
            dedented.append(line[1:])
        else:
            dedented.append(line)

    # Fix the first line (signature)
    first = dedented[0]
    if fix_type == "static_void":
        # "static void applyBoreShapeToGear(" -> "void MainWindow::applyBoreShapeToGear("
        first = first.replace(f"static void {func_name}(", f"void MainWindow::{func_name}(", 1)
    elif fix_type == "qvector":
        # "QVector<laserapp::SvgShape> makeRackShapes(" -> "QVector<laserapp::SvgShape> MainWindow::makeRackShapes("
        first = first.replace(f"QVector<laserapp::SvgShape> {func_name}(", f"QVector<laserapp::SvgShape> MainWindow::{func_name}(", 1)
    elif fix_type == "void_member":
        # "void showLayerShapeDialog(" -> "void MainWindow::showLayerShapeDialog("
        first = first.replace(f"void {func_name}(", f"void MainWindow::{func_name}(", 1)

    dedented[0] = first
    output_blocks.append("".join(dedented))

# Join blocks with a blank line separator and append to target
combined = "\n".join(output_blocks)

with open(TARGET, "a", encoding="utf-8") as f:
    f.write("\n")  # blank line before first function
    f.write(combined)
    f.write("\n")  # trailing newline

print(f"Successfully appended {len(functions)} functions to {TARGET}")
for start, end, _, func_name in functions:
    print(f"  - {func_name} (lines {start}-{end})")
