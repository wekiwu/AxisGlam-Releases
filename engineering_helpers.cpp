// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "engineering_helpers.h"
#include "pcb_schematic.h"
#include "pcb_autorouter.h"

#include <QJsonArray>
#include <cmath>
#include <algorithm>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  GlobalParameter serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject GlobalParameter::toJson() const
{
    return QJsonObject{
        {QStringLiteral("name"), name},
        {QStringLiteral("value"), value},
        {QStringLiteral("expression"), expression},
        {QStringLiteral("unit"), unit},
        {QStringLiteral("minValue"), minValue},
        {QStringLiteral("maxValue"), maxValue},
        {QStringLiteral("description"), description},
        {QStringLiteral("isComputed"), isComputed}
    };
}

GlobalParameter GlobalParameter::fromJson(const QJsonObject &obj)
{
    GlobalParameter p;
    p.name = obj[QStringLiteral("name")].toString();
    p.value = obj[QStringLiteral("value")].toDouble();
    p.expression = obj[QStringLiteral("expression")].toString();
    p.unit = obj[QStringLiteral("unit")].toString();
    p.minValue = obj[QStringLiteral("minValue")].toDouble(-1e12);
    p.maxValue = obj[QStringLiteral("maxValue")].toDouble(1e12);
    p.description = obj[QStringLiteral("description")].toString();
    p.isComputed = obj[QStringLiteral("isComputed")].toBool();
    return p;
}

// ═══════════════════════════════════════════════════════════════
//  GlobalParameterTable
// ═══════════════════════════════════════════════════════════════

int GlobalParameterTable::findIndex(const QString &name) const
{
    for (int i = 0; i < params_.size(); ++i)
        if (params_[i].name == name) return i;
    return -1;
}

void GlobalParameterTable::addParameter(const GlobalParameter &param)
{
    if (findIndex(param.name) >= 0) return;
    params_.append(param);
}

bool GlobalParameterTable::removeParameter(const QString &name)
{
    int idx = findIndex(name);
    if (idx < 0) return false;
    params_.removeAt(idx);
    return true;
}

bool GlobalParameterTable::setParameterValue(const QString &name, double val)
{
    int idx = findIndex(name);
    if (idx < 0) return false;
    params_[idx].value = std::clamp(val, params_[idx].minValue,
                                     params_[idx].maxValue);
    params_[idx].isComputed = false;
    params_[idx].expression.clear();
    return true;
}

bool GlobalParameterTable::setParameterExpression(const QString &name,
                                                    const QString &expr)
{
    int idx = findIndex(name);
    if (idx < 0) return false;
    if (hasCircularDependency(name, expr)) return false;
    params_[idx].expression = expr;
    params_[idx].isComputed = true;
    params_[idx].value = evaluate(expr);
    return true;
}

const GlobalParameter *GlobalParameterTable::parameter(const QString &name) const
{
    int idx = findIndex(name);
    return (idx >= 0) ? &params_[idx] : nullptr;
}

QStringList GlobalParameterTable::parameterNames() const
{
    QStringList names;
    names.reserve(params_.size());
    for (const auto &p : params_)
        names.append(p.name);
    return names;
}

double GlobalParameterTable::value(const QString &name) const
{
    int idx = findIndex(name);
    if (idx < 0) return 0.0;
    const auto &p = params_[idx];
    if (p.isComputed && !p.expression.isEmpty())
        return evaluate(p.expression);
    return p.value;
}

QStringList GlobalParameterTable::recalculateAll()
{
    QStringList changed;
    for (auto &p : params_) {
        if (!p.isComputed || p.expression.isEmpty()) continue;
        double newVal = evaluate(p.expression);
        newVal = std::clamp(newVal, p.minValue, p.maxValue);
        if (std::abs(newVal - p.value) > 1e-12) {
            p.value = newVal;
            changed.append(p.name);
        }
    }
    return changed;
}

QStringList GlobalParameterTable::dependentsOf(const QString &name) const
{
    QStringList deps;
    for (const auto &p : params_) {
        if (p.expression.contains(name))
            deps.append(p.name);
    }
    return deps;
}

