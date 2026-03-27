// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include <QtCore/QByteArray>
#include <QtCore/QMap>
#include <QtCore/QPointF>
#include <QtCore/QRect>
#include <QtCore/QRectF>
#include <QtCore/QSet>
#include <QtCore/QString>
#include <QtCore/QVector>

#include <QtGui/QPainterPath>
#include <QtGui/QImage>
#include <QtGui/QContextMenuEvent>
#include <QtGui/QTransform>

#include <QtWidgets/QFrame>
#include <QtWidgets/QGraphicsPathItem>
#include <QtWidgets/QGraphicsEllipseItem>
#include <QtWidgets/QGraphicsRectItem>
#include <QtWidgets/QGraphicsLineItem>
#include <QtWidgets/QGraphicsSimpleTextItem>
#include <QtWidgets/QGraphicsScene>
#include <QtWidgets/QGraphicsView>
#include <QtWidgets/QMenu>

#include <QtSvg/QSvgRenderer>
#include <QtSvgWidgets/QGraphicsSvgItem>

#include <functional>
#include <memory>

#include "shape_item.h"
#include "image_item.h"
#include "svg_structured.h"

#include <QtCore/QQueue>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QHash>

class CameraOverlayItem;
class HeightMapOverlayItem;

/// @brief Interactive SVG visualization and editing widget with support for
/// multiple editing tools (Select, Draw, Edit, Text, Crop, Measure), transform
/// operations, grid snapping, and structured document editing.
///
/// Scene coordinates are in millimeters (mm). Supports multi-select, marquee
/// selection, undo/redo, and real-time visual feedback for all editing operations.
class SvgView final : public QGraphicsView {
public:
	/// Available editing tools and interaction modes.
	enum class Tool {
		Select,      ///< Object selection and manipulation
		Crop,        ///< Rectangular crop tool
		EditNodes,   ///< Bezier node editing with cusp/smooth toggle
		Rect,        ///< Rectangle drawing tool
		Circle,      ///< Circle/ellipse drawing tool
		Line,        ///< Line drawing tool
		Pencil,      ///< Freehand drawing with automatic simplification
		BezierPen,   ///< Interactive Bezier pen (click to add nodes, drag handles)
		Text,        ///< Text creation with font/size selection
		Measure,     ///< Distance measurement with real-time display
	};

	explicit SvgView(QWidget *parent = nullptr);

	void setTool(Tool tool);
	Tool tool() const;
	bool isStructuredMode() const;

	void setResourceBaseDir(QString dir);
	void setDrawAspectLocked(bool enabled);
	bool drawAspectLocked() const;
	// Used to rasterize embedded images (including SVG images) at an appropriate resolution.
	// Scene/document units are mm; we convert mm -> px using dpi/25.4.
	void setRasterDpi(int dpi);
	void setWorkAreaRect(const QRectF &rectMm);
	QRectF workAreaRect() const;

	QVector<int> selectedShapeIndices() const;
	void setSelectedShapeIndices(const QVector<int> &indices);
	bool selectedBounds(QRectF &outBounds) const;

	// Called when user drags resize/rotate handles on the current selection.
	// The transform is in scene coordinates and should be pre-multiplied onto each selected shape.
	std::function<void(QVector<int>, QTransform, QString)> onSelectionTransformCommitted;
	// Called during rotation drag with the current absolute angle in degrees.
	std::function<void(double)> onRotationAnglePreview;
	// Called during interactive fillet drag with the current radius in mm.
	std::function<void(double)> onFilletRadiusPreview;
	// Called when the scene selection changes. Bounds are in scene units (mm).
	std::function<void(QVector<int>, QRectF)> onSelectionChanged;
	// Called when user drags the bend handle on a text item.
	// baseline/arcCenter/arcRadius are in the text item's local/document units (same space as x/y on <text>).
	std::function<void(int, QPointF, bool, QPointF, double, QString)> onTextBendCommitted;
	// Called when user edits shape geometry (e.g. Edit Nodes). Shape is in document local units.
	std::function<void(int, const laserapp::SvgShape &, QString)> onShapeEdited;
	// Called when the selected node handle changes in Edit Nodes mode.
	// handleIdx=-1: no handle selected. isAnchor: anchor vs bezier control handle.
	// isSmooth: only meaningful when isAnchor=true.
	std::function<void(int handleIdx, bool isAnchor, bool isSmooth)> onNodeHandleSelected;

