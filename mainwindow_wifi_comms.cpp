// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "mainwindow.h"

#include "license_manager.h"

#include <QtNetwork/QNetworkAccessManager>
#include <QtNetwork/QNetworkRequest>
#include <QtNetwork/QNetworkReply>
#include <QtNetwork/QHttpMultiPart>

#include <QMessageBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QProgressDialog>
#include <QStandardPaths>
#include <QTimer>
#include <QEventLoop>
#include <QApplication>
#include <QCoreApplication>
#include <QStringLiteral>
#include <QUrl>
#include <QUrlQuery>
#include <QThread>
#include <QtCore/QRegularExpression>
#include <cmath>

#include "network_helpers.h"

void MainWindow::startXtoolWifiStatusPolling() {
	if (!xtoolWifiStatusLabel_) {
		return;
	}

	if (!xtoolWifiStatusNam_) {
		xtoolWifiStatusNam_ = new QNetworkAccessManager(this);
	}

	xtoolWifiLastProgressLine_ = -1;
	xtoolWifiLastProgressWorking_ = -1;
	xtoolWifiLastProgressValue_ = -1.0;
	xtoolWifiProgressLastChange_.invalidate();
	xtoolWifiStallProbeInFlight_ = false;
	xtoolWifiStallDialogShown_ = false;
	xtoolWifiJobActive_ = false;
	xtoolWifiConsecutivePollFailures_ = 0;
	xtoolWifiConnected_ = false;
	clearXtoolWifiResponseEvidence();

	if (!xtoolWifiStatusTimer_) {
		xtoolWifiStatusTimer_ = new QTimer(this);
		xtoolWifiStatusTimer_->setInterval(1500);
		connect(xtoolWifiStatusTimer_, &QTimer::timeout, this, &MainWindow::pollXtoolWifiProgress);
		xtoolWifiStatusTimer_->start();
	}

	// Start position polling (less frequent than progress polling)
	if (!xtoolWifiPositionTimer_) {
		xtoolWifiPositionTimer_ = new QTimer(this);
		xtoolWifiPositionTimer_->setInterval(1000);
		connect(xtoolWifiPositionTimer_, &QTimer::timeout, this, &MainWindow::pollXtoolWifiPosition);
		xtoolWifiPositionTimer_->start();
	}

	// Start periodic health check to detect WiFi device going offline
	if (!xtoolWifiHealthCheckTimer_) {
		xtoolWifiHealthCheckTimer_ = new QTimer(this);
		xtoolWifiHealthCheckTimer_->setInterval(5000);
		connect(xtoolWifiHealthCheckTimer_, &QTimer::timeout, this, &MainWindow::probeXtoolWifiConnection);
		xtoolWifiHealthCheckTimer_->start();
	}

	pollXtoolWifiProgress();
}

void MainWindow::probeXtoolWifiConnection() {
	const QString host = xtoolWifiHost_.trimmed();
	const int port = std::clamp(xtoolWifiPort_, 1, 65535);
#ifdef QT_DEBUG
	qDebug() << "[xTool WiFi] probeXtoolWifiConnection: host=" << host << "port=" << port;
#endif
	if (host.isEmpty()) {
		xtoolWifiConnected_ = false;
		clearXtoolWifiResponseEvidence();
		updateMachineManagerConnectionStatus();
		updateMachineStatus();
		return;
	}
	if (!xtoolWifiStatusNam_) {
		xtoolWifiStatusNam_ = new QNetworkAccessManager(this);
	}
	// Try /progress first (works reliably), then /status as fallback
	auto tryEndpoint = [this, host, port](const QString &path, bool isFallback) {
		const QUrl url(QStringLiteral("http://%1:%2%3").arg(host).arg(port).arg(path));
		QNetworkRequest req(url);
		req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
		QNetworkReply *reply = xtoolWifiStatusNam_->get(req);
		QTimer *abortTimer = new QTimer(reply);
		abortTimer->setSingleShot(true);
		connect(abortTimer, &QTimer::timeout, reply, &QNetworkReply::abort);
		abortTimer->start(3000);
		connect(reply, &QNetworkReply::finished, this, [this, reply, path, isFallback, host, port]() {
			bool success = false;
			if (reply->error() == QNetworkReply::NoError) {
				const QByteArray body = reply->readAll();
				QJsonParseError pe;
				const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);
				if (pe.error == QJsonParseError::NoError && doc.isObject()) {
					const QJsonObject o = doc.object();
					if (o.contains(QStringLiteral("mode")) || o.contains(QStringLiteral("progress"))) {
						success = true;
					}
				}
			} else {
				qWarning() << "[xTool WiFi] probe" << path << "error:" << reply->errorString();
			}
			threadSafeDeleteLater(reply);
			if (success) {
				xtoolWifiConnected_ = true;
				noteXtoolWifiResponseEvidence();
				qInfo() << "[xTool WiFi] probe: CONNECTED via" << path;
				updateMachineManagerConnectionStatus();
				updateMachineStatus();
			} else if (!isFallback) {
				// /progress failed, try /status as fallback
#ifdef QT_DEBUG
				qDebug() << "[xTool WiFi] /progress failed, trying /status fallback";
#endif
				probeXtoolWifiEndpoint(QStringLiteral("/status"), true);
			} else {
				xtoolWifiConnected_ = false;
				clearXtoolWifiResponseEvidence();
				qWarning() << "[xTool WiFi] probe: all endpoints failed, NOT CONNECTED";
				statusBar()->showMessage(
					QStringLiteral("xTool Wi\xe2\x80\x91" "Fi: device not reachable at %1:%2")
						.arg(xtoolWifiHost_.trimmed())
						.arg(xtoolWifiPort_), 8000);
				updateMachineManagerConnectionStatus();
				updateMachineStatus();
			}
		});
	};
	tryEndpoint(QStringLiteral("/progress"), false);
}

void MainWindow::probeXtoolWifiEndpoint(const QString &path, bool isFallback) {
	const QString host = xtoolWifiHost_.trimmed();
	const int port = std::clamp(xtoolWifiPort_, 1, 65535);
	if (!xtoolWifiStatusNam_) xtoolWifiStatusNam_ = new QNetworkAccessManager(this);
	const QUrl url(QStringLiteral("http://%1:%2%3").arg(host).arg(port).arg(path));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	QNetworkReply *reply = xtoolWifiStatusNam_->get(req);
	QTimer *abortTimer = new QTimer(reply);
	abortTimer->setSingleShot(true);
	connect(abortTimer, &QTimer::timeout, reply, &QNetworkReply::abort);
	abortTimer->start(3000);
	connect(reply, &QNetworkReply::finished, this, [this, reply, path, isFallback]() {
		bool success = false;
		if (reply->error() == QNetworkReply::NoError) {
			const QByteArray body = reply->readAll();
			QJsonParseError pe;
			const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);
			if (pe.error == QJsonParseError::NoError && doc.isObject()) {
				const QJsonObject o = doc.object();
				if (o.contains(QStringLiteral("mode")) || o.contains(QStringLiteral("progress"))) {
					success = true;
					noteXtoolWifiResponseEvidence();
				}
			}
		}
		threadSafeDeleteLater(reply);
		xtoolWifiConnected_ = success;
		if (!success) {
			clearXtoolWifiResponseEvidence();
		}
		qInfo() << "[xTool WiFi] fallback probe:" << (success ? "CONNECTED" : "NOT CONNECTED");
		updateMachineManagerConnectionStatus();
		updateMachineStatus();
	});
}

