// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#include "start_screen_helpers.h"
#include "icons_helpers.h"
#include <QVBoxLayout>
#include <QLabel>
#include <QSizePolicy>
#include <QColor>

// Helper to adjust color brightness
static QString adjustColorBrightness(const QString &colorStr, int adjustment) {
    QColor color(colorStr);
    if (!color.isValid()) return colorStr;
    
    int h, s, v;
    color.getHsv(&h, &s, &v);
    v = qBound(0, v + adjustment, 255);
    color.setHsv(h, s, v);
    return color.name();
}

QPushButton* makeGoalCard(const QString &iconType, const QString &title, const QString &desc, const QString &bgColor) {
    auto *card = new QPushButton();
    card->setCursor(Qt::PointingHandCursor);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    card->setMinimumHeight(120);
    card->setStyleSheet(QString(
        "QPushButton { "
        "    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
        "        stop:0 %1, stop:1 %2); "
        "    border-radius: 16px; "
        "    border: 2px solid rgba(16, 185, 210, 30); "
        "    text-align: center; "
        "    padding: 20px; "
        "} "
        "QPushButton:hover { "
        "    border: 2px solid rgba(16, 185, 210, 120); "
        "    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
        "        stop:0 %3, stop:1 %4); "
        "} "
        "QPushButton:pressed { "
        "    background: rgba(16, 185, 210, 40); "
        "    border: 2px solid rgba(16, 185, 210, 150); "
        "}"
    ).arg(bgColor)
     .arg(adjustColorBrightness(bgColor, -15))
     .arg(adjustColorBrightness(bgColor, 10))
     .arg(bgColor));

    auto *layout = new QVBoxLayout(card);
    layout->setSpacing(8);
    layout->setContentsMargins(16, 16, 16, 16);

    auto *iconLabel = new QLabel();
    QIcon icon = icons_helpers::createStartScreenIcon(iconType);
    if (!icon.isNull()) {
        iconLabel->setPixmap(icon.pixmap(QSize(56, 56)));
    }
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(iconLabel);

    layout->addSpacing(4);

    auto *titleLabel = new QLabel(title);
    QFont tf = titleLabel->font();
    tf.setBold(true);
    tf.setPointSizeF(tf.pointSizeF() * 1.25);
    titleLabel->setFont(tf);
    titleLabel->setStyleSheet("color: white; font-weight: 600;");
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(titleLabel);

    auto *descLabel = new QLabel(desc);
    descLabel->setStyleSheet("color: rgba(255, 255, 255, 180); font-size: 13px;");
    descLabel->setWordWrap(true);
    descLabel->setAlignment(Qt::AlignCenter);
    descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(descLabel);
    layout->addStretch();

    return card;
}

QPushButton* makeGenCard(const QString &iconType, const QString &title, const QString &desc, const QString &bgColor) {
    auto *card = new QPushButton();
    card->setCursor(Qt::PointingHandCursor);
    card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    card->setMinimumSize(150, 120);
    card->setStyleSheet(QString(
        "QPushButton { "
        "    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
        "        stop:0 %1, stop:1 %2); "
        "    border-radius: 14px; "
        "    border: 2px solid rgba(16, 185, 210, 25); "
        "    text-align: center; "
        "    padding: 14px; "
        "} "
        "QPushButton:hover { "
        "    border: 2px solid rgba(16, 185, 210, 140); "
        "    background: qlineargradient(x1:0, y1:0, x2:0, y2:1, "
        "        stop:0 %3, stop:1 %4); "
        "} "
        "QPushButton:pressed { "
        "    background: rgba(16, 185, 210, 35); "
        "    border: 2px solid rgba(16, 185, 210, 160); "
        "}"
    ).arg(bgColor)
     .arg(adjustColorBrightness(bgColor, -12))
     .arg(adjustColorBrightness(bgColor, 8))
     .arg(bgColor));

    auto *layout = new QVBoxLayout(card);
    layout->setSpacing(8);
    layout->setContentsMargins(10, 10, 10, 10);

    auto *iconLabel = new QLabel();
    QIcon icon = icons_helpers::createStartScreenIcon(iconType);
    if (!icon.isNull()) {
        iconLabel->setPixmap(icon.pixmap(QSize(56, 56)));
    }
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(iconLabel);

    layout->addSpacing(2);

    auto *titleLabel = new QLabel(title);
    QFont tf = titleLabel->font();
    tf.setBold(true);
    tf.setPointSizeF(tf.pointSizeF() * 1.1);
    titleLabel->setFont(tf);
    titleLabel->setStyleSheet("color: white; font-weight: 600;");
    titleLabel->setAlignment(Qt::AlignCenter);
    titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(titleLabel);

    auto *descLabel = new QLabel(desc);
    descLabel->setStyleSheet("color: rgba(255, 255, 255, 160); font-size: 11px;");
    descLabel->setAlignment(Qt::AlignCenter);
    descLabel->setWordWrap(true);
    descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    layout->addWidget(descLabel);

    return card;
}