	std::function<void(const laserapp::SvgShape &)> onShapeCreated;

	// Called when user clicks on canvas with Text tool (scene coordinates)
	std::function<void(const QPointF &scenePos)> onTextPlacementClicked;

	// Called on any left-button press on the canvas (e.g., to dismiss overlay panels)
	std::function<void()> onCanvasPressed;

	// Live text preview on canvas
	void setTextPreviewPath(const QPainterPath &path, const QPointF &scenePos);
	void clearTextPreview();

	// Called when image files are dropped on the canvas (paths to image files)
	std::function<void(const QStringList &)> onImagesDropped;

	// Called when project files (SVG, DXF, G-code) are dropped on the canvas
	std::function<void(const QStringList &)> onFilesDropped;

	void loadSvg(const QByteArray &svg);

	void showStructured(const laserapp::SvgDocument &doc,
						const std::function<void(int, QPointF, QPointF)> &onMoved,
						bool snapEnabled,
						const QByteArray &svgBytes = QByteArray());

	void setSnapEnabled(bool enabled);
	void setSnapToObjectsEnabled(bool enabled);
	bool isSnapToObjectsEnabled() const;
	void setSnapDistanceMm(qreal distanceMm);
	qreal snapDistanceMm() const;
	void setSnapDiagnosticsEnabled(bool enabled);
	bool isSnapDiagnosticsEnabled() const;
	void setGridEnabled(bool enabled);
	bool isGridEnabled() const;
	void setGridStep(qreal stepMm);
	qreal gridStep() const;
	void setGridColor(const QColor &color);
	QColor gridColor() const;
	void setGridOpacity(int opacity);
	int gridOpacity() const;
	void setGridGlowIntensity(int intensity);
	int gridGlowIntensity() const;
	void setGridStyle(int style);
	int gridStyle() const;

	void setCanvasBackgroundLight(bool light);
	bool isCanvasBackgroundLight() const;

	void setKerfPreviewEnabled(bool enabled);
	bool isKerfPreviewEnabled() const;
	void setKerfSettings(double kerfWidthMm, int kerfMode);

	void setPathOrderVisible(bool visible);
	bool isPathOrderVisible() const;

	void setGuidesEnabled(bool enabled);
	bool isGuidesEnabled() const;
	void clearGuides();
	void addHorizontalGuide(qreal yScene);
	void addVerticalGuide(qreal xScene);

	// Tool settings controlled by the Tool Settings panel.
	void setNewShapeStrokeWidthMm(qreal mm);
	qreal newShapeStrokeWidthMm() const;
	void setPencilPointSpacingMm(qreal mm);
	qreal pencilPointSpacingMm() const;
	void setPencilSimplifyMm(qreal mm);
	qreal pencilSimplifyMm() const;
	void setPencilAutoCloseDistanceMm(qreal mm);
	qreal pencilAutoCloseDistanceMm() const;
	void setDefaultTextSize(double size);
	double defaultTextSize() const;

	// Emitted during Measure tool drags (distance in scene units; currently mm).
	std::function<void(double)> onMeasureDistanceChanged;

	// Tool change callback - notifies when the tool changes internally (e.g. crop exits on empty click)
	std::function<void(Tool)> onToolChanged;

	// Camera overlay click callback - receives scene position when camera overlay is clicked
	std::function<void(QPointF scenePos)> onCameraOverlayClicked;

	// Process button overlay callback
	std::function<void()> onProcessButtonClicked;
	std::function<void()> onWorkspaceCut2dRequested;
	std::function<void()> onWorkspaceDesign3dRequested;
	std::function<void()> onWorkspaceManufactureRequested;
	void setProcessButtonVisible(bool visible);
	bool isProcessButtonVisible() const;
	void setWorkspaceModeIndex(int modeIndex);
	int workspaceModeIndex() const;
	void setWorkspaceModeButtonsVisible(bool visible);
	bool workspaceModeButtonsVisible() const;

