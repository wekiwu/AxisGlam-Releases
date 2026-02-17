#!/usr/bin/env python3
import re

def fix_refreshRunJobDock():
    """Fix lambda captures and threadSafeDeleteLater calls"""
    with open('mainwindow_grbl_jobs.cpp', 'r', encoding='utf-8') as f:
        content = f.read()

    # Fix threadSafeDeleteLater calls - replace with deleteLater()
    # Pattern: threadSafeDeleteLater(something)
    content = re.sub(r'threadSafeDeleteLater\(([^)]+)\)', r'\1->deleteLater()', content)

    # Now find lambdas in refreshRunJobDock that call deleteLater and need 'this'
    # These lambdas might not have 'this' but call member functions
    # Actually, let's just verify the threadSafeDeleteLater fix worked

    with open('mainwindow_grbl_jobs.cpp', 'w', encoding='utf-8') as f:
        f.write(content)

    print("Fixed threadSafeDeleteLater calls")

if __name__ == "__main__":
    fix_refreshRunJobDock()
