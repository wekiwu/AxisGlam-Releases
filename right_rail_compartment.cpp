// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "right_rail_compartment.h"
#include <QLabel>
#include <QGraphicsDropShadowEffect>
#include <QResizeEvent>
#include <QStyle>
#include <QApplication>
#include <QPalette>

RightRailCompartment::RightRailCompartment(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
}

void RightRailCompartment::buildUi()
{
    setObjectName(QStringLiteral("RightRailCompartment"));
    setFixedWidth(kContentWidth + kToolbarWidth + 6);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    setMinimumHeight(200);
    setMaximumHeight(kMaxRailHeight);

    const bool darkUi = palette().color(QPalette::Window).lightness() < 128;
    isDark_ = darkUi;
    // Background is painted in paintEvent — no stylesheet for the container itself.
    // Remove WA_StyledBackground so our paintEvent controls the background.
    setAttribute(Qt::WA_StyledBackground, false);

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(16);
    shadow->setColor(darkUi ? QColor(20, 100, 200, 46) : QColor(80, 100, 120, 40));
    shadow->setOffset(-1, 2);
    setGraphicsEffect(shadow);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    iconRail_ = new QWidget(this);
    iconRail_->setObjectName(QStringLiteral("RightRailIconRail"));
    iconRail_->setAttribute(Qt::WA_StyledBackground, true);
    iconRail_->setFixedWidth(kToolbarWidth);
    auto *iconLayout = new QVBoxLayout(iconRail_);
    iconLayout->setContentsMargins(4, 5, 4, 5);
    iconLayout->setSpacing(5);

    collapseBtn_ = new QToolButton(iconRail_);
    collapseBtn_->setCursor(Qt::PointingHandCursor);
    collapseBtn_->setFixedSize(28, 28);
    collapseBtn_->setAutoRaise(false);
    connect(collapseBtn_, &QToolButton::clicked, this, [this]() {
        setCollapsed(!collapsed_);
    });
    iconLayout->addWidget(collapseBtn_);

    struct TabDef {
        Tab tab;
        QString toolTip;
        QString themeIcon;
        QStyle::StandardPixmap fallback;
    };
    const QVector<TabDef> tabs = {
        {Assets, QStringLiteral("Assets"), QStringLiteral("folder-documents"), QStyle::SP_DirHomeIcon},
        {Marketplace, QStringLiteral("Marketplace"), QStringLiteral("shopping-cart"), QStyle::SP_DriveNetIcon},
        {Generate, QStringLiteral("Generators"), QStringLiteral("tools-wizard"), QStyle::SP_FileDialogNewFolder},
        {Ai, QStringLiteral("AI Tools"), QStringLiteral("applications-science"), QStyle::SP_ComputerIcon},
        {Sim, QStringLiteral("Simulation"), QStringLiteral("applications-engineering"), QStyle::SP_DesktopIcon},
    };

    for (const auto &def : tabs) {
        auto *btn = new QToolButton(iconRail_);
        btn->setCheckable(true);
        btn->setAutoExclusive(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setIcon(chooseIcon(def.themeIcon, def.fallback));
        btn->setIconSize(QSize(16, 16));
        btn->setFixedSize(28, 28);
        btn->setToolTip(def.toolTip);
        connect(btn, &QToolButton::clicked, this, [this, def]() {
            switchTab(static_cast<int>(def.tab));
        });
        iconLayout->addWidget(btn);
        tabButtons_.append(btn);
    }
    iconLayout->addStretch(1);

    stack_ = new QStackedWidget(this);
    stack_->setMinimumWidth(kContentWidth);
    stack_->setMaximumWidth(kContentWidth);
    root->addWidget(stack_, 1);
    root->addWidget(iconRail_, 0, Qt::AlignTop | Qt::AlignRight);

    for (int i = 0; i < tabs.size(); ++i) {
        auto *container = new QWidget(stack_);
        container->setObjectName(QStringLiteral("RightRailTab%1").arg(i));
        auto *layout = new QVBoxLayout(container);
        layout->setContentsMargins(4, 4, 4, 4);
        layout->setSpacing(3);
        stack_->addWidget(container);
    }

    // Default to ASSETS tab
    currentIndex_ = Assets;
    tabButtons_[Assets]->setChecked(true);
    stack_->setCurrentIndex(Assets);
    refreshThemeStyling(isDark_);
    setCollapsed(true);
}

void RightRailCompartment::refreshThemeStyling(bool dark)
{
    isDark_ = dark;
    update();  // triggers paintEvent for new background

    if (iconRail_) {
        iconRail_->setStyleSheet(isDark_
            ? QStringLiteral(
                "QWidget#RightRailIconRail {"
                "  background: rgba(10, 14, 22, 0.68);"
                "  border: 1px solid rgba(64, 180, 255, 0.12);"
                "  border-radius: 8px;"
                "}")
            : QStringLiteral(
                "QWidget#RightRailIconRail {"
                "  background: rgba(224, 232, 242, 0.96);"
                "  border: 1px solid rgba(36, 120, 185, 0.18);"
                "  border-radius: 8px;"
                "}"));
        iconRail_->style()->unpolish(iconRail_);
        iconRail_->style()->polish(iconRail_);
        iconRail_->update();
    }
    if (stack_) {
        stack_->setStyleSheet(isDark_
            ? QStringLiteral(
                "QStackedWidget {"
                "  background: rgba(8, 12, 20, 0.72);"
                "  border: 1px solid rgba(64, 180, 255, 0.14);"
                "  border-radius: 8px;"
                "}")
            : QStringLiteral(
                "QStackedWidget {"
                "  background: rgba(240, 244, 250, 0.95);"
                "  border: 1px solid rgba(36, 120, 185, 0.16);"
                "  border-radius: 8px;"
                "}"));
        stack_->style()->unpolish(stack_);
        stack_->style()->polish(stack_);
        stack_->update();
    }

    // Update shadow color
    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(16);
    shadow->setColor(isDark_ ? QColor(20, 100, 200, 46) : QColor(80, 100, 120, 40));
    shadow->setOffset(-1, 2);
    setGraphicsEffect(shadow);

    updateTabStyles();
    updateCollapseButtonVisual();
}

void RightRailCompartment::setCollapsed(bool collapsed)
{
    collapsed_ = collapsed;
    if (stack_) {
        stack_->setVisible(!collapsed_);
    }
    const int collapsedWidth = kToolbarWidth + 8;
    const int expandedWidth = kContentWidth + kToolbarWidth + 6;
    setFixedWidth(collapsed_ ? collapsedWidth : expandedWidth);
    updateCollapseButtonVisual();
    adjustSize();
    // Notify parent so it can re-anchor the rail to the canvas right edge.
    // The rail is a floating overlay (not in any QGridLayout), so this signal
    // is the only way the parent knows our width changed.
    emit railSizeChanged();
}

void RightRailCompartment::setTabContent(Tab tab, QWidget *widget)
{
    if (!widget || tab < 0 || tab >= stack_->count()) return;

    auto *container = stack_->widget(tab);
    auto *layout = container->layout();
    if (!layout) return;

    // Clear existing content
    while (layout->count() > 0) {
        auto *item = layout->takeAt(0);
        // Don't delete — we're re-parenting existing widgets
        if (item->widget()) {
            item->widget()->setParent(nullptr);
        }
        delete item;
    }

    widget->setParent(container);
    layout->addWidget(widget);
}

void RightRailCompartment::setCurrentTab(Tab tab)
{
    if (tab >= 0 && tab < stack_->count()) {
        switchTab(tab);
    }
}

RightRailCompartment::Tab RightRailCompartment::currentTab() const
{
    return static_cast<Tab>(currentIndex_);
}

QWidget *RightRailCompartment::tabContainer(Tab tab) const
{
    if (tab >= 0 && tab < stack_->count()) {
        return stack_->widget(tab);
    }
    return nullptr;
}

void RightRailCompartment::clampToParentHeight()
{
    if (parentWidget()) {
        const int maxH = qMax(200, parentWidget()->height() - 20);
        setMaximumHeight(qMin(maxH, kMaxRailHeight));
        adjustSize();
    }
}

QIcon RightRailCompartment::chooseIcon(const QString &themeName, QStyle::StandardPixmap fallback) const
{
    if (!themeName.isEmpty()) {
        const QIcon themed = QIcon::fromTheme(themeName);
        if (!themed.isNull()) {
            return themed;
        }
    }
    if (const QStyle *s = style()) {
        return s->standardIcon(fallback);
    }
    return QApplication::style()->standardIcon(fallback);
}

void RightRailCompartment::switchTab(int index)
{
    if (index < 0 || index >= stack_->count()) return;
    if (collapsed_) {
        setCollapsed(false);
    }
    currentIndex_ = index;
    stack_->setCurrentIndex(index);
    updateTabStyles();
    emit tabChanged(index);
}

void RightRailCompartment::updateTabStyles()
{
    const QString activeStyle = QStringLiteral(
        "QToolButton {"
        "  background: %1;"
        "  color: %2;"
        "  border: 1px solid %3;"
        "  border-radius: 5px;"
        "  padding: 1px;"
        "}"
        "QToolButton:hover {"
        "  background: %4;"
        "}")
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.16)") : QStringLiteral("rgba(36, 120, 185, 0.16)"))
        .arg(isDark_ ? QStringLiteral("rgba(180, 220, 255, 1.0)") : QStringLiteral("rgba(28, 56, 92, 0.95)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.38)") : QStringLiteral("rgba(36, 120, 185, 0.38)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.22)") : QStringLiteral("rgba(36, 120, 185, 0.22)"));

    const QString inactiveStyle = QStringLiteral(
        "QToolButton {"
        "  background: %1;"
        "  border: 1px solid %2;"
        "  border-radius: 5px;"
        "  padding: 1px;"
        "}"
        "QToolButton:hover {"
        "  background: %3;"
        "  border: 1px solid %4;"
        "}")
        .arg(isDark_ ? QStringLiteral("rgba(14, 20, 30, 0.48)") : QStringLiteral("rgba(220, 230, 240, 0.9)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.08)") : QStringLiteral("rgba(36, 120, 185, 0.10)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.06)") : QStringLiteral("rgba(36, 120, 185, 0.10)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.2)") : QStringLiteral("rgba(36, 120, 185, 0.22)"));

    for (int i = 0; i < tabButtons_.size(); ++i) {
        tabButtons_[i]->setChecked(i == currentIndex_);
        tabButtons_[i]->setStyleSheet(i == currentIndex_ ? activeStyle : inactiveStyle);
    }
}

