// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#ifdef LASERAPP_USE_QT_QML

#include <QHash>
#include <QJSEngine>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QVector>
#include <functional>

namespace laserapp {

struct SvgDocument;

// ═══════════════════════════════════════════════════════════════
//  FeatureScript Engine — user-programmable parametric features
//    (Onshape FeatureScript equivalent)
// ═══════════════════════════════════════════════════════════════

/// Parameter type for feature definitions.
enum class FeatureParamType {
    Number,
    Length,
    Angle,
    Boolean,
    String,
    Enum,
    Point2D,
    Vector3D
};

/// Single parameter in a feature definition.
struct FeatureParam {
    QString       name;
    QString       label;       ///< Human-readable label for UI
    FeatureParamType type = FeatureParamType::Number;
    QVariant      defaultValue;
    QVariant      minValue;
    QVariant      maxValue;
    QStringList   enumValues;  ///< Valid values when type == Enum
    QString       description;

    QJsonObject toJson() const;
    static FeatureParam fromJson(const QJsonObject &obj);
};

/// A reusable custom feature definition (stored in library).
struct FeatureDefinition {
    QString id;               ///< Unique slug
    QString name;             ///< Display name
    QString author;
    QString description;
    QString category;         ///< "Structural", "Decorative", "Joint", ...
    QString sourceCode;       ///< JavaScript body implementing the feature
    QVector<FeatureParam> parameters;
    QString iconPath;         ///< Optional SVG icon
    int     version     = 1;
    bool    builtIn     = false;
    bool    deprecated  = false;

    QJsonObject toJson() const;
    static FeatureDefinition fromJson(const QJsonObject &obj);
};

/// Result of executing a feature script.
struct FeatureExecResult {
    bool   success = false;
    QString error;
    int    shapesAdded    = 0;
    int    shapesModified = 0;
    int    shapesRemoved  = 0;
    double executionMs    = 0.0;
};

/// Instance of a feature applied to a document.
struct FeatureInstance {
    QString definitionId;
    QHash<QString, QVariant> paramValues;
    bool    suppressed = false;
    int     insertionIndex = -1;  ///< Position in feature timeline

    QJsonObject toJson() const;
    static FeatureInstance fromJson(const QJsonObject &obj);
};

/// Bridge object exposed to JS as `FeatureAPI`.
class FeatureScriptBridge : public QObject {
    Q_OBJECT
public:
    explicit FeatureScriptBridge(QObject *parent = nullptr);

    void setDocument(SvgDocument *doc);
    void resetCounters();
    FeatureExecResult result() const;

    // ── Geometry creation (invokable from JS) ──────────────────
    Q_INVOKABLE int  addRect(double x, double y, double w, double h);
    Q_INVOKABLE int  addCircle(double cx, double cy, double r);
    Q_INVOKABLE int  addEllipse(double cx, double cy, double rx, double ry);
    Q_INVOKABLE int  addLine(double x1, double y1, double x2, double y2);
    Q_INVOKABLE int  addPath(const QString &svgD);
    Q_INVOKABLE int  addText(const QString &text, double x, double y,
                             double fontSize, const QString &fontFamily);
    Q_INVOKABLE int  addPolygon(const QVariantList &points);

    // ── Geometry modification ──────────────────────────────────
    Q_INVOKABLE bool translateShape(int idx, double dx, double dy);
    Q_INVOKABLE bool rotateShape(int idx, double degrees);
    Q_INVOKABLE bool scaleShape(int idx, double sx, double sy);
    Q_INVOKABLE bool setShapeStyle(int idx, const QString &stroke,
                                    double strokeWidth, const QString &fill);
    Q_INVOKABLE bool deleteShape(int idx);

