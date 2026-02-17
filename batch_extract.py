#!/usr/bin/env python3
"""
Strategic batch extraction - Extract multiple high-priority functions
"""
import re

def find_function_end(lines, start_idx):
    """Find the closing brace of a function starting at start_idx"""
    brace_count = 0
    for i in range(start_idx, len(lines)):
        brace_count += lines[i].count('{') - lines[i].count('}')
        if brace_count == 0 and i > start_idx:
            return i + 1  # Return 1-indexed line number
    return None

def extract_function(lines, start_line_1indexed, target_file):
    """Extract a single function and append to target file"""
    start_idx = start_line_1indexed - 1  # Convert to 0-indexed
    end_idx = find_function_end(lines, start_idx)

    if not end_idx:
        print(f"ERROR: Could not find end of function at line {start_line_1indexed}")
        return False

    # Extract function
    func_lines = lines[start_idx:end_idx]

    # Fix function signature - handle various return types
    for i, line in enumerate(func_lines):
        if line.startswith('\tvoid ') or line.startswith('\tstatic void '):
            func_lines[i] = line.replace('\tvoid ', 'void MainWindow::').replace('\tstatic void ', 'void MainWindow::')
            break
        elif line.startswith('\tQString ') or line.startswith('\tstatic QString '):
            func_lines[i] = line.replace('\tQString ', 'QString MainWindow::').replace('\tstatic QString ', 'QString MainWindow::')
            break
        elif line.startswith('\tQList<QString> ') or line.startswith('\tstatic QList<QString> '):
            func_lines[i] = line.replace('\tQList<QString> ', 'QList<QString> MainWindow::').replace('\tstatic QList<QString> ', 'QList<QString> MainWindow::')
            break
        elif line.startswith('\tQImage ') or line.startswith('\tstatic QImage '):
            func_lines[i] = line.replace('\tQImage ', 'QImage MainWindow::').replace('\tstatic QImage ', 'QImage MainWindow::')
            break
        elif line.startswith('\tbool ') or line.startswith('\tstatic bool '):
            func_lines[i] = line.replace('\tbool ', 'bool MainWindow::').replace('\tstatic bool ', 'bool MainWindow::')
            break
        elif line.startswith('\tQVector<int> ') or line.startswith('\tstatic QVector<int> '):
            func_lines[i] = line.replace('\tQVector<int> ', 'QVector<int> MainWindow::').replace('\tstatic QVector<int> ', 'QVector<int> MainWindow::')
            break
        elif line.startswith('\tlaserapp::SvgDocument '):
            func_lines[i] = line.replace('\tlaserapp::SvgDocument ', 'laserapp::SvgDocument MainWindow::')
            break
        elif line.startswith('\tQColor ') or line.startswith('\tstatic QColor '):
            func_lines[i] = line.replace('\tQColor ', 'QColor MainWindow::').replace('\tstatic QColor ', 'QColor MainWindow::')
            break
        elif line.startswith('\tQVector<laserapp::SvgShape> '):
            func_lines[i] = line.replace('\tQVector<laserapp::SvgShape> ', 'QVector<laserapp::SvgShape> MainWindow::')
            break
        elif line.startswith('\tstatic QPainterPath '):
            func_lines[i] = line.replace('\tstatic QPainterPath ', 'QPainterPath MainWindow::')
            break
        elif line.startswith('\tstatic QVector<QRectF> '):
            func_lines[i] = line.replace('\tstatic QVector<QRectF> ', 'QVector<QRectF> MainWindow::')
            break
        elif line.startswith('\tstatic QIcon '):
            func_lines[i] = line.replace('\tstatic QIcon ', 'QIcon MainWindow::')
            break
        elif line.startswith('\tstatic laserapp::TriangleMesh '):
            func_lines[i] = line.replace('\tstatic laserapp::TriangleMesh ', 'laserapp::TriangleMesh MainWindow::')
            break
        elif line.startswith('\tdouble '):
            func_lines[i] = line.replace('\tdouble ', 'double MainWindow::')
            break
        elif line.startswith('\tstatic laserapp::SvgShape '):
            func_lines[i] = line.replace('\tstatic laserapp::SvgShape ', 'laserapp::SvgShape MainWindow::')
            break
        elif line.startswith('\tQVector<QPointF> '):
            func_lines[i] = line.replace('\tQVector<QPointF> ', 'QVector<QPointF> MainWindow::')
            break
        elif line.startswith('\tstatic QPointF '):
            func_lines[i] = line.replace('\tstatic QPointF ', 'QPointF MainWindow::')
            break
        elif line.startswith('\tstatic double '):
            func_lines[i] = line.replace('\tstatic double ', 'double MainWindow::')
            break

    # Fix threadSafeDeleteLater calls
    content = ''.join(func_lines)
    content = re.sub(r'threadSafeDeleteLater\((\w+)\.data\(\)\)', r'\1.data()->deleteLater()', content)
    content = re.sub(r'threadSafeDeleteLater\((\w+)\)', r'\1->deleteLater()', content)

    # Append to target file
    with open(target_file, 'a', encoding='utf-8') as f:
        f.write('\n')
        f.write(content)

    func_name = func_lines[0].strip()
    print(f"[OK] Extracted {func_name[:60]}... ({len(func_lines)} lines) -> {target_file}")
    return True

def extract_batch():
    """Extract batch of high-priority functions"""

    # Read main.cpp
    with open('main.cpp', 'r', encoding='utf-8') as f:
        lines = f.readlines()

    # Define extraction jobs: (start_line, target_file)
    jobs = [
        # Math helper function for gears
        (71050, 'mainwindow_generators.cpp'),   # thetaAtRadius
    ]

    success_count = 0
    for start_line, target_file in jobs:
        if extract_function(lines, start_line, target_file):
            success_count += 1

    print(f"\n[SUCCESS] Successfully extracted {success_count}/{len(jobs)} functions")
    return success_count == len(jobs)

if __name__ == "__main__":
    extract_batch()
