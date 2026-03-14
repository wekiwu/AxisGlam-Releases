// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QString>
#include <QVector>
#include <QJsonObject>

namespace geargen {

/**
 * GearMaterial: Database of common gear materials with mechanical properties
 * Used for strength calculations, noise analysis, and material selection
 */
struct GearMaterial {
    QString name;
    QString description;

    // Mechanical properties
    double youngsModulusGPa = 200.0;    // Young's modulus (E) in GPa
    double densityKgPerM3 = 7800.0;     // Density in kg/m³
    double poissonRatio = 0.3;          // Poisson's ratio (ν)
    double yieldStrengthMPa = 300.0;   // Yield strength in MPa
    double ultimateStrengthMPa = 500.0; // Ultimate tensile strength in MPa

    // Fatigue properties
    double enduranceLimitMPa = 200.0;  // Fatigue endurance limit in MPa

    // Thermal properties
    double thermalConductivityWPerMPerK = 50.0; // Thermal conductivity
    double specificHeatCapacityJPerKgPerK = 460.0; // Specific heat capacity

    // Manufacturing properties
    double hardnessHRC = 30.0;          // Rockwell hardness C scale
    bool isHeatTreatable = true;        // Can be heat treated

    // Convert to/from JSON for persistence
    QJsonObject toJson() const;
    static GearMaterial fromJson(const QJsonObject &obj);
};

/**
 * GearMaterialDatabase: Collection of gear materials with search and selection
 */
class GearMaterialDatabase {
public:
    static GearMaterialDatabase &instance();

    // Get all materials
    const QVector<GearMaterial> &materials() const { return materials_; }

    // Find material by name
    GearMaterial materialByName(const QString &name) const;

    // Get default materials
    static QVector<GearMaterial> defaultMaterials();

    // Load/save from/to JSON
    bool loadFromJson(const QJsonObject &obj);
    QJsonObject saveToJson() const;

private:
    GearMaterialDatabase();
    ~GearMaterialDatabase() = default;

    QVector<GearMaterial> materials_;
};

} // namespace geargen