bool GlobalParameterTable::hasCircularDependency(const QString &name,
                                                   const QString &expr) const
{
    // BFS from the expression's references to see if we reach 'name'
    QStringList queue;

    // Extract identifiers from the expression
    for (int i = 0; i < expr.length(); ++i) {
        if (expr[i].isLetter() || expr[i] == QLatin1Char('_')) {
            int start = i;
            while (i < expr.length()
                   && (expr[i].isLetterOrNumber() || expr[i] == QLatin1Char('_')))
                ++i;
            QString ident = expr.mid(start, i - start);
            // Skip built-in function names
            if (ident != QStringLiteral("sqrt") && ident != QStringLiteral("sin")
                && ident != QStringLiteral("cos") && ident != QStringLiteral("tan")
                && ident != QStringLiteral("abs") && ident != QStringLiteral("min")
                && ident != QStringLiteral("max") && ident != QStringLiteral("pow")
                && ident != QStringLiteral("pi") && ident != QStringLiteral("e")) {
                queue.append(ident);
            }
        }
    }

    QSet<QString> visited;
    while (!queue.isEmpty()) {
        QString current = queue.takeFirst();
        if (current == name) return true;
        if (visited.contains(current)) continue;
        visited.insert(current);

        int idx = findIndex(current);
        if (idx >= 0 && !params_[idx].expression.isEmpty()) {
            // Extract identifiers from this parameter's expression too
            const QString &e = params_[idx].expression;
            for (int i = 0; i < e.length(); ++i) {
                if (e[i].isLetter() || e[i] == QLatin1Char('_')) {
                    int start = i;
                    while (i < e.length()
                           && (e[i].isLetterOrNumber() || e[i] == QLatin1Char('_')))
                        ++i;
                    queue.append(e.mid(start, i - start));
                }
            }
        }
    }
    return false;
}

// ═══════════════════════════════════════════════════════════════
//  Expression Evaluator — Recursive Descent Parser
// ═══════════════════════════════════════════════════════════════

QVector<GlobalParameterTable::Token>
GlobalParameterTable::tokenize(const QString &expr) const
{
    QVector<Token> tokens;
    int i = 0;
    while (i < expr.length()) {
        QChar ch = expr[i];
        if (ch.isSpace()) { ++i; continue; }

        if (ch.isDigit() || ch == QLatin1Char('.')) {
            int start = i;
            while (i < expr.length()
                   && (expr[i].isDigit() || expr[i] == QLatin1Char('.')))
                ++i;
            Token tok;
            tok.type = Token::Number;
            tok.numVal = expr.mid(start, i - start).toDouble();
            tokens.append(tok);
            continue;
        }

        if (ch.isLetter() || ch == QLatin1Char('_')) {
            int start = i;
            while (i < expr.length()
                   && (expr[i].isLetterOrNumber() || expr[i] == QLatin1Char('_')))
                ++i;
            Token tok;
            tok.type = Token::Ident;
            tok.strVal = expr.mid(start, i - start);
            tokens.append(tok);
            continue;
        }

        if (ch == QLatin1Char('(')) {
            tokens.append({Token::LParen, 0.0, {}, {}});
            ++i; continue;
        }
        if (ch == QLatin1Char(')')) {
            tokens.append({Token::RParen, 0.0, {}, {}});
            ++i; continue;
        }
        if (ch == QLatin1Char(',')) {
            tokens.append({Token::Comma, 0.0, {}, {}});
            ++i; continue;
        }
        if (ch == QLatin1Char('+') || ch == QLatin1Char('-')
            || ch == QLatin1Char('*') || ch == QLatin1Char('/')) {
            Token tok;
            tok.type = Token::Op;
            tok.opChar = ch;
            tokens.append(tok);
            ++i; continue;
        }

        ++i; // Skip unknown characters
    }
    tokens.append({Token::End, 0.0, {}, {}});
    return tokens;
}

// expr = term (('+' | '-') term)*
double GlobalParameterTable::parseExpr(const QVector<Token> &tokens,
                                        int &pos) const
{
    double result = parseTerm(tokens, pos);
    while (pos < tokens.size() && tokens[pos].type == Token::Op
           && (tokens[pos].opChar == QLatin1Char('+')
               || tokens[pos].opChar == QLatin1Char('-'))) {
        QChar op = tokens[pos].opChar;
        ++pos;
        double rhs = parseTerm(tokens, pos);
        if (op == QLatin1Char('+')) result += rhs;
        else result -= rhs;
    }
    return result;
}

