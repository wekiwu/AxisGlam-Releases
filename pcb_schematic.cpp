// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "pcb_schematic.h"
#include "pcb_autorouter.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <cmath>
#include <algorithm>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Symbol Library
// ═══════════════════════════════════════════════════════════════

void SchematicModel::addSymbol(const SchematicSymbol &sym)
{
    library_.append(sym);
}

const SchematicSymbol *SchematicModel::findSymbol(const QString &name) const
{
    for (const auto &s : library_) {
        if (s.name == name) return &s;
    }
    return nullptr;
}

QStringList SchematicModel::symbolNames() const
{
    QStringList names;
    names.reserve(library_.size());
    for (const auto &s : library_)
        names.append(s.name);
    return names;
}

QStringList SchematicModel::symbolCategories() const
{
    QStringList cats;
    for (const auto &s : library_) {
        if (!cats.contains(s.category))
            cats.append(s.category);
    }
    return cats;
}

QVector<const SchematicSymbol *> SchematicModel::symbolsByCategory(
    const QString &cat) const
{
    QVector<const SchematicSymbol *> result;
    for (const auto &s : library_) {
        if (s.category == cat) result.append(&s);
    }
    return result;
}

void SchematicModel::loadBuiltinSymbols()
{
    // ── Resistor ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("Resistor");
        sym.category = QStringLiteral("Passive");
        sym.description = QStringLiteral("Two-terminal resistor");
        sym.footprint = QStringLiteral("0805");
        sym.bodyRect = QRectF(-4, -1.5, 8, 3);
        sym.pins = {
            {QStringLiteral("1"), QStringLiteral("1"), SchematicPinType::Passive,
             SchematicPinSide::Left, {-6, 0}, {}, false},
            {QStringLiteral("2"), QStringLiteral("2"), SchematicPinType::Passive,
             SchematicPinSide::Right, {6, 0}, {}, false}
        };
        sym.drawCommands = {
            {SchematicSymbol::DrawCommand::Rect, {-4, -1.5}, {4, 1.5}, 0, 0, 0, {}}
        };
        library_.append(sym);
    }

    // ── Capacitor ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("Capacitor");
        sym.category = QStringLiteral("Passive");
        sym.description = QStringLiteral("Two-terminal capacitor");
        sym.footprint = QStringLiteral("0805");
        sym.bodyRect = QRectF(-1, -3, 2, 6);
        sym.pins = {
            {QStringLiteral("1"), QStringLiteral("1"), SchematicPinType::Passive,
             SchematicPinSide::Top, {0, -5}, {}, false},
            {QStringLiteral("2"), QStringLiteral("2"), SchematicPinType::Passive,
             SchematicPinSide::Bottom, {0, 5}, {}, false}
        };
        library_.append(sym);
    }

    // ── Inductor ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("Inductor");
        sym.category = QStringLiteral("Passive");
        sym.description = QStringLiteral("Two-terminal inductor");
        sym.footprint = QStringLiteral("1210");
        sym.bodyRect = QRectF(-4, -1.5, 8, 3);
        sym.pins = {
            {QStringLiteral("1"), QStringLiteral("1"), SchematicPinType::Passive,
             SchematicPinSide::Left, {-6, 0}, {}, false},
            {QStringLiteral("2"), QStringLiteral("2"), SchematicPinType::Passive,
             SchematicPinSide::Right, {6, 0}, {}, false}
        };
        library_.append(sym);
    }

    // ── LED ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("LED");
        sym.category = QStringLiteral("Optoelectronic");
        sym.description = QStringLiteral("Light-emitting diode");
        sym.footprint = QStringLiteral("0805");
        sym.bodyRect = QRectF(-3, -2, 6, 4);
        sym.pins = {
            {QStringLiteral("A"), QStringLiteral("1"), SchematicPinType::Passive,
             SchematicPinSide::Left, {-5, 0}, {}, false},
            {QStringLiteral("K"), QStringLiteral("2"), SchematicPinType::Passive,
             SchematicPinSide::Right, {5, 0}, {}, false}
        };
        library_.append(sym);
    }

    // ── NPN Transistor ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("NPN");
        sym.category = QStringLiteral("Transistor");
        sym.description = QStringLiteral("NPN BJT transistor");
        sym.footprint = QStringLiteral("SOT-23");
        sym.bodyRect = QRectF(-3, -4, 6, 8);
        sym.pins = {
            {QStringLiteral("B"), QStringLiteral("1"), SchematicPinType::Input,
             SchematicPinSide::Left, {-5, 0}, {}, false},
            {QStringLiteral("C"), QStringLiteral("2"), SchematicPinType::Output,
             SchematicPinSide::Top, {2, -6}, {}, false},
            {QStringLiteral("E"), QStringLiteral("3"), SchematicPinType::Output,
             SchematicPinSide::Bottom, {2, 6}, {}, false}
        };
        library_.append(sym);
    }

    // ── Op-Amp ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("OpAmp");
        sym.category = QStringLiteral("Analog IC");
        sym.description = QStringLiteral("Operational amplifier");
        sym.footprint = QStringLiteral("SOIC-8");
        sym.bodyRect = QRectF(-6, -5, 12, 10);
        sym.pins = {
            {QStringLiteral("IN+"), QStringLiteral("3"), SchematicPinType::Input,
             SchematicPinSide::Left, {-8, -2}, {}, false},
            {QStringLiteral("IN-"), QStringLiteral("2"), SchematicPinType::Input,
             SchematicPinSide::Left, {-8, 2}, {}, false},
            {QStringLiteral("OUT"), QStringLiteral("1"), SchematicPinType::Output,
             SchematicPinSide::Right, {8, 0}, {}, false},
            {QStringLiteral("V+"), QStringLiteral("8"), SchematicPinType::Power,
             SchematicPinSide::Top, {0, -7}, {}, false},
            {QStringLiteral("V-"), QStringLiteral("4"), SchematicPinType::Power,
             SchematicPinSide::Bottom, {0, 7}, {}, false}
        };
        library_.append(sym);
    }

    // ── Generic IC (8-pin) ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("IC_8pin");
        sym.category = QStringLiteral("Digital IC");
        sym.description = QStringLiteral("Generic 8-pin IC");
        sym.footprint = QStringLiteral("DIP-8");
        sym.bodyRect = QRectF(-8, -6, 16, 12);
        for (int i = 0; i < 4; ++i) {
            sym.pins.append({
                QStringLiteral("P%1").arg(i + 1),
                QString::number(i + 1),
                SchematicPinType::Bidirectional,
                SchematicPinSide::Left,
                {-10.0, -4.5 + i * 3.0}, {}, false
            });
        }
        for (int i = 0; i < 4; ++i) {
            sym.pins.append({
                QStringLiteral("P%1").arg(8 - i),
                QString::number(8 - i),
                SchematicPinType::Bidirectional,
                SchematicPinSide::Right,
                {10.0, -4.5 + i * 3.0}, {}, false
            });
        }
        library_.append(sym);
    }

    // ── Connector (2-pin) ──
    {
        SchematicSymbol sym;
        sym.name = QStringLiteral("Connector_2pin");
        sym.category = QStringLiteral("Connector");
        sym.description = QStringLiteral("2-pin connector/header");
        sym.footprint = QStringLiteral("PinHeader_1x02_P2.54mm");
        sym.bodyRect = QRectF(-3, -3, 6, 6);
        sym.pins = {
            {QStringLiteral("1"), QStringLiteral("1"), SchematicPinType::Passive,
             SchematicPinSide::Left, {-5, -1.5}, {}, false},
            {QStringLiteral("2"), QStringLiteral("2"), SchematicPinType::Passive,
             SchematicPinSide::Left, {-5, 1.5}, {}, false}
        };
        library_.append(sym);
    }
}

