// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include <QPlainTextEdit>
#include "script_editor_dialog.h"
#include "js_scripting_engine.h"
#include "mainwindow.h"

static const char *kApiReference = R"js(// AxisGlam JS Scripting — API Reference
// ─────────────────────────────────────────────────────────
//  axisglam.documentWidth()                           → number (mm)
//  axisglam.documentHeight()                          → number (mm)
//  axisglam.layerCount()                              → number
//  axisglam.layerName(i)                              → string
//  axisglam.layerColor(i)                             → "#rrggbb"
//  axisglam.shapeCount()                              → number
//  axisglam.shapeAt(i)                                → {type, x, y, width, height, …}
//
//  axisglam.addRect(x, y, w, h [, layerIndex])
//  axisglam.addCircle(cx, cy, r [, layerIndex])
//  axisglam.addEllipse(cx, cy, rx, ry [, layerIndex])
//  axisglam.addLine(x1, y1, x2, y2 [, layerIndex])
//  axisglam.addPath(svgD [, layerIndex])              SVG path 'd' string
//  axisglam.addText(x, y, text [, fontSize, layerIndex])
//
//  axisglam.translateShape(i, dx, dy)
//  axisglam.deleteShape(i)
//  axisglam.duplicateShape(i)
//
//  log(msg)   /  print(msg)   — write to output console
//  alert(msg)                 — show a dialog
// ─────────────────────────────────────────────────────────
// Example: draw a 10×10 grid of 5mm circles on layer 0
var cols = 10, rows = 10, spacing = 10, r = 2.5;
for (var row = 0; row < rows; row++) {
    for (var col = 0; col < cols; col++) {
        axisglam.addCircle(col * spacing + spacing/2,
                           row * spacing + spacing/2, r, 0);
    }
}
log("Done: " + (cols*rows) + " circles added.");
)js";

// ─── ScriptEditorDialog ──────────────────────────────────────────────────────

ScriptEditorDialog::ScriptEditorDialog(MainWindow *parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("JS Script Editor"));
    setWindowFlags(Qt::Window | Qt::WindowMinMaxButtonsHint | Qt::WindowCloseButtonHint);
    setAttribute(Qt::WA_DeleteOnClose, false); // reuse across invocations

    engine_ = new DesignScriptEngine(parent, this);
    connect(engine_, &DesignScriptEngine::outputLine,
            this,    &ScriptEditorDialog::onOutputLine);
    connect(engine_, &DesignScriptEngine::scriptFinished,
            this,    &ScriptEditorDialog::onScriptFinished);

    buildUi();
    loadSettings();

    if (editor_->toPlainText().trimmed().isEmpty())
        editor_->setPlainText(QString::fromUtf8(kApiReference));
}

void ScriptEditorDialog::buildUi() {
    // ── fonts ──
    QFont monoFont(QStringLiteral("Consolas"));
    if (!monoFont.exactMatch()) {
        monoFont = QFont(QStringLiteral("Courier New"));
    }
    monoFont.setPointSize(10);

    // ── editor ──
    editor_ = new QPlainTextEdit(this);
    editor_->setFont(monoFont);
    editor_->setTabStopDistance(28); // ~4 spaces at 10pt Consolas
    editor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    editor_->setPlaceholderText(QStringLiteral("Write JavaScript here…"));

    // ── output ──
    output_ = new QPlainTextEdit(this);
    output_->setFont(monoFont);
    output_->setReadOnly(true);
    output_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    output_->setMaximumBlockCount(2000);
    output_->setPlaceholderText(QStringLiteral("Script output appears here…"));

    // ── splitter (editor top, output bottom) ──
    auto *splitter = new QSplitter(Qt::Vertical, this);
    splitter->addWidget(editor_);
    splitter->addWidget(output_);
    splitter->setSizes({420, 160});

    // ── toolbar ──
    runBtn_ = new QPushButton(QStringLiteral("\u25B6  Run"), this);
    runBtn_->setToolTip(QStringLiteral("Run script (Ctrl+Return)"));
    runBtn_->setMinimumWidth(90);
    runBtn_->setDefault(true);

    auto *openBtn  = new QPushButton(QStringLiteral("Open…"),  this);
    auto *saveBtn  = new QPushButton(QStringLiteral("Save…"),  this);
    auto *clearBtn = new QPushButton(QStringLiteral("Clear Output"), this);

    connect(runBtn_,  &QPushButton::clicked, this, &ScriptEditorDialog::onRun);
    connect(openBtn,  &QPushButton::clicked, this, &ScriptEditorDialog::onOpen);
    connect(saveBtn,  &QPushButton::clicked, this, &ScriptEditorDialog::onSave);
    connect(clearBtn, &QPushButton::clicked, this, &ScriptEditorDialog::onClearOutput);

    // ── status label ──
    statusLabel_ = new QLabel(QStringLiteral("Ready"), this);
    statusLabel_->setStyleSheet(QStringLiteral("color: #94a3b8; font-size: 11px;"));

    auto *toolRow = new QHBoxLayout;
    toolRow->setSpacing(6);
    toolRow->addWidget(runBtn_);
    toolRow->addWidget(openBtn);
    toolRow->addWidget(saveBtn);
    toolRow->addWidget(clearBtn);
    toolRow->addStretch();
    toolRow->addWidget(statusLabel_);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 8, 8, 8);
    root->setSpacing(6);
    root->addLayout(toolRow);
    root->addWidget(splitter, 1);

    resize(900, 620);
}

