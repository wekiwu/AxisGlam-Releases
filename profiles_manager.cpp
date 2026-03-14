// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "profiles_manager.h"
#include "machine_database.h"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QDebug>

#include "pbr_material_manager.h"
#include "pbr_material_profile.h"

ProfilesManager &ProfilesManager::instance() {
    static ProfilesManager mgr;
    return mgr;
}

ProfilesManager::ProfilesManager() {
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir d(appData);
    if (!d.exists()) d.mkpath(".");
    path_ = d.filePath("profiles.json");
    // Fresh install: Don't create defaults or save anything. Let the app stay empty.
    if (!load()) {
        // profiles.json doesn't exist - start with empty profiles (no auto-defaults)
        materials_.clear();
        machines_.clear();
        activeMaterialName_ = "";
        activeMachineName_ = "";
        // Don't save - wait for user to make selections
    }
}

bool ProfilesManager::load() {
    QFile f(path_);
    if (!f.exists()) return false;
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray b = f.readAll();
    f.close();
    const QJsonDocument doc = QJsonDocument::fromJson(b);
    if (!doc.isObject()) return false;
    const QJsonObject root = doc.object();

    materials_.clear();
    machines_.clear();

    if (root.contains("materials") && root.value("materials").isArray()) {
        for (const auto v : root.value("materials").toArray()) {
            if (!v.isObject()) continue;
            const QJsonObject o = v.toObject();
            MaterialProfile m;
            m.name = o.value("name").toString();
            m.thicknessMm = o.value("thicknessMm").toDouble(m.thicknessMm);
            m.speedMmPerMin = o.value("speedMmPerMin").toDouble(m.speedMmPerMin);
            m.powerPercent = o.value("powerPercent").toInt(m.powerPercent);
            m.extras = o.value("extras").toObject();
            materials_.push_back(m);
        }
    }

	if (materials_.isEmpty()) {
		tryImportLegacyMaterials();
	}

	// Load PBR materials on-demand when materials selector is opened, not on startup
	// ensurePbrMaterialsPresent() is called from syncMaterialsUiFromProfiles() instead

    if (root.contains("machines") && root.value("machines").isArray()) {
        for (const auto v : root.value("machines").toArray()) {
            if (!v.isObject()) continue;
            const QJsonObject o = v.toObject();
            MachineProfile m;
            m.name = o.value("name").toString();
            m.workspaceWidthMm = o.value("workspaceWidthMm").toDouble(m.workspaceWidthMm);
            m.workspaceHeightMm = o.value("workspaceHeightMm").toDouble(m.workspaceHeightMm);
            m.serialPort = o.value("serialPort").toString();
            m.extras = o.value("extras").toObject();
            machines_.push_back(m);
        }
    }

    if (root.contains("active") && root.value("active").isObject()) {
        const QJsonObject a = root.value("active").toObject();
        activeMaterialName_ = a.value("material").toString();
        activeMachineName_ = a.value("machine").toString();
    }

	// DISABLED: Users must now add machines manually (no auto-generated defaults)
	// ensureBuiltinMachinesPresent();
	// DISABLED: Don't auto-select first machine - only use if explicitly saved in profiles.json
	// if (activeMachineName_.trimmed().isEmpty() && !machines_.isEmpty()) {
	//	activeMachineName_ = machines_.first().name;
	// }

    emit profilesChanged();
    return true;
}