// ═══════════════════════════════════════════════════════════════
//  Sheet Operations
// ═══════════════════════════════════════════════════════════════

SchematicSheet &SchematicModel::activeSheet()
{
    return sheets_[activeSheetIdx_];
}

const SchematicSheet &SchematicModel::activeSheet() const
{
    return sheets_[activeSheetIdx_];
}

void SchematicModel::addSheet(const QString &name)
{
    SchematicSheet sheet;
    sheet.name = name;
    sheets_.append(sheet);
}

void SchematicModel::removeSheet(int index)
{
    if (index < 0 || index >= sheets_.size() || sheets_.size() <= 1)
        return;
    sheets_.removeAt(index);
    if (activeSheetIdx_ >= sheets_.size())
        activeSheetIdx_ = sheets_.size() - 1;
}

void SchematicModel::setActiveSheet(int index)
{
    if (index >= 0 && index < sheets_.size())
        activeSheetIdx_ = index;
}

// ═══════════════════════════════════════════════════════════════
//  Component Placement
// ═══════════════════════════════════════════════════════════════

QString SchematicModel::generateId()
{
    return QStringLiteral("sch_%1").arg(nextId_++);
}

QString SchematicModel::nextReference(const QString &prefix) const
{
    int maxNum = 0;
    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances) {
            if (inst.reference.startsWith(prefix)) {
                bool ok = false;
                int num = inst.reference.mid(prefix.length()).toInt(&ok);
                if (ok && num > maxNum) maxNum = num;
            }
        }
    }
    return prefix + QString::number(maxNum + 1);
}

