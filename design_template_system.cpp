// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "design_template_system.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <algorithm>

namespace laserapp {

// ═══════════════════════════════════════════════════════════════════
// ColorPalette JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject ColorPalette::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("category")] = category;
    obj[QStringLiteral("isMaterialAware")] = isMaterialAware;
    QJsonArray arr;
    for (const auto &c : colors)
        arr.append(c.name(QColor::HexArgb));
    obj[QStringLiteral("colors")] = arr;
    return obj;
}

ColorPalette ColorPalette::fromJson(const QJsonObject &obj)
{
    ColorPalette cp;
    cp.name = obj[QStringLiteral("name")].toString();
    cp.category = obj[QStringLiteral("category")].toString();
    cp.isMaterialAware = obj[QStringLiteral("isMaterialAware")].toBool();
    const auto arr = obj[QStringLiteral("colors")].toArray();
    for (const auto &v : arr)
        cp.colors.append(QColor(v.toString()));
    return cp;
}

// ═══════════════════════════════════════════════════════════════════
// TextEffect JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject TextEffect::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("type")] = static_cast<int>(type);
    obj[QStringLiteral("color")] = color.name(QColor::HexArgb);
    obj[QStringLiteral("offsetX")] = offsetX;
    obj[QStringLiteral("offsetY")] = offsetY;
    obj[QStringLiteral("blur")] = blur;
    obj[QStringLiteral("thickness")] = thickness;
    obj[QStringLiteral("gradientEnd")] = gradientEnd.name(QColor::HexArgb);
    return obj;
}

TextEffect TextEffect::fromJson(const QJsonObject &obj)
{
    TextEffect e;
    e.type = static_cast<TextEffect::Type>(obj[QStringLiteral("type")].toInt());
    e.color = QColor(obj[QStringLiteral("color")].toString());
    e.offsetX = obj[QStringLiteral("offsetX")].toDouble(2.0);
    e.offsetY = obj[QStringLiteral("offsetY")].toDouble(2.0);
    e.blur = obj[QStringLiteral("blur")].toDouble(4.0);
    e.thickness = obj[QStringLiteral("thickness")].toDouble(1.0);
    e.gradientEnd = QColor(obj[QStringLiteral("gradientEnd")].toString());
    return e;
}

// ═══════════════════════════════════════════════════════════════════
// DesignStyle JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject DesignStyle::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("palette")] = palette.toJson();
    obj[QStringLiteral("strokeWidth")] = strokeWidth;
    obj[QStringLiteral("defaultStroke")] = defaultStroke.name(QColor::HexArgb);
    obj[QStringLiteral("defaultFill")] = defaultFill.name(QColor::HexArgb);
    obj[QStringLiteral("fontFamily")] = fontFamily;
    obj[QStringLiteral("fontSize")] = fontSize;
    obj[QStringLiteral("textEffect")] = textEffect.toJson();
    return obj;
}

DesignStyle DesignStyle::fromJson(const QJsonObject &obj)
{
    DesignStyle s;
    s.name = obj[QStringLiteral("name")].toString();
    s.palette = ColorPalette::fromJson(obj[QStringLiteral("palette")].toObject());
    s.strokeWidth = obj[QStringLiteral("strokeWidth")].toDouble(0.5);
    s.defaultStroke = QColor(obj[QStringLiteral("defaultStroke")].toString());
    s.defaultFill = QColor(obj[QStringLiteral("defaultFill")].toString());
    s.fontFamily = obj[QStringLiteral("fontFamily")].toString();
    s.fontSize = obj[QStringLiteral("fontSize")].toDouble(12.0);
    s.textEffect = TextEffect::fromJson(obj[QStringLiteral("textEffect")].toObject());
    return s;
}

// ═══════════════════════════════════════════════════════════════════
// BrandKit JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject BrandKit::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("name")] = name;
    QJsonArray colArr;
    for (const auto &c : brandColors)
        colArr.append(c.name(QColor::HexArgb));
    obj[QStringLiteral("brandColors")] = colArr;
    QJsonArray fontArr;
    for (const auto &f : fontFamilies)
        fontArr.append(f);
    obj[QStringLiteral("fontFamilies")] = fontArr;
    obj[QStringLiteral("logoPng")] = QString::fromLatin1(logoPng.toBase64());
    obj[QStringLiteral("logoSvg")] = logoSvg;
    return obj;
}

BrandKit BrandKit::fromJson(const QJsonObject &obj)
{
    BrandKit kit;
    kit.name = obj[QStringLiteral("name")].toString();
    const auto colArr = obj[QStringLiteral("brandColors")].toArray();
    for (const auto &v : colArr)
        kit.brandColors.append(QColor(v.toString()));
    const auto fontArr = obj[QStringLiteral("fontFamilies")].toArray();
    for (const auto &v : fontArr)
        kit.fontFamilies.append(v.toString());
    kit.logoPng = QByteArray::fromBase64(
        obj[QStringLiteral("logoPng")].toString().toLatin1());
    kit.logoSvg = obj[QStringLiteral("logoSvg")].toString();
    return kit;
}

// ═══════════════════════════════════════════════════════════════════
// DesignTemplate JSON
// ═══════════════════════════════════════════════════════════════════

