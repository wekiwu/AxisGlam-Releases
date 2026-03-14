// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "pch.h"
#include "right_rail_ai_panel.h"
#include "cloud_ai_client.h"
#include <QImage>
#include <QDir>
#include <QStandardPaths>
#include <QDateTime>
#include <QtConcurrent>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QFrame>
#include <QScrollArea>

// ─── Shared Styles ─────────────────────────────────────────────

QString RightRailAiPanel::buttonStyle()
{
    return QStringLiteral(
        "QPushButton {"
        "  background: qlineargradient(x1:0,y1:0,x2:1,y2:1,"
        "    stop:0 rgba(56,189,248,0.25), stop:1 rgba(167,139,250,0.25));"
        "  color: rgba(200,225,255,0.95);"
        "  border: 1px solid rgba(56,189,248,0.35);"
        "  border-radius: 6px; padding: 7px 12px;"
        "  font-size: 11px; font-weight: 600;"
        "}"
        "QPushButton:hover {"
        "  background: qlineargradient(x1:0,y1:0,x2:1,y2:1,"
        "    stop:0 rgba(56,189,248,0.40), stop:1 rgba(167,139,250,0.40));"
        "  border: 1px solid rgba(56,189,248,0.55);"
        "}"
        "QPushButton:disabled {"
        "  background: rgba(30,40,60,0.4);"
        "  color: rgba(120,150,180,0.4);"
        "  border: 1px solid rgba(60,80,100,0.2);"
        "}");
}

QString RightRailAiPanel::inputStyle()
{
    return QStringLiteral(
        "QTextEdit, QLineEdit {"
        "  background: rgba(15,20,30,0.8);"
        "  color: rgba(210,225,240,0.95);"
        "  border: 1px solid rgba(56,189,248,0.2);"
        "  border-radius: 6px; padding: 6px;"
        "  font-size: 11px; selection-background-color: rgba(56,189,248,0.3);"
        "}"
        "QTextEdit:focus, QLineEdit:focus {"
        "  border: 1px solid rgba(56,189,248,0.5);"
        "}");
}

QString RightRailAiPanel::sectionLabelStyle()
{
    return QStringLiteral(
        "QLabel { color: rgba(56,189,248,0.9); font-size: 10px;"
        "  font-weight: 700; letter-spacing: 1.2px; padding: 0; background: transparent; }");
}

QString RightRailAiPanel::hintLabelStyle()
{
    return QStringLiteral(
        "QLabel { color: rgba(160,185,210,0.55); font-size: 10px;"
        "  background: transparent; padding: 0; }");
}

QPushButton *RightRailAiPanel::makeActionButton(const QString &text, QWidget *parent)
{
    auto *btn = new QPushButton(text, parent);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setStyleSheet(buttonStyle());
    return btn;
}

QLabel *RightRailAiPanel::makeSectionLabel(const QString &text, QWidget *parent)
{
    auto *lbl = new QLabel(text, parent);
    lbl->setStyleSheet(sectionLabelStyle());
    return lbl;
}

// ─── Constructor ───────────────────────────────────────────────

RightRailAiPanel::RightRailAiPanel(QWidget *parent)
    : QWidget(parent)
{
    buildUi();
}

// ─── Build UI ──────────────────────────────────────────────────

