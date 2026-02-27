#include "pch.h"
#include "tool_3d_compartment.h"
#include "tool_icon_for.h"

#include <QToolButton>
#include <QVBoxLayout>
#include <QLabel>
#include <QFrame>
#include <QMenu>
#include <QAction>
#include <QGraphicsDropShadowEffect>
#include <QApplication>

#if !defined(__ANDROID__)

namespace laserapp {

// ============================================================================
// Constructor
// ============================================================================

Tool3dCompartment::Tool3dCompartment(QWidget *parent)
    : QWidget(parent) {
    buildUi();
}

// ============================================================================
// Build UI — matches 2D compartment look with group labels
// ============================================================================

static QLabel *makeGroupLabel(const QString &text, QWidget *parent) {
    auto *lbl = new QLabel(text, parent);
    lbl->setAlignment(Qt::AlignCenter);
    lbl->setStyleSheet(QStringLiteral(
        "QLabel {"
        "  color: rgba(140, 180, 220, 0.55);"
        "  font-size: 8px;"
        "  font-weight: 600;"
        "  letter-spacing: 1px;"
        "  padding: 0px 2px;"
        "  background: transparent;"
        "  border: none;"
        "}"));
    return lbl;
}

static QFrame *makeDivider(QWidget *parent) {
    auto *div = new QFrame(parent);
    div->setFixedHeight(1);
    div->setStyleSheet(QStringLiteral(
        "background: qlineargradient(x1:0,y1:0,x2:1,y2:0,"
        " stop:0 transparent, stop:0.2 rgba(64,180,255,0.3),"
        " stop:0.8 rgba(64,180,255,0.3), stop:1 transparent);"
        "border: none; margin: 2px 4px;"));
    return div;
}

void Tool3dCompartment::buildUi() {
    setFixedWidth(56);
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_StyledBackground, true);

    setStyleSheet(QStringLiteral(
        "Tool3dCompartment {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 rgba(18, 22, 32, 0.95), stop:0.5 rgba(12, 16, 24, 0.93),"
        "    stop:1 rgba(8, 10, 18, 0.90));"
        "  border: 1px solid rgba(64, 180, 255, 0.18);"
        "  border-top: 1px solid rgba(100, 200, 255, 0.25);"
        "  border-radius: 12px;"
        "}"
    ));

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(24);
    shadow->setOffset(2, 3);
    shadow->setColor(QColor(0, 0, 0, 90));
    setGraphicsEffect(shadow);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(4, 10, 4, 10);
    mainLayout->setSpacing(1);

    struct ToolDef {
        Tool3d tool;
        QString icon;
        QString tooltip;
        QString shortcut;
    };

    // --- Object tools ---
    mainLayout->addWidget(makeGroupLabel(QStringLiteral("OBJECT"), this));
    mainLayout->addSpacing(2);

    primitiveButton_ = addCommandButton(mainLayout, QStringLiteral("rect"),
        QStringLiteral("Add Primitive (Box default)"));

    primitiveMenu_ = new QMenu(primitiveButton_);
    auto addPrimitiveAction = [this](const QString &label, Primitive3dKind kind) {
        QAction *action = primitiveMenu_->addAction(label);
        connect(action, &QAction::triggered, this, [this, kind]() {
            emitPrimitive(kind);
        });
    };
    addPrimitiveAction(QStringLiteral("Box"), Primitive3dKind::Box);
    addPrimitiveAction(QStringLiteral("Cylinder"), Primitive3dKind::Cylinder);
    addPrimitiveAction(QStringLiteral("Sphere"), Primitive3dKind::Sphere);
    addPrimitiveAction(QStringLiteral("Cone"), Primitive3dKind::Cone);
    addPrimitiveAction(QStringLiteral("Torus"), Primitive3dKind::Torus);

    primitiveButton_->setMenu(primitiveMenu_);
    primitiveButton_->setPopupMode(QToolButton::MenuButtonPopup);
    connect(primitiveButton_, &QToolButton::clicked, this, [this]() {
        emitPrimitive(Primitive3dKind::Box);
    });

    booleanButton_ = addCommandButton(mainLayout, QStringLiteral("boolean_union"),
        QStringLiteral("Boolean Operations"));

    booleanMenu_ = new QMenu(booleanButton_);
    auto addBooleanAction = [this](const QString &label, Boolean3dOp op) {
        QAction *action = booleanMenu_->addAction(label);
        connect(action, &QAction::triggered, this, [this, op]() {
            emitBoolean(op);
        });
    };
    addBooleanAction(QStringLiteral("Union"), Boolean3dOp::Union);
    addBooleanAction(QStringLiteral("Difference"), Boolean3dOp::Difference);
    addBooleanAction(QStringLiteral("Intersection"), Boolean3dOp::Intersection);

    booleanButton_->setMenu(booleanMenu_);
    booleanButton_->setPopupMode(QToolButton::InstantPopup);

    mainLayout->addSpacing(2);

