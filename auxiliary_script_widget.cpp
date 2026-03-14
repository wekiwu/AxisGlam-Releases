// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "auxiliary_script_widget.h"
#include "aux_script_engine.h"

#include <QComboBox>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>
#include <QVBoxLayout>

// ─── Styles ─────────────────────────────────────────────────────────────────

static const char *kEditorStyle =
	"QPlainTextEdit { "
	"  color: rgba(200, 230, 210, 0.92); "
	"  background: rgba(0, 0, 0, 0.4); "
	"  border: 1px solid rgba(100, 200, 140, 0.2); "
	"  border-radius: 4px; "
	"  font-size: 11px; "
	"  padding: 4px; "
	"  selection-background-color: rgba(100, 200, 140, 0.3); "
	"} "
	"QScrollBar:vertical { width: 5px; background: transparent; } "
	"QScrollBar::handle:vertical { background: rgba(100,200,140,0.3); border-radius: 2px; } "
	"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }";

static const char *kConsoleStyle =
	"QPlainTextEdit { "
	"  color: rgba(100, 200, 140, 0.85); "
	"  background: rgba(0, 0, 0, 0.5); "
	"  border: 1px solid rgba(100, 200, 140, 0.15); "
	"  border-radius: 4px; "
	"  font-size: 10px; "
	"  padding: 4px; "
	"  selection-background-color: rgba(100, 200, 140, 0.25); "
	"} "
	"QScrollBar:vertical { width: 5px; background: transparent; } "
	"QScrollBar::handle:vertical { background: rgba(100,200,140,0.25); border-radius: 2px; } "
	"QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }";

static const char *kScriptBtnStyle =
	"QPushButton { "
	"  color: rgba(200, 220, 200, 0.9); "
	"  background: rgba(100, 200, 140, 0.12); "
	"  border: 1px solid rgba(100, 200, 140, 0.25); "
	"  border-radius: 4px; "
	"  padding: 4px 10px; "
	"  font-size: 10px; "
	"  font-weight: 600; "
	"} "
	"QPushButton:hover { "
	"  background: rgba(100, 200, 140, 0.22); "
	"  border: 1px solid rgba(100, 200, 140, 0.4); "
	"  color: #fff; "
	"} "
	"QPushButton:pressed { "
	"  background: rgba(100, 200, 140, 0.3); "
	"} "
	"QPushButton:disabled { "
	"  color: rgba(200, 220, 200, 0.3); "
	"  background: rgba(100, 200, 140, 0.05); "
	"  border: 1px solid rgba(100, 200, 140, 0.1); "
	"}";

// ─── Script Templates ────────────────────────────────────────────────────

static const char *kTemplateBlinkTest =
	"// Blink Test — toggles pin 13 to verify connection\n"
	"print('Blink test starting...');\n"
	"for (var i = 0; i < 5; i++) {\n"
	"    digitalWrite(13, 1);\n"
	"    delay(500);\n"
	"    digitalWrite(13, 0);\n"
	"    delay(500);\n"
	"}\n"
	"print('Blink test done.');";

static const char *kTemplateAirAssist =
	"// Air Assist Relay — turn relay on pin 8 on/off\n"
	"// Use with event bindings for job_start / job_end\n"
	"var RELAY_PIN = 8;\n"
	"\n"
	"// Turn on relay\n"
	"digitalWrite(RELAY_PIN, 1);\n"
	"print('Air assist ON (pin ' + RELAY_PIN + ')');\n"
	"\n"
	"// To turn off, change to:\n"
	"// digitalWrite(RELAY_PIN, 0);\n"
	"// print('Air assist OFF');";

static const char *kTemplateConveyorCycle =
	"// Conveyor Cycle — advance material, wait, then stop\n"
	"var WAIT_SECONDS = 3;\n"
	"\n"
	"conveyorSpeed(180);\n"
	"conveyorStart();\n"
	"print('Conveyor running...');\n"
	"delay(WAIT_SECONDS * 1000);\n"
	"conveyorStop();\n"
	"print('Conveyor stopped after ' + WAIT_SECONDS + 's');";