void ProfilesManager::ensureBuiltinMachinesPresent() {
    auto hasByName = [&](const QString &name) {
        for (const auto &m : machines_) {
            if (m.name == name) return true;
        }
        return false;
    };

    auto addBuiltin = [&](const QString &name,
                     double w,
                     double h,
                     const QJsonObject &extras) {
        if (hasByName(name)) return;
        MachineProfile mp;
        mp.name = name;
        mp.workspaceWidthMm = w;
        mp.workspaceHeightMm = h;
        mp.extras = extras;
        machines_.push_back(mp);
    };

    // GRBL Diode Laser (reference/baseline)
    addBuiltin(
        QStringLiteral("Generic GRBL Diode"),
        400.0,
        400.0,
        QJsonObject{
            {QStringLiteral("beamWidthMm"), 0.10},
            {QStringLiteral("invertY"), true},
            {QStringLiteral("defaultPowerS"), 1000},
            {QStringLiteral("defaultFeedMmPerMin"), 800.0},
            {QStringLiteral("rapidMmPerMin"), 3000.0},
            {QStringLiteral("laserWatts"), 10},
            {QStringLiteral("machineType"), QStringLiteral("grbl_laser")},
        });

    // xTool D1 / D1 Pro family (common diode bed size).
    addBuiltin(
        QStringLiteral("xTool D1 / D1 Pro (430×400)"),
        430.0,
        400.0,
        QJsonObject{
            {QStringLiteral("beamWidthMm"), 0.08},
            {QStringLiteral("invertY"), true},
            {QStringLiteral("defaultPowerS"), 1000},
            {QStringLiteral("defaultFeedMmPerMin"), 800.0},
            {QStringLiteral("rapidMmPerMin"), 3000.0},
            {QStringLiteral("laserWatts"), 20},
            {QStringLiteral("machineType"), QStringLiteral("grbl_laser")},
            {QStringLiteral("xtoolWifiFirstClass"), true},
        });

    // Elegoo Phecda 20W — GRBL 1.1f, MKS controller, CH340 USB, 115200 baud.
    // Work area: 400×400 mm. S-value max: 1000. WiFi via built-in AP (IP-based).
    addBuiltin(
        QStringLiteral("Elegoo Phecda 20W (400×400)"),
        400.0,
        400.0,
        QJsonObject{
            {QStringLiteral("beamWidthMm"), 0.08},
            {QStringLiteral("invertY"), true},
            {QStringLiteral("defaultPowerS"), 1000},
            {QStringLiteral("defaultFeedMmPerMin"), 6000.0},
            {QStringLiteral("rapidMmPerMin"), 6000.0},
            {QStringLiteral("laserWatts"), 20},
            {QStringLiteral("machineType"), QStringLiteral("grbl_laser")},
            {QStringLiteral("laserType"), QStringLiteral("diode")},
            {QStringLiteral("firmwareFamily"), QStringLiteral("grbl")},
        });

    // Tyvok Spider S1 4'×4' — GRBL, LightBurn/LaserGRBL compatible, 60W diode.
    // Work area: 1200×1220 mm. S-value max: 1000. USB serial.
    addBuiltin(
        QStringLiteral("Tyvok Spider S1 4×4 (1200×1220)"),
        1200.0,
        1220.0,
        QJsonObject{
            {QStringLiteral("beamWidthMm"), 0.06},
            {QStringLiteral("invertY"), true},
            {QStringLiteral("defaultPowerS"), 1000},
            {QStringLiteral("defaultFeedMmPerMin"), 6000.0},
            {QStringLiteral("rapidMmPerMin"), 10000.0},
            {QStringLiteral("laserWatts"), 60},
            {QStringLiteral("machineType"), QStringLiteral("grbl_laser")},
            {QStringLiteral("laserType"), QStringLiteral("diode")},
            {QStringLiteral("firmwareFamily"), QStringLiteral("grbl")},
        });

    // Tyvok Spider S1 4'×8' — GRBL, LightBurn/LaserGRBL compatible, 60W diode.
    // Work area: 1200×2440 mm. S-value max: 1000. USB serial. Fully enclosed.
    addBuiltin(
        QStringLiteral("Tyvok Spider S1 4×8 (1200×2440)"),
        1200.0,
        2440.0,
        QJsonObject{
            {QStringLiteral("beamWidthMm"), 0.06},
            {QStringLiteral("invertY"), true},
            {QStringLiteral("defaultPowerS"), 1000},
            {QStringLiteral("defaultFeedMmPerMin"), 6000.0},
            {QStringLiteral("rapidMmPerMin"), 10000.0},
            {QStringLiteral("laserWatts"), 60},
            {QStringLiteral("machineType"), QStringLiteral("grbl_laser")},
            {QStringLiteral("laserType"), QStringLiteral("diode")},
            {QStringLiteral("firmwareFamily"), QStringLiteral("grbl")},
        });
}

