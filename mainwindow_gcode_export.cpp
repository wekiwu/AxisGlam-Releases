// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// G-code export, batch export, and dry-run helpers for MainWindow.
// Extracted from mainwindow_grbl_jobs.cpp.

#include "mainwindow.h"
#include "gcode_export.h"
#include "gcode_preview_view.h"
#include "license_manager.h"

#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextStream>
#include <QVBoxLayout>


void MainWindow::exportGcode() {

	REQUIRE_LICENSE()

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("Export requires structured edit (simple SVG).", 5000);

		return;

	}

	lastGcodeSettings_.machineType = machineType_;

	if (!promptGcodeSettings(lastGcodeSettings_)) {

		return;

	}

	QString warnings;

	laserapp::PathOptimizationStats stats;

	const QString gcode = generateGcodeOrWarn(&warnings, &stats);

	if (gcode.isEmpty()) {

		QMessageBox::information(this, "Export G-code", "No G-code was generated (no shapes?).");

		return;

	}

	const QString path = QFileDialog::getSaveFileName(

		this,

		"Export G-code",

		QFileInfo(currentPath_).absolutePath(),

		"G-code (*.gcode *.nc);;All Files (*.*)");

	if (path.isEmpty()) {

		return;

	}

	QSaveFile file(path);

	if (!file.open(QIODevice::WriteOnly)) {

		QMessageBox::critical(this, "Export Failed", QString("Failed to write file:\n%1").arg(path));

		return;

	}

	const QByteArray bytes = gcode.toUtf8();

	if (file.write(bytes) != bytes.size() || !file.commit()) {

		QMessageBox::critical(this, "Export Failed", QString("Failed while writing the file:\n%1").arg(path));

		return;

	}



	// Build status message with optimization statistics

	QString statusMsg = "G-code exported";

	if (stats.wasOptimized && stats.shapeCount > 0) {

		const double distSavedMm = stats.travelDistanceBeforeMm - stats.travelDistanceAfterMm;

		const double percentSaved = (stats.travelDistanceBeforeMm > 0.0)

			? (distSavedMm / stats.travelDistanceBeforeMm) * 100.0

			: 0.0;



		statusMsg += QString(" • %1 shapes • %2")

			.arg(stats.shapeCount)

			.arg(stats.method);



		if (distSavedMm > 0.0) {

			statusMsg += QString(" • Travel: %1 → %2 mm (%3% saved)")

				.arg(stats.travelDistanceBeforeMm, 0, 'f', 1)

				.arg(stats.travelDistanceAfterMm, 0, 'f', 1)

				.arg(percentSaved, 0, 'f', 1);



			if (stats.timeSavedSeconds > 1.0) {

				if (stats.timeSavedSeconds < 60.0) {

					statusMsg += QString(" • ~%1s saved").arg(int(stats.timeSavedSeconds));

				} else {

					const int minutes = int(stats.timeSavedSeconds / 60.0);

					const int seconds = int(stats.timeSavedSeconds) % 60;

					statusMsg += QString(" • ~%1:%2 saved").arg(minutes).arg(seconds, 2, 10, QChar('0'));

				}

			}

		}

	}



	if (!warnings.isEmpty()) {

		QMessageBox::information(this, "Export G-code", "Exported with warnings:\n\n" + warnings);

	}

	statusBar()->showMessage(statusMsg, 8000);

}



