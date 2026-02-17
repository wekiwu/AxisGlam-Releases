#!/bin/bash
# Script to find functions in main.cpp

# List of functions to find (from linker errors)
functions=(
    "setLayersUiEnabled"
    "setOperationsUiEnabled"
    "applyTransformToShape"
    "tryParseViewBoxRect"
    "makeCenterCropRect01"
    "parseCsvLine"
    "padSerialValue"
    "threadSafeDeleteLater"
    "updateCursorStatus"
    "computeLayerReorderTargetIndex"
    "reorderLayersByMove"
    "createSliderSpinBox"
    "generateQrMatrix"
)

for func in "${functions[@]}"; do
    echo "=== Searching for: $func ==="
    grep -n "$func.*{" main.cpp | head -n 2
    echo
done
