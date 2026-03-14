// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "gear_material.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QDebug>

namespace geargen {

QJsonObject GearMaterial::toJson() const {
    QJsonObject obj;
    obj["name"] = name;
    obj["description"] = description;
    obj["youngsModulusGPa"] = youngsModulusGPa;
    obj["densityKgPerM3"] = densityKgPerM3;
    obj["poissonRatio"] = poissonRatio;
    obj["yieldStrengthMPa"] = yieldStrengthMPa;
    obj["ultimateStrengthMPa"] = ultimateStrengthMPa;
    obj["enduranceLimitMPa"] = enduranceLimitMPa;
    obj["thermalConductivityWPerMPerK"] = thermalConductivityWPerMPerK;
    obj["specificHeatCapacityJPerKgPerK"] = specificHeatCapacityJPerKgPerK;
    obj["hardnessHRC"] = hardnessHRC;
    obj["isHeatTreatable"] = isHeatTreatable;
    return obj;
}

GearMaterial GearMaterial::fromJson(const QJsonObject &obj) {
    GearMaterial mat;
    mat.name = obj.value("name").toString();
    mat.description = obj.value("description").toString();
    mat.youngsModulusGPa = obj.value("youngsModulusGPa").toDouble(200.0);
    mat.densityKgPerM3 = obj.value("densityKgPerM3").toDouble(7800.0);
    mat.poissonRatio = obj.value("poissonRatio").toDouble(0.3);
    mat.yieldStrengthMPa = obj.value("yieldStrengthMPa").toDouble(300.0);
    mat.ultimateStrengthMPa = obj.value("ultimateStrengthMPa").toDouble(500.0);
    mat.enduranceLimitMPa = obj.value("enduranceLimitMPa").toDouble(200.0);
    mat.thermalConductivityWPerMPerK = obj.value("thermalConductivityWPerMPerK").toDouble(50.0);
    mat.specificHeatCapacityJPerKgPerK = obj.value("specificHeatCapacityJPerKgPerK").toDouble(460.0);
    mat.hardnessHRC = obj.value("hardnessHRC").toDouble(30.0);
    mat.isHeatTreatable = obj.value("isHeatTreatable").toBool(true);
    return mat;
}

GearMaterialDatabase &GearMaterialDatabase::instance() {
    static GearMaterialDatabase instance;
    return instance;
}

GearMaterialDatabase::GearMaterialDatabase() {
    materials_ = defaultMaterials();
}

GearMaterial GearMaterialDatabase::materialByName(const QString &name) const {
    for (const auto &mat : materials_) {
        if (mat.name == name) {
            return mat;
        }
    }
    // Return first material as default if not found
    return materials_.isEmpty() ? GearMaterial() : materials_.first();
}

QVector<GearMaterial> GearMaterialDatabase::defaultMaterials() {
    QVector<GearMaterial> materials;

    // Steel materials
    {
        GearMaterial mat;
        mat.name = "1045 Carbon Steel";
        mat.description = "Medium carbon steel, commonly used for gears";
        mat.youngsModulusGPa = 200.0;
        mat.densityKgPerM3 = 7850.0;
        mat.poissonRatio = 0.29;
        mat.yieldStrengthMPa = 310.0;
        mat.ultimateStrengthMPa = 565.0;
        mat.enduranceLimitMPa = 207.0;
        mat.thermalConductivityWPerMPerK = 50.2;
        mat.specificHeatCapacityJPerKgPerK = 486.0;
        mat.hardnessHRC = 20.0;
        mat.isHeatTreatable = true;
        materials.append(mat);
    }

    {
        GearMaterial mat;
        mat.name = "4140 Alloy Steel";
        mat.description = "Chromium-molybdenum alloy steel, excellent for high-strength gears";
        mat.youngsModulusGPa = 205.0;
        mat.densityKgPerM3 = 7850.0;
        mat.poissonRatio = 0.29;
        mat.yieldStrengthMPa = 655.0;
        mat.ultimateStrengthMPa = 1020.0;
        mat.enduranceLimitMPa = 310.0;
        mat.thermalConductivityWPerMPerK = 42.6;
        mat.specificHeatCapacityJPerKgPerK = 475.0;
        mat.hardnessHRC = 35.0;
        mat.isHeatTreatable = true;
        materials.append(mat);
    }

    {
        GearMaterial mat;
        mat.name = "8620 Alloy Steel";
        mat.description = "Nickel-chromium-molybdenum alloy steel, case-hardened gears";
        mat.youngsModulusGPa = 205.0;
        mat.densityKgPerM3 = 7850.0;
        mat.poissonRatio = 0.29;
        mat.yieldStrengthMPa = 415.0;
        mat.ultimateStrengthMPa = 655.0;
        mat.enduranceLimitMPa = 248.0;
        mat.thermalConductivityWPerMPerK = 46.6;
        mat.specificHeatCapacityJPerKgPerK = 475.0;
        mat.hardnessHRC = 25.0;
        mat.isHeatTreatable = true;
        materials.append(mat);
    }

    // Cast iron materials
    {
        GearMaterial mat;
        mat.name = "Gray Cast Iron (Grade 20)";
        mat.description = "Gray cast iron, good damping properties for noise reduction";
        mat.youngsModulusGPa = 100.0;
        mat.densityKgPerM3 = 7200.0;
        mat.poissonRatio = 0.26;
        mat.yieldStrengthMPa = 138.0;
        mat.ultimateStrengthMPa = 207.0;
        mat.enduranceLimitMPa = 69.0;
        mat.thermalConductivityWPerMPerK = 53.0;
        mat.specificHeatCapacityJPerKgPerK = 460.0;
        mat.hardnessHRC = 15.0;
        mat.isHeatTreatable = false;
        materials.append(mat);
    }

    {
        GearMaterial mat;
        mat.name = "Ductile Cast Iron (Grade 60-40-18)";
        mat.description = "Ductile cast iron, higher strength than gray cast iron";
        mat.youngsModulusGPa = 170.0;
        mat.densityKgPerM3 = 7100.0;
        mat.poissonRatio = 0.28;
        mat.yieldStrengthMPa = 276.0;
        mat.ultimateStrengthMPa = 414.0;
        mat.enduranceLimitMPa = 138.0;
        mat.thermalConductivityWPerMPerK = 36.0;
        mat.specificHeatCapacityJPerKgPerK = 460.0;
        mat.hardnessHRC = 20.0;
        mat.isHeatTreatable = false;
        materials.append(mat);
    }

    // Non-ferrous materials
    {
        GearMaterial mat;
        mat.name = "Aluminum 6061-T6";
        mat.description = "Aluminum alloy, lightweight gears for low-load applications";
        mat.youngsModulusGPa = 69.0;
        mat.densityKgPerM3 = 2700.0;
        mat.poissonRatio = 0.33;
        mat.yieldStrengthMPa = 276.0;
        mat.ultimateStrengthMPa = 310.0;
        mat.enduranceLimitMPa = 97.0;
        mat.thermalConductivityWPerMPerK = 167.0;
        mat.specificHeatCapacityJPerKgPerK = 896.0;
        mat.hardnessHRC = 8.0;
        mat.isHeatTreatable = true;
        materials.append(mat);
    }

    {
        GearMaterial mat;
        mat.name = "Brass (C36000)";
        mat.description = "Free-machining brass, good for decorative and low-load gears";
        mat.youngsModulusGPa = 100.0;
        mat.densityKgPerM3 = 8500.0;
        mat.poissonRatio = 0.34;
        mat.yieldStrengthMPa = 124.0;
        mat.ultimateStrengthMPa = 338.0;
        mat.enduranceLimitMPa = 76.0;
        mat.thermalConductivityWPerMPerK = 120.0;
        mat.specificHeatCapacityJPerKgPerK = 380.0;
        mat.hardnessHRC = 5.0;
        mat.isHeatTreatable = false;
        materials.append(mat);
    }

    // Plastics
    {
        GearMaterial mat;
        mat.name = "Nylon 6/6";
        mat.description = "Engineering plastic, quiet operation, self-lubricating";
        mat.youngsModulusGPa = 2.8;
        mat.densityKgPerM3 = 1140.0;
        mat.poissonRatio = 0.39;
        mat.yieldStrengthMPa = 81.0;
        mat.ultimateStrengthMPa = 103.0;
        mat.enduranceLimitMPa = 34.0;
        mat.thermalConductivityWPerMPerK = 0.25;
        mat.specificHeatCapacityJPerKgPerK = 1670.0;
        mat.hardnessHRC = 0.0;
        mat.isHeatTreatable = false;
        materials.append(mat);
    }

    {
        GearMaterial mat;
        mat.name = "Acetal (POM)";
        mat.description = "High-performance engineering plastic, low friction";
        mat.youngsModulusGPa = 2.8;
        mat.densityKgPerM3 = 1410.0;
        mat.poissonRatio = 0.35;
        mat.yieldStrengthMPa = 67.0;
        mat.ultimateStrengthMPa = 70.0;
        mat.enduranceLimitMPa = 28.0;
        mat.thermalConductivityWPerMPerK = 0.31;
        mat.specificHeatCapacityJPerKgPerK = 1460.0;
        mat.hardnessHRC = 0.0;
        mat.isHeatTreatable = false;
        materials.append(mat);
    }

    return materials;
}

bool GearMaterialDatabase::loadFromJson(const QJsonObject &obj) {
    if (!obj.contains("materials") || !obj.value("materials").isArray()) {
        return false;
    }

    materials_.clear();
    const QJsonArray mats = obj.value("materials").toArray();
    for (const auto &val : mats) {
        if (val.isObject()) {
            materials_.append(GearMaterial::fromJson(val.toObject()));
        }
    }

    // Ensure we have at least the defaults
    if (materials_.isEmpty()) {
        materials_ = defaultMaterials();
    }

    return true;
}

QJsonObject GearMaterialDatabase::saveToJson() const {
    QJsonObject obj;
    QJsonArray mats;
    for (const auto &mat : materials_) {
        mats.append(mat.toJson());
    }
    obj["materials"] = mats;
    return obj;
}

} // namespace geargen