// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QStackedWidget>
#include <QToolButton>
#include <QIcon>
#include <QStyle>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QVector>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>

/**
 * @brief Floating right-side overlay with icon tabs.
 *
 * Keeps canvas visually open by using a compact icon rail and a constrained
 * content panel for assets, marketplace, generators, and AI tools.
 */
class RightRailCompartment : public QWidget {
    Q_OBJECT
public:
    enum Tab { Assets = 0, Marketplace = 1, Generate = 2, Ai = 3, Sim = 4 };

    explicit RightRailCompartment(QWidget *parent = nullptr);
    void refreshThemeStyling(bool dark);
    void setCollapsed(bool collapsed);
    bool isCollapsed() const { return collapsed_; }

    /// Set the content widget for each tab (takes ownership)
    void setTabContent(Tab tab, QWidget *widget);

    /// Switch to a tab programmatically
    void setCurrentTab(Tab tab);
    Tab currentTab() const;

    /// Access the container for a tab (for adding content later)
    QWidget *tabContainer(Tab tab) const;

    /// Clamp height to available canvas height
    void clampToParentHeight();

signals:
    void tabChanged(int index);
    /// Emitted whenever setCollapsed changes the widget's fixed width,
    /// so the parent can re-anchor the rail to the canvas right edge.
    void railSizeChanged();

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void buildUi();
    void switchTab(int index);
    void updateTabStyles();
    void updateCollapseButtonVisual();
    QIcon chooseIcon(const QString &themeName, QStyle::StandardPixmap fallback) const;

    static constexpr int kContentWidth = 308;
    static constexpr int kToolbarWidth = 40;
    static constexpr int kMaxRailHeight = 520;

    QVector<QToolButton *> tabButtons_;
    QWidget *iconRail_ = nullptr;
    QToolButton *collapseBtn_ = nullptr;
    QStackedWidget *stack_ = nullptr;
    int currentIndex_ = 0;
    bool collapsed_ = false;
    bool isDark_ = true;
};
