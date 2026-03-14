// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QHash>
#include <QString>
#include <optional>

namespace blueprint {

/**
 * Simple math expression evaluator supporting:
 *   - Numbers: 42, 3.14, -2.5
 *   - Operators: + - * / % ^
 *   - Parentheses: (expr)
 *   - Named variables: width, height, teeth
 *   - Functions: sin, cos, tan, sqrt, abs, min, max, floor, ceil, round, pi
 *
 * Variables are resolved from a provided lookup map.
 * Returns std::nullopt on parse errors.
 */
class ExpressionEvaluator {
public:
    using VarMap = QHash<QString, double>;

    /// Evaluate expression string with given variable bindings.
    static std::optional<double> evaluate(const QString &expr, const VarMap &vars);

    /// Check if an expression is syntactically valid (doesn't evaluate).
    static bool isValid(const QString &expr, const VarMap &vars);

    /// Return list of variable names referenced in the expression.
    static QStringList referencedVars(const QString &expr);

private:
    struct Parser {
        const QString &src;
        const VarMap &vars;
        int pos = 0;
        bool error = false;

        double parseExpr();
        double parseTerm();
        double parseUnary();
        double parsePower();
        double parseAtom();
        double parseNumber();
        QString parseIdentifier();
        void skipSpaces();
        bool atEnd() const { return pos >= src.size(); }
        QChar peek() const { return atEnd() ? QChar() : src[pos]; }
        QChar advance() { return atEnd() ? QChar() : src[pos++]; }
        bool match(QChar c);
    };
};

} // namespace blueprint