QJsonObject DesignTemplate::toJson() const
{
    QJsonObject obj;
    obj[QStringLiteral("id")] = id;
    obj[QStringLiteral("name")] = name;
    obj[QStringLiteral("category")] = category;
    obj[QStringLiteral("subcategory")] = subcategory;
    obj[QStringLiteral("description")] = description;
    obj[QStringLiteral("canvasW")] = canvasSize.width();
    obj[QStringLiteral("canvasH")] = canvasSize.height();
    obj[QStringLiteral("documentSnapshot")] = documentSnapshot;
    QJsonArray tagArr;
    for (const auto &t : tags)
        tagArr.append(t);
    obj[QStringLiteral("tags")] = tagArr;
    obj[QStringLiteral("author")] = author;
    obj[QStringLiteral("created")] = created.toString(Qt::ISODate);
    obj[QStringLiteral("usageCount")] = usageCount;
    return obj;
}

DesignTemplate DesignTemplate::fromJson(const QJsonObject &obj)
{
    DesignTemplate t;
    t.id = obj[QStringLiteral("id")].toString();
    t.name = obj[QStringLiteral("name")].toString();
    t.category = obj[QStringLiteral("category")].toString();
    t.subcategory = obj[QStringLiteral("subcategory")].toString();
    t.description = obj[QStringLiteral("description")].toString();
    t.canvasSize = QSizeF(obj[QStringLiteral("canvasW")].toDouble(),
                          obj[QStringLiteral("canvasH")].toDouble());
    t.documentSnapshot = obj[QStringLiteral("documentSnapshot")].toObject();
    const auto tagArr = obj[QStringLiteral("tags")].toArray();
    for (const auto &v : tagArr)
        t.tags.append(v.toString());
    t.author = obj[QStringLiteral("author")].toString();
    t.created = QDateTime::fromString(obj[QStringLiteral("created")].toString(), Qt::ISODate);
    t.usageCount = obj[QStringLiteral("usageCount")].toInt();
    return t;
}

// ═══════════════════════════════════════════════════════════════════
// DesignTemplateLibrary
// ═══════════════════════════════════════════════════════════════════

QString DesignTemplateLibrary::generateId()
{
    return QStringLiteral("tmpl_%1").arg(nextId_++);
}

void DesignTemplateLibrary::addTemplate(const DesignTemplate &tmpl)
{
    DesignTemplate t = tmpl;
    if (t.id.isEmpty())
        t.id = generateId();
    if (!t.created.isValid())
        t.created = QDateTime::currentDateTime();
    templates_.append(t);
}

void DesignTemplateLibrary::removeTemplate(const QString &id)
{
    for (int i = 0; i < templates_.size(); ++i) {
        if (templates_[i].id == id) {
            templates_.removeAt(i);
            return;
        }
    }
}

const DesignTemplate *DesignTemplateLibrary::findTemplate(const QString &id) const
{
    for (const auto &t : templates_)
        if (t.id == id) return &t;
    return nullptr;
}

QVector<const DesignTemplate *> DesignTemplateLibrary::templatesByCategory(
    const QString &cat) const
{
    QVector<const DesignTemplate *> result;
    for (const auto &t : templates_)
        if (t.category.compare(cat, Qt::CaseInsensitive) == 0) result.append(&t);
    return result;
}

QStringList DesignTemplateLibrary::categories() const
{
    QSet<QString> cats;
    for (const auto &t : templates_)
        cats.insert(t.category);
    return cats.values();
}

QVector<const DesignTemplate *> DesignTemplateLibrary::searchTemplates(
    const QString &query) const
{
    QVector<const DesignTemplate *> result;
    const QString q = query.toLower();
    for (const auto &t : templates_) {
        if (t.name.toLower().contains(q) || t.description.toLower().contains(q) ||
            t.category.toLower().contains(q)) {
            result.append(&t);
            continue;
        }
        for (const auto &tag : t.tags) {
            if (tag.toLower().contains(q)) {
                result.append(&t);
                break;
            }
        }
    }
    return result;
}

QVector<const DesignTemplate *> DesignTemplateLibrary::recentTemplates(int count) const
{
    QVector<const DesignTemplate *> sorted;
    sorted.reserve(templates_.size());
    for (const auto &t : templates_)
        sorted.append(&t);
    std::sort(sorted.begin(), sorted.end(),
              [](const DesignTemplate *a, const DesignTemplate *b) {
                  return a->created > b->created;
              });
    if (sorted.size() > count) sorted.resize(count);
    return sorted;
}

QVector<const DesignTemplate *> DesignTemplateLibrary::popularTemplates(int count) const
{
    QVector<const DesignTemplate *> sorted;
    sorted.reserve(templates_.size());
    for (const auto &t : templates_)
        sorted.append(&t);
    std::sort(sorted.begin(), sorted.end(),
              [](const DesignTemplate *a, const DesignTemplate *b) {
                  return a->usageCount > b->usageCount;
              });
    if (sorted.size() > count) sorted.resize(count);
    return sorted;
}

int DesignTemplateLibrary::templateCount() const { return templates_.size(); }

// ── Built-in template thumbnails ────────────────────────────────

