// Copyright (c) 2024-2026 AxisGlam. All rights reserved.
// Proprietary and confidential. Unauthorized copying is prohibited.

#ifndef MENU_COMPARTMENT_H
#define MENU_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QToolButton>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QLabel>
#include <QLineEdit>

class QAction;
class QMenu;

class MenuCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit MenuCompartment(QWidget *parent = nullptr);

	void populateFileSection(
		QAction *quickStartAct, QAction *startScreenAct, QAction *selectMachineAct,
		QAction *newAct, QAction *openAct, QAction *openGcodeAct,
		QMenu *recentMenu,
		QAction *saveAct, QAction *saveAsAct,
		const QList<QAction*> &importActions,
		const QList<QAction*> &exportActions,
		QAction *printAct, QAction *printPreviewAct);

	void populateEditSection(
		QAction *undoAct, QAction *redoAct, QAction *undoHistoryAct,
		QAction *copyAct, QAction *pasteAct, QAction *deleteAct,
		QAction *groupAct, QAction *ungroupAct,
		QAction *preferencesAct);

	void populateDesignSection(
		const QList<QAction*> &shapeActions,
		const QList<QAction*> &transformActions,
		const QList<QAction*> &alignActions,
		const QList<QAction*> &arrangeActions,
		const QList<QAction*> &pathActions,
		const QList<QAction*> &imageActions,
		const QList<QAction*> &textActions,
		QAction *resizeDocAct);

	void populateGenerateSection(
		const QList<QPair<QString, QList<QAction*>>> &generatorCategories);

	void populateViewSection(
		QAction *zoomInAct, QAction *zoomOutAct,
		QAction *zoomResetAct, QAction *zoomFitAct,
		QAction *toggle3dAct,
		const QList<QAction*> &gridSnapActions,
		const QList<QAction*> &rulersGuidesActions,
		QAction *kerfPreviewAct, QAction *pathOrderAct,
		QAction *lighterCanvasAct,
		const QList<QAction*> &unitsActions,
		const QList<QAction*> &panelsActions,
		QAction *heightMapAct,
		QAction *resetCompartmentsAct);

	void populateLaserSection(
		QAction *selectMachineAct, QAction *manageMachinesAct,
		QAction *rotaryAct, QAction *firmwareAct,
		QAction *processJobAct, QAction *exportGcodeAct,
		const QList<QAction*> &frameActions,
		QAction *grblSettingsAct, QAction *ruidaAct,
		QAction *qfdAct = nullptr,
		QAction *print3dAct = nullptr,
		QAction *design3dAct = nullptr);

	void populateHelpSection(QAction *keyboardShortcutsAct, QAction *examplesAct = nullptr, QAction *licenseAct = nullptr, QAction *exitAct = nullptr, QAction *runScriptAct = nullptr);

	void refreshThemeStyling();

protected:
	void createContent() override;
	void showEvent(QShowEvent *event) override;

private:
	QWidget *scrollContent_ = nullptr;
	QVBoxLayout *sectionsLayout_ = nullptr;
	QLineEdit *searchEdit_ = nullptr;
	QLabel *searchResultLabel_ = nullptr;

	// Full-width row: [icon] [label...] [shortcut dim]
	QToolButton* addRow(QAction *action, const QString &label,
						const QString &shortcut = {});

	// Full-width row with popup menu: [icon] [label...] [arrow]
	QToolButton* addCategoryRow(const QString &label, const QIcon &icon,
								QMenu *menu);

	// Quick-action button for the top bar (icon + text under)
	QToolButton* addQuickAction(QHBoxLayout *row, QAction *action,
								const QString &label);

	// Thin separator line
	void addSeparator();

	// Create a dark-themed QMenu
	QMenu* createStyledMenu(QWidget *parent);
	void applyFilterText(const QString &text);

	// Add a submenu with title + actions to a parent menu
	void addSubmenu(QMenu *parent, const QString &title, const QIcon &icon,
					const QList<QAction*> &actions);
};

#endif // MENU_COMPARTMENT_H
