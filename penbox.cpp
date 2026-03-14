// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

// penbox.cpp — Penbox per-pass parameter control implementation.

#include "penbox.h"

#include <QSettings>
#include <QJsonDocument>
#include <QJsonArray>
#include <cmath>
#include <algorithm>

namespace laserapp {

// ── PenboxRule ──────────────────────────────────────────────────────────

double PenboxRule::valueAtPass(int pass, int totalPasses) const
{
    if (!enabled) return 0.0;
    if (totalPasses <= 1) return startValue;

    double t = static_cast<double>(pass) / (totalPasses - 1);
    t = std::clamp(t, 0.0, 1.0);

    switch (curve) {
    case PenboxCurve::Linear:
        return startValue + (endValue - startValue) * t;

    case PenboxCurve::EaseIn:
        return startValue + (endValue - startValue) * (t * t);

    case PenboxCurve::EaseOut:
        return startValue + (endValue - startValue) * (1.0 - (1.0 - t) * (1.0 - t));

    case PenboxCurve::EaseInOut: {
        double s = (t < 0.5) ? (4.0 * t * t * t)
                              : (1.0 - std::pow(-2.0 * t + 2.0, 3.0) / 2.0);
        return startValue + (endValue - startValue) * s;
    }

    case PenboxCurve::Step:
        return startValue;

    case PenboxCurve::Custom:
        if (customValues.isEmpty()) return startValue;
        if (pass < customValues.size()) return customValues[pass];
        return customValues.last();
    }

    return startValue;
}

// ── Penbox ──────────────────────────────────────────────────────────────

Penbox::PassParams Penbox::getPassParams(int pass, int totalPasses) const
{
    PassParams p;
    p.powerDelta     = power.valueAtPass(pass, totalPasses);
    p.speedDelta     = speed.valueAtPass(pass, totalPasses);
    p.zOffsetDelta   = zOffset.valueAtPass(pass, totalPasses);
    p.frequencyDelta = frequency.valueAtPass(pass, totalPasses);
    p.passOffsetMm   = passOffset.valueAtPass(pass, totalPasses);
    return p;
}

static QJsonObject ruleToJson(const PenboxRule &r)
{
    QJsonObject obj;
    obj["enabled"]    = r.enabled;
    obj["start"]      = r.startValue;
    obj["end"]        = r.endValue;
    obj["curve"]      = static_cast<int>(r.curve);
    if (!r.customValues.isEmpty()) {
        QJsonArray arr;
        for (double v : r.customValues) arr.append(v);
        obj["custom"] = arr;
    }
    return obj;
}

static PenboxRule ruleFromJson(const QJsonObject &obj)
{
    PenboxRule r;
    r.enabled    = obj.value("enabled").toBool(false);
    r.startValue = obj.value("start").toDouble(0.0);
    r.endValue   = obj.value("end").toDouble(0.0);
    r.curve      = static_cast<PenboxCurve>(obj.value("curve").toInt(0));
    if (obj.contains("custom")) {
        QJsonArray arr = obj.value("custom").toArray();
        for (const QJsonValue &v : arr)
            r.customValues.push_back(v.toDouble());
    }
    return r;
}

QJsonObject Penbox::toJson() const
{
    QJsonObject obj;
    obj["name"]       = name;
    obj["power"]      = ruleToJson(power);
    obj["speed"]      = ruleToJson(speed);
    obj["zOffset"]    = ruleToJson(zOffset);
    obj["frequency"]  = ruleToJson(frequency);
    obj["passOffset"] = ruleToJson(passOffset);
    return obj;
}

Penbox Penbox::fromJson(const QJsonObject &obj)
{
    Penbox pb;
    pb.name       = obj.value("name").toString("Default");
    pb.power      = ruleFromJson(obj.value("power").toObject());
    pb.speed      = ruleFromJson(obj.value("speed").toObject());
    pb.zOffset    = ruleFromJson(obj.value("zOffset").toObject());
    pb.frequency  = ruleFromJson(obj.value("frequency").toObject());
    pb.passOffset = ruleFromJson(obj.value("passOffset").toObject());
    return pb;
}

// ── PenboxLibrary ───────────────────────────────────────────────────────

PenboxLibrary &PenboxLibrary::instance()
{
    static PenboxLibrary lib;
    return lib;
}

PenboxLibrary::PenboxLibrary()
{
    loadDefaults();
}

void PenboxLibrary::addPenbox(const Penbox &pb)
{
    // Replace if name exists
    for (int i = 0; i < penboxes_.size(); ++i) {
        if (penboxes_[i].name == pb.name) {
            penboxes_[i] = pb;
            return;
        }
    }
    penboxes_.push_back(pb);
}

void PenboxLibrary::removePenbox(const QString &name)
{
    penboxes_.erase(
        std::remove_if(penboxes_.begin(), penboxes_.end(),
                       [&](const Penbox &pb) { return pb.name == name; }),
        penboxes_.end());
}

Penbox PenboxLibrary::getPenbox(const QString &name) const
{
    for (const auto &pb : penboxes_)
        if (pb.name == name) return pb;
    return {};
}

QVector<Penbox> PenboxLibrary::allPenboxes() const
{
    return penboxes_;
}

bool PenboxLibrary::contains(const QString &name) const
{
    for (const auto &pb : penboxes_)
        if (pb.name == name) return true;
    return false;
}

void PenboxLibrary::loadFromSettings()
{
    QSettings s;
    int count = s.beginReadArray("penbox/library");
    if (count > 0) {
        penboxes_.clear();
        for (int i = 0; i < count; ++i) {
            s.setArrayIndex(i);
            QString json = s.value("data").toString();
            QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8());
            if (!doc.isNull())
                penboxes_.push_back(Penbox::fromJson(doc.object()));
        }
    }
    s.endArray();
}