QString SchematicModel::placeComponent(const QString &symbolName,
                                        const QPointF &pos,
                                        const QString &value)
{
    const SchematicSymbol *sym = findSymbol(symbolName);
    if (!sym) return {};

    SchematicInstance inst;
    inst.id = generateId();
    inst.symbolName = symbolName;
    inst.position = pos;
    inst.value = value.isEmpty() ? sym->description : value;
    inst.pins = sym->pins;

    // Determine reference prefix from symbol category
    QString prefix;
    if (sym->name.startsWith(QStringLiteral("Resistor"))) prefix = QStringLiteral("R");
    else if (sym->name.startsWith(QStringLiteral("Capacitor"))) prefix = QStringLiteral("C");
    else if (sym->name.startsWith(QStringLiteral("Inductor"))) prefix = QStringLiteral("L");
    else if (sym->name.startsWith(QStringLiteral("LED"))) prefix = QStringLiteral("D");
    else if (sym->name.startsWith(QStringLiteral("NPN"))) prefix = QStringLiteral("Q");
    else if (sym->name.startsWith(QStringLiteral("PNP"))) prefix = QStringLiteral("Q");
    else if (sym->name.startsWith(QStringLiteral("OpAmp"))) prefix = QStringLiteral("U");
    else if (sym->name.startsWith(QStringLiteral("IC"))) prefix = QStringLiteral("U");
    else if (sym->name.startsWith(QStringLiteral("Connector"))) prefix = QStringLiteral("J");
    else prefix = QStringLiteral("X");

    inst.reference = nextReference(prefix);

    activeSheet().instances.append(inst);
    return inst.id;
}

void SchematicModel::removeComponent(const QString &instanceId)
{
    auto &insts = activeSheet().instances;
    for (int i = 0; i < insts.size(); ++i) {
        if (insts[i].id == instanceId) {
            insts.removeAt(i);
            return;
        }
    }
}

void SchematicModel::moveComponent(const QString &instanceId, const QPointF &pos)
{
    if (auto *inst = findInstance(instanceId))
        inst->position = pos;
}

void SchematicModel::rotateComponent(const QString &instanceId, double angleDeg)
{
    if (auto *inst = findInstance(instanceId)) {
        // std::fmod can produce negative values; add 360 to normalise
        double r = std::fmod(inst->rotation + angleDeg, 360.0);
        inst->rotation = (r < 0.0) ? r + 360.0 : r;
    }
}

SchematicInstance *SchematicModel::findInstance(const QString &id)
{
    for (auto &sheet : sheets_) {
        for (auto &inst : sheet.instances) {
            if (inst.id == id) return &inst;
        }
    }
    return nullptr;
}

// ═══════════════════════════════════════════════════════════════
//  Wiring
// ═══════════════════════════════════════════════════════════════

QString SchematicModel::addWire(const QVector<QPointF> &points,
                                 const QString &netName)
{
    if (points.size() < 2) return {};

    SchematicWire wire;
    wire.id = generateId();
    wire.points = points;
    wire.netName = netName.isEmpty()
                       ? QStringLiteral("N$%1").arg(nextId_)
                       : netName;
    activeSheet().wires.append(wire);
    return wire.id;
}

void SchematicModel::removeWire(const QString &wireId)
{
    auto &wires = activeSheet().wires;
    for (int i = 0; i < wires.size(); ++i) {
        if (wires[i].id == wireId) {
            wires.removeAt(i);
            return;
        }
    }
}

QString SchematicModel::addLabel(const QString &netName, const QPointF &pos)
{
    SchematicLabel label;
    label.id = generateId();
    label.netName = netName;
    label.position = pos;
    activeSheet().labels.append(label);
    return label.id;
}