void RightRailAiPanel::buildUi()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(4, 4, 4, 4);
    root->setSpacing(6);

    // ── Energy status bar ──
    auto *energyRow = new QWidget(this);
    energyRow->setStyleSheet(QStringLiteral(
        "QWidget { background: rgba(15,20,30,0.6); border-radius: 6px; }"));
    auto *eLayout = new QHBoxLayout(energyRow);
    eLayout->setContentsMargins(8, 4, 8, 4);
    eLayout->setSpacing(6);

    auto *boltLabel = new QLabel(QStringLiteral("\xe2\x9a\xa1"), energyRow); // ⚡
    boltLabel->setStyleSheet(QStringLiteral(
        "QLabel { color: #fbbf24; font-size: 14px; background: transparent; }"));
    eLayout->addWidget(boltLabel);

    energyBar_ = new QProgressBar(energyRow);
    energyBar_->setRange(0, 100);
    energyBar_->setValue(0);
    energyBar_->setFixedHeight(8);
    energyBar_->setTextVisible(false);
    energyBar_->setStyleSheet(QStringLiteral(
        "QProgressBar { background: rgba(30,40,60,0.8); border-radius: 4px; border: none; }"
        "QProgressBar::chunk { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,"
        "  stop:0 #38bdf8, stop:1 #a78bfa); border-radius: 4px; }"));
    eLayout->addWidget(energyBar_, 1);

    energyLabel_ = new QLabel(QStringLiteral("-- energy"), energyRow);
    energyLabel_->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(180,210,240,0.7); font-size: 10px;"
        "  font-weight: 600; background: transparent; }"));
    eLayout->addWidget(energyLabel_);

    root->addWidget(energyRow);

    // ── Mode tabs ──
    modeTabs_ = new QTabWidget(this);
    modeTabs_->setStyleSheet(QStringLiteral(
        "QTabWidget::pane { border: none; background: transparent; }"
        "QTabBar::tab {"
        "  background: rgba(20,28,40,0.7);"
        "  color: rgba(140,170,200,0.6);"
        "  padding: 4px 6px; border: 1px solid rgba(56,189,248,0.08);"
        "  border-bottom: none; border-radius: 5px 5px 0 0;"
        "  font-size: 9px; font-weight: 600; letter-spacing: 0.5px;"
        "  min-width: 42px;"
        "}"
        "QTabBar::tab:selected {"
        "  background: rgba(56,189,248,0.15);"
        "  color: rgba(180,220,255,1.0);"
        "  border-bottom: 2px solid rgba(56,189,248,0.6);"
        "}"
        "QTabBar::tab:hover {"
        "  background: rgba(56,189,248,0.10);"
        "  color: rgba(180,220,255,0.8);"
        "}"));

    modeTabs_->addTab(buildGenerateTab(), QStringLiteral("Generate"));
    modeTabs_->addTab(buildEditTab(),     QStringLiteral("Edit"));
    modeTabs_->addTab(buildStyleTab(),    QStringLiteral("Style"));
    modeTabs_->addTab(buildImageTab(),    QStringLiteral("Image"));
    modeTabs_->addTab(buildToolsTab(),    QStringLiteral("Tools"));
    root->addWidget(modeTabs_, 1);

    // ── Status label ──
    statusLabel_ = new QLabel(this);
    statusLabel_->setWordWrap(true);
    statusLabel_->setStyleSheet(hintLabelStyle());
    statusLabel_->hide();
    root->addWidget(statusLabel_);
}

// ─── Generate Tab (SVG from prompt) ────────────────────────────

QWidget *RightRailAiPanel::buildGenerateTab()
{
    auto *page = new QWidget();
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 8, 4, 4);
    lay->setSpacing(6);

    lay->addWidget(makeSectionLabel(QStringLiteral("SVG GENERATE"), page));

    auto *hint = new QLabel(QStringLiteral("Describe a design and AI will create clean SVG."), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(hintLabelStyle());
    lay->addWidget(hint);

    genPrompt_ = new QTextEdit(page);
    genPrompt_->setPlaceholderText(QStringLiteral("e.g. A mandala pattern with 8-fold symmetry..."));
    genPrompt_->setMaximumHeight(80);
    genPrompt_->setStyleSheet(inputStyle());
    lay->addWidget(genPrompt_);

    // Suggestion chips
    auto *chipRow = new QWidget(page);
    auto *chipLayout = new QGridLayout(chipRow);
    chipLayout->setContentsMargins(0, 0, 0, 0);
    chipLayout->setSpacing(3);
    const QStringList suggestions = {
        QStringLiteral("Wolf head"),     QStringLiteral("Mandala"),
        QStringLiteral("Mountains"),     QStringLiteral("Celtic knot"),
        QStringLiteral("Gear set"),      QStringLiteral("Art deco frame")
    };
    const QString chipStyle = QStringLiteral(
        "QPushButton { background: rgba(56,189,248,0.08); color: rgba(160,190,220,0.7);"
        "  border: 1px solid rgba(56,189,248,0.15); border-radius: 10px;"
        "  padding: 2px 8px; font-size: 9px; }"
        "QPushButton:hover { background: rgba(56,189,248,0.18); color: rgba(200,225,255,0.9); }");
    for (int i = 0; i < suggestions.size(); ++i) {
        auto *chip = new QPushButton(suggestions[i], chipRow);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setStyleSheet(chipStyle);
        connect(chip, &QPushButton::clicked, this, [this, text = suggestions[i]]() {
            genPrompt_->setPlainText(text);
        });
        chipLayout->addWidget(chip, i / 3, i % 3);
    }
    lay->addWidget(chipRow);

    genBtn_ = makeActionButton(QStringLiteral("\xe2\x9c\xa8  Generate SVG"), page);
    connect(genBtn_, &QPushButton::clicked, this, [this]() {
        const QString prompt = genPrompt_->toPlainText().trimmed();
        if (prompt.isEmpty()) return;

        genBtn_->setEnabled(false);
        genBtn_->setText(QStringLiteral("Generating..."));
        statusLabel_->setText(QStringLiteral("Creating SVG with Claude AI..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([prompt]() {
            return laserapp::cloud_ai::generateSvg(prompt);
        });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::SvgResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::SvgResult>::finished, this, [this, w]() {
            const auto r = w->result();
            w->deleteLater();
            genBtn_->setEnabled(true);
            genBtn_->setText(QStringLiteral("\xe2\x9c\xa8  Generate SVG"));
            if (r.svg.isEmpty()) {
                statusLabel_->setText(r.error.isEmpty()
                    ? QStringLiteral("Generation failed. Try a different prompt.")
                    : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("SVG generated and inserted!"));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit svgGenerated(r.svg, QStringLiteral("AI Generated SVG"));
            }
        });
        w->setFuture(future);
    });
    lay->addWidget(genBtn_);

    lay->addStretch(1);
    return page;
}

