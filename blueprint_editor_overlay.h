// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"
#include "blueprint_types.h"
#include "blueprint_expression.h"

#include <QGraphicsScene>
#include <QGraphicsView>
#include <QListWidget>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>

class QLineEdit;
class QComboBox;
class QCheckBox;
class QLabel;
class QToolButton;
class QGraphicsEllipseItem;
class QGraphicsLineItem;
class QGraphicsPathItem;

/**
 * @brief Sketch tool mode for the blueprint canvas.
 */
enum class BlueprintTool {
    Select,
    DrawLine,
    DrawRect,
    DrawCircle,
    DrawArc,
    DrawSpline,
    ConstructionLine,
    AddDimension,
    AddConstraint,
};

/**
 * @brief Full-screen overlay for creating/editing Blueprints.
 *
 * Provides a constrained 2D sketch environment with:
 *   - Sketch canvas with entity drawing tools
 *   - Parameter table with expression support
 *   - Constraint system (geometric + dimensional)
 *   - Live preview of generated output
 *   - Save/load as .axblueprint files
 *   - "Finish Blueprint" commits shapes to document
 */
class BlueprintEditorOverlay : public GeneratorOverlay {
    Q_OBJECT
public:
    explicit BlueprintEditorOverlay(GeneratorOverlayHost *host,
                                    QWidget *canvasContainer,
                                    QWidget *parent = nullptr);
    ~BlueprintEditorOverlay() override;

    /// Load an existing blueprint for editing.
    void loadBlueprint(const blueprint::Blueprint &bp);

    /// Get current blueprint state.
    const blueprint::Blueprint &currentBlueprint() const { return blueprint_; }

signals:
    void blueprintSaved(const blueprint::Blueprint &bp);

protected:
    // GeneratorOverlay interface
    QString generatorTitle() const override;
    QString settingsKeyBase() const override;
    void buildForm(QFormLayout *form) override;
    void loadSettings(QSettings &s) override;
    void saveSettings(QSettings &s) override;
    QVector<QPainterPath> generatePreviewPaths() override;
    void commitToCanvas() override;
    int overlayWidth() const override { return 700; }
    int overlayMaxHeight() const override { return 600; }
    QColor accentColor() const override { return QColor(120, 100, 255); }

private slots:
    void onToolChanged(int toolIndex);
    void onParameterChanged();
    void onEntitySelected(const QString &entityId);
    void onAddParameter();
    void onRemoveParameter();
    void onSaveBlueprint();
    void onLoadBlueprint();
	void onPublishToMarketplace();
    // UI building
    void buildEditorUi(QFormLayout *form);
    QWidget *buildToolbar();
    QWidget *buildSketchCanvas();
    QWidget *buildParameterPanel();
    QWidget *buildConstraintPanel();
    QWidget *buildMetadataPanel();

    // Sketch canvas interaction
    void canvasMousePress(QPointF scenePos);
    void canvasMouseMove(QPointF scenePos);
    void canvasMouseRelease(QPointF scenePos);

    // Entity management
    QString addPoint(double x, double y, bool construction = false);
    QString addLine(const QString &startPt, const QString &endPt, bool construction = false);
    QString addRect(const QString &originPt, double w, double h);
    QString addCircle(const QString &centerPt, double radius);
    QString addArc(const QString &centerPt, double radius, double startDeg, double sweepDeg);

    // Expression resolution
    void resolveExpressions();
    blueprint::ExpressionEvaluator::VarMap buildVarMap() const;

    // Canvas rendering
    void refreshSketchCanvas();
    void drawEntity(const blueprint::SketchEntity &entity);
    void drawConstraintAnnotations();
    void highlightEntity(const QString &id, bool selected);

    // Parameter table sync
    void syncParameterTable();
    void syncConstraintList();

private:
    blueprint::Blueprint blueprint_;
    BlueprintTool currentTool_ = BlueprintTool::Select;

    // Drawing state
    QString pendingStartPoint_;
    QPointF lastMousePos_;
    bool isDrawing_ = false;
    QString selectedEntityId_;

    // UI widgets
    QGraphicsScene *sketchScene_ = nullptr;
    QGraphicsView *sketchView_ = nullptr;
    QTableWidget *paramTable_ = nullptr;
    QListWidget *constraintList_ = nullptr;
    QLineEdit *nameEdit_ = nullptr;
    QLineEdit *categoryEdit_ = nullptr;
    QComboBox *toolCombo_ = nullptr;
    QLabel *statusLabel_ = nullptr;

    // Scene item tracking
    QHash<QString, QGraphicsItem *> entityItems_;
    QVector<QGraphicsItem *> constraintItems_;

    using VarMap = blueprint::ExpressionEvaluator::VarMap;
};