void ScriptEditorDialog::onRun() {
    if (running_) return;
    output_->appendPlainText(QStringLiteral("─── Running script ───────────────────────────"));
    setRunning(true);
    engine_->runScript(editor_->toPlainText());
}

void ScriptEditorDialog::onOpen() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("Open Script"),
        lastSavedPath_.isEmpty()
            ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
            : QFileInfo(lastSavedPath_).absolutePath(),
        QStringLiteral("JavaScript Files (*.js);;All Files (*)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Open Script"),
                             QStringLiteral("Could not open: ") + path);
        return;
    }
    editor_->setPlainText(QString::fromUtf8(f.readAll()));
    lastSavedPath_ = path;
    statusLabel_->setText(QFileInfo(path).fileName());
}

void ScriptEditorDialog::onSave() {
    const QString path = QFileDialog::getSaveFileName(
        this,
        QStringLiteral("Save Script"),
        lastSavedPath_.isEmpty()
            ? QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + QStringLiteral("/script.js")
            : lastSavedPath_,
        QStringLiteral("JavaScript Files (*.js);;All Files (*)"));
    if (path.isEmpty()) return;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, QStringLiteral("Save Script"),
                             QStringLiteral("Could not save: ") + path);
        return;
    }
    f.write(editor_->toPlainText().toUtf8());
    if (!f.commit()) {
        QMessageBox::warning(this, QStringLiteral("Save Script"),
                             QStringLiteral("Write failed: ") + path);
        return;
    }
    lastSavedPath_ = path;
    statusLabel_->setText(QStringLiteral("Saved \u2014 ") + QFileInfo(path).fileName());
}

void ScriptEditorDialog::onClearOutput() {
    output_->clear();
}

void ScriptEditorDialog::onOutputLine(const QString &text) {
    output_->appendPlainText(text);
    // Scroll to bottom.
    auto *bar = output_->verticalScrollBar();
    bar->setValue(bar->maximum());
}

void ScriptEditorDialog::onScriptFinished(bool ok, const QString &error) {
    setRunning(false);
    if (ok) {
        statusLabel_->setText(QStringLiteral("Done"));
        output_->appendPlainText(QStringLiteral("─── Finished ─────────────────────────────────"));
    } else {
        statusLabel_->setText(QStringLiteral("Error"));
        if (!error.isEmpty())
            output_->appendPlainText(QStringLiteral("─── Error: ") + error + QStringLiteral(" ─────"));
    }
}

void ScriptEditorDialog::setRunning(bool running) {
    running_ = running;
    runBtn_->setEnabled(!running);
    runBtn_->setText(running ? QStringLiteral("\u25B6  Running…") : QStringLiteral("\u25B6  Run"));
    if (running) statusLabel_->setText(QStringLiteral("Running…"));
}

void ScriptEditorDialog::loadSettings() {
    QSettings s;
    s.beginGroup(QStringLiteral("ScriptEditor"));
    const QByteArray geo = s.value(QStringLiteral("geometry")).toByteArray();
    if (!geo.isEmpty()) restoreGeometry(geo);
    const QString code = s.value(QStringLiteral("lastCode")).toString();
    if (!code.isEmpty()) editor_->setPlainText(code);
    lastSavedPath_ = s.value(QStringLiteral("lastPath")).toString();
    s.endGroup();
}

void ScriptEditorDialog::saveSettings() {
    QSettings s;
    s.beginGroup(QStringLiteral("ScriptEditor"));
    s.setValue(QStringLiteral("geometry"), saveGeometry());
    s.setValue(QStringLiteral("lastCode"),  editor_->toPlainText());
    s.setValue(QStringLiteral("lastPath"),  lastSavedPath_);
    s.endGroup();
}

void ScriptEditorDialog::closeEvent(QCloseEvent *event) {
    saveSettings();
    QDialog::closeEvent(event);
}

void ScriptEditorDialog::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Return
        && (event->modifiers() & Qt::ControlModifier)) {
        onRun();
        return;
    }
    QDialog::keyPressEvent(event);
}