// ─── Edit Tab (modify selected SVG) ────────────────────────────

QWidget *RightRailAiPanel::buildEditTab()
{
    auto *page = new QWidget();
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 8, 4, 4);
    lay->setSpacing(6);

    lay->addWidget(makeSectionLabel(QStringLiteral("SVG EDIT"), page));

    auto *hint = new QLabel(QStringLiteral("Select shapes, then describe how to change them."), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(hintLabelStyle());
    lay->addWidget(hint);

    editInstruction_ = new QTextEdit(page);
    editInstruction_->setPlaceholderText(QStringLiteral("e.g. Make it more organic with flowing curves..."));
    editInstruction_->setMaximumHeight(80);
    editInstruction_->setStyleSheet(inputStyle());
    lay->addWidget(editInstruction_);

    editBtn_ = makeActionButton(QStringLiteral("\xf0\x9f\x96\x8a  Edit Selected SVG"), page);
    connect(editBtn_, &QPushButton::clicked, this, [this]() {
        const QString instruction = editInstruction_->toPlainText().trimmed();
        if (instruction.isEmpty()) return;

        QString currentSvg;
        emit selectedSvgNeeded(&currentSvg);
        if (currentSvg.isEmpty()) {
            statusLabel_->setText(QStringLiteral("Select shapes first, then try again."));
            statusLabel_->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(251,191,36,0.9); font-size: 10px; background: transparent; }"));
            statusLabel_->show();
            return;
        }

        editBtn_->setEnabled(false);
        editBtn_->setText(QStringLiteral("Editing..."));
        statusLabel_->setText(QStringLiteral("AI is modifying your SVG..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([currentSvg, instruction]() {
            return laserapp::cloud_ai::editSvg(currentSvg, instruction);
        });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::SvgResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::SvgResult>::finished, this, [this, w]() {
            const auto r = w->result();
            w->deleteLater();
            editBtn_->setEnabled(true);
            editBtn_->setText(QStringLiteral("\xf0\x9f\x96\x8a  Edit Selected SVG"));
            if (r.svg.isEmpty()) {
                statusLabel_->setText(r.error.isEmpty()
                    ? QStringLiteral("Edit failed. Try different instructions.")
                    : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("SVG edited and inserted!"));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit svgGenerated(r.svg, QStringLiteral("AI Edit SVG"));
            }
        });
        w->setFuture(future);
    });
    lay->addWidget(editBtn_);

    lay->addStretch(1);
    return page;
}

// ─── Style Tab (artistic style transfer) ───────────────────────

