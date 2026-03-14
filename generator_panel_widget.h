// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QToolButton>
#include <QLabel>
#include <QLineEdit>
#include <functional>

class QAction;

class GeneratorPanelWidget : public QWidget {
    Q_OBJECT
public:
    explicit GeneratorPanelWidget(QWidget *parent = nullptr);

    struct GeneratorEntry {
        QString label;
        QString category;
        QAction *action = nullptr;
    };

    void addGenerator(const QString &category, const QString &label, QAction *action);
    void buildUi();

private:
    void filterGenerators(const QString &text);

    QLabel *introLabel_ = nullptr;
    QLabel *emptyStateLabel_ = nullptr;
    QLineEdit *searchBox_ = nullptr;
    QVBoxLayout *contentLayout_ = nullptr;
    QVector<GeneratorEntry> entries_;

    struct ButtonRecord {
        QToolButton *btn = nullptr;
        QLabel *categoryLabel = nullptr;
        QFrame *divider = nullptr;
        QString category;
        QString label;
    };
    QVector<ButtonRecord> buttonRecords_;
};
