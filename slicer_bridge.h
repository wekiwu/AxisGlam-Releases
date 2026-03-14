// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// slicer_bridge.h — External slicer integration for 3D printing.
//
// Bridges LaserApp to external slicer engines (PrusaSlicer, OrcaSlicer,
// CuraEngine) via subprocess execution.

#include <QObject>
#include <QString>
#include <QJsonObject>

#if QT_CONFIG(process)
#include <QProcess>
#else
class QProcess;
#endif

namespace laserapp {

// ---------------------------------------------------------------------------
// Slicer backend
// ---------------------------------------------------------------------------
enum class SlicerBackend {
	BuiltIn,      // AxisGlam built-in slicer (no external tool needed)
	PrusaSlicer,
	OrcaSlicer,
	CuraEngine,
	Custom,
};

// ---------------------------------------------------------------------------
// Slicer configuration
// ---------------------------------------------------------------------------
struct SlicerConfig {
	SlicerBackend backend = SlicerBackend::PrusaSlicer;
	QString executablePath;         // path to slicer executable
	QString profilePath;            // path to slicing profile file
	QString outputDir;              // directory for output G-code

	// Common slicer parameters (overrides profile if non-zero)
	double layerHeight = 0.0;       // 0 = use profile default
	double nozzleDiameter = 0.0;
	double infillPercent = 0.0;
	int wallLoops = 0;
	int topLayers = 0;
	int bottomLayers = 0;
	double extruderTemp = 0.0;
	double bedTemp = 0.0;
	double printSpeed = 0.0;        // mm/s

	// Custom command line (used when backend == Custom)
	QString customCommand;

	QJsonObject toJson() const;
	static SlicerConfig fromJson(const QJsonObject &obj);
};

// ---------------------------------------------------------------------------
// Slicer result
// ---------------------------------------------------------------------------
struct SlicerResult {
	bool success = false;
	QString outputFilePath;
	QString gcode;                  // loaded G-code if success
	QString errorMessage;
	int exitCode = -1;
	double estimatedTime = 0.0;     // estimated print time (seconds)
	double filamentUsedMm = 0.0;    // estimated filament usage (mm)
};

// ---------------------------------------------------------------------------
// SlicerBridge — orchestrates external slicer execution
// ---------------------------------------------------------------------------
class SlicerBridge : public QObject {
	Q_OBJECT

public:
	explicit SlicerBridge(QObject *parent = nullptr);
	~SlicerBridge();

	/// Slice a file synchronously (blocks until complete).
	SlicerResult sliceFile(const QString &inputFile, const SlicerConfig &config);

	/// Slice a file asynchronously. Emits slicingFinished when done.
	void sliceFileAsync(const QString &inputFile, const SlicerConfig &config);

	/// Cancel an active async slicing operation.
	void cancel();

	/// Check if a slicer executable is available.
	static bool isSlicerAvailable(SlicerBackend backend, const QString &path);

	/// Auto-detect installed slicers.
	static QVector<QPair<SlicerBackend, QString>> detectInstalledSlicers();

signals:
	void slicingStarted(const QString &inputFile);
	void slicingProgress(const QString &statusLine);
	void slicingFinished(const SlicerResult &result);

private:
	QProcess *process_ = nullptr;
	QString pendingOutputPath_;

	QStringList buildCommandLine(const QString &inputFile,
	                              const SlicerConfig &config,
	                              QString &outputPath) const;
	SlicerResult parseResult(int exitCode, const QString &outputPath,
	                          const QString &stdOut, const QString &stdErr) const;

private slots:
#if QT_CONFIG(process)
	void onProcessFinished(int exitCode, QProcess::ExitStatus status);
	void onProcessError(QProcess::ProcessError error);
#else
	void onProcessFinished(int exitCode, int status);
	void onProcessError(int error);
#endif
	void onReadyReadStdOut();
};

// ---------------------------------------------------------------------------
// String helpers
// ---------------------------------------------------------------------------
QString slicerBackendToString(SlicerBackend b);
SlicerBackend slicerBackendFromString(const QString &s);
QString slicerBackendDisplayName(SlicerBackend b);

} // namespace laserapp
