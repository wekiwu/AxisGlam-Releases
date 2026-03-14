// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "autosave_helpers.h"
#include "svg_structured.h"
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>
#include <QTimer>

using namespace laserapp;

void MainWindow::setupAutoSave() {
	autoSaveTimer_ = new QTimer(this);
	autoSaveTimer_->setInterval(kAutoSaveIntervalMs);
	connect(autoSaveTimer_, &QTimer::timeout, this, &MainWindow::performAutoSave);
	autoSaveTimer_->start();
	autoSaveUndoIndex_ = undoStack_.index();
}

void MainWindow::performAutoSave() {
	// Only auto-save if there are unsaved changes
	if (!dirty_ || !structuredDoc_.has_value()) {
		return;
	}

	// Only auto-save if undo stack has changed since last save
	const int currentIndex = undoStack_.index();
	if (currentIndex == autoSaveUndoIndex_) {
		return;
	}

	const QString autoSavePath = autosave_helpers::getAutoSavePath();
	const QString autoSaveDir = QFileInfo(autoSavePath).absolutePath();
	QDir().mkpath(autoSaveDir);

	// Serialize from the structured model to avoid drift from SVG round-trips.
	QByteArray svgContent;
	if (structuredDoc_.has_value()) {
		SvgDocument doc = *structuredDoc_;
		if (doc.width.isEmpty() || doc.height.isEmpty()) {
			const QRectF wa = preview_ ? preview_->workAreaRect() : workAreaRect();
			if (doc.width.isEmpty()) doc.width = QString::number(wa.width(), 'g', 12) + QStringLiteral("mm");
			if (doc.height.isEmpty()) doc.height = QString::number(wa.height(), 'g', 12) + QStringLiteral("mm");
			if (doc.viewBox.isEmpty()) {
				doc.viewBox = QStringLiteral("0 0 %1 %2")
							 .arg(QString::number(wa.width(), 'g', 12))
							 .arg(QString::number(wa.height(), 'g', 12));
			}
		}
		svgContent = documentToSvg(doc).toUtf8();
	} else if (editor_) {
		svgContent = editor_->toPlainText().toUtf8();
	}
	if (svgContent.isEmpty()) {
		return;
	}

	QSaveFile file(autoSavePath);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
		qWarning() << "Auto-save failed: could not open file" << autoSavePath;
		return;
	}

	file.write(svgContent);
	if (!file.commit()) {
		qWarning() << "Auto-save failed: could not write file" << autoSavePath;
		return;
	}

	autoSaveUndoIndex_ = currentIndex;
	autosave_helpers::logAppEvent(QStringLiteral("Auto-save completed"));
}

void MainWindow::clearAutoSave() {
	QFile::remove(autosave_helpers::getAutoSavePath());
	autoSaveUndoIndex_ = undoStack_.index();
}