QString SchematicModel::addPowerSymbol(const QString &netName,
                                        const QPointF &pos, bool isGround)
{
    SchematicPowerSymbol pwr;
    pwr.id = generateId();
    pwr.netName = netName;
    pwr.position = pos;
    pwr.isGround = isGround;
    activeSheet().powerSymbols.append(pwr);
    return pwr.id;
}

void SchematicModel::addJunction(const QPointF &pos)
{
    activeSheet().junctions.append({pos});
}

// ═══════════════════════════════════════════════════════════════
//  Net Assignment
// ═══════════════════════════════════════════════════════════════

void SchematicModel::assignNet(const QString &instanceId,
                                const QString &pinName,
                                const QString &netName)
{
    auto *inst = findInstance(instanceId);
    if (!inst) return;
    for (auto &pin : inst->pins) {
        if (pin.name == pinName) {
            pin.netName = netName;
            pin.isConnected = !netName.isEmpty();
            return;
        }
    }
}

QPointF SchematicModel::pinWorldPos(const SchematicInstance &inst,
                                     const SchematicPin &pin) const
{
    // Standard EDA transform: mirror first (in local space), then rotate.
    // This matches KiCad/Eagle convention and ensures rotation + mirror
    // gives the same result regardless of order applied.
    double lx = inst.mirrored ? -pin.relativePos.x() : pin.relativePos.x();
    double ly = pin.relativePos.y();
    double rad  = inst.rotation * M_PI / 180.0;
    double cosA = std::cos(rad);
    double sinA = std::sin(rad);
    double rx = lx * cosA - ly * sinA;
    double ry = lx * sinA + ly * cosA;
    return inst.position + QPointF(rx, ry);
}

QVector<SchematicModel::PinLocation> SchematicModel::allPinLocations() const
{
    QVector<PinLocation> result;
    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances) {
            for (const auto &pin : inst.pins) {
                result.append({inst.id, pin.name, pinWorldPos(inst, pin)});
            }
        }
    }
    return result;
}

void SchematicModel::autoAssignNets()
{
    constexpr double snapDist = 1.5; ///< mm proximity threshold
    constexpr double snapDist2 = snapDist * snapDist;

    auto pinLocs = allPinLocations();
    auto &sheet  = activeSheet();

    // Helper: squared distance from point P to segment AB
    auto ptSegDist2 = [](const QPointF &p, const QPointF &a, const QPointF &b) -> double {
        const double dx = b.x() - a.x(), dy = b.y() - a.y();
        const double len2 = dx * dx + dy * dy;
        if (len2 < 1e-12) {
            // Degenerate segment — treat as point
            const double ex = p.x() - a.x(), ey = p.y() - a.y();
            return ex * ex + ey * ey;
        }
        const double t = std::max(0.0, std::min(1.0,
            ((p.x() - a.x()) * dx + (p.y() - a.y()) * dy) / len2));
        const double qx = a.x() + t * dx - p.x();
        const double qy = a.y() + t * dy - p.y();
        return qx * qx + qy * qy;
    };

    // For each wire segment, find any pin within snap distance of the segment
    for (auto &wire : sheet.wires) {
        for (int i = 0; i + 1 < wire.points.size(); ++i) {
            const QPointF &a = wire.points[i];
            const QPointF &b = wire.points[i + 1];
            for (const auto &ploc : pinLocs) {
                if (ptSegDist2(ploc.worldPos, a, b) < snapDist2)
                    assignNet(ploc.instanceId, ploc.pinName, wire.netName);
            }
        }
        // Also check the last endpoint (handles single-point wires)
        if (!wire.points.isEmpty()) {
            const QPointF &last = wire.points.last();
            for (const auto &ploc : pinLocs) {
                QPointF diff = ploc.worldPos - last;
                if (diff.x() * diff.x() + diff.y() * diff.y() < snapDist2)
                    assignNet(ploc.instanceId, ploc.pinName, wire.netName);
            }
        }
    }

    // Net labels override wire names at their location
    for (const auto &label : sheet.labels) {
        for (auto &wire : sheet.wires) {
            for (int i = 0; i + 1 < wire.points.size(); ++i) {
                if (ptSegDist2(label.position, wire.points[i], wire.points[i + 1]) < snapDist2)
                    wire.netName = label.netName;
            }
        }
    }

    // Power symbols assign their net to nearby pins
    for (const auto &pwr : sheet.powerSymbols) {
        for (const auto &ploc : pinLocs) {
            QPointF diff = ploc.worldPos - pwr.position;
            if (diff.x() * diff.x() + diff.y() * diff.y() < snapDist2)
                assignNet(ploc.instanceId, ploc.pinName, pwr.netName);
        }
    }
}

