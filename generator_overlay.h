// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#pragma once

#include "canvas_compartment.h"
#include "generator_overlay_host.h"

#include <QFormLayout>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QTimer>

class SvgView;

/**
 * @brief Abstract base class for generator overlay compartments.
 *
 * Extends CanvasCompartment with a scrollable parameter form, live canvas
 * preview via setExternalPreview(), and a commit/cancel lifecycle driven
 * by Enter/Escape keys.
 *
 * Subclasses override buildForm(), loadSettings(), saveSettings(),
 * generatePreviewPaths(), and commitToCanvas() to define a specific generator.
 */
class GeneratorOverlay : public CanvasCompartment {
	Q_OBJECT
public:
	explicit GeneratorOverlay(GeneratorOverlayHost *host,
							  QWidget *canvasContainer,
							  QWidget *parent = nullptr);
	~GeneratorOverlay() override;

	/// Show and activate the overlay. Loads settings and starts preview.
	virtual void activate();

	/// Hide and deactivate the overlay. Clears preview.
	void deactivate();

	/// Whether this overlay is currently active.
	bool isActive() const { return active_; }

	/// Commit the current generator result and deactivate.
	void commitAndClose();

	/// Request a preview update (immediate or debounced).
	/// Public so subclasses can use it in connect() calls.
	void schedulePreviewUpdate();

	/// Initialize the overlay content (must be called after construction).
	void initOverlay();

signals:
	void committed();
	void cancelled();
	void closed();

protected:
	// --- Subclass API: required overrides ---

	/// Display title for the overlay header, e.g. "BOX GENERATOR".
	virtual QString generatorTitle() const = 0;

	/// QSettings key prefix, e.g. "Generators/Box/".
	virtual QString settingsKeyBase() const = 0;

	/// Build parameter widgets into the form layout. Called once on first activate.
	virtual void buildForm(QFormLayout *form) = 0;

	/// Load last-used parameter values from settings into form widgets.
	virtual void loadSettings(QSettings &s) = 0;

	/// Save current parameter values to settings (called on commit).
	virtual void saveSettings(QSettings &s) = 0;

	/// Generate preview paths for display on the canvas.
	/// Return empty vector to clear the preview.
	virtual QVector<QPainterPath> generatePreviewPaths() = 0;

	/// Commit the generator output to the document (shapes + undo command).
	virtual void commitToCanvas() = 0;

	// --- Subclass API: optional overrides ---

	/// Width of the overlay (default 280).
	virtual int overlayWidth() const { return 280; }

	/// Maximum height of the overlay (default 460).
	virtual int overlayMaxHeight() const { return 460; }

	/// Accent color for styling (default blue).
	virtual QColor accentColor() const { return QColor(64, 180, 255); }

	/// Colors for preview paths. Default: single accent color at 220 alpha.
	virtual QVector<QColor> previewColors() const;

	/// Whether preview paths should be filled. Default: true.
	virtual bool previewFill() const { return true; }

	/// Preview identifier string. Default: generatorTitle() lowercased.
	virtual QString previewId() const;

	// --- Helpers available to subclasses ---

	/// Access the host interface.
	GeneratorOverlayHost *host() const { return host_; }

	/// Set debounce delay for preview updates (0 = immediate). Use for
	/// expensive generators like QR/barcode.
	void setPreviewDebounceMs(int ms);

	/// Center a painter path in the work area.
	QPainterPath centerInWorkArea(const QPainterPath &path) const;

	/// Convert an SvgShape vector to a single centered QPainterPath.
	QPainterPath shapesToPreviewPath(const QVector<laserapp::SvgShape> &shapes) const;

	/// CanvasCompartment override.
	void createContent() override;

	/// Handle Enter (commit) and Escape (cancel) keys.
	void keyPressEvent(QKeyEvent *event) override;

private slots:
	void onPreviewTimerFired();

protected:
	virtual void updateLivePreview();
	void clearLivePreview();

private:
	void setupOverlay();

	GeneratorOverlayHost *host_ = nullptr;

protected:
	QWidget *canvasContainer_ = nullptr;

private:
	bool active_ = false;
	bool formBuilt_ = false;
	QFormLayout *form_ = nullptr;
	QScrollArea *scrollArea_ = nullptr;
	QTimer *previewTimer_ = nullptr;
	int previewDebounceMs_ = 0;
	QSettings settings_{QStringLiteral("AxisGlam"), QStringLiteral("AxisGlam")};
	QPushButton *applyBtn_ = nullptr;
	QPushButton *cancelBtn_ = nullptr;
};