void MainWindow::pollXtoolWifiProgress() {
	if (!xtoolWifiStatusLabel_) {
		return;
	}

	const QString host = xtoolWifiHost_.trimmed();
	const int port = std::clamp(xtoolWifiPort_, 1, 65535);

	if (host.isEmpty()) {
		xtoolWifiStatusLabel_->setVisible(false);
		if (xtoolWifiConnected_ || xtoolWifiHasResponseEvidence_) {
			xtoolWifiConnected_ = false;
			clearXtoolWifiResponseEvidence();
			updateMachineManagerConnectionStatus();
			updateMachineStatus();
		}
		return;
	}

	xtoolWifiStatusLabel_->setVisible(true);

	if (xtoolWifiStatusRequestInFlight_) {
		return;
	}

	xtoolWifiStatusRequestInFlight_ = true;

	const QUrl url(QStringLiteral("http://%1:%2/progress").arg(host).arg(port));
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	QNetworkReply *reply = xtoolWifiStatusNam_->get(req);

	QTimer *abortTimer = new QTimer(reply);
	abortTimer->setSingleShot(true);
	connect(abortTimer, &QTimer::timeout, reply, &QNetworkReply::abort);
	abortTimer->start(2000);

	connect(reply, &QNetworkReply::finished, this, [this, reply, host, port]() {
		const auto done = [&]() {
			threadSafeDeleteLater(reply);
			xtoolWifiStatusRequestInFlight_ = false;
		};

		if (!xtoolWifiStatusLabel_) {
			done();
			return;
		}

		if (reply->error() != QNetworkReply::NoError) {
			qWarning() << "xTool Wi-Fi polling error:" << reply->error() << reply->errorString();
			++xtoolWifiConsecutivePollFailures_;
			if (xtoolWifiConsecutivePollFailures_ >= 3 && xtoolWifiConnected_) {
				xtoolWifiConnected_ = false;
				clearXtoolWifiResponseEvidence();
				updateMachineManagerConnectionStatus();
				updateMachineStatus();
				statusBar()->showMessage(QStringLiteral("xTool Wi\u2011Fi connection lost."), 5000);
			}
			done();
			return;
		}

		// Successful response — reset failure counter
		xtoolWifiConsecutivePollFailures_ = 0;

		const QByteArray body = reply->readAll();
		QJsonParseError pe;
		const QJsonDocument doc = QJsonDocument::fromJson(body, &pe);

		if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
			++xtoolWifiConsecutivePollFailures_;
			if (xtoolWifiConsecutivePollFailures_ >= 3 && xtoolWifiConnected_) {
				xtoolWifiConnected_ = false;
				clearXtoolWifiResponseEvidence();
				updateMachineManagerConnectionStatus();
				updateMachineStatus();
			}
			done();
			return;
		}

		const QJsonObject o = doc.object();
		const bool validProgressPayload =
			o.contains(QStringLiteral("progress")) ||
			o.contains(QStringLiteral("mode")) ||
			o.contains(QStringLiteral("line")) ||
			o.contains(QStringLiteral("working"));
		if (!validProgressPayload) {
			++xtoolWifiConsecutivePollFailures_;
			if (xtoolWifiConsecutivePollFailures_ >= 3 && xtoolWifiConnected_) {
				xtoolWifiConnected_ = false;
				clearXtoolWifiResponseEvidence();
				updateMachineManagerConnectionStatus();
				updateMachineStatus();
			}
			done();
			return;
		}

		noteXtoolWifiResponseEvidence();
		if (!xtoolWifiConnected_) {
			xtoolWifiConnected_ = true;
			updateMachineManagerConnectionStatus();
			updateMachineStatus();
		}

		const double progress = o.value(QStringLiteral("progress")).toDouble(-1.0);
		const qint64 line = qint64(o.value(QStringLiteral("line")).toDouble(0.0));
		const qint64 working = qint64(o.value(QStringLiteral("working")).toDouble(0.0));

		if (progress >= 0.0) {
			const bool changed =
				(line != xtoolWifiLastProgressLine_) ||
				(working != xtoolWifiLastProgressWorking_) ||
				(qAbs(progress - xtoolWifiLastProgressValue_) >= 0.05);

			if (changed) {
				xtoolWifiLastProgressLine_ = line;
				xtoolWifiLastProgressWorking_ = working;
				xtoolWifiLastProgressValue_ = progress;
				xtoolWifiProgressLastChange_.restart();
				xtoolWifiStallDialogShown_ = false;
			} else {
				if (!xtoolWifiProgressLastChange_.isValid()) {
					xtoolWifiProgressLastChange_.restart();
				} else if (xtoolWifiProgressLastChange_.elapsed() > 6000 && !xtoolWifiStallProbeInFlight_ && xtoolWifiStatusNam_) {
					// During active SD-card playback, do NOT send commands to /cmd.
					// Some xTool firmwares restart the file when /cmd is hit.
					// Only probe via /cmd when no job is playing.
					if (xtoolWifiJobActive_) {
						// Just reset the timer — rely on /progress changes only.
						xtoolWifiProgressLastChange_.restart();
					} else {
					xtoolWifiStallProbeInFlight_ = true;

					const QUrl cmdUrl(QStringLiteral("http://%1:%2/cmd").arg(host).arg(port));
					QNetworkRequest sreq(cmdUrl);
					sreq.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
					sreq.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/plain"));
					QNetworkReply *sreply = xtoolWifiStatusNam_->post(sreq, QByteArray("?\n"));

					QTimer *abortTimer2 = new QTimer(sreply);
					abortTimer2->setSingleShot(true);
					connect(abortTimer2, &QTimer::timeout, sreply, &QNetworkReply::abort);
					abortTimer2->start(2000);

					connect(sreply, &QNetworkReply::finished, this, [this, sreply]() {
						threadSafeDeleteLater(sreply);
						xtoolWifiStallProbeInFlight_ = false;

						if (!xtoolWifiStatusLabel_) {
							return;
						}

						if (sreply->error() != QNetworkReply::NoError) {
							qWarning() << "xTool Wi-Fi polling error:" << sreply->error() << sreply->errorString();
							const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

							if (!dirPath.isEmpty()) {
								QDir dir(dirPath);
								if (!dir.exists()) dir.mkpath(QStringLiteral("."));
								QFile f(dir.filePath(QStringLiteral("xtool_wifi.log")));

								if (f.open(QIODevice::Append | QIODevice::Text)) {
									const QString stamp = QDateTime::currentDateTime().toString(Qt::ISODate);
									f.write(QStringLiteral("[%1] Poll error: %2\n").arg(stamp, sreply->errorString()).toUtf8());
								}
							}
							return;
						}

						const QString status = QString::fromUtf8(sreply->readAll()).trimmed();

						if (status.isEmpty()) {
							xtoolWifiProgressLastChange_.restart();
							return;
						}

						const QString u = status.toUpper();

						if ((u.contains("ALARM") || u.contains("HOLD") || u.contains("DOOR") || u.contains("LIMIT") || u.startsWith("ERROR")) && !xtoolWifiStallDialogShown_) {
							xtoolWifiStallDialogShown_ = true;
							QMessageBox::warning(
								this,
								"xTool Wi‑Fi",
								QStringLiteral("xTool appears stalled. Controller status:\n%1\n\nCommon cause: the job commands a move outside the machine work area (soft limit).\nTry moving the artwork near (0,0) or reducing the workspace size in Machine Settings.").arg(status));
						}

						xtoolWifiProgressLastChange_.restart();
					});
				}
				}
			}
		} else {
			xtoolWifiLastProgressLine_ = -1;
			xtoolWifiLastProgressWorking_ = -1;
			xtoolWifiLastProgressValue_ = -1.0;
			xtoolWifiProgressLastChange_.invalidate();
			xtoolWifiStallDialogShown_ = false;
			xtoolWifiJobActive_ = false;
		}

		done();
	});
}

