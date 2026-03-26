// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "mainwindow.h"
#include "camera_dock_widget.h"
#include "camera_manager.h"

#include <opencv2/imgproc.hpp>

#include <QLineF>
#include <QSettings>

#include <algorithm>
#include <cmath>

namespace {

constexpr const char *kAutoAlignDetectedPreviewId = "auto_align_detected";
constexpr const char *kAutoAlignJobPreviewId = "auto_align_job";

struct OrientedBox {
	cv::RotatedRect rect;
	double major = 0.0;
	double minor = 0.0;
	double angleDeg = 0.0;
};

struct AlignmentCandidate {
	QVector<QPointF> sceneContour;
	OrientedBox box;
	double areaPx = 0.0;
	double score = std::numeric_limits<double>::max();
};

static double normalizeDegrees180(double angleDeg) {
	while (angleDeg <= -180.0) {
		angleDeg += 360.0;
	}
	while (angleDeg > 180.0) {
		angleDeg -= 360.0;
	}
	return angleDeg;
}

static double normalizeDegrees90(double angleDeg) {
	angleDeg = normalizeDegrees180(angleDeg);
	while (angleDeg <= -90.0) {
		angleDeg += 180.0;
	}
	while (angleDeg > 90.0) {
		angleDeg -= 180.0;
	}
	return angleDeg;
}

static QVector<QPointF> samplePathPoints(const QPainterPath &path) {
	QVector<QPointF> points;
	for (const QPolygonF &poly : path.toSubpathPolygons()) {
		for (const QPointF &point : poly) {
			points.push_back(point);
		}
	}
	if (points.size() >= 5) {
		return points;
	}

	const int elementCount = path.elementCount();
	for (int index = 0; index < elementCount; ++index) {
		const auto element = path.elementAt(index);
		points.push_back(QPointF(element.x, element.y));
	}
	if (points.size() >= 5) {
		return points;
	}

	const QRectF bounds = path.boundingRect();
	if (bounds.isValid() && !bounds.isEmpty()) {
		points.push_back(bounds.topLeft());
		points.push_back(bounds.topRight());
		points.push_back(bounds.bottomRight());
		points.push_back(bounds.bottomLeft());
		points.push_back(bounds.center());
	}
	return points;
}

static std::vector<cv::Point2f> toCvPoints(const QVector<QPointF> &points) {
	std::vector<cv::Point2f> cvPoints;
	cvPoints.reserve(static_cast<size_t>(points.size()));
	for (const QPointF &point : points) {
		cvPoints.emplace_back(static_cast<float>(point.x()), static_cast<float>(point.y()));
	}
	return cvPoints;
}

static std::optional<OrientedBox> orientedBoxFromPoints(const QVector<QPointF> &points) {
	if (points.size() < 5) {
		return std::nullopt;
	}
	const std::vector<cv::Point2f> cvPoints = toCvPoints(points);
	if (cvPoints.size() < 5) {
		return std::nullopt;
	}

	OrientedBox box;
	box.rect = cv::minAreaRect(cvPoints);
	box.major = box.rect.size.width;
	box.minor = box.rect.size.height;
	box.angleDeg = box.rect.angle;
	if (box.major < box.minor) {
		std::swap(box.major, box.minor);
		box.angleDeg += 90.0;
	}
	box.angleDeg = normalizeDegrees90(box.angleDeg);
	if (!(box.major > 1e-6) || !(box.minor > 1e-6)) {
		return std::nullopt;
	}
	return box;
}

static QPainterPath closedPathFromPoints(const QVector<QPointF> &points) {
	QPainterPath path;
	if (points.isEmpty()) {
		return path;
	}
	path.moveTo(points.front());
	for (int index = 1; index < points.size(); ++index) {
		path.lineTo(points[index]);
	}
	path.closeSubpath();
	return path;
}

static QVector<QPointF> contourToScenePoints(const std::vector<cv::Point> &contour, const QTransform &imageToScene) {
	QVector<QPointF> points;
	points.reserve(static_cast<int>(contour.size()));
	for (const cv::Point &point : contour) {
		points.push_back(imageToScene.map(QPointF(point.x, point.y)));
	}
	return points;
}

static cv::Mat makeGrayImage(const QImage &frame) {
	QImage rgba = frame.convertToFormat(QImage::Format_RGBA8888);
	cv::Mat rgbaMat(rgba.height(), rgba.width(), CV_8UC4,
		reinterpret_cast<void *>(const_cast<uchar *>(rgba.constBits())), rgba.bytesPerLine());
	cv::Mat gray;
	cv::cvtColor(rgbaMat, gray, cv::COLOR_RGBA2GRAY);
	return gray.clone();
}

static double safeLogRatio(double lhs, double rhs) {
	const double a = std::max(lhs, 1e-6);
	const double b = std::max(rhs, 1e-6);
	return std::abs(std::log(a / b));
}

static double contourShapeDistance(const QVector<QPointF> &lhs, const QVector<QPointF> &rhs) {
	if (lhs.size() < 5 || rhs.size() < 5) {
		return 2.5;
	}
	const std::vector<cv::Point2f> lhsPoints = toCvPoints(lhs);
	const std::vector<cv::Point2f> rhsPoints = toCvPoints(rhs);
	if (lhsPoints.size() < 5 || rhsPoints.size() < 5) {
		return 2.5;
	}
	const double distance = cv::matchShapes(lhsPoints, rhsPoints, cv::CONTOURS_MATCH_I1, 0.0);
	if (!std::isfinite(distance)) {
		return 2.5;
	}
	return std::clamp(distance, 0.0, 6.0);
}

static QString cameraDisplayLabel(laserapp::CameraManager *cameraManager, const QString &sourceId) {
	if (!cameraManager) {
		return sourceId;
	}
	if (auto *source = cameraManager->source(sourceId)) {
		const QString label = source->info().displayName.trimmed();
		if (!label.isEmpty()) {
			return label;
		}
	}
	return sourceId;
}

static QString alignmentSummaryText(const QString &cameraLabel,
	double confidence,
	const QPointF &translationMm,
	double rotationDeg,
	qint64 frameAgeMs = -1,
	qint64 registrationAgeMs = -1,
	const QPointF &manualTranslationMm = QPointF(),
	double manualRotationDeg = 0.0) {
	QString summary = QStringLiteral("Aligned via %1 · %2%% confidence · %3° · X %4 mm · Y %5 mm")
		.arg(cameraLabel)
		.arg(qRound(std::clamp(confidence, 0.0, 1.0) * 100.0))
		.arg(rotationDeg, 0, 'f', 1)
		.arg(translationMm.x(), 0, 'f', 1)
		.arg(translationMm.y(), 0, 'f', 1);
	QStringList healthNotes;
	if (frameAgeMs >= 0) {
		healthNotes << QStringLiteral("frame %1s old").arg(frameAgeMs / 1000.0, 0, 'f', frameAgeMs < 10000 ? 1 : 0);
	}
	if (registrationAgeMs >= 0) {
		healthNotes << QStringLiteral("registration %1m old").arg(registrationAgeMs / 60000.0, 0, 'f', registrationAgeMs < (10 * 60000) ? 1 : 0);
	}
	if (!healthNotes.isEmpty()) {
		summary += QStringLiteral(" · %1").arg(healthNotes.join(QStringLiteral(" · ")));
	}
	if (std::abs(manualTranslationMm.x()) > 0.05 || std::abs(manualTranslationMm.y()) > 0.05 || std::abs(manualRotationDeg) > 0.05) {
		summary += QStringLiteral(" · Manual nudge X %1 mm Y %2 mm Rot %3°")
			.arg(manualTranslationMm.x(), 0, 'f', 1)
			.arg(manualTranslationMm.y(), 0, 'f', 1)
			.arg(manualRotationDeg, 0, 'f', 1);
	}
	return summary;
}

static QString automaticAlignmentReviewReason(double confidence, qint64 frameAgeMs, qint64 registrationAgeMs) {
	QStringList reasons;
	if (confidence < 0.80) {
		reasons << QStringLiteral("confidence is borderline");
	}
	if (frameAgeMs > 2500) {
		reasons << QStringLiteral("live frame is stale");
	}
	if (registrationAgeMs > (15 * 60 * 1000)) {
		reasons << QStringLiteral("camera registration is old");
	}
	if (reasons.isEmpty()) {
		return QString();
	}
	return QStringLiteral("Review before send: %1.").arg(reasons.join(QStringLiteral(", ")));
}

static QString alignmentFailureGuidance(const QString &errorText, const QString &preferredCameraLabel) {
	const QString trimmed = errorText.trimmed();
	if (trimmed.isEmpty()) {
		return QString();
	}

	QString guidance;
	if (trimmed.contains(QStringLiteral("Camera panel is not available"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Open the Camera panel, start a camera feed, then register it against the bed before retrying.");
	} else if (trimmed.contains(QStringLiteral("Preferred alignment camera is unavailable"), Qt::CaseInsensitive)) {
		guidance = preferredCameraLabel.isEmpty()
			? QStringLiteral("Register a camera with a live frame, or clear the preferred camera setting in Preferences.")
			: QStringLiteral("Bring %1 online and register it, or switch the preferred camera in Preferences or Process Job.").arg(preferredCameraLabel);
	} else if (trimmed.contains(QStringLiteral("does not have a usable frame"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Wait for a fresh frame, then retry. If the feed stays blank, restart the camera source.");
	} else if (trimmed.contains(QStringLiteral("No output-enabled geometry"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Enable output on the layers or shapes you want to process, then retry alignment.");
	} else if (trimmed.contains(QStringLiteral("estimate the job orientation"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("The job needs clearer geometry for pose estimation. Try selecting fewer shapes or using a more directional outline.");
	} else if (trimmed.contains(QStringLiteral("Failed to prepare the camera frame"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Retry once. If it persists, restart the camera feed and verify the registration image updates.");
	} else if (trimmed.contains(QStringLiteral("Could not find a part silhouette"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Increase contrast between the part and bed, remove clutter from the frame, or choose a closer registered camera.");
	} else if (trimmed.contains(QStringLiteral("confidence is too low"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Retry with a cleaner frame, isolate the part, or use a tighter registered camera view before sending.");
	} else if (trimmed.contains(QStringLiteral("does not match the job geometry closely enough"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Confirm the correct job is loaded, then try a camera with a tighter view or rotate the part so its outline is more distinct.");
	} else if (trimmed.contains(QStringLiteral("Multiple similar part silhouettes were found"), Qt::CaseInsensitive)) {
		guidance = QStringLiteral("Leave only one candidate part in view, mask the others, or pick a preferred camera that isolates the target part.");
	}

	if (guidance.isEmpty()) {
		return trimmed;
	}
	return QStringLiteral("%1\nTip: %2").arg(trimmed, guidance);
}

} // namespace

bool MainWindow::automaticPartAlignmentEnabled() const {
	QSettings settings(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	return settings.value(QStringLiteral("ui/automaticPartAlignmentEnabled"), true).toBool();
}

void MainWindow::setAutomaticPartAlignmentEnabled(bool enabled) const {
	QSettings settings(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	settings.setValue(QStringLiteral("ui/automaticPartAlignmentEnabled"), enabled);
}

QString MainWindow::preferredAutomaticPartAlignmentCamera() const {
	QSettings settings(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	return settings.value(QStringLiteral("ui/automaticPartAlignmentPreferredCamera"), QString()).toString().trimmed();
}

void MainWindow::setPreferredAutomaticPartAlignmentCamera(const QString &sourceId) const {
	QSettings settings(QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam"));
	settings.setValue(QStringLiteral("ui/automaticPartAlignmentPreferredCamera"), sourceId.trimmed());
}

QPainterPath MainWindow::documentCombinedScenePath(const laserapp::SvgDocument &doc) const {
	QPainterPath combined;
	for (const auto &shape : doc.shapes) {
		if (!shape.outputEnabled) {
			continue;
		}
		const QPainterPath scenePath = shapeToScenePath(shape);
		if (!scenePath.isEmpty()) {
			combined.addPath(scenePath);
		}
	}
	return combined;
}

bool MainWindow::computeAutomaticPartAlignment(const laserapp::SvgDocument &doc,
	AutomaticPartAlignmentState &outState,
	QString *errorOut) const {
	// Delegate to the overload using the global preferred camera.
	return computeAutomaticPartAlignment(doc, outState, errorOut, QString());
}

bool MainWindow::computeAutomaticPartAlignment(const laserapp::SvgDocument &doc,
	AutomaticPartAlignmentState &outState,
	QString *errorOut,
	const QString &cameraSourceIdOverride) const {
	if (!cameraDockWidget_) {
		if (errorOut) {
			*errorOut = QStringLiteral("Camera panel is not available.");
		}
		return false;
	}

	const QString preferredSourceId = cameraSourceIdOverride.isEmpty()
		? preferredAutomaticPartAlignmentCamera()
		: cameraSourceIdOverride;
	AlignmentCameraSnapshot snapshot;
	if (!cameraDockWidget_->preferredRegisteredCameraSnapshot(preferredSourceId, &snapshot)) {
		if (errorOut) {
			*errorOut = preferredSourceId.isEmpty()
				? QStringLiteral("No registered alignment camera with a live frame is available.")
				: QStringLiteral("Preferred alignment camera is unavailable. Register it or switch the camera preference.");
		}
		return false;
	}
	if (snapshot.frame.isNull()) {
		if (errorOut) {
			*errorOut = QStringLiteral("The alignment camera does not have a usable frame yet.");
		}
		return false;
	}

	const QPainterPath jobPath = documentCombinedScenePath(doc);
	if (jobPath.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("No output-enabled geometry is available for alignment.");
		}
		return false;
	}

	const QVector<QPointF> jobPoints = samplePathPoints(jobPath);
	const std::optional<OrientedBox> jobBox = orientedBoxFromPoints(jobPoints);
	if (!jobBox.has_value()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not estimate the job orientation for alignment.");
		}
		return false;
	}

	cv::Mat gray = makeGrayImage(snapshot.frame);
	if (gray.empty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Failed to prepare the camera frame for alignment.");
		}
		return false;
	}
	cv::GaussianBlur(gray, gray, cv::Size(5, 5), 0.0);

	const double expectedMajor = std::max(jobBox->major, 1e-3);
	const double expectedMinor = std::max(jobBox->minor, 1e-3);
	const double imageArea = static_cast<double>(gray.cols) * static_cast<double>(gray.rows);
	const double minContourAreaPx = std::max(800.0, imageArea * 0.0025);

	QVector<AlignmentCandidate> candidates;

	for (const bool invert : {false, true}) {
		cv::Mat mask;
		const int mode = (invert ? cv::THRESH_BINARY_INV : cv::THRESH_BINARY) | cv::THRESH_OTSU;
		cv::threshold(gray, mask, 0.0, 255.0, mode);
		cv::morphologyEx(mask, mask, cv::MORPH_OPEN,
			cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(3, 3)));
		cv::morphologyEx(mask, mask, cv::MORPH_CLOSE,
			cv::getStructuringElement(cv::MORPH_ELLIPSE, cv::Size(7, 7)));

		std::vector<std::vector<cv::Point>> contours;
		cv::findContours(mask, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
		for (const auto &contour : contours) {
			const double contourAreaPx = std::abs(cv::contourArea(contour));
			if (!(contourAreaPx >= minContourAreaPx) || contour.size() < 5) {
				continue;
			}

			const QVector<QPointF> sceneContour = contourToScenePoints(contour, snapshot.imageToScene);
			const std::optional<OrientedBox> targetBox = orientedBoxFromPoints(sceneContour);
			if (!targetBox.has_value()) {
				continue;
			}

			const double targetMajor = std::max(targetBox->major, 1e-3);
			const double targetMinor = std::max(targetBox->minor, 1e-3);
			const double sizeScore = safeLogRatio(targetMajor, expectedMajor)
				+ safeLogRatio(targetMinor, expectedMinor);
			const double areaScore = safeLogRatio(targetMajor * targetMinor, expectedMajor * expectedMinor);
			const double shapeScore = contourShapeDistance(jobPoints, sceneContour);
			const double score = (sizeScore * 1.15)
				+ (areaScore * 0.35)
				+ (shapeScore * 1.25)
				- (0.08 * std::log(std::max(1.0, contourAreaPx)));
			AlignmentCandidate candidate;
			candidate.sceneContour = sceneContour;
			candidate.box = *targetBox;
			candidate.areaPx = contourAreaPx;
			candidate.score = score;
			candidates.push_back(std::move(candidate));
		}
	}

	if (candidates.isEmpty()) {
		if (errorOut) {
			*errorOut = QStringLiteral("Could not find a part silhouette in the camera frame.");
		}
		return false;
	}

	std::sort(candidates.begin(), candidates.end(), [](const AlignmentCandidate &lhs, const AlignmentCandidate &rhs) {
		return lhs.score < rhs.score;
	});

	const AlignmentCandidate &bestCandidate = candidates.front();
	const double bestScore = bestCandidate.score;

	if (bestScore > 3.25) {
		if (errorOut) {
			*errorOut = QStringLiteral("Camera found a candidate, but it does not match the job geometry closely enough.");
		}
		return false;
	}

	const double ambiguousDistanceMm = std::max(6.0, std::min(expectedMajor, expectedMinor) * 0.35);
	for (int index = 1; index < candidates.size(); ++index) {
		const AlignmentCandidate &candidate = candidates[index];
		const double scoreGap = candidate.score - bestScore;
		const QPointF bestCenter(bestCandidate.box.rect.center.x, bestCandidate.box.rect.center.y);
		const QPointF candidateCenter(candidate.box.rect.center.x, candidate.box.rect.center.y);
		const double centerDistance = QLineF(bestCenter, candidateCenter).length();
		if (scoreGap < 0.18 && centerDistance > ambiguousDistanceMm) {
			if (errorOut) {
				*errorOut = QStringLiteral("Multiple similar part silhouettes were found. Isolate the part or choose a preferred alignment camera.");
			}
			return false;
		}
	}

	const QPointF jobCenter(jobBox->rect.center.x, jobBox->rect.center.y);
	const QPointF targetCenter(bestCandidate.box.rect.center.x, bestCandidate.box.rect.center.y);
	const double deltaAngle = normalizeDegrees180(bestCandidate.box.angleDeg - jobBox->angleDeg);

	QTransform jobTransform;
	jobTransform.translate(targetCenter.x(), targetCenter.y());
	jobTransform.rotate(deltaAngle);
	jobTransform.translate(-jobCenter.x(), -jobCenter.y());

	const QString cameraLabel = cameraDisplayLabel(cameraManager_, snapshot.sourceId);
	const double confidence = std::clamp(std::exp(-0.55 * bestScore), 0.0, 1.0);
	if (confidence < 0.62) {
		if (errorOut) {
			*errorOut = QStringLiteral("Alignment confidence is too low to trust automatically.");
		}
		return false;
	}
	const QString reviewReason = automaticAlignmentReviewReason(confidence, snapshot.frameAgeMs, snapshot.registrationAgeMs);

	outState = AutomaticPartAlignmentState{};
	outState.active = true;
	outState.cameraSourceId = snapshot.sourceId;
	outState.cameraDisplayName = snapshot.displayName;
	outState.frame = snapshot.frame;
	outState.imageToScene = snapshot.imageToScene;
	outState.jobTransform = jobTransform;
	outState.detectedPartPath = closedPathFromPoints(bestCandidate.sceneContour);
	outState.sourceJobPath = jobPath;
	outState.alignedJobPath = jobTransform.map(jobPath);
	outState.alignedBounds = outState.alignedJobPath.boundingRect();
	outState.translationMm = targetCenter - jobCenter;
	outState.rotationDeg = deltaAngle;
	outState.confidence = confidence;
	outState.frameAgeMs = snapshot.frameAgeMs;
	outState.registrationAgeMs = snapshot.registrationAgeMs;
	outState.reviewRequired = !reviewReason.isEmpty();
	outState.accepted = !outState.reviewRequired;
	outState.reviewReason = reviewReason;
	outState.summary = alignmentSummaryText(cameraLabel, confidence, outState.translationMm, deltaAngle, snapshot.frameAgeMs, snapshot.registrationAgeMs);
	return true;
}

bool MainWindow::computeAlignmentForMachine(const laserapp::SvgDocument &subDoc,
	const QString &cameraSourceId,
	AutomaticPartAlignmentState &outState,
	QString *errorOut) const {
	return computeAutomaticPartAlignment(subDoc, outState, errorOut, cameraSourceId);
}

bool MainWindow::prepareAutomaticPartAlignment(const laserapp::SvgDocument &sourceDoc,
	laserapp::SvgDocument *alignedDocOut,
	QString *statusOut,
	bool ignorePreference) {
	if (!ignorePreference && !automaticPartAlignmentEnabled()) {
		clearAutomaticPartAlignment();
		if (alignedDocOut) {
			*alignedDocOut = sourceDoc;
		}
		if (statusOut) {
			statusOut->clear();
		}
		return false;
	}

	if (alignedDocOut) {
		*alignedDocOut = sourceDoc;
	}

	AutomaticPartAlignmentState nextState;
	QString error;
	if (!computeAutomaticPartAlignment(sourceDoc, nextState, &error)) {
		const QString preferredCameraLabel = cameraDisplayLabel(cameraManager_, preferredAutomaticPartAlignmentCamera());
		const QString detailedError = alignmentFailureGuidance(error, preferredCameraLabel);
		clearAutomaticPartAlignment();
		updateAutomaticPartAlignmentStatusChip(detailedError);
		if (statusOut) {
			*statusOut = detailedError;
		}
		return false;
	}

	automaticPartAlignment_ = nextState;
	refreshAutomaticPartAlignmentCanvasPreview();
	if (alignedDocOut) {
		*alignedDocOut = applyAutomaticPartAlignment(sourceDoc);
	}
	if (statusOut) {
		*statusOut = automaticPartAlignment_.reviewRequired
			? QStringLiteral("%1\n%2").arg(automaticPartAlignment_.summary, automaticPartAlignment_.reviewReason)
			: automaticPartAlignment_.summary;
	}
	updateAutomaticPartAlignmentStatusChip();
	return true;
}

laserapp::SvgDocument MainWindow::applyAutomaticPartAlignment(const laserapp::SvgDocument &doc) const {
	if (!automaticPartAlignment_.active) {
		return doc;
	}
	laserapp::SvgDocument aligned = doc;
	applyGlobalTransformToDocument(aligned, automaticPartAlignment_.jobTransform);
	return aligned;
}

void MainWindow::refreshAutomaticPartAlignmentCanvasPreview() {
	if (!preview_) {
		return;
	}

	preview_->clearExternalPreview(this, QString::fromLatin1(kAutoAlignDetectedPreviewId));
	preview_->clearExternalPreview(this, QString::fromLatin1(kAutoAlignJobPreviewId));
	if (!automaticPartAlignment_.active) {
		return;
	}

	if (preview_->hasCameraOverlaySlot(automaticPartAlignment_.cameraSourceId)) {
		preview_->setCameraOverlaySlotImage(automaticPartAlignment_.cameraSourceId, automaticPartAlignment_.frame);
		preview_->setCameraOverlaySlotTransform(automaticPartAlignment_.cameraSourceId, automaticPartAlignment_.imageToScene);
		preview_->setCameraOverlaySlotEnabled(automaticPartAlignment_.cameraSourceId, true);
		preview_->setCameraOverlaySlotOpacity(automaticPartAlignment_.cameraSourceId, 0.42);
	}

	preview_->setExternalPreview(
		this,
		QString::fromLatin1(kAutoAlignDetectedPreviewId),
		QVector<QPainterPath>{automaticPartAlignment_.detectedPartPath},
		QVector<QColor>{QColor(255, 176, 59)},
		false);
	preview_->setExternalPreview(
		this,
		QString::fromLatin1(kAutoAlignJobPreviewId),
		QVector<QPainterPath>{automaticPartAlignment_.alignedJobPath},
		QVector<QColor>{QColor(56, 189, 248)},
		false);
}

void MainWindow::clearAutomaticPartAlignment(bool clearCanvasPreview) {
	automaticPartAlignment_ = AutomaticPartAlignmentState{};
	if (clearCanvasPreview && preview_) {
		preview_->clearExternalPreview(this, QString::fromLatin1(kAutoAlignDetectedPreviewId));
		preview_->clearExternalPreview(this, QString::fromLatin1(kAutoAlignJobPreviewId));
	}
	updateAutomaticPartAlignmentStatusChip();
}

void MainWindow::updateAutomaticPartAlignmentStatusChip(const QString &statusMessage) {
	if (!cameraStatusChip_) {
		return;
	}

	if (!statusMessage.trimmed().isEmpty() && !automaticPartAlignment_.active) {
		cameraStatusChip_->setText(QStringLiteral("Align: Review"));
		cameraStatusChip_->setToolTip(statusMessage.trimmed());
		setChipActive(cameraStatusChip_, true, QColor(245, 158, 11));
		return;
	}

	if (!automaticPartAlignmentEnabled()) {
		cameraStatusChip_->setText(QStringLiteral("Align: Off"));
		cameraStatusChip_->setToolTip(QStringLiteral("Automatic camera alignment is disabled in Preferences."));
		setChipActive(cameraStatusChip_, false, QColor(148, 163, 184));
		return;
	}

	if (automaticPartAlignment_.active) {
		const QString tooltip = automaticPartAlignment_.reviewRequired
			? QStringLiteral("%1\n%2").arg(automaticPartAlignment_.summary, automaticPartAlignment_.reviewReason)
			: automaticPartAlignment_.summary;
		cameraStatusChip_->setText(automaticPartAlignment_.reviewRequired
			? QStringLiteral("Align: Review")
			: QStringLiteral("Align: %1%%").arg(qRound(automaticPartAlignment_.confidence * 100.0)));
		cameraStatusChip_->setToolTip(tooltip);
		setChipActive(cameraStatusChip_, true, automaticPartAlignment_.reviewRequired ? QColor(245, 158, 11) : QColor(56, 189, 248));
		return;
	}

	const QString preferredCamera = preferredAutomaticPartAlignmentCamera();
	const QString preferredCameraLabel = cameraDisplayLabel(cameraManager_, preferredCamera);
	AlignmentCameraSnapshot snapshot;
	const bool cameraReady = cameraDockWidget_ && cameraDockWidget_->preferredRegisteredCameraSnapshot(preferredCamera, &snapshot);
	const bool cameraHealthy = cameraReady && snapshot.hasFreshFrame && snapshot.hasRecentRegistration;
	const QString tooltip = preferredCamera.isEmpty()
		? (cameraReady
			? (cameraHealthy
				? QStringLiteral("Automatic camera alignment is ready and will use the best registered camera.")
				: QStringLiteral("Automatic camera alignment found a registered camera, but its frame or registration is stale. Open Process Job to review before send."))
			: QStringLiteral("Automatic camera alignment is armed, but no registered camera is ready yet."))
		: (cameraReady
			? (cameraHealthy
				? QStringLiteral("Automatic camera alignment is ready and prefers %1.").arg(preferredCameraLabel)
				: QStringLiteral("Automatic camera alignment prefers %1, but its frame or registration is stale. Refresh the camera before sending.").arg(preferredCameraLabel))
			: QStringLiteral("Automatic camera alignment prefers %1, but that camera is not registered or has no live frame.").arg(preferredCameraLabel));
	cameraStatusChip_->setText(cameraReady
		? (cameraHealthy ? QStringLiteral("Align: Ready") : QStringLiteral("Align: Review"))
		: QStringLiteral("Align: Waiting"));
	cameraStatusChip_->setToolTip(tooltip);
	setChipActive(cameraStatusChip_, true, cameraHealthy ? QColor(34, 197, 94) : QColor(245, 158, 11));
}