// term = factor (('*' | '/') factor)*
double GlobalParameterTable::parseTerm(const QVector<Token> &tokens,
                                        int &pos) const
{
    double result = parseFactor(tokens, pos);
    while (pos < tokens.size() && tokens[pos].type == Token::Op
           && (tokens[pos].opChar == QLatin1Char('*')
               || tokens[pos].opChar == QLatin1Char('/'))) {
        QChar op = tokens[pos].opChar;
        ++pos;
        double rhs = parseFactor(tokens, pos);
        if (op == QLatin1Char('*')) result *= rhs;
        else if (std::abs(rhs) > 1e-15) result /= rhs;
    }
    return result;
}

// factor = ['-'] atom
double GlobalParameterTable::parseFactor(const QVector<Token> &tokens,
                                          int &pos) const
{
    if (pos < tokens.size() && tokens[pos].type == Token::Op
        && tokens[pos].opChar == QLatin1Char('-')) {
        ++pos;
        return -parseAtom(tokens, pos);
    }
    return parseAtom(tokens, pos);
}

// atom = number | '(' expr ')' | ident ['(' args ')']
double GlobalParameterTable::parseAtom(const QVector<Token> &tokens,
                                        int &pos) const
{
    if (pos >= tokens.size()) return 0.0;

    if (tokens[pos].type == Token::Number) {
        return tokens[pos++].numVal;
    }

    if (tokens[pos].type == Token::LParen) {
        ++pos;
        double result = parseExpr(tokens, pos);
        if (pos < tokens.size() && tokens[pos].type == Token::RParen) ++pos;
        return result;
    }

    if (tokens[pos].type == Token::Ident) {
        QString name = tokens[pos].strVal;
        ++pos;

        // Function call
        if (pos < tokens.size() && tokens[pos].type == Token::LParen) {
            ++pos;
            QVector<double> args;
            if (pos < tokens.size() && tokens[pos].type != Token::RParen) {
                args.append(parseExpr(tokens, pos));
                while (pos < tokens.size() && tokens[pos].type == Token::Comma) {
                    ++pos;
                    args.append(parseExpr(tokens, pos));
                }
            }
            if (pos < tokens.size() && tokens[pos].type == Token::RParen) ++pos;

            if (name == QStringLiteral("sqrt") && args.size() >= 1)
                return std::sqrt(std::abs(args[0]));
            if (name == QStringLiteral("sin") && args.size() >= 1)
                return std::sin(args[0]);
            if (name == QStringLiteral("cos") && args.size() >= 1)
                return std::cos(args[0]);
            if (name == QStringLiteral("tan") && args.size() >= 1)
                return std::tan(args[0]);
            if (name == QStringLiteral("abs") && args.size() >= 1)
                return std::abs(args[0]);
            if (name == QStringLiteral("min") && args.size() >= 2)
                return std::min(args[0], args[1]);
            if (name == QStringLiteral("max") && args.size() >= 2)
                return std::max(args[0], args[1]);
            if (name == QStringLiteral("pow") && args.size() >= 2)
                return std::pow(args[0], args[1]);
            return 0.0;
        }

        // Constants
        if (name == QStringLiteral("pi")) return M_PI;
        if (name == QStringLiteral("e")) return M_E;

        // Parameter reference
        return value(name);
    }

    return 0.0;
}

double GlobalParameterTable::evaluate(const QString &expression) const
{
    if (expression.isEmpty()) return 0.0;
    auto tokens = tokenize(expression);
    int pos = 0;
    return parseExpr(tokens, pos);
}

// ═══════════════════════════════════════════════════════════════
//  Configuration Presets
// ═══════════════════════════════════════════════════════════════

void GlobalParameterTable::savePreset(const QString &presetName)
{
    // Remove existing preset with same name
    for (int i = 0; i < presets_.size(); ++i) {
        if (presets_[i].name == presetName) {
            presets_.removeAt(i);
            break;
        }
    }
    Preset preset;
    preset.name = presetName;
    for (const auto &p : params_)
        preset.values[p.name] = p.value;
    presets_.append(preset);
}

bool GlobalParameterTable::loadPreset(const QString &presetName)
{
    for (const auto &preset : presets_) {
        if (preset.name == presetName) {
            for (auto it = preset.values.begin(); it != preset.values.end(); ++it) {
                int idx = findIndex(it.key());
                if (idx >= 0) params_[idx].value = it.value();
            }
            recalculateAll();
            return true;
        }
    }
    return false;
}

QStringList GlobalParameterTable::presetNames() const
{
    QStringList names;
    for (const auto &p : presets_)
        names.append(p.name);
    return names;
}

void GlobalParameterTable::removePreset(const QString &name)
{
    for (int i = 0; i < presets_.size(); ++i) {
        if (presets_[i].name == name) {
            presets_.removeAt(i);
            return;
        }
    }
}