// Renders an SVG byte array to an 80×60 PNG thumbnail using QSvgRenderer.
// The SVG is letterboxed with 2px padding to preserve aspect ratio.
static QByteArray renderSvgThumbnail(const QByteArray &svgData)
{
    constexpr int W = 80, H = 60;
    QSvgRenderer renderer(svgData);
    QImage img(W, H, QImage::Format_ARGB32_Premultiplied);
    img.fill(QColor(28, 28, 46));
    if (renderer.isValid()) {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing);
        const QSizeF sz = renderer.defaultSize();
        if (sz.isValid() && sz.width() > 0 && sz.height() > 0) {
            const double scale = std::min((W - 4.0) / sz.width(),
                                          (H - 4.0) / sz.height());
            const double rw = sz.width() * scale;
            const double rh = sz.height() * scale;
            renderer.render(&p, QRectF((W - rw) / 2.0, (H - rh) / 2.0, rw, rh));
        } else {
            renderer.render(&p, QRectF(2, 2, W - 4, H - 4));
        }
        p.end();
    }
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    img.save(&buf, "PNG");
    return png;
}

// One compact SVG per template, ordered to match the defs[] array below.
// Colors: #ff3333=cut path, #aaaaff=engrave/score, #00aaff=open-cut accent.
static const char * const kBuiltinSvgs[] = {
    // 0: Keychain Tag 50×25
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 50 25'>"
    "<rect width='50' height='25' fill='#1c1c2e'/>"
    "<rect x='4' y='5' width='42' height='16' rx='3' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='25' cy='5' r='3' fill='none' stroke='#ff3333' stroke-width='1'/>"
    "<line x1='12' y1='13' x2='38' y2='13' stroke='#aaaaff' stroke-width='1.5' opacity='0.5'/>"
    "</svg>",

    // 1: Earring Pair 30×50
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 30 50'>"
    "<rect width='30' height='50' fill='#1c1c2e'/>"
    "<circle cx='8' cy='8' r='2.5' fill='none' stroke='#ff3333' stroke-width='1'/>"
    "<path d='M5,10 Q2,24 8,34 Q14,24 11,10' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<circle cx='22' cy='8' r='2.5' fill='none' stroke='#ff3333' stroke-width='1'/>"
    "<path d='M19,10 Q16,24 22,34 Q28,24 25,10' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "</svg>",

    // 2: Pendant Necklace 40×40
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 40 40'>"
    "<rect width='40' height='40' fill='#1c1c2e'/>"
    "<circle cx='20' cy='22' r='16' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='20' cy='22' r='10' fill='none' stroke='#aaaaff' stroke-width='0.8' opacity='0.6'/>"
    "<circle cx='20' cy='22' r='4' fill='none' stroke='#aaaaff' stroke-width='0.8' opacity='0.4'/>"
    "<circle cx='20' cy='5' r='2.5' fill='none' stroke='#ff3333' stroke-width='1'/>"
    "</svg>",

    // 3: Door Sign 200×100
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 100'>"
    "<rect width='200' height='100' fill='#1c1c2e'/>"
    "<rect x='5' y='5' width='190' height='90' rx='6' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "<rect x='13' y='13' width='174' height='74' rx='3' fill='none' stroke='#aaaaff' stroke-width='0.8' opacity='0.4'/>"
    "<rect x='22' y='38' width='156' height='8' rx='2' fill='#aaaaff' opacity='0.3'/>"
    "<rect x='35' y='52' width='130' height='5' rx='2' fill='#aaaaff' opacity='0.2'/>"
    "<circle cx='20' cy='50' r='4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<circle cx='180' cy='50' r='4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "</svg>",

    // 4: Address Plaque 300×150
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 300 150'>"
    "<rect width='300' height='150' fill='#1c1c2e'/>"
    "<rect x='5' y='5' width='290' height='140' rx='10' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "<rect x='18' y='18' width='264' height='114' rx='6' fill='none' stroke='#aaaaff' stroke-width='0.8' opacity='0.35'/>"
    "<path d='M18,45 Q150,22 282,45' stroke='#aaaaff' stroke-width='0.7' fill='none' opacity='0.3'/>"
    "<path d='M18,105 Q150,128 282,105' stroke='#aaaaff' stroke-width='0.7' fill='none' opacity='0.3'/>"
    "<rect x='60' y='58' width='180' height='16' rx='3' fill='#aaaaff' opacity='0.25'/>"
    "<rect x='90' y='80' width='120' height='10' rx='2' fill='#aaaaff' opacity='0.18'/>"
    "</svg>",

    // 5: Warning Label 100×100
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>"
    "<rect width='100' height='100' fill='#1c1c2e'/>"
    "<polygon points='50,6 96,90 4,90' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "<polygon points='50,18 86,84 14,84' fill='none' stroke='#aaaaff' stroke-width='0.8' opacity='0.3'/>"
    "<rect x='47' y='38' width='6' height='24' rx='2' fill='#ffcc33' opacity='0.7'/>"
    "<circle cx='50' cy='72' r='3.5' fill='#ffcc33' opacity='0.7'/>"
    "</svg>",

    // 6: Coaster Set 100×100
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>"
    "<rect width='100' height='100' fill='#1c1c2e'/>"
    "<circle cx='50' cy='50' r='44' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "<circle cx='50' cy='50' r='36' fill='none' stroke='#aaaaff' stroke-width='0.7' opacity='0.4'/>"
    "<circle cx='50' cy='50' r='20' fill='none' stroke='#aaaaff' stroke-width='0.7' opacity='0.4'/>"
    "<line x1='50' y1='6' x2='50' y2='94' stroke='#aaaaff' stroke-width='0.6' opacity='0.25'/>"
    "<line x1='6' y1='50' x2='94' y2='50' stroke='#aaaaff' stroke-width='0.6' opacity='0.25'/>"
    "<line x1='18' y1='18' x2='82' y2='82' stroke='#aaaaff' stroke-width='0.6' opacity='0.25'/>"
    "<line x1='82' y1='18' x2='18' y2='82' stroke='#aaaaff' stroke-width='0.6' opacity='0.25'/>"
    "</svg>",

    // 7: Wall Clock Face 300×300
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 300 300'>"
    "<rect width='300' height='300' fill='#1c1c2e'/>"
    "<circle cx='150' cy='150' r='140' fill='none' stroke='#ff3333' stroke-width='3'/>"
    "<circle cx='150' cy='150' r='128' fill='none' stroke='#aaaaff' stroke-width='0.7' opacity='0.3'/>"
    "<line x1='150' y1='20' x2='150' y2='38' stroke='#aaaaff' stroke-width='4' opacity='0.8'/>"
    "<line x1='150' y1='262' x2='150' y2='280' stroke='#aaaaff' stroke-width='4' opacity='0.8'/>"
    "<line x1='20' y1='150' x2='38' y2='150' stroke='#aaaaff' stroke-width='4' opacity='0.8'/>"
    "<line x1='262' y1='150' x2='280' y2='150' stroke='#aaaaff' stroke-width='4' opacity='0.8'/>"
    "<line x1='51' y1='51' x2='63' y2='63' stroke='#aaaaff' stroke-width='3' opacity='0.5'/>"
    "<line x1='249' y1='51' x2='237' y2='63' stroke='#aaaaff' stroke-width='3' opacity='0.5'/>"
    "<line x1='51' y1='249' x2='63' y2='237' stroke='#aaaaff' stroke-width='3' opacity='0.5'/>"
    "<line x1='249' y1='249' x2='237' y2='237' stroke='#aaaaff' stroke-width='3' opacity='0.5'/>"
    "<circle cx='150' cy='150' r='8' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "</svg>",

    // 8: Photo Frame 200×250
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 250'>"
    "<rect width='200' height='250' fill='#1c1c2e'/>"
    "<rect x='5' y='5' width='190' height='240' rx='8' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "<rect x='26' y='26' width='148' height='198' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<path d='M5,5 Q15,5 26,26' stroke='#aaaaff' stroke-width='1.2' fill='none' opacity='0.5'/>"
    "<path d='M195,5 Q185,5 174,26' stroke='#aaaaff' stroke-width='1.2' fill='none' opacity='0.5'/>"
    "<path d='M5,245 Q15,245 26,224' stroke='#aaaaff' stroke-width='1.2' fill='none' opacity='0.5'/>"
    "<path d='M195,245 Q185,245 174,224' stroke='#aaaaff' stroke-width='1.2' fill='none' opacity='0.5'/>"
    "<circle cx='15' cy='15' r='5' fill='none' stroke='#aaaaff' stroke-width='0.9' opacity='0.5'/>"
    "<circle cx='185' cy='15' r='5' fill='none' stroke='#aaaaff' stroke-width='0.9' opacity='0.5'/>"
    "<circle cx='15' cy='235' r='5' fill='none' stroke='#aaaaff' stroke-width='0.9' opacity='0.5'/>"
    "<circle cx='185' cy='235' r='5' fill='none' stroke='#aaaaff' stroke-width='0.9' opacity='0.5'/>"
    "</svg>",

    // 9: Business Card 85×55
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 85 55'>"
    "<rect width='85' height='55' fill='#1c1c2e'/>"
    "<rect x='4' y='4' width='77' height='47' rx='3' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<rect x='10' y='17' width='38' height='5' rx='1' fill='#aaaaff' opacity='0.4'/>"
    "<rect x='10' y='25' width='26' height='4' rx='1' fill='#aaaaff' opacity='0.25'/>"
    "<rect x='10' y='32' width='34' height='3' rx='1' fill='#aaaaff' opacity='0.2'/>"
    "<rect x='10' y='38' width='22' height='3' rx='1' fill='#aaaaff' opacity='0.18'/>"
    "<circle cx='64' cy='27' r='11' fill='none' stroke='#aaaaff' stroke-width='0.9' opacity='0.35'/>"
    "</svg>",

    // 10: Gift Tag 60×40
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 60 40'>"
    "<rect width='60' height='40' fill='#1c1c2e'/>"
    "<rect x='5' y='10' width='50' height='28' rx='4' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='30' cy='8' r='3.5' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<path d='M20,22 Q30,16 40,22' stroke='#aaaaff' stroke-width='1' fill='none' opacity='0.6'/>"
    "<path d='M20,22 Q30,28 40,22' stroke='#aaaaff' stroke-width='1' fill='none' opacity='0.6'/>"
    "<rect x='12' y='31' width='36' height='3' rx='1' fill='#aaaaff' opacity='0.2'/>"
    "</svg>",

    // 11: Bookmark 50×150
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 50 150'>"
    "<rect width='50' height='150' fill='#1c1c2e'/>"
    "<path d='M5,4 L45,4 L45,138 L25,148 L5,138 Z' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='25' cy='20' r='8' fill='none' stroke='#aaaaff' stroke-width='0.9' opacity='0.5'/>"
    "<rect x='10' y='36' width='30' height='4' rx='1' fill='#aaaaff' opacity='0.35'/>"
    "<rect x='12' y='44' width='26' height='3' rx='1' fill='#aaaaff' opacity='0.22'/>"
    "<rect x='12' y='58' width='26' height='2.5' rx='1' fill='none' stroke='#aaaaff' stroke-width='0.5' opacity='0.25'/>"
    "<rect x='12' y='65' width='26' height='2.5' rx='1' fill='none' stroke='#aaaaff' stroke-width='0.5' opacity='0.25'/>"
    "<rect x='12' y='72' width='26' height='2.5' rx='1' fill='none' stroke='#aaaaff' stroke-width='0.5' opacity='0.25'/>"
    "</svg>",

    // 12: Phone Stand 100×80
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 80'>"
    "<rect width='100' height='80' fill='#1c1c2e'/>"
    "<path d='M8,72 L38,8 L62,8 L62,72 Z' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<line x1='35' y1='8' x2='35' y2='44' stroke='#ff3333' stroke-width='2'/>"
    "<path d='M66,72 L66,18 L92,18 L92,72' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<line x1='66' y1='46' x2='92' y2='46' stroke='#ff3333' stroke-width='1.3'/>"
    "<line x1='74' y1='46' x2='74' y2='72' stroke='#aaaaff' stroke-width='0.8' opacity='0.4'/>"
    "</svg>",

    // 13: Cable Organizer 120×60
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 120 60'>"
    "<rect width='120' height='60' fill='#1c1c2e'/>"
    "<rect x='4' y='4' width='112' height='52' rx='4' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<path d='M20,4 L20,22 Q20,30 26,30 Q32,30 32,22 L32,4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<path d='M44,4 L44,22 Q44,30 50,30 Q56,30 56,22 L56,4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<path d='M68,4 L68,22 Q68,30 74,30 Q80,30 80,22 L80,4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<path d='M92,4 L92,22 Q92,30 98,30 Q104,30 104,22 L104,4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "</svg>",

    // 14: Box with Lid 100×100
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 100 100'>"
    "<rect width='100' height='100' fill='#1c1c2e'/>"
    "<rect x='30' y='30' width='40' height='40' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<path d='M5,30 L30,30 L30,70 L5,70' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<path d='M70,30 L95,30 L95,70 L70,70' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<rect x='30' y='5' width='40' height='25' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<rect x='30' y='70' width='40' height='25' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<line x1='5' y1='35' x2='30' y2='35' stroke='#aaaaff' stroke-width='0.5' opacity='0.3'/>"
    "<line x1='5' y1='40' x2='30' y2='40' stroke='#aaaaff' stroke-width='0.5' opacity='0.3'/>"
    "<line x1='5' y1='45' x2='30' y2='45' stroke='#aaaaff' stroke-width='0.5' opacity='0.3'/>"
    "<line x1='70' y1='35' x2='95' y2='35' stroke='#aaaaff' stroke-width='0.5' opacity='0.3'/>"
    "<line x1='70' y1='40' x2='95' y2='40' stroke='#aaaaff' stroke-width='0.5' opacity='0.3'/>"
    "<line x1='70' y1='45' x2='95' y2='45' stroke='#aaaaff' stroke-width='0.5' opacity='0.3'/>"
    "</svg>",

    // 15: Tray Insert 200×150
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 150'>"
    "<rect width='200' height='150' fill='#1c1c2e'/>"
    "<rect x='5' y='5' width='190' height='140' rx='4' fill='none' stroke='#ff3333' stroke-width='2'/>"
    "<line x1='70' y1='5' x2='70' y2='145' stroke='#ff3333' stroke-width='1.2'/>"
    "<line x1='135' y1='5' x2='135' y2='145' stroke='#ff3333' stroke-width='1.2'/>"
    "<line x1='5' y1='75' x2='195' y2='75' stroke='#ff3333' stroke-width='1.2'/>"
    "<rect x='67' y='72' width='7' height='7' fill='#1c1c2e' stroke='#ff3333' stroke-width='0.8'/>"
    "<rect x='131' y='72' width='7' height='7' fill='#1c1c2e' stroke='#ff3333' stroke-width='0.8'/>"
    "</svg>",

    // 16: Gear Set (3-piece) 150×100
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 150 100'>"
    "<rect width='150' height='100' fill='#1c1c2e'/>"
    "<circle cx='44' cy='52' r='32' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='44' cy='52' r='24' fill='none' stroke='#aaaaff' stroke-width='0.6' opacity='0.4'/>"
    "<circle cx='44' cy='52' r='6' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<circle cx='100' cy='38' r='20' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='100' cy='38' r='14' fill='none' stroke='#aaaaff' stroke-width='0.6' opacity='0.4'/>"
    "<circle cx='100' cy='38' r='4' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<circle cx='122' cy='74' r='13' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='122' cy='74' r='8' fill='none' stroke='#aaaaff' stroke-width='0.6' opacity='0.4'/>"
    "<circle cx='122' cy='74' r='3' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "</svg>",

    // 17: Cam Mechanism 120×120
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 120 120'>"
    "<rect width='120' height='120' fill='#1c1c2e'/>"
    "<ellipse cx='54' cy='62' rx='42' ry='30' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<circle cx='44' cy='62' r='6' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<rect x='100' y='18' width='8' height='84' rx='3' fill='none' stroke='#ff3333' stroke-width='1.2'/>"
    "<rect x='96' y='54' width='16' height='17' rx='3' fill='none' stroke='#aaaaff' stroke-width='0.8' opacity='0.5'/>"
    "</svg>",

    // 18: Stencil - Alphabet 300×200
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 300 200'>"
    "<rect width='300' height='200' fill='#1c1c2e'/>"
    "<rect x='4' y='4' width='292' height='192' rx='4' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<rect x='12' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='38' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='64' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='90' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='116' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='142' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='168' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='194' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='220' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='246' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='272' y='14' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='12' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='38' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='64' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='90' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='116' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='142' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='168' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "<rect x='194' y='54' width='22' height='32' rx='1' fill='none' stroke='#00aaff' stroke-width='1'/>"
    "</svg>",

    // 19: Stencil - Numbers 200×100
    "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 200 100'>"
    "<rect width='200' height='100' fill='#1c1c2e'/>"
    "<rect x='4' y='4' width='192' height='92' rx='4' fill='none' stroke='#ff3333' stroke-width='1.5'/>"
    "<rect x='12' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='32' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='52' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='72' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='92' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='112' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='132' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='152' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='172' y='15' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='1.2'/>"
    "<rect x='12' y='57' width='16' height='30' rx='2' fill='none' stroke='#00aaff' stroke-width='0.8' opacity='0.5'/>"
    "</svg>",
};
static_assert(std::size(kBuiltinSvgs) == 20,
    "kBuiltinSvgs must have exactly one entry per built-in template");