// ═══════════════════════════════════════════════════════════════
//  Netlist Extraction
// ═══════════════════════════════════════════════════════════════

Netlist SchematicModel::extractNetlist() const
{
    Netlist nl;

    // Collect all assigned nets
    QHash<QString, NetlistEntry> netMap;

    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances) {
            nl.components.append(inst);
            for (const auto &pin : inst.pins) {
                if (!pin.netName.isEmpty() && pin.isConnected) {
                    auto &entry = netMap[pin.netName];
                    entry.netName = pin.netName;
                    entry.connections.append({inst.reference, pin.number, pin.name});
                }
            }
        }
    }

    nl.nets.reserve(netMap.size());
    for (auto it = netMap.begin(); it != netMap.end(); ++it)
        nl.nets.append(it.value());

    return nl;
}

// ═══════════════════════════════════════════════════════════════
//  Electrical Rule Check (ERC)
// ═══════════════════════════════════════════════════════════════

QVector<SchematicModel::ErcViolation> SchematicModel::runErc() const
{
    QVector<ErcViolation> violations;

    // Check for unconnected pins
    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances) {
            for (const auto &pin : inst.pins) {
                if (pin.type == SchematicPinType::NotConnected)
                    continue;
                if (!pin.isConnected || pin.netName.isEmpty()) {
                    violations.append({
                        ErcViolation::UnconnectedPin,
                        QStringLiteral("Pin %1.%2 is unconnected")
                            .arg(inst.reference, pin.name),
                        inst.reference, pin.name, {},
                        pinWorldPos(inst, pin)
                    });
                }
            }
        }
    }

    // Check for duplicate references
    QHash<QString, int> refCounts;
    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances)
            refCounts[inst.reference]++;
    }
    for (auto it = refCounts.begin(); it != refCounts.end(); ++it) {
        if (it.value() > 1) {
            violations.append({
                ErcViolation::DuplicateReference,
                QStringLiteral("Duplicate reference designator: %1")
                    .arg(it.key()),
                it.key(), {}, {}, {}
            });
        }
    }

    // Check for nets with multiple output drivers
    QHash<QString, int> driverCount;
    QHash<QString, int> pinCount;
    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances) {
            for (const auto &pin : inst.pins) {
                if (pin.netName.isEmpty()) continue;
                pinCount[pin.netName]++;
                if (pin.type == SchematicPinType::Output)
                    driverCount[pin.netName]++;
            }
        }
    }

    for (auto it = driverCount.begin(); it != driverCount.end(); ++it) {
        if (it.value() > 1) {
            violations.append({
                ErcViolation::MultipleDrivers,
                QStringLiteral("Net '%1' has %2 output drivers")
                    .arg(it.key()).arg(it.value()),
                {}, {}, it.key(), {}
            });
        }
    }

    // Nets with connections but no driver
    for (auto it = pinCount.begin(); it != pinCount.end(); ++it) {
        if (it.value() > 1 && !driverCount.contains(it.key())) {
            // Only flag if all pins are passive (skip passive-only nets)
            bool allPassive = true;
            for (const auto &sheet : sheets_) {
                for (const auto &inst : sheet.instances) {
                    for (const auto &pin : inst.pins) {
                        if (pin.netName == it.key()
                            && pin.type != SchematicPinType::Passive) {
                            allPassive = false;
                        }
                    }
                }
            }
            if (!allPassive) {
                violations.append({
                    ErcViolation::NoDriver,
                    QStringLiteral("Net '%1' has no output driver").arg(it.key()),
                    {}, {}, it.key(), {}
                });
            }
        }
    }

    // Power pins should be connected
    for (const auto &sheet : sheets_) {
        for (const auto &inst : sheet.instances) {
            for (const auto &pin : inst.pins) {
                if (pin.type == SchematicPinType::Power
                    && (!pin.isConnected || pin.netName.isEmpty())) {
                    violations.append({
                        ErcViolation::PowerPinUnconnected,
                        QStringLiteral("Power pin %1.%2 is unconnected")
                            .arg(inst.reference, pin.name),
                        inst.reference, pin.name, {},
                        pinWorldPos(inst, pin)
                    });
                }
            }
        }
    }

    return violations;
}