// ═══════════════════════════════════════════════════════════════
//  Serialization
// ═══════════════════════════════════════════════════════════════

QJsonObject GlobalParameterTable::toJson() const
{
    QJsonArray paramsArr;
    for (const auto &p : params_)
        paramsArr.append(p.toJson());

    QJsonArray presetsArr;
    for (const auto &preset : presets_) {
        QJsonObject pObj;
        pObj[QStringLiteral("name")] = preset.name;
        QJsonObject vals;
        for (auto it = preset.values.begin(); it != preset.values.end(); ++it)
            vals[it.key()] = it.value();
        pObj[QStringLiteral("values")] = vals;
        presetsArr.append(pObj);
    }

    return QJsonObject{
        {QStringLiteral("parameters"), paramsArr},
        {QStringLiteral("presets"), presetsArr}
    };
}

GlobalParameterTable GlobalParameterTable::fromJson(const QJsonObject &obj)
{
    GlobalParameterTable table;
    const QJsonArray paramsArr = obj[QStringLiteral("parameters")].toArray();
    for (const auto &val : paramsArr)
        table.params_.append(GlobalParameter::fromJson(val.toObject()));

    const QJsonArray presetsArr = obj[QStringLiteral("presets")].toArray();
    for (const auto &val : presetsArr) {
        QJsonObject pObj = val.toObject();
        Preset preset;
        preset.name = pObj[QStringLiteral("name")].toString();
        QJsonObject vals = pObj[QStringLiteral("values")].toObject();
        for (auto it = vals.begin(); it != vals.end(); ++it)
            preset.values[it.key()] = it.value().toDouble();
        table.presets_.append(preset);
    }
    return table;
}

// ═══════════════════════════════════════════════════════════════
//  Schematic → PCB Board Bridge
// ═══════════════════════════════════════════════════════════════

PcbBoard schematicToPcbBoard(const SchematicModel &schematic,
                              double boardWidth, double boardHeight)
{
    PcbBoard board;
    board.width = boardWidth;
    board.height = boardHeight;
    board.layerCount = 2;

    auto netlist = schematic.extractNetlist();

    // Place components in a grid
    constexpr double margin = 10.0;
    double usableW = boardWidth - 2 * margin;
    double usableH = boardHeight - 2 * margin;

    int compCount = netlist.components.size();
    int cols = std::max(1, static_cast<int>(std::ceil(std::sqrt(compCount))));
    int rows = (compCount + cols - 1) / cols;

    double cellW = usableW / cols;
    double cellH = usableH / rows;

    int padId = 0;
    for (int ci = 0; ci < compCount; ++ci) {
        const auto &inst = netlist.components[ci];
        int row = ci / cols;
        int col = ci % cols;

        PcbPlacedComponent comp;
        comp.id = ci;
        comp.reference = inst.reference;
        comp.footprint = QStringLiteral("SMD"); // Default footprint
        comp.value = inst.value;
        comp.position = QPointF(margin + col * cellW + cellW / 2,
                                margin + row * cellH + cellH / 2);
        comp.rotation = 0.0;

        // Create pads for each pin
        double pinSpacing = 2.54;
        double startX = -(inst.pins.size() - 1) * pinSpacing / 2.0;
        for (int pi = 0; pi < inst.pins.size(); ++pi) {
            PcbPad pad;
            pad.id = padId++;
            pad.componentRef = inst.reference;
            pad.pinName = inst.pins[pi].name;
            pad.netName = inst.pins[pi].netName;
            pad.position = QPointF(comp.position.x() + startX + pi * pinSpacing,
                                   comp.position.y());
            pad.width = 1.6;
            pad.height = 1.6;
            pad.drillDiameter = 0.0; // SMD
            pad.isThrough = false;
            comp.pads.append(pad);
            board.allPads.append(pad);
        }

        board.components.append(comp);
    }

    // Convert netlist to PcbNet format
    for (const auto &ne : netlist.nets) {
        PcbNet net;
        net.name = ne.netName;
        for (const auto &conn : ne.connections)
            net.nodes.append(conn.componentRef + QStringLiteral(".")
                               + conn.pinName);
        board.nets.append(net);
    }

    // Default design rules
    board.rules.traceWidthMm = 0.25;
    board.rules.clearanceMm = 0.20;
    board.rules.viaDrillMm = 0.30;
    board.rules.copperToEdgeMm = 0.25;

    return board;
}

} // namespace laserapp
