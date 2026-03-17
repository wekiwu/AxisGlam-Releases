#pragma once
// Copyright (c) 2024-2026 AxisGlam. All rights reserved.

#ifdef LASERAPP_USE_QT_QML

#include <QDialog>
#include <QJsonObject>
#include <QMap>
#include "js_generator_canvas.h"
#include "svg_structured.h"

class QPlainTextEdit;
class QLabel;
class QDoubleSpinBox;
class QPushButton;
class QScrollArea;
class QFormLayout;
class QSplitter;
class QComboBox;

namespace laserapp {

class JsGeneratorDialog : public QDialog {
    Q_OBJECT
public:
    explicit JsGeneratorDialog(QWidget *parent = nullptr);

signals:
    /// Emitted when user clicks "Insert into Document".
    /// Caller is responsible for adding shapes to the document via undo command.
    void shapesGenerated(const QVector<laserapp::SvgShape> &shapes);

private slots:
    void onScriptChanged();
    void onExportSvg();
    void onAnimateToggled();
    void onTemplateChanged(int index);
    void onInsert();
    void onParamsDeclared(const QJsonObject &defs);
    void onError(const QString &msg);
    void onDrawReady(bool ok);

private:
    // UI builders
    QWidget *buildToolbar();
    QWidget *buildLeftPanel();
    QWidget *buildCompartment(const QString &title, QWidget *content, bool open);
    QWidget *buildScriptSection();
    QWidget *buildParamsSection();
    QWidget *buildConsoleSection();

    void rebuildParamControls(const QJsonObject &defs);
    QVector<SvgShape> extractShapes() const;

    // Widgets
    JsCanvasWidget  *canvas_         = nullptr;
    QPlainTextEdit  *editor_         = nullptr;
    QPushButton     *animBtn_        = nullptr;
    QPushButton     *insertBtn_      = nullptr;
    QLabel          *statusLabel_    = nullptr;
    QDoubleSpinBox  *wSpin_          = nullptr;
    QDoubleSpinBox  *hSpin_          = nullptr;
    QWidget         *paramsContent_  = nullptr;
    QFormLayout     *paramsLayout_   = nullptr;
    QPlainTextEdit  *consoleOut_     = nullptr;

    // Session persistence — canvas size and param values survive dialog close/reopen.
    QComboBox              *tmplBox_            = nullptr;
    int                     currentTemplateIdx_ = 0;
    QMap<QString, QWidget*> paramWidgets_;   // paramKey → control widget
    void restoreParamsFromSettings();

    QJsonObject      paramDefs_;
};

} // namespace laserapp

#endif // LASERAPP_USE_QT_QML