// ── Built-in templates ──────────────────────────────────────────

void DesignTemplateLibrary::loadBuiltinTemplates()
{
    struct TemplDef {
        const char *name;
        const char *category;
        const char *desc;
        double w, h;
        const char *tags;
    };

    static const TemplDef defs[] = {
        {"Keychain Tag",          "Jewelry",    "Simple keychain with text cutout",                  50,  25,  "keychain,tag,cut"},
        {"Earring Pair",          "Jewelry",    "Geometric drop earrings",                           30,  50,  "earring,jewelry,geometric"},
        {"Pendant Necklace",      "Jewelry",    "Circle pendant with engraved pattern",              40,  40,  "pendant,necklace,engrave"},
        {"Door Sign",             "Signs",      "Rectangle sign with border and text",              200, 100,  "sign,door,text"},
        {"Address Plaque",        "Signs",      "House number plaque with decorative border",       300, 150,  "address,plaque,house"},
        {"Warning Label",         "Signs",      "Triangle warning sign with icon space",            100, 100,  "warning,label,safety"},
        {"Coaster Set",           "Home Decor", "Round coaster with geometric pattern",             100, 100,  "coaster,round,pattern"},
        {"Wall Clock Face",       "Home Decor", "Clock face with Roman numeral marks",             300, 300,  "clock,wall,roman"},
        {"Photo Frame",           "Home Decor", "Decorative photo frame with ornate corners",      200, 250,  "frame,photo,ornate"},
        {"Business Card",         "Stationery", "Standard business card layout",                    85,  55,  "card,business,standard"},
        {"Gift Tag",              "Stationery", "Small gift tag with hole",                          60,  40,  "gift,tag,hole"},
        {"Bookmark",              "Stationery", "Decorative bookmark with cutout pattern",           50, 150,  "bookmark,cut,pattern"},
        {"Phone Stand",           "Gadgets",    "Interlocking phone stand pieces",                  100,  80,  "phone,stand,interlocking"},
        {"Cable Organizer",       "Gadgets",    "Desktop cable holder slots",                       120,  60,  "cable,organizer,desk"},
        {"Box with Lid",          "Packaging",  "Living-hinge box with lid",                       100, 100,  "box,lid,hinge"},
        {"Tray Insert",           "Packaging",  "Compartmented tray divider",                      200, 150,  "tray,divider,compartment"},
        {"Gear Set (3-piece)",    "Mechanical", "Meshing spur gear train",                         150, 100,  "gear,mechanical,spur"},
        {"Cam Mechanism",         "Mechanical", "Cam and follower mechanism",                      120, 120,  "cam,mechanism,follower"},
        {"Stencil - Alphabet",    "Stencils",   "Full alphabet stencil set A-Z",                   300, 200,  "stencil,alphabet,letters"},
        {"Stencil - Numbers",     "Stencils",   "Number stencil set 0-9",                          200, 100,  "stencil,numbers,digits"},
    };

    for (int i = 0; i < static_cast<int>(std::size(defs)); ++i) {
        const auto &d = defs[i];
        DesignTemplate t;
        t.id = generateId();
        t.name = QString::fromUtf8(d.name);
        t.category = QString::fromUtf8(d.category);
        t.description = QString::fromUtf8(d.desc);
        t.canvasSize = QSizeF(d.w, d.h);
        t.tags = QString::fromUtf8(d.tags).split(QLatin1Char(','));
        t.author = QStringLiteral("AxisGlam");
        t.created = QDateTime::currentDateTime();
        if (i < static_cast<int>(std::size(kBuiltinSvgs)))
            t.thumbnailPng = renderSvgThumbnail(QByteArray(kBuiltinSvgs[i]));
        templates_.append(t);
    }
}

