// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QIcon>
#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>

// Enums are defined inside main.cpp; to avoid coupling this header to main.cpp
// implementations, the icons_helpers namespace takes integer enum values.
namespace icons_helpers {
    QIcon makeAlignIcon(int alignOp, const QColor &accent, const QColor &stroke);
    QIcon makeDistributeIcon(int distributeOp, const QColor &accent, const QColor &stroke);
    QIcon makeCenterIcon(int centerAxis, const QColor &accent, const QColor &stroke);
    QIcon makeGroupIcon(bool ungroup, const QColor &accent, const QColor &stroke);
    QPointF pivotPointForRect(const QRectF &r, int pivotEnumValue);
    QIcon makeFlipIcon(bool horizontal, const QColor &accent, const QColor &stroke);
    QIcon makeArrangeIcon(int arrangeOp, const QColor &accent, const QColor &stroke);
    QIcon makeBooleanIcon(int booleanOp, const QColor &accent, const QColor &stroke);
    QIcon createStartScreenIcon(const QString &iconType);
    
    // UI action icons
    QIcon makeAddLayerIcon(const QColor &accent, const QColor &stroke);
    QIcon makeDeleteIcon(const QColor &accent, const QColor &stroke);
    QIcon makeArrowRightIcon(const QColor &accent, const QColor &stroke);
    QIcon makeArrowDownIcon(const QColor &accent, const QColor &stroke);
    QIcon makeArrowUpIcon(const QColor &accent, const QColor &stroke);
    QIcon makeDetailsIcon(const QColor &accent, const QColor &stroke);
    QIcon makeSnapGridIcon(const QColor &accent, const QColor &stroke);
    
    // Toolbar action icons
    QIcon makeNewFileIcon(const QColor &accent, const QColor &stroke);
    QIcon makeOpenFileIcon(const QColor &accent, const QColor &stroke);
    QIcon makeSaveFileIcon(const QColor &accent, const QColor &stroke);
    QIcon makeImportIcon(const QColor &accent, const QColor &stroke);
    QIcon makeImageIcon(const QColor &accent, const QColor &stroke);
    QIcon makeMaskIcon(const QColor &accent, const QColor &stroke);
    QIcon makeExportIcon(const QColor &accent, const QColor &stroke);
    QIcon makePlayIcon(const QColor &accent, const QColor &stroke);
    QIcon makeComputerIcon(const QColor &accent, const QColor &stroke);
    QIcon makeZoomInIcon(const QColor &accent, const QColor &stroke);
    QIcon makeZoomOutIcon(const QColor &accent, const QColor &stroke);
    QIcon makeZoomFitIcon(const QColor &accent, const QColor &stroke);
    QIcon makeUndoIcon(const QColor &accent, const QColor &stroke);
    QIcon makeRedoIcon(const QColor &accent, const QColor &stroke);
    QIcon make3DViewIcon(const QColor &accent, const QColor &stroke);
    QIcon makePanelsIcon(const QColor &accent, const QColor &stroke);
    QIcon makeZoomMenuIcon(const QColor &accent, const QColor &stroke);
    QIcon makeMaterialIcon(const QColor &accent, const QColor &stroke);
    QIcon makeMachineIcon(const QColor &accent, const QColor &stroke);
    QIcon makeSmooshLayersIcon(const QColor &accent, const QColor &stroke);
    QIcon makeRasterSettingsIcon(const QColor &accent, const QColor &stroke);
    QIcon makeAiToolsIcon(const QColor &accent, const QColor &stroke);
    QIcon makeVisibilityToggleIcon(bool isVisible, const QColor &color);
    QIcon makeLockToggleIcon(bool isLocked, const QColor &color);
    QIcon makeHamburgerIcon(const QColor &accent, const QColor &stroke);

    // Templated overloads to accept enum types from MainWindow without
    // requiring callers to cast to int.
    template<typename E>
    inline QIcon makeAlignIcon(E op, const QColor &accent, const QColor &stroke) { return makeAlignIcon(int(op), accent, stroke); }
    template<typename E>
    inline QIcon makeDistributeIcon(E op, const QColor &accent, const QColor &stroke) { return makeDistributeIcon(int(op), accent, stroke); }
    template<typename E>
    inline QIcon makeCenterIcon(E axis, const QColor &accent, const QColor &stroke) { return makeCenterIcon(int(axis), accent, stroke); }
    template<typename E>
    inline QIcon makeArrangeIcon(E op, const QColor &accent, const QColor &stroke) { return makeArrangeIcon(int(op), accent, stroke); }
    template<typename E>
    inline QIcon makeBooleanIcon(E op, const QColor &accent, const QColor &stroke) { return makeBooleanIcon(int(op), accent, stroke); }
}