void RightRailCompartment::updateCollapseButtonVisual()
{
    if (!collapseBtn_) return;
    collapseBtn_->setIcon(style()->standardIcon(collapsed_ ? QStyle::SP_ArrowLeft : QStyle::SP_ArrowRight));
    collapseBtn_->setToolTip(collapsed_ ? QStringLiteral("Expand right panel") : QStringLiteral("Collapse right panel"));

    collapseBtn_->setStyleSheet(QStringLiteral(
        "QToolButton {"
        "  background: %1;"
        "  border: 1px solid %2;"
        "  border-radius: 5px;"
        "  padding: 1px;"
        "}"
        "QToolButton:hover {"
        "  background: %3;"
        "  border: 1px solid %4;"
        "}")
        .arg(isDark_ ? QStringLiteral("rgba(14, 20, 30, 0.58)") : QStringLiteral("rgba(220, 230, 240, 0.96)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.16)") : QStringLiteral("rgba(36, 120, 185, 0.18)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.10)") : QStringLiteral("rgba(36, 120, 185, 0.12)"))
        .arg(isDark_ ? QStringLiteral("rgba(64, 180, 255, 0.28)") : QStringLiteral("rgba(36, 120, 185, 0.30)")));
}

void RightRailCompartment::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    clampToParentHeight();
}

void RightRailCompartment::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    clampToParentHeight();
}

void RightRailCompartment::paintEvent(QPaintEvent * /*event*/)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QRectF r = rect().adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal radius = 10.0;

    // Gradient background
    QLinearGradient grad(0, 0, 0, height());
    if (isDark_) {
        grad.setColorAt(0.0, QColor(14, 18, 28, 219));   // rgba(14,18,28,0.86)
        grad.setColorAt(1.0, QColor(8, 10, 18, 209));     // rgba(8,10,18,0.82)
    } else {
        grad.setColorAt(0.0, QColor(235, 240, 247, 240)); // soft cool gray
        grad.setColorAt(1.0, QColor(224, 232, 242, 235)); // slightly deeper
    }

    QPainterPath path;
    path.addRoundedRect(r, radius, radius);
    p.fillPath(path, grad);

    // Border
    const QColor border = isDark_
        ? QColor(64, 180, 255, 36)   // rgba(64,180,255,0.14)
        : QColor(36, 120, 185, 51);  // rgba(36,120,185,0.2)
    p.setPen(QPen(border, 1.0));
    p.drawPath(path);
}
