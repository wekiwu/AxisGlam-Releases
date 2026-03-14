// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <memory>
#include <QObject>
#include <QString>
#include <QVariantMap>

namespace laserapp { struct SvgDocument; }
class MainWindow;

/// Qt QObject bridge exposed to QJSEngine as the global "axisglam" object.
/// All Q_INVOKABLE methods are accessible from JavaScript scripts.
///
/// API reference:
///   axisglam.documentWidth()                           → number (mm)
///   axisglam.documentHeight()                          → number (mm)
///   axisglam.layerCount()                              → number
///   axisglam.layerName(i)                              → string
///   axisglam.layerColor(i)                             → string ("#rrggbb")
///   axisglam.shapeCount()                              → number
///   axisglam.shapeAt(i)                                → object {type, x, y, width, height, ...}
///   axisglam.addRect(x, y, w, h [, layerIndex])        → void
///   axisglam.addCircle(cx, cy, r [, layerIndex])       → void
///   axisglam.addEllipse(cx, cy, rx, ry [, layerIndex]) → void
///   axisglam.addLine(x1, y1, x2, y2 [, layerIndex])   → void
///   axisglam.addPath(svgD [, layerIndex])              → void  (SVG path 'd' string)
///   axisglam.addText(x, y, text [, fontSize, layerIndex]) → void
///   axisglam.translateShape(i, dx, dy)                 → void
///   axisglam.deleteShape(i)                            → void
///   axisglam.duplicateShape(i)                         → void
///   axisglam.log(msg)                                  → void
///   axisglam.alert(msg)                                → void
class DesignScriptBridge : public QObject {
    Q_OBJECT
public:
    explicit DesignScriptBridge(MainWindow *mw,
                                const laserapp::SvgDocument &startDoc,
                                QObject *parent = nullptr);
    ~DesignScriptBridge() override;

    // Document
    Q_INVOKABLE double  documentWidth()  const;
    Q_INVOKABLE double  documentHeight() const;

    // Layers
    Q_INVOKABLE int     layerCount()     const;
    Q_INVOKABLE QString layerName(int i) const;
    Q_INVOKABLE QString layerColor(int i) const;

    // Shapes — read
    Q_INVOKABLE int         shapeCount()     const;
    Q_INVOKABLE QVariantMap shapeAt(int i)   const;

    // Shapes — add
    Q_INVOKABLE void addRect(double x, double y, double w, double h, int layerIndex = 0);
    Q_INVOKABLE void addCircle(double cx, double cy, double r, int layerIndex = 0);
    Q_INVOKABLE void addEllipse(double cx, double cy, double rx, double ry, int layerIndex = 0);
    Q_INVOKABLE void addLine(double x1, double y1, double x2, double y2, int layerIndex = 0);
    Q_INVOKABLE void addPath(const QString &svgD, int layerIndex = 0);
    Q_INVOKABLE void addText(double x, double y, const QString &text,
                             double fontSize = 24.0, int layerIndex = 0);

    // Shapes — modify
    Q_INVOKABLE void translateShape(int i, double dx, double dy);
    Q_INVOKABLE void deleteShape(int i);
    Q_INVOKABLE void duplicateShape(int i);

    // UI helpers
    Q_INVOKABLE void log(const QString &msg);
    Q_INVOKABLE void alert(const QString &msg);

    bool hasChanges() const { return dirty_; }
    const laserapp::SvgDocument &resultDocument() const;

signals:
    void outputLine(const QString &text);

private:
    MainWindow *mainWindow_;
    // Mutable working copy — all script mutations accumulate here.
    // Use a pointer-to-impl to avoid including svg_structured.h in this header.
    struct Impl;
    std::unique_ptr<Impl> impl_;
    bool dirty_ = false;
};

/// Manages the QJSEngine lifecycle, injects DesignScriptBridge, and evaluates scripts.
/// A fresh engine is created per execution to guarantee a clean global scope.
class DesignScriptEngine : public QObject {
    Q_OBJECT
public:
    explicit DesignScriptEngine(MainWindow *mw, QObject *parent = nullptr);
    ~DesignScriptEngine() override = default;

    void runScript(const QString &code);

signals:
    void outputLine(const QString &text);
    void scriptFinished(bool ok, const QString &error);

private:
    MainWindow *mainWindow_;
};
