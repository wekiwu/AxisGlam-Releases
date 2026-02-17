#!/usr/bin/env python3
import sys

def extract_function(main_cpp_path, output_path, start_line, end_line):
    """Extract function from main.cpp preserving UTF-8 encoding"""
    with open(main_cpp_path, 'r', encoding='utf-8') as f:
        lines = f.readlines()

    # Extract lines (1-indexed to 0-indexed)
    extracted = lines[start_line-1:end_line]

    # Replace function signature
    for i, line in enumerate(extracted):
        if line.startswith('\tvoid '):
            extracted[i] = line.replace('\tvoid ', 'void MainWindow::', 1)
            break

    # Append to output file
    with open(output_path, 'a', encoding='utf-8') as f:
        f.writelines(extracted)

    print(f"Extracted lines {start_line}-{end_line} ({len(extracted)} lines) to {output_path}")

if __name__ == "__main__":
    extract_function('main.cpp', 'mainwindow_grbl_jobs.cpp', 37238, 38083)
