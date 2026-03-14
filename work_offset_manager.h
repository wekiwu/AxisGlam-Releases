// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// work_offset_manager.h — G54-G59 work coordinate system management.
//
// Manages 6 work offsets (G54-G59) with X/Y/Z/A/B/C axes,
// persistence, and G-code generation for CNC operations.

#include <QObject>
#include <QString>
#include <QVector>
#include <QJsonObject>

namespace laserapp {

// ---------------------------------------------------------------------------
// WorkOffset — a single G54-G59 coordinate system entry.
// ---------------------------------------------------------------------------
struct WorkOffset {
	int    index = 1;          // 1=G54, 2=G55, ..., 6=G59
	double x = 0, y = 0, z = 0;
	double a = 0, b = 0, c = 0;
	QString label;             // User-given name, e.g. "Front-Left Fixture"
	QString description;       // Notes

	// G54 = index 1, G55 = index 2, etc.
	QString gcodeCommand() const;

	QJsonObject toJson() const;
	static WorkOffset fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// WorkOffsetManager — singleton managing the 6 work offsets.
// ---------------------------------------------------------------------------
class WorkOffsetManager : public QObject {
	Q_OBJECT

public:
	static WorkOffsetManager &instance();

	// Active offset
	int activeIndex() const { return activeIndex_; }
	void setActiveIndex(int index);  // 1..6

	// Get/set individual offsets
	WorkOffset offset(int index) const;
	void setOffset(int index, const WorkOffset &wo);

	// Set a single axis value
	void setAxisValue(int index, char axis, double value);

	// Copy current machine position into a work offset
	void setFromCurrentPosition(int index, double x, double y, double z);

	// Clear an offset (zero all axes)
	void clearOffset(int index);

	// All offsets
	QVector<WorkOffset> allOffsets() const { return offsets_; }

	// G92 temporary offset
	double g92X() const { return g92x_; }
	double g92Y() const { return g92y_; }
	double g92Z() const { return g92z_; }
	void setG92(double x, double y, double z);
	void clearG92();

	// Generate G-code to select a work offset
	QString generateSelectGcode(int index) const;

	// Generate G-code to set work offset values
	QString generateSetGcode(int index) const;

	// Persistence
	bool load(const QString &path = {});
	bool save(const QString &path = {}) const;
	QString defaultFilePath() const;

signals:
	void activeIndexChanged(int index);
	void offsetChanged(int index);
	void g92Changed();

private:
	WorkOffsetManager();
	QVector<WorkOffset> offsets_;  // Always 6 entries (G54-G59)
	int activeIndex_ = 1;
	double g92x_ = 0, g92y_ = 0, g92z_ = 0;
	QString filePath_;
};

} // namespace laserapp