void MainWindow::showEstimateLayerDetails() {

	if (!runJobLastHasEstimate_ || runJobLastEstimate_.layers.isEmpty()) {

		return;

	}



	const auto &est = runJobLastEstimate_;



	QDialog dlg(this);

	dlg.setWindowTitle(QStringLiteral("Job Time Estimate - Layer Details"));

	dlg.setMinimumSize(600, 350);

	auto *layout = new QVBoxLayout(&dlg);



	// Summary

	QString summary = QString("<b>Total estimated runtime: %1</b>").arg(formatDurationHms(est.totalTimeSec));

	if (machineType_ == laserapp::MachineType::GrblLaser) {

		summary += QString("<br>Laser-on time: %1 | Travel distance: %2 mm")

			.arg(formatDurationHms(est.totalLaserOnTimeSec))

			.arg(est.totalTravelMm, 0, 'f', 0);

		if (est.totalEnergyJ > 0.0) {

			summary += QString(" | Energy: %1 kJ").arg(est.totalEnergyJ / 1000.0, 0, 'f', 1);

		}

	}

	auto *summaryLabel = new QLabel(summary, &dlg);

	summaryLabel->setWordWrap(true);

	layout->addWidget(summaryLabel);



	// Per-layer table

	auto *table = new QTableWidget(&dlg);

	table->setColumnCount(6);

	table->setHorizontalHeaderLabels({

		QStringLiteral("Layer"),

		QStringLiteral("Time"),

		QStringLiteral("Laser-on"),

		QStringLiteral("Travel (mm)"),

		QStringLiteral("Laser (mm)"),

		QStringLiteral("Energy (kJ)")

	});

	table->verticalHeader()->setVisible(false);

	table->setEditTriggers(QAbstractItemView::NoEditTriggers);

	table->setSelectionMode(QAbstractItemView::SingleSelection);

	table->setSelectionBehavior(QAbstractItemView::SelectRows);

	table->setShowGrid(false);

	table->setAlternatingRowColors(true);

	table->horizontalHeader()->setStretchLastSection(true);

	table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);

	for (int c = 1; c < table->columnCount(); ++c) {

		table->horizontalHeader()->setSectionResizeMode(c, QHeaderView::ResizeToContents);

	}



	table->setRowCount(est.layers.size());

	for (int r = 0; r < est.layers.size(); ++r) {

		const auto &ls = est.layers[r];

		table->setItem(r, 0, new QTableWidgetItem(ls.name));

		table->setItem(r, 1, new QTableWidgetItem(formatDurationHms(ls.timeSec)));

		table->setItem(r, 2, new QTableWidgetItem(formatDurationHms(ls.laserOnTimeSec)));

		table->setItem(r, 3, new QTableWidgetItem(QString::number(ls.travelMm, 'f', 0)));

		table->setItem(r, 4, new QTableWidgetItem(QString::number(ls.laserOnMm, 'f', 0)));

		table->setItem(r, 5, new QTableWidgetItem(QString::number(ls.energyJ / 1000.0, 'f', 2)));

	}

	layout->addWidget(table, 1);



	// Close button

	auto *closeBtn = new QPushButton(QStringLiteral("Close"), &dlg);

	connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::accept);

	auto *btnLayout = new QHBoxLayout();

	btnLayout->addStretch();

	btnLayout->addWidget(closeBtn);

	layout->addLayout(btnLayout);



	dlg.exec();

}



