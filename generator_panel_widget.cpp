// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "generator_panel_widget.h"
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QScrollArea>

// ── Shared style constants ──────────────────────────────────────────

static const char *kScrollStyle =
    "QScrollArea { background: transparent; border: none; }"
    "QScrollBar:vertical {"
    "  background: transparent; width: 4px; border-radius: 2px;"
    "}"
    "QScrollBar::handle:vertical {"
    "  background: rgba(64, 180, 255, 0.18); border-radius: 2px; min-height: 28px;"
    "}"
    "QScrollBar::handle:vertical:hover {"
    "  background: rgba(64, 180, 255, 0.35);"
    "}"
    "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
    "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }";

// ── Construction ────────────────────────────────────────────────────

GeneratorPanelWidget::GeneratorPanelWidget(QWidget *parent)
    : QWidget(parent)
{
}

void GeneratorPanelWidget::addGenerator(const QString &category, const QString &label,
                                        QAction *action, const QString &description)
{
    if (!action) return;
    entries_.append({label, category, description, action});
}

// ── Category icons (SVG resources) ──────────────────────────────────

QString GeneratorPanelWidget::iconForCategory(const QString &category)
{
    if (category == QStringLiteral("Codes"))       return QStringLiteral(":/icons/gen_codes.svg");
    if (category == QStringLiteral("Patterns"))     return QStringLiteral(":/icons/gen_patterns.svg");
    if (category == QStringLiteral("Mechanical"))   return QStringLiteral(":/icons/gen_mechanical.svg");
    if (category == QStringLiteral("Boxes"))        return QStringLiteral(":/icons/gen_boxes.svg");
    if (category == QStringLiteral("Joinery"))      return QStringLiteral(":/icons/gen_joinery.svg");
    if (category == QStringLiteral("Products"))     return QStringLiteral(":/icons/gen_products.svg");
    if (category == QStringLiteral("Jewelry"))      return QStringLiteral(":/icons/gen_jewelry.svg");
    if (category == QStringLiteral("Lighting"))     return QStringLiteral(":/icons/gen_lighting.svg");
    if (category == QStringLiteral("Games"))        return QStringLiteral(":/icons/gen_games.svg");
    if (category == QStringLiteral("Ornaments"))    return QStringLiteral(":/icons/gen_ornaments.svg");
    if (category == QStringLiteral("Utility"))      return QStringLiteral(":/icons/gen_utility.svg");
    if (category == QStringLiteral("Special"))      return QStringLiteral(":/icons/gen_special.svg");
    if (category == QStringLiteral("Scripting"))    return QStringLiteral(":/icons/gen_scripting.svg");
    if (category == QStringLiteral("Blueprints"))   return QStringLiteral(":/icons/gen_blueprints.svg");
    return QStringLiteral(":/icons/gen_special.svg");
}

// ── Build UI ────────────────────────────────────────────────────────

void GeneratorPanelWidget::buildUi()
{
    // Pre-compute categories
    for (const auto &e : entries_) {
        categoryCounts_[e.category]++;
        if (!categoryOrder_.contains(e.category))
            categoryOrder_.append(e.category);
    }

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(8, 10, 8, 8);
    root->setSpacing(0);

    // --- Header: "Generators   N" ---
    {
        auto *hdr = new QHBoxLayout();
        hdr->setContentsMargins(4, 0, 4, 0);
        auto *title = new QLabel(QStringLiteral("Generators"), this);
        title->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(180, 210, 245, 0.88); font-size: 12px;"
            "  font-weight: 600; background: transparent; border: none; }"));
        hdr->addWidget(title);
        hdr->addStretch();
        countLabel_ = new QLabel(QString::number(entries_.size()), this);
        countLabel_->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(64, 180, 255, 0.40); font-size: 10px;"
            "  background: transparent; border: none; }"));
        hdr->addWidget(countLabel_);
        root->addLayout(hdr);
    }
    root->addSpacing(8);

    // --- Search box ---
    searchBox_ = new QLineEdit(this);
    searchBox_->setPlaceholderText(QStringLiteral("Search generators\u2026"));
    searchBox_->setClearButtonEnabled(true);
    searchBox_->setStyleSheet(QStringLiteral(
        "QLineEdit {"
        "  background: rgba(10, 14, 22, 0.7);"
        "  color: rgba(200, 220, 255, 0.92);"
        "  border: 1px solid rgba(64, 180, 255, 0.12);"
        "  border-radius: 6px;"
        "  padding: 6px 10px;"
        "  font-size: 11px;"
        "  selection-background-color: rgba(64, 180, 255, 0.28);"
        "}"
        "QLineEdit:focus {"
        "  border-color: rgba(64, 180, 255, 0.35);"
        "  background: rgba(12, 16, 24, 0.82);"
        "}"));
    root->addWidget(searchBox_);
    root->addSpacing(8);
    connect(searchBox_, &QLineEdit::textChanged, this, &GeneratorPanelWidget::filterGenerators);

    // --- Stacked pages ---
    stack_ = new QStackedWidget(this);
    stack_->setStyleSheet(QStringLiteral("QStackedWidget { background: transparent; }"));

    buildCategoryGrid();  // page 0
    buildDetailPage();    // page 1

    stack_->addWidget(gridPage_);
    stack_->addWidget(detailPage_);
    stack_->setCurrentIndex(0);

    root->addWidget(stack_, 1);
}