static const char *kTemplateCooldownDelay =
	"// Cooldown Delay — keep exhaust fan running after job\n"
	"// Bind to job_end event\n"
	"var EXHAUST_PIN = 7;\n"
	"var COOLDOWN_SECS = 30;\n"
	"\n"
	"print('Cooldown: exhaust fan stays on for ' + COOLDOWN_SECS + 's');\n"
	"digitalWrite(EXHAUST_PIN, 1);\n"
	"delay(COOLDOWN_SECS * 1000);\n"
	"digitalWrite(EXHAUST_PIN, 0);\n"
	"print('Cooldown complete, exhaust off.');";

static const char *kTemplateSafetyCheck =
	"// Safety Check — read switch/sensor and report status\n"
	"var DOOR_PIN = 2;\n"
	"var WATER_PIN = 3;\n"
	"\n"
	"var door = digitalRead(DOOR_PIN);\n"
	"var water = digitalRead(WATER_PIN);\n"
	"\n"
	"print('Door switch (D' + DOOR_PIN + '): ' + (door ? 'CLOSED' : 'OPEN'));\n"
	"print('Water flow  (D' + WATER_PIN + '): ' + (water ? 'OK' : 'NO FLOW'));\n"
	"\n"
	"if (!door || !water) {\n"
	"    print('WARNING: Safety check failed!');\n"
	"} else {\n"
	"    print('All safety checks passed.');\n"
	"}";

// ─── Syntax Highlighter ────────────────────────────────────────────────────

class JsSyntaxHighlighter : public QSyntaxHighlighter {
public:
	explicit JsSyntaxHighlighter(QTextDocument *parent)
		: QSyntaxHighlighter(parent)
	{
		// Keywords — green bold
		QTextCharFormat kwFmt;
		kwFmt.setForeground(QColor(100, 200, 140));
		kwFmt.setFontWeight(QFont::Bold);
		const QStringList keywords = {
			QStringLiteral("\\bvar\\b"), QStringLiteral("\\blet\\b"),
			QStringLiteral("\\bconst\\b"), QStringLiteral("\\bfunction\\b"),
			QStringLiteral("\\bif\\b"), QStringLiteral("\\belse\\b"),
			QStringLiteral("\\bfor\\b"), QStringLiteral("\\bwhile\\b"),
			QStringLiteral("\\bdo\\b"), QStringLiteral("\\breturn\\b"),
			QStringLiteral("\\btrue\\b"), QStringLiteral("\\bfalse\\b"),
			QStringLiteral("\\bnull\\b"), QStringLiteral("\\bundefined\\b"),
			QStringLiteral("\\bnew\\b"), QStringLiteral("\\bthis\\b"),
			QStringLiteral("\\btypeof\\b"), QStringLiteral("\\bswitch\\b"),
			QStringLiteral("\\bcase\\b"), QStringLiteral("\\bbreak\\b"),
			QStringLiteral("\\bcontinue\\b"), QStringLiteral("\\btry\\b"),
			QStringLiteral("\\bcatch\\b"), QStringLiteral("\\bthrow\\b"),
		};
		for (const QString &pat : keywords) {
			rules_.append({QRegularExpression(pat), kwFmt});
		}

		// API calls — bright green
		QTextCharFormat apiFmt;
		apiFmt.setForeground(QColor(140, 230, 170));
		apiFmt.setFontWeight(QFont::Bold);
		const QStringList apiFuncs = {
			QStringLiteral("\\bdigitalWrite\\b"), QStringLiteral("\\bdigitalRead\\b"),
			QStringLiteral("\\banalogRead\\b"), QStringLiteral("\\bsetPwm\\b"),
			QStringLiteral("\\bsetServo\\b"), QStringLiteral("\\bsendCommand\\b"),
			QStringLiteral("\\bdelay\\b"), QStringLiteral("\\bprint\\b"),
			QStringLiteral("\\bconveyorStart\\b"), QStringLiteral("\\bconveyorStop\\b"),
			QStringLiteral("\\bconveyorSpeed\\b"), QStringLiteral("\\bconveyorDir\\b"),
			QStringLiteral("\\baux\\b"),
		};
		for (const QString &pat : apiFuncs) {
			rules_.append({QRegularExpression(pat), apiFmt});
		}

		// Numbers — cyan
		QTextCharFormat numFmt;
		numFmt.setForeground(QColor(120, 210, 230));
		rules_.append({QRegularExpression(QStringLiteral("\\b\\d+\\.?\\d*\\b")), numFmt});

		// Strings (double/single/backtick) — yellow
		QTextCharFormat strFmt;
		strFmt.setForeground(QColor(220, 200, 120));
		rules_.append({QRegularExpression(QStringLiteral("\"[^\"]*\"")), strFmt});
		rules_.append({QRegularExpression(QStringLiteral("'[^']*'")), strFmt});
		rules_.append({QRegularExpression(QStringLiteral("`[^`]*`")), strFmt});

		// Single-line comments — gray
		commentFmt_.setForeground(QColor(120, 140, 130, 160));
		commentFmt_.setFontItalic(true);
		rules_.append({QRegularExpression(QStringLiteral("//[^\\n]*")), commentFmt_});

		// Multi-line comment delimiters
		commentStartExpr_ = QRegularExpression(QStringLiteral("/\\*"));
		commentEndExpr_ = QRegularExpression(QStringLiteral("\\*/"));
	}

protected:
	void highlightBlock(const QString &text) override {
		// Apply single-line rules
		for (const auto &rule : rules_) {
			QRegularExpressionMatchIterator it = rule.pattern.globalMatch(text);
			while (it.hasNext()) {
				QRegularExpressionMatch match = it.next();
				setFormat(match.capturedStart(), match.capturedLength(), rule.format);
			}
		}

		// Multi-line comments
		setCurrentBlockState(0);
		int startIndex = 0;
		if (previousBlockState() != 1) {
			QRegularExpressionMatch startMatch = commentStartExpr_.match(text);
			startIndex = startMatch.hasMatch() ? startMatch.capturedStart() : -1;
		}

		while (startIndex >= 0) {
			QRegularExpressionMatch endMatch = commentEndExpr_.match(text, startIndex + 2);
			int commentLength;
			if (!endMatch.hasMatch()) {
				setCurrentBlockState(1);
				commentLength = text.length() - startIndex;
			} else {
				commentLength = endMatch.capturedEnd() - startIndex;
			}
			setFormat(startIndex, commentLength, commentFmt_);
			QRegularExpressionMatch nextStart = commentStartExpr_.match(text, startIndex + commentLength);
			startIndex = nextStart.hasMatch() ? nextStart.capturedStart() : -1;
		}
	}

private:
	struct HighlightRule {
		QRegularExpression pattern;
		QTextCharFormat format;
	};
	QVector<HighlightRule> rules_;
	QTextCharFormat commentFmt_;
	QRegularExpression commentStartExpr_;
	QRegularExpression commentEndExpr_;
};

