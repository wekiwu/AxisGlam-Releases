// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "camera_source.h"
#include "fiducial_detector.h"

#include <QWidget>
#include <QMap>
#include <QImage>
#include <QTransform>
#include <QtGlobal>

class QTabWidget;
class QLabel;
class QPushButton;
class QCheckBox;
class QSlider;
class QComboBox;
class SvgView;

namespace laserapp {
class CameraManager;
} // namespace laserapp

/// Per-camera tab state.
struct CameraTabState {
	QString sourceId;
	QLabel *previewLabel = nullptr;
	QLabel *statusLabel = nullptr;
	QPushButton *startStopBtn = nullptr;
	QPushButton *detectBtn = nullptr;
	QPushButton *registerBtn = nullptr;
	QPushButton *clearRegBtn = nullptr;
	QCheckBox *overlayCheck = nullptr;
	QCheckBox *editableCheck = nullptr;
	QSlider *opacitySlider = nullptr;
	QPushButton *traceBtn = nullptr;           // Scan-to-cut: vectorise frame and place on canvas
	QPushButton *detectMaterialBtn = nullptr;  // AI material classification from frame
	QComboBox *machineCombo = nullptr;         // Linked machine for per-machine alignment

	// Registration state
	QImage lastFrame;
	QVector<LaserAppDetectedFiducial> detectedFiducials;
	QTransform imageToScene;
	bool hasRegistration = false;
	qint64 lastFrameTimestampMs = 0;
	qint64 lastRegistrationTimestampMs = 0;
	laserapp::CameraSource::State sourceState = laserapp::CameraSource::State::Disconnected;
};

struct AlignmentCameraSnapshot {
	QString sourceId;
	QString displayName;
	QImage frame;
	QTransform imageToScene;
	laserapp::CameraSource::State sourceState = laserapp::CameraSource::State::Disconnected;
	qint64 frameAgeMs = -1;
	qint64 registrationAgeMs = -1;
	bool hasFreshFrame = false;
	bool hasRecentRegistration = false;
};

/// Multi-camera dock widget that replaces the single-camera inline dock.
/// Shows one tab per registered CameraSource, with preview, controls,
/// fiducial detection, registration, and overlay management.
class CameraDockWidget : public QWidget {
	Q_OBJECT
public:
	explicit CameraDockWidget(laserapp::CameraManager *mgr,
							  SvgView *svgView,
							  QWidget *parent = nullptr);
	~CameraDockWidget() override = default;

	/// Set the scene points used for 2/3/4-point registration.
	void setRegistrationScenePoints(const QVector<QPointF> &pts);

	/// Update the machine list shown in each camera tab's "Linked Machine" combo.
	void updateMachineList(const QStringList &connectedMachineLabels);

	/// Returns the best available registered camera snapshot for automatic alignment.
	bool preferredRegisteredCamera(const QString &preferredSourceId, QString *sourceId, QImage *frame, QTransform *imageToScene) const;
	bool preferredRegisteredCameraSnapshot(const QString &preferredSourceId, AlignmentCameraSnapshot *snapshot) const;

signals:
	/// Emitted when the user clicks inside the camera overlay on the canvas.
	void overlayClicked(const QString &sourceId, QPointF scenePos);

	/// Emitted when the user requests a scan-to-cut trace.
	/// frame is the captured camera image; imageToScene maps pixel coords to scene (mm) coords.
	void traceToCanvasRequested(const QString &sourceId, const QImage &frame, const QTransform &imageToScene);

	/// Emitted when the user requests AI material detection on the current frame.
	void materialDetectRequested(const QString &sourceId, const QImage &frame);

	/// Emitted when the user links a camera to a machine session.
	void cameraLinkedToMachine(const QString &cameraSourceId, const QString &machineLabel);

private slots:
	void onSourceAdded(const QString &id);
	void onSourceRemoved(const QString &id);
	void onFrameReady(const QString &id, const QImage &frame);
	void onStateChanged(const QString &id, laserapp::CameraSource::State state);

	void onStartStop(const QString &id);
	void onDetectFiducials(const QString &id);
	void onRegister(const QString &id);
	void onClearRegistration(const QString &id);
	void onOverlayToggled(const QString &id, bool enabled);
	void onEditableToggled(const QString &id, bool editable);
	void onOpacityChanged(const QString &id, int value);
	void onTraceToCanvas(const QString &id);
	void onDetectMaterial(const QString &id);
	void onAddCamera();

private:
	QWidget *createTab(const QString &id);
	void updatePreview(CameraTabState &tab, const QImage &frame);
	void updateStatusLabel(CameraTabState &tab, laserapp::CameraSource::State state);
	void pushOverlayToView(const CameraTabState &tab);

	laserapp::CameraManager *mgr_ = nullptr;
	SvgView *svgView_ = nullptr;
	QTabWidget *tabWidget_ = nullptr;
	QPushButton *addCameraBtn_ = nullptr;
	QMap<QString, CameraTabState> tabs_;
	QVector<QPointF> registrationScenePts_;
};
