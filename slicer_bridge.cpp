// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "slicer_bridge.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QStandardPaths>
#include <QJsonDocument>
#include <QJsonArray>

namespace laserapp {

// ---------------------------------------------------------------------------
// Construction
// ---------------------------------------------------------------------------

SlicerBridge::SlicerBridge(QObject *parent)
	: QObject(parent)
{
}

SlicerBridge::~SlicerBridge()
{
	cancel();
}

// ---------------------------------------------------------------------------
// Command line building
// ---------------------------------------------------------------------------

QStringList SlicerBridge::buildCommandLine(const QString &inputFile,
                                            const SlicerConfig &config,
                                            QString &outputPath) const
{
	QStringList args;
	const QFileInfo fi(inputFile);
	const QString outDir = config.outputDir.isEmpty()
		? fi.absolutePath()
		: config.outputDir;
	outputPath = outDir + QStringLiteral("/") + fi.completeBaseName() + QStringLiteral(".gcode");

	switch (config.backend) {
	case SlicerBackend::PrusaSlicer:
	case SlicerBackend::OrcaSlicer:
		// PrusaSlicer CLI: --export-gcode --output <path> [--load <profile>] <input>
		args << QStringLiteral("--export-gcode");
		args << QStringLiteral("--output") << outputPath;
		if (!config.profilePath.isEmpty())
			args << QStringLiteral("--load") << config.profilePath;
		if (config.layerHeight > 0)
			args << QStringLiteral("--layer-height") << QString::number(config.layerHeight);
		if (config.nozzleDiameter > 0)
			args << QStringLiteral("--nozzle-diameter") << QString::number(config.nozzleDiameter);
		if (config.infillPercent > 0)
			args << QStringLiteral("--fill-density") << QStringLiteral("%1%").arg(config.infillPercent);
		if (config.wallLoops > 0)
			args << QStringLiteral("--perimeters") << QString::number(config.wallLoops);
		if (config.extruderTemp > 0)
			args << QStringLiteral("--temperature") << QString::number(static_cast<int>(config.extruderTemp));
		if (config.bedTemp > 0)
			args << QStringLiteral("--bed-temperature") << QString::number(static_cast<int>(config.bedTemp));
		args << inputFile;
		break;

	case SlicerBackend::CuraEngine:
		// CuraEngine: slice -l <input> -o <output> [-s key=value ...]
		args << QStringLiteral("slice");
		args << QStringLiteral("-l") << inputFile;
		args << QStringLiteral("-o") << outputPath;
		if (!config.profilePath.isEmpty())
			args << QStringLiteral("-j") << config.profilePath;
		if (config.layerHeight > 0)
			args << QStringLiteral("-s") << QStringLiteral("layer_height=%1").arg(config.layerHeight);
		if (config.infillPercent > 0)
			args << QStringLiteral("-s") << QStringLiteral("infill_sparse_density=%1").arg(config.infillPercent);
		if (config.printSpeed > 0)
			args << QStringLiteral("-s") << QStringLiteral("speed_print=%1").arg(config.printSpeed);
		break;

	case SlicerBackend::Custom:
		// Custom: parse the command template, replace placeholders
		{
			QString cmd = config.customCommand;
			cmd.replace(QStringLiteral("{input}"), inputFile);
			cmd.replace(QStringLiteral("{output}"), outputPath);
		#if QT_CONFIG(process)
			args = QProcess::splitCommand(cmd);
		#else
			args = cmd.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
		#endif
		}
		break;
	}

	return args;
}

// ---------------------------------------------------------------------------
// Synchronous slicing
// ---------------------------------------------------------------------------

SlicerResult SlicerBridge::sliceFile(const QString &inputFile, const SlicerConfig &config)
{
	SlicerResult result;

#if !QT_CONFIG(process)
	Q_UNUSED(inputFile)
	Q_UNUSED(config)
	result.errorMessage = QStringLiteral("Process execution is not supported on this platform");
	return result;
#else

	if (config.executablePath.isEmpty()) {
		result.errorMessage = QStringLiteral("Slicer executable path not configured");
		return result;
	}

	QString outputPath;
	const auto args = buildCommandLine(inputFile, config, outputPath);

	QProcess proc;
	proc.setProgram(config.executablePath);
	proc.setArguments(args);
	proc.start();

	if (!proc.waitForStarted(10000)) {
		result.errorMessage = QStringLiteral("Failed to start slicer: %1").arg(proc.errorString());
		return result;
	}

	if (!proc.waitForFinished(600000)) { // 10 minute timeout
		proc.kill();
		result.errorMessage = QStringLiteral("Slicer timed out");
		return result;
	}

	const QString stdOut = QString::fromUtf8(proc.readAllStandardOutput());
	const QString stdErr = QString::fromUtf8(proc.readAllStandardError());

	return parseResult(proc.exitCode(), outputPath, stdOut, stdErr);
#endif
}

// ---------------------------------------------------------------------------
// Async slicing
// ---------------------------------------------------------------------------

void SlicerBridge::sliceFileAsync(const QString &inputFile, const SlicerConfig &config)
{
	#if !QT_CONFIG(process)
	Q_UNUSED(inputFile)
	Q_UNUSED(config)
	SlicerResult r;
	r.errorMessage = QStringLiteral("Process execution is not supported on this platform");
	emit slicingFinished(r);
	return;
	#else
	cancel(); // cancel any existing

	if (config.executablePath.isEmpty()) {
		SlicerResult r;
		r.errorMessage = QStringLiteral("Slicer executable path not configured");
		emit slicingFinished(r);
		return;
	}

	QString outputPath;
	const auto args = buildCommandLine(inputFile, config, outputPath);
	pendingOutputPath_ = outputPath;

	process_ = new QProcess(this);
	process_->setProgram(config.executablePath);
	process_->setArguments(args);

	connect(process_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
	        this, &SlicerBridge::onProcessFinished);
	connect(process_, &QProcess::errorOccurred,
	        this, &SlicerBridge::onProcessError);
	connect(process_, &QProcess::readyReadStandardOutput,
	        this, &SlicerBridge::onReadyReadStdOut);

	emit slicingStarted(inputFile);
	process_->start();
	#endif
}

void SlicerBridge::cancel()
{
	#if QT_CONFIG(process)
	if (process_) {
		process_->kill();
		process_->waitForFinished(3000);
		process_->deleteLater();
		process_ = nullptr;
	}
	#endif
}

#if QT_CONFIG(process)
void SlicerBridge::onProcessFinished(int exitCode, QProcess::ExitStatus /*status*/)
{
	if (!process_) return;

	const QString stdOut = QString::fromUtf8(process_->readAllStandardOutput());
	const QString stdErr = QString::fromUtf8(process_->readAllStandardError());

	auto result = parseResult(exitCode, pendingOutputPath_, stdOut, stdErr);
	emit slicingFinished(result);

	process_->deleteLater();
	process_ = nullptr;
}

void SlicerBridge::onProcessError(QProcess::ProcessError error)
{
	SlicerResult result;
	result.errorMessage = QStringLiteral("Process error: %1").arg(static_cast<int>(error));
	if (process_)
		result.errorMessage += QStringLiteral(" — %1").arg(process_->errorString());
	emit slicingFinished(result);

	if (process_) {
		process_->deleteLater();
		process_ = nullptr;
	}
}

void SlicerBridge::onReadyReadStdOut()
{
	if (!process_) return;
	const QString line = QString::fromUtf8(process_->readAllStandardOutput()).trimmed();
	if (!line.isEmpty())
		emit slicingProgress(line);
}
#else
void SlicerBridge::onProcessFinished(int, int)
{
}

void SlicerBridge::onProcessError(int)
{
}

void SlicerBridge::onReadyReadStdOut()
{
}
#endif

// ---------------------------------------------------------------------------
// Result parsing
// ---------------------------------------------------------------------------

SlicerResult SlicerBridge::parseResult(int exitCode, const QString &outputPath,
                                        const QString &stdOut, const QString &stdErr) const
{
	SlicerResult result;
	result.exitCode = exitCode;

	if (exitCode != 0) {
		result.errorMessage = stdErr.isEmpty() ? stdOut : stdErr;
		return result;
	}

	// Check output file exists
	QFile outFile(outputPath);
	if (!outFile.exists()) {
		result.errorMessage = QStringLiteral("Output file not found: %1").arg(outputPath);
		return result;
	}

	if (!outFile.open(QIODevice::ReadOnly)) {
		result.errorMessage = QStringLiteral("Cannot read output file: %1").arg(outputPath);
		return result;
	}

	result.success = true;
	result.outputFilePath = outputPath;
	result.gcode = QString::fromUtf8(outFile.readAll());

	// Parse estimates from G-code comments (PrusaSlicer format)
	static const QRegularExpression rxTime(
		QStringLiteral(";\\s*estimated printing time.*?=\\s*(.+)"));
	static const QRegularExpression rxFilament(
		QStringLiteral(";\\s*filament used\\s*\\[mm\\]\\s*=\\s*([\\d.]+)"));

	auto timeMatch = rxTime.match(result.gcode);
	if (timeMatch.hasMatch()) {
		// Parse time string like "1h 23m 45s"
		const QString timeStr = timeMatch.captured(1);
		double seconds = 0;
		static const QRegularExpression rxH(QStringLiteral("(\\d+)h"));
		static const QRegularExpression rxM(QStringLiteral("(\\d+)m"));
		static const QRegularExpression rxS(QStringLiteral("(\\d+)s"));
		auto hm = rxH.match(timeStr);
		if (hm.hasMatch()) seconds += hm.captured(1).toDouble() * 3600;
		auto mm = rxM.match(timeStr);
		if (mm.hasMatch()) seconds += mm.captured(1).toDouble() * 60;
		auto sm = rxS.match(timeStr);
		if (sm.hasMatch()) seconds += sm.captured(1).toDouble();
		result.estimatedTime = seconds;
	}

	auto filMatch = rxFilament.match(result.gcode);
	if (filMatch.hasMatch())
		result.filamentUsedMm = filMatch.captured(1).toDouble();

	return result;
}

// ---------------------------------------------------------------------------
// Slicer detection
// ---------------------------------------------------------------------------

bool SlicerBridge::isSlicerAvailable(SlicerBackend /*backend*/, const QString &path)
{
	if (path.isEmpty()) return false;
	return QFileInfo::exists(path);
}

QVector<QPair<SlicerBackend, QString>> SlicerBridge::detectInstalledSlicers()
{
	QVector<QPair<SlicerBackend, QString>> found;

	// Common installation paths (Windows)
	const QStringList searchPaths = {
		QStringLiteral("C:/Program Files/Prusa3D/PrusaSlicer/prusa-slicer-console.exe"),
		QStringLiteral("C:/Program Files/OrcaSlicer/orca-slicer-console.exe"),
		QStringLiteral("C:/Program Files/Ultimaker Cura/CuraEngine.exe"),
	};

	const QVector<SlicerBackend> backends = {
		SlicerBackend::PrusaSlicer,
		SlicerBackend::OrcaSlicer,
		SlicerBackend::CuraEngine,
	};

	for (int i = 0; i < searchPaths.size() && i < backends.size(); ++i) {
		if (QFileInfo::exists(searchPaths[i]))
			found.append({ backends[i], searchPaths[i] });
	}

	return found;
}

// ---------------------------------------------------------------------------
// SlicerConfig JSON
// ---------------------------------------------------------------------------

QJsonObject SlicerConfig::toJson() const
{
	QJsonObject obj;
	obj[QStringLiteral("backend")]      = slicerBackendToString(backend);
	obj[QStringLiteral("executable")]   = executablePath;
	obj[QStringLiteral("profile")]      = profilePath;
	obj[QStringLiteral("outputDir")]    = outputDir;
	obj[QStringLiteral("layerHeight")]  = layerHeight;
	obj[QStringLiteral("nozzle")]       = nozzleDiameter;
	obj[QStringLiteral("infill")]       = infillPercent;
	obj[QStringLiteral("walls")]        = wallLoops;
	obj[QStringLiteral("extruderTemp")] = extruderTemp;
	obj[QStringLiteral("bedTemp")]      = bedTemp;
	obj[QStringLiteral("printSpeed")]   = printSpeed;
	obj[QStringLiteral("customCmd")]    = customCommand;
	return obj;
}

SlicerConfig SlicerConfig::fromJson(const QJsonObject &obj)
{
	SlicerConfig c;
	c.backend        = slicerBackendFromString(obj.value(QStringLiteral("backend")).toString());
	c.executablePath = obj.value(QStringLiteral("executable")).toString();
	c.profilePath    = obj.value(QStringLiteral("profile")).toString();
	c.outputDir      = obj.value(QStringLiteral("outputDir")).toString();
	c.layerHeight    = obj.value(QStringLiteral("layerHeight")).toDouble(0.0);
	c.nozzleDiameter = obj.value(QStringLiteral("nozzle")).toDouble(0.0);
	c.infillPercent  = obj.value(QStringLiteral("infill")).toDouble(0.0);
	c.wallLoops      = obj.value(QStringLiteral("walls")).toInt(0);
	c.extruderTemp   = obj.value(QStringLiteral("extruderTemp")).toDouble(0.0);
	c.bedTemp        = obj.value(QStringLiteral("bedTemp")).toDouble(0.0);
	c.printSpeed     = obj.value(QStringLiteral("printSpeed")).toDouble(0.0);
	c.customCommand  = obj.value(QStringLiteral("customCmd")).toString();
	return c;
}

// ---------------------------------------------------------------------------
// String helpers
// ---------------------------------------------------------------------------

QString slicerBackendToString(SlicerBackend b)
{
	switch (b) {
	case SlicerBackend::BuiltIn:     return QStringLiteral("builtin");
	case SlicerBackend::PrusaSlicer: return QStringLiteral("prusa");
	case SlicerBackend::OrcaSlicer:  return QStringLiteral("orca");
	case SlicerBackend::CuraEngine:  return QStringLiteral("cura");
	case SlicerBackend::Custom:      return QStringLiteral("custom");
	}
	return QStringLiteral("builtin");
}

SlicerBackend slicerBackendFromString(const QString &s)
{
	if (s == QStringLiteral("builtin")) return SlicerBackend::BuiltIn;
	if (s == QStringLiteral("prusa"))   return SlicerBackend::PrusaSlicer;
	if (s == QStringLiteral("orca"))    return SlicerBackend::OrcaSlicer;
	if (s == QStringLiteral("cura"))    return SlicerBackend::CuraEngine;
	if (s == QStringLiteral("custom"))  return SlicerBackend::Custom;
	return SlicerBackend::BuiltIn;
}

QString slicerBackendDisplayName(SlicerBackend b)
{
	switch (b) {
	case SlicerBackend::BuiltIn:     return QStringLiteral("AxisGlam Built-in");
	case SlicerBackend::PrusaSlicer: return QStringLiteral("PrusaSlicer");
	case SlicerBackend::OrcaSlicer:  return QStringLiteral("OrcaSlicer");
	case SlicerBackend::CuraEngine:  return QStringLiteral("CuraEngine");
	case SlicerBackend::Custom:      return QStringLiteral("Custom");
	}
	return QStringLiteral("AxisGlam Built-in");
}

} // namespace laserapp
