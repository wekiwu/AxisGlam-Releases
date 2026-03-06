#include "pch.h"
#include "right_rail_compartment.h"
#include <QLabel>
#include <QGraphicsDropShadowEffect>
#include <QResizeEvent>
#include <QStyle>
#include <QApplication>

RightRailCompartment::RightRailCompartment(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
}

void RightRailCompartment::buildUi()
{
    setObjectName(QStringLiteral("RightRailCompartment"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(kContentWidth + kToolbarWidth + 6);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    setMinimumHeight(200);
    setMaximumHeight(kMaxRailHeight);
    setStyleSheet(QStringLiteral(
        "QWidget#RightRailCompartment {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 rgba(14, 18, 28, 0.86), stop:1 rgba(8, 10, 18, 0.82));"
        "  border: 1px solid rgba(64, 180, 255, 0.14);"
        "  border-radius: 10px;"
        "}"));

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(16);
    shadow->setColor(QColor(20, 100, 200, 46));
    shadow->setOffset(-1, 2);
    setGraphicsEffect(shadow);

    auto *root = new QHBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(4);

    auto *iconRail = new QWidget(this);
    iconRail->setObjectName(QStringLiteral("RightRailIconRail"));
    iconRail->setAttribute(Qt::WA_StyledBackground, true);
    iconRail->setFixedWidth(kToolbarWidth);
    iconRail->setStyleSheet(QStringLiteral(
        "QWidget#RightRailIconRail {"
        "  background: rgba(10, 14, 22, 0.68);"
        "  border: 1px solid rgba(64, 180, 255, 0.12);"
        "  border-radius: 8px;"
        "}"));
    auto *iconLayout = new QVBoxLayout(iconRail);
    iconLayout->setContentsMargins(4, 5, 4, 5);
    iconLayout->setSpacing(5);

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
    };

    for (const auto &def : tabs) {
        auto *btn = new QToolButton(iconRail);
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
    stack_->setStyleSheet(QStringLiteral(
        "QStackedWidget {"
        "  background: rgba(8, 12, 20, 0.72);"
        "  border: 1px solid rgba(64, 180, 255, 0.14);"
        "  border-radius: 8px;"
        "}"));
    stack_->setMinimumWidth(kContentWidth);
    stack_->setMaximumWidth(kContentWidth);
    root->addWidget(stack_, 1);
    root->addWidget(iconRail, 0, Qt::AlignTop | Qt::AlignRight);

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
    updateTabStyles();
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
    currentIndex_ = index;
    stack_->setCurrentIndex(index);
    updateTabStyles();
    emit tabChanged(index);
}

void RightRailCompartment::updateTabStyles()
{
    const QString activeStyle = QStringLiteral(
        "QToolButton {"
        "  background: rgba(64, 180, 255, 0.16);"
        "  color: rgba(180, 220, 255, 1.0);"
        "  border: 1px solid rgba(64, 180, 255, 0.38);"
        "  border-radius: 5px;"
        "  padding: 1px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.22);"
        "}");

    const QString inactiveStyle = QStringLiteral(
        "QToolButton {"
        "  background: rgba(14, 20, 30, 0.48);"
        "  border: 1px solid rgba(64, 180, 255, 0.08);"
        "  border-radius: 5px;"
        "  padding: 1px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.06);"
        "  border: 1px solid rgba(64, 180, 255, 0.2);"
        "}");

    for (int i = 0; i < tabButtons_.size(); ++i) {
        tabButtons_[i]->setChecked(i == currentIndex_);
        tabButtons_[i]->setStyleSheet(i == currentIndex_ ? activeStyle : inactiveStyle);
    }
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
