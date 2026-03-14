// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QUuid>
#include <QVector>
#include <QHash>
#include <QJsonObject>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════
//  Schematic Symbols & Pins
// ═══════════════════════════════════════════════════════════════

enum class SchematicPinType {
    Input,
    Output,
    Bidirectional,
    Passive,
    Power,
    OpenCollector,
    OpenEmitter,
    NotConnected
};

enum class SchematicPinSide { Left, Right, Top, Bottom };

struct SchematicPin {
    QString name;
    QString number;             ///< Physical pin number on footprint
    SchematicPinType type = SchematicPinType::Passive;
    SchematicPinSide side = SchematicPinSide::Left;
    QPointF relativePos;        ///< Position relative to symbol origin
    QString netName;            ///< Assigned net (empty = unconnected)
    bool isConnected = false;
};

// ═══════════════════════════════════════════════════════════════
//  Schematic Symbol Library
// ═══════════════════════════════════════════════════════════════

struct SchematicSymbol {
    QString name;               ///< e.g. "Resistor", "ATmega328P"
    QString category;           ///< e.g. "Passive", "Microcontroller"
    QString description;
    QVector<SchematicPin> pins;
    QRectF bodyRect;            ///< Symbol body rectangle (relative)
    QString footprint;          ///< Default footprint mapping

    /// Draw instructions for the symbol body (simplified SVG-like)
    struct DrawCommand {
        enum Type { Rect, Circle, Line, Arc, Text };
        Type type = Rect;
        QPointF p1, p2;         ///< Line endpoints or rect corners
        double radius = 0.0;
        double startAngle = 0.0, spanAngle = 360.0;
        QString text;
    };
    QVector<DrawCommand> drawCommands;
};

// ═══════════════════════════════════════════════════════════════
//  Schematic Sheet (Placed Components + Wires)
// ═══════════════════════════════════════════════════════════════

struct SchematicInstance {
    QString id;
    QString symbolName;
    QString reference;          ///< "R1", "U2", "C3"
    QString value;              ///< "10k", "100nF", "ATmega328P"
    QPointF position;
    double rotation = 0.0;
    bool mirrored = false;
    QVector<SchematicPin> pins; ///< Instance-level pins (with net assignments)
};

struct SchematicWire {
    QString id;
    QVector<QPointF> points;    ///< Polyline path
    QString netName;
};

struct SchematicLabel {
    QString id;
    QString netName;
    QPointF position;
    double rotation = 0.0;
};

struct SchematicPowerSymbol {
    QString id;
    QString netName;            ///< "VCC", "GND", "+3.3V"
    QPointF position;
    bool isGround = false;
};

struct SchematicJunction {
    QPointF position;
};

struct SchematicSheet {
    QString name = QStringLiteral("Sheet1");
    QRectF sheetSize = QRectF(0, 0, 297, 210); ///< A4 landscape in mm
    QVector<SchematicInstance> instances;
    QVector<SchematicWire> wires;
    QVector<SchematicLabel> labels;
    QVector<SchematicPowerSymbol> powerSymbols;
    QVector<SchematicJunction> junctions;
};

// ═══════════════════════════════════════════════════════════════
//  Netlist
// ═══════════════════════════════════════════════════════════════

struct NetlistEntry {
    QString netName;
    struct PinRef {
        QString componentRef;   ///< "U1", "R3"
        QString pinNumber;
        QString pinName;
    };
    QVector<PinRef> connections;
};

struct Netlist {
    QVector<NetlistEntry> nets;
    QVector<SchematicInstance> components;

    bool isValid() const { return !nets.isEmpty() && !components.isEmpty(); }
};

// ═══════════════════════════════════════════════════════════════
//  Schematic Model
// ═══════════════════════════════════════════════════════════════

class SchematicModel {
public:
    SchematicModel() = default;

    // Symbol library
    void addSymbol(const SchematicSymbol &sym);
    const SchematicSymbol *findSymbol(const QString &name) const;
    QStringList symbolNames() const;
    QStringList symbolCategories() const;
    QVector<const SchematicSymbol *> symbolsByCategory(const QString &cat) const;

    // Built-in symbol library (resistor, capacitor, LED, etc.)
    void loadBuiltinSymbols();

    // Sheet operations
    SchematicSheet &activeSheet();
    const SchematicSheet &activeSheet() const;
    int sheetCount() const { return sheets_.size(); }
    void addSheet(const QString &name);
    void removeSheet(int index);
    void setActiveSheet(int index);

    // Component placement
    QString placeComponent(const QString &symbolName, const QPointF &pos,
                           const QString &value = {});
    void removeComponent(const QString &instanceId);
    void moveComponent(const QString &instanceId, const QPointF &pos);
    void rotateComponent(const QString &instanceId, double angleDeg);
    SchematicInstance *findInstance(const QString &id);

    // Wiring
    QString addWire(const QVector<QPointF> &points, const QString &netName = {});
    void removeWire(const QString &wireId);
    QString addLabel(const QString &netName, const QPointF &pos);
    QString addPowerSymbol(const QString &netName, const QPointF &pos, bool isGround);
    void addJunction(const QPointF &pos);

    // Net assignment
    void assignNet(const QString &instanceId, const QString &pinName,
                   const QString &netName);
    void autoAssignNets(); ///< Walk wires to connect pins on same net

    // Netlist extraction
    Netlist extractNetlist() const;

    // ERC (Electrical Rule Check)
    struct ErcViolation {
        enum Type {
            UnconnectedPin,
            MultipleDrivers,
            NoDriver,
            PowerPinUnconnected,
            DuplicateReference,
            MissingValue,
            FloatingNet
        };
        Type type;
        QString message;
        QString componentRef;
        QString pinName;
        QString netName;
        QPointF location;
    };
    QVector<ErcViolation> runErc() const;

    // Serialization
    QJsonObject toJson() const;
    static SchematicModel fromJson(const QJsonObject &obj);

    // Auto-numbering
    QString nextReference(const QString &prefix) const;

private:
    QVector<SchematicSymbol> library_;
    QVector<SchematicSheet> sheets_ = {SchematicSheet()};
    int activeSheetIdx_ = 0;
    int nextId_ = 1;

    QString generateId();

    // Wire-to-pin proximity matching
    struct PinLocation {
        QString instanceId;
        QString pinName;
        QPointF worldPos;
    };
    QVector<PinLocation> allPinLocations() const;
    QPointF pinWorldPos(const SchematicInstance &inst,
                        const SchematicPin &pin) const;
};

} // namespace laserapp