void MainWindow::exportBatchGcodeCsv() {

	REQUIRE_LICENSE()

	if (!structuredDoc_.has_value()) {

		statusBar()->showMessage("Export requires structured edit (simple SVG).", 5000);

		return;

	}

	if (structuredDoc_->shapes.isEmpty()) {

		QMessageBox::information(this, "Export Batch G-code (CSV)", "No shapes to export.");

		return;

	}

	bool anyVarText = false;

	for (const auto &sh : structuredDoc_->shapes) {

		if (sh.type == laserapp::SvgShapeType::Text && sh.varTextEnabled) {

			anyVarText = true;

			break;

		}

	}

	if (!anyVarText) {

		QMessageBox::information(this, "Export Batch G-code (CSV)", "No Variable Text found. Enable Variable Text on at least one text object first.");

		return;

	}



	lastGcodeSettings_.machineType = machineType_;

	if (!promptGcodeSettings(lastGcodeSettings_)) {

		return;

	}



	QSettings s;

	const QString lastCsvPath = s.value(QStringLiteral("VariableText/lastCsvPath"), QString()).toString();

	const QString csvPath = QFileDialog::getOpenFileName(this, QStringLiteral("Open CSV"), lastCsvPath, QStringLiteral("CSV Files (*.csv);;All Files (*.*)"));

	if (csvPath.trimmed().isEmpty()) return;

	s.setValue(QStringLiteral("VariableText/lastCsvPath"), csvPath);

	QFile f(csvPath);

	if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {

		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("Could not open CSV file."));

		return;

	}

	QTextStream ts(&f);

	QStringList lines;

	while (!ts.atEnd()) {

		const QString ln = ts.readLine();

		if (!ln.trimmed().isEmpty()) lines.push_back(ln);

	}

	if (lines.size() < 2) {

		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("CSV must contain a header row and at least one data row."));

		return;

	}

	const QStringList headersRaw = parseCsvLine(lines[0]);

	QStringList headers;

	headers.reserve(headersRaw.size());

	for (int i = 0; i < headersRaw.size(); ++i) {

		QString h = headersRaw[i].trimmed();

		if (h.isEmpty()) h = QStringLiteral("col%1").arg(i + 1);

		headers.push_back(h);

	}



	auto sanitizeFileStem = [](QString s) {

		s = s.trimmed();

		QString out;

		out.reserve(s.size());

		for (int i = 0; i < s.size(); ++i) {

			const QChar ch = s[i];

			const ushort u = ch.unicode();

			const bool bad = (u < 32) || ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '/' || ch == '\\' || ch == '|' || ch == '?' || ch == '*';

			out.append(bad ? QChar('_') : ch);

		}

		out = out.simplified();

		out.replace(' ', '_');

		while (out.startsWith('.')) out.remove(0, 1);

		if (out.isEmpty()) out = QStringLiteral("row");

		if (out.size() > 80) out = out.left(80);

		return out;

	};



	struct Row { QHash<QString, QString> m; };

	QVector<Row> rows;

	for (int li = 1; li < lines.size(); ++li) {

		const QStringList cols = parseCsvLine(lines[li]);

		Row r;

		for (int ci = 0; ci < headers.size(); ++ci) {

			r.m.insert(headers[ci], (ci < cols.size()) ? cols[ci] : QString());

		}

		rows.push_back(std::move(r));

	}

	if (rows.isEmpty()) {

		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("No data rows found."));

		return;

	}

	const int totalRowsBeforeFilters = rows.size();
	bool matchAnyFilters = false;
	const QVector<CsvFilterCondition> savedFilters = loadVariableTextFilters(&matchAnyFilters);
	if (!savedFilters.isEmpty()) {
		QVector<Row> filteredRows;
		filteredRows.reserve(rows.size());
		for (const Row &row : rows) {
			if (csvRowMatchesFilters(row.m, savedFilters, matchAnyFilters)) {
				filteredRows.push_back(row);
			}
		}
		rows = filteredRows;
	}

	if (rows.isEmpty()) {
		QMessageBox::warning(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("No rows matched the active Variable Text filters."));
		return;
	}



	// Choose file naming mode.

	QStringList nameChoices;

	nameChoices.reserve(headers.size() + 2);

	nameChoices.push_back(QStringLiteral("(Use row number)"));

	nameChoices.push_back(QStringLiteral("(Custom format… )"));

	for (const auto &h : headers) nameChoices.push_back(h);

	bool okNameCol = false;

	const QString nameChoice = QInputDialog::getItem(

		this,

		QStringLiteral("Export Batch G-code (CSV)"),

		QStringLiteral("File naming:"),

		nameChoices,

		0,

		false,

		&okNameCol);

	if (!okNameCol) return;

	const bool useRowNumberOnly = (nameChoice == QStringLiteral("(Use row number)"));

	const bool useCustomFormat = (nameChoice == QStringLiteral("(Custom format… )"));

	QString customFormat;

	if (useCustomFormat) {

		const QString lastFmt = s.value(QStringLiteral("VariableText/batchNameFormat"), QStringLiteral("{Name}_{row}")).toString();

		bool okFmt = false;

		customFormat = QInputDialog::getText(

			this,

			QStringLiteral("Export Batch G-code (CSV)"),

			QStringLiteral("Name format (use CSV headers like {Name}, {OrderId}, and {row}):"),

			QLineEdit::Normal,

			lastFmt,

			&okFmt);

		if (!okFmt) return;

		customFormat = customFormat.trimmed();

		s.setValue(QStringLiteral("VariableText/batchNameFormat"), customFormat);

	}



	// Confirm summary.

	QString namingDesc;

	if (useRowNumberOnly) namingDesc = QStringLiteral("row number");

	else if (useCustomFormat) namingDesc = QStringLiteral("format: %1").arg(customFormat);

	else namingDesc = nameChoice;

	const QString summary = QStringLiteral(

		"Rows: %1 of %2\nColumns: %3\nNaming: %4\n\nContinue?")

			.arg(rows.size())

			.arg(totalRowsBeforeFilters)

			.arg(headers.size())

			.arg(namingDesc);

	if (QMessageBox::question(this, QStringLiteral("Export Batch G-code (CSV)"), summary, QMessageBox::Yes | QMessageBox::No) != QMessageBox::Yes) {

		return;

	}



	QString suggested;

	if (currentPath_.trimmed().isEmpty()) {

		suggested = QDir::home().filePath(QStringLiteral("batch.gcode"));

	} else {

		const QFileInfo fi(currentPath_);

		const QString dir = fi.absolutePath();

		const QString base = fi.completeBaseName().trimmed().isEmpty() ? QStringLiteral("batch") : fi.completeBaseName();

		suggested = QDir(dir).filePath(QStringLiteral("%1_batch.gcode").arg(base));

	}

	const QString basePath = QFileDialog::getSaveFileName(this, QStringLiteral("Export Batch G-code (CSV)"), suggested, QStringLiteral("G-code (*.gcode *.nc);;All Files (*.*)"));

	if (basePath.trimmed().isEmpty()) return;

	const QFileInfo baseFi(basePath);

	const QString outDir = baseFi.absolutePath();

	const QString baseName = baseFi.completeBaseName().trimmed().isEmpty() ? QStringLiteral("batch") : baseFi.completeBaseName();

	const QString ext = baseFi.suffix().trimmed().isEmpty() ? QStringLiteral("gcode") : baseFi.suffix();



	const int rowsDigitsRaw = int(QString::number(rows.size()).size());

	const int rowsDigits = std::clamp(rowsDigitsRaw, 2, 6);

	int serialNext = std::max(0, varTextGlobalSerialNext_);

	int serialUsedTotal = 0;

	int exported = 0;

	QStringList warningsAll;

	QSet<QString> usedStems;



	auto buildDocForRow = [&](int rowIndex, const QHash<QString, QString> &rowMap, int *serialUsedOut) -> laserapp::SvgDocument {

		laserapp::SvgDocument doc = *structuredDoc_;

		int used = 0;

		for (int i = 0; i < doc.shapes.size(); ++i) {

			auto &sh = doc.shapes[i];

			if (sh.type != laserapp::SvgShapeType::Text) continue;

			if (!sh.varTextEnabled) continue;



			QString templ = sh.varTextTemplate.trimmed().isEmpty() ? sh.text : sh.varTextTemplate;

			templ.replace(QStringLiteral("{row}"), QString::number(rowIndex + 1));

			templ = applyCommonPlaceholders(templ, sh, doc, &rowMap);



			const bool wantsSerial = sh.varTextSerialEnabled && (templ.contains(QStringLiteral("{serial}")) || templ.contains(QStringLiteral("{n}")));

			if (wantsSerial) {

				const int digits = std::clamp(sh.varTextSerialDigits, 1, 12);

				const QString ns = padSerialValue(serialNext, digits);

				templ.replace(QStringLiteral("{serial}"), ns);

				templ.replace(QStringLiteral("{n}"), ns);

				serialNext += std::max(1, sh.varTextSerialStep);

				++used;

			}

			sh.text = templ;

		}

		if (serialUsedOut) *serialUsedOut = used;

		return doc;

	};



	for (int ri = 0; ri < rows.size(); ++ri) {

		int used = 0;

		laserapp::SvgDocument exportDoc = buildDocForRow(ri, rows[ri].m, &used);

		serialUsedTotal += used;

		laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, lastGcodeSettings_);

		if (!res.warnings.trimmed().isEmpty()) {

			warningsAll.push_back(QStringLiteral("Row %1: %2").arg(ri + 1).arg(res.warnings.trimmed()));

		}

		QString stem;

		if (useRowNumberOnly) {

			stem = QStringLiteral("%1_%2").arg(baseName, padSerialValue(ri + 1, rowsDigits));

		} else {

			QString raw;

			if (useCustomFormat) {

				raw = customFormat;

				raw.replace(QStringLiteral("{row}"), QString::number(ri + 1));

				for (auto it = rows[ri].m.begin(); it != rows[ri].m.end(); ++it) {

					raw.replace(QStringLiteral("{") + it.key() + QStringLiteral("}"), it.value());

				}

			} else {

				raw = rows[ri].m.value(nameChoice);

			}

			QString safe = sanitizeFileStem(raw);

			stem = QStringLiteral("%1_%2").arg(baseName, safe);

			if (usedStems.contains(stem)) {

				stem = QStringLiteral("%1_%2_%3").arg(baseName, safe, padSerialValue(ri + 1, rowsDigits));

			}

		}

		usedStems.insert(stem);

		const QString outPath = QDir(outDir).filePath(QStringLiteral("%1.%2").arg(stem, ext));

		if (QFile::exists(outPath)) {
			const auto answer = QMessageBox::question(this,
				QStringLiteral("File Already Exists"),
				QStringLiteral("The file already exists:\n%1\n\nOverwrite it?").arg(outPath),
				QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel);
			if (answer == QMessageBox::Cancel) return;
			if (answer == QMessageBox::No) continue;
		}

		QSaveFile outFile(outPath);

		if (!outFile.open(QIODevice::WriteOnly)) {

			QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Failed to write file:\n%1").arg(outPath));

			return;

		}

		const QByteArray bytes = res.gcode.toUtf8();

		if (outFile.write(bytes) != bytes.size() || !outFile.commit()) {

			QMessageBox::critical(this, QStringLiteral("Export Failed"), QStringLiteral("Failed while writing the file:\n%1").arg(outPath));

			return;

		}

		++exported;

	}



	if (serialUsedTotal > 0) {

		varTextGlobalSerialNext_ = serialNext;

		QSettings qs;

		qs.setValue(QStringLiteral("VariableText/serialNext"), varTextGlobalSerialNext_);

	}

	if (!warningsAll.isEmpty()) {

		QMessageBox::information(this, QStringLiteral("Export Batch G-code (CSV)"), QStringLiteral("Exported %1 file(s) with warnings:\n\n%2").arg(exported).arg(warningsAll.join("\n\n")));

	} else {

		statusBar()->showMessage(QStringLiteral("Exported %1 batch file(s).").arg(exported), 5000);

	}

}