// Backwards-compatible inline wrappers that cast enum class values to int
template<typename E>
inline QIcon makeAlignIcon(E op, const QColor &accent, const QColor &stroke) { return icons_helpers::makeAlignIcon(int(op), accent, stroke); }
template<typename E>
inline QIcon makeDistributeIcon(E op, const QColor &accent, const QColor &stroke) { return icons_helpers::makeDistributeIcon(int(op), accent, stroke); }
template<typename E>
inline QIcon makeCenterIcon(E axis, const QColor &accent, const QColor &stroke) { return icons_helpers::makeCenterIcon(int(axis), accent, stroke); }
inline QIcon makeGroupIcon(bool ungroup, const QColor &accent, const QColor &stroke) { return icons_helpers::makeGroupIcon(ungroup, accent, stroke); }
inline QPointF pivotPointForRect(const QRectF &r, int pivotEnumValue) { return icons_helpers::pivotPointForRect(r, pivotEnumValue); }
inline QIcon makeFlipIcon(bool horizontal, const QColor &accent, const QColor &stroke) { return icons_helpers::makeFlipIcon(horizontal, accent, stroke); }
template<typename E>
inline QIcon makeArrangeIcon(E op, const QColor &accent, const QColor &stroke) { return icons_helpers::makeArrangeIcon(int(op), accent, stroke); }
template<typename E>
inline QIcon makeBooleanIcon(E op, const QColor &accent, const QColor &stroke) { return icons_helpers::makeBooleanIcon(int(op), accent, stroke); }

// UI action icon wrappers
inline QIcon makeAddLayerIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeAddLayerIcon(accent, stroke); }
inline QIcon makeDeleteIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeDeleteIcon(accent, stroke); }
inline QIcon makeArrowRightIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeArrowRightIcon(accent, stroke); }
inline QIcon makeArrowDownIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeArrowDownIcon(accent, stroke); }
inline QIcon makeArrowUpIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeArrowUpIcon(accent, stroke); }
inline QIcon makeDetailsIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeDetailsIcon(accent, stroke); }
inline QIcon makeSnapGridIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeSnapGridIcon(accent, stroke); }

// Toolbar action icon wrappers
inline QIcon makeNewFileIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeNewFileIcon(accent, stroke); }
inline QIcon makeOpenFileIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeOpenFileIcon(accent, stroke); }
inline QIcon makeSaveFileIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeSaveFileIcon(accent, stroke); }
inline QIcon makeImportIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeImportIcon(accent, stroke); }
inline QIcon makeImageIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeImageIcon(accent, stroke); }
inline QIcon makeMaskIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeMaskIcon(accent, stroke); }
inline QIcon makeExportIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeExportIcon(accent, stroke); }
inline QIcon makePlayIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makePlayIcon(accent, stroke); }
inline QIcon makeComputerIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeComputerIcon(accent, stroke); }
inline QIcon makeZoomInIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeZoomInIcon(accent, stroke); }
inline QIcon makeZoomOutIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeZoomOutIcon(accent, stroke); }
inline QIcon makeZoomFitIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeZoomFitIcon(accent, stroke); }
inline QIcon makeUndoIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeUndoIcon(accent, stroke); }
inline QIcon makeRedoIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeRedoIcon(accent, stroke); }
inline QIcon make3DViewIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::make3DViewIcon(accent, stroke); }
inline QIcon makePanelsIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makePanelsIcon(accent, stroke); }
inline QIcon makeZoomMenuIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeZoomMenuIcon(accent, stroke); }
inline QIcon makeMaterialIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeMaterialIcon(accent, stroke); }
inline QIcon makeMachineIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeMachineIcon(accent, stroke); }
inline QIcon makeSmooshLayersIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeSmooshLayersIcon(accent, stroke); }
inline QIcon makeAiToolsIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeAiToolsIcon(accent, stroke); }
inline QIcon makeRasterSettingsIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeRasterSettingsIcon(accent, stroke); }
inline QIcon makeVisibilityToggleIcon(bool isVisible, const QColor &color) { return icons_helpers::makeVisibilityToggleIcon(isVisible, color); }
inline QIcon makeLockToggleIcon(bool isLocked, const QColor &color) { return icons_helpers::makeLockToggleIcon(isLocked, color); }
inline QIcon makeHamburgerIcon(const QColor &accent, const QColor &stroke) { return icons_helpers::makeHamburgerIcon(accent, stroke); }
