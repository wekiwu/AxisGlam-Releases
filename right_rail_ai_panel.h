// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QLineEdit>
#include <QComboBox>
#include <QPushButton>
#include <QLabel>
#include <QProgressBar>
#include <QVBoxLayout>
#include <QScrollArea>

/**
 * @brief Full-featured AI panel for the right rail, matching the creator site's AI tab.
 *
 * Five mode tabs: Generate (SVG), Edit (SVG), Style (SVG), Image (DALL-E), Tools (Cloudinary).
 * Each sub-tab provides an interactive UI that calls cloud_ai_client functions.
 */
class RightRailAiPanel : public QWidget {
    Q_OBJECT
public:
    explicit RightRailAiPanel(QWidget *parent = nullptr);

    /// Update the cloud status bar (tier, energy)
    void setCloudStatus(const QString &tier, int energy);

signals:
    // SVG operations (host should handle import)
    void svgGenerated(const QString &svg, const QString &label);
    void imageGenerated(const QString &tempPath);
    void ocrTextExtracted(const QString &text);
    // Request host to provide selected shapes SVG for edit/style
    void selectedSvgNeeded(QString *outSvg);
    // Request host to provide selected image for tools
    void selectedImageNeeded(QImage *outImage);
    // Image replacement after cloud processing
    void imageProcessed(const QImage &result, const QString &label);

private:
    void buildUi();
    QWidget *buildGenerateTab();
    QWidget *buildEditTab();
    QWidget *buildStyleTab();
    QWidget *buildImageTab();
    QWidget *buildToolsTab();
    void updateEnergyDisplay();

    // Shared style helpers
    static QString buttonStyle();
    static QString inputStyle();
    static QString sectionLabelStyle();
    static QString hintLabelStyle();
    static QPushButton *makeActionButton(const QString &text, QWidget *parent);
    static QLabel *makeSectionLabel(const QString &text, QWidget *parent);

    QTabWidget *modeTabs_ = nullptr;
    QLabel *energyLabel_ = nullptr;
    QProgressBar *energyBar_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    // Generate tab widgets
    QTextEdit *genPrompt_ = nullptr;
    QPushButton *genBtn_ = nullptr;

    // Edit tab widgets
    QTextEdit *editInstruction_ = nullptr;
    QPushButton *editBtn_ = nullptr;

    // Style tab widgets
    QComboBox *styleCombo_ = nullptr;
    QPushButton *styleBtn_ = nullptr;

    // Image tab widgets
    QTextEdit *imgPrompt_ = nullptr;
    QPushButton *imgBtn_ = nullptr;

    // Status
    QString currentTier_;
    int currentEnergy_ = 0;
};
