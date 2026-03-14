// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef CANVAS_COMPARTMENT_H
#define CANVAS_COMPARTMENT_H

#include <QWidget>
#include <QVBoxLayout>
#include <QString>
#include <QColor>

/**
 * @brief Base class for floating overlay compartments on the canvas.
 * 
 * Provides consistent styling, shadow effects, and layout management.
 * Subclasses implement specific UI content in createContent().
 */
class CanvasCompartment : public QWidget {
	Q_OBJECT
public:
	explicit CanvasCompartment(QWidget *parent = nullptr);
	virtual ~CanvasCompartment() = default;

	/// Configure compartment appearance (call this after construction)
	void setCompartmentStyle(const QString &title,
							 const QColor &accentColor = QColor(64, 180, 255),
							 int width = 260,
							 int maxHeight = 580);
	
	/// Get the content area layout (subclasses add widgets here)
	QVBoxLayout* contentLayout() const { return contentLayout_; }
	
	/// Set compartment visibility
	void setCompartmentVisible(bool visible) { setVisible(visible); }
	
	/// Bring compartment to front
	void bringToFront() { raise(); }

protected:
	/// Subclasses override this to populate content
	virtual void createContent() = 0;
	
	/// Get the main container for adding widgets
	QWidget* getContentWidget() const { return contentWidget_; }
	
	void showEvent(QShowEvent *event) override;
	
	QVBoxLayout *rootLayout_ = nullptr;
	QVBoxLayout *contentLayout_ = nullptr;
	QWidget *contentWidget_ = nullptr;
	int maxHeight_ = 0;
	
private:
	void initializeBase();
	void applyDropShadow(const QColor &color);
	int computeContentHeight() const;
};

#endif // CANVAS_COMPARTMENT_H