// ═══════════════════════════════════════════════════════════════
//  JSON Serialization
// ═══════════════════════════════════════════════════════════════

static QJsonObject pinToJson(const SchematicPin &pin)
{
    return QJsonObject{
        {QStringLiteral("name"), pin.name},
        {QStringLiteral("number"), pin.number},
        {QStringLiteral("type"), static_cast<int>(pin.type)},
        {QStringLiteral("side"), static_cast<int>(pin.side)},
        {QStringLiteral("rx"), pin.relativePos.x()},
        {QStringLiteral("ry"), pin.relativePos.y()},
        {QStringLiteral("net"), pin.netName},
        {QStringLiteral("connected"), pin.isConnected}
    };
}

static SchematicPin pinFromJson(const QJsonObject &obj)
{
    SchematicPin pin;
    pin.name = obj[QStringLiteral("name")].toString();
    pin.number = obj[QStringLiteral("number")].toString();
    pin.type = static_cast<SchematicPinType>(obj[QStringLiteral("type")].toInt());
    pin.side = static_cast<SchematicPinSide>(obj[QStringLiteral("side")].toInt());
    pin.relativePos = QPointF(obj[QStringLiteral("rx")].toDouble(),
                              obj[QStringLiteral("ry")].toDouble());
    pin.netName = obj[QStringLiteral("net")].toString();
    pin.isConnected = obj[QStringLiteral("connected")].toBool();
    return pin;
}

QJsonObject SchematicModel::toJson() const
{
    QJsonObject root;

    // Sheets
    QJsonArray sheetsArr;
    for (const auto &sheet : sheets_) {
        QJsonObject sObj;
        sObj[QStringLiteral("name")] = sheet.name;

        // Instances
        QJsonArray instArr;
        for (const auto &inst : sheet.instances) {
            QJsonObject iObj;
            iObj[QStringLiteral("id")] = inst.id;
            iObj[QStringLiteral("symbol")] = inst.symbolName;
            iObj[QStringLiteral("ref")] = inst.reference;
            iObj[QStringLiteral("value")] = inst.value;
            iObj[QStringLiteral("x")] = QString::number(inst.position.x(), 'f', 6);
            iObj[QStringLiteral("y")] = QString::number(inst.position.y(), 'f', 6);
            iObj[QStringLiteral("rot")] = inst.rotation;
            iObj[QStringLiteral("mirror")] = inst.mirrored;

            QJsonArray pinsArr;
            for (const auto &pin : inst.pins)
                pinsArr.append(pinToJson(pin));
            iObj[QStringLiteral("pins")] = pinsArr;

            instArr.append(iObj);
        }
        sObj[QStringLiteral("instances")] = instArr;

        // Wires
        QJsonArray wiresArr;
        for (const auto &wire : sheet.wires) {
            QJsonObject wObj;
            wObj[QStringLiteral("id")] = wire.id;
            wObj[QStringLiteral("net")] = wire.netName;
            QJsonArray pts;
            for (const QPointF &p : wire.points) {
                pts.append(QJsonObject{
                    {QStringLiteral("x"), QString::number(p.x(), 'f', 6)},
                    {QStringLiteral("y"), QString::number(p.y(), 'f', 6)}
                });
            }
            wObj[QStringLiteral("points")] = pts;
            wiresArr.append(wObj);
        }
        sObj[QStringLiteral("wires")] = wiresArr;

        // Labels
        QJsonArray labelsArr;
        for (const auto &label : sheet.labels) {
            labelsArr.append(QJsonObject{
                {QStringLiteral("id"), label.id},
                {QStringLiteral("net"), label.netName},
                {QStringLiteral("x"), QString::number(label.position.x(), 'f', 6)},
                {QStringLiteral("y"), QString::number(label.position.y(), 'f', 6)},
                {QStringLiteral("rot"), label.rotation}
            });
        }
        sObj[QStringLiteral("labels")] = labelsArr;

        // Power symbols
        QJsonArray pwrArr;
        for (const auto &pwr : sheet.powerSymbols) {
            pwrArr.append(QJsonObject{
                {QStringLiteral("id"), pwr.id},
                {QStringLiteral("net"), pwr.netName},
                {QStringLiteral("x"), QString::number(pwr.position.x(), 'f', 6)},
                {QStringLiteral("y"), QString::number(pwr.position.y(), 'f', 6)},
                {QStringLiteral("gnd"), pwr.isGround}
            });
        }
        sObj[QStringLiteral("power")] = pwrArr;

        sheetsArr.append(sObj);
    }

    root[QStringLiteral("sheets")] = sheetsArr;
    root[QStringLiteral("activeSheet")] = activeSheetIdx_;
    root[QStringLiteral("version")] = 1;
    return root;
}