// ─── AuxiliaryScriptWidget ─────────────────────────────────────────────────

AuxiliaryScriptWidget::AuxiliaryScriptWidget(AuxScriptEngine *engine, QWidget *parent)
	: QWidget(parent)
	, engine_(engine)
{
	setAttribute(Qt::WA_StyledBackground, true);
	setStyleSheet(QStringLiteral("background: transparent;"));

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);

	// Template selector
	templateCombo_ = new QComboBox(this);
	templateCombo_->setStyleSheet(
		QStringLiteral("QComboBox { color: rgba(200,220,200,0.8); "
			"background: rgba(0,0,0,0.2); border: 1px solid rgba(100,200,140,0.25); "
			"border-radius: 3px; padding: 2px 6px; font-size: 10px; } "
			"QComboBox::drop-down { border: none; } "
			"QComboBox QAbstractItemView { color: rgba(200,220,200,0.9); "
			"background: rgba(30,30,30,0.95); border: 1px solid rgba(100,200,140,0.3); }"));
	templateCombo_->addItem(QStringLiteral("-- Templates --"));
	templateCombo_->addItem(QStringLiteral("Blink Test"));
	templateCombo_->addItem(QStringLiteral("Air Assist Relay"));
	templateCombo_->addItem(QStringLiteral("Conveyor Cycle"));
	templateCombo_->addItem(QStringLiteral("Cooldown Delay"));
	templateCombo_->addItem(QStringLiteral("Safety Check"));
	layout->addWidget(templateCombo_);
	connect(templateCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged),
			this, &AuxiliaryScriptWidget::onTemplateSelected);

	// Code editor
	editor_ = new QPlainTextEdit(this);
	editor_->setStyleSheet(QLatin1String(kEditorStyle));
	editor_->setMinimumHeight(100);
	editor_->setMaximumHeight(180);
	editor_->setTabStopDistance(24.0);
	QFont monoFont(QStringLiteral("Consolas, Courier New, monospace"));
	monoFont.setPointSize(9);
	monoFont.setStyleHint(QFont::Monospace);
	editor_->setFont(monoFont);
	editor_->setPlaceholderText(QStringLiteral("// Write your script here\ndigitalWrite(13, 1);\ndelay(1000);\ndigitalWrite(13, 0);"));

	// Apply syntax highlighter
	new JsSyntaxHighlighter(editor_->document());

	layout->addWidget(editor_);

	// Button row
	auto *btnLayout = new QHBoxLayout;
	btnLayout->setSpacing(4);

	runBtn_ = new QPushButton(QStringLiteral("Run"), this);
	runBtn_->setStyleSheet(QLatin1String(kScriptBtnStyle));
	runBtn_->setCursor(Qt::PointingHandCursor);
	btnLayout->addWidget(runBtn_);

	stopBtn_ = new QPushButton(QStringLiteral("Stop"), this);
	stopBtn_->setStyleSheet(QLatin1String(kScriptBtnStyle));
	stopBtn_->setCursor(Qt::PointingHandCursor);
	stopBtn_->setEnabled(false);
	btnLayout->addWidget(stopBtn_);

	clearBtn_ = new QPushButton(QStringLiteral("Clear"), this);
	clearBtn_->setStyleSheet(QLatin1String(kScriptBtnStyle));
	clearBtn_->setCursor(Qt::PointingHandCursor);
	btnLayout->addWidget(clearBtn_);

	btnLayout->addStretch();
	layout->addLayout(btnLayout);

	// Console output
	console_ = new QPlainTextEdit(this);
	console_->setStyleSheet(QLatin1String(kConsoleStyle));
	console_->setReadOnly(true);
	console_->setMinimumHeight(60);
	console_->setMaximumHeight(120);
	QFont consoleMono(QStringLiteral("Consolas, Courier New, monospace"));
	consoleMono.setPointSize(8);
	consoleMono.setStyleHint(QFont::Monospace);
	console_->setFont(consoleMono);
	console_->setPlaceholderText(QStringLiteral("Console output..."));
	layout->addWidget(console_);

	// Connections
	connect(runBtn_, &QPushButton::clicked, this, &AuxiliaryScriptWidget::onRun);
	connect(stopBtn_, &QPushButton::clicked, this, &AuxiliaryScriptWidget::onStop);
	connect(clearBtn_, &QPushButton::clicked, this, &AuxiliaryScriptWidget::onClearConsole);

	connect(engine_, &AuxScriptEngine::outputLine, this, &AuxiliaryScriptWidget::onOutputLine);
	connect(engine_, &AuxScriptEngine::scriptFinished, this, &AuxiliaryScriptWidget::onScriptFinished);
}

