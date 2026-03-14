// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QDialog>

class MainWindow;
class DesignScriptEngine;
class QPlainTextEdit;
class QPushButton;
class QLabel;

/// Floating script editor dialog.
/// Contains a JS code editor, run controls, and an output console.
/// The dialog persists across invocations so the user can iterate quickly.
class ScriptEditorDialog : public QDialog {
    Q_OBJECT
public:
    explicit ScriptEditorDialog(MainWindow *parent);

public slots:
    void onRun();

protected:
    void closeEvent(QCloseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private slots:
    void onOpen();
    void onSave();
    void onClearOutput();
    void onOutputLine(const QString &text);
    void onScriptFinished(bool ok, const QString &error);

private:
    void buildUi();
    void setRunning(bool running);
    void loadSettings();
    void saveSettings();

    QPlainTextEdit *editor_      = nullptr;
    QPlainTextEdit *output_      = nullptr;
    QPushButton    *runBtn_      = nullptr;
    QLabel         *statusLabel_ = nullptr;
    DesignScriptEngine *engine_  = nullptr;

    QString lastSavedPath_;
    bool    running_ = false;
};