QString MainWindow::generateGcodeOrWarn(QString *warningsOut, laserapp::PathOptimizationStats *statsOut) {

	if (!structuredDoc_.has_value() || structuredDoc_->shapes.isEmpty()) {

		if (warningsOut) {

			*warningsOut = "No structured shapes to export.";

		}

		return {};

	}

	int serialUsed = 0;

	laserapp::SvgDocument exportDoc = buildExportDocWithVariableText(&serialUsed);

	// Sync rotary settings before G-code generation.

	lastGcodeSettings_.rotaryEnabled = (machineSurfaceMode_ == MachineSurfaceMode::Rotary);

	lastGcodeSettings_.rotaryObjectDiameterMm = rotaryObjectDiameterMm_;

	lastGcodeSettings_.rotaryRollerDiameterMm = rotaryRollerDiameterMm_;

	lastGcodeSettings_.rotaryIsChuck = rotaryIsChuck_;

	lastGcodeSettings_.rotaryMirrorOutput = rotaryMirrorOutput_;

	lastGcodeSettings_.rotaryAxis = rotaryAxis_;

	// Sync cylinder correction settings
	lastGcodeSettings_.cylinderCorrectionEnabled = cylinderCorrectionEnabled_;
	lastGcodeSettings_.cylinderDiameterMm = cylinderCorrectionDiameterMm_;
	lastGcodeSettings_.cylinderCorrectionXAxis = cylinderCorrectionXAxis_;

	laserapp::GcodeResult res = laserapp::generateGrblLaserGcode(exportDoc, lastGcodeSettings_);

	if (warningsOut) {

		*warningsOut = res.warnings;

	}

	if (statsOut) {

		*statsOut = res.optimizationStats;

	}

	return res.gcode;

}