// ── Brand kit ───────────────────────────────────────────────────

void DesignTemplateLibrary::setBrandKit(const BrandKit &kit) { brandKit_ = kit; hasBrandKit_ = true; }
const BrandKit &DesignTemplateLibrary::brandKit() const { return brandKit_; }
bool DesignTemplateLibrary::hasBrandKit() const { return hasBrandKit_; }

// ── Color palettes ──────────────────────────────────────────────

void DesignTemplateLibrary::addPalette(const ColorPalette &palette) { palettes_.append(palette); }

void DesignTemplateLibrary::removePalette(const QString &name)
{
    for (int i = 0; i < palettes_.size(); ++i) {
        if (palettes_[i].name == name) { palettes_.removeAt(i); return; }
    }
}

QVector<ColorPalette> DesignTemplateLibrary::palettes() const { return palettes_; }

void DesignTemplateLibrary::loadBuiltinPalettes()
{
    auto makePalette = [](const char *name, const char *cat, bool matAware,
                          std::initializer_list<QColor> cols) {
        ColorPalette p;
        p.name = QString::fromUtf8(name);
        p.category = QString::fromUtf8(cat);
        p.isMaterialAware = matAware;
        p.colors = QVector<QColor>(cols);
        return p;
    };

    palettes_.append(makePalette("Natural Wood", "Material", true,
        {QColor(139, 90, 43), QColor(160, 120, 60), QColor(205, 170, 110),
         QColor(222, 195, 140), QColor(245, 222, 179)}));

    palettes_.append(makePalette("Acrylic Neon", "Material", true,
        {QColor(255, 0, 102), QColor(0, 255, 128), QColor(0, 200, 255),
         QColor(255, 255, 0), QColor(200, 0, 255)}));

    palettes_.append(makePalette("Leather Tones", "Material", true,
        {QColor(101, 67, 33), QColor(139, 90, 43), QColor(184, 134, 11),
         QColor(210, 180, 140), QColor(60, 40, 20)}));

    palettes_.append(makePalette("Metal Industrial", "Material", true,
        {QColor(64, 64, 64), QColor(128, 128, 128), QColor(192, 192, 192),
         QColor(169, 169, 169), QColor(105, 105, 105)}));

    palettes_.append(makePalette("Warm Sunset", "Aesthetic", false,
        {QColor(255, 94, 77), QColor(255, 154, 0), QColor(255, 206, 86),
         QColor(255, 99, 132), QColor(128, 0, 0)}));

    palettes_.append(makePalette("Cool Ocean", "Aesthetic", false,
        {QColor(0, 119, 190), QColor(0, 180, 216), QColor(144, 224, 239),
         QColor(202, 240, 248), QColor(3, 4, 94)}));

    palettes_.append(makePalette("Monochrome", "Classic", false,
        {QColor(0, 0, 0), QColor(64, 64, 64), QColor(128, 128, 128),
         QColor(192, 192, 192), QColor(255, 255, 255)}));

    palettes_.append(makePalette("Pastel Garden", "Aesthetic", false,
        {QColor(255, 179, 186), QColor(255, 223, 186), QColor(255, 255, 186),
         QColor(186, 255, 201), QColor(186, 225, 255)}));
}