void MainWindow::pollXtoolWifiPosition() {
	if (!xtoolWifiStatusLabel_) {
		return;
	}

	// Don't send commands to /cmd while an SD-card job is playing.
	// Some xTool firmwares restart the file when /cmd is hit during playback.
	if (xtoolWifiJobActive_) {
		return;
	}

	const QString host = xtoolWifiHost_.trimmed();
	const int port = std::clamp(xtoolWifiPort_, 1, 65535);

	if (host.isEmpty()) {
		return;
	}

	if (xtoolWifiPositionRequestInFlight_) {
		return;
	}

	xtoolWifiPositionRequestInFlight_ = true;

	const QUrl cmdUrl(QStringLiteral("http://%1:%2/cmd").arg(host).arg(port));
	QNetworkRequest req(cmdUrl);
	req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
	req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/plain"));
	QNetworkReply *reply = xtoolWifiStatusNam_->post(req, QByteArray("?\n"));

	QTimer *abortTimer = new QTimer(reply);
	abortTimer->setSingleShot(true);
	connect(abortTimer, &QTimer::timeout, reply, &QNetworkReply::abort);
	abortTimer->start(2000);

	connect(reply, &QNetworkReply::finished, this, [this, reply]() {
		const auto done = [&]() {
			threadSafeDeleteLater(reply);
			xtoolWifiPositionRequestInFlight_ = false;
		};

		if (!xtoolWifiStatusLabel_) {
			done();
			return;
		}

		if (reply->error() != QNetworkReply::NoError) {
			qWarning() << "xTool Wi-Fi position poll error:" << reply->error() << reply->errorString();
			done();
			return;
		}

		const QString status = QString::fromUtf8(reply->readAll()).trimmed();

		if (status.isEmpty()) {
			done();
			return;
		}

		// Parse GRBL-compatible status report like: <Idle|MPos:0.000,0.000,0.000|...>
		const QString s = status.trimmed();

		if (!s.startsWith('<') || !s.endsWith('>')) {
			done();
			return;
		}

		const QString content = s.mid(1, s.length() - 2);
		const QStringList parts = content.split('|');

		if (parts.isEmpty()) {
			done();
			return;
		}

		// Look for MPos: or WPos: in the status report
		for (const QString &part : parts) {
			int posIdx = -1;
			if (part.startsWith(QStringLiteral("MPos:"))) {
				posIdx = 5;
			} else if (part.startsWith(QStringLiteral("WPos:"))) {
				posIdx = 5;
			}

			if (posIdx >= 0) {
				const QString posStr = part.mid(posIdx);
				const QStringList coords = posStr.split(',');

				if (coords.size() >= 2) {
					bool okX, okY, okZ = true;
					const double x = coords[0].toDouble(&okX);
					const double y = coords[1].toDouble(&okY);
					const double z = coords.size() > 2 ? coords[2].toDouble(&okZ) : 0.0;

					if (okX && okY && okZ) {
						const bool positionChanged = (x != xtoolWifiLastPosX_ || y != xtoolWifiLastPosY_ || z != xtoolWifiLastPosZ_);

						if (positionChanged) {
							xtoolWifiLastPosX_ = x;
							xtoolWifiLastPosY_ = y;
							xtoolWifiLastPosZ_ = z;

							// Update G-code preview position if active
							if (currentGcodePreviewView_) {
								currentGcodePreviewView_->setCurrentPosition(x, y);
							}

							// Update status bar
							statusBar()->showMessage(
								QStringLiteral("xTool Wi-Fi | X: %1 mm  Y: %2 mm  Z: %3 mm")
									.arg(x, 0, 'f', 2).arg(y, 0, 'f', 2).arg(z, 0, 'f', 2), 0);
						}
					}
				}

				break;
			}
		}

		done();
	});
}