QStringList MainWindow::cleanGcodeLinesForQueue(const QString &programText) {

	QStringList lines = programText.split('\n');

	QStringList cleaned;

	cleaned.reserve(lines.size());

	for (QString line : lines) {

		line = line.trimmed();

		if (line.isEmpty()) continue;

		if (line.startsWith(';')) continue;

		const int sc = line.indexOf(';');

		if (sc >= 0) line = line.left(sc).trimmed();

		if (line.isEmpty()) continue;

		cleaned.push_back(line);

	}

	return cleaned;

}



void MainWindow::openGcodeAndProcess() {

	const QString path = QFileDialog::getOpenFileName(

		this,

		QStringLiteral("Open G-code"),

		QFileInfo(currentPath_).absolutePath(),

		QStringLiteral("G-code (*.gcode *.nc);;All Files (*.*)"));

	if (path.isEmpty()) {

		return;

	}

	QFile file(path);

	if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {

		QMessageBox::critical(this, QStringLiteral("Open G-code"), QStringLiteral("Failed to open file:\n%1").arg(path));

		return;

	}

	const QString gcode = QString::fromUtf8(file.readAll());

	if (gcode.trimmed().isEmpty()) {

		QMessageBox::information(this, QStringLiteral("Open G-code"), QStringLiteral("The selected file is empty."));

		return;

	}

	externalProcessGcode_ = gcode;

	externalProcessWarnings_.clear();

	lastGcodeSettings_.machineType = machineType_;

	processJob();

}



