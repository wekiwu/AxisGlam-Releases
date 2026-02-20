#pragma once

#include "camera_source.h"

#include <QWidget>
#include <QMap>
#include <QImage>
#include <QTransform>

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

struct LaserAppDetectedFiducial;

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

	// Registration state
	QImage lastFrame;
	QVector<LaserAppDetectedFiducial> detectedFiducials;
	QTransform imageToScene;
	bool hasRegistration = false;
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

signals:
	/// Emitted when the user clicks inside the camera overlay on the canvas.
	void overlayClicked(const QString &sourceId, QPointF scenePos);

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