void MainWindow::frameXtoolWifi() {
	// Prefer pre-computed G-code bounds (already in correct mm coordinates)
	if (runJobLastHasBounds_ && runJobLastBounds_.isValid() && !runJobLastBounds_.isEmpty()) {
		frameXtoolWifiBounds(runJobLastBounds_);
		return;
	}

	// Fallback: compute bounds from SVG geometry and convert to mm
	auto boundsFromSvg = [&](bool onlyOutputEnabled, bool *anyOut) -> QRectF {
		QRectF b;
		bool any = false;

		if (structuredDoc_.has_value()) {
			for (const auto &shape : structuredDoc_->shapes) {
				if (onlyOutputEnabled && !shape.outputEnabled) continue;

				const QPainterPath p = shapeToScenePath(shape);
				const QRectF r = p.boundingRect();

				if (!r.isValid()) continue;

				b = any ? b.united(r) : r;
				any = true;
			}
		}

		if (anyOut) *anyOut = any;
		return b;
	};

	bool anySvgOut = false;
	bool anySvgAll = false;
	const QRectF bSvgOut = boundsFromSvg(true, &anySvgOut);
	const QRectF bSvgAll = boundsFromSvg(false, &anySvgAll);

	QRectF svgBounds;
	if (anySvgOut) {
		svgBounds = bSvgOut;
	} else {
		svgBounds = bSvgAll;
	}

	if (!(anySvgOut || anySvgAll) || !svgBounds.isValid() || svgBounds.isEmpty()) {
		QMessageBox::information(this, "Frame", "Could not compute bounds to frame.\nTry clicking Update in the Run Job dock first.");
		return;
	}

	// Convert SVG scene coordinates to machine mm coordinates
	// (same transform as gcode_export.cpp svgToMachine)
	const double mmPerUnit = lastGcodeSettings_.mmPerSvgUnit;
	if (!std::isfinite(mmPerUnit) || mmPerUnit <= 1e-12) {
		QMessageBox::information(this, "Frame", "Invalid unit scale. Check G-code settings.");
		return;
	}

	double minXmm = svgBounds.left() * mmPerUnit;
	double minYmm = svgBounds.top() * mmPerUnit;
	double maxXmm = svgBounds.right() * mmPerUnit;
	double maxYmm = svgBounds.bottom() * mmPerUnit;

	// Apply Y-axis inversion if enabled (mirror around canvas height)
	if (lastGcodeSettings_.invertY) {
		const double canvasH = lastGcodeSettings_.canvasHeightMm;
		if (canvasH > 0.0) {
			const double newMinY = canvasH - maxYmm;
			const double newMaxY = canvasH - minYmm;
			minYmm = newMinY;
			maxYmm = newMaxY;
		}
	}

	// For CurrentPosition mode, apply the same jobOrigin offset as the G-code
	// generator (gcode_export.cpp). This shifts coordinates so the job origin
	// point is at (0,0), matching what G92 X0 Y0 establishes.
	if (lastGcodeSettings_.startFrom == laserapp::StartFrom::CurrentPosition) {
		const double cx = (minXmm + maxXmm) / 2.0;
		const double cy = (minYmm + maxYmm) / 2.0;
		double ox = minXmm, oy = minYmm; // default: TopLeft, invertY=false
		if (lastGcodeSettings_.invertY) {
			switch (lastGcodeSettings_.jobOrigin) {
				case laserapp::JobOrigin::TopLeft:     ox = minXmm; oy = maxYmm; break;
				case laserapp::JobOrigin::Top:         ox = cx;     oy = maxYmm; break;
				case laserapp::JobOrigin::TopRight:    ox = maxXmm; oy = maxYmm; break;
				case laserapp::JobOrigin::Left:        ox = minXmm; oy = cy;     break;
				case laserapp::JobOrigin::Center:      ox = cx;     oy = cy;     break;
				case laserapp::JobOrigin::Right:       ox = maxXmm; oy = cy;     break;
				case laserapp::JobOrigin::BottomLeft:  ox = minXmm; oy = minYmm; break;
				case laserapp::JobOrigin::Bottom:      ox = cx;     oy = minYmm; break;
				case laserapp::JobOrigin::BottomRight: ox = maxXmm; oy = minYmm; break;
				default: break;
			}
		} else {
			switch (lastGcodeSettings_.jobOrigin) {
				case laserapp::JobOrigin::TopLeft:     ox = minXmm; oy = minYmm; break;
				case laserapp::JobOrigin::Top:         ox = cx;     oy = minYmm; break;
				case laserapp::JobOrigin::TopRight:    ox = maxXmm; oy = minYmm; break;
				case laserapp::JobOrigin::Left:        ox = minXmm; oy = cy;     break;
				case laserapp::JobOrigin::Center:      ox = cx;     oy = cy;     break;
				case laserapp::JobOrigin::Right:       ox = maxXmm; oy = cy;     break;
				case laserapp::JobOrigin::BottomLeft:  ox = minXmm; oy = maxYmm; break;
				case laserapp::JobOrigin::Bottom:      ox = cx;     oy = maxYmm; break;
				case laserapp::JobOrigin::BottomRight: ox = maxXmm; oy = maxYmm; break;
				default: break;
			}
		}
		minXmm -= ox;
		maxXmm -= ox;
		minYmm -= oy;
		maxYmm -= oy;
	}

	const QRectF mmBounds(QPointF(minXmm, minYmm), QPointF(maxXmm, maxYmm));
	frameXtoolWifiBounds(mmBounds);
}

bool MainWindow::frameXtoolWifiBounds(const QRectF &bounds) {
	if (!bounds.isValid() || bounds.isEmpty()) {
		QMessageBox::information(this, "Frame", "Invalid bounds to frame.");
		return false;
	}

	const double minX = bounds.left();
	const double maxX = bounds.right();
	const double minY = bounds.top();
	const double maxY = bounds.bottom();
	const double w = bounds.width();
	const double h = bounds.height();

	const bool startFromCurrent = (lastGcodeSettings_.startFrom == laserapp::StartFrom::CurrentPosition);
	// CurrentPosition mode uses G90+G92 (absolute with shifted origin).
	// Force absolute mode to match the G-code generator behavior.
	const bool useAbsoluteCoords = lastGcodeSettings_.useAbsolute || startFromCurrent;
	const bool useFrameLaser = frameLaserOn_ && frameLaserPercent_ > 0;

	const QString host = xtoolWifiHost_.trimmed();
	const int port = std::clamp(xtoolWifiPort_, 1, 65535);
	if (host.isEmpty()) {
		QMessageBox::critical(this, "xTool Wi‑Fi", "Missing host. Set it in Machine Settings → xTool Wi‑Fi.");
		return false;
	}
	const QUrl base(QStringLiteral("http://%1:%2").arg(host).arg(port));

	auto httpPostPlain = [&](const QUrl &url, const QByteArray &payload, int timeoutMs, QString *errOut) -> QByteArray {
		return network_helpers::httpPostPlain(url, payload, timeoutMs, errOut);
	};

	auto sendCmd = [&](const QString &cmd, int timeoutMs, QString *errOut) -> bool {
		const QByteArray payload = (cmd + QStringLiteral("\n")).toUtf8();
		const QByteArray r = httpPostPlain(base.resolved(QUrl(QStringLiteral("/cmd"))), payload, timeoutMs, errOut);
		return !r.isEmpty() || (errOut && errOut->isEmpty());
	};

	QApplication::setOverrideCursor(Qt::WaitCursor);
	statusBar()->showMessage(QStringLiteral("Framing over xTool Wi‑Fi…"));
	QString err;
	const double feed = 3000.0;
	auto fmt = [](double v) { return QString::number(v, 'f', 3); };
	const QString fStr = QString::number(feed, 'f', 0);

	// Only auto-home in AbsoluteCoords mode. CurrentPosition mode means
	// "start from wherever the laser head is now" — homing would move it.
	const bool doAutoHome = !startFromCurrent && useAbsoluteCoords && xtoolWifiAutoHomeInAbsolute_;
	QStringList cmds;
	cmds << QStringLiteral("M5");
	if (doAutoHome) {
		cmds << QStringLiteral("$H");
	}
	cmds << QStringLiteral("$X");
	cmds << QStringLiteral("M17");
	if (startFromCurrent) {
		// Match the G-code generator: set current position as work origin (G92 X0 Y0).
		// The pre-computed bounds are already offset so the job origin is at (0,0),
		// so framing coordinates are relative to the current laser head position.
		cmds << QStringLiteral("G21");
		cmds << QStringLiteral("G90");
		cmds << QStringLiteral("G92 X0 Y0");
	} else if (useAbsoluteCoords && doAutoHome && xtoolWifiG92RemapAfterHome_) {
		cmds << QStringLiteral("G21");
		cmds << QStringLiteral("G90");
		cmds << QStringLiteral("G92 X%1 Y%2")
					.arg(QString::number(lastGcodeSettings_.canvasWidthMm, 'f', 3),
						 QString::number(lastGcodeSettings_.canvasHeightMm, 'f', 3));
	}
	cmds << (useAbsoluteCoords ? QStringLiteral("G90") : QStringLiteral("G91"));
	cmds << QStringLiteral("G21");

	// In CurrentPosition mode the user's position is (0,0) in G92 space.
	// Pick the frame starting corner closest to (0,0) so the head doesn't
	// travel across the entire workpiece before starting the frame.
	// The four rectangle corners in CW order are:
	//   c0 = (minX,minY)  c1 = (maxX,minY)  c2 = (maxX,maxY)  c3 = (minX,maxY)
	struct Pt { double x; double y; };
	Pt corners[4] = {
		{minX, minY}, {maxX, minY}, {maxX, maxY}, {minX, maxY}
	};
	int startIdx = 0;
	if (startFromCurrent && useAbsoluteCoords) {
		double bestDist = 1e18;
		for (int i = 0; i < 4; ++i) {
			const double d = corners[i].x * corners[i].x + corners[i].y * corners[i].y;
			if (d < bestDist) { bestDist = d; startIdx = i; }
		}
	}

	if (useAbsoluteCoords) {
		// Rapid to starting corner
		cmds << QStringLiteral("G0 X%1 Y%2").arg(fmt(corners[startIdx].x), fmt(corners[startIdx].y));
	} else {
		cmds << QStringLiteral("G0 X0 Y0");
	}
	cmds << (useFrameLaser
			? QStringLiteral("M3 S%1").arg(std::max(1, int(std::lround(double(std::max(0, lastGcodeSettings_.powerS)) * (double(frameLaserPercent_) / 100.0)))))
			: QStringLiteral("M5"));
	cmds << QStringLiteral("G1 F%1").arg(fStr);
	if (useAbsoluteCoords) {
		// Trace rectangle starting from startIdx corner (CW)
		for (int step = 1; step <= 4; ++step) {
			const int idx = (startIdx + step) % 4;
			cmds << QStringLiteral("G1 X%1 Y%2").arg(fmt(corners[idx].x), fmt(corners[idx].y));
		}
	} else {
		cmds << QStringLiteral("G1 X%1 Y0").arg(fmt(w));
		cmds << QStringLiteral("G1 X0 Y%1").arg(fmt(h));
		cmds << QStringLiteral("G1 X-%1 Y0").arg(fmt(w));
		cmds << QStringLiteral("G1 X0 Y-%1").arg(fmt(h));
	}
	cmds << QStringLiteral("M5");
	// In CurrentPosition mode, return the head to the user's original position
	// (the work origin, 0,0 in G92 space) before clearing the offset. Without
	// this, the head stays at the last frame corner and a subsequent frame or
	// job would re-issue G92 X0 Y0 from the wrong position, compounding the
	// offset each time.
	if (startFromCurrent) {
		cmds << QStringLiteral("G0 X0 Y0");
		cmds << QStringLiteral("G92.1");
	}
	for (const auto &c : cmds) {
		err.clear();
		const int timeoutMs = (c == QStringLiteral("$H")) ? 60000 : 8000;
		if (!sendCmd(c, timeoutMs, &err)) {
			QApplication::restoreOverrideCursor();
			QMessageBox::critical(this, "Frame (xTool Wi‑Fi)", QStringLiteral("Command failed: %1\n\nError: %2").arg(c, err));
			return false;
		}
	}
	QApplication::restoreOverrideCursor();
	statusBar()->showMessage(QStringLiteral("Frame command sent over Wi‑Fi."), 5000);
	return true;
}