// ── Design styles ───────────────────────────────────────────────

void DesignTemplateLibrary::addStyle(const DesignStyle &style) { styles_.append(style); }
QVector<DesignStyle> DesignTemplateLibrary::styles() const { return styles_; }

void DesignTemplateLibrary::loadBuiltinStyles()
{
    {
        DesignStyle s;
        s.name = QStringLiteral("Clean Minimal");
        s.strokeWidth = 0.3;
        s.defaultStroke = QColor(40, 40, 40);
        s.fontFamily = QStringLiteral("Helvetica");
        s.fontSize = 10.0;
        styles_.append(s);
    }
    {
        DesignStyle s;
        s.name = QStringLiteral("Bold Industrial");
        s.strokeWidth = 1.0;
        s.defaultStroke = QColor(0, 0, 0);
        s.fontFamily = QStringLiteral("Impact");
        s.fontSize = 16.0;
        s.textEffect.type = TextEffect::Outline;
        s.textEffect.thickness = 2.0;
        s.textEffect.color = QColor(255, 255, 255);
        styles_.append(s);
    }
    {
        DesignStyle s;
        s.name = QStringLiteral("Elegant Script");
        s.strokeWidth = 0.2;
        s.defaultStroke = QColor(80, 60, 40);
        s.fontFamily = QStringLiteral("Georgia");
        s.fontSize = 14.0;
        s.textEffect.type = TextEffect::Shadow;
        s.textEffect.offsetX = 1.0;
        s.textEffect.offsetY = 1.0;
        s.textEffect.blur = 2.0;
        styles_.append(s);
    }
    {
        DesignStyle s;
        s.name = QStringLiteral("Neon Glow");
        s.strokeWidth = 0.5;
        s.defaultStroke = QColor(0, 255, 200);
        s.defaultFill = QColor(0, 0, 0, 0);
        s.fontFamily = QStringLiteral("Courier");
        s.fontSize = 12.0;
        s.textEffect.type = TextEffect::Glow;
        s.textEffect.color = QColor(0, 255, 200, 180);
        s.textEffect.blur = 6.0;
        styles_.append(s);
    }
}

