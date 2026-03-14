// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Global Parameter Table — drives parametric feature dimensions
// ═══════════════════════════════════════════════════════════════

/// A single named parameter with optional expression and valid range.
struct GlobalParameter {
    QString name;
    double value = 0.0;
    QString expression;        ///< If non-empty, value is computed from this
    QString unit;              ///< Display unit (mm, deg, etc.)
    double minValue = -1e12;
    double maxValue = 1e12;
    QString description;
    bool isComputed = false;   ///< True if value comes from expression

    QJsonObject toJson() const;
    static GlobalParameter fromJson(const QJsonObject &obj);
};

/// Manages a table of named parameters, evaluates expressions referencing
/// other parameters, and notifies when values change.
class GlobalParameterTable {
public:
    GlobalParameterTable() = default;

    // Parameter CRUD
    void addParameter(const GlobalParameter &param);
    bool removeParameter(const QString &name);
    bool setParameterValue(const QString &name, double value);
    bool setParameterExpression(const QString &name, const QString &expr);

    const GlobalParameter *parameter(const QString &name) const;
    QStringList parameterNames() const;
    int parameterCount() const { return params_.size(); }

    /// Get parameter value by name (evaluates expression if needed).
    double value(const QString &name) const;

    /// Evaluate an expression referencing parameters (e.g., "width * 2 + 5").
    /// Supports: +, -, *, /, parentheses, parameter names, numbers, pi, e,
    /// sqrt(), sin(), cos(), tan(), abs(), min(), max(), pow().
    double evaluate(const QString &expression) const;

    /// Recalculate all expression-based parameters.
    /// Returns names of parameters whose values changed.
    QStringList recalculateAll();

    /// Find all parameters that reference the given parameter name.
    QStringList dependentsOf(const QString &name) const;

    /// Check for circular expression dependencies.
    bool hasCircularDependency(const QString &name,
                                const QString &expr) const;

    // ── Configuration Presets ──
    struct Preset {
        QString name;
        QHash<QString, double> values;
    };

    void savePreset(const QString &presetName);
    bool loadPreset(const QString &presetName);
    QStringList presetNames() const;
    void removePreset(const QString &name);

    // ── Serialization ──
    QJsonObject toJson() const;
    static GlobalParameterTable fromJson(const QJsonObject &obj);

private:
    QVector<GlobalParameter> params_;
    QVector<Preset> presets_;

    int findIndex(const QString &name) const;

    // Expression tokenizer + recursive descent parser
    struct Token {
        enum Type { Number, Ident, Op, LParen, RParen, Comma, End };
        Type type = End;
        double numVal = 0.0;
        QString strVal;
        QChar opChar;
    };

    QVector<Token> tokenize(const QString &expr) const;
    double parseExpr(const QVector<Token> &tokens, int &pos) const;
    double parseTerm(const QVector<Token> &tokens, int &pos) const;
    double parseFactor(const QVector<Token> &tokens, int &pos) const;
    double parseAtom(const QVector<Token> &tokens, int &pos) const;
};

// ═══════════════════════════════════════════════════════════════
//  Schematic → PCB Bridge
// ═══════════════════════════════════════════════════════════════

class SchematicModel;
struct PcbBoard;

/// Convert schematic netlist into an initial PCB board layout.
/// Places components in a grid and generates unrouted ratsnest.
PcbBoard schematicToPcbBoard(const SchematicModel &schematic,
                              double boardWidth = 100.0,
                              double boardHeight = 80.0);

} // namespace laserapp
