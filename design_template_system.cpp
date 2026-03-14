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

    for (const auto &d : defs) {
        DesignTemplate t;
        t.id = generateId();
        t.name = QString::fromUtf8(d.name);
        t.category = QString::fromUtf8(d.category);
        t.description = QString::fromUtf8(d.desc);
        t.canvasSize = QSizeF(d.w, d.h);
        t.tags = QString::fromUtf8(d.tags).split(QLatin1Char(','));
        t.author = QStringLiteral("AxisGlam");
        t.created = QDateTime::currentDateTime();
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
