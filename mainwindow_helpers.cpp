#include "mainwindow.h"
#include "icons_helpers.h"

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