SchematicModel SchematicModel::fromJson(const QJsonObject &obj)
{
    SchematicModel model;
    model.loadBuiltinSymbols();
    model.sheets_.clear();

    // Read a coordinate that may be stored as a double (format v0) or
    // a decimal string (format v1+) to avoid IEEE-754 precision loss.
    auto jd = [](const QJsonValue &v) -> double {
        return v.isString() ? v.toString().toDouble() : v.toDouble();
    };

    const QJsonArray sheetsArr = obj[QStringLiteral("sheets")].toArray();
    for (const auto &sheetVal : sheetsArr) {
        QJsonObject sObj = sheetVal.toObject();
        SchematicSheet sheet;
        sheet.name = sObj[QStringLiteral("name")].toString();

        const QJsonArray instArr = sObj[QStringLiteral("instances")].toArray();
        for (const auto &instVal : instArr) {
            QJsonObject iObj = instVal.toObject();
            SchematicInstance inst;
            inst.id = iObj[QStringLiteral("id")].toString();
            inst.symbolName = iObj[QStringLiteral("symbol")].toString();
            inst.reference = iObj[QStringLiteral("ref")].toString();
            inst.value = iObj[QStringLiteral("value")].toString();
            inst.position = QPointF(jd(iObj[QStringLiteral("x")]),
                                    jd(iObj[QStringLiteral("y")]));
            inst.rotation = iObj[QStringLiteral("rot")].toDouble();
            inst.mirrored = iObj[QStringLiteral("mirror")].toBool();

            const QJsonArray pinsArr = iObj[QStringLiteral("pins")].toArray();
            for (const auto &pinVal : pinsArr)
                inst.pins.append(pinFromJson(pinVal.toObject()));

            sheet.instances.append(inst);
        }

        const QJsonArray wiresArr = sObj[QStringLiteral("wires")].toArray();
        for (const auto &wireVal : wiresArr) {
            QJsonObject wObj = wireVal.toObject();
            SchematicWire wire;
            wire.id = wObj[QStringLiteral("id")].toString();
            wire.netName = wObj[QStringLiteral("net")].toString();
            const QJsonArray pts = wObj[QStringLiteral("points")].toArray();
            for (const auto &ptVal : pts) {
                QJsonObject pObj = ptVal.toObject();
                wire.points.append(QPointF(jd(pObj[QStringLiteral("x")]),
                                           jd(pObj[QStringLiteral("y")])));
            }
            sheet.wires.append(wire);
        }

        const QJsonArray labelsArr = sObj[QStringLiteral("labels")].toArray();
        for (const auto &labelVal : labelsArr) {
            QJsonObject lObj = labelVal.toObject();
            SchematicLabel label;
            label.id = lObj[QStringLiteral("id")].toString();
            label.netName = lObj[QStringLiteral("net")].toString();
            label.position = QPointF(jd(lObj[QStringLiteral("x")]),
                                     jd(lObj[QStringLiteral("y")]));
            label.rotation = lObj[QStringLiteral("rot")].toDouble();
            sheet.labels.append(label);
        }

        const QJsonArray pwrArr = sObj[QStringLiteral("power")].toArray();
        for (const auto &pwrVal : pwrArr) {
            QJsonObject pObj = pwrVal.toObject();
            SchematicPowerSymbol pwr;
            pwr.id = pObj[QStringLiteral("id")].toString();
            pwr.netName = pObj[QStringLiteral("net")].toString();
            pwr.position = QPointF(jd(pObj[QStringLiteral("x")]),
                                   jd(pObj[QStringLiteral("y")]));
            pwr.isGround = pObj[QStringLiteral("gnd")].toBool();
            sheet.powerSymbols.append(pwr);
        }

        model.sheets_.append(sheet);
    }

    model.activeSheetIdx_ = obj[QStringLiteral("activeSheet")].toInt(0);
    if (model.sheets_.isEmpty())
        model.sheets_.append(SchematicSheet());

    return model;
}

} // namespace laserapp
