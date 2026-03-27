// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// ============================================================================
// AxisGlam Launcher — lightweight splash screen process
// ============================================================================
// This binary links only against QtCore/QtGui/QtWidgets so it starts in
// milliseconds.  It shows the splash, launches the real AxisGlam binary,
// and waits for a ready signal before closing.

#include <QApplication>
#include <QSplashScreen>
#include <QPainter>
#include <QPixmap>
#include <QFont>
#include <QLinearGradient>
#include <QProcess>
#include <QTimer>
#include <QDir>
#include <QFile>
#include <QCoreApplication>
#include <QIcon>
#include <QStandardPaths>
#include <QElapsedTimer>

static QString readyFilePath()
{
	return QStandardPaths::writableLocation(QStandardPaths::TempLocation)
	       + QStringLiteral("/axisglam_splash_ready");
}

static QSplashScreen *createSplashScreen()
{
	const int w = 520, h = 320;
	QPixmap pm(w, h);
	pm.fill(QColor(24, 26, 32));

	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);

	// Background gradient
	QLinearGradient bg(0, 0, 0, h);
	bg.setColorAt(0.0, QColor(24, 26, 32));
	bg.setColorAt(1.0, QColor(14, 15, 20));
	p.setPen(Qt::NoPen);
	p.setBrush(bg);
	p.drawRect(0, 0, w, h);

	// Border
	p.setPen(QPen(QColor(0, 200, 220, 60), 1));
	p.setBrush(Qt::NoBrush);
	p.drawRect(1, 1, w - 2, h - 2);

	// Accent line
	p.setPen(Qt::NoPen);
	QLinearGradient accent(60, 0, w - 60, 0);
	accent.setColorAt(0.0, QColor(0, 200, 220, 0));
	accent.setColorAt(0.3, QColor(0, 200, 220, 180));
	accent.setColorAt(0.7, QColor(0, 200, 220, 180));
	accent.setColorAt(1.0, QColor(0, 200, 220, 0));
	p.setBrush(accent);
	p.drawRect(60, h / 2 + 18, w - 120, 2);

	// Icon from embedded resource
	{
		QIcon icon(QStringLiteral(":/AxisGlam/AxisGlam128x128.ico"));
		if (!icon.isNull()) {
			p.drawPixmap((w - 64) / 2, 40, icon.pixmap(64, 64));
		}
	}

	// Title
	QFont titleFont("Segoe UI", 28, QFont::Bold);
	titleFont.setLetterSpacing(QFont::AbsoluteSpacing, 2.0);
	p.setFont(titleFont);
	p.setPen(QColor(240, 242, 248));
	p.drawText(QRect(0, 110, w, 50), Qt::AlignCenter, "AxisGlam");

	// Subtitle
	QFont subFont("Segoe UI", 11);
	p.setFont(subFont);
	p.setPen(QColor(0, 200, 220, 200));
	p.drawText(QRect(0, 158, w, 24), Qt::AlignCenter, "Precision Manufacturing Software");

	// Version
	QFont verFont("Segoe UI", 9);
	p.setFont(verFont);
	p.setPen(QColor(140, 144, 160));
	p.drawText(QRect(0, h - 36, w, 20), Qt::AlignCenter,
	           QStringLiteral("v%1").arg(QCoreApplication::applicationVersion()));

	// Status
	p.setPen(QColor(100, 105, 120));
	QFont statusFont("Segoe UI", 9);
	p.setFont(statusFont);
	p.drawText(QRect(0, h - 56, w, 20), Qt::AlignCenter, "Loading...");

	p.end();

	auto *splash = new QSplashScreen(pm);
	splash->setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
	return splash;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	app.setApplicationName("AxisGlam");
	app.setOrganizationName("AxisGlam");
	app.setApplicationVersion("1.0.0");

	// Remove stale ready file from previous run
	QFile::remove(readyFilePath());

	// Show splash immediately
	QSplashScreen *splash = createSplashScreen();
	splash->show();
	splash->raise();
	splash->activateWindow();
	splash->repaint();
	app.processEvents(QEventLoop::ExcludeUserInputEvents);
	app.processEvents(QEventLoop::ExcludeUserInputEvents);

	// Launch the real AxisGlam binary (same directory, _app suffix)
	const QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
	const QString realBinary = appDir + QStringLiteral("/AxisGlam_app.exe");
#else
	const QString realBinary = appDir + QStringLiteral("/AxisGlam_app");
#endif

	// Forward all command-line arguments
	QStringList args;
	for (int i = 1; i < argc; ++i)
		args << QString::fromLocal8Bit(argv[i]);

	auto *proc = new QProcess(&app);
	proc->setProgram(realBinary);
	proc->setArguments(args);
	proc->setProcessChannelMode(QProcess::ForwardedChannels);

	// If the real app crashes or fails to start, close launcher
	QObject::connect(proc, &QProcess::errorOccurred, [&](QProcess::ProcessError) {
		app.quit();
	});
	QObject::connect(proc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished),
	                 [&](int, QProcess::ExitStatus) {
		app.quit();
	});

	proc->start();

	// Poll for the ready signal file (main app creates it when window is shown)
	QElapsedTimer elapsed;
	elapsed.start();

	auto *pollTimer = new QTimer(&app);
	pollTimer->setInterval(50); // check every 50ms
	QObject::connect(pollTimer, &QTimer::timeout, [&]() {
		if (QFile::exists(readyFilePath())) {
			QFile::remove(readyFilePath());
			// Minimum 1.5s display so it doesn't feel like a flash
			const qint64 remaining = 1500 - elapsed.elapsed();
			if (remaining > 0) {
				QTimer::singleShot(remaining, &app, [&]() {
					splash->close();
					app.quit();
				});
			} else {
				splash->close();
				app.quit();
			}
			pollTimer->stop();
		}
		// Safety: if app takes more than 30s, close splash anyway
		if (elapsed.elapsed() > 30000) {
			splash->close();
			app.quit();
			pollTimer->stop();
		}
	});
	pollTimer->start();

	return app.exec();
}
