// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QObject>
#include <QVector>
#include <QString>
#include <QJsonObject>

class ProfilesManager : public QObject {
    Q_OBJECT
public:
    struct MaterialProfile {
        QString name;
        double thicknessMm = 0.0;
        double speedMmPerMin = 1000.0;
        int powerPercent = 50;
        QJsonObject extras;
    };

    struct MachineProfile {
        QString name;
        double workspaceWidthMm = 400.0;
        double workspaceHeightMm = 400.0;
        QString serialPort;
        QJsonObject extras;
    };

    struct DiscoveredMachine {
        QString id;
        QString displayName;
        QString machineType;
        QString connectionStr;
        QString details;
        int confidence = 0;
    };

    static ProfilesManager &instance();

    bool load();
    bool save() const;

    const QVector<MaterialProfile> &materials() const { return materials_; }
    const QVector<MachineProfile> &machines() const { return machines_; }

    const QVector<DiscoveredMachine> &discoveredMachines() const { return discovered_; }
    void setDiscoveredMachines(const QVector<DiscoveredMachine> &machines) { discovered_ = machines; emit profilesChanged(); }
    void addDiscoveredMachine(const DiscoveredMachine &m) { discovered_.append(m); emit profilesChanged(); }
    void clearDiscoveredMachines() { discovered_.clear(); emit profilesChanged(); }

    bool addMaterial(const MaterialProfile &m);
    bool updateMaterial(const QString &oldName, const MaterialProfile &m);
    bool removeMaterial(const QString &name);

	bool addMachine(const MachineProfile &m);
	bool updateMachine(const QString &oldName, const MachineProfile &m);
	bool removeMachine(const QString &name);

    QString activeMaterialName() const { return activeMaterialName_; }
    QString activeMachineName() const { return activeMachineName_; }

    void setActiveMaterial(const QString &name);
    void setActiveMachine(const QString &name);

    MaterialProfile materialByName(const QString &name) const;
    MachineProfile machineByName(const QString &name) const;

    // Import material cutting/engraving presets from the hosted machine database
    void importMaterialPresetsForMachine(const QString &machineDbId);

    // Load all available PBR materials on demand (called when materials UI opens)
    void ensurePbrMaterialsPresent();

signals:
    void profilesChanged();

private:
    ProfilesManager();
    bool loadDefaults();
	void ensureBuiltinMachinesPresent();
    bool tryImportLegacyMaterials();
    bool loadMaterialsFromJsonFile(const QString &path, QVector<MaterialProfile> &out) const;

    QVector<MaterialProfile> materials_;
    QVector<MachineProfile> machines_;
    QVector<DiscoveredMachine> discovered_;
    QString activeMaterialName_;
    QString activeMachineName_;
    QString path_;
};
