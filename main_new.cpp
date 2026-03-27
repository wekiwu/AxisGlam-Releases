// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// ============================================================================
// AxisGlam - Main Application Entry Point
// ============================================================================
// This file contains only the application entry point and initialization code.
// The MainWindow class definition has been moved to mainwindow.h.

#include "pch.h"

// Standard library
#include <exception>

// Qt Core
#include <QApplication>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QFile>
#include <QDir>
#include <QStandardPaths>
#include <QSettings>
#include <QMessageBox>
#include <QTimer>
#include <QFileInfo>
#include <QDateTime>
#include <QTextStream>
#include <QScreen>
#include <QWindow>
#include <QTranslator>
#include <QLibraryInfo>

// Qt GUI / Widgets for splash screen
#include <QSplashScreen>
#include <QPainter>
#include <QPixmap>
#include <QFont>
#include <QLinearGradient>
#include <QElapsedTimer>

// Project headers - entry point dependencies
#include "crash_handler.h"
#include "autosave_helpers.h"
#include "apply_futuristic_theme.h"
#include "mainwindow.h"

// ============================================================================
// Splash Screen Helper
// ============================================================================
static QSplashScreen *createSplashScreen()
{
	const int w = 520, h = 320;
	QPixmap pm(w, h);
	pm.fill(QColor(24, 26, 32)); // Solid fill — transparent causes invisible splash on some compositors

	QPainter p(&pm);
	p.setRenderHint(QPainter::Antialiasing);

	// Background: dark gradient
	QLinearGradient bg(0, 0, 0, h);
	bg.setColorAt(0.0, QColor(24, 26, 32));
	bg.setColorAt(1.0, QColor(14, 15, 20));
	p.setPen(Qt::NoPen);
	p.setBrush(bg);
	p.drawRect(0, 0, w, h);

	// Subtle border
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

	// App icon (embedded resource — always available)
	{
		QIcon icon(QStringLiteral(":/AxisGlam/AxisGlam128x128.ico"));
		if (!icon.isNull()) {
			const QPixmap iconPm = icon.pixmap(64, 64);
			p.drawPixmap((w - 64) / 2, 40, iconPm);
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

	// Status message area (bottom)
	p.setPen(QColor(100, 105, 120));
	QFont statusFont("Segoe UI", 9);
	p.setFont(statusFont);
	p.drawText(QRect(0, h - 56, w, 20), Qt::AlignCenter, "Loading...");

	p.end();

	auto *splash = new QSplashScreen(pm);
	splash->setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
	return splash;
}

// Show a message on the splash and force it to the screen immediately.
static void splashStatus(QSplashScreen *splash, const QString &msg)
{
	splash->showMessage(msg, Qt::AlignBottom | Qt::AlignHCenter, QColor(100, 105, 120));
	splash->repaint();
	QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

// QUndoCommand method bodies that call into MainWindow
#include "commands_impl.h"

// ============================================================================
// Application Entry Point
// ============================================================================

int main(int argc, char **argv) {
	// Install crash handler before anything else
	installCrashHandler();

	// Install debug message handler to write to log file
	static QFile *debugLogFile = nullptr;
	static QString debugLogPath;
	qInstallMessageHandler([](QtMsgType type, const QMessageLogContext &context, const QString &msg) {
#ifdef QT_NO_DEBUG
		// In release builds, skip debug messages entirely for performance
		// (avoids string formatting overhead in hot paths like rendering).
		if (type == QtDebugMsg)
			return;
#endif
		if (!debugLogFile) {
			debugLogPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + "/AxisGlam_debug.log";
			debugLogFile = new QFile(debugLogPath);
			if (debugLogFile->open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
				QTextStream stream(debugLogFile);
				stream << "\n\n=== NEW SESSION " << QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss") << " ===\n";
				stream << "Log file location: " << debugLogPath << "\n";
				stream.flush();
			}
		}

		if (debugLogFile && debugLogFile->isOpen()) {
			QTextStream stream(debugLogFile);
			QString typeStr;
			switch (type) {
				case QtDebugMsg: typeStr = "DEBUG"; break;
				case QtInfoMsg: typeStr = "INFO"; break;
				case QtWarningMsg: typeStr = "WARNING"; break;
				case QtCriticalMsg: typeStr = "CRITICAL"; break;
				case QtFatalMsg: typeStr = "FATAL"; break;
			}
			stream << QDateTime::currentDateTime().toString("hh:mm:ss.zzz") << " [" << typeStr << "] " << msg << "\n";
			stream.flush();
		}
	});

	#ifdef QT_DEBUG
	qDebug() << "Debug log enabled. Log file:" << debugLogPath;
	#endif

	autosave_helpers::logAppEvent("AxisGlam starting");

	try {
		QCoreApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
		QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

		// Only force software OpenGL when explicitly requested.
		// Forcing it globally can break QOpenGLWindow (3D view) on some systems.
		if (qEnvironmentVariableIsSet("LASERAPP_FORCE_SOFTWARE_GL")) {
			QCoreApplication::setAttribute(Qt::AA_UseSoftwareOpenGL);
		}

		QApplication app(argc, argv);

		app.setApplicationName("AxisGlam");
		app.setOrganizationName("AxisGlam");
		app.setApplicationVersion("1.0.0");

		// ── Splash screen (show ASAP before heavy init) ────────────────
		QElapsedTimer splashTimer;
		splashTimer.start();
		QSplashScreen *splash = createSplashScreen();
		splash->show();
		splash->raise();
		splash->activateWindow();
		splash->repaint();
		app.processEvents(QEventLoop::ExcludeUserInputEvents);
		app.processEvents(QEventLoop::ExcludeUserInputEvents);

		// App/taskbar icon (Windows/Linux): load from next-to-exe files if present.
		// For Windows Explorer/pinned icon, also embed resources/windows/app_icon.ico via the .rc (see CMakeLists.txt).
		{
			QIcon appIcon;
			const QString dir = QCoreApplication::applicationDirPath();
			const QStringList candidates = {
				dir + QStringLiteral("/app_icon.ico"),
				dir + QStringLiteral("/app_icon.png"),
				dir + QStringLiteral("/AxisGlam.ico"),
				dir + QStringLiteral("/AxisGlam.png"),
			};

			for (const QString &p : candidates) {
				if (!QFile::exists(p)) continue;
				QIcon ic(p);
				if (!ic.isNull()) { appIcon = ic; break; }
			}

			if (!appIcon.isNull()) {
				QGuiApplication::setWindowIcon(appIcon);
				app.setWindowIcon(appIcon);
			}
		}

		// Ensure app data directory exists
		const QString appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
		QDir().mkpath(appDataDir);

		splashStatus(splash, "Loading translations...");

		// ── Load translations ────────────────────────────────────────────────
		// 1. Load Qt's own built-in UI strings (buttons, dialogs, date pickers, etc.)
		// 2. Load the app translation file for the selected/system language.
		{
			QSettings langSettings("AxisGlam", "AxisGlam");
			const QString savedLang = langSettings.value("ui/language", QString()).toString();

			// Resolve locale: user override, or system locale, or fall back to "en"
			const QString localeName = savedLang.isEmpty()
				? QLocale::system().name()   // e.g. "de_DE", "fr_FR"
				: savedLang;

			// Qt built-in translator (buttons such as "OK", "Cancel", file dialogs, etc.)
			auto *qtTranslator = new QTranslator(&app);
			if (qtTranslator->load("qt_" + localeName,
				QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
				QCoreApplication::installTranslator(qtTranslator);
			} else {
				delete qtTranslator;
			}

			// App translator — looks for translations/axisglam_<locale>.qm
			// next to the executable, then in :/translations/ (Qt resource).
			auto *appTranslator = new QTranslator(&app);
			const QString trDir = QCoreApplication::applicationDirPath() + "/translations";
			const QString trName = "axisglam_" + localeName;
			if (!appTranslator->load(trName, trDir)) {
				// Try language-only fallback (e.g., "de" from "de_DE")
				const QString langOnly = localeName.left(2);
				const QString trNameFallback = "axisglam_" + langOnly;
				if (!appTranslator->load(trNameFallback, trDir) &&
				    !appTranslator->load(trName, ":/translations") &&
				    !appTranslator->load(trNameFallback, ":/translations")) {
					delete appTranslator;
					appTranslator = nullptr;
				}
			}
			if (appTranslator) {
				QCoreApplication::installTranslator(appTranslator);
			}
		}
		// ────────────────────────────────────────────────────────────────────

		splashStatus(splash, "Applying theme...");

		{
			QSettings s("AxisGlam", "AxisGlam");
			// canvasBackgroundLight is the authoritative theme flag on desktop
			// (persisted by the toggle handler in mainwindow_events.cpp).
			const bool canvasLight = s.value(QStringLiteral("view/canvasBackgroundLight"), false).toBool();
			const AxisGlamTheme appTheme = canvasLight
				? AxisGlamTheme::Light
				: AxisGlamTheme::Dark;
			applyAxisGlamTheme(app, appTheme);
		}

		// Initialize default compartment positions in QSettings (for first-time launch)
		{
			QSettings s("AxisGlam", "AxisGlam");

			struct CompartmentDefault {
				QString id;
				int x, y;
			};

			const QVector<CompartmentDefault> defaults = {
				{"LayerToolbar", 921, 24},
				{"AdvancedLayerProperties", 632, 26},
				{"MaterialsLibrary", 863, 18},
				{"LayerPalette", 1212, 22},
				{"DiscoveredMachines", 487, 190},
			};

			for (const auto &def : defaults) {
				const QString key = QStringLiteral("ui/compartments/%1").arg(def.id);
				if (!s.contains(key + "/x")) {  // Only set if not already saved
					s.beginGroup(key);
					s.setValue("x", def.x);
					s.setValue("y", def.y);
					s.endGroup();
				}
			}
			s.sync();  // Ensure written to disk
		}

		// One-time cleanup: nuke stale saved geometry that may contain
		// poisoned data from previous frameless/fullscreen builds.
		{
			QSettings s("AxisGlam", "AxisGlam");
			// V5: clears geometry saved when canvas overlay widgets (AI compartment,
			// raster settings, layers dock, camera dock) were in the QGridLayout,
			// causing window grow on visibility toggle.
			static const QString kCleanupKey = QStringLiteral("internal/geometryCleanupV5");
			if (!s.value(kCleanupKey, false).toBool()) {
				s.remove(QStringLiteral("MainWindow/geometry"));
				s.remove(QStringLiteral("MainWindow/state"));
				s.setValue(kCleanupKey, true);
				s.sync();
			}
		}

		splashStatus(splash, "Initializing workspace...");

		autosave_helpers::logAppEvent("Creating MainWindow");
		MainWindow w;
		autosave_helpers::logAppEvent("MainWindow created");

		splashStatus(splash, "Preparing UI...");

		// Window flags are set in the MainWindow constructor (mainwindow_init.cpp).
		// Geometry is restored in restoreWindowStateOrDefault() (mainwindow_events.cpp).
		// Do NOT add extra setWindowFlags / setGeometry / timer passes here — they
		// fight with the window manager and push the title bar off screen.

#if defined(__ANDROID__) || defined(Q_OS_IOS)
		w.showFullScreen();
#else
		w.showMaximized();
#endif

		// Signal the launcher process that the main window is ready.
		// The launcher polls for this file and closes its splash screen.
		{
			const QString readyPath = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
			                          + QStringLiteral("/axisglam_splash_ready");
			QFile f(readyPath);
			if (f.open(QIODevice::WriteOnly))
				f.close();
		}

		// Also close the in-process splash (for direct launch without the launcher)
		// Ensure splash stays visible for at least 2 seconds total so it
		// doesn't just flash.  Pump events while we wait so the main window
		// can finish painting underneath.
		static constexpr qint64 kMinSplashMs = 2000;
		while (splashTimer.elapsed() < kMinSplashMs) {
			app.processEvents(QEventLoop::AllEvents, 50);
		}
		splash->close();
		delete splash;
		splash = nullptr;

		autosave_helpers::logAppEvent(QString("MainWindow shown. visible=%1, active=%2")
			.arg(w.isVisible())
			.arg(w.isActiveWindow()));

		QObject::connect(&app, &QCoreApplication::aboutToQuit, []() {
			autosave_helpers::logAppEvent("QCoreApplication aboutToQuit");
		});

		QObject::connect(&app, &QGuiApplication::lastWindowClosed, []() {
			autosave_helpers::logAppEvent("QGuiApplication lastWindowClosed");
		});

		QObject::connect(&w, &QObject::destroyed, []() {
			autosave_helpers::logAppEvent("MainWindow destroyed");
		});

		QTimer::singleShot(1000, &w, []() {
			autosave_helpers::logAppEvent(QString("Top-level widgets: %1")
				.arg(QApplication::topLevelWidgets().size()));
		});

		// Check for auto-save recovery
		const QString autoSavePath = autosave_helpers::getAutoSavePath();

		if (QFile::exists(autoSavePath)) {
			QFileInfo fi(autoSavePath);
			const QDateTime lastModified = fi.lastModified();
			const qint64 ageMinutes = lastModified.secsTo(QDateTime::currentDateTime()) / 60;

			// Only offer recovery if auto-save is recent (within 24 hours)
			if (ageMinutes < 24 * 60) {
				const int result = QMessageBox::question(
					&w,
					"Recover Auto-Saved Work",
					QString("AxisGlam found an auto-saved document from %1.\n\n"
							"Would you like to recover this work?\n\n"
							"(If you click No, the auto-save will be discarded.)")
						.arg(lastModified.toString("yyyy-MM-dd hh:mm")),
					QMessageBox::Yes | QMessageBox::No,
					QMessageBox::Yes);

				if (result == QMessageBox::Yes) {
					QTimer::singleShot(0, &w, [autoSavePath, &w]() {
						w.openFileAtPath(autoSavePath);
						w.setWindowTitle("AxisGlam - Recovered Document (unsaved)");
						autosave_helpers::logAppEvent("Recovered auto-saved document");
					});
				} else {
					// Move auto-save to backup instead of deleting
					const QString backupPath = autosave_helpers::getAutoSaveBackupPath();
					QFile::remove(backupPath);
					QFile::rename(autoSavePath, backupPath);
					autosave_helpers::logAppEvent("User declined auto-save recovery");
				}
			} else {
				// Auto-save is old, clean it up
				QFile::remove(autoSavePath);
			}
		}

		// Handle command-line arguments
		if (argc > 1 && argv[1] && QString::fromLocal8Bit(argv[1]).trimmed().size() > 0) {
			const QString arg1 = QString::fromLocal8Bit(argv[1]).trimmed();

			// Support: --import-image="path" or --import-image path
			if (arg1.startsWith("--import-image=", Qt::CaseInsensitive)) {
				const QString path = QDir::fromNativeSeparators(arg1.mid(QString("--import-image=").size()).trimmed());
				QTimer::singleShot(0, &w, [path, &w]() { w.importImageAtPath(path); });
			} else if (arg1.compare("--import-image", Qt::CaseInsensitive) == 0 && argc > 2 && argv[2]) {
				const QString path = QDir::fromNativeSeparators(QString::fromLocal8Bit(argv[2]));
				QTimer::singleShot(0, &w, [path, &w]() { w.importImageAtPath(path); });
			} else {
				const QString path = QDir::fromNativeSeparators(arg1);
				QTimer::singleShot(0, &w, [path, &w]() { w.openFileAtPath(path); });
			}
		} else if (!QFile::exists(autoSavePath)) {
			// Only show startup workflow if we didn't recover auto-save
			QTimer::singleShot(0, &w, [&w]() {
				w.showStartupWorkflowOnLaunch();
			});
		}

		autosave_helpers::logAppEvent("AxisGlam main loop starting");
		const int result = app.exec();
		autosave_helpers::logAppEvent(QString("AxisGlam exiting with code %1").arg(result));

		// Clean exit: remove auto-save file
		QFile::remove(autosave_helpers::getAutoSavePath());

		return result;

	} catch (const std::exception &e) {
		autosave_helpers::logAppEvent(QString("FATAL: Unhandled exception: %1").arg(e.what()));
		qCritical() << "Unhandled exception:" << e.what();
		return 1;
	} catch (...) {
		autosave_helpers::logAppEvent("FATAL: Unknown exception caught");
		qCritical() << "Unknown exception caught";
		return 1;
	}
}
