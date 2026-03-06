#include "pch.h"
#include "right_rail_compartment.h"
#include <QLabel>
#include <QGraphicsDropShadowEffect>
#include <QResizeEvent>

RightRailCompartment::RightRailCompartment(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
}

void RightRailCompartment::buildUi()
{
    setObjectName(QStringLiteral("RightRailCompartment"));
    setAttribute(Qt::WA_StyledBackground, true);
    setFixedWidth(kRailWidth);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    setStyleSheet(QStringLiteral(
        "QWidget#RightRailCompartment {"
        "  background: qlineargradient(x1:0, y1:0, x2:0, y2:1,"
        "    stop:0 rgba(14, 18, 28, 0.94), stop:0.5 rgba(10, 14, 22, 0.92),"
        "    stop:1 rgba(8, 10, 18, 0.90));"
        "  border: 1px solid rgba(64, 180, 255, 0.16);"
        "  border-left: 1px solid rgba(100, 200, 255, 0.22);"
        "  border-radius: 10px 0px 0px 10px;"
        "}"));

    auto *shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(20);
    shadow->setColor(QColor(20, 100, 200, 60));
    shadow->setOffset(-3, 0);
    setGraphicsEffect(shadow);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(0, 6, 0, 0);
    root->setSpacing(0);

    // --- Tab bar ---
    auto *tabBar = new QWidget(this);
    tabBar->setObjectName(QStringLiteral("RightRailTabBar"));
    tabBar->setAttribute(Qt::WA_StyledBackground, true);
    tabBar->setStyleSheet(QStringLiteral(
        "QWidget#RightRailTabBar { background: transparent; }"));
    tabBarLayout_ = new QHBoxLayout(tabBar);
    tabBarLayout_->setContentsMargins(6, 0, 6, 0);
    tabBarLayout_->setSpacing(2);

    const QStringList tabNames = {
        QStringLiteral("MAKE"),
        QStringLiteral("LAYERS"),
        QStringLiteral("ASSETS"),
        QStringLiteral("AI")
    };

    for (int i = 0; i < tabNames.size(); ++i) {
        auto *btn = new QPushButton(tabNames[i], tabBar);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setFixedHeight(28);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(btn, &QPushButton::clicked, this, [this, i]() {
            switchTab(i);
        });
        tabBarLayout_->addWidget(btn);
        tabButtons_.append(btn);
    }

    root->addWidget(tabBar);

    // --- Divider ---
    auto *divider = new QFrame(this);
    divider->setFrameShape(QFrame::HLine);
    divider->setFixedHeight(1);
    divider->setStyleSheet(QStringLiteral(
        "background: rgba(64, 180, 255, 0.18); border: none; margin: 4px 8px;"));
    root->addWidget(divider);

    // --- Stacked content ---
    stack_ = new QStackedWidget(this);
    stack_->setStyleSheet(QStringLiteral(
        "QStackedWidget { background: transparent; }"));
    root->addWidget(stack_, 1);

    // Create placeholder containers for each tab
    for (int i = 0; i < tabNames.size(); ++i) {
        auto *container = new QWidget(stack_);
        container->setObjectName(QStringLiteral("RightRailTab%1").arg(i));
        auto *layout = new QVBoxLayout(container);
        layout->setContentsMargins(4, 4, 4, 4);
        layout->setSpacing(0);
        stack_->addWidget(container);
    }

    // Default to LAYERS tab
    currentIndex_ = Layers;
    tabButtons_[Layers]->setChecked(true);
    stack_->setCurrentIndex(Layers);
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
        const int maxH = parentWidget()->height() - 10;
        if (height() > maxH) {
            setFixedHeight(maxH);
        } else {
            setMaximumHeight(maxH);
        }
    }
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
        "QPushButton {"
        "  background: rgba(64, 180, 255, 0.18);"
        "  color: rgba(180, 220, 255, 1.0);"
        "  border: 1px solid rgba(64, 180, 255, 0.45);"
        "  border-radius: 6px;"
        "  font-size: 10px;"
        "  font-weight: 700;"
        "  letter-spacing: 1px;"
        "  padding: 2px 4px;"
        "}"
        "QPushButton:hover {"
        "  background: rgba(64, 180, 255, 0.25);"
        "}");

    const QString inactiveStyle = QStringLiteral(
        "QPushButton {"
        "  background: transparent;"
        "  color: rgba(130, 175, 220, 0.55);"
        "  border: 1px solid transparent;"
        "  border-radius: 6px;"
        "  font-size: 10px;"
        "  font-weight: 600;"
        "  letter-spacing: 1px;"
        "  padding: 2px 4px;"
        "}"
        "QPushButton:hover {"
        "  background: rgba(64, 180, 255, 0.08);"
        "  color: rgba(180, 220, 255, 0.8);"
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