QString AuxiliaryScriptWidget::scriptText() const {
	return editor_->toPlainText();
}

void AuxiliaryScriptWidget::setScriptText(const QString &text) {
	editor_->setPlainText(text);
}

void AuxiliaryScriptWidget::onRun() {
	if (engine_->isRunning()) return;

	const QString script = editor_->toPlainText().trimmed();
	if (script.isEmpty()) return;

	// Save script to engine for persistence
	engine_->setScript(script);

	runBtn_->setEnabled(false);
	stopBtn_->setEnabled(true);

	// Use first device (index 0) by default
	engine_->runScript(script, 0);
}

void AuxiliaryScriptWidget::onStop() {
	engine_->stopScript();
}

void AuxiliaryScriptWidget::onClearConsole() {
	console_->clear();
}

void AuxiliaryScriptWidget::onOutputLine(const QString &text) {
	console_->appendPlainText(text);
}

void AuxiliaryScriptWidget::onScriptFinished(bool success, const QString &error) {
	Q_UNUSED(success);
	Q_UNUSED(error);
	runBtn_->setEnabled(true);
	stopBtn_->setEnabled(false);
}

void AuxiliaryScriptWidget::onTemplateSelected(int index) {
	const char *script = nullptr;
	switch (index) {
	case 1: script = kTemplateBlinkTest; break;
	case 2: script = kTemplateAirAssist; break;
	case 3: script = kTemplateConveyorCycle; break;
	case 4: script = kTemplateCooldownDelay; break;
	case 5: script = kTemplateSafetyCheck; break;
	default: return;
	}
	editor_->setPlainText(QLatin1String(script));
	templateCombo_->blockSignals(true);
	templateCombo_->setCurrentIndex(0);
	templateCombo_->blockSignals(false);
}