void ProfilesManager::ensurePbrMaterialsPresent() {
    using laserapp::PBRMaterialManager;
    using laserapp::PBRMaterialProfile;

    auto &mgr = PBRMaterialManager::instance();
    if (!mgr.initialize()) return;

    const auto bundled = mgr.bundledMaterials();
    if (bundled.isEmpty()) return;

    auto hasByName = [&](const QString &name) {
        for (const auto &m : materials_) {
            if (m.name == name) return true;
        }
        return false;
    };

    for (const auto &meta : bundled) {
        if (!meta.isValid()) continue;
        if (hasByName(meta.displayName)) continue;

        MaterialProfile m;
        m.name = meta.displayName;
        m.thicknessMm = 3.0;
        m.speedMmPerMin = 800.0;
        m.powerPercent = 60;

        PBRMaterialProfile::setPBRData(m, meta.assetId, meta.category);
        PBRMaterialProfile::setPBRPhysicalSize(m, meta.physicalSizeMm);

        const auto resolved = mgr.materialMetadata(meta.assetId);
        PBRMaterialProfile::TexturePaths paths;
        paths.colorMap = resolved.textures.color;
        paths.normalMap = resolved.textures.normal;
        paths.roughnessMap = resolved.textures.roughness;
        paths.displacementMap = resolved.textures.displacement;
        PBRMaterialProfile::setPBRTexturePaths(m, paths);

        m.extras.insert(QStringLiteral("category"), meta.category);
        m.extras.insert(QStringLiteral("source"), QStringLiteral("ambientcg"));
        if (!resolved.textures.color.isEmpty()) {
            m.extras.insert(QStringLiteral("pbrTexturePath"), resolved.textures.color);
        }

        materials_.push_back(m);
    }

    // DISABLED: Don't auto-select first material - wait for user to explicitly select
    // if (activeMaterialName_.trimmed().isEmpty() && !materials_.isEmpty()) {
    //     activeMaterialName_ = materials_.first().name;
    // }
}


bool ProfilesManager::loadMaterialsFromJsonFile(const QString &path, QVector<MaterialProfile> &out) const {
    QFile f(path);
    if (!f.exists()) return false;
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QByteArray b = f.readAll();
    f.close();
    const QJsonDocument doc = QJsonDocument::fromJson(b);
    if (doc.isNull()) return false;
    QJsonArray arr;
    if (doc.isArray()) {
        arr = doc.array();
    } else if (doc.isObject()) {
        const QJsonObject root = doc.object();
        if (root.contains("materials") && root.value("materials").isArray()) {
            arr = root.value("materials").toArray();
        } else if (root.contains("library") && root.value("library").isArray()) {
            arr = root.value("library").toArray();
        }
    }
    if (arr.isEmpty()) return false;
    for (const auto &v : arr) {
        if (!v.isObject()) continue;
        const QJsonObject o = v.toObject();
        MaterialProfile m;
        m.name = o.value("name").toString().trimmed();
        if (m.name.isEmpty()) m.name = o.value("material").toString().trimmed();
        if (m.name.isEmpty()) continue;
        auto readDouble = [&](const char *key, double fallback) {
            const QJsonValue vv = o.value(QLatin1String(key));
            if (vv.isDouble()) return vv.toDouble(fallback);
            if (vv.isString()) return vv.toString().toDouble();
            return fallback;
        };
        m.thicknessMm = readDouble("thicknessMm", m.thicknessMm);
        if (m.thicknessMm <= 0.0) m.thicknessMm = readDouble("thickness", m.thicknessMm);
        if (m.thicknessMm <= 0.0) m.thicknessMm = readDouble("thickness_mm", m.thicknessMm);
        m.speedMmPerMin = readDouble("speedMmPerMin", m.speedMmPerMin);
        if (m.speedMmPerMin <= 0.0) m.speedMmPerMin = readDouble("speed", m.speedMmPerMin);
        if (m.speedMmPerMin <= 0.0) m.speedMmPerMin = readDouble("feed", m.speedMmPerMin);
        if (m.speedMmPerMin <= 0.0) m.speedMmPerMin = readDouble("speed_mm_min", m.speedMmPerMin);
        int power = o.value("powerPercent").toInt(m.powerPercent);
        if (power <= 0) power = o.value("power").toInt(power);
        if (power <= 0) power = o.value("power_pct").toInt(power);
        m.powerPercent = power;
        if (o.value("extras").isObject()) {
            m.extras = o.value("extras").toObject();
        }
        out.push_back(m);
    }
    return !out.isEmpty();
}

