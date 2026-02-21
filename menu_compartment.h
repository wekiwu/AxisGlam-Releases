#ifndef MENU_COMPARTMENT_H
#define MENU_COMPARTMENT_H

#include "canvas_compartment.h"
#include <QToolButton>
#include <QGridLayout>
#include <QScrollArea>
#include <QLabel>

class QAction;
class QMenu;

class MenuCompartment : public CanvasCompartment {
	Q_OBJECT
public:
	explicit MenuCompartment(QWidget *parent = nullptr);

	// Populate each section with actions from MainWindow.
	// Called after createActions() / createMenus() have run.
	void populateFileSection(
		QAction *newAct, QAction *openAct, QAction *openGcodeAct,
		QMenu *recentMenu,
		QAction *saveAct, QAction *saveAsAct,
		const QList<QAction*> &importActions,
		const QList<QAction*> &exportActions,
		QAction *printAct, QAction *printPreviewAct,
		QAction *exitAct);

	void populateEditSection(
		QAction *undoAct, QAction *redoAct, QAction *undoHistoryAct,
		QAction *copyAct, QAction *pasteAct, QAction *deleteAct,
		QAction *groupAct, QAction *ungroupAct,
		QAction *preferencesAct);

	void populateDesignSection(
		const QList<QAction*> &shapeActions,
		const QList<QAction*> &generatorActions,
		const QList<QAction*> &transformActions,
		const QList<QAction*> &alignActions,
		const QList<QAction*> &arrangeActions,
		const QList<QAction*> &pathActions,
		const QList<QAction*> &imageActions,
		const QList<QAction*> &textActions,
		QAction *resizeDocAct);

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
		QAction *grblSettingsAct, QAction *ruidaAct);

	void populateHelpSection(QAction *keyboardShortcutsAct);

protected:
	void createContent() override;

private:
	QScrollArea *scrollArea_ = nullptr;
	QWidget *scrollContent_ = nullptr;
	QVBoxLayout *sectionsLayout_ = nullptr;

	// Helper: create a titled section and return its grid layout
	QGridLayout* createSection(const QString &title);

	// Helper: add a single-action button to the grid
	QToolButton* addActionButton(QGridLayout *grid, int &row, int &col, QAction *action);

	// Helper: add a popup-menu button (QToolButton::InstantPopup) to the grid
	QToolButton* addPopupButton(QGridLayout *grid, int &row, int &col,
								const QString &tooltip, const QIcon &icon,
								const QList<QAction*> &actions);

	// Helper: add a popup-menu button with an existing QMenu
	QToolButton* addMenuButton(QGridLayout *grid, int &row, int &col,
							   const QString &tooltip, const QIcon &icon,
							   QMenu *menu);

	// Divider line between sections
	void addDivider();

	// Advance grid position
	void advance(int &row, int &col) const;

	static constexpr int kMaxCols = 10;
	static constexpr int kBtnSize = 38;
};

#endif // MENU_COMPARTMENT_H