// ═══════════════════════════════════════════════════════════════════
// Magic Resize
// ═══════════════════════════════════════════════════════════════════

QJsonObject DesignTemplateLibrary::resizeDocument(const QJsonObject &docJson,
                                                  const QSizeF &newSize,
                                                  bool maintainAspect)
{
    QJsonObject result = docJson;
    const double oldW = docJson[QStringLiteral("width")].toDouble(1.0);
    const double oldH = docJson[QStringLiteral("height")].toDouble(1.0);
    if (oldW <= 0 || oldH <= 0) return result;

    double scaleX = newSize.width() / oldW;
    double scaleY = newSize.height() / oldH;

    if (maintainAspect) {
        const double uniformScale = std::min(scaleX, scaleY);
        scaleX = uniformScale;
        scaleY = uniformScale;
    }

    result[QStringLiteral("width")] = newSize.width();
    result[QStringLiteral("height")] = newSize.height();

    // Scale shapes
    if (result.contains(QStringLiteral("shapes"))) {
        QJsonArray shapes = result[QStringLiteral("shapes")].toArray();
        for (int i = 0; i < shapes.size(); ++i) {
            QJsonObject shape = shapes[i].toObject();
            // Scale position
            if (shape.contains(QStringLiteral("x")))
                shape[QStringLiteral("x")] = shape[QStringLiteral("x")].toDouble() * scaleX;
            if (shape.contains(QStringLiteral("y")))
                shape[QStringLiteral("y")] = shape[QStringLiteral("y")].toDouble() * scaleY;
            // Scale dimensions
            if (shape.contains(QStringLiteral("width")))
                shape[QStringLiteral("width")] = shape[QStringLiteral("width")].toDouble() * scaleX;
            if (shape.contains(QStringLiteral("height")))
                shape[QStringLiteral("height")] = shape[QStringLiteral("height")].toDouble() * scaleY;
            // Scale radius
            if (shape.contains(QStringLiteral("r")))
                shape[QStringLiteral("r")] = shape[QStringLiteral("r")].toDouble() * std::min(scaleX, scaleY);
            if (shape.contains(QStringLiteral("rx")))
                shape[QStringLiteral("rx")] = shape[QStringLiteral("rx")].toDouble() * scaleX;
            if (shape.contains(QStringLiteral("ry")))
                shape[QStringLiteral("ry")] = shape[QStringLiteral("ry")].toDouble() * scaleY;
            // Scale stroke width
            if (shape.contains(QStringLiteral("strokeWidth")))
                shape[QStringLiteral("strokeWidth")] = shape[QStringLiteral("strokeWidth")].toDouble() * std::min(scaleX, scaleY);
            // Scale font size
            if (shape.contains(QStringLiteral("fontSize")))
                shape[QStringLiteral("fontSize")] = shape[QStringLiteral("fontSize")].toDouble() * std::min(scaleX, scaleY);

            shapes[i] = shape;
        }
        result[QStringLiteral("shapes")] = shapes;
    }

    return result;
}

