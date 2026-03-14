// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "blueprint_expression.h"

#include <cmath>

namespace blueprint {

// ═══════════════════════════════════════════════════════════════
//  Recursive descent parser for math expressions
// ═══════════════════════════════════════════════════════════════

void ExpressionEvaluator::Parser::skipSpaces()
{
    while (!atEnd() && src[pos].isSpace()) ++pos;
}

bool ExpressionEvaluator::Parser::match(QChar c)
{
    skipSpaces();
    if (!atEnd() && src[pos] == c) { ++pos; return true; }
    return false;
}

// expr = term (('+' | '-') term)*
double ExpressionEvaluator::Parser::parseExpr()
{
    double left = parseTerm();
    while (!error) {
        skipSpaces();
        if (match(QLatin1Char('+'))) left += parseTerm();
        else if (match(QLatin1Char('-'))) left -= parseTerm();
        else break;
    }
    return left;
}

// term = power (('*' | '/' | '%') power)*
double ExpressionEvaluator::Parser::parseTerm()
{
    double left = parsePower();
    while (!error) {
        skipSpaces();
        if (match(QLatin1Char('*'))) left *= parsePower();
        else if (match(QLatin1Char('/'))) {
            double d = parsePower();
            if (std::abs(d) < 1e-15) { error = true; return 0; }
            left /= d;
        }
        else if (match(QLatin1Char('%'))) {
            double d = parsePower();
            if (std::abs(d) < 1e-15) { error = true; return 0; }
            left = std::fmod(left, d);
        }
        else break;
    }
    return left;
}

// power = unary ('^' unary)*
double ExpressionEvaluator::Parser::parsePower()
{
    double base = parseUnary();
    skipSpaces();
    if (match(QLatin1Char('^'))) {
        double exp = parseUnary();
        return std::pow(base, exp);
    }
    return base;
}

// unary = ('+' | '-') unary | atom
double ExpressionEvaluator::Parser::parseUnary()
{
    skipSpaces();
    if (match(QLatin1Char('-'))) return -parseUnary();
    if (match(QLatin1Char('+'))) return parseUnary();
    return parseAtom();
}

QString ExpressionEvaluator::Parser::parseIdentifier()
{
    skipSpaces();
    int start = pos;
    while (!atEnd() && (src[pos].isLetterOrNumber() || src[pos] == QLatin1Char('_')))
        ++pos;
    return src.mid(start, pos - start);
}

double ExpressionEvaluator::Parser::parseNumber()
{
    skipSpaces();
    int start = pos;
    if (!atEnd() && src[pos] == QLatin1Char('.')) ++pos;
    while (!atEnd() && src[pos].isDigit()) ++pos;
    if (!atEnd() && src[pos] == QLatin1Char('.')) {
        ++pos;
        while (!atEnd() && src[pos].isDigit()) ++pos;
    }
    // Scientific notation
    if (!atEnd() && (src[pos] == QLatin1Char('e') || src[pos] == QLatin1Char('E'))) {
        ++pos;
        if (!atEnd() && (src[pos] == QLatin1Char('+') || src[pos] == QLatin1Char('-')))
            ++pos;
        while (!atEnd() && src[pos].isDigit()) ++pos;
    }
    bool ok = false;
    double val = src.mid(start, pos - start).toDouble(&ok);
    if (!ok) error = true;
    return val;
}

// atom = number | '(' expr ')' | identifier ['(' expr [',' expr]* ')'] | variable
double ExpressionEvaluator::Parser::parseAtom()
{
    skipSpaces();

    // Parenthesized expression
    if (match(QLatin1Char('('))) {
        double val = parseExpr();
        if (!match(QLatin1Char(')'))) error = true;
        return val;
    }

    // Number
    if (!atEnd() && (src[pos].isDigit() || src[pos] == QLatin1Char('.')))
        return parseNumber();

    // Identifier: function call or variable
    if (!atEnd() && (src[pos].isLetter() || src[pos] == QLatin1Char('_'))) {
        QString ident = parseIdentifier();
        skipSpaces();

        // Built-in constants
        if (ident == QStringLiteral("pi") || ident == QStringLiteral("PI"))
            return M_PI;
        if (ident == QStringLiteral("e") && (atEnd() || src[pos] != QLatin1Char('(')))
            return M_E;
        if (ident == QStringLiteral("tau"))
            return M_PI * 2.0;

        // Function call
        if (match(QLatin1Char('('))) {
            double arg1 = parseExpr();
            double arg2 = 0;
            bool hasArg2 = false;
            if (match(QLatin1Char(','))) {
                arg2 = parseExpr();
                hasArg2 = true;
            }
            if (!match(QLatin1Char(')'))) { error = true; return 0; }

            if (ident == QStringLiteral("sin")) return std::sin(arg1 * M_PI / 180.0);
            if (ident == QStringLiteral("cos")) return std::cos(arg1 * M_PI / 180.0);
            if (ident == QStringLiteral("tan")) return std::tan(arg1 * M_PI / 180.0);
            if (ident == QStringLiteral("asin")) return std::asin(arg1) * 180.0 / M_PI;
            if (ident == QStringLiteral("acos")) return std::acos(arg1) * 180.0 / M_PI;
            if (ident == QStringLiteral("atan")) return std::atan(arg1) * 180.0 / M_PI;
            if (ident == QStringLiteral("atan2") && hasArg2)
                return std::atan2(arg1, arg2) * 180.0 / M_PI;
            if (ident == QStringLiteral("sqrt")) return std::sqrt(std::abs(arg1));
            if (ident == QStringLiteral("abs")) return std::abs(arg1);
            if (ident == QStringLiteral("floor")) return std::floor(arg1);
            if (ident == QStringLiteral("ceil")) return std::ceil(arg1);
            if (ident == QStringLiteral("round")) return std::round(arg1);
            if (ident == QStringLiteral("min") && hasArg2) return std::min(arg1, arg2);
            if (ident == QStringLiteral("max") && hasArg2) return std::max(arg1, arg2);
            if (ident == QStringLiteral("log")) return std::log(arg1);
            if (ident == QStringLiteral("log10")) return std::log10(arg1);

            error = true;
            return 0;
        }

        // Variable lookup
        auto it = vars.find(ident);
        if (it != vars.end()) return it.value();

        error = true;
        return 0;
    }

    error = true;
    return 0;
}

// ═══════════════════════════════════════════════════════════════
//  Public API
// ═══════════════════════════════════════════════════════════════

std::optional<double> ExpressionEvaluator::evaluate(const QString &expr,
                                                     const VarMap &vars)
{
    if (expr.trimmed().isEmpty()) return std::nullopt;
    Parser p{expr, vars, 0, false};
    double val = p.parseExpr();
    p.skipSpaces();
    if (p.error || !p.atEnd()) return std::nullopt;
    if (std::isnan(val) || std::isinf(val)) return std::nullopt;
    return val;
}

bool ExpressionEvaluator::isValid(const QString &expr, const VarMap &vars)
{
    return evaluate(expr, vars).has_value();
}

QStringList ExpressionEvaluator::referencedVars(const QString &expr)
{
    QStringList result;
    int i = 0;
    while (i < expr.size()) {
        if (expr[i].isLetter() || expr[i] == QLatin1Char('_')) {
            int start = i;
            while (i < expr.size() && (expr[i].isLetterOrNumber() || expr[i] == QLatin1Char('_')))
                ++i;
            QString ident = expr.mid(start, i - start);
            // Skip known functions and constants
            static const QStringList reserved = {
                QStringLiteral("sin"), QStringLiteral("cos"), QStringLiteral("tan"),
                QStringLiteral("asin"), QStringLiteral("acos"), QStringLiteral("atan"),
                QStringLiteral("atan2"), QStringLiteral("sqrt"), QStringLiteral("abs"),
                QStringLiteral("floor"), QStringLiteral("ceil"), QStringLiteral("round"),
                QStringLiteral("min"), QStringLiteral("max"), QStringLiteral("log"),
                QStringLiteral("log10"), QStringLiteral("pi"), QStringLiteral("PI"),
                QStringLiteral("e"), QStringLiteral("tau"),
            };
            if (!reserved.contains(ident) && !result.contains(ident))
                result.append(ident);
        } else {
            ++i;
        }
    }
    return result;
}

} // namespace blueprint
