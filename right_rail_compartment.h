#pragma once

#include <QWidget>
#include <QStackedWidget>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QVector>

/**
 * @brief Unified right-side panel with tab strip (MAKE | LAYERS | ASSETS | AI).
 *
 * Replaces the separate floating layer palette, asset library dock, and AI tools
 * compartment with a single, always-visible panel anchored to the right edge of the canvas.
 */
class RightRailCompartment : public QWidget {
    Q_OBJECT
public:
    enum Tab { Make = 0, Layers = 1, Assets = 2, Ai = 3 };

    explicit RightRailCompartment(QWidget *parent = nullptr);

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

protected:
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void buildUi();
    void switchTab(int index);
    void updateTabStyles();

    static constexpr int kRailWidth = 340;

    QHBoxLayout *tabBarLayout_ = nullptr;
    QVector<QPushButton *> tabButtons_;
    QStackedWidget *stack_ = nullptr;
    int currentIndex_ = 0;
};
