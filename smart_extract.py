#!/usr/bin/env python3
import re

def smart_extract_function():
    """Extract refreshRunJobDock and intelligently fix threadSafeDeleteLater calls"""

    # Read main.cpp
    with open('main.cpp', 'r', encoding='utf-8') as f:
        lines = f.readlines()

    # Extract lines 37238-38083
    extracted = lines[37237:38083]  # 0-indexed

    # Replace function signature
    for i, line in enumerate(extracted):
        if line.startswith('\tvoid refreshRunJobDock'):
            extracted[i] = line.replace('\tvoid ', 'void MainWindow::', 1)
            break

    # Process the extracted lines to fix threadSafeDeleteLater
    content = ''.join(extracted)

    # Fix threadSafeDeleteLater calls intelligently
    # Pattern 1: threadSafeDeleteLater(somePointer.data()) → somePointer.data()->deleteLater()
    content = re.sub(r'threadSafeDeleteLater\((\w+)\.data\(\)\)', r'\1.data()->deleteLater()', content)

    # Pattern 2: threadSafeDeleteLater(simplePointer) → simplePointer->deleteLater()
    content = re.sub(r'threadSafeDeleteLater\((\w+)\)', r'\1->deleteLater()', content)

    # Append to mainwindow_grbl_jobs.cpp
    with open('mainwindow_grbl_jobs.cpp', 'a', encoding='utf-8') as f:
        f.write(content)

    print(f"Successfully extracted refreshRunJobDock withsmart threadSafeDeleteLater fixes")

if __name__ == "__main__":
    smart_extract_function()
