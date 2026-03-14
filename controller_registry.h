// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once
// controller_registry.h — Central registry + factory for all controller backends.
//
// Usage:
//   ControllerRegistry::instance().registerController(info);
//   auto ctrl = ControllerRegistry::instance().create("grbl");
//   auto list = ControllerRegistry::instance().availableControllers();

#include "laser_controller.h"
#include <QVector>
#include <memory>

namespace laserapp {

class ControllerRegistry {
public:
    static ControllerRegistry &instance() {
        static ControllerRegistry reg;
        return reg;
    }

    // Register a controller backend. Called once at startup per backend.
    void registerController(const ControllerInfo &info) {
        entries_.append(info);
    }

    // All registered controller types.
    QVector<ControllerInfo> availableControllers() const { return entries_; }

    // Filter by family.
    QVector<ControllerInfo> controllersForFamily(ControllerFamily family) const {
        QVector<ControllerInfo> result;
        for (const auto &e : entries_)
            if (e.family == family) result.append(e);
        return result;
    }

    // Look up by id.
    const ControllerInfo *find(const QString &id) const {
        for (const auto &e : entries_)
            if (e.id == id) return &e;
        return nullptr;
    }

    // Look up by id (returns empty info if not found).
    ControllerInfo infoFor(const QString &id) const {
        const auto *p = find(id);
        return p ? *p : ControllerInfo{};
    }

    // Create an instance by id.
    std::unique_ptr<LaserController> create(const QString &id, QObject *parent = nullptr) const {
        const auto *info = find(id);
        if (info && info->factory)
            return info->factory(parent);
        return nullptr;
    }

private:
    ControllerRegistry() = default;
    QVector<ControllerInfo> entries_;
};

} // namespace laserapp