// ── Page 0: Category tile grid ──────────────────────────────────────

void GeneratorPanelWidget::buildCategoryGrid()
{
    gridPage_ = new QWidget(stack_);
    gridPage_->setStyleSheet(QStringLiteral("background: transparent;"));

    auto *pageLayout = new QVBoxLayout(gridPage_);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(0);

    // No scroll area — compact tiles fit without scrolling
    auto *container = new QWidget(gridPage_);
    container->setStyleSheet(QStringLiteral("background: transparent;"));

    gridLayout_ = new QGridLayout(container);
    gridLayout_->setContentsMargins(0, 0, 0, 0);
    gridLayout_->setSpacing(4);
    gridLayout_->setColumnStretch(0, 1);
    gridLayout_->setColumnStretch(1, 1);
    gridLayout_->setColumnStretch(2, 1);

    const QString tileStyle = QStringLiteral(
        "QWidget#CatTile {"
        "  background: rgba(16, 22, 34, 0.55);"
        "  border: 1px solid rgba(64, 180, 255, 0.08);"
        "  border-radius: 6px;"
        "}"
        "QWidget#CatTile:hover {"
        "  background: rgba(64, 180, 255, 0.07);"
        "  border-color: rgba(64, 180, 255, 0.25);"
        "}");

    const int cols = 3;
    for (int i = 0; i < categoryOrder_.size(); ++i) {
        const QString &cat = categoryOrder_[i];

        auto *tile = new QWidget(container);
        tile->setObjectName(QStringLiteral("CatTile"));
        tile->setAttribute(Qt::WA_StyledBackground, true);
        tile->setStyleSheet(tileStyle);
        tile->setCursor(Qt::PointingHandCursor);

        auto *lay = new QVBoxLayout(tile);
        lay->setContentsMargins(6, 7, 6, 7);
        lay->setSpacing(2);
        lay->setAlignment(Qt::AlignCenter);

        // Icon (centered, SVG)
        auto *icon = new QLabel(tile);
        icon->setAlignment(Qt::AlignCenter);
        icon->setPixmap(QIcon(iconForCategory(cat)).pixmap(18, 18));
        icon->setStyleSheet(QStringLiteral(
            "QLabel { background: transparent; border: none; }"));
        lay->addWidget(icon);

        // Name (centered, compact)
        auto *name = new QLabel(cat, tile);
        name->setAlignment(Qt::AlignCenter);
        name->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(220, 235, 255, 0.95); font-size: 10px;"
            "  font-weight: 600; background: transparent; border: none; }"));
        lay->addWidget(name);

        // Count (centered, subtle)
        auto *countLbl = new QLabel(QString::number(categoryCounts_[cat]), tile);
        countLbl->setAlignment(Qt::AlignCenter);
        countLbl->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(150, 175, 205, 0.50); font-size: 9px;"
            "  background: transparent; border: none; }"));
        lay->addWidget(countLbl);

        tile->setProperty("_catName", cat);
        tile->installEventFilter(this);

        gridLayout_->addWidget(tile, i / cols, i % cols);
    }

    // Stretch below the last row to pin tiles to the top
    gridLayout_->setRowStretch((categoryOrder_.size() + cols - 1) / cols, 1);

    pageLayout->addWidget(container);
    pageLayout->addStretch();
}