bool ProfilesManager::tryImportLegacyMaterials() {
    const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    const QString appLocal = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir appDataDir(appData);
    QStringList candidateDirs;
    if (!appData.isEmpty()) candidateDirs << appData;
    if (!appLocal.isEmpty() && appLocal != appData) candidateDirs << appLocal;
    if (appDataDir.cdUp()) {
        const QString parent = appDataDir.absolutePath();
        candidateDirs << (parent + QDir::separator() + QStringLiteral("AxisGlam"));
        candidateDirs << (parent + QDir::separator() + QStringLiteral("LaserApp"));
    }
    candidateDirs.removeDuplicates();
    const QStringList fileNames = {
        QStringLiteral("materials.json"),
        QStringLiteral("material_profiles.json"),
        QStringLiteral("material_library.json"),
        QStringLiteral("materials_library.json")
    };

    QVector<MaterialProfile> imported;
    for (const QString &dirPath : candidateDirs) {
        QDir d(dirPath);
        if (!d.exists()) continue;
        for (const QString &fileName : fileNames) {
            const QString path = d.filePath(fileName);
            QVector<MaterialProfile> temp;
            if (loadMaterialsFromJsonFile(path, temp)) {
                imported += temp;
            }
        }
    }
    if (imported.isEmpty()) return false;

    auto hasByName = [&](const QString &name) {
        for (const auto &m : materials_) if (m.name == name) return true;
        return false;
    };
    for (const auto &m : imported) {
        if (!hasByName(m.name)) {
            materials_.push_back(m);
        }
    }
    if (activeMaterialName_.trimmed().isEmpty() && !materials_.isEmpty()) {
        activeMaterialName_ = materials_.first().name;
    }
    save();
    return true;
}

bool ProfilesManager::save() const {
    QJsonObject root;
    QJsonArray mats;
    for (const auto &m : materials_) {
        QJsonObject o;
        o.insert("name", m.name);
        o.insert("thicknessMm", m.thicknessMm);
        o.insert("speedMmPerMin", m.speedMmPerMin);
        o.insert("powerPercent", m.powerPercent);
        o.insert("extras", m.extras);
        mats.append(o);
    }
    root.insert("materials", mats);

    QJsonArray macs;
    for (const auto &m : machines_) {
        QJsonObject o;
        o.insert("name", m.name);
        o.insert("workspaceWidthMm", m.workspaceWidthMm);
        o.insert("workspaceHeightMm", m.workspaceHeightMm);
        o.insert("serialPort", m.serialPort);
        o.insert("extras", m.extras);
        macs.append(o);
    }
    root.insert("machines", macs);

    QJsonObject active;
    active.insert("material", activeMaterialName_);
    active.insert("machine", activeMachineName_);
    root.insert("active", active);

    const QJsonDocument doc(root);
    QFile f(path_);
    if (!f.open(QIODevice::WriteOnly)) {
        qWarning() << "Failed to open profiles file for writing:" << path_;
        return false;
    }
    f.write(doc.toJson(QJsonDocument::Indented));
    f.close();
    return true;
}

void ProfilesManager::setActiveMaterial(const QString &name) {
    activeMaterialName_ = name;
    save();
    emit profilesChanged();
}

void ProfilesManager::setActiveMachine(const QString &name) {
    activeMachineName_ = name;
    save();
    emit profilesChanged();
}

bool ProfilesManager::addMaterial(const MaterialProfile &m) {
    if (m.name.trimmed().isEmpty()) {
        return false;
    }
    for (const auto &existing : materials_) {
        if (existing.name == m.name) {
            return false;
        }
    }
    materials_.push_back(m);
    if (activeMaterialName_.trimmed().isEmpty()) {
        activeMaterialName_ = m.name;
    }
    save();
    emit profilesChanged();
    return true;
}

bool ProfilesManager::updateMaterial(const QString &oldName, const MaterialProfile &m) {
    const QString newName = m.name.trimmed();
    if (newName.isEmpty()) {
        return false;
    }
    int idx = -1;
    for (int i = 0; i < materials_.size(); ++i) {
        if (materials_[i].name == oldName) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return false;
    }
    if (newName != oldName) {
        for (const auto &existing : materials_) {
            if (existing.name == newName) {
                return false;
            }
        }
    }
    materials_[idx] = m;
    if (activeMaterialName_ == oldName) {
        activeMaterialName_ = newName;
    }
    save();
    emit profilesChanged();
    return true;
}

