// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef GRBL_AUTO_DETECTOR_H
#define GRBL_AUTO_DETECTOR_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QByteArray>
#include <QList>
#include <QVector>
#include <QPair>
#include <functional>

#include "grbl_settings_parser.h"

class QComboBox;
class QCheckBox;
class QPushButton;
class QLabel;
class QTimer;
class QTcpSocket;

namespace laserapp {
class GrblController;
}

class GrblAutoDetector final : public QObject {
	Q_OBJECT

public:
	struct Ui {
		QComboBox *portCombo = nullptr;
		QComboBox *baudCombo = nullptr;
		QComboBox *firmwareCombo = nullptr;
		QCheckBox *assertDtrCheck = nullptr;
		QPushButton *autoButton = nullptr;
		QPushButton *stopButton = nullptr;
		QLabel *statusLabel = nullptr;
	};

	using ApplyFirmwareToControllerFn = std::function<void()>;

	GrblAutoDetector(laserapp::GrblController *controller, Ui ui, ApplyFirmwareToControllerFn applyFirmwareToController, QObject *parent = nullptr);

	bool isRunning() const;
	void start();
	void stop();

	/// Parsed GRBL $$ settings from the most recent successful detection.
	/// Empty if the device did not respond to $$ or detection failed.
	const laserapp::GrblParsedSettings &parsedSettings() const { return parsedSettings_; }

private:
	enum class LanStage {
		Resolving,
		Scanning,
	};

	struct ActiveLanAttempt {
		QString host;
		int port = 0;
		QTcpSocket *sock = nullptr;
		QTimer *timer = nullptr;
		QByteArray rx;
	};

	laserapp::GrblController *grbl_;
	Ui ui_;
	ApplyFirmwareToControllerFn applyFirmwareToController_;

	bool running_ = false;
	bool found_ = false;
	bool stopRequested_ = false;

	QByteArray rx_;
	QStringList serialPorts_;
	QList<int> serialBauds_;
	int serialPortIndex_ = 0;
	int serialBaudIndex_ = 0;

	LanStage lanStage_ = LanStage::Resolving;
	QStringList lanHosts_;
	int lanPortIndex_ = 0;
	QStringList lanResolveNames_;

	int lanResolveIndex_ = 0;
	int lanHostIndex_ = 0;
	QList<int> lanPorts_;
	QVector<QPair<QString,int>> lanPairs_;
	int lanPairIndex_ = 0;
	QVector<ActiveLanAttempt *> activeLan_;
	int lanConcurrency_ = 12;
	int lanConnectTimeoutMs_ = 180;
	int lanPostConnectProbeTimeoutMs_ = 450;
	int lanMaxPairs_ = 12000;

	QObject *attemptDevice_ = nullptr;
	QTimer *attemptTimer_ = nullptr;

	// Two-stage $$ settings probing
	laserapp::GrblParsedSettings parsedSettings_;
	QByteArray settingsRx_;
	bool settingsPhase_ = false;
	ActiveLanAttempt *settingsLanAttempt_ = nullptr;
	QString pendingFwKey_;
	QString pendingPortText_;
	int pendingBaud_ = 0;

	void setStatus(const QString &s);

	template <typename T>
	static void ensureComboHasValue(QComboBox *combo, const QString &text);

	void setUiEnabled();
	void cleanupAttempt();
	void finishSuccess(const QString &portText, const QString &fwKey, int baudOrZero);
	void finishNotFound();
	void updateLanProgressStatus();
	void buildLanPairs();
	void startLanParallelScan();
	void dropActiveAttempt(ActiveLanAttempt *a);
	void fillLanConcurrency();
	void startNextSerialAttempt();
	void startLanScan();
	void resolveNextLanName();
	void beginLanSubnetScan();
	void startNextLanAttempt();
};

#endif // GRBL_AUTO_DETECTOR_H