	void setShapeTranslate(int shapeIndex, const QPointF &t);
	void setShapePositionAndTransform(int shapeIndex, const QPointF &translate, const QTransform &transform);
	void setImageShapePixmap(int shapeIndex, const QPixmap &pm);
	void zoomIn();
	void zoomOut();
	void resetZoom();
	void fitToView();
	void zoomToPercent(double percent);

	// Called whenever the view transform changes due to zoom/fit/reset.
	// This keeps external UI (e.g. rulers) in sync without relying on repaint timing.
	std::function<void()> onViewTransformChanged;

	// Optional: allow the owner (MainWindow) to populate a right-click context menu.
	// Called only when no QGraphicsItem handled the context menu event.
	std::function<void(QMenu &, const QPoint &, const QPointF &)> onPopulateContextMenu;

	// Called when user right-click drags selected shapes and releases.
	// Parameters: shape indices, global cursor position at release.
	// Return true if the drop was handled (e.g. dropped on a layer swatch).
	std::function<bool(const QVector<int> &shapeIndices, const QPoint &globalPos)> onLayerDragDrop;

	// Called during right-click drag to let the owner highlight drop targets.
	// globalPos is the current cursor position.
	std::function<void(const QPoint &globalPos)> onLayerDragMove;

	// Called when right-click drag ends (regardless of whether drop was consumed).
	std::function<void()> onLayerDragEnd;

	bool hasValidSvg() const;

	// Temporary overlay used for tool previews (e.g. Trace/Offset dialogs).
	// This does not modify the document; it only draws on top of the scene.
	void setExternalPreviewPath(const QPainterPath &path, const QColor &color);
	void setExternalPreviewPaths(const QVector<QPainterPath> &paths, const QVector<QColor> &colors);
	void clearExternalPreview();

	// Owner-based API (robust): associate previews with an owner QObject and optional id.
	// If owner == nullptr the preview is treated as global. id may be empty to
	// replace/clear all previews for that owner.
	void setExternalPreview(QObject *owner, const QString &id, const QVector<QPainterPath> &paths, const QVector<QColor> &colors, bool fill = true);
	void clearExternalPreview(QObject *owner, const QString &id = QString());
	void clearAllExternalPreviews();

	// Control visibility of external previews (used by View menu toggle).
	void setExternalPreviewsVisible(bool visible);
	bool externalPreviewsVisible() const;

	// Import debug overlay: draw rectangles (in scene units) representing
	// suppressed shapes or auto-cleared image components when enabled.
	void setImportDebugOverlayRects(const QVector<QRectF> &rects, const QVector<QString> &messages = {});
	void clearImportDebugOverlay();

	// Job bounds overlay (e.g. computed toolpath bounds). Rect is in scene units (mm).
	void setJobBoundsRect(const QRectF &rectMm);
	void clearJobBoundsRect();

	// Live camera overlay (for camera registration / job alignment).
	// The overlay image is defined in image pixel coordinates and drawn into the scene using
	// the provided image->scene transform.
	void setCameraOverlayEnabled(bool enabled);
	bool isCameraOverlayEnabled() const;
	void setCameraOverlayEditable(bool editable);
	void setCameraOverlayImage(const QImage &image);
	void clearCameraOverlayImage();
	void setCameraOverlayImageToSceneTransform(const QTransform &imageToScene);
	QTransform cameraOverlayImageToSceneTransform() const;
	void setCameraOverlayOpacity(double opacity);
	double cameraOverlayOpacity() const;

	// Named multi-camera overlay API — one independent slot per camera source ID.
	// All enabled slots are rendered simultaneously, each with its own image and transform.
	void addCameraOverlaySlot(const QString &id);
	void removeCameraOverlaySlot(const QString &id);
	void setCameraOverlaySlotImage(const QString &id, const QImage &image);
	void setCameraOverlaySlotTransform(const QString &id, const QTransform &imageToScene);
	void setCameraOverlaySlotEnabled(const QString &id, bool enabled);
	void setCameraOverlaySlotOpacity(const QString &id, double opacity);
	void setCameraOverlaySlotEditable(const QString &id, bool editable);
	bool hasCameraOverlaySlot(const QString &id) const;
	QTransform cameraOverlaySlotTransform(const QString &id) const;

