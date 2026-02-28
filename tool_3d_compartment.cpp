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

static QLabel *makeGroupLabel(const QString &text, QWidget *parent, int fontPx, int padPx) {
    auto *lbl = new QLabel(text, parent);
    lbl->setAlignment(Qt::AlignCenter);
    lbl->setStyleSheet(QStringLiteral(
        "QLabel {"
        "  color: rgba(130, 175, 220, 0.60);"
        "  font-size: %1px;"
        "  font-weight: 700;"
        "  letter-spacing: 1.5px;"
        "  padding: 2px %2px;"
        "  background: transparent;"
        "  border: none;"
        "}").arg(fontPx).arg(padPx));
    return lbl;
}

static QFrame *makeDivider(QWidget *parent, int marginV, int marginH) {
    auto *div = new QFrame(parent);
    div->setFixedHeight(1);
    div->setStyleSheet(QStringLiteral(
        "background: rgba(64, 180, 255, 0.18);"
        "border: none; margin: %1px %2px;").arg(marginV).arg(marginH));
    return div;
}

void Tool3dCompartment::buildUi() {
    uiScale_ = qBound<qreal>(1.0, devicePixelRatioF(), 1.35);
    const auto S = [this](int px) { return qMax(1, int(qRound(px * uiScale_))); };

    setFixedWidth(S(68));
    setAttribute(Qt::WA_TranslucentBackground);
    setAttribute(Qt::WA_StyledBackground, true);

    setStyleSheet(QStringLiteral(
        "Tool3dCompartment {"
        "  background: transparent;"
        "  border: none;"
        "}"
    ));

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(0);
    shadow->setOffset(0, 0);
    shadow->setColor(Qt::transparent);
    setGraphicsEffect(shadow);

    auto *mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(S(4), S(6), S(4), S(6));
    mainLayout->setSpacing(S(2));

    struct ToolDef {
        Tool3d tool;
        QString icon;
        QString tooltip;
        QString shortcut;
    };

    // --- Create group ---
    createGroup_ = new QWidget(this);
    auto *createLayout = new QVBoxLayout(createGroup_);
    createLayout->setContentsMargins(0, 0, 0, 0);
    createLayout->setSpacing(S(3));
    createLayout->addWidget(makeGroupLabel(QStringLiteral("CREATE"), this, S(9), S(3)));
    createLayout->addSpacing(S(2));

    primitiveButton_ = addCommandButton(createLayout, QStringLiteral("rect"),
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
    primitiveButton_->setPopupMode(QToolButton::DelayedPopup);
    connect(primitiveButton_, &QToolButton::clicked, this, [this]() {
        emitPrimitive(Primitive3dKind::Box);
    });

    auto *selectBtn = addToolButton(createLayout, QStringLiteral("select"),
        QStringLiteral("Select Object (V)"), QStringLiteral("V"));
    toolButtons_.append({selectBtn, Tool3d::Select});

    mainLayout->addWidget(createGroup_);

    createEditDivider_ = makeDivider(this, S(4), S(7));
    mainLayout->addWidget(createEditDivider_);

    // --- Edit group ---
    editGroup_ = new QWidget(this);
    auto *editLayout = new QVBoxLayout(editGroup_);
    editLayout->setContentsMargins(0, 0, 0, 0);
    editLayout->setSpacing(S(3));
    editLayout->addWidget(makeGroupLabel(QStringLiteral("EDIT"), this, S(9), S(3)));
    editLayout->addSpacing(S(2));

    editObjectGroup_ = new QWidget(editGroup_);
    auto *editObjectLayout = new QVBoxLayout(editObjectGroup_);
    editObjectLayout->setContentsMargins(0, 0, 0, 0);
    editObjectLayout->setSpacing(S(3));

    QVector<ToolDef> objectTools = {
        {Tool3d::Move,       QStringLiteral("move"),         QStringLiteral("Move"),                QStringLiteral("G")},
        {Tool3d::Rotate,     QStringLiteral("rotate"),       QStringLiteral("Rotate"),              QStringLiteral("R")},
        {Tool3d::Scale,      QStringLiteral("scale"),        QStringLiteral("Scale"),               QStringLiteral("S")},
    };

    for (const auto &td : objectTools) {
        auto *btn = addToolButton(editObjectLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    editLayout->addWidget(editObjectGroup_);

    editFaceGroup_ = new QWidget(editGroup_);
    auto *editFaceLayout = new QVBoxLayout(editFaceGroup_);
    editFaceLayout->setContentsMargins(0, 0, 0, 0);
    editFaceLayout->setSpacing(S(3));

    editFaceLayout->addWidget(makeGroupLabel(QStringLiteral("FACE"), this, S(9), S(3)));
    editFaceLayout->addSpacing(S(2));

    QVector<ToolDef> faceTools = {
        {Tool3d::FaceSelect, QStringLiteral("faceselect"),   QStringLiteral("Select Face"),         QStringLiteral("F")},
        {Tool3d::Extrude,    QStringLiteral("extrude"),      QStringLiteral("Extrude Face"),        QStringLiteral("E")},
        {Tool3d::Inset,      QStringLiteral("inset"),        QStringLiteral("Inset Face"),          QStringLiteral("I")},
    };

    for (const auto &td : faceTools) {
        auto *btn = addToolButton(editFaceLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    editFaceLayout->addSpacing(S(3));
    editFaceLayout->addWidget(makeDivider(this, S(4), S(7)));
    editFaceLayout->addSpacing(S(1));
    editFaceLayout->addWidget(makeGroupLabel(QStringLiteral("TOPO"), this, S(9), S(3)));
    editFaceLayout->addSpacing(S(2));

    QVector<ToolDef> topoTools = {
        {Tool3d::LoopCut,    QStringLiteral("loopcut"),      QStringLiteral("Loop Cut"),            QStringLiteral("Ctrl+R")},
        {Tool3d::Knife,      QStringLiteral("knife"),        QStringLiteral("Knife"),               QStringLiteral("K")},
    };

    for (const auto &td : topoTools) {
        auto *btn = addToolButton(editFaceLayout, td.icon,
            QStringLiteral("%1 (%2)").arg(td.tooltip, td.shortcut), td.shortcut);
        toolButtons_.append({btn, td.tool});
    }

    editLayout->addWidget(editFaceGroup_);

    mainLayout->addWidget(editGroup_);

    editBooleanDivider_ = makeDivider(this, S(4), S(7));
    mainLayout->addWidget(editBooleanDivider_);

    // --- Boolean group ---
    booleanGroup_ = new QWidget(this);
    auto *booleanLayout = new QVBoxLayout(booleanGroup_);
    booleanLayout->setContentsMargins(0, 0, 0, 0);
    booleanLayout->setSpacing(S(3));
    booleanLayout->addWidget(makeGroupLabel(QStringLiteral("BOOLEAN"), this, S(9), S(3)));
    booleanLayout->addSpacing(S(2));

    booleanButton_ = addCommandButton(booleanLayout, QStringLiteral("boolean_union"),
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
    mainLayout->addWidget(booleanGroup_);

    mainLayout->addStretch(1);
    updateButtonStates();
    updateContextStates();
}

QToolButton *Tool3dCompartment::addToolButton(QVBoxLayout *layout,
    const QString &iconName, const QString &tooltip, const QString &shortcut) {
    Q_UNUSED(shortcut)

    auto *btn = new QToolButton(this);
    btn->setIcon(toolIconFor(iconName, qApp->palette()));
    btn->setToolTip(tooltip);
    const auto S = [this](int px) { return qMax(1, int(qRound(px * uiScale_))); };
    btn->setIconSize(QSize(S(22), S(22)));
    btn->setFixedSize(S(42), S(42));
    btn->setCheckable(false);
    btn->setCursor(Qt::PointingHandCursor);

    btn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: rgba(12, 18, 28, 0.58);"
        "  border: 1px solid rgba(64, 180, 255, 0.18);"
        "  border-radius: %1px;"
        "  padding: %2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.14);"
        "  border: 1px solid rgba(64, 180, 255, 0.40);"
        "}"
        "QToolButton[active=\"true\"] {"
        "  background: rgba(64, 180, 255, 0.22);"
        "  border: 1px solid rgba(64, 180, 255, 0.72);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.26);"
        "}"
    ).arg(S(9)).arg(S(4)));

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
    const auto S = [this](int px) { return qMax(1, int(qRound(px * uiScale_))); };
    btn->setIconSize(QSize(S(22), S(22)));
    btn->setFixedSize(S(42), S(42));
    btn->setCursor(Qt::PointingHandCursor);

    btn->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: rgba(12, 18, 28, 0.58);"
        "  border: 1px solid rgba(64, 180, 255, 0.18);"
        "  border-radius: %1px;"
        "  padding: %2px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.14);"
        "  border: 1px solid rgba(64, 180, 255, 0.40);"
        "}"
        "QToolButton:pressed {"
        "  background: rgba(64, 180, 255, 0.26);"
        "}"
    ).arg(S(9)).arg(S(4)));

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

void Tool3dCompartment::setContext(int selectedCount, bool inFaceMode) {
    selectedCount_ = qMax(0, selectedCount);
    inFaceMode_ = inFaceMode;
    updateContextStates();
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

void Tool3dCompartment::updateContextStates() {
    const bool hasSelection = selectedCount_ >= 1;
    const bool multiSelection = selectedCount_ >= 2;

    const bool showCreate = !inFaceMode_;
    const bool showEdit = true;
    const bool showBoolean = true;

    if (createGroup_) createGroup_->setVisible(showCreate);
    if (editGroup_) editGroup_->setVisible(showEdit);
    if (editObjectGroup_) editObjectGroup_->setVisible(true);
    if (editFaceGroup_) editFaceGroup_->setVisible(true);
    if (booleanGroup_) booleanGroup_->setVisible(showBoolean);
    if (createEditDivider_) createEditDivider_->setVisible(showCreate && showEdit);
    if (editBooleanDivider_) editBooleanDivider_->setVisible(showEdit && showBoolean);

    if (primitiveButton_) {
        primitiveButton_->setEnabled(!inFaceMode_);
    }
    if (booleanButton_) {
        booleanButton_->setEnabled(!inFaceMode_ && multiSelection);
        booleanButton_->setToolTip(multiSelection
            ? QStringLiteral("Boolean Operations")
            : QStringLiteral("Boolean Operations (requires 2+ selected objects)"));
    }

    for (const auto &entry : toolButtons_) {
        bool enabled = true;
        QString baseTooltip;
        QString lockReason;
        switch (entry.tool) {
        case Tool3d::Select:
            baseTooltip = QStringLiteral("Select Object (V)");
            enabled = !inFaceMode_;
            if (!enabled) {
                lockReason = QStringLiteral("Exit Face Mode to use object selection");
            }
            break;
        case Tool3d::Move:
            baseTooltip = QStringLiteral("Move (G)");
            enabled = !inFaceMode_ && hasSelection;
            if (!enabled) {
                lockReason = inFaceMode_
                    ? QStringLiteral("Exit Face Mode to transform objects")
                    : QStringLiteral("Select an object to enable transform tools");
            }
            break;
        case Tool3d::Rotate:
            baseTooltip = QStringLiteral("Rotate (R)");
            enabled = !inFaceMode_ && hasSelection;
            if (!enabled) {
                lockReason = inFaceMode_
                    ? QStringLiteral("Exit Face Mode to transform objects")
                    : QStringLiteral("Select an object to enable transform tools");
            }
            break;
        case Tool3d::Scale:
            baseTooltip = QStringLiteral("Scale (S)");
            enabled = !inFaceMode_ && hasSelection;
            if (!enabled) {
                lockReason = inFaceMode_
                    ? QStringLiteral("Exit Face Mode to transform objects")
                    : QStringLiteral("Select an object to enable transform tools");
            }
            break;
        case Tool3d::FaceSelect:
            baseTooltip = QStringLiteral("Select Face (F)");
            enabled = inFaceMode_ || (!inFaceMode_ && selectedCount_ == 1);
            if (!enabled) {
                lockReason = QStringLiteral("Select exactly 1 object to unlock face tools");
            }
            break;
        case Tool3d::Extrude:
            baseTooltip = QStringLiteral("Extrude Face (E)");
            enabled = inFaceMode_ || (!inFaceMode_ && selectedCount_ == 1);
            if (!enabled) {
                lockReason = QStringLiteral("Select exactly 1 object to unlock face tools");
            }
            break;
        case Tool3d::Inset:
            baseTooltip = QStringLiteral("Inset Face (I)");
            enabled = inFaceMode_ || (!inFaceMode_ && selectedCount_ == 1);
            if (!enabled) {
                lockReason = QStringLiteral("Select exactly 1 object to unlock face tools");
            }
            break;
        case Tool3d::LoopCut:
            baseTooltip = QStringLiteral("Loop Cut (Ctrl+R)");
            enabled = inFaceMode_ || (!inFaceMode_ && selectedCount_ == 1);
            if (!enabled) {
                lockReason = QStringLiteral("Select exactly 1 object to unlock face tools");
            }
            break;
        case Tool3d::Knife:
            baseTooltip = QStringLiteral("Knife (K)");
            enabled = inFaceMode_ || (!inFaceMode_ && selectedCount_ == 1);
            if (!enabled) {
                lockReason = QStringLiteral("Select exactly 1 object to unlock face tools");
            }
            break;
        }
        entry.button->setEnabled(enabled);
        entry.button->setToolTip(!enabled && !lockReason.isEmpty() ? lockReason : baseTooltip);
    }
}

} // namespace laserapp

#endif // !defined(__ANDROID__)
