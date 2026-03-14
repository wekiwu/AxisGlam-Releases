// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "commands.h"
#include "script_editor_dialog.h"
#include "icons_helpers.h"

void MainWindow::commitScriptDocument(const laserapp::SvgDocument &before,
                                       const laserapp::SvgDocument &after,
                                       const QString &label) {
    undoStack_.push(new ReplaceDocumentCommand(this, label, before, after));
}

void MainWindow::openScriptEditor() {
    if (!scriptEditorDialog_)
        scriptEditorDialog_ = new ScriptEditorDialog(this);
    scriptEditorDialog_->show();
    scriptEditorDialog_->raise();
    scriptEditorDialog_->activateWindow();
}

QIcon MainWindow::makeBooleanIcon(BooleanOp op, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeBooleanIcon(op, accent, stroke);

	}

QIcon MainWindow::makeAlignIcon(AlignOp op, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeAlignIcon(op, accent, stroke);

	}

QIcon MainWindow::makeDistributeIcon(DistributeOp op, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeDistributeIcon(op, accent, stroke);

	}

QIcon MainWindow::makeCenterIcon(CenterAxis axis, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeCenterIcon(axis, accent, stroke);

	}

QIcon MainWindow::makeGroupIcon(bool ungroup, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeGroupIcon(ungroup, accent, stroke);

	}

QIcon MainWindow::makeFlipIcon(bool horizontal, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeFlipIcon(horizontal, accent, stroke);

	}

QIcon MainWindow::makeArrangeIcon(ArrangeOp op, const QColor &accent, const QColor &stroke) {

		// implemented in icons_helpers.cpp

		return icons_helpers::makeArrangeIcon(op, accent, stroke);

	}