// ── Page 1: Detail list (category or search results) ────────────────

void GeneratorPanelWidget::buildDetailPage()
{
    detailPage_ = new QWidget(stack_);
    detailPage_->setStyleSheet(QStringLiteral("background: transparent;"));

    auto *pageLayout = new QVBoxLayout(detailPage_);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(4);

    // Back bar:  "<-  CATEGORY"
    auto *navBar = new QWidget(detailPage_);
    navBar->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *navLay = new QHBoxLayout(navBar);
    navLay->setContentsMargins(4, 0, 4, 0);
    navLay->setSpacing(6);

    backBtn_ = new QWidget(navBar);
    backBtn_->setObjectName(QStringLiteral("BackBtn"));
    backBtn_->setAttribute(Qt::WA_StyledBackground, true);
    backBtn_->setCursor(Qt::PointingHandCursor);
    backBtn_->setFixedSize(24, 24);
    backBtn_->setStyleSheet(QStringLiteral(
        "QWidget#BackBtn {"
        "  background: rgba(64, 180, 255, 0.08);"
        "  border: 1px solid rgba(64, 180, 255, 0.12);"
        "  border-radius: 4px;"
        "}"
        "QWidget#BackBtn:hover {"
        "  background: rgba(64, 180, 255, 0.16);"
        "  border-color: rgba(64, 180, 255, 0.30);"
        "}"));
    auto *backArrow = new QLabel(QStringLiteral("\u2190"), backBtn_);  // ←
    backArrow->setAlignment(Qt::AlignCenter);
    backArrow->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(64, 180, 255, 0.7); font-size: 14px;"
        "  background: transparent; border: none; }"));
    auto *backInner = new QVBoxLayout(backBtn_);
    backInner->setContentsMargins(0, 0, 0, 0);
    backInner->addWidget(backArrow);
    backBtn_->setProperty("_isBack", true);
    backBtn_->installEventFilter(this);
    navLay->addWidget(backBtn_);

    detailTitle_ = new QLabel(navBar);
    detailTitle_->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(180, 210, 245, 0.85); font-size: 12px;"
        "  font-weight: 600; background: transparent; border: none; }"));
    navLay->addWidget(detailTitle_, 1);
    pageLayout->addWidget(navBar);

    // Thin separator
    auto *sep = new QFrame(detailPage_);
    sep->setFixedHeight(1);
    sep->setStyleSheet(QStringLiteral("background: rgba(64, 180, 255, 0.06); border: none;"));
    pageLayout->addWidget(sep);

    // Content area — scroll only when needed
    detailScroll_ = new QScrollArea(detailPage_);
    detailScroll_->setWidgetResizable(true);
    detailScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detailScroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    detailScroll_->setStyleSheet(QLatin1String(kScrollStyle));
    pageLayout->addWidget(detailScroll_, 1);
}