    QVector<ToolDef> objectTools = {
        {Tool3d::Select,     QStringLiteral("select"),      QStringLiteral("Select Object"),      QStringLiteral("V")},
        {Tool3d::Move,       QStringLiteral("move"),         QStringLiteral("Move"),                QStringLiteral("G")},
        {Tool3d::Rotate,     QStringLiteral("rotate"),       QStringLiteral("Rotate"),              QStringLiteral("R")},
        {Tool3d::Scale,      QStringLiteral("scale"),        QStringLiteral("Scale"),               QStringLiteral("S")},
    };

    for (const auto &td : objectTools) {
        auto *btn = addToolButton(mainLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    // Divider + Face tools
    mainLayout->addSpacing(3);
    mainLayout->addWidget(makeDivider(this));
    mainLayout->addSpacing(1);
    mainLayout->addWidget(makeGroupLabel(QStringLiteral("FACE"), this));
    mainLayout->addSpacing(2);

    QVector<ToolDef> faceTools = {
        {Tool3d::FaceSelect, QStringLiteral("faceselect"),   QStringLiteral("Select Face"),         QStringLiteral("F")},
        {Tool3d::Extrude,    QStringLiteral("extrude"),      QStringLiteral("Extrude Face"),        QStringLiteral("E")},
        {Tool3d::Inset,      QStringLiteral("inset"),        QStringLiteral("Inset Face"),          QStringLiteral("I")},
    };

    for (const auto &td : faceTools) {
        auto *btn = addToolButton(mainLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    // Divider + Topology tools
    mainLayout->addSpacing(3);
    mainLayout->addWidget(makeDivider(this));
    mainLayout->addSpacing(1);
    mainLayout->addWidget(makeGroupLabel(QStringLiteral("TOPO"), this));
    mainLayout->addSpacing(2);

    QVector<ToolDef> topoTools = {
        {Tool3d::LoopCut,    QStringLiteral("loopcut"),      QStringLiteral("Loop Cut"),            QStringLiteral("Ctrl+R")},
        {Tool3d::Knife,      QStringLiteral("knife"),        QStringLiteral("Knife"),               QStringLiteral("K")},
    };

    for (const auto &td : topoTools) {
        auto *btn = addToolButton(mainLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    mainLayout->addStretch(1);
    updateButtonStates();
}

QToolButton *Tool3dCompartment::addToolButton(QVBoxLayout *layout,
    const QString &iconName, const QString &tooltip, const QString &shortcut) {
    Q_UNUSED(shortcut)

    auto *btn = new QToolButton(this);
    btn->setIcon(toolIconFor(iconName, qApp->palette()));
    btn->setToolTip(tooltip);
    btn->setIconSize(QSize(26, 26));
    btn->setFixedSize(44, 44);
    btn->setCheckable(false);
    btn->setCursor(Qt::PointingHandCursor);

    btn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: transparent;"
        "  border: none;"
        "  border-left: 2px solid transparent;"
        "  border-radius: 6px;"
        "  padding: 2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.08);"
        "  border-left: 2px solid rgba(64, 180, 255, 0.4);"
        "}"
        "QToolButton[active=\"true\"] {"
        "  background: rgba(64, 180, 255, 0.15);"
        "  border-left: 2px solid rgba(64, 180, 255, 0.9);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.22);"
        "}"
    ));

    layout->addWidget(btn, 0, Qt::AlignHCenter);

    connect(btn, &QToolButton::clicked, this, [this, btn]() {
        for (const auto &entry : toolButtons_) {
            if (entry.button == btn) {
                setActiveTool(entry.tool);
                break;
            }
        }
    });

    return btn;
}

QToolButton *Tool3dCompartment::addCommandButton(QVBoxLayout *layout,
    const QString &iconName, const QString &tooltip) {
    auto *btn = new QToolButton(this);
    btn->setIcon(toolIconFor(iconName, qApp->palette()));
    btn->setToolTip(tooltip);
    btn->setIconSize(QSize(26, 26));
    btn->setFixedSize(44, 44);
    btn->setCursor(Qt::PointingHandCursor);

    btn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: transparent;"
        "  border: none;"
        "  border-left: 2px solid transparent;"
        "  border-radius: 6px;"
        "  padding: 2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.08);"
        "  border-left: 2px solid rgba(64, 180, 255, 0.4);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.22);"
        "}"
    ));

    layout->addWidget(btn, 0, Qt::AlignHCenter);
    return btn;
}

// ============================================================================
// Tool State
// ============================================================================

void Tool3dCompartment::setActiveTool(Tool3d tool) {
    if (activeTool_ == tool) return;
    activeTool_ = tool;
    updateButtonStates();
    emit toolChanged(tool);
}

void Tool3dCompartment::updateButtonStates() {
    for (const auto &entry : toolButtons_) {
        bool active = (entry.tool == activeTool_);
        entry.button->setProperty("active", active);
        entry.button->style()->unpolish(entry.button);
        entry.button->style()->polish(entry.button);
    }
}

void Tool3dCompartment::emitPrimitive(Primitive3dKind primitive) {
    emit primitiveRequested(primitive);
}

void Tool3dCompartment::emitBoolean(Boolean3dOp op) {
    emit booleanRequested(op);
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
