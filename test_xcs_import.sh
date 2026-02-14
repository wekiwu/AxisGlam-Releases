#!/bin/bash
# Quick test of XCS import with the test file

echo "XCS Import Enhancement - Test Script"
echo "===================================="
echo ""

# Check if executable was built
if [ ! -f "build/Debug/LaserApp.exe" ]; then
    echo "ERROR: LaserApp.exe not found!"
    echo "Run: .\build_laserapp.bat Debug"
    exit 1
fi

echo "✓ LaserApp.exe found"
echo ""

# Check test file
if [ ! -f "../Share/test.xcs" ]; then
    echo "ERROR: Test file not found at ../Share/test.xcs"
    exit 1
fi

echo "✓ Test file found: ../Share/test.xcs"
echo ""

echo "Test: XCS Import"
echo "================"
echo ""
echo "To test the enhancement:"
echo ""
echo "1. Start LaserApp:"
echo "   build\Debug\LaserApp.exe"
echo ""
echo "2. In the UI:"
echo "   File → Open"
echo ""
echo "3. In the dialog:"
echo "   - Filter should show: 'XCS Files (*.xcs)'"
echo "   - Browse to: d:\Share\test.xcs"
echo "   - Click Open"
echo ""
echo "4. Expected result:"
echo "   ✓ Status bar shows: 'Imported test.xcs'"
echo "   ✓ Rectangle appears in editor"
echo "   ✓ Cyan-colored layer created"
echo "   ✓ Position: ~(225, 89) mm"
echo "   ✓ Size: 18.56 × 22.18 mm"
echo ""
echo "5. Verify in editor:"
echo "   - SVG contains <path> element"
echo "   - data-laserapp-layer=\"Cyan\" (or similar)"
echo "   - transform includes translate and scale"
echo ""