QWidget *RightRailAiPanel::buildStyleTab()
{
    auto *page = new QWidget();
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 8, 4, 4);
    lay->setSpacing(6);

    lay->addWidget(makeSectionLabel(QStringLiteral("SVG STYLE TRANSFER"), page));

    auto *hint = new QLabel(QStringLiteral("Select shapes, then pick an artistic style."), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(hintLabelStyle());
    lay->addWidget(hint);

    // Style cards as a grid of buttons
    const QStringList styles = {
        QStringLiteral("Geometric"),  QStringLiteral("Organic"),
        QStringLiteral("Art Deco"),   QStringLiteral("Minimalist"),
        QStringLiteral("Tribal"),     QStringLiteral("Vintage"),
        QStringLiteral("Celtic"),     QStringLiteral("Japanese"),
        QStringLiteral("Steampunk"),  QStringLiteral("Circuit")
    };
    const QStringList styleKeys = {
        QStringLiteral("geometric"),  QStringLiteral("organic"),
        QStringLiteral("art-deco"),   QStringLiteral("minimalist"),
        QStringLiteral("tribal"),     QStringLiteral("vintage"),
        QStringLiteral("celtic"),     QStringLiteral("japanese"),
        QStringLiteral("steampunk"),  QStringLiteral("circuit")
    };

    auto *grid = new QWidget(page);
    auto *gridLay = new QGridLayout(grid);
    gridLay->setContentsMargins(0, 0, 0, 0);
    gridLay->setSpacing(4);

    const QString cardStyle = QStringLiteral(
        "QPushButton { background: rgba(20,28,40,0.8); color: rgba(180,210,240,0.8);"
        "  border: 1px solid rgba(56,189,248,0.12); border-radius: 6px;"
        "  padding: 8px 4px; font-size: 10px; font-weight: 500; }"
        "QPushButton:hover { background: rgba(56,189,248,0.15);"
        "  border: 1px solid rgba(56,189,248,0.35); color: rgba(200,225,255,1.0); }"
        "QPushButton:checked { background: rgba(56,189,248,0.22);"
        "  border: 1px solid rgba(56,189,248,0.5); color: rgba(220,240,255,1.0); }");

    styleCombo_ = new QComboBox(page); // hidden, used to store selection
    styleCombo_->hide();
    for (int i = 0; i < styles.size(); ++i) {
        styleCombo_->addItem(styles[i], styleKeys[i]);
        auto *card = new QPushButton(styles[i], grid);
        card->setCheckable(true);
        card->setCursor(Qt::PointingHandCursor);
        card->setStyleSheet(cardStyle);
        connect(card, &QPushButton::clicked, this, [this, grid, card, i]() {
            for (auto *btn : grid->findChildren<QPushButton *>()) {
                btn->setChecked(false);
            }
            card->setChecked(true);
            styleCombo_->setCurrentIndex(i);
        });
        gridLay->addWidget(card, i / 2, i % 2);
    }
    lay->addWidget(grid);

    styleBtn_ = makeActionButton(QStringLiteral("\xf0\x9f\x8e\xa8  Apply Style"), page);
    connect(styleBtn_, &QPushButton::clicked, this, [this]() {
        const QString styleKey = styleCombo_->currentData().toString();
        if (styleKey.isEmpty()) return;

        QString currentSvg;
        emit selectedSvgNeeded(&currentSvg);
        if (currentSvg.isEmpty()) {
            statusLabel_->setText(QStringLiteral("Select shapes first, then try again."));
            statusLabel_->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(251,191,36,0.9); font-size: 10px; background: transparent; }"));
            statusLabel_->show();
            return;
        }

        styleBtn_->setEnabled(false);
        styleBtn_->setText(QStringLiteral("Applying style..."));
        const QString styleName = styleCombo_->currentText();
        statusLabel_->setText(QStringLiteral("Applying %1 style with AI...").arg(styleName));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([currentSvg, styleKey]() {
            return laserapp::cloud_ai::styleSvg(currentSvg, styleKey);
        });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::SvgResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::SvgResult>::finished, this, [this, w]() {
            const auto r = w->result();
            w->deleteLater();
            styleBtn_->setEnabled(true);
            styleBtn_->setText(QStringLiteral("\xf0\x9f\x8e\xa8  Apply Style"));
            if (r.svg.isEmpty()) {
                statusLabel_->setText(r.error.isEmpty()
                    ? QStringLiteral("Style transfer failed.")
                    : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("Style transfer complete!"));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit svgGenerated(r.svg, QStringLiteral("AI Style Transfer"));
            }
        });
        w->setFuture(future);
    });
    lay->addWidget(styleBtn_);

    lay->addStretch(1);
    return page;
}

