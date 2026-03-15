// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "generator_overlay.h"
#include "blueprint_types.h"
#include "blueprint_expression.h"

#include <QGraphicsEllipseItem>
#include <QGraphicsScene>
#include <QGraphicsView>
#include <QListWidget>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QUndoStack>

class QLineEdit;
class QPlainTextEdit;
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
    void activate() override;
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
    bool eventFilter(QObject *obj, QEvent *ev) override;
    void keyPressEvent(QKeyEvent *e) override;

private slots:
    void onToolChanged(int toolIndex);
    void onParameterChanged();
    void onEntitySelected(const QString &entityId);
    void onAddParameter();
    void onRemoveParameter();
    void onSaveBlueprint();
    void onLoadBlueprint();
	void onPublishToMarketplace();
    void onParamUndoTimeout();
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
    QString addSpline(const QStringList &ctrlPtIds, bool closed = false);

    // Snap indicator
    void updateSnapIndicator(QPointF scenePos);
    void removeSnapIndicator();

    // Undo helpers
    void reloadBlueprintState(const blueprint::Blueprint &bp);
    void captureUndoBefore(const QString &desc);
    void commitUndo();
    void discardUndoBefore();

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
    bool gridVisible_ = true;
    QString selectedEntityId_;

    // Spline-in-progress control points
    QStringList splinePoints_;

    // Snap-indicator item (owned by scene, nulled on clear)
    QGraphicsEllipseItem *snapDot_ = nullptr;

    // Undo / redo
    QUndoStack *undoStack_ = nullptr;
    blueprint::Blueprint undoBefore_;
    QString undoDesc_;
    bool undoCaptured_ = false;
    bool paramUndoDirty_ = false;
    QTimer *paramUndoTimer_ = nullptr;

    // UI widgets
    QGraphicsScene *sketchScene_ = nullptr;
    QGraphicsView *sketchView_ = nullptr;
    QTableWidget *paramTable_ = nullptr;
    QListWidget *constraintList_ = nullptr;
    QLineEdit *nameEdit_ = nullptr;
    QLineEdit *categoryEdit_ = nullptr;
    QComboBox *toolCombo_ = nullptr;
    QLabel *statusLabel_ = nullptr;
    QLabel *coordLabel_ = nullptr;
    QPlainTextEdit *descEdit_ = nullptr;
    QVector<QToolButton *> toolBtns_;

    // Scene item tracking
    QHash<QString, QGraphicsItem *> entityItems_;
    QVector<QGraphicsItem *> constraintItems_;
    QGraphicsItem *tempPreviewItem_ = nullptr;

    using VarMap = blueprint::ExpressionEvaluator::VarMap;
};