void MainWindow::sendGcodeToXtoolWifi(const QString &gcode, const QString &warnings) {
	QProgressDialog uploadDlg(QStringLiteral("Preparing xTool Wi-Fi job..."), QString(), 0, 0, this);
	uploadDlg.setWindowModality(Qt::ApplicationModal);
	uploadDlg.setCancelButton(nullptr);
	uploadDlg.setMinimumDuration(0);
	uploadDlg.show();
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

	if (gcode.trimmed().isEmpty()) {
		uploadDlg.close();
		QMessageBox::information(this, "xTool Wi‑Fi", warnings.trimmed().isEmpty() ? QStringLiteral("No G-code to send.") : warnings.trimmed());
		return;
	}

	const QString host = xtoolWifiHost_.trimmed();
	const int port = std::clamp(xtoolWifiPort_, 1, 65535);

	if (host.isEmpty()) {
		uploadDlg.close();
		QMessageBox::critical(this, "xTool Wi‑Fi", "Missing host. Set it in Machine Settings → xTool Wi‑Fi.");
		return;
	}

	const QUrl base(QStringLiteral("http://%1:%2").arg(host).arg(port));

	auto logWifi = [&](const QString &msg) {
		const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
		if (dirPath.isEmpty()) return;

		QDir dir(dirPath);
		if (!dir.exists()) dir.mkpath(QStringLiteral("."));

		QFile f(dir.filePath(QStringLiteral("xtool_wifi.log")));
		if (!f.open(QIODevice::Append | QIODevice::Text)) return;

		const QString stamp = QDateTime::currentDateTime().toString(Qt::ISODate);
		f.write(QStringLiteral("[%1] %2\n").arg(stamp, msg).toUtf8());
	};

	logWifi(QStringLiteral("Send start host=%1 port=%2 len=%3").arg(host).arg(port).arg(gcode.size()));

	static const QRegularExpression reG90Wifi(QStringLiteral("(?:^|\\s)G90(?:\\s|$)"), QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression reG92Wifi(QStringLiteral("G92\\s*[XY]"), QRegularExpression::CaseInsensitiveOption);
	const bool gcodeHasAbsolute = reG90Wifi.match(gcode).hasMatch();
	const bool gcodeUsesG92WorkOrigin = gcode.contains(reG92Wifi);

	auto httpGet = [&](const QUrl &url, int timeoutMs, QString *errOut) -> QByteArray {
		return network_helpers::httpGet(url, timeoutMs, errOut);
	};

	auto httpPostPlain = [&](const QUrl &url, const QByteArray &payload, int timeoutMs, QString *errOut) -> QByteArray {
		return network_helpers::httpPostPlain(url, payload, timeoutMs, errOut);
	};

	auto sendCmd = [&](const QString &cmd, int timeoutMs, QString *errOut) -> bool {
		const QByteArray payload = (cmd + QStringLiteral("\n")).toUtf8();
		const QByteArray r = httpPostPlain(base.resolved(QUrl(QStringLiteral("/cmd"))), payload, timeoutMs, errOut);
		return !r.isEmpty() || (errOut && errOut->isEmpty());
	};

	auto sendCmdWithReply = [&](const QString &cmd, int timeoutMs, QString *errOut, QString *replyOut) -> bool {
		const QByteArray payload = (cmd + QStringLiteral("\n")).toUtf8();
		const QByteArray r = httpPostPlain(base.resolved(QUrl(QStringLiteral("/cmd"))), payload, timeoutMs, errOut);
		if (replyOut) {
			*replyOut = QString::fromUtf8(r).trimmed();
		}
		return !r.isEmpty() || (errOut && errOut->isEmpty());
	};

	qint64 lastWifiRecoveryMs = 0;
	auto attemptWifiRecovery = [&]() {
		const qint64 now = QDateTime::currentMSecsSinceEpoch();
		if (now - lastWifiRecoveryMs < 3000) return;
		lastWifiRecoveryMs = now;

		QString err;
		QString reply;
		(void)sendCmdWithReply(QStringLiteral("$X"), 8000, &err, &reply);
		err.clear(); reply.clear();
		(void)sendCmdWithReply(QStringLiteral("M17"), 8000, &err, &reply);
		err.clear(); reply.clear();
		(void)sendCmdWithReply(QStringLiteral("~"), 2000, &err, &reply);
	};

	auto checkReplyForStopReason = [&](const QString &cmd, const QString &reply) -> bool {
		if (reply.trimmed().isEmpty()) {
			return true;
		}

		const QString u = reply.toUpper();
		// Only show critical alarms (fire), silently handle bounds/limit alarms
		if (u.contains("FIRE") || u.contains("EMERGENCY")) {
			attemptWifiRecovery();
			QMessageBox::critical(
				this,
				"xTool Wi‑Fi",
				QStringLiteral("EMERGENCY: %1\n\nImmediate action required!").arg(reply));
		} else if (u.contains("ALARM") || u.startsWith("ERROR") || u.contains("DOOR") || u.contains("HOLD") || u.contains("LIMIT")) {
			// C3 fix: require explicit user confirmation before recovering from
			// safety alarms — auto-recovery could bypass hardware interlocks
			auto result = QMessageBox::warning(
				this,
				QStringLiteral("xTool Wi\u2011Fi"),
				QStringLiteral("Controller reported: %1\n\nAttempt recovery? (sends unlock + resume)").arg(reply),
				QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
			if (result == QMessageBox::Yes) {
				attemptWifiRecovery();
			}
			return false;
		}

		return true;
	};

	auto sanitizeGcodeLines = [&](const QString &src) -> QVector<QString> {
		QVector<QString> out;
		const QStringList rawLines = src.split(QChar('\n'));
		out.reserve(rawLines.size());

		for (QString line : rawLines) {
			line = line.trimmed();
			if (line.isEmpty()) continue;

			// Strip ';' comments.
			const int semi = line.indexOf(QChar(';'));
			if (semi == 0) continue;
			if (semi > 0) {
				line = line.left(semi).trimmed();
			}

			if (line.isEmpty()) continue;
			out.push_back(line);
		}

		return out;
	};

	auto streamGcodeOverCmd = [&](const QString &gcodeText, bool doAutoHome, QString *errOut) -> bool {
		if (errOut) errOut->clear();

		const QVector<QString> lines = sanitizeGcodeLines(gcodeText);

		if (lines.isEmpty()) {
			if (errOut) *errOut = QStringLiteral("No streamable G-code lines.");
			return false;
		}

		logWifi(QStringLiteral("Stream start lines=%1 autoHome=%2").arg(lines.size()).arg(doAutoHome ? 1 : 0));

		auto postCmdPayload = [&](const QByteArray &payload, int timeoutMs, QString *detailOut) -> bool {
			if (detailOut) detailOut->clear();

			QNetworkAccessManager nam;
			const QUrl cmdUrl = base.resolved(QUrl(QStringLiteral("/cmd")));
			QNetworkRequest req(cmdUrl);
			req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
			req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("text/plain"));
			QNetworkReply *reply = nam.post(req, payload);

			QEventLoop loop;
			QTimer timer;
			timer.setSingleShot(true);
			QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
			QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
			timer.start(timeoutMs);
			loop.exec();

			const QByteArray body = reply->readAll();
			const auto netErr = reply->error();
			const QString netErrStr = reply->errorString();
			const QVariant scv = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
			const int statusCode = scv.isValid() ? scv.toInt() : 0;
			threadSafeDeleteLater(reply);

			// Some xTool firmwares close the connection even when the command is accepted.
			// Treat "remote host closed" with a 2xx status as success.
			const bool httpOk = (statusCode >= 200 && statusCode < 300);

			if (netErr == QNetworkReply::NoError) {
				return true;
			}

			if (httpOk) {
				return true;
			}

			if (detailOut) {
				QString d = QStringLiteral("Network error: %1").arg(netErrStr);
				if (statusCode > 0) d += QStringLiteral(" (HTTP %1)").arg(statusCode);
				if (!body.trimmed().isEmpty()) d += QStringLiteral("\nReply: %1").arg(QString::fromUtf8(body).trimmed());
				*detailOut = d;
			}

			logWifi(QStringLiteral("/cmd failed: %1").arg(netErrStr));
			if (statusCode > 0) logWifi(QStringLiteral("HTTP %1").arg(statusCode));
			if (!body.trimmed().isEmpty()) logWifi(QStringLiteral("Reply: %1").arg(QString::fromUtf8(body).trimmed()));

			return false;
		};

		statusBar()->showMessage(QStringLiteral("Preparing xTool Wi‑Fi stream…"));
		QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

		QString err;
		QString reply;

		if (doAutoHome) {
			statusBar()->showMessage(QStringLiteral("Homing (xTool Wi‑Fi)…"));
			if (!sendCmdWithReply(QStringLiteral("$H"), 60000, &err, &reply) || !checkReplyForStopReason(QStringLiteral("$H"), reply)) {
				if (errOut) *errOut = err.isEmpty() ? QStringLiteral("Home failed.") : err;
				return false;
			}
		}

		// Always unlock, whether or not we homed (required even in relative mode).
		{
			reply.clear(); err.clear(); (void)sendCmdWithReply(QStringLiteral("$X"), 8000, &err, &reply);
			reply.clear(); err.clear(); (void)sendCmdWithReply(QStringLiteral("M17"), 8000, &err, &reply);
			(void)sendCmdWithReply(QStringLiteral("~"), 2000, &err, &reply);
		}

		// Optional coordinate remap for max-corner homing.
		if (doAutoHome && xtoolWifiG92RemapAfterHome_) {
			reply.clear();
			err.clear();
			(void)sendCmdWithReply(QStringLiteral("G21"), 8000, &err, &reply);

			if (!checkReplyForStopReason(QStringLiteral("G21"), reply)) {
				if (errOut) *errOut = QStringLiteral("Controller stopped after G21.");
				return false;
			}

			reply.clear();
			err.clear();
			(void)sendCmdWithReply(QStringLiteral("G90"), 8000, &err, &reply);

			if (!checkReplyForStopReason(QStringLiteral("G90"), reply)) {
				if (errOut) *errOut = QStringLiteral("Controller stopped after G90.");
				return false;
			}

			reply.clear();
			err.clear();
			const QString g92 = QStringLiteral("G92 X%1 Y%2")
									.arg(QString::number(lastGcodeSettings_.canvasWidthMm, 'f', 3),
										 QString::number(lastGcodeSettings_.canvasHeightMm, 'f', 3));

			(void)sendCmdWithReply(g92, 8000, &err, &reply);

			if (!checkReplyForStopReason(g92, reply)) {
				if (errOut) *errOut = QStringLiteral("Controller stopped after G92 remap.");
				return false;
			}
		}

		statusBar()->showMessage(QStringLiteral("Streaming G-code over xTool Wi‑Fi…"));
		static constexpr int kBatchMaxPayloadBytes = 1800;
		int sent = 0;
		bool batchOk = true;

		for (int i = 0; i < lines.size(); ) {
			QByteArray payload;
			payload.reserve(kBatchMaxPayloadBytes + 64);
			const int batchStart = i;

			while (i < lines.size()) {
				const QByteArray one = (lines[i] + QStringLiteral("\n")).toUtf8();
				if (!payload.isEmpty() && payload.size() + one.size() > kBatchMaxPayloadBytes) break;
				payload += one;
				++i;
			}

			QString detail;
			if (!postCmdPayload(payload, 12000, &detail)) {
				logWifi(QStringLiteral("Batch send failed at line %1: %2").arg(batchStart + 1).arg(detail));
				// Some devices reject multi-line payloads. Fall back to line-by-line.
				batchOk = false;
				i = batchStart;
				break;
			}

			sent = i;
			if (sent == lines.size() || (sent % 200) == 0) {
				statusBar()->showMessage(QStringLiteral("Streaming G-code over xTool Wi‑Fi… %1/%2").arg(sent).arg(lines.size()));
				QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
			}
		}

		if (!batchOk) {
			// Per-line fallback (most compatible).
			for (int i = sent; i < lines.size(); ++i) {
				const QByteArray one = (lines[i] + QStringLiteral("\n")).toUtf8();
				QString detail;

				// H10 fix: retry up to 3 times on transient WiFi failures
				bool lineOk = false;
				for (int retry = 0; retry < 3 && !lineOk; ++retry) {
					if (retry > 0) {
						logWifi(QStringLiteral("Retry %1 for line %2").arg(retry).arg(i + 1));
						QThread::msleep(500);
					}
					lineOk = postCmdPayload(one, 12000, &detail);
				}

				if (!lineOk) {
					logWifi(QStringLiteral("Line send failed at %1 after retries: %2").arg(i + 1).arg(detail));
					if (errOut) {
						*errOut = QStringLiteral("Failed sending line %1/%2: %3\n\nLine: %4")
									.arg(i + 1)
									.arg(lines.size())
									.arg(detail.isEmpty() ? QStringLiteral("Unknown error") : detail)
									.arg(lines[i]);
					}
					return false;
				}

				sent = i + 1;
				if ((sent % 200) == 0 || sent == lines.size()) {
					statusBar()->showMessage(QStringLiteral("Streaming G-code over xTool Wi‑Fi… %1/%2").arg(sent).arg(lines.size()));
					QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
				}
			}
		}

		// Best-effort resume once more.
		err.clear();
		reply.clear();
		(void)sendCmdWithReply(QStringLiteral("~"), 2000, &err, &reply);
		logWifi(QStringLiteral("Stream finished ok"));
		return true;
	};

	auto httpUploadGcode = [&](const QUrl &url, const QByteArray &gcodeUtf8, int timeoutMs, QString *errOut) -> QByteArray {
		QNetworkAccessManager nam;
		QNetworkRequest req(url);
		req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("AxisGlam/1.0"));
		QHttpMultiPart *multi = new QHttpMultiPart(QHttpMultiPart::FormDataType);
		QHttpPart part;
		part.setHeader(QNetworkRequest::ContentDispositionHeader, QVariant(QStringLiteral("form-data; name=\"file\"; filename=\"tmp.gcode\"")));
		part.setHeader(QNetworkRequest::ContentTypeHeader, QVariant(QStringLiteral("text/plain")));
		part.setBody(gcodeUtf8);
		multi->append(part);

		QNetworkReply *reply = nam.post(req, multi);
		multi->setParent(reply);

		QEventLoop loop;
		QTimer timer;
		timer.setSingleShot(true);
		QObject::connect(&timer, &QTimer::timeout, reply, &QNetworkReply::abort);
		QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
		timer.start(timeoutMs);
		loop.exec();

		QByteArray body;
		if (reply->error() != QNetworkReply::NoError) {
			if (errOut) {
				*errOut = reply->errorString();
			}
			threadSafeDeleteLater(reply);
			return {};
		}

		body = reply->readAll();
		threadSafeDeleteLater(reply);
		return body;
	};

	// Upload-only: ensure laser is off before transfer (no auto-start).
	{
		QString err;
		QString reply;
		if (!sendCmdWithReply(QStringLiteral("M5"), 3000, &err, &reply)) {
			qWarning() << "[xTool WiFi] M5 (laser off) pre-upload command failed:" << err;
			// Non-fatal: log and continue — upload does not start motion.
		}
	}

	QApplication::setOverrideCursor(Qt::WaitCursor);
	statusBar()->showMessage(QStringLiteral("Uploading to xTool Wi‑Fi…"));
	uploadDlg.setLabelText(QStringLiteral("Uploading to xTool Wi-Fi...\nDo not press Start on the machine yet."));
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

	QString err;
	QUrl uploadUrl = base.resolved(QUrl(QStringLiteral("/cnc/data")));
	{
		QUrlQuery q;
		q.addQueryItem(QStringLiteral("filetype"), QStringLiteral("1"));
		uploadUrl.setQuery(q);
	}

	(void)httpUploadGcode(uploadUrl, gcode.toUtf8(), 60000, &err);

	if (!err.isEmpty()) {
		logWifi(QStringLiteral("Upload error: %1").arg(err));
	}

	// Some devices close the connection even when the upload succeeds; verify via /list.
	err.clear();
	uploadDlg.setLabelText(QStringLiteral("Verifying upload..."));
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

	const QByteArray listReply = httpGet(base.resolved(QUrl(QStringLiteral("/list"))), 8000, &err);
	QApplication::restoreOverrideCursor();

	if (listReply.isEmpty()) {
		uploadDlg.close();
		logWifi(QStringLiteral("List failed: %1").arg(err.isEmpty() ? QStringLiteral("Unknown error") : err));
		QMessageBox::critical(this, "xTool Wi‑Fi", QStringLiteral("List failed: %1").arg(err.isEmpty() ? QStringLiteral("Unknown error") : err));
		return;
	}

	bool hasTmp = false;
	{
		QJsonParseError pe;
		const QJsonDocument doc = QJsonDocument::fromJson(listReply, &pe);
		if (pe.error == QJsonParseError::NoError && doc.isObject()) {
			const QJsonObject o = doc.object();
			const QJsonArray a = o.value(QStringLiteral("name")).toArray();
			for (const auto &v : a) {
				if (v.toString() == QStringLiteral("/tmp.gcode")) {
					hasTmp = true;
					break;
				}
			}
		}
	}

	if (!hasTmp) {
		uploadDlg.close();
		QMessageBox::warning(this, "xTool Wi‑Fi", "Upload completed, but /tmp.gcode did not appear in /list.");
		return;
	}

	statusBar()->showMessage(QStringLiteral("Uploaded /tmp.gcode via Wi‑Fi."), 5000);
	uploadDlg.close();

	// Automatically start the uploaded file (M23/M24 method)
	const bool useStreaming = false;

	QProgressDialog startDlg(QStringLiteral("Starting uploaded job over Wi-Fi..."),
		QString(), 0, 0, this);
	startDlg.setWindowModality(Qt::ApplicationModal);
	startDlg.setCancelButton(nullptr);
	startDlg.setMinimumDuration(0);
	startDlg.show();
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

	QApplication::setOverrideCursor(Qt::WaitCursor);

	const bool doAutoHome = xtoolWifiAutoHomeInAbsolute_
		&& lastGcodeSettings_.startFrom == laserapp::StartFrom::AbsoluteCoords
		&& !gcodeUsesG92WorkOrigin
		&& (lastGcodeSettings_.useAbsolute || gcodeHasAbsolute);

	if (useStreaming) {
		err.clear();
		const bool ok = streamGcodeOverCmd(gcode, doAutoHome, &err);
		QApplication::restoreOverrideCursor();
		startDlg.close();

		if (!ok) {
			logWifi(QStringLiteral("Stream failed: %1").arg(err.isEmpty() ? QStringLiteral("Unknown error") : err));
			QMessageBox::critical(this, "xTool Wi‑Fi", QStringLiteral("Streaming failed: %1").arg(err.isEmpty() ? QStringLiteral("Unknown error") : err));

			// Offer fallback to start uploaded file (already uploaded above).
			QMessageBox fb(this);
			fb.setWindowTitle(QStringLiteral("xTool Wi‑Fi"));
			fb.setIcon(QMessageBox::Question);
			fb.setText(QStringLiteral("Streaming failed. Start the uploaded file instead?"));
			fb.addButton(QStringLiteral("Start Uploaded File"), QMessageBox::AcceptRole);
			fb.addButton(QMessageBox::Cancel);
			fb.exec();

			if (fb.result() != QMessageBox::Accepted) {
				return;
			}

			return;
		}

		statusBar()->showMessage(QStringLiteral("G-code streamed over Wi‑Fi."), 5000);
		return;
	}

	// Start uploaded file via M23/M24.
	if (doAutoHome) {
		err.clear();
		statusBar()->showMessage(QStringLiteral("Homing (xTool Wi‑Fi)…"));
		QString reply;

		if (!sendCmdWithReply(QStringLiteral("$H"), 60000, &err, &reply) || !checkReplyForStopReason(QStringLiteral("$H"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			QMessageBox::critical(this, "xTool Wi‑Fi", QStringLiteral("Home failed ($H): %1").arg(err));
			return;
		}
	}

	// Try to unlock/enable motion if the controller is in an alarm/disabled state.
	{
		QString reply;
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("$X"), 8000, &err, &reply);

		if (!checkReplyForStopReason(QStringLiteral("$X"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}

		err.clear();
		reply.clear();
		(void)sendCmdWithReply(QStringLiteral("M17"), 8000, &err, &reply);

		if (!checkReplyForStopReason(QStringLiteral("M17"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}
	}

	// Optional coordinate remap for machines that home at the max corner (top-right).
	if (doAutoHome && xtoolWifiG92RemapAfterHome_) {
		QString reply;
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("G21"), 8000, &err, &reply);

		if (!checkReplyForStopReason(QStringLiteral("G21"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}

		reply.clear();
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("G90"), 8000, &err, &reply);

		if (!checkReplyForStopReason(QStringLiteral("G90"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}

		reply.clear();
		err.clear();
		const QString g92 = QStringLiteral("G92 X%1 Y%2")
							.arg(QString::number(lastGcodeSettings_.canvasWidthMm, 'f', 3),
								 QString::number(lastGcodeSettings_.canvasHeightMm, 'f', 3));

		(void)sendCmdWithReply(g92, 8000, &err, &reply);

		if (!checkReplyForStopReason(g92, reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}
	}

	// For CurrentPosition mode, establish the work origin via /cmd BEFORE
	// starting file playback — matching what frameXtoolWifiBounds() does.
	// The SD-card file also contains G92 X0 Y0, but some xTool firmwares
	// appear to process G92 from file playback differently than via /cmd.
	// Sending it explicitly here guarantees the origin is correct.
	if (lastGcodeSettings_.startFrom == laserapp::StartFrom::CurrentPosition && !doAutoHome) {
		QString reply;
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("G21"), 8000, &err, &reply);
		if (!checkReplyForStopReason(QStringLiteral("G21"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}
		reply.clear();
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("G90"), 8000, &err, &reply);
		if (!checkReplyForStopReason(QStringLiteral("G90"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}
		reply.clear();
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("G92 X0 Y0"), 8000, &err, &reply);
		if (!checkReplyForStopReason(QStringLiteral("G92 X0 Y0"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			return;
		}
	}

	err.clear();
	{
		QString reply;
		if (!sendCmdWithReply(QStringLiteral("M23 tmp.gcode"), 8000, &err, &reply) || !checkReplyForStopReason(QStringLiteral("M23 tmp.gcode"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			QMessageBox::critical(this, "xTool Wi‑Fi", QStringLiteral("Start failed (M23): %1").arg(err));
			return;
		}
	}

	err.clear();
	{
		QString reply;
		if (!sendCmdWithReply(QStringLiteral("M24"), 8000, &err, &reply) || !checkReplyForStopReason(QStringLiteral("M24"), reply)) {
			QApplication::restoreOverrideCursor();
			startDlg.close();
			QMessageBox::critical(this, "xTool Wi‑Fi", QStringLiteral("Start failed (M24): %1").arg(err));
			return;
		}
	}

	// Mark the job as active BEFORE sending resume/status commands.
	// This suppresses /cmd polling (position + stall probe) while the
	// SD-card job is playing — some xTool firmwares restart the file
	// when /cmd is hit during playback.
	xtoolWifiJobActive_ = true;

	// GRBL real-time "cycle start" (resume).
	{
		QString reply;
		err.clear();
		(void)sendCmdWithReply(QStringLiteral("~"), 2000, &err, &reply);
	}

	// NOTE: We intentionally do NOT send a "?" status query here.
	// During SD-card playback, hitting /cmd can restart the file on
	// some xTool firmwares. Progress is monitored via /progress instead.

	// Give controller time to start processing the file before closing the dialog
	startDlg.setLabelText(QStringLiteral("Job starting...\nWait for laser to begin moving before pressing any buttons."));
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	// H9 fix: use non-blocking wait that processes events (allows emergency stop)
	{
		QEventLoop waitLoop;
		QTimer::singleShot(3000, &waitLoop, &QEventLoop::quit);
		waitLoop.exec();
	}
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

	QApplication::restoreOverrideCursor();
	startDlg.close();

	statusBar()->showMessage(QStringLiteral("Start command sent over Wi‑Fi."), 5000);
}

void MainWindow::sendToXtoolWifi() {
	REQUIRE_LICENSE()
	QProgressDialog prepDlg(QStringLiteral("Preparing Wi-Fi job..."), QString(), 0, 0, this);
	prepDlg.setWindowModality(Qt::ApplicationModal);
	prepDlg.setCancelButton(nullptr);
	prepDlg.setMinimumDuration(0);
	prepDlg.show();
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);

	QString warnings;
	const QString gcode = generateGcodeOrWarn(&warnings);
	prepDlg.setLabelText(QStringLiteral("Opening Wi-Fi options..."));
	QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
	prepDlg.close();
	sendGcodeToXtoolWifi(gcode, warnings);
}