// ─── Image Tab (DALL-E generation) ─────────────────────────────

QWidget *RightRailAiPanel::buildImageTab()
{
    auto *page = new QWidget();
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(4, 8, 4, 4);
    lay->setSpacing(6);

    lay->addWidget(makeSectionLabel(QStringLiteral("AI IMAGE (DALL-E)"), page));

    auto *hint = new QLabel(QStringLiteral("Generate raster images from text prompts using DALL-E."), page);
    hint->setWordWrap(true);
    hint->setStyleSheet(hintLabelStyle());
    lay->addWidget(hint);

    imgPrompt_ = new QTextEdit(page);
    imgPrompt_->setPlaceholderText(QStringLiteral("e.g. A realistic wooden texture for laser engraving..."));
    imgPrompt_->setMaximumHeight(80);
    imgPrompt_->setStyleSheet(inputStyle());
    lay->addWidget(imgPrompt_);

    // Suggestion chips
    auto *chipRow = new QWidget(page);
    auto *chipLayout = new QGridLayout(chipRow);
    chipLayout->setContentsMargins(0, 0, 0, 0);
    chipLayout->setSpacing(3);
    const QStringList suggestions = {
        QStringLiteral("Wood texture"),    QStringLiteral("Floral pattern"),
        QStringLiteral("Geometric tile"),  QStringLiteral("Mountain scene"),
        QStringLiteral("Animal portrait"), QStringLiteral("Abstract art")
    };
    const QString chipStyle = QStringLiteral(
        "QPushButton { background: rgba(56,189,248,0.08); color: rgba(160,190,220,0.7);"
        "  border: 1px solid rgba(56,189,248,0.15); border-radius: 10px;"
        "  padding: 2px 8px; font-size: 9px; }"
        "QPushButton:hover { background: rgba(56,189,248,0.18); color: rgba(200,225,255,0.9); }");
    for (int i = 0; i < suggestions.size(); ++i) {
        auto *chip = new QPushButton(suggestions[i], chipRow);
        chip->setCursor(Qt::PointingHandCursor);
        chip->setStyleSheet(chipStyle);
        connect(chip, &QPushButton::clicked, this, [this, text = suggestions[i]]() {
            imgPrompt_->setPlainText(text);
        });
        chipLayout->addWidget(chip, i / 3, i % 3);
    }
    lay->addWidget(chipRow);

    auto *costHint = new QLabel(QStringLiteral("Cost: 5 energy per image"), page);
    costHint->setStyleSheet(QStringLiteral(
        "QLabel { color: rgba(251,191,36,0.6); font-size: 9px; background: transparent; }"));
    lay->addWidget(costHint);

    imgBtn_ = makeActionButton(QStringLiteral("\xf0\x9f\x96\xbc  Generate Image"), page);
    connect(imgBtn_, &QPushButton::clicked, this, [this]() {
        const QString prompt = imgPrompt_->toPlainText().trimmed();
        if (prompt.isEmpty()) return;

        imgBtn_->setEnabled(false);
        imgBtn_->setText(QStringLiteral("Generating..."));
        statusLabel_->setText(QStringLiteral("Creating image with DALL-E..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([prompt]() {
            return laserapp::cloud_ai::generateImageFromPrompt(prompt);
        });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::ImageResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::ImageResult>::finished, this, [this, w]() {
            const auto r = w->result();
            w->deleteLater();
            imgBtn_->setEnabled(true);
            imgBtn_->setText(QStringLiteral("\xf0\x9f\x96\xbc  Generate Image"));
            if (r.image.isNull()) {
                statusLabel_->setText(r.error.isEmpty()
                    ? QStringLiteral("Image generation failed.")
                    : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                const QString tempPath = QDir(
                    QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                    .filePath(QStringLiteral("axisglam-dalle-%1.png")
                        .arg(QDateTime::currentMSecsSinceEpoch()));
                if (r.image.save(tempPath, "PNG")) {
                    statusLabel_->setText(QStringLiteral("Image generated and inserted!"));
                    statusLabel_->setStyleSheet(QStringLiteral(
                        "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                    emit imageGenerated(tempPath);
                } else {
                    statusLabel_->setText(QStringLiteral("Failed to save generated image."));
                    statusLabel_->setStyleSheet(QStringLiteral(
                        "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
                }
            }
        });
        w->setFuture(future);
    });
    lay->addWidget(imgBtn_);

    lay->addStretch(1);
    return page;
}

// ─── Tools Tab (Cloudinary) ────────────────────────────────────

QWidget *RightRailAiPanel::buildToolsTab()
{
    auto *page = new QWidget();
    auto *scroll = new QScrollArea(page);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet(QStringLiteral(
        "QScrollArea { background: transparent; border: none; }"
        "QScrollBar:vertical { width: 6px; background: transparent; }"
        "QScrollBar::handle:vertical { background: rgba(56,189,248,0.25); border-radius: 3px; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"));

    auto *inner = new QWidget();
    auto *lay = new QVBoxLayout(inner);
    lay->setContentsMargins(4, 8, 4, 4);
    lay->setSpacing(6);

    lay->addWidget(makeSectionLabel(QStringLiteral("CLOUDINARY AI TOOLS"), inner));

    auto *hint = new QLabel(QStringLiteral("Select an image on canvas, then apply a tool."), inner);
    hint->setWordWrap(true);
    hint->setStyleSheet(hintLabelStyle());
    lay->addWidget(hint);

    // Helper to create a tool button with description and energy cost
    auto makeToolRow = [this, inner, lay](const QString &label, const QString &desc,
                                          int cost, auto handler) {
        auto *row = new QWidget(inner);
        row->setStyleSheet(QStringLiteral(
            "QWidget { background: rgba(20,28,40,0.5); border-radius: 6px; }"));
        auto *rLay = new QVBoxLayout(row);
        rLay->setContentsMargins(8, 6, 8, 6);
        rLay->setSpacing(2);

        auto *top = new QHBoxLayout();
        auto *nameLabel = new QLabel(label, row);
        nameLabel->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(200,225,255,0.9); font-size: 11px;"
            "  font-weight: 600; background: transparent; }"));
        top->addWidget(nameLabel);
        top->addStretch(1);
        auto *costLabel = new QLabel(QStringLiteral("%1\xe2\x9a\xa1").arg(cost), row);
        costLabel->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(251,191,36,0.7); font-size: 9px; background: transparent; }"));
        top->addWidget(costLabel);
        rLay->addLayout(top);

        auto *descLabel = new QLabel(desc, row);
        descLabel->setWordWrap(true);
        descLabel->setStyleSheet(QStringLiteral(
            "QLabel { color: rgba(140,165,190,0.6); font-size: 9px; background: transparent; }"));
        rLay->addWidget(descLabel);

        auto *btn = makeActionButton(QStringLiteral("Apply"), row);
        btn->setFixedHeight(26);
        connect(btn, &QPushButton::clicked, this, handler);
        rLay->addWidget(btn);

        lay->addWidget(row);
    };

    // ── Remove Background ──
    makeToolRow(QStringLiteral("Remove Background"),
                QStringLiteral("Automatically remove image background."), 1,
                [this]() {
        QImage src;
        emit selectedImageNeeded(&src);
        if (src.isNull()) {
            statusLabel_->setText(QStringLiteral("Select an image on canvas first."));
            statusLabel_->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(251,191,36,0.9); font-size: 10px; background: transparent; }"));
            statusLabel_->show();
            return;
        }
        statusLabel_->setText(QStringLiteral("Removing background..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([src]() { return laserapp::cloud_ai::removeBackground(src); });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::ImageResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::ImageResult>::finished, this, [this, w]() {
            const auto r = w->result(); w->deleteLater();
            if (r.image.isNull()) {
                statusLabel_->setText(r.error.isEmpty() ? QStringLiteral("Background removal failed.") : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("Background removed!"));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit imageProcessed(r.image, QStringLiteral("Remove Background"));
            }
        });
        w->setFuture(future);
    });

    // ── Auto Enhance ──
    makeToolRow(QStringLiteral("Auto Enhance"),
                QStringLiteral("Improve image quality, color, and sharpness."), 1,
                [this]() {
        QImage src;
        emit selectedImageNeeded(&src);
        if (src.isNull()) {
            statusLabel_->setText(QStringLiteral("Select an image on canvas first."));
            statusLabel_->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(251,191,36,0.9); font-size: 10px; background: transparent; }"));
            statusLabel_->show();
            return;
        }
        statusLabel_->setText(QStringLiteral("Enhancing image..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([src]() { return laserapp::cloud_ai::enhanceImage(src); });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::ImageResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::ImageResult>::finished, this, [this, w]() {
            const auto r = w->result(); w->deleteLater();
            if (r.image.isNull()) {
                statusLabel_->setText(r.error.isEmpty() ? QStringLiteral("Enhancement failed.") : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("Image enhanced!"));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit imageProcessed(r.image, QStringLiteral("Auto Enhance"));
            }
        });
        w->setFuture(future);
    });

    // ── Smart Crop ──
    makeToolRow(QStringLiteral("Smart Crop"),
                QStringLiteral("AI-powered intelligent crop with face/object detection."), 1,
                [this]() {
        QImage src;
        emit selectedImageNeeded(&src);
        if (src.isNull()) {
            statusLabel_->setText(QStringLiteral("Select an image on canvas first."));
            statusLabel_->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(251,191,36,0.9); font-size: 10px; background: transparent; }"));
            statusLabel_->show();
            return;
        }
        statusLabel_->setText(QStringLiteral("Smart cropping..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([src]() {
            laserapp::cloud_ai::SmartCropParams p;
            p.width = 1024; p.height = 1024; p.gravity = QStringLiteral("auto");
            return laserapp::cloud_ai::smartCrop(src, p);
        });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::ImageResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::ImageResult>::finished, this, [this, w]() {
            const auto r = w->result(); w->deleteLater();
            if (r.image.isNull()) {
                statusLabel_->setText(r.error.isEmpty() ? QStringLiteral("Smart crop failed.") : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("Smart crop complete!"));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit imageProcessed(r.image, QStringLiteral("Smart Crop"));
            }
        });
        w->setFuture(future);
    });

    // ── OCR Extract ──
    makeToolRow(QStringLiteral("OCR Extract"),
                QStringLiteral("Extract text from images using AI."), 1,
                [this]() {
        QImage src;
        emit selectedImageNeeded(&src);
        if (src.isNull()) {
            statusLabel_->setText(QStringLiteral("Select an image on canvas first."));
            statusLabel_->setStyleSheet(QStringLiteral(
                "QLabel { color: rgba(251,191,36,0.9); font-size: 10px; background: transparent; }"));
            statusLabel_->show();
            return;
        }
        statusLabel_->setText(QStringLiteral("Extracting text..."));
        statusLabel_->setStyleSheet(hintLabelStyle());
        statusLabel_->show();

        auto future = QtConcurrent::run([src]() { return laserapp::cloud_ai::extractText(src); });
        auto *w = new QFutureWatcher<laserapp::cloud_ai::OcrResult>(this);
        connect(w, &QFutureWatcher<laserapp::cloud_ai::OcrResult>::finished, this, [this, w]() {
            const auto r = w->result(); w->deleteLater();
            if (r.fullText.isEmpty()) {
                statusLabel_->setText(r.error.isEmpty() ? QStringLiteral("No text found in image.") : r.error);
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(248,113,113,0.9); font-size: 10px; background: transparent; }"));
            } else {
                statusLabel_->setText(QStringLiteral("Text extracted! (%1 chars)").arg(r.fullText.length()));
                statusLabel_->setStyleSheet(QStringLiteral(
                    "QLabel { color: rgba(52,211,153,0.9); font-size: 10px; background: transparent; }"));
                emit ocrTextExtracted(r.fullText);
            }
        });
        w->setFuture(future);
    });

    lay->addStretch(1);
    scroll->setWidget(inner);

    auto *outerLay = new QVBoxLayout(page);
    outerLay->setContentsMargins(0, 0, 0, 0);
    outerLay->addWidget(scroll);
    return page;
}

// ─── Cloud Status ──────────────────────────────────────────────

void RightRailAiPanel::setCloudStatus(const QString &tier, int energy)
{
    currentTier_ = tier;
    currentEnergy_ = energy;
    updateEnergyDisplay();
}

void RightRailAiPanel::updateEnergyDisplay()
{
    if (energyLabel_) {
        energyLabel_->setText(QStringLiteral("%1 energy (%2)")
            .arg(currentEnergy_)
            .arg(currentTier_.isEmpty() ? QStringLiteral("--") : currentTier_));
    }
    if (energyBar_) {
        energyBar_->setValue(qMin(currentEnergy_, 100));
    }
}