// ═══════════════════════════════════════════════════════════════════
// Library Serialization
// ═══════════════════════════════════════════════════════════════════

QJsonObject DesignTemplateLibrary::toJson() const
{
    QJsonObject obj;
    QJsonArray tmplArr;
    for (const auto &t : templates_)
        tmplArr.append(t.toJson());
    obj[QStringLiteral("templates")] = tmplArr;

    QJsonArray palArr;
    for (const auto &p : palettes_)
        palArr.append(p.toJson());
    obj[QStringLiteral("palettes")] = palArr;

    QJsonArray styleArr;
    for (const auto &s : styles_)
        styleArr.append(s.toJson());
    obj[QStringLiteral("styles")] = styleArr;

    if (hasBrandKit_)
        obj[QStringLiteral("brandKit")] = brandKit_.toJson();

    return obj;
}

DesignTemplateLibrary DesignTemplateLibrary::fromJson(const QJsonObject &obj)
{
    DesignTemplateLibrary lib;
    const auto tmplArr = obj[QStringLiteral("templates")].toArray();
    for (const auto &v : tmplArr)
        lib.templates_.append(DesignTemplate::fromJson(v.toObject()));

    const auto palArr = obj[QStringLiteral("palettes")].toArray();
    for (const auto &v : palArr)
        lib.palettes_.append(ColorPalette::fromJson(v.toObject()));

    const auto styleArr = obj[QStringLiteral("styles")].toArray();
    for (const auto &v : styleArr)
        lib.styles_.append(DesignStyle::fromJson(v.toObject()));

    if (obj.contains(QStringLiteral("brandKit"))) {
        lib.brandKit_ = BrandKit::fromJson(obj[QStringLiteral("brandKit")].toObject());
        lib.hasBrandKit_ = true;
    }

    // Rebuild nextId_
    for (const auto &t : lib.templates_) {
        bool ok;
        int num = t.id.mid(5).toInt(&ok);
        if (ok && num >= lib.nextId_) lib.nextId_ = num + 1;
    }

    return lib;
}

} // namespace laserapp
