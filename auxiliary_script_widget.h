#pragma once

#include <QWidget>

class AuxScriptEngine;
class QPlainTextEdit;
class QPushButton;

/// Script editor widget with a code editor, run/stop/clear buttons, and a
/// console output pane.  Embedded inside the SCRIPTING section of the
/// AuxiliaryCompartment.
class AuxiliaryScriptWidget : public QWidget {
	Q_OBJECT
public:
	explicit AuxiliaryScriptWidget(AuxScriptEngine *engine, QWidget *parent = nullptr);

	QString scriptText() const;
	void setScriptText(const QString &text);

private slots:
	void onRun();
	void onStop();
	void onClearConsole();
	void onOutputLine(const QString &text);
	void onScriptFinished(bool success, const QString &error);

private:
	AuxScriptEngine *engine_;
	QPlainTextEdit *editor_;
	QPlainTextEdit *console_;
	QPushButton *runBtn_;
	QPushButton *stopBtn_;
	QPushButton *clearBtn_;
};
