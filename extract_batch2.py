#!/usr/bin/env python3
"""
Extract 4 functions from main.cpp and append them to mainwindow_generators.cpp,
converting signatures to out-of-line MainWindow:: form and removing default
parameter values from the implementation.
"""

import re

MAIN_CPP = r"D:\Github\LaserApp\main.cpp"
TARGET   = r"D:\Github\LaserApp\mainwindow_generators.cpp"

# Each entry: (start_line, end_line, signature_end_line, transform_fn)
# Lines are 1-based inclusive.

def transform_makePolygonShape(lines):
    """
    static laserapp::SvgShape makePolygonShape(...)
    -> laserapp::SvgShape MainWindow::makePolygonShape(...)
    Remove 'static' keyword.
    """
    out = []
    for line in lines:
        out.append(line)
    # Fix the first line (the signature)
    out[0] = out[0].replace(
        "static laserapp::SvgShape makePolygonShape(",
        "laserapp::SvgShape MainWindow::makePolygonShape("
    )
    return out


def transform_makeInternalGearInnerOutlinePoints(lines):
    """
    QVector<QPointF> makeInternalGearInnerOutlinePoints(...)
    -> QVector<QPointF> MainWindow::makeInternalGearInnerOutlinePoints(...)
    Remove default parameter values '= nullptr' from the implementation.
    """
    out = []
    for line in lines:
        # Remove default parameter values like = nullptr
        modified = re.sub(r'\s*=\s*nullptr', '', line)
        out.append(modified)
    # Fix the first line (the signature) - add MainWindow::
    out[0] = out[0].replace(
        "QVector<QPointF> makeInternalGearInnerOutlinePoints(",
        "QVector<QPointF> MainWindow::makeInternalGearInnerOutlinePoints("
    )
    return out


def transform_makeInternalGearRingShapes(lines):
    """
    QVector<laserapp::SvgShape> makeInternalGearRingShapes(...)
    -> QVector<laserapp::SvgShape> MainWindow::makeInternalGearRingShapes(...)
    """
    out = list(lines)
    out[0] = out[0].replace(
        "QVector<laserapp::SvgShape> makeInternalGearRingShapes(",
        "QVector<laserapp::SvgShape> MainWindow::makeInternalGearRingShapes("
    )
    return out


def transform_applyGearAnimatorToCanvas(lines):
    """
    void applyGearAnimatorToCanvas(...)
    -> void MainWindow::applyGearAnimatorToCanvas(...)
    """
    out = list(lines)
    out[0] = out[0].replace(
        "void applyGearAnimatorToCanvas(",
        "void MainWindow::applyGearAnimatorToCanvas("
    )
    return out


FUNCTIONS = [
    # (start, end, transform)  -- 1-based inclusive line numbers
    (70980, 70996, transform_makePolygonShape),
    (71258, 71494, transform_makeInternalGearInnerOutlinePoints),
    (71498, 71554, transform_makeInternalGearRingShapes),
    (79280, 80254, transform_applyGearAnimatorToCanvas),
]


def main():
    # Read main.cpp
    with open(MAIN_CPP, "r", encoding="utf-8") as f:
        all_lines = f.readlines()

    # Extract and transform each function
    extracted_blocks = []
    for start, end, transform in FUNCTIONS:
        # Convert to 0-based indexing
        func_lines = all_lines[start - 1 : end]
        transformed = transform(func_lines)

        # Remove one level of indentation (one tab) since these were inside a class body
        dedented = []
        for line in transformed:
            if line.startswith("\t"):
                dedented.append(line[1:])
            else:
                dedented.append(line)

        extracted_blocks.append(dedented)

    # Build the text to append
    append_text = "\n"
    for block in extracted_blocks:
        append_text += "\n"
        append_text += "".join(block)
        append_text += "\n"

    # Append to target file
    with open(TARGET, "a", encoding="utf-8") as f:
        f.write(append_text)

    print(f"Successfully appended {len(FUNCTIONS)} functions to {TARGET}")
    for start, end, transform in FUNCTIONS:
        print(f"  - Lines {start}-{end}: {transform.__name__}")


if __name__ == "__main__":
    main()
