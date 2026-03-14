// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QPointF>
#include <QtCore/QByteArray>
#include <QtCore/QDateTime>
#include <QtCore/QString>

#include <QtGui/QUndoCommand>

#include "svg_structured.h"

class MainWindow;

class MoveShapeCommand final : public QUndoCommand {
public:
	MoveShapeCommand(MainWindow *window, int shapeIndex, QPointF before, QPointF after)
		: window_(window), shapeIndex_(shapeIndex), before_(before), after_(after) {
		setText("Move Shape");
	}

	void undo() override;
	void redo() override;

private:
	MainWindow *window_;
	int shapeIndex_;
	QPointF before_;
	QPointF after_;
};

class BooleanCommand final : public QUndoCommand {
public:
	BooleanCommand(MainWindow *window,
				 QString text,
				 laserapp::SvgDocument before,
				 laserapp::SvgDocument after,
				 QVector<int> selectionBefore = {},
				 QVector<int> selectionAfter = {})
		: window_(window)
		, before_(std::move(before))
		, after_(std::move(after))
		, selectionBefore_(std::move(selectionBefore))
		, selectionAfter_(std::move(selectionAfter)) {
		setText(std::move(text));
	}

	void undo() override;
	void redo() override;

private:
	MainWindow *window_;
	laserapp::SvgDocument before_;
	laserapp::SvgDocument after_;
	QVector<int> selectionBefore_;
	QVector<int> selectionAfter_;
};

// Command for transforming a single shape (translate + affine). Optimized for images
// to avoid full document rebuild (similar to MoveShapeCommand).
class TransformShapeCommand final : public QUndoCommand {
public:
	TransformShapeCommand(MainWindow *window, int shapeIndex,
						  QPointF translateBefore, QTransform transformBefore, QRectF rectBefore,
						  QPointF translateAfter, QTransform transformAfter, QRectF rectAfter,
						  QString label = "Transform")
		: window_(window), shapeIndex_(shapeIndex)
		, translateBefore_(translateBefore), transformBefore_(transformBefore), rectBefore_(rectBefore)
		, translateAfter_(translateAfter), transformAfter_(transformAfter), rectAfter_(rectAfter) {
		setText(std::move(label));
	}

	void undo() override;
	void redo() override;

private:
	MainWindow *window_;
	int shapeIndex_;
	QPointF translateBefore_;
	QTransform transformBefore_;
	QRectF rectBefore_;
	QPointF translateAfter_;
	QTransform transformAfter_;
	QRectF rectAfter_;
};

// Command for updating image href (data URL). Optimized for images to update
// the pixmap without triggering a full document rebuild.
class ImageHrefCommand final : public QUndoCommand {
public:
	ImageHrefCommand(MainWindow *window, int shapeIndex,
					 QString hrefBefore, QString hrefAfter,
					 QString label = "Update Image")
		: window_(window), shapeIndex_(shapeIndex)
		, hrefBefore_(std::move(hrefBefore)), hrefAfter_(std::move(hrefAfter)) {
		setText(std::move(label));
	}

	void undo() override;
	void redo() override;

private:
	MainWindow *window_;
	int shapeIndex_;
	QString hrefBefore_;
	QString hrefAfter_;
};

class ReplaceDocumentCommand final : public QUndoCommand {
public:
	ReplaceDocumentCommand(MainWindow *window, QString text, laserapp::SvgDocument before, laserapp::SvgDocument after)
		: window_(window), before_(std::move(before)), after_(std::move(after)) {
		setText(std::move(text));
	}

	void undo() override;
	void redo() override;

private:
	MainWindow *window_;
	laserapp::SvgDocument before_;
	laserapp::SvgDocument after_;
};

class ReplaceScene3dCommand final : public QUndoCommand {
public:
	ReplaceScene3dCommand(MainWindow *window, QString text, QByteArray before, QByteArray after, QString mergeKey = QString())
		: window_(window)
		, before_(std::move(before))
		, after_(std::move(after))
		, mergeLabel_(text.trimmed())
		, mergeKey_(mergeKey.trimmed())
		, createdAtMs_(QDateTime::currentMSecsSinceEpoch()) {
		setText(std::move(text));
	}

	void undo() override;
	void redo() override;
	int id() const override { return 0x33445343; }
	bool mergeWith(const QUndoCommand *other) override;

private:
	MainWindow *window_;
	QByteArray before_;
	QByteArray after_;
	QString mergeLabel_;
	QString mergeKey_;
	qint64 createdAtMs_ = 0;
};