void GeneratorPanelWidget::populateDetail(const QString &category,
                                          const QVector<GeneratorEntry> &items)
{
    if (auto *old = detailScroll_->widget())
        delete old;

    detailTitle_->setText(category);

    auto *content = new QWidget(detailScroll_);
    content->setStyleSheet(QStringLiteral("background: transparent;"));

    auto *grid = new QGridLayout(content);
    grid->setContentsMargins(0, 2, 0, 0);
    grid->setSpacing(4);
    grid->setColumnStretch(0, 1);
    grid->setColumnStretch(1, 1);

    const QString tileStyle = QStringLiteral(
        "QWidget#GenTile {"
        "  background: rgba(16, 22, 34, 0.55);"
        "  border: 1px solid rgba(64, 180, 255, 0.08);"
        "  border-radius: 6px;"
        "}"
        "QWidget#GenTile:hover {"
        "  background: rgba(64, 180, 255, 0.07);"
        "  border-color: rgba(64, 180, 255, 0.25);"
        "}");

    const int cols = 2;
    for (int i = 0; i < items.size(); ++i) {
        const auto &entry = items[i];

        auto *tile = new QWidget(content);
        tile->setObjectName(QStringLiteral("GenTile"));
        tile->setAttribute(Qt::WA_StyledBackground, true);
        tile->setStyleSheet(tileStyle);
        tile->setCursor(Qt::PointingHandCursor);

        auto *lay = new QVBoxLayout(tile);
        lay->setContentsMargins(8, 6, 8, 6);
        lay->setSpacing(0);
        lay->setAlignment(Qt::AlignCenter);

        auto *nameLabel = new QLabel(entry.label, tile);
        nameLabel->setAlignment(Qt::AlignCenter);
        nameLabel->setWordWrap(true);
        nameLabel->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(220, 235, 255, 0.95); font-size: 10px;"
            "  font-weight: 500; background: transparent; border: none; }"));
        lay->addWidget(nameLabel);

        tile->installEventFilter(this);
        tile->setProperty("_genAction",
            QVariant::fromValue(static_cast<void *>(entry.action)));

        grid->addWidget(tile, i / cols, i % cols);
    }

    // Empty state
    if (items.isEmpty()) {
        emptyStateLabel_ = new QLabel(
            QStringLiteral("No generators match your search."), content);
        emptyStateLabel_->setWordWrap(true);
        emptyStateLabel_->setAlignment(Qt::AlignCenter);
        emptyStateLabel_->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(140, 165, 195, 0.55); font-size: 11px;"
            "  font-style: italic; padding: 24px 12px; background: transparent; }"));
        grid->addWidget(emptyStateLabel_, 0, 0, 1, cols);
    }

    // Stretch below to pin tiles to top
    grid->setRowStretch((items.size() + cols - 1) / cols, 1);

    detailScroll_->setWidget(content);
}

// ── Navigation ──────────────────────────────────────────────────────

void GeneratorPanelWidget::showCategoryGrid()
{
    searchBox_->clear();
    stack_->setCurrentIndex(0);
    countLabel_->setText(QString::number(entries_.size()));
}

void GeneratorPanelWidget::showCategory(const QString &category)
{
    QVector<GeneratorEntry> items;
    for (const auto &e : entries_) {
        if (e.category == category)
            items.append(e);
    }
    populateDetail(category, items);
    stack_->setCurrentIndex(1);
    countLabel_->setText(QStringLiteral("%1 / %2").arg(items.size()).arg(entries_.size()));
}

// ── Search ──────────────────────────────────────────────────────────

void GeneratorPanelWidget::filterGenerators(const QString &text)
{
    const QString filter = text.trimmed().toLower();

    if (filter.isEmpty()) {
        // Return to grid when search is cleared
        stack_->setCurrentIndex(0);
        countLabel_->setText(QString::number(entries_.size()));
        return;
    }

    // Collect matching entries across all categories
    QVector<GeneratorEntry> matches;
    for (const auto &e : entries_) {
        if (e.label.toLower().contains(filter)
            || e.category.toLower().contains(filter)
            || e.description.toLower().contains(filter))
            matches.append(e);
    }

    populateDetail(QStringLiteral("Search Results"), matches);
    stack_->setCurrentIndex(1);
    countLabel_->setText(QStringLiteral("%1 / %2").arg(matches.size()).arg(entries_.size()));
}

// ── Event filter (card clicks + tile clicks + back) ─────────────────

bool GeneratorPanelWidget::eventFilter(QObject *obj, QEvent *event)
{
    if (event->type() == QEvent::MouseButtonRelease) {
        auto *w = qobject_cast<QWidget *>(obj);
        if (!w) return QWidget::eventFilter(obj, event);

        // Back button
        if (w->property("_isBack").toBool()) {
            showCategoryGrid();
            return true;
        }

        // Category tile click
        const QString cat = w->property("_catName").toString();
        if (!cat.isEmpty()) {
            showCategory(cat);
            return true;
        }

        // Generator card click
        auto *act = static_cast<QAction *>(w->property("_genAction").value<void *>());
        if (act && act->isEnabled()) {
            act->trigger();
            return true;
        }
    }
    return QWidget::eventFilter(obj, event);
}
