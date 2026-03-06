#include "pch.h"
#include "generator_panel_widget.h"
#include <QFrame>
#include <QScrollArea>

GeneratorPanelWidget::GeneratorPanelWidget(QWidget *parent)
    : QWidget(parent)
{
}

void GeneratorPanelWidget::addGenerator(const QString &category, const QString &label, QAction *action)
{
    if (!action) return;
    entries_.append({label, category, action});
}

void GeneratorPanelWidget::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(4);

    // Search box
    searchBox_ = new QLineEdit(this);
    searchBox_->setPlaceholderText(QStringLiteral("Search generators..."));
    searchBox_->setClearButtonEnabled(true);
    searchBox_->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background: rgba(20, 25, 40, 0.9);"
        "  color: rgba(200, 220, 255, 0.95);"
        "  border: 1px solid rgba(64, 180, 255, 0.25);"
        "  border-radius: 6px;"
        "  padding: 5px 8px;"
        "  font-size: 11px;"
        "}"
        "QLineEdit:focus {"
        "  border-color: rgba(64, 180, 255, 0.5);"
        "}"));
    root->addWidget(searchBox_);
    connect(searchBox_, &QLineEdit::textChanged, this, &GeneratorPanelWidget::filterGenerators);

    // Scrollable content
    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:vertical {"
        "  background: rgba(10, 14, 22, 0.5);"
        "  width: 6px; border-radius: 3px;"
        "}"
        "QScrollBar::handle:vertical {"
        "  background: rgba(64, 180, 255, 0.3);"
        "  border-radius: 3px; min-height: 20px;"
        "}"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));

    auto *contentWidget = new QWidget(scroll);
    contentLayout_ = new QVBoxLayout(contentWidget);
    contentLayout_->setContentsMargins(0, 2, 0, 2);
    contentLayout_->setSpacing(2);

    const QString categoryStyle = QStringLiteral(
        "QLabel {"
        "  color: rgba(130, 175, 220, 0.7);"
        "  font-size: 9px;"
        "  font-weight: 700;"
        "  letter-spacing: 1.5px;"
        "  padding: 6px 4px 2px 4px;"
        "}");

    const QString btnStyle = QStringLiteral(
        "QToolButton {"
        "  background: transparent;"
        "  color: rgba(200, 220, 255, 0.9);"
        "  border: 1px solid transparent;"
        "  border-radius: 5px;"
        "  text-align: left;"
        "  padding: 5px 8px;"
        "  font-size: 11px;"
        "}"
        "QToolButton:hover {"
        "  background: rgba(64, 180, 255, 0.12);"
        "  border-color: rgba(64, 180, 255, 0.25);"
        "  color: rgba(220, 240, 255, 1.0);"
        "}");

    const QString divStyle = QStringLiteral(
        "background: rgba(64, 180, 255, 0.12); border: none; margin: 2px 8px;");

    QString lastCategory;
    for (const auto &entry : entries_) {
        QLabel *catLabel = nullptr;
        QFrame *div = nullptr;

        if (entry.category != lastCategory) {
            if (!lastCategory.isEmpty()) {
                div = new QFrame(contentWidget);
                div->setFixedHeight(1);
                div->setStyleSheet(divStyle);
                contentLayout_->addWidget(div);
            }
            catLabel = new QLabel(entry.category.toUpper(), contentWidget);
            catLabel->setStyleSheet(categoryStyle);
            contentLayout_->addWidget(catLabel);
            lastCategory = entry.category;
        }

        auto *btn = new QToolButton(contentWidget);
        btn->setText(entry.label);
        btn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        btn->setStyleSheet(btnStyle);
        connect(btn, &QToolButton::clicked, entry.action, &QAction::trigger);
        contentLayout_->addWidget(btn);

        buttonRecords_.append({btn, catLabel, div, entry.category, entry.label});
    }

    contentLayout_->addStretch();
    scroll->setWidget(contentWidget);
    root->addWidget(scroll, 1);
}

void GeneratorPanelWidget::filterGenerators(const QString &text)
{
    const QString filter = text.trimmed().toLower();
    QString lastVisibleCategory;

    for (auto &rec : buttonRecords_) {
        const bool matches = filter.isEmpty()
            || rec.label.toLower().contains(filter)
            || rec.category.toLower().contains(filter);
        rec.btn->setVisible(matches);
    }

    // Update category label/divider visibility
    for (int i = 0; i < buttonRecords_.size(); ++i) {
        auto &rec = buttonRecords_[i];
        if (!rec.categoryLabel) continue;

        // Category label is visible if any button in this category is visible
        bool anyCategoryVisible = false;
        for (int j = i; j < buttonRecords_.size(); ++j) {
            if (buttonRecords_[j].category != rec.category) break;
            if (buttonRecords_[j].btn->isVisible()) {
                anyCategoryVisible = true;
                break;
            }
        }
        rec.categoryLabel->setVisible(anyCategoryVisible);
        if (rec.divider) rec.divider->setVisible(anyCategoryVisible);
    }
}