bool ProfilesManager::removeMaterial(const QString &name) {
    int idx = -1;
    for (int i = 0; i < materials_.size(); ++i) {
        if (materials_[i].name == name) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return false;
    }
    materials_.removeAt(idx);
    if (activeMaterialName_ == name) {
        activeMaterialName_ = materials_.isEmpty() ? QString() : materials_.first().name;
    }
    save();
    emit profilesChanged();
    return true;
}

bool ProfilesManager::addMachine(const MachineProfile &m) {
    if (m.name.trimmed().isEmpty()) {
        return false;
    }
    for (const auto &existing : machines_) {
        if (existing.name == m.name) {
            return false;
        }
    }
    machines_.push_back(m);
    if (activeMachineName_.trimmed().isEmpty()) {
        activeMachineName_ = m.name;
    }
    save();
    emit profilesChanged();
    return true;
}

bool ProfilesManager::updateMachine(const QString &oldName, const MachineProfile &m) {
    const QString newName = m.name.trimmed();
    if (newName.isEmpty()) {
        return false;
    }
    int idx = -1;
    for (int i = 0; i < machines_.size(); ++i) {
        if (machines_[i].name == oldName) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return false;
    }
    if (newName != oldName) {
        for (const auto &existing : machines_) {
            if (existing.name == newName) {
                return false;
            }
        }
    }
    machines_[idx] = m;
    if (activeMachineName_ == oldName) {
        activeMachineName_ = newName;
    }
    save();
    emit profilesChanged();
    return true;
}

bool ProfilesManager::removeMachine(const QString &name) {
    int idx = -1;
    for (int i = 0; i < machines_.size(); ++i) {
        if (machines_[i].name == name) {
            idx = i;
            break;
        }
    }
    if (idx < 0) {
        return false;
    }
    machines_.removeAt(idx);
    ensureBuiltinMachinesPresent();
    if (activeMachineName_ == name) {
        activeMachineName_ = machines_.isEmpty() ? QString() : machines_.first().name;
    }
    save();
    emit profilesChanged();
    return true;
}

ProfilesManager::MaterialProfile ProfilesManager::materialByName(const QString &name) const {
    for (const auto &m : materials_) if (m.name == name) return m;
    return materials_.isEmpty() ? MaterialProfile() : materials_.first();
}

ProfilesManager::MachineProfile ProfilesManager::machineByName(const QString &name) const {
    for (const auto &m : machines_) if (m.name == name) return m;
    return machines_.isEmpty() ? MachineProfile() : machines_.first();
}

bool ProfilesManager::loadDefaults() {
    // DISABLED: No longer auto-generate default materials on fresh install
    // Fresh installs start completely empty - user must add materials manually
    materials_.clear();
    machines_.clear();
    activeMaterialName_ = "";
    activeMachineName_ = "";
    return false;  // Indicate no defaults were loaded
}

void ProfilesManager::importMaterialPresetsForMachine(const QString &machineDbId) {
    if (machineDbId.isEmpty()) return;

    const auto &db = MachineDatabase::instance();
    if (!db.isLoaded()) return;

    const auto entry = db.machineById(machineDbId);
    if (entry.id.isEmpty() || entry.materialPresets.isEmpty()) return;

    bool added = false;
    for (const auto &preset : entry.materialPresets) {
        for (auto it = preset.operations.begin(); it != preset.operations.end(); ++it) {
            const QString opName = it.key();    // "cut", "engrave", "score"
            const auto &op = it.value();

            const QString name = QString("%1 - %2").arg(preset.material).arg(opName);

            // Skip if a material with this name already exists
            bool exists = false;
            for (const auto &m : materials_) {
                if (m.name == name) {
                    exists = true;
                    break;
                }
            }
            if (exists) continue;

            MaterialProfile mp;
            mp.name = name;
            mp.thicknessMm = preset.thicknessMm;
            mp.speedMmPerMin = op.speedMmPerMin;
            mp.powerPercent = op.powerPercent;
            mp.extras.insert("category", preset.category);
            mp.extras.insert("machineDbId", machineDbId);
            mp.extras.insert("operation", opName);
            if (op.passes > 1) {
                mp.extras.insert("passes", op.passes);
            }

            materials_.push_back(mp);
            added = true;
        }
    }

    if (added) {
        if (activeMaterialName_.trimmed().isEmpty() && !materials_.isEmpty()) {
            activeMaterialName_ = materials_.first().name;
        }
        save();
        emit profilesChanged();
    }
}
