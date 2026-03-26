// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QLabel>
#include <QLineEdit>

class QAction;
class QGridLayout;

class GeneratorPanelWidget : public QWidget {
    Q_OBJECT
public:
    explicit GeneratorPanelWidget(QWidget *parent = nullptr);

    struct GeneratorEntry {
        QString label;
        QString category;
        QString description;
        QAction *action = nullptr;
    };

    void addGenerator(const QString &category, const QString &label, QAction *action,
                      const QString &description = QString());
    void buildUi();

protected:
    bool eventFilter(QObject *obj, QEvent *event) override;

private:
    void showCategoryGrid();
    void showCategory(const QString &category);
    void filterGenerators(const QString &text);
    void buildCategoryGrid();
    void buildDetailPage();
    void populateDetail(const QString &category, const QVector<GeneratorEntry> &items);
    static QString iconForCategory(const QString &category);

    QVector<GeneratorEntry> entries_;

    // Two-page stack
    QStackedWidget *stack_ = nullptr;
    QLineEdit *searchBox_ = nullptr;
    QLabel *countLabel_ = nullptr;

    // Page 0: category tile grid
    QWidget *gridPage_ = nullptr;
    QGridLayout *gridLayout_ = nullptr;

    // Page 1: category detail / search results
    QWidget *detailPage_ = nullptr;
    QLabel *detailTitle_ = nullptr;
    QWidget *backBtn_ = nullptr;
    QScrollArea *detailScroll_ = nullptr;
    QLabel *emptyStateLabel_ = nullptr;

    // Ordered category list
    QVector<QString> categoryOrder_;
    QMap<QString, int> categoryCounts_;
};