    // ── Geometry queries ───────────────────────────────────────
    Q_INVOKABLE int    shapeCount() const;
    Q_INVOKABLE double shapeX(int idx) const;
    Q_INVOKABLE double shapeY(int idx) const;
    Q_INVOKABLE double shapeWidth(int idx) const;
    Q_INVOKABLE double shapeHeight(int idx) const;
    Q_INVOKABLE QString shapeType(int idx) const;

    // ── Document queries ───────────────────────────────────────
    Q_INVOKABLE double docWidth() const;
    Q_INVOKABLE double docHeight() const;

    // ── Math helpers (exposed to scripts) ──────────────────────
    Q_INVOKABLE double lerp(double a, double b, double t) const;
    Q_INVOKABLE double clamp(double v, double lo, double hi) const;
    Q_INVOKABLE double mapRange(double v, double inMin, double inMax,
                                 double outMin, double outMax) const;
    Q_INVOKABLE double degToRad(double deg) const;
    Q_INVOKABLE double radToDeg(double rad) const;

    // ── Pattern generation helpers ─────────────────────────────
    Q_INVOKABLE void circularPattern(int shapeIdx, double cx, double cy,
                                      int count, double startAngle);
    Q_INVOKABLE void linearPattern(int shapeIdx, double dx, double dy,
                                    int countX, int countY);
    Q_INVOKABLE void mirrorPattern(int shapeIdx, double axisX, double axisY,
                                    double axisAngle);

    // ── Logging ─────────────────────────────────────────────────
    Q_INVOKABLE void log(const QString &msg);
    Q_INVOKABLE void warn(const QString &msg);
    Q_INVOKABLE void error(const QString &msg);

signals:
    void logMessage(const QString &level, const QString &msg);

private:
    SvgDocument       *doc_ = nullptr;
    FeatureExecResult  result_;
};

/// The engine that manages feature definitions and executes them.
class FeatureScriptEngine : public QObject {
    Q_OBJECT
public:
    explicit FeatureScriptEngine(QObject *parent = nullptr);
    ~FeatureScriptEngine() override;

    // ── Feature library ────────────────────────────────────────
    void addDefinition(const FeatureDefinition &def);
    void removeDefinition(const QString &id);
    const FeatureDefinition *definition(const QString &id) const;
    QVector<FeatureDefinition> allDefinitions() const;
    QVector<FeatureDefinition> builtInFeatures() const;
    QVector<FeatureDefinition> definitionsByCategory(const QString &cat) const;

    // ── Execution ──────────────────────────────────────────────
    FeatureExecResult executeFeature(const QString &definitionId,
                                     const QHash<QString, QVariant> &params,
                                     SvgDocument &doc);
    FeatureExecResult executeCode(const QString &code, SvgDocument &doc);

    // ── Feature timeline (ordered instances) ───────────────────
    int  addFeatureInstance(const FeatureInstance &inst);
    void removeFeatureInstance(int index);
    void moveFeatureInstance(int fromIndex, int toIndex);
    void suppressFeatureInstance(int index, bool suppress);
    const QVector<FeatureInstance> &featureTimeline() const;

    /// Replay all non-suppressed features from scratch on a blank doc.
    FeatureExecResult replayTimeline(SvgDocument &baseDoc);

    // ── Persistence ────────────────────────────────────────────
    QJsonObject toJson() const;
    static FeatureScriptEngine *fromJson(const QJsonObject &obj,
                                          QObject *parent = nullptr);

    // ── Validation ─────────────────────────────────────────────
    /// Dry-run syntax/dependency check without modifying the doc.
    QStringList validateCode(const QString &code);

signals:
    void featureExecuted(const QString &defId, bool success);
    void timelineChanged();
    void definitionAdded(const QString &id);
    void definitionRemoved(const QString &id);

private:
    void registerBuiltIns();
    void setupJsEnvironment(QJSEngine &engine, FeatureScriptBridge &bridge);

    QHash<QString, FeatureDefinition> definitions_;
    QVector<FeatureInstance> timeline_;
};

} // namespace laserapp

#endif // LASERAPP_USE_QT_QML