void PenboxLibrary::saveToSettings() const
{
    QSettings s;
    s.beginWriteArray("penbox/library", penboxes_.size());
    for (int i = 0; i < penboxes_.size(); ++i) {
        s.setArrayIndex(i);
        QJsonDocument doc(penboxes_[i].toJson());
        s.setValue("data", QString::fromUtf8(doc.toJson(QJsonDocument::Compact)));
    }
    s.endArray();
}

void PenboxLibrary::loadDefaults()
{
    // "Progressive Cut" — power ramps up linearly, good for thick materials
    {
        Penbox pb;
        pb.name = "Progressive Cut";
        pb.power.enabled = true;
        pb.power.startValue = -20.0; // 20% less on first pass
        pb.power.endValue = 0.0;     // full power on last pass
        pb.power.curve = PenboxCurve::Linear;
        addPenbox(pb);
    }

    // "Deep Focus" — Z steps down per pass for thick material cutting
    {
        Penbox pb;
        pb.name = "Deep Focus";
        pb.zOffset.enabled = true;
        pb.zOffset.startValue = 0.0;
        pb.zOffset.endValue = -3.0; // 3mm total depth
        pb.zOffset.curve = PenboxCurve::Linear;
        addPenbox(pb);
    }

    // "Speed Ramp" — slows down per pass for cleaner deep cuts
    {
        Penbox pb;
        pb.name = "Speed Ramp";
        pb.speed.enabled = true;
        pb.speed.startValue = 0.0;
        pb.speed.endValue = -200.0; // 200mm/min slower by last pass
        pb.speed.curve = PenboxCurve::EaseIn;
        addPenbox(pb);
    }

    // "Widening Cut" — path offset increases per pass (wider kerf)
    {
        Penbox pb;
        pb.name = "Widening Cut";
        pb.passOffset.enabled = true;
        pb.passOffset.startValue = 0.0;
        pb.passOffset.endValue = 0.5; // 0.5mm wider by last pass
        pb.passOffset.curve = PenboxCurve::Linear;
        addPenbox(pb);
    }
}

} // namespace laserapp