QString MainWindow::makeDryRunGcodeLaserOff(const QString &gcode, QString *notesOut) const {

	// Force all GRBL laser power words to S0. This keeps the same motion/path but prevents firing.

	QRegularExpression re(QStringLiteral("\\bS\\s*-?\\d+(?:\\.\\d+)?\\b"), QRegularExpression::CaseInsensitiveOption);

	QStringList lines = gcode.split(QChar('\n'));

	int changed = 0;

	for (QString &line : lines) {

		const QString trimmed = line.trimmed();

		if (trimmed.startsWith(QChar(';')) || trimmed.startsWith(QChar('('))) {

			continue;

		}

		// Avoid rewriting inline ';' comments.

		const int semi = line.indexOf(QChar(';'));

		QString codePart = (semi >= 0) ? line.left(semi) : line;

		QString commentPart = (semi >= 0) ? line.mid(semi) : QString();

		QRegularExpressionMatchIterator it = re.globalMatch(codePart);

		int lineMatches = 0;

		while (it.hasNext()) {

			it.next();

			lineMatches++;

		}

		if (lineMatches > 0) {

			changed += lineMatches;

			codePart.replace(re, QStringLiteral("S0"));

			line = codePart + commentPart;

		}

	}

	if (notesOut) {

		if (changed <= 0) {

			*notesOut = QStringLiteral("Dry run: no S power words found; queuing as-is.");

		} else {

			*notesOut = QStringLiteral("Dry run: forced %1 power words to S0.").arg(changed);

		}

	}

	QString out = lines.join(QChar('\n'));

	if (!out.endsWith(QChar('\n'))) out += QChar('\n');



	// Belt-and-suspenders: explicitly command laser/spindle off at the start.

	bool hasLeadingM5 = false;

	{

		QStringList checkLines = out.split(QChar('\n'));

		for (const QString &ln : checkLines) {

			const QString t = ln.trimmed();

			if (t.isEmpty()) continue;

			if (t.startsWith(QChar(';')) || t.startsWith(QChar('('))) continue;

			hasLeadingM5 = t.startsWith(QStringLiteral("M5"), Qt::CaseInsensitive);

			break;

		}

	}

	if (!hasLeadingM5) {

		out.prepend(QStringLiteral("M5\n"));

		if (notesOut && !notesOut->trimmed().isEmpty()) {

			*notesOut = notesOut->trimmed() + QStringLiteral("  (Prepended M5.)");

		} else if (notesOut) {

			*notesOut = QStringLiteral("Prepended M5.");

		}

	}

	return out;

}