	// Height-map heatmap overlay on canvas.
	void setHeightMapOverlay(HeightMapOverlayItem *item);
	HeightMapOverlayItem *heightMapOverlay() const;
	void clearHeightMapOverlay();

	// Flush any pending node edit commit to the document
	void flushPendingNodeCommit();

	// Returns the bounding rect of the current selection in scene coords.
	bool selectionShapeBounds(QRectF &outBounds) const;

protected:
	bool viewportEvent(QEvent *event) override;
	bool event(QEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;
	void drawBackground(QPainter *p, const QRectF &rect) override;
	void drawForeground(QPainter *p, const QRectF &rect) override;
	void contextMenuEvent(QContextMenuEvent *event) override;
	void mousePressEvent(QMouseEvent *event) override;
	void mouseMoveEvent(QMouseEvent *event) override;
	void mouseReleaseEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;
	void keyReleaseEvent(QKeyEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void wheelEvent(QWheelEvent *event) override;
	void dragEnterEvent(QDragEnterEvent *event) override;
	void dragMoveEvent(QDragMoveEvent *event) override;
	void dropEvent(QDropEvent *event) override;

private:
	friend class CameraOverlayItem;

	void updateSceneRectForOverlay();
	void onCameraOverlayItemTransformChanged();

	enum class TransformHandle {
		None,
		TopLeft,
		Top,
		TopRight,
		Right,
		BottomRight,
		Bottom,
		BottomLeft,
		Left,
		Rotate,
		TextBend,
	};

	enum class TransformMode {
		None,
		Resize,
		Rotate,
		TextBend,
	};

	struct TransformStartState {
		int shapeIndex = -1;
		QPointF pos;
		QTransform affine;
		double rotationDeg = 0.0;
		QPainterPath scenePath;  // Cached scene path for preview
		bool isImage = false;
		QRectF imageRect;
	};

	qreal sceneUnitsPerPixel() const;
	QVector<QPair<TransformHandle, QPointF>> handlePointsForBounds(const QRectF &bounds) const;
	QRectF handleRectAt(const QPointF &scenePoint, qreal sizeScene) const;
	TransformHandle hitTestHandle(const QPointF &scenePos, const QRectF &bounds) const;
	Qt::CursorShape cursorForHandle(TransformHandle h) const;
	void beginTransform(TransformMode mode, TransformHandle handle, const QPointF &pressScene, const QRectF &bounds);
	void updateTransformPreview(const QPointF &scenePos, Qt::KeyboardModifiers mods);
	void endTransform(bool commit);
	laserapp::TextItem *selectedSingleTextItem(int &outShapeIndex) const;
	bool selectedTextAndCircle(int &outTextIndex, int &outCircleIndex) const;
	QPointF textBendHandleScenePoint(const laserapp::TextItem *item) const;
	void ensureDrawPreview();
	void updateDrawPreview(const QPointF &scenePos, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	void finalizeShape(const QPointF &scenePos, Qt::KeyboardModifiers modifiers = Qt::NoModifier);
	void cancelDrawing();
	void clearBezierPreview();
	void updateBezierPreview(const QPointF &currentPos);
	void finalizeBezierPath(bool closePath);
	QPointF snapScenePoint(const QPointF &scenePos, int ignoreShapeIndex = -1) const;
	void clearNodeHandles();
	void applyNodeEditedShapeToItem(const laserapp::SvgShape &shape);
	void updateNodeHandles();
	void rebuildNodePreview();
	bool beginNodeDrag(const QPointF &scenePos);
	void updateNodeDrag(const QPointF &scenePos);
	void endNodeDrag(bool commit);
	QRect selectionOverlayViewportRect() const;
	void clearStructured();
	void cancelGroupMove();

	QGraphicsScene scene_;
	QGraphicsSvgItem svgItem_;
	QByteArray rawSvgBytes_;
	std::unique_ptr<QSvgRenderer> renderer_;
	QVector<laserapp::IndexedItemBase *> structuredItems_;
	QVector<laserapp::SvgShapeType> structuredTypes_;
	laserapp::SvgDocument structuredDocCache_;
	bool hasStructuredDocCache_ = false;
	bool syncingGroupSelection_ = false;
	bool structuredMode_ = false;
	uint64_t structuredGeneration_ = 0;  // Incremented each time showStructured/clearStructured is called
	// Queue of image items that still have a retained full QImage waiting
	// to be converted to QPixmap. We process this queue on a timer to
	// avoid doing many large QPixmap uploads in a single event loop turn.
	QQueue<QPointer<laserapp::ImageItem>> pendingFullImageQueue_;
	QTimer pendingFullImageTimer_;
	// If true, the view will NOT automatically convert retained full QImages
	// into QPixmaps. Full QPixmaps will only be created on-demand (double-click
	// or explicit request) which avoids bulk GPU uploads during document replace.
	bool fullPixmapOnDemand_ = true;

public:
	Q_INVOKABLE void enqueueFullImageForConversion(QObject *item);

	void setFullPixmapOnDemand(bool v) { fullPixmapOnDemand_ = v; }
	bool fullPixmapOnDemand() const { return fullPixmapOnDemand_; }
	Tool tool_ = Tool::Select;
	bool drawing_ = false;
	bool drawAspectLocked_ = false;
	bool transforming_ = false;
	TransformMode transformMode_ = TransformMode::None;
	TransformHandle activeHandle_ = TransformHandle::None;
	QVector<int> transformSelection_;
	QVector<TransformStartState> transformStart_;
	QRectF transformBoundsStart_;
	QPointF transformPressScene_{0, 0};
	QPointF transformAnchorScene_{0, 0};
	QPointF transformCenterScene_{0, 0};
	qreal transformStartAngleRad_ = 0.0;
	QTransform transformDelta_;
	QPointF drawStartScene_{0, 0};
	QPointF lastScene_{0, 0};
	QPainterPath drawPath_;
	QPointF pencilLastScene_{0, 0};
	bool pencilHasLast_ = false;
	QGraphicsPathItem *drawPreview_ = nullptr;
	QGraphicsPathItem *textPreviewItem_ = nullptr;
	QGraphicsPathItem *externalPreview_ = nullptr;
	QVector<QGraphicsPathItem *> externalPreviewItems_;

	// Controls whether external previews are visible. Default true.
	bool externalPreviewsVisible_ = true;

	// external previews grouped by owner -> id -> items
	QHash<QObject*, QHash<QString, QVector<QGraphicsPathItem*>>> externalPreviewsByOwner_;
	QSet<QObject*> externalPreviewOwnersConnected_;
	QGraphicsRectItem *jobBoundsOverlay_ = nullptr;
	// Import debug overlay (rects in scene units and optional messages) - DISABLED
	// QVector<QRectF> importDebugRects_;
	// QVector<QString> importDebugMessages_;
	QVector<QGraphicsItem *> nodeHandleItems_;
	QVector<QGraphicsItem *> nodeHelperItems_;
	QHash<QGraphicsItem *, int> nodeHandleIndex_;
	QHash<QGraphicsItem *, int> nodeSegmentHandleIndex_;
	QVector<QPainterPath::Element> nodePathElements_;
	QSet<int> nodeSmoothAnchorElements_;
	int nodeShapeIndex_ = -1;
	int nodeActiveHandle_ = -1;
	int nodeSelectedHandle_ = -1;
	int nodeActiveSegmentElement_ = -1;
	bool nodeDraggingSegment_ = false;
	bool nodeDragging_ = false;
	bool nodeDirty_ = false;
	bool nodeEditPendingCommit_ = false;
	bool updatingNodeHandles_ = false;
	laserapp::SvgShape nodeShapeStart_;
	laserapp::SvgShape nodeShapeEdited_;

	// Fillet (corner rounding) state
	bool filletDragging_ = false;
	QPointF filletAnchorScene_{0, 0};
	int filletAnchorElement_ = -1;
	double filletRadiusMm_ = 2.0;

	QGraphicsLineItem *measureLine_ = nullptr;
	QGraphicsSimpleTextItem *measureText_ = nullptr;
	bool measuring_ = false;
	QPointF measureStartScene_{0, 0};

	// Canvas background color mode
	bool canvasBackgroundLight_ = false;

	// View panning (hand tool): Space+Left-drag or Middle-mouse drag.
	bool spaceDown_ = false;
	bool panning_ = false;
	bool panningFromSpace_ = false;
	QPoint panLastViewportPos_{0, 0};

	// Marquee selection (custom rubber band) to support Shift-add and Alt-subtract.
	enum class MarqueeOp {
		Replace,
		Add,
		Subtract,
	};
	bool marqueeSelecting_ = false;
	MarqueeOp marqueeOp_ = MarqueeOp::Replace;
	QPoint marqueeStartViewportPos_{0, 0};
	class QRubberBand *marqueeRubberBand_ = nullptr;
	QSet<QGraphicsItem *> marqueeInitialSelection_;

	// Rigid multi-selection move (single anchor drives snapping for the whole group).
	struct GroupMoveItem {
		laserapp::IndexedItemBase *item = nullptr;
		int shapeIndex = -1;
		QPointF startPos{0, 0};
		std::function<void(int, QPointF, QPointF)> onMoved;
	};
	bool groupMovePending_ = false;
	bool groupMoving_ = false;
	QPoint groupMovePressViewportPos_{0, 0};
	QPointF groupMovePressScene_{0, 0};
	QVector<GroupMoveItem> groupMoveItems_;
	QPointF groupMoveAnchorSceneStart_{0, 0};
	QRectF groupMoveStartBounds_;
	QVector<QPointF> groupMoveStartSnapPoints_;

	// Pinch zoom (trackpad/touch).
	bool pinchActive_ = false;
	qreal pinchLastScaleFactor_ = 1.0;

	// Direct touch handling for Android (pinch zoom + two-finger pan)
	bool touchActive_ = false;
	int touchPointCount_ = 0;
	QPointF touchLastCenter_;
	qreal touchLastDistance_ = 0;
	bool touchPanning_ = false;
	bool touchSyntheticMouseDown_ = false; // tracking synthesized mouse press from single-finger
	bool pendingInitialFit_ = false;

	bool gridEnabled_ = true;
	qreal gridStep_ = 1.0;
	QColor gridColor_ = QColor(0, 200, 220);
	int gridOpacity_ = 55;
	int gridGlowIntensity_ = 10;
	int gridStyle_ = 0;
	qreal gridFadeAlpha_ = 1.0;
	bool kerfPreviewEnabled_ = false;
	double kerfWidthMm_ = 0.0;
	int kerfMode_ = 0; // 0=OnPath, 1=Inside, 2=Outside
	bool pathOrderVisible_ = false;
	bool snapEnabled_ = false;
	bool snapToObjectsEnabled_ = false;
	qreal snapDistanceMm_ = 0.5;
	bool snapDiagnosticsEnabled_ = false;
	mutable bool snapDiagValid_ = false;
	mutable QPointF snapDiagIn_{0, 0};
	mutable QPointF snapDiagOut_{0, 0};
	mutable bool snapDiagPointObj_ = false;
	mutable bool snapDiagXObj_ = false;
	mutable bool snapDiagYObj_ = false;
	mutable bool snapDiagXGrid_ = false;
	mutable bool snapDiagYGrid_ = false;
	// Rotate transform diagnostics (angle snapping + readout).
	mutable bool rotateDiagValid_ = false;
	mutable QPointF rotateDiagCursor_{0, 0};
	mutable qreal rotateDiagDegRaw_ = 0.0;
	mutable qreal rotateDiagDegUsed_ = 0.0;
	mutable bool rotateDiagSnapped_ = false;
	// Node editing snap diagnostics (separate from generic tool snapping).
	mutable bool nodeSnapDiagValid_ = false;
	mutable QPointF nodeSnapDiagIn_{0, 0};
	mutable QPointF nodeSnapDiagOut_{0, 0};
	mutable bool nodeSnapDiagUsedWeld_ = false;
	mutable bool nodeSnapDiagPointObj_ = false;
	mutable bool nodeSnapDiagXObj_ = false;
	mutable bool nodeSnapDiagYObj_ = false;
	mutable bool nodeSnapDiagXGrid_ = false;
	mutable bool nodeSnapDiagYGrid_ = false;
	qreal newShapeStrokeWidthMm_ = 1.0;
	qreal pencilPointSpacingMm_ = 0.25;
	qreal pencilSimplifyMm_ = 0.15;
	qreal pencilAutoCloseDistanceMm_ = 0.5;
	bool guidesEnabled_ = false;
	QVector<qreal> hGuides_;
	QVector<qreal> vGuides_;
	bool draggingGuide_ = false;
	bool dragGuideVertical_ = false;
	int dragGuideIndex_ = -1;
	QString resourceBaseDir_;
	int rasterDpi_ = 254;
	QRectF workAreaRect_{0, 0, 400.0, 400.0};

	bool cameraOverlayEnabled_ = false;
	bool cameraOverlayEditable_ = false;
	double cameraOverlayOpacity_ = 0.60;
	QImage cameraOverlayImage_;
	QTransform cameraOverlayImageToScene_;
	CameraOverlayItem *cameraOverlayItem_ = nullptr;
	// Named per-camera overlay slots (one per camera source ID, all rendered simultaneously).
	QMap<QString, CameraOverlayItem *> namedCameraOverlayItems_;
	HeightMapOverlayItem *heightMapOverlayItem_ = nullptr;
	QString lastText_ = "Text";
	double lastTextSize_ = 24.0;
	QString lastTextFamily_;
	bool lastTextBold_ = false;
	bool lastTextItalic_ = false;
	laserapp::TextAlign lastTextAlign_ = laserapp::TextAlign::Left;
	double lastTextLetterSpacing_ = 0.0;
	double lastTextLineHeight_ = 0.0;
	bool lastTextVertical_ = false;
	bool lastTextWeld_ = false;
	int textBendShapeIndex_ = -1;
	int textBendCircleIndex_ = -1;
	double textBendStartRadius_ = 0.0;
	double textBendPreviewRadius_ = 0.0;
	QPointF textBendStartBaseline_{0, 0};
	bool textBendStartHasCenter_ = false;
	QPointF textBendStartCenter_{0, 0};
	QPointF textBendPreviewBaseline_{0, 0};
	bool textBendPreviewHasCenter_ = false;
	QPointF textBendPreviewCenter_{0, 0};

	// Bezier pen tool state.
	struct BezierAnchor {
		QPointF pos;         // Anchor point position
		QPointF handleIn;    // Control handle coming into this point (relative to pos)
		QPointF handleOut;   // Control handle going out of this point (relative to pos)
		bool smooth = true;  // If true, handleIn and handleOut are symmetric
	};
	QVector<BezierAnchor> bezierAnchors_;
	bool bezierDragging_ = false;
	QPointF bezierDragStart_{0, 0};
	QGraphicsPathItem *bezierPreview_ = nullptr;
	QVector<QGraphicsEllipseItem *> bezierHandleItems_;
	QVector<QGraphicsLineItem *> bezierHandleLines_;

	// Right-click drag-to-layer state
	bool layerDragPending_ = false;
	bool layerDragging_ = false;
	QPoint layerDragPressViewportPos_{0, 0};
	QVector<int> layerDragShapeIndices_;
	QPainterPath layerDragGhostPath_;     // Combined outline in scene coords
	QPointF layerDragGhostOffset_{0, 0};  // Current global cursor offset for ghost
	QGraphicsPathItem *layerDragGhostItem_ = nullptr;

	// Process button overlay
	class QPushButton *processButton_ = nullptr;
	class QToolButton *workspaceMode2dButton_ = nullptr;
	class QToolButton *workspaceMode3dButton_ = nullptr;
	class QToolButton *workspaceModeManufactureButton_ = nullptr;
	int workspaceModeIndex_ = 0;
	bool workspaceModeButtonsVisible_ = false;
};
// Utility: attempt to auto-clear uniform backgrounds from raster images (used during import
// and available to image items via context menu).
QImage autoClearBackground(QImage img);